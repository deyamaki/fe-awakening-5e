---
doc_type: component
pillar: core
status: active
updated: 2026-12-19
source_paths:
  - fe5e
  - scripts/fe5e_launcher.py
  - include/fe5e_log.h
  - include/fe5e_debug.h
  - src/core/fe5e_log.c
  - src/core/fe5e_debug.c
  - src/hooks/fe5e_combat_trace_hooks.c
entrypoints:
  - ./fe5e
  - fe5e_log_cat
  - fe5e_trace_json
  - fe5e_debug_poll
tags:
  - component
  - launcher
  - debug-menu
  - logging
  - controller
---

# Dev Launcher, Live Debug Menu & Combat Telemetry

## One-Command Launcher & Mouse-Clickable GTK 4.0 Studio (`./fe5e`)

| Command | Action |
| :--- | :--- |
| `./fe5e studio` | Opens the **native mouse-clickable GTK 4.0 Debug Studio & Unit Creator** (works cleanly alongside your Switch Pro Controller!) with Playground boot controls, live hot-reload debug switches, searchable Unit Creator/Spawner (57 characters, 83 classes, 202 weapons/items, 103 skills + custom presets), Live Map Units Inspector, and live JSONL Combat/RNG Log |
| `./fe5e playground` | Skips all intro movies & title screens and warps directly into **Chapter 4: Arena Ferox (`CID_004`)** — a flat, symmetrical combat arena with a full debug test party & enemy squad (`--map arena\|ch1\|ch2\|prologue\|premonition\|<idx>`) |
| `./fe5e devmenu` | Skips intro/title and boots directly into **Intelligent Systems' built-in Developer Debug Title Menu** (`f_00164BA0`) |
| `./fe5e` or `./fe5e menu` | Opens the interactive terminal Dev Launcher & Live Debug Control Menu |
| `./fe5e play` | Incremental build + launch windowed with live colorized combat trace, JSONL session log, isolated `work/dev_data` save, and **Nintendo Switch A/B swap (`a = "East"`, `b = "South"`)** |
| `./fe5e play --pc` | Launch in single-screen 16:9 top-screen preview (`--layout top --top-shape 16:9`, ZR opens bottom-screen peek) |
| `./fe5e play --main-save` | Use your main `~/.local/share/zakuro` save slot instead of isolated `work/dev_data` |
| `./fe5e play --vanilla` | Run vanilla `00040000000A0500.so` for A/B comparison |
| `./fe5e debug` | Open the **live terminal Debug Control Menu** in a second terminal while the game runs (hot-reloads `work/debug_overrides.cfg` within ~50ms!) |
| `./fe5e trace [COMBAT\|FORECAST\|RNG\|DEBUG]` | Pretty-print and live-tail `work/logs/latest.jsonl` |
| `./fe5e smoke` | Run native C unit tests + build + 30-frame headless `zakuro` verification + JSONL event check |

## Controller Support (Nintendo Switch Pro Controller)

- `zakuro` natively supports the Nintendo Switch Pro Controller via `gilrs` (`[pad]` in `settings.toml`).
- By default `zakuro` uses Xbox face bindings (`a = "South"`, `b = "East"`).
- Our launcher manages a self-contained config at `work/zakuro_config/zakuro/settings.toml` (passed via `XDG_CONFIG_HOME`, never touching `~/.config/zakuro`) with **Switch A/B swap enabled by default**:
  - `a = "East"` (Switch physical **A** = Confirm)
  - `b = "South"` (Switch physical **B** = Cancel)
  - `x = "North"`, `y = "West"`, `l = "LeftTrigger"`, `r = "RightTrigger"`, `zl = "LeftTrigger2"`, `zr = "RightThumb"`, `bottom_over_button = "RightTrigger2"`
- Toggleable live in `./fe5e` option `[9]` or via `./fe5e play --no-ab-swap`.

## Transparent Battle Telemetry System

- **Dual output:** Colorized, monotonically timestamped, call-depth-indented live terminal stream (`stderr`) + machine-readable JSONL log (`work/logs/session_<timestamp>.jsonl`, symlinked at `work/logs/latest.jsonl`).
- **7 active hooks (`hooks.json`):**
  - `f_00100000` (`code000.c`) — boot init & pillar banner
  - `f_002B4CF0` (`code081.c`) — `BattleCalc::GetHit` (logs `Unit*`, stats, vanilla `Hit-Avo`, and side-by-side **Shadow 5e** `Attack Bonus vs AC -> Hit%`)
  - `f_002B4DA4` (`code081.c`) — `BattleCalc::GetCrit` (vanilla Crit% vs Shadow 5e Crit%)
  - `f_002B49A4` (`code081.c`) — `BattleCalc::GetDamage` (vanilla `Atk-Def` & skill ID vs Shadow 5e weapon dice)
  - `f_002681E0` (`code067.c`) — `BattleCalc::ResolveStrikeSimple` (entry/exit + HP deltas + nested combat RNG scope)
  - `f_002687E0` (`code067.c`) — `BattleCalc::ResolveStrikeMain` (entry/exit + HP deltas + nested combat RNG scope)
  - `f_002F1164` (`code092.c`) — `Random::GetValue` (logs every 2RN hit pair, 1RN crit roll, and skill roll with caller `LR` address!)
- **Hot-reloadable runtime config (`work/debug_overrides.cfg`):** Toggle log level, forecast/strike/RNG tracing, Shadow 5e comparison, forecast 60fps deduplication, forced Advantage/Disadvantage, or forced d20 values (`1..20`) without restarting the game.
