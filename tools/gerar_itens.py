#!/usr/bin/env python3
"""Modelos 3D dos itens da partida, feitos por código (sem Meshy): a caixa de munição e o kit médico.

Uso: python3 tools/gerar_itens.py <pasta>   (shaders/kit/itens)
Saída (em metros, Y para cima, base em y = 0):
  caixa_municao.glb      lata de munição militar verde-oliva: tampa com borda, alça dobrada, trava na ponta e o
                         letreiro amarelo pintado nos dois lados ("7.62 MM", "MUNIÇÃO", lote)
  kit_medico_base.glb    kit médico vermelho (a parte de baixo, com a alça e os fechos na frente)
  kit_medico_tampa.glb   a tampa, com a origem na dobradiça (gira em X para abrir) e a cruz branca
  kit_injetor.glb        o injetor de adrenalina que sai do kit na mão direita (eixo +Z, a agulha na ponta +Z)
Cada um tem a sua textura (JPEG dentro do .glb): pintura com desgaste, arranhões e as letras.
"""
import io
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONTE = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'


# ---------------------------------------------------------------- malha
class Malha:
    def __init__(self):
        self.p, self.n, self.uv, self.i = [], [], [], []

    def tri(self, a, b, c):
        self.i += [a, b, c]

    def v(self, p, n, uv):
        self.p.append(p)
        self.n.append(n)
        self.uv.append(uv)
        return len(self.p) - 1

    def quad(self, ps, n, uvs):
        k = [self.v(p, n, uv) for p, uv in zip(ps, uvs)]
        self.tri(k[0], k[1], k[2])
        self.tri(k[0], k[2], k[3])

    def juntar(self, o):
        base = len(self.p)
        self.p += o.p
        self.n += o.n
        self.uv += o.uv
        self.i += [x + base for x in o.i]


def contorno(L, W, r, seg):
    """Retângulo de cantos redondos (no plano XZ), no sentido anti-horário visto de cima. Devolve pontos e normais."""
    pts, nrm = [], []
    cantos = [(L / 2 - r, W / 2 - r, 0.0), (-L / 2 + r, W / 2 - r, 0.5 * math.pi),
              (-L / 2 + r, -W / 2 + r, math.pi), (L / 2 - r, -W / 2 + r, 1.5 * math.pi)]
    for q, (cx, cz, a0) in enumerate(cantos):
        for k in range(seg + 1):
            a = a0 + 0.5 * math.pi * k / seg
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
            nrm.append((math.cos(a), math.sin(a)))
        if q == 0:  # meio da frente (é onde a volta da textura começa: as letras ficam inteiras no meio da face)
            pts.append((0.0, W / 2)); nrm.append((0.0, 1.0))
        elif q == 2:  # meio de trás
            pts.append((0.0, -W / 2)); nrm.append((0.0, -1.0))
    return pts, nrm


def caixa_redonda(L, W, y0, y1, r, seg, faixa_lado, faixa_topo, faixa_fundo=None, chanfro=0.0):
    """Caixa de cantos redondos. faixa_lado: (u0, v0, u1, v1) da textura para a volta dos lados (u ao longo do
    contorno, começando no meio da face da frente +Z); faixa_topo: retângulo da textura para o topo (projeção)."""
    m = Malha()
    pts, nrm = contorno(L, W, r, seg)
    # começa no meio da frente (+Z): gira a lista para o ponto mais perto de (0, +W/2)
    ini = min(range(len(pts)), key=lambda k: (pts[k][0]) ** 2 + (pts[k][1] - W / 2) ** 2)
    pts = pts[ini:] + pts[:ini] + [pts[ini]]
    nrm = nrm[ini:] + nrm[:ini] + [nrm[ini]]
    dist = [0.0]
    for k in range(1, len(pts)):
        dist.append(dist[-1] + math.dist(pts[k], pts[k - 1]))
    P = dist[-1]
    u0, v0, u1, v1 = faixa_lado
    ya, yb = y0 + chanfro, y1 - chanfro
    for k in range(len(pts) - 1):
        for j in (k,):
            (xa, za), (xb, zb) = pts[j], pts[j + 1]
            na, nb = nrm[j], nrm[j + 1]
            # (u ao contrário do contorno: o contorno anda da direita para a esquerda olhando a frente; assim as letras
            # não ficam espelhadas)
            ua, ub = u1 - (u1 - u0) * dist[j] / P, u1 - (u1 - u0) * dist[j + 1] / P
            a = m.v((xa, ya, za), (na[0], 0, na[1]), (ua, v1))
            b = m.v((xb, ya, zb), (nb[0], 0, nb[1]), (ub, v1))
            c = m.v((xb, yb, zb), (nb[0], 0, nb[1]), (ub, v0))
            d = m.v((xa, yb, za), (na[0], 0, na[1]), (ua, v0))
            m.tri(a, c, b)  # (o contorno anda no sentido horário visto de cima: assim a face olha para fora)
            m.tri(a, d, c)
    # chanfro (borda inclinada em cima e embaixo): fica com a cor do lado
    if chanfro > 0:
        for (yi, yo, s) in ((yb, y1, 1), (ya, y0, -1)):
            for k in range(len(pts) - 1):
                (xa, za), (xb, zb) = pts[k], pts[k + 1]
                na, nb = nrm[k], nrm[k + 1]
                fa = (r - chanfro) / r if r > 0 else 1
                xa2, za2 = xa - na[0] * chanfro, za - na[1] * chanfro
                xb2, zb2 = xb - nb[0] * chanfro, zb - nb[1] * chanfro
                ua, ub = u1 - (u1 - u0) * dist[k] / P, u1 - (u1 - u0) * dist[k + 1] / P
                nn = lambda n: (n[0] * 0.7071, 0.7071 * s, n[1] * 0.7071)
                vv = v0 if s > 0 else v1
                a = m.v((xa, yi, za), nn(na), (ua, vv))
                b = m.v((xb, yi, zb), nn(nb), (ub, vv))
                c = m.v((xb2, yo, zb2), nn(nb), (ub, vv))
                d = m.v((xa2, yo, za2), nn(na), (ua, vv))
                if s > 0:
                    m.tri(a, c, b); m.tri(a, d, c)
                else:
                    m.tri(a, b, c); m.tri(a, c, d)
    # topo e fundo (leque a partir do centro), com o recuo do chanfro
    for (y, s, faixa) in ((y1, 1, faixa_topo), (y0, -1, faixa_fundo or faixa_topo)):
        tu0, tv0, tu1, tv1 = faixa
        c0 = m.v((0, y, 0), (0, s, 0), ((tu0 + tu1) / 2, (tv0 + tv1) / 2))
        anel = []
        for (x, z), n in zip(pts[:-1], nrm[:-1]):
            x2, z2 = x - n[0] * chanfro, z - n[1] * chanfro
            uu = tu0 + (tu1 - tu0) * (x2 / L + 0.5)
            vv = tv0 + (tv1 - tv0) * (0.5 - z2 / W) if s > 0 else tv0 + (tv1 - tv0) * (0.5 + z2 / W)
            anel.append(m.v((x2, y, z2), (0, s, 0), (uu, vv)))
        for k in range(len(anel)):
            a, b = anel[k], anel[(k + 1) % len(anel)]
            if s > 0:
                m.tri(c0, b, a)
            else:
                m.tri(c0, a, b)
    return m


def caixa(cx, cy, cz, sx, sy, sz, uv=(0, 0, 1, 1)):
    m = Malha()
    x0, x1, y0, y1, z0, z1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2, cz - sz / 2, cz + sz / 2
    u0, v0, u1, v1 = uv
    q = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
    m.quad([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1), q)
    m.quad([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1), q)
    m.quad([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0), q)
    m.quad([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0), q)
    m.quad([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0), q)
    m.quad([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0), q)
    return m


def tubo(pontos, raio, seg=10, uv=(0, 0, 1, 1)):
    """Barra redonda passando pelos pontos (alça)."""
    m = Malha()
    pontos = [np.array(p, dtype=float) for p in pontos]
    anel_ant = None
    for k, p in enumerate(pontos):
        if k == 0:
            d = pontos[1] - pontos[0]
        elif k == len(pontos) - 1:
            d = pontos[-1] - pontos[-2]
        else:
            d = (pontos[k + 1] - pontos[k]) / np.linalg.norm(pontos[k + 1] - pontos[k]) + (pontos[k] - pontos[k - 1]) / np.linalg.norm(pontos[k] - pontos[k - 1])
        d /= np.linalg.norm(d)
        a = np.array([0, 1, 0.0]) if abs(d[1]) < 0.9 else np.array([1, 0, 0.0])
        e1 = np.cross(d, a); e1 /= np.linalg.norm(e1)
        e2 = np.cross(d, e1)
        anel = []
        for j in range(seg + 1):
            t = 2 * math.pi * j / seg
            n = math.cos(t) * e1 + math.sin(t) * e2
            anel.append(m.v(tuple(p + raio * n), tuple(n), (uv[0] + (uv[2] - uv[0]) * j / seg, uv[1] + (uv[3] - uv[1]) * k / max(1, len(pontos) - 1))))
        if anel_ant:
            for j in range(seg):
                m.tri(anel_ant[j], anel[j + 1], anel[j])
                m.tri(anel_ant[j], anel_ant[j + 1], anel[j + 1])
        anel_ant = anel
    return m


def disco(c, n, raio, seg=12, uv=(0.5, 0.5)):
    """Tampa redonda (fecha a ponta de um tubo)."""
    m = Malha()
    c, n = np.array(c, dtype=float), np.array(n, dtype=float)
    n /= np.linalg.norm(n)
    a = np.array([0, 1, 0.0]) if abs(n[1]) < 0.9 else np.array([1, 0, 0.0])
    e1 = np.cross(n, a); e1 /= np.linalg.norm(e1)
    e2 = np.cross(n, e1)
    c0 = m.v(tuple(c), tuple(n), uv)
    anel = [m.v(tuple(c + raio * (math.cos(2 * math.pi * j / seg) * e1 + math.sin(2 * math.pi * j / seg) * e2)), tuple(n), uv) for j in range(seg)]
    for j in range(seg):
        m.tri(c0, anel[j], anel[(j + 1) % seg])
    return m


# ---------------------------------------------------------------- texturas
def ruido(w, h, escala, rng):
    base = rng.random((max(2, h // escala), max(2, w // escala)))
    im = Image.fromarray((base * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    return np.asarray(im, dtype=np.float32) / 255.0


def textura_lata(rng):
    W, H = 1024, 512
    # verde-oliva militar, com manchas da tinta, sujeira embaixo e arranhões mostrando o metal
    cor = np.array([74, 83, 44], dtype=np.float32)
    n = 0.55 * ruido(W, H, 64, rng) + 0.3 * ruido(W, H, 16, rng) + 0.15 * ruido(W, H, 4, rng)
    img = cor[None, None, :] * (0.82 + 0.36 * n[..., None])
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    # faixa dos lados (v 0..0.5 da textura = metade de cima): o letreiro nas duas faces compridas
    # a volta começa no meio da frente: frente = u 0..0.25 e 0.75..1 (as duas metades), trás = u ~0.25..0.75
    fonte_g = ImageFont.truetype(FONTE, 64)
    fonte_p = ImageFont.truetype(FONTE, 26)
    amarelo = (222, 190, 62)

    def letreiro(cx):
        d.text((cx, 70), '7.62 MM', font=fonte_g, fill=amarelo, anchor='mm')
        d.text((cx, 128), 'MUNIÇÃO · 420 CART.', font=fonte_p, fill=amarelo, anchor='mm')
        d.text((cx, 162), 'LOTE FS-86-04', font=fonte_p, fill=amarelo, anchor='mm')
        d.rectangle([cx - 150, 190, cx + 150, 200], fill=amarelo)
    # perímetro: frente (L) | canto | lado (W) | canto | trás (L) | canto | lado | canto; L = 0.30, W = 0.15
    L, Wd, r = 0.30, 0.15, 0.012
    P = 2 * (L - 2 * r) + 2 * (Wd - 2 * r) + 2 * math.pi * r
    meio_tras = ((L - 2 * r) / 2 + 0.5 * math.pi * r + (Wd - 2 * r) + 0.5 * math.pi * r + (L - 2 * r) / 2) / P
    # frente: está dividida (meio da frente em u = 0 e u = 1): desenha nas duas pontas, em imagens separadas
    tmp = Image.new('RGBA', (W, 256), (0, 0, 0, 0))
    dt = ImageDraw.Draw(tmp)
    for cx in (0, W):
        dt.text((cx, 70), '7.62 MM', font=fonte_g, fill=amarelo + (255,), anchor='mm')
        dt.text((cx, 128), 'MUNIÇÃO · 420 CART.', font=fonte_p, fill=amarelo + (255,), anchor='mm')
        dt.text((cx, 162), 'LOTE FS-86-04', font=fonte_p, fill=amarelo + (255,), anchor='mm')
        dt.rectangle([cx - 150, 190, cx + 150, 200], fill=amarelo + (255,))
    im.paste(tmp, (0, 0), tmp)
    letreiro(meio_tras * W)
    # tinta do letreiro gasta (pedaços faltando)
    arr = np.asarray(im, dtype=np.float32)
    falha = ruido(W, H, 6, rng) > 0.72
    base = cor[None, None, :] * (0.82 + 0.36 * n[..., None])
    amarelos = (arr[..., 0] > 150) & (arr[..., 2] < 120)
    arr[amarelos & falha] = base[amarelos & falha]
    # arranhões e lascas (metal claro) e a sujeira de baixo dos lados
    im = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    for _ in range(90):
        x, y = rng.uniform(0, W), rng.uniform(0, H)
        a, c = rng.uniform(0, math.pi), rng.uniform(6, 40)
        d.line([(x, y), (x + c * math.cos(a), y + c * math.sin(a))], fill=(128, 126, 112), width=int(rng.integers(1, 3)))
    for _ in range(40):
        x, y, r2 = rng.uniform(0, W), rng.uniform(0, H), rng.uniform(1.5, 5)
        d.ellipse([x - r2, y - r2, x + r2, y + r2], fill=(105, 100, 88))
    arr = np.asarray(im, dtype=np.float32)
    vv = np.linspace(0, 1, 256)[:, None]
    arr[:256] *= (1 - 0.28 * np.clip((vv - 0.75) / 0.25, 0, 1))[..., None]  # embaixo dos lados: mais escuro
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).filter(ImageFilter.SMOOTH)


def textura_kit(rng):
    W, H = 1024, 512
    cor = np.array([196, 32, 36], dtype=np.float32)  # plástico vermelho
    n = 0.6 * ruido(W, H, 48, rng) + 0.4 * ruido(W, H, 8, rng)
    arr = cor[None, None, :] * (0.88 + 0.2 * n[..., None])
    im = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    branco = (246, 246, 242)
    # topo da tampa (retângulo de baixo à esquerda: u 0..0.5, v 0.5..1): cruz branca grande
    cx, cy, s = 256, 384, 62
    d.rounded_rectangle([cx - s * 0.36, cy - s, cx + s * 0.36, cy + s], radius=6, fill=branco)
    d.rounded_rectangle([cx - s, cy - s * 0.36, cx + s, cy + s * 0.36], radius=6, fill=branco)
    # frente da base (faixa dos lados, v 0..0.5; meio da frente em u = 0 / 1): "KIT MÉDICO" e a cruz pequena
    fonte = ImageFont.truetype(FONTE, 40)
    tmp = Image.new('RGBA', (W, 256), (0, 0, 0, 0))
    dt = ImageDraw.Draw(tmp)
    for x in (0, W):
        dt.text((x, 140), 'KIT MÉDICO', font=fonte, fill=branco + (255,), anchor='mm')
    im.paste(tmp, (0, 0), tmp)
    # faixa clara dos lados (borda de cima), arranhões leves
    d.rectangle([0, 40, W, 52], fill=(222, 70, 70))
    # forro da tampa (por dentro): espuma cinza (v 0.45..0.5)
    d.rectangle([0, 231, W, 256], fill=(190, 192, 196))
    # dentro da base (u 0.5..1, v 0.5..1): bandeja branca com divisórias, ataduras, gazes, a tesoura e o encaixe do
    # injetor (o injetor é de verdade, em 3D: fica deitado no encaixe até a mão pegar). Desenhada como quem segura a
    # maleta vê (em cima = longe) e virada de cabeça para baixo na textura (o topo da base mapeia v ao contrário)
    x0, y0 = 512, 256
    bj = Image.new('RGB', (512, 256), (232, 233, 236))
    db = ImageDraw.Draw(bj)
    linha = (170, 172, 178)
    db.rectangle([10, 10, 502, 246], outline=linha, width=6)
    db.line([(250, 14), (250, 242)], fill=linha, width=6)
    db.line([(254, 128), (498, 128)], fill=linha, width=6)
    for cx2, cy2 in ((72, 70), (182, 70)):  # ataduras (rolos vistos de cima, com sombra)
        db.ellipse([cx2 - 50, cy2 - 50, cx2 + 50, cy2 + 50], fill=(150, 150, 156))
        db.ellipse([cx2 - 46, cy2 - 48, cx2 + 46, cy2 + 44], fill=(248, 246, 238))
        db.ellipse([cx2 - 14, cy2 - 15, cx2 + 14, cy2 + 13], fill=(205, 200, 190))
    for k in range(3):  # gazes embaladas
        db.rounded_rectangle([24 + k * 74, 148, 86 + k * 74, 228], radius=6, fill=(214, 226, 240), outline=(150, 160, 175), width=3)
        db.text((55 + k * 74, 188), '+', font=ImageFont.truetype(FONTE, 34), fill=(200, 40, 44), anchor='mm')
    # tesoura (longe, à direita)
    db.line([(330, 30), (470, 95)], fill=(120, 124, 130), width=8)
    db.line([(330, 95), (470, 30)], fill=(120, 124, 130), width=8)
    db.ellipse([300, 18, 342, 52], outline=(30, 30, 34), width=7)
    db.ellipse([300, 74, 342, 108], outline=(30, 30, 34), width=7)
    # encaixe do injetor (perto, à direita): rebaixo cinza com sombra
    db.rounded_rectangle([262, 168, 500, 216], radius=22, fill=(150, 152, 158))
    db.rounded_rectangle([266, 174, 496, 214], radius=20, fill=(186, 188, 194))
    db.text((381, 234), 'ADRENALINA', font=ImageFont.truetype(FONTE, 13), fill=(120, 60, 20), anchor='mm')
    im.paste(bj.transpose(Image.FLIP_TOP_BOTTOM), (x0, y0))
    for _ in range(50):
        x, y = rng.uniform(0, W), rng.uniform(0, H)
        a, c = rng.uniform(0, math.pi), rng.uniform(5, 25)
        d.line([(x, y), (x + c * math.cos(a), y + c * math.sin(a))], fill=(220, 90, 90), width=1)
    return im.filter(ImageFilter.SMOOTH)


def textura_injetor():
    """Corpo laranja com a etiqueta branca (o texto corre ao longo do injetor: v da textura = comprimento)."""
    W, H = 256, 256
    im = Image.new('RGB', (W, H), (236, 118, 28))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 70, W, 190], fill=(246, 246, 240))
    tx = Image.new('RGBA', (120, 60), (0, 0, 0, 0))
    ImageDraw.Draw(tx).text((60, 30), 'ADRENALINA', font=ImageFont.truetype(FONTE, 15), fill=(30, 30, 30, 255), anchor='mm')
    tx = tx.rotate(90, expand=True)
    for x in (40, 168):
        im.paste(tx, (x - tx.width // 2, 130 - tx.height // 2), tx)
    d.rectangle([0, 200, W, 214], fill=(200, 40, 40))
    return im


def injetor():
    """Caneta de 13 cm: corpo laranja, tampa preta atrás (-Z) e a ponta cinza com a agulha curta na frente (+Z)."""
    corpo = tubo([(0, 0, -0.045), (0, 0, 0.05)], 0.0115, 14, uv=(0, 0, 1, 1))
    tampa = tubo([(0, 0, -0.068), (0, 0, -0.045)], 0.0122, 14, uv=(0, 0, 1, 1))
    tampa.juntar(disco((0, 0, -0.068), (0, 0, -1), 0.0122, 14))
    ponta = tubo([(0, 0, 0.05), (0, 0, 0.058), (0, 0, 0.062)], 0.0095, 14)
    ponta.juntar(disco((0, 0, 0.062), (0, 0, 1), 0.0095, 14))
    agulha = tubo([(0, 0, 0.062), (0, 0, 0.074)], 0.0012, 6)
    return [(corpo, {'nome': 'Injetor', 'tex': True, 'cor': [1, 1, 1, 1], 'metal': 0.0, 'rugosidade': 0.45}),
            (tampa, {'nome': 'Tampa', 'cor': [0.07, 0.07, 0.08, 1], 'metal': 0.0, 'rugosidade': 0.5}),
            (ponta, {'nome': 'Ponta', 'cor': [0.55, 0.57, 0.6, 1], 'metal': 0.6, 'rugosidade': 0.35}),
            (agulha, {'nome': 'Agulha', 'cor': [0.85, 0.86, 0.88, 1], 'metal': 1.0, 'rugosidade': 0.2})]


# ---------------------------------------------------------------- .glb
def gravar_glb(caminho, pecas, imagem):
    """pecas: [(malha, material)]; material: dict pbr (com 'tex': True para usar a imagem)."""
    blob = bytearray()
    views, accs = [], []

    def add(arr, alvo, tipo, comp):
        nonlocal blob
        while len(blob) % 4:
            blob += b'\0'
        off = len(blob)
        b = arr.tobytes()
        blob += b
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(b), **({'target': alvo} if alvo else {})})
        a = {'bufferView': len(views) - 1, 'componentType': comp, 'count': int(arr.shape[0]), 'type': tipo}
        if tipo == 'VEC3' and comp == 5126:
            a['min'] = arr.min(0).tolist()
            a['max'] = arr.max(0).tolist()
        accs.append(a)
        return len(accs) - 1

    meshes, materiais = [], []
    for k, (m, mat) in enumerate(pecas):
        P = np.array(m.p, dtype=np.float32)
        N = np.array(m.n, dtype=np.float32)
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        UV = np.array(m.uv, dtype=np.float32)
        I = np.array(m.i, dtype=np.uint32)
        prim = {'attributes': {'POSITION': add(P, 34962, 'VEC3', 5126), 'NORMAL': add(N, 34962, 'VEC3', 5126),
                               'TEXCOORD_0': add(UV, 34962, 'VEC2', 5126)},
                'indices': add(I, 34963, 'SCALAR', 5125), 'material': k}
        meshes.append({'name': mat.get('nome', f'peca{k}'), 'primitives': [prim]})
        pbr = {'baseColorFactor': mat.get('cor', [1, 1, 1, 1]), 'metallicFactor': mat.get('metal', 0.0), 'roughnessFactor': mat.get('rugosidade', 0.6)}
        if mat.get('tex'):
            pbr['baseColorTexture'] = {'index': 0}
        materiais.append({'name': mat.get('nome', f'peca{k}'), 'pbrMetallicRoughness': pbr})
    buf = io.BytesIO()
    imagem.convert('RGB').save(buf, 'JPEG', quality=88, optimize=True)  # (a pintura com ruído fica 4x menor que em PNG)
    png = buf.getvalue()
    while len(blob) % 4:
        blob += b'\0'
    views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(png)})
    blob += png
    js = {'asset': {'version': '2.0', 'generator': 'gerar_itens (Favela Strike)'},
          'scene': 0, 'scenes': [{'nodes': list(range(len(meshes)))}],
          'nodes': [{'mesh': k, 'name': meshes[k]['name']} for k in range(len(meshes))],
          'meshes': meshes, 'materials': materiais, 'accessors': accs, 'bufferViews': views,
          'buffers': [{'byteLength': 0}],
          'images': [{'bufferView': len(views) - 1, 'mimeType': 'image/jpeg'}],
          'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 33071, 'wrapT': 33071}],
          'textures': [{'source': 0, 'sampler': 0}]}
    while len(blob) % 4:
        blob += b'\0'
    js['buffers'][0]['byteLength'] = len(blob)
    jb = json.dumps(js, separators=(',', ':')).encode()
    while len(jb) % 4:
        jb += b' '
    total = 12 + 8 + len(jb) + 8 + len(blob)
    with open(caminho, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, total))
        f.write(struct.pack('<II', len(jb), 0x4E4F534A))
        f.write(jb)
        f.write(struct.pack('<II', len(blob), 0x004E4942))
        f.write(bytes(blob))


def lata():
    """Lata de munição: 30 x 15 x 19,5 cm (a de .50 do exército), um pouco maior que a real para aparecer na tela."""
    L, W, H, r = 0.30, 0.15, 0.17, 0.012
    corpo = caixa_redonda(L, W, 0.0, H, r, 4, (0, 0, 1, 0.5), (0.0, 0.5, 0.5, 1.0), chanfro=0.004)
    # tampa: um pouco maior (borda que passa da caixa) com o miolo levantado
    tampa = caixa_redonda(L + 0.01, W + 0.01, H - 0.004, H + 0.024, r + 0.005, 4, (0, 0.5, 1, 0.56), (0.5, 0.5, 1.0, 1.0), chanfro=0.003)
    miolo = caixa_redonda(L - 0.05, W - 0.05, H + 0.024, H + 0.031, 0.01, 3, (0, 0.5, 1, 0.56), (0.52, 0.52, 0.98, 0.98), chanfro=0.002)
    corpo.juntar(tampa)
    corpo.juntar(miolo)
    # trava na ponta (+X): a alavanca que prende a tampa, com o eixo
    corpo.juntar(caixa(L / 2 + 0.009, H - 0.03, 0.0, 0.012, 0.09, 0.055, (0.6, 0.6, 0.7, 0.7)))
    corpo.juntar(caixa(L / 2 + 0.013, H + 0.012, 0.0, 0.01, 0.022, 0.06, (0.6, 0.6, 0.7, 0.7)))
    # nervuras de reforço nas pontas
    for s in (-1, 1):
        for y in (0.05, 0.1):
            corpo.juntar(caixa(s * (L / 2 + 0.002), y, 0.0, 0.006, 0.012, W - 0.03, (0.6, 0.6, 0.7, 0.7)))
    # alça dobrada deitada em cima da tampa (metal escuro), presa em dois suportes
    yb = H + 0.036
    alca = tubo([(-0.07, H + 0.028, 0.0), (-0.066, yb, 0.0), (-0.05, yb + 0.003, 0.0), (0.05, yb + 0.003, 0.0), (0.066, yb, 0.0), (0.07, H + 0.028, 0.0)], 0.0055)
    for s in (-1, 1):
        alca.juntar(caixa(s * 0.07, H + 0.029, 0.0, 0.014, 0.01, 0.016))
    return [(corpo, {'nome': 'Lata', 'tex': True, 'cor': [1, 1, 1, 1], 'metal': 0.35, 'rugosidade': 0.55}),
            (alca, {'nome': 'Alca', 'cor': [0.08, 0.085, 0.08, 1], 'metal': 0.85, 'rugosidade': 0.4})]


KIT_L, KIT_W, KIT_H, KIT_T = 0.26, 0.17, 0.075, 0.035


def kit_base():
    L, W, H, r = KIT_L, KIT_W, KIT_H, 0.022
    base = caixa_redonda(L, W, 0.0, H, r, 5, (0, 0, 1, 0.45), (0.5, 0.5, 1.0, 1.0), chanfro=0.006)
    # fechos na frente (+Z) e as dobradiças atrás
    cinza = (0.62, 0.02, 0.7, 0.08)
    fechos = Malha()
    for s in (-1, 1):
        fechos.juntar(caixa(s * 0.07, H - 0.006, W / 2 + 0.004, 0.03, 0.02, 0.01, cinza))
        fechos.juntar(caixa(s * 0.08, H + 0.002, -W / 2 - 0.004, 0.035, 0.012, 0.008, cinza))
    # alça preta na frente
    alca = tubo([(-0.05, H * 0.55, W / 2 + 0.002), (-0.045, H * 0.55, W / 2 + 0.02), (0.045, H * 0.55, W / 2 + 0.02), (0.05, H * 0.55, W / 2 + 0.002)], 0.007)
    return [(base, {'nome': 'Kit', 'tex': True, 'cor': [1, 1, 1, 1], 'metal': 0.0, 'rugosidade': 0.42}),
            (fechos, {'nome': 'Fechos', 'cor': [0.75, 0.76, 0.78, 1], 'metal': 0.8, 'rugosidade': 0.35}),
            (alca, {'nome': 'Alca', 'cor': [0.06, 0.06, 0.07, 1], 'metal': 0.0, 'rugosidade': 0.6})]


def kit_tampa():
    """Tampa com a origem na dobradiça (borda de trás, em cima da base): girar em -X abre."""
    L, W, T, r = KIT_L, KIT_W, KIT_T, 0.022
    t = caixa_redonda(L, W, 0.0, T, r, 5, (0, 0, 1, 0.45), (0.0, 0.5, 0.5, 1.0), (0.02, 0.455, 0.98, 0.495), chanfro=0.008)
    for k in range(len(t.p)):  # dobradiça em z = -W/2
        x, y, z = t.p[k]
        t.p[k] = (x, y, z + W / 2)
    return [(t, {'nome': 'Tampa', 'tex': True, 'cor': [1, 1, 1, 1], 'metal': 0.0, 'rugosidade': 0.42})]


def main():
    pasta = sys.argv[1] if len(sys.argv) > 1 else 'shaders/kit/itens'
    os.makedirs(pasta, exist_ok=True)
    rng = np.random.default_rng(86)
    gravar_glb(os.path.join(pasta, 'caixa_municao.glb'), lata(), textura_lata(rng))
    tk = textura_kit(rng)
    gravar_glb(os.path.join(pasta, 'kit_medico_base.glb'), kit_base(), tk)
    gravar_glb(os.path.join(pasta, 'kit_medico_tampa.glb'), kit_tampa(), tk)
    gravar_glb(os.path.join(pasta, 'kit_injetor.glb'), injetor(), textura_injetor())
    for n in ('caixa_municao', 'kit_medico_base', 'kit_medico_tampa', 'kit_injetor'):
        print(n, os.path.getsize(os.path.join(pasta, n + '.glb')) // 1024, 'KB')


if __name__ == '__main__':
    main()
