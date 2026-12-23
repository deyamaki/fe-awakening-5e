#!/usr/bin/env python3
"""
Build an ARM32 ELF (work/fe_awakening.elf) from extracted code.bin + exheader.bin
and attach function symbols from the 3dsrecomp cache (functions.h) so Ghidra function
names map 1:1 to f_XXXXXXXX / t_XXXXXXXX in ~/.cache/3dsrecomp/00040000000A0500/.
"""
import json
import re
import struct
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CODE_BIN = ROOT / "extracted" / "exefs" / "code.bin"
MANIFEST = ROOT / "work" / "rom_manifest.json"
RECOMP_DIR = Path(
    os.environ.get("FE5E_RECOMP_DIR", str(Path.home() / ".cache" / "3dsrecomp" / "00040000000A0500"))
).expanduser()
OUT_ELF = ROOT / "work" / "fe_awakening.elf"

FUNC_RE = re.compile(r"^void\s+([ft]_([0-9A-Fa-f]{8}))\(Context \*ctx\);")


def parse_recomp_symbols() -> list[tuple[str, int, bool]]:
    funcs_h = RECOMP_DIR / "functions.h"
    if not funcs_h.exists():
        return []
    syms = []
    for line in funcs_h.read_text().splitlines():
        m = FUNC_RE.match(line.strip())
        if m:
            name = m.group(1)
            addr = int(m.group(2), 16)
            is_thumb = name.startswith("t_")
            syms.append((name, addr, is_thumb))
    return syms


def build_elf():
    manifest = json.loads(MANIFEST.read_text())
    ex = manifest["exheader"]
    code = CODE_BIN.read_bytes()

    text_addr = ex["text"]["addr"]
    text_alloc = ex["text"]["pages"] * 0x1000
    ro_addr = ex["rodata"]["addr"]
    ro_alloc = ex["rodata"]["pages"] * 0x1000
    data_addr = ex["data"]["addr"]
    data_alloc = ex["data"]["pages"] * 0x1000
    bss_addr = data_addr + data_alloc
    bss_size = ex["bss_size"]

    assert len(code) == text_alloc + ro_alloc + data_alloc, (
        f"Unexpected code.bin size {len(code):#x} vs {text_alloc + ro_alloc + data_alloc:#x}"
    )

    text_bytes = code[:text_alloc]
    ro_bytes = code[text_alloc : text_alloc + ro_alloc]
    data_bytes = code[text_alloc + ro_alloc :]

    # Build string tables and symbol table
    shstrtab = bytearray(b"\x00")
    def add_shstr(s: str) -> int:
        off = len(shstrtab)
        shstrtab.extend(s.encode("ascii") + b"\x00")
        return off

    strtab = bytearray(b"\x00")
    def add_str(s: str) -> int:
        off = len(strtab)
        strtab.extend(s.encode("ascii") + b"\x00")
        return off

    # ELF32 Symbol table: first entry is STN_UNDEF, followed by section/global symbols
    # Section indices:
    # 0: NULL
    # 1: .text
    # 2: .rodata
    # 3: .data
    # 4: .bss
    # 5: .symtab
    # 6: .strtab
    # 7: .shstrtab
    symtab = bytearray(16)  # STN_UNDEF
    syms = parse_recomp_symbols()
    seen = set()
    for name, addr, is_thumb in syms:
        if name in seen:
            continue
        seen.add(name)
        st_name = add_str(name)
        st_value = addr | (1 if is_thumb else 0)
        st_size = 0
        st_info = (1 << 4) | 2  # STB_GLOBAL | STT_FUNC
        st_other = 0
        st_shndx = 1  # .text
        symtab.extend(struct.pack("<IIIBBH", st_name, st_value, st_size, st_info, st_other, st_shndx))

    # Layout in file:
    # 0x0000: ELF header (52 bytes)
    # 0x0034: 3 Program Headers (.text, .rodata, .data+.bss) = 3 * 32 = 96 bytes
    # 0x1000: .text
    # ...   : .rodata
    # ...   : .data
    # ...   : .symtab
    # ...   : .strtab
    # ...   : .shstrtab
    # ...   : Section Headers (8 * 40 bytes)
    ehdr_size = 52
    phnum = 3
    phentsize = 32
    shnum = 8
    shentsize = 40

    off_text = 0x1000
    off_ro = off_text + len(text_bytes)
    off_data = off_ro + len(ro_bytes)
    off_symtab = off_data + len(data_bytes)
    off_strtab = off_symtab + len(symtab)
    off_shstrtab = off_strtab + len(strtab)

    sh_names = {
        ".text": add_shstr(".text"),
        ".rodata": add_shstr(".rodata"),
        ".data": add_shstr(".data"),
        ".bss": add_shstr(".bss"),
        ".symtab": add_shstr(".symtab"),
        ".strtab": add_shstr(".strtab"),
        ".shstrtab": add_shstr(".shstrtab"),
    }

    off_shdr = (off_shstrtab + len(shstrtab) + 3) & ~3

    # ELF32 Header (ARM, little-endian, ET_EXEC, EF_ARM_EABI_VER5)
    e_ident = b"\x7fELF\x01\x01\x01\x00" + b"\x00" * 8
    ehdr = struct.pack(
        "<16sHHIIIIIHHHHHH",
        e_ident,
        2,          # ET_EXEC
        40,         # EM_ARM
        1,          # EV_CURRENT
        text_addr,  # e_entry
        ehdr_size,  # e_phoff
        off_shdr,   # e_shoff
        0x05000000, # e_flags (EF_ARM_EABI_VER5)
        ehdr_size,
        phentsize,
        phnum,
        shentsize,
        shnum,
        7,          # e_shstrndx = .shstrtab
    )

    # Program headers (PT_LOAD = 1; PF_R=4, PF_W=2, PF_X=1)
    phdrs = bytearray()
    phdrs.extend(struct.pack("<IIIIIIII", 1, off_text, text_addr, text_addr, len(text_bytes), len(text_bytes), 5, 0x1000))
    phdrs.extend(struct.pack("<IIIIIIII", 1, off_ro, ro_addr, ro_addr, len(ro_bytes), len(ro_bytes), 4, 0x1000))
    phdrs.extend(struct.pack("<IIIIIIII", 1, off_data, data_addr, data_addr, len(data_bytes), len(data_bytes) + bss_size, 6, 0x1000))

    # Section headers
    shdrs = bytearray()
    # 0: NULL
    shdrs.extend(b"\x00" * 40)
    # 1: .text (SHT_PROGBITS=1, SHF_ALLOC|SHF_EXECINSTR=6)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".text"], 1, 6, text_addr, off_text, len(text_bytes), 0, 0, 4, 0))
    # 2: .rodata (SHT_PROGBITS=1, SHF_ALLOC=2)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".rodata"], 1, 2, ro_addr, off_ro, len(ro_bytes), 0, 0, 4, 0))
    # 3: .data (SHT_PROGBITS=1, SHF_WRITE|SHF_ALLOC=3)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".data"], 1, 3, data_addr, off_data, len(data_bytes), 0, 0, 4, 0))
    # 4: .bss (SHT_NOBITS=8, SHF_WRITE|SHF_ALLOC=3)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".bss"], 8, 3, bss_addr, off_data + len(data_bytes), bss_size, 0, 0, 4, 0))
    # 5: .symtab (SHT_SYMTAB=2, link=6 (.strtab), info=1 (first non-local), entsize=16)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".symtab"], 2, 0, 0, off_symtab, len(symtab), 6, 1, 4, 16))
    # 6: .strtab (SHT_STRTAB=3)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".strtab"], 3, 0, 0, off_strtab, len(strtab), 0, 0, 1, 0))
    # 7: .shstrtab (SHT_STRTAB=3)
    shdrs.extend(struct.pack("<IIIIIIIIII", sh_names[".shstrtab"], 3, 0, 0, off_shstrtab, len(shstrtab), 0, 0, 1, 0))

    OUT_ELF.parent.mkdir(parents=True, exist_ok=True)
    with open(OUT_ELF, "wb") as f:
        f.write(ehdr)
        f.write(phdrs)
        f.write(b"\x00" * (off_text - f.tell()))
        f.write(text_bytes)
        f.write(ro_bytes)
        f.write(data_bytes)
        f.write(symtab)
        f.write(strtab)
        f.write(shstrtab)
        pad = off_shdr - f.tell()
        if pad > 0:
            f.write(b"\x00" * pad)
        f.write(shdrs)

    print(f"Built {OUT_ELF} ({OUT_ELF.stat().st_size / (1024*1024):.2f} MiB) with {len(seen)} recomp function symbols")


if __name__ == "__main__":
    build_elf()
