#!/usr/bin/env python3
"""
Static code & RomFS indexer for Fire Emblem: Awakening (USA / CTR-P-AFEE).

Produces:
  - work/recomp_function_index.json : maps every f_XXXXXXXX/t_XXXXXXXX -> codeNNN.c
  - work/code_map_report.json       : categorized strings, RomFS layout, and ARM32
                                      literal-pool cross-references from .text -> strings
                                      for Combat, Unit/Data, Map/Movement, Turn/Phase, and UI.
"""
import bisect
import json
import os
import re
import struct
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RECOMP_DIR = Path(
    os.environ.get("FE5E_RECOMP_DIR", str(Path.home() / ".cache" / "3dsrecomp" / "00040000000A0500"))
).expanduser()
CODE_BIN = ROOT / "extracted" / "exefs" / "code.bin"
ROMFS_DIR = ROOT / "extracted" / "romfs"
MANIFEST_PATH = ROOT / "work" / "rom_manifest.json"
FUNC_INDEX_OUT = ROOT / "work" / "recomp_function_index.json"
REPORT_OUT = ROOT / "work" / "code_map_report.json"

FUNC_DEF_RE = re.compile(r"^void\s+([ft]_([0-9A-Fa-f]{8}))\(Context \*ctx\)\s*\{")
ASCII_RE = re.compile(rb"[\x20-\x7e]{4,}")

CATEGORIES = {
    "combat_battle": re.compile(
        r"(battle|attack|combat|damage|hit|avoid|crit|weapon|skill|duel|support|rng|rand|btl|arena|calc)",
        re.IGNORECASE,
    ),
    "unit_data": re.compile(
        r"(unit|person|job|class|item|gamedata|dispos|grow|stat|equip|chapter|data/|gamedata\.bin)",
        re.IGNORECASE,
    ),
    "movement_map": re.compile(
        r"(move|grid|route|path|range|terrain|map|cursor|pos|coord|tile|field|cam|camera)",
        re.IGNORECASE,
    ),
    "turn_phase": re.compile(
        r"(turn|phase|ai|think|order|sequence|seq|proc|player|enemy|ally|action|wait|endturn)",
        re.IGNORECASE,
    ),
    "ui_screens": re.compile(
        r"(ui/|layout|lyt|bclim|bclyt|screen|upper|lower|top|sub|touch|hud|menu|forecast|window|msg|m/|font|mess)",
        re.IGNORECASE,
    ),
}


def build_recomp_index() -> tuple[dict[str, str], list[int], dict[int, str]]:
    func_to_tu: dict[str, str] = {}
    addrs: list[int] = []
    addr_to_name: dict[int, str] = {}

    for c_file in sorted(RECOMP_DIR.glob("code*.c")):
        tu_name = c_file.name
        with open(c_file, "r", errors="ignore") as f:
            for line in f:
                if line.startswith("void "):
                    m = FUNC_DEF_RE.match(line)
                    if m:
                        sym = m.group(1)
                        addr = int(m.group(2), 16)
                        func_to_tu[sym] = tu_name
                        addrs.append(addr)
                        addr_to_name[addr] = sym

    addrs.sort()
    FUNC_INDEX_OUT.write_text(json.dumps(func_to_tu, indent=2) + "\n")
    print(f"Indexed {len(func_to_tu)} recompiled functions across {len(list(RECOMP_DIR.glob('code*.c')))} TUs")
    return func_to_tu, addrs, addr_to_name


def extract_strings_and_xrefs(func_addrs: list[int], addr_to_name: dict[int, str], func_to_tu: dict[str, str]) -> dict:
    manifest = json.loads(MANIFEST_PATH.read_text())
    ex = manifest["exheader"]
    code = CODE_BIN.read_bytes()

    text_addr = ex["text"]["addr"]
    text_alloc = ex["text"]["pages"] * 0x1000
    ro_addr = ex["rodata"]["addr"]
    ro_alloc = ex["rodata"]["pages"] * 0x1000
    data_addr = ex["data"]["addr"]
    data_alloc = ex["data"]["pages"] * 0x1000

    # Extract ASCII strings from .rodata and .data
    strings_by_addr: dict[int, str] = {}
    for base_addr, off, length in (
        (ro_addr, text_alloc, ro_alloc),
        (data_addr, text_alloc + ro_alloc, data_alloc),
    ):
        blob = code[off : off + length]
        for m in ASCII_RE.finditer(blob):
            s = m.group(0).decode("ascii", errors="ignore")
            vaddr = base_addr + m.start()
            strings_by_addr[vaddr] = s

    print(f"Extracted {len(strings_by_addr)} ASCII strings from .rodata/.data")

    # Scan ARM32 4-byte aligned literal pools in .text for exact string pointers
    # (On ARM32 GCC/RVCT, function-local literal pools store the 32-bit vaddr of strings!)
    str_xrefs: dict[int, list[dict]] = defaultdict(list)
    ro_lo = ro_addr
    data_hi = data_addr + data_alloc

    text_blob = code[:text_alloc]
    for off in range(0, len(text_blob), 4):
        val = struct.unpack_from("<I", text_blob, off)[0]
        if ro_lo <= val < data_hi and val in strings_by_addr:
            ref_vaddr = text_addr + off
            idx = bisect.bisect_right(func_addrs, ref_vaddr) - 1
            if idx >= 0:
                fn_addr = func_addrs[idx]
                fn_name = addr_to_name[fn_addr]
                str_xrefs[val].append({
                    "pool_addr": f"0x{ref_vaddr:08X}",
                    "func": fn_name,
                    "tu": func_to_tu.get(fn_name, ""),
                })

    # Categorize interesting strings (especially file paths, RTTI/class-like names, debug tags)
    categorized: dict[str, list[dict]] = {k: [] for k in CATEGORIES}
    rtti_or_classes: list[dict] = []
    file_paths: list[dict] = []

    path_re = re.compile(r"^[A-Za-z0-9_./:@-]+\.(bin|lz|bclim|bclyt|bcmdl|bch|bctex|bcwav|bcsar|arc|txt|lua|moflex|ctpk)$", re.IGNORECASE)
    cpp_class_re = re.compile(r"^([0-9]+[A-Za-z_][A-Za-z0-9_]*){2,}$|^game::|^btl::|^map::|^ui::|^unit::|^app::", re.IGNORECASE)

    for vaddr, s in sorted(strings_by_addr.items()):
        xrefs = str_xrefs.get(vaddr, [])
        entry = {
            "addr": f"0x{vaddr:08X}",
            "text": s,
            "xrefs": xrefs[:8],
            "xref_count": len(xrefs),
        }
        if "/" in s or path_re.match(s):
            if any(c in s for c in ("/", ".", "rom:", "data", "m/", "ui", "map", "btl")):
                file_paths.append(entry)
        if cpp_class_re.search(s) or ("::" in s and len(s) < 96):
            rtti_or_classes.append(entry)

        if xrefs:
            for cat, pat in CATEGORIES.items():
                if pat.search(s):
                    categorized[cat].append(entry)

    # Summarize RomFS tree (2 levels deep)
    romfs_tree: dict[str, dict] = {}
    if ROMFS_DIR.exists():
        for top in sorted(ROMFS_DIR.iterdir()):
            if top.is_dir():
                sub_counts = defaultdict(int)
                samples = []
                total = 0
                for p in sorted(top.rglob("*")):
                    if p.is_file():
                        total += 1
                        rel = p.relative_to(top)
                        sub = rel.parts[0] if len(rel.parts) > 1 else "<files>"
                        sub_counts[sub] += 1
                        if len(samples) < 8:
                            samples.append(str(rel))
                romfs_tree[top.name] = {
                    "file_count": total,
                    "subdirs": dict(sub_counts),
                    "samples": samples,
                }
            else:
                romfs_tree[top.name] = {"file_count": 1, "size": top.stat().st_size}

    report = {
        "total_recomp_functions": len(func_addrs),
        "total_strings": len(strings_by_addr),
        "strings_with_pool_xrefs": len(str_xrefs),
        "rtti_or_class_count": len(rtti_or_classes),
        "rtti_or_classes_sample": rtti_or_classes[:200],
        "file_paths_count": len(file_paths),
        "file_paths_sample": [e for e in file_paths if e["xref_count"] > 0][:200],
        "categories": {k: v[:150] for k, v in categorized.items()},
        "category_counts": {k: len(v) for k, v in categorized.items()},
        "romfs_tree": romfs_tree,
    }
    REPORT_OUT.write_text(json.dumps(report, indent=2) + "\n")
    print(f"Wrote code map report to {REPORT_OUT}")
    print(f"  Strings with literal-pool xrefs: {len(str_xrefs)}")
    print(f"  RTTI/class-like strings: {len(rtti_or_classes)}")
    print(f"  Category xref counts: {report['category_counts']}")
    return report


def main():
    func_to_tu, addrs, addr_to_name = build_recomp_index()
    extract_strings_and_xrefs(addrs, addr_to_name, func_to_tu)


if __name__ == "__main__":
    main()
