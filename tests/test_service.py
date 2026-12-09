import asyncio
import unittest
from unittest import mock

from moonraker_lcd import config as config_module
from moonraker_lcd import service
from moonraker_lcd.serial_link import LinkError, PortMissing, WrongDevice


class StopLoop(Exception):
    pass


class FakeLink:
    """Liefert nacheinander die vorgegebenen Ergebnisse von ``connect``."""

    network = False
    ble = False

    def __init__(self, outcomes, nodes=(None,)):
        self.outcomes = list(outcomes)
        self.connected = False
        #: nacheinander gelieferte Kennzeichen des Geraeteknotens, das letzte bleibt
        self.nodes = list(nodes)

    def stop(self):
        pass

    def signature(self):
        return self.nodes.pop(0) if len(self.nodes) > 1 else self.nodes[0]

    async def connect(self):
        outcome = self.outcomes.pop(0)
        if isinstance(outcome, Exception):
            raise outcome
        return outcome

    async def close(self):
        pass


class ReconnectTest(unittest.TestCase):
    def run_display(self, outcomes, session_seconds=0.0, reconnect_max=None):
        config = config_module.Config()
        if reconnect_max is not None:
            config.serial.reconnect_max = reconnect_max
        display = service.Display(config, ui=None, translate=lambda key: key)
        display.link = FakeLink(outcomes)
        clock = [1000.0]
        delays = []

        async def session():
            clock[0] += session_seconds
            raise LinkError("Verbindung verloren")

        async def sleep(delay):
            delays.append(delay)
            clock[0] += delay
            if not display.link.outcomes:
                raise StopLoop

        display._session = session

        async def wait_or_replug(seconds, node):
            # hier geht es nur um die Laenge der Pause, nicht ums Neuanstecken
            await sleep(seconds)

        display._wait_or_replug = wait_or_replug
        with mock.patch.object(service.asyncio, "sleep", sleep), \
                mock.patch.object(service.time, "monotonic", lambda: clock[0]), \
                mock.patch.object(service.LOGGER, "warning"):
            with self.assertRaises(StopLoop):
                asyncio.run(display.run())
        return delays

    def test_delay_doubles_up_to_the_limit(self):
        delays = self.run_display([LinkError("EIO")] * 7)
        self.assertEqual(delays, [3.0, 6.0, 12.0, 24.0, 48.0, 60.0, 60.0])

    def test_limit_is_configurable(self):
        delays = self.run_display([LinkError("EIO")] * 4, reconnect_max=10)
        self.assertEqual(delays, [3.0, 6.0, 10.0, 10.0])

    def test_missing_port_is_checked_quickly(self):
        delays = self.run_display([LinkError("EIO")] * 3 + [PortMissing("weg")] * 2)
        self.assertEqual(delays, [3.0, 6.0, 12.0, 3.0, 3.0])

    def test_wrong_device_keeps_its_own_delay(self):
        delays = self.run_display([WrongDevice("falsch")])
        self.assertEqual(delays, [60.0])

    def test_stable_session_resets_the_delay(self):
        outcomes = [LinkError("EIO")] * 3 + [object()]
        delays = self.run_display(outcomes, session_seconds=service.STABLE_SESSION)
        self.assertEqual(delays, [3.0, 6.0, 12.0, 3.0])

    def test_short_sessions_keep_growing(self):
        delays = self.run_display([object()] * 4, session_seconds=1.0)
        self.assertEqual(delays, [3.0, 6.0, 12.0, 24.0])


class WrongDeviceRetryTest(unittest.TestCase):
    """Keine Kennung am USB-Port: einmal bald wiederholen, dann lange warten."""

    def run_display(self, outcomes, nodes):
        config = config_module.Config()
        display = service.Display(config, ui=None, translate=lambda key: key)
        link = FakeLink(outcomes, nodes)
        connect = link.connect

        async def connect_or_stop():
            if not link.outcomes:
                raise StopLoop
            return await connect()

        link.connect = connect_or_stop
        display.link = link
        delays = []

        async def sleep(delay):
            delays.append(delay)

        with mock.patch.object(service.asyncio, "sleep", sleep), \
                mock.patch.object(service.LOGGER, "warning"), mock.patch.object(service.LOGGER, "info"):
            with self.assertRaises(StopLoop):
                asyncio.run(display.run())
        return delays

    def test_first_failure_retries_soon_then_waits_long(self):
        node = ("tty", 1, 1)
        delays = self.run_display([WrongDevice("falsch")] * 2, [node])
        # 3 s nach dem ersten Fehlschlag, danach wrong_device_delay (60 s) in Schritten
        self.assertEqual(delays, [service.RECONNECT_DELAY] + [service.HOLD_CHECK] * 20)

    def test_replugged_display_ends_the_long_wait(self):
        old, new = ("tty", 1, 1), ("tty", 2, 2)
        delays = self.run_display([WrongDevice("falsch")] * 2, [old] * 5 + [new])
        self.assertEqual(delays, [service.RECONNECT_DELAY] + [service.HOLD_CHECK] * 3)

    def test_new_node_gets_a_quick_retry_again(self):
        first, second = ("tty", 1, 1), ("tty", 2, 2)
        # Fehlschlag, Wiederholung scheitert, lange Pause endet durch Neuanstecken,
        # am neuen Knoten wieder nur 3 s
        delays = self.run_display(
            [WrongDevice("falsch")] * 3, [first] * 3 + [second]
        )
        self.assertEqual(delays, [service.RECONNECT_DELAY, service.HOLD_CHECK, service.RECONNECT_DELAY])


class ReplugAfterLostSessionTest(unittest.TestCase):
    """Verbindung verloren: Neuanstecken beendet die wachsende Pause."""

    def run_display(self, outcomes, nodes):
        config = config_module.Config()
        display = service.Display(config, ui=None, translate=lambda key: key)
        link = FakeLink(outcomes, nodes)
        connect = link.connect

        async def connect_or_stop():
            if not link.outcomes:
                raise StopLoop
            return await connect()

        async def session():
            raise LinkError("Verbindung verloren")

        link.connect = connect_or_stop
        display.link = link
        display._session = session
        delays = []

        async def sleep(delay):
            delays.append(delay)

        with mock.patch.object(service.asyncio, "sleep", sleep), \
                mock.patch.object(service.LOGGER, "warning"), mock.patch.object(service.LOGGER, "info"):
            with self.assertRaises(StopLoop):
                asyncio.run(display.run())
        return delays

    def test_same_node_waits_the_full_pause(self):
        node = ("tty", 1, 1)
        # Pausen 3, 6, 12 s in Schritten von HOLD_CHECK
        self.assertEqual(self.run_display([object()] * 3, [node]), [service.HOLD_CHECK] * 7)

    def test_replug_cuts_the_pause_short(self):
        old, new = ("tty", 1, 1), ("tty", 2, 2)
        # Sitzung, Pruefung, Sitzung, 2 Pruefungen, Sitzung, dann neuer Knoten
        nodes = [old] * 7 + [new]
        self.assertEqual(self.run_display([object()] * 3, nodes), [service.HOLD_CHECK] * 5)

    def test_open_error_on_replugged_display_retries_soon(self):
        old, new = ("tty", 1, 1), ("tty", 2, 2)
        # Sitzung an old, verloren; neu angesteckt (new), Oeffnen scheitert zweimal
        outcomes = [object(), LinkError("[Errno 71] Protocol error"), LinkError("[Errno 71] Protocol error")]
        delays = self.run_display(outcomes, [old, new])
        # 3 s bis zum Neuanstecken, 3 s statt 6 s nach dem ersten Oeffnungsfehler,
        # danach wieder die wachsende Pause (12 s)
        self.assertEqual(sum(delays), 3.0 + 3.0 + 12.0)

    def test_open_error_on_same_node_keeps_growing(self):
        node = ("tty", 1, 1)
        outcomes = [LinkError("[Errno 71] Protocol error")] * 3
        delays = self.run_display(outcomes, [node])
        # erster Fehlschlag am Knoten 3 s, danach 6 und 12 s
        self.assertEqual(sum(delays), 3.0 + 6.0 + 12.0)

    def test_display_plugged_in_after_vanishing_during_connect(self):
        new = ("tty", 2, 2)
        # Port verschwindet beim Verbinden (abgesteckt): Knoten fehlt beim
        # Fehlschlag. Die dritte Pause (12 s) endet, sobald er wieder da ist.
        outcomes = [LinkError("Lesefehler")] * 3
        delays = self.run_display(outcomes, [None] * 6 + [new])
        self.assertEqual(sum(delays), 3.0 + 6.0 + 3.0)


if __name__ == "__main__":
    unittest.main()
