"""Einzelne Objekte abbrechen (EXCLUDE_OBJECT): Liste, Lage, Rueckfrage mit Karte."""

import unittest

from moonraker_lcd import simulator
from moonraker_lcd.config import Config
from moonraker_lcd.printer import object_labels
from moonraker_lcd.ui import _object_line

from tests.helpers import make_printer, make_ui, printing_printer

NOW = 1000.0


def objects(excluded=(), current="TEIL.STL_ID_0_COPY_1"):
    return {"exclude_object": {
        "objects": [
            {"name": "TEIL.STL_ID_0_COPY_0", "center": [60, 250]},
            {"name": "TEIL.STL_ID_0_COPY_1", "center": [150, 150]},
            {"name": "HALTER.STL_ID_1_COPY_0", "center": [260, 40]},
            # nur Umriss, kein Mittelpunkt
            {"name": "KLEIN", "polygon": [[10, 10], [30, 10], [30, 30], [10, 30]]},
        ],
        "excluded_objects": list(excluded), "current_object": current,
    }}


def ui_with_objects(config=None, cols=20, rows=4, **kwargs):
    printer = printing_printer(config)
    printer.update_objects(objects(**kwargs))
    return printer, *make_ui(printer, config, cols, rows)


def open_objects(ui):
    ui.click(NOW)
    for _ in range(len(ui._menu)):
        if ui._menu[ui._cursor].payload == "objects":
            ui.click(NOW)
            return
        ui.rotate(1, NOW)
    raise AssertionError("kein Menuepunkt Objekt abbrechen: %r" % [a.label for a in ui._menu])


def select(ui, label):
    for _ in range(len(ui._menu)):
        if ui._label(ui._menu[ui._cursor]).startswith(label):
            return
        ui.rotate(1, NOW)
    raise AssertionError("%s nicht im Menue: %r" % (label, [ui._label(a) for a in ui._menu]))


class LabelTest(unittest.TestCase):
    def test_slicer_suffix_and_numbering(self):
        names = ["TEIL.STL_ID_0_COPY_0", "TEIL.STL_ID_0_COPY_1", "HALTER.STL_ID_1_COPY_0", "MY_PART"]
        self.assertEqual(object_labels(names), ["Teil 1", "Teil 2", "Halter", "My part"])

    def test_narrow_line_keeps_the_number(self):
        self.assertEqual(_object_line("Grosses Gehaeuse 3", "vorne re ", 19), "Grosses 3 vorne re ")
        # zu eng fuer die Lage: Name mit Nummer und Markierung bleiben
        self.assertEqual(_object_line("Teil 1", "hinten li*", 15), "Teil 1        *")

    def test_printer_objects(self):
        printer = make_printer(objects=objects(excluded=["KLEIN"]))
        found = {obj.name: obj for obj in printer.print_objects}
        self.assertEqual(found["KLEIN"].center, (20.0, 20.0))
        self.assertTrue(found["KLEIN"].excluded)
        self.assertTrue(found["TEIL.STL_ID_0_COPY_1"].current)

    def test_unsafe_names_are_dropped(self):
        printer = make_printer(objects={"exclude_object": {"objects": [
            {"name": "A B"}, {"name": "X\nM112"}, {"name": "Y;Z"}, "kaputt", {"name": "OK"}]}})
        self.assertEqual([obj.name for obj in printer.print_objects], ["OK"])

    def test_without_exclude_object(self):
        self.assertEqual(make_printer().print_objects, [])

    def test_bed_cell_front_is_low_y(self):
        printer = make_printer()  # Bett 0..300
        self.assertEqual(printer.bed_cell((10, 10), 3, 3), (0, 2))
        self.assertEqual(printer.bed_cell((290, 290), 3, 3), (2, 0))

    def test_bed_cell_front_is_high_y(self):
        config = Config()
        config.menu.bed_front = "max"
        printer = make_printer(config)
        self.assertEqual(printer.bed_cell((10, 10), 3, 3), (0, 0))


class MenuTest(unittest.TestCase):
    def test_list_with_position_and_current(self):
        _, ui, _ = ui_with_objects(excluded=["KLEIN"])
        open_objects(ui)
        lines = [ui._label(action) for action in ui._menu]
        self.assertEqual(lines[1], "Aktuell: Teil 2")
        self.assertEqual(lines[2], "Teil 1   hinten li ")
        self.assertEqual(lines[3], "Teil 2       Mitte*")
        self.assertEqual(lines[4], "Halter    vorne re ")
        # abgebrochene Objekte stehen nicht mehr in der Liste
        self.assertEqual(len(lines), 5)

    def test_cancel_one_object(self):
        _, ui, calls = ui_with_objects()
        open_objects(ui)
        select(ui, "Teil 1")
        ui.click(NOW)
        lines = ui.render(NOW, 0.0)
        self.assertEqual(lines[0], "Teil 1 abbrechen?   ")
        self.assertEqual(lines[1], "|  █       | >Nein  ")
        self.assertEqual(lines[2], "|     .    |  Ja    ")
        self.assertEqual(lines[3], "|.       . |        ")
        ui.rotate(1, NOW)
        ui.click(NOW)
        self.assertEqual(calls[-1].payload, "EXCLUDE_OBJECT NAME=TEIL.STL_ID_0_COPY_0")

    def test_no_is_preselected(self):
        _, ui, calls = ui_with_objects()
        open_objects(ui)
        select(ui, "Teil 1")
        ui.click(NOW)
        ui.click(NOW)
        self.assertEqual(calls, [])

    def test_excluded_objects_on_the_map(self):
        _, ui, _ = ui_with_objects(excluded=["KLEIN"])
        open_objects(ui)
        select(ui, "Halter")
        ui.click(NOW)
        lines = ui.render(NOW, 0.0)
        self.assertEqual(lines[3], "|x       █ |        ")

    def test_current_object_is_fixed_at_the_question(self):
        printer, ui, calls = ui_with_objects()
        open_objects(ui)
        select(ui, "Aktuell")
        ui.click(NOW)
        self.assertEqual(ui.render(NOW, 0.0)[0], "Teil 2 abbrechen?   ")
        # die Duese ist inzwischen weiter - abgebrochen wird das gefragte Objekt
        printer.update_objects({"exclude_object": {"current_object": "HALTER.STL_ID_1_COPY_0"}})
        ui.rotate(1, NOW)
        ui.click(NOW)
        self.assertEqual(calls[-1].payload, "EXCLUDE_OBJECT NAME=TEIL.STL_ID_0_COPY_1")

    def test_already_excluded_is_not_sent(self):
        printer, ui, calls = ui_with_objects()
        open_objects(ui)
        select(ui, "Teil 1")
        ui.click(NOW)
        printer.update_objects({"exclude_object": {"excluded_objects": ["TEIL.STL_ID_0_COPY_0"]}})
        ui.rotate(1, NOW)
        ui.click(NOW)
        self.assertEqual(calls, [])

    def test_hidden_with_fewer_than_two_left(self):
        _, ui, _ = ui_with_objects(excluded=["KLEIN", "TEIL.STL_ID_0_COPY_0", "TEIL.STL_ID_0_COPY_1"])
        self.assertNotIn("objects", [action.payload for action in ui.actions()])

    def test_hidden_when_idle(self):
        printer = make_printer(objects=objects())
        ui, _ = make_ui(printer)
        self.assertNotIn("objects", [action.payload for action in ui.actions()])

    def test_can_be_switched_off(self):
        config = Config()
        config.menu.exclude_object = False
        _, ui, _ = ui_with_objects(config)
        self.assertNotIn("objects", [action.payload for action in ui.actions()])

    def test_small_display_question(self):
        _, ui, _ = ui_with_objects(cols=16, rows=2)
        open_objects(ui)
        select(ui, "Teil 1")
        ui.click(NOW)
        lines = ui.render(NOW, 0.0)
        self.assertEqual(len(lines), 2)
        self.assertIn("Nein", lines[1])


class SimulatorTest(unittest.TestCase):
    def test_current_object_moves_and_exclusion_sticks(self):
        first = simulator.exclude_object(0.0)["exclude_object"]
        later = simulator.exclude_object(0.001)["exclude_object"]
        self.assertNotEqual(first["current_object"], later["current_object"])
        gone = simulator.PRINT_OBJECTS[0][0]
        data = simulator.exclude_object(0.0, [gone])["exclude_object"]
        self.assertEqual(data["excluded_objects"], [gone])
        self.assertNotEqual(data["current_object"], gone)


if __name__ == "__main__":
    unittest.main()
