"""Netzwerk-Display: listen://-Port, Freigabe und Suche per UDP."""

import asyncio
import socket
import unittest

from moonraker_lcd import config as config_module
from moonraker_lcd import discovery, protocol
from moonraker_lcd.serial_link import LcdLink, LinkError, RELEASE

from tests.helpers import make_printer, make_ui, printing_printer

IDENT = b"IMLS 1 1.0.1 20 4 27"


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


class FakeEsp:
    """ESP mit Arduino dahinter: beantwortet Befehle wie der Sketch."""

    def __init__(self):
        self.received = []
        self.reader = self.writer = None

    async def connect(self, port):
        self.reader, self.writer = await asyncio.open_connection("127.0.0.1", port)

    async def serve(self):
        while True:
            line = await self.reader.readline()
            if not line:
                return
            payload = protocol.decode(line)
            self.received.append(payload)
            if payload == RELEASE:
                continue
            reply = IDENT if payload == protocol.QUERY else b"K"
            self.writer.write(protocol.encode(reply))
            await self.writer.drain()

    def close(self):
        self.writer.close()


def make_link(port):
    serial = config_module.SerialConfig(port="listen://127.0.0.1:%d" % port, handshake_timeout=3)
    return LcdLink(serial)


class ListenTest(unittest.TestCase):
    def test_parse(self):
        parse = config_module.parse_listen
        self.assertEqual(parse("listen://"), ("0.0.0.0", 7130))
        self.assertEqual(parse("listen://:7200"), ("0.0.0.0", 7200))
        self.assertEqual(parse("listen://192.168.10.21:7131"), ("192.168.10.21", 7131))
        self.assertIsNone(parse("/dev/ttyUSB0"))
        for bad in ("listen://:abc", "listen://:0", "listen://:70000"):
            with self.assertRaises(config_module.ConfigError, msg=bad):
                parse(bad)

    def test_handshake_send_and_release(self):
        async def scenario():
            port = free_port()
            link = make_link(port)
            esp = FakeEsp()
            connect = asyncio.ensure_future(link.connect())
            await asyncio.sleep(0.05)
            await esp.connect(port)
            serve = asyncio.ensure_future(esp.serve())
            ident = await asyncio.wait_for(connect, 3)
            self.assertEqual((ident.cols, ident.rows), (20, 4))
            self.assertTrue(link.busy)
            self.assertEqual(link.peer, "127.0.0.1")
            self.assertTrue(await link.send(protocol.row(0, b"Hallo")))
            await link.release()
            self.assertFalse(link.busy)
            await asyncio.wait_for(serve, 2)
            self.assertEqual(esp.received[0], protocol.QUERY)
            self.assertEqual(esp.received[1], b"L0Hallo")
            self.assertEqual(esp.received[-1], RELEASE)
            esp.close()
            link.stop()

        asyncio.run(scenario())

    def test_second_display_is_turned_away(self):
        async def scenario():
            port = free_port()
            link = make_link(port)
            first, second = FakeEsp(), FakeEsp()
            connect = asyncio.ensure_future(link.connect())
            await asyncio.sleep(0.05)
            await first.connect(port)
            serve = asyncio.ensure_future(first.serve())
            await asyncio.wait_for(connect, 3)
            link.peer = "192.0.2.1"  # das erste Display kam von einem anderen Rechner
            await second.connect(port)
            self.assertEqual(await asyncio.wait_for(second.reader.read(), 2), b"")
            await link.close()
            await asyncio.wait_for(serve, 2)
            first.close()
            second.close()
            link.stop()

        asyncio.run(scenario())

    def test_same_display_replaces_dead_connection(self):
        async def scenario():
            port = free_port()
            link = make_link(port)
            old, new = FakeEsp(), FakeEsp()
            connect = asyncio.ensure_future(link.connect())
            await asyncio.sleep(0.05)
            await old.connect(port)
            serve_old = asyncio.ensure_future(old.serve())
            await asyncio.wait_for(connect, 3)
            await new.connect(port)
            serve_new = asyncio.ensure_future(new.serve())
            await asyncio.sleep(0.1)
            self.assertFalse(link.connected)
            await link.close()
            ident = await asyncio.wait_for(link.connect(), 3)
            self.assertEqual(ident.cols, 20)
            self.assertTrue(await link.send(protocol.PING))
            self.assertIn(protocol.PING, new.received)
            await link.release()
            await asyncio.wait_for(asyncio.gather(serve_old, serve_new), 2)
            old.close()
            new.close()
            link.stop()

        asyncio.run(scenario())

    def test_lost_connection(self):
        async def scenario():
            port = free_port()
            link = make_link(port)
            esp = FakeEsp()
            connect = asyncio.ensure_future(link.connect())
            await asyncio.sleep(0.05)
            await esp.connect(port)
            serve = asyncio.ensure_future(esp.serve())
            await asyncio.wait_for(connect, 3)
            esp.close()
            await asyncio.wait_for(serve, 2)
            await asyncio.sleep(0.1)
            self.assertFalse(link.connected)
            with self.assertRaises(LinkError):
                await link.send(protocol.PING)
            await link.close()
            link.stop()

        asyncio.run(scenario())

    def test_port_in_use(self):
        async def scenario():
            with socket.socket() as blocker:
                blocker.bind(("127.0.0.1", 0))
                blocker.listen(1)
                link = make_link(blocker.getsockname()[1])
                with self.assertRaises(LinkError):
                    await link.connect()
                link.stop()

        asyncio.run(scenario())


class DiscoveryTest(unittest.TestCase):
    def test_answer_is_plain_ascii(self):
        data = discovery.answer(7130, False, "Würfel|Cube", "druckt 45%")
        self.assertEqual(data, b"MLCD|1|7130|0|Wurfel/Cube|druckt 45%")
        self.assertEqual(
            discovery.parse_answer(data),
            {"version": 1, "port": 7130, "busy": False, "name": "Wurfel/Cube", "status": "druckt 45%"},
        )

    def test_answer_is_cut(self):
        fields = discovery.parse_answer(discovery.answer(7130, True, "x" * 40, "y" * 40))
        self.assertEqual((len(fields["name"]), len(fields["status"]), fields["busy"]), (20, 20, True))

    def test_responder(self):
        async def scenario():
            port = free_port()
            task = asyncio.ensure_future(
                discovery.serve(lambda: discovery.answer(7130, False, "BLV", "bereit"), port, "127.0.0.1")
            )
            await asyncio.sleep(0.1)
            loop = asyncio.get_running_loop()
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            sock.setblocking(False)
            sock.bind(("127.0.0.1", 0))
            sock.sendto(b"falsch", ("127.0.0.1", port))
            sock.sendto(discovery.REQUEST, ("127.0.0.1", port))
            data = await asyncio.wait_for(loop.sock_recv(sock, 256), 2)
            sock.close()
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)
            return data

        self.assertEqual(asyncio.run(scenario()), b"MLCD|1|7130|0|BLV|bereit")


class MenuTest(unittest.TestCase):
    def labels(self, config, printer=None):
        ui, _ = make_ui(printer or make_printer(config), config)
        return [action.label for action in ui.actions()]

    def test_switch_printer_only_for_network_displays(self):
        usb = config_module.Config()
        usb.serial.port = "/dev/ttyUSB0"
        self.assertNotIn("Drucker wechseln", self.labels(usb))
        net = config_module.Config()
        net.serial.port = "listen://"
        self.assertEqual(self.labels(net)[-1], "Drucker wechseln")
        # auch waehrend eines Drucks
        self.assertIn("Drucker wechseln", self.labels(net, printing_printer(net)))


if __name__ == "__main__":
    unittest.main()
