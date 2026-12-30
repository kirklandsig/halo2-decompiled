# Tests startup.c, which loads the physics library's start-up values from the player's executable.
# measure(binary, out) makes up executables, good and damaged, and starts the program of startup_test.cpp for each case.
# It returns the count of checks passed and a line on the last case, or raises RuntimeError at the first failure.
# The last case reads the player's own executable and runs only if HALO2_PORT_XBE names one.
import os
from pathlib import Path
import resource
import struct
import subprocess
import sys
import tempfile

sys.path.append(str(Path(__file__).resolve().parents[1]))
import test_discs  # noqa: E402  (port/test_discs.py)
import test_settings  # noqa: E402  (port/test_settings.py)

FILE_SIZE = 4861952
BASE = 0x10000
TABLE = 0x180
TEXT = 0x47f101  # made-up address and length; the fixture copies nothing from an executable
TEXT_LENGTH = 40
POINTER = 0x46fbf0
MESSAGE = b"Physics library start-up values were not found. Set HALO2_PORT_XBE.\n"
# what port_startup_values_missing() answers: no such file; it does not open; not one the loader can read
MISSING, CLOSED, UNREADABLE = "1", "2", "3"
# where the header of the file has what read_table in startup.c reads, by its names there
HEADERS, IMAGE, IMAGE_HEADER, COUNT, ADDRESS = 0x108, 0x10c, 0x110, 0x11c, 0x120
BASE_PLACE = 0x104
# where a row of the file's section table has what a row of SECTIONS lists: the columns of section_field
VA, MEMORY, RAW, STORED = 4, 8, 12, 16
ROW_BYTES = 56
# A row for each section: its address, its size in memory, its place in the file and its size there.
# They hold the pointer to the text, the text, the value at 0x445470 and the five values from 0x415440 on.
# Virtual and file order deliberately differ. The text ends at the stored boundary.
SECTIONS = (
    (POINTER - 4, 16, 0x800, 16),
    (TEXT - 5, TEXT_LENGTH + 6, 0xa80, TEXT_LENGTH + 6),
    (0x44546d, 20, 0x950, 20),
    (0x415438, 0x100, 0x1200, 0x100),
)
# where the file has the pointer to the text, and the text
POINTER_PLACE = SECTIONS[0][2] + 4
TEXT_PLACE = SECTIONS[1][2] + 5


def section_field(row, column):
    return TABLE + row * ROW_BYTES + column


def make_fixture(path, *, words=(), size=FILE_SIZE, magic=b"XBEH", terminate=True):
    data = bytearray(0x1400)
    data[:4] = magic
    for offset, value in ((BASE_PLACE, BASE), (HEADERS, 0x400), (IMAGE, 0x490000),
                          (IMAGE_HEADER, 0x178), (COUNT, len(SECTIONS)), (ADDRESS, BASE + TABLE)):
        struct.pack_into("<I", data, offset, value)
    for index, (address, memory, offset, stored) in enumerate(SECTIONS):
        struct.pack_into("<5I", data, section_field(index, 0), 0, address, memory, offset, stored)
        data[offset:offset + stored] = bytes(1 + (address + i) % 233 for i in range(stored))
    struct.pack_into("<I", data, POINTER_PLACE, TEXT)
    if terminate:
        data[TEXT_PLACE + TEXT_LENGTH] = 0
    for offset, value in words:
        struct.pack_into("<I", data, offset, value)
    with path.open("wb") as stream:
        stream.write(data)
        stream.truncate(size)


def no_core():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def measure(binary, out):
    count = 0
    clean = test_settings.fresh()  # no case gets a setting of the caller's it is not given

    def run(label, mode, env):
        nonlocal count
        proc = subprocess.run([binary, mode], env=env, stdout=subprocess.DEVNULL,
                              stderr=subprocess.PIPE, timeout=15, preexec_fn=no_core)
        if proc.returncode or proc.stderr != (MESSAGE if mode.isdigit() else b""):
            raise RuntimeError(f"Start-up test failed ({label})")
        count += 1

    with tempfile.TemporaryDirectory(dir=out) as temp:
        folder = Path(temp)
        drive = folder / "drive"
        drive.mkdir()
        default = drive / "default.xbe"
        selected = folder / "selected.xbe"
        missing = folder / "absent"
        make_fixture(default)
        make_fixture(selected)
        env = dict(clean, HALO2_PORT_DRIVE_D=str(drive), PORT_SYNTHETIC_STARTUP="1")
        run("disc root", "valid", env)
        # a copy whose names have capital letters, on a file system that tells them apart
        default.rename(drive / "DEFAULT.XBE")
        run("disc root, capital letters", "valid", env)
        (drive / "DEFAULT.XBE").rename(drive / "default.xbe.part")
        run("disc root, another name", MISSING, env)
        (drive / "default.xbe.part").rename(default)
        # the same file in the image of a disc, with another file behind it, and an image without it
        disc, others = folder / "disc.iso", test_discs.taken(test_discs.game_files())
        del others["default.xbe"]
        for label, answer, name in (("disc image", "valid", "default.xbe"), ("disc image, capital letters", "valid", "DEFAULT.XBE"),
                                    ("disc image without it", MISSING, "other.xbe")):
            test_discs.make_image(disc, dict(others, **{name: default}), test_discs.WHOLE_DISC)
            run(label, answer, dict(env, HALO2_PORT_DRIVE_D=str(disc)))
        run("explicit path beside a disc image", "valid", dict(env, HALO2_PORT_XBE=str(selected), HALO2_PORT_DRIVE_D=str(disc)))
        run("explicit path", "valid", dict(env, HALO2_PORT_XBE=str(selected), HALO2_PORT_DRIVE_D=str(missing)))
        run("missing explicit path takes precedence", MISSING, dict(env, HALO2_PORT_XBE=str(missing)))
        run("empty explicit path takes precedence", MISSING, dict(env, HALO2_PORT_XBE=""))
        run("missing disc root", MISSING, dict(env, HALO2_PORT_DRIVE_D=str(missing)))
        # (port_disc_open refuses a folder, on Linux and on Windows)
        run("directory as executable", CLOSED + UNREADABLE, dict(env, HALO2_PORT_XBE=str(drive)))
        run("no configuration", MISSING, {k:v for k,v in env.items() if k != "HALO2_PORT_DRIVE_D"})
        if os.getuid():  # root may read everything
            selected.chmod(0)
            run("no right to read it", CLOSED, dict(env, HALO2_PORT_XBE=str(selected)))
            selected.chmod(0o644)

        cases = (
            ("signature", dict(magic=b"test")),
            ("short header", dict(size=0x108)),
            ("short file past the last section", dict(size=FILE_SIZE - 1)),
            ("long file", dict(size=FILE_SIZE + 1)),
            ("undersized headers", dict(words=[(HEADERS, 0x100)])),
            ("undersized image header", dict(words=[(IMAGE_HEADER, 0x124)])),
            ("table inside image header", dict(words=[(ADDRESS, BASE + 0x160)])),
            ("table before image base", dict(words=[(ADDRESS, BASE - 4)])),
            ("table crossing header end", dict(words=[(HEADERS, TABLE + len(SECTIONS) * ROW_BYTES - 1)])),
            ("empty section table", dict(words=[(COUNT, 0)])),
            ("section count overflow", dict(words=[(COUNT, 0xffffffff)])),
            ("virtual image overflow", dict(words=[(IMAGE, 0xffffffff)])),
            ("virtual section outside image", dict(words=[(section_field(1, VA), 0xffffff00)])),
            ("raw data in header", dict(words=[(section_field(1, RAW), 0x100)])),
            ("raw data outside file", dict(words=[(section_field(2, RAW), FILE_SIZE - 19)])),
            ("late fixed field crosses raw end", dict(words=[(section_field(2, STORED), 6)])),
            ("late fixed field crosses virtual end", dict(words=[(section_field(2, MEMORY), 6)])),
            ("fixed field outside sections", dict(words=[(section_field(3, VA), 0x416000)])),
            ("pointer crosses section end", dict(words=[(section_field(0, STORED), 7)])),
            ("text address in a gap", dict(words=[(POINTER_PLACE, TEXT - 6)])),
            ("text address at virtual end", dict(words=[(POINTER_PLACE, TEXT + TEXT_LENGTH + 1)])),
            ("ambiguous text address", dict(words=[(COUNT, 5), (section_field(4, VA), TEXT), (section_field(4, MEMORY), 1)])),
            ("overlap inside text span", dict(words=[(COUNT, 5), (section_field(4, VA), TEXT + 16),
                                                     (section_field(4, MEMORY), 1)])),
            ("unterminated text", dict(terminate=False)),
            ("terminator outside stored data", dict(words=[(section_field(1, STORED), TEXT_LENGTH + 5)])),
            ("terminator outside virtual data", dict(words=[(section_field(1, MEMORY), TEXT_LENGTH + 5)])),
        )
        for label, changes in cases:
            make_fixture(selected, **changes)
            run(label, UNREADABLE, dict(env, HALO2_PORT_XBE=str(selected)))

    if "HALO2_PORT_XBE" in os.environ:
        run("player executable", "retail", dict(clean, HALO2_PORT_XBE=os.environ["HALO2_PORT_XBE"]))
        real = "player executable passed"
    else:
        real = "player executable skipped (HALO2_PORT_XBE unset)"
    return count, real
