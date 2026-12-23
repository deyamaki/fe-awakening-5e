#!/usr/bin/env python3
"""
Extract Fire Emblem: Awakening's complete English-named game catalog from
extracted/romfs/data/GameData.bin.lz, data/person/static.bin.lz, and
m/E/GameData.bin.lz into work/game_catalog.json.

Used by the GTK 4.0 Debug Studio & Unit Creator/Spawner (scripts/fe5e_studio.py)
and our C unit spawner hooks.
"""
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ROMFS = ROOT / "extracted" / "romfs"
OUT_JSON = ROOT / "work" / "game_catalog.json"


def decompress_lz11(data: bytes) -> bytes:
    if len(data) > 5 and data[0] == 0x13 and data[4] == 0x11:
        off = 4
    elif len(data) > 4 and data[0] == 0x11:
        off = 0
    else:
        return data
    out_len = struct.unpack_from("<I", data, off)[0] >> 8
    pos = off + 4
    out = bytearray()
    while len(out) < out_len and pos < len(data):
        flags = data[pos]
        pos += 1
        for bit in range(8):
            if len(out) >= out_len or pos >= len(data):
                break
            if flags & (0x80 >> bit):
                b1 = data[pos]
                pos += 1
                ind = b1 >> 4
                if ind == 0:
                    b2, b3 = data[pos], data[pos + 1]
                    pos += 2
                    length = (((b1 & 0xF) << 4) | (b2 >> 4)) + 0x11
                    disp = (((b2 & 0xF) << 8) | b3) + 1
                elif ind == 1:
                    b2, b3, b4 = data[pos], data[pos + 1], data[pos + 2]
                    pos += 3
                    length = (((b1 & 0xF) << 12) | (b2 << 4) | (b3 >> 4)) + 0x111
                    disp = (((b3 & 0xF) << 8) | b4) + 1
                else:
                    b2 = data[pos]
                    pos += 1
                    length = ind + 1
                    disp = (((b1 & 0xF) << 8) | b2) + 1
                for _ in range(length):
                    out.append(out[-disp])
            else:
                out.append(data[pos])
                pos += 1
    return bytes(out)


def parse_region2_labels(blob: bytes) -> list[tuple[str, int]]:
    _, data_sz, p1_cnt, p2_cnt = struct.unpack_from("<4I", blob, 0)
    p2_off = 0x20 + data_sz + p1_cnt * 4
    str_off = p2_off + p2_cnt * 8
    out = []
    for i in range(p2_cnt):
        vo, no = struct.unpack_from("<II", blob, p2_off + i * 8)
        end = blob.find(b"\x00", str_off + no)
        name = blob[str_off + no : end].decode("shift_jis", errors="replace")
        out.append((name, 0x20 + vo))
    return out


def cstr_rel(blob: bytes, rel_ptr: int) -> str:
    if rel_ptr == 0 or 0x20 + rel_ptr >= len(blob):
        return ""
    s = 0x20 + rel_ptr
    e = blob.find(b"\x00", s)
    return blob[s:e].decode("shift_jis", errors="replace")


def parse_messages(path: Path) -> dict[str, str]:
    blob = decompress_lz11(path.read_bytes())
    msgs: dict[str, str] = {}
    for key, off in parse_region2_labels(blob):
        end = off
        while end + 1 < len(blob) and (blob[end] != 0 or blob[end + 1] != 0):
            end += 2
        msgs[key] = blob[off:end].decode("utf-16le", errors="replace")
    return msgs


def main():
    msgs = parse_messages(ROMFS / "m" / "E" / "GameData.bin.lz")
    gd = decompress_lz11((ROMFS / "data" / "GameData.bin.lz").read_bytes())
    ps = decompress_lz11((ROMFS / "data" / "person" / "static.bin.lz").read_bytes())

    gd_labels = parse_region2_labels(gd)
    ps_labels = parse_region2_labels(ps)

    # 1. Chapters (CID_*)
    chapters = []
    ch_entries = [(n, o) for n, o in gd_labels if n.startswith("CID_")]
    for idx, (cid, off) in enumerate(ch_entries):
        title = msgs.get(f"M{cid}_T", "")
        sub = msgs.get(f"M{cid}", "")
        en_name = f"{title}: {sub}".strip(": ") if (title or sub) else cid
        chapters.append({"index": idx, "id": cid, "name": en_name, "type": gd[off + 0x40]})

    # 2. Classes / Jobs (JID_*)
    jobs = []
    job_entries = [(n, o) for n, o in gd_labels if n.startswith("JID_")]
    for idx, (jid, off) in enumerate(job_entries):
        mkey = cstr_rel(gd, struct.unpack_from("<I", gd, off + 0x0C)[0])
        hkey = cstr_rel(gd, struct.unpack_from("<I", gd, off + 0x10)[0])
        stripped = jid.rstrip("男女")
        en_name = msgs.get(mkey) or msgs.get("M" + jid) or msgs.get("M" + stripped) or jid
        desc = msgs.get(hkey) or msgs.get("MJID_H_" + stripped[4:]) or ""
        job_id = struct.unpack_from("<H", gd, off + 0x14)[0]
        gender = "F" if jid.endswith("女") else ("M" if jid.endswith("男") else "")
        display = f"{en_name} ({gender})" if gender else en_name
        jobs.append({
            "index": idx,
            "job_id": job_id,
            "id": jid,
            "name": display,
            "base_name": en_name,
            "desc": desc,
        })

    # 3. Weapons & Items (IID_*)
    items = []
    item_entries = [(n, o) for n, o in gd_labels if n.startswith("IID_") and not n.startswith("IID_REFINE")]
    for idx, (iid, off) in enumerate(item_entries):
        mkey = cstr_rel(gd, struct.unpack_from("<I", gd, off + 0x0C)[0])
        hkey = cstr_rel(gd, struct.unpack_from("<I", gd, off + 0x10)[0])
        en_name = msgs.get(mkey) or msgs.get("M" + iid) or iid
        desc = msgs.get(hkey, "")
        item_id = struct.unpack_from("<H", gd, off + 0x14)[0]
        # Verified on Noble Rapier: +0x1B=uses, +0x20=might, +0x21=hit, +0x22=crit, +0x23=min_rng, +0x24=max_rng
        uses = gd[off + 0x1B] if off + 0x26 <= len(gd) else 0
        might = gd[off + 0x20] if off + 0x26 <= len(gd) else 0
        hit = gd[off + 0x21] if off + 0x26 <= len(gd) else 0
        crit = gd[off + 0x22] if off + 0x26 <= len(gd) else 0
        min_r = gd[off + 0x23] if off + 0x26 <= len(gd) else 0
        max_r = gd[off + 0x24] if off + 0x26 <= len(gd) else 0
        wtype = gd[off + 0x19] if off + 0x26 <= len(gd) else 0
        items.append({
            "index": idx,
            "item_id": item_id,
            "id": iid,
            "name": en_name,
            "desc": desc,
            "uses": uses,
            "might": might,
            "hit": hit,
            "crit": crit,
            "min_range": min_r,
            "max_range": max_r,
            "weapon_type": wtype,
        })

    # 4. Skills (RSID_*)
    skills = []
    skill_entries = [(n, o) for n, o in gd_labels if n.startswith("RSID_")]
    for idx, (rsid, off) in enumerate(skill_entries):
        mkey = cstr_rel(gd, struct.unpack_from("<I", gd, off + 0x04)[0])
        hkey = cstr_rel(gd, struct.unpack_from("<I", gd, off + 0x08)[0])
        en_name = msgs.get(mkey) or msgs.get("M" + rsid) or rsid
        desc = msgs.get(hkey) or msgs.get("MRSID_H_" + rsid[5:]) or ""
        skill_id = struct.unpack_from("<H", gd, off + 0x0C)[0] if off + 0x10 <= len(gd) else idx
        skills.append({
            "index": idx,
            "skill_id": skill_id,
            "id": rsid,
            "name": en_name,
            "desc": desc,
        })

    # 5. Characters / Persons (PID_* in static.bin.lz)
    persons = []
    pid_entries = [(n, o) for n, o in ps_labels if n.startswith("PID_")]
    for idx, (pid, off) in enumerate(pid_entries):
        fid = cstr_rel(ps, struct.unpack_from("<I", ps, off + 0x0C)[0])
        default_jid = cstr_rel(ps, struct.unpack_from("<I", ps, off + 0x10)[0])
        mkey = cstr_rel(ps, struct.unpack_from("<I", ps, off + 0x14)[0])
        hkey = cstr_rel(ps, struct.unpack_from("<I", ps, off + 0x18)[0])
        if pid == "PID_プレイヤー男":
            en_name = "Robin (M)"
        elif pid == "PID_プレイヤー女":
            en_name = "Robin (F)"
        elif pid == "PID_プレイヤー援軍":
            en_name = "Avatar Reinforcement"
        else:
            en_name = msgs.get(mkey) or msgs.get("M" + pid) or pid
        desc = msgs.get(hkey, "")
        person_id = struct.unpack_from("<H", ps, off + 0x44)[0] if off + 0x48 <= len(ps) else idx
        default_lv = ps[off + 0x45] if off + 0x48 <= len(ps) else 1
        persons.append({
            "index": idx,
            "person_id": person_id,
            "id": pid,
            "portrait": fid,
            "default_job": default_jid,
            "default_level": default_lv,
            "name": en_name,
            "desc": desc,
        })

    catalog = {
        "counts": {
            "chapters": len(chapters),
            "persons": len(persons),
            "jobs": len(jobs),
            "items": len(items),
            "skills": len(skills),
        },
        "chapters": chapters,
        "persons": persons,
        "jobs": jobs,
        "items": items,
        "skills": skills,
    }
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n")
    print(f"Wrote {OUT_JSON}: {catalog['counts']}")
    print("  Sample persons:", [(p["index"], p["name"], p["default_job"]) for p in persons[:8]])
    print("  Sample jobs   :", [(j["index"], j["name"]) for j in jobs[:8]])
    print("  Sample items  :", [(it["index"], it["name"], f"Mt{it['might']}/Hit{it['hit']}") for it in items[:8]])
    print("  Sample skills :", [(sk["index"], sk["name"]) for sk in skills[:8]])


if __name__ == "__main__":
    main()
