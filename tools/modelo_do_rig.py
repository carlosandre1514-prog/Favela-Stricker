#!/usr/bin/env python3
"""Monta, a partir do .glb com rig que a API de rigging do Meshy entrega, o .glb de entrada do
tools/preparar_personagem_rig.py (o mesmo formato do tools/converter_meshy.cpp: uma malha com posição, normal, UV,
tangente e índices, e as texturas cor / normal / ORM embutidas).

Serve para personagens gerados já leves no Meshy (~30 mil triângulos, multi-image-to-3d com pose A): a malha é a
mesma do rig (vértice por vértice), sem simplificar nem refazer o UV. O Meshy entrega só a cor (sem PBR): o normal
map sai liso e o ORM tem rugosidade 0,8 e metal 0, menos nas partes douradas (corrente, relógio), que ficam de metal
polido.

Uso: python3 tools/modelo_do_rig.py <rig.glb> <saida.glb> [--tam 1024]
Depois: python3 tools/preparar_personagem_rig.py <saida.glb> <rig.glb> shaders/kit/personagens/meshy <nome>
"""
import io
import json
import struct
import sys

import numpy as np
from PIL import Image


def ler(p):
    d = open(p, 'rb').read()
    n = struct.unpack('<I', d[12:16])[0]
    js = json.loads(d[20:20 + n])
    off = 20 + n + 8
    tipos = {5126: np.float32, 5121: np.uint8, 5123: np.uint16, 5125: np.uint32}
    larg = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

    def acc(i):
        a = js['accessors'][i]
        bv = js['bufferViews'][a['bufferView']]
        o = off + bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        c = larg[a['type']]
        return np.frombuffer(d, dtype=tipos[a['componentType']], count=a['count'] * c, offset=o).reshape(-1, c).copy()

    pr = js['meshes'][0]['primitives'][0]
    at = pr['attributes']
    im = js['images'][js['textures'][js['materials'][pr['material']]['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]
    bv = js['bufferViews'][im['bufferView']]
    o = off + bv.get('byteOffset', 0)
    cor = Image.open(io.BytesIO(d[o:o + bv['byteLength']])).convert('RGB')
    return (acc(at['POSITION']).astype(np.float32), acc(at['NORMAL']).astype(np.float32), acc(at['TEXCOORD_0']).astype(np.float32),
            acc(at['TANGENT']).astype(np.float32), acc(pr['indices']).ravel().astype(np.uint32), cor)


def orm_de(cor):
    """ORM do glTF (R oclusão, G rugosidade, B metal): dourado = metal polido; o resto, pano/pele foscos."""
    a = np.asarray(cor.convert('HSV')).astype(np.float32)
    h, s, v = a[..., 0] * 360 / 255, a[..., 1] / 255, a[..., 2] / 255
    ouro = (h > 28) & (h < 58) & (s > 0.35) & (v > 0.45)
    o = np.full(a.shape[:2], 255, np.uint8)
    r = np.where(ouro, 0.32, 0.8) * 255
    m = np.where(ouro, 0.95, 0.0) * 255
    return Image.fromarray(np.stack([o, r.astype(np.uint8), m.astype(np.uint8)], -1)), float(ouro.mean())


def jpg(im):
    b = io.BytesIO()
    im.save(b, 'JPEG', quality=90)
    return b.getvalue()


def main():
    rig, saida = sys.argv[1:3]
    tam = int(sys.argv[sys.argv.index('--tam') + 1]) if '--tam' in sys.argv else 1024
    P, N, U, T, I, cor = ler(rig)
    cor = cor.resize((tam, tam), Image.LANCZOS)
    orm, frac = orm_de(cor)
    normal = Image.new('RGB', (tam, tam), (128, 128, 255))
    blobs = [P.tobytes(), N.tobytes(), U.tobytes(), T.tobytes(), I.tobytes(), jpg(cor), jpg(normal), jpg(orm)]
    views, buf = [], b''
    for bl in blobs:
        views.append({'buffer': 0, 'byteOffset': len(buf), 'byteLength': len(bl)})
        buf += bl + b'\0' * ((4 - len(bl) % 4) % 4)
    acc = [
        {'bufferView': 0, 'componentType': 5126, 'count': len(P), 'type': 'VEC3', 'min': P.min(0).tolist(), 'max': P.max(0).tolist()},
        {'bufferView': 1, 'componentType': 5126, 'count': len(N), 'type': 'VEC3'},
        {'bufferView': 2, 'componentType': 5126, 'count': len(U), 'type': 'VEC2'},
        {'bufferView': 3, 'componentType': 5126, 'count': len(T), 'type': 'VEC4'},
        {'bufferView': 4, 'componentType': 5125, 'count': len(I), 'type': 'SCALAR'},
    ]
    js = {'asset': {'version': '2.0', 'generator': 'modelo_do_rig.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
          'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2, 'TANGENT': 3}, 'indices': 4, 'material': 0}]}],
          'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicRoughnessTexture': {'index': 2}},
                         'normalTexture': {'index': 1}, 'occlusionTexture': {'index': 2}}],
          'textures': [{'source': 0}, {'source': 1}, {'source': 2}],
          'images': [{'bufferView': 5, 'mimeType': 'image/jpeg'}, {'bufferView': 6, 'mimeType': 'image/jpeg'}, {'bufferView': 7, 'mimeType': 'image/jpeg'}],
          'accessors': acc, 'bufferViews': views, 'buffers': [{'byteLength': len(buf)}]}
    j = json.dumps(js).encode()
    j += b' ' * ((4 - len(j) % 4) % 4)
    with open(saida, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(buf)))
        f.write(struct.pack('<II', len(j), 0x4E4F534A) + j)
        f.write(struct.pack('<II', len(buf), 0x004E4942) + buf)
    print(f'{saida}: {len(P)} vértices, {len(I) // 3} triângulos, textura {tam}px, {100 * frac:.1f}% dourado')


if __name__ == '__main__':
    main()
