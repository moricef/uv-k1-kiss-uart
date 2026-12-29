"""Write a firmware image to the kit through the ESP32 SWS adapter, with hand-held contacts.

Usage: flash.py PORT IMAGE BACKUP
Only the firmware area (below 0x10000) is touched. Pass the backup as IMAGE to restore
the original. Sectors that already match are skipped, so a run can simply be repeated.
"""
import subprocess
import sys
import time
import zlib
from pathlib import Path

SIZE, AREA, SECTOR, BLOCK = 0x20000, 0x10000, 0x1000, 128
TIMINGS = ('1 5 4 3 2', '2 6 5 3 3', '1 4 4 1 2')
SOUNDS = '/usr/share/sounds/freedesktop/stereo/{}.oga'


def beep(name):
    subprocess.Popen(['paplay', SOUNDS.format(name)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def say(text):
    print(time.strftime('%H:%M:%S'), text, flush=True)


class Lost(Exception):
    pass


class Adapter:
    def __init__(self, port):
        import serial
        self.dev = serial.Serial()
        self.dev.port, self.dev.baudrate, self.dev.timeout = port, 115200, 0.05
        self.dev.dtr = self.dev.rts = False
        self.dev.open()
        self.dev.rts = True
        time.sleep(0.1)
        self.dev.rts = False
        time.sleep(1.5)

    def cmd(self, text, timeout=2.0):
        self.dev.reset_input_buffer()
        self.dev.write(text.encode() + b'\n')
        buf, end = b'', time.monotonic() + timeout
        while time.monotonic() < end:
            buf += self.dev.read(max(1, self.dev.in_waiting))
            for line in buf.split(b'\n')[:-1]:
                line = line.strip()
                if line.startswith((b'OK', b'ERR', b'DATA')):
                    return line.decode('ascii', 'replace')
        return ''


class Kit:
    def __init__(self, link, deadline):
        self.link, self.deadline, self.tries = link, deadline, 0

    def data(self, text, count):
        reply = self.link.cmd(text)
        try:
            raw = bytes(int(x, 16) for x in reply.split()[1:]) if reply.startswith('DATA') else b''
        except ValueError:
            return None
        return raw if len(raw) == count else None

    def alive(self):
        return any(self.data('sws-read 0x7d 3', 3) == b'\xfe\x91\x55' for _ in range(3))

    def connect(self):
        while time.monotonic() < self.deadline:
            self.link.cmd('timing ' + TIMINGS[self.tries % len(TIMINGS)])
            self.tries += 1
            if self.link.cmd('activate 0 1500', 4).startswith('OK') and self.alive() \
                    and any(self.data('flash status', 1) == b'\0' for _ in range(3)):
                say('Puce reconnue')
                beep('service-login')
                return
        raise TimeoutError

    def matches(self, addr, want):
        for _ in range(4):
            if self.data(f'flash read 0x{addr:06X} {len(want)}', len(want)) == want:
                return True
        return False

    def same(self, addr, want):
        """Like matches, but a mismatch counts only once the same other content is read 3 times."""
        other = {}
        while not self.matches(addr, want):
            block = self.data(f'flash read 0x{addr:06X} {len(want)}', len(want))
            if block is None:
                self.connect()
            elif block != want:
                other[block] = other.get(block, 0) + 1
                if other[block] == 3:
                    return False
        return True

    def sector_ok(self, addr, want):
        return all(self.matches(addr + i, want[i:i + BLOCK]) for i in range(0, SECTOR, BLOCK))

    def write_sector(self, addr, want):
        for _ in range(4):
            if not self.alive():
                raise Lost
            self.link.cmd(f'flash erase-sector 0x{addr:06X}', 7)
            for i in range(0, SECTOR, BLOCK):
                part = want[i:i + BLOCK]
                if part.strip(b'\xff'):
                    self.link.cmd(f'flash write 0x{addr + i:06X} ' + ' '.join(f'{b:02X}' for b in part), 4)
                if not self.matches(addr + i, part):
                    break
            else:
                return
        raise Lost


def run(link, image, backup, limit):
    kit = Kit(link, time.monotonic() + limit)
    # Sector 0 holds the boot signature: write it last.
    todo = [*range(SECTOR, len(image), SECTOR), 0]
    total, resumed = len(todo), True
    say('Attente du contact')
    kit.connect()
    checks = (0x1F000,)  # the 6-byte Bluetooth address; the firmware adds 2 bytes after it
    for a in checks:
        if not kit.same(a, backup[a:a + 6]):
            raise SystemExit("Réglages ou adresse différents de la sauvegarde : ce n'est pas ce kit. Rien n'est écrit.")
    while todo:
        addr = todo[0]
        want = image[addr:addr + SECTOR]
        try:
            if not (kit.matches(addr, want[:BLOCK]) and kit.sector_ok(addr, want)):
                kit.write_sector(addr, want)
            todo.pop(0)
            say(f'{total - len(todo)}/{total} secteurs écrits et vérifiés')
        except Lost:
            say(f'Contact perdu ou écriture instable à 0x{addr:05X}')
            beep('dialog-warning')
            kit.connect()
    for a in checks:
        if not kit.same(a, backup[a:a + 6]):
            raise SystemExit(f'ATTENTION : 0x{a:05X} a changé, ne pas redémarrer le kit')
    while not kit.alive():
        kit.connect()
    link.cmd('sws-write 0x6f 0x20')
    say('Tout est vérifié, redémarrage du kit demandé')
    beep('complete')


def load(path):
    raw = Path(path).read_bytes()
    size = int.from_bytes(raw[24:28], 'little')
    if raw[8:12] != b'KNLT' or not 0x1000 < size <= AREA or len(raw) < size \
            or zlib.crc32(raw[:size - 4]) ^ 0xFFFFFFFF != int.from_bytes(raw[size - 4:size], 'little'):
        raise SystemExit(f'Image invalide : {path}')
    raw = raw[:size]
    return raw + b'\xff' * (-len(raw) % SECTOR)


if __name__ == '__main__':
    saved = Path(sys.argv[3]).read_bytes()
    if len(saved) != SIZE:
        raise SystemExit('Sauvegarde incomplète')
    load(sys.argv[3])
    try:
        run(Adapter(sys.argv[1]), load(sys.argv[2]), saved, 900)
    except TimeoutError:
        say('Temps écoulé : écriture incomplète, relancer la même commande')
        sys.exit(1)
