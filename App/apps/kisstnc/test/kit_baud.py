"""Read the TIDRADIO KIT UART rate, or change it with explicit address and rate."""
import re
import sys
import time

import dbus

from check_bt import main, uuid, wait_for

CODES = {9600: 2, 38400: 5}


def control(chars, subscribe, write):
    if not all(uuid(key) in chars for key in ('ff21', 'ff22')):
        raise RuntimeError('Le kit ne présente pas le canal de commande FF21/FF22.')
    replies = bytearray()
    subscribe(chars[uuid('ff21')], replies.extend)

    def request(command):
        replies.clear()
        write(command + b'\r\n')
        if not wait_for(lambda: b'OK' in replies.replace(b'\0', b''), 3):
            raise RuntimeError(f'Pas de confirmation du kit pour {command!r}. Réponse {bytes(replies)!r}')
        return bytes(replies).replace(b'\0', b'').strip()

    return request


def rate(request):
    reply = request(b'AT+BAUD?')
    match = re.search(rb'\+BAUD:\s*(\d+)\s*bps', reply)
    if not match:
        raise RuntimeError(f'Débit non reconnu, réponse {reply!r}')
    baud = int(match[1])
    print(f'Débit lu sur le kit — {baud} bauds', flush=True)
    return baud


def read_rate(chars, subscribe, write):
    return rate(control(chars, subscribe, write))


def identify(chars, subscribe, write):
    request = control(chars, subscribe, write)
    rate(request)
    print('Version', request(b'AT+GMR').decode('ascii', 'replace'))


def configure(address, target=None):
    if target is None:
        return main(address, read_rate)
    if target not in CODES or not re.fullmatch(r'(?:[0-9A-F]{2}:){5}[0-9A-F]{2}', address):
        raise RuntimeError('Préciser BT=AA:BB:CC:DD:EE:FF et BAUD=9600 ou BAUD=38400.')

    def change(chars, subscribe, write):
        request = control(chars, subscribe, write)
        before = rate(request)
        if before == target:
            print('Débit déjà réglé. Aucun redémarrage.')
            return False
        if before not in CODES:
            raise RuntimeError('Débit initial non pris en charge. Aucun changement.')
        print(f'Réglage de {before} vers {target} bauds', flush=True)
        if request(f'AT+BAUD={CODES[target]}'.encode()) != b'OK':
            raise RuntimeError('Réponse inattendue à la commande de réglage.')
        time.sleep(0.3)
        print('Commande acceptée. Redémarrage du kit…', flush=True)
        try:
            write(b'AT+RST\r\n')
        except dbus.DBusException as error:
            # The reset may close the BLE link before the write response.
            print(f'Lien interrompu pendant le redémarrage — {error}')
        return True

    if main(address, change):
        time.sleep(7)
        if main(address, read_rate) != target:
            raise RuntimeError('Débit demandé non confirmé après redémarrage.')
        print(f'PASS UART {target} après reconnexion')
    return target


if __name__ == '__main__':
    try:
        address = sys.argv[1].upper() if len(sys.argv) > 1 else ''
        if sys.argv[2:] == ['--info']:
            main(address, identify, show_profile=True)
        elif sys.argv[2:] == ['--profile']:
            main(address, None)
        else:
            configure(address, int(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2] else None)
    except (dbus.DBusException, RuntimeError, ValueError) as error:
        sys.exit(f'Bluetooth — {error}')
