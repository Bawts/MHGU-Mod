"""Extract the supplied fix4 slide poses without its action or movement code."""
import bisect
from pathlib import Path
import struct
import sys
import zipfile
import zlib

WORKSPACE = Path(__file__).resolve().parents[3]
STUDIO = WORKSPACE / "01_reference/02_handoff/MHGU_RECOMP_AI_HANDOFF/workspace/06_tools/appearance_studio"


def sample(track, frame):
    i = bisect.bisect_right(track["times"], frame) - 1
    return track["values"][max(0, i)]


def build_header(path):
    sys.path.insert(0, str(STUDIO))
    from motion import decode_clip

    archive = WORKSPACE / "崛起弓箭_准星滑步修复fix4.zip"
    with zipfile.ZipFile(archive) as z:
        name, = (n for n in z.namelist() if n.endswith("/bow_rise_v3.arc"))
        arc = z.read(name)
    assert arc[:8] == b"ARC\x00\x11\x00\x01\x00"
    kind, compressed, size, offset = struct.unpack_from("<4I", arc, 76)
    assert kind == 0x76820D81 and offset + compressed <= len(arc)
    data = zlib.decompress(arc[offset:offset + compressed])
    assert len(data) == (size & 0x3FFFFFFF)
    clips = [decode_clip(data, i) for i in range(4)]
    assert [clip["frames"] for clip in clips] == [41, 41, 41, 41]

    def components(clip):
        return {(t["bone"], t["usage"]): t for t in clip["tracks"]}

    keys = sorted(components(clips[0]))
    assert len(keys) == 20 and all(usage == 0 or (bone, usage) == (0, 1) for bone, usage in keys)
    assert all(sorted(components(clip)) == keys for clip in clips)
    lines = [
        "/* Poses from the user-supplied bow_rise_v3.arc (LMT 67). */",
        "enum { SLIDE_FRAMES = 41, SLIDE_COMPONENTS = 20 };",
        "static const u8 slide_bones[SLIDE_COMPONENTS] = {" + ", ".join(str(b) for b, _ in keys) + "};",
        "static const u8 slide_usages[SLIDE_COMPONENTS] = {" + ", ".join(str(u) for _, u in keys) + "};",
        "static const int16_t slide_frames[4][SLIDE_FRAMES][SLIDE_COMPONENTS][4] = {",
    ]
    for clip in clips:
        tracks = components(clip)
        lines.append("    {")
        for frame in range(41):
            frame_values = []
            for key in keys:
                rotation = key[1] == 0
                value = sample(tracks[key], frame)
                if not rotation:
                    value = value + [0.0]
                scale = 4096 if rotation else 64
                packed = [round(x * scale) for x in value]
                assert all(-32768 <= x <= 32767 for x in packed)
                frame_values.append("{" + ", ".join(str(x) for x in packed) + "}")
            lines.append("        {" + ", ".join(frame_values) + "},")
        lines.append("    },")
    lines.append("};")
    path.write_text("\n".join(lines) + "\n", encoding="ascii")

