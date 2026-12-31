"""Run under dbus-run-session with a private PipeWire server and a null sink.

After playback drains, stop the server or remove just the sink (--unplug).
For --run, keep both services alive throughout the supplied command. All
three modes require a clean exit from each service, including WirePlumber
when it loses its connection to the server.
"""

import json
import os
import select
import signal
import subprocess
import sys
import tempfile
import time
from contextlib import contextmanager
from pathlib import Path

SINK = """
context.objects = [
    { factory = adapter
      args = {
        factory.name = support.null-audio-sink
        node.name = portico-sink
        node.description = "Portico test sink"
        media.class = Audio/Sink
        audio.position = [ FL FR ]
      }
    }
]
"""

# The virtual sink needs default selection, node setup and stream linking.
# Desktop device policy, media player control and saved state add shutdown
# callbacks that can race with the intentional server disconnect.
PROFILE = """
wireplumber.profiles = {
    portico = {
        inherits = [ base ]
        metadata.sm-settings = required
        policy.default-nodes = required
        policy.node = required
        policy.linking.standard = required
        support.standard-event-source = required
        hooks.linking.pause-playback = disabled
        hooks.stream.state = disabled
        hooks.default-nodes.state = disabled
        hardware.audio = disabled
        hardware.bluetooth = disabled
        hardware.video-capture = disabled
    }
}
"""


def arm_deadline():
    # This Linux fixture is single-threaded. The alarm survives exec and
    # bounds the daemon's lifetime even if the harness itself disappears.
    signal.alarm(18)


@contextmanager
def service(*args):
    # Signal and reap the actual daemon. A timeout wrapper can translate
    # an intentional SIGTERM into status 124 and hide the child's result.
    with subprocess.Popen(args, preexec_fn=arm_deadline) as process:
        try:
            yield process
        finally:
            process.terminate()
            try:
                status = process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                process.kill()
                raise
            if status:
                raise subprocess.CalledProcessError(status, args)


def require_running(*services):
    for process in services:
        if process.poll() is not None:
            raise RuntimeError(f"service exited early ({process.returncode}): {process.args}")


def remove_sink():
    # Match the private node by name. IDs can be reused across server runs.
    nodes = json.loads(subprocess.check_output(["pw-dump"], timeout=2))
    (sink_id,) = (
        node["id"] for node in nodes
        if node["type"] == "PipeWire:Interface:Node"
        and node["info"]["props"].get("node.name") == "portico-sink"
    )
    subprocess.run(["pw-cli", "destroy", str(sink_id)], timeout=2, check=True)


def main(root: Path, args: list[str]):
    for name in ("XDG_RUNTIME_DIR", "PIPEWIRE_RUNTIME_DIR", "XDG_STATE_HOME", "XDG_CONFIG_HOME"):
        os.environ[name] = str(root)
    os.environ.update(PIPEWIRE_REMOTE="pipewire-0", PORTICO_TEST_PIPEWIRE="1")
    for key in ("PIPEWIRE_CONFIG_DIR", "PIPEWIRE_CONFIG_NAME", "WIREPLUMBER_CONFIG_DIR"):
        os.environ.pop(key, None)
    for name, config in [("pipewire", SINK), ("wireplumber", PROFILE)]:
        directory = root / name / f"{name}.conf.d"
        directory.mkdir(parents=True)
        (directory / "99-portico.conf").write_text(config, encoding="utf-8")

    with service("pipewire") as server:
        for _ in range(100):
            require_running(server)
            if (root / "pipewire-0").is_socket():
                break
            time.sleep(0.02)
        else:
            raise RuntimeError("PipeWire did not create a local socket")
        with service("wireplumber", "-p", "portico") as manager:
            for _ in range(50):
                require_running(server, manager)
                # Node enumeration alone succeeds before WirePlumber starts.
                info = subprocess.run(
                    ["wpctl", "inspect", "@DEFAULT_AUDIO_SINK@"], timeout=2, capture_output=True
                )
                if info.returncode == 0 and b'node.name = "portico-sink"' in info.stdout:
                    break
                time.sleep(0.04)
            else:
                raise RuntimeError("private PipeWire sink unavailable")
            if args[0] == "--run":
                status = subprocess.run(args[1:], timeout=10).returncode
                require_running(server, manager)
                return status
            unplug = "--unplug" in args[1:]
            with subprocess.Popen([args[0]], stdout=subprocess.PIPE) as client:
                try:
                    if not select.select([client.stdout], [], [], 8)[0] or client.stdout.readline() != b"drained\n":
                        raise RuntimeError("client failed to drain both streams")
                    require_running(server, manager)
                    if unplug:
                        remove_sink()
                    else:
                        server.terminate()
                        # Let the policy manager observe the disconnect and exit.
                        manager.wait(timeout=3)
                    status = client.wait(timeout=5)
                    if unplug:
                        require_running(server, manager)
                    return status
                finally:
                    client.kill()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="portico-pw-") as tmp:
        sys.exit(main(Path(tmp), sys.argv[1:]))
