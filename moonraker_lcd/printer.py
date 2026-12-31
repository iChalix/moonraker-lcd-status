"""Druckerzustand aus Moonraker: Rohobjekte sammeln und auswerten."""

from __future__ import annotations

import enum
import logging
import re
import time
from dataclasses import dataclass

from .config import Config
from .screen import clean

LOGGER = logging.getLogger(__name__)

#: Immer benoetigte Klipper-Objekte und die Felder daraus
BASE_OBJECTS = {
    "webhooks": ["state", "state_message"],
    "print_stats": ["state", "filename", "total_duration", "print_duration", "filament_used", "message", "info"],
    "virtual_sdcard": ["progress", "file_position"],
    "display_status": ["progress", "message"],
    "pause_resume": ["is_paused"],
    "idle_timeout": ["state"],
    "toolhead": ["extruder", "homed_axes", "position", "axis_minimum", "axis_maximum"],
    "gcode_move": ["gcode_position", "speed_factor", "extrude_factor", "homing_origin"],
    "fan": ["speed"],
    "bed_mesh": ["profile_name", "profiles"],
    "z_tilt": ["applied"],
    "quad_gantry_level": ["applied"],
    # Objekte des laufenden Drucks (nur mit [exclude_object] in Klipper)
    "exclude_object": ["objects", "excluded_objects", "current_object"],
    # nur fuer max_temp der Heizer (Grenze beim Einstellen im Menue)
    "configfile": ["settings"],
}
HEATER_FIELDS = ["temperature", "target"]
HEATER_PREFIXES = ("heater_generic ", "temperature_fan ")
SENSOR_PREFIXES = ("temperature_sensor ",)
#: Zeitfenster fuer die Wiederholungsrate der MCUs (Sekunden)
MCU_WINDOW = 300.0
#: so viel Fenster braucht eine Rate fuer die Anzeige bzw. fuer eine Warnung
MCU_MIN_SPAN = 30.0
MCU_ALERT_SPAN = 120.0
#: so lange bleibt die Unterspannungswarnung nach dem letzten Auftreten stehen
UNDERVOLTAGE_HOLD = 300.0
#: Anhaengsel der Slicer an Objektnamen: "TEIL.STL_ID_0_COPY_1" -> "TEIL"
_OBJECT_SUFFIX = re.compile(r"(\.(stl|3mf|obj|step|stp|amf))?(_id_\d+)?(_copy_\d+)?$", re.IGNORECASE)


class Phase(enum.Enum):
    OFFLINE = "offline"            # Moonraker nicht erreichbar
    DISCONNECTED = "disconnected"  # Klipper laeuft nicht
    STARTUP = "startup"
    ERROR = "error"                # Klipper-Fehler (Konfiguration, MCU)
    SHUTDOWN = "shutdown"          # Klipper hat abgeschaltet (Not-Aus)
    STANDBY = "standby"
    BUSY = "busy"
    PRINTING = "printing"
    PAUSED = "paused"
    COMPLETE = "complete"
    CANCELLED = "cancelled"
    PRINT_ERROR = "print_error"

    @property
    def ready(self) -> bool:
        """Klipper nimmt Befehle an."""
        return self not in (
            Phase.OFFLINE, Phase.DISCONNECTED, Phase.STARTUP, Phase.ERROR, Phase.SHUTDOWN,
        )

    @property
    def active(self) -> bool:
        """Ein Druck laeuft oder pausiert."""
        return self in (Phase.PRINTING, Phase.PAUSED)

    @property
    def fault(self) -> bool:
        return self in (Phase.ERROR, Phase.SHUTDOWN)


@dataclass(frozen=True)
class Heater:
    object: str
    name: str
    kind: str  # extruder | bed | heater | sensor
    temperature: float
    target: float

    @property
    def heating(self) -> bool:
        return self.target > 0


@dataclass(frozen=True)
class McuLink:
    """Verbindungsqualitaet einer Klipper-MCU aus ``last_stats``."""

    object: str
    name: str
    #: wiederholte Bytes je Minute im Zeitfenster, ``None`` = noch zu wenig Daten
    per_minute: object
    #: Antwortzeit (Sekunden) laut Klipper
    srtt: object
    #: Laenge des Zeitfensters in Sekunden
    span: float


@dataclass(frozen=True)
class PrintObject:
    """Ein Objekt des laufenden Drucks aus Klippers ``exclude_object``."""

    #: Name in Klipper (fuer EXCLUDE_OBJECT)
    name: str
    #: kurzer Name fuer die Anzeige, bei gleichen Namen durchnummeriert
    label: str
    #: Mittelpunkt (x, y) in mm oder ``None``
    center: object
    excluded: bool
    current: bool


def _object_center(item: dict):
    center = item.get("center")
    try:
        return float(center[0]), float(center[1])
    except (TypeError, ValueError, IndexError, KeyError):
        pass
    try:
        points = [(float(x), float(y)) for x, y in item.get("polygon") or []]
    except (TypeError, ValueError):
        return None
    if not points:
        return None
    return sum(x for x, _ in points) / len(points), sum(y for _, y in points) / len(points)


def object_labels(names) -> list:
    """Kurze Namen: Endung und Slicer-Zusatz weg, gleiche durchnummeriert."""
    bases = []
    for name in names:
        base = _OBJECT_SUFFIX.sub("", name).replace("_", " ").strip().lower() or name.lower()
        bases.append(base[:1].upper() + base[1:])
    counts, seen, labels = {}, {}, []
    for base in bases:
        counts[base] = counts.get(base, 0) + 1
    for base in bases:
        if counts[base] > 1:
            seen[base] = seen.get(base, 0) + 1
            labels.append("%s %d" % (base, seen[base]))
        else:
            labels.append(base)
    return labels


_VERSION = re.compile(r"^(v?\d+(?:\.\d+)*)(?:-(\d+))?(?:-g[0-9a-f]+)?(-dirty)?$")


def short_version(version: str) -> str:
    """Kurz fuers Display: "v0.12.0-245-g1f3a5b8c-dirty" -> "v0.12.0-245*",
    "v0.11.0-0-g985c1d0" -> "v0.11.0", "CARTOGRAPHER 5.0.0" -> "5.0.0"."""
    version = str(version or "").strip()
    found = _VERSION.match(version)
    if not found:
        # eigene Firmware, z. B. "CARTOGRAPHER 5.0.0": der Name steht schon davor
        return version.rsplit(" ", 1)[-1]
    base, commits, dirty = found.groups()
    if commits and commits != "0":
        base += "-" + commits
    return base + ("*" if dirty else "")


def is_extruder(name: str) -> bool:
    return name.startswith("extruder") and name[len("extruder"):].isdigit() or name == "extruder"


def number(value, default: float = 0.0) -> float:
    try:
        return float(value)
    except (TypeError, ValueError):
        return default


class Printer:
    """Haelt den Zustand und beantwortet die Fragen der Anzeige."""

    def __init__(self, config: Config, translate) -> None:
        self._config = config
        self._t = translate
        self.objects: dict = {}
        self.metadata: dict = {}
        self.metadata_for = ""
        self.online = False
        self.klippy_state = ""
        self.klippy_message = ""
        self.hostname = ""
        self.addresses: list = []
        #: Versionen fuer die Info-Seite (leer = unbekannt)
        self.klipper_version = ""
        self.moonraker_version = ""
        self.mcu_versions: dict = {}
        self.cpu_temp = None
        self.cpu_load = None
        self.memory_load = None
        #: Namen der G-Code-Makros in Klipper (gross geschrieben)
        self.macros: set = set()
        #: G-Code-Dateien (Pfad unter "gcodes"), die neueste zuerst
        self.files: list = []
        #: Klipper-MCUs ("mcu", "mcu zboard", ...)
        self.mcus: list = []
        self._mcu_history: dict = {}
        #: Unterspannung jetzt; ``None`` = unbekannt
        self.undervoltage = None
        self._undervoltage_seen = None
        #: aktuelle Warnungen als Text (USB-Stoerung, Unterspannung)
        self.alerts: list = []
        self._alert_keys: set = set()

    # ----------------------------------------------------------- Eingang

    def set_online(self, online: bool) -> None:
        self.online = online
        if not online:
            self.klippy_state = ""
            self.klippy_message = ""
            self.objects = {}
            self.cpu_load = self.cpu_temp = self.memory_load = None
            self._mcu_history = {}
            self._update_alerts(time.monotonic())

    def set_klippy(self, state: str, message: str = "") -> None:
        self.klippy_state = (state or "").lower()
        self.klippy_message = message or ""

    def reset_objects(self) -> None:
        self.objects = {}
        self._mcu_history = {}

    def update_objects(self, status: dict) -> None:
        for name, values in status.items():
            if isinstance(values, dict):
                self.objects.setdefault(name, {}).update(values)

    def set_metadata(self, filename: str, metadata: dict) -> None:
        self.metadata_for = filename
        self.metadata = metadata if isinstance(metadata, dict) else {}

    def set_files(self, entries) -> None:
        """Ergebnis von ``server.files.list``; versteckte Ordner fallen weg."""
        found = []
        for entry in entries if isinstance(entries, list) else []:
            path = entry.get("path") if isinstance(entry, dict) else None
            if not path or any(part.startswith(".") for part in path.split("/")):
                continue
            found.append((-number(entry.get("modified")), path))
        self.files = [path for _, path in sorted(found)]

    def update_proc_stats(self, stats: dict) -> None:
        if stats.get("cpu_temp") is not None:
            self.cpu_temp = number(stats["cpu_temp"])
        usage = stats.get("system_cpu_usage")
        if isinstance(usage, dict) and "cpu" in usage:
            self.cpu_load = number(usage["cpu"])
        memory = stats.get("system_memory")
        if isinstance(memory, dict) and number(memory.get("total")) > 0:
            self.memory_load = 100.0 * number(memory.get("used")) / number(memory["total"])

    def update_system_info(self, info: dict) -> None:
        """Ergebnis von ``machine.system_info``: IPv4-Adressen einsammeln."""
        network = info.get("system_info", info).get("network", {}) if isinstance(info, dict) else {}
        found = []
        for name in sorted(network):
            for entry in network[name].get("ip_addresses", []):
                if entry.get("family") == "ipv4" and not entry.get("is_link_local"):
                    found.append(entry.get("address", ""))
        self.addresses = [address for address in found if address]

    # ----------------------------------------------------------- Verbindung und Spannung

    def update_mcu_stats(self, status: dict, now: float) -> None:
        """``last_stats`` der MCUs (alle paar Sekunden abgefragt)."""
        for name in self.mcus:
            entry = status.get(name) if isinstance(status, dict) else None
            if isinstance(entry, dict) and entry.get("mcu_version"):
                self.mcu_versions[name] = str(entry["mcu_version"])
            stats = entry.get("last_stats") if isinstance(entry, dict) else None
            if not isinstance(stats, dict) or stats.get("bytes_retransmit") is None:
                continue
            retransmit = number(stats["bytes_retransmit"])
            srtt = stats.get("srtt")
            history = self._mcu_history.setdefault(name, [])
            if history and retransmit < history[-1][1]:
                history.clear()  # Klipper neu gestartet: Zaehler von vorn
            history.append((now, retransmit, None if srtt is None else number(srtt)))
            while now - history[0][0] > MCU_WINDOW:
                history.pop(0)
        self._update_alerts(now)

    @property
    def versions(self) -> list:
        """(Name, Version, weicht ab) fuer Klipper, Moonraker und jede MCU.

        "Weicht ab": Die MCU hat Klipper-Firmware (Version mit "v") eines anderen
        Stands als Klipper auf dem Pi - neu flashen. Eigene Firmware wie die des
        Cartographer zaehlt nicht.
        """
        host = short_version(self.klipper_version)
        rows = [("Klipper", host or "-", False), ("Moonraker", short_version(self.moonraker_version) or "-", False)]
        for name in self.mcus:
            version = self.mcu_versions.get(name, "")
            own = short_version(version)
            differs = bool(host and own.startswith("v") and own.rstrip("*") != host.rstrip("*"))
            rows.append((self._mcu_name(name), own or "-", differs))
        return rows

    def _mcu_name(self, name: str) -> str:
        if name in self._config.names:
            return self._config.names[name]
        return name.split(" ", 1)[-1]

    @property
    def mcu_links(self) -> list:
        links = []
        for name in self.mcus:
            history = self._mcu_history.get(name) or []
            span = history[-1][0] - history[0][0] if history else 0.0
            per_minute = None
            if span >= MCU_MIN_SPAN:
                per_minute = (history[-1][1] - history[0][1]) * 60.0 / span
            srtt = history[-1][2] if history else None
            links.append(McuLink(name, self._mcu_name(name), per_minute, srtt, span))
        return links

    def set_undervoltage(self, active: bool, now: float) -> None:
        """Unterspannung jetzt (Moonraker oder hwmon des Pi)."""
        self.undervoltage = bool(active)
        if active:
            self._undervoltage_seen = now
        self._update_alerts(now)

    def undervoltage_warning(self, now: float) -> bool:
        seen = self._undervoltage_seen
        return seen is not None and (bool(self.undervoltage) or now - seen < UNDERVOLTAGE_HOLD)

    def _update_alerts(self, now: float) -> None:
        warnings = self._config.warnings
        found = []
        if warnings.undervoltage and self.undervoltage_warning(now):
            found.append(("undervoltage", self._t("undervoltage")))
        if warnings.retransmits > 0:
            for link in self.mcu_links:
                if link.span >= MCU_ALERT_SPAN and link.per_minute >= warnings.retransmits:
                    found.append(("mcu " + link.object, self._t("retransmits") % (link.name, round(link.per_minute))))
        keys = {key for key, _ in found}
        for key, text in found:
            if key not in self._alert_keys:
                LOGGER.warning("Warnung: %s", text)
        for key in sorted(self._alert_keys - keys):
            LOGGER.info("Warnung vorbei: %s", key)
        self._alert_keys = keys
        self.alerts = [text for _, text in found]

    def subscription(self, available) -> dict:
        """Aus allen Objekten des Druckers die fuer die Anzeige noetigen."""
        available = list(available)
        self.mcus = sorted(name for name in available if name == "mcu" or name.startswith("mcu "))
        self.macros = {name[len("gcode_macro "):].upper() for name in available if name.startswith("gcode_macro ")}
        wanted = {name: fields for name, fields in BASE_OBJECTS.items() if name in available}
        for name in available:
            if name in self._config.hidden:
                continue
            if name == "heater_bed" or is_extruder(name) or name.startswith(HEATER_PREFIXES):
                wanted[name] = HEATER_FIELDS
            elif name.startswith(SENSOR_PREFIXES):
                wanted[name] = ["temperature"]
            elif name.startswith("fan_generic "):
                wanted[name] = ["speed"]
        return wanted

    # ----------------------------------------------------------- Auswertung

    def get(self, name: str, field: str, default=None):
        value = self.objects.get(name, {}).get(field)
        return default if value is None else value

    @property
    def phase(self) -> Phase:
        if not self.online:
            return Phase.OFFLINE
        state = self.klippy_state
        if state == "ready":
            # webhooks meldet einen Shutdown auch, wenn die Nachricht verloren ging
            state = str(self.get("webhooks", "state", "ready")).lower()
        if state == "shutdown":
            return Phase.SHUTDOWN
        if state == "error":
            return Phase.ERROR
        if state == "startup":
            return Phase.STARTUP
        if state != "ready":
            return Phase.DISCONNECTED
        job = str(self.get("print_stats", "state", "standby")).lower()
        if job == "printing" and self.get("pause_resume", "is_paused", False):
            return Phase.PAUSED
        if job in ("printing", "paused", "complete", "cancelled"):
            phase = Phase(job)
        elif job == "error":
            phase = Phase.PRINT_ERROR
        else:
            phase = Phase.STANDBY
        if phase is Phase.STANDBY and self.get("idle_timeout", "state") == "Printing":
            return Phase.BUSY
        return phase

    @property
    def fault_message(self) -> str:
        message = self.klippy_message or self.get("webhooks", "state_message", "")
        return clean(message)

    @property
    def message(self) -> str:
        """M117-Text, bei einem Druckfehler dessen Meldung."""
        if self.phase is Phase.PRINT_ERROR:
            text = clean(self.get("print_stats", "message", ""))
            if text:
                return text
        return clean(self.get("display_status", "message", ""))

    @property
    def filename(self) -> str:
        return str(self.get("print_stats", "filename", ""))

    @property
    def job_name(self) -> str:
        name = self.filename.rsplit("/", 1)[-1]
        base, dot, extension = name.rpartition(".")
        if dot and extension.lower() in ("gcode", "gco", "g", "ufp"):
            name = base
        return clean(name)

    @property
    def _meta(self) -> dict:
        return self.metadata if self.metadata_for and self.metadata_for == self.filename else {}

    @property
    def progress(self) -> float:
        if self.phase is Phase.COMPLETE:
            return 1.0
        source = self._config.progress.source
        value = None
        if source == "display":
            value = self.get("display_status", "progress")
        elif source == "auto":
            start = number(self._meta.get("gcode_start_byte"), -1)
            end = number(self._meta.get("gcode_end_byte"), -1)
            position = self.get("virtual_sdcard", "file_position")
            if 0 <= start < end and position is not None:
                value = (number(position) - start) / (end - start)
        if value is None:
            value = self.get("virtual_sdcard", "progress", 0.0)
        return min(max(number(value), 0.0), 1.0)

    @property
    def elapsed(self) -> float:
        return number(self.get("print_stats", "print_duration"))

    @property
    def total_elapsed(self) -> float:
        return number(self.get("print_stats", "total_duration"))

    @property
    def remaining(self):
        """Restzeit in Sekunden oder ``None``, solange sie nicht schaetzbar ist."""
        done, elapsed = self.progress, self.elapsed
        estimated = number(self._meta.get("estimated_time"))
        by_slicer = max(estimated - elapsed, 0.0) if estimated > 0 else None
        by_file = elapsed * (1 - done) / done if done >= 0.01 and elapsed >= 30 else None
        mode = self._config.progress.eta
        if mode == "slicer":
            return by_slicer
        if mode == "file":
            return by_file
        if by_slicer is None or by_file is None:
            return by_slicer if by_file is None else by_file
        # am Anfang dem Slicer, am Ende der tatsaechlichen Geschwindigkeit trauen
        return by_slicer * (1 - done) + by_file * done

    def eta(self, now: float = None):
        """Uhrzeit (Unixzeit) des Druckendes; waehrend einer Pause unbekannt."""
        remaining = self.remaining
        if remaining is None or self.phase is not Phase.PRINTING:
            return None
        return (time.time() if now is None else now) + remaining

    @property
    def layers(self):
        """``(aktuell, gesamt)`` oder ``None``."""
        info = self.get("print_stats", "info", {})
        info = info if isinstance(info, dict) else {}
        total = info.get("total_layer")
        current = info.get("current_layer")
        meta = self._meta
        height = number(meta.get("layer_height"))
        first = number(meta.get("first_layer_height"), height) or height
        if total is None:
            total = meta.get("layer_count")
        if total is None and height > 0 and number(meta.get("object_height")) > 0:
            total = round((number(meta["object_height"]) - first) / height) + 1
        if current is None and height > 0 and total is not None:
            z = self.z
            if z is None:
                return None
            current = round((z - first) / height) + 1
            current = current if self.elapsed > 0 else 1
        if current is None or total is None:
            return None
        total = int(number(total))
        # der Slicer meldet erst Schicht 2, davor steht bei Klipper 0
        return (min(max(int(number(current)), 1), total), total) if total > 0 else None

    @property
    def z(self):
        position = self.get("gcode_move", "gcode_position")
        if isinstance(position, (list, tuple)) and len(position) >= 3:
            return number(position[2])
        return None

    @property
    def fan(self):
        speed = self.get("fan", "speed")
        return None if speed is None else number(speed)

    @property
    def fans(self) -> list:
        """Per G-Code steuerbare Luefter: (Objekt, Anzeigename, Drehzahl 0..1)."""
        found = []
        if self.get("fan", "speed") is not None:
            found.append(("fan", self._config.names.get("fan") or self._t("part_fan"), number(self.get("fan", "speed"))))
        for name in sorted(self.objects):
            if name.startswith("fan_generic ") and self.get(name, "speed") is not None:
                found.append((name, self._name(name), number(self.get(name, "speed"))))
        return found

    @property
    def speed_factor(self) -> float:
        return number(self.get("gcode_move", "speed_factor"), 1.0)

    @property
    def flow_factor(self) -> float:
        return number(self.get("gcode_move", "extrude_factor"), 1.0)

    @property
    def filament_used(self) -> float:
        """Verbrauchtes Filament in Metern."""
        return number(self.get("print_stats", "filament_used")) / 1000.0

    # ----------------------------------------------------------- Temperaturen

    def _name(self, name: str) -> str:
        if name in self._config.names:
            return self._config.names[name]
        if name == "heater_bed":
            return self._t("bed")
        if is_extruder(name):
            multiple = sum(1 for other in self.objects if is_extruder(other)) > 1
            index = name[len("extruder"):] or "0"
            return "%s %s" % (self._t("hotend"), index) if multiple else self._t("hotend")
        short = name.split(" ", 1)[-1].replace("_", " ").strip()
        return short[:1].upper() + short[1:]

    def _heater(self, name: str, kind: str):
        values = self.objects[name]
        if values.get("temperature") is None:
            return None
        return Heater(
            name, self._name(name), kind, number(values["temperature"]), number(values.get("target"))
        )

    @property
    def heaters(self) -> list:
        """Alle Temperaturen: Extruder, Bett, weitere Heizer, Sensoren."""
        groups = {"extruder": [], "bed": [], "heater": [], "sensor": []}
        for name in sorted(self.objects):
            if is_extruder(name):
                kind = "extruder"
            elif name == "heater_bed":
                kind = "bed"
            elif name.startswith(HEATER_PREFIXES):
                kind = "heater"
            elif name.startswith(SENSOR_PREFIXES):
                kind = "sensor"
            else:
                continue
            heater = self._heater(name, kind)
            if heater is not None:
                groups[kind].append(heater)
        return [heater for group in groups.values() for heater in group]

    @property
    def extruder(self):
        """Der gerade aktive Extruder."""
        extruders = [h for h in self.heaters if h.kind == "extruder"]
        active = self.get("toolhead", "extruder", "")
        for heater in extruders:
            if heater.object == active:
                return heater
        return extruders[0] if extruders else None

    # ----------------------------------------------------------- Achsen

    def homed(self, axis: str) -> bool:
        return axis in (self.get("toolhead", "homed_axes", "") or "").lower()

    def _axis_value(self, field: str, axis: str, default: float) -> float:
        values = self.get("toolhead", field, None)
        index = "xyz".index(axis)
        try:
            return number(values[index], default)
        except (TypeError, IndexError):
            return default

    def position(self, axis: str) -> float:
        """Position des Werkzeugkopfs (Maschinenkoordinaten)."""
        return self._axis_value("position", axis, 0.0)

    def axis_limits(self, axis: str) -> tuple:
        return self._axis_value("axis_minimum", axis, 0.0), self._axis_value("axis_maximum", axis, 0.0)

    @property
    def print_objects(self) -> list:
        """Objekte des laufenden Drucks; leer ohne [exclude_object] oder Beschriftung im Slicer."""
        data = self.objects.get("exclude_object") or {}
        excluded = {str(name).upper() for name in data.get("excluded_objects") or []}
        current = str(data.get("current_object") or "").upper()
        entries = []
        for item in data.get("objects") or []:
            name = str(item.get("name") or "") if isinstance(item, dict) else ""
            # landet in einem G-Code-Befehl: nichts, was ihn aufbrechen koennte
            if name and not any(char.isspace() or char in "=;" for char in name):
                entries.append((name, _object_center(item)))
        labels = object_labels([name for name, _ in entries])
        return [
            PrintObject(name, label, center, name.upper() in excluded, name.upper() == current)
            for (name, center), label in zip(entries, labels)
        ]

    def bed_area(self) -> tuple:
        """(x_min, x_max, y_min, y_max) des Betts; ohne Achsgrenzen aus den Objekten."""
        x_min, x_max = self.axis_limits("x")
        y_min, y_max = self.axis_limits("y")
        if x_max > x_min and y_max > y_min:
            return x_min, x_max, y_min, y_max
        centers = [obj.center for obj in self.print_objects if obj.center] or [(0.0, 0.0)]
        xs, ys = [x for x, _ in centers], [y for _, y in centers]
        return min(xs) - 10, max(xs) + 10, min(ys) - 10, max(ys) + 10

    def bed_cell(self, point, cols: int, rows: int) -> tuple:
        """Feld (Spalte, Zeile) eines Punkts in einem Raster ueber dem Bett, Zeile 0 = hinten."""
        x_min, x_max, y_min, y_max = self.bed_area()
        fx = (point[0] - x_min) / (x_max - x_min)
        fy = (point[1] - y_min) / (y_max - y_min)
        col = min(max(int(fx * cols), 0), cols - 1)
        row = min(max(int(fy * rows), 0), rows - 1)
        if self._config.menu.bed_front == "min":
            row = rows - 1 - row
        return col, row

    @property
    def has_bed_mesh(self) -> bool:
        return "bed_mesh" in self.objects

    @property
    def mesh_profiles(self) -> list:
        """Gespeicherte Bed-Mesh-Profile."""
        return sorted(self.get("bed_mesh", "profiles", {}) or {})

    @property
    def mesh_active(self) -> str:
        """Name des geladenen Meshs, leer ohne Mesh."""
        return str(self.get("bed_mesh", "profile_name", "") or "")

    @property
    def z_offset(self) -> float:
        """Aktueller Z-Offset (SET_GCODE_OFFSET / Babystepping)."""
        origin = self.get("gcode_move", "homing_origin", None)
        try:
            return number(origin[2])
        except (TypeError, IndexError):
            return 0.0

    @property
    def z_uses_probe(self) -> bool:
        """Z-Endstop ist die Sonde: Offset per Z_OFFSET_APPLY_PROBE speichern."""
        settings = self.get("configfile", "settings", {}) or {}
        pin = str((settings.get("stepper_z") or {}).get("endstop_pin", ""))
        return pin.replace(" ", "").lower().startswith("probe:")

    def setting(self, section: str, key: str, default: float) -> float:
        """Zahl aus Klippers Konfiguration (``configfile.settings``)."""
        settings = self.get("configfile", "settings", {}) or {}
        value = number((settings.get(section) or {}).get(key), 0.0)
        return value if value > 0 else default

    def max_temp(self, name: str) -> float:
        """``max_temp`` aus Klippers Konfiguration, sonst 300."""
        return self.setting(name, "max_temp", 300.0)

    @property
    def bed(self):
        for heater in self.heaters:
            if heater.kind == "bed":
                return heater
        return None

    @property
    def display_name(self) -> str:
        return self._config.display.name or self.hostname or "Klipper"
