"""Receive the KISS TNC key-2 test frame without writing to the serial port."""
import glob
import os
import select
import sys
import termios
import time

from kiss_host import addr, decode, kiss, open_port


class Key2Frame:
    """Match a key-2 frame across serial reads or BLE notifications."""
    expected = kiss(addr('APZK1', 0) + addr('NOCALL', 1) + b'\x03\xf0>UV-K1 KISS TNC test')

    def __init__(self):
        self.buf = bytearray()

    def feed(self, data):
        # The test frame has no escaped bytes. Only the six source characters vary.
        buf, expected = self.buf, self.expected
        for b in data:
            buf.append(b)
            if len(buf) > len(expected):
                del buf[0]
            if buf[:9] == expected[:9] and buf[15:] == expected[15:]:
                call = ''.join(chr(c >> 1) for c in buf[9:15]).rstrip()
                if call.isascii() and call.isalnum() and buf[9:16] == addr(call, 1):
                    return decode(buf[2:-1])


def check_link(port, timeout=60):
    fd = open_port(port, read_only=True)
    try:
        termios.tcflush(fd, termios.TCIFLUSH)
        print(f'Écoute sur {port} à 38400 bauds. Appuyer sur 2 dans KISS TNC.', flush=True)
        end = time.monotonic() + timeout
        parser = Key2Frame()
        received = 0
        while time.monotonic() < end:
            if not select.select([fd], [], [], max(0, end - time.monotonic()))[0]:
                break
            data = os.read(fd, 512)
            if not data:
                raise OSError('Port déconnecté')
            received += len(data)
            frame = parser.feed(data)
            if frame:
                print('PASS KISS', frame)
                return True
        print(f'Échec après {timeout:g} s. {received} octets reçus, aucune trame de test valide.')
        return False
    finally:
        os.close(fd)


if __name__ == '__main__':
    port = sys.argv[1] if len(sys.argv) > 1 else ''
    if not port:
        ports = sorted(glob.glob('/dev/ttyUSB*'))
        if not ports:
            sys.exit('Aucun câble USB-UART détecté. Brancher le câble K-Plug au PC ou préciser PORT=/dev/…')
        if len(ports) > 1:
            sys.exit('Préciser PORT= parmi ' + ', '.join(ports))
        port = ports[0]
    try:
        sys.exit(0 if check_link(port) else 1)
    except (OSError, termios.error) as error:
        sys.exit(f'{port} — {error}')
