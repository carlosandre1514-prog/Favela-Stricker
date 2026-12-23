#!/usr/bin/env python3
"""Mapa do que brilha no escuro (<nome>_emi.jpg) de um personagem já preparado: os pixels de uma cor (padrão: vermelho
vivo, os olhos) que ficam numa parte do corpo (padrão: o rosto). O motor acha o <nome>_emi.jpg ao lado da pintura
(motor/engine/Project.cpp) e soma essa cor à luz: os olhos acendem à noite.

Só a cor não basta quando o personagem tem a mesma cor em outro lugar (as cordas e a faixa vermelhas do samurai): a
caixa diz onde procurar. Cada triângulo da malha com o centro dentro da caixa é desenhado no espaço da textura (UV);
fora desses pedaços da pintura nada brilha.

Uso: python3 tools/brilho_personagem.py <nome.bin> <pintura.jpg> <saida_emi.jpg> [--caixa x0 y0 z0 x1 y1 z1]
                                        [--matiz h0 h1] [--valor v] [--saturacao s] [--cor r g b] [--tam 512]
                                        [--forca 1.35]
  <nome.bin>   o personagem (FSP3, shaders/kit/personagens/meshy): pés no chão, frente para +Z, em metros
  <pintura>    a textura grande (<nome>_hd.jpg: o mesmo UV da normal)
  --caixa      onde procurar, em metros (padrão: o corpo todo)
  --matiz      faixa de matiz em graus (padrão 335 18: vermelho; passa do 360 para o 0)
  --valor      claridade mínima do pixel (0 a 1, padrão 0.30): o olho amarelo aceso (0.85) e não o dourado em volta
  --saturacao  quão viva a cor precisa ser (0 a 1, padrão 0.55): olho claro, quase branco no meio (o azul do Poseidon,
               o amarelo do Oni), pede menos
  --tam        lado da imagem de saída (padrão 512: o brilho é suave, não precisa de mais)
  --forca      quanto o brilho clareia a cor do próprio pixel (padrão 1.35)
  --cor        uma cor só para o brilho (0 a 255), no lugar da cor do pixel: olho pintado de rosa claro acende vermelho
"""
import struct
import sys

import numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage

VERT = np.dtype([('p', '<f4', 3), ('n', '<f4', 3), ('uv', '<f4', 2), ('t', '<f4', 4), ('b', '<u2', 4), ('w', '<f4', 4)])


def ler(arq):
    d = open(arq, 'rb').read()
    if d[:4] != b'FSP3':
        raise SystemExit(arq + ': não é um personagem (FSP3)')
    nv, ni = struct.unpack('<II', d[4:12])
    o = 12 + 37 * 12
    v = np.frombuffer(d, VERT, nv, o)
    i = np.frombuffer(d, '<u4', ni, o + nv * VERT.itemsize).reshape(-1, 3)
    return v, i


def pedacos_da_caixa(v, tri, caixa, larg, alt):
    """Máscara (alt x larg) dos pixels da textura cobertos pelos triângulos com o centro dentro da caixa."""
    centro = v['p'][tri].mean(1)
    dentro = np.all((centro >= caixa[:3]) & (centro <= caixa[3:]), axis=1)
    masc = np.zeros((alt, larg), bool)
    uv = v['uv'][tri[dentro]].astype(np.float64) * [larg, alt]  # (o UV do glTF: v = 0 na primeira linha da imagem)
    for a, b, c in uv:
        x0, y0 = np.floor(np.minimum(np.minimum(a, b), c)).astype(int) - 1
        x1, y1 = np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 1
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, larg - 1), min(y1, alt - 1)
        if x1 < x0 or y1 < y0:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xs + 0.5, ys + 0.5
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-12:
            continue
        l1 = ((b[1] - c[1]) * (px - c[0]) + (c[0] - b[0]) * (py - c[1])) / den
        l2 = ((c[1] - a[1]) * (px - c[0]) + (a[0] - c[0]) * (py - c[1])) / den
        l3 = 1 - l1 - l2
        m = (l1 >= -0.02) & (l2 >= -0.02) & (l3 >= -0.02)  # (um fio de folga: a beirada do pedaço também)
        masc[y0:y1 + 1, x0:x1 + 1] |= m
    return masc, int(dentro.sum())


def main():
    a = sys.argv[1:]
    if len(a) < 3:
        raise SystemExit(__doc__)
    arq_bin, arq_tex, saida = a[:3]

    def opc(nome, n, padrao):
        return [float(x) for x in a[a.index(nome) + 1:a.index(nome) + 1 + n]] if nome in a else padrao

    v, tri = ler(arq_bin)
    caixa = np.array(opc('--caixa', 6, [-9, -9, -9, 9, 9, 9]), np.float32)
    h0, h1 = opc('--matiz', 2, [335, 18])
    tam = int(opc('--tam', 1, [512])[0])
    forca = opc('--forca', 1, [1.35])[0]
    cor_fixa = opc('--cor', 3, None)
    vmin = opc('--valor', 1, [0.30])[0]
    smin = opc('--saturacao', 1, [0.55])[0]
    im = Image.open(arq_tex).convert('RGB')
    larg, alt = im.size
    regiao, n = pedacos_da_caixa(v, tri, caixa, larg, alt)
    # mais uns pixels em volta de cada pedaço (a margem que a pintura tem fora do UV): de longe, nos mipmaps, a beirada do
    # olho não escurece
    regiao = ndimage.binary_dilation(regiao, iterations=max(1, larg // 512))
    hsv = np.asarray(im.convert('HSV')).astype(np.float32)
    h, s, val = hsv[..., 0] * 360 / 255, hsv[..., 1] / 255, hsv[..., 2] / 255
    cor = ((h >= h0) | (h <= h1)) if h0 > h1 else ((h >= h0) & (h <= h1))
    acende = cor & (s > smin) & (val > vmin) & regiao
    rot, k = ndimage.label(acende)  # sem pontinhos soltos (ruído da pintura)
    if k:
        tam_pedaco = ndimage.sum(acende, rot, range(1, k + 1))
        acende = np.isin(rot, [i + 1 for i, t in enumerate(tam_pedaco) if t >= 20])
    suave = np.asarray(Image.fromarray((acende * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.0))) / 255.0
    rgb = np.asarray(im).astype(np.float32) / 255
    if cor_fixa:
        rgb = np.broadcast_to(np.array(cor_fixa, np.float32) / 255, rgb.shape)
    brilho = np.clip(rgb * forca, 0, 1) * suave[..., None]
    Image.fromarray((brilho * 255).astype(np.uint8)).resize((tam, tam), Image.BOX).save(saida, quality=92)
    print(f'{saida}: {n} triângulos na caixa, {int(regiao.sum())} pixels da pintura na região, '
          f'{int(acende.sum())} acendem ({100 * acende.mean():.3f}% da pintura)')


if __name__ == '__main__':
    main()
