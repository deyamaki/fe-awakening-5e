#!/usr/bin/env python3
"""
Fire Emblem: Awakening 5e — High-Res GTK 4.0 Creative Mode, Character Creator & Debug Studio.

Paired with zakuro in clean 1-screen PC mode (--layout top --top-shape 16:9) so the top
screen is 100% pure gameplay (Fight/Wait UI, 3D cursor, grid, SFX) while this rich mouse +
keyboard Creative Mode window acts as an upgraded high-res PC bottom screen:

  Tab 1: Creative Mode — Interactive Drag-and-Drop Map Canvas + Full Character Creator
         - Click & drag any unit live across the 3D map (50 Hz live bridge)
         - Click tile to spawn, right-click unit to remove/stow
         - Real extracted Awakening character portraits (128x128 PNG)
         - Fuzzy-searchable pickers for all 57 Characters, 83 Classes, 202 Items/Weapons
           (with custom durability), and 103 Skills/Moves (with full descriptions)
         - Direct sliders + numeric spinners for HP, Str, Mag, Skl, Spd, Lck, Def, Res
           with live 5e AC / Attack Bonus / Initiative / Spell Save DC preview
         - Default vanilla characters, 5e/BG3 archetypes, Start From Scratch,
           plus Save/Load Custom Character & Full Squad Presets!

  Tab 2: Live 5e Debug Controls & Searchable Combat / RNG Telemetry Log
"""
import argparse
import json
import math
import subprocess
import sys
import time
from pathlib import Path

import gi
gi.require_version("Gtk", "4.0")
from gi.repository import Gdk, GLib, Gtk, Pango

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "work"
CATALOG_PATH = WORK / "game_catalog.json"
PORTRAITS_DIR = WORK / "portraits"
LIVE_UNITS_PATH = WORK / "live_units.json"
UNIT_CMD_PATH = WORK / "unit_commands.txt"
LATEST_LOG_PATH = WORK / "logs" / "latest.jsonl"
PRESETS_DIR = WORK / "unit_presets"
SQUADS_DIR = WORK / "squad_presets"
FE5E_BIN = ROOT / "fe5e"

sys.path.insert(0, str(ROOT / "scripts"))
import fe5e_launcher as launcher  # noqa: E402

STAT_NAMES = ["Max HP", "Str", "Mag", "Skl", "Spd", "Lck", "Def", "Res"]
STAT_MAX = [80, 50, 50, 50, 50, 50, 50, 50]
WRANK_NAMES = ["Sword", "Lance", "Axe", "Bow", "Tome", "Staff"]
WRANK_LABELS = ["— (0)", "E (1)", "D (16)", "C (36)", "B (61)", "A (91)"]
WRANK_VALUES = [0, 1, 16, 36, 61, 91]


def wexp_to_rank_idx(val: int) -> int:
    if val >= 91:
        return 5
    if val >= 61:
        return 4
    if val >= 36:
        return 3
    if val >= 16:
        return 2
    if val >= 1:
        return 1
    return 0

BUILTIN_ARCHETYPES = [
    {
        "name": "[5e Enemy] Goblin Brigand",
        "faction": 1, "person_idx": 3, "portrait": "FID_賊", "job_name": "Barbarian (M)",
        "level": 2, "hp": 22, "stats": [22, 9, 0, 6, 7, 3, 5, 1],
        "items": [("Iron Axe", 45), ("Hand Axe", 25)],
        "skills": ["Gamble", "HP +5"],
    },
    {
        "name": "[5e Enemy] Heavy Armor Knight",
        "faction": 1, "person_idx": 11, "portrait": "FID_アーマーナイト", "job_name": "Knight (M)",
        "level": 4, "hp": 28, "stats": [28, 11, 0, 7, 4, 4, 14, 2],
        "items": [("Steel Lance", 35), ("Javelin", 25)],
        "skills": ["Defense +2", "Pavise"],
    },
    {
        "name": "[5e Enemy] Dark Mage",
        "faction": 1, "person_idx": 24, "portrait": "FID_ダークマージ", "job_name": "Dark Mage (M)",
        "level": 4, "hp": 23, "stats": [23, 1, 12, 8, 8, 4, 5, 10],
        "items": [("Flux", 45), ("Nosferatu", 20)],
        "skills": ["Hex", "Anathema"],
    },
    {
        "name": "[5e Enemy] Boss Champion",
        "faction": 1, "person_idx": 13, "portrait": "FID_004_ボス", "job_name": "Hero (M)",
        "level": 8, "hp": 42, "stats": [42, 16, 3, 14, 13, 8, 13, 7],
        "items": [("Silver Sword", 30), ("Killing Edge", 30)],
        "skills": ["Sol", "Luna", "Vantage"],
    },
    {
        "name": "[5e Player] Paladin Chrom",
        "faction": 0, "person_idx": 3, "portrait": "FID_クロム", "job_name": "Great Lord (M)",
        "level": 5, "hp": 32, "stats": [32, 14, 2, 12, 12, 10, 11, 5],
        "items": [("Falchion", 0), ("Silver Sword", 30), ("Vulnerary", 3)],
        "skills": ["Aether", "Dual Strike+", "Charm"],
    },
    {
        "name": "[5e Player] Wizard Robin",
        "faction": 0, "person_idx": 0, "portrait": "FID_マイユニ男", "job_name": "Grandmaster (M)",
        "level": 5, "hp": 28, "stats": [28, 8, 15, 11, 11, 8, 8, 11],
        "items": [("Elthunder", 35), ("Arcfire", 30), ("Iron Sword", 50)],
        "skills": ["Ignis", "Veteran", "Solidarity"],
    },
    {
        "name": "[5e Player] Cleric Lissa",
        "faction": 0, "person_idx": 4, "portrait": "FID_リズ", "job_name": "War Cleric",
        "level": 5, "hp": 26, "stats": [26, 7, 13, 9, 11, 14, 7, 13],
        "items": [("Heal", 30), ("Mend", 20), ("Bolt Axe", 25)],
        "skills": ["Miracle", "Healtouch", "Renewal"],
    },
]


HEAVY_JOBS = {10, 11, 12, 13, 14, 15, 16, 17, 76, 78}
UNARMORED_DEF_JOBS = {18, 24, 68, 69, 70}
LIGHT_JOBS = {22, 23, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 51, 58, 67, 77}
ROBE_JOBS = {52, 53, 54, 55, 56, 57, 61, 62, 65, 66}
PROMOTED_JOBS = {
    2, 3, 6, 7, 12, 13, 14, 15, 16, 17, 24, 25, 26, 27, 28, 29, 30, 31,
    36, 37, 38, 39, 40, 41, 43, 44, 47, 48, 49, 50, 58, 59, 60, 61, 62,
    63, 64, 65, 66, 75, 76, 78,
}


def fe5e_job_armor_tier(job_idx: int) -> str:
    if job_idx in HEAVY_JOBS:
        return "Heavy"
    if job_idx in UNARMORED_DEF_JOBS:
        return "UnarmoredDef"
    if job_idx in LIGHT_JOBS:
        return "Light"
    if job_idx in ROBE_JOBS:
        return "Robes"
    return "Medium"


def fe5e_stat_to_mod(stat: int) -> int:
    if stat <= 20:
        return int((stat - 6) / 3)
    return 4 + int((stat - 20) / 5)


def fe5e_prof(level: int, promoted: bool = False) -> int:
    eff = level + (10 if promoted else 0)
    if eff < 5:
        return 2
    if eff < 9:
        return 3
    if eff < 13:
        return 4
    if eff < 17:
        return 5
    return 6


def fe5e_preview_card(level: int, stats: list[int], is_magic: bool = False, job_idx: int = 0) -> str:
    hp, str_, mag, skl, spd, lck, def_, res = stats
    promoted = job_idx in PROMOTED_JOBS
    tier = fe5e_job_armor_tier(job_idx)
    prof = fe5e_prof(level, promoted)
    dex_mod = fe5e_stat_to_mod(spd)
    def_mod = fe5e_stat_to_mod(def_)

    if tier == "Heavy":
        ac = (14 + ((def_ - 8) // 3 if def_ > 8 else 0)) if def_ <= 20 else (18 + (def_ - 20) // 5)
    elif tier == "Medium":
        arm_base = min(17, 12 + ((def_ - 6) // 4 if def_ > 6 else 0))
        ac = arm_base + max(0, min(2, dex_mod))
    elif tier == "Light":
        ac = (12 if promoted else 11) + dex_mod
    elif tier == "Robes":
        ac = 10 + dex_mod
    else:  # UnarmoredDef (Barbarian/Beast)
        ac = 10 + max(0, dex_mod) + max(0, def_mod)
    ac = max(8, min(30, ac))

    primary = mag if is_magic else str_
    atk_bonus = prof + fe5e_stat_to_mod(primary) + int(fe5e_stat_to_mod(skl) / 2)
    luck_tag = "  │  🍀 Lucky (Reroll 1s)" if lck >= 15 else ""
    return (
        f"BG3 5e  │  AC: {ac} ({tier})  │  Prof: +{prof}  │  Atk: {atk_bonus:+d}  │  "
        f"Init: {dex_mod:+d}  │  Save DC: {8 + prof + fe5e_stat_to_mod(mag)}{luck_tag}"
    )


def send_bridge_commands(lines: list[str]):
    """Atomically write one or more commands to work/unit_commands.txt (polled at 50 Hz)."""
    UNIT_CMD_PATH.parent.mkdir(parents=True, exist_ok=True)
    tmp = UNIT_CMD_PATH.with_suffix(".txt.tmp")
    tmp.write_text("\n".join(lines) + "\n")
    tmp.replace(UNIT_CMD_PATH)


class SearchPickerDialog(Gtk.Window):
    """Reusable fuzzy-searchable modal picker for Characters, Classes, Items, Skills, or Presets."""

    def __init__(self, parent, title: str, entries: list[tuple[str, str, str | None, object]], on_pick):
        super().__init__(title=title, transient_for=parent, modal=True)
        self.set_default_size(560, 600)
        self._entries = entries
        self._on_pick = on_pick

        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        box.set_margin_top(12); box.set_margin_bottom(12)
        box.set_margin_start(12); box.set_margin_end(12)
        self.set_child(box)

        self.search = Gtk.SearchEntry()
        self.search.set_placeholder_text(f"Type to search {title.lower()}... (Enter or double-click to select)")
        self.search.connect("search-changed", self._rebuild)
        self.search.connect("activate", self._pick_first)
        box.append(self.search)

        self.count_lbl = Gtk.Label(label="", xalign=0)
        self.count_lbl.add_css_class("dim-label")
        box.append(self.count_lbl)

        sw = Gtk.ScrolledWindow()
        sw.set_vexpand(True)
        box.append(sw)

        self.listbox = Gtk.ListBox()
        self.listbox.set_selection_mode(Gtk.SelectionMode.SINGLE)
        self.listbox.connect("row-activated", self._on_activate)
        sw.set_child(self.listbox)

        self._row_payloads: dict[Gtk.ListBoxRow, object] = {}
        self._first_row: Gtk.ListBoxRow | None = None
        self._rebuild(self.search)
        self.search.grab_focus()

    def _rebuild(self, entry):
        q = entry.get_text().strip().lower()
        terms = q.split() if q else []
        while True:
            row = self.listbox.get_row_at_index(0)
            if row is None:
                break
            self.listbox.remove(row)
        self._row_payloads.clear()
        self._first_row = None

        shown = 0
        total_match = 0
        for label, sub, icon_path, payload in self._entries:
            hay = f"{label} {sub}".lower()
            if terms and not all(t in hay for t in terms):
                continue
            total_match += 1
            if shown >= 260:
                continue
            row = Gtk.ListBoxRow()
            hbox = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10)
            hbox.set_margin_top(5); hbox.set_margin_bottom(5)
            hbox.set_margin_start(8); hbox.set_margin_end(8)

            if icon_path and Path(icon_path).exists():
                pic = Gtk.Picture.new_for_filename(icon_path)
                pic.set_size_request(36, 36)
                pic.set_can_shrink(True)
                hbox.append(pic)

            vbox = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
            l1 = Gtk.Label(label=label, xalign=0)
            l1.add_css_class("heading")
            vbox.append(l1)
            if sub:
                l2 = Gtk.Label(label=sub, xalign=0)
                l2.add_css_class("dim-label")
                l2.set_wrap(True)
                vbox.append(l2)
            hbox.append(vbox)
            row.set_child(hbox)
            self.listbox.append(row)
            self._row_payloads[row] = payload
            if self._first_row is None:
                self._first_row = row
            shown += 1

        self.count_lbl.set_label(f"Showing {shown} of {total_match} matching entries")

    def _pick_first(self, _entry):
        if self._first_row is not None:
            self._on_activate(self.listbox, self._first_row)

    def _on_activate(self, _lb, row):
        payload = self._row_payloads.get(row)
        if payload is not None:
            self._on_pick(payload)
        self.close()


class Fe5eCreativeStudioWindow(Gtk.ApplicationWindow):
    def __init__(self, app, auto_launch_playground: bool = False):
        super().__init__(application=app, title="FE: Awakening 5e — Creative Mode")
        self.set_default_size(840, 820)
        self.set_size_request(460, 480)

        self.game_proc: subprocess.Popen | None = None
        self.catalog = self._load_catalog()
        self.cfg = launcher.load_debug_cfg()

        # Live map state
        self.map_w = 32
        self.map_h = 32
        self.cursor_x = 7
        self.cursor_y = 9
        self.live_units: list[dict] = []
        self.selected_ptr: int = 0
        self.map_tool: str = "drag"  # "drag", "spawn", "delete"
        self.dragging_unit: dict | None = None
        self.drag_last_tile: tuple[int, int] = (-1, -1)
        self.last_drag_send: float = 0.0
        self.hover_tile: tuple[int, int] = (-1, -1)

        # Log state
        self.log_pos = 0
        self.log_paused = False
        self.log_cat_filter = "ALL"

        # Character Creator state
        self._suppress_slider_sync = False
        self.cur_person = self._person_by_idx(3)  # Chrom default
        self.cur_portrait_override: str | None = None
        self.cur_job = self._job_by_idx(0)        # Lord (M) default
        self.cur_items = [
            self._find_item("Iron Sword"),
            self._find_item("Vulnerary"),
            self._find_item("(Unarmed)"),
            self._find_item("(Unarmed)"),
            self._find_item("(Unarmed)"),
        ]
        self.cur_uses = [50, 3, 0, 0, 0]
        self.cur_equip_slot: int = 0
        self._suppress_equip_sync = False
        self.cur_skills = [
            self._find_skill("Dual Strike+"),
            self._find_skill("(No skills)"),
            self._find_skill("(No skills)"),
            self._find_skill("(No skills)"),
            self._find_skill("(No skills)"),
        ]
        # Default all 6 weapon ranks to A (91) so spawned characters can equip any tier weapon immediately
        self.cur_wranks = [91, 91, 91, 91, 91, 91]
        self._suppress_wrank_sync = False

        self._apply_css()
        self._build_ui()
        self._refresh_creator_ui()

        GLib.timeout_add(160, self._poll_live_state)
        if auto_launch_playground:
            GLib.idle_add(self._auto_boot_once)

    def _auto_boot_once(self) -> bool:
        self._launch_game("playground")
        return False

    def _load_catalog(self) -> dict:
        if not CATALOG_PATH.exists():
            subprocess.run(
                [str(ROOT / ".venv/bin/python"), str(ROOT / "scripts/extract_game_catalog.py")],
                check=False,
            )
        if not PORTRAITS_DIR.exists() or not any(PORTRAITS_DIR.glob("*.png")):
            subprocess.run(
                [str(ROOT / ".venv/bin/python"), str(ROOT / "scripts/extract_portraits.py")],
                check=False,
            )
        if CATALOG_PATH.exists():
            return json.loads(CATALOG_PATH.read_text())
        return {"chapters": [], "persons": [], "jobs": [], "items": [], "skills": []}

    def _person_by_idx(self, idx: int) -> dict:
        persons = self.catalog.get("persons", [])
        if 0 <= idx < len(persons):
            return persons[idx]
        return {"index": 0, "person_id": 0, "name": "Robin (M)", "portrait": "FID_マイユニ男"}

    def _job_by_idx(self, idx: int) -> dict:
        jobs = self.catalog.get("jobs", [])
        if 0 <= idx < len(jobs):
            return jobs[idx]
        return {"index": 0, "job_id": 0, "name": "Lord (M)", "base_name": "Lord"}

    def _find_job(self, name: str) -> dict:
        low = name.lower()
        for j in self.catalog.get("jobs", []):
            if j["name"].lower() == low or j.get("base_name", "").lower() == low:
                return j
        return self._job_by_idx(0)

    def _find_item(self, name: str) -> dict:
        low = name.lower()
        for it in self.catalog.get("items", []):
            if it["name"].lower() == low:
                return it
        return {"index": 0, "item_id": 0, "name": "(Unarmed)", "might": 0, "hit": 0, "crit": 0, "uses": 0}

    def _find_item_by_id(self, item_id: int) -> dict:
        if item_id == 0:
            return self._find_item("(Unarmed)")
        for it in self.catalog.get("items", []):
            if it["item_id"] == item_id:
                return it
        return {"index": 0, "item_id": item_id, "name": f"Item #{item_id}", "might": 0, "hit": 0, "crit": 0, "uses": 30}

    def _find_skill(self, name: str) -> dict:
        low = name.lower()
        for sk in self.catalog.get("skills", []):
            if sk["name"].lower() == low:
                return sk
        return {"index": 0, "skill_id": 0, "name": "(No skills)", "desc": ""}

    def _find_skill_by_id(self, skill_id: int) -> dict:
        if skill_id == 0:
            return self._find_skill("(No skills)")
        for sk in self.catalog.get("skills", []):
            if sk["skill_id"] == skill_id:
                return sk
        return {"index": 0, "skill_id": skill_id, "name": f"Skill #{skill_id}", "desc": ""}

    def _portrait_path(self, person: dict, override_fid: str | None = None) -> str | None:
        fid = override_fid or person.get("portrait", "")
        if not fid:
            if person.get("index") == 0:
                fid = "FID_マイユニ男"
            elif person.get("index") == 1:
                fid = "FID_マイユニ女"
        if fid:
            p = PORTRAITS_DIR / f"{fid}.png"
            if p.exists():
                return str(p)
        return None

    def _apply_css(self):
        css = b"""
        window { background-color: #13161f; color: #e8ecf5; }
        .card { background-color: #1c202e; border-radius: 10px; padding: 10px; border: 1px solid #2b3248; }
        .accent-bar { background-color: #1f2842; border-radius: 8px; padding: 8px 12px; border: 1px solid #4269f5; }
        .title-lbl { font-size: 14px; font-weight: 700; color: #f6f8ff; }
        .section-lbl { font-size: 12px; font-weight: 700; color: #9cb4f7; letter-spacing: 0.4px; }
        .mono { font-family: monospace; font-size: 12px; }
        button.suggested-action { background: #3b63f6; color: white; font-weight: 700; }
        button.destructive-action { background: #c93b3b; color: white; font-weight: 700; }
        button.tool-active { background: #2d59e8; color: white; font-weight: 700; border: 1px solid #88aaff; }
        button.equip-active { background: #1f7a3e; color: white; font-weight: 700; border: 1px solid #68e08e; }
        """
        prov = Gtk.CssProvider()
        prov.load_from_data(css)
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(), prov, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        )

    def _build_ui(self):
        hb = Gtk.HeaderBar()
        self.set_titlebar(hb)

        self.status_lbl = Gtk.Label(label="● Idle", xalign=0)
        self.status_lbl.set_ellipsize(Pango.EllipsizeMode.END)
        self.status_lbl.set_max_width_chars(30)
        hb.pack_start(self.status_lbl)

        self.btn_sfx_quick = Gtk.ToggleButton(label="🔇 SFX Only")
        self.btn_sfx_quick.set_tooltip_text("Mute BGM music while keeping all sound effects")
        self.btn_sfx_quick.set_active(bool(self.cfg.get("mute_bgm", 1)))
        self.btn_sfx_quick.connect("toggled", self._on_sfx_quick_toggle)
        hb.pack_end(self.btn_sfx_quick)

        btn_stop = Gtk.Button(label="■")
        btn_stop.set_tooltip_text("Stop running game")
        btn_stop.connect("clicked", lambda _b: self._stop_game())
        hb.pack_end(btn_stop)

        btn_dm = Gtk.Button(label="⚙ Dev")
        btn_dm.set_tooltip_text("Launch IS built-in Developer Title Menu")
        btn_dm.connect("clicked", lambda _b: self._launch_game("devmenu"))
        hb.pack_end(btn_dm)

        btn_pg = Gtk.Button(label="▶ Sandbox")
        btn_pg.set_tooltip_text("Launch 1-Screen Flat Creative Sandbox")
        btn_pg.add_css_class("suggested-action")
        btn_pg.connect("clicked", lambda _b: self._launch_game("playground"))
        hb.pack_end(btn_pg)

        self.nb = Gtk.Notebook()
        self.set_child(self.nb)

        self.nb.append_page(self._build_tab_creative(), Gtk.Label(label="1. Creative Mode & Creator"))
        self.nb.append_page(self._build_tab_debug_and_log(), Gtk.Label(label="2. 5e Debug & Log"))

    # =========================================================================
    # TAB 1: Responsive Vertical Layout (Tiled-Window Friendly!)
    #   Top Pane    : Interactive Drag-and-Drop Tactical Map Canvas
    #   Bottom Pane : Full Scrollable Searchable Character Creator
    # =========================================================================
    def _build_tab_creative(self) -> Gtk.Widget:
        paned = Gtk.Paned(orientation=Gtk.Orientation.VERTICAL)
        paned.set_margin_top(6); paned.set_margin_bottom(6)
        paned.set_margin_start(6); paned.set_margin_end(6)
        paned.set_position(330)
        paned.set_resize_start_child(True)
        paned.set_shrink_start_child(True)
        paned.set_resize_end_child(True)
        paned.set_shrink_end_child(True)

        # ---------------- TOP PANE: Interactive Tactical Map Canvas ----------------
        top = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        top.add_css_class("card")
        paned.set_start_child(top)

        top_bar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        self.btn_tool_drag = Gtk.Button(label="✋ Drag")
        self.btn_tool_spawn = Gtk.Button(label="✚ Spawn")
        self.btn_tool_del = Gtk.Button(label="🗑 Del")
        self.btn_tool_drag.connect("clicked", lambda _b: self._set_map_tool("drag"))
        self.btn_tool_spawn.connect("clicked", lambda _b: self._set_map_tool("spawn"))
        self.btn_tool_del.connect("clicked", lambda _b: self._set_map_tool("delete"))
        for b in (self.btn_tool_drag, self.btn_tool_spawn, self.btn_tool_del):
            b.set_hexpand(True)
            top_bar.append(b)
        for lbl, cmd in [("Flat", ["FLATTEN"]), ("1v1", ["RESET1V1"]), ("❤ All", ["HEAL 0"])]:
            b = Gtk.Button(label=lbl)
            b.connect("clicked", lambda _b, c=cmd, name=lbl: self._send_quick_map_cmd(c, name))
            top_bar.append(b)
        top.append(top_bar)
        self._update_tool_buttons()

        self.map_canvas = Gtk.DrawingArea()
        self.map_canvas.set_hexpand(True)
        self.map_canvas.set_vexpand(True)
        self.map_canvas.set_content_width(260)
        self.map_canvas.set_content_height(210)
        self.map_canvas.set_draw_func(self._draw_map_canvas)

        drag_ctrl = Gtk.GestureDrag()
        drag_ctrl.set_button(1)
        drag_ctrl.connect("drag-begin", self._on_map_drag_begin)
        drag_ctrl.connect("drag-update", self._on_map_drag_update)
        drag_ctrl.connect("drag-end", self._on_map_drag_end)
        self.map_canvas.add_controller(drag_ctrl)

        rclick = Gtk.GestureClick()
        rclick.set_button(3)
        rclick.connect("pressed", self._on_map_right_click)
        self.map_canvas.add_controller(rclick)

        motion = Gtk.EventControllerMotion()
        motion.connect("motion", self._on_map_hover)
        self.map_canvas.add_controller(motion)

        top.append(self.map_canvas)

        squad_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        self.map_status_lbl = Gtk.Label(label="Drag unit = live move • Right-click = delete", xalign=0)
        self.map_status_lbl.add_css_class("mono")
        self.map_status_lbl.set_ellipsize(Pango.EllipsizeMode.END)
        self.map_status_lbl.set_hexpand(True)
        squad_row.append(self.map_status_lbl)

        self.entry_squad_name = Gtk.Entry()
        self.entry_squad_name.set_placeholder_text("Squad name...")
        self.entry_squad_name.set_width_chars(12)
        squad_row.append(self.entry_squad_name)

        b_save_sq = Gtk.Button(label="💾")
        b_save_sq.set_tooltip_text("Save current map squad layout")
        b_save_sq.connect("clicked", self._save_squad_preset)
        squad_row.append(b_save_sq)

        b_load_sq = Gtk.Button(label="📂 Squad")
        b_load_sq.set_tooltip_text("Load a saved squad layout")
        b_load_sq.connect("clicked", self._open_squad_picker)
        squad_row.append(b_load_sq)
        top.append(squad_row)

        # ---------------- BOTTOM PANE: Full Searchable Character Creator ----------------
        sw_right = Gtk.ScrolledWindow()
        sw_right.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        sw_right.set_hexpand(True)
        sw_right.set_vexpand(True)
        paned.set_end_child(sw_right)

        right = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        right.add_css_class("card")
        sw_right.set_child(right)

        # Quick Load / Templates Grid (2x2 so it never overflows narrow tiled windows!)
        tpl_grid = Gtk.Grid(column_spacing=6, row_spacing=4)
        tpl_grid.set_column_homogeneous(True)
        b_vanilla = Gtk.Button(label="🔍 Game Character")
        b_vanilla.connect("clicked", self._open_vanilla_template_picker)
        b_arch = Gtk.Button(label="⚔ 5e / Saved Preset")
        b_arch.connect("clicked", self._open_preset_picker)
        b_scratch = Gtk.Button(label="✨ From Scratch")
        b_scratch.connect("clicked", self._reset_from_scratch)
        b_newmode = Gtk.Button(label="✚ New Spawn Mode")
        b_newmode.connect("clicked", self._detach_selected_unit)
        tpl_grid.attach(b_vanilla, 0, 0, 1, 1)
        tpl_grid.attach(b_arch, 1, 0, 1, 1)
        tpl_grid.attach(b_scratch, 0, 1, 1, 1)
        tpl_grid.attach(b_newmode, 1, 1, 1, 1)
        right.append(tpl_grid)

        # Portrait + Core Identity Section
        id_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10)
        right.append(id_row)

        portrait_frame = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=3)
        self.portrait_pic = Gtk.Picture()
        self.portrait_pic.set_size_request(84, 84)
        self.portrait_pic.set_can_shrink(True)
        portrait_frame.append(self.portrait_pic)

        self.target_badge = Gtk.Label(label="NEW SPAWN")
        self.target_badge.add_css_class("mono")
        portrait_frame.append(self.target_badge)
        id_row.append(portrait_frame)

        id_grid = Gtk.Grid(column_spacing=6, row_spacing=5)
        id_grid.set_hexpand(True)
        id_row.append(id_grid)

        id_grid.attach(Gtk.Label(label="Char:", xalign=0), 0, 0, 1, 1)
        self.btn_pick_person = Gtk.Button(label="Chrom")
        self.btn_pick_person.set_hexpand(True)
        self.btn_pick_person.connect("clicked", self._open_person_picker)
        id_grid.attach(self.btn_pick_person, 1, 0, 3, 1)

        id_grid.attach(Gtk.Label(label="Class:", xalign=0), 0, 1, 1, 1)
        self.btn_pick_job = Gtk.Button(label="Lord (M)")
        self.btn_pick_job.set_hexpand(True)
        self.btn_pick_job.connect("clicked", self._open_job_picker)
        id_grid.attach(self.btn_pick_job, 1, 1, 3, 1)

        id_grid.attach(Gtk.Label(label="Team:", xalign=0), 0, 2, 1, 1)
        self.dd_faction = Gtk.DropDown.new_from_strings(["Player", "Enemy", "Ally"])
        self.dd_faction.set_selected(1)
        self.dd_faction.set_hexpand(True)
        id_grid.attach(self.dd_faction, 1, 2, 1, 1)

        lv_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        lv_box.append(Gtk.Label(label="Lv:"))
        self.spin_lv = Gtk.SpinButton.new_with_range(1, 30, 1)
        self.spin_lv.set_value(5)
        self.spin_lv.connect("value-changed", lambda _s: self._update_5e_preview())
        lv_box.append(self.spin_lv)
        id_grid.attach(lv_box, 2, 2, 2, 1)

        id_grid.attach(Gtk.Label(label="HP/XY:", xalign=0), 0, 3, 1, 1)
        xy_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        self.spin_hp = Gtk.SpinButton.new_with_range(1, 80, 1)
        self.spin_hp.set_value(24)
        self.spin_x = Gtk.SpinButton.new_with_range(0, 31, 1)
        self.spin_x.set_value(9)
        self.spin_y = Gtk.SpinButton.new_with_range(0, 31, 1)
        self.spin_y.set_value(7)
        xy_box.append(self.spin_hp)
        xy_box.append(Gtk.Label(label="X:"))
        xy_box.append(self.spin_x)
        xy_box.append(Gtk.Label(label="Y:"))
        xy_box.append(self.spin_y)
        id_grid.attach(xy_box, 1, 3, 3, 1)

        # Live 5e Preview Banner (wrapping cleanly on narrow widths!)
        self.preview_5e_lbl = Gtk.Label(label="", xalign=0)
        self.preview_5e_lbl.add_css_class("accent-bar")
        self.preview_5e_lbl.add_css_class("mono")
        self.preview_5e_lbl.set_wrap(True)
        right.append(self.preview_5e_lbl)

        # Direct Stat Allocation (Sliders + Spinners for all 8 stats!)
        st_lbl = Gtk.Label(label="DIRECT STAT ALLOCATION (Exact Effective Stats)", xalign=0)
        st_lbl.add_css_class("section-lbl")
        right.append(st_lbl)

        st_grid = Gtk.Grid(column_spacing=8, row_spacing=3)
        right.append(st_grid)

        self.stat_spins: list[Gtk.SpinButton] = []
        self.stat_scales: list[Gtk.Scale] = []
        defaults = [24, 10, 4, 8, 8, 5, 8, 4]
        for i, sname in enumerate(STAT_NAMES):
            col = (i % 2) * 3
            row = i // 2
            lbl = Gtk.Label(label=sname, xalign=0)
            lbl.set_width_chars(6)
            st_grid.attach(lbl, col, row, 1, 1)

            scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 1 if i == 0 else 0, STAT_MAX[i], 1)
            scale.set_draw_value(False)
            scale.set_hexpand(True)
            scale.set_value(defaults[i])
            st_grid.attach(scale, col + 1, row, 1, 1)

            spin = Gtk.SpinButton.new_with_range(1 if i == 0 else 0, STAT_MAX[i], 1)
            spin.set_value(defaults[i])
            st_grid.attach(spin, col + 2, row, 1, 1)

            scale.connect("value-changed", self._on_stat_scale_changed, i)
            spin.connect("value-changed", self._on_stat_spin_changed, i)
            self.stat_scales.append(scale)
            self.stat_spins.append(spin)

        # Weapon Proficiencies / Ranks (Unit+0xBE..+0xC3: Sword, Lance, Axe, Bow, Tome, Staff)
        wr_hdr = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        wr_lbl = Gtk.Label(label="WEAPON PROFICIENCY (Ranks — Equip High-Tier Items)", xalign=0)
        wr_lbl.add_css_class("section-lbl")
        wr_lbl.set_hexpand(True)
        wr_hdr.append(wr_lbl)
        b_all_a = Gtk.Button(label="All A")
        b_all_a.set_tooltip_text("Set all 6 weapon proficiencies to Rank A (91)")
        b_all_a.connect("clicked", lambda _b: self._set_all_wranks(91))
        wr_hdr.append(b_all_a)
        b_all_e = Gtk.Button(label="All E")
        b_all_e.set_tooltip_text("Set all 6 weapon proficiencies to Rank E (1)")
        b_all_e.connect("clicked", lambda _b: self._set_all_wranks(1))
        wr_hdr.append(b_all_e)
        right.append(wr_hdr)

        wr_grid = Gtk.Grid(column_spacing=8, row_spacing=4)
        right.append(wr_grid)
        self.wrank_drops: list[Gtk.DropDown] = []
        for idx, wname in enumerate(WRANK_NAMES):
            col = (idx % 3) * 2
            row = idx // 3
            lbl = Gtk.Label(label=f"{wname}:", xalign=0)
            wr_grid.attach(lbl, col, row, 1, 1)
            dd = Gtk.DropDown.new_from_strings(WRANK_LABELS)
            dd.set_selected(wexp_to_rank_idx(self.cur_wranks[idx]))
            dd.set_hexpand(True)
            dd.connect("notify::selected", self._on_wrank_changed, idx)
            wr_grid.attach(dd, col + 1, row, 1, 1)
            self.wrank_drops.append(dd)

        # Weapons & Items (full width — never cramped when tiled!)
        l_it = Gtk.Label(label="WEAPONS & ITEMS (5 Slots — Equip Toggle + Search All 202 + Uses)", xalign=0)
        l_it.add_css_class("section-lbl")
        right.append(l_it)

        self.equip_toggles: list[Gtk.ToggleButton] = []
        self.item_btns: list[Gtk.Button] = []
        self.use_spins: list[Gtk.SpinButton] = []
        for idx in range(5):
            r = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)

            eq_btn = Gtk.ToggleButton(label="Equip")
            eq_btn.set_tooltip_text("Toggle this slot equipped on the unit (sets Awakening's live equipped bit)")
            eq_btn.connect("toggled", self._on_equip_toggled, idx)
            r.append(eq_btn)

            btn = Gtk.Button(label=f"{idx + 1}: (Empty)")
            btn.set_hexpand(True)
            btn.connect("clicked", lambda _b, i=idx: self._open_item_picker(i))
            r.append(btn)

            uspin = Gtk.SpinButton.new_with_range(0, 99, 1)
            uspin.set_value(self.cur_uses[idx])
            uspin.set_tooltip_text("Durability / uses (0 = unbreakable)")
            uspin.connect("value-changed", lambda s, i=idx: self._on_use_changed(i, int(s.get_value())))
            r.append(uspin)

            b_clr = Gtk.Button(label="✕")
            b_clr.connect("clicked", lambda _b, i=idx: self._clear_item_slot(i))
            r.append(b_clr)

            right.append(r)
            self.equip_toggles.append(eq_btn)
            self.item_btns.append(btn)
            self.use_spins.append(uspin)

        # Skills / Moves (full width — never cramped when tiled!)
        l_sk = Gtk.Label(label="SKILLS & ABILITIES (5 Slots — Search All 103)", xalign=0)
        l_sk.add_css_class("section-lbl")
        right.append(l_sk)

        self.skill_btns: list[Gtk.Button] = []
        for idx in range(5):
            r = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
            btn = Gtk.Button(label=f"{idx + 1}: (No skills)")
            btn.set_hexpand(True)
            btn.connect("clicked", lambda _b, i=idx: self._open_skill_picker(i))
            r.append(btn)

            b_clr = Gtk.Button(label="✕")
            b_clr.connect("clicked", lambda _b, i=idx: self._clear_skill_slot(i))
            r.append(b_clr)

            right.append(r)
            self.skill_btns.append(btn)

        # Save Preset + Live Injection Actions (cleanly wrapped for tiled panes)
        save_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        self.entry_preset_name = Gtk.Entry()
        self.entry_preset_name.set_placeholder_text("Custom character preset name...")
        self.entry_preset_name.set_hexpand(True)
        save_row.append(self.entry_preset_name)

        b_save_char = Gtk.Button(label="💾 Save Preset")
        b_save_char.connect("clicked", self._save_char_preset)
        save_row.append(b_save_char)
        right.append(save_row)

        act_grid = Gtk.Grid(column_spacing=6, row_spacing=5)
        act_grid.set_column_homogeneous(True)
        self.btn_apply = Gtk.Button(label="⚡ Inject / Spawn Into Map")
        self.btn_apply.add_css_class("suggested-action")
        self.btn_apply.connect("clicked", lambda _b: self._apply_or_spawn(force_new=False))
        act_grid.attach(self.btn_apply, 0, 0, 2, 1)

        b_spawn_copy = Gtk.Button(label="✚ Spawn Copy")
        b_spawn_copy.connect("clicked", lambda _b: self._apply_or_spawn(force_new=True))
        b_heal_sel = Gtk.Button(label="❤ Heal/Refresh")
        b_heal_sel.connect("clicked", self._heal_selected_unit)
        b_del_sel = Gtk.Button(label="🗑 Delete")
        b_del_sel.add_css_class("destructive-action")
        b_del_sel.connect("clicked", self._delete_selected_unit)
        act_row2 = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        for b in (b_spawn_copy, b_heal_sel, b_del_sel):
            b.set_hexpand(True)
            act_row2.append(b)
        act_grid.attach(act_row2, 0, 1, 2, 1)
        right.append(act_grid)

        self.inject_status = Gtk.Label(label="", xalign=0)
        self.inject_status.add_css_class("mono")
        self.inject_status.set_wrap(True)
        right.append(self.inject_status)

        return paned

    # =========================================================================
    # TAB 2: Live 5e Debug Controls & Combat / RNG Telemetry Log (Vertical Split)
    # =========================================================================
    def _build_tab_debug_and_log(self) -> Gtk.Widget:
        paned = Gtk.Paned(orientation=Gtk.Orientation.VERTICAL)
        paned.set_margin_top(6); paned.set_margin_bottom(6)
        paned.set_margin_start(6); paned.set_margin_end(6)
        paned.set_position(340)

        # Top: Scrollable Launcher & Hot-Reload 5e Debug Overrides
        sw_top = Gtk.ScrolledWindow()
        sw_top.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        paned.set_start_child(sw_top)

        left = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=7)
        left.add_css_class("card")
        sw_top.set_child(left)

        t1 = Gtk.Label(label="Sandbox Boot & Audio / Controller Settings", xalign=0)
        t1.add_css_class("title-lbl")
        left.append(t1)

        ch_names = [f"[{c['index']:02d}] {c['id']} — {c['name']}" for c in self.catalog.get("chapters", [])]
        self.ch_drop = Gtk.DropDown.new_from_strings(ch_names or ["[00] CID_000 — Flat Sandbox (92 Units)"])
        sel_ch = self.cfg.get("playground_chapter", 0)
        if sel_ch < len(ch_names):
            self.ch_drop.set_selected(sel_ch)
        self.ch_drop.connect("notify::selected", lambda d, _: self._set_cfg("playground_chapter", int(d.get_selected())))
        left.append(self.ch_drop)

        self.chk_pc = Gtk.CheckButton(label="1-Screen PC Mode (Top 16:9 — Recommended)")
        self.chk_pc.set_active(True)
        left.append(self.chk_pc)

        self.chk_swap = Gtk.CheckButton(label="Nintendo Switch Controller A/B Swap (A=East, B=South)")
        self.chk_swap.set_active(launcher.read_pad_ab_swap())
        self.chk_swap.connect("toggled", lambda c: launcher.ensure_zakuro_settings(switch_ab_swap=c.get_active()))
        left.append(self.chk_swap)

        self.chk_mute_bgm = Gtk.CheckButton(label="SFX Only — Mute All BGM Music (Keep Cursor/Battle SFX)")
        self.chk_mute_bgm.set_active(bool(self.cfg.get("mute_bgm", 1)))
        self.chk_mute_bgm.connect("toggled", self._on_mute_bgm_chk)
        left.append(self.chk_mute_bgm)

        btn_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        b_norm = Gtk.Button(label="Play Normal (Title)")
        b_norm.connect("clicked", lambda _b: self._launch_game("play"))
        btn_row.append(b_norm)
        b_build = Gtk.Button(label="Rebuild Mod (.so)")
        b_build.connect("clicked", self._on_rebuild_clicked)
        btn_row.append(b_build)
        left.append(btn_row)

        left.append(Gtk.Separator(orientation=Gtk.Orientation.HORIZONTAL))

        t2 = Gtk.Label(label="Live Hot-Reload 5e Debug Overrides", xalign=0)
        t2.add_css_class("title-lbl")
        left.append(t2)

        self.dd_lvl = Gtk.DropDown.new_from_strings(["0: OFF", "1: ERROR", "2: INFO", "3: TRACE (Max)"])
        self.dd_lvl.set_selected(self.cfg["log_level"])
        self.dd_lvl.connect("notify::selected", lambda d, _: self._set_cfg("log_level", d.get_selected()))
        left.append(self._labeled_row("Log Level:", self.dd_lvl))

        self.dd_rng = Gtk.DropDown.new_from_strings(["0: OFF", "1: COMBAT ONLY", "2: ALL RNG"])
        self.dd_rng.set_selected(self.cfg["trace_rng"])
        self.dd_rng.connect("notify::selected", lambda d, _: self._set_cfg("trace_rng", d.get_selected()))
        left.append(self._labeled_row("RNG Trace:", self.dd_rng))

        self.dd_wt = Gtk.DropDown.new_from_strings([
            "0: OFF (Neutral)",
            "1: ADV / DIS (Aggressive 2d20)",
            "2: +2 / -2 ATK (BG3 Style)",
        ])
        self.dd_wt.set_selected(int(self.cfg.get("weapon_triangle_mode", 1)))
        self.dd_wt.set_tooltip_text("Live flip-flop: compare Aggressive WT Adv/Dis vs BG3-style ±2 Attack Roll in real time!")
        self.dd_wt.connect("notify::selected", lambda d, _: self._set_cfg("weapon_triangle_mode", d.get_selected()))
        left.append(self._labeled_row("Weapon Triangle:", self.dd_wt))

        self.dd_sup = Gtk.DropDown.new_from_strings([
            "0: AUTO (Live Rank)",
            "1: Force None (Unbonded)",
            "2: Force C Support",
            "3: Force B Support",
            "4: Force A Support",
            "5: Force S Support",
        ])
        self.dd_sup.set_selected(int(self.cfg.get("force_support_rank", 0)))
        self.dd_sup.set_tooltip_text("Override Pair-Up Support Rank live to test None/C/B/A/S passives & Dual DCs in Playground!")
        self.dd_sup.connect("notify::selected", lambda d, _: self._set_cfg("force_support_rank", d.get_selected()))
        left.append(self._labeled_row("Pair-Up Support:", self.dd_sup))

        self.dd_mode = Gtk.DropDown.new_from_strings(["0: AUTO", "1: FORCE NORMAL", "2: ADVANTAGE", "3: DISADVANTAGE"])
        self.dd_mode.set_selected(self.cfg["force_roll_mode"])
        self.dd_mode.connect("notify::selected", lambda d, _: self._set_cfg("force_roll_mode", d.get_selected()))
        left.append(self._labeled_row("5e Roll Mode:", self.dd_mode))

        self.spin_d20 = Gtk.SpinButton.new_with_range(0, 20, 1)
        self.spin_d20.set_value(self.cfg["force_d20"])
        self.spin_d20.connect("value-changed", lambda s: self._set_cfg("force_d20", int(s.get_value())))
        left.append(self._labeled_row("Force d20 (0=Rnd):", self.spin_d20))

        self.spin_hp_scale = Gtk.SpinButton.new_with_range(25, 100, 5)
        self.spin_hp_scale.set_value(int(self.cfg.get("hp_scale_pct", 60)))
        self.spin_hp_scale.set_tooltip_text("Scale unit Max HP pools to BG3 proportions (60% = 20 HP -> 12 HP; 100% = Vanilla FE)")
        self.spin_hp_scale.connect("value-changed", lambda s: self._set_cfg("hp_scale_pct", int(s.get_value())))
        left.append(self._labeled_row("Max HP Scale (%):", self.spin_hp_scale))

        self.dd_init_die = Gtk.DropDown.new_from_strings([
            "0: BG3 (1d4 + DEX Mod)",
            "1: 5e Tabletop (1d20 + DEX Mod)",
        ])
        self.dd_init_die.set_selected(int(self.cfg.get("initiative_die_mode", 0)))
        self.dd_init_die.connect("notify::selected", lambda d, _: self._set_cfg("initiative_die_mode", d.get_selected()))
        left.append(self._labeled_row("Initiative Die:", self.dd_init_die))

        for key, label in [
            ("enable_5e_hit_forecast", "Slice 1.1: 5e Armor Class & Forecast Hit% / Crit%"),
            ("enable_5e_attack_rolls", "Slice 1.2: Live 1d20 Attack Rolls (Replace 2RN Hit & Crit)"),
            ("enable_5e_damage_rolls", "Slice 1.3: Rolled Weapon Dice + Slayer Dice Damage"),
            ("enable_5e_forecast_ui", "Slice 1.4: In-Game Forecast Dice Range, ADV/DIS & Modifiers"),
            ("enable_5e_advantage", "Slice 1.5: Advantage / Disadvantage Triggers (Effective + WT)"),
            ("enable_5e_pairup", "Slice 1.5b: Class-Role Pair-Up Passives & d20 Dual Strike/Guard"),
            ("enable_5e_weapon_table", "Slice 1.6: Per-Weapon 5e Dice, Finesse/DEX & Damage Types"),
            ("enable_5e_item_text", "Slice 1.7: In-Game 5e Weapon Descriptions (Mess::Get)"),
            ("enable_5e_saves", "Slice 1.8: Spell Saving Throws (DEX/WIS) & Damage Resistances"),
            ("disable_spd_double", "Slice 1.9: Disable SPD >= +5 Double Attacks (Brave Kept)"),
            ("enable_5e_healing", "Slice 1.10: 5e Healing Staves & Potions Dice Rolls"),
            ("enable_5e_death_saves", "BG3: Downed State, Death Saving Throws & Help Revive"),
            ("enable_pairup_exp_share", "EXP: Pair-Up 50% Shared EXP (Level-Difference Scaled)"),
            ("enable_camp_catchup_exp", "EXP: Manual Camp Catch-Up ([Y] in Prep/Inventory -> Median - 2)"),
            ("disable_counterattacks", "Pillar 4: Remove Automatic Counterattacks (BG3 One-Sided)"),
            ("enable_5e_initiative", "Pillar 4: BG3 Initiative Turn Order (Replaces Phases)"),
            ("initiative_linked_turns", "Pillar 4: Linked / Shared Turns for Adjacent Allies"),
            ("initiative_aggro_only", "Pillar 4: BG3 Roll-on-Aggro (Hide Dormant Enemies Until Triggered)"),
            ("show_overworld_turn_nums", "Pillar 4: Overworld Turn Order # Badges on Map Units"),
            ("enable_5e_actions", "Pillar 4: BG3 Action / Bonus Action & Split Movement"),
            ("enable_promoted_extra_action", "Pillar 4: Master/Promoted Classes Get 2 Main Actions (Player & AI)"),
            ("actions_manual_end_turn", "Pillar 4: BG3 Manual End Turn (Keep Unit Active if Any Resource Left)"),
            ("separate_is_bonus_action", "Pillar 4: Separate Costs Bonus Action (Experimental; Off=Ends Both)"),
            ("enable_ai_bg3_actions", "Pillar 4: Enemy/Ally AI Uses BG3 Dash (2x Mov) & Bonus Potions"),
            ("enable_ai_personalities", "Pillar 4: BG3 AI Personalities (High Ground, Pinning, AI Disengage, Post-Attack Kite)"),
            ("enable_5e_reactions", "Pillar 4: BG3 Reactions (1/Round) & Opportunity Attacks"),
            ("enable_5e_bow_range", "Pillar 4: BG3 Bow Range (1-3 Standard, 1-4 Longbow; Point-Blank DIS)"),
            ("enable_5e_high_ground", "Pillar 3: BG3 High Ground (+2) / Low Ground (-2) on Ranged Attacks"),
            ("enable_free_camera", "Camera: 360° Free Tactical Cam (Right Stick Yaw/Pitch, R+RY Zoom, R3 Reset)"),
            ("enable_free_movement", "Pillar 3: BG3/FE Free Movement (Steerable Ghost, Curved Ribbon, Meters)"),
            ("trace_forecast", "Trace Battle Forecast (Hit / Damage / Crit)"),
            ("trace_strikes", "Trace Combat Strikes & HP Deltas"),
            ("shadow_5e", "Log 5e Attack Bonus vs AC Details"),
            ("dedupe_forecast", "Dedupe Repeated 60fps Forecast Logs"),
        ]:
            chk = Gtk.CheckButton(label=label)
            chk.set_active(bool(self.cfg.get(key, 1)))
            chk.connect("toggled", lambda c, k=key: self._set_cfg(k, 1 if c.get_active() else 0))
            left.append(chk)

        # Right: Live Searchable Combat & RNG Log
        right = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        right.add_css_class("card")
        paned.set_end_child(right)

        bar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        cats = ["ALL", "COMBAT", "FORECAST", "RNG", "UNIT", "MOVE", "DEBUG", "CORE"]
        dd = Gtk.DropDown.new_from_strings(cats)
        dd.connect("notify::selected", lambda d, _: setattr(self, "log_cat_filter", cats[d.get_selected()]))
        bar.append(dd)

        self.log_search = Gtk.SearchEntry()
        self.log_search.set_placeholder_text("Filter log text...")
        self.log_search.set_hexpand(True)
        bar.append(self.log_search)

        btn_clear = Gtk.Button(label="Clear")
        btn_clear.connect("clicked", lambda _b: self.log_buf.set_text(""))
        bar.append(btn_clear)

        chk_pause = Gtk.CheckButton(label="Pause")
        chk_pause.connect("toggled", lambda c: setattr(self, "log_paused", c.get_active()))
        bar.append(chk_pause)
        right.append(bar)

        sw = Gtk.ScrolledWindow()
        sw.set_vexpand(True)
        right.append(sw)

        self.log_view = Gtk.TextView()
        self.log_view.set_editable(False)
        self.log_view.set_wrap_mode(Gtk.WrapMode.WORD_CHAR)
        self.log_view.add_css_class("mono")
        self.log_buf = self.log_view.get_buffer()
        sw.set_child(self.log_view)

        return paned

    def _labeled_row(self, text: str, widget: Gtk.Widget) -> Gtk.Box:
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        lbl = Gtk.Label(label=text, xalign=0)
        lbl.set_width_chars(18)
        row.append(lbl)
        widget.set_hexpand(True)
        row.append(widget)
        return row

    # =========================================================================
    # Interactive Map Canvas Rendering & Mouse Drag/Spawn/Delete Handlers
    # =========================================================================
    def _map_geometry(self) -> tuple[float, float, float]:
        w = max(1, self.map_canvas.get_width())
        h = max(1, self.map_canvas.get_height())
        margin = 18.0
        cell = min((w - margin * 2) / self.map_w, (h - margin * 2) / self.map_h)
        cell = max(8.0, cell)
        x0 = (w - cell * self.map_w) * 0.5
        y0 = (h - cell * self.map_h) * 0.5
        return x0, y0, cell

    def _px_to_tile(self, px: float, py: float) -> tuple[int, int]:
        x0, y0, cell = self._map_geometry()
        tx = int(math.floor((px - x0) / cell))
        ty = int(math.floor((py - y0) / cell))
        if 0 <= tx < self.map_w and 0 <= ty < self.map_h:
            return tx, ty
        return -1, -1

    def _unit_at_tile(self, tx: int, ty: int) -> dict | None:
        for u in self.live_units:
            if u.get("visible", True) and u["x"] == tx and u["y"] == ty:
                return u
        return None

    def _draw_map_canvas(self, _area, cr, width, height):
        cr.set_source_rgb(0.08, 0.10, 0.15)
        cr.rectangle(0, 0, width, height)
        cr.fill()

        x0, y0, cell = self._map_geometry()
        gw, gh = cell * self.map_w, cell * self.map_h

        # Checkerboard flat plain grid
        for y in range(self.map_h):
            for x in range(self.map_w):
                if (x + y) % 2 == 0:
                    cr.set_source_rgb(0.14, 0.18, 0.24)
                else:
                    cr.set_source_rgb(0.12, 0.16, 0.22)
                cr.rectangle(x0 + x * cell, y0 + y * cell, cell, cell)
                cr.fill()

        # Subtle grid lines
        cr.set_source_rgba(0.32, 0.42, 0.56, 0.45)
        cr.set_line_width(1.0)
        for x in range(self.map_w + 1):
            px = x0 + x * cell
            cr.move_to(px, y0); cr.line_to(px, y0 + gh)
        for y in range(self.map_h + 1):
            py = y0 + y * cell
            cr.move_to(x0, py); cr.line_to(x0 + gw, py)
        cr.stroke()

        # Coordinate ticks every 4 tiles
        cr.set_source_rgba(0.65, 0.75, 0.90, 0.85)
        cr.set_font_size(9.5)
        for x in range(0, self.map_w, 4):
            cr.move_to(x0 + x * cell + 2, y0 - 4)
            cr.show_text(str(x))
        for y in range(0, self.map_h, 4):
            cr.move_to(max(2.0, x0 - 15), y0 + y * cell + cell * 0.7)
            cr.show_text(str(y))

        # Hover highlight
        hx, hy = self.hover_tile
        if 0 <= hx < self.map_w and 0 <= hy < self.map_h:
            if self.map_tool == "spawn":
                cr.set_source_rgba(0.20, 0.85, 0.45, 0.35)
            elif self.map_tool == "delete":
                cr.set_source_rgba(0.95, 0.25, 0.25, 0.35)
            else:
                cr.set_source_rgba(0.50, 0.75, 1.0, 0.25)
            cr.rectangle(x0 + hx * cell, y0 + hy * cell, cell, cell)
            cr.fill()

        # Live 3D Map Cursor highlight (bright yellow)
        if 0 <= self.cursor_x < self.map_w and 0 <= self.cursor_y < self.map_h:
            cr.set_source_rgba(1.0, 0.92, 0.28, 0.95)
            cr.set_line_width(2.2)
            cr.rectangle(x0 + self.cursor_x * cell + 1, y0 + self.cursor_y * cell + 1, cell - 2, cell - 2)
            cr.stroke()

        # Draw all visible units on the map
        for u in self.live_units:
            if not u.get("visible", True):
                continue
            ux, uy = u["x"], u["y"]
            if not (0 <= ux < self.map_w and 0 <= uy < self.map_h):
                continue

            fac = u["faction"]
            if fac == 0:
                cr.set_source_rgb(0.22, 0.52, 0.96)   # Player Blue
            elif fac == 1:
                cr.set_source_rgb(0.90, 0.26, 0.26)   # Enemy Red
            else:
                cr.set_source_rgb(0.18, 0.78, 0.42)   # Ally Green

            pad = max(1.5, cell * 0.1)
            rx, ry = x0 + ux * cell + pad, y0 + uy * cell + pad
            rw, rh = cell - pad * 2, cell - pad * 2
            cr.rectangle(rx, ry, rw, rh)
            cr.fill()

            # HP bar along bottom of token
            max_hp = max(1, u["stats"][0]) if u.get("stats") else max(1, u["hp"])
            hp_ratio = max(0.0, min(1.0, u["hp"] / max_hp))
            cr.set_source_rgb(0.08, 0.08, 0.10)
            cr.rectangle(rx, ry + rh - 3.0, rw, 3.0)
            cr.fill()
            cr.set_source_rgb(0.30, 0.95, 0.45)
            cr.rectangle(rx, ry + rh - 3.0, rw * hp_ratio, 3.0)
            cr.fill()

            # Short tag letter/slot
            pidx = u.get("person_idx", -1)
            tag = self._person_by_idx(pidx)["name"][:2].upper() if pidx >= 0 else f"{u.get('slot_id', 0)}"
            cr.set_source_rgb(1.0, 1.0, 1.0)
            cr.set_font_size(max(7.5, min(11.0, cell * 0.55)))
            cr.move_to(rx + 2, ry + rh * 0.65)
            cr.show_text(tag)

            # Selected outline
            if int(u["ptr"], 16) == self.selected_ptr:
                cr.set_source_rgb(1.0, 0.86, 0.20)
                cr.set_line_width(2.5)
                cr.rectangle(x0 + ux * cell + 0.5, y0 + uy * cell + 0.5, cell - 1, cell - 1)
                cr.stroke()

    def _on_map_hover(self, _ctrl, x, y):
        t = self._px_to_tile(x, y)
        if t != self.hover_tile:
            self.hover_tile = t
            self.map_canvas.queue_draw()

    def _on_map_drag_begin(self, _gesture, start_x, start_y):
        tx, ty = self._px_to_tile(start_x, start_y)
        if tx < 0:
            return
        self.spin_x.set_value(tx)
        self.spin_y.set_value(ty)
        u = self._unit_at_tile(tx, ty)

        if self.map_tool == "spawn":
            if u:
                self._load_live_unit_into_creator(u)
                self.map_status_lbl.set_label(f"Tile ({tx},{ty}) occupied — loaded unit into editor.")
            else:
                self._apply_or_spawn(force_new=True, override_xy=(tx, ty))
            return

        if self.map_tool == "delete":
            if u:
                send_bridge_commands([f"DELETE {int(u['ptr'], 16):08X}"])
                if int(u["ptr"], 16) == self.selected_ptr:
                    self._detach_selected_unit(None)
                self.map_status_lbl.set_label(f"Removed unit {u['ptr']} from ({tx},{ty})")
            return

        # Default: DRAG / SELECT tool
        if u:
            self._load_live_unit_into_creator(u)
            self.dragging_unit = u
            self.drag_last_tile = (tx, ty)
            self.map_status_lbl.set_label(f"Dragging unit {u['ptr']} from ({tx},{ty})...")
        else:
            self.dragging_unit = None
            send_bridge_commands([f"CURSOR {tx} {ty}"])
            self.cursor_x, self.cursor_y = tx, ty
            self.map_status_lbl.set_label(f"Moved 3D cursor to ({tx},{ty}) — coords set in Creator.")
            self.map_canvas.queue_draw()

    def _on_map_drag_update(self, gesture, off_x, off_y):
        if not self.dragging_unit or self.map_tool != "drag":
            return
        ok, sx, sy = gesture.get_start_point()
        if not ok:
            return
        tx, ty = self._px_to_tile(sx + off_x, sy + off_y)
        if tx < 0 or (tx, ty) == self.drag_last_tile:
            return
        occ = self._unit_at_tile(tx, ty)
        if occ and occ["ptr"] != self.dragging_unit["ptr"]:
            return
        now = time.monotonic()
        if now - self.last_drag_send < 0.03:
            return
        self.last_drag_send = now
        self.drag_last_tile = (tx, ty)
        self.dragging_unit["x"] = tx
        self.dragging_unit["y"] = ty
        self.cursor_x, self.cursor_y = tx, ty
        self.spin_x.set_value(tx)
        self.spin_y.set_value(ty)
        ptr_val = int(self.dragging_unit["ptr"], 16)
        send_bridge_commands([f"MOVE {ptr_val:08X} {tx} {ty}"])
        self.map_status_lbl.set_label(f"Live-dragged unit {self.dragging_unit['ptr']} -> ({tx},{ty})")
        self.map_canvas.queue_draw()

    def _on_map_drag_end(self, _gesture, _off_x, _off_y):
        self.dragging_unit = None

    def _on_map_right_click(self, _gesture, _n_press, x, y):
        tx, ty = self._px_to_tile(x, y)
        if tx < 0:
            return
        u = self._unit_at_tile(tx, ty)
        if u:
            send_bridge_commands([f"DELETE {int(u['ptr'], 16):08X}"])
            if int(u["ptr"], 16) == self.selected_ptr:
                self._detach_selected_unit(None)
            self.map_status_lbl.set_label(f"Right-click removed unit {u['ptr']} from ({tx},{ty})")

    def _set_map_tool(self, tool: str):
        self.map_tool = tool
        self._update_tool_buttons()

    def _update_tool_buttons(self):
        for b, t in [
            (self.btn_tool_drag, "drag"),
            (self.btn_tool_spawn, "spawn"),
            (self.btn_tool_del, "delete"),
        ]:
            if self.map_tool == t:
                b.add_css_class("tool-active")
            else:
                b.remove_css_class("tool-active")

    # =========================================================================
    # Character Creator Pickers, Stat Sync, Presets & Live Injection
    # =========================================================================
    def _on_stat_scale_changed(self, scale, idx: int):
        if self._suppress_slider_sync:
            return
        self._suppress_slider_sync = True
        val = int(scale.get_value())
        self.stat_spins[idx].set_value(val)
        if idx == 0:
            self.spin_hp.set_value(val)
        self._suppress_slider_sync = False
        self._update_5e_preview()

    def _on_stat_spin_changed(self, spin, idx: int):
        if self._suppress_slider_sync:
            return
        self._suppress_slider_sync = True
        val = int(spin.get_value())
        self.stat_scales[idx].set_value(val)
        if idx == 0:
            self.spin_hp.set_value(val)
        self._suppress_slider_sync = False
        self._update_5e_preview()

    def _set_stats(self, stats: list[int], cur_hp: int | None = None):
        self._suppress_slider_sync = True
        for i in range(8):
            v = max(1 if i == 0 else 0, min(STAT_MAX[i], int(stats[i])))
            self.stat_spins[i].set_value(v)
            self.stat_scales[i].set_value(v)
        self.spin_hp.set_value(max(1, min(80, cur_hp if cur_hp is not None else int(stats[0]))))
        self._suppress_slider_sync = False
        self._update_5e_preview()

    def _update_5e_preview(self):
        stats = [int(s.get_value()) for s in self.stat_spins]
        is_mag = stats[2] > stats[1]
        jidx = int(self.cur_job.get("index", 0))
        self.preview_5e_lbl.set_label(fe5e_preview_card(int(self.spin_lv.get_value()), stats, is_mag, jidx))

    def _refresh_creator_ui(self):
        p = self.cur_person
        j = self.cur_job
        self.btn_pick_person.set_label(f"{p['name']}  (#{p['index']}  {p.get('portrait', '')})")
        self.btn_pick_job.set_label(f"{j['name']}  (#{j['index']})")

        ppath = self._portrait_path(p, self.cur_portrait_override)
        if ppath:
            self.portrait_pic.set_filename(ppath)
        else:
            self.portrait_pic.set_filename(None)

        self._suppress_equip_sync = True
        for i in range(5):
            it = self.cur_items[i]
            has_item = it["item_id"] != 0
            is_eq = has_item and (i == self.cur_equip_slot)
            eq_b = self.equip_toggles[i]
            eq_b.set_sensitive(has_item)
            eq_b.set_active(is_eq)
            eq_b.set_label("⚔ EQP" if is_eq else "Equip")
            if is_eq:
                eq_b.add_css_class("equip-active")
            else:
                eq_b.remove_css_class("equip-active")

            if not has_item:
                self.item_btns[i].set_label(f"{i + 1}: (Empty — Click to search)")
            else:
                self.item_btns[i].set_label(
                    f"{i + 1}: {it['name']} (Mt {it.get('might', 0)} / Hit {it.get('hit', 0)})"
                )
            self.use_spins[i].set_value(self.cur_uses[i])
        self._suppress_equip_sync = False

        for i in range(5):
            sk = self.cur_skills[i]
            self.skill_btns[i].set_label(f"{i + 1}: {sk['name']}")

        self._suppress_wrank_sync = True
        for i in range(6):
            self.wrank_drops[i].set_selected(wexp_to_rank_idx(self.cur_wranks[i]))
        self._suppress_wrank_sync = False

        if self.selected_ptr:
            self.target_badge.set_label(f"EDIT: 0x{self.selected_ptr:08X}")
            self.btn_apply.set_label(f"⚡ Apply Changes to Live Unit (0x{self.selected_ptr:08X})")
        else:
            self.target_badge.set_label("MODE: NEW SPAWN")
            self.btn_apply.set_label("⚡ Inject / Spawn Into Live Map")

        self._update_5e_preview()

    def _load_live_unit_into_creator(self, u: dict):
        self.selected_ptr = int(u["ptr"], 16)
        self.dd_faction.set_selected(u["faction"])
        pidx = u.get("person_idx", -1)
        jidx = u.get("job_idx", -1)
        if pidx >= 0:
            self.cur_person = self._person_by_idx(pidx)
            self.cur_portrait_override = None
        if jidx >= 0:
            self.cur_job = self._job_by_idx(jidx)
        self.spin_lv.set_value(max(1, min(30, u.get("level", 1))))
        self.spin_x.set_value(max(0, min(31, u.get("x", 0))))
        self.spin_y.set_value(max(0, min(31, u.get("y", 0))))
        self._set_stats(u.get("stats", [20, 7, 1, 7, 7, 5, 7, 1]), cur_hp=u.get("hp", 20))

        its = u.get("items", [0] * 5)
        uss = u.get("uses", [0] * 5)
        sks = u.get("skills", [0] * 5)
        wrs = u.get("wranks", [91] * 6)
        self.cur_items = [self._find_item_by_id(iid) for iid in its[:5]]
        self.cur_uses = [int(v) for v in uss[:5]]
        self.cur_equip_slot = int(u.get("equipped_slot", 0 if its and its[0] != 0 else -1))
        self.cur_skills = [self._find_skill_by_id(sid) for sid in sks[:5]]
        self.cur_wranks = [int(v) for v in wrs[:6]]
        self._refresh_creator_ui()
        self.map_canvas.queue_draw()

    def _on_equip_toggled(self, btn: Gtk.ToggleButton, slot_idx: int):
        if self._suppress_equip_sync:
            return
        if btn.get_active() and self.cur_items[slot_idx]["item_id"] != 0:
            self.cur_equip_slot = slot_idx
        elif not btn.get_active() and self.cur_equip_slot == slot_idx:
            self.cur_equip_slot = -1
        self._refresh_creator_ui()
        # If editing a live unit, immediately sync inventory + equipped flag into the running game!
        if self.selected_ptr:
            self._apply_or_spawn(force_new=False)
            eq_name = (
                self.cur_items[self.cur_equip_slot]["name"]
                if 0 <= self.cur_equip_slot < 5 and self.cur_items[self.cur_equip_slot]["item_id"] != 0
                else "(Unequipped)"
            )
            self.inject_status.set_label(f"Equipped {eq_name} on live unit 0x{self.selected_ptr:08X}!")

    def _on_wrank_changed(self, dd, _pspec, idx: int):
        if self._suppress_wrank_sync:
            return
        sel = int(dd.get_selected())
        if 0 <= sel < len(WRANK_VALUES):
            self.cur_wranks[idx] = WRANK_VALUES[sel]

    def _set_all_wranks(self, val: int):
        self.cur_wranks = [val] * 6
        self._refresh_creator_ui()

    def _detach_selected_unit(self, _b):
        self.selected_ptr = 0
        self._refresh_creator_ui()
        self.map_canvas.queue_draw()

    def _reset_from_scratch(self, _b):
        self.selected_ptr = 0
        self.cur_person = self._person_by_idx(0)
        self.cur_portrait_override = None
        self.cur_job = self._job_by_idx(0)
        self.dd_faction.set_selected(1)
        self.spin_lv.set_value(1)
        self._set_stats([20, 8, 5, 8, 8, 5, 6, 5], cur_hp=20)
        self.cur_items = [self._find_item("Iron Sword")] + [self._find_item("(Unarmed)")] * 4
        self.cur_uses = [50, 0, 0, 0, 0]
        self.cur_equip_slot = 0
        self.cur_skills = [self._find_skill("(No skills)")] * 5
        self.cur_wranks = [91, 91, 91, 91, 91, 91]
        self._refresh_creator_ui()
        self.inject_status.set_label("Reset Character Creator to blank slate — customize & click Spawn!")

    def _open_person_picker(self, _b):
        entries = []
        for p in self.catalog.get("persons", []):
            sub = f"Index #{p['index']}  |  Portrait: {p.get('portrait') or 'Avatar'}  |  {p.get('pid', '')}"
            entries.append((p["name"], sub, self._portrait_path(p), p))

        def pick(p):
            self.cur_person = p
            self.cur_portrait_override = None
            self._refresh_creator_ui()

        SearchPickerDialog(self, "Select Character / Portrait (57)", entries, pick).present()

    def _open_job_picker(self, _b):
        entries = []
        for j in self.catalog.get("jobs", []):
            sub = f"Class #{j['index']}  |  {j.get('desc', '')}"
            entries.append((j["name"], sub, None, j))

        def pick(j):
            self.cur_job = j
            self._refresh_creator_ui()

        SearchPickerDialog(self, "Select Class / Job (83)", entries, pick).present()

    def _open_item_picker(self, slot_idx: int):
        entries = []
        for it in self.catalog.get("items", []):
            sub = (
                f"ID #{it['item_id']}  |  Mt: {it.get('might', 0)}  Hit: {it.get('hit', 0)}  "
                f"Crit: {it.get('crit', 0)}  Uses: {it.get('uses', 0)}"
            )
            entries.append((it["name"], sub, None, it))

        def pick(it):
            self.cur_items[slot_idx] = it
            self.cur_uses[slot_idx] = int(it.get("uses", 30) or (0 if it["item_id"] == 0 else 30))
            if it["item_id"] != 0 and self.cur_equip_slot < 0:
                self.cur_equip_slot = slot_idx
            elif it["item_id"] == 0 and self.cur_equip_slot == slot_idx:
                self.cur_equip_slot = next((i for i, x in enumerate(self.cur_items) if x["item_id"] != 0), -1)
            self._refresh_creator_ui()

        SearchPickerDialog(self, f"Search Weapons & Items — Slot {slot_idx + 1} (202)", entries, pick).present()

    def _on_use_changed(self, slot_idx: int, val: int):
        self.cur_uses[slot_idx] = val

    def _clear_item_slot(self, slot_idx: int):
        self.cur_items[slot_idx] = self._find_item("(Unarmed)")
        self.cur_uses[slot_idx] = 0
        if self.cur_equip_slot == slot_idx:
            self.cur_equip_slot = next((i for i, x in enumerate(self.cur_items) if x["item_id"] != 0), -1)
        self._refresh_creator_ui()

    def _open_skill_picker(self, slot_idx: int):
        entries = []
        for sk in self.catalog.get("skills", []):
            sub = f"ID #{sk['skill_id']}  |  {sk.get('desc', '')}"
            entries.append((sk["name"], sub, None, sk))

        def pick(sk):
            self.cur_skills[slot_idx] = sk
            self._refresh_creator_ui()

        SearchPickerDialog(self, f"Search Skills & Abilities — Slot {slot_idx + 1} (103)", entries, pick).present()

    def _clear_skill_slot(self, slot_idx: int):
        self.cur_skills[slot_idx] = self._find_skill("(No skills)")
        self._refresh_creator_ui()

    def _open_vanilla_template_picker(self, _b):
        entries = []
        for p in self.catalog.get("persons", []):
            sub = f"Vanilla Awakening character #{p['index']}  |  {p.get('portrait', '')}"
            entries.append((p["name"], sub, self._portrait_path(p), p))

        def pick(p):
            self.cur_person = p
            self.cur_portrait_override = None
            self.dd_faction.set_selected(0)
            self.spin_lv.set_value(1)
            self._set_stats([22, 9, 4, 9, 9, 6, 8, 5], cur_hp=22)
            self._refresh_creator_ui()
            self.inject_status.set_label(f"Loaded vanilla character template: {p['name']}")

        SearchPickerDialog(self, "Load Vanilla Game Character", entries, pick).present()

    def _open_preset_picker(self, _b):
        entries = []
        for a in BUILTIN_ARCHETYPES:
            p = self._person_by_idx(a["person_idx"])
            ico = self._portrait_path(p, a.get("portrait"))
            sub = f"{a['job_name']} Lv{a['level']}  |  HP {a['hp']}  |  Stats {a['stats']}"
            entries.append((a["name"], sub, ico, a))
        if PRESETS_DIR.exists():
            for fp in sorted(PRESETS_DIR.glob("*.json")):
                try:
                    d = json.loads(fp.read_text())
                    p = self._person_by_idx(d.get("person_idx", 0))
                    ico = self._portrait_path(p, d.get("portrait"))
                    sub = f"{d.get('job_name', '')} Lv{d.get('level', 1)}  |  HP {d.get('hp', 20)}  |  {fp.name}"
                    entries.append((d.get("name", fp.stem), sub, ico, d))
                except Exception:
                    pass

        def pick(tpl):
            self.cur_person = self._person_by_idx(tpl.get("person_idx", 0))
            self.cur_portrait_override = tpl.get("portrait")
            self.cur_job = self._find_job(tpl.get("job_name", "Lord (M)"))
            self.dd_faction.set_selected(tpl.get("faction", 1))
            self.spin_lv.set_value(tpl.get("level", 1))
            self._set_stats(tpl.get("stats", [20, 8, 4, 8, 8, 5, 7, 4]), cur_hp=tpl.get("hp", 20))

            its = tpl.get("items", [])
            self.cur_items = []
            self.cur_uses = []
            for i in range(5):
                if i < len(its):
                    entry = its[i]
                    if isinstance(entry, (list, tuple)):
                        it = self._find_item(entry[0])
                        self.cur_items.append(it)
                        self.cur_uses.append(int(entry[1]))
                    else:
                        it = self._find_item(entry)
                        self.cur_items.append(it)
                        self.cur_uses.append(int(it.get("uses", 30) or 30))
                else:
                    self.cur_items.append(self._find_item("(Unarmed)"))
                    self.cur_uses.append(0)

            sks = tpl.get("skills", [])
            self.cur_skills = [
                self._find_skill(sks[i]) if i < len(sks) else self._find_skill("(No skills)")
                for i in range(5)
            ]
            self.cur_equip_slot = int(
                tpl.get("equipped_slot", next((i for i, x in enumerate(self.cur_items) if x["item_id"] != 0), -1))
            )
            wrs = tpl.get("wranks", [91, 91, 91, 91, 91, 91])
            self.cur_wranks = [int(wrs[i]) if i < len(wrs) else 91 for i in range(6)]
            self._refresh_creator_ui()
            self.inject_status.set_label(f"Loaded preset: {tpl['name']}")

        SearchPickerDialog(self, "Load 5e Archetype or Saved Character Preset", entries, pick).present()

    def _save_char_preset(self, _b):
        name = self.entry_preset_name.get_text().strip() or f"{self.cur_person['name']}_{self.cur_job['name']}"
        safe = "".join(c if c.isalnum() or c in "-_" else "_" for c in name)
        PRESETS_DIR.mkdir(parents=True, exist_ok=True)
        payload = {
            "name": f"[Custom] {name}",
            "faction": int(self.dd_faction.get_selected()),
            "person_idx": self.cur_person.get("index", 0),
            "portrait": self.cur_portrait_override or self.cur_person.get("portrait", ""),
            "job_name": self.cur_job["name"],
            "level": int(self.spin_lv.get_value()),
            "hp": int(self.spin_hp.get_value()),
            "stats": [int(s.get_value()) for s in self.stat_spins],
            "items": [[self.cur_items[i]["name"], self.cur_uses[i]] for i in range(5) if self.cur_items[i]["item_id"] != 0],
            "skills": [sk["name"] for sk in self.cur_skills if sk["skill_id"] != 0],
            "wranks": list(self.cur_wranks),
        }
        (PRESETS_DIR / f"{safe}.json").write_text(json.dumps(payload, indent=2))
        self.inject_status.set_label(f"Saved character preset -> work/unit_presets/{safe}.json")

    def _build_apply_cmd(self, target_ptr: int, x: int, y: int) -> str:
        faction = int(self.dd_faction.get_selected())
        pidx = int(self.cur_person.get("index", -1))
        jidx = int(self.cur_job.get("index", -1))
        lv = int(self.spin_lv.get_value())
        hp = int(self.spin_hp.get_value())
        st = [int(s.get_value()) for s in self.stat_spins]
        its = [int(it.get("item_id", 0)) for it in self.cur_items]
        uss = [int(v) for v in self.cur_uses]
        sks = [int(sk.get("skill_id", 0)) for sk in self.cur_skills]
        wrs = [int(v) for v in self.cur_wranks]
        return (
            f"APPLY {target_ptr:08X} {faction} {pidx} {jidx} {lv} {hp} "
            f"{' '.join(str(v) for v in st)} {x} {y} "
            f"{' '.join(str(v) for v in its)} {' '.join(str(v) for v in uss)} "
            f"{' '.join(str(v) for v in sks)} {' '.join(str(v) for v in wrs)} {self.cur_equip_slot}"
        )

    def _apply_or_spawn(self, force_new: bool = False, override_xy: tuple[int, int] | None = None):
        ptr = 0 if force_new else self.selected_ptr
        x, y = override_xy if override_xy else (int(self.spin_x.get_value()), int(self.spin_y.get_value()))
        cmd = self._build_apply_cmd(ptr, x, y)
        send_bridge_commands([cmd])
        action = "Spawned NEW" if ptr == 0 else f"Updated 0x{ptr:08X}"
        self.inject_status.set_label(
            f"{action}: {self.cur_person['name']} ({self.cur_job['name']}) @ ({x},{y}) Lv{int(self.spin_lv.get_value())}"
        )
        self.map_status_lbl.set_label(f"{action} @ ({x},{y})")

    def _heal_selected_unit(self, _b):
        ptr = self.selected_ptr
        send_bridge_commands([f"HEAL {ptr:08X}"])
        self.inject_status.set_label("Healed & refreshed selected unit!" if ptr else "Healed & refreshed ALL map units!")

    def _delete_selected_unit(self, _b):
        if not self.selected_ptr:
            self.inject_status.set_label("Select a live unit on the map canvas first to delete it.")
            return
        send_bridge_commands([f"DELETE {self.selected_ptr:08X}"])
        self.inject_status.set_label(f"Removed unit 0x{self.selected_ptr:08X} from map.")
        self._detach_selected_unit(None)

    def _send_quick_map_cmd(self, cmds: list[str], label: str):
        send_bridge_commands(cmds)
        self.map_status_lbl.set_label(f"Sent: {label}")

    def _save_squad_preset(self, _b):
        vis = [u for u in self.live_units if u.get("visible", True)]
        if not vis:
            self.map_status_lbl.set_label("No visible map units to save yet.")
            return
        name = self.entry_squad_name.get_text().strip() or f"squad_{len(vis)}units"
        safe = "".join(c if c.isalnum() or c in "-_" else "_" for c in name)
        SQUADS_DIR.mkdir(parents=True, exist_ok=True)
        (SQUADS_DIR / f"{safe}.json").write_text(json.dumps({"name": name, "units": vis}, indent=2))
        self.map_status_lbl.set_label(f"Saved {len(vis)}-unit squad -> work/squad_presets/{safe}.json")

    def _open_squad_picker(self, _b):
        entries = []
        if SQUADS_DIR.exists():
            for fp in sorted(SQUADS_DIR.glob("*.json")):
                try:
                    d = json.loads(fp.read_text())
                    units = d.get("units", [])
                    entries.append((d.get("name", fp.stem), f"{len(units)} units  |  {fp.name}", None, units))
                except Exception:
                    pass
        if not entries:
            self.map_status_lbl.set_label("No saved squads yet — arrange units & click Save Squad!")
            return

        def pick(units):
            cmds = ["RESET1V1"]
            for u in units:
                st = u.get("stats", [20, 8, 4, 8, 8, 5, 7, 4])
                its = u.get("items", [0] * 5)
                uss = u.get("uses", [0] * 5)
                sks = u.get("skills", [0] * 5)
                wrs = u.get("wranks", [91] * 6)
                eq_s = int(u.get("equipped_slot", 0 if its and its[0] != 0 else -1))
                cmds.append(
                    f"APPLY 00000000 {u['faction']} {u.get('person_idx', -1)} {u.get('job_idx', -1)} "
                    f"{u.get('level', 1)} {u.get('hp', 20)} {' '.join(str(v) for v in st)} "
                    f"{u['x']} {u['y']} {' '.join(str(v) for v in its)} "
                    f"{' '.join(str(v) for v in uss)} {' '.join(str(v) for v in sks)} "
                    f"{' '.join(str(v) for v in wrs)} {eq_s}"
                )
            send_bridge_commands(cmds)
            self.map_status_lbl.set_label(f"Loaded squad ({len(units)} units) into live map!")

        SearchPickerDialog(self, "Load Saved Squad Layout", entries, pick).present()

    # =========================================================================
    # Game Lifecycle, Audio Toggles & Live Polling
    # =========================================================================
    def _set_cfg(self, key: str, val: int):
        self.cfg[key] = val
        launcher.save_debug_cfg(self.cfg)

    def _on_sfx_quick_toggle(self, btn):
        val = 1 if btn.get_active() else 0
        self._set_cfg("mute_bgm", val)
        btn.set_label("🔇 SFX Only" if val else "🔊 BGM+SFX")
        if hasattr(self, "chk_mute_bgm") and self.chk_mute_bgm.get_active() != bool(val):
            self.chk_mute_bgm.set_active(bool(val))

    def _on_mute_bgm_chk(self, chk):
        val = 1 if chk.get_active() else 0
        self._set_cfg("mute_bgm", val)
        if self.btn_sfx_quick.get_active() != bool(val):
            self.btn_sfx_quick.set_active(bool(val))

    def _launch_game(self, mode: str):
        self._stop_game()
        cmd = [str(FE5E_BIN), mode, "--game-only"]
        if mode == "playground":
            cmd += ["--map", str(int(self.ch_drop.get_selected()))]
        if self.chk_pc.get_active():
            cmd.append("--pc")
        if not self.chk_swap.get_active():
            cmd.append("--no-ab-swap")

        self.log_pos = 0
        self.game_proc = subprocess.Popen(cmd, cwd=str(ROOT))
        self.status_lbl.set_label(f"● Running ({mode}, PID {self.game_proc.pid})")

    def _stop_game(self):
        if self.game_proc and self.game_proc.poll() is None:
            self.game_proc.terminate()
        self.game_proc = None
        self.status_lbl.set_label("● Idle")

    def _on_rebuild_clicked(self, _b):
        self.status_lbl.set_label("● Rebuilding...")
        rc = launcher.cmd_build(force=False)
        self.status_lbl.set_label("● Build OK" if rc == 0 else f"● Build Failed ({rc})")

    def _poll_live_state(self) -> bool:
        if self.game_proc and self.game_proc.poll() is not None:
            self.status_lbl.set_label(f"● Exited ({self.game_proc.returncode})")
            self.game_proc = None

        # Poll work/live_units.json (skip overwriting while user is mid-drag)
        if LIVE_UNITS_PATH.exists() and self.dragging_unit is None:
            try:
                data = json.loads(LIVE_UNITS_PATH.read_text())
                mw = data.get("map_w", 32)
                mh = data.get("map_h", 32)
                cx = data.get("cursor_x", -1)
                cy = data.get("cursor_y", -1)
                units = data.get("units", [])
                if (mw != self.map_w or mh != self.map_h or cx != self.cursor_x or
                        cy != self.cursor_y or units != self.live_units):
                    self.map_w, self.map_h = mw, mh
                    self.cursor_x, self.cursor_y = cx, cy
                    self.live_units = units
                    b = sum(1 for u in units if u.get("visible", True) and u["faction"] == 0)
                    r = sum(1 for u in units if u.get("visible", True) and u["faction"] == 1)
                    g = sum(1 for u in units if u.get("visible", True) and u["faction"] == 2)
                    if self.game_proc:
                        self.status_lbl.set_label(f"● Connected ({mw}×{mh} Flat Sandbox │ B:{b} R:{r} G:{g})")
                    self.map_canvas.queue_draw()
            except Exception:
                pass

        # Tail JSONL log
        if LATEST_LOG_PATH.exists():
            try:
                size = LATEST_LOG_PATH.stat().st_size
                if size < self.log_pos:
                    self.log_pos = 0
                if size > self.log_pos:
                    with open(LATEST_LOG_PATH, "r") as fp:
                        fp.seek(self.log_pos)
                        chunk = fp.read()
                        self.log_pos = fp.tell()
                    q = self.log_search.get_text().strip().lower()
                    lines_out = []
                    for raw in chunk.splitlines():
                        if not raw.strip():
                            continue
                        try:
                            ev = json.loads(raw)
                        except json.JSONDecodeError:
                            continue
                        if self.log_cat_filter != "ALL" and ev.get("cat") != self.log_cat_filter:
                            continue
                        ev_name = ev.get("event", "")
                        data = ev.get("data", {})
                        prefix = f"[{ev.get('seq', 0):06d} +{ev.get('t', 0.0):7.3f}s] [{ev.get('cat', 'MISC'):<8s}] "
                        if ev_name == "attack_roll_5e":
                            aff = data.get("affinity", "NORM")
                            aff_tag = " 🔥VULN 2×" if aff == "VULN" else " 🛡️RES 0.5×" if aff == "RES" else ""
                            if data.get("is_save_spell"):
                                st = data.get("save_type", "DEX")
                                forced = " FORCED" if data.get("forced") else ""
                                saved = bool(data.get("target_saved"))
                                outcome = "SAVED! (HALF DMG)" if saved else "FAILED SAVE! (FULL DMG)"
                                dc = data.get("dice_count", 1)
                                ds = data.get("dice_sides", 6)
                                db = data.get("dice_bonus", 0)
                                dt = data.get("dmg_type", "")
                                dt_s = f" {dt}" if dt and dt != "None" else ""
                                line = (
                                    f"{prefix}✨ [{st} SAVE] Target 1d20({data.get('chosen_die')}{forced}) "
                                    f"{data.get('save_mod', 0):+d} = {data.get('total')} vs DC {data.get('save_dc')} => "
                                    f"{outcome} | 💥 {data.get('damage', 0)}{dt_s} dmg ({dc}d{ds}{db:+d}){aff_tag}\n"
                                )
                            else:
                                mode = data.get("mode", "NORM")
                                forced = " FORCED" if data.get("forced") else ""
                                luck_pfx = "1->🍀LUCK:" if data.get("lucky_reroll") else ""
                                if mode == "NORM":
                                    die_txt = f"1d20({luck_pfx}{data.get('chosen_die')}{forced})"
                                else:
                                    die_txt = (
                                        f"2d20[{mode}]({data.get('die1')},{data.get('die2')} -> "
                                        f"{luck_pfx}{data.get('chosen_die')}{forced})"
                                    )
                                outcome = (
                                    "CRITICAL MISS! (NAT 1)" if data.get("is_fumble")
                                    else "🛡️ CLANG! DEFLECTED BY HEAVY ARMOR (0 dmg)" if data.get("heavy_deflect")
                                    else "CRITICAL HIT! (NAT 20)" if data.get("is_crit")
                                    else "HIT!" if data.get("is_hit")
                                    else "MISS"
                                )
                                armor_tag = f" [{data.get('armor')}]" if data.get("armor") else ""
                                mods = []
                                if data.get("wpn_ench"):
                                    mods.append(f"Wpn+{data['wpn_ench']}")
                                if data.get("rank_atk") or data.get("rank_dmg"):
                                    mods.append(f"Rank+{data.get('rank_atk', 0)}/+{data.get('rank_dmg', 0)}")
                                if data.get("armor_pierce"):
                                    mods.append(f"⚔️Pierce-{data['armor_pierce']}AC")
                                if data.get("eff_adv"):
                                    mods.append("🎯EffADV")
                                if data.get("elev_mod", 0) > 0:
                                    mods.append(f"⛰️HighGround{data['elev_mod']:+d}")
                                elif data.get("elev_mod", 0) < 0:
                                    mods.append(f"⬇️LowGround{data['elev_mod']:+d}")
                                if data.get("threatened"):
                                    mods.append("⚠️Threatened")
                                if data.get("wt_atk_mod"):
                                    mods.append(f"🔺WT{data['wt_atk_mod']:+d}")
                                elif data.get("wt_dir", 0) > 0:
                                    mods.append("🔺WT+ADV")
                                elif data.get("wt_dir", 0) < 0:
                                    mods.append("🔻WT-DIS")
                                if data.get("canceled"):
                                    mods.append("⚖️CXL")
                                if data.get("pair_active"):
                                    mods.append(f"🤝{data.get('pair_role', 'Pair')}({data.get('pair_rank', 'None')})")
                                if data.get("bless_die"):
                                    mods.append(f"✨Bless+d{data['bless_die']}({data.get('bless_roll', 0)})")
                                if data.get("used_dex"):
                                    mods.append("⚡DEX")
                                if data.get("crit_thr", 20) < 20:
                                    mods.append(f"Crit{data['crit_thr']}-20")
                                mod_txt = f" ({', '.join(mods)})" if mods else ""
                                dmg_txt = ""
                                if data.get("is_hit") and data.get("dmg_5e_active"):
                                    dc = data.get("dice_count", 1)
                                    ds = data.get("dice_sides", 6)
                                    db = data.get("dice_bonus", 0)
                                    sd = data.get("slayer_dice", 0)
                                    dt = data.get("dmg_type", "")
                                    dt_s = f" {dt}" if dt and dt != "None" else ""
                                    slayer_s = f"+{sd}d6" if sd else ""
                                    dmg_txt = f" | 💥 {data.get('damage', 0)}{dt_s} dmg ({dc}d{ds}{slayer_s}{db:+d}){aff_tag}"
                                line = (
                                    f"{prefix}🎲 {die_txt} {data.get('attack_bonus', 0):+d} = "
                                    f"{data.get('total')} vs AC {data.get('target_ac')}{armor_tag}{mod_txt} => "
                                    f"{outcome}{dmg_txt}\n"
                                )
                        elif ev_name == "get_hit" and "fe5e_ac" in data:
                            tag = "5E" if data.get("active_5e") else "SHADOW"
                            aff = data.get("affinity", "NORM")
                            aff_tag = " 🔥VULN 2×" if aff == "VULN" else " 🛡️RES 0.5×" if aff == "RES" else ""
                            dmg_rng = ""
                            if "dmg_expr" in data:
                                dt = data.get("dmg_type", "")
                                dt_s = f" {dt}" if dt and dt != "None" else ""
                                dmg_rng = f" | Dmg: {data['dmg_expr']}{dt_s} [{data.get('min_dmg')}-{data.get('max_dmg')}, avg {data.get('avg_dmg')}]{aff_tag}"
                            if data.get("is_save_spell"):
                                st = data.get("save_type", "DEX")
                                line = (
                                    f"{prefix}✨ [{tag} {st} SAVE] DC {data.get('save_dc')} vs "
                                    f"{data.get('save_mod', 0):+d} => {data.get('fe5e_hit_pct')}% Fail (Half on Save){dmg_rng}\n"
                                )
                            else:
                                armor = f" [{data.get('fe5e_armor')}]" if data.get("fe5e_armor") else ""
                                lucky = " 🍀" if data.get("fe5e_lucky") else ""
                                mods = []
                                if data.get("wpn_ench"):
                                    mods.append(f"Wpn+{data['wpn_ench']}")
                                if data.get("rank_atk") or data.get("rank_dmg"):
                                    mods.append(f"Rank+{data.get('rank_atk', 0)}/+{data.get('rank_dmg', 0)}")
                                if data.get("armor_pierce"):
                                    mods.append(f"⚔️Pierce-{data['armor_pierce']}AC")
                                if data.get("eff_adv"):
                                    mods.append("🎯EffADV")
                                if data.get("elev_mod", 0) > 0:
                                    mods.append(f"⛰️HighGround{data['elev_mod']:+d}")
                                elif data.get("elev_mod", 0) < 0:
                                    mods.append(f"⬇️LowGround{data['elev_mod']:+d}")
                                if data.get("threatened"):
                                    mods.append("⚠️Threatened")
                                if data.get("wt_atk_mod"):
                                    mods.append(f"🔺WT{data['wt_atk_mod']:+d}")
                                elif data.get("wt_dir", 0) > 0:
                                    mods.append("🔺WT+ADV")
                                elif data.get("wt_dir", 0) < 0:
                                    mods.append("🔻WT-DIS")
                                if data.get("canceled"):
                                    mods.append("⚖️CXL")
                                if data.get("pair_active"):
                                    mods.append(f"🤝{data.get('pair_role', 'Pair')}({data.get('pair_rank', 'None')})")
                                if data.get("bless_die"):
                                    mods.append(f"✨Bless+d{data['bless_die']}")
                                if data.get("used_dex"):
                                    mods.append("⚡DEX")
                                if data.get("crit_thr", 20) < 20:
                                    mods.append(f"Crit{data['crit_thr']}-20")
                                mod_txt = f" {' '.join(mods)}" if mods else ""
                                line = (
                                    f"{prefix}🛡 [{tag}]{lucky} {data.get('fe5e_atk_bonus', 0):+d} vs "
                                    f"AC {data.get('fe5e_ac')}{armor} ({data.get('fe5e_mode', 'NORM')}){mod_txt} => "
                                    f"{data.get('fe5e_hit_pct')}% Hit{dmg_rng}\n"
                                )
                        elif ev_name == "initiative_turn":
                            nr = "🔄 NEW " if data.get("new_round") else "⏱️ "
                            grp = data.get("group_size", 1)
                            grp_s = f" (Linked x{grp})" if grp > 1 else ""
                            line = (
                                f"{prefix}{nr}[INIT RND {data.get('round', 1)}] "
                                f"{data.get('faction', '?')}{grp_s} | "
                                f"Lead {data.get('lead_unit')} (Score {data.get('top_score')}, 1d{data.get('die_sides', 4)})\n"
                            )
                        elif ev_name == "initiative_join":
                            when = "NEXT RND" if data.get("acted") else "THIS RND"
                            line = (
                                f"{prefix}⚔️ [INIT JOIN] {data.get('faction', '?')} {data.get('unit')} "
                                f"rolled {data.get('score')} (d{data.get('die_sides', 4)}={data.get('roll')}, DEX {data.get('dex_mod'):+d}) => {when}\n"
                            )
                        elif ev_name == "pairup_exp_share":
                            line = (
                                f"{prefix}🤝 [PAIR EXP] {data.get('partner')} (iLv {data.get('partner_ilv')}) "
                                f"+{data.get('shared_exp')} EXP (50% scaled from Lead {data.get('lead')} iLv {data.get('lead_ilv')} +{data.get('lead_exp')})\n"
                            )
                        elif ev_name == "camp_catchup_exp":
                            lv_s = f"Lv {data.get('old_lv')}→{data.get('new_lv')} LEVEL UP!" if data.get("leveled") else f"Lv {data.get('new_lv')}"
                            line = (
                                f"{prefix}🏕️ [CAMP EXP] {data.get('unit')} +{data.get('gain')} EXP ({lv_s}, "
                                f"{data.get('new_exp')}/100 | median={data.get('median')}, floor={data.get('floor')})\n"
                            )
                        elif ev_name == "camp_train_step":
                            line = (
                                f"{prefix}🏕️ [CAMP TRAIN] {data.get('unit')} Lv {data.get('disp_lv')} (iLv {data.get('ilv')}) "
                                f"+{data.get('exp_gain')} EXP -> Target iLv {data.get('target_ilv')}\n"
                            )
                        elif ev_name == "opportunity_attack":
                            res_s = (
                                f"CRIT -{data.get('damage', 0)} HP!" if data.get("crit")
                                else f"HIT -{data.get('damage', 0)} HP" if data.get("hit")
                                else "MISS"
                            )
                            ko_s = " 💀KO!" if data.get("hp_after", 1) == 0 else ""
                            line = (
                                f"{prefix}⚡ [OPP. ATTACK] {data.get('reactor')} -> {data.get('mover')} | "
                                f"1d20({data.get('die')}) {data.get('atk_mod', 0):+d} = {data.get('total')} "
                                f"vs AC {data.get('ac')} => {res_s} (HP {data.get('hp_before')}->{data.get('hp_after')}){ko_s}\n"
                            )
                        elif ev_name == "action_economy":
                            cost = data.get("cost", "?")
                            cmd = data.get("cmd", "?")
                            if cmd in ("Dash", "AI Dash"):
                                icon = "🏃"
                            elif cmd == "Disengage":
                                icon = "💨"
                            else:
                                icon = "🟢" if cost == "ACTION" else ("🟠" if cost == "BONUS" else ("🆓" if cost == "FREE" else "⏹️"))
                            state = "ACTIVE" if data.get("keep_active") else "END TURN"
                            line = (
                                f"{prefix}{icon} [5E {cost}] {cmd} ({data.get('unit')}) | "
                                f"Mov -{data.get('mov_spent', 0)} ({data.get('rem_mov', 0)}/{data.get('max_mov', 0)} left) | "
                                f"ACT={data.get('actions_left', 0)} BNS={data.get('bonus_left', 0)} => {state}\n"
                            )
                        elif ev_name == "heal_roll_5e":
                            if data.get("is_full"):
                                line = f"{prefix}💚 [5E HEAL] {data.get('label', 'Heal')} => FULL HEAL\n"
                            else:
                                line = (
                                    f"{prefix}💚 [5E HEAL] {data.get('label', 'Heal')} => "
                                    f"+{data.get('rolled', 0)} HP ({data.get('dice_count')}d{data.get('dice_sides')}"
                                    f"{data.get('flat_bonus', 0):+d}, range {data.get('min_heal')}-{data.get('max_heal')})\n"
                                )
                        elif ev_name in ("dual_guard_5e", "dual_strike_5e"):
                            is_g = (ev_name == "dual_guard_5e")
                            icon = "🛡️" if is_g else "⚔️"
                            label = "DUAL GUARD" if is_g else "DUAL STRIKE"
                            res_txt = ("GUARDED!" if is_g else "PARTNER STRIKES!") if data.get("passed") else "no proc"
                            line = (
                                f"{prefix}{icon} [5E {label}] 1d20({data.get('die')}) vs DC {data.get('dc')} "
                                f"({data.get('rate_pct')}%) => {res_txt}\n"
                            )
                        else:
                            line = f"{prefix}{ev_name}: {json.dumps(data)}\n"
                        if q and q not in line.lower():
                            continue
                        lines_out.append(line)
                    if lines_out:
                        end_it = self.log_buf.get_end_iter()
                        self.log_buf.insert(end_it, "".join(lines_out))
                        if not self.log_paused:
                            mark = self.log_buf.create_mark(None, self.log_buf.get_end_iter(), False)
                            self.log_view.scroll_to_mark(mark, 0.0, False, 0.0, 1.0)
            except Exception:
                pass
        return True


class Fe5eStudioApp(Gtk.Application):
    def __init__(self, auto_launch: bool = False):
        super().__init__(application_id="local.fe5e.CreativeStudio")
        self._auto_launch = auto_launch

    def do_activate(self):
        win = self.props.active_window
        if not win:
            win = Fe5eCreativeStudioWindow(self, auto_launch_playground=self._auto_launch)
        win.present()


def main():
    p = argparse.ArgumentParser(add_help=False)
    p.add_argument("--auto-playground", action="store_true")
    known, rest = p.parse_known_args(sys.argv[1:])
    app = Fe5eStudioApp(auto_launch=known.auto_playground)
    return app.run([sys.argv[0]] + rest)


if __name__ == "__main__":
    sys.exit(main())
