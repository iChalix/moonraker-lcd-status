"""USB-Stoerungen und Unterspannung: Erkennung, Warnung, Anzeige."""

import asyncio
import logging
import os
import tempfile
import unittest
from unittest import mock

from moonraker_lcd import health, moonraker, pages, serial_link, service
from moonraker_lcd.config import Config
from moonraker_lcd.serial_link import LinkError

from tests.helpers import WALL, make_printer, make_ui, printing_printer

# Warnungen gehoeren ins Log, nicht in die Testausgabe (assertLogs geht trotzdem)
logging.getLogger("moonraker_lcd").addHandler(logging.NullHandler())


def stats(retransmit, srtt=0.004):
    return {"last_stats": {"bytes_retransmit": retransmit, "srtt": srtt}}


def feed(printer, samples, name="mcu auxboard"):
    """``samples``: (Sekunde, wiederholte Bytes)."""
    for second, retransmit in samples:
        printer.update_mcu_stats({name: stats(retransmit)}, 1000.0 + second)


class McuStatsTest(unittest.TestCase):
    def setUp(self):
        self.printer = make_printer()
        self.printer.subscription(["mcu", "mcu auxboard", "mcu cartographer", "extruder"])

    def link(self, name="auxboard"):
        return next(link for link in self.printer.mcu_links if link.name == name)

    def test_mcus_come_from_the_object_list(self):
        self.assertEqual(self.printer.mcus, ["mcu", "mcu auxboard", "mcu cartographer"])
        self.assertEqual([link.name for link in self.printer.mcu_links], ["mcu", "auxboard", "cartographer"])

    def test_rate_per_minute(self):
        feed(self.printer, [(0, 100), (60, 400), (120, 700)])
        link = self.link()
        self.assertAlmostEqual(link.per_minute, 300.0)
        self.assertAlmostEqual(link.srtt, 0.004)

    def test_too_little_data_has_no_rate(self):
        feed(self.printer, [(0, 100), (10, 400)])
        self.assertIsNone(self.link().per_minute)
        self.assertIsNone(self.link("mcu").per_minute)

    def test_window_is_five_minutes(self):
        feed(self.printer, [(0, 0), (60, 5000)] + [(60 + 60 * i, 5000) for i in range(1, 7)])
        self.assertEqual(self.link().per_minute, 0.0)

    def test_klipper_restart_starts_over(self):
        feed(self.printer, [(0, 5000), (60, 6000), (120, 9)])
        self.assertIsNone(self.link().per_minute)

    def test_warning_after_two_minutes_above_the_limit(self):
        with self.assertLogs("moonraker_lcd.printer", "WARNING") as logs:
            feed(self.printer, [(0, 0), (60, 300)])
            self.assertEqual(self.printer.alerts, [])
            feed(self.printer, [(120, 600)])
        self.assertEqual(self.printer.alerts, ["USB-Störung auxboard (300/min)"])
        self.assertEqual(len(logs.output), 1)

    def test_single_burst_stays_below_the_limit(self):
        # wie am Anycubic: 123 Bytes auf einmal, sonst nichts
        feed(self.printer, [(0, 9), (5, 132)] + [(5 + 5 * i, 132) for i in range(1, 60)])
        self.assertEqual(self.printer.alerts, [])

    def test_limit_zero_switches_off(self):
        self.printer._config.warnings.retransmits = 0
        feed(self.printer, [(0, 0), (120, 100000)])
        self.assertEqual(self.printer.alerts, [])

    def test_offline_clears_the_history(self):
        feed(self.printer, [(0, 0), (120, 1000)])
        self.printer.set_online(False)
        self.assertEqual(self.printer.alerts, [])
        self.assertIsNone(self.link().per_minute)

    def test_broken_values_are_skipped(self):
        self.printer.update_mcu_stats({"mcu auxboard": {"last_stats": {}}, "mcu": "kaputt"}, 1.0)
        self.printer.update_mcu_stats("kaputt", 2.0)
        self.assertIsNone(self.link().srtt)


class UndervoltageTest(unittest.TestCase):
    def test_warning_holds_for_five_minutes(self):
        printer = make_printer()
        self.assertIsNone(printer.undervoltage)
        with self.assertLogs("moonraker_lcd.printer", "WARNING"):
            printer.set_undervoltage(True, 100.0)
        self.assertEqual(printer.alerts, ["Unterspannung!"])
        printer.set_undervoltage(False, 110.0)
        self.assertEqual(printer.alerts, ["Unterspannung!"])
        printer.set_undervoltage(False, 401.0)
        self.assertEqual(printer.alerts, [])

    def test_can_be_switched_off(self):
        config = Config()
        config.warnings.undervoltage = False
        printer = make_printer(config)
        printer.set_undervoltage(True, 1.0)
        self.assertEqual(printer.alerts, [])


class HwmonTest(unittest.TestCase):
    def make(self, entries):
        root = tempfile.mkdtemp()
        for folder, files in entries.items():
            os.makedirs(os.path.join(root, folder))
            for name, value in files.items():
                with open(os.path.join(root, folder, name), "w", encoding="ascii") as handle:
                    handle.write(value + "\n")
        return root

    def test_reads_rpi_volt(self):
        root = self.make({"hwmon0": {"name": "cpu_thermal"}, "hwmon1": {"name": "rpi_volt", "in0_lcrit_alarm": "1"}})
        self.assertTrue(health.undervoltage(root))
        root = self.make({"hwmon1": {"name": "rpi_volt", "in0_lcrit_alarm": "0"}})
        self.assertFalse(health.undervoltage(root))

    def test_no_pi(self):
        self.assertIsNone(health.undervoltage(self.make({"hwmon0": {"name": "coretemp"}})))
        self.assertIsNone(health.undervoltage("/gibt/es/nicht"))

    def test_moonraker_throttled_state(self):
        self.assertTrue(health.throttled_undervoltage({"bits": 0x50001, "flags": ["x"]}))
        self.assertFalse(health.throttled_undervoltage({"bits": 0x50000, "flags": ["x"]}))
        # vcgencmd ging nicht: Moonraker meldet 0 mit "?"
        self.assertIsNone(health.throttled_undervoltage({"bits": 0, "flags": ["?"]}))
        self.assertIsNone(health.throttled_undervoltage(None))
        self.assertIsNone(health.throttled_undervoltage({"bits": "x"}))


class OddAnswerTest(unittest.TestCase):
    """Unerwartete Antworten duerfen die Moonraker-Verbindung nicht abreissen."""

    def make(self, answer):
        printer = make_printer()
        printer.mcus = ["mcu"]
        config = Config()
        with mock.patch.object(moonraker, "websockets", object()):
            client = moonraker.MoonrakerClient(config.moonraker, printer)
        client.call = mock.AsyncMock(return_value=answer)
        return client, printer

    def test_string_answers_are_ignored(self):
        client, printer = self.make("ok")
        asyncio.run(client._update_throttled())
        asyncio.run(client._update_mcu_stats())
        self.assertIsNone(printer.undervoltage)
        self.assertEqual(printer.mcu_links[0].srtt, None)

    def test_proc_stats_sets_the_warning(self):
        client, printer = self.make({"throttled_state": {"bits": 1, "flags": ["Under-Voltage Detected"]}})
        asyncio.run(client._update_throttled())
        self.assertTrue(printer.undervoltage)


class DisplayTest(unittest.TestCase):
    def alerted(self, printer):
        printer.subscription(["mcu", "mcu auxboard"])
        feed(printer, [(0, 0), (60, 300), (120, 600)])
        return printer

    def test_idle_page_shows_the_warning(self):
        printer = self.alerted(make_printer())
        ui, _ = make_ui(printer)
        lines = ui.render(0.0, WALL)
        self.assertTrue(lines[3 - 1].startswith("USB-Störung"), lines)

    def test_job_title_shows_the_warning_first(self):
        printer = self.alerted(printing_printer())
        ui, _ = make_ui(printer)
        self.assertTrue(ui.render(0.0, WALL)[0].startswith("USB-Störung"))
        self.assertFalse(ui.render(pages.TITLE_TIME + 0.1, WALL)[0].startswith("USB-Störung"))

    def test_backlight_stays_on_with_a_warning(self):
        config = Config()
        config.display.backlight_timeout = 1
        printer = make_printer(config)
        ui, _ = make_ui(printer, config)
        self.assertFalse(ui.backlight(1000.0))
        printer.set_undervoltage(True, 1000.0)
        self.assertTrue(ui.backlight(1000.0))

    def ctx(self, printer, rows=4):
        return pages.PageContext(printer, printer._config, printer._t, 20, rows, 1200.0, WALL)

    def test_mcu_page(self):
        printer = self.alerted(make_printer())
        feed(printer, [(0, 9), (120, 9)], name="mcu")
        lines = pages.mcu_page(self.ctx(printer))
        self.assertEqual(lines[0], "mcu".ljust(11) + "0/min 4ms")
        self.assertEqual(lines[1], "auxboard".ljust(12) + "!300/min")
        self.assertEqual(lines[2:], [" " * 20] * 2)

    def test_mcu_page_without_klipper(self):
        self.assertEqual(pages.mcu_page(self.ctx(make_printer()))[:2], ["Verbindungen".ljust(20), "-".ljust(20)])

    def test_mcu_pages_split(self):
        printer = make_printer()
        printer.subscription(["mcu"] + ["mcu b%d" % i for i in range(5)])
        self.assertEqual(pages.mcu_pages(self.ctx(printer)), 2)
        self.assertTrue(pages.mcu_page(self.ctx(printer), 1)[0].startswith("b3"))

    def test_system_page_voltage_and_load(self):
        printer = make_printer()
        printer.update_proc_stats({"system_cpu_usage": {"cpu": 12.0}})
        lines = pages.system_page(self.ctx(printer))
        self.assertIn("Last 12%", lines[2])
        self.assertTrue(lines[3].endswith("bereit"))
        printer.set_undervoltage(False, 1000.0)
        self.assertTrue(pages.system_page(self.ctx(printer))[3].endswith("Spannung ok"))
        printer.set_undervoltage(True, 1000.0)
        self.assertTrue(pages.system_page(self.ctx(printer))[3].endswith("Unterspannung"))


class FakeSerial:
    """Merkt sich, was vor ``open`` gesetzt war."""

    def __init__(self):
        self.dtr = self.rts = True
        self.at_open = None

    def open(self):
        self.at_open = (self.dtr, self.rts, self.exclusive)

    def fileno(self):
        return 7


class FakeTermios:
    HUPCL = 0x400
    TCSANOW = 0
    error = OSError

    def __init__(self):
        self.cflag = 0x400 | 0x0B0
        self.written = None

    def tcgetattr(self, fd):
        return [0, 0, self.cflag, 0, 0, 0, []]

    def tcsetattr(self, fd, when, attrs):
        self.written = attrs[2]


class AvoidResetTest(unittest.TestCase):
    def open(self, avoid_reset):
        config = Config().serial
        config.port, config.avoid_reset = __file__, avoid_reset
        fake, self.termios = FakeSerial(), FakeTermios()
        with mock.patch.object(serial_link, "pyserial", mock.Mock(Serial=lambda: fake, SerialException=OSError)), \
                mock.patch.object(serial_link, "termios", self.termios):
            port = serial_link.LcdLink(config)._open_blocking()
        self.assertIs(port, fake)
        return fake.at_open

    def test_dtr_stays_after_close(self):
        # DTR nicht anfassen (Linux setzt es beim Oeffnen ohnehin), aber HUPCL
        # aus: dann kommt beim naechsten Oeffnen keine Reset-Flanke
        self.assertEqual(self.open(True), (True, True, True))
        self.assertEqual(self.termios.written, 0x0B0)

    def test_reset_can_be_kept(self):
        self.assertEqual(self.open(False), (True, True, True))
        self.assertIsNone(self.termios.written)

    def query_times(self, avoid_reset):
        """Zeitpunkte der Fragen nach der Kennung, wenn der Arduino nie antwortet."""
        config = Config().serial
        config.port, config.avoid_reset = __file__, avoid_reset
        link = serial_link.LcdLink(config)
        clock, asked = [0.0], []

        async def fake_wait_for(awaitable, timeout):
            clock[0] += timeout
            raise asyncio.TimeoutError

        async def record(data):
            asked.append(round(clock[0], 1))

        async def run():
            link._ident_future = asyncio.get_running_loop().create_future()
            link._write = record
            with mock.patch.object(serial_link.asyncio, "wait_for", fake_wait_for), \
                    mock.patch.object(serial_link.time, "monotonic", lambda: clock[0]):
                with self.assertRaises(serial_link.WrongDevice):
                    await link._handshake()

        asyncio.run(run())
        return asked

    def test_bootloader_is_left_alone(self):
        # sofort fragen; bleibt die Antwort aus, startet der Arduino gerade neu:
        # erst nach dem Bootloader wieder fragen
        self.assertEqual(self.query_times(True), [0.2, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5])

    def test_with_reset_wait_for_the_bootloader(self):
        self.assertEqual(self.query_times(False), [2.0, 3.0, 4.0, 5.0, 6.0, 7.0])

    def test_hupcl_error_is_harmless(self):
        fake = FakeTermios()
        fake.tcgetattr = mock.Mock(side_effect=OSError("kein tty"))
        with mock.patch.object(serial_link, "termios", fake):
            serial_link._keep_dtr(FakeSerial())

    def test_signature_changes_with_the_node(self):
        config = Config().serial
        folder = tempfile.mkdtemp()
        config.port = os.path.join(folder, "tty")
        link = serial_link.LcdLink(config)
        self.assertIsNone(link.signature())
        open(config.port, "w").close()
        first = link.signature()
        os.unlink(config.port)
        open(config.port, "w").close()
        os.utime(config.port, ns=(1, 1))
        self.assertIsNotNone(first)
        self.assertNotEqual(link.signature(), first)


class StopLoop(Exception):
    pass


class HoldLink:
    network = False
    connected = False
    ble = False

    def __init__(self, signatures):
        self.signatures = list(signatures)
        self.connects = 0

    def stop(self):
        pass

    def signature(self):
        return self.signatures.pop(0) if len(self.signatures) > 1 else self.signatures[0]

    async def connect(self):
        self.connects += 1
        if self.connects > 2:
            raise StopLoop
        raise LinkError("Input/output error")

    async def close(self):
        pass


class HoldWhilePrintingTest(unittest.TestCase):
    def run_display(self, printer, link):
        display = service.Display(printer._config, ui=None, translate=lambda key: key, printer=printer)
        display.link = link
        sleeps = []

        async def sleep(delay):
            sleeps.append(delay)
            if delay == service.HOLD_CHECK and len(sleeps) == 3:
                printer.update_objects({"print_stats": {"state": "complete"}})

        with mock.patch.object(service.asyncio, "sleep", sleep), \
                mock.patch.object(service.LOGGER, "warning"), mock.patch.object(service.LOGGER, "info"):
            with self.assertRaises(StopLoop):
                asyncio.run(display.run())
        return sleeps

    def test_no_retry_until_the_print_ends(self):
        link = HoldLink([("tty", 1, 1)])
        sleeps = self.run_display(printing_printer(), link)
        self.assertEqual(sleeps[:4], [service.HOLD_CHECK] * 3 + [service.RECONNECT_DELAY])
        self.assertEqual(link.connects, 3)

    def test_replugged_display_ends_the_wait(self):
        link = HoldLink([("tty", 1, 1), ("tty", 1, 1), None, ("tty", 2, 2)])
        sleeps = self.run_display(printing_printer(), link)
        self.assertEqual(sleeps[:3], [service.HOLD_CHECK] * 2 + [service.RECONNECT_DELAY])

    def test_idle_printer_retries_normally(self):
        link = HoldLink([("tty", 1, 1)])
        sleeps = self.run_display(make_printer(), link)
        self.assertEqual(sleeps[0], 3.0)


if __name__ == "__main__":
    unittest.main()
