"""A start of the Windows program under Wine, in a Wine folder of its own."""

import os
import pathlib
import re
import sys
import time

import pads
from person.reading import Memory, SOUND_WINDOWS, TIME, TIME_TICK
from starts.linux import Run

sys.path.append(str(pathlib.Path(__file__).resolve().parents[2]))
from test_wine_folder import own_prefix  # noqa: E402  (port/test_wine_folder.py; command.py takes it from here)

IMAGE_BASE = 0x400000                   # where the map file has the image


def wine_path(path):
    """A path of this system as a program under Wine sees it."""
    return "Z:" + str(path).replace("/", "\\")


def windows_symbols(image, names):
    """Return {name: address} of NAMES from the image's map file. Stop the script if one is missing.
    A line of the map has the section and offset, the name, the address and the object's file."""
    got = {}
    for line in image.with_suffix(".map").read_text(errors="replace").splitlines():
        part = line.split()
        if len(part) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", part[0]) and re.match(r"^[0-9a-f]{8,16}$", part[2]):
            for name in names:
                if part[1].startswith("?%s@@" % name) or part[1] in (name, "_" + name):
                    got.setdefault(name, int(part[2], 16))
    lacking = [name for name in names if name not in got]
    if lacking:
        sys.exit("port/longrun: the image's map file has no %s" % ", ".join(lacking))
    return got


def below(top):
    """Every process below TOP."""
    children, got, todo = {}, [], [top]
    for name in os.listdir("/proc"):
        if name.isdigit():
            try:
                # (after the program's name in brackets come its state and its parent's number)
                with open("/proc/%s/stat" % name) as f:
                    children.setdefault(int(f.read().rsplit(")", 1)[1].split()[1]), []).append(int(name))
            except (OSError, ValueError, IndexError):
                pass
    while todo:
        for pid in children.get(todo.pop(), ()):
            got.append(pid)
            todo.append(pid)
    return got


def image_at(pid, image):
    """Return the address of the image file's first page in process PID, or None if the process is not the image's own or
    cannot be read. The process's name is compared first, of which the system gives 15 characters. (The batch file's
    interpreter has the file in its memory too for a moment, as it starts the program.)"""
    try:
        with open("/proc/%d/comm" % pid) as f:
            if f.read().strip() != image.name[:15]:
                return None
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                part = line.split(None, 5)
                if len(part) == 6 and part[5].strip() == str(image) and int(part[2], 16) == 0:
                    return int(part[0].split("-")[0], 16)
    except (OSError, ValueError):
        pass
    return None


class UnderWine(Run):
    """A start of the Windows program: on a desktop of its own with no display driver, through a batch file that keeps what the
    program writes and its status. The program ends itself at the time limit (HALO2_PORT_WINDOWS_SECONDS)."""
    usual_end = 0xC000013A - (1 << 32)      # (the system's own status for Ctrl+C, as a batch file writes it)
    killed_end = 137                        # (host/stand_in_card.c's)
    cards = ((8, ""), (3, "6:3f"), (3, "2:3"))      # (as in Run; the speakers: how many, and their mask in hexadecimal)

    def __init__(self, *args):
        super().__init__(*args)
        self.game_process = None        # the number of the process in which the game has begun
        self.prefix = self.args.out / self.case / "prefix"

    def seen_as(self, path):
        return wine_path(path)

    def own_pads(self, env):
        env.update(HALO2_PORT_GAMEPAD_LIBRARY=wine_path(self.args.out / "gamepads.dll"), STAND_IN_PADS=wine_path(self.folder / "pads"))
        return pads.WindowsPads(self.folder / "pads")

    def environment(self):
        """Return the environment of Run.environment, with the paths as the Windows program sees them.
        It adds the case's own Wine folder, the time limit and the stand-in card as the sound library of Windows.
        The call also writes the batch file that starts the program."""
        env = super().environment()
        f = self.folder
        for name in ("HALO2_PORT_ROOT", "HALO2_PORT_DRIVE_D", "HALO2_PORT_XBE", "HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_WINDOW_KEY_SCRIPT",
                     "HALO2_PORT_FRAME_FILE", "STAND_IN_CARD_ASK"):
            if env.get(name):
                env[name] = wine_path(env[name])
        for name in ("HALO2_PORT_WINDOW_DRIVER", "SDL_VIDEODRIVER", "HALO2_PORT_SOUND_PULSE_LIBRARY", "SOUND_STAND_IN_LOST"):
            env.pop(name, None)
        card = wine_path(self.args.out / "card.dll")
        env.update(WINEPREFIX=str(self.prefix), WINEDEBUG="-all", LC_ALL="C", WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d",
                   HALO2_PORT_WINDOWS_SECONDS="%d" % (self.seconds + 30), HALO2_PORT_SOUND_OUTPUT="windows",
                   HALO2_PORT_SOUND_WINDOWS_LIBRARY=card, HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY=card, SOUND_STAND_IN_SPEAKERS="2:3")
        if self.case == "sleep-night":
            env["LD_PRELOAD"] = "%s:%s" % (self.args.out / "clock.so", self.args.out / "clock64.so")
        (f / "start.bat").write_text('@echo off\r\n"%s" > "%s" 2> "%s"\r\necho %%errorlevel%% > "%s"\r\n' % tuple(
            wine_path(p) for p in (self.args.image, f / "game.txt", f / "game-errors.txt", f / "status.txt")))
        return env

    def command(self):
        return ["wine", "explorer", "/desktop=trouble-%s,800x600,null" % self.case, "cmd", "/c", wine_path(self.folder / "start.bat")]

    def lines(self):
        try:
            return (self.folder / "game-errors.txt").read_text(errors="replace").splitlines()
        except OSError:
            return []

    def sign_out(self):
        """Have Windows sign the user out: the stand-in card tells the program as Windows does (host/stand_in_card.c)."""
        self.closed_at = time.monotonic()
        self.ask("sign-out\n")

    def game_pid(self):
        return self.game_process

    def attach(self):
        """Return the memory of the process in which the game has begun, or None. Its number goes into self.game_process.
        (The port's start-up may start the program a second time, for the addresses it needs, and the first one then only
        waits for it.)"""
        mark = b"WINEPREFIX=" + os.fsencode(str(self.prefix))
        for pid in below(os.getpid()):
            at = image_at(pid, self.args.image)
            try:
                with open("/proc/%d/environ" % pid, "rb") as f:
                    ours = at is not None and mark in f.read().split(b"\0")
            except OSError:
                continue
            if not ours:
                continue
            memory = Memory(pid, self.args.symbols, at - IMAGE_BASE, SOUND_WINDOWS)
            if memory.pointed(TIME, TIME_TICK) is not None:
                self.game_process = pid
                return memory
        return None

    def written_status(self):
        """The program's status as the batch file wrote it, or None while there is none."""
        try:
            return int((self.folder / "status.txt").read_text().split()[0])
        except (OSError, ValueError, IndexError):
            return None

    def status(self):
        """Return the program's status from the batch file, or None while there is none yet. Return "no status" if the
        program is gone and the batch file has written nothing ten seconds later.
        The game's own process is looked at and not the wine command, since what Wine started for the program may stay a
        while."""
        written = self.written_status()
        if written is None and self.game_process and image_at(self.game_process, self.args.image) is None:
            for _ in range(40):         # (its end comes before the batch file's next line, on a busy machine by some seconds)
                time.sleep(0.25)
                written = self.written_status()
                if written is not None:
                    return written
            return "no status"
        return written

    def end(self):
        """Have the window closed twice, which ends the game at once, and wait for the end. A game that goes on ends at its own
        time limit."""
        for _ in range(2):
            self.write_close()
            time.sleep(2)
        until = self.began + self.seconds + 90      # (later than the game's own limit, SECONDS + 30: environment())
        while self.status() is None and time.monotonic() < until:
            time.sleep(1)
