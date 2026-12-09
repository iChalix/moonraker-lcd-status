"""Zusammenspiel von Moonraker, Bedienlogik und Display."""

from __future__ import annotations

import asyncio
import logging
import time

from . import describe, discovery, protocol, screen
from .config import Config
from .i18n import Translator
from .moonraker import MoonrakerClient, NotConnected, RpcError
from .printer import Printer
from .serial_link import LcdLink, LinkError, PortMissing, Released, WrongDevice
from .ui import UI

LOGGER = logging.getLogger(__name__)

PING_INTERVAL = 8.0
RECONNECT_DELAY = 3.0
#: so lange muss eine Verbindung halten, damit die Pause wieder bei 3 s beginnt
STABLE_SESSION = 30.0
#: so oft schaut der Dienst waehrend eines Drucks nach, ob er wieder verbinden darf
HOLD_CHECK = 3.0
#: Makros duerfen dauern (Homing, Mesh) - das ist kein Fehler
ACTION_TIMEOUT = 1800.0


class Display:
    """Zeichnet die Bedienoberflaeche auf den Arduino und nimmt Eingaben an."""

    def __init__(self, config: Config, ui: UI, translate, printer=None) -> None:
        self._config = config
        self._ui = ui
        self._printer = printer
        self._t = translate
        self.link = LcdLink(config.serial, on_event=self._on_event)
        self._wake = None
        self._last_error = ""
        self._reinit = False
        self._release = False
        self.ident = None

    def wake(self) -> None:
        if self._wake is not None:
            self._wake.set()

    def _on_event(self, payload: bytes) -> None:
        encoder = self._config.encoder
        kind, now = payload[:1], time.monotonic()
        if encoder.enabled:
            if kind == b"R":
                steps = protocol.parse_rotation(payload)
                self._ui.rotate(-steps if encoder.reverse else steps, now)
            elif kind == b"S":
                self._ui.click(now)
            elif kind == b"H":
                self._ui.long_press(now)
        self.wake()

    async def run(self) -> None:
        self._wake = asyncio.Event()
        try:
            await self._run()
        finally:
            self.link.stop()

    async def _run(self) -> None:
        failures = 0
        #: Geraeteknoten, an dem der letzte Versuch scheiterte
        failed_node = None
        while True:
            delay = RECONNECT_DELAY
            started = None
            #: waehrend der Pause auf Neuanstecken achten; ``watch`` ist der Knoten
            #: beim Fehlschlag, ``None`` wenn der Port da schon fehlte
            watching = False
            watch = None
            #: Geraeteknoten der laufenden Sitzung
            session_node = None
            try:
                self.ident = await self.link.connect()
                started = time.monotonic()
                session_node = self.link.signature()
                failed_node = None
                self._last_error = ""
                await self._session()
            except Released:
                LOGGER.info("Netzwerk-Display freigegeben")
                delay = 0.2
            except WrongDevice as exc:
                self._note(str(exc))
                delay = self._config.serial.wrong_device_delay
                watching = True
                watch = self.link.signature()
                if watch is not None and watch != failed_node:
                    # Erster Fehlschlag an diesem Geraeteknoten: Direkt nach dem
                    # Anstecken scheitert die Kennung oft nur an einem gestoerten
                    # Oeffnen (CH340 meldet -71). Einmal bald wiederholen.
                    delay = RECONNECT_DELAY
                failed_node = watch
            except PortMissing as exc:
                # nur ein Blick ins Dateisystem: schnell wieder da nach dem Anstecken
                self._note(str(exc))
            except LinkError as exc:
                self._note(str(exc))
                if started is not None and time.monotonic() - started >= STABLE_SESSION:
                    failures = 0
                delay = self.retry_delay(failures)
                failures += 1
                watching = True
                # Wird das Display ab- und wieder angesteckt, nicht die ganze
                # Pause abwarten: Ein neuer Geraeteknoten ist ein frischer CH340,
                # kein haengender, den man mit Oeffnungsversuchen nur stoeren wuerde.
                if session_node is not None:
                    watch = failed_node = session_node
                else:
                    watch = self.link.signature()
                    if watch is not None and watch != failed_node:
                        # Oeffnen am frisch angesteckten Display gescheitert
                        # (CH340 meldet -71): einmal bald wiederholen.
                        delay = RECONNECT_DELAY
                    failed_node = watch
                if self.link.network:
                    # das Warten auf die naechste Verbindung kostet nichts
                    delay = 0.2
                elif self._printing() and not self.link.ble:
                    # an der BLE-Bruecke stoert ein Versuch den USB des Pi nicht
                    delay = None
            finally:
                await self._shutdown_session()
            if delay is None:
                await self._hold_while_printing()
                delay = RECONNECT_DELAY
            if watching and not self.link.network:
                # auch wenn der Port beim Fehlschlag schon fehlte (abgesteckt
                # waehrend des Verbindens): Neuanstecken beendet die Pause
                await self._wait_or_replug(delay, watch)
            else:
                await asyncio.sleep(delay)

    async def _wait_or_replug(self, seconds: float, node) -> None:
        """Bis zu ``seconds`` warten, frueher weiter, sobald sich der Arduino neu anmeldet.

        ``node`` ist das Kennzeichen des Geraeteknotens beim Fehlschlag, ``None``
        wenn der Port da schon fehlte. Ein neues Kennzeichen heisst: abgesteckt
        und wieder angesteckt, oder der Treiber wurde neu gebunden. Nur ein Blick
        ins Dateisystem, ohne USB-Verkehr.
        """
        remaining = seconds
        while remaining > 0:
            step = min(HOLD_CHECK, remaining)
            await asyncio.sleep(step)
            remaining -= step
            now = self.link.signature()
            if now is not None and now != node:
                LOGGER.info("Display wurde neu angesteckt")
                return

    def _printing(self) -> bool:
        return self._printer is not None and self._printer.phase.active

    async def _hold_while_printing(self) -> None:
        """Nach einem USB-Fehler waehrend eines Drucks den Port nicht anfassen.

        Jeder Oeffnungsversuch an einem gestoerten CH340 erzeugt neue USB-Fehler;
        an einem einfachen Hub koennen die eine Klipper-MCU abreissen und den
        Druck abbrechen. Weiter geht es nach dem Druck oder sobald sich der
        Arduino neu angemeldet hat (neuer Geraeteknoten nach dem Abstecken).
        """
        LOGGER.warning("Display: neuer Versuch erst nach dem Druck oder nach neuem Anstecken")
        before = self.link.signature()
        while self._printing():
            await asyncio.sleep(HOLD_CHECK)
            now = self.link.signature()
            if now is not None and now != before:
                LOGGER.info("Display wurde neu angesteckt")
                return

    def retry_delay(self, failures: int) -> float:
        """Pause nach ``failures`` Fehlschlaegen in Folge: 3, 6, 12 ... reconnect_max.

        Ein haengender CH340 antwortet auf jeden Oeffnungsversuch mit USB-Fehlern.
        Haengt er an einem einfachen Hub (z. B. FE1.1s), stoeren die auch die
        Klipper-MCUs am selben Hub - bis zum Abbruch des Drucks.
        """
        return min(RECONNECT_DELAY * 2 ** min(failures, 16), self._config.serial.reconnect_max)

    def _note(self, message: str) -> None:
        if message != self._last_error:
            LOGGER.warning("Display: %s", message)
        self._last_error = message

    async def _shutdown_session(self) -> None:
        """Beim Beenden das Display dunkel schalten, dann schliessen."""
        try:
            if self.link.network:
                # der ESP zeigt dann seine Druckerauswahl
                await asyncio.wait_for(self.link.release(), 2.0)
            elif self.link.connected:
                await asyncio.wait_for(self._darken(), 2.0)
        except (LinkError, asyncio.TimeoutError):
            pass
        finally:
            await self.link.close()

    async def _darken(self) -> None:
        await self.link.send(protocol.CLEAR)
        await self.link.send(protocol.backlight(False))

    def _lines(self) -> list:
        ident = self.ident
        if ident.protocol != protocol.VERSION:
            old = ident.protocol < protocol.VERSION
            lines = [self._t("sketch_old" if old else "service_old")]
            lines.append("Sketch %s" % ident.sketch if not old else self._t("sketch_flash"))
            lines = [screen.fit(line, ident.cols) for line in lines]
            return (lines + [" " * ident.cols] * ident.rows)[: ident.rows]
        return self._ui.render(time.monotonic(), time.time())

    async def _session(self) -> None:
        ident = self.ident
        LOGGER.info(
            "Display verbunden%s: %dx%d, Sketch %s (Protokoll %d), LCD %s",
            " ueber %s" % self.link.peer if self.link.peer else "",
            ident.cols, ident.rows, ident.sketch, ident.protocol,
            "auf 0x%02X" % ident.address if ident.lcd_found else "NICHT GEFUNDEN",
        )
        if not ident.lcd_found:
            LOGGER.warning("Arduino findet kein LCD am I2C-Bus - Verdrahtung SDA/SCL pruefen")
        self._ui.resize(ident.cols, ident.rows)
        self._ui.sketch = ident.sketch
        display = self._config.display
        shown, light = [None] * ident.rows, None
        await self._upload_glyphs()
        last_sent = last_init = time.monotonic()
        while True:
            if self._release:
                self._release = False
                raise Released("Drucker wechseln")
            if self.link.was_reset:
                LOGGER.info("Arduino wurde neu gestartet - Display wird neu aufgebaut")
                self.link.was_reset = False
                shown, light = [None] * ident.rows, None
                await self._upload_glyphs()
            now = time.monotonic()
            due = display.reinit_interval > 0 and now - last_init >= display.reinit_interval
            if due or self._reinit:
                self._reinit = False
                await self.link.send(protocol.REINIT)
                last_init = now
            # erst zeichnen, dann Licht: das Display geht nie mit altem Inhalt an
            for index, line in enumerate(self._lines()):
                codes = screen.to_codes(line, display.charset)
                if codes != shown[index]:
                    await self.link.send(protocol.row(index, codes))
                    shown[index], last_sent = codes, time.monotonic()
            wanted = self._ui.backlight(time.monotonic())
            if wanted != light:
                await self.link.send(protocol.backlight(wanted))
                light, last_sent = wanted, time.monotonic()
            if time.monotonic() - last_sent >= PING_INTERVAL:
                await self.link.send(protocol.PING)
                last_sent = time.monotonic()
            if not self.link.connected:
                raise LinkError("Verbindung verloren")
            try:
                await asyncio.wait_for(self._wake.wait(), display.refresh_interval)
            except asyncio.TimeoutError:
                pass
            else:
                self._wake.clear()
                # Moonraker meldet viele kleine Aenderungen kurz nacheinander
                await asyncio.sleep(0.05)

    async def _upload_glyphs(self) -> None:
        for index, char in enumerate(screen.GLYPH_LIST):
            await self.link.send(protocol.glyph(index, screen.GLYPHS[char]))

    def refresh(self) -> None:
        """LCD neu initialisieren (Menuepunkt)."""
        self._reinit = True
        self.wake()

    def release(self) -> None:
        """Netzwerk-Display freigeben (Menuepunkt "Drucker wechseln")."""
        if self.link.network:
            self._release = True
            self.wake()


async def run_tasks(coroutines) -> None:
    tasks = [asyncio.ensure_future(coroutine) for coroutine in coroutines]
    try:
        done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        for task in done:
            task.result()
    finally:
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)


class Service:
    """Der Dienst: Moonraker lesen, Seiten zeichnen, Menuebefehle ausfuehren."""

    def __init__(self, config: Config) -> None:
        self._setup(config)
        self.client = MoonrakerClient(config.moonraker, self.printer, on_change=self.display.wake)

    def _setup(self, config: Config) -> None:
        """Alles ausser der Moonraker-Verbindung (die ersetzt der Simulator)."""
        self.config = config
        self.translate = Translator(config.display.language)
        self.printer = Printer(config, self.translate)
        self.ui = UI(config, self.printer, self.translate, on_action=self._on_action)
        self.display = Display(config, self.ui, self.translate, self.printer)
        self._actions: set = set()

    async def run(self) -> None:
        LOGGER.info("Moonraker-LCD-Status %s startet", describe())
        LOGGER.info("%s", self.config.describe())
        try:
            tasks = [self.client.run(), self.display.run()]
            if self.config.serial.listen:
                tasks.append(discovery.serve(self._discovery_answer))
            await run_tasks(tasks)
        finally:
            for task in list(self._actions):
                task.cancel()
            LOGGER.info("Dienst beendet")

    def _discovery_answer(self) -> bytes:
        printer, phase = self.printer, self.printer.phase
        status = self.translate(phase.value)
        if phase.active:
            status += " %d%%" % int(printer.progress * 100)
        return discovery.answer(
            self.config.serial.listen[1], self.display.link.busy, printer.display_name, status
        )

    def _on_action(self, action) -> None:
        task = asyncio.ensure_future(self._perform(action))
        self._actions.add(task)
        task.add_done_callback(self._actions.discard)

    async def _perform(self, action) -> None:
        LOGGER.info("Menue: %s", action.label)
        if action.kind == "refresh":
            self.display.refresh()
            return
        if action.kind == "release":
            self.display.release()
            return
        if action.kind == "gcode":
            method, params = "printer.gcode.script", {"script": action.payload}
        elif action.kind == "print":
            method, params = "printer.print.start", {"filename": action.payload}
        elif action.kind == "power":
            method = "machine.device_power.post_device"
            params = {"device": action.payload, "action": "toggle"}
        else:
            method, params = action.method, None
        self.ui.notice("%s: %s" % (action.label, self.translate("sent")), time.monotonic(), 2.0)
        try:
            await self.client.call(method, params, timeout=ACTION_TIMEOUT)
        except NotConnected as exc:
            # beim Herunterfahren bricht die Verbindung erwartungsgemaess ab
            LOGGER.info("Menue %s: %s", action.label, exc)
            if not method.startswith("machine."):
                self.ui.notice(self.translate("failed"), time.monotonic())
        except (RpcError, asyncio.TimeoutError) as exc:
            LOGGER.warning("Menue %s fehlgeschlagen: %s", action.label, exc)
            text = screen.clean("%s: %s" % (self.translate("failed"), exc))
            self.ui.notice(text, time.monotonic(), 6.0)
        except Exception as exc:  # noqa: BLE001 - ein Menuebefehl darf den Dienst nie beenden
            LOGGER.warning("Menue %s fehlgeschlagen: %r", action.label, exc)
            self.ui.notice(self.translate("failed"), time.monotonic())
        self.display.wake()
