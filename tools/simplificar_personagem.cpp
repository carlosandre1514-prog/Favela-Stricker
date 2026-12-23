// Simplifica um personagem .bin (FSP3) para os gráficos mais leves: menos triângulos, mesmos ossos, UVs e juntas.
// Usa o simplificador do meshoptimizer (Arseny Kapoulkine, licença MIT, github.com/zeux/meshoptimizer): colapso de
// arestas que só leva vértices para vértices que já existem (UV e pesos dos ossos continuam os originais), respeita as
// costuras da textura e mede o erro também pelas normais, pelo UV e pelos pesos dos ossos (o dedo não vai para a
// palma, a manga não gruda no tronco). A cabeça sai por último (o rosto é o que mais aparece de perto).
// No fim, a ordem dos triângulos e dos vértices é otimizada para o cache de vértices da GPU (cada vértice de
// personagem custa 4 matrizes de osso no shader: menos vértices repetidos = desenho mais leve, imagem igual).
//
// Compilar (a pasta src do meshoptimizer):
//   g++ -O2 -std=c++17 tools/simplificar_personagem.cpp <meshoptimizer>/src/*.cpp -I<meshoptimizer>/src -o simplificar_personagem
// Uso:
//   simplificar_personagem entrada.bin saida.bin triangulos     (0 triângulos = só otimiza a ordem, sem simplificar)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "meshoptimizer.h"

namespace {

struct Reg { float p[3], n[3], u[2], t[4]; uint16_t j[4]; float w[4]; };
static_assert(sizeof(Reg) == 72, "registro do .bin");

constexpr int kOssosCorpo = 17;  // CJ_Hips..CJ_RFoot + pescoço (os dedos ficam de fora da métrica)

bool ler(const char* caminho, char magic[4], std::vector<float>& juntas, std::vector<Reg>& v, std::vector<uint32_t>& idx) {
    FILE* f = std::fopen(caminho, "rb");
    if (!f) return false;
    uint32_t nv = 0, ni = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && std::fread(&nv, 4, 1, f) == 1 && std::fread(&ni, 4, 1, f) == 1;
    const int nj = ok && std::memcmp(magic, "FSP3", 4) == 0 ? 37 : ok && std::memcmp(magic, "FSP2", 4) == 0 ? 17 : 0;
    if (ok) {
        juntas.resize(size_t(nj) * 3);
        v.resize(nv);
        idx.resize(ni);
        ok = (nj == 0 || std::fread(juntas.data(), 12, nj, f) == size_t(nj)) && std::fread(v.data(), sizeof(Reg), nv, f) == nv &&
             std::fread(idx.data(), 4, ni, f) == ni;
    }
    std::fclose(f);
    return ok;
}

bool gravar(const char* caminho, const char magic[4], const std::vector<float>& juntas, const std::vector<Reg>& v, const std::vector<uint32_t>& idx) {
    FILE* f = std::fopen(caminho, "wb");
    if (!f) return false;
    const uint32_t nv = uint32_t(v.size()), ni = uint32_t(idx.size());
    bool ok = std::fwrite(magic, 1, 4, f) == 4 && std::fwrite(&nv, 4, 1, f) == 1 && std::fwrite(&ni, 4, 1, f) == 1 &&
              (juntas.empty() || std::fwrite(juntas.data(), 4, juntas.size(), f) == juntas.size()) &&
              std::fwrite(v.data(), sizeof(Reg), nv, f) == nv && std::fwrite(idx.data(), 4, ni, f) == ni;
    return std::fclose(f) == 0 && ok;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "uso: %s entrada.bin saida.bin triangulos\n", argv[0]);
        return 1;
    }
    char magic[4];
    std::vector<float> juntas;
    std::vector<Reg> v;
    std::vector<uint32_t> idx;
    if (!ler(argv[1], magic, juntas, v, idx)) { std::fprintf(stderr, "não consegui ler %s\n", argv[1]); return 1; }
    const size_t alvo = size_t(std::max(0, std::atoi(argv[3]))) * 3;

    // 1) solda os vértices repetidos (mesmos dados): o simplificador precisa da malha soldada
    {
        std::vector<uint32_t> remap(v.size());
        const size_t nu = meshopt_generateVertexRemap(remap.data(), idx.data(), idx.size(), v.data(), v.size(), sizeof(Reg));
        std::vector<Reg> vu(nu);
        meshopt_remapVertexBuffer(vu.data(), v.data(), v.size(), sizeof(Reg), remap.data());
        meshopt_remapIndexBuffer(idx.data(), idx.data(), idx.size(), remap.data());
        v.swap(vu);
    }
    const size_t nv = v.size(), ni0 = idx.size();

    // 2) simplifica (se pedido)
    float erro = 0.f;
    if (alvo > 0 && alvo < idx.size()) {
        // atributos: normal (3), UV (2) e os pesos dos 17 ossos do corpo (densos)
        constexpr int kAttr = 3 + 2 + kOssosCorpo;
        std::vector<float> attr(nv * kAttr, 0.f);
        double areaUV = 0.0;
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            const Reg &a = v[idx[t]], &b = v[idx[t + 1]], &c = v[idx[t + 2]];
            areaUV += std::fabs((b.u[0] - a.u[0]) * (c.u[1] - a.u[1]) - (c.u[0] - a.u[0]) * (b.u[1] - a.u[1])) * 0.5;
        }
        // peso do UV pela densidade média (README do meshoptimizer): 1 / sqrt(área média de UV por triângulo)
        const float pesoUV = float(0.5 / std::sqrt(std::max(areaUV / double(idx.size() / 3), 1e-12)));
        float minY = 1e9f, maxY = -1e9f;
        for (size_t i = 0; i < nv; ++i) {
            float* a = &attr[i * kAttr];
            a[0] = v[i].n[0]; a[1] = v[i].n[1]; a[2] = v[i].n[2];
            a[3] = v[i].u[0]; a[4] = v[i].u[1];
            for (int k = 0; k < 4; ++k)
                if (v[i].j[k] < kOssosCorpo) a[5 + v[i].j[k]] += v[i].w[k];
            minY = std::min(minY, v[i].p[1]);
            maxY = std::max(maxY, v[i].p[1]);
        }
        float pesos[kAttr];
        for (int k = 0; k < 3; ++k) pesos[k] = 0.5f;      // normais (sombreamento)
        pesos[3] = pesos[4] = pesoUV;                      // UV (a textura não escorrega)
        // ossos: peso alto preserva as dobras (joelho, cotovelo, axila) e tira triângulos das partes rígidas; com 8 a
        // área que estica nas animações cai ~40% no LOD de 6000 triângulos e o desvio da forma não piora
        const char* po = std::getenv("PESO_OSSOS");
        const float pesoOsso = po ? float(std::atof(po)) : 8.0f;
        for (int k = 5; k < kAttr; ++k) pesos[k] = pesoOsso;
        // a cabeça (acima de 83% da altura, pés no zero) tem prioridade: sai por último. Travar a cabeça inteira (como
        // no simplificador antigo) não deixava chegar ao alvo nos cabelos cheios de mechas (o do Rei Sombrio tem 8 mil
        // triângulos, mais que o personagem inteiro do Leve) e o resto do corpo era amassado para compensar
        std::vector<unsigned char> trava(nv, 0);
        const float cabeca = minY + (maxY - minY) * 0.83f;
        size_t travados = 0;
        for (size_t i = 0; i < nv; ++i)
            if (v[i].p[1] > cabeca) { trava[i] = meshopt_SimplifyVertex_Priority; ++travados; }
        std::vector<uint32_t> novo(idx.size());
        const size_t n = meshopt_simplifyWithAttributes(novo.data(), idx.data(), idx.size(), &v[0].p[0], nv, sizeof(Reg), attr.data(),
                                                        sizeof(float) * kAttr, pesos, kAttr, trava.data(), alvo, 1.f,
                                                        meshopt_SimplifyRegularizeLight, &erro);
        novo.resize(n);
        idx.swap(novo);
        std::printf("cabeça com prioridade: %zu de %zu vértices · peso do UV %.1f\n", travados, nv, pesoUV);
        // textura muito picada (muitas caudas ou mechas, cada vértice repetido em duas ilhas de UV): as costuras travam
        // o colapso e o simplificador para longe do alvo. Segunda passada que pode atravessar as costuras (a textura
        // escorrega um pouco nelas: só acontece nas versões de longe, que pedem poucos triângulos)
        if (idx.size() > alvo + alvo / 20) {
            const size_t antes_p = idx.size();
            std::vector<uint32_t> novo2(idx.size());
            float erro2 = 0.f;
            const size_t n2 = meshopt_simplifyWithAttributes(novo2.data(), idx.data(), idx.size(), &v[0].p[0], nv, sizeof(Reg), attr.data(),
                                                             sizeof(float) * kAttr, pesos, kAttr, trava.data(), alvo, 1.f,
                                                             meshopt_SimplifyRegularizeLight | meshopt_SimplifyPermissive, &erro2);
            novo2.resize(n2);
            idx.swap(novo2);
            erro = std::max(erro, erro2);
            std::printf("costuras da textura travavam em %zu triângulos: segunda passada atravessando as costuras -> %zu\n",
                        antes_p / 3, idx.size() / 3);
        }
    }

    // 3) ordem dos triângulos para o cache de vértices e dos vértices para a leitura (só os usados ficam)
    const meshopt_VertexCacheStatistics antes = meshopt_analyzeVertexCache(idx.data(), idx.size(), nv, 16, 0, 0);
    meshopt_optimizeVertexCache(idx.data(), idx.data(), idx.size(), nv);
    const meshopt_VertexCacheStatistics depois = meshopt_analyzeVertexCache(idx.data(), idx.size(), nv, 16, 0, 0);
    std::vector<Reg> vf(nv);
    const size_t usados = meshopt_optimizeVertexFetch(vf.data(), idx.data(), idx.size(), v.data(), nv, sizeof(Reg));
    vf.resize(usados);

    if (!gravar(argv[2], magic, juntas, vf, idx)) { std::fprintf(stderr, "não consegui gravar %s\n", argv[2]); return 1; }
    std::printf("%s: %zu -> %zu triângulos, %zu vértices · erro relativo %.4f (%.1f mm na altura do corpo) · cache: ACMR %.3f -> %.3f\n",
                argv[2], ni0 / 3, idx.size() / 3, usados, erro, erro * 1780.f, antes.acmr, depois.acmr);
    return 0;
}
