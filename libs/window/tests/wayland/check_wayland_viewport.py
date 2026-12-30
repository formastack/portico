"""Verify committed Wayland geometry for exact, padded, then exact buffers."""

import os
import re
import subprocess
import sys


def check(log: str) -> None:
    role = re.search(r"\.get_xdg_surface\(new id xdg_surface[@#]\d+, (wl_surface[@#]\d+)\)", log)
    if not role:
        raise ValueError("missing window surface")
    surface = role[1]
    view = re.search(rf"\.get_viewport\(new id (wp_viewport[@#]\d+), {surface}\)", log)
    if not view:
        raise ValueError(f"no viewport for {surface}")
    viewport = view[1]
    request = re.compile(r"probe: logical=(\d+)x(\d+) pixels=(\d+)x(\d+) fractional=([01])")
    create = re.compile(r"\.create_buffer\(new id (wl_buffer[@#]\d+), 0, (\d+), (\d+),")
    action = re.compile(rf"\b(?:{surface}|{viewport})\.(\w+)\(([^()]*)\)")
    buffers = {}
    ticket = attached = None
    commits = 0
    # These values persist until explicitly changed, including across commits.
    scale = 1
    unset = (-1, -1, -1, -1)
    source = unset
    destination = (-1, -1)
    for line in log.splitlines():
        if match := request.search(line):
            if ticket:
                raise ValueError("previous ticket never committed")
            ticket = tuple(map(int, match.groups()))
        if match := create.search(line):
            buffers[match[1]] = int(match[2]), int(match[3])
        if not (match := action.search(line)):
            continue
        name, args = match.groups()
        if name == "set_buffer_scale":
            scale = int(args)
        elif name == "set_source":
            source = tuple(map(float, args.split(",")))
        elif name == "set_destination":
            destination = tuple(map(int, args.split(",")))
        elif name == "attach":
            attached, x, y = args.split(",")
            if int(x) or int(y):
                raise ValueError(f"unexpected surface offset at commit {commits + 1}")
        elif name == "commit" and (ticket or attached):
            if not ticket or attached not in buffers:
                raise ValueError(f"commit {commits + 1} missing its ticket or SHM buffer")
            lw, lh, w, h, fractional = ticket
            padded = commits == 1
            bw, bh = buffers[attached]
            if padded and (bw <= w or bh <= h):
                raise ValueError("second attachment must have padding along both axes")
            if not padded and (bw, bh) != (w, h):
                raise ValueError(f"{attached} dimensions {(bw, bh)}, expected {(w, h)}")
            want_source = (0, 0, w, h) if padded else unset
            if source != want_source:
                raise ValueError(f"commit {commits + 1} source {source}, expected {want_source}")
            if padded or fractional:
                if scale != 1 or destination != (lw, lh):
                    raise ValueError(f"wrong viewport mapping at commit {commits + 1}")
            elif destination != (-1, -1) or (lw * scale, lh * scale) != (w, h):
                raise ValueError(f"wrong integer scale at commit {commits + 1}")
            commits += 1
            attached = ticket = None
    if commits != 3 or attached or ticket:
        raise ValueError(f"expected three complete attachments, got {commits}")


def main() -> int:
    probe = subprocess.run(
        [sys.argv[1]], env=dict(os.environ, WAYLAND_DEBUG="client", LC_ALL="C.UTF-8"),
        capture_output=True, text=True, errors="replace", timeout=10,
    )
    if probe.returncode:
        print(probe.stderr, file=sys.stderr)
        return probe.returncode
    try:
        check(probe.stderr)
    except ValueError as error:
        for line in probe.stderr.splitlines():
            if re.search(r"probe:|wp_viewport|wl_surface|create_buffer", line):
                print(line, file=sys.stderr)
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
