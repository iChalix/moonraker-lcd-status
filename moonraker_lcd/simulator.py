"""Vorgetaeuschter Drucker, um Display und Drehgeber ohne Klipper zu testen."""

from __future__ import annotations

import asyncio
import re
import time

from .service import Service, run_tasks

#: so lange steht der Scheindrucker still, bevor er "druckt" (Menues ausprobieren)
IDLE_SECONDS = 120
FILENAME = "Benchy_0.2mm_PLA_BLV_1h12m.gcode"
METADATA = {
    "estimated_time": 4320, "layer_height": 0.2, "first_layer_height": 0.2, "object_height": 40.0,
    "gcode_start_byte": 0, "gcode_end_byte": 1000000, "layer_count": 200,
}


#: Dateiliste wie von server.files.list
FILES = [
    {"path": FILENAME, "modified": 1764400000.0, "size": 1000000},
    {"path": "Kalibrierung/Temperaturturm_PETG.gcode", "modified": 1764300000.0, "size": 800000},
    {"path": "LCD-Gehaeuse_Deckel.gcode", "modified": 1764500000.0, "size": 2000000},
    {"path": ".thumbs/alt.gcode", "modified": 1764600000.0, "size": 10},
]


#: Klipper-MCUs des Scheindruckers
MCUS = ("mcu", "mcu zboard")


def mcu_stats(elapsed: float) -> dict:
    """``last_stats`` nach ``elapsed`` Sekunden: kaum Wiederholungen."""
    return {
        name: {"last_stats": {"bytes_retransmit": 9 + int(elapsed // 600), "srtt": 0.004 if name == "mcu" else 0.003}}
        for name in MCUS
    }


def base_objects() -> dict:
    return {
        "webhooks": {"state": "ready", "state_message": "Printer is ready"},
        "print_stats": {"state": "standby", "filename": "", "total_duration": 0, "print_duration": 0,
                        "filament_used": 0, "message": "", "info": {"total_layer": None, "current_layer": None}},
        "virtual_sdcard": {"progress": 0.0, "file_position": 0},
        "display_status": {"progress": 0.0, "message": None},
        "pause_resume": {"is_paused": False},
        "idle_timeout": {"state": "Idle"},
        "toolhead": {"extruder": "extruder", "homed_axes": "", "position": [0.0, 0.0, 0.0, 0.0],
                     "axis_minimum": [0.0, 0.0, -2.0, 0.0], "axis_maximum": [300.0, 300.0, 300.0, 0.0]},
        "gcode_move": {"gcode_position": [0, 0, 0, 0], "speed_factor": 1.0, "extrude_factor": 1.0,
                       "homing_origin": [0.0, 0.0, 0.0, 0.0]},
        "fan": {"speed": 0.0},
        "fan_generic abluft": {"speed": 0.0},
        "bed_mesh": {"profile_name": "", "profiles": {"default": {}, "pla_60": {}}},
        "z_tilt": {"applied": False},
        "extruder": {"temperature": 24.1, "target": 0.0},
        "heater_bed": {"temperature": 22.4, "target": 0.0},
        "heater_generic chamber": {"temperature": 25.0, "target": 0.0},
        "temperature_sensor raspberry_pi": {"temperature": 48.3},
        "configfile": {"settings": {"extruder": {"max_temp": 280}, "heater_bed": {"max_temp": 120}}},
    }


#: Objekte des Scheindrucks fuer "Objekt abbrechen": (Name, Mittelpunkt)
PRINT_OBJECTS = (
    ("BENCHY.STL_ID_0_COPY_0", (70.0, 230.0)),
    ("BENCHY.STL_ID_0_COPY_1", (230.0, 230.0)),
    ("BENCHY.STL_ID_0_COPY_2", (150.0, 150.0)),
    ("HALTER.STL_ID_1_COPY_0", (220.0, 60.0)),
)


def exclude_object(progress: float, excluded=()) -> dict:
    """``exclude_object`` waehrend des Drucks; die Duese wandert reihum."""
    remaining = [name for name, _ in PRINT_OBJECTS if name not in excluded]
    current = remaining[int(progress * 1000) % len(remaining)] if remaining else None
    return {"exclude_object": {
        "objects": [{"name": name, "center": list(center)} for name, center in PRINT_OBJECTS],
        "excluded_objects": list(excluded), "current_object": current,
    }}


def printing(progress: float, filename: str = FILENAME) -> dict:
    """Objekte eines laufenden Drucks bei ``progress`` (0..1)."""
    layer = max(1, int(progress * 200))
    return {
        "print_stats": {"state": "printing", "filename": filename, "print_duration": 4320 * progress,
                        "total_duration": 4320 * progress + 240, "filament_used": 4200 * progress,
                        "info": {"total_layer": 200, "current_layer": layer}},
        "virtual_sdcard": {"progress": progress, "file_position": int(progress * 1000000)},
        "display_status": {"progress": progress, "message": None},
        "idle_timeout": {"state": "Printing"},
        "gcode_move": {"gcode_position": [100, 100, layer * 0.2, 0], "speed_factor": 1.0, "extrude_factor": 0.98},
        "fan": {"speed": 0.8},
        "extruder": {"temperature": 234.8, "target": 235.0},
        "heater_bed": {"temperature": 59.9, "target": 60.0},
    }


class SimulatedClient:
    """Ersetzt den Moonraker-Client; Menuebefehle wirken auf den Scheindrucker."""

    def __init__(self, printer, on_change) -> None:
        self.printer = printer
        self._on_change = on_change
        self.calls: list = []
        self.phase = "idle"
        self.progress = 0.0
        self.filename = FILENAME
        self.excluded: list = []

    def prepare(self) -> None:
        self.printer.hostname = "simulator"
        self.printer.addresses = ["192.0.2.10"]
        self.printer.set_klippy("ready")
        self.printer.set_online(True)
        self.printer.set_klippy("ready")
        self.printer.update_objects(base_objects())
        self.printer.set_files(FILES)
        self.printer.mcus = list(MCUS)
        # zboard mit aelterer Firmware: so sieht man den Hinweis auf der Info-Seite
        self.printer.klipper_version = "v0.13.0-827-g29d4ec2d"
        self.printer.moonraker_version = "v0.11.0-0-g985c1d0"
        self.printer.mcu_versions = {"mcu": "v0.13.0-827-g29d4ec2d", "mcu zboard": "v0.13.0-595-gb0e6ca45"}
        self.printer.set_undervoltage(False, time.monotonic())
        self.printer.update_proc_stats(
            {"cpu_temp": 51.5, "system_cpu_usage": {"cpu": 12.0},
             "system_memory": {"total": 1000, "used": 380}}
        )

    async def run(self) -> None:
        self.prepare()
        self._on_change()
        started = time.monotonic()
        while True:
            await asyncio.sleep(0.5)
            self.printer.update_mcu_stats(mcu_stats(time.monotonic() - started), time.monotonic())
            if self.phase == "idle":
                self._approach_targets()
            if self.phase == "idle" and time.monotonic() - started > IDLE_SECONDS:
                self.phase = "printing"
                self.printer.set_metadata(FILENAME, METADATA)
            if self.phase == "printing":
                self.progress += 0.004
                self.printer.update_objects(printing(min(self.progress, 1.0), self.filename))
                self.printer.update_objects(exclude_object(self.progress, self.excluded))
                if self.progress >= 1.0:
                    self.phase = "complete"
                    self.printer.update_objects({"print_stats": {"state": "complete"}})
            self._on_change()

    def _approach_targets(self) -> None:
        for name in ("extruder", "heater_bed"):
            values = self.printer.objects.get(name, {})
            target = values.get("target") or 22.0
            temperature = values.get("temperature", 22.0)
            self.printer.update_objects({name: {"temperature": temperature + (target - temperature) * 0.15}})

    def _gcode(self, script: str) -> None:
        toolhead = self.printer.objects.setdefault("toolhead", {})
        for line in script.splitlines():
            found = re.match(r"SET_HEATER_TEMPERATURE HEATER=(\S+) TARGET=(\d+)", line)
            words = line.split()
            if words[:1] == ["G28"]:
                axes = "".join(w.lower() for w in words[1:]) or "xyz"
                homed = set(toolhead.get("homed_axes", "")) | set(axes)
                position = list(toolhead.get("position", [0.0] * 4))
                for axis in axes:
                    position["xyz".index(axis)] = 0.0
                toolhead.update({"homed_axes": "".join(a for a in "xyz" if a in homed), "position": position})
            elif words[:1] == ["M106"]:
                value = float(words[1][1:]) if len(words) > 1 else 255.0
                self.printer.update_objects({"fan": {"speed": value / 255.0}})
            elif words[:1] == ["M107"]:
                self.printer.update_objects({"fan": {"speed": 0.0}})
            elif words[:1] == ["Z_TILT_ADJUST"]:
                self.printer.update_objects({"z_tilt": {"applied": True}})
            elif words[:1] == ["BED_MESH_CALIBRATE"]:
                profiles = dict(self.printer.get("bed_mesh", "profiles", {}) or {})
                profiles["default"] = {}
                self.printer.update_objects({"bed_mesh": {"profile_name": "default", "profiles": profiles}})
            elif words[:1] == ["BED_MESH_PROFILE"] and words[1].startswith("LOAD="):
                self.printer.update_objects({"bed_mesh": {"profile_name": words[1][len("LOAD="):]}})
            elif words[:1] == ["BED_MESH_CLEAR"]:
                self.printer.update_objects({"bed_mesh": {"profile_name": ""}})
            elif words[:1] == ["SET_GCODE_OFFSET"]:
                params = dict(word.split("=", 1) for word in words[1:])
                origin = list(self.printer.get("gcode_move", "homing_origin", [0.0] * 4))
                if "Z" in params:
                    origin[2] = float(params["Z"])
                origin[2] += float(params.get("Z_ADJUST", 0.0))
                self.printer.update_objects({"gcode_move": {"homing_origin": origin}})
            elif words[:1] == ["SET_FAN_SPEED"]:
                params = dict(word.split("=", 1) for word in words[1:])
                self.printer.update_objects({"fan_generic " + params["FAN"]: {"speed": float(params["SPEED"])}})
            elif words[:1] == ["M109"] and len(words) > 1:
                # warten entfaellt: die Duese ist sofort auf Temperatur
                target = float(words[1][1:])
                self.printer.update_objects({"extruder": {"target": target, "temperature": target}})
            elif words[:1] == ["G1"] and len(words) > 1 and words[1][0] in "XYZ":
                position = list(toolhead.get("position", [0.0] * 4))
                position["XYZ".index(words[1][0])] += float(words[1][1:])
                toolhead["position"] = position
            elif words[:1] == ["EXCLUDE_OBJECT"] and len(words) > 1 and words[1].startswith("NAME="):
                self.excluded.append(words[1][len("NAME="):])
                self.printer.update_objects(exclude_object(self.progress, self.excluded))
            elif line == "M84":
                toolhead["homed_axes"] = ""
            elif found:
                self.printer.update_objects({found.group(1): {"target": float(found.group(2))}})
            elif line == "TURN_OFF_HEATERS":
                self.printer.update_objects({"extruder": {"target": 0.0}, "heater_bed": {"target": 0.0}})

    async def call(self, method: str, params=None, timeout: float = None):
        self.calls.append((method, params))
        if method == "printer.gcode.script":
            self._gcode(params["script"])
        if method == "printer.print.pause":
            self.phase = "paused"
            self.printer.update_objects({"print_stats": {"state": "paused"}})
        elif method == "printer.print.resume":
            self.phase = "printing"
        elif method == "printer.print.start":
            self.phase, self.progress, self.filename = "printing", 0.0, params["filename"]
            self.excluded = []
            self.printer.set_metadata(self.filename, METADATA)
            self.printer.update_objects(printing(0.0, self.filename))
        elif method == "printer.emergency_stop":
            self.phase = "shutdown"
            self.printer.set_klippy("shutdown", "Shutdown due to M112 command")
            self.printer.update_objects({"webhooks": {"state": "shutdown"}})
        elif method in ("printer.firmware_restart", "printer.restart"):
            self.phase, self.progress = "idle", 0.0
            self.printer.set_klippy("ready")
            self.printer.reset_objects()
            self.printer.update_objects(base_objects())
        elif method == "printer.print.cancel":
            self.phase = "cancelled"
            self.printer.update_objects({"print_stats": {"state": "cancelled"}})
        self._on_change()
        return "ok"


def simulated_service(config) -> Service:
    service = Service.__new__(Service)
    service._setup(config)
    service.client = SimulatedClient(service.printer, service.display.wake)
    service.ui.sketch = "Simulator"
    return service


async def preview(config, cols: int, rows: int, show, seconds: float = 0.0) -> None:
    """Simulation im Terminal statt auf dem LCD."""
    service = simulated_service(config)
    service.ui.resize(cols, rows)
    service.client.prepare()
    service.client.progress = 0.4
    end = time.monotonic() + seconds if seconds > 0 else None

    async def draw():
        while end is None or time.monotonic() < end:
            show(service.ui.render(time.monotonic(), time.time()))
            await asyncio.sleep(config.display.refresh_interval)

    await run_tasks([service.client.run(), draw()])
