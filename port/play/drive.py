"""port/play/drive.py: a driver that plays the campaign beside a run of the port.

run.py --drive names this file to port/link.py's --sample-module, which calls sample(view) after each of its looks at
the running game. The driver decides what to press next and appends it to the run's followed gamepad script
(HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW). It writes places, distances, ticks and counts to its log, nothing of the game's
data. Its parts are in driver/, by subject; docs/driver.md, "The driver's rules", has the rules."""
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
from driver import levels, state, watches  # noqa: E402
from driver.aim import Aim  # noqa: E402
from driver.beside import Beside, split_words  # noqa: E402
from driver.boarding import Boarding  # noqa: E402
from driver.both_hands import BothHands  # noqa: E402
from driver.conditions import Conditions  # noqa: E402
from driver.driving import Driving  # noqa: E402
from driver.enemies import Enemies  # noqa: E402
from driver.fight import Fight  # noqa: E402
from driver.flying import Flying  # noqa: E402
from driver.goals import START_TICK, Goals  # noqa: E402
from driver.later_play import LaterPlay  # noqa: E402
from driver.later_rides import LaterRides  # noqa: E402
from driver.later_steps import LaterSteps  # noqa: E402
from driver.level_changes import LevelChanges  # noqa: E402
from driver.level_state import LevelState  # noqa: E402
from driver.levels import later, level7  # noqa: E402
from driver.menus import Menus  # noqa: E402
from driver.objects import Objects  # noqa: E402
from driver.options import DEFAULTS, parse_opts, read_ways  # noqa: E402
from driver.pace import Pace  # noqa: E402
from driver.planned_walk import PlannedWalk  # noqa: E402
from driver.retreat import Retreat  # noqa: E402
from driver.runs import Runs  # noqa: E402
from driver.saves import QUIT_LINES, SAVE_GOALS, Saves, level_loaded  # noqa: E402
from driver.search import Search  # noqa: E402
from driver.set_backs import SetBacks  # noqa: E402
from driver.shared_campaign import SharedCampaign  # noqa: E402
from driver.shooting import Shooting  # noqa: E402
from driver.steps import Steps  # noqa: E402
from driver.swarms import Swarms  # noqa: E402
from driver.view import View  # noqa: E402
from driver.walk import Walk  # noqa: E402
from driver.watches import VOLUMES, WATCHES, rounds, triple  # noqa: E402, F401 (WATCHES: run.py asks link.py for them)
from driver.weapons import Weapons  # noqa: E402
from driver.levels.level2 import Level2  # noqa: E402
from driver.levels.level3 import Level3  # noqa: E402
from driver.levels.level4 import Level4  # noqa: E402
from driver.levels.level5 import Level5  # noqa: E402
from driver.levels.level5_platform import Platform  # noqa: E402
from driver.levels.level6 import Level6  # noqa: E402
from driver.levels.level7 import Level7  # noqa: E402
from driver.levels.level7_top import Top  # noqa: E402

CLOCK_SAMPLES = 200          # recent samples used to estimate the offset between the two clocks
STEP_HISTORY = 60            # script lines whose execution times the driver keeps


class Driver(Menus, LevelChanges, LevelState, Goals, SetBacks, Saves, Pace,
             Walk, Search, View, Enemies, Swarms, Fight, Steps, Aim, Shooting, Weapons, BothHands, Retreat, Runs,
             Objects, Boarding, Driving, Flying, SharedCampaign, Level2, Level3, Level4, Level5, Platform, Level6,
             Level7, Top, LaterPlay, Conditions, LaterSteps, PlannedWalk, LaterRides):
    """One run's driver. What it knows of the run is in the dict s, whose keys driver/state.py lists, and its options are
    in the dict o (options.py)."""

    def __init__(self, send, script, log, held=None, opts=None):
        """Sets up the driver for one run with its options and the calls to append to the script, read it and log.
        held contains the kept script's lines between hand-overs, which the driver appends in parts as it finishes
        each walk in the second level or gives it up."""
        self.send_lines, self.script, self.write = send, script, log
        self.held = list(held or [])
        # set by Beside before each look: the highest script line number the runtime has reported; the run's
        # folder, where a file named save-now asks for a save; link.py's sampler, whose interval sample_rate
        # sets; and the run's process
        self.made_line = self.folder = self.sampler = self.pid = None
        self.o = dict(DEFAULTS)
        self.o.update(opts or {})
        self.s = state.new_state()
        # set by Goals.read_view during play once position, facing and the starting frame are available:
        # the game's rule for the look stick (look.py), the seconds each axis has stayed at or above
        # the ramp threshold, and the sample's second
        self.look, self.look_held, self.now = None, (0.0, 0.0), 0.0
        self.ways = dict(levels.WAYS)
        if self.o.get("ways"):
            ways, avoid = read_ways(self.o["ways"])
            self.ways.update(ways)
            self.o["avoid"] = tuple(self.o["avoid"]) + tuple(a for a in avoid if a not in self.o["avoid"])

    @property
    def level(self):
        """The number of the level that is played: the third where nothing says otherwise, the first one that
        the driver follows goals through."""
        return self.s.get("level", 3)

    @property
    def goals(self):
        return later.LEVELS[self.s["later"]]["goals"] if self.s.get("later") else levels.BY_NUMBER[self.level].GOALS

    @property
    def goal(self):
        """The goal that is gone to, a volume number with the level's offset or a name; None before play."""
        return self.goals[self.s["goal"]] if "goal" in self.s else None

    def log(self, text):
        self.write("drive: " + text + "\n")

    def send(self, lines):
        """Append lines to the followed script unless the pause menu is restoring a checkpoint.
        Return the last line number if available, otherwise None."""
        if "going_back" in self.s:
            return None
        if any("right-trigger" in line for line in lines):
            self.s["trigger_line_at"] = self.s.get("newest_tick") or 0
        elif self.s.get("trigger") and "+0 drop" in lines:
            # (the drop takes the release of a held trigger with it)
            i = lines.index("+0 drop") + 1
            lines = list(lines[:i]) + ["+0 " + line for _, line in self.let_go()] + list(lines[i:])
        last = self.send_lines(self.from_now(lines) if self.pid is not None else lines)
        return last if isinstance(last, int) else None

    @staticmethod
    def from_now(lines):
        """The lines with a mark before them, so that their times count from now. Of the lines the runtime reads
        together only the first one's +TIME counts from that moment, the others' from the line before
        (port/runtime/gamepad_script_lines.h, port_script_place). Without the mark a second batch would count from
        the first step of the last line of the first batch."""
        return ["now mark"] + list(lines) if lines and lines[0].startswith("+") else lines

    def steps_made(self, seconds, steps):
        """Record when the runtime executes each script line, in seconds from the start of the run.
        Each step gives a line number and seconds since the game's input starts.
        Each sample with reported steps gives one estimate of the clock offset from its latest step.
        Sort the last 200 estimates and take the first after the lowest twentieth.
        A step can run during sampling and give an unusually low estimate."""
        if not steps:
            return
        s = self.s
        offset = seconds - max(at for _, at in steps)
        offset_samples = s["clock_offsets"] = (s.get("clock_offsets", []) + [offset])[-CLOCK_SAMPLES:]
        clock_offset = s["clock_offset"] = sorted(offset_samples)[len(offset_samples) // 20]
        last_line, _ = steps[-1]
        made = s["made"] = {n: at for n, at in s.get("made", {}).items() if n > last_line - STEP_HISTORY}
        for line, at in steps:
            made.setdefault(line, at + clock_offset)

    def memory(self, address, size):
        """Bytes of the running game, or None."""
        try:
            with open("/proc/%d/mem" % self.pid, "rb", buffering=0) as f:
                f.seek(address & 0xffffffff)
                raw = f.read(size)
            return raw if len(raw) == size else None
        except (OSError, TypeError, ValueError, OverflowError):
            return None

    def rounds_now(self, reads, blade):
        """Return the total ammunition in hand and the largest count in another weapon, as watches.rounds does.
        port/winplay overrides this method to correct the readings before it calls this implementation."""
        return rounds(reads, blade)

    def sample(self, seconds, tick, reads, scripts=None):
        """Update the driver and decide what to press for this sample.
        The inputs are seconds since the run starts, the game tick or None, a dictionary of watched
        locations and their values, and link.py's script information as (game time, threads) or None.
        The loaded level is known by its number of trigger volumes, count below."""
        s, reads = self.s, self.with_volumes(reads)
        self.sample_rate(tick)
        pos, fw = triple(reads.get(watches.PLACE)), triple(reads.get(watches.FACING))
        s["seat"] = self.seated(reads)
        if s["seat"]:
            pos = s["seat"]["place"]        # (a seated unit's own place is one in its vehicle)
        count = reads.get(VOLUMES)
        self.status(seconds, tick, count, pos)
        if not self.pass_film(seconds, reads) and self.o["menus"] and not s.get("menus_done"):
            self.press_menus(seconds, tick, reads)
        self.lead_others(seconds, tick, reads, pos)
        self.tell_game_state(seconds, tick, reads, pos)
        self.first_scenes(seconds, tick, count, pos)
        self.second_level(seconds, tick, count, reads, pos, fw, scripts)
        prev_tick, s["newest_tick"] = s.get("newest_tick"), tick
        if s.get("saving") and self.saving(seconds, tick, prev_tick, count, pos):
            return
        if not level_loaded(count):
            self.no_level(seconds, count)
            return
        s["no_level_looks"] = 0
        if "play" in s and self.goal == "boss7" and count != level7.VOLUMES:
            self.passed(seconds, tick or 0, pos or (0.0, 0.0, 0.0), "the seventh level is over: another one is loaded")
        if count in later.LEVELS:
            self.later_sample(seconds, tick, reads, scripts, pos, fw)
        elif "play" in s and s["goal"] == len(self.goals) - 1:
            self.after_level(seconds, tick, count, pos)
        elif s.get("level_seen_at") is None:
            s["level_seen_at"], s["level_seen_tick"] = seconds, tick
            self.log("%.1f s: the next level is loaded (tick %s)" % (seconds, tick))
        elif tick is None:
            return
        elif "play" not in s:
            if self.through_opening():
                self.begin_after_scene(seconds, tick, prev_tick, count, reads)
            else:
                self.begin_from_save(seconds, tick, prev_tick, count, reads, pos)
        else:
            s["facing"] = fw
            self.play(seconds, tick, reads, scripts, pos, fw)
            if "going_back" in s:
                return
            if pos is not None and fw is not None and "origin" in s and not s.get("seat") and not s.get("board") and \
                    tick >= START_TICK and s.get("max_tick") == tick and not s.get("was_passive"):
                self.moving(tick, pos)

    def status(self, seconds, tick, count, pos):
        """A line on the run every half minute."""
        s = self.s
        if seconds - s.get("last_log", -1e9) < 30:
            return
        s["last_log"] = seconds
        self.log("%.1f s tick %s volumes %s pos %s goal %s; the runtime's last line made %s of %d%s" % (
            seconds, tick, count, "(%.2f %.2f %.2f)" % pos if pos else "-", self.goal if "goal" in s else "-",
            self.made_line, self.script().count("\n"), self.held_still()))


BESIDE = []


def begin(view):
    """link.py's call as the run starts: the words read, the log opened. The driver's samples are many and ask for no
    call chains: only the game's own thread's are worked out, for the report."""
    view.sampler.chains = "main"
    del BESIDE[:]
    BESIDE.append(Beside(split_words(view.words), os.path.abspath(__file__)))


def sample(view):
    """Pass each sample from link.py to Beside, which updates the driver and gives it the game readings."""
    BESIDE[0].sample(view)


def end(view):
    """Close the driver's log when link.py ends the run."""
    if BESIDE:
        BESIDE[0].log.close()
