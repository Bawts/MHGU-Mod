"""Build the private action sound bank using the CB/LS Switch-to-GU encoder."""
from pathlib import Path
import csv, struct, sys, tempfile, wave
import numpy as np

# Events resolved via hrn WEL / HIRC. Keep the GU instrument: no 210983134
# melody loop or 3257289569 (one instrument out of 124). Use oneoff 101
# only for material actions, with gains calibrated against the GU training mix (dB).
EVENTS={
    1229087114: [(1045907855,-9)],
    1232857449: [(1067616591,-10)],
    1566605654: [(548689873,1),(4054166,1),(674819551,1)],
    1621579101: [(1051284786,3),(802017036,3)],
    2834937172: [(913326526,-11)],
    2884861328: [(959762488,-5)],
    3230773412: [(27878305,-3),(996923766,-3)],
    3281532204: [(1026937126,0)],
    3647274272: [(123363127,-10)],
    3680154726: [(620216820,7)],
}

def build_audio(reader, base, output, ids, headers):
    root=base.parents[1]
    cb=root/'03_plugins/MHGU-Rise-Style-Charge-Blade'
    tools=root/'02_toolchain/cb-v010/.cache'
    sys.path.extend(str(cb/x) for x in ('01_plugins/mhw_ls_rebuild/tools','01_plugins/rathian_ride/tools','01_plugins/arena_training/tools','06_tools'))
    sys.path.append(str(tools/'mhw_anim_tools_core'))
    import stage_rise_audio as sr
    import import_rise_longsword_audio as ls
    sr.AUDIO_TOOLS=tools/'mhw_audio_tools'
    media={}
    for name in ('com','oneoff_101'):
        path=f'natives/nsw/sound/wwise/pl_wp_hrn_{name}_media.bnk.2.nsw'
        reader.prepare([path])
        data=reader.get_file(path).getvalue()
        pos=data.index(b'DIDX')
        size,=struct.unpack_from('<I',data,pos+4)
        start=pos+8+size
        assert data[start:start+4]==b'DATA'
        for ident,offset,length in struct.iter_unpack('<III',data[pos+8:start]):
            media[ident]=data[start+8+offset:start+8+offset+length]
    resource=r'sound\se\forge\rise_horn\snd_horn'
    with tempfile.TemporaryDirectory(dir=headers) as tmp:
        ranges=ls.write_audio(output,media,Path('D:/MHGU/data/romfs'),Path(tmp),events=EVENTS,resource=resource)
        resources=ls.entries(output.read_bytes())
        for group in EVENTS.values():
            for ident,_ in group:
                blob=resources[f'sound/se/forge/rise_horn/wav/w{ident}',sr.WAVE_TYPE][1]
                rate,samples=ls.gu_samples(blob)
                with wave.open(str(Path(tmp)/f'{ident}.wav')) as clip:
                    assert clip.getframerate()==rate and clip.getnchannels()==1
                    original=np.frombuffer(clip.readframes(clip.getnframes()),'<i2')
                assert np.corrcoef(original,samples)[0,1]>.99
    # GU instrument requests. Split the longer trio loop into two phrases.
    cues={(151,50,18,0),(152,18,16,0),(152,138,17,0),(166,66,18,0)}
    with (base/'P24/曙光狩猎笛音效/动作帧与Wwise事件.csv').open(encoding='utf-8-sig') as f:
        for mot,frame,track,trigger,event in list(csv.reader(f))[1:]:
            m,t,e=int(mot),int(float(frame)),int(event)
            if m==110:m,t=109,t+60
            if m>=101 and m in ids.values() and e in ranges:
                cues.add((m,t,*ranges[e]))
    with (headers/'audio.h').open('w') as h:
        for cue in sorted(cues):print('{%d,%d,%d,%d},'%cue,file=h)
    print('action audio',len(cues),'cues',len(resources),'resources')
