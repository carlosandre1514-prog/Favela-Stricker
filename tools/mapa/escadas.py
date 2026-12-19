# Escadas modulares (lance + patamar) em metros. Andar = 3 m, lance = meio andar (8 degraus de 18,75 cm x 28 cm).
import json, os, struct, io, sys, numpy as np
SAIDA = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pecas')
from PIL import Image, ImageFilter
AND, NDEG = 3.0, 8
RISE, TREAD, LARG, GUARDA = AND/2/NDEG, .28, 1.0, .9
RUN = NDEG*TREAD
class Malha:
    def __init__(s): s.P=[]; s.N=[]; s.U=[]; s.I=[]
    def quad(s, a,b,c,d, n):
        k=len(s.P); ax=sorted(sorted(range(3), key=lambda i: abs(n[i]))[:2])
        for p in (a,b,c,d): s.P.append(p); s.N.append(n); s.U.append([p[ax[0]]*.8, p[ax[1]]*.8])
        s.I += [k,k+1,k+2,k,k+2,k+3]
    def caixa(s, lo, hi, faces='tbnsew'):
        x0,y0,z0=lo; x1,y1,z1=hi
        if 't' in faces: s.quad([x0,y1,z0],[x0,y1,z1],[x1,y1,z1],[x1,y1,z0],[0,1,0])
        if 'b' in faces: s.quad([x0,y0,z0],[x1,y0,z0],[x1,y0,z1],[x0,y0,z1],[0,-1,0])
        if 'n' in faces: s.quad([x0,y0,z1],[x1,y0,z1],[x1,y1,z1],[x0,y1,z1],[0,0,1])
        if 's' in faces: s.quad([x0,y0,z0],[x0,y1,z0],[x1,y1,z0],[x1,y0,z0],[0,0,-1])
        if 'e' in faces: s.quad([x1,y0,z0],[x1,y1,z0],[x1,y1,z1],[x1,y0,z1],[1,0,0])
        if 'w' in faces: s.quad([x0,y0,z0],[x0,y0,z1],[x0,y1,z1],[x0,y1,z0],[-1,0,0])
def _barra(s, a, b, e=.025):
    a=np.array(a,float); b=np.array(b,float); d=b-a; L=np.linalg.norm(d); d/=L
    up=np.array([0,1,0]) if abs(d[1])<.9 else np.array([1,0,0])
    u=np.cross(d,up); u/=np.linalg.norm(u); v=np.cross(u,d)
    cs=[a+(u*su+v*sv)*e for su,sv in ((-1,-1),(1,-1),(1,1),(-1,1))]
    ce=[c+d*L for c in cs]
    for i in range(4):
        j=(i+1)%4; n=(u*[ -1,1,1,-1][i] + v*[-1,-1,1,1][i]); n=(cs[i]+cs[j])/2-a; n/=np.linalg.norm(n)
        s.quad(cs[i].tolist(),cs[j].tolist(),ce[j].tolist(),ce[i].tolist(),n.tolist())
    s.quad(ce[0].tolist(),ce[1].tolist(),ce[2].tolist(),ce[3].tolist(),d.tolist())
Malha.barra=_barra
concreto, ferro, colisao = Malha(), Malha(), []
def caixa_rot(m, lo, hi, base, rot, faces='tbnsew', col=True):
    # caixa no espaço do lance (x lateral, z para frente) -> gira rot*90° em volta de y e soma base
    c=[[lo[0],lo[2]],[hi[0],hi[2]]]
    R=[(1,0,0,1),(0,1,-1,0),(-1,0,0,-1),(0,-1,1,0)][rot%4]
    pts=[(R[0]*x+R[1]*z, R[2]*x+R[3]*z) for x in (lo[0],hi[0]) for z in (lo[2],hi[2])]
    xs=[p[0] for p in pts]; zs=[p[1] for p in pts]
    L=[min(xs)+base[0], lo[1]+base[1], min(zs)+base[2]]; H=[max(xs)+base[0], hi[1]+base[1], max(zs)+base[2]]
    m.caixa(L,H,faces)
    if col: colisao.append([round(v,3) for v in L+H])
def lance(base, rot, solido, guarda_lados=(1,)):
    # 8 degraus subindo meio andar, para frente (+z local), largura LARG em x local [0, LARG]
    for i in range(NDEG):
        y0 = 0 if solido else max(0, i*RISE - .18)
        caixa_rot(concreto, [0, y0, i*TREAD], [LARG, (i+1)*RISE, (i+1)*TREAD], base, rot)
    for lado in guarda_lados:  # corrimão: 1 = lado de fora (x=LARG), 0 = x=0
        x = LARG-.03 if lado else .03
        R=[(1,0,0,1),(0,1,-1,0),(-1,0,0,-1),(0,-1,1,0)][rot%4]
        W_=lambda lx,y,lz: [R[0]*lx+R[1]*lz+base[0], y+base[1], R[2]*lx+R[3]*lz+base[2]]
        for i in (0, NDEG//2, NDEG-1):
            z=(i+.5)*TREAD; y=(i+1)*RISE
            ferro.barra(W_(x,y,z), W_(x,y+GUARDA,z))
        z0,z1=.5*TREAD,(NDEG-.5)*TREAD
        ferro.barra(W_(x,RISE+GUARDA,z0-.15), W_(x,NDEG*RISE+GUARDA,z1+.15))
        ferro.barra(W_(x,RISE+GUARDA*.5,z0), W_(x,NDEG*RISE+GUARDA*.5,z1), .018)
def patamar(lo, hi, guarda=()):
    concreto.caixa([lo[0], hi[1]-.18 if lo[1]>0 else 0, lo[2]], hi); colisao.append([lo[0], hi[1]-.18 if lo[1]>0 else 0, lo[2]]+list(hi))
    for g in guarda:  # (x0,z0,x1,z1) barra da guarda
        x0,z0,x1,z1=g
        y=hi[1]; L=max(abs(x1-x0),abs(z1-z0)); n=max(1,int(round(L/.9)))
        for k in range(n+1):
            t=k/n; ferro.barra([x0+(x1-x0)*t,y,z0+(z1-z0)*t],[x0+(x1-x0)*t,y+GUARDA,z0+(z1-z0)*t])
        ferro.barra([x0,y+GUARDA,z0],[x1,y+GUARDA,z1]); ferro.barra([x0,y+GUARDA*.5,z0],[x1,y+GUARDA*.5,z1],.018)
def gravar(nome):
    global concreto, ferro, colisao
    tex=Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'concreto.png')).convert('RGB')
    partes=[]; prims=[]; acc=[]; bvs=[]; buf=b''
    def add(d, tgt=None):
        nonlocal buf
        while len(buf)%4: buf+=b'\0'
        bvs.append({'buffer':0,'byteOffset':len(buf),'byteLength':len(d),**({'target':tgt} if tgt else {})}); buf+=d; return len(bvs)-1
    for mi,m in enumerate((concreto, ferro)):
        P=np.array(m.P,np.float32); N=np.array(m.N,np.float32); U=np.array(m.U,np.float32); I=np.array(m.I,np.uint16)
        a=len(acc)
        acc += [{'bufferView':add(P.tobytes(),34962),'componentType':5126,'count':len(P),'type':'VEC3','min':P.min(0).tolist(),'max':P.max(0).tolist()},
                {'bufferView':add(N.tobytes(),34962),'componentType':5126,'count':len(N),'type':'VEC3'},
                {'bufferView':add(U.tobytes(),34962),'componentType':5126,'count':len(U),'type':'VEC2'},
                {'bufferView':add(I.tobytes(),34963),'componentType':5123,'count':len(I),'type':'SCALAR'}]
        prims.append({'attributes':{'POSITION':a,'NORMAL':a+1,'TEXCOORD_0':a+2},'indices':a+3,'material':mi})
    o=io.BytesIO(); tex.save(o,'JPEG',quality=85); img=add(o.getvalue())
    g={'asset':{'version':'2.0','generator':'favela-strike escadas.py'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0,'name':nome}],
       'meshes':[{'primitives':prims}],'accessors':acc,'bufferViews':bvs,
       'materials':[{'pbrMetallicRoughness':{'baseColorTexture':{'index':0},'metallicFactor':0,'roughnessFactor':.95}},
                    {'pbrMetallicRoughness':{'baseColorFactor':[.16,.17,.18,1],'metallicFactor':.6,'roughnessFactor':.55}}],
       'textures':[{'source':0,'sampler':0}],'samplers':[{'magFilter':9729,'minFilter':9987,'wrapS':10497,'wrapT':10497}],
       'images':[{'bufferView':img,'mimeType':'image/jpeg'}]}
    while len(buf)%4: buf+=b'\0'
    g['buffers']=[{'byteLength':len(buf)}]
    js=json.dumps(g,separators=(',',':')).encode()
    while len(js)%4: js+=b' '
    open(os.path.join(SAIDA, nome + '.glb'),'wb').write(struct.pack('<III',0x46546C67,2,12+8+len(js)+8+len(buf))+struct.pack('<II',len(js),0x4E4F534A)+js+struct.pack('<II',len(buf),0x004E4942)+buf)
    tri=(len(concreto.I)+len(ferro.I))//3
    json.dump({'peca':nome,'colisao':colisao}, open(os.path.join(SAIDA, nome + '.colisao.json'),'w'))
    print(nome, tri, 'tris', len(colisao), 'caixas de colisão')
    concreto, ferro, colisao = Malha(), Malha(), []
W=LARG; G=.1  # vão entre os dois lances do U
# L: sobe para frente, patamar, vira 90° à direita e sobe
lance([0,0,0], 0, True, (0,1))
patamar([0,0,RUN],[W,AND/2,RUN+W], [(0,RUN+W,W,RUN+W),(0,RUN,0,RUN+W)])
lance([W,AND/2,RUN+W], 1, False, (0,1))   # rot 1: +z local vira +x
gravar('escada_L')
# U: sobe, patamar largo, volta subindo do outro lado (chega em cima ao lado de onde começou)
def u(andar, solido):
    y=andar*AND
    lance([0,y,0], 0, solido, (0,))
    patamar([0,y,RUN],[2*W+G,y+AND/2,RUN+W], [(0,RUN+W,2*W+G,RUN+W),(0,RUN,0,RUN+W),(2*W+G,RUN,2*W+G,RUN+W)])
    lance([2*W+G,y+AND/2,RUN], 2, False, (0,))  # rot 2: volta (-z), largura indo para -x
lance_y=None
u(0, True)
patamar([W+G,AND,-W],[2*W+G,AND,0], [(W+G,-W,2*W+G,-W),(2*W+G,-W,2*W+G,0)])
gravar('escada_U')
# Z: o U empilhado, 3 andares (sobe, vira, sobe, vira...)
for k in range(3):
    u(k, k==0)
    patamar([0,(k+1)*AND,-W],[2*W+G,(k+1)*AND,0], [(0,-W,2*W+G,-W),(0,-W,0,0),(2*W+G,-W,2*W+G,0)])
gravar('escada_Z')
