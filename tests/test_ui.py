import copy
import random
import unittest

from moonraker_lcd import screen, simulator
from moonraker_lcd.config import Config, MenuItemConfig, PreheatConfig

from tests.helpers import WALL, make_printer, make_ui, printing_printer


class PagesTest(unittest.TestCase):
    def test_printing(self):
        ui, _ = make_ui(printing_printer())
        lines = ui.render(0.0, WALL)
        self.assertEqual(lines[0], "Benchy_0.2mm_PLA_BLV")
        self.assertTrue(lines[1].endswith("  42%"))
        self.assertEqual(lines[2], "T235/235°    B60/60°")
        self.assertEqual(lines[3], "S 84/200  Ende 14:41")

    def test_idle(self):
        ui, _ = make_ui(make_printer())
        self.assertEqual(ui.render(0.0, WALL), [
            "drucker       bereit", "Hotend         24.1°", "Bett           22.4°", "Di 24.11.      14:00"])

    def test_english_and_12h(self):
        config = Config()
        config.display.language = "en"
        config.display.clock_12h = True
        ui, _ = make_ui(make_printer(config), config)
        self.assertEqual(ui.render(0.0, WALL)[3], "Tue 24 Nov     2:00p")

    def test_fault_shows_the_message(self):
        printer = make_printer()
        printer.set_klippy("shutdown", "Heater extruder not heating at expected rate")
        ui, _ = make_ui(printer)
        self.assertEqual(ui.render(0.0, WALL)[:3], ["   Klipper-Stopp    ", "Heater extruder not ", "heating at expected "])

    def test_m117(self):
        printer = printing_printer()
        printer.update_objects({"display_status": {"message": "Filament wechseln"}})
        ui, _ = make_ui(printer)
        titles = {ui.render(float(t), WALL)[0].strip() for t in range(0, 32, 4)}
        self.assertIn("Filament wechseln", titles)

    def test_every_page_always_has_the_exact_size(self):
        """Zufaellige Zustaende in allen Groessen und Sprachen."""
        rng = random.Random(1)
        for _ in range(400):
            config = Config()
            config.display.language = rng.choice(["de", "en"])
            config.display.clock_12h = rng.random() < 0.5
            objects = copy.deepcopy(simulator.base_objects())
            objects.update(copy.deepcopy(simulator.printing(rng.random())))
            objects["print_stats"]["state"] = rng.choice(
                ["standby", "printing", "paused", "complete", "cancelled", "error"])
            objects["print_stats"]["filename"] = rng.choice(["", simulator.FILENAME, "x" * 90 + ".gcode"])
            objects["print_stats"]["info"] = rng.choice([None, {"total_layer": 12345, "current_layer": 9999}, {}])
            objects["print_stats"]["total_duration"] = rng.choice([0, 1e3, 1e6])
            objects["display_status"]["message"] = rng.choice([None, "", "kurz", "Ü" * 77, "a\nb"])
            objects["extruder"] = {"temperature": rng.choice([-5.0, 21.3, 299.9]), "target": rng.choice([0, 300])}
            for name in rng.sample(sorted(objects), rng.randrange(6)):
                del objects[name]
            for index in range(rng.randrange(9)):
                objects["temperature_sensor sehr_langer_name_%d" % index] = {"temperature": 20.0 + index}
            printer = make_printer(config)
            printer.reset_objects()
            printer.update_objects(objects)
            printer.set_online(rng.random() < 0.95)
            printer.set_klippy(rng.choice(["ready"] * 8 + ["shutdown", "error", "startup", ""]), "Fehler " * 40)
            if rng.random() < 0.7:
                printer.set_metadata(simulator.FILENAME, simulator.METADATA)
            cols, rows = rng.choice([(20, 4), (16, 2), (16, 4), (20, 2), (8, 2)])
            ui, _ = make_ui(printer, config, cols, rows)
            for step in range(6):
                now = rng.random() * 1000
                lines = ui.render(now, WALL)
                self.assertEqual([len(line) for line in lines], [cols] * rows, lines)
                self.assertEqual(len(screen.to_codes(lines[0])), cols)
                ui.rotate(1, now)
            ui.click(now)
            self.assertEqual([len(line) for line in ui.render(now, WALL)], [cols] * rows)


class NavigationTest(unittest.TestCase):
    def test_rotate_through_pages_and_back(self):
        ui, _ = make_ui(make_printer())
        first = ui.render(0.0, WALL)
        seen = [first]
        for _ in range(4):
            ui.rotate(1, 1.0)
            seen.append(ui.render(1.0, WALL))
        self.assertEqual(len({tuple(page) for page in seen}), 5)
        ui.rotate(1, 1.0)
        self.assertEqual(ui.render(1.0, WALL), first)
        ui.rotate(-1, 1.0)
        self.assertEqual(ui.render(1.0, WALL), seen[4])

    def test_returns_to_first_page(self):
        ui, _ = make_ui(make_printer())
        first = ui.render(0.0, WALL)
        ui.rotate(1, 1.0)
        self.assertNotEqual(ui.render(1.0, WALL), first)
        self.assertEqual(ui.render(62.0, WALL), first)

    def test_auto_rotate(self):
        config = Config()
        config.display.auto_rotate = 5
        ui, _ = make_ui(make_printer(config), config)
        seen = {tuple(ui.render(float(t), WALL)) for t in range(100, 140)}
        self.assertGreaterEqual(len(seen), 4)

    def test_busy_does_not_reset_the_page(self):
        printer = make_printer()
        ui, _ = make_ui(printer)
        ui.render(0.0, WALL)
        ui.rotate(1, 1.0)
        page = ui.render(1.0, WALL)
        printer.update_objects({"idle_timeout": {"state": "Printing"}})
        self.assertEqual(ui.render(2.0, WALL), page)

    def test_more_sensors_make_more_temperature_pages(self):
        printer = make_printer(objects={"temperature_sensor s%d" % i: {"temperature": 20} for i in range(6)})
        ui, _ = make_ui(printer)
        ui.render(0.0, WALL)
        texts = []
        for _ in range(3):
            ui.rotate(1, 1.0)
            texts += ui.render(1.0, WALL)
        self.assertTrue(any(line.startswith("S5") for line in texts))


class MenuTest(unittest.TestCase):
    def select(self, ui, label, now=1.0):
        ui.click(now)
        for _ in range(20):
            lines = ui.render(now, WALL)
            if any(line.startswith(">" + label) for line in lines):
                ui.click(now)
                return
            ui.rotate(1, now)
        self.fail("%r nicht im Menue: %r" % (label, lines))

    def labels(self, ui):
        return [action.label for action in ui.actions()]

    def select_here(self, ui, label, now=1.0):
        HomingHeatingTest.select_here(self, ui, label, now)

    def test_entries_depend_on_the_state(self):
        ui, _ = make_ui(make_printer())
        self.assertEqual(self.labels(ui),
                         ["Zurück", "Not-Aus", "Homing", "Achsen bewegen", "Heizen", "Z-Offset", "Bed Mesh", "Lüfter",
                          "Filament", "System"])
        ui, _ = make_ui(printing_printer())
        self.assertEqual(self.labels(ui),
                         ["Zurück", "Not-Aus", "Pause", "Abbrechen", "Heizen", "Z-Offset", "Lüfter",
                          "System"])
        printer = printing_printer()
        printer.update_objects({"print_stats": {"state": "paused"}})
        ui, _ = make_ui(printer)
        self.assertEqual(self.labels(ui)[2:4], ["Fortsetzen", "Abbrechen"])
        printer.set_klippy("shutdown")
        self.assertIn("Firmware-Neustart", self.labels(ui))
        self.assertNotIn("Not-Aus", self.labels(ui))  # ist schon gestoppt

    def test_pause_without_question(self):
        ui, calls = make_ui(printing_printer())
        self.select(ui, "Pause")
        self.assertEqual(calls[0].method, "printer.print.pause")

    def test_cancel_asks_and_defaults_to_no(self):
        ui, calls = make_ui(printing_printer())
        self.select(ui, "Abbrechen")
        lines = ui.render(1.0, WALL)
        self.assertEqual(lines[0].strip(), "Abbrechen")
        self.assertIn(">Nein", lines[3])
        ui.click(1.0)
        self.assertEqual(calls, [])
        self.select(ui, "Abbrechen")
        ui.rotate(1, 1.0)
        self.assertIn(">Ja", ui.render(1.0, WALL)[3])
        ui.click(1.0)
        self.assertEqual(calls[0].method, "printer.print.cancel")

    def test_opening_and_double_click_do_nothing_dangerous(self):
        """Mehrfaches Druecken oeffnet und schliesst das Menue nur."""
        for printer in (printing_printer(), make_printer()):
            ui, calls = make_ui(printer)
            for _ in range(9):
                ui.click(1.0)
                ui.render(1.0, WALL)
            self.assertEqual(calls, [])

    def test_selection_never_slips_to_another_command(self):
        """Wechselt der Zustand im offenen Menue, bleibt die Auswahl oder sie wird 'Zurueck'."""
        printer = printing_printer()
        ui, calls = make_ui(printer)
        ui.render(1.0, WALL)
        ui.click(1.0)
        ui.rotate(2, 1.0)  # Pause
        self.assertTrue(any(line.startswith(">Pause") for line in ui.render(1.0, WALL)))
        printer.update_objects({"print_stats": {"state": "paused"}})
        self.assertTrue(any(line.startswith(">Zurück") for line in ui.render(1.1, WALL)))
        ui.click(1.2)
        self.assertEqual(calls, [])

    def test_emergency_stop_after_question(self):
        ui, calls = make_ui(printing_printer())
        ui.click(1.0)
        ui.rotate(1, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], ">Not-Aus            ")
        ui.click(1.0)
        self.assertEqual(ui.render(1.0, WALL), [
            "Not-Aus             ", "Sicher?             ", "                    ", " >Nein   Ja         "])
        ui.click(1.0)
        self.assertEqual(calls, [])
        self.select(ui, "Not-Aus")
        ui.rotate(1, 1.0)
        ui.click(1.0)
        self.assertEqual([(c.kind, c.method) for c in calls], [("rpc", "printer.emergency_stop")])

    def test_emergency_stop_without_question_and_states(self):
        config = Config()
        config.menu.emergency_stop_confirm = False
        printer = make_printer(config, {"idle_timeout": {"state": "Printing"}})  # Homing laeuft
        ui, calls = make_ui(printer, config)
        self.select(ui, "Not-Aus")
        self.assertEqual([c.method for c in calls], ["printer.emergency_stop"])
        printer.set_online(False)
        self.assertNotIn("Not-Aus", self.labels(ui))

    def test_stale_selection_is_checked_again_when_executed(self):
        printer = printing_printer()
        ui, calls = make_ui(printer)
        self.select(ui, "Abbrechen")
        ui.rotate(1, 1.0)
        printer.update_objects({"print_stats": {"state": "complete"}})
        ui.click(1.1)  # noch vor dem naechsten Zeichnen
        self.assertEqual(calls, [])
        self.assertIn("Jetzt nicht möglich", "".join(ui.render(1.2, WALL)))

    def test_menu_closes_by_itself(self):
        ui, _ = make_ui(printing_printer())
        page = ui.render(1.0, WALL)
        ui.click(1.0)
        self.assertNotEqual(ui.render(2.0, WALL), page)
        self.assertEqual(ui.render(22.0, WALL)[2:], page[2:])
        self.select(ui, "Abbrechen", 30.0)
        self.assertNotIn(">Nein", "".join(ui.render(51.0, WALL)))

    def test_long_press_goes_back(self):
        ui, calls = make_ui(printing_printer())
        page = ui.render(1.0, WALL)
        self.select(ui, "Abbrechen")
        ui.long_press(1.0)
        self.assertTrue(ui.render(1.0, WALL)[0].startswith((" ", ">")))
        ui.long_press(1.0)
        self.assertEqual(ui.render(1.0, WALL), page)
        self.assertEqual(calls, [])

    def test_custom_items(self):
        config = Config()
        config.menu.items = [
            MenuItemConfig("Vorheizen", gcode="M140 S60"),
            MenuItemConfig("Licht", power_device="licht", when="always"),
        ]
        ui, calls = make_ui(make_printer(config), config)
        self.select(ui, "Vorheizen")
        self.assertEqual((calls[0].kind, calls[0].payload), ("gcode", "M140 S60"))
        ui, calls = make_ui(printing_printer(config), config)
        self.assertNotIn("Vorheizen", self.labels(ui))
        self.select(ui, "Licht")
        self.assertEqual((calls[0].kind, calls[0].payload), ("power", "licht"))

    def test_custom_gcode_is_hidden_while_klipper_is_down(self):
        config = Config()
        config.menu.items = [MenuItemConfig("Makro", gcode="X", when="always")]
        printer = make_printer(config)
        printer.set_klippy("shutdown")
        ui, _ = make_ui(printer, config)
        self.assertNotIn("Makro", self.labels(ui))

    def test_host_shutdown_only_when_enabled_and_never_while_printing(self):
        config = Config()
        config.menu.shutdown = config.menu.reboot = True
        ui, calls = make_ui(make_printer(config), config)
        self.assertIn("Pi herunterfahren", self.system_labels(ui))
        self.select(ui, "System")
        self.select_here(ui, "Pi herunterfahren")
        self.assertEqual(calls, [])
        ui, _ = make_ui(printing_printer(config), config)
        self.assertNotIn("Pi herunterfahren", self.system_labels(ui))
        self.assertNotIn("Pi neu starten", self.system_labels(ui))

    def system_labels(self, ui):
        return [action.label for action in ui.actions("system")]

    def test_system_menu(self):
        ui, calls = make_ui(make_printer())
        self.assertEqual(self.system_labels(ui),
                         ["Zurück", "Klipper neu starten", "Firmware-Neustart", "Anzeige auffrischen", "Info"])
        self.select(ui, "System")
        self.select_here(ui, "Klipper neu starten")
        self.assertEqual(ui.render(1.0, WALL)[:2], ["Klipper neu starten ", "Sicher?             "])
        ui.rotate(1, 1.0)
        ui.click(1.0)
        self.assertEqual([c.method for c in calls], ["printer.restart"])

    def test_klipper_restart_never_while_printing_but_after_a_fault(self):
        printer = printing_printer()
        ui, _ = make_ui(printer)
        self.assertEqual(self.system_labels(ui), ["Zurück", "Anzeige auffrischen", "Info"])
        printer.set_klippy("error", "Config error")
        self.assertIn("Klipper neu starten", self.system_labels(ui))
        printer.set_online(False)
        self.assertEqual(self.system_labels(ui), ["Zurück", "Anzeige auffrischen", "Info"])
        config = Config()
        config.menu.klipper_restart = config.menu.firmware_restart = False
        ui, _ = make_ui(make_printer(config), config)
        self.assertEqual(self.system_labels(ui), ["Zurück", "Anzeige auffrischen", "Info"])

    def test_disabled_menu(self):
        config = Config()
        config.menu.enabled = False
        ui, _ = make_ui(make_printer(config), config)
        page = ui.render(1.0, WALL)
        ui.click(1.0)
        self.assertEqual(ui.render(1.0, WALL), page)

    def test_notice(self):
        ui, _ = make_ui(make_printer())
        ui.notice("Hallo", 1.0)
        self.assertIn("Hallo", "".join(ui.render(2.0, WALL)))
        self.assertNotIn("Hallo", "".join(ui.render(6.0, WALL)))

    def test_small_display(self):
        ui, calls = make_ui(printing_printer(), cols=16, rows=2)
        self.select(ui, "Abbrechen")
        self.assertIn(">Nein", ui.render(1.0, WALL)[1])


class HomingHeatingTest(unittest.TestCase):
    select = MenuTest.select

    def menu(self, ui, now=1.0):
        return [line.strip() for line in ui.render(now, WALL)]

    def test_homing(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Homing")
        self.assertEqual([a.label for a in ui.actions("home")],
                         ["Zurück", "Alle Achsen", "X- und Y-Achse", "X-Achse", "Y-Achse", "Z-Achse",
                          "Z-Tilt ausrichten"])
        self.select_here(ui, "Z-Achse")
        self.assertEqual((calls[0].kind, calls[0].payload), ("gcode", "G28 Z"))
        self.assertNotIn(">", "".join(ui.render(1.0, WALL)))  # Menue geschlossen
        self.select(ui, "Homing")
        self.select_here(ui, "X- und Y")
        self.assertEqual(calls[1].payload, "G28 X Y")

    def select_here(self, ui, label, now=1.0):
        """Im schon offenen (Unter-)Menue auswaehlen, von oben gesucht."""
        ui.rotate(-50, now)
        for _ in range(20):
            lines = ui.render(now, WALL)
            if any(line.startswith(">" + label) for line in lines):
                ui.click(now)
                return
            ui.rotate(1, now)
        self.fail("%r nicht im Menue: %r" % (label, lines))

    def test_z_tilt(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Homing")
        self.select_here(ui, "Z-Tilt")
        self.assertEqual(calls[0].payload, "G28\nZ_TILT_ADJUST\nG28 Z")
        printer = make_printer(objects={"toolhead": {"homed_axes": "xyz"}, "z_tilt": {"applied": True}})
        ui, calls = make_ui(printer)
        self.assertIn("Z-Tilt ausrichten (ok)", [a.label for a in ui.actions("home")])
        self.select(ui, "Homing")
        self.select_here(ui, "Z-Tilt")
        self.assertEqual(calls[0].payload, "Z_TILT_ADJUST\nG28 Z")

    def test_quad_gantry_level_and_neither(self):
        printer = make_printer(objects={"quad_gantry_level": {"applied": False}})
        del printer.objects["z_tilt"]
        ui, _ = make_ui(printer)
        self.assertEqual([a.payload for a in ui.actions("home")][-1], "G28\nQUAD_GANTRY_LEVEL\nG28 Z")
        self.assertEqual([a.label for a in ui.actions("home")][-1], "Gantry ausrichten")
        del printer.objects["quad_gantry_level"]
        self.assertEqual([a.label for a in ui.actions("home")][-1], "Z-Achse")

    def test_no_homing_while_printing(self):
        ui, _ = make_ui(printing_printer())
        self.assertNotIn("Homing", [a.label for a in ui.actions()])
        self.assertEqual([a.label for a in ui.actions("home")], ["Zurück"])

    def test_submenus_can_be_switched_off(self):
        config = Config()
        config.menu.homing = config.menu.heating = config.menu.move = config.menu.filament = False
        config.menu.fans = config.menu.z_offset = config.menu.bed_mesh = config.menu.emergency_stop = False
        ui, _ = make_ui(make_printer(config), config)
        self.assertEqual([a.label for a in ui.actions()], ["Zurück", "System"])

    def test_preheat(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Heizen")
        self.assertEqual(self.menu(ui), [">Zurück", "PLA 200°/60°", "PETG 240°/80°", "ABS 250°/100°"])
        self.select_here(ui, "PLA")
        self.assertEqual(calls[0].payload, "SET_HEATER_TEMPERATURE HEATER=extruder TARGET=200\n"
                                           "SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=60")

    def test_own_preheats_and_cooldown(self):
        config = Config()
        config.menu.preheats = [PreheatConfig("Nur Bett", bed=70)]
        ui, calls = make_ui(make_printer(config), config)
        self.assertEqual([a.label for a in ui.actions("heat")],
                         ["Zurück", "Nur Bett 70°", "Hotend", "Bett", "Abkühlen"])
        self.select(ui, "Heizen")
        self.select_here(ui, "Abkühlen")
        self.assertEqual(calls[0].payload, "TURN_OFF_HEATERS")

    def test_while_printing_only_targets(self):
        ui, _ = make_ui(printing_printer())
        self.assertEqual([a.label for a in ui.actions("heat")], ["Zurück", "Hotend", "Bett"])
        self.select(ui, "Heizen")
        self.assertEqual(self.menu(ui)[1:3], ["Hotend: 235°", "Bett: 60°"])

    def test_set_target_with_the_encoder(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Heizen")
        self.select_here(ui, "Hotend")
        # Ziel war aus: Start bei der ersten Vorgabe
        self.assertEqual(ui.render(1.0, WALL), [
            "Hotend              ", "Ist              24°", "Ziel            200°", "     Klick = OK     "])
        ui.rotate(3, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel            215°")
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "SET_HEATER_TEMPERATURE HEATER=extruder TARGET=215")
        # das Heizen-Menue bleibt offen
        self.assertTrue(any(line.startswith(">Hotend: aus") for line in ui.render(1.0, WALL)))

    def test_target_limits(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Heizen")
        self.select_here(ui, "Bett")
        ui.rotate(-50, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel             aus")
        ui.rotate(500, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel            120°")  # max_temp aus Klipper
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=120")

    def test_target_during_print_starts_at_the_current_target(self):
        ui, calls = make_ui(printing_printer())
        self.select(ui, "Heizen")
        self.select_here(ui, "Hotend")
        ui.rotate(-1, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "SET_HEATER_TEMPERATURE HEATER=extruder TARGET=230")

    def test_long_press_goes_back_one_level(self):
        ui, calls = make_ui(make_printer())
        page = ui.render(1.0, WALL)
        self.select(ui, "Heizen")
        self.select_here(ui, "Hotend")
        ui.long_press(1.0)  # Einstellen abbrechen
        self.assertTrue(any(line.startswith(">Hotend") for line in ui.render(1.0, WALL)))
        ui.long_press(1.0)  # ins Hauptmenue, Auswahl bleibt auf "Heizen"
        self.assertTrue(any(line.startswith(">Heizen") for line in ui.render(1.0, WALL)))
        ui.long_press(1.0)
        self.assertEqual(ui.render(1.0, WALL), page)
        self.assertEqual(calls, [])

    def test_back_returns_to_the_main_menu(self):
        ui, _ = make_ui(make_printer())
        self.select(ui, "Homing")
        ui.click(1.0)  # "Zurueck"
        self.assertTrue(any(line.startswith(">Homing") for line in ui.render(1.0, WALL)))

    def test_editing_stops_when_klipper_stops(self):
        printer = make_printer()
        ui, calls = make_ui(printer)
        self.select(ui, "Heizen")
        self.select_here(ui, "Hotend")
        printer.set_klippy("shutdown")
        self.assertNotIn("Ziel", "".join(ui.render(1.1, WALL)))
        ui.click(1.2)
        self.assertEqual(calls, [])

    def test_editing_times_out(self):
        ui, calls = make_ui(make_printer())
        page = ui.render(1.0, WALL)
        self.select(ui, "Heizen")
        self.select_here(ui, "Hotend")
        self.assertEqual(ui.render(30.0, WALL), page)
        self.assertEqual(calls, [])

    def test_small_display(self):
        ui, _ = make_ui(make_printer(), cols=16, rows=2)
        self.select(ui, "Heizen")
        self.select_here(ui, "Hotend")
        self.assertEqual(ui.render(1.0, WALL), ["Hotend       24°", "Ziel        200°"])


HOMED = {"toolhead": {"homed_axes": "xyz", "position": [100.0, 150.0, 1.5, 0.0],
                      "axis_minimum": [0.0, -5.0, -2.0, 0.0], "axis_maximum": [300.0, 300.0, 280.0, 0.0]}}


def jog(axis, delta, speed):
    return ("SAVE_GCODE_STATE NAME=lcd_move\nG91\nG1 %s%s F%d\nRESTORE_GCODE_STATE NAME=lcd_move"
            % (axis, delta, speed))


class MoveTest(unittest.TestCase):
    select = MenuTest.select
    select_here = HomingHeatingTest.select_here

    def open_axis(self, label, printer=None, config=None):
        ui, calls = make_ui(printer or make_printer(config, HOMED), config)
        self.select(ui, "Achsen bewegen")
        self.select_here(ui, label)
        return ui, calls

    def test_submenu(self):
        ui, _ = make_ui(make_printer(objects=HOMED))
        self.select(ui, "Achsen bewegen")
        self.assertEqual([line.strip() for line in ui.render(1.0, WALL)],
                         [">Zurück", "X-Achse: 100.0", "Y-Achse: 150.0", "Z-Achse: 1.5"])
        self.assertEqual([a.label for a in ui.actions("move")][4:],
                         ["Schritt", "Tempo X", "Tempo Y", "Tempo Z", "Motoren aus"])

    def test_unhomed_axes_need_homing_first(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Achsen bewegen")
        self.assertIn(" X-Achse: ?", [line.rstrip() for line in ui.render(1.0, WALL)])
        self.select_here(ui, "X-Achse")
        self.assertIn("Erst Homing nötig", "".join(ui.render(1.0, WALL)))
        self.assertEqual(calls, [])

    def set_step(self, ui, steps):
        """Schrittweite: auswaehlen, drehen, Klick."""
        self.select_here(ui, "Schritt")
        ui.rotate(steps, 1.0)
        ui.click(1.0)

    def test_select_edit_send(self):
        ui, calls = self.open_axis("X-Achse")
        self.assertEqual(ui.render(1.0, WALL), [
            "X-Achse    Schritt 1", "Ist         100.0 mm", "Ziel        100.0 mm", "     Klick = OK     "])
        ui.rotate(3, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel        103.0 mm")
        self.assertEqual(calls, [])  # Drehen bewegt noch nichts
        ui.click(1.0)
        self.assertEqual(calls[-1].payload, jog("X", "3", 3000))
        # wieder in der Auswahl, Cursor auf der Achse
        self.assertTrue(any(line.startswith(">X-Achse") for line in ui.render(1.0, WALL)))

    def test_step_size(self):
        ui, calls = self.open_axis("X-Achse")
        ui.click(1.0)  # ohne Aenderung: nichts senden
        self.assertEqual(calls, [])
        self.set_step(ui, -1)
        self.assertIn("Schritt: 0.1 mm", [line[1:].rstrip() for line in ui.render(1.0, WALL)])
        self.select_here(ui, "X-Achse")
        ui.rotate(-2, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[-1].payload, jog("X", "-0.2", 3000))
        self.set_step(ui, 5)  # oben begrenzt: 10 mm
        self.assertIn("Schritt: 10 mm", [line[1:].rstrip() for line in ui.render(1.0, WALL)])

    def test_step_edit_screen_and_cancel(self):
        ui, _ = make_ui(make_printer(objects=HOMED))
        self.select(ui, "Achsen bewegen")
        self.select_here(ui, "Schritt")
        self.assertEqual(ui.render(1.0, WALL)[1], "Schritt         1 mm")
        ui.rotate(1, 1.0)
        ui.long_press(1.0)  # verwerfen
        self.assertIn("Schritt: 1 mm", [line[1:].rstrip() for line in ui.render(1.0, WALL)])

    def test_limits(self):
        ui, calls = self.open_axis("X-Achse")
        ui.long_press(1.0)
        self.set_step(ui, 1)  # 10 mm
        self.select_here(ui, "X-Achse")
        ui.rotate(50, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel        300.0 mm")
        ui.click(1.0)
        self.assertEqual(calls[-1].payload, jog("X", "200", 3000))

    def test_z_never_below_zero(self):
        ui, calls = self.open_axis("Z-Achse")
        ui.rotate(-5, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel          0.0 mm")
        ui.click(1.0)
        self.assertEqual(calls[-1].payload, jog("Z", "-1.5", 200))

    def test_own_speeds(self):
        config = Config()
        config.menu.move_speed_y = 4321
        ui, calls = self.open_axis("Y-Achse", config=config)
        ui.rotate(1, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[-1].payload, jog("Y", "1", 4321))

    def test_speed_in_the_menu(self):
        ui, calls = make_ui(make_printer(objects=HOMED))
        self.select(ui, "Achsen bewegen")
        self.select_here(ui, "Tempo Z")
        self.assertEqual(ui.render(1.0, WALL)[1], "Tempo Z   200 mm/min")
        ui.rotate(2, 1.0)  # 200 -> 300 -> 500
        ui.click(1.0)
        self.assertIn("Tempo Z: 500", [line[1:].rstrip() for line in ui.render(1.0, WALL)])
        self.select_here(ui, "Tempo X")
        ui.rotate(-1, 1.0)
        ui.long_press(1.0)  # verworfen
        self.assertIn("Tempo X: 3000", [line[1:].rstrip() for line in ui.render(1.0, WALL)])
        self.select_here(ui, "Z-Achse")
        ui.rotate(1, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[-1].payload, jog("Z", "1", 500))

    def test_speed_limits_and_own_value(self):
        config = Config()
        config.menu.move_speed_x = 2500  # nicht in der Liste
        ui, _ = make_ui(make_printer(config, HOMED), config)
        self.select(ui, "Achsen bewegen")
        self.select_here(ui, "Tempo X")
        ui.rotate(1, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Tempo X  3000 mm/min")
        ui.rotate(-1, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Tempo X  2500 mm/min")
        ui.rotate(-99, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Tempo X    50 mm/min")
        ui.rotate(99, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Tempo X 10000 mm/min")

    def test_motors_off(self):
        ui, calls = make_ui(make_printer(objects=HOMED))
        self.select(ui, "Achsen bewegen")
        self.select_here(ui, "Motoren aus")
        self.assertEqual(calls[0].payload, "M84")

    def test_not_while_printing(self):
        printer = printing_printer()
        printer.update_objects(HOMED)
        ui, _ = make_ui(printer)
        self.assertNotIn("Achsen bewegen", [a.label for a in ui.actions()])
        self.assertEqual([a.label for a in ui.actions("move")], ["Zurück"])

    def test_moving_stops_when_a_print_starts(self):
        printer = make_printer(objects=HOMED)
        ui, calls = self.open_axis("X-Achse", printer)
        ui.rotate(1, 1.0)
        printer.update_objects(copy.deepcopy(simulator.printing(0.1)))
        ui.render(1.1, WALL)
        ui.click(1.2)
        self.assertEqual(calls, [])

    def test_long_press_back_to_the_axes(self):
        ui, calls = self.open_axis("Y-Achse")
        ui.rotate(4, 1.0)
        ui.long_press(1.0)  # verwerfen
        self.assertTrue(any(line.startswith(">Y-Achse") for line in ui.render(1.0, WALL)))
        self.assertEqual(calls, [])

    def test_small_display(self):
        ui, _ = make_ui(make_printer(objects=HOMED), cols=16, rows=2)
        self.select(ui, "Achsen bewegen")
        self.select_here(ui, "Z-Achse")
        ui.rotate(2, 1.0)
        self.assertEqual(ui.render(1.0, WALL), ["Z-Achse      1.5", "Ziel      3.5 mm"])


def filament(*moves, temp=200):
    return "\n".join(["SAVE_GCODE_STATE NAME=lcd_filament", "M109 S%d" % temp, "M83"] + list(moves)
                     + ["RESTORE_GCODE_STATE NAME=lcd_filament"])


class FilamentTest(unittest.TestCase):
    select = MenuTest.select
    select_here = HomingHeatingTest.select_here

    def run_item(self, label, printer=None, config=None):
        ui, calls = make_ui(printer or make_printer(config), config)
        self.select(ui, "Filament")
        self.select_here(ui, label)
        return ui, calls

    def test_submenu(self):
        ui, _ = make_ui(make_printer())
        self.select(ui, "Filament")
        self.assertEqual([line.strip() for line in ui.render(1.0, WALL)],
                         [">Zurück", "Laden", "Entladen", "Temperatur: 200°"])

    def test_load_and_unload_built_in(self):
        ui, calls = self.run_item("Laden")
        self.assertEqual(calls[0].payload, filament("G1 E50 F1200", "G1 E30 F300"))
        self.assertNotIn(">", "".join(ui.render(1.0, WALL)))  # Menue geschlossen
        _, calls = self.run_item("Entladen")
        # Klipper erlaubt nur 50 mm je reiner Extruderfahrt
        self.assertEqual(calls[0].payload, filament("G1 E5 F300", "G1 E-50 F1200", "G1 E-10 F1200"))

    def test_chunks_follow_max_extrude_only_distance(self):
        printer = make_printer(objects={"configfile": {"settings": {"extruder": {
            "max_extrude_only_distance": 20.0}}}})
        _, calls = self.run_item("Laden", printer)
        self.assertEqual(calls[0].payload, filament(
            "G1 E20 F1200", "G1 E20 F1200", "G1 E10 F1200", "G1 E20 F300", "G1 E10 F300"))

    def test_macros_are_preferred(self):
        printer = make_printer()
        printer.subscription(list(printer.objects) + ["gcode_macro load_filament"])
        _, calls = self.run_item("Laden", printer)
        self.assertEqual(calls[0].payload, "M109 S200\nLOAD_FILAMENT TEMP=200")
        _, calls = self.run_item("Entladen", printer)
        self.assertTrue(calls[0].payload.startswith("SAVE_GCODE_STATE"))  # kein UNLOAD-Makro

    def test_macro_gets_chosen_temperature(self):
        printer = make_printer()
        printer.subscription(list(printer.objects) + ["gcode_macro unload_filament"])
        config = Config()
        config.menu.filament_temperature = 240
        _, calls = self.run_item("Entladen", printer, config=config)
        self.assertEqual(calls[0].payload, "M109 S240\nUNLOAD_FILAMENT TEMP=240")

    def test_own_lengths_and_temperature(self):
        config = Config()
        config.menu.filament_temperature = 240
        config.menu.filament_purge_length = 0
        config.menu.filament_load_length = 400
        config.menu.filament_fast_speed = 3000
        _, calls = self.run_item("Laden", config=config)
        self.assertEqual(calls[0].payload, filament(*["G1 E50 F3000"] * 8, temp=240))

    def test_temperature_in_the_menu(self):
        ui, calls = self.run_item("Temperatur")
        self.assertEqual(ui.render(1.0, WALL)[1], "Temperatur      200°")
        ui.rotate(2, 1.0)
        ui.click(1.0)
        self.assertIn("Temperatur: 210°", [line[1:].rstrip() for line in ui.render(1.0, WALL)])
        self.select_here(ui, "Temperatur")
        ui.rotate(-50, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Temperatur      170°")  # min_extrude_temp
        ui.rotate(50, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Temperatur      280°")  # max_temp
        ui.long_press(1.0)  # verwerfen
        self.select_here(ui, "Laden")
        self.assertIn("M109 S210", calls[0].payload)

    def test_not_while_printing(self):
        ui, _ = make_ui(printing_printer())
        self.assertNotIn("Filament", [a.label for a in ui.actions()])
        self.assertEqual([a.label for a in ui.actions("filament")], ["Zurück"])


class PrintTest(unittest.TestCase):
    select = MenuTest.select
    select_here = HomingHeatingTest.select_here
    labels = MenuTest.labels

    def files_printer(self, **objects):
        printer = make_printer(objects=objects)
        printer.set_files(simulator.FILES)
        return printer

    def test_newest_first_without_hidden_folders(self):
        ui, _ = make_ui(self.files_printer())
        self.assertEqual([a.label for a in ui.actions("print")], [
            "Zurück", "LCD-Gehaeuse_Deckel", "Benchy_0.2mm_PLA_BLV_1h12m", "Kalibrierung/Temperaturturm_PETG"])
        self.assertEqual(self.labels(ui)[2], "Drucken")

    def test_start_after_question(self):
        ui, calls = make_ui(self.files_printer())
        self.select(ui, "Drucken")
        self.select_here(ui, "LCD-Gehaeuse")
        self.assertEqual(ui.render(1.0, WALL), [
            "Druck starten?      ", "LCD-Gehaeuse_Deckel ", "                    ", " >Nein   Ja         "])
        ui.click(1.0)  # Nein ist vorgewaehlt
        self.assertEqual(calls, [])
        self.select(ui, "Drucken")
        self.select_here(ui, "Benchy")
        ui.rotate(1, 1.0)
        ui.click(1.0)
        self.assertEqual([(c.kind, c.payload) for c in calls], [("print", simulator.FILENAME)])

    def test_only_without_print_and_with_files(self):
        ui, _ = make_ui(make_printer())
        self.assertNotIn("Drucken", self.labels(ui))
        printer = printing_printer()
        printer.set_files(simulator.FILES)
        ui, _ = make_ui(printer)
        self.assertNotIn("Drucken", self.labels(ui))
        printer = self.files_printer(print_stats={"state": "complete"})
        ui, _ = make_ui(printer)
        self.assertIn("Drucken", self.labels(ui))  # nach einem Druck geht der naechste
        config = Config()
        config.menu.print = False
        ui, _ = make_ui(self.files_printer(), config)
        self.assertNotIn("Drucken", self.labels(ui))

    def test_limit_and_labels(self):
        config = Config()
        config.menu.print_files = 2
        ui, _ = make_ui(self.files_printer(), config)
        self.assertEqual(len(ui.actions("print")), 3)
        printer = make_printer()
        printer.set_files([{"path": "a.b/teil", "modified": 1}, {"path": "x.gcode", "modified": 2}, "kaputt"])
        ui, _ = make_ui(printer)
        self.assertEqual([a.label for a in ui.actions("print")][1:], ["x", "a.b/teil"])

    def test_question_on_two_rows(self):
        ui, _ = make_ui(self.files_printer(), rows=2)
        self.select(ui, "Drucken")
        self.select_here(ui, "Benchy")
        lines = ui.render(1.0, WALL)
        self.assertEqual(len(lines), 2)
        self.assertTrue(lines[0].startswith("Benchy"))


class FanTest(unittest.TestCase):
    select = MenuTest.select
    select_here = HomingHeatingTest.select_here

    def test_submenu_lists_controllable_fans(self):
        ui, _ = make_ui(make_printer(objects={"fan": {"speed": 0.8}}))
        self.select(ui, "Lüfter")
        self.assertEqual([line.strip() for line in ui.render(1.0, WALL)][:3],
                         [">Zurück", "Bauteillüfter: 80%", "Abluft: 0%"])

    def test_part_fan(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Lüfter")
        self.select_here(ui, "Bauteillüfter")
        self.assertEqual(ui.render(1.0, WALL)[1], "Bauteillüfter     0%")
        ui.rotate(5, 1.0)
        self.assertEqual(calls, [])  # erst beim Klick
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "M106 S128")
        self.assertTrue(any(line.startswith(">Bauteillüfter") for line in ui.render(1.0, WALL)))
        self.select_here(ui, "Bauteillüfter")
        ui.rotate(20, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[1], "Bauteillüfter   100%")
        ui.rotate(-20, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[1].payload, "M107")

    def test_generic_fan_and_cancel(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Lüfter")
        self.select_here(ui, "Abluft")
        ui.rotate(3, 1.0)
        ui.long_press(1.0)
        self.assertEqual(calls, [])
        self.select_here(ui, "Abluft")
        ui.rotate(3, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "SET_FAN_SPEED FAN=abluft SPEED=0.3")

    def test_also_while_printing(self):
        ui, calls = make_ui(printing_printer())
        self.select(ui, "Lüfter")
        self.select_here(ui, "Bauteillüfter")
        ui.rotate(-1, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "M106 S179")

    def test_names_and_no_fans(self):
        config = Config()
        config.names = {"fan": "Kühlung"}
        ui, _ = make_ui(make_printer(config), config)
        self.assertEqual([a.label for a in ui.actions("fans")][1:], ["Kühlung", "Abluft"])
        printer = make_printer()
        for name in ("fan", "fan_generic abluft"):
            del printer.objects[name]
        ui, _ = make_ui(printer)
        self.assertNotIn("Lüfter", [a.label for a in ui.actions()])

    def test_editing_stops_when_klipper_stops(self):
        printer = make_printer()
        ui, calls = make_ui(printer)
        self.select(ui, "Lüfter")
        self.select_here(ui, "Abluft")
        printer.set_klippy("shutdown")
        ui.render(1.1, WALL)
        ui.click(1.2)
        self.assertEqual(calls, [])


PROBE = {"configfile": {"settings": {"stepper_z": {"endstop_pin": "probe:z_virtual_endstop"}}}}


class ZOffsetTest(unittest.TestCase):
    select = MenuTest.select
    select_here = HomingHeatingTest.select_here

    def open_menu(self, printer):
        ui, calls = make_ui(printer)
        self.select(ui, "Z-Offset")
        return ui, calls

    def test_submenu(self):
        ui, _ = self.open_menu(make_printer())
        self.assertEqual([line.strip() for line in ui.render(1.0, WALL)],
                         [">Zurück", "Z-Offset: +0.000", "Schritt: 0.01 mm", "Zurücksetzen"])
        self.assertEqual([a.label for a in ui.actions("zoffset")][-1], "Speichern")

    def test_babystep_while_printing(self):
        printer = printing_printer()
        printer.update_objects({"toolhead": {"homed_axes": "xyz"},
                                "gcode_move": {"homing_origin": [0, 0, 0.05, 0]}})
        ui, calls = self.open_menu(printer)
        self.select_here(ui, "Z-Offset")
        self.assertEqual(ui.render(1.0, WALL), [
            "Z-Offset            ", "Ist        +0.050 mm", "Ziel       +0.050 mm", "     Klick = OK     "])
        ui.rotate(-3, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel       +0.020 mm")
        self.assertEqual(calls, [])
        ui.click(1.0)
        self.assertEqual(calls[0].payload, "SET_GCODE_OFFSET Z_ADJUST=-0.03 MOVE=1")
        self.assertNotIn("Speichern", [a.label for a in ui.actions("zoffset")])  # nie waehrend des Drucks

    def test_step_and_limits(self):
        ui, calls = self.open_menu(make_printer())
        self.select_here(ui, "Schritt")
        ui.rotate(3, 1.0)  # 0.01 -> 0.1
        ui.click(1.0)
        self.assertIn("Schritt: 0.1 mm", [line[1:].rstrip() for line in ui.render(1.0, WALL)])
        self.select_here(ui, "Z-Offset")
        ui.rotate(99, 1.0)
        self.assertEqual(ui.render(1.0, WALL)[2], "Ziel       +2.000 mm")
        ui.click(1.0)
        # ohne Homing faehrt der Kopf nicht mit
        self.assertEqual(calls[0].payload, "SET_GCODE_OFFSET Z_ADJUST=2")
        self.select_here(ui, "Z-Offset")
        ui.rotate(1, 1.0)
        ui.long_press(1.0)  # verwerfen
        self.assertEqual(len(calls), 1)

    def test_reset(self):
        printer = make_printer(objects={"toolhead": {"homed_axes": "xyz"}})
        ui, calls = self.open_menu(printer)
        self.select_here(ui, "Zurücksetzen")
        self.assertEqual(calls[0].payload, "SET_GCODE_OFFSET Z=0 MOVE=1")

    def test_save_asks_first_and_uses_probe_or_endstop(self):
        for objects, command in ((PROBE, "Z_OFFSET_APPLY_PROBE"), ({}, "Z_OFFSET_APPLY_ENDSTOP")):
            ui, calls = self.open_menu(make_printer(objects=objects))
            self.select_here(ui, "Speichern")
            self.assertIn(">Nein", ui.render(1.0, WALL)[3])
            ui.rotate(1, 1.0)
            ui.click(1.0)
            self.assertEqual(calls[0].payload, command + "\nSAVE_CONFIG")

    def test_small_display(self):
        ui, _ = make_ui(make_printer(), cols=16, rows=2)
        self.select(ui, "Z-Offset")
        self.select_here(ui, "Z-Offset")
        ui.rotate(2, 1.0)
        self.assertEqual(ui.render(1.0, WALL), ["Z-Offset  +0.000", "Ziel   +0.020 mm"])


class BedMeshTest(unittest.TestCase):
    select = MenuTest.select
    select_here = HomingHeatingTest.select_here

    def labels(self, ui):
        return [action.label for action in ui.actions("mesh")]

    def test_submenu_without_active_mesh(self):
        ui, _ = make_ui(make_printer())
        self.assertEqual(self.labels(ui), ["Zurück", "Kalibrieren", "Laden: default", "Laden: pla_60"])

    def test_active_mesh_is_marked_and_can_be_cleared_or_saved(self):
        printer = make_printer(objects={"bed_mesh": {"profile_name": "pla_60"}})
        ui, calls = make_ui(printer)
        self.assertEqual(self.labels(ui), ["Zurück", "Kalibrieren", "Laden: default", "Laden: pla_60 *",
                                           "Mesh löschen", "Speichern"])
        self.select(ui, "Bed Mesh")
        self.select_here(ui, "Mesh löschen")
        self.assertEqual(calls[0].payload, "BED_MESH_CLEAR")
        self.select(ui, "Bed Mesh")
        self.select_here(ui, "Speichern")
        self.assertIn(">Nein", ui.render(1.0, WALL)[3])
        ui.rotate(1, 1.0)
        ui.click(1.0)
        self.assertEqual(calls[1].payload, "BED_MESH_PROFILE SAVE=pla_60\nSAVE_CONFIG")

    def test_load_profile(self):
        ui, calls = make_ui(make_printer())
        self.select(ui, "Bed Mesh")
        self.select_here(ui, "Laden: pla_60")
        self.assertEqual(calls[0].payload, "BED_MESH_PROFILE LOAD=pla_60")

    def test_calibrate_asks_and_homes_first_if_needed(self):
        for objects, payload in (({}, "G28\nBED_MESH_CALIBRATE"),
                                 ({"toolhead": {"homed_axes": "xyz"}}, "BED_MESH_CALIBRATE")):
            ui, calls = make_ui(make_printer(objects=objects))
            self.select(ui, "Bed Mesh")
            self.select_here(ui, "Kalibrieren")
            ui.click(1.0)  # "Nein" ist vorausgewaehlt
            self.assertEqual(calls, [])
            self.select(ui, "Bed Mesh")
            self.select_here(ui, "Kalibrieren")
            ui.rotate(1, 1.0)
            ui.click(1.0)
            self.assertEqual(calls[0].payload, payload)

    def test_only_with_bed_mesh_and_not_while_printing(self):
        printer = make_printer()
        del printer.objects["bed_mesh"]
        ui, _ = make_ui(printer)
        self.assertNotIn("Bed Mesh", [a.label for a in ui.actions()])
        ui, _ = make_ui(printing_printer())
        self.assertNotIn("Bed Mesh", [a.label for a in ui.actions()])
        self.assertEqual(self.labels(ui), ["Zurück"])


class BacklightTest(unittest.TestCase):
    def setUp(self):
        self.config = Config()
        self.config.display.backlight_timeout = 10

    def test_always_on_by_default(self):
        ui, _ = make_ui(make_printer())
        ui.render(0.0, WALL)
        self.assertTrue(ui.backlight(1e6))

    def test_off_when_idle_and_first_input_only_wakes(self):
        ui, _ = make_ui(make_printer(self.config), self.config)
        first = ui.render(0.0, WALL)
        self.assertTrue(ui.backlight(500))
        self.assertFalse(ui.backlight(601))
        ui.click(700)
        self.assertTrue(ui.backlight(700))
        self.assertEqual(ui.render(700, WALL), first)  # kein Menue
        ui.click(701)
        self.assertNotEqual(ui.render(701, WALL), first)

    def test_on_while_printing_heating_or_faulted(self):
        ui, _ = make_ui(printing_printer(self.config), self.config)
        ui.render(0.0, WALL)
        self.assertTrue(ui.backlight(1e6))
        ui, _ = make_ui(make_printer(self.config, {"extruder": {"target": 200}}), self.config)
        ui.render(0.0, WALL)
        self.assertTrue(ui.backlight(1e6))
        printer = make_printer(self.config)
        printer.set_klippy("shutdown")
        ui, _ = make_ui(printer, self.config)
        ui.render(0.0, WALL)
        self.assertTrue(ui.backlight(1e6))


if __name__ == "__main__":
    unittest.main()
