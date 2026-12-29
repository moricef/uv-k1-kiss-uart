"""Simulate the stock kit and BlueZ discovery without accessing Bluetooth."""
from contextlib import redirect_stdout
import io
import unittest
from unittest.mock import patch

import check_bt as bt
import kit_baud
from kiss_host import addr, kiss


class Kit:
    def __init__(self):
        self.objects = {
            '/adapter': {bt.ADAPTER: {'Powered': True}},
            '/kit': {bt.DEVICE: {'Name': 'TIDRADIO KIT', 'Address': '00:11:22:33:44:55',
                                 'Adapter': '/adapter', 'ServicesResolved': True}},
            '/svc': {bt.SERVICE: {'Device': '/kit', 'UUID': bt.uuid('ff00')}},
        }
        for short in ('ff01', 'ff02', 'ff21', 'ff22'):
            self.objects['/' + short] = {bt.CHAR: {'Service': '/svc', 'UUID': bt.uuid(short)}}
        self.baud = self.pending = 9600
        self.listeners = {}
        self.writes = []
        self.actions = []

    def get_object(self, service, path):
        return path

    def add_signal_receiver(self, callback, *, path, **kwargs):
        self.listeners[path] = callback
        return type('Match', (), {'remove': lambda _: self.listeners.pop(path)})()

    def interface(self, path, name):
        kit = self

        class Interface:
            def GetManagedObjects(self):
                return kit.objects

            def ReadValue(self, options):
                kit.actions.append((path, 'ReadValue'))
                return kit.objects[path][bt.CHAR]['Value']

            def WriteValue(self, data, options):
                kit.writes.append((path, bytes(data), options['type']))
                if data == b'AT+GMR\r\n':
                    kit.notify('/ff21', b'+VERSION: YHD BLE SLAVE Module VerLT807\r\nOK')
                    return
                if data in (b'AT+BAUD=5\r\n', b'AT+BAUD=2\r\n'):
                    kit.pending = 38400 if b'=5' in data else 9600
                    kit.notify('/ff21', b'\r\nOK\0\0')
                    return
                if data == b'AT+RST\r\n':
                    kit.baud = kit.pending
                    return
                assert data == b'AT+BAUD?\r\n'
                kit.notify('/ff21', b'+BAUD: ')
                kit.notify('/ff21', str(kit.baud).encode() + b'bps\r\nOK')
                if '/ff01' not in kit.listeners:
                    return
                frame = kiss(addr('APZK1', 0) + addr('F4ABC', 1) + b'\x03\xf0>UV-K1 KISS TNC test')
                kit.notify('/ff01', b'noise' + frame.replace(b'test', b'bad!'))
                for i in range(0, len(frame), 7):
                    kit.notify('/ff01', frame[i:i+7])

            def __getattr__(self, method):
                return lambda *a, **kw: kit.actions.append((path, method))

        return Interface()

    def notify(self, path, value):
        self.listeners[path](bt.CHAR, {'Value': value}, [])


class BluetoothTest(unittest.TestCase):
    def test_profile_reads_only_standard_fields(self):
        kit = Kit()
        kit.objects['/info'] = {bt.SERVICE: {'Device': '/kit', 'UUID': bt.uuid('180a')}}
        for code, value in [('2a24', b'BT425\x00'), ('2a26', b'LT807'), ('2a29', b'EHOLDER'),
                            ('2a28', b''), ('2a25', b'not needed')]:
            kit.objects['/' + code] = {bt.CHAR: {'Service': '/info', 'UUID': bt.uuid(code),
                                                'Value': value, 'Flags': ['read']}}
        output = io.StringIO()
        with patch.object(bt.dbus, 'SystemBus', return_value=kit), \
             patch.object(bt.dbus, 'Interface', kit.interface), redirect_stdout(output):
            bt.main('', None)
        for field in ('BT425', 'LT807', 'EHOLDER', '(2A27) — absent', '(2A28) — vide'):
            self.assertIn(field, output.getvalue())
        self.assertNotIn(('/2a25', 'ReadValue'), kit.actions)
        self.assertFalse(kit.writes)
        self.assertFalse(kit.listeners)

    def test_info(self):
        kit = Kit()
        kit.objects['/kit'][bt.DEVICE]['ManufacturerData'] = {0x0211: b'example'}
        output = io.StringIO()
        with patch.object(bt.dbus, 'SystemBus', return_value=kit), \
             patch.object(bt.dbus, 'Interface', kit.interface), redirect_stdout(output):
            bt.main('', kit_baud.identify, show_profile=True)
        for field in ('0x0211', bt.uuid('ff00'), 'VerLT807'):
            self.assertIn(field, output.getvalue())
        self.assertEqual([cmd for _, cmd, _ in kit.writes], [b'AT+BAUD?\r\n', b'AT+GMR\r\n'])

    def test_receive(self):
        kit = Kit()
        output = io.StringIO()
        with patch.object(bt.dbus, 'SystemBus', return_value=kit), \
             patch.object(bt.dbus, 'Interface', kit.interface), redirect_stdout(output):
            bt.main('')
        self.assertIn('9600 bauds', output.getvalue())
        self.assertIn('5 Baud 9600', output.getvalue())
        self.assertIn('PASS KISS BLE F4ABC>APZK1', output.getvalue())
        self.assertEqual(kit.writes, [('/ff22', b'AT+BAUD?\r\n', 'request')])
        self.assertIn(('/ff01', 'StartNotify'), kit.actions)
        self.assertIn(('/kit', 'Disconnect'), kit.actions)
        self.assertFalse(kit.listeners)

    def test_configure(self):
        kit = Kit()
        address = kit.objects['/kit'][bt.DEVICE]['Address']
        with patch.object(bt.dbus, 'SystemBus', return_value=kit), \
             patch.object(bt.dbus, 'Interface', kit.interface), \
             patch.object(kit_baud.time, 'sleep'), redirect_stdout(io.StringIO()):
            with self.assertRaises(RuntimeError):
                kit_baud.configure('', 38400)
            self.assertEqual(kit_baud.configure(address), 9600)
            self.assertEqual(kit_baud.configure(address, 38400), 38400)
            self.assertEqual(kit_baud.configure(address, 38400), 38400)
            self.assertEqual(kit_baud.configure(address, 9600), 9600)
        self.assertTrue(all(path == '/ff22' and mode == 'request' for path, _, mode in kit.writes))
        query, reset = b'AT+BAUD?\r\n', b'AT+RST\r\n'
        self.assertEqual([cmd for _, cmd, _ in kit.writes], [
            query, query, b'AT+BAUD=5\r\n', reset, query, query,
            query, b'AT+BAUD=2\r\n', reset, query])

    def test_wrong_device(self):
        kit = Kit()
        chars = bt.characteristics(kit.objects, '/other')
        with self.assertRaisesRegex(RuntimeError, 'FF01'):
            bt.listen(chars, None, None)


if __name__ == '__main__':
    unittest.main()
