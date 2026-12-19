# Peças do mapa da favela

Peças em `pecas/`: GLB em metros, base no chão (pivô em baixo, no centro), textura 512 px.

| Peça | Origem | Triângulos |
|---|---|---|
| casa1, casa2 (tijolo) | Meshy (texto → 3D) | 1.500 |
| casa3, casa4, casa5, loja (reboco pintável) | Meshy | 1.480–1.500 |
| escada (reta), caixa_agua, poste, moto | Meshy | 480–500 |
| escada_L, escada_U, escada_Z | `escadas.py` (módulos: lance de meio andar + patamar) | 484–1.728 |

- `otimizar.py entrada.glb saida.glb altura_m` — deixa o GLB da Meshy em metros, com a base no chão e textura 512.
  Com `TEX=outra.png` troca a textura (pra gravar uma casa já pintada).
- `pintar.py textura.png saida.png RRGGBB` — pinta só o reboco branco (mantém sombra e sujeira). Cores usadas:
  rosa e98fae, azul 7eb6e6, verde 8fcf8a, amarelo f3d36a, salmão f19c72, lilás b79be0 (e o branco original).
- `escadas.py [pasta]` — refaz as escadas L, U e Z. Andar = 3 m; cada lance sobe meio andar (8 degraus de 18,75 × 28 cm).
  Também grava `<peça>.colisao.json` com as caixas de colisão (x0, y0, z0, x1, y1, z1) dos degraus e patamares.
- `info.py arquivo.glb` — mostra triângulos, tamanho e texturas.
- `casas_jogo.py` — junta as casas (casa1–casa5 e loja) para o jogo: grava `shaders/kit/mapa/casas.bin` (malha de
  cada casa com UV no atlas), o atlas `shaders/materials/casas_alb.jpg` e a máscara do reboco `casas_mask.jpg` (o jogo
  pinta o reboco com a cor da casa). Recorta a porta da frente do térreo de cada casa (tabela `PORTAS`: vão medido na
  foto de frente e o z da parede) e grava o vão, as paredes de dentro e o degrau da frente; o jogo monta o cômodo do
  térreo, o batente e a porta que abre quando alguém chega perto ou leva tiro. Rodar de novo quando trocar uma casa.
