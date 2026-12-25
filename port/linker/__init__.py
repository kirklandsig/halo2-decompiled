"""The program behind port/link.py: it compiles the game and the port, links them into one program for Linux and for
Windows, runs it, and lists what it lacks. port/link.py has the steps in their order; each step has its module here, and
port/link/README.md ("How the link program is laid out") has the table of them.

The programs in port/link/ that a link asks (inside.py, whole.py, past.py, loops.py, reach.py) and port/probe.py are
imported by their own names."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.extend(str(folder) for folder in (ROOT / "port", ROOT / "port" / "link") if str(folder) not in sys.path)
