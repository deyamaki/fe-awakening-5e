#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export XDG_CONFIG_HOME="$ROOT/work/xdg_config"
export XDG_CACHE_HOME="$ROOT/work/xdg_cache"
export JAVA_HOME="$ROOT/tools/jdk25"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$ROOT/work/ghidra_proj"
exec "$ROOT/tools/ghidra_12.2_PUBLIC/support/analyzeHeadless" \
    "$ROOT/work/ghidra_proj" fe_awakening \
    -import "$ROOT/work/fe_awakening.elf" \
    -processor ARM:LE:32:v6 \
    -overwrite \
    -analysisTimeoutPerFile 180
