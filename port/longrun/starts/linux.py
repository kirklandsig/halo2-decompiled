"""A start of the Linux program, headless, with everything that can be done to it from outside."""

import os
import pathlib
import shutil
import signal
import subprocess
import time

import pads
from person.hands import GaveUp
from person.reading import Game, Memory

CLOCK_NIGHT = 8 * 3600
CACHE = ("z", "n")                      # the drives of the cache, which no case closes
WITH_PADS = ("gamepads", "keys-")       # so begin the names of the cases in which the port finds the gamepads, if any, by itself


class Run:
    """One start of the Linux program. go() does all of it, from begin() to the program's end.
    ARGS are the options (starts/command.py). CASE is the case's name, by which the methods below choose what they do to the
    program. docs/trouble.md, docs/keys.md and docs/evening.md explain the cases. PERSON(game, run) makes the player, and
    STEPS(player) gives the steps it plays. DRIVES is the folder of the game's drives. FOLDER is deleted first and then
    keeps what the run writes. SECONDS is the longest that the run may take."""
    usual_end = -signal.SIGINT          # the program's status when it ends as at Ctrl+C
    killed_end = -signal.SIGKILL        # and when it is gone at once
    # For the case "card": seconds without one, then the speakers of the next. SOUND_STAND_IN_SPEAKERS in
    # port/sound/outputs_test_host.h has their form. "" keeps the speakers as they were.
    cards = ((8, ""), (3, "1,2,3,7,5,6"), (3, "1,2"))

    def __init__(self, args, case, person, steps, folder, drives, seconds):
        self.args, self.case, self.person, self.steps = args, case, person, steps
        self.folder, self.drives, self.seconds = folder, drives, seconds
        self.faults, self.told = [], []     # lines for the report: what was wrong, and what else there is to tell
        self.process = self.closed_at = self.player = self.pads = None
        self.frame = str(folder / "frame.bmp") if args.pictures else None      # where the game writes its newest frame, for --pictures

    def environment(self):
        """The program's environment: the player's files, no display, the scripts it follows and the stand-ins. None of the
        caller's own settings for the port gets through.
        The call also writes the stand-in clock's file for sleep-night, and makes self.pads for the cases with gamepads.
        The run's folder must be there before it (begin)."""
        env = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_", "SDL_", "SOUND_STAND_IN", "STAND_IN_"))
               and k not in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "LD_PRELOAD")}
        f = self.folder
        # (SOUND_STAND_IN_LOST: 20 digits in which the stand-in card keeps the time until which there is no card)
        env.update({
            "LP_NUM_THREADS": env.get("LP_NUM_THREADS", "2"), "HALO2_PORT_ROOT": str(self.drives),
            "HALO2_PORT_DRIVE_D": self.args.data, "HALO2_PORT_XBE": self.args.xbe, "HALO2_PORT_GAMEPAD_SCRIPT": str(f / "pad.txt"),
            "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW": "1", "HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_SCALE": "1",
            "HALO2_PORT_WINDOW_DRIVER": "dummy", "SDL_VIDEODRIVER": "dummy", "HALO2_PORT_WINDOW_KEY_SCRIPT": str(f / "keys.txt"),
            "HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW": "1", "HALO2_PORT_GRAPHICS": self.args.graphics, "HALO2_PORT_DRAW_FRAMES": "4",
            "HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_PULSE_LIBRARY": str(self.args.out / "card.so"),
            "STAND_IN_CARD_ASK": str(f / "card.txt"), "SOUND_STAND_IN_LOST": "0" * 20, "SOUND_STAND_IN_SPEAKERS": "1,2"})
        if self.case == "sleep-night":
            (f / "clock.txt").write_text("0\n")
            env.update(STAND_IN_CLOCK=str(f / "clock.txt"), LD_PRELOAD=str(self.args.out / "clock.so"))
        if self.case.startswith(WITH_PADS):
            for name in ("HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"):
                del env[name]
            self.pads = self.own_pads(env)
        if self.case == "level4":
            env["HALO2_PORT_CAMPAIGN_PLAYERS"] = "4"        # (the game itself lets two play a level)
        if self.frame:
            env["HALO2_PORT_FRAME_FILE"] = self.frame
        return env

    def lines(self):
        try:
            return (self.folder / "stderr.txt").read_text(errors="replace").splitlines()
        except OSError:
            return []

    def close(self):
        """Have the window closed, and note when."""
        self.closed_at = time.monotonic()
        self.write_close()

    def write_close(self):
        """Add the line to the window's key script that closes the window."""
        with open(self.folder / "keys.txt", "a") as f:
            f.write("+0 close\n")

    def ask(self, words):
        """Something asked of the stand-in card (host/stand_in_card.c)."""
        (self.folder / "card.txt.new").write_text(words)
        os.replace(self.folder / "card.txt.new", self.folder / "card.txt")

    def sleep(self, player):
        """The PC asleep: the program stopped for some seconds, or its steady clock a night further on."""
        if self.case == "sleep-stop":
            os.kill(self.game_pid(), signal.SIGSTOP)
            time.sleep(self.args.stopped)
            os.kill(self.game_pid(), signal.SIGCONT)
        else:
            ahead = int((self.folder / "clock.txt").read_text()) + CLOCK_NIGHT
            (self.folder / "clock.new").write_text("%d\n" % ahead)
            os.replace(self.folder / "clock.new", self.folder / "clock.txt")
            time.sleep(0.3)             # (the stand-in clock reads its file at most 20 times a second)
        player.look(self.seconds_since_start())

    def inside(self, path):
        """The path by which this script reaches PATH as the program has it.
        In folder-full a small disk is mounted there that the program alone sees."""
        return "/proc/%d/root%s" % (self.game_pid(), path) if self.case == "folder-full" else str(path)

    def block(self, closed):
        """The saves' folder closed as the case has it, or open again."""
        if self.case == "folder-full":
            self.fill() if closed else os.unlink(self.inside(self.drives / "filler"))
        elif self.case == "folder-closed":
            self.mount(closed)
        else:
            self.mark(closed)

    def mount(self, closed):
        """Each drive but the cache's made read-only for the program alone, by a mount over it, or as it was."""
        words = 'mount --bind "$0" "$0" && mount -o remount,bind,ro "$0"' if closed else 'umount -l "$0"'
        for drive in sorted(self.drives.iterdir()):
            if drive.is_dir() and drive.name not in CACHE:
                subprocess.run(["nsenter", "-t", str(self.game_pid()), "-U", "-m", "--preserve-credentials", "sh", "-c", words,
                                str(drive)], check=True)

    def mark(self, closed):
        """The folders marked against writing, in folder-marked their files too, or the marks taken off."""
        for top, _, files in os.walk(self.drives, topdown=False):
            if pathlib.Path(top).relative_to(self.drives).parts[:1] in [(drive,) for drive in CACHE]:
                continue
            for name in files if self.case == "folder-marked" else ():
                os.chmod(os.path.join(top, name), 0o444 if closed else 0o644)
            if top != str(self.drives):
                os.chmod(top, 0o555 if closed else 0o755)

    def fill(self):
        """The small disk filled to its last byte."""
        with open(self.inside(self.drives / "filler"), "wb", buffering=0) as f:
            try:
                while f.write(b"\0" * 65536):
                    pass
            except OSError:
                pass

    # ---- what the Windows program has its own way for (wine.py)
    def own_pads(self, env):
        """Make this start's gamepads (pads.py) and put into ENV what the program needs to find them."""
        env.update(HALO2_PORT_INPUT_DIR=str(self.folder / "input"), LD_PRELOAD=str(self.args.out / "stand_in_pads.so"))
        return pads.LinuxPads(env["HALO2_PORT_INPUT_DIR"])

    def seen_as(self, path):
        """A path as the program's own calls want it."""
        return str(path)

    def game_pid(self):
        """The game's process, once it is there."""
        return self.process.pid

    def command(self):
        return [str(self.args.image)]

    def attach(self):
        """Return the game's memory, or None while the process is not the program yet.
        In folder-full and folder-closed the process is unshare first and becomes the program after that."""
        if self.args.image.name in os.path.realpath("/proc/%d/exe" % self.process.pid):
            return Memory(self.process.pid, self.args.symbols)
        return None

    def status(self):
        return self.process.poll()

    def end(self):
        """End the program from here: ask it to end, and kill it if it has not ended 30 seconds later."""
        self.process.terminate()
        try:
            self.process.wait(30)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()

    # ---- a start from its beginning to its end, the same for both programs
    def begin(self):
        """Start the program, with no press in its scripts yet.
        The gamepad script names pads 2 to 4 at 100000 seconds, more than a day in. That reserves their ports before the
        keyboard chooses one (port/runtime/docs/gamepad_script.md)."""
        f = self.folder
        shutil.rmtree(f, ignore_errors=True)
        f.mkdir(parents=True)
        self.drives.mkdir(parents=True, exist_ok=True)
        (f / "pad.txt").write_text("".join("100000 pad %d release\n" % pad for pad in (2, 3, 4)))
        (f / "keys.txt").write_text("")
        command = self.command()
        if self.case == "folder-full":
            command = ["unshare", "-rm", "sh", "-c", 'mount -t tmpfs -o size=%s none "$1" && shift && exec "$@"' % self.args.disk, "sh",
                       str(self.drives)] + command
        elif self.case == "folder-closed":
            command = ["unshare", "-rm"] + command      # (mount() needs mounts that are the program's own)
        with open(f / "stdout.txt", "wb") as out, open(f / "stderr.txt", "wb") as err:
            self.process = subprocess.Popen(command, cwd=str(f), env=self.environment(), stdin=subprocess.DEVNULL, stdout=out, stderr=err)
        self.began = time.monotonic()

    def seconds_since_start(self):
        return time.monotonic() - self.began

    def over(self):
        """Whether the program is gone or its time is up: SECONDS since its start, or 80 seconds since the window's close."""
        return self.status() is not None or self.seconds_since_start() > self.seconds or (
            self.closed_at is not None and time.monotonic() - self.closed_at > 80)

    def meet(self):
        """The player, once the game's memory can be read, or None when the program is over before that."""
        while not self.over():
            memory = self.attach() if self.seconds_since_start() > 2 else None
            if memory:
                player = self.person(Game(memory), self)
                player.look(self.seconds_since_start())
                return player
            time.sleep(0.5)
        return None

    def play(self, player):
        """The player's steps, each after a look at the game, to the last one or the program's end."""
        steps = self.steps(player)
        while not self.over():
            player.look(self.seconds_since_start())
            try:
                next(steps)
            except StopIteration:
                return
            except GaveUp as e:
                player.fault("gave up: %s" % e)
                player.measure_at("gave up")
                return
            time.sleep(0.2)

    def go(self):
        """Start the program, play the steps, and end the program if it still runs after them.
        Return (seconds from the window's close to the end, the status). The seconds are 0 if the window was not closed.
        The status is None if the program had to be ended from here. Steps that close the window must wait for the
        program's end themselves, as Player.close_the_window does (person/player.py)."""
        self.begin()
        try:
            self.player = player = self.meet()
            if player:
                self.play(player)
        finally:
            ended, status = time.monotonic(), self.status()
            if status is None:
                self.end()
        if self.player:
            self.player.events.close()
            if self.player.progress.faults:
                self.faults.append("the campaign's rules: %d" % self.player.progress.faults)
        return ended - (self.closed_at or ended), status
