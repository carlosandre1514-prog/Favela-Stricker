# Uso: otimizar.py entrada.glb saida.glb altura_m [tex=512]
import json, struct, sys, io, numpy as np
from PIL import Image
import os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from info import ler, acc
f,saida,alt=sys.argv[1],sys.argv[2],float(sys.argv[3]); tam=int(sys.argv[4]) if len(sys.argv)>4 else 512
j,b=ler(f); p=j['meshes'][0]['primitives'][0]
P=acc(j,b,p['attributes']['POSITION']).astype(np.float32).copy()
N=acc(j,b,p['attributes']['NORMAL']).astype(np.float32).copy()
T=acc(j,b,p['attributes']['TEXCOORD_0']).astype(np.float32).copy()
I=acc(j,b,p['indices']).astype(np.uint32).ravel()
esc=alt/(P[:,1].max()-P[:,1].min())
c=np.array([(P[:,0].max()+P[:,0].min())/2,P[:,1].min(),(P[:,2].max()+P[:,2].min())/2],np.float32)
P=(P-c)*esc
im=j['images'][0]; bv=j['bufferViews'][im['bufferView']]
img=Image.open(io.BytesIO(b[bv.get('byteOffset',0):bv.get('byteOffset',0)+bv['byteLength']])).convert('RGB').resize((tam,tam),Image.LANCZOS)
import os
if os.environ.get('TEX'): img=Image.open(os.environ['TEX']).convert('RGB').resize((tam,tam),Image.LANCZOS)
o=io.BytesIO(); img.save(o,'JPEG',quality=85); jpg=o.getvalue()
idx=I.astype(np.uint16) if len(P)<65536 else I
partes=[P.tobytes(),N.tobytes(),T.tobytes(),idx.tobytes(),jpg]
buf=b''; vs=[]
for k,d in enumerate(partes):
    while len(buf)%4: buf+=b'\0'
    vs.append({'buffer':0,'byteOffset':len(buf),'byteLength':len(d),**({'target':34962} if k<3 else {'target':34963} if k==3 else {})}); buf+=d
while len(buf)%4: buf+=b'\0'
g={'asset':{'version':'2.0','generator':'favela-strike otimizar.py'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0,'name':saida.split('/')[-1][:-4]}],
 'meshes':[{'primitives':[{'attributes':{'POSITION':0,'NORMAL':1,'TEXCOORD_0':2},'indices':3,'material':0}]}],
 'accessors':[{'bufferView':0,'componentType':5126,'count':len(P),'type':'VEC3','min':P.min(0).tolist(),'max':P.max(0).tolist()},
  {'bufferView':1,'componentType':5126,'count':len(N),'type':'VEC3'},{'bufferView':2,'componentType':5126,'count':len(T),'type':'VEC2'},
  {'bufferView':3,'componentType':5123 if idx.dtype==np.uint16 else 5125,'count':len(idx),'type':'SCALAR'}],
 'bufferViews':vs,'buffers':[{'byteLength':len(buf)}],
 'materials':[{'pbrMetallicRoughness':{'baseColorTexture':{'index':0},'metallicFactor':0,'roughnessFactor':.9}}],
 'textures':[{'source':0,'sampler':0}],'samplers':[{'magFilter':9729,'minFilter':9987}],'images':[{'bufferView':4,'mimeType':'image/jpeg'}]}
js=json.dumps(g,separators=(',',':')).encode()
while len(js)%4: js+=b' '
out=struct.pack('<III',0x46546C67,2,12+8+len(js)+8+len(buf))+struct.pack('<II',len(js),0x4E4F534A)+js+struct.pack('<II',len(buf),0x004E4942)+buf
open(saida,'wb').write(out)
print(saida,len(out),'bytes',len(I)//3,'tris','dims',(P.max(0)-P.min(0)).round(2).tolist())
