"""What the parts of port/link/first_start_test.py share: the small program that looks for the player's copy, the images
that it has to take, and a place for each case. player_folder_test.py uses it too. The folder they work in is OUT."""

import shutil
import subprocess
import sys
import zlib
from pathlib import Path

import test_programs
import test_settings
from test_discs import FAR, WHOLE_DISC, taken

ROOT, HERE = Path(__file__).resolve().parents[3], Path(__file__).resolve().parent
OUT = ROOT / "build" / "port" / "first-start-test"

# the program's status when it ends for want of a copy (PORT_NO_COPY_STATUS in first_start.c)
NO_COPY = 6

# The player's answers to the desktop's windows, as zenity.sh takes them: the status with which the window's program ends.
YES, NO, CANNOT_OPEN = "0", "1", "255"

# the titles of the two windows (TITLE and FILE_CHOOSER_TITLE in ask_player.c)
QUESTION, CHOOSER = "Halo 2 (native port)", "Your copy of the game: its disc image, or default.xbe in its folder"

# the start of each line on the copying of an image's files (COPY_SPEAKER in first_start.c)
SAID = "port link: disc image: "

IN_PLACE = "port link: the game plays straight from the image of your disc, which has to stay in its place: %s"

NO_IMAGE = "is no image of an Xbox disc"
START_WITH_COPY = "Put the name of your disc image or game folder after the start file's name."

# the port's files behind the first start
SOURCES = ("link/first_start.c", "link/ask_player.c", "link/disc_copy.c", "link/map_file.c", "link/data_folder.c", "link/data_looks.c",
           "link/data_maps.c", "link/data_fonts.c", "link/data_given_up.c", "runtime/disc_image.c", "runtime/disc_files.c")

COPY_BEGUN = "copy-begun.txt"       # beside an image's files until they are all there
COPIED_FROM = "copied-from.txt"     # beside an image's files, once they are all there: which image they are from
COPIED = {"HALO2_PORT_COPY_IMAGE": "1"}     # a start that copies an image's files and does not play from the image


def chosen(path):
    """The answer to the window that asks for a file: the player picks PATH."""
    return "%s %s" % (YES, path)


def image_cases(files):
    """The disc images that a start has to take, to copy them or to play from them: [(name, the files in it, the byte at which
    the game's partition begins, the sectors left empty before its files)]"""
    capitals = {name.upper() if name.count("/") < 2 else name: data for name, data in files.items()}
    without_films = {name: data for name, data in files.items() if not name.startswith("bink/")}
    return [("the game's part", files, 0, 0), ("a whole disc", files, WHOLE_DISC, 0), ("capitals", capitals, 0, 0),
            ("a disc without its films", without_films, 0, 0), ("a whole disc of 7 GB", files, WHOLE_DISC, FAR)]


def listing(folder):
    """{name: bytes} of all files under a folder"""
    return {p.relative_to(folder).as_posix(): p.read_bytes() for p in sorted(folder.rglob("*")) if p.is_file()} \
        if folder.exists() else {}


def image_files(folder):
    """{name: bytes} of the files copied from an image to a folder, without the program's own note there (COPIED_FROM)"""
    return {name: data for name, data in listing(folder).items() if name != COPIED_FROM}


def build(port, checked=False):
    """the Linux program; checked: with the compiler's address and arithmetic checks"""
    image = OUT / ("checked.elf" if checked else "first.elf")
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-g"] if checked else ["-O1"]
    q = subprocess.run(["clang", "--target=i686-linux-gnu", "-std=c99", "-Wall", "-Werror", "-mstackrealign"] + flags +
                       ["-I" + str(ROOT), "-Wl,--wrap=write,--wrap=statvfs64,--wrap=rename,--wrap=fsync,--wrap=clock_gettime",
                        "-Wl,--wrap=port_disc_read",
                        "-o", str(image), str(HERE / "stand_in_game.c")] +
                       [str(port / name) for name in SOURCES],
                       capture_output=True, text=True)
    if q.returncode:
        print("the program does not build:\n" + q.stderr[-3000:])
        sys.exit(2)
    return image


class Place:
    """Run one test case in its own folder. image is the test executable.
    start sets HALO2_PORT_DRIVE_D to setting unless it is None and returns (status, stdout, stderr).
    Its other arguments are more settings. stand_in_game.c explains those that begin with PORT_TEST_. It also marks lines in
    stderr: SAY| for one that the player must see, END| for one said as the program ends.
    copy reads the extracted files. memory reads what is remembered for the next start: a folder's path, or an image's
    and a line that tells the image from another one.
    """

    def __init__(self, name, image):
        self.base = OUT / "cases" / name
        self.base.mkdir(parents=True)
        self.root, self.image = self.base / "saves", image
        self.bin = self.base / "bin"

    def desktop(self, answers, *programs):
        """a desktop with these programs and the player's answers, replacing the previous desktop and its records"""
        shutil.rmtree(self.bin, ignore_errors=True)
        self.bin.mkdir()
        script = (HERE / "zenity.sh").read_text()
        for name in programs or ("zenity",):
            test_programs.write_program(self.bin / name, script)
        (self.bin / "answers").write_text("".join(a + "\n" for a in answers))
        return {"DISPLAY": ":port-test", "PATH": "%s:/usr/bin:/bin" % self.bin}

    def asked(self):
        # zenity.sh writes down each start: its words with | between them, then the byte 0x1f and a line end.
        path = self.bin / "asked"
        return [x.strip("\n") for x in path.read_text().split("\x1f\n")][:-1] if path.exists() else []

    def environment(self, setting, more):
        env = {k: v for k, v in test_settings.fresh(HALO2_PORT_ROOT=str(self.root)).items()
               if k not in ("DISPLAY", "WAYLAND_DISPLAY", "XDG_CURRENT_DESKTOP")}
        env.update({"PATH": "/usr/bin:/bin"}, **more)
        if setting is not None:
            env["HALO2_PORT_DRIVE_D"] = str(setting)
        return env

    def start(self, setting="ask", **more):
        p = subprocess.run([str(self.image)], env=self.environment(setting, more), stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=120, cwd=str(self.base))
        return p.returncode, p.stdout.decode(), p.stderr.decode()

    def start_image(self, **settings):
        """Start with this case's x.iso as the player's choice, and have its files copied."""
        return self.start("ask:%s" % (self.base / "x.iso"), **dict(COPIED, **settings))

    def copy(self):
        return image_files(self.root / "d")

    def killed_at(self, files):
        """Return half the total size of the files to copy, in bytes.
        The test program counts writes of at least 1024 bytes. It stops before
        the first such write that takes the count past this limit."""
        return sum(map(len, taken(files).values())) // 2

    def memory(self):
        path = self.root / "data-folder.txt"
        return path.read_text() if path.exists() else None


class Checks:
    def __init__(self):
        self.count, self.wrong = 0, []

    def __call__(self, name, good, *seen):
        self.count += 1
        if not good:
            self.wrong.append(name)
            print("FAIL %s: %s" % (name, " ".join(str(s)[-900:] for s in seen)))


def ran(got, folder):
    """whether a start went on to the game with its files in this folder, or in this image"""
    return got[0] == 0 and got[1] == "main ran [%s]\n" % folder


def listed(files):
    """what the program lists of drive d: with these files on it (PORT_TEST_LIST)"""
    return {"file %s %d %08x" % (name, len(data), zlib.crc32(data)) for name, data in taken(files).items()}


def ended(got, *words):
    """whether a start ended for want of a copy, with these words"""
    return got[0] == NO_COPY and got[1] == "" and all(w in got[2] for w in words)
