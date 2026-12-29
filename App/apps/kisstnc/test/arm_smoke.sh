#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
arm-none-eabi-gcc -mcpu=cortex-m0 -mthumb -Os -Wall -Wextra -ffreestanding -nostdlib \
    -Wl,--section-start=.vectors=0,-Ttext=0x40,-Tbss=0x20001400,-e,reset \
    test/arm_smoke.c -o "$tmp/test.elf"
timeout 20 qemu-system-arm -M microbit -nographic -semihosting -kernel "$tmp/test.elf"
