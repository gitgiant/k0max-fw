#!/bin/sh
# Builds the K0 Max firmware. Output: keychron_k0_max_midi.bin in this folder.
#   ./build.sh          build
#   ./build.sh flash    build, then flash a numpad that is in DFU mode (see README.md)
set -e
cd "$(dirname "$0")"
[ -x .venv/bin/qmk ] && [ -d qmk_firmware/.git ] || ./setup.sh
PATH="$PWD/.venv/bin:$PWD/.toolchain/arm/bin:$PATH"
export PATH
make -C qmk_firmware keychron/k0_max:midi QMK_USERSPACE="$PWD" SKIP_GIT=yes
if [ "$1" = flash ]; then
    dfu-util -a 0 -d 0483:DF11 -s 0x08000000:leave -D keychron_k0_max_midi.bin
fi
