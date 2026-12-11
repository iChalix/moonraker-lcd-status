import asyncio
import os
import tempfile
import unittest
from unittest import mock

from moonraker_lcd import ble_port, protocol
from moonraker_lcd import config as config_module
from moonraker_lcd.config import SerialConfig
from moonraker_lcd.serial_link import LcdLink, LinkError, PortMissing

ADDRESS = "AA:BB:CC:DD:EE:01"
IDENT = b"IMLS 1 1.0.1 20 4 27"


class FakeBridge:
    """Nachbau der ESP32-S3-Bruecke mit einem Display-Arduino an USB."""

    def __init__(self, usb=True, baud=57600, mtu=23, slot=1, nano=True):
        self.usb = usb
        self.baud = baud
        self.mtu_size = mtu
        self.nano = nano
        self.connected = False
        self.notify = {}
        self.rx = []
        self.ctrl = []
        self.stopped = []
        self.uuid_rx, self.uuid_tx, self.uuid_ctrl = ble_port.slot_uuids(slot)
        self.connect_error = None
        self.write_error = None
        self.disconnected_callback = None
        self._line = b""

    # -- wie bleak.BleakClient

    def factory(self, address, disconnected_callback=None, timeout=None):
        self.address = address
        self.disconnected_callback = disconnected_callback
        return self

    async def connect(self):
        if self.connect_error:
            raise self.connect_error
        self.connected = True

    async def disconnect(self):
        self.connected = False

    async def start_notify(self, uuid, callback):
        self.notify[uuid] = callback

    async def stop_notify(self, uuid):
        self.stopped.append(uuid)

    async def read_gatt_char(self, uuid):
        assert uuid == self.uuid_ctrl
        return bytearray(self.status())

    async def write_gatt_char(self, uuid, data, response=False):
        if self.write_error:
            raise self.write_error
        data = bytes(data)
        if uuid == self.uuid_ctrl:
            self.ctrl.append(data)
            if data.startswith(b"BAUD "):
                self.baud = int(data[5:])
            self.notify[self.uuid_ctrl](None, bytearray(self.status()))
            return
        assert uuid == self.uuid_rx
        assert len(data) <= self.mtu_size - 3
        self.rx.append(data)
        if self.nano:
            self._line += data
            while b"\n" in self._line:
                line, self._line = self._line.split(b"\n", 1)
                payload = protocol.decode(line)
                reply = IDENT if payload == protocol.QUERY else b"K"
                self.send(protocol.encode(reply))

    # -- Hilfen fuer die Tests

    def status(self):
        if self.usb:
            return b"usb=1 baud=%d vid=1a86 pid=7523 port=1" % self.baud
        return b"usb=0 baud=%d" % self.baud

    def send(self, data):
        self.notify[self.uuid_tx](None, bytearray(data))

    def plug(self, present):
        self.usb = present
        self.notify[self.uuid_ctrl](None, bytearray(self.status()))

    def drop(self):
        self.connected = False
        self.disconnected_callback(self)


async def settle():
    for _ in range(5):
        await asyncio.sleep(0)


class ParseTest(unittest.TestCase):
    def test_address(self):
        self.assertEqual(ble_port.parse_address("ble://aa:bb:cc:dd:ee:01"), ADDRESS)
        self.assertEqual(ble_port.parse_address("BLE://AA:BB:CC:DD:EE:01/"), ADDRESS)
        self.assertIsNone(ble_port.parse_address("/dev/ttyUSB0"))
        self.assertIsNone(ble_port.parse_address("listen://:7130"))
        for bad in ("ble://", "ble://AA:BB:CC:DD:EE", "ble://AA:BB:CC:DD:EE:GG"):
            with self.assertRaises(ValueError):
                ble_port.parse_address(bad)

    def test_status(self):
        self.assertEqual(
            ble_port.parse_status("usb=1 baud=57600 vid=1a86 pid=7523 port=2"),
            {"usb": "1", "baud": "57600", "vid": "1a86", "pid": "7523", "port": "2"},
        )
        self.assertEqual(ble_port.parse_status("usb=0"), {"usb": "0"})

    def test_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "lcd.conf")
            with open(path, "w", encoding="utf-8") as handle:
                handle.write("[serial]\nport = ble://aa:bb:cc:dd:ee:01\n")
            cfg = config_module.load(path)
            self.assertEqual(cfg.serial.ble, ADDRESS)
            self.assertIsNone(cfg.serial.listen)
            self.assertIn("Bluetooth : BLE-USB-Bruecke %s" % ADDRESS, cfg.describe())
            with open(path, "w", encoding="utf-8") as handle:
                handle.write("[serial]\nport = ble://AA:BB\n")
            with self.assertRaises(config_module.ConfigError):
                config_module.load(path)
        self.assertIsNone(SerialConfig(port="/dev/ttyUSB0").ble)


class BlePortTest(unittest.IsolatedAsyncioTestCase):
    async def open(self, bridge, **kwargs):
        port = ble_port.BlePort(ADDRESS, 57600, client_factory=bridge.factory, **kwargs)
        await port.open()
        self.addAsyncCleanup(port.aclose)
        return port

    async def test_sets_baud_only_when_different(self):
        bridge = FakeBridge(baud=57600, nano=False)
        port = await self.open(bridge)
        self.assertEqual(bridge.ctrl, [])
        self.assertTrue(port.usb_present)
        self.assertEqual(port.describe(), "BLE %s, USB Hub-Port 1" % ADDRESS)
        await port.aclose()
        bridge.baud = 9600
        port = await self.open(bridge)
        self.assertEqual(bridge.ctrl, [b"BAUD 57600"])
        self.assertEqual(port.status["baud"], "57600")

    async def test_writes_in_chunks_of_mtu(self):
        bridge = FakeBridge(mtu=23, nano=False)
        port = await self.open(bridge)
        port.write(bytes(range(45)))
        await port.drain()
        self.assertEqual([len(chunk) for chunk in bridge.rx], [20, 20, 5])
        self.assertEqual(b"".join(bridge.rx), bytes(range(45)))

    async def test_large_mtu_is_capped(self):
        bridge = FakeBridge(mtu=517, nano=False)
        port = await self.open(bridge)
        port.write(b"x" * 300)
        await port.drain()
        self.assertEqual([len(chunk) for chunk in bridge.rx], [244, 56])

    async def test_mtu_is_acquired_like_bluez(self):
        # bleak unter BlueZ: mtu_size ist 23 (mit Warnung), bis _acquire_mtu lief
        bridge = FakeBridge(mtu=247, nano=False)
        backend = mock.Mock(_mtu_size=None)

        async def acquire():
            backend._mtu_size = 247

        backend._acquire_mtu = acquire
        bridge._backend = backend
        real_mtu = bridge.mtu_size
        type(bridge).mtu_size = property(
            lambda self: real_mtu if backend._mtu_size else 23)
        try:
            port = await self.open(bridge)
            port.write(b"x" * 300)
            await port.drain()
        finally:
            del type(bridge).mtu_size
        self.assertEqual([len(chunk) for chunk in bridge.rx], [244, 56])

    async def test_failing_mtu_query_falls_back_to_23(self):
        bridge = FakeBridge(mtu=23, nano=False)
        bridge._backend = mock.Mock(_mtu_size=None)
        bridge._backend._acquire_mtu = mock.AsyncMock(side_effect=OSError("kaputt"))
        port = await self.open(bridge)
        port.write(b"x" * 30)
        await port.drain()
        self.assertEqual([len(chunk) for chunk in bridge.rx], [20, 10])

    async def test_received_bytes_are_readable(self):
        bridge = FakeBridge(nano=False)
        port = await self.open(bridge)
        self.assertEqual(port.read_nowait(), b"")
        bridge.send(b"hallo\n")
        self.assertEqual(port.read(256), b"hallo\n")

    async def test_unplugged_arduino_ends_the_stream(self):
        bridge = FakeBridge(nano=False)
        port = await self.open(bridge)
        bridge.plug(False)
        self.assertEqual(port.read(256), b"")
        self.assertFalse(port.is_open)
        self.assertIn("abgezogen", port.lost_reason)
        with self.assertRaises(ble_port.BleError):
            port.write(b"x")

    async def test_lost_connection_ends_the_stream(self):
        bridge = FakeBridge(nano=False)
        port = await self.open(bridge)
        bridge.drop()
        self.assertEqual(port.read(256), b"")
        with self.assertRaises(ble_port.BleError):
            port.read_nowait()

    async def test_no_arduino_at_the_bridge(self):
        bridge = FakeBridge(usb=False)
        with self.assertRaises(ble_port.NoUsbDevice):
            await self.open(bridge, usb_wait=0.05)
        self.assertFalse(bridge.connected)

    async def test_arduino_plugged_while_waiting(self):
        bridge = FakeBridge(usb=False)
        asyncio.get_running_loop().call_later(0.05, bridge.plug, True)
        port = await self.open(bridge, usb_wait=2.0)
        self.assertTrue(port.is_open)

    async def test_connect_failure(self):
        bridge = FakeBridge()
        bridge.connect_error = RuntimeError("Device with address AA:... was not found")
        with self.assertRaises(ble_port.BleError) as caught:
            await self.open(bridge)
        self.assertIn("not found", str(caught.exception))
        self.assertNotIsInstance(caught.exception, ble_port.NoUsbDevice)

    async def test_write_failure_breaks_the_connection(self):
        bridge = FakeBridge(nano=False)
        port = await self.open(bridge)
        bridge.write_error = RuntimeError("Not connected")
        port.write(b"x")
        with self.assertRaises(ble_port.BleError):
            await port.drain()
        self.assertEqual(port.read(256), b"")

    async def test_missing_bleak(self):
        with mock.patch.object(ble_port, "BleakClient", None):
            with self.assertRaises(ble_port.BleUnavailable):
                await ble_port.BlePort(ADDRESS, 57600).open()


class LcdLinkOverBleTest(unittest.IsolatedAsyncioTestCase):
    def link(self, bridge, events=None):
        patcher = mock.patch.object(ble_port, "BleakClient", bridge.factory)
        patcher.start()
        self.addCleanup(patcher.stop)
        config = SerialConfig(port="ble://" + ADDRESS, handshake_timeout=2.0)
        link = LcdLink(config, on_event=(events.append if events is not None else None))
        self.addAsyncCleanup(link.close)
        return link

    async def test_handshake_and_ack(self):
        bridge = FakeBridge()
        link = self.link(bridge)
        self.assertTrue(link.ble)
        self.assertFalse(link.network)
        self.assertIsNone(link.signature())
        ident = await link.connect()
        self.assertEqual((ident.cols, ident.rows), (20, 4))
        self.assertTrue(await link.send(protocol.CLEAR))
        await link.close()
        self.assertFalse(bridge.connected)

    async def test_encoder_events_arrive(self):
        bridge = FakeBridge()
        events = []
        link = self.link(bridge, events)
        await link.connect()
        bridge.send(protocol.encode(b"R2"))
        await settle()
        self.assertEqual(events, [b"R2"])

    async def test_unplugged_arduino_breaks_the_link(self):
        bridge = FakeBridge()
        events = []
        link = self.link(bridge, events)
        await link.connect()
        bridge.plug(False)
        await settle()
        self.assertFalse(link.connected)
        self.assertEqual(events, [b""])
        self.assertIn("abgezogen", link._broken)
        with self.assertRaises(LinkError):
            await link.send(protocol.CLEAR)

    async def test_no_arduino_is_port_missing(self):
        bridge = FakeBridge(usb=False)
        link = self.link(bridge)
        with mock.patch.object(ble_port, "USB_WAIT", 0.05):
            with self.assertRaises(PortMissing):
                await link.connect()
        self.assertFalse(bridge.connected)

    async def test_unreachable_bridge_is_link_error(self):
        bridge = FakeBridge()
        bridge.connect_error = asyncio.TimeoutError()
        link = self.link(bridge)
        with self.assertRaises(LinkError) as caught:
            await link.connect()
        self.assertNotIsInstance(caught.exception, PortMissing)
        self.assertIn("Zeitlimit", str(caught.exception))


if __name__ == "__main__":
    unittest.main()


class SlotTest(unittest.TestCase):
    def test_slot_in_address(self):
        self.assertEqual(ble_port.parse_address("ble://aa:bb:cc:dd:ee:01/2"), "AA:BB:CC:DD:EE:01/2")
        self.assertEqual(ble_port.parse_address("ble://aa:bb:cc:dd:ee:01/1"), "AA:BB:CC:DD:EE:01")
        for bad in ("ble://AA:BB:CC:DD:EE:01/3", "ble://AA:BB:CC:DD:EE:01/0", "ble://AA:BB:CC:DD:EE:01/x"):
            with self.assertRaises(ValueError):
                ble_port.parse_address(bad)
        self.assertEqual(ble_port.split_address("AA:BB:CC:DD:EE:01/2"), ("AA:BB:CC:DD:EE:01", 2))
        self.assertEqual(ble_port.split_address("AA:BB:CC:DD:EE:01"), ("AA:BB:CC:DD:EE:01", 1))

    def test_slot_uuids(self):
        self.assertEqual(ble_port.slot_uuids(1), (ble_port.UUID_RX, ble_port.UUID_TX, ble_port.UUID_CTRL))
        rx, tx, ctrl = ble_port.slot_uuids(2)
        self.assertEqual((rx[:8], tx[:8], ctrl[:8]), ("6e400102", "6e400103", "6e400110"))


class SharedConnectionTest(unittest.IsolatedAsyncioTestCase):
    async def test_slot_2_uses_its_own_characteristics(self):
        bridge = FakeBridge(slot=2, baud=9600)
        port = ble_port.BlePort("AA:BB:CC:DD:EE:01/2", 57600, client_factory=bridge.factory)
        await port.open()
        self.addAsyncCleanup(port.aclose)
        self.assertEqual(bridge.address, "AA:BB:CC:DD:EE:01")
        self.assertEqual(bridge.ctrl, [b"BAUD 57600"])
        self.assertTrue(port.describe().startswith("BLE AA:BB:CC:DD:EE:01 Slot 2, USB"))
        port.write(b"x" * 5)
        await port.drain()
        self.assertEqual(bridge.rx, [b"x" * 5])

    async def test_slot_is_locked_while_open(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(ble_port, "LOCK_DIR", tmp):
            first = ble_port.BlePort(ADDRESS, 57600, client_factory=FakeBridge().factory)
            await first.open()
            second = ble_port.BlePort(ADDRESS, 57600, client_factory=FakeBridge().factory)
            with self.assertRaises(ble_port.SlotBusy):
                await second.open()
            other_slot = ble_port.BlePort(ADDRESS + "/2", 57600, client_factory=FakeBridge(slot=2).factory)
            await other_slot.open()                   # anderer Slot: frei
            await first.aclose()
            await second.open()                       # nach dem Schliessen wieder frei
            await second.aclose()
            await other_slot.aclose()

    async def test_close_keeps_the_link_under_bluez(self):
        # der andere Slot nutzt dieselbe Verbindung: nur freigeben, nicht trennen
        bridge = FakeBridge()
        backend = mock.Mock(_mtu_size=23, _disconnect_monitor_event=asyncio.Event())
        backend._release_bus = mock.AsyncMock()
        bridge._backend = backend
        port = ble_port.BlePort(ADDRESS, 57600, client_factory=bridge.factory)
        await port.open()
        await port.aclose()
        self.assertTrue(bridge.connected)
        self.assertEqual(sorted(bridge.stopped), sorted(ble_port.slot_uuids(1)[1:]))
        self.assertTrue(backend._disconnect_monitor_event.is_set())
        backend._cleanup_all.assert_called_once()
        backend._release_bus.assert_awaited_once()
