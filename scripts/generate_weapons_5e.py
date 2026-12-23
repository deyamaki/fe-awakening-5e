#!/usr/bin/env python3
"""
Generate Fire Emblem: Awakening 5e's data-driven per-weapon 5e balance table:
  - data/weapons_5e.json           (human-editable 202-item BG3/5e weapon table)
  - src/rules5e/fe5e_weapons_table.c (compiled C default table matching the JSON)

Re-run anytime after editing this generator, or edit data/weapons_5e.json directly
(which overrides the compiled table at runtime and hot-reloads!).
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import extract_game_catalog as egc

CATALOG = ROOT / "work" / "game_catalog.json"
GAMEDATA_LZ = ROOT / "extracted" / "romfs" / "data" / "GameData.bin.lz"
OUT_JSON = ROOT / "data" / "weapons_5e.json"
OUT_C = ROOT / "src" / "rules5e" / "fe5e_weapons_table.c"

# Property bitflags (must match include/fe5e_types.h FE5E_WPROP_*)
PROP_BITS = {
    "finesse":    0x0001,
    "ranged_dex": 0x0002,
    "heavy":      0x0004,
    "light":      0x0008,
    "versatile":  0x0010,
    "reach":      0x0020,
    "thrown":     0x0040,
    "magic":      0x0080,
    "brave":      0x0100,
    "drain":      0x0200,
}

DMG_TYPES = {
    "None":        0,
    "Slashing":    1,
    "Piercing":    2,
    "Bludgeoning": 3,
    "Fire":        4,
    "Lightning":   5,
    "Cold":        6,
    "Force":       7,
    "Radiant":     8,
    "Necrotic":    9,
}

# Hand-tuned iconic & special weapon overrides (item_id -> partial override dict)
SPECIAL_OVERRIDES: dict[int, dict] = {
    # Swords (1..34)
    1:  {"dice": (1, 6),  "dmg": "Slashing",    "props": ["finesse", "light"],      "note": "Shortsword tier"},
    2:  {"dice": (1, 8),  "dmg": "Slashing",    "props": ["finesse"],               "note": "Balanced arming sword"},
    3:  {"dice": (1, 8),  "dmg": "Slashing",    "props": ["versatile"],             "note": "Longsword (STR)"},
    4:  {"dice": (1, 10), "dmg": "Slashing",    "props": ["versatile"],             "note": "Masterwork longsword"},
    5:  {"dice": (1, 6),  "dmg": "Slashing",    "props": ["finesse", "light", "brave"], "note": "Twin-strike light blade"},
    6:  {"dice": (1, 8),  "dmg": "Piercing",    "props": ["versatile"],             "note": "Estoc / anti-plate (-4AC, +2d6)"},
    7:  {"dice": (1, 8),  "dmg": "Slashing",    "props": ["versatile"],             "note": "Dragon-bane blade (+2d6)"},
    8:  {"dice": (1, 8),  "dmg": "Slashing",    "props": ["finesse"], "crit": 19,   "note": "Keen katana (Crit 19-20)"},
    9:  {"dice": (1, 8),  "dmg": "Lightning",   "props": ["magic", "finesse"],      "note": "Arcane lightning blade (MAG)"},
    10: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["finesse"],               "note": "Classic 5e Rapier (Finesse, Anti-Armor)"},
    11: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["finesse"],               "note": "Exquisite Rapier (Finesse, Anti-Armor)"},
    12: {"dice": (1, 8),  "dmg": "Slashing",    "props": ["finesse"], "crit": 19,   "note": "Owain's keen blade"},
    13: {"dice": (1, 10), "dmg": "Radiant",     "props": ["versatile", "drain"],    "note": "Solar greatsword"},
    14: {"dice": (1, 8),  "dmg": "Slashing",    "props": ["finesse"],               "note": "Ranged-slash eastern katana"},
    15: {"dice": (1, 8),  "dmg": "Radiant",     "props": ["versatile"],             "note": "Divine Dragon-Slayer"},
    16: {"dice": (2, 6),  "dmg": "Radiant",     "props": ["versatile"],             "note": "Awakened Divine Greatsword"},
    17: {"dice": (1, 10), "dmg": "Radiant",     "props": ["versatile"],             "note": "Lucina's Divine Longsword"},
    18: {"dice": (2, 6),  "dmg": "Slashing",    "props": ["heavy"],                 "note": "Archanean Regalia Greatsword"},
    19: {"dice": (2, 6),  "dmg": "Radiant",     "props": ["heavy"],                 "note": "Holy Greatsword of Baldr"},
    20: {"dice": (1, 12), "dmg": "Slashing",    "props": ["heavy"], "crit": 19,     "note": "Demon Blade (Crit 19-20)"},
    21: {"dice": (1, 10), "dmg": "Slashing",    "props": ["finesse"], "crit": 19,   "note": "Legendary Finesse Blade (Crit 19-20)"},
    22: {"dice": (1, 8),  "dmg": "Slashing",    "props": ["finesse", "light"], "crit": 18, "note": "Master Keen Blade (Crit 18-20!)"},
    23: {"dice": (2, 6),  "dmg": "Slashing",    "props": ["heavy"],                 "note": "Blessed Ranged Greatsword"},
    24: {"dice": (2, 6),  "dmg": "Slashing",    "props": ["heavy"],                 "note": "Blessed Ranged Greatsword"},
    25: {"dice": (1, 4),  "dmg": "Bludgeoning", "props": ["finesse", "light"],      "note": "Improvised stick"},
    26: {"dice": (1, 6),  "dmg": "Radiant",     "props": ["finesse", "light"],      "note": "Gentle ceremonial sword"},
    27: {"dice": (1, 10), "dmg": "Slashing",    "props": ["finesse"],               "note": "Razor-sharp fragile glass blade"},
    28: {"dice": (1, 10), "dmg": "Slashing",    "props": ["versatile"],             "note": "Duelist's anti-sword blade"},
    32: {"dice": (1, 6),  "dmg": "Slashing",    "props": ["finesse", "light"], "crit": 19, "note": "Nimble prince's blade"},
    33: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["finesse"],               "note": "Renais fencing blade"},

    # Lances (35..57)
    35: {"dice": (1, 6),  "dmg": "Piercing",    "props": ["light"],                 "note": "Training spear"},
    36: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["versatile"],             "note": "Standard spear"},
    37: {"dice": (1, 10), "dmg": "Piercing",    "props": ["reach"],                 "note": "Heavy polearm"},
    38: {"dice": (1, 10), "dmg": "Piercing",    "props": ["reach"],                 "note": "Masterwork glaive/lance"},
    39: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["reach", "brave"],        "note": "Twin-thrust lance"},
    40: {"dice": (1, 6),  "dmg": "Piercing",    "props": ["thrown"],                "note": "5e Javelin (1d6 Thrown)"},
    41: {"dice": (1, 6),  "dmg": "Piercing",    "props": ["thrown"],                "note": "Weighted throwing spear"},
    42: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["thrown", "versatile"],   "note": "Heavy throwing spear"},
    43: {"dice": (1, 10), "dmg": "Piercing",    "props": ["reach"],                 "note": "Anti-cavalry pike (+2d6)"},
    44: {"dice": (1, 10), "dmg": "Radiant",     "props": ["reach"],                 "note": "Consecrated monster-slayer lance"},
    45: {"dice": (1, 10), "dmg": "Piercing",    "props": ["reach"], "crit": 19,     "note": "Keen lance (Crit 19-20)"},
    46: {"dice": (1, 12), "dmg": "Piercing",    "props": ["heavy", "reach"],        "note": "Armor-rending lance"},
    47: {"dice": (2, 6),  "dmg": "Piercing",    "props": ["heavy", "reach", "thrown"], "note": "Archanean Regalia Lance"},
    48: {"dice": (2, 6),  "dmg": "Piercing",    "props": ["heavy", "reach"],        "note": "Heavenly Dragon Lance"},
    49: {"dice": (2, 6),  "dmg": "Piercing",    "props": ["heavy", "reach"],        "note": "Earth-shattering Holy Lance"},
    50: {"dice": (1, 4),  "dmg": "Bludgeoning", "props": ["heavy"],                 "note": "Improvised log"},
    51: {"dice": (1, 4),  "dmg": "Piercing",    "props": ["finesse", "thrown", "light"], "crit": 19, "note": "Dart-like miniature lance"},
    52: {"dice": (1, 8),  "dmg": "Lightning",   "props": ["magic", "reach"],        "note": "Arcane lightning spear (MAG)"},

    # Axes (58..81)
    58: {"dice": (1, 8),  "dmg": "Slashing",    "props": ["light"],                 "note": "Training battleaxe"},
    59: {"dice": (1, 8),  "dmg": "Slashing",    "props": ["versatile"],             "note": "5e Battleaxe (1d8)"},
    60: {"dice": (1, 12), "dmg": "Slashing",    "props": ["heavy"],                 "note": "5e Greataxe (1d12 Heavy)"},
    61: {"dice": (1, 12), "dmg": "Slashing",    "props": ["heavy"],                 "note": "Masterwork Greataxe (1d12 Heavy)"},
    62: {"dice": (1, 10), "dmg": "Slashing",    "props": ["heavy", "brave"],        "note": "Twin-cleave greataxe"},
    63: {"dice": (1, 6),  "dmg": "Slashing",    "props": ["light", "thrown"],       "note": "5e Handaxe (1d6 Thrown)"},
    64: {"dice": (1, 6),  "dmg": "Slashing",    "props": ["thrown"],                "note": "Balanced throwing axe"},
    65: {"dice": (1, 8),  "dmg": "Slashing",    "props": ["thrown"],                "note": "Heavy war tomahawk"},
    66: {"dice": (1, 10), "dmg": "Bludgeoning", "props": ["heavy"],                 "note": "Warhammer (-4AC, +2d6 vs Armored)"},
    67: {"dice": (1, 10), "dmg": "Lightning",   "props": ["magic", "heavy"],        "note": "Arcane thunder axe (MAG)"},
    68: {"dice": (1, 12), "dmg": "Slashing",    "props": ["heavy"], "crit": 19,     "note": "Keen Greataxe (Crit 19-20)"},
    69: {"dice": (1, 12), "dmg": "Slashing",    "props": ["heavy"],                 "note": "Executioner's greataxe"},
    70: {"dice": (2, 6),  "dmg": "Slashing",    "props": ["heavy", "thrown"],       "note": "Walhart's Conqueror Maul"},
    71: {"dice": (2, 6),  "dmg": "Slashing",    "props": ["heavy"],                 "note": "Archanean Regalia Greataxe"},
    72: {"dice": (2, 6),  "dmg": "Slashing",    "props": ["heavy", "thrown"],       "note": "Holy Earth Greataxe"},
    73: {"dice": (2, 6),  "dmg": "Lightning",   "props": ["heavy"],                 "note": "Thunder Axe of Ostia"},
    74: {"dice": (1, 4),  "dmg": "Bludgeoning", "props": ["light"],                 "note": "Improvised soup ladle"},
    76: {"dice": (1, 6),  "dmg": "Slashing",    "props": ["thrown"],                "note": "Anti-flier throwing axe"},
    80: {"dice": (1, 6),  "dmg": "Slashing",    "props": ["light", "thrown"],       "note": "Pugi throwing hatchet"},

    # Bows (82..101) — ALL scale off SPD (Dex) via ranged_dex!
    82: {"dice": (1, 6),  "dmg": "Piercing",    "props": ["ranged_dex", "light"],   "note": "5e Shortbow (1d6 DEX)"},
    83: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["ranged_dex"],            "note": "5e Longbow (1d8 DEX)"},
    84: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["ranged_dex"],            "note": "Recurve warbow (1d8 DEX)"},
    85: {"dice": (1, 10), "dmg": "Piercing",    "props": ["ranged_dex", "heavy"],   "note": "Heavy masterwork bow (1d10 DEX)"},
    86: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["ranged_dex", "brave"],   "note": "Twin-volley bow"},
    87: {"dice": (1, 8),  "dmg": "Radiant",     "props": ["ranged_dex"],            "note": "Consecrated bow"},
    88: {"dice": (1, 10), "dmg": "Piercing",    "props": ["ranged_dex"], "crit": 19,"note": "Keen Bow (Crit 19-20 DEX)"},
    89: {"dice": (1, 8),  "dmg": "Piercing",    "props": ["ranged_dex", "heavy"],   "note": "Extended-range sniper bow (2-3)"},
    90: {"dice": (1, 10), "dmg": "Piercing",    "props": ["ranged_dex"],            "note": "Starlight warbow"},
    91: {"dice": (2, 6),  "dmg": "Fire",        "props": ["ranged_dex", "heavy"],   "note": "Archanean Regalia Flame Bow"},
    92: {"dice": (2, 6),  "dmg": "Piercing",    "props": ["ranged_dex", "heavy"],   "note": "Holy Bow of Ullr"},
    93: {"dice": (2, 6),  "dmg": "Piercing",    "props": ["ranged_dex", "heavy"],   "note": "Serpent Regalia Bow"},
    94: {"dice": (1, 12), "dmg": "Piercing",    "props": ["ranged_dex", "heavy"],   "note": "Tellius sniper bow (2-3)"},
    95: {"dice": (1, 4),  "dmg": "Piercing",    "props": ["ranged_dex", "light"],   "note": "Unstrung practice bow"},

    # Tomes (102..132)
    102: {"dice": (1, 8),  "dmg": "Fire",       "props": ["magic"],                 "note": "Fire Bolt cantrip"},
    103: {"dice": (1, 10), "dmg": "Fire",       "props": ["magic"],                 "note": "Empowered Fire Bolt"},
    104: {"dice": (2, 6),  "dmg": "Fire",       "props": ["magic"],                 "note": "Scorching Flame"},
    105: {"dice": (2, 8),  "dmg": "Fire",       "props": ["magic"],                 "note": "Volcanic eruption"},
    106: {"dice": (2, 8),  "dmg": "Fire",       "props": ["magic"],                 "note": "Legendary Solar Flame"},
    107: {"dice": (1, 8),  "dmg": "Lightning",  "props": ["magic"],                 "note": "Shocking arc"},
    108: {"dice": (1, 10), "dmg": "Lightning",  "props": ["magic"],                 "note": "Lightning bolt"},
    109: {"dice": (1, 12), "dmg": "Lightning",  "props": ["magic"],                 "note": "High-voltage arc"},
    110: {"dice": (2, 8),  "dmg": "Lightning",  "props": ["magic"],                 "note": "Peerless thunderbeam"},
    111: {"dice": (2, 8),  "dmg": "Lightning",  "props": ["magic"], "crit": 19,     "note": "Legendary Storm Tome (Crit 19-20)"},
    112: {"dice": (1, 6),  "dmg": "Force",      "props": ["magic", "light"],        "note": "Gale blade (Flier Slayer)"},
    113: {"dice": (1, 8),  "dmg": "Force",      "props": ["magic", "light"],        "note": "Cutting wind (Flier Slayer)"},
    114: {"dice": (1, 10), "dmg": "Force",      "props": ["magic"],                 "note": "Tempest gale (Flier Slayer)"},
    115: {"dice": (2, 6),  "dmg": "Force",      "props": ["magic"],                 "note": "Cyclone tome (Flier Slayer)"},
    116: {"dice": (2, 8),  "dmg": "Force",      "props": ["magic"],                 "note": "Holy Wind of Forseti"},
    117: {"dice": (2, 6),  "dmg": "Force",      "props": ["magic"], "crit": 19,     "note": "Keen Wind Tome (Crit 19-20)"},
    118: {"dice": (2, 8),  "dmg": "Radiant",    "props": ["magic"], "crit": 19,     "note": "Divine Dragon-Bane Radiant Tome"},
    119: {"dice": (1, 8),  "dmg": "Necrotic",   "props": ["magic"],                 "note": "Eldritch hex"},
    120: {"dice": (1, 8),  "dmg": "Necrotic",   "props": ["magic", "drain"],        "note": "Vampiric Touch (life drain)"},
    121: {"dice": (1, 10), "dmg": "Necrotic",   "props": ["magic"], "crit": 18,     "note": "Dark Ruin (Crit 18-20!)"},
    122: {"dice": (1, 10), "dmg": "Necrotic",   "props": ["magic", "brave"],        "note": "Twin dark barrage"},
    123: {"dice": (2, 8),  "dmg": "Necrotic",   "props": ["magic"],                 "note": "Abyssal dark magic"},
    124: {"dice": (2, 6),  "dmg": "Necrotic",   "props": ["magic"],                 "note": "Fell Dragon's curse"},
    125: {"dice": (1, 10), "dmg": "Necrotic",   "props": ["magic"],                 "note": "Siege dark artillery (3-10)"},
    130: {"dice": (1, 6),  "dmg": "Force",      "props": ["magic", "light"], "crit": 19, "note": "Keen whirlwind"},
    131: {"dice": (1, 6),  "dmg": "Force",      "props": ["magic", "light", "brave"], "note": "Twin wind strike"},
    132: {"dice": (2, 6),  "dmg": "Necrotic",   "props": ["magic", "drain"],        "note": "Greater Vampiric Touch"},

    # Stones & Monster Weapons (145..151)
    145: {"dice": (1, 10), "dmg": "Force",      "props": [],                        "note": "Dragon breath & claws"},
    146: {"dice": (2, 6),  "dmg": "Force",      "props": [],                        "note": "Elder Dragon breath"},
    147: {"dice": (1, 8),  "dmg": "Slashing",   "props": ["finesse"],               "note": "Agile Taguel claws (Finesse)"},
    148: {"dice": (1, 10), "dmg": "Slashing",   "props": ["finesse"],               "note": "Apex Taguel fangs (Finesse)"},
    149: {"dice": (1, 10), "dmg": "Necrotic",   "props": [],                        "note": "Risen claws"},
    150: {"dice": (1, 12), "dmg": "Necrotic",   "props": ["heavy"],                 "note": "Entombed talons"},
    151: {"dice": (2, 8),  "dmg": "Necrotic",   "props": ["magic"],                 "note": "Grima's Fell Breath"},
}


def classify_item(it: dict) -> dict:
    iid = it["item_id"]
    name = it["name"]
    mt = it["might"]
    crt = it["crit"]
    r2 = it["max_range"]

    # Determine family from Awakening's verified item_id bands
    if 1 <= iid <= 34:
        cat = "Sword"
        base_dmg = "Slashing"
        base_props = ["versatile"] if mt >= 10 else ["finesse"]
        dice = (1, 6) if mt <= 5 else (1, 8) if mt <= 10 else (1, 10) if mt <= 14 else (2, 6)
    elif 35 <= iid <= 57:
        cat = "Lance"
        base_dmg = "Piercing"
        base_props = ["reach"] + (["thrown"] if r2 >= 2 else [])
        dice = (1, 6) if mt <= 5 else (1, 8) if mt <= 8 else (1, 10) if mt <= 14 else (2, 6)
    elif 58 <= iid <= 81:
        cat = "Axe"
        base_dmg = "Slashing"
        base_props = ["thrown"] if r2 >= 2 else (["heavy"] if mt >= 10 else ["versatile"])
        dice = (1, 6) if mt <= 5 else (1, 8) if mt <= 8 else (1, 10) if mt <= 11 else (1, 12) if mt <= 16 else (2, 6)
    elif 82 <= iid <= 101:
        cat = "Bow"
        base_dmg = "Piercing"
        base_props = ["ranged_dex"] + (["heavy"] if mt >= 12 else [])
        dice = (1, 6) if mt <= 5 else (1, 8) if mt <= 10 else (1, 10) if mt <= 14 else (2, 6)
    elif 102 <= iid <= 132:
        cat = "Tome"
        if iid in (102, 103, 104, 105, 106, 126, 127):
            base_dmg = "Fire"
        elif iid in (107, 108, 109, 110, 111, 128, 129):
            base_dmg = "Lightning"
        elif iid in (112, 113, 114, 115, 116, 117, 130, 131):
            base_dmg = "Force"
        elif iid == 118:
            base_dmg = "Radiant"
        else:
            base_dmg = "Necrotic"
        base_props = ["magic"]
        dice = (1, 6) if mt <= 3 else (1, 8) if mt <= 6 else (1, 10) if mt <= 10 else (2, 6) if mt <= 13 else (2, 8)
    elif 133 <= iid <= 144:
        cat = "Staff"
        base_dmg = "None"
        base_props = ["magic"]
        dice = (0, 0)
    elif 145 <= iid <= 151:
        cat = "Stone"
        base_dmg = "Force"
        base_props = []
        dice = (1, 10)
    else:
        cat = "Item"
        base_dmg = "None"
        base_props = []
        dice = (0, 0)

    crit_thr = 18 if crt >= 45 else (19 if crt >= 15 else 20)
    note = ""

    if iid in SPECIAL_OVERRIDES:
        ov = SPECIAL_OVERRIDES[iid]
        if "dice" in ov:  dice = ov["dice"]
        if "dmg" in ov:   base_dmg = ov["dmg"]
        if "props" in ov: base_props = list(ov["props"])
        if "crit" in ov:  crit_thr = ov["crit"]
        note = ov.get("note", "")

    return {
        "item_id": iid,
        "name": name,
        "category": cat,
        "dice_count": dice[0],
        "dice_sides": dice[1],
        "damage_type": base_dmg,
        "crit_threshold": crit_thr,
        "props": base_props,
        "note": note,
    }


def main():
    cat = json.load(open(CATALOG))
    items = [classify_item(it) for it in cat["items"]]
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps({
        "version": 1,
        "description": "Fire Emblem: Awakening 5e per-weapon dice, properties & damage types (all 202 items)",
        "weapons": items,
    }, indent=2) + "\n")

    # Emit compiled C default lookup table (indexed by item_id 0..201)
    max_id = max(w["item_id"] for w in items)
    by_id = {w["item_id"]: w for w in items}
    lines = [
        "/* AUTO-GENERATED by scripts/generate_weapons_5e.py from data/weapons_5e.json */",
        '#include "fe5e_rules.h"',
        "",
        f"const Fe5eWeaponProfile g_fe5e_weapon_defaults[{max_id + 1}] = {{",
    ]
    for iid in range(max_id + 1):
        w = by_id.get(iid)
        if not w or w["dice_count"] == 0:
            lines.append(f"    /* {iid:3d} */ {{ 0, 0, 0, FE5E_DMG_NONE, 20, 0 }},")
        else:
            mask = 0
            for p in w["props"]:
                mask |= PROP_BITS[p]
            dt = DMG_TYPES[w["damage_type"]]
            nm = w["name"].replace("*/", "")
            lines.append(
                f"    /* {iid:3d} {nm:18s} */ {{ 1, {w['dice_count']}, {w['dice_sides']}, "
                f"(Fe5eDamageType){dt}, {w['crit_threshold']}, 0x{mask:04X}u }},"
            )
    lines.append("};")
    lines.append(f"const uint32_t g_fe5e_weapon_defaults_count = {max_id + 1}u;")
    lines.append("")

    # Emit exact Shift-JIS MIID_H_* help-key table from GameData.bin.lz for Slice 1.7 (Mess::Get hook)
    gd = egc.decompress_lz11(GAMEDATA_LZ.read_bytes())
    gd_labels = egc.parse_region2_labels(gd)
    hkey_rows = []
    seen_keys = set()
    for _n, off in [x for x in gd_labels if x[0].startswith("IID_") and not x[0].startswith("IID_REFINE")]:
        iid = struct.unpack_from("<H", gd, off + 0x14)[0]
        w = by_id.get(iid)
        if not w or w["dice_count"] == 0:
            continue
        h_off = struct.unpack_from("<I", gd, off + 0x10)[0]
        raw = gd[0x20 + h_off : gd.index(b"\x00", 0x20 + h_off)]
        if not raw.startswith(b"MIID_H_") or raw in seen_keys:
            continue
        seen_keys.add(raw)
        wexp = gd[off + 0x1C]
        mt   = gd[off + 0x20]
        eff  = gd[off + 0x30]
        esc  = "".join(chr(b) if 0x20 <= b <= 0x7E and b not in (0x22, 0x5C) else f"\\{b:03o}" for b in raw)
        nm   = w["name"].replace("*/", "")
        hkey_rows.append(f'    /* {iid:3d} {nm:18s} */ {{ "{esc}", {iid}u, {wexp}u, {mt}u, 0x{eff:02X}u }},')

    lines.append(f"const Fe5eWeaponHelpKey g_fe5e_weapon_hkeys[{len(hkey_rows)}] = {{")
    lines.extend(hkey_rows)
    lines.append("};")
    lines.append(f"const uint32_t g_fe5e_weapon_hkeys_count = {len(hkey_rows)}u;")
    lines.append("")
    OUT_C.write_text("\n".join(lines))
    print(f"Generated {OUT_JSON} ({len(items)} items) and {OUT_C} ({max_id + 1} entries, {len(hkey_rows)} help keys)")


if __name__ == "__main__":
    main()
