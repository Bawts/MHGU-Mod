import os, sys, struct, json, re, subprocess, hashlib
from pathlib import Path
project=Path(__file__).resolve().parent
root=project.parents[1]
support=project.parent/'Subcamp'
sys.path.insert(0,str(support/'tools'))
from nro import convert
build=project/'build'
build.mkdir(exist_ok=True)
folder=root/'04_build/道具箱扩容/P5.5'
folder.mkdir(parents=True,exist_ok=True)
out=folder/(sys.argv[1] if len(sys.argv)>1 else '道具箱扩容')
ref=root/'01_reference/01_code/decompiled'
src=(ref/'main.c').read_text('utf8',errors='ignore')
parts=re.split(r'//----- \((60[0-9A-F]+)\)',src)
rows=['函数\t函数内相对行\t显式加法\t含0x23F0\t引用内容']
funcs=set()
for addr,body in zip(parts[1::2],parts[2::2]):
    if 'dword_61858438' not in body: continue
    for n,line in enumerate(body.splitlines()):
        line=line.split('//')[0].strip()
        if 'dword_61858438' not in line: continue
        funcs.add(addr)
        rows.append(f'{addr}\t{n}\t{int("dword_61858438 +" in line)}\t{int("0x23F0" in line)}\t{line}')
(folder/'道具箱引用.tsv').write_text('\n'.join(rows),'utf-8-sig')
print('functions',len(funcs),'lines',len(rows)-1)
native=(ref/'main_text.bin').read_bytes()
checks=re.findall(r'CHECK\((0x\w+),(0x\w+),(0x\w+)\)',(project/'box.c').read_text('utf8'))
assert len(checks)==30
for x,a,b in checks:
    assert struct.unpack_from('<II',native,int(x,16))==(int(a,16),int(b,16))
def run(*args,**kwargs):
    subprocess.run(args,check=True,cwd=project,**kwargs)
cc=root/'02_toolchain/winlibs/mingw64/bin/gcc.exe'
run(cc,'-O2','-Wall','-Wextra','-Werror','test.c','-o',build/'test.exe')
# Build fixtures only. The plugin uses the mounted savedata filesystem.
game=Path(os.environ.get('MHGU_GAME_DIR','D:/MHGU'))
save=Path(os.environ.get('MHGU_SAVE_DIR',game))/'save_0'
data=(save/'system').read_bytes()
cases=bytearray()
for ptr in struct.unpack_from('<3I',data,52):
    pos=ptr+36+632
    bits=int.from_bytes(data[pos:pos+5463],'little')
    for i in range(2300):
        cases.extend(struct.pack('<HH',bits&4095,(bits>>12)&127))
        bits>>=19
    cases.extend(data[pos+5463:pos+5463+4080])
assert len(cases)==3*13280
cases.extend(struct.pack('<HH',2990,99)*2300+bytes([0xaa])*4080)
import tempfile
with tempfile.TemporaryDirectory(dir=build) as tmp:
    for location in ('default','自定义 存档'):
        mount=Path(tmp)/location/'save_0'
        mount.mkdir(parents=True)
        subprocess.run([build/'test.exe'],input=cases,check=True,cwd=mount)
        assert (mount/'ItemBox/itembox_1_a_p3.bin').stat().st_size==35204
    print('PASS default and custom save roots')
arm=str(root/'02_toolchain/arm-none-eabi-gcc/bin/arm-none-eabi-')
link=support/'link'
elf=build/'itembox.elf'
run(arm+'gcc.exe','-std=gnu11','-mcpu=cortex-a57','-marm','-mfpu=vfpv3-d16','-fno-tree-vectorize','-mfloat-abi=softfp',
    '-O2','-fno-strict-aliasing','-fPIC','-ffreestanding','-fno-builtin','-fno-stack-protector',
    '-fno-unwind-tables','-fno-asynchronous-unwind-tables','-fvisibility=hidden','-nostdlib',
    '-shared','-Wall','-Wextra','-Werror','box.c',link/'nro_start.S','-Wl,-T,'+str(link/'nro.ld'),
    '-Wl,--hash-style=both','-Wl,--version-script='+str(link/'exports.map'),'-Wl,--build-id=none',
    '-Wl,-z,noexecstack','-Wl,-init,init,-fini,fini','-o',elf)
# MHGURecomp trapped on vaddw.u16 at P3 +0x17f0. Check all executable code.
asm=subprocess.check_output([arm+'objdump.exe','-d',elf]).decode()
for op in re.findall(r'^\s*[0-9a-f]+:\s+([0-9a-f]{8})\s+(?!\.)[a-z]',asm,re.M):
    assert int(op,16)>>24 not in (0xf2,0xf3,0xf4),op
assert 'f3d221aa' not in asm and '<forge_onImGuiRender>:' not in asm
print('Native UI only, no NEON data processing/load/store')
# MenuMouse identifies the grid by the game's return address. A BLX here
# would replace it with a plugin address and lose the learned row spacing.
step_asm=subprocess.check_output([arm+'objdump.exe','-d','--disassemble=step',elf]).decode()
assert re.search(r'\sbx\s+(?:r\d+|ip)',step_asm) and not re.search(r'\sblx\s+',step_asm), 'cursor must tail-call navigate'
print('PASS cursor preserves native caller')
host=(game/'mhgurecomp.exe').read_bytes()
# Direct nn::fs imports resolve in the guest SDK, not the host executable.
import ctypes
sdk=(game/'data/exefs/sdk').read_bytes()
offset,_,size=struct.unpack_from('<III',sdk,32)
packed=struct.unpack_from('<I',sdk,100)[0]
ro=ctypes.create_string_buffer(size)
lz4=ctypes.CDLL(str(cc.parent/'liblz4.dll'))
assert lz4.LZ4_decompress_safe(sdk[offset:offset+packed],ro,packed,size)==size
strings,length=struct.unpack_from('<II',sdk,144)
symbols=ro.raw[strings:strings+length].split(b'\0')
for line in subprocess.check_output([arm+'nm.exe','-D','-u',elf]).splitlines():
    name=line.split()[-1]
    if name.startswith(b'_ZN2nn2fs'):
        assert name in symbols,name
    else:
        assert name.startswith(b'forge_') and name+b'\0' in host,name
rel=subprocess.check_output([arm+'readelf.exe','-r',elf]).decode()
assert set(re.findall('R_ARM_\\w+',rel))<={'R_ARM_RELATIVE','R_ARM_GLOB_DAT','R_ARM_JUMP_SLOT','R_ARM_ABS32'},rel
image=elf.read_bytes()
nro=bytearray(convert(image))
nro[0x40:0x60]=hashlib.sha256(image).digest()
assert struct.unpack_from('<I',nro,0x38)[0]>=29412
for offset in re.findall(r'^([0-9a-f]{8})\s+\w+\s+R_ARM_',rel,re.M):
    assert struct.unpack_from("<I",nro,0x30)[0]<=int(offset,16)<len(nro)
assert nro[16:20]==b'NRO0' and len(nro)==struct.unpack_from('<I',nro,24)[0]
p=out/'romfs/nativeNX/plugins/itembox.nro'
p.parent.mkdir(parents=True,exist_ok=True)
assert b'savedata:/ItemBox/' in nro and b'D:/MHGU' not in nro
p.write_bytes(nro)
manifest=dict(manifest_version=3,id='local/itembox',name=out.name,version='0.5.5',authors=['Local'],
    description='原生道具箱 50 页。原箱优先存至 99，扩展库存优先扣除，合计上限 9999。',requires={},conflicts={},load=dict(after=[],before=[]))
(out/'manifest.json').write_text(json.dumps(manifest,indent=2,ensure_ascii=False),'utf8')
(out/'说明.txt').write_bytes((project/'说明.txt').read_bytes())
print(p,len(nro),hashlib.sha256(nro).hexdigest())
