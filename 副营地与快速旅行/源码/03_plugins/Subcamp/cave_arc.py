"""Build an isolated GU stage-model resource. No original stage is overwritten."""
from cave import theme,out,parts,textures,stage,read,np,struct,Path,readarc,zlib,triangles
a,template=stage(16)
mr=bytearray(next(v for n,v in a if n.endswith('m16a00d') and v[:3]==b'MRL'))
name=b'stage\\subcamp\\'+theme.encode()
# Static, single diffuse materials with GU's 24-byte position/normal/UV/colour format.
slots={5:('camp03','camp03'),6:('camp02','camp02'),8:('camp05','ki07'),9:('camp01','camp01'),
       10:('tree01','wall'),16:('rock03','mush01' if theme=='moss' else 'stone'),70:('tree02','floor'),
       68:('nuno01','barrel'),72:('tuta03','crate'),64:('plant04','sack'),
       66:('plant05','supplies'),7:('camp04','detail')}
slots={i:v for i,v in slots.items() if v[1] in textures}
assert {v[1] for v in slots.values()}==set(textures)
names={orig.encode()+b'_BM':name+b'-'+key.encode()+b'_BM' for orig,key in slots.values()}
assert read(mr,'I',12)[0]*76+28==read(mr,'I',24)[0]
for j in range(read(mr,'I',12)[0]):
 pos=40+j*76
 old=bytes(mr[pos:pos+64]).split(b'\0')[0].split(b'-')[-1]
 mr[pos:pos+64]=names.get(old,names[b'tree01_BM']).ljust(64,b'\0')
# tree02 has an animated parameter block. Keep its name, texture and command
# offsets, but use camp01's static shader flags and no animation tracks.
mat=read(mr,'I',24)[0]
fixed=mat+3*60
floor=mat+10*60
for rec,tex in ((fixed,4),(floor,11)):
 assert read(mr,'I',rec+8)[0]==800
 cmd=read(mr,'I',rec+52)[0]
 assert mr[cmd+120]==195 and read(mr,'I',cmd+124)[0]==tex
assert read(mr,'I',fixed+48)[0]==read(mr,'I',fixed+56)[0]==0
assert read(mr,'I',floor+48)[0]==116
mr[floor+28:floor+52]=mr[fixed+28:fixed+52]
struct.pack_into('<I',mr,floor+56,0)
# Keep rock, ice and cargo materials static.
for idx in (5,6,8,12):
 rec=mat+idx*60
 assert read(mr,'I',rec+8)[0]==800
 mr[rec+28:rec+52]=mr[fixed+28:fixed+52]
 struct.pack_into('<I',mr,rec+56,0)
mo=read(template,'I',48)[0]
head=bytearray(template[:mo])
desc=bytearray();bounds=bytearray();vertices=bytearray();indices=bytearray()
def bbox(x):
 lo=x.min(0);hi=x.max(0);mid=(hi+lo)/2;ext=(hi-lo)/2
 return struct.pack('<12f',*mid,np.linalg.norm(ext),*lo,0,*hi,0)+struct.pack('<20f',*np.eye(4)[:3].flatten(),*mid,1,*ext,0)
def batch(key):
 vs=[];ts=[];fs=[];start=0
 for _,k,x,uv,f in parts:
  if key!=k:continue
  vs.append(x);ts.append(uv);fs.append(f+start);start+=len(x)
 x,uv,f=map(np.concatenate,[vs,ts,fs])
 p=x[f]
 n=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0])
 ok=np.linalg.norm(n,axis=1)>.01
 f=f[ok];n=n[ok]
 if key in ('wall','stone','floor','ki07'):
  # Orient the custom static geometry towards the visible side.
  direction=[0,150,0]-x[f].mean(1)
  if key=='floor':direction=np.array([0,1,0])
  flip=(direction*n).sum(1)<0
  f[flip]=f[flip,::-1];n[flip]*=-1
 normals=np.zeros_like(x)
 for j in range(3):np.add.at(normals,f[:,j],n)
 normals/=np.maximum(np.linalg.norm(normals,axis=1,keepdims=True),1.e-9)
 # GU culls back faces. Preserve visibility from the inside and outside of props.
 return x,uv,np.vstack((f,f[:,::-1])),normals
for i,(src,(_,key)) in enumerate(slots.items()):
 x,uv,f,normals=batch(key)
 v=len(vertices)//24;idx=len(indices)//2
 assert v+len(x)<65535
 rec=bytearray(template[mo+src*48:mo+src*48+48])
 assert read(rec,'I',20)[0]==0x207d603b
 rec[:2]=template[mo+5*48:mo+5*48+2]
 struct.pack_into('<H',rec,2,len(x))
 struct.pack_into('<II',rec,12,v,0)
 struct.pack_into('<II',rec,24,idx,len(f)*4-1)
 struct.pack_into('<H',rec,38,i+1)
 struct.pack_into('<HH',rec,40,v,v+len(x)-1)
 desc.extend(rec)
 bounds.extend(bytes([255])+bytes(15)+bbox(x))
 for xyz,t,n in zip(x,uv,normals):
  nx,ny,nz=map(int,np.rint((n+1)*511))
  # Soft daylight gradient, with the bright cloth balanced separately.
  depth=-xyz[2]
  light=88+10*n[1]+6*np.clip(depth/450,-1,1)
  if key in ('camp02','camp03'):light*=.74
  if depth>480:
   light*=np.interp(depth,[480,700,940,1280],[1,.6,.27,.13] if theme!='snow' else [1,.52,.23,.11])
  if key in ('barrel','crate','sack'):light*=.88
  rgb=[int(light)]*3
  vertices.extend(struct.pack('<3fI2e4B',*xyz,0xc0000000|nx|(ny<<10)|(nz<<20),*t,*rgb,255))
 indices.extend(np.column_stack([f+v,np.full(len(f),65535)]).astype('<u2').tobytes())
vo=mo+len(desc)+len(bounds);io=vo+len(vertices)
struct.pack_into('<H',head,8,len(slots))
struct.pack_into('<4I',head,12,len(vertices)//24,len(indices)//2,len(indices)//8,len(vertices))
struct.pack_into('<3I',head,52,vo,io,io+len(indices))
struct.pack_into('<I',head,128,len(slots))
mod=head+desc+bounds+vertices+indices+bytes(4)
assert mod[0:4]==b'MOD\0' and len(mod)==read(mod,'I',60)[0]+4
items=[(name+b'-'+k.encode()+b'_BM',v) for k,v in textures.items()]
items.extend([(name,mr),(name,mod)])
# Determine the type from the source, since both resources share a name.
source=Path('D:/MHGU/data/romfs/nativeNX/arc/stage/m16d/a00.arc').read_bytes()
types={v[:3]:read(source,'I',76+80*i)[0] for i,(n,v) in enumerate(a) if v[:3] in [b'MRL',b'MOD',b'TEX']}
arc=bytearray(32768)
struct.pack_into('<4sHHI',arc,0,b'ARC\0',17,len(items),0)
for i,(path,data) in enumerate(items):
 compressed=zlib.compress(data)
 struct.pack_into('<64s4I',arc,12+80*i,path,types[bytes(data[:3])],len(compressed),len(data)|0x40000000,len(arc))
 arc.extend(compressed)
dest=out/'cave.arc'
dest.write_bytes(arc)
loaded=list(readarc(dest))
assert [(p.decode(),b) for p,b in items]==loaded
b=loaded[-1][1]
for j,(_,key) in enumerate(slots.values()):
 o=mo+j*48
 k,off,fmt,start,n=read(b,'5I',o+12)
 points,uv,faces,_=batch(key)
 assert np.array_equal(faces,triangles(b,(24,0,len(points),io+2*start,n,k,fmt)))
 xyz=np.array([read(b,'3f',vo+24*(k+i)) for i in range(len(points))])
 assert np.allclose(xyz,points,atol=.0001)
print('ARC verified',len(loaded),'resources',len(vertices)//24,'vertices',len(indices)//8,'triangles')










