"""Decode GU arm keys and compare to original MOT samples, including both sockets."""
from build import BASE, WORKSPACE, CachedPakReader, MotionList, csv, gu_lmt, parse, struct, zlib
path='natives/NSW/player/mot/plw_Horn_100.motlist.528'
reader=CachedPakReader.from_paks(sorted(map(str,(WORKSPACE/'Rise-Sunbreak/RomFS').glob('*.pak'))),game='MHRise')
reader.prepare([path])
source=MotionList(reader.get_file(path).getvalue())
import math
from build_animation_bank import BONE_MAP
from rise_motion import qnorm
rows=list(csv.DictReader((BASE/'P1/motions.csv').open(encoding='utf-8-sig')))
_,(m,)=parse(BASE/'P1/horn_body_test.arc')
data=zlib.decompress(m['blob'])
slots=gu_lmt.anims(data)
wrists=(BASE/'P1/wrists.bin').read_bytes()
assert set(int(r['MOT']) for r in rows)==set(source.motions)
count=0
peak=0.
for row in rows:
    mid=int(row['MOT'])
    h=slots[int(row['GU_slot'])]
    table,n,frames=struct.unpack_from('<III',data,h)
    assert n==21 and frames==int(row['frames_60fps'])
    curves=source.curves(mid,set(BONE_MAP.values())|{'L_Weapon_00','R_Weapon_00'})
    bones={b['name']:b for b in source.skeleton(mid)}
    arms=set()
    for k in range(n):
        t=table+k*36
        typ,usage,_,bone,weight,size,ptr=struct.unpack_from('<4BfII',data,t)
        if usage!=0 or not 5<=bone<=12:continue
        arms.add(bone)
        name=BONE_MAP[bone]
        curve=curves.get((name,1))
        for f in range(frames):
            q=qnorm(curve.sample(f) if curve else bones[name]['quat'])
            if typ==6:
                value,=struct.unpack_from('<Q',data,ptr+f*8)
                assert value>>56==int(f+1<frames)
                decoded=qnorm([(((value>>s)+8192)%16384-8192)/4096 for s in (42,28,14,0)])
            else:
                assert typ==2
                decoded=qnorm(struct.unpack_from('<4f',data,t+16))
            angle=math.degrees(2*math.acos(min(1.,abs(sum(x*y for x,y in zip(q,decoded))))))
            peak=max(peak,angle)
            count+=1
    assert arms==set(range(5,13))
    for f in range(frames):
        for j,side in enumerate(('L_Weapon_00','R_Weapon_00')):
            offset=(int(row['wrist_start'])+f)*56+28*j
            assert wrists[offset:offset+28]==struct.pack('<7f',*(100*v for v in curves[side,0].sample(f)),*curves[side,1].sample(f))
assert peak<0.05
print(len(rows),count,peak,len(wrists)//56)
