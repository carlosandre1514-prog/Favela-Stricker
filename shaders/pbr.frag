#version 320 es
precision highp sampler2DArrayShadow;
precision highp samplerCube;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
#if !defined(LEVE)
in vec4 vTangent;
#endif
in float vViewDepth;
in vec4 vColor;
in vec3 vObjPos;
in float vSolto;
in vec3 vCelula;
flat in vec3 vCelulaTri;
uniform vec4 uEnergia;
uniform vec3 uEnergiaCor;
uniform vec3 uEnergiaNuc;  // centro do núcleo (espaço do modelo; o disco atravessa a arma no eixo x)
flat in uint vCut;

uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform sampler2D uOrmMap;        // glTF metallicRoughness: G = roughness, B = metallic
uniform sampler2D uOcclusionMap;  // glTF occlusion: R = AO
uniform sampler2D uEmissiveMap;
uniform sampler2DArrayShadow uShadowMap;
uniform samplerCube uEnvMap;      // céu capturado com mips (reflexo especular aproximado)

uniform vec4 uAlbedoFactor;
uniform float uRoughnessFactor;
uniform float uMetallicFactor;
uniform vec3 uEmissiveFactor;
uniform vec4 uRim;                // aura nas bordas: rgb e força (0 = sem)
uniform float uAlphaCutoff;       // 0 = opaco
uniform float uOcclusionStrength; // 0 = sem textura de AO
uniform int uMode;                // 0 padrão, 1 terreno simples, 2 água (oceano), 3 terreno com camadas
uniform mediump sampler2DArray uTerrainAlb;  // camadas do terreno: cor
uniform mediump sampler2DArray uTerrainNh;   // camadas do terreno: normal XY + altura
uniform float uTime;              // segundos (ondas da água)

out vec4 oColor;

const float PI = 3.14159265359;

float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float geometrySmith(float NdotV, float NdotL, float rough) {
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float gv = NdotV / (NdotV * (1.0 - k) + k);
    float gl = NdotL / (NdotL * (1.0 - k) + k);
    return gv * gl;
}
vec3 fresnelSchlick(float cosT, vec3 F0) { return F0 + (1.0 - F0) * pow(clamp(1.0 - cosT, 0.0, 1.0), 5.0); }

// Aproximação analítica do termo split-sum (Karis, "Physically Based Shading on Mobile")
vec3 envBRDFApprox(vec3 F0, float rough, float NoV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = rough * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

vec3 shIrradiance(vec3 n) {
    vec3 r = uSH[0].rgb * 0.282095
           + uSH[1].rgb * 0.488603 * n.y + uSH[2].rgb * 0.488603 * n.z + uSH[3].rgb * 0.488603 * n.x
           + uSH[4].rgb * 1.092548 * n.x * n.y + uSH[5].rgb * 1.092548 * n.y * n.z
           + uSH[6].rgb * 0.315392 * (3.0 * n.z * n.z - 1.0)
           + uSH[7].rgb * 1.092548 * n.x * n.z + uSH[8].rgb * 0.546274 * (n.x * n.x - n.y * n.y);
    return max(r, vec3(0.0));
}

float shadowFactor(vec3 worldPos, vec3 N, vec3 L) {
#if defined(LEVE)
    return 1.0;  // gráfico Leve não tem sombra: nem compila as 9 amostras (shader menor, menos registradores)
#else
    if (uDirDir.w < 0.5 || vViewDepth > uCascadeSplits.w) return 1.0;
    int c = vViewDepth < uCascadeSplits.x ? 0 : (vViewDepth < uCascadeSplits.y ? 1 : 2);
    float texel = uCascadeTexel[c];
    float NdotL = clamp(dot(N, L), 0.0, 1.0);
    // normal offset proporcional ao texel da cascata (maior em superfícies rasantes)
    vec3 p = worldPos + N * texel * (1.0 + 2.0 * (1.0 - NdotL));
    vec4 sc = uCascadeVP[c] * vec4(p, 1.0);
    vec3 uvz = sc.xyz / sc.w * 0.5 + 0.5;
    if (any(lessThan(uvz, vec3(0.0))) || any(greaterThan(uvz, vec3(1.0)))) return 1.0;
    float ref = uvz.z - 0.0004;
    // PCF 3x3 de amostras com comparação bilinear por hardware (= filtro 4x4 suave)
    vec2 ts = vec2(1.0 / float(textureSize(uShadowMap, 0).x));
    float s = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            s += texture(uShadowMap, vec4(uvz.xy + vec2(x, y) * ts * 1.25, float(c), ref));
    s *= 1.0 / 9.0;
    // some suavemente no fim da distância de sombra
    float fade = clamp((uCascadeSplits.w - vViewDepth) / (uCascadeSplits.w * 0.15), 0.0, 1.0);
    return mix(1.0, s, fade);
#endif
}

vec3 brdf(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float rough, float metal, vec3 F0) {
    vec3 H = normalize(V + L);
    float NdotL = max(dot(N, L), 0.0), NdotV = max(dot(N, V), 1e-4), NdotH = max(dot(N, H), 0.0);
    float D = distributionGGX(NdotH, rough * rough);
    float G = geometrySmith(NdotV, NdotL, rough);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = D * G * F / max(4.0 * NdotV * NdotL, 1e-4);
    vec3 kd = (1.0 - F) * (1.0 - metal);
    return (kd * albedo / PI + spec) * radiance * NdotL;
}

// Água realista (técnica do projeto "ocean" de Jérémy Bouny, MIT): 4 camadas da textura de normais
// andando em velocidades diferentes, brilho do sol, Fresnel e cor de espalhamento. O reflexo vem do céu
// (cubemap do ambiente) em vez de redesenhar a cena espelhada: muito mais leve no celular.
vec3 waterNoise(vec2 uv) {
    float t = uTime;
    vec2 uv0 = uv / 41.0 + vec2(t / 17.0, t / 29.0);
    vec2 uv1 = uv / 47.0 - vec2(t / -19.0, t / 31.0);
    vec2 uv2 = uv / vec2(9.1, 10.3) + vec2(t / 101.0, t / 97.0);
    vec2 uv3 = uv / vec2(13.7, 12.9) - vec2(t / 109.0, t / -113.0);
    vec4 n = texture(uNormalMap, uv0) + texture(uNormalMap, uv1) + texture(uNormalMap, uv2) + texture(uNormalMap, uv3);
    return n.xyz * 0.5 - 1.0;
}

vec3 waterColor() {
    vec3 up = vec3(0.0, 1.0, 0.0);
    vec3 noise = waterNoise(vWorldPos.xz);
    vec3 N = normalize(vec3(noise.x, 1.0, noise.y));     // superfície plana + perturbação das ondas
    vec3 toEye = uCamPos.xyz - vWorldPos;
    vec3 V = normalize(toEye);
    if (dot(V, up) < 0.0) N = -N;                          // olhando de baixo d'água
    float sunI = max(max(uDirColor.r, uDirColor.g), uDirColor.b);
    vec3 sun = uDirColor.rgb / max(sunI, 1e-3) * min(sunI, 4.0) * 0.45;
    vec3 L = normalize(-uDirDir.xyz);
    vec3 refl = normalize(reflect(-L, N));
    vec3 specular = pow(max(0.0, dot(V, refl)), 100.0) * sun * 2.0;
    vec3 diffuse = max(dot(L, N), 0.0) * sun * 0.5;
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);                                         // não reflete o "chão" do céu
    vec3 sky = textureLod(uEnvMap, R, 1.0).rgb * uEnvParams.z;
    float theta = max(dot(V, N), 0.0);
    float reflectance = 0.06 + 0.94 * pow(1.0 - theta, 4.0);   // de cima vê a água funda; de lado, o céu
    vec3 scatter = (0.35 + 0.65 * max(0.0, dot(N, V))) * uAlbedoFactor.rgb * (0.5 + shIrradiance(up) * 2.0);
    vec3 c = mix(sun * diffuse * 0.08 + scatter, sky * 0.75 + sky * specular * 0.5, reflectance) + specular * 0.9;
    if (uFog.w > 0.0) c = mix(c, uFog.rgb, 1.0 - exp(-uFog.w * length(toEye)));
    return c;
}

// ---- terreno em camadas: 0 grama, 1 campo seco, 2 chão de floresta, 3 chão batido, 4 areia, 5 terra arada, 6 seixos
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p), u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
void terrainLayers(out vec3 albedo, out vec3 nt, out float cavity) {
    vec2 p = vWorldPos.xz;
    float y = vWorldPos.y, slope = 1.0 - normalize(vNormal).y;
    vec3 hint = 1.0 - vColor.rgb;  // vindo da malha: R chão batido (estradas/cidades), G floresta, B roça
    float n1 = vnoise(p * 0.004) * 0.65 + vnoise(p * 0.031) * 0.35, n2 = vnoise(p * 0.013 + 17.0);
    float w[7];
    float dry = clamp(smoothstep(0.5, 0.78, n1) + smoothstep(28.0, 55.0, y) * 0.7, 0.0, 1.0);
    float beach = 1.0 - smoothstep(1.4, 2.8, y + (n2 - 0.5) * 1.5);
    float rocky = clamp(smoothstep(0.32, 0.55, slope) + smoothstep(70.0, 90.0, y) + (1.0 - smoothstep(-2.0, 0.3, y)), 0.0, 1.0);
    float land = (1.0 - beach) * (1.0 - rocky);
    w[0] = (1.0 - dry) * land;
    w[1] = dry * land;
    w[2] = clamp(hint.g * 1.3 + smoothstep(0.7, 0.85, n2) * 0.5, 0.0, 1.0) * land * 1.25;
    w[3] = clamp(hint.r * 1.4 + smoothstep(0.22, 0.4, slope) * 0.5, 0.0, 1.0) * (1.0 - beach) * 1.2;
    w[4] = beach * (1.0 - rocky * 0.5);
    w[5] = hint.b * land * 1.4;
    w[6] = rocky * 1.3;
    // longe: só as camadas que dominam (menos amostras de textura onde o detalhe nem aparece)
    float depth = mix(0.3, 0.06, smoothstep(60.0, 140.0, length(uCamPos.xyz - vWorldPos)));
    float wm = 0.0;
    for (int i = 0; i < 7; ++i) wm = max(wm, w[i]);
    vec2 uv = p / 3.0;
    vec3 a = vec3(0.0), n = vec3(0.0);
    float sum = 0.0, hsum = 0.0;
    for (int i = 0; i < 7; ++i) {
        if (w[i] < wm - depth || w[i] < 0.01) continue;   // camadas que não podem aparecer: nem amostra
        vec3 uvl = vec3(uv * (i == 6 ? 1.4 : 1.0), float(i));
        vec4 nh = texture(uTerrainNh, uvl);
        float k = max(w[i] + nh.b * depth - wm, 0.0);    // mistura pela altura: pedrinhas aparecem antes
        k *= k;
        a += texture(uTerrainAlb, uvl).rgb * k;
        n += vec3(nh.xy * 2.0 - 1.0, 0.0) * k;
        hsum += nh.b * k;
        sum += k;
    }
    sum = max(sum, 1e-4);
    albedo = a / sum;
    vec2 nxy = n.xy / sum;
    nt = vec3(nxy, sqrt(max(1.0 - dot(nxy, nxy), 0.0)));
    cavity = mix(0.55, 1.0, smoothstep(0.0, 0.55, hsum / sum));
    // variação grande (quebra a repetição) e chão molhado perto da água
    albedo *= 0.82 + 0.36 * vnoise(p * 0.045) * (0.6 + 0.4 * vnoise(p * 0.21));
    albedo *= mix(0.62, 1.0, smoothstep(-0.2, 0.9, y));
    vec3 snow = vec3(0.90, 0.92, 0.96);
    albedo = mix(albedo, snow, smoothstep(95.0, 115.0, y + n2 * 10.0) * (1.0 - smoothstep(0.35, 0.6, slope)));
    // concreto (alfa da cor da malha: 0 = concreto): placas de 2 m com juntas, manchas e desgaste, sem grama
    float conc = 1.0 - vColor.a;
    if (conc > 0.01) {
        vec2 q = p / 2.0, f = abs(fract(q) - 0.5);
        float junta = smoothstep(0.47, 0.495, max(f.x, f.y));
        float placa = hash12(floor(q));
        vec3 cc = vec3(0.40, 0.39, 0.37) * (0.86 + 0.16 * placa);
        cc *= 0.84 + 0.22 * vnoise(p * 1.7) * (0.7 + 0.3 * vnoise(p * 6.0));   // grão
        cc *= 1.0 - 0.22 * smoothstep(0.55, 0.85, vnoise(p * 0.35 + 9.0));       // manchas de sujeira/água
        cc *= 1.0 - 0.38 * junta;
        albedo = mix(albedo, cc, conc);
        nt = normalize(mix(nt, vec3(0.0, 0.0, 1.0), conc));
        cavity = mix(cavity, 1.0 - 0.3 * junta, conc);
    }
}

// ruído de valor 3D (veias da skin de energia)
float vh3(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float vnz3(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(vh3(i), vh3(i + vec3(1, 0, 0)), f.x), mix(vh3(i + vec3(0, 1, 0)), vh3(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(vh3(i + vec3(0, 0, 1)), vh3(i + vec3(1, 0, 1)), f.x), mix(vh3(i + vec3(0, 1, 1)), vh3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

void main() {
    if (vCut != 0u && insideCut(vWorldPos, vCut)) discard;  // abertura cortada na parede
    if (uMode == 2) { oColor = vec4(toDisplay(waterColor()), 1.0); return; }
    // skin de energia se abrindo: o triângulo na divisa entre dois pedaços some (senão estica entre eles)
    if (uEnergia.y > 0.0 && vSolto > 0.01 && any(greaterThan(abs(vCelula - vCelulaTri), vec3(0.01)))) discard;
    vec4 albedoS = texture(uAlbedoMap, vUV) * uAlbedoFactor * vColor;  // textura em sRGB: o GL já linearizou
    if (albedoS.a < uAlphaCutoff) discard;
    if (uMode == 4) {  // casas da Meshy: o alfa da textura é a máscara do reboco, que recebe a cor da casa (cor do vértice)
        vec4 t = texture(uAlbedoMap, vUV) * uAlbedoFactor;
        albedoS = vec4(t.rgb * mix(vec3(1.0), vColor.rgb, t.a), 1.0);
    }
    if (uMode == 1) {
        // Terreno: grama (textura) / rocha nas encostas / areia perto da água / neve no alto
        float slope = 1.0 - normalize(vNormal).y;
        float detail = texture(uAlbedoMap, vUV * 0.21).g;
        vec3 rock = vec3(0.36, 0.34, 0.32) * (0.7 + 0.6 * detail);
        vec3 sand = vec3(0.70, 0.63, 0.45) * (0.85 + 0.3 * detail);
        vec3 snow = vec3(0.90, 0.92, 0.96);
        vec3 c = mix(albedoS.rgb, rock, smoothstep(0.22, 0.42, slope));
        c = mix(sand, c, smoothstep(0.8, 2.2, vWorldPos.y + detail));
        c = mix(c, snow, smoothstep(52.0, 64.0, vWorldPos.y + detail * 8.0) * (1.0 - smoothstep(0.35, 0.6, slope)));
        albedoS.rgb = c;
    }
    vec3 tnt = vec3(0.0, 0.0, 1.0);
    float cavity = 1.0;
    if (uMode == 3) { terrainLayers(albedoS.rgb, tnt, cavity); albedoS.a = 1.0; }  // (o alfa da cor é a dica do concreto)
    vec3 orm = texture(uOrmMap, vUV).rgb;
    // sem textura de AO (a maioria): nem lê a textura (o "if" depende só do material, sai de graça)
    float ao = cavity;
    if (uOcclusionStrength > 0.0) ao *= mix(1.0, texture(uOcclusionMap, vUV).r, uOcclusionStrength);
    float rough = clamp(orm.g * uRoughnessFactor, 0.045, 1.0), metal = clamp(orm.b * uMetallicFactor, 0.0, 1.0);

    vec3 Nv = normalize(vNormal);
    if (!gl_FrontFacing) Nv = -Nv;                                // materiais double-sided
#if defined(LEVE)
    vec3 N = Nv;  // Leve: sem mapa de normais (textura a menos por pixel; na resolução do Leve o relevo nem aparece)
#else
    vec3 T = normalize(vTangent.xyz - Nv * dot(Nv, vTangent.xyz));
    vec3 B = cross(Nv, T) * vTangent.w;
    vec3 nt = uMode == 3 ? tnt : texture(uNormalMap, vUV).xyz * 2.0 - 1.0;
    vec3 N = normalize(mat3(T, B, Nv) * nt);
#endif
    vec3 V = normalize(uCamPos.xyz - vWorldPos);
    vec3 F0 = mix(vec3(0.04), albedoS.rgb, metal);
    float NoV = max(dot(N, V), 1e-4);

    vec3 Lo = vec3(0.0);
    vec3 Ld = normalize(-uDirDir.xyz);
    Lo += brdf(N, V, Ld, uDirColor.rgb, albedoS.rgb, rough, metal, F0) * shadowFactor(vWorldPos, Nv, Ld);

    for (int i = 0; i < uCounts.x; ++i) {
        vec3 d = uPoints[i].posRadius.xyz - vWorldPos;
        float dist = max(length(d), 1e-3), r = uPoints[i].posRadius.w;
        float att = clamp(1.0 - pow(dist / r, 4.0), 0.0, 1.0);   // janela suave (estilo UE4)
        att = att * att / (dist * dist + 1.0);
        Lo += brdf(N, V, d / dist, uPoints[i].colorIntensity.rgb * uPoints[i].colorIntensity.w * att, albedoS.rgb, rough, metal, F0);
    }

    // IBL aproximado: difuso por SH9 do céu + especular do cubemap pré-filtrado por mips
    vec3 R = reflect(-V, N);
    float horizon = clamp(1.0 + dot(R, Nv), 0.0, 1.0);             // evita reflexo "por baixo" da superfície
    vec3 prefiltered = textureLod(uEnvMap, R, rough * uEnvParams.y).rgb * horizon * horizon;
    vec3 diffuseIBL = shIrradiance(N) * albedoS.rgb * (1.0 - metal);
    vec3 specIBL = prefiltered * envBRDFApprox(F0, rough, NoV);
    vec3 ambient = (diffuseIBL + specIBL) * ao * uEnvParams.z;

    vec3 color = Lo + ambient;
    if (any(greaterThan(uEmissiveFactor, vec3(0.0)))) color += texture(uEmissiveMap, vUV).rgb * uEmissiveFactor;  // só o que brilha lê a textura
    if (uEnergia.z > 0.0) {  // skin de energia: rachaduras de energia pulsando nas partes escuras (como no artefato)
        vec3 q = vObjPos * 24.0;
        vec3 w = q + 0.45 * vec3(vnz3(q * 1.7 + uTime * 0.15), vnz3(q * 1.7 + 5.0), vnz3(q * 1.7 + 9.0 - uTime * 0.1));
        float A = 1.0 - abs(vnz3(w) * 2.0 - 1.0), B = 1.0 - abs(vnz3(w * 2.1 + 3.7) * 2.0 - 1.0);
        float linha = pow(A, 16.0) + pow(B, 20.0) * 0.6, brilhoV = pow(A, 5.0) * 0.12;
        float pulso = 0.6 + 0.4 * sin(uTime * 3.2 + vnz3(q * 0.8) * 12.0);
        float escuro = 1.0 - smoothstep(0.08, 0.35, dot(albedoS.rgb, vec3(0.33)));
        // (o artefato comprime o brilho com o tom ACES; aqui a mesma conta com a força já comprimida)
        float v = (linha * 1.9 + brilhoV * 0.5) * pulso * uEnergia.x * (0.2 + 0.8 * escuro);
        color += uEnergiaCor * (v / (1.0 + v)) * 1.1 + vec3(1.0) * pow(A, 60.0) * 0.35 * uEnergia.x * (0.2 + 0.8 * escuro);
        color += uEnergiaCor * smoothstep(0.02, 0.4, vSolto) * (0.5 + pow(A, 6.0) * 2.5);
        // núcleo: brilho neon fixo pintado na arma (anda junto com ela): miolo claro, anel roxo e um halo em volta
        float dn = length((vObjPos - uEnergiaNuc).yz);
        float miolo = 1.0 - smoothstep(0.006, 0.016, dn);
        float anel = 1.0 - smoothstep(0.012, 0.026, dn);
        float halo = exp(-dn * dn / (2.0 * 0.03 * 0.03));
        color += mix(uEnergiaCor, vec3(1.0), 0.55) * miolo * 2.2 + uEnergiaCor * (anel * 2.0 + halo * 0.45) * (0.85 + 0.15 * uEnergia.x);
    }
    if (uRim.a > 0.0) {  // aura: as bordas vistas de lado acendem, com um pulso suave que corre pela arma
        float borda = pow(1.0 - clamp(abs(dot(Nv, V)), 0.0, 1.0), 3.0);
        float pulso = 0.75 + 0.25 * sin(uTime * 2.6 + dot(vWorldPos, vec3(9.0, 13.0, 11.0)));
        color += uRim.rgb * (uRim.a * borda * pulso);
    }
    if (uFog.w > 0.0) {
        float fog = 1.0 - exp(-uFog.w * length(uCamPos.xyz - vWorldPos));
        color = mix(color, uFog.rgb, fog);
    }
    oColor = vec4(toDisplay(color), albedoS.a);
}
