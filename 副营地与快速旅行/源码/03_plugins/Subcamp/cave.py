"""Build a local textured cave prototype from GU files. Run with cb-v010 Python."""
import sys, json, base64, io
import numpy as np
from PIL import Image
from assets import readarc,struct,zlib,Path
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(next((root/'01_reference/02_handoff').rglob('mtgu_tex.py')).parent))
from mtgu_tex import decode_mip,parse_tex
from landscapes import themes
theme=sys.argv[1] if len(sys.argv)>1 else 'forest'
title,areas,source,surfaces=themes[theme]
out=root/'04_build/副营地与快速旅行/P17'/theme
out.mkdir(exist_ok=True,parents=True)
import math
def stage(m,z=0,d='d'):
 a=list(readarc(f'arc/stage/m{m:02}{d}/a{z:02}.arc'))
 b=next(b for n,b in a if n.endswith(f'm{m:02}a{z:02}{d}') and b[:3]==b'MOD')
 return a,b
def read(b,fmt,off):return struct.unpack_from('<'+fmt,b,off)

def triangles(b,fmt):
 st,u,cnt,ix,n,k,_=fmt
 idx=np.array(read(b,str(n)+'H',ix),int)
 f=np.lib.stride_tricks.sliding_window_view(idx,3).copy()
 # Each FFFF restarts the strip, including its winding.
 j=np.arange(len(idx))
 odd=((j-np.maximum.accumulate(np.where(idx==65535,j+1,0)))[:-2]%2)==1
 f[odd]=f[odd,::-1]
 return f[(f.max(1)<65535)&(np.diff(np.sort(f,axis=1),axis=1)!=0).all(1)]-k

def groups(x,f):
 g=[]
 for j,face in enumerate(f):
  s=set(tuple(p) for p in x[face].round(1));js=[j]
  for a,h in g[:]:
   if s&a:s|=a;js.extend(h);g.remove((a,h))
  g.append((s,js))
 for _,js in sorted(g,key=lambda k:-len(k[1])):yield f[js]

from math import sin,cos,pi
textures={}
parts=[]
def material(a,key):
 data=next(v for n,v in a if n.endswith('-'+key+'_BM'))
 textures[key]=data

def add(name,key,v,uv,f):
 v=np.asarray(v,float);uv=np.asarray(uv,float);f=np.array(f,int)
 used,idx=np.unique(f.flatten(),return_inverse=True)
 assert used.min()>=0 and used.max()<len(v) and np.isfinite(uv[used]).all()
 parts.append((name,key,v[used],uv[used],idx.reshape(-1,3)))

a,b=stage(16)
for i,key in [(5,'camp03'),(6,'camp02'),(9,'camp01')]:
 material(a,key)
 o=read(b,'I',48)[0]+48*i
 k,off,fmt,start,n=read(b,'5I',o+12)
 assert b[o+10]==24 and fmt==0x207d603b
 v0=read(b,'I',52)[0]+off+24*k
 data=np.array([read(b,'3f4x2e',v0+j*24) for j in range(read(b,'H',o+2)[0])])
 x=data[:,:3]
 f=triangles(b,(24,v0,len(x),read(b,'I',56)[0]+2*start,n,k,fmt))
 if i==9:
  f=f[x[f,0].min(1)>-600]
  angle=-.06
  x=(x+[250,193,365])@np.array([[cos(angle),0,sin(angle)],[0,1,0],[-sin(angle),0,cos(angle)]])+[-260,0,-310]
  assert len(f)==374
  add('蓝色支给箱',key,x,data[:,3:],f)
 else:
  f=f[(x[f,0].min(1)>-1250)&(x[f,1].max(1)<180)&(x[f,2].min(1)>240)]
  angle=55525*2*pi/65536
  c,s=cos(angle),sin(angle)
  x=(x-[-566.903,-153.906,600.208])@np.array([[c,0,s],[0,1,0],[-s,0,c]])
  if i==5:
   # Exclude the two boxes and pole behind the sleeping platform.
   f=np.concatenate([g for g in groups(x,f) if x[g,2].mean()<390 and x[g,0].mean()>-300])
   assert len(f)==561,len(f)
  else:assert len(f)==105
  x[:,0]=(x[:,0]+55)*.89
  x[:,2]=215+(x[:,2]-43)*.60
  x[:,2]=np.where(x[:,2]>397,397+.21*(x[:,2]-397),x[:,2])
  # Preserve GU's sleep axis (+Z). Narrow the four-place deck and keep one pillow.
  if i==5:
   pieces=list(groups(x,f))
   pillows=[g for g in pieces if len(g)==78]
   assert len(pillows)==4
   chosen=min(pillows,key=lambda g:abs(x[g,0].mean()))
   pillow=np.unique(chosen)
   f=np.concatenate([g for g in pieces if len(g)!=78]+[chosen])
   px=x[pillow,0].copy()
  x[:,0]*=.39
  x[:,2]=210+(x[:,2]-215)*1.19
  if i==5:
   x[pillow,0]=(px-(px.min()+px.max())/2)*1.45
   assert abs(x[pillow,0].mean())<8 and x[pillow,2].min()>360
  span=np.ptp(x[f].reshape(-1,3),axis=0)
  assert span[2]>span[0] and x[f,2].max()<460
  add('床架与织毯' if i==5 else '铺席',key,x,data[:,3:],f)

a,_=stage(1)
material(a,'ki07')
for slot,(m,z,key) in zip(('wall','stone','floor'),surfaces):
 if theme=='moss' and slot=='stone':continue
 a,_=stage(m,z)
 textures[slot]=next(v for n,v in a if n.endswith('-'+key+'_BM'))
rng=np.random.default_rng(16)
def grid(name,key,v,uv):
 rows,cols=v.shape[:2];f=[]
 for j in range(rows-1):
  for i in range(cols-1):
   k=j*cols+i
   f.extend([[k,k+cols,k+1],[k+1,k+cols,k+cols+1]])
 add(name,key,v.reshape(-1,3),uv.reshape(-1,2),f)
z,x=np.mgrid[-1450:601:50,-600:601:50]
rise=np.clip((-z-600)/740,0,1)
slope=rise*33+rise*(10*np.sin(x/46)+6*np.cos(z/29))
grid('洞底','floor',np.stack([x,slope,z],2),np.stack([x,z],2)/350)
# Profiles follow the bed and box clearances, with a continuous arch over the exit.
profiles={
 'forest':[(0,490),(80,515),(185,530),(293,532),(387,475),(458,381),(533,206),(555,0)],
 'snow':[(0,457),(68,492),(169,530),(286,531),(357,452),(405,368),(443,205),(470,0)],
 'moss':[(0,476),(95,527),(190,520),(279,525),(355,432),(396,323),(415,180),(428,0)],
 'sand':[(0,477),(72,528),(164,487),(259,517),(321,471),(355,382),(380,257),(396,0)],
 'lava':[(0,486),(60,534),(216,549),(322,524),(414,470),(529,318),(604,206),(650,0)]}
angles=np.linspace(.31,2*pi-.31,41)
walls=[];uv=[]
for j,(height,radius) in enumerate(profiles[theme]):
 ring=[];coords=[]
 for i,t in enumerate(angles):
  slope={'snow':-28,'forest':18,'sand':-12,'moss':29,'lava':43}[theme]
  r=radius*(1+.044*sin(3*t+j*.36)+.032*cos(t*7-j*.21))
  y=height+min(1,radius/180)*(slope*sin(t)+rng.uniform(-11,11))
  if not j:y=-48
  if i in (0,40) and j<4:
   r,y=520,height if j else -48
   if theme!='lava':
    # Both sides share vertices with the lining, but not the same silhouette.
    side=1 if i==0 else -1
    bias={'forest':-1,'moss':1,'sand':-1,'snow':1}[theme]
    half=([186,148,157,105] if side==bias else [171,181,137,118])[j]
    front=([459,502,479,516] if side==bias else [514,471,508,487])[j]
    t=side*math.atan2(half,front)
    r=math.hypot(half,front)
    if j==3:y-=39+side*bias*18
  if theme=='snow' and 5.08<t<5.91 and j<4:r=max(r,576-12*j)
  if 2.46<t<3.83 and j<3:r=max(r,510)
  ring.append([sin(t)*r,y,-cos(t)*r])
  coords.append([i*.16,height/480])
 walls.append(ring);uv.append(coords)
# The additional columns at the mouth use the same UV scale as the side walls.
for j in range(3,len(walls)):
 left,right=np.array(walls[j][-1]),np.array(walls[j][0])
 for k in range(1,6):
  p=left+(right-left)*(k/5)
  p[1]+=([0,32,63,54,29,0] if j==3 and theme!='lava' else [0,22,35,27,17,0])[k]*(7-j)/4
  walls[j].append(p);uv[j].append([(40+k)*.16,p[1]/480])
# Unwrap the ice as one cap. The tunnel starts on exactly the same UVs.
def ice_uv(v):
 xz=v[...,[0,2]]
 r=np.linalg.norm(xz,axis=-1,keepdims=True)
 return [.5,.59]+xz*(1+np.maximum(0,440-v[...,1:2])*.78/np.maximum(r,1))/2240
if theme=='snow':
 uv=[ice_uv(np.array(row)) for row in walls]
grid('侧壁','wall',np.array(walls[:3]+[walls[3][:41]]),np.array(uv[:3]+[uv[3][:41]]))
grid('拱肩','wall',np.array(walls[3:5]),np.array(uv[3:5]))
roof=np.array(walls[4:])
grid('洞顶','wall',roof,ice_uv(roof) if theme=='snow' else roof[:,:,[0,2]]/540)
# Use the same boundary vertices for the vault and the tunnel, including the jambs.
lip=np.array([r[-1] for r in walls[:3]]+walls[3][40:]+[r[0] for r in walls[2::-1]])
# Keep the walkable throat clear. Beyond the trigger each passage follows
# a different offset, taper and slope. Close the dark ones around a bend.
profiles_out={
 'forest':([0,-14,-60,-151,-268,-401], [156,173,132,145,114,107], [296,306,236,218,205,187]),
 'moss':([0,23,62,146,256,376], [168,154,148,125,118,112], [290,262,250,217,191,174]),
 'snow':([0,-23,-56,-117,-250,-421], [163,183,158,117,143,121], [288,308,251,231,220,192]),
 'sand':([0,18,42,108,218,397], [158,144,141,124,113,98], [266,283,244,216,203,184]),
 'lava':([0,-26,-73,-146,-277,-436], [167,165,148,136,118,101], [304,276,246,262,229,218])}
offset,width,top=profiles_out[theme]
lining=[lip]
rng_t=np.random.default_rng(351+list(profiles_out).index(theme))
for j,depth in enumerate([561,680,823,996,1176,1330]):
 row=[]
 for i,(u,h) in enumerate([(-1,-.5),(-.95,.26),(-1,.56),(-.75,.83),(-.52,.94),(-.24,1),(.18,.98),(.55,.91),(.8,.76),(.96,.57),(.92,.23),(1,-.5)]):
  dx,dy,dz=rng_t.uniform(-1,1,3)
  row.append([offset[j]+width[j]*u+dx*(9 if not j else 21),top[j]*h+dy*16,-depth+dz*(14 if not j else 32)])
 lining.append(row)
# Fade into a narrowing rock pocket beyond the second bend.
tip=np.array(lining[-1])
tip[:,0]=offset[-1]+.45*(tip[:,0]-offset[-1])
tip[:,1]*=.48
tip[:,2]-=131
lining.extend([tip,np.tile([offset[-1],-80,-1550],(len(lip),1))])
lining=np.array(lining)
assert np.min(abs(lining[:2,[0,1,2,-3,-2,-1],0]))>109
tunnel_uv=np.empty((*lining.shape[:2],2))
# Carry the wall UVs over the seam before unwrapping down the passage.
rim=np.array([r[-1] for r in uv[:3]]+list(uv[3][40:])+[r[0] for r in uv[2::-1]])
rim[-3:,0]+=7
rim[-4,0]=7
for j in range(len(lining)):
 v=(lip[:,2]-lining[j,:,2])/495
 tunnel_uv[j,:,0]=rim[:,0]+v*np.linspace(-1,1,len(lip))
 tunnel_uv[j,:,1]=rim[:,1]+v*np.sin(np.linspace(0,pi,len(lip)))
if theme=='snow':
 tunnel_uv=np.broadcast_to(ice_uv(lip),tunnel_uv.shape).copy()
 tunnel_uv[:,:,1]+=(lining[:,:,2]-lip[:,2])/5800
 assert all(np.min(t)>0 and np.max(t)<1 for t in [*uv,tunnel_uv])
grid('出营通道','wall',lining,tunnel_uv)
def beam(name,mid,size,angle=0):
 v=[];uv=[];f=[]
 for axis in range(3):
  for sign in [-1,1]:
   k=len(v)
   for p,q in [(-1,-1),(1,-1),(1,1),(-1,1)]:
    xyz=np.roll([sign,p,q],axis)*np.array(size)/2
    X,Y,Z=xyz
    v.append(np.array(mid)+[X*cos(angle)-Y*sin(angle),X*sin(angle)+Y*cos(angle),Z])
    uv.append([(p+1)*.23,(q+1)*.5])
   f.extend([[k,k+1,k+2],[k,k+2,k+3]])
 add(name,'ki07',v,uv,f)
for side in [-1,1]:
 if theme=='lava':
  beam('洞口立柱',[side*151,138,-456],[35,300,44],side*-.038)
  beam('斜撑',[side*111,236,-442],[23,133,27],side*.79)
 beam('床脚',[side*62,16,330],[24,35,216])
if theme=='lava':beam('过梁',[0,290,-453],[390,39,51])
if theme=='lava':
 for h in [326,356]:beam('矿道加固横木',[0,h,-458],[443,23,44],.01)
beam('床板',[0,23,330],[160,13,216])

# Reuse the connected pieces with their original texture coordinates.
src={
 'snow':(3,4,10,'turara1'),'moss':(7,3,3,'wood01'),
 'forest':(2,11,34,'taiboku'),'sand':(5,11,11,'iwaka05'),'lava':(8,5,16,'rock03')}
m,z,mesh,tex=src[theme]
a,b=stage(m,z)
textures['detail']=next(v for n,v in a if n.endswith('-'+tex+'_BM'))
o=read(b,'I',48)[0]+48*mesh
k,off,fmt,start,n=read(b,'5I',o+12)
stride=b[o+10]
assert (stride,fmt) in [(32,0x926fd032),(24,0x207d603b)]
v0=read(b,'I',52)[0]+off+stride*k
data=np.array([read(b,'3f8x2e' if stride==32 else '3f4x2e',v0+j*stride) for j in range(read(b,'H',o+2)[0])])
faces=triangles(b,(stride,v0,len(data),read(b,'I',56)[0]+2*start,n,k,fmt))
pieces=list(groups(data[:,:3],faces))
def place(label,index,center,size,angle=0):
 f=pieces[index];x=data[:,:3]
 lo=x[f].min((0,1));hi=x[f].max((0,1))
 model=((x-lo)/(hi-lo)-.5)*size
 c,s=cos(angle),sin(angle)
 model=model@np.array([[c,0,s],[0,1,0],[-s,0,c]])+center
 add(label,'detail',model,data[:,3:],f)
def ridge(name,key,centers,widths,depths,steps=10):
 v=[];uv=[]
 for j,(x,y,z) in enumerate(centers):
  row=[];coords=[]
  for i in range(steps+1):
   t=i*pi*2/steps
   row.append([x+widths[j]*cos(t),y,z+depths[j]*sin(t)])
   coords.append([i/steps,y/410])
  v.append(row);uv.append(coords)
 grid(name,key,np.array(v),np.array(uv))
if theme=='snow':
 # Large drifts instead of the repeated rock ring.
 for t in [.88,1.26,1.88,2.38,4.03,4.62,5.14]:
  radius=560 if t>5 else 500
  x,z=sin(t)*radius,-cos(t)*radius
  h=84+40*sin(4*t)
  ridge('积雪坡','floor',[(x,-30,z),(x,h*.48,z),(x,h,z)],[149,108,0],[134,117,0],16)
 # A short expedition banner to the right, clear of the doorway and hearth.
 beam('路旗立杆',[186,96,-397],[8,205,9])
 beam('路旗横杆',[217,185,-397],[85,7,8])
 cloth=[];pattern=[]
 for j in range(9):
  row=[];coords=[]
  for i in range(7):
   u,v=i/6,j/8
   row.append([191+60*u+3*v,188-93*v-13*v**5*(1-abs(2*u-1)),-391+sin(u*8+v)*v*7+v*11])
   coords.append([.507+.48*u,.004+.487*v])
  cloth.append(row);pattern.append(coords)
 grid('雪山纹样路旗','stone',np.array(cloth),np.array(pattern))
 ridge('旗杆积雪','floor',[(196,-12,-407),(195,14,-404),(188,32,-400)],[55,39,0],[49,36,0],12)
 for i,t in enumerate([.94,1.16,1.89,2.04,3.98,4.14,4.26,5.1]):
  h=160+(i*53)%152
  place('冰笋',i%2*2,(455*sin(t),h/2-24,-455*cos(t)),(115,h,122),t)
elif theme=='moss':
 for i,t in enumerate([.99,1.8,2.46,3.96,4.54,5.21]):
  place('沼泽老树',i%2,(477*sin(t),165,-477*cos(t)),(198,466,170),t)
 for sign in [-1,1]:
  for j in range(2):
   x=sign*(210+72*j);z=-478+11*j
   ridge('盘根拱门','detail',[(x,-55,z),(x-12*sign,110,z),(x-23*sign,215-26*sign,z-19),(x*.70+19,277-21*sign,z+18),(x*.51+24,315-18*sign,z+15),(x*.33+24,344-13*sign,z-17),(x*.26+26,400,z-98)],[53,34,33,34,43,47,46],[56,43,39,40,48,52,36])
 # A broken stump near the hearth and low spreading roots on the other bank.
 ridge('朽木','detail',[(455,-26,85),(440,29,82),(449,100,72),(456,126,70),(456,123,70)],
       [98,70,48,43,0],[111,85,63,51,0],12)
 for side in (-1,1):
  for j in range(3):
   z=(82 if side==1 else 120)+86*(j-1)
   reach=(382,343,367)[j] if side<0 else (370,391,352)[j]
   centers=[(side*559,92-21*j,z+12),(side*448,24+9*(j==1),z),(side*(reach+45),7,z+21),(side*reach,-12,z+52)]
   v=[];uv=[]
   for n,((x,y,z),r) in enumerate(zip(centers,[49,33,17,6])):
    v.append([(x,y+r*sin(k*pi/5),z+r*cos(k*pi/5)) for k in range(11)])
    uv.append([(k/10,n*.34) for k in range(11)])
   grid('贴地盘根','detail',np.array(v),np.array(uv))
elif theme=='sand':
 for side,depth in [(-1,580),(1,732),(-1,882)]:
  x=side*157+max(0,depth-620)*.16
  ridge('砂岩碎块','stone',[(x,-25,-depth),(x,28,-depth+8),(x+12,56,-depth)],[54,47,0],[94,61,0],8)
 for t in [.84,1.35,1.94,2.28,4.05,4.52,5.09]:
  x,z=sin(t)*495,-cos(t)*495
  for h in [28,100+36*sin(t*4)]:
   place('风蚀岩台',0,(x,h,z),(325,118,194),t+.25)
 for x,y in [(-251,244),(235,282)]:
  place('砂岩顶板',0,(x,y,-453),(195,127,201),.08)
elif theme=='lava':
 # Separate outcrops, with some shafts buried into the wall.
 outcrops=[(.83,501,82,68),(1.04,488,154,61),
           (1.92,483,133,84),(2.18,495,232,69),(2.37,478,76,46),
           (4.35,491,184,82),(4.59,468,106,58)]
 for i,(t,r,h,w) in enumerate(outcrops):
  x,z=sin(t)*r,-cos(t)*r
  lean=sin(t*7)*18
  ridge('柱状节理','stone',[(x,-44,z),(x+lean,h-13,z),(x+lean,h,z+7),(x+lean,h+5,z+8)],
        [w*1.13,w,.76*w,0],[w,w*.89,w*.7,0],6)
 for i,t in enumerate([.76,1.13,1.27,1.87,2.29,2.46,3.99,4.54,4.79]):
  w=41+31*(1+cos(t*11))
  place('火山岩屑',i%3,(410*sin(t),5,-410*cos(t)),(w,w*.4,w*.87),t)
else:
 for i,t in enumerate([1.14,1.46,2.21,4.11,4.48,5.12]):
  place('山林古木',i%2,(471*sin(t),106,-471*cos(t)),(234,309,241),t)
  x,z=sin(t)*445,-cos(t)*445
  ridge('林地青石','stone',[(x,-20,z),(x,48,z),(x,76,z)],[99,74,0],[87,68,0])

# Embed local outcrops in the two different shoulders of the passage.
for side,j in [(-1,1),(1,2),(-1,3),(1,4)]:
 a=lining[j,1 if side<0 else -2]
 w=84 if j==1 else 128
 if theme in ('sand','snow'):continue
 if theme=='lava':
  place('洞道岩缘',0,(a[0]+side*23,47,a[2]),(w,152,181),side*.42)
 else:
  ridge('盘曲树根','detail',[(a[0]+side*38,-46,a[2]),(a[0]+side*9,62,a[2]+22),(a[0]+side*19,167,a[2]-31),(a[0]-side*38,246,a[2]-42),(a[0]-side*83,306,a[2]-55)],[62,42,33,24,0],[84,68,53,39,0])
# Flare the base of the walls with offset, partly buried rock shelves.
for j,side in [(1,-1),(2,1),(3,-1),(3,1),(4,-1),(5,1)]:
 x,_,z=lining[j,1 if side<0 else -2]
 w=32 if j==1 else 41+9*sin(j)
 h=29 if j==1 else 43+13*cos(j+side)
 v=[];coords=[]
 for y,r in [(-55,1.34),(h*.52,1),(h,.63),(h*1.13,0)]:
  row=[];uvrow=[]
  for k in range(10):
   t=2*pi*k/9
   u=x+side*(13+y*.22)+r*w*cos(t)*(1+.19*sin(3*t))
   d=z+side*17+r*92*sin(t)
   row.append([u,y+r*8*cos(2*t),d])
   uvrow.append([.48+(u-x+y*.4)/450,.52+(d-z+y*.65)/530])
  v.append(row);coords.append(uvrow)
 grid('岩脚','wall',np.array(v),np.array(coords))

def prop(m,z,i,key):
 a,b=stage(m,z)
 material(a,key)
 o=read(b,'I',48)[0]+48*i
 k,off,fmt,start,n=read(b,'5I',o+12)
 assert b[o+10]==24 and fmt==0x207d603b
 v0=read(b,'I',52)[0]+off+24*k
 data=np.array([read(b,'3f4x2e',v0+j*24) for j in range(read(b,'H',o+2)[0])])
 f=triangles(b,(24,v0,len(data),read(b,'I',56)[0]+2*start,n,k,fmt))
 return data[:,:3],data[:,3:],f

if theme=='moss':
 # Keep the original caps and stems together. Bury the pointed ends under the floor.
 for mesh,clusters in [
  (72,[(0,(-388,25,64),76),(1,(-361,14,86),46),(3,(-358,23,44),62),
       (2,(-381,12,26),39),(1,(-395,13,187),42),(0,(-375,7,207),29),
       (2,(370,16,165),48),(3,(356,10,144),32)]),
  (76,[(1,(403,92,78),61),(2,(395,67,40),45),(3,(392,48,93),55)])]:
  x,u,f=prop(13,10,mesh,'mush01')
  pieces=list(groups(x,f))
  for index,center,size in clusters:
   g=pieces[index]
   lo=x[g].min((0,1));hi=x[g].max((0,1))
   v=(x-(lo+hi)/2)*(size/max(hi-lo))+center
   add('林下菇' if mesh==72 else '层菌','mush01',v,u,g)
m,z,mesh,key,index,label,pos,length={
 'forest':(2,12,20,'komono',0,'山林木桶',(-354,-79),90),
 'moss':(13,10,62,'komono',0,'原生林编筐',(-352,-102),75),
 'lava':(12,10,6,'komon00',0,'矿区物资桶',(-363,-55),101),
 'sand':(5,11,24,'item01',1,'旧沙漠火把',(196,-367),156),
 'snow':(12,10,13,'komon02',0,'补给布包',(-359,-74),91)}[theme]
x,u,f=prop(m,z,mesh,key)
textures['supplies']=textures.pop(key)
g=list(groups(x,f))[index]
lo=x[g].min((0,1));hi=x[g].max((0,1))
p=(x-[(lo[0]+hi[0])/2,lo[1],(lo[2]+hi[2])/2])*length/max(hi-lo)
add(label,'supplies',p+[pos[0],-3,pos[1]],u,g)
# Separate opaque cargo meshes, each with its own ground contact.
def cargo(mesh,key,slot,index,label,pos,length,turn):
 x,u,f=prop(12,10,mesh,key)
 textures[slot]=textures.pop(key)
 g=list(groups(x,f))[index]
 lo=x[g].min((0,1));hi=x[g].max((0,1))
 p=(x-[(lo[0]+hi[0])/2,lo[1],(lo[2]+hi[2])/2])*length/max(hi-lo)
 c,s=cos(turn),sin(turn)
 p=p@np.array([[c,0,s],[0,1,0],[-s,0,c]])+[pos[0],-3,pos[1]]
 add(label,slot,p,u,g)
barrel,crate,sack,turn={
 'forest':((310,-182),(190,-264),(-211,278),.34),
 'snow':((264,-249),(322,-143),(-183,307),-.17),
 'sand':((298,-185),(160,-250),(-236,261),.25),
 'moss':((253,-264),(306,-144),(-170,313),-.39),
 'lava':((308,-163),(182,-269),(-214,279),.08)}[theme]
cargo(6,'komon00','barrel',1,'储备木桶',barrel,94,turn)
cargo(5,'komon00','crate',11,'木箱',crate,77,-turn)
cargo(13,'komon02','sack',1,'扎口物资袋',sack,99,.42-turn)
# The glTF uses metres. Keep the source meshes in GU units for alignment.
blob=bytearray()
doc=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[])],nodes=[],meshes=[],accessors=[],bufferViews=[],images=[],textures=[],materials=[])
def view(data):
 i=len(doc['bufferViews'])
 doc['bufferViews'].append(dict(buffer=0,byteOffset=len(blob),byteLength=len(data)))
 blob.extend(data)
 blob.extend(bytes(-len(blob)%4))
 return i
def stream(a,kind):
 a=np.ascontiguousarray(a,dtype='<u2' if kind=='SCALAR' else '<f4')
 rec=dict(bufferView=view(a.tobytes()),componentType=5123 if kind=='SCALAR' else 5126,count=len(a),type=kind)
 if kind=='VEC3': rec.update(min=a.min(0).tolist(),max=a.max(0).tolist())
 doc['accessors'].append(rec)
 return len(doc['accessors'])-1
for i,(key,data) in enumerate(textures.items()):
 buf=io.BytesIO()
 Image.fromarray(decode_mip(parse_tex(data))).save(buf,format='PNG')
 doc['images'].append(dict(bufferView=view(buf.getvalue()),mimeType='image/png'))
 doc['textures'].append(dict(source=i))
 doc['materials'].append(dict(name=key,doubleSided=True,pbrMetallicRoughness=dict(baseColorTexture=dict(index=i),metallicFactor=0,roughnessFactor=1)))
for i,(name,key,v,uv,f) in enumerate(parts):
 p=v[f]
 f=f[np.linalg.norm(np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]),axis=1)>.01]
 assert f.min()>=0 and f.max()<len(v)<65536 and len(f)
 prim=dict(attributes=dict(POSITION=stream(v/100,'VEC3'),TEXCOORD_0=stream(uv,'VEC2')),indices=stream(f.flatten(),'SCALAR'),material=list(textures).index(key))
 doc['meshes'].append(dict(name=name,primitives=[prim]))
 doc['nodes'].append(dict(name=name,mesh=i))
 doc['scenes'][0]['nodes'].append(i)
doc['buffers']=[dict(byteLength=len(blob))]
j=json.dumps(doc,separators=(',',':'),ensure_ascii=False).encode()
j+=b' '*(-len(j)%4)
glb=struct.pack('<4sIII4s',b'glTF',2,28+len(blob)+len(j),len(j),b'JSON')+j+struct.pack('<I4s',len(blob),b'BIN\0')+blob
assert len(glb)==read(glb,'I',8)[0]
(out/'洞穴副营地.glb').write_bytes(glb)
html=Path(__file__).with_name('cave.html').read_text(encoding='utf8')
(out/'洞穴副营地预览.html').write_text(html.replace('THEME_TITLE',title).replace('SURFACES',source).replace('AREAS','、'.join(areas.values())).replace('MODEL_DATA',base64.b64encode(glb).decode()),encoding='utf8')
print('GLB',len(parts),'meshes',len(textures),'textures',len(glb),'bytes')










