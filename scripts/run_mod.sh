#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ZAKURO="${FE5E_ZAKURO:-$HOME/Games/fe-awakening-recomp/usr/bin/zakuro}"
ROM="${FE5E_ROM:-$HOME/Games/Fire Emblem - Awakening-Usa-Decrypted.3ds}"
MOD_SO="$ROOT/out/fe_awakening_5e.so"

export FE5E_WEAPONS_JSON="${FE5E_WEAPONS_JSON:-$ROOT/data/weapons_5e.json}"

if [[ ! -f "$MOD_SO" ]]; then
    echo "Mod library not built yet. Run: make build" >&2
    exit 1
fi

exec "$ZAKURO" "$ROM" --recompiled "$MOD_SO" "$@"
