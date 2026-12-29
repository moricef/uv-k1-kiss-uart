"""Receive KISS from a stock TIDRADIO KIT via Linux BlueZ, without pairing.
Protocol: https://github.com/PACKET-P/tidradio-bl1-kiss/blob/main/docs/STOCK-PROTOCOL.md
"""
import re
import sys
import time
from contextlib import ExitStack, suppress

import dbus
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

from check_link import Key2Frame

BLUEZ = 'org.bluez'
ADAPTER = BLUEZ + '.Adapter1'
DEVICE = BLUEZ + '.Device1'
SERVICE = BLUEZ + '.GattService1'
CHAR = BLUEZ + '.GattCharacteristic1'
TELINK_BASE = '00010203-0405-0607-0809-0a0b0c0d'


NAMES = ('TIDRADIO KIT', 'K1 KISS')


def uuid(short):
    return '0000' + short + '-0000-1000-8000-00805f9b34fb'


def characteristics(objects, device, service='ff00'):
    services = {p for p, obj in objects.items() if SERVICE in obj
                and obj[SERVICE]['Device'] == device and obj[SERVICE]['UUID'] == uuid(service)}
    return {c['UUID']: p for p, obj in objects.items()
            if (c := obj.get(CHAR)) and c['Service'] in services}


def show_device_info(objects, path, interface):
    fields = {'2a24': 'Modèle', '2a27': 'Révision matérielle', '2a26': 'Firmware',
              '2a28': 'Logiciel', '2a29': 'Fabricant', '2a50': 'PnP ID'}
    chars = characteristics(objects, path, '180a')
    for code, label in fields.items():
        key = chars.get(uuid(code))
        value = 'absent'
        if key:
            if 'read' not in objects[key][CHAR].get('Flags', []):
                value = 'non lisible'
            else:
                try:
                    data = bytes(interface(key, CHAR).ReadValue(dbus.Dictionary(signature='sv')))
                    value = data.hex(' ') if code == '2a50' else data.rstrip(b'\0').decode('utf-8', 'replace')
                except dbus.DBusException as error:
                    value = error.get_dbus_name()
        print(f'{label} ({code.upper()}) — {value or "vide"}')


def wait_for(predicate, seconds):
    end = time.monotonic() + seconds
    context = GLib.MainContext.default()
    while time.monotonic() < end:
        while context.pending():
            context.iteration(False)
        result = predicate()
        if result:
            return result
        time.sleep(0.1)


def cleanup(method):
    with suppress(dbus.DBusException):
        method()


def listen(chars, subscribe, write_control):
    parser = Key2Frame()
    replies = bytearray()
    frames = []
    received = 0

    def on_bytes(data):
        nonlocal received
        received += len(data)
        frame = parser.feed(data)
        if frame:
            frames.append(frame)

    if uuid('ff01') not in chars:
        raise RuntimeError('Profil BLE FF00/FF01 absent. Vérifier le modèle du kit.')
    subscribe(chars[uuid('ff01')], on_bytes)
    if uuid('ff21') in chars and uuid('ff22') in chars:
        # Only the dongle control channel is queried. Never write UART data (FF02).
        try:
            subscribe(chars[uuid('ff21')], replies.extend)
            write_control(b'AT+BAUD?\r\n')
            match = wait_for(lambda: re.search(rb'\+BAUD:\s*(\d+)\s*bps', replies), 3)
            if match:
                baud = int(match[1])
                print(f'Débit UART du kit — {baud} bauds')
                if baud in (9600, 38400):
                    print(f'KISS TNC 1.3 — vérifier que le K1 affiche « 5 Baud {baud} ».')
                else:
                    print('Débit non pris en charge par KISS TNC 1.3. Aucun réglage modifié.')
            else:
                print('Le kit ne confirme pas son débit.')
        except dbus.DBusException as error:
            print(f'Débit inconnu ({error}).')
    else:
        print('Débit inconnu, ce kit ne présente pas le canal de commande FF21/FF22.')
    print('Écoute BLE. Appuyer sur 2 dans KISS TNC en mode K-PLUG ou RX UART.', flush=True)
    if not wait_for(lambda: frames, 60):
        raise RuntimeError(f'{received} octets reçus en 60 s, aucune trame de test valide.')
    print('PASS KISS BLE', frames[0])


def main(address, action=listen, show_profile=False):
    DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    def interface(path, name):
        return dbus.Interface(bus.get_object(BLUEZ, path), name)

    objects = interface('/', 'org.freedesktop.DBus.ObjectManager').GetManagedObjects
    adapter = next((p for p, o in objects().items() if o.get(ADAPTER, {}).get('Powered')), None)
    if not adapter:
        raise RuntimeError('Activer le Bluetooth du PC.')
    radio = interface(adapter, ADAPTER)

    def find_kit():
        found = {}
        for path, obj in objects().items():
            dev = obj.get(DEVICE, {})
            if dev.get('Adapter') != adapter:
                continue
            if (address and dev['Address'] == address) or (not address and dev.get('Name') in NAMES):
                found[path] = dev
        if len(found) > 1:
            raise RuntimeError('Plusieurs kits. Préciser BT= parmi ' + ', '.join(d['Address'] for d in found.values()))
        return next(iter(found.items()), None)

    print('Recherche du kit…', flush=True)
    radio.SetDiscoveryFilter(dbus.Dictionary({'Transport': 'le'}, signature='sv'))
    radio.StartDiscovery()
    try:
        kit = wait_for(find_kit, 15)
    finally:
        cleanup(radio.StopDiscovery)
    if not kit:
        raise RuntimeError('Kit introuvable. Allumer le kit et fermer Odmaster sur les autres appareils.')
    path, info = kit
    print('Kit sélectionné', info['Address'], flush=True)
    device = interface(path, DEVICE)
    with ExitStack() as stack:
        if not info.get('Connected'):
            device.Connect(timeout=25)
            stack.callback(cleanup, device.Disconnect)
        if not wait_for(lambda: objects().get(path, {}).get(DEVICE, {}).get('ServicesResolved'), 12):
            raise RuntimeError('Services BLE indisponibles.')

        def subscribe(char_path, callback):
            def changed(name, props, invalid):
                if name == CHAR and 'Value' in props:
                    callback(bytes(props['Value']))
            match = bus.add_signal_receiver(changed, signal_name='PropertiesChanged',
                                            dbus_interface='org.freedesktop.DBus.Properties',
                                            bus_name=BLUEZ, path=char_path)
            stack.callback(match.remove)
            char = interface(char_path, CHAR)
            char.StartNotify()
            stack.callback(cleanup, char.StopNotify)

        resolved = objects()
        if show_profile or action is None:
            details = resolved[path][DEVICE]
            print("Nom BLE", details.get('Name', '?'))
            for company, data in details.get('ManufacturerData', {}).items():
                print(f'Fabricant 0x{company:04X}', bytes(data))
            for obj in resolved.values():
                service = obj.get(SERVICE, {})
                if service.get('Device') == path:
                    print('Service', service['UUID'])
            for obj in resolved.values():
                char = obj.get(CHAR, {})
                service = resolved.get(char.get('Service'), {}).get(SERVICE, {})
                if service.get('Device') == path:
                    print('  ', service['UUID'][:8], char['UUID'], ','.join(char.get('Flags', [])))
            # Inspect the exposed value only. No OTA command, pairing or update.
            for key, obj in resolved.items():
                char = obj.get(CHAR, {})
                service = resolved.get(char.get('Service'), {}).get(SERVICE, {})
                if (service.get('Device') == path and service.get('UUID') == TELINK_BASE + '1911'
                        and char.get('UUID') == TELINK_BASE + '2b12' and 'read' in char.get('Flags', [])):
                    try:
                        data = interface(key, CHAR).ReadValue(dbus.Dictionary(signature='sv'))
                        print('Valeur lue 2B12 —', bytes(data).hex(' ') or 'vide')
                    except dbus.DBusException as error:
                        print('Lecture 2B12 —', error.get_dbus_name())
            show_device_info(resolved, path, interface)
            if action is None:
                return
        chars = characteristics(resolved, path)

        def write_control(data):
            control = interface(chars[uuid('ff22')], CHAR)
            control.WriteValue(dbus.ByteArray(data), dbus.Dictionary({'type': 'request'}, signature='sv'))

        if action is not listen and not address and info.get('Name') not in NAMES:
            raise RuntimeError('Le nom du périphérique n’est pas celui d’un kit connu. Préciser BT=.')
        return action(chars, subscribe, write_control)


if __name__ == '__main__':
    try:
        main(sys.argv[1].upper() if len(sys.argv) > 1 else '')
    except (dbus.DBusException, RuntimeError) as error:
        sys.exit(f'Bluetooth — {error}')
