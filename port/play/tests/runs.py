"""Check run.py: the command it makes, the run it watches, and what it keeps.

Start with dry_run_command for the command, and with whole_run for a run against a stand-in for link.py.
The later checks cover how a run ended, the player's executable, which no kept file may name, the locks of two runs
at once, and the port bases of copies on one machine."""
import argparse
import contextlib
import functools
import itertools
import json
import multiprocessing
import os
import re
import signal
import struct
import subprocess
import sys
import time
from unittest.mock import patch

import test_discs
from harness import folders, launch, map_letters, network, outcome, pad_script, report
from tests.common import HERE, ROOT, capture, check, line, refused, scratch
from tests.stand_in_links import FAKE_LINK, HANGING_LINK, QUICK_LINK, StandIn


def dry_run(name, *more):
    """A dry run: (its command's words, its environment, its settings, all it printed)."""
    code, text = capture(["--name", name, "--out", os.path.join(scratch(), "dry"), "--dry-run", *more])
    assert code == 0, text
    return line(text, "command: ").split(), line(text, "run environment: "), json.loads(line(text, "settings: ")), text


@check
def dry_run_command():
    """link.py's command for a run, with the kept script, a scratch root of the run's own, and the trace and the frames
    asked for."""
    words, _, settings, text = dry_run("dry", "--script", "campaign", "--seconds", "90", "--every", "5",
                                       "--define", "X=1")
    assert os.path.samefile(words[1], os.path.join(ROOT, "port", "link.py"))
    for a, b in (("--run", "90"), ("--tag", "play-dry"), ("--define", "X=1"),
                 ("--compiler", "clang"), ("--port-opt", "3"),
                 ("--port-root", os.path.join(scratch(), "dry", "dry", "root"))):
        assert words[words.index(a) + 1] == b, (a, words)
    assert {"--reuse", "--frame", "--trace-files"} <= set(words), words
    script = words[words.index("--pad-script") + 1]
    assert os.path.samefile(script, os.path.join(pad_script.SCRIPTS, "campaign.txt"))
    assert settings["steps"] == len(pad_script.read_script(script)[0])
    assert line(text, "display settings: ").startswith("taken out")


@check
def dry_run_data():
    """d: is the player's folder where one is given, and nothing where none is; one without maps is refused."""
    words, env, settings, _ = dry_run("none")
    assert "HALO2_PORT_DRIVE_D" not in env and "HALO2_PORT_GRAPHICS=vulkan" in env and settings["data"] is False
    data = os.path.join(scratch(), "data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    words, env, _, _ = dry_run("data", "--data", data, "--graphics", "software", "--no-trace")
    assert "HALO2_PORT_DRIVE_D=(the data folder)" in env and "GRAPHICS" not in env, env
    assert "--trace-files" not in words and "--frame" not in words, words
    refused(["--name", "bad", "--out", os.path.join(scratch(), "dry"), "--data", scratch(), "--dry-run"])


@check
def dry_run_disc_image():
    """The image of a disc does for d: as a folder does, a whole disc's too, and its films are found. One without maps, a cut
    one and any other file are refused."""
    image = os.path.join(scratch(), "made-up.iso")
    disc = {name: data for name, data in test_discs.game_files().items() if "?" not in name}   # (tools/xiso_extract.py refuses it)
    for begin in (0, test_discs.WHOLE_DISC):
        test_discs.make_image(image, disc, begin)
        _, env, settings, _ = dry_run("image", "--data", image, "--script", "campaign-timed")
        assert "HALO2_PORT_DRIVE_D=(the data folder)" in env and settings["data"] and settings["film_taps_added"], (env, settings)
    test_discs.make_image(image, {name: data for name, data in disc.items() if not name.endswith(".bik")})
    assert dry_run("image", "--data", image, "--script", "campaign-timed")[2]["film_taps_added"] is False
    out = ["--name", "bad", "--out", os.path.join(scratch(), "dry"), "--data", image, "--dry-run"]
    test_discs.make_image(image, {"default.xbe": disc["default.xbe"]})
    refused(out, "no image of the game's disc and no folder with a maps folder")
    test_discs.make_image(image, disc)
    os.truncate(image, 40 * test_discs.SECTOR + 10)
    refused(out, "no image of the game's disc")
    with open(image, "wb") as f:
        f.write(b"a film" * 1000)
    refused(out, "no image of the game's disc")


@check
def dry_run_film_taps():
    """Only a timed title press gets film taps, even when other edits change the script."""
    data = os.path.join(scratch(), "film-data")
    os.makedirs(os.path.join(data, "maps"))
    with open(os.path.join(data, "maps", "test.bik"), "w"):
        pass
    for script, options, added in (("campaign", ["--difficulty", "easy"], False),
                                   ("campaign-timed", [], True),
                                   ("tutorial", ["--drive"], False),
                                   ("tutorial", ["--drive", "--menus", "timed"], True)):
        _, _, settings, _ = dry_run("film", "--data", data, "--script", script, *options)
        assert settings["film_taps_added"] is added, (script, options, settings)


@check
def dry_run_without_a_limit():
    """With no time limit link.py's run gets one it never reaches; one below 0 is refused."""
    words, _, _, _ = dry_run("long", "--script", "main-menu", "--seconds", "0")
    assert int(words[words.index("--run") + 1]) == launch.NO_LIMIT_SECONDS >= 10 ** 8
    refused(["--name", "bad", "--out", os.path.join(scratch(), "dry"), "--seconds", "-1", "--dry-run"])


@check
def dry_run_passes_on():
    """A run setting and a link.py option given on the command line are shown, kept with the run and told in its
    report."""
    words, env, settings, _ = dry_run("more", "--env", "PORT_ONLINE_ADDRESS=127.0.0.1", "--link-arg=--online-native")
    assert "--online-native" in words and "PORT_ONLINE_ADDRESS=127.0.0.1" in env
    assert settings["env"] == ["PORT_ONLINE_ADDRESS=127.0.0.1"] and settings["link_args"] == ["--online-native"]
    text = report.report_text(settings, {}, [])
    assert "run settings PORT_ONLINE_ADDRESS=127.0.0.1; link.py options --online-native" in text


def run_options(**more):
    """The options that a run's environment is made from."""
    return argparse.Namespace(**dict(dict(data=None, graphics="vulkan", env=[], keep_display=False, xbe=None,
                                          cache=None), **more))


@contextlib.contextmanager
def environment(name, value):
    """An environment variable for as long as a check wants it."""
    saved = os.environ.get(name)
    os.environ[name] = value
    try:
        yield
    finally:
        del os.environ[name]
        if saved is not None:
            os.environ[name] = saved


@check
def display_kept_when_asked():
    """The display settings stay out of the run's environment but with --keep-display."""
    with environment("DISPLAY", ":99"):
        assert "DISPLAY" not in launch.run_environment(run_options())
        assert launch.run_environment(run_options(keep_display=True))["DISPLAY"] == ":99"


# ---- whole runs, against a stand-in for link.py


def is_gone(pid, seconds=5.0):
    """Whether a process ends within so long; one that does not is ended."""
    for _ in range(int(seconds / 0.05)):
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return True
        time.sleep(0.05)
    os.kill(pid, signal.SIGKILL)
    return False


@functools.lru_cache(maxsize=None)
def whole_run():
    """Make a run with frames kept by number and by second, and return (its StandIn, what report.json holds).
    The press stands on line 6 of the script, as the start-button rows of the stand-in's run.txt say."""
    s = StandIn("whole", FAKE_LINK)
    script = os.path.join(s.work, "pad.txt")
    with open(script, "w") as f:
        f.write("# port/play/scripts/pad.txt: test\n\n\n\n\n8 press start-button 3  # title screen\n")
    code, _ = s.run("w", "--script", script, "--seconds", "5", "--frames", "3,7", "--at", "2.5", "--png",
                    "--data", s.data)
    assert code == 0
    return s, json.loads(s.read(s.file("w", "report.json")))


@check
def whole_run_frames():
    """The frames by number and by second, each with its size and a PNG copy; the scratch root deleted, d: passed on."""
    s, rep = whole_run()
    assert s.seen()["drive"] == s.data and s.seen()["graphics"] == "vulkan"
    assert not os.path.exists(s.file("w", "root")), "the scratch root was left"
    kept = [f["number"] for f in rep["frames"]]
    assert 0 < len(kept) <= 4 and kept[0] >= 3 and any(n >= 7 for n in kept), kept
    for f in rep["frames"]:
        assert f["size"] == "8 x 6" and f["pixels"] == 48
        path = os.path.join(ROOT, f["file"])
        assert os.path.exists(path)
        with open(path[:-4] + ".png", "rb") as png:
            head = png.read(24)
        assert head[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", head[16:24]) == (8, 6)


@check
def whole_run_stop():
    """How far it came, and where it stopped: the function, its offset and source, and the call chain."""
    s, rep = whole_run()
    reached, stop = rep["summary"]["reached"], rep["summary"]["stop"]
    assert (reached["frames"], reached["frames_last_changed"], reached["draw calls"]) == (12, 2.5, 40), reached
    assert stop["signal"] == 11 and stop["what"] == "a write at address 0x10", stop
    assert stop["at"]["function"] == "physlib_island_solve_constraints" and stop["at"]["offset"] == "0x2d", stop
    assert stop["at"]["source"] == "src/physics_library/constraints/physlib_island_constraint_solver.cpp", stop
    assert [c["function"] for c in stop["chain"]] == ["function_3193c0",
                                                      "c_physlib_island_integrator::physlib_island_integrate"], stop
    told = s.read(s.file("w", "report.txt"))
    assert "physlib_island_solve_constraints+0x2d (src/physics_library/constraints/physlib_island_constraint_solver.cpp)" in told, told
    assert os.path.exists(s.file("w", "script-bodies.txt")), "script-bodies.txt not kept"


@check
def whole_run_gamepad():
    """Each step with its screen and second; one timed in the game's reads keeps its read, one on its ticks or levels
    its tick and level, one of another pad its pad."""
    stick, centered = outcome.pressed("right stick -0.50 0.00\n")
    assert stick == "right stick -0.50 0.00" and centered("right stick 0 0") and not centered("left stick 0 0")
    s, rep = whole_run()
    first, _, by_read, by_tick, by_level = rep["summary"]["gamepad"]
    assert first["note"] == "title screen" and first["run second"] == 8.4 and "read" not in first, first
    assert (by_read["line"], by_read["read"], by_read["run second"]) == (7, 61, 12.5), by_read
    assert [by_tick[k] for k in ("line", "tick", "level", "pad", "what", "run second")] == [
        9, 525, 3, 2, "a-button tap", 13.5], by_tick
    assert [by_level[k] for k in ("line", "tick", "level", "what")] == [8, 0, 3, "mark"], by_level
    assert "pad" not in by_level, by_level
    told = s.read(s.file("w", "report.txt"))
    assert "pad 2: a-button tap" in told and "tick 525 of level 3" in told, told


@check
def whole_run_files():
    """The files the game opened, the maps by their letters only, which stay with them from run to run."""
    s, rep = whole_run()
    files = rep["summary"]["files"]
    paths = [report.game_path(f) for f in files]
    assert paths[:2] == ["d:\\maps\\[map A]", "d:\\maps\\[map B]"], paths
    assert paths[4] == "z:\\cache000.map", "the game's own cache partition keeps its name"
    assert report.file_result(files[2]) == "opened 0, failed 1 (ENOENT)"
    assert report.file_result(files[3]) == "opened 1 time, 1 for writing [folder]"
    assert report.file_result(files[4]) == "opened 1 time, 1 for writing"
    told = s.read(s.file("w", "report.txt")) + json.dumps(rep)
    assert "secret_name" not in told and "other_secret" not in told, "a map file named in the report"
    letters = map_letters.MapLetters(os.path.join(s.play, "map-letters.tsv"))
    assert letters.letter("maps/other_secret.map") == "map B" and letters.letter("x/new.map") == "map C"


@check
def report_written_again():
    """--report-only writes the report again from the kept files; --clean deletes frames and roots, and no report."""
    s = StandIn("again", QUICK_LINK)
    assert s.run("w", "--seconds", "3", "--no-data", "--frames", "1")[0] == 0
    code, text = s.run("w", "--report-only")
    assert code == 0 and "physlib_island_solve_constraints" in text, text
    assert os.path.exists(s.file("w", "frames")) and folders.clean(s.play) >= 1
    assert not os.path.exists(s.file("w", "frames")) and os.path.exists(s.file("w", "report.txt"))


@check
def report_after_reusing_a_name():
    """A previous driver's script must not supply notes for a run that used a different script."""
    s, report = whole_run()
    for name in ("followed.txt", "script.txt"):
        with open(s.file("w", name), "w") as old:
            old.write("\n" * 5 + "8 press start-button 3  # stale note\n")
    assert s.run("w", "--report-only")[0] == 0
    steps = json.loads(s.read(s.file("w", "report.json")))["summary"]["gamepad"]
    assert steps == report["summary"]["gamepad"] and steps[0]["note"] == "title screen", steps


@check
def harness_stopped():
    """run.py stopped from outside (SIGTERM) stops link.py and the run it started, and deletes the scratch root with
    the drive folders in it."""
    s = StandIn("stopped", HANGING_LINK)
    process, child = s.start("s", "--no-data", "--seconds", "300")
    assert os.path.isdir(s.file("s", os.path.join("root", "z")))
    process.send_signal(signal.SIGTERM)
    process.wait(60)
    assert is_gone(child), "the run's child outlived the stopped harness"
    assert not os.path.exists(s.file("s", "root")), "the scratch root was left"


@check
def link_interrupted():
    """An interrupt of link.py ends a run early, with its report and its saves: link.py has written its files and
    answers 130. (Of run.py itself it leaves neither.)"""
    s = StandIn("interrupted", QUICK_LINK +
                "open(os.path.join(root, 'u', 'made-up.bin'), 'w').close()\nsys.exit(130)\n")
    code, text = s.run("i", "--no-data", "--seconds", "300", "--keep-saves", "early")
    assert code == 0 and "stopped from outside" not in text, text
    assert os.path.exists(s.file("i", "report.txt")) and not os.path.exists(s.file("i", "root")), text
    assert os.path.exists(os.path.join(s.play, "saves", "early", "u", "made-up.bin")), text


@check
def harness_link_makes_no_run():
    """link.py ends with no run made (a wrong option, a link that failed) where an earlier run left its files in the
    tag's folder: the report says so with link.py's last lines, not the earlier run's outcome."""
    s = StandIn("norun", "print('a link that failed: words of its own')\n")
    tag = os.path.join(s.port_out, "t")
    os.makedirs(os.path.join(tag, "run"))
    with open(os.path.join(tag, "run.txt"), "w") as f:
        f.write("an earlier run's own words\n")
    os.utime(os.path.join(tag, "run.txt"), (1.0, 1.0))
    code, text = s.run("n", "--seconds", "5", "--no-data")
    told = s.read(s.file("n", "report.txt"))
    assert code == 1 and "made no run" in told and "words of its own" in told and "earlier run" not in told, told
    assert "made no run" in text and not os.path.exists(s.file("n", "root")), text
    refused(["--name", "n", *s.words, "--report-only"], "no run.txt", "--name")
    assert s.read(s.file("n", "report.txt")) == told
    assert s.run("n", "--seconds", "5", "--no-data")[0] == 1, "the name and the tag are not free again"
    # the run folder's time where there is none, and a folder that goes between two looks
    assert launch.folder_time(os.path.join(s.work, "nothing")) is None and launch.folder_time(tag) > 1.0


@check
def harness_own_fault():
    """An error of the harness's own stops link.py and what it started."""
    s = StandIn("fault", "import os, time\n"
                         "open(os.path.join(os.path.dirname(__file__), 'pid'), 'w').write(str(os.getpid()))\n"
                         "time.sleep(60)\n")
    kept, path = launch.folder_time, os.path.join(s.work, "pid")

    def failing(folder):
        if os.path.exists(path) and s.read(path):
            raise ValueError("a fault of the harness")
    launch.folder_time = failing
    try:
        s.run("n", "--seconds", "5", "--no-data")
        raise AssertionError("the harness's own fault was lost")
    except ValueError:
        pass
    finally:
        launch.folder_time = kept
    assert is_gone(int(s.read(path)), 0.1), "link.py still goes after the harness's fault"


@check
def ended_row():
    """run.txt's `ended` row (its kind in field 1, its words in field 2) gives the stop when no signal or missing
    function row does, in place of the summary line's words; the summary line's words stay the fallback for a run.txt
    without the row, and a signal row's stop keeps the ended row beside it. The report shows it."""
    work = os.path.join(scratch(), "ended")
    letters = map_letters.MapLetters(os.path.join(work, "letters.tsv"))

    def stop_of(name, rows, note):
        tag_dir = os.path.join(work, name)
        os.makedirs(tag_dir)
        with open(os.path.join(tag_dir, "run.txt"), "w") as f:
            f.write(note + "\n" + "".join("\t".join(r) + "\n" for r in rows))
        return outcome.summarize(tag_dir, letters)["stop"]
    note = "image-run.elf linked; the run ended by itself with status 3 after 9 s; 2 threads"
    s = stop_of("a", [("ended", "exit", "the program ended through exit with status 3 after 9 s")], note)
    assert s["text"] == "the program ended through exit with status 3 after 9 s", s
    assert s["ended"] == {"kind": "exit", "words": "the program ended through exit with status 3 after 9 s"}
    s = stop_of("b", [], note)
    assert s["text"] == "the run ended by itself with status 3 after 9 s" and "ended" not in s, s
    s = stop_of("c", [("signal", "11", "physlib_island_solve_constraints+0x2d (src/physics_library/constraints/physlib_island_constraint_solver.cpp)",
                       "a fault"),
                      ("ended", "signal", "signal 11 in the game's code")], note)
    assert s["signal"] == 11 and s["at"]["function"] == "physlib_island_solve_constraints", s
    assert s["ended"]["kind"] == "signal", s
    s = stop_of("d", [("ended", "time limit")], note)
    assert s["text"] == "time limit" and s["ended"]["words"] == "", s
    text = report.report_text({"name": "e", "script": None, "seconds": 9, "graphics": "software",
                            "port_opt": "3", "data": False, "defines": [], "trace": False},
                           {"stop": stop_of("e", [("ended", "exit", "the words")], note)}, [])
    assert "stopped: the words" in text and "ended (run.txt's ended row): exit: the words" in text, text


# added to QUICK_LINK for the player's executable: what the run was given, and logs and standard output that name it and
# hold raw fault words, as link.py's do at a fault: a run.log, and the long standard error beside it
XBE_LINK_TAIL = r'''
xbe = os.environ.get("HALO2_PORT_XBE")
with open(os.path.join(here, "xbe.json"), "w") as f:
    json.dump({"xbe": xbe}, f)
errors = ["port example: could not read %s" % xbe, "port link: signal 0x0000000b at 0x08714cb3, address 0x00000000",
          "port link: registers eax 0x51515151 ecx 0x52525252"]
errors += ["port link: stack 0x%08x" % (0x41414141 + w) for w in range(5)]
errors += ["port link: frames by the frame pointers follow", ""]
for name, head in (("run.log", ["image-run.elf, 3.9 s, exit 99", "# standard error"]), ("run-stderr.txt", ["\xff"])):
    with open(os.path.join(out, name), "w", encoding="latin-1") as f:
        f.write("\n".join(head + errors))
print("stand-in link: the run had %s" % xbe)
'''


class WithExecutable(StandIn):
    """Runs with a made-up file as the player's executable: the harness only passes its path on."""

    def __init__(self, name):
        StandIn.__init__(self, name, QUICK_LINK + XBE_LINK_TAIL)
        self.exe = os.path.join(self.work, "secret-folder", "player-executable.bin")
        os.makedirs(os.path.dirname(self.exe))
        with open(self.exe, "wb") as f:
            f.write(b"\0" * 16)
        self.words += ["--seconds", "3", "--data", self.data]


@check
def executable_not_shown():
    """--xbe FILE hands the player's own executable to the run (HALO2_PORT_XBE, for port/library's loader), and a dry
    run does not name it. --env cannot name it, and a missing file is refused."""
    s = WithExecutable("xbe-dry")
    code, text = s.run("dry", "--dry-run", "--xbe", s.exe)
    assert code == 0 and "secret-folder" not in text, "the dry run named the executable"
    assert "%s=%s" % (launch.XBE_SETTING, launch.XBE_SHOWN) in line(text, "run environment: ")
    assert json.loads(line(text, "settings: "))["xbe"] is True
    for bad in (["--env", "%s=%s" % (launch.XBE_SETTING, s.exe)], ["--xbe", s.exe + ".gone"]):
        refused(["--name", "bad", *s.words, *bad])


@check
def executable_in_no_file():
    """No file that is kept names it, link.py's own logs and their copies neither; and the raw register and stack words
    of a fault, which could hold a value from it, are taken out of them."""
    s = WithExecutable("xbe-run")
    code, text = s.run("x", "--xbe", s.exe)
    assert code == 0 and "secret-folder" not in text
    assert s.seen("xbe.json")["xbe"] == s.exe, "the run did not get the executable"
    folder = os.path.join(s.play, "x")
    kept = [os.path.join(folder, n) for n in os.listdir(folder)] + [os.path.join(s.port_out, "t", n)
                                                                    for n in ("run.log", "run.txt", "run-stderr.txt")]
    for path in filter(os.path.isfile, kept):
        body, name = s.read(path), os.path.basename(path)
        assert "secret-folder" not in body, "%s names the executable" % name
        assert "0x41414141" not in body and "0x51515151" not in body, "%s keeps raw words" % name
    log = s.read(s.file("x", "run.log"))
    assert "port play: 6 lines of raw register and stack words taken out" in log, log
    with open(os.path.join(s.port_out, "t", "run-stderr.txt"), "rb") as f:
        assert f.read().startswith(b"\xff\n"), "a byte that is no text was not kept"
    assert "could not read %s" % launch.XBE_SHOWN in log and "frames by the frame pointers follow" in log
    assert "the player's executable named" in s.read(s.file("x", "report.txt"))
    assert "player-executable" not in s.read(s.file("x", "settings.json"))


@check
def no_executable():
    """Without --xbe nothing is named, the raw words stay, and one from the environment is not passed on."""
    s = WithExecutable("xbe-none")
    with environment(launch.XBE_SETTING, s.exe):
        code, _ = s.run("y", "--xbe", "")
        assert launch.XBE_SETTING not in launch.run_environment(run_options())
    assert code == 0 and s.seen("xbe.json")["xbe"] is None
    assert "0x41414141" in s.read(s.file("y", "run.log"))
    assert "the player's executable" not in s.read(s.file("y", "report.txt"))
    assert launch.hide_executable(s.file("y", "run.log"), None) == 0


BIND_LINK_TAIL = r'''
with open(os.path.join(out, "run.log"), "w") as f:
    f.write("image-run.elf, 3.0 s, exit 0\n# standard error\n")
    f.write("port online: ERROR: cannot bind the game's port 6000 (in use)\n")
'''


@check
def bind_failure_line():
    """A run whose standard error has port/online's bind-failure line is a failed run: run.py exits 1 and the report
    says so on its own line, also when written again. A run without the line exits 0, and one that an earlier run on the
    tag left (run-stderr.txt older than the run) does not count."""
    s = StandIn("bind", QUICK_LINK + BIND_LINK_TAIL)
    code, text = s.run("b", "--seconds", "3", "--no-data")
    assert code == 1 and "run.py: the run failed: the game's port could not be bound" in text, text
    assert "failed: the game's port could not be bound: port online: ERROR: cannot bind" in s.read(
        s.file("b", "report.txt"))
    assert json.loads(s.read(s.file("b", "report.json")))["summary"]["failed"].startswith(outcome.BIND_FAILURE)
    code, text = s.run("b", "--report-only")
    assert code == 1 and "failed: the game's port could not be bound" in text
    stale, before = os.path.join(s.port_out, "t", "run-stderr.txt"), time.time() - 600
    with open(stale, "w") as f:
        f.write(outcome.BIND_FAILURE + " 6000\n")
    os.utime(stale, (before, before))
    code, text = s.run("c", "--seconds", "3", "--no-data", "--link", s.link(QUICK_LINK, "plain.py"))
    assert code == 0 and "failed:" not in text, text[-400:]
    assert "failed" not in json.loads(s.read(s.file("c", "report.json")))["summary"]


@check
def run_locks():
    """While a run goes, a second run with its --name or its --tag is refused before anything is built or written (two
    runs of one tag share link.py's folder, two of one name the run's folder and scratch root); --clean leaves the live
    run's scratch root; and the locks are given back when the run is stopped. A dry run takes none."""
    s = StandIn("locks", HANGING_LINK)
    limit = "--no-data", "--seconds", "300"
    assert s.run("dry", "--dry-run", *limit)[0] == 0
    assert not os.path.exists(os.path.join(s.play, folders.LOCKS)), "a dry run took a lock"
    process, child = s.start("first", *limit)
    locks = folders.run_lock_paths(s.play, "first", "t")
    try:
        assert [folders.lock_holder(lock) for lock in locks] == [process.pid] * 2
        refused(["--name", "first", *s.words, "--tag", "other", *limit],
                "--name first is in use by process %d" % process.pid)
        refused(["--name", "second", *s.words, *limit], "--tag t is in use by process %d" % process.pid)
        assert not os.path.exists(os.path.join(s.play, "second")), "the refused run wrote its folder"
        assert not os.path.exists(folders.run_lock_paths(s.play, "second", "t")[0]), "it kept its name's lock"
        assert int(s.read(os.path.join(s.work, "child.pid"))) == child, "the refused run started link.py"
        code, text = capture(["--clean", "--out", s.play])
        assert code == 0 and "the run first is going now" in text, text
        assert os.path.isdir(s.file("first", "root")), "--clean took a live run's scratch root"
    finally:
        process.send_signal(signal.SIGTERM)
        process.wait(60)
    assert is_gone(child) and not any(map(os.path.exists, locks)), "the locks were not given back"


@check
def clean_keeps_a_reused_tag():
    """Only the finished run's own frames and root can go while another name uses its build tag."""
    out = os.path.join(scratch(), "play")
    old = os.path.join(out, "finished")
    shared = os.path.join(scratch(), "build", "port", "shared", "run")
    for folder in (old, shared):
        os.makedirs(os.path.join(folder, "root"))
    os.mkdir(os.path.join(old, "frames"))
    with open(os.path.join(old, "settings.json"), "w") as f:
        json.dump({"tag": "shared"}, f)
    for name in ("frame.bmp", "frame.bmp.txt"):
        with open(os.path.join(shared, name), "w") as f:
            f.write("live")
    locks = folders.run_locks(out, "current", "shared")
    for lock in locks:
        with open(os.path.join(lock, "pid"), "w") as f:
            f.write(str(os.getppid()))
    with patch.object(folders, "ROOT", scratch()):
        folders.clean(out)
        assert os.listdir(old) == ["settings.json"]
        assert sorted(os.listdir(shared)) == ["frame.bmp", "frame.bmp.txt", "root"], os.listdir(shared)
        for lock in locks:
            folders.release_lock(lock)
        assert folders.clean(out) == 3 and not os.listdir(shared)


def take_when_told(lock, begin, got, done):
    """A process of its own: take LOCK the moment BEGIN lets both go, put whether it was got in GOT, and keep it until DONE."""
    begin.wait()
    try:
        folders.take_lock(lock, "in use by process %d")
        got.put(True)
    except SystemExit:
        got.put(False)
    done.wait()


@check
def run_locks_asked_for_at_once():
    """Of two runs that ask for one lock in the same moment, one gets it and the other is refused."""
    fork = multiprocessing.get_context("fork")
    for turn in range(40):
        lock = folders.run_lock_paths(os.path.join(scratch(), "locks-at-once"), "both", "t%d" % turn)[1]
        begin, got, done = fork.Barrier(2), fork.Queue(), fork.Event()
        runs = [fork.Process(target=take_when_told, args=(lock, begin, got, done)) for _ in range(2)]
        for run in runs:
            run.start()
        answers = sorted(got.get(timeout=60) for _ in runs)
        done.set()
        for run in runs:
            run.join()
        assert answers == [False, True], "turn %d: %s" % (turn, answers)


@check
def run_locks_left_behind():
    """A lock that a gone process left is taken over."""
    out = os.path.join(scratch(), "locks-left")
    gone = subprocess.Popen([sys.executable, "-c", "pass"])
    gone.wait()
    locks = folders.run_lock_paths(out, "third", "t")
    os.makedirs(locks[1])
    with open(os.path.join(locks[1], "pid"), "w") as f:
        f.write("%d\n" % gone.pid)
    assert folders.run_locks(out, "third", "t") == list(locks)
    for lock in locks:
        folders.release_lock(lock)
    assert not os.listdir(os.path.join(out, folders.LOCKS))


# ---- the port bases of copies on one machine


@check
def busy_loopback_ports():
    """The refusal gives the occupied ports and the whole range to keep free on this machine."""
    with patch.object(network, "ports_in_use", return_value=[48301, 48303]):
        refused(["--name", "busy", "--no-data", "--online-loopback", "47300,47400", "--out", scratch()],
                "UDP ports 48301, 48303", "Choose another base", "ports 48300 to 48306 free")


@check
def online_loopback():
    """--online-loopback: link.py's --online-native, the loopback address, this copy's base and the other copies' bases;
    a later --env wins; bad bases are refused."""
    out = os.path.join(scratch(), "dry")
    words, env, settings, _ = dry_run("lobby", "--script", "system-link", "--online-loopback", "47300")
    assert words.count("--online-native") == 1 and settings["online_loopback"] == [47300]
    assert "PORT_ONLINE_ADDRESS=127.0.0.1" in env and "PORT_ONLINE_PORT_BASE=47300" in env
    assert "PORT_ONLINE_LINK_BASES" not in env
    code, text = capture(["--script", "system-link-host", "--name", "host", "--online-loopback", "47300,47400",
                          "--out", out, "--dry-run"])
    assert code == 0
    words = line(text, "command: ").split()
    assert words.count("--online-native") == 1
    env = line(text, "run environment: ")
    for item in ("PORT_ONLINE_ADDRESS=127.0.0.1", "PORT_ONLINE_PORT_BASE=47300", "PORT_ONLINE_LINK_BASES=47400"):
        assert item in env, (item, env)
    settings = json.loads(line(text, "settings: "))
    assert settings["online_loopback"] == [47300, 47400]
    code, text = capture(["--name", "one", "--online-loopback", "47300", "--link-arg=--online-native",
                          "--env", "PORT_ONLINE_PORT_BASE=47500", "--out", out, "--dry-run"])
    assert line(text, "command: ").split().count("--online-native") == 1
    ns = argparse.Namespace(data=None, graphics="vulkan", keep_display=False, xbe=None, cache=None,
                            env=json.loads(line(text, "settings: "))["env"])
    env = launch.run_environment(ns)
    assert env["PORT_ONLINE_PORT_BASE"] == "47500" and "PORT_ONLINE_LINK_BASES" not in env
    for bad in ("47300,47300", "x", "", "64530", "-1"):
        refused(["--name", "bad", "--online-loopback", bad, "--out", out, "--dry-run"])
    # a run's own base must have the game's seven ports free; one held by another process is named and the run refused
    # before anything is built or started
    import socket
    base = next(b for b in range(52000, 60000, 10) if not network.ports_in_use(b))
    held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        held.bind((network.GAME_PORTS_ADDRESS, base + 1003))
        assert network.ports_in_use(base) == [base + 1003]
        refused(["--name", "busy", "--no-data", "--online-loopback", "%d,%d" % (base, base + 100), "--out", out,
                 "--port-out", os.path.join(out, "port")], str(base + 1003),
                "ports %d to %d free" % (base + 1000, base + 1006))
        assert not os.path.exists(os.path.join(out, "busy")), "the refused run made its folder"
    finally:
        held.close()
    assert network.ports_in_use(base) == []


@check
def network_bases():
    """port/play names the network port bases its runs take (PLAY_BASES) and those other folders' runs take
    (OTHER_BASES); no two clash (a base takes the game's ports 1000 to 1006 above it), every base a command in the
    guides or run.py give is one of port/play's, and the table in docs/running.md lists them all."""
    assert network.bases_clash(48300, 48306) and not network.bases_clash(48300, 48307)
    assert network.bases_clash(48306, 48300) and network.bases_clash(48300, 48300)
    for a, b in itertools.combinations(list(network.PLAY_BASES) + list(network.OTHER_BASES), 2):
        assert not network.bases_clash(a, b), "bases %d and %d share a game port" % (a, b)
    for b in list(network.PLAY_BASES) + list(network.OTHER_BASES):
        assert 0 <= b <= network.LOOPBACK_BASE_MAX, b
    assert 48400 not in network.PLAY_BASES and 48300 not in network.PLAY_BASES
    pages = {name: open(os.path.join(HERE, name)).read() for name in ["README.md"] + [
        os.path.join("docs", name) for name in sorted(os.listdir(os.path.join(HERE, "docs")))]}
    readme = pages[os.path.join("docs", "running.md")]
    text = "".join(pages.values()) + open(os.path.join(HERE, "run.py")).read()
    given = [int(b) for m in re.finditer(r"--online-loopback (\d+(?:,\d+)*)", text) for b in m.group(1).split(",")]
    assert given, "no command with --online-loopback found"
    for b in given:
        assert b in network.PLAY_BASES, "a command on base %d, not one of port/play's (PLAY_BASES)" % b
    table = readme[readme.index("**Network port bases**"):]
    table = table[:table.index("\n\n", table.index("| Base |"))]
    for b in list(network.PLAY_BASES) + list(network.OTHER_BASES):
        assert str(b) in table, "the bases table of docs/running.md leaves out %d" % b
