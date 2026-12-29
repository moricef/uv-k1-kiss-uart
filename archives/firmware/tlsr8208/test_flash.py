"""Run flash.py against a simulated chip with read errors, bad writes and lost contacts."""
import random
import sys

import flash

flash.beep = lambda name: None
flash.say = lambda text: None
backup = open(sys.argv[2], 'rb').read()
new, old = flash.load(sys.argv[1]), flash.load(sys.argv[2])


class Fake:
    def __init__(self, seed, mem):
        self.r, self.mem, self.gone, self.rebooted, self.lost = random.Random(seed), bytearray(mem), 0, 0, 0

    def cmd(self, text, timeout=0):
        w = text.split()
        if self.gone:
            self.gone -= 1
            return 'ERR'
        if self.r.random() < 0.01:
            self.gone, self.lost = self.r.randrange(1, 30), self.lost + 1
            return ''
        noise = self.r.random() < 0.1
        if w[0] in ('timing', 'activate'):
            return 'OK'
        if w[0] == 'sws-write':
            self.rebooted += 1
            return 'OK'
        if w[0] == 'sws-read':
            out = b'\xfe\x91\x55'
        elif w[1] == 'status':
            out = b'\0'
        elif w[1] == 'read':
            a = int(w[2], 16)
            out = bytes(self.mem[a:a + int(w[3])])
        else:
            a = int(w[2], 16)
            assert a < 0x10000 and a % 128 == 0 and not self.rebooted
            if w[1] == 'erase-sector':
                assert a % 4096 == 0
                if not noise:
                    self.mem[a:a + 4096] = b'\xff' * 4096
            else:
                for i, b in enumerate(int(x, 16) for x in w[3:]):
                    self.mem[a + i] &= b ^ (noise and i == 5)
            return 'OK'
        if noise:
            out = bytes([out[0] ^ 1]) + out[1:]
        return 'DATA ' + out.hex(' ')


for seed in range(20):
    chip = Fake(seed, backup)
    flash.run(chip, new, backup, 60)
    assert chip.mem[:len(new)] == new and chip.mem[len(new):] == backup[len(new):]
    done = chip.rebooted
    assert done <= 1
    lost = chip.lost
    chip.rebooted = 0
    flash.run(chip, old, backup, 60)
    assert bytes(chip.mem) == backup
    assert lost
for addr in (0x1F000,):
    other = bytearray(backup)
    other[addr] ^= 1
    chip = Fake(99, other)
    try:
        flash.run(chip, new, backup, 60)
    except SystemExit:
        assert chip.mem == other and not chip.rebooted
    else:
        raise AssertionError('autre kit accepté')
print('PASS 20 écritures et 20 restaurations simulées')
