"""The driver beside a run: run.py --drive's command, the script handed over, and what link.py calls."""
import importlib.util
import json
import os
import shutil
import types
from unittest.mock import patch

import run
from driver import beside, watches
from harness import outcome, script_copy
from tests.common import HERE, ROOT, capture, check, check_rejected, line, load_drive, refused, scratch


@check
def driver_dry_run():
    """link.py gets the driver as its sample module, with the run's own copy of the script, the watches and the
    options; a dry run writes none of the files. The driver replaces the 22 steps that tutorial.txt has between its
    hand-over marks: 4 for volume 5, 14 for volume 0 and 4 for volume 3."""
    out = os.path.join(scratch(), "drive-dry")
    code, text = capture(["--script", "tutorial", "--name", "drv", "--seconds", "90", "--out", out, "--drive",
                          "--drive-opt", "charge=2", "--dry-run"])
    assert code == 0
    words = line(text, "command: ").split()
    assert os.path.samefile(words[1], os.path.join(ROOT, "port", "link.py"))
    own = words[words.index("--sample-module") + 1:]
    assert os.path.samefile(own[0], run.DRIVE) and words.count("--sample-module") == 1
    followed = own[own.index("--script") + 1]
    assert followed == os.path.join(out, "drv", "followed.txt")
    assert words[words.index("--pad-script") + 1] == followed, "the runtime must follow the run's copy"
    for word, given in (("--opt", "charge=2"), ("--log", os.path.join(out, "drv", "drive.log")),
                        ("--held", os.path.join(out, "drv", "held.txt"))):
        assert own[own.index(word) + 1] == given, own
    assert words[words.index("--sample") + 1] == str(run.DRIVE_SAMPLE) == "0.12"
    assert words.count("--watch") == len(load_drive().WATCHES)
    assert "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1" in line(text, "run environment: ")
    drive = json.loads(line(text, "settings: "))["drive"]
    assert drive["opts"] == ["charge=2", "menus=new"] and drive["replaced"] == 22 and drive["held"] > 100, drive
    assert not os.path.exists(followed), "a dry run writes no file"


@check
def driver_dry_run_for_more_players():
    """Checks that a dry run shows HALO2_PORT_CAMPAIGN_PLAYERS set to three or four for that many players
    but does not show it set to two for two players."""
    for players in ("2", "3", "4"):
        _, text = capture(["--script", "split-campaign", "--name", "drv", "--out", os.path.join(scratch(), "drive-dry"),
                           "--drive", "--drive-opt", "players=" + players, "--dry-run"])
        told = "HALO2_PORT_CAMPAIGN_PLAYERS=" + players in line(text, "run environment: ")
        assert told == (players != "2"), text


@check
def driver_refused():
    """Checks that run.py rejects --drive without a script, driver options without --drive, an unknown driver
    option and a second sample module."""
    out = os.path.join(scratch(), "drive-refused")
    for bad in (["--drive"], ["--script", "campaign", "--drive-opt", "cell=2"],
                ["--script", "tutorial", "--drive", "--drive-opt", "nothing=1"],
                ["--script", "tutorial", "--drive", "--link-arg=--sample-module=x.py"]):
        refused(["--name", "drv", "--out", out, "--dry-run", *bad])


@check
def hand_over_marks():
    """The marks between which the driver takes over come in pairs; a script without them stays whole."""
    begins, ends = script_copy.HAND_OVER + "\n", script_copy.GIVEN_BACK + "\n"
    check_rejected(script_copy.drive_cut, (begins + "+1t stick left 0 0\n", ends + begins, begins + begins + ends))
    assert script_copy.drive_cut("1 press a-button\n") == ("1 press a-button\n", [], 0)


@check
def beside_words():
    """Check how the driver parses the arguments from link.py.
    It collects repeated --opt values and accepts a missing --held.
    It rejects a missing --log, an option without a value and an unknown option."""
    assert beside.split_words(["--script", "S", "--log", "G", "--opt", "a=1", "--opt", "b=2"]) == {
        "--script": "S", "--log": "G", "--held": None, "--opt": ["a=1", "b=2"]}
    check_rejected(beside.split_words, (["--script", "S"], ["--script", "S", "--log"],
                                        ["--script", "S", "--log", "G", "--watch", "x"]))


class BesideRun:
    """Simulate link.py's calls to a copy of drive.py. Pass this object as link.py's view of the run.
    Loading the driver clears the driver and planner packages from sys.modules."""

    def __init__(self, name):
        self.folder = os.path.join(scratch(), name)
        os.makedirs(self.folder)
        self.driver_file = os.path.join(self.folder, "drive.py")
        shutil.copy(os.path.join(HERE, "drive.py"), self.driver_file)
        for part in beside.PARTS:
            shutil.copytree(os.path.join(HERE, part), os.path.join(self.folder, part),
                            ignore=shutil.ignore_patterns("__pycache__"))
        with open(self.file("held"), "w") as f:
            f.write("+1t stick left 0 0\n")
        spec = importlib.util.spec_from_file_location("play_beside_test", self.driver_file)
        self.module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.module)
        self.words = ["--script", self.file("script"), "--log", self.file("log"), "--held", self.file("held"),
                      "--opt", "cell=2"]
        self.errors, self.reads, self.scripts, self.seconds = [], {watches.VOLUMES: 3}, None, 1.0
        self.sampler, self.pid, self.grown = types.SimpleNamespace(chains="all"), None, []
        self.module.begin(self)
        self.beside = self.module.BESIDE[0]

    def file(self, name):
        return os.path.join(self.folder, name)

    def watch(self, *specs):
        """Record the requested watches and report the first as unreadable."""
        self.grown.append(specs)
        return [specs[0]]

    def sample(self):
        self.module.sample(self)
        return self.beside.driver

    def change_driver(self, text, stamp):
        """Append text to drive.py and set its modification time to stamp to trigger a reload."""
        with open(self.driver_file, "a") as f:
            f.write(text)
        os.utime(self.driver_file, (stamp, stamp))

    def log(self):
        """End the simulated run, close the driver's log and return its contents."""
        self.module.end(self)
        with open(self.file("log")) as f:
            return f.read()


@check
def beside_a_sample():
    """A sample's readings and the script's lines that the runtime has made come to the driver. Its samples ask for the
    call chains of the game's own thread only. A line that the runtime still waits on is not made."""
    r = BesideRun("beside-sample")
    r.errors = ["port runtime: gamepad script: 8.00 s (line 3): start-button down", "another line",
                "port runtime: gamepad script: 38.00 s (line 4): still waits for screen 0x6 (no screen is in front)"]
    r.scripts = 77, []
    d = r.sample()
    assert r.beside.made == 3 and d.made_line == 3 and d.o["cell"] == 2.0 and r.sampler.chains == "main"
    assert d.held == ["+1t stick left 0 0"] and d.s["newest_tick"] == 77, d.s
    assert "drive.py loaded\n" in r.log()


@check
def beside_tells_what_was_left_out():
    """The driver logs the first five rejected lines and every hundredth, with the line number and reason."""
    r = BesideRun("beside-left-out")
    why = "line 7: a stick's position is two numbers from -1 to 1"
    r.errors = ["port runtime: gamepad script: /a/followed.txt, %s; left out\n" % why]
    r.sample()
    logged = r.log()
    assert "the runtime left out %s (1 so far)" % why in logged, logged


@check
def beside_loaded_again():
    """Reloading preserves both players' state, gives the second player the new driver's log and requests
    the watches just once."""
    r = BesideRun("beside-again")
    r.errors = ["port runtime: gamepad script: 8.00 s (line 3): start-button down"]
    first = r.sample()
    first.s["kept"] = 5
    was = first.make_followers()[0]
    was.trail, was.falls = [(1.0, 2.0, 3.0)], 4
    was.last_tick, was.boarding = 120, {"handle": 7, "step": "held"}
    r.change_driver("\nMARK = 1\n", 1)
    r.errors, r.seconds = [], 2.0
    second = r.sample()
    assert second is not first and second.s["kept"] == 5 and r.beside.made == 3
    now = second.make_followers()[0]
    assert now is not was and (now.trail, now.falls) == ([(1.0, 2.0, 3.0)], 4), vars(now)
    assert now.last_tick == 120 and now.boarding == {"handle": 7, "step": "held"}, vars(now)
    assert now.log == second.log != was.log, vars(now)
    r.sample()
    r.sample()
    assert r.grown == [tuple(r.module.WATCHES)], len(r.grown)
    logged = r.log()
    assert "drive.py loaded again\n" in logged, logged
    assert "%d watches asked for; not to be read: 1\n" % len(r.module.WATCHES) in logged, logged


@check
def beside_keeps_failures_out():
    """A failed reload leaves the old driver running. Of seven failed samples, all seven count and the first
    five go to the log."""
    r = BesideRun("beside-fails")
    good = r.sample()
    r.change_driver("this does not load\n", 2)
    assert r.sample() is good
    good.sample = None
    for _ in range(7):
        r.sample()
    logged = r.log()
    assert "did not load" in logged and logged.count("the driver failed at") == 5, logged[-2000:]
    assert r.beside.failures == 7


@check
def driver_lines_of_the_log():
    """The report has the goals of the driver's log, without its status lines."""
    log = os.path.join(scratch(), "drive.log")
    with open(log, "w") as f:
        f.write("drive: 1.0 s tick 3 volumes 7 pos - goal -\ndrive: 9.0 s t20: goal 27 done (inside 120 ticks)\n")
    assert outcome.driver_lines(log) == ["9.0 s t20: goal 27 done (inside 120 ticks)"]


@check
def script_read_once():
    """Check that a dry run with the driver opens the original script only once."""
    path = run.find_script("tutorial")
    with patch("builtins.open", wraps=open) as opened:
        code, _ = capture(["--script", "tutorial", "--drive", "--dry-run"])
    assert code == 0
    assert sum(call.args[0] == path for call in opened.call_args_list) == 1


@check
def watches_wait_for_reload():
    """Watches from reloading take precedence and leave a level's requests for the next sample."""
    asked = []
    view = types.SimpleNamespace(watch=lambda *words: asked.append(words))
    run_beside = beside.Beside({"--log": os.path.join(scratch(), "watches.log"), "--held": None}, None)
    with run_beside.log:
        run_beside.grow(view)
        run_beside.wanted = ["reload"]
        run_beside.driver = types.SimpleNamespace(s={"watch_more": ["level"]})
        run_beside.grow(view)
        assert run_beside.wanted is None and "watch_more" in run_beside.driver.s
        run_beside.grow(view)
        run_beside.grow(view)
    assert asked == [("reload",), ("level",)]
