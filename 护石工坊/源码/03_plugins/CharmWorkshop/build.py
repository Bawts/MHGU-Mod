from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
TOOLCHAIN = ROOT.parents[1] / '02_toolchain'
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(TOOLCHAIN / 'pylibs'))

from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection
from elf2nro import convert

NRO_NAME = 'charm_workshop.nro'
ALLOWED_IMPORTS = {'forge_log', 'forge_hook_create', 'forge_mem_getMainTextAddr', 'forge_input_getStickL',
                   'forge_input_getMouse', 'forge_input_setMouseFree', 'forge_input_getKeyPressed',
                   'igGetMainViewport', 'igGetForegroundDrawList_Nil', 'ImDrawList_AddRectFilled',
                   'ImDrawList_AddCircle', 'ImDrawList_AddText_FontPtr'}
EXPECTED_EXPORTS = {
    "init", "fini", "forge_onLoad", "forge_onInit",
    "forge_onUpdate", "forge_onImGuiRender", "forge_onImGuiFreeRender",
}


def main():
    cc = str(TOOLCHAIN / 'arm-none-eabi-gcc/bin/arm-none-eabi-gcc.exe')
    out = ROOT / "build"
    out.mkdir(exist_ok=True)
    elf = out / "charm_workshop.elf"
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


    tools = ROOT.parents[1] / '01_reference/02_handoff/MHGU_RECOMP_AI_HANDOFF/workspace/06_tools'
    for check in ['nro_info.py', 'check_relocations.py']:
        subprocess.run([sys.executable, str(tools / check), str(nro)], check=True)
    print('Verified', nro)


if __name__ == '__main__':
    main()
