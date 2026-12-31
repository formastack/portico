"""Check failure reporting without starting a daemon or generating a core dump."""

import signal
import subprocess
import sys
import unittest
from functools import partial
from unittest.mock import Mock, patch

from pipewire import require_running, service


class ServiceTests(unittest.TestCase):
    def test_service_reports_the_daemon_exit_status(self):
        # A cooperative service receives our explicit shutdown request.
        # Its exit code must survive, including the value 124.
        for status in (0, 124):
            code = f"""
import signal, sys
signal.signal(signal.SIGTERM, lambda *_: sys.exit({status}))
print("ready", flush=True)
signal.pause()
"""
            capture = partial(subprocess.Popen, stdout=subprocess.PIPE)
            with self.subTest(status=status), patch("pipewire.subprocess.Popen", capture):
                try:
                    with service(sys.executable, "-c", code) as child:
                        self.assertEqual(child.stdout.readline(), b"ready\n")
                except subprocess.CalledProcessError as error:
                    self.assertNotEqual(status, 0)
                    self.assertEqual(error.returncode, status)
                else:
                    self.assertEqual(status, 0)

    @patch("pipewire.subprocess.Popen")
    def test_unresponsive_service_is_killed_and_fails(self, popen):
        manager = popen.return_value.__enter__.return_value
        manager.wait.side_effect = subprocess.TimeoutExpired("wireplumber", 2)
        with self.assertRaises(subprocess.TimeoutExpired):
            with service("wireplumber"):
                pass
        manager.kill.assert_called_once_with()

    @patch("pipewire.subprocess.Popen")
    def test_abort_during_shutdown_fails_successful_client(self, popen):
        manager = popen.return_value.__enter__.return_value
        manager.wait.return_value = -signal.SIGABRT
        with self.assertRaises(subprocess.CalledProcessError) as error:
            with service("wireplumber"):
                pass
        self.assertEqual(error.exception.returncode, -signal.SIGABRT)
        self.assertEqual(error.exception.cmd, ("wireplumber",))

    def test_clean_exit_before_disconnect_is_a_failure(self):
        server = Mock()
        server.poll.return_value = None
        manager = Mock(args=["wireplumber"], returncode=0)
        manager.poll.return_value = 0
        with self.assertRaisesRegex(RuntimeError, "wireplumber"):
            require_running(server, manager)


if __name__ == "__main__":
    unittest.main()
