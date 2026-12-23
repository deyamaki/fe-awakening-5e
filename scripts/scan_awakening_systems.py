#!/usr/bin/env python3
"""
Deep subsystem discovery for Fire Emblem: Awakening (USA / CTR-P-AFEE):
  1. Finds Intelligent Systems Proc / Sequence descriptors in .rodata/.data
     (strings referenced by data pointers, with nearby function pointers in .text).
  2. Finds known Fire Emblem: Awakening combat/RNG/battle/movement/turn/UI
     code patterns (e.g. 2RN hit roll, Proc tables, C++ RTTI / vtables, RomFS paths).
  3. Writes work/subsystem_map.json for generating accurate Obsidian code-map notes.
"""
import bisect
import json
import re
import struct
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CODE_BIN = ROOT / "extracted" / "exefs" / "code.bin"
MANIFEST = ROOT / "work" / "rom_manifest.json"
FUNC_INDEX = ROOT / "work" / "recomp_function_index.json"
OUT_JSON = ROOT / "work" / "subsystem_map.json"

ASCII_RE = re.compile(rb"[\x20-\x7e]{3,}")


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
    text_end = text_addr + text_alloc
    ro_end = ro_addr + ro_alloc
    data_end = data_addr + data_alloc

    # Sorted function starts for address -> function lookup
    addr_to_func: dict[int, str] = {}
    func_addrs: list[int] = []
    for sym in func_to_tu:
        a = int(sym.split("_")[1], 16)
        addr_to_func[a] = sym
        func_addrs.append(a)
    func_addrs.sort()

    def lookup_func(vaddr: int) -> dict | None:
        a = vaddr & ~1
        if not (text_addr <= a < text_end):
            return None
        idx = bisect.bisect_right(func_addrs, a) - 1
        if idx < 0:
            return None
        fa = func_addrs[idx]
        sym = addr_to_func[fa]
        return {
            "func": sym,
            "addr": f"0x{a:08X}",
            "exact": a == fa,
            "tu": func_to_tu[sym],
        }

    # Collect all NUL-terminated ASCII strings in .rodata and .data
    strings: dict[int, str] = {}
    for base, off, sz in ((ro_addr, text_alloc, ro_alloc), (data_addr, text_alloc + ro_alloc, data_alloc)):
        blob = code[off : off + sz]
        for m in ASCII_RE.finditer(blob):
            vaddr = base + m.start()
            strings[vaddr] = m.group(0).decode("ascii", errors="ignore")

    # Find pointers in .rodata and .data that point to strings (Proc descriptors, tables, RTTI!)
    # In Intelligent Systems 3DS games (Awakening/Fates/Echoes):
    #   - Proc scripts / ProcDesc tables often contain pointers to ASCII Proc names (e.g. "MapSequence", "BattleSequence")
    #     alongside function pointers (in .text) for callbacks!
    #   - C++ RTTI (ARM EABI / RVCT) has typeinfo name strings (e.g. "N4game...E" or "12BattleInfo...")
    #     referenced by typeinfo structs, which are referenced by vtables!
    str_data_refs: dict[int, list[int]] = defaultdict(list)
    for base, off, sz in ((ro_addr, text_alloc, ro_alloc), (data_addr, text_alloc + ro_alloc, data_alloc)):
        for rel in range(0, sz, 4):
            val = struct.unpack_from("<I", code, off + rel)[0]
            if val in strings:
                str_data_refs[val].append(base + rel)

    def vaddr_to_off(vaddr: int) -> int | None:
        if text_addr <= vaddr < text_end:
            return vaddr - text_addr
        if ro_addr <= vaddr < ro_end:
            return text_alloc + (vaddr - ro_addr)
        if data_addr <= vaddr < data_end:
            return text_alloc + ro_alloc + (vaddr - data_addr)
        return None

    # Find Proc-like tables: data references to strings where nearby words (+4..+0x80) contain .text function pointers
    proc_candidates = []
    interesting_keywords = re.compile(
        r"(Map|Battle|Btl|Unit|Move|Turn|Phase|Seq|Proc|Calc|Forecast|Info|HUD|Menu|UI|Screen|Layout|Cursor|Range|Skill|Weapon|Item|AI|Think|Random|Rng|Game|Data|Field|Camera|Win|Damage|Attack|Hit|Crit|Equip|Job|Class|Person|Support|Pair|Dual|Event)",
        re.IGNORECASE,
    )

    for s_vaddr, s_text in sorted(strings.items()):
        if not interesting_keywords.search(s_text):
            continue
        if len(s_text) > 80:
            continue
        refs = str_data_refs.get(s_vaddr, [])
        nearby_funcs = []
        for ref_vaddr in refs[:6]:
            off = vaddr_to_off(ref_vaddr)
            if off is None:
                continue
            # Scan -0x10..+0x80 around string pointer for exact function entry pointers
            for delta in range(-0x10, 0x80, 4):
                p_off = off + delta
                if 0 <= p_off <= len(code) - 4:
                    w = struct.unpack_from("<I", code, p_off)[0]
                    if (w & ~1) in addr_to_func:
                        info = lookup_func(w)
                        if info and info["exact"]:
                            nearby_funcs.append({
                                "table_addr": f"0x{ref_vaddr:08X}",
                                "offset": f"{delta:+d}",
                                **info,
                            })
        if refs or "::" in s_text or s_text.startswith(("game::", "btl::", "map::", "unit::", "ui::", "N")):
            proc_candidates.append({
                "str_addr": f"0x{s_vaddr:08X}",
                "text": s_text,
                "data_refs": [f"0x{r:08X}" for r in refs[:8]],
                "nearby_funcs": nearby_funcs[:12],
            })

    # Also find ALL C++ mangled RTTI names (Itanium/ARM EABI: starts with digits or N<digits>)
    rtti_re = re.compile(r"^(N[0-9]+[A-Za-z_][A-Za-z0-9_]*|[0-9]{1,2}[A-Z][A-Za-z0-9_]{2,})$")
    rtti_list = []
    for s_vaddr, s_text in sorted(strings.items()):
        if rtti_re.match(s_text):
            refs = str_data_refs.get(s_vaddr, [])
            rtti_list.append({
                "str_addr": f"0x{s_vaddr:08X}",
                "text": s_text,
                "data_refs": [f"0x{r:08X}" for r in refs[:4]],
            })

    # Find literal-pool refs in .text to all interesting strings too
    text_refs: dict[int, list[dict]] = defaultdict(list)
    for off in range(0, text_alloc, 4):
        w = struct.unpack_from("<I", code, off)[0]
        if w in strings:
            info = lookup_func(text_addr + off)
            if info:
                text_refs[w].append(info)

    # Categorize Proc/RTTI/String hits by our 4 mod pillars + core data
    pillars = {
        "pillar1_combat_5e": re.compile(r"(Battle|Btl|Attack|Combat|Damage|Hit|Avoid|Crit|Skill|Weapon|Duel|Dual|Support|Calc|Random|Rng|Arena|Forecast|Stave|Rod|Magic)", re.IGNORECASE),
        "pillar2_onescreen_ui": re.compile(r"(HUD|UI|Layout|Lyt|Menu|Screen|Upper|Lower|Sub|Top|Touch|Window|Forecast|Mess|Font|Telop|Gauge|Icon|Info|Status)", re.IGNORECASE),
        "pillar3_free_movement": re.compile(r"(Move|Grid|Route|Path|Range|Terrain|Map|Cursor|Pos|Coord|Tile|Field|Camera|Walk|Step)", re.IGNORECASE),
        "pillar4_initiative_turn": re.compile(r"(Turn|Phase|AI|Think|Order|Sequence|Seq|Proc|Player|Enemy|Ally|Action|Wait|End|Force|Army)", re.IGNORECASE),
        "core_game_data": re.compile(r"(Unit|Person|Job|Class|Item|GameData|Dispos|Chapter|Save|Config|Script|Event|data/|rom:)", re.IGNORECASE),
    }

    by_pillar: dict[str, list[dict]] = {k: [] for k in pillars}
    for s_vaddr, s_text in sorted(strings.items()):
        if len(s_text) < 4 or len(s_text) > 90:
            continue
        t_refs = text_refs.get(s_vaddr, [])
        d_refs = str_data_refs.get(s_vaddr, [])
        if not t_refs and not d_refs:
            continue
        # Collect unique functions from text_refs and data_refs
        funcs = []
        seen_fn = set()
        for r in t_refs:
            if r["func"] not in seen_fn:
                seen_fn.add(r["func"])
                funcs.append({"func": r["func"], "tu": r["tu"], "via": "literal_pool"})
        for ref_vaddr in d_refs[:4]:
            off = vaddr_to_off(ref_vaddr)
            if off is not None:
                for delta in range(-0x10, 0x60, 4):
                    p_off = off + delta
                    if 0 <= p_off <= len(code) - 4:
                        w = struct.unpack_from("<I", code, p_off)[0]
                        if (w & ~1) in addr_to_func:
                            fn = addr_to_func[w & ~1]
                            if fn not in seen_fn:
                                seen_fn.add(fn)
                                funcs.append({"func": fn, "tu": func_to_tu[fn], "via": f"table@0x{ref_vaddr:08X}{delta:+d}"})
        if not funcs:
            continue
        rec = {
            "str_addr": f"0x{s_vaddr:08X}",
            "text": s_text,
            "funcs": funcs[:10],
        }
        for pname, pat in pillars.items():
            if pat.search(s_text):
                by_pillar[pname].append(rec)

    result = {
        "rtti_count": len(rtti_list),
        "rtti_sample": rtti_list[:250],
        "proc_candidates_count": len(proc_candidates),
        "proc_with_funcs": [p for p in proc_candidates if p["nearby_funcs"]][:200],
        "pillar_counts": {k: len(v) for k, v in by_pillar.items()},
        "pillars": {k: v[:120] for k, v in by_pillar.items()},
    }
    OUT_JSON.write_text(json.dumps(result, indent=2) + "\n")
    print(f"Wrote {OUT_JSON}")
    print(f"  RTTI candidates: {len(rtti_list)}")
    print(f"  Proc tables with nearby funcs: {len(result['proc_with_funcs'])}")
    print(f"  Pillar string->func hits: {result['pillar_counts']}")


if __name__ == "__main__":
    main()
