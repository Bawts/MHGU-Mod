from pathlib import Path
import math,struct,io,numpy as np
from PIL import Image
from landscapes import themes
from terrain import routes
base=Path(__file__).resolve().parents[2]/'04_build/副营地与快速旅行/P9'
assert sorted(k for _,areas,_,_ in themes.values() for k in areas)==sorted(routes)
import json
def views(out,previous=False):
 blob=out.read_bytes();n=struct.unpack_from('<I',blob,12)[0]
 doc=json.loads(blob[20:20+n])
 def view(i):
  r=doc['bufferViews'][i];o=28+n+r['byteOffset']
  return blob[o:o+r['byteLength']]
 def acc(i):
  r=doc['accessors'][i];return np.frombuffer(view(r['bufferView']),'<f4' if r['componentType']==5126 else '<u2')
 texs=[np.asarray(Image.open(io.BytesIO(view(v['bufferView'])))) for v in doc['images']]
 
 scene=[]
 for m in doc['meshes']:
  p=m['primitives'][0];a=p['attributes']
  x=acc(a['POSITION']).reshape(-1,3);f=acc(p['indices']).reshape(-1,3);uv=acc(a['TEXCOORD_0']).reshape(-1,2)
  assert f.max()<len(x)==len(uv)
  scene.append((x,uv,f,texs[p['material']]))
 def render(label,yaw,pitch,width=544,height=306):
  focal=.67 if yaw else .685
  img=np.zeros((height,width,3),np.uint8);dep=np.full((height,width),-.01)
  a,s,d,b=math.cos(yaw),math.sin(yaw),math.cos(pitch),math.sin(pitch)
  for v,uv,f,tx in scene:
   vv=(v-[0,1.56,0])@np.array([[a,0,s],[s*b,-d,-a*b],[s*d,b,-a*d]]).T
   for face in f:
    arr=vv[face]
    if arr[:,2].max()<.01:continue
    try:M=np.linalg.inv(arr)
    except:continue
    if arr[:,2].min()<.01:l,h=[0,0],[width,height]
    else:
     screen=arr[:,:2]/arr[:,2,None]*height*focal+[width*.5,height*.5]
     l=np.maximum(0,np.floor(screen.min(0)).astype(int));h=np.minimum([width,height],np.ceil(screen.max(0)).astype(int))
     if (h<=l).any():continue
    j,i=np.mgrid[l[1]:h[1],l[0]:h[0]]
    r=((i+.5-width*.5)/(height*focal))[:,:,None]*M[0]+((j+.5-height*.5)/(height*focal))[:,:,None]*M[1]+M[2]
    D=r.sum(2);mask=(r.min(2)>=0)&(D>dep[j,i])&(D<25)
    if not mask.any():continue
    bary=r[mask]/D[mask,None]
    t=(bary@uv[face])%1
    X,Y,Z=(bary@v[face]).T
    col=tx[(t[:,1]*len(tx)).astype(int)%len(tx),(t[:,0]*tx.shape[1]).astype(int)%tx.shape[1],:3].astype(float)
    door=np.exp(-((X*.5)**2+((Z+4.8)*.28)**2));bed=np.exp(-((X*.29)**2+((Z-3)*.5)**2))
    light=[.85,.87,.90]+bed[:,None]*[.62,.46,.29]+door[:,None]*[.43,.65,.78]
    light[(Y>.12)&(Y<.46)&(np.hypot(X-2.48,Z+2.26)<.54)]*=.46
    dist1=np.maximum(abs(X)-1.98,0)**2+np.maximum(abs(Z-3.38)-.94,0)**2
    dist2=np.maximum(abs(X+2.6)-.78,0)**2+np.maximum(abs(Z+3.1)-.72,0)**2
    light*=(1-.79*np.exp(-np.minimum(np.minimum(np.minimum(dist1,dist2),np.maximum(abs(X-3.4)-.51,0)**2+np.maximum(abs(Z+1.18)-.16,0)**2),np.maximum(0,np.hypot(X-2.48,Z+2.26)-.69)**2)*6)*(Y<.01))[:,None]
    light*=1-.38*np.clip((np.hypot(X,Z)-3.8)/1.7,0,1)[:,None]
    def smooth(t):
     t=np.clip(t,0,1);return t*t*(3-2*t)
    sky=(smooth((-Z-4.7)/4.3)*smooth((Y+.1)/1.05))[:,None]
    img[j[mask],i[mask]]=np.clip(np.minimum(col*light,219)*(1-sky)+sky*[214,237,245],0,255)
    dep[j[mask],i[mask]]=D[mask]
  assert (dep>0).all();Image.fromarray(img).save(base/out.parent.name/(label+'.jpg'),quality=93)
 if out.parent.name=='moss':
  prefix='old-' if previous else ''
  render(prefix+'left',-1.80,-.14)
  render(prefix+'right',1.78,-.14)
 if not previous:
  render('arch',.14,.55)
  render('entry',0,-.13)
page="""<!doctype html><html lang="zh"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>副营地 · 五种景观</title><style>
body{background:#151a1b;color:#f2eadb;font:16px system-ui;margin:3vw auto;width:min(94vw,1220px)}
h1,h2{font-weight:600;margin:.3em 0}p{color:#c1cec9;line-height:1.7;margin:.4em 0 1em}a,small{color:#e1bf88}a{text-decoration:none}section{border-top:1px solid #42514d;padding:20px 0}div{display:grid;grid-template-columns:1fr 1fr;gap:10px}img{display:block;width:100%;border-radius:8px}aside{float:right;padding:10px;border:1px solid #72634a;border-radius:6px} @media(max-width:680px){div{grid-template-columns:1fr}}
</style><small>MHGU　/　副营地与快速旅行　·　P9</small>
<h1>湿林沼泽 · 林下菌菇与树根</h1>
<p>从营地中央面向出口，左侧是低伏的树根和蘑菇，右侧是朽木与层菌。点击图片进入新版 3D 场景，可直接切换左右视角。</p>"""
for k in ('moss','snow','lava','forest','sand'):
 title,areas,source,_=themes[k]
 folder=base/k
 if not folder.exists():folder=base.parent/'P8'/k
 path=k if folder.parent==base else '../P8/'+k
 if k=='moss' or not (folder/'entry.jpg').exists():views(folder/'洞穴副营地.glb')
 page+=f'<section><a href="{path}/洞穴副营地预览.html"><aside>查看 3D ↗</aside><h2>{title}</h2><p>{"　·　".join(areas.values())}</p>'
 if k=='moss':
  views(base.parent/'P8/moss/洞穴副营地.glb',True)
  for side,label in [('left','左侧 · 盘根与蘑菇'),('right','右侧 · 朽木与层菌')]:
   page+=f'<h3>{label}</h3><div><span>P8<img src="moss/old-{side}.jpg" alt="P8 {label}"></span><span>P9<img src="moss/{side}.jpg" alt="P9 {label}"></span></div>'
 else:
  page+=f'<div><img alt="{title}入口" src="{path}/entry.jpg"><img alt="{title}洞顶" src="{path}/arch.jpg"></div>'
 page+=f'</a><p>{source}</p></section>'
 print(k,flush=True)
(base/'五类副营地对照.html').write_text(page+'</html>',encoding='utf8')


