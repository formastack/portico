"""Use the device contract maintained by the Optics release gate."""

import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
OPTICS = Path(os.environ.get("PORTICO_OPTICS_SOURCE", ROOT.parent / "optics")).resolve()

# The device suite qualifies the exact pair of source trees. Resolve the
# release policy from the same checkout that provides the Android toolchain.
policy = OPTICS / "tools/android"
if __name__ == "__main__":
    # Native SDK consumers can run the desktop suite without lab sources.
    # An explicit, incorrect override or incomplete checkout must still fail.
    if "PORTICO_OPTICS_SOURCE" not in os.environ and not OPTICS.exists():
        print("SKIP: Android tooling tests require the Optics source checkout")
        sys.exit(77)
    import unittest
    unittest.main(module=None, argv=[sys.argv[0], "discover", "-s", str(Path(__file__).parent)])

if not (policy / "evidence.py").is_file():
    sys.exit("Check out the matching Optics revision or set PORTICO_OPTICS_SOURCE")
sys.path.insert(0, str(policy))
try:
    import evidence
    import release_gate
finally:
    sys.path.pop(0)
