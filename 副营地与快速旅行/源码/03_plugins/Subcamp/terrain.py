import csv,struct,zlib
from pathlib import Path
root=Path("D:/MHGU/data/romfs/nativeNX/loc/arc")
d=(root/"stage/map_com/m01.arc").read_bytes()
def get(i):
 name,t,n,size,off=struct.unpack_from('<64s4I',d,12+80*i)
 return name.rstrip(b'\0').decode(),zlib.decompress(d[off:off+n])


def ground(i):
 n,b=get(i);x,y,z=struct.unpack_from('<3I',b,20)
 off=260+80*struct.unpack_from('<H',b,16)[0]+x*28
 while b[off:off+4] in (b'PPPP',b'xxxx'):off+=112
 vs=[struct.unpack_from('<3f',b,off+y*32+16*j) for j in range(z)]
 fs=[]
 for g in range(struct.unpack_from('<H',b,16)[0]):
  start,count,first,size=struct.unpack_from('<4I',b,136+80*g)
  for j in range(start,start+count):
   r=struct.unpack_from('<3f3H',b,off+j*32)
   assert max(r[3:])<size and abs(sum(e*e for e in r[:3])-1)<.003
   fs.append((r[:3],*(vs[first+k] for k in r[3:])))
 return fs
def heights(fs,x,z):
 for normal,a,b,c in fs:
  x1,y1,z1=a;x2,y2,z2=b;x3,y3,z3=c
  det=(z2-z3)*(x1-x3)+(x3-x2)*(z1-z3)
  if abs(det)<1e-4:continue
  t=((z2-z3)*(x-x3)+(x3-x2)*(z-z3))/det
  u=((z3-z1)*(x-x3)+(x1-x3)*(z-z3))/det
  if t>=-1e-5 and u>=-1e-5 and t+u<=1.00001:yield round(t*y1+u*y2+(1-t-u)*y3,2),round(normal[1],3)
import math
def walls(fs,x,z,h):
 ds=[]
 for n,a,b,c in fs:
  if max(a[1],b[1],c[1])<h-30 or min(a[1],b[1],c[1])>h+200:continue
  for p,q in ((a,b),(b,c),(c,a)):
   dx,dz=q[0]-p[0],q[2]-p[2]
   t=max(0,min(1,((x-p[0])*dx+(z-p[2])*dz)/max(1e-6,dx*dx+dz*dz)))
   ds.append(math.hypot(x-p[0]-t*dx,z-p[2]-t*dz))
 return min(ds,default=1e5)


# The survey fixes the actual pose. Only the HUD anchors are adjusted for legibility.
anchors={
 1: [[142,96],[183,231]],
 2: [[158,135],[74,48]],
 3: [[90,152],[149,13]],
 4: [[140,68],[23,154]],
 5: [[130,54],[68,16]],
 6: [[216,74],[50,103]],
 7: [[128,174],[133,70]],
 8: [[174,162],[136,56]],
 11: [[139,146],[199,37]],
 12: [[230,50],[65,229]],
 13: [[232,112],[39,107]],
 14: [[32,100],[209,54]],
 22: [[202,178],[23,194]],
 23: [[152,164],[163,66]],
 24: [[56,91],[142,105]],
}
routes={m:[] for m in anchors}
with Path(__file__).with_name('exits.csv').open(encoding='utf8') as file:
 for row in csv.DictReader(file):
  m,i,z=map(int,(row['map'],row['camp'],row['zone']))
  assert i==len(routes[m])+1 and i<=2
  x,y,v=map(float,(row['x'],row['y'],row['z']))
  routes[m].append((z,*anchors[m][i-1],x,y,v,int(row['yaw'])))
assert all(len(pair)==2 for pair in routes.values())

# Interior points on the 256px HUD map, paired with F3/F4 anchors.
inside={
 1:((141,85),(170,229)),2:((149,129),(68,65)),3:((81,164),(151,28)),
 4:((133,87),(32,166)),5:((146,53),(73,34)),6:((225,73),(31,108)),
 7:((128,156),(129,89)),8:((161,178),(122,69)),11:((122,143),(191,28)),
 12:((211,55),(68,214)),13:((217,102),(25,109)),14:((34,89),(209,38)),
 22:((218,178),(38,190)),23:((140,170),(144,72)),24:((50,104),(153,92))}
def generate(path):
 lines=['static const Field fields[25]={']
 for m,pair in routes.items():
  global d
  d=(root/('stage/map_com/m%02d.arc'%m)).read_bytes()
  sis=[b for n,b in (get(i) for i in range(95)) if b[:4]==b'SIS\0']
  a,h,c,yaw=struct.unpack_from('<3fxxH',sis[0],8)
  points=['{{%.6ff,%.6ff,%.6ff,0},%d}'%(a,h,c,yaw)]
  for zone,u,v,x,recorded,z,bearing in pair:
   assert 0<zone<len(sis)
   assert get(zone)[0].endswith('a%02dd-a-g00'%zone)
   assert get(zone+len(sis))[0].endswith('a%02dd-a-w00'%zone)
   floor,wall=ground(zone),ground(zone+len(sis))
   h,ny=min(heights(floor,x,z),key=lambda pair:abs(pair[0]-recorded))
   assert abs(h-recorded)<1 and ny>.86 and 0<=bearing<=65535
   dist=walls(wall,x,z,h)
   assert dist>0,(m,zone,dist)
   # Keep clear of same-level SIS transitions, especially the 4 -> 7 slope in m11.
   data=sis[zone]
   off=28+28*struct.unpack_from('<I',data,24)[0]
   for j in range(struct.unpack_from('<I',data,off)[0]):
    px,py,pz,rad,height=struct.unpack_from('<3f4x2f',data,off+8+j*28)
    assert abs(h-py)>height+100 or math.hypot(x-px,z-pz)>rad+150,(m,zone,j)
   # Keep the measured height and orientation, including the ledge in m03 area 8.
   dx=x+180*math.sin(math.tau*bearing/65536)
   dz=z+180*math.cos(math.tau*bearing/65536)
   if dist<100 or not any(abs(y-h)<110 and n>.75 for y,n in heights(floor,dx,dz)):
    print('check in game: field',m,'zone',zone)
   points.append('{{%.12ef,%.12ef,%.12ef,0},%d}'%(x,recorded,z,bearing))
   print('field',m,'zone',zone,'height',h,'clearance',round(dist))
  lines.append('[%d]={%d,{0,%d,%d},{{0,0},{%d,%d},{%d,%d}},{%s}},'%(m,len(sis),pair[0][0],pair[1][0],*pair[0][1:3],*pair[1][1:3],','.join(points)))
 assert inside.keys()==anchors.keys()
 lines.extend(['};','static const uint16_t inwardYaw[25][2]={'])
 for m,targets in inside.items():
  angles=[]
  for (x,y),(a,b) in zip(anchors[m],targets):
   assert 8<=math.hypot(a-x,b-y)<=28
   angles.append(round(math.atan2(a-x,b-y)*65536/math.tau)%65536)
  lines.append('[%d]={%d,%d},'%(m,*angles))
 path.write_text('\n'.join(lines+['};']))


