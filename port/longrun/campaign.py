#!/usr/bin/env python3
"""port/longrun/campaign.py: a long campaign session, played by port/play's level driver, with the saved progress held
against what the game's own code says after each step.

    python3 port/longrun/campaign.py [--leave SECONDS] [--kept FILE] [--out FOLDER] [--driver FILE]
        RUN.PY'S WORDS...

starts port/play/run.py with those words (they need --drive) and puts this file between the run and the level driver
(port/play/drive.py, or --driver): the driver plays, this file looks on. It reads the game's record of its last save
(src/game_state_memory.cpp) beside the game's time and writes a line for each thing that touches the progress, with the
word FAULT where the game did not do what its code says:

- a save (0x123e20) keeps the game time it is made at;
- a death, or "go back to the last save" (0x12ba30, 0x123f60), puts the game back to exactly that time, on the same map;
- save and leave (0x1241b0) goes back to the last save first, so that is the time the profile keeps;
- going on (0x1240b0) comes back to the time the profile has, on the same map, and makes a save of its own there;
- a new level (its game time begins again) has no save of the level before. (As its opening scene ends, the game goes
  back to the save made at its first tick: that is told as SET BACK too.)

DIED is told when the player's unit is gone, so a way back that a death made can be told from one that a script made.

--leave: at that second of the run the player saves and leaves, and the game is closed. kept.tsv then says what the
profile must hold; --kept names it to a later run that starts from those saves (run.py --keep-saves, --saves-from).

OUT (default: beside the driver's log) gets progress.tsv. Maps are named by letters, in the order seen.
"""

import importlib.util
import os
import signal
import subprocess
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import evening                                                                                              # noqa: E402

STORE = "g_allocator_storage"               # its first part is the game's s_game_state_globals (include/game_state_memory.h)
STORE_SAVED, STORE_SLOT, STORE_TIME = 0x2, 0x4, 0x2518
NO_UNIT = (None, 0xffffffff, -1)            # the driver's watch of the first player's unit, while there is none
CAMPAIGN, MENU = evening.CAMPAIGN, evening.MENU


class Progress:
    """The rules. look() is given each sample: (seconds, state, map, tick, saved, saved at); it notes what happened."""

    def __init__(self, note):
        self.note, self.last, self.kept, self.counts, self.faults = note, None, None, {}, 0
        self.out = None                     # (map, the save's time) while the game is out of a level
        self.back = None                    # a time that fell, until the next look: (the words, the fault, map, the tick before)

    def tell(self, what, words, fault=None):
        self.counts[what] = self.counts.get(what, 0) + 1
        self.note("%s: %s%s" % (what, words, "; FAULT " + fault if fault else ""))
        self.faults += bool(fault)

    def look(self, seconds, state, where, tick, saved, at):
        was, now = self.last, (seconds, state, where, tick, saved, at)
        if state is None or tick is None or at is None:
            return
        self.last = now
        if was is None:
            return
        # (as a level ends the time falls a moment before the map changes: only a map that stays was set back)
        left = was[3]
        if self.back:
            words, wrong, there, left_at = self.back
            self.back = None
            if state == CAMPAIGN and where != there:
                left = left_at
            else:
                self.tell("SET BACK", words, wrong)
        if state == CAMPAIGN and was[1] != CAMPAIGN and self.out is None:
            self.tell("BEGAN", "map %s at tick %s" % (where, tick))
            return
        if state != CAMPAIGN:
            if was[1] == CAMPAIGN and self.out is None:
                # (the time the profile keeps: 0x1241b0 goes back to the save first; with no save yet it keeps the very place)
                self.out = (was[2], was[5] if was[4] else was[3], bool(was[4]))
                self.tell("LEFT", "map %s at tick %s, its last save at %s" % (was[2], was[3], was[5] if was[4] else "none yet"))
            return
        room = (seconds - was[0]) * 60 + 15         # the ticks that can have passed since the last look, at the most
        if self.out is not None:
            if not tick:
                return                              # (0 until a saved level is read back)
            place, kept, had = self.out
            self.out = None
            wrong = None
            if where == place and kept:
                if tick < kept or tick > kept + room + (0 if had else 90):
                    wrong = "the game went on at %s" % tick
                self.tell("WENT ON", "map %s at tick %s, the profile had %s" % (where, tick, kept), wrong)
            else:
                self.tell("BEGAN", "map %s at tick %s" % (where, tick))
            return
        if where != was[2]:
            self.tell("NEW LEVEL", "map %s at tick %s, the one before was left at %s" % (where, tick, left))
            return
        if tick < was[3]:
            wrong = None
            if not saved:                           # (a level read anew has no save: g_allocator_storage's has_valid_save)
                self.tell("BEGUN AGAIN", "map %s from tick %s to %s, with no save" % (where, was[3], tick))
                return
            if tick < was[5] or tick > was[5] + room:
                wrong = "the save is of tick %s" % was[5]
            self.back = "map %s from tick %s to %s, the save at %s: %d ticks lost" % (
                where, was[3], tick, was[5], was[3] - tick), wrong, where, was[3]
        if at != was[5] or (saved and not was[4]):
            wrong = None
            if at > tick or at < min(was[3], tick) - 1:
                wrong = "the game time was %s to %s" % (was[3], tick)
            self.tell("SAVED", "map %s, the save's time %s, now at tick %s" % (where, at, tick), wrong)


class Leave:
    """Saves and leaves at second AT, then closes the game as the window's close does."""

    def __init__(self, at, send, note):
        self.at, self.send, self.note, self.began, self.out = at, send, note, None, None

    def hold(self, seconds, state, lines, pid):
        """True from AT on; LINES are the driver's presses for the pause screen's last row and the dialog's yes."""
        if not self.at or seconds < self.at:
            return False
        if state == CAMPAIGN:
            if self.began is None or seconds - self.began > 60:
                self.note("LEAVES the campaign" + (" (once more)" if self.began else ""))
                again = ["+0 tap b-button", "+2 tap b-button"] if self.began else []
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + again + list(lines))
                self.began = seconds
        elif self.out is None:
            self.out = seconds
        elif seconds - self.out > 15:           # (the profile is written behind the progress screen)
            self.note("CLOSES the game from the menu")
            os.kill(pid, signal.SIGTERM)
            self.out = seconds + 3600
        return True


class Beside:
    def __init__(self, view):
        self.driver = load(os.environ["HALO2_LONGRUN_DRIVER"])
        words = view.words
        log = words[words.index("--log") + 1]
        folder = os.environ.get("HALO2_LONGRUN_OUT") or os.path.dirname(log)
        os.makedirs(folder, exist_ok=True)
        self.file = open(os.path.join(folder, "progress.tsv"), "a")
        self.script = words[words.index("--script") + 1]
        self.game = self.memory = None
        self.now, self.unit, self.room_at = 0.0, None, -99.0
        self.progress = Progress(self.note)
        self.leave = Leave(float(os.environ.get("HALO2_LONGRUN_LEAVE") or 0), self.send, self.note)
        self.folder = folder
        self.driver.begin(view)

    def note(self, what):
        self.file.write("%.1f\t%s\t%s\n" % (self.now, time.strftime("%H:%M:%S", time.gmtime()), what))
        self.file.flush()

    def send(self, lines):
        """Lines for the followed script, by the driver's own hand, which counts them."""
        beside = getattr(self.driver, "BESIDE", None)
        if beside:
            beside[0].send(lines)

    def sample(self, view):
        self.now = view.seconds
        if self.game is None:
            found = symbols(os.path.join(str(view.folder), "image-run.elf"))
            self.memory = evening.Memory(view.pid, found)
            self.game = evening.Game(self.memory)
            if os.environ.get("HALO2_LONGRUN_KEPT"):
                with open(os.environ["HALO2_LONGRUN_KEPT"]) as f:
                    key, kept = f.read().split()
                self.progress.out = self.game.letters.setdefault(key, "A"), int(kept), True
        self.game.look()
        g, store = self.game, self.memory.at(STORE)
        saved = self.memory.word(store + STORE_SAVED, "<B")
        at = self.memory.word(store + STORE_TIME, "<i")
        if g.state == CAMPAIGN:
            key = g.map_key
        self.progress.look(view.seconds, g.state, g.map, g.tick, saved, at)
        if g.state == CAMPAIGN:
            self.place = key
        elif self.progress.out and getattr(self, "place", None) and self.progress.out != getattr(self, "wrote", None):
            self.wrote = self.progress.out
            with open(os.path.join(self.folder, "kept.tsv"), "w") as f:
                f.write("%s\t%s\n" % (self.place, self.progress.out[1]))
        if view.seconds - self.room_at >= 60:
            self.room_at = view.seconds
            taken, free = evening.room(evening.pieces(view.pid))
            own = evening.process(view.pid)
            self.note("room: %d MB of addresses taken, the largest free piece %d MB, own memory %s MB, %s threads; map %s tick %s" % (
                taken, free, own[0] // 1024 if own[0] != "-" else "-", own[2], g.map, g.tick))
        unit = next((v for k, v in view.reads.items() if k.startswith("unit=")), None) if view.reads else None
        if g.state == CAMPAIGN and unit in NO_UNIT and self.unit not in NO_UNIT and (g.tick or 0) > 60:
            self.note("DIED: map %s at tick %s, %s past the save" % (g.map, g.tick, (g.tick or 0) - (at or 0)))
        self.unit = unit
        if self.leave.hold(view.seconds, g.state, self.driver.QUIT_LINES, view.pid):
            return
        self.driver.sample(view)

    def end(self, view):
        counts = ", ".join("%d %s" % (n, k) for k, n in sorted(self.progress.counts.items()))
        self.note("END %s, %d faults" % (counts, self.progress.faults))
        self.file.close()
        self.driver.end(view)


def symbols(image):
    got = evening.symbols(image)
    for line in subprocess.run(["nm", str(image)], capture_output=True, text=True).stdout.splitlines():
        part = line.split()
        if len(part) == 3 and part[2].startswith("?" + STORE):
            got.setdefault(STORE, int(part[0], 16))
    return got


def load(path):
    spec = importlib.util.spec_from_file_location("longrun_driver", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


BESIDE = []


def begin(view):
    del BESIDE[:]
    BESIDE.append(Beside(view))


def sample(view):
    BESIDE[0].sample(view)


def end(view):
    if BESIDE:
        BESIDE[0].end(view)


def main():
    words, own = sys.argv[1:], {"--leave": "", "--kept": "", "--out": ""}
    own["--driver"] = os.path.join(os.path.dirname(HERE), "play", "drive.py")
    while words and words[0] in own:
        own[words[0]] = words[1]
        words = words[2:]
    if "--drive" not in words:
        sys.exit("campaign.py: run.py's words need --drive (python3 port/play/run.py --help)")
    os.environ["HALO2_LONGRUN_DRIVER"] = os.path.abspath(own["--driver"])
    os.environ["HALO2_LONGRUN_LEAVE"] = own["--leave"]
    os.environ["HALO2_LONGRUN_KEPT"] = os.path.abspath(own["--kept"]) if own["--kept"] else ""
    os.environ["HALO2_LONGRUN_OUT"] = os.path.abspath(own["--out"]) if own["--out"] else ""
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "play"))
    import run
    run.DRIVE = os.path.abspath(__file__)
    run.drive_module = lambda: load(own["--driver"])
    sys.exit(run.main(words))


if __name__ == "__main__":
    main()
