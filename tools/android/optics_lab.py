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
    import unittest
    # Platform packaging has no Optics dependency. Keep it covered in a
    # standalone checkout and require a complete tree for the paired lab.
    argv = [sys.argv[0], "discover", "-s", str(Path(__file__).parent)]
    if "PORTICO_OPTICS_SOURCE" not in os.environ and not OPTICS.exists():
        argv.extend(["-p", "test_build.py"])
    unittest.main(module=None, argv=argv)

if not (policy / "evidence.py").is_file():
    sys.exit("Check out the matching Optics revision or set PORTICO_OPTICS_SOURCE")
sys.path.insert(0, str(policy))
try:
    import evidence
    import release_gate
finally:
    sys.path.pop(0)
