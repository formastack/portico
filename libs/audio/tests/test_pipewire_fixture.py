"""Check failure reporting without starting a daemon or generating a core dump."""

import signal
import subprocess
import unittest
from unittest.mock import Mock, patch

from pipewire import require_running, service


class ServiceTests(unittest.TestCase):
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
