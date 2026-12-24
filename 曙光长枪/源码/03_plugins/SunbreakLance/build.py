"""Build the Lance motion preview from the local Switch resource dumps."""
from math import atan2, cos, sin, tau
import os
import subprocess
import struct
import sys
import tempfile
import zlib
from pathlib import Path

WORKSPACE = Path(__file__).resolve().parents[2]
CB = Path(os.environ["MHGU_LANCE_CB_ROOT"]) if "MHGU_LANCE_CB_ROOT" in os.environ else (
    WORKSPACE / "03_plugins/MHGU-Rise-Style-Charge-Blade"
)
GU = Path("D:/MHGU/data")
RISE = WORKSPACE / "Rise-Sunbreak/RomFS"
TOOLS = WORKSPACE / "02_toolchain"
TEST = os.environ.get("LANCE_TEST") == "1"
OUTPUT = WORKSPACE / ("04_build/lance_lab/mods/lance" if TEST else "04_build/曙光长枪/P13/曙光长枪")
SOURCE = Path(__file__).resolve().parent
SUPPORT = CB / "01_plugins/native_mod_menu"
GAME_CODE = WORKSPACE / "01_reference/01_code/recomp-src/tools"
REASY = TOOLS / "cb-v010/.tools/reasy-8c35b7c/source"

sys.path[:0] = list(map(str, [
    CB / "06_tools", CB / "01_plugins/hbg_mobile_repair/hbg_mobile_shot",
    SUPPORT, GAME_CODE, REASY, TOOLS / "pylibs",
]))

from arc_pack import parse, write
from build_animation_bank import convert, gu_lmt
from build_runtime_bank import encode_bank
from file_handlers.pak.reader import CachedPakReader
from nro import convert as to_nro
from nso import Nso
from rise_motion import MotionList, qmul, qnorm, qrotate
from file_handlers.motion.mhr.attachments import weapon_hold_properties
from file_handlers.motion.mhr.codec import MHR_MOTION_FORMAT_CODEC

# GU LMT slot -> Sunbreak MOT100 ID. The action dispatcher and its
# descriptor tables in uPlayerQuest03 establish the GU carrier IDs.
MOTIONS = {
    1: 1, 2: 2, 3: 3,  # idle, draw, sheathe
    4: 23, 5: 430, 6: 431, 7: 432,  # raise, hold and lower shield
    12: 11, 13: 12, 14: 13, 18: 302,
    101: 115, 102: 116, 103: 120, 104: 123,  # charge and recovery
    105: 101, 106: 102, 107: 103,
    112: 121, 116: 113, 117: 441, 118: 114,
    121: 106, 122: 305, 123: 308, 124: 309, 125: 426, 126: 306, 127: 307,
    130: 301, 148: 300, 149: 131, 150: 130, 152: 128,
    155: 427, 156: 135, 157: 132,
    180: 156, 181: 157, 182: 158,  # insta-block and cross sweep
    211: 420, 212: 421, 221: 404, 222: 410, 231: 300, 233: 130,
}

RISE_LMT = "natives/NSW/player/mot/plw_Lance_100.motlist.528"
NATIVE_MEMBER = r"player\mot\w03\w03"
PREVIEW_MEMBER = r"player\mot\w03\w03_rise_preview"

# These are played from the mod's own action handlers. Keep their authored
# frame count and trajectory instead of stretching them to a GU action.
SPIRAL_SECOND_LUNGE = 36
WALK_TURNS = {
    "WALK_RIGHT": 18, "WALK_BACK_RIGHT": 19, "WALK_LEFT": 20, "WALK_BACK_LEFT": 21,
}
GROUND = {
    "RUN_DOUBLE": (122, False),
    "PULL_LEFT": (174, False), "PULL_RIGHT": (173, False), "PULL_BACK": (175, False),
    "PULL_LATE": (176, False), "PULL_LATE_BACK": (177, False),
    "POWER_LEFT": (110, False), "POWER_RIGHT": (111, False),
    "RUN_GUARD": (124, False), "TURN_SWEEP": (123, False), "TURN_END": (103, False),
    "LAND_THRUST": (131, False), "LAND_END": (121, False),
    "POKE_HOLD": (431, True), "POKE_LOWER": (432, False),
    "RUN_LEFT": (117, False), "RUN_RIGHT": (118, False), "RUN_TURN": (119, False),
    **{name: (motion, False) for name, motion in WALK_TURNS.items()},
    "WALK_START": (22, False), "WALK_LOOP": (23, True), "WALK_STOP": (24, False),
    "ANCHOR": (159, False), "ANCHOR_HOLD": (160, False),
    "ANCHOR_MISS": (161, False), "ANCHOR_THRUST": (162, False),
    "SPIRAL": (169, False), "SPIRAL_SECOND": (172, False),
    "SKY_START": (181, False), "SKY_UP": (182, False),
    "SKY_DOWN": (183, False), "SKY_LAND": (185, False),
    "JUST": (156, False),
    "MID": (101, False), "HIGH": (102, False), "GUARD_POKE": (113, False),
    "DASH_F": (441, False), "DASH_L": (442, False),
    "DASH_R": (443, False), "DASH_B": (444, False),
    "LEAP": (112, False), "BASH": (114, False), "TACKLE": (180, False),
    "CHARGE": (148, False), "SWEEP_CHARGE": (149, False),
    "LEAP_MID": (310, False), "LEAP_HIGH": (311, False),
    "SWEEP_MID": (303, False), "SWEEP_HIGH": (304, False),
    "COUNTER": (104, False), "COUNTER_THRUST": (106, False),
    "POWER_START": (107, False), "POWER_LOOP": (108, True), "POWER_END": (109, False),
    "JUST_HIT": (157, False), "CROSS": (158, False),
    "SHIELD_RUN": (151, False), "SHIELD_STOP": (153, False),
    "SHIELD_THRUST": (154, False), "SHIELD_BASH": (155, False),
    "HOP_F": (10, False), "HOP_L": (11, False), "HOP_R": (12, False),
    "HOP_B": (13, False), "HOP_LONG": (129, False),
}



def split_walk_turn(clip, source, motion):
    curve = source.curves(motion, {"Root"})["Root", 1]
    angles = []
    for frame in range(clip["frames"]):
        x, _, z = qrotate(curve.sample(frame), (0., 0., 1.))
        angle = atan2(x, z)
        if angles:
            angle += round((angles[-1] - angle) / tau) * tau
        angles.append(angle)
    rotations = [(0., sin(angle / 2), 0., cos(angle / 2)) for angle in angles]
    inverse = [(0., -y, 0., w) for _, y, _, w in rotations]
    pelvis_rotation, pelvis_position = clip["tracks"][1:3]
    pelvis_rotation["values"] = [qnorm(qmul(q, p)) for q, p in
                                 zip(inverse, pelvis_rotation["values"], strict=True)]
    pelvis_position["values"] = [(*qrotate(q, p[:3]), 1.) for q, p in
                                 zip(inverse, pelvis_position["values"], strict=True)]
    clip["tracks"].insert(0, dict(bone=255, usage=3, values=rotations))
    return [round(angle * 65536 / tau) for angle in angles]


def append_ground(bank, source):
    stock = gu_lmt.anims(bank)
    # Reserve 0..23. Keep legacy ground IDs stable at the top of the directory.
    extra = sorted(set(source.motions) - {mid for mid, _ in GROUND.values()})
    actions = {**{f"MOT_{mid}": (mid, None) for mid in extra}, **GROUND}
    available = [slot for slot in range(24, 256) if not stock[slot]]
    slots = available[-len(actions):]
    if len(slots) != len(actions):
        raise ValueError("Insufficient slots for the new ground motions")

    clips, samples = [], []
    header = [f"    {name} = {value}," for name, value in (
        ("SPIRAL_SECOND_LUNGE", SPIRAL_SECOND_LUNGE),
    )]
    sky_height = 0.0
    for i, (name, (donor, loop)) in enumerate(actions.items()):
        clip = convert(source, donor, fps=60)
        if len(clip["tracks"]) != 21:
            raise ValueError(f"Incomplete body tracks in {donor}")
        if loop is None:
            loop = clip["loop"]
        trajectory = clip["tracks"][0]["values"]
        origin = trajectory[0]
        vertical = 0.0
        if name == "SKY_UP":
            vertical = 1.0
            sky_height = trajectory[-1][1] - origin[1]
        elif name == "SKY_DOWN":
            vertical = sky_height / (origin[1] - trajectory[-1][1])
        if vertical:
            values = [round((y-origin[1])*vertical) for _, y, _, _ in trajectory]
            samples.append("static const int16_t " + name.lower() + "_height[] = {" +
                           ", ".join(map(str, values)) + "};")
        if name in GROUND:
            clip["tracks"][0]["values"] = [(x-origin[0], 0., z-origin[2], 1.)
                                         for x, _, z, _ in trajectory]
        if name in WALK_TURNS:
            values = split_walk_turn(clip, source, donor)
            samples.append(f"static const int32_t {name.lower()}_yaw[] = {{" +
                           ", ".join(map(str, values)) + "};")
        clip.update(index=i, native_index=107, loop_in_engine=loop)
        clips.append(clip)
        header += [f"    M_{name} = {slots[i]}, F_{name} = {clip['frames'] - 1},"]

    encoded = bytearray(encode_bank(bank, clips))
    for at, clip in zip(gu_lmt.anims(encoded), clips, strict=True):
        root = next(track["values"][-1] for track in clip["tracks"] if track["usage"] == 4)
        struct.pack_into("<II4f", encoded, at + 8, clip["frames"],
                         0 if clip["loop_in_engine"] else 0xffffffff, *root[:3], 0.)
        event = struct.unpack_from("<I", encoded, at + 52)[0]
        if not event:
            raise ValueError("Stock carrier lacks event groups")
        # GU always addresses four event groups at bind time. Leave a real
        # table with empty lists so the native hit events cannot double-fire.
        encoded[event:event + gu_lmt.GROUP * gu_lmt.GROUPS] = bytes(gu_lmt.GROUP * gu_lmt.GROUPS)
    result = gu_lmt.splice(bank, encoded, list(enumerate(slots)))

    after = gu_lmt.anims(result)
    for slot, before in enumerate(stock):
        if slot in slots:
            gu_lmt.blocks(result, after[slot])
        elif after[slot] != before:
            raise ValueError(f"Native animation index changed at {slot}")
    directory_end = 8 + len(stock) * 4
    if result[directory_end:len(bank)] != bank[directory_end:]:
        raise ValueError("Adding ground motions changed the existing animation data")

    result = bytearray(result)
    mapping = {slot: donor for slot,(donor,_) in zip(slots,actions.values(),strict=True)}
    by_mid = {mid: slot for slot,mid in mapping.items()}
    if set(by_mid) != set(source.motions):
        raise ValueError("Missing source motion")
    for slot,h in zip(slots,gu_lmt.anims(encoded),strict=True):
        if gu_lmt._view(result,after[slot]) != gu_lmt._view(encoded,h):
            raise ValueError(f"Splice mismatch at {slot}")
    # Native dispatch needs its event groups, but no native body or root tracks.
    # GU relocates every table in place. Two headers cannot share a track table.
    for slot in MOTIONS:
        struct.pack_into("<I", result, 8+4*slot, 0)
    result = bytearray(gu_lmt.splice(result, result, [(by_mid[mid], slot) for slot,mid in MOTIONS.items()]))
    for slot,mid in MOTIONS.items():
        src = after[by_mid[mid]]
        ptr = gu_lmt.anims(result)[slot]
        # Never transplant timed GU events onto a different length or loop.
        if bank[stock[slot]+8:stock[slot]+16] != result[ptr+8:ptr+16]:
            raise ValueError(f"Carrier timing mismatch {slot} -> {mid}")
        assert result[ptr:ptr+4] != result[src:src+4]
        result[ptr+52:ptr+56] = bank[stock[slot]+52:stock[slot]+56]
        assert gu_lmt._view(result,ptr)[1:64] == gu_lmt._view(result,src)[1:64]
    print(f"{len(slots)} source clips, {len(MOTIONS)} native carriers verified")
    return result, "\n".join(["enum {", *header, "};", *samples, ""]), mapping



def write_mount_data(output, source, slots, bank):
    hands = ("L_Weapon_00", "R_Weapon_00")
    document = MHR_MOTION_FORMAT_CODEC.parse(source.data, label=RISE_LMT)
    holds = {slot.motion_id: weapon_hold_properties(slot.payload.value)
             for slot in document.slots if slot.payload}
    motions = dict(MOTIONS)
    motions.update(slots)
    headers = gu_lmt.anims(bank)
    poses, frames, clips = {}, [], []
    for slot, donor in motions.items():
        bones = source.skeleton(donor)
        grips = []
        for hand, side, grip, parent in zip(hands, ("left", "right"), (2, 3),
                                           ("L_Arm_03", "R_Arm_03"), strict=True):
            socket = next(node for node in bones if node["name"] == hand)
            if bones[socket["parent"]]["name"] != parent:
                raise ValueError(f"Unexpected Lance wrist: {donor} {hand}")
            keys = holds[donor][side].keys
            if not keys or keys[0].frame != 0 or any(key.value not in (1,grip) for key in keys):
                raise ValueError(f"Lance changed its grip in motion {donor}")

            grips.append(keys)
        curves = source.curves(donor, set(hands))
        source_end = source.motions[donor]["frames"]
        end = struct.unpack_from("<I", bank, headers[slot] + 8)[0] - 1
        clips.append(f"    [{slot}] = {{{len(frames)}, {end}}},")
        for frame in range(end + 1):
            time = frame * source_end / end
            indices = []
            for hand, keys in zip(hands, grips, strict=True):
                if next(k.value for k in reversed(keys) if k.frame <= time) == 1:
                    indices.append(65535)  # this part is no longer wrist-bound
                    continue
                position = curves[hand, 0].sample(time)
                rotation = qnorm(curves[hand, 1].sample(time))
                pose = tuple(round(p * 100, 6) for p in position) + tuple(round(v, 8) for v in rotation)
                indices.append(poses.setdefault(pose, len(poses)))
            frames.append("    {%d, %d}," % tuple(indices))
    if max(len(poses), len(frames)) > 65535:
        raise ValueError("Lance mount sample index exceeds 16 bits")

    def floats(values):
        return ", ".join(f"{value:.8f}f" for value in values)

    data = ["/* Lance wrist socket samples from plw_Lance_100. */",
            "static const struct MountPose mount_poses[] = {"]
    data.extend(f"    {{{{{floats(p[:3])}}}, {{{floats(p[3:])}}}}}," for p in poses)
    data += ["};", "static const uint16_t mount_frames[][2] = {", *frames, "};",
             "static const struct MountClip mount_clips[256] = {", *clips, "};", ""]
    output.write_text("\n".join(data), encoding="ascii")
    print(f"{len(motions)} Lance clips have matching grip samples ({len(frames)} frames)")



def main():
    native = Nso(GU / "exefs/main")
    expected = {
        0x548B7C: (0xE92D4FF0, 0xE24DD014),
        0x5490FC: (0xE92D4FF0, 0xE24DD004),
        0x6394B8: (0xE92D48F0, 0xE24DD008),
        0x62FB78: (0xE92D4FF0, 0xE24DD004),
        0x633450: (0xE92D4FF0, 0xE24DD014),
        0x957400: (0xE92D48F0, 0xE1A04002),
        0x887648: (0xE1A01000, 0xE59F0008),
        0x887660: (0xE1A01000, 0xE59F0010),
        0x2B7240: (0xE92D41F0, 0xE24DD010),
        0x2E5810: (0xE302150A, 0xE19010B1),
        0x2C8110: (0xE302150A, 0xE19010B1),
        0x17CF40: (0xE92D4FF0, 0xE28DB01C),
        0x17EA00: (0xE92D4FF0, 0xE28DB01C),
        0x16DE70: (0xE92D4FF0, 0xE28DB01C),
        0x170968: (0xE92D41F0, 0xE24DD010),
        0x1780A4: (0xE59011FC, 0xE1A00006),
        0x1780AC: (0xE12FFF31, 0xE1A05000),
        0x282FD8: (0xE92D48F0, 0xE1A05000),
        0x2A3E50: (0xE92D4830, 0xED2D8B02),
        0x2A063C: (0xE92D4070, 0xE24DD008),
        0x2A26C8: (0xE92D4010, 0xE1A04000),
        0x2F2BA0: (0xE92D41F0, 0xE1A04000),
        0x3078B8: (0xE92D4BF0, 0xE28DB018),
        0x2A6844: (0xE92D48F0, 0xE1A04000),
        0x2A8B34: (0xE92D4830, 0xE1A04000),
    }
    for address, words in expected.items():
        if tuple(native.u32(address + 4 * i) for i in range(2)) != words:
            raise ValueError(f"Unsupported GU code at {address:#x}")

    relative = {offset: addend for offset, kind, _, addend in native.relocs if kind == 23}
    callbacks = {0x198: 0x117E134, 0x1FC: 0x26893C, 0x200: 0x117E2E8,
                 0x2F8: 0x2AB670, 0x31C: 0x2E5810, 0x320: 0x2B8178,
                 0x328: 0x2C4EEC, 0x33C: 0x2C8110, 0x584: 0x2F4A24, 0x588: 0x2F4A2C, 0x590: 0x117DC84,
                 0x630: 0x2A8B34}
    for offset, expected in callbacks.items():
        address = 0x174B4F0 + offset
        if relative.get(address, native.u32(address)) != expected:
            raise ValueError(f"Unsupported Lance vtable entry {offset:#x}")

    version, entries = parse(GU / "romfs/nativeNX/arc/player/quest/w03.arc")
    [member] = [entry for entry in entries if entry["name"] == NATIVE_MEMBER]
    original = zlib.decompress(member["blob"])
    reader = CachedPakReader.from_paks((str(p) for p in sorted(RISE.glob("*.pak"))), game="MHRise")
    reader.prepare([RISE_LMT])
    source = MotionList(reader.get_file(RISE_LMT).getvalue())
    motions, ground_header, ground_slots = append_ground(original, source)

    output_arc = OUTPUT / "romfs/nativeNX/arc/forge/rise_lance_preview.arc"
    output_arc.parent.mkdir(parents=True, exist_ok=True)
    write(output_arc, version, [dict(member, name=PREVIEW_MEMBER,
                                     blob=zlib.compress(motions, 9), dsize=len(motions))])
    _, [built_arc] = parse(output_arc)
    if built_arc["name"] != PREVIEW_MEMBER or zlib.decompress(built_arc["blob"]) != motions:
        raise ValueError("The preview archive failed its round trip")

    with tempfile.TemporaryDirectory(prefix="rise-lance-") as directory:
        elf = Path(directory) / "rise_lance_preview.elf"
        (Path(directory) / "ground_motion_ids.h").write_text(ground_header, encoding="ascii")
        write_mount_data(Path(directory) / "weapon_mount_data.h", source, ground_slots, motions)
        cc = TOOLS / "arm-none-eabi-gcc/bin/arm-none-eabi-gcc.exe"
        support = SUPPORT / "src"
        subprocess.run([
            str(cc), *(["-DLANCE_TEST"] if TEST else []), "-std=c11", "-mcpu=cortex-a57", "-marm", "-mfpu=neon",
            "-mfloat-abi=softfp", "-O2", "-fPIC", "-ffreestanding", "-fno-math-errno", "-fno-builtin",
            "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
            "-fvisibility=hidden", "-nostdlib", "-shared", "-Wall", "-Wextra", "-Werror",
            "-I", directory, str(SOURCE / "style.c"), str(support / "nro_start.S"),
            "-Wl,-T," + str(support / "nro.ld"), "-Wl,--hash-style=both",
            "-Wl,--version-script=" + str(CB / "01_plugins/rise_charge_blade/exports.map"),
            "-Wl,--build-id=none", "-Wl,-z,noexecstack", "-Wl,-init,init,-fini,fini", "-o", str(elf),
        ], check=True)
        plugin = OUTPUT / "romfs/nativeNX/plugins/rise_lance_preview.nro"
        plugin.parent.mkdir(parents=True, exist_ok=True)
        plugin.write_bytes(to_nro(elf.read_bytes()))
    subprocess.run([sys.executable, "-B", str(CB / "06_tools/check_relocations.py"),
                    str(plugin)], check=True)


if __name__ == "__main__":
    main()

