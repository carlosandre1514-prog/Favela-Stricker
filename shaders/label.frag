#version 320 es
// Rótulo: a textura já vem pré-multiplicada (texto com contorno); uAlpha some com a distância
uniform sampler2D uTex;
uniform float uAlpha;
in vec2 vUv;
out vec4 oColor;
void main() { oColor = texture(uTex, vUv) * uAlpha; }
