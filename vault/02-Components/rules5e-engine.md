---
doc_type: component
pillar: pillar-1-combat-5e
status: active
updated: 2026-12-19
source_paths:
  - include/fe5e_config.h
  - include/fe5e_types.h
  - include/fe5e_rules.h
  - src/rules5e/fe5e_combat.c
  - tests/test_rules5e.c
entrypoints:
  - fe5e_resolve_attack
  - fe5e_calc_hit_chance_pct
  - fe5e_compute_ac
  - fe5e_compute_attack_bonus
tags:
  - component
  - 5e-rules
  - combat
  - pillar-1
---

# Pure C 5e Rules Engine

`src/rules5e/fe5e_combat.c` implements the core D&D 5e / Baldur's Gate 3 combat math with **zero dependency on `recomp.h` or `zakuro`**, allowing fast unit testing (`make test`) and Monte Carlo balance verification before running in-game.

## Implemented Functions

- `fe5e_stat_to_mod(fe_stat)` — Bounded-accuracy stat-to-modifier curve (compresses Awakening's 0–50 range so mid/late game doesn't break d20 math).
- `fe5e_proficiency_bonus(level, is_promoted)` — `+2` to `+6` proficiency scaling.
- `fe5e_compute_ac(defender)` — Armor Class from base `10` + defense/armor mod + agility mod + terrain cover bonus, clamped `[8..30]`.
- `fe5e_compute_attack_bonus(attacker)` — Proficiency + primary (Str/Mag) mod + Skill contribution.
- `fe5e_resolve_roll_mode(adv, disadv)` — Authentic 5e PHB/BG3 Advantage/Disadvantage cancellation.
- `fe5e_calc_hit_chance_pct(atk_bonus, ac, mode)` — Exact Hit% for Normal, Advantage (`1 - (m/20)^2`), and Disadvantage (`(s/20)^2`), enforcing Nat 1 auto-miss (95% cap) and Nat 20 auto-hit (5% floor).
- `fe5e_calc_crit_chance_pct(threshold, mode)` — Exact Crit% for forecast display.
- `fe5e_weapon_to_dice(might, mod)` & `fe5e_roll_damage(rng, dice, is_crit)` — Weapon dice tiers (`1d4`..`2d8`) with doubled dice on critical hits.
- `fe5e_resolve_attack(...)` — Complete 1d20 (or 2d20kh1/2d20kl1) attack roll + damage resolution.

## Verification

Tested via `tests/test_rules5e.c` (`make test`), including 10,000-trial statistical checks matching forecast Hit%, Crit%, and Nat 1 Fumble% within tolerance.
