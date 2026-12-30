"""Exercise playback and disconnects using a private, hardware-free session."""

import json
import os
import select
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

PROFILE = """
wireplumber.profiles = {
    portico = {
        inherits = [ base ]
        metadata.sm-settings = required
        metadata.sm-objects = required
        policy.standard = required
        hardware.audio = disabled
        hardware.bluetooth = disabled
        hardware.video-capture = disabled
    }
}
"""


@contextmanager
def service(*args):
    # A hard timeout also covers a harness killed by its parent.
    with subprocess.Popen(["timeout", "-k", "2", "18", *args]) as process:
        try:
            yield process
        finally:
            process.terminate()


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
            if (root / "pipewire-0").is_socket():
                break
            time.sleep(0.02)
        else:
            raise RuntimeError("PipeWire did not create a local socket")
        with service("wireplumber", "-p", "portico"):
            for _ in range(50):
                status = subprocess.check_output(["wpctl", "status"], timeout=2)
                if b"Portico test sink" in status:
                    break
                time.sleep(0.04)
            else:
                raise RuntimeError("private PipeWire sink unavailable")
            if args[0] == "--run":
                return subprocess.run(args[1:], timeout=10).returncode
            unplug = "--unplug" in args[1:]
            with subprocess.Popen([args[0]], stdout=subprocess.PIPE) as client:
                try:
                    if not select.select([client.stdout], [], [], 8)[0] or client.stdout.readline() != b"drained\n":
                        raise RuntimeError("client failed to drain both streams")
                    if unplug:
                        remove_sink()
                    else:
                        server.terminate()
                    status = client.wait(timeout=5)
                    if unplug and server.poll() is not None:
                        raise RuntimeError("private server stopped during sink removal")
                    return status
                finally:
                    client.kill()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="portico-pw-") as tmp:
        sys.exit(main(Path(tmp), sys.argv[1:]))
