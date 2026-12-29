"""Local BLE KISS interoperability test. No radio, UART device or kit access."""
import ctypes
import signal
import sys
from pathlib import Path
import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'App/apps/kisstnc/test'))
from kiss_host import addr, kiss

BLUEZ = 'org.bluez'
PROPS = 'org.freedesktop.DBus.Properties'
OBJECTS = 'org.freedesktop.DBus.ObjectManager'
SVC = BLUEZ + '.GattService1'
CHAR = BLUEZ + '.GattCharacteristic1'
ADV = BLUEZ + '.LEAdvertisement1'
BASE = '/test/k1kiss'
SERVICE = BASE + '/service0'
KISS = '0000000{}-ba2a-46c9-ae49-01b0961f68bb'


def sample():
    frame = kiss(addr('APZK1', 0) + addr('NOCALL', 1) + b'\x03\xf0>UV-K1 KISS TNC test')
    lib = ctypes.CDLL(sys.argv[1])
    out = ctypes.create_string_buffer(660)
    lib.demo_replay.argtypes = [ctypes.c_char_p, ctypes.c_uint, ctypes.c_void_p]
    size = lib.demo_replay(frame, len(frame), out)
    if size != len(frame) or out.raw[:size] != frame:
        raise RuntimeError('Erreur de rejeu du firmware')
    return out.raw[:size]


class Object(dbus.service.Object):
    def __init__(self, path, interface, properties):
        super().__init__(bus, path)
        self.object_path = path
        self.interface = interface
        self.props = dbus.Dictionary(properties, signature='sv')

    @dbus.service.method(PROPS, in_signature='s', out_signature='a{sv}')
    def GetAll(self, interface):
        return self.props if interface == self.interface else {}


class Application(dbus.service.Object):
    @dbus.service.method(OBJECTS, out_signature='a{oa{sa{sv}}}')
    def GetManagedObjects(self):
        return {obj.object_path: {obj.interface: obj.props} for obj in children}


class Characteristic(Object):
    def __init__(self, number, flags):
        super().__init__(SERVICE + '/char' + str(number), CHAR, {
            'Service': dbus.ObjectPath(SERVICE), 'UUID': KISS.format(number),
            'Flags': dbus.Array(flags, signature='s')})
        self.active = False
        self.timer = None
        self.value = b''

    @dbus.service.signal(PROPS, signature='sa{sv}as')
    def PropertiesChanged(self, interface, changed, invalidated):
        pass

    @dbus.service.method(CHAR, in_signature='a{sv}', out_signature='ay')
    def ReadValue(self, options):
        return dbus.ByteArray(self.value[int(options.get('offset', 0)):])

    @dbus.service.method(CHAR, in_signature='aya{sv}', out_signature='')
    def WriteValue(self, data, options):
        # Never forward a phone's data to a physical device.
        print(f'Écriture du client ({len(data)} octets) ignorée en simulation.', flush=True)

    @dbus.service.method(CHAR)
    def StartNotify(self):
        if not self.active:
            print('Client abonné aux notifications KISS.', flush=True)
            self.active = True
            self.timer = GLib.timeout_add(1000, self.send_frame)

    def send_frame(self):
        self.timer = None
        if self.active:
            frame = sample()
            self.emit(frame[:20])
            self.timer = GLib.timeout_add(80, self.tail, frame[20:])
        return False

    def emit(self, part):
        self.value = part
        self.PropertiesChanged(CHAR, {'Value': dbus.ByteArray(part)}, [])

    def tail(self, part):
        self.timer = None
        if self.active:
            self.emit(part)
            print('Trame de test locale envoyée (20 + 19 octets).', flush=True)
            self.timer = GLib.timeout_add_seconds(15, self.send_frame)
        return False

    @dbus.service.method(CHAR)
    def StopNotify(self):
        self.active = False
        if self.timer:
            GLib.source_remove(self.timer)
            self.timer = None


class Advertisement(Object):
    @dbus.service.method(ADV)
    def Release(self):
        pass


def fail(error):
    print(f'Échec Bluetooth — {error}', file=sys.stderr)
    loop.quit()


def ready():
    global registered
    registered = True
    print('K1 KISS DEMO disponible, simulation BLE uniquement.', flush=True)


def advertise():
    manager.RegisterAdvertisement(ad.object_path, {}, reply_handler=ready, error_handler=fail)


if __name__ == '__main__':
    sample()
    DBusGMainLoop(set_as_default=True)
    loop = GLib.MainLoop()
    bus = dbus.SystemBus()
    adapter = bus.get_object(BLUEZ, '/org/bluez/hci0')
    gatt = dbus.Interface(adapter, BLUEZ + '.GattManager1')
    manager = dbus.Interface(adapter, BLUEZ + '.LEAdvertisingManager1')
    app = Application(bus, BASE)
    children = [Object(SERVICE, SVC, {'UUID': KISS.format(1), 'Primary': dbus.Boolean(True)}),
                Characteristic(2, ['write', 'write-without-response']),
                Characteristic(3, ['notify', 'read'])]
    ad = Advertisement('/test/k1ad', ADV, {'Type': 'peripheral',
        'ServiceUUIDs': dbus.Array([KISS.format(1)], signature='s'), 'LocalName': 'K1 KISS DEMO'})
    registered = False
    gatt.RegisterApplication(BASE, {}, reply_handler=advertise, error_handler=fail)
    GLib.timeout_add_seconds(int(sys.argv[2]), loop.quit)
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGTERM, loop.quit)
    try:
        loop.run()
    except KeyboardInterrupt:
        pass
    finally:
        if registered:
            manager.UnregisterAdvertisement(ad.object_path)
            gatt.UnregisterApplication(BASE)
    sys.exit(0 if registered else 1)
