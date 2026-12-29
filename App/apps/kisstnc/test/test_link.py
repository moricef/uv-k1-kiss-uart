"""Exercise the read-only serial checker on a Linux pseudo-terminal."""
import os
import pty
import select
import subprocess
import sys
import termios
from pathlib import Path

from kiss_host import addr, kiss


def main():
    master, slave = pty.openpty()
    try:
        command = [sys.executable, '-B', str(Path(__file__).with_name('check_link.py')), os.ttyname(slave)]
        with subprocess.Popen(command, stdout=subprocess.PIPE, text=True) as proc:
            try:
                assert select.select([proc.stdout], [], [], 3)[0]
                assert '38400' in proc.stdout.readline()
                settings = termios.tcgetattr(slave)
                assert settings[4:6] == [termios.B38400] * 2
                assert settings[2] & (termios.CSIZE | termios.PARENB | termios.CSTOPB | termios.CRTSCTS) == termios.CS8
                frame = kiss(addr('APZK1', 0) + addr('F4ABC', 1) + b'\x03\xf0>UV-K1 KISS TNC test')
                os.write(master, b'noise' + frame.replace(b'test', b'bad!') + frame[:12])
                assert not select.select([proc.stdout], [], [], 0.1)[0]
                os.write(master, frame[12:])
                out, _ = proc.communicate(timeout=3)
                assert proc.returncode == 0 and 'PASS KISS F4ABC>APZK1' in out
                assert not select.select([master], [], [], 0)[0], 'unexpected serial output'
            finally:
                if proc.poll() is None:
                    proc.kill()
    finally:
        os.close(master)
        os.close(slave)
    print('PASS serial checker on PTY, 38400 8N1, no outbound bytes')


if __name__ == '__main__':
    main()
