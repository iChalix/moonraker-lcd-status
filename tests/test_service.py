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

    def __init__(self, outcomes):
        self.outcomes = list(outcomes)
        self.connected = False

    def stop(self):
        pass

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


if __name__ == "__main__":
    unittest.main()
