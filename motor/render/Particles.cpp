#include "render/Particles.h"
#include <algorithm>
#include <cstddef>
#include "render/Renderer.h"

namespace eng {

bool ParticleSystem::init(Renderer& r) {
    prog_ = r.loadProgram("particle.vert", "particle.frag");
    if (!prog_) return false;
    uRight_ = glGetUniformLocation(prog_, "uRight");
    uUp_ = glGetUniformLocation(prog_, "uUp");
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(GpuInstance) * kMax, nullptr, GL_STREAM_DRAW);
    for (int k = 0; k < 4; ++k) {
        glEnableVertexAttribArray(k);
        glVertexAttribPointer(k, 4, GL_FLOAT, GL_FALSE, sizeof(GpuInstance), (void*)(sizeof(glm::vec4) * k));
        glVertexAttribDivisor(k, 1);
    }
    glBindVertexArray(0);
    count_ = 0;
    return true;
}

void ParticleSystem::shutdown() {
    glDeleteProgram(prog_);
    glDeleteBuffers(1, &vbo_);
    glDeleteVertexArrays(1, &vao_);
    prog_ = vbo_ = vao_ = 0;
}

void ParticleSystem::emit(const ParticleSpawn& s) {
    if (count_ >= kMax) return;  // orçamento cheio: descarta (sem alocação)
    P& p = parts_[count_++];
    p.pos = s.pos; p.vel = s.vel; p.age = 0.f; p.life = std::max(s.life, 0.01f);
    p.c0 = s.color0; p.c1 = s.color1;
    p.s0 = s.size0; p.s1 = s.size1;
    p.rot = s.rot; p.rotVel = s.rotVel; p.drag = s.drag; p.gravity = s.gravity; p.stretch = s.stretch;
    seed_ = seed_ * 1664525u + 1013904223u;
    p.seed = s.seed >= 0.f ? s.seed : (seed_ >> 8) / float(1 << 24);
    p.shape = s.shape; p.additive = s.additive; p.occlusion = s.occlusion;
    p.ancora = s.presa && ancoraAtual >= 0 && ancoraAtual < kAncoras ? int8_t(ancoraAtual) : int8_t(-1);
    p.novo = true;
    p.umQuadro = s.umQuadro;
    p.desenhada = false;
}

void ParticleSystem::moverAncora(int a, glm::vec3 delta) {
    for (int i = 0; i < count_; ++i)
        if (parts_[i].ancora == a) parts_[i].pos += delta;
}
void ParticleSystem::soltarAncora(int a) {
    for (int i = 0; i < count_; ++i)
        if (parts_[i].ancora == a) parts_[i].ancora = -1;
}

void ParticleSystem::update(float dt) {
    for (int i = 0; i < count_;) {
        P& p = parts_[i];
        // refeita todo quadro (raios colados na arma): já foi desenhada, sai. Antes ela durava até a próxima
        // atualização envelhecer e, como a recém-nascida não envelhece, era desenhada de novo no quadro seguinte no
        // lugar antigo (um raio "fantasma" atrasado atrás da arma quando a câmera mexia)
        if (p.umQuadro && p.desenhada) { parts_[i] = parts_[--count_]; continue; }
        // a que nasceu neste quadro não envelhece antes do 1º desenho: num celular lento (20 ou 5 quadros por
        // segundo, um quadro de 0,05 a 0,1 s) o clarão do tiro (0,05 s) e o rastro de um tiro de perto sumiam
        // antes de aparecer. Assim todo efeito aparece pelo menos uma vez, inteiro
        if (p.novo) { p.novo = false; ++i; continue; }
        p.age += dt;
        if (p.age >= p.life) { parts_[i] = parts_[--count_]; continue; }  // remove trocando com o último
        p.vel *= 1.f / (1.f + p.drag * dt);
        p.vel.y -= p.gravity * dt;
        p.pos += p.vel * dt;
        p.rot += p.rotVel * dt;
        ++i;
    }
}

int ParticleSystem::draw(const Camera& cam) {
    if (!count_ || !prog_) return 0;
    // Alfa (fumaça) primeiro, aditivo (fogo, magia) por cima: menos artefatos sem ordenar por distância
    int n = 0;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < count_; ++i) {
            P& p = parts_[i];
            if (p.additive != (pass == 1)) continue;
            p.desenhada = true;
            float t = p.age / p.life;
            glm::vec4 c = glm::mix(p.c0, p.c1, t);
            // entrada suave só para o que dura (fumaça); clarão, faísca e bala aparecem já no 1º quadro
            float fadeIn = p.life < 0.3f ? 1.f : std::min(1.f, p.age / (p.life * 0.08f + 1e-4f));
            float a = std::clamp(c.a * fadeIn, 0.f, 1.f);
            GpuInstance& g = gpu_[n++];
            g.posSize = glm::vec4(p.pos, glm::mix(p.s0, p.s1, t));
            g.color = p.additive ? glm::vec4(glm::vec3(c) * a, a * p.occlusion) : glm::vec4(glm::vec3(c) * a, a);
            g.velStretch = glm::vec4(p.vel, p.stretch);
            g.misc = glm::vec4(p.rot, float(p.shape), p.seed, 0.f);
        }
    if (n == 0) return 0;  // nada vivo (tudo apagou neste quadro)
    glm::mat3 r = glm::mat3_cast(cam.rotation);
    glm::vec3 right = r[0], up = r[1];
    glUseProgram(prog_);
    glUniform3fv(uRight_, 1, &right[0]);
    glUniform3fv(uUp_, 1, &up[0]);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    // só o que está vivo neste quadro (antes reservava as 6 mil vagas, ~384 KB, a cada quadro)
    glBufferData(GL_ARRAY_BUFFER, sizeof(GpuInstance) * n, gpu_, GL_STREAM_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    return 1;
}

}  // namespace eng
