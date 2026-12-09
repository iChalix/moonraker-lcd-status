"""Verbindung zum Display-Arduino mit Kennung und Quittungen.

Seriell (USB) oder ueber das Netz: Bei ``port = listen://...`` wartet der Dienst
auf eine TCP-Verbindung von einem ESP8266, der LCD und Drehgeber selbst steuert
(arduino/MoonrakerLcdWifi). Bei ``port = ble://AA:BB:...`` steckt der Arduino an
einer ESP32-S3-Bruecke, die per Bluetooth angebunden ist (siehe ble_port.py).
Protokoll und Quittungen sind dieselben.
"""

from __future__ import annotations

import asyncio
import logging
import os
import socket
import time

from . import ble_port, protocol
from .config import SerialConfig

LOGGER = logging.getLogger(__name__)

try:  # pragma: no cover
    import serial as pyserial
except ImportError:  # pragma: no cover
    pyserial = None

try:  # pragma: no cover - nur unter Windows nicht vorhanden
    import termios
except ImportError:  # pragma: no cover
    termios = None

ACK_TIMEOUT = 0.5
#: WLAN und Bluetooth haben mehr Laufzeit-Schwankung als USB
NET_ACK_TIMEOUT = 1.5
ATTEMPTS = 3
#: an den ESP: Verbindung beenden und die Druckerauswahl zeigen (nur uebers Netz)
RELEASE = b"X"

_PORT_ERRORS = (OSError, TypeError) + ((pyserial.SerialException,) if pyserial else ())


class SerialUnavailable(RuntimeError):
    """Das Paket ``pyserial`` fehlt."""


class LinkError(RuntimeError):
    """Port nicht zu oeffnen oder Verbindung verloren."""


class PortMissing(LinkError):
    """Der Port existiert nicht (Arduino abgesteckt). Pruefen kostet keinen USB-Verkehr."""


class WrongDevice(LinkError):
    """Am Port meldet sich kein Display-Arduino."""


class Released(LinkError):
    """Das Netzwerk-Display wurde freigegeben (Drucker wechseln)."""


class _NetPort:
    """TCP-Verbindung mit den Methoden, die die Verbindung von pyserial nutzt."""

    def __init__(self, sock: socket.socket) -> None:
        self._sock = sock
        # Befehl und Quittung sind winzig: ohne Nagle keine 40-ms-Verzoegerung
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
        sock.settimeout(2.0)

    def fileno(self) -> int:
        return self._sock.fileno()

    def read(self, size: int) -> bytes:
        return self._sock.recv(size)

    def write(self, data: bytes) -> None:
        self._sock.sendall(data)

    def close(self) -> None:
        self._sock.close()


def _keep_dtr(port) -> None:
    """DTR beim Schliessen stehen lassen (HUPCL aus).

    Der Reset des Arduino haengt ueber einen Kondensator an DTR: jede Flanke
    startet ihn neu. Linux setzt DTR beim Oeffnen selbst, bevor pyserial etwas
    tun kann - das erste Oeffnen nach dem Anstecken startet den Arduino deshalb
    immer neu. Bleibt DTR danach stehen, gibt es beim naechsten Oeffnen keine
    Flanke mehr. DTR abzuschalten waere falsch: dann kaeme sie beim naechsten
    Oeffnen wieder. Die Einstellung gilt, bis der Arduino abgesteckt wird.
    """
    if termios is None:
        return
    try:
        fd = port.fileno()
        attrs = termios.tcgetattr(fd)
        if attrs[2] & termios.HUPCL:
            attrs[2] &= ~termios.HUPCL
            termios.tcsetattr(fd, termios.TCSANOW, attrs)
    except (termios.error, OSError, ValueError, AttributeError, TypeError) as exc:
        LOGGER.debug("HUPCL nicht abschaltbar: %s", exc)


class LcdLink:
    """Ein Befehl, eine Quittung. Meldungen des Drehgebers gehen an ``on_event``.

    Der Dienst schreibt ausser der Frage nach der Kennung nichts, bevor sich der
    Arduino als Display gemeldet hat. Auf einem falschen Port (z. B. einem
    anderen CH340-Adapter) landet so nie Displayinhalt.
    """

    def __init__(self, config: SerialConfig, on_event=None) -> None:
        self._config = config
        self._on_event = on_event or (lambda payload: None)
        self._serial = None
        self._buffer = b""
        self._ident_future = None
        self._ack_future = None
        self._broken = ""
        #: Arduino hat sich waehrend der Verbindung neu gemeldet (Reset)
        self.was_reset = False
        self._rejected: set = set()
        self._listen = config.listen
        self._ble = config.ble
        self._server = None
        self._accept_task = None
        self._waiter = None
        self._pending = None
        #: Adresse des verbundenen Netzwerk-Displays
        self.peer = ""

    @property
    def network(self) -> bool:
        return self._listen is not None

    @property
    def ble(self) -> bool:
        """Der Arduino haengt an der BLE-USB-Bruecke."""
        return self._ble is not None

    @property
    def busy(self) -> bool:
        """Ein Netzwerk-Display ist verbunden (fuer die Suche der Displays)."""
        return self._serial is not None

    @property
    def connected(self) -> bool:
        return self._serial is not None and not self._broken

    # ------------------------------------------------------------------ Verbindung

    def _open_blocking(self):
        if not os.path.exists(self._config.port):
            raise PortMissing("%s ist nicht vorhanden" % self._config.port)
        port = pyserial.Serial()
        port.port = self._config.port
        port.baudrate = self._config.baudrate
        port.timeout = 0
        port.write_timeout = 2.0
        # nie einen Port mitbenutzen, den z. B. Klipper offen hat
        port.exclusive = True
        try:
            port.open()
        except (OSError, ValueError, pyserial.SerialException) as exc:
            raise LinkError("%s: %s" % (self._config.port, exc)) from exc
        if self._config.avoid_reset:
            _keep_dtr(port)
        return port

    def signature(self):
        """Kennzeichen des Geraeteknotens; aendert sich, wenn sich der Arduino neu anmeldet.

        Nur ein Blick ins Dateisystem, ohne USB-Verkehr. ``None``: Port fehlt.
        """
        if self.network or self.ble or not self._config.port:
            return None
        try:
            target = os.path.realpath(self._config.port)
            info = os.stat(target)
        except OSError:
            return None
        return target, info.st_ino, info.st_ctime_ns

    # ------------------------------------------------------------------ Netzwerk

    def _start_listening(self) -> None:
        if self._server is not None:
            return
        host, port = self._listen
        family = socket.AF_INET6 if ":" in host else socket.AF_INET
        server = socket.socket(family, socket.SOCK_STREAM)
        try:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind((host, port))
            server.listen(4)
            server.setblocking(False)
        except OSError as exc:
            server.close()
            raise LinkError("kann nicht auf %s:%d warten: %s" % (host, port, exc)) from exc
        self._server = server
        self._accept_task = asyncio.get_running_loop().create_task(self._accept_loop())
        LOGGER.info("warte auf das Netzwerk-Display an %s:%d", host, port)

    async def _accept_loop(self) -> None:
        loop = asyncio.get_running_loop()
        while True:
            try:
                conn, addr = await loop.sock_accept(self._server)
            except OSError as exc:
                LOGGER.warning("Netzwerk-Display: %s", exc)
                await asyncio.sleep(1.0)
                continue
            if self._waiter is not None and not self._waiter.done():
                self._waiter.set_result((conn, addr))
            elif self._serial is None and self._pending is None:
                self._pending = (conn, addr)
            elif self._serial is not None and addr[0] == self.peer and self._pending is None:
                # derselbe ESP nach einem WLAN-Aussetzer: die alte Verbindung ist tot
                self._pending = (conn, addr)
                self._fail("Display hat sich neu verbunden")
            else:
                # ein Display gleichzeitig; der ESP zeigt "belegt"
                LOGGER.info("Netzwerk-Display von %s abgewiesen: schon eines verbunden", addr[0])
                conn.close()

    async def _accept(self):
        self._start_listening()
        if self._pending is not None:
            pending, self._pending = self._pending, None
            return pending
        self._waiter = asyncio.get_running_loop().create_future()
        try:
            return await self._waiter
        finally:
            self._waiter = None

    def stop(self) -> None:
        """Nicht mehr auf Netzwerk-Displays warten (Dienstende)."""
        if self._accept_task is not None:
            self._accept_task.cancel()
            self._accept_task = None
        if self._pending is not None:
            self._pending[0].close()
            self._pending = None
        if self._server is not None:
            self._server.close()
            self._server = None

    async def release(self) -> None:
        """Netzwerk-Display freigeben: der ESP zeigt wieder die Druckerauswahl."""
        if self.network and self.connected:
            try:
                await self._write(protocol.encode(RELEASE))
            except LinkError:
                pass
        await self.close()

    # ------------------------------------------------------------------ Verbindung

    async def connect(self) -> protocol.Ident:
        loop = asyncio.get_running_loop()
        if self.network:
            conn, addr = await self._accept()
            self.peer = addr[0]
            self._serial = _NetPort(conn)
        elif self.ble:
            self._serial = await self._open_ble()
        else:
            if pyserial is None:  # pragma: no cover
                raise SerialUnavailable("Python-Paket 'pyserial' fehlt - bitte 'pip install pyserial'")
            if not self._config.port:
                raise LinkError("keine serielle Schnittstelle konfiguriert ([serial] port)")
            self._serial = await loop.run_in_executor(None, self._open_blocking)
        self._buffer = b""
        self._broken = ""
        self.was_reset = False
        self._ident_future = loop.create_future()
        loop.add_reader(self._serial.fileno(), self._on_readable)
        try:
            return await self._handshake()
        except BaseException:
            await self.close()
            raise

    async def _open_ble(self):
        port = ble_port.BlePort(self._ble, self._config.baudrate)
        try:
            await port.open()
        except ble_port.BleUnavailable as exc:
            raise SerialUnavailable(str(exc)) from exc
        except ble_port.NoUsbDevice as exc:
            raise PortMissing(str(exc)) from exc
        except ble_port.BleError as exc:
            raise LinkError(str(exc)) from exc
        return port

    async def _handshake(self) -> protocol.Ident:
        # (warten, danach fragen). Nach einem Reset meldet sich der Arduino nach
        # dem Bootloader (gut 1,5 s) von selbst.
        started = time.monotonic()
        deadline = started + self._config.handshake_timeout
        if self.network:
            plan = [(0.2, True)]
        elif self._config.avoid_reset:
            # Meist laeuft der Sketch schon: gleich fragen. Das erste Oeffnen nach
            # dem Anstecken startet ihn trotzdem neu (siehe _keep_dtr) - dann den
            # Bootloader nicht mit Fragen stoeren, sondern auf die Meldung warten.
            plan = [(0.2, True), (0.5, False), (1.8, True)]
        else:
            plan = [(min(2.0, self._config.handshake_timeout / 2), True)]
        step = 0
        while True:
            wait, ask = plan[step] if step < len(plan) else (1.0, True)
            step += 1
            try:
                ident = await asyncio.wait_for(asyncio.shield(self._ident_future), wait)
                LOGGER.debug("Kennung nach %.2f s", time.monotonic() - started)
                return ident
            except asyncio.TimeoutError:
                pass
            if self._broken:
                raise LinkError(self._broken)
            if time.monotonic() >= deadline:
                raise WrongDevice(
                    "%s: keine Kennung vom Display-Arduino - falscher Port oder anderer Sketch"
                    % self._config.port
                )
            if ask:
                await self._write(protocol.encode(protocol.QUERY))

    async def close(self) -> None:
        port, self._serial = self._serial, None
        self.peer = ""
        if port is None:
            return
        loop = asyncio.get_running_loop()
        try:
            loop.remove_reader(port.fileno())
        except _PORT_ERRORS + (ValueError,):
            pass
        try:
            if isinstance(port, ble_port.BlePort):
                await port.aclose()
            else:
                await loop.run_in_executor(None, port.close)
        except Exception:  # noqa: BLE001
            pass

    # ------------------------------------------------------------------ senden

    async def _write(self, data: bytes) -> None:
        if self._serial is None or self._broken:
            raise LinkError(self._broken or "nicht verbunden")
        try:
            # Nachrichten sind kuerzer als jeder Sendepuffer, das blockiert nicht
            self._serial.write(data)
        except _PORT_ERRORS as exc:
            raise LinkError("Schreibfehler: %s" % exc) from exc

    async def send(self, payload: bytes) -> bool:
        """Befehl senden und quittieren lassen.

        ``False``: Der Sketch kennt den Befehl nicht. :class:`LinkError`:
        Verbindung verloren.
        """
        data = protocol.encode(payload)
        reply = b""
        for _ in range(ATTEMPTS):
            self._ack_future = asyncio.get_running_loop().create_future()
            await self._write(data)
            try:
                reply = await asyncio.wait_for(
                    self._ack_future, NET_ACK_TIMEOUT if self.network or self.ble else ACK_TIMEOUT
                )
            except asyncio.TimeoutError:
                reply = b""
                if self._broken:
                    break
                continue
            finally:
                self._ack_future = None
            if reply == b"K":
                return True
            if reply == b"NU":
                command = payload[:1]
                if command not in self._rejected:
                    self._rejected.add(command)
                    LOGGER.warning("Sketch lehnt Befehl %r ab", payload)
                return False
        raise LinkError(self._broken or "keine Quittung vom Arduino (%s)" % (reply.decode() or "Zeitlimit"))

    # ------------------------------------------------------------------ empfangen

    def _on_readable(self) -> None:
        port = self._serial
        if port is None:
            return
        try:
            chunk = port.read(256)
            if not chunk:
                raise OSError(getattr(port, "lost_reason", "") or "Geraet getrennt")
        except _PORT_ERRORS as exc:
            self._fail("Lesefehler: %s" % exc)
            return
        self._buffer += chunk
        if b"\n" not in self._buffer:
            # ein fremdes Geraet kann endlos ohne Zeilenende senden
            self._buffer = self._buffer[-256:]
            return
        *lines, self._buffer = self._buffer.split(b"\n")
        for line in lines:
            try:
                self._handle(protocol.decode(line))
            except protocol.ProtocolError as exc:
                LOGGER.debug("verworfen: %s", exc)

    def _fail(self, reason: str) -> None:
        self._broken = reason
        try:
            asyncio.get_running_loop().remove_reader(self._serial.fileno())
        except _PORT_ERRORS + (ValueError,):
            pass
        self._on_event(b"")

    def _handle(self, payload: bytes) -> None:
        kind = payload[:1]
        if kind == b"I":
            ident = protocol.parse_ident(payload)
            if self._ident_future is not None and not self._ident_future.done():
                self._ident_future.set_result(ident)
            else:
                self.was_reset = True
                self._on_event(b"")
        elif kind in (b"K", b"N"):
            if self._ack_future is not None and not self._ack_future.done():
                self._ack_future.set_result(payload)
        elif self._ident_future is not None and self._ident_future.done():
            self._on_event(payload)


def list_ports() -> list:
    """Verfuegbare serielle Schnittstellen (fuer die CLI)."""
    if pyserial is None:  # pragma: no cover
        raise SerialUnavailable("Python-Paket 'pyserial' fehlt")
    from serial.tools import list_ports as tools  # noqa: PLC0415

    return [(p.device, p.description or "", p.hwid or "") for p in tools.comports()]


def stable_names(directory: str) -> list:
    """``(Name, Ziel)`` aller Eintraege unter ``/dev/serial/by-id`` bzw. ``by-path``."""
    if not os.path.isdir(directory):
        return []
    return [
        (os.path.join(directory, name), os.path.realpath(os.path.join(directory, name)))
        for name in sorted(os.listdir(directory))
    ]
