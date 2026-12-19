# pinta o reboco branco de uma cor (mantém sombra/sujeira). uso: pintar.py textura.png saida.png RRGGBB
import sys, numpy as np
from PIL import Image
im=np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.float32)/255
c=np.array([int(sys.argv[3][i:i+2],16) for i in (0,2,4)],np.float32)/255
mx=im.max(2); mn=im.min(2); s=(mx-mn)/np.maximum(mx,1e-4)
def ss(a,b,x): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
m=ss(.62,.8,mx)*(1-ss(.1,.2,s))
luz=np.clip(mx/.93,0,1.05)[...,None]
nova=c*luz
out=im*(1-m[...,None])+nova*m[...,None]
Image.fromarray((np.clip(out,0,1)*255).astype(np.uint8)).save(sys.argv[2])
