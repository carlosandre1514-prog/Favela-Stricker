#pragma once
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>  // navegador: WebGL 2 (OpenGL ES 3.0)
#include <GLES2/gl2ext.h>
#else
#include <GLES3/gl32.h>
#endif
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace eng {

// Gerencia texturas na VRAM. Preferência: KTX (ASTC/ETC2 pré-comprimidos, 4-8x menos VRAM).
// Fallback: RGBA8 descomprimido (vindo de PNG/JPG do glTF) para desenvolvimento.
class TextureManager {
public:
    static TextureManager& instance() { static TextureManager t; return t; }

    GLuint white() { return white_ ? white_ : (white_ = solid(255, 255, 255, 255, false)); }
    GLuint flatNormal() { return flat_ ? flat_ : (flat_ = solid(128, 128, 255, 255, false)); }

    // Pixels 8 bits/canal já decodificados (ex.: do tinygltf). comp = 1..4 canais.
    // limite > 0: imagens maiores são reduzidas pela metade até caber (modelos no celular: modelMax)
    GLuint fromPixels(const uint8_t* pixels, int width, int height, int comp, bool srgb, int limite = 0) {
        if (!pixels || width <= 0 || height <= 0) return white();
        std::vector<uint8_t> menor;
        while (limite > 0 && std::max(width, height) > limite && width >= 2 && height >= 2) {
            menor = halve(pixels, width, height, comp);
            width /= 2; height /= 2;
            pixels = menor.data();
        }
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        GLenum fmt = comp == 4 ? GL_RGBA : comp == 3 ? GL_RGB : comp == 2 ? GL_RG : GL_RED;
        GLenum internal = comp == 4 ? (srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8)
                        : comp == 3 ? (srgb ? GL_SRGB8 : GL_RGB8) : comp == 2 ? GL_RG8 : GL_R8;
        int levels = 1;
        for (int s = std::max(width, height); s > 1; s >>= 1) ++levels;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexStorage2D(GL_TEXTURE_2D, levels, internal, width, height);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, fmt, GL_UNSIGNED_BYTE, pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
        setParams();
        created_.push_back(t);
        bytes += size_t(width) * height * (comp == 3 ? 4 : comp) * 4 / 3;
        return t;
    }

    // reduz pela metade até caber no limite (o mesmo que fromPixels faz), para guardar a imagem já no tamanho final
    static void reduzirAte(std::vector<uint8_t>& px, int& w, int& h, int comp, int limite) {
        while (limite > 0 && std::max(w, h) > limite && w >= 2 && h >= 2) {
            px = halve(px.data(), w, h, comp);
            w /= 2; h /= 2;
        }
    }

    int modelMax = 0;    // tamanho máximo das texturas de modelos (armas, objetos); 0 = sem limite
    int charMax = 0;     // o mesmo para personagens (vistos mais de longe: dá para usar menor)
    int armaMax = -1;    // o mesmo para as armas (-1 = o de modelos); "textura avançada": 0 (original)
    // limite de tamanho da textura de um arquivo: _alta = original; personagens, armas e o resto
    int limitePara(const std::string& caminho) const {
        if (caminho.find("_alta.") != std::string::npos || caminho.find("_hd.") != std::string::npos) return 0;
        if (caminho.find("/personagens/") != std::string::npos) return charMax;
        if (caminho.find("/armas/") != std::string::npos) return armaMax >= 0 ? armaMax : modelMax;
        return modelMax;
    }
    float anisotropia = 1.f;  // filtro anisotrópico das texturas (1 = desligado)
    size_t bytes = 0;    // memória de vídeo estimada das texturas enviadas (com mipmaps)

    // KTX1 com formato comprimido (ASTC 4x4..12x12 ou ETC2). Mipmaps já embutidos no arquivo.
    GLuint fromKtx(const uint8_t* data, size_t size) {
        struct Hdr { uint8_t id[12]; uint32_t endian, glType, glTypeSize, glFormat, glInternalFormat, glBaseInternalFormat,
                     w, h, depth, arrayElems, faces, mipLevels, kvBytes; };
        if (size < sizeof(Hdr)) return 0;
        Hdr h; std::memcpy(&h, data, sizeof(h));
        static const uint8_t magic[12] = {0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, '\r', '\n', 0x1A, '\n'};
        if (std::memcmp(h.id, magic, 12) != 0 || h.glType != 0) return 0;  // glType 0 => comprimido
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        const uint8_t* p = data + sizeof(Hdr) + h.kvBytes;
        uint32_t w = h.w, hh = h.h;
        uint32_t levels = h.mipLevels ? h.mipLevels : 1;
        for (uint32_t l = 0; l < levels; ++l) {
            uint32_t imgSize; std::memcpy(&imgSize, p, 4); p += 4;
            glCompressedTexImage2D(GL_TEXTURE_2D, l, h.glInternalFormat, w, hh, 0, imgSize, p);
            p += (imgSize + 3) & ~3u;
            w = std::max(1u, w >> 1); hh = std::max(1u, hh >> 1);
        }
        setParams();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        created_.push_back(t);
        return t;
    }

    // Escolha do formato no pipeline de build (basisu/toktx): ASTC se GL_KHR_texture_compression_astc_ldr,
    // senão ETC2 (garantido no GLES 3.0+).
    // Apaga todas as texturas de modelos (nova cena). As texturas padrão 1x1 ficam.
    void releaseAll() {
        if (!created_.empty()) glDeleteTextures(GLsizei(created_.size()), created_.data());
        created_.clear();
        named_.clear();
        bytes = 0;
    }
    // Contexto GL perdido/recriado: os ids antigos não valem mais
    void forgetAll() { created_.clear(); named_.clear(); white_ = flat_ = 0; maxAniso_ = -1.f; }

    // Textura já enviada, pelo caminho do arquivo (modelos que dividem as mesmas imagens, ex.: o kit da cidade)
    GLuint named(const std::string& key) const { auto it = named_.find(key); return it == named_.end() ? 0 : it->second; }
    void setNamed(const std::string& key, GLuint id) { named_[key] = id; }

    static bool supportsAstc() {
        const char* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        return ext && std::strstr(ext, "GL_KHR_texture_compression_astc_ldr");
    }

private:
    static std::vector<uint8_t> halve(const uint8_t* px, int w, int h, int comp) {
        const int w2 = w / 2, h2 = h / 2;
        std::vector<uint8_t> out(size_t(w2) * h2 * comp);
        for (int y = 0; y < h2; ++y)
            for (int x = 0; x < w2; ++x)
                for (int c = 0; c < comp; ++c) {
                    const uint8_t* a = px + (size_t(2 * y) * w + 2 * x) * comp + c;
                    const uint8_t* b = a + size_t(w) * comp;
                    out[(size_t(y) * w2 + x) * comp + c] = uint8_t((a[0] + a[comp] + b[0] + b[comp] + 2) / 4);
                }
        return out;
    }
    GLuint solid(uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool srgb) {
        uint8_t px[4] = {r, g, b, a};
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        setParams();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);  // sem mips: textura 1x1
        return t;
    }
    void setParams() {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        // filtro anisotrópico: chão e paredes nítidos de longe e na diagonal (Ultra: 16x)
        if (anisotropia > 1.f) {
            if (maxAniso_ < 0.f) {
                while (glGetError() != GL_NO_ERROR) {}
                GLfloat m = 0.f;
                glGetFloatv(0x84FF /*GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT*/, &m);
                maxAniso_ = glGetError() == GL_NO_ERROR ? m : 0.f;
            }
            if (maxAniso_ > 1.f) glTexParameterf(GL_TEXTURE_2D, 0x84FE /*GL_TEXTURE_MAX_ANISOTROPY_EXT*/, std::min(anisotropia, maxAniso_));
        }
    }
    float maxAniso_ = -1.f;
    GLuint white_ = 0, flat_ = 0;
    std::map<std::string, GLuint> named_;
    std::vector<GLuint> created_;
};

}  // namespace eng
