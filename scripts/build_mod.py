#!/usr/bin/env python3
"""
Modular C mod builder for Fire Emblem: Awakening 5e.

How hooking works without mutating ~/.cache/3dsrecomp/00040000000A0500:
  1. Reads hooks.json for hooked recomp function symbols (e.g. f_00100000).
  2. Finds which codeNNN.c defines each hooked symbol.
  3. Copies only those codeNNN.c files into work/build/patched/, renames the
     definition `void <sym>(Context *ctx)` -> `void __orig_<sym>(Context *ctx)`
     while keeping all call sites targeting `<sym>` (so intra-TU, cross-TU,
     and entries.o indirect calls all route through our hook!).
  4. Compiles any changed patched codeNNN.c and all src/**/*.c files.
  5. Links all unmodified cached .o files + patched .o files + mod .o files
     into out/fe_awakening_5e.so.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path

IS_WINDOWS = (sys.platform == "win32")
TITLE_ID = "00040000000A0500"
ROOT = Path(__file__).resolve().parent.parent
_LOCAL_CFG = {}
if (ROOT / ".fe5e.local.json").is_file():
    try:
        _LOCAL_CFG = json.loads((ROOT / ".fe5e.local.json").read_text())
    except Exception:
        _LOCAL_CFG = {}


def _default_recomp_dir() -> Path:
    if IS_WINDOWS:
        candidates = []
        for env_key in ("LOCALAPPDATA", "APPDATA"):
            base = os.environ.get(env_key)
            if base:
                candidates.append(Path(base) / "3dsrecomp" / TITLE_ID)
        for cand in candidates:
            if (cand / "recomp.h").is_file():
                return cand
        return candidates[0] if candidates else (Path.home() / "AppData" / "Local" / "3dsrecomp" / TITLE_ID)
    return Path.home() / ".cache" / "3dsrecomp" / TITLE_ID


RECOMP_DIR = Path(
    os.environ.get(
        "FE5E_RECOMP_DIR",
        _LOCAL_CFG.get("recomp_dir", str(_default_recomp_dir())),
    )
).expanduser()
HOOKS_JSON = ROOT / "hooks.json"
BUILD_DIR = ROOT / "work" / "build"
PATCHED_DIR = BUILD_DIR / "patched"
MOD_OBJ_DIR = BUILD_DIR / "mod_obj"
LIB_EXT = ".dll" if IS_WINDOWS else ".so"
OUT_SO = ROOT / "out" / f"fe_awakening_5e{LIB_EXT}"

CC = os.environ.get("FE5E_CC") or _LOCAL_CFG.get("cc") or "gcc"


def run(cmd: list[str]):
    print("+", " ".join(str(c) for c in cmd))
    subprocess.run(cmd, check=True)


def find_defining_tu(symbol: str) -> Path:
    pattern = f"void {symbol}(Context *ctx) {{"
    for c_file in sorted(RECOMP_DIR.glob("code*.c")):
        text = c_file.read_text(errors="ignore")
        if pattern in text:
            return c_file
    raise FileNotFoundError(f"Could not find definition of {symbol} in {RECOMP_DIR}/code*.c")


def build_patched_tus(hook_symbols: list[str], force: bool = False, jobs: int = 0) -> dict[str, Path]:
    """Return mapping of original codeNNN.o name -> patched object path."""
    PATCHED_DIR.mkdir(parents=True, exist_ok=True)
    by_tu: dict[Path, list[str]] = {}
    for sym in hook_symbols:
        tu = find_defining_tu(sym)
        by_tu.setdefault(tu, []).append(sym)

    overrides: dict[str, Path] = {}
    to_compile: list[tuple[Path, Path, Path, str, list[str]]] = []
    for tu_path, syms in by_tu.items():
        stem = tu_path.stem
        out_c = PATCHED_DIR / f"{stem}.c"
        out_o = PATCHED_DIR / f"{stem}.o"
        stamp_file = PATCHED_DIR / f"{stem}.sha256"

        src_text = tu_path.read_text()
        for sym in syms:
            target = f"void {sym}(Context *ctx) {{"
            replacement = f"void __orig_{sym}(Context *ctx) {{"
            if target not in src_text:
                raise RuntimeError(f"Expected `{target}` in {tu_path}")
            src_text = src_text.replace(target, replacement, 1)

        # Slice 1.3: Guard vanilla FE's 3x crit damage multiplier in ResolveStrikeSimple/Main
        # so 5e double-dice crit damage (exact integer) is applied without 3x multiplication.
        if stem == "code067":
            decl = "extern int fe5e_skip_vanilla_crit_triple(void);\n"
            src_text = decl + src_text
            for addr in ("00268340", "00268DE0"):
                old_block = f"    /* {addr} B0800080 */\n    if ((flag_n_ != flag_v_)) {{"
                new_block = f"    /* {addr} B0800080 */\n    if ((flag_n_ != flag_v_) && !fe5e_skip_vanilla_crit_triple()) {{"
                if old_block not in src_text:
                    raise RuntimeError(f"Expected crit-triple block {addr} in {tu_path}")
                src_text = src_text.replace(old_block, new_block, 1)

        digest = hashlib.sha256(src_text.encode("utf-8")).hexdigest()
        if not force and out_o.exists() and stamp_file.exists() and stamp_file.read_text().strip() == digest:
            print(f"[cache] {out_o.name} up to date (hooks: {', '.join(syms)})")
        else:
            out_c.write_text(src_text)
            to_compile.append((out_c, out_o, stamp_file, digest, syms))

        overrides[f"{stem}.o"] = out_o

    if to_compile:
        workers = jobs if jobs > 0 else max(1, (os.cpu_count() or 2))
        pic_flags = [] if IS_WINDOWS else ["-fPIC", "-fvisibility=hidden"]
        print(f"Compiling {len(to_compile)} patched TU(s) with {workers} parallel worker(s)...")

        def _compile_one(item):
            out_c, out_o, stamp_file, digest, _syms = item
            cmd = [
                CC,
                "-O2",
                *pic_flags,
                "-Wno-unused-variable",
                "-Wno-unused-label",
                "-I", str(RECOMP_DIR),
                "-c", str(out_c),
                "-o", str(out_o),
            ]
            run(cmd)
            stamp_file.write_text(digest + "\n")

        if workers == 1 or len(to_compile) == 1:
            for item in to_compile:
                _compile_one(item)
        else:
            with ThreadPoolExecutor(max_workers=workers) as ex:
                futs = [ex.submit(_compile_one, item) for item in to_compile]
                for fut in as_completed(futs):
                    fut.result()

    return overrides


def compile_mod_sources(force: bool = False, jobs: int = 0) -> list[Path]:
    MOD_OBJ_DIR.mkdir(parents=True, exist_ok=True)
    headers = list((ROOT / "include").glob("*.h"))
    newest_hdr = max((h.stat().st_mtime for h in headers), default=0.0)

    objs: list[Path] = []
    to_compile: list[tuple[Path, Path]] = []
    for src in sorted((ROOT / "src").rglob("*.c")):
        rel = src.relative_to(ROOT / "src")
        obj_name = "__".join(rel.parts).replace(".c", ".o")
        obj = MOD_OBJ_DIR / obj_name
        need = force or (not obj.exists()) or (obj.stat().st_mtime < max(src.stat().st_mtime, newest_hdr))
        if need:
            to_compile.append((src, obj))
        objs.append(obj)

    if to_compile:
        workers = jobs if jobs > 0 else max(1, (os.cpu_count() or 2))
        pic_flags = [] if IS_WINDOWS else ["-fPIC"]

        def _compile_mod(item):
            src, obj = item
            run([
                CC,
                "-O2",
                *pic_flags,
                "-Wall",
                "-Wextra",
                "-Wno-unused-function",
                "-I", str(ROOT / "include"),
                "-I", str(RECOMP_DIR),
                "-c", str(src),
                "-o", str(obj),
            ])

        if workers == 1 or len(to_compile) == 1:
            for item in to_compile:
                _compile_mod(item)
        else:
            with ThreadPoolExecutor(max_workers=workers) as ex:
                futs = [ex.submit(_compile_mod, item) for item in to_compile]
                for fut in as_completed(futs):
                    fut.result()

    return objs


def link_shared_lib(overrides: dict[str, Path], mod_objs: list[Path]):
    OUT_SO.parent.mkdir(parents=True, exist_ok=True)
    recomp_objs: list[Path] = []
    for obj in sorted(RECOMP_DIR.glob("*.o")):
        if obj.name in overrides:
            recomp_objs.append(overrides[obj.name])
        else:
            recomp_objs.append(obj)

    rsp = BUILD_DIR / "link_objs.rsp"
    # Use forward slashes in GNU response files so Windows backslashes aren't treated as escapes
    rsp.write_text("\n".join(f'"{p.as_posix()}"' for p in (recomp_objs + mod_objs)) + "\n")
    link_extra = ["-lpthread", "-lm"] if IS_WINDOWS else ["-lm"]
    run([
        CC,
        "-shared",
        "-Wl,-O1",
        f"@{rsp}",
        *link_extra,
        "-o", str(OUT_SO),
    ])
    print(f"Built {OUT_SO} ({OUT_SO.stat().st_size / (1024*1024):.2f} MiB)")


def main():
    parser = argparse.ArgumentParser(description="Build Fire Emblem: Awakening 5e mod shared library")
    parser.add_argument("--force", action="store_true", help="Force recompile of patched TUs and mod sources")
    parser.add_argument("-j", "--jobs", type=int, default=0, help="Parallel compile workers (0 = auto CPU count)")
    args = parser.parse_args()

    hooks_cfg = json.loads(HOOKS_JSON.read_text())
    hook_symbols = [h["symbol"] for h in hooks_cfg.get("hooks", [])]
    print(f"Building FE: Awakening 5e ({len(hook_symbols)} active hook(s): {', '.join(hook_symbols)})")

    overrides = build_patched_tus(hook_symbols, force=args.force, jobs=args.jobs)
    mod_objs = compile_mod_sources(force=args.force, jobs=args.jobs)
    link_shared_lib(overrides, mod_objs)


if __name__ == "__main__":
    main()
