"""Check the packed v8.0.0 app before publishing it or running the ARM test."""
from pathlib import Path
import struct
import zlib

app = Path(__file__).resolve().parents[1]
blob = (app / 'KISSTNC.app').read_bytes()
(magic, fmt, abi, api, size, crc, entry, flags, name, version, vma, caps,
 length, asset_crc) = struct.unpack_from('<4sHBBIIHH16s16sIIHH', blob)
code, assets = blob[64:64 + size], blob[64 + size:]

if not (magic == b'FAP1' and (fmt, abi, api) == (2, 1, 3) and flags & 1
        and name.rstrip(b'\0') == b'KISS TNC' and version.rstrip(b'\0') == b'1.3'
        and (vma, entry, caps) == (0x20000280, 0, 0x40)):
    raise SystemExit('Incompatible KISS TNC header')
if not (0 < size <= 4096 and len(code) == size and zlib.crc32(code) == crc
        and code == (app / 'kisstnc.bin').read_bytes()):
    raise SystemExit('Invalid overlay code, size or CRC')
if not (0 < length <= 3840 and len(assets) == length
        and zlib.crc32(assets) & 0xffff == asset_crc
        and assets == (app / 'kisstnc_assets.bin').read_bytes()):
    raise SystemExit('Invalid assets, size or CRC')
print(f'PASS FAP1 header and CRCs, overlay {size}/4096 B, assets {length} B')
