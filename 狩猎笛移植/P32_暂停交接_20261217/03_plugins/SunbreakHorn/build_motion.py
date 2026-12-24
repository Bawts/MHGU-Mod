"""Build an isolated body-motion ARC and export wrist data for offline inspection."""
import csv
import math
from pathlib import Path
import struct, sys, zlib
root = Path(__file__).resolve().parents[2]
kit = root / "01_reference/04_tools/mhgu_rise_motion/portable"
sys.path[:0] = [str(kit / "06_tools"), str(kit / "01_plugins/hbg_mobile_repair/hbg_mobile_shot"),
                str(root / "02_toolchain/cb-v010/.tools/reasy-8c35b7c/source")]
from arc_pack import parse, write
from build_animation_bank import convert, gu_lmt
from build_runtime_bank import encode_bank
from file_handlers.pak.reader import CachedPakReader
from rise_motion import MotionList

from file_handlers.motion.mhr.attachments import weapon_hold_properties
from file_handlers.motion.mhr.codec import MHR_MOTION_FORMAT_CODEC

path = "natives/NSW/player/mot/plw_Horn_100.motlist.528"
reader = CachedPakReader.from_paks(sorted(map(str, (root / "Rise-Sunbreak/RomFS").glob("*.pak"))), game="MHRise")
reader.prepare([path])
source = MotionList(reader.get_file(path).getvalue())
version, entries = parse("D:/MHGU/data/romfs/nativeNX/arc/player/quest/w12.arc")
member = next(e for e in entries if e["hash"] == 0x76820d81)
bank = zlib.decompress(member["blob"])
stock = gu_lmt.anims(bank)

doc = MHR_MOTION_FORMAT_CODEC.parse(source.data, label=path)
holds = {s.motion_id: weapon_hold_properties(s.payload.value) for s in doc.slots if s.payload}

out = root / "04_build/曙光狩猎笛/P1"
out.mkdir(parents=True, exist_ok=True)
ids = sorted(source.motions)
free = [i for i in range(32, len(stock)) if not stock[i]]
if len(free) < len(ids):
    raise ValueError("Not enough free w12 slots")
slots = free[-len(ids):]
clips, rows, wrists = [], [], []
hands = ("L_Weapon_00", "R_Weapon_00")
for mid, slot in zip(ids, slots, strict=True):
    clip = convert(source, mid, fps=60)
    # Only borrow a w12 header with a real event table. No original events are played.
    clip.update(index=len(clips), native_index=1)
    clips.append(clip)
    bones = source.skeleton(mid)
    curves = source.curves(mid, set(hands))
    keys = [holds[mid][side].keys for side in ("left", "right")]
    for hand, arm in zip(hands, ("L_Arm_03", "R_Arm_03")):
        socket = next(b for b in bones if b["name"] == hand)
        assert bones[socket["parent"]]["name"] == arm
    for frame in range(clip["frames"]):
        pose = []
        for hand in hands:
            pose.extend(100*x for x in curves[hand, 0].sample(frame))
            pose.extend(curves[hand, 1].sample(frame))
        assert len(pose) == 14 and all(map(math.isfinite, pose))
        wrists.append(struct.pack("<14f", *pose))
    grip = [" ".join(f"{k.frame:g}:{k.value}" for k in seq) for seq in keys]
    rows.append([mid, slot, clip["name"], clip["frames"], int(clip["loop"]),
                 len(wrists)-clip["frames"], *grip])

encoded = bytearray(encode_bank(bank, clips))
for offset, clip in zip(gu_lmt.anims(encoded), clips, strict=True):
    end = clip["tracks"][0]["values"][-1]
    struct.pack_into("<II4f", encoded, offset+8, clip["frames"],
                     0 if clip["loop"] else 0xffffffff, *end[:3], 0.)
    event = struct.unpack_from("<I", encoded, offset+52)[0]
    assert event
    size = gu_lmt.GROUP * gu_lmt.GROUPS
    encoded[event:event+size] = bytes(size)
result = gu_lmt.splice(bank, encoded, list(enumerate(slots)))
arc = out / "horn_body_test.arc"
name = r"player\mot\forge\horn_body_test"
write(arc, version, [dict(member, name=name, blob=zlib.compress(result, 9), dsize=len(result))])
ver, (entry,) = parse(arc)
actual = zlib.decompress(entry["blob"])
assert ver == version and entry["name"] == name and actual == result
after = gu_lmt.anims(actual)
assert {i for i in range(len(stock)) if stock[i] != after[i]} == set(slots)
assert actual[8+4*len(stock):len(bank)] == bank[8+4*len(stock):]
for slot, clip in zip(slots, clips, strict=True):
    offset = after[slot]
    gu_lmt.blocks(actual, offset)
    assert struct.unpack_from("<I", actual, offset+8)[0] == clip["frames"]
    event = struct.unpack_from("<I", actual, offset+52)[0]
    assert event and actual[event:event+size] == bytes(size)
with (out / "motions.csv").open("w", encoding="utf-8-sig", newline="") as f:
    csv.writer(f).writerows([["MOT","GU_slot","clip","frames_60fps","loop","wrist_start",
                              "left_hold_frame:value","right_hold_frame:value"], *rows])
(out / "wrists.bin").write_bytes(b"".join(wrists))
print(f"{len(ids)} clips, {len(wrists)} wrist pairs, {sum(bool(x) for x in stock)} stock slots unchanged, {arc.stat().st_size} bytes")

