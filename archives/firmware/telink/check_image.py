"""Decode the Telink GATT table and advertisements in the linked image."""
from pathlib import Path
from struct import unpack_from
import subprocess
import sys
import uuid

elf = Path(sys.argv[1])
symbols = {}
for line in subprocess.check_output(['tc32-elf-nm', '-S', elf], text=True).splitlines():
    fields = line.split()
    if len(fields) == 4:
        addr, size, _, name = fields
        symbols[name] = (int(addr, 16), int(size, 16))

image = elf.with_suffix('.bin').read_bytes()

def value(name):
    offset, size = symbols[name]
    return image[offset:offset+size]

def uid(text):
    return uuid.UUID(text).bytes[::-1]

table = value('table')
def attr(i):
    # attribute_t is packed, with 32-bit pointers on TC32.
    count, perm, width, n, key, data, write, read = unpack_from('<HBBIIIII', table, 24*i)
    return count, perm, image[key:key+width], image[data:data+n], write

def verify():
    ota = 'ota_svc' in symbols
    count = 37 if ota else 29
    assert len(table) == (count + 1) * 24 and attr(0)[0] == count
    kiss = '0000000{}-ba2a-46c9-ae49-01b0961f68bb'
    nus = '6e40000{}-b5a3-f393-e0a9-e50e24dcca9e'
    assert value('tbl_advData') == bytes.fromhex('0201061107') + uid(kiss.format(1))
    if not ota:  # otherwise the name is a setting, checked by test_at.c
        assert value('tbl_scanRsp') == b'\x08\x09K1 KISS'
        assert attr(3)[3] == b'K1 KISS'
    for i, ids in ((12, [uid(kiss.format(k)) for k in (1, 3, 2)]),
                   (18, [uid(nus.format(k)) for k in (1, 3, 2)]),
                   (24, [bytes([k, 0xff]) for k in (0, 1, 2)])):
        service, notify, write = ids
        assert attr(i)[:4] == (11 if ota and i == 24 else 6, 1, b'\x00\x28', service)
        assert attr(i+1)[3] == bytes([0x12, i+2, 0]) + notify
        assert attr(i+2)[2] == notify
        assert attr(i+3)[1:3] == (3, b'\x02\x29')
        assert attr(i+4)[3] == bytes([0x0c, i+5, 0]) + write
        assert attr(i+5)[1:3] == (2, write)
        assert attr(i+5)[4] & ~1 == symbols['bridge_write'][0] & ~1
    if ota:
        ids = [uid('00010203-0405-0607-0809-0a0b0c0d' + k) for k in ('1912', '2b12')]
        assert attr(35)[:4] == (3, 1, b'\x00\x28', ids[0])
        assert attr(36)[3] == bytes([6, 37, 0]) + ids[1]
        assert attr(37)[1:3] == (3, ids[1]) and attr(37)[4] & ~1 == symbols['ota_write'][0] & ~1
        assert attr(30)[3] == b'\x12\x1f\x00\x21\xff' and attr(31)[2] == b'\x21\xff' and attr(32)[2] == b'\x02\x29'
        assert attr(33)[3] == b'\x0c\x22\x00\x22\xff' and attr(34)[1:3] == (2, b'\x22\xff')
        assert attr(34)[4] & ~1 == symbols['at_write'][0] & ~1
    print('PASS', elf.name, 'advertising,', count, 'GATT attributes, BLE KISS / NUS / FF00 UUIDs and write callbacks')

if not __debug__:
    sys.exit('Run without -O')
verify()
