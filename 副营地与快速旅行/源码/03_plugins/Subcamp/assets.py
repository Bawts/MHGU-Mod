import struct,re,zlib
from pathlib import Path
root=Path('D:/MHGU/data/romfs/nativeNX')
def readarc(name):
 b=(root/name).read_bytes()
 for i in range(struct.unpack_from('<H',b,6)[0]):
  n,t,l,m,o=struct.unpack_from('<64s4I',b,12+i*80)
  yield n.split(b'\0')[0].decode(),zlib.decompress(b[o:o+l])

def extract(build):
 b=next(b for n,b in readarc('arc/shell/pl/com.arc') if n.endswith('cm002_008') and b[:3]==b'EFL')
 assert len(b)==16784
 (build/'green.bin').write_bytes(b[48:])
def check(build):
 green=(build/'green.bin').read_bytes()
 palette={o+delta for o in (0x1b58,0x1cd8,0x1e18,0x1fc8) for delta in (0,1,2,4,5,6)}
 for variant in ('cyan','pink'):
  fx=(build/(variant+'.bin')).read_bytes()
  diff={i for i,(a,b) in enumerate(zip(green,fx)) if a!=b}
  assert len(fx)==len(green) and diff and diff<=palette
  for o in (0x1b58,0x1cd8,0x1e18,0x1fc8):
   r,g,b=fx[o:o+3]
   assert (g==b>r if variant=='cyan' else r>b>g)
  print(variant,'smoke:',len(diff),'changed; alpha and all non-RGB bytes equal')


