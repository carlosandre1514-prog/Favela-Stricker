// Favela Stricker — o mapa da Favela: o morro com patamares e escadarias, as casas, os becos, o campinho, a praça,
// a entrada e a rua em volta. É conteúdo do jogo: usa as ferramentas de mapa do motor (engine/MapKit.h) e se
// cadastra no motor com o nome "favela" (o projeto da partida pede "mapa": {"tipo": "favela"}).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <functional>
#include <map>
#include <set>
#include "engine/Engine.h"
#include "engine/MapKit.h"
#include "jogo/MapaFavela.h"
#include "procgen/Noise.h"
#include "procgen/TextureGen.h"

namespace eng {

namespace {

struct FavelaPad { glm::vec2 c, half; float y; };
enum { FP_Field, FP_High, FP_Square, FP_Entrance, FP_Low, FP_Count };

float smoothStepTo(float a, float b, float x) { return smooth01(a, b, x); }

float favelaEdge(float x, float z) {
    float ax = std::abs(x) / 64.f, az = std::abs(z) / 62.f;
    return std::pow(ax * ax * ax * ax + az * az * az * az, 0.25f);
}

// Morro sem os patamares
float favelaRaw(float x, float z, uint32_t seed) {
    float n = fbm(x * 0.03f, z * 0.03f, 3, seed) - 0.5f;
    float hb = 10.f + 14.f * smooth01(45.f, -50.f, z)
             + 4.f * smooth01(-25.f, -55.f, x) * smooth01(-5.f, -45.f, z)                              // área alta (noroeste)
             - 4.f * smooth01(26.f, 46.f, x) * smooth01(-12.f, 12.f, z) * (1.f - smooth01(40.f, 56.f, z))  // área baixa (leste)
             + n * 2.4f;
    float hv = 4.2f + (fbm(x * 0.02f + 7.f, z * 0.02f, 3, seed + 5) - 0.5f) * 3.f;  // baixada em volta
    float s = favelaEdge(x, z);
    hv = glm::mix(hv, 4.2f, smooth01(1.38f, 1.5f, s));  // rua em volta do morro: plana
    // o morro desce devagar até a rua de baixo (casas por toda a encosta)
    float slope = smooth01(0.72f, 1.46f, s + n * 0.03f);
    float h = glm::mix(hb, hv, slope);
    // rua de acesso (entrada principal): desce do platô até a rua do bairro
    auto ramp = [&](glm::vec2 a, glm::vec2 b, float ya, float yb, float w) {
        float t, d = segDist2({x, z}, a, b, t);
        float k = 1.f - smooth01(w * 0.5f, w * 0.5f + 2.5f, d);
        h = glm::mix(h, glm::mix(ya, yb, t), k);
    };
    ramp({0.f, 56.f}, {0.f, 96.f}, 10.f, 4.2f, 8.f);
    return h;
}

const FavelaPad* favelaPads(uint32_t seed) {
    static FavelaPad pads[FP_Count];
    static uint32_t cached = 0xffffffffu;
    if (cached != seed) {
        cached = seed;
        pads[FP_Field] = {{2.f, -41.f}, {16.f, 11.f}, 0.f};
        pads[FP_High] = {{-46.f, -45.f}, {9.f, 8.f}, 0.f};
        pads[FP_Square] = {{-33.f, 27.f}, {12.f, 9.f}, 0.f};
        pads[FP_Entrance] = {{0.f, 49.f}, {10.f, 7.f}, 0.f};
        pads[FP_Low] = {{45.f, 22.f}, {10.f, 12.f}, 0.f};
        for (FavelaPad& p : pads) p.y = std::round(favelaRaw(p.c.x, p.c.y, seed) * 2.f) * 0.5f;
        pads[FP_Entrance].y = 10.f;
    }
    return pads;
}

// Escadarias principais (rotas amarelas do mapa): saem da entrada, da praça e da área baixa e sobem até o campinho
const std::vector<std::vector<glm::vec2>>& favelaRoutes() {
    static const std::vector<std::vector<glm::vec2>> routes = {
        {{0, 42}, {0, 22}, {-14, 10}, {-14, -14}, {-6, -29}},                // central, da entrada ao campinho
        {{8, 42}, {24, 30}, {26, 6}, {20, -14}, {12, -29}},                  // leste
        {{-21, 33}, {-36, 14}, {-40, -12}, {-44, -36}},                      // oeste, da praça à área alta
        {{35, 18}, {40, -6}, {30, -26}, {19, -31}},                          // da área baixa ao campinho
        {{-21, 22}, {0, 22}}, {{24, 30}, {35, 26}}, {{-40, -12}, {-14, -14}}, {{20, -14}, {40, -6}},
        // acessos pelos 4 lados: escadarias que sobem da rua de baixo
        {{3, -97}, {4, -70}, {2, -53}},                                      // norte -> campinho
        {{99, 20}, {72, 21}, {56, 22}},                                      // leste -> área baixa
        {{-99, 26}, {-72, 27}, {-46, 27}},                                   // oeste -> praça
        {{-38, 98}, {-35, 66}, {-33, 37}},                                   // sudoeste -> praça
        {{52, 96}, {48, 64}, {45, 35}},                                      // sudeste -> área baixa
        {{-92, -58}, {-68, -50}, {-56, -45}},                                // noroeste -> área alta
        {{84, -66}, {50, -40}, {19, -40}},                                   // nordeste -> campinho
    };
    return routes;
}
struct PadEntry { int pad; glm::vec2 a, b; };  // rampa suave de a (na borda do patamar) até b (para fora, ao longo da rota)
const std::vector<PadEntry>& favelaEntries(uint32_t seed);

float padDist(const FavelaPad& p, float x, float z) {
    return std::max(std::abs(x - p.c.x) - p.half.x, std::abs(z - p.c.y) - p.half.y);
}

const std::vector<PadEntry>& favelaEntries(uint32_t seed) {
    static std::vector<PadEntry> list;
    static uint32_t cached = 0xffffffffu;
    if (cached == seed) return list;
    cached = seed;
    list.clear();
    const FavelaPad* pads = favelaPads(seed);
    for (const auto& rt : favelaRoutes())
        for (int end = 0; end < 2; ++end) {
            glm::vec2 e = end ? rt.back() : rt.front(), prev = end ? rt[rt.size() - 2] : rt[1];
            for (int k = 0; k < FP_Count; ++k)
                if (padDist(pads[k], e.x, e.y) < 4.f) list.push_back({k, e, e + glm::normalize(prev - e) * 8.f});
        }
    // escadaria que atravessa um patamar (entra por um lado e sai pelo outro): passagem também onde ela cruza a
    // borda, senão o muro de arrimo fica fechado no meio do caminho
    for (const auto& rt : favelaRoutes())
        for (size_t i = 0; i + 1 < rt.size(); ++i)
            for (int k = 0; k < FP_Count; ++k) {
                const glm::vec2 a = rt[i], b = rt[i + 1];
                const int passos = std::max(2, int(glm::length(b - a) / 0.5f));
                auto dentro = [&](float t) { glm::vec2 q = glm::mix(a, b, t); return padDist(pads[k], q.x, q.y) < 0.f; };
                for (int sI = 0; sI < passos; ++sI) {  // procura ao longo do trecho cada vez que ele cruza a borda
                    float lo = float(sI) / passos, hi = float(sI + 1) / passos;
                    const bool dLo = dentro(lo);
                    if (dLo == dentro(hi)) continue;
                    for (int it = 0; it < 20; ++it) { float m = (lo + hi) * 0.5f; if (dentro(m) == dLo) lo = m; else hi = m; }
                    const glm::vec2 c = glm::mix(a, b, (lo + hi) * 0.5f);
                    bool perto = false;
                    for (const PadEntry& en : list) if (en.pad == k && glm::length(en.a - c) < 4.f) perto = true;
                    if (perto) continue;  // já é a ponta da escadaria
                    const glm::vec2 fora = glm::normalize(dLo ? b - a : a - b);  // saindo do patamar
                    list.push_back({k, c, c + fora * 8.f});
                }
            }
    return list;
}

float favelaHeight(float x, float z, uint32_t seed) {
    float h = favelaRaw(x, z, seed);
    const FavelaPad* pads = favelaPads(seed);
    const auto& entries = favelaEntries(seed);
    for (int k = 0; k < FP_Count; ++k) {
        float d = padDist(pads[k], x, z);
        if (d > 11.f) continue;
        float blend = 1.6f;
        for (const PadEntry& en : entries) {  // onde a escadaria chega, o patamar desce em rampa
            if (en.pad != k) continue;
            float t, ds = segDist2({x, z}, en.a, en.b, t);
            if (ds < 4.f) blend = std::max(blend, glm::mix(1.6f, 9.f, 1.f - smooth01(2.f, 4.f, ds)));
        }
        if (d < blend) h = glm::mix(h, pads[k].y, 1.f - smooth01(0.f, blend, d));
    }
    return h;
}

// ---- casas da Meshy (tools/mapa: casas_jogo.py grava shaders/kit/mapa/casas.bin e o atlas materials/casas_alb.jpg)
// Cada casa é um modelo (ou dois empilhados) esticado para o lote, com 3 m por andar. O reboco recebe a cor da
// casa (máscara no alfa do atlas, Mat::Casas). Metade das casas fechadas tem escada externa em Z do lado -X:
// lance de meio andar, patamar no fundo, vira e sobe o outro lance até o patamar da frente; assim a cada andar,
// até a laje. As casas são maciças (colisão em caixa); a loja é aberta na frente (dá para entrar).
struct CasaModelo {
    float laje = 3.f, topo = 3.f;
    bool aberta = false;
    // porta da frente recortada no modelo (metros do modelo): x0, x1, soleira, topo e o z da parede da frente;
    // paredes de dentro (x de cada lado e z do fundo) e o degrau na frente da porta (x0, x1, z da frente, altura)
    bool temPorta = false;
    float px0 = 0, px1 = 0, py0 = 0, py1 = 0, pz = 0, wx0 = 0, wx1 = 0, wz0 = 0, dx0 = 0, dx1 = 0, dz = 0, dy = 0;
    std::vector<glm::vec3> p, n;
    std::vector<glm::vec2> uv;
    std::vector<uint32_t> idx;
    glm::vec3 mn{1e9f}, mx{-1e9f};
};
enum { CM_Casa1, CM_Casa2, CM_Casa3, CM_Casa4, CM_Casa5, CM_Loja, CM_Count };
constexpr int kAndaresModelo[CM_Count] = {1, 2, 1, 2, 3, 1};
std::string gCasasArquivo;
std::vector<CasaEscadaZ> gEscadasZ;
std::vector<CasaPorta> gPortas;
const std::vector<CasaModelo>& casasMeshy() {
    static std::vector<CasaModelo> m;
    static std::string lido;
    if (lido == gCasasArquivo && !m.empty()) return m;
    lido = gCasasArquivo;
    m.clear();
    FILE* f = std::fopen(gCasasArquivo.c_str(), "rb");
    if (!f) { std::printf("[mapa] sem %s: casas simples\n", gCasasArquivo.c_str()); return m; }
    char mag[4]; uint32_t ver = 0, n = 0;
    bool ok = std::fread(mag, 1, 4, f) == 4 && std::fread(&ver, 4, 1, f) == 1 && std::fread(&n, 4, 1, f) == 1 &&
              std::memcmp(mag, "CASA", 4) == 0 && ver == 2 && n == CM_Count;
    for (uint32_t k = 0; ok && k < n; ++k) {
        char nome[16]; float laje, topo; uint32_t aberta, nv, ni;
        ok = std::fread(nome, 1, 16, f) == 16 && std::fread(&laje, 4, 1, f) == 1 && std::fread(&topo, 4, 1, f) == 1 &&
             std::fread(&aberta, 4, 1, f) == 1 && std::fread(&nv, 4, 1, f) == 1 && std::fread(&ni, 4, 1, f) == 1 && nv < 200000 && ni < 600000;
        uint32_t temPorta = 0; float pt[12];
        ok = ok && std::fread(&temPorta, 4, 1, f) == 1 && std::fread(pt, 4, 12, f) == 12;
        if (!ok) break;
        CasaModelo c;
        c.laje = laje; c.topo = topo; c.aberta = aberta != 0;
        c.temPorta = temPorta != 0;
        c.px0 = pt[0]; c.px1 = pt[1]; c.py0 = pt[2]; c.py1 = pt[3]; c.pz = pt[4];
        c.wx0 = pt[5]; c.wx1 = pt[6]; c.wz0 = pt[7]; c.dx0 = pt[8]; c.dx1 = pt[9]; c.dz = pt[10]; c.dy = pt[11];
        std::vector<float> v(size_t(nv) * 8);
        c.idx.resize(ni);
        ok = std::fread(v.data(), 4, v.size(), f) == v.size() && std::fread(c.idx.data(), 4, ni, f) == ni;
        for (uint32_t i = 0; ok && i < nv; ++i) {
            const float* q = &v[size_t(i) * 8];
            c.p.push_back({q[0], q[1], q[2]}); c.n.push_back({q[3], q[4], q[5]}); c.uv.push_back({q[6], q[7]});
            c.mn = glm::min(c.mn, c.p.back()); c.mx = glm::max(c.mx, c.p.back());
        }
        for (uint32_t i : c.idx) if (i >= nv) ok = false;
        m.push_back(std::move(c));
    }
    std::fclose(f);
    if (!ok) { std::printf("[mapa] %s inválido: casas simples\n", gCasasArquivo.c_str()); m.clear(); }
    return m;
}

// cores do reboco (as mesmas da prévia das peças): branco, rosa, azul, verde, amarelo, salmão, lilás
glm::vec4 corCasa(Rng& r) {
    static const glm::vec4 c[7] = {glm::vec4(1.f), srgb(233, 143, 174), srgb(126, 182, 230), srgb(143, 207, 138),
                                   srgb(243, 211, 106), srgb(241, 156, 114), srgb(183, 155, 224)};
    return c[r.irange(0, 6)];
}

// escala e posição do modelo esticado na caixa (x0..x1, y0..y0+altura da laje, z0..z1): ponto = o + p * s
void escalaModelo(const CasaModelo& c, glm::vec3 mn, glm::vec3 mx, glm::vec3& s, glm::vec3& o) {
    const glm::vec3 tam = c.mx - c.mn;
    s = glm::vec3((mx.x - mn.x) / std::max(tam.x, 0.01f), (mx.y - mn.y) / std::max(c.aberta ? c.topo : c.laje, 0.01f),
                  (mx.z - mn.z) / std::max(tam.z, 0.01f));
    o = glm::vec3(mn.x - c.mn.x * s.x, mn.y - c.mn.y * s.y, mn.z - c.mn.z * s.z);
}

// modelo esticado na caixa (x0..x1, y0..y0+altura da laje, z0..z1); a laje fica em y0 + laje
void casaModelo(MeshBuilder& m, const CasaModelo& c, glm::vec3 mn, glm::vec3 mx, float laje, glm::vec4 cor) {
    glm::vec3 s, o;
    escalaModelo(c, mn, {mx.x, mn.y + laje, mx.z}, s, o);
    m.color = cor;
    const uint32_t base = uint32_t(m.v.size());
    for (size_t i = 0; i < c.p.size(); ++i) {
        glm::vec3 nn = glm::normalize(c.n[i] / s);
        glm::vec3 t = std::abs(nn.y) < 0.9f ? glm::normalize(glm::cross(glm::vec3(0, 1, 0), nn)) : glm::vec3(1, 0, 0);
        m.pushVertex(o + c.p[i] * s, nn, c.uv[i], t);
    }
    for (uint32_t i : c.idx) m.idx.push_back(base + i);
}

// lance de escada reto (degraus em placa + rampa invisível por cima): de (x0..x0+w, y0, zA) até (y0+rise, zB)
void lanceEscada(Geo& g, float x0, float w, float y0, float zA, float zB, float rise) {
    MeshBuilder& m = g[Mat::Concrete];
    m.color = glm::vec4(1.f); m.uvTile = {1.f, 1.f};
    const float dir = zB > zA ? 1.f : -1.f, run = std::abs(zB - zA);
    const int n = std::max(4, int(rise / 0.18f + 0.5f));
    for (int i = 0; i < n; ++i) {
        float za = zA + dir * run * i / n, zb = zA + dir * run * (i + 1) / n;
        float topY = y0 + rise * (i + 1) / n, bottom = std::max(y0 - 0.2f, topY - 0.38f);
        m.box({x0, bottom, std::min(za, zb)}, {w, topY - bottom, std::abs(zb - za) + 0.001f});
    }
    const float th = std::atan2(rise, run), len = std::sqrt(rise * rise + run * run);
    const glm::vec3 nrm(0.f, std::cos(th), -dir * std::sin(th));
    const glm::vec3 c(x0 + w * 0.5f, y0 + rise * 0.5f, (zA + zB) * 0.5f);
    g.colliderTilted(c - nrm * 0.12f, {w * 0.5f, 0.12f, len * 0.5f}, -dir * th);
}

// Térreo da casa por dentro: a porta da frente é recortada no modelo; aqui vão o batente, a folha (abre quando alguém
// chega perto ou com tiro, como nas casas antigas), o cômodo com reboco, piso cerâmico e teto (camada de interior), uns
// móveis e a colisão: paredes com o vão da porta e maciça do teto do térreo para cima.
// mn/mx: caixa onde o modelo de baixo foi esticado (mx.y = laje dele); top = altura total da casa.
void terreoComPorta(Geo& g, Rng& r, const CasaModelo& c, glm::vec3 mn, glm::vec3 mx, float top,
                    const std::function<float(float, float)>& chao) {
    glm::vec3 s, o;
    escalaModelo(c, mn, mx, s, o);
    const float X0 = mn.x, X1 = mx.x, Z0 = mn.z, Z1 = mx.z;
    const float t = 0.12f;                                  // folga entre a casca do modelo e o reboco de dentro
    const float zw = o.z + c.pz * s.z;                      // plano da parede da frente (fora)
    const float zi = zw - t;                                // face de dentro da parede da frente
    const float ix0 = o.x + c.wx0 * s.x + t, ix1 = o.x + c.wx1 * s.x - t, iz0 = o.z + c.wz0 * s.z + t;
    const float dx0 = o.x + c.px0 * s.x, dx1 = o.x + c.px1 * s.x;
    const float fy = std::max(0.f, o.y + c.py0 * s.y);     // piso de dentro = soleira
    const float dy1 = o.y + c.py1 * s.y;                    // topo do vão
    const float cy = std::min(std::max(dy1 + 0.25f, 2.65f), mx.y - 0.25f);  // teto do térreo
    if (ix1 - ix0 < 1.5f || zi - iz0 < 1.5f || dx1 - dx0 < 0.6f) {  // não coube: casa maciça
        g.collider({X0, 0.f, Z0}, {X1 - X0, top, Z1 - Z0});
        return;
    }
    // colisão: fundo, lados, frente com o vão, maciça do teto para cima; piso (soleira) e degrau de fora
    g.collider({X0, 0.f, Z0}, {X1 - X0, cy, iz0 - Z0});
    g.collider({X0, 0.f, iz0}, {ix0 - X0, cy, zw - iz0});
    g.collider({ix1, 0.f, iz0}, {X1 - ix1, cy, zw - iz0});
    g.collider({ix0, 0.f, zi}, {dx0 - ix0, cy, t});
    g.collider({dx1, 0.f, zi}, {ix1 - dx1, cy, t});
    g.collider({dx0, dy1, zi}, {dx1 - dx0, cy - dy1, t});
    g.collider({X0, cy, Z0}, {X1 - X0, top - cy, Z1 - Z0});
    if (fy > 0.01f) g.collider({ix0, 0.f, iz0}, {ix1 - ix0, fy, zw - iz0});
    if (c.dy > 0.05f) g.collider({o.x + c.dx0 * s.x, 0.f, zw}, {(c.dx1 - c.dx0) * s.x, c.dy * s.y, std::max(0.05f, (c.dz - c.pz) * s.z)});
    // degraus de fora até o beco, se o chão na frente da porta é mais baixo que o piso
    if (chao) {
        const float drop = std::max(0.f, -chao((dx0 + dx1) * 0.5f, Z1 + 0.4f));
        if (drop > 0.12f) {
            MeshBuilder& cc = g[Mat::Concrete];
            cc.color = glm::vec4(1.f); cc.uvTile = {1.f, 1.f};
            const int n = std::min(3, int(std::ceil(drop / 0.36f)));
            for (int k = 1; k < n + 1; ++k) {
                const float yTop = -drop * k / (n + 1.f) + 0.0f, zA = Z1 + 0.32f * (k - 1);
                cc.box({dx0 - 0.15f, -drop - 0.3f, zA}, {dx1 - dx0 + 0.3f, yTop + drop + 0.3f, 0.32f});
                g.collider({dx0 - 0.15f, -drop - 0.3f, zA}, {dx1 - dx0 + 0.3f, yTop + drop + 0.3f, 0.32f});
            }
        }
    }
    // batente de madeira (cobre a espessura da parede no vão) e a folha da porta
    {
        DetailScope ds(g);
        MeshBuilder& wd = g[Mat::Wood];
        wd.color = srgb(120, 85, 55); wd.uvTile = {1.f, 1.f};
        const float f = 0.07f, z = zi - 0.01f, dz = t + 0.04f;
        wd.box({dx0 - f, fy, z}, {f, dy1 + f - fy, dz});
        wd.box({dx1, fy, z}, {f, dy1 + f - fy, dz});
        wd.box({dx0 - f, dy1, z}, {dx1 - dx0 + 2.f * f, f, dz});
        if (fy > 0.01f) {
            MeshBuilder& cc = g[Mat::Concrete];
            cc.color = glm::vec4(1.f); cc.uvTile = {1.f, 1.f};
            cc.box({dx0, 0.f, zi}, {dx1 - dx0, fy, zw - zi + 0.02f});
        }
    }
    g.door({dx0, fy, zw - t * 0.5f}, dx1 - dx0, dy1 - fy, 0);
    if (chao) gPortas.push_back({g.origin, g.yaw, (dx0 + dx1) * 0.5f, dx1 - dx0, zw, zi - iz0, fy, Z1});
    // por dentro (só de perto): reboco nas 4 paredes, piso cerâmico, teto e móveis
    InteriorScope in(g);
    MeshBuilder& pl = g[Mat::Plaster];
    static const glm::vec4 tons[4] = {srgb(232, 224, 208), srgb(214, 228, 222), srgb(236, 220, 205), srgb(222, 222, 234)};
    pl.color = tons[r.irange(0, 3)]; pl.uvTile = {2.f, 2.f};
    const float v = 0.02f, h = cy - fy;
    pl.box({ix0, fy, iz0 - v}, {ix1 - ix0, h, v});                      // fundo
    pl.box({ix0 - v, fy, iz0}, {v, h, zi - iz0});                        // esquerda
    pl.box({ix1, fy, iz0}, {v, h, zi - iz0});                            // direita
    pl.box({ix0, fy, zi}, {dx0 - ix0, h, v});                            // frente, dos lados do vão
    pl.box({dx1, fy, zi}, {ix1 - dx1, h, v});
    pl.box({dx0, dy1, zi}, {dx1 - dx0, h - (dy1 - fy), v});
    pl.box({ix0, cy, iz0}, {ix1 - ix0, v, zi - iz0});                    // teto
    MeshBuilder& ce = g[Mat::Ceramic];
    ce.color = glm::vec4(1.f); ce.uvTile = {2.f, 2.f};
    ce.box({ix0, fy - 0.03f, iz0}, {ix1 - ix0, 0.03f + 0.005f, zi - iz0});
    // móveis encostados no fundo, longe da porta (com colisão): cama de um lado, mesa ou armário do outro
    MeshBuilder& mv = g[Mat::Painted];
    mv.uvTile = {0.f, 0.f};
    const glm::vec4 madeira = srgb(110, 75, 45);
    const bool portaEsq = (dx0 + dx1) * 0.5f < (ix0 + ix1) * 0.5f;
    const float largura = ix1 - ix0, fundo = zi - iz0;
    if (fundo > 2.6f && largura > 2.4f) {
        const float bx = portaEsq ? ix1 - 1.0f : ix0 + 0.05f;  // cama do lado oposto à porta
        mv.color = madeira; mv.box({bx, fy, iz0 + 0.05f}, {0.95f, 0.4f, 1.9f});
        mv.color = srgb(230, 225, 210); mv.box({bx + 0.03f, fy + 0.4f, iz0 + 0.08f}, {0.89f, 0.14f, 1.84f});
        g.collider({bx, fy, iz0 + 0.05f}, {0.95f, 0.55f, 1.9f});
        const float mx0 = portaEsq ? ix0 + 0.1f : ix1 - 0.95f;
        if (std::abs((mx0 + 0.425f) - (dx0 + dx1) * 0.5f) > 0.3f || fundo > 3.4f) {
            mv.color = madeira; mv.box({mx0, fy, iz0 + 0.05f}, {0.85f, 0.75f, 0.55f});
            mv.color = srgb(50, 50, 55); mv.box({mx0 + 0.2f, fy + 0.75f, iz0 + 0.12f}, {0.45f, 0.3f, 0.06f});  // tv
            g.collider({mx0, fy, iz0 + 0.05f}, {0.85f, 0.75f, 0.55f});
        }
    }
}

// chao(x, z): o chão naquele ponto (coordenadas da casa) em relação ao piso do térreo (negativo: mais baixo)
void favelaHouse(Geo& g, Rng& r, float w, float d, int floors, float footLow, bool frontOpen,
                 const std::function<float(float, float)>& chao) {
    (void)frontOpen;
    const auto& M = casasMeshy();
    // pilha de modelos (de baixo para cima) com o mesmo número de andares do lote
    int pilha[2] = {-1, -1};
    const float pk = r.f();
    if (floors <= 1) pilha[0] = pk < 0.2f ? CM_Casa1 : pk < 0.32f ? CM_Loja : CM_Casa3;
    else if (floors == 2) { if (pk < 0.4f) pilha[0] = CM_Casa4; else if (pk < 0.7f) pilha[0] = CM_Casa2; else { pilha[0] = CM_Casa3; pilha[1] = CM_Casa3; } }
    else if (floors == 3) { if (pk < 0.4f) pilha[0] = CM_Casa5; else if (pk < 0.7f) { pilha[0] = CM_Casa4; pilha[1] = CM_Casa3; } else { pilha[0] = CM_Casa2; pilha[1] = CM_Casa3; } }
    else { if (pk < 0.35f) { pilha[0] = CM_Casa4; pilha[1] = CM_Casa4; } else if (pk < 0.7f) { pilha[0] = CM_Casa5; pilha[1] = CM_Casa3; } else { pilha[0] = CM_Casa2; pilha[1] = CM_Casa4; } }
    floors = kAndaresModelo[pilha[0]] + (pilha[1] >= 0 ? kAndaresModelo[pilha[1]] : 0);
    const bool aberta = pilha[1] < 0 && (pilha[0] == CM_Casa1 || pilha[0] == CM_Loja);
    const float andar = 3.f, top = floors * andar;
    // escada externa em Z (lado -X): 2 corredores de 0,9 m; precisa de fundo para o lance + os 2 patamares
    const float lane = 0.9f, band = 2.f * lane + 0.05f;
    bool outsideStairs = !aberta && r.chance(0.5f) && d >= 4.3f && w - band >= 2.8f;
    float drop = 0.f;
    if (outsideStairs && chao) {
        drop = std::max(0.f, -chao(-w / 2 + lane * 0.5f, d / 2 + 0.3f));
        if (drop > 0.5f) outsideStairs = false;  // começo da escada alto demais em relação ao beco
    }
    if (std::getenv("MAPA_ESCADAS")) std::printf("  modelos %d+%d, %d andares, escada Z: %s (%.1f x %.1f)\n", pilha[0], pilha[1], floors, outsideStairs ? "sim" : "não", w, d);
    const float bw = outsideStairs ? w - band : w, bx = outsideStairs ? band * 0.5f : 0.f, bd = d, bz = 0.f;
    const bool brickBase = pilha[0] == CM_Casa1 || pilha[0] == CM_Casa2;
    // fundação até o chão (terreno inclinado)
    {
        MeshBuilder& f = g[brickBase ? Mat::Brick : Mat::Concrete];
        f.color = glm::vec4(1.f); f.uvTile = {1.f, 1.f};
        if (footLow > 0.05f) f.box({-w / 2, -footLow - 0.3f, -d / 2}, {w, footLow + 0.3f, d});
        g.collider({-w / 2, -footLow - 0.3f, -d / 2}, {w, footLow + 0.3f, d});
    }
    // colisão da casa: maciça até a laje; a loja só tem as paredes (a frente é aberta, com dois pilares)
    const float x0 = bx - bw / 2, x1 = bx + bw / 2, z0 = bz - bd / 2, z1 = bz + bd / 2;
    if (pilha[0] == CM_Loja && pilha[1] < 0) {
        const float t = 0.22f;
        g.collider({x0, 0.f, z0}, {bw, top, t});
        g.collider({x0, 0.f, z0}, {t, top, bd});
        g.collider({x1 - t, 0.f, z0}, {t, top, bd});
        g.collider({x0, 0.f, z1 - t}, {0.7f, top, t});
        g.collider({x1 - 0.7f, 0.f, z1 - t}, {0.7f, top, t});
        g.collider({x0, top - 0.5f, z1 - t}, {bw, 0.5f, t});  // verga em cima da porta de enrolar
    } else if (M.size() == CM_Count && M[pilha[0]].temPorta) {
        terreoComPorta(g, r, M[pilha[0]], {x0, 0.f, z0}, {x1, kAndaresModelo[pilha[0]] * andar, z1}, top, chao);
    } else {
        g.collider({x0, 0.f, z0}, {bw, top, bd});
    }
    // modelo de cima com porta recortada (a porta do térreo dele): fica fechada, uma folha de madeira no vão
    if (M.size() == CM_Count && pilha[1] >= 0 && M[pilha[1]].temPorta) {
        const float y = kAndaresModelo[pilha[0]] * andar;
        glm::vec3 s, o;
        escalaModelo(M[pilha[1]], {x0, y, z0}, {x1, y + kAndaresModelo[pilha[1]] * andar, z1}, s, o);
        const CasaModelo& c = M[pilha[1]];
        MeshBuilder& wd = g[Mat::Wood];
        wd.color = srgb(150, 110, 75); wd.uvTile = {1.f, 1.f};
        wd.box({o.x + c.px0 * s.x, o.y + c.py0 * s.y, o.z + c.pz * s.z - 0.1f}, {(c.px1 - c.px0) * s.x, (c.py1 - c.py0) * s.y, 0.08f});
    }
    glm::vec4 cores[2] = {corCasa(r), glm::vec4(1.f)};
    cores[1] = r.chance(0.5f) ? cores[0] : corCasa(r);
    {
        DetailScope houseDetail(g);  // casa completa só de perto; de longe vale o bloco simples (no fim)
        MeshBuilder& m = g[Mat::Casas];
        m.uvTile = {0.f, 0.f};
        if (M.size() == CM_Count) {
            float y = 0.f;
            for (int k = 0; k < 2 && pilha[k] >= 0; ++k) {
                const float h = kAndaresModelo[pilha[k]] * andar;
                casaModelo(m, M[pilha[k]], {x0, y, z0}, {x1, y + h, z1}, h, cores[k]);
                y += h;
            }
        } else {  // sem o arquivo das casas: bloco com a textura de fachada
            MeshBuilder& b = g[Mat::FacadeHouse];
            b.color = cores[0]; b.uvTile = {3.f, 2.85f};
            b.box({x0, 0.f, z0}, {bw, top, bd});
        }
    }
    // escada externa em Z
    if (outsideStairs) {
        if (chao) gEscadasZ.push_back({g.origin, g.yaw, w, d, floors});
        const float xo = -w / 2, xi = -w / 2 + lane + 0.05f;  // corredor de fora e de dentro (colado na casa)
        float Ld = 0.9f, R = d - 2.f * Ld;
        if (R > 3.f) { Ld = (d - 3.f) * 0.5f; R = 3.f; }
        const float zF = d / 2, zB = -d / 2;
        MeshBuilder& c = g[Mat::Concrete];
        c.color = glm::vec4(1.f); c.uvTile = {1.f, 1.f};
        // começo: piso no chão na frente do corredor de fora (e um degrau se o beco é mais baixo)
        c.box({xo, -footLow - 0.3f, zF - Ld}, {lane, footLow + 0.3f, Ld});
        g.collider({xo, -footLow - 0.3f, zF - Ld}, {lane, footLow + 0.3f, Ld});
        if (drop > 0.08f) {
            c.box({xo, -drop - 0.3f, zF}, {lane, 0.3f + drop * 0.5f, 0.32f});
            g.collider({xo, -drop - 0.3f, zF}, {lane, 0.3f + drop * 0.5f, 0.32f});
        }
        for (int f = 0; f < floors; ++f) {
            const float y0 = f * andar;
            lanceEscada(g, xo, lane, y0, zF - Ld, zB + Ld, andar * 0.5f);              // sobe para o fundo
            c.box({xo, y0 + andar * 0.5f - 0.2f, zB}, {band, 0.2f, Ld});                  // patamar do fundo
            g.collider({xo, y0 + andar * 0.5f - 0.2f, zB}, {band, 0.2f, Ld});
            lanceEscada(g, xi, lane, y0 + andar * 0.5f, zB + Ld, zF - Ld, andar * 0.5f);  // vira e sobe para a frente
            c.box({xo, y0 + andar - 0.2f, zF - Ld}, {band, 0.2f, Ld});                   // patamar da frente
            g.collider({xo, y0 + andar - 0.2f, zF - Ld}, {band, 0.2f, Ld});
            // guarda-corpo (colisão): lado de fora, entre os corredores, fundo e frente do patamar de cima
            g.collider({xo - 0.06f, y0, zB}, {0.06f, andar + 1.f, d});
            g.collider({xo + lane, y0 - 0.2f, zB + Ld}, {0.05f, andar + 1.2f, R});
            g.collider({xo, y0 + andar * 0.5f, zB - 0.06f}, {band, 1.f, 0.06f});
            g.collider({xo, y0 + andar, zF}, {band, 1.f, 0.06f});
        }
        // pilares nos cantos de fora e o corrimão de ferro (só de perto)
        c.box({xo, -footLow - 0.3f, zB}, {0.2f, top + footLow + 0.3f - 0.2f, 0.2f});
        c.box({xo, -footLow - 0.3f, zF - 0.2f}, {0.2f, top + footLow + 0.3f - 0.2f, 0.2f});
        DetailScope ds(g);
        MeshBuilder& fe = g[Mat::GunMetal];
        fe.color = glm::vec4(1.f); fe.uvTile = {0.f, 0.f};
        auto barra = [&](glm::vec3 a, glm::vec3 b) { segBox(fe, a, b, 0.025f); };
        for (int f = 0; f < floors; ++f) {
            const float y0 = f * andar, yM = y0 + andar * 0.5f, yT = y0 + andar;
            const float xm = xo + lane + 0.025f;
            barra({xo + 0.03f, y0 + 1.f, zF - Ld}, {xo + 0.03f, yM + 1.f, zB + Ld});        // lance de fora
            barra({xm, y0 + 1.f, zF - Ld}, {xm, yM + 1.f, zB + Ld});
            barra({xm, yM + 1.f, zB + Ld}, {xm, yT + 1.f, zF - Ld});                        // lance de dentro
            barra({xo + 0.03f, yM + 1.f, zB + 0.03f}, {xo + band, yM + 1.f, zB + 0.03f});  // patamar do fundo
            barra({xo + 0.03f, yM + 1.f, zB + 0.03f}, {xo + 0.03f, yM + 1.f, zB + Ld});
            barra({xo + 0.03f, yT + 1.f, zF - 0.03f}, {xo + band, yT + 1.f, zF - 0.03f});  // patamar da frente
            barra({xo + 0.03f, yT + 1.f, zF - Ld}, {xo + 0.03f, yT + 1.f, zF - 0.03f});
            for (glm::vec3 p : {glm::vec3(xo + 0.03f, y0, zF - Ld), glm::vec3(xo + 0.03f, yM, zB + Ld), glm::vec3(xm, yM, zB + Ld),
                                glm::vec3(xm, yT, zF - Ld), glm::vec3(xo + 0.03f, yM, zB + 0.03f), glm::vec3(xo + band - 0.03f, yM, zB + 0.03f),
                                glm::vec3(xo + 0.03f, yT, zF - 0.03f), glm::vec3(xo + band - 0.03f, yT, zF - 0.03f)})
                barra(p, p + glm::vec3(0.f, 1.f, 0.f));
        }
    }
    if (aberta) {  // casa sem laje (paredes de tijolo / loja): sem coisas em cima
        FarScope fs(g);
        MeshBuilder& wf = g[brickBase ? Mat::BrickWindow : Mat::FacadeHouse];
        wf.color = brickBase ? glm::vec4(1.f) : cores[0];
        wf.uvTile = brickBase ? glm::vec2(2.5f, 2.7f) : glm::vec2(3.f, 2.85f);
        wf.box({x0, 0.f, z0}, {bw, top, bd}, 4);
        return;
    }
    // laje: caixa d'água, telhado de fibrocimento, varal, antena, parabólica, vergalhões
    DetailScope ds(g);
    MeshBuilder& p = g[Mat::Painted];
    p.uvTile = {0.f, 0.f};
    // caixa d'água: com escada externa (lado -X), sempre do outro lado (não tapa a subida)
    const bool txMais = r.chance(0.5f) || outsideStairs;
    float tx = txMais ? bx + bw / 2 - 0.8f : bx - bw / 2 + 0.8f, tz = bz - bd / 2 + 0.8f;
    if (r.chance(0.85f)) {
        MeshBuilder& c = g[Mat::Concrete];
        c.color = glm::vec4(1.f); c.uvTile = {1.f, 1.f};
        c.box({tx - 0.7f, top, tz - 0.7f}, {1.4f, 0.25f, 1.4f});
        buildWaterTank(p, {tx, top + 0.25f, tz});
        g.collider({tx - 0.7f, top, tz - 0.7f}, {1.4f, 1.2f, 1.4f});
    }
    if (r.chance(0.35f)) {  // meia-água de telha ondulada em cima de parte da laje
        MeshBuilder& t = g[Mat::Corrugated];
        t.color = glm::vec4(1.f); t.uvTile = {2.f, 2.f};
        float ax0 = bx - bw / 2, ax1 = bx + bw / 2, az0 = bz + bd * 0.05f, az1 = bz + bd / 2;
        float y0 = top + 2.2f, y1 = top + 1.9f;
        t.quad({ax0, y0, az0}, {ax0, y1, az1}, {ax1, y1, az1}, {ax1, y0, az0});
        MeshBuilder& m = g[Mat::Wood];
        m.color = glm::vec4(1.f); m.uvTile = {0.f, 0.f};
        for (float x : {ax0 + 0.1f, ax1 - 0.2f}) m.box({x, top, az1 - 0.2f}, {0.1f, 1.9f, 0.1f});
    }
    if (r.chance(0.35f)) {  // varal com roupa
        MeshBuilder& m = g[Mat::GunMetal];
        m.color = glm::vec4(1.f); m.uvTile = {0.f, 0.f};
        glm::vec3 a(bx - bw / 2 + 0.3f, top, bz + 0.3f), b(bx + bw / 2 - 0.3f, top, bz + 0.3f);
        m.box(a - glm::vec3(0.03f, 0, 0.03f), {0.05f, 1.7f, 0.05f});
        m.box(b - glm::vec3(0.03f, 0, 0.03f), {0.05f, 1.7f, 0.05f});
        segBox(m, a + glm::vec3(0, 1.65f, 0), b + glm::vec3(0, 1.65f, 0), 0.015f);
        for (float x = a.x + 0.3f; x < b.x - 0.3f; x += r.range(0.45f, 0.7f)) {
            p.color = favelaPaint(r);
            p.box({x, top + 1.05f + r.range(0.f, 0.2f), a.z - 0.01f}, {r.range(0.3f, 0.5f), r.range(0.35f, 0.55f), 0.02f});
        }
    }
    if (r.chance(0.3f)) {  // parabólica
        p.color = srgb(220, 220, 215);
        glm::vec3 c(bx + bw / 2 - 0.5f, top + 0.9f, bz + bd / 2 - 0.5f);
        p.cylinder(c, c + glm::vec3(0.2f, 0.12f, 0.25f), 0.45f, 0.05f, 10);
        MeshBuilder& m = g[Mat::GunMetal];
        m.box({c.x - 0.03f, top, c.z - 0.03f}, {0.06f, 0.9f, 0.06f});
    }
    // de longe: bloco com textura de janelas na mesma cor, laje e caixa d'água
    {
        FarScope fs(g);
        const bool tij = brickBase && pilha[1] < 0;
        MeshBuilder& wf = g[tij ? Mat::BrickWindow : Mat::FacadeHouse];
        wf.color = tij ? glm::vec4(1.f) : cores[0];
        wf.uvTile = tij ? glm::vec2(2.5f, 2.7f) : glm::vec2(3.f, 2.85f);
        wf.box({bx - bw / 2, 0.f, bz - bd / 2}, {bw, top, bd}, 4);
        MeshBuilder& c = g[Mat::Concrete];
        c.color = glm::vec4(1.f); c.uvTile = {2.f, 2.f};
        c.box({bx - bw / 2 - 0.05f, top - 0.15f, bz - bd / 2 - 0.05f}, {bw + 0.1f, 0.2f, bd + 0.1f}, 4);
        MeshBuilder& t = g[Mat::Painted];
        t.color = srgb(40, 110, 200); t.uvTile = {0.f, 0.f};
        t.box({tx - 0.55f, top, tz - 0.55f}, {1.1f, 1.f, 1.1f}, 4);
    }
}

// Meio-fio e calçada num pedaço da beira de uma rua (e0..e1 na beira do asfalto, n0/n1 apontando para o lado da
// calçada): meio-fio de concreto 15 cm acima do asfalto e 22 cm de largura, calçada atrás dele com larg metros e a borda
// de trás descendo até o chão. Colisão: uma caixa inclinada por pedaço com o topo na altura da calçada.
void calcadaPedaco(Geo& g, const HeightFn& H, glm::vec2 e0, glm::vec2 e1, glm::vec2 n0, glm::vec2 n1, float larg) {
    const float hc = 0.15f, mf = 0.22f;
    auto alto = [&](glm::vec2 q) { return H(q.x, q.y) + 0.06f + hc; };
    const glm::vec2 c0 = e0 + n0 * mf, c1 = e1 + n1 * mf, i0 = e0 + n0 * larg, i1 = e1 + n1 * larg;
    const glm::vec3 E0(e0.x, alto(e0), e0.y), E1(e1.x, alto(e1), e1.y);
    const glm::vec3 C0(c0.x, alto(e0), c0.y), C1(c1.x, alto(e1), c1.y);
    const glm::vec3 I0(i0.x, std::max(alto(e0), H(i0.x, i0.y) + 0.03f), i0.y), I1(i1.x, std::max(alto(e1), H(i1.x, i1.y) + 0.03f), i1.y);
    auto quadCima = [](MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {  // vira para cima
        if (glm::cross(b - a, d - a).y < 0.f) m.quad(a, d, c, b); else m.quad(a, b, c, d);
    };
    MeshBuilder& mfio = g[Mat::Concrete];
    mfio.color = glm::vec4(0.92f, 0.92f, 0.9f, 1.f); mfio.uvTile = {0.f, 0.f};
    quadCima(mfio, E0, E1, C1, C0);
    // face do meio-fio virada para o asfalto (do asfalto até o topo)
    const glm::vec3 B0 = E0 - glm::vec3(0.f, hc + 0.08f, 0.f), B1 = E1 - glm::vec3(0.f, hc + 0.08f, 0.f);
    const glm::vec3 fora3 = glm::vec3(-n0.x, 0.f, -n0.y);
    if (glm::dot(glm::cross(E1 - E0, B0 - E0), fora3) > 0.f) mfio.quad(E0, E1, B1, B0); else mfio.quad(E0, B0, B1, E1);
    MeshBuilder& cal = g[Mat::Sidewalk];
    cal.color = glm::vec4(1.f); cal.uvTile = {0.f, 0.f};
    const float L = glm::length(e1 - e0);
    glm::vec2 uvc[4] = {{0.f, 0.f}, {L / 2.f, 0.f}, {L / 2.f, larg / 2.f}, {0.f, larg / 2.f}};
    if (glm::cross(C1 - C0, I0 - C0).y < 0.f) { glm::vec2 u2[4] = {uvc[0], uvc[3], uvc[2], uvc[1]}; cal.quad(C0, I0, I1, C1, u2); }
    else cal.quad(C0, C1, I1, I0, uvc);
    // borda de trás descendo até o chão (onde o morro é mais baixo que a calçada)
    const glm::vec3 D0(i0.x, H(i0.x, i0.y) - 0.3f, i0.y), D1(i1.x, H(i1.x, i1.y) - 0.3f, i1.y);
    const glm::vec3 tras3(n0.x, 0.f, n0.y);
    if (glm::dot(glm::cross(I1 - I0, D0 - I0), tras3) > 0.f) cal.quad(I0, I1, D1, D0); else cal.quad(I0, D0, D1, I1);
    // colisão: caixa inclinada ao longo do pedaço (topo na altura da calçada no meio da largura)
    const glm::vec2 cm = (e0 + e1 + i0 + i1) * 0.25f, u = glm::normalize(e1 - e0);
    const float hA = alto(e0), hB = alto(e1), pitch = std::atan2(hB - hA, L);
    const float yaw = std::atan2(u.x, u.y);
    // (direto na lista: place() começaria uma peça nova do mapa editável a cada pedaço)
    g.colliders.push_back({glm::vec3(cm.x, (hA + hB) * 0.5f - 0.25f, cm.y), glm::vec3(larg * 0.5f, 0.25f, L * 0.5f + 0.02f), yaw, -pitch});
}

void genFavela(Engine* e, Rng& r, glm::vec3& spawn, float& spawnYaw) {
    gCasasArquivo = kitPath(e, "mapa/casas.bin");
    gEscadasZ.clear(); gPortas.clear();
    const float half = 130.f;
    const uint32_t seed = e->mapSeed;
    HeightFn H = [seed](float x, float z) { return favelaHeight(x, z, seed); };
    const FavelaPad* pads = favelaPads(seed);
    // chão (malha de 1 m + heightfield). Dica do shader: chão batido no platô e nas ruas, mata nas encostas
    {
        e->chunks.emplace_back();
        TerrainChunk& c = e->chunks.back();
        c.used = true;
        std::vector<Vertex> v; std::vector<uint32_t> idx;
        const int res = 220;
        // chão de dentro da favela: concreto na maior parte, com manchas de terra batida e de grama (uns 15 a 25 m),
        // como os terrenos baldios e os quintais entre as casas. mancha: 0 concreto, 1 sem concreto; grama: 0 terra, 1 grama
        auto manchas = [seed](float x, float z) {
            const float q = fbm(x * 0.045f + 3.7f, z * 0.045f - 1.3f, 3, seed + 31u);
            const float tipo = fbm(x * 0.03f - 8.1f, z * 0.03f + 5.2f, 2, seed + 47u);
            const float centro = 1.f - smooth01(12.f, 22.f, glm::length(glm::vec2(x, z - 6.f)));  // largo do meio: concreto
            return glm::vec2(smooth01(0.53f, 0.6f, q) * (1.f - centro), smooth01(0.48f, 0.56f, tipo));
        };
        std::function<glm::vec3(float, float)> hint = [manchas](float x, float z) {
            float s = favelaEdge(x, z);
            float town = 1.f - smooth01(1.4f, 1.5f, s);
            float road = (1.f - smooth01(5.f, 7.f, std::abs(x))) * smooth01(50.f, 56.f, z);
            float forest = smooth01(1.62f, 1.72f, s) * (1.f - road);
            const glm::vec2 m = manchas(x, z);
            town *= 1.f - m.x * m.y * (1.f - smooth01(1.3f, 1.4f, s));  // na grama, sem a dica de chão batido
            return glm::vec3(std::max(town, road), forest, 0.f);
        };
        terrainMesh(v, idx, -half, -half, 2 * half, res, H, &c.heights, &hint);  // (só as alturas da colisão, em 1,2 m)
        addHeightfield(e, c, -half, -half, 2 * half, res);
        // Desenho: 5x5 pedaços, cada um em 3 versões (completa perto, metade e um quarto dos triângulos longe).
        // Antes era uma malha só de 97 mil triângulos desenhada inteira (até o que fica atrás da câmera).
        // A borda de cada pedaço desce 60 cm (saia): onde um pedaço detalhado encosta num simples não abre fresta.
        const int N = 5, sub = res / N;              // 44 células por pedaço
        const float csz = 2 * half / N;
        static const float kLodDist[3] = {85.f, 200.f, 1e30f};  // (o motor multiplica pelo nível: Leve 34 m / 80 m)
        for (int cj = 0; cj < N; ++cj)
            for (int ci = 0; ci < N; ++ci)
                for (int l = 0; l < 3; ++l) {
                    const int r2 = sub >> l;
                    terrainMesh(v, idx, -half + ci * csz, -half + cj * csz, csz, r2, H, nullptr, &hint);
                    // as versões simples ficam um pouco abaixo: com menos pontos, o chão "esticado" subiria por cima
                    // do cimentado e dos pisos (manchas verdes de longe)
                    if (l > 0) for (Vertex& x : v) x.pos.y -= l == 1 ? 0.18f : 0.4f;
                    // dentro da favela o chão é concreto (sem grama): vai no alfa da cor (o shader do terreno lê)
                    // (com manchas de terra e de grama; perto da borda, onde começa a rua, volta a ser chão batido)
                    for (Vertex& x : v) {
                        const float dentro = 1.f - smooth01(1.36f, 1.46f, favelaEdge(x.pos.x, x.pos.z));
                        x.color.a = 1.f - dentro * (1.f - manchas(x.pos.x, x.pos.z).x);
                    }
                    const uint32_t W = uint32_t(r2 + 1);
                    auto saia = [&](uint32_t a, uint32_t b) {  // vira para os dois lados (não importa de onde se olha)
                        const uint32_t base = uint32_t(v.size());
                        for (uint32_t k : {a, b}) { Vertex x = v[k]; x.pos.y -= 0.6f; v.push_back(x); }
                        for (uint32_t k : {a, b, base, b, base + 1, base, a, base, b, b, base, base + 1}) idx.push_back(k);
                    };
                    for (uint32_t k = 0; k + 1 < W; ++k) {
                        saia(k, k + 1);                                  // borda de baixo
                        saia((W - 1) * W + k, (W - 1) * W + k + 1);      // de cima
                        saia(k * W, (k + 1) * W);                        // esquerda
                        saia(k * W + W - 1, (k + 1) * W + W - 1);        // direita
                    }
                    const MeshId m = e->renderer.createMesh(v.data(), uint32_t(v.size()), idx.data(), uint32_t(idx.size()), false);
                    const Scene::Handle h = addMeshObject(e, "Morro", m, e->mats[int(Mat::Terrain)], glm::vec3(0.f), glm::vec3(1.f), glm::vec3(0.f), false);
                    if (GameObject* go = e->scene.get(h); go && go->meshRenderer) {
                        go->meshRenderer->castShadows = false;  // só recebe sombra
                        go->meshRenderer->lodNear = l == 0 ? 0.f : kLodDist[l - 1];
                        go->meshRenderer->lodFar = kLodDist[l];
                    }
                    c.objects.push_back(h);
                }
        c.cx = 1 << 20;  // fora da grade do mundo infinito
    }
    Cells cells(30.f, 2);
    cells.detailFar = 85.f;  // casas completas até 85 m; depois, blocos simples
    std::vector<BoxCollider> treeBoxes;
    // Sem árvores, arbustos e capim (mapa leve para celular fraco). Onde havia plantas, os sorteios continuam
    // sendo feitos para o resto do mapa (vans, carros, entulho) ficar no mesmo lugar de antes.

    // ---- rotas principais (escadarias de concreto pelos becos) ----
    const auto& routes = favelaRoutes();
    const auto& entries = favelaEntries(seed);
    auto nearRoute = [&](glm::vec2 p, float w) {
        for (const auto& rt : routes)
            for (size_t i = 0; i + 1 < rt.size(); ++i) { float t; if (segDist2(p, rt[i], rt[i + 1], t) < w) return true; }
        return false;
    };
    {
        // Degraus das escadarias, cada um na célula do mapa onde está (antes era um objeto só com todos os degraus,
        // sempre desenhado inteiro). Perto: o degrau (sem a face de baixo, enterrada); longe: um degrau grosso a cada
        // 1,8 m (4 vezes menos triângulos). O que fica atrás da câmera nem é desenhado.
        std::set<Geo*> stepStarted;
        auto stepGeo = [&](glm::vec3 p) -> Geo& {
            Geo& gs = cells.at(p);
            if (stepStarted.insert(&gs).second) gs.place(glm::vec3(0.f), 0.f);
            return gs;
        };
        auto stepMesh = [](Geo& gs) -> MeshBuilder& {
            MeshBuilder& m = gs[Mat::Concrete];
            m.color = glm::vec4(1.f); m.uvTile = {1.f, 1.f};
            return m;
        };
        std::set<Geo*> railStarted;
        for (size_t ri = 0; ri < routes.size(); ++ri)
            for (size_t i = 0; i + 1 < routes[ri].size(); ++i) {
                const auto& rt = routes[ri];
                glm::vec2 a = rt[i], b = rt[i + 1], dir = glm::normalize(b - a);
                float L = glm::length(b - a), yaw = std::atan2(dir.x, dir.y);
                // degrau seguindo o morro (sem o fundo): onde é íngreme o degrau fica mais curto, para o espelho não
                // passar de ~20 cm (com 45 cm fixos, o morro íngreme dava degraus de 30 cm)
                for (float s = 0.f; s < L;) {
                    const glm::vec2 q0 = a + dir * s, q1 = a + dir * std::min(L, s + 0.45f);
                    const float incl = std::abs(H(q1.x, q1.y) - H(q0.x, q0.y)) / std::max(0.05f, glm::length(q1 - q0));
                    const float passo = std::clamp(0.19f / std::max(incl, 1e-3f), 0.26f, 0.45f);
                    glm::vec2 q = a + dir * (s + passo * 0.5f);
                    const glm::vec3 p(q.x, H(q.x, q.y) - 0.35f, q.y);
                    Geo& gs = stepGeo(p);
                    DetailScope ds(gs);
                    yawBox(stepMesh(gs), p, {2.8f, 0.42f, passo + 0.02f}, yaw, 4);
                    s += passo;
                }
                for (float s = 0.f; s < L; s += 1.8f) {  // de longe
                    const float len = std::min(1.8f, L - s);
                    glm::vec2 q = a + dir * (s + len * 0.5f);
                    const glm::vec3 p(q.x, H(q.x, q.y) - 0.35f, q.y);
                    Geo& gs = stepGeo(p);
                    FarScope fs(gs);
                    yawBox(stepMesh(gs), p, {2.8f, 0.42f, len + 0.02f}, yaw, 4);
                }
                // corrimão de ferro onde a escadaria é íngreme
                glm::vec2 side(-dir.y, dir.x);
                glm::vec3 prevTop(0.f);
                bool havePrev = false;
                for (float s = 0.5f; s < L - 0.5f; s += 2.f) {
                    glm::vec2 q = a + dir * s, q2 = a + dir * std::min(L, s + 2.f);
                    float steep = std::abs(H(q2.x, q2.y) - H(q.x, q.y)) / 2.f;
                    glm::vec2 pp = q + side * 1.3f;
                    glm::vec3 base(pp.x, H(pp.x, pp.y), pp.y), topP = base + glm::vec3(0, 0.95f, 0);
                    if (steep < 0.25f) { havePrev = false; continue; }
                    Geo& gr = cells.at(base);
                    if (railStarted.insert(&gr).second) gr.place(glm::vec3(0.f), 0.f);
                    DetailScope ds(gr);
                    MeshBuilder& rm = gr[Mat::GunMetal];
                    rm.color = glm::vec4(1.f); rm.uvTile = {0.f, 0.f};
                    rm.box(base - glm::vec3(0.025f, 0.f, 0.025f), {0.05f, 0.95f, 0.05f});
                    if (havePrev) segBox(rm, prevTop, topP, 0.045f);
                    prevTop = topP; havePrev = true;
                }
            }
    }
    // ---- postes com fiação ----
    {
        std::vector<glm::vec3> poles;
        std::vector<glm::vec2> poleSide;  // de que lado da escadaria o poste está
        for (size_t ri = 0; ri < routes.size(); ++ri)
            for (size_t i = 0; i + 1 < routes[ri].size(); ++i) {
                const auto& rt = routes[ri];
                glm::vec2 a = rt[i], b = rt[i + 1], dir = glm::normalize(b - a), side(-dir.y, dir.x);
                float L = glm::length(b - a);
                for (float s = 4.f; s < L; s += 16.f) {
                    glm::vec2 q = a + dir * s + side * 1.7f;
                    poles.push_back({q.x, H(q.x, q.y), q.y});
                    poleSide.push_back(side);
                }
            }
        for (size_t k = 0; k < poles.size(); ++k) {
            glm::vec3 p = poles[k];
            Geo& g = cells.at(p);
            g.place(p, 0.f);
            MeshBuilder& c = g[Mat::Concrete];
            c.color = glm::vec4(1.f); c.uvTile = {1.f, 1.f};
            c.cylinder({0, 0, 0}, {0, 8.f, 0}, 0.13f, 0.09f, 8);
            g.collider({-0.15f, 0, -0.15f}, {0.3f, 8.f, 0.3f});
            DetailScope ds(g);
            MeshBuilder& m = g[Mat::GunMetal];
            m.color = glm::vec4(1.f); m.uvTile = {0.f, 0.f};
            m.box({-0.7f, 7.3f, -0.05f}, {1.4f, 0.1f, 0.1f});
            m.box({-0.25f, 6.2f, -0.2f}, {0.5f, 0.6f, 0.4f});  // transformador / caixa de luz
            if (k % 3 != 2) {  // braço com luminária virada para a escadaria
                glm::vec2 to = glm::normalize(glm::vec2(-poleSide[k].x, -poleSide[k].y));
                glm::vec3 arm(to.x * 1.3f, 6.7f, to.y * 1.3f);
                segBox(m, {0.f, 6.3f, 0.f}, arm, 0.06f);
                m.box(arm + glm::vec3(-0.18f, 0.f, -0.18f), {0.36f, 0.1f, 0.36f});
                MeshBuilder& l = g[Mat::Lamp];
                l.color = glm::vec4(1.f); l.uvTile = {0.f, 0.f};
                l.box(arm + glm::vec3(-0.13f, -0.07f, -0.13f), {0.26f, 0.07f, 0.26f});
                g.lamp(arm - glm::vec3(0, 0.25f, 0));
            }
            g.place(glm::vec3(0.f), 0.f);
            if (k + 1 < poles.size() && glm::length(poles[k + 1] - p) < 22.f)
                for (float o : {-0.6f, 0.f, 0.6f}) wire(g[Mat::Polymer], p + glm::vec3(o, 7.35f, 0), poles[k + 1] + glm::vec3(o, 7.35f, 0), 0.6f);
        }
    }

    // ---- casas: lotes em grade, becos entre eles ----
    std::vector<std::pair<glm::vec2, glm::vec2>> lots;  // centro, meio tamanho (para os testes)
    int houseTotal = 0, houseKept = 0;
    const float kHouseThinFrom = 1.12f;   // a partir daqui (fração do raio da favela) as casas ficam mais raras
    const unsigned kHouseThinKeep = 35;   // % das casas que ficam nessa faixa
    const float pitchX = 7.6f, pitchZ = 7.2f;
    for (float gz = -94.f; gz < 92.f; gz += pitchZ)
        for (float gx = -98.f; gx < 98.f; gx += pitchX) {
            glm::vec2 c(gx + pitchX * 0.5f + r.range(-0.3f, 0.3f), gz + pitchZ * 0.5f + r.range(-0.3f, 0.3f));
            float gap = r.range(1.2f, 1.6f);
            float lw = pitchX - gap, ld = pitchZ - gap;
            if (r.chance(0.15f)) lw -= r.range(0.5f, 1.5f);
            // o lote encolhe do lado de uma escadaria/patamar em vez de sumir
            auto fits = [&](glm::vec2 cc, glm::vec2 hh) {
                for (int i = -1; i <= 1; ++i)
                    for (int j = -1; j <= 1; ++j) {
                        glm::vec2 q = cc + glm::vec2(i * hh.x, j * hh.y);
                        if (favelaEdge(q.x, q.y) > 1.4f) return false;  // até a rua de baixo
                        for (int k = 0; k < FP_Count; ++k) if (padDist(pads[k], q.x, q.y) < 1.8f) return false;
                        if (nearRoute(q, 1.65f)) return false;
                        if (std::abs(q.x) < 7.f && q.y > 40.f) return false;  // rua da entrada
                    }
                return true;
            };
            glm::vec2 hs(lw * 0.5f, ld * 0.5f);
            bool ok = fits(c, hs);
            for (int tries = 0; !ok && tries < 8; ++tries) {
                glm::vec2 sh = tries < 4 ? glm::vec2(lw * 0.34f, ld * 0.34f) : glm::vec2(lw * 0.5f, ld * 0.5f);
                int side = tries % 4;
                glm::vec2 h2 = side < 2 ? glm::vec2(hs.x - sh.x * 0.5f, hs.y) : glm::vec2(hs.x, hs.y - sh.y * 0.5f);
                glm::vec2 c2 = c + (side == 0 ? glm::vec2(sh.x * 0.5f, 0) : side == 1 ? glm::vec2(-sh.x * 0.5f, 0)
                                  : side == 2 ? glm::vec2(0, sh.y * 0.5f) : glm::vec2(0, -sh.y * 0.5f));
                if (h2.x > 1.4f && h2.y > 1.4f && fits(c2, h2)) { c = c2; hs = h2; lw = hs.x * 2; ld = hs.y * 2; ok = true; }
            }
            if (!ok || r.chance(0.04f)) continue;
            // casa: base no canto mais alto do terreno; a fundação desce até o mais baixo
            float hs4[4] = {H(c.x - hs.x, c.y - hs.y), H(c.x + hs.x, c.y - hs.y), H(c.x - hs.x, c.y + hs.y), H(c.x + hs.x, c.y + hs.y)};
            float mn = *std::min_element(hs4, hs4 + 4), mx = *std::max_element(hs4, hs4 + 4);
            int floors = r.chance(0.2f) ? 1 : r.chance(0.55f) ? 2 : r.chance(0.7f) ? 3 : 4;
            float yaw = 0.f;
            float pick = r.f();
            if (pick > 0.75f) yaw = 1.5707963f; else if (pick > 0.55f) yaw = -1.5707963f;
            float w = yaw == 0.f ? lw : ld, d = yaw == 0.f ? ld : lw;
            bool frontOpen = true;
            glm::vec3 pos(c.x, mx + 0.05f, c.y);
            // Mapa mais leve: na beirada do morro (longe do miolo onde a partida acontece) só fica parte das casas.
            // A casa que sai é montada numa peça descartada, para os sorteios (e o resto do mapa) não mudarem; o lote
            // fica de chão batido (sem cimento). Igual para todo mundo (online: o mapa é o mesmo em todo aparelho).
            const float edge = favelaEdge(c.x, c.y);
            uint32_t hh = uint32_t(int(c.x * 10.f)) * 73856093u ^ uint32_t(int(c.y * 10.f)) * 19349663u;
            hh ^= hh >> 13; hh *= 0x5bd1e995u; hh ^= hh >> 15;
            const bool keep = edge < kHouseThinFrom || (hh % 100u) < kHouseThinKeep;
            ++houseTotal;
            if (!keep) {
                Geo descarte;
                descarte.place(pos, yaw);
                favelaHouse(descarte, r, w, d, floors, mx - mn + 0.05f, frontOpen, nullptr);
                lots.push_back({c, hs});
                continue;
            }
            ++houseKept;
            Geo& g = cells.at(pos);
            g.place(pos, yaw);
            const auto chao = [&](float lx, float lz) {  // ponto da casa -> altura do terreno ali, em relação ao piso
                const float cy = std::cos(yaw), sy = std::sin(yaw);
                const float wx = pos.x + lx * cy + lz * sy, wz = pos.z - lx * sy + lz * cy;
                return H(wx, wz) - pos.y;
            };
            if (std::getenv("MAPA_ESCADAS")) std::printf("casa em %.1f %.1f %.1f yaw %.2f\n", pos.x, pos.y, pos.z, yaw);
            favelaHouse(g, r, w, d, floors, mx - mn + 0.05f, frontOpen, chao);
            lots.push_back({c, hs});
        }
    if (std::getenv("MAPA_DEBUG")) std::printf("  casas: %d de %d\n", houseKept, houseTotal);

    // (chão dos becos e quintais: o próprio terreno, que dentro da favela é concreto; as encostas são rampas lisas,
    // sem os degrauzinhos de cada metro quadrado que se misturavam com as escadarias)

    // ---- muros de arrimo dos patamares (grafitados) ----
    for (int k = 0; k < FP_Count; ++k) {
        const FavelaPad& P = pads[k];
        Geo& g = cells.at({P.c.x, 0, P.c.y});
        g.place(glm::vec3(0.f), 0.f);
        for (int side = 0; side < 4; ++side) {
            glm::vec2 n = side == 0 ? glm::vec2(0, 1) : side == 1 ? glm::vec2(0, -1) : side == 2 ? glm::vec2(1, 0) : glm::vec2(-1, 0);
            glm::vec2 t(-n.y, n.x);
            float len = side < 2 ? P.half.x * 2.f : P.half.y * 2.f;
            glm::vec2 edge = P.c + n * (side < 2 ? P.half.y : P.half.x);
            for (float s = -len / 2; s < len / 2 - 0.01f; s += 2.f) {
                float segL = std::min(2.f, len / 2 - s);
                glm::vec2 q = edge + t * (s + segL * 0.5f) + n * 0.2f;
                glm::vec2 out = q + n * 2.2f;
                float ho = favelaRaw(out.x, out.y, seed);
                float diff = ho - P.y;
                if (std::abs(diff) < 0.5f) continue;
                if (k == FP_Entrance && side == 0) continue;  // a rua chega por aqui
                bool entry = false;
                for (const PadEntry& en : entries) { float t; if (en.pad == k && segDist2(q, en.a, en.b, t) < 3.2f) entry = true; }
                if (entry) continue;  // passagem da escadaria
                float y0 = std::min(ho, P.y) - 0.6f, y1 = diff < 0.f ? P.y + 0.9f : ho + 0.1f;  // aterro: guarda-corpo de 90 cm
                Mat wm = r.chance(0.55f) ? Mat::Graffiti : r.chance(0.5f) ? Mat::Concrete : Mat::Stone;
                MeshBuilder& m = g[wm];
                m.color = glm::vec4(1.f);
                m.uvTile = wm == Mat::Graffiti ? glm::vec2(4.f, 2.f) : glm::vec2(2.f, 2.f);
                glm::vec3 size(side < 2 ? segL : 0.4f, y1 - y0, side < 2 ? 0.4f : segL);
                glm::vec3 mnp(q.x - size.x / 2, y0, q.y - size.z / 2);
                m.box(mnp, size);
                g.collider(mnp, size);
                // grafite no lado que aparece (aterro: por fora; corte: virado para o patamar)
                float vis = diff < 0.f ? P.y + 0.9f - ho : ho - P.y;
                auto wallAt = [&](float off) {  // vizinho também tem muro do mesmo tipo?
                    glm::vec2 o2 = q + t * off + n * 2.2f;
                    float d2 = favelaRaw(o2.x, o2.y, seed) - P.y;
                    return std::abs(d2) >= 0.5f && (d2 < 0.f) == (diff < 0.f) && std::abs(s + segL * 0.5f + off) < len / 2;
                };
                if (vis > 1.2f && segL > 1.9f && wallAt(-2.f) && wallAt(2.f) && r.chance(0.4f)) {
                    float mw = std::min(3.6f, (vis - 0.2f) * 2.f);
                    glm::vec3 nn = diff < 0.f ? glm::vec3(n.x, 0, n.y) : glm::vec3(-n.x, 0, -n.y);
                    glm::vec3 face = glm::vec3(q.x, 0, q.y) + nn * 0.2f;
                    float cy = diff < 0.f ? (ho + P.y + 0.9f) * 0.5f : (P.y + ho) * 0.5f;
                    muralQuad(g, r.irange(0, kMuralCount - 1), {face.x, cy, face.z}, nn, std::min(mw, 2.f * 1.95f));
                }
            }
        }
    }

    // ---- campinho de futebol: gramado com linhas, traves com rede e alambrado em volta ----
    {
        const FavelaPad& P = pads[FP_Field];
        glm::vec3 c(P.c.x, P.y, P.c.y);
        Geo& g = cells.at(c);
        g.place(c, 0.f);
        MeshBuilder& b = g[Mat::Concrete];
        b.color = glm::vec4(1.f); b.uvTile = {2.f, 2.f};
        b.box({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        g.collider({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        MeshBuilder& q = g[Mat::Court];
        glm::vec2 uv[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        q.quad({-14, 0.07f, 7.5f}, {14, 0.07f, 7.5f}, {14, 0.07f, -7.5f}, {-14, 0.07f, -7.5f}, uv);
        MeshBuilder& wpost = g[Mat::Painted];
        wpost.color = srgb(240, 240, 240); wpost.uvTile = {0.f, 0.f};
        MeshBuilder& net = g[Mat::ChainLink];
        net.color = glm::vec4(1.f); net.uvTile = {1.f, 1.f};
        for (float sx : {-1.f, 1.f}) {
            float x = sx * 13.f;
            for (float z : {-1.5f, 1.5f}) wpost.box({x - 0.06f, 0.05f, z - 0.06f}, {0.12f, 2.f, 0.12f});
            wpost.box({x - 0.06f, 2.f, -1.56f}, {0.12f, 0.12f, 3.12f});
            float back = x + sx * 1.f;
            net.box({std::min(x, back), 0.05f, -1.5f}, {1.f, 2.05f, 3.f}, sx > 0 ? 1 : 2);  // rede (sem a face da boca)
            g.collider({sx > 0 ? x + 0.9f : back, 0.05f, -1.5f}, {0.12f, 2.f, 3.f});
        }
        // alambrado de 4 m com portões no lado sul (onde chegam as escadarias)
        MeshBuilder& post = g[Mat::GunMetal];
        post.color = glm::vec4(1.f); post.uvTile = {0.f, 0.f};
        const float fh = 4.f, hx = P.half.x - 0.5f, hz = P.half.y - 0.5f;
        auto fence = [&](glm::vec2 a, glm::vec2 b2) {
            glm::vec2 d = b2 - a;
            float L = glm::length(d);
            for (float s = 0.f; s < L - 0.01f; s += 3.f) {
                float l = std::min(3.f, L - s);
                glm::vec2 p0 = a + d / L * s, p1 = a + d / L * (s + l);
                glm::vec2 mn = glm::min(p0, p1), mx = glm::max(p0, p1);
                // gates: aberturas onde chegam as rotas
                glm::vec2 mid = (p0 + p1) * 0.5f;
                if (std::abs(mid.y - hz) < 0.1f && (std::abs(mid.x + 8.f) < 1.6f || std::abs(mid.x - 10.f) < 1.6f)) continue;
                if (std::abs(mid.y + hz) < 0.1f && std::abs(mid.x) < 1.6f) continue;   // portão norte
                if (std::abs(mid.x - hx) < 0.1f && std::abs(mid.y - 1.f) < 1.6f) continue;  // portão leste
                net.box({mn.x - 0.01f, 0.f, mn.y - 0.01f}, {mx.x - mn.x + 0.02f, fh, mx.y - mn.y + 0.02f});
                g.collider({mn.x - 0.03f, 0.f, mn.y - 0.03f}, {mx.x - mn.x + 0.06f, fh, mx.y - mn.y + 0.06f});
                post.box({p0.x - 0.04f, 0.f, p0.y - 0.04f}, {0.08f, fh + 0.1f, 0.08f});
                segBox(post, {p0.x, fh, p0.y}, {p1.x, fh, p1.y}, 0.05f);
            }
        };
        fence({-hx, -hz}, {hx, -hz});
        fence({hx, -hz}, {hx, hz});
        fence({hx, hz}, {-hx, hz});
        fence({-hx, hz}, {-hx, -hz});
        // arquibancada de concreto no lado leste (fora do alambrado não cabe: fica dentro, atrás da linha)
        MeshBuilder& a = g[Mat::Concrete];
        for (int k = 0; k < 2; ++k) {
            a.box({14.6f + k * 0.0f, 0.f, -6.f}, {0.6f, 0.45f * (k + 1), 12.f});
            g.collider({14.6f, 0.f, -6.f}, {0.6f, 0.45f * (k + 1), 12.f});
        }
    }

    // ---- área alta (mirante): laje com guarda-corpo, banco e torre de antena ----
    {
        const FavelaPad& P = pads[FP_High];
        glm::vec3 c(P.c.x, P.y, P.c.y);
        Geo& g = cells.at(c);
        g.place(c, 0.f);
        MeshBuilder& b = g[Mat::Concrete];
        b.color = glm::vec4(1.f); b.uvTile = {2.f, 2.f};
        b.box({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        g.collider({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        MeshBuilder& m = g[Mat::GunMetal];
        m.color = glm::vec4(1.f); m.uvTile = {0.f, 0.f};
        // torre treliçada de 18 m
        glm::vec3 t0(-P.half.x + 2.f, 0.05f, -P.half.y + 2.f);
        for (int k = 0; k < 4; ++k) {
            glm::vec3 a = t0 + glm::vec3(k & 1 ? 1.2f : -1.2f, 0, k & 2 ? 1.2f : -1.2f);
            segBox(m, a, t0 + glm::vec3(k & 1 ? 0.2f : -0.2f, 18.f, k & 2 ? 0.2f : -0.2f), 0.08f);
        }
        for (float h = 1.5f; h < 18.f; h += 1.5f) {
            float s = 1.2f - h / 18.f * 1.0f;
            for (int k = 0; k < 4; ++k) {
                glm::vec3 a = t0 + glm::vec3((k == 0 || k == 3) ? -s : s, h, k < 2 ? -s : s);
                glm::vec3 b2 = t0 + glm::vec3((k == 0 || k == 1) ? s : -s, h, (k == 1 || k == 2) ? s : -s);
                segBox(m, a, b2, 0.04f);
            }
        }
        g.collider(t0 - glm::vec3(1.3f, 0, 1.3f), {2.6f, 18.f, 2.6f});
        MeshBuilder& w = g[Mat::Wood];
        w.color = glm::vec4(1.f); w.uvTile = {0.f, 0.f};
        for (int k = 0; k < 2; ++k) {
            float z = 1.f + k * 3.f;
            w.box({2.f, 0.45f, z}, {2.f, 0.06f, 0.5f});
            m.box({2.1f, 0.f, z + 0.2f}, {0.06f, 0.45f, 0.06f});
            m.box({3.8f, 0.f, z + 0.2f}, {0.06f, 0.45f, 0.06f});
        }
    }

    // ---- praça das crianças: chão de terra, balanço, escorregador, gangorra, gira-gira, bancos e árvores ----
    {
        const FavelaPad& P = pads[FP_Square];
        glm::vec3 c(P.c.x, P.y, P.c.y);
        Geo& g = cells.at(c);
        g.place(c, 0.f);
        MeshBuilder& gr = g[Mat::Dirt];
        gr.color = glm::vec4(1.7f, 1.55f, 1.35f, 1.f); gr.uvTile = {3.f, 3.f};
        gr.box({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        g.collider({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        MeshBuilder& p = g[Mat::Painted];
        p.uvTile = {0.f, 0.f};
        MeshBuilder& m = g[Mat::GunMetal];
        m.color = glm::vec4(1.f); m.uvTile = {0.f, 0.f};
        // balanço (2 lugares)
        {
            glm::vec3 o(-6.f, 0.05f, -3.f);
            p.color = srgb(230, 60, 50);
            for (float x : {-1.6f, 1.6f}) {
                segBox(p, o + glm::vec3(x, 0, -0.9f), o + glm::vec3(x, 2.4f, 0), 0.09f);
                segBox(p, o + glm::vec3(x, 0, 0.9f), o + glm::vec3(x, 2.4f, 0), 0.09f);
            }
            segBox(p, o + glm::vec3(-1.7f, 2.4f, 0), o + glm::vec3(1.7f, 2.4f, 0), 0.1f);
            for (float x : {-0.75f, 0.75f}) {
                segBox(m, o + glm::vec3(x - 0.2f, 2.4f, 0), o + glm::vec3(x - 0.2f, 0.55f, 0), 0.02f);
                segBox(m, o + glm::vec3(x + 0.2f, 2.4f, 0), o + glm::vec3(x + 0.2f, 0.55f, 0), 0.02f);
                p.color = srgb(250, 200, 40);
                p.box(o + glm::vec3(x - 0.25f, 0.5f, -0.12f), {0.5f, 0.05f, 0.24f});
                p.color = srgb(230, 60, 50);
            }
            g.collider(o + glm::vec3(-1.8f, 0, -0.1f), {3.6f, 2.5f, 0.2f});
        }
        // escorregador: escada atrás, plataforma, rampa vermelha
        {
            glm::vec3 o(3.f, 0.05f, -3.f);
            p.color = srgb(40, 120, 220);
            for (float x : {-0.35f, 0.35f}) segBox(p, o + glm::vec3(x, 0, -1.2f), o + glm::vec3(x, 2.f, -0.2f), 0.07f);
            for (float h = 0.35f; h < 2.f; h += 0.35f) p.box(o + glm::vec3(-0.35f, h, -1.2f + h * 0.5f - 0.03f), {0.7f, 0.05f, 0.08f});
            p.color = srgb(250, 200, 40);
            p.box(o + glm::vec3(-0.4f, 1.95f, -0.3f), {0.8f, 0.08f, 0.6f});
            for (float x : {-0.38f, 0.32f}) for (float z : {-0.3f, 0.24f}) p.box(o + glm::vec3(x, 0, z), {0.06f, 1.95f, 0.06f});
            p.color = srgb(225, 50, 45);
            segBox(p, o + glm::vec3(0, 1.98f, 0.3f), o + glm::vec3(0, 0.25f, 2.9f), 0.62f, 0.06f);
            g.collider(o + glm::vec3(-0.45f, 0, -1.25f), {0.9f, 2.f, 1.6f});
        }
        // gangorra
        {
            glm::vec3 o(-6.f, 0.05f, 4.f);
            p.color = srgb(60, 170, 80);
            p.box(o + glm::vec3(-0.15f, 0, -0.15f), {0.3f, 0.45f, 0.3f});
            segBox(p, o + glm::vec3(-1.8f, 0.2f, 0), o + glm::vec3(1.8f, 0.7f, 0), 0.3f, 0.06f);
            g.collider(o + glm::vec3(-1.8f, 0, -0.15f), {3.6f, 0.6f, 0.3f});
        }
        // gira-gira
        {
            glm::vec3 o(3.f, 0.05f, 4.f);
            p.color = srgb(250, 140, 40);
            p.cylinder(o + glm::vec3(0, 0.25f, 0), o + glm::vec3(0, 0.33f, 0), 1.2f, 1.2f, 16);
            m.cylinder(o, o + glm::vec3(0, 0.25f, 0), 0.08f, 0.08f, 8);
            for (int k = 0; k < 4; ++k) {
                float a = k * 1.5707963f;
                segBox(m, o + glm::vec3(std::cos(a) * 1.05f, 0.33f, std::sin(a) * 1.05f), o + glm::vec3(0, 1.f, 0), 0.04f);
            }
            g.collider(o - glm::vec3(1.2f, 0, 1.2f), {2.4f, 0.4f, 2.4f});
        }
        // caixa de areia
        {
            MeshBuilder& w = g[Mat::Wood];
            w.color = glm::vec4(1.f); w.uvTile = {1.f, 1.f};
            glm::vec3 o(8.5f, 0.05f, 4.f);
            w.box(o + glm::vec3(-1.5f, 0, -1.5f), {3.f, 0.3f, 0.12f});
            w.box(o + glm::vec3(-1.5f, 0, 1.38f), {3.f, 0.3f, 0.12f});
            w.box(o + glm::vec3(-1.5f, 0, -1.5f), {0.12f, 0.3f, 3.f});
            w.box(o + glm::vec3(1.38f, 0, -1.5f), {0.12f, 0.3f, 3.f});
            p.color = srgb(220, 200, 150);
            p.box(o + glm::vec3(-1.4f, 0, -1.4f), {2.8f, 0.22f, 2.8f});
        }
        // bancos
        MeshBuilder& w = g[Mat::Wood];
        w.color = glm::vec4(1.f); w.uvTile = {0.f, 0.f};
        for (int k = 0; k < 4; ++k) {
            glm::vec3 o(-9.f + k * 6.f, 0.05f, P.half.y - 1.2f);
            for (int i = 0; i < 3; ++i) w.box(o + glm::vec3(-0.9f, 0.42f, -0.25f + i * 0.17f), {1.8f, 0.04f, 0.14f});
            m.box(o + glm::vec3(-0.8f, 0, -0.2f), {0.05f, 0.42f, 0.4f});
            m.box(o + glm::vec3(0.75f, 0, -0.2f), {0.05f, 0.42f, 0.4f});
            g.collider(o + glm::vec3(-0.9f, 0, -0.3f), {1.8f, 0.46f, 0.6f});
        }
        // (árvores da praça e floreiras saíram: os mesmos sorteios de antes, sem plantar nada)
        for (int k = 0; k < 5 + 9; ++k) { r.range(0, 6.28f); r.range(0.8f, 1.2f); }
        // luz da praça
        g.place(c + glm::vec3(0, 0.05f, 0), 0.f);
        buildStreetLight(g);
    }

    // ---- entrada principal: rua subindo do bairro, largo de concreto, vans estacionadas, boteco ----
    {
        Geo& g = cells.at({0, 0, 70});
        g.place(glm::vec3(0.f), 0.f);
        MeshBuilder& road = g[Mat::Asphalt];
        road.color = glm::vec4(1.f); road.uvTile = {0.f, 0.f};
        for (float z = 55.f; z < 92.f; z += 1.f) {
            float h0 = H(0.f, z) + 0.04f, h1 = H(0.f, z + 1.f) + 0.04f;
            glm::vec2 uv[4] = {{0, z / 4.f}, {0, (z + 1) / 4.f}, {1.5f, (z + 1) / 4.f}, {1.5f, z / 4.f}};
            road.quad({-3.5f, h0, z}, {-3.5f, h1, z + 1.f}, {3.5f, h1, z + 1.f}, {3.5f, h0, z}, uv);
            if (z >= 57.f && z < 91.f)  // meio-fio e calçada dos dois lados, até a rua de baixo
                for (float sx : {-1.f, 1.f})
                    calcadaPedaco(g, H, {3.5f * sx, z}, {3.5f * sx, z + 1.f}, {sx, 0.f}, {sx, 0.f}, 1.8f);
        }
        // postes de rua subindo a entrada (luz de verdade à noite)
        for (int k = 0; k < 3; ++k) {
            float z = 62.f + k * 11.f, x = k % 2 ? 4.4f : -4.4f;
            glm::vec3 p(x, H(x, z), z);
            Geo& gl = cells.at(p);
            gl.place(p, x > 0 ? -1.5707963f : 1.5707963f);
            buildStreetLight(gl);
        }
        g.place(glm::vec3(0.f), 0.f);
        const FavelaPad& P = pads[FP_Entrance];
        glm::vec3 c(P.c.x, P.y, P.c.y);
        Geo& ge = cells.at(c);
        ge.place(c, 0.f);
        MeshBuilder& b = ge[Mat::Sidewalk];
        b.color = glm::vec4(1.f); b.uvTile = {2.f, 2.f};
        b.box({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        ge.collider({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        for (int k = 0; k < 2; ++k) {
            glm::vec3 cp = c + glm::vec3(-6.5f + k * 13.f, 0.05f, 2.5f - k * 1.f);
            Geo& gc = cells.at(cp);
            gc.place(cp, k ? 0.1f : 3.0f);
            buildCar(gc, r);
        }
        // boteco: cômodo com porta larga aberta e toldo de telha ondulada
        glm::vec3 bp = c + glm::vec3(-P.half.x + 3.f, 0.05f, -P.half.y + 2.6f);
        ge.place(bp, 0.f);
        ModuleSpec ms;
        ms.w = 5.f; ms.d = 4.f; ms.h = 2.8f;
        ms.walls[0] = MW_Open; ms.walls[1] = MW_Plain; ms.walls[2] = MW_Window; ms.walls[3] = MW_Plain;
        ms.wallMat = Mat::Plaster; ms.wallColor = srgb(240, 200, 60); ms.floorMat = Mat::Ceramic;
        buildModule(ge, ms);
        MeshBuilder& t = ge[Mat::Corrugated];
        t.color = glm::vec4(1.f); t.uvTile = {2.f, 2.f};
        t.quad({-2.6f, 2.9f, 2.f}, {-2.6f, 2.5f, 4.f}, {2.6f, 2.5f, 4.f}, {2.6f, 2.9f, 2.f});
        MeshBuilder& pw = ge[Mat::Wood];
        for (float x : {-2.5f, 2.4f}) pw.box({x, 0.f, 3.9f}, {0.1f, 2.5f, 0.1f});
        MeshBuilder& tb = ge[Mat::Painted];
        tb.color = srgb(230, 40, 40); tb.uvTile = {0.f, 0.f};
        for (int k = 0; k < 2; ++k) {  // mesas de plástico
            glm::vec3 o(-1.f + k * 2.f, 0.f, 3.f);
            tb.box(o + glm::vec3(-0.4f, 0.7f, -0.4f), {0.8f, 0.04f, 0.8f});
            tb.box(o + glm::vec3(-0.04f, 0.f, -0.04f), {0.08f, 0.7f, 0.08f});
        }
    }

    // ---- área baixa (acesso rápido): terreiro de terra com carros e entulho ----
    {
        const FavelaPad& P = pads[FP_Low];
        glm::vec3 c(P.c.x, P.y, P.c.y);
        Geo& g = cells.at(c);
        g.place(c, 0.f);
        MeshBuilder& b = g[Mat::Concrete];
        b.color = glm::vec4(0.9f, 0.9f, 0.88f, 1.f); b.uvTile = {2.f, 2.f};
        b.box({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        g.collider({-P.half.x, -0.4f, -P.half.y}, {P.half.x * 2, 0.45f, P.half.y * 2});
        MeshBuilder& w = g[Mat::Wood];
        w.color = glm::vec4(1.f); w.uvTile = {1.f, 1.f};
        for (int k = 0; k < 4; ++k) {  // caixotes (cobertura no tiroteio)
            glm::vec3 o(r.range(-6.f, 6.f), 0.05f, r.range(-8.f, 4.f));
            w.box(o, {1.f, 1.f, 1.f});
            g.collider(o, {1.f, 1.f, 1.f});
        }
        for (int k = 0; k < 2; ++k) {
            glm::vec3 cp = c + glm::vec3(-3.f + k * 6.f, 0.05f, 6.f);
            Geo& gc = cells.at(cp);
            gc.place(cp, 1.5707963f + r.range(-0.3f, 0.3f));
            buildCar(gc, r);
        }
    }

    // ---- rua em volta do pé do morro (todas as escadarias chegam nela), prédios do bairro do lado de fora ----
    {
        auto ringAt = [](float t, float k) {  // superelipse do morro aumentada k vezes
            float c = std::cos(t), sn = std::sin(t);
            return glm::vec2(64.f * k * (c < 0 ? -1.f : 1.f) * std::sqrt(std::abs(c)), 62.f * k * (sn < 0 ? -1.f : 1.f) * std::sqrt(std::abs(sn)));
        };
        Geo& g = cells.at({1e4f, 0, -1e4f});
        g.place(glm::vec3(0.f), 0.f);
        MeshBuilder& road = g[Mat::Road];
        road.color = glm::vec4(1.f); road.uvTile = {0.f, 0.f};
        // Calçada de um lado da rua, num pedaço (t0..t1) da beira k: meio-fio de concreto (15 cm acima do asfalto,
        // 22 cm de largura) e a calçada atrás dele, larg metros para dentro do morro (dentro) ou para fora.
        // Colisão: uma caixa inclinada por pedaço, com o topo na altura da calçada. Na boca da rua de entrada não tem.
        auto calcada = [&](float t0, float t1, float k, float larg, bool dentro) {
            auto normal = [&](float t) {  // perpendicular à beira, para o lado da calçada
                glm::vec2 a = ringAt(t - 0.002f, k), b = ringAt(t + 0.002f, k), p = ringAt(t, k);
                glm::vec2 nn = glm::normalize(glm::vec2(b.y - a.y, a.x - b.x));
                if ((glm::dot(nn, -p) > 0.f) != dentro) nn = -nn;
                return nn;
            };
            const glm::vec2 e0 = ringAt(t0, k), e1 = ringAt(t1, k);
            const glm::vec2 meio = (e0 + e1) * 0.5f;
            if (dentro && std::abs(meio.x) < 5.6f && meio.y > 0.f) return;  // boca da rua de entrada
            calcadaPedaco(g, H, e0, e1, normal(t0), normal(t1), larg);
        };
        const int seg = 240;
        float along = 0.f;
        for (int k = 0; k < seg; ++k) {
            float t0 = 6.2831853f * k / seg, t1 = 6.2831853f * (k + 1) / seg;
            glm::vec2 a0 = ringAt(t0, 1.5f), a1 = ringAt(t1, 1.5f), b0 = ringAt(t0, 1.62f), b1 = ringAt(t1, 1.62f);
            float L = glm::length((a1 + b1) * 0.5f - (a0 + b0) * 0.5f);
            glm::vec2 uv[4] = {{0, along / 6.f}, {0, (along + L) / 6.f}, {1, (along + L) / 6.f}, {1, along / 6.f}};
            glm::vec3 p0(a0.x, H(a0.x, a0.y) + 0.06f, a0.y), p1(a1.x, H(a1.x, a1.y) + 0.06f, a1.y);
            glm::vec3 p2(b1.x, H(b1.x, b1.y) + 0.06f, b1.y), p3(b0.x, H(b0.x, b0.y) + 0.06f, b0.y);
            glm::vec3 nrm = glm::cross(p1 - p0, p3 - p0);
            if (nrm.y < 0.f) road.quad(p0, p3, p2, p1, uv); else road.quad(p0, p1, p2, p3, uv);
            along += L;
            // meio-fio e calçada dos dois lados (antes o asfalto encostava direto no chão de terra, sem divisão)
            calcada(t0, t1, 1.5f, 1.9f, true);
            calcada(t0, t1, 1.62f, 1.4f, false);
            if (k % 12 == 6) {  // poste do lado de fora da rua
                glm::vec2 o = ringAt(t0, 1.66f), in = ringAt(t0, 1.5f);
                glm::vec2 dir = glm::normalize(in - o);
                glm::vec3 p(o.x, H(o.x, o.y), o.y);
                Geo& gl = cells.at(p);
                gl.place(p, std::atan2(dir.x, dir.y));
                buildStreetLight(gl);
            }
            if (k % 20 == 3 && r.chance(0.6f)) {  // carro parado na beira
                glm::vec2 cp2 = ringAt(t0 + 0.004f, 1.6f), nx = ringAt(t0 + 0.03f, 1.6f);
                glm::vec3 cp(cp2.x, H(cp2.x, cp2.y), cp2.y);
                Geo& gc = cells.at(cp);
                gc.place(cp, std::atan2(nx.x - cp2.x, nx.y - cp2.y) + 1.5707963f);
                buildCar(gc, r);
            }
        }
    }

    // ---- ao fundo: morros e o Cristo no alto (sem colisão, fora do limite; sem as casinhas, para ficar leve) ----
    {
        auto far = [seed](float x, float z) {
            float r2 = std::sqrt(x * x + z * z);
            float hills = 6.f + fbm(x * 0.005f, z * 0.005f, 4, seed + 77) * 55.f;
            float cristo = 45.f * std::exp(-glm::dot(glm::vec2(x + 120.f, z + 380.f), glm::vec2(x + 120.f, z + 380.f)) / (2.f * 60.f * 60.f));
            return glm::mix(-30.f, hills + cristo, smooth01(170.f, 260.f, r2));
        };
        e->chunks.emplace_back();
        TerrainChunk& c = e->chunks.back();
        c.used = true;
        std::vector<Vertex> v; std::vector<uint32_t> idx;
        std::function<glm::vec3(float, float)> hint = [](float, float) { return glm::vec3(0.f, 1.f, 0.f); };
        // 36x36 células de 39 m: os morros estão a centenas de metros e são suaves (antes 64x64, 8 mil triângulos)
        terrainMesh(v, idx, -700.f, -700.f, 1400.f, 36, far, nullptr, &hint);
        c.mesh = e->renderer.createMesh(v.data(), uint32_t(v.size()), idx.data(), uint32_t(idx.size()), false);
        c.ground = addMeshObject(e, "Morros ao fundo", c.mesh, e->mats[int(Mat::Terrain)], glm::vec3(0.f), glm::vec3(1.f), glm::vec3(0.f), false);
        if (GameObject* go = e->scene.get(c.ground)) if (go->meshRenderer) go->meshRenderer->castShadows = false;
        c.cx = (1 << 20) + 1;
        Geo& g = cells.at({1e4f, 0, 1e4f});
        g.place(glm::vec3(0.f), 0.f);
        MeshBuilder& p = g[Mat::Painted];
        p.uvTile = {0.f, 0.f};
        // Cristo Redentor (silhueta) no morro mais alto ao norte
        glm::vec3 cb(-120.f, far(-120.f, -380.f) - 2.f, -380.f);
        p.color = srgb(235, 232, 225);
        p.box(cb + glm::vec3(-5.f, 0, -5.f), {10.f, 10.f, 10.f});
        p.cylinder(cb + glm::vec3(0, 10.f, 0), cb + glm::vec3(0, 34.f, 0), 3.4f, 2.2f, 10);
        p.box(cb + glm::vec3(-14.f, 29.f, -1.5f), {28.f, 3.f, 3.f});
        p.cylinder(cb + glm::vec3(0, 34.f, 0), cb + glm::vec3(0, 38.f, 0), 1.6f, 1.2f, 10);
    }

    cells.flush(e);
    addStaticBoxes(e, treeBoxes);
    setBounds(e, {-half + 12, -half + 12}, {half - 12, half - 12});
    const FavelaPad& P = pads[FP_Entrance];
    spawn = {P.c.x, P.y + 0.1f, P.c.y + 3.f};
    spawnYaw = 3.14159265f;  // olhando para dentro da favela (norte)
    e->renderer.fogDensity = 0.0018f;
    setTimeOfDay(e, 16.9f);   // fim de tarde, luz dourada
    e->dayCycleMin = 24.f;    // no Play: um dia por partida (~20 min: a noite passa mais rápido)
    e->rainMode = 0;          // sem chuva (tirada do jogo: pesava no celular e o som seguia no lobby)
}

}  // namespace

void favelaNavGraph(Engine* e, std::vector<glm::vec3>& nodes, std::vector<std::vector<int>>& adj, const std::vector<glm::vec3>& extra) {
    nodes.clear(); adj.clear();
    auto node = [&](glm::vec2 p) {
        for (size_t i = 0; i < nodes.size(); ++i)
            if (glm::length(glm::vec2(nodes[i].x, nodes[i].z) - p) < 2.5f) return int(i);
        nodes.push_back({p.x, mapHeight(e, p.x, p.y), p.y});
        adj.emplace_back();
        return int(nodes.size()) - 1;
    };
    auto link = [&](int a, int b) {
        if (a == b) return;
        if (std::find(adj[a].begin(), adj[a].end(), b) == adj[a].end()) { adj[a].push_back(b); adj[b].push_back(a); }
    };
    auto chain = [&](const std::vector<glm::vec2>& pts) {
        int prev = -1;
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            int n = std::max(1, int(glm::length(pts[i + 1] - pts[i]) / 5.f));
            for (int k = 0; k <= n; ++k) {
                if (i > 0 && k == 0) continue;
                int cur = node(glm::mix(pts[i], pts[i + 1], float(k) / float(n)));
                if (prev >= 0) link(prev, cur);
                prev = cur;
            }
        }
    };
    for (const auto& rt : favelaRoutes()) chain(rt);
    chain({{0.f, 49.f}, {0.f, 96.f}});  // rua de acesso principal
    // rua em volta do morro
    std::vector<glm::vec2> ring;
    for (int i = 0; i <= 64; ++i) {
        float a = float(i) / 64.f * 6.2831853f, c = std::cos(a), sn = std::sin(a);
        float r = 1.56f / std::pow(std::pow(std::abs(c) / 64.f, 4.f) + std::pow(std::abs(sn) / 62.f, 4.f), 0.25f);
        ring.push_back({c * r, sn * r});
    }
    chain(ring);
    // patamares: o centro liga nas escadarias que chegam nele
    const FavelaPad* pads = favelaPads(e->mapSeed);
    const size_t routeNodes = nodes.size();
    for (int k = 0; k < FP_Count; ++k) {
        int c = node(pads[k].c);
        for (size_t i = 0; i < routeNodes; ++i)
            if (padDist(pads[k], nodes[i].x, nodes[i].z) < 3.f) link(c, int(i));
    }
    // pontas soltas (fim de escadaria na rua): liga no nó mais perto
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (adj[i].size() > 1) continue;
        int best = -1; float bd = 9.f;
        for (size_t j = 0; j < nodes.size(); ++j) {
            if (j == i || std::find(adj[i].begin(), adj[i].end(), int(j)) != adj[i].end()) continue;
            float d = glm::length(glm::vec2(nodes[j].x - nodes[i].x, nodes[j].z - nodes[i].z));
            if (d < bd) { bd = d; best = int(j); }
        }
        if (best >= 0) link(int(i), best);
    }
    // pontos extras (bases dos times): entram no grafo ligados ao nó mais perto
    for (const glm::vec3& b : extra) {
        int best = -1; float bd = 1e9f;
        for (size_t j = 0; j < nodes.size(); ++j) {
            float d = glm::length(glm::vec2(nodes[j].x - b.x, nodes[j].z - b.z));
            if (d < bd) { bd = d; best = int(j); }
        }
        int bn = node({b.x, b.z});
        if (best >= 0) link(bn, best);
    }
}

const std::vector<std::vector<glm::vec2>>& favelaRotas() { return favelaRoutes(); }
const std::vector<CasaPorta>& favelaPortas() { return gPortas; }
const std::vector<CasaEscadaZ>& favelaEscadasZ() { return gEscadasZ; }

void registrarMapaFavela() {
    registerMap({"favela", genFavela, [](Engine* e, float x, float z) { return favelaHeight(x, z, e->mapSeed); }});
}

}  // namespace eng
