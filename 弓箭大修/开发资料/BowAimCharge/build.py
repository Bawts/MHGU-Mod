"""构建弓箭瞄准与升蓄 NRO，并检查 Forge ABI 与可写段重定位。"""
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parent
WORKSPACE = ROOT.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(WORKSPACE / "02_toolchain" / "pylibs"))

from elftools.elf.elffile import ELFFile            # noqa: E402
from elftools.elf.relocation import RelocationSection  # noqa: E402
from elf2nro import convert                        # noqa: E402

NRO_NAME = "bow_aim_charge.nro"

# 允许的导入：只列真正用到的。多一个少一个都会在下面断言失败。
ALLOWED_IMPORTS = {
    "forge_log",
    "forge_hook_create",
    "forge_mem_getMainTextAddr",
    "igCheckbox",
    "igCollapsingHeader_TreeNodeFlags",
    "igText",
    "igImFileOpen",
    "igImFileClose",
    "igImFileRead",
    "igImFileWrite",
}

EXPECTED_EXPORTS = {
    "init", "fini", "forge_onLoad", "forge_onInit",
    "forge_onUpdate", "forge_onImGuiRender",
}

RETICLE_IMPORTS = {
    "igGetMainViewport", "igGetForegroundDrawList_Nil",
    "igSliderInt", "igColorEdit3", "igButton",
    "igIndent", "igUnindent", "igBeginDisabled", "igEndDisabled",
    "ImDrawList_PathArcTo", "ImDrawList_PathStroke", "ImDrawList_AddCircleFilled",
}

# 明确禁止：任何会导致本机 2002-6454 abort 的写盘路径
FORBIDDEN_IMPORT_PREFIXES = ("_ZN2nn2fs", "forge_fs_")


def find_cc() -> str:
    env = os.environ.get("ARM_CC")
    if env and Path(env).exists():
        return env
    pat = WORKSPACE / "02_toolchain" / "arm-none-eabi-gcc" / "bin" / "arm-none-eabi-gcc.exe"
    if pat.exists():
        return str(pat)
    hit = shutil.which("arm-none-eabi-gcc")
    if hit:
        return hit
    raise SystemExit("arm-none-eabi-gcc not found; set ARM_CC")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", type=Path, default=WORKSPACE / "04_build" / "BowAimCharge" / "build")
    parser.add_argument("--adept-slide", action="store_true", help="build the Adept slide candidate")
    parser.add_argument("--slide-poses", type=Path, help="use a generated slide_poses.h from a baseline archive")
    args = parser.parse_args()
    if args.slide_poses and not args.adept_slide:
        parser.error("--slide-poses requires --adept-slide")
    expected_imports = ALLOWED_IMPORTS | RETICLE_IMPORTS
    expected_exports = EXPECTED_EXPORTS | {"forge_onImGuiFreeRender"}

    cc = find_cc()
    out = args.out_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    elf = out / "bow_aim_charge.elf"
    nro = out / NRO_NAME

    cmd = [
        cc,
        "-std=c11",
        "-mcpu=cortex-a57", "-marm", "-mfpu=neon", "-mfloat-abi=softfp",
        "-O2", "-g",
        "-fPIC", "-ffreestanding", "-fno-builtin",
        "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
        "-fvisibility=hidden", "-nostdlib", "-shared",
        "-Wall", "-Wextra", "-Werror",
        "-ffile-prefix-map=" + str(ROOT) + "=.",
        str(ROOT / "src" / "plugin.c"),
        str(ROOT / "src" / "start.S"),
        "-Wl,-T," + str(ROOT / "src" / "switch32.ld"),
        "-Wl,--hash-style=both",
        "-Wl,--version-script=" + str(ROOT / "src" / "exports.map"),
        "-Wl,--build-id=none",
        "-Wl,-z,noexecstack",
        "-Wl,-init,init,-fini,fini",
        "-o", str(elf),
    ]
    with TemporaryDirectory(prefix="bow-aim-charge-") as generated:
        if args.adept_slide:
            poses = Path(generated) / "slide_poses.h"
            if args.slide_poses:
                shutil.copyfile(args.slide_poses, poses)
            else:
                from slide_motion import build_header
                build_header(poses)
            cmd[1:1] = ["-DBOWAC_SLIDE=1", "-I", generated]
        subprocess.run(cmd, check=True)

    with elf.open("rb") as f:
        e = ELFFile(f)
        segs = [s for s in e.iter_segments() if s.header.p_type == "PT_LOAD"]
        assert len(segs) == 3, [s.header.p_type for s in segs]
        assert [s.header.p_flags for s in segs] == [5, 4, 6], [s.header.p_flags for s in segs]

        # MHGURecomp 的解释器只跑 ARM：Thumb 函数会崩
        thumb = []
        for s in e.get_section_by_name(".symtab").iter_symbols():
            sec = s.entry.st_shndx
            if (s.entry.st_info.type == "STT_FUNC" and isinstance(sec, int) and sec > 0
                    and e.get_section(sec).header.sh_flags & 4):
                if int(s.entry.st_value) & 1:
                    thumb.append(s.name)
        assert not thumb, ("Thumb functions unsupported", thumb)

        syms = list(e.get_section_by_name(".dynsym").iter_symbols())
        imports = sorted(s.name for s in syms if s.name and s.entry.st_shndx == "SHN_UNDEF")
        exports = sorted(s.name for s in syms if s.name and s.entry.st_shndx != "SHN_UNDEF")
        assert set(imports) == expected_imports, (
            "unexpected imports: " + repr(sorted(set(imports) - expected_imports))
            + " missing: " + repr(sorted(expected_imports - set(imports))))
        assert set(exports) == expected_exports, exports
        for name in imports:
            assert not name.startswith(FORBIDDEN_IMPORT_PREFIXES), (
                "forbidden write path imported: " + name)

        # 重定位只允许出现在可写段
        rel = []
        rw = segs[2].header
        for s in e.iter_sections():
            if isinstance(s, RelocationSection):
                for r in s.iter_relocations():
                    a = int(r.entry.r_offset)
                    k = int(r.entry.r_info_type)
                    assert k in (2, 21, 22, 23), (a, k)
                    assert rw.p_vaddr <= a < rw.p_vaddr + rw.p_memsz, (a, k)
                    rel.append([a, k])

        flags = int(e.header.e_flags)
        assert not flags & 0x400, "unexpected hard-float ABI"

        dyn = e.get_section_by_name(".dynamic")
        tags = {}
        for t in dyn.iter_tags():
            key = int(t.entry.d_tag) if isinstance(t.entry.d_tag, int) else t.entry.d_tag
            tags[key] = t.entry.d_val
        assert tags.get("DT_INIT") == tags.get("DT_FINI") and tags.get("DT_INIT", 0) != 0
        assert not any(tags.get(x, 0) for x in ("DT_FINI_ARRAY", "DT_INIT_ARRAY", "DT_TEXTREL"))

    nro.write_bytes(convert(elf.read_bytes()))

    report = {
        "target": "MHGU 1.4.0 / MHGURecomp 0.21.1 / Forge 2.0.0",
        "adept_slide": args.adept_slide,
        "abi": "ARM32 softfp (aapcs), ARM mode only",
        "compiler": subprocess.check_output([cc, "--version"], text=True).splitlines()[0],
        "imports": imports,
        "exports": exports,
        "relocations": len(rel),
        "text_relocations": 0,
        "nro_bytes": nro.stat().st_size,
        "game_tested": False,
    }
    (out / "build_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
