#!/usr/bin/env python3
"""port/menus/run.py: plays the menu paths of the native port and says of each whether it went as its script is written.

Every gamepad script of port/menus/scripts is one path. It is played by port/play/run.py on Linux or port/winplay/run.py
with --windows, on the user's own copy of the game's data. The runner reads the game's memory from outside: the screen
on top, the row in focus, and when the game read each button. The path's table (NAME.txt, .tsv and .json) goes in
build/menus, or build/menus/windows with --windows. It has every press with the screen and the row it came on beside
those its line names, and the latest picture's numbers before the next press, never a picture.

    python3 port/menus/run.py                        # every script, one after another
    python3 port/menus/run.py settings online        # some of them
    python3 port/menus/run.py settings --ready 90    # wait up to 90 seconds for a press's screen and row
    python3 port/menus/run.py settings --windows --ready 90     # on the Windows program, under Wine
    python3 port/menus/run.py settings --look        # keep PNG copies to look at
    python3 port/menus/run.py --dry-run              # the commands only
    python3 port/menus/run.py --table-only settings  # the table again from the last run
    python3 port/menus/run.py --clean                # delete port/play's frames, scratch roots, saves, grids and idle caches

When judging paths, the status is 0 only when every path went as written. The parts are in runner/, and what a step measures in
a running game in measures/. Python 3, standard library only."""
import contextlib
import glob
import os
import signal
import subprocess
import sys
import threading
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)        # (for imports when this file is loaded from another folder)
from runner import ROOT, arguments  # noqa: E402
from runner.arguments import listed  # noqa: E402
from runner.commands import last_of  # noqa: E402
from runner.groups import game_groups  # noqa: E402
from runner.loading import load_play_run  # noqa: E402
from runner.path_run import PathRun, path_name  # noqa: E402
from runner.port_bases import bases_of, free_shift, moved  # noqa: E402
from runner.processes import STOPPING, stop_on_term  # noqa: E402
from runner.ready import ReadyClock, ready_steps, ready_times  # noqa: E402
from runner.screen_names import screen_names  # noqa: E402
from runner.script_copies import pace_copy  # noqa: E402
from runner.scripts import DEFAULTS, check_script, script_paths, script_settings  # noqa: E402
from runner.tables import kept_table, summary_text, write_whole  # noqa: E402
from runner.windows_program import build_windows_image, lay_film_decoder  # noqa: E402
# names that port/winplay/games.py takes from this file to read a lobby's game options (tests/readings.py checks that they
# are the ones it uses)
from runner.facts import SESSION_VARIANT, TAGS, read_option_rows  # noqa: E402, F401
from runner.memory import read_word, signed  # noqa: E402, F401
from runner.screens import MANAGER, SCREEN_DETAILS, WINDOWS, read_focus  # noqa: E402, F401


class Refused(Exception):
    """The pass cannot be played as asked; the words say why."""


class Pass:
    """One call of the runner: its options, its scripts, and the tables they leave."""

    def __init__(self, args):
        self.args, self.play = args, load_play_run()
        self.lock, self.results = threading.Lock(), []
        self.clocks = {}            # with --ready, by a script's file name: (its game's clock, {line: second})
        self.scripts = [(path, self.checked(path)) for path in script_paths(args.scripts)]
        copies = os.path.join(args.menus_out, "scripts")
        if args.ready is not None:
            self.set_clocks()
        if args.pace is not None:
            paced = [pace_copy(path, args.pace, copies, bool(args.ready)) for path, _ in self.scripts]
            self.scripts = [(path, self.checked(path)) for path in paced]
        self.own = self.own_settings()

    def say(self, text):
        with self.lock:
            print(text, end="" if text.endswith("\n") else "\n", flush=True)

    def checked(self, path):
        """Returns the steps of the script at PATH. Raises Refused with every problem found in it."""
        steps, problems = check_script(self.play, path)
        if problems:
            raise Refused("\n".join("%s: line %d: %s" % (os.path.relpath(path, ROOT), line, why)
                                    for line, why in problems))
        return steps

    def set_clocks(self):
        """One clock for the copies of each game, by which the runner makes their steps."""
        args, paths = self.args, [path for path, _ in self.scripts]
        for path in paths:
            for line, why in ready_steps(self.play, path)[1]:
                raise Refused("%s: line %d: %s" % (os.path.basename(path), line, why))
        for group in game_groups(paths):
            if len(group) > 1 and not args.parallel and args.plays and not args.check:
                raise Refused("--ready waits for every copy of a game: play %s with --parallel" % ", ".join(
                    os.path.basename(path) for path in group))
            clock = ReadyClock(len(group))
            for path, times in zip(group, ready_times(self.play, group, args.pace or 1.0)):
                self.clocks[os.path.basename(path)] = clock, times

    def own_settings(self):
        """{path: its settings line's options}, with what --tags and --caches put in their place."""
        args, paths = self.args, [path for path, _ in self.scripts]
        own = {path: script_settings(path)[0] for path in paths}
        for option, values in (("--tag", listed(args.tags)), ("--cache", listed(args.caches))):
            one_each = len(values) == len(paths) and all(arguments.TAG_RE.match(v) and "." not in v for v in values)
            if values and not one_each:
                raise Refused("%ss takes a name for each script (letters, digits, '-', '_'): %d for %d" % (
                    option, len(values), len(paths)))
            for path, value in zip(paths, values):
                if option == "--tag" or option in own[path]:
                    own[path][option] = [value]
        return own

    def build_windows(self):
        """Links the Windows image if needed or asked to with --relink, and lays the decoder that --film-decoder names, if
        any, beside it."""
        problem = build_windows_image(self.args.port_out, self.args.relink)
        if not problem and self.args.film_decoder:
            problem = lay_film_decoder(self.args.film_decoder, self.args.port_out)
        if problem:
            raise Refused(problem)

    def play_on_free_ports(self):
        """Plays every path, those of copies that play together on network ports that nobody else on this PC uses."""
        bases = sorted(set(base for own in self.own.values() for base in bases_of(own)))
        with free_shift(self.play, bases) if bases else contextlib.nullcontext(0) as shift:
            if shift is None:
                raise Refused("the ports of these copies' bases (%s) are in use, and so are the next ones that they "
                              "could move to" % ", ".join(map(str, bases)))
            self.own = {path: moved(own, shift) for path, own in self.own.items()}
            names = screen_names()
            if self.args.parallel:
                self.play_side_by_side(names)
            else:
                self.play_paths(self.scripts, names)

    def path_run(self, path, steps):
        return PathRun(self.args, self.play, path, steps, self.own[path], self.clocks.get(os.path.basename(path)),
                       self.say)

    def play_paths(self, scripts, names):
        """Plays SCRIPTS one after another. A failed table or a caught exception does not stop the next path.
        With --ready, a copy that ends before its last step stops the other copies of its game."""
        for path, steps in scripts:
            if STOPPING.is_set():
                self.say("menus/run.py: %s: not run (the runner was asked to stop)" % os.path.basename(path))
                continue
            data = None
            try:
                one = self.path_run(path, steps)
                data = one.run(names) if self.args.plays else one.table_again(names)
            except Exception:
                self.say("menus/run.py: %s: the runner failed:\n%s" % (os.path.basename(path), traceback.format_exc()))
            # (the other copies of its game do not wait for one that never ran)
            if os.path.basename(path) in self.clocks:
                self.clocks[os.path.basename(path)][0].leave(path_name(path), time.time())
            if data is not None:
                with self.lock:
                    self.results.append(data)

    def play_side_by_side(self, names):
        """Plays menu paths in parallel, one thread per link tag and one path at a time within each thread.
        Windows runs share one image."""
        by_tag = {}
        for path, steps in self.scripts:
            by_tag.setdefault(last_of(self.own[path], "--tag", self.args.tag or DEFAULTS["tag"]), []).append(
                (path, steps))
        threads = [threading.Thread(target=self.play_paths, args=(scripts, names))
                   for _, scripts in sorted(by_tag.items())]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

    def write_summary(self):
        """The summary of every table in the folder, those of earlier passes and of other runners too."""
        tables = [kept_table(path) for path in sorted(glob.glob(os.path.join(self.args.menus_out, "*.json")))]
        text = summary_text([table for table in tables if "presses" in table and "name" in table])
        write_whole(os.path.join(self.args.menus_out, "summary.txt"), text)
        print(text, end="")


def play_pass(args):
    """Run the requested scripts or judge their saved tables and return the exit status.
    Checking scripts, printing commands and relinking the Windows program each
    stop after that task. When judging paths, return 0 only if every script
    has a result and none of the results reports a wrong step."""
    one_pass = Pass(args)
    if args.check:
        print("menus/run.py: %d scripts read with no problem" % len(one_pass.scripts))
        return 0
    if args.dry_run:
        for path, steps in one_pass.scripts:
            print(one_pass.path_run(path, steps).command_words())
        return 0
    if args.windows and args.plays:
        one_pass.build_windows()
        if args.relink:
            return 0
    if threading.current_thread() is threading.main_thread():
        signal.signal(signal.SIGTERM, stop_on_term)
    if args.plays:
        one_pass.play_on_free_ports()
    else:
        one_pass.play_paths(one_pass.scripts, screen_names())
    if one_pass.results:
        one_pass.write_summary()
    good = sum(not table["wrong"] for table in one_pass.results)
    print("menus/run.py: this time %d of %d paths went as their scripts are written" % (good, len(one_pass.scripts)))
    return 0 if good == len(one_pass.scripts) else 1


def main(argv=None):
    args = arguments.parse(__doc__.split("\n\n")[0], argv)
    if args.clean:
        return subprocess.call([sys.executable, args.play, "--clean"] + (["--out", args.out] if args.out else []),
                               cwd=ROOT)
    try:
        problem = arguments.problem(args)
        if problem:
            raise Refused(problem)
        return play_pass(args)
    except Refused as why:
        print("\n".join("menus/run.py: " + line for line in str(why).split("\n")))
        return 1


if __name__ == "__main__":
    sys.exit(main())
