"""构建「任务快速出发」：ARM32 softfp NRO，供 MHGURecomp 的 Forge 加载。

工具链：本机 arm-none-eabi-gcc 14.2.1 + pyelftools + elf2nro。
输出：build/quest_depart.nro，附 build/build_report.json。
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

NRO_NAME = "quest_depart.nro"

ALLOWED_IMPORTS = {
    # Forge 核心
    "forge_log",
    "forge_hook_create",
    "forge_mem_getMainTextAddr",
    # Forge 输入：键盘 / 手柄 / 按键录制
    "forge_input_isKeyPressed",
    "forge_input_isPressed",
    "forge_input_isDown",
    "forge_input_isKeyDown",
    "forge_input_getKeyPressed",
    # ImGui 面板与对话框
    "igCheckbox",
    "igButton",
    "igCollapsingHeader_TreeNodeFlags",
    "igText",
    "igTextDisabled",
    "igSeparator",
    # 对话框：只用前景 drawlist，不创建窗口、不推任何样式
    "igGetMainViewport",
    "igGetForegroundDrawList_Nil",
    "igCalcTextSize",
    "igGetFont",
    "igGetFontSize",
    # ImDrawList
    "ImDrawList_AddRect",
    "ImDrawList_AddRectFilled",
    "ImDrawList_AddLine",
    "ImDrawList_AddText_FontPtr",
    # ImFile（设置走宿主 stdio）
    "igImFileOpen",
    "igImFileClose",
    "igImFileRead",
    "igImFileWrite",
}
EXPECTED_EXPORTS = {
    "init", "fini", "forge_onLoad", "forge_onInit",
    "forge_onUpdate", "forge_onImGuiRender", "forge_onImGuiFreeRender",
}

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
    elf = out / "quest_depart.elf"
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
        "target": "MHGU 1.4.0 / MHGURecomp / Forge >= 1.5.1",
        "hook": "main+0x6BD0FC (town area mode 1 update)",
        "what_it_does": "sets sQuestSelector flags bit3 (depart) when a quest is ordered",
        "dialog": "pure ImDrawList self-drawn, no art assets; confirm = bound trigger key, cancel = B",
        "abi": "ARM32 softfp (aapcs), ARM mode only",
        "compiler": subprocess.check_output([cc, "--version"], text=True).splitlines()[0],
        "imports": imports,
        "exports": exports,
        "relocations": len(rel),
        "text_relocations": 0,
        "nro_bytes": nro.stat().st_size,
        "settings_path": "quest_depart.ini (host stdio via ImFile, not nn::fs)",
        "settings_keys": ["enabled", "confirm", "diag", "key_scan", "key_pad"],
        "game_tested": False,
    }
    (out / "build_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
