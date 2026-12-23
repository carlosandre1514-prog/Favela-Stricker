#include "assets/Etc2.h"

#include <algorithm>
#include <cstring>
#include <thread>

#ifdef MOTOR_ETC2
#include "ProcessRGB.hpp"  // etcpak (https://github.com/wolfpld/etcpak, BSD 3-Clause)
#endif

namespace eng {

bool etc2Disponivel() {
#ifdef MOTOR_ETC2
    return true;
#else
    return false;
#endif
}

#ifdef MOTOR_ETC2
namespace {

// próximo mipmap: média 2x2 (lado ímpar: a última coluna/linha conta de novo)
void metade(const std::vector<uint8_t>& src, int w, int h, std::vector<uint8_t>& dst, int& w2, int& h2) {
    w2 = std::max(1, w / 2);
    h2 = std::max(1, h / 2);
    dst.resize(size_t(w2) * h2 * 4);
    for (int y = 0; y < h2; ++y) {
        const int y0 = std::min(2 * y, h - 1), y1 = std::min(2 * y + 1, h - 1);
        for (int x = 0; x < w2; ++x) {
            const int x0 = std::min(2 * x, w - 1), x1 = std::min(2 * x + 1, w - 1);
            const uint8_t* a = &src[(size_t(y0) * w + x0) * 4];
            const uint8_t* b = &src[(size_t(y0) * w + x1) * 4];
            const uint8_t* c = &src[(size_t(y1) * w + x0) * 4];
            const uint8_t* d = &src[(size_t(y1) * w + x1) * 4];
            uint8_t* o = &dst[(size_t(y) * w2 + x) * 4];
            for (int k = 0; k < 4; ++k) o[k] = uint8_t((a[k] + b[k] + c[k] + d[k] + 2) / 4);
        }
    }
}

// um nível: blocos 4x4 (o lado que não é múltiplo de 4 repete a borda). Imagens grandes são divididas em faixas
// de blocos, uma por núcleo (até 4: o resto do celular continua respondendo)
void comprimirNivel(const std::vector<uint8_t>& bgra, int w, int h, bool alfa, uint8_t* out) {
    const int pw = (w + 3) & ~3, ph = (h + 3) & ~3;
    std::vector<uint32_t> borda;
    const uint32_t* src = reinterpret_cast<const uint32_t*>(bgra.data());
    if (pw != w || ph != h) {
        borda.resize(size_t(pw) * ph);
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x) {
                uint32_t v;
                std::memcpy(&v, &bgra[(size_t(std::min(y, h - 1)) * w + std::min(x, w - 1)) * 4], 4);
                borda[size_t(y) * pw + x] = v;
            }
        src = borda.data();
    }
    const int bx = pw / 4, by = ph / 4;
    const size_t porBloco = alfa ? 2 : 1;  // uint64 por bloco
    uint64_t* dst = reinterpret_cast<uint64_t*>(out);
    auto faixa = [&](int r0, int r1) {
        if (r1 <= r0) return;
        const uint32_t* s = src + size_t(r0) * 4 * pw;
        uint64_t* d = dst + size_t(r0) * bx * porBloco;
        const uint32_t n = uint32_t(r1 - r0) * uint32_t(bx);
        if (alfa) CompressEtc2Rgba(s, d, n, size_t(pw), true);
        else CompressEtc2Rgb(s, d, n, size_t(pw), true);
    };
    const unsigned nucleos = std::max(1u, std::min(4u, std::thread::hardware_concurrency()));
    const int nt = by >= 64 ? int(nucleos) : 1;  // 256 px de altura ou mais
    if (nt <= 1) { faixa(0, by); return; }
    std::vector<std::thread> th;
    for (int i = 1; i < nt; ++i) th.emplace_back(faixa, by * i / nt, by * (i + 1) / nt);
    faixa(0, by / nt);
    for (auto& t : th) t.join();
}

}  // namespace
#endif

bool etc2Comprimir(const uint8_t* px, int w, int h, int comp, Etc2Dados& out) {
#ifndef MOTOR_ETC2
    (void)px; (void)w; (void)h; (void)comp; (void)out;
    return false;
#else
    if (!px || w <= 0 || h <= 0 || comp < 1 || comp > 4) return false;
    // ordem do etcpak: B, G, R, A. 1 canal = (v, 0, 0) e 2 canais = (v0, v1, 0), como GL_RED e GL_RG
    const size_t n = size_t(w) * h;
    std::vector<uint8_t> nivel(n * 4);
    bool alfa = false;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* s = px + i * comp;
        uint8_t r = s[0], g = comp >= 2 ? s[1] : 0, b = comp >= 3 ? s[2] : 0, a = comp == 4 ? s[3] : 255;
        uint8_t* d = &nivel[i * 4];
        d[0] = b; d[1] = g; d[2] = r; d[3] = a;
        if (a < 250) alfa = true;  // transparência de verdade (recortes); 250 a 255 conta como opaco
    }
    out = Etc2Dados{};
    out.w = w; out.h = h; out.alfa = alfa;
    int lw = w, lh = h;
    std::vector<uint8_t> prox;
    for (;;) {
        const size_t blocos = size_t((lw + 3) / 4) * size_t((lh + 3) / 4);
        const size_t bytes = blocos * (alfa ? 16 : 8);
        const size_t ini = out.dados.size();
        out.dados.resize(ini + bytes);
        comprimirNivel(nivel, lw, lh, alfa, out.dados.data() + ini);
        out.tamanhos.push_back(uint32_t(bytes));
        ++out.niveis;
        if (lw == 1 && lh == 1) break;
        int w2, h2;
        metade(nivel, lw, lh, prox, w2, h2);
        nivel.swap(prox);
        lw = w2; lh = h2;
    }
    return true;
#endif
}

namespace {
struct Cab { char magica[4]; uint32_t versao; int32_t w, h, niveis, alfa; };
constexpr uint32_t kVersaoEtc2 = 1;
}

std::vector<uint8_t> etc2Guardar(const Etc2Dados& d) {
    std::vector<uint8_t> out(sizeof(Cab) + d.tamanhos.size() * 4 + d.dados.size());
    Cab c;
    std::memcpy(c.magica, "ETC2", 4);
    c.versao = kVersaoEtc2;
    c.w = d.w; c.h = d.h; c.niveis = d.niveis; c.alfa = d.alfa ? 1 : 0;
    std::memcpy(out.data(), &c, sizeof(c));
    if (!d.tamanhos.empty()) std::memcpy(out.data() + sizeof(c), d.tamanhos.data(), d.tamanhos.size() * 4);
    if (!d.dados.empty()) std::memcpy(out.data() + sizeof(c) + d.tamanhos.size() * 4, d.dados.data(), d.dados.size());
    return out;
}

bool etc2Ler(const uint8_t* p, size_t n, Etc2Dados& out) {
    Cab c;
    if (!p || n < sizeof(c)) return false;
    std::memcpy(&c, p, sizeof(c));
    if (std::memcmp(c.magica, "ETC2", 4) != 0 || c.versao != kVersaoEtc2) return false;
    if (c.w <= 0 || c.h <= 0 || c.w > 16384 || c.h > 16384 || c.niveis <= 0 || c.niveis > 15) return false;
    const size_t cab = sizeof(c) + size_t(c.niveis) * 4;
    if (n < cab) return false;
    out = Etc2Dados{};
    out.w = c.w; out.h = c.h; out.niveis = c.niveis; out.alfa = c.alfa != 0;
    out.tamanhos.resize(size_t(c.niveis));
    std::memcpy(out.tamanhos.data(), p + sizeof(c), size_t(c.niveis) * 4);
    // cada nível com o tamanho certo para as suas medidas (arquivo corrompido não chega na placa de vídeo)
    size_t total = 0;
    int lw = c.w, lh = c.h;
    for (int l = 0; l < c.niveis; ++l) {
        const size_t esperado = size_t((lw + 3) / 4) * size_t((lh + 3) / 4) * (out.alfa ? 16 : 8);
        if (out.tamanhos[size_t(l)] != esperado) return false;
        total += esperado;
        lw = std::max(1, lw / 2); lh = std::max(1, lh / 2);
    }
    if (n != cab + total) return false;
    out.dados.assign(p + cab, p + n);
    return true;
}

}  // namespace eng
