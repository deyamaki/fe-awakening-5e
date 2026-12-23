#!/usr/bin/env bash
set -euo pipefail
if [[ $# -lt 2 ]]; then
    echo "Usage: $0 <output_file.c> <hex_addr1> [hex_addr2 ...]" >&2
    exit 1
fi
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export XDG_CONFIG_HOME="$ROOT/work/xdg_config"
export XDG_CACHE_HOME="$ROOT/work/xdg_cache"
export JAVA_HOME="$ROOT/tools/jdk25"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$ROOT/work/decomp"
exec "$ROOT/tools/ghidra_12.2_PUBLIC/support/analyzeHeadless" \
    "$ROOT/work/ghidra_proj" fe_awakening \
    -process fe_awakening.elf -noanalysis \
    -scriptPath "$ROOT/scripts" \
    -postScript DecompileTargets.java "$@"
