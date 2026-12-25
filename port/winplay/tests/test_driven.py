"""port/winplay/tests/test_driven.py: driven.py's join to port/play's driver, and its table of what the program holds."""

import os
import subprocess
import sys

from winplay import driven as d
from winplay import drives, paths
from winplay.paths import ROOT, load_script
from winplay.tests.support import Skip, check, scratch_folder


@check
def driven_pieces():
    """port/play's driver has what the bridge uses of it, its script is cut as port/play's own runs cut it, the presses for
    the screens of an online image and the rules of driver_rules/ reach the copy of the driver that plays (but for the two
    of the last level's end, which leave a driver with a flight of its own as it is), and the view holds the newest reading
    only."""
    if not os.path.isfile(d.DRIVER):
        raise Skip("port/play/drive.py is not there")
    driver = load_script("winplay_driven_driver", d.DRIVER)
    play = load_script("winplay_driven_play", os.path.join(os.path.dirname(d.DRIVER), "run.py"))
    for name in ("begin", "sample", "end", "parse_opts", "WATCHES", "Beside"):
        assert hasattr(driver, name), "port/play/drive.py has no %s" % name
    script = os.path.join(os.path.dirname(d.DRIVER), "scripts", "tutorial.txt")
    assert d.followed_text(play, driver, None, ["fight=0"], None)[1:] == ([], ["fight=0"])
    first, lines, opts = d.followed_text(play, driver, script, [], "easy")
    ours = "MENUS" in vars(driver)
    assert lines and (not ours or opts == ["menus=new:easy"]), (len(lines), opts)
    two = os.path.join(os.path.dirname(script), "split-campaign.txt")       # (a campaign for two: the lobby's own way, both gamepads)
    if ours and os.path.isfile(two):
        assert d.followed_text(play, driver, two, [], "easy")[1:] == ([], ["menus=shared:easy"]), d.followed_text(play, driver, two, [], "easy")[1:]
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
            w for o in opts for w in ("--opt", o)], folder)
        if ours:
            d.with_our_rules(driver)
            driver.begin(view)
            made = driver.BESIDE[0].get()
            without = {rule.__name__ for rule in d.RULES if not isinstance(made, rule)}
            assert without == {"Flight", "LastFight"}, "a rule finds no hold: %s" % (without,)
            assert type(driver.BESIDE[0].get()) is type(made), "the rules put in twice"
            for rule in d.RULES:
                hides = [n for n in vars(rule) if n[:2] != "__" and hasattr(driver.Driver, n) and n not in rule.USES]
                assert not hides, "%s stands before what it does not name: %s" % (rule.__name__, hides)
            table = type(made).menus.__globals__["MENUS"]
            assert set(d.ONLINE_MENUS) <= set(table) and table is not driver.MENUS, "the press is not in the playing copy"
            assert driver.WATCHES.count("g_tag_instances") == 1, "arms.py cannot find a weapon's definition"
            driver.end(view)
        for i in range(50):
            view.take(None, i / 10.0, 7, ["a line"] if i == 49 else [])
        assert view.reads == {"a": 4.9, "b": None} and view.scripts == (147, []) and view.pid == 7, view.reads
        assert view.errors == ["a line"] and view.number == 50 and len(view.sampler.samples) == 2, view.number
    return "%d watches, %d lines held" % (len(driver.WATCHES), len(lines))


@check
def driven_record():
    """A row of what a program holds every so many seconds and one as the run ends, for a process that is there and one that
    is not."""
    with scratch_folder() as folder:
        path = os.path.join(folder, "held.tsv")
        record = d.Record(path, 600, lambda pid: (1200, 1777))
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
def play_is_only_read():
    """port/play's files are used as they are: loading them leaves nothing behind in port/play, and the scripts the harness
    names are there."""
    cache = os.path.join(ROOT, "port", "play", "__pycache__")
    before = sorted(os.listdir(cache)) if os.path.isdir(cache) else None
    play = paths.load_play()
    for name in ("read_script", "find_script", "FrameKeeper", "frame_numbers", "frame_note_number", "MapLetters",
                 "game_path", "file_result", "bmp_pixels", "copy_saves"):
        assert hasattr(play, name), "port/play/run.py has no %s" % name
    assert play.folders.SAVES_DRIVES == drives.SAVES_DRIVES
    assert (sorted(os.listdir(cache)) if os.path.isdir(cache) else None) == before, "loading it wrote into port/play"
    for script in ("campaign", "campaign-slow", "title"):
        assert os.path.isfile(play.find_script(script)), script
    return "10 names, 3 scripts"
