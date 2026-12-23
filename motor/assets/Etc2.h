#pragma once
// Texturas comprimidas ETC2 (celular): a placa de vídeo lê o formato direto, com 1/8 da memória de uma imagem
// RGBA comum (1/4 quando a imagem tem transparência). Toda placa com OpenGL ES 3 lê ETC2.
// A compressão é feita no próprio celular na primeira vez (etcpak, BSD) e o resultado fica guardado
// (CacheDisco): nas próximas aberturas a textura vai direto do disco para a placa, sem abrir o JPEG.
// No site (WebGL) o etcpak nem é compilado: as texturas vão descomprimidas como antes.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace eng {

struct Etc2Dados {
    int w = 0, h = 0;      // tamanho do nível 0
    int niveis = 0;        // mipmaps até 1x1
    bool alfa = false;     // ETC2 RGBA (EAC, 16 bytes por bloco 4x4) ou ETC2 RGB (8 bytes)
    std::vector<uint32_t> tamanhos;  // bytes de cada nível
    std::vector<uint8_t> dados;      // os níveis, um depois do outro
};

// o motor foi compilado com o compressor (Android e PC; o site não)
bool etc2Disponivel();
// comprime a imagem (1 a 4 canais, 8 bits) com todos os mipmaps (média 2x2 até 1x1)
bool etc2Comprimir(const uint8_t* px, int w, int h, int comp, Etc2Dados& out);
// formato guardado no disco
std::vector<uint8_t> etc2Guardar(const Etc2Dados& d);
bool etc2Ler(const uint8_t* p, size_t n, Etc2Dados& out);

}  // namespace eng
