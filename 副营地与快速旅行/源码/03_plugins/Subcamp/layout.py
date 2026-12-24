from math import sin,cos,pi,hypot
import struct

# Reuse three existing draw calls and their native material bindings.
def scene(b,build):
 vb=bytearray(b[34404:792200])
 ib=bytearray(b[792200:792200+97004])
 def flush(i):
  o=10404+48*i
  n=struct.unpack_from('<H',b,o+2)[0]
  base,k,fmt,start,count=struct.unpack_from('<5I',b,o+12)
  assert fmt==545087547 and len(vertices)<=24*n and len(indices)<=count
  assert all(j==65535 or j<len(vertices)//24 for j in indices)
  off=k+24*base
  vb[off:off+len(vertices)]=vertices
  ids=[j+base if j!=65535 else j for j in indices]+[65535]*(count-len(indices))
  struct.pack_into('<%dH'%count,ib,start*2,*ids)
  print('mesh',i,len(vertices)//24,'vertices',len(indices),'indices')
  vertices.clear()
  indices.clear()
 vertices=bytearray()
 indices=[]
 def point(x,y,z,u,v,col,normal=(0,1,0)):
  packed=0xc0000000|sum(round(511+511*f)<<(10*i) for i,f in enumerate(normal))
  vertices.extend(struct.pack('<3fI2e4B',x,y,z,packed,u,v,*col,255))
 def quad(a,b,c,d):
  indices.extend([a,b,c,d,65535,b,a,d,c,65535])
 # Uneven rim around the original bed and supply chest. Leave the front path open.
 rim=[(1450,-360),(1170,-390),(930,-280),(830,-40),(850,260),(925,510),
      (860,850),(920,1180),(860,1540),(820,1900),(930,2240),(1190,2350),
      (1460,2450),(1750,2380),(2060,2460),(2310,2330),(2430,2030),(2370,1660),
      (2450,1300),(2350,1030),(2410,740),(2370,470),(2400,210),(2360,-90),
      (2160,-310),(1910,-360)]
 length=0
 for j,(x,z) in enumerate(rim):
  if j:length+=hypot(x-rim[j-1][0],z-rim[j-1][1])
  dx,dz=1660-x,840-z
  r=hypot(dx,dz)
  h=min(900,350+.37*z)+85*sin(j*3.7)
  for k,(y,push) in enumerate([(-180,0),(h*.38,40*sin(j*5)),(h*.87,-50),(h,-265)]):
   light=[42,68,89,107][k]+int(9*sin(j))
   point(x+dx/r*push,y,z+dz/r*push,length/720,1-y/720,(light,light,light),(.8*dx/r,.6,.8*dz/r))
  if j:
   for a in range(4*j-4,4*j-1):quad(a,a+4,a+1,a+5)
 flush(96)
 # Three layers of crossed timbers.
 for j in range(6):
  angle=(j//2)*pi/2+.25
  start=len(vertices)//24
  for end in (-70,70):
   for k in range(5):
    t=k*pi/2
    side=(j%2*2-1)*(33-6*(j//2))+15*cos(t)
    point(1660+end*cos(angle)-side*sin(angle),9+20*(j//2)+15*sin(t),
          670+end*sin(angle)+side*cos(angle),end/150,k/4,(85,57,35))
  for a in range(start,start+4):quad(a,a+5,a+1,a+6)
  for a in (start,start+5):quad(a,a+1,a+3,a+2)
 flush(51)
 for j in range(10):
  angle=j*pi/5
  x,z=1660+88*cos(angle),670+88*sin(angle)
  start=len(vertices)//24
  for y,r in [(-12,26),(20+4*sin(j),19)]:
   for k in range(4):
    t=angle+k*pi/2+.7
    point(x+r*cos(t),y,z+r*sin(t),.5,.5,(62,58,55))
  for k in range(4):
   a=start+k
   c=start+(k+1)%4
   quad(a,c,a+4,c+4)
  quad(start+4,start+5,start+7,start+6)
 for j in range(8):
  angle=j*pi/4
  r=37 if j else 0
  x,z=1660+r*cos(angle),670+r*sin(angle)
  start=len(vertices)//24
  for k in range(4):
   t=k*pi/2+angle
   point(x+25*cos(t),30,z+25*sin(t),.5,.5,(255,202,38))
  point(x+17*sin(j),105+25*sin(5*j) if j else 155,z+8,.5,.5,(255,54,4))
  for k in range(4):indices.extend([start+k,start+(k+1)%4,start+4,65535])
 flush(34)
 (build/'vbo.new').write_bytes(vb)
 (build/'ibo.new').write_bytes(ib)

def generate(build):
 with (build/'patch.h').open('w') as out:
  for name in ('vbo','ibo','sd','hd'):
   src=(build/(name+'.bin')).read_bytes()
   dst=(build/(name+'.new')).read_bytes()
   assert len(src)==len(dst) and len(src)%4==0
   h=2166136261
   print('static const Change '+name+'[]={',file=out)
   for i,((a,),(b,)) in enumerate(zip(struct.iter_unpack('<I',src),struct.iter_unpack('<I',dst))):
    h=((h^a)*16777619)&0xffffffff
    if a!=b:print('{%d,0x%x},'%(4*i,b),file=out)
   print('};\n#define HASH_'+name+' 0x%08xu'%h,file=out)
