#!/usr/bin/python3
"""Send AT commands to the kit: /usr/bin/python3 at.py ADDRESS 'AT+NAME?' 'AT+STACK?' ..."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'App/apps/kisstnc/test'))
from check_bt import main, uuid, wait_for


def session(commands):
    def talk(chars, subscribe, write):
        got = bytearray()
        subscribe(chars[uuid('ff21')], got.extend)
        for command in commands:
            got.clear()
            write(command.encode() + b'\r\n')
            wait_for(lambda: got.endswith((b'OK\r\n', b'ERROR\r\n')), 3)
            print(command, '->', ' '.join(got.decode('ascii', 'replace').split()) or 'pas de réponse', flush=True)
    return talk


if __name__ == '__main__':
    main(sys.argv[1].upper(), session(sys.argv[2:]))
