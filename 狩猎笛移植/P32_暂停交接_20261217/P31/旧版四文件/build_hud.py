# Switch Horn UV sprites from the local Sunbreak HUD2 BC7 atlas.
import struct
from PIL import Image

def build_hud(reader, directory):
    paths=['natives/nsw/gui/70_uvsequence/horn.uvs.7','natives/nsw/gui/80_texture/hud2_iam.tex.28']
    reader.prepare(paths)
    uv,tex=[reader.get_file(k).getvalue() for k in paths]
    assert uv[:4]==b'.SVU' and struct.unpack_from('<I',uv,96)[0]==32
    assert tex[:4]==b'TEX\0' and struct.unpack_from('<HH',tex,8)==(256,512)
    assert struct.unpack_from('<I',tex,16)[0]==99 and tex[32]==4 and len(tex)==56+131072
    # One 16-GOB block vertically. Each 4x4 BC7 block takes 16 bytes.
    def offset(x,y):
        return 56+(x//4)*8192+(y//8)*512+(x%4//2)*256+(y%8//2)*64+y%2*16+x%2*32
    raw=b''.join(tex[i:i+16] for y in range(128) for x in range(64) for i in [offset(x,y)])
    src=Image.frombytes('RGBA',(256,512),raw,'bcn',7)
    dst=Image.new('RGBA',(256,256))
    with (directory/'horn_ui.h').open('w') as h:
        print('static const unsigned char sprites[][4]={',file=h)
        for i in (*range(16),19,31):
            box=tuple(round(v*n) for v,n in zip(struct.unpack_from('<4f',uv,112+32*i),(256,512,256,512)))
            tile=src.crop(box)
            # The horn emblem straddles row 256 of the source atlas.
            xy=(150,170) if i==31 else box[:2]
            assert xy[0]+tile.width<=256 and xy[1]+tile.height<=256
            dst.paste(tile,xy)
            print('[%d]={%d,%d,%d,%d},'%(i,*xy,*tile.size),file=h)
        print('};\nstatic const unsigned char pixels[]={',file=h)
        for row in range(256):
            print(','.join(map(str,dst.crop((0,row,256,row+1)).tobytes()))+',',file=h)
        print('};',file=h)
