#!/usr/bin/env bash
# Build in a private staging tree. Never flash or generate an OTA package.
set -euo pipefail
cd "$(dirname "$0")"
sdk=${TELINK_SDK:-$PWD/../../../build/toolchains/tc_ble_single_sdk}
tools=${TC32:-$PWD/../../../build/toolchains/tc32}
rev=fbc17e70dec1f5151c405798554421c0443de8d2
out="$PWD/../../../build/telink-reference"
mkdir -p "$out"
export PATH="$tools/bin:$PATH" CCACHE_DISABLE=1
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
git -C "$sdk" archive "$rev" tc_ble_single_sdk | tar -xf - -C "$stage"
patch -s -d "$stage" -p1 < sdk.patch
src="$stage/tc_ble_single_sdk"
cp app_att.c app_att.h spp.c "$src/vendor/ble_module/"
for chip in B85 B87; do
    target=825x_module
    if [[ $chip == B87 ]]; then target=827x_module; fi
    dir="$src/cmake_builds/$chip/TC32-GCC_Toolchain"
    cmake -G Ninja -B "$dir" -S "$src" -DPROJECT_NAME=tc_ble_single_sdk_"$chip" \
      -DTOOLCHAIN_PATH="$tools" '-DTOOLCHAIN_NAME=TC32-GCC Toolchain' \
      -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_AR="$tools/bin/tc32-elf-ar" \
      -DCMAKE_RANLIB="$tools/bin/tc32-elf-ranlib" >"$out/$chip.log" 2>&1 || { tail -35 "$out/$chip.log"; exit 1; }
    ninja -C "$dir" -j4 "$target" >>"$out/$chip.log" 2>&1 || { tail -30 "$out/$chip.log"; exit 1; }
    grep -q "output done!" "$out/$chip.log"
    python3 check_image.py "$dir/$target.elf"
    tc32-elf-size "$dir/$target.elf"
    cp "$dir/$target.elf" "$out/$chip-evk.elf"
done
