"""Sample the required Sunbreak potion and locomotion clips from a local dump."""
from body_tracks import convert
from pak import read_zstd_entry
from rise_motion import MotionList


def write_medicine_pose(output, sunbreak_romfs):
    common = MotionList(read_zstd_entry(sunbreak_romfs / "re_chunk_000.pak.patch_001.pak", 33641))
    item = MotionList(read_zstd_entry(sunbreak_romfs / "re_chunk_000.pak.patch_011.pak", 7420))

    # Charge Axe item.speeddown uses bank 2. The forward branch of CommonTree
    # 50:6 is Field 11, distinct from the unrestricted dash in CommonTree 50:7.
    definitions = [
        ("raise", item, 103), ("drink", item, 105), ("put_away", item, 107), ("unused", item, 176),
        ("take_start", item, 119), ("take_finish", item, 121), ("take_unused", item, 177),
        ("sprinkle", item, 129),
        ("put_trap", item, 7),
        ("idle", common, 1), ("walk", common, 29), ("run", common, 11),
        ("walk_start", common, 23), ("run_start", common, 5),
        ("walk_stop", common, 30), ("run_stop", common, 14),
        ("tired", common, 117),
        ("run_to_walk_right", common, 82), ("run_to_walk_left", common, 83),
        ("fall_start", common, 77), ("fall_loop", common, 78),
        ("land_small", common, 70), ("land_small_move", common, 71),
        ("land_medium", common, 72), ("land_medium_move", common, 73),
    ]
    lines = ["/* Generated from the local Sunbreak motion lists. */"]
    lengths = {}
    for name, bank, motion in definitions:
        clip = convert(bank, motion, fps=60)
        tracks = clip["tracks"]
        if len(tracks) != 21 or tracks[0]["usage"] != 4:
            raise ValueError("Unexpected potion pose layout")
        if name == "raise":
            ids = ", ".join(hex((t["bone"] << 16) | t["usage"]) for t in tracks[1:])
            lines += ["#ifdef RISE_ITEMS_STANDALONE",
                      f"static const unsigned drink_track_ids[] = {{{ids}}};", "#endif"]
        lengths[name] = clip["frames"] - 1
        if name in ("walk", "run", "walk_start", "run_start", "walk_stop", "run_stop",
                    "tired", "run_to_walk_right", "run_to_walk_left"):
            root = tracks[0]["values"]
            x0, _, z0, _ = root[0]
            lines.append(f"static const float drink_{name}_root[][2] = {{")
            lines.extend(f"    {{{x - x0:.7f}f,{z - z0:.7f}f}}," for x, _, z, _ in root)
            lines.append("};")
        lower = bank is common
        pose_type = "DrinkGaitPose" if lower else "DrinkPose"
        lines.append(f"static const struct {pose_type} drink_{name}_keys[] = {{")
        values = tracks[1:]
        if lower:
            values = values[:2] + values[14:]
            if name == "idle":
                values = [dict(track, values=track["values"][:1]) for track in values]
        for frame in zip(*(track["values"] for track in values), strict=True):
            groups = ["{" + ",".join(f"{value:.7f}f" for value in vector) + "}" for vector in frame]
            lines.append("    {{" + ",".join(groups) + "}},")
        lines.append("};")
    sizes = ", ".join(f"DRINK_{name.upper()}_END = {length}" for name, length in lengths.items())
    lines.append(f"enum {{ {sizes} }};")
    output.write_text("\n".join(lines) + "\n", encoding="ascii")
