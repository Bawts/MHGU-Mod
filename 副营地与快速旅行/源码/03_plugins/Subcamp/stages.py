"""Create independent c00 stage archives without replacing vanilla a00."""
from pathlib import Path
import struct,zlib
import numpy as np
import terrain as t
from assets import root
from landscapes import themes
base=Path(__file__).resolve().parents[2]/'04_build/副营地与快速旅行/P17'
out=base.parent/'P28'/'副营地与快速旅行/romfs/nativeNX/arc/stage'
# Selected by scanning zone 0 for broad, nearly level ground clear of SIS exits.
centres={1:(-12,388),2:(360,-890),3:(5320,2680),4:(50,1885),5:(-1640,-1470),6:(1266,-1152),7:(-1915,-420),8:(225,-940),11:(-1255,-352),12:(850,-1000),13:(-80,2353),14:(-631,1525),22:(-1824,2940),23:(-580,2686),24:(2532,-3183)}
assert centres.keys()==t.routes.keys()
def read(b,fmt,o):return struct.unpack_from('<'+fmt,b,o)
def entries(b):
 assert b[:6]==b'ARC\0\x11\0'
 for i in range(read(b,'H',6)[0]):
  n,k,l,m,o=read(b,'64s4I',12+i*80)
  yield n.rstrip(b'\0'),k,m,b[o:o+l]
def pack(b):return len(b)|0x40000000,zlib.compress(b,3)
def ground(m):
 x,z=centres[m]
 t.d=(t.root/('stage/map_com/m%02d.arc'%m)).read_bytes()
 ss=[s for n,s in (t.get(i) for i in range(95)) if s[:3]==b'SIS']
 f,w=t.ground(0),t.ground(len(ss))
 # The hunter stands below the canopy in Primal Forest (observed Y=-224).
 levels=[h for h,n in t.heights(f,x,z) if n>.85]
 y=min(levels,key=lambda h:abs(h+224)) if m==13 else max(levels)
 if m==13:assert abs(y+224)<2
 assert t.walls(w,x,z,y)>390,m
 off=28+28*read(ss[0],'I',24)[0]
 for j in range(read(ss[0],'I',off)[0]):
  a,b,c,r,h=read(ss[0],'3f4x2f',off+8+j*28)
  if m==12 and b==-6000 and h==5900:continue # abyss volume, checked against floor below
  assert abs(y-b)>h+110 or np.hypot(x-a,z-c)>r+400,m
  assert abs(y-b)>h+110 or np.hypot(x-a,z+np.clip(c-z,-540,-280)-c)>r+90,(m,j)
 assert min(t.walls(w,x,z-u,y) for u in range(300,541,40))>135,m
 def height(dx,dz):
  X,Z=x+dx,z+dz
  H=np.full(X.shape,1e6)
  for normal,a,b,c in f:
   if normal[1]<.80:continue
   x1,y1,z1=a;x2,y2,z2=b;x3,y3,z3=c
   det=(z2-z3)*(x1-x3)+(x3-x2)*(z1-z3)
   if abs(det)<.001:continue
   u=((z2-z3)*(X-x3)+(x3-x2)*(Z-z3))/det
   v=((z3-z1)*(X-x3)+(x1-x3)*(Z-z3))/det
   h=u*y1+v*y2+(1-u-v)*y3-y
   ok=(u>=-1e-5)&(v>=-1e-5)&(u+v<=1.00001)&(abs(h)<abs(H))
   H[ok]=h[ok]
  return H
 dx,dz=np.mgrid[-360:361:20,-360:361:20]
 sel=dx*dx+dz*dz<=350**2
 H=height(dx[sel],dz[sel])
 assert np.max(abs(H))<(85 if m==12 else 65),(m,H.min(),H.max())
 if m==12:
  u,v=np.mgrid[-290:291:5,-290:166:5]
  usable=(u*u+v*v<=290**2)&(u+v>=-345)&(u-v<=321)
  # Keep the left edge parallel to the native forced-camera boundary.
  usable &= u>=-91-.16*np.maximum(0,v+220)
  dx,dz=np.mgrid[-80:81:5,-550:-249:5]
  U=np.r_[u[usable],dx.ravel()]
  V=np.r_[v[usable],dz.ravel()]
  floor=height(U,V)+y
  assert floor.min()>-92 and floor.max()<30,(floor.min(),floor.max(),U[floor.argmin()],V[floor.argmin()])
  n,cam=t.get(85)
  assert n.endswith('m12a00d-cam') and cam[:3]==b'XFS'
  for start in (1441,1677):
   quad=[read(cam,'2f',start+12*j+4) for j in (0,1,3,2)]
   outside=np.zeros(len(U),bool)
   for (a,b),(c,d) in zip(quad,quad[1:]+quad[:1]):
    side=((x+U-a)*(d-b)-(z+V-b)*(c-a))/np.hypot(c-a,d-b)
    outside|=side>17
   assert outside.all(),(start, U[~outside][:5],V[~outside][:5])
  print('PASS m12 camera volumes and abyss clearance',len(U),'samples',floor.min())
 if m==13:assert abs(height(np.array([-41]),np.array([-111]))[0]+y+224)<2
 dx,dz=np.mgrid[-80:81:10,-540:-270:10]
 assert np.max(abs(height(dx,dz)))<50,m
 print('floor',m,round(H.min()),round(H.max()))
 return (x,y,z),height
def adapt(raw,center,height,m):
 b=bytearray(raw)
 count=read(b,'H',8)[0]
 mo,vo,io=read(b,'3I',48)
 assert mo+count*192==vo and read(b,'I',128)[0]==count
 for i in range(count):
  o=mo+48*i
  k=read(b,'I',o+12)[0]
  assert b[o+10]==24 and read(b,'H',o+38)[0]==i+1
  xyz=np.ndarray((read(b,'H',o+2)[0],3),'<f4',buffer=b,offset=vo+24*k,strides=(24,4))
  # Match the visual floor to GU's native ground. Keep furniture rigid.
  mat=read(b,'I',o+4)[0]>>12&4095
  if mat==26:
   h=height(xyz[:,0].astype(float),xyz[:,2].astype(float))
   xyz[:,1]+=np.where(abs(h)<75,h,0)*np.clip((700+xyz[:,2])/150,0,1)
  elif mat in (23,24,25,27):
   if m==12 and mat==24:
    xyz[:,0]+=135
    xyz[:,2]+=25
   dx,_,dz=(xyz.min(0)+xyz.max(0))*.5
   h=height(np.array([dx]),np.array([dz]))[0]
   if abs(h)<75:xyz[:,1]+=h
  elif mat in (2,3,6):
   dx,dz=(-260,-310) if mat==6 else (0,290)
   h=height(np.array([dx]),np.array([dz]))[0]
   if abs(h)<75:xyz[:,1]+=h
  xyz+=center
  lo=xyz.min(0);hi=xyz.max(0);mid=(hi+lo)/2;extent=(hi-lo)/2
  ob=mo+count*48+144*i
  struct.pack_into('<12f',b,ob+16,*mid,np.linalg.norm(extent),*lo,0,*hi,0)
  struct.pack_into('<8f',b,ob+112,*mid,1,*extent,0)
 assert b[io:]==raw[io:]
 return b,vo,io
def hide(raw):
 b=bytearray(raw)
 mo,vo,io=read(b,'3I',48)
 for j in range(read(b,'H',8)[0]):
  start,count=read(b,'2I',mo+48*j+24)
  o=io+2*start
  b[o:o+2*count]=b[o:o+2]*count
 assert len(b)==len(raw) and b[:io]==raw[:io]
 return b
def build(m,theme):
 center,height=ground(m)
 entries0=list(entries((base/theme/'cave.arc').read_bytes()))
 art=entries0[:-2];mr,model=entries0[-2:]
 mod,vo,io=adapt(zlib.decompress(model[3]),center,height,m)
 # Identify the staged VBO at load time, before placing the player.
 signature=read(mod,'3I',vo)
 days=0
 for d in 'dn':
  folder='m%02d%s'%(m,d)
  src=root/'arc/stage'/folder/'a00.arc'
  if not src.exists():continue
  days+=1
  assert not src.with_name('c00.arc').exists()
  key=('m%02da00%s'%(m,d)).encode()
  original=src.read_bytes()
  records=[];changed=[]
  for name,kind,sz,chunk in entries(original):
   if name.endswith(b'\\'+key) and kind==mr[1]:
    records.extend(art)
    sz,chunk=mr[2:];changed.append('mrl')
   elif name.endswith(b'\\'+key) and kind==model[1]:
    sz,chunk=pack(mod);changed.append('mod')
   elif kind==model[1]:
    sz,chunk=pack(hide(zlib.decompress(chunk)))
   records.append((name,kind,sz,chunk))
  assert sorted(changed)==['mod','mrl'],folder
  arc=bytearray(32768);arc[:12]=original[:12]
  struct.pack_into('<H',arc,6,len(records))
  for i,(name,k,sz,chunk) in enumerate(records):
   struct.pack_into('<64s4I',arc,12+80*i,name,k,len(chunk),sz,len(arc))
   arc.extend(chunk)
  file=out/folder/'c00.arc';file.parent.mkdir(parents=True,exist_ok=True)
  file.write_bytes(arc)
  assert list(entries(file.read_bytes()))==records
  assert not any(path.endswith((b'-sky07_BM',b'-enkei04_BM')) for path,*_ in art)
  for name,k,sz,chunk in records:
   if k in (mr[1],model[1]):
    data=zlib.decompress(chunk)
    assert len(data)==sz&0x3fffffff
    if name.endswith(b'\\'+key):assert data==(mod if k==model[1] else zlib.decompress(mr[3]))
 assert days==(2 if m in (1,2,3,4) else 1)
 return '[%d]={{%f,%f,%f,0},%d,{%du,%du,%du}},'%(m,*center,io-vo,*signature)
rows=[build(m,theme) for theme,(_,areas,_,_) in themes.items() for m in areas]
Path(__file__).with_name('build').joinpath('rooms.h').write_text('static const Room rooms[25]={\n'+'\n'.join(rows)+'\n};\n')
print('PASS 15 interiors, 19 isolated archives, original stage paths untouched')
