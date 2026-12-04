"""Netzwerk-Displays finden die Dienste per UDP-Rundfrage.

Der ESP8266 sendet ``MLCD?`` als Broadcast an Port 7131. Jeder Dienst mit
``port = listen://...`` antwortet direkt an den Absender::

    MLCD|1|<TCP-Port>|<belegt 0/1>|<Name>|<Zustand>

Name und Zustand sind reines ASCII ohne ``|``, damit der ESP sie ohne
Umrechnung aufs LCD schreiben kann.
"""

from __future__ import annotations

import asyncio
import logging
import socket

from .screen import clean, to_codes

LOGGER = logging.getLogger(__name__)

DISCOVERY_PORT = 7131
REQUEST = b"MLCD?"
VERSION = 1


def ascii_text(text: str, width: int) -> str:
    """Fuer den ESP: ASCII, ohne Trennzeichen, gekuerzt."""
    codes = to_codes(clean(text)[:width], "ascii")
    return codes.decode("ascii", "replace").replace("|", "/")


def answer(port: int, busy: bool, name: str, status: str) -> bytes:
    return ("MLCD|%d|%d|%d|%s|%s" % (
        VERSION, port, 1 if busy else 0, ascii_text(name, 20), ascii_text(status, 20)
    )).encode("ascii")


def parse_answer(data: bytes) -> dict:
    """Gegenstueck fuer Tests und Fehlersuche."""
    parts = data.decode("ascii").split("|")
    if len(parts) != 6 or parts[0] != "MLCD":
        raise ValueError("keine Antwort: %r" % data)
    return {
        "version": int(parts[1]), "port": int(parts[2]), "busy": parts[3] == "1",
        "name": parts[4], "status": parts[5],
    }


class _Responder(asyncio.DatagramProtocol):
    def __init__(self, info) -> None:
        self._info = info
        self.transport = None

    def connection_made(self, transport) -> None:
        self.transport = transport

    def datagram_received(self, data, addr) -> None:
        if data.strip() != REQUEST:
            return
        try:
            self.transport.sendto(self._info(), addr)
        except Exception as exc:  # noqa: BLE001 - die Suche darf den Dienst nie stoeren
            LOGGER.debug("Suchantwort an %s fehlgeschlagen: %s", addr[0], exc)


async def serve(info, port: int = DISCOVERY_PORT, host: str = "0.0.0.0") -> None:
    """Auf Rundfragen antworten, bis der Task abgebrochen wird.

    ``info()`` liefert die Antwort. SO_REUSEADDR: Mehrere Dienste auf einem
    Rechner (``--instance``) bekommen jede Rundfrage alle.
    """
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    if hasattr(socket, "SO_REUSEPORT"):
        try:
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
        except OSError:
            pass
    try:
        sock.bind((host, port))
    except OSError as exc:
        sock.close()
        LOGGER.warning("Suche der Netzwerk-Displays nicht moeglich (UDP %d): %s", port, exc)
        await asyncio.Event().wait()
    transport, _ = await asyncio.get_running_loop().create_datagram_endpoint(
        lambda: _Responder(info), sock=sock
    )
    try:
        await asyncio.Event().wait()
    finally:
        transport.close()
