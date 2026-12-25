"""run.py: the command it makes, the run it watches, and what it keeps."""
import argparse
import itertools
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time

import run
from driver import beside, watches
from harness import folders, launch, map_letters, network, outcome, pad_script, report, script_copy
from tests.common import HERE, ROOT, capture, check, line, load_drive, scratch


@check
def harness_dry_run():
    out = os.path.join(scratch(), "dry")
    code, text = capture(["--script", "campaign", "--name", "dry", "--seconds", "90", "--every", "5",
                          "--stand-in", "g_484b38", "--define", "X=1", "--out", out, "--dry-run"])
    assert code == 0
    cmd = text.splitlines()[0]
    assert cmd.startswith("command: ")
    words = cmd[len("command: "):].split()
    assert os.path.samefile(words[1], os.path.join(ROOT, "port", "link.py"))
    for a, b in (("--run", "90"), ("--tag", "play-dry"), ("--stand-in", "g_484b38"), ("--define", "X=1"),
                 ("--compiler", "clang"), ("--port-opt", "3")):
        assert words[words.index(a) + 1] == b, (a, words)
    assert "--reuse" in words and "--frame" in words and "--trace-files" in words
    script = words[words.index("--pad-script") + 1]
    assert os.path.samefile(script, os.path.join(pad_script.SCRIPTS, "campaign.txt"))
    root = words[words.index("--port-root") + 1]
    assert root == os.path.join(out, "dry", "root"), root
    env = line(text, "run environment: ")
    assert "HALO2_PORT_DRIVE_D" not in env, "a run with no data asked must not get a d: folder"
    assert "HALO2_PORT_GRAPHICS=vulkan" in env
    assert line(text, "display settings: ").startswith("taken out")
    settings = json.loads(line(text, "settings: "))
    assert settings["data"] is False and settings["steps"] == len(pad_script.read_script(script)[0])
    # data asked: d: is the folder; a folder without a maps folder is refused
    data = os.path.join(scratch(), "data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    code, text = capture(["--name", "dry", "--out", out, "--data", data, "--graphics", "software",
                          "--no-trace", "--dry-run"])
    env = line(text, "run environment: ")
    assert "HALO2_PORT_DRIVE_D=(the data folder)" in env and "GRAPHICS" not in env
    assert "--trace-files" not in text.splitlines()[0] and "--frame" not in text.splitlines()[0]
    try:
        run.main(["--name", "dry", "--out", out, "--data", scratch(), "--dry-run"])
        raise AssertionError("a data folder without maps was taken")
    except SystemExit:
        pass
    # no time limit: link.py's run gets one it never reaches
    code, text = capture(["--script", "main-menu", "--name", "dry", "--seconds", "0", "--out", out, "--dry-run",
                          "--env", "PORT_ONLINE_ADDRESS=127.0.0.1", "--link-arg=--online-native"])
    words = line(text, "command: ").split()
    assert int(words[words.index("--run") + 1]) == launch.NO_LIMIT_SECONDS >= 10 ** 8
    # a run setting and a link.py option given on the command line are shown and kept with the run
    assert "--online-native" in words
    assert "PORT_ONLINE_ADDRESS=127.0.0.1" in line(text, "run environment: ")
    settings = json.loads(line(text, "settings: "))
    assert settings["env"] == ["PORT_ONLINE_ADDRESS=127.0.0.1"] and settings["link_args"] == ["--online-native"]
    text = report.report_text(settings, {}, [])
    assert "run settings PORT_ONLINE_ADDRESS=127.0.0.1; link.py options --online-native" in text
    try:
        run.main(["--name", "dry", "--out", out, "--seconds", "-1", "--dry-run"])
        raise AssertionError("a time limit below 0 was taken")
    except SystemExit:
        pass
    # the display settings stay only when asked
    saved = os.environ.get("DISPLAY")
    os.environ["DISPLAY"] = ":99"
    try:
        ns = argparse.Namespace(data=None, graphics="vulkan", env=[], keep_display=False, xbe=None, cache=None)
        assert "DISPLAY" not in launch.run_environment(ns)
        ns.keep_display = True
        assert launch.run_environment(ns)["DISPLAY"] == ":99"
    finally:
        if saved is None:
            del os.environ["DISPLAY"]
        else:
            os.environ["DISPLAY"] = saved


FAKE_LINK = r'''
# a stand-in for port/link.py in port/play/test.py: writes what a run writes
import os, sys, time, struct, json
args = sys.argv[1:]
def opt(name):
    return args[args.index(name) + 1] if name in args else None
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, "port-out", opt("--tag"))
rdir = os.path.join(out, "run")
os.makedirs(out, exist_ok=True)
kept = os.environ.get("HALO2_PORT_DRIVE_N")
kept_z = os.environ.get("HALO2_PORT_DRIVE_Z")
with open(os.path.join(here, "seen.json"), "w") as f:
    json.dump({"args": args, "drive": os.environ.get("HALO2_PORT_DRIVE_D"),
               "graphics": os.environ.get("HALO2_PORT_GRAPHICS"),
               "cache": [kept_z, kept], "keeps": os.environ.get("HALO2_PORT_KEEP_COPIES"),
               "cached": sorted(os.listdir(kept)) if kept and os.path.isdir(kept) else None,
               "cached z": sorted(os.listdir(kept_z)) if kept_z and os.path.isdir(kept_z) else None,
               "preferences": open(os.path.join(kept_z, "preferences.dat")).read()
               if kept_z and os.path.isfile(os.path.join(kept_z, "preferences.dat")) else None}, f)
if kept:
    with open(os.path.join(kept, "cache000.map"), "w") as f:   # a copy the game would make
        f.write("x")
if kept_z and os.path.isdir(kept_z):
    for name in ("preferences.dat", "cache001.map"):           # what the game writes on z: as a game starts
        with open(os.path.join(kept_z, name), "w") as f:
            f.write("y")
time.sleep(0.6)                       # the link
os.makedirs(rdir, exist_ok=True)
root = opt("--port-root")
for d in ("z", "n"):
    os.makedirs(os.path.join(root, d), exist_ok=True)
def write_bmp(path, n):
    body = b"".join(bytes((y * 40, x * 30, n * 20 % 256, 255)) if x < n % 8 else bytes(4)
                    for y in range(5, -1, -1) for x in range(8))
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, 8, 6, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    with open(path + ".tmp", "wb") as f:
        f.write(head + body)
    os.replace(path + ".tmp", path)
frame = os.path.join(rdir, "frame.bmp")
for n in range(1, 13):                # a frame every 0.3 s, its number in the note
    write_bmp(frame, n)
    with open(frame + ".txt.tmp", "w") as f:
        f.write("backend\tvulkan\nframe\t%d\nsize\t8 x 6\n" % n)
    os.replace(frame + ".txt.tmp", frame + ".txt")
    time.sleep(0.3)
for d in ("z", "n"):
    os.rmdir(os.path.join(root, d))
with open(os.path.join(out, "run.txt"), "w") as f:
    f.write("image-run.elf linked; the run stopped at signal 11 in havok_island_solve_constraints+0x2d "
            "(src/havok_island_constraint_solver.cpp): a write at address 0x10; files the run opened: "
            "d: 3 files (secret_name.map)\n")
    f.write("pad\truntime\t8.00 s (line 6): start-button down (at 8.4 s of the run)\t\t\n")
    f.write("pad\truntime\t11.00 s (line 6): start-button up (at 11.5 s of the run)\t\t\n")
    f.write("pad\truntime\t12.00 s (line 7, read 61): dpad-down tap (at 12.5 s of the run)\t\t\n")
    f.write("pad\truntime\t13.00 s (line 9, tick 525 of level 3): pad 2: a-button tap (at 13.5 s of the run)\t\t\n")
    f.write("pad\truntime\t14.00 s (line 8, level 3, its tick 0): mark (at 14.5 s of the run)\t\t\n")
    f.write("signal\t11\thavok_island_solve_constraints+0x2d (src/havok_island_constraint_solver.cpp)\ta write at address 0x10\t\n")
    f.write("stack\t\tfunction_3193c0+0x88 (src/havok_motion_accessors.cpp)\t\t\n")
    f.write("frame\t1\tfunction_3193c0+0x88 (src/havok_motion_accessors.cpp)\t\t\n")
    f.write("frame\t2\tc_havok_island_integrator::havok_island_integrate+0x1f1 (src/havok_island_integration.cpp)\t\t\n")
with open(os.path.join(out, "script-bodies.txt"), "w") as f:
    f.write("script 0 type 0 return 4\n")
with open(os.path.join(out, "progress.tsv"), "w") as f:
    f.write("seconds\tframes presented\tclears\timmediate primitives\tdraw calls\tmixer frame\n")
    f.write("0.00\t0\t0\t0\t0\t0\n1.10\t5\t5\t0\t7\t3\n2.50\t12\t12\t0\t40\t9\n3.90\t12\t12\t0\t40\t9\n")
with open(os.path.join(out, "files.tsv"), "w") as f:
    f.write("drive\tpath in the drive's folder\topens\tfailed opens\topens for writing\tfirst failure\t"
            "bytes now\tkind\n")
    f.write("d\tmaps/secret_name.map\t2\t0\t0\t\t1000\tfile\n")
    f.write("d\tmaps/other_secret.map\t1\t0\t0\t\t2000\tfile\n")
    f.write("d\tmaps/missing.bin\t1\t1\t0\tENOENT\t\tfile\n")
    f.write("u\tprofiles\t1\t0\t1\t\t\tfolder\n")
    f.write("z\tcache000.map\t1\t0\t1\t\t\tfile\n")
'''
# the same stand-in for the checks that look at no frame: one frame, not twelve, and a shorter link
QUICK_LINK = FAKE_LINK.replace("for n in range(1, 13):", "for n in range(1, 2):").replace(
    "time.sleep(0.6)", "time.sleep(0.05)").replace("time.sleep(0.3)", "time.sleep(0.05)")


@check
def harness_whole_run():
    """run.py against a stand-in link: frames kept by number, by second and every second; the report's stop, chain,
    gamepad, files and map letters; the scratch root deleted; d: passed on."""
    work = os.path.join(scratch(), "whole")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(FAKE_LINK)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    script = os.path.join(work, "pad.txt")
    with open(script, "w") as f:
        f.write("# port/play/scripts/pad.txt: test\n\n\n\n\n8 press start-button 3  # title screen\n")
    code, text = capture(["--name", "w", "--tag", "t", "--script", script, "--seconds", "5",
                          "--frames", "3,7", "--at", "2.5", "--png", "--data", data, "--link", fake,
                          "--out", os.path.join(work, "play"), "--port-out", os.path.join(work, "port-out")])
    assert code == 0
    seen = json.load(open(os.path.join(work, "seen.json")))
    assert seen["drive"] == data and seen["graphics"] == "vulkan"
    run_dir = os.path.join(work, "play", "w")
    assert not os.path.exists(os.path.join(run_dir, "root")), "the scratch root was left"
    rep = json.load(open(os.path.join(run_dir, "report.json")))
    kept = [f["number"] for f in rep["frames"]]
    assert kept and kept[0] >= 3 and any(n >= 7 for n in kept), kept
    assert len(kept) <= 4, kept
    for f in rep["frames"]:
        assert f["size"] == "8 x 6" and f["pixels"] == 48
        assert os.path.exists(os.path.join(ROOT, f["file"]))
        png = os.path.join(ROOT, f["file"])[:-4] + ".png"
        with open(png, "rb") as p:
            head = p.read(24)
        assert head[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", head[16:24]) == (8, 6)
    s = rep["summary"]
    assert s["reached"]["frames"] == 12 and s["reached"]["frames_last_changed"] == 2.5
    assert s["reached"]["draw calls"] == 40
    stop = s["stop"]
    assert stop["signal"] == 11 and stop["what"] == "a write at address 0x10"
    assert stop["at"]["function"] == "havok_island_solve_constraints" and stop["at"]["offset"] == "0x2d"
    assert stop["at"]["source"] == "src/havok_island_constraint_solver.cpp"
    assert [c["function"] for c in stop["chain"]] == ["function_3193c0",
                                                      "c_havok_island_integrator::havok_island_integrate"]
    assert s["gamepad"][0]["note"] == "title screen" and s["gamepad"][0]["run second"] == 8.4
    # a step timed in the game's reads (the log form) keeps its read
    assert "read" not in s["gamepad"][0]
    assert s["gamepad"][2]["line"] == 7 and s["gamepad"][2]["read"] == 61 and s["gamepad"][2]["run second"] == 12.5
    # the log forms: a step on the game's ticks or levels gives its tick and level, a step of another pad names it
    g = s["gamepad"][3]
    assert (g["line"], g["tick"], g["level"], g["pad"], g["what"], g["run second"]) == (
        9, 525, 3, 2, "a-button tap", 13.5), g
    g = s["gamepad"][4]
    assert (g["line"], g["tick"], g["level"], g["what"]) == (8, 0, 3, "mark") and "pad" not in g, g
    # the script bodies the link wrote are kept with the run
    assert os.path.exists(os.path.join(run_dir, "script-bodies.txt")), "script-bodies.txt not kept"
    paths = [report.game_path(f) for f in s["files"]]
    assert paths[0] == "d:\\maps\\[map A]" and paths[1] == "d:\\maps\\[map B]", paths
    assert report.file_result(s["files"][2]).startswith("opened 0, failed 1 (ENOENT)")
    assert paths[4] == "z:\\cache000.map", "the game's own cache partition keeps its name"
    told = open(os.path.join(run_dir, "report.txt")).read()
    for secret in ("secret_name", "other_secret"):
        assert secret not in told and secret not in json.dumps(rep), "a map file named in the report"
    assert "havok_island_solve_constraints+0x2d (src/havok_island_constraint_solver.cpp)" in told
    assert "pad 2: a-button tap" in told and "tick 525 of level 3" in told
    # the letters stay with their maps from run to run
    letters = map_letters.MapLetters(os.path.join(work, "play", "map-letters.tsv"))
    assert letters.letter("maps/other_secret.map") == "map B" and letters.letter("x/new.map") == "map C"
    # the report again from the kept files
    code, text = capture(["--name", "w", "--tag", "t", "--report-only", "--out", os.path.join(work, "play"),
                          "--port-out", os.path.join(work, "port-out"), "--link", fake])
    assert code == 0 and "havok_island_solve_constraints" in text
    # a run that an interrupt to link.py ended early (port/menus ends each path so) has its report all the same
    with open(fake, "w") as f:
        f.write(QUICK_LINK + "sys.exit(130)\n")
    code, text = capture(["--name", "early", "--tag", "t", "--seconds", "5", "--data", data, "--link", fake,
                          "--out", os.path.join(work, "play"), "--port-out", os.path.join(work, "port-out")])
    assert code == 0 and "havok_island_solve_constraints" in text, (code, text)
    # the clean-up: frames and roots go, reports stay
    assert folders.clean(os.path.join(work, "play")) >= 1
    assert not os.path.exists(os.path.join(run_dir, "frames"))
    assert os.path.exists(os.path.join(run_dir, "report.txt"))


@check
def harness_stopped():
    """run.py stopped from outside (SIGTERM) stops link.py and the run it started, and deletes the scratch root with
    the drive folders in it."""
    import signal
    import time
    work = os.path.join(scratch(), "stopped")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(HANGING_LINK)
    out = os.path.join(work, "play")
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), "--name", "s", "--tag", "s",
                             "--no-data", "--seconds", "300", "--link", fake, "--out", out,
                             "--port-out", os.path.join(work, "port-out")], stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)
    pid_file = os.path.join(work, "child.pid")
    for _ in range(200):
        if os.path.exists(pid_file) and os.path.getsize(pid_file):
            break
        time.sleep(0.05)
    child = int(open(pid_file).read())
    assert os.path.isdir(os.path.join(out, "s", "root", "z"))
    proc.send_signal(signal.SIGTERM)
    proc.wait(60)
    for _ in range(100):
        try:
            os.kill(child, 0)
        except ProcessLookupError:
            break
        time.sleep(0.05)
    else:
        os.kill(child, signal.SIGKILL)
        raise AssertionError("the run's child outlived the stopped harness")
    assert not os.path.exists(os.path.join(out, "s", "root")), "the scratch root was left"


@check
def harness_link_makes_no_run():
    """link.py ends with no run made (a wrong option, a link that failed) where an earlier run left its files in
    the tag's folder: the report says so with link.py's last lines, not the earlier run's outcome. And
    an error of the harness's own stops link.py and what it started."""
    work = os.path.join(scratch(), "norun")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write("print('a link that failed: words of its own')\n")
    tag = os.path.join(work, "port-out", "t")
    os.makedirs(os.path.join(tag, "run"))
    with open(os.path.join(tag, "run.txt"), "w") as f:
        f.write("an earlier run's own words\n")
    os.utime(os.path.join(tag, "run.txt"), (1.0, 1.0))
    words = ["--name", "n", "--tag", "t", "--seconds", "5", "--no-data", "--link", fake, "--out",
             os.path.join(work, "play"), "--port-out", os.path.join(work, "port-out")]
    code, text = capture(words)
    with open(os.path.join(work, "play", "n", "report.txt")) as f:
        told = f.read()
    assert code == 1 and "made no run" in told and "words of its own" in told and "earlier run" not in told, told
    assert "made no run" in text and not os.path.exists(os.path.join(work, "play", "n", "root")), text
    # (the name and the tag are free again: the same words run again)
    assert capture(words)[0] == 1
    # the run folder's time where there is none, and a folder that goes between two looks
    assert launch.folder_time(os.path.join(work, "nothing")) is None and launch.folder_time(tag) > 1.0
    with open(fake, "w") as f:
        f.write("import os, time\nopen(os.path.join(os.path.dirname(__file__), 'pid'), 'w').write(str(os.getpid()))\n"
                "time.sleep(60)\n")
    kept, calls = launch.folder_time, []

    def failing(path):
        calls.append(path)
        if os.path.exists(os.path.join(work, "pid")) and open(os.path.join(work, "pid")).read():
            raise ValueError("a fault of the harness")
        return None
    launch.folder_time = failing
    try:
        capture(words)
        raise AssertionError("the harness's own fault was lost")
    except ValueError:
        pass
    finally:
        launch.folder_time = kept
    pid = int(open(os.path.join(work, "pid")).read())
    try:
        os.kill(pid, 0)
        raise AssertionError("link.py still goes after the harness's fault")
    except ProcessLookupError:
        pass
    assert launch.folder_time(work) and capture(words[:4] + ["--dry-run"] + words[4:])[0] == 0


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
        return outcome.summarise(tag_dir, letters)["stop"]
    note = "image-run.elf linked; the run ended by itself with status 3 after 9 s; 2 threads"
    s = stop_of("a", [("ended", "exit", "the program ended through exit with status 3 after 9 s")], note)
    assert s["text"] == "the program ended through exit with status 3 after 9 s", s
    assert s["ended"] == {"kind": "exit", "words": "the program ended through exit with status 3 after 9 s"}
    s = stop_of("b", [], note)
    assert s["text"] == "the run ended by itself with status 3 after 9 s" and "ended" not in s, s
    s = stop_of("c", [("signal", "11", "havok_island_solve_constraints+0x2d (src/havok_island_constraint_solver.cpp)",
                       "a fault"),
                      ("ended", "signal", "signal 11 in the game's code")], note)
    assert s["signal"] == 11 and s["at"]["function"] == "havok_island_solve_constraints", s
    assert s["ended"]["kind"] == "signal", s
    s = stop_of("d", [("ended", "time limit")], note)
    assert s["text"] == "time limit" and s["ended"]["words"] == "", s
    text = report.report_text({"name": "e", "script": None, "seconds": 9, "graphics": "software",
                            "port_opt": "3", "data": False, "stand_ins": [], "defines": [], "trace": False},
                           {"stop": stop_of("e", [("ended", "exit", "the words")], note)}, [])
    assert "stopped: the words" in text and "ended (run.txt's ended row): exit: the words" in text, text


@check
def driver_dry_run_and_beside():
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
    assert own[own.index("--opt") + 1] == "charge=2"
    assert own[own.index("--log") + 1] == os.path.join(out, "drv", "drive.log")
    assert own[own.index("--held") + 1] == os.path.join(out, "drv", "held.txt")
    assert words[words.index("--sample") + 1] == str(run.DRIVE_SAMPLE) == "0.12"
    assert words.count("--watch") == len(load_drive().WATCHES)
    assert "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1" in line(text, "run environment: ")
    settings = json.loads(line(text, "settings: "))
    assert settings["drive"] == {"opts": ["charge=2", "menus=new"], "held": settings["drive"]["held"], "replaced": 22}
    assert settings["drive"]["held"] > 100
    assert not os.path.exists(followed), "a dry run writes no file"
    # more than two players: the game's own setting for them, and none of it for two
    for players in ("2", "3", "4"):
        _, text = capture(["--script", "split-campaign", "--name", "drv", "--out", out, "--drive", "--drive-opt",
                           "players=" + players, "--dry-run"])
        told = "HALO2_PORT_CAMPAIGN_PLAYERS=" + players in line(text, "run environment: ")
        assert told == (players != "2"), text
    for bad in (["--drive"], ["--script", "campaign", "--drive-opt", "cell=2"],
                ["--script", "tutorial", "--drive", "--drive-opt", "nothing=1"],
                ["--script", "tutorial", "--drive", "--link-arg=--sample-module=x.py"]):
        try:
            run.main(["--name", "drv", "--out", out, "--dry-run"] + bad)
            raise AssertionError("taken: %s" % bad)
        except SystemExit:
            pass
    for text_ in (script_copy.HAND_OVER + "\n+1t stick left 0 0\n", script_copy.GIVEN_BACK + "\n" +
                  script_copy.HAND_OVER + "\n", script_copy.HAND_OVER + "\n" + script_copy.HAND_OVER + "\n" +
                  script_copy.GIVEN_BACK + "\n"):
        try:
            script_copy.drive_cut(text_)
            raise AssertionError("a broken hand-over was taken")
        except ValueError:
            pass
    assert script_copy.drive_cut("1 press a-button\n") == ("1 press a-button\n", [], 0)
    # the driver beside a run, called as link.py's --sample-module calls it: its words, the script's lines made
    # by the runtime's own lines, a driver loaded again when its file changes (what it knows kept), one that
    # does not load or fails kept out of the run's way
    drive = load_drive()
    assert beside.split_words(["--script", "S", "--log", "G", "--opt", "a=1", "--opt", "b=2"]) == {
        "--script": "S", "--log": "G", "--held": None, "--opt": ["a=1", "b=2"]}
    for bad in (["--script", "S"], ["--script", "S", "--log"], ["--script", "S", "--log", "G", "--watch", "x"]):
        try:
            beside.split_words(bad)
            raise AssertionError("taken: %s" % bad)
        except ValueError:
            pass
    work = os.path.join(scratch(), "beside")
    os.makedirs(work, exist_ok=True)
    mine = os.path.join(work, "drive.py")
    shutil.copy(os.path.join(HERE, "drive.py"), work)
    for name in beside.PARTS:
        shutil.copytree(os.path.join(HERE, name), os.path.join(work, name),
                        ignore=shutil.ignore_patterns("__pycache__"))
    names = dict((n, os.path.join(work, n)) for n in ("script", "log", "held"))
    with open(names["held"], "w") as f:
        f.write("+1t stick left 0 0\n")
    import importlib.util
    spec = importlib.util.spec_from_file_location("play_beside_test", mine)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)

    class View:
        words = ["--script", names["script"], "--log", names["log"], "--held", names["held"], "--opt", "cell=2"]
        errors, reads, scripts, seconds, pid = [], {}, None, 1.0, None
        sampler = type("Sampler", (), {"chains": "all"})()

        def watch(self, *specs):
            grown.append(specs)
            return [specs[0]]

    grown = []

    view = View()
    mod.begin(view)
    view.errors = ["port runtime: gamepad script: 8.00 s (line 3): start-button down", "another line"]
    view.reads, view.scripts = {watches.VOLUMES: 3}, (77, [])
    mod.sample(view)
    assert view.sampler.chains == "main", view.sampler.chains
    side = mod.BESIDE[0]
    assert side.made == 3 and side.driver.made_line == 3 and side.driver.o["cell"] == 2.0
    assert side.driver.held == ["+1t stick left 0 0"] and side.driver.s["prev_tick"] == 77, side.driver.s
    side.driver.s["kept"] = 5
    two = side.driver.beside_me()[0]
    two.trail, two.falls = [(1.0, 2.0, 3.0)], 4
    first_driver = side.driver
    with open(mine, "a") as f:
        f.write("\nMARK = 1\n")
    os.utime(mine, (1, 1))
    view.errors, view.seconds = [], 2.0
    mod.sample(view)
    assert side.driver is not first_driver and side.driver.s["kept"] == 5 and side.made == 3
    two, was = side.driver.second, first_driver.second
    assert two is not was and (two.trail, two.falls) == ([(1.0, 2.0, 3.0)], 4) and \
            two.log == side.driver.log != was.log, vars(two)
    # (the file loaded again adds its watches, once)
    mod.sample(view)
    mod.sample(view)
    assert len(grown) == 1 and grown[0] == tuple(mod.WATCHES), len(grown)
    with open(mine, "a") as f:
        f.write("this does not load\n")
    os.utime(mine, (2, 2))
    second_driver = side.driver
    mod.sample(view)
    assert side.driver is second_driver
    side.driver.sample = None
    for k in range(7):
        mod.sample(view)
    mod.end(view)
    with open(names["log"]) as f:
        logged = f.read()
    assert "drive.py loaded\n" in logged and "drive.py loaded again\n" in logged and "did not load" in logged
    assert logged.count("the driver failed at") == 5 and side.failures == 7, logged[-2000:]
    assert "%d watches asked for; not to be read: 1\n" % len(mod.WATCHES) in logged, logged
    # --difficulty: taps of the direction pad before the difficulty screen's press, normal none
    kept = open(os.path.join(HERE, "scripts", "campaign.txt"), encoding="ascii").read()
    for goal, diff in enumerate(script_copy.DIFFICULTIES):
        for opens in range(4):          # (a script that waits moves the focus itself, wherever the screen opens)
            got = script_copy.with_difficulty(kept, diff, opens)
            own = [l.split()[:3] for l in got.split("\n") if script_copy.DIFFICULTY_LINE in l.partition("#")[2]]
            assert own == [["screen:0xc", "focus", str(goal + 1)], ["screen:0xc:%d" % (goal + 1), "tap",
                                                                    "a-button"]], own
            assert (got == kept) == (diff == "normal") and got.count("\n") == kept.count("\n"), diff
    for name in ("campaign-timed", "campaign-slow", "tutorial"):
        with open(os.path.join(HERE, "scripts", name + ".txt")) as f:
            kept = f.read()
        assert script_copy.with_difficulty(kept, "normal") == kept
        press = [l for l in kept.split("\n") if script_copy.DIFFICULTY_LINE in l.partition("#")[2]][0]
        at = float(press.split()[0])
        for diff, way, n in (("easy", "dpad-up", 1), ("heroic", "dpad-down", 1), ("legendary", "dpad-down", 2)):
            got = script_copy.with_difficulty(kept, diff).split("\n")
            i = got.index(press)
            assert len(got) == len(kept.split("\n")) + n
            for k in range(n):
                w = got[i - n + k].split()
                assert float(w[0]) == at - script_copy.DIFFICULTY_LEAD + k and w[1:3] == ["tap", way], got[i - n + k]
        #  the screen opens on the difficulty chosen last: the taps go from there to the one asked for
        for opens in range(4):
            for goal, diff in enumerate(script_copy.DIFFICULTIES):
                got = script_copy.with_difficulty(kept, diff, opens).split("\n")
                taps = got[got.index(press) - abs(goal - opens):got.index(press)]
                at_entry = opens + sum({"dpad-up": -1, "dpad-down": 1}[w.split()[2]] for w in taps)
                assert at_entry == goal and len(got) == len(kept.split("\n")) + len(taps), (opens, diff, taps)
    # where a kept cache's next run finds the screen: the preferences' difficulty, normal with none
    folder = os.path.join(out, "cache", "remembers")
    os.makedirs(os.path.join(folder, "z"))

    def opens_on(**given):
        a = dict(out=out, cache="remembers", saves_from=None, forget_preferences=False, freeze_preferences=False)
        a.update(given)
        return folders.remembered_difficulty(argparse.Namespace(**a))

    def prefs(where, value, size=folders.PREFERENCES_SIZE):
        data = bytearray(size)
        struct.pack_into("<i", data, folders.PREFERENCES_DIFFICULTY, value)
        with open(os.path.join(folder, *where), "wb") as f:
            f.write(data)
    assert opens_on() == 1 and opens_on(cache=None) == 1
    for value, want in ((0, 0), (1, 1), (2, 2), (3, 3), (9, 3), (-4, 0)):
        prefs(("z", "Preferences.dat"), value)
        assert opens_on() == want
    prefs(("z", "Preferences.dat"), 3)
    assert opens_on(forget_preferences=True) == 1 and opens_on(saves_from="kept") == 1
    assert opens_on(freeze_preferences=True) == 3 and opens_on(saves_from="kept", freeze_preferences=True) == 3
    prefs(("preferences.kept",), 2)
    assert opens_on() == 3 and opens_on(freeze_preferences=True) == 2
    code, text = capture(["--script", "tutorial", "--name", "dif4", "--seconds", "90", "--out", out, "--cache",
                          "remembers", "--difficulty", "easy", "--dry-run"])
    assert code == 0 and json.loads(line(text, "settings: "))["difficulty_opens"] == 3
    prefs(("z", "Preferences.dat"), 3, folders.PREFERENCES_SIZE - 8)
    assert opens_on() == 1, "a file the game would not take"
    # what the play was: the driver's last reading before a level's play, not the menus' (normal)
    log = os.path.join(out, "difficulty.log")
    for lines, want in (([], None), (["0.2 s tick 0: the game's difficulty reads 1 (0 easy, ...)"], None),
                        (["0.2 s tick 0: the game's difficulty reads 1 (0 easy, ...)",
                          "189.0 s tick 4: the game's difficulty reads 3 (0 easy, ...)",
                          "669.1 s: the play begins (tick 1, was 7064)",
                          "700.0 s tick 9: the game's difficulty reads 1 (0 easy, ...)"], 3)):
        with open(log, "w") as f:
            f.write("".join("drive: %s\n" % l for l in lines))
        assert outcome.played_difficulty(log) == want, (lines, want)
    given = dict(json.loads(line(text, "settings: ")), drive={"opts": []})
    text = report.report_text(given, {"difficulty_played": 3, "driver": []}, [])
    assert "NOT the one asked for (easy)" in text and "opens on legendary" in text, text
    assert "NOT the one" not in report.report_text(given, {"difficulty_played": 0, "driver": []}, [])
    for bad in (("1 press a-button 8  # the title\n", "easy"), ("180 press a-button  # choose difficulty\n", "hard")):
        try:
            script_copy.with_difficulty(*bad)
            raise AssertionError("taken: %r" % (bad,))
        except ValueError:
            pass
    code, text = capture(["--script", "campaign", "--name", "dif", "--seconds", "90", "--out", out,
                          "--difficulty", "legendary", "--dry-run"])
    assert code == 0 and json.loads(line(text, "settings: "))["difficulty"] == "legendary"
    words = line(text, "command: ").split()
    assert words[words.index("--pad-script") + 1] == os.path.join(out, "dif", "script.txt")
    assert not os.path.exists(os.path.join(out, "dif", "script.txt")), "a dry run writes no file"
    code, text = capture(["--script", "tutorial", "--name", "dif2", "--seconds", "90", "--out", out, "--drive",
                          "--difficulty", "easy", "--dry-run"])
    assert code == 0 and json.loads(line(text, "settings: "))["difficulty"] == "easy"
    try:
        run.main(["--name", "dif3", "--out", out, "--dry-run", "--difficulty", "easy"])
        raise AssertionError("--difficulty taken with no script")
    except SystemExit:
        pass
    # the report's lines from the driver's log
    logp = os.path.join(scratch(), "drive.log")
    with open(logp, "w") as f:
        f.write("drive: 1.0 s tick 3 volumes 7 pos - goal -\ndrive: 9.0 s t20: goal 27 done (inside 120 ticks)\n")
    assert outcome.driver_lines(logp) == ["9.0 s t20: goal 27 done (inside 120 ticks)"]


HANGING_LINK = r'''
# a stand-in for port/link.py in port/play/test.py: a run that never ends,
# with a child of its own (as link.py runs the game's image)
import os, subprocess, sys, time
args = sys.argv[1:]
root = args[args.index("--port-root") + 1]
os.makedirs(os.path.join(root, "z"), exist_ok=True)
child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(300)"])
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "child.pid"), "w") as f:
    f.write(str(child.pid))
time.sleep(300)
'''


@check
def kept_cache():
    """--cache NAME points the game's cache drives z: and n: at build/play/cache/NAME (HALO2_PORT_DRIVE_Z and _N) and
    keeps them from run to run (a second run finds what the first left there), takes a lock no second live run can take
    (one a gone process left is taken over), gives it back after the run, makes nothing in a dry run, refuses a bad
    name, and --clean deletes the kept drives."""
    work = os.path.join(scratch(), "cache")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(QUICK_LINK)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    play = os.path.join(work, "play")
    folder = os.path.join(play, "cache", "host")
    common = ["--tag", "t", "--seconds", "3", "--data", data, "--link", fake, "--out", play,
              "--port-out", os.path.join(work, "port-out"), "--cache", "host"]
    code, text = capture(["--name", "dry", "--dry-run"] + common)
    assert code == 0 and not os.path.exists(os.path.join(play, "cache")), "a dry run made the cache"
    env = line(text, "run environment: ")
    assert "HALO2_PORT_DRIVE_Z=%s" % os.path.join(folder, "z") in env, env
    assert "HALO2_PORT_DRIVE_N=%s" % os.path.join(folder, "n") in env, env
    assert json.loads(line(text, "settings: "))["cache"] == "host"
    for bad in ("a/b", "..", "x y", ""):
        try:
            run.main(["--name", "bad", "--dry-run", "--out", play, "--cache", bad])
            raise AssertionError("--cache %r was taken" % bad)
        except SystemExit:
            pass
    # the kept z: keeps the game's preferences file with the map copies unless --forget-preferences, which deletes that
    # one file once the run holds the lock (never a map copy)
    prefs = os.path.join(folder, "z", folders.CACHE_PREFERENCES)
    for n, cached, cached_z, more, note in (
            (1, [], [], [], None),
            (2, ["cache000.map"], ["cache001.map", "preferences.dat"], [], None),
            (3, ["cache000.map"], ["cache001.map"], ["--forget-preferences"], "deleted before the run (1 file)")):
        code, text = capture(["--name", "c%d" % n] + common + more)
        assert code == 0
        seen = json.load(open(os.path.join(work, "seen.json")))
        assert seen["cache"] == [os.path.join(folder, "z"), os.path.join(folder, "n")], seen
        assert seen["keeps"] == "1", "the game's start would copy the menu's map again"
        assert seen["cached"] == cached, (n, seen["cached"])
        assert seen["cached z"] == cached_z, (n, seen["cached z"])
        assert "the cache drives z: and n: kept in build/play/cache/host" in text
        assert ("the game's preferences file on z:" in text) == (note is not None), (n, text)
        assert note is None or "the game's preferences file on z: %s" % note in text, (n, text)
        assert os.path.exists(prefs), "the run's own preferences file is kept after it"
        assert not os.path.exists(folder + ".lock"), "the lock was not given back"
    # a dry run deletes nothing, and says what a run would do
    code, text = capture(["--name", "dry", "--dry-run", "--forget-preferences"] + common)
    assert code == 0 and os.path.exists(prefs), "a dry run deleted the preferences file"
    assert json.loads(line(text, "settings: "))["cache_preferences"] == "deleted before the run"
    code, text = capture(["--name", "dry", "--dry-run"] + common)
    assert json.loads(line(text, "settings: "))["cache_preferences"] == "kept"
    try:
        run.main(["--name", "dry", "--dry-run", "--out", play, "--forget-preferences"])
        raise AssertionError("--forget-preferences without --cache was taken")
    except SystemExit as e:
        assert "--forget-preferences goes with --cache" in str(e), e
    # the file's name in another letter case goes too; a folder of that name stays; no cache, nothing
    os.rename(prefs, os.path.join(folder, "z", "Preferences.DAT"))
    assert folders.forget_preferences(folder) == 1 and os.listdir(os.path.join(folder, "z")) == ["cache001.map"]
    os.mkdir(prefs)
    assert folders.forget_preferences(folder) == 0 and os.path.isdir(prefs)
    os.rmdir(prefs)
    assert folders.forget_preferences(os.path.join(play, "cache", "none")) == 0
    with open(prefs, "w") as f:
        f.write("y")
    # --freeze-preferences: the first run that names it saves the
    # file as the run before left it, beside the drives' folders, and each
    # later one finds that file on z: again whatever the game wrote since
    # (the stand-in link writes "y" in every run); the map copies stay
    kept_file = os.path.join(folder, folders.CACHE_PREFERENCES_KEPT)
    with open(prefs, "w") as f:
        f.write("first")
    for n, more, found, note in ((5, ["--freeze-preferences"], "first", "saved for later runs to begin from (5 bytes)"),
                                 (6, [], "y", None),
                                 (7, ["--freeze-preferences"], "first",
                                  "put back as an earlier run saved it (5 bytes)"),
                                 (8, ["--freeze-preferences"], "first",
                                  "put back as an earlier run saved it (5 bytes)")):
        code, text = capture(["--name", "c%d" % n] + common + more)
        assert code == 0
        seen = json.load(open(os.path.join(work, "seen.json")))
        assert seen["preferences"] == found, (n, seen["preferences"])
        assert seen["cached z"] == ["cache001.map", "preferences.dat"], (n, seen["cached z"])
        assert ("the game's preferences file on z:" in text) == (note is not None), (n, text)
        assert note is None or "the game's preferences file on z: %s: --freeze-preferences" % note in text, (n, text)
        assert "then deletes its map copies" not in text, (n, text)
        assert open(kept_file).read() == "first" and open(prefs).read() == "y", n
    # a dry run saves nothing and puts nothing back; the option needs --cache and excludes --forget-preferences
    os.unlink(kept_file)
    code, text = capture(["--name", "dry", "--dry-run", "--freeze-preferences"] + common)
    assert code == 0 and not os.path.exists(kept_file) and open(prefs).read() == "y", "a dry run froze the file"
    assert json.loads(line(text, "settings: "))["cache_preferences"] == "put back as saved, or saved now"
    for words, why in ((["--out", play, "--freeze-preferences"], "--freeze-preferences goes with --cache"),
                       (common + ["--freeze-preferences", "--forget-preferences"], "one or the other")):
        try:
            run.main(["--name", "dry", "--dry-run"] + words)
            raise AssertionError("%s was taken" % " ".join(words[-2:]))
        except SystemExit as e:
            assert why in str(e), e
    # no file yet: nothing saved; a saved file with z: empty is put back under the game's name; a link is not read
    os.unlink(prefs)
    assert folders.freeze_preferences(folder) == ("none", 0) and not os.path.exists(kept_file)
    assert folders.freeze_preferences(os.path.join(play, "cache", "none")) == ("none", 0)
    with open(kept_file, "w") as f:
        f.write("saved")
    assert folders.freeze_preferences(folder) == ("put back", 5) and open(prefs).read() == "saved"
    os.rename(prefs, os.path.join(folder, "z", "Preferences.DAT"))
    with open(kept_file, "w") as f:
        f.write("again")
    assert folders.freeze_preferences(folder) == ("put back", 5)
    assert sorted(os.listdir(os.path.join(folder, "z"))) == ["Preferences.DAT", "cache001.map"], \
        "the file in another letter case was not the one written"
    assert open(os.path.join(folder, "z", "Preferences.DAT")).read() == "again"
    os.rename(os.path.join(folder, "z", "Preferences.DAT"), prefs)
    os.unlink(kept_file)
    with open(prefs, "w") as f:
        f.write("y")
    # the lock: a live holder refuses, a gone one is taken over
    lock = folders.cache_lock(folder)
    with open(os.path.join(lock, "pid"), "w") as f:
        f.write("%d\n" % os.getppid())
    try:
        folders.cache_lock(folder)
        raise AssertionError("a cache held by a live process was taken")
    except SystemExit as e:
        assert "in use by process %d" % os.getppid() in str(e), e
    # a run refused for the lock leaves the holder's preferences file alone
    try:
        run.main(["--name", "c4", "--forget-preferences"] + common)
        raise AssertionError("a run took a cache held by a live process")
    except SystemExit as e:
        assert "in use by process %d" % os.getppid() in str(e), e
    assert os.path.exists(prefs), "a refused run deleted the holder's preferences file"
    gone = subprocess.Popen([sys.executable, "-c", "pass"])
    gone.wait()
    with open(os.path.join(lock, "pid"), "w") as f:
        f.write("%d\n" % gone.pid)
    assert folders.cache_lock(folder) == lock
    folders.cache_unlock(lock)
    assert not os.path.exists(lock)
    assert folders.clean(play) >= 1 and not os.path.exists(os.path.join(play, "cache")), "--clean left the cache"
    assert os.path.exists(os.path.join(play, "c2", "report.txt")), "--clean took a report"


# added to FAKE_LINK for player_executable: what the run was given, and a run.log and standard output that name the
# executable and hold raw fault words, as link.py's do at a fault
XBE_LINK_TAIL = r'''
xbe = os.environ.get("HALO2_PORT_XBE")
with open(os.path.join(here, "xbe.json"), "w") as f:
    json.dump({"xbe": xbe}, f)
with open(os.path.join(out, "run.log"), "w") as f:
    f.write("image-run.elf, 3.9 s, exit 99\n# standard error\n")
    f.write("port example: could not read %s\n" % xbe)
    f.write("port link: signal 0x0000000b at 0x08714cb3, address 0x00000000\n")
    f.write("port link: registers eax 0x51515151 ecx 0x52525252\n")
    for w in range(5):
        f.write("port link: stack 0x%08x\n" % (0x41414141 + w))
    f.write("port link: frames by the frame pointers follow\n")
print("stand-in link: the run had %s" % xbe)
'''


@check
def kept_saves():
    # a run's saved games kept, and a copy of them in a later run's own root, with a stand-in for
    # link.py that writes one save file where the runtime would and deletes the drives it made itself
    out = os.path.join(scratch(), "saves-out")
    os.makedirs(out)
    fake = os.path.join(scratch(), "saves_link.py")
    with open(fake, "w") as f:
        f.write("import os, shutil, sys\n"
                "a = sys.argv; root = a[a.index('--port-root') + 1]\n"
                "u = os.path.join(root, 'u'); made = not os.path.isdir(u)\n"
                "os.makedirs(os.path.join(u, '00000001'), exist_ok=True)\n"
                "p = os.path.join(u, '00000001', 'made-up.bin')\n"
                "n = int(open(p).read()) if os.path.exists(p) else 0\n"
                "print('found', n)\n"
                "open(p, 'w').write(str(n + 1))\n"
                "if made: shutil.rmtree(u)\n")
    common = ["--no-data", "--seconds", "1", "--out", out, "--link", fake]
    kept = os.path.join(out, "saves", "first", "u", "00000001", "made-up.bin")
    capture(common + ["--name", "s1", "--tag", "saves-test-1", "--keep-saves", "first"])
    with open(kept) as f:
        assert f.read() == "1"
    assert not os.path.exists(os.path.join(out, "s1", "root"))
    for name in ("s2", "s3"):
        capture(common + ["--name", name, "--tag", "saves-test-1", "--saves-from", "first"])
        with open(os.path.join(out, name, "link.out")) as f:
            assert "found 1" in f.read(), name
        assert not os.path.exists(os.path.join(out, name, "root"))
    with open(kept) as f:
        assert f.read() == "1", "a run that begins from kept saves changed them"
    # with a kept cache its preferences are deleted first, so the profile list begins at its first entry
    prefs = os.path.join(out, "cache", "c", "z", "preferences.dat")
    os.makedirs(os.path.dirname(prefs))
    for more, there in ((["--saves-from", "first"], False), ([], True)):
        with open(prefs, "w") as f:
            f.write("made up")
        capture(common + ["--name", "s5", "--tag", "saves-test-1", "--cache", "c"] + more)
        assert os.path.exists(prefs) == there, more
    for bad in (["--saves-from", "none"], ["--saves-from", "../x"], ["--keep-saves", "a/b"]):
        try:
            capture(common + ["--name", "s4", "--tag", "saves-test-1"] + bad)
            raise AssertionError("taken: %s" % bad)
        except SystemExit:
            pass
    assert folders.clean(out) and not os.path.exists(os.path.join(out, "saves"))


@check
def player_executable():
    """--xbe FILE hands the player's own executable to the run (HALO2_PORT_XBE, port/library's loader of the
    physics library's start-up values) and never names it: not in the dry run's lines, the settings, the report or
    the logs kept (link.py's own and the copies), where link.py's raw register and stack words at a fault are taken
    out too; --env cannot name it, a missing file is refused, and a run without --xbe gets no HALO2_PORT_XBE, even
    one from the environment."""
    work = os.path.join(scratch(), "xbe")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(QUICK_LINK + XBE_LINK_TAIL)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    exe = os.path.join(work, "secret-folder", "player-executable.bin")
    os.makedirs(os.path.dirname(exe))
    with open(exe, "wb") as f:
        f.write(b"\0" * 16)       # a made-up file: the harness only passes its path on
    play = os.path.join(work, "play")
    port_out = os.path.join(work, "port-out")
    common = ["--tag", "t", "--seconds", "3", "--data", data, "--link", fake, "--out", play,
              "--port-out", port_out]
    code, text = capture(["--name", "dry", "--dry-run", "--xbe", exe] + common)
    assert code == 0
    assert "secret-folder" not in text, "the dry run named the executable"
    assert "%s=%s" % (launch.XBE_SETTING, launch.XBE_SHOWN) in line(text, "run environment: ")
    assert json.loads(line(text, "settings: "))["xbe"] is True
    for bad in (["--env", "%s=%s" % (launch.XBE_SETTING, exe)], ["--xbe", exe + ".gone"]):
        try:
            run.main(["--name", "bad", "--out", play, "--link", fake, "--port-out", port_out] + bad)
            raise AssertionError("%s was taken" % bad)
        except SystemExit:
            pass
    code, text = capture(["--name", "x", "--xbe", exe] + common)
    assert code == 0
    assert json.load(open(os.path.join(work, "xbe.json")))["xbe"] == exe, "the run did not get the executable"
    assert "secret-folder" not in text
    run_dir = os.path.join(play, "x")
    kept = [os.path.join(run_dir, n) for n in os.listdir(run_dir) if os.path.isfile(os.path.join(run_dir, n))]
    kept += [os.path.join(port_out, "t", n) for n in ("run.log", "run.txt")]
    for p in kept:
        body = open(p, errors="replace").read()
        assert "secret-folder" not in body, "%s names the executable" % os.path.basename(p)
        assert "0x41414141" not in body and "0x51515151" not in body, "%s keeps raw words" % os.path.basename(p)
    log = open(os.path.join(run_dir, "run.log")).read()
    assert "port play: 6 lines of raw register and stack words taken out" in log, log
    assert "could not read %s" % launch.XBE_SHOWN in log and "frames by the frame pointers follow" in log
    assert "the player's executable named" in open(os.path.join(run_dir, "report.txt")).read()
    assert "player-executable" not in open(os.path.join(run_dir, "settings.json")).read()
    # without --xbe: nothing named, the raw words stay, a stray setting is not passed on
    os.environ[launch.XBE_SETTING] = exe
    try:
        code, text = capture(["--name", "y", "--xbe", ""] + common)
    finally:
        del os.environ[launch.XBE_SETTING]
    assert code == 0 and json.load(open(os.path.join(work, "xbe.json")))["xbe"] is None
    assert "0x41414141" in open(os.path.join(play, "y", "run.log")).read()
    assert "the player's executable" not in open(os.path.join(play, "y", "report.txt")).read()
    assert launch.hide_executable(os.path.join(play, "y", "run.log"), None) == 0
    ns = argparse.Namespace(data=None, graphics="vulkan", env=[], keep_display=False, xbe=None, cache=None)
    os.environ[launch.XBE_SETTING] = exe
    try:
        assert launch.XBE_SETTING not in launch.run_environment(ns)
    finally:
        del os.environ[launch.XBE_SETTING]


BIND_LINK_TAIL = r'''
with open(os.path.join(out, "run.log"), "w") as f:
    f.write("image-run.elf, 3.0 s, exit 0\n# standard error\n")
    f.write("port online: ERROR: cannot bind the game's port 6000 (in use)\n")
'''


@check
def bind_failure_line():
    """A run whose standard error has port/online's bind-failure line is a failed run: run.py exits 1 and the report
    says so on its own line, also when written again; a run without the line exits 0, and a bind-failure line an earlier
    run on the tag left (run-stderr.txt older than the run) does not count."""
    work = os.path.join(scratch(), "bind")
    os.makedirs(work)
    fake, plain = os.path.join(work, "link.py"), os.path.join(work, "plain.py")
    with open(fake, "w") as f:
        f.write(QUICK_LINK + BIND_LINK_TAIL)
    with open(plain, "w") as f:
        f.write(QUICK_LINK)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    play, port_out = os.path.join(work, "play"), os.path.join(work, "port-out")
    common = ["--tag", "t", "--seconds", "3", "--data", data, "--out", play, "--port-out", port_out]
    code, text = capture(["--name", "b", "--link", fake] + common)
    assert code == 1, code
    assert "run.py: the run failed: the game's port could not be bound" in text
    told = open(os.path.join(play, "b", "report.txt")).read()
    assert "failed: the game's port could not be bound: port online: ERROR: cannot bind" in told
    assert json.load(open(os.path.join(play, "b", "report.json")))["summary"]["failed"].startswith(outcome.BIND_FAILURE)
    code, text = capture(["--name", "b", "--report-only", "--link", fake] + common)
    assert code == 1 and "failed: the game's port could not be bound" in text
    stale = os.path.join(port_out, "t", "run-stderr.txt")
    with open(stale, "w") as f:
        f.write(outcome.BIND_FAILURE + " 6000\n")
    os.utime(stale, (time.time() - 600, time.time() - 600))
    code, text = capture(["--name", "c", "--link", plain] + common)
    assert code == 0 and "failed:" not in text, text[-400:]
    assert "failed" not in json.load(open(os.path.join(play, "c", "report.json")))["summary"]


@check
def run_locks():
    """While a run goes, a second run with its --name or its --tag is refused before anything is built or written (two
    runs of one tag share link.py's folder, two of one name the run's folder and scratch root); --clean leaves the
    live run's scratch root; the locks are given back when the run is stopped; a lock a gone process left is taken
    over; a dry run takes none."""
    import signal
    import time
    work = os.path.join(scratch(), "locks")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(HANGING_LINK)
    out = os.path.join(work, "play")
    port_out = os.path.join(work, "port-out")
    common = ["--no-data", "--seconds", "300", "--link", fake, "--out", out, "--port-out", port_out]
    code, _ = capture(["--name", "dry", "--tag", "tg", "--dry-run"] + common)
    assert code == 0 and not os.path.exists(os.path.join(out, folders.LOCKS)), "a dry run took a lock"
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), "--name", "first", "--tag", "tg"] +
                            common, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    pid_file = os.path.join(work, "child.pid")
    try:
        for _ in range(200):
            if os.path.exists(pid_file) and os.path.getsize(pid_file):
                break
            time.sleep(0.05)
        child = int(open(pid_file).read())
        name_lock, tag_lock = folders.run_lock_paths(out, "first", "tg")
        assert folders.lock_holder(name_lock) == proc.pid and folders.lock_holder(tag_lock) == proc.pid
        for argv, words in ((["--name", "first", "--tag", "other"], "--name first is in use by process %d"),
                            (["--name", "second", "--tag", "tg"], "--tag tg is in use by process %d")):
            try:
                run.main(argv + common)
                raise AssertionError("a second run was taken: %s" % argv)
            except SystemExit as e:
                assert words % proc.pid in str(e), e
        assert not os.path.exists(os.path.join(out, "second")), "the refused run wrote its folder"
        assert not os.path.exists(folders.run_lock_paths(out, "second", "tg")[0]), "the refused run kept its name lock"
        assert os.path.getsize(pid_file) and int(open(pid_file).read()) == child, "the refused run started link.py"
        folders.clean(out)
        assert os.path.isdir(os.path.join(out, "first", "root")), "--clean took a live run's scratch root"
    finally:
        proc.send_signal(signal.SIGTERM)
        proc.wait(60)
    for _ in range(100):
        try:
            os.kill(child, 0)
        except ProcessLookupError:
            break
        time.sleep(0.05)
    assert not os.path.exists(name_lock) and not os.path.exists(tag_lock), "the locks were not given back"
    gone = subprocess.Popen([sys.executable, "-c", "pass"])
    gone.wait()
    os.makedirs(tag_lock)
    with open(os.path.join(tag_lock, "pid"), "w") as f:
        f.write("%d\n" % gone.pid)
    held = folders.run_locks(out, "third", "tg")
    assert held == list(folders.run_lock_paths(out, "third", "tg")), held
    for lock in held:
        folders.cache_unlock(lock)
    assert not os.listdir(os.path.join(out, folders.LOCKS)), os.listdir(os.path.join(out, folders.LOCKS))


@check
def online_loopback():
    """--online-loopback: link.py's --online-native, the loopback address, this copy's base and the other copies' bases;
    a later --env wins; bad bases are refused."""
    out = os.path.join(scratch(), "dry")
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
        try:
            run.main(["--name", "bad", "--online-loopback", bad, "--out", out, "--dry-run"])
            raise AssertionError("--online-loopback %r was taken" % bad)
        except SystemExit:
            pass
    # a run's own base must have the game's seven ports free; one held by another process is named and the run refused
    # before anything is built or started
    import socket
    base = next(b for b in range(52000, 60000, 10) if not network.ports_in_use(b))
    held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        held.bind((network.GAME_PORTS_ADDRESS, base + 1003))
        assert network.ports_in_use(base) == [base + 1003]
        try:
            run.main(["--name", "busy", "--no-data", "--online-loopback", "%d,%d" % (base, base + 100),
                      "--out", out, "--port-out", os.path.join(out, "port")])
            raise AssertionError("a run on a base whose port is held was started")
        except SystemExit as e:
            assert str(base + 1003) in str(e), e
        assert not os.path.exists(os.path.join(out, "busy")), "the refused run made its folder"
    finally:
        held.close()
    assert network.ports_in_use(base) == []


@check
def network_bases():
    """port/play names the network port bases its runs take (PLAY_BASES) and those other folders' runs take
    (OTHER_BASES); no two clash (a base takes the game's ports 1000 to 1006 above it), every base a command in the
    README or run.py gives is one of port/play's, and the README's table lists them all."""
    assert network.bases_clash(48300, 48306) and not network.bases_clash(48300, 48307)
    assert network.bases_clash(48306, 48300) and network.bases_clash(48300, 48300)
    for a, b in itertools.combinations(list(network.PLAY_BASES) + list(network.OTHER_BASES), 2):
        assert not network.bases_clash(a, b), "bases %d and %d share a game port" % (a, b)
    for b in list(network.PLAY_BASES) + list(network.OTHER_BASES):
        assert 0 <= b <= network.LOOPBACK_BASE_MAX, b
    assert 48400 not in network.PLAY_BASES and 48300 not in network.PLAY_BASES
    readme = open(os.path.join(HERE, "README.md")).read()
    text = readme + open(os.path.join(HERE, "run.py")).read()
    given = [int(b) for m in re.finditer(r"--online-loopback (\d+(?:,\d+)*)", text) for b in m.group(1).split(",")]
    assert given, "no command with --online-loopback found"
    for b in given:
        assert b in network.PLAY_BASES, "a command on base %d, not one of port/play's (PLAY_BASES)" % b
    table = readme[readme.index("**Network port bases**"):]
    table = table[:table.index("\n\n", table.index("| Base |"))]
    for b in list(network.PLAY_BASES) + list(network.OTHER_BASES):
        assert str(b) in table, "the README's bases table leaves out %d" % b
