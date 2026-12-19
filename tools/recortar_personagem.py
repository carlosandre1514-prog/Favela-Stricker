#!/usr/bin/env python3
"""Tira um pedaço solto da malha de um personagem já preparado (shaders/kit/personagens/meshy/<nome>*.bin).

A Meshy às vezes gera um retalho espetado para fora do corpo (no Rei Sombrio, um pano/cordão saindo da barriga
para a frente, que parecia uma manga saindo de dentro do personagem). Todo triângulo com um vértice dentro da
caixa some; os vértices que sobram sem triângulo também saem. A caixa é em metros, no espaço do .bin
(pés no chão, frente para +Z, x positivo = esquerda do personagem).

Uso: python3 tools/recortar_personagem.py x0 y0 z0 x1 y1 z1 <arquivo.bin> [<arquivo.bin> ...]
Ex.: python3 tools/recortar_personagem.py -0.2 0.65 0.125 -0.06 1.12 0.6 shaders/kit/personagens/meshy/rei_sombrio*.bin
"""
import struct
import sys

import numpy as np

VERT = np.dtype([('p', '<f4', 3), ('n', '<f4', 3), ('uv', '<f4', 2), ('t', '<f4', 4), ('b', '<u2', 4), ('w', '<f4', 4)])


def recortar(arq, cx):
    d = open(arq, 'rb').read()
    if d[:4] != b'FSP3':
        raise SystemExit(arq + ': não é um personagem (FSP3)')
    nv, ni = struct.unpack('<II', d[4:12])
    o = 12 + 37 * 12
    juntas = d[12:o]
    V = np.frombuffer(d, VERT, nv, o)
    I = np.frombuffer(d, '<u4', ni, o + nv * VERT.itemsize).reshape(-1, 3)
    P = V['p']
    dentro = np.all((P > cx[:3]) & (P < cx[3:]), axis=1)
    fica = ~dentro[I].any(axis=1)
    I = I[fica]
    usados = np.unique(I)
    novo = np.full(nv, -1, np.int64)
    novo[usados] = np.arange(len(usados))
    V2 = V[usados]
    I2 = novo[I].astype('<u4')
    open(arq, 'wb').write(b'FSP3' + struct.pack('<II', len(V2), I2.size) + juntas + V2.tobytes() + I2.tobytes())
    print(f'{arq}: -{int((~fica).sum())} triângulos, -{nv - len(V2)} vértices')


def main():
    if len(sys.argv) < 8:
        raise SystemExit(__doc__)
    cx = np.array([float(x) for x in sys.argv[1:7]], np.float32)
    for arq in sys.argv[7:]:
        recortar(arq, cx)


if __name__ == '__main__':
    main()
