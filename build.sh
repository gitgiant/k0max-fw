#!/bin/sh
# Builds the K0 Max firmware. Output: keychron_k0_max_midi.bin in this folder.
#   ./build.sh          build
#   ./build.sh flash    build, then flash the numpad: one in DFU mode, or one on firmware 0.8 or
#                       later, which is sent there (see README.md)
set -e
cd "$(dirname "$0")"
[ -x .venv/bin/qmk ] && [ -d qmk_firmware/.git ] || ./setup.sh
PATH="$PWD/.venv/bin:$PWD/.toolchain/arm/bin:$PATH"
export PATH
make -C qmk_firmware keychron/k0_max:midi QMK_USERSPACE="$PWD" SKIP_GIT=yes
# The settings are saved from here on (config.h, WEAR_LEVELING_BACKING_SIZE). Firmware in there is erased with them.
SETTINGS_AT=$((0x15800))
size=$(($(wc -c < keychron_k0_max_midi.bin)))
if [ "$size" -gt "$SETTINGS_AT" ]; then
    echo "The firmware is $size bytes and runs into the settings at $SETTINGS_AT: not flashed." >&2
    exit 1
fi
echo "Room left before the settings: $((SETTINGS_AT - size)) bytes"
if [ "$1" = flash ]; then
    if ! dfu-util -l | grep -q 0483:df11; then
        .venv-tools/bin/python tools/k0.py dfu
        for _ in 1 2 3 4 5 6 7 8 9 10; do
            sleep 1
            if dfu-util -l | grep -q 0483:df11; then break; fi
        done
    fi
    dfu-util -a 0 -d 0483:DF11 -s 0x08000000:leave -D keychron_k0_max_midi.bin
fi
