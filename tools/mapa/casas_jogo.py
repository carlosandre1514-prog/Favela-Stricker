# Casas da Meshy -> jogo: uma textura só (atlas 2048x1024, 512 px por casa) com a máscara do reboco (onde o jogo pinta
# a cor da casa) e as malhas num arquivo binário que o mapa da favela lê (shaders/kit/mapa/casas.bin).
# Uso: python3 tools/mapa/casas_jogo.py   (lê tools/mapa/pecas/*.glb)
import io, os, struct, sys
import numpy as np
from PIL import Image
AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
from info import ler, acc
RAIZ = os.path.normpath(os.path.join(AQUI, '..', '..'))
# nome, pode pintar (reboco), aberta em cima (sem laje: casa1 e loja têm só as paredes), altura da laje no modelo
CASAS = [('casa1', False, True, 3.0), ('casa2', False, False, 4.7), ('casa3', True, False, 2.7),
         ('casa4', True, False, 6.0), ('casa5', True, False, 9.0), ('loja', True, True, 3.2)]
# porta da frente (+Z) de cada modelo, em metros no modelo: x0, x1, y0, y1 (medida na foto de frente). A loja já é
# aberta na frente (porta de enrolar levantada): sem recorte.
# x0, x1, y0 (soleira), y1, z da parede da frente (a parede fica recuada em relação a degraus e sacadas)
PORTAS = {'casa1': (-1.47, -0.47, 0.13, 2.3, 1.72), 'casa2': (-1.57, -0.63, 0.13, 2.03, 1.99),
          'casa3': (-1.6, -0.73, 0.2, 2.27, 1.65), 'casa4': (0.55, 1.5, 0.3, 2.37, 1.47),
          'casa5': (0.37, 1.3, 0.22, 2.37, 1.49)}

def recortar(P, N, T, I, porta):
    # tira da parede da frente o retângulo da porta: cada triângulo da frente que encosta nele é cortado em até
    # 4 pedaços convexos (à esquerda, à direita, embaixo e em cima da porta)
    x0, x1, y0, y1, zf = porta
    novosP, novosN, novosT, novosI = list(P), list(N), list(T), []
    def corta(poli, eixo, lim, manter_menor):
        out = []
        for i in range(len(poli)):
            a, b = poli[i], poli[(i + 1) % len(poli)]
            da = (a[0][eixo] - lim) * (-1 if manter_menor else 1)
            db = (b[0][eixo] - lim) * (-1 if manter_menor else 1)
            if da >= 0: out.append(a)
            if (da >= 0) != (db >= 0):
                t = da / (da - db)
                out.append(tuple(a[k] + (b[k] - a[k]) * t for k in range(3)))
        return out
    cortados = 0
    for t in I.reshape(-1, 3):
        v = [P[i] for i in t]
        n = np.cross(v[1] - v[0], v[2] - v[0])
        frente = np.linalg.norm(n) > 1e-9 and n[2] / np.linalg.norm(n) > 0.6 and min(q[2] for q in v) > zf - 0.3 and max(q[2] for q in v) < zf + 0.15
        xs = [q[0] for q in v]; ys = [q[1] for q in v]
        if not frente or max(xs) <= x0 or min(xs) >= x1 or max(ys) <= y0 or min(ys) >= y1:
            novosI += list(t); continue
        cortados += 1
        poli = [(P[i].astype(float), N[i].astype(float), T[i].astype(float)) for i in t]
        regioes = [[(0, x0, True)], [(0, x1, False)], [(0, x0, False), (0, x1, True), (1, y0, True)],
                   [(0, x0, False), (0, x1, True), (1, y1, False)]]
        for reg in regioes:
            pp = poli
            for eixo, lim, menor in reg:
                if len(pp) < 3: break
                pp = corta(pp, eixo, lim, menor)
            if len(pp) < 3: continue
            base = len(novosP)
            for q in pp:
                novosP.append(q[0].astype(np.float32)); nn = q[1] / max(np.linalg.norm(q[1]), 1e-9)
                novosN.append(nn.astype(np.float32)); novosT.append(q[2].astype(np.float32))
            for k in range(1, len(pp) - 1): novosI += [base, base + k, base + k + 1]
    return np.array(novosP, np.float32), np.array(novosN, np.float32), np.array(novosT, np.float32), np.array(novosI, np.uint32), cortados
S, COLS = 512, 4
atlas = Image.new('RGB', (S * COLS, S * 2), (128, 128, 128))
mask = np.zeros((S * 2, S * COLS), np.float32)
saida = [b'CASA', struct.pack('<II', 2, len(CASAS))]
def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
for k, (nome, pinta, aberta, laje) in enumerate(CASAS):
    j, b = ler(os.path.join(AQUI, 'pecas', nome + '.glb'))
    p = j['meshes'][0]['primitives'][0]
    P = acc(j, b, p['attributes']['POSITION']).astype(np.float32)
    N = acc(j, b, p['attributes']['NORMAL']).astype(np.float32)
    T = acc(j, b, p['attributes']['TEXCOORD_0']).astype(np.float32).copy()
    I = acc(j, b, p['indices']).astype(np.uint32).ravel()
    porta = PORTAS.get(nome)
    # paredes de dentro (plano com mais área virado para cada lado, entre 0,4 e 2,4 m) e o degrau na frente da porta
    paredes = [0.0] * 3
    degrau = [0.0] * 4
    if porta:
        tri = P[I.reshape(-1, 3)]
        nn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); ar = np.linalg.norm(nn, axis=1)
        nn = nn / np.maximum(ar, 1e-9)[:, None]; cy = tri[:, :, 1].mean(1)
        for k2, (ax, sg) in enumerate([(0, -1), (0, 1), (2, -1)]):
            sel = (sg * nn[:, ax] > 0.8) & (cy > 0.4) & (cy < 2.4)
            h, e = np.histogram(tri[sel][:, :, ax].mean(1), bins=np.arange(-3, 3, 0.05), weights=ar[sel])
            paredes[k2] = float((e[h.argmax()] + e[h.argmax() + 1]) / 2)
        q = P[(P[:, 2] > porta[4] + 0.12) & (P[:, 1] < 0.4)]
        if len(q) and q[:, 1].max() > 0.05:
            degrau = [float(q[:, 0].min()), float(q[:, 0].max()), float(q[:, 2].max()), float(q[:, 1].max())]
        print(f'  {nome}: paredes {paredes[0]:.2f} {paredes[1]:.2f} fundo {paredes[2]:.2f}, degrau {degrau}')
    if porta:
        P, N, T, I, cortados = recortar(P, N, T, I, porta)
        print(f'  {nome}: porta recortada ({cortados} triângulos da frente cortados)')
    bv = j['bufferViews'][j['images'][0]['bufferView']]
    img = Image.open(io.BytesIO(b[bv.get('byteOffset', 0):bv.get('byteOffset', 0) + bv['byteLength']])).convert('RGB').resize((S, S), Image.LANCZOS)
    cx, cy = k % COLS, k // COLS
    atlas.paste(img, (cx * S, cy * S))
    if pinta:
        a = np.asarray(img).astype(np.float32) / 255
        mx, mn = a.max(2), a.min(2)
        sat = (mx - mn) / np.maximum(mx, 1e-4)
        mask[cy * S:(cy + 1) * S, cx * S:(cx + 1) * S] = ss(.62, .8, mx) * (1 - ss(.1, .2, sat))
    # UV no pedaço do atlas (com 2 px de margem para o filtro não pegar a casa do lado)
    m = 2.0 / S
    T = np.clip(T, m, 1 - m)
    T[:, 0] = (cx + T[:, 0]) / COLS
    T[:, 1] = (cy + T[:, 1]) / 2
    nb = nome.encode().ljust(16, b'\0')
    saida.append(nb + struct.pack('<ffIII', laje, float(P[:, 1].max()), int(aberta), len(P), len(I)))
    saida.append(struct.pack('<I12f', 1 if porta else 0, *(porta or (0, 0, 0, 0, 0)), *paredes, *degrau))
    saida.append(np.hstack([P, N, T]).astype('<f4').tobytes())
    saida.append(I.astype('<u4').tobytes())
    print(f'{nome}: {len(I) // 3} triângulos, laje {laje} m, topo {P[:, 1].max():.2f} m, {"aberta" if aberta else "fechada"}')
os.makedirs(os.path.join(RAIZ, 'shaders', 'kit', 'mapa'), exist_ok=True)
open(os.path.join(RAIZ, 'shaders', 'kit', 'mapa', 'casas.bin'), 'wb').write(b''.join(saida))
atlas.save(os.path.join(RAIZ, 'shaders', 'materials', 'casas_alb.jpg'), quality=88)
Image.fromarray((mask * 255).astype(np.uint8)).save(os.path.join(RAIZ, 'shaders', 'materials', 'casas_mask.jpg'), quality=90)
print('ok: shaders/kit/mapa/casas.bin, shaders/materials/casas_alb.jpg e casas_mask.jpg')
