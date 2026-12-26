"""One path of a pass: its script's run on the Linux or the Windows program, and its table."""
import os
import shlex
import shutil
import time

from measures.profile import KEPT_FILE, keep_profiles
from runner import PLAY_OUT
from runner.commands import PREFERENCES_OPTIONS, last_of, preferences_mode, run_command
from runner.linux_program import LinuxProgram
from runner.ready import READY_ROOM, append_lines, ready_copy, ready_steps
from runner.run_report import play_preferences, written_since
from runner.saves_folders import ready_saves
from runner.scripts import CAMPAIGN, DEFAULTS, ENDS, ENDS_DASHBOARD, GAME_START
from runner.session import guard_words
from runner.step_driver import StepDriver
from runner.tables import keep_pictures, kept_readings, kept_table, write_table
from runner.watch import GUARD_CAMPAIGN, GUARD_NOTHING, GUARD_STARTS, Watch
from runner.windows_program import HeldCache, WindowsProgram

# what only the run itself knew of its settings: --table-only takes them from the table that is there
RUNS_OWN_SETTINGS = ("game start", "preferences", "level mark", "slack", "pace", "draw frames", "ready", "times")


def path_name(path):
    """A path's name: its script's, without the ending."""
    return os.path.splitext(os.path.basename(path))[0]


class PathRun:
    """PATH's script with its STEPS and the settings OWN of its settings line, as the options ARGS play it. READY is
    (the clock of its game's copies, {line: second}) with --ready, else None. SAY prints a text whole."""

    def __init__(self, args, play, path, steps, own, ready, say):
        self.args, self.play, self.path, self.steps, self.own, self.say = args, play, path, steps, own, say
        self.name = path_name(path)
        self.run_dir = os.path.join(args.winplay_out if args.windows else args.out or PLAY_OUT, "menus-" + self.name)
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
            if args.slack is not None:
                settings["slack"] = args.slack
        if args.pace is not None:
            settings["pace"] = args.pace
        if args.times:
            settings["times"] = True
        if args.draw_frames is not None:
            settings["draw frames"] = args.draw_frames

    def command_words(self):
        return " ".join(shlex.quote(word) for word in self.command)

    def run(self, names):
        """Plays the path and writes its table; the table's data. NAMES are the screens' names."""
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
                self.name, keep_pictures(data, self.run_dir, self.args.pictures), self.args.pictures))
        return data

    def watch(self, program, picture):
        args = self.args
        guard = (GUARD_NOTHING if args.no_guard or CAMPAIGN in self.own else GUARD_CAMPAIGN if GAME_START in self.own
                 else GUARD_STARTS)
        return Watch(program, guard, self.settings["saves"] or os.path.join(self.run_dir, "root"),
                     picture if args.every_frame else None, self.driver, picture,
                     os.path.join(args.menus_out, "offsets") if args.times else None).run(self.command)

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
        """The same on the Windows program, which has port/play's kept cache for as long as it runs."""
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
        """Writes the last run's table again (--table-only). Deletes its frames unless --look is set.
        Returns its data, or None where there is no run."""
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
        """Writes the table and deletes the frames unless --look is set."""
        data, text = write_table(self.name, self.run_dir, self.args.menus_out, self.steps, self.settings, names, since,
                                 watched)
        self.say(text)
        if not self.args.look:
            shutil.rmtree(os.path.join(self.run_dir, "frames"), ignore_errors=True)
        return data
