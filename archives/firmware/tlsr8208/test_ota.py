"""Usage: test_ota.py IMAGE. Feeds ota.py's packets to a model of the library's otaWrite checks."""
import sys
from ota import crc16, firmware, packets

image = firmware(sys.argv[1])


def receive(stream):
    index, flash, size = -1, b'', 0
    for p in stream:
        op = int.from_bytes(p[:2], 'little')
        if op == 0xFF01:
            index = -1
        elif op == 0xFF02:
            last, inv = int.from_bytes(p[2:4], 'little'), int.from_bytes(p[4:6], 'little')
            ok = len(p) == 6 and last ^ inv == 0xFFFF and last == index == size >> 4
            return flash if ok else None
        else:
            if op != index + 1 or len(p) != 20 or crc16(p[:18]) != int.from_bytes(p[18:], 'little'):
                return None
            if op == 1:
                size = int.from_bytes(p[10:14], 'little')
            flash, index = flash + p[2:18], op


good = list(packets(image))
assert crc16(b'123456789') == 0x4B37
assert receive(good)[:len(image)] == image
assert receive(good[:50] + good[51:]) is None
assert receive(good[:50] + [good[50][:5] + b'\x00\x01' + good[50][7:]] + good[51:]) is None
assert receive(good[:-2] + good[-1:]) is None
print('PASS', len(good), 'packets,', len(image), 'bytes, lost / corrupt / truncated updates refused')
