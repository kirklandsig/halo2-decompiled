#!/usr/bin/env python3
"""port/play/test.py: checks port/play's run harness and gamepad scripts
without the game's data.

    python3 port/play/test.py            # every check
    python3 port/play/test.py -k frames  # the checks whose name has 'frames'

The checks: every script in port/play/scripts reads with no problem, its
presses are the game's buttons in time order and each line says the
screen it is for; the runtime's own reader (port/runtime/gamepad_script.c,
built with clang for the 32-bit host when it is there) makes the same
number of steps of each script; run.py's reader refuses what the runtime
refuses; the harness's command and environment (no data unless asked, the
scratch root under build/, the script and the settings passed on); a whole
harness run against a stand-in for port/link.py that writes the files a
run writes (frames kept at the numbers and seconds asked, the stop's
function, offset, source file and call chain, the gamepad's steps with
their screens, the files by game path with map files by letter and never
by name, the scratch root deleted); the frame picture's counts and PNG
copy; and the clean-up of kept frames. Nothing here reads the game's data:
every HALO2_PORT_DRIVE_* setting is cleared first. Python 3, standard
library only; scratch files go to a temporary folder under build/play.
"""

import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import textwrap
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True  # no __pycache__ left in port/play
import run  # noqa: E402  (port/play/run.py)

for _name in list(os.environ):
    if _name.startswith("HALO2_PORT_DRIVE_"):
        del os.environ[_name]

CHECKS = []


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    pass


def scripts():
    names = sorted(n for n in os.listdir(run.SCRIPTS) if n.endswith(".txt"))
    assert names, "port/play/scripts has no script"
    return [os.path.join(run.SCRIPTS, n) for n in names]


def write_bmp(path, width, height, pixel):
    """A 32-bit bitmap picture as the graphics device writes it: rows from
    the bottom up; pixel(x, y) gives (red, green, blue) for row y from the
    top."""
    rows = []
    for y in range(height - 1, -1, -1):
        row = bytearray()
        for x in range(width):
            r, g, b = pixel(x, y)
            row += bytes((b, g, r, 0xff))
        rows.append(bytes(row))
    body = b"".join(rows)
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, width, height, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(head + body)
    os.replace(tmp, path)


# ---------------------------------------------------------------- the scripts

@check
def scripts_read():
    for path in scripts():
        steps, problems = run.read_script(path)
        name = os.path.relpath(path, ROOT)
        assert not problems, "%s: %s" % (name, problems)
        assert steps, "%s has no step" % name
        times = [s["time"] for s in steps]
        assert times == sorted(times), "%s: steps out of time order" % name
        for s in steps:
            assert s["note"], "%s line %d: no comment naming the screen it is for" % (name, s["line"])
            if s["action"] in ("press", "down", "up"):
                assert s["words"][0] in run.BUTTONS
        with open(path) as f:
            first = f.readline()
        assert first.startswith("# port/play/scripts/%s:" % os.path.basename(path)), \
            "%s does not start with a comment saying what it is for" % name
        assert all(ord(c) < 128 for c in open(path).read()), "%s is not plain ASCII" % name


@check
def scripts_campaign_order():
    """The campaign script presses start on the title screen first, then
    moves only forward: start on the title and on the name keyboard, A on
    every other screen, at least 20 s apart (a menu frame takes up to a
    second in software and a press during a screen's change is lost), and
    nothing that goes back (B or back)."""
    paths = [p for p in scripts() if os.path.basename(p).startswith("campaign")]
    assert any(p.endswith("campaign.txt") for p in paths)
    for path in paths:
        campaign_order(path)


def campaign_order(path):
    steps, _ = run.read_script(path)
    presses = [s for s in steps if s["action"] == "press"]
    assert presses[0]["words"][0] == "start-button", "the title screen waits for start"
    assert presses[0]["time"] >= 5, "the first press comes before the title screen can"
    buttons = [p["words"][0] for p in presses]
    assert set(buttons) <= {"start-button", "a-button"}, buttons
    assert buttons.count("start-button") == 2, "start on the title and on the name keyboard"
    assert buttons.index("start-button", 1) == 2, "the keyboard's start follows the profile's A"
    assert buttons.count("a-button") >= 5, "A on the profile, the main menu, campaign options, level and difficulty"
    for a, b in zip(presses, presses[1:]):
        assert b["time"] - a["time"] >= 20, "presses at %g and %g s are too close" % (a["time"], b["time"])
        assert a["time"] + float(a["words"][1] if len(a["words"]) > 1 else 0.5) < b["time"]


@check
def scripts_runtime_reader():
    """The runtime's own reader makes as many steps of each script as
    run.py counts (a press is two), and refuses what run.py refuses."""
    clang = shutil.which("clang")
    src = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
    if not clang or not os.path.exists(src):
        raise Skip("no clang or no port/runtime/gamepad_script.c")
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        cc = [clang, "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-D_FILE_OFFSET_BITS=64",
              "-Iport/platform", "-Iport/runtime"]
        obj = os.path.join(work, "gamepad_script.o")
        p = subprocess.run(cc + ["-c", src, "-o", obj], cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            raise Skip("the runtime's reader does not build here: %s" % p.stderr.strip()[-200:])
        nm = subprocess.run(["nm", "-u", obj], capture_output=True, text=True).stdout.split()
        stubs = sorted(n for n in nm if n.startswith("port_"))
        with open(os.path.join(work, "check.c"), "w") as f:
            f.write("/* the runtime's script reader on each file named; the gamepad calls the\n"
                    "   reader never makes are empty */\n#include <stdio.h>\n"
                    "int port_gamepad_script_check(const char *path);\n")
            for n in stubs:
                if n == "port_gamepad_script_check":
                    continue
                f.write("void %s(void) {}\n" % n)
            f.write("int main(int argc, char **argv)\n{\n\tint i;\n\tfor (i = 1; i < argc; i++)\n"
                    "\t\tprintf(\"%d\\n\", port_gamepad_script_check(argv[i]));\n\treturn 0;\n}\n")
        exe = os.path.join(work, "check")
        p = subprocess.run(cc + [os.path.join(work, "check.c"), obj, "-o", exe, "-pthread"], cwd=ROOT,
                           capture_output=True, text=True)
        if p.returncode:
            raise Skip("the reader's check does not link here: %s" % p.stderr.strip()[-200:])
        bad = os.path.join(work, "bad.txt")
        with open(bad, "w") as f:
            f.write("1 press a-button\n2 press z-button\nlater press a-button\n3 press a-button 0\n"
                    "4 stick left 2 0\n5 jump\n6 down left-trigger 0.5\n+1 up left-trigger\n")
        paths = scripts() + [bad]
        p = subprocess.run([exe] + paths, capture_output=True, text=True)
        counts = [int(x) for x in p.stdout.split()]
        for path, count in zip(paths, counts):
            steps, problems = run.read_script(path)
            assert count == run.runtime_steps(steps), "%s: the runtime makes %d steps, run.py counts %d" % (
                os.path.relpath(path, ROOT), count, run.runtime_steps(steps))
        steps, problems = run.read_script(bad)
        assert [n for n, _ in problems] == [2, 3, 4, 5, 6], problems
    finally:
        shutil.rmtree(work)


@check
def reader_refusals():
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        path = os.path.join(work, "s.txt")
        with open(path, "w") as f:
            f.write(textwrap.dedent("""\
                # a comment line
                8 press start-button 6   # title
                +10 press a-button       # ten seconds later
                20 down left-trigger 0.5 # half down
                21 up left-trigger
                22 stick right -1 1
                23 release
                24 unplug
                25 plug
                26 press a-button -1
                27 down a-button 2
                28 stick middle 0 0
                29 release now
                """))
        steps, problems = run.read_script(path)
        assert [s["time"] for s in steps] == [8, 18, 20, 21, 22, 23, 24, 25]
        assert steps[0]["note"] == "title" and steps[1]["note"] == "ten seconds later"
        assert run.runtime_steps(steps) == 10
        assert [n for n, _ in problems] == [10, 11, 12, 13], problems
        assert run.find_script("campaign") == os.path.join(run.SCRIPTS, "campaign.txt")
        try:
            run.find_script("no-such-script")
            raise AssertionError("an unknown script was found")
        except SystemExit:
            pass
    finally:
        shutil.rmtree(work)


# ---------------------------------------------------------------- the harness

_SCRATCH = []


def scratch():
    if not _SCRATCH:
        base = os.path.join(ROOT, "build", "play")
        os.makedirs(base, exist_ok=True)
        _SCRATCH.append(tempfile.mkdtemp(prefix="test-", dir=base))
    return _SCRATCH[0]


def capture(argv):
    import io
    import contextlib
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        code = run.main(argv)
    return code, out.getvalue()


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
    assert os.path.samefile(script, os.path.join(run.SCRIPTS, "campaign.txt"))
    root = words[words.index("--port-root") + 1]
    assert root == os.path.join(out, "dry", "root"), root
    env = text.splitlines()[1]
    assert "HALO2_PORT_DRIVE_D" not in env, "a run with no data asked must not get a d: folder"
    assert "HALO2_PORT_GRAPHICS=vulkan" in env
    settings = json.loads(text.splitlines()[2][len("settings: "):])
    assert settings["data"] is False and settings["steps"] == len(run.read_script(script)[0])
    # data asked: d: is the folder; a folder without a maps folder is refused
    data = os.path.join(scratch(), "data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    code, text = capture(["--name", "dry", "--out", out, "--data", data, "--graphics", "software",
                          "--no-trace", "--dry-run"])
    env = text.splitlines()[1]
    assert "HALO2_PORT_DRIVE_D=(the data folder)" in env and "GRAPHICS" not in env
    assert "--trace-files" not in text.splitlines()[0] and "--frame" not in text.splitlines()[0]
    try:
        run.main(["--name", "dry", "--out", out, "--data", scratch(), "--dry-run"])
        raise AssertionError("a data folder without maps was taken")
    except SystemExit:
        pass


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
with open(os.path.join(here, "seen.json"), "w") as f:
    json.dump({"args": args, "drive": os.environ.get("HALO2_PORT_DRIVE_D"),
               "graphics": os.environ.get("HALO2_PORT_GRAPHICS")}, f)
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
    f.write("image-run.elf linked; the run stopped at signal 11 in function_31c100+0x2d "
            "(src/unknown_31c100.cpp): a write at address 0x10; files the run opened: "
            "d: 3 files (secret_name.map)\n")
    f.write("pad\truntime\t8.00 s (line 6): start-button down (at 8.4 s of the run)\t\t\n")
    f.write("pad\truntime\t11.00 s (line 6): start-button up (at 11.5 s of the run)\t\t\n")
    f.write("signal\t11\tfunction_31c100+0x2d (src/unknown_31c100.cpp)\ta write at address 0x10\t\n")
    f.write("stack\t\tfunction_3193c0+0x88 (src/lane_a_motion_leaves.cpp)\t\t\n")
    f.write("frame\t1\tfunction_3193c0+0x88 (src/lane_a_motion_leaves.cpp)\t\t\n")
    f.write("frame\t2\tsimulation_316a20::function_316a20+0x1f1 (src/unknown_316a20.cpp)\t\t\n")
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


@check
def harness_whole_run():
    """run.py against a stand-in link: frames kept by number, by second and
    every second; the report's stop, chain, gamepad, files and map
    letters; the scratch root deleted; d: passed on."""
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
    assert stop["at"]["function"] == "function_31c100" and stop["at"]["offset"] == "0x2d"
    assert stop["at"]["source"] == "src/unknown_31c100.cpp"
    assert [c["function"] for c in stop["chain"]] == ["function_3193c0", "simulation_316a20::function_316a20"]
    assert s["gamepad"][0]["note"] == "title screen" and s["gamepad"][0]["run second"] == 8.4
    paths = [run.game_path(f) for f in s["files"]]
    assert paths[0] == "d:\\maps\\[map A]" and paths[1] == "d:\\maps\\[map B]", paths
    assert run.file_result(s["files"][2]).startswith("opened 0, failed 1 (ENOENT)")
    assert paths[4] == "z:\\cache000.map", "the game's own cache partition keeps its name"
    report = open(os.path.join(run_dir, "report.txt")).read()
    for secret in ("secret_name", "other_secret"):
        assert secret not in report and secret not in json.dumps(rep), "a map file named in the report"
    assert "function_31c100+0x2d (src/unknown_31c100.cpp)" in report
    # the letters stay with their maps from run to run
    letters = run.MapLetters(os.path.join(work, "play", "map-letters.tsv"))
    assert letters.letter("maps/other_secret.map") == "map B" and letters.letter("x/new.map") == "map C"
    # the report again from the kept files
    code, text = capture(["--name", "w", "--tag", "t", "--report-only", "--out", os.path.join(work, "play"),
                          "--port-out", os.path.join(work, "port-out"), "--link", fake])
    assert code == 0 and "function_31c100" in text
    # the clean-up: frames and roots go, reports stay
    assert run.clean(os.path.join(work, "play")) >= 1
    assert not os.path.exists(os.path.join(run_dir, "frames"))
    assert os.path.exists(os.path.join(run_dir, "report.txt"))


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
def harness_stopped():
    """run.py stopped from outside (SIGTERM) stops link.py and the run it
    started, and deletes the scratch root with the drive folders in it."""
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
def frames_counts_and_png():
    work = tempfile.mkdtemp(prefix="frames-", dir=scratch())
    try:
        path = os.path.join(work, "f.bmp")
        write_bmp(path, 4, 3, lambda x, y: (255, 0, 0) if (x, y) == (0, 0) else (0, 0, 0))
        n = run.frame_numbers(path)
        assert n["lit"] == 1 and n["colours"] == 2 and n["pixels"] == 12
        width, height, rows = run.bmp_pixels(path)
        assert (width, height) == (4, 3) and rows[0][:4] == bytes((0, 0, 255, 255)), "the top row comes first"
        run.bmp_to_png(path, path + ".png")
        data = open(path + ".png", "rb").read()
        idat = data[data.index(b"IDAT") + 4:]
        raw = zlib.decompress(idat[:struct.unpack(">I", data[data.index(b"IDAT") - 4:data.index(b"IDAT")])[0]])
        assert raw[:4] == bytes((0, 255, 0, 0)), "the PNG's first pixel is the top left, red"
        same = os.path.join(work, "g.bmp")
        shutil.copyfile(path, same)
        assert run.frame_numbers(same)["crc"] == n["crc"]
        with open(path + ".bad", "wb") as f:
            f.write(b"not a picture")
        try:
            run.bmp_pixels(path + ".bad")
            raise AssertionError("a file that is no picture was read")
        except ValueError:
            pass
    finally:
        shutil.rmtree(work)


@check
def map_letters_text():
    work = tempfile.mkdtemp(prefix="letters-", dir=scratch())
    try:
        letters = run.MapLetters(os.path.join(work, "k.tsv"))
        assert letters.letter("maps/one.map") == "map A"
        assert letters.text("read two.map and ONE.MAP") == "read [map B] and [map A]"
        assert letters.text("copied to cache001.map") == "copied to cache001.map"
        assert letters.path_of("cache002.map", "n") == "cache002.map"
        assert letters.path_of("maps/two.map", "d:") == "maps/[map B]"
        for i in range(30):
            letters.letter("m%d.map" % i)
        assert letters.letter("m29.map") == "map AF"
        again = run.MapLetters(os.path.join(work, "k.tsv"))
        assert again.letter("maps/two.map") == "map B"
    finally:
        shutil.rmtree(work)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="only the checks whose name has this")
    args = ap.parse_args()
    passed = failed = skipped = 0
    try:
        for fn in CHECKS:
            if args.k not in fn.__name__:
                continue
            try:
                fn()
                print("pass  %s" % fn.__name__)
                passed += 1
            except Skip as e:
                print("skip  %s: %s" % (fn.__name__, e))
                skipped += 1
            except Exception as e:  # report every check, then fail
                print("FAIL  %s: %s: %s" % (fn.__name__, type(e).__name__, e))
                failed += 1
    finally:
        if _SCRATCH:
            shutil.rmtree(_SCRATCH[0], ignore_errors=True)
    print("port/play test: %d passed, %d failed, %d skipped" % (passed, failed, skipped))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
