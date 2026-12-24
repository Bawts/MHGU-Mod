"""Build the supplementary HUD from the installed GU button font and HUD sheet."""
import sys,zlib
from pathlib import Path
from PIL import Image
from arc_pack import parse

def build_hud(directory):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'MHGU-Rise-Style-Charge-Blade/06_tools/appearance_studio/vendor'))
    from texwrite import parse_tex,decode_tex
    root=Path('D:/MHGU/data/romfs/nativeNX')
    def tex(path,key):
        entry=next(e for e in parse(root/path)[1] if e['name'].endswith(key))
        return decode_tex(parse_tex(zlib.decompress(entry['blob'])))
    pad=tex('loc/arc/resident.arc','button_festa_00_ID')
    hud=tex('chS/arc/quest_chS.arc','HD_hud00_BM_NOMIP')
    assert pad.size==(256,256) and hud.size==(512,512)
    tiles=[pad.crop((x,y,x+24,y+24)) for x,y in [(48,96),(24,0),(72,0),(0,24)]]
    tiles.extend([hud.crop((384,32,492,56)),hud.crop((314,56,366,88))])
    sheet=Image.new('RGBA',(128,96))
    with (directory/'horn_ui.h').open('w') as h:
        print('static const unsigned char sprites[][4]={',file=h)
        for tile,(x,y) in zip(tiles,[(0,0),(26,0),(52,0),(78,0),(0,26),(0,52)],strict=True):
            sheet.paste(tile,(x,y))
            print('{%d,%d,%d,%d},'%(x,y,*tile.size),file=h)
        print('};\nstatic const unsigned char pixels[]={',file=h)
        for row in range(sheet.height):
            print(','.join(map(str,sheet.crop((0,row,128,row+1)).tobytes()))+',',file=h)
        print('};',file=h)
