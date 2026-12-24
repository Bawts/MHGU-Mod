from assets import readarc,Path
import sys
sys.path.insert(0,str(next(Path('../../01_reference/02_handoff').rglob('mtgu_tex.py')).parent))
from mtgu_tex import *
hd=next(Path('D:/MHGU/mods').glob('*/romfs/nativeNX/partial/HD/chS/arc/stage/map_com/m01_chS.arc'))
t1=next(readarc(hd))[1]
import numpy as np
from terrain import routes
import base64,io
from PIL import Image
source=decode_mip(parse_tex(t1))
tent=np.zeros((16,16),dtype=np.uint8)
for j,width in enumerate([4,5,6,7,7,8,8,9,9,9,9,9,9,9,9,9]):
 for dx in range(-width,width):
  r,g,b,alpha=source[170+j,27+dx]
  if alpha>90:tent[j,int((dx+9)*16/18)]=2 if min(r,g,b)>108 else 1

def paint(t,pair):
 a=decode_mip(parse_tex(t))
 size=(len(t)-24)//4096
 blocks=deswizzle_mip(t[24:],256,256,4,4,size).copy()
 for (_,x,y,*_),color in zip(pair,[0x07ff,0xfb1a]):
  mask=np.zeros((256,256),dtype=np.uint8)
  mask[y-8:y+8,x-8:x+8]=tent
  assert ((mask!=0)&(a[:,:,3]>90)&(a[:,:,:3].max(axis=2)>40)).sum()>=20,(x,y)
  for u,v in np.argwhere(mask.reshape(64,4,64,4).any(axis=(1,3))):
   pixels=mask[u*4:u*4+4,v*4:v*4+4].flatten()
   old=a[u*4:u*4+4,v*4:v*4+4]
   original=old.reshape(16,4)
   visible=(pixels==0)&(original[:,3]>90)
   pixels[visible]=1
   ink=color
   # Keep the terrain colour on blocks touching only the black outline.
   if not (pixels==2).any() and visible.any():
    outer=visible&(original[:,:3].max(axis=1)>40)
    if outer.any():
     r,g,b=map(int,original[outer,:3].mean(axis=0))
     ink=(r>>3)<<11|(g>>2)<<5|(b>>3)
     pixels[outer]=2
   rgb=sum([3,0,1][k]<<(2*i) for i,k in enumerate(pixels))
   data=struct.pack('<HHI',0,ink,rgb)
   if size==16:
    alpha=sum(int(k==0)<<(3*i) for i,k in enumerate(pixels))
    data=b'\xff\x00'+alpha.to_bytes(6,'little')+data
   blocks[u,v]=list(data)
 return t[:24]+swizzle_mip(blocks,256,256,4,4,size)


def write_maps():
 tiles=[]
 names='- 古代森林 山林 雪山 溪流 旧沙漠 孤岛 沼泽 火山 - - 遗迹平原 地底火山 原生林 冰海 - - - - - - - 沙漠 密林 无人山岭'.split()
 with Path('build/patch.h').open('w') as out:
  entries=[]
  for m,pair in routes.items():
   file='m%02d_chS.arc'%m
   for variant,path in [('sd','chS/arc/stage/map_com/'+file),('hd',hd.parent/file)]:
    name=variant+str(m)
    t=next(readarc(path))[1]
    result=paint(t,pair)
    decoded=decode_mip(parse_tex(result))
    original=decode_mip(parse_tex(t))
    numbers=(original[:,:,:3].min(axis=2)>220)&(original[:,:,3]>120)
    assert np.array_equal(original[numbers],decoded[numbers]),(m,variant)
    for _,x,y,*_ in pair:assert decoded[y-4:y+5,x-6:x+6,3].sum()>15000
    if variant=='hd':
     buf=io.BytesIO()
     Image.fromarray(decoded).save(buf,format='PNG')
     tiles.append(f'<section><h2>{names[m]}</h2><img alt="{names[m]}" src="data:image/png;base64,{base64.b64encode(buf.getvalue()).decode()}"><p><b>1 号</b> · {pair[0][0]} 区　　 <strong>2 号</strong> · {pair[1][0]} 区</p></section>')
    src,dst=t[24:],result[24:]
    Path('build/'+name+'.bin').write_bytes(src)
    Path('build/'+name+'.new').write_bytes(dst)
    assert len(src)==len(dst) and len(src) in (32768,65536)
    h=2166136261
    print('static const Change '+name+'[]={',file=out)
    for i,((a,),(b,)) in enumerate(zip(struct.iter_unpack('<I',src),struct.iter_unpack('<I',dst))):
     h=((h^a)*16777619)&0xffffffff
     if a!=b:print('{%d,0x%x},'%(4*i,b),file=out)
    print('};',file=out)
    entries.append('{%d,%d,0x%08xu,%s,sizeof %s/sizeof(Change)}'%(m,len(src),h,name,name))
  print('static const MapPatch patches[]={'+','.join(entries)+'};',file=out)
 Path('build/maps.html').write_text('<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>副营地选址 P28</title><style>body{background:#10171e;color:#eee;text-align:center;font:16px system-ui}b{color:#00ffff}strong{color:#ff61d6}h2{font-size:19px}main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,330px),1fr));max-width:1240px;margin:auto;gap:14px}section{background:#202d38;border-radius:12px}img{width:92%;max-width:384px;image-rendering:pixelated}</style><h1>副营地选址 · P28</h1><p>原版白色主营地　·　亮青色 1 号　·　粉紫色 2 号　｜　高清地图纹理预览</p><main>'+''.join(tiles)+'</main>',encoding='utf8')
write_maps()



