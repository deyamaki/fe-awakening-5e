#!/usr/bin/env python3
"""
Fire Emblem: Awakening 5e — Local One-Step Setup (Linux & Windows)

100% local & auditable:
  - Uses only the Python standard library (zero network requests, zero downloads).
  - Never modifies your vanilla 3dsrecomp cache or ROM dump.
  - Auto-detects your local C compiler, 3dsrecomp USA cache (00040000000A0500),
    zakuro binary, and decrypted USA .3ds/.cci ROM dump.
  - Saves paths to the gitignored .fe5e.local.json, runs unit tests, builds
    out/fe_awakening_5e.{so,dll}, and creates a double-clickable launcher.

Usage:
  python3 setup.py           # Interactive setup + build
  python3 setup.py --check   # Auto-detect & print status without writing files
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import stat
import subprocess
import sys
from pathlib import Path

IS_WINDOWS = (sys.platform == "win32")
TITLE_ID_USA = "00040000000A0500"
TITLE_ID_EUR = "000400000009F100"
ROOT = Path(__file__).resolve().parent
LOCAL_CFG_PATH = ROOT / ".fe5e.local.json"
LIB_NAME = "fe_awakening_5e.dll" if IS_WINDOWS else "fe_awakening_5e.so"


def _load_existing_cfg() -> dict:
    if LOCAL_CFG_PATH.is_file():
        try:
            return json.loads(LOCAL_CFG_PATH.read_text(encoding="utf-8"))
        except Exception:
            return {}
    return {}


def _clean_path_input(raw: str) -> Path | None:
    s = raw.strip()
    if len(s) >= 2 and s[0] == s[-1] and s[0] in ("'", '"'):
        s = s[1:-1].strip()
    if not s:
        return None
    return Path(s).expanduser()


def _pick_dialog(kind: str, title: str, filetypes: list[tuple[str, str]] | None = None) -> Path | None:
    """Optional GUI file/folder picker using built-in tkinter (if available)."""
    try:
        import tkinter as tk
        from tkinter import filedialog
        root = tk.Tk()
        root.withdraw()
        root.attributes("-topmost", True)
        if kind == "dir":
            picked = filedialog.askdirectory(title=title)
        else:
            picked = filedialog.askopenfilename(title=title, filetypes=filetypes or [("All files", "*.*")])
        root.destroy()
        return Path(picked) if picked else None
    except Exception:
        return None


def _is_valid_recomp_dir(p: Path) -> bool:
    return p.is_dir() and (p / "recomp.h").is_file() and any(p.glob("code*.c"))


def _detect_compiler(cfg: dict) -> str | None:
    for cand in (os.environ.get("FE5E_CC"), cfg.get("cc")):
        if cand:
            resolved = shutil.which(cand) or (cand if Path(cand).is_file() else None)
            if resolved:
                return str(resolved)

    for name in ("gcc", "clang", "cc"):
        found = shutil.which(name)
        if found:
            return found

    if IS_WINDOWS:
        win_candidates = [
            Path("C:/msys64/ucrt64/bin/gcc.exe"),
            Path("C:/msys64/mingw64/bin/gcc.exe"),
            Path("C:/msys64/clang64/bin/clang.exe"),
            Path("C:/mingw64/bin/gcc.exe"),
        ]
        # Also check if fe-awakening-recomp / zakuro downloaded a compiler locally
        for env_key in ("LOCALAPPDATA", "APPDATA"):
            base = os.environ.get(env_key)
            if not base:
                continue
            for sub in ("3dsrecomp", "zakuro", "fe-awakening-recomp"):
                folder = Path(base) / sub
                if folder.is_dir():
                    win_candidates.extend(folder.rglob("gcc.exe"))
                    win_candidates.extend(folder.rglob("clang.exe"))
        for p in win_candidates:
            if p.is_file():
                return str(p)
    return None


def _detect_recomp_dir(cfg: dict) -> Path | None:
    candidates: list[Path] = []
    for raw in (os.environ.get("FE5E_RECOMP_DIR"), cfg.get("recomp_dir")):
        if raw:
            candidates.append(Path(raw).expanduser())

    if IS_WINDOWS:
        for env_key in ("LOCALAPPDATA", "APPDATA"):
            base = os.environ.get(env_key)
            if base:
                candidates.append(Path(base) / "3dsrecomp" / TITLE_ID_USA)
    else:
        candidates.append(Path.home() / ".cache" / "3dsrecomp" / TITLE_ID_USA)
        candidates.append(Path.home() / ".local" / "share" / "3dsrecomp" / TITLE_ID_USA)

    for p in candidates:
        if _is_valid_recomp_dir(p):
            return p
    return None


def _has_eur_cache() -> Path | None:
    bases = []
    if IS_WINDOWS:
        for env_key in ("LOCALAPPDATA", "APPDATA"):
            base = os.environ.get(env_key)
            if base:
                bases.append(Path(base) / "3dsrecomp" / TITLE_ID_EUR)
    else:
        bases.append(Path.home() / ".cache" / "3dsrecomp" / TITLE_ID_EUR)
    for p in bases:
        if _is_valid_recomp_dir(p):
            return p
    return None


def _detect_zakuro(cfg: dict) -> Path | None:
    candidates: list[Path] = []
    for raw in (os.environ.get("FE5E_ZAKURO"), cfg.get("zakuro")):
        if raw:
            candidates.append(Path(raw).expanduser())

    which_bin = shutil.which("zakuro.exe" if IS_WINDOWS else "zakuro")
    if which_bin:
        candidates.append(Path(which_bin))

    home = Path.home()
    if IS_WINDOWS:
        candidates.extend([
            Path("C:/Games/fe-awakening-recomp/zakuro.exe"),
            home / "Games" / "fe-awakening-recomp" / "zakuro.exe",
            home / "Desktop" / "fe-awakening-recomp" / "zakuro.exe",
            home / "Downloads" / "fe-awakening-recomp" / "zakuro.exe",
        ])
    else:
        candidates.extend([
            home / "Games" / "fe-awakening-recomp" / "usr" / "bin" / "zakuro",
            home / "Games" / "fe-awakening-recomp" / "zakuro",
            home / ".local" / "bin" / "zakuro",
        ])

    for p in candidates:
        if p.is_file():
            return p
    return None


def _detect_rom(cfg: dict) -> Path | None:
    for raw in (os.environ.get("FE5E_ROM"), cfg.get("rom")):
        if raw:
            p = Path(raw).expanduser()
            if p.is_file():
                return p

    search_dirs = [Path.home() / "Games", Path.home() / "ROMs", Path.home() / "Downloads"]
    if IS_WINDOWS:
        search_dirs.append(Path("C:/Games"))
    for d in search_dirs:
        if not d.is_dir():
            continue
        for ext in ("*.3ds", "*.cci", "*.cxi"):
            for f in sorted(d.glob(ext)):
                low = f.name.lower()
                if "awakening" in low and ("usa" in low or "us" in low or "afee" in low):
                    return f
    return None


def _prompt_path(
    label: str,
    kind: str,
    validator,
    hint: str,
    filetypes: list[tuple[str, str]] | None = None,
) -> Path:
    print(f"\n[?] {label} not auto-detected.")
    print(f"    {hint}")
    print("    Paste or drag-and-drop the path below (or type 'b' to browse, 'q' to quit):")
    while True:
        try:
            raw = input("    > ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\nSetup cancelled.")
            sys.exit(1)

        if raw.lower() in ("q", "quit", "exit"):
            print("Setup cancelled.")
            sys.exit(1)
        if raw.lower() == "b":
            picked = _pick_dialog(kind, f"Select {label}", filetypes=filetypes)
            if picked is None:
                print("    (File dialog unavailable or cancelled — please paste the path instead.)")
                continue
            cand = picked
        else:
            cand = _clean_path_input(raw)
            if cand is None:
                continue

        if validator(cand):
            return cand
        print(f"    Invalid selection: {cand}")


def _write_quick_launcher() -> Path:
    if IS_WINDOWS:
        launcher = ROOT / "Play-Awakening-5e.bat"
        content = (
            "@echo off\r\n"
            "setlocal\r\n"
            "cd /d \"%~dp0\"\r\n"
            "where py >nul 2>nul\r\n"
            "if %ERRORLEVEL%==0 (\r\n"
            "    py -3 scripts\\fe5e_launcher.py play %*\r\n"
            ") else (\r\n"
            "    python scripts\\fe5e_launcher.py play %*\r\n"
            ")\r\n"
            "if %ERRORLEVEL% neq 0 pause\r\n"
        )
        launcher.write_text(content, encoding="utf-8")
        return launcher

    launcher = ROOT / "Play-Awakening-5e.sh"
    content = (
        "#!/usr/bin/env bash\n"
        "set -euo pipefail\n"
        "cd \"$(dirname \"${BASH_SOURCE[0]}\")\"\n"
        "exec ./fe5e play \"$@\"\n"
    )
    launcher.write_text(content, encoding="utf-8")
    launcher.chmod(launcher.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return launcher


def main() -> int:
    parser = argparse.ArgumentParser(description="Local one-step setup for Fire Emblem: Awakening 5e")
    parser.add_argument("--check", action="store_true", help="Only auto-detect dependencies and print status")
    parser.add_argument("--no-launch", action="store_true", help="Do not ask to launch the game after building")
    args = parser.parse_args()

    print("=" * 68)
    print("  Fire Emblem: Awakening 5e — Local Setup (Linux & Windows)")
    print("  100% local | zero downloads | leaves your vanilla recomp untouched")
    print("=" * 68)

    cfg = _load_existing_cfg()
    cc = _detect_compiler(cfg)
    recomp_dir = _detect_recomp_dir(cfg)
    zakuro = _detect_zakuro(cfg)
    rom = _detect_rom(cfg)

    print(f"  C Compiler   : {cc or 'NOT FOUND'}")
    print(f"  Recomp Cache : {recomp_dir or 'NOT FOUND'}  (USA {TITLE_ID_USA})")
    print(f"  Zakuro Bin   : {zakuro or 'NOT FOUND'}")
    print(f"  USA ROM Dump : {rom or 'NOT FOUND'}")

    if args.check:
        missing = [k for k, v in (("cc", cc), ("recomp_dir", recomp_dir), ("zakuro", zakuro), ("rom", rom)) if not v]
        if missing:
            print(f"\nMissing: {', '.join(missing)}")
            return 1
        print("\nAll dependencies detected! Run `python3 setup.py` to build.")
        return 0

    if not cc:
        print("\n[!] No C compiler (gcc/clang) was found on this machine.")
        if IS_WINDOWS:
            print("    Install MSYS2 (https://www.msys2.org/) and run in MSYS2 UCRT64:")
            print("      pacman -S --needed mingw-w64-ucrt-x86_64-gcc")
            print("    Then add C:\\msys64\\ucrt64\\bin to PATH (or set FE5E_CC) and re-run setup.bat.")
        else:
            print("    Install gcc with your package manager (e.g. `sudo apt install gcc` or `sudo pacman -S gcc`) and re-run.")
        return 1

    if not recomp_dir:
        eur = _has_eur_cache()
        if eur:
            print(f"\n[!] Found an EUR 3dsrecomp cache at: {eur}")
            print(f"    FE: Awakening 5e currently hooks USA Rev 0 ({TITLE_ID_USA}) addresses.")
            print("    Recompiling a USA dump in zakuro creates a separate folder and won't overwrite your EUR setup.")
        recomp_dir = _prompt_path(
            f"3dsrecomp USA cache folder ({TITLE_ID_USA})",
            "dir",
            _is_valid_recomp_dir,
            "Run fe-awakening-recomp (zakuro) once on your decrypted USA .3ds/.cci ROM to generate this folder (contains code000.c and recomp.h).",
        )

    if not zakuro:
        zakuro = _prompt_path(
            "zakuro executable",
            "file",
            lambda p: p.is_file(),
            ("Usually zakuro.exe from Zelkin1/fe-awakening-recomp." if IS_WINDOWS
             else "Usually ~/Games/fe-awakening-recomp/usr/bin/zakuro (extracted from the AppImage)."),
            filetypes=[("Executable", "*.exe")] if IS_WINDOWS else [("All files", "*")],
        )

    if not rom:
        rom = _prompt_path(
            "decrypted USA Fire Emblem: Awakening ROM (.3ds / .cci)",
            "file",
            lambda p: p.is_file(),
            "Your own legally obtained, decrypted USA Rev 0 dump (Title ID 00040000000A0500).",
            filetypes=[("Nintendo 3DS ROM", "*.3ds *.cci *.cxi"), ("All files", "*.*")],
        )

    new_cfg = dict(cfg)
    new_cfg["cc"] = cc
    new_cfg["recomp_dir"] = str(recomp_dir)
    new_cfg["zakuro"] = str(zakuro)
    new_cfg["rom"] = str(rom)
    LOCAL_CFG_PATH.write_text(json.dumps(new_cfg, indent=2) + "\n", encoding="utf-8")
    print(f"\n[OK] Saved local paths to {LOCAL_CFG_PATH.name} (gitignored)")

    env = os.environ.copy()
    env["FE5E_CC"] = cc
    env["FE5E_RECOMP_DIR"] = str(recomp_dir)
    env["FE5E_ZAKURO"] = str(zakuro)
    env["FE5E_ROM"] = str(rom)

    print("\n[1/2] Running pure-C 5e rules unit tests...")
    rc = subprocess.run([sys.executable, str(ROOT / "scripts" / "fe5e_launcher.py"), "test"], env=env).returncode
    if rc != 0:
        print("[ERROR] Unit tests failed.")
        return rc

    print(f"\n[2/2] Building out/{LIB_NAME} (SHA-256 cached incremental build)...")
    rc = subprocess.run([sys.executable, str(ROOT / "scripts" / "build_mod.py")], env=env).returncode
    if rc != 0:
        print("[ERROR] Mod build failed. Check that your compiler matches the one used by 3dsrecomp.")
        return rc

    launcher = _write_quick_launcher()
    print("\n" + "=" * 68)
    print(f"  Build complete: out/{LIB_NAME}")
    print(f"  Quick launcher: {launcher.name}  (double-click to play anytime!)")
    print("=" * 68)

    if not args.no_launch and sys.stdin.isatty():
        try:
            ans = input("\nLaunch Fire Emblem: Awakening 5e now? [Y/n] ").strip().lower()
        except (EOFError, KeyboardInterrupt):
            ans = "n"
        if ans in ("", "y", "yes"):
            return subprocess.run([sys.executable, str(ROOT / "scripts" / "fe5e_launcher.py"), "play"], env=env).returncode
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
