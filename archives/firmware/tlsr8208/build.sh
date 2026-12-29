#!/usr/bin/env bash
# Build the KISS bridge for the LT-BT8208B board (TLSR8208, B80 family). Never flashes anything.
# The chip carries OTP code 0x10000000, which the public Telink libraries reject at startup:
# accept_code.py changes the expected value in our image. Do not redistribute that image
# without checking Telink's licence.
set -euo pipefail
cd "$(dirname "$0")"
root=$(cd ../../.. && pwd)
sdk=${B80_SDK:-$root/build/toolchains/tc_ble_sdk_3412}
crc=${CHECK_FW:-$root/build/toolchains/tc_ble_simple_sdk/b80_ble_sdk/script/tl_check_fw/check_fw}
tools=${TC32:-$root/build/toolchains/tc32}
rev=75cd3d9aa5c82a8ddd8136339bf67f71d67d9a55
out=$root/build/tlsr8208
export PATH="$tools/bin:$PATH"
tx=${TX:-GPIO_PB4} rx=${RX:-GPIO_PB2}
mkdir -p "$out"
stage=$(mktemp -d); trap 'rm -rf "$stage"' EXIT
git -C "$sdk" archive "$rev" b80_ble_sdk | tar -xf - -C "$stage"
patch -s -d "$stage" -p1 < sdk.patch
src=$stage/b80_ble_sdk obj=$stage/obj; mkdir "$obj"
cp ../telink/app_att.c ../telink/app_att.h ../telink/spp.c power.c at.c at.h "$src/vendor/8208_module/"
export SLEEP=${SLEEP:-1}
(cd "$src"
 find . \( -path './vendor/8208_module/*' -o -path './vendor/common/*' -o -path './drivers/*' \
    -o -path './common/*' -o -path './application/*' -o -path './boot/*' -o -path './stack/ble/*' \
    -o -path ./div_mod.S \) \( -name '*.c' -o -name '*.S' \) -print0 |
 xargs -0 -P4 -I{} sh -c '
    o=$1/$(echo "${2#./}" | tr / _).o
    case $2 in */8208_module/main.c) f="-Os -std=gnu99 -fpack-struct -fshort-enums -fshort-wchar -fms-extensions -Wall";; *.S) f="-DMCU_STARTUP_FLASH";;
        *) f="-O2 -std=gnu99 -fpack-struct -fshort-enums -fshort-wchar -fms-extensions -finline-small-functions -Wall";; esac
    tc32-elf-gcc -c -ffunction-sections -fdata-sections $f -I. -Idrivers -Icommon -Ivendor/common \
        -DCHIP_TYPE=CHIP_TYPE_8208 -D__PROJECT_B80_MODULE__=1 -DKIT_OTA -DSLEEP=${SLEEP:-1} -DUART_TX_PIN=$3 -DUART_RX_PIN=$4 "$2" -o "$o"' \
    _ "$obj" {} "$tx" "$rx") >"$out/build.log" 2>&1 || { grep -iE 'error' "$out/build.log" | head -20; exit 1; }
name=$out/k1-kiss-lt807kit
tc32-elf-ld --gc-sections -L "$src/proj_lib" -T "$src/boot.link" \
    -Map "$name.map" -o "$name.elf" "$obj"/*.o -llt_8208 -lfirmware_encrypt
tc32-elf-objcopy -O binary "$name.elf" "$name.bin"
call=$(tc32-elf-objdump -d "$name.elf" | sed -nE 's/^ *([0-9a-f]+):.*tjl.*<otp_protection_code_check>.*/\1/p')
python3 -B accept_code.py "$name.bin" "$call"
cp "$crc" "$stage/check_fw"; chmod +x "$stage/check_fw"
"$stage/check_fw" "$name.bin" >>"$out/build.log"
python3 -B ../telink/check_image.py "$name.elf"
free=$((0x844000 - 0x$(tc32-elf-nm "$name.elf" | sed -nE 's/^(\w+) . _end_bss_$/\1/p')))
((free >= 1024)) || { echo "Only $free bytes of RAM left for the stack"; exit 1; }
echo "Stack: $free bytes"
size=$(stat -c %s "$name.bin")
((size <= 61440)) || { echo "Image too large for the 60 KB update slot: $size"; exit 1; }
tc32-elf-size "$name.elf"
echo "UART TX=$tx RX=$rx"
