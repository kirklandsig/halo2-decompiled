"""Run one menu script through the Linux or Windows harness and write its table.
Start with PathRun.run for a new run or PathRun.table_again to reuse the last run's readings."""
import os
import shlex
import shutil
import time

from measures.profile import KEPT_FILE, keep_profiles
from runner import PLAY_OUT, run_name
from runner.commands import PREFERENCES_OPTIONS, last_of, preferences_mode, run_command
from runner.linux_program import LinuxProgram
from runner.ready import READY_ROOM, append_lines, ready_copy, ready_steps
from runner.run_report import play_preferences, written_since
from runner.saves_folders import ready_saves
from runner.scripts import CAMPAIGN, DEFAULTS, ENDS, ENDS_DASHBOARD, GAME_START
from runner.session import guard_words
from runner.step_driver import StepDriver
from runner.tables import kept_readings, kept_table, write_table
from runner.watch import GUARD_CAMPAIGN, GUARD_NOTHING, GUARD_STARTS, Watch
from runner.windows_program import HeldCache, WindowsProgram

# what only the run itself knew of its settings: --table-only takes them from the table that is there
RUNS_OWN_SETTINGS = ("game start", "preferences", "level mark", "pace", "draw frames", "ready", "times")


def path_name(path):
    """A path's name: its script's, without the ending."""
    return os.path.splitext(os.path.basename(path))[0]


class PathRun:
    """Run one menu script and write its table. Use run() to play the script or table_again() to rebuild
    the table from the last run.
    PATH names the script. STEPS are its steps, OWN holds its settings and ARGS holds the runner's options.
    With --ready, READY pairs the clock shared by the game copies with a map from line numbers to seconds.
    Otherwise READY is None. SAY prints a whole block of text at once."""

    def __init__(self, args, play, path, steps, own, ready, say):
        self.args, self.play, self.steps, self.own, self.say = args, play, steps, own, say
        self.name = path_name(path)
        self.run_dir = os.path.join(args.winplay_out if args.windows else args.out or PLAY_OUT, run_name(self.name))
        self.driver, script = None, os.path.abspath(path)
        if ready:
            self.own = dict(own, **{"--seconds": ["%g" % (
                float(last_of(own, "--seconds", args.seconds or DEFAULTS["seconds"])) + READY_ROOM)]})
            script, count = ready_copy(path, os.path.join(args.menus_out, "run-scripts"), write=args.plays)
        self.command, self.settings = run_command(args, play, script, self.name, self.own, follow=bool(ready))
        self.tell_settings()
        if ready:
            clock, times = ready
            self.driver = StepDriver(self.name, ready_steps(play, path)[0], times, clock, count,
                                     lambda line: append_lines(script, [line]), args.ready, self.settings["ends"],
                                     bool(args.pictures), kept=preferences_mode(args, own) in ("frozen", "kept"))

    def tell_settings(self):
        """Adds to the table's settings what the runner itself does with the path."""
        args, settings = self.args, self.settings
        ends = last_of(self.own, "--ends", ENDS)
        settings["ends"] = ends if ends in ("any", ENDS) or ends.startswith(ENDS_DASHBOARD) else int(ends, 0)
        if args.ready is not None:
            settings["ready"] = args.ready
        if GAME_START in self.own:
            settings["level mark"] = "runtime"
        if args.pace is not None:
            settings["pace"] = args.pace
        if args.times:
            settings["times"] = True
        if args.draw_frames is not None:
            settings["draw frames"] = args.draw_frames

    def command_words(self):
        return shlex.join(self.command)

    def run(self, names):
        """Play the path, write its table and return the table data. NAMES gives the screen names."""
        self.say("menus/run.py: %s: %s" % (self.name, self.command_words()))
        since, saves = time.time(), self.settings["saves"]
        if saves:
            ready_saves(self.own, saves, "-windows" if self.args.windows else "", self.args.menus_out)
        watched = self.watch_windows() if self.args.windows else self.watch_linux()
        if saves:
            keep_profiles(os.path.join(saves, KEPT_FILE), watched["settings"], "--saves-new" in self.own)
        if watched["guard"]:
            self.say("menus/run.py: %s: the guard stopped the run at %.1f s: %s" % (
                self.name, watched["guard"]["second"], guard_words(watched["guard"])))
        elif watched["status"]:
            self.say("menus/run.py: %s: port/play/run.py ended with status %d" % (self.name, watched["status"]))
        if not written_since(os.path.join(self.run_dir, "report.json"), since) and not watched["guard"]:
            # (it gets a table all the same: an older run's must not stand for it)
            self.say("menus/run.py: %s: no run report; the table is the runner's own readings" % self.name)
        data = self.write_table(names, since, watched)
        if self.args.pictures:
            self.say("menus/run.py: %s: %d pictures kept in %s" % (
                self.name, watched["pictures kept"], self.args.pictures))
        if not self.args.look:
            shutil.rmtree(os.path.join(self.run_dir, "frames"), ignore_errors=True)
        return data

    def watch(self, program, picture):
        args = self.args
        guard = (GUARD_NOTHING if args.no_guard or CAMPAIGN in self.own else GUARD_CAMPAIGN if GAME_START in self.own
                 else GUARD_STARTS)
        return Watch(program, guard, self.settings["saves"] or os.path.join(self.run_dir, "root"),
                     self.driver, picture, args.pictures and os.path.join(args.pictures, self.name),
                     args.times, os.path.join(self.run_dir, "offsets")).run(self.command)

    def watch_linux(self):
        """The run on the Linux program: what the watch read."""
        folder = os.path.join(self.args.port_out, self.settings["tag"])
        since = time.time()
        watched = self.watch(LinuxProgram(os.path.join(folder, "image-run.elf")),
                             os.path.join(folder, "run", "frame.bmp"))
        mode = preferences_mode(self.args, self.own)
        if mode == "kept":
            self.settings["preferences"] = mode
        elif mode:
            self.settings["preferences"] = "%s (port/play's %s: %s)" % (
                mode, PREFERENCES_OPTIONS[mode], play_preferences(self.run_dir, since) or "no word in its report")
        return watched

    def watch_windows(self):
        """The same on the Windows program. If the settings name a kept cache, the runner locks it for the run."""
        program = WindowsProgram(self.settings["tag"], self.name, self.args.winplay_out, self.args.port_out)
        held = None
        if "cache folder" in self.settings:
            held = HeldCache(self.play, self.settings["cache folder"], self.settings["preferences"])
            self.settings["preferences"] = held.did
        try:
            return self.watch(program, program.frame_file)
        finally:
            if held:
                held.close()

    def table_again(self, names):
        """Rebuilds the last run's table from saved readings (--table-only) and leaves its frames alone.
        Returns the table's data, or None if there is no run."""
        table = kept_table(os.path.join(self.args.menus_out, self.name + ".json"))
        watched, ran = kept_readings(table), table.get("settings") or {}
        self.settings.update((key, ran[key]) for key in RUNS_OWN_SETTINGS if key in ran)
        if not os.path.exists(os.path.join(self.run_dir, "report.json")) and not watched.get("guard"):
            if not watched["seen"] and not watched.get("reads"):
                self.say("menus/run.py: %s: no run to write a table from" % self.name)
                return None
            self.say("menus/run.py: %s: no run report; the table is the runner's own readings" % self.name)
        return self.write_table(names, None, watched)

    def write_table(self, names, since, watched):
        """Writes the table, prints its text and returns its data."""
        data, text = write_table(self.name, self.run_dir, self.args.menus_out, self.steps, self.settings, names, since,
                                 watched)
        self.say(text)
        return data
