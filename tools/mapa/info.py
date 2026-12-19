import json, struct, sys, io, numpy as np
from PIL import Image
def ler(f):
    b=open(f,'rb').read(); l=struct.unpack('<I',b[12:16])[0]
    j=json.loads(b[20:20+l]); bin_=b[20+l+8:]
    return j,bin_
def acc(j,bin_,i):
    a=j['accessors'][i]; bv=j['bufferViews'][a['bufferView']]
    n={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
    dt={5126:np.float32,5125:np.uint32,5123:np.uint16}[a['componentType']]
    o=bv.get('byteOffset',0)+a.get('byteOffset',0)
    return np.frombuffer(bin_,dt,a['count']*n,o).reshape(-1,n)
if __name__=='__main__':
  for f in sys.argv[1:]:
      j,bin_=ler(f); tri=0; mins=[];maxs=[]
      for m in j['meshes']:
          for p in m['primitives']:
              P=acc(j,bin_,p['attributes']['POSITION']); mins.append(P.min(0)); maxs.append(P.max(0))
              tri+=j['accessors'][p['indices']]['count']//3
      ims=[]
      for im in j.get('images',[]):
          bv=j['bufferViews'][im['bufferView']]; d=bin_[bv.get('byteOffset',0):bv.get('byteOffset',0)+bv['byteLength']]
          ims.append((Image.open(io.BytesIO(d)).size,im.get('mimeType'),len(d)))
      print(f,'tris',tri,'min',np.min(mins,0).round(3),'max',np.max(maxs,0).round(3),'nodes',[ (n.get('scale'),n.get('rotation')) for n in j['nodes']],'imgs',ims)
