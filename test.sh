#!/bin/sh
# Runs the engine's checks on this computer (needs a C compiler; no numpad).
set -e
cd "$(dirname "$0")"
K=keyboards/keychron/k0_max/keymaps/midi
OUT="${TMPDIR:-/tmp}/k0_engine_test"
cc -std=c11 -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-deprecated-declarations -fsanitize=address,undefined -I "$K" -o "$OUT" tests/engine_test.c "$K/engine.c"
"$OUT"
