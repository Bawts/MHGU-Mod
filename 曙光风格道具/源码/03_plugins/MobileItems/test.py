"""Offline checks only. Does not launch the game or access saves."""
import re
import struct
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
gcc = root / '02_toolchain/winlibs/mingw64/bin/gcc.exe'
source = Path('src/medicine.inc').read_text()
items = Path('src/medicine_items.inc').read_text()
def function(name):
    start = source.index('static ', source.index(name + '(') - 16)
    return source[start:source.index('\n}',start)+2]

# Compile real handler bodies with simulated native callbacks.
mock = """
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef unsigned Word;
static unsigned charges,ends,inventory=3;
static bool active=true, medicine_ready=true;
static Word medicine_effect_actor,local_hunter;
#define MEDICINE_MIGHT_SEED 303
#define MEDICINE_ADAMANT_SEED 304
enum {MAIN_MOTION,STICK_MAGNITUDE,PHYSICS_MODE,ROLL_STAMINA,MEDICINE_ITEM=6,
 MEDICINE_FINISH=87,MEDICINE_USE_MOTION=519,MEDICINE_ANCIENT=29,MEDICINE_MAX_STAMINA=10,
 PAD_X=4096,SETTINGS_MORPH=2048};
enum RollDraw {ROLL_DRAW_AXE,ROLL_DRAW_SWORD,ROLL_DRAW_READY};
static uint32_t fields[16];
#define FIELD(t,a,o) (*(t*)&fields[o])
#define call(...) inventory
#define forge_log(...) ((void)0)
#define hunter_can_eat_mushrooms(a) true
#define owns_drink(a) active
#define is_action(...) true
#define sheathed_axe_pressed(a) false
#define begin_ground_draw(...) false
#define native_medicine_finish(...) (++ends,active=false)
#define native_medicine_effect(...) (++charges)
"""
mock += items[:items.index('enum {')]
mock += source[source.index('static struct {\n    Word actor;\n    unsigned item, area'):source.index('} medicine;')+11]
mock += '\n'.join(function(name) for name in ['apply_medicine_effect','settle_motion_item','cancel_drink_with_draw'])
mock += """
int main(void) {
    struct MedicineDose d={.item=10,.gradual=true};
    medicine.dose=&d; fields[MEDICINE_ITEM]=medicine.item=10;
    apply_medicine_effect(1,0,0,0);
    apply_medicine_effect(1,0,0,0);
    assert(charges==1 && medicine.settled && medicine.recovery_end==0);
    for(int i=0;i<2;i++) {
        d.take=!i; d.sprinkle=i; medicine.sip_started=medicine.settled=false;
        apply_medicine_effect(1,0,0,0);
        assert(charges==1+i);
        settle_motion_item(1,10); settle_motion_item(1,10);
        assert(charges==2+i);
    }
    inventory=0; medicine.sip_started=medicine.settled=false;
    settle_motion_item(1,10); assert(charges==3);
    assert(!cancel_drink_with_draw(1,PAD_X,true) && ends==0);
    medicine.finish_pending=true;
    assert(cancel_drink_with_draw(1,PAD_X,true) && ends==1 && !medicine.finish_pending);
    puts("PASS: mocked capped healing, swallow, powder, zero stock, rejected attack cancel");
}
"""
Path('build/mock.c').write_text(mock,encoding='utf8')
for src in ['test.c','build/mock.c']:
    subprocess.run([gcc,'-O2','-fno-strict-aliasing',src,'-o','build/test.exe'],check=True)
    subprocess.run(['build/test.exe'],check=True)
subprocess.run([sys.executable,'-B','test_gait.py'],check=True)
text = (root/'01_reference/01_code/decompiled/main_text.bin').read_bytes()
code = ''.join(f.read_text() for f in Path('src').iterdir())
sigs = re.findall(r'morph_weapon_entry\((0x\w+), (0x\w+), (0x\w+)\)',code)
assert len(sigs)==21
for off,a,b in sigs:
    assert struct.unpack_from('<II',text,int(off,16))==(int(a,16),int(b,16)),off
print('PASS: 21 entry signatures')
tools=root/'01_reference/02_handoff/MHGU_RECOMP_AI_HANDOFF/workspace/06_tools'
nro=root/'04_build/MobileItems/0.3.7/曙光风格道具/romfs/nativeNX/plugins/sunbreak_items.nro'
for name in ['nro_info.py','check_relocations.py']:
    subprocess.run([sys.executable,'-B',tools/name,nro],check=True)
