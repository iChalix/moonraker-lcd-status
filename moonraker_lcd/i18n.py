"""Texte der Anzeige. Fehlt ein Text in einer Sprache, gilt der englische."""

from __future__ import annotations

TEXTS = {
    "de": {
        "standby": "bereit", "busy": "arbeitet", "printing": "druckt", "paused": "Pause",
        "complete": "Fertig", "cancelled": "Abgebrochen", "error": "FEHLER",
        "offline": "kein Moonraker", "startup": "Klipper startet", "shutdown": "Klipper-Stopp",
        "disconnected": "Klipper fehlt", "print_error": "Druckfehler",
        "hotend": "Hotend", "bed": "Bett", "layer": "S", "eta": "Ende", "remaining": "Rest",
        "elapsed": "Dauer", "height": "Höhe", "speed": "Tempo", "fan": "Lüfter", "flow": "Fluss",
        "filament": "Filament", "print": "Druck", "system": "System", "temperatures": "Temperaturen",
        "no_job": "kein Druck aktiv", "cpu_load": "Last", "memory": "RAM",
        "undervoltage": "Unterspannung!", "retransmits": "USB-Störung %s (%d/min)",
        "voltage_ok": "Spannung ok", "voltage_low": "Unterspannung", "connections": "Verbindungen",
        "info": "Info", "service": "Dienst", "objects": "Objekt abbrechen", "object_current": "Aktuell", "object_question": "%s abbrechen?",
        "pos_back_left": "hinten li", "pos_back": "hinten", "pos_back_right": "hinten re",
        "pos_left": "links", "pos_center": "Mitte", "pos_right": "rechts",
        "pos_front_left": "vorne li", "pos_front": "vorne", "pos_front_right": "vorne re",
        "back": "Zurück", "pause": "Pause", "resume": "Fortsetzen", "cancel": "Abbrechen",
        "firmware_restart": "Firmware-Neustart", "reboot": "Pi neu starten",
        "shutdown_host": "Pi herunterfahren", "refresh": "Anzeige auffrischen", "switch_printer": "Drucker wechseln",
        "yes": "Ja", "no": "Nein", "sure": "Sicher?", "sent": "gesendet", "failed": "Fehlgeschlagen",
        "not_now": "Jetzt nicht möglich", "sketch_old": "Sketch veraltet", "sketch_flash": "bitte neu flashen",
        "service_old": "Dienst veraltet", "bye": "Anzeige beendet",
        "days": "Mo Di Mi Do Fr Sa So",
        "home": "Homing", "home_all": "Alle Achsen", "home_xy": "X- und Y-Achse", "home_x": "X-Achse", "home_y": "Y-Achse",
        "home_z": "Z-Achse", "z_tilt": "Z-Tilt ausrichten",
        "qgl": "Gantry ausrichten", "aligned": "ok", "heat": "Heizen", "cooldown": "Abkühlen", "off": "aus",
        "current": "Ist", "target": "Ziel", "edit_hint": "Klick = OK",
        "move": "Achsen bewegen", "axis_x": "X-Achse", "axis_y": "Y-Achse", "axis_z": "Z-Achse",
        "motors_off": "Motoren aus", "step": "Schritt", "home_first": "Erst Homing nötig",
        "load": "Laden", "unload": "Entladen", "temperature": "Temperatur", "part_fan": "Bauteillüfter",
        "z_offset": "Z-Offset", "reset": "Zurücksetzen", "save": "Speichern",
        "bed_mesh": "Bed Mesh", "calibrate": "Kalibrieren", "load_profile": "Laden", "mesh_clear": "Mesh löschen",
        "start_print": "Drucken", "start_question": "Druck starten?", "emergency_stop": "Not-Aus",
        "klipper_restart": "Klipper neu starten",
    },
    "en": {
        "standby": "ready", "busy": "busy", "printing": "printing", "paused": "paused",
        "complete": "Done", "cancelled": "Cancelled", "error": "ERROR",
        "offline": "no Moonraker", "startup": "Klipper starting", "shutdown": "Klipper halted",
        "disconnected": "no Klipper", "print_error": "Print error",
        "hotend": "Hotend", "bed": "Bed", "layer": "L", "eta": "ETA", "remaining": "Left",
        "elapsed": "Elapsed", "height": "Height", "speed": "Speed", "fan": "Fan", "flow": "Flow",
        "filament": "Filament", "print": "Print", "system": "System", "temperatures": "Temperatures",
        "no_job": "no print active", "cpu_load": "Load", "memory": "RAM",
        "undervoltage": "Under-voltage!", "retransmits": "USB trouble %s (%d/min)",
        "voltage_ok": "Voltage ok", "voltage_low": "Under-voltage", "connections": "Connections",
        "info": "Info", "service": "Service", "objects": "Cancel object", "object_current": "Current", "object_question": "Cancel %s?",
        "pos_back_left": "back L", "pos_back": "back", "pos_back_right": "back R",
        "pos_left": "left", "pos_center": "center", "pos_right": "right",
        "pos_front_left": "front L", "pos_front": "front", "pos_front_right": "front R",
        "back": "Back", "pause": "Pause", "resume": "Resume", "cancel": "Cancel print",
        "firmware_restart": "Firmware restart", "reboot": "Reboot host",
        "shutdown_host": "Shut down host", "refresh": "Refresh display", "switch_printer": "Switch printer",
        "yes": "Yes", "no": "No", "sure": "Sure?", "sent": "sent", "failed": "Failed",
        "not_now": "Not possible now", "sketch_old": "Sketch outdated", "sketch_flash": "please reflash",
        "service_old": "Service outdated", "bye": "Display stopped",
        "days": "Mon Tue Wed Thu Fri Sat Sun",
        "home": "Home", "home_all": "Home all", "home_xy": "Home XY", "home_x": "Home X", "home_y": "Home Y",
        "home_z": "Home Z", "z_tilt": "Z tilt adjust",
        "qgl": "Gantry level", "aligned": "ok", "heat": "Heat", "cooldown": "Cool down", "off": "off",
        "current": "Now", "target": "Target", "edit_hint": "Click = OK",
        "move": "Move axes", "axis_x": "X axis", "axis_y": "Y axis", "axis_z": "Z axis",
        "motors_off": "Motors off", "step": "Step", "home_first": "Home first",
        "load": "Load", "unload": "Unload", "temperature": "Temperature", "part_fan": "Part fan",
        "z_offset": "Z offset", "reset": "Reset", "save": "Save",
        "bed_mesh": "Bed mesh", "calibrate": "Calibrate", "load_profile": "Load", "mesh_clear": "Clear mesh",
        "start_print": "Print file", "start_question": "Start print?", "emergency_stop": "Emergency stop",
        "klipper_restart": "Restart Klipper",
    },
}

LANGUAGES = tuple(TEXTS)


class Translator:
    def __init__(self, language: str) -> None:
        self.language = language
        self._texts = TEXTS[language]

    def __call__(self, key: str) -> str:
        return self._texts.get(key, TEXTS["en"][key])

    def weekday(self, index: int) -> str:
        return self("days").split()[index]

    def date(self, when) -> str:
        """``Di 24.11.`` bzw. ``Tue 24 Nov`` ohne Abhaengigkeit von der Locale."""
        if self.language == "de":
            return "%s %02d.%02d." % (self.weekday(when.weekday()), when.day, when.month)
        months = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()
        return "%s %d %s" % (self.weekday(when.weekday()), when.day, months[when.month - 1])
