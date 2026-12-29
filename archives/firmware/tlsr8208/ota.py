#!/usr/bin/python3
"""Update the kit over Bluetooth (Linux, BlueZ).

Usage: /usr/bin/python3 ota.py IMAGE [ADDRESS]
Hold the kit's button for 3 s first: the blue LED blinks while updates are accepted (2 min).
The original firmware needs no button. IMAGE can also be a backup of that firmware.
The kit checks the whole image before switching to it, and keeps the current one otherwise.
"""
import os
import select
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from flash import load

OTA = '00010203-0405-0607-0809-0a0b0c0d2b12'
NAME = 'K1 KISS'


def crc16(data):
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = crc >> 1 ^ (0xA001 if crc & 1 else 0)
    return crc


def packets(image):
    """Telink legacy OTA: start, 16-byte blocks with index and CRC, end."""
    yield b'\x01\xff'
    last = (len(image) - 1) // 16
    for i in range(last + 1):
        body = i.to_bytes(2, 'little') + image[16 * i:16 * i + 16].ljust(16, b'\xff')
        yield body + crc16(body).to_bytes(2, 'little')
    yield b'\x02\xff' + last.to_bytes(2, 'little') + (last ^ 0xFFFF).to_bytes(2, 'little')


def firmware(path):
    image = load(path)
    image = image[:int.from_bytes(image[24:28], 'little')]
    if image[6:8] != b'\x5d\x02' or len(image) >= 60 * 1024 or len(image) % 16 != 4:
        raise SystemExit('Image sans contrôle CRC ou trop grande pour une mise à jour Bluetooth')
    return image


def main(path, address=None, dry=False):
    import dbus
    image = firmware(path)
    bus = dbus.SystemBus()
    api = lambda p, i: dbus.Interface(bus.get_object('org.bluez', p), 'org.bluez.' + i)
    root = dbus.Interface(bus.get_object('org.bluez', '/'), 'org.freedesktop.DBus.ObjectManager')
    adapter = next(p for p, o in root.GetManagedObjects().items() if 'org.bluez.Adapter1' in o)

    def find():
        for p, o in root.GetManagedObjects().items():
            d = o.get('org.bluez.Device1', {})
            if d.get('Address') == address if address else d.get('Name') == NAME and 'RSSI' in d:
                return p

    def connect():
        """One attempt: a fresh scan, a short connection timeout, and the update characteristic."""
        # Forget the services seen under another firmware: same address, other handles.
        old = find()
        if old and not root.GetManagedObjects()[old]['org.bluez.Device1'].get('Paired'):
            api(adapter, 'Adapter1').RemoveDevice(old)
        api(adapter, 'Adapter1').StartDiscovery()
        end = time.monotonic() + 10
        while not (dev := find()) and time.monotonic() < end:
            time.sleep(0.2)
        api(adapter, 'Adapter1').StopDiscovery()
        if not dev:
            print('Kit introuvable : allumé, et déconnecté du téléphone ?', flush=True)
            return None
        device = api(dev, 'Device1')
        try:
            device.Connect(timeout=8)
        except dbus.DBusException as error:
            print('Connexion refusée, nouvel essai :', error.get_dbus_name().split('.')[-1], flush=True)
            try:
                device.Disconnect(timeout=5)  # cancels the pending attempt
            except dbus.DBusException:
                pass
            return None
        return dev, device

    end = time.monotonic() + 75
    while not (found := connect()):
        if time.monotonic() > end:
            raise SystemExit('Connexion impossible : rien n’a été envoyé')
    dev, device = found
    try:
        end, char = time.monotonic() + 20, None
        while not char and time.monotonic() < end:
            char = next((p for p, o in root.GetManagedObjects().items() if p.startswith(dev)
                         and o.get('org.bluez.GattCharacteristic1', {}).get('UUID') == OTA), None)
            time.sleep(0.3)
        if not char:
            raise SystemExit('Ce firmware ne propose pas la mise à jour Bluetooth')
        if dry:
            print('Connexion prête, rien envoyé')
            return
        fd, mtu = api(char, 'GattCharacteristic1').AcquireWrite({})
        fd, todo = fd.take(), list(packets(image))
        started = time.monotonic()
        for n, packet in enumerate(todo):
            if not select.select([], [fd], [], 10)[1]:
                raise SystemExit('Liaison bloquée : relancer la mise à jour')
            os.write(fd, packet)
            if n == 0:
                time.sleep(0.3)
            if n % 250 == 0:
                print(f'{100 * n // len(todo)} %', flush=True)
        # The kit restarts by itself, with the new image if it is valid. BlueZ may miss it.
        props = dbus.Interface(bus.get_object('org.bluez', dev), 'org.freedesktop.DBus.Properties')
        end = time.monotonic() + 15
        while props.Get('org.bluez.Device1', 'Connected') and time.monotonic() < end:
            time.sleep(0.2)
        print(f'Envoi terminé en {time.monotonic() - started:.0f} s. Vérifier le firmware en service : '
              'make bt-info BT=ADRESSE')
    except OSError as error:
        raise SystemExit(f'Liaison coupée pendant l’envoi ({error}) : l’ancien firmware reste en place')
    finally:
        try:
            device.Disconnect()
        except dbus.DBusException:
            pass


if __name__ == '__main__':
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    main(*sys.argv[1:])
