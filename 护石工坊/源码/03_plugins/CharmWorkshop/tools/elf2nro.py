"""Minimal ELF32/ARM -> Nintendo NRO converter (Python standard library only)."""
from pathlib import Path
import struct
import sys


def align(n):
    return (n+4095)&~4095


def convert(elf):
    if elf[:7] != b'\x7fELF\x01\x01\x01' or struct.unpack_from('<H',elf,18)[0]!=40:
        raise ValueError('expected little-endian ELF32 ARM')
    phoff=struct.unpack_from('<I',elf,28)[0]
    size,count=struct.unpack_from('<HH',elf,42)
    loads=[]
    for i in range(count):
        p=struct.unpack_from('<8I',elf,phoff+i*size)
        if p[0]==1:
            loads.append(p)
    if len(loads)!=3:
        raise ValueError('expected exactly three load segments')
    loads.sort(key=lambda p:p[2])
    if loads[0][2]!=0 or any(p[2]%4096 for p in loads):
        raise ValueError('unaligned segment layout')
    end=loads[-1][2]+align(loads[-1][4])
    out=bytearray(end)
    for p in loads:
        if p[1]+p[4]>len(elf) or p[2]+p[4]>end:
            raise ValueError('truncated ELF segment')
        out[p[2]:p[2]+p[4]]=elf[p[1]:p[1]+p[4]]
    out[0x10:0x14]=b'NRO0'
    struct.pack_into('<III',out,0x14,0,end,0)
    for i,p in enumerate(loads):
        struct.pack_into('<II',out,0x20+i*8,p[2],align(p[4]))
    struct.pack_into('<I',out,0x38,align(max(0,loads[2][5]-align(loads[2][4]))))
    # NRO's optional module build identifier remains zero; loading uses MOD0.
    out[0x40:0x60]=bytes(32)
    # Publish the optional symbol table ranges as well as MOD0/.dynamic.
    shoff=struct.unpack_from('<I',elf,32)[0]
    shsize,shcount,shnames=struct.unpack_from('<HHH',elf,46)
    names=struct.unpack_from('<10I',elf,shoff+shnames*shsize)
    strings=elf[names[4]:names[4]+names[5]]
    for i in range(shcount):
        s=struct.unpack_from('<10I',elf,shoff+i*shsize)
        name=strings[s[0]:strings.index(0,s[0])]
        if name in (b'.dynstr',b'.dynsym'):
            struct.pack_into('<II',out,0x70 if name==b'.dynstr' else 0x78,s[3],s[5])
    mod=struct.unpack_from('<I',out,4)[0]
    if out[mod:mod+4]!=b'MOD0':
        raise ValueError('MOD0 missing')
    return bytes(out)


if __name__=='__main__':
    src,dst=map(Path,sys.argv[1:])
    data=convert(src.read_bytes())
    dst.parent.mkdir(parents=True,exist_ok=True)
    dst.write_bytes(data)
    print(f'{dst}: {len(data)} bytes')
