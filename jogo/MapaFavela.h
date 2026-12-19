#pragma once
// Favela Stricker — o mapa da Favela (gerador cadastrado no motor com o nome "favela")
#include <vector>
#include <glm/glm.hpp>

namespace eng {
struct Engine;
void registrarMapaFavela();
// Escadarias principais (rotas amarelas do mapa): pontos (x, z) de cada uma
const std::vector<std::vector<glm::vec2>>& favelaRotas();
// Caminhos da favela para os robôs (escadarias, patamares, rua em volta); `extra` (bases) entram ligados ao mais perto
// Casas com escada externa em Z (para os testes): posição do lote no chão do térreo, giro, largura, fundo e andares
struct CasaEscadaZ { glm::vec3 pos; float yaw, w, d; int andares; };
const std::vector<CasaEscadaZ>& favelaEscadasZ();
// porta da frente das casas (térreo com cômodo): x do meio e largura do vão, z da parede da frente, fundo do cômodo,
// altura do piso de dentro e z da frente do lote, em coordenadas da casa (pos/yaw)
struct CasaPorta { glm::vec3 pos; float yaw, x, w, zw, fundo, piso, zLote; };
const std::vector<CasaPorta>& favelaPortas();
void favelaNavGraph(Engine* e, std::vector<glm::vec3>& nodes, std::vector<std::vector<int>>& adj, const std::vector<glm::vec3>& extra);
}  // namespace eng
