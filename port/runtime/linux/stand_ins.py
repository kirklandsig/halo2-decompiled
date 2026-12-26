"""port/runtime/linux/stand_ins.py: what the tests of the three scripts here
share: where they work, and the stand-ins for programs."""

import pathlib

import test_programs            # port/test_programs.py

ROOT = pathlib.Path(__file__).resolve().parents[3]
SCRIPTS = ROOT / "port" / "runtime" / "linux"
OUT = ROOT / "build" / "port" / "pc-check-linux"
# the first bytes of a 32-bit and of a 64-bit program or library
ELF_32, ELF_64 = (b"\x7fELF" + bytes([kind, 1, 1]) + bytes(11) + bytes([machine, 0]) + bytes(44)
                  for kind, machine in ((1, 3), (2, 62)))


def script(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    test_programs.write_program(path, "#!/bin/sh\n" + text)
