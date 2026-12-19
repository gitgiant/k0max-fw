#!/bin/sh
# Fetches everything the build needs into this folder (all git-ignored):
#   qmk_firmware/   Keychron's QMK tree at the commit this repo is built against
#   .toolchain/arm  Arm's GNU toolchain (macOS on Apple silicon; elsewhere install arm-none-eabi-gcc yourself)
#   .venv/          the qmk command and the Python packages the build uses
# Needs git, curl and python3. Flashing also needs dfu-util (brew install dfu-util).
set -e
cd "$(dirname "$0")"
REPO=https://github.com/Keychron/qmk_firmware
COMMIT=c8b2b237b4ef09765e48cbb5c1fdb0afd164289f   # branch wls_2025q1, 2025-09-11
ARM=https://developer.arm.com/-/media/Files/downloads/gnu/13.3.rel1/binrel/arm-gnu-toolchain-13.3.rel1-darwin-arm64-arm-none-eabi.tar.xz

if [ ! -d qmk_firmware/.git ]; then
    git init -q qmk_firmware
    git -C qmk_firmware remote add origin "$REPO"
fi
if [ "$(git -C qmk_firmware rev-parse HEAD 2>/dev/null)" != "$COMMIT" ]; then
    git -C qmk_firmware fetch -q --depth 1 origin "$COMMIT"
    git -C qmk_firmware checkout -q FETCH_HEAD
    git -C qmk_firmware submodule update --init --recursive --depth 1
fi

if [ ! -x .toolchain/arm/bin/arm-none-eabi-gcc ] && ! command -v arm-none-eabi-gcc >/dev/null; then
    if [ "$(uname -sm)" = "Darwin arm64" ]; then
        mkdir -p .toolchain/arm
        curl -fL -o .toolchain/arm.tar.xz "$ARM"
        tar -xf .toolchain/arm.tar.xz -C .toolchain/arm --strip-components 1
        rm .toolchain/arm.tar.xz
    else
        echo "Install arm-none-eabi-gcc (with newlib) and run this again." >&2
        exit 1
    fi
fi

if [ ! -x .venv/bin/qmk ]; then
    python3 -m venv .venv
    .venv/bin/pip install -q qmk -r qmk_firmware/requirements.txt
fi
echo "Ready: qmk_firmware at $(git -C qmk_firmware rev-parse --short HEAD)"
