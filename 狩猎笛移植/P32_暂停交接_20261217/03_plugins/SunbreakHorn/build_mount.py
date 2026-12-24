"""Turn P1 wrist poses into a per-slot mount table for the horn plugin."""
import csv
import math
import struct
from pathlib import Path

base = Path(__file__).resolve().parents[2] / "04_build/曙光狩猎笛"
out = base / "P2"
out.mkdir(exist_ok=True)
data = (base / "P1/wrists.bin").read_bytes()
rows = list(csv.DictReader((base / "P1/motions.csv").open(encoding="utf-8-sig")))
poses, frames, clips, changes = {}, [], {}, []
for row in rows:
    slot, start, count = (int(row[k]) for k in ("GU_slot", "wrist_start", "frames_60fps"))
    assert slot not in clips and 0 <= slot < 256 and start == len(frames) and count > 0
    clips[slot] = (start, count)
    keys = []
    for hand in ("left", "right"):
        seq = [tuple(map(int, pair.split(":"))) for pair in row[hand+"_hold_frame:value"].split()]
        assert seq[0][0] == 0 and all(value in (1, 2) for _, value in seq)
        keys.append(seq)
    prev = None
    for f in range(count):
        # REasy weapon_attachment: 2 is AttachMain, (1,1) returns to the body.
        state = tuple([v for t, v in seq if t <= f][-1] for seq in keys)
        parent = {(1,1):0, (2,1):1, (1,2):2}[state]
        if parent != prev:
            changes.append((row["MOT"], slot, f, ("body","left","right")[parent]))
            prev = parent
        if not parent:
            frames.append((0,0))
            continue
        pose = struct.unpack_from("<7f", data, (start+f)*56 + (parent-1)*28)
        assert all(map(math.isfinite, pose)) and abs(math.hypot(*pose[3:])-1)<1e-5
        frames.append((parent, poses.setdefault(pose, len(poses))))
assert len(data) == len(frames)*56 and max(len(poses),len(frames)) < 65536
with (out/"mount_data.h").open("w", encoding="ascii") as h:
    print("static const struct HornClip horn_clips[256] = {", file=h)
    for slot,(start,count) in clips.items():
        print(f"    [{slot}] = {{{start},{count}}},", file=h)
    print("};\nstatic const struct HornKey horn_keys[] = {", file=h)
    for parent,idx in frames:
        print(f"    {{{parent},{idx}}},", file=h)
    print("};\nstatic const struct HornPose horn_poses[] = {", file=h)
    for pose in poses:
        print("    {{" + ",".join(float(v).hex()+"f" for v in pose) + "}},", file=h)
    print("};", file=h)
with (out/"mounts.csv").open("w",encoding="utf-8-sig",newline="") as f:
    csv.writer(f).writerows([["MOT","GU_slot","start_frame","parent"],*changes])
print(len(clips),"slots,",len(poses),"unique poses,",len(changes)-len(clips),"transitions")

