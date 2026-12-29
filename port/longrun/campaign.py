#!/usr/bin/env python3
"""port/longrun/campaign.py: a long campaign session, played by port/play's level driver, with the saved progress held
against what the game's own code says after each step.

    python3 port/longrun/campaign.py [--leave SECONDS] [--kept FILE] [--out FOLDER] [--driver FILE]
        RUN.PY'S WORDS...

starts port/play/run.py with those words (they need --drive) and puts this file between the run and the level driver
(port/play/drive.py, or --driver): the driver plays, this file looks on. It reads the game's record of its last save
(game_state_memory.cpp) beside the game's time and writes a line for each thing that touches the progress, with the
word FAULT where the game did not do what its code says:

- A save (game_state_write_next_copy) keeps the game time when the game makes it.
- A death or "go back to the last save" (main_perform_revert, game_state_restore_selected_save) tries to restore
  the selected checkpoint's time on the same map. Without a checkpoint or if it fails the checks before the read,
  the game requests a level restart. Five quick revert countdowns in a row can select the older checkpoint.
  The script can report a fault for that return.
- Save and leave (game_state_save_to_profile) tries to restore the selected checkpoint and saves the resulting
  state. With no checkpoint or a failed restore, it saves the current state.
- Going on (game_state_load_from_profile) returns to the time and map in the profile and makes a save there.
  The script checks the map on return. It checks the time only if the expected tick is nonzero.
  It does not check that the game makes this new save.

The script samples the game at intervals. Its time checks allow for ticks between samples (rules/progress.py).
- a new level (its game time begins again) has no save of the level before. This one is only told as NEW LEVEL and not
  checked. (As its opening scene ends, the game goes
  back to the save made at its first tick: that is told as SET BACK too.)

DIED marks a change from a player unit to no unit or no unit reading in the campaign after tick 60.
It helps distinguish a return after a death from one the game script requests.

--leave takes control from the level driver at the given second. Zero disables it.
In the campaign the player asks to save and leave. The first sample outside the campaign starts a timer.
To give the game time to write the profile, the script asks it to close at the first sample outside the campaign
more than 15 seconds later. kept.tsv records what the profile must hold. Use --kept to give that
file to a later run that starts from those saves (run.py --keep-saves, --saves-from).

--out (default: build/port/longrun/campaign) gets progress.tsv, begun anew by each run. Maps get letters in order seen, with A
reserved for --kept's map. A FAULT gives the script status 1.
"""

import importlib.util
import os
import signal
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(os.path.dirname(HERE)), "build", "port", "longrun", "campaign")
PROGRESS = "progress.tsv"           # in --out: a line for each thing that touched the saved progress
sys.path.insert(0, HERE)
from person import addresses                                                                                # noqa: E402
from person.reading import CAMPAIGN, NAMES, Game, Memory, symbols                                           # noqa: E402
from rules.progress import STORE, Progress, last_save                                                       # noqa: E402

LEAVE_RETRY_SECONDS = 60
PROFILE_WRITE_WAIT_SECONDS = 15     # The game writes the profile behind the progress screen.
ROOM_SAMPLE_SECONDS = 60
DEATH_THRESHOLD_TICKS = 60
CLOSE_RETRY_DELAY_SECONDS = 3600    # Added to the usual wait for the profile write after a close request.
NO_UNIT = (None, 0xffffffff, -1)            # the driver's watch of the first player's unit, while there is none


class Leave:
    """Takes over from second AT on. In the campaign it requests a save and exit.
    Outside the campaign it starts a timer and sends SIGTERM after more than 15 seconds."""

    def __init__(self, at, send, note):
        self.at, self.send, self.note = at, send, note
        self.began = self.close_wait_start = None

    def hold(self, seconds, state, lines, pid):
        """Takes over from the level driver to request a save and exit, then signals the game to close outside the campaign.
        Returns True from AT on unless AT is zero. LINES are the driver's presses to select and confirm the exit."""
        if not self.at or seconds < self.at:
            return False
        if state == CAMPAIGN:
            if self.began is None or seconds - self.began > LEAVE_RETRY_SECONDS:
                self.note("LEAVES the campaign" + (" (once more)" if self.began else ""))
                again = ["+0 tap b-button", "+2 tap b-button"] if self.began else []
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + again + list(lines))
                self.began = seconds
        elif self.close_wait_start is None:
            self.close_wait_start = seconds
        elif seconds - self.close_wait_start > PROFILE_WRITE_WAIT_SECONDS:
            self.note("CLOSES the game from the menu")
            os.kill(pid, signal.SIGTERM)
            self.close_wait_start = seconds + CLOSE_RETRY_DELAY_SECONDS
        return True


class Beside:
    """Looks on between port/play's run and its level driver."""

    def __init__(self, view):
        self.driver = load(os.environ["HALO2_LONGRUN_DRIVER"])
        self.folder = os.environ["HALO2_LONGRUN_OUT"]
        self.file = open(os.path.join(self.folder, PROGRESS), "w")
        self.game = self.unit = self.place = self.wrote = None
        self.now, self.room_at = 0.0, float("-inf")
        self.progress = Progress(self.note)
        self.leave = Leave(float(os.environ.get("HALO2_LONGRUN_LEAVE") or 0), self.send, self.note)
        self.driver.begin(view)

    def note(self, what):
        self.file.write("%.1f\t%s\t%s\n" % (self.now, time.strftime("%H:%M:%S", time.gmtime()), what))
        self.file.flush()

    def send(self, lines):
        """Ask the level driver to append the presses to the script the game follows.
        The driver counts the lines it sends. If it has no active instance, send nothing."""
        beside = getattr(self.driver, "BESIDE", None)
        if beside:
            beside[0].send(lines)

    def meet(self, view):
        """The game's memory, and what an earlier run says the profile must hold."""
        found = symbols(os.path.join(str(view.folder), "image-run.elf"), NAMES + (STORE,))
        self.game = Game(Memory(view.pid, found))
        if os.environ.get("HALO2_LONGRUN_KEPT"):
            with open(os.environ["HALO2_LONGRUN_KEPT"]) as f:
                key, kept = f.read().split()
            self.progress.pending_resume = self.game.letter_for(key), int(kept), True

    def sample(self, view):
        """One look at the game: what touched the saved progress goes to the file. Then the driver has its turn, unless the
        level is being left."""
        self.now = view.seconds
        if self.game is None:
            self.meet(view)
        self.game.look()
        g = self.game
        saved, at = last_save(g.memory)
        self.progress.look(view.seconds, g.state, g.map, g.tick, saved, at)
        self.keep()
        if view.seconds - self.room_at >= ROOM_SAMPLE_SECONDS:
            self.room_at = view.seconds
            self.measure(view.pid)
        unit = next((v for k, v in view.reads.items() if k.startswith("unit=")), None) if view.reads else None
        if g.state == CAMPAIGN and unit in NO_UNIT and self.unit not in NO_UNIT and (g.tick or 0) > DEATH_THRESHOLD_TICKS:
            self.note("DIED: map %s at tick %s, %s past the save" % (g.map, g.tick, (g.tick or 0) - (at or 0)))
        self.unit = unit
        if not self.leave.hold(view.seconds, g.state, self.driver.QUIT_LINES, view.pid):
            self.driver.sample(view)

    def keep(self):
        """Write kept.tsv once a level is left: the map and the tick that the profile must hold, for --kept of a later run."""
        pending_resume = self.progress.pending_resume
        if self.game.state == CAMPAIGN:
            self.place = self.game.map_key
        elif pending_resume and self.place and pending_resume != self.wrote:
            self.wrote = pending_resume
            with open(os.path.join(self.folder, "kept.tsv"), "w") as f:
                f.write("%s\t%s\n" % (self.place, pending_resume[1]))

    def measure(self, pid):
        """A line with the program's memory and addresses."""
        taken, free = addresses.room(addresses.pieces(pid))
        memory, _, threads, _, _ = addresses.process(pid)
        self.note("room: %d MB of addresses taken, the largest free piece %d MB, own memory %s MB, %s threads; map %s tick %s" % (
            taken, free, memory // 1024 if memory != "-" else "-", threads, self.game.map, self.game.tick))

    def end(self, view):
        """The last line: how often each thing happened, and the faults."""
        counts = ", ".join("%d %s" % (n, k) for k, n in sorted(self.progress.counts.items()))
        self.note("END %s, %d faults" % (counts, self.progress.faults))
        self.file.close()
        self.driver.end(view)


def load(path):
    """The level driver in the file PATH, as a module of its own."""
    spec = importlib.util.spec_from_file_location("longrun_driver", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


# ---- the calls of port/link.py --sample-module, for which main puts this file in the level driver's place
# BESIDE holds the run's one Beside.
BESIDE = []


def begin(view):
    del BESIDE[:]
    BESIDE.append(Beside(view))


def sample(view):
    BESIDE[0].sample(view)


def end(view):
    if BESIDE:
        BESIDE[0].end(view)


def told_a_fault(path):
    """Whether the run that wrote the lines in PATH, if there was one, found a fault."""
    if not os.path.exists(path):
        return False
    with open(path) as f:
        return any("FAULT " in line for line in f)


def main():
    """Take this script's own options off the command line, and run port/play/run.py on the rest with this file as its driver."""
    words, own = sys.argv[1:], {"--leave": "", "--kept": "", "--out": OUT}
    own["--driver"] = os.path.join(os.path.dirname(HERE), "play", "drive.py")
    while words and words[0] in own:
        own[words[0]] = words[1]
        words = words[2:]
    if "--drive" not in words:
        sys.exit("campaign.py: run.py's words need --drive (python3 port/play/run.py --help)")
    os.environ["HALO2_LONGRUN_DRIVER"] = os.path.abspath(own["--driver"])
    os.environ["HALO2_LONGRUN_LEAVE"] = own["--leave"]
    os.environ["HALO2_LONGRUN_KEPT"] = os.path.abspath(own["--kept"]) if own["--kept"] else ""
    os.environ["HALO2_LONGRUN_OUT"] = os.path.abspath(own["--out"])
    os.makedirs(own["--out"], exist_ok=True)
    progress = os.path.join(own["--out"], PROGRESS)
    if os.path.exists(progress):
        os.remove(progress)             # an earlier run's, whose faults are not this one's
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "play"))
    import run
    run.DRIVE = os.path.abspath(__file__)
    run.drive_module = lambda: load(own["--driver"])
    sys.exit(run.main(words) or int(told_a_fault(progress)))


if __name__ == "__main__":
    main()
