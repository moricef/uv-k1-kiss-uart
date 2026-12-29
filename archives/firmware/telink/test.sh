#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gcc -std=c11 -O1 -g -DBRIDGE_TEST -Wall -Wextra -Werror -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie test.c app_att.c spp.c -o "$tmp/test"
python3 -B - <<'PY' | ASAN_OPTIONS=detect_leaks=0 "$tmp/test"
import sys
sys.path.insert(0, '../../../App/apps/kisstnc/test')
from kiss_host import addr, kiss
sys.stdout.buffer.write(kiss(addr('APZK1',0) + addr('F4MLV',1) + b'\x03\xf0>UV-K1 KISS TNC test'))
PY
