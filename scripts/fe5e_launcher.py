#!/usr/bin/env python3
"""
Fire Emblem: Awakening 5e — One-Command Dev Launcher, Live Debug Menu & Trace Viewer.

Usage:
  ./fe5e                  Interactive launcher & live debug menu
  ./fe5e play [opts]      Build (if needed) and launch with live combat trace + Switch A/B swap
  ./fe5e debug            Live runtime debug menu (hot-reloads while the game is running)
  ./fe5e trace [cat]      Pretty-print & live-tail work/logs/latest.jsonl
  ./fe5e smoke            Run unit tests + build + 30-frame headless zakuro verification
  ./fe5e test             Run pure-C 5e rules unit tests
  ./fe5e build [--force]  Build out/fe_awakening_5e.so
  ./fe5e ghidra           Launch contained Ghidra 12.2 project
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOCAL_CFG_PATH = ROOT / ".fe5e.local.json"
_LOCAL_CFG: dict = {}
if LOCAL_CFG_PATH.is_file():
    try:
        _LOCAL_CFG = json.loads(LOCAL_CFG_PATH.read_text())
    except Exception:
        _LOCAL_CFG = {}


def _cfg_path(env_var: str, key: str, default: Path) -> Path:
    val = os.environ.get(env_var) or _LOCAL_CFG.get(key)
    return Path(val).expanduser() if val else default


IS_WINDOWS = (sys.platform == "win32")
LIB_EXT = ".dll" if IS_WINDOWS else ".so"
TITLE_ID = "00040000000A0500"

ZAKURO = _cfg_path(
    "FE5E_ZAKURO",
    "zakuro",
    (Path("C:/Games/fe-awakening-recomp/zakuro.exe") if IS_WINDOWS
     else Path.home() / "Games" / "fe-awakening-recomp" / "usr" / "bin" / "zakuro"),
)
ROM = _cfg_path("FE5E_ROM", "rom", Path.home() / "Games" / "Fire Emblem - Awakening-Usa-Decrypted.3ds")
MOD_SO = ROOT / "out" / f"fe_awakening_5e{LIB_EXT}"
VANILLA_SO = _cfg_path(
    "FE5E_VANILLA_SO",
    "vanilla_so",
    ((Path(os.environ.get("APPDATA", str(Path.home() / "AppData" / "Roaming"))) / "3dsrecomp" / f"{TITLE_ID}.dll")
     if IS_WINDOWS else Path.home() / ".local" / "share" / "3dsrecomp" / f"{TITLE_ID}.so"),
)
HD_TEXTURES = _cfg_path("FE5E_HD_TEXTURES", "hd_textures", Path.home() / "Games" / "Azahar" / "user" / "load" / "textures" / "00040000000A0500")
CC = os.environ.get("FE5E_CC") or _LOCAL_CFG.get("cc") or "gcc"

WORK_DIR = ROOT / "work"
LOGS_DIR = WORK_DIR / "logs"
DEBUG_CFG = WORK_DIR / "debug_overrides.cfg"
ZAKURO_CFG_HOME = WORK_DIR / "zakuro_config"
ZAKURO_SETTINGS = ZAKURO_CFG_HOME / "zakuro" / "settings.toml"
DEV_DATA_DIR = WORK_DIR / "dev_data"
MAIN_DATA_DIR = (
    Path(os.environ.get("APPDATA", str(Path.home() / "AppData" / "Roaming"))) / "zakuro"
    if IS_WINDOWS else Path.home() / ".local" / "share" / "zakuro"
)
SAVES_ARCHIVE_DIR = WORK_DIR / "saves"
SAVE_SLOTS = ("Chapter0", "Chapter1", "Chapter2", "Map0", "Map1")

DEFAULT_DEBUG = {
    "log_level": 2,              # 0=OFF, 1=ERROR, 2=INFO, 3=TRACE
    "trace_forecast": 1,         # Log BattleCalc::GetHit / GetDamage / GetCrit
    "trace_strikes": 1,          # Log ResolveStrikeSimple / ResolveStrikeMain + HP deltas
    "trace_rng": 1,              # 0=OFF, 1=COMBAT_ONLY, 2=ALL
    "shadow_5e": 1,              # Log Shadow 5e Attack Bonus vs AC alongside vanilla
    "enable_5e_override": 0,     # Legacy master flag
    "enable_5e_hit_forecast": 1, # Slice 1.1: 5e AC + AtkMod drive Forecast Hit% & Crit%
    "enable_5e_attack_rolls": 1, # Slice 1.2: Live 1d20 + AtkMod vs AC replaces 2RN/1RN
    "enable_5e_damage_rolls": 1, # Slice 1.3: Rolled weapon dice + Slayer dice replace Atk-Def
    "enable_5e_forecast_ui": 1,  # Slice 1.4: Draw min-max dice range, ADV/DIS & mods on-screen
    "enable_5e_advantage": 1,    # Slice 1.5: Automatic 5e Advantage/Disadvantage triggers (Effective + WT)
    "weapon_triangle_mode": 1,   # Slice 1.5 flip-flop: 0=OFF, 1=ADV/DIS (Aggressive), 2=±2 ATK (BG3 Style)
    "enable_5e_pairup": 1,       # Slice 1.5b: Class-role 5e Pair-Up passives & d20 Dual Strike/Guard
    "force_support_rank": 0,     # Slice 1.5b test override: 0=AUTO, 1=None, 2=C, 3=B, 4=A, 5=S
    "enable_5e_weapon_table": 1, # Slice 1.6: Editable 202-item 5e weapon dice, Finesse/DEX & props
    "enable_5e_item_text": 1,    # Slice 1.7: Dynamic 5e weapon help descriptions via Mess::Get
    "enable_5e_saves": 1,        # Slice 1.8: Spell Saving Throws (DEX/WIS) & Damage Type Resistances/Vulnerabilities
    "hp_scale_pct": 60,          # Slice 1.9: BG3-proportioned Max HP pool % (60 = 60% of vanilla, 100 = Vanilla)
    "disable_spd_double": 1,     # Slice 1.9: Disable SPD>=+5 follow-up doubling (Brave weapons preserved)
    "enable_5e_healing": 1,      # Slice 1.10: BG3/5e Healing Staves & Potions dice rolls
    "enable_pairup_exp_share": 1,# EXP: 50% Pair-Up partner shared EXP (level-difference scaled)
    "enable_camp_catchup_exp": 1,# EXP: Chapter-clear Camp Catch-Up toward active squad median - 2
    "disable_counterattacks": 1, # Pillar 4: BG3 one-sided attacks (no automatic counterattacks)
    "enable_5e_initiative": 1,   # Pillar 4: BG3 Initiative Turn Order (replaces Player/Enemy Phase)
    "initiative_die_mode": 0,    # Pillar 4: 0=BG3 1d4+DEX (default), 1=Tabletop 5e 1d20+DEX
    "initiative_linked_turns": 1,# Pillar 4: Adjacent same-faction allies share a Linked Turn
    "initiative_aggro_only": 1,  # Pillar 4: BG3 Roll-on-Aggro (hide dormant enemies until triggered)
    "show_overworld_turn_nums": 1,# Pillar 4: Draw turn order # badges next to units on the overworld map
    "enable_5e_actions": 1,      # Pillar 4: BG3 Action + Bonus Action + Split Movement economy
    "actions_manual_end_turn": 1,# Pillar 4: 1=BG3 Keep Active while any ACT/BNS/MOV remains (default), 0=Smart Auto-End
    "separate_is_bonus_action": 0,# Pillar 4: 0=Separate ends both turns (FE), 1=Separate costs Bonus Action
    "enable_ai_bg3_actions": 1,  # Pillar 4: Enemies & Allies use BG3 Dash (2x Mov) & Bonus-Action Potions
    "enable_5e_reactions": 1,    # Pillar 4: BG3 Reactions (1/Round) & World-Space Opportunity Attacks
    "enable_5e_bow_range": 1,    # Pillar 4: BG3 Bow Range (1-3 Standard, 1-4 Longbow; point-blank Threatened DIS)
    "enable_free_camera": 1,     # Camera: 360-deg Free Tactical Camera (Right Stick Yaw/Pitch, R+RY Zoom)
    "enable_free_movement": 1,   # Pillar 3: Steerable Ghost + Glowing FE Curved Arrow + Off-Grid Movement (meters)
    "force_roll_mode": 0,        # 0=AUTO, 1=NORMAL, 2=ADVANTAGE, 3=DISADVANTAGE
    "force_d20": 0,              # 0=OFF, 1..20=force specific die value
    "dedupe_forecast": 1,        # 1=Suppress repeated 60fps forecast spam
    "boot_mode": 0,              # 0=NORMAL, 1=PLAYGROUND, 2=DEV_MENU
    "playground_chapter": 0,     # 0=CID_000 (Flat 92-unit Sandbox), 1=Premonition, 2=Prologue, 6=Arena Ferox
    "playground_difficulty": 0,  # 0=Normal, 1=Hard, 2=Lunatic, 3=Lunatic+
    "mute_bgm": 0,               # 0=BGM enabled (default), 1=SFX only (mute all BGM music channels)
    "creative_mode": 1,          # 1=In-game mouse-driven Creative Mode overlay active
    "flat_empty_map": 1,         # 1=Clean flat tactical grid plane (hide 3D scenery, 1v1 starter)
}

CHAPTER_PRESETS = {
    "sandbox": 0,     # CID_000: IS Test Map — 0 cutscenes, 92 units across P/E/A, instant Player Phase!
    "flat": 0,
    "premonition": 1, # CID_P001: Premonition (Chrom + Robin vs Validar)
    "prologue": 2,    # CID_P002: Prologue
    "ch1": 3,         # CID_001: Chapter 1
    "ch2": 4,         # CID_002: Chapter 2
    "arena": 6,       # CID_004: Chapter 4 Arena Ferox
    "ch4": 6,
}

DEFAULT_SETTINGS_TOML = """language = "english"
renderer = "vulkan"
hardware_rasterizer = true
resolution = 5
texture_packs = true
frame_interpolation = false
bloom = true
anisotropy = 16
recompiled = true
scale = 2
layout = "stacked"
filter = "smooth"
integer_scale = false
top_shape = "wide16x9"
stereo = "off"
depth_3d = 50
swap_eyes = false
volume = 1.0
mute = false
show_fps = true
fullscreen = false
background_opacity = 0.35
bottom_over_key = "KeyE"
bottom_over_button = "RightTrigger2"
camera = "Webcam"
nickname = ""
console_id = 8450972869106840239
room_address = ""
room_name = ""
room_port = 24873
show_console = false
original = false
battle_ui = "panels"

[keys]
a = "KeyX"
b = "KeyZ"
x = "KeyS"
y = "KeyA"
l = "KeyQ"
r = "KeyW"
start = "Enter"
select = "Backspace"
up = "ArrowUp"
down = "ArrowDown"
left = "ArrowLeft"
right = "ArrowRight"
circle_up = "KeyI"
circle_down = "KeyK"
circle_left = "KeyJ"
circle_right = "KeyL"
zl = "Digit1"
zr = "Digit2"
c_up = "KeyT"
c_down = "KeyG"
c_left = "KeyF"
c_right = "KeyH"

[pad]
a = "East"
b = "South"
x = "North"
y = "West"
l = "LeftTrigger"
r = "LeftTrigger2"
start = "Start"
select = "Select"
up = "DPadUp"
down = "DPadDown"
left = "DPadLeft"
right = "DPadRight"
zl = "LeftThumb"
zr = "RightTrigger"

[enhancements]

[enhancement_values]
"""


def load_debug_cfg() -> dict[str, int]:
    cfg = dict(DEFAULT_DEBUG)
    if DEBUG_CFG.exists():
        for line in DEBUG_CFG.read_text().splitlines():
            line = line.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            k = k.strip()
            if k in cfg:
                try:
                    cfg[k] = int(v.strip())
                except ValueError:
                    pass
    return cfg


def save_debug_cfg(cfg: dict[str, int]):
    DEBUG_CFG.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "# Fire Emblem: Awakening 5e — Live Runtime Debug Overrides",
        "# Hot-reloaded automatically by fe_awakening_5e.so (~50ms poll).",
        "",
    ]
    for k, v in cfg.items():
        lines.append(f"{k} = {v}")
    # Atomic write so the game never sees a half-written file
    tmp = DEBUG_CFG.with_suffix(".cfg.tmp")
    tmp.write_text("\n".join(lines) + "\n")
    tmp.replace(DEBUG_CFG)


def ensure_zakuro_settings(switch_ab_swap: bool = True, fullscreen: bool = False, pc_layout: bool = False):
    ZAKURO_SETTINGS.parent.mkdir(parents=True, exist_ok=True)
    if not ZAKURO_SETTINGS.exists():
        text = DEFAULT_SETTINGS_TOML
    else:
        text = ZAKURO_SETTINGS.read_text()

    # Update [pad] a/b mapping cleanly for Nintendo Switch Pro Controller vs Xbox layout
    pad_a = "East" if switch_ab_swap else "South"
    pad_b = "South" if switch_ab_swap else "East"

    def replace_in_section(src: str, section: str, key: str, value_toml: str) -> str:
        sec_pat = re.compile(rf"(\[{re.escape(section)}\]\n)(.*?)(\n\[|\Z)", re.DOTALL)
        m = sec_pat.search(src)
        if not m:
            return src
        body = m.group(2)
        key_pat = re.compile(rf"^{re.escape(key)}\s*=.*$", re.MULTILINE)
        if key_pat.search(body):
            body = key_pat.sub(f"{key} = {value_toml}", body, count=1)
        else:
            body = body + f"\n{key} = {value_toml}"
        return src[:m.start(2)] + body + src[m.end(2):]

    text = replace_in_section(text, "pad", "a", f'"{pad_a}"')
    text = replace_in_section(text, "pad", "b", f'"{pad_b}"')
    # Map 3DS R (Awakening fast-forward) to Left Trigger (ZL / LeftTrigger2) so
    # Right Trigger (ZR / RightTrigger2) exclusively checks the bottom screen!
    text = replace_in_section(text, "pad", "r", '"LeftTrigger2"')
    text = replace_in_section(text, "pad", "zl", '"LeftThumb"')
    text = replace_in_section(text, "pad", "zr", '"RightTrigger"')
    text = re.sub(r'^bottom_over_button\s*=.*$', 'bottom_over_button = "RightTrigger2"', text, count=1, flags=re.MULTILINE)

    # Top-level resolution, texture packs, anisotropy, fullscreen & layout
    text = re.sub(r"^resolution\s*=.*$", "resolution = 5", text, count=1, flags=re.MULTILINE)
    text = re.sub(r"^texture_packs\s*=.*$", "texture_packs = true", text, count=1, flags=re.MULTILINE)
    text = re.sub(r"^anisotropy\s*=.*$", "anisotropy = 16", text, count=1, flags=re.MULTILINE)
    text = re.sub(r"^fullscreen\s*=.*$", f"fullscreen = {'true' if fullscreen else 'false'}", text, count=1, flags=re.MULTILINE)
    layout_val = "top" if pc_layout else "stacked"
    text = re.sub(r"^layout\s*=.*$", f'layout = "{layout_val}"', text, count=1, flags=re.MULTILINE)

    ZAKURO_SETTINGS.write_text(text)

    # Link optional local HD texture pack into our workspace dev_data/mods (read-only symlink)
    mod_tex_link = DEV_DATA_DIR / "mods" / "00040000000A0500" / "textures"
    if HD_TEXTURES.is_dir() and not mod_tex_link.exists():
        mod_tex_link.parent.mkdir(parents=True, exist_ok=True)
        try:
            mod_tex_link.symlink_to(HD_TEXTURES)
        except OSError:
            pass


def cmd_test() -> int:
    build_dir = ROOT / "work" / "build"
    build_dir.mkdir(parents=True, exist_ok=True)
    exe_name = "test_rules5e.exe" if IS_WINDOWS else "test_rules5e"
    test_bin = build_dir / exe_name
    srcs = [
        ROOT / "src" / "rules5e" / "fe5e_combat.c",
        ROOT / "src" / "rules5e" / "fe5e_weapons_table.c",
        ROOT / "src" / "rules5e" / "fe5e_downed.c",
        ROOT / "src" / "rules5e" / "fe5e_throw.c",
        ROOT / "src" / "turn_order" / "fe5e_initiative.c",
        ROOT / "src" / "turn_order" / "fe5e_actions.c",
        ROOT / "src" / "turn_order" / "fe5e_reactions.c",
        ROOT / "src" / "camera" / "fe5e_camera.c",
        ROOT / "src" / "movement" / "fe5e_free_move.c",
        ROOT / "src" / "movement" / "fe5e_ai_free_move.c",
        ROOT / "tests" / "test_rules5e.c",
    ]
    compile_cmd = [
        CC, "-O2", "-Wall", "-Wextra",
        "-I", str(ROOT / "include"),
        *(str(s) for s in srcs),
        "-lm", "-o", str(test_bin),
    ]
    rc = subprocess.run(compile_cmd).returncode
    if rc != 0:
        return rc
    return subprocess.run([str(test_bin)]).returncode


def cmd_build(force: bool = False) -> int:
    cmd = [sys.executable, str(ROOT / "scripts" / "build_mod.py")]
    if force:
        cmd.append("--force")
    return subprocess.run(cmd).returncode


def _savedata_dir(data_dir: Path = DEV_DATA_DIR) -> Path:
    return data_dir / "user" / "savedata" / TITLE_ID


def _chapter_catalog_map() -> dict[int, tuple[str, str]]:
    cat_path = WORK_DIR / "game_catalog.json"
    if not cat_path.exists():
        return {}
    try:
        cat = json.loads(cat_path.read_text())
        return {int(c["index"]): (str(c["id"]), str(c["name"])) for c in cat.get("chapters", [])}
    except Exception:
        return {}


def _parse_save_chapter(raw: bytes) -> tuple[int, str, str]:
    if len(raw) < 16:
        return (-1, "UNKNOWN", "Unknown")
    ch_idx = int(raw[7])
    cmap = _chapter_catalog_map()
    if ch_idx in cmap:
        cid, cname = cmap[ch_idx]
        return (ch_idx, cid, cname)
    ch_prev = int(raw[5])
    if ch_prev in cmap:
        cid, cname = cmap[ch_prev]
        return (ch_prev, cid, cname)
    return (ch_idx, f"CH_{ch_idx:02d}", f"Chapter Index {ch_idx}")


def _existing_archive_hashes() -> set[str]:
    hashes: set[str] = set()
    if not SAVES_ARCHIVE_DIR.exists():
        return hashes
    for meta in SAVES_ARCHIVE_DIR.glob("*/meta.json"):
        try:
            d = json.loads(meta.read_text())
            if d.get("sha256"):
                hashes.add(str(d["sha256"]))
        except Exception:
            pass
    return hashes


def archive_save_slot(
    savedata_dir: Path,
    slot_name: str,
    label: str | None = None,
    only_if_new: bool = True,
    capture_live_units: bool = True,
) -> Path | None:
    src = savedata_dir / slot_name
    if not src.exists():
        return None
    raw = src.read_bytes()
    if not raw:
        return None
    sha = hashlib.sha256(raw).hexdigest()
    if only_if_new and sha in _existing_archive_hashes():
        return None

    SAVES_ARCHIVE_DIR.mkdir(parents=True, exist_ok=True)
    ch_idx, cid, cname = _parse_save_chapter(raw)
    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    safe_label = re.sub(r"[^A-Za-z0-9._-]+", "_", label).strip("_") if label else ""
    dir_name = f"{ts}_{safe_label}" if safe_label else f"{ts}_{cid}_{slot_name}"
    dest = SAVES_ARCHIVE_DIR / dir_name
    suffix = 1
    while dest.exists():
        dest = SAVES_ARCHIVE_DIR / f"{dir_name}_{suffix}"
        suffix += 1
    dest.mkdir(parents=True, exist_ok=True)

    (dest / "slot.bin").write_bytes(raw)
    gpath = savedata_dir / "Global"
    if gpath.exists():
        shutil.copy2(gpath, dest / "Global")

    has_units = False
    live_units = WORK_DIR / "live_units.json"
    if capture_live_units and live_units.exists():
        try:
            # Attach live_units.json if recently written (or explicit manual backup)
            if label or (time.time() - live_units.stat().st_mtime) < 120.0:
                shutil.copy2(live_units, dest / "units.json")
                has_units = True
        except Exception:
            pass

    meta = {
        "name": dest.name,
        "label": safe_label or "",
        "slot": slot_name,
        "chapter_idx": ch_idx,
        "chapter_id": cid,
        "chapter_name": cname,
        "timestamp": datetime.now().isoformat(timespec="seconds"),
        "size": len(raw),
        "sha256": sha,
        "has_units_snapshot": has_units,
    }
    (dest / "meta.json").write_text(json.dumps(meta, indent=2) + "\n")
    return dest


def _list_archived_saves() -> list[dict]:
    if not SAVES_ARCHIVE_DIR.exists():
        return []
    items = []
    for meta in sorted(SAVES_ARCHIVE_DIR.glob("*/meta.json")):
        try:
            d = json.loads(meta.read_text())
            d["_dir"] = meta.parent
            items.append(d)
        except Exception:
            pass
    return items


def _resolve_archived_save(key: str) -> dict | None:
    items = _list_archived_saves()
    if not items:
        return None
    if key.isdigit():
        idx = int(key)
        if 1 <= idx <= len(items):
            return items[idx - 1]
    for it in reversed(items):
        if it.get("name") == key or it.get("label") == key:
            return it
    matches = [it for it in items if key.lower() in str(it.get("name", "")).lower() or key.lower() in str(it.get("chapter_id", "")).lower()]
    return matches[-1] if matches else None


def _start_save_watcher(data_dir: Path) -> tuple[threading.Event, threading.Thread]:
    sdir = _savedata_dir(data_dir)
    stop_ev = threading.Event()
    seen: dict[str, str] = {}

    # Baseline existing slots (and archive any unbacked-up saves immediately!)
    if sdir.exists():
        for slot in SAVE_SLOTS:
            p = sdir / slot
            if p.exists():
                try:
                    raw = p.read_bytes()
                    seen[slot] = hashlib.sha256(raw).hexdigest()
                    archived = archive_save_slot(sdir, slot, only_if_new=True, capture_live_units=False)
                    if archived:
                        meta = json.loads((archived / "meta.json").read_text())
                        print(f"[FE5E SAVE] Archived existing {slot} -> {archived.name} ({meta['chapter_name']})", flush=True)
                except Exception:
                    pass

    def _loop() -> None:
        while not stop_ev.wait(1.0):
            if not sdir.exists():
                continue
            for slot in SAVE_SLOTS:
                p = sdir / slot
                if not p.exists():
                    continue
                try:
                    raw = p.read_bytes()
                    if not raw:
                        continue
                    h = hashlib.sha256(raw).hexdigest()
                    if seen.get(slot) != h:
                        seen[slot] = h
                        archived = archive_save_slot(sdir, slot, only_if_new=True, capture_live_units=True)
                        if archived:
                            meta = json.loads((archived / "meta.json").read_text())
                            uflag = " + units.json" if meta.get("has_units_snapshot") else ""
                            print(f"\n[FE5E SAVE] Auto-archived {slot} -> work/saves/{archived.name} ({meta['chapter_name']}{uflag})", flush=True)
                except Exception:
                    pass

    t = threading.Thread(target=_loop, daemon=True)
    t.start()
    return stop_ev, t


def cmd_saves(args) -> int:
    sdir = _savedata_dir(MAIN_DATA_DIR if getattr(args, "main_save", False) else DEV_DATA_DIR)
    action = getattr(args, "save_action", None) or "list"

    if action == "list":
        # Auto-import any unarchived live slots so the list is always complete
        if sdir.exists():
            for slot in SAVE_SLOTS:
                archive_save_slot(sdir, slot, only_if_new=True, capture_live_units=False)
        items = _list_archived_saves()
        if not items:
            print(f"No archived saves yet in {SAVES_ARCHIVE_DIR}.")
            return 0
        print(f"Archived Saves ({len(items)}) in {SAVES_ARCHIVE_DIR}:")
        print(f"  {'#':>3s}  {'Name':<38s}  {'Chapter':<34s}  {'Slot':<8s}  {'Units'}")
        print("  " + "-" * 96)
        for i, it in enumerate(items, 1):
            ch = f"{it.get('chapter_id', '?')} {it.get('chapter_name', '')}"[:34]
            u = "JSON" if it.get("has_units_snapshot") else "-"
            print(f"  {i:3d}  {it.get('name', ''):<38s}  {ch:<34s}  {it.get('slot', ''):<8s}  {u}")
        print("\nCommands: ./fe5e saves backup [label] [--slot 0|1|2]")
        print("          ./fe5e saves load <#|name> [--slot 0|1|2]")
        print("          ./fe5e saves play <#|name> [--slot 2]")
        print("          ./fe5e saves sandbox <#|name>")
        return 0

    if action == "backup":
        slot_arg = getattr(args, "slot", None)
        if slot_arg is not None:
            slot = f"Chapter{slot_arg}" if str(slot_arg).isdigit() else str(slot_arg)
        else:
            # Pick most recently modified existing Chapter slot
            cands = [sdir / s for s in ("Chapter0", "Chapter1", "Chapter2") if (sdir / s).exists()]
            if not cands:
                print(f"No live saves found in {sdir}.")
                return 1
            slot = max(cands, key=lambda p: p.stat().st_mtime).name
        dest = archive_save_slot(sdir, slot, label=getattr(args, "target", None), only_if_new=False, capture_live_units=True)
        if not dest:
            print(f"Save slot {slot} not found in {sdir}.")
            return 1
        meta = json.loads((dest / "meta.json").read_text())
        print(f"Backed up {slot} -> {dest} ({meta['chapter_id']} — {meta['chapter_name']})")
        return 0

    if action in ("load", "play"):
        target = getattr(args, "target", None)
        if not target:
            print("Specify a save index or name (run `./fe5e saves` to list).")
            return 1
        it = _resolve_archived_save(target)
        if not it:
            print(f"No archived save matching '{target}'. Run `./fe5e saves` to list.")
            return 1
        slot_arg = getattr(args, "slot", None)
        slot = f"Chapter{slot_arg}" if (slot_arg is not None and str(slot_arg).isdigit()) else (str(slot_arg) if slot_arg else "Chapter2")
        sdir.mkdir(parents=True, exist_ok=True)
        # Safety: auto-backup whatever is currently in the target slot before overwriting!
        if (sdir / slot).exists():
            bk = archive_save_slot(sdir, slot, only_if_new=True, capture_live_units=False)
            if bk:
                print(f"[SAFE] Auto-backed up previous {slot} -> {bk.name}")
        shutil.copy2(it["_dir"] / "slot.bin", sdir / slot)
        print(f"Loaded '{it['name']}' ({it['chapter_id']} — {it['chapter_name']}) into slot {slot}!")
        if action == "play":
            ns = argparse.Namespace(
                vanilla=False, no_build=False, pc=False, fullscreen=False,
                main_save=getattr(args, "main_save", False), no_ab_swap=False,
                trace_all=False, rng_all=False, headless=0, mute=False,
                boot_mode=0, chapter_idx=None, mute_bgm=0,
            )
            return cmd_play(ns)
        return 0

    if action == "sandbox":
        target = getattr(args, "target", None)
        if not target:
            print("Specify a save index or name (run `./fe5e saves` to list).")
            return 1
        it = _resolve_archived_save(target)
        if not it:
            print(f"No archived save matching '{target}'. Run `./fe5e saves` to list.")
            return 1
        ch_idx = int(it.get("chapter_idx", 0))
        if ch_idx < 0:
            ch_idx = 0
        units_path = it["_dir"] / "units.json"
        if units_path.exists():
            preset_dir = WORK_DIR / "squad_presets"
            preset_dir.mkdir(parents=True, exist_ok=True)
            preset_out = preset_dir / f"save_{it['name']}.json"
            shutil.copy2(units_path, preset_out)
            print(f"Copied captured unit roster -> {preset_out}")
        cfg = load_debug_cfg()
        cfg["boot_mode"] = 1
        cfg["playground_chapter"] = ch_idx
        cfg["mute_bgm"] = 1
        save_debug_cfg(cfg)
        print(f"Launching Playground on {it['chapter_id']} (index {ch_idx}: {it['chapter_name']})...")
        return subprocess.run(
            ["/usr/bin/python3", str(ROOT / "scripts" / "fe5e_studio.py"), "--auto-playground"]
        ).returncode

    print(f"Unknown saves action: {action}")
    return 1


def prepare_session_log() -> Path:
    LOGS_DIR.mkdir(parents=True, exist_ok=True)
    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    log_path = LOGS_DIR / f"session_{ts}.jsonl"
    log_path.touch()
    latest = LOGS_DIR / "latest.jsonl"
    if latest.is_symlink() or latest.exists():
        latest.unlink()
    latest.symlink_to(log_path.name)
    return log_path


def cmd_play(args) -> int:
    if not args.vanilla and not args.no_build:
        rc = cmd_build(force=False)
        if rc != 0:
            return rc

    cfg = load_debug_cfg()
    if getattr(args, "boot_mode", None) is not None:
        cfg["boot_mode"] = args.boot_mode
    if getattr(args, "chapter_idx", None) is not None:
        cfg["playground_chapter"] = args.chapter_idx
    if getattr(args, "mute_bgm", None) is not None:
        cfg["mute_bgm"] = args.mute_bgm
    if args.trace_all:
        cfg["log_level"] = 3
        cfg["trace_rng"] = 2
        cfg["dedupe_forecast"] = 0
    elif args.rng_all:
        cfg["trace_rng"] = 2
    save_debug_cfg(cfg)

    switch_swap = not args.no_ab_swap
    ensure_zakuro_settings(
        switch_ab_swap=switch_swap,
        fullscreen=args.fullscreen,
        pc_layout=args.pc,
    )

    log_path = prepare_session_log()
    data_dir = MAIN_DATA_DIR if args.main_save else DEV_DATA_DIR
    data_dir.mkdir(parents=True, exist_ok=True)

    so_path = VANILLA_SO if args.vanilla else MOD_SO
    cmd = [
        str(ZAKURO),
        str(ROM),
        "--recompiled", str(so_path),
        "--data", str(data_dir),
    ]
    if args.pc:
        cmd += ["--layout", "top", "--top-shape", "16:9"]
    if args.headless:
        cmd += ["--headless", str(args.headless)]
    if args.mute:
        cmd += ["--mute"]

    env = os.environ.copy()
    env["XDG_CONFIG_HOME"] = str(ZAKURO_CFG_HOME)
    env["FE5E_DEBUG_CONFIG"] = str(DEBUG_CFG)
    env["FE5E_WEAPONS_JSON"] = str(ROOT / "data" / "weapons_5e.json")
    env["FE5E_LOG_FILE"] = str(log_path)
    env["FE5E_LOG_LEVEL"] = str(cfg["log_level"])
    env["FE5E_LOG_COLOR"] = "1"
    env["FE5E_LIVE_UNITS_FILE"] = str(WORK_DIR / "live_units.json")
    env["FE5E_UNIT_CMD_FILE"] = str(WORK_DIR / "unit_commands.txt")

    boot_labels = {
        0: "Normal (Title Screen)",
        1: f"PLAYGROUND (skip intro -> chapter {cfg['playground_chapter']})",
        2: "IS DEV TITLE MENU (skip intro -> debugTitle)",
    }
    print("=" * 72)
    print(f"  FE: Awakening 5e Dev Launcher")
    print(f"  Library   : {so_path.name} ({'VANILLA' if args.vanilla else 'MODDED'})")
    print(f"  Boot Mode : {boot_labels.get(cfg['boot_mode'], cfg['boot_mode'])}")
    print(f"  Controller: {'Nintendo Switch (A=East, B=South)' if switch_swap else 'Xbox (A=South, B=East)'}")
    print(f"  Layout    : {'One-Screen PC (top 16:9, ZR=bottom peek)' if args.pc else 'Stacked (dev windowed)'}")
    print(f"  Save Data : {data_dir}  (auto-archive -> work/saves/)")
    print(f"  Debug Cfg : {DEBUG_CFG}  (edit live with: ./fe5e debug)")
    print(f"  JSONL Log : {log_path}  (tail live with: ./fe5e trace)")
    print("=" * 72)

    watch_stop = None
    watch_thread = None
    if not args.headless and cfg.get("boot_mode", 0) == 0:
        watch_stop, watch_thread = _start_save_watcher(data_dir)
    try:
        return subprocess.run(cmd, env=env).returncode
    finally:
        if watch_stop is not None:
            watch_stop.set()
        if watch_thread is not None:
            watch_thread.join(timeout=1.5)


def cmd_smoke() -> int:
    rc = cmd_test()
    if rc != 0:
        return rc
    ns = argparse.Namespace(
        vanilla=False, no_build=False, pc=False, fullscreen=False,
        main_save=False, no_ab_swap=False, trace_all=False, rng_all=False,
        headless=30, mute=True,
    )
    rc = cmd_play(ns)
    latest = LOGS_DIR / "latest.jsonl"
    if rc == 0 and latest.exists():
        events = [json.loads(line) for line in latest.read_text().splitlines() if line.strip()]
        print(f"[SMOKE] Verified {len(events)} structured JSONL event(s) in {latest.resolve().name}")
        for ev in events[:5]:
            print(f"  seq={ev['seq']} cat={ev['cat']} event={ev['event']} data={ev['data']}")
    return rc


def format_jsonl_event(ev: dict) -> str:
    colors = {
        "CORE": "\033[1;36m",
        "COMBAT": "\033[1;31m",
        "FORECAST": "\033[1;33m",
        "RNG": "\033[1;35m",
        "DEBUG": "\033[1;37m",
    }
    cat = ev.get("cat", "MISC")
    col = colors.get(cat, "\033[0m")
    indent = "  " * min(ev.get("depth", 0), 4)
    return f"\033[2m[{ev.get('seq', 0):06d} +{ev.get('t', 0.0):8.3f}s]\033[0m {col}[{cat:<8s}]\033[0m {indent}{ev.get('event')}: {json.dumps(ev.get('data', {}))}"


def cmd_trace(category: str | None = None, follow: bool = True) -> int:
    latest = LOGS_DIR / "latest.jsonl"
    if not latest.exists():
        print(f"No log file yet at {latest}. Start a session with: ./fe5e play")
        return 1
    cat_filter = category.upper() if category else None
    print(f"Streaming {latest.resolve()} (filter={cat_filter or 'ALL'}) — Ctrl+C to stop")
    try:
        with open(latest, "r") as fp:
            while True:
                line = fp.readline()
                if not line:
                    if not follow:
                        break
                    time.sleep(0.1)
                    continue
                line = line.strip()
                if not line:
                    continue
                try:
                    ev = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if cat_filter and ev.get("cat") != cat_filter:
                    continue
                print(format_jsonl_event(ev))
    except KeyboardInterrupt:
        return 0
    return 0


def read_pad_ab_swap() -> bool:
    if not ZAKURO_SETTINGS.exists():
        return True
    txt = ZAKURO_SETTINGS.read_text()
    m = re.search(r"\[pad\].*?^a\s*=\s*\"(\w+)\"", txt, re.DOTALL | re.MULTILINE)
    return (m.group(1) == "East") if m else True


def run_debug_menu(with_launcher_actions: bool = True) -> int:
    lvl_names = {0: "OFF", 1: "ERROR", 2: "INFO", 3: "TRACE"}
    rng_names = {0: "OFF", 1: "COMBAT_ONLY", 2: "ALL"}
    mode_names = {0: "AUTO", 1: "NORMAL", 2: "ADVANTAGE", 3: "DISADVANTAGE"}

    cfg = load_debug_cfg()
    save_debug_cfg(cfg)
    switch_swap = read_pad_ab_swap()
    ensure_zakuro_settings(switch_ab_swap=switch_swap)

    while True:
        os.system("clear")
        print("╔══════════════════════════════════════════════════════════════════════╗")
        print("║        FIRE EMBLEM: AWAKENING 5E — DEV LAUNCHER & DEBUG MENU         ║")
        print("╚══════════════════════════════════════════════════════════════════════╝")
        print()
        print("  LIVE RUNTIME DEBUG OVERRIDES (hot-reloaded while game runs!)")
        print(f"   [1] Log Level          : {lvl_names.get(cfg['log_level'], cfg['log_level'])}")
        print(f"   [2] Forecast Trace     : {'ON' if cfg['trace_forecast'] else 'OFF'}")
        print(f"   [3] Strike Trace       : {'ON' if cfg['trace_strikes'] else 'OFF'}")
        print(f"   [4] RNG Roll Trace     : {rng_names.get(cfg['trace_rng'], cfg['trace_rng'])}")
        print(f"   [5] Shadow 5e Math     : {'ON' if cfg['shadow_5e'] else 'OFF'}  (side-by-side vanilla vs 5e)")
        print(f"   [6] Dedupe 60fps Logs  : {'ON' if cfg['dedupe_forecast'] else 'OFF'}")
        print(f"   [7] Force Roll Mode    : {mode_names.get(cfg['force_roll_mode'], cfg['force_roll_mode'])}")
        print(f"   [8] Force d20 Value    : {cfg['force_d20'] if cfg['force_d20'] else 'OFF (random)'}")
        print(f"   [9] Switch A/B Swap    : {'ON (A=East, B=South)' if switch_swap else 'OFF (Xbox A=South, B=East)'}")
        print()
        if with_launcher_actions:
            print("  QUICK ACTIONS")
            print(f"   [a] PLAYGROUND Arena (ch={cfg['playground_chapter']}, skip intro) [d] IS Built-in Dev Menu (skip intro)")
            print("   [p] Play Normal (Windowed + Trace)    [w] Play One-Screen PC Layout (16:9)")
            print("   [m] Play with MAIN Save Slot          [v] Play Vanilla (.so comparison)")
            print("   [t] Run 5e Unit Tests                 [b] Build Mod (.so)")
            print("   [s] Headless Smoke Test (30 frames)   [l] View Latest JSONL Log")
            print("   [g] Open Ghidra Project               [r] Reset Debug Defaults")
        else:
            print("   [r] Reset Debug Defaults              [l] Tail Live JSONL Log")
        print("   [q] Quit")
        print()
        choice = input("  Select option > ").strip().lower()

        if choice == "q":
            return 0
        elif choice == "1":
            cfg["log_level"] = (cfg["log_level"] + 1) % 4
            save_debug_cfg(cfg)
        elif choice == "2":
            cfg["trace_forecast"] = 0 if cfg["trace_forecast"] else 1
            save_debug_cfg(cfg)
        elif choice == "3":
            cfg["trace_strikes"] = 0 if cfg["trace_strikes"] else 1
            save_debug_cfg(cfg)
        elif choice == "4":
            cfg["trace_rng"] = (cfg["trace_rng"] + 1) % 3
            save_debug_cfg(cfg)
        elif choice == "5":
            cfg["shadow_5e"] = 0 if cfg["shadow_5e"] else 1
            save_debug_cfg(cfg)
        elif choice == "6":
            cfg["dedupe_forecast"] = 0 if cfg["dedupe_forecast"] else 1
            save_debug_cfg(cfg)
        elif choice == "7":
            cfg["force_roll_mode"] = (cfg["force_roll_mode"] + 1) % 4
            save_debug_cfg(cfg)
        elif choice == "8":
            raw = input("  Enter d20 value (1-20, or 0 for random): ").strip()
            if raw.isdigit() and 0 <= int(raw) <= 20:
                cfg["force_d20"] = int(raw)
                save_debug_cfg(cfg)
        elif choice == "9":
            switch_swap = not switch_swap
            ensure_zakuro_settings(switch_ab_swap=switch_swap)
        elif choice == "r":
            cfg = dict(DEFAULT_DEBUG)
            save_debug_cfg(cfg)
        elif choice == "l":
            cmd_trace(follow=True)
        elif with_launcher_actions and choice in ("a", "d", "p", "w", "m", "v"):
            bm = 1 if choice == "a" else (2 if choice == "d" else 0)
            ns = argparse.Namespace(
                vanilla=(choice == "v"),
                no_build=False,
                pc=(choice == "w"),
                fullscreen=False,
                main_save=(choice == "m"),
                no_ab_swap=(not switch_swap),
                trace_all=False,
                rng_all=False,
                headless=0,
                mute=False,
                boot_mode=bm,
                chapter_idx=cfg["playground_chapter"],
            )
            cmd_play(ns)
            input("\n  Press Enter to return to menu...")
        elif with_launcher_actions and choice == "t":
            cmd_test()
            input("\n  Press Enter to return to menu...")
        elif with_launcher_actions and choice == "b":
            cmd_build(force=False)
            input("\n  Press Enter to return to menu...")
        elif with_launcher_actions and choice == "s":
            cmd_smoke()
            input("\n  Press Enter to return to menu...")
        elif with_launcher_actions and choice == "g":
            subprocess.Popen([str(ROOT / "scripts" / "launch_ghidra.sh")])
            time.sleep(1)


def main() -> int:
    parser = argparse.ArgumentParser(prog="fe5e", description="Fire Emblem: Awakening 5e Dev Launcher & Debug Menu")
    sub = parser.add_subparsers(dest="cmd")

    p_play = sub.add_parser("play", help="Build and launch Fire Emblem: Awakening 5e with live trace")
    p_play.add_argument("--pc", action="store_true", help="Launch in one-screen 16:9 top-screen layout")
    p_play.add_argument("--fullscreen", action="store_true", help="Launch fullscreen")
    p_play.add_argument("--main-save", action="store_true", help="Use ~/.local/share/zakuro save data instead of isolated dev_data")
    p_play.add_argument("--vanilla", action="store_true", help="Run vanilla 00040000000A0500.so for side-by-side comparison")
    p_play.add_argument("--no-build", action="store_true", help="Skip incremental mod build")
    p_play.add_argument("--no-ab-swap", action="store_true", help="Use Xbox A/B layout instead of Nintendo Switch A/B swap")
    p_play.add_argument("--rng-all", action="store_true", help="Trace all RNG calls (even outside combat)")
    p_play.add_argument("--trace-all", action="store_true", help="Maximum verbosity (TRACE + all RNG + no forecast dedupe)")
    p_play.add_argument("--headless", type=int, default=0, help="Run headless for N frames")
    p_play.add_argument("--mute", action="store_true", help="Mute audio")
    p_play.add_argument("--game-only", action="store_true", help="Launch zakuro directly without opening Creative Studio")

    p_pg = sub.add_parser("playground", help="Boot 1-screen flat sandbox + High-Res GTK 4.0 Creative Mode & Character Creator")
    p_pg.add_argument("--map", default="sandbox", help="Map preset (sandbox|flat|premonition|prologue|ch1|ch2|arena) or chapter index")
    p_pg.add_argument("--pc", action="store_true", help="Launch in one-screen 16:9 top-screen layout")
    p_pg.add_argument("--fullscreen", action="store_true")
    p_pg.add_argument("--no-build", action="store_true")
    p_pg.add_argument("--no-ab-swap", action="store_true")
    p_pg.add_argument("--rng-all", action="store_true")
    p_pg.add_argument("--trace-all", action="store_true")
    p_pg.add_argument("--headless", type=int, default=0)
    p_pg.add_argument("--mute", action="store_true")
    p_pg.add_argument("--game-only", action="store_true", help="Launch zakuro only (without GTK Creative Studio)")

    p_dm = sub.add_parser("devmenu", help="Skip intro/title and open IS's built-in Developer Debug Title Menu")
    p_dm.add_argument("--pc", action="store_true")
    p_dm.add_argument("--fullscreen", action="store_true")
    p_dm.add_argument("--no-build", action="store_true")
    p_dm.add_argument("--no-ab-swap", action="store_true")
    p_dm.add_argument("--rng-all", action="store_true")
    p_dm.add_argument("--trace-all", action="store_true")
    p_dm.add_argument("--headless", type=int, default=0)
    p_dm.add_argument("--mute", action="store_true")
    p_dm.add_argument("--game-only", action="store_true")

    sub.add_parser("studio", help="Open High-Res GTK 4.0 Creative Mode, Character Creator & Debug Studio")
    sub.add_parser("menu", help="Open interactive terminal launcher & debug menu")
    sub.add_parser("debug", help="Open live runtime debug menu (hot-reloads while game runs)")

    p_saves = sub.add_parser("saves", help="Infinite save archive: list, backup, load, play, or open in sandbox")
    p_saves.add_argument("save_action", nargs="?", default="list", choices=["list", "backup", "load", "play", "sandbox"])
    p_saves.add_argument("target", nargs="?", default=None, help="Archive # or name (for load/play/sandbox), or custom label (for backup)")
    p_saves.add_argument("--slot", default=None, help="Target save slot 0, 1, or 2 (default: 2 for load/play, latest for backup)")
    p_saves.add_argument("--main-save", action="store_true", help="Operate on ~/.local/share/zakuro instead of work/dev_data")

    p_trace = sub.add_parser("trace", help="Pretty-print and tail latest JSONL trace log")
    p_trace.add_argument("category", nargs="?", default=None, help="Filter category (COMBAT, FORECAST, RNG, DEBUG)")
    p_trace.add_argument("--no-follow", action="store_true", help="Print existing log and exit")

    sub.add_parser("smoke", help="Run unit tests + build + 30-frame headless verification")
    sub.add_parser("test", help="Run pure-C 5e unit tests")

    p_build = sub.add_parser("build", help="Build out/fe_awakening_5e.so")
    p_build.add_argument("--force", action="store_true")

    sub.add_parser("ghidra", help="Launch contained Ghidra 12.2")

    args = parser.parse_args()
    if args.cmd == "studio":
        return subprocess.run(["/usr/bin/python3", str(ROOT / "scripts" / "fe5e_studio.py")]).returncode
    if args.cmd in (None, "menu"):
        return run_debug_menu(with_launcher_actions=True)
    if args.cmd == "debug":
        return run_debug_menu(with_launcher_actions=False)
    if args.cmd == "play":
        args.boot_mode = 0
        args.chapter_idx = None
        args.mute_bgm = 0
        return cmd_play(args)
    if args.cmd == "playground":
        m = str(args.map).lower()
        ch_idx = CHAPTER_PRESETS.get(m, int(m) if m.isdigit() else 0)
        if not args.headless and not args.game_only:
            cfg = load_debug_cfg()
            cfg["boot_mode"] = 1
            cfg["playground_chapter"] = ch_idx
            cfg["mute_bgm"] = 1
            save_debug_cfg(cfg)
            return subprocess.run(
                ["/usr/bin/python3", str(ROOT / "scripts" / "fe5e_studio.py"), "--auto-playground"]
            ).returncode
        args.vanilla = False
        args.main_save = False
        args.boot_mode = 1
        args.chapter_idx = ch_idx
        args.mute_bgm = 1
        return cmd_play(args)
    if args.cmd == "devmenu":
        args.vanilla = False
        args.main_save = False
        args.boot_mode = 2
        args.chapter_idx = None
        return cmd_play(args)
    if args.cmd == "saves":
        return cmd_saves(args)
    if args.cmd == "trace":
        return cmd_trace(args.category, follow=not args.no_follow)
    if args.cmd == "smoke":
        return cmd_smoke()
    if args.cmd == "test":
        return cmd_test()
    if args.cmd == "build":
        return cmd_build(force=args.force)
    if args.cmd == "ghidra":
        return subprocess.run([str(ROOT / "scripts" / "launch_ghidra.sh")]).returncode
    return 0


if __name__ == "__main__":
    sys.exit(main())
