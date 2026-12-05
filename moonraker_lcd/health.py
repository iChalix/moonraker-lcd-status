"""Unterspannung des Raspberry Pi direkt aus dem Kernel lesen.

Moonraker meldet sie ueber ``vcgencmd``, das aber nicht auf jedem Pi fuer den
Moonraker-Benutzer funktioniert (dann ``bits=0``, ``flags=["?"]``). Der
hwmon-Treiber ``rpi_volt`` ist dagegen fuer alle lesbar.
"""

from __future__ import annotations

import os

HWMON = "/sys/class/hwmon"


def _read(path: str) -> str:
    with open(path, "r", encoding="ascii") as handle:
        return handle.read().strip()


def undervoltage(root: str = HWMON):
    """``True``/``False`` laut ``rpi_volt``, ``None`` ohne diesen Sensor (kein Pi)."""
    try:
        entries = sorted(os.listdir(root))
    except OSError:
        return None
    for entry in entries:
        folder = os.path.join(root, entry)
        try:
            if _read(os.path.join(folder, "name")) != "rpi_volt":
                continue
            return _read(os.path.join(folder, "in0_lcrit_alarm")) == "1"
        except OSError:
            continue
    return None


def throttled_undervoltage(state):
    """Aktuelle Unterspannung aus Moonrakers ``throttled_state``; ``None`` = unbekannt."""
    if not isinstance(state, dict) or state.get("flags") == ["?"]:
        return None
    try:
        return bool(int(state.get("bits", 0)) & 1)
    except (TypeError, ValueError):
        return None
