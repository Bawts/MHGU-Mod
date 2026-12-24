"""Extract local GU geometry to inspect mesh batches and the compact single-exit plan."""
from pathlib import Path
import struct,zlib,math,json
from terrain import ground
from collections import Counter
out=Path(__file__).resolve().parents[2]/'04_build/副营地与快速旅行/P0/场景实验'
out.mkdir(parents=True,exist_ok=True)
arc=Path('D:/MHGU/data/romfs/nativeNX/arc/stage/m01d/a00.arc').read_bytes()
for i in range(struct.unpack_from('<H',arc,6)[0]):
 name,t,n,size,offset=struct.unpack_from('<64s4I',arc,12+i*80)
 if name.split(b'\0')[0].endswith(b'm01a00d'):
  data=zlib.decompress(arc[offset:offset+n])
  if data[:6]==b'MOD\x00\xd4\x00':break
else:raise ValueError('unexpected m01 camp')
def read(fmt,off):return struct.unpack_from('<'+fmt,data,off)
mesh,vbo,ibo=read('3I',48)
meshes=[]
for i in range(read('H',8)[0]):
 p=mesh+i*48
 count,=read('H',p+2)
 mat=(read('I',p+4)[0]>>12)&4095
 stride=data[p+10]
 start,bias,fmt,idx,num=read('5I',p+12)
 pts=[read('3f',vbo+(start+j)*stride+bias) for j in range(count)]
 assert all(abs(q)<1e6 for pt in pts for q in pt)
 strip=[];faces=[]
 for k in read('%dH'%num,ibo+2*idx):
  if k==65535:strip=[];continue
  assert start<=k<start+count
  strip.append(k-start)
  if len(strip)>=3 and len(set(strip[-3:]))==3:
   faces.append(strip[-3:] if len(strip)%2 else strip[-3:][::-1])
 meshes.append((mat,pts,faces))
assert len(meshes)==125 and sum(len(p) for _,p,_ in meshes)==31055
items=[]
def put(tag,ids,dx=0,dy=0,dz=0):
 for i in ids:
  mat,pts,faces=meshes[i]
  items.append([tag,i,mat,[[round(x+dx,2),round(y+dy,2),round(z+dz,2)] for x,y,z in pts],faces])
# Candidate batches grouped by spatial proximity to the vanilla interaction volumes.
put(1,[0,16,17,18,21,22,24,25,26,29,30,32,33,36,37,39,41,46,47,48,89,95],-1630,0,-1350)
put(2,[40,99,100,101],-1630,0,-850)
put(3,[34,51,56],-210,0,-1100)
# Clip a walkable patch from the native floor and level it for the fitting test.
poly=[];points=[]
for normal,a,b,c in ground(0):
 if normal[1]<.93:continue
 vs=[(p[0]-1630,p[2]-850) for p in (a,b,c)]
 for axis,sign,lim in [(0,1,850),(0,-1,850),(1,1,920),(1,-1,950)]:
  src=vs;vs=[]
  for j,u in enumerate(src):
   v=src[j-1]
   if (u[axis]*sign>lim)!=(v[axis]*sign>lim):
    r=(sign*lim-v[axis])/(u[axis]-v[axis])
    vs.append(tuple(v[t]+r*(u[t]-v[t]) for t in range(2)))
   if u[axis]*sign<=lim:vs.append(u)
 if len(vs)<3:continue
 k=len(points)
 points.extend([[round(x,2),-3,round(z,2)] for x,z in vs])
 poly.extend([[k,k+j,k+j+1] for j in range(1,len(vs)-1)])
items.append([0,-1,-1,points,poly])
# The outline is a design guide only, separate from GU assets.
with (out/'forest-fit.obj').open('w',encoding='ascii') as f:
 k=1
 for tag,i,mat,pts,faces in items:
  print('g batch_%d_mat_%d'%(i,mat),file=f)
  for xyz in pts:print('v',*xyz,file=f)
  for face in faces:print('f',*(x+k for x in face),file=f)
  k+=len(pts)
for _,i,m,pts,faces in items:
 assert faces and max(max(t) for t in faces)<len(pts)
doc=Path(__file__).with_name('view.html').read_text(encoding='utf8')
(out/'林地营地_网格试装.html').write_text(doc.replace('/*DATA*/',json.dumps(items,separators=(',',':'))),encoding='utf8')
print('MOD212',len(meshes),'batches, preview',len(items),sum(len(v[-1]) for v in items),'triangles')
