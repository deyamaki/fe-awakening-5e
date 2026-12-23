#!/usr/bin/env python3
"""
Pure-Python decrypted 3DS NCSD/NCCH extractor for Fire Emblem: Awakening (USA).
Extracts:
  - exheader.bin + parsed memory layout metadata
  - exefs/ (.code BLZ-decompressed to code.bin, plus icon/banner/logo)
  - romfs/ (complete RomFS tree, streamed safely)
  - work/rom_manifest.json (structured inventory for build & reverse engineering)
"""
import argparse
import json
import os
import struct
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_ROM = Path(
    os.environ.get("FE5E_ROM", str(Path.home() / "Games" / "Fire Emblem - Awakening-Usa-Decrypted.3ds"))
).expanduser()
DEFAULT_OUT = ROOT / "extracted"
DEFAULT_MANIFEST = ROOT / "work" / "rom_manifest.json"


def blz_decompress(data: bytes) -> bytes:
    """Decompress Nintendo 3DS BLZ (backwards LZ77) compressed .code."""
    if len(data) < 12:
        return data
    buffertopandbottom, originalbottom = struct.unpack_from("<II", data, len(data) - 8)
    hdr_size = (buffertopandbottom >> 24) & 0xFF
    comp_size = buffertopandbottom & 0xFFFFFF
    if comp_size > len(data) or hdr_size < 8 or hdr_size > comp_size:
        raise ValueError(
            f"Invalid BLZ footer: comp_size={comp_size:#x}, hdr_size={hdr_size:#x}, len={len(data):#x}"
        )

    out_len = len(data) + originalbottom
    out = bytearray(out_len)
    uncomp_prefix = len(data) - comp_size
    out[:uncomp_prefix] = data[:uncomp_prefix]

    in_pos = len(data) - hdr_size
    out_pos = out_len

    while out_pos > uncomp_prefix:
        in_pos -= 1
        flags = data[in_pos]
        for _ in range(8):
            if out_pos <= uncomp_prefix:
                break
            if flags & 0x80:
                in_pos -= 2
                token = (data[in_pos + 1] << 8) | data[in_pos]
                length = ((token >> 12) & 0xF) + 3
                disp = (token & 0xFFF) + 3
                for _ in range(length):
                    out_pos -= 1
                    out[out_pos] = out[out_pos + disp]
            else:
                in_pos -= 1
                out_pos -= 1
                out[out_pos] = data[in_pos]
            flags = (flags << 1) & 0xFF

    return bytes(out)


def get_ncch_offset(f) -> int:
    f.seek(0x100)
    magic = f.read(4)
    if magic == b"NCCH":
        return 0
    if magic == b"NCSD":
        f.seek(0x120)
        p0_off = struct.unpack("<I", f.read(4))[0] * 0x200
        f.seek(p0_off + 0x100)
        if f.read(4) != b"NCCH":
            raise ValueError("Partition 0 does not start with NCCH magic")
        return p0_off
    raise ValueError(f"Unknown ROM magic: {magic!r}")


def copy_stream(src, dst_path: Path, size: int, chunk_size: int = 1 << 20):
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    remaining = size
    with open(dst_path, "wb") as out:
        while remaining > 0:
            chunk = src.read(min(chunk_size, remaining))
            if not chunk:
                raise EOFError(f"Unexpected EOF while writing {dst_path}")
            out.write(chunk)
            remaining -= len(chunk)


def extract_romfs(f, romfs_base: int, out_dir: Path) -> dict:
    out_dir.mkdir(parents=True, exist_ok=True)
    f.seek(romfs_base)
    ivfc = f.read(0x80)
    if ivfc[:4] != b"IVFC":
        raise ValueError(f"Bad IVFC magic: {ivfc[:4]!r}")

    lvl3_phys = None
    for cand in (0x1000, 0x2000, 0x4000, 0x10000):
        f.seek(romfs_base + cand)
        hdr_len = struct.unpack("<I", f.read(4))[0]
        if hdr_len == 0x28:
            lvl3_phys = romfs_base + cand
            break
    if lvl3_phys is None:
        raise ValueError("Could not locate RomFS Level 3 header")

    f.seek(lvl3_phys)
    rhdr = f.read(0x28)
    (
        _hdr_len,
        _dir_hash_off,
        _dir_hash_len,
        dir_meta_off,
        dir_meta_len,
        _file_hash_off,
        _file_hash_len,
        file_meta_off,
        file_meta_len,
        file_data_off,
    ) = struct.unpack("<10I", rhdr)

    f.seek(lvl3_phys + dir_meta_off)
    dir_meta = f.read(dir_meta_len)
    f.seek(lvl3_phys + file_meta_off)
    file_meta = f.read(file_meta_len)

    file_count = 0
    dir_count = 0
    total_bytes = 0
    top_dirs = Counter()
    ext_counts = Counter()

    def walk_dir(d_off: int, rel_path: str):
        nonlocal file_count, dir_count, total_bytes
        _parent, _sibling, child_dir, child_file, _hash_next, name_len = struct.unpack_from(
            "<6I", dir_meta, d_off
        )
        name = dir_meta[d_off + 24 : d_off + 24 + name_len].decode("utf-16le")
        cur_path = os.path.join(rel_path, name) if name else rel_path
        if cur_path:
            (out_dir / cur_path).mkdir(parents=True, exist_ok=True)
            dir_count += 1

        f_off = child_file
        while f_off != 0xFFFFFFFF:
            _fp, f_sib, f_data_off, f_data_sz, _fhn, f_name_len = struct.unpack_from(
                "<IIQQII", file_meta, f_off
            )
            f_name = file_meta[f_off + 32 : f_off + 32 + f_name_len].decode("utf-16le")
            full_rel = os.path.join(cur_path, f_name) if cur_path else f_name
            dest = out_dir / full_rel
            f.seek(lvl3_phys + file_data_off + f_data_off)
            copy_stream(f, dest, f_data_sz)

            file_count += 1
            total_bytes += f_data_sz
            top = full_rel.split(os.sep, 1)[0] if os.sep in full_rel else "<root>"
            top_dirs[top] += 1
            suffix = "".join(Path(f_name).suffixes).lower() or "<none>"
            ext_counts[suffix] += 1
            f_off = f_sib

        c_off = child_dir
        while c_off != 0xFFFFFFFF:
            walk_dir(c_off, cur_path)
            c_off = struct.unpack_from("<I", dir_meta, c_off + 4)[0]

    walk_dir(0, "")
    print(f"  Extracted RomFS: {file_count} files across {dir_count} directories ({total_bytes / (1024*1024):.1f} MiB)")
    return {
        "file_count": file_count,
        "dir_count": dir_count,
        "total_bytes": total_bytes,
        "top_dirs": dict(top_dirs.most_common()),
        "extensions": dict(ext_counts.most_common(30)),
    }


def extract_all(rom_path: Path, out_dir: Path, manifest_path: Path, skip_romfs: bool = False):
    out_dir.mkdir(parents=True, exist_ok=True)
    manifest: dict = {"rom_path": str(rom_path)}

    with open(rom_path, "rb") as f:
        base = get_ncch_offset(f)
        f.seek(base)
        hdr = f.read(0x200)
        title_id = struct.unpack_from("<Q", hdr, 0x108)[0]
        product_code = hdr[0x150:0x160].rstrip(b"\x00").decode("ascii", errors="ignore")
        exhdr_size = struct.unpack_from("<I", hdr, 0x180)[0]
        exefs_off = struct.unpack_from("<I", hdr, 0x1A0)[0] * 0x200
        exefs_size = struct.unpack_from("<I", hdr, 0x1A4)[0] * 0x200
        romfs_off = struct.unpack_from("<I", hdr, 0x1B0)[0] * 0x200
        romfs_size = struct.unpack_from("<I", hdr, 0x1B4)[0] * 0x200

        manifest["title_id"] = f"{title_id:016X}"
        manifest["product_code"] = product_code
        manifest["ncch_offset"] = base
        print(
            f"[{rom_path.name}] title={title_id:016X} product={product_code} "
            f"exefs={exefs_off:#x}({exefs_size:#x}) romfs={romfs_off:#x}({romfs_size:#x})"
        )

        is_compressed = False
        if exhdr_size > 0:
            f.seek(base + 0x200)
            exhdr = f.read(0x800)
            (out_dir / "exheader.bin").write_bytes(exhdr)
            app_title = exhdr[0x00:0x08].rstrip(b"\x00").decode("ascii", errors="ignore")
            sci_flags = exhdr[0x0D]
            is_compressed = bool(sci_flags & 1)
            text_addr, text_pages, text_size = struct.unpack_from("<III", exhdr, 0x10)
            stack_size = struct.unpack_from("<I", exhdr, 0x1C)[0]
            ro_addr, ro_pages, ro_size = struct.unpack_from("<III", exhdr, 0x20)
            data_addr, data_pages, data_size = struct.unpack_from("<III", exhdr, 0x30)
            bss_size = struct.unpack_from("<I", exhdr, 0x3C)[0]

            manifest["exheader"] = {
                "app_title": app_title,
                "compressed": is_compressed,
                "stack_size": stack_size,
                "text": {"addr": text_addr, "pages": text_pages, "size": text_size},
                "rodata": {"addr": ro_addr, "pages": ro_pages, "size": ro_size},
                "data": {"addr": data_addr, "pages": data_pages, "size": data_size},
                "bss_size": bss_size,
            }
            print(f"  ExHeader: app={app_title!r} compressed={is_compressed}")
            print(f"    .text   addr={text_addr:#010x} pages={text_pages:#x} ({text_pages*0x1000:#x}) size={text_size:#x}")
            print(f"    .rodata addr={ro_addr:#010x} pages={ro_pages:#x} ({ro_pages*0x1000:#x}) size={ro_size:#x}")
            print(f"    .data   addr={data_addr:#010x} pages={data_pages:#x} ({data_pages*0x1000:#x}) size={data_size:#x}")
            print(f"    .bss    size={bss_size:#x}")

        exefs_entries = {}
        if exefs_size > 0:
            exefs_dir = out_dir / "exefs"
            exefs_dir.mkdir(exist_ok=True)
            f.seek(base + exefs_off)
            exefs_hdr = f.read(0x200)
            for i in range(10):
                name_raw, off, sz = struct.unpack_from("<8sII", exefs_hdr, i * 16)
                name = name_raw.rstrip(b"\x00").decode("ascii", errors="ignore")
                if not name or sz == 0:
                    continue
                f.seek(base + exefs_off + 0x200 + off)
                blob = f.read(sz)
                if name == ".code":
                    (exefs_dir / "code_raw.bin").write_bytes(blob)
                    dec = blz_decompress(blob) if is_compressed else blob
                    (exefs_dir / "code.bin").write_bytes(dec)
                    exefs_entries[".code"] = {"raw_size": sz, "decompressed_size": len(dec)}
                    print(f"  Extracted .code: {sz:#x} -> decompressed {len(dec):#x}")
                else:
                    (exefs_dir / f"{name}.bin").write_bytes(blob)
                    exefs_entries[name] = {"size": sz}
                    print(f"  Extracted ExeFS {name}: {sz:#x}")
        manifest["exefs"] = exefs_entries

        if romfs_size > 0 and not skip_romfs:
            manifest["romfs"] = extract_romfs(f, base + romfs_off, out_dir / "romfs")

    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Wrote manifest to {manifest_path}")


def main():
    parser = argparse.ArgumentParser(description="Extract FE: Awakening decrypted 3DS ROM")
    parser.add_argument("--rom", type=Path, default=DEFAULT_ROM)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--skip-romfs", action="store_true")
    args = parser.parse_args()
    extract_all(args.rom, args.out, args.manifest, skip_romfs=args.skip_romfs)


if __name__ == "__main__":
    main()
