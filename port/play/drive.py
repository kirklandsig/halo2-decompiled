"""port/play/drive.py: a driver that plays the campaign beside a run of the port.

run.py --drive names this file to port/link.py's --sample-module, which calls sample(view) after each of its looks at
the running game. The driver decides what to press next and appends it to the run's followed gamepad script
(HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW). It writes places, distances, ticks and counts to its log, nothing of the game's
data. Its parts are in driver/, by subject; README.md, "The driver", has the rules."""
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
from driver import levels, watches  # noqa: E402
from driver.aim import Aim  # noqa: E402
from driver.beside import Beside, split_words  # noqa: E402
from driver.boarding import Boarding  # noqa: E402
from driver.conditions import Conditions  # noqa: E402
from driver.driving import Driving  # noqa: E402
from driver.enemies import Enemies  # noqa: E402
from driver.fight import Fight  # noqa: E402
from driver.flying import Flying  # noqa: E402
from driver.geometry import box, centre, flat, inside  # noqa: E402
from driver.goals import START_TICK, Goals  # noqa: E402
from driver.later_play import LaterPlay  # noqa: E402
from driver.later_rides import LaterRides  # noqa: E402
from driver.later_steps import LaterSteps  # noqa: E402
from driver.level_changes import LevelChanges  # noqa: E402
from driver.level_state import LevelState  # noqa: E402
from driver.levels import ARMOURED, later, level7  # noqa: E402, F401 (ARMOURED: port/winplay reads it here)
from driver.menus import MENUS, Menus  # noqa: E402
from driver.objects import Objects  # noqa: E402
from driver.options import DEFAULTS, parse_opts, read_ways  # noqa: E402
from driver.pace import Pace  # noqa: E402
from driver.planned_walk import PlannedWalk  # noqa: E402
from driver.retreat import Retreat  # noqa: E402
from driver.runs import Runs  # noqa: E402
from driver.saves import QUIT_LINES, SAVE_GOALS, Saves  # noqa: E402
from driver.search import Search  # noqa: E402
from driver.set_backs import SetBacks  # noqa: E402
from driver.shared_campaign import SharedCampaign  # noqa: E402
from driver.shooting import Shooting  # noqa: E402
from driver.steps import Steps  # noqa: E402
from driver.view import View  # noqa: E402
from driver.walk import Walk  # noqa: E402
from driver.watches import HELD, POOL, VOLUMES, WATCHES, charged, magazine_specs, rounds, triple, weapon_specs  # noqa: E402
from driver.weapons import Weapons  # noqa: E402
from driver.levels.level2 import Level2  # noqa: E402
from driver.levels.level3 import Level3  # noqa: E402
from driver.levels.level4 import Level4  # noqa: E402
from driver.levels.level5 import Level5  # noqa: E402
from driver.levels.level5_platform import Platform  # noqa: E402
from driver.levels.level6 import Level6  # noqa: E402
from driver.levels.level7 import Level7  # noqa: E402
from driver.levels.level7_top import Top  # noqa: E402


class Driver(Menus, LevelChanges, LevelState, Goals, SetBacks, Saves, Pace,
             Walk, Search, View, Enemies, Fight, Steps, Aim, Shooting, Weapons, Retreat, Runs, Objects, Boarding,
             Driving, Flying, SharedCampaign, Level2, Level3, Level4, Level5, Platform, Level6, Level7, Top, LaterPlay,
             Conditions, LaterSteps, PlannedWalk, LaterRides):
    """One run's driver. What it knows of the run is in the dict s, and its options are in the dict o (options.py)."""

    # port/winplay's additions for the later levels find these here
    box_of, inside_of, flat = staticmethod(box), staticmethod(inside), staticmethod(flat)

    def __init__(self, send, script, log, held=None, opts=None):
        """send(lines) appends lines to the run's followed script; script() gives its text so far; log(text) writes a
        line to the driver's log; held is the kept script's lines after its hand-over (run.py's cut), appended once the
        driver has done its part in the second level, or at once when it cannot."""
        self.send_lines, self.script, self.write = send, script, log
        self.held = list(held or [])
        # set by Beside before each look: the followed script's last line the runtime has made; the run's
        # folder, where a file named save-now asks for a save; link.py's sampler, whose interval sample_rate
        # sets; and the run's process
        self.made_line = self.folder = self.sampler = self.pid = None
        self.o = dict(DEFAULTS)
        self.o.update(opts or {})
        self.s = {}
        self.look, self.look_held, self.now = None, (0.0, 0.0), 0.0
        self.sent = 0
        self.ways = dict(levels.WAYS)
        if self.o.get("ways"):
            ways, avoid = read_ways(self.o["ways"])
            self.ways.update(ways)
            self.o["avoid"] = tuple(self.o["avoid"]) + tuple(a for a in avoid if a not in self.o["avoid"])

    @property
    def level(self):
        """The number of the level that is played: the third where nothing says otherwise, the first one that
        the driver walks through."""
        return self.s.get("level", 3)

    @property
    def goals(self):
        return later.LEVELS[self.s["later"]]["goals"] if self.s.get("later") else levels.BY_NUMBER[self.level].GOALS

    @property
    def goal(self):
        """The goal that is gone to, a trigger volume's number or a name; None before the level is played."""
        return self.goals[self.s["goal"]] if "goal" in self.s else None

    def log(self, text):
        self.write("drive: " + text + "\n")

    def send(self, lines):
        """Appends the lines to the followed script; the number of the last one."""
        if any("right-trigger" in l for l in lines):
            self.s["pulled_at"] = self.s.get("prev_tick") or 0
        if self.s.get("trigger") and "+0 drop" in lines and not any("right-trigger" in l for l in lines):
            # (the drop takes the release of a held trigger with it)
            i = lines.index("+0 drop") + 1
            lines, self.s["trigger"] = list(lines[:i]) + ["+0 up right-trigger"] + list(lines[i:]), False
        last = self.send_lines(self.from_now(lines) if self.pid is not None else lines)
        self.sent += len(lines)
        return last if isinstance(last, int) else None

    @staticmethod
    def from_now(lines):
        """The lines with a mark before them, so that their times count from now. Of the lines the runtime reads
        together only the first one's +TIME counts from that moment, the others' from the line before
        (port/runtime/gamepad_script.c, port_script_place): without the mark a second batch would wait for the
        last hold of the first."""
        return ["now mark"] + list(lines) if lines and lines[0].startswith("+") else lines

    def steps_made(self, seconds, steps):
        """The script's lines the runtime made since the last sample, as (line, its seconds since the game's input
        start-up): kept in the run's seconds. The two clocks' difference is the least a sample shows after a step, but
        for the twentieth part (a line can be made while the sample is taken)."""
        if not steps:
            return
        s = self.s
        late = s["clock"] = s.get("clock", [])[-199:] + [seconds - max(at for _, at in steps)]
        apart = s["apart"] = sorted(late)[len(late) // 20]
        made = s["made"] = {n: at for n, at in s.get("made", {}).items() if n > steps[-1][0] - 60}
        for line, at in steps:
            made.setdefault(line, at + apart)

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
        """watches.rounds, looked up here: port/winplay's rule for the weapons puts a count of its own in its place."""
        return rounds(reads, blade)

    def menus(self, seconds, tick, reads):
        """The menus' presses (driver/menus.py). port/winplay/driven.py finds this file's names, MENUS
        among them, by this method."""
        self.press_menus(seconds, tick, reads)

    def sample(self, seconds, tick, reads, scripts=None):
        """One look at the run: its second, the game's tick (or None), {watch place: value} and link.py's script threads
        ((game time, threads) or None)."""
        s = self.s
        self.sample_rate(tick)
        pos, fw = triple(reads.get(watches.PLACE)), triple(reads.get(watches.FACING))
        s["seat"] = self.seated(reads)
        if s["seat"]:
            pos = s["seat"]["place"]        # (a seated unit's own place is one in its vehicle)
        count = reads.get(VOLUMES)
        self.status(seconds, tick, count, pos)
        if not self.pass_film(seconds, reads) and self.o["menus"] and not s.get("menus_done"):
            self.menus(seconds, tick, reads)
        self.lead_others(seconds, tick, reads, pos)
        self.tell_game_state(seconds, tick, reads, pos)
        self.first_scenes(seconds, tick, count, pos)
        self.second_level(seconds, tick, count, reads, pos, fw, scripts)
        prev_tick, s["prev_tick"] = s.get("prev_tick"), tick
        if s.get("saving") and self.saving(seconds, tick, prev_tick, count, pos):
            return
        if not isinstance(count, int) or count <= 40:
            self.no_level(seconds, count)
            return
        s["gone"] = 0
        if "play" in s and self.goals[s["goal"]] == "boss7" and count not in (0, level7.VOLUMES):
            self.passed(seconds, tick or 0, pos or (0.0, 0.0, 0.0), "the seventh level is over: another one is loaded")
        if count in later.LEVELS:
            self.later_sample(seconds, tick, reads, scripts, pos, fw)
        elif "play" in s and s["goal"] == len(self.goals) - 1:
            self.after_level(seconds, tick, count, pos)
        elif s.get("lvl") is None:
            s["lvl"], s["lvl_tick"] = seconds, tick
            self.log("%.1f s: the next level is loaded (tick %s)" % (seconds, tick))
        elif tick is None:
            return
        elif "play" not in s:
            if self.o["resume"] != -1:
                self.begin_from_save(seconds, tick, prev_tick, count, reads, pos)
            else:
                self.begin_after_scene(seconds, tick, prev_tick, count, reads)
        else:
            s["fw_seen"] = fw
            self.play(seconds, tick, reads, scripts, pos, fw)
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
            seconds, tick, count, "(%.2f %.2f %.2f)" % pos if pos else "-", self.goals[s["goal"]]
            if "goal" in s else "-", self.made_line,
            self.script().count("\n"), self.held_still()))


BESIDE = []


def begin(view):
    """link.py's call as the run starts: the words read, the log opened. The driver's samples are many and ask for no
    call chains: only the game's own thread's are worked out, for the report."""
    view.sampler.chains = "main"
    del BESIDE[:]
    BESIDE.append(Beside(split_words(view.words), os.path.abspath(__file__)))


def sample(view):
    """link.py's call after each sample."""
    BESIDE[0].sample(view)


def end(view):
    """link.py's call once the run has ended."""
    if BESIDE:
        BESIDE[0].log.close()
