"""W12 attack preview. Menu, placement and event retention adapted from 曙光长枪."""
from pathlib import Path
import math
import os, csv, json, struct, sys, subprocess, tempfile, zlib
SOURCE = Path(__file__).resolve().parent
WORKSPACE = SOURCE.parents[1]
TOOLS = WORKSPACE / "02_toolchain"
CB = WORKSPACE / "01_reference/04_tools/mhgu_rise_motion/portable"
SUPPORT = CB / "01_plugins/native_mod_menu"
BASE = WORKSPACE / "04_build/曙光狩猎笛"
OUTPUT = WORKSPACE/"04_build/horn6lab/mods/horn" if os.environ.get("HORN_TEST") else BASE / "P31/曙光狩猎笛"
sys.path[:0] = list(map(str, [CB / "06_tools", CB / "01_plugins/hbg_mobile_repair/hbg_mobile_shot",
    SUPPORT, WORKSPACE / "01_reference/01_code/recomp-src/tools", TOOLS / "pylibs",
    TOOLS / "cb-v010/.tools/reasy-8c35b7c/source"]))
from arc_pack import parse, write
from build_animation_bank import convert, gu_lmt, pack_quat
from build_runtime_bank import encode_bank
from rise_motion import qnorm,qmul,qrotate
from file_handlers.pak.reader import CachedPakReader
from nro import convert as to_nro
from nso import Nso
from rise_motion import MotionList

MOTIONS = {1:1, 2:2, 3:3, 4:4, 11:10, 12:11, 13:12, 101:101, 102:102, 103:103, 106:105, 107:106, 150:109, 151:111}


EXTRA = (13,14,110,143,144,145,146,147,148,149,151,152,160,161,166,167,168,169,
         306,346,347,349,350,351,352,353,354,355,356,357,358,359,361,362,363,364,365)


def make_bank(original, source, rows):
    stock = gu_lmt.anims(original)
    clips = []
    target = bytearray(original)
    for index, (slot, mid) in enumerate(MOTIONS.items()):
        clip = convert(source, mid, fps=60)
        clip.update(index=index, native_index=slot)
        assert clip["frames"] == int(rows[mid]["frames_60fps"])
        if slot == 150:
            # GU stores the aerial windup and its loop in one entry.
            loop_clip = convert(source, 110, fps=60)
            assert clip["frames"] == 61 and loop_clip["frames"] == 41
            for head, tail in zip(clip["tracks"], loop_clip["tracks"], strict=True):
                assert (head["usage"], head["bone"]) == (tail["usage"], tail["bone"])
                head["values"].extend(tail["values"][1:])
            clip["frames"] = 101
        assert {t["bone"] for t in clip["tracks"] if t["usage"] == 0} == set(range(20)) - {13}
        clips.append(clip)
        struct.pack_into("<I", target, 8 + 4*slot, 0)

    bank = bytearray(encode_bank(original, clips))
    for h, clip in zip(gu_lmt.anims(bank), clips, strict=True):
        slot, frames = clip["native_index"], clip["frames"]
        old, loop = struct.unpack_from("<II", bank, h+8)
        assert loop == (60 if slot == 150 else 0 if clip["loop"] else 0xffffffff)
        if old != frames:
            # Idle and forward roll have one continuous event, ending one frame before the loop.
            assert (slot, old, frames) in ((1, 205, 164), (11, 53, 96))
            event, = struct.unpack_from("<I", bank, h+52)
            for group in range(4):
                count, ptr = struct.unpack_from("<II", bank, event+72*group+64)
                assert count == (1 if group else 2)
                assert struct.unpack_from("<I", bank, ptr+4)[0] == old - (group == 0)
                struct.pack_into("<I", bank, ptr+4, frames - (group == 0))
        root = clip["tracks"][0]
        assert root["usage"] == 4
        struct.pack_into("<I", bank, h+8, frames)
        struct.pack_into("<3f", bank, h+16, *root["values"][-1][:3])
        print(f"GU {slot} <- MOT {MOTIONS[slot]}, {frames} frames")

    result = gu_lmt.splice(target, bank, list(enumerate(MOTIONS)))
    _, (entry,) = parse(BASE/"P1/horn_body_test.arc")
    reference = zlib.decompress(entry["blob"])
    refs = gu_lmt.anims(reference)
    for slot, h in enumerate(gu_lmt.anims(result)):
        if slot not in MOTIONS:
            assert h == stock[slot]
            continue
        ref = refs[int(rows[MOTIONS[slot]]["GU_slot"])]
        actual = gu_lmt._view(result, h)
        expected = gu_lmt._view(reference, ref)
        if slot == 150:
            assert struct.unpack_from("<II", result, h+8) == (101,60)
            tail = gu_lmt._view(reference, refs[int(rows[110]["GU_slot"])])
            for i in range(1,64,3):
                stride = 8 if actual[i][1] == 0 else 16
                def keys(view):
                    if view[i+1] == b"-":
                        return [view[i][16:32]]
                    return [view[i+1][k:k+(7 if stride==8 else 12)] for k in range(0,len(view[i+1]),stride)]
                assert keys(actual) == keys(expected) + keys(tail)[1:]
        else:
            assert actual[1:64] == expected[1:64]  # 21 complete track records, including root
        if slot not in (1,11):
            assert actual[64:] == gu_lmt._view(original, stock[slot])[64:]
    start = 8 + 4*len(stock)
    assert result[start:len(original)] == original[start:]
    # Additional actions have no inherited event channels. Their slots are empty in stock.
    pairs = []
    for mid in EXTRA:
        slot = int(rows[mid]["GU_slot"])
        assert not stock[slot]
        pairs.append((slot,slot))
    result = gu_lmt.splice(result, reference, pairs)
    for slot, _ in pairs:
        assert gu_lmt._view(result, gu_lmt.anims(result)[slot]) == gu_lmt._view(reference, refs[slot])
    return ease_turns(result, source, rows)


def ease_turns(bank, source, rows):
    # Symmetric filtering at the two abrupt torso turns of the neutral XA follow-up.
    slot = int(rows[167]["GU_slot"])
    table, count, frames = struct.unpack_from("<III", bank, gu_lmt.anims(bank)[slot])
    assert frames == 169
    out = bytearray(bank)
    tracks = {t["bone"]: t["values"] for t in convert(source, 167, fps=60)["tracks"] if t["usage"] == 0}
    for i in range(count):
        typ, usage, _, bone, _, size, ptr = struct.unpack_from("<4BfII", bank, table + 36*i)
        if usage or typ != 6 or 5 <= bone <= 12:
            continue
        assert size == 8 * frames
        keys = tracks[bone]
        for frame in (*range(62,69), *range(79,87)):
            center = keys[frame]
            assert bank[ptr+8*frame:ptr+8*frame+8] == pack_quat(center, 1)
            q = [0.0]*4
            for key, weight in zip(keys[frame-2:frame+3], (1,4,6,4,1)):
                if sum(x*y for x,y in zip(center,key)) < 0:
                    weight = -weight
                for j in range(4):
                    q[j] += weight * key[j]
            length = sum(x*x for x in q)**0.5
            out[ptr+8*frame:ptr+8*frame+8] = pack_quat([x/length for x in q], 1)
    # Soften the second XA rise and dip. Solve both legs in pelvis space
    # to retain the original ankle positions and orientations.
    import numpy as np
    def inv(q):
        return (-q[0], -q[1], -q[2], q[3])

    def align(u, v):
        q = np.r_[np.cross(u, v), np.linalg.norm(u)*np.linalg.norm(v) + u@v]
        return q / np.linalg.norm(q)

    def pulse(f, center, radius):
        return math.cos(math.pi*.5*min(1, abs(f-center)/radius))**2

    for f in range(22, 62):
        dy = -14*pulse(f,35,14) + 7*pulse(f,51,11)
        shift = np.array(qrotate(inv(tracks[0][f]), (0.,dy,0.)))
        cog = struct.unpack_from("<I", bank, table+36*2+12)[0] + 16*f + 4
        struct.pack_into("<f", out, cog, struct.unpack_from("<f", bank, cog)[0]+dy)
        for b in (14,17):
            thigh = tracks[b][f]
            shin = qmul(thigh, tracks[b+1][f])
            foot = qmul(shin, tracks[b+2][f])
            knee = np.array(qrotate(thigh, (0.,-40.,0.)))
            calf = np.array(qrotate(shin, (0.,-36.,0.)))
            target = knee + calf - shift
            length = np.linalg.norm(target)
            assert 4 < length < 76
            axis = target/length
            bend = knee - axis*(axis@knee)
            d = (40**2 - 36**2 + length**2)/(2*length)
            joint = d*axis + math.sqrt(40**2-d*d)*bend/np.linalg.norm(bend)
            upper = qmul(align(knee, joint), thigh)
            lower = qmul(align(calf, target-joint), shin)
            for bone, q in enumerate((upper, qmul(inv(upper), lower), qmul(inv(lower), foot)), b):
                offset = table + 36*(bone+1)
                assert struct.unpack_from("<4B", bank, offset)[0::3] == (6,bone)
                ptr = struct.unpack_from("<I", bank, offset+12)[0] + 8*f
                assert bank[ptr:ptr+8] == pack_quat(tracks[bone][f], 1)
                out[ptr:ptr+8] = pack_quat(q, 1)

    # Ease Echo into its pivot. Keep the original deltas after the lead foot lands.
    h = gu_lmt.anims(bank)[int(rows[151]["GU_slot"])]
    table, _, frames = struct.unpack_from("<III", bank, h)
    assert frames == 187 and struct.unpack_from("<BB", bank, table) == (3,4)
    root = struct.unpack_from("<I", bank, table+12)[0]
    z = [struct.unpack_from("<f", bank, root+16*f+8)[0] for f in range(frames)]
    end = 14
    slope = (z[end+1]-z[end])/(2*end)
    offset = z[end]-z[0]-slope*end**2
    for f in range(frames):
        forward = z[0]+slope*f*f if f<end else z[f]-offset
        struct.pack_into("<f", out, root+16*f+8, forward)
    struct.pack_into("<f", out, h+24, z[-1]-offset)

    # Lead into the spin in the same direction instead of winding back first.
    waist = struct.unpack_from("<I", bank, table+36+12)[0]
    keys = convert(source,151,fps=60)["tracks"][1]["values"]
    for f in range(16):
        half = math.radians(18)*math.cos(math.pi*f/32)**2
        q = qmul((0.,math.sin(half),0.,math.cos(half)), keys[f])
        assert bank[waist+8*f:waist+8*f+8] == pack_quat(keys[f],1)
        out[waist+8*f:waist+8*f+8] = pack_quat(q,1)
        if not f:
            struct.pack_into("<4f",out,table+36+16,*q)
    return bytes(out)


def split_turns(bank, source, rows, header):
    # GU needs actor-relative deltas. A mid-clip entry has already completed the turn.
    out = bytearray(bank)
    for mid in (160, 161, 356):
        slot = int(rows[mid]["GU_slot"])
        h = gu_lmt.anims(bank)[slot]
        table, _, frames = struct.unpack_from("<III", bank, h)
        tracks = convert(source, mid, fps=60)["tracks"]
        curve = source.curves(mid, {"Root"})["Root", 1]
        turns = []
        xyz = tracks[0]["values"][0][:3]
        for k in range(3):
            assert struct.unpack_from("<BB", bank, table+36*k) == ((3,4),(6,0),(3,1))[k]
        root, waist, cog = [struct.unpack_from("<I", bank, table+36*k+12)[0] for k in range(3)]
        for f in range(frames):
            x,y,z,w = curve.sample(f)
            assert abs(x)+abs(z)<1e-4
            turns.append(round(math.atan2(y,w)*65536/math.pi) % 65536)
            inv = (0.,-y,0.,w)
            if f:
                prev = tracks[0]["values"][f-1]
                delta = tuple(a-b for a,b in zip(tracks[0]["values"][f][:3],prev))
                xyz = tuple(a+b for a,b in zip(xyz,qrotate(inv,delta)))
            q = qnorm(qmul(inv,tracks[1]["values"][f]))
            pos = qrotate(inv,tracks[2]["values"][f][:3])
            struct.pack_into("<3f",out,root+16*f,*xyz)
            struct.pack_into("<3f",out,cog+16*f,*pos)
            out[waist+8*f:waist+8*f+8] = pack_quat(q,int(f+1<frames))
            if not f:
                struct.pack_into("<4f",out,table+36+16,*q)
                struct.pack_into("<3f",out,table+72+16,*pos)
        struct.pack_into("<3f",out,h+16,*xyz)
        assert set(turns[48:]) == {32768}
        if mid != 356:
            print(f"static const unsigned short turn_{mid}[] = {{"+",".join(map(str,turns[:49]))+"};",file=header)
    return bytes(out)


def main():
    native = Nso(Path("D:/MHGU/data/exefs/main"))
    expected = {
        0x4ee980: (0xe92d4070, 0xe3520000),
        0xa956d8: (0xe5d03046, 0xe353001e),
        0x2b7240: (0xe92d41f0, 0xe24dd010),
        0x3078B8: (0xE92D4BF0, 0xE28DB018),
        0x548B7C: (0xE92D4FF0, 0xE24DD014),
        0x5490FC: (0xE92D4FF0, 0xE24DD004),
        0x6394B8: (0xE92D48F0, 0xE24DD008),
        0x62FB78: (0xE92D4FF0, 0xE24DD004),
        0x633450: (0xE92D4FF0, 0xE24DD014),
        0x957400: (0xE92D48F0, 0xE1A04002),
        0x887648: (0xE1A01000, 0xE59F0008),
        0x887660: (0xE1A01000, 0xE59F0010),
        0x673ADC: (0xE92D4FF0, 0xE24DD004),
    }
    for address, words in expected.items():
        if tuple(native.u32(address + 4 * i) for i in range(2)) != words:
            raise ValueError(f"Unsupported GU code at {address:#x}")
    version, entries = parse("D:/MHGU/data/romfs/nativeNX/arc/player/quest/w12.arc")
    member, = [e for e in entries if e["name"] == r"player\mot\w12\w12"]
    original = zlib.decompress(member["blob"])
    path = "natives/NSW/player/mot/plw_Horn_100.motlist.528"
    reader = CachedPakReader.from_paks(sorted(map(str,(WORKSPACE/"Rise-Sunbreak/RomFS").glob("*.pak"))), game="MHRise")
    reader.prepare([path])
    source = MotionList(reader.get_file(path).getvalue())
    with (BASE/"P1/motions.csv").open(encoding="utf-8-sig") as f:
        rows = {int(r["MOT"]):r for r in csv.DictReader(f)}
    import io
    turns = io.StringIO()
    motions = split_turns(make_bank(original, source, rows), source, rows, turns)
    output_arc = OUTPUT / "romfs/nativeNX/arc/forge/rise_horn_preview.arc"
    output_arc.parent.mkdir(parents=True, exist_ok=True)
    name = r"player\mot\w12\w12_rise_preview"
    # Keep the GU wave reference from the user's Alchemy horn private.
    import zipfile
    sys.path.insert(0,str(WORKSPACE/'01_reference/05_fx/MHGU_TEST23_FX_REFERENCE/source_reference'))
    from build_effect_assets import entries as unpack_arc, pel_groups
    with zipfile.ZipFile(WORKSPACE/'risehuntinghornreplacesalchemy-v091.zip') as z:
        ref=unpack_arc(z.read(next(n for n in z.namelist() if n.endswith('/w12.arc'))))
    pel=ref['effect/pel/pl/w12_000',0x5a525c16][1]
    fx=[r['raw'] for r in pel_groups(pel)[1] if r['uid']==116]
    assert len(fx)==1 and all(r[1:1+r[0]].decode() in {e['name'] for e in entries} for r in fx)
    # Private copies keep the stock horn's material and score untouched.
    import numpy as np
    sys.path.insert(0,str(WORKSPACE/'03_plugins/MHGU-Rise-Style-Charge-Blade/05_reference/经验包/MHGU_TEX_SKILL/code'))
    from mtgu_tex import deswizzle_mip, swizzle_mip
    score=[]
    for e in entries:
        path=e['name']
        if path not in (r'effect\base\cm130_000_HQ_NOMIP',r'effect\base\cm130_000',r'effect\pl\w12\w12_503'):
            continue
        raw=zlib.decompress(e['blob'])
        if raw.startswith(b'TEX\0'):
            # 256x256 BGRA8. The bottom strip is a separate glow UV.
            assert len(raw)==24+256*256*4 and raw[13]==7
            pixels=deswizzle_mip(raw[24:],256,256,1,1,4).copy()
            y,x=np.ogrid[:156,:256]
            for cx,cy in [(27,110),(100,82),(145,68),(213,96)]:
                dx,dy=x-cx,y-cy
                head=((dx+dy*.38)/15)**2+(dy/10)**2
                stem=(abs(dx-12)<=2)&(dy>=-54)&(dy<=0)
                beam=(x>=112)&(x<=157)&(abs(y-31+(x-112)*14/45)<5)
                pixels[:156][head<2.0]=(77,77,77,0)
                pixels[:156][(head<=1)|stem|beam]=255
            raw=raw[:24]+swizzle_mip(pixels,256,256,1,1,4)
        elif raw.startswith(b'MOD'):
            # The last mesh is the score strip. Keep the six note meshes intact.
            raw=bytearray(raw)
            table,vertices,indices=struct.unpack_from('<3I',raw,48)
            group=table+6*48
            assert struct.unpack_from('<I',raw,group)[0]>>16==99
            assert struct.unpack_from('<I',raw,group+12)[0]==271
            assert struct.unpack_from('<2I',raw,group+24)==(466,144)
            strip=[]
            for sign in (-1,1):
                if strip:strip.append(65535)
                for i in range(24):
                    angle=math.tau*i/23
                    x,z=math.sin(angle),-math.cos(angle)
                    # Opposite 45-degree inclinations around the same forward axis.
                    def tilt(a,b):
                        return ((a-sign*b)/math.sqrt(2),(sign*a+b)/math.sqrt(2))
                    nx,ny=tilt(x,0)
                    normal=0xc0000000|sum(round((v+1)*511.5)<<(10*j) for j,v in enumerate((nx,ny,z)))
                    for edge in (-1,1):
                        k=271+48*(sign==1)+2*i+(edge==1)
                        strip.append(k)
                        px,py=tilt(45*x,10*edge)
                        struct.pack_into('<3fI2e',raw,vertices+24*k,px,py,45*z,normal,2.5-4*i/23,.32-.27*edge)
            struct.pack_into('<144H',raw,indices+2*466,*(strip+[strip[-1]]*(144-len(strip))))
            struct.pack_into('<f',raw,84,-40.)
            struct.pack_into('<f',raw,100,40.)
        elif raw.startswith((b'MRL',b'EFL')):
            raw=raw.replace(b'cm130_000',b'hh130_019')
            if raw.startswith(b'EFL'):
                # Isolate the crossed score. The stock bank also emits a screen blur,
                # impact rings and loose notes, which rotate independently of the staff.
                desc=struct.unpack_from('<4I',raw,48+16*10)
                assert [x&4095 for x in desc]==[9,5,18,2]
                spawn,unit,timing,params=[48+((x>>12)*16) for x in desc]
                group,end=[48+x for x in struct.unpack_from('<II',raw,48+16*12+9*4)]
                assert raw[group]==9 and end-group==176
                # EFL section offsets are relative to the end of its 48-byte header.
                single=bytearray(raw[:48])+bytearray(32)
                for i,(at,size,kind) in enumerate(zip((spawn,unit,timing,params),(192,384,16,80),(0,5,18,2))):
                    struct.pack_into('<I',single,48+4*i,((len(single)-48)<<8)|kind)
                    single.extend(raw[at:at+size])
                struct.pack_into('<I',single,64,len(single)-48)
                single.extend(bytes(1)+raw[group+1:end])
                raw=single
                struct.pack_into('<I',raw,8,len(raw)-48)
                struct.pack_into('<HH',raw,16,1,1)
                struct.pack_into('<I',raw,44,0)
                spawn,unit,timing=80,272,656
                assert raw[unit+80:unit+144].split(b'\0')[0].endswith(b'hh130_019')
                raw[spawn+12]=1
                struct.pack_into('<I',raw,spawn+76,1)
                # Both intersections lie on local Z. Remove random angles and spin.
                struct.pack_into('<12f',raw,unit+208,*([0.]*12))
                struct.pack_into('<f',raw,unit+152,1.)
                struct.pack_into('<3f',raw,unit+192,1.,1.,1.)
                assert struct.unpack_from('<3I',raw,timing)==(5,30,10)
                struct.pack_into('<3I',raw,timing,5,19,16)
                struct.pack_into('<f',raw,unit+48,.009)
        # Keep the internal material key shared between the MOD and MRL.
        path=path.replace('cm130_000','hh130_019').replace('w12_503','h19_503')
        score.append(dict(e,name=path,blob=zlib.compress(raw,9),dsize=len(raw)))
    assert [zlib.decompress(e['blob'])[:3] for e in score]==[b'TEX',b'MRL',b'MOD',b'EFL']
    # Keep the same geometry, timing and opacity for both score colours.
    staff=score[-1]
    red=bytearray(zlib.decompress(staff['blob']))
    for off in (272+72,272+76):
        red[off:off+4]=bytes((255,94,112,min(255,red[off+3]*2)))
    score.append(dict(staff,name=staff['name'].replace('h19_503','h20_503'),blob=zlib.compress(red,9)))
    stock=zlib.decompress(next(e for e in entries if e['name']==r'effect\pel\pl\w12_000' and e['hash']==0x5a525c16)['blob'])
    for r in pel_groups(stock)[2]:
        if r['uid'] in (510,511):
            row=bytearray(r['raw'].replace(b'w12_503',b'h19_503'))
            assert struct.unpack_from('<HH',row,-112)==(r['uid'],65535)
            struct.pack_into('<f',row,-156,100.)  # root-relative Y, waist height
            fx.append(row)
            if r['uid']==511:
                finish=row.replace(b'h19_503',b'h20_503')
                struct.pack_into('<H',finish,-112,512)
                fx.append(finish)
    private=pel[:8]+struct.pack('<III',0,0,len(fx))+b''.join(fx)
    assert [r['uid'] for r in pel_groups(private)[2]]==[116,510,511,512]
    template=next(e for e in entries if e['hash']==0x5a525c16)
    # Transform the head segment into joint 8 space for the second slam only.
    size_entry=next(e for e in entries if e["hash"]==0x5653c1b0)
    shape=bytearray(zlib.decompress(size_entry["blob"]))
    assert struct.unpack_from("<II",shape,16)==(1,56)
    assert struct.unpack_from("<II",shape,56)==(8,1)
    start=int(rows[103]["wrist_start"])
    wrists=(BASE/"P1/wrists.bin").read_bytes()
    grip=struct.unpack_from("<7f",wrists,(start+83)*56)
    assert all(struct.unpack_from("<7f",wrists,(start+f)*56)==grip for f in range(83,116))
    for off,z in ((16,115.),(32,190.)):
        end=qrotate(grip[3:],(0.,0.,z))
        struct.pack_into("<3f",shape,56+off,*(x+y for x,y in zip(grip,end)))
    slam=dict(size_entry,name=r"player\hit\horn_slam",blob=zlib.compress(shape,9),dsize=len(shape))
    swing=dict(size_entry,name=r"player\hit\horn_double_swing")
    write(output_arc, version, [dict(member, name=name, blob=zlib.compress(motions,9), dsize=len(motions)),
        *score,dict(template,name=r"effect\pel\pl\w12_horn_echo",blob=zlib.compress(private,9),dsize=len(private)),slam,swing])
    _, (check,*score_check,fx_check,slam_check,swing_check) = parse(output_arc)
    assert [e["blob"] for e in score_check]==[e["blob"] for e in score]
    assert swing_check["blob"]==size_entry["blob"]
    assert zlib.decompress(slam_check["blob"])==shape
    assert zlib.decompress(fx_check['blob'])==private
    assert check["name"] == name and zlib.decompress(check["blob"]) == motions
    with tempfile.TemporaryDirectory(prefix="horn-") as directory:
        elf = Path(directory)/"horn.elf"
        with (Path(directory)/"donors.h").open("w") as header:
            header.write(turns.getvalue())
            ids = {**MOTIONS, **{int(rows[m]["GU_slot"]):m for m in EXTRA}}
            for table in ("donors", "samples", "ends"):
                print("static const unsigned", table+"[256] = {", file=header)
                for slot, mid in ids.items():
                    value = mid if table == "donors" else rows[mid]["GU_slot"] if table=="samples" else int(rows[mid]["frames_60fps"])-1
                    print(f"[{slot}]={value},", file=header)
                print("};", file=header)
            for slot, mid in ids.items():
                print(f"#define MOT_{mid} {slot}",file=header)
        (Path(directory)/"mount_data.h").write_bytes((BASE/"P2/mount_data.h").read_bytes())
        (Path(directory)/"windows.h").write_bytes((BASE/"P9/windows.h").read_bytes())
        from build_hud import build_hud
        build_hud(reader,Path(directory))
        from build_audio import build_audio
        build_audio(reader,BASE,output_arc.with_name("rise_horn_audio.arc"),ids,Path(directory))
        cc = TOOLS / "arm-none-eabi-gcc/bin/arm-none-eabi-gcc.exe"
        support = SUPPORT / "src"
        subprocess.run([
            str(cc), *(["-DHORN_TEST"] if os.environ.get("HORN_TEST") else []), "-std=c11", "-mcpu=cortex-a57", "-marm", "-mfpu=neon",
            "-mfloat-abi=softfp", "-O2", "-fno-math-errno", "-fPIC", "-ffreestanding", "-fno-builtin",
            "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
            "-fvisibility=hidden", "-nostdlib", "-shared", "-Wall", "-Wextra", "-Werror",
            "-I", directory, str(SOURCE / "style.c"), str(support / "nro_start.S"),
            "-Wl,-T," + str(support / "nro.ld"), "-Wl,--hash-style=both",
            "-Wl,--version-script=" + str(CB / "01_plugins/rise_charge_blade/exports.map"),
            "-Wl,--build-id=none", "-Wl,-z,noexecstack", "-Wl,-init,init,-fini,fini", "-o", str(elf),
        ], check=True)
        plugin = OUTPUT / "romfs/nativeNX/plugins/rise_horn_preview.nro"
        plugin.parent.mkdir(parents=True, exist_ok=True)
        plugin.write_bytes(to_nro(elf.read_bytes()))
    subprocess.run([sys.executable, "-B", str(CB / "06_tools/check_relocations.py"),
                    str(plugin)], check=True)


    manifest = json.loads((SOURCE/"manifest.json").read_text(encoding="utf8"))
    manifest.update(version="0.1.28-p31", description="P31 三音独立储存，气炎命中积累与四曲计时。")
    (OUTPUT/"manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf8")


if __name__ == "__main__":
    main()







