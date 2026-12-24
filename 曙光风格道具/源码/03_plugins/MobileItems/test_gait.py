from pathlib import Path
import subprocess,re
src=Path('src')
code=(src/'mobile_medicine.c').read_text()
code=code[:code.index('EXPORT void forge_onLoad(')]
for name in ['medicine.inc','medicine_pose.inc','medicine_gait.inc']:
    code=code.replace('#include "'+name+'"',(src/name).read_text())
code=code.replace('extern void *fopen(const char *, const char *);','').replace('extern int fclose(void *);','')
code=code.replace('(uintptr_t)((object) + (offset))','(memory + (object) + (offset))')
code=code.replace('(Word)(uintptr_t)__builtin_return_address(0) == base + 0x4d8004','true')
code=re.sub(r'__asm__\("vsqrt.*?;', 'length = sqrtf(norm);', code)
# Translate the 32-bit guest cursor into the simulated memory array.
code=code.replace('FIELD(Word, cursor, 0) = (Word)(uintptr_t)&pose[track];',
    'FIELD(struct FieldSlopeRow,0x9000,track*36)=pose[track]; FIELD(Word,cursor,0)=0x9000+track*36;')
for fn,body in dict(call='assert(offset==0x2831e0 && b==1 && c==80 && d==12); FIELD(uint16_t,a,ACTION_NO)=80; FIELD(uint8_t,a,5)=0; return 1;',gameplay_pad='return 0x5000;',input_heading='return 0;',field_sprint_held='return sprint;',
  scroll_menu_open='return false;',settle_drink_run='drains++;',request_rise_roll='rolls++;',
  combat_active='return actor == local_hunter;').items():
    code,n=re.subn(r'(?s)(static \w+ '+fn+r'\([^)]*\)\s*\{).*?\n}',r'\1 '+body+'\n}',code)
    assert n==1,fn
Path('build/mock_plugin.c').write_text(code)
gcc=Path('../../02_toolchain/winlibs/mingw64/bin/gcc.exe')
subprocess.run([gcc,'-O2','-fno-strict-aliasing','-Wno-attributes','-Wno-pointer-to-int-cast','-Ibuild','-Isrc','test_gait.c','-o','build/test_gait.exe'],check=True)
subprocess.run(['build/test_gait.exe'],check=True)
