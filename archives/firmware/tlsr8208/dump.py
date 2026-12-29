"""Dump the kit's flash through the read-only ESP32 SWS adapter, with hand-held contacts.

Each block must read back identically twice, with the chip ID checked after it.
Progress survives contact losses and restarts. Nothing is written to flash.
"""
import subprocess
import sys
import time
from pathlib import Path

import serial

PORT, OUT = sys.argv[1], Path(sys.argv[2])
LIMIT = float(sys.argv[3]) if len(sys.argv) > 3 else 540
SIZE, BLOCK = 0x20000, 128
TIMINGS = ('1 5 4 3 2', '2 6 5 3 3', '1 4 4 1 2')
SOUNDS = '/usr/share/sounds/freedesktop/stereo/{}.oga'


def beep(name):
    subprocess.Popen(['paplay', SOUNDS.format(name)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def say(text):
    print(time.strftime('%H:%M:%S'), text, flush=True)


dev = serial.Serial()
dev.port, dev.baudrate, dev.timeout = PORT, 115200, 0.05
dev.dtr = dev.rts = False
dev.open()
dev.rts = True  # reset the adapter
time.sleep(0.1)
dev.rts = False
time.sleep(1.5)


def cmd(text, timeout=2.0):
    dev.reset_input_buffer()
    dev.write(text.encode() + b'\n')
    buf, end = b'', time.monotonic() + timeout
    while time.monotonic() < end:
        buf += dev.read(max(1, dev.in_waiting))
        for line in buf.split(b'\n')[:-1]:
            line = line.strip()
            if line.startswith((b'OK', b'ERR', b'DATA')):
                return line.decode('ascii', 'replace')
    return ''


def data(text, count):
    reply = cmd(text)
    try:
        raw = bytes(int(x, 16) for x in reply.split()[1:]) if reply.startswith('DATA') else b''
    except ValueError:
        raw = b''
    return raw if len(raw) == count else None


part = OUT.with_suffix('.part')
image = bytearray(part.read_bytes()) if part.exists() else bytearray()
del image[len(image) // BLOCK * BLOCK:]
deadline, linked, chip, shown = time.monotonic() + LIMIT, False, None, -1
tries = 0
say(f'Attente du contact, reprise à 0x{len(image):05X}')
while len(image) < SIZE and time.monotonic() < deadline:
    if not linked:
        # Longer released times tolerate the slow rise of a weak pull-up.
        cmd('timing ' + TIMINGS[tries % len(TIMINGS)])
        tries += 1
        reply = cmd('activate 0 1500', 4)
        if not reply.startswith('OK'):
            continue
        say(reply)
        chip = data('sws-read 0x7d 3', 3)
        jedec = data('flash id', 3)
        say(f'Flash JEDEC {jedec.hex(" ") if jedec else "?"}')
        if not chip or chip[1:] != b'\x91\x55' or not jedec or jedec in (bytes(3), b'\xff' * 3):
            say('Réponse douteuse, nouvel essai')
            continue
        linked = True
        beep('service-login')
    read = f'flash read 0x{len(image):06X} {BLOCK}'
    # A block is accepted once two reads agree. Isolated bit errors are retried.
    seen, first = set(), None
    for _ in range(8):
        block = data(read, BLOCK)
        if block in seen:
            first = block
            break
        if block:
            seen.add(block)
    if data('sws-read 0x7d 3', 3) != chip and data('sws-read 0x7d 3', 3) != chip:
        first = None
    if first:
        image += first
        part.write_bytes(image)
        step = len(image) * 10 // SIZE
        if step != shown:
            shown = step
            say(f'{step * 10} %')
    else:
        linked = False
        say(f'Contact perdu ou lecture instable à 0x{len(image):05X}')
        beep('dialog-warning')

if len(image) == SIZE:
    OUT.write_bytes(image)
    part.unlink()
    say(f'Terminé : {OUT}')
    # The CPU was halted for the dump: reboot it (register 0x6f, bit 5).
    say('Redémarrage du kit : ' + cmd('sws-write 0x6f 0x20'))
    beep('complete')
else:
    say(f'Temps écoulé, {len(image)} octets conservés dans {part}')
    sys.exit(1)
