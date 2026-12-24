import json,sys,subprocess,struct,re
from pathlib import Path
project=Path(__file__).resolve().parent
root=project.parents[1]
sys.path.insert(0,str(project/'tools'))
from nro import convert
out=root/'04_build/副营地与快速旅行/P28/副营地与快速旅行'
arm=root/'02_toolchain/arm-none-eabi-gcc/bin/arm-none-eabi-'
build=project/'build'
build.mkdir(exist_ok=True)
from terrain import generate
generate(build/'points.h')
import assets
assets.extract(build)
elf=build/'camp_travel.elf'
def run(*args):
    subprocess.run(args,check=True,cwd=project)
run(root/'02_toolchain/cb-v010/python/python.exe','-B','-c',"import sys;sys.path.insert(0,'.');import map_icons")
run(root/'02_toolchain/cb-v010/python/python.exe','-B','stages.py')
run(root/'02_toolchain/winlibs/mingw64/bin/gcc.exe','-O2','-Ibuild','-Wall','-Werror','-Wno-unused-variable','-Wno-unused-function','-fno-strict-aliasing','test.c','-o',build/'test.exe')
run(build/'test.exe')
assets.check(build)
run(str(arm)+'gcc.exe','-std=gnu11','-Ibuild','-mcpu=cortex-a57','-marm','-mfpu=neon','-mfloat-abi=softfp',
    '-O2','-fno-math-errno','-fno-strict-aliasing','-fPIC','-ffreestanding','-fno-builtin','-fno-stack-protector','-fno-unwind-tables',
    '-fno-asynchronous-unwind-tables','-fvisibility=hidden','-nostdlib','-shared','-Wall','-Wextra','-Werror',
    'camp.c','link/nro_start.S','-Wl,-T,link/nro.ld','-Wl,--hash-style=both','-Wl,--version-script=link/exports.map',
    '-Wl,--build-id=none','-Wl,-z,noexecstack','-Wl,-init,init,-fini,fini','-o',elf)
imports=subprocess.check_output([str(arm)+'nm.exe','-D','-u',elf]).decode().splitlines()
host=Path('D:/MHGU/mhgurecomp.exe').read_bytes()
for line in imports:
    name=line.split()[-1]
    assert name.encode()+b'\0' in host and name.startswith(('forge_','igGet','igButton','igTextUnformatted','igCollapsingHeader_TreeNodeFlags','igCombo_Str','ImDrawList_','igImFile','igImFormatString')),name
rel=subprocess.check_output([str(arm)+'readelf.exe','-r',elf]).decode()
assert set(re.findall('R_ARM_\\w+',rel))<={'R_ARM_RELATIVE','R_ARM_GLOB_DAT','R_ARM_JUMP_SLOT','R_ARM_ABS32'},rel
native=(root/'01_reference/01_code/decompiled/main_text.bin').read_bytes()
assert native[0x2d37b0:0x2d37bc].hex()=='040ab31e0400a0e117b5feeb'
for off,expected in [(0x3de4b0,'00482de934009fe5'),(0x3de4f8,'1020a0e34000a0e3'),(0x66eeec,'70402de90050a0e1'),
 (0x54edec,'00482de9010053e3'),(0x56de60,'70402de918d04de2'),(0x56dfac,'70402de918d04de2'),(0x62cb68,'240090e50f10a0e3'),(0x62ca2c,'10402de90040a0e1'),
 (0x86d34c,'f0482de928d04de2'),(0x545f78,'982290e5010052e1'),(0x7c5e4c,'70402de90e8b2ded'),(0x15339c,'f0412de910d04de2'),(0x2d36cc,'f0472de908d04de2'),(0x280c1c,'f41400e3082500e3'),(0x950bcc,'0600d0e55001e0e7'),
 (0x48c4f0,'f0412de908d04de2'),(0x49ae60,'70402de90050a0e1'),(0x5004fc,'f04f2de904d04de2'),
 (0x619bf8,'f04f2de91cb08de2'),(0x61bde8,'704c2de910b08de2'),(0xb5c5cc,'f0412de90170a0e1'),
 (0xb5d028,'f0412de90080a0e1'),(0x82710c,'f0482de90040a0e1'),(0x2a8d10,'30482de90150a0e1'),(0x50005c,'f04f2de91cb08de2'),(0x2778cc,'f04b2de908d04de2'),(0x3a5ed0,'060051e33b00008a'),(0x3f8634,'1c0090e5050040e2')]:
    assert native[off:off+8].hex()==expected
ro=(root/'01_reference/01_code/decompiled/main_rodata.bin').read_bytes()
assert struct.unpack_from('<6I',ro,0x1628f84-0x13f2000)==(2017,2,0,0,0,0)
for addr in re.findall(r'^([a-fA-F0-9]{8}) +[0-9a-f]+ +R_ARM_',rel,re.M):
    assert int(addr,16)>=struct.unpack_from("<I",convert(elf.read_bytes()),0x30)[0],addr
nro=convert(elf.read_bytes())
assert nro[16:20]==b'NRO0' and len(nro)==struct.unpack_from('<I',nro,24)[0]
p=out/'romfs/nativeNX/plugins/camp_travel.nro'
p.parent.mkdir(parents=True,exist_ok=True)
p.write_bytes(nro)
(out.parent/'副营地地图预览.html').write_bytes((build/'maps.html').read_bytes())
manifest=dict(manifest_version=3,id='local/camp_travel',name=out.name,version='0.28.0',authors=['Local'],description='GU 任务子菜单快速旅行，15 张地图、30 个实测出口。仅通过绑定键打开菜单。',requires={},conflicts={},load=dict(after=[],before=[]))
(out/'manifest.json').write_text(json.dumps(manifest,indent=2,ensure_ascii=False),encoding='utf8')
(out/'说明.txt').write_bytes((project/'说明.txt').read_bytes())
print('verified imports',len(imports),'NRO',len(nro),p)
