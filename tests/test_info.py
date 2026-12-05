"""Info-Seite: Versionen von Dienst, Sketch, Klipper, Moonraker und MCU-Firmware."""

import unittest

from moonraker_lcd import __version__
from moonraker_lcd.printer import short_version

from tests.helpers import make_printer, make_ui

NOW = 1000.0


def blv_printer():
    """Stand des BLV-Cube am 05.12.2026: Klipper neuer als die Mega-Firmware."""
    printer = make_printer()
    printer.mcus = ["mcu", "mcu zboard", "mcu cartographer"]
    printer.klipper_version = "v0.14.0-0-gc9559fa0-dirty"
    printer.moonraker_version = "v0.11.0-0-g985c1d0"
    printer.update_mcu_stats({
        "mcu": {"mcu_version": "v0.13.0-595-gb0e6ca45"},
        "mcu zboard": {"mcu_version": "v0.14.0-0-gc9559fa0"},
        "mcu cartographer": {"mcu_version": "CARTOGRAPHER 5.0.0"},
    }, NOW)
    return printer


def open_info(ui):
    ui.click(NOW)
    for menu_kind in ("system", "info"):
        for _ in range(len(ui._menu)):
            action = ui._menu[ui._cursor]
            if action.payload == menu_kind or action.kind == menu_kind:
                break
            ui.rotate(1, NOW)
        else:
            raise AssertionError("%s fehlt im Menue" % menu_kind)
        ui.click(NOW)


class ShortVersionTest(unittest.TestCase):
    def test_examples(self):
        self.assertEqual(short_version("v0.14.0-0-gc9559fa0-dirty"), "v0.14.0*")
        self.assertEqual(short_version("v0.13.0-595-gb0e6ca45"), "v0.13.0-595")
        self.assertEqual(short_version("v0.11.0-0-g985c1d0"), "v0.11.0")
        self.assertEqual(short_version("CARTOGRAPHER 5.0.0"), "5.0.0")
        self.assertEqual(short_version(""), "")
        self.assertEqual(short_version(None), "")


class VersionsTest(unittest.TestCase):
    def test_firmware_mismatch_is_marked(self):
        rows = blv_printer().versions
        self.assertEqual(rows, [
            ("Klipper", "v0.14.0*", False),
            ("Moonraker", "v0.11.0", False),
            ("mcu", "v0.13.0-595", True),
            # "-dirty" auf dem Pi zaehlt nicht als Unterschied
            ("zboard", "v0.14.0", False),
            # eigene Firmware wird nicht mit Klipper verglichen
            ("cartographer", "5.0.0", False),
        ])

    def test_unknown_versions(self):
        printer = make_printer()
        printer.mcus = ["mcu"]
        self.assertEqual(printer.versions, [("Klipper", "-", False), ("Moonraker", "-", False), ("mcu", "-", False)])


class InfoPageTest(unittest.TestCase):
    def setUp(self):
        self.ui, self.calls = make_ui(blv_printer())
        self.ui.sketch = "1.0.1"
        open_info(self.ui)

    def test_first_lines(self):
        self.assertEqual(self.ui.render(NOW, 0.0), [
            "Dienst".ljust(20 - len(__version__)) + __version__,
            "Sketch         1.0.1",
            "Klipper     v0.14.0*",
            "Moonraker    v0.11.0",
        ])

    def test_scrolls_to_the_mcus(self):
        self.ui.rotate(10, NOW)
        self.assertEqual(self.ui.render(NOW, 0.0), [
            "Moonraker    v0.11.0",
            "mcu     !v0.13.0-595",
            "zboard       v0.14.0",
            "cartographer   5.0.0",
        ])
        self.ui.rotate(-10, NOW)
        self.assertTrue(self.ui.render(NOW, 0.0)[0].startswith("Dienst"))

    def test_click_goes_back_to_the_menu(self):
        self.ui.click(NOW)
        self.assertIsNone(self.ui._info)
        self.assertEqual(self.ui._menu[self.ui._cursor].kind, "info")
        self.assertEqual(self.calls, [])

    def test_long_press_goes_back(self):
        self.ui.long_press(NOW)
        self.assertIsNone(self.ui._info)
        self.assertIsNotNone(self.ui._menu)

    def test_menu_timeout_closes_it(self):
        self.ui.render(NOW + 60, 0.0)
        self.assertIsNone(self.ui._info)


if __name__ == "__main__":
    unittest.main()
