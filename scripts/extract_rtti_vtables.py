#!/usr/bin/env python3
"""
Itanium/ARM EABI C++ RTTI + Vtable Extractor for Fire Emblem: Awakening (CTR-P-AFEE).

Follows:
  typeinfo name string (in .rodata)
    <- type_info struct [ti + 4]
      <- vtable header [vt + 4]
        -> virtual method pointers [vt + 8, vt + 12, ...] (exact .text functions!)

Also demangles GCC/ARMCC _GLOBAL__N__XX_<Filename>_cpp_... names into clean
(source_file, class_name) pairs and maps every method to its 3dsrecomp codeNNN.c TU.
"""
import json
import re
import struct
import subprocess
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CODE_BIN = ROOT / "extracted" / "exefs" / "code.bin"
MANIFEST = ROOT / "work" / "rom_manifest.json"
FUNC_INDEX = ROOT / "work" / "recomp_function_index.json"
OUT_JSON = ROOT / "work" / "rtti_vtables.json"

ASCII_RE = re.compile(rb"[\x20-\x7e]{3,}")
ANON_FILE_RE = re.compile(r"_GLOBAL__N__\d+_([A-Za-z0-9_]+?)_(cpp|c|h)_[0-9a-fA-F]+")


def demangle_batch(names: list[str]) -> list[str]:
    if not names:
        return []
    # c++filt expects `_ZTS` or `_Z` prefix for type names, or `-t` flag
    proc = subprocess.run(
        ["c++filt", "-t"],
        input="\n".join(names) + "\n",
        text=True,
        capture_output=True,
        check=True,
    )
    out = proc.stdout.splitlines()
    return out if len(out) == len(names) else names


def main():
    manifest = json.loads(MANIFEST.read_text())
    func_to_tu: dict[str, str] = json.loads(FUNC_INDEX.read_text())
    code = CODE_BIN.read_bytes()

    ex = manifest["exheader"]
    text_addr = ex["text"]["addr"]
    text_alloc = ex["text"]["pages"] * 0x1000
    ro_addr = ex["rodata"]["addr"]
    ro_alloc = ex["rodata"]["pages"] * 0x1000
    data_addr = ex["data"]["addr"]
    data_alloc = ex["data"]["pages"] * 0x1000

    addr_to_func: dict[int, str] = {}
    for sym in func_to_tu:
        addr_to_func[int(sym.split("_")[1], 16)] = sym

    # Collect strings in .rodata
    ro_blob = code[text_alloc : text_alloc + ro_alloc]
    ro_strings: dict[int, str] = {}
    for m in ASCII_RE.finditer(ro_blob):
        ro_strings[ro_addr + m.start()] = m.group(0).decode("ascii", errors="ignore")

    # Identify mangled RTTI type names (start with N<digits> or <digits><alpha> or P...)
    rtti_name_re = re.compile(r"^(N[0-9]+[A-Za-z_].*E|[0-9]{1,2}[A-Za-z_][A-Za-z0-9_]+)$")
    rtti_names: dict[int, str] = {
        addr: s for addr, s in ro_strings.items() if rtti_name_re.match(s)
    }

    # Build word index over .rodata and .data to follow pointers quickly
    ptr_refs: dict[int, list[int]] = defaultdict(list)
    sections = [
        (ro_addr, text_alloc, ro_alloc),
        (data_addr, text_alloc + ro_alloc, data_alloc),
    ]
    for base, off, sz in sections:
        for rel in range(0, sz, 4):
            w = struct.unpack_from("<I", code, off + rel)[0]
            if ro_addr <= w < data_addr + data_alloc:
                ptr_refs[w].append(base + rel)

    def read_u32(vaddr: int) -> int | None:
        if ro_addr <= vaddr < ro_addr + ro_alloc:
            off = text_alloc + (vaddr - ro_addr)
        elif data_addr <= vaddr < data_addr + data_alloc:
            off = text_alloc + ro_alloc + (vaddr - data_addr)
        else:
            return None
        if off + 4 > len(code):
            return None
        return struct.unpack_from("<I", code, off)[0]

    # Step 1: typeinfo name -> type_info struct (name pointer lives at ti + 4)
    # Step 2: type_info struct -> vtable (ti pointer lives at vtable_slot0 - 4)
    classes = []
    mangled_list = []

    for str_addr, mangled in sorted(rtti_names.items()):
        ti_candidates = []
        for ref in ptr_refs.get(str_addr, []):
            ti_addr = ref - 4
            # Check if ti_addr is itself referenced (by a vtable or derived type_info)
            vt_refs = ptr_refs.get(ti_addr, [])
            if vt_refs:
                ti_candidates.append((ti_addr, vt_refs))

        if not ti_candidates:
            continue

        vtables = []
        for ti_addr, vt_refs in ti_candidates:
            for ref in vt_refs:
                # In a vtable, [ref - 4] is offset-to-top (usually 0 or small negative int),
                # [ref] is ti_addr, and [ref + 4, ref + 8, ...] are virtual function pointers.
                slot_start = ref + 4
                methods = []
                cur = slot_start
                for _ in range(64):
                    fn_ptr = read_u32(cur)
                    if fn_ptr is None:
                        break
                    fn_even = fn_ptr & ~1
                    if fn_even in addr_to_func:
                        sym = addr_to_func[fn_even]
                        methods.append({
                            "slot": len(methods),
                            "addr": f"0x{fn_even:08X}",
                            "func": sym,
                            "tu": func_to_tu[sym],
                        })
                        cur += 4
                    elif fn_ptr == 0:
                        # pure virtual or null slot; check if next is a func
                        nxt = read_u32(cur + 4)
                        if nxt is not None and (nxt & ~1) in addr_to_func:
                            methods.append({"slot": len(methods), "addr": "0x00000000", "func": "__pure_virtual", "tu": ""})
                            cur += 4
                        else:
                            break
                    else:
                        break
                if methods:
                    vtables.append({
                        "vtable_addr": f"0x{slot_start:08X}",
                        "typeinfo_addr": f"0x{ti_addr:08X}",
                        "method_count": len(methods),
                        "methods": methods,
                    })

        m_file = ANON_FILE_RE.search(mangled)
        src_file = f"{m_file.group(1)}.{m_file.group(2)}" if m_file else ""
        classes.append({
            "mangled": mangled,
            "source_file": src_file,
            "str_addr": f"0x{str_addr:08X}",
            "vtables": vtables,
        })
        mangled_list.append(mangled)

    demangled = demangle_batch(mangled_list)
    by_source: dict[str, list[dict]] = defaultdict(list)
    with_vtable = 0
    for cls, dm in zip(classes, demangled):
        cls["demangled"] = dm
        if cls["vtables"]:
            with_vtable += 1
        key = cls["source_file"] or "<named_namespace>"
        by_source[key].append({
            "demangled": dm,
            "mangled": cls["mangled"],
            "vtable_count": len(cls["vtables"]),
            "vtables": cls["vtables"],
        })

    out = {
        "total_classes": len(classes),
        "classes_with_vtables": with_vtable,
        "unique_source_files": sorted(k for k in by_source if k != "<named_namespace>"),
        "by_source_file": dict(sorted(by_source.items())),
    }
    OUT_JSON.write_text(json.dumps(out, indent=2) + "\n")
    print(f"Extracted {len(classes)} RTTI classes ({with_vtable} with resolved vtables!) across {len(out['unique_source_files'])} original .cpp files")
    print("Original .cpp files discovered:")
    for sf in out["unique_source_files"]:
        cnt = len(by_source[sf])
        print(f"  {sf} ({cnt} classes)")


if __name__ == "__main__":
    main()
