"""Make the startup check accept OTP code 0x10000000, as the original firmware does.

The public Telink library passes -1 to otp_protection_code_check, which only accepts chips
without a code. The LT-BT8208B chip holds 0x10000000 at OTP address 0x3FB4 (read over SWS).
"""
import sys
from pathlib import Path

path = Path(sys.argv[1])
image = path.read_bytes()
old = bytes.fromhex('01a04002')  # tmovs r0,#1 ; tnegs r0,r0
new = bytes.fromhex('80a040f5')  # tmovs r0,#128 ; tshftls r0,r0,#21
call = int(sys.argv[2], 16) - 4  # address of the call, from the ELF
if image[call:call + 4] != old:
    raise SystemExit('Unexpected code before otp_protection_code_check')
path.write_bytes(image[:call] + new + image[call + 4:])
