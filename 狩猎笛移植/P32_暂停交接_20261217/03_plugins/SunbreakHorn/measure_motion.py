import csv,struct,math,sys,zlib
from build import BASE,MOTIONS,EXTRA,gu_lmt,parse
from pathlib import Path
rows={int(r['MOT']):r for r in csv.DictReader((BASE/'P1/motions.csv').open(encoding='utf-8-sig'))}
ids={**MOTIONS,**{int(rows[m]['GU_slot']):m for m in EXTRA}}
_,(entry,)=parse(BASE/'P6/曙光狩猎笛/romfs/nativeNX/arc/forge/rise_horn_preview.arc')
bank=zlib.decompress(entry['blob'])
slots=gu_lmt.anims(bank)
def root(slot,frame):
    t=struct.unpack_from('<I',bank,slots[slot])[0]
    assert bank[t+1]==4
    addr=struct.unpack_from('<I',bank,t+12)[0]
    x,y,z=struct.unpack_from('<3f',bank,addr+16*frame)
    return complex(x,z)
for name in sys.argv[1:]:
    seq=[]
    for line in Path(name).read_text(encoding='utf8',errors='ignore').splitlines():
        if '[hh]' not in line:continue
        tick,h,f,g,a,held,key,x,z,parent,*blend=line.split('[hh] ')[1].split()
        slot=int(h,16)-1280
        t=int(tick)
        frame=round(int(f)/100)
        if not seq or seq[-1][0]!=slot or seq[-1][1][-1][1]>frame:seq.append((slot,[]))
        seq[-1][1].append((t,frame,complex(int(x),int(z)),int(parent)))
    for slot,v in seq:
        if slot not in ids or len(v)<4:continue
        mid=ids[slot]
        tick,first,start,_=v[0]
        end,last,pos,_=v[-1]
        expected=abs(root(slot,last)-root(slot,first))
        print(mid,first,last,end-tick,round(abs(pos-start),1),round(expected,1),sum(p==0 for _,_,_,p in v),len(v))
