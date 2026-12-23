#version 320 es
// Rótulo (nome em cima da cabeça dos colegas): retângulo na tela, sem atributos (os 4 cantos saem do gl_VertexID)
uniform vec4 uRect;  // x0, y0, x1, y1 em coordenadas da tela (-1..1)
out vec2 vUv;
void main() {
    vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vUv = vec2(c.x, 1.0 - c.y);  // (a 1ª linha da imagem é o topo do texto)
    gl_Position = vec4(mix(uRect.xy, uRect.zw, c), 0.0, 1.0);
}
