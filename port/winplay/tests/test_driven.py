"""Test how driven.py connects to the driver in port/play and records the running program's memory and handle use."""

import inspect
import os
import re
import subprocess
import sys
from types import SimpleNamespace
from unittest import mock

from winplay import driven as d
from winplay import drives, paths
from winplay.paths import ROOT, load_script
from winplay.tests.support import Skip, check, scratch_folder


@check
def driven_pieces():
    """Check that driven.py can use the driver from port/play and splits its script as port/play does.
    Check that every rule in driver_rules/ reaches the driver that plays. The view exposes the latest
    readings while the sampler keeps two samples."""
    if not os.path.isfile(d.DRIVER):
        raise Skip("port/play/drive.py is not there")
    driver = load_script("winplay_driven_driver", d.DRIVER)
    play = load_script("winplay_driven_play", os.path.join(os.path.dirname(d.DRIVER), "run.py"))
    for name in ("begin", "sample", "end", "parse_opts", "WATCHES", "Beside"):
        assert hasattr(driver, name), "port/play/drive.py has no %s" % name
    script = os.path.join(os.path.dirname(d.DRIVER), "scripts", "tutorial.txt")
    assert d.followed_text(play, None, ["fight=0"], None)[1:] == ([], ["fight=0"])
    first, lines, opts = d.followed_text(play, script, [], "easy")
    assert lines and opts == ["menus=new:easy"], (len(lines), opts)
    two = os.path.join(os.path.dirname(script), "split-campaign.txt")       # (a campaign for two: the lobby's own way, both gamepads)
    for kept, way in ((False, "shared"), (True, "shared-kept")):
        got = d.followed_text(play, two, [], "easy", kept)[1:]
        assert got == ([], ["menus=%s:easy" % way]), got
    for players in ("2", "4"):                  # (the four-player run sets the campaign player count)
        said = subprocess.run([sys.executable, d.__file__, "--dry-run", "--script", "split-campaign", "--opt", "players=" + players,
                               "--data", "d", "--xbe", "x"], capture_output=True, text=True, check=True).stdout
        assert ("HALO2_PORT_CAMPAIGN_PLAYERS=4" in said) == (players == "4") and "menus=shared" in said, said
    with scratch_folder() as folder:
        followed, log, held = (os.path.join(folder, n) for n in ("followed.txt", "drive.log", "held.txt"))
        for path, text in ((followed, first), (held, "\n".join(lines) + "\n")):
            with open(path, "w") as f:
                f.write(text)

        class Sampler:
            watches, samples, watched, every = [("a", None), ("b", None)], [], [], 0.12

            def take(self, read_mem, seconds, pid):
                self.samples.append((seconds, None, (int(seconds * 30), [])))
                self.watched.append((seconds, [seconds, None]))

            def add_watches(self, specs, seconds):
                return ()

        view = d.View(Sampler(), ["--script", followed, "--log", log, "--held", held] + [
            w for o in opts for w in ("--opt", o)])
        d.with_our_rules(driver)
        driver.begin(view)
        made = driver.BESIDE[0].get()
        assert all(isinstance(made, rule) for rule in d.RULES), "a rule finds no hold: %s" % (type(made).__mro__,)
        assert driver.BESIDE[0].get() is made, "made anew with no file changed"
        for rule in d.RULES:
            hides = [n for n in vars(rule) if n[:2] != "__" and hasattr(driver.Driver, n) and n not in rule.USES]
            assert not hides, "%s stands before what it does not name: %s" % (rule.__name__, hides)
            for changed in re.findall(r"self\.o = dict\((.*)\)", inspect.getsource(rule)):
                unknown = set(re.findall(r"(\w+)=", changed)) - set(made.o)
                assert not unknown, "%s sets what is no option of the driver: %s" % (rule.__name__, unknown)
        assert made.parts.watches.WATCHES is type(made).sample.__globals__["watches"].WATCHES, "another copy's modules"
        assert driver.WATCHES.count("g_tag_instances") == 1, "arms.py cannot find a weapon's definition"
        driver.end(view)
        with open(log) as f:
            assert "the driver plays with %s\n" % ", ".join(rule.__name__ for rule in d.RULES) in f.read(), \
                "the log does not name the rules"
        for i in range(50):
            view.take(None, i / 10.0, 7, ["a line"] if i == 49 else [])
        assert view.reads == {"a": 4.9, "b": None} and view.scripts == (147, []) and view.pid == 7, view.reads
        assert view.errors == ["a line"] and view.tick == 147 and len(view.sampler.samples) == 2, view.tick
    return "%d watches, %d lines held" % (len(driver.WATCHES), len(lines))


@check
def driven_record():
    """Check that the recorder writes a row of process memory and handle measurements at each interval
    and one on request when stopped by hand. It writes no row for a process that has exited."""
    with scratch_folder() as folder, mock.patch.object(d, "read_room", lambda pid: (1200, 1777)):
        path = os.path.join(folder, "held.tsv")
        record = d.Record(path, 600)
        for second in (0.0, 1.0, 599.9, 600.0, 900.0, 1200.5):
            record.poll(os.getpid(), second)
        record.poll(os.getpid(), 1300.0, True)
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
        assert rows[0] == list(d.RECORD_HEAD) and [r[0] for r in rows[1:]] == ["0.0", "600.0", "1200.5", "1300.0"], rows
        assert all(len(r) == len(d.RECORD_HEAD) and int(r[1]) > 0 and r[3:5] == ["1200", "1777"] and int(r[5]) > 2 and
                   int(r[6]) > 0 for r in rows[1:]), rows
        gone = subprocess.Popen([sys.executable, "-c", ""])
        gone.wait()
        record.poll(gone.pid, 2000.0)
        assert len(record.rows) == 4, "a row for a process that is gone"
    return "4 rows of %d columns" % len(d.RECORD_HEAD)


@check
def driven_harm():
    """Check that a run's account says how many ticks it credited to the invulnerability mark. Scenes, times without a unit
    and the jump of the game's clock at a set back do not count."""
    class Watches:
        UNIT, SCENE = "unit->", "scene"

    hurt, unhurt = 0x0002, 0x0082
    for looks, words in (
            ([(100, hurt, 0), (104, hurt, 0), (110, hurt, 0)], "could be hurt in all of its 10 ticks"),
            ([(100, unhurt, 0), (104, unhurt, 0), (110, hurt, 0)], "invulnerability mark in 4 of its 10 ticks"),
            ([(100, unhurt, 1), (104, unhurt, 1), (106, hurt, 0), (108, hurt, 0)], "could be hurt in all of its 2 ticks"),
            ([(100, hurt, 0), (104, None, 0), (108, unhurt, 0), (9000, unhurt, 0), (200, unhurt, 0), (203, unhurt, 0)],
             "in 3 of its 3 ticks"),
            ([(None, hurt, 0), (5, hurt, 0)], "all of its 0 ticks")):
        harm = d.Harm(Watches)
        for tick, flags, scene in looks:
            harm.look({"unit->" + d.DAMAGE_FLAGS: flags, "scene": scene}, tick)
        assert words in harm.words(), (looks, harm.words())


@check
def driven_stops():
    """Check that a run's account names a crash and a stop at a missing function, and flags either as a crash."""
    for stop in ("port windows: crash: exception 0xc0000005 at 0x00401263 (image base 0x00400000)",
                 "port link: missing platform: void example_call(void) [?example_call@@YAXXZ]", None):
        run = SimpleNamespace(
            args=SimpleNamespace(name="n", library="msvcrt", tag="t"), took=[], second=3.0, opts=[], ended=None,
            view=SimpleNamespace(tick=None), harm=d.Harm(SimpleNamespace(UNIT="unit->", SCENE="scene")),
            record=SimpleNamespace(rows=[]),
            reader=SimpleNamespace(lines=[(0, "port link: a word of the start")] + ([(1, stop)] if stop else [])))
        lines, crashed = d.Sitting.account(run, 3)
        assert crashed == bool(stop) and [text for text in lines if text.startswith("crash: ")] == (
            ["crash: " + stop] if stop else []), lines


@check
def play_is_only_read():
    """port/play's files are used as they are: loading them leaves nothing behind in port/play, and the scripts the harness
    names are there."""
    cache = os.path.join(ROOT, "port", "play", "__pycache__")
    before = sorted(os.listdir(cache)) if os.path.isdir(cache) else None
    play = paths.load_play()
    for name in ("read_script", "find_script", "FrameKeeper", "picture_counts", "frame_note_number", "MapLetters",
                 "game_path", "file_result", "bmp_pixels", "copy_saves"):
        assert hasattr(play, name), "port/play/run.py has no %s" % name
    assert play.folders.SAVES_DRIVES == drives.SAVES_DRIVES
    assert (sorted(os.listdir(cache)) if os.path.isdir(cache) else None) == before, "loading it wrote into port/play"
    for script in ("campaign", "campaign-slow", "title"):
        assert os.path.isfile(play.find_script(script)), script
    return "10 names, 3 scripts"
