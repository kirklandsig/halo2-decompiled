#!/usr/bin/env python3
"""port/winplay/test.py: checks port/winplay's run harness with no game
data, no Windows image and no Wine.

    python3 port/winplay/test.py            # every check
    python3 port/winplay/test.py -k stop    # the checks whose name has 'stop'

The checks: what the harness knows of the Windows start-up's lines and
exit statuses is what port/runtime/windows/start.c writes, and its crash
line's pattern is port/link.py's (skipped when a file is not there); the
dry run's commands and environment (no display, a prefix under build/,
the data only when asked, every host path spelled for Wine's Z: drive);
a script run later (--script-delay) with port/play's file left as it is;
a prefix outside build/ is refused; whole harness runs against stand-ins
for port/link.py and for Wine that write what a build and a run write
(the image built once and used again, frames kept, the stop's function,
offset and source file by the image's map with the stack's words that do
not follow a call left out, the gamepad's steps with their screens, the
files by game path with map files by letter and never by name, the scratch
folders deleted, the data folder found unchanged, both C libraries'
images and their comparison); a program that outlives its limit stopped
by the harness, and the harness stopped from outside; the file trace's
reader on lines of Wine's file channel; and the comparison of two runs'
frames. Nothing here reads the game's data: every HALO2_PORT_*
setting is cleared first. Python 3, standard library only; scratch files
go to a temporary folder under build/winplay.
"""

import argparse
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import textwrap
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True  # no __pycache__ left in port/winplay
import run  # noqa: E402  (port/winplay/run.py)

for _name in list(os.environ):
    if _name.startswith("HALO2_PORT_"):
        del os.environ[_name]

CHECKS = []


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    pass


def scratch():
    base = os.path.join(ROOT, "build", "winplay")
    os.makedirs(base, exist_ok=True)
    return tempfile.mkdtemp(prefix="test-", dir=base)


def capture(argv, env=None):
    """run.py as a command: (exit status, standard output, standard error)."""
    p = subprocess.run([sys.executable, os.path.join(HERE, "run.py")] + argv, capture_output=True, text=True,
                       env=env, cwd=ROOT)
    return p.returncode, p.stdout, p.stderr


# ---------------------------------------------------------------- stand-ins

# a stand-in for port/link.py --windows: it empties the tag's windows
# folder, as the link does, and writes an image and a map for each C
# library DLL (the image a small file with a program's section table, so
# the harness can read the bytes before a return address)
FAKE_LINK = r'''#!/usr/bin/env python3
import os, shutil, struct, sys
args = sys.argv[1:]
tag = args[args.index("--tag") + 1]
win = os.path.join(os.environ["FAKE_PORT_OUT"], tag, "windows")
shutil.rmtree(win, ignore_errors=True)
os.makedirs(win)
with open(os.environ["FAKE_LINK_CALLS"], "a") as f:
    f.write(" ".join(args) + "\n")
if "--fail" in args:
    sys.exit(1)
# one section of code at 0x401000, 0x3000 bytes, kept at file offset 0x400
code = bytearray(0x3000)
code[0x200b:0x2010] = b"\xe8\0\0\0\0"          # a call that returns to 0x403010
head = bytearray(0x400)
head[0:2] = b"MZ"
struct.pack_into("<I", head, 0x3c, 0x80)
head[0x80:0x84] = b"PE\0\0"
struct.pack_into("<HH", head, 0x84, 0x14c, 1)   # the machine, one section
struct.pack_into("<H", head, 0x80 + 20, 0xe0)   # the optional header's size
struct.pack_into("<I", head, 0x80 + 24 + 28, 0x400000)
struct.pack_into("<IIII", head, 0x80 + 24 + 0xe0 + 8, 0x3000, 0x1000, 0x3000, 0x400)
source = os.environ.get("FAKE_SOURCE", "unknown_example")
for library in ("msvcrt", "ucrtbase"):
    with open(os.path.join(win, "image-%s.exe" % library), "wb") as f:
        f.write(bytes(head) + bytes(code))
    with open(os.path.join(win, "image-%s.map" % library), "w") as f:
        f.write(" image-%s\n\n Preferred load address is 0000000000400000\n\n" % library)
        f.write(" 0001:00000000       _main                      0000000000401000     port__link__start.obj\n")
        f.write(" 0001:00000200       ?function_example@@YAXXZ   0000000000401200     %s.obj\n" % source)
        f.write(" 0001:00002000       ?caller_example@@YAXXZ     0000000000403000     %s.obj\n" % source)
    print("  %s.dll: image-%s.exe linked, 13312 bytes; 0 names missing (none)" % (library, library))
'''

# a stand-in for wine: it makes a prefix when asked for a command that
# does nothing, and for an image it plays a run: the start-up's line, the
# scripted gamepad's lines, three frames with their notes, files on the
# writable drives, and an end by FAKE_MODE (the time limit, a crash, a
# missing function, or no end at all)
FAKE_WINE = r'''#!/usr/bin/env python3
import json, os, struct, sys, time
args = sys.argv[1:]
if args[:1] == ["--version"]:
    print("wine-stand-in 1.0")
    sys.exit(0)
prefix = os.environ.get("WINEPREFIX", "")
with open(os.environ["FAKE_SEEN"], "a") as f:
    f.write(json.dumps({"argv": args, "cwd": os.getcwd(), "env": dict(os.environ)}) + "\n")
if args[:1] == ["cmd"]:
    os.makedirs(os.path.join(prefix, "drive_c"), exist_ok=True)
    os.makedirs(os.path.join(prefix, "dosdevices"), exist_ok=True)
    open(os.path.join(prefix, "system.reg"), "w").close()
    sys.exit(0)
def host(path):
    assert path[:2] == "Z:", path
    return path[2:]
mode = os.environ.get("FAKE_MODE", "limit")
if mode == "no-start":
    sys.stderr.write("port windows: crash: exception 0xc0000005 at 0x7bc01234 (image base 0x00400000); "
                     "reading 0x00000004\n")
    sys.exit(3)
root = host(os.environ["HALO2_PORT_ROOT"])
for drive, name, size in (("z", "cache000.map", 4096), ("n", "savegame0.bin", 100), ("u", "profile.bin", 10)):
    os.makedirs(os.path.join(root, drive), exist_ok=True)
    with open(os.path.join(root, drive, name), "wb") as f:
        f.write(b"\0" * size)
sys.stderr.write("port windows: start-up done; calling main\r\n")
sys.stderr.flush()
data = os.environ.get("HALO2_PORT_DRIVE_D")
if data:
    open(os.path.join(host(data), "maps", "example_level.map"), "rb").close()
    sys.stderr.write("graphics: read d:\\maps\\example_level.map and z:\\cache000.map\n")
script = os.environ.get("HALO2_PORT_GAMEPAD_SCRIPT")
if script:
    sys.stderr.write("port runtime: gamepad script: %s: 3 lines, 2 steps; a gamepad in the first port\n" % script)
frame = os.environ.get("HALO2_PORT_FRAME_FILE")
line = os.environ.get("FAKE_PAD_LINE", "1")
def picture(number):
    width, height = 8, 4
    body = bytes([number * 20 % 256, 0, 0, 255]) * (width * height)
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, width, height, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    path = host(frame)
    with open(path + ".tmp", "wb") as f:
        f.write(head + body)
    os.replace(path + ".tmp", path)
    with open(path + ".txt.tmp", "w") as f:
        f.write("backend\tstand-in\r\nframe\t%d\r\nsize\t8 x 4\r\n" % number)
    os.replace(path + ".txt.tmp", path + ".txt")
for i, number in enumerate((1, 5, 9)):
    if frame:
        picture(number)
    if script and i < 2:
        sys.stderr.write("port runtime: gamepad script: %.2f s (line %s): start-button %s\n" % (
            0.5 * i, line, "down" if i == 0 else "up"))
    sys.stderr.flush()
    time.sleep(0.7)
if mode == "traced" and "+file" in os.environ.get("WINEDEBUG", ""):
    def name(path):
        return 'L"Z:%s"' % path.replace("/", "\\\\")
    sys.stderr.write("0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80\n"
                     % name(host(data) + "/maps/example_level.map"))
    sys.stderr.write("0024:trace:file:OpenFile returning 00000058\n")
    sys.stderr.write("0024:trace:file:OpenFile %s GENERIC_READ GENERIC_WRITE  creation 4 attributes 0x80\n"
                     % name(root + "/z/cache000.map"))
    sys.stderr.write("0024:trace:file:OpenFile returning 0000005C\n")
print("port link: stand-in: g_example points at a zero-filled record")
sys.stdout.flush()
if mode == "crash":
    sys.stderr.write("port windows: crash: exception 0xc0000005 at 0x00401263 (image base 0x00400000); writing "
                     "0x00000010; stack: 0x00403010 0x00402001 0x00401105\n")
    sys.exit(3)
if mode == "missing":
    sys.stderr.write("port link: missing platform: void example_call(void) [?example_call@@YAXXZ]\n"
                     "port link: called from 0x00403010 (image base 0x00400000)\n")
    sys.exit(86)
if mode == "hang":
    time.sleep(600)
sys.stderr.write("port windows: still running after %s s; the program ends itself\n"
                 % os.environ["HALO2_PORT_WINDOWS_SECONDS"])
sys.exit(5)
'''


class Stage:
    """A scratch folder with the stand-ins, a data folder with one file in
    its maps folder (a file of the test's own), and what a harness run
    needs to be pointed at them."""

    def __init__(self):
        self.dir = scratch()
        self.out = os.path.join(self.dir, "winplay")
        self.port_out = os.path.join(self.dir, "port")
        self.link = os.path.join(self.dir, "fake_link.py")
        self.wine = os.path.join(self.dir, "fake-wine")
        self.data = os.path.join(self.dir, "data")
        self.seen = os.path.join(self.dir, "seen.jsonl")
        self.calls = os.path.join(self.dir, "link-calls.txt")
        os.makedirs(os.path.join(self.data, "maps"))
        with open(os.path.join(self.data, "maps", "example_level.map"), "wb") as f:
            f.write(b"not a map: a file of port/winplay/test.py's own\n")
        for path, text in ((self.link, FAKE_LINK), (self.wine, FAKE_WINE)):
            with open(path, "w") as f:
                f.write(text)
            os.chmod(path, 0o755)
        self.source = sorted(n for n in os.listdir(os.path.join(ROOT, "src")) if n.endswith(".cpp"))[0][:-4]

    def env(self, mode="limit", pad_line="1"):
        env = dict(os.environ, FAKE_PORT_OUT=self.port_out, FAKE_LINK_CALLS=self.calls, FAKE_SEEN=self.seen,
                   FAKE_MODE=mode, FAKE_PAD_LINE=str(pad_line), FAKE_SOURCE=self.source,
                   DISPLAY=":99", WAYLAND_DISPLAY="wayland-99", HALO2_PORT_WINDOW="1",
                   HALO2_PORT_SOUND_OUTPUT="pulse")
        return env

    def argv(self, *more):
        return ["--link", self.link, "--wine", self.wine, "--out", self.out, "--port-out", self.port_out,
                "--prefix", os.path.join(self.out, "prefix"), "--letters", os.path.join(self.dir, "letters.tsv"),
                "--seconds", "2", "--grace", "30"] + list(more)

    def seen_runs(self):
        with open(self.seen) as f:
            return [json.loads(line) for line in f if line.strip()]

    def report(self, name):
        with open(os.path.join(self.out, name, "report.json")) as f:
            return json.load(f)

    def text(self, name):
        with open(os.path.join(self.out, name, "report.txt")) as f:
            return f.read()

    def close(self):
        shutil.rmtree(self.dir, ignore_errors=True)


# ---------------------------------------------------------------- the checks

@check
def start_up_lines():
    """The harness's copies of the Windows start-up's lines and statuses
    are what port/runtime/windows/start.c writes."""
    path = os.path.join(ROOT, "port", "runtime", "windows", "start.c")
    if not os.path.isfile(path):
        raise Skip("port/runtime/windows/start.c is not there")
    with open(path) as f:
        text = f.read()
    assert '"%s\\n"' % run.STARTED_TEXT in text, "the start-up no longer says: %s" % run.STARTED_TEXT
    pieces = ["port windows: crash: exception ", " at ", " (image base ", "; writing ", "; reading ", "; stack: ",
              "port windows: still running after "]
    for piece in pieces:
        assert '"%s"' % piece in text, "the start-up no longer writes %r" % piece
    # a crash line put together from the start-up's own pieces
    line = pieces[0] + "0xc0000005" + pieces[1] + "0x00b1e3d3" + pieces[2] + "0x00400000)" + pieces[4] + \
        "0x00000000" + pieces[5] + "0x00b1e638 0x006f0001"
    m = run.CRASH_RE.search(line)
    assert m and m.group(1) == "c0000005" and m.group(2) == "00b1e3d3" and m.group(4) == "reading" and \
        m.group(6).split() == ["0x00b1e638", "0x006f0001"], "the crash line's pattern does not read %r" % line
    assert run.TIME_RE.search(pieces[6] + "420 s; the program ends itself").group(1) == "420"
    # each ends the program with its own status: the last call of its function
    crash_body = text[text.index("port_crashed("):text.index("/* ---- exit and on_exit")]
    assert re.search(r"\b\w+\(%d\);\s*\}\s*$" % run.CRASH_STATUS, crash_body), \
        "the crash report's exit status changed"
    watchdog = text[text.index("port_watchdog("):text.index("/* ---- the entry point")]
    assert re.search(r"\b\w+\(%d\);\s*\}\s*$" % run.TIME_STATUS, watchdog), "the time limit's exit status changed"
    assert "HALO2_PORT_WINDOWS_SECONDS" in text
    return "the start-up's line before main, its crash line's pieces, the time limit's line and both statuses"


@check
def link_patterns():
    """The crash and missing-function patterns are port/link.py's own, and
    the options the harness passes are ones the link has."""
    path = os.path.join(ROOT, "port", "link.py")
    if not os.path.isfile(path):
        raise Skip("port/link.py is not there")
    with open(path) as f:
        text = f.read()

    def literal(name):
        m = re.search(r"^%s = re\.compile\(((?:\s*r\"(?:[^\"\\]|\\.)*\"\s*)+)\)" % name, text, re.M)
        assert m, "port/link.py has no %s" % name
        return "".join(re.findall(r'r"((?:[^"\\]|\\.)*)"', m.group(1)))
    assert literal("WINDOWS_CRASH_RE") == run.CRASH_RE.pattern, "the link reads another crash line"
    assert literal("WINDOWS_MISSING_RE") == run.MISSING_RE.pattern, "the link reads another missing line"
    for name, value in (("WINDOWS_TIME_STATUS", run.TIME_STATUS), ("WINDOWS_CRASH_STATUS", run.CRASH_STATUS),
                        ("WINDOWS_BASE", run.IMAGE_BASE)):
        m = re.search(r"^%s = (\w+)" % name, text, re.M)
        assert m and int(m.group(1), 0) == value, "port/link.py's %s is not %s" % (name, value)
    for option in ("--windows", "--stand-in", "--define", "--port-opt", "--reuse", "--tag", "--jobs", "--compiler"):
        assert '"%s"' % option in text, "port/link.py has no %s" % option
    for library in run.LIBRARIES:
        assert "image-%s.exe" in text or library in text
    return "2 patterns, 3 numbers and 8 options"


@check
def dry_run():
    """The commands and the environment of a run, with nothing built or
    started: no display, the prefix under build/, the data only when
    asked, host paths spelled for Wine's Z: drive."""
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--dry-run", "--script", "title", "--stand-in", "g_484b38",
                                              "--define", "A=1", "--every", "5", "--name", "dry", "--data",
                                              stage.data, "--env", "HALO2_PORT_LANGUAGE=1"), stage.env())
        assert status == 0, err
        lines = dict(l.split(": ", 1) for l in out.splitlines() if ": " in l)
        assert "--windows" in lines["build (no image yet)"] and "--stand-in g_484b38" in lines["build (no image yet)"] \
            and "--define A=1" in lines["build (no image yet)"] and "--port-opt 3" in lines["build (no image yet)"], out
        assert "--run" not in lines["build (no image yet)"] and "--windows-run" not in lines["build (no image yet)"]
        assert lines["run"].endswith("image-msvcrt.exe"), lines["run"]
        env = dict(e.split("=", 1) for e in lines["run environment"].split(", "))
        assert env["HALO2_PORT_DRIVE_D"] == "(the data folder)"
        assert env["HALO2_PORT_GAMEPAD_SCRIPT"] == "port/play/scripts/title.txt", env
        assert env["HALO2_PORT_WINDOWS_SECONDS"] == "2" and env["HALO2_PORT_GRAPHICS"] == "vulkan"
        assert env["HALO2_PORT_LANGUAGE"] == "1" and env["WINEDEBUG"] == "-all"
        assert "HALO2_PORT_WINDOW" not in env and "HALO2_PORT_SOUND_OUTPUT" not in env, \
            "a window or sound setting of the caller's reached the run"
        assert lines["no display"] == "yes"
        assert not os.path.exists(stage.out) and not os.path.exists(stage.calls), "the dry run made something"
        # no data unless asked; both libraries; software graphics
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--library", "both", "--graphics",
                                              "software"), stage.env())
        assert status == 0, err
        runs = [l for l in out.splitlines() if l.startswith("run: ")]
        assert len(runs) == 2 and runs[0].endswith("image-msvcrt.exe") and runs[1].endswith("image-ucrtbase.exe")
        assert "HALO2_PORT_DRIVE_D" not in out and "HALO2_PORT_GRAPHICS" not in out
        # the Z: spelling of a host path
        assert run.wine_path("/a/b") == "Z:/a/b"
    finally:
        stage.close()
    return "2 dry runs"


@check
def prefix_rules():
    """A Wine prefix outside build/ is refused before anything runs: the
    user's own prefixes are never used."""
    stage = Stage()
    try:
        for bad in (os.path.expanduser("~/.wine"), "/tmp/winplay-prefix", os.path.join(ROOT, "port", "prefix")):
            assert run.prefix_problem(bad), bad
            argv = stage.argv("--no-data")
            argv[argv.index("--prefix") + 1] = bad
            status, out, err = capture(argv, stage.env())
            assert status != 0 and "under build/" in err, (bad, err)
        assert not os.path.exists(stage.calls) and not os.path.exists(stage.seen), "something ran"
        assert run.prefix_problem(os.path.join(ROOT, "build", "winplay", "prefix")) is None
        env = run.wine_environment(os.path.join(ROOT, "build", "winplay", "prefix"))
        assert "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env
        assert "winemenubuilder.exe=d" in env["WINEDLLOVERRIDES"]
    finally:
        stage.close()
    return "3 prefixes refused"


@check
def whole_run_to_the_limit():
    """A whole run against the stand-ins: the image built once and used
    again, the prefix made in the scratch folder, no display, the frames
    kept, the gamepad's steps with their screens, the report and what is
    deleted."""
    stage = Stage()
    try:
        play = run.load_play()
        script = play.find_script("title")
        steps, problems = play.read_script(script)
        assert steps and not problems
        argv = stage.argv("--script", "title", "--data", stage.data, "--every", "0.5", "--frames", "5", "--png",
                          "--stand-in", "g_484b38", "--name", "one")
        status, out, err = capture(argv, stage.env(pad_line=steps[0]["line"]))
        assert status == 0, err + out
        report = stage.report("one")
        text = stage.text("one")
        with open(stage.calls) as f:
            calls = f.read().splitlines()
        assert len(calls) == 1 and "--windows" in calls[0] and "--stand-in g_484b38" in calls[0], calls
        seen = stage.seen_runs()
        assert [s["argv"][0] for s in seen] == ["cmd", os.path.join(stage.port_out, "winplay", "windows",
                                                                    "image-msvcrt.exe")], seen
        for s in seen:
            assert "DISPLAY" not in s["env"] and "WAYLAND_DISPLAY" not in s["env"], "Wine was given a display"
            assert s["env"]["WINEPREFIX"] == os.path.join(stage.out, "prefix")
            assert "HALO2_PORT_WINDOW" not in s["env"] and "HALO2_PORT_SOUND_OUTPUT" not in s["env"]
        env = seen[1]["env"]
        assert env["HALO2_PORT_ROOT"] == "Z:" + os.path.join(stage.out, "one", "root")
        assert env["HALO2_PORT_DRIVE_D"] == "Z:" + stage.data and env["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + script
        assert env["HALO2_PORT_FRAME_FILE"] == "Z:" + os.path.join(stage.out, "one", "live", "frame.bmp")
        assert env["HALO2_PORT_WINDOWS_SECONDS"] == "2" and env["WINEDEBUG"] == "-all"
        # what it reached and where it stopped
        stop = report["summary"]["stop"]
        assert stop["kind"] == "time limit" and stop["status"] == 5 and stop["started"], stop
        assert report["summary"]["reached"]["frames"] == 9, report["summary"]["reached"]
        assert "still going at the time limit of 2 s" in text
        numbers = [f["number"] for f in report["frames"]]
        assert 5 in numbers and numbers == sorted(numbers) and len(numbers) >= 2, numbers
        five = next(f for f in report["frames"] if f["number"] == 5)
        assert five["size"] == "8 x 4" and five["lit"] == 32 and five["colours"] == 1 and "frame 5 asked" in five["why"]
        assert os.path.exists(os.path.join(ROOT, five["file"])) and os.path.exists(
            os.path.join(ROOT, five["file"][:-4] + ".png"))
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        assert len(pad) == 2 and pad[0]["note"] == steps[0]["note"] and pad[0]["what"] == "start-button down", pad
        assert pad[0]["run second"] <= pad[1]["run second"]
        assert any("stand-in: g_example" in s["text"] for s in report["summary"]["said"])
        # the drives' counts, then the scratch folders gone
        drives = dict((d["drive"], d) for d in report["summary"]["drives"])
        assert drives["z"]["files"] == 1 and drives["z"]["bytes"] == 4096 and drives["n"]["bytes"] == 100, drives
        for sub in ("root", "live", "work"):
            assert not os.path.exists(os.path.join(stage.out, "one", sub)), "%s was left" % sub
        assert report["summary"]["data"] == {"files": 1, "unchanged": True}
        assert "the data folder: 1 files, not changed by the run" in text
        # no map file's name, and no path of this checkout, in the report
        whole = text + json.dumps(report)
        assert "example_level" not in whole, "a map file's name is in the report"
        assert "[map A]" in whole and "cache000.map" in whole
        assert ROOT not in text, "a local path is in the report"
        # a second run uses the image again; another setting builds anew
        status, out, err = capture(stage.argv("--no-data", "--stand-in", "g_484b38", "--name", "two"), stage.env())
        assert status == 0, err
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 1, "the image was built again"
        assert "built before with these settings" in stage.text("two")
        assert stage.report("two")["summary"].get("data") is None and not stage.report("two")["frames"]
        status, out, err = capture(stage.argv("--no-data", "--name", "three"), stage.env())
        assert status == 0, err
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 2, "other settings did not build anew"
        # --clean deletes the kept frames and keeps the reports and the prefix
        status, out, err = capture(["--out", stage.out, "--clean"], stage.env())
        assert status == 0 and not os.path.exists(os.path.join(stage.out, "one", "frames")), out + err
        assert os.path.exists(os.path.join(stage.out, "one", "report.txt"))
        assert os.path.isdir(os.path.join(stage.out, "prefix", "drive_c"))
    finally:
        stage.close()
    return "3 runs, 1 clean"


@check
def script_delay():
    """--script-delay: the run reads a copy of lane 3's script with every
    step later, each line under its own number with its comment, and the
    report's notes still fit; port/play's file is not touched."""
    stage = Stage()
    try:
        play = run.load_play()
        script = play.find_script("campaign")
        with open(script) as f:
            before = f.read()
        steps, _ = play.read_script(script)
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "12.5",
                                              "--name", "late"), stage.env(pad_line=steps[1]["line"]))
        assert status == 0, err + out
        copy = os.path.join(stage.out, "late", "gamepad-script.txt")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        later, problems = play.read_script(copy)
        assert not problems and len(later) == len(steps), problems
        for a, b in zip(steps, later):
            assert b["line"] == a["line"] and b["note"] == a["note"] and b["action"] == a["action"] and \
                b["words"] == a["words"] and abs(b["time"] - a["time"] - 12.5) < 1e-6, (a, b)
        with open(script) as f:
            assert f.read() == before, "port/play's script was changed"
        report = stage.report("late")
        assert report["settings"]["script_delay"] == 12.5 and "every step 12.5 s later" in stage.text("late")
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        assert pad and pad[0]["note"] == steps[1]["note"], pad
        # a script with times counted from the step before: only the first moves
        d = scratch()
        try:
            with open(os.path.join(d, "s.txt"), "w") as f:
                f.write("# a test script\n2 press start-button 1 # first\n+3 press a-button 1 # second\n")
            run.delayed_script(os.path.join(d, "s.txt"), 5, os.path.join(d, "t.txt"))
            got, problems = play.read_script(os.path.join(d, "t.txt"))
            assert not problems and [g["time"] for g in got] == [7.0, 10.0] and got[1]["note"] == "second", got
        finally:
            shutil.rmtree(d, ignore_errors=True)
        status, out, err = capture(stage.argv("--no-data", "--script", "title", "--script-delay", "-1"), stage.env())
        assert status != 0 and "--script-delay" in err
    finally:
        stage.close()
    return "%d steps, each 12.5 s later" % len(steps)


@check
def stop_at_a_crash():
    """A crash report read by the image's map: the faulting function, its
    offset and source file, the access, and of the stack's words only
    those that follow a call instruction."""
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--no-data", "--name", "crash"), stage.env("crash"))
        assert status == 0, err + out
        stop = stage.report("crash")["summary"]["stop"]
        assert stop["kind"] == "crash" and stop["status"] == 3 and stop["exception"] == "0xc0000005", stop
        assert stop["at"]["offset"] == "0x63" and "function_example" in stop["at"]["function"], stop["at"]
        assert stop["at"]["source"] == "src/%s.cpp" % stage.source, stop["at"]
        assert stop["access"] == "writing 0x00000010"
        # three words point into the image; one follows a call
        assert stop["stack words"] == 3 and stop["not after a call"] == 2 and len(stop["stack"]) == 1, stop
        assert "caller_example" in stop["stack"][0]["function"] and stop["stack"][0]["offset"] == "0xf"
        text = stage.text("crash")
        assert "an access violation (0xc0000005) at" in text and "writing 0x00000010" in text
        # the report written again from the run's folder says the same
        status, out, err = capture(stage.argv("--report-only", "--name", "crash"), stage.env("crash"))
        assert status == 0 and stage.report("crash")["summary"]["stop"] == stop, err
        # a crash before the game's main, outside the image
        status, out, err = capture(stage.argv("--no-data", "--name", "early"), stage.env("no-start"))
        assert status == 0, err
        stop = stage.report("early")["summary"]["stop"]
        assert stop["kind"] == "crash" and not stop["started"] and "outside the image" in stop["at"]["text"], stop
        assert "the start-up did not reach the game's main" in stage.text("early")
        # a missing function of an image built with the link's stand-ins
        status, out, err = capture(stage.argv("--no-data", "--name", "missing"), stage.env("missing"))
        assert status == 0, err
        stop = stage.report("missing")["summary"]["stop"]
        assert stop["kind"] == "missing" and "example_call" in stop["missing"] and \
            "caller_example" in stop["called from"]["function"], stop
    finally:
        stage.close()
    return "a crash, a crash before main and a missing function"


@check
def both_libraries():
    """--library both: one run for each C library DLL's image and their
    frames compared."""
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--no-data", "--library", "both", "--frames", "1,5,9", "--name",
                                              "pair"), stage.env())
        assert status == 0, err + out
        a, b = stage.report("pair-msvcrt"), stage.report("pair-ucrtbase")
        assert a["settings"]["library"] == "msvcrt" and b["settings"]["library"] == "ucrtbase"
        images = [s["argv"][0] for s in stage.seen_runs() if s["argv"][0] != "cmd"]
        assert [os.path.basename(i) for i in images] == ["image-msvcrt.exe", "image-ucrtbase.exe"], images
        with open(os.path.join(stage.out, "pair-msvcrt", "compare.txt")) as f:
            text = f.read()
        kept = len(set(f["number"] for f in a["frames"]) & set(f["number"] for f in b["frames"]))
        assert kept >= 1 and "kept under the same number in both: %d, of them the same picture (size and checksum): %d" \
            % (kept, kept) in text, text
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 1, "one build makes both images"
    finally:
        stage.close()
    return "2 runs and their comparison"


@check
def outlives_its_limit():
    """A program that does not end itself is stopped by the harness, by
    its own process group, and the report says so."""
    stage = Stage()
    try:
        argv = stage.argv("--no-data", "--name", "hang")
        argv[argv.index("--grace") + 1] = "2"
        t0 = time.time()
        status, out, err = capture(argv, stage.env("hang"))
        assert status == 0, err
        assert time.time() - t0 < 60, "the harness waited for a program that never ends"
        stop = stage.report("hang")["summary"]["stop"]
        assert stop["kind"] == "stopped by the harness" and "after its time limit" in stop["why"], stop
        assert not os.path.exists(os.path.join(stage.out, "hang", "root"))
        assert subprocess.run(["pgrep", "-f", stage.wine], capture_output=True).returncode != 0, \
            "the stand-in program is still there"
    finally:
        stage.close()
    return "stopped 2 s after its limit"


@check
def stopped_from_outside():
    """The harness stopped (SIGTERM) while a run goes: the program is
    gone, and the scratch folders with it."""
    stage = Stage()
    try:
        argv = [sys.executable, os.path.join(HERE, "run.py")] + stage.argv("--no-data", "--name", "stopped")
        argv[argv.index("--seconds") + 1] = "300"
        proc = subprocess.Popen(argv, env=stage.env("hang"), cwd=ROOT, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL,
                                preexec_fn=lambda: signal.signal(signal.SIGTERM, signal.SIG_DFL))
        root = os.path.join(stage.out, "stopped", "root")
        limit = time.time() + 60
        while time.time() < limit and not os.path.isdir(os.path.join(root, "z")):
            time.sleep(0.1)
        assert os.path.isdir(os.path.join(root, "z")), "the run did not start"
        proc.send_signal(signal.SIGTERM)
        proc.wait(60)
        assert not os.path.exists(root), "the scratch root was left"
        assert subprocess.run(["pgrep", "-f", stage.wine], capture_output=True).returncode != 0, \
            "the stand-in program is still there"
    finally:
        stage.close()
    return "the run and its scratch root gone"


@check
def files_trace():
    """The file trace's reader on lines of Wine's file channel (the channel
    names the system's open call where these lines say OpenFile; the
    reader takes any name): opens by
    drive (Z: the host's root, another drive by the prefix's link), an
    open and its answer with another thread's lines between, failed opens
    and opens for writing; the system's own files only counted."""
    d = scratch()
    try:
        root, data, prefix = os.path.join(d, "root"), os.path.join(d, "data"), os.path.join(d, "prefix")
        os.makedirs(os.path.join(root, "z"))
        os.makedirs(os.path.join(data, "maps"))
        os.makedirs(os.path.join(prefix, "dosdevices"))
        os.makedirs(os.path.join(prefix, "drive_c", "windows"))
        os.symlink("../drive_c", os.path.join(prefix, "dosdevices", "c:"))
        for path in (os.path.join(data, "maps", "example_level.map"), os.path.join(root, "z", "cache000.map"),
                     os.path.join(data, "maps", "CAPITALS-1")):
            open(path, "wb").close()

        def name(path):
            return 'L"Z:%s"' % path.replace("/", "\\\\")
        lines = [
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(data + "/maps/example_level.map"),
            "0030:trace:file:OpenFile %s GENERIC_READ GENERIC_WRITE  creation 4 attributes 0x80"
            % name(root + "/z/cache000.map"),
            "0024:trace:file:OtherCall handle=0x1234",
            "0024:trace:file:OpenFile returning 00000058",
            "0030:trace:file:OpenFile returning 0000005C",
            'port runtime: a line of the game\'s own between them',
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(root + "/z/missing.bin"),
            "0024:warn:file:OpenFile Unable to create file %s (status c0000034)" % name(root + "/z/missing.bin"),
            "0024:trace:file:OpenFile returning FFFFFFFF",
            # the same file in other letters: Windows names are not held to their case
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(data + "/MAPS/EXAMPLE_LEVEL.MAP"),
            "0024:trace:file:OpenFile returning 00000060",
            # a file the host holds in capital letters, asked for in small ones
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(data + "/maps/capitals-1"),
            "0024:trace:file:OpenFile returning 00000070",
            '0024:trace:file:OpenFile L"C:\\\\windows\\\\system.ini" GENERIC_READ  creation 3 attributes 0x80',
            "0024:trace:file:OpenFile returning 00000064",
            '0024:trace:file:OpenFile L"\\\\\\\\.\\\\pipe\\\\example" GENERIC_READ  creation 3 attributes 0x0',
            "0024:trace:file:OpenFile returning 00000068",
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(root + "/z/cache000.map"),
            "0024:trace:file:OpenFile returning 0000006C",
        ]
        drives = dict((chr(ord("a") + i), os.path.join(root, chr(ord("a") + i))) for i in range(26))
        drives["d"] = data
        rows, other = run.traced_files(lines, drives, prefix)
        got = dict(((r["drive"], r["path"].lower()), r) for r in rows)
        level = got[("d", "maps/example_level.map")]
        assert level["opens"] == 2 and level["failed"] == 0 and level["writes"] == 0 and level["kind"] == "file", level
        cache = got[("z", "cache000.map")]
        assert cache["opens"] == 2 and cache["writes"] == 1, cache
        capitals = got[("d", "maps/capitals-1")]
        assert capitals["opens"] == 1 and capitals["failed"] == 0 and capitals["kind"] == "file", capitals
        assert run.any_case(data, "MAPS/Capitals-1") == os.path.join(data, "maps", "CAPITALS-1")
        assert run.any_case(data, "maps/none") is None and run.any_case(data, ".") == data
        gone = got[("z", "missing.bin")]
        assert gone["failed"] == 1 and gone["first failure"] == "no such file" and gone["kind"] == "missing", gone
        assert other == 2 and rows[0]["path"] == "maps/example_level.map", (other, rows[0])
        assert run.host_path("C:\\\\windows\\\\system.ini", prefix) == os.path.join(
            os.path.realpath(prefix), "drive_c", "windows", "system.ini")
        assert run.host_path("\\\\\\\\.\\\\pipe\\\\example", prefix) is None
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "4 paths in 2 drives, 2 others"


@check
def traced_run():
    """A run with the file trace: Wine's file channel is asked for, the
    table is kept with map files by letter, and the channel's lines are
    taken out of the kept standard error."""
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--data", stage.data, "--trace-files", "--name", "traced"),
                                   stage.env("traced"))
        assert status == 0, err + out
        assert stage.seen_runs()[-1]["env"]["WINEDEBUG"] == "-all,+file"
        report, text = stage.report("traced"), stage.text("traced")
        paths = [(f["drive"], f["path"]) for f in report["files"]]
        assert paths == [("d", "maps/[map A]"), ("z", "cache000.map")], paths
        assert "d:\\maps\\[map A]: opened 1 time" in text and "z:\\cache000.map: opened 1 time, 1 for writing" in text
        assert "example_level" not in text + json.dumps(report)
        with open(os.path.join(stage.out, "traced", "files.tsv")) as f:
            assert "example_level" not in f.read()
        with open(os.path.join(stage.out, "traced", "stderr.txt")) as f:
            kept = f.read()
        assert "trace:file" not in kept and "port windows: start-up done" in kept, kept
        assert report["summary"]["output"]["Wine channel lines left out of stderr.txt"] == 4
        # channels asked for by name stay in the kept output
        status, out, err = capture(stage.argv("--data", stage.data, "--wine-debug=-all,+file", "--name", "raw"),
                                   stage.env("traced"))
        assert status == 0, err
        with open(os.path.join(stage.out, "raw", "stderr.txt")) as f:
            assert "trace:file:OpenFile" in f.read()
        assert stage.report("raw")["files"] is None
    finally:
        stage.close()
    return "2 files by game path"


@check
def comparison():
    """Two runs' frames side by side, a port/play run's report among
    them: the same number and the same picture, and a picture both saw
    under different numbers."""
    def frame(number, crc, lit=10, second=1.0):
        return {"number": number, "second": second, "size": "8 x 4", "lit": lit, "pixels": 32, "colours": 2,
                "crc": crc, "why": "test"}
    windows = {"settings": {"name": "w"}, "frames": [frame(1, "aa"), frame(5, "bb"), frame(9, "cc")],
               "summary": {"reached": {"frames": 9, "frames_last_changed": 2.0},
                           "stop": {"kind": "time limit", "seconds": 2, "status": 5, "started": True}}}
    linux = {"settings": {"name": "l"}, "frames": [frame(1, "aa"), frame(5, "xx", 11), frame(12, "cc")],
             "summary": {"reached": {"frames": 12, "frames_last_changed": 3.0, "seconds": 3.0},
                         "stop": {"signal": 11, "at": {"text": "function_example+0x63 (src/example.cpp)"},
                                  "what": "a read at address 0x0"}}}
    text = run.compare_text(windows, linux, "w", "l")
    assert "kept under the same number in both: 2, of them the same picture (size and checksum): 1" in text, text
    assert "frame      1: the same picture" in text and "frame      5: differs" in text
    assert "pictures both runs kept, under any number: 2" in text and "frame 9 of w is frame 12 of l" in text
    assert "screens by their count of pixels not black: 1 counts in w, 2 in l, 1 in both; of those, 1 with a " \
        "picture of the same checksum in both" in text, text
    assert "     10 pixels: frames 1,5,9 | 1,12: the same picture (colours 2,2,2 | 2,2)" in text, text
    assert "l: frame 12 (last change at 3.0 s); stopped: signal 11 at function_example+0x63" in text
    assert "w: frame 9 (last change at 2.0 s); stopped: still going at the time limit of 2 s" in text
    d = scratch()
    try:
        for name, report in (("w", windows), ("l", linux)):
            os.makedirs(os.path.join(d, name))
            with open(os.path.join(d, name, "report.json"), "w") as f:
                json.dump(report, f)
        status, out, err = capture(["--out", d, "--compare", "w", os.path.join(d, "l", "report.json")])
        assert status == 0 and out == text, err + out
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "2 reports, by name and by path"


@check
def play_is_only_read():
    """port/play's files are used as they are: loading them leaves nothing
    behind in port/play, and the scripts the harness names are there."""
    cache = os.path.join(ROOT, "port", "play", "__pycache__")
    before = sorted(os.listdir(cache)) if os.path.isdir(cache) else None
    play = run.load_play()
    for name in ("read_script", "find_script", "FrameKeeper", "frame_numbers", "frame_note_number", "MapLetters",
                 "game_path", "file_result"):
        assert hasattr(play, name), "port/play/run.py has no %s" % name
    assert (sorted(os.listdir(cache)) if os.path.isdir(cache) else None) == before, "loading it wrote into port/play"
    for script in ("campaign", "campaign-slow", "title"):
        assert os.path.isfile(play.find_script(script)), script
    return "8 names, 3 scripts"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", help="only the checks whose name has this text")
    args = ap.parse_args()
    failed = 0
    for fn in CHECKS:
        if args.k and args.k not in fn.__name__:
            continue
        try:
            note = fn()
            print("PASS  %s%s" % (fn.__name__, ": " + note if note else ""))
        except Skip as e:
            print("SKIP  %s: %s" % (fn.__name__, e))
        except AssertionError as e:
            failed += 1
            print("FAIL  %s: %s" % (fn.__name__, str(e)[:1500] or "an assertion"))
    print("port/winplay/test.py: %s" % ("%d check%s failed" % (failed, "" if failed == 1 else "s") if failed
                                        else "every check passed"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
