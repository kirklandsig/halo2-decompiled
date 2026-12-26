"""The build, link, run and reporting steps of port/link.py, which calls them in order.
The Linux build is the default. The Windows build and test runs are optional.

Add port/ and port/link/ to the module search path so these modules can import helpers such as
inside, whole and past by name."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.extend(str(folder) for folder in (ROOT / "port", ROOT / "port" / "link") if str(folder) not in sys.path)
