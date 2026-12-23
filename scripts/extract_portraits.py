#!/usr/bin/env python3
"""
Extract real Fire Emblem: Awakening character portraits (128x128 RGBA PNGs)
from extracted/romfs/face/*_fc_通常.arc (LZ11 -> CTPK -> 3DS ETC1A4) into
work/portraits/<FID>.png for display inside the GTK 4.0 Creative Mode Studio.
"""
import json
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ROMFS = ROOT / "extracted" / "romfs"
FACE_DIR = ROMFS / "face"
OUT_DIR = ROOT / "work" / "portraits"
CATALOG_PATH = ROOT / "work" / "game_catalog.json"

sys.path.insert(0, str(ROOT / "scripts"))
from extract_game_catalog import decompress_lz11  # noqa: E402

ETC1_MODS = (
    (2, 8, -2, -8),
    (5, 17, -5, -17),
    (9, 29, -9, -29),
    (13, 42, -13, -42),
    (18, 60, -18, -60),
    (24, 80, -24, -80),
    (33, 106, -33, -106),
    (47, 183, -47, -183),
)


def clamp8(v: int) -> int:
    return 0 if v < 0 else (255 if v > 255 else v)


def write_png_rgba(path: Path, w: int, h: int, rgba: bytes):
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)  # filter type 0
        raw.extend(rgba[y * stride : (y + 1) * stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def decode_etc1a4(data: bytes, w: int, h: int, has_alpha: bool = True) -> bytes:
    """Decode 3DS PICA200 ETC1 / ETC1A4 tiled texture (8x8 macro-tiles of 4x4 blocks)."""
    out = bytearray(w * h * 4)
    pos = 0
    block_sz = 16 if has_alpha else 8

    for ty in range(0, h, 8):
        for tx in range(0, w, 8):
            # 4 sub-blocks in 8x8 tile: (0,0), (4,0), (0,4), (4,4)
            for sy in (0, 4):
                for sx in (0, 4):
                    if pos + block_sz > len(data):
                        break
                    if has_alpha:
                        alpha_bits = struct.unpack_from("<Q", data, pos)[0]
                        color_bits = struct.unpack_from("<Q", data, pos + 8)[0]
                    else:
                        alpha_bits = 0xFFFFFFFFFFFFFFFF
                        color_bits = struct.unpack_from("<Q", data, pos)[0]
                    pos += block_sz

                    # In 3DS ETC1, the 64-bit color word is stored little-endian with
                    # high 32 bits = header/colors, low 32 bits = pixel index bits.
                    hi = (color_bits >> 32) & 0xFFFFFFFF
                    lo = color_bits & 0xFFFFFFFF

                    diff = (hi >> 1) & 1
                    flip = hi & 1
                    t1 = ETC1_MODS[(hi >> 5) & 7]
                    t2 = ETC1_MODS[(hi >> 2) & 7]

                    if diff:
                        r1 = (hi >> 27) & 0x1F
                        g1 = (hi >> 19) & 0x1F
                        b1 = (hi >> 11) & 0x1F
                        dr = (hi >> 24) & 7
                        dg = (hi >> 16) & 7
                        db = (hi >> 8) & 7
                        if dr >= 4: dr -= 8
                        if dg >= 4: dg -= 8
                        if db >= 4: db -= 8
                        r2 = (r1 + dr) & 0x1F
                        g2 = (g1 + dg) & 0x1F
                        b2 = (b1 + db) & 0x1F
                        r1 = (r1 << 3) | (r1 >> 2)
                        g1 = (g1 << 3) | (g1 >> 2)
                        b1 = (b1 << 3) | (b1 >> 2)
                        r2 = (r2 << 3) | (r2 >> 2)
                        g2 = (g2 << 3) | (g2 >> 2)
                        b2 = (b2 << 3) | (b2 >> 2)
                    else:
                        r1 = ((hi >> 28) & 0xF) * 17
                        r2 = ((hi >> 24) & 0xF) * 17
                        g1 = ((hi >> 20) & 0xF) * 17
                        g2 = ((hi >> 16) & 0xF) * 17
                        b1 = ((hi >> 12) & 0xF) * 17
                        b2 = ((hi >> 8) & 0xF) * 17

                    # ETC1 pixel index order is column-major (x*4 + y)
                    for px in range(4):
                        for py in range(4):
                            idx = px * 4 + py
                            lsb = (lo >> idx) & 1
                            msb = (lo >> (idx + 16)) & 1
                            pix_val = (msb << 1) | lsb
                            use_sub2 = (py >= 2) if flip else (px >= 2)
                            if use_sub2:
                                mod = t2[pix_val]
                                r, g, b = clamp8(r2 + mod), clamp8(g2 + mod), clamp8(b2 + mod)
                            else:
                                mod = t1[pix_val]
                                r, g, b = clamp8(r1 + mod), clamp8(g1 + mod), clamp8(b1 + mod)

                            a4 = (alpha_bits >> (idx * 4)) & 0xF
                            a = a4 * 17
                            ox = tx + sx + px
                            oy = ty + sy + py
                            if ox < w and oy < h:
                                ooff = (oy * w + ox) * 4
                                out[ooff] = r
                                out[ooff + 1] = g
                                out[ooff + 2] = b
                                out[ooff + 3] = a
    return bytes(out)


def extract_ctpk_from_arc(arc_path: Path) -> tuple[int, int, bytes] | None:
    raw = arc_path.read_bytes()
    for off in range(0x20, min(len(raw), 0x200)):
        if raw[off] == 0x11 and b"CTPK" in raw[off : off + 16]:
            dec = decompress_lz11(raw[off:])
            if dec[:4] == b"CTPK":
                ver, cnt, tex_off, tex_sz = struct.unpack_from("<HHII", dec, 4)
                if cnt >= 1:
                    _, dsz, doff, fmt, w, h = struct.unpack_from("<IIIIHH", dec, 0x20)
                    tex = dec[tex_off + doff : tex_off + doff + dsz]
                    if fmt == 13:  # ETC1A4
                        return w, h, decode_etc1a4(tex, w, h, has_alpha=True)
                    elif fmt == 12:  # ETC1
                        return w, h, decode_etc1a4(tex, w, h, has_alpha=False)
            break
    return None


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    cat = json.loads(CATALOG_PATH.read_text()) if CATALOG_PATH.exists() else {"persons": []}

    extracted = 0
    # 1. Extract all named characters in game_catalog.json
    for p in cat.get("persons", []):
        fid = p.get("portrait", "")
        if not fid.startswith("FID_"):
            continue
        stem = fid[4:]
        out_png = OUT_DIR / f"{fid}.png"
        if out_png.exists():
            extracted += 1
            continue
        candidates = [
            FACE_DIR / f"{stem}_fc_通常.arc",
            FACE_DIR / f"{stem}_st_通常.arc",
        ]
        arc = next((c for c in candidates if c.exists()), None)
        if not arc:
            matches = sorted(FACE_DIR.glob(f"{stem}*_fc_*.arc"))
            arc = matches[0] if matches else None
        if not arc:
            continue
        res = extract_ctpk_from_arc(arc)
        if res:
            w, h, rgba = res
            write_png_rgba(out_png, w, h, rgba)
            extracted += 1

    # 2. Also extract a few iconic enemy/boss & Robin portraits for presets/defaults
    extras = [
        ("FID_マイユニ男", "マイユニ男_顔A_fc_通常.arc"),
        ("FID_マイユニ女", "マイユニ女_顔A_fc_通常.arc"),
        ("FID_賊", "賊_fc_通常.arc"),
        ("FID_アーマーナイト", "アーマーナイト_fc_通常.arc"),
        ("FID_ダークマージ", "ダークマージ_fc_通常.arc"),
        ("FID_004_ボス", "004_ボス_fc_通常.arc"),
    ]
    for fid, fname in extras:
        out_png = OUT_DIR / f"{fid}.png"
        if out_png.exists():
            continue
        arc = FACE_DIR / fname
        if not arc.exists():
            matches = sorted(FACE_DIR.glob(f"{fid[4:]}*_fc_*.arc"))
            arc = matches[0] if matches else None
        if arc and arc.exists():
            res = extract_ctpk_from_arc(arc)
            if res:
                write_png_rgba(out_png, res[0], res[1], res[2])
                extracted += 1

    print(f"Extracted {extracted} Awakening portraits -> {OUT_DIR}")


if __name__ == "__main__":
    main()
