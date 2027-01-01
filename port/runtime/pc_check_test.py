#!/usr/bin/env python3
"""port/runtime/pc_check_test.py: check-pc.exe and make-report.cmd
(pc_check.py) under Wine, as they are and with faults put in on purpose.

    python3 port/runtime/pc_check_test.py [--windows-library msvcrt|ucrtbase] [--case WORDS]

builds them for each Windows C library and runs them with no display from
folders made here, whose names and files hold words that must not come back.
Start at main for the build and case selection. Suite.run schedules the tests.

CaseRun runs the check for each case in pc_check_cases.py. It checks the exit
status, the required and forbidden lines and the remaining lines of GOOD from
a run without a fault. The text file must be plain and short. It must contain
no user or computer name, address, folder path or word from the test files.
The screen must show the same report. The check must leave no other files
or processes behind.

ReportRun runs make-report.cmd. It checks where the report goes, what it
includes from the build, settings, logs and PC check, and which private
details it leaves out. It also checks what happens when the check is missing
or cannot start.

No sound device of the host is opened (a stand-in library answers,
port/sound/outputs_test_wave.c) and no graphics driver of the host is loaded
(pc_check_stand_ins.c).

It needs what pc_check.py needs, and Wine. No other Wine program should run
beside it. Output: build/port/pc-check/.
"""

import argparse
import concurrent.futures
import getpass
import os
import pathlib
import re
import shutil
import socket
import subprocess
import sys
import threading
import time

sys.dont_write_bytecode = True
sys.path[:0] = [str(pathlib.Path(__file__).resolve().parent), str(pathlib.Path(__file__).resolve().parents[1])]
import pc_check
import report_cases
import test_discs
import test_settings
from pc_check import FLAGS, LIBRARIES, MAKE_REPORT, OUT, PROGRAM, REPORT, REPORT_WHOLE, ROOT, SOURCES
from pc_check_cases import CASES, DECODER, GOOD, HOST_LINES, ONLY_WHEN_ASKED, PAD_LIBRARY
from test_tools import windows_path

# the test's own libraries and programs except the sound's: one source, built with different defines
STAND_INS = "port/runtime/windows/pc_check_stand_ins.c"
PAD_EXPORTS = {"XInputGetState": "_stand_in_state@8", "XInputSetState": "_stand_in_motors@8",
               "XInputGetBatteryInformation": "_stand_in_battery@12",
               "GetRawInputDeviceList": "_stand_in_devices@12", "GetRawInputDeviceInfoA": "_stand_in_device@16"}
GAME_PROGRAM, GAME_STAND_IN = "halo2-port.exe", "port_test_game.exe"
# (the check with a part that maps a file into the graphics memory's second place before its first instruction)
SITS_PROGRAM = "port_test_check.exe"
# (the films' decoder)
DECODER_LIBRARY, DECODER_EXPORTS = "port_test_films.dll", {"avcodec_find_decoder_by_name": "stand_in_decoder"}
CARD_LIBRARY = "port_test_graphics.dll"
CARD_EXPORTS = {"vkCreateInstance": "_stand_in_create@12", "vkEnumeratePhysicalDevices": "_stand_in_list@12",
                "vkGetPhysicalDeviceProperties": "_stand_in_properties@8"}
SOUND_LIBRARY = "port_test_sound_wave.dll"

# These words from the test folders and files must stay out of the report
# and the screen output. The final explanation on the screen may show folder and file names.
FOLDER_WORD, FILE_WORD, BYTES_WORD = "Zyxfolder", "zyxlevel", b"ZYXBYTES"
LETTERS_LOCALE = "C.UTF-8"
# the user's folder for programs' data: under a user's name with letters of its own, as many have
LOCAL = "local J\u00fcrgen \u0418\u0432\u0430\u043d"
CASE_SECONDS = 400

# Size limits for pc-check.txt and the complete report.txt in the long-log case.
MAX_CHECK_BYTES = 8000
# add_wrapped in windows/pc_check.c indents continuations past the label and its two leading spaces.
REPORT_WIDTH = 96
REPORT_LABEL_WIDTH = 17
# windows/report.c keeps up to 96 KB and 384 KB of the long log (FIRST_PART and LAST_PART).
# Allow room for the other logs, settings and PC check too.
MAX_REPORT_BYTES = 700000

# the first of the seven ports the game uses, and how far it lies above the setting that moves them
FIRST_PORT, PORT_STEP = 31000, 1000
# Leave three unused ports between the seven-port ranges of concurrent cases.
PORTS_PER_CASE, PORT_RANGE_SPACING = 7, 10
# The case with base 19000 holds port 20003, so leave its range out of the pool.
FIRST_ALTERNATE_PORT = 20010
# how long the cases that need the game's own ports wait for another program that has them
PORTS_SECONDS = 600


def start_file(build):
    """the start file of a player's folder, for a build's name or None"""
    return pc_check.load("port_link_player_folder", "port/link/player_folder.py").windows_start(build)


def by_batch(changes):
    """whether a batch file starts the case: Wine keeps the host's TEMP and LOCALAPPDATA from its programs"""
    return changes.get("temp") or changes.get("layout") or changes.get("desktop")


def own_address():
    """an address this PC has now; on a PC with no network one that nobody has"""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as one:
        try:
            one.connect(("192.0.2.1", 9))      # (a datagram socket: nothing is sent)
            return one.getsockname()[0]
        except OSError:
            return "192.0.2.1"


def listing(folder):
    return sorted((str(p.relative_to(folder)), p.stat().st_size if p.is_file() else -1) for p in folder.rglob("*"))


def still_running(word):
    """the processes whose command names a folder"""
    found = []
    for entry in pathlib.Path("/proc").glob("[0-9]*/cmdline"):
        try:
            if word.encode() in entry.read_bytes():
                found.append(entry.parent.name)
        except OSError:
            continue
    return found


# ---- the made folders ----

class MadeFolders:
    """the folders of one run: the game's with the check and a stand-in for the game's program (own), a stand-in for the player's
    files (data), the user's folder for programs' data (local) and the one the game keeps its saves in"""

    def __init__(self, folder, changes):
        # (a case started by a batch file has plain names: Wine's batch files read no other letters)
        plain = by_batch(changes)
        self.folder, self.local = folder, folder / LOCAL
        self.own = folder / (FOLDER_WORD if plain else FOLDER_WORD + " \u0418\u0433\u0440\u044b")
        self.data = folder / (FOLDER_WORD + "data" if plain else FOLDER_WORD + " data")
        # a player's saves lie among the user's own data; with a folder drives beside the program, as here in most cases, in that
        self.among_users = changes.get("layout") == "player"
        self.saves = self.local / "halo2-port" if self.among_users else self.own / "drives"
        self.program = self.own / GAME_PROGRAM
        self.film = self.data / "bink" / (FILE_WORD + ".bik")

    def map(self, letter):
        return self.data / "maps" / (FILE_WORD + letter + ".map")

    def image(self):
        """Build a disc image from the player's files and return its path.
        The image builder creates folders from file paths. Add font_table.txt
        so the empty fonts folder appears in the image."""
        image = self.folder / (FILE_WORD + ".iso")
        files = {path.relative_to(self.data).as_posix(): path.read_bytes() for path in self.data.rglob("*") if path.is_file()}
        test_discs.make_image(image, dict(files, **{"maps/fonts/font_table.txt": b"\r\n"}), test_discs.WHOLE_DISC)
        return image

    def make(self, images, changes):
        """Makes the folders and files for one run, removing the old run's folder first.
        Returns the path given to the check for the player's files, or None."""
        shutil.rmtree(self.folder, ignore_errors=True)   # (of a run before it, where the case is run again)
        self.own.mkdir(parents=True)
        self.local.mkdir()
        self.put_saves(changes)
        self.put_programs(images, changes)
        self.put_copy()
        change = changes.get("folder")
        if change in FOLDER_CHANGES:
            FOLDER_CHANGES[change](self)
        for key, name in (("log", "log.txt"), ("window", "window.txt")):
            if key in changes:
                (self.own / name).write_bytes(changes[key].replace("@USER@", getpass.getuser()).replace("\n", "\r\n").encode())
        if "file" in changes:
            settings = changes["file"].replace("@DATA@", windows_path(self.data))
            if "@ADDRESS@" in settings:
                settings = settings.replace("@ADDRESS@", own_address())
            (self.saves / "settings.txt").write_bytes(settings.encode())
        if "file beside" in changes:
            (self.own / "settings.txt").write_bytes(changes["file beside"].encode())
        if change == "read only":
            self.shut(0o555)
        data = changes.get("data", "whole")
        if data == "an image":
            return self.image()
        return {"whole": self.data, "gone": self.folder / (FOLDER_WORD + " gone"), "maps itself": self.data / "maps",
                "a file": self.map("a"), "default.xbe": self.data / "default.xbe", "one further out": self.folder, None: None}[data]

    def shut(self, rights):
        """Set permissions on the game folder and its drives folder if present.
        Use rights as the permission bits for both folders."""
        for folder in (self.own / "drives", self.own):
            if folder.is_dir():
                folder.chmod(rights)

    def put_saves(self, changes):
        if not self.among_users or "last copy" in changes:
            (self.saves / "u").mkdir(parents=True)
            (self.saves / "u" / "kept.bin").write_bytes(BYTES_WORD)
            (self.saves / "u" / "port~saves.room").write_bytes(BYTES_WORD)       # (room the game keeps for a save: save_full_disk.c)
        # Make empty files with the sizes of the game's map copies.
        # The byte counts and drives follow port_map_copies in map_copies.c.
        # The first two copies go on z and the other four on n.
        for i, size in enumerate((0xb400000, 0x20800000, 0x5000000, 0x5000000, 0x11800000, 0x11800000)[:changes.get("copies", 0)]):
            drive = "z" if i < 2 else "n"
            copy = self.saves / drive / ("cache%03d.map" % i)
            copy.parent.mkdir(exist_ok=True)
            copy.touch()
            os.truncate(copy, size)
        if "last copy" in changes:
            place = self.data if changes["last copy"] == "whole" else self.folder / "no copy"
            (self.saves / "data-folder.txt").write_text(windows_path(place) + "\n")

    def put_programs(self, images, changes):
        """the check and the stand-ins, with the build names given to the start file and the game's program"""
        name, start_name = changes.get("build", (None, None))
        (self.own / "play.cmd").write_bytes((start_file(start_name) + "rem %s\n" % FILE_WORD).replace("\n", "\r\n").encode("ascii"))
        names = {GAME_STAND_IN: GAME_PROGRAM, SITS_PROGRAM: PROGRAM if "sits" in changes else None, DECODER_LIBRARY: None}
        for decoder in changes.get("decoder", DECODER):
            shutil.copyfile(next(image for image in images if image.name == DECODER_LIBRARY), self.own / decoder)
        for image in images: # (the check itself comes first)
            if names.get(image.name, image.name):
                shutil.copyfile(image, self.own / names.get(image.name, image.name))
        if "sits" in changes:
            (self.folder / changes["sits"].replace("@USER@", getpass.getuser()).rstrip("*+")).write_bytes(BYTES_WORD * 100)
        with open(self.program, "ab") as f:
            if name:
                # Split the real marker just after "port " at a block boundary in port_build_named.
                block_bytes = 65536
                invalid = b"port build: ?\0"
                before_split = b"port port "  # a false start, then the beginning of the marker
                padding = -(f.tell() + len(invalid) + len(before_split)) % block_bytes
                f.write(invalid + bytes(padding) + before_split + b"build: %s\n" % name.encode())
            f.write(BYTES_WORD)

    def put_copy(self):
        """the player's files"""
        (self.data / "maps" / "fonts").mkdir(parents=True)
        for letter in "abc":
            self.map(letter).write_bytes(BYTES_WORD * 100)
        (self.data / "default.xbe").write_bytes(BYTES_WORD)
        self.film.parent.mkdir()
        self.film.write_bytes(BYTES_WORD)


def cut(path, size):
    path.write_bytes(path.read_bytes()[:size])


def leave_the_check_alone(made):
    shutil.rmtree(made.own / "drives")
    (made.own / "play.cmd").unlink()
    made.program.unlink()


def copy_beside(made):
    """Put the player's files beside the program, where a disc image's files can be copied to, and return their folder."""
    return pathlib.Path(shutil.copytree(made.data, made.own / "game files"))


def rename_the_maps(made):
    for path in (made.data / "maps").glob("*.map"):
        path.rename(path.with_suffix(".bin"))


def leave_half_written_files(made):
    for name in ("port~00000001.old", "u/port~00000002"):
        (made.own / "drives" / name).write_bytes(BYTES_WORD)


# what a case's "folder" does to the made folders ("read only" is not here: that comes after everything is in them)
FOLDER_CHANGES = {
    "alone": leave_the_check_alone,
    "other files": rename_the_maps,
    "empty map": lambda made: made.map("b").write_bytes(b""),
    "shut file": lambda made: made.map("b").chmod(0),
    "no fonts": lambda made: (made.data / "maps" / "fonts").rmdir(),
    "no films": lambda made: made.film.unlink(),
    "no executable": lambda made: (made.data / "default.xbe").unlink(),
    "cut decoder": lambda made: cut(made.own / DECODER[0], 900),
    "shut place": lambda made: made.local.chmod(0o555),
    "no image": lambda made: made.program.unlink(),
    "empty image": lambda made: made.program.write_bytes(b""),
    "half image": lambda made: cut(made.program, 600),
    "names left": leave_half_written_files,
    "image copied": copy_beside,
    "image half copied": lambda made: (copy_beside(made) / "copy-begun.txt").write_bytes(b"an image"),
    "a pad library": lambda made: shutil.copyfile(made.own / PAD_LIBRARY, made.own / "xinput1_4.dll"),
}


# ---- one run of the check ----

def last_port(first):
    """The last of the ports of a case that begin at FIRST."""
    return first + PORTS_PER_CASE - 1


def free_ports_line(first):
    """Return the passing message for the seven ports starting at first."""
    return GOOD["free"] % (first, last_port(first))


def run_environment(folder, card, first_port):
    """the settings of a run: the stand-ins for this host's gamepads, sound and graphics card, and the ports it takes"""
    env = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_", "PORT_", "SOUND_STAND_IN_"))
           and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(WINEDEBUG="-all", LC_ALL=LETTERS_LOCALE, HALO2_PORT_GAMEPAD_LIBRARY=PAD_LIBRARY,
               # (no sound driver of Wine's; and a file beside the program comes before Wine's own library, as on Windows)
               WINEDLLOVERRIDES="winepulse.drv,winealsa.drv,wineoss.drv,winecoreaudio.drv=d;xinput1_4=n,b",
               PULSE_SERVER="unix:/nonexistent/port-pc-check", HALO2_PORT_SOUND_WINDOWS_LIBRARY=SOUND_LIBRARY,
               SOUND_STAND_IN_RECORD=windows_path(folder / "sound.pcm"), PORT_PC_CHECK_GRAPHICS=CARD_LIBRARY, PORT_PC_CHECK_CARD=card)
    if first_port != FIRST_PORT:
        env["PORT_ONLINE_PORT_BASE"] = str(first_port - PORT_STEP)
    return env


def results(text):
    """Return the report's results in order as (label, words) pairs.
    Join lines that belong to the same result. The last pair has the label
    "spared" and the list of by-hand.txt item numbers the reader can skip.
    Its second value is an empty string if the report gives no list."""
    found = []
    for line in text.splitlines():
        m = re.match(r"^  (passed|DID NOT PASS|to know|not checked) +(\S.*)$", line)
        if line.startswith("In short:"):
            break
        if m:
            found.append([m.group(1), m.group(2)])
        elif found and re.match(r"^ {%d}\S" % REPORT_LABEL_WIDTH, line):
            found[-1][1] += " " + line.strip()
    m = re.search(r"^Of the list for you, by-hand\.txt, these have nothing to show on this PC now: ([\d, ]+)\.$", text, re.M)
    return [tuple(r) for r in found] + [("spared", m.group(1) if m else "")]


def write_batch(path, settings, command):
    """Write a Windows batch file that sets the environment and returns the command's exit status."""
    lines = ['@set "%s=%s"' % pair for pair in settings]
    lines.extend(["@" + command, "@exit /b %errorlevel%"])
    path.write_bytes(("\r\n".join(lines) + "\r\n").encode())


class CaseRun:
    """one case of pc_check_cases.py. Runs side by side take ports of their own (first_port), as each tries its seven
    in turn. problems: what was wrong, once run() has come back"""

    def __init__(self, case, out, first_port):
        self.name, self.changes, self.wanted, self.unwanted = case
        self.first_port, self.desktop, self.problems = first_port, self.changes.get("desktop"), []
        self.folder = out / re.sub(r"\W+", "-", self.name)
        self.made = MadeFolders(self.folder, self.changes)
        separate_temp = self.changes.get("temp") == "own"
        self.temporary = self.folder / "temp" if separate_temp else self.folder
        self.report = (self.temporary if separate_temp else self.made.own) / REPORT

    def run(self, images, wine, before_start):
        """Sets up one case, runs the check and records failures in self.problems.
        before_start turns off address randomization on the host. Otherwise Wine
        sometimes occupies the address range reserved for graphics memory."""
        data = self.made.make(images, self.changes)
        before = listing(self.made.own) + listing(self.made.local)
        env, command = self.environment(), self.command(wine, data)
        held = self.hold_port()
        status, self.seconds = self.start(command, env, before_start)
        if held:
            held.close()
        self.made.shut(0o755)
        self.made.local.chmod(0o755)
        self.check_words()
        self.check_lines(status)
        self.check_folder(before)

    def environment(self):
        changes, folder, user = self.changes, self.folder, getpass.getuser()
        env = run_environment(folder, "Test Card (one) 3060", self.first_port)
        env.update(HALO2_PORT_SOUND_MUSIC_LIBRARY=SOUND_LIBRARY, PORT_PC_CHECK_MARK=windows_path(folder / "mark"))
        if "settings" in changes:
            image = windows_path(self.made.program)
            rows = "\n".join(changes["settings"]).replace("@IMAGE@", image.upper() if self.made.own.name.isascii() else image)
            (folder / "settings.txt").write_text(rows + "\n", encoding="utf-8")
            env["PORT_PC_CHECK_REGISTRY"] = windows_path(folder / "settings.txt")
        for key, value in changes.items():
            if key.isupper():
                env[key] = value.replace("@USER@", user).replace("@COMPUTER@", socket.gethostname()).replace(
                    "@FOLDER@", windows_path(folder))
        if "sits" in changes:
            env["PORT_PC_CHECK_SITS"] = windows_path(folder / changes["sits"].replace("@USER@", user))
        if "synced" in changes:
            # (a small drive letter and a slash at the end: the same folder)
            env[changes["synced"]] = windows_path(folder).replace("Z:", "z:") + "\\"
        if "synced elsewhere" in changes:
            # a folder whose name begins as this one's
            (folder / FOLDER_WORD).mkdir()
            env[changes["synced elsewhere"]] = windows_path(folder / FOLDER_WORD)
        if by_batch(changes):
            env["PORT_PC_CHECK_LOCAL"] = windows_path(self.made.local)
        return env

    def command(self, wine, data):
        program, given = windows_path(self.made.own / PROGRAM), ' "%s"' % windows_path(data) if data else ""
        start = self.folder / "start.cmd"
        if self.desktop:
            # a window needs a desktop: one of Wine's own that no display shows. A program started so has no output its starter
            # can read
            start.write_bytes(('@cd /d "%s"\r\n@"%s"%s > screen.txt 2> errors.txt < nul\r\n@echo status %%errorlevel%% > status.txt\r\n'
                               % (windows_path(self.folder), program, given)).encode())
            return [wine, "explorer", "/desktop=port-pc-check-%d-%s,1280x1024,null" % (os.getpid(), self.folder.parent.name), "cmd", "/c",
                    windows_path(start)]
        if by_batch(self.changes):
            self.temporary.mkdir(exist_ok=True)
            # (a batch file of Wine's reads plain letters alone, and hands on what a variable of the host's has)
            places = [("LOCALAPPDATA", "%PORT_PC_CHECK_LOCAL%")]
            if self.changes.get("temp"):
                places.insert(0, ("TEMP", windows_path(self.temporary)))
            write_batch(start, places, '"%s"%s' % (program, given))
            return [wine, "cmd", "/c", windows_path(start)]
        return [wine, str(self.made.own / PROGRAM)] + ([windows_path(data)] if data else [])

    def hold_port(self):
        if "hold port" not in self.changes:
            return None
        held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            held.bind(("127.0.0.1", self.changes["hold port"]))
        except OSError as e:
            self.problems.append("the port to hold: %s" % e.strerror)
        return held

    def start(self, command, env, before_start):
        """the exit status and the seconds; the screen goes to screen.txt"""
        began = time.time()
        # (on a desktop of Wine's the batch file writes the two itself)
        names = ("outside.txt", "outside.txt") if self.desktop else ("screen.txt", "errors.txt")
        with open(self.folder / names[0], "wb") as o, open(self.folder / names[1], "wb") as e:
            try:
                status = subprocess.run(command, cwd=self.folder, env=env, stdin=subprocess.DEVNULL, stdout=o, stderr=e,
                                        timeout=CASE_SECONDS, preexec_fn=before_start).returncode
            except subprocess.TimeoutExpired:
                status = "none in %d s" % CASE_SECONDS
            if self.desktop and status == 0:
                end = self.folder / "status.txt"
                while not (end.is_file() and end.read_text().endswith("\n")) and time.time() - began < CASE_SECONDS:
                    time.sleep(0.1)
                said = re.match(r"status (\d+)", end.read_text() if end.is_file() else "")
                status = int(said.group(1)) if said else "none"
        return status, time.time() - began

    def check_words(self):
        """the text file: plain, short, the screen's own words and nothing of the PC; what the screen says after it"""
        raw = self.report.read_bytes() if self.report.is_file() else b""
        if not raw:
            self.problems.append("no %s" % REPORT)
        self.text = text = raw.decode("latin-1").replace("\r\n", "\n")
        screen = (self.folder / "screen.txt").read_bytes().decode("latin-1").replace("\r\n", "\n")
        if re.search(rb"[^\x20-\x7e]", raw.replace(b"\r\n", b"")):
            self.problems.append("the text file is not plain letters with Windows's line ends")
        if len(raw) > MAX_CHECK_BYTES or any(len(line) > REPORT_WIDTH for line in text.splitlines()):
            self.problems.append("the text file is long: %d bytes, longest line %d" % (
                len(raw), max(map(len, text.splitlines()), default=0)))
        if not screen.startswith(text):
            self.problems.append("the screen and the text file differ")
        # what the program itself says of the copy: at the end of the window alone, with the folders' names whole
        screen, _, aloud = screen.partition("What is wrong with your game's files (this part is not in pc-check.txt):\n")
        wanted = [words.replace("@DATA@", windows_path(self.made.data)) for words in self.changes.get("aloud", ())]
        if bool(aloud) != bool(wanted) or not all(words in " ".join(aloud.split()) for words in wanted) or \
                any(len(line) > REPORT_WIDTH for line in aloud.splitlines() if FOLDER_WORD not in line and FILE_WORD not in line):
            self.problems.append("the words on the copy at the window's end: %r" % aloud)
        # what to do next, where the game's program is
        if ("double-click halo2-port.exe" in screen) != self.made.program.is_file():
            self.problems.append("what to do next is not said, or said with no program there")
        self.check_private("text file", text)
        self.check_private("screen", screen)

    def check_private(self, source, words):
        private = {"the user's name": getpass.getuser(), "the computer's name": socket.gethostname(), "a made folder's name": FOLDER_WORD,
                   "a made file's name": FILE_WORD, "a made file's bytes": BYTES_WORD.decode(), "the Wine user's folder": "users"}
        for what, word in private.items():
            if word.lower() in words.lower():
                self.problems.append("the %s holds %s" % (source, what))
        if re.search(r"\d+\.\d+\.\d+\.\d+|\\|\b[A-Za-z]:/|/home|/tmp", words):
            self.problems.append("the %s holds an address or a folder" % source)

    def check_lines(self, status):
        """the case's own lines, those of a run without a fault, the counts and the exit status"""
        found = results(self.text)
        failed = [w for label, w in found if label == "DID NOT PASS"]
        # Item 17 asks about using more than one display. The number of displays
        # depends on the host. If the report lists just one, it adds item 17
        # to the list of checks the player can skip.
        single = sum(1 for label, w in found if label == "to know" and re.match(r"Display \d+:", w)) == 1
        for want in self.wanted:
            m = re.match(r"^(to know|not checked|passed|spared):(.*)$", want)
            label, words = (m.group(1), m.group(2)) if m else ("DID NOT PASS", want)
            if label == "spared" and single:
                words = ", ".join(str(n) for n in sorted([17] + [int(n) for n in words.split(",") if n.strip()]))
            if not any(l == label and (words == w if label == "spared" else words in w) for l, w in found):
                self.problems.append("no line \"%s: %s\"" % (label, words))
        for key, words in GOOD.items():
            if key == "free":
                words = free_ports_line(self.first_port)
            there = any(words in w and label == "passed" for label, w in found)
            slow = key == "files" and any("200 small files were written, but" in w for _, w in found)
            expected = key not in self.unwanted
            if there != expected and not slow:
                self.problems.append(("a line that should not come: %s" if there else "no line \"passed: %s\"") % words)
        for words in ONLY_WHEN_ASKED:
            if any(w.startswith(words) for _, w in found) and not any(words in want for want in self.wanted):
                self.problems.append("a line that should not come: %s" % words)
        others = [w for w in failed if not any(want in w for want in self.wanted) and not w.startswith(HOST_LINES)]
        if others:
            self.problems.append("failed too: " + " | ".join(others))
        count = re.search(r"^In short: (\d+) passed, (\d+) did not pass, (\d+) to know, (\d+) not checked\.$", self.text, re.M)
        labels = ("passed", "DID NOT PASS", "to know", "not checked")
        if not count or [int(n) for n in count.groups()] != [sum(1 for l, _ in found if l == label) for label in labels]:
            self.problems.append("the counts are not the lines'")
        if status != (1 if failed else 0):
            self.problems.append("exit status %s with %d failed" % (status, len(failed)))

    def check_folder(self, before):
        """Checks that the program and local data folders keep the same entries
        and file sizes apart from the report, and that a folder for the saves
        that the check had to make ("not there") is gone again. Also checks for
        processes whose command lines still name the case folder."""
        after = [f for f in listing(self.made.own) if f[0] != REPORT] + listing(self.made.local)
        if after != before:
            self.problems.append("the folder is not as it was: %s" % sorted(set(after) ^ set(before)))
        if (self.folder / "not there").exists():
            self.problems.append("the folder that the check made for the saves is still there")
        # (with what ends a folder's name, since one case's may begin as another's)
        left = still_running(str(self.folder) + "/") or still_running(windows_path(self.folder) + "\\")
        if left:
            self.problems.append("still running: %s" % ", ".join(left))


# ---- make-report.cmd ----

# the player's settings file for its runs, and what the file to send must say of it
REPORT_SETTINGS = [
    ("HALO2_PORT_DRIVE_D = \"@DATA@\"", None), ("HALO2_PORT_LOG_MB = 20", "HALO2_PORT_LOG_MB = 20 (settings.txt)"),
    ("HALO2_PORT_GAMEPAD_MAP_FILE = @HOME@\\pads of @USER@.txt", "HALO2_PORT_GAMEPAD_MAP_FILE = (a file) (settings.txt)"),
    ("HALO2_PORT_VULKAN_DEVICE = Card of @USER@", "HALO2_PORT_VULKAN_DEVICE = (a text, left out here) (settings.txt)"),
    ("PORT_ONLINE_ADDRESS = 192.0.2.7", "PORT_ONLINE_ADDRESS = (an address) (settings.txt)"),
    ("HALO2_PORT_GAMEPADS = 0", "HALO2_PORT_GAMEPADS = 0 (settings.txt)")]
# (what the test itself sets)
REPORT_OWN_SETTINGS = ("HALO2_PORT_SOUND_WINDOWS_LIBRARY", "HALO2_PORT_GAMEPAD_LIBRARY", "PORT_ONLINE_PORT_BASE")
# what is changed in the folder: nothing; it may not be written in; the check is not there; Windows does not run it, for want
# of a library; a log that is far too long
REPORT_RUNS = ("as it is", "read only", "no check", "a check without its library", "a long log")
# the names of the builds of the program and of play.cmd in them, and what the file says of them
REPORT_BUILDS = {"as it is": (("test build 5", "test build 5"), "The build's name: test build 5"),
                 "a long log": (("test build 4", "test build 5"), "NOT OF ONE BUILD: the program is test build 4, play.cmd is test build 5")}


class ReportRun:
    """Runs make-report.cmd for a simulated player and checks the report.
    The argument how selects a case from REPORT_RUNS. After run() returns,
    problems lists the failures. In the "read only" case the program's folder
    is also the player's home. The report must call it the port's folder
    (report_cases.lines)."""

    def __init__(self, how, out, first_port):
        self.how, self.first_port, self.problems = how, first_port, []
        self.name = "make-report.cmd, " + how
        self.folder = out / re.sub(r"\W+", "-", "report " + how)
        self.builds, self.named = REPORT_BUILDS.get(how, ((None, None), "The build's name: none"))
        self.changes = {"temp": True, "build": self.builds}
        self.made, self.temporary = MadeFolders(self.folder, self.changes), self.folder / "temp"
        own = windows_path(self.made.own)
        self.home = own if how == "read only" else "C:\\users\\" + report_cases.USER
        self.places = {"own": own, "saves": windows_path(self.made.saves), "copy": windows_path(self.made.data), "home": self.home}

    def run(self, images, wine, before_start):
        self.made.make(images, self.changes)
        of_the_game = report_cases.put_game(self.made.data)
        self.put_texts()
        pc_check.put_report_files(self.made.own)
        if self.how == "no check":
            (self.made.own / PROGRAM).unlink()
        if self.how == "a check without its library":
            program = self.made.own / PROGRAM
            program.write_bytes(re.sub(rb"(?i)winmm\.dll\0", b"nowmm.dll\0", program.read_bytes()))
        if self.how == "read only":
            self.made.own.chmod(0o555)
        self.temporary.mkdir()
        env = run_environment(self.folder, "Card of " + report_cases.USER, self.first_port)
        env["PORT_PC_CHECK_NAME"] = report_cases.PERSON
        began = time.time()
        p = subprocess.run([wine, "cmd", "/c", windows_path(self.start_file())], cwd=self.folder, env=env, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=CASE_SECONDS, preexec_fn=before_start)
        self.seconds = time.time() - began
        self.made.own.chmod(0o755)
        self.check(p.returncode, p.stdout.decode("latin-1"), of_the_game)

    def put_texts(self):
        """the logs of the last two games, the window's words and the settings"""
        own = self.made.own
        log = report_cases.COPY_LINE + self.places["copy"] + "\n"
        if self.how == "a long log":
            log += "".join("a line of the beginning, %d of %s\n" % (i, report_cases.USER) for i in range(40000))
        lines = [line for line, _ in report_cases.lines(True, self.places)]
        (own / "log.txt").write_bytes((log + "\n".join(lines)).replace("\n", "\r\n").encode())
        # the game before in the letters of an older Windows
        drive, share = map(report_cases.root_lines, report_cases.ROOTS)
        (own / "log-before.txt").write_bytes((drive + "written by %s.\r\n" % report_cases.PERSON).encode("cp1252"))
        (own / "window.txt").write_bytes((share + "open: 640 x 480 on %s, %s\\x\r\n" % (report_cases.PC, self.home)).encode())
        settings = "\r\n".join(line for line, _ in REPORT_SETTINGS)
        for word, value in (("@DATA@", self.places["copy"]), ("@HOME@", self.home), ("@USER@", report_cases.USER)):
            settings = settings.replace(word, value)
        (self.made.saves / "settings.txt").write_bytes(settings.encode())

    def start_file(self):
        # Wine sets these from the host, so a batch file gives them the made-up person's
        pairs = (("TEMP", windows_path(self.temporary)), ("USERNAME", report_cases.USER), ("USERPROFILE", self.home),
                 ("USERDOMAIN", report_cases.PC), ("COMPUTERNAME", report_cases.PC))
        start = self.folder / "start.cmd"
        write_batch(start, pairs, 'call "%s"' % windows_path(self.made.own / MAKE_REPORT))
        return start

    def check(self, status, screen, of_the_game):
        path = (self.temporary if self.how == "read only" else self.made.own) / REPORT_WHOLE
        lacks = {"no check": "check-pc.exe is not beside this file", "a check without its library": "The file was not made."}.get(self.how)
        if lacks:
            if status != 1 or lacks not in screen or path.exists():
                self.problems.append("%s: status %d, %r" % (self.how, status, screen[-300:]))
            return
        if not path.is_file():
            self.problems.append("no %s (status %d, %r)" % (REPORT_WHOLE, status, screen[-600:]))
            return
        raw = path.read_bytes()
        text = raw.decode("utf-8", "replace").replace("\r\n", "\n")
        self.problems += report_cases.problems(text, True, self.places, [
            getpass.getuser(), socket.gethostname(), FOLDER_WORD, FILE_WORD, BYTES_WORD.decode()] + of_the_game)
        if status:
            self.problems.append("exit status %d" % status)
        if raw.count(b"\n") != raw.count(b"\r\n") or "\ufffd" in text:
            self.problems.append("the file is not UTF-8 with Windows's line ends")
        for word in ("That is the file to send.", "in your temporary folder" if self.how == "read only" else "beside this program"):
            if word not in screen:
                self.problems.append("the screen does not say %r" % word)
        if (self.made.own / REPORT).exists():
            self.problems.append("%s was written too" % REPORT)
        self.check_parts(text)
        if self.how == "a long log" and (
                len(raw) > MAX_REPORT_BYTES or not re.search(r"^\(\d+ KB of this file are left out here\)$", text, re.M) or
                "a line of the beginning, 0 of (user)" not in text):
            self.problems.append("a long log is not cut as it should be: %d bytes" % len(raw))

    def check_parts(self, text):
        """each part of the file by its title"""
        build, settings, window, before, check = (report_cases.section(text, title) or "" for title in (
            "The build", "Settings", "What the last game's window said", "The game before it", "The check of this PC"))
        rows = [row for row in settings.splitlines() if row and not row.startswith(REPORT_OWN_SETTINGS)]
        if sorted(rows) != sorted(want for _, want in REPORT_SETTINGS if want):
            self.problems.append("the settings: %r" % settings)
        program = self.made.program
        total = subprocess.run(["cksum"], stdin=open(program, "rb"), capture_output=True, text=True).stdout.split()[0]
        line = "The game's program: %s, %d bytes, checksum %s (cksum)" % (GAME_PROGRAM, program.stat().st_size, total)
        if not all(words in build for words in ("Source: ", line, self.named + "\n")):
            self.problems.append("the build: %r" % build)
        for title, words in (("The game before it", before), ("What the last game's window said", window)):
            if report_cases.COPY_LINE + report_cases.FOLDER + "\n" + report_cases.FOLDER + "\n" not in words:
                self.problems.append("a drive or share in " + title)
        label = "(the port's folder)" if self.home == self.places["own"] else "(home)"
        if "open: 640 x 480 on (this PC), %s\\" % label not in window:
            self.problems.append("the window's words: %r" % window)
        if "written by (user) (user) (user)-(a word left out)." not in before:
            self.problems.append("the log in older letters: %r" % before)
        if "What check-pc.exe found on this PC" not in check or "In short: " not in check:
            self.problems.append("the check's text is not whole")


# ---- the checks of the texts, which run nothing ----

def own_text():
    """the check's own sources, one after another"""
    return "\n".join((ROOT / source).read_text() for source in SOURCES)


def text_problems():
    """what is wrong with by-hand.txt and the check's failing lines"""
    items = pc_check.by_hand_items()
    found = []
    if len(items) < 20 or any(len(text) < 40 for _, _, text in items) or not pc_check.by_hand_text().isascii():
        found.append("by-hand.txt: the README's list reads as %d items" % len(items))
    source = own_text()
    if '"those of %s in the source' % pc_check.README not in source:
        found.append("pc-check.txt names another page than %s for its numbers" % pc_check.README)
    failing = re.findall(r'result\(FAILED,\s*((?:"(?:[^"\\\n]|\\.)*"\s*)+)', source)
    texts = ["".join(re.findall(r'"((?:[^"\\]|\\.)*)"', text)) for text in failing]
    if len(texts) < 60:
        found.append("only %d failing lines were found" % len(texts))
    return found + report_cases.without_a_step(texts) + report_cases.same_texts(
        (ROOT / "port/runtime/windows/report.h").read_text(), (ROOT / "port/runtime/linux/check-pc.sh").read_text())


# ---- the whole test ----

def ports_free(first):
    """whether no program of this host holds one of the seven ports a run takes, from first on"""
    try:
        for port in range(first, first + PORTS_PER_CASE):
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as one:
                one.bind(("0.0.0.0", port))
    except OSError:
        return False
    return True


def claim_ports(first):
    """Returns a socket that marks seven ports starting at first as claimed by this test.
    Copies that choose alternate ports use the same Unix socket name for the same
    range. Keep the socket open until the test ends. Return None if the name
    cannot be claimed. The UDP ports themselves still need a separate check."""
    claim = socket.socket(socket.AF_UNIX)
    try:
        claim.bind("\0port-pc-check-test-%d" % first)
    except OSError:
        claim.close()
        return None
    return claim


def wait_for_ports(end):
    """waits until no other game or test on this host holds the game's own ports: a run that needs them would tell of that one,
    not of its case. Returns True when the ports are free. Returns False if they are still busy after END."""
    if not ports_free(FIRST_PORT) and time.time() < end:
        print("waiting, %.0f seconds at most: another program on this PC has the game's own ports, %d to %d" % (
            end - time.time(), FIRST_PORT, last_port(FIRST_PORT)), flush=True)
    while not ports_free(FIRST_PORT):
        if time.time() > end:
            return False
        time.sleep(0.5)
    return True


def has_details(image, build_name, purpose):
    """Whether a program carries what Windows shows of it under Properties, Details: the build's name and what the
    program is for (port/link/version_resource.py). Prints what is missing."""
    data = image.read_bytes()
    missing = [text for text in ("VS_VERSION_INFO", build_name, purpose) if text.encode("utf-16-le") not in data]
    if missing:
        print("  FAIL %s has no details that say: %s" % (image.name, ", ".join(missing)))
    return not missing


def build(library, windows_dlls):
    """Builds the check and its stand-ins for one Windows C library, clearing its output folder first.
    Returns the builder and the images, with the check first."""
    out = OUT / library
    if out.exists():
        for folder, _, _ in os.walk(out):
            os.chmod(folder, 0o755)                     # (a run that was cut off leaves its locked ones so)
        shutil.rmtree(out)
    sound = pc_check.load("port_sound_test_build", "port/sound/test_build.py")
    builder = pc_check.Builder(library, out, windows_dlls, build_name="test build 12")
    image = builder.program()
    if not has_details(image, "test build 12", pc_check.PURPOSE):
        raise RuntimeError("%s was built without its details" % image.name)
    sound_flags = ["-Iport/runtime/windows", "-fms-extensions"]
    # (the sound's table of names has the music decoder's one call too)
    wave = builder.compile("port/sound/outputs_test_wave.c", sound_flags, "stand_in_wave")
    music = builder.compile("port/sound/music_test_windows.c", sound_flags, "stand_in_music")
    card, pad, game, sits = (builder.compile(STAND_INS, FLAGS + ["-DPORT_PC_CHECK_" + define], name) for define, name in (
        ("STAND_IN", "stand_in_card"), ("PAD", "stand_in_pad"), ("GAME", "stand_in_game"), ("SITS", "stand_in_sits")))
    shared = builder.host_layer + ([out / "compat_msvc_runtime.obj"] if library == "ucrtbase" else [])
    # (the programs first: a library's import lists take the programs' place)
    images = [image, builder.link(SITS_PROGRAM, builder.objects + [sits]),
              builder.link(GAME_STAND_IN, [game] + builder.runtime_objects),
              builder.stand_in(PAD_LIBRARY, PAD_EXPORTS, [pad] + shared),
              builder.stand_in(sound.WINDOWS_STAND_IN, sound.WINDOWS_STAND_IN_EXPORTS, [wave, music] + shared),
              builder.stand_in(CARD_LIBRARY, CARD_EXPORTS, [card]), builder.stand_in(DECODER_LIBRARY, DECODER_EXPORTS, [card])]
    (out / "build.log").write_text("\n".join(builder.log))
    return builder, images


class Suite:
    """every run of the chosen cases, side by side"""

    def __init__(self, built, wine, jobs):
        self.built, self.wine, self.jobs = built, wine, jobs
        self.free = iter(range(FIRST_ALTERNATE_PORT, FIRST_PORT, PORT_RANGE_SPACING))
        self.taking, self.claims = threading.Lock(), []
        self.began, self.unchecked = time.time(), []

    def own_ports(self):
        with self.taking:
            for first in self.free:
                claim = claim_ports(first)
                if claim:
                    self.claims.append(claim)
                    if ports_free(first):
                        return first
        raise RuntimeError("no seven free ports on this PC")

    def one(self, kind, library, case, first_port):
        """Runs a case up to four times and returns the last attempt.
        On a busy PC Wine can take longer to start a program than the check allows.
        Retry when a recorded problem contains "did not come back". A program
        that consistently fails to return still fails on the last attempt."""
        builder, images = self.built[library]
        for _ in range(4):
            run = kind(case, OUT / library, first_port)
            run.library = library
            run.run(images, self.wine, builder.runtime_tests.no_randomization)
            if not any("did not come back" in problem for problem in run.problems):
                break
        return run

    def one_with_own_ports(self, kind, library, case):
        return self.one(kind, library, case, self.own_ports())

    def one_with_the_games_ports(self, library, case):
        """Run a case on the game's own ports and return the result.
        A game that starts during the test can take the same ports.
        Allow up to four attempts to resolve a port conflict. Within each
        attempt, one() can run the case up to four times if a program
        fails to return.
        If no run settles the question and we see the ports in use, record
        the case in self.unchecked and return None. Otherwise keep the
        last failure as a failure of the check itself."""
        # When the game can switch ranges, the check gives advice. The only
        # problem recorded may be the missing pass for the original range.
        free = free_ports_line(FIRST_PORT)
        run, taken = None, False
        for _ in range(4):
            taken = taken or not ports_free(FIRST_PORT)
            # (one time for all of these cases together)
            if not wait_for_ports(self.began + PORTS_SECONDS):
                break
            run = self.one(CaseRun, library, case, FIRST_PORT)
            if not any("ports the game uses" in problem or "ports the game takes first" in problem or free in problem
                       for problem in run.problems):
                return run
            taken = taken or not ports_free(FIRST_PORT)
        if run and not taken:
            return run          # the checks before waiting and after each run found the ports free, so keep the failure
        self.unchecked.append("%s, %s" % (library, case[0]))
        return None

    def run(self, cases, reports):
        """the runs that were made. The run with no fault and the cases that hold a port run one after another.
        The other runs each have seven ports of their own, so they go on beside these"""
        alone = [case for case in cases if "hold port" in case[1] or not case[1]]
        rest = [(CaseRun, case) for case in cases if case not in alone] + [(ReportRun, how) for how in reports]
        with concurrent.futures.ThreadPoolExecutor(1) as chain, concurrent.futures.ThreadPoolExecutor(self.jobs) as pool:
            waited = [chain.submit(self.one_with_the_games_ports, library, case) for case in alone for library in self.built]
            waited += [pool.submit(self.one_with_own_ports, kind, library, case) for kind, case in rest for library in self.built]
            return [run for run in (one.result() for one in waited) if run]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--windows-library", choices=LIBRARIES, help="only this C library (default: both)")
    ap.add_argument("--case", action="append", help="only the cases with these words in their name (report for make-report.cmd). "
                                                    "May be given several times")
    ap.add_argument("--jobs", type=int, default=8, help="the runs at a time (default 8)")
    ap.add_argument("--windows-dlls", help="as pc_check.py's")
    args = ap.parse_args()
    test_settings.own(ROOT / "build" / "port" / "pc-check-root", rootless=(PROGRAM,))
    libraries = [args.windows_library] if args.windows_library else list(LIBRARIES)
    problems = text_problems()
    for problem in problems:
        print("the texts: " + problem)
    try:
        with concurrent.futures.ThreadPoolExecutor(len(libraries)) as pool:
            built = dict(zip(libraries, pool.map(lambda library: build(library, args.windows_dlls), libraries)))
    except RuntimeError as e:
        print("pc_check_test.py: %s" % e, file=sys.stderr)
        return 1
    wine, why_not = built[libraries[0]][0].probe.wine_ready()
    if not wine:
        print("built for %s, not run: %s" % (" and ".join(libraries), why_not))
        return 1 if problems else 3
    suite = Suite(built, wine, args.jobs)
    ran = suite.run([case for case in CASES if not args.case or any(words in case[0] for words in args.case)],
                    REPORT_RUNS if not args.case or "report" in args.case else ())
    for run in ran:
        print("%s, %s: %s (%.0f s)" % (run.library, run.name, "FAILS" if run.problems else "passes", run.seconds))
        for problem in run.problems:
            print("    " + problem)
    for name in suite.unchecked:
        print("%s: NOT CHECKED: another program on this PC, a game most likely, has the game's own ports, %d to %d. End it, and "
              "start this case again (--case)" % (name, FIRST_PORT, last_port(FIRST_PORT)))
    good, total = sum(1 for run in ran if not run.problems), len(ran) + len(suite.unchecked)
    print("%d of %d runs pass, %d not checked, %d cases with %s (load %.0f)" % (
        good, total, len(suite.unchecked), total // len(libraries), " and ".join(libraries), os.getloadavg()[0]))
    return 1 if problems or good != total else 0


if __name__ == "__main__":
    sys.exit(main())
