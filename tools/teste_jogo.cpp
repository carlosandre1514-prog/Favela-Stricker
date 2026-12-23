// Testes do Favela Stricker no PC/CI: contexto GLES 3.2 sem janela (EGL surfaceless, Mesa), o motor com o jogo
// ligado nele (jogo_criar), desenha num FBO e salva PNGs. Uso:
//   favela_testes <pasta_shaders> <pasta_saida>
// Sem variável: partida, online e escada. Ou um só: SO_JOGO, SO_ONLINE, SO_ESCADA_EXTERNA, SO_MEMORIA=<projeto.json>,
// SO_RETRATOS_BLOCO (fotos das roupas), SO_PREVIAS="arma:skin,..." (fotos das armas), SO_PICOS (quadros lentos da
// Ressurgência), SO_ZONA (custo da fumaça da zona; NIVEL=0..3, TRIS=1, FOTOS_ZONA=1), SO_RESOLUCAO (resolução dinâmica)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <functional>
#include <glm/glm.hpp>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <sys/stat.h>
#include "json.hpp"
#include "platform/engine_c_api.h"
#include "jogo/jogo_api.h"
#include "jogo/MapaFavela.h"
#include "assets/TextureManager.h"
#include "engine/Engine.h"
#include "jogo/Partida.h"
#include "jogo/MapaFavela.h"

static const int W = std::getenv("LARGURA") ? std::atoi(std::getenv("LARGURA")) : 960, H = std::getenv("ALTURA") ? std::atoi(std::getenv("ALTURA")) : 540;  // (fotos maiores: LARGURA=1920 ALTURA=1080)
static GLuint g_fbo = 0;
static int g_fail = 0;
// as roupas na ordem da lista do jogo (jogo/Partida.cpp kSkins): o número é o que jogo_aparencia_roupa recebe
static const char* const kRoupas[] = {"bope", "guardiao", "samurai", "kitsune", "poseidon", "rei_sombrio", "cria", "lobo", "anubis", "oni", "farao"};
static constexpr int kNRoupas = int(sizeof(kRoupas) / sizeof(kRoupas[0]));

static void check(const char* what) {
    GLenum e = glGetError();
    if (e != GL_NO_ERROR) { std::printf("  [ERRO] glGetError 0x%x em %s\n", e, what); ++g_fail; }
}

static void frames(Engine* e, int n, float dt = 1.f / 60.f) {
    for (int i = 0; i < n; ++i) engine_frame(e, dt);
    glFinish();
    check("frame");
}

static void save(const std::string& dir, const char* name) {
    std::vector<unsigned char> px(W * H * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    std::string path = dir + "/" + name;
    stbi_write_png(path.c_str(), W, H, 4, px.data(), W * 4);
    std::printf("  salvo %s\n", path.c_str());
}

static void stats(Engine* e, const char* label) {
    float s[6];
    engine_get_stats(e, s);
    std::printf("  %-22s draws=%3.0f tris=%7.0f objetos=%4.0f cpu=%.2fms\n", label, s[3], s[4], s[5], s[2]);
}


int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);  // mensagens na hora (testes longos)
    if (argc < 3) { std::printf("uso: %s <shaders> <saida>\n", argv[0]); return 2; }
    std::string out = argv[2];

    auto getPlatformDisplay = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay dpy = getPlatformDisplay ? getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr)
                                        : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(dpy, nullptr, nullptr)) { std::printf("eglInitialize falhou\n"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint cfgAttr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE};
    EGLConfig cfg; EGLint ncfg = 0;
    eglChooseConfig(dpy, cfgAttr, &cfg, 1, &ncfg);
    const EGLint ctxAttr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, ncfg ? cfg : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ctxAttr);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { std::printf("contexto GLES 3.2 falhou\n"); return 1; }
    std::printf("GL: %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    // FBO no lugar da tela
    GLuint color, depth;
    glGenRenderbuffers(1, &color); glBindRenderbuffer(GL_RENDERBUFFER, color); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H);
    glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, W, H);
    glGenFramebuffers(1, &g_fbo); glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);

    auto tCreate = std::chrono::steady_clock::now();
    Engine* e = jogo_criar(argv[1]);  // motor + o jogo ligado nele
    std::printf("motor iniciado em %.2f s (%s)\n", std::chrono::duration<float>(std::chrono::steady_clock::now() - tCreate).count(),
                engine_abertura_tempos());
    if (!e) { std::printf("engine_create falhou (shaders?)\n"); return 1; }
    engine_set_target_fbo(e, g_fbo);
    engine_resize(e, W, H);
    check("init");

    // O projeto da partida (o mesmo do app e do site); as barracas de roupa ficam de fora (roupa é no mercado)
    const char* projPath = std::getenv("PROJETO") ? std::getenv("PROJETO") : "app/src/main/assets/exemplos/5_policia_x_bandidos.json";
    auto lerProjeto = [&](const char* path) {
        std::string txt;
        if (FILE* f = std::fopen(path, "rb")) { char b[65536]; size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) txt.append(b, n); std::fclose(f); }
        auto j = nlohmann::json::parse(txt.empty() ? "{}" : txt);
        nlohmann::json keep = nlohmann::json::array();
        for (auto& o : j["objetos"]) if (!(o.value("tipo", "") == "loja" && o.value("loja", "") == "roupas")) keep.push_back(o);
        j["objetos"] = keep;
        return j;
    };
    auto abrirPartida = [&]() {
        if (!engine_import_project(e, lerProjeto(projPath).dump().c_str())) { std::printf("  [ERRO] o projeto da partida não abriu: %s\n", engine_last_error(e)); ++g_fail; }
    };

    // Fotos livres do mapa (SO_VISTA="x,y,z,yaw,pitch,dist;..."): uma foto por ponto (vista_N.png), sem jogar
    if (const char* lv = std::getenv("SO_VISTA")) {
        abrirPartida();
        engine_set_time_of_day(e, 11.f);
        engine_set_quality(e, 2);
        std::string l = lv;
        int k = 0;
        for (size_t a = 0; a < l.size();) {
            size_t b = l.find(';', a); if (b == std::string::npos) b = l.size();
            float v[6] = {0, 0, 0, 0, 0.3f, 8.f};
            std::sscanf(l.substr(a, b - a).c_str(), "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
            a = b + 1;
            if (v[1] <= -1000.f) {  // y = -1000 - h: h metros acima do chão naquele ponto
                eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
                glm::vec3 hit; eng::GameObject* o = nullptr; float fr = 1.f;
                const float h = -1000.f - v[1];
                if (E->physics.raycastIgnoring({v[0], 300.f, v[2]}, {v[0], -100.f, v[2]}, nullptr, hit, o, fr)) v[1] = hit.y + h;
            }
            engine_set_camera(e, v[0], v[1], v[2], v[3], v[4], v[5]);
            frames(e, 3);
            save(out, ("vista_" + std::to_string(k++) + ".png").c_str());
        }
        engine_destroy(e);
        std::printf("OK\n");
        return 0;
    }
    // Vídeo de gameplay (SO_VIDEO=0 polícia | 1 bandido): o jogador joga sozinho (piloto automático, a mesma
    // inteligência dos robôs: anda pelo mapa, procura e troca tiro) com a câmera atrás do ombro. Os quadros vão
    // direto para o ffmpeg (video_<lado>.mp4) e os sons de cada quadro para sons_<lado>.txt (mixados depois por
    // tools/mixar_sons_video.py). DURACAO=segundos (padrão 75), ARMA, HORA (padrão 10).
    if (const char* lv = std::getenv("SO_VIDEO")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        const int lado = std::atoi(lv) ? 1 : 0;
        const int fps = 30, quadros = fps * (std::getenv("DURACAO") ? std::atoi(std::getenv("DURACAO")) : 75);
        const std::string arma = std::getenv("ARMA") ? std::getenv("ARMA") : (lado ? "ak47" : "m4a1");
        abrirPartida();
        jogo_escolhas(e, lado, lado ? 0 : 5, arma.c_str(), "");
        engine_set_first_person(e, 0);
        engine_set_play(e, 1);
        engine_set_time_of_day(e, std::getenv("HORA") ? float(std::atof(std::getenv("HORA"))) : 10.f);
        eng::matchOf(E).piloto = true;
        const std::string nome = lado ? "bandido" : "policial";
        char cmd[1024];
        std::snprintf(cmd, sizeof(cmd), "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r %d -i - -vf vflip "
                      "-c:v libx264 -preset veryfast -crf 21 -pix_fmt yuv420p '%s/video_%s.mp4'", W, H, fps, out.c_str(), nome.c_str());
        FILE* ff = popen(cmd, "w");
        FILE* sons = std::fopen((out + "/sons_" + nome + ".txt").c_str(), "w");
        if (!ff || !sons) { std::printf("  [ERRO] não abri o ffmpeg / o arquivo de sons\n"); return 1; }
        std::vector<unsigned char> px(size_t(W) * H * 4);
        float yawCam = E->editorCam.yaw;
        int abates = 0, mortes = 0;
        for (int q = 0; q < quadros; ++q) {
            // câmera atrás do ombro, virando junto com o corpo (suave)
            const int pf = eng::playerFighter(E);
            if (pf >= 0)
                if (eng::GameObject* g = E->scene.get(eng::matchOf(E).f[pf].root)) {
                    const glm::vec3 fw = g->transform.rotation * glm::vec3(0, 0, 1);
                    const float alvo = std::atan2(-fw.x, -fw.z);
                    float d = alvo - yawCam;
                    while (d > 3.14159f) d -= 6.28318f;
                    while (d < -3.14159f) d += 6.28318f;
                    yawCam += d * 0.08f;
                    E->editorCam.yaw = yawCam;
                    E->editorCam.pitch = 0.27f;
                    E->editorCam.distance = 4.3f;
                }
            engine_frame(e, 1.f / fps);
            const char* sl = engine_poll_sounds(e);
            for (const char* a = sl; *a;) {  // linhas "nome\tvolume\tpan"
                const char* fim = std::strchr(a, '\n');
                std::string linha(a, fim ? size_t(fim - a) : std::strlen(a));
                if (!linha.empty()) std::fprintf(sons, "%d\t%s\n", q, linha.c_str());
                if (!fim) break;
                a = fim + 1;
            }
            glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
            glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            std::fwrite(px.data(), 1, px.size(), ff);
            if (q % (fps * 10) == 0 && pf >= 0) {
                abates = eng::matchOf(E).f[pf].kills; mortes = eng::matchOf(E).f[pf].deaths;
                std::printf("  %3d s: abates %d · quedas %d · placar %d x %d\n", q / fps, abates, mortes, eng::matchOf(E).score[0], eng::matchOf(E).score[1]);
            }
        }
        pclose(ff);
        std::fclose(sons);
        const int pf = eng::playerFighter(E);
        std::printf("  vídeo %s: %d quadros · abates %d · quedas %d\n", nome.c_str(), quadros, pf >= 0 ? eng::matchOf(E).f[pf].kills : 0,
                    pf >= 0 ? eng::matchOf(E).f[pf].deaths : 0);
        engine_destroy(e);
        return 0;
    }
    // Ressurgência online (SO_BR_ONLINE=1): só gente (sem robôs), times e zona iguais em todos os celulares (mesma
    // semente), quem é de outro celular anda pela rede, cai pelo evento e volta quando volta lá; quem sai está fora.
    if (std::getenv("SO_BR_ONLINE")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        json ro = {{"semente", 4242}, {"jogadores", json::array()}};
        const char* ids[] = {"eu", "ana", "beto", "caio", "duda", "edu"};
        for (int i = 0; i < 6; ++i)
            ro["jogadores"].push_back({{"id", ids[i]}, {"nome", ids[i]}, {"time", i < 3 ? 0 : 1}, {"lado", i % 2}, {"skin", i % 5},
                                       {"arma", i % 2 ? "ak47" : "m4a1"}, {"arma2", ""}});
        ro["jogadores"][3]["roupa"] = "oni";  // (0.93: a chave da roupa; os outros, como um celular com versão mais velha)
        auto comecar = [&]() {
            abrirPartida();
            jogo_modo(e, 1);
            jogo_rede_sala(e, 1, "eu", ro.dump().c_str());
            jogo_escolhas(e, 1, 0, "ak47", "");
            engine_set_first_person(e, 1);
            engine_set_play(e, 1);
        };
        comecar();
        eng::TeamMatch& M = eng::matchOf(E);
        const glm::vec2 zona1 = M.zona.para;
        int robos = 0, remotos = 0;
        for (const eng::Fighter& f : M.f) { robos += f.bot && !f.remote; remotos += f.remote; }
        std::printf("  online: %zu lutadores, %d robôs, %d de outros celulares, %d times, 1ª zona em (%.1f, %.1f)\n", M.f.size(), robos, remotos,
                    M.times, zona1.x, zona1.y);
        if (M.f.size() != 6 || robos != 0 || remotos != 5 || M.times != 2) { std::printf("  [ERRO] escalação da Ressurgência online\n"); ++g_fail; }
        engine_set_play(e, 0);
        comecar();  // a mesma semente: a mesma zona (como em outro celular)
        const glm::vec2 zona2 = eng::matchOf(E).zona.para;
        std::printf("  de novo com a mesma semente: 1ª zona em (%.1f, %.1f)\n", zona2.x, zona2.y);
        if (glm::length(zona1 - zona2) > 0.01f) { std::printf("  [ERRO] a zona muda de um celular para outro\n"); ++g_fail; }
        {  // roupa de cada um na lista única: pela chave, ou pelo lado e o número dentro do lado (até a 0.92)
            const std::map<std::string, int> esperado = {{"eu", 0}, {"ana", 6}, {"beto", 2}, {"caio", 9}, {"duda", 4}, {"edu", 5}};
            std::string vistas;
            for (const eng::Fighter& f : eng::matchOf(E).f) {
                auto it = esperado.find(f.netId);
                vistas += " " + f.netId + "=" + std::to_string(f.skin);
                if (it == esperado.end() || f.skin != it->second) { std::printf("  [ERRO] roupa de %s: %d\n", f.netId.c_str(), f.skin); ++g_fail; }
            }
            std::printf("  roupas:%s\n", vistas.c_str());
        }
        frames(e, 30, 1.f / 30.f);
        // "beto" (do meu time) anda pela rede e cai pelo evento; volta quando volta lá
        int bi = -1;
        for (size_t i = 0; i < M.f.size(); ++i) if (M.f[i].netId == "beto") bi = int(i);
        float pp[3], rr[3], sc[3];
        engine_get_transform(e, engine_player_id(e), pp, rr, sc);
        json st = {{"beto", {{"p", {pp[0] + 3.f, pp[1], pp[2]}}, {"y", 0.0}, {"pi", 0.0}, {"v", true}, {"n", 0}, {"w", "m4a1"}}}};
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 30, 1.f / 30.f);
        const glm::vec3 bp = E->scene.get(M.f[bi].root)->transform.position;
        std::printf("  beto pela rede: a %.2f m de onde mandou\n", glm::length(bp - glm::vec3(pp[0] + 3.f, pp[1], pp[2])));
        if (glm::length(bp - glm::vec3(pp[0] + 3.f, pp[1], pp[2])) > 1.f) { std::printf("  [ERRO] o de outro celular não segue a rede\n"); ++g_fail; }
        {   // as 2 armas pela rede: a da mão (w) e a outra (w2, guardada no corpo); sem w2 (versão velha), só a da mão
            json st2 = st;
            st2["beto"]["w"] = "ak47"; st2["beto"]["w2"] = "doze";
            jogo_rede_aplicar(e, st2.dump().c_str());
            frames(e, 3, 1.f / 30.f);
            const eng::Fighter& b = M.f[bi];
            std::printf("  beto pela rede com 2 armas: mão %s, guardada %s\n", b.weapon.c_str(), b.secondary.c_str());
            if (b.weapon != "ak47" || b.primary != "ak47" || b.secondary != "doze") { std::printf("  [ERRO] a 2ª arma não chegou pela rede\n"); ++g_fail; }
            const int pj = eng::playerFighter(E);
            M.f[pj].secondary = "doze";
            const json col = json::parse(std::string(jogo_rede_coletar(e)));
            const std::string w2 = col.contains("eu") ? col["eu"].value("w2", "?") : "?";
            std::printf("  eu mando: mão %s, guardada %s\n", col.contains("eu") ? col["eu"].value("w", "?").c_str() : "?", w2.c_str());
            if (w2 != "doze") { std::printf("  [ERRO] a 2ª arma não vai pela rede\n"); ++g_fail; }
            M.f[pj].secondary = "";
            // pelo servidor: a da mão no pacote (sem w2) e a outra no evento "armas"; na troca chega uma parte antes
            jogo_rede_evento(e, json{{"t", "armas"}, {"id", "beto"}, {"w2", "ak47"}}.dump().c_str());
            frames(e, 2, 1.f / 30.f);
            const bool esperou = b.weapon == "ak47" && b.secondary == "doze";  // (as duas iguais um instante: espera)
            json st3 = st;
            st3["beto"]["w"] = "doze";
            st3["beto"].erase("w2");
            jogo_rede_aplicar(e, st3.dump().c_str());
            frames(e, 3, 1.f / 30.f);
            std::printf("  beto trocou (evento + pacote): mão %s, guardada %s%s\n", b.weapon.c_str(), b.secondary.c_str(), esperou ? "" : " (não esperou a outra parte)");
            if (!esperou || b.weapon != "doze" || b.secondary != "ak47") { std::printf("  [ERRO] a troca pelo servidor\n"); ++g_fail; }
        }
        jogo_rede_evento(e, json{{"t", "abate"}, {"v", "beto"}, {"a", "duda"}, {"arma", "AK-47"}}.dump().c_str());
        st["beto"]["v"] = false;
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 30 * 3, 1.f / 30.f);
        const bool caiu = M.f[bi].dead && !M.f[bi].fora;
        st["beto"]["v"] = true;
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 10, 1.f / 30.f);
        std::printf("  beto caiu (esperando, não está fora)=%d · voltou=%d\n", caiu, !M.f[bi].dead);
        if (!caiu || M.f[bi].dead) { std::printf("  [ERRO] queda/volta de quem é de outro celular\n"); ++g_fail; }
        // evento de abate perdido: o estado chega "caído" e, sem o evento, beto cai assim mesmo (1,5 s)
        st["beto"]["v"] = false;
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 30 * 2, 1.f / 30.f);
        const bool caiuSemEvento = M.f[bi].dead;
        // o celular dele diz que está fora: fica fora aqui também (mesmo com o time dele de pé neste celular)
        st["beto"]["f"] = true;
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 5, 1.f / 30.f);
        std::printf("  abate sem evento: caiu=%d · fora pelo celular dele=%d\n", caiuSemEvento, M.f[bi].fora);
        if (!caiuSemEvento || !M.f[bi].fora) { std::printf("  [ERRO] queda sem evento / fora vindo da rede\n"); ++g_fail; }
        // o time 2 inteiro sai da sala: está fora e o meu time vence
        for (const char* q : {"caio", "duda", "edu"}) jogo_rede_evento(e, json{{"t", "saiu"}, {"id", q}}.dump().c_str());
        frames(e, 5, 1.f / 30.f);
        std::printf("  time 2 saiu: colocação %d · estado %d (%s)\n", M.colocacao[1], E->game.state, E->game.message.c_str());
        if (!M.colocacao[1] || E->game.state != 1) { std::printf("  [ERRO] o time que saiu continua / sem vitória\n"); ++g_fail; }
        engine_set_play(e, 0);
        // solo: 4 pessoas, 4 times de 1; quem cai volta sozinho em 10 s (sem companheiro)
        ro = {{"semente", 77}, {"tamanho", 1}, {"jogadores", json::array()}};
        for (int i = 0; i < 4; ++i) ro["jogadores"].push_back({{"id", ids[i]}, {"nome", ids[i]}, {"time", i}, {"lado", 0}, {"skin", 0}, {"arma", "m4a1"}});
        comecar();
        frames(e, 30, 1.f / 30.f);
        const int pj = eng::playerFighter(E);
        E->game.playerHp = 0.f;
        frames(e, 2, 1.f / 30.f);
        const bool caiuSolo = M.f[pj].dead && !M.f[pj].fora;
        frames(e, 30 * 11, 1.f / 30.f);
        std::printf("  solo: %d times · caiu=%d (não fora) · voltou em 10 s=%d\n", M.times, caiuSolo, !M.f[pj].dead);
        if (M.times != 4 || !caiuSolo || M.f[pj].dead) { std::printf("  [ERRO] Ressurgência solo\n"); ++g_fail; }
        engine_set_play(e, 0);
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Battle Royale Ressurgência (SO_BR=1): 10 times de 4, renascer perto do time, time eliminado, zona fechando e
    // fim da partida (o jogador fica de pé o tempo todo para ver até o último time). PERFIL=n: tempo por quadro.
    if (std::getenv("SO_BR")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        if (std::getenv("NIVEL")) engine_set_quality(e, std::atoi(std::getenv("NIVEL")));  // (PERFIL num gráfico)
        jogo_modo(e, 1);
        jogo_escolhas(e, 1, 2, "ak47", "");
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        eng::TeamMatch& M = eng::matchOf(E);
        // o jogador não cai durante o teste (o time dele fica no jogo até o fim): vida cheia a cada quadro
        auto quadros = [&](int n, float dt) { for (int q = 0; q < n; ++q) { E->game.playerHp = E->game.playerMax; engine_frame(e, dt); } glFinish(); };
        int times[10] = {0};
        for (const eng::Fighter& f : M.f) if (f.team >= 0 && f.team < 10) ++times[f.team];
        int certos = 0;
        for (int t = 0; t < 10; ++t) certos += times[t] == 4;
        const int pf = eng::playerFighter(E);
        std::printf("  lutadores: %zu · times com 4: %d · jogador no time %d (roupa de %s) · nós de caminho: %zu\n", M.f.size(), certos,
                    pf >= 0 ? M.f[pf].team + 1 : -1, pf >= 0 && M.f[pf].lado ? "bandido" : "polícia", M.nav.size());
        if (M.f.size() != 40 || certos != 10 || pf < 0) { std::printf("  [ERRO] a partida não tem 10 times de 4\n"); ++g_fail; }
        if (std::getenv("BR_LOG")) {  // os primeiros segundos: quem cai e por quê
            size_t vistos = 0;
            for (int k = 0; k < 30 * 20; ++k) {
                frames(e, 1, 1.f / 30.f);
                if (M.feed.size() != vistos || (k % 30 == 0)) {
                    int mortos = 0;
                    for (const eng::Fighter& f : M.f) mortos += f.dead;
                    if (k % 30 == 0) std::printf("  %4.1f s: no chão %d\n", k / 30.f, mortos);
                    for (size_t q = 0; q < M.feed.size(); ++q)
                        if (M.feed[q].age < 0.05f) std::printf("     abate: %s -> %s (%s)\n", M.feed[q].killer.c_str(), M.feed[q].victim.c_str(), M.feed[q].weapon.c_str());
                    vistos = M.feed.size();
                }
            }
            engine_destroy(e);
            return 0;
        }
        frames(e, 4);
        save(out, "br_caindo.png");
        quadros(90, 1.f / 30.f);
        save(out, "br_inicio.png");
        {  // todos pousaram em cima do chão (ninguém atravessou o mapa caindo do céu)
            int abaixo = 0;
            for (const eng::Fighter& f : M.f)
                if (eng::GameObject* g = E->scene.get(f.root)) {
                    const glm::vec3 p = g->transform.position;
                    if (p.y < eng::mapHeight(E, p.x, p.z) - 1.5f) { ++abaixo; std::printf("     abaixo do chão: %s em (%.1f, %.1f, %.1f), chão %.1f\n", f.name.c_str(), p.x, p.y, p.z, eng::mapHeight(E, p.x, p.z)); }
                }
            std::printf("  pouso: %d de %zu abaixo do chão\n", abaixo, M.f.size());
            if (abaixo) { std::printf("  [ERRO] alguém atravessou o chão caindo\n"); ++g_fail; }
        }
        if (std::getenv("PERFIL")) {
            double w = 0, sb = 0, rd = 0;
            const int nq = std::max(1, std::atoi(std::getenv("PERFIL")));
            for (int k = 0; k < nq; ++k) {
                engine_player_input(e, std::sin(k * 0.02f), 1.f, 1);
                frames(e, 1, 1.f / 30.f);
                float pr[3]; engine_get_profile(e, pr);
                w += pr[0]; sb += pr[1]; rd += pr[2];
            }
            engine_player_input(e, 0.f, 0.f, 0);
            std::printf("  CPU por quadro (40 lutadores): mundo %.2f ms · preparar desenho %.2f ms · desenhar %.2f ms\n", w / nq, sb / nq, rd / nq);
            float st[6]; engine_get_stats(e, st);
            std::printf("  último quadro: %.0f chamadas de desenho · %.0f triângulos\n", st[3], st[4]);
        }
        auto matar = [&](int i) { if (eng::GameObject* g = E->scene.get(M.f[i].root)) E->module->onDamage(E, g, 500.f); };
        // renascer: um robô do time 4 cai com os companheiros de pé -> volta em 10 s
        int alvo = -1;
        for (size_t i = 0; i < M.f.size(); ++i) if (M.f[i].team == 3 && !M.f[i].dead) { alvo = int(i); break; }
        if (alvo >= 0) {
            matar(alvo);
            const bool caiu = M.f[alvo].dead;
            quadros(30 * 9, 1.f / 30.f);
            const bool aindaNoChao = M.f[alvo].dead;
            quadros(30 * 2, 1.f / 30.f);
            std::printf("  renascer: caiu=%d, aos 9 s no chão=%d, aos 11 s de pé=%d, fora=%d\n", caiu, aindaNoChao, !M.f[alvo].dead, M.f[alvo].fora);
            if (!caiu || !aindaNoChao || M.f[alvo].dead || M.f[alvo].fora) { std::printf("  [ERRO] não renasceu em 10 s\n"); ++g_fail; }
        }
        // time inteiro no chão ao mesmo tempo: eliminado
        for (size_t i = 0; i < M.f.size(); ++i) if (M.f[i].team == 6) matar(int(i));
        quadros(2, 1.f / 30.f);
        std::printf("  time 7 todo no chão: colocação %d (0 = vivo)\n", M.colocacao[6]);
        if (!M.colocacao[6]) { std::printf("  [ERRO] o time eliminado continua no jogo\n"); ++g_fail; }
        // a zona fechando até o fim (o jogador não cai: vê até o último time)
        float t = 0.f, raio0 = M.zona.r;
        int ultimaFase = -1;
        while (E->game.state == 0 && t < 700.f) {
            E->game.playerHp = E->game.playerMax;
            engine_frame(e, 0.1f);
            t += 0.1f;
            if (M.zona.fase != ultimaFase) {
                ultimaFase = M.zona.fase;
                int tv = 0, jv = 0;
                for (int k = 0; k < 10; ++k) tv += M.colocacao[k] == 0;
                for (const eng::Fighter& f : M.f) jv += !f.fora;
                std::printf("  %4.0f s: fase %d da zona, raio %5.1f m, times vivos %d, jogadores %d\n", t, M.zona.fase + 1, M.zona.r, tv, jv);
                if (M.zona.fase == 2) save(out, "br_fase3.png");
                if (M.zona.fase == 1 && std::getenv("PAREDE")) {  // foto da parede da zona: perto da borda, olhando para fora
                    const int pj = eng::playerFighter(E);
                    if (eng::GameObject* g = E->scene.get(M.f[pj].root)) {
                        const glm::vec2 dir = glm::normalize(glm::vec2(1.f, 0.4f));
                        const glm::vec2 q = M.zona.c + dir * (M.zona.r - 9.f);
                        g->transform.setPosition(glm::vec3(q.x, eng::mapHeight(E, q.x, q.y) + 12.f, q.y));
                        if (g->rigidBody) E->physics.syncFromTransform(*g->rigidBody);
                        E->editorCam.yaw = std::atan2(-dir.x, -dir.y);
                        E->editorCam.pitch = 0.05f;
                        for (int k = 0; k < 60; ++k) { E->game.playerHp = E->game.playerMax; engine_frame(e, 1.f / 30.f); }
                        glFinish();
                        save(out, "br_parede.png");
                    }
                }
            }
        }
        glFinish();
        save(out, "br_fim.png");
        std::printf("  fim aos %.0f s: estado %d (%s) · raio da zona %.1f m (começou com %.0f)\n", t, E->game.state, E->game.message.c_str(), M.zona.r, raio0);
        if (E->game.state != 1) { std::printf("  [ERRO] a partida não terminou com o último time de pé\n"); ++g_fail; }
        std::string hud = jogo_hud(e);
        if (hud.find("\"br\"") == std::string::npos) { std::printf("  [ERRO] HUD sem os dados da Ressurgência\n"); ++g_fail; }
        engine_set_play(e, 0);
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Arma do jogador com skin na partida (SO_SKIN="ak47:dragao_azul", TIME=0/1): foto em primeira pessoa
    if (const char* sk = std::getenv("SO_SKIN")) {
        std::string a = sk, arma = a.substr(0, a.find(':')), skin = a.find(':') == std::string::npos ? "" : a.substr(a.find(':') + 1);
        const int time = std::getenv("TIME") ? std::atoi(std::getenv("TIME")) : 1;
        abrirPartida();
        jogo_skin_arma(e, arma.c_str(), skin.c_str());
        jogo_escolhas(e, time, 0, arma.c_str(), "");
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        frames(e, 60);
        std::printf("  hora no começo da partida: %.2f h\n", engine_get_time_of_day(e));
        const std::string nomeSkin = arma + (skin.empty() ? "" : "_" + skin);
        save(out, ("skin_fp_" + nomeSkin + ".png").c_str());
        if (std::getenv("MIRAR")) {  // mirando (a alça e a massa de mira na linha do olhar)
            engine_player_aim(e, 1);
            frames(e, 40);
            save(out, ("skin_mira_" + nomeSkin + ".png").c_str());
            engine_player_aim(e, 0);
            frames(e, 20);
        }
        if (std::getenv("PERFIL")) {  // tempo de CPU por quadro na partida (média de 300 quadros, correndo)
            double w = 0, sb = 0, rd = 0;
            const int nq = std::max(1, std::atoi(std::getenv("PERFIL")));
            for (int k = 0; k < nq; ++k) {
                engine_player_input(e, std::sin(k * 0.02f), 1.f, 1);
                frames(e, 1, 1.f / 30.f);
                float pr[3]; engine_get_profile(e, pr);
                w += pr[0]; sb += pr[1]; rd += pr[2];
            }
            std::printf("  CPU por quadro: mundo %.2f ms · preparar desenho %.2f ms · desenhar %.2f ms\n", w / nq, sb / nq, rd / nq);
            float st[6]; engine_get_stats(e, st);
            float me[4]; engine_memory_stats(e, me);
            std::printf("  último quadro: %.0f chamadas de desenho · %.0f triângulos · memória: texturas %.0f MB, malhas %.0f MB\n", st[3], st[4], me[0], me[1]);
        }
        if (std::getenv("HORAS")) {  // o dia passando: um quadro de 0,5 s por vez
            for (int min = 1; min <= (std::getenv("HORAS") ? std::atoi(std::getenv("HORAS")) : 1); ++min) {
                for (int k = 0; k < 120; ++k) engine_frame(e, 0.5f);
                std::printf("  %2d min de partida: %.1f h\n", min, engine_get_time_of_day(e));
            }
        }
        if (std::getenv("CORRER")) {  // correndo e atirando: o clarão tem que ficar na boca do cano
            for (int k = 0; k < 40; ++k) { engine_player_input(e, 0.f, 1.f, 1); frames(e, 1); }
            for (int k = 0; k < 3; ++k) { engine_player_input(e, 0.f, 1.f, 1); engine_player_fire(e); frames(e, 1); }
            save(out, ("correndo_" + nomeSkin + ".png").c_str());
        }
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }

    auto steer = [&](int ch, int maxFrames, const std::function<glm::vec2(glm::vec3)>& dirOf, int run = 0) {
        float p[3], r[3], sc[3];
        for (int k = 0; k < maxFrames; ++k) {
            engine_get_transform(e, ch, p, r, sc);
            glm::vec2 d = dirOf(glm::vec3(p[0], p[1], p[2]));
            if (std::getenv("DEPURAR") && k % 40 == 0) std::printf("    %3d: %.2f %.2f %.2f -> %.2f %.2f\n", k, p[0], p[1], p[2], d.x, d.y);
            if (glm::length(d) > 1.f) d = glm::normalize(d);
            engine_set_camera(e, p[0], p[1] + 1.f, p[2], 0.f, 0.3f, 4.f);
            engine_player_input(e, d.x, -d.y, run);
            frames(e, 1);
        }
        engine_player_input(e, 0.f, 0.f, 0);
        engine_get_transform(e, ch, p, r, sc);
        return glm::vec3(p[0], p[1], p[2]);
    };
    auto placeChar = [&](int ch, glm::vec3 at) {
        float p[3], r[3], sc[3];
        engine_get_transform(e, ch, p, r, sc);
        p[0] = at.x; p[1] = at.y; p[2] = at.z;
        engine_set_transform(e, ch, p, r, sc);
    };

    auto jogo = [&]() {
        using nlohmann::json;
        std::printf("[33] jogo em primeira pessoa\n");
        abrirPartida();
        engine_set_quality(e, 1);
        jogo_escolhas(e, 0, 2, "m4a1", "smg");  // (troca rápida: a Sub 9mm como segunda arma)
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, 0.05f, 3.f);
        frames(e, 30);
        auto hud = [&]() { return json::parse(std::string(jogo_hud(e))); };
        json h = hud();
        std::printf("  HUD: %s\n", h.dump().substr(0, 400).c_str());
        if (!h.value("ativo", false) || h["armas"][0]["arma"] != "m4a1") { std::printf("  [ERRO] arma escolhida não entrou\n"); ++g_fail; }
        save(out, "33_quadril.png");
        engine_player_aim(e, 1);
        frames(e, 30);
        save(out, "33_mira.png");
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, -0.55f, 3.f);
        frames(e, 10);
        save(out, "33_mira_cima.png");
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, 0.6f, 3.f);
        frames(e, 10);
        save(out, "33_mira_baixo.png");
        engine_player_aim(e, 0);
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, 0.05f, 3.f);
        for (int k = 0; k < 40; ++k) { engine_player_fire(e); frames(e, 1); if (k == 6) save(out, "33_tiro_quadril.png"); }
        h = hud();
        int balas = h["armas"][0]["balas"];
        std::printf("  depois de atirar: %d balas, reserva %d\n", balas, int(h["armas"][0]["reserva"]));
        if (balas >= 30) { std::printf("  [ERRO] as balas não gastaram\n"); ++g_fail; }
        engine_player_reload(e);
        frames(e, 2);
        if (!hud().value("recarregando", false)) { std::printf("  [ERRO] não recarregou\n"); ++g_fail; }
        frames(e, 150);
        jogo_trocar_arma(e);
        frames(e, 20);
        h = hud();
        if (h.value("slot", 0) != 1) { std::printf("  [ERRO] troca rápida não trocou\n"); ++g_fail; }
        save(out, "33_pistola.png");
        engine_player_aim(e, 1);
        frames(e, 25);
        save(out, "33_pistola_mira.png");
        engine_player_aim(e, 0);
        jogo_trocar_arma(e);
        frames(e, 10);
        engine_player_input(e, 0.f, 1.f, 1);
        frames(e, 40);
        save(out, "33_correndo.png");
        engine_player_input(e, 0.f, 0.f, 0);
        engine_player_crouch(e, 1);
        frames(e, 30);
        save(out, "33_agachado.png");
        engine_player_crouch(e, 0);
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, -0.15f, 3.f);
        frames(e, 5);
        if (!jogo_granada(e)) { std::printf("  [ERRO] granada não saiu\n"); ++g_fail; }
        frames(e, 25);
        save(out, "33_granada.png");
        frames(e, 170);
        save(out, "33_granada_explodiu.png");
        h = hud();
        std::printf("  granadas: %d, placar %s\n", int(h["granadas"]), h["placar"].dump().c_str());
        if (h["granadas"] != 1) { std::printf("  [ERRO] contador de granadas\n"); ++g_fail; }
        for (int k = 0; k < 30 * 40; ++k) frames(e, 1, 1.f / 30.f);
        h = hud();
        std::printf("  após 40 s: placar %s, você %d abates %d mortes\n", h["placar"].dump().c_str(), int(h["abates"]), int(h["mortes"]));
        save(out, "33_depois.png");
        engine_set_play(e, 0);
        engine_set_first_person(e, 0);
    };
    // Partida online simulada: eu (quem criou a sala), um aliado e um adversário "de outro celular"
    auto online = [&]() {
        using nlohmann::json;
        std::printf("[34] online (rede simulada)\n");
        abrirPartida();
        json roster = json::array({{{"id", "eu"}, {"nome", "Eu"}, {"time", 0}, {"skin", 1}, {"arma", "m4a1"}},
                                   {{"id", "amigo"}, {"nome", "Amigo"}, {"time", 1}, {"skin", 2}, {"arma", "ak47"}, {"arma2", ""},
                                    {"skins", {{"ak47", "dragao_azul"}}}},
                                   {{"id", "aliado"}, {"nome", "Aliado"}, {"time", 0}, {"skin", 3}, {"arma", "m4a1"}}});
        jogo_rede_sala(e, 1, "eu", roster.dump().c_str());
        jogo_escolhas(e, 0, 1, "m4a1", "");
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, 0.f, 3.f);
        frames(e, 20);
        auto hud = [&]() { return json::parse(std::string(jogo_hud(e))); };
        json h = hud();
        int n = 0; bool amigo = false;
        for (auto& p : h["jogadores"]) { ++n; if (p["nome"] == "Amigo") amigo = true; }
        std::printf("  lutadores: %d (Amigo na partida: %s)\n", n, amigo ? "sim" : "não");
        if (n != 3 || !amigo) { std::printf("  [ERRO] escalação online (só gente, sem robôs)\n"); ++g_fail; }
        json mine = json::parse(std::string(jogo_rede_coletar(e)));
        std::printf("  meus lutadores: %zu\n", mine.size());
        if (mine.size() != 1 || !mine.contains("eu")) { std::printf("  [ERRO] estado enviado\n"); ++g_fail; }
        // o amigo aparece 9 m na minha frente
        float p[3], r[3], sc[3];
        engine_get_transform(e, engine_player_id(e), p, r, sc);
        json st = {{"amigo", {{"p", {p[0], p[1], p[2] - 9.f}}, {"y", 0.0}, {"pi", 0.0}, {"c", false}, {"a", true}, {"w", "ak47"}, {"v", true}, {"n", 0}}}};
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 20);
        st["amigo"]["n"] = 3;  // ele atirou 3 vezes
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 3);
        save(out, "34_amigo.png");
        jogo_rede_eventos(e);  // limpa
        engine_player_aim(e, 1);
        frames(e, 25);
        for (int k = 0; k < 20; ++k) { engine_player_fire(e); frames(e, 1); }
        json ev = json::parse(std::string(jogo_rede_eventos(e)));
        int danos = 0;
        for (auto& x : ev) if (x["t"] == "dano" && x["alvo"] == "amigo") ++danos;
        std::printf("  tiros que acertaram o amigo (eventos de dano): %d\n", danos);
        if (danos == 0) { std::printf("  [ERRO] tiro no jogador remoto não virou evento\n"); ++g_fail; }
        // o amigo me acerta: caio e aviso todo mundo
        jogo_rede_evento(e, json{{"t", "dano"}, {"alvo", "eu"}, {"dano", 150}, {"de", "amigo"}, {"arma", "AK-74"}}.dump().c_str());
        frames(e, 2);
        ev = json::parse(std::string(jogo_rede_eventos(e)));
        bool abate = false;
        for (auto& x : ev) if (x["t"] == "abate" && x["v"] == "eu" && x["a"] == "amigo") abate = true;
        h = hud();
        std::printf("  depois do tiro do amigo: morto=%d placar %s, aviso de abate %s\n", int(h.value("morto", false)), h["placar"].dump().c_str(), abate ? "sim" : "não");
        if (!abate || h["placar"][1] != 1) { std::printf("  [ERRO] abate do jogador local\n"); ++g_fail; }
        // eu abato o amigo (aviso que chegou do celular dele), com skin na minha M4A1: o abate sai com a skin
        jogo_skin_arma(e, "m4a1", "neon");
        jogo_rede_evento(e, json{{"t", "abate"}, {"v", "amigo"}, {"a", "eu"}, {"arma", "M4A1"}}.dump().c_str());
        frames(e, 2);
        h = hud();
        std::printf("  depois de abater o amigo: placar %s, meus abates %d\n", h["placar"].dump().c_str(), int(h["abates"]));
        if (h["placar"][0] != 1 || h["abates"] != 1) { std::printf("  [ERRO] abate recebido\n"); ++g_fail; }
        {
            const json& fd = h["abatidos"].back();
            std::printf("  abate com skin: quadro skin=%s\n", fd.value("skin", "").c_str());
            if (fd.value("skin", "") != "m4a1:neon") {
                std::printf("  [ERRO] abate com skin\n"); ++g_fail;
            }
        }
        jogo_skin_arma(e, "m4a1", "");
        st["amigo"]["v"] = true; st["amigo"]["p"] = {p[0] + 3.f, p[1], p[2] - 12.f};
        jogo_rede_aplicar(e, st.dump().c_str());
        frames(e, 30);
        jogo_rede_evento(e, json{{"t", "granada"}, {"de", "amigo"}, {"p", {p[0], p[1] + 1.5f, p[2] - 6.f}}, {"v", {0, 3, 4}}}.dump().c_str());
        frames(e, 200);
        jogo_rede_evento(e, json{{"t", "saiu"}, {"id", "amigo"}}.dump().c_str());
        frames(e, 10);
        save(out, "34_depois.png");
        engine_set_play(e, 0);
        engine_set_first_person(e, 0);
        jogo_rede_sala(e, 0, "", "");
    };
    // Memória do jogo do APK: abre o projeto da partida (o mesmo do app) e joga uns segundos.
    // SO_MEMORIA = caminho do json; o nível gráfico vem de shaders/qualidade.txt (0 a 3)
    if (const char* proj = std::getenv("SO_MEMORIA")) {
        auto mem = [&](const char* fase) {
            long rss = 0, pico = 0;
            if (FILE* f = std::fopen("/proc/self/status", "r")) {
                char l[256];
                while (std::fgets(l, sizeof l, f)) { std::sscanf(l, "VmRSS: %ld", &rss); std::sscanf(l, "VmHWM: %ld", &pico); }
                std::fclose(f);
            }
            float m[4] = {};
            engine_memory_stats(e, m);
            std::printf("  %-26s RAM %4ld MB (pico %4ld MB) · texturas %4.0f MB · malhas %4.0f MB (%.0f)\n", fase, rss / 1024, pico / 1024, m[0], m[1], m[2]);
        };
        mem("motor criado");
        auto j = lerProjeto(proj);
        auto t0 = std::chrono::steady_clock::now();
        if (!engine_import_project(e, j.dump().c_str())) { std::printf("  projeto não abriu\n"); ++g_fail; }
        std::printf("  projeto aberto em %.2f s\n", std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count());
        engine_set_camera(e, 0.f, 8.f, 20.f, 3.6f, 0.42f, 115.f);
        frames(e, 5);
        mem("menu (mapa ao fundo)");
        save(out, "40_menu.png");
        jogo_escolhas(e, 0, 0, "m4a1", "");
        engine_set_first_person(e, 1);
        t0 = std::chrono::steady_clock::now();
        engine_set_play(e, 1);
        std::printf("  partida começou em %.2f s\n", std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count());
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, 0.05f, 3.f);
        frames(e, 120);
        mem("partida (10 lutadores)");
        {   // celular e PC comprimem (ETC2): textura grande descomprimida = algum caminho ficou de fora
            auto& tm = eng::TextureManager::instance();
            size_t nEtc = 0, bEtc = 0, bTotal = 0;
            for (const auto& i : tm.infos) {
                bTotal += i.bytes;
                if (i.comprimida) { ++nEtc; bEtc += i.bytes; }
                else if (tm.comprimir && size_t(i.w) * i.h >= 128 * 128) {
                    std::printf("  [ERRO] textura sem compressão: %dx%d %s\n", i.w, i.h, i.rotulo.c_str());
                    ++g_fail;
                }
            }
            std::printf("  texturas ETC2: %zu de %zu (%.1f de %.1f MB)\n", nEtc, tm.infos.size(), bEtc / 1048576.0, bTotal / 1048576.0);
            if (tm.comprimir && bTotal > (60u << 20)) {  // Leve com textura avançada: ~21 MB (eram 229 sem compressão)
                std::printf("  [ERRO] texturas demais para um celular de 4 GB: %.0f MB\n", bTotal / 1048576.0);
                ++g_fail;
            }
        }
        if (std::getenv("TEXTURAS")) {  // as texturas que mais ocupam (de onde vieram, tamanho, comprimida ou não)
            auto& tm = eng::TextureManager::instance();
            std::vector<eng::TextureManager::Info> v = tm.infos;
            std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.bytes > b.bytes; });
            std::map<std::string, std::pair<size_t, int>> grupos;  // por pasta/tipo
            for (const auto& i : v) {
                std::string g = i.rotulo;
                if (size_t p = g.find("/personagens/"); p != std::string::npos) g = "personagens";
                else if (size_t q = g.find("/armas/"); q != std::string::npos) g = "armas";
                else if (g.rfind("material:", 0) == 0) g = "materiais do mapa (" + g.substr(g.rfind(':') + 1) + ")";
                else if (size_t r = g.find("/kit/"); r != std::string::npos) g = "kit: " + g.substr(r + 5, g.find('/', r + 5) - r - 5);
                grupos[g].first += i.bytes; grupos[g].second++;
            }
            std::printf("  texturas por grupo:\n");
            std::vector<std::pair<std::string, std::pair<size_t, int>>> gs(grupos.begin(), grupos.end());
            std::sort(gs.begin(), gs.end(), [](const auto& a, const auto& b) { return a.second.first > b.second.first; });
            for (const auto& [g, q] : gs) std::printf("    %6.1f MB  %3d  %s\n", q.first / 1048576.0, q.second, g.c_str());
            std::printf("  as 25 maiores:\n");
            for (size_t k = 0; k < v.size() && k < 25; ++k)
                std::printf("    %6.1f MB  %4dx%-4d %s %s\n", v[k].bytes / 1048576.0, v[k].w, v[k].h, v[k].comprimida ? "ETC2" : "RGBA", v[k].rotulo.c_str());
        }
        {   // loja de armas na base: botão no HUD, abre, granada sem dinheiro é recusada
            auto hud = nlohmann::json::parse(std::string(jogo_hud(e)));
            std::string label = hud.value("interagir", "");
            std::printf("  na base: botão \"%s\", $%d\n", label.c_str(), hud.value("dinheiro", -1));
            if (label.find("Loja de armas") == std::string::npos) { std::printf("  [ERRO] sem loja na base\n"); ++g_fail; }
            engine_interact(e);
            std::string loja = jogo_loja(e);
            auto lj = nlohmann::json::parse(loja.empty() ? "{}" : loja);
            std::printf("  loja: %s, %zu itens\n", lj.value("loja", "?").c_str(), lj.contains("itens") ? lj["itens"].size() : 0);
            if (!lj.contains("itens") || lj["itens"].size() < 3) { std::printf("  [ERRO] loja vazia\n"); ++g_fail; }
            std::printf("  granada: %s\n", jogo_loja_comprar(e, 200, -1));
            jogo_loja_fechar(e);
        }
        save(out, "40_partida.png");
        stats(e, "partida");
        if (std::getenv("TRIS")) {  // de onde vêm os triângulos (por nome de objeto)
            std::map<std::string, long> por;
            eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
            E->renderer.trisPorNome = &por;
            frames(e, 1);
            E->renderer.trisPorNome = nullptr;
            std::vector<std::pair<long, std::string>> v;
            long tot = 0;
            for (auto& [n, t] : por) { v.push_back({t, n}); tot += t; }
            std::sort(v.rbegin(), v.rend());
            std::printf("  triângulos por objeto (total %ld):\n", tot);
            for (size_t i = 0; i < v.size() && i < 25; ++i) std::printf("    %7ld  %s\n", v[i].first, v[i].second.c_str());
        }
        {   // de cima, olhando o mapa inteiro (onde a distância de visão e os detalhes contam)
            engine_set_first_person(e, 0);
            engine_set_camera(e, 0.f, 22.f, 45.f, 0.f, 0.35f, 30.f);
            frames(e, 5);
            stats(e, "partida (de cima)");
            save(out, "40_de_cima.png");
            engine_set_first_person(e, 1);
            frames(e, 3);
        }
        engine_set_play(e, 0);
        engine_set_first_person(e, 0);
        frames(e, 5);
        jogo_escolhas(e, 1, 0, "ak47", "");  // bandido de cabelo 3D (Rubro): na primeira pessoa o cabelo não aparece
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        frames(e, 60);
        engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, -0.5f, 3.f);  // olhando para cima: se o cabelo aparecesse, taparia aqui
        frames(e, 5);
        save(out, "41_bandido_cabelo_fp.png");
        mem("2ª partida");
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Escada externa em zigue-zague (casa de 3 andares da favela): o boneco sobe da rua até a laje do telhado
    // Escada externa em Z das casas do mapa (SO_ESCADA_Z=1): o boneco sobe a escada de duas casas (lance, patamar do
    // fundo, vira, lance, patamar da frente... até a laje) e tem que terminar em cima da laje
    if (std::getenv("SO_ESCADA_Z")) {
        using nlohmann::json;
        engine_import_project(e, json{{"formato", "motor3d-projeto"}, {"mapa", {{"semente", 5}, {"tipo", "favela"}}}, {"objetos", json::array()}}.dump().c_str());
        std::vector<eng::CasaEscadaZ> casas = eng::favelaEscadasZ();
        std::printf("  casas com escada em Z: %zu\n", casas.size());
        if (casas.size() < 10) { std::printf("  [ERRO] poucas casas com escada em Z\n"); ++g_fail; }
        std::sort(casas.begin(), casas.end(), [](const eng::CasaEscadaZ& a, const eng::CasaEscadaZ& b) {
            return glm::length(glm::vec2(a.pos.x, a.pos.z - 40.f)) < glm::length(glm::vec2(b.pos.x, b.pos.z - 40.f));
        });
        std::vector<eng::CasaEscadaZ> teste;
        for (const auto& c : casas) if (c.andares >= 2 && teste.size() < 1) teste.push_back(c);
        for (const auto& c : casas) if (c.andares >= 3 && teste.size() < 2) teste.push_back(c);
        for (const auto& c : casas) if (c.andares == 1 && teste.size() < 3) teste.push_back(c);
        const int ch = engine_create_random_character(e, 7, 1);
        engine_set_play(e, 1);
        int n = 0;
        for (const auto& C : teste) {
            const float cy = std::cos(C.yaw), sy = std::sin(C.yaw);
            auto mundo = [&](float lx, float lz) { return glm::vec3(C.pos.x + lx * cy + lz * sy, C.pos.y, C.pos.z - lx * sy + lz * cy); };
            auto local = [&](glm::vec3 p) { float dx = p.x - C.pos.x, dz = p.z - C.pos.z; return glm::vec2(dx * cy - dz * sy, dx * sy + dz * cy); };
            auto dirMundo = [&](glm::vec2 d) { return glm::vec2(d.x * cy + d.y * sy, -d.x * sy + d.y * cy); };
            const float lane = 0.9f, xo = -C.w / 2, xoC = xo + lane * 0.5f, xiC = xo + lane + 0.05f + lane * 0.5f, xCasa = xo + 2.f * lane + 0.05f;
            float Ld = 0.9f; if (C.d - 2.f * Ld > 3.f) Ld = (C.d - 3.f) * 0.5f;
            const float zF = C.d / 2, zB = -C.d / 2;
            placeChar(ch, mundo(xoC, zF - Ld * 0.5f) + glm::vec3(0.f, 0.4f, 0.f));
            frames(e, 20);
            int etapa = 0, andar = 0;
            glm::vec3 fim = steer(ch, 2400, [&](glm::vec3 p) -> glm::vec2 {
                glm::vec2 l = local(p);
                switch (etapa) {
                    case 0: if (l.y < zB + Ld * 0.45f) { etapa = 1; return {0.f, 0.f}; } return dirMundo({(xoC - l.x) * 3.f, -1.f});
                    case 1: if (l.x > xiC - 0.05f) { etapa = 2; return {0.f, 0.f}; } return dirMundo({1.f, (zB + Ld * 0.5f - l.y) * 2.f});
                    case 2: if (l.y > zF - Ld * 0.45f) { etapa = andar + 1 < C.andares ? 3 : 4; return {0.f, 0.f}; } return dirMundo({(xiC - l.x) * 3.f, 1.f});
                    case 3: if (l.x < xoC + 0.05f) { ++andar; etapa = 0; return {0.f, 0.f}; } return dirMundo({-1.f, (zF - Ld * 0.5f - l.y) * 2.f});
                    case 4: if (l.x > xCasa + 1.2f) { etapa = 5; return {0.f, 0.f}; } return dirMundo({1.f, 0.f});
                    default: return {0.f, 0.f};
                }
            });
            const glm::vec2 lf = local(fim);
            const float laje = C.pos.y + C.andares * 3.f;
            std::printf("  casa de %d andar(es) em %.1f %.1f: terminou em y %.2f (laje %.2f), x local %.2f, etapa %d\n", C.andares, C.pos.x, C.pos.z, fim.y, laje, lf.x, etapa);
            engine_set_camera(e, fim.x, fim.y + 1.f, fim.z, C.yaw + 2.4f, 0.35f, 7.f);
            frames(e, 2);
            save(out, ("escada_z_" + std::to_string(n++) + ".png").c_str());
            if (etapa < 5 || std::abs(fim.y - laje) > 0.4f) { std::printf("  [ERRO] não chegou na laje pela escada\n"); ++g_fail; }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Portas das casas do mapa (SO_PORTA_CASA=1): o boneco anda da viela para dentro do térreo (a porta abre sozinha),
    // volta para fora, e um tiro de fora abre a porta (sem ninguém perto)
    if (std::getenv("SO_PORTA_CASA")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        engine_import_project(e, json{{"formato", "motor3d-projeto"}, {"mapa", {{"semente", 5}, {"tipo", "favela"}}}, {"objetos", json::array()}}.dump().c_str());
        std::vector<eng::CasaPorta> portas = eng::favelaPortas();
        std::printf("  casas com porta: %zu, portas no motor: %zu\n", portas.size(), E->doors.size());
        if (portas.size() < 100) { std::printf("  [ERRO] poucas casas com porta\n"); ++g_fail; }
        std::sort(portas.begin(), portas.end(), [](const eng::CasaPorta& a, const eng::CasaPorta& b) {
            return glm::length(glm::vec2(a.pos.x, a.pos.z - 40.f)) < glm::length(glm::vec2(b.pos.x, b.pos.z - 40.f));
        });
        const int ch = engine_create_random_character(e, 7, 1);
        engine_set_play(e, 1);
        int n = 0, entrou = 0;
        const int N = std::getenv("PORTAS") ? std::atoi(std::getenv("PORTAS")) : 6;
        for (size_t k = 0; k < portas.size() && n < N; ++k) {
            const eng::CasaPorta& C = portas[k];
            const float cy = std::cos(C.yaw), sy = std::sin(C.yaw);
            auto mundo = [&](float lx, float lz, float ly) { return glm::vec3(C.pos.x + lx * cy + lz * sy, C.pos.y + ly, C.pos.z - lx * sy + lz * cy); };
            auto local = [&](glm::vec3 p) { float dx = p.x - C.pos.x, dz = p.z - C.pos.z; return glm::vec2(dx * cy - dz * sy, dx * sy + dz * cy); };
            auto dirMundo = [&](glm::vec2 d) { return glm::vec2(d.x * cy + d.y * sy, -d.x * sy + d.y * cy); };
            // começa na viela, 1,2 m na frente do lote, em cima do chão
            placeChar(ch, mundo(C.x, C.zLote + 1.2f, 2.f));
            frames(e, 40);
            const glm::vec3 p0 = steer(ch, 1, [&](glm::vec3) { return glm::vec2(0.f); });
            if (std::abs(local(p0).y - (C.zLote + 1.2f)) > 0.6f) continue;  // caiu em outro lugar (lote colado): pula
            ++n;
            const float alvo = C.zw - std::min(1.6f, C.fundo * 0.5f);
            glm::vec3 dentro = steer(ch, 420, [&](glm::vec3 p) -> glm::vec2 {
                glm::vec2 l = local(p);
                if (l.y < alvo) return {0.f, 0.f};
                return dirMundo({(C.x - l.x) * 3.f, -1.f});
            });
            const glm::vec2 ld = local(dentro);
            const bool ok = ld.y < alvo + 0.3f && std::abs(dentro.y - (C.pos.y + C.piso)) < 0.35f;
            std::printf("  porta %d em %.1f %.1f (vão %.2f m): dentro z local %.2f (alvo %.2f), y %.2f (piso %.2f) %s\n", n, C.pos.x, C.pos.z, C.w, ld.y, alvo, dentro.y,
                        C.pos.y + C.piso, ok ? "entrou" : "NÃO ENTROU");
            entrou += ok;
            glm::vec3 fora = steer(ch, 420, [&](glm::vec3 p) -> glm::vec2 {
                glm::vec2 l = local(p);
                if (l.y > C.zLote + 0.8f) return {0.f, 0.f};
                return dirMundo({(C.x - l.x) * 3.f, 1.f});
            });
            if (ok && local(fora).y < C.zLote + 0.5f) { std::printf("  [ERRO] não conseguiu sair pela porta (z local %.2f)\n", local(fora).y); ++g_fail; }
            const glm::vec3 olho = mundo(C.x, C.zLote + 3.f, C.piso + 1.6f);
            engine_set_camera(e, olho.x, olho.y, olho.z, C.yaw, 0.05f, 0.01f);
            frames(e, 2);
            save(out, ("porta_casa_fora_" + std::to_string(n) + ".png").c_str());
            const glm::vec3 sala = mundo(C.x, C.zw - 0.25f, C.piso + 1.6f);  // de dentro, perto da porta, olhando o fundo
            engine_set_camera(e, sala.x, sala.y, sala.z, C.yaw, 0.15f, 0.01f);
            frames(e, 2);
            save(out, ("porta_casa_dentro_" + std::to_string(n) + ".png").c_str());
        }
        if (entrou < n || n < 3) { std::printf("  [ERRO] entrou em %d de %d casas\n", entrou, n); ++g_fail; }
        // tiro de fora numa porta fechada, com o boneco longe
        if (!portas.empty()) {
            const eng::CasaPorta& C = portas[0];
            const float cy = std::cos(C.yaw), sy = std::sin(C.yaw);
            auto mundo = [&](float lx, float lz, float ly) { return glm::vec3(C.pos.x + lx * cy + lz * sy, C.pos.y + ly, C.pos.z - lx * sy + lz * cy); };
            placeChar(ch, mundo(C.x, C.zLote + 30.f, 10.f));
            frames(e, 200);
            const glm::vec3 c = mundo(C.x, C.zw - 0.06f, C.piso + 1.f);
            eng::DoorRT* d = nullptr; float best = 1e9f;
            for (auto& dr : E->doors) {
                eng::GameObject* o = E->scene.get(dr.h);
                if (!o) continue;
                const float dd = glm::length(glm::vec3(o->transform.world() * glm::vec4(0.5f, 0.5f, 0.f, 1.f)) - c);
                if (dd < best) { best = dd; d = &dr; }
            }
            const float a0 = d ? d->angle : 0.f;
            const bool acertou = eng::tiroNasPortas(E, mundo(C.x, C.zLote + 3.f, C.piso + 1.f), mundo(C.x, C.zw - 2.f, C.piso + 1.f));
            frames(e, 60);
            std::printf("  tiro na porta (a %.2f m do centro): acertou=%d, ângulo %.2f -> %.2f\n", best, acertou, a0, d ? d->angle : 0.f);
            if (!d || best > 0.8f || !acertou || std::abs(d->angle) < 0.3f) { std::printf("  [ERRO] tiro não abriu a porta da casa\n"); ++g_fail; }
            const glm::vec3 olho = mundo(C.x + 1.5f, C.zLote + 3.5f, C.piso + 1.6f);
            engine_set_camera(e, olho.x, olho.y, olho.z, C.yaw + 0.3f, 0.05f, 0.01f);
            frames(e, 2);
            save(out, "porta_casa_tiro.png");
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_ESCADA_EXTERNA")) {
        engine_new_scene(e);
        const float W = 4.f, D = 5.f, lane = 0.9f;
        int base = -1;
        for (int f = 0; f < 3; ++f) {
            nlohmann::json m = {{"tipo", "modulo"}, {"largura", W}, {"profundidade", D}, {"altura", 2.7}, {"laje", true},
                                {"paredes", {"porta", "lisa", "lisa", "lisa"}}, {"escada", "externa"}, {"largura_escada", lane},
                                {"corredor_escada", (2 - f) % 2}, {"escada_para_frente", f % 2 == 1}, {"zigue_zague", true}};
            if (base < 0) m["pos"] = {0, 0, 0}; else m["sobre"] = base;
            base = engine_add_spec(e, m.dump().c_str());
            if (base < 0) { std::printf("  [ERRO] andar %d: %s\n", f, engine_last_error(e)); ++g_fail; }
        }
        engine_set_camera(e, -2.f, 3.5f, 0.f, -1.1f, 0.3f, 13.f);
        frames(e, 3);
        save(out, "escada_externa.png");
        int ch = engine_create_random_character(e, 7, 1);
        const float xi = -W / 2 - lane * 0.5f, xo = -W / 2 - lane * 1.5f;
        placeChar(ch, {xi, 0.3f, D / 2 + 0.8f});
        engine_set_play(e, 1);
        frames(e, 20);
        int etapa = 0;
        // lances com patamar no fim: 0 sobe para o fundo no corredor de dentro; no patamar, força para fora pela
        // borda (não pode cair); passa para o corredor de fora; 1 sobe para a frente; no patamar passa para o de
        // dentro; 2 sobe para o fundo; no último patamar força para o lado de fora; vai para a laje (+X)
        int empurra = 0;
        float yPonta0 = 1e9f, yPonta2 = 1e9f;
        glm::vec3 fim = steer(ch, 1100, [&](glm::vec3 p) -> glm::vec2 {
            switch (etapa) {
                case 0: case 5: if (p.z < -D / 2 + 0.45f) { ++etapa; empurra = 0; return {0.f, 0.f}; } return {(xi - p.x) * 3.f, -1.f};
                case 1: yPonta0 = std::min(yPonta0, p.y); if (++empurra > 70) ++etapa; return {0.f, -1.f};
                case 2: if (p.x < xo + 0.08f) { ++etapa; return {0.f, 0.f}; } return {-1.f, 0.f};
                case 3: if (p.z > D / 2 - 0.45f) { ++etapa; return {0.f, 0.f}; } return {(xo - p.x) * 3.f, 1.f};
                case 4: if (p.x > xi - 0.08f) { ++etapa; return {0.f, 0.f}; } return {1.f, 0.f};
                case 6: yPonta2 = std::min(yPonta2, p.y); if (++empurra > 70) ++etapa; return {-1.f, -0.3f};
                default: return p.x > 0.f ? glm::vec2(0.f) : glm::vec2(1.f, 0.f);
            }
        });
        std::printf("  chegou em %.2f %.2f %.2f (etapa %d) · empurrando nas pontas: y mín %.2f e %.2f\n", fim.x, fim.y, fim.z, etapa, yPonta0, yPonta2);
        if (yPonta0 < 2.4f) { std::printf("  [ERRO] caiu pela ponta do primeiro lance\n"); ++g_fail; }
        if (yPonta2 < 8.f) { std::printf("  [ERRO] caiu pelo lado no fim do último lance\n"); ++g_fail; }
        save(out, "escada_externa_play.png");
        if (fim.y < 8.f || fim.x < -W / 2) { std::printf("  [ERRO] não chegou na laje do telhado\n"); ++g_fail; }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Personagem da tela inicial (SO_LOBBY=1): só o personagem, sem arma (parado, braços soltos), em ANGULOS voltas
    // (padrão 24, de 15 em 15 graus: a pessoa gira o personagem arrastando o dedo).
    //   previa_p_<roupa>_<NN>.png     o personagem
    //   lobby_rcom_<roupa>__<arma>_<NN>.png (só com ARMAS_LOBBY="arma:skin,...") cada roupa com a arma: a diferença
    //                                 para previa_p_<roupa> vira a camada a_<arma>_<roupa> (a tela inicial não usa mais)
    // LOBBY_SO=p (só roupas) ou a (só armas). Depois: python3 tools/recortar_lobby.py <saida> app/src/main/assets/lobby
    if (std::getenv("SO_LOBBY")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        const float cam[6] = {0.f, 1.0f, 0.f, std::getenv("CAM_YAW") ? float(std::atof(std::getenv("CAM_YAW"))) : -0.62f, 0.05f,
                              std::getenv("CAM_DIST") ? float(std::atof(std::getenv("CAM_DIST"))) : 2.4f};
        auto camera = [&] { engine_set_camera(e, cam[0], cam[1], cam[2], cam[3], cam[4], cam[5]); };
        // um personagem com a arma na mão; devolve o objeto da arma (ou nulo)
        auto montar = [&](int n, const std::string& arma, const std::string& skin, float giro) -> eng::GameObject* {
            engine_new_scene(e);
            engine_set_time_of_day(e, 13.f);
            engine_set_quality(e, 3);  // (sem sombra no jogo: o recorte pega só o boneco) qualidade máxima, textura avançada
            camera();
            json look = json::parse(jogo_aparencia_roupa(n));
            json spec = {{"tipo", "personagem"}, {"aparencia", look}, {"semente", 7}, {"pos", {0, 0, 0}}, {"rot", {0, giro, 0}}};
            if (!arma.empty()) { spec["arma"] = arma; spec["arma_tamanho"] = eng::gunScale(arma); }  // sem arma: parado, braços soltos
            const int id = engine_add_spec(e, spec.dump().c_str());
            const std::string modelo = arma.empty() ? std::string() : eng::gunModelFile(E, arma, skin);  // skin com modelo próprio: troca a arma
            if (id >= 0 && !arma.empty() && modelo != "kit:armas/" + arma)
                engine_add_spec(e, json{{"tipo", "arma"}, {"arma", arma}, {"arquivo", modelo}, {"portador", id}, {"tamanho", eng::gunScale(arma, skin)}}.dump().c_str());
            if (id < 0) { std::printf("  [ERRO] %s: %s\n", arma.c_str(), engine_last_error(e)); ++g_fail; return nullptr; }
            engine_resize(e, 240, 135);  // a pose assenta em tela pequena (bem mais rápido); a foto sai no tamanho pedido
            frames(e, 40);  // a pose assenta (sempre o mesmo número de quadros: a mesma pose em todas as fotos)
            if (arma.empty() && !E->characters.empty()) {  // parado: o mesmo instante da animação em todas as fotos
                eng::CharacterInfo& c = E->characters.back();  // (o relógio dela não começa do zero a cada cena)
                if (c.anim && c.clipMap[eng::CC_Idle] >= 0) {
                    c.anim->setClip(c.clipMap[eng::CC_Idle]);
                    c.anim->time = 0.f;
                    frames(e, 1, 1e-4f);
                }
            }
            engine_resize(e, W, H);
            for (const eng::CharacterInfo& c : E->characters)
                if (eng::GameObject* w = E->scene.get(c.weapon)) {
                    if (std::getenv("DEPURAR_ARMA")) {
                        eng::AABB b;
                        eng::subtreeBounds(E, *w, b);
                        std::printf("  arma %s: clip %d idle %d supW %.2f altura %.2f tam %.2f caixa (%.2f %.2f %.2f)-(%.2f %.2f %.2f)\n", arma.c_str(),
                                    c.anim ? c.anim->clipIndex : -9, c.clipMap[eng::CC_Rifle + eng::AP_Idle], c.supportW, c.height, c.tamArma,
                                    b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
                        if (c.anim && c.anim->retarget) {
                            const eng::Skeleton& S = *c.anim->skeleton;
                            int lh = c.anim->retarget->targetOf[eng::CJ_LHand];
                            std::printf("  mão esq %d %s; filhos:", lh, lh >= 0 ? S.name[lh] : "-");
                            for (int j = 0; j < S.jointCount; ++j) if (S.parent[j] == lh) std::printf(" %s", S.name[j]);
                            std::printf("\n  ossos: %d\n", S.jointCount);
                        }
                    }
                    if (!skin.empty()) {
                        float metal = -1.f, rough = -1.f;
                        eng::gunSkinFinish(arma, skin, metal, rough);
                        eng::applyKitTexture(E, *w, "armas/skins/" + arma + "_" + skin + ".jpg", metal, rough);
                    }
                    return w;
                }
            return nullptr;
        };
        engine_new_scene(e);
        engine_set_time_of_day(e, 13.f);
        engine_set_quality(e, 3);  // (sem sombra no jogo: o recorte pega só o boneco) qualidade máxima, textura avançada
        camera();
        frames(e, 3);
        save(out, "previa_fundo.png");
        const int angulos = std::max(1, std::getenv("ANGULOS") ? std::atoi(std::getenv("ANGULOS")) : 24);
        const std::string so = std::getenv("LOBBY_SO") ? std::getenv("LOBBY_SO") : "";
        auto sufixo = [&](int i) { char b[8]; std::snprintf(b, sizeof(b), "_%02d", i); return std::string(b); };
        for (int n = 0; n < kNRoupas && so != "a"; ++n)
            for (int i = 0; i < angulos; ++i) {
                montar(n, "", "", 360.f * i / angulos);  // a tela inicial mostra só o personagem, sem arma
                frames(e, 1, 0.f);
                save(out, (std::string("previa_p_") + kRoupas[n] + sufixo(i) + ".png").c_str());
            }
        // armas (e as skins de cada uma): com a arma e sem ela, na mesma pose
        std::string lista = std::getenv("ARMAS_LOBBY") ? std::getenv("ARMAS_LOBBY") : "";  // (a tela inicial não usa mais)
        size_t a = 0;
        while (a < lista.size() && so != "p") {
            size_t b = lista.find(',', a); if (b == std::string::npos) b = lista.size();
            std::string item = lista.substr(a, b - a); a = b + 1;
            size_t c = item.find(':');
            std::string arma = item.substr(0, c), skin = c == std::string::npos ? "" : item.substr(c + 1);
            const std::string nome = arma + (skin.empty() ? "" : "_" + skin);
            // cada roupa segurando a arma (lobby_rcom_<roupa>__<arma>_NN.png): a camada da arma de cada roupa é a
            // diferença para a foto da roupa sem arma (previa_p_<roupa>_NN). Feita com o próprio personagem, o braço e
            // a mão que passam na frente da arma ficam certos (com a arma do BOPE por cima de outra roupa, onde o braço
            // do BOPE tapava a arma ficava um buraco)
            for (int n = 0; n < kNRoupas; ++n)
                for (int i = 0; i < angulos; ++i) {
                    if (!montar(n, arma, skin, 360.f * i / angulos)) break;
                    frames(e, 1, 0.f);
                    save(out, (std::string("lobby_rcom_") + kRoupas[n] + "__" + nome + sufixo(i) + ".png").c_str());
                }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_RETRATOS_BLOCO")) {  // HORA=21: à noite (o que brilha, como os olhos do lobo)
        using nlohmann::json;
        engine_new_scene(e);
        engine_set_time_of_day(e, std::getenv("HORA") ? float(std::atof(std::getenv("HORA"))) : 13.f);
        engine_set_quality(e, 0);  // sem sombra no chão (o recorte pega só o boneco)
        engine_set_camera(e, 0.f, 0.95f, 0.f, 0.35f, 0.08f, 3.2f);
        frames(e, 3);
        save(out, "previa_fundo.png");
        for (int n = 0; n < kNRoupas; ++n) {
                json look = json::parse(jogo_aparencia_roupa(n));
                if (std::getenv("COLETE")) { look["colete"] = true; look["cor_colete"] = "#2A2D33"; }  // colete em todas (conferir)
                int id = engine_add_spec(e, json{{"tipo", "personagem"}, {"aparencia", look}, {"semente", 7}, {"pos", {0, 0, 0}}}.dump().c_str());
                if (id < 0) { std::printf("  [ERRO] roupa %s: %s\n", kRoupas[n], engine_last_error(e)); ++g_fail; continue; }
                engine_set_camera(e, 0.f, 0.95f, 0.f, 0.35f, 0.08f, 3.2f);
                frames(e, 4);
                save(out, (std::string("previa_") + kRoupas[n] + ".png").c_str());
                if (std::getenv("TRONCO")) {  // o tronco de perto (colete), de três quartos e de trás
                    engine_set_camera(e, 0.f, 1.2f, 0.f, 0.55f, 0.15f, 1.5f);
                    frames(e, 2);
                    save(out, (std::string("tronco_") + kRoupas[n] + ".png").c_str());
                    engine_set_camera(e, 0.f, 1.2f, 0.f, 3.6f, 0.2f, 1.5f);
                    frames(e, 2);
                    save(out, (std::string("costas_") + kRoupas[n] + ".png").c_str());
                    engine_set_camera(e, 0.f, 1.2f, 0.f, 1.5708f, 0.1f, 1.3f);
                    frames(e, 2);
                    save(out, (std::string("lado_") + kRoupas[n] + ".png").c_str());
                }
                if (std::getenv("PERTO")) {  // a cabeça de perto (cabelo 3D), de três quartos e de trás
                    engine_set_camera(e, 0.f, 1.62f, 0.f, 0.6f, 0.12f, 0.75f);
                    frames(e, 2);
                    save(out, (std::string("cabeca_") + kRoupas[n] + ".png").c_str());
                    engine_set_camera(e, 0.f, 1.62f, 0.f, 3.5f, 0.25f, 0.75f);
                    frames(e, 2);
                    save(out, (std::string("nuca_") + kRoupas[n] + ".png").c_str());
                }
                engine_remove_object(e, id);
            }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Skin de energia (SO_ENERGIA=arma:skin, ex.: ak47:cosmica): a arma solta na cena, vista de lado como no artefato,
    // fotografada parada em alguns instantes (energia_<t>.png) e num tiro (energia_tiro.png). HORA (padrão 21: noite)
    if (const char* sk = std::getenv("SO_ENERGIA")) {
        using nlohmann::json;
        std::string a = sk, g = a.substr(0, a.find(':')), skin = a.find(':') == std::string::npos ? "" : a.substr(a.find(':') + 1);
        engine_new_scene(e);
        engine_set_time_of_day(e, std::getenv("HORA") ? float(std::atof(std::getenv("HORA"))) : 21.f);
        engine_set_quality(e, std::getenv("NIVEL") ? std::atoi(std::getenv("NIVEL")) : 3);
        const std::string arq = eng::gunModelFile(reinterpret_cast<eng::Engine*>(e), g, skin, std::getenv("ALTA") != nullptr);
        json spec = {{"tipo", "arma"}, {"arma", g}, {"pos", {0, 1.0, 0}}, {"arquivo", arq}};
        if (arq != "kit:armas/" + g) spec["textura"] = "kit:armas/skins/" + arq.substr(10) + ".jpg";
        int id = engine_add_spec(e, spec.dump().c_str());
        if (id < 0) { std::printf("  [ERRO] %s\n", engine_last_error(e)); return 1; }
        engine_set_camera(e, 0.f, 1.02f, 0.f, 1.5708f + 0.18f, 0.12f, std::getenv("DIST") ? float(std::atof(std::getenv("DIST"))) : 1.25f);
        const float fotos[] = {0.3f, 0.7f, 1.0f, 1.3f, 1.7f, 2.4f, 4.0f};
        float t = 0.f;
        for (float alvo : fotos) {
            while (t < alvo) { engine_frame(e, 1.f / 30.f); t += 1.f / 30.f; }
            char nome[64]; std::snprintf(nome, sizeof(nome), "energia_%.1f.png", alvo);
            save(out, nome);
        }
        engine_test_shot(e, id);
        engine_frame(e, 1.f / 30.f); engine_frame(e, 1.f / 30.f);
        save(out, "energia_tiro.png");
        if (std::getenv("RAJADA")) {  // rajada de 10 tiros (calor nas veias) e o impacto da bala
            eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
            for (int k = 0; k < 10; ++k) {
                engine_test_shot(e, id);
                for (int f = 0; f < 3; ++f) engine_frame(e, 1.f / 30.f);
            }
            save(out, "energia_rajada.png");
            for (int f = 0; f < 45; ++f) engine_frame(e, 1.f / 30.f);
            save(out, "energia_esfriando.png");
            if (eng::GameObject* w = eng::objectById(E, id)) {
                const glm::vec3 alvo = glm::vec3(w->transform.world()[3]) + glm::vec3(0.f, 0.f, -0.25f);
                eng::impactFx(E, eng::Scene::handleOf(*w), alvo, glm::vec3(0.f, 0.f, -1.f));
                engine_frame(e, 1.f / 30.f); engine_frame(e, 1.f / 30.f);
                save(out, "energia_impacto.png");
            }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Armas da loja girando 360 graus (SO_GIRO="arma:skin,..."): a arma gira em volta do próprio centro na frente da
    // câmera parada; giro_<nome>_fundo.png (sem a arma) e giro_<nome>_NN.png (ANGULOS, padrão 24). Depois:
    // python3 tools/recortar_giro.py <saida> app/src/main/assets/giro
    if (const char* lista = std::getenv("SO_GIRO")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        const int angulos = std::max(1, std::getenv("ANGULOS") ? std::atoi(std::getenv("ANGULOS")) : 24);
        std::string l = lista;
        size_t a = 0;
        while (a < l.size()) {
            size_t b = l.find(',', a); if (b == std::string::npos) b = l.size();
            std::string item = l.substr(a, b - a); a = b + 1;
            size_t c = item.find(':');
            std::string g = item.substr(0, c), sk = c == std::string::npos ? "" : item.substr(c + 1);
            const std::string nome = g + (sk.empty() ? "" : "_" + sk);
            engine_new_scene(e);
            engine_set_time_of_day(e, 13.f);
            engine_set_quality(e, 0);
            const glm::vec3 p0(0.f, 3.f, 0.f);  // no alto: a luz da skin não acende o chão
            const std::string arq = eng::gunModelFile(E, g, sk);
            json spec = {{"tipo", "arma"}, {"arma", g}, {"pos", {p0.x, p0.y, p0.z}}, {"arquivo", arq}};
            if (arq != "kit:armas/" + g) spec["textura"] = "kit:armas/skins/" + arq.substr(10) + ".jpg";
            else if (!sk.empty()) {
                spec["textura"] = "kit:armas/skins/" + g + "_" + sk + ".jpg";
                float metal = -1.f, rough = -1.f;
                eng::gunSkinFinish(g, sk, metal, rough);
                if (metal >= 0.f) { spec["metal"] = metal; spec["rugosidade"] = rough; }
            }
            const int id = engine_add_spec(e, spec.dump().c_str());
            eng::GameObject* w = eng::objectById(E, id);
            if (id < 0 || !w) { std::printf("  [ERRO] %s: %s\n", item.c_str(), engine_last_error(e)); ++g_fail; continue; }
            E->scene.updateTransforms();
            eng::AABB bb;
            eng::subtreeBounds(E, *w, bb);
            const glm::vec3 centro = (bb.min + bb.max) * 0.5f;
            const float dist = g == "tt33" ? 0.6f : 1.05f;
            engine_set_camera(e, centro.x, centro.y, centro.z, 1.5708f + 0.18f, 0.12f, dist);
            // fundo: a arma escondida
            eng::Scene::forEachInSubtree(*w, [](eng::GameObject& o) { o.active = false; });
            frames(e, 3);
            save(out, ("giro_" + nome + "_fundo.png").c_str());
            eng::Scene::forEachInSubtree(*w, [](eng::GameObject& o) { o.active = true; });
            frames(e, 40);  // efeitos da skin já aparecendo
            for (int i = 0; i < angulos; ++i) {
                const float th = 6.2831853f * float(i) / float(angulos);
                const glm::vec3 rel = p0 - centro;
                const glm::vec3 pr(centro.x + rel.x * std::cos(th) + rel.z * std::sin(th), p0.y, centro.z - rel.x * std::sin(th) + rel.z * std::cos(th));
                float pos[3] = {pr.x, pr.y, pr.z}, rot[3] = {0.f, glm::degrees(th), 0.f}, sc[3] = {1.f, 1.f, 1.f};
                engine_set_transform(e, id, pos, rot, sc);
                frames(e, 3);
                char nn[8]; std::snprintf(nn, sizeof(nn), "_%02d", i);
                save(out, ("giro_" + nome + nn + ".png").c_str());
            }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Deformação dos personagens nas animações (SO_ANIM=1): cada roupa em cada animação, de três quartos e de lado,
    // de perto (ombro, axila, cotovelo, quadril e joelho): anim_<roupa>_<animação>_<vista>.png
    if (std::getenv("SO_ANIM")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        struct C { const char* nome; int clip; } clips[] = {{"parado", eng::CC_Idle}, {"andando", eng::CC_Walk}, {"correndo", eng::CC_Run},
            {"fuzil_mirando", eng::CC_Rifle + eng::AP_Aim}, {"fuzil_correndo", eng::CC_Rifle + eng::AP_Run}, {"agachado", eng::CC_CrouchWalk},
            {"recarregando", eng::CC_Reload}, {"pulando", eng::CC_Jump}, {"morte", eng::CC_Death}, {"acenando", eng::CC_Wave}};
        const char* so = std::getenv("ROUPA");
        for (int n = 0; n < kNRoupas; ++n) {
            json look = json::parse(jogo_aparencia_roupa(n));
            const std::string nomeR = look.value("modelo", std::string("boneco"));
            if (so && nomeR != so) continue;
            for (const C& c : clips) {
                engine_new_scene(e);
                engine_set_time_of_day(e, 13.f);
                engine_set_quality(e, 3);
                json sp = {{"tipo", "personagem"}, {"aparencia", look}, {"semente", 7}, {"pos", {0, 0, 0}}};
                if (c.clip >= eng::CC_Rifle) sp["arma"] = "ak47";
                if (engine_add_spec(e, sp.dump().c_str()) < 0) { std::printf("  [ERRO] %s\n", engine_last_error(e)); ++g_fail; continue; }
                eng::CharacterInfo& ci = E->characters.back();
                ci.anim->setClip(ci.clipMap[c.clip]);
                ci.anim->time = 0.f;
                for (int k = 0; k < 18; ++k) { ci.anim->setClip(ci.clipMap[c.clip]); engine_frame(e, 1.f / 30.f); }
                if (std::getenv("JUNTAS"))  // posição de cada junta: pose de bind -> animada (espaço do esqueleto)
                    for (int j = 0; j < 17 && j < ci.anim->skeleton->jointCount; ++j) {
                        glm::vec3 bp = glm::vec3(glm::inverse(ci.anim->skeleton->inverseBind[j])[3]), ap = glm::vec3(ci.anim->global[j][3]);
                        std::printf("  junta %2d bind (%.3f %.3f %.3f) anim (%.3f %.3f %.3f)\n", j, bp.x, bp.y, bp.z, ap.x, ap.y, ap.z);
                    }
                const float vistas[4] = {0.6f, 1.5708f, 3.1416f, -0.9f};
                const int nVistas = std::getenv("VISTAS") ? std::atoi(std::getenv("VISTAS")) : 2;  // 4 = também de costas e do outro lado
                const float camY = std::getenv("CAM_Y") ? float(std::atof(std::getenv("CAM_Y"))) : 1.05f;
                const float camD = std::getenv("CAM_DIST") ? float(std::atof(std::getenv("CAM_DIST"))) : 2.3f;
                const char* soClip = std::getenv("CLIP");
                if (soClip && std::string(c.nome) != soClip) continue;
                if (const char* rc = std::getenv("RECARGA")) ci.reloadTimer = float(std::atof(rc));  // recarregando (s que faltam)
                for (int v = 0; v < nVistas && v < 4; ++v) {
                    engine_set_camera(e, 0.f, camY, 0.f, vistas[v], 0.1f, camD);
                    ci.anim->setClip(ci.clipMap[c.clip]);
                    engine_frame(e, 1e-4f);
                    save(out, ("anim_" + nomeR + "_" + c.nome + (v == 0 ? "_frente" : v == 1 ? "_lado" : v == 2 ? "_costas" : "_outro") + ".png").c_str());
                }
            }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Revisão dos personagens (SO_PERSONAGENS=1): cada roupa, na malha de cada gráfico (NIVEIS="0123": a mesma
    // escolha do jogo, Partida.cpp spawnFighterBody), com cada arma (ARMAS="ak47,smg,doze", no tamanho do jogo) em cada
    // animação, de 4 lados: pers_<roupa>_n<nível>_<arma>_<animação>_<vista>.png (tools/folha_personagens.py junta)
    if (std::getenv("SO_PERSONAGENS")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        struct C { const char* nome; int clip; bool mira; } clips[] = {
            {"parado", eng::CC_Rifle + eng::AP_Idle, false}, {"andando", eng::CC_Rifle + eng::AP_Walk, false},
            {"correndo", eng::CC_Rifle + eng::AP_Run, false}, {"mirando", eng::CC_Rifle + eng::AP_Aim, true},
            {"mira_andando", eng::CC_Rifle + eng::AP_AimWalk, true}, {"atirando", eng::CC_RifleFire, true},
            {"lado", eng::CC_RifleLeft, false}, {"costas", eng::CC_RifleBack, false}, {"agachado", eng::CC_CrouchWalk, false},
            {"pulando", eng::CC_Jump, false}, {"recarregando", eng::CC_Reload, false}, {"morte", eng::CC_Death, false}};
        const std::string niveis = std::getenv("NIVEIS") ? std::getenv("NIVEIS") : "3";
        std::vector<std::string> armas;
        {
            std::string l = std::getenv("ARMAS") ? std::getenv("ARMAS") : "ak47";
            for (size_t a = 0; a < l.size();) { size_t b = l.find(',', a); if (b == std::string::npos) b = l.size(); armas.push_back(l.substr(a, b - a)); a = b + 1; }
        }
        const char* so = std::getenv("ROUPA");
        const char* soClip = std::getenv("CLIP");
        const float vistas[5] = {0.f, 0.8f, 1.5708f, 3.1416f, -1.5708f};
        const char* nomesV[5] = {"frente", "diag", "esq", "costas", "dir"};
        // PERTO=1: de perto, na altura dos ombros (mãos, pulsos e cotovelos na arma)
        const bool perto = std::getenv("PERTO") != nullptr;
        for (int n = 0; n < kNRoupas; ++n) {
                json look = json::parse(jogo_aparencia_roupa(n));
                const std::string base = look.value("modelo", std::string("boneco"));
                if (so && base != so) continue;
                for (char nc : niveis) {
                    const int nivel = std::clamp(nc - '0', 0, 3);
                    static const char* kSufixo[4] = {"_minimo", "_leve", "_medio", ""};
                    std::string modelo = base;
                    for (int n = nivel; n < 3; ++n) {
                        const std::string nome = base + kSufixo[n];
                        if (FILE* t = std::fopen(("shaders/kit/personagens/meshy/" + nome + ".bin").c_str(), "rb")) { std::fclose(t); modelo = nome; break; }
                    }
                    for (const std::string& arma : armas)
                        for (const C& c : clips) {
                            if (soClip && std::string(c.nome) != soClip) continue;
                            engine_new_scene(e);
                            engine_set_time_of_day(e, 13.f);
                            engine_set_quality(e, nivel);
                            json lk = look;
                            lk["modelo"] = modelo;
                            json sp = {{"tipo", "personagem"}, {"aparencia", lk}, {"semente", 7}, {"pos", {0, 0, 0}}, {"arma", arma},
                                       {"arma_tamanho", arma == "smg" ? 0.66 : 1.0}};
                            if (engine_add_spec(e, sp.dump().c_str()) < 0) { std::printf("  [ERRO] %s: %s\n", modelo.c_str(), engine_last_error(e)); ++g_fail; continue; }
                            eng::CharacterInfo& ci = E->characters.back();
                            if (ci.clipMap[c.clip] < 0) { std::printf("  [ERRO] %s sem a animação %s\n", modelo.c_str(), c.nome); ++g_fail; continue; }
                            // LONGE=1: a foto mostra a versão de longe do corpo (a que aparece a partir de ~6 a 19 m)
                            if (std::getenv("LONGE"))
                                if (eng::GameObject* rg = E->scene.get(ci.root)) eng::Scene::forEachInSubtree(*rg, [&](eng::GameObject& g) {
                                    if (g.meshRenderer && g.meshRenderer->distLonge > 0.f) g.meshRenderer->distLonge = 1e-3f;
                                });
                            if (&c == &clips[0])  // triângulos do corpo de perto e da versão de longe
                                if (eng::GameObject* rg = E->scene.get(ci.root)) eng::Scene::forEachInSubtree(*rg, [&](eng::GameObject& g) {
                                    if (!g.meshRenderer || g.meshRenderer->distLonge <= 0.f) return;
                                    const eng::Mesh* m0 = E->renderer.mesh(g.meshRenderer->mesh);
                                    const eng::Mesh* m1 = E->renderer.mesh(g.meshRenderer->meshLonge);
                                    std::printf("  %s: perto %u tri / %u vért · longe %u tri / %u vért\n", modelo.c_str(), m0 ? m0->indexCount / 3 : 0,
                                                m0 ? m0->vertexCount : 0, m1 ? m1->indexCount / 3 : 0, m1 ? m1->vertexCount : 0);
                                });
                            ci.aimHold = c.mira;
                            if (std::string(c.nome) == "recarregando") ci.reloadTimer = 1.2f;
                            ci.anim->setClip(ci.clipMap[c.clip]);
                            ci.anim->time = 0.f;
                            // morte: como no jogo (playDeath: a animação não volta para a de parado no quadro seguinte)
                            const bool morte = std::string(c.nome) == "morte";
                            if (morte) eng::playDeath(ci);
                            const int quadros = morte ? 75 : 14;  // morte: 2,5 s (já no chão)
                            for (int k = 0; k < quadros; ++k) { if (!morte) ci.anim->setClip(ci.clipMap[c.clip]); engine_frame(e, 1.f / 30.f); }
                            if (const char* dir = std::getenv("PALETA")) {  // paleta dos ossos (tools: esticamento de cada triângulo)
                                if (!morte) ci.anim->setClip(ci.clipMap[c.clip]);
                                engine_frame(e, 1e-4f);
                                const std::string arq = std::string(dir) + "/pal_" + modelo + "_" + arma + "_" + c.nome + ".bin";
                                if (FILE* f = std::fopen(arq.c_str(), "wb")) {
                                    const int nj = ci.anim->skeleton->jointCount;
                                    std::fwrite(&nj, 4, 1, f);
                                    std::fwrite(ci.anim->palette, sizeof(glm::mat4), size_t(nj), f);
                                    std::fclose(f);
                                }
                                if (std::getenv("SO_PALETA")) continue;  // sem fotos
                            }
                            for (int v = 0; v < 5; ++v) {
                                float cy = perto ? 1.25f : 1.f, cp = perto ? 0.12f : 0.08f, cd = perto ? 1.35f : 2.6f;
                                if (const char* x = std::getenv("CAM_Y")) cy = float(std::atof(x));  // câmera livre (conferir um detalhe)
                                if (const char* x = std::getenv("CAM_P")) cp = float(std::atof(x));
                                if (const char* x = std::getenv("CAM_D")) cd = float(std::atof(x));
                                engine_set_camera(e, 0.f, cy, 0.f, vistas[v], cp, cd);
                                if (!morte) ci.anim->setClip(ci.clipMap[c.clip]);  // (setClip volta o tempo a 0; a morte fica no fim da queda)
                                engine_frame(e, 1e-4f);
                                save(out, ("pers_" + base + "_n" + std::to_string(nivel) + "_" + arma + "_" + c.nome + "_" + nomesV[v] + (perto ? "_perto" : "") + ".png").c_str());
                            }
                        }
                }
            }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Prévias das armas com as skins do mercado (fundo puro: o recorte é feito depois por tools/recortar_previas.py)
    // SO_PREVIAS = "arma:skin,arma:skin,..." (skin vazia = padrão)
    if (const char* lista = std::getenv("SO_PREVIAS")) {
        using nlohmann::json;
        engine_new_scene(e);
        engine_set_time_of_day(e, 13.f);
        engine_set_camera(e, 0.f, 1.02f, 0.f, 1.5708f + 0.18f, 0.12f, 1.05f);
        engine_set_quality(e, 0);
        frames(e, 3);
        save(out, "previa_fundo.png");
        engine_set_quality(e, 3);
        if (std::getenv("HORA")) engine_set_time_of_day(e, std::atof(std::getenv("HORA")));  // ex.: HORA=22 (efeito à noite)
        std::string l = lista;
        size_t a = 0;
        while (a < l.size()) {
            size_t b = l.find(',', a); if (b == std::string::npos) b = l.size();
            std::string item = l.substr(a, b - a); a = b + 1;
            size_t c = item.find(':');
            std::string g = item.substr(0, c), sk = c == std::string::npos ? "" : item.substr(c + 1);
            json spec = {{"tipo", "arma"}, {"arma", g}, {"pos", {0, 1.0, 0}}, {"arquivo", eng::gunModelFile(reinterpret_cast<eng::Engine*>(e), g, sk, std::getenv("ALTA") != nullptr)}};
            if (const char* arq = std::getenv("ARQUIVO")) spec["arquivo"] = arq;  // outro modelo (ex.: o FBX original, para comparar)
            {
                const std::string arq = spec["arquivo"].get<std::string>();  // skin de modelo próprio: a pintura do modelo
                if (std::getenv("ARQUIVO")) {}
                else if (arq != "kit:armas/" + g) spec["textura"] = "kit:armas/skins/" + arq.substr(10) + ".jpg";
                else if (!sk.empty()) spec["textura"] = "kit:armas/skins/" + g + "_" + sk + ".jpg";
            }
            float metal = -1.f, rough = -1.f;
            eng::gunSkinFinish(g, sk, metal, rough);
            if (!sk.empty() && metal >= 0.f) { spec["metal"] = metal; spec["rugosidade"] = rough; }
            int id = engine_add_spec(e, spec.dump().c_str());
            if (id < 0) { std::printf("  [ERRO] %s: %s\n", item.c_str(), engine_last_error(e)); ++g_fail; continue; }
            engine_set_camera(e, 0.f, 1.02f, 0.f, 1.5708f + 0.18f, 0.12f, g == "tt33" ? 0.6f : 1.05f);
            engine_set_quality(e, 0);  // sem sombra na foto (a arma já foi carregada no nível do arquivo)
            frames(e, 3);
            save(out, ("previa_" + g + (sk.empty() ? "" : "_" + sk) + ".png").c_str());
            if (std::getenv("ANGULOS")) {  // mais fotos: o outro lado, de cima na diagonal e de perto (conferir a skin)
                const float d = g == "tt33" ? 0.6f : 1.05f;
                const float cams[4][3] = {{-1.5708f - 0.18f, 0.12f, d}, {0.7f, 0.55f, d * 0.95f}, {2.4f, 0.35f, d * 0.95f}, {1.5708f + 0.4f, 0.2f, d * 0.55f}};
                for (int k = 0; k < 4; ++k) {
                    engine_set_camera(e, k == 3 ? -0.15f : 0.f, 1.02f, 0.f, cams[k][0], cams[k][1], cams[k][2]);
                    frames(e, 20);  // (efeitos de partícula da skin, como os raios, já aparecem)
                    if (std::getenv("TIRO")) { engine_test_shot(e, id); frames(e, std::atoi(std::getenv("TIRO"))); }  // TIRO=quadros depois do tiro
                    save(out, ("angulo" + std::to_string(k) + "_" + g + (sk.empty() ? "" : "_" + sk) + ".png").c_str());
                }
            }
            engine_set_quality(e, 3);
            engine_remove_object(e, id);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Pular janela e câmera colada na parede (SO_JANELA=1): casa com janela na frente; o boneco corre, pula e tem que
    // cair dentro; depois anda contra a parede do fundo e o olho não pode entrar nela (fotos janela_*.png)
    if (std::getenv("SO_JANELA")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        for (int fp = 1; fp >= 0; --fp) {
            engine_new_scene(e);
            engine_add_spec(e, json{{"tipo", "modulo"}, {"pos", {0, 0, -3.3}}, {"paredes", {"janela", "lisa", "lisa", "lisa"}}, {"escada", "nenhuma"}}.dump().c_str());
            const int ch = engine_create_random_character(e, 7, 1);
            engine_set_first_person(e, fp);
            engine_set_play(e, 1);
            engine_set_camera(e, 0.f, 1.f, 0.f, 0.f, fp ? 0.f : 0.25f, 4.f);
            frames(e, 30);
            float p[3], r[3], sc[3];
            engine_player_input(e, 0.f, 1.f, 0);
            for (int k = 0; k < 120; ++k) {
                frames(e, 1);
                engine_get_transform(e, ch, p, r, sc);
                if (p[2] < -0.55f) break;
            }
            engine_player_jump(e);
            for (int k = 0; k < 50; ++k) {
                frames(e, 1);
                if (k % 6 == 0) save(out, ("janela_" + std::string(fp ? "fp_" : "tp_") + std::to_string(k) + ".png").c_str());
            }
            engine_player_input(e, 0.f, 0.f, 0);
            frames(e, 20);
            engine_get_transform(e, ch, p, r, sc);
            std::printf("  janela (%s): depois do pulo z=%.2f y=%.2f\n", fp ? "1ª pessoa" : "3ª pessoa", p[2], p[1]);
            if (p[2] > -1.75f || p[1] < 0.05f || p[1] > 0.5f) { std::printf("  [ERRO] não entrou pela janela\n"); ++g_fail; }
            if (fp) {  // contra a parede do fundo (face de dentro em z = -5,15): o olho fica do lado de cá
                engine_player_input(e, 0.f, 1.f, 1);
                frames(e, 90);
                save(out, "janela_parede.png");
                std::printf("  olho colado na parede: z=%.3f (parede em -5,15)\n", E->fpEye.z);
                if (E->fpEye.z < -5.15f + 0.09f) { std::printf("  [ERRO] o olho entrou na parede\n"); ++g_fail; }
                engine_player_input(e, 0.f, 0.f, 0);
            }
            engine_set_play(e, 0);
        }
        // parado perto da janela, de frente (1) ou de lado (2): só o botão de pular, sem andar
        for (int modo = 1; modo <= 2; ++modo) {
            engine_new_scene(e);
            engine_add_spec(e, json{{"tipo", "modulo"}, {"pos", {0, 0, -3.3}}, {"paredes", {"janela", "lisa", "lisa", "lisa"}}, {"escada", "nenhuma"}}.dump().c_str());
            const int ch = engine_create_random_character(e, 7, 1);
            engine_set_first_person(e, 1);
            engine_set_play(e, 1);
            engine_set_camera(e, 0.f, 1.f, 0.f, 0.f, 0.f, 4.f);
            frames(e, 30);
            float p[3], r[3], sc[3];
            engine_player_input(e, 0.f, 1.f, 0);
            for (int k = 0; k < 120; ++k) {
                frames(e, 1);
                engine_get_transform(e, ch, p, r, sc);
                if (p[2] < -0.3f) break;
            }
            engine_player_input(e, 0.f, 0.f, 0);
            if (modo == 2) engine_set_camera(e, p[0], 1.f, p[2], 1.5708f, 0.f, 4.f);  // vira de lado para a janela
            frames(e, 10);
            engine_player_jump(e);
            for (int k = 0; k < 50; ++k) {
                frames(e, 1);
                if (k % 10 == 0) save(out, ("janela_" + std::string(modo == 1 ? "parado_" : "lado_") + std::to_string(k) + ".png").c_str());
            }
            frames(e, 20);
            engine_get_transform(e, ch, p, r, sc);
            std::printf("  janela (%s, só pular): depois do pulo z=%.2f y=%.2f\n", modo == 1 ? "parado de frente" : "de lado", p[2], p[1]);
            if (p[2] > -1.75f || p[1] < 0.05f || p[1] > 0.5f) { std::printf("  [ERRO] não entrou pela janela\n"); ++g_fail; }
            engine_set_play(e, 0);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Porta levando tiro (SO_PORTA=1): de um lado abre para o outro (o lado para onde a bala ia), e ao contrário
    if (std::getenv("SO_PORTA")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        engine_new_scene(e);
        engine_add_spec(e, json{{"tipo", "modulo"}, {"pos", {0, 0, -3.3}}, {"paredes", {"porta", "lisa", "lisa", "lisa"}}, {"escada", "nenhuma"}}.dump().c_str());
        engine_create_random_character(e, 7, 1);
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        engine_set_camera(e, 6.f, 1.f, 6.f, 0.f, 0.f, 4.f);
        frames(e, 30);
        if (E->doors.empty()) { std::printf("  [ERRO] módulo sem porta\n"); ++g_fail; }
        else {
            eng::DoorRT& d = E->doors[0];
            eng::GameObject* o = E->scene.get(d.h);
            const glm::vec3 n = d.base * glm::vec3(0, 0, 1);
            const glm::vec3 c = glm::vec3(o->transform.world() * glm::vec4(0.5f, 0.5f, 0.f, 1.f));
            for (float lado : {1.f, -1.f}) {  // atira de +n para -n e depois de -n para +n
                const glm::vec3 de = c + n * (3.f * lado), ate = c - n * (3.f * lado);
                const bool acertou = eng::tiroNasPortas(E, de, ate);
                frames(e, 90);
                const glm::vec3 dob = glm::vec3(o->transform.world() * glm::vec4(0.f, 0.5f, 0.f, 1.f));
                const glm::vec3 meio = glm::vec3(o->transform.world() * glm::vec4(0.5f, 0.5f, 0.f, 1.f));
                const float para = glm::dot(meio - dob, -n * lado);  // > 0: a folha foi para o lado da bala
                std::printf("  porta: tiro %s, acertou=%d, ângulo %.2f, folha para o lado da bala %.2f m\n",
                            lado > 0 ? "de fora (+n)" : "de dentro (-n)", acertou, d.angle, para);
                if (!acertou || para < 0.3f) { std::printf("  [ERRO] a porta não abriu para o lado do tiro\n"); ++g_fail; }
                save(out, lado > 0 ? "porta_tiro_1.png" : "porta_tiro_2.png");
            }
            // tiro que passa longe da porta: não mexe
            const float antes = d.tiroTempo;
            if (eng::tiroNasPortas(E, c + glm::vec3(10, 0, 10), c + glm::vec3(10, 0, -10)) || d.tiroTempo > antes) {
                std::printf("  [ERRO] tiro longe abriu a porta\n"); ++g_fail;
            }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Mirando com cada arma (SO_MIRA=1): foto da primeira pessoa mirando (mira_<arma>.png); o centro da tela é
    // onde a bala vai e onde fica o ponto vermelho do HUD
    if (std::getenv("SO_MIRA")) {
        const char* armas[] = {"m4a1", "ak47", "smg", "doze"};
        for (const char* a : armas) {
            if (const char* so = std::getenv("ARMA"); so && std::string(so) != a) continue;
            abrirPartida();
            if (const char* sa = std::getenv("SKIN_ARMA")) jogo_skin_arma(e, a, sa);  // skin da arma (ex.: mecha_zero)
            const int time = a[0] == 'a' ? 1 : 0;
            const int skin = std::getenv("SKIN") ? std::atoi(std::getenv("SKIN")) : 0;
            jogo_rede_sala(e, 1, "eu", (std::string(R"([{"id":"eu","nome":"Eu","time":)") + std::to_string(time) + R"(,"skin":)" + std::to_string(skin) + R"(,"arma":")" + a + R"("}])").c_str());
            jogo_escolhas(e, time, skin, a, "");
            engine_set_first_person(e, 1);
            engine_set_play(e, 1);
            engine_set_camera(e, 0.f, 0.f, 0.f, 0.f, 0.05f, 3.f);
            frames(e, 60);
            save(out, (std::string("parado_") + a + ".png").c_str());
            engine_player_aim(e, 1);
            frames(e, 40);
            save(out, (std::string("mira_") + a + ".png").c_str());
            {   // onde a alça de mira está em relação ao olho (deve ficar na linha do olhar)
                eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
                auto& c = E->characters[E->player];
                if (auto* w = E->scene.get(c.weapon)) {
                    glm::vec3 sw = glm::vec3(w->transform.world() * glm::vec4(c.sight, 1.f));
                    glm::vec3 v = glm::normalize(E->camera.rotation * glm::vec3(0, 0, -1)), d = sw - E->fpEye;
                    glm::vec3 up = glm::normalize(E->camera.rotation * glm::vec3(0, 1, 0));
                    glm::vec3 rt = glm::normalize(glm::cross(v, up));
                    std::printf("  %s: adsW %.2f supportW %.2f · alça %.3f m à frente, %.3f m acima, %.3f m à direita da linha do olhar\n", a, c.adsW, c.supportW,
                                glm::dot(d, v), glm::dot(d, up), glm::dot(d, rt));
                }
            }
            if (const char* z = std::getenv("ZOOM")) { engine_scope_zoom(e, std::atoi(z)); frames(e, 30); save(out, (std::string("mira_") + a + "_zoom.png").c_str()); }
            engine_player_aim(e, 0);
            engine_set_play(e, 0);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Offline: inimigo abatido derruba munição; a vida volta fora do combate (SO_DROP=1)
    // Armas novas na mão (SO_ARMAS_NOVAS="doze,smg"): primeira pessoa e de fora, parado e atirando
    if (const char* lista = std::getenv("SO_ARMAS_NOVAS")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        std::string l = lista;
        for (size_t a = 0; a < l.size();) {
            size_t b = l.find(',', a); if (b == std::string::npos) b = l.size();
            std::string arma = l.substr(a, b - a); a = b + 1;
            std::string skin;  // "arma:skin" (ex.: ak47:cosmica) testa a arma com a skin
            if (const size_t dp = arma.find(':'); dp != std::string::npos) { skin = arma.substr(dp + 1); arma = arma.substr(0, dp); }
            jogo_skin_arma(e, arma.c_str(), skin.c_str());
            jogo_escolhas(e, 1, 0, arma.c_str(), "");
            engine_set_first_person(e, 1);
            engine_set_play(e, 1);
            frames(e, 40);
            save(out, ("fp_" + arma + ".png").c_str());
            // o clarão do tiro tem que aparecer também num celular lento (20 quadros por segundo: cada quadro vale
            // 0,05 s, o tempo todo de vida do clarão antigo): conta os pixels muito claros antes e no quadro do tiro
            auto claros = [&]() {
                std::vector<unsigned char> px(size_t(W) * H * 4);
                glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
                glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                int n = 0;
                for (size_t k = 0; k < px.size(); k += 4) n += px[k] > 235 && px[k + 1] > 170;  // (amarelo a branco quente)
                return n;
            };
            for (const int qps : {20, 5}) {
                frames(e, 70);  // (o tiro anterior acabou e a arma pode atirar de novo: a Doze espera 0,85 s)
                engine_frame(e, 1.f / qps);
                glFinish();
                const int antesTiro = claros();
                engine_player_fire(e);
                engine_frame(e, 1.f / qps);
                glFinish();
                const int noTiro = claros();
                save(out, ("fp_tiro" + std::to_string(qps) + "_" + arma + (skin.empty() ? "" : "_" + skin) + ".png").c_str());
                std::printf("  %s: clarão a %d quadros/s: %d pixels claros (antes %d)\n", arma.c_str(), qps, noTiro, antesTiro);
                if (noTiro - antesTiro < 150) { std::printf("  [ERRO] %s: o clarão do tiro quase não apareceu a %d quadros por segundo\n", arma.c_str(), qps); ++g_fail; }
            }
            frames(e, 70);
            engine_player_fire(e);
            frames(e, 2);
            save(out, ("fp_tiro_" + arma + (skin.empty() ? "" : "_" + skin) + ".png").c_str());
            frames(e, 6);  // a cápsula voando para a direita (Doze: ainda não bombeou)
            save(out, ("fp_capsula_" + arma + (skin.empty() ? "" : "_" + skin) + ".png").c_str());
            frames(e, 14);  // (Doze: a bomba para trás, ~0,33 s depois do tiro)
            save(out, ("fp_bomba_" + arma + ".png").c_str());
            {
                int voando = 0;
                for (const auto& k : E->capsulas) voando += k.vida > 0.f;
                std::printf("  %s: cápsulas no ar ou no chão %d\n", arma.c_str(), voando);
                if (voando == 0) { std::printf("  [ERRO] %s: a arma não soltou cápsula\n", arma.c_str()); ++g_fail; }
            }
            {
                eng::CharacterInfo& cc = E->characters[E->player];
                std::printf("  %s: peças da bomba %zu · bomba para trás %.3f m\n", arma.c_str(), cc.bombaObjs.size(), cc.bombaOff);
                if (arma == "doze" && (cc.bombaObjs.empty() || cc.bombaOff < 0.03f)) { std::printf("  [ERRO] a bomba não deslizou\n"); ++g_fail; }
                if (arma == "doze") {  // recarga cartucho por cartucho
                    const int antes = cc.ammo;
                    cc.ammo = 2;
                    engine_player_reload(e);
                    frames(e, 3);
                    const int um = cc.ammo;
                    frames(e, 33);
                    std::printf("  recarga: %d -> %d (1 cartucho) -> %d (0,55 s depois) · cartucho a cartucho %s\n", 2, um, cc.ammo, cc.cartucho ? "sim" : "não");
                    if (um != 3 || cc.ammo != 4) { std::printf("  [ERRO] a recarga não foi cartucho por cartucho\n"); ++g_fail; }
                    save(out, "fp_cartucho_doze.png");
                    frames(e, 200);
                    (void)antes;
                }
            }
            frames(e, 30);
            engine_set_first_person(e, 0);
            float p[3], r[3], sc[3];
            engine_get_transform(e, engine_player_id(e), p, r, sc);
            const float yawJog = E->editorCam.yaw;  // (cada engine_set_camera muda o editorCam)
            engine_set_camera(e, p[0], p[1] + 1.2f, p[2], yawJog + 2.4f, 0.12f, 2.2f);
            frames(e, 4);
            save(out, ("tp_" + arma + ".png").c_str());
            // de perto (pose de segurar a arma): de frente-lado e de lado, na altura do peito; primeiro com a arma
            // baixa (o tiro deixa 1,5 s mirando), depois mirando
            frames(e, 120);
            for (const auto& [nome, giro] : {std::pair<const char*, float>{"frente", 3.14159f - 0.4f}, {"lado", 3.14159f + 1.35f}}) {
                engine_set_camera(e, p[0], p[1] + 1.3f, p[2], yawJog + giro, 0.05f, 1.25f);
                frames(e, 3);
                save(out, ("pose_" + std::string(nome) + "_" + arma + ".png").c_str());
            }
            engine_set_camera(e, p[0], p[1] + 1.2f, p[2], yawJog + 2.4f, 0.12f, 2.2f);
            frames(e, 3);
            engine_player_fire(e);  // de fora, no tiro: o fogo na boca do cano e a bala saindo
            frames(e, 2);
            save(out, ("tp_tiro_" + arma + ".png").c_str());
            const int pf = eng::playerFighter(E);
            std::printf("  %s: na mão %s · tipo %d\n", arma.c_str(), pf >= 0 ? eng::matchOf(E).f[pf].weapon.c_str() : "?", E->player >= 0 ? E->characters[E->player].weaponKind : -1);
            if (pf < 0 || eng::matchOf(E).f[pf].weapon != arma) { std::printf("  [ERRO] a arma não entrou na mão\n"); ++g_fail; }
            engine_set_play(e, 0);
            frames(e, 2);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Partidas em sequência no mesmo mapa (como no app): Ressurgência contra robôs, depois Polícia x Bandidos
    // (SO_SEQUENCIA=1): o jogador tem que existir, andar e atirar em todas; mede o tempo do quadro
    // (SO_PICOS=1): Ressurgência longa no gráfico Leve; mede os quadros mais lentos da parte do jogo (CPU), onde
    // nascem os engasgos: robôs, física, animação, renascer
    if (std::getenv("SO_PICOS")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        engine_set_quality(e, 0);
        jogo_modo(e, 1);
        jogo_escolhas(e, 0, 0, "ak47", "");
        jogo_aquecimento(e, 3.f);
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        frames(e, 10);
        std::vector<float> t;
        for (int q = 0; q < 3600; ++q) { engine_frame(e, 1.f / 60.f); t.push_back(E->profGame + E->profSubmit); }
        std::vector<float> o = t;
        std::sort(o.begin(), o.end());
        double soma = 0; for (float x : t) soma += x;
        int acima = 0; for (float x : t) acima += x > 8.f;
        std::printf("  CPU por quadro (60 s): média %.2f ms · p99 %.2f · máx %.2f · acima de 8 ms: %d quadros\n", soma / t.size(), o[o.size() * 99 / 100], o.back(), acima);
        for (size_t q = 0; q < t.size(); ++q) if (t[q] > 8.f) std::printf("    quadro %zu: %.1f ms\n", q, t[q]);
        return g_fail ? 1 : 0;
    }
    // (SO_RESOLUCAO=1): resolução dinâmica. Quadros lentos (20 por segundo com alvo 45): a resolução baixa até o
    // mínimo; depois, com os quadros no alvo, volta para a tela inteira; a imagem menor ocupa a tela toda (esticada)
    if (std::getenv("SO_RESOLUCAO")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        engine_set_quality(e, 1);
        jogo_modo(e, 0);
        jogo_escolhas(e, 0, 0, "ak47", "");
        jogo_aquecimento(e, 1.f);
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        engine_set_fps_alvo(e, 45);
        frames(e, 30);
        save(out, "resolucao_inteira.png");
        float menor = 1.f;
        for (int q = 0; q < 20 * 12; ++q) { engine_frame(e, 1.f / 20.f); menor = std::min(menor, engine_escala_resolucao(e)); }
        glFinish();
        const float baixou = engine_escala_resolucao(e);
        save(out, "resolucao_menor.png");
        // a imagem menor tem que cobrir a tela toda: confere que o canto de cima à direita não ficou vazio (preto)
        std::vector<unsigned char> px(4 * 4 * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
        glReadPixels(W - 6, H - 6, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        int soma = 0; for (size_t k = 0; k < px.size(); k += 4) soma += px[k] + px[k + 1] + px[k + 2];
        for (int q = 0; q < 60 * 50; ++q) engine_frame(e, 1.f / 45.f);
        const float voltou = engine_escala_resolucao(e);
        std::printf("  resolução: lenta %.2f (mínimo %.2f) · canto da tela %d · no alvo de novo %.2f\n", baixou, menor, soma, voltou);
        if (baixou > 0.7f) { std::printf("  [ERRO] com os quadros lentos a resolução não baixou\n"); ++g_fail; }
        if (soma < 30) { std::printf("  [ERRO] a imagem menor não ocupou a tela toda\n"); ++g_fail; }
        if (voltou < 0.99f) { std::printf("  [ERRO] com folga a resolução não voltou para a tela inteira\n"); ++g_fail; }
        engine_set_fps_alvo(e, 0);
        if (engine_escala_resolucao(e) != 1.f) { std::printf("  [ERRO] desligar não voltou para a tela inteira\n"); ++g_fail; }
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // (SO_ZONA=1): custo da parede da zona (fumaça) no gráfico Leve: perto da borda olhando para ela x longe dela
    if (std::getenv("SO_ZONA")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        engine_set_quality(e, std::getenv("NIVEL") ? std::atoi(std::getenv("NIVEL")) : 0);
        jogo_modo(e, 1);
        jogo_escolhas(e, 0, 0, "ak47", "");
        jogo_aquecimento(e, 1.f);
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        frames(e, 120);
        eng::TeamMatch& M = eng::matchOf(E);
        const int pj = eng::playerFighter(E);
        eng::GameObject* g = pj >= 0 ? E->scene.get(M.f[pj].root) : nullptr;
        if (!g) { std::printf("  [ERRO] sem jogador\n"); return 1; }
        const glm::vec2 dir = glm::normalize(glm::vec2(1.f, 0.4f));
        auto medir = [&](float daBorda, const char* nome, const char* foto) {
            const glm::vec2 q = M.zona.c + dir * (M.zona.r - daBorda);
            double d = 0;
            for (int k = 0; k < 150; ++k) {
                g->transform.setPosition(glm::vec3(q.x, eng::mapHeight(E, q.x, q.y) + 12.f, q.y));
                if (g->rigidBody) { E->physics.syncFromTransform(*g->rigidBody); g->rigidBody->setVelocity(glm::vec3(0.f)); }
                E->editorCam.yaw = std::atan2(-dir.x, -dir.y);
                E->editorCam.pitch = 0.05f;
                E->game.playerHp = E->game.playerMax;
                engine_frame(e, 1.f / 60.f);
                glFinish();
                if (k >= 120) d += E->profRender;
            }
            const auto& st = E->renderer.stats();
            std::printf("  %s: desenho %.1f ms · partículas %d · triângulos %u · chamadas %u\n", nome, d / 30, E->particles.count(), st.triangles, st.drawCalls);
            if (std::getenv("TRIS")) {
                std::map<std::string, long> por;
                E->renderer.trisPorNome = &por;
                frames(e, 1);
                E->renderer.trisPorNome = nullptr;
                std::vector<std::pair<long, std::string>> v;
                for (auto& [n, q] : por) v.push_back({q, n});
                std::sort(v.rbegin(), v.rend());
                for (size_t i = 0; i < v.size() && i < 8; ++i) std::printf("      %7ld  %s\n", v[i].first, v[i].second.c_str());
            }
            if (std::getenv("FOTOS_ZONA")) save(out, foto);
            return d / 30;
        };
        const double longe = medir(M.zona.r * 0.5f, "longe da borda", "zona_longe.png");
        const double perto = medir(10.f, "a 10 m da borda", "zona_perto.png");
        std::printf("  a parede custa %.1f ms a mais\n", perto - longe);
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_SEQUENCIA")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        // a chuva saiu do jogo: o mapa da partida abre com ela desligada
        std::printf("  chuva: modo %d, agora %.2f\n", E->rainMode, E->rain);
        if (E->rainMode != 0 || E->rain > 0.f) { std::printf("  [ERRO] o mapa da partida ainda liga a chuva\n"); ++g_fail; }
        const int ordem[] = {1, 0, 1, 0};
        for (int k = 0; k < 4; ++k) {
            const int modo = ordem[k];
            jogo_modo(e, modo);
            jogo_escolhas(e, k % 2, 0, "ak47", "");
            jogo_aquecimento(e, 20.f);
            engine_set_first_person(e, 1);
            engine_set_play(e, 1);
            frames(e, 60);  // aquecendo (o primeiro quadro cria os bonecos)
            double jogo = 0, envio = 0, desenho = 0;
            const auto t0 = std::chrono::steady_clock::now();
            for (int q = 0; q < 60; ++q) { engine_frame(e, 1.f / 60.f); glFinish(); jogo += E->profGame; envio += E->profSubmit; desenho += E->profRender; }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 60.0;
            std::printf("    por quadro: jogo/física/animação %.1f ms · envio %.1f ms · desenho %.1f ms\n", jogo / 60, envio / 60, desenho / 60);
            {
                const auto& st = E->renderer.stats();
                std::printf("    triângulos %u · chamadas de desenho %u · objetos visíveis %u\n", st.triangles, st.drawCalls, st.visibleObjects);
                if (std::getenv("TRIS")) {
                    std::map<std::string, long> por;
                    E->renderer.trisPorNome = &por;
                    frames(e, 1);
                    E->renderer.trisPorNome = nullptr;
                    std::vector<std::pair<long, std::string>> v;
                    for (auto& [n, q] : por) v.push_back({q, n});
                    std::sort(v.rbegin(), v.rend());
                    for (size_t i = 0; i < v.size() && i < 12; ++i) std::printf("      %7ld  %s\n", v[i].first, v[i].second.c_str());
                }
            }
            eng::TeamMatch& M = eng::matchOf(E);
            const int pf = eng::playerFighter(E);
            json h = json::parse(std::string(jogo_hud(e)));
            float p[3], r[3], sc[3];
            engine_get_transform(e, engine_player_id(e), p, r, sc);
            std::printf("  partida %d (%s): lutadores %zu · jogador %d · player %d · pos (%.1f, %.1f, %.1f) · armas %zu · aquecimento %d · %.1f ms/quadro\n",
                        k + 1, modo ? "Ressurgência" : "PvB", M.f.size(), pf, E->player, p[0], p[1], p[2], h.value("armas", json::array()).size(), h.value("aquecimento", 0), ms);
            if (pf < 0 || h.value("armas", json::array()).empty()) { std::printf("  [ERRO] sem jogador na partida\n"); ++g_fail; }
            engine_set_play(e, 0);
            frames(e, 2);
        }
        // Ressurgência em cada gráfico: o detalhe dos personagens cai do Avançado ao Leve; todos nascem no chão
        std::map<int, long> porRoupaAntes;  // triângulos do corpo de cada roupa (lado * 100 + roupa) no gráfico anterior
        long trisAntes = -1;
        // (sem a textura avançada: com ela os personagens ficam no máximo em todo gráfico; conferida no fim)
        E->texturaAvancada = false;
        for (int nivel = 3; nivel >= -1; --nivel) {
            if (nivel < 0) {  // textura avançada no Leve: os bonecos com o modelo completo (como no gráfico 3)
                E->texturaAvancada = true;
                engine_set_quality(e, 0);
            } else engine_set_quality(e, nivel);
            jogo_modo(e, 1);
            jogo_escolhas(e, 0, 0, "ak47", "");
            jogo_aquecimento(e, 20.f);
            engine_set_play(e, 1);
            frames(e, 3);
            eng::TeamMatch& M = eng::matchOf(E);
            int noAr = 0;
            for (const auto& f : M.f)
                if (eng::GameObject* g = E->scene.get(f.root)) {
                    const glm::vec3 p = g->transform.position;
                    if (p.y > eng::mapHeight(E, p.x, p.z) + 6.f) ++noAr;  // (laje: até ~6 m acima do chão do mapa)
                }
            std::map<std::string, long> por;
            E->renderer.trisPorNome = &por;
            frames(e, 1);
            E->renderer.trisPorNome = nullptr;
            long corpo = por["Corpo"], armas = por["Peça de Fuzil"] + por["Peça de Pistola"];
            double d = 0;
            for (int q = 0; q < 30; ++q) { engine_frame(e, 1.f / 60.f); glFinish(); d += E->profRender; }
            // detalhe de todos os bonecos da partida (não depende do que a câmera pega: o nascimento é aleatório)
            // (as roupas dos robôs são sorteadas a cada partida: compara roupa com roupa, não o total)
            long todos = 0;
            std::map<int, long> porRoupa;
            for (const auto& f : M.f)
                if (eng::GameObject* g = E->scene.get(f.root))
                    eng::Scene::forEachInSubtree(*g, [&](eng::GameObject& o) {
                        if (std::strcmp(o.name, "Corpo") == 0 && o.meshRenderer)
                            if (const eng::Mesh* m = E->renderer.mesh(o.meshRenderer->mesh)) {
                                todos += m->indexCount / 3;
                                porRoupa[f.lado * 100 + f.skin] = m->indexCount / 3;
                            }
                    });
            std::printf("  gráfico %d: %zu bonecos com %ld triângulos · na tela: corpos %ld, armas %ld · desenho %.1f ms · no alto %d\n",
                        nivel, M.f.size(), todos, corpo, armas, d / 30, noAr);
            if (noAr > 2) { std::printf("  [ERRO] gente nascendo no ar\n"); ++g_fail; }
            // todo boneco com a pintura dele (as versões leves usam a textura do modelo completo; sem ela fica branco)
            int brancos = 0;
            const GLuint branco = eng::TextureManager::instance().white();
            for (const auto& f : M.f)
                if (eng::GameObject* g = E->scene.get(f.root)) {
                    bool pintado = false;
                    eng::Scene::forEachInSubtree(*g, [&](eng::GameObject& o) {
                        if (std::strcmp(o.name, "Corpo") == 0 && o.meshRenderer)
                            if (const eng::Material* m = E->renderer.material(o.meshRenderer->material))
                                pintado = pintado || (o.meshRenderer->material != E->mats[int(eng::Mat::Painted)] && m->albedo != branco);
                    });
                    if (!pintado) ++brancos;
                }
            if (brancos) { std::printf("  [ERRO] gráfico %d: %d bonecos brancos (sem a pintura)\n", nivel, brancos); ++g_fail; }
            if (std::getenv("FOTOS_GRAFICO")) {  // o próprio boneco de costas, em cada gráfico
                engine_set_first_person(e, 0);
                frames(e, 3);
                save(out, ("grafico_" + std::to_string(nivel) + ".png").c_str());
                engine_set_first_person(e, 1);
            }
            int maisPesadas = 0, comparadas = 0, maisLeves = 0;
            for (const auto& [roupa, tris] : porRoupa)
                if (auto a = porRoupaAntes.find(roupa); a != porRoupaAntes.end()) {
                    ++comparadas;
                    maisPesadas += tris > a->second;
                    maisLeves += tris < a->second;
                }
            static std::map<int, long> porRoupaUltra;
            if (nivel == 3) porRoupaUltra = porRoupa;
            if (nivel < 0) {  // textura avançada: cada roupa com os mesmos triângulos do gráfico 3 (modelo completo)
                int iguais = 0, diferentes = 0;
                for (const auto& [roupa, tris] : porRoupa)
                    if (auto a = porRoupaUltra.find(roupa); a != porRoupaUltra.end()) (tris == a->second ? iguais : diferentes)++;
                std::printf("  textura avançada no Leve: %d roupas com o modelo completo, %d diferentes\n", iguais, diferentes);
                if (iguais == 0 || diferentes > 0) { std::printf("  [ERRO] textura avançada não deixou o personagem no máximo\n"); ++g_fail; }
            } else if (trisAntes >= 0 && (comparadas == 0 || maisPesadas > 0 || maisLeves == 0)) {
                std::printf("  [ERRO] o gráfico mais fraco não ficou mais leve (%d roupas comparadas, %d mais pesadas, %d mais leves)\n",
                            comparadas, maisPesadas, maisLeves);
                ++g_fail;
            }
            trisAntes = todos;
            porRoupaAntes = porRoupa;
            engine_set_play(e, 0);
            frames(e, 2);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Aquecimento (SO_AQUECIMENTO=1): abate não conta, troca de arma funciona, no fim zera e começa a valer
    // Times sem roupa de lado (SO_NOMES=1): qualquer lado usa qualquer roupa; os colegas aparecem com o nome verde em
    // cima da cabeça (inimigo sem nome) e o tiro no colega não tira vida nem marca acerto. Nos dois modos (na
    // Ressurgência o time é o grupo de 4). Fotos: nomes_perto.png e nomes_longe.png (HORA, padrão 11).
    if (std::getenv("SO_NOMES")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        for (int modo = 0; modo < 2; ++modo) {
            abrirPartida();
            jogo_modo(e, modo);
            jogo_escolhas(e, 0, 9, "m4a1", "");  // da polícia vestindo o Oni (era roupa de bandido)
            jogo_aquecimento(e, 0.f);
            engine_set_first_person(e, 0);
            engine_set_play(e, 1);
            engine_set_time_of_day(e, std::getenv("HORA") ? float(std::atof(std::getenv("HORA"))) : 11.f);
            frames(e, 5);
            eng::TeamMatch& M = eng::matchOf(E);
            const int pf = eng::playerFighter(E);
            if (pf < 0) { std::printf("  [ERRO] sem jogador\n"); ++g_fail; break; }
            const char* nm = modo ? "Ressurgência" : "PvB";
            // roupa: a escolhida (qualquer lado); robôs de roupas variadas, das duas listas antigas
            std::set<int> roupas;
            for (const auto& f : M.f) roupas.insert(f.skin);
            std::printf("  [%s] roupa do jogador %d · %zu roupas diferentes em %zu lutadores\n", nm, M.f[pf].skin, roupas.size(), M.f.size());
            if (M.f[pf].skin != 9) { std::printf("  [ERRO] a roupa escolhida não ficou\n"); ++g_fail; }
            if (roupas.size() < 3) { std::printf("  [ERRO] robôs com pouca variedade de roupa\n"); ++g_fail; }
            // nomes: exatamente os colegas vivos
            std::set<int> colegas, inimigos;
            for (size_t i = 0; i < M.f.size(); ++i)
                if (int(i) != pf && !M.f[i].dead) (M.f[i].team == M.f[pf].team ? colegas : inimigos).insert(int(i));
            std::set<int> comNome;
            for (const auto& t : E->game.nameTags)
                for (size_t i = 0; i < M.f.size(); ++i)
                    if (E->scene.get(M.f[i].root) == E->scene.get(t.root)) comNome.insert(int(i));
            std::printf("  [%s] colegas %zu · inimigos %zu · com nome %zu\n", nm, colegas.size(), inimigos.size(), comNome.size());
            if (comNome != colegas || colegas.empty()) { std::printf("  [ERRO] o nome não está só nos colegas\n"); ++g_fail; }
            // tiro no colega: não tira vida nem marca acerto; no inimigo, tira
            const int ca = colegas.empty() ? -1 : *colegas.begin(), in = inimigos.empty() ? -1 : *inimigos.begin();
            if (ca >= 0 && in >= 0) {
                const float hc = M.f[ca].hp, hi = M.f[in].hp;
                M.attacker = pf;
                E->module->onDamage(E, E->scene.get(M.f[ca].root), 30.f);
                E->module->onDamage(E, E->scene.get(M.f[in].root), 30.f);
                M.attacker = -1;
                const bool aliado = E->module->isAlly(E, E->scene.get(M.f[ca].root)), aliadoIn = E->module->isAlly(E, E->scene.get(M.f[in].root));
                std::printf("  [%s] tiro no colega: vida %.0f -> %.0f (colega: %s) · no inimigo: %.0f -> %.0f (colega: %s)\n", nm, hc, M.f[ca].hp,
                            aliado ? "sim" : "não", hi, M.f[in].hp, aliadoIn ? "sim" : "não");
                if (M.f[ca].hp != hc || !aliado) { std::printf("  [ERRO] o tiro no colega tirou vida ou ele não conta como colega\n"); ++g_fail; }
                if (M.f[in].hp >= hi || aliadoIn) { std::printf("  [ERRO] o tiro no inimigo não tirou vida\n"); ++g_fail; }
            }
            if (modo == 0) {  // fotos: 2 colegas e 2 inimigos parados na frente do jogador, a câmera atrás do ombro
                E->game.state = 1;  // (os robôs param)
                eng::GameObject* pg = E->scene.get(M.f[pf].root);
                const glm::vec3 fw = pg->transform.rotation * glm::vec3(0, 0, 1), dir = glm::normalize(glm::cross(fw, glm::vec3(0, 1, 0)));
                const glm::vec3 p0 = pg->transform.position;
                auto por = [&](int i, float frente, float lado) {
                    eng::GameObject* g = i >= 0 ? E->scene.get(M.f[i].root) : nullptr;
                    if (!g || !g->rigidBody) return;
                    glm::vec3 p = p0 + fw * frente + dir * lado, hit;
                    eng::GameObject* o = nullptr; float fr = 1.f;
                    if (E->physics.raycastIgnoring(p + glm::vec3(0, 3, 0), p - glm::vec3(0, 6, 0), g->rigidBody->body, hit, o, fr)) p.y = hit.y;
                    g->transform.position = p;
                    g->transform.rotation = glm::angleAxis(std::atan2(-fw.x, -fw.z), glm::vec3(0, 1, 0));  // de frente para a câmera
                    E->physics.syncFromTransform(*g->rigidBody);
                };
                std::vector<int> c(colegas.begin(), colegas.end()), n(inimigos.begin(), inimigos.end());
                por(c.size() > 0 ? c[0] : -1, 4.5f, -1.4f);
                por(n.size() > 0 ? n[0] : -1, 6.5f, 1.6f);
                por(c.size() > 1 ? c[1] : -1, 10.f, 2.2f);
                por(n.size() > 1 ? n[1] : -1, 13.f, -2.f);
                E->editorCam.yaw = std::atan2(-fw.x, -fw.z);
                E->editorCam.pitch = 0.1f;
                E->editorCam.distance = 3.2f;
                E->editorCam.target = p0 + glm::vec3(0, 1.5f, 0);  // (a câmera segue o jogador aos poucos: já no lugar)
                frames(e, 20);
                save(out, "nomes_perto.png");
                for (size_t i = 0; i < M.f.size(); ++i)
                    if (eng::GameObject* g = E->scene.get(M.f[i].root)) {
                        const glm::vec3 d = g->transform.position - p0;
                        std::printf("    %-12s time %d roupa %2d %s frente %6.1f lado %6.1f\n", M.f[i].name.c_str(), M.f[i].team, M.f[i].skin,
                                    int(i) == pf ? "(você) " : colegas.count(int(i)) ? "colega " : "inimigo", glm::dot(d, fw), glm::dot(d, dir));
                    }
                por(c.size() > 2 ? c[2] : -1, 30.f, 3.f);  // um colega de longe (o nome um pouco menor)
                E->editorCam.distance = 7.f;
                E->editorCam.pitch = 0.2f;
                frames(e, 20);
                save(out, "nomes_longe.png");
            }
            engine_set_play(e, 0);
            jogo_modo(e, 0);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_AQUECIMENTO")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        for (int modo = 0; modo < 2; ++modo) {
            abrirPartida();
            jogo_modo(e, modo);
            jogo_escolhas(e, 0, 0, "m4a1", "");
            jogo_aquecimento(e, 2.f);
            engine_set_first_person(e, 1);
            engine_set_play(e, 1);
            frames(e, 10);
            eng::TeamMatch& M = eng::matchOf(E);
            auto hud = [&]() { return json::parse(std::string(jogo_hud(e))); };
            const int pf = eng::playerFighter(E);
            int en = -1;
            for (size_t i = 0; i < M.f.size(); ++i) if (M.f[i].bot && M.f[i].team != M.f[pf].team && en < 0) en = int(i);
            json h = hud();
            std::printf("  [%s] aquecimento no HUD: %d s\n", modo ? "Ressurgência" : "PvB", h.value("aquecimento", 0));
            if (h.value("aquecimento", 0) <= 0) { std::printf("  [ERRO] sem aquecimento\n"); ++g_fail; }
            if (!jogo_equipar(e, "smg") || M.f[pf].primary != "smg") { std::printf("  [ERRO] não equipou\n"); ++g_fail; }
            if (en >= 0) { M.attacker = pf; E->module->onDamage(E, E->scene.get(M.f[en].root), 500.f); M.attacker = -1; }
            std::printf("  abate no aquecimento: abates %d · placar %d x %d · inimigo caiu %s\n", M.f[pf].kills, M.score[0], M.score[1], en >= 0 && M.f[en].dead ? "sim" : "não");
            if (M.f[pf].kills != 0 || M.score[0] + M.score[1] != 0) { std::printf("  [ERRO] o abate contou no aquecimento\n"); ++g_fail; }
            for (int q = 0; q < 200 && M.aquecimento > 0.f; ++q) { E->game.playerHp = E->game.playerMax; engine_frame(e, 1.f / 30.f); }
            frames(e, 3);
            h = hud();
            int mortos = 0;
            for (const auto& f : M.f) mortos += f.dead && !f.remote;
            std::printf("  depois: aquecimento %d · tempo %d · placar %d x %d · mortos %d · arma %s · msg '%s'\n", h.value("aquecimento", 0), h.value("tempo", -1),
                        M.score[0], M.score[1], mortos, M.f[pf].primary.c_str(), E->game.message.c_str());
            if (h.value("aquecimento", 0) != 0 || mortos != 0 || M.f[pf].primary != "smg") { std::printf("  [ERRO] o fim do aquecimento não zerou\n"); ++g_fail; }
            if (jogo_equipar(e, "m4a1")) { std::printf("  [ERRO] equipou depois de valer\n"); ++g_fail; }
            if (en >= 0) { M.attacker = pf; E->module->onDamage(E, E->scene.get(M.f[en].root), 500.f); M.attacker = -1; }
            std::printf("  abate valendo: abates %d\n", M.f[pf].kills);
            if (M.f[pf].kills != 1) { std::printf("  [ERRO] o abate não contou depois de valer\n"); ++g_fail; }
            engine_set_play(e, 0);
            jogo_aquecimento(e, 0.f);
            jogo_modo(e, 0);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_DROP")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        jogo_escolhas(e, 0, 0, "m4a1", "");
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        frames(e, 30);
        eng::TeamMatch& M = eng::matchOf(E);
        int pf = -1, en = -1;
        for (size_t i = 0; i < M.f.size(); ++i) { if (!M.f[i].bot) pf = int(i); else if (M.f[i].team == 1 && en < 0) en = int(i); }
        if (pf < 0 || en < 0) { std::printf("  [ERRO] sem jogador ou inimigo\n"); ++g_fail; }
        else {
            M.attacker = pf;
            E->module->onDamage(E, E->scene.get(M.f[en].root), 500.f);
            M.attacker = -1;
            std::printf("  inimigo abatido: %s · caixas no chão: %zu\n", M.f[en].dead ? "sim" : "não", M.drops.size());
            if (M.drops.size() != 1) { std::printf("  [ERRO] não caiu munição\n"); ++g_fail; }
            else {
                int ci = E->player;
                int antes = E->characters[ci].reserve;
                float p[3], r[3], sc[3];
                int ch = engine_player_id(e);
                engine_get_transform(e, ch, p, r, sc);
                p[0] = M.drops[0].pos.x; p[1] = M.drops[0].pos.y + 0.1f; p[2] = M.drops[0].pos.z;
                engine_set_transform(e, ch, p, r, sc);
                frames(e, 10);
                std::printf("  munição: reserva %d -> %d · caixas %zu\n", antes, E->characters[ci].reserve, M.drops.size());
                if (E->characters[ci].reserve <= antes || !M.drops.empty()) { std::printf("  [ERRO] não pegou a munição\n"); ++g_fail; }
            }
            for (auto& f : M.f) if (f.bot) { f.dead = true; f.deadTime = -1e6f; }  // sem robôs atirando no teste da vida
            E->game.playerHp = 40.f; M.lastDamage = 0.f;
            frames(e, 180);
            const float v3 = E->game.playerHp;
            frames(e, 240);
            std::printf("  vida: 40 -> %.0f (3 s) -> %.0f (7 s)\n", v3, E->game.playerHp);
            if (v3 > 41.f || E->game.playerHp < 60.f) { std::printf("  [ERRO] a vida não voltou como esperado\n"); ++g_fail; }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Itens 3D (SO_ITENS=1): a caixa de munição e o kit médico (fechado e aberto) de perto. Foto itens_<n>.png
    if (std::getenv("SO_ITENS")) {
        using nlohmann::json;
        engine_new_scene(e);
        engine_set_time_of_day(e, std::getenv("HORA") ? float(std::atof(std::getenv("HORA"))) : 13.f);
        engine_set_quality(e, std::getenv("NIVEL") ? std::atoi(std::getenv("NIVEL")) : 3);
        auto por = [&](const char* arq, glm::vec3 p, glm::vec3 rot) {
            json sp = {{"tipo", "modelo"}, {"arquivo", arq}, {"pos", {p.x, p.y, p.z}}, {"rot", {rot.x, rot.y, rot.z}}};
            const int id = engine_add_spec(e, sp.dump().c_str());
            if (id < 0) { std::printf("  [ERRO] %s: %s\n", arq, engine_last_error(e)); ++g_fail; }
            return id;
        };
        por("kit:itens/caixa_municao", {0.f, 0.f, 0.f}, {0.f, 25.f, 0.f});
        por("kit:itens/kit_medico_base", {0.45f, 0.f, 0.f}, {0.f, -20.f, 0.f});
        por("kit:itens/kit_medico_tampa", {0.45f - 0.085f * std::sin(-0.349f), 0.075f, -0.085f * std::cos(-0.349f)}, {0.f, -20.f, 0.f});
        por("kit:itens/kit_medico_base", {0.85f, 0.f, 0.1f}, {0.f, 10.f, 0.f});
        por("kit:itens/kit_medico_tampa", {0.85f - 0.085f * std::sin(0.1745f), 0.075f, 0.1f - 0.085f * std::cos(0.1745f)}, {-105.f, 10.f, 0.f});
        {   // o injetor deitado no encaixe da bandeja (x 0,0635, z 0,0425 na maleta; agulha para a direita)
            const float a = 0.1745f, ix = 0.0635f, iz = 0.0425f;
            const float pos[3] = {0.85f + ix * std::cos(a) + iz * std::sin(a), 0.075f + 0.0118f, 0.1f - ix * std::sin(a) + iz * std::cos(a)};
            const float rot[3] = {0.f, 100.f, 0.f}, esc[3] = {0.85f, 0.85f, 0.85f};
            const int id = por("kit:itens/kit_injetor", {pos[0], pos[1], pos[2]}, {rot[0], rot[1], rot[2]});
            if (id >= 0) engine_set_transform(e, id, pos, rot, esc);
        }
        const float vistas[3][6] = {{0.42f, 0.1f, 0.05f, 0.35f, 0.5f, 1.25f}, {0.f, 0.1f, 0.f, 0.9f, 0.35f, 0.6f}, {0.85f, 0.06f, 0.1f, -0.5f, 0.75f, 0.55f}};
        for (int k = 0; k < 3; ++k) {
            engine_set_camera(e, vistas[k][0], vistas[k][1], vistas[k][2], vistas[k][3], vistas[k][4], vistas[k][5]);
            frames(e, 3);
            char fn[32]; std::snprintf(fn, sizeof fn, "itens_%d.png", k);
            save(out, fn);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Kit médico (SO_KIT=1; FP=1 primeira pessoa; NIVEL): o jogador ferido usa o kit (fotos kit_<fase>.png durante a
    // animação: de frente em terceira pessoa ou pelo olho), cura 70 e gasta o kit; atirar no meio guarda sem curar; um
    // robô ferido e sem inimigo à vista usa o dele sozinho. Os robôs vão para longe (não atrapalham)
    if (std::getenv("SO_DUAS_ARMAS")) {  // leva 2 armas, qualquer combinação, escolhidas na loja da base (1ª e 2ª arma)
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        engine_set_quality(e, std::getenv("NIVEL") ? std::atoi(std::getenv("NIVEL")) : 2);
        engine_set_time_of_day(e, 10.f);
        jogo_escolhas(e, 0, 2, "m4a1", "");
        engine_set_first_person(e, 0);
        engine_set_play(e, 1);
        frames(e, 30, 1.f / 30.f);
        eng::TeamMatch& M = eng::matchOf(E);
        const int pf = eng::playerFighter(E);
        if (pf < 0 || E->player < 0) { std::printf("  [ERRO] sem jogador\n"); return 1; }
        for (eng::Fighter& b : M.f)  // robôs longe (nada de tiro no meio do teste)
            if (b.bot)
                if (eng::GameObject* g = E->scene.get(b.root)) {
                    g->transform.setPosition(glm::vec3(400.f + float(&b - &M.f[0]) * 80.f, 60.f, 400.f));
                    if (g->rigidBody) { E->physics.syncFromTransform(*g->rigidBody); E->physics.setEnabled(*g->rigidBody, false); }
                    b.target = -1; b.path.clear();
                }
        frames(e, 5, 1.f / 30.f);
        eng::Fighter& f = M.f[pf];
        engine_interact(e);  // (nasce na base, perto da loja)
        if (M.openShop < 0) { std::printf("  [ERRO] a loja não abriu na base\n"); ++g_fail; }
        if (M.openShop < 0) for (size_t s = 0; s < M.shops.size(); ++s) if (M.shops[s].team == f.team) { M.openShop = int(s); break; }
        auto loja = [&]() { const std::string s = jogo_loja(e); return json::parse(s.empty() ? "{}" : s); };
        std::map<std::string, int> ids;
        for (const json& it : loja().value("itens", json::array())) ids[it.value("arma", "")] = it.value("id", -1);
        auto confere = [&](const char* passo, const char* a1, const char* a2, int mao) {
            const bool ok = f.primary == a1 && f.secondary == a2 && f.slot == mao && f.weapon == (mao ? f.secondary : f.primary);
            std::printf("  %-40s 1ª %-5s 2ª %-5s mão %d (%s) $%d%s\n", passo, f.primary.c_str(), f.secondary.empty() ? "-" : f.secondary.c_str(),
                        f.slot, f.weapon.c_str(), f.money, ok ? "" : "  [ERRO]");
            if (!ok) ++g_fail;
        };
        auto compra = [&](const char* arma, int vaga) { std::printf("    > %s\n", jogo_loja_comprar(e, ids[arma], vaga)); frames(e, 2, 1.f / 30.f); };
        confere("começo (só a 1ª)", "m4a1", "", 0);
        f.money = 100;
        compra("doze", 1);
        confere("sem dinheiro: nada muda", "m4a1", "", 0);
        f.money = 10000;
        compra("ak47", 1);
        confere("AK-47 na 2ª: 2 fuzis", "m4a1", "ak47", 1);
        if (f.money != 10000 - 1200) { std::printf("  [ERRO] cobrou $%d (esperado $1200)\n", 10000 - f.money); ++g_fail; }
        {   // o HUD mostra as 2, a 2ª na mão; a loja diz em qual vaga cada arma está
            const json h = json::parse(std::string(jogo_hud(e)));
            const json lj = loja();
            int vagaAk = -2;
            for (const json& it : lj["itens"]) if (it.value("arma", "") == "ak47") vagaAk = it.value("vaga", -2);
            std::printf("  HUD: %zu armas, mão %d · loja: AK na vaga %d, vagas %s\n", h["armas"].size(), h.value("slot", -1), vagaAk, lj["vagas"].dump().c_str());
            if (h["armas"].size() != 2 || h.value("slot", -1) != 1 || h["armas"][1].value("arma", "") != "ak47" || vagaAk != 1 ||
                lj["vagas"][0].value("arma", "") != "m4a1") { std::printf("  [ERRO] HUD / loja\n"); ++g_fail; }
        }
        {   // foto em 3ª pessoa: a AK na mão e a M4 guardada nas costas
            eng::GameObject* body = E->scene.get(E->characters[E->player].root);
            const glm::vec3 cf = body ? body->transform.rotation * glm::vec3(0, 0, 1) : glm::vec3(0, 0, 1);
            E->editorCam.yaw = std::atan2(cf.x, cf.z) + 2.6f;  // (de costas, um pouco de lado)
            E->editorCam.pitch = -0.15f;
            E->editorCam.distance = 2.4f;
            frames(e, 8, 1.f / 30.f);
            save(out, "duas_armas_costas.png");
        }
        if (!jogo_trocar_arma(e)) { std::printf("  [ERRO] a troca rápida não trocou\n"); ++g_fail; }
        frames(e, 2, 1.f / 30.f);
        confere("troca rápida (Q)", "m4a1", "ak47", 0);
        compra("doze", 1);
        confere("Doze no lugar da AK: fuzil e 12", "m4a1", "doze", 1);
        compra("smg", 1);
        confere("Sub 9mm no lugar da Doze: fuzil e 9mm", "m4a1", "smg", 1);
        int din = f.money;
        compra("ak47", 0);
        confere("AK (já comprada) na 1ª, de graça", "ak47", "smg", 0);
        if (f.money != din) { std::printf("  [ERRO] cobrou de novo a AK ($%d)\n", din - f.money); ++g_fail; }
        E->characters[E->player].ammo = 7;  // a AK (na mão) com 7 no pente
        compra("smg", 0);
        confere("Sub para a 1ª: as duas trocam de lugar", "smg", "ak47", 0);
        if (f.mag[1] != 7) { std::printf("  [ERRO] a AK perdeu as balas ao mudar de vaga (%d)\n", f.mag[1]); ++g_fail; }
        jogo_trocar_arma(e);
        frames(e, 2, 1.f / 30.f);
        std::printf("  AK de volta na mão: %d no pente\n", E->characters[E->player].ammo);
        if (E->characters[E->player].ammo != 7) { std::printf("  [ERRO] as balas da AK não voltaram\n"); ++g_fail; }
        din = f.money;
        compra("m4a1", 1);
        confere("M4 do começo de volta, de graça", "smg", "m4a1", 1);
        if (f.money != din) { std::printf("  [ERRO] cobrou a arma do começo ($%d)\n", din - f.money); ++g_fail; }
        // renascer: continua com as 2 (a 1ª na mão, balas cheias)
        E->game.playerHp = 0.f;
        frames(e, 30 * 8, 1.f / 30.f);
        confere("depois de renascer", "smg", "m4a1", 0);
        jogo_loja_fechar(e);
        engine_set_play(e, 0);
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_KIT")) {
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        const bool fp = std::getenv("FP") && std::atoi(std::getenv("FP")) != 0;
        abrirPartida();
        engine_set_quality(e, std::getenv("NIVEL") ? std::atoi(std::getenv("NIVEL")) : 2);
        engine_set_time_of_day(e, 10.f);
        jogo_escolhas(e, 0, 2, "m4a1", "smg");
        engine_set_first_person(e, fp ? 1 : 0);
        engine_set_play(e, 1);
        frames(e, 30, 1.f / 30.f);
        eng::TeamMatch& M = eng::matchOf(E);
        const int pf = eng::playerFighter(E);
        if (pf < 0 || E->player < 0) { std::printf("  [ERRO] sem jogador\n"); return 1; }
        auto longe = [&]() {  // robôs a 400 m (não veem o jogador nem levam tiro)
            for (eng::Fighter& f : M.f)
                if (f.bot)
                    if (eng::GameObject* g = E->scene.get(f.root)) {
                        g->transform.setPosition(glm::vec3(400.f + float(&f - &M.f[0]) * 80.f, 60.f, 400.f));  // (longe um do outro)
                        if (g->rigidBody) { E->physics.syncFromTransform(*g->rigidBody); E->physics.setEnabled(*g->rigidBody, false); }
                        f.target = -1; f.path.clear();
                    }
        };
        longe();
        frames(e, 10, 1.f / 30.f);
        eng::CharacterInfo* c = &E->characters[E->player];
        eng::GameObject* body = E->scene.get(c->root);
        // terceira pessoa: a câmera de frente, um pouco de lado
        const float lado = std::getenv("KITCAM") ? float(std::atof(std::getenv("KITCAM"))) : 0.55f;  // (radianos; 0 = de frente)
        auto camera = [&]() {
            if (fp || !body) return;
            const glm::vec3 cf = body->transform.rotation * glm::vec3(0, 0, 1);
            E->editorCam.yaw = std::atan2(cf.x, cf.z) + lado;
            E->editorCam.pitch = std::getenv("KITPITCH") ? float(std::atof(std::getenv("KITPITCH"))) : -0.12f;
            E->editorCam.distance = 2.2f;
        };
        E->game.playerHp = 25.f;
        M.lastDamage = 0.f;  // (sem a vida voltando sozinha no meio do teste)
        const int kits0 = M.f[pf].kits;
        engine_poll_sounds(e);  // (esvazia a fila: daqui em diante só os sons do kit)
        std::map<std::string, int> sonsKit;
        auto colherSons = [&]() {
            const std::string t = engine_poll_sounds(e);
            for (size_t a = 0; a < t.size();) {
                size_t b = t.find('\n', a); if (b == std::string::npos) b = t.size();
                const std::string l = t.substr(a, b - a);
                if (!l.empty()) ++sonsKit[l.substr(0, l.find('\t'))];
                a = b + 1;
            }
        };
        if (!jogo_kit(e)) { std::printf("  [ERRO] o kit não começou (kits=%d)\n", kits0); ++g_fail; }
        const float fotos[] = {0.25f, 0.6f, 0.85f, 1.2f, 1.6f, 2.4f};
        // KITCAMS="0,1.57,...": cada foto de vários lados (os quadros seguintes, quase no mesmo instante)
        std::vector<float> lados;
        if (const char* l = std::getenv("KITCAMS")) for (const char* q = l; *q;) { lados.push_back(float(std::atof(q))); while (*q && *q != ',') ++q; if (*q) ++q; }
        int fi = 0;
        for (int k = 0; k < 200 && c->kitUso >= 0.f; ++k) {
            camera();
            M.lastDamage = 0.f;
            frames(e, 1, 1.f / 30.f);
            colherSons();
            c = &E->characters[E->player];
            if (fi < 6 && c->kitUso >= fotos[fi]) {
                char fn[40]; std::snprintf(fn, sizeof fn, "kit_%s%d.png", fp ? "fp" : "3p", fi);
                save(out, fn);
                for (size_t li = 0; li < lados.size() && !fp; ++li) {
                    const float antes = c->kitUso;
                    const glm::vec3 cf = body->transform.rotation * glm::vec3(0, 0, 1);
                    E->editorCam.yaw = std::atan2(cf.x, cf.z) + lados[li];
                    E->editorCam.pitch = -0.25f; E->editorCam.distance = 1.9f;
                    c->kitUso = antes;  // (o mesmo instante da animação em todos os lados)
                    frames(e, 1, 1.f / 30.f);
                    c = &E->characters[E->player];
                    c->kitUso = antes;
                    std::snprintf(fn, sizeof fn, "kit_3p%d_l%zu.png", fi, li);
                    save(out, fn);
                    if (std::getenv("KITSEM")) {  // a mesma foto sem a maleta (para ver as mãos)
                        for (eng::Scene::Handle h : {c->kitBase, c->kitTampa})
                            if (eng::GameObject* g = E->scene.get(h)) eng::Scene::forEachInSubtree(*g, [](eng::GameObject& o) { o.active = false; });
                        c->kitUso = antes;
                        frames(e, 1, 1.f / 30.f);
                        c = &E->characters[E->player];
                        c->kitUso = antes;
                        std::snprintf(fn, sizeof fn, "kit_3p%d_l%zu_sem.png", fi, li);
                        save(out, fn);
                        for (eng::Scene::Handle h : {c->kitBase, c->kitTampa})
                            if (eng::GameObject* g = E->scene.get(h)) eng::Scene::forEachInSubtree(*g, [](eng::GameObject& o) { o.active = true; });
                    }
                }
                ++fi;
            }
        }
        frames(e, 2, 1.f / 30.f);
        std::printf("  usou o kit: vida 25 -> %.0f, kits %d -> %d\n", E->game.playerHp, kits0, M.f[pf].kits);
        if (E->game.playerHp < 90.f || E->game.playerHp > 100.f) { std::printf("  [ERRO] o kit não curou 70\n"); ++g_fail; }
        if (M.f[pf].kits != kits0 - 1) { std::printf("  [ERRO] o kit não foi gasto\n"); ++g_fail; }
        // os sons do kit (o jogador pediu para manter): abrir a maleta e o injetor, e os arquivos existem
        std::printf("  sons do kit: kit_abrir %d, kit_curar %d\n", sonsKit["kit_abrir"], sonsKit["kit_curar"]);
        if (sonsKit["kit_abrir"] != 1 || sonsKit["kit_curar"] != 1) { std::printf("  [ERRO] o kit sem os sons dele\n"); ++g_fail; }
        for (const char* n : {"kit_abrir", "kit_curar", "pegar_kit"})
            if (!std::filesystem::exists(std::string("app/src/main/assets/sons/") + n + ".wav")) { std::printf("  [ERRO] falta o som %s\n", n); ++g_fail; }
        // atirar no meio guarda o kit (sem curar, sem gastar)
        M.f[pf].kits = 1;
        E->game.playerHp = 40.f;
        jogo_kit(e);
        for (int k = 0; k < 30; ++k) { M.lastDamage = 0.f; frames(e, 1, 1.f / 30.f); }
        engine_player_fire(e);
        for (int k = 0; k < 75; ++k) { M.lastDamage = 0.f; frames(e, 1, 1.f / 30.f); }
        c = &E->characters[E->player];
        std::printf("  atirou no meio: vida %.0f, kits %d, usando %s\n", E->game.playerHp, M.f[pf].kits, c->kitUso >= 0.f ? "sim" : "não");
        if (E->game.playerHp > 45.f || M.f[pf].kits != 1 || c->kitUso >= 0.f) { std::printf("  [ERRO] atirar não guardou o kit\n"); ++g_fail; }
        if (eng::GameObject* w = E->scene.get(c->weapon); !w || !w->active) { std::printf("  [ERRO] a arma não voltou depois do kit\n"); ++g_fail; }
        if (E->scene.get(c->kitBase) || E->scene.get(c->kitTampa)) { std::printf("  [ERRO] o kit ficou no mundo\n"); ++g_fail; }
        // robô ferido, sem ninguém à vista: usa o kit dele sozinho
        int bi = -1;
        for (size_t k = 0; k < M.f.size(); ++k) if (M.f[k].bot && !M.f[k].dead) { bi = int(k); break; }
        if (bi >= 0) {
            eng::Fighter& b = M.f[bi];
            b.hp = 30.f; b.kits = 1; b.hurtAgo = 2.f;
            bool usou = false;
            for (int k = 0; k < 120; ++k) {
                b.hurtAgo = std::min(b.hurtAgo, 4.f);  // (sem a vida voltando sozinha)
                frames(e, 1, 1.f / 30.f);
                const int ci = -1;
                (void)ci;
                for (const eng::CharacterInfo& cc : E->characters) if (cc.root.index == b.root.index && cc.root.gen == b.root.gen && cc.kitUso >= 0.f) usou = true;
            }
            std::printf("  robô ferido: usou o kit %s, vida 30 -> %.0f, kits %d\n", usou ? "sim" : "não", b.hp, b.kits);
            if (!usou || b.hp < 95.f || b.kits != 0) { std::printf("  [ERRO] o robô não usou o kit\n"); ++g_fail; }
        }
        engine_set_play(e, 0);
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Sons da partida (SO_SONS=1): passos e tiros como antes da 0.86 (o jogador pediu para voltar; os sons do kit
    // médico ficaram, veja SO_KIT): correndo e andando não há som de passo; a M4A1 e a Sub 9mm tocam o tiro da M4; a
    // recarga é a mesma para todas. E todo som que o motor pede existe na pasta (nenhum fica mudo por falta do arquivo).
    if (std::getenv("SO_SONS")) {
        std::map<std::string, int> cont;
        auto colher = [&]() {
            std::string t = engine_poll_sounds(e);
            for (size_t a = 0; a < t.size();) {
                size_t b = t.find('\n', a); if (b == std::string::npos) b = t.size();
                std::string l = t.substr(a, b - a);
                if (!l.empty()) ++cont[l.substr(0, l.find('\t'))];
                a = b + 1;
            }
        };
        auto quadros = [&](int n) { for (int k = 0; k < n; ++k) { engine_frame(e, 1.f / 30.f); colher(); } };
        abrirPartida();
        engine_set_quality(e, 0);
        jogo_escolhas(e, 0, 2, "m4a1", "smg");
        engine_set_first_person(e, 1);
        engine_set_play(e, 1);
        quadros(20);
        for (int k = 0; k < 240; ++k) {  // corre 4 s e anda 4 s, virando devagar (não fica preso numa parede)
            engine_player_input(e, std::sin(k * 0.025f) * 0.6f, 1.f, k < 120 ? 1 : 0);
            quadros(1);
        }
        engine_player_input(e, 0.f, 0.f, 0);
        quadros(10);
        for (int k = 0; k < 12; ++k) { engine_player_fire(e); quadros(3); }
        engine_player_reload(e);
        quadros(60);
        jogo_trocar_arma(e);
        quadros(20);
        for (int k = 0; k < 12; ++k) { engine_player_fire(e); quadros(3); }
        engine_player_reload(e);
        quadros(60);
        for (auto& [n, q] : cont) {
            std::printf("  %s: %d\n", n.c_str(), q);
            if (n.rfind("passo", 0) == 0) { std::printf("  [ERRO] som de passo (antes não tinha)\n"); ++g_fail; }
            // (de longe: "<nome>_longe" se existir, senão o próprio <nome>, como no SoundManager e no site)
            auto existe = [](const std::string& b) { return std::filesystem::exists(b + ".wav") || std::filesystem::exists(b + ".ogg"); };
            const std::string base = "app/src/main/assets/sons/" + n;
            const bool longe = n.size() > 6 && n.compare(n.size() - 6, 6, "_longe") == 0;
            if (!existe(base) && !(longe && existe(base.substr(0, base.size() - 6)))) {
                std::printf("  [ERRO] o arquivo do som %s não existe\n", n.c_str()); ++g_fail;
            }
        }
        if (cont["tiro_m4"] < 20) { std::printf("  [ERRO] M4A1 e Sub 9mm deviam tocar o tiro da M4 (%d)\n", cont["tiro_m4"]); ++g_fail; }
        if (cont["recarga"] < 2) { std::printf("  [ERRO] a recarga devia ser o som único de antes (%d)\n", cont["recarga"]); ++g_fail; }
        engine_set_play(e, 0);
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Poste de quem está longe, à noite (SO_POSTE=1; NIVEL, HORA=22, DIST=50): um personagem parado ao lado de um
    // poste, a DIST metros, na frente da câmera (jogando: a mesma visão e neblina da partida). Foto poste.png e se o
    // poste dele está entre as luzes do quadro (antes ficava apagado: longe de você, e ele sumia no escuro).
    if (std::getenv("SO_POSTE")) {
        using nlohmann::json;
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
        abrirPartida();
        const int nivel = std::getenv("NIVEL") ? std::atoi(std::getenv("NIVEL")) : 0;
        engine_set_quality(e, nivel);
        engine_set_time_of_day(e, std::getenv("HORA") ? float(std::atof(std::getenv("HORA"))) : 22.f);
        const float dist = std::getenv("DIST") ? float(std::atof(std::getenv("DIST"))) : 50.f;
        auto chao = [&](glm::vec3 p, float& y) {
            glm::vec3 hit; eng::GameObject* o = nullptr; float fr = 1.f;
            if (!E->physics.raycastIgnoring({p.x, p.y + 6.f, p.z}, {p.x, p.y - 30.f, p.z}, nullptr, hit, o, fr)) return false;
            y = hit.y; return true;
        };
        auto livre = [&](glm::vec3 a, glm::vec3 b) {
            glm::vec3 hit; eng::GameObject* o = nullptr; float fr = 1.f;
            return !E->physics.raycastIgnoring(a, b, nullptr, hit, o, fr);
        };
        int li = -1; float yawCam = 0.f; glm::vec3 alvo(0.f), cam(0.f);
        const int pular = std::getenv("POSTE") ? std::atoi(std::getenv("POSTE")) : 0;  // (outro poste: o N-ésimo que serve)
        int achados = 0;
        for (int i = 0; i < int(E->mapLamps.size()) && li < 0; ++i) {
            const glm::vec3 L = E->mapLamps[i];
            for (int k = 0; k < 16 && li < 0; ++k) {
                const float yw = k * 0.3927f;
                const glm::vec3 dir(std::sin(yw), 0.f, std::cos(yw));
                glm::vec3 pe = L + dir * 1.6f;  // ao lado do poste, do lado da câmera
                float ya, yc;
                if (!chao(pe, ya) || std::fabs(ya - (L.y - 4.f)) > 4.f) continue;
                pe.y = ya;
                glm::vec3 c = pe + dir * dist;
                if (!chao(c, yc) || std::fabs(yc - ya) > 6.f) continue;
                c.y = yc + 1.65f;
                if (!livre(pe + glm::vec3(0, 1.2f, 0), c) || !livre(pe + glm::vec3(0, 0.4f, 0), c)) continue;
                if (achados++ < pular) break;
                li = i; yawCam = yw; alvo = pe; cam = c;
            }
        }
        if (li < 0) { std::printf("  [ERRO] nenhum poste com a rua livre a %.0f m\n", dist); return 1; }
        json look = json::parse(jogo_aparencia_roupa(5));  // (rei_sombrio)
        json sp = {{"tipo", "personagem"}, {"aparencia", look}, {"semente", 7}, {"pos", {alvo.x, alvo.y, alvo.z}}, {"rot", {0.0, yawCam * 57.2958, 0.0}}};
        if (engine_add_spec(e, sp.dump().c_str()) < 0) { std::printf("  [ERRO] personagem: %s\n", engine_last_error(e)); return 1; }
        E->playing = true;  // (como na partida: a visão do nível, a neblina e as luzes de quem está longe)
        E->player = -1;     // (a câmera do teste: sem o jogador do projeto, que a câmera seguiria)
        const float pitch = std::atan2(cam.y - (alvo.y + 1.f), dist);
        engine_set_camera(e, alvo.x, alvo.y + 1.f, alvo.z, yawCam, pitch, glm::length(cam - (alvo + glm::vec3(0, 1.f, 0))));
        frames(e, 6);
        eng::PointLight luzes[eng::kMaxPointLights];
        const int nl = eng::gatherLights(E, luzes, nivel <= 0 ? 3 : nivel == 1 ? 4 : eng::kMaxPointLights);
        bool aceso = false;
        for (int k = 0; k < nl; ++k) aceso |= glm::length(luzes[k].position - E->mapLamps[li]) < 0.01f;
        std::printf("  poste %d a %.1f m da câmera · %d luzes no quadro · o poste dele %s\n", li, glm::length(E->mapLamps[li] - cam), nl, aceso ? "ACESO" : "apagado");
        if (!aceso) { std::printf("  [ERRO] o poste de quem está longe na tela ficou apagado\n"); ++g_fail; }
        if (std::getenv("DETALHE")) {
            for (const eng::Animator* a : E->animators)
                if (a && a->space) { const glm::vec3 p = a->space->worldPosition(); std::printf("    animador em (%.1f, %.1f, %.1f) a %.1f m\n", p.x, p.y, p.z, glm::length(p - cam)); }
            for (int k = 0; k < nl; ++k) std::printf("    luz %d em (%.1f, %.1f, %.1f) r %.0f i %.0f\n", k, luzes[k].position.x, luzes[k].position.y, luzes[k].position.z, luzes[k].radius, luzes[k].intensity);
            std::printf("    poste dele em (%.1f, %.1f, %.1f), personagem em (%.1f, %.1f, %.1f)\n", E->mapLamps[li].x, E->mapLamps[li].y, E->mapLamps[li].z, alvo.x, alvo.y, alvo.z);
        }
        save(out, "poste.png");
        E->playing = false;
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Foto do mapa (SO_FOTO="x,y,z,yaw,pitch,dist;..."; HORA=17): fotos foto_<n>.png (tamanho: LARGURA/ALTURA)
    if (const char* lista = std::getenv("SO_FOTO")) {
        const char* proj = "app/src/main/assets/exemplos/5_policia_x_bandidos.json";
        if (!engine_import_project(e, lerProjeto(proj).dump().c_str())) { std::printf("  projeto não abriu\n"); ++g_fail; }
        engine_set_time_of_day(e, std::getenv("HORA") ? std::atof(std::getenv("HORA")) : 17.f);
        std::string l = lista;
        int n = 0;
        size_t a = 0;
        while (a < l.size()) {
            size_t b = l.find(';', a); if (b == std::string::npos) b = l.size();
            float v[6] = {0, 8, 20, 3.6f, 0.42f, 115};
            std::sscanf(l.substr(a, b - a).c_str(), "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
            a = b + 1;
            if (v[1] <= -1000.f) {  // y = -1000 - h: h metros acima do chão naquele ponto
                eng::Engine* E = reinterpret_cast<eng::Engine*>(e);
                glm::vec3 hit; eng::GameObject* o = nullptr; float fr = 1.f;
                const float h = -1000.f - v[1];
                if (E->physics.raycastIgnoring({v[0], 300.f, v[2]}, {v[0], -100.f, v[2]}, nullptr, hit, o, fr)) v[1] = hit.y + h;
            }
            engine_set_camera(e, v[0], v[1], v[2], v[3], v[4], v[5]);
            frames(e, 4);
            char fn[32]; std::snprintf(fn, sizeof fn, "foto_%d.png", n++);
            save(out, fn);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Escadarias de perto (SO_ESCADARIAS=1): fotos escadaria_<rota>_<n>.png em pontos de cada rota
    if (std::getenv("SO_ESCADARIAS")) {
        const char* proj = "app/src/main/assets/exemplos/5_policia_x_bandidos.json";
        if (!engine_import_project(e, lerProjeto(proj).dump().c_str())) { std::printf("  projeto não abriu\n"); ++g_fail; }
        engine_set_time_of_day(e, 11.f);
        const auto& rotas = eng::favelaRotas();
        for (size_t ri = 0; ri < rotas.size(); ++ri) {
            const auto& rt = rotas[ri];
            for (size_t k = 0; k + 1 < rt.size(); k += std::max<size_t>(1, rt.size() / 2)) {
                glm::vec2 a = rt[k], b = rt[k + 1], m = (a + b) * 0.5f, d = glm::normalize(b - a);
                glm::vec3 hit; eng::GameObject* obj = nullptr;
                float h = reinterpret_cast<eng::Engine*>(e)->physics.raycast({m.x, 80.f, m.y}, {m.x, -40.f, m.y}, hit, obj) ? hit.y : 0.f;
                engine_set_camera(e, m.x, h + 0.5f, m.y, std::atan2(-d.x, -d.y) + 0.5f, 0.32f, 7.f);
                frames(e, 3);
                char n[48]; std::snprintf(n, sizeof n, "escadaria_%zu_%zu.png", ri, k);
                save(out, n);
            }
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Céu ao longo do dia (SO_CEU=1): o mapa da partida de várias horas e com chuva (fotos ceu_<hora>.png, chuva_<hora>.png)
    if (std::getenv("SO_CEU")) {
        const char* proj = "app/src/main/assets/exemplos/5_policia_x_bandidos.json";
        if (!engine_import_project(e, lerProjeto(proj).dump().c_str())) { std::printf("  projeto não abriu\n"); ++g_fail; }
        engine_set_quality(e, 1);
        for (float h : {5.6f, 7.f, 12.f, 17.f, 17.8f, 18.3f, 19.f, 21.f, 1.f}) {
            engine_set_time_of_day(e, h);
            engine_set_camera(e, 0.f, 8.f, 20.f, 3.6f, 0.3f, 115.f);
            frames(e, 3);
            char n[32]; std::snprintf(n, sizeof n, "ceu_%04.1f.png", h);
            save(out, n);
        }
        engine_set_play(e, 1);
        eng::Engine* E = reinterpret_cast<eng::Engine*>(e);  // (o Engine da API é o eng::Engine)
        E->rainMode = 2;
        for (float h : {14.f, 21.f}) {
            engine_set_time_of_day(e, h);
            E->rain = E->rainTarget = 1.f;
            engine_set_camera(e, 0.f, 8.f, 20.f, 3.6f, 0.15f, 18.f);
            frames(e, 40);
            char n[32]; std::snprintf(n, sizeof n, "chuva_%04.1f.png", h);
            save(out, n);
        }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Movimento no chão plano: a mesma velocidade para frente, para o lado e para trás; pulo rápido (sobe e desce)
    if (std::getenv("SO_PULO")) {
        engine_new_scene(e);
        const int ch = engine_create_random_character(e, 7, 1);
        engine_set_play(e, 1);
        frames(e, 30);
        float p[3], r[3], sc[3];
        auto vel = [&](float x, float y, int corre) {
            engine_set_camera(e, 0.f, 1.f, 0.f, 0.f, 0.2f, 4.f);
            engine_player_input(e, x, y, corre);
            frames(e, 30);
            engine_get_transform(e, ch, p, r, sc);
            glm::vec2 a(p[0], p[2]);
            frames(e, 30);
            engine_get_transform(e, ch, p, r, sc);
            engine_player_input(e, 0.f, 0.f, 0);
            frames(e, 20);
            return glm::length(glm::vec2(p[0], p[2]) - a) * 2.f;  // m/s (30 quadros = 0,5 s)
        };
        const float vf = vel(0.f, 1.f, 1), vl = vel(1.f, 0.f, 1), vt = vel(0.f, -1.f, 1), vd = vel(0.7071f, 0.7071f, 1);
        std::printf("  correndo: frente %.2f · lado %.2f · trás %.2f · diagonal %.2f m/s\n", vf, vl, vt, vd);
        for (float v : {vl, vt, vd}) if (std::abs(v - vf) > 0.15f * vf) { std::printf("  [ERRO] velocidade diferente conforme a direção\n"); ++g_fail; break; }
        engine_get_transform(e, ch, p, r, sc);
        const float y0 = p[1];
        engine_player_jump(e);
        float topo = y0; int noAr = 0;
        for (int k = 0; k < 120; ++k) {
            frames(e, 1);
            engine_get_transform(e, ch, p, r, sc);
            topo = std::max(topo, p[1]);
            if (p[1] > y0 + 0.06f) noAr = k + 1;  // (parado, o boneco assenta uns 3 cm acima de onde estava)
            if (std::getenv("DEPURAR") && k % 6 == 0) std::printf("    %3d y=%.3f\n", k, p[1] - y0);
            if (std::getenv("FOTOS") && k % 5 == 0 && k <= 50) save(out, ("pulo_" + std::to_string(k) + ".png").c_str());
        }
        std::printf("  pulo: altura %.2f m · no ar %.2f s\n", topo - y0, noAr / 60.f);
        if (topo - y0 < 0.5f || topo - y0 > 1.f || noAr / 60.f > 0.75f) { std::printf("  [ERRO] pulo fora do esperado (0,5 a 1 m, até 0,75 s)\n"); ++g_fail; }
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    // Caminhada pelas escadarias principais: o boneco anda (e corre) por cada rota e o teste anota onde ele trava
    // (velocidade bem abaixo da pedida por vários quadros seguidos). SO_CAMINHADA=1
    if (std::getenv("SO_CAMINHADA")) {
        abrirPartida();
        // sozinho (sala online só comigo: sem robôs atirando, morrendo e renascendo no meio do caminho) e com a
        // imagem pequena (o teste anda muito; desenhar menos deixa ele bem mais rápido)
        jogo_rede_sala(e, 1, "eu", R"([{"id":"eu","nome":"Eu","time":1,"skin":0,"arma":"ak47"}])");
        engine_resize(e, 240, 135);
        jogo_escolhas(e, 1, 0, "ak47", "");
        engine_set_play(e, 1);
        frames(e, 10);
        const int ch = engine_player_id(e);
        int travadas = 0, quadros = 0;
        double perda = 0.0;
        const size_t nRotas = std::getenv("ROTA") ? eng::favelaRotas().size() : std::getenv("ROTAS") ? size_t(std::atoi(std::getenv("ROTAS"))) : eng::favelaRotas().size();
        const int soCorre = std::getenv("CORRE") ? std::atoi(std::getenv("CORRE")) : -1;    // 0 andando, 1 correndo
        const int soSentido = std::getenv("SENTIDO") ? std::atoi(std::getenv("SENTIDO")) : -1;  // 0 subindo, 1 descendo
        for (int corre = 0; corre < 2; ++corre)
        for (size_t ri = 0; ri < std::min(nRotas, eng::favelaRotas().size()); ++ri) {
            const auto& rt = eng::favelaRotas()[ri];
            if (soCorre >= 0 && corre != soCorre) continue;
            if (std::getenv("ROTA") && int(ri) != std::atoi(std::getenv("ROTA"))) continue;  // uma rota só
            for (int sentido = 0; sentido < 2; ++sentido) {
                if (soSentido >= 0 && sentido != soSentido) continue;
                std::vector<glm::vec2> pts(rt.begin(), rt.end());
                if (sentido) std::reverse(pts.begin(), pts.end());
                float p[3], r[3], sc[3];
                engine_get_transform(e, ch, p, r, sc);
                p[0] = pts[0].x; p[2] = pts[0].y; p[1] = 60.f;  // cai no começo da rota
                engine_set_transform(e, ch, p, r, sc);
                for (int k = 0; k < 60; ++k) frames(e, 1);
                size_t alvo = 1;
                glm::vec3 ant(p[0], p[1], p[2]);
                int lento = 0;
                const float pedida = corre ? 6.5f : 2.6f;
                for (int k = 0; k < 60 * 90 && alvo < pts.size(); ++k) {
                    engine_get_transform(e, ch, p, r, sc);
                    glm::vec2 pos(p[0], p[2]);
                    if (glm::length(pts[alvo] - pos) < 1.2f) { ++alvo; continue; }
                    glm::vec2 d = glm::normalize(pts[alvo] - pos);
                    engine_set_camera(e, p[0], p[1] + 1.f, p[2], 0.f, 0.3f, 4.f);
                    engine_player_input(e, d.x, -d.y, corre);
                    frames(e, 1);
                    engine_get_transform(e, ch, p, r, sc);
                    glm::vec3 agora(p[0], p[1], p[2]);
                    float v = glm::length(glm::vec2(agora.x - ant.x, agora.z - ant.z)) * 60.f;
                    ant = agora;
                    ++quadros;
                    perda += std::max(0.f, pedida - v) / pedida;
                    if (v < pedida * 0.4f) {
                        if (++lento == 6) {
                            ++travadas;
                            if (travadas <= 3) {  // foto de onde travou (de trás do boneco e de cima)
                                engine_set_camera(e, agora.x, agora.y + 1.f, agora.z, std::atan2(-d.x, -d.y), 0.35f, 4.f);
                                engine_set_first_person(e, 0); engine_resize(e, W, H); frames(e, 2);
                                char fn[64]; std::snprintf(fn, sizeof fn, "trava_%d.png", travadas); save(out, fn);
                                engine_resize(e, 240, 135);
                            }
                            if (travadas <= 25) std::printf("  trava: rota %zu %s %s em (%.1f, %.1f, %.1f) v=%.2f\n", ri, sentido ? "descendo" : "subindo",
                                                            corre ? "correndo" : "andando", agora.x, agora.y, agora.z, v);
                        }
                    } else lento = 0;
                }
                if (alvo < pts.size()) { std::printf("  [ERRO] rota %zu não chegou ao fim (parou no ponto %zu de %zu)\n", ri, alvo, pts.size()); ++g_fail; }
                engine_player_input(e, 0.f, 0.f, 0);
            }
        }
        std::printf("  travadas: %d · velocidade perdida em média: %.0f%% (%d quadros)\n", travadas, perda / std::max(1, quadros) * 100.0, quadros);
        engine_destroy(e);
        std::printf(g_fail ? "FALHOU\n" : "OK\n");
        return g_fail ? 1 : 0;
    }
    if (std::getenv("SO_ONLINE")) { online(); engine_destroy(e); std::printf(g_fail ? "FALHOU\n" : "OK\n"); return g_fail ? 1 : 0; }
    if (std::getenv("SO_JOGO")) { jogo(); engine_destroy(e); std::printf(g_fail ? "FALHOU\n" : "OK\n"); return g_fail ? 1 : 0; }
    // sem variável: os testes principais
    jogo();
    online();
    engine_destroy(e);
    std::printf(g_fail ? "FALHOU\n" : "OK\n");
    return g_fail ? 1 : 0;
}
