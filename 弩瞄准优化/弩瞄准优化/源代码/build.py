"""构建「相机距离 + 移除瞄准镜」合并版：ARM32 softfp NRO，供 MHGURecomp 的 Forge 加载。

合并来源：
  相机距离（双通道）v2.1.0  —— hook main+0x1C33C（lookAt）
  轻弩自由视角 v1.0.3        —— hook main+0x27E774（R 角色长按计时器），由面板开关「移除瞄准镜」控制

工具链：本机 arm-none-eabi-gcc 14.2.1 + pyelftools + elf2nro。
输出：build/cam_lbg_merged.nro，附 build/build_report.json。
"""
from pathlib import Path
import json
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT.parent.parent / "02_工具链" / "pylibs"))

from elftools.elf.elffile import ELFFile            # noqa: E402
from elftools.elf.relocation import RelocationSection  # noqa: E402
from elf2nro import convert                        # noqa: E402

NRO_NAME = "cam_lbg_merged.nro"

# 允许的导入：Forge 核心 + ImGui 面板五项 + ImFile 五项（设置走宿主 stdio，不用 nn::fs）
ALLOWED_IMPORTS = {
    "forge_log",
    "forge_hook_create",
    "forge_mem_getMainTextAddr",
    "igCheckbox",
    "igSliderFloat",
    "igButton",
    "igCollapsingHeader_TreeNodeFlags",
    "igBeginDisabled",
    "igEndDisabled",
    "igImFileOpen",
    "igImFileClose",
    "igImFileRead",
    "igImFileWrite",
    "forge_input_getMouseMove",
}
EXPECTED_EXPORTS = {
    "init", "fini", "forge_onLoad", "forge_onInit",
    "forge_onUpdate", "forge_onImGuiRender",
}

# 明确禁止：任何会导致本机 2002-6454 abort 的写盘路径
FORBIDDEN_IMPORT_PREFIXES = ("_ZN2nn2fs", "forge_fs_")


def find_cc() -> str:
    env = os.environ.get("ARM_CC")
    if env and Path(env).exists():
        return env
    for pat in (
        str(ROOT.parent.parent / "02_工具链" / "arm-none-eabi-gcc" / "bin" / "arm-none-eabi-gcc.exe"),
        "D:/MHGU-Mod制作区/02_工具链/arm-none-eabi-gcc/bin/arm-none-eabi-gcc.exe",
    ):
        if Path(pat).exists():
            return pat
    hit = shutil.which("arm-none-eabi-gcc")
    if hit:
        return hit
    raise SystemExit("arm-none-eabi-gcc not found; set ARM_CC")


def main() -> int:
    cc = find_cc()
    out = ROOT / "build"
    out.mkdir(exist_ok=True)
    elf = out / "cam_lbg_merged.elf"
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
        "-Wl,-init,init,-fini,fini",
        "-o", str(elf),
    ]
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
        assert set(imports) == ALLOWED_IMPORTS, (
            "unexpected imports: " + repr(sorted(set(imports) - ALLOWED_IMPORTS))
            + " missing: " + repr(sorted(ALLOWED_IMPORTS - set(imports))))
        assert set(exports) == EXPECTED_EXPORTS, exports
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
        "target": "MHGU 1.4.0 / MHGURecomp 0.20.x / Forge 2.0.0",
        "merged_from": [
            "瞄准视角调整（原 相机距离（双通道）v2.1.0，hook main+0x1C33C lookAt）",
            "移除瞄准镜（原 轻弩自由视角 v1.0.3，hook main+0x27E774 R aim timer）",
            "同时解锁射击准星（原 弩后座自由瞄准 v1.3.0，hook main+0x2A1738 作后座判据）",
        ],
        "abi": "ARM32 softfp (aapcs), ARM mode only",
        "compiler": subprocess.check_output([cc, "--version"], text=True).splitlines()[0],
        "imports": imports,
        "exports": exports,
        "relocations": len(rel),
        "text_relocations": 0,
        "nro_bytes": nro.stat().st_size,
        "settings_path": "camdistance_dual.ini (host stdio via ImFile, not nn::fs)",
        "settings_keys": ["enabled", "no_scope", "freeaim", "sync_aim", "normal_pct", "aim_pct", "aim_lat"],
        "game_tested": False,
    }
    (out / "build_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
