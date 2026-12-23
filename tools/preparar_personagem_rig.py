#!/usr/bin/env python3
"""Prepara um personagem da Meshy usando o RIG DO PRÓPRIO MESHY (API de rigging) para o esqueleto do jogo.

Entradas:
  <modelo.glb>      o .glb do tools/converter_meshy.cpp (malha, UV e as texturas cor / normal / ORM do jogo)
  <rig.glb>         o mesmo modelo depois do rig automático do Meshy (Character_output.glb: esqueleto de 24 ossos
                    no estilo Mixamo, com os pesos de cada vértice feitos pelo Meshy)
Saída: igual à de tools/preparar_personagem.py (FSP3: as 37 juntas + vértices com 4 ossos + índices, e as texturas).

O que muda em relação ao preparar_personagem.py: os pesos do corpo e as juntas são os do Meshy (não medidos aqui);
os braços descem da pose A para a de repouso do jogo GIRANDO OS OSSOS DO RIG (a malha dobra no ombro como o
Meshy pesou, sem esticar); depois a palma vira de frente (torção espalhada no antebraço) e a mão ganha os ossos
dos dedos (o rig do Meshy não tem dedos).

Uso: python3 tools/preparar_personagem_rig.py <modelo.glb> <rig.glb> <pasta_saida> <nome> [--colete colete.glb] [--mao-bloco]
  --colete: veste o colete (o .glb do converter_meshy) no tronco; usado nos bandidos
  --mao-bloco: personagem de mão em bloco (estilo boneco de blocos): a palma não gira e a mão fica inteira no osso da
               mão (sem dividir o peso com os dedos), para o bloco não torcer nem amassar quando os dedos fecham
  --ombro Y:   o tamanho do corpo pela altura do ombro (Y metros) em vez da altura total: personagem com orelhas
               ou chapéu altos (o Anúbis) não fica pequeno; o que passa da cabeça fica acima de ALTURA. Os outros
               personagens têm o ombro entre 1,20 e 1,29 m.
  --caudas:    o que sai das costas longe de todos os ossos (as nove caudas da kitsune) é cortado do corpo pelo
               vinco onde as superfícies se encontram (o Meshy emenda a cauda nas costas dos braços e das coxas) e
               vai inteiro com o quadril; os buracos do corte são tampados dos dois lados (rotular_caudas e
               cortar_emendas). Pedaço marcado como cauda que não encosta no tronco nem nas pernas (a mão da pose A
               no meio das caudas do lado) sai da malha (tirar_caudas_soltas)
  --emendas:   corta as emendas entre partes que se mexem separadas (a manga na coxa, a mão no quadril) e tampa os
               buracos (cortar_emendas; --caudas já faz isso)
  --suavizar:  espalha as transições de peso tronco/coxa, coxa/coxa e tronco/braço (capa, saia, pano entre as pernas,
               axila), que esticavam ao agachar, pular e levantar a arma (suavizar_transicoes)
  --mao-dedos [escala]: troca a mão de bloco por uma mão com dedos (palma, 4 dedos e polegar, 2 falanges cada,
               caixas de cantos arredondados no estilo dos bonecos de bloco), cada falange presa ao seu osso: os
               dedos fecham em volta do cabo e do guarda-mão como no boneco do motor (motor/procgen/Character.cpp,
               as mesmas juntas, na escala dada; padrão: pela largura do punho da manga). A mão do Meshy vira a
               tampa da manga. A cor é a da pele do próprio modelo (--cor-mao r g b para outra), num retalho
               liso pintado num canto vazio da textura; --hd <textura 2048> pinta o mesmo retalho na <nome>_hd.jpg.
               Sai também <nome>_lod.bin (as mesmas mãos em caixas retas): a entrada do simplificar_personagem para
               as versões _medio, _leve, _minimo e _longe (os dedos arredondados gastariam o orçamento de longe).

Antes de tudo, o osso da mão posto fora do braço volta para o braço (corrigir_pulsos) e os pesos trocados entre braço
e corpo do rig automático saem (limpar_pesos_cruzados). Depois:
  tools/simplificar_personagem.cpp  <nome>.bin <nome>.bin 0  (só a ordem dos vértices, para o cache da GPU)
                                    e as versões _medio 18000, _leve 9000, _minimo 6000 e _longe 4000 triângulos
                                    (com --mao-dedos, do <nome>_lod.bin: _leve 10000, _minimo 7000 e _longe 5000, que
                                    as caixas das mãos e as caudas gastam mais)
"""
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from preparar_personagem import ALTURA, ler_glb, dist_segmento  # noqa: E402

HIPS, SPINE, CHEST, HEAD, LUP, LFO, LHA, RUP, RFO, RHA, LTH, LSH, LFT, RTH, RSH, RFT, NECK = range(17)
# ossos do Meshy -> ossos do jogo (a clavícula e a parte de cima da coluna ficam no peito)
MAPA = {'Hips': HIPS, 'Spine02': SPINE, 'Spine01': CHEST, 'Spine': CHEST, 'neck': NECK, 'Head': HEAD,
        'head_end': HEAD, 'headfront': HEAD, 'LeftShoulder': CHEST, 'RightShoulder': CHEST,
        'LeftArm': LUP, 'LeftForeArm': LFO, 'LeftHand': LHA, 'RightArm': RUP, 'RightForeArm': RFO, 'RightHand': RHA,
        'LeftUpLeg': LTH, 'LeftLeg': LSH, 'LeftFoot': LFT, 'LeftToeBase': LFT,
        'RightUpLeg': RTH, 'RightLeg': RSH, 'RightFoot': RFT, 'RightToeBase': RFT}


def ler_rig(p):
    d = open(p, 'rb').read()
    l = struct.unpack('<I', d[12:16])[0]
    js = json.loads(d[20:20 + l])
    off = 20 + l + 8
    tipos = {5126: np.float32, 5121: np.uint8, 5123: np.uint16, 5125: np.uint32}
    larg = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

    def acc(i):
        a = js['accessors'][i]
        bv = js['bufferViews'][a['bufferView']]
        o = off + bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        c = larg[a['type']]
        return np.frombuffer(d, dtype=tipos[a['componentType']], count=a['count'] * c, offset=o).reshape(-1, c).astype(np.float64)

    pr = js['meshes'][0]['primitives'][0]['attributes']
    P = acc(pr['POSITION'])
    Jt = acc(pr['JOINTS_0']).astype(int)
    Wt = acc(pr['WEIGHTS_0'])
    sk = js['skins'][0]
    ibm = acc(sk['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)  # glTF: coluna por coluna
    nomes = [js['nodes'][j]['name'] for j in sk['joints']]
    esc = 1.0
    for n in js['nodes']:  # a armação do Meshy vem em centímetros com escala 0,01
        if 'scale' in n and n.get('children') and any(js['nodes'][c].get('mesh') is not None for c in n['children']):
            esc = n['scale'][0]
    juntas = np.array([np.linalg.inv(m)[:3, 3] for m in ibm])
    return P * esc, Jt, Wt, nomes, juntas * esc


def arc(a, b):
    """Matriz de rotação mínima que leva a direção a até b."""
    a = a / np.linalg.norm(a)
    b = b / np.linalg.norm(b)
    v = np.cross(a, b)
    c = float(a @ b)
    if c > 0.999999:
        return np.eye(3)
    vx = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + vx + vx @ vx / (1 + c)


def corrigir_pulsos(P, Wm, ji, J0, H):
    """O rig automático às vezes põe o osso da mão fora do braço: num personagem de muitas caudas, dentro delas, atrás
    do corpo (a mão levava um pedaço da cauda e a mão de verdade ficava no antebraço). O x e o y da junta vêm da vista de frente e
    estão certos; o z não. Se a mão está longe do cotovelo em profundidade, a junta vai para o meio do braço naquela
    altura (o grupo de pontos em z mais perto do cotovelo) e o que passa do pulso ao longo do antebraço vira mão."""
    k = H / 1.78
    for lado in ('Left', 'Right'):
        c = J0[lado + 'ForeArm']
        m = J0[lado + 'Hand']
        if abs(m[2] - c[2]) < 0.15 * k:
            continue
        perto = np.linalg.norm(P[:, :2] - m[:2], axis=1) < 0.06 * k
        z = np.sort(P[perto, 2])
        grupos = np.split(z, np.nonzero(np.diff(z) > 0.05 * k)[0] + 1)
        g = min(grupos, key=lambda q: abs(np.median(q) - c[2]))
        novo = np.array([m[0], m[1], (g.min() + g.max()) / 2])
        d = novo - c
        L = np.linalg.norm(d)
        d /= L
        t = (P - c) @ d / L
        r = np.linalg.norm(P - c - np.outer(t * L, d), axis=1)
        braco = (t > 0.6) & (t < 1 + 0.25 * k / L) & (r < 0.085 * k)
        mao = np.clip((t - 0.85) / 0.15, 0, 1) * braco
        Wm[braco] *= (1 - mao[braco])[:, None]
        Wm[braco, ji[lado + 'Hand']] += mao[braco]
        tirou = Wm[:, ji[lado + 'Hand']] > 0
        print(f'  pulso {lado}: a junta da mão estava em z {m[2]:+.3f} (cotovelo {c[2]:+.3f}), vai para {novo[2]:+.3f}; '
              f'{int((mao > 0.5).sum())} vértices viram mão ({int((tirou & ~braco).sum())} fora do braço ficam com a '
              f'mão velha até a separação das caudas)')
        J0[lado + 'Hand'] = novo


def limpar_pesos_cruzados(P, I, Wm, ji, J0, H):
    """Tira os pesos trocados entre braço e perna/tronco que o rig automático do Meshy deixa.

    Na pose A a mão fica perto do quadril e da coxa, e o Meshy pesa pela distância: vértices da calça e do casaco
    ganham peso da mão/antebraço e vértices da mão ganham peso da coxa. No jogo, com a arma levantada, a mão puxava
    um pedaço da perna ou do casaco (triângulos esticando 20 a 30 vezes) e deixava pedaços da mão para trás. Aqui
    cada vértice é do braço ou do corpo pela distância ANDANDO PELA SUPERFÍCIE (geodésica) até o miolo de cada parte:
    perto no espaço, a mão e a coxa ficam longe pela superfície (o caminho passa pelo ombro). O vértice do corpo perde o
    peso do antebraço e da mão (e o do braço, abaixo do quadril) e o do braço perde o da perna. Fica a mistura braço +
    tronco acima do quadril: na axila a malha do Meshy é colada (o braço não tem a face de dentro), e a transição suave
    do Meshy estica menos do que um corte seco ali.
    P: posições na pose A (já na altura do jogo), I: triângulos, Wm: pesos por osso do Meshy (alterado aqui)."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import dijkstra

    def cadeia(nomes):
        return [ji[n] for n in nomes if n in ji]
    braco = {lado: cadeia([lado + 'Arm', lado + 'ForeArm', lado + 'Hand']) for lado in ('Left', 'Right')}
    perna = cadeia(['LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase', 'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase'])
    todos_braco = braco['Left'] + braco['Right']
    resto = [i for i in range(Wm.shape[1]) if i not in todos_braco]  # tronco, cabeça e pernas
    # malha soldada (as costuras da textura repetem o vértice): grafo das arestas com o comprimento
    _, g = np.unique(np.round(P / 1e-5).astype(np.int64), axis=0, return_inverse=True)
    g = g.ravel()
    ng = int(g.max()) + 1
    T = g[I.reshape(-1, 3)]
    a = np.concatenate([T[:, 0], T[:, 1], T[:, 2]])
    b = np.concatenate([T[:, 1], T[:, 2], T[:, 0]])
    pg = np.zeros((ng, 3))
    pg[g] = P
    comp = np.linalg.norm(pg[a] - pg[b], axis=1) + 1e-7
    grafo = coo_matrix((np.concatenate([comp, comp]), (np.concatenate([a, b]), np.concatenate([b, a]))), shape=(ng, ng)).tocsr()
    Wg = np.zeros((ng, Wm.shape[1]))
    Wg[g] = Wm

    def dist_do_miolo(cols):
        miolo = np.nonzero(Wg[:, cols].sum(1) >= 0.98)[0]
        if len(miolo) == 0:
            return np.full(ng, np.inf)
        return dijkstra(grafo, directed=False, indices=miolo, min_only=True)
    d_braco = {lado: dist_do_miolo(c) for lado, c in braco.items()}
    d_corpo = dist_do_miolo(resto)
    acima_quadril = P[:, 1] > J0['Hips'][1]
    mudou = 0
    for lado, cols in braco.items():
        ombro = J0[lado + 'Arm']
        longe_ombro = np.linalg.norm(P - ombro, axis=1) > 0.12 * H
        db, dc = d_braco[lado][g], d_corpo[g]
        do_braco = db < dc
        sup, ponta = cols[:1], cols[1:]  # braço de cima | antebraço e mão
        # do corpo: sem peso do antebraço e da mão; sem o do braço de cima abaixo do quadril (longe da dobra do ombro)
        sel_a = ~do_braco & longe_ombro & (Wm[:, ponta].sum(1) > 1e-6)
        Wm[np.ix_(sel_a, ponta)] = 0
        sel_b = ~do_braco & longe_ombro & ~acima_quadril & (Wm[:, sup].sum(1) > 1e-6)
        Wm[np.ix_(sel_b, sup)] = 0
        # do braço: sem peso de perna nunca; sem o do tronco no antebraço/mão ou abaixo do quadril
        sel_p = do_braco & (Wm[:, perna].sum(1) > 1e-6)
        Wm[np.ix_(sel_p, perna)] = 0
        ponta_dom = Wm[:, ponta].sum(1) > Wm[:, sup].sum(1)
        sel_t = do_braco & longe_ombro & (ponta_dom | ~acima_quadril) & (Wm[:, resto].sum(1) > 1e-6)
        Wm[np.ix_(sel_t, resto)] = 0
        mudou += int((sel_a | sel_b | sel_p | sel_t).sum())
    vazio = Wm.sum(1) < 1e-6  # (não deve acontecer: o miolo de cada parte tem peso dela)
    if vazio.any():
        Wm[np.nonzero(vazio)[0], ji['Hips']] = 1.0
    Wm /= np.maximum(Wm.sum(1, keepdims=True), 1e-9)
    print(f'  pesos cruzados braço/corpo corrigidos em {mudou} vértices')


def grafo_soldado(P, I):
    """Grafo das arestas da malha soldada (as costuras da textura repetem o vértice): (g, posições, grafo)."""
    from scipy.sparse import coo_matrix
    _, g = np.unique(np.round(P / 1e-5).astype(np.int64), axis=0, return_inverse=True)
    g = g.ravel()
    ng = int(g.max()) + 1
    T = g[I.reshape(-1, 3)]
    a = np.concatenate([T[:, 0], T[:, 1], T[:, 2]])
    b = np.concatenate([T[:, 1], T[:, 2], T[:, 0]])
    pg = np.zeros((ng, 3))
    pg[g] = P
    comp = np.linalg.norm(pg[a] - pg[b], axis=1) + 1e-7
    grafo = coo_matrix((np.concatenate([comp, comp]), (np.concatenate([a, b]), np.concatenate([b, a]))), shape=(ng, ng)).tocsr()
    return g, pg, grafo


def _arestas_diedrais(Tg, pg):
    """Arestas internas da malha soldada: (a, b, ângulo entre as faces, côncava?)."""
    fn = np.cross(pg[Tg[:, 1]] - pg[Tg[:, 0]], pg[Tg[:, 2]] - pg[Tg[:, 0]])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-15)
    fc = pg[Tg].mean(1)
    e = np.concatenate([Tg[:, [0, 1]], Tg[:, [1, 2]], Tg[:, [2, 0]]])
    f = np.tile(np.arange(len(Tg)), 3)
    k = np.sort(e, 1)
    o = np.lexsort((k[:, 1], k[:, 0]))
    k, f = k[o], f[o]
    i = np.nonzero((k[1:] == k[:-1]).all(1))[0]
    f1, f2 = f[i], f[i + 1]
    ang = np.arccos(np.clip((fn[f1] * fn[f2]).sum(1), -1, 1))
    concava = ((fc[f2] - fc[f1]) * fn[f1]).sum(1) > 0  # a outra face sobe para fora: vale
    return k[i, 0], k[i, 1], ang, concava


def _quadrado_da_parte(U, tris, tam, pintura=None, claro=False):
    """O maior quadrado da pintura inteiro dentro dos pedaços (UV) dos triângulos dados: (centro x, centro y, raio) em
    pixels de uma textura de tam pixels, ou None. claro: só onde a pintura é clara (o pelo branco da cauda)."""
    from PIL import ImageDraw
    from scipy.ndimage import distance_transform_edt
    m = Image.new('L', (tam, tam), 0)
    d = ImageDraw.Draw(m)
    for t in tris:
        d.polygon([(float(U[i, 0] * tam), float(U[i, 1] * tam)) for i in t], fill=255)
    dentro = np.asarray(m) > 0
    if claro and pintura is not None:
        pq = np.asarray(Image.fromarray(pintura.astype(np.uint8)).resize((tam, tam)))
        dentro &= pq.min(2) > 150
    dist = distance_transform_edt(dentro)
    y, x = np.unravel_index(dist.argmax(), dist.shape)
    r = float(dist[y, x]) - 2
    return (float(x), float(y), r) if r >= 6 else None


def _tampar(laco, pos):
    """Triângulos que fecham um buraco (a volta 'laco', índices em pos, na ordem das arestas da borda): a menor área
    (programação dinâmica, Liepa 2003 sem o ângulo), virados para fora como a superfície em volta."""
    n = len(laco)
    if n < 3:
        return []
    q = pos[laco]
    if n == 3:
        return [(laco[2], laco[1], laco[0])]
    A = np.full((n, n), np.inf)
    K = np.zeros((n, n), np.int64)
    for i in range(n - 1):
        A[i, i + 1] = 0.0
    for gap in range(2, n):
        for i in range(0, n - gap):
            j = i + gap
            ks = np.arange(i + 1, j)
            area = 0.5 * np.linalg.norm(np.cross(q[ks] - q[i], q[j] - q[i]), axis=1)
            c = A[i, ks] + A[ks, j] + area
            m = int(np.argmin(c))
            A[i, j], K[i, j] = c[m], ks[m]
    tri, pilha = [], [(0, n - 1)]
    while pilha:
        i, j = pilha.pop()
        if j - i < 2:
            continue
        k = K[i, j]
        tri.append((laco[j], laco[k], laco[i]))  # ao contrário da borda: a mesma volta das faces vizinhas
        pilha += [(i, k), (k, j)]
    return tri


def rotular_caudas(P, I, J0, H):
    """Caudas (a kitsune): quais triângulos são da cauda. Devolve um bool por triângulo.

    Sementes da cauda: o que fica longe de todos os ossos (mais de 28 cm), atrás do corpo ou bem para o lado, longe da
    cabeça (as orelhas da máscara não contam); do corpo: o miolo de cada parte (perto do osso, na metade da frente).
    Entre elas, o corte mínimo (fluxo máximo) pelas arestas da malha: aresta de vinco côncavo (onde uma superfície
    encontra a outra) custa pouco, a lisa custa o comprimento: o corte passa pelo vinco entre a cauda e o braço, não
    no meio da cauda. Cada triângulo fica com o lado da maioria dos vértices (o corte e as tampas: cortar_emendas)."""
    from scipy.sparse import csr_matrix
    from scipy.sparse.csgraph import maximum_flow, breadth_first_order
    g, pg, _ = grafo_soldado(P, I)
    Tg = g[I.reshape(-1, 3)]
    k = H / 1.78

    def d_ossos(pares):
        def dseg(a, b):
            ab = b - a
            t = np.clip(((pg - a) @ ab) / max(ab @ ab, 1e-12), 0, 1)
            return np.linalg.norm(pg - (a + t[:, None] * ab), axis=1)
        pares = [(a, b) for a, b in pares if a in J0 and b in J0]
        return np.min([dseg(J0[a], J0[b]) for a, b in pares], axis=0)
    tronco = d_ossos([('Hips', 'Spine02'), ('Spine02', 'Spine01'), ('Spine01', 'Spine'), ('Spine', 'neck')])
    cabeca = d_ossos([('neck', 'Head'), ('Head', 'head_end')])
    bracos = np.minimum.reduce([d_ossos([(l + 'Arm', l + 'ForeArm'), (l + 'ForeArm', l + 'Hand')]) for l in ('Left', 'Right')])
    pernas = np.minimum.reduce([d_ossos([(l + 'UpLeg', l + 'Leg'), (l + 'Leg', l + 'Foot'), (l + 'Foot', l + 'ToeBase')])
                                for l in ('Left', 'Right')])
    dmin = np.minimum.reduce([tronco, cabeca, bracos, pernas])
    z = pg[:, 2] - J0['Hips'][2]
    x = pg[:, 0] - J0['Hips'][0]
    sem_c = (dmin > 0.28 * k) & ((z < -0.13 * k) | (np.abs(x) > 0.55 * k)) & (cabeca > 0.30 * k)
    sem_b = (((tronco < 0.17 * k) & (z > -0.03 * k)) | ((cabeca < 0.20 * k) & (z > -0.05 * k)) |
             ((bracos < 0.10 * k) & (z > -0.04 * k)) | ((pernas < 0.12 * k) & (z > -0.06 * k))) & ~sem_c
    if not sem_c.any():
        print('  caudas: nada longe dos ossos (sem cauda)')
        return np.zeros(len(Tg), bool)
    n = len(pg)
    a, b, ang, concava = _arestas_diedrais(Tg, pg)
    w = np.where(concava, np.exp(-ang / 0.25), 1.0)
    cap = np.maximum(1, np.round(np.linalg.norm(pg[a] - pg[b], axis=1) * w * 1e5)).astype(np.int32)
    fonte, ralo, muito = n, n + 1, np.int32(1 << 28)
    ia = np.concatenate([a, b, np.full(sem_c.sum(), fonte), np.nonzero(sem_b)[0]])
    ib = np.concatenate([b, a, np.nonzero(sem_c)[0], np.full(sem_b.sum(), ralo)])
    cc = np.concatenate([cap, cap, np.full(sem_c.sum(), muito), np.full(sem_b.sum(), muito)]).astype(np.int32)
    G = csr_matrix((cc, (ia, ib)), shape=(n + 2, n + 2))
    G.sum_duplicates()
    R = (G - maximum_flow(G, fonte, ralo, method='dinic').flow).tocsr()
    R.data[R.data < 0] = 0
    R.eliminate_zeros()
    lado = np.zeros(n + 2, bool)
    lado[breadth_first_order(R, fonte, directed=True, return_predecessors=False)] = True
    return lado[:n][Tg].sum(1) >= 2


def cortar_emendas(P, N, U, T, I, Wm, ji, J0, H, tri_cauda, pintura=None):
    """Corta as emendas que o Meshy faz entre partes que se mexem separadas, e tampa os buracos dos dois lados.

    A reconstrução do Meshy é uma malha só: na pose A o que encosta vira uma superfície emendada (a manga no lado da
    coxa, a mão no quadril, as caudas da kitsune nas costas dos braços e atrás das coxas). Peso nenhum resolve uma
    emenda: o triângulo que liga o antebraço à coxa estica quando o braço levanta a arma. Aqui cada triângulo é de
    uma parte (a de mais peso nos vértices: braço esquerdo, braço direito, perna esquerda, perna direita, tronco com
    a cabeça; e a cauda, rotular_caudas); o vértice soldado que liga partes que não podem ficar presas vira um por
    lado: cauda com qualquer parte, braço com perna, um braço com o outro, braço com tronco abaixo da junta do quadril
    (a mão no cinto; acima dela é a axila, que fica). Cada cópia leva o peso médio dos vizinhos do seu lado. Os
    buracos do corte são tampados (_tampar) com um pedaço da pintura da própria parte (o pelo branco da cauda, o pano
    da manga: _quadrado_da_parte) projetado no plano da tampa; a borda que passa
    por várias partes é tampada por trecho (cada trecho anda com a sua parte) e o miolo que sobra fica no quadril.
    Devolve P, N, U, T, I, Wm novos, a máscara dos vértices da cauda e a do miolo das tampas (peso fixo)."""
    g, pg, _ = grafo_soldado(P, I)
    n = len(pg)
    k = H / 1.78
    It = I.reshape(-1, 3).copy()
    # partes: 0/1 braço esquerdo (de cima / antebraço e mão), 2/3 o direito, 4/5 pernas, 6 tronco e cabeça, 7 cauda
    grupos = [('LeftShoulder', 'LeftArm'), ('LeftForeArm', 'LeftHand'), ('RightShoulder', 'RightArm'), ('RightForeArm', 'RightHand'),
              ('LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase'), ('RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase'),
              ('Hips', 'Spine02', 'Spine01', 'Spine', 'neck', 'Head')]
    colunas = [[ji[n_] for n_ in gr if n_ in ji] for gr in grupos]
    CAUDA, TRONCO = 7, 6
    membro = np.array([0, 0, 1, 1, 2, 3, 4, 5])  # a parte inteira (o braço todo) para as tampas

    def parte_dos(Wv):
        return np.stack([Wv[:, c].sum(1) for c in colunas], 1).argmax(1)
    dv = parte_dos(Wm)
    a_, b_, c_ = dv[It[:, 0]], dv[It[:, 1]], dv[It[:, 2]]
    parte = np.where((b_ == c_) & (b_ != a_), b_, a_)
    parte[tri_cauda] = CAUDA
    ESQ, DIR, BRACO, PERNA, ANTE = {0, 1}, {2, 3}, {0, 1, 2, 3}, {4, 5}, {1, 3}

    def corta(p1, p2, y):
        # cortadas: cauda com o resto, um braço com o outro, braço com perna, antebraço/mão com o tronco (a mão no
        # cinto); o braço de cima com o tronco é o ombro e a axila (ficam)
        if p1 == p2:
            return False
        par = {p1, p2}
        return bool(CAUDA in par or (par & ESQ and par & DIR) or (par & BRACO and par & PERNA) or (par & ANTE and TRONCO in par))

    # partes em volta de cada vértice soldado; classes = partes que podem continuar presas (união das que não cortam)
    cantos_t = It.ravel()
    tri_t = np.repeat(np.arange(len(It)), 3)
    mask = np.zeros(n, np.int64)
    np.bitwise_or.at(mask, g[cantos_t], 1 << parte[tri_t])
    multi = np.nonzero((mask & (mask - 1)) != 0)[0]
    classe_de = {}  # (soldado, parte) -> classe (a menor parte da classe)
    principal = {}
    conta = {}
    np.add.at(conta_arr := np.zeros((n, 8), np.int64), (g[cantos_t], parte[tri_t]), 1)
    for w in multi:
        ps = [p_ for p_ in range(8) if mask[w] >> p_ & 1]
        pai = {p_: p_ for p_ in ps}

        def raiz(p_):
            while pai[p_] != p_:
                p_ = pai[p_]
            return p_
        for i_, p1 in enumerate(ps):
            for p2 in ps[i_ + 1:]:
                if not corta(p1, p2, pg[w, 1]):
                    r1, r2 = raiz(p1), raiz(p2)
                    if r1 != r2:
                        pai[max(r1, r2)] = min(r1, r2)
        cls = {p_: raiz(p_) for p_ in ps}
        if len(set(cls.values())) < 2:
            continue
        for p_, c_ in cls.items():
            classe_de[(w, p_)] = c_
            conta[(w, c_)] = conta.get((w, c_), 0) + int(conta_arr[w, p_])
        principal[w] = max(set(cls.values()), key=lambda c_: conta[(w, c_)])
    if not principal:
        print('  emendas: nenhuma')
        return P, N, U, T, I, Wm, np.zeros(len(P), bool), np.zeros(len(P), bool), g
    no_corte = np.zeros(n, bool)
    no_corte[list(principal)] = True
    # cada canto de triângulo num vértice cortado: o vértice (não soldado) da classe do triângulo
    id_novo = {}
    copia = {}
    novos_p = []
    g2 = list(g)
    usa = {}
    for t_, j_ in zip(*np.nonzero(no_corte[g[It]])):
        p_ = It[t_, j_]
        usa.setdefault(p_, set()).add(classe_de[(g[p_], parte[t_])])
    dono = {}  # vértice original -> classe que fica com ele
    for p_, cs in usa.items():
        w = g[p_]
        dono[p_] = principal[w] if principal[w] in cs else min(cs)
        if dono[p_] != principal[w]:
            if (w, dono[p_]) not in id_novo:
                id_novo[(w, dono[p_])] = n + len(id_novo)
            g2[p_] = id_novo[(w, dono[p_])]
    for t_, j_ in zip(*np.nonzero(no_corte[g[It]])):
        p_ = It[t_, j_]
        c_ = classe_de[(g[p_], parte[t_])]
        if c_ == dono[p_]:
            continue
        if (p_, c_) not in copia:
            w = g[p_]
            if (w, c_) not in id_novo:
                id_novo[(w, c_)] = n + len(id_novo)
            copia[(p_, c_)] = len(P) + len(novos_p)
            novos_p.append(p_)
            g2.append(id_novo[(w, c_)])
        It[t_, j_] = copia[(p_, c_)]
    novos_p = np.array(novos_p, np.int64)
    P, N, U, T, Wm = (np.vstack([A_, A_[novos_p]]) if len(novos_p) else A_ for A_ in (P, N, U, T, Wm))
    g2 = np.array(g2)
    pg2 = np.zeros((g2.max() + 1, 3))
    pg2[g2] = P
    # peso de cada lado do corte: a média dos vizinhos desse lado que não estão no corte
    no_corte2 = np.concatenate([no_corte, np.ones(len(pg2) - n, bool)])
    corte_v = np.nonzero(no_corte2[g2])[0]
    viz = {}
    for t3 in It:
        for j_ in range(3):
            if no_corte2[g2[t3[j_]]]:
                viz.setdefault(g2[t3[j_]], set()).update(int(v_) for v_ in t3)
    Wn = Wm.copy()
    for p_ in corte_v:
        vs = [v_ for v_ in viz.get(g2[p_], ()) if g2[v_] != g2[p_]]
        dentro = [v_ for v_ in vs if not no_corte2[g2[v_]]]
        if dentro or vs:
            Wn[p_] = Wm[dentro or vs].mean(0)
    Wm = Wn
    # nenhum vértice leva peso de uma parte cortada da sua (o braço não leva peso da coxa, nem a coxa do antebraço):
    # as partes de cada vértice são as dos triângulos em volta; ficam os ossos que nenhuma delas corta
    pode = np.array([[not corta(a_, b_, 0.0) for b_ in range(8)] for a_ in range(8)])
    osso_grupo = np.full(Wm.shape[1], -1)
    for gi, cols in enumerate(colunas):
        osso_grupo[cols] = gi
    pm = np.zeros(len(P), np.int64)
    np.bitwise_or.at(pm, It.ravel(), np.left_shift(1, np.repeat(parte, 3)))
    limpos = 0
    for m_ in np.unique(pm[pm > 0]):
        ps = [p_ for p_ in range(8) if m_ >> p_ & 1]
        ok_g = np.logical_and.reduce([pode[p_] for p_ in ps])
        tirar = np.nonzero((osso_grupo >= 0) & ~ok_g[np.maximum(osso_grupo, 0)])[0]
        if not len(tirar):
            continue
        vs = np.nonzero(pm == m_)[0]
        Wv = Wm[vs].copy()
        sujo = Wv[:, tirar].sum(1) > 1e-6
        Wv[:, tirar] = 0
        soma = Wv.sum(1, keepdims=True)
        bom = soma[:, 0] > 1e-6
        Wv[bom] /= soma[bom]
        Wm[vs[bom]] = Wv[bom]
        limpos += int((sujo & bom).sum())

    # ---- tampar os buracos do corte
    Tw = g2[It]
    ar = np.concatenate([Tw[:, [0, 1]], Tw[:, [1, 2]], Tw[:, [2, 0]]])
    tri_de = np.tile(np.arange(len(It)), 3)
    canto = np.concatenate([It[:, 0], It[:, 1], It[:, 2]])
    chave = ar[:, 0].astype(np.int64) * (len(pg2) + 1) + ar[:, 1]
    reversa = ar[:, 1].astype(np.int64) * (len(pg2) + 1) + ar[:, 0]
    # borda nova: aresta sem a volta, com uma ponta no corte (o corte pode acabar no meio da superfície: o fim do
    # rasgo é um vértice que não foi cortado)
    borda = ~np.isin(reversa, chave) & (no_corte2[ar[:, 0]] | no_corte2[ar[:, 1]])
    prox = {}
    for e_, (u_, v_) in zip(np.nonzero(borda)[0], ar[borda]):
        prox.setdefault(int(u_), []).append((int(v_), int(canto[e_]), int(tri_de[e_])))
    quadril = np.zeros(Wm.shape[1])
    quadril[ji['Hips']] = 1
    tampas, buracos, maior, pedacos, abertos = [], 0, 0, 0, []
    # a pintura da tampa: um pedaço da pintura da própria parte (o pelo da cauda, o pano da manga), projetado no plano
    # da tampa; sem pedaço grande o bastante, a cor lisa do ponto da pintura mais perto do meio
    tam_q = 1024
    quadrados = {}
    finas = {0: (0, 1), 1: (2, 3), 2: (4,), 3: (5,), 4: (6,), 5: (CAUDA,)}

    def quadrado(mb):
        if mb not in quadrados:
            sel = It[np.isin(parte, finas[mb])]
            quadrados[mb] = _quadrado_da_parte(U, sel, tam_q, pintura, claro=(mb == 5)) if len(sel) else None
        return quadrados[mb]
    if os.environ.get('DEPURA_CAUDAS'):
        print(f'    bordas: {int(borda.sum())} arestas; vértices com mais de uma saída: {sum(len(v) > 1 for v in prox.values())}')
    while prox:
        u0 = next(iter(prox))
        laco, cantos, tris, u_ = [], [], [], u0
        while u_ in prox:
            op = prox[u_]
            # vértice com mais de uma saída (duas bordas se tocam): segue pela mesma parte
            i_ = next((i for i, o_ in enumerate(op) if tris and parte[o_[2]] == parte[tris[-1]]), len(op) - 1)
            v_, c_, t_ = op.pop(i_)
            if not op:
                del prox[u_]
            laco.append(u_)
            cantos.append(c_)
            tris.append(t_)
            u_ = v_
            if u_ == u0:
                break
        if u_ != u0 or len(laco) < 3:
            abertos.append(len(laco))
            continue
        buracos += 1
        maior = max(maior, len(laco))
        cauda_aqui = parte[tris[0]] == CAUDA
        cantos = np.array(cantos)
        pecas = [(np.arange(len(laco)), None)]
        if not cauda_aqui:
            # a borda passa por várias partes: cada trecho de uma parte é tampado sozinho (o trecho e a corda entre as
            # pontas dele) e anda com a parte; o miolo que sobra (o polígono das pontas dos trechos) fica no quadril
            dom = membro[parte_dos(Wm[cantos])]
            for _ in range(len(dom)):  # trecho de 1 ou 2 vértices no meio de outro trecho da mesma parte: ruído
                mudou = False
                ini = [i for i in range(len(dom)) if dom[i] != dom[i - 1]]
                for a_, b_ in zip(ini, ini[1:] + ini[:1]):
                    tam = (b_ - a_) % len(dom)
                    if tam <= 2 and dom[a_ - 1] == dom[b_ % len(dom)]:
                        for q_ in range(a_, a_ + tam):
                            dom[q_ % len(dom)] = dom[a_ - 1]
                        mudou = True
                        break
                if not mudou:
                    break
            if len(set(dom.tolist())) > 1:
                r0 = next(i for i in range(len(dom)) if dom[i] != dom[i - 1])
                ordem = np.roll(np.arange(len(laco)), -r0)
                d2 = dom[ordem]
                cortes = [0] + [i for i in range(1, len(d2)) if d2[i] != d2[i - 1]] + [len(d2)]
                trechos = [ordem[a_:b_] for a_, b_ in zip(cortes[:-1], cortes[1:])]
                pecas = [(t_, None) for t_ in trechos if len(t_) >= 3]
                pecas.append((np.concatenate([[t_[0], t_[-1]] if len(t_) > 1 else [t_[0]] for t_ in trechos]), quadril))
        if os.environ.get('DEPURA_CAUDAS'):
            print(f'    buraco {"cauda" if cauda_aqui else "corpo"} {len(laco)} lados: {len(pecas)} tampas de',
                  ', '.join(str(len(i_)) for i_, _ in pecas))
        dom_l = membro[parte_dos(Wm[cantos])]
        for idx, fixo in pecas:
            q = pg2[np.array(laco)[idx]]
            mb = 5 if cauda_aqui else (4 if fixo is not None else int(np.bincount(dom_l[idx]).argmax()))
            tt = _tampar(np.arange(len(idx)), q)
            if not tt:
                continue
            fn = np.zeros((len(idx), 3))
            for t3 in tt:
                nf = np.cross(q[t3[1]] - q[t3[0]], q[t3[2]] - q[t3[0]])
                for q_ in t3:
                    fn[q_] += nf
            cc_ = cantos[idx]
            nf = np.linalg.norm(fn, axis=1)
            fn[nf < 1e-12] = N[cc_[nf < 1e-12]]
            fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
            perto = cc_[int(np.argmin(np.linalg.norm(q - q.mean(0), axis=1)))]  # a cor: a da pintura no meio
            if cauda_aqui and pintura is not None:  # a tampa da raiz da cauda aparece quando o braço sai da frente
                hh, ww = pintura.shape[:2]
                cor = pintura[np.clip((U[cc_, 1] * hh).astype(int), 0, hh - 1), np.clip((U[cc_, 0] * ww).astype(int), 0, ww - 1)]
                perto = cc_[int(np.argmax(cor.min(1)))]
            w_ = np.tile(fixo, (len(idx), 1)) if fixo is not None else Wm[cc_]
            qd = quadrado(mb) if pintura is not None else None
            if qd is not None:
                c0 = q.mean(0)
                _, _, ev = np.linalg.svd(q - c0, full_matrices=False)
                ab = (q - c0) @ ev[:2].T
                esc = max(np.abs(ab).max(), 1e-6)
                uv = np.c_[qd[0] + ab[:, 0] / esc * qd[2] * 0.7, qd[1] + ab[:, 1] / esc * qd[2] * 0.7] / tam_q
            else:
                uv = np.tile(U[perto], (len(idx), 1))
            tampas.append((cc_, fn, uv, w_, np.array(tt), cauda_aqui, fixo is not None))
            pedacos += 1
    cauda = np.zeros(len(P), bool)
    cauda[np.unique(It[parte == CAUDA])] = True
    miolo = np.zeros(len(P), bool)
    novos_t = []
    if tampas:
        nv = len(P)
        orig = np.concatenate([t_[0] for t_ in tampas])
        Nn = np.vstack([t_[1] for t_ in tampas])
        Un = np.vstack([t_[2] for t_ in tampas])
        Wt = np.vstack([t_[3] for t_ in tampas])
        base = nv + np.cumsum([0] + [len(t_[0]) for t_ in tampas[:-1]])
        novos_t = np.vstack([t_[4] + b_ for t_, b_ in zip(tampas, base)])
        Tn = np.cross(Nn, [0.0, 1.0, 0.0])
        ruim = np.linalg.norm(Tn, axis=1) < 1e-3
        Tn[ruim] = np.cross(Nn[ruim], [1.0, 0.0, 0.0])
        Tn /= np.linalg.norm(Tn, axis=1, keepdims=True)
        P = np.vstack([P, P[orig]])
        N = np.vstack([N, Nn])
        U = np.vstack([U, Un]).astype(U.dtype)
        T = np.vstack([T, np.c_[Tn, np.ones(len(Tn))]])
        Wm = np.vstack([Wm, Wt])
        cauda = np.concatenate([cauda, np.concatenate([np.full(len(t_[0]), t_[5]) for t_ in tampas])])
        miolo = np.concatenate([miolo, np.concatenate([np.full(len(t_[0]), t_[6]) for t_ in tampas])])
        It = np.vstack([It, novos_t])
        # a tampa solda com a borda (anda junto); o miolo fixo no quadril fica à parte
        fixa = np.concatenate([np.full(len(t_[0]), t_[6]) for t_ in tampas])
        sold_t = g2[orig].copy()
        sold_t[fixa] = g2.max() + 1 + np.arange(int(fixa.sum()))
        g2 = np.concatenate([g2, sold_t])
    Wm[cauda] = 0
    Wm[cauda, ji['Hips']] = 1  # a cauda inteira no quadril
    I = It.ravel().astype(I.dtype)
    if abertos:
        print(f'  AVISO: {len(abertos)} bordas abertas sem tampa ({sum(abertos)} arestas)')
    print(f'  emendas: {len(principal)} vértices cortados ({int((tri_cauda).sum())} triângulos de cauda), pesos limpos em '
          f'{limpos} vértices, {buracos} buracos '
          f'tampados (o maior com {maior} lados) em {pedacos} tampas, {len(novos_t)} triângulos novos')
    return P, N, U, T, I, Wm, cauda, miolo, g2


def tirar_caudas_soltas(P, I, cauda, solda, J0, H):
    """Cauda nasce do corpo. Um pedaço da malha (depois do corte) que é quase todo cauda e não chega perto do tronco
    nem das pernas não é cauda: é um pedaço da mão que o corte separou (em pose A a mão fica no meio das caudas do
    lado). Preso no quadril, ele ficaria boiando onde a mão estava na pose A: sai da malha (a mão com dedos é feita
    de novo; a de bloco fica tampada no corte). solda: o id soldado de cada vértice que respeita os cortes (soldar
    pela posição juntaria de novo os dois lados de cada corte). Devolve os índices sem os triângulos dele e quantos
    pedaços saíram."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    k = H / 1.78
    g = solda
    ng = int(g.max()) + 1
    Tg = g[I.reshape(-1, 3)]
    a = np.concatenate([Tg[:, 0], Tg[:, 1], Tg[:, 2]])
    b = np.concatenate([Tg[:, 1], Tg[:, 2], Tg[:, 0]])
    _, lab = connected_components(coo_matrix((np.ones(len(a)), (a, b)), shape=(ng, ng)), directed=False)
    pg = np.zeros((ng, 3))
    pg[g] = P

    def dseg(a, b):
        ab = J0[b] - J0[a]
        t = np.clip(((pg - J0[a]) @ ab) / max(ab @ ab, 1e-12), 0, 1)
        return np.linalg.norm(pg - (J0[a] + t[:, None] * ab), axis=1)
    pares = [('Hips', 'Spine02'), ('Spine02', 'Spine01'), ('Spine01', 'Spine'), ('Spine', 'neck')]
    pares += [(l + a, l + b) for l in ('Left', 'Right') for a, b in (('UpLeg', 'Leg'), ('Leg', 'Foot'))]
    d = np.min([dseg(a, b) for a, b in pares if a in J0 and b in J0], axis=0)
    cg = np.zeros(len(pg), bool)
    cg[g[cauda]] = True
    fora = np.zeros(len(pg), bool)
    n_fora = 0
    for c in np.unique(lab[g[cauda]]):
        m = lab == c
        if cg[m].mean() > 0.5 and d[m].min() > 0.25 * k:
            fora |= m
            n_fora += 1
            print(f'  pedaço solto marcado como cauda ({int(m.sum())} pontos, a {d[m].min():.2f} m do tronco e das pernas): sai')
    T3 = I.reshape(-1, 3)
    return T3[~fora[g[T3]].any(1)].ravel(), n_fora


def suavizar_transicoes(I, W, solda, travado):
    """Espalha as transições de peso tronco/coxa (a capa e a saia), coxa esquerda/direita (o pano entre as pernas) e
    tronco/braço de cima (a axila e as costas do ombro): o Meshy faz a troca de osso em poucos vértices, e quando a
    coxa sobe (agachar, pular) ou a arma sobe, esses triângulos esticavam 20 a 40 cm. Cada passo mistura só os ossos
    A e B (média dos vizinhos na malha soldada, sem atravessar os cortes das emendas), na faixa onde os dois pesam e
    em alguns anéis em volta, mantendo a soma de A+B de cada vértice: o joelho, o antebraço e a mão não andam.
    Devolve os pesos novos e quantos vértices soldados mudaram."""
    from scipy.sparse import coo_matrix, diags
    ng = int(solda.max()) + 1
    cnt = np.bincount(solda, minlength=ng).astype(np.float64)
    Wg = np.zeros((ng, W.shape[1]))
    np.add.at(Wg, solda, W)
    Wg /= np.maximum(cnt, 1)[:, None]
    trav = np.zeros(ng, bool)
    trav[solda[travado]] = True
    Ts = solda[I.reshape(-1, 3)]
    a = np.concatenate([Ts[:, 0], Ts[:, 1], Ts[:, 2]])
    b = np.concatenate([Ts[:, 1], Ts[:, 2], Ts[:, 0]])
    adj = coo_matrix((np.ones(2 * len(a)), (np.concatenate([a, b]), np.concatenate([b, a]))), shape=(ng, ng)).tocsr()
    adj.data[:] = 1
    viz = diags(1 / np.maximum(np.asarray(adj.sum(1)).ravel(), 1)) @ adj
    tronco, perna_e, perna_d = [HIPS, SPINE, CHEST], [LTH, LSH, LFT], [RTH, RSH, RFT]
    bracos = [LUP, LFO, LHA, RUP, RFO, RHA]
    passos = [(tronco + perna_e, perna_d, 60, 3, bracos), (tronco, perna_e + perna_d, 60, 3, bracos),
              (tronco, [LUP, RUP], 30, 2, perna_e + perna_d)]
    mudou = np.zeros(ng, bool)
    for A, B, it, aneis, fora in passos:
        AB = A + B
        sel = (Wg[:, A].sum(1) > 0.02) & (Wg[:, B].sum(1) > 0.02)
        for _ in range(aneis):
            sel |= (adj @ sel.astype(np.float64)) > 0
        massa = Wg[:, AB].sum(1)
        tem = (massa > 1e-6) & ~trav  # todos seguram a média dos vizinhos (o vértice do braço também: âncora)
        sel &= tem & (Wg[:, fora].sum(1) < 1e-6)  # mas só muda quem não tem peso do braço (ou da perna)
        sub = Wg[:, AB] / np.maximum(massa[:, None], 1e-12)
        for _ in range(it):
            num = viz @ (sub * tem[:, None])
            den = viz @ tem.astype(np.float64)
            ok = sel & (den > 1e-9)
            sub[ok] = 0.5 * sub[ok] + 0.5 * num[ok] / den[ok, None]
        Wg[np.ix_(sel, AB)] = sub[sel] * massa[sel, None]
        mudou |= sel
    return Wg[solda], int(mudou.sum())


def caixa_arredondada(centro, eixos, meia, raio, simples=False):
    """Caixa de cantos arredondados (o 'bloco' dos dedos): 3x3 quadrados por face, a faixa da borda vira o arco
    (simples: a caixa reta, 12 triângulos, para as versões de longe). eixos: 3 vetores (as linhas) da caixa; meia:
    meias medidas nesses eixos. Devolve posições, normais, triângulos."""
    meia = np.asarray(meia, float)
    raio = 0.0 if simples else float(min(raio, meia.min() * 0.95))
    dentro = meia - raio
    E = np.asarray(eixos, float)
    pos, nor, tri = [], [], []
    k = 2 if simples else 4  # pontos por lado da face
    for ax in range(3):
        for sinal in (-1.0, 1.0):
            u, v = [a for a in range(3) if a != ax]
            if sinal < 0:
                u, v = v, u  # mesma volta (para fora) nas duas faces
            base = len(pos)
            if simples:
                cu, cv = np.array([-meia[u], meia[u]]), np.array([-meia[v], meia[v]])
            else:
                cu = np.concatenate([[-meia[u]], np.linspace(-dentro[u], dentro[u], 2), [meia[u]]])
                cv = np.concatenate([[-meia[v]], np.linspace(-dentro[v], dentro[v], 2), [meia[v]]])
            for a in cv:
                for b in cu:
                    q = np.zeros(3)
                    q[ax], q[u], q[v] = sinal * meia[ax], b, a
                    if simples:
                        n = np.zeros(3)
                        n[ax] = sinal
                        pos.append(centro + q @ E)
                    else:
                        c = np.clip(q, -dentro, dentro)
                        d = q - c
                        n = d / max(np.linalg.norm(d), 1e-12)
                        pos.append(centro + (c + n * raio) @ E)
                    nor.append(n @ E)
            for i in range(k - 1):
                for j in range(k - 1):
                    a0 = base + i * k + j
                    tri += [(a0, a0 + 1, a0 + k + 1), (a0, a0 + k + 1, a0 + k)]
    pos, nor, tri = np.array(pos), np.array(nor), np.array(tri)
    # a volta dos triângulos para fora (a normal da face aponta para longe do centro)
    fn = np.cross(pos[tri[:, 1]] - pos[tri[:, 0]], pos[tri[:, 2]] - pos[tri[:, 0]])
    fora = ((pos[tri].mean(1) - centro) * fn).sum(1) < 0
    tri[fora] = tri[fora][:, ::-1]
    return pos, nor / np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-12), tri


def achar_retalho(U, I, tam=1024, lado_px=24):
    """Um canto vazio da textura (nenhum triângulo pinta ali): (u0, v0, u1, v1) de um quadrado de lado_px pixels
    na textura de tam pixels, com folga, para a mão (cor lisa: a compressão e as mipmaps não misturam vizinhos)."""
    from PIL import ImageDraw
    from scipy.ndimage import distance_transform_edt
    m = Image.new('L', (tam, tam), 0)
    d = ImageDraw.Draw(m)
    for t in I.reshape(-1, 3):
        d.polygon([(float(U[i, 0] * tam), float(U[i, 1] * tam)) for i in t], fill=255, outline=255)
    vazio = np.asarray(m) == 0
    vazio[:2, :] = vazio[-2:, :] = False
    vazio[:, :2] = vazio[:, -2:] = False
    dist = distance_transform_edt(vazio)
    y, x = np.unravel_index(dist.argmax(), dist.shape)
    r = float(dist[y, x])
    meio = min(lado_px / 2, r - 6)  # 6 px de folga até o triângulo mais perto
    if meio < 4:
        raise SystemExit('mão com dedos: a textura não tem um canto vazio para a cor da mão')
    return (x - meio) / tam, (y - meio) / tam, (x + meio) / tam, (y + meio) / tam


def cor_da_pele(P, U, W, img, maos):
    """A cor da pele do próprio modelo: a mediana dos pixels cor de pele que a mão do Meshy pinta."""
    a = np.asarray(img.convert('RGB')).astype(np.float32)
    h, w = a.shape[:2]
    sel = W[:, maos].sum(1) > 0.5
    px = a[np.clip((U[sel, 1] * h).astype(int), 0, h - 1), np.clip((U[sel, 0] * w).astype(int), 0, w - 1)]
    hsv = np.asarray(Image.fromarray(px[None].astype(np.uint8)).convert('HSV'))[0].astype(np.float32)
    hue, sat, val = hsv[:, 0] * 360 / 255, hsv[:, 1] / 255, hsv[:, 2] / 255
    pele = (hue > 8) & (hue < 45) & (sat > 0.15) & (sat < 0.6) & (val > 0.55)
    if pele.sum() < 20:
        return np.array([232.0, 190.0, 158.0])
    return np.median(px[pele], axis=0)


def main():
    entrada, rig, saida, nome = sys.argv[1:5]
    colete = sys.argv[sys.argv.index('--colete') + 1] if '--colete' in sys.argv else None
    dedos = '--mao-dedos' in sys.argv
    bloco = '--mao-bloco' in sys.argv or dedos  # a mão do Meshy é um bloco (a com dedos é feita aqui)
    caudas = '--caudas' in sys.argv
    P, N, U, T, I, imgs = ler_glb(entrada)
    y0 = P[:, 1].min()
    H0 = P[:, 1].max() - y0
    P[:, 1] -= y0
    P *= ALTURA / H0
    H = ALTURA
    P = P.astype(np.float64)
    N = N.astype(np.float64)
    T = T.astype(np.float64)

    # ---- o rig na mesma escala e posição do modelo; cada vértice do modelo pega os pesos do vértice igual no rig
    RP, RJ, RW, nomes, RJpos = ler_rig(rig)
    ry0 = RP[:, 1].min()
    rH = RP[:, 1].max() - ry0
    RP[:, 1] -= ry0
    RJpos[:, 1] -= ry0
    RP *= ALTURA / rH
    RJpos *= ALTURA / rH
    chave = lambda q: [tuple(x) for x in np.round(q / 2e-4).astype(np.int64)]
    tab = {}
    for i, k in enumerate(chave(RP)):
        tab.setdefault(k, i)
    par = np.array([tab.get(k, -1) for k in chave(P)])
    falta = np.where(par < 0)[0]
    for s in range(0, len(falta), 512):  # sem par exato: o mais perto
        q = P[falta[s:s + 512]]
        d2 = ((q[:, None, :] - RP[None, :, :]) ** 2).sum(-1)
        par[falta[s:s + 512]] = d2.argmin(1)
    print(f'  {len(P)} vértices, {len(falta)} sem par exato no rig')
    nj = len(nomes)
    Wm = np.zeros((len(P), nj))
    for k in range(4):
        np.add.at(Wm, (np.arange(len(P)), RJ[par, k]), RW[par, k])
    Wm /= np.maximum(Wm.sum(1, keepdims=True), 1e-9)
    ji = {n: i for i, n in enumerate(nomes)}
    J0 = {n: RJpos[i].copy() for n, i in ji.items()}
    if '--ombro' in sys.argv:  # o corpo no tamanho dos outros (H continua ALTURA: as medidas relativas ao corpo)
        alvo = float(sys.argv[sys.argv.index('--ombro') + 1])
        k = alvo / ((J0['LeftArm'][1] + J0['RightArm'][1]) / 2)
        P *= k
        J0 = {n: v * k for n, v in J0.items()}
        print(f'  ombro em {alvo:.3f} m: escala {k:.3f}, altura total {P[:, 1].max():.3f} m')

    corrigir_pulsos(P, Wm, ji, J0, H)
    limpar_pesos_cruzados(P, I, Wm, ji, J0, H)
    tri_cauda = rotular_caudas(P, I, J0, H) if caudas else np.zeros(len(I) // 3, bool)
    cauda = np.zeros(len(P), bool)
    cauda[I.reshape(-1, 3)[tri_cauda].ravel()] = True

    if bloco:  # o que é do tronco mas fica pra fora da lateral do corpo, abaixo do ombro, é a axila do braço em pose A:
        # vai com o braço (senão, com o braço levantado, sobra uma placa da roupa saindo da barriga)
        for lado in ('Left', 'Right'):
            a_ = J0[lado + 'Arm']
            fora = (np.sign(P[:, 0]) == np.sign(a_[0])) & (np.abs(P[:, 0]) > abs(a_[0]) - 0.005 * H) & (P[:, 1] < a_[1]) & (P[:, 1] > J0['Hips'][1]) & ~cauda
            for n in ('Hips', 'Spine', 'Spine01', 'Spine02', lado + 'Shoulder'):
                Wm[fora, ji[lado + 'Arm']] += Wm[fora, ji[n]]
                Wm[fora, ji[n]] = 0
            print(f'  axila {lado}: {int(fora.sum())} vértices passam do tronco para o braço')
    miolo = np.zeros(len(P), bool)
    solda = None
    if caudas or '--emendas' in sys.argv:
        P, N, U, T, I, Wm, cauda, miolo, solda = cortar_emendas(P, N, U, T, I, Wm, ji, J0, H, tri_cauda,
                                                                np.asarray(imgs[0].convert('RGB')).astype(np.float32))
    if caudas:
        I, _ = tirar_caudas_soltas(P, I, cauda, solda, J0, H)

    if os.environ.get('DEPURA_SALVAR'):  # para investigar: a malha e os pesos antes de baixar os braços
        np.savez(os.environ['DEPURA_SALVAR'], P=P, I=I, Wm=Wm, U=U, nomes=np.array(nomes), cauda=cauda, miolo=miolo,
                 J0=np.array([J0[n] for n in nomes]))

    # ---- braços para baixo girando os ossos do rig (skin linear com os pesos do Meshy)
    rot = {n: np.eye(3) for n in nomes}
    piv = {n: J0[n].copy() for n in nomes}     # junta original
    novo = {n: J0[n].copy() for n in nomes}    # junta na pose nova
    baixo = np.array([0.0, -1.0, 0.0])
    for lado in ('Left', 'Right'):
        a, f, m = lado + 'Arm', lado + 'ForeArm', lado + 'Hand'
        Ru = arc(J0[f] - J0[a], baixo)
        novo[f] = J0[a] + Ru @ (J0[f] - J0[a])
        Rf = arc(Ru @ (J0[m] - J0[f]), baixo) @ Ru
        novo[m] = novo[f] + Rf @ (J0[m] - J0[f])
        rot[a], rot[f], rot[m] = Ru, Rf, Rf
    Pn = np.zeros_like(P)
    Nn = np.zeros_like(N)
    Tn = np.zeros_like(T[:, :3])
    for n, i in ji.items():
        w = Wm[:, i:i + 1]
        if not w.any():
            continue
        R = rot[n]
        Pn += w * ((P - piv[n]) @ R.T + novo[n])
        Nn += w * (N @ R.T)
        Tn += w * (T[:, :3] @ R.T)
    P = Pn
    N = Nn / np.maximum(np.linalg.norm(Nn, axis=1, keepdims=True), 1e-9)
    T[:, :3] = Tn / np.maximum(np.linalg.norm(Tn, axis=1, keepdims=True), 1e-9)
    y = P[:, 1]

    # ---- pesos do Meshy nos ossos do jogo (37 colunas: 17 do corpo + 20 dos dedos)
    W = np.zeros((len(P), 37))
    for n, i in ji.items():
        if n in MAPA:
            W[:, MAPA[n]] += Wm[:, i]
    W /= np.maximum(W.sum(1, keepdims=True), 1e-9)
    if '--suavizar' in sys.argv:  # as transições tronco/coxa, coxa/coxa e tronco/braço espalhadas
        if solda is None:
            solda = grafo_soldado(P, I)[0]
        W, n_s = suavizar_transicoes(I, W, solda, cauda | miolo)
        print(f'  transições de peso suavizadas em {n_s} vértices soldados')

    # ---- juntas do jogo = as do rig (na pose nova)
    J = {'hips': novo['Hips'], 'spine': novo['Spine02'], 'chest': novo['Spine01'], 'neck': novo['neck'], 'head': novo['Head'],
         'lsh': novo['LeftArm'], 'lel': novo['LeftForeArm'], 'lwr': novo['LeftHand'],
         'rsh': novo['RightArm'], 'rel': novo['RightForeArm'], 'rwr': novo['RightHand'],
         'lhi': novo['LeftUpLeg'], 'lkn': novo['LeftLeg'], 'lan': novo['LeftFoot'],
         'rhi': novo['RightUpLeg'], 'rkn': novo['RightLeg'], 'ran': novo['RightFoot']}
    J = {k: np.array(v, dtype=np.float64) for k, v in J.items()}

    # ---- mão: a palma vira de frente (+Z) com a torção espalhada no antebraço; depois os dedos
    medido = {}
    for lado, k, mao_i, ant_i in ((1, 'l', LHA, LFO), (-1, 'r', RHA, RFO)):
        wy, ey = J[k + 'wr'][1], J[k + 'el'][1]
        wc = J[k + 'wr'][[0, 2]]
        mao = W[:, mao_i] > 0.5
        braco = (W[:, mao_i] + W[:, ant_i] + W[:, LUP if lado > 0 else RUP]) > 0.5
        q = P[mao] - P[mao].mean(0)
        n = np.linalg.svd(q, full_matrices=False)[2][2].copy()
        n[1] = 0
        n /= np.linalg.norm(n)
        m_ax = np.array([n[2], 0, -n[0]])
        ponta_y = float(P[mao, 1].min())
        alto = mao & (y > wy - 0.6 * (wy - ponta_y)) & (y < wy - 0.12 * (wy - ponta_y))
        pr = (P[alto] - P[mao].mean(0)) @ m_ax
        if (1.0 if np.percentile(pr, 98) > -np.percentile(pr, 2) else -1.0) != lado:
            n = -n
        medido[lado] = dict(n=n, certeza=abs(np.percentile(pr, 98) + np.percentile(pr, 2)), wy=wy, ey=ey, wc=wc,
                            mao=mao, braco=braco, ponta=ponta_y)
    ne, nd = medido[1]['n'], medido[-1]['n']
    if ne @ np.array([-nd[0], 0, nd[2]]) < 0:
        fraca = 1 if medido[1]['certeza'] < medido[-1]['certeza'] else -1
        medido[fraca]['n'] = -medido[fraca]['n']
    for lado in (1, -1):
        md = medido[lado]
        teta = 0.0 if bloco else -np.arctan2(md['n'][0], md['n'][2])
        f = np.where(y < md['wy'], 1.0, np.clip((y - md['ey']) / max(1e-6, md['wy'] - md['ey']), 0, 1))
        f = np.where(md['braco'] & (y < md['ey']), f * f * (3 - 2 * f), 0.0)
        a = teta * f
        c, sn = np.cos(a), np.sin(a)
        wc = md['wc']
        rx_, rz_ = P[:, 0] - wc[0], P[:, 2] - wc[1]
        P[:, 0] = np.where(f > 0, wc[0] + rx_ * c + rz_ * sn, P[:, 0])
        P[:, 2] = np.where(f > 0, wc[1] - rx_ * sn + rz_ * c, P[:, 2])
        for V in (N, T):
            vx, vz = V[:, 0].copy(), V[:, 2].copy()
            V[:, 0] = np.where(f > 0, vx * c + vz * sn, vx)
            V[:, 2] = np.where(f > 0, -vx * sn + vz * c, vz)
        q = P[md['mao']]
        md['centro'] = q.mean(0)
        md['largura'] = float(np.percentile(q[:, 0], 97) - np.percentile(q[:, 0], 3))
        print(f'  mão {"esquerda" if lado > 0 else "direita"}: palma girada {np.degrees(teta):.0f}°, mão de {md["wy"] - md["ponta"]:.3f} m')

    mao_nova = []  # (posições, normais, tangentes, osso, triângulos) das peças da mão com dedos
    for lado, k, mao_i, ant_i in ((1, 'l', LHA, LFO), (-1, 'r', RHA, RFO)) if dedos else ():
        wr = J[k + 'wr'].copy()
        # tamanho pela largura do punho da manga (o fim do antebraço, logo acima do pulso)
        manga = (W[:, ant_i] > 0.5) & (y > wr[1]) & (y < wr[1] + 0.05 * H) & ~cauda
        larg = float(np.percentile(P[manga, 0], 97) - np.percentile(P[manga, 0], 3)) if manga.sum() > 20 else 0.08 * H
        i_esc = sys.argv.index('--mao-dedos') + 1
        if i_esc < len(sys.argv) and sys.argv[i_esc].replace('.', '', 1).isdigit():
            s_ = float(sys.argv[i_esc])
        else:
            s_ = float(np.clip(0.8 * larg / (0.05 * H), 1.0, 1.35))
        # a mão do Meshy sobe até o pulso: vira a tampa da manga (a mão nova sai dali)
        corte = wr[1] - 0.004 * H
        sel = (W[:, mao_i] > 0.5) & (y < corte) & ~cauda
        P[sel, 1] = corte
        N[sel] = [0.0, -1.0, 0.0]
        e = s_ * H
        # as juntas do boneco do motor (Character.cpp), na escala da mão
        J[k + 'polegar1'] = wr + e * np.array([lado * 0.022, -0.015, 0.012])
        J[k + 'polegar2'] = wr + e * np.array([lado * 0.030, -0.036, 0.020])
        for nd_, fx in (('indicador', 0.018), ('medio', 0.006), ('anelar', -0.006), ('minimo', -0.018)):
            J[k + nd_ + '1'] = wr + e * np.array([lado * fx, -0.0575, 0.004])
            J[k + nd_ + '2'] = J[k + nd_ + '1'] + e * np.array([0, -(0.02 if nd_ == 'minimo' else 0.026), 0])
        base = 17 if lado > 0 else 27
        X, Y, Z = np.eye(3)
        # palma (sobe um pouco para dentro da manga: no pulso dobrado não abre fresta)
        mao_nova.append((wr + e * np.array([0, -0.026, 0.004]), (X, Y, Z), e * np.array([0.025, 0.036, 0.015]), 0.006 * e, mao_i))
        for f, nd_ in enumerate(('polegar', 'indicador', 'medio', 'anelar', 'minimo')):
            j1, j2 = J[k + nd_ + '1'], J[k + nd_ + '2']
            ponta = j2 + (j2 - j1) * (0.8 if f == 0 else 0.85)
            larg_d = (0.0135 if f == 0 else 0.0100 if f == 4 else 0.0115) * e
            for seg, (a_, b_) in enumerate(((j1, j2), (j2, ponta))):
                dy = (b_ - a_) / np.linalg.norm(b_ - a_)
                dz = Z - dy * (Z @ dy)
                dz /= np.linalg.norm(dz)
                dx = np.cross(dy, dz)
                comp = np.linalg.norm(b_ - a_) / 2 + 0.003 * e
                mao_nova.append(((a_ + b_) / 2, (dx, -dy, dz), np.array([larg_d / 2, comp, larg_d * 0.55]), 0.35 * larg_d, base + 2 * f + seg))
        print(f'  mão com dedos {"esquerda" if lado > 0 else "direita"}: escala {s_:.2f} (punho de {larg:.3f} m), '
              f'{int(sel.sum())} vértices da mão do Meshy viraram a tampa da manga')

    for lado, k in ((1, 'l'), (-1, 'r')) if not dedos else ():
        md = medido[lado]
        wr = np.array([md['centro'][0], md['wy'], md['centro'][2]])
        esc = (md['wy'] - md['ponta']) / (0.1095 * H)
        lx = np.clip(md['largura'] / (0.05 * H), 0.7, 1.4)
        J[k + 'polegar1'] = wr + np.array([lado * 0.022 * H * lx, -0.015 * H * esc, 0.012 * H])
        J[k + 'polegar2'] = wr + np.array([lado * 0.03 * H * lx, -0.036 * H * esc, 0.02 * H])
        for nd_, fx in (('indicador', 0.018), ('medio', 0.006), ('anelar', -0.006), ('minimo', -0.018)):
            J[k + nd_ + '1'] = wr + np.array([lado * fx * H * lx, -0.0575 * H * esc, 0.0])
            J[k + nd_ + '2'] = J[k + nd_ + '1'] + np.array([0, -(0.02 if nd_ == 'minimo' else 0.026) * H * esc, 0])

    # dedos: o peso da mão (do Meshy) se divide entre a palma e os ossos dos dedos, pela distância até cada osso
    for lado, k, mao_i in ((1, 'l', LHA), (-1, 'r', RHA)) if not bloco else ():
        md = medido[lado]
        base = 17 if lado > 0 else 27
        segs = [(mao_i, J[k + 'wr'], (J[k + 'indicador1'] + J[k + 'minimo1']) * 0.5)]
        for i, nd_ in enumerate(('polegar', 'indicador', 'medio', 'anelar', 'minimo')):
            j1, j2 = J[k + nd_ + '1'], J[k + nd_ + '2']
            dd = (j2 - j1) / max(1e-6, np.linalg.norm(j2 - j1))
            comp = (0.022 if nd_ == 'polegar' else 0.018 if nd_ == 'minimo' else 0.024) * H * (md['wy'] - md['ponta']) / (0.1095 * H)
            segs += [(base + 2 * i, j1, j2), (base + 2 * i + 1, j2, j2 + dd * comp)]
        sel = np.where(W[:, mao_i] > 0)[0]
        q = P[sel]
        D = np.stack([dist_segmento(q, a, b) for _, a, b in segs], 1)
        abaixo = q[:, 1] < J[k + 'medio1'][1] + 0.012 * H
        for c_, (o, _, _) in enumerate(segs):
            if o != mao_i and o not in (base, base + 1):
                D[:, c_] = np.where(abaixo, D[:, c_], 1e9)
        ordem = np.argsort(D, 1)[:, :2]
        dd = np.take_along_axis(D, ordem, 1)
        wv = 1.0 / (dd ** 4 + (0.006 * H) ** 4)
        wv = np.where(dd > 1e8, 0, wv)
        wv /= wv.sum(1, keepdims=True)
        wm = W[sel, mao_i].copy()
        W[sel, mao_i] = 0
        ids = np.array([o for o, _, _ in segs])
        for c_ in range(2):
            np.add.at(W, (sel, ids[ordem[:, c_]]), wm * wv[:, c_])

    # ---- colete (opcional): vestido no tronco, preso aos ossos do tronco do vértice do corpo mais perto; a malha e a
    # pintura entram no mesmo personagem (textura lado a lado: corpo à esquerda, colete à direita)
    if colete:
        CP, CN, CU, CT, CI, cimgs = ler_glb(colete)
        CP, CN, CT = CP.astype(np.float64), CN.astype(np.float64), CT.astype(np.float64)
        braco_cols = [LUP, LFO, LHA, RUP, RFO, RHA] + list(range(17, 37))
        perna_cols = [LTH, LSH, LFT, RTH, RSH, RFT]
        tronco = (W[:, braco_cols].sum(1) < 0.3) & (W[:, perna_cols].sum(1) < 0.5) & (y > J['hips'][1] - 0.02) & (y < J['neck'][1])
        topo = J['lsh'][1] + 0.035 * H       # as alças passam por cima do ombro
        base = J['hips'][1] + 0.01 * H       # termina na cintura
        faixa = tronco & (np.abs(y - (J['chest'][1] + 0.05 * H)) < 0.06 * H)
        x0, x1 = np.percentile(P[faixa, 0], 1), np.percentile(P[faixa, 0], 99)
        z0, z1 = np.percentile(P[faixa, 2], 1), np.percentile(P[faixa, 2], 99)
        cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
        lx, lz = (x1 - x0) * 1.04, (z1 - z0) * 1.18
        mn, mx = CP.min(0), CP.max(0)
        CP = (CP - (mn + mx) / 2) / (mx - mn)
        CP = CP * np.array([lx, topo - base, lz]) + np.array([cx, (topo + base) / 2, cz])
        # empurra para fora do corpo o que ficou dentro (1,2 cm de folga), pela normal do vértice do corpo mais perto
        ti = np.where(tronco)[0]
        perto = np.zeros(len(CP), int)
        for s in range(0, len(CP), 256):
            q = CP[s:s + 256]
            perto[s:s + 256] = ti[((q[:, None, :] - P[None, ti, :]) ** 2).sum(-1).argmin(1)]
        folga = 0.012 * H / 1.78
        for _ in range(2):
            d = ((CP - P[perto]) * N[perto]).sum(1)
            CP += np.where(d < folga, folga - d, 0)[:, None] * N[perto]
        Wc = W[perto].copy()
        Wc[:, braco_cols] = 0                  # o colete segue o tronco, não os braços
        Wc /= np.maximum(Wc.sum(1, keepdims=True), 1e-9)
        nb = len(P)
        P = np.vstack([P, CP])
        N = np.vstack([N, CN])
        T = np.vstack([T, CT])
        U = np.vstack([U * np.array([0.5, 1.0]), CU * np.array([0.5, 1.0]) + np.array([0.5, 0.0])]).astype(np.float32)
        I = np.concatenate([I, CI.astype(np.uint32) + nb])
        W = np.vstack([W, Wc])
        lado_a_lado = []
        for a_, b_ in zip(imgs[:3], cimgs[:3]):
            b_ = b_.resize(a_.size)
            im = Image.new('RGB', (a_.width * 2, a_.height))
            im.paste(a_, (0, 0))
            im.paste(b_, (a_.width, 0))
            lado_a_lado.append(im)
        imgs = lado_a_lado
        print(f'  colete: {len(CP)} vértices, {len(CI) // 3} triângulos, {lx:.2f} x {topo - base:.2f} x {lz:.2f} m')

    if mao_nova:  # as peças da mão com dedos: cor lisa da pele num canto vazio da textura, cada peça presa ao seu osso
        u0, v0, u1, v1 = achar_retalho(U, I, imgs[0].width)
        uv = np.array([(u0 + u1) / 2, (v0 + v1) / 2], np.float32)
        if '--cor-mao' in sys.argv:
            i_c = sys.argv.index('--cor-mao')
            cor = np.array([float(v) for v in sys.argv[i_c + 1:i_c + 4]])
        else:
            cor = cor_da_pele(P, U, W, imgs[0], [LHA, RHA])
        pinta = [tuple(int(round(c)) for c in cor), (128, 128, 255), (255, 200, 0)]  # cor, relevo liso, ORM (fosco)
        hd = sys.argv[sys.argv.index('--hd') + 1] if '--hd' in sys.argv else None
        alvos = list(zip(imgs[:3], pinta)) + ([(Image.open(hd).convert('RGB'), pinta[0])] if hd else [])
        for im, c in alvos:
            a, b = im.width, im.height
            im.paste(c, (int(np.floor(u0 * a)) - 2, int(np.floor(v0 * b)) - 2, int(np.ceil(u1 * a)) + 2, int(np.ceil(v1 * b)) + 2))
        if hd:
            os.makedirs(saida, exist_ok=True)
            alvos[-1][0].save(os.path.join(saida, nome + '_hd.jpg'), quality=90)
        def com_maos(simples):
            P_, N_, T_, U_, W_, I_ = P, N, T, U, W, I
            for centro, eixos, meia, raio, osso in mao_nova:
                pos, nor, tri = caixa_arredondada(centro, eixos, meia, raio, simples)
                tg = np.cross(nor, np.array([0.0, 1.0, 0.0]))
                ruim = np.linalg.norm(tg, axis=1) < 1e-3
                tg[ruim] = np.cross(nor[ruim], np.array([1.0, 0.0, 0.0]))
                tg /= np.linalg.norm(tg, axis=1, keepdims=True)
                w_ = np.zeros((len(pos), W.shape[1]))
                w_[:, osso] = 1
                I_ = np.concatenate([I_, (tri.ravel() + len(P_)).astype(I.dtype)])
                P_ = np.vstack([P_, pos])
                N_ = np.vstack([N_, nor])
                T_ = np.vstack([T_, np.c_[tg, np.ones(len(pos))]])
                U_ = np.vstack([U_, np.tile(uv, (len(pos), 1))]).astype(np.float32)
                W_ = np.vstack([W_, w_])
            return P_, N_, U_, T_, W_, I_
        versoes = [(nome, com_maos(False)), (nome + '_lod', com_maos(True))]
        print(f'  mãos com dedos: {len(versoes[0][1][0]) - len(P)} vértices, {(len(versoes[0][1][5]) - len(I)) // 3} triângulos '
              f'({(len(versoes[1][1][5]) - len(I)) // 3} na {nome}_lod.bin, a entrada das versões de longe: caixas retas), '
              f'cor {tuple(int(c) for c in cor)} no retalho u {u0:.3f}-{u1:.3f} v {v0:.3f}-{v1:.3f}')
    else:
        versoes = [(nome, (P, N, U, T, W, I))]

    print('  juntas: ombro x %.3f y %.3f, cotovelo y %.3f, pulso y %.3f, quadril y %.3f, joelho y %.3f' %
          (J['lsh'][0], J['lsh'][1], J['lel'][1], J['lwr'][1], J['hips'][1], J['lkn'][1]))
    os.makedirs(saida, exist_ok=True)
    for arquivo, (P, N, U, T, W, I) in versoes:
        # ---- 4 ossos por vértice
        jo = np.argsort(-W, axis=1)[:, :4]
        wv = np.take_along_axis(W, jo, axis=1)
        wv[wv < 0.01] = 0
        wv /= np.maximum(wv.sum(1, keepdims=True), 1e-9)
        nv, ni = len(P), len(I)
        with open(os.path.join(saida, arquivo + '.bin'), 'wb') as f:
            f.write(b'FSP3')
            f.write(struct.pack('<II', nv, ni))
            ordem_juntas = ['hips', 'spine', 'chest', 'head', 'lsh', 'lel', 'lwr', 'rsh', 'rel', 'rwr', 'lhi', 'lkn', 'lan', 'rhi', 'rkn', 'ran', 'neck']
            ordem_juntas += [k + d + n for k in 'lr' for d in ('polegar', 'indicador', 'medio', 'anelar', 'minimo') for n in '12']
            f.write(np.array([J[k] for k in ordem_juntas], dtype='<f4').tobytes())
            reg = np.zeros(nv, dtype=[('p', '<f4', 3), ('n', '<f4', 3), ('u', '<f4', 2), ('t', '<f4', 4), ('j', '<u2', 4), ('w', '<f4', 4)])
            reg['p'], reg['n'], reg['u'], reg['t'] = P, N, U, T
            reg['j'], reg['w'] = jo.astype(np.uint16), wv.astype(np.float32)
            f.write(reg.tobytes())
            f.write(I.astype('<u4').tobytes())
        print(f'{arquivo}: {nv} vértices, {ni // 3} triângulos (rig do Meshy) -> {saida}')
    for im, suf in zip(imgs[:3], ['', '_normal', '_orm']):
        im.save(os.path.join(saida, nome + suf + '.jpg'), quality=90)


if __name__ == '__main__':
    main()
