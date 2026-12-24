#!/bin/sh
# Runs the engine's and the protocol's checks on this computer (needs a C compiler; no numpad).
set -e
cd "$(dirname "$0")"
K=keyboards/keychron/k0_max/keymaps/midi
OUT="${TMPDIR:-/tmp}/k0_test"
CC="cc -std=c11 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-deprecated-declarations -fsanitize=address,undefined -I $K"
$CC -o "$OUT" tests/engine_test.c "$K/engine.c"
"$OUT"
$CC -o "$OUT" tests/protocol_test.c "$K/engine.c" "$K/lights.c" "$K/fxlights.c" "$K/sysex.c"
"$OUT"
# The host tool, against a numpad made of memory.
$CC -o "$OUT" tests/sim.c "$K/engine.c" "$K/lights.c" "$K/fxlights.c" "$K/sysex.c"
python3 tools/k0.py --sim "$OUT" check > "$OUT.log" || { cat "$OUT.log"; exit 1; }
echo "host tool: $(grep -c '^ok ' "$OUT.log") checks, $(tail -1 "$OUT.log")"
# The editor's protocol and profile code, against the same numpad (skipped where node is not installed).
if command -v node >/dev/null; then node tests/editor_test.mjs "$OUT"; else echo "editor: not checked (no node)"; fi
