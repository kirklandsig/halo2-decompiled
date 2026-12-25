#!/usr/bin/env python3
"""port/winplay/test.py: checks port/winplay's run harness with no game
data, no Windows image and no Wine.

    python3 port/winplay/test.py            # every check
    python3 port/winplay/test.py -k stop    # the checks whose name has 'stop'

The checks: what the harness knows of the Windows start-up's lines and
exit statuses is what port/runtime/windows/start.c writes, and its crash
line's pattern is port/link.py's (skipped when a file is not there); the
dry run's commands and environment (no display, the harness's own prefix,
the data only when asked, every host path spelled for Wine's Z: drive);
a script run later (--script-delay) with port/play's file left as it is;
the title screen's time read from a run's frame notes, the table of
measured times and the delay made of them, and a run whose first press
began before its title screen started again; the player's executable
passed to the run and never named in a report, or put beside the data as
a link for the loader's own search; a prefix inside the checkout, Wine's
default one and a folder the harness did not make are refused, and only
the harness's own prefix is deleted; whole harness runs against stand-ins
for port/link.py and for Wine that write what a build and a run write
(the image built once and used again, frames kept, the stop's function,
offset and source file by the image's map with the stack's words that do
not follow a call left out, the gamepad's steps with their screens, the
files by game path with map files by letter and never by name, the scratch
folders deleted, the data folder found unchanged, both C libraries'
images and their comparison); a program that outlives its limit stopped
by the harness, and the harness stopped from outside; the file trace's
reader on lines of Wine's file channel; --watch's parts and a whole run
whose stand-in Wine holds the image's file mapped and writes the camera's
values into it, read by the harness from outside; --pad live's parts
(port/runtime's stand-in gamepad library: its table entry, its record's
layout, the steps on the record, its records found by its export table)
and two whole runs whose stand-in Wine maps a stand-in library's file and
plays a level whose look tests the harness answers from the camera, once
with the look stick inverted; the device answer (--answer-device) against
a stand-in level whose control the harness walks to, faces and uses; the
follow answer (--answer-follow) after a stand-in guide; the volume answer
(--answer-volume) back along the player's path into a stand-in trigger
volume; and the comparison of two runs' frames. Nothing here reads the game's data: every HALO2_PORT_*
setting is cleared first. Python 3, standard library only; scratch files
go to a temporary folder under build/winplay, and the stand-in Wine's
prefix (a few empty entries: a prefix may not be inside the checkout) to
one in the system's temporary folder; both are deleted as a check ends.
"""

import argparse
import importlib.util
import json
import math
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
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)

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


def scratch_folder(prefix="test-"):
    """A folder for one check, gone after it: under build/, never the
    system's temporary folder."""
    base = os.path.join(ROOT, "build", "winplay")
    os.makedirs(base, exist_ok=True)
    return tempfile.TemporaryDirectory(prefix=prefix, dir=base)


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
# the link's list of port files; FAKE_LEFT_OUT names one that does not
# compile for Windows: port/link.py then makes no image without the flag
left = os.environ.get("FAKE_LEFT_OUT")
with open(os.path.join(win, "port-files.tsv"), "w") as f:
    f.write("file\tWindows build\tnote\nport/runtime/files.c\tbuilt\tC\n"
            "port/runtime/gamepad_evdev.c\tnone\ta Linux backend (not in the runtime's Windows list)\n")
    if left:
        f.write("%s\tnone\tdoes not compile: use of undeclared identifier 'X'\n" % left)
if left and "--allow-left-out" not in args:
    print("windows link: failed, not linked: 1 port file does not compile for Windows and would be left out of "
          "the image: %s (--allow-left-out links the image without it)" % left)
    sys.exit(3)
# FAKE_NAMES_REFUSED names a name the images lack: the link then
# then lists it under each image's DLL line and makes no image without its flag
lacking = os.environ.get("FAKE_NAMES_REFUSED")
if lacking and "--allow-missing" not in args:
    for lib in ("msvcrt", "ucrtbase"):
        print("  %s.dll: 1 name missing" % lib)
        print("    missing from image-%s.exe: %s (platform), referred to by port/runtime/files.c" % (lib, lacking))
    print("windows link: failed, names missing: 1 name (%s); --allow-missing links the images all the same"
          % lacking)
    sys.exit(4)
# the link's list of names no object defines; FAKE_NAMES_MISSING names the
# file that refers to them: the link makes the image all the same
by = os.environ.get("FAKE_NAMES_MISSING")
if by:
    with open(os.path.join(win, "undefined.tsv"), "w") as f:
        f.write("group\tsymbol\tmangled\tobjects\treferenced by\twhere\tmissing with\n"
                "platform\texample_slot\t_example_slot\t1\t%s\tdeclared by no game source file\tmsvcrt, ucrtbase\n"
                "platform\texample_table\t_example_table\t2\t%s, port/runtime/files.c\tdeclared by no game source "
                "file\tmsvcrt, ucrtbase\n"
                "library\texample_other\t_example_other\t1\tport/runtime/files.c\tdeclared by no game source file\t"
                "ucrtbase\n" % (by, by))
# one section of code at 0x401000, 0x3000 bytes, kept at file offset 0x400,
# and one of data with nothing kept in the file at 0x404000, 0x2000 bytes
code = bytearray(0x3000)
code[0x200b:0x2010] = b"\xe8\0\0\0\0"          # a call that returns to 0x403010
head = bytearray(0x400)
head[0:2] = b"MZ"
struct.pack_into("<I", head, 0x3c, 0x80)
head[0x80:0x84] = b"PE\0\0"
struct.pack_into("<HH", head, 0x84, 0x14c, 2)   # the machine, two sections
struct.pack_into("<H", head, 0x80 + 20, 0xe0)   # the optional header's size
struct.pack_into("<I", head, 0x80 + 24 + 28, 0x400000)
struct.pack_into("<IIII", head, 0x80 + 24 + 0xe0 + 8, 0x3000, 0x1000, 0x3000, 0x400)
struct.pack_into("<I", head, 0x80 + 24 + 0xe0 + 36, 0x60000020)           # code, run and read
struct.pack_into("<IIII", head, 0x80 + 24 + 0xe0 + 40 + 8, 0x2000, 0x4000, 0, 0)
struct.pack_into("<I", head, 0x80 + 24 + 0xe0 + 40 + 36, 0xc0000080)      # data with no bytes in the file
source = os.environ.get("FAKE_SOURCE", "unknown_example")
for library in ("msvcrt", "ucrtbase"):
    with open(os.path.join(win, "image-%s.exe" % library), "wb") as f:
        f.write(bytes(head) + bytes(code))
    with open(os.path.join(win, "image-%s.map" % library), "w") as f:
        f.write(" image-%s\n\n Preferred load address is 0000000000400000\n\n" % library)
        f.write(" 0001:00000000       _main                      0000000000401000     port__link__start.obj\n")
        f.write(" 0001:00000200       ?function_example@@YAXXZ   0000000000401200     %s.obj\n" % source)
        f.write(" 0001:00002000       ?caller_example@@YAXXZ     0000000000403000     %s.obj\n" % source)
        f.write(" 0001:00002100       ?g_render_view_storage@@3Us_render_view_storage@@A 0000000000403100     "
                "%s.obj\n" % source)
        f.write(" 0002:00000000       ?g_example@@3HA            0000000000404000     %s.obj\n" % source)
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
d_folder, d_entries = os.environ.get("HALO2_PORT_DRIVE_D", ""), {}
if d_folder[:2] == "Z:" and os.path.isdir(d_folder[2:]):
    for n in sorted(os.listdir(d_folder[2:])):
        q = os.path.join(d_folder[2:], n)
        d_entries[n] = os.readlink(q) if os.path.islink(q) else None
with open(os.environ["FAKE_SEEN"], "a") as f:
    f.write(json.dumps({"argv": args, "cwd": os.getcwd(), "env": dict(os.environ), "d": d_entries}) + "\n")
if args[:1] == ["cmd"]:
    os.makedirs(os.path.join(prefix, "drive_c"), exist_ok=True)
    os.makedirs(os.path.join(prefix, "dosdevices"), exist_ok=True)
    open(os.path.join(prefix, "system.reg"), "w").close()
    sys.exit(0)
def host(path):
    assert path[:2] == "Z:", path
    return path[2:]
mode = os.environ.get("FAKE_MODE", "limit")
if mode == "no-values":
    # port/library's loader found no start-up values, and a layer that names a file it was given
    sys.stderr.write("Physics library start-up values were not found. Set HALO2_PORT_XBE.\n")
    sys.stderr.write("port example: could not read %s\n" % os.environ.get("HALO2_PORT_XBE", "nothing"))
if mode == "no-start":
    sys.stderr.write("port windows: crash: exception 0xc0000005 at 0x7bc01234 (image base 0x00400000); "
                     "reading 0x00000004\n")
    sys.exit(3)
root = host(os.environ["HALO2_PORT_ROOT"])
for drive, name, size in (("z", "cache000.map", 4096), ("n", "savegame0.bin", 100), ("u", "profile.bin", 10)):
    os.makedirs(os.path.join(root, drive), exist_ok=True)
    with open(os.path.join(root, drive, name), "wb") as f:
        f.write(b"\0" * size)
if os.environ.get("HALO2_PORT_WINDOWS_NEW_THREADS") == "1":
    # port/runtime's lines: the main thread and one more, which ends
    sys.stderr.write("port windows: new thread 0x00000024 (the main thread); stack 0x00230000 to 0x00a30000\r\n")
    sys.stderr.write("port windows: new thread 0x00000028; stack 0x00b00000 to 0x01300000\r\n")
    sys.stderr.write("port windows: ended thread 0x00000028\r\n")
sys.stderr.write("port windows: start-up done; calling main\r\n")
sys.stderr.flush()
data = os.environ.get("HALO2_PORT_DRIVE_D")
if data:
    open(os.path.join(host(data), "maps", "example_level.map"), "rb").close()
    sys.stderr.write("graphics: read d:\\maps\\example_level.map and z:\\cache000.map\n")
script = os.environ.get("HALO2_PORT_GAMEPAD_SCRIPT")
if script and mode != "follow":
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
if mode == "title":
    # a start of 25 quick frames, a pause, then the title screen's frames;
    # the script's first step comes at its own time, read from the script
    # (FAKE_LATE_PAUSE: no pause at the start, frames every 0.2 s to 6 s,
    # and the first pause later, from 6 to 9 s, as in the port pull
    # request's images); every press of the script is played
    pads = []
    with open(host(script)) as f:
        for n, text in enumerate(f, 1):
            words = text.split("#")[0].split()
            if words:
                hold = float(words[3]) if len(words) > 3 else 0.5
                pads += [(float(words[0]), "pad", (n, "down")), (float(words[0]) + hold, "pad", (n, "up"))]
    began = time.time()
    if os.environ.get("FAKE_LATE_PAUSE"):
        plan = [(0.2 * n, "frame", n) for n in range(1, 31)] + [(9.0 + 0.5 * n, "frame", 31 + n) for n in range(40)]
    else:
        plan = [(0.04 * n, "frame", n) for n in range(1, 26)] + [(5.0 + 0.5 * n, "frame", 26 + n) for n in range(40)]
    plan += pads
    limit = float(os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    for at, kind, what in sorted(plan):
        if at >= limit:
            break
        time.sleep(max(0.0, began + at - time.time()))
        if kind == "frame":
            picture(what)
        else:
            sys.stderr.write("port runtime: gamepad script: %.2f s (line %d): start-button %s\n" % (at, what[0],
                                                                                              what[1]))
            sys.stderr.flush()
    time.sleep(max(0.0, began + limit - time.time()))
    sys.stderr.write("port windows: still running after %s s; the program ends itself\n"
                     % os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    sys.exit(5)
if mode == "steps" and script:
    # every step of the script the run was given, as the runtime notes them
    at = 0.0
    with open(host(script)) as f:
        for n, text in enumerate(f, 1):
            words = text.split("#")[0].split()
            if len(words) < 2:
                continue
            at = at + float(words[0][1:]) if words[0][0] == "+" else float(words[0])
            if words[1] == "press":
                hold = float(words[3]) if len(words) > 3 else 0.5
                sys.stderr.write("port runtime: gamepad script: %.2f s (line %d): %s down\n" % (at, n, words[2]))
                sys.stderr.write("port runtime: gamepad script: %.2f s (line %d): %s up\n" % (at + hold, n, words[2]))
            else:
                sys.stderr.write("port runtime: gamepad script: %.2f s (line %d): %s\n" % (
                    at, n, " ".join(words[1:])))
    script = None
if mode == "watch" and script:
    # the image's file mapped as a program's copy of it (the harness finds
    # its header there), and the camera's two values at the map's address
    # of g_render_view_storage written as the script's sticks play: the
    # left stick moves the point, the right stick's up turns the direction
    # up; held at the idle values until the first step
    import math, mmap
    image = open(args[0], "rb")
    view = mmap.mmap(image.fileno(), 0, access=mmap.ACCESS_COPY)
    at = 0x3100
    steps = []
    with open(host(script)) as f:
        for n, text in enumerate(f, 1):
            words = text.split("#")[0].split()
            if len(words) >= 2 and words[0][0] != "+":
                steps.append((float(words[0]), n, words[1:]))
    began = last = time.time()
    limit = float(os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    x, up, left, right, i = 1.0, 0.0, 0.0, 0.0, 0
    struct.pack_into("<6f", view, at, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    while time.time() - began < limit:
        now = time.time()
        x, up, last = x + left * (now - last), up + right * 30.0 * (now - last), now
        while i < len(steps) and steps[i][0] <= now - began:
            t, n, words = steps[i]
            if words[0] == "stick" and len(words) == 4:
                if words[1] == "left":
                    left = float(words[3])
                else:
                    right = float(words[3])
            elif words[0] == "release":
                left = right = 0.0
            sys.stderr.write("port runtime: gamepad script: %.2f s (line %d): %s\n" % (t, n, " ".join(words)))
            sys.stderr.flush()
            i += 1
        if i:
            r = math.radians(up)
            struct.pack_into("<6f", view, at, x, 2.0, 3.0, math.cos(r), 0.0, math.sin(r))
        time.sleep(0.05)
    sys.stderr.write("port windows: still running after %s s; the program ends itself\n"
                     % os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    sys.exit(5)
if mode == "follow":
    # port/runtime's script reader as it follows its file: the lines there
    # at the start, then every 50 ms the whole lines added (a +TIME on the
    # first of them counts from that read, on the others from the line
    # before), each step made and noted when due; and the level of the live
    # mode (three look tests, the view down, up, down; then the move stick
    # walks), played from the script's sticks. FAKE_PAD_SEEN gets the steps
    # made, the tests passed, the point and the lines read
    import math, mmap
    image = open(args[0], "rb")
    view = mmap.mmap(image.fileno(), 0, access=mmap.ACCESS_COPY)
    at_view = 0x3100
    path = host(script)
    followed = os.environ.get("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW") == "1"
    began = last = time.time()
    limit = float(os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    level_at = float(os.environ.get("FAKE_LEVEL_AT", "3"))
    steps, offset, lines_read, previous = [], 0, 0, 0.0
    def take(text, base):
        global lines_read, previous
        first = True
        for raw in text.split("\n"):
            lines_read += 1
            words = raw.split("#")[0].split()
            if not words:
                continue
            if words[0].startswith("+"):
                t = (base if first and base is not None else previous) + float(words[0][1:])
            else:
                t = float(words[0])
            first, previous = False, t
            if words[1] == "press":
                hold = float(words[3]) if len(words) > 3 else 0.5
                steps.append([t, lines_read, "%s down" % words[2], None])
                steps.append([t + hold, lines_read, "%s up" % words[2], None])
            elif words[1] == "stick":
                steps.append([t, lines_read, "%s stick %.2f %.2f" % (words[2], float(words[3]), float(words[4])),
                              (words[2], float(words[3]), float(words[4]))])
            else:
                steps.append([t, lines_read, words[1], ("release",)])
    with open(path) as f:
        data = f.read()
    whole = data[:data.rindex("\n") + 1] if "\n" in data else ""
    offset = len(whole)
    take(whole[:-1] if whole else "", None)
    sys.stderr.write("port runtime: gamepad script: %s: %d lines, %d steps; a gamepad in the first port%s\n" % (
        script, lines_read, len(steps), "; the file is followed" if followed else ""))
    sys.stderr.flush()
    made, sticks, next_read = [], {"left": (0.0, 0.0), "right": (0.0, 0.0)}, 0.0
    pitch, x, test, still_until, passed = 0.0, 5.0, 0, 0.0, False
    struct.pack_into("<6f", view, at_view, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    while time.time() - began < limit:
        now = time.time()
        dt, last, t = now - last, now, now - began
        if followed and t >= next_read:
            next_read = t + 0.05
            with open(path) as f:
                f.seek(offset)
                data = f.read()
            if "\n" in data:
                whole = data[:data.rindex("\n") + 1]
                offset += len(whole)
                before = len(steps)
                take(whole[:-1], t)
                sys.stderr.write("port runtime: gamepad script: %.2f s: %d more steps read (up to line %d)\n" % (
                    t, len(steps) - before, lines_read))
        for step in sorted((s for s in steps if s[0] <= t and s not in made), key=lambda s: (s[0], s[1])):
            made.append(step)
            if step[3] and step[3][0] == "release":
                sticks = {"left": (0.0, 0.0), "right": (0.0, 0.0)}
            elif step[3]:
                sticks[step[3][0]] = (step[3][1], step[3][2])
            sys.stderr.write("port runtime: gamepad script: %.2f s (line %d): %s\n" % (t, step[1], step[2]))
        sys.stderr.flush()
        ry, ly = sticks["right"][1], sticks["left"][1]
        if t >= level_at:
            if now >= still_until:
                pitch = max(-85.0, min(85.0, pitch + ry * 300.0 * dt))
                if test < 3 and pitch * (-1, 1, -1)[test] > 30:
                    test, passed = test + 1, True
                if passed and ry == 0:
                    still_until, passed = now + 1.0, False
            if test >= 3:
                x += ly * 2.0 * dt
            r = math.radians(pitch)
            struct.pack_into("<6f", view, at_view, x, 2.0, 3.0, math.cos(r), 0.0, math.sin(r))
        time.sleep(0.02)
    with open(os.environ["FAKE_PAD_SEEN"], "w") as f:
        json.dump({"made": [[round(s[0], 2), s[1], s[2]] for s in made], "tests": test, "x": x,
                   "lines read": lines_read}, f)
    sys.stderr.write("port windows: still running after %s s; the program ends itself\n"
                     % os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    sys.exit(5)
if mode == "live":
    # the live pad: the image's file mapped (the harness finds the process
    # by its header) and the stand-in gamepad library's file mapped as a
    # program's private copy, whose first record the harness writes. A
    # level comes at FAKE_LEVEL_AT: three look tests (the view down, up,
    # down), each passed by the view going 30 degrees that way, the view
    # held still for a second once the stick is let go after each, a pushed
    # look stick moving it
    # 300 degrees a second (FAKE_INVERTED: the other way); then the look
    # is free and the move stick moves the point. Every change of the buttons is noted in
    # FAKE_PAD_SEEN, and the tests passed at the end
    import math, mmap
    image = open(args[0], "rb")
    view = mmap.mmap(image.fileno(), 0, access=mmap.ACCESS_COPY)
    library = open(host(os.environ["HALO2_PORT_GAMEPAD_LIBRARY"]), "rb")
    pad = mmap.mmap(library.fileno(), 0, access=mmap.ACCESS_COPY)
    at, record = 0x3100, 0x400
    began = last = time.time()
    limit = float(os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    level_at = float(os.environ.get("FAKE_LEVEL_AT", "3"))
    sign = -1.0 if os.environ.get("FAKE_INVERTED") else 1.0
    pitch, x, test, still_until, passed, seen, buttons_before = 0.0, 5.0, 0, 0.0, False, [], None
    struct.pack_into("<6f", view, at, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    while time.time() - began < limit:
        now = time.time()
        dt, last, t = now - last, now, now - began
        plugged, buttons, lt, rt, lx, ly, rx, ry = struct.unpack_from("<iHBBhhhh", pad, record)
        if (plugged, buttons) != buttons_before:
            seen.append([round(t, 2), plugged, buttons])
            buttons_before = (plugged, buttons)
        if t >= level_at:
            if now >= still_until:
                pitch = max(-85.0, min(85.0, pitch + sign * ry / 32767.0 * 300.0 * dt))
                if test < 3 and pitch * (-1, 1, -1)[test] > 30:
                    test, passed = test + 1, True
                if passed and ry == 0:
                    still_until, passed = now + 1.0, False
            if test >= 3:
                x += ly / 32767.0 * 2.0 * dt
            r = math.radians(pitch)
            struct.pack_into("<6f", view, at, x, 2.0, 3.0, math.cos(r), 0.0, math.sin(r))
        time.sleep(0.02)
    with open(os.environ["FAKE_PAD_SEEN"], "w") as f:
        json.dump({"seen": seen, "tests": test, "x": x}, f)
    sys.stderr.write("port windows: still running after %s s; the program ends itself\n"
                     % os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    sys.exit(5)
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
                     "0x00000010; stack: 0x00404010 0x00403010 0x00402001 0x00401105\n")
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
        # the stand-in prefix: outside the checkout, as the harness asks
        # (in the harness's own cache folder, not the system's temporary one)
        home = os.path.dirname(run.default_prefix())
        os.makedirs(home, exist_ok=True)
        self.prefix_home = tempfile.mkdtemp(prefix="test-prefix-", dir=home)
        self.prefix = os.path.join(self.prefix_home, "prefix")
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
                "--prefix", self.prefix, "--letters", os.path.join(self.dir, "letters.tsv"),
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
        shutil.rmtree(self.prefix_home, ignore_errors=True)


# ---------------------------------------------------------------- the checks

@check
def program_threads():
    """--new-threads: the run is given the setting,
    the start-up's thread lines are counted apart from the layers' other
    lines (the main thread, the stacks' sizes, the threads still running),
    and a run without it has neither; the lines' pattern reads what
    port/runtime/windows/start.c writes."""
    stage = Stage()
    try:
        status, o, err = capture(stage.argv("--no-data", "--new-threads", "--name", "threads"), stage.env())
        assert status == 0, err + o
        assert stage.seen_runs()[-1]["env"].get(run.NEW_THREADS_SETTING) == "1"
        report, text = stage.report("threads"), stage.text("threads")
        t = report["summary"]["threads"]
        assert (t["new"], t["ended"], t["most at once"], t["main"], t["running"]) == (2, 1, 2, "0x00000024",
                                                                                    ["0x00000024"]), t
        assert t["stacks"] == {"8192": 2}, t
        assert not [x for x in report["summary"]["said"] if "thread 0x" in x["text"]], report["summary"]["said"]
        assert "the program's threads (the start-up's lines, --new-threads): 2 began, 1 ended, at most 2 at once, " \
            "1 still running at the end; the main thread 0x00000024; stack sizes 8192 KB: 2" in text, text
        status, o, err = capture(stage.argv("--no-data", "--name", "plain"), stage.env())
        assert status == 0, err + o
        assert run.NEW_THREADS_SETTING not in stage.seen_runs()[-1]["env"]
        assert "threads" not in stage.report("plain")["summary"]
    finally:
        stage.close()
    path = os.path.join(ROOT, "port", "runtime", "windows", "start.c")
    if os.path.isfile(path):
        with open(path) as f:
            text = f.read()
        for piece in ("port windows: new thread ", " (the main thread)", "; stack ", " to ",
                      "port windows: ended thread ", run.NEW_THREADS_SETTING):
            assert piece in text, "the start-up no longer writes %r" % piece
    return "2 runs: 3 lines counted apart, 1 run without the setting"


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
    def ends_with_status(body, status):
        # the status written as its number or as a name the start-up defines to it
        names = [str(status)] + re.findall(r"^#define (\w+) %d\b" % status, text, re.M)
        return any(re.search(r"\b\w+\(%s\);\s*\}\s*$" % re.escape(name), body) for name in names)
    def own_body(name, end):
        # the function's own body, up to its closing brace at a line's
        # start: a function the start-up adds after it, before the next
        # section, is not part of it
        body = text[text.index(name):text.index(end)]
        return body[:body.index("\n}\n") + 2] if "\n}\n" in body else body
    crash_body = own_body("port_crashed(", "/* ---- exit and on_exit")
    assert ends_with_status(crash_body, run.CRASH_STATUS), "the crash report's exit status changed"
    watchdog = own_body("port_watchdog(", "/* ---- the entry point")
    assert ends_with_status(watchdog, run.TIME_STATUS), "the time limit's exit status changed"
    assert "HALO2_PORT_WINDOWS_SECONDS" in text
    return "the start-up's line before main, its crash line's pieces, the time limit's line and both statuses"


@check
def link_patterns():
    """The crash and missing-function patterns are port/link.py's own, and
    the options the harness passes are ones the link has."""
    folder, text = os.path.join(ROOT, "port", "linker"), ""      # port/link.py's modules
    for name in sorted(os.listdir(folder)):
        if name.endswith(".py"):
            with open(os.path.join(folder, name)) as f:
                text += f.read()

    def literal(name):
        m = re.search(r"^%s = re\.compile\(((?:\s*r\"(?:[^\"\\]|\\.)*\"\s*)+)\)" % name, text, re.M)
        assert m, "port/link.py has no %s" % name
        return "".join(re.findall(r'r"((?:[^"\\]|\\.)*)"', m.group(1)))
    assert literal("WINDOWS_CRASH_RE") == run.CRASH_RE.pattern, "the link reads another crash line"
    assert literal("WINDOWS_MISSING_RE") == run.MISSING_RE.pattern, "the link reads another missing line"
    for name, value in (("WINDOWS_TIME_STATUS", run.TIME_STATUS), ("WINDOWS_BASE", run.IMAGE_BASE)):
        m = re.search(r"^%s = (\w+)" % name, text, re.M)
        assert m and int(m.group(1), 0) == value, "port/link.py's %s is not %s" % (name, value)
    for option in ("--windows", "--stand-in", "--define", "--port-opt", "--reuse", "--tag", "--jobs", "--compiler"):
        assert '"%s"' % option in text, "port/link.py has no %s" % option
    for library in run.LIBRARIES:
        assert "image-%s.exe" in text or library in text
    return "2 patterns, 2 numbers and 8 options"


@check
def dry_run():
    """The commands and the environment of a run, with nothing built or
    started: no display, the harness's own prefix, the data only when
    asked, host paths spelled for Wine's Z: drive."""
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--dry-run", "--script", "title", "--stand-in", "g_484b38",
                                              "--define", "A=1", "--every", "5", "--name", "dry", "--data",
                                              stage.data, "--env", "HALO2_PORT_LANGUAGE=1", "--script-delay", "0"),
                                   stage.env())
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
        assert lines["no display"] == "yes" and lines["script delay"] == "0 s", lines
        assert not os.path.exists(stage.out) and not os.path.exists(stage.calls), "the dry run made something"
        # the delay left to the harness: nothing measured in this scratch
        # folder yet, so the fallback; the run would read a copy
        status, out, err = capture(stage.argv("--dry-run", "--script", "title", "--name", "dry", "--data",
                                              stage.data), stage.env())
        assert status == 0, err
        lines = dict(l.split(": ", 1) for l in out.splitlines() if ": " in l)
        play = run.load_play()
        first = run.first_press(play.read_script(play.find_script("title"))[0])
        want = run.auto_delay(first, [])[0]
        assert want > 0 and lines["script delay"].startswith("%g s (auto: no title time measured here yet" % want), lines
        assert "gamepad-script.txt" in lines["run environment"], lines
        assert not os.path.exists(stage.out), "the dry run made something"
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
    return "3 dry runs"


@check
def prefix_rules():
    """The harness's Wine prefix is outside the checkout (a prefix links a
    drive to the whole disk) and is its own: a folder inside the checkout,
    Wine's default prefix, the home folder and a folder with things in it
    that the harness did not mark are refused before anything runs. Only
    a marked prefix is deleted, and never while a Wine server runs in it."""
    stage = Stage()
    try:
        foreign = os.path.join(stage.prefix_home, "someone-elses")
        os.makedirs(os.path.join(foreign, "drive_c"))
        open(os.path.join(foreign, "system.reg"), "w").close()
        inside = (os.path.join(ROOT, "build", "winplay", "prefix"), os.path.join(ROOT, "port", "prefix"), ROOT)
        others = (os.path.expanduser("~/.wine"), os.path.expanduser("~"), foreign)
        for bad in inside + others:
            assert run.prefix_problem(bad), bad
            argv = stage.argv("--no-data")
            argv[argv.index("--prefix") + 1] = bad
            status, out, err = capture(argv, stage.env())
            assert status != 0 and "Wine prefix" in err, (bad, err)
            assert ("outside the checkout" in err) == (bad in inside), (bad, err)
        assert not os.path.exists(stage.calls) and not os.path.exists(stage.seen), "something ran"
        assert os.listdir(foreign) == ["drive_c", "system.reg"] or sorted(os.listdir(foreign)) == \
            ["drive_c", "system.reg"], "a refused folder was written to"
        # a work tree's main checkout counts as the checkout too
        tree = os.path.join(stage.dir, "tree")
        os.makedirs(tree)
        with open(os.path.join(tree, ".git"), "w") as f:
            f.write("gitdir: %s\n" % os.path.join(stage.dir, "main", ".git", "worktrees", "tree"))
        assert run.checkout_folders(tree) == [os.path.realpath(tree), os.path.realpath(os.path.join(stage.dir, "main"))]
        assert run.prefix_problem(os.path.join(stage.dir, "main", "build", "prefix"), tree)
        # the harness's own: a folder not there yet, an empty one, a marked one
        assert run.prefix_problem(stage.prefix) is None
        os.makedirs(stage.prefix)
        assert run.prefix_problem(stage.prefix) is None
        run.mark_prefix(stage.prefix)
        os.makedirs(os.path.join(stage.prefix, "drive_c"))
        assert run.prefix_problem(stage.prefix) is None
        # the default: the setting's folder, or one in the user's cache folder; never in the checkout
        saved = dict((k, os.environ.get(k)) for k in (run.PREFIX_SETTING, "XDG_CACHE_HOME"))
        try:
            os.environ.pop(run.PREFIX_SETTING, None)
            os.environ["XDG_CACHE_HOME"] = os.path.join(stage.prefix_home, "cache")
            assert run.default_prefix() == os.path.join(stage.prefix_home, "cache", "halo2-port-winplay", "prefix")
            os.environ.pop("XDG_CACHE_HOME")
            assert run.default_prefix().startswith(os.path.expanduser("~") + os.sep)
            assert not (os.path.realpath(run.default_prefix()) + os.sep).startswith(os.path.realpath(ROOT) + os.sep)
            os.environ[run.PREFIX_SETTING] = stage.prefix
            assert run.default_prefix() == stage.prefix
        finally:
            for k, v in saved.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
        env = run.wine_environment(stage.prefix)
        assert env["WINEPREFIX"] == stage.prefix
        assert "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env
        assert "winemenubuilder.exe=d" in env["WINEDLLOVERRIDES"]
        # deleting: not a foreign folder, not while a server runs, then the marked one
        done, why = run.delete_prefix(foreign)
        assert not done and os.path.isdir(os.path.join(foreign, "drive_c")), why
        status, out, err = capture(["--prefix", foreign, "--delete-prefix"], stage.env())
        assert status != 0 and "the prefix is kept" in err and os.path.isdir(os.path.join(foreign, "drive_c")), err
        folders = run.server_folders(stage.prefix)
        assert len(folders) >= 2 and all(os.path.basename(f).startswith("server-") for f in folders)
        assert not run.server_running(stage.prefix)
        # a server's socket in the user's run folder, where some systems' Wine keeps it, holds the prefix
        saved = os.environ.get("XDG_RUNTIME_DIR")
        try:
            os.environ["XDG_RUNTIME_DIR"] = os.path.join(stage.prefix_home, "run")
            there = os.path.join(stage.prefix_home, "run", "wine", os.path.basename(folders[0]))
            os.makedirs(there)
            open(os.path.join(there, "socket"), "w").close()
            assert run.server_running(stage.prefix)
            done, why = run.delete_prefix(stage.prefix, wait=0)
            assert not done and "server" in why and os.path.isdir(stage.prefix), why
            shutil.rmtree(there)
            assert not run.server_running(stage.prefix)
        finally:
            if saved is None:
                os.environ.pop("XDG_RUNTIME_DIR", None)
            else:
                os.environ["XDG_RUNTIME_DIR"] = saved
        real_running = run.server_running
        try:
            run.server_running = lambda prefix: True
            done, why = run.delete_prefix(stage.prefix, wait=0)
            assert not done and "server" in why and os.path.isdir(stage.prefix), why
        finally:
            run.server_running = real_running
        status, out, err = capture(["--prefix", stage.prefix, "--delete-prefix"], stage.env())
        assert status == 0 and "is deleted" in out and not os.path.exists(stage.prefix), out + err
        status, out, err = capture(["--prefix", stage.prefix, "--delete-prefix"], stage.env())
        assert status == 0 and "no Wine prefix to delete" in out, out + err
        assert not os.path.exists(stage.seen), "Wine was started"
    finally:
        stage.close()
    return "6 prefixes refused, 1 deleted"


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
                          "--stand-in", "g_484b38", "--name", "one", "--script-delay", "0")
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
            assert s["env"]["WINEPREFIX"] == stage.prefix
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
        # each kept frame against the one before: the stand-in's pictures are one colour each
        assert report["frames"][0]["changed"] is None, report["frames"][0]
        for before, f in zip(report["frames"], report["frames"][1:]):
            assert f["changed"] == (0 if f["crc"] == before["crc"] else 32), (before, f)
        assert "pixels that differ from the kept frame before" in stage.text("one")
        row, other = bytes([1, 2, 3, 255] * 4), bytes([1, 2, 3, 0, 9, 2, 3, 255, 1, 2, 3, 255, 1, 2, 4, 255])
        assert run.pixels_changed([row, row], [row, row]) == 0
        assert run.pixels_changed([row, row], [row, other]) == 2, "the fourth byte counted, or a pixel missed"
        assert run.pixels_changed([row], [row, row]) is None and run.pixels_changed([row], [row[:8]]) is None
        # colour values far apart: 16 levels or more always, 8 or fewer never, the fourth byte never
        def one(blue, green, red, fourth=255):
            return bytes([blue, green, red, fourth])
        near, far = [one(10, 10, 10) + one(100, 100, 100)], [one(18, 2, 10, 0) + one(116, 84, 100)]
        assert run.values_far(near, near) == 0 and run.values_far(near, far) == 2, run.values_far(near, far)
        assert run.pixels_changed(near, far) == 2
        assert run.values_far([one(0, 0, 0)], [one(255, 255, 255, 0)]) == 3
        assert run.values_far([one(40, 40, 40)], [one(47, 33, 44)]) == 0
        assert run.values_far([row], [row, row]) is None
        for before, f in zip(report["frames"], report["frames"][1:]):
            assert f["far"] == (0 if f["crc"] == before["crc"] else 32), (before, f)
        assert report["frames"][0]["far"] is None
        assert five["size"] == "8 x 4" and five["lit"] == 32 and five["colours"] == 1 and "frame 5 asked" in five["why"]
        assert os.path.exists(os.path.join(ROOT, five["file"])) and os.path.exists(
            os.path.join(ROOT, five["file"][:-4] + ".png"))
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        assert len(pad) == 2 and pad[0]["note"] == steps[0]["note"] and pad[0]["what"] == "start-button down", pad
        assert pad[0]["run second"] <= pad[1]["run second"]
        assert all(p["run second"] <= p["read second"] + 1e-6 for p in pad) and \
            "by the runtime's clock; the harness read these notes" in text, pad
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
        assert os.path.isdir(os.path.join(stage.prefix, "drive_c"))
        assert os.path.isfile(os.path.join(stage.prefix, run.PREFIX_MARK)), "the new prefix has no mark"
    finally:
        stage.close()
    return "3 runs, 1 clean"


@check
def script_delay():
    """--script-delay: the run reads a copy of port/play's script with every
    step later, each line under its own number with its comment, and the
    report's notes still fit; port/play's file is not touched."""
    stage = Stage()
    try:
        play = run.load_play()
        script = run.timed_script(play, play.find_script("campaign"))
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
        # --script-hold: every press held that long or longer, the times as
        # they were; a press with no hold of its own gets one, a longer
        # hold stays, other steps are left alone
        d = scratch()
        try:
            with open(os.path.join(d, "s.txt"), "w") as f:
                f.write("1 press start-button 3 # a\n5 press a-button # b\n9 press a-button 12 # c\n"
                        "30 down x-button # d\n31 up x-button\n")
            run.delayed_script(os.path.join(d, "s.txt"), 0, os.path.join(d, "t.txt"), 8)
            got, problems = play.read_script(os.path.join(d, "t.txt"))
            assert not problems and [g["time"] for g in got] == [1.0, 5.0, 9.0, 30.0, 31.0], got
            assert [g["words"] for g in got[:3]] == [["start-button", "8"], ["a-button", "8"], ["a-button", "12"]], got
            assert got[3]["words"] == ["x-button"] and [g["note"] for g in got[:4]] == ["a", "b", "c", "d"], got
        finally:
            shutil.rmtree(d, ignore_errors=True)
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "0",
                                              "--script-hold", "7.5", "--name", "held"),
                                   stage.env(pad_line=steps[0]["line"]))
        assert status == 0, err + out
        copy = os.path.join(stage.out, "held", "gamepad-script.txt")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        held, problems = play.read_script(copy)
        assert not problems and [h["time"] for h in held] == [s["time"] for s in steps]
        assert all(h["words"][1] == ("7.5" if len(s["words"]) < 2 or float(s["words"][1]) < 7.5 else s["words"][1])
                   for h, s in zip(held, steps) if h["action"] == "press"), held
        assert stage.report("held")["settings"]["script_hold"] == 7.5
        assert "every press held 7.5 s or longer" in stage.text("held")
        with open(script) as f:
            assert f.read() == before, "port/play's script was changed"
    finally:
        stage.close()
    return "%d steps, each 12.5 s later; presses held 8 and 7.5 s or longer" % len(steps)


@check
def difficulty_taps():
    """--difficulty: the run's copy of port/play's campaign script
    keeps every line under its own number, with the direction pad's taps
    added after them, DIFFICULTY_LEAD seconds before the press whose
    comment names the difficulty screen (moved by the script's delay):
    one up for easy, one down for heroic, two for legendary, none for
    normal; the settings name it; a script with no such line is refused
    before Wine runs."""
    stage = Stage()
    try:
        play = run.load_play()
        script = run.timed_script(play, play.find_script("campaign"))
        steps, _ = play.read_script(script)
        choose = [st for st in steps if run.DIFFICULTY_LINE in st["note"]]
        assert len(choose) == 1, "port/play's campaign script has no line naming the difficulty screen"
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "3",
                                              "--difficulty", "easy", "--name", "easy"), stage.env())
        assert status == 0, err + out
        copy = os.path.join(stage.out, "easy", "gamepad-script.txt")
        got, problems = play.read_script(copy)
        assert not problems and len(got) == len(steps) + 1, problems
        for a, b in zip(steps, got):
            assert (a["line"], a["action"], a["words"], a["note"]) == (b["line"], b["action"], b["words"],
                                                                      b["note"]), (a, b)
        tap = got[-1]
        assert tap["action"] == "tap" and tap["words"] == ["dpad-up"] and \
            abs(tap["time"] - (choose[0]["time"] + 3 - run.DIFFICULTY_LEAD)) < 1e-6, tap
        assert stage.report("easy")["settings"]["difficulty"] == "easy"
        lines = ["10 press a-button 8  # choose difficulty: A"]
        assert run.difficulty_lines(lines, "normal") == []
        heroic = run.difficulty_lines(lines, "heroic")
        assert [l.split()[:3] for l in heroic] == [["2", "tap", "dpad-down"]], heroic
        legendary = run.difficulty_lines(lines, "legendary")
        assert [l.split()[:3] for l in legendary] == [["2", "tap", "dpad-down"], ["3", "tap", "dpad-down"]], legendary
        status, out, err = capture(stage.argv("--no-data", "--script", "title", "--difficulty", "easy", "--name",
                                              "no-screen"), stage.env())
        assert status != 0 and "--difficulty: no line of the script names the difficulty screen" in err, err
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--name", "plain"), stage.env())
        assert status == 0 and stage.report("plain")["settings"]["difficulty"] == "normal", err + out
    finally:
        stage.close()
    return "3 runs: easy's tap after the script's lines, a script with no such screen refused, normal"


@check
def second_script():
    """--then: a second script's steps follow the first's in the run's
    copy, from --then-at or a gap after the first script's last step, and
    with --then-repeat round after round to the time limit; the first
    script's lines keep their numbers; the report lists the first round
    and counts the later ones, and the second script's presses are not
    counted among the menus' presses. The harness's own scripts read
    clean and press no button."""
    stage = Stage()
    try:
        play = run.load_play()
        campaign = run.timed_script(play, play.find_script("campaign"))
        steps, _ = play.read_script(campaign)
        with open(campaign) as f:
            first_lines = sum(1 for _ in f)
        d = stage.dir
        second = os.path.join(d, "second.txt")
        with open(second, "w") as f:
            f.write("# a test's second script\n0 stick left 0 1 # forward\n+1 press a-button 0.5 # a tap\n"
                    "\n3 release # the round's end\n")
        tsteps, problems = play.read_script(second)
        assert not problems and run.script_end(tsteps) == 3.0, (problems, run.script_end(tsteps))
        assert run.script_end(steps, 8) == max(s["time"] for s in steps) + 8
        assert run.script_end([]) == 0.0
        # the copy: the first script's lines as they were, then the rounds
        then = {"path": second, "at": 100.0, "length": 3.0, "rounds": 3}
        out = os.path.join(d, "copy.txt")
        run.delayed_script(campaign, 5, out, 0, then)
        got, problems = play.read_script(out)
        assert not problems and then["first_line"] == first_lines + 1, (problems, then)
        head = [g for g in got if g["line"] <= first_lines]
        assert [(g["line"], g["time"] - 5, g["note"]) for g in head] == [(x["line"], x["time"], x["note"])
                                                                         for x in steps], head
        tail = [g for g in got if g["line"] > first_lines]
        assert [g["time"] for g in tail] == [105.0, 106.0, 108.0, 108.0, 109.0, 111.0, 111.0, 112.0, 114.0], tail
        assert [g["note"] for g in tail[:3]] == ["forward", "a tap", "the round's end"], tail[:3]
        assert tail[1]["words"] == ["a-button", "0.5"], "a second script's press was held longer"
        with open(out) as f:
            assert f.read().count("a test's second script") == 1, "a comment line repeated in every round"
        # by name: the harness's own scripts; a name that is none; options without --then
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--script", "campaign", "--script-delay", "0",
                                            "--then", "walk", "--then-repeat", "--seconds", "400"), stage.env())
        walk, problems = play.read_script(os.path.join(HERE, "scripts", "walk.txt"))
        assert status == 0 and "second script: port/winplay/scripts/walk.txt (%d steps) from script second %g, " \
            "repeated every %g s" % (len(walk), run.script_end(steps) + run.THEN_GAP, run.script_end(walk)) in o, o + err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--then", "no-such-script"), stage.env())
        assert status != 0 and "no second script" in err and "walk" in err, err
        for bad in (["--then-repeat"], ["--then-at", "5"]):
            status, o, err = capture(stage.argv("--dry-run", "--no-data", *bad), stage.env())
            assert status != 0 and "need --then" in err, err
        broken = os.path.join(d, "broken.txt")
        with open(broken, "w") as f:
            f.write("1 press no-such-button\n")
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--then", broken), stage.env())
        assert status != 0 and "broken.txt: line 1" in err, err
        assert not os.path.exists(stage.seen), "something ran"
        # a whole run: the stand-in notes every step of the copy it was given
        status, o, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "0", "--then",
                                            second, "--then-at", "300", "--then-repeat", "--seconds", "310",
                                            "--name", "then"), dict(stage.env("steps"), HALO2_PORT_WINDOWS_SECONDS="1"))
        assert status == 0, err + o
        report, text = stage.report("then"), stage.text("then")
        t = report["settings"]["then"]
        assert t["at"] == 300 and t["length"] == 3 and t["rounds"] == 4 and t["first_line"] == first_lines + 1 \
            and t["steps"] == 3 and t["path"].endswith("second.txt") and t["later_line"] == first_lines + 7, t
        copy = os.path.join(stage.out, "then", "gamepad-script.txt")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        mine = [p for p in pad if p["line"] > first_lines]
        assert len(mine) == 4 * 4 and [p["note"] for p in mine[:4]] == ["forward", "a tap", "a tap",
                                                                        "the round's end"], mine[:4]
        assert [p["note"] for p in pad if p["line"] <= first_lines][0] == steps[0]["note"]
        assert "then %s (3 steps) from script second 300, repeated every 3 s, 4 rounds" % t["path"] in text, text
        assert "and 12 steps of the second script's later rounds" in text, text
        assert text.count("the round's end") == 1, "the later rounds' steps are listed"
        # the menus' presses are the first script's alone
        assert all(p["line"] <= first_lines for p in report["summary"].get("presses", [])), report["summary"]["presses"]
        # a second script with no first one
        status, o, err = capture(stage.argv("--no-data", "--then", second, "--name", "alone"), stage.env("steps"))
        assert status == 0, err + o
        t = stage.report("alone")["settings"]["then"]
        assert t["at"] == 0 and t["rounds"] == 1 and t["first_line"] == 1, t
        got, problems = play.read_script(os.path.join(stage.out, "alone", "gamepad-script.txt"))
        assert not problems and [g["time"] for g in got] == [0.0, 1.0, 3.0], got
        # the harness's own scripts: readable, a header, sticks and releases only, no map named
        names = sorted(n for n in os.listdir(os.path.join(HERE, "scripts")) if n.endswith(".txt"))
        assert "walk.txt" in names
        for n in names:
            path = os.path.join(HERE, "scripts", n)
            own, problems = play.read_script(path)
            assert own and not problems, (n, problems)
            assert all(x["action"] in ("stick", "release") for x in own), "%s presses a button" % n
            with open(path) as f:
                body = f.read()
            assert body.startswith("# port/winplay/scripts/%s:" % n) and ".map" not in body, n
            assert run.script_end(own) >= 1, "%s is too short a round to repeat" % n
    finally:
        stage.close()
    return "3 rounds in a copy, 2 runs, %d of the harness's scripts" % len(names)


@check
def left_out_images():
    """A port file that does not compile for Windows: a link that refuses
    the image without --allow-left-out stops the harness with the link's
    own line and the flag named, before Wine runs; with the flag the link
    is asked for the image, the build's note keeps it (an image built
    without it is built anew), and the report calls the image a scratch
    one and names the file, not a file left out by rule; an older link
    that knows no such flag is not given it; an image with no list says
    nothing of it."""
    stage = Stage()
    try:
        env = dict(stage.env(), FAKE_LEFT_OUT="port/library/example.c")
        status, o, err = capture(stage.argv("--no-data", "--name", "refused"), env)
        assert status != 0 and "the link made no msvcrt image (exit 3" in err and \
            "windows link: failed, not linked: 1 port file" in err and "with --allow-left-out the harness" in err, err
        assert not os.path.exists(stage.seen), "Wine ran without an image"
        status, o, err = capture(stage.argv("--no-data", "--allow-left-out", "--name", "allowed"), env)
        assert status == 0, err + o
        with open(stage.calls) as f:
            calls = f.read().splitlines()
        assert "--allow-left-out" not in calls[0].split() and "--allow-left-out" in calls[1].split(), calls
        report, text = stage.report("allowed"), stage.text("allowed")
        assert report["settings"]["left_out"] == [{"file": "port/library/example.c", "why": "left out: does not "
                                                   "compile: use of undeclared identifier 'X'"}], report["settings"]
        assert "a scratch image: port files left out of it or built from a scratch form: port/library/example.c" \
            in text and "gamepad_evdev" not in text, text
        note = os.path.join(stage.port_out, "winplay", "windows", "winplay-build.json")
        with open(note) as f:
            assert json.load(f).get("allow_left_out") is True
        status, o, err = capture(stage.argv("--no-data", "--name", "plain"), stage.env())
        assert status == 0, err + o
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 3, "an image built with --allow-left-out was used without it"
        report, text = stage.report("plain"), stage.text("plain")
        assert report["settings"]["left_out"] == [] and "a scratch image" not in text, text
        # an older link: no such flag in its text, the file left out by itself
        old_link = os.path.join(stage.dir, "old_link.py")
        with open(stage.link) as f:
            body = f.read().replace('if left and "--allow-left-out" not in args:', "if False:").replace(
                "--allow-left-out", "the flag")
        assert "--allow-left-out" not in body
        with open(old_link, "w") as f:
            f.write(body)
        os.chmod(old_link, 0o755)
        status, o, err = capture(stage.argv("--no-data", "--allow-left-out", "--link", old_link, "--tag", "old",
                                            "--name", "older"), env)
        assert status == 0, err + o
        with open(stage.calls) as f:
            last = f.read().splitlines()[-1].split()
        assert "--allow-left-out" not in last and "old" in last, last
        assert stage.report("older")["settings"]["left_out"][0]["file"] == "port/library/example.c"
        # a scratch form built in a file's place counts too; a list's absence says nothing
        d = os.path.join(stage.dir, "img")
        os.makedirs(d)
        with open(os.path.join(d, run.PORT_FILES_NAME), "w") as f:
            f.write("file\tWindows build\tnote\nport/library/a.c\tbuilt\tfrom x.c in its place "
                    "(--windows-source); C\nport/library/b.c\tnone\tneeds <x.h>\n")
        got = run.image_left_out(os.path.join(d, "image-msvcrt.exe"))
        assert got == [("port/library/a.c", "built from a scratch form: from x.c in its place (--windows-source)"),
                       ("port/library/b.c", "left out: needs <x.h>")], got
        assert run.image_left_out(os.path.join(stage.dir, "nowhere", "image-msvcrt.exe")) == []
        # names an image lacks fail the step too, with
        # their own flag; the harness's message names it and the names
        env = dict(stage.env(), FAKE_NAMES_REFUSED="example_gone")
        status, o, err = capture(stage.argv("--no-data", "--tag", "gone", "--name", "gone"), env)
        assert status != 0 and "the link made no msvcrt image (exit 4" in err and \
            "windows link: failed, names missing: 1 name" in err and "with --allow-missing the harness" in err and \
            "this image lacks 1 name: example_gone (platform)" in err, err
        status, o, err = capture(stage.argv("--no-data", "--tag", "gone", "--allow-missing", "--name", "gone2"), env)
        assert status == 0, err + o
        with open(stage.calls) as f:
            assert "--allow-missing" in f.read().splitlines()[-1].split()
        log = os.path.join(stage.dir, "link.log")
        with open(log, "w") as f:
            f.write("windows link: failed, not linked: 1 port file\n")
        assert run.refusal_flag(run.link_refusal(log)) == "--allow-left-out"
        with open(log, "w") as f:
            f.write("  msvcrt.dll: x\n    missing from image-msvcrt.exe: a_name (library), referred to by y\n"
                    "windows link: failed, names missing: 1 name\n")
        assert run.refusal_flag(run.link_refusal(log)) == "--allow-missing"
        assert run.link_missing_lines(log) == [("image-msvcrt.exe", "a_name", "library")]
    finally:
        stage.close()
    return "two refusals (a file left out, names missing), 5 links, 1 older link"


@check
def watch_pieces():
    """--watch's parts: its specs (the camera's name for two, the sound
    work count's for one, the first player's unit for one, a bad kind or
    form refused), a unit's centre read through the object headers from
    its handle (none for no unit or an object not there), a global's address in the map by its C++ or C name
    and never a longer name's, a program's header read from its file, the
    second script's steps found in a run's script copy (numbered in each
    round, steps at the same second with no span but the last), and what
    a run's values did in each step's span: a point's path inside it, a
    direction's turn, the idle reads apart and a jump left out."""
    got, bad = run.watch_specs(["camera", "g_x->0x44+8:u16", "g_x:f64", "g x"])
    assert [g[0] for g in got] == ["g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3",
                                   "g_x->0x44+8:u16"] and bad == ["g_x:f64", "g x"], (got, bad)
    assert got[2][2] == [("->", 0x44), ("+", 8)] and got[2][3] == "u16", got[2]
    rows = [(0x401000, "?g_xy@@3HA"), (0x402000, "?g_x@@3Us_x@@A"), (0x403000, "_g_c"), (0x404000, "?g_x2@@3HA")]
    assert run.symbol_address(rows, "g_x") == 0x402000 and run.symbol_address(rows, "g_c") == 0x403000
    assert run.symbol_address(rows, "g_y") is None
    # the first player's unit: its handle in the players' data,
    # its centre through the object headers, at the image's base
    got, bad = run.watch_specs(["player"])
    assert [g[0] for g in got] == ["g_player_records->0x44->0x2c:unit"] and not bad, got
    w = run.Watcher.__new__(run.Watcher)
    mem = ScriptMemory()
    w.mem, w.base = mem, 0x10000000
    d = w.base - run.IMAGE_BASE
    w.addresses = {"g_player_records": 0x410000, run.UNIT_HEADERS: 0x410010}
    mem.word(0x410000 + d, 0x600000)            # the players' pool
    mem.word(0x600000 + 0x44, 0x610000)         # its data: the first player
    mem.word(0x410010 + d, 0x620000)            # the object headers' pool
    mem.word(0x620000 + 0x44, 0x630000)
    mem.put(0x640000 + 0x30, struct.pack("<3f", 1.5, -2.0, 3.25))
    spec = got[0]
    for handle, want in ((0x12ab00cd, None), (0x7fff00cd, [1.5, -2.0, 3.25]), (-1, None)):
        mem.word(0x610000 + 0x2c, handle)
        if want:
            mem.word(0x630000 + 12 * 0xcd + 8, 0x640000)
        assert w.value(spec) == want, (hex(handle & 0xffffffff), w.value(spec))
    # the record steps: an object's data and header, a device
    # group and a tag's data, each from a handle or index read at the
    # address; -1 or an unread record reads nothing
    got, bad = run.watch_specs(["g_n->0x74c@0x140:f32", "g_n->0x74c@0x13c%4:f32", "g_n->0x74c#2:u8",
                                "g_n->0x74c@0!0xc8:f32", "g_n->0x74c@0x13c%2:u16", "g_n->0x74c$4", "g_n@:f32"])
    assert bad == ["g_n->0x74c$4", "g_n@:f32"] and len(got) == 5, (got, bad)
    assert got[1][2] == [("->", 0x74c), ("@", 0x13c), ("%", 4)], got[1]
    w = run.Watcher.__new__(run.Watcher)
    mem = ScriptMemory()
    w.mem, w.base = mem, 0x10000000
    d = w.base - run.IMAGE_BASE
    w.addresses = {"g_n": 0x410000, "g_object_headers": 0x410010, "g_device_groups": 0x410020, "g_tag_instances": 0x410030}
    mem.word(0x410000 + d, 0x500000)            # the object-name table
    mem.word(0x500000 + 0x74c, 0x00120007)      # name 467: object 7
    mem.word(0x410010 + d, 0x620000)            # the object headers' pool
    mem.word(0x620000 + 0x44, 0x630000)
    mem.put(0x630000 + 12 * 7, struct.pack("<hBBI", 0x12, 0x03, 7, 0))
    mem.word(0x630000 + 12 * 7 + 8, 0x640000)   # object 7's data
    mem.word(0x640000, 0x00340002)              # its definition: tag 2
    mem.word(0x640000 + 0x13c, 0x00560003)      # its group: 3
    mem.put(0x640000 + 0x140, struct.pack("<f", 0.75))
    mem.word(0x410020 + d, 0x650000)            # the device groups' pool
    mem.word(0x650000 + 0x44, 0x660000)
    mem.put(0x660000 + 12 * 3, struct.pack("<hHff", 0x56, 2, 0.0, 0.5))
    mem.word(0x410030 + d, 0x670000)            # the tag table (no pool)
    mem.word(0x670000 + 16 * 2 + 8, 0x680000)   # tag 2's data
    mem.put(0x680000 + 0xc8, struct.pack("<f", 1.25))
    assert [w.value(g) for g in got] == [0.75, 0.0, 3, 1.25, 2], [w.value(g) for g in got]
    mem.word(0x640000 + 0x13c, 0xffffffff)      # no group
    assert w.value(got[1]) is None and w.value(got[0]) == 0.75
    mem.word(0x500000 + 0x74c, 0xffffffff)      # no object of that name
    assert [w.value(g) for g in got] == [None] * 5
    mem.word(0x500000 + 0x74c, 0x00120009)      # an object whose header holds nothing
    assert w.value(got[0]) is None and w.value(got[2]) is None
    mem.word(0x500000 + 0x74c, 0x00120007)
    w.addresses["g_tag_instances"] = None              # a map without the tag table
    assert w.value(got[3]) is None and w.value(got[0]) == 0.75
    # port/link.py's count of the game's sound work calls: a C name in the map
    got, bad = run.watch_specs(["sound-work"])
    assert [g[0] for g in got] == ["port_link_work_calls:u32"] and not bad, got
    assert run.symbol_address([(0x405000, "_port_link_work_calls")], "port_link_work_calls") == 0x405000
    d = scratch()
    try:
        exe = os.path.join(d, "a.exe")
        head = bytearray(0x200)
        head[0:2] = b"MZ"
        struct.pack_into("<I", head, 0x3c, 0x80)
        head[0x80:0x84] = b"PE\0\0"
        head[0x84:0x86] = b"\x4c\x01"
        with open(exe, "wb") as f:
            f.write(bytes(head))
        at, sig = run.image_header(exe)
        assert at == 0x80 and sig[:6] == b"PE\0\0\x4c\x01" and len(sig) == 60, (at, sig)
        with open(exe, "wb") as f:
            f.write(b"not a program")
        assert run.image_header(exe) == (None, None)
        # the steps of a copy with a second script of two rounds
        second = os.path.join(d, "second.txt")
        with open(second, "w") as f:
            f.write("# a comment\n0 stick left 0 1 # forward\n\n4 stick left 0 0\n4 stick right 0 1 # up\n"
                    "8 release\n")
        then = {"path": second, "at": 10.0, "length": 10.0, "rounds": 2}
        copy = os.path.join(d, "copy.txt")
        run.delayed_script(None, 0, copy, 0, then)
        own = run.then_steps(copy)
        assert sorted(own.values()) == [(r, k, t) for r in (1, 2) for k, t in
                                        ((1, "stick left 0 1 # forward"), (2, "stick left 0 0"),
                                         (3, "stick right 0 1 # up"), (4, "release"))], own
        with open(copy) as f:
            lines = f.read().splitlines()
        for n, (r, k, t) in own.items():
            assert lines[n - 1].split(None, 1)[1] == t, (n, lines[n - 1], t)
        line_of = dict(((r, k), n) for n, (r, k, _) in own.items())
        pad = []
        for r in (1, 2):
            base = 10.0 * r
            pad += [{"run second": base, "line": line_of[(r, 1)], "what": "left stick 0.00 1.00"},
                    {"run second": base + 4, "line": line_of[(r, 2)], "what": "left stick 0.00 0.00"},
                    {"run second": base + 4, "line": line_of[(r, 3)], "what": "right stick 0.00 1.00"},
                    {"run second": base + 8, "line": line_of[(r, 4)], "what": "release"}]
        pad.insert(0, {"what": "a line of the runtime's own"})
        spans = run.pad_spans(pad, copy)
        assert [(a, b, o[:2]) for a, b, _, _, o in spans][:4] == [(10.0, 14.0, (1, 1)), (14.0, 14.0, (1, 2)),
                                                                  (14.0, 18.0, (1, 3)), (18.0, 20.0, (1, 4))], spans
        # the values: idle to 10 s, the point moves 0.5 a second while the
        # left stick is forward (one jump of 50 in the second round), the direction
        # turns up 5 degrees a second while the right stick is up
        import math
        samples, x, up = [], 1.0, 0.0
        for t in range(0, 30):
            sec = t + 0.5
            if sec < 10:
                samples.append((sec, [[0.0, 0.0, 0.0], [1.0, 0.0, 0.0], 7]))
                continue
            phase = sec % 10
            if phase < 4:
                x += 0.5 + (50.0 if sec == 22.5 else 0.0)
            elif phase < 8:
                up += 5.0
            r = math.radians(up)
            samples.append((sec, [[x, 2.0, 3.0], [math.cos(r), 0.0, math.sin(r)], 7]))
        w = run.watch_summary(["p:f32x3", "d:f32x3", "n:u32"], samples, spans, 2, {"image base": "0x400000"})
        p, dr, n = w["specs"]
        assert p["kind"] == "point" and dr["kind"] == "direction" and "kind" not in n, w["specs"]
        assert p["idle"] == 10 and p["read"] == 20 and n["read"] == 30 and n["distinct"] == 1, (p, n)
        assert p["jumps"] == 1 and abs(p["path"] - 0.5 * 6) < 1e-6 and p["moving reads"] == 6, p
        by = dict((e["step"], e) for e in w["second script steps"])
        assert sorted(by) == [1, 3, 4], by
        fwd, look = by[1]["per spec"], by[3]["per spec"]
        assert fwd["p:f32x3"]["moved"] == 2 and fwd["p:f32x3"]["jumps"] == 1 and fwd["d:f32x3"]["turned"] == 0, fwd
        assert look["p:f32x3"]["moved"] == 0 and look["d:f32x3"]["up"] == 2 and \
            abs(look["d:f32x3"]["up-down change, median"] - 15.0) < 0.1, look
        assert by[1]["line"] == "stick left 0 1 # forward", by[1]
        text = "\n".join(run.watch_text(w))
        assert "| 1 | `stick left 0 1 # forward` | 2 | moved in 2 of 2" in text and "1 jumps left out" in text, text
        assert "(10 of them idle" in text, text
        # watch.tsv read back as it was written
        table = os.path.join(d, "watch.tsv")
        run.write_watch_table(table, [("p:f32x3",), ("d:f32x3",), ("n:u32",)], samples[:12] + [(40.0, [None] * 3)])
        specs, back = run.read_watch_table(table)
        assert specs == ["p:f32x3", "d:f32x3", "n:u32"] and len(back) == 13 and back[-1] == (40.0, [None] * 3)
        assert back[11][1][0] == [round(samples[11][1][0][0], 4), 2.0, 3.0] and back[11][1][2] == 7, back[11]
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "4 specs, 3 steps with spans, 13 rows read back"


class ScriptMemory:
    """A made-up process memory for script_reader: bytes at addresses,
    read through a file-like object as the watcher's /proc memory is
    (seek, then read; short where nothing was put)."""

    def __init__(self):
        self.bytes, self.at, self.fail = {}, 0, False

    def put(self, addr, data):
        for i, b in enumerate(data):
            self.bytes[addr + i] = b

    def word(self, addr, value):
        self.put(addr, struct.pack("<I", value & 0xffffffff))

    def seek(self, addr):
        if self.fail:
            raise RuntimeError("a made-up fault")
        self.at = addr

    def read(self, n):
        got = bytearray()
        for i in range(n):
            b = self.bytes.get(self.at + i)
            if b is None:
                break
            got.append(b)
        return bytes(got)


SCRIPT_MAP = """ image

 Start         Length     Name                   Class
 0001:00000000 00001000H .text                   CODE
 0003:00000000 00010000H .data                   DATA

  Address         Publics by Value              Rva+Base               Lib:Object

 0001:00000100       ?function_test_inside@@YAXXZ 0000000000401100     a.obj
 0001:00000200       ?function_test_sleep@@YAXXZ 0000000000401200     a.obj
 0003:00000000       ?g_hs_threads@@3PAUs_record_pool@@A 0000000000410000     a.obj
 0003:00000004       ?g_hs_expression_nodes@@3PAUs_record_pool@@A 0000000000410004     a.obj
 0003:00000008       ?g_game_time_globals@@3PAUs_game_time_globals@@A 0000000000410008     a.obj
 0003:00000010       ?g_scenario@@3PAUs_scenario@@A 0000000000410010     a.obj
 0003:00000100       ?g_hs_functions_table@@3PAPAUs_function@@A 0000000000410100     a.obj
"""


def script_world(link, mem, base, waiting=True, scenario=True):
    """The script runtime of a made-up level at image base BASE (the
    map's addresses moved there), laid out as include/hs_scheduler.h and
    port/link.py's reader say: the game time, the threads' pool with one
    thread (script 7, a script thread) whose innermost frame is a call of
    function 34 (its evaluator function_test_inside) on a short 3 and
    global 5 (WAITING), or of function 12 (function_test_sleep) on a long
    60; the nodes' pool; the function table; the scenario's two scripts."""
    d = base - 0x400000
    g = dict((n, a + d) for n, a in (("g_hs_threads", 0x410000), ("g_hs_expression_nodes", 0x410004), ("g_game_time_globals", 0x410008),
                                     (link.SCENARIO_GLOBAL, 0x410010), ("g_hs_functions_table", 0x410100)))
    mem.word(g["g_game_time_globals"], 0x500000)
    mem.word(0x500000 + link.GAME_TIME_OFFSET, 900)
    # the nodes: 0 the call (name node 1); 1 the name, its next the first
    # argument; 2 and 3 the arguments; 4 to 7 the same for function 12
    nodes = [(34, 0, -1, 1), (34, 0, 2, 0), (7, 1, 3, 3), (0, 5, -1, 5),
             (12, 0, -1, 5), (12, 0, 6, 0), (8, 1, -1, 60), (0, 1, -1, 0)]
    mem.word(g["g_hs_expression_nodes"], 0x510000)
    mem.word(0x510000 + link.POOL_SIZE, link.HS_NODE_SIZE)
    mem.word(0x510000 + link.POOL_HIGH_WATER, len(nodes))
    mem.word(0x510000 + link.POOL_DATA, 0x520000)
    for i, (fi, flags, nxt, value) in enumerate(nodes):
        mem.put(0x520000 + i * link.HS_NODE_SIZE, struct.pack("<hhhBBiii", i, fi, 0, flags, 0, nxt, 0, value))
    # the threads: one, its bottom frame at the stack's start
    mem.word(g["g_hs_threads"], 0x530000)
    mem.word(0x530000 + link.POOL_SIZE, link.HS_THREAD_SIZE)
    mem.word(0x530000 + link.POOL_HIGH_WATER, 1)
    mem.word(0x530000 + link.POOL_DATA, 0x540000)
    frame = 0x540000 + link.HS_THREAD_STACK
    thread = bytearray(link.HS_THREAD_SIZE)
    struct.pack_into("<hBBiiiI", thread, 0, 0x1234, 0, 0, 7, 0 if waiting else 960, 0, frame)
    struct.pack_into("<Ii", thread, link.HS_THREAD_STACK, 0, 0 if waiting else 4)
    mem.put(0x540000, bytes(thread))
    # the function table: the global itself, each entry's evaluator at +4
    for fi, entry, evaluator in ((34, 0x550000, 0x401100 + d), (12, 0x550010, 0x401200 + d)):
        mem.word(g["g_hs_functions_table"] + 4 * fi, entry)
        mem.word(entry + 4, evaluator)
    if scenario:
        mem.word(g[link.SCENARIO_GLOBAL], 0x560000)
        mem.word(0x560000 + link.HS_SCENARIO_SCRIPT_COUNT, 2)
        mem.word(0x560000 + link.HS_SCENARIO_SCRIPTS, 0x570000)
        for i, root in enumerate((0, 4)):
            mem.put(0x570000 + i * link.HS_SCRIPT_SIZE, bytes(link.HS_SCRIPT_TYPE) + struct.pack("<hhi", 1, 0, root))
    else:
        mem.word(g[link.SCENARIO_GLOBAL], 0)


@check
def script_reader():
    """--scripts' reader (port/link.py's WindowsSampler through the
    watcher's open memory; skipped when link.py lacks it): the script
    runtime's globals found in a made-up image map and moved to where the
    image is; a waiting thread's script, sleep and innermost expression
    read, by its evaluator's name and function index with its arguments;
    the reads paced by --scripts' seconds; a thread's change (a sleep on
    another call) and its span; scripts-live.tsv's rows as the run goes
    (an earlier attempt's dropped); scripts.tsv and samples.tsv written, with
    script-bodies.txt (--script-bodies: both of the scenario's scripts,
    once); the report's lines, with the game time's steps back (a level's
    start, a scene's end or a revert); a map without the globals refused
    in words;
    the reader's own faults counted and its reading stopped, the run going
    on; and the option's refusals."""
    link = run.load_link()
    if link is None:
        raise Skip("port/link.py is not there, or lacks the Windows run's script reader")
    d = scratch()
    try:
        map_file = os.path.join(d, "image.map")
        with open(map_file, "w") as f:
            f.write(SCRIPT_MAP)
        base = 0x10000000
        mem = ScriptMemory()
        script_world(link, mem, base)
        live = os.path.join(d, "scripts-live.tsv")
        with open(live, "w") as f:
            f.write("an earlier attempt's rows\n")
        reader = run.ScriptReader(link, map_file, 2.0, True, live)
        assert not os.path.exists(live), "an earlier attempt's live rows kept"
        assert reader.problem is None and sorted(reader.sampler.script_addrs) == sorted(
            list(link.SCRIPT_GLOBALS) + [link.SCENARIO_GLOBAL]), reader.sampler.script_addrs

        class Watched:
            pass
        w = Watched()
        w.mem, w.base = None, base
        now = 1000.0
        reader.poll(w, now, 1.0)        # no process yet: nothing read
        assert not reader.sampler.samples
        w.mem = mem
        real = time.time, time.monotonic
        try:
            clock = [now]
            run.time.time = run.time.monotonic = lambda: clock[0]
            for second in (1.0, 1.5, 2.0, 3.0, 4.0):
                clock[0] = now + second
                reader.poll(w, clock[0], second)
            assert [s[0] for s in reader.sampler.samples] == [1.0, 3.0], [s[0] for s in reader.sampler.samples]
            # the thread now sleeps on another call
            script_world(link, mem, base, waiting=False)
            clock[0] = now + 5.0
            reader.poll(w, clock[0], 5.0)
            # another reader: the level sets its time again between two
            # reads (a level's start, a scene's end or a revert), kept as a
            # step back with the read's second
            again = run.ScriptReader(link, map_file, 2.0)
            for second, tick in ((11.0, 900), (13.0, 2), (15.0, 40)):
                mem.word(0x500000 + link.GAME_TIME_OFFSET, tick)
                clock[0] = now + second
                again.poll(w, clock[0], second)
            mem.word(0x500000 + link.GAME_TIME_OFFSET, 900)
        finally:
            run.time.time, run.time.monotonic = real
        d2 = os.path.join(d, "again")
        os.mkdir(d2)
        g2 = again.write(d2)
        assert g2["reads"] == 3 and g2["game time back"] == [[13.0, 900, 2]], g2
        assert "the game time went back (a level's start, a scene's end or a revert): at 13.0 s, tick 900 to 2" in \
            "\n".join(run.scripts_text(g2)), run.scripts_text(g2)
        got = reader.write(d)
        assert got["reads"] == 3 and got["faults"] == 0 and got["bodies"], got
        idx, kind, script, sleep, frames, expr = got["last"][0]
        assert (idx, kind, script) == ("0x12340000", "script", 7) and sleep.startswith("until tick 960"), got["last"]
        assert "function_test_sleep" in frames and "(function 12)" in frames and \
            re.search(r"function_test_sleep\S* \(function 12\)\[0x3c\]$", expr), (frames, expr)
        assert got["spans"] == [[7, "script", 1.0, 5.0, 3]], got["spans"]
        rows = open(os.path.join(d, "scripts.tsv")).read().splitlines()
        assert len(rows) == 3 and re.search(r"function_test_inside\S* \(function 34\)\[0x3, global 5\]", rows[1]) \
            and "due" in rows[1] and "until tick 960" in rows[2], rows
        assert os.path.isfile(os.path.join(d, "samples.tsv"))
        # the live rows: the thread's first read and its change, not the
        # read between them that saw the same
        lrows = open(live).read().splitlines()
        assert len(lrows) == 3 and lrows[1].startswith("1.0\t900\t0x12340000\tscript\t7\tdue\t") and \
            "(function 34)[0x3, global 5]" in lrows[1] and lrows[2].startswith("5.0\t900\t0x12340000") and \
            "until tick 960" in lrows[2], lrows
        bodies = open(os.path.join(d, "script-bodies.txt")).read()
        assert bodies.count("== script ") == 2 and "short_integer 3" in bodies and "global 0x5" in bodies and \
            "long_integer 60" in bodies, bodies
        text = "\n".join(run.scripts_text(got))
        assert "3 reads" in text and "script 7, script: 1.0 to 5.0 s, 3 reads" in text and \
            "0x12340000 script, script 7, until tick 960" in text, text
        # a map without the runtime's globals
        bare = os.path.join(d, "bare.map")
        with open(bare, "w") as f:
            f.write(SCRIPT_MAP.replace("g_hs_threads", "g_0f9384"))
        none = run.ScriptReader(link, bare, 2.0)
        w2 = Watched()
        w2.mem, w2.base = mem, base
        none.poll(w2, now, 1.0)
        assert none.problem and "g_hs_threads" in none.problem and not none.sampler.samples, none.problem
        assert "lacks the script runtime's globals" in "\n".join(run.scripts_text(none.write(d)))
        # the reader's own faults: counted, then no more reads
        faulty = run.ScriptReader(link, map_file, 0.2)
        bad = ScriptMemory()
        bad.fail = True
        w3 = Watched()
        w3.mem, w3.base = bad, base
        for i in range(run.SCRIPT_FAULTS_MOST + 5):
            faulty.sampler.last = 0.0
            faulty.poll(w3, 1e9 + i, float(i))
        assert faulty.faults == run.SCRIPT_FAULTS_MOST and "made-up fault" in faulty.fault, faulty.fault
    finally:
        shutil.rmtree(d, ignore_errors=True)
    stage = Stage()
    try:
        for argv, want in ((("--script-bodies",), "--script-bodies needs --scripts"),
                           (("--scripts", "0.1"), "--scripts is 0.2 seconds or more")):
            status, o, err = capture(stage.argv("--dry-run", "--no-data", *argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--scripts", "--script-bodies"), stage.env())
        assert status == 0 and "script threads: read every 2 s with port/link.py's reader, with every script's " \
            "body" in o and '"scripts": {"bodies": true, "every": 2.0}' in o, err + o
        assert not os.path.exists(stage.seen), "something ran"
    finally:
        stage.close()
    return "3 reads, a thread's wait and its change, 2 bodies, a bare map and %d faults" % run.SCRIPT_FAULTS_MOST


@check
def script_places():
    """--script-places: the reader hands link.py's
    sampler a request file in the run folder, the run's environment names
    it as the Windows program sees it, a read makes the request, the
    start-up's answer (its lines on the standard error, the file taken
    away) becomes that read's thread rows at the next poll, before the next
    read is due, and the end of the run drops a request still out and its
    file; without the option nothing of it is made."""
    link = run.load_link()
    if link is None or not hasattr(link, "WindowsPlaceRequests"):
        raise Skip("port/link.py is not there, or makes no place requests")
    d = scratch()
    try:
        map_file = os.path.join(d, "image.map")
        with open(map_file, "w") as f:
            f.write(SCRIPT_MAP)
        base = 0x10000000
        mem = ScriptMemory()
        script_world(link, mem, base)
        request = os.path.join(d, run.PLACES_REQUEST)
        errs = os.path.join(d, "stderr.txt")
        open(errs, "w").close()
        reader = run.ScriptReader(link, map_file, 2.0, False, None, request)
        env = reader.environment({})
        assert env == {link.WINDOWS_PLACES_FILE_SETTING: "Z:" + request}, env

        class Watched:
            pass
        w = Watched()
        w.mem, w.base, w.pid = mem, base, None
        real = time.time, time.monotonic
        try:
            clock = [1000.0]
            run.time.time = run.time.monotonic = lambda: clock[0]
            reader.poll(w, clock[0], 1.0)
            assert len(reader.sampler.samples) == 1 and os.path.exists(request), "no request made with the read"
            # the start-up answers: its lines, then the file taken away
            with open(errs, "a") as f:
                f.write("port windows: the threads at request 1: 2 threads, up to 0 stack words each\n"
                        "port windows: thread 0x00000024 (the main thread) at 0x00401200 (image base 0x00400000); "
                        "stack pointer 0x0012ff00, top 0x00130000\n"
                        "port windows: thread 0x00000028 at 0x7bc01000 (image base 0x00400000); stack pointer "
                        "0x00b2ff00, top 0x00b30000\n"
                        "port windows: the threads' places end (lines written: 2)\n")
            os.unlink(request)
            clock[0] += 0.5
            reader.poll(w, clock[0], 1.5)      # not due: the answer is taken all the same
            rows = reader.sampler.samples[0][1]
            assert len(reader.sampler.samples) == 1 and [r[0] for r in rows] == [0x24, 0x28] and rows[0][1], rows
            clock[0] += 2.0
            reader.poll(w, clock[0], 3.5)
            assert len(reader.sampler.samples) == 2 and os.path.exists(request)
            reader.finish(None)
            assert not os.path.exists(request), "the request still out was left"
        finally:
            run.time.time, run.time.monotonic = real
        got = reader.write(d)
        assert got["places"].startswith("2 requests, 1 answered") and got["reads with threads"] == 1, got
        text = "\n".join(run.scripts_text(got))
        assert "the threads' places asked of the start-up at each read (--script-places): 2 requests, 1 answered" \
            in text and "1 reads have a row a thread" in text, text
        plain = run.ScriptReader(link, map_file, 2.0)
        assert plain.requests is None and plain.environment({}) == {}
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "2 requests: 1 answered with 2 threads' rows, 1 dropped at the end"


@check
def watched_run():
    """A whole run with --watch camera: the stand-in Wine maps the image's
    file as a program would and writes the camera's values at the map's
    address as the second script's sticks play; the harness finds the
    process by the image's header, reads the values from outside while
    the run goes, writes watch.tsv, and the report gives the forward
    step a path and the view-up step a turn up; --report-only gives the
    same; a bad spec stops the harness before anything runs."""
    stage = Stage()
    try:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--watch", "camera", "--watch", "g_x:f64"),
                                 stage.env())
        assert status != 0 and "--watch g_x:f64" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--watch", "camera", "--watch-every", "0"),
                                 stage.env())
        assert status != 0 and "--watch-every" in err, err
        assert not os.path.exists(stage.seen), "something ran"
        second = os.path.join(stage.dir, "second.txt")
        with open(second, "w") as f:
            f.write("0 stick left 0 1 # forward\n1.5 stick left 0 0\n1.5 stick right 0 1 # the view up\n"
                    "3 release\n")
        status, o, err = capture(stage.argv("--no-data", "--then", second, "--then-at", "0.5", "--watch", "camera",
                                            "--watch", "g_example", "--watch", "g_no_such_global", "--watch-every",
                                            "0.1", "--seconds", "5", "--name", "watched"),
                                 dict(stage.env("watch"), HALO2_PORT_WINDOWS_SECONDS="4.5"))
        assert status == 0, err + o
        report, text = stage.report("watched"), stage.text("watched")
        w = report["summary"]["watch"]
        assert w["where"]["pid found"] and w["where"]["image base"] and w["missing"] == ["g_no_such_global"], w
        assert report["settings"]["watch"] == ["camera", "g_example", "g_no_such_global"], report["settings"]
        point, direction, example, nothing = w["specs"]
        assert point["kind"] == "point" and direction["kind"] == "direction" and point["read"] >= 4, w["specs"]
        assert example["read"] >= 4 and nothing["read"] == 0, (example, nothing)
        by = dict((e["step"], e) for e in w["second script steps"])
        fwd, look = by[1]["per spec"], by[3]["per spec"]
        assert fwd["g_render_view_storage:f32x3"]["moved"] == 1 and \
            0.5 < fwd["g_render_view_storage:f32x3"]["median"] < 2.0, fwd
        # (on a busy machine a read taken as the forward step ends can fall into this one: 0.05 of ground)
        still = look["g_render_view_storage:f32x3"]
        assert (still["moved"] == 0 or still["most"] < 0.1 * fwd["g_render_view_storage:f32x3"]["median"]) and \
            look["g_render_view_storage+0xc:f32x3"]["up"] == 1, look
        assert "Watched values" in text and "not in the image's map: g_no_such_global" in text, text
        table = os.path.join(stage.out, "watched", "watch.tsv")
        specs, samples = run.read_watch_table(table)
        assert specs == ["g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3", "g_example",
                         "g_no_such_global"] and len(samples) >= 8, (specs, len(samples))
        status, o, err = capture(stage.argv("--no-data", "--report-only", "--name", "watched"), stage.env())
        assert status == 0, err + o
        again = stage.report("watched")["summary"]["watch"]
        def counts(steps):
            return [(e["step"], e["line"], e["spans"], sorted((k, c.get("moved"), c.get("up"), c["spans read"])
                                                              for k, c in e["per spec"].items())) for e in steps]
        assert counts(again["second script steps"]) == counts(w["second script steps"]) and \
            again["missing"] == w["missing"] and again["where"] == w["where"], \
            "--report-only sums the reads up otherwise: %r against the run's %r" % (
                [counts(again["second script steps"]), again["missing"], again["where"]],
                [counts(w["second script steps"]), w["missing"], w["where"]])
    finally:
        stage.close()
    return "%d reads, the forward step moved %.2f, the view-up step turned %+.1f degrees" % (
        len(samples), fwd["g_render_view_storage:f32x3"]["median"],
        look["g_render_view_storage+0xc:f32x3"]["up-down change, median"])


def fake_pad_library(path):
    """A file laid out as the stand-in gamepad library is in memory (each
    place in the file at its address from the start): a PE header whose
    export table names the four gamepad records at 0x400."""
    b = bytearray(0x1000)
    b[0:2] = b"MZ"
    struct.pack_into("<I", b, 0x3c, 0x80)
    b[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", b, 0x84, 0x14c, 0)
    struct.pack_into("<H", b, 0x98, 0x10b)                  # the optional header's kind: 32-bit
    struct.pack_into("<II", b, 0x98 + 0x60, 0x200, 0x100)    # the export table's place and size
    struct.pack_into("<IIIIIII", b, 0x200 + 12, 0x300, 1, 2, 2, 0x240, 0x250, 0x260)   # the export directory
    struct.pack_into("<II", b, 0x240, 0x400, 0x500)          # the records, the hook
    struct.pack_into("<II", b, 0x250, 0x320, 0x340)
    struct.pack_into("<HH", b, 0x260, 0, 1)
    b[0x300:0x316] = b"port_fake_gamepads.dll"
    b[0x320:0x332] = b"port_fake_gamepads"
    b[0x340:0x354] = b"port_fake_motor_hook"
    with open(path, "wb") as f:
        f.write(bytes(b))
    return path


@check
def live_pad_pieces():
    """--pad live's parts: port/runtime/test.py's table entry for the
    stand-in library (read, not run), the gamepad record's layout and the
    button bits from the stand-in's source (and a source without a field
    refused), a script's steps in the runtime's order (a press as a down
    and an up), each step on the record as gamepad_script.c makes it, with
    the runtime's own note, and the records' address from a PE export
    table in memory."""
    if not os.path.isfile(run.PAD_SOURCE) or not os.path.isfile(run.RUNTIME_TEST):
        raise Skip("port/runtime's stand-in gamepad library or its test is not here")
    entry = run.pad_library_table()
    assert entry and entry[0].endswith(".dll") and run.PAD_RECORDS in entry[2], entry
    with open(run.PAD_SOURCE) as f:
        layout = run.pad_layout(f.read())
    fields = layout["fields"]
    assert fields["plugged_in"][0] == 0 and fields["buttons"] == (4, "<H") and fields["right_y"] == (14, "<h"), \
        fields
    assert layout["size"] == 28 and layout["bits"]["START"] == 0x10 and layout["bits"]["A"] == 0x1000, layout
    try:
        run.pad_layout("struct fake_gamepad\n{\n\tvolatile long plugged_in;\n};\n")
        raise AssertionError("a record with no buttons was taken")
    except ValueError as e:
        assert "buttons" in str(e), e
    d = scratch()
    try:
        table = os.path.join(d, "table.py")
        with open(table, "w") as f:
            f.write("X = 1\nWINDOWS_TEST_LIBRARIES = {\"other_test.cpp\": (\"o.dll\", \"-DO\", {})}\n")
        assert run.pad_library_table(table) is None
        with open(table, "w") as f:
            f.write("import os\nWINDOWS_TEST_LIBRARIES = {\"gamepad_windows_test.cpp\": (\"p.dll\", \"-DP\", "
                    "{\"port_fake_gamepads\": \"port_fake_gamepads,DATA\"})}\nos.exit(1)\n")
        assert run.pad_library_table(table) == ("p.dll", "-DP", {"port_fake_gamepads": "port_fake_gamepads,DATA"})
        script = os.path.join(d, "s.txt")
        with open(script, "w") as f:
            f.write("1 press start-button\n1 stick right 0 1\n2 press a-button 3\n2 down left-trigger 0.5\n"
                    "3 release\n")
        play = run.load_play()
        events = run.pad_events(play.read_script(script)[0])
        assert [(e[0], e[3], e[4][:1]) for e in events] == [
            (1.0, "down", ["start-button"]), (1.0, "stick", ["right"]), (1.5, "up", ["start-button"]),
            (2.0, "down", ["a-button"]), (2.0, "down", ["left-trigger"]), (3.0, "release", []),
            (5.0, "up", ["a-button"])], events
        lines = []
        pad = run.LivePad(layout, events, lines)
        notes = [pad.apply(e[3], e[4]) for e in events[:5]]
        assert notes == ["start-button down", "right stick 0.00 1.00", "start-button up", "a-button down",
                         "left-trigger down 0.50"], notes
        assert pad.buttons == 0x1000 and pad.triggers == [128, 0] and pad.sticks == [0, 0, 0, 32767], \
            (pad.buttons, pad.triggers, pad.sticks)
        assert pad.apply("down", ["white-button"]) == "white-button down" and pad.buttons == 0x1100
        assert pad.apply("stick", ["left", "-1", "0.5"]) == "left stick -1.00 0.50" and \
            pad.sticks[:2] == [-32767, 16384], pad.sticks
        assert pad.apply("release", []) == "release" and pad.buttons == 0 and pad.sticks == [0, 0, 0, 0]
        image = fake_pad_library(os.path.join(d, "pad.dll"))
        with open(image, "rb") as f:
            memory = b"\0" * 0x10000 + f.read()
        def read(address, size):
            return memory[address:address + size] if 0 <= address and address + size <= len(memory) else None
        got = run.pe_exports(read, 0x10000)
        assert got == {"port_fake_gamepads": 0x10400, "port_fake_motor_hook": 0x10500}, got
        assert run.pe_exports(read, 0) == {} and run.pe_exports(read, 0x10400) == {}
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "the record of %d bytes; %d steps in the runtime's order; the records at 0x10400" % (
        layout["size"], len(events))


class StillPad:
    """A pad that keeps the steps it is given (for the view answer's rules
    without a run)."""

    def __init__(self):
        self.ready, self.steps = True, []

    def second(self, now=None):
        return now

    def play(self, now, steps):
        self.steps += steps
        return [step[0] for step in steps]


def still_camera_answer(seen):
    """The view answer polled 20 s over a camera held still 70 degrees
    down, its point fixed: (answers, rows). SEEN: a push has tilted the
    view before."""
    import math
    a = run.ViewAnswer(0.0, pace=0.2, camera=(1, 0))
    a.view_seen = seen
    r = math.radians(-70.0)
    samples, t = [], 0.0
    while t < 20.0:
        samples.append((t, [[math.cos(r), 0.0, math.sin(r)], [4.0, 2.0, 3.0]]))
        a.poll(StillPad(), t, t, samples)
        t = round(t + 0.1, 1)
    return a.answers, a.rows


@check
def view_answer_rules():
    """The view answer's rule for a view already there: a camera held
    still and steep (a menu's, in earlier runs) is not the first look
    test met until a push has tilted the view; after one it is."""
    answers, rows = still_camera_answer(False)
    assert answers == 0 and len(rows) >= 3 and not any(r["answered"] for r in rows), rows
    answers, rows = still_camera_answer(True)
    assert answers >= 1 and rows[1]["way"] == "already there", rows
    return "%d pushes unanswered before the view tilted; met on the second push after" % len(
        still_camera_answer(False)[1])

class DeviceWorld:
    """A stand-in level for the device answer: a player whose eyes, turn
    and up-down angle the right stick moves and whose place the left stick
    moves, one step for each of the game's reads (a frame every FRAME
    seconds); a control with a bounding sphere, whose front faces the
    flag, 0.49 from it; and the action button setting the device group
    when the game would take the control as its target (a segment one
    unit long from the eyes along the view meets the sphere, from the
    front). The pad reads the lines the harness adds as port/runtime does:
    "+0" at the next read, "+Nr" N reads after the line before was made,
    a press held its reads; each step made is noted by its line. TURN is
    the turn angle a read of the stick fully right makes (negative: the
    stick turns the other way); PITCH as much up for the stick up."""

    FRAME = 0.2

    def __init__(self, start, turn=-6.0, pitch=4.0, kind=8, walk=0.06, yaw=0.0, position=1.0, switched_at=None,
                 flag_side=0.0, forward=True, switch_within=None):
        import math
        self.math = math
        self.centre, self.radius = [10.0, 5.0, 1.0], 0.3
        self.front = 200.0      # the control's front faces this turn angle; the flag is 0.49 from it, FLAG_SIDE
                                # degrees round from the front
        self.forward = forward  # the control's forward vector is read
        a = math.radians(self.front + flag_side)
        self.flag = [self.centre[0] + 0.49 * math.cos(a), self.centre[1] + 0.49 * math.sin(a), 0.4]
        self.eye, self.yaw, self.pitch = list(start), yaw, 0.0
        self.turn, self.pitch_read, self.kind, self.walk = turn, pitch, kind, walk
        self.sticks = {"left": (0.0, 0.0), "right": (0.0, 0.0)}
        self.queue = []         # [(line, action, words, reads after the line before)]
        self.wait = 0           # reads before the queue's first step is made
        self.made_lines, self.ready = {}, True
        self.held, self.held_line = 0, None
        self.downs, self.pressed = set(), None      # the buttons held down until an up
        self.group, self.uses = 0.0, 0
        self.position = position    # the control's position group's value: usable only at 1.0
        self.switched_at = switched_at  # and set to 1.0 at this second (the level's script switches it on)
        self.switch_within = switch_within  # or once the player stands this near its centre, on its front
        self.reads, self.t = 0, 0.0

    def second(self, now=None):
        return now

    def reads_of(self, amount):
        """A hold or a time in reads: "Nr", or "Nt" in the game's ticks
        (30 a second), a read at the least."""
        if amount.endswith("t"):
            return max(1, int(round(int(amount[:-1]) / 30.0 / self.FRAME)))
        return int(amount.rstrip("r"))

    def play(self, now, steps):
        for step in steps:
            when = step[4] if len(step) > 4 and step[4] else "+0"
            n = self.reads_of(when[1:]) if when[-1] in "rt" else 0
            if not self.queue:
                self.wait = n
            self.queue.append((step[0], step[1], step[2], n))
        return [step[0] for step in steps]

    def look_part(self, v):
        """The look stick at V as a part of the view's whole turn."""
        return 0.0 if abs(v) < 0.3 else v

    def direction(self):
        m = self.math
        p, y = m.radians(self.pitch), m.radians(self.yaw)
        return [m.cos(p) * m.cos(y), m.cos(p) * m.sin(y), m.sin(p)]

    def _note(self, line):
        self.made_lines[line] = (self.t, self.made_lines.get(line, (0, 0))[1] + 1)

    def target_taken(self):
        """segment_intersects_sphere and control_is_usable_from_direction's tests, as the game makes
        them for the action button's target."""
        d = self.direction()
        delta = [e - c for e, c in zip(self.eye, self.centre)]
        c = sum(x * x for x in delta) - self.radius ** 2
        if c >= 0:
            b = sum(x * y for x, y in zip(delta, d))
            if b >= 0:
                return False
            disc = b * b - c
            e = -1.0 - b
            if disc <= 0 or (e >= 0 and disc <= e * e):
                return False
        a = self.math.radians(self.front)
        return d[0] * self.math.cos(a) + d[1] * self.math.sin(a) <= 0.0

    def read(self):
        """One of the game's reads: the steps due are made, then the
        sticks and the action button act for a frame."""
        self.reads += 1
        self.t = round(self.t + self.FRAME, 3)
        if self.switched_at is not None and self.t >= self.switched_at:
            self.position = 1.0
        if self.switch_within is not None:
            m = self.math
            dx, dy = self.eye[0] - self.centre[0], self.eye[1] - self.centre[1]
            side = (m.degrees(m.atan2(dy, dx)) - self.front + 180.0) % 360.0 - 180.0
            if m.hypot(dx, dy) <= self.switch_within and abs(side) <= 30.0:
                self.position = 1.0
        while self.queue:
            if self.wait > 0:
                self.wait -= 1
                if self.wait > 0:
                    break
            line, action, words, _ = self.queue.pop(0)
            if action == "stick":
                self.sticks[words[0]] = (float(words[1]), float(words[2]))
            elif action == "press":
                self.held, self.held_line = self.reads_of(words[1]), line
            elif action == "down":
                self.downs.add(words[0])
            elif action == "up":
                self.downs.discard(words[0])
            self._note(line)
            if self.queue:
                self.wait = self.queue[0][3]
                if self.wait:
                    break
        rx, ry = self.sticks["right"]
        lx, ly = self.sticks["left"]
        dead = lambda v: 0.0 if abs(v) < 0.3 else v
        self.yaw = (self.yaw + self.look_part(rx) * self.turn + 180.0) % 360.0 - 180.0
        self.pitch = max(-85.0, min(85.0, self.pitch + self.look_part(ry) * self.pitch_read))
        m = self.math
        y = m.radians(self.yaw)
        step = [dead(ly) * m.cos(y) + dead(lx) * m.sin(y), dead(ly) * m.sin(y) - dead(lx) * m.cos(y)]
        moved = [self.eye[0] + step[0] * self.walk, self.eye[1] + step[1] * self.walk]
        # the control's body stops the player 0.4 from its centre
        if ((moved[0] - self.centre[0]) ** 2 + (moved[1] - self.centre[1]) ** 2) ** 0.5 >= 0.4:
            self.eye[0], self.eye[1] = moved
        self.pressed = self.held_line if self.held else None    # the line of the press this read had down
        if self.held:
            if self.target_taken() and self.kind == 8 and self.position == 1.0:
                self.group = 1.0
                self.uses += 1
            self.held -= 1
            if not self.held:
                self._note(self.held_line)

    def values(self):
        # by device_specs()'s roles: point, direction, flag, type, centre,
        # radius, place, forward, device flags, position group (a handle:
        # group 151 with a salt), power group, control flags, group flags,
        # group
        a = self.math.radians(self.front)
        # (the level's control's forward tilts down: laid flat it is 0.71
        # long)
        forward = [0.71 * self.math.cos(a), 0.71 * self.math.sin(a), -0.71] if self.forward else None
        return [list(self.eye), self.direction(), list(self.flag), self.kind, list(self.centre), self.radius,
                [self.centre[0], self.centre[1], 0.4], forward, 0,
                0x5a5a0000 + 151, 0x5a5b0000 + 6, 0, 0, self.group]


class DeviceWatcher:
    """The run's watcher as the device answer reads a group through it:
    the world's position group's value and flags."""

    def __init__(self, world, gone_at=None):
        self.world, self.mem, self.asked = world, True, []
        self.gone_at = gone_at      # from this second every read fails, as at a run's end

    def value(self, spec):
        self.asked.append(spec[0])
        if self.gone_at is not None and self.world.t >= self.gone_at:
            return None
        return self.world.position if spec[3] == "f32" else 0


DEVICE_COLS = {"point": 0, "direction": 1, "flag": 2, "type": 3, "centre": 4, "radius": 5, "place": 6,
               "forward": 7, "device flags": 8, "position group": 9, "power group": 10, "control flags": 11,
               "group flags": 12, "group": 13}


def device_answer_world(limit=400.0, inverted=False, gone_at=None, **world):
    """The view answer in its walk, with the device answer, polled against
    a DeviceWorld that starts the player 1.8 from the flag: (world,
    answer)."""
    w = DeviceWorld([8.0, 4.0, 1.6], **world)
    # the player 1.75 from the flag, from the same side whichever side of
    # the control the flag is on
    import math
    dx, dy = 8.0 - w.flag[0], 4.0 - w.flag[1]
    n = math.hypot(dx, dy)
    w.eye = [w.flag[0] + 1.75 * dx / n, w.flag[1] + 1.75 * dy / n, 1.6]
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.watcher = DeviceWatcher(w, gone_at)
    a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.phase, a.inverted, a.next_at = "walk", inverted, 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, t, next_read = [], 0.0, 0.0
    while t < limit and d.state != "done":
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def device_answer():
    """The device answer (--answer-device) against a stand-in level: the
    spiral stops near the flag, the player walks to the control's front,
    turns the view onto it and presses the action button until the group
    reads 1.0; the stick's turn way and the reads' sizes are learnt (a turn
    stick that turns the other way, a look inverted, a slower walk), and an
    object that is not a control is left alone (back to the spiral). The
    pushes are timed in reads ("+Nr") and judged once their end is noted."""
    import math
    notes = []
    for name, kw in (("normal", {}), ("the turn stick the other way", {"turn": 6.0}),
                     ("the look inverted", {"pitch": -4.0, "inverted": True}),
                     ("a slow walk, the view turned away", {"walk": 0.02, "yaw": 150.0}),
                     ("the flag 128 degrees off the front", {"flag_side": 128.0}),
                     ("no forward read, the flag in front", {"forward": False})):
        inverted = kw.pop("inverted", False)
        w, a = device_answer_world(inverted=inverted, **kw)
        d = a.device
        assert d.state == "done" and w.group == 1.0, (name, d.state, d.rows[-6:])
        assert a.phase == "device" and d.set_at is not None and d.presses >= 1, (name, d.summary())
        assert w.uses >= 1 and math.hypot(w.eye[0] - w.centre[0], w.eye[1] - w.centre[1]) < 1.3, name
        assert any(r["what"].startswith("forward") for r in d.rows), name
        assert all(r["phase"] == "device" for r in d.rows), name
        notes.append("%s: set at %.0f s, %d pushes" % (name, d.set_at, len(d.rows)))
        s = d.summary()
        assert s["group first read"] == 0.0 and s["group highest"] == 1.0 and s["group indices"] == (151, 6), s
        assert s["position group value"] == 1.0 and s["usable from run second"] is not None, s
        assert d.watcher.asked[:2] == ["g_device_groups->0x44->0x718:f32", "g_device_groups->0x44->0x716:u16"], d.watcher.asked[:2]
        text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
        assert "the group set at run second" in text and "| Run second | What | Answered | Turned |" in text, text
        assert "The device answer (--answer-device, object 79, group 6)" in text, text
    # with no forward read and the flag off the front, the flag's side
    # fails the facing test and the stand points turn about the control
    # until one is in front
    w, a = device_answer_world(limit=900.0, flag_side=128.0, forward=False)
    assert a.device.state == "done" and a.device.stand >= 3, (a.device.state, a.device.stand)
    # a control whose position group is not 1.0 cannot be used: the player
    # waits in front of it, facing it, with no press, then tries the next
    # stand point, nearer, and the report says so
    w, a = device_answer_world(limit=200.0, position=0.0)
    d = a.device
    assert d.state in ("face", "go") and w.group == 0.0 and d.presses == 0 and d.usable_at is None, d.summary()
    assert d.stand >= 1 and any(r["what"].startswith("waiting: the control's position group reads 0") for r in d.rows)
    assert any(r["what"].startswith("not usable after 6") for r in d.rows), [r["what"] for r in d.rows]
    assert d.summary()["seconds waited"] > 100, d.summary()["seconds waited"]
    text = "\n".join(run.answer_text(a.summary()))
    assert "never usable by the reads" in text and "value 0.0" in text, text
    # switched on only nearer than the first stand point (earlier runs'
    # batch): the next stand point after the wait, then one press
    w, a = device_answer_world(limit=400.0, position=0.0, switch_within=0.65)
    d = a.device
    assert d.state == "done" and w.group == 1.0 and d.stand >= 1 and d.presses == 1, d.summary()
    assert d.usable_at > 60.0 and any(r["what"].startswith("not usable after") for r in d.rows), d.summary()
    # the reads failing at the run's end are never taken for usable: no
    # press, no "usable" row, the last value kept
    w, a = device_answer_world(limit=150.0, position=0.0, gone_at=40.0)
    d = a.device
    assert d.presses == 0 and d.usable_at is None and d.summary()["position group value"] == 0.0, d.summary()
    assert not any(r["what"].startswith("the control usable") for r in d.rows), [r["what"] for r in d.rows]
    # switched on later (earlier runs: 332 to 540 s after the place
    # test): the first press after it sets the group
    w, a = device_answer_world(limit=300.0, position=0.0, switched_at=120.0)
    d = a.device
    assert d.state == "done" and w.group == 1.0 and d.presses == 1 and d.usable_at >= 119.0, d.summary()
    assert d.set_at - d.usable_at < 5.0 and any(r["what"].startswith("the control usable after") for r in d.rows)
    # --device-near: a hand-over from farther (the player starts 1.75 from
    # the flag; a 1.0 hand-over waits, a 6.0 one takes over at once)
    w = DeviceWorld([0.0, 0.0, 1.6])
    d = run.DeviceAnswer(dict(DEVICE_COLS), near_flag=1.0)
    w.eye = [w.flag[0] + 1.75, w.flag[1], 1.6]
    samples = [(0.5, w.values())]
    assert not d.near(samples, 0.5) and run.DeviceAnswer(dict(DEVICE_COLS), near_flag=6.0).near(samples, 0.5)
    # an object that is not a control: the device answer stops, the spiral
    # goes on
    w, a = device_answer_world(limit=30.0, kind=5)
    assert a.device.state == "not a control" and a.phase == "walk" and w.group == 0.0, a.device.rows
    assert "type 5" in a.device.problem
    # the pushes the pad was given are timed in reads, each with a note
    w, a = device_answer_world()
    timed = [line for line, n in a.notes.items() if n.startswith("the device:")]
    assert timed and all(line in w.made_lines for line in timed), "a step not made"
    # the watches the answer adds: port/play's chains for object 79, group 6
    # and flag 1
    specs = run.device_specs()
    assert specs["flag"] == "g_scenario->0x1e4->0x5c:f32x3" and specs["group"] == "g_device_groups->0x44->0x4c:f32", specs
    assert specs["centre"] == "g_object_headers->0x44->0x3bc->0x30:f32x3" and specs["type"] == "g_object_headers->0x44->0x3b7:u8"
    got, bad = run.watch_specs(list(specs.values()))
    assert not bad and len(got) == len(specs), bad
    return "; ".join(notes)


class FollowWorld(DeviceWorld):
    """DeviceWorld with the level's guide: it stands at its
    first place, then from LEAVES seconds walks the way's corners at SPEED
    a second; its place reads at the origin while GONE (no object yet).
    BOX: [x0, y0, x1, y1], a block the player cannot walk into."""

    def __init__(self, start, guide=(12.0, 2.0), way=(), leaves=1e9, speed=0.4, box=None, gone=False, **world):
        DeviceWorld.__init__(self, start, **world)
        self.guide = [guide[0], guide[1], 1.0]
        self.way, self.leaves, self.speed, self.box, self.gone = [list(p) for p in way], leaves, speed, box, gone

    def read(self):
        before = list(self.eye)
        DeviceWorld.read(self)
        b = self.box
        if b and b[0] <= self.eye[0] <= b[2] and b[1] <= self.eye[1] <= b[3]:
            self.eye = before
        if self.t >= self.leaves and self.way:
            left = self.speed * DeviceWorld.FRAME
            while left > 0 and self.way:
                tx, ty = self.way[0]
                dx, dy = tx - self.guide[0], ty - self.guide[1]
                n = (dx * dx + dy * dy) ** 0.5
                if n <= left:
                    self.guide[0], self.guide[1] = tx, ty
                    self.way.pop(0)
                    left -= n
                else:
                    self.guide[0] += dx / n * left
                    self.guide[1] += dy / n * left
                    left = 0

    def values(self):
        return DeviceWorld.values(self) + [[0.0, 0.0, 0.0] if self.gone else list(self.guide), 0]

    def to_guide(self):
        return ((self.eye[0] - self.guide[0]) ** 2 + (self.eye[1] - self.guide[1]) ** 2) ** 0.5


FOLLOW_COLS = {"point": 0, "direction": 1, "guide": 14, "guide type": 15}


def follow_world_run(limit=300.0, near=None, press=False, buttons=("x-button",), every=None, **world):
    """The view answer with its device answer done (the group set), and
    the follow answer, polled against a FollowWorld that starts the player
    at the origin facing turn angle 0: (world, answer)."""
    w = FollowWorld([0.0, 0.0, 1.6], **world)
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", 0.0
    f = run.FollowAnswer(dict(FOLLOW_COLS), near=near or run.FOLLOW_NEAR, press=press, buttons=buttons,
                         every=every or run.FOLLOW_PRESS_EVERY)
    a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.follow = f
    a.phase, a.next_at = "device", 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, t, next_read = [], 0.0, 0.0
    while t < limit:
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def follow_answer():
    """--answer-follow: once the device answer is done, the
    player walks after the guide while it is farther than 1.5 (flat) and
    turns the view onto it when near; the turn stick's way and the reads'
    sizes are learnt as in the device answer, two blocked walks make a step
    aside, and a guide whose place reads at the origin is not followed.
    The option needs --answer-device, adds the guide's watches and is kept
    in the settings."""
    import math
    notes = []
    for name, kw in (("standing 4 away, to the right", {"guide": (2.0, -3.5)}),
                     ("standing behind", {"guide": (-4.0, 0.5)}),
                     ("the turn stick the other way", {"guide": (3.0, 3.0), "turn": 6.0}),
                     ("walking off along two legs", {"guide": (3.0, 0.0), "way": [(8.0, 0.0), (8.0, 6.0)],
                                                     "leaves": 40.0}),
                     ("a slow walk", {"guide": (0.0, 5.0), "walk": 0.02}),
                     ("a block on the way", {"guide": (6.0, 0.0), "box": [2.5, -0.5, 3.0, 0.5]})):
        w, a = follow_world_run(**kw)
        f = a.follow
        s = f.summary()
        assert f.state == "near" and w.to_guide() <= run.FOLLOW_FAR, (name, f.state, w.to_guide(), f.rows[-6:])
        yaw = math.degrees(math.atan2(w.guide[1] - w.eye[1], w.guide[0] - w.eye[0]))
        assert abs(run.off(w.yaw, yaw)) <= run.FOLLOW_FACE + 6.0, (name, w.yaw, yaw)
        assert s["walks"] >= 1 and s["guide read"] and s["began at run second"] is not None, (name, s)
        assert all(r["phase"] == "follow" for r in f.rows) and a.device.state == "done", name
        notes.append("%s: near at %.0f s, %d walks, %d turns, %d aside" % (
            name, next(r["run second"] for r in f.rows if r["what"] == "near the guide"), s["walks"], s["turns"],
            s["steps aside"]))
        if "way" in kw:
            assert s["guide path"] > 9.0 and len(s["guide moves"]) > 5 and s["times near"] >= 2, s
        if "box" in kw:
            assert s["steps aside"] >= 1, s
    # the pushes the pad was given are timed in reads, each with a note
    timed = [line for line, n in a.notes.items() if n.startswith("the follow:")]
    assert timed and all(line in w.made_lines for line in timed), "a step not made"
    # no guide read (its place at the origin): no push at all
    w, a = follow_world_run(limit=60.0, guide=(3.0, 0.0), gone=True)
    s = a.follow.summary()
    assert not a.follow.rows and not s["guide read"] and s["walks"] == 0 and w.to_guide() > 2.9, s
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "The follow answer (--answer-follow, object 168): began at run second" in text, text
    assert "The guide's place was never read" in text, text
    # a fault of the follow answer's ends the follow, not the run
    w, a = follow_world_run(limit=20.0, guide=(3.0, 0.0))
    a.follow.act = None
    a.follow.push = None
    a.poll(w, 21.0, 21.0, [(21.0, w.values())])
    assert a.follow.problem and "TypeError" in a.follow.problem, a.follow.problem
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "the follow answer stopped at run second 21: TypeError" in text, text
    # --follow-press: the action button every 10 s once near and facing
    # it, never while walking
    w, a = follow_world_run(limit=120.0, guide=(3.0, 2.0), press=True)
    f = a.follow
    presses = [r for r in f.rows if r["what"].startswith("the action button")]
    near_at = next(r["run second"] for r in f.rows if r["what"] == "near the guide")
    # (the last press may not be judged yet at the limit)
    assert len(presses) >= 5 and len(presses) <= f.summary()["presses"] <= len(presses) + 1, f.summary()
    assert all(r["run second"] >= near_at for r in presses), (near_at, presses[:2])
    assert all(b["run second"] - a_["run second"] >= run.FOLLOW_PRESS_EVERY - 0.5
               for a_, b in zip(presses, presses[1:])), presses
    assert w.held_line is not None and w.held_line in w.made_lines, "a press not made"
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "%d presses of the action button" % f.summary()["presses"] in text, text
    # an object under the player (nearer than 0.3): no turn or tilt onto
    # it, the presses still come
    w, a = follow_world_run(limit=60.0, guide=(0.1, 0.1), press=True)
    s = a.follow.summary()
    assert s["turns"] == 0 and not any(r["what"].startswith(("a turn", "the view")) for r in a.follow.rows), \
        a.follow.rows[:4]
    assert s["presses"] >= 5 and a.follow.state == "near", s
    # --follow-buttons: the buttons in turn, at --follow-press-every
    w, a = follow_world_run(limit=80.0, guide=(2.0, 0.0), press=True, buttons=("a-button", "left-thumb"), every=5.0)
    got = a.follow.summary()["pressed"]
    assert len(got) >= 8 and [b for _, b in got[:4]] == ["a-button", "left-thumb"] * 2, got
    assert all(t2 - t1 >= 4.5 for (t1, _), (t2, _) in zip(got, got[1:])), got
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "presses of the buttons a-button left-thumb in turn" in text, text
    # a farther --follow-near stops sooner
    w, a = follow_world_run(guide=(6.0, 0.0), near=4.0)
    assert a.follow.state == "near" and 3.0 < w.to_guide() <= 4.5, w.to_guide()
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "| Run second | What | Turned | Up-down | Moved | To the guide | Guide moved |" in text, text
    # the watches: the guide's place and type by its header (12 bytes
    # each, the object at +8, the type at +3)
    specs = run.follow_specs()
    assert specs == {"guide": "g_object_headers->0x44->0x7e8->0x64:f32x3", "guide type": "g_object_headers->0x44->0x7e3:u8"}, specs
    got, bad = run.watch_specs(list(specs.values()))
    assert not bad and len(got) == 2, bad
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--answer-follow", "--follow-near", "2.5"),
                                   stage.env())
        assert status == 0 and "then the follow answer's (object 168, near 2.5)" in out, out + err
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert settings["answer_follow"] == {"object": 168, "near": 2.5, "press": False, "buttons": ["x-button"],
                                             "every": 10.0}, settings["answer_follow"]
        assert all(spec in settings["watch"] for spec in specs.values()), settings["watch"]
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-follow"), stage.env())
        assert status != 0 and "--answer-follow needs --answer-device" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--answer-follow", "--follow-object", "68",
                                              "--follow-press"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_follow"] == {"object": 68, "near": 1.5, "press": True,
                                                             "buttons": ["x-button"], "every": 10.0}, out + err
        assert "g_object_headers->0x44->0x338->0x64:f32x3" in settings["watch"] and "the action button)" in out, out
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--follow-press"), stage.env())
        assert status != 0 and "--follow-press needs --answer-follow" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--answer-follow", "--follow-press",
                                              "--follow-buttons", "a-button,left-thumb", "--follow-press-every", "20"),
                                   stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_follow"]["buttons"] == ["a-button", "left-thumb"] and \
            settings["answer_follow"]["every"] == 20.0 and "the buttons a-button left-thumb in turn" in out, out + err
        for bad in (["--follow-buttons", "start-button"], ["--follow-buttons", ","], ["--follow-press-every", "1"]):
            status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                                  "--answer-device", "--answer-follow", "--follow-press", *bad),
                                       stage.env())
            assert status != 0 and ("--follow-buttons names" in err or "--follow-press-every is" in err), (bad, err)
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--answer-follow", "--follow-near", "0.1"),
                                   stage.env())
        assert status != 0 and "--follow-near is a distance" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_follow"] is None, settings
    finally:
        stage.close()
    return "; ".join(notes)


def volume_box(centre, turn, extents):
    """A trigger volume's position, forward and up for a box of EXTENTS
    whose middle is CENTRE, its forward turned TURN degrees (flat, up the
    world's up)."""
    import math
    a = math.radians(turn)
    forward, up = [math.cos(a), math.sin(a), 0.0], [0.0, 0.0, 1.0]
    left = run.cross(up, forward)
    position = [centre[i] - 0.5 * (extents[0] * forward[i] + extents[1] * left[i] + extents[2] * up[i])
                for i in range(3)]
    return position, forward, up


class VolumeWorld(FollowWorld):
    """FollowWorld with one of the level's trigger volumes (a box turned
    TURN degrees, its middle at CENTRE) and the script global that begins
    the walk (0 until CHANGES_AT, then a countdown). The unit's centre is
    0.6 below the eyes. COUNT volumes in the level; the volume on an object
    when OBJECT is not 0xffff."""

    def __init__(self, start, centre=(0.3, 0.0, 0.8), turn=45.0, extents=(0.8, 0.8, 2.0), changes_at=None,
                 count=6, object_name=0xffff, lift_after=None, carry_after=None, more=(), **world):
        FollowWorld.__init__(self, start, guide=(40.0, 40.0), **world)
        self.extents = list(extents)
        self.position, self.vforward, self.vup = volume_box(list(centre), turn, self.extents)
        self.changes_at, self.count, self.object_name = changes_at, count, object_name
        # LIFT_AFTER: once the unit has been inside this long, the floor
        # under the box rises 4.0 at 0.4 a second, the player on it;
        # MORE: the level's other volumes, (centre, turn, extents, object)
        self.lift_after, self.inside_since, self.lifted = lift_after, None, 0.0
        # CARRY_AFTER: once the unit has been inside this long, the floor
        # carries the player 20.0 along x at 0.4 a second (a ride)
        self.carry_after, self.carried = carry_after, 0.0
        self.more = [(volume_box(list(c), t, list(e)), list(e), o) for c, t, e, o in more]

    def read(self):
        FollowWorld.read(self)
        if self.lift_after is None and self.carry_after is None:
            return
        if self.inside_since is None and self.inside():
            self.inside_since = self.t
        if self.inside_since is None:
            return
        if self.lift_after is not None and self.t - self.inside_since >= self.lift_after and self.lifted < 4.0:
            step = min(0.4 * DeviceWorld.FRAME, 4.0 - self.lifted)
            self.lifted += step
            self.eye[2] += step
        if self.carry_after is not None and self.t - self.inside_since >= self.carry_after and self.carried < 20.0:
            step = min(0.4 * DeviceWorld.FRAME, 20.0 - self.carried)
            self.carried += step
            self.eye[0] += step

    def unit(self):
        return [self.eye[0], self.eye[1], self.eye[2] - 0.6]

    def inside(self):
        return run.volume_inside(self.unit(), self.position, self.vforward, self.vup, self.extents)[0]

    def values(self):
        g = 0 if self.changes_at is None or self.t < self.changes_at else max(0, 300 - int(self.t - self.changes_at))
        others = []
        for (position, forward, up), extents, o in self.more:
            others += [o, list(forward), list(up), list(position), list(extents)]
        return FollowWorld.values(self) + [self.count, self.object_name, list(self.vforward), list(self.vup),
                                           list(self.position), list(self.extents), self.unit(), g] + others


VOLUME_COLS = {"point": 0, "direction": 1, "flag": 2, "volume count": 16, "volume object": 17, "volume forward": 18,
               "volume up": 19, "volume position": 20, "volume extents": 21, "unit centre": 22, "hint global": 23}


def volume_others(n):
    """--volume-next's columns for a VolumeWorld with N more volumes: volume
    0 the main one, volume K its (K-1)th more."""
    got = {0: dict((role, VOLUME_COLS[role]) for role in ("volume object", "volume forward", "volume up",
                                                         "volume position", "volume extents"))}
    for k in range(1, n + 1):
        at = 24 + 5 * (k - 1)
        got[k] = {"volume object": at, "volume forward": at + 1, "volume up": at + 2, "volume position": at + 3,
                  "volume extents": at + 4}
    return got


def volume_world_run(limit=400.0, path=((0.0, 0.0), (5.0, 0.0), (5.0, 5.0)), before=((50.0, 50.0),),
                     global_index=43, wait_most=600.0, walked=True, next_=False, **world):
    """The view answer with its device answer done, and the volume answer,
    polled against a VolumeWorld. First the player walks PATH (0.3 a
    second, a read every 0.5 s) after standing at the places BEFORE (read
    before the walk test, not part of its path); then the device test is
    answered and the volume answer takes over: (world, answer)."""
    import math
    w = VolumeWorld([path[0][0], path[0][1], 1.6], **world)
    samples, t = [], 0.0
    for q in before:
        w.eye = [q[0], q[1], 1.6]
        t += 0.5
        samples.append((t, w.values()))
    walked_at = t + 0.5
    for a_, b in zip(path, path[1:]):
        n = max(1, int(math.ceil(math.hypot(b[0] - a_[0], b[1] - a_[1]) / 0.15)))
        for i in range(1, n + 1):
            w.eye = [a_[0] + (b[0] - a_[0]) * i / n, a_[1] + (b[1] - a_[1]) * i / n, 1.6]
            t += 0.5
            samples.append((t, w.values()))
    w.t = t
    w.yaw = math.degrees(math.atan2(path[-1][1] - path[-2][1], path[-1][0] - path[-2][0]))
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", t
    v = run.VolumeAnswer(dict(VOLUME_COLS), global_index=global_index, wait_most=wait_most,
                         others=volume_others(len(w.more)) if next_ else None)
    a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume = v
    a.phase, a.next_at = "device", 1e9
    a.walked_at = walked_at if walked else None
    a.frame_time = DeviceWorld.FRAME
    next_read = round(t + 0.5, 3)
    end = t + limit
    while w.t < end:
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + 0.5, 3)
        a.poll(w, w.t, w.t, samples)
    return w, a


@check
def volume_answer():
    """--answer-volume: once the device answer is done and the
    level's next wait begins (a script global changes, or at most a set
    time after), the player walks back along its own path (the camera's
    reads since the walk test) into a trigger volume, a box as the game
    tests it (trigger_volume_contains_point: the unit's centre in the box's frame), and
    stands there; a loop of the path is left out, two blocked walks make a
    step aside, a box on an object or not among the level's volumes is
    left alone. The option needs --answer-device, not with --answer-follow,
    adds the volume's watches and is kept in the settings."""
    import math
    notes = []
    # the box test: a box turned 45 degrees, 0.8 by 0.8 by 2.0, its middle
    # at (0.3, 0, 0.8): its middle and a point 0.5 along its forward are
    # inside, a point 0.5 along the world's x (past its corner's side) and
    # one above it are not
    position, forward, up = volume_box([0.3, 0.0, 0.8], 45.0, [0.8, 0.8, 2.0])
    inside = lambda p: run.volume_inside(p, position, forward, up, [0.8, 0.8, 2.0])[0]
    assert inside([0.3, 0.0, 0.8]) and inside([0.3 + 0.35 * 0.7071, 0.35 * 0.7071, 0.8])
    assert not inside([0.9, 0.0, 0.8]) and not inside([0.3, 0.0, 1.9]), "the box test"
    c = run.volume_centre(position, forward, up, [0.8, 0.8, 2.0])
    assert max(abs(x - y) for x, y in zip(c, [0.3, 0.0, 0.8])) < 1e-9, c
    # the walk back along an L round a block (the straight way is blocked)
    for name, kw in (("an L round a block, the wait's global changing at 40 s",
                      {"changes_at": "+40", "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("the turn stick the other way", {"changes_at": "+20", "turn": 6.0,
                                                       "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("a slow walk", {"changes_at": "+20", "walk": 0.03, "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("a loop in the path", {"changes_at": "+10", "path": ((0.0, 0.0), (4.0, 0.0), (4.0, 2.0),
                                                                          (2.0, 2.0), (2.0, -2.0), (5.0, -2.0))}),
                     ("--volume-global -1: at once", {"global_index": -1, "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("the global never changing: at the wait's end", {"wait_most": 30.0,
                                                                      "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("no path read: straight to the box", {"walked": False, "path": ((3.0, 3.0), (3.0, 3.1)),
                                                            "before": (), "global_index": -1})):
        kw = dict(kw)
        if isinstance(kw.get("changes_at"), str):
            # seconds after the device test (the end of the path's walk)
            path = kw.get("path", ((0.0, 0.0), (5.0, 0.0), (5.0, 5.0)))
            walk = sum(math.hypot(b[0] - a_[0], b[1] - a_[1]) for a_, b in zip(path, path[1:]))
            kw["changes_at"] = 0.5 * (1 + int(math.ceil(walk / 0.15)) + 2) + float(kw["changes_at"][1:])
        w, a = volume_world_run(**kw)
        v = a.volume
        s = v.summary()
        assert v.state == "inside" and w.inside(), (name, v.state, w.eye, v.rows[-6:])
        assert s["began at run second"] is not None and s["inside at run second"] is not None, (name, s)
        assert all(r["phase"] == "volume" for r in v.rows) and a.device.state == "done", name
        assert s["volume"]["extents"] == [0.8, 0.8, 2.0] and s["volume"]["count"] == 6, s["volume"]
        if "box" in kw:
            b = kw["box"]
            assert not (b[0] <= w.eye[0] <= b[2] and b[1] <= w.eye[1] <= b[3]), name
            assert s["way points"] >= 5 and s["path points"] >= 10, (name, s)
        if kw.get("changes_at") is not None:
            assert s["began at run second"] >= kw["changes_at"] - 0.6 and "global 43 changed from 0" in \
                s["began why"], (name, kw["changes_at"], s["began at run second"], s["began why"])
        if kw.get("global_index") == -1:
            assert s["began why"] == "at once" and s["began at run second"] - s["device answered at run second"] < 1
        if kw.get("wait_most"):
            assert "after the device test, global 43 unchanged" in s["began why"] and \
                29.0 <= s["began at run second"] - s["device answered at run second"] <= 31.0, s["began why"]
        if "loop" in name:
            assert s["loops cut"] >= 1, s
        if not kw.get("walked", True):
            assert s["way points"] <= 2 and s["walks"] >= 1, s
        notes.append("%s: inside at %.0f s, %d way points, %d walks, %d turns, %d aside" % (
            name, s["inside at run second"] - s["device answered at run second"], s["way points"], s["walks"],
            s["turns"], s["steps aside"]))
    # the pushes the pad was given are timed in reads, each with a note
    timed = [line for line, n in a.notes.items() if n.startswith("the volume:")]
    assert timed and all(line in w.made_lines for line in timed), "a step not made"
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "The volume answer (--answer-volume 0): the walk began at run second" in text and \
        "| Run second | What | Turned | Moved | To the way point |" in text and "its box 0.80 by 0.80 by 2.00" in text, text
    # waiting: no push before the global changes
    w, a = volume_world_run(limit=60.0, changes_at=1e9)
    assert a.volume.state == "waiting" and not a.volume.rows and a.volume.push is None, a.volume.rows[:3]
    # a box on an object, and a volume the level does not have: left alone
    w, a = volume_world_run(limit=30.0, object_name=7, global_index=-1)
    assert a.volume.state == "on an object" and "object name 7" in a.volume.problem and len(a.volume.rows) == 1
    w, a = volume_world_run(limit=30.0, count=0, global_index=-1)
    assert a.volume.state == "no such volume" and "not one of the level's 0" in a.volume.problem
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "no walk (the state at the end: no such volume)" in text, text
    # a fault of the volume answer's ends it, not the run
    w, a = volume_world_run(limit=10.0, global_index=-1)
    a.volume.act = None
    a.volume.push = None
    a.poll(w, w.t + 1.0, w.t + 1.0, [(w.t + 1.0, w.values())])
    assert a.volume.problem and "the volume answer stopped at run second" in a.volume.problem and \
        "TypeError" in a.volume.problem, a.volume.problem
    # the level lifts the player out of the box's top: it
    # stands, with no push after the lift began
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, box=[1.0, 1.0, 4.5, 4.4])
    v = a.volume
    s = v.summary()
    assert v.state == "lifted" and w.lifted >= 4.0 and s["lift top"] >= 3.9 and s["lifted at run second"], s
    lift_row = next(i for i, r in enumerate(v.rows) if r["what"].startswith("carried up out of volume 0"))
    assert not any(r["what"].startswith(("forward", "a turn", "a step")) for r in v.rows[lift_row:]), \
        v.rows[lift_row:][:4]
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "Carried up out of the box's top at run second" in text, text
    # the level carries the player out of the box along the floor (the
    # ride from the second level's volume 3): it stands, no push
    # after it; out of the box while a push of ours is under way: back in
    w, a = volume_world_run(limit=300.0, global_index=-1, carry_after=20.0)
    v = a.volume
    s = v.summary()
    assert v.state == "carried" and w.carried >= 20.0 and s["carried at run second"] and \
        s["carried most"] >= 19.0 and s["lifted at run second"] is None, (v.state, w.carried, s)
    carry_row = next(i for i, r in enumerate(v.rows) if r["what"].startswith("carried out of volume 0"))
    assert "after our last push ended: standing" in v.rows[carry_row]["what"], v.rows[carry_row]
    assert not any(r["what"].startswith(("forward", "a turn", "a step")) for r in v.rows[carry_row:]), \
        v.rows[carry_row:][:4]
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "Carried out of the box with no push of ours at run second" in text, text
    w, a = volume_world_run(limit=200.0, global_index=-1)
    v = a.volume
    assert v.state == "inside" and v.push is None, v.state
    v.push = {"kind": "walk", "began": w.t, "ended": None, "line": -1, "notes": 1}
    w.eye[0] += 3.0
    v.poll(a, None, w.t + 0.5, w.t + 0.5, [(w.t + 0.5, w.values())])
    assert v.state == "walk" and v.carried_at is None and v.rows[-1]["what"] == "out of volume 0 again", \
        (v.state, v.rows[-1:])
    notes.append("carried along the floor: stands")
    # --volume-next: after the lift, into the nearest volume on the new
    # floor (a nearer one on the old floor and one on an object left out)
    more = [((0.5, 1.6, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),      # 1: the old floor, nearer
            ((3.0, 2.0, 4.8), 30.0, (1.0, 1.2, 2.0), 0xffff),     # 2: the new floor
            ((1.0, -1.0, 4.8), 0.0, (1.0, 1.0, 2.0), 5)]          # 3: on an object
    w, a = volume_world_run(limit=400.0, global_index=-1, lift_after=20.0, more=more, next_=True)
    v = a.volume
    s = v.summary()
    assert v.state == "inside" and v.index == 2 and s["hops"] and s["hops"][0]["index"] == 2 and \
        s["hops"][0]["inside at"] is not None and v.visited == [0, 2], (v.state, v.index, s["hops"], v.rows[-4:])
    pos, fwd, up = w.more[1][0]
    assert run.volume_inside(w.unit(), pos, fwd, up, w.more[1][1])[0], w.eye
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "--volume-next: volume 2 (its box 1.00 by 1.20 by 2.00)" in text and "inside at run second" in text, text
    notes.append("lifted: stands; --volume-next: volume 2 at %.0f s" % (s["hops"][0]["inside at"] -
                                                                        s["device answered at run second"]))
    # the next level loads (another volume count): the answer stops
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, more=more, next_=True)
    t0 = w.t
    w.count = 52
    w.eye = [40.0, 40.0, 1.6]
    for i in range(100):
        w.read()
        a.poll(w, w.t, w.t, [(w.t, w.values())])
    v = a.volume
    assert v.state == "another level" and v.summary()["another level at run second"] >= t0, v.summary()
    assert v.push is None or v.push["began"] < t0 + 1.0, v.push
    text = "\n".join(run.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
    assert "Another level from run second" in text, text
    # no other volume on the new floor: the player stands
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, more=more[:1], next_=True)
    assert a.volume.state == "lifted" and any("no other volume on this floor" in r["what"] for r in a.volume.rows)
    # the watches: the scenario's trigger volumes (0x44 bytes each, at
    # +0x10c; their count at +0x108), the unit's centre and the global
    specs = run.volume_specs()
    assert specs == {"volume count": "g_scenario->0x108:i32", "volume object": "g_scenario->0x10c->0x4:u16",
                     "volume forward": "g_scenario->0x10c->0xc:f32x3", "volume up": "g_scenario->0x10c->0x18:f32x3",
                     "volume position": "g_scenario->0x10c->0x24:f32x3",
                     "volume extents": "g_scenario->0x10c->0x30:f32x3",
                     "unit centre": "g_object_headers->0x44->0x7d0->0x30:f32x3",
                     "hint global": "g_hs_global_values->0x44->0x2244:i32"}, specs
    assert run.volume_specs(5, 166, -1)["volume extents"] == "g_scenario->0x10c->0x184:f32x3" and \
        "hint global" not in run.volume_specs(5, 166, -1)
    got, bad = run.watch_specs(list(specs.values()))
    assert not bad and len(got) == len(specs), bad
    stage = Stage()
    try:
        base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device")
        status, out, err = capture(stage.argv(*(base + ("--answer-volume",))), stage.env())
        assert status == 0 and "then the volume answer's (trigger volume 0, once global 43 changes, 600 s at most)" \
            in out, out + err
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert settings["answer_volume"] == {"index": 0, "player": 166, "global": 43, "wait": 600.0,
                                             "next": False}, settings
        assert all(spec in settings["watch"] for spec in specs.values()), settings["watch"]
        status, out, err = capture(stage.argv(*(base + ("--answer-volume", "2", "--volume-global", "-1"))),
                                   stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_volume"]["index"] == 2 and "(trigger volume 2, at once)" in out, out
        assert "g_scenario->0x10c->0xb8:f32x3" in settings["watch"], settings["watch"]
        status, out, err = capture(stage.argv(*(base + ("--answer-volume", "--volume-next"))), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_volume"]["next"] and "the nearest volume on the new floor" in out, \
            out + err
        assert "g_scenario->0x10c->0x%x:f32x3" % (0x44 * 15 + 0x30) in settings["watch"], settings["watch"]
        for bad, why in ((("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-volume"),
                          "--answer-volume needs --answer-device"),
                         (base + ("--volume-next",), "--volume-next needs --answer-volume"),
                         (base + ("--answer-volume", "--answer-follow"), "name one"),
                         (base + ("--answer-volume", "--volume-global", "-2"), "--volume-global is"),
                         (base + ("--answer-volume", "--volume-wait", "-1"), "--volume-wait is")):
            status, out, err = capture(stage.argv(*bad), stage.env())
            assert status != 0 and why in err, (bad, err)
        status, out, err = capture(stage.argv(*base), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_volume"] is None, settings
    finally:
        stage.close()
    return "; ".join(notes)


class LevelScripts:
    """A stand-in for the ScriptReader of a LevelWorld: newest() gives the
    level's threads as port/link.py's reader reads them, read every
    EVERY seconds of the world's clock."""

    class Code:
        def function(self, address):
            return None

    def __init__(self, world, every=2.0):
        self.world, self.every = world, every
        self.sampler = type("Sampler", (), {"code": LevelScripts.Code()})()
        self.read_at, self.threads = None, []

    def newest(self):
        w = self.world
        if self.read_at is None or w.t - self.read_at >= self.every:
            self.read_at, self.threads = w.t, w.threads()
        return self.threads, self.read_at


class LevelWatcher:
    """A stand-in watcher for a LevelWorld's trigger volumes: value(spec)
    gives a volume's field by the spec volume_specs() makes for it."""

    def __init__(self, world):
        self.world, self.mem = world, object()
        self.reads = 0

    def value(self, spec):
        self.reads += 1
        w = self.world
        for g, v in getattr(w, "script_globals", {}).items():
            # a script global: a byte under three bytes that are not its own
            if spec[0] == run.script_global_spec(g):
                return ((v(w.t) if callable(v) else v) & 0xff) - 256
        if hasattr(w, "table"):
            # the level's structure index and its table of structure changes
            if spec[0] == run.STRUCTURE_NOW:
                return 0xffff if w.now is None else w.now
            if spec[0] == run.STRUCTURE_COUNT:
                return len(w.table)
            for k, row in enumerate(w.table):
                for (name, at), v in zip(run.STRUCTURE_FIELDS, row):
                    if spec[0] == run.STRUCTURE_ROWS % (run.STRUCTURE_ROW * k + at):
                        return v
        for k, (position, forward, up, extents, obj) in self.world.boxes.items():
            specs = run.volume_specs(k, run.VOLUME_PLAYER, -1)
            got = {specs["volume count"]: self.world.count, specs["volume object"]: obj,
                   specs["volume forward"]: list(forward), specs["volume up"]: list(up),
                   specs["volume position"]: list(position), specs["volume extents"]: list(extents)}
            if spec[0] in got:
                return got[spec[0]]
        return None


class LevelWorld(VolumeWorld):
    """VolumeWorld as another level: its trigger volumes BOXES ({index:
    (centre, turn, extents, object name)}), an opening scene whose camera
    is 30 away from the player until SCENE_END, and a script (40) that
    waits on the volumes of WAITS in turn (each a test of function 34 on
    the volume's index, inside a wait of function 20), each passed once
    the unit has been inside its box 2 s; a thread of another script (41)
    sleeps all the while."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, **world):
        VolumeWorld.__init__(self, start, count=30, **world)
        self.also = also            # (script, volume): another wait all the while, never passed
        self.boxes = dict((k, volume_box(list(c), t, list(e)) + (list(e), o)) for k, (c, t, e, o) in boxes.items())
        self.waits, self.scene_end = list(waits), scene_end
        self.since, self.passed = None, []

    def inside_box(self, k):
        if k not in self.boxes:
            return False
        position, forward, up, extents, _ = self.boxes[k]
        return run.volume_inside(self.unit(), position, forward, up, extents)[0]

    def settle(self):
        """After a read's move, before the waits are judged: nothing here
        (a subclass's walls)."""

    def read(self):
        VolumeWorld.read(self)
        self.settle()
        if not self.waits:
            return
        if self.inside_box(self.waits[0]):
            self.since = self.t if self.since is None else self.since
            if self.t - self.since >= 2.0:
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
                self.since = None
        else:
            self.since = None

    def threads(self):
        # script 41 sleeps in its block, whose statements test volume 12 and
        # 9 later on: no wait (no sleep until among its frames)
        got = [(0x00290001, 41, 0, ("call", 0, None, [
            ("call", 19, None, [("value", 6, 900)]),
            ("call", 21, None, [("call", 34, None, [("value", 5, 12), ("call", 500, None, [])])]),
            ("call", 21, None, [("call", 33, None, [("value", 5, 9), ("call", 500, None, [])])])]), 5000, [0])]
        if self.also:
            got.insert(0, (0x002a0002, self.also[0], 33, ("call", 33, None, [
                ("value", 5, self.also[1]), ("call", 28, None, [])]), 0, [33, 21, 0]))
        if self.waits:
            k = self.waits[0]
            got.insert(0, (0x00280000, 40, 2, ("call", 2, None, [
                ("call", 34, None, [("value", 5, k), ("call", 500, None, [])]),
                ("call", 7, None, [])]), 0, [2, 21, 0]))
        return got

    def values(self):
        v = VolumeWorld.values(self)
        if self.t < self.scene_end:
            v[0] = [self.eye[0] + 30.0, self.eye[1], self.eye[2] + 5.0]
        return v


def level_world_run(limit=500.0, boxes=None, waits=(9, 12), scene_end=20.0, scripts_every=2.0, also=None,
                    kind=None, cell=None, start=None, fine=None, ways=None, **world):
    """The view answer with its device answer done and its volume answer at
    another level, and the level answer, polled against a LevelWorld (or
    the world class KIND): (world, answer). CELL: the search's cell (the
    harness's own when None). WAYS: a way file's lines as read_ways()
    gives them."""
    import math
    boxes = boxes or {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                      12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w = (kind or LevelWorld)(list(start) if start else [0.0, 0.0, 1.6], boxes, waits, scene_end, also, **world)
    w.yaw = 0.0
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", 0.0
    v = run.VolumeAnswer(dict(VOLUME_COLS))
    v.state = "another level"
    watcher = getattr(w, "watcher_class", LevelWatcher)(w)
    scripts = (BackScripts if hasattr(w, "game_time") else LevelScripts)(w, scripts_every)
    lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, scripts, watcher,
                         cell=run.LEVEL_CELL if cell is None else cell,
                         fine=run.LEVEL_FINE_CELL if fine is None else fine, ways=ways)
    a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume, a.level = v, lv
    a.phase, a.next_at = "device", 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, next_read, end = [], 0.0, limit
    while w.t < end:
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + 0.5, 3)
        a.poll(w, w.t, w.t, samples)
    return w, a


class StandWorld(LevelWorld):
    """LevelWorld whose script 40 may wait on a far machine between its
    volume waits (a step "machine" in WAITS): a thread under a sleep until
    whose condition is function 18 on function 257 of object name 467,
    the machine's position at 0.1 or under (script 334). The
    machine moves only while the player stays within STAY of where that
    wait began (the game updates it only while its cluster is active);
    it gets there after SECONDS of that. MOVES counts the reads the
    player spent away during the wait."""

    def __init__(self, start, boxes, waits, seconds=6.0, stay=1.0, facing=None, on_global=False, **world):
        LevelWorld.__init__(self, start, boxes, waits, **world)
        # (the step "machine" is a wait for a script global, which the other script sets in its volume)
        self.on_global = on_global
        self.seconds, self.stay = seconds, stay
        self.facing = facing        # the machine moves only while the view's turn angle is within 50 of this
        self.left_s, self.at, self.moves = None, None, 0

    def read(self):
        if self.waits and (self.waits[0] == "structure" or (self.on_global and self.waits[0] == "machine")):
            # the level's structure changes once the player is in the other
            # script's volume
            VolumeWorld.read(self)
            if self.also and self.inside_box(self.also[1]):
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
            return
        if not self.waits or self.waits[0] != "machine":
            LevelWorld.read(self)
            return
        VolumeWorld.read(self)
        u = self.unit()
        if self.at is None:
            self.at, self.left_s = list(u), self.seconds
        if run.flat(u, self.at) > self.stay:
            self.moves += 1
        elif self.facing is None or abs(run.off(self.yaw, self.facing)) <= 50.0:
            self.left_s -= self.FRAME
        if self.left_s <= 0:
            self.passed.append((self.waits.pop(0), round(self.t, 1)))
            self.at = None

    def threads(self):
        if self.waits and self.waits[0] == "structure":
            # script 337 at its end: a sleep until function 13
            # of function 510 and 2
            return [(0x00280000, 40, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 2)]), 0,
                     [13, 21, 0]),
                    (0x002a0002, self.also[0], 33, ("call", 33, None, [
                        ("value", 5, self.also[1]), ("call", 28, None, [])]), 0, [33, 21, 0])]
        if not self.waits or self.waits[0] != "machine":
            return LevelWorld.threads(self)
        got = []
        if self.on_global:
            # The script waits for a script global only
            return [(0x00280000, 40, 21, ("call", 21, None, [("global", 45)]), 0, [21, 0]),
                    (0x002a0002, self.also[0], 33, ("call", 33, None, [
                        ("value", 5, self.also[1]), ("call", 28, None, [])]), 0, [33, 21, 0])]
        if self.also:
            got.append((0x002a0002, self.also[0], 33, ("call", 33, None, [
                ("value", 5, self.also[1]), ("call", 28, None, [])]), 0, [33, 21, 0]))
        got.insert(0, (0x00280000, 40, 18, ("call", 18, None, [
            ("call", 257, None, [("value", 6, 0xffff01d3)]), ("value", 7, 0x3dcccccd)]), 0, [18, 21, 0, 0]))
        return got


def stand_world_run(limit=400.0, waits=(9, "machine", 15), also=(42, 12), **world):
    """level_world_run's view, device, volume and level answers against a
    StandWorld: (world, answer)."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((1.0, 4.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    w = StandWorld([0.0, 0.0, 1.6], boxes, waits, also=also, **world)
    w.yaw = 0.0
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", 0.0
    v = run.VolumeAnswer(dict(VOLUME_COLS))
    v.state = "another level"
    lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, LevelScripts(w, 2.0), LevelWatcher(w))
    a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume, a.level = v, lv
    a.phase, a.next_at = "device", 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, next_read = [], 0.0
    while w.t < limit:
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + 0.5, 3)
        a.poll(w, w.t, w.t, samples)
    return w, a


@check
def level_stand():
    """--answer-level's stand: once script 40's volume 9 has
    passed, the player stands while that script waits on a far machine
    (which moves only while the player stays put), though script 42's
    volume 12 is waited for nearer; then script 40's next volume (15)
    comes before script 42's; the stand in the report. A script that waits
    for a script global only is stood for LEVEL_STAND_GLOBAL seconds, then
    another's volume is walked to. Without the stand
    (LEVEL_STAND_MOST at 0) the answer walks to volume 12 and the machine
    stops."""
    w, a = stand_world_run(seconds=20.0)
    lv = a.level
    s = lv.summary()
    assert [p[0] for p in w.passed] == [9, "machine", 15], w.passed
    assert w.moves == 0, w.moves
    assert [(h["script"], h["index"]) for h in lv.hops][:3] == [(40, 9), (40, 15), (42, 12)], lv.hops
    st = s["stands"]
    assert st and st[0]["script"] == 40 and st[0]["to"] is not None and \
        st[0]["why"] == "script 40 waits for volume 15" and "waits on function 18" in st[0]["doing"], st
    assert st[0]["from"] <= w.passed[0][1] + 8.0 and st[0]["to"] >= w.passed[1][1], (st, w.passed)
    text = "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert "Stood for script 40 from" in text and "waits on function 18" in text, text
    # the script's thread ends with its wait: no stand, the other script's
    # volume next
    w, a = stand_world_run(waits=(9,), limit=200.0)
    st = a.level.summary()["stands"]
    assert not st and a.level.stand_for is None and \
        [(h["script"], h["index"]) for h in a.level.hops][:2] == [(40, 9), (42, 12)], (st, a.level.hops)
    # a wait for nothing but a script global, which the other script sets once the player is in its volume:
    # there after LEVEL_STAND_GLOBAL seconds, not LEVEL_STAND_MOST
    w, a = stand_world_run(on_global=True, limit=250.0)
    st = a.level.summary()["stands"]
    assert [p[0] for p in w.passed][:2] == [9, "machine"] and "script global only" in st[0]["why"] and \
        abs(st[0]["to"] - st[0]["from"] - run.LEVEL_STAND_GLOBAL) <= 4.0, (w.passed, st)
    # without the stand: the walk to the other script's volume stops the
    # machine (the stand-in shows what earlier runs saw)
    keep = run.LEVEL_STAND_MOST
    run.LEVEL_STAND_MOST = 0.0
    try:
        w, a = stand_world_run(limit=150.0, seconds=20.0)
    finally:
        run.LEVEL_STAND_MOST = keep
    assert w.moves > 0 and [p[0] for p in w.passed][:1] == [9] and "machine" not in [p[0] for p in w.passed], \
        (w.moves, w.passed)
    moves = w.moves
    # a look round: the machine moves only while the view
    # points back the way the player came; after LEVEL_STAND_LOOK seconds
    # of the stand the view is turned a step at a time, the player still
    # standing, and the machine's wait passes
    w, a = stand_world_run(limit=700.0, seconds=20.0, facing=180.0)
    st = a.level.summary()["stands"]
    assert [p[0] for p in w.passed] == [9, "machine", 15] and w.moves == 0 and st[0].get("looks", 0) >= 2 and \
        st[0]["to"] - st[0]["from"] >= run.LEVEL_STAND_LOOK, (w.passed, w.moves, st)
    text = "\n".join(run.level_text(dict(a.level.summary(), rows=a.level.rows)))
    assert "turns of the view in a look round" in text and \
        any("standing, a look round" in r["what"] or "a look round" in r["what"] for r in a.level.rows), text
    looks = st[0]["looks"]
    # a wait on the level's structure index: no stand, the
    # other script's volume next, and the structure's wait passes there
    w, a = stand_world_run(waits=(9, "structure"), limit=200.0)
    st = a.level.summary()["stands"]
    assert [p[0] for p in w.passed] == [9, "structure"] and not st and \
        [(h["script"], h["index"]) for h in a.level.hops][:2] == [(40, 9), (42, 12)], (w.passed, st, a.level.hops)
    assert run.expr_calls(("call", 13, None, [("call", 510, None, []), ("value", 5, 2)])) == {13, 510}
    return "the machine passed with the player stood; volume 15 before 12; a thread's end; without the stand %d " \
        "reads away; a look round of %d turns; no stand for the structure's wait" % (moves, looks)


@check
def level_answer():
    """--answer-level: once the volume answer has seen another
    level, the level's waits are read from its script threads (a test of
    function 34 on a constant volume, inside the innermost frame's
    expression of a thread with a sleep until among its frames; a thread
    sleeping in a block whose later statements test volumes is no wait);
    the answer waits out the opening scene (the camera far
    from the player's unit), takes the nearest of the waited volumes (a
    far one waits all the while), reads its box once through the watcher,
    walks straight into it and stands there until no thread tests it,
    then answers the next wait the same way; a volume on an object or
    one the level lacks is left alone; no wait, no push; a fault of its
    own ends it, not the run; the watches, the settings and the refusals."""
    import math
    w, a = level_world_run(boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                                  12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff),
                                  14: ((40.0, 40.0, 0.8), 0.0, (2.0, 2.0, 2.0), 0xffff)}, also=(42, 14))
    lv = a.level.summary()
    assert [p[0] for p in w.passed] == [9, 12], (w.passed, lv["hops"], a.level.rows[-8:])
    hops = lv["hops"]
    assert [(h["script"], h["index"]) for h in hops][:2] == [(40, 9), (40, 12)] and \
        all(h["passed at"] is not None and h["inside at"] is not None for h in hops[:2]), hops
    assert [42, 14, 56.57] in lv["distances"] and [40, 9, 3.61] in lv["distances"], lv["distances"]
    assert hops[0]["view at"] >= 20.0 and hops[0]["read at"] >= 20.0, hops[0]
    first_push = min(r["run second"] for r in a.level.rows if r.get("moved") is not None or
                     r.get("turned") is not None)
    assert first_push >= 20.0, "a push before the player's view: %r" % first_push
    assert lv["passed"] == [[40, 9], [40, 12]], lv
    waits = dict(((x["script"], tuple(x["volumes"])), x) for x in lv["waits"])
    assert sorted(waits) == [(40, (9,)), (40, (12,)), (42, (14,))] and \
        "(function 34)[0x9, ? (function 500)]" in waits[(40, (9,))]["expression"], lv["waits"]
    text = "\n".join(run.level_text(dict(lv, rows=a.level.rows)))
    assert "Script 40's wait for volume 9" in text and "passed at" in text and "script 40, function 2 (volume 9)" \
        in text, text
    # the nearest the unit came to each box's middle: within the box for
    # the two passed; a wait never got into gives it in the report
    assert all(h["nearest"] is not None and h["nearest"] <= 1.0 for h in hops[:2]), hops
    blocked = dict(hops[0], **{"inside at": None, "passed at": None, "nearest": 4.21})
    assert "never inside (the unit's centre 4.21 from its middle at the nearest); not passed" in \
        "\n".join(run.level_text(dict(lv, hops=[blocked]))), blocked
    walks = lv["walks"]
    # a box on an object and one the level lacks: left alone, no push
    w2, a2 = level_world_run(limit=120.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 7)}, waits=(9, 33))
    l2 = a2.level.summary()
    assert l2["left alone"] == [[40, 9]] and not l2["hops"] and l2["walks"] == 0, l2
    w3, a3 = level_world_run(limit=120.0, waits=(33,))
    l3 = a3.level.summary()
    assert l3["left alone"] == [[40, 33]] and l3["walks"] == 0, l3
    # no wait at all: no push
    w4, a4 = level_world_run(limit=120.0, waits=())
    l4 = a4.level.summary()
    assert l4["walks"] == 0 and l4["turns"] == 0 and not l4["hops"] and l4["state at the end"] == "reading", l4
    # a fault of its own ends it, not the run
    w5b = LevelWorld([0.0, 0.0, 1.6], {}, (9,))

    def broken(*args):
        raise RuntimeError("a made-up fault")
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.state = "done"
    v = run.VolumeAnswer(dict(VOLUME_COLS))
    v.state = "another level"
    lv5 = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, LevelScripts(w5b), LevelWatcher(w5b))
    lv5.read = broken
    a6 = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a6.volume, a6.level, a6.phase, a6.frame_time = v, lv5, "device", DeviceWorld.FRAME
    w5b.read()
    a6.poll(w5b, 1.0, 1.0, [(1.0, w5b.values())])
    assert lv5.problem and "made-up fault" in lv5.problem, lv5.problem
    # the option: its watches and settings, and its refusals
    stage = Stage()
    try:
        base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device")
        status, o, err = capture(stage.argv(*(base + ("--answer-volume", "--scripts", "--answer-level",
                                                      "--level-tests", "34,0x30"))), stage.env())
        assert status == 0 and '"answer_level": {"cell": 1.0, "fine": 0.5, "tests": [34, 48], "way": null}' in o and \
            "a search for a way round over cells 1 wide, a finer one (0.5) near a box on another floor" in o and \
            "g_scenario_loaded_structure:u16" in o and "g_scenario->0x130:i32" in o and "the way file" not in o and \
            "g_player_records->0x44->0x2c:unit" in o and "then, in another level, the level answer's" in o, err + o
        # --level-way: the kept file named in the settings; refused without the level
        # answer, for a file that is not there and for one with a line that is none of a way file's
        level = base + ("--answer-volume", "--scripts", "--answer-level")
        kept = os.path.join(HERE, run.LEVEL_WAY_FILE)
        status, o, err = capture(stage.argv(*(level + ("--level-way", kept))), stage.env())
        assert status == 0 and '"way": "level-way.txt"' in o and \
            "the ways, holds, stand places and avoided places of the way file level-way.txt first; a search for a way round" in o, \
            err + o
        bad = os.path.join(stage.dir, "bad-way.txt")
        with open(bad, "w") as f:
            f.write("level 52\nway 7 1 2\n")
        for argv, want in (((base + ("--level-way", kept)), "--level-way needs --answer-level"),
                           ((level + ("--level-way", os.path.join(stage.dir, "no-such-way.txt"))),
                            "--level-way: the way file cannot be read"),
                           ((level + ("--level-way", bad)), "--level-way: line 2 of bad-way.txt is no line")):
            status, o, err = capture(stage.argv(*argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        for argv, want in (((base + ("--answer-level", "--scripts")), "--answer-level needs --answer-volume"),
                           ((base + ("--answer-volume", "--answer-level")), "--answer-level needs --answer-volume"),
                           (("--dry-run", "--no-data", "--answer-level"), "--answer-level needs --answer-view"),
                           ((base + ("--answer-volume", "--scripts", "--answer-level", "--level-tests", "x")),
                            "--level-tests is a comma list")):
            status, o, err = capture(stage.argv(*argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        assert not os.path.exists(stage.seen), "something ran"
    finally:
        stage.close()
    return "two waits passed in turn (at %s s), %d walks; a box on an object, a missing one, no wait, a fault" % (
        " and ".join("%.0f" % p[1] for p in w.passed), walks)


class WallWorld(LevelWorld):
    """LevelWorld with walls: flat segments ((x, y), (x, y))
    the player's move cannot cross. A move across one is tried along x
    alone, then along y alone (a slide along the wall), and is otherwise
    not made. BUMPS counts the reads a wall stopped or turned a move."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, walls=(), **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.walls, self.bumps, self.was = [tuple(w) for w in walls], 0, list(self.eye)

    @staticmethod
    def crosses(a, b, wall):
        (cx, cy), (dx, dy) = wall

        def side(px, py, qx, qy, rx, ry):
            return (qx - px) * (ry - py) - (qy - py) * (rx - px)
        s1, s2 = side(a[0], a[1], b[0], b[1], cx, cy), side(a[0], a[1], b[0], b[1], dx, dy)
        s3, s4 = side(cx, cy, dx, dy, a[0], a[1]), side(cx, cy, dx, dy, b[0], b[1])
        return s1 * s2 <= 0 and s3 * s4 <= 0 and (s1 != s2 or s3 != s4)

    def settle(self):
        was, now = self.was, list(self.eye)
        if now[:2] != was[:2] and any(self.crosses(was, now, w) for w in self.walls):
            self.bumps += 1
            for to in ([now[0], was[1]], [was[0], now[1]], was[:2]):
                if to == was[:2] or not any(self.crosses(was, to, w) for w in self.walls):
                    self.eye[0], self.eye[1] = to
                    break
        self.was = list(self.eye)


class DeckWorld(WallWorld):
    """WallWorld with a second floor: a deck HIGH above the
    floor over the rectangle DECK ((x0, y0), (x1, y1)), the floor going on
    under it, and a ramp over RAMP that rises along x from the floor at
    its x0 to the deck at its x1 (walled along its two sides, and shut at
    its top for a player under the deck). The player is on the deck only
    by way of the ramp, and falls to the floor off the deck's edge."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, deck=((5.0, -3.0), (12.0, 7.0)),
                 ramp=((1.0, 5.0), (5.0, 7.0)), high=2.4, **world):
        (rx0, ry0), (rx1, ry1) = ramp
        walls = tuple(world.pop("walls", ())) + (((rx0, ry0), (rx1, ry0)), ((rx0, ry1), (rx1, ry1)))
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=walls, **world)
        self.deck, self.ramp, self.high = deck, ramp, high
        self.up, self.on_ramp, self.base, self.climbs = False, False, self.eye[2], 0

    @staticmethod
    def within(p, rect):
        return rect[0][0] <= p[0] <= rect[1][0] and rect[0][1] <= p[1] <= rect[1][1]

    def settle(self):
        was = list(self.was)
        WallWorld.settle(self)
        now = self.eye
        (rx0, _), (rx1, _) = self.ramp
        if self.within(now, self.ramp):
            if not self.on_ramp:
                if was[0] < rx0 or self.up:
                    self.on_ramp = True
                else:               # under the deck, at the ramp's top end: shut
                    self.eye[0], self.eye[1] = was[0], was[1]
                    self.was = list(self.eye)
        elif self.on_ramp:
            self.on_ramp = False
            self.up = now[0] > rx1
            self.climbs += 1 if self.up else 0
        if self.up and not self.on_ramp and not self.within(now, self.deck):
            self.up = False         # off the deck's edge
        if self.on_ramp:
            z = self.high * (self.eye[0] - rx0) / (rx1 - rx0)
        else:
            z = self.high if self.up else 0.0
        self.eye[2] = self.base + z


class StairWorld(WallWorld):
    """WallWorld with ground at several heights: SURFACES is
    a list of (((x0, y0), (x1, y1)), (h00, hx, hy)), ground over that
    rectangle at the height h00 + hx (x - x0) + hy (y - y0) above the
    floor; the floor (height 0) is everywhere but under the rectangles of
    HOLES (what stands solid on it). A move goes to the highest ground at
    its end that is no more than STEP above the player's height (a fall
    of any size is made), and is not made when there is none: tried whole,
    then along x alone, then along y alone, as a wall's slide. TOP is the
    highest the player has stood."""

    STEP = 0.35

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, surfaces=(), holes=(), **world):
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.surfaces, self.holes = list(surfaces), list(holes)
        self.base, self.z, self.top = self.eye[2], 0.0, 0.0

    @staticmethod
    def within(p, rect):
        return rect[0][0] <= p[0] <= rect[1][0] and rect[0][1] <= p[1] <= rect[1][1]

    def ground(self, p, z):
        """The height the player stands at over P coming from height Z,
        or None when no ground there can be stepped onto."""
        got = [] if any(self.within(p, h) for h in self.holes) else [0.0]
        for rect, (h0, hx, hy) in self.surfaces:
            if self.within(p, rect):
                got.append(h0 + hx * (p[0] - rect[0][0]) + hy * (p[1] - rect[0][1]))
        got = [h for h in got if h <= z + self.STEP]
        return max(got) if got else None

    def settle(self):
        was, now = list(self.was), list(self.eye)
        if now[:2] != was[:2]:
            for k, to in enumerate(([now[0], now[1]], [now[0], was[1]], [was[0], now[1]])):
                if to == was[:2] or any(self.crosses(was, to, w) for w in self.walls):
                    continue
                h = self.ground(to, self.z)
                if h is None:
                    continue
                self.eye[0], self.eye[1], self.z = to[0], to[1], h
                self.bumps += 1 if k else 0
                break
            else:
                self.eye[0], self.eye[1] = was[0], was[1]
                self.bumps += 1
        self.top = max(self.top, self.z)
        self.eye[2] = self.base + self.z
        self.was = list(self.eye)


def stair_level(shift=(0.0, 0.0), island=True):
    """A stand-in level in the shape the runs' records give the room of
    the next level's volume 7 (no number of it is the level's): an upper
    floor 2.0 above the lowest one, the waited box on its edge and partly
    over the lower floor; beside the box a stair of two flights 1.1 wide,
    the lower one rising away from the box to a landing 1.0 up (a second
    lower flight comes up to the landing from the far side), the upper
    one coming back beside it to the upper floor; and a platform 0.5 high
    between the player's start and the box, got onto by a ramp on its far
    side. SHIFT moves the whole level, so the search's grid lies
    otherwise on it. Gives level_world_run's settings: boxes, walls,
    surfaces, holes, and the player's start."""
    sx, sy = shift

    def r(x0, y0, x1, y1):
        return ((x0 + sx, y0 + sy), (x1 + sx, y1 + sy))

    def seg(x0, y0, x1, y1):
        return ((x0 + sx, y0 + sy), (x1 + sx, y1 + sy))
    north, south = r(-1.7, 0.2, 0.3, 1.35), r(-3.9, 0.2, -2.7, 1.35)
    landing, upper, deck = r(-2.7, 0.2, -1.7, 2.5), r(-1.7, 1.35, 0.0, 2.5), r(0.0, 1.35, 6.0, 8.0)
    surfaces = [(north, (1.15, -0.5, 0.0)),         # 0.15 at its foot (a first stair), 1.0 at the landing
                (south, (0.1, 0.75, 0.0)),          # 0.1 at its foot, 1.0 at the landing
                (landing, (1.0, 0.0, 0.0)),
                (upper, (1.0, 1.0 / 1.7, 0.0)),     # 1.0 at the landing, 2.0 at the upper floor
                (deck, (2.0, 0.0, 0.0))]
    holes = [north, south, landing, upper]
    walls = [seg(-12.0, -10.0, 6.0, -10.0), seg(6.0, -10.0, 6.0, 10.0), seg(6.0, 10.0, -12.0, 10.0),
             seg(-12.0, 10.0, -12.0, -10.0),
             seg(-3.9, 0.2, 0.3, 0.2),              # the stair's outer side
             seg(-1.7, 1.35, 0.3, 1.35),            # between the lower flight and the upper one
             seg(-3.9, 1.35, -2.7, 1.35), seg(-2.7, 1.35, -2.7, 2.5),  # the far flight's side, the landing's end
             seg(-2.7, 2.5, 0.0, 2.5)]              # the landing's and the upper flight's inner side
    if island:
        block, ramp = r(-3.0, -4.0, 3.0, -1.0), r(-4.0, -4.0, -3.0, -1.0)
        surfaces += [(block, (0.5, 0.0, 0.0)), (ramp, (0.0, 0.5, 0.0))]
        holes += [block, ramp]
    # the box as the level's: 2.02 by 3.18 by 1.42, the upper floor 0.37
    # above its floor (the unit's centre is 1.0 above the ground it stands on)
    boxes = {7: ((1.01 + sx, 1.59 + sy, 3.34), 0.0, (2.02, 3.18, 1.42), 0xffff)}
    return {"boxes": boxes, "walls": tuple(walls), "surfaces": surfaces, "holes": holes,
            "start": [-1.4 + sx, -4.8 + sy, 1.6]}


def strip_level():
    """The stand-in level rebuilt from what the runs read of
    the next level's volume 7 (places in the player's start frame, heights
    above the lowest floor; no number of it is the level's own beyond
    those measured places): two rooms side by side with a wall between
    them and a door at its far end. In the near room a platform 0.5 high
    lies between the door and the stair, railed on the stair's side, so
    the stair is shut toward it. The stair stands at the wall's other
    end: a lower flight 1.1 wide whose foot is under the box and which
    rises away from it to a landing 1.0 up, and an upper flight that comes
    back beside it to the upper floor, where the waited box hangs partly
    over the lower floor. The foot is reached only from the far room, by a
    strip of floor that passes under the landing and the upper flight to
    the floor under the box: through the door, back along the far room,
    and up the strip. Gives level_world_run's settings and the walked way
    (WAY: world places with heights above the floor)."""
    def r(x0, y0, x1, y1):
        return ((x0, y0), (x1, y1))
    lower = r(18.3, -0.1, 19.4, 2.4)        # rises toward -y: 0.07 at its foot (y 2.4), 1.0 at the landing
    landing = r(17.0, -0.6, 19.4, -0.1)     # 1.2 at the upper flight's end, 1.0 at the lower one's
    upper = r(17.0, -0.1, 17.7, 1.9)        # rises toward +y: 1.2 to 2.0
    over = r(16.5, 1.9, 17.7, 4.4)          # the upper floor's edge, the floor under the box beneath it
    block = r(19.8, -0.4, 23.9, 5.6)        # the platform
    slope = r(20.4, 5.6, 22.2, 7.0)         # onto it from the near room's left side
    surfaces = [(lower, (1.0, 0.0, -0.372)), (landing, (1.2, -0.2 / 2.4, 0.0)), (upper, (1.2, 0.0, 0.4)),
                (over, (2.0, 0.0, 0.0)), (block, (0.5, 0.0, 0.0)), (slope, (0.5, 0.0, -0.5 / 1.4))]
    holes = [lower, block, slope]
    walls = [r(16.5, -6.5, 29.0, -6.5), r(29.0, -6.5, 29.0, 8.0), r(29.0, 8.0, 16.5, 8.0), r(16.5, 8.0, 16.5, -6.5),
             r(19.4, -1.0, 26.5, -1.0), r(28.0, -1.0, 29.0, -1.0),      # between the rooms; the door 26.5 to 28.0
             r(19.8, -1.0, 19.8, 4.4),                                  # the platform's rail on the stair's side
             r(16.5, 4.4, 19.8, 4.4),                                   # the floor under the box, shut to the near room
             r(19.4, -1.0, 19.4, 2.4),                                  # the lower flight's outer side
             r(18.3, -0.1, 18.3, 1.9)]                                  # and its inner side (entered at its foot)
    boxes = {7: ((17.12, 2.77, 3.34), 90.0, (2.02, 3.18, 1.42), 0xffff)}
    way = [(27.25, -0.5, 0.0), (27.2, -2.4, 0.0), (25.3, -3.3, 0.0), (22.7, -4.3, 0.0), (20.4, -3.9, 0.0),
           (18.8, -2.3, 0.0), (17.9, -1.2, 0.0), (17.5, 0.65, 0.0), (17.45, 1.75, 0.0), (17.9, 2.9, 0.0),
           (18.85, 2.8, 0.0), (18.85, 1.5, 0.4), (18.85, 0.3, 0.85), (18.85, -0.35, 1.0), (17.9, -0.35, 1.1),
           (17.35, -0.3, 1.2), (17.35, 0.9, 1.6), (17.35, 1.8, 1.96), (17.0, 2.2, 2.0)]
    return {"boxes": boxes, "walls": tuple(walls), "surfaces": surfaces, "holes": holes,
            "start": [27.25, 0.3, 1.6], "way": way}


class StructureWorld(LevelWorld):
    """LevelWorld with the level's structure index and its table of
    structure changes: TABLE is [(volume, from, to)], NOW the
    index of the current structure. Once script 40's volume waits are
    passed it waits on the structure index (a sleep until function 13 of
    function 510 and WANTED) until the index is WANTED or more. The index
    changes to a row's other structure in the read that finds the unit
    inside the row's volume while the row's structure is the current one
    (not for a volume in DEAD); CHANGED lists the rows taken. With EARLY,
    script 44 waits on the index from the level's start. With FINISHED,
    script 40's thread stays in the list once the index is WANTED, its
    sleep -1; with LOOP, script 44 then waits for the index
    to be 0 again (a script that waits on it in a loop)."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, table=(), wanted=2, dead=(), early=False,
                 finished=False, loop=False, **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.table, self.wanted, self.now, self.changed = [tuple(r) for r in table], wanted, 0, []
        self.dead, self.early, self.finished, self.loop = set(dead), early, finished, loop

    def read(self):
        LevelWorld.read(self)
        for k, (vol, a, b) in enumerate(self.table):
            if a == self.now and vol not in self.dead and self.inside_box(vol):
                self.now = b
                self.changed.append((k, round(self.t, 1)))
                break

    def threads(self):
        got = LevelWorld.threads(self)
        wait = ("call", 13, None, [("call", 510, None, []), ("value", 5, self.wanted)])
        if self.now < self.wanted:
            if self.early:
                got.append((0x002c0004, 44, 13, wait, 0, [13, 21, 0]))
            if not self.waits:
                got.insert(0, (0x00280000, 40, 13, wait, 0, [13, 21, 0]))
        else:
            if self.finished:
                got.insert(0, (0x00280000, 40, None, None, -1, []))
            if self.loop:
                back = ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)])
                got.append((0x002c0004, 44, 13, back, 0, [13, 21, 0]))
        return got


@check
def level_structure():
    """--answer-level where the level changes its structure:
    once script 40's volume wait has passed it waits on the level's
    structure index at 2 or more. The answer reads the index (0) and the
    level's table of structure changes, takes the row of structure 0 that
    leads toward 2 (not the nearer row that leads away, nor the rows of
    another structure), walks into its volume, sees the index change, then
    takes the row from 1 to 2; the wait ends, and the report gives the
    table and each change. A row whose volume changes nothing is left
    alone after STRUCTURE_INSIDE seconds and the next row tried. A script
    that waits on the index from the level's start does not keep the
    answer from the volume waits. Without a table the answer goes on as
    before."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             20: ((9.0, 6.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),      # 0 -> 1
             21: ((7.0, 8.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),      # 1 -> 0 (back)
             22: ((14.0, 9.0, 0.8), 20.0, (1.5, 1.5, 2.0), 0xffff),    # 1 -> 2
             23: ((1.0, 5.5, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}      # 0 -> 5 (away), the nearest
    table = ((23, 0, 5), (20, 0, 1), (21, 1, 0), (22, 1, 2))
    assert run.structure_wanted(("call", 13, None, [("call", 510, None, []), ("value", 5, 2)])) == 2 and \
        run.structure_wanted(("call", 2, None, [("call", 13, None, [("value", 5, 3), ("call", 510, None, [])])])) \
        == 3 and run.structure_wanted(("call", 34, None, [("value", 5, 9), ("call", 500, None, [])])) is None
    assert run.structure_specs() == ["g_scenario_loaded_structure:u16", "g_scenario->0x130:i32", "g_game_allegiance_globals->0xc6:u16"] and \
        run.STRUCTURE_ROWS % (run.STRUCTURE_ROW * 3 + 4) == "g_scenario->0x134->0x2e:u16"
    assert not run.watch_specs(run.structure_specs() + [run.STRUCTURE_ROWS % 0x2e])[1]
    w, a = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=table)
    lv = a.level
    s = lv.summary()
    assert [p[0] for p in w.passed] == [9] and [c[0] for c in w.changed] == [1, 3] and w.now == 2, (
        w.passed, w.changed, w.now, [r["what"] for r in lv.rows][-8:])
    hops = [(h["script"], h["index"], h.get("structure")) for h in lv.hops]
    assert hops == [(40, 9, None), (40, 20, [1, 0, 1]), (40, 22, [3, 1, 2])], hops
    ch = s["structure changes"]
    assert len(ch) == 2 and [c["became"] for c in ch] == [1, 2] and all(c["done at"] is not None for c in ch) and \
        ch[0]["wanted"] == 2, ch
    tb = s["structure tables"]
    assert tb and tb[0]["now"] == 0 and tb[0]["rows"] == 4 and tb[0]["table"][1] == [20, 0, 1] and \
        tb[0]["waiting"] == [40], tb
    text = "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert "The level's structure index read 0 at" in text and "its table of structure changes: 4 rows" in text and \
        "A structure change gone for from" in text and "row 3, from 1 to 2 in volume 22; done at" in text and \
        "Script 40's structure change in volume 20" in text, text
    assert any("the level's structure index went from 0 to 1: the change is done" in r["what"] for r in lv.rows)
    done = [c["done at"] for c in ch]
    # a row whose volume changes nothing: left alone, the other row of the
    # structure next (it leads away, and is taken all the same)
    w2, a2 = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=table, dead=(20,))
    s2 = a2.level.summary()
    assert [c[0] for c in w2.changed] == [0] and w2.now == 5 and [40, 20] in s2["left alone"] and \
        s2["structure changes"][0]["left"] is not None and s2["structure changes"][1]["became"] == 5, (
            w2.changed, s2["structure changes"], s2["left alone"])
    assert any("the structure index still 0: this row is left alone" in r["what"] for r in a2.level.rows)
    # a script that waits on the index from the level's start: the volume
    # wait first, then the changes
    w3, a3 = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=table, early=True)
    hops3 = [(h["script"], h["index"]) for h in a3.level.hops]
    assert hops3[0] == (40, 9) and [c[0] for c in w3.changed] == [1, 3] and w3.now == 2, (hops3, w3.changed)
    # no table (the index not read): no stand and nothing gone for
    w4, a4 = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=())
    assert [p[0] for p in w4.passed] == [9] and not w4.changed and not a4.level.summary()["structure changes"]
    # After the change script 40's thread stays, finished, and
    # another script waits for the index to be 0 again: no stand for the
    # finished thread, and the row back (volume 21, 2 to 0) not gone for
    back = {9: boxes[9], 20: boxes[20], 21: ((5.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
    w5, a5 = level_world_run(limit=500.0, boxes=back, waits=(9,), kind=StructureWorld,
                             table=((20, 0, 2), (21, 2, 0)), finished=True, loop=True)
    what5 = [r["what"] for r in a5.level.rows]
    assert [c[0] for c in w5.changed] == [0] and w5.now == 2, (w5.changed, w5.now, what5[-8:])
    assert any("no stand: script 40's thread has finished" in x for x in what5) and \
        not any(x.startswith("script 40 goes on") for x in what5), what5[-12:]
    assert any("row 1 (volume 21, 2 to 0) leads back to a structure the answer's own change left" in x
               for x in what5), what5[-12:]
    assert [(h["script"], h["index"]) for h in a5.level.hops] == [(40, 9), (40, 20)], a5.level.hops
    return "volume 9, then the rows from 0 to 1 and from 1 to 2 (done at %s s); a dead row left alone; an early " \
        "wait; no table; a finished thread and a row back left alone" % " and ".join("%.0f" % d for d in done)


class WaveWorld(StructureWorld):
    """StructureWorld with a script (46) that begins once the structure is
    WANTED: it waits for volume WAVE, then for the structure
    index to be 0 again (its waves over, the way back let open). The game
    time runs 30 ticks a second. For the first BEFORE seconds the level
    before is still read: its script 76 waits for volume WAVE, by its own
    later clock; script 76 of this level sleeps from then on."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, wave=9, before=0.0, **world):
        StructureWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.wave, self.wave_since, self.wave_at, self.before = wave, None, None, before

    def game_time(self):
        return int(self.t * 30) + (90000 if self.t < self.before else 0)

    def read(self):
        StructureWorld.read(self)
        if self.now == self.wanted and self.wave_at is None:
            self.wave_since = (self.wave_since or self.t) if self.inside_box(self.wave) else None
            if self.wave_since is not None and self.t - self.wave_since >= 2.0:
                self.wave_at = self.t

    def threads(self):
        if self.t < self.before:
            return [(0x004c0009, 76, 34, ("call", 34, None, [("value", 5, self.wave), ("call", 500, None, [])]), 0,
                     [34, 21, 0])]
        got = StructureWorld.threads(self)
        if self.before:
            got.append((0x004c0001, 76, None, None, -2, []))
        if self.now == self.wanted:
            got.append((0x002e0006, 46, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)]), 0, [13, 21, 0])
                       if self.wave_at else
                       (0x002e0006, 46, 34, ("call", 34, None, [("value", 5, self.wave), ("call", 500, None, [])]), 0,
                        [34, 21, 0]))
        return got


class OutWorld(StandWorld):
    """StandWorld whose script 40 may wait until the player and a group are
    both OUT of a volume (a step ("out", volume) in WAITS: the
    script 341): each test of the box under a not (function 25), an "and"
    (function 5) over the two. The group comes out of the box only while
    the player is out of it and within REACH of the door at DOOR, SECONDS
    in all (a door that opens for a unit beside it; REACH None: it comes
    out by itself). INSIDE counts the reads the player was in the box
    during that wait."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, door=(5.0, 0.0), reach=1.2, **world):
        StandWorld.__init__(self, start, boxes, waits, scene_end=scene_end, also=also, **world)
        self.door, self.reach, self.out_s, self.inside = door, reach, 0.0, 0

    def out_of(self):
        return self.waits[0][1] if self.waits and isinstance(self.waits[0], tuple) else None

    def read(self):
        k = self.out_of()
        if k is None:
            StandWorld.read(self)
            return
        VolumeWorld.read(self)
        if self.inside_box(k):
            self.inside += 1
        elif self.reach is None or run.flat(self.unit(), self.door) <= self.reach:
            self.out_s += self.FRAME
        if self.out_s >= self.seconds and self.t >= self.scene_end + 10.0 and not self.inside_box(k):
            self.passed.append((self.waits.pop(0), round(self.t, 1)))

    def threads(self):
        k = self.out_of()
        if k is None:
            return StandWorld.threads(self)
        test = lambda who: ("call", 25, None, [("call", 33, None, [("value", 5, k), who])])
        return [(0x00280000, 40, 5, ("call", 5, None, [
            test(("call", 500, None, [])), test(("call", 28, None, []))]), 0, [5, 21, 0])]


@check
def level_out():
    """A wait that asks the player to be OUT of a volume (every
    test of it under a not). The answer walks the way file's way, which
    ends beside the box, to its end and stands there until the group has
    come out too, never in the box; a way whose wait passes while it is
    walked is walked on to its end; with no way it stands no nearer than
    LEVEL_OUT_NEAR; a unit that begins in the box walks out of it. The
    row of the structure table that leads back to a structure the answer
    left is gone for once the scripts first seen at a volume's wait since
    then wait on the index themselves. A unit that falls off a way's
    heights goes on from the way's nearest place at its height."""
    def tst(v, f=33):
        return ("call", f, None, [("value", 5, v), ("call", 500, None, [])])

    def call(f, *args):
        return ("call", f, None, list(args))
    n = run.LEVEL_NOT
    assert run.volumes_out(call(5, call(n, tst(45)), call(n, tst(45, 34)))) == [45] and \
        run.volumes_out(call(5, call(n, tst(45)), tst(45, 34))) == [] and run.volumes_out(tst(9)) == [] and \
        run.volumes_out(call(n, call(n, tst(9)))) == [] and run.volumes_out(call(n, call(6, tst(9), tst(8)))) == [8, 9] \
        and run.volumes_out(None) == []
    boxes = {25: ((6.5, 1.5, 0.8), 0.0, (2.0, 1.6, 2.0), 0xffff), 15: ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}}
    out = ("out", 25)
    w, a = level_world_run(limit=300.0, boxes=boxes, waits=(out, 15), kind=OutWorld, ways=way, seconds=20.0)
    s = a.level.summary()
    n1 = s["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [out, 15] and w.inside == 0 and n1["ended"] == "walked to its end", (
        w.passed, w.inside, n1, [r["what"] for r in a.level.rows][-10:])
    text = "\n".join(run.level_text(dict(s, rows=a.level.rows)))
    assert "the player is to be out of it" in text and "standing out of volume 25" in text, text
    # the wait passes while the way is walked: the way is walked to its end
    # all the same, and what comes next (a machine that moves only for a
    # unit at the way's end) happens
    class NextWorld(OutWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                if run.flat(self.unit(), (5.0, 0.0)) <= 0.6:
                    self.left_s = (self.seconds if self.left_s is None else self.left_s) - self.FRAME
                    if self.left_s <= 0:
                        self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            OutWorld.read(self)
    w2, a2 = level_world_run(limit=300.0, boxes=boxes, waits=(out, "machine", 15), kind=NextWorld, ways=way,
                             seconds=8.0, reach=None)
    n2 = a2.level.summary()["way file"]["walked"][0]
    assert [p[0] for p in w2.passed] == [out, "machine", 15] and n2["ended"] == "walked to its end" and \
        n2["to"] > w2.passed[0][1], (w2.passed, n2, [r["what"] for r in a2.level.rows][-10:])
    # no way: no nearer the box than LEVEL_OUT_NEAR (a push's step less)
    w3, a3 = level_world_run(limit=300.0, boxes=boxes, waits=(out, 15), kind=OutWorld, seconds=60.0, reach=None)
    assert [p[0] for p in w3.passed] == [out, 15] and w3.inside == 0 and a3.level.out_since is None or \
        w3.passed, w3.passed
    st3 = [r["what"] for r in a3.level.rows if "standing out of volume 25" in r["what"]]
    assert len(st3) == 1 and [p[0] for p in w3.passed] == [out, 15] and w3.inside == 0, (st3, w3.passed, w3.inside)
    # a unit in the box walks out of it
    w4, a4 = level_world_run(limit=300.0, boxes=boxes, waits=(out, 15), kind=OutWorld, seconds=20.0, reach=None,
                             start=[6.9, 1.6, 1.6])
    assert [p[0] for p in w4.passed] == [out, 15] and w4.inside > 0 and \
        any("out of volume 25 (" in r["what"] for r in a4.level.rows), (w4.passed, w4.inside)
    # the row back: left alone while the new script waits for its volume,
    # gone for once it waits on the index
    b5 = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 20: ((6.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),
          21: ((3.0, 7.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff), 28: ((9.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    w5, a5 = level_world_run(limit=600.0, boxes=b5, waits=(9,), kind=WaveWorld, wave=28,
                             table=((20, 0, 2), (21, 2, 0)), finished=True)
    assert [c[0] for c in w5.changed][:2] == [0, 1] and w5.wave_at is not None and \
        w5.wave_at < w5.changed[1][1], (w5.changed, w5.wave_at, [r["what"] for r in a5.level.rows][-12:])
    assert any("leads back to a structure" in r["what"] and r["run second"] < w5.wave_at + 5.0
               for r in a5.level.rows) or w5.wave_at, a5.level.rows
    # a script of the level before, read at a volume's wait as that level
    # ended, does not keep the row back shut
    w6, a6 = level_world_run(limit=600.0, boxes=b5, waits=(9,), kind=WaveWorld, wave=28, before=12.0,
                             table=((20, 0, 2), (21, 2, 0)), finished=True)
    assert any(x["script"] == 76 for x in a6.level.waits) and [c[0] for c in w6.changed][:2] == [0, 1], (
        w6.changed, a6.level.volume_seen, [r["what"] for r in a6.level.rows][-12:])
    # off the side of a way that climbs: again from the place behind at the unit's height
    lv = a5.level
    places = [[0.0, 0.0, 1.0], [1.0, 0.0, 1.0], [2.0, 0.0, 1.5], [3.0, 0.0, 2.0], [4.0, 0.0, 2.5]]
    pushes = []
    lv._push = lambda *args, **kw: pushes.append(kw.get("kept"))
    lv.kept = {"volume": 25, "places": places, "runs": [False] * len(places), "at": 4, "fails": 0, "backs": 0,
               "note": {"reached": 4, "backs": 0, "pushes": 0, "places": 5}}
    here = {"unit centre": [2.4, -0.9, 1.0], "point": [2.4, -0.9, 1.6], "direction": [1.0, 0.0, 0.0]}
    assert lv.follow_way(None, None, 0.0, 500.0, here) and lv.kept["at"] == 1 and lv.kept["note"]["falls"] == 1 and \
        pushes and pushes[0][1] == 1, (lv.kept, pushes)
    # with a place ahead at that height too, but further than 2.0 and than the one behind (beyond a wall):
    # still the one behind; a near one ahead is gone on from
    for far, at in (([4.9, 1.0, 1.0], 1), ([3.4, -0.9, 1.0], 5)):
        lv.kept = {"volume": 25, "places": places + [far], "runs": [False] * 6, "at": 4, "fails": 0, "backs": 0,
                   "note": {"reached": 4, "backs": 0, "pushes": 0, "places": 6}}
        assert lv.follow_way(None, None, 0.0, 500.0, here) and lv.kept["at"] == at, (far, lv.kept)
    # a run from a kept save has seen no change of its own: the
    # row is one back until the script of the waves is done, unless the unit
    # is by the places of the way file's way to its volume
    lv = a6.level
    lv.resumed, lv.structures_left, lv.go_on = True, {}, set()
    lv.structure_now, lv.structure_rows = lambda: 2, lambda: [{"row": 1, "volume": 21, "from": 2, "to": 0}]
    lv.ways, lv.ways_off, lv.frame = {"level": None, "file": "stand-in", "ways": {
        21: [[3.0, 5.0, 0.0], [3.0, 7.0, 0.0]]}}, None, ((0.0, 0.0, 0.0), 0.0)
    lv.volume_scripts, lv.volume_seen = {344: 10.0}, {344: 10.0}
    asked = [(0x00830000, 387, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)]), 0, [13, 21, 0])]
    got = []
    for state, place in (("other", [30.0, 0.0, 0.5]), ("other", [3.2, 5.1, 0.5]), ("structure", [30.0, 0.0, 0.5])):
        lv.waiting_now, lv.unit_at = {344: state}, place
        got.append([x[1] for x in lv.structure_waits(asked, 900.0)])
    # and a wait that the index answers already asks for no row
    lv.structure_now, lv.structure_rows = lambda: 0, lambda: [{"row": 2, "volume": 4, "from": 0, "to": 3}]
    lv.structures_left = {2: 10.0}
    got.append(lv.structure_waits(asked, 901.0))
    more = [(0x00830000, 387, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 3)]), 0, [13, 21, 0])]
    got.append([x[1] for x in lv.structure_waits(more, 902.0)])
    assert got == [[], [21], [21], [], [4]], got
    return "out of volume 25 by its way, the wait passed at %.0f s; passed while walked (%.0f s) and walked to the end " \
        "(%.0f s); no way: stood off; from inside, walked out in %d reads; the row back at %.0f s, after the waves' " \
        "wait at %.0f s; a fall joined again" % (w.passed[0][1], w2.passed[0][1], n2["to"], w4.inside,
                                                  w5.changed[1][1], w5.wave_at)


@check
def level_way():
    """--level-way: a way kept from earlier runs as places in
    the player's start frame. The reader takes each kind of line and
    refuses any other by its number; a place goes to the world and back,
    x forward and y left of the start's facing; against the stand-in
    level of level_stair() a way round the platform, to the stair's foot
    and up both flights is joined at its first place and walked to the
    box in a fraction of the search's time, from a start line as from the
    run's own first settled read, and with the frame turned; a way whose
    places lie over each other on two floors is told apart by height; a
    way through a wall is left after its steps back and the search goes
    on to the box; a way no place of which is near is not joined; a hold
    keeps the walk until the level's script globals read as asked, and
    ends at its most, and keeps every other wait from being gone for; a
    way led to by another of the file's ways is joined through it; a
    stand place is walked to once its volume's wait has passed (a
    machine that moves only while the unit stands there); a file for
    another level is not used; avoided places are none of the search's
    cells; and the kept file of the
    folder reads, with a way each for thirteen volumes whose places follow
    each other closely, the way to volume 0 led to by those before it. The stand-in level rebuilt from the runs' reads
    (strip_level(): the stair shut toward the platform, its foot reached
    only from the room beyond a wall) is walked by its way; what the
    search alone does on it is said in the note; and a finer search that
    gave up goes on from another side only when that is switched on."""
    import math
    import tempfile
    text = ("# a comment\nlevel 30\nstart 1.5 -2.0 1.0 90\nway 7  1 2 0  3 4 0.5\nway 7: 5 6 1\n"
            "hold 9  global 3 not 0  global 5 is 0  most 120\navoid 7  4.0 -1.0 1.5\nstand 9: 2.5 1.5 0\nrun 7\n")
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write(text)
        got = run.read_ways(path)
        assert got["level"] == 30 and got["start"] == (1.5, -2.0, 1.0, 90.0) and \
            got["ways"] == {7: [[1.0, 2.0, 0.0], [3.0, 4.0, 0.5], [5.0, 6.0, 1.0]]} and \
            got["holds"] == {9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": 120.0}} and \
            got["avoid"] == {7: [(4.0, -1.0, 1.5)]} and got["stands"] == {9: [2.5, 1.5, 0.0]} and \
            got["runs"] == {7} and \
            got["file"] == "way.txt", got
        for bad in ("way 7 1 2\n", "hold 9 global 3 above 0\n", "walk 7 1 2 3\n", "level\n", "hold 9 most 5 6 7 8\n"):
            with open(path, "w") as f:
                f.write("level 30\n" + bad)
            try:
                run.read_ways(path)
            except ValueError as e:
                assert "line 2 of way.txt" in str(e), e
            else:
                raise AssertionError("read: %r" % bad)
    # the frame: x forward, y left; a start turned 90 degrees faces the world's +y
    frame = ([1.5, -2.0, 1.0], math.radians(90.0))
    there = run.frame_to_world(frame, [2.0, 1.0, 0.5])
    assert all(abs(a - b) < 1e-9 for a, b in zip(there, [0.5, 0.0, 1.5])), there
    assert all(abs(a - b) < 1e-9 for a, b in zip(run.world_to_frame(frame, there), [2.0, 1.0, 0.5]))
    assert run.script_global_spec(37) == "g_hs_global_values->0x44->0x2214:i32" and \
        not run.watch_specs([run.script_global_spec(37)])[1]
    # the stand-in stair level: round the platform's east end, under the
    # deck to the lower flight's foot, up it to the landing, across, and up
    # the upper flight (heights above the floor; the unit's centre at the
    # start is 1.0 above it)
    lvl = stair_level()
    sx, sy = lvl["start"][0], lvl["start"][1]
    world = [(1.0, -4.8, 0.0), (3.6, -4.8, 0.0), (3.6, 0.75, 0.0), (0.7, 0.75, 0.0), (-0.7, 0.75, 0.65), (-1.6, 0.75, 1.1),
             (-2.2, 0.8, 1.0), (-2.2, 1.9, 1.0), (-0.9, 1.9, 1.5), (0.4, 1.9, 2.0)]
    places = [[x - sx, y - sy, z] for x, y, z in world]

    def ways(**more):
        got = {"level": None, "start": None, "file": "stand-in", "ways": {7: [list(q) for q in places]},
               "holds": {}, "avoid": {}}
        got.update(more)
        return got
    w0, a0 = level_world_run(limit=1500.0, waits=(7,), kind=StairWorld, **lvl)
    w1, a1 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld, ways=ways(), **lvl)
    s1 = a1.level.summary()["way file"]
    n1 = s1["walked"][0]
    assert w1.passed and w1.passed[0][0] == 7 and w1.top >= 1.9, (w1.passed, w1.top, [r["what"] for r in
                                                                                    a1.level.rows][-12:])
    assert s1["frame from"] == "the run's first settled read" and n1["joined"] == 1 and \
        n1["reached"] >= len(places) - 1 and n1["backs"] == 0 and not a1.level.searches, (s1, a1.level.searches)
    assert not w0.passed or w1.passed[0][1] < 0.5 * w0.passed[0][1], (w0.passed, w1.passed)
    text = "\n".join(run.level_text(dict(a1.level.summary(), rows=a1.level.rows)))
    assert "The way file stand-in" in text and "ways to volume 7 (10 places)" in text and \
        "The way to volume 7 from" in text and "joined at place 1" in text, text
    assert any("the way file's way to volume 7: 10 places, joined at place 1" in r["what"] for r in a1.level.rows)
    # the stand-in rebuilt from the runs' reads (strip_level): the stair shut toward the
    # platform, its foot reached from the far room by the strip under the landing; the way
    # walks it, each place reached, no push failed
    real = strip_level()
    walked = real.pop("way")
    rx, ry = real["start"][0], real["start"][1]
    real_ways = ways()
    real_ways["ways"] = {7: [[x - rx, y - ry, z] for x, y, z in walked]}
    wr, ar = level_world_run(limit=600.0, waits=(7,), kind=StairWorld, ways=real_ways, **real)
    nr = ar.level.summary()["way file"]["walked"][0]
    assert wr.passed and abs(wr.top - 2.0) < 0.01 and nr["joined"] == 1 and nr["failed"] == 0 and \
        nr["reached"] >= len(walked) - 1 and not ar.level.searches, (wr.passed, wr.top, nr)
    # the search alone on it does what earlier runs did on the level: its finer search
    # stays on the near side, never above the platform (no claim made here that it fails:
    # the note says what it did)
    keep = (run.LEVEL_SEARCH_MOST, run.LEVEL_FINE_AGAIN)
    try:
        run.LEVEL_SEARCH_MOST = 2500.0
        ws, as_ = level_world_run(limit=1500.0, waits=(7,), kind=StairWorld, cell=2.0, **real)
        qs = as_.level.summary()["searches"][0]
        alone = "passed at %.0f s" % ws.passed[0][1] if ws.passed else \
            "not passed in 1,500 s (%d steps, %d finer ones, the unit %.2f up at the most)" % (
                qs["steps"], qs.get("fine", {}).get("steps", 0), ws.top)
        assert qs.get("fine") and qs["fine"]["steps"] > 0, qs
        # a finer search that gave up goes on from another side when that is asked (off by default)
        assert run.LEVEL_FINE_AGAIN == 0 and not any("the finer search goes on from here" in r["what"]
                                                     for r in as_.level.rows)
        run.LEVEL_FINE_AGAIN = 3
        wg, ag = level_world_run(limit=1700.0, waits=(7,), kind=StairWorld, cell=2.0, **real)
        fg = ag.level.summary()["searches"][0]["fine"]
        assert fg.get("again") == 1 and fg["again at"] and any(
            "the finer search goes on from here (1 of 3 times)" in r["what"] for r in ag.level.rows), fg
    finally:
        run.LEVEL_SEARCH_MOST, run.LEVEL_FINE_AGAIN = keep
    # a start line: the same places, the frame the file's; and the frame
    # turned a quarter (the places turned back with it)
    w2, a2 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld,
                             ways=ways(start=(sx, sy, lvl["start"][2] - 0.6, 0.0)), **lvl)
    s2 = a2.level.summary()["way file"]
    assert w2.passed and s2["frame from"] == "the way file's start line" and \
        s2["first read"] == [0.0, 0.0, 0.0, 0.0], (w2.passed, s2)
    turned = ways(start=(sx, sy, lvl["start"][2] - 0.6, 90.0))
    turned["ways"][7] = [[q[1], -q[0], q[2]] for q in places]
    w3, a3 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld, ways=turned, **lvl)
    s3 = a3.level.summary()["way file"]
    assert w3.passed and abs(w3.passed[0][1] - w2.passed[0][1]) < 30.0 and abs(s3["first read"][3] + 90.0) < 0.1, (
        w3.passed, w2.passed, s3)
    # joined on the way: a start beside the lower flight's foot joins there, not at the place
    # over it on the upper floor (same flat place, another height)
    over = ways()
    over["ways"][7] = [list(q) for q in places] + [[0.7 - sx, 0.75 - sy, 2.0]]
    lvl4 = dict(lvl, start=[1.2, 0.75, lvl["start"][2]])
    over["start"] = (sx, sy, lvl["start"][2] - 0.6, 0.0)
    w4, a4 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld, ways=over, **lvl4)
    n4 = a4.level.summary()["way file"]["walked"][0]
    assert w4.passed and n4["joined"] in (4, 5), (w4.passed, n4)
    # a way through a wall: steps back, then the way is left and the search finds the box
    boxes = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    walls = (((4.0, -6.0), (4.0, 3.0)),)
    blocked = ways()
    blocked["ways"] = {9: [[2.0, 0.0, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0]]}
    w5, a5 = level_world_run(limit=900.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, ways=blocked)
    n5 = a5.level.summary()["way file"]["walked"][0]
    assert w5.passed and n5["backs"] >= 1 and "gained nothing on place 3" in n5["ended"] and a5.level.searches, (
        w5.passed, n5, [r["what"] for r in a5.level.rows][-10:])
    # a place whose height the unit never has (the run that walked the
    # way read it in mid fall): the unit comes under it, and goes on at
    # the next place ahead whose height fits, with no step back
    drop = ways()
    drop["ways"] = {9: [[1.0, 0.0, 0.0], [2.0, 0.5, 1.5], [2.6, 1.2, 0.0], [3.0, 2.0, 0.0]]}
    wd, ad = level_world_run(limit=300.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             ways=drop)
    nd = ad.level.summary()["way file"]["walked"][0]
    assert wd.passed and nd["backs"] == 0 and nd.get("rejoined") == 1 and not ad.level.searches, (wd.passed, nd)
    assert "on at place 3" in "\n".join(r["what"] for r in ad.level.rows)
    # the wall is a door that opens later: the wait left alone after the way
    # and the search failed is gone for again, nothing else being left
    #, and passes
    class LaterWorld(WallWorld):
        def read(self):
            if self.t >= 330.0:
                self.walls = []
            WallWorld.read(self)
    keep = run.LEVEL_SEARCH_MOST
    run.LEVEL_SEARCH_MOST = 60.0
    try:
        wl, al = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=LaterWorld,
                                 walls=(((4.0, -30.0), (4.0, 30.0)),), ways=blocked)
    finally:
        run.LEVEL_SEARCH_MOST = keep
    again = [r["what"] for r in al.level.rows if "gone for again" in r["what"]]
    assert wl.passed and wl.passed[0][1] > 330.0 and 1 <= len(again) <= run.WAY_AGAIN, (
        wl.passed, again, [r["what"] for r in al.level.rows][-8:])
    # a low sill across the way that only a jump passes (a push
    # that gained nothing is followed by one with a jump)
    class SillWorld(WallWorld):
        def __init__(self, *args, **kw):
            self.jump_lines, self.up, self.crossed = set(), 0, None
            WallWorld.__init__(self, *args, **kw)
            self.sill = self.walls

        def play(self, now, steps):
            self.jump_lines.update(s[0] for s in steps if s[1] == "press" and s[2][0] == "a-button")
            return WallWorld.play(self, now, steps)

        def read(self):
            self.up = 4 if self.held and self.held_line in self.jump_lines else max(0, self.up - 1)
            self.walls = [] if self.up else self.sill
            WallWorld.read(self)
            if self.crossed is None and self.unit()[0] > 4.1:
                self.crossed = self.t
    # (the place before the sill 0.15 from its foot, as the real one's: each
    # try from it creeps to the foot)
    over_sill = ways()
    over_sill["ways"] = {9: [[2.0, 0.0, 0.0], [3.85, 0.0, 0.0], [6.5, 0.0, 0.0]]}
    wj, aj = level_world_run(limit=300.0, boxes=boxes, waits=(9,), kind=SillWorld, walls=(((4.0, -9.0), (4.0, 9.0)),),
                             ways=over_sill)
    nj = aj.level.summary()["way file"]["walked"][0]
    assert wj.passed and wj.crossed and nj.get("jumps", 0) >= 1 and nj["backs"] <= 1 and not aj.level.searches, (
        wj.passed, wj.crossed, nj, [r["what"] for r in aj.level.rows][-10:])
    assert "jump" in "\n".join(run.level_text(dict(aj.level.summary(), rows=aj.level.rows)))

    # a place marked as jumped to: every push at it is a crouched jump, the first one over the sill, and
    # none is made at the places before and after it
    class CrouchWorld(SillWorld):
        def play(self, now, steps):
            pressed.append([s[2][0] for s in steps if s[1] == "press"])
            assert ["left", "0", "0"] == steps[-1][2] or not pressed[-1], steps
            return SillWorld.play(self, now, steps)
    pressed, over_sill = [], dict(over_sill, jumps={9: [[6.5, 0.0, 0.0]]})
    wk, ak = level_world_run(limit=300.0, boxes=boxes, waits=(9,), kind=CrouchWorld,
                             walls=(((4.0, -9.0), (4.0, 9.0)),), ways=over_sill)
    nk = ak.level.summary()["way file"]["walked"][0]
    jumped = [q for q in pressed if q]
    assert wk.passed and wk.crossed and nk["backs"] == 0 and 1 <= len(jumped) <= 5 and \
        all(q == ["a-button", "left-thumb"] for q in jumped) and nk["jumps"] == len(jumped) and \
        wk.crossed <= wj.crossed + 12.0, (wk.passed, wk.crossed, wj.crossed, nk, pressed)
    assert any("with a crouched jump" in r["what"] for r in ak.level.rows)
    # no place near: not joined, answered as before
    far = ways()
    far["ways"] = {9: [[40.0, 40.0, 0.0], [41.0, 40.0, 0.0]]}
    w6, a6 = level_world_run(limit=300.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             ways=far)
    n6 = a6.level.summary()["way file"]["walked"][0]
    assert w6.passed and n6["joined"] is None and "no place of it within" in n6["ended"], (w6.passed, n6)
    # a way no place of which is near, led to by another of the file's
    # ways (its last place by this one's first): joined at that one's
    # place and walked through both (a unit set back to an earlier place)
    link = ways()
    link["ways"] = {9: [[7.0, 0.0, 0.0], [8.0, 0.0, 0.0], [9.0, 0.0, 0.0]],
                    77: [[1.0, 0.0, 0.0], [3.0, 0.0, 0.0], [5.0, 0.0, 0.0], [6.5, 0.0, 0.0]],
                    78: [[20.0, 0.0, 0.0], [21.0, 0.0, 0.0]]}
    far_box = {9: ((9.0, 0.0, 0.8), 0.0, (0.6, 0.6, 2.0), 0xffff)}
    w6b, a6b = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n6b = a6b.level.summary()["way file"]["walked"][0]
    assert w6b.passed and n6b["joined"] == 1 and n6b["places"] == 7 and n6b["with the ways to"] == [77] and \
        n6b["reached"] >= 5 and not a6b.level.searches, (w6b.passed, n6b)
    text6b = "\n".join(run.level_text(dict(a6b.level.summary(), rows=a6b.level.rows)))
    assert "The way to volume 9 (after the file's way to 77) from" in text6b, text6b
    del link["ways"][77]
    w6c, a6c = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n6c = a6c.level.summary()["way file"]["walked"][0]
    assert w6c.passed and n6c["joined"] is None and "with the ways to" not in n6c, (w6c.passed, n6c)
    # another level's file
    w7, a7 = level_world_run(limit=300.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             ways=dict(far, level=99))
    s7 = a7.level.summary()["way file"]
    assert w7.passed and not s7["walked"] and "this one has 30" in s7["not used"], s7
    # a hold: the walk to volume 9 begins only once global 3 is set and global 5 reads 0
    class HeldWorld(LevelWorld):
        script_globals = {3: lambda t: 1 if t >= 60.0 else 0, 5: lambda t: 0 if t >= 110.0 or t < 30.0 else 1}
    held = ways(holds={9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": 300.0}})
    held["ways"] = {}
    w8, a8 = level_world_run(limit=400.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             kind=HeldWorld, ways=held)
    h8 = a8.level.summary()["way file"]["held"]
    assert w8.passed and w8.passed[0][1] > 110.0 and len(h8) == 1 and 109.0 <= h8[0]["to"] <= 116.0 and \
        "read as asked (1, 0)" in h8[0]["why"] and a8.level.hops[0]["read at"] >= 109.0, (w8.passed, h8)
    text8 = "\n".join(run.level_text(dict(a8.level.summary(), rows=a8.level.rows)))
    assert "A hold on script 40's volume 9 (global 3 not 0 and global 5 is 0; 300 s at most)" in text8, text8
    # the hold with another script's wait nearer the unit all the while
    # (earlier runs: the second poll of the hold took that wait
    # and the held walk was never made): nothing is gone for until the
    # hold ends, and then the held wait first
    near_box = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), 0xffff)}
    w8b, a8b = level_world_run(limit=400.0, boxes=near_box, waits=(9,), kind=HeldWorld, ways=held, also=(42, 12))
    h8b = a8b.level.summary()["way file"]["held"]
    assert w8b.passed and w8b.passed[0][1] > 110.0 and len(h8b) == 1 and 109.0 <= h8b[0]["to"] <= 116.0 and \
        a8b.level.hops[0]["index"] == 9 and a8b.level.hops[0]["read at"] >= 109.0 and \
        [h["index"] for h in a8b.level.hops] == [9, 12] and a8b.level.hops[1]["read at"] > w8b.passed[0][1], (
            w8b.passed, h8b, a8b.level.hops[:2])
    held["holds"][9]["most"] = 50.0

    class NeverWorld(LevelWorld):
        script_globals = {3: 0, 5: 1}
    w9, a9 = level_world_run(limit=400.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             kind=NeverWorld, ways=held)
    h9 = a9.level.summary()["way file"]["held"]
    assert w9.passed and len(h9) == 1 and "held 5" in h9[0]["why"] and 68.0 <= h9[0]["to"] <= 78.0, (w9.passed, h9)
    # a stand place: after volume 9's wait the script waits for a machine
    # that moves only while the unit is within 0.5 of one place of the
    # box (the real level's device wait); the straight walk
    # ends elsewhere in the box, and the file's stand line leads there
    class PlaceWorld(StandWorld):
        spot = (3.6, 2.6)

        def __init__(self, start, boxes, waits, scene_end=20.0, also=None, **world):
            StandWorld.__init__(self, start, boxes, waits, scene_end=scene_end, also=also, **world)

        def read(self):
            if not self.waits or self.waits[0] != "machine":
                LevelWorld.read(self)
                return
            VolumeWorld.read(self)
            if self.left_s is None:
                self.left_s = self.seconds
            if run.flat(self.unit(), self.spot) <= 0.5:
                self.left_s -= self.FRAME
            if self.left_s <= 0:
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
                self.left_s = None
    spot_boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    stood = ways(stands={9: [3.6, 2.6, 0.0]})
    stood["ways"] = {}
    wa, aa = level_world_run(limit=300.0, boxes=spot_boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stood)
    na = aa.level.summary()["way file"]["stood"]
    assert [k for k, _ in wa.passed] == [9, "machine", 15] and len(na) == 1 and na[0]["volume"] == 9 and \
        na[0]["from"] > 0.5 and 1 <= na[0]["pushes"] <= run.WAY_STAND_PUSHES and \
        na[0]["ended"] == "the unit stands there" and na[0]["left"] <= run.WAY_AT, (wa.passed, na)
    texta = "\n".join(run.level_text(dict(aa.level.summary(), rows=aa.level.rows)))
    assert "The stand place after volume 9's wait, from" in texta and "stand places after 9;" in texta, texta
    del stood["stands"]
    wb, ab = level_world_run(limit=300.0, boxes=spot_boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stood)
    assert [k for k, _ in wb.passed] == [9] and not ab.level.summary()["way file"]["stood"], wb.passed
    # a stand place out of reach is not walked to
    stood["stands"] = {9: [30.0, 2.6, 0.0]}
    wc, ac = level_world_run(limit=120.0, boxes=spot_boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stood)
    nc = ac.level.summary()["way file"]["stood"]
    assert len(nc) == 1 and nc[0]["pushes"] == 0 and "out of reach" in nc[0]["ended"], nc
    # avoided places: none of the search's cells, and no plan through them
    box = volume_box([6.0, 0.0, 0.8], 0.0, [1.0, 1.0, 2.0])
    plain = run.WaySearch([0.0, 0.0, 1.0], box[0], box[1], box[2], [1.0, 1.0, 2.0], 1.0)
    round_ = run.WaySearch([0.0, 0.0, 1.0], box[0], box[1], box[2], [1.0, 1.0, 2.0], 1.0, avoid=[(3.0, 0.0, 1.2)])
    assert plain.within((3, 0)) and not round_.within((3, 0)) and not round_.within((3, 1)) and \
        round_.within((3, 2)) and round_.summary()["avoided"] == 1
    way_a, way_b = plain.plan((0, 0, 0)), round_.plan((0, 0, 0))
    assert way_a and way_b and (3, 0, 0) in way_a and not any(n[:2] in ((3, 0), (3, 1), (3, -1)) for n in way_b), (
        way_a, way_b)
    # the kept file
    kept = run.read_ways(os.path.join(HERE, run.LEVEL_WAY_FILE))
    assert kept["level"] == 52 and kept["start"] is not None and \
        sorted(kept["ways"]) == [0, 2, 4, 7, 8, 9, 10, 12, 13, 16, 17, 18, 19, 20, 21, 24, 26, 29, 31, 32, 34, 35, 39, 40,
                                 41, 42, 43, 45, 46] and \
        sorted(kept["holds"]) == [13] and \
        kept["afters"] == {16: {"tests": [(31, "not", 0)], "most": 600.0}} and \
        kept["onwards"] == {15: (45, 40.0), 2: (43, 0.0), 17: (41, 0.0), 43: (42, 0.0), 42: (17, 0.0), 41: (40, 0.0),
                             40: (39, 0.0), 39: (18, 0.0), 18: (24, 0.0), 24: (19, 0.0), 19: (20, 0.0),
                             20: (32, 0.0), 32: (34, 0.0), 34: (35, 0.0), 35: (4, 0.0),
                             4: (29, 0.0), 29: (21, 40.0), 23: (21, 0.0),
                             31: (26, 0.0)} and \
        all(q in kept["ways"][v] for v, places in kept["jumps"].items() for q in places) and \
        sorted(kept["jumps"]) == [24, 39] and [c["volume"] for c in kept["covers"]] == [
            21, 31, 31, 22, 22] and \
        all(len(c["box"]) in (4, 6) and all(len(q) == 3 for q in c["places"]) for c in kept["covers"]) and \
        [t[0] for t in kept["holds"][13]["tests"]] == [21, 19] and sorted(kept["avoid"]) == [0] and \
        sorted(kept["stands"]) == [28] and kept["runs"] == {
            2, 4, 16, 17, 18, 19, 20, 24, 26, 31, 32, 39, 40, 41, 42, 43}, kept
    longest = max(run.flat(a, b) for q in kept["ways"].values() for a, b in zip(q, q[1:]))
    assert longest <= 3.5 and all(len(q) >= 4 for q in kept["ways"].values()), longest
    # The way to volume 0 is led to by the ways to 10, 9, 8, 7,
    # 13 and 12, so a unit set back anywhere on them joins it
    assert run.LevelAnswer.linked_way(0, kept)[1] == [0, 10, 9, 8, 7, 13, 12], run.LevelAnswer.linked_way(0, kept)[1]
    # The lift past the last structure change is come to by the
    # gun's arm, which 31's way leads out on
    assert run.LevelAnswer.linked_way(26, kept)[1][:4] == [26, 31, 21, 29], run.LevelAnswer.linked_way(26, kept)[1]
    # Past the structure change 45, 16, 46 and 2 in turn, and
    # past the change back 43 and 42
    assert run.LevelAnswer.linked_way(42, kept)[1] == [42, 43, 2, 46, 16, 45, 0, 10, 9, 8, 7, 13, 12], \
        run.LevelAnswer.linked_way(42, kept)[1]
    # And on to 20, one after the other
    # (to 4, and in the structure after it to 29, 21 and 31)
    assert run.LevelAnswer.linked_way(31, kept)[1][:16] == [
        31, 21, 29, 4, 35, 34, 32, 20, 19, 24, 18, 39, 40, 41, 17, 42], run.LevelAnswer.linked_way(31, kept)[1]
    with open(os.path.join(HERE, run.LEVEL_WAY_FILE), encoding="ascii") as f:
        words = set(re.findall(r"[a-z_]+\.map|maps[\\/]", f.read().lower()))
    assert not words, words
    return "the stair by the way in %.0f s (the search alone: %s); the rebuilt stand-in by its way in %.0f s " \
        "(%d pushes; the search alone: %s); a start line, a turned frame, a join by " \
        "height, a walled way left for the search (%d steps back), a hold of %.0f s and one ended at its most, " \
        "a stand place walked to in %d push(es), avoided cells, and the kept file's %d places" % (
            w1.passed[0][1], "%.0f s" % w0.passed[0][1] if w0.passed else "not in 1,500 s", wr.passed[0][1],
            nr["pushes"], alone, n5["backs"],
            h8[0]["to"] - h8[0]["from"], na[0]["pushes"], sum(len(q) for q in kept["ways"].values()))


class LedgeWorld(WallWorld):
    """WallWorld with a landing HIGH above the floor from x EDGE on:
     its face stops the player, but for the push of a crouched jump
    that began within CLOSE of x FROM. A walk back over the edge falls."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, edge=3.1, frm=2.65, close=0.2, high=1.0, **world):
        self.edge, self.frm, self.close, self.high = edge, frm, close, high
        self.leaps, self.good, self.landed = [], set(), None
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=(((edge, -30.0), (edge, 30.0)),), **world)
        self.base = self.eye[2]

    def play(self, now, steps):
        names = [s[2][0] for s in steps if s[1] == "press"]
        if "a-button" in names:
            self.leaps.append(round(self.unit()[0], 2))
            if "left-thumb" in names and abs(self.unit()[0] - self.frm) <= self.close:
                self.good.update(s[0] for s in steps)
        return WallWorld.play(self, now, steps)

    def settle(self):
        keep, up = self.walls, self.eye[2] > self.base + 0.5
        if up or self.held and self.held_line in self.good:
            self.walls = []
        WallWorld.settle(self)
        self.walls = keep
        self.eye[2] = self.base + (self.high if self.eye[0] > self.edge else 0.0)
        if self.landed is None and self.eye[0] > self.edge:
            self.landed = self.t


@check
def level_leap():
    """The run-up of a jumped leg: a landing 1.0 up that only a
    crouched jump begun within 0.2 of one place reaches. The place before a
    `jump` line's is come to by short pushes until the unit is as far from
    the landing as it is, 0.15 less or 0.1 more, the jump is made
    from there, and one that was not up is made again from there and not
    from the landing's foot; the wait on the landing passes. With the
    run-up's place 0.45 too near, every jump fails: the tries are counted,
    and the way is left."""
    boxes = {9: ((7.0, 0.0, 1.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    got = {}
    for name, frm, close in (("right", 2.65, 0.2), ("narrow", 2.65, 0.08), ("wrong", 2.2, 0.2)):
        ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.65, 0.0, 0.0], [3.4, 0.0, 1.0], [7.0, 0.0, 1.0]]}, "holds": {},
                "avoid": {}, "level": None, "start": None, "file": "a way", "jumps": {9: [[3.4, 0.0, 1.0]]}, "runs": [9]}
        w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=LedgeWorld, ways=ways, frm=frm, close=close)
        got[name] = (w, a, a.level.summary()["way file"]["walked"][0])
    w, a, n = got["right"]
    assert w.passed and w.landed and w.landed < 60.0 and all(abs(x - 2.65) <= 0.2 for x in w.leaps) and \
        n["jumps"] == len(w.leaps) <= 3 and n["backs"] == 0, (w.passed, w.landed, w.leaps, n)
    w, a, n = got["narrow"]
    assert n["jumps"] >= 1 and all(abs(x - 2.65) <= 0.2 for x in w.leaps[:run.WAY_LEAPS]) and \
        (w.landed is not None or n.get("leaps again", 0) >= 3), (w.passed, w.landed, w.leaps, n)
    w, a, n = got["wrong"]
    rows = [r["what"] for r in a.level.rows]
    assert not w.passed and n.get("leaps again") == run.WAY_LEAPS and n["ended"] and \
        any("was not up" in r and "again from place 2" in r for r in rows), (w.leaps, n, rows[-6:])
    return "up at %.1f s from %s; %d tries again from a run-up too near" % (
        got["right"][0].landed, got["right"][0].leaps, n["leaps again"])


class GapWorld(WallWorld):
    """WallWorld with a gap in the floor from x 3.0 to 3.9: it
    is crossed only by a jump begun from 2.4 to 3.0 with at least 0.3 run
    before it in the same push, and not crouched; any other walk into it
    falls 3. The landing takes the stick's push away."""

    def __init__(self, *args, **world):
        WallWorld.__init__(self, *args, **world)
        self.base, self.hops, self.air, self.leaps, self.falls, self.landed = self.eye[2], {}, False, [], 0, None

    def play(self, now, steps):
        for s in steps:
            if s[1] == "press" and s[2][0] == "a-button":
                self.hops[s[0]] = (self.unit()[0], any(q[1] == "press" and q[2][0] == "left-thumb" for q in steps))
        return WallWorld.play(self, now, steps)

    def settle(self):
        WallWorld.settle(self)
        x = self.eye[0]
        if self.held and self.held_line in self.hops:
            frm, crouched = self.hops.pop(self.held_line)
            self.leaps.append((round(frm, 2), round(x, 2)))
            self.air = not crouched and 2.4 <= x <= 3.0 and x - frm >= 0.3
        if 3.0 < x < 3.9:
            if not self.air and self.eye[2] == self.base:
                self.falls += 1
            self.eye[2] = self.base if self.air else self.base - 3.0
        else:
            self.eye[2] = self.base
            if x >= 3.9 and self.landed is None:
                self.landed = self.t
                self.air, self.sticks["left"] = False, (0.0, 0.0)


class SlowGapWorld(GapWorld):
    """GapWorld in which a fall takes a while, and the unit stays over the
    gap in it: it is at the far side's height for some reads."""

    def settle(self):
        GapWorld.settle(self)
        if self.eye[2] < self.base or getattr(self, "down", 0.0):
            self.down = min(3.0, getattr(self, "down", 0.0) + (0.2 if self.sticks["left"] == (0.0, 0.0) else 0.0))
            self.eye[0], self.eye[2] = min(max(self.eye[0], 3.4), 3.8), self.base - self.down


@check
def level_leap_run():
    """A leap: a gap that only a plain jump with a run before it
    crosses. With the file's `leap` line the place before it is come to as
    before a crouched jump, the unit runs the line's distance, jumps and
    holds the stick to the landing; with a `jump` line in its place it falls
    each time. A way file's line is read with the distance and without."""
    boxes = {9: ((5.5, 0.0, 0.8), 0.0, (0.8, 1.0, 2.0), 0xffff)}
    base = {"ways": {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.3, 0.0, 0.0], [5.5, 0.0, 0.0]]}, "holds": {}, "avoid": {},
            "level": None, "start": None, "file": "a way", "runs": [9]}
    w, a = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
                           ways=dict(base, leaps={9: [([4.3, 0.0, 0.0], 0.6)]}))
    rows = [r["what"] for r in a.level.rows]
    assert w.passed and not w.falls and len(w.leaps) == 1 and any("a run of " in r and "and a jump" in r for r in rows), (
        w.passed, w.falls, w.leaps, [r for r in rows if "way" in r][-12:])
    # a landing short of its place: the rest is walked, not leapt, and nothing leads back over the gap
    far = {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.9, 0.0, 0.0], [5.5, 0.0, 0.0]]}
    s, e = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
                           ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.6)]}))
    n = e.level.summary()["way file"]["walked"][0]
    assert s.passed and not s.falls and len(s.leaps) == 1 and n["leaps landed"] == 1, (s.passed, s.falls, s.leaps, n)
    # a fall past the landing's height, short of it, is no landing (the rule left out: it is taken for one)
    keep, landed = run.WAY_LEAP_WAIT, []
    try:
        for wait in (keep, 0.0):
            run.WAY_LEAP_WAIT = wait
            _, f = level_world_run(limit=60.0, boxes=boxes, waits=(9,), kind=SlowGapWorld,
                                   ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.0)]}))
            landed.append(sum(n.get("leaps landed", 0) for n in f.level.summary()["way file"]["walked"]))
    finally:
        run.WAY_LEAP_WAIT = keep
    assert landed[0] == 0 and landed[1] >= 1, landed
    c, b = level_world_run(limit=60.0, boxes=boxes, waits=(9,), kind=GapWorld, ways=dict(base, jumps={9: [[4.3, 0.0, 0.0]]}))
    assert not c.passed and c.falls >= 1 and any("was not up" in r["what"] for r in b.level.rows), (c.passed, c.falls)
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nway 9  1 0 0  2.1 0 0  4.3 0 0  5.5 0 0\nleap 9  4.3 0 0  0.6\nleap 9: 5.5 0 0\n")
        got = run.read_ways(path)["leaps"]
    assert got == {9: [([4.3, 0.0, 0.0], 0.6), ([5.5, 0.0, 0.0], run.WAY_LEAP_RUN)]}, got
    return "over at %.1f s, jumped at %.2f after a run from %.2f; %d falls with a crouched jump from standing" % (
        w.landed, w.leaps[0][1], w.leaps[0][0], c.falls)


class ThingWorld(WallWorld):
    """WallWorld with a loose thing 0.88 high on the floor over x 3.0 to 4.0:
    the player's unit steps up onto it and down again."""
    high = 0.88

    def settle(self):
        if not hasattr(self, "ground"):
            self.ground = self.eye[2]
        WallWorld.settle(self)
        self.eye[2] = self.ground + (self.high if 3.0 <= self.eye[0] <= 4.0 else 0.0)


@check
def level_thing():
    """A loose thing on a place of the way: the unit stands
    0.88 over the place, on the thing, and is at it: the way goes on with no
    failed push, and the wait passes. With the old rule (0.6 up as well as
    down) the way is given up there."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    keep, got = run.WAY_OVER, []
    try:
        for over in (keep, run.WAY_HIGH):
            run.WAY_OVER = over
            ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.4, 0.0, 0.0], [3.5, 0.0, 0.0], [4.8, 0.0, 0.0], [7.0, 0.0, 0.0]]},
                    "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
            w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=ThingWorld, ways=ways)
            got.append((w, a.level.summary()["way file"]["walked"][0]))
    finally:
        run.WAY_OVER = keep
    (w, n), (w2, n2) = got
    assert w.passed and n["failed"] == 0 and n["backs"] == 0, (w.passed, n)
    assert n2["failed"] >= 3 or n2["backs"] > 0, n2
    return "over the thing and on, volume 9 at %.0f s with no failed push; by the old rule %d failed, %d steps back" % (
        w.passed[0][1], n2["failed"], n2["backs"])


class DoorWorld(WallWorld):
    """WallWorld whose wall at x 4 is a door: it opens once the
    player has been within REACH of its middle for LATE seconds in a row,
    and never without."""
    late, reach = 22.0, 1.2

    def __init__(self, *args, **kw):
        self.beside, self.opened = None, None
        WallWorld.__init__(self, *args, **kw)

    def read(self):
        near = run.flat(self.unit(), (4.0, 0.0)) <= self.reach
        self.beside = (self.t if self.beside is None else self.beside) if near else None
        if self.opened is None and self.beside is not None and self.t - self.beside >= self.late:
            self.opened, self.walls = self.t, []
        WallWorld.read(self)


@check
def level_door_wait():
    """A shut door across a way: it opens only for a unit that
    stays beside it 22 s. The unit stands there with no push that counts
    against the way, none of them a run way's longer one across the door, and
    walks on once it is open; without the rule three failed pushes take it a
    place back; a door that never opens is waited for
    DOOR_WAIT seconds, then the way is pushed at, stepped back on and left as
    before; and once something else opens it the way is walked again."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.2, 0.0, 0.0], [3.5, 0.0, 0.0], [4.1, 0.0, 0.0], [5.2, 0.0, 0.0],
                         [7.0, 0.0, 0.0]]}, "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way",
            "runs": [9]}
    keep, worlds = (run.LevelAnswer.read_doors, run.WAY_JUMP), []

    def read_doors(self, second):
        w = worlds[-1]
        u = w.unit()
        self.doors_near = {} if not rule else {5: {
            "index": 5, "second": second, "centre": [4.0, 0.0, u[2] + 0.3], "away": run.flat(u, (4.0, 0.0)),
            "radius": 1.5, "open": 0.0 if w.opened is None else 1.0, "state": "shut" if w.opened is None else "open",
            "flags": 0, "front": True, "others": 0}}
        self.door_states = {k: d["state"] for k, d in self.doors_near.items()}
        return self.doors_near

    def make(late):
        class World(DoorWorld):
            def __init__(self, *args, **kw):
                worlds.append(self)
                DoorWorld.__init__(self, *args, **kw)
        World.late = late
        return World
    def opens(at):
        class World(make(1e9)):
            def read(self):
                if self.opened is None and self.t >= at:
                    self.opened, self.walls = self.t, []
                DoorWorld.read(self)
        return World
    got = {}
    try:
        run.LevelAnswer.read_doors = read_doors
        for name, rule, late in (("waits", True, 22.0), ("never", True, 1e9), ("without", False, 22.0),
                                 ("later", True, None)):
            w, a = level_world_run(limit=140.0 if late else 260.0, boxes=boxes, waits=(9,), kind=make(late) if late else opens(190.0), ways=ways,
                                   walls=(((4.0, -30.0), (4.0, 30.0)),))
            got[name] = (w, a.level.summary()["way file"]["walked"][0], [q["what"] for q in a.level.rows])
            lv = a.level if name == "waits" else lv
        # and a stand for one script ends as the door of another's volume opens
        end = a.level
        for state, over in (("shut", False), ("open", True)):
            end.passed, end.left, end.stand_for, end.stand_doing = [(44, 23)], {(40, 9)}, [44, 300.0], None
            end.shut_out, end.door_states, end.kept = {9: 5}, {5: state}, None
            own = end.stand_by([(0x002c0000, 44, 15, ("call", 15, None, [("call", 259, None, []), ("value", 5, 0)]), 0,
                                 [15, 21, 0])], [(40, 9)], 310.0, None)
            assert (own == [(40, 9)] and end.stand_for is None and not end.left) if over else own is None, (state, own)
    finally:
        run.LevelAnswer.read_doors, run.WAY_JUMP = keep
    w, n, rows = got["waits"]
    assert w.passed and w.opened and n["backs"] == 0 and n["failed"] <= 2 and n["doors"][0][0] == 5 and \
        20.0 <= n["doors"][0][2] <= run.DOOR_WAIT and any("a shut door" in q for q in rows), (w.passed, w.opened, n, rows[-8:])
    # no push over several places leads across the door while it is shut
    long = [r["what"] for r in lv.rows if r["run second"] < w.opened and "in one push" in r["what"] and
            int(r["what"].split(" to ")[2].split(" of ")[0]) >= 4]
    assert not long, long
    v, m, rows = got["never"]
    assert not v.passed and v.opened is None and run.DOOR_WAIT - 2.0 <= m["doors"][0][2] <= run.DOOR_WAIT and \
        m["backs"] >= 1, (v.passed, m, rows[-8:])
    # a door something else opens later: the way left at it is walked again
    y, _, rows = got["later"]
    assert y.passed and 190.0 < y.passed[0][1] < 240.0 and any("was left at is open: gone for again" in t for t in rows), (
        y.passed, rows[-12:])
    x, q, rows = got["without"]
    assert "doors" not in q and q["failed"] >= 3 and q["backs"] >= 1, (x.passed, w.passed, q)
    return "open %.1f s after the unit came, passed at %.0f s with %d failed pushes; without the rule %s" % (
        n["doors"][0][2], w.passed[0][1], n["failed"],
        "not passed in 140 s" if not x.passed else "at %.0f s with %d, %d step back" % (
            x.passed[0][1], q["failed"], q["backs"]))


@check
def level_stay():
    """A way file's "stay" line: while a door across the way
    after the named place is shut the unit goes no further than that place,
    pushes at nothing, and walks on once the door opens; without the line it
    goes up to the shut door; and a door that never opens keeps it back for
    STAY_MOST seconds only. On a way that goes past the place twice, aside to
    a switch and back, it is kept the last time."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    base = {"ways": {9: [[1.0, 0.0, 0.0], [2.0, 0.0, 0.0], [3.2, 0.0, 0.0], [5.0, 0.0, 0.0], [7.0, 0.0, 0.0]]},
            "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    keep, worlds = (run.LevelAnswer.read_doors, run.STAY_MOST), []

    def read_doors(self, second):
        w = worlds[-1]
        u = w.unit()
        shut = w.opened is None
        self.door_places[5] = [4.0, 0.0, u[2]]
        self.doors_near = {5: {"index": 5, "second": second, "centre": [4.0, 0.0, u[2]], "away": run.flat(u, (4.0, 0.0)),
                               "radius": 1.5, "open": 0.0 if shut else 1.0, "state": "shut" if shut else "open",
                               "flags": 0, "front": True, "others": 0}}
        self.door_states = {5: self.doors_near[5]["state"]}
        return self.doors_near

    def opens(at):
        class World(DoorWorld):
            late = 1e9

            def __init__(self, *args, **kw):
                worlds.append(self)
                self.most, self.times, self.side = 0.0, [], 0.0
                DoorWorld.__init__(self, *args, **kw)

            def read(self):
                if self.opened is None:
                    if self.t >= at:
                        self.opened, self.walls = self.t, []
                    else:
                        self.most, self.side = max(self.most, self.unit()[0]), max(self.side, self.unit()[1])
                DoorWorld.read(self)
        return World
    res = {}
    try:
        run.LevelAnswer.read_doors = read_doors
        for name, at, stays, most in (("stays", 90.0, {9: [1.0, 0.0, 0.0]}, 300.0), ("without", 90.0, {}, 300.0),
                                      ("never", 1e9, {9: [1.0, 0.0, 0.0]}, 30.0), ("twice", 90.0, {9: [1.0, 0.0, 0.0]}, 300.0)):
            run.STAY_MOST = most
            line = base["ways"][9]
            w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=opens(at), ways=dict(
                                       base, stays=stays, ways={9: line if name != "twice" else [line[0], [1.5, 2.0, 0.0], [0.0, 1.5, 0.0]] + line}),
                                   walls=(((4.0, -30.0), (4.0, 30.0)),))
            res[name] = (w, a.level.summary()["way file"]["walked"], [q["what"] for q in a.level.rows])
    finally:
        run.LevelAnswer.read_doors, run.STAY_MOST = keep
    w, n, rows = res["stays"]
    assert w.passed and w.passed[0][1] > 90.0 and w.most < 2.0 and n[0]["failed"] == 0, (w.passed, w.most, n, rows[-8:])
    assert any("the unit stays at place 1 of it" in q for q in rows) and any(
        "on from place 1 of the way: no shut door lies across it" in q for q in rows), rows[-12:]
    x, _, rows = res["without"]
    assert x.most > 2.5 and not any("the unit stays at" in q for q in rows), (x.most, rows[-8:])
    y, _, rows = res["twice"]
    assert y.passed and y.passed[0][1] > 90.0 and y.most < 2.0 and y.side > 1.5 and any(
        "the unit stays at place 4 of it" in q for q in rows), (y.passed, y.most, y.side, rows[-12:])
    v, _, rows = res["never"]
    assert v.most > 2.5 and any("on from place 1 of the way: stood 30 s" in q for q in rows), (v.most, rows[-12:])
    return "kept back %.1f from the door till it opened, passed at %.0f s; without the line %.1f from it" % (
        4.0 - w.most, w.passed[0][1], 4.0 - x.most)


@check
def level_way_first():
    """A wait the way file has a way for, with a place of the
    way near the unit, goes before another script's nearer wait that has
    none (earlier runs: the nearer wait, behind a wall, was searched
    for to the run's end); the answer says so once; without the rule the
    nearer wait goes first, and so it does when only a way linked before
    the wait's own way is near the unit. Of two waits with ways, the one
    whose way leads to the other's goes first."""
    boxes = {9: ((2.5, -1.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-3.0, 4.0, 0.8), 0.0, (1.2, 1.2, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "first.txt", "holds": {}, "avoid": {},
            "stands": {}, "ways": {12: [[0.5, 0.5, 0.0], [-1.0, 2.0, 0.0], [-2.5, 3.5, 0.0]]}}
    w, a = level_world_run(200.0, boxes=boxes, waits=(12,), also=(42, 9), ways=ways)
    lv = a.level
    hops = [h["index"] for h in lv.hops]
    assert hops[:1] == [12] and [p[0] for p in w.passed] == [12], (hops, w.passed)
    assert lv.summary()["way first"] == [[40, 12]], lv.summary()["way first"]
    assert sum(1 for r in lv.rows if "goes first: the way file has a way to it near the unit" in r["what"]) == 1
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "script 40's wait for volume 12 went first" in text, text
    keep = run.LEVEL_WAY_FIRST
    try:
        run.LEVEL_WAY_FIRST = False
        w2, a2 = level_world_run(60.0, boxes=boxes, waits=(12,), also=(42, 9), ways=ways)
    finally:
        run.LEVEL_WAY_FIRST = keep
    assert [h["index"] for h in a2.level.hops][:1] == [9], [h["index"] for h in a2.level.hops]
    # only the wait's own way counts (earlier runs: a way linked
    # before it, near the unit, sent the answer the long way round): way
    # 5 leads into way 12, whose own places are all beyond WAY_JOIN
    linked = dict(ways, ways={5: [[0.5, 0.5, 0.0], [-1.5, 2.5, 0.0], [-2.2, 3.0, 0.0]],
                              12: [[-2.8, 3.6, 0.0], [-3.0, 4.0, 0.0]]})
    assert run.LevelAnswer.linked_way(12, linked)[1] == [12, 5]
    w3, a3 = level_world_run(60.0, boxes=boxes, waits=(12,), also=(42, 9), ways=linked)
    assert [h["index"] for h in a3.level.hops][:1] == [9] and a3.level.summary()["way first"] == [], (
        [h["index"] for h in a3.level.hops], a3.level.summary()["way first"])
    # Both waits with a way near, 12's leading to 9's: 12 first, though 9 is nearer
    led = dict(ways, ways={12: [[0.5, 0.5, 0.0], [-1.0, 2.0, 0.0], [-2.5, 3.5, 0.0]],
                           9: [[-2.5, 3.5, 0.0], [0.0, 1.5, 0.0], [2.5, -1.0, 0.0]]})
    assert run.LevelAnswer.linked_way(9, led)[1] == [9, 12]
    w4, a4 = level_world_run(200.0, boxes=boxes, waits=(12,), also=(42, 9), ways=led)
    assert [h["index"] for h in a4.level.hops][:2] == [12, 9] and [p[0] for p in w4.passed][:1] == [12], (
        [h["index"] for h in a4.level.hops], w4.passed)

    # The wait with a way near shows only once the other is gone for: that one is dropped
    class SlowScripts(LevelWorld):
        def threads(self):
            return [t for t in LevelWorld.threads(self) if t[1] != 42 or self.t >= 26.0]
    far = {9: ((14.0, -9.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: boxes[12]}
    go = lambda: level_world_run(90.0, boxes=far, waits=(9,), also=(42, 12), ways=ways, kind=SlowScripts)[1].level
    lv5 = go()
    assert [h["index"] for h in lv5.hops][:2] == [9, 12] and lv5.hops[0]["dropped"] <= 32.0 and \
        lv5.hops[1]["inside at"] is not None, lv5.hops
    keep = run.LevelAnswer.waits_by_way
    try:
        run.LevelAnswer.waits_by_way = lambda self, tests, second, r: []
        assert [h["index"] for h in go().hops] == [9]
    finally:
        run.LevelAnswer.waits_by_way = keep
    return "volume 12 by its way first (passed at %.0f s), the nearer volume 9 first without the rule, and " \
        "with only a way linked before it near; of two ways the one that leads to the other first" % w.passed[0][1]


@check
def level_stair():
    """The finer search near a box on another floor (the
    stand-in level stair_level(), whose stair is open toward the
    platform: the next level's is not, and the stand-in that has its
    shape is strip_level(), in level_way): the wide search brings the player near
    the box, the finer one finds the stair's foot, the flights are climbed
    by steps the same way while the unit rises, and the wait passes, from
    three places of the search's first cell and with three widths of the
    wide grid; the report says so. Without the finer search (the runs'
    search alone) the same level is not passed from the first of them.
    Then the grid's own rules: its cells near the box only, a cell given
    up only once every side stood in has failed, and the doubt of a
    straight step."""
    keep = (run.LEVEL_SEARCH_MOST, run.LEVEL_FINE_MOST)
    run.LEVEL_SEARCH_MOST, run.LEVEL_FINE_MOST = 4000.0, 3800.0     # (the stand-in's pushes are slow)
    notes = []
    try:
        for cell, (dx, dy) in ((1.5, (0.0, 0.0)), (1.0, (0.8, -0.25)), (2.0, (0.45, -0.9))):
            lvl = stair_level()
            lvl["start"] = [lvl["start"][0] + dx, lvl["start"][1] + dy, 1.6]
            w, a = level_world_run(limit=2500.0, waits=(7,), kind=StairWorld, cell=cell, **lvl)
            s = a.level.summary()
            assert [p[0] for p in w.passed] == [7] and abs(w.top - 2.0) < 0.01, (cell, dx, dy, w.passed, w.top,
                                                                                 s["searches"])
            q = s["searches"][0]
            f = q["fine"]
            assert f["ended"] == "the wait passed" and f["cell"] == 0.5 and f["floor"] == 0.5 and f["near"] == 4.5 \
                and 0 < f["steps"] <= 220 and max(f["floors stood on"]) >= 4 and f["height"][1] >= 1.9, f
            rows = [r["what"] for r in a.level.rows]
            assert any("a finer search begins (cells 0.5 wide, floors 0.5 high, within 4.5 of the box" in x
                       for x in rows) and any(x.startswith("a fine step to cell ") for x in rows), rows[:30]
            text = "\n".join(run.level_text(dict(s, rows=a.level.rows)))
            assert "Its finer search near the box from" in text and "it ended: the wait passed" in text, text
            notes.append("cells %g: %d wide steps, %d fine steps (%d failed), passed at %.0f s" % (
                cell, q["steps"], f["steps"], f["failed"], w.passed[0][1]))
        lvl = stair_level()
        w0, a0 = level_world_run(limit=2500.0, waits=(7,), kind=StairWorld, cell=1.5, fine=0.0, **lvl)
        q0 = a0.level.summary()["searches"][0]
        assert not w0.passed and w0.top < 1.5 and "fine" not in q0 and q0["steps"] > 300, (w0.passed, w0.top, q0)
    finally:
        run.LEVEL_SEARCH_MOST, run.LEVEL_FINE_MOST = keep
    # the grid's rules
    position, forward, up = volume_box([6.0, 0.0, 3.0], 0.0, [2.0, 2.0, 1.5])
    g = run.WaySearch([0.0, 0.0, 1.0], position, forward, up, [2.0, 2.0, 1.5], 0.5, 40, 0.5, 2.0, 3.0, True)
    assert g.within((12, 0)) and g.within((6, 0)) and not g.within((4, 0)) and not g.within((12, 8)), g.round
    assert g.floors == [3, 4, 5] and g.climb == 3.0 and g.summary()["near"] == 2.0, (g.floors, g.climb)
    for x in (10, 11):
        for y in (-1, 0, 1):
            g.stand([0.5 * x, 0.5 * y, 1.0])
    target = (12, 0, 0)
    for a_ in ((11, 1, 0), (11, -1, 0)):
        g.fail(a_, target[:2])
    assert not g.solid(target), "given up before the straight side was tried"
    assert g.doubt(target, True) == -run.LEVEL_FINE_SETTLE and g.doubt(target) == run.LEVEL_SEARCH_DOUBT and \
        g.doubt((12, 3, 0), True) == 0.0 and g.doubt((12, 3, 0)) == 0.0
    g.fail((11, 0, 0), target[:2])
    assert g.solid(target)
    g.stand([6.0, 0.5, 1.0])            # a cell beside it stood in later: its side is tried before it is solid
    assert not g.solid(target)
    wide = run.WaySearch([0.0, 0.0, 1.0], position, forward, up, [2.0, 2.0, 1.5], 0.5)
    for a_ in ((11, 1, 0), (11, -1, 0)):
        wide.fail(a_, target[:2])
    assert wide.doubt(target, True) == 2 * run.LEVEL_SEARCH_DOUBT and not wide.solid(target)
    wide.fail((11, 0, 0), target[:2])
    assert wide.solid(target) and wide.within((40, 40)) and not wide.within((49, 0))
    return "; ".join(notes) + "; not passed without it (the unit %.2f up at the most)" % w0.top


@check
def level_search():
    """--answer-level's search for a way round (--level-cell).
    The grid by itself: the cells to get to inside a turned box's
    footprint, the way planned round steps found shut, a cell taken as
    solid after three sides, the failed steps forgotten, a footprint cell
    that is not inside, no way within reach. Then against a stand-in level
    with walls: the straight walk to the waited box stops at a wall whose
    only way round begins behind the player (a pocket); the search finds
    it, the wait passes, and the report says so; with --level-cell 0 the
    steps aside never get there; a box walled in all round is left alone
    after the search's time, and the next script's wait is answered."""
    import math
    # the grid by itself
    position, forward, up = volume_box([8.0, 0.0, 1.0], 45.0, [4.0, 2.0, 2.0])
    s = run.WaySearch([0.0, 0.0, 1.0], position, forward, up, [4.0, 2.0, 2.0], 1.0)
    assert s.goals and all(run.volume_inside(s.middle_of(c) + [1.0], position, forward, up, [4.0, 2.0, 2.0])[0]
                           for c in s.goals) and (8, 0) in s.goals and (6, 0) not in s.goals, sorted(s.goals)
    assert s.floors == [-1, 0, 1] and s.span == (-2, 2), (s.floors, s.span)   # the box 1.0 below to 1.0 above
    assert s.cell_of([0.49, -0.49]) == (0, 0) and s.cell_of([0.51, -0.51]) == (1, -1) and \
        s.middle_of((3, -2)) == [3.0, -2.0] and s.place_of([0.2, 0.1, 1.4]) == (0, 0, 0) and \
        s.place_of([0.2, 0.1, 2.6]) == (0, 0, 2) and s.place_of([0.2, 0.1, 0.4]) == (0, 0, -1)
    way = s.plan((0, 0, 0))
    assert way[0] == (0, 0, 0) and s.is_goal(way[-1]) and len(way) <= 9 and all(n[2] == 0 for n in way), way
    for b in ((4, 0), (4, 1), (4, -1)):
        s.fail((3, 0, 0), b)
    way = s.plan((3, 0, 0))
    assert way[1][:2] in ((3, 1), (3, -1)) and not any((a, b[:2]) in s.shut for a, b in zip(way, way[1:])), way
    assert not s.solid((4, 0, 0))
    s.fail((3, 1, 0), (4, 0))
    s.fail((4, 1, 0), (4, 0))
    assert s.solid((4, 0, 0)) and (4, 0, 0) not in s.plan((3, 0, 0))
    s.stand([4.0, 0.0, 1.0])
    assert not s.solid((4, 0, 0)) and (4, 0, 0) in s.visited and s.cols[(4, 0)] == set([0])
    assert s.summary()["failed"] == 5 and s.summary()["shut"] == 5
    s.forgive()
    assert not s.shut and not s.fails and s.forgiven == 1 and s.plan((3, 0, 0))[1][:2] in ((4, 0), (4, 1), (4, -1))
    goal = s.plan((0, 0, 0))[-1]
    assert s.plan(goal) == [goal]
    s.not_goal.add(goal)
    assert s.plan(goal)[-1] != goal and len(s.plan(goal)) == 2
    small = run.WaySearch([0.0, 0.0, 0.0], position, forward, up, [4.0, 2.0, 2.0], 1.0, reach=3)
    assert not small.goals and small.plan((0, 0, 0)) is None
    tiny = run.WaySearch([0.0, 0.0, 0.0], [5.0, 5.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.3, 0.3, 2.0], 1.0)
    assert tiny.goals == set([(5, 5)]), tiny.goals
    # floors: a box 2.4 above is on floors +2 and +3; the way planned there
    # climbs through cells not yet stood in, not through ones stood in on
    # floor 0; a step that worked is kept as where it led
    position, forward, up = volume_box([6.0, 0.0, 3.6], 0.0, [3.0, 3.0, 1.5])
    hi = run.WaySearch([0.0, 0.0, 1.0], position, forward, up, [3.0, 3.0, 1.5], 1.0)
    assert hi.floors == [2, 3] and hi.span == (-1, 4), (hi.floors, hi.span)
    way = hi.plan((0, 0, 0))
    assert hi.is_goal(way[-1]) and way[-1][2] == 2 and [n[2] for n in way] == sorted(n[2] for n in way), way
    for x in range(0, 8):
        for y in (-1, 0, 1):
            hi.stand([float(x), float(y), 1.0])     # the floor under the box, all stood on
    assert not hi.is_goal((6, 0, 0)) and hi.plan((6, 0, 0)) is not None
    way = hi.plan((6, 0, 0))
    climb = [n for n in way if n[2] == 1]
    assert climb and all(n[:2] not in hi.cols for n in climb) and hi.is_goal(way[-1]) and way[-1][2] == 2, way
    hi.led((7, 1, 0), (8, 2, 1))
    assert hi.known[((7, 1, 0), (8, 2))] == (8, 2, 1) and ((8, 2, 1), 1.4142) in hi.steps_from((7, 1, 0))
    hi.stand([8.0, 2.0, 1.9])
    assert (8, 2, 1) in hi.visited and hi.summary()["floors stood on"] == [0, 1] and \
        hi.summary()["height"] == [0.0, 0.9]
    # from a place stood in on floor +1, the way goes on from there
    way = hi.plan((8, 2, 1))
    assert way[0] == (8, 2, 1) and hi.is_goal(way[-1]) and len(way) <= 4, way
    # a stand-in level: the box behind a wall, in a pocket whose way out
    # is back the way the player came
    boxes = {12: ((12.0, -3.0, 0.8), 0.0, (6.0, 4.0, 2.0), 0xffff),
             14: ((-14.0, 0.0, 0.8), 0.0, (2.0, 2.0, 2.0), 0xffff)}
    walls = (((6.0, -8.0), (6.0, 4.0)), ((2.0, 4.0), (6.0, 4.0)), ((-4.0, -8.0), (20.0, -8.0)),
             ((20.0, -8.0), (20.0, 10.0)), ((20.0, 10.0), (-4.0, 10.0)), ((-4.0, 10.0), (-4.0, -8.0)))
    w, a = level_world_run(limit=1500.0, boxes=boxes, waits=(12,), kind=WallWorld, walls=walls)
    lv = a.level.summary()
    assert [p[0] for p in w.passed] == [12], (w.passed, lv["searches"], a.level.rows[-6:])
    q = lv["searches"]
    assert len(q) == 1 and q[0]["index"] == 12 and q[0]["script"] == 40 and q[0]["failed"] >= 3 and \
        q[0]["steps"] > q[0]["failed"] and q[0]["inside at"] is not None and q[0]["ended"] == "the wait passed" and \
        5.0 < q[0]["away"] < 7.5 and q[0]["cells"] >= 12 and q[0]["solid"] > 0, q
    # the way in is over the pocket's lid: the player went back from the
    # wall (2 or more behind where the search began) and round it
    assert any(re.match(r"a step to cell -[2-9],", r["what"]) for r in a.level.rows), "never went back"
    assert lv["steps aside"] == 0 and w.bumps > 0 and lv["hops"][0]["search"] is q[0], lv
    text = "\n".join(run.level_text(dict(lv, rows=a.level.rows)))
    assert "A search for a way round to volume 12 (script 40's wait) from" in text and \
        "it ended: the wait passed" in text and "inside the box at" in text, text
    rows = [r["what"] for r in a.level.rows]
    assert any("a search for a way round begins (cells 1 wide" in x for x in rows) and \
        any(": failed (" in x for x in rows) and any(x.startswith("a step to cell ") for x in rows), rows[:40]
    found = q[0]
    # every step is the move stick alone: no turn once the search began
    began = found["from"]
    assert not [r for r in a.level.rows if r["run second"] > began and r.get("turned") is not None], "a turn"
    # no search: the steps aside never get round the wall
    w0, a0 = level_world_run(limit=900.0, boxes=boxes, waits=(12,), kind=WallWorld, walls=walls, cell=0)
    l0 = a0.level.summary()
    assert not w0.passed and not l0["searches"] and l0["steps aside"] > 0 and \
        l0["hops"][0]["inside at"] is None and l0["hops"][0]["nearest"] > 5.0, l0
    # walled in all round: left alone after the search's time, the other
    # script's wait next
    closed = (((6.0, -8.0), (6.0, 4.0)), ((6.0, 4.0), (20.0, 4.0)), ((20.0, 4.0), (20.0, -8.0)),
              ((20.0, -8.0), (6.0, -8.0)))
    keep = run.LEVEL_SEARCH_MOST
    run.LEVEL_SEARCH_MOST = 120.0
    try:
        w1, a1 = level_world_run(limit=600.0, boxes=boxes, waits=(12,), kind=WallWorld, walls=closed, also=(42, 14))
    finally:
        run.LEVEL_SEARCH_MOST = keep
    l1 = a1.level.summary()
    assert not w1.passed and [40, 12] in l1["left alone"] and l1["searches"][0]["ended"].startswith("no way found in") \
        and [(h["script"], h["index"]) for h in l1["hops"]] == [(40, 12), (42, 14)] and \
        l1["hops"][1]["inside at"] is not None, l1
    # the option's refusal
    stage = Stage()
    try:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                            "--answer-device", "--answer-volume", "--scripts", "--answer-level",
                                            "--level-cell", "0.1"), stage.env())
        assert status != 0 and "--level-cell is 0 (no search) or a cell's width" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                            "--answer-device", "--answer-volume", "--scripts", "--answer-level",
                                            "--level-cell", "0"), stage.env())
        assert status == 0 and '"cell": 0.0' in o and "no search for a way round" in o, err + o
        assert not os.path.exists(stage.seen), "something ran"
    finally:
        stage.close()
    # a step judged: a slide into a third cell and a cell not reached in
    # LEVEL_SEARCH_TRIES pushes are failures, a free walk through a third
    # cell is none
    lv2 = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 2}, None, None)
    lv2.search = run.WaySearch([0.0, 0.0, 1.0], [8.0, -2.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0],
                               [4.0, 4.0, 2.0], 1.0)
    lv2.rate_best, lv2.rates, lv2.centre = 0.08, [0.08] * run.LEVEL_RATE_KEPT, [10.0, 0.0, 1.0]

    def judged(a_, b_, was, now_):
        before = {"point": was + [1.0], "direction": [1.0, 0.0, 0.0], "unit centre": was + [1.0]}
        after = {"point": now_ + [1.0], "direction": [1.0, 0.0, 0.0], "unit centre": now_ + [1.0]}
        lv2.judge(None, {"kind": "walk", "began": 1.0, "ended": 2.0, "before": before, "reads": 12,
                         "note": "the level: a step", "step": ((a_[0], a_[1], 0), b_)}, after, 3.0)
        return ((a_[0], a_[1], 0), b_) in lv2.search.shut
    assert judged((0, 0), (1, 1), [0.0, 0.0], [0.0, 0.6]) and "a slide into cell 0,1" in lv2.rows[-1]["what"]
    assert not judged((0, 0), (1, -1), [0.45, 0.4], [0.779, -0.438])   # ends in cell 1,0 with a free walk's gain
    # (something carries the unit back between the pushes: each gains, none gets there)
    assert not judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0]) and not judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0])
    assert not judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0])
    assert judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0]) and "not there in 4 pushes" in lv2.rows[-1]["what"]
    assert judged((5, 0), (6, 0), [5.0, 0.0], [5.05, 0.0]) and "0.05 nearer of 0.96" in lv2.rows[-1]["what"]
    return "the way round a pocket found in %d steps (%d failed, %d places), inside at %.0f s; none without the " \
        "search; a walled-in box left alone; a step's judging" % (
            found["steps"], found["failed"], found["cells"], found["inside at"])


@check
def level_floors():
    """The search's floors: a stand-in level with a deck 2.4
    above the floor, the floor going on under it, and a ramp up to it off
    to one side. The waited box is on the deck. The straight walk ends
    under the box; the search finds the box on floors +2 and +3, tries
    the cells round about, comes on the ramp, climbs it and walks along
    the deck into the box; the wait passes, and the report gives the
    floors and the heights."""
    boxes = {12: ((8.5, 0.0, 3.3), 0.0, (3.0, 3.0, 1.5), 0xffff)}
    walls = (((-2.0, -3.5), (12.0, -3.5)), ((12.0, -3.5), (12.0, 8.0)), ((12.0, 8.0), (-2.0, 8.0)),
             ((-2.0, 8.0), (-2.0, -3.5)))
    keep = run.LEVEL_SEARCH_MOST
    run.LEVEL_SEARCH_MOST = 3000.0      # (the stand-in's pushes are slow: 3.6 s each)
    try:
        w, a = level_world_run(limit=3200.0, boxes=boxes, waits=(12,), kind=DeckWorld, walls=walls)
    finally:
        run.LEVEL_SEARCH_MOST = keep
    lv = a.level.summary()
    assert [p[0] for p in w.passed] == [12] and w.climbs >= 1 and w.up, (w.passed, w.climbs, lv["searches"],
                                                                         a.level.rows[-5:])
    q = lv["searches"][0]
    assert q["floors"] == [2, 3] and 2 in q["floors stood on"] and 0 in q["floors stood on"] and \
        q["height"][1] >= 2.3 and q["ended"] == "the wait passed" and q["inside at"] is not None, q
    rows = [r["what"] for r in a.level.rows]
    assert any("in the box, on floors +2, +3)" in x for x in rows) and \
        any("floors up)" in x or "floor up)" in x for x in rows), rows[:30]
    text = "\n".join(run.level_text(dict(lv, rows=a.level.rows)))
    assert "the box on floors +2, +3 of the search's first" in text and "above where it began" in text, text
    return "under the box at %.0f s, on the deck and inside at %.0f s: %d steps (%d failed), %d places on floors %s" % (
        q["from"], q["inside at"], q["steps"], q["failed"], q["cells"],
        ", ".join("%+d" % k for k in q["floors stood on"]))


class BackWorld(LevelWorld):
    """LevelWorld whose level is set back once: at BACK_AT
    seconds the game time falls to 30 ticks, the player is put back at the
    start and the script waits again from its first volume (a revert to a
    checkpoint). The game time runs 30 ticks a second. With LATE, the
    watched values stay as they were for LATE seconds after the set back
    (the unit is not read while a level loads, so the harness's newest
    whole read is an old one)."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, back_at=None, late=0.0, **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.back_at, self.first, self.start_at, self.base, self.backs = back_at, list(waits), list(start), 0.0, 0
        self.late, self.stale = late, None

    def read(self):
        LevelWorld.read(self)
        if self.back_at is not None and self.t >= self.back_at:
            if self.late:
                self.stale = (self.t + self.late, LevelWorld.values(self))
            self.back_at, self.backs = None, self.backs + 1
            self.eye, self.waits, self.since, self.base = list(self.start_at), list(self.first), None, self.t - 1.0

    def values(self):
        if self.stale is not None:
            if self.t < self.stale[0]:
                return self.stale[1]
            self.stale = None
        return LevelWorld.values(self)

    def game_time(self):
        return int((self.t - self.base) * 30)


class BackScripts(LevelScripts):
    """LevelScripts with the game time of a BackWorld."""

    def game_time(self):
        return self.world.game_time() if self.read_at is not None else None


class NextWorld(BackWorld):
    """BackWorld whose fall of the game time is another level's start:
    the count of trigger volumes is COUNTS[0] before it and
    COUNTS[1] from EARLY seconds before the fall, and the script then waits
    on the volumes of THEN. With SCENE, the time falls once more that many
    seconds later (the new level's opening scene is over)."""

    def __init__(self, start, boxes, waits, then, counts, early=0.0, scene=None, **world):
        BackWorld.__init__(self, start, boxes, waits, **world)
        self.then, self.counts, self.early, self.scene = then, counts, early, scene

    def read(self):
        at, self.first = self.back_at, list(self.then)
        BackWorld.read(self)
        if at is not None and not self.backs:
            self.count = self.counts[self.t >= at - self.early]
        elif at is not None and self.back_at is None:
            self.count = self.counts[1]
            if self.scene is not None and self.backs == 1:
                self.back_at = at + self.scene


@check
def level_next():
    """--answer-level when a level ends and the next begins:
    the game time falls as at a set back, but the count of trigger volumes
    is another's. It is told as another level, not as a set back or a
    death, what was kept of the level before is forgotten (a run from a
    save is one no more, the structures left can be gone to), and the next
    level's waits are answered; also when the new count is read before the
    time's fall. A second fall soon after, no wait passed, is the end of the
    new level's opening scene. The same count is a set back as before."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    told = []
    for counts, early, scene in (((52, 132), 0.0, None), ((52, 132), 2.5, None), ((52, 132), 0.0, 6.0),
                                 ((52, 52), 0.0, None)):
        w = NextWorld([0.0, 0.0, 1.6], boxes, (9, 9), (12,), counts, early, scene, scene_end=20.0, back_at=70.0)
        w.yaw = 0.0
        d = run.DeviceAnswer(dict(DEVICE_COLS))
        d.state, d.set_at = "done", 0.0
        v = run.VolumeAnswer(dict(VOLUME_COLS))
        v.state = "another level"
        lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), LevelWatcher(w))
        lv.resumed, lv.structures_left, lv.volume_scripts = True, {0: -1, 2: 5}, {41: -1}
        a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
        a.volume, a.level, a.phase, a.next_at, a.frame_time = v, lv, "device", 1e9, DeviceWorld.FRAME
        samples, next_read = [], 0.0
        while w.t < 300.0 and not (w.passed and w.passed[-1][0] == 12):
            w.read()
            if w.t >= next_read:
                samples.append((w.t, w.values()))
                next_read = round(w.t + 0.5, 3)
            a.poll(w, w.t, w.t, samples)
        q = lv.summary()
        assert w.passed and w.passed[-1][0] == 12, (counts, early, w.passed)
        text = "\n".join(run.level_text(dict(q, rows=lv.rows)))
        if counts[0] == counts[1]:
            assert len(q["set back"]) == 1 and not q["levels"] and lv.resumed and lv.structures_left == {0: -1, 2: 5}, q
            continue
        assert not q["set back"] and not lv.deaths and [n["volumes"] for n in q["levels"]] == [[52, 132]], (
            q["set back"], q["levels"])
        assert not lv.resumed and not lv.structures_left and 41 not in lv.volume_scripts and lv.back_rest is None
        assert "Another level began at" in text and "The level was set back at" not in text, text
        assert (scene is not None) == ("play began" in q["levels"][0]) == ("its opening scene over" in text), q["levels"]
        told.append("%.0f s" % q["levels"][0]["run second"])
    return "another level told at %s (the count read with the time's fall, before it, and with a scene first), its " \
        "volume answered" % ", ".join(told)


@check
def level_goals():
    """A way file's "goals" lines, and a way file for each level.
     Without goals the answer goes for the nearest of the volumes the
    scripts wait for, and stands at one that never passes; with them only
    for the goals' own, by their order, any one volume of a group, and on to
    the next as soon as its script asks. Of two files the one that names the
    level's count of trigger volumes is used, with its own start frame; one
    whose level is not there stays unused. A line of goals that is none is
    refused, and so are two files for one level."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 7: ((1.5, -1.0, 0.8), 0.0, (0.6, 0.6, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    with scratch_folder() as d:
        def way(name, text):
            with open(os.path.join(d, name), "w") as f:
                f.write(text)
            return run.read_ways(os.path.join(d, name))
        first = way("first.txt", "level 52\nstart 5 5 5 90\nway 9  1 1 0\n")
        second = way("second.txt", "level 30\nstart 0 0 1.6 0\ngoals 9/20 12\ngoals 21\n")
        assert second["goals"] == [[9, 20], [12], [21]] and first["goals"] == [], second["goals"]
        for bad in ("goals\n", "goals 9/ 12\n", "goals a\n", "goals s1/ 12\n"):
            try:
                way("bad.txt", bad)
            except ValueError as e:
                assert "line 1 of bad.txt" in str(e), e
            else:
                raise AssertionError("read: %r" % bad)
        # the nearer wait of script 42 never passes: without goals it is all the answer goes for
        w0, a0 = level_world_run(limit=200.0, boxes=boxes, also=(42, 7), ways=dict(second, goals=[]))
        assert not w0.passed and [h["index"] for h in a0.level.summary()["hops"]] == [7], a0.level.summary()["hops"]
        w, a = level_world_run(limit=200.0, boxes=boxes, also=(42, 7), ways=[first, second])
        lv = a.level
        assert [k for k, _ in w.passed] == [9, 12] and [h["index"] for h in lv.summary()["hops"]] == [9, 12], (
            w.passed, lv.summary()["hops"])
        assert lv.ways is second and lv.ways_off is None and lv.frame[0] == [0.0, 0.0, 1.6] and lv.frame[1] == 0.0
        rows = [r["what"] for r in lv.rows]
        assert any("the way file second.txt is used from here on" in r for r in rows), rows[:4]
        # the way file read again keeps its place among the others
        os.utime(second["path"], ns=(1, 1))
        lv.reread_ways(200.0)
        assert lv.ways is not second and lv.ways["goals"] == second["goals"] and lv.ways_all[1] is lv.ways and \
            lv.ways_all[0] is first, lv.rereads
        # a structure among the goals: gone for between the volumes, by the level's own table
        third = way("third.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 s1 12\n")
        assert third["goals"] == [[9], ["s1"], [12]], third["goals"]
        w3, a3 = level_world_run(limit=300.0, boxes={**boxes, 3: ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)},
                                 waits=(9, 12), kind=StructureWorld, table=((7, 0, 5), (3, 0, 1)), ways=third)
        assert [h["index"] for h in a3.level.summary()["hops"]] == [9, 3, 12] and w3.now == 1, (
            a3.level.summary()["hops"], w3.now)
        # by the volume it names, where two bring that structure; not gone for again once a later goal is done
        named = way("named.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 s1/3 12\n")
        assert named["goals"] == [[9], ["s1/3"], [12]], named["goals"]
        for ways, by in ((named, 3), (third, 7)):
            w7, a7 = level_world_run(limit=300.0, boxes={**boxes, 3: ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)},
                                     waits=(9, 12), kind=StructureWorld, table=((7, 0, 1), (3, 0, 1)), ways=ways)
            assert [h["index"] for h in a7.level.summary()["hops"]] == [9, by, 12], a7.level.summary()["hops"]
            a7.level.structure_now = lambda: 0
            assert (a7.level.goal_change([]) is None) == (by == 3), a7.level.goal_change([])
        # the next goal asked for but too early yet: no stand for the script that goes on, nor for another's volume
        class LongStand(StandWorld):
            def __init__(self, start, boxes, waits, scene_end, also, **kw):
                StandWorld.__init__(self, start, boxes, waits, 170.0, 99.0, scene_end=scene_end, also=also, **kw)
        early = way("early.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 12\nafter 12  global 3 not 0  most 60\n")
        w4, a4 = level_world_run(limit=180.0, boxes=dict(boxes) | {15: boxes[7]}, waits=(9, "machine", 15), also=(42, 12),
                                 kind=LongStand, ways=early)
        stood = [(s["from"], s["to"]) for s in a4.level.stands]
        note = a4.level.earlies[0]
        assert [h["index"] for h in a4.level.summary()["hops"]] == [9, 12] and note["volume"] == 12 and \
            60.0 <= note["to"] - note["from"] <= 65.0 and a4.level.hops[1]["read at"] <= note["to"] + 5.0 and \
            all(b is not None and b - f < 10.0 for f, b in stood), (w4.passed, note, stood, a4.level.hops)
        # A goal between, asked for by no script, is done once the unit stands in its box; elsewhere it is waited for
        over = way("over.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 13 12\n")
        for box, went in ((((2.0, 1.0, 0.3), 0.0, (3.0, 3.0, 3.0), 0xffff), [9, 12]),
                          (((12.0, 1.0, 0.3), 0.0, (3.0, 3.0, 3.0), 0xffff), [9])):
            w6, a6 = level_world_run(limit=120.0, boxes=dict(boxes) | {15: boxes[7], 13: box}, waits=(9, "machine", 15),
                                     also=(42, 12), kind=LongStand, ways=over)
            assert [h["index"] for h in a6.level.summary()["hops"]] == went and any(
                "stands in volume 13, and no script asks for it" in r["what"] for r in a6.level.rows) == (len(went) == 2), (
                    a6.level.hops, [r["what"] for r in a6.level.rows][-6:])
        # nor is a later goal, asked for meanwhile, gone for before it
        early = way("early.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 12 15\nafter 12  global 3 not 0  most 90\n")
        _, a5 = level_world_run(limit=260.0, boxes={**boxes, 15: ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)},
                                waits=(9, 15), also=(42, 12), ways=early)
        assert [h["index"] for h in a5.level.summary()["hops"]][:2] == [9, 12], a5.level.summary()["hops"]
        # no file of this level: as one of another level before
        w2, a2 = level_world_run(limit=60.0, boxes=boxes, also=(42, 7), ways=[first])
        assert a2.level.ways_off and a2.level.goals() == [] and a2.level.summary()["hops"][0]["index"] == 7
        stage = Stage()
        try:
            base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device", "--answer-volume",
                    "--scripts", "2", "--answer-level", "--level-way", first["path"], "--level-way")
            status, out, err = capture(stage.argv(*(base + (second["path"],))), stage.env())
            settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0]) if status == 0 else None
            assert status == 0 and settings["answer_level"]["way"] == "first.txt, second.txt", out + err
            status, out, err = capture(stage.argv(*(base + (first["path"],))), stage.env())
            assert status != 0 and "no two the same" in err, err
        finally:
            stage.close()
    return "9 then 12 at %.0f and %.0f s past a nearer wait that never passes; the file of the level's count of two" % (
        w.passed[0][1], w.passed[1][1])


class FireWorld(BackWorld):
    """BackWorld with a unit of another team at FOE until FOE_UNTIL:
     while the player's unit stands within REACH of it (flat) after the
    opening scene, its shield falls SHIELD a second and, once that is gone,
    its body BODY a second; out of reach for 3 s the shield comes back at
    0.2 a second (the body does not). A body at 0 is a death: the level is
    set back (BackWorld's set back) with the unit whole again. A unit of
    the player's team walks 2 beside it."""

    def __init__(self, start, boxes, waits, foe=(-0.5, 7.2, 1.0), reach=3.6, foe_until=150.0, shield=0.4, body=0.2,
                 **world):
        BackWorld.__init__(self, start, boxes, waits, **world)
        self.foe, self.reach, self.foe_until, self.rates = list(foe), reach, foe_until, (shield, body)
        self.body, self.shield, self.quiet, self.deaths, self.lowest = 1.0, 1.0, 0.0, 0, 1.0

    def read(self):
        BackWorld.read(self)
        dt = DeviceWorld.FRAME
        if self.t >= self.scene_end and self.t < self.foe_until and run.flat(self.unit(), self.foe) <= self.reach:
            self.quiet = 0.0
            if self.shield > 0.0:
                self.shield = max(0.0, self.shield - self.rates[0] * dt)
            else:
                self.body = max(0.0, self.body - self.rates[1] * dt)
        else:
            self.quiet += dt
            if self.quiet >= 3.0:
                self.shield = min(1.0, self.shield + 0.2 * dt)
        self.lowest = min(self.lowest, self.body)
        if self.body <= 0.0:
            self.deaths += 1
            self.back_at, self.body, self.shield = self.t, 1.0, 1.0


class UnitWatcher(LevelWatcher):
    """LevelWatcher with the object headers of a FireWorld: the player's
    unit (index 1, team 1), the unit of another team (index 2, team 2,
    while it lives) and one of the player's team (index 3), each object's
    centre, vitality and team at the offsets run.py reads."""

    def value(self, spec):
        if spec[0] == run.PLAYER_UNIT_HANDLE:
            return 0x00050001
        return LevelWatcher.value(self, spec)

    def object_address(self, handle):
        return 0x10000 * ((handle & 0xffff) + 1)

    def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
        w = self.world
        return [(1, 0, 0x20000)] + ([(2, 0, 0x30000)] if w.t < w.foe_until else []) + [(3, 1, 0x40000)]

    def read_at(self, address, size):
        w = self.world
        idx, at = address // 0x10000 - 1, address & 0xffff
        u = w.unit()
        centre, vit, team = {1: (u, (1.0, 1.0, w.body, w.shield), 1),
                             2: (w.foe, (1.0, 1.0, 1.0, 1.0), 2),
                             3: ([u[0] + 2.0, u[1], u[2]], (1.0, 0.0, 1.0, 0.0), 1)}[idx]
        if at == run.UNIT_CENTRE:
            return struct.pack("<3f", *centre)
        if at == run.OBJECT_VITALITY:
            return struct.pack("<4f", *vit)
        if at == run.OBJECT_TEAM:
            return struct.pack("<h", team)
        return None


def fire_world_run(retreat=True, limit=300.0, fight=False, watcher=None, kind=None, ways=None, boxes=None, read_every=0.5,
                   **world):
    """The view, device, volume and level answers against a FireWorld
    whose waits are volumes 9 and 12, the unit of another team beside the
    middle of the way from one to the other, the watches read READ_EVERY
    seconds: (world, level answer)."""
    boxes = boxes or {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                      12: ((-6.0, 6.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w = (kind or FireWorld)([0.0, 0.0, 1.6], boxes, (9, 12), scene_end=20.0, **world)
    w.yaw = 0.0
    d = run.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", 0.0
    v = run.VolumeAnswer(dict(VOLUME_COLS))
    v.state = "another level"
    lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0),
                         (watcher or UnitWatcher)(w), ways=ways)
    lv.retreat_on, lv.fight_on = retreat, fight
    a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume, a.level, a.phase, a.next_at, a.frame_time = v, lv, "device", 1e9, DeviceWorld.FRAME
    samples, next_read = [], 0.0
    while w.t < limit:
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + read_every, 3)
        a.poll(w, w.t, w.t, samples)
    return w, lv


@check
def level_vitality():
    """The level answer reads the player's unit's body and
    shield and the units near it (the object headers: a unit of another
    team, one of its own), keeps each hit with the nearest units of another
    team (distance, height, place) and each death (a set back after its
    reads) with the last read before it; with the retreat, a unit whose
    shield falls under LEVEL_SHIELD_LOW goes back along its track, stands
    until its shield is full and walks on, and is not killed where a unit
    without it is; the report says so in counts and places."""
    w, lv = fire_world_run(retreat=False)
    s = lv.summary()["vitality"]
    assert w.deaths >= 1 and len(s["deaths"]) == w.deaths and s["hits"], (w.deaths, s["deaths"], len(s["hits"]))
    # a death on the way to an enemy: a way of no volume
    lost = dict(s, deaths=[dict(s["deaths"][0], **{"way place": [None, 3]})])
    assert "way to an enemy place 3" in "\n".join(run.vitality_text(lost)), "a death on a way of no volume"
    d = s["deaths"][0]
    near = d["last read"]["nearest"]
    assert near and near[0][0] <= 3.7 and near[0][1] == 0 and abs(near[0][3][0] + 0.5) < 0.01 and \
        abs(near[0][3][1] - 7.2) < 0.01, d
    assert d["last read"]["others within"][1] == 1 and d["last read"]["team within"][0] == 1, d
    assert d["last read"]["body"] < 1.0 and d["hits in the last 30 s"] >= 1, d
    assert not s["retreats"]
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "death at" in text and "enemies within 5, 10, 20: 1, 1, 1" in text and \
        "(a biped, " in text and "the retreat off" in text, text
    w2, lv2 = fire_world_run(retreat=True)
    s2 = lv2.summary()["vitality"]
    rts = s2["retreats"]
    assert w2.deaths == 0 and rts and rts[0]["back"] >= run.LEVEL_RETREAT_MIN and \
        rts[0]["ended"] and rts[0]["ended"].startswith("the shield is full"), (w2.deaths, rts)
    assert [p[0] for p in w2.passed] == [9, 12], w2.passed
    text = "\n".join(run.level_text(dict(lv2.summary(), rows=lv2.rows)))
    assert "retreat at" in text and "0 deaths" in text, text
    # On a kept way the retreat goes back along, the walk then
    # goes forward again by the places it went back by
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        12: [[3.0, 2.0, 0.0], [2.0, 3.0, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
             [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]}}
    w3, lv3 = fire_world_run(retreat=True, ways=way, body=0.1)
    s3 = lv3.summary()
    n3 = s3["way file"]["walked"]
    assert w3.deaths == 0 and [p[0] for p in w3.passed] == [9, 12] and s3["vitality"]["retreats"] and \
        any(n.get("again after a retreat") for n in n3), (w3.deaths, w3.passed, s3["vitality"]["retreats"], n3)
    # the same with a way that says how each leg is made (the retreat's places were not put into that list,
    # and the answer stopped for good at the way's end, in one run)
    w4, lv4 = fire_world_run(retreat=True, ways=dict(way, jumps={12: way["ways"][12][-1:]}), body=0.1)
    s4 = lv4.summary()
    assert lv4.problem is None and s4["vitality"]["retreats"] and [p[0] for p in w4.passed] == [9, 12] and \
        any(n.get("again after a retreat") for n in s4["way file"]["walked"]), (lv4.problem, w4.passed, s4["way file"]["walked"])
    # a stand for a squad's end within an enemy's reach: the unit steps back from there too
    class StoodWorld(SquadWorld):
        def read(self):
            self.reach = 3.6 if self.living_wait() else 0.0
            SquadWorld.read(self)
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=StoodWorld, foe_until=1e9, foe=(3.0, 4.95, 1.0),
                                     limit=150.0, shield=0.1, body=0.05, **kw)
    keep, run.LEVEL_RETREAT_MIN = run.LEVEL_RETREAT_MIN, 2.5     # (its track is 3.4 long in all)
    try:
        (stood, _), (back, lvb) = go(retreat=False), go()
    finally:
        run.LEVEL_RETREAT_MIN = keep
    sb = lvb.summary()["vitality"]["retreats"]
    assert stood.deaths >= 1 and back.deaths == 0 and sb and sb[0]["answering"] is None and \
        sb[0]["ended"].startswith("the shield is full"), (stood.deaths, back.deaths, sb, [
            r["what"] for r in lvb.rows][-10:])
    return "without the retreat %d death(s), the foe %.1f away at the last read; with it %d retreat(s), 0 deaths, " \
           "volume 12 at %.0f s (the lowest body %.2f)" % (w.deaths, near[0][0], len(rts), w2.passed[-1][1],
                                                          w2.lowest)


class FightWorld(FireWorld):
    """FireWorld whose unit of another team can be shot: each
    read of the right trigger held with the view within 7 degrees of it
    (more when it is near: 0.3 at its distance), flat and up, takes HIT
    from its shield and then its body; with none left it is gone. WALL:
    nothing reaches it. PEACE: the player's team's 16 bits of the table of
    teams at peace. ALLY: the unit of the player's own team stands between
    the two, 1 from the player's, whatever the player does."""

    def __init__(self, start, boxes, waits, hit=0.06, wall=False, peace=2, ally=False, foe_shield=1.0, **world):
        FireWorld.__init__(self, start, boxes, waits, **world)
        self.hit, self.wall, self.peace, self.ally = hit, wall, peace, ally
        self.foe_vital, self.fire_lines, self.fired, self.told, self.foe_gone = [1.0, foe_shield], set(), 0, 0, None

    def play(self, now, steps):
        self.fire_lines.update(s[0] for s in steps if s[1] == "press" and s[2][0] == "right-trigger")
        return FireWorld.play(self, now, steps)

    def firing(self):
        return "right-trigger" in self.downs or self.pressed in self.fire_lines

    def ally_at(self):
        u, f = self.unit(), self.foe
        n = max(run.flat(u, f), 0.01)
        return [u[0] + (f[0] - u[0]) / n, u[1] + (f[1] - u[1]) / n, u[2]]

    def read(self):
        FireWorld.read(self)
        if not self.firing() or self.t >= self.foe_until:
            return
        m, away = self.math, max(run.flat(self.eye, self.foe), 0.2)
        near = max(7.0, m.degrees(m.atan2(0.3, away)))
        tilt = m.degrees(m.atan2(self.foe[2] - self.eye[2], away))
        self.fired += 1
        if self.wall or abs(run.off(self.yaw, run.bearing(self.eye, self.foe))) > near or abs(tilt - self.pitch) > near:
            return
        self.told += 1
        k = 1 if self.foe_vital[1] > 0.0 else 0
        self.foe_vital[k] = max(0.0, self.foe_vital[k] - self.hit)
        if self.foe_vital[0] <= 0.0:
            self.foe_until, self.foe_gone = self.t, self.t


class FightWatcher(UnitWatcher):
    """UnitWatcher with a FightWorld's table of teams at peace, the
    vitality of its unit of another team, and its ally's place."""

    def value(self, spec):
        if spec[0] == run.TEAMS_AT_PEACE % (run.TEAMS_AT_PEACE_AT + 2):
            return self.world.peace
        return UnitWatcher.value(self, spec)

    def read_at(self, address, size):
        w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
        if idx == 2 and at == run.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 1.0, *w.foe_vital)
        if idx == 3 and at == run.UNIT_CENTRE and w.ally:
            return struct.pack("<3f", *w.ally_at())
        return UnitWatcher.read_at(self, address, size)


class ClimbWorld(FightWorld):
    """FightWorld whose weapon lifts the view by CLIMB degrees each read
    its trigger is held, and whose look stick turns it by the square of its
    way past the dead zone (the real level's of both)."""

    def __init__(self, *args, climb=1.2, **world):
        FightWorld.__init__(self, *args, **world)
        self.climb = climb

    def look_part(self, v):
        dead, whole = run.DEVICE_DEAD, run.DEVICE_DEFLECT
        return 0.0 if abs(v) <= dead else self.math.copysign(((abs(v) - dead) / (whole - dead)) ** 2 * whole, v)

    def read(self):
        FightWorld.read(self)
        if self.firing():
            self.pitch = min(85.0, self.pitch + self.climb)


class SquadWorld(FightWorld):
    """FightWorld whose script, once volume 9's wait has passed, waits
    until none of a squad lives (function 326's count at 0, function 13):
    the unit of another team is that squad; then for volume 12."""

    def living_wait(self):
        return self.waits == [12] and self.foe_gone is None

    def read(self):
        if self.living_wait():
            keep, self.waits = self.waits, []
            FightWorld.read(self)
            self.waits = keep
        else:
            FightWorld.read(self)

    def threads(self):
        if self.living_wait():
            return [(0x00280000, 40, 13, ("call", 13, None, [("call", 326, None, [("value", 5, 0x25)]), ("value", 5, 0)]),
                     0, [13, 21, 0])]
        return FightWorld.threads(self)


@check
def level_climb():
    """A weapon whose trigger is held lifts the view. The aim is
    lower by half of what the bursts before lifted it, the view is brought
    down with the trigger up and by as many reads as it needs, and no push
    that fires teaches how the look stick turns the view: more of the fire
    tells than without, and the enemy is gone sooner. A small error of the
    aim is taken away though the stick's turn grows with the square of its
    way."""
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=ClimbWorld, foe_until=1e9, fight=True, hit=0.03,
                                     foe=(0.5, 5.2, 1.0), limit=200.0, **kw)
    w, lv = go()
    keep = run.LEVEL_FIGHT_TILT, run.LEVEL_CLIMB_TRACK, run.LEVEL_CLIMB_MOST
    run.LEVEL_FIGHT_TILT, run.LEVEL_CLIMB_TRACK, run.LEVEL_CLIMB_MOST = run.DEVICE_TURN_READS, run.LEVEL_FIGHT_TRACK, 0.0
    try:
        w2, lv2 = go()
    finally:
        run.LEVEL_FIGHT_TILT, run.LEVEL_CLIMB_TRACK, run.LEVEL_CLIMB_MOST = keep
    assert w.foe_gone is not None and w.deaths == 0 and w.told >= 0.7 * w.fired and max(lv.climbs.values()) >= 4.0, (
        w.foe_gone, w.deaths, w.told, w.fired, lv.climbs)
    assert w2.told < 0.5 * w2.fired and (w2.foe_gone is None or w2.foe_gone > w.foe_gone + 10.0), (
        w2.foe_gone, w2.told, w2.fired)
    # what the pushes that fire teach: nothing, whatever way the view went meanwhile
    lv3 = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
    here = lambda up: {"point": [0.0, 0.0, 1.6], "unit centre": [0.0, 0.0, 1.0],
                       "direction": [run.math.cos(run.math.radians(up)), 0.0, run.math.sin(run.math.radians(up))]}
    was = lv3.pitch_rate, lv3.pitch_sign, lv3.pitch_deflect
    push = {"kind": "tilt", "note": "the level: x", "began": 1.0, "ended": 1.5, "line": None, "notes": 1, "reads": 6,
            "want": -20.0, "before": here(20.0)}
    lv3.judge(None, dict(push, fired=True), here(26.0), 2.0)
    assert (lv3.pitch_rate, lv3.pitch_sign, lv3.pitch_deflect) == was, (lv3.pitch_rate, lv3.pitch_sign)
    lv3.judge(None, push, here(8.0), 2.0)
    assert abs(lv3.pitch_rate - (0.5 * was[0] + 1.0)) < 0.01 and lv3.pitch_sign == was[1], lv3.pitch_rate
    # a big turn has the stick right over, whose rate is learnt apart from the usual one's
    fast = [q for q in lv.rows if "the fight, a turn" in q["what"] and re.search(r"\((\d+) degrees", q["what"]) and
            int(re.search(r"\((\d+) degrees", q["what"]).group(1)) >= run.LEVEL_TURN_FAST]
    assert fast and lv.turn_fast is not None and lv.turn_fast > 1.5 * lv.turn_rate, (len(fast), lv.turn_fast, lv.turn_rate)
    return "the enemy gone at %.0f s, %d of %d reads of fire told; without the rule %s, %d of %d" % (
        w.foe_gone, w.told, w.fired, "never" if w2.foe_gone is None else "at %.0f s" % w2.foe_gone, w2.told, w2.fired)


class SpunWorld(ClimbWorld):
    """ClimbWorld (its weapon lifting nothing) whose look stick, right over,
    turns the view 2.1 times as fast from its sixth read in a row on (
    the real level's)."""

    def __init__(self, *args, **world):
        ClimbWorld.__init__(self, *args, climb=0.0, **world)
        self.over = 0

    def look_part(self, v):
        return ClimbWorld.look_part(self, v) * (2.1 if abs(v) >= 0.99 and self.over > 5 else 1.0)

    def read(self):
        self.over = self.over + 1 if abs(self.sticks["right"][0]) >= 0.99 else 0
        ClimbWorld.read(self)


@check
def level_spin():
    """A turn with the look stick right over goes further than
    its length says, past 180 degrees for a long one. The turn's end the
    other way round is read as the long way, its later reads count more,
    and an enemy behind the unit is fired at after a turn or two; by the
    rule before, the unit swung past it again and again."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=SpunWorld, foe_until=1e9, fight=True, foe=(-1.4, 0.3, 1.0),
                           turn=-10.0, shield=0.03, body=0.01, limit=120.0)
    turns = [q for q in lv.rows if "the fight, a turn" in q["what"]]
    assert w.foe_gone is not None and w.deaths == 0 and len(turns) <= 3 and lv.turn_fast is not None and \
        6.0 <= lv.turn_fast <= 14.0, (w.foe_gone, len(turns), lv.turn_fast)

    def swings(late, turned):
        """The turns at an enemy that stands 138 degrees off until it is within 40, by one run's turns."""
        keep, run.LEVEL_FAST_LATE = run.LEVEL_FAST_LATE, late
        off_by, rate, n = 138.0, 7.5, 0
        try:
            while abs(off_by) >= run.LEVEL_TURN_FAST and n < 11:
                reads = max(1, min(run.LEVEL_FIGHT_TURN, int(round(run.fast_reads(off_by, rate)))))
                went = 10.7 * (min(reads, 5) + 2.1 * max(0, reads - 5)) * (1 if off_by > 0 else -1)
                got = run.off(0.0, went)
                rate = 0.5 * rate + 0.5 * turned(got, off_by, reads, rate) / run.fast_weight(reads)
                off_by, n = run.off(0.0, off_by - went), n + 1
        finally:
            run.LEVEL_FAST_LATE = keep
        return n
    now_, before = swings(run.LEVEL_FAST_LATE, run.fast_turned), swings(1.0, lambda got, want, reads, rate: abs(got))
    assert now_ <= 2 and before >= 11, (now_, before)
    assert run.fast_turned(-125.0, 130.0, 14, 8.9) == 235.0 and run.fast_turned(-10.0, 130.0, 4, 8.9) == 10.0 and \
        run.fast_turned(120.0, 130.0, 9, 10.0) == 120.0
    assert abs(run.fast_weight(14) - 23.9) < 1e-6 and abs(run.fast_reads(239.0, 10.0) - 14.0) < 1e-6 and \
        run.fast_reads(40.0, 10.0) == 4.0
    return "the enemy behind gone at %.0f s after %d turns; one 138 degrees off in view after %d, by the rule before not " \
        "after %d" % (w.foe_gone, len(turns), now_, before)


class RuleWorld(ClimbWorld):
    """ClimbWorld whose look stick turns the view by the game's own rule
    (run.LookRule) with settings made up here, slowed near the enemy; whose
    enemy walks round in a circle; whose pad drops waiting steps; and where
    a shot tells only on the enemy's own width. LATE: the camera
    is a picture's, renewed each LATE seconds only; the look itself is in the
    control record (RECORD: it can be read)."""

    CURVE, SIDE, UP, SPEED, AID = [0.0, 0.1, 0.25, 0.5, 1.0], [0.8, 0.5, 2.0], [0.5, 1.5], [120.0, 60.0], [0.4, 0.0]
    drops = True

    def __init__(self, *args, circle=0.8, pace=1.2, late=0.0, record=True, **world):
        ClimbWorld.__init__(self, *args, **world)
        self.late, self.record, self.picture = late, record, None
        self.rule = run.LookRule(self.CURVE, self.SIDE[0], (tuple(self.SIDE[1:]), tuple(self.UP)), tuple(self.SPEED))
        self.circle, self.pace, self.middle, self.look_held, self.first_told = circle, pace, list(self.foe), [0.0, 0.0], None
        self.dropped = 0

    def play(self, now, steps):
        got = []
        for step in steps:
            when = step[4] if len(step) > 4 and step[4] else "+0"
            if step[1] == "drop":
                self.dropped += len(self.queue)
                self.queue, self.wait = [], 0
                got.append(step[0])
                continue
            if when[-1] not in "rt" and float(when) > 0.0:
                step = tuple(step[:4]) + ("+%dr" % max(1, int(round(float(when) / self.FRAME))),)
            got += ClimbWorld.play(self, now, [step])
        return got

    def look_part(self, v):
        return 0.0

    def values(self):
        got = list(ClimbWorld.values(self))
        if self.late:
            if self.picture is None or self.t - self.picture[0] >= self.late - 1e-6:
                self.picture = (self.t, got[1])
            got[1] = self.picture[1]
        return got

    def aim_off(self):
        m, away = self.math, max(run.flat(self.eye, self.foe), 0.2)
        return (run.off(self.yaw, run.bearing(self.eye, self.foe)),
                m.degrees(m.atan2(self.foe[2] - self.eye[2], away)) - self.pitch)

    def read(self):
        a = self.pace / self.circle * self.t if self.circle else 0.0
        self.foe[0] = self.middle[0] + self.circle * self.math.cos(a)
        self.foe[1] = self.middle[1] + self.circle * self.math.sin(a)
        was, self.wall = self.foe_vital[0], True        # (what tells is worked out here)
        ClimbWorld.read(self)
        part = [max(0.0, abs(v) - run.LOOK_DEAD) / (1.0 - run.LOOK_DEAD) for v in self.sticks["right"]]
        big, small = max(part), min(part)
        once = (1.0 + (small / big) ** 2) ** 0.5 if big > 0.0 else 1.0
        by = once * once if small > 0.1 * once else once
        slow = 1.0 - self.AID[0] if max(abs(x) for x in self.aim_off()) <= 8.0 else 1.0
        turned = []
        for k, v in enumerate(part):
            v = min(1.0, v * by)
            turned.append(self.math.copysign(self.rule.turn(k, v, self.FRAME, self.look_held[k]) * slow if v > 0.0 else 0.0,
                                             self.sticks["right"][k]))
            self.look_held[k] = self.look_held[k] + self.FRAME if v >= self.rule.threshold else 0.0
        self.yaw = run.off(0.0, self.yaw - turned[0])
        self.pitch = max(-85.0, min(85.0, self.pitch + turned[1]))
        if self.firing() and self.t < self.foe_until:
            side, up = self.aim_off()
            away = max(run.flat(self.eye, self.foe), 0.2)
            if max(abs(side), abs(up)) <= self.math.degrees(self.math.atan2(0.25, away)) + 0.5:
                self.told += 1
                self.first_told = self.first_told or self.t
                k = 1 if self.foe_vital[1] > 0.0 else 0
                self.foe_vital[k] = max(0.0, self.foe_vital[k] - self.hit)
                if self.foe_vital[0] <= 0.0 < was:
                    self.foe_until, self.foe_gone = self.t, self.t


class RuleWatcher(FightWatcher):
    """FightWatcher with a RuleWorld's look settings."""

    def value(self, spec):
        w, name = self.world, spec[0]
        got = {run.LOOK_COUNT: len(w.CURVE), run.LOOK_SIDE: w.SIDE, run.LOOK_UP: w.UP, run.LOOK_SPEED: w.SPEED,
               run.LOOK_HELP: w.AID, run.LOOK_AT_NOW: w.look_held}
        got.update((run.LOOK_POINT % (4 * k), v) for k, v in enumerate(w.CURVE))
        got[run.LOOK_FACING] = [w.math.radians(w.yaw), w.math.radians(w.pitch)] if w.record else None
        return got[name] if name in got else FightWatcher.value(self, spec)


@check
def level_look_rule():
    """The fight's aim by the game's own rule for the look
    stick. The rule turns the view by what a push was made for, on one axis
    and on both; it is not used where a setting is not read or the pad
    cannot drop a waiting step; at an enemy that walks round, the first shot
    that tells comes sooner and more of the fire tells than by the pushes one
    after another, and the enemy is gone sooner; the push after it lets the
    trigger and the stick go; a weapon fired pull by pull is pulled on over
    the pushes made again; and no grenade is thrown meanwhile. With a camera
    renewed only by a drawn picture the look itself is read (from the
    control record): without that the view swings past the enemy for good."""
    w = RuleWorld([0.0, 0.0, 1.6], {}, (9,))
    rule = run.LookRule.read(lambda q: RuleWatcher(w).value((q,)))
    assert rule is not None and rule.near == 0.6 and rule.curve == w.CURVE, rule
    for side, up in ((40.0, 0.0), (-7.0, 3.0), (90.0, -12.0), (2.0, 30.0)):
        v, long = rule.push(side, up, run.LOOK_LEAST)
        got = [run.math.copysign(rule.turn(k, abs(v[k]), long), v[k]) if v[k] else 0.0 for k in (0, 1)]
        assert abs(got[0] - side) < 0.3 and abs(got[1] - up) < 0.3 and long >= run.LOOK_LEAST, (side, up, v, long, got)
    x, y = rule.stick(0.5, -0.5)
    assert abs(x + y) < 1e-9 and abs((x - run.LOOK_DEAD) / (1.0 - run.LOOK_DEAD) - 0.25) < 1e-6, (x, y)
    assert run.LookRule.read(lambda q: None) is None and run.LookRule.read(
        lambda q: [0.0, 0.0] if q == run.LOOK_SPEED else RuleWatcher(w).value((q,))) is None
    keep = DeviceWorld.FRAME, run.LEVEL_LOOK_RULE
    got = []
    try:
        DeviceWorld.FRAME = 0.05
        for on in (True, False):
            run.LEVEL_LOOK_RULE = on
            got.append(fire_world_run(watcher=RuleWatcher, kind=RuleWorld, foe_until=1e9, fight=True, hit=0.02, climb=0.4,
                                      foe=(0.5, 5.2, 1.0), reach=5.0, shield=0.05, body=0.02, limit=120.0, read_every=0.1))
    finally:
        DeviceWorld.FRAME, run.LEVEL_LOOK_RULE = keep
    (a, la), (b, lb) = got
    began = [lv.summary()["vitality"]["fights"][0]["run second"] for lv in (la, lb)]
    first = [w.first_told - s if w.first_told else 1e9 for w, s in zip((a, b), began)]
    part = [w.told / max(1.0, float(w.fired)) for w in (a, b)]
    gone = [w.foe_gone - s if w.foe_gone else 1e9 for w, s in zip((a, b), began)]
    assert la.problem is None and a.deaths == 0 and la.tracks[0] > 20 and not lb.tracks[0], (la.problem, a.deaths, la.tracks)
    assert gone[0] < 0.7 * gone[1] and part[0] > part[1] and first[0] <= first[1], (gone, part, first, la.tracks)
    assert "right-trigger" not in a.downs and abs(a.sticks["right"][0]) < 0.01 and not la.tracked and \
        [p[0] for p in a.passed] == [9, 12], (a.downs, a.sticks, a.passed)
    text = "\n".join(run.level_text(dict(la.summary(), rows=la.rows)))
    assert "the view kept on an enemy" in text and "by the game's look rule" in text, text
    # a camera that is only a picture's, renewed each 0.7 s: by the look itself, from the control record, the enemy is
    # gone as soon; by the camera the view swings past it for good
    old = []
    try:
        DeviceWorld.FRAME = 0.05
        for record in (True, False):
            old.append(fire_world_run(watcher=RuleWatcher, kind=RuleWorld, foe_until=1e9, fight=True, hit=0.02, climb=0.4,
                                      foe=(0.5, 5.2, 1.0), reach=5.0, shield=0.05, body=0.0, limit=60.0, read_every=0.1,
                                      late=0.7, record=record))
    finally:
        DeviceWorld.FRAME = keep[0]
    (c, lc), (e, le) = old
    late = c.foe_gone - lc.summary()["vitality"]["fights"][0]["run second"] if c.foe_gone else 1e9
    assert late <= gone[0] + 1.0 and lc.tracks[1] > 0.7 * lc.tracks[0], (late, gone, lc.tracks)
    assert e.foe_gone is None and le.tracks[1] < 0.1 * le.tracks[0], (e.foe_gone, le.tracks)
    assert lc.look_now() is not None and le.look_now() is None, (lc.look_now(), le.look_now())
    # pull by pull: the pulls keep their times though the lines are made again
    lv, sent, a.record = la, [], False      # (the view is the one given here)
    pad = type("Pad", (), {"drops": True, "made_lines": {}})()
    view = type("View", (), {"inverted": False, "frame_time": 0.03,
                             "_step": lambda self, pad, now, steps, note: (sent.append(steps), list(range(len(steps))))[1]})()
    o = {"index": 2, "at": [5.0, 0.0, 1.0], "distance": 5.0, "body": 1.0, "shield": 0.0}
    here = {"point": [0.0, 0.0, 1.0], "direction": [1.0, 0.0, 0.0], "second": 50.0}
    # (a weapon that gives a shot a pull is pulled again sooner than one that fires a burst)
    for quick, least, most in ((True, 0.22, 0.32), (False, 0.38, 0.49)):
        lv.fight = {"note": {}, "fired": {}, "quick": quick}
        del sent[:]
        for k in range(12):
            lv.vital_at, here["second"] = 50.0 + 0.1 * k, 50.0 + 0.1 * k
            lv.track_step(view, pad, 1000.0 + 0.1 * k, 50.0 + 0.1 * k, here, o, True, True, lambda *q, **kw: True, None)
        pulled, is_down = [], False
        for k, steps in enumerate(sent):
            at = 0.0
            assert steps[0] == ("drop", []), steps
            for q in steps:
                at += float(q[2]) if len(q) > 2 else 0.0
                if q[0] in ("down", "up") and at < 0.1:         # (made before the next read's drop)
                    if q[0] == "down" and not is_down:
                        pulled.append(round(0.1 * k + at, 2))
                    is_down = q[0] == "down"
        apart = [round(q - p, 2) for p, q in zip(pulled, pulled[1:])]
        assert len(apart) >= 2 and all(least <= x <= most for x in apart), (quick, pulled, apart)
    # a grenade: not while the view is kept so and there is something to fire
    o.update(shield=1.0)
    lv.others, lv.grenades, lv.threw_at = [dict(o, peace=False)], 2, None
    assert lv.may_throw(o, [o], {}, 60.0, False) and not lv.may_throw(o, [o], {}, 60.0, True)
    first = lv.untrack()
    assert [q[0] for q in first] == ["drop", "up", "stick"] and not lv.untrack(), first
    return "the enemy gone in %.1f s (%s by one push after another); %d%% of the fire told, %d%% by the pushes; on it at %d of " \
        "%d reads" % (gone[0], "never" if gone[1] > 1e6 else "%.1f s" % gone[1], 100 * part[0], 100 * part[1], la.tracks[1],
                      la.tracks[0])


@check
def level_hunt():
    """A stand whose script waits until none of a squad lives.
    From LEVEL_HUNT_AFTER seconds on the unit walks to the nearest enemy
    on its floor, the fight does the rest, the wait passes and the next
    volume is walked to; with the fight off it stands to the end; an
    enemy beyond the leash is let be; so is one no push brings nearer,
    though every push moves the unit, and for longer each time;
    and with two scripts at one volume, the squad the second waits for is
    hunted while the first asks for nothing a stand can give;
    and a squad's end goes before a wait far off with no way."""
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, **kw)
    w, lv = go(fight=True, foe=(3.0, 10.5, 1.0), limit=300.0)
    s = lv.summary()["vitality"]
    assert w.foe_gone is not None and [p[0] for p in w.passed] == [9, 12] and w.deaths == 0, (
        w.foe_gone, w.passed, s["hunts"], s["fights"], [r["what"] for r in lv.rows][-12:])
    hunts = s["hunts"]
    assert len(hunts) == 1 and hunts[0]["pushes"] >= 2 and hunts[0]["ended"] and \
        hunts[0]["run second"] >= w.passed[0][1] + run.LEVEL_HUNT_AFTER - 2.0, hunts
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "a walk to the enemies a script waits for" in text and "to the nearest enemy" in text, text
    w2, lv2 = go(fight=False, foe=(3.0, 10.5, 1.0), limit=200.0)
    assert [p[0] for p in w2.passed] == [9] and not lv2.summary()["vitality"]["hunts"], w2.passed
    # (a shorter leash: with the fight's whole range in such a stand the usual one reaches it)
    leash, run.LEVEL_HUNT_LEASH = run.LEVEL_HUNT_LEASH, 5.0
    try:
        w3, lv3 = go(fight=True, foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=200.0)
    finally:
        run.LEVEL_HUNT_LEASH = leash
    h3 = lv3.summary()["vitality"]["hunts"]
    assert [p[0] for p in w3.passed] == [9] and h3 and h3[0]["let be"] >= 1 and \
        run.flat(w3.unit(), (3.0, 2.0)) <= 5.0 + 1.5, (w3.passed, h3, w3.unit())

    class StrengthWorld(SquadWorld):
        """The wait is for the group's vitality at 0.35 or under (
        script 373): function 18 on function 328."""

        def threads(self):
            return [(0x00280000, 40, 18, ("call", 18, None, [("call", 328, None, [("value", 5, 0x25)]),
                                                             ("value", 7, 0x3eb33333)]), 0, [18, 21, 0])
                    if t[2] == 13 and t[1] == 40 else t for t in SquadWorld.threads(self)]
    w6, lv6 = fire_world_run(watcher=FightWatcher, kind=StrengthWorld, foe_until=1e9, fight=True, foe=(3.0, 10.5, 1.0),
                             limit=300.0)
    assert [p[0] for p in w6.passed] == [9, 12] and lv6.summary()["vitality"]["hunts"], (w6.passed, lv6.hops)

    class TwoWorld(SquadWorld):
        """Two scripts wait for volume 9: once it has passed,
        the one the answer goes for (40) waits on the level's structure
        index for good, the other (44) until none of the squad lives, then
        for volume 12."""

        def threads(self):
            got = SquadWorld.threads(self)
            other = [(0x002c0001, 44) + t[2:] for t in got if t[1] == 40]
            if self.waits == [12] or not self.waits:
                got = [t for t in got if t[1] != 40] + [
                    (0x00280000, 40, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)]), 0,
                     [13, 21, 0])]
            return got + other
    w5, lv5 = fire_world_run(watcher=FightWatcher, kind=TwoWorld, foe_until=1e9, fight=True, foe=(3.0, 10.5, 1.0),
                             limit=300.0)
    s5 = lv5.summary()
    assert w5.foe_gone is not None and [p[0] for p in w5.passed] == [9, 12] and \
        [h["ended"] is not None for h in s5["vitality"]["hunts"]] == [True] and \
        [t["script"] for t in s5["stands"]] == [44] and \
        [r for r in lv5.rows if "script 44, at volume 9's wait before, waits for a squad's end" in r["what"]], (
            w5.foe_gone, w5.passed, s5["stands"], [r["what"] for r in lv5.rows][-12:])

    class FarWorld(SquadWorld):
        """Set back into the last fight: script 44 waits for a
        volume 60 away that was left behind, with no way to it, script 40
        for the squad's end and then for volume 12."""

        def __init__(self, start, boxes, waits, **world):
            boxes = dict(boxes)
            boxes[14] = ((0.0, -60.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)
            SquadWorld.__init__(self, start, boxes, waits[1:], **world)

        def threads(self):
            return SquadWorld.threads(self) + [
                (0x002c0001, 44, 34, ("call", 34, None, [("value", 5, 14), ("call", 500, None, [])]), 0, [34, 21, 0])]

    w7, lv7 = fire_world_run(watcher=FightWatcher, kind=FarWorld, foe_until=1e9, fight=True, foe=(0.0, 8.5, 1.0),
                             shield=0.1, limit=200.0)
    assert w7.foe_gone is not None and [p[0] for p in w7.passed] == [12] and \
        [t["script"] for t in lv7.summary()["stands"]][:1] == [40], (
            w7.foe_gone, w7.passed, [r["what"] for r in lv7.rows][:12])

    class AwayWorld(SquadWorld):
        """An enemy that stays 7.5 from the unit, whatever it does: out of
        the fight's range (one within it is shot at)."""

        def read(self):
            SquadWorld.read(self)
            u = self.unit()
            self.foe = [u[0], u[1] + 7.5, u[2]]
    w4, lv4 = fire_world_run(watcher=FightWatcher, kind=AwayWorld, foe_until=1e9, fight=True, limit=260.0, shield=0.0,
                             foe_shield=0.0)
    h4 = lv4.summary()["vitality"]["hunts"]
    assert h4 and h4[0]["let be"] >= 2 and h4[0]["pushes"] <= (h4[0]["let be"] + 1) * run.LEVEL_HUNT_STALE and \
        list(lv4.hunt_times.values()) == [h4[0]["let be"]], (h4, lv4.hunt_times)
    return "volume 9's wait, then the squad's end at %.0f s after %d pushes to it from %.0f s on, volume 12 at %.0f s; " \
        "the fight off: stood; beyond the leash: let be; one that comes no nearer: let be %d times in %d pushes; " \
        "the second script's squad gone at %.0f s; before a wait 60 away at %.0f s" % (
            w.foe_gone, hunts[0]["pushes"], hunts[0]["run second"], w.passed[1][1], h4[0]["let be"], h4[0]["pushes"],
            w5.foe_gone, w7.foe_gone)


@check
def level_door_hunt():
    """A script that waits, with the player in a volume, for the door behind to shut: an enemy in the door's reach holds it
    open. After DOOR_HUNT_AFTER seconds in the box the enemy is gone for and the wait passes, the unit in the box again;
    with nobody in the door's reach, or the fight off, the unit stands. Who holds the door is told as the game tells it: a
    unit whose sphere meets the door's and that is not marked dead, whatever is left of its body."""
    class ShutWorld(SquadWorld):
        """Volume 9's wait passes once the unit is in its box and the enemy at the door is gone."""
        def read(self):
            keep = list(self.waits)
            SquadWorld.read(self)
            if keep[:1] == [9] and self.waits[:1] != [9] and self.foe_gone is None:
                self.waits = keep
                self.passed = [q for q in self.passed if q[0] != 9]
    keep = run.LevelAnswer.read_doors, run.LevelAnswer.door_holders
    by = [1]

    def read_doors(self, second):
        self.doors_near = {5: {"index": 5, "second": second, "centre": [3.0, 9.0, 1.3], "away": 5.0, "radius": 1.5, "open": 1.0,
                               "state": "open", "flags": 1, "front": True, "others": by[0]}}
        self.door_states = {5: "open"}
        return self.doors_near
    def holders(self, door):
        return [{"index": 2, "kind": 0, "body": 1.0, "peace": False, "from door": 1.6}][:by[0]]
    got = {}
    try:
        run.LevelAnswer.read_doors, run.LevelAnswer.door_holders = read_doors, holders
        for name, n, fight in (("held", 1, True), ("nobody", 0, True), ("no fight", 1, False)):
            by[0] = n
            got[name] = fire_world_run(watcher=FightWatcher, kind=ShutWorld, foe_until=1e9, fight=fight, foe=(3.0, 10.5, 1.0),
                                       shield=0.0, limit=200.0 if name == "held" else 120.0)
    finally:
        run.LevelAnswer.read_doors, run.LevelAnswer.door_holders = keep
    (w, lv), rows = got["held"], [r["what"] for r in got["held"][1].rows]
    begun = [r["run second"] for r in lv.rows if "left, 1.60 from the door): gone for" in r["what"]]
    assert w.foe_gone is not None and w.passed and w.passed[0][0] == 9 and len(begun) == 1, (w.foe_gone, w.passed, rows[-14:])
    assert any("in volume 9's box and the wait goes on, a door (object 5) 5.00 away held open by object 2 (kind 0, an enemy" in q
               for q in rows), rows
    for name in ("nobody", "no fight"):
        w2, lv2 = got[name]
        assert w2.foe_gone is None and not w2.passed and not any("gone for" in r["what"] for r in lv2.rows), (name, w2.passed)

    # who holds it: (index, kind, where, its sphere, its body, its team, marked dead)
    units = [(1, 0, 0.5, 0.5, 1.0, 0, 0), (2, 0, 1.9, 0.5, 0.0, 3, 0), (3, 0, 0.6, 0.5, 0.0, 3, 4), (4, 0, 2.1, 0.5, 1.0, 3, 0),
             (6, 1, 2.8, 1.5, 1.0, 1, 0)]

    class Near:
        def objects(self, kinds=(0, 1)):
            return [(i, kind, i * 0x1000) for i, kind, *_ in units]

        def read_at(self, address, size):
            i, kind, at, radius, body, team, dead = next(q for q in units if q[0] == address // 0x1000)
            raw = bytearray(0x200)
            struct.pack_into("<4f", raw, run.UNIT_CENTRE, at, 0.0, 0.0, radius)
            struct.pack_into("<f", raw, run.OBJECT_VITALITY + 8, body)
            struct.pack_into("<H", raw, run.UNIT_DEAD, dead)
            struct.pack_into("<h", raw, run.OBJECT_TEAM, team)
            return bytes(raw[address % 0x1000:address % 0x1000 + size])
    lv.watcher, lv.vital = Near(), {"team": 1}
    lv.watch_value = lambda spec: 1 if spec == run.PLAYER_UNIT_HANDLE else 0b10
    who = lv.door_holders({"centre": [0.0, 0.0, 0.0], "radius": 1.5})
    assert [(o["index"], o["body"], o["peace"]) for o in who] == [(2, 0.0, False), (6, 1.0, True)], who
    # one with nothing left of its body is an enemy to the fight only while it is to be struck
    o = {"index": 2, "kind": 0, "peace": False, "body": 0.0, "distance": 2.0, "height": 0.0}
    lv.let_be, lv.finish = {}, set()
    assert not lv.enemy(o)
    lv.finish = {2}
    assert lv.enemy(o)
    return "in the box, after the enemy from %.0f s, it is gone at %.0f s, the wait passes at %.0f s" % (
        begun[0], w.foe_gone, w.passed[0][1])


@check
def level_leave_door():
    """The player's own unit holds a door open whose shutting the script waits for: the walk ends just inside the volume, in
    the door's reach. The unit goes on into the box, to the first place out of reach, the door shuts and the wait passes;
    without the rule it stands there."""
    door = [3.0, 0.4, 1.3]

    class OwnWorld(FireWorld):
        """Volume 9's wait passes once the unit is in its box and out of the door's reach for 2 s."""
        clear = None

        def read(self):
            keep = list(self.waits)
            FireWorld.read(self)
            if run.math.dist(self.unit(), door) <= 1.9:
                self.clear = None
            elif self.clear is None:
                self.clear = self.t
            if keep[:1] == [9] and self.waits[:1] != [9] and (self.clear is None or self.t - self.clear < 2.0):
                self.waits = keep
                self.passed = [q for q in self.passed if q[0] != 9]

    class OwnWatcher(UnitWatcher):
        def read_at(self, address, size):
            if address & 0xffff == run.UNIT_CENTRE + 12 and size == 4:
                return struct.pack("<f", 0.4)
            return UnitWatcher.read_at(self, address, size)
    keep = run.LevelAnswer.read_doors, run.DOOR_LEAVES

    def read_doors(self, second):
        self.doors_near = {5: {"index": 5, "second": second, "centre": door, "away": 2.0, "radius": 1.5, "open": 1.0,
                               "state": "open", "flags": 1, "front": True, "others": 0}}
        self.door_states = {5: "open"}
        return self.doors_near
    boxes = {9: ((3.0, 3.0, 0.8), 0.0, (1.0, 2.6, 2.0), 0xffff), 12: ((-2.0, 6.0, 0.8), 0.0, (1.2, 0.8, 2.0), 0xffff)}
    got = []
    try:
        run.LevelAnswer.read_doors = read_doors
        for most in (run.DOOR_LEAVES, 0):
            run.DOOR_LEAVES = most
            got.append(fire_world_run(watcher=OwnWatcher, kind=OwnWorld, boxes=boxes, foe=(50.0, 50.0, 1.0), limit=120.0))
    finally:
        run.LevelAnswer.read_doors, run.DOOR_LEAVES = keep
    (w, lv), (w2, lv2) = got
    assert w.passed and w.passed[0][0] == 9 and 1 <= lv.leaves[lv.passed[0]]["pushes"] <= run.DOOR_LEAVES, (
        w.passed, lv.leaves, w.unit(), [r["what"] for r in lv.rows][-8:])
    assert not w2.passed and lv2.state == "inside" and not any(q["pushes"] for q in lv2.leaves.values()), (w2.passed, lv2.state, w2.unit())
    return "volume 9's wait passed at %.0f s after %d pushes on into it; without them it stood for good" % (
        w.passed[0][1], lv.leaves[lv.passed[0]]["pushes"])


@check
def level_saved_wait():
    """A wait the game's save has passed already. A run begun
    (or set back) past volume 9's wait, its script waiting for the end of
    a squad that only comes once the unit is at the end of the way on
    (an "onward" line): the volume whose box holds the unit counts as
    passed, the way on is walked, and the squad's end and the next volume
    follow. Outside that box, without the line, or with a script waiting
    for the volume, nothing is counted."""
    class BehindWorld(SquadWorld):
        """The squad behind a door: none of its units is there until the
        player's unit has been at the way's end."""

        def __init__(self, start, boxes, waits, **world):
            SquadWorld.__init__(self, start, boxes, waits, **world)
            self.waits, self.opened, self.behind = [12], None, None
            self.eye[:2] = at

        def read(self):
            if self.opened is None:
                self.behind = self.behind or self.foe
                self.foe = [60.0, 60.0, 1.0]
                if run.flat(self.unit(), (0.5, 4.5)) <= 0.8:
                    self.opened, self.foe = self.t, self.behind
            SquadWorld.read(self)

    def go(place, rules={9: (25, 20.0)}):
        at[:] = place
        return fire_world_run(watcher=FightWatcher, kind=BehindWorld, foe_until=1e9, fight=True, foe=(0.0, 7.5, 1.0),
                              foe_shield=0.0, shield=0.0, limit=260.0, ways={
                                  "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                  "avoid": {}, "onwards": rules, "ways": {25: [[3.0, 2.5, 0.0], [2.0, 3.5, 0.0],
                                                                  [0.5, 4.5, 0.0]]}})
    at = [3.0, 2.0]
    w, lv = go([3.0, 2.0])
    told = [r for r in lv.rows if "the save had passed that wait" in r["what"]]
    assert len(told) == 1 and "in volume 9's box" in told[0]["what"] and w.opened is not None and \
        w.foe_gone is not None and [p[0] for p in w.passed] == [12] and lv.summary()["stands"][0]["onward"] == 25, (
            told, w.opened, w.foe_gone, w.passed, [r["what"] for r in lv.rows][-12:])
    for place, rules in (([0.0, 0.0], {9: (25, 20.0)}), ([3.0, 2.0], {})):
        w2, lv2 = go(place, rules)
        assert w2.opened is None and not w2.passed and not [r for r in lv2.rows if "had passed" in r["what"]], (
            place, rules, w2.opened, w2.passed)
    return "counted at %.0f s, the way on walked, the squad there from %.0f s and gone at %.0f s, volume 12 at %.0f s" % (
        told[0]["run second"], w.opened, w.foe_gone, w.passed[0][1])


@check
def level_doors():
    """The doors near the unit, read as the game's machine
    update keeps them: how far open, the flags, on which side the unit
    stands, who else is within its radius; a row each time a door's state
    changes; a machine that is no door is left out, a door out of reach
    counted with no rows; the report says what the flags mean."""
    # the tables the doors are read through have their addresses with no watch that names one (one run read
    # no door: only a watch's own were looked up); a map that lacks one is no fault
    import tempfile
    with scratch_folder() as d:
        path = os.path.join(d, "image.map")
        with open(path, "w") as f:
            f.write("".join(" 0001:0000%04x       ?%s@@3PAXA       00%06x     a.obj\n" % (16 * k, name, 0x402000 + 16 * k)
                            for k, name in enumerate(["g_object_headers", "g_tag_instances"])))
        w = run.Watcher(os.path.join(d, "image.exe"), path, [])
    assert w.addresses == {"g_object_headers": 0x402000, "g_tag_instances": 0x402010} and not w.missing(), (w.addresses, w.missing())

    class DoorWatcher(FightWatcher):
        """FightWatcher with four machines: the door at 1.5 3.0 (it opens
        at 60 s, is open from 62 s, shuts at 80 s and is shut from 82 s),
        one with no flags, a machine of another type and a far door."""
        MACHINES = {20: ([1.5, 3.0, 1.0], 0, 9), 21: ([3.0, 3.0, 1.0], 0, 0), 22: ([2.0, 2.0, 1.0], 1, 0),
                    23: ([30.0, 30.0, 1.0], 0, 0)}

        def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
            if tuple(types) == (run.OBJECT_MACHINE,):
                return [(k, run.OBJECT_MACHINE, 0x1000000 * k) for k in sorted(self.MACHINES)]
            return FightWatcher.objects(self, types, most)

        def record(self, step, handle):
            assert step == "!", step
            return 0x80000000 + 0x1000 * (handle & 0xffff)

        def read_at(self, address, size):
            if address >= 0x80000000:
                k, at = (address - 0x80000000) >> 12, address & 0xfff
                return {run.MACHINE_DEFINITION["type"]: struct.pack("<h", self.MACHINES[k][1]),
                        run.MACHINE_DEFINITION["radius"]: struct.pack("<f", 0.0 if k == 21 else 2.5),
                        run.MACHINE_DEFINITION["seconds"]: struct.pack("<f", 3.0)}[at]
            if address < 0x1000000:
                return FightWatcher.read_at(self, address, size)
            k, t = address >> 24, self.world.t
            place, _, flags = self.MACHINES[k]
            open_, moving = (0.0, 0.0) if k != 20 or t < 60.0 or t >= 82.0 else (0.5, 0.5) if t < 62.0 else \
                (1.0, 0.0) if t < 80.0 else (0.5, -0.5)
            raw, a = bytearray(run.MACHINE_SIZE), run.MACHINE_AT
            struct.pack_into("<i", raw, a["definition"], 0x00070000 + k)
            struct.pack_into("<3f", raw, a["centre"], *place)
            struct.pack_into("<f", raw, a["radius"], 0.7)
            struct.pack_into("<3f", raw, a["forward"], 0.0, -1.0, 0.0)
            struct.pack_into("<2f", raw, a["open"], open_, moving)
            struct.pack_into("<I", raw, a["flags"], flags)
            assert size == len(raw), size
            return bytes(raw)
    w, lv = fire_world_run(watcher=DoorWatcher, kind=FightWorld, foe_until=-1.0, fight=True, limit=120.0,
                           ways={"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {}})
    doors = dict((str(d["object"]), d) for d in lv.summary()["doors"])
    assert sorted(doors) == ["20", "21", "23"] and not doors["23"]["rows"] and doors["20"]["flags"] == 9 and doors["20"]["radius"] == 2.5 and \
        doors["21"]["radius"] == 0.7 and doors["20"]["faces"] == -90.0, doors
    states = [(r[1], round(r[0])) for r in doors["20"]["rows"]]
    assert [q for q, _ in states] == ["shut", "opening", "open", "shutting", "shut"] and \
        all(abs(t - at) <= 1 for (_, t), at in zip(states[1:], (60, 62, 80, 82))), states
    assert [r[1] for r in doors["21"]["rows"]] == ["shut"] and doors["20"]["rows"][0][4] == "front", doors
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "does not open by itself, shut to a player's unit on its front side; flags 0x9" in text and \
        "opens by itself to any unit; flags 0x0" in text and \
        "The level's doors read: 3; 1 do not open by themselves, 0 stay shut" in text and "2 came near" in text, text
    return "3 doors of 4 machines, 2 of them near, one's 5 states in turn, flags and side told"


@check
def level_struck():
    """Who struck the unit last, by the game's own record in the
    unit, read once more after its death through the handle it had, and told
    with the death; a record of nothing is told as nothing."""
    class Struck(UnitWatcher):
        gone, record = False, [(900, 0.4, 0x00090002, -1), (960, 2.5, 0x000a0003, -1), (-1, 0.0, -1, -1), (30, 0.1, 0x00050001, 0)]

        def value(self, spec):
            return -1 if self.gone and spec[0] == run.PLAYER_UNIT_HANDLE else UnitWatcher.value(self, spec)

        def read_at(self, address, size):
            if address == 0x20000 + run.UNIT_STRIKES:
                return b"".join(struct.pack("<ifii", *q) for q in self.record)
            if address & 0xffff == 0:
                return struct.pack("<I", 0xe1230000 + (address >> 16))
            if self.gone and address == 0x20000 + run.OBJECT_VITALITY:
                return struct.pack("<4f", 1.0, 1.0, 0.0, 0.0)
            return UnitWatcher.read_at(self, address, size)

    def ended(record=None):
        w, lv = fire_world_run(watcher=Struck, retreat=False, limit=40.0)
        if record is not None:
            lv.watcher.record = record
        lv.deaths = []
        lv.vital_at = None
        lv.read_vitals(50.0)
        lv.watcher.gone, lv.fresh_before = True, 60.0
        lv.read_vitals(52.0)
        lv.note_death(54.0, 1)
        lv.watcher.gone = False
        return lv, lv.deaths[-1]
    lv, d = ended()
    s = d["struck"]
    assert s["after"] and s["body"] == 0.0 and [(q["index"], q["ago"]) for q in s["by"]] == [(3, 0), (2, 60), (1, 930)] and \
        s["by"][0]["kind"] == 1 and s["by"][0]["amount"] == 2.5 and s["by"][2]["itself"] and s["by"][0]["definition"] == 4, s
    text = "\n".join(run.vitality_text(dict(lv.summary()["vitality"], deaths=[d])))
    assert "hurt last by a vehicle 3 (definition 0x4) 2.0 away of its own side 2.50 in all, " in text and "itself or its fall" in text \
        and "2.0 s before" in text, text
    lv, d = ended([(-1, 0.0, -1, -1)] * 4)
    assert d["struck"]["by"] == [] and "hurt last" not in "\n".join(run.vitality_text(dict(lv.summary()["vitality"], deaths=[d]))), d
    return "a vehicle's stroke of 2.5 read after the death, an enemy's 2 s before it, the unit's own; an empty record told as none"


@check
def level_rest_in_fire():
    """A place to rest that is in an enemy's fire. After a set back
    to one the unit walks on with the first hit: by the rule before it stood
    there for its shield and was lost, again and again. And a retreat whose
    shield has not risen for LEVEL_RETREAT_FILL seconds goes further back or
    on, not after LEVEL_RETREAT_MOST."""
    go = lambda **kw: fire_world_run(foe_until=1e9, **kw)
    here = dict(foe=(-1.2, -1.0, 1.0), reach=2.6, shield=0.15, body=0.2, back_at=45.0, limit=200.0)
    w, lv = go(**here)
    quiet, step = run.LevelAnswer.read_vitals, run.LEVEL_RETREAT_FILL

    def unhit(self, second):
        got = quiet(self, second)
        if self.back_rest is not None:
            self.hit_at = None              # (as if a hit did not end the rest)
        return got
    run.LevelAnswer.read_vitals = unhit
    try:
        w2, lv2 = go(**here)
    finally:
        run.LevelAnswer.read_vitals = quiet
    assert w.deaths == 0 and [p[0] for p in w.passed] == [9, 9, 12] and w2.deaths >= 2, (w.deaths, w.passed, w2.deaths,
                                                                                        w2.passed)
    rest = lv.summary()["vitality"]["stands after a set back"]
    assert rest and rest[0][1] - rest[0][0] <= 5.0, rest
    # a retreat everywhere in reach: the shield low, the body whole
    there = dict(foe=(1.0, 3.0, 1.0), reach=60.0, shield=0.05, body=0.0, limit=200.0)
    w3, lv3 = go(**there)
    run.LEVEL_RETREAT_FILL = 1e9
    try:
        w4, lv4 = go(**there)
    finally:
        run.LEVEL_RETREAT_FILL = step
    told = [r["what"] for r in lv3.rows if "has not risen" in r["what"]]
    assert told and not [r for r in lv4.rows if "has not risen" in r["what"]], told
    assert [p[0] for p in w3.passed] == [p[0] for p in w4.passed] == [9, 12] and w3.passed[-1][1] < w4.passed[-1][1] - 15.0, (
        w3.passed, w4.passed)
    return "rested %.0f s after the set back, 0 lives lost (%d by the rule before); a shield that did not rise: there at %.0f s, " \
        "not %.0f" % (rest[0][1] - rest[0][0], w2.deaths, w3.passed[-1][1], w4.passed[-1][1])


@check
def level_fight():
    """The fight: with an enemy near, or in range once the
    unit was hit, the view is turned at it and the trigger held in bursts
    until it is gone, and the walk goes on, without a death where the
    answer that only walks has them; a unit whose team is at peace with
    the player's by the level's table is no enemy, whatever its team; an
    enemy no burst tells on (a wall between) is let be and the walk goes
    on; nothing is fired past a unit at peace that stands in the line; no
    fight with it off; the report says each."""
    fight = lambda **kw: fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, **kw)
    w, lv = fight(fight=True)
    s = lv.summary()["vitality"]
    got = s["fights"]
    assert w.foe_gone is not None and w.deaths == 0 and [p[0] for p in w.passed] == [9, 12], (
        w.foe_gone, w.deaths, w.passed, got)
    assert got and sum(f["gone"] for f in got) == 1 and sum(f["bursts"] for f in got) >= 3 and \
        all(f["ended"] for f in got) and w.told >= 0.8 * w.fired, (got, w.told, w.fired)
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "1 enemies gone" in text and "fight at" in text and "a burst at" in text, text
    # the same level with the fight off, the unit of another team there for good
    w2, lv2 = fight(fight=False, retreat=False)
    assert w2.deaths >= 1 and w2.fired == 0 and not lv2.summary()["vitality"]["fights"], (w2.deaths, w2.fired)
    a = type("View", (), {"inverted": False, "frame_time": 0.0})()
    # units at touching distance before any wait is gone for (the real
    # level's opening scene, its teams not yet set): no fight until then
    lv6, pushes = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w2, 2.0),
                                  FightWatcher(w2)), []
    lv6._push = lambda *args, **kw: pushes.append(args[6])
    lv6.vital = {"second": 10.0, "body": 1.0, "shield": 1.0, "max shield": 1.0, "place": None}
    lv6.others = [{"distance": 0.5, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False,
                   "height": 0.0, "at": [0.5, 0.0, 1.0], "body": 1.0, "shield": 0.0}]
    here = {"unit centre": [0.0, 0.0, 1.0], "point": [0.0, 0.0, 1.6], "direction": [1.0, 0.0, 0.0], "second": 10.0}
    lv6.last_second = 10.0
    assert not lv6.fight_step(a, None, 10.0, 10.0, here) and not pushes and not lv6.fights, pushes
    lv6.hops = [{"index": 27}]
    # one whose body is held just above none is no enemy to fight
    lv6.others[0]["body"] = 0.001
    assert not lv6.enemies() and not lv6.fight_step(a, None, 10.0, 10.0, here) and not pushes, pushes
    lv6.others[0]["body"] = 1.0
    assert lv6.fight_step(a, None, 10.0, 10.0, here) and len(lv6.fights) == 1, lv6.fights
    # the trigger is held from push to push, whatever a frame takes: the push only asks for it
    lv6.others[0].update({"distance": 2.5, "at": [2.5, 0.0, 1.0]})
    held, lv6.fight, here["direction"] = [], None, [0.9724, 0.0, -0.2334]
    lv6._push = lambda *args, **kw: (pushes.append(args[6]), held.append(kw.get("hold")))
    for a.frame_time in (0.0, 0.8, 0.03):
        assert lv6.fight_step(a, None, 10.0, 10.0, here) and held[-1] and pushes[-1][-1][2].endswith("t"), pushes[-1]
    # one further off than a fight begins for is not let go while the shots tell, and is a while after they did
    lv6.others[0].update({"distance": 5.0, "at": [5.0, 0.0, 1.0]})
    lv6.hit_at, lv6.fight["told at"] = None, 9.0
    assert lv6.fight_step(a, None, 10.0, 10.0, here) and lv6.fight is not None
    lv6.fight["told at"] = 5.0
    assert not lv6.fight_step(a, None, 10.0, 10.0, here) and lv6.fight is None
    # its shield low, it is left for a retreat only where there is somewhere to go back to: by the track, or, with the
    # track begun anew at a jump, by the way it came
    lv6.hops, lv6.state, lv6.target = [{"index": 27}], "walk", (40, 27)
    lv6.vital["shield"], lv6.track = 0.2, [{"at": [0.0, 0.0, 1.0], "full": False, "second": 9.0}]
    lv6.others[0].update({"distance": 3.5, "at": [3.5, 0.0, 1.0], "shield": 1.0})
    way = {"places": [[-9.0, 0.0, 1.0], [-6.0, 0.0, 1.0], [-3.0, 0.0, 1.0], [-1.0, 0.0, 1.0], [2.0, 0.0, 1.0]], "at": 4, "runs": [False] * 5, "volume": 27}
    for lv6.kept in (None, way):
        lv6.fight, lv6.no_back, lv6.fight_rest = None, None, None
        gone_on = [lv6.fight_step(a, None, 10.0, 10.0, here) for _ in (1, 2)]
        assert (lv6.fight is not None and all(gone_on)) == (lv6.kept is None), (gone_on, lv6.fights[-1])
        assert (lv6.back_path(here["unit centre"], 0, None) is None) == (lv6.kept is None)
    assert lv6.way_back([0.0, 0.0, 1.0]) == ([[-1.0, 0.0, 1.0], [-3.0, 0.0, 1.0], [-6.0, 0.0, 1.0], [-9.0, 0.0, 1.0]], 9.0)
    assert lv6.way_back([-5.5, 0.0, 1.0])[0] == [[-6.0, 0.0, 1.0], [-9.0, 0.0, 1.0]]      # (not forward again from further back)
    # at peace: no enemy, no burst
    w3, lv3 = fight(fight=True, peace=6, shield=0.0)
    v3 = lv3.summary()["vitality"]
    assert w3.fired == 0 and not v3["fights"] and [p[0] for p in w3.passed] == [9, 12] and \
        not any(any(r[5]) for r in lv3.vital_rows), (w3.fired, v3["fights"], w3.passed)
    # a wall between: let be, and the walk goes on
    w4, lv4 = fight(fight=True, wall=True, shield=0.0)
    f4 = lv4.summary()["vitality"]["fights"]
    assert w4.fired and sum(f["let be"] for f in f4) >= 1 and [p[0] for p in w4.passed] == [9, 12], (f4, w4.passed)
    # an ally in the line of fire: no burst
    w5, lv5 = fight(fight=True, ally=True, shield=0.0)
    f5 = lv5.summary()["vitality"]["fights"]
    assert w5.fired == 0 and f5 and f5[0].get("ally in the line") and [p[0] for p in w5.passed] == [9, 12], (
        w5.fired, f5, w5.passed)
    return "the enemy gone at %.0f s after %d bursts (%d of %d reads told), 0 deaths (without the fight %d); a unit " \
        "at peace not fought; a walled one let be after %d bursts; %d held for an ally" % (
            w.foe_gone, sum(f["bursts"] for f in got), w.told, w.fired, w2.deaths, sum(f["bursts"] for f in f4),
            sum(f.get("ally in the line", 0) for f in f5))


class ArmsWorld(FightWorld):
    """FightWorld whose unit holds two weapons with ROUNDS
    ([loaded, spare] each): the trigger takes one a read and tells on
    nobody without one; the Y button changes the weapon in hand; the B
    button strikes the unit of another team within 1.2 of the unit and 40
    degrees of the view, for 0.7; the X button held 8 reads takes the
    weapon LYING ([place, [loaded, spare]]) within 0.6 in place of the one
    in hand."""

    def __init__(self, start, boxes, waits, rounds=((3, 0), (200, 0)), lying=None, fills=0, tells=True, kept=False, **world):
        FightWorld.__init__(self, start, boxes, waits, **world)
        self.kept = kept                    # (KEPT: whether the one that lies is in another unit's keeping)
        self.fills, self.filled, self.tells = fills, 0, tells        # (TELLS: whether a blow takes anything)
        self.held_weapons = [[10, list(rounds[0])], [11, list(rounds[1])]]
        self.slot, self.lying, self.buttons, self.blown, self.over, self.dry = 0, lying, {}, 0, 0, False

    def firing(self):
        return not self.dry and FightWorld.firing(self)

    def play(self, now, steps):
        self.buttons.update((s[0], s[2][0]) for s in steps if s[1] == "press")
        return FightWorld.play(self, now, steps)

    def read(self):
        rounds = self.held_weapons[self.slot][1]
        self.dry = sum(rounds) <= 0
        was = self.pressed
        FightWorld.read(self)
        button = self.buttons.get(self.pressed)
        first = button is not None and self.pressed != was
        if self.firing():
            rounds[0 if rounds[0] else 1] -= 1
        elif button == "y-button" and first:
            self.slot = 1 - self.slot
        elif button == "b-button" and first:
            away = run.flat(self.unit(), self.foe)
            if self.t < self.foe_until and away <= 1.2 and \
                    abs(run.off(self.yaw, run.bearing(self.eye, self.foe))) <= 40.0:
                self.blown += 1
                k = 1 if self.foe_vital[1] > 0.0 else 0
                self.foe_vital[k] = max(0.0, self.foe_vital[k] - (0.7 if self.tells else 0.0))
                if self.foe_vital[0] <= 0.0:
                    self.foe_until, self.foe_gone = self.t, self.t
        self.over = self.over + 1 if button == "x-button" else 0
        if self.over == 1 and self.fills:
            # a tap of it loads the weapon in hand: up to FILLS rounds
            rounds = self.held_weapons[self.slot][1]
            more = min(self.fills - rounds[0], rounds[1])
            rounds[0], rounds[1], self.filled = rounds[0] + more, rounds[1] - more, self.filled + (1 if more else 0)
        if self.over == 8 and self.lying and run.flat(self.unit(), self.lying[0]) <= 0.6:
            self.held_weapons[self.slot], self.lying = [12, list(self.lying[1])], None


class ArmsWatcher(FightWatcher):
    """FightWatcher with an ArmsWorld's weapons: the slot in hand and the
    handles in the unit, each weapon's rounds, and the one that lies free
    (index 12) among the objects of the weapons' type."""

    def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
        if tuple(types) == run.OBJECT_WEAPON_TYPES:
            return [(12, 2, 0x10000 * 13)] if self.world.lying else []
        return FightWatcher.objects(self, types, most)

    def read_at(self, address, size):
        w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
        if idx == 1 and at == run.UNIT_WEAPON_SLOT:
            return struct.pack("<2b", w.slot, -1)
        if idx == 1 and at == run.UNIT_WEAPONS:
            return struct.pack("<4i", *([0x70000 + x[0] for x in w.held_weapons] + [-1, -1]))
        for k, rounds in w.held_weapons + ([[12, w.lying[1]]] if w.lying else []):
            if idx == k and at == run.WEAPON_ROUNDS:
                return struct.pack("<2h", rounds[1], rounds[0])
        if idx == 12 and w.lying:
            return struct.pack("<3f", *w.lying[0]) if at == run.UNIT_CENTRE else \
                struct.pack("<I", 4 | (run.ITEM_KEPT if w.kept else 0)) if at == run.ITEM_FLAGS else struct.pack("<i", -1)
        return FightWatcher.read_at(self, address, size)


@check
def level_arms():
    """The weapons the unit holds, read with their rounds: an
    empty one in hand is changed for the other; an enemy at touching
    distance is struck; with every weapon empty the unit walks up to the
    enemy and strikes it; with next to no rounds and no enemy near it goes
    to a weapon that lies near its walk and takes it; one it cannot take
    is let be; the report says each."""
    arms = lambda **kw: fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, **kw)
    w, lv = arms(shield=0.05, body=0.02)
    s = lv.summary()["vitality"]
    assert w.foe_gone is not None and w.deaths == 0 and s["arms"]["swaps"] >= 1 and w.slot == 1 and \
        [p[0] for p in w.passed] == [9, 12], (w.foe_gone, w.deaths, s["arms"], s["fights"], w.passed)
    w2, lv2 = arms(rounds=((3, 0), (4, 0)), shield=0.05, body=0.02)
    s2 = lv2.summary()["vitality"]
    assert w2.foe_gone is not None and w2.blown >= 2 and sum(f["charges"] for f in s2["fights"]) >= 1 and \
        [p[0] for p in w2.passed] == [9, 12], (w2.foe_gone, w2.blown, s2["fights"], w2.passed)
    assert any("a blow at an enemy" in r["what"] for r in lv2.rows), "no blow with an empty weapon"
    # an enemy at touching distance, rounds in the weapon: a blow and a burst in one push
    w5, lv5 = arms(rounds=((200, 0), (0, 0)), foe=(0.8, 0.5, 1.0), shield=0.05, body=0.02,
                   foe_shield=0.0)
    assert w5.foe_gone is not None and w5.blown >= 1 and w5.held_weapons[0][1][0] < 200 and \
        any("a blow and a burst at an enemy" in r["what"] for r in lv5.rows), (w5.foe_gone, w5.blown, w5.held_weapons)
    # one the blows do not tell on: one of them a fight, then the trigger
    w6, lv6 = arms(rounds=((200, 0), (0, 0)), foe=(0.8, 0.5, 1.0), shield=0.05, body=0.02, foe_shield=0.0, tells=False)
    f6 = lv6.summary()["vitality"]["fights"]
    assert w6.foe_gone is not None and f6 and max(f["blows"] for f in f6) <= 1 and sum(f["bursts"] for f in f6) >= 2, (
        w6.foe_gone, w6.blown, f6)
    w3, lv3 = arms(rounds=((0, 2), (1, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    s3 = lv3.summary()["vitality"]
    t3 = s3["arms"]["weapons gone to"]
    assert t3 and t3[0]["taken"] and w3.lying is None and [p[0] for p in w3.passed] == [9, 12], (t3, w3.passed)
    # one empty weapon beside one with rounds is given up for it too, one with some is not
    w7, lv7 = arms(rounds=((0, 2), (90, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    w8, lv8 = arms(rounds=((20, 2), (90, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    assert w7.lying is None and sorted(x[0] for x in w7.held_weapons) == [11, 12] and w8.lying is not None, (
        w7.held_weapons, w8.held_weapons)
    text = "\n".join(run.level_text(dict(lv3.summary(), rows=lv3.rows)) + run.level_text(
        dict(lv2.summary(), rows=lv2.rows)))
    assert "the weapons held" in text and "a weapon gone to at" in text and "blows" in text and "taken at" in text, text

    class FixedWorld(ArmsWorld):
        """A weapon no hold of the action button takes."""

        def read(self):
            keep = self.lying
            ArmsWorld.read(self)
            if self.lying is None:
                self.lying, self.held_weapons[self.slot] = keep, [10 + self.slot, [0, 0]]
    w4, lv4 = fire_world_run(watcher=ArmsWatcher, kind=FixedWorld, foe_until=1e9, fight=True, rounds=((0, 2), (1, 0)),
                             foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    t4 = lv4.summary()["vitality"]["arms"]["weapons gone to"]
    assert len(t4) == 1 and t4[0]["taken"] is None and t4[0]["holds"] == run.LEVEL_ARMS_TRIES and \
        [p[0] for p in w4.passed] == [9, 12], (t4, w4.passed)
    # one in another unit's keeping, in no hand: neither gone to nor pressed over
    w9, lv9 = arms(rounds=((0, 2), (1, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]], kept=True)
    assert not lv9.summary()["vitality"]["arms"]["weapons gone to"] and w9.lying and not lv9.lying_arms(w9.unit(), ()) and \
        [p[0] for p in w9.passed] == [9, 12], (lv9.takes, w9.passed)
    # one that a machine or a crate holds is the player's to take, one that a unit or a vehicle holds is not
    reads, wa = {run.OBJECT_PARENT: struct.pack("<i", 0x120063), run.ITEM_FLAGS: struct.pack("<I", 4)}, ArmsWatcher(w9)
    wa.read_at = lambda address, size: reads[address]
    got = {}
    for holder in (0, 1, 7, 11, None):
        wa.object_type = lambda handle: holder if handle == 0x120063 else 99
        got[holder] = run.lies_free(wa, 0)
    assert got == {0: False, 1: False, 7: True, 11: True, None: False}, got
    # a weapon that heats: let go at HEAT_STOP of its most or when the game has shut it, held again at HEAT_GO
    now, seen = {}, []
    lv9.arms = {"slot": 0, "held": [{"slot": 0, "index": 10, "loaded": 50, "spare": 0, "kind": 0x770010}]}
    lv9.weapon_at, lv9.heat_most, lv9.cools = {10: 0x1000}, {}, set()
    lv9.watcher = wa
    wa.record, wa.read_at = lambda group, handle: 0x8000 if handle == 0x770010 else None, lambda address, size: now.get(address)
    for most, part, shut in ((2.0, 0.0, 0), (2.0, 0.5, 0), (2.0, 0.62, 0), (2.0, 0.4, 0), (2.0, 0.2, 0), (2.0, 0.4, 0),
                             (2.0, 0.3, 2), (2.0, 0.1, 2), (2.0, 0.1, 0)):
        now = {0x8000 + run.DEFINITION_HEAT: struct.pack("<f", most), 0x1000 + run.WEAPON_HEAT: struct.pack("<f", most * part),
               0x1000 + run.WEAPON_STATE: struct.pack("<H", shut)}
        seen.append(lv9.hot())
    assert seen == [False, False, True, True, False, False, True, True, False], seen
    lv9.heat_most = {10: 0.0}
    assert not lv9.hot()                    # (one that does not heat)
    # the type byte, through the headers: 12 bytes an element, its type the fourth
    real, cells = object.__new__(run.Watcher), {0x500000: 0x600000, 0x600044: 0x700000}
    real.addresses, real.base, real.mem = {run.UNIT_HEADERS: 0x500000}, run.IMAGE_BASE, 1
    real._read = lambda mem, address, size: struct.pack("<I", cells[address]) if address in cells else \
        bytes([11]) if (address, size) == (0x700000 + 12 * 0x63 + 3, 1) else None
    assert real.object_type(0x120063) == 11 and real.object_type(0x120064) is None and real.object_type(-1) is None
    return "the other weapon after %d rounds, the enemy gone at %.0f s; no rounds: %d blows after %d pushes up to " \
        "it; a weapon %.1f away taken in %d pushes; one that cannot be taken let be, one in a unit's keeping not gone to" % (
            3, w.foe_gone, w2.blown, sum(f["charges"] for f in s2["fights"]), t3[0]["away"], t3[0]["pushes"])


@check
def level_trigger_kind():
    """What a weapon's trigger does while it is held is read from its
    definition: one that fires on is held whatever its magazine, one that
    fires a shot a pull, or loads up while it is held, is pulled time after
    time; where the definition is not read the magazine says it."""
    class Kinds:
        mem = True
        # (a weapon's handle at its address, its definition, the definition's triggers, the first trigger's behavior)
        triggers = {0x10: 0, 0x20: 1, 0x30: 2, 0x40: None}

        def record(self, step, handle):
            return 0x100000 + 0x1000 * (handle & 0xff)

        def read_at(self, address, size):
            if address < 0x1000:
                return struct.pack("<i", address)
            kind, at = (address - 0x100000) >> 12, address & 0xfff
            if at == run.WEAPON_DEFINITION_TRIGGERS and size == 8:
                return struct.pack("<iI", 0, 0) if self.triggers[kind] is None else struct.pack("<iI", 1, address - at + 0x800)
            assert at == 0x800 + run.TRIGGER_BEHAVIOR and size == 2, (hex(address), size)
            return struct.pack("<h", self.triggers[kind])
    got = [run.weapon_trigger(Kinds(), k) for k in (0x10, 0x20, 0x30, 0x40)]
    assert got == [0, 1, 2, None], got
    w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
    lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
    lv.with_rounds, lv.most_loaded, lv.triggers = {1, 2}, {1: 30, 2: 80}, dict(zip((0x10, 0x20, 0x30, 0x40), got))
    pulls = [[lv.pulls({"index": i, "kind": k}) for k in (0x10, 0x20, 0x30, 0x40)] for i in (1, 2)]
    assert pulls == [[False, True, True, True], [False, True, True, False]] and not lv.pulls(None), pulls
    return "held for one kind of three, pulled for two, and by the magazine where it is not told"


@check
def level_charge():
    """A weapon with a charge has no rounds and no magazine: what
    is left of its charge counts as rounds, so it is taken up when it lies
    near and the unit has next to nothing, fires, and is empty once the
    charge is gone. One with a magazine and no round, or with nothing left,
    is not gone to, nor is one of a kind held already or one that no player
    may take."""
    class ChargeWatcher(ArmsWatcher):
        """ArmsWatcher whose lying weapon (12) has a charge: its loaded
        rounds stand for it. MAGAZINES: how many its definition has."""
        magazines, same, like, flags = 0, None, -1, 0

        def record(self, step, handle):
            assert step == "!" and handle in (0x000c0012, 0x000d0010, 0x000e0014), (step, handle)
            return 0x7000000 if handle == 0x000c0012 else 0x7001000

        def read_at(self, address, size):
            w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
            if address == 0x7000000 + run.WEAPON_DEFINITION_MAGAZINES:
                return struct.pack("<i", self.magazines)
            if address == 0x7001000 + run.WEAPON_DEFINITION_MAGAZINES:
                return struct.pack("<i", 1)
            if address in (0x7000000 + run.WEAPON_DEFINITION_TRIGGERS, 0x7001000 + run.WEAPON_DEFINITION_TRIGGERS):
                return struct.pack("<iI", 0, 0)
            if address in (0x7000000 + run.WEAPON_DEFINITION_FLAGS, 0x7001000 + run.WEAPON_DEFINITION_FLAGS):
                return struct.pack("<I", self.flags if address < 0x7001000 else 1)
            if address in (0x7000000 + run.WEAPON_DEFINITION_LIKE, 0x7001000 + run.WEAPON_DEFINITION_LIKE):
                return struct.pack("<i", self.like if address < 0x7001000 else -1)
            held = next((x[1] for x in w.held_weapons if x[0] == 12), w.lying[1] if w.lying else None)
            if idx == 12 and held is not None and at in (run.WEAPON_ROUNDS, run.WEAPON_USED, 0):
                return struct.pack("<2h", 0, 0) if at == run.WEAPON_ROUNDS else struct.pack("<i", 0x000c0012) if at == 0 \
                    else struct.pack("<f", 1.0 - sum(held) / float(run.WEAPON_CHARGE_ROUNDS))
            if at in (run.WEAPON_USED, 0) and 10 <= idx <= 11:
                return struct.pack("<i", 0x000c0012 if idx == self.same else 0x000e0014 if idx == 10 else 0x000d0010) \
                    if at == 0 else struct.pack("<f", 0.0)
            return ArmsWatcher.read_at(self, address, size)

    def go(left=60, magazines=0, same=None, like=-1, flags=2, **world):
        ChargeWatcher.magazines, ChargeWatcher.same, ChargeWatcher.like, ChargeWatcher.flags = magazines, same, like, flags
        w, lv = fire_world_run(watcher=ChargeWatcher, kind=ArmsWorld, foe_until=1e9, fight=True,
                               lying=[[2.0, 4.5, 1.0], [left, 0]], **dict({"rounds": ((2, 0), (1, 0))}, **world))
        return w, lv, lv.summary()["vitality"]["arms"]["weapons gone to"]
    w, lv, t = go(foe=(30.0, 30.0, 1.0), magazines=1)
    assert not t and w.lying is not None, t         # (an empty weapon with a magazine, and the held ones empty too)
    w2, lv2, t2 = go(foe=(30.0, 30.0, 1.0), left=0)
    assert not t2 and w2.lying is not None, t2
    w3, lv3, t3 = go(foe=(30.0, 30.0, 1.0))
    assert t3 and t3[0]["taken"] and t3[0]["rounds"] == 60 and w3.lying is None and \
        [p[0] for p in w3.passed] == [9, 12] and any(x["index"] == 12 and x["loaded"] == 60 for x in lv3.arms["held"]), (
            t3, w3.passed, lv3.arms)
    # one of a kind the unit has beside the weapon it would give up: the game gives no second one, so it is left; one of
    # the kind it would give up is changed for it
    w4, lv4, t4 = go(foe=(30.0, 30.0, 1.0), same=10)
    w5, lv5, t5 = go(foe=(30.0, 30.0, 1.0), same=11)
    assert not t4 and w4.lying is not None and [p[0] for p in w4.passed] == [9, 12] and t5 and t5[0]["taken"], (t4, t5, w4.passed)
    # the same for one whose definition names the held one's as its kind
    w6, _, t6 = go(foe=(30.0, 30.0, 1.0), like=0x000e0014)
    _, _, t7 = go(foe=(30.0, 30.0, 1.0), like=0x000d0010)
    assert not t6 and w6.lying is not None and t7 and t7[0]["taken"], (t6, t7)
    # one that no player may take is left, and counted
    w8, lv8, t8 = go(foe=(30.0, 30.0, 1.0), flags=run.WEAPON_BARRED | 2)
    left = [x.summary()["vitality"]["arms"]["weapons no player may take"] for x in (lv8, lv3)]
    assert not t8 and w8.lying is not None and left == [[60], []] and [p[0] for p in w8.passed] == [9, 12], (t8, left, w8.passed)
    weapon = {"index": 12, "loaded": 0, "spare": 0, "slot": 0}
    assert lv3.empty(weapon) and not lv3.empty(dict(weapon, loaded=1))
    # one that fires nothing (a blade): its charge the same after a while of the trigger. Without rounds from then on, and
    # none of its kind is gone to
    told, lv3.hot = [], lambda: False
    for each, count in ((6, 40), (0, 0), (0, 40)):      # it falls; the trigger is not held; the blade
        lv3.mute, lv3.tried, lv3.fight = set(), None, {"note": {"aim": [0, 0, 0]}}
        for k in range(8):
            lv3.fight["note"]["aim"][2] += count // 4
            told.append(lv3.fires_not(12, 60 - k * each, 700.0 + k))
        lv3.fight = None
    assert told == [False] * 20 + [True] * 4, told
    kind = run.weapon_kind(lv3.watcher, 0x10000 * 13)
    lv3.mute = {kind}
    assert kind == 0x000c0012 and lv3.barred(12, 0x10000 * 13, 60)
    return "one with 3 quarters of its charge counted as %d rounds and taken at %.0f s; one with a magazine and no round, " \
        "one used up, one of a kind held already (its own, or one its definition names) and one no player may take, left" % (
            t3[0]["rounds"], t3[0]["taken"])


@check
def level_fetch():
    """A weapon with many more rounds that lies further off is
    fetched by a planned way while the unit still has some, and the way
    broken off for it is taken up again, back by the places it was left by;
    one of a kind the unit carries gives its rounds as it is walked over, and
    is not changed for; with rounds enough, or a weapon with few, or no way
    to it, none is."""
    class Stub:
        problem = None

        def __init__(self, whole=True):
            self.whole, self.requests, self.round = whole, [], 1.0

        def ask(self, request):
            self.requests.append(request)
            return len(self.requests)

        def answer(self, number):
            q = self.requests[number - 1]
            if "to" not in q or not self.whole:
                return {"id": number, "whole": False, "way": None, "why": "no way", "seconds": 0.1}
            u, to = q["from"], q["to"]
            return {"id": number, "whole": True, "length": self.round * run.flat(u, to), "left": 0.0, "seconds": 0.1, "way": [
                [u[0] + (to[0] - u[0]) * k / 4.0, u[1] + (to[1] - u[1]) * k / 4.0, u[2], "walk"] for k in (1, 2, 3)] + [
                    [to[0], to[1] - 0.3, to[2], "walk"]]}

    class SameKind(ArmsWorld):
        """The one that lies is of a kind the unit holds: its rounds are the
        unit's once it is walked over."""

        def read(self):
            ArmsWorld.read(self)
            if self.lying and sum(self.lying[1]) and run.flat(self.unit(), self.lying[0]) <= 0.7:
                self.held_weapons[0][1][1] += sum(self.lying[1])
                self.lying[1] = [0, 0]

    def go(whole=True, rounds=((40, 60), (0, 0)), lying=(60, 120), kind=ArmsWorld, **kw):
        stub, begin = Stub(whole), run.LevelAnswer.__init__

        def noted(self, *args, **more):
            begin(self, *args, **more)
            self.planner = stub
        run.LevelAnswer.__init__ = noted
        try:
            w, lv = fire_world_run(watcher=ArmsWatcher, kind=kind, foe_until=1e9, fight=True, foe=(40.0, 40.0, 1.0), rounds=rounds,
                                   lying=[[2.0, 9.0, 1.0], list(lying)], **kw)
        finally:
            run.LevelAnswer.__init__ = begin
        return [q for q in stub.requests if "to" in q], w, lv, lv.summary()["vitality"]["arms"]["weapons fetched"]
    asked, w, lv, got = go()
    assert len(asked) == 1 and asked[0]["to"][:2] == [2.0, 9.0] and got[0]["taken"] and w.lying is None and \
        sorted(x[0] for x in w.held_weapons) == [10, 12] and [p[0] for p in w.passed] == [9, 12], (
            asked, got, w.held_weapons, w.passed)
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "a weapon with 180 rounds" in text and "; the button held 0." in text and "the weapon is taken, at" in text, text
    # from a way file's way: broken off, and taken up again from the place it was left at
    line = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        9: [[1.0, 0.4, 0.0], [2.0, 1.0, 0.0], [3.0, 2.0, 0.0]],
        12: [[2.4, 3.0, 0.0], [1.0, 3.6, 0.0], [-1.0, 4.4, 0.0], [-3.0, 5.0, 0.0], [-6.0, 6.0, 0.0]]}}
    asked2, w2, lv2, got2 = go(ways=line)
    k2 = [n for n in lv2.kept_notes if n["volume"] == 9]
    assert got2[0]["taken"] and [p[0] for p in w2.passed] == [9, 12] and len(k2) == 1 and k2[0]["reached"] >= 3, (
        got2, w2.passed, lv2.kept_notes)
    asked3, w3, lv3, got3 = go(kind=SameKind)
    assert "its rounds are taken" in got3[0]["ended"] and sorted(x[0] for x in w3.held_weapons) == [10, 11] and \
        w3.held_weapons[0][1][1] == 240 and [p[0] for p in w3.passed] == [9, 12], (got3, w3.held_weapons)
    # none: rounds enough, few in the other, no way to it (asked for once)
    assert not go(rounds=((40, 60), (60, 30)))[0] and not go(lying=(20, 20))[0]
    asked4, w4, lv4, got4 = go(whole=False)
    assert len(asked4) == 1 and not got4 and w4.lying and [p[0] for p in w4.passed] == [9, 12], (asked4, got4, w4.passed)
    # One within FETCH_BY is asked for with the shield low too, one further off only with the shield full
    for shield, y, more in ((0.5, 9.0 - run.FETCH_BY + 0.2, 1), (0.5, 9.0 - run.FETCH_BY - 0.5, 0), (1.0, 9.0 - run.FETCH_BY - 0.5, 1)):
        lv4.fetch, lv4.fetched, lv4.vital = None, set(), dict(lv4.vital, shield=shield)
        before = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, y, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (shield, y, more, lv4.planner.requests[before:])
    # one near by, but with a long way round to it, lies past an edge: let be
    for round_, went in ((1.0, True), (run.FETCH_ROUND - 0.1, True), (run.FETCH_ROUND + 1.5, False)):
        lv4.fetch, lv4.fetched, lv4.vital, lv4.kept = None, set(), dict(lv4.vital, shield=1.0), None
        lv4.planner.whole, lv4.planner.round = True, round_
        here = {"unit centre": [2.0, 7.4, 1.0], "direction": [1.0, 0.0, 0.0]}
        assert lv4.fetch_step(None, None, 0.0, 500.0, here) and lv4.fetch_step(None, None, 0.0, 500.2, here) is went and \
            (lv4.kept is not None) is went, (round_, went, lv4.fetch, lv4.kept)
    # a plan that comes when the unit has left the place it was asked from is not walked (its first place lies across what
    # is between them): asked for anew, PLAN_STALES times at most
    far, tries = {"unit centre": [2.0 + run.PLAN_LEFT + 0.5, 7.4, 1.0], "direction": [1.0, 0.0, 0.0]}, []
    lv4.fetch, lv4.fetched, lv4.kept, lv4.planner.round = None, set(), None, 1.0
    for k in range(run.PLAN_STALES + 1):
        asked6 = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, here)
        lv4.fetch_step(None, None, 0.0, 500.2, far)
        tries.append((len(lv4.planner.requests) - asked6, lv4.kept is not None))
    assert tries == [(1, False)] * run.PLAN_STALES + [(1, True)] and lv4.stales == run.PLAN_STALES, tries
    lv4.fetch, lv4.kept = None, None
    assert lv4.ask_plan(77, {"to": [2.0, 9.0, 1.0]}, 500.0, here) and lv4.take_plan(500.2, far) is None and \
        lv4.planned is None and lv4.plan_tries[77] == 0 and lv4.kept is None
    assert lv4.ask_plan(77, {"to": [2.0, 9.0, 1.0]}, 500.0, here) and lv4.take_plan(500.2, here) and lv4.kept is not None
    lv4.fetch, lv4.kept, lv4.planner.whole = None, None, False
    # an enemy near, and no fight with it: only a weapon close by, and only with the shield full
    whole, foes = lv4.vital, lv4.enemies
    for shield, y, foe, more in ((1.0, 9.0 - run.FETCH_BY + 0.2, 7.5, 1), (1.0, 9.0 - run.FETCH_BY - 0.5, 7.5, 0),
                                 (0.5, 9.0 - run.FETCH_BY + 0.2, 7.5, 0), (1.0, 9.0 - run.FETCH_BY + 0.2, 6.0, 1)):
        lv4.fetch, lv4.fetched, lv4.vital = None, set(), dict(whole, shield=shield)
        lv4.enemies = lambda: [{"distance": foe}]
        before = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, y, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (shield, y, foe, more, lv4.planner.requests[before:])
    lv4.enemies = foes
    # and none that the way passes close by further on
    for places, more in (([[2.0, 7.0, 1.0], [2.0, 8.5, 1.0]], 0), ([[3.0, 5.0, 1.0], [6.0, 5.0, 1.0]], 1),
                         ([[4.0, 4.0, 1.0]] * run.FETCH_AHEAD + [[2.0, 8.5, 1.0]], 1)):
        lv4.fetch, lv4.fetched, lv4.vital, before = None, set(), dict(whole), len(lv4.planner.requests)
        lv4.kept = {"volume": 9, "places": places, "runs": [False] * len(places), "at": 0}
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, 5.3, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (places, more, lv4.planner.requests[before:])
    lv4.kept = None
    # and one so near needs only FETCH_BY_MORE more than the held one with least
    for rounds, y, more in ((run.FETCH_BY_MORE, 6.0, 1), (run.FETCH_BY_MORE - 1, 6.0, 0), (run.FETCH_BY_MORE, 4.0, 0)):
        lv4.fetch, lv4.fetched, w4.lying[1][:] = None, set(), [rounds, 0]
        before = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, y, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (rounds, y, more, lv4.arms, lv4.planner.requests[before:])
    # one of a kind held that has all the rounds it can gives none: let be until some are fired
    kinds, arms, w4.lying[1][:], pressed = run.weapon_kinds, lv4.arms, [90, 0], []
    run.weapon_kinds = lambda watcher, obj: [7]
    try:
        held = {"index": 10, "loaded": 30, "spare": 90, "slot": 0, "kind": 7}
        lv4.arms, lv4.brim = {"slot": 0, "held": [held, {"index": 11, "loaded": 9, "spare": 0, "slot": 1, "kind": 8}]}, {}
        here, push, lv4.kept = {"unit centre": list(w4.lying[0]), "direction": [1.0, 0.0, 0.0]}, lv4._push, None
        index = next(i for i, _, _ in lv4.watcher.objects(run.OBJECT_WEAPON_TYPES) if i not in (10, 11))
        lv4._push, lv4.vital = lambda *a, **k: pressed.append(a[5]), dict(whole, second=510.0)
        lv4.fetch = {"index": index, "walk": {"at": 0}, "place": list(w4.lying[0]), "asked": 500.0, "there": 500.0,
                     "tries": 0, "note": {"had": 129}, "way": [], "from": [0.0, 0.0, 1.0]}
        while lv4.fetch_step(None, None, 0.0, 510.0, here) and len(pressed) < 20:
            pass
        assert "take" in pressed and lv4.brim == {7: 120}, (pressed, lv4.brim, lv4.fetch)
        for spare, more in ((90, 0), (81, 0), (60, 1)):
            held["spare"], lv4.fetch, lv4.fetched, before = spare, None, set(), len(lv4.planner.requests)
            lv4.fetch_step(None, None, 0.0, 520.0, {"unit centre": [2.0, 6.0, 1.0], "direction": [1.0, 0.0, 0.0]})
            assert len(lv4.planner.requests) - before == more, (spare, more, lv4.planner.requests[before:])
    finally:
        run.weapon_kinds, lv4.arms, lv4._push, lv4.brim, lv4.fetch = kinds, arms, push, {}, None
    # While a planned way to one weapon is walked no push goes to another that lies nearer, and the pushes at
    # one that cannot be come to are counted over all the times it is gone for
    pushes, (w5, lv5) = [], (w4, lv4)
    lv5._push = lambda *a, **k: pushes.append(a[5])
    lv5.arms = {"held": [{"index": 10, "loaded": 2, "spare": 0, "slot": 0}, {"index": 11, "loaded": 0, "spare": 0, "slot": 1}]}
    lv5.with_rounds, lv5.retreat, lv5.fetch, lv5.kept, lv5.arm, lv5.arms_left = {10, 11}, None, {"walk": {"at": 0}}, None, None, {}
    lv5.arms_pushed = {}
    r5 = {"unit centre": [2.0, 6.0, 1.0], "direction": [1.0, 0.0, 0.0]}
    assert w5.lying and not lv5.arm_step(None, None, 0.0, 500.0, r5) and not pushes, pushes
    lv5.fetch = None
    for k in range(3 * run.LEVEL_ARMS_PUSHES):
        lv5.arm_step(None, None, 0.0, 500.0 + k, r5)
        lv5.arm = None                      # (as another step does that takes the unit in between)
    assert pushes == ["walk"] * run.LEVEL_ARMS_PUSHES, pushes
    # (at one behind a wall, that no push brings nearer, fewer)
    pushes[:], lv5.arms_left, lv5.arms_pushed = [], {}, {}
    for k in range(3 * run.LEVEL_ARMS_PUSHES):
        lv5.arm_step(None, None, 0.0, 600.0 + k, r5)
    assert pushes == ["walk"] * run.LEVEL_ARMS_VAIN, pushes
    return "one %.1f away with %d rounds taken at %.0f s of a walk begun with %d; the way broken off walked to its end; one of its " \
        "own kind: its rounds alone; one close by with the shield low too" % (got[0]["away"], got[0]["rounds"], got[0]["taken"], got[0]["had"])


@check
def steps_in_ticks():
    """While frames come faster than two ticks each, a push's
    reads are given as two of the game's ticks a read; else as they are."""
    class Pad:
        def play(self, now, steps):
            self.got = [step[1:3] + step[4:] for step in steps]
            return [step[0] for step in steps]

    a = run.ViewAnswer(0.0, 1.0, (0, 1))
    steps, got = [("press", ["x-button", "4r"]), ("stick", ["left", "0", "0"], "+12r"), ("press", ["y-button", "3t"], "+20t"),
                  ("press", ["b-button", "0.5"], "+0.2")], {}
    for a.frame_time in (0.0, 0.2, 0.025):
        pad = Pad()
        a._step(pad, 0.0, steps, "a push")
        got[a.frame_time] = pad.got
    as_given = [("press", ["x-button", "4r"]), ("stick", ["left", "0", "0"], "+12r"), ("press", ["y-button", "3t"], "+20t"),
                ("press", ["b-button", "0.5"], "+0.2")]
    assert got[0.0] == got[0.2] == as_given, got
    assert got[0.025] == [("press", ["x-button", "8t"]), ("stick", ["left", "0", "0"], "+24t"), as_given[2],
                          as_given[3]], got[0.025]
    return "4 reads are 8 ticks at 40 frames a second and stay reads at 5; ticks and seconds are left as they are"


@check
def level_last_fight():
    """What the last fight of the level after the second
    needs: a weapon with nothing loaded and rounds to spare is taken in
    hand between fights and loaded, a load that does not come given up; one
    of few rounds is fired pull by pull; a retreat from inside a way file's
    cover box goes by its places to the last, out of the enemy's reach, and
    in a stand the unit comes out again by them; an enemy whose shield is
    down is finished before the step back, for LEVEL_FINISH_MOST seconds;
    no grenade is thrown with none held; no trigger stays held once the
    fight is over."""
    arms = lambda **kw: fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, **kw)
    w, lv = arms(rounds=((20, 40), (0, 108)), fills=36, foe=(30.0, 30.0, 1.0))
    a = lv.summary()["vitality"]["arms"]
    assert w.held_weapons[1][1] == [36, 72] and w.held_weapons[0][1] == [20, 40] and w.filled == 1 and \
        a["loaded"] == 1 and a["swaps"] == 1 and [p[0] for p in w.passed] == [9, 12], (w.held_weapons, a, w.passed)
    with scratch_folder() as d:
        live = os.path.join(d, "level-live.tsv")
        write = lv.live_row(live)
        write({"run second": 5.0, "what": "a row"})
        write({"run second": 6.5, "what": "another"})
        with open(live) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    assert [(q[0], q[3]) for q in rows] == [("5.0", "a row"), ("6.5", "another")] and "*36+72" in rows[0][2], rows
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "loaded between fights: 1 times" in text and "to load it (0 rounds loaded, 108 to spare)" in text, text
    # (one that no tap loads: its tries, then the walk)
    w2, lv2 = arms(rounds=((20, 40), (0, 108)), fills=0, foe=(30.0, 30.0, 1.0))
    tries = [r["what"] for r in lv2.rows if "the weapon in hand loaded" in r["what"]]
    assert [p[0] for p in w2.passed] == [9, 12] and run.LEVEL_LOADS <= len(tries) <= 4 * run.LEVEL_LOADS, (
        w2.passed, len(tries))
    # on a way that is run: only with no round loaded in either weapon
    line = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "runs": {9, 12},
            "ways": {9: [[1.5, 1.0, 0.0], [3.0, 2.0, 0.0]], 12: [[1.0, 3.0, 0.0], [-2.0, 4.0, 0.0], [-6.0, 6.0, 0.0]]}}
    got = [arms(rounds=((few, 40), (0, 108)), fills=36, foe=(30.0, 30.0, 1.0), ways=line) for few in (0, 20)]
    early = [min(r["run second"] for r in b.rows if "the weapon in hand loaded" in r["what"]) < c.passed[0][1]
             for c, b in got]
    assert early == [True, False], [(q.filled, q.held_weapons, q.passed) for q, _ in got]
    # the enemy in reach: the loaded weapon's few rounds a pull at a time, and nothing held down at the end
    w3, lv3 = arms(rounds=((36, 72), (0, 0)), fills=36, shield=0.05, body=0.02, hit=0.25)
    pulled = [r["what"] for r in lv3.rows if "(a pull)" in r["what"]]
    assert w3.foe_gone is not None and pulled and not w3.downs and not lv3.trigger_on, (w3.foe_gone, pulled, w3.downs)
    told = lv3.summary()["vitality"]["arms"]["told"]
    assert told and told[0][0] == 10 and sum(t[3] for t in told) > 0 and sum(t[4] for t in told) > 0.5, told

    class CoverWorld(SquadWorld):
        """The unit is in the enemy's reach where its stand begins."""

        def read(self):
            self.reach = 3.6 if self.living_wait() else 0.0
            SquadWorld.read(self)
    way = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "ways": {},
           "covers": [{"volume": 9, "box": [1.0, 5.0, 0.5, 4.0], "places": [[3.0, 1.0, 0.0], [3.0, -1.5, 0.0]]}]}
    go = lambda ways: fire_world_run(watcher=FightWatcher, kind=CoverWorld, foe_until=1e9, foe=(3.0, 4.95, 1.0),
                                     limit=150.0, shield=0.1, body=0.05, ways=ways)
    (w4, lv4), (w5, lv5) = go(way), go(dict(way, covers=[]))
    rts = lv4.summary()["vitality"]["retreats"]
    assert w4.deaths == 0 and rts and rts[0]["cover"] == 9 and rts[0]["ended"].startswith("the shield is full") and \
        abs(rts[0]["stood at"][1] + 1.5) <= 0.6, (w4.deaths, rts)
    assert any("out from the place out of sight, place 1 of 1" in r["what"] for r in lv4.rows) and not any(
        rt.get("cover") for rt in lv5.summary()["vitality"]["retreats"]), [r["what"] for r in lv4.rows][-8:]
    text = "\n".join(run.level_text(dict(lv4.summary(), rows=lv4.rows)))
    assert "to a place out of sight" in text, text

    # the finish: a low shield with an enemy 4.5 away, its shield down or up
    view = type("View", (), {"inverted": False, "frame_time": 0.05})()
    here = {"unit centre": [0.0, 0.0, 1.0], "point": [0.0, 0.0, 1.6], "direction": [1.0, 0.0, 0.0], "second": 10.0}

    def stood(shield, seconds, body=1.0, away=4.5, full=0.2, magazine=None, sees=None, back=False, came=True):
        lv6, pushes = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0),
                                      FightWatcher(w)), []
        lv6._push = lambda *args, **kw: pushes.append(args[7])
        lv6.hops, lv6.stand_for, lv6.strikers, lv6.grenades = [{"index": 27}], [40, 0.0], {4}, 0
        # (the way it came: without one there is nowhere to go back to)
        lv6.track = [{"at": [x - 9.0, 0.0, 1.0], "full": x == 0, "second": 1.0} for x in range(10)] if came else []
        lv6.others = [{"distance": away, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False,
                       "height": 0.0, "at": [away, 0.0, 1.0], "body": 0.6, "shield": shield}]
        if magazine is not None:
            lv6.arms = {"slot": 0, "held": [{"index": 9, "slot": 0, "loaded": magazine, "spare": 0}]}
            lv6.with_rounds, lv6.most_loaded = {9}, {9: magazine}
        for t in range(10, 10 + seconds):
            lv6.last_second = lv6.hit_at = float(t)
            lv6.vital = {"second": float(t), "body": body, "shield": full, "max shield": 1.0, "place": None}
            if sees is not None:
                lv6.sight[4] = {"sees": sees, "at": float(t), "seen": float(t) if sees else -1e9}
            lv6.others[0]["body"] -= 0.03  # (each burst tells: one that does not is let be)
            if not lv6.fight_step(view, None, float(t), float(t), here) and back:
                lv6.retreat_step(view, None, float(t), float(t), here)
        return pushes, [f["ended"] for f in lv6.fights], lv6
    down, ended, lv6 = stood(0.0, 4)
    assert len(down) >= 3 and ended == [None] and lv6.finishes == 1, (down, ended)
    up, ended, _ = stood(0.8, 4)
    assert not up and ended and all("the retreat's turn" in e for e in ended), (up, ended)
    # (no place to go back to: the fight goes on, and does not end for a retreat that cannot begin)
    held, ended, _ = stood(0.8, 14, back=True, came=False)
    assert len(held) >= 8 and len(ended) <= 3 and not any(e and "the retreat's turn" in e for e in ended), (held, ended)
    long, ended, _ = stood(0.0, 12)
    assert any(e and "the retreat's turn" in e for e in ended) and len(long) < 12, (long, ended)
    weak, ended, _ = stood(0.0, 4, body=0.3)
    assert not weak and all("the retreat's turn" in e for e in ended), (weak, ended)
    # (a retreat leaves out the loops the retreats before it made)
    lv7 = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
    line = [0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 5.1, 4.1, 3.1, 4.0, 5.0, 6.1, 7.0, 8.0]
    lv7.track = [{"at": [x, 0.0, 1.0], "full": x == 0.0, "second": 1.0} for x in line]
    lv7.vital, lv7._row = {"body": 1.0, "shield": 0.2}, lambda *args: None
    assert lv7.begin_retreat(2.0, dict(here, **{"unit centre": [8.0, 0.0, 1.0]}), len(line) - 1) and \
        [q[0] for q in lv7.retreat["places"]] == [8.0, 7.0, 6.0, 5.0, 4.0, 3.0, 2.0, 1.0, 0.0], lv7.retreat["places"]
    lv7.track[3]["at"][2] = 4.0  # (one under the other are two)
    assert [lv7.track[k]["at"][0] for k in lv7.track_back(9)] == [3.1, 4.0, 3.0, 2.0, 1.0, 0.0]
    # (with rounds left the retreat goes before a weapon on the floor; none while one has just failed)
    lv7.arms = {"slot": 0, "held": [{"index": 9, "slot": 0, "loaded": 0, "spare": 40}]}
    lv7.vital["max shield"], lv7.retreat_on = 1.0, True
    turns = [lv7.going_back(2.0)]
    lv7.retreat_quiet = 5.0
    turns.append(lv7.going_back(2.0))
    lv7.retreat_quiet, lv7.arms["held"][0]["spare"] = None, 0
    turns.append(lv7.going_back(2.0))
    assert turns == [True, False, False], turns
    # (one pushed off its way joins it again where it is nearest, and does not walk back to where it was left)
    for flung in (0.0, 20.0):
        lv7.retreat["walked"] = [[8.0, flung, 1.0], [7.0, flung, 1.0], [6.0, flung, 1.0]]
        lv7.kept = {"places": [[float(x), 0.0, 1.0] for x in range(4, 13)], "runs": [False] * 9, "at": 5, "volume": 12,
                    "fails": 0, "backs": 0, "note": {}}
        kept, rt = lv7.kept, lv7.retreat
        lv7.end_retreat("the shield is full again (1.00)", 3.0, dict(here, **{"unit centre": [6.2, 1.0, 1.0]}))
        lv7.retreat = rt
        assert (len(kept["places"]), kept["at"]) == ((11, 5) if flung == 0.0 else (9, 2)), (flung, kept)
    # (a run that has not begun gives way to the retreat once, with the shield low; one that has does not)
    first = []
    for shield, gives, begun in ((0.2, True, False), (0.8, True, False), (0.2, False, False), (0.2, True, True)):
        lv8 = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
        lv8._row, lv8._push, lv8.ways = lambda *args: None, lambda *args, **kw: None, None
        lv8.track = [{"at": [float(x), 0.0, 1.0], "full": x == 0, "second": 1.0} for x in range(9)]
        lv8.vital = {"body": 1.0, "shield": shield, "max shield": 1.0, "second": 10.0, "place": None}
        lv8.others = [{"distance": 5.0, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False, "height": 0.0,
                       "at": [13.0, 0.0, 1.0], "body": 1.0, "shield": 1.0}]
        lv8.kept = {"places": [[float(x), 0.0, 1.0] for x in range(8, 13)], "runs": [True] * 5, "at": 1, "volume": 12,
                    "fails": 0, "backs": 0, "note": {"reached": 0, "places": 5, "pushes": 0}}
        if not gives:
            lv8.kept["gives way"] = False
        if begun:
            lv8.kept["run begun"] = True
        at = dict(here, **{"unit centre": [8.0, 0.0, 1.0]})
        assert lv8.follow_way(view, None, 10.0, 10.0, at)
        first.append((lv8.retreat is not None, bool(lv8.kept.get("run begun")), "gave way" in lv8.kept["note"]))
    assert first == [(True, False, True), (False, True, False), (False, True, False), (False, True, False)], first
    # (and one pushed further off than that: with a planner its way ends, for one planned from there)
    lv7.kept, lv7.planner, lv7.retreat = dict(kept, note={"reached": 0}, at=5), object(), None
    assert lv7.follow_way(view, None, 4.0, 4.0, dict(here, **{"unit centre": [6.2, 14.0, 1.0]})) is False and \
        lv7.kept is None
    # (one 10 away that hits the unit is not fired at, seen or not; one 6 away is)
    far = [stood(0.0, 4, away=away, full=1.0, magazine=36, sees=q) for away, q in ((6.0, True), (10.0, True), (10.0, False))]
    assert len(far[0][0]) >= 3 and all("a pull" in p for p in far[0][0]) and not any(f[0] for f in far[1:]), \
        [f[:2] for f in far]
    # (an enemy with a shield in a grenade's reach, and none held)
    assert not any("grenade" in p for p in down + long)
    return "a weapon loaded at the first try, one that does not load left after %d; %d pulls; a retreat to the place out " \
        "of sight and out again, %d deaths (back along the track %d); finished for %d pushes with the shield low" % (
            len(tries), len(pulled), w4.deaths, w5.deaths, len(long))


class StrikeWorld(FightWorld):
    """FightWorld whose unit of another team walks PACE a second at the
    player's unit from 9 away and, at touching distance, kills it with one
    stroke, whatever its shield."""

    def __init__(self, start, boxes, waits, pace=0.25, **world):
        FightWorld.__init__(self, start, boxes, waits, shield=0.0, body=0.0, **world)
        self.pace, self.home, self.near = pace, list(self.foe), 9.0

    def read(self):
        FightWorld.read(self)
        u, away = self.unit(), max(run.flat(self.unit(), self.foe), 0.01)
        if self.t < self.scene_end or self.t >= self.foe_until or away > 9.0:
            return
        self.near = min(self.near, away)
        if away <= 0.6:
            self.deaths += 1
            self.back_at, self.foe, self.foe_vital = self.t, list(self.home), [1.0, 1.0]
            return
        step = min(self.pace * DeviceWorld.FRAME, away - 0.5)
        self.foe = [self.foe[0] + (u[0] - self.foe[0]) / away * step, self.foe[1] + (u[1] - self.foe[1]) / away * step,
                    self.foe[2]]


@check
def level_backing():
    """An enemy with a shield, which kills with one stroke at
    touching distance and walks at the unit, is fired at from
    LEVEL_FIGHT_FAR away on, the unit walking away from it once it is
    nearer than LEVEL_FIGHT_KEEP: it is gone and the unit never touched;
    with both distances as they were the unit is killed. One that no
    burst reaches begins one such fight, not one after the other."""
    go = lambda: fire_world_run(watcher=FightWatcher, kind=StrikeWorld, foe_until=1e9, fight=True, foe=(1.5, 8.5, 1.0),
                                limit=200.0, hit=0.015)
    w, lv = go()
    s = lv.summary()["vitality"]
    assert w.deaths == 0 and w.foe_gone is not None and [p[0] for p in w.passed] == [9, 12] and \
        sum(f.get("backed", 0) for f in s["fights"]) >= 1 and s["fights"][0]["nearest"] > run.LEVEL_FIGHT_NEAR and \
        any("backing away" in r["what"] for r in lv.rows), (w.deaths, w.foe_gone, w.passed, w.near, s["fights"])
    far, keep = run.LEVEL_FIGHT_FAR, run.LEVEL_FIGHT_KEEP
    try:
        run.LEVEL_FIGHT_FAR, run.LEVEL_FIGHT_KEEP = run.LEVEL_FIGHT_NEAR, 0.0
        w2, lv2 = go()
    finally:
        run.LEVEL_FIGHT_FAR, run.LEVEL_FIGHT_KEEP = far, keep
    assert w2.deaths >= 1, (w2.deaths, w2.near)

    class WalledWorld(SquadWorld):
        """An enemy with a shield behind a wall, 5.5 from the unit."""

        def read(self):
            SquadWorld.read(self)
            u = self.unit()
            self.foe = [u[0], u[1] + 5.5, u[2]]
    w3, lv3 = fire_world_run(watcher=FightWatcher, kind=WalledWorld, foe_until=1e9, fight=True, limit=260.0, shield=0.0, wall=True)
    s3 = lv3.summary()["vitality"]
    assert len(s3["fights"]) == 1 and s3["fights"][0]["let be"] == 1 and s3["hunts"] and s3["hunts"][0]["pushes"] >= 1, (
        s3["fights"], s3["hunts"])
    return "gone at %.0f s, never nearer than %.1f; without the rule %d death%s; one behind a wall: %d bursts, then walked to" % (
        w.foe_gone, w.near, w2.deaths, "" if w2.deaths == 1 else "s", s3["fights"][0]["bursts"])


@check
def level_throw():
    """A grenade at an enemy with a shield 2.8 to 7.5 away that
    the view is on, at most three in a fight and 5 s apart, none with a
    unit at peace within 3.0 of it, and none at a lone enemy whose shield
    is gone; the fight is over sooner by them."""
    class ThrowWorld(FightWorld):
        """A grenade takes the shield, or 0.6 of the body, 2 s after its
        press."""

        def __init__(self, *a, **k):
            FightWorld.__init__(self, *a, **k)
            self.throws, self.bangs = [], []

        def play(self, now, steps):
            if any(st[1] == "press" and st[2][0] == "left-trigger" for st in steps):
                self.throws.append((round(self.t, 1), round(run.flat(self.unit(), self.foe), 2), self.foe_vital[1]))
                self.bangs.append(self.t + 2.0)
            return FightWorld.play(self, now, steps)

        def read(self):
            FightWorld.read(self)
            while self.bangs and self.t >= self.bangs[0]:
                self.bangs.pop(0)
                if self.foe_vital[1] > 0.0:
                    self.foe_vital[1] = 0.0
                else:
                    self.foe_vital[0] = max(0.0, self.foe_vital[0] - 0.6)
                    if self.foe_vital[0] <= 0.0:
                        self.foe_until = self.foe_gone = min(self.t, self.foe_gone or self.t)
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=ThrowWorld, foe_until=1e9, fight=True, limit=300.0,
                                     **dict(dict(foe=(1.5, 7.5, 1.0), hit=0.01), **kw))
    w, lv = go()
    fights = lv.summary()["vitality"]["fights"]
    assert w.throws and all(run.LEVEL_THROW_NEAR <= d <= run.LEVEL_THROW_FAR and sh >= run.LEVEL_FIGHT_SHIELD
                            for _, d, sh in w.throws) and all(f.get("throws", 0) <= run.LEVEL_THROWS for f in fights) and \
        all(b[0] - a[0] >= run.LEVEL_THROW_EVERY - 0.3 for a, b in zip(w.throws, w.throws[1:])) and \
        w.foe_gone is not None, (w.throws, fights, w.foe_gone)
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "%d throws" % fights[0]["throws"] in text, text
    most = run.LEVEL_THROWS
    try:
        run.LEVEL_THROWS = 0
        w2, _ = go()
    finally:
        run.LEVEL_THROWS = most
    assert not w2.throws and (w2.foe_gone is None or w2.foe_gone > w.foe_gone), (w2.throws, w2.foe_gone, w.foe_gone)
    w3, _ = go(foe_shield=0.0)
    assert not w3.throws, w3.throws
    ally = run.LEVEL_THROW_ALLY
    try:
        run.LEVEL_THROW_ALLY = 50.0
        w4, _ = go()
    finally:
        run.LEVEL_THROW_ALLY = ally
    assert not w4.throws, w4.throws
    return "%d thrown, the first %.1f away; the enemy gone at %.0f s, without them %s" % (
        len(w.throws), w.throws[0][1], w.foe_gone, "never" if w2.foe_gone is None else "at %.0f s" % w2.foe_gone)


@check
def level_after():
    """A way file's line "after V  global ..": the wait for V is
    not gone for until the level's globals read so, however near its box
    is; every other wait is meanwhile (a hold would stop them), and with
    none left the unit stands, whatever row of the structure table a script
    asks for; it is gone for once its most seconds are over, and looked at
    anew after a set back. Meanwhile the view rests on the place of a "look"
    line, if there is one."""
    class LateWorld(LevelWorld):
        script_globals = {3: lambda t: 1 if t >= 110.0 else 0}
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), 0xffff)}
    way = lambda most: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {},
                        "afters": {12: {"tests": [(3, "not", 0)], "most": most}}}
    w, a = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=way(300.0), also=(42, 12))
    s = a.level.summary()
    early, hops = s["way file"]["too early"], s["hops"]
    assert [h["index"] for h in hops] == [9, 12] and w.passed and w.passed[0][1] < 100.0 and \
        hops[1]["read at"] >= 109.0 and len(early) == 1 and early[0]["volume"] == 12 and \
        109.0 <= early[0]["to"] <= 116.0 and early[0]["why"] == "its globals read as asked", (w.passed, early, hops)
    text = "\n".join(run.level_text(dict(s, rows=a.level.rows)))
    assert "Script 42's wait for volume 12 too early (global 3 not 0; 300 s at most)" in text, text
    w2, a2 = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=way(50.0), also=(42, 12))
    e2 = a2.level.summary()["way file"]["too early"]
    assert e2[0]["to"] - e2[0]["from"] >= 50.0 and e2[0]["to"] < 105.0 and "waited" in e2[0]["why"], e2
    # With a "look" line the view rests on its place meanwhile
    yaws = {}
    for name, looks in (("rests", {12: [-3.0, -4.0, 0.0]}), ("round", {})):
        class LookWorld(LateWorld):
            script_globals = {3: lambda t: 0}
            seen = yaws.setdefault(name, [])

            def read(self):
                if self.t >= 70.0:
                    self.seen.append(abs(run.off(self.yaw, run.bearing(self.unit(), (-3.0, -4.0)))))
                LateWorld.read(self)
        level_world_run(limit=130.0, boxes=boxes, waits=(9,), kind=LookWorld, also=(42, 12),
                        ways=dict(way(300.0), looks=looks, start=(0.0, 0.0, 0.0, 0.0)))
    assert max(yaws["rests"]) <= run.LEVEL_FIGHT_AIM + 2.0 and max(yaws["round"]) > 60.0, {
        k: (min(v), max(v)) for k, v in yaws.items()}
    # without the line the nearer wait is gone for first
    w3, a3 = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=LateWorld, also=(42, 12))
    assert a3.level.hops[0]["index"] == 12, a3.level.hops
    # a structure row that comes after the volume waits is not gone for
    # when its way leads by the wait that is only too early,
    # and is when that way lies behind the unit
    boxes[15] = ((3.0, -2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)
    lines = {12: [[3.0, 2.0, 0.0], [1.5, 0.0, 0.0], [0.5, -1.5, 0.0]], 15: [[1.5, -1.8, 0.0], [3.0, -2.0, 0.0]]}
    keep = run.LevelAnswer.structure_waits
    run.LevelAnswer.structure_waits = lambda self, threads, second: [
        (387, 15, {"row": 1, "volume": 15, "from": 2, "to": 0, "away": 0, "wanted": 0}, False)]
    try:
        w4, a4 = level_world_run(limit=140.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=dict(
            way(300.0), ways=lines), also=(42, 12))
        w5, a5 = level_world_run(limit=140.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=dict(
            way(300.0), ways={12: lines[12][:1] + [[3.1, 2.1, 0.0]], 15: [[3.0, 2.0, 0.0]] + lines[15]}),
            also=(42, 12))
    finally:
        run.LevelAnswer.structure_waits = keep
    order4 = [h["index"] for h in a4.level.hops]
    assert order4[:2] == [9, 12] and a4.level.hops[1]["read at"] >= 109.0, a4.level.hops
    assert a5.level.hops[0]["index"] == 15 and a5.level.hops[0]["read at"] < 30.0, a5.level.hops
    lv = a2.level
    # a volume passed since the last set back is early for no other script
    lv.early, lv.passed, keep = {}, [(40, 12)], lv.watch_value
    lv.watch_value = lambda spec: 0
    assert not lv.too_early(43, 12, 250.0) and not lv.early
    lv.passed = [(40, 9)]
    assert lv.too_early(43, 12, 250.0) and (43, 12) in lv.early
    # nor after a set back to a tick later than its pass; early again after one to a tick before it
    for back, early in ((4000, False), (2000, True)):
        lv.passed, lv.went, lv.early, lv.time_high = [(40, 12)], {12: 3000}, {}, 5000
        lv.set_back(a2, w2, 250.0, 250.0, back)
        lv.passed = [(40, 9)]
        assert lv.too_early(43, 12, 250.0) is early and lv.went == ({} if early else {12: 3000}), (back, lv.went)
    # a run from a save that has passed no wait: early while it stands by the volume's own way, not once it is by a
    # way that leads on from there
    ways, lv.ways = lv.ways, dict(lv.ways, ways={12: [[1.0, 0.0, 0.0], [3.0, 2.0, 0.0]], 25: [[3.5, 2.5, 0.0],
                                                                                          [6.0, 5.0, 0.0]]})
    resumed, lv.resumed, lv.early, lv.passed, was = lv.resumed, True, {}, [], lv.unit_at
    for place, want in (([1.5, 0.5, 0.0], True), ([5.5, 4.6, 0.0], False), ([20.0, 20.0, 0.0], True)):
        lv.unit_at, lv.early = run.frame_to_world(lv.frame, place), {}
        assert lv.too_early(43, 12, 250.0) == want, (place, want)
    lv.ways, lv.resumed, lv.unit_at, lv.watch_value = ways, resumed, was, keep
    lv.time_high = 100
    lv.early, lv.push = {(42, 12): {"to": None, "why": None}}, None
    note = lv.early[(42, 12)]
    lv.set_back(a2, None, 300.0, 300.0, 10)
    assert not lv.early and note["why"] == "the level was set back", (lv.early, note)
    return "volume 9 first, volume 12 (nearer) from %.0f s on, its global set at 110 s; at most 50 s: from %.0f s" % (
        hops[1]["read at"], e2[0]["to"])


@check
def level_reread():
    """A way file that changes during the run is read again
    before the next wait is gone for, and its new way walked; one that is
    no way file any more leaves the ways as they were."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    with scratch_folder(prefix="winplay-ways-") as folder:
        path = os.path.join(folder, "ways.txt")
        first, second = "start 0 0 0.9 0\nway 9  1.0 0.6 0.0  2.0 1.4 0.0\n", "way 12  2.4 2.6 0.0  1.2 3.8 0.0\n"

        def run_with(later):
            with open(path, "w", encoding="utf-8") as f:
                f.write(first)

            class NewsWorld(LevelWorld):
                told = False

                def read(self):
                    LevelWorld.read(self)
                    if self.passed and not self.told:
                        self.told = True
                        with open(path, "w", encoding="utf-8") as f:
                            f.write(later)
                        os.utime(path, ns=(1, 1))
            return level_world_run(limit=300.0, boxes=boxes, waits=(9, 12), kind=NewsWorld, ways=run.read_ways(path))
        w, a = run_with(first + second)
        s = a.level.summary()["way file"]
        assert [p[0] for p in w.passed] == [9, 12] and [n["volume"] for n in s["walked"]] == [9, 12] and \
            len(s["read again"]) == 1 and s["read again"][0][1] == [12], (w.passed, s)
        text = "\n".join(run.level_text(dict(a.level.summary(), rows=a.level.rows)))
        assert "read again at" in text and "(ways new or changed: 12)" in text, text
        w2, a2 = run_with("no way file\n")
        s2 = a2.level.summary()["way file"]
        assert [p[0] for p in w2.passed] == [9, 12] and not s2["read again"] and list(s2["ways"]) == ["9"] and \
            any("changed and is not used" in r["what"] for r in a2.level.rows), (w2.passed, s2)
    return "read again at %.0f s, the way to volume 12 walked from %.0f s; a spoilt file not used" % (
        s["read again"][0][0], s["walked"][1]["run second"])


@check
def level_onward():
    """A way file's line "onward V W": a stand after V's wait
    that lasts walks the way to W, once; what the script waits for (here a
    machine that moves only for a unit at that way's end) comes, and the
    script's next wait is answered. Without the line the unit stands."""
    class DoorWorld(StandWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                if run.flat(self.unit(), (5.0, 0.0)) <= 0.6:
                    self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            StandWorld.read(self)
    boxes = {9: ((1.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 15: ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    way = lambda more: dict({"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}}, **more)
    go = lambda more: level_world_run(limit=260.0, boxes=boxes, waits=(9, "machine", 15), kind=DoorWorld,
                                      ways=way(more))
    w, a = go({"onwards": {9: (25, 40.0)}})
    s = a.level.summary()
    walked = [n for n in s["way file"]["walked"] if n["volume"] == 25]
    assert [p[0] for p in w.passed] == [9, "machine", 15] and len(walked) == 1 and \
        walked[0]["run second"] >= w.passed[0][1] + 38.0 and s["stands"][0].get("onward") == 25, (
            w.passed, walked, s["stands"], [r["what"] for r in a.level.rows][-8:])
    assert any("the way file's way to volume 25 is walked meanwhile" in r["what"] for r in a.level.rows)
    w2, a2 = go({})
    assert [p[0] for p in w2.passed] == [9] and not a2.level.summary()["way file"]["walked"], w2.passed
    # with 0 seconds the way on is begun in volume 9's box, not
    # when its wait is seen gone; and a wait that has not passed by that
    # way's end is gone for again, and then stood for
    w3, a3 = go({"onwards": {9: (25, 0.0)}})
    s3 = a3.level.summary()
    walked3 = [n for n in s3["way file"]["walked"] if n["volume"] == 25]
    assert [p[0] for p in w3.passed] == [9, "machine", 15] and len(walked3) == 1 and \
        walked3[0]["run second"] <= w3.passed[0][1] + 3.0 < s3["hops"][0]["passed at"] and \
        s3["hops"][0]["through"] == 25 and w3.passed[1][1] < w.passed[1][1] - 25.0, (
            w3.passed, walked3, s3["hops"][:2], [r["what"] for r in a3.level.rows][-12:])

    # and it is walked to its end though the script ends with that wait
    w5, a5 = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=DoorWorld, also=None,
                             ways=way({"onwards": {9: (25, 0.0)}}))
    ended = [n["ended"] for n in a5.level.summary()["way file"]["walked"] if n["volume"] == 25]
    assert ended == ["walked to its end"] and run.flat(w5.unit(), (5.0, 0.0)) <= 0.8, (
        ended, w5.unit(), [r["what"] for r in a5.level.rows][-8:])

    # The wait passes before the unit is seen in its box, and its script ends with it: begun then, once
    keep = run.LevelAnswer.walk_through
    try:
        run.LevelAnswer.walk_through = lambda self, second, r: False
        w10, a10 = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=DoorWorld, also=None,
                                   ways=way({"onwards": {9: (25, 0.0)}}))
    finally:
        run.LevelAnswer.walk_through = keep
    ended = [n["ended"] for n in a10.level.summary()["way file"]["walked"] if n["volume"] == 25]
    assert ended == ["walked to its end"] and run.flat(w10.unit(), (5.0, 0.0)) <= 0.8 and any(
        "before the unit was seen in its box" in r["what"] for r in a10.level.rows), (
            ended, w10.unit(), [r["what"] for r in a10.level.rows][-8:])

    # A save that lies past volume 9's wait, no script waiting for anything: on a level with goals the way on
    # beside the unit is joined, once; with no goals the unit stands
    for goals, there in (([[9], [25]], True), ([], False)):
        w11, a11 = level_world_run(limit=60.0, boxes=boxes, waits=(), kind=DoorWorld, also=None, start=(1.0, 0.0, 1.6),
                                   ways=way({"onwards": {9: (25, 0.0)}, "goals": goals}))
        ended = [n["ended"] for n in a11.level.summary()["way file"]["walked"] if n["volume"] == 25]
        assert ended == (["walked to its end"] if there else []) and (run.flat(w11.unit(), (5.0, 0.0)) <= 0.8) == there, (
            goals, ended, w11.unit(), [r["what"] for r in a11.level.rows][-8:])

    # the same for a unit on the last place of the way before it, the next way's first place too low to count as near
    w12, a12 = level_world_run(limit=60.0, boxes=boxes, waits=(), kind=DoorWorld, also=None, start=(1.0, 0.0, 1.6), ways=dict(
        way({"onwards": {9: (25, 0.0)}, "goals": [[9], [25]]}), ways={
            9: [[0.0, 0.0, 0.0], [1.0, 0.0, 0.0]],
            25: [[1.2, 0.0, -0.7], [2.0, -0.5, -0.7], [3.0, -0.5, -0.7], [4.0, 0.0, -0.7], [5.0, 0.0, -0.7]]}))
    assert run.flat(w12.unit(), (6.0, 0.0)) <= 0.8, (       # (the frame is the unit's own first place there)
        w12.unit(), [r["what"] for r in a12.level.rows][-8:])

    # one way on leads into the next when that volume has such a line too
    w7, a7 = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=DoorWorld, also=None, ways=dict(
        way({"onwards": {9: (25, 0.0), 25: (26, 0.0)}}), ways={
            25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0]],
            26: [[4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}))
    ended = [(n["volume"], n["ended"]) for n in a7.level.summary()["way file"]["walked"]]
    assert ended == [(25, "walked to its end"), (26, "walked to its end")] and \
        run.flat(w7.unit(), (5.0, 0.0)) <= 0.8, (ended, w7.unit(), [r["what"] for r in a7.level.rows][-8:])

    # Volume 9's box is on a floor that goes 2.0 down and up
    # again in 30 s, low as the unit comes onto it, with a wall at its end
    # until it is up: the way on is joined there and walked off it
    class ArmWorld(DoorWorld):
        came = None

        def settle(self):
            x = self.eye[0]
            if not 0.6 <= x <= 4.5:
                self.eye[2] = 1.6
                return
            self.came = self.t if self.came is None else self.came
            down = 1.0 + self.math.cos(2.0 * self.math.pi * (self.t - self.came) / 30.0)
            self.eye[2] = 1.6 - down
            if down > 0.5:
                self.eye[0] = min(x, 4.3)
    high = dict(boxes)
    high[9] = ((1.0, 0.0, -0.4), 0.0, (1.0, 1.0, 5.0), 0xffff)
    w8, a8 = level_world_run(limit=200.0, boxes=high, waits=(9, "machine", 15), kind=ArmWorld,
                             ways=way({"onwards": {9: (25, 0.0)}}))
    assert [p[0] for p in w8.passed] == [9, "machine", 15] and \
        any("a floor that moves, joined by its flat distance" in r["what"] for r in a8.level.rows), (
            w8.passed, w8.unit(), [r["what"] for r in a8.level.rows][-16:])

    # Past the end of such a chain the stand for the first
    # script, whose machine never moves, ends once another script waits for
    # a volume whose way is beside the unit
    class StuckWorld(StandWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                return
            StandWorld.read(self)

        def threads(self):
            return [(0x002a0002, 42, 33, ("call", 33, None, [("value", 5, 15), ("call", 28, None, [])]), 0,
                     [33, 21, 0])] + StandWorld.threads(self)
    chain = dict(way({"onwards": {9: (25, 0.0), 25: (26, 0.0)}}), ways={
        25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0]], 26: [[4.0, 0.0, 0.0], [5.0, 0.0, 0.0]],
        15: [[5.5, -0.5, 0.0], [8.0, -3.0, 0.0]]})
    go8 = lambda: level_world_run(limit=160.0, boxes=boxes, waits=(9, "machine"), kind=StuckWorld,
                                  ways=chain)[1].level
    lv8 = go8()
    assert [h["index"] for h in lv8.hops][:2] == [9, 15] and lv8.hops[1]["inside at"] is not None and any(
        "the way on led past that wait to volume 26" in r["what"] for r in lv8.rows), (
            lv8.hops, [r["what"] for r in lv8.rows][-8:])
    keep = run.LevelAnswer.waits_by_way
    try:
        run.LevelAnswer.waits_by_way = lambda self, tests, second, r: []
        lv8 = go8()     # it stands at the chain's end, the first way on not walked a second time
        assert [h["index"] for h in lv8.hops] == [9] and [n["volume"] for n in lv8.summary()["way file"]["walked"]] == [
            25, 26], (lv8.hops, [r["what"] for r in lv8.rows][-8:])
    finally:
        run.LevelAnswer.waits_by_way = keep

    class SlowWorld(DoorWorld):
        """Volume 9's wait passes only for a unit 8 s in its box."""
        inside_for = 0.0

        def read(self):
            if self.waits and self.waits[0] == 9:
                VolumeWorld.read(self)
                self.inside_for = self.inside_for + self.FRAME if self.inside_box(9) else 0.0
                if self.inside_for >= 8.0:
                    self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            DoorWorld.read(self)
    w4, a4 = level_world_run(limit=400.0, boxes=boxes, waits=(9, "machine", 15), kind=SlowWorld,
                             ways=way({"onwards": {9: (25, 0.0)}}))
    s4 = a4.level.summary()
    gone = [r for r in a4.level.rows if "way on to volume 25 is walked at once" in r["what"]]
    assert [p[0] for p in w4.passed][:1] == [9] and len(gone) == 1 and w4.passed[0][1] > gone[0]["run second"] + 10.0, (
        w4.passed, [r["what"] for r in a4.level.rows][-12:])
    # a wait is seen gone while the way on is still walked (its script reads
    # counted under a push too), and the wait of that way's end gone for
    w6, lv6 = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=True, foe=(3.0, 5.2, 1.0),
                             ways={"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {},
                                   "onwards": {9: (12, 0.0)}, "runs": {12}, "ways": {12: [
                                       [3.0, 2.0, 0.0], [1.0, 2.5, 0.0], [-1.0, 3.5, 0.0], [-3.0, 4.5, 0.0],
                                       [-5.0, 5.5, 0.0], [-6.0, 6.0, 0.0]]}})
    assert [p[0] for p in w6.passed] == [9, 12] and [h["index"] for h in lv6.hops] == [9, 12] and \
        lv6.hops[0]["passed at"] <= w6.passed[0][1] + 12.0 and w6.deaths == 0, (w6.passed, lv6.hops)
    return "volume 9 at %.0f s, the way to 25 walked from %.0f s, volume 15 at %.0f s; without the line: stood; " \
        "with 0 seconds: volume 9 at %.0f s, the way on from %.0f s; a wait not passed by its end: gone for again, " \
        "passed at %.0f s" % (w.passed[0][1], walked[0]["run second"], w.passed[2][1], w3.passed[0][1],
                              walked3[0]["run second"], w4.passed[0][1])


@check
def level_run():
    """A way that is run (a way file's run line): its pushes go
    on over several places, no fight and no retreat begins on it though
    enemies are near and the unit is hit, every place of it is reached and
    the unit is there in less time than by the same way walked; it begins
    with a full shield."""
    way = lambda runs: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": runs,
                        "ways": {12: [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0],
                                      [-1.0, 5.2, 0.0],
                                      [-2.0, 5.2, 0.0], [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]}}
    go = lambda runs, **kw: fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=True,
                                           shield=0.05, body=0.01, ways=way(runs), walk=0.15, **kw)
    w, lv = go({12})
    s = lv.summary()
    n = s["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] and n.get("chained", 0) >= 3 and n.get("run from") and \
        n["reached"] >= n["places"] - 1, (w.passed, n)
    while_run = [f for f in s["vitality"]["fights"] if n["run from"][0] <= f["run second"] <= (n["to"] or 1e9)]
    assert not while_run and not s["vitality"]["retreats"] and w.lowest > 0.0 and w.deaths == 0, (while_run, w.lowest)
    text = "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert "run to 12" in text and "in one push" in text and "the way is run from place" in text, text
    w2, lv2 = go(set())
    n2 = lv2.summary()["way file"]["walked"][0]
    assert not n2.get("chained") and (not w2.passed[1:] or w.passed[1][1] < w2.passed[1][1] - 5.0), (
        w.passed, w2.passed)
    # a place out of sight beside it: gone to with the shield low, the enemy near fought from there
    # (one run's unit fired at nobody there), and the way run on once the shield is whole
    cover = dict(way({12}), covers=[{"volume": 12, "box": [-1.5, 1.4, 3.0, 6.0], "places": [[0.6, 3.6, 0.0], [1.4, 2.8, 0.0]]}])
    w3, lv3 = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=True, shield=0.2, body=0.002,
                             foe_shield=0.0, ways=cover, walk=0.15)
    s3 = lv3.summary()["vitality"]
    r3 = [x for x in s3["retreats"] if x.get("cover") == 12]
    assert r3 and [p[0] for p in w3.passed] == [9, 12] and w3.deaths == 0 and any(
        r3[0]["run second"] <= f["run second"] <= (r3[0]["to"] or 1e9) for f in s3["fights"]), (
        s3["retreats"], s3["fights"], w3.passed, w3.deaths)
    return "volume 12 at %.0f s in %d pushes (%d places taken in the same push as the one before), walked: %s in %d; a place " \
        "out of sight gone to at %.0f s, the way run on at %.0f s" % (
            w.passed[1][1], n["pushes"], n["chained"], "%.0f s" % w2.passed[1][1] if w2.passed[1:] else "not in 300 s",
            n2["pushes"], r3[0]["run second"], r3[0]["to"])


class RamWorld(FightWorld):
    """FightWorld with a vehicle: from second FROM on, every
    EVERY seconds, it starts 26 from the player's unit, the way it comes
    from another each time, and drives at SPEED to where the unit stood
    then and on for 14 more. Within 1.0 of the unit it takes 0.45 of its
    body, once a pass."""

    def __init__(self, start, boxes, waits, ram_from=24.0, every=17.0, speed=6.0, **world):
        FightWorld.__init__(self, start, boxes, waits, **world)
        self.ram_from, self.every, self.speed = ram_from, every, speed
        self.ram, self.ram_v, self.runs, self.rams, self.struck = [40.0, 40.0, 1.0], (0.0, 0.0), 0, 0, False

    def read(self):
        FightWorld.read(self)
        dt = DeviceWorld.FRAME
        if self.t < self.ram_from:
            return
        n = int((self.t - self.ram_from) / self.every) + 1
        u = self.unit()
        if n != self.runs:
            self.runs, self.struck = n, False
            a = self.math.radians(77.0 * n)
            c, s = self.math.cos(a), self.math.sin(a)
            self.ram, self.ram_v = [u[0] - 26.0 * c, u[1] - 26.0 * s, u[2]], (self.speed * c, self.speed * s)
        if self.t - self.ram_from - (n - 1) * self.every >= 40.0 / self.speed:
            self.ram_v = (0.0, 0.0)
        self.ram = [self.ram[0] + self.ram_v[0] * dt, self.ram[1] + self.ram_v[1] * dt, self.ram[2]]
        if not self.struck and self.ram_v != (0.0, 0.0) and run.flat(self.ram, u) <= 1.0:
            self.struck, self.rams = True, self.rams + 1
            self.body = max(0.05, self.body - 0.45)


class RamWatcher(FightWatcher):
    """FightWatcher with a RamWorld's vehicle (index 4, a kind 1 object of
    the other team); RIDES: the unit of the other team is held by it."""

    rides = False

    def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
        return FightWatcher.objects(self, types, most) + [(4, 1, 0x50000)]

    def read_at(self, address, size):
        w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
        if at == run.OBJECT_PARENT:
            return struct.pack("<i", 0x00070004 if idx == 2 and self.rides else -1)
        if idx != 4:
            return FightWatcher.read_at(self, address, size)
        if at == run.UNIT_CENTRE:
            return struct.pack("<3f", *w.ram)
        if at == run.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 0.0, 1.0, 0.0)
        if at == run.OBJECT_TEAM:
            return struct.pack("<h", 2)
        return None


@check
def level_aside():
    """A vehicle that comes at the unit is seen from its places
    (its way and speed) and stepped aside from, by a push across its way;
    the unit is struck less often than without, passes both volumes, and
    the report counts the steps. A slow vehicle, and one that will pass
    wide, are let go by."""
    go = lambda **kw: fire_world_run(watcher=RamWatcher, kind=RamWorld, foe_until=0.0, limit=240.0, walk=0.15, **kw)
    w, lv = go()
    keep, run.MOVER_FAST = run.MOVER_FAST, 1e9
    try:
        w2, lv2 = go()
    finally:
        run.MOVER_FAST = keep
    s = lv.summary()["vitality"]
    assert s["dodged"] >= 3 and w.rams * 2 <= w2.rams and w2.rams >= 4 and not lv2.dodged, (
        s["dodged"], w.rams, w2.rams, s["dodges"][:6])
    assert [p[0] for p in w.passed] == [9, 12], w.passed
    d = s["dodges"][0]
    assert abs(d["speed"] - 6.0) < 1.0 and d["seconds"] <= run.MOVER_SOON and abs(d["aside"]) < run.MOVER_WIDE and \
        d["after"], d
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "stepped aside from a vehicle that came: %d times" % s["dodged"] in text and "aside, " in text, text
    slow, lvs = go(speed=2.0)
    assert not lvs.dodged, lvs.dodges
    # the way across, by hand: a vehicle 8 away along x at 6 a second passes 0.5 to the unit's right in 1.3 s
    lv.movers = {4: {"second": 10.0, "at": [0.0, 0.0, 0.0], "v": [6.0, 0.0], "speed": 6.0, "away": 8.0, "peace": False}}
    when, aside, _ = lv.coming([8.0, 0.5, 0.0], 10.0)
    assert abs(when - 8.0 / 6.0) < 1e-6 and abs(aside - 0.5) < 1e-6, (when, aside)
    assert lv.coming([8.0, -2.5, 0.0], 10.0) is None and lv.coming([-3.0, 0.0, 0.0], 10.0) is None and \
        lv.coming([8.0, 0.5, 5.0], 10.0) is None and lv.coming([8.0, 0.5, 0.0], 12.0) is None
    # on a run way with a vehicle near: short pushes with the stick kept over, a step aside between any two of them
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": {12}, "ways": {
        12: [[2.4, 2.6, 0.0], [1.0, 4.0, 0.0], [-1.0, 5.2, 0.0], [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0],
             [-7.5, 6.6, 0.0], [-9.0, 7.6, 0.0], [-10.4, 8.8, 0.0], [-11.6, 10.2, 0.0], [-12.6, 11.8, 0.0]]}}
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-12.6, 11.8, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w3, lv3 = go(ways=way, boxes=boxes, every=8.0)
    n3 = lv3.summary()["way file"]["walked"][0]
    pushes = [int(re.search(r"\((\d+) reads", q["what"]).group(1)) for q in lv3.rows if "places" in q["what"] and
              "in one push" in q["what"]]
    assert n3.get("dashed", 0) >= 2 and [p[0] for p in w3.passed] == [9, 12] and min(pushes) <= run.WARY_READS, (
        n3, w3.passed, pushes)
    # On a dash way: the unit's own speed counts. One that follows the unit no faster than it goes itself never
    # comes, one 1.4 to the side goes by, one on its line comes sooner than at a unit that stands
    lv.movers = {4: {"second": 10.0, "at": [0.0, 0.0, 0.0], "v": [6.0, 0.0], "speed": 6.0, "away": 4.0, "peace": False}}
    dash = lambda u, own: lv.coming(u, 10.0, run.DASH_WIDE, run.DASH_SOON, own)
    assert dash([4.0, 0.5, 0.0], (6.0, 0.0)) is None and dash([4.0, 1.4, 0.0], (0.0, 0.0)) is None and \
        abs(dash([4.0, 0.5, 0.0], (2.0, 0.0))[0] - 1.0) < 1e-6 and abs(dash([4.0, 0.5, 0.0], (-2.0, 0.0))[0] - 0.5) < 1e-6
    w4, lv4 = go(ways=dict(way, dashes={12}), boxes=boxes, every=8.0)
    first = lambda q, name: next(p[1] for p in q.passed if p[0] == name)
    assert [p[0] for p in w4.passed] == [9, 12] and lv4.dodged <= lv3.dodged and w4.rams <= w3.rams + 1, (
        w4.passed, lv4.dodged, lv3.dodged, w4.rams, w3.rams)
    return "%d passes, struck %d times, %d steps aside; without: %d passes, struck %d times; on a run way %d of %d pushes " \
        "with the stick kept over, %d steps aside, struck %d times, there at %.0f s; on a dash way %d, %d, %.0f s" % (
            w.runs, w.rams, s["dodged"], w2.runs, w2.rams, n3["dashed"], n3["pushes"], lv3.dodged, w3.rams,
            first(w3, 12), lv4.dodged, w4.rams, first(w4, 12))


@check
def level_dash():
    """A way file's dash line: a run way whose move stick stays
    over from one push to the next. Every place of it is reached, the unit
    is there in less time than by the same way only run, the stick is let
    go at the way's end, and no size of a step is learnt from it."""
    places = [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
              [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0], [-7.5, 6.6, 0.0], [-9.0, 7.6, 0.0],
              [-10.4, 8.8, 0.0], [-11.6, 10.2, 0.0], [-12.6, 11.8, 0.0]]
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-12.6, 11.8, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    way = lambda dash: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": {12},
                        "dashes": {12} if dash else set(), "ways": {12: places}}
    go = lambda dash: fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=0.0, fight=True, walk=0.15,
                                     ways=way(dash))
    (w, lv), (w2, lv2) = go(True), go(False)
    s, n, n2 = lv.summary(), lv.summary()["way file"]["walked"][0], lv2.summary()["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] == [p[0] for p in w2.passed], (w.passed, w2.passed, n, n2)
    spent = lambda q: q["to"] - q["run from"][0]
    assert n.get("dashed", 0) >= 3 and not n2.get("dashed") and n["reached"] >= n["places"] - 1 and \
        spent(n) < spent(n2) - 1.0, (n, n2)
    assert not lv.left_on and w.sticks["left"] == (0.0, 0.0), w.sticks
    assert s["way file"]["dashes"] == [12] and "dash to 12" in "\n".join(run.level_text(dict(s, rows=lv.rows)))
    folder = os.path.join(HERE, "..", "..", "build", "winplay")
    os.makedirs(folder, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", dir=folder, suffix=".txt") as f:
        f.write("way 12: 1 2 0, 2 3 0\ndash 12\nrest 12 2 3 0\nway 9: 0 0 0, 1 1 0\nrun 9\n")
        f.flush()
        got = run.read_ways(f.name)
    assert got["dashes"] == {12} and got["runs"] == {9, 12} and got["rests"] == {12: [[2.0, 3.0, 0.0]]}, got
    # a place to rest at (its rest line): hit on the way there, the unit stands at it with the stick let go until its
    # shield is whole, and dashes on
    w3, lv3 = fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=True,
                             walk=0.15, foe=(-3.0, 7.4, 1.0), reach=6.4, shield=0.4, body=0.02,
                             ways=dict(way(True), rests={12: [[-10.4, 8.8, 0.0]]}))
    n3 = lv3.summary()["way file"]["walked"][0]
    assert [p[0] for p in w3.passed] == [9, 12] and w3.deaths == 0 and len(n3.get("rested") or []) == 1 and \
        n3["rested"][0][1] - n3["rested"][0][0] > 1.0 and n3["rested"][0][2] == 12 and n3["dashed"] >= 3, (w3.passed, n3)
    text = "\n".join(run.level_text(dict(lv3.summary(), rows=lv3.rows)))
    assert "a rest at place 12 of the way" in text and "rests on the way to 12" in text, text
    # struck where it rests, it goes on at once, not after WAY_RUN_REST seconds of it
    w4, lv4 = fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=False, retreat=False,
                             walk=0.15, foe=(-3.0, 7.4, 1.0), reach=8.2, shield=0.09, body=0.02,
                             ways=dict(way(True), rests={12: [[-10.4, 8.8, 0.0]]}))
    n4 = lv4.summary()["way file"]["walked"][0]
    assert [p[0] for p in w4.passed] == [9, 12] and n4.get("struck at rest") == 1 and len(n4["rested"]) == 1 and \
        n4["rested"][0][1] - n4["rested"][0][0] < 4.0, (w4.passed, n4)
    return "%d places in %.1f s with the stick kept over (%d pushes), %.1f s only run (%d pushes); a rest of %.1f s, one of %.1f s " \
        "where the unit was struck" % (n["places"], spent(n), n["pushes"], spent(n2), n2["pushes"], n3["rested"][0][1] - n3["rested"][0][0],
                                       n4["rested"][0][1] - n4["rested"][0][0])


@check
def level_no_round():
    """A unit on its way to a volume with no round left goes on
    past the enemies, several places a push, and strikes at none; and a
    rider further away than LEVEL_RIDER_NEAR is not fired at."""
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        12: [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
             [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]}}
    go = lambda: fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, walk=0.15, shield=0.03,
                                body=0.01, rounds=((3, 0), (4, 0)), ways=way, foe=(-0.5, 6.4, 1.0), tells=False)
    w, lv = go()
    keep, run.LevelAnswer.hasty = run.LevelAnswer.hasty, lambda self: False
    try:
        w2, lv2 = go()
    finally:
        run.LevelAnswer.hasty = keep
    n = lv.summary()["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] and not w.blown and n.get("chained", 0) >= 3, (w.passed, w.blown, n)
    assert w2.blown >= 3 and (not w2.passed[1:] or w2.passed[1][1] > w.passed[1][1] + 5.0), (w2.passed, w2.blown)

    class RiderWatcher(RamWatcher):
        rides = True
    ride = lambda watcher, foe: fire_world_run(watcher=watcher, kind=RamWorld, ram_from=1e9, foe_until=1e9, fight=True,
                                               foe=foe, limit=100.0, walk=0.15, shield=0.02, body=0.01)
    (far, fv), (foot, ov), (near, nv) = ride(RiderWatcher, (-1.5, 9.5, 1.0)), ride(RamWatcher, (-1.5, 9.5, 1.0)),         ride(RiderWatcher, (0.5, 4.5, 1.0))
    # (its fights begin only once it is LEVEL_RIDER_NEAR or less away)
    first = lambda v: [f["nearest"] for f in v.summary()["vitality"]["fights"]]
    assert foot.fired and max(first(ov)) > run.LEVEL_RIDER_NEAR and near.fired and         all(a <= run.LEVEL_RIDER_NEAR for a in first(fv)), (foot.fired, near.fired, first(fv), first(ov))
    return "volume 12 at %.0f s and no blow; without the rule: %d blows, %s; a rider fought from %s away, one on foot from "         "%.1f" % (w.passed[1][1], w2.blown, "at %.0f s" % w2.passed[1][1] if w2.passed[1:] else "not in 300 s",
                  "%.1f" % max(first(fv)) if first(fv) else "-", max(first(ov)))


@check
def level_set_back():
    """--answer-level when the level is set back: the game
    time read with the script threads falls 50 ticks or more (a revert to
    a checkpoint), the script waits again for a volume already passed, and
    the answer forgets its passed waits and answers them again; the report
    says so. A game time that only runs on sets nothing back."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}

    def go(back_at, limit=400.0, late=0.0):
        w = BackWorld([0.0, 0.0, 1.6], boxes, (9, 12), 20.0, None, back_at=back_at, late=late)
        w.yaw = 0.0
        d = run.DeviceAnswer(dict(DEVICE_COLS))
        d.state, d.set_at = "done", 0.0
        v = run.VolumeAnswer(dict(VOLUME_COLS))
        v.state = "another level"
        lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), LevelWatcher(w))
        a = run.ViewAnswer(0.0, camera=(0, 1), device=d)
        a.volume, a.level, a.phase, a.next_at, a.frame_time = v, lv, "device", 1e9, DeviceWorld.FRAME
        samples, next_read = [], 0.0
        while w.t < limit:
            w.read()
            if w.t >= next_read:
                samples.append((w.t, w.values()))
                next_read = round(w.t + 0.5, 3)
            a.poll(w, w.t, w.t, samples)
        return w, lv
    w, lv = go(70.0)
    s = lv.summary()
    # volume 9 passed before the set back, then 9 and 12 again after it
    assert w.backs == 1 and [p[0] for p in w.passed] == [9, 9, 12], w.passed
    assert len(s["set back"]) == 1 and s["set back"][0]["passed"] == 1 and \
        s["set back"][0]["game time"][1] < s["set back"][0]["game time"][0] - 50, s["set back"]
    assert s["passed"] == [[40, 9], [40, 12]] and [h["index"] for h in s["hops"]][:1] == [9] and \
        [h["index"] for h in s["hops"]][-2:] == [9, 12], s["hops"]
    text = "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert "The level was set back at" in text and "its waits read again" in text, text
    assert any("the level was set back; the 1 waits passed" in r["what"] for r in lv.rows), lv.rows
    w2, lv2 = go(None, 200.0)
    assert not lv2.summary()["set back"] and [p[0] for p in w2.passed] == [9, 12], w2.passed
    # a set back while the unit is inside the first box, the reads of its
    # place 8 s behind: found inside by an old read, then at the start, the
    # unit was moved by the set back and not carried, and the walk goes on
    w4, lv4 = go(41.0, 300.0, late=8.0)
    assert w4.backs == 1 and [p[0] for p in w4.passed] == [9, 12], w4.passed
    assert any("the set back moved the unit, the walk begins again" in r["what"] for r in lv4.rows) and \
        not any("carried out" in r["what"] for r in lv4.rows), [r["what"] for r in lv4.rows][-12:]
    # the free walk's size: a walk that carried the unit across a set back
    # is not learnt from, and a set back has it learnt again
    lv3 = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w2, 2.0), LevelWatcher(w2))
    for moved in (0.50, 0.52, 0.48, 0.50, 0.51):
        assert lv3.learn_rate(moved, 2)
    assert abs(lv3.rate_best - 0.255) < 0.001, lv3.rate_best
    assert not lv3.learn_rate(5.17, 7) and abs(lv3.rate_best - 0.255) < 0.001, lv3.rate_best
    # one faster walk is none yet, two are; and they are forgotten 12 walks later
    assert lv3.learn_rate(0.9, 2) and abs(lv3.rate_best - 0.26) < 0.001, lv3.rate_best
    assert lv3.learn_rate(0.88, 2) and abs(lv3.rate_best - 0.44) < 0.001, lv3.rate_best
    for _ in range(run.LEVEL_RATE_KEPT):
        assert lv3.learn_rate(0.5, 2)
    assert abs(lv3.rate_best - 0.25) < 0.001, lv3.rate_best
    lv3.time_high = 4000
    lv3.set_back(None, None, 0.0, 500.0, 3200)
    assert lv3.rate_best == 0.0 and lv3.rate_walks == 0 and len(lv3.backs) == 1, (lv3.rate_best, lv3.backs)
    # (nor from the jump back itself, when that is the first walk after it)
    assert not lv3.learn_rate(45.0, 12) and lv3.rate_best == 0.0 and lv3.learn_rate(0.5, 2) and \
        abs(lv3.rate_best - 0.25) < 0.001, lv3.rate_best
    # A set back to a save made after a structure change keeps
    # it, one before it forgets it; and set backs in a row to the same save
    # stand longer each time, up to a most
    assert lv3.back_rest["of"] == 1 and lv3.back_rest["until"] == 500.0 + run.LEVEL_BACK_REST, lv3.back_rest
    lv3.structures_left, lv3.volume_scripts = {0: 1000, 2: 5000}, {41: 900, 44: 4000}
    lv3.time_high = 6000
    lv3.set_back(None, None, 0.0, 600.0, 3205)
    assert lv3.structures_left == {0: 1000} and lv3.volume_scripts == {41: 900} and lv3.back_rest["of"] == 2 and \
        lv3.back_rest["until"] == 600.0 + 2 * run.LEVEL_BACK_REST, (lv3.structures_left, lv3.back_rest)
    for k in range(20):
        lv3.time_high = 6000
        lv3.set_back(None, None, 0.0, 700.0 + 50.0 * k, 3205)
    assert lv3.back_rest["until"] - lv3.back_rest["from"] == run.LEVEL_BACK_REST_MOST, lv3.back_rest
    lv3.time_high = 6000
    lv3.set_back(None, None, 0.0, 2000.0, 4500)
    assert lv3.back_rest["of"] == 1, lv3.back_rest
    return "set back once at %.0f s with 1 wait passed: volumes 9 and 12 answered again (%s)" % (
        s["set back"][0]["run second"], ", ".join("%.0f s" % p[1] for p in w.passed))


class SaveWorld(BackWorld):
    """BackWorld whose level can be saved and quit: the pause
    screen's presses (run.SAVE_QUIT) leave the level 5 s after their last
    (its trigger volumes are then the menu's), the two of run.SAVE_AGAIN
    bring it back 10 s after theirs, 300 ticks before it was left, the unit
    where it stood. DEAF: that many quits do nothing (a scene's)."""

    def __init__(self, *args, deaf=0, menu=0.0, **world):
        BackWorld.__init__(self, *args, **world)
        self.deaf, self.taps, self.left_at, self.quit_at, self.back_in = deaf, [], None, None, None
        self.quits, self.level_count = 0, self.count
        if menu:                    # a run from a kept save: the level comes MENU seconds in
            self.left_at, self.back_in, self.count = 0.0, menu, 3

    def play(self, now, steps):
        mine = [st for st in steps if st[1] == "tap"]
        self.taps += [st[2][0] for st in mine]
        if self.taps == [b for _, b in run.SAVE_QUIT] and self.left_at is None:
            self.taps, self.quits = [], self.quits + 1
            if self.quits > self.deaf:
                self.quit_at = self.t + 5.0
        elif self.taps == [b for _, b in run.SAVE_AGAIN] and self.left_at is not None:
            self.taps, self.back_in = [], self.t + 10.0
        elif self.taps == [b for _, b in run.SAVE_BACK]:
            self.taps = []
        return BackWorld.play(self, now, [st for st in steps if st[1] != "tap"]) + [st[0] for st in mine]

    def read(self):
        if self.quit_at is not None and self.t >= self.quit_at:
            self.quit_at, self.left_at, self.count = None, self.t, 3
        if self.back_in is not None and self.t >= self.back_in:
            self.base += self.t - self.left_at + 10.0
            self.left_at, self.back_in, self.count = None, None, self.level_count
        BackWorld.read(self)

    def threads(self):
        return BackWorld.threads(self) if self.left_at is None else []


PLAN_STAND_IN = """import math, struct
CELL = 0.5
def flat(a, b): return math.hypot(a[0] - b[0], a[1] - b[1])
SECTIONS = SECTION_SIZE = SECTION_MESH = INSTANCES = INSTANCE_SIZE = INSTANCE_SECTION = 0
class Mesh:
    # a floor of 20 by 20 cells at height 0, a wall at column 10 but for its last cell; one far surface
    def __init__(self): self.floors, self.solid, self.low = {}, {}, 0.0
    @staticmethod
    def polygons(memory, mesh):
        square = lambda x, y, n, z: ([[x, y, z], [x + n, y, z], [x + n, y + n, z], [x, y + n, z]], [0.0, 0.0, 1.0])
        return [square(x * CELL, y * CELL, CELL, 0.0) for x in range(20) for y in range(20) if x != 10 or y == 19] + [
            square(-1e6, -1e6, 2e6, -50.0)]
    def lay(self, polygons, matrix):
        for corners, normal in polygons:
            x, y = min(c[0] for c in corners), min(c[1] for c in corners)
            assert max(c[0] for c in corners) - x < 100.0, "a surface not cut to the part laid out"
            self.floors[(int(x / CELL + 0.5), int(y / CELL + 0.5))] = [corners[0][2]]
    def stand(self): pass
    @staticmethod
    def where(memory): return (1,) if memory.pointer("g_structure_collision_bsp") else None
class Ways:
    def __init__(self, mesh): self.mesh, self.worse, self.held = mesh, {}, []
    def height(self, p): return self.mesh.floors[p[:2]][p[2]]
    def point(self, p): return ((p[0] + 0.5) * CELL, (p[1] + 0.5) * CELL, self.height(p))
    def place(self, q, reach=4):
        c = (int(q[0] // CELL), int(q[1] // CELL))
        return c + (0,) if c in self.mesh.floors else None
    def edge(self, p): return 0
    def steps(self, p):
        return [((p[0] + a, p[1] + b, 0), math.hypot(a, b) * CELL, "walk") for a in (-1, 0, 1) for b in (-1, 0, 1)
                if (a or b) and (p[0] + a, p[1] + b) in self.mesh.floors and (p[0] + a, p[1]) in self.mesh.floors
                and (p[0], p[1] + b) in self.mesh.floors]
    def straight(self, a, b):
        return all((int(a[0] + (b[0] - a[0]) * i / 40.0 + 0.5), int(a[1] + (b[1] - a[1]) * i / 40.0 + 0.5))
                   in self.mesh.floors for i in range(41))
    def blocked(self, q, by=4.0, reach=1): self.worse[self.place(q)] = by
"""


@check
def level_plan():
    """--plan-ways: plan.py against a stand-in for port/online's
    classes: a way round a wall into a box, to a place, as near as can be
    to one that cannot be reached, round a place that held the unit, and
    no way with no level loaded. Then the level answer with a planner
    behind it: the way asked for before the straight walk, walked, asked
    for again with the places that held the unit when it fails, and the
    search after that; and a planned way to an enemy a stand waits for,
    beyond the straight pushes' leash."""
    with scratch_folder(prefix="winplay-plan-") as folder:
        source = os.path.join(folder, "stand_in.py")
        with open(source, "w") as f:
            f.write(PLAN_STAND_IN)
        position, forward, up = volume_box([8.0, 2.0, 0.5], 0.0, [2.0, 2.0, 2.0])
        box = {"position": position, "forward": forward, "up": up, "extents": [2.0, 2.0, 2.0]}
        asked = [{"id": 1, "from": [2.25, 2.25, 0.5], "box": box}, {"id": 2, "from": [2.25, 2.25, 0.5], "to": [4.25, 2.25, 0.5]},
                 {"id": 3, "from": [2.25, 2.25, 0.5], "to": [40.0, 2.25, 0.5]},
                 {"id": 4, "from": [2.25, 2.25, 0.5], "to": [4.25, 2.25, 0.5], "blocked": [[3.25, 2.25, 0.5]]},
                 {"id": 5, "from": [2.25, 2.25, 0.5], "box": dict(box, position=[box["position"][0] + 40.0] + box["position"][1:]),
                  "via": [[2.75, 2.25, 0.5], [3.75, 4.25, 0.5], [4.25, 4.25, 3.0], [30.0, 4.0, 0.5]]}]

        def plans(loaded, requests):
            # a file as the run's memory: the word at 8 says whether a level is loaded
            with open(os.path.join(folder, "memory"), "wb+") as memory:
                memory.write(struct.pack("<3I", 0, 0, loaded))
                memory.flush()
                text = "".join(json.dumps(x) + "\n" for x in [
                    {"file": memory.fileno(), "moved": 4, "symbols": {"g_structure_collision_bsp": 4, "g_loaded_level_section": 0}}] + requests)
                done = subprocess.run([sys.executable, os.path.join(HERE, "plan.py"), source], input=text, text=True,
                                      capture_output=True, timeout=120, pass_fds=(memory.fileno(),),
                                      env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
            assert done.returncode == 0, done.stderr
            return [json.loads(l) for l in done.stdout.splitlines()]
        a, b, c, d, e = plans(1, asked)
        assert a["whole"] and a["length"] > 15.0 and any(q[1] > 9.0 for q in a["way"]) and \
            run.volume_inside(a["way"][-1][:3], position, forward, up, [2.0, 2.0, 2.0])[0] and \
            all(abs(q[2] - 0.5) < 0.01 for q in a["way"]), a
        assert b["whole"] and b["length"] == 2.0 and len(b["way"]) == 1, b
        assert c["way"] is None and c["why"] == "no floor at the place", c
        assert d["whole"] and d["length"] > 2.0 and len(d["way"]) > 1, d
        # (the way's third place has no floor at its height, its fourth none at all)
        assert e["whole"] and e["via"] == 1 and run.flat(e["way"][-1], [3.75, 4.25]) < 0.3, e
        # the same with "near": to the reachable place nearest to it
        c = plans(1, [dict(asked[2], near=True)])[0]
        assert c["way"] and not c["whole"] and c["why"] == "no floor at the place" and c["left"] == round(
            run.flat(c["way"][-1], asked[2]["to"]), 2) and c["left"] < 37.75, c
        none = plans(0, asked[:1])[0]
        assert none["way"] is None and "no collision mesh" in none["why"], none
        # what can be seen: through the floor, through its gap, over it, and from an eye far from the first
        look = [{"id": 7, "eye": [2.25, 2.25, 1.0], "at": [[2.75, 2.25, -1.0], [4.0, 2.25, 1.0], [2.25, 2.25, 0.1]]},
                {"id": 8, "eye": [5.25, 2.25, 1.0], "at": [[5.25, 2.3, -1.0], [4.0, 2.25, -1.0]]},
                {"id": 9, "eye": [-9.0, 2.25, 1.0], "at": [[-8.0, 2.25, -1.0]]}]
        f, g, h = plans(1, look)
        assert f["sees"] == [False, True, True] and g["sees"] == [True, False] and h["sees"] == [True], (f, g, h)
        assert plans(0, look[:1])[0]["sees"] is None

    class Stub:
        problem = None

        def __init__(self, ways):
            self.ways, self.requests = list(ways), []

        def ask(self, request):
            self.requests.append(request)
            return len(self.requests)

        def answer(self, number):
            got = self.ways[min(number, len(self.ways)) - 1]
            return dict({"id": number, "whole": True, "length": 9.0, "left": 0.0, "seconds": 0.1}, **got)

    class Things:
        """The run's watcher with two objects more: a crate on the leg to
        the wall and one far from it."""
        mem = True

        def __init__(self, watcher):
            self.watcher = watcher

        def __getattr__(self, name):
            return getattr(self.watcher, name)

        def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
            return [(70, 11, 0x700000), (71, 11, 0x710000)] if 11 in types else []

        def read_at(self, address, size):
            raw = bytearray(size)
            struct.pack_into("<4f", raw, 0x30, *((2.0, 0.3, 0.8, 0.6) if address == 0x700000 else (2.0, 9.0, 0.8, 0.6)))
            return bytes(raw)

    def with_stub(ways, go, things=False):
        stub, begin = Stub(ways), run.LevelAnswer.__init__

        def noted(self, *args, **kw):
            begin(self, *args, **kw)
            self.planner = stub
            if things:
                self.watcher = Things(self.watcher)
        run.LevelAnswer.__init__ = noted
        try:
            return (stub,) + go()
        finally:
            run.LevelAnswer.__init__ = begin
    # a pocket round the player, open behind it
    walls = [((1.5, -2.0), (1.5, 3.0)), ((1.5, 3.0), (-2.0, 3.0)), ((1.5, -2.0), (-2.0, -2.0))]
    boxes = {9: ((4.0, 0.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    round_ = [[-2.8, 0.0, 0.8, "walk"], [-2.8, -2.8, 0.8, "walk"], [2.6, -2.8, 0.8, "walk"], [4.0, 0.5, 0.8, "walk"]]
    go = lambda: level_world_run(limit=400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=0)
    p, w, a = with_stub([{"way": round_}], go)
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and len(p.requests) == 1 and p.requests[0]["box"]["extents"] == [1.0, 1.0, 2.0] \
        and s["way file"] is None and len(s["plans"]) == 1 and s["plans"][0]["places"] == 4, (w.passed, s["plans"])
    text = "\n".join(run.level_text(dict(s, rows=a.level.rows)))
    assert "A planned way to volume 9 asked for at" in text and "4 places, 9.0 long" in text, text
    # the first way leads into the wall: asked again with what held the unit
    p2, w2, a2 = with_stub([{"way": [[4.0, 0.5, 0.8, "walk"]]}, {"way": round_}], go)
    assert [q[0] for q in w2.passed] == [9] and len(p2.requests) == 2 and not p2.requests[0]["blocked"] and \
        len(p2.requests[1]["blocked"]) == 2 and w2.passed[0][1] > w.passed[0][1], (w2.passed, p2.requests)
    assert not p2.requests[1]["avoid"], p2.requests[1]
    # what stands on the leg that held it is read, told and kept clear of
    p2, w2, a2 = with_stub([{"way": [[4.0, 0.5, 0.8, "walk"]]}, {"way": round_}], go, things=True)
    assert [q[0] for q in w2.passed] == [9] and not p2.requests[0]["avoid"] and [
        [round(x, 2) for x in q] for q in p2.requests[1]["avoid"]] == [[2.0, 0.3, 0.6 + run.THING_ROUND]], p2.requests
    assert any("on that leg stands object 70 of type 11, 0.60 about" in r["what"] for r in a2.level.rows) and \
        [n["held by"][0][:2] for n in a2.level.kept_notes if n.get("held by")] == [[11, 70]], a2.level.kept_notes
    # one that comes with pushes before it that gained nothing (those of a weapon's fetch): it is walked at
    # once, with no search and no straight push in between
    answer, levels = Stub.answer, []

    def late(self, number):
        for lv in levels:
            lv.blocked = lv.no_gain = 99
        return answer(self, number)

    def go6():
        begin = run.LevelAnswer.__init__            # (with_stub's own)

        def noted(self, *args, **kw):
            begin(self, *args, **kw)
            levels.append(self)
        run.LevelAnswer.__init__ = noted
        try:
            return level_world_run(limit=400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=1.0)
        finally:
            run.LevelAnswer.__init__ = begin
    Stub.answer = late
    try:
        p7, w7, a7 = with_stub([{"way": round_}], go6)
    finally:
        Stub.answer = answer
    told7 = [r["what"] for r in a7.level.rows]
    after = told7[[k for k, x in enumerate(told7) if x.startswith("a planned way to volume 9")][0] + 1]
    assert [q[0] for q in w7.passed] == [9] and len(p7.requests) == 1 and not a7.level.searches and \
        "forward" not in after, (w7.passed, len(p7.requests), a7.level.searches, after)
    # to a place of the file's way too far off to join (its nearest 6.3 away), and on by it
    ways = os.path.join(scratch(), "way.txt")
    try:
        with open(ways, "w") as f:
            f.write("way 9  -4.0 -5.4 -0.2  -0.5 -6.3 -0.2  3.0 -5.6 -0.2  5.5 -5.6 -0.2  8.0 -5.4 -0.2\n")     # (the player starts at height 1)
        go5 = lambda: level_world_run(limit=400.0, boxes={9: ((8.0, -5.4, 0.8),) + boxes[9][1:]}, waits=(9,), kind=WallWorld, walls=walls, cell=0,
                                      ways=run.read_ways(ways))
        p5, w5, a5 = with_stub([{"way": [[-2.8, 0.0, 0.8, "walk"], [-4.0, -5.4, 0.8, "walk"]], "via": 0}], go5)
    finally:
        shutil.rmtree(os.path.dirname(ways))
    s5 = a5.level.summary()
    assert [q[0] for q in w5.passed] == [9] and len(p5.requests) == 1 and len(p5.requests[0]["via"]) == 5 and \
        s5["plans"][0]["onto the file's way at"] == 1 and s5["way file"]["walked"][-1]["places"] == 6, (
            w5.passed, p5.requests, s5["plans"], s5["way file"])
    # none at all: asked once, the straight walk as before
    p3, w3, a3 = with_stub([{"way": None, "why": "no way"}], go)
    assert not w3.passed and len(p3.requests) == 1 and any("no planned way to volume 9: no way" in r["what"]
                                                          for r in a3.level.rows), (w3.passed, p3.requests)
    # ways asked for from outside: answered in the way file's frame, a line each
    with scratch_folder(prefix="winplay-plan-") as folder:
        ask = os.path.join(folder, run.PLAN_ASK)
        with open(ask, "w") as f:
            f.write("here 9\n9 1,2,0\nhere 77\nhere\n")
        begin = run.LevelAnswer.__init__

        def with_ask(self, *args, **kw):
            begin(self, *args, **kw)
            self.plan_ask = ask
        run.LevelAnswer.__init__ = with_ask
        try:
            Stub.take = Stub.answer
            p6, w6, a6 = with_stub([{"way": round_}], lambda: level_world_run(
                limit=400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=0, ways={
                    "level": None, "start": (0.0, 0.0, 1.0, 0.0), "ways": {}, "holds": {}, "avoid": {}, "file": "stand-in"}))
        finally:
            run.LevelAnswer.__init__ = begin
            del Stub.take
        assert not os.path.exists(ask), "the file is taken"
        assert [q[0] for q in w6.passed] == [9] and p6.requests[0]["box"]["extents"] == [1.0, 1.0, 2.0] and \
            p6.requests[1]["to"] == [1.0, 2.0, 1.0], (w6.passed, p6.requests[:2])
        with open(os.path.join(folder, run.PLAN_TOLD)) as f:
            told = f.read().splitlines()
        assert len(told) == 4 and [x for x in told if x.startswith("here 9: whole; 9.0 long")] and \
            [x for x in told if x.startswith("9 1,2,0: whole")] and sum("not asked" in x for x in told) == 2, told
    # an enemy beyond the leash, a planned way to it
    leash, run.LEVEL_HUNT_LEASH = run.LEVEL_HUNT_LEASH, 5.0
    try:
        p4, w4, lv4 = with_stub(
            [{"way": None}, {"way": [[3.0, 8.0, 1.0, "walk"], [3.0, 13.0, 1.0, "walk"]]}],
            lambda: fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True,
                                   foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=400.0))
    finally:
        run.LEVEL_HUNT_LEASH = leash
    s4 = lv4.summary()
    assert w4.foe_gone is not None and [q[0] for q in w4.passed][0] == 9 and "to" in p4.requests[1] and \
        s4["plans"][1]["enemy"] is not None and s4["plans"][1]["volume"] is None, (w4.foe_gone, w4.passed, s4["plans"])
    text = "\n".join(run.level_text(dict(s4, rows=lv4.rows)))
    assert "A planned way to an enemy asked for" in text, text
    return "round the wall in %d places; volume 9 by a planned way at %.0f s, by the second at %.0f s; an " \
        "enemy beyond the leash gone at %.0f s" % (s["plans"][0]["places"], w.passed[0][1], w2.passed[0][1], w4.foe_gone)


@check
def level_detour():
    """A file's way held by what stands on it is come back to.
    The way asked for leads to one of its next places, DETOUR_ON along it
    or more and clear of the thing read on the leg, and the file's own
    places go on from there, with their steps back; held a second time,
    a second detour. With no way there a place further on is asked for, and
    with none at all the volume itself, as before the rule. The file's
    way here goes on through a gap in a wall that a straight walk to
    the box misses."""
    class Thing:
        mem = True

        def __init__(self, watcher):
            self.watcher = watcher

        def __getattr__(self, name):
            return getattr(self.watcher, name)

        def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
            return [(70, 11, 0x700000)] if 11 in types else []

        def read_at(self, address, size):
            raw = bytearray(size)
            struct.pack_into("<4f", raw, 0x30, 2.0, 0.0, 0.8, 0.6)
            return bytes(raw)

    class Stub:
        problem = None

        def __init__(self, tell):
            self.tell, self.requests = tell, []

        def ask(self, request):
            self.requests.append(request)
            return len(self.requests)

        def answer(self, number):
            way = self.tell(self.requests[number - 1], number)
            return {"id": number, "whole": bool(way), "way": way, "why": None if way else "no way", "length": 9.0, "left": 0.0,
                    "seconds": 0.1}
    # a wall 2 wide across the way's second leg, and one further on with a gap at y 4
    walls = [((1.8, -1.0), (1.8, 1.0)), ((7.5, -9.0), (7.5, 3.0)), ((7.5, 5.0), (7.5, 14.0))]
    line = [[1.0, 0.0], [3.0, 0.0], [5.0, 0.0], [5.6, 2.0], [6.0, 4.0], [9.0, 4.0], [10.5, 2.0], [11.0, 0.0]]
    boxes = {9: ((11.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "ways": {9: [q + [0.0] for q in line]}, "holds": {}, "avoid": {},
            "file": "stand-in", "runs": {9}}

    def go(tell, more=(), limit=300.0):
        stub, begin = Stub(tell), run.LevelAnswer.__init__

        def noted(self, *args, **kw):
            begin(self, *args, **kw)
            self.planner, self.watcher = stub, Thing(self.watcher)
        run.LevelAnswer.__init__ = noted
        try:
            w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls + list(more), cell=0, ways=ways)
        finally:
            run.LevelAnswer.__init__ = begin
        return stub, w, a.level

    def round_(q, number):
        # round the first wall to the place asked for; to the box itself: none
        return None if "to" not in q else [[0.4, -1.8, 0.8, "walk"], [2.6, -1.8, 0.8, "walk"], list(q["to"][:3]) + ["walk"]]
    p, w, lv = go(round_)
    s, first = lv.summary(), p.requests[0]
    walked = s["way file"]["walked"]
    assert [q[0] for q in w.passed] == [9] and len(p.requests) == 1 and "box" not in first and \
        [round(x, 2) for x in first["avoid"][0]] == [2.0, 0.0, 0.6 + run.THING_ROUND] and len(first["blocked"]) == 2, (
            w.passed, p.requests)
    # (3 on from the place that held it is the way's fourth; 4 of its places are left behind it)
    assert first["to"][:2] == line[3] and [n["places"] for n in walked] == [8, 7] and \
        walked[1]["back on the file's way after"] == 3 and walked[1]["reached"] >= 6 and not s["plans"], (first, walked)
    text = "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert "A detour from " in text and "back to the file's way to volume 9 at 5.6 2.0" in text, text
    # each row of pushes that gained nothing names what stands there
    held = [str(r) for r in lv.rows if "no nearer place" in str(r)]
    assert held and all("(object 70 of type 11 there)" in h for h in held), held
    # held again further on, off the detour: a second detour from there
    p2, w2, lv2 = go(lambda q, n: round_(q, n) if n == 1 else [[4.4, 2.6, 0.8, "walk"], [4.4, 4.2, 0.8, "walk"], list(q["to"][:3]) + ["walk"]] if "to" in q
                     else None, more=[((5.0, 3.0), (6.9, 3.0))])
    d2 = lv2.summary()["way file"]["detours"]
    assert [q[0] for q in w2.passed] == [9] and len(d2) == 2 and p2.requests[1]["to"][:2] == line[5], (w2.passed, d2, p2.requests)
    # no way to the first place asked for: one further on; none at all: the volume, once
    p3, w3, lv3 = go(lambda q, n: None if n == 1 else round_(q, n))
    assert p3.requests[1]["to"][:2] == line[5] and lv3.detours[0]["try"] == 2, (p3.requests, lv3.detours)
    p4, w4, lv4 = go(lambda q, n: None, limit=150.0)
    told = [r["what"] for r in lv4.rows if "no detour back" in r["what"]]
    assert "to" in p4.requests[0] and "box" in p4.requests[-1] and told and not lv4.detours, (p4.requests, told)
    # without the rule: the volume alone is asked for, and the walk straight at it stays at the second wall
    keep, run.DETOURS = run.DETOURS, 0
    try:
        p5, w5, lv5 = go(round_)
    finally:
        run.DETOURS = keep
    assert "box" in p5.requests[0] and not w5.passed, (p5.requests, w5.passed)
    return "held on the way's leg 1 to 2, back on it at place 4: volume 9 at %.0f s; held twice: %.0f s; without: not passed in " \
        "300 s" % (w.passed[0][1], w2.passed[0][1])


@check
def level_ambush():
    """A way to an enemy behind something is stopped
    AMBUSH_NEAR short of it and the view turned to it. One that comes out is
    fought from there; one that does not ends the way after AMBUSH_FOR
    seconds, AMBUSH_TIMES in all, and only then is it walked up to.
    Without the rule the first way leads on, to where it strikes."""
    class Eyes:
        problem, sights = None, True

        def __init__(self, out):
            self.out, self.answers, self.level = out, {}, None

        def ask(self, request):
            n = len(self.answers) + 1
            if "eye" in request:
                told = self.level is not None and any("behind something" in r["what"] for r in self.level.rows)
                self.answers[n] = {"id": n, "sees": [self.out and told] * len(request["at"])}
            else:
                self.answers[n] = {"id": n, "way": [[3.0, 3.2, 1.0, "walk"], [3.0, 5.0, 1.0, "walk"], [3.0, 6.9, 1.0, "walk"]]
                                   if "box" not in request else None, "whole": True, "why": None, "seconds": 0.1,
                                   "length": 5.0, "left": 0.0}
            return n

        def answer(self, number):
            return self.answers.get(number)

        take = answer

    def go(out, times=run.AMBUSH_TIMES, limit=200.0):
        eyes, begin, near = Eyes(out), run.LevelAnswer.__init__, []
        step = run.LevelAnswer.read_vitals

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.planner, eyes.level = eyes, self

        def read(self, second):
            got = step(self, second)
            foes = [o["distance"] for o in self.others if not o["peace"]]
            if foes and self.kept is not None and self.kept["volume"] is None:
                near.append((second, min(foes)))
            return got
        run.LevelAnswer.__init__, run.LevelAnswer.read_vitals = noted, read
        keep, run.AMBUSH_TIMES = run.AMBUSH_TIMES, times
        try:
            w, lv = fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True, foe=(3.0, 7.5, 1.0),
                                   shield=1.0, foe_shield=0.0, limit=limit)
        finally:
            run.LevelAnswer.__init__, run.LevelAnswer.read_vitals, run.AMBUSH_TIMES = begin, step, keep
        rows = [(r["run second"], r["what"]) for r in lv.rows]
        return w, near, [t for t, q in rows if "behind something: the way to it waits" in q], \
            [t for t, q in rows if "did not come out in" in q], rows
    w, near, waits, ends, rows = go(True)
    assert len(waits) == 1 and not ends and w.foe_gone is not None and [q[0] for q in w.passed] == [9, 12] and \
        min(d for _, d in near) >= run.AMBUSH_NEAR - 2.2, (waits, ends, w.foe_gone, min(near, key=lambda q: q[1]), rows[-10:])
    w2, near2, waits2, ends2, rows2 = go(False)
    assert len(waits2) == run.AMBUSH_TIMES == len(ends2) and all(
        run.AMBUSH_FOR - 0.5 <= b - a <= run.AMBUSH_FOR + 2.5 for a, b in zip(waits2, ends2)) and \
        min([d for t, d in near2 if t <= ends2[-1]]) >= run.AMBUSH_NEAR - 2.2, (waits2, ends2, rows2[-14:])
    w3, near3, waits3, _, rows3 = go(False, times=0)
    # (the made-up enemy strikes from 3.6 on: the unit turns back there)
    assert not waits3 and min(d for _, d in near3) < min(d for t, d in near2 if t <= ends2[-1]) - 0.5, (
        waits3, min(d for _, d in near3), min(d for t, d in near2 if t <= ends2[-1]), rows3[-10:])
    return "let come from %.1f away, gone at %.0f s; one that stays hidden: %d waits of %g s, no nearer than %.1f; without the " \
        "rule %.1f" % (min(d for _, d in near), w.foe_gone, len(waits2), run.AMBUSH_FOR,
                       min(d for t, d in near2 if t <= ends2[-1]), min(d for _, d in near3))


@check
def level_sight():
    """An enemy behind a wall. The planner says which enemies
    the unit can see: one that is hidden is not fired at, and in a stand
    for a squad's end a planned way to it is asked for at once; once it is
    seen it is fought and the wait passes. With no such planner it is
    fired at from the start. One well above the unit's
    floor is fought when the planner says it is seen, and only
    then."""
    class Eyes:
        problem, sights = None, True

        def __init__(self, hidden):
            self.hidden, self.looks, self.ways, self.answers = hidden, 0, [], {}

        def ask(self, request):
            n = len(self.answers) + 1
            if "eye" in request:
                self.looks += 1
                self.answers[n] = {"id": n, "sees": [self.looks > self.hidden] * len(request["at"])}
            else:
                self.ways.append(request)
                self.answers[n] = {"id": n, "way": None, "whole": False, "why": "no way", "seconds": 0.1}
            return n

        def answer(self, number):
            return self.answers.get(number)

        take = answer

    def go(eyes, high=1.0, limit=300.0):
        begin = run.LevelAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.planner = eyes
        run.LevelAnswer.__init__ = noted
        try:
            return fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True, foe=(3.0, 6.5, high),
                                  shield=0.0, foe_shield=0.0, limit=limit)
        finally:
            run.LevelAnswer.__init__ = begin
    first = lambda lv: min([r["run second"] for r in lv.rows if "a burst" in r["what"]] or [1e9])
    eyes = Eyes(160)
    (w, lv), (w2, lv2) = go(eyes), go(None)
    got = lv.summary()["sights"]
    assert w.foe_gone is not None and w2.foe_gone is not None and [p[0] for p in w.passed] == [9, 12], (w.foe_gone, w.passed)
    assert first(lv) > first(lv2) + 20.0 and got[0] == eyes.looks and got[2] >= 159 and got[1] > 0, (
        first(lv), first(lv2), got)
    hunts = [q for q in eyes.ways if "box" not in q]
    assert hunts and hunts[0]["to"][:2] == [3.0, 6.5], eyes.ways
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "which enemies the unit can see" in text, text
    # (one at touching distance counts as seen on the unit's floor, not under it)
    lv.sight, lv.last_second = {5: {"sees": False, "at": 9.0, "seen": -1e9}}, 10.0
    assert lv.in_sight({"index": 5, "distance": 1.2, "height": 0.1}) and \
        not lv.in_sight({"index": 5, "distance": 1.2, "height": -1.0}) and \
        lv.in_sight({"index": 6, "distance": 1.2, "height": -1.0})
    lv.sight[7] = {"sees": True, "at": 9.5, "seen": 9.5}
    lv.others = [dict(o, kind=0, peace=False, body=1.0) for o in (
        {"index": 7, "distance": 3.0, "height": 3.0}, {"index": 7, "distance": 1.0, "height": 3.0},
        {"index": 7, "distance": 6.0, "height": -5.5}, {"index": 5, "distance": 3.0, "height": 3.0})]
    assert [o["distance"] for o in lv.enemies()] == [3.0], lv.enemies()
    (w3, lv3), (w4, lv4), (w5, lv5) = (go(e, 4.0, 150.0) for e in (Eyes(0), Eyes(1e9), None))
    assert w3.foe_gone is not None and w4.foe_gone is None and w5.foe_gone is None and not lv5.fights, (
        w3.foe_gone, w4.foe_gone, w5.foe_gone)
    return "hidden for %d reads: the first burst at %.0f s (%.0f s with no such answers), a planned way to it asked for %d " \
        "times; one three higher gone at %.0f s when seen, never fought when not" % (
            got[2], first(lv), first(lv2), len(hunts), w3.foe_gone)


@check
def level_early_hunt():
    """While a wait is only too early and nothing else is asked
    for, an enemy that is out of reach of straight pushes is gone for by a
    planned way, walked to its end as in a squad's stand; one that two such
    ways did not come to is asked for again each PLAN_HUNT_AGAIN seconds. A
    way that ends in the fight's reach of the enemy will do, one that ends
    further off is not walked."""
    class Planner:
        problem, sights = None, False

        def __init__(self, short):
            self.short, self.ways, self.answers = short, [], {}

        def ask(self, request):
            n = len(self.answers) + 1
            hunt = "box" not in request
            if hunt:
                self.ways.append(request)
            self.answers[n] = {"id": n, "whole": False, "length": 11.0, "left": self.short, "seconds": 0.1,
                               "way": [[-1.0, 1.0, 1.0, "walk"], [-3.0, 3.0, 1.0, "walk"], [-3.0, 9.0, 1.0, "walk"]]
                               if hunt else None, "why": None if hunt else "no way"}
            return n

        def answer(self, number):
            return self.answers.get(number)

        take = answer
    class EarlyWorld(FightWorld):
        script_globals = {3: lambda t: 0}

    class LastWorld(EarlyWorld):
        def __init__(self, start, boxes, waits, **k):
            EarlyWorld.__init__(self, start, boxes, waits[:1], **k)

    def go(short, limit, more={}, kind=EarlyWorld):
        planner, begin = Planner(short), run.LevelAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.planner = planner
        run.LevelAnswer.__init__ = noted
        try:
            w, lv = fire_world_run(watcher=FightWatcher, kind=kind, foe_until=1e9, fight=True,
                                   foe=(-3.0, 26.0, 1.0), shield=0.0, limit=limit,
                                   ways={"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                         "avoid": {}, "ways": {}, "goals": [[9], [12]],
                                         "afters": {12: {"tests": [(3, "not", 0)], "most": 900.0}}, **more})
        finally:
            run.LevelAnswer.__init__ = begin
        rows = [r["what"] for r in lv.rows]
        return w, lv, planner, rows, any("the way to an enemy ends at place 3 of 3: walked to its end" in q for q in rows)
    w, lv, planner, rows, walked = go(3.0, 260.0)
    assert [p[0] for p in w.passed] == [9] and planner.ways and planner.ways[0]["to"][:2] == [-3.0, 26.0] and \
        planner.ways[0]["near"] and walked, (
        w.passed, planner.ways, rows[-8:])
    far = go(17.0, 110.0)
    assert far[2].ways and not far[4] and any("no planned way to an enemy" in q for q in far[3]), far[3][-8:]
    when = [q["run second"] for q in lv.plans if q["enemy"] is not None]
    assert run.PLAN_HUNTS < len(when) <= run.PLAN_HUNTS + 4 and all(
        b - a >= run.PLAN_HUNT_AGAIN for a, b in zip(when[1:], when[2:])), when
    # after a wait with a stand place and edges beside it the unit goes back to that place and stays there
    edge = {"stands": {9: [4.5, 0.5, 0.0]}, "edges": {9}}
    for more, near in ((edge, True), (dict(edge, edges=set()), False)):
        w5, lv5, planner, rows, walked = go(3.0, 160.0, more)
        assert [p[0] for p in w5.passed] == [9] and (run.flat(w5.unit(), [4.5, 0.5]) <= run.WAY_AT) == near and \
            walked != near and any("back to the stand place after volume 9" in q for q in rows) == near, (more, w5.unit(), rows[-8:])
    # and with no other wait asked for at all, unless its way on is walked at once
    for more, near in ((edge, True), (dict(edge, onwards={9: (12, 0.0)}), False)):
        w5, lv5, planner, rows, walked = go(3.0, 120.0, more, LastWorld)
        assert [p[0] for p in w5.passed] == [9] and \
            any("back to the stand place after volume 9" in q for q in rows) == near, (more, w5.unit(), rows[-8:])
        assert not near or run.flat(w5.unit(), [4.5, 0.5]) <= run.WAY_AT, (w5.unit(), rows[-8:])
    return "an enemy 26 away: a planned way of 3 places walked to its end, asked for at %s s" % ", ".join(
        "%.0f" % q for q in when)


@check
def level_saves():
    """Before the wait of a volume of --save-at is gone for the
    answer saves and quits the game through its pause screen, copies the
    profile's drives, goes back in by the menus and walks on, with no set
    back counted; a quit that does nothing is tried again, then left; a
    file asks for one; and a run from such a copy (--saves-from) begins the
    level answer as soon as that level is there."""
    copies = []

    def go(at=(12,), limit=700.0, ask=None, resume=None, **world):
        made = []

        class World(SaveWorld):
            def __init__(self, *a, **k):
                SaveWorld.__init__(self, *a, **dict(k, **world))
                made.append(self)

            def read(self):
                SaveWorld.read(self)
                answer = answers[-1] if answers else None
                if answer is not None and answer.level.keep_saves is None:
                    answer.level.save_at, answer.level.save_ask = set(at), ask
                    answer.level.keep_saves = lambda v: copies.append(v) or ("stand-in-%s" % v, 2)
                    if resume is not None:
                        answer.phase = "waiting"
        answers = []
        begin = run.ViewAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.resume = resume
            answers.append(self)
        run.ViewAnswer.__init__ = noted
        try:
            return level_world_run(limit=limit, kind=World)
        finally:
            run.ViewAnswer.__init__ = begin
    w, a = go()
    s = a.level.summary()
    assert [p[0] for p in w.passed] == [9, 12] and w.quits == 1 and copies == [12] and not s["set back"] and \
        len(s["saves"]) == 1 and s["saves"][0]["kept as"] == "stand-in-12" and s["saves"][0]["files"] == 2 and \
        s["saves"][0]["to"] < s["saves"][0]["game time"] and s["saves"][0]["why"] is None, (w.passed, copies, s["saves"])
    text = "\n".join(run.level_text(dict(s, rows=a.level.rows)))
    assert "The game was saved and quit at" in text and "kept as stand-in-12 (2 files)" in text, text
    # a save whose checkpoint is old waits for the first goal with a fresh one, and none is made without one
    ask_for = lambda old, now, vol: (lv.scripts.__class__, setattr(lv, "watch_value", lambda spec: old if spec == run.SAVE_CHECKPOINT
                                                                   else None), setattr(lv, "scripts", type("S", (), {
                                                                       "game_time": lambda self: now})()), lv.save_wanted(vol))[-1]
    lv = a.level
    lv.saves, lv.save_at, lv.save_dues = [], {33}, []
    keep_scripts = lv.scripts
    told = [ask_for(1000, 1000 + run.SAVE_AGE + 30, 20), ask_for(1000, 1000 + run.SAVE_AGE + 30, 33),
            ask_for(1000, 1000 + run.SAVE_AGE + 60, 53), ask_for(5000, 5100, 37), ask_for(5000, 5100, 38)]
    lv.scripts = keep_scripts
    assert told == [False, False, False, True, False] and any(
        "the save before volume 33 waits: the game's newest checkpoint is 31 s old" in r["what"] for r in lv.rows), told
    w2, a2 = go(deaf=9)
    s2 = a2.level.summary()["saves"]
    assert [p[0] for p in w2.passed] == [9, 12] and w2.quits == run.SAVE_TRIES and "not left" in s2[0]["why"] and \
        copies == [12], (w2.passed, w2.quits, s2)
    with scratch_folder(prefix="winplay-ask-") as folder:
        ask = os.path.join(folder, run.SAVE_ASK)
        open(ask, "w").close()
        w3, a3 = go(at=(), ask=ask)
        assert not os.path.exists(ask) and copies == [12, None] and [p[0] for p in w3.passed] == [9, 12] and \
            a3.level.summary()["saves"][0]["volume"] is None, (copies, w3.passed, a3.level.saves)
        # the copy itself: the profile's drives and no other, in place of an older copy
        for path in ("root/u/a", "root/t/b/c", "root/z/d", "kept/u/old"):
            os.makedirs(os.path.dirname(os.path.join(folder, path)), exist_ok=True)
            open(os.path.join(folder, path), "w").close()
        assert run.copy_saves(os.path.join(folder, "root"), os.path.join(folder, "kept")) == 2 and \
            sorted(os.listdir(os.path.join(folder, "kept"))) == ["t", "u"] and \
            os.listdir(os.path.join(folder, "kept", "u")) == ["a"], os.listdir(folder)
    w4, a4 = go(at=(), resume=30, menu=60.0)
    assert [p[0] for p in w4.passed] == [9, 12] and a4.phase == "level" and a4.level.problem is None and \
        a4.level.hops[0]["read at"] >= 60.0 and not a4.level.backs, (w4.passed, a4.phase, a4.level.problem)
    # A save of a level other than the way file's (30 trigger
    # volumes, the file's 31): begun once that level has been there a while;
    # the menus (3) alone begin nothing
    w5, a5 = go(at=(), resume=31, menu=60.0)
    assert [p[0] for p in w5.passed] == [9, 12] and a5.phase == "level" and \
        a5.level.hops[0]["read at"] >= 60.0 + run.RESUME_OTHER, (w5.passed, a5.phase, a5.level.hops)
    w6, a6 = go(at=(), resume=31, menu=1000.0, limit=120.0)
    assert a6.phase == "waiting" and not a6.level.hops, a6.phase
    return "saved before volume 12 at %.0f s, on again at %.0f s, 12 passed at %.0f s; begun from a save: 9 from %.0f s" % (
        s["saves"][0]["run second"], s["saves"][0]["went on at"], w.passed[1][1], a4.level.hops[0]["read at"])


@check
def level_endless():
    """A wait whose condition can only give false (a script's
    look-out that goes round for ever) is no wait to go for, however near its
    volume; the others are answered as before, and the report tells of it."""
    call = lambda n, *a: ("call", n, None, list(a))
    yes, no = ("value", run.LEVEL_BOOLEAN, 0xffffff01), ("value", run.LEVEL_BOOLEAN, 0xffffff00)
    inside = call(33, ("value", 7, 20), call(28))
    out = call(21, call(0, call(2, inside, call(571, yes), call(571, no)), no), ("value", 7, 60))
    for expr, want in ((out, True), (call(21, call(0, no, inside), ("value", 7, 15)), False), (call(21, inside), False),
                       (call(21, call(5, inside, no)), True), (call(21, call(6, inside, no)), False), (call(0, no), False),
                       (call(21, no), True), (call(21), False), (("global", 41), False), (None, False), (("...",), False)):
        assert run.never_ends(expr) == want, (expr, want)

    class LookOut(LevelWorld):
        reads_of_threads = 0

        def threads(self):
            self.reads_of_threads += 1
            # (one read in five finds the thread inside what it waits for)
            frame = (33, inside, 0, [33, 2, 0, 21, 0]) if self.reads_of_threads % 5 == 0 else (21, out, 5, [21, 0])
            return [(0x00770003, 77, frame[0], frame[1], frame[2], frame[3])] + LevelWorld.threads(self)
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff),
             20: ((0.5, 0.0, 0.8), 0.0, (4.0, 4.0, 4.0), 0xffff)}
    w, a = level_world_run(kind=LookOut, boxes=boxes)
    s = a.level.summary()
    assert [p[0] for p in w.passed] == [9, 12] and [h["index"] for h in s["hops"]] == [9, 12] and \
        s["endless"] == {"77": [20]}, (w.passed, s["hops"], s["endless"])
    text = "\n".join(run.level_text(dict(s, rows=a.level.rows)))
    assert "script 77's wait on volume 20 never passes" in text, text
    return "11 conditions told apart; volume 20 beside the start left out, 9 and 12 passed at %.0f and %.0f s" % (
        w.passed[0][1], w.passed[1][1])


@check
def level_look_walk():
    """A walk steered by the look's own record. Where a picture
    comes only each 0.8 s, a push is judged as soon as it is over and not two
    pictures later, with the camera still behind; and a view turned since the
    last picture does not send the unit the wrong way. Without the record, or
    with --camera-walk, the walk is the camera's as before."""
    class LateWorld(LevelWorld):
        """LevelWorld whose camera is a picture's, one each LATE seconds; at
        TURNED seconds the view is turned by 90 degrees between two."""
        late, record = 0.8, True
        picture, turned = None, 31.0

        def read(self):
            LevelWorld.read(self)
            if self.turned is not None and self.t >= self.turned:
                self.turned, self.yaw = None, run.off(0.0, self.yaw + 90.0)
            if self.picture is None or self.t - self.picture[0] >= self.late - 1e-6:
                self.picture = (self.t, LevelWorld.values(self)[:2])

        def values(self):
            got = list(LevelWorld.values(self))
            got[0], got[1] = [list(q) for q in self.picture[1]]
            return got
    boxes = {9: ((9.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-6.0, 6.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    value, begin = LevelWatcher.value, run.LevelAnswer.__init__

    def looked(self, spec):
        if spec[0] == run.LOOK_FACING:
            return [self.world.math.radians(self.world.yaw), self.world.math.radians(self.world.pitch)] \
                if self.world.record else None
        return value(self, spec)

    def go(record=True, look=True):
        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.look_walk = look
        LateWorld.record = record
        LevelWatcher.value, run.LevelAnswer.__init__ = looked, noted
        frame = DeviceWorld.FRAME
        try:
            DeviceWorld.FRAME = 0.1
            w, a = level_world_run(kind=LateWorld, boxes=boxes, limit=400.0, walk=0.2)
        finally:
            DeviceWorld.FRAME, LevelWatcher.value, run.LevelAnswer.__init__ = frame, value, begin
        a.level.summary()
        return w, a.level
    w, lv = go()
    w2, lv2 = go(record=False)
    w3, lv3 = go(look=False)
    took = [x.passed[1][1] - 20.0 for x in (w, w2, w3)]
    assert [p[0] for p in w.passed] == [9, 12] and lv.by_look and not lv2.by_look and not lv3.by_look and \
        took[1] == took[2] and took[0] < 0.85 * took[1], (took, w.passed, w2.passed, w3.passed)
    # nobody near: several places of a way in one push, though it is not one that is run
    def told(record):
        LateWorld.record, LateWorld.turned = record, None
        LevelWatcher.value = looked
        try:
            w, lv = fire_world_run(watcher=UnitWatcher, kind=type("LateFire", (FireWorld,), {"record": record}), foe_until=0.0, walk=0.2,
                                   ways={"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                         "avoid": {}, "ways": {12: [[3.0 - k, 2.0 + 0.5 * k, 0.0] for k in range(1, 9)]}})
        finally:
            LevelWatcher.value = value
        assert [p[0] for p in w.passed] == [9, 12], w.passed
        return w.passed[1][1], sum(1 for r in lv.rows if "in one push" in r["what"])
    (at, chained), (at2, chained2) = told(True), told(False)
    assert chained and not chained2 and at < at2, (at, chained, at2, chained2)
    # (none on a planned way: it goes close by edges, and a push over several places ends where the load lets it)
    begin = run.LevelAnswer.begin_way

    def planned(self, *args, **kw):
        begin(self, *args, **kw)
        if self.kept is not None:
            self.kept["planned"] = True
    run.LevelAnswer.begin_way = planned
    try:
        assert told(True)[1] == 0
    finally:
        run.LevelAnswer.begin_way = begin
    assert run.turned_to([0.6, 0.0, 0.8], 90.0)[2] == 0.8 and abs(run.turned_to([0.6, 0.0, 0.8], 90.0)[1] - 0.6) < 1e-9
    return "both volumes in %.0f s by the look, %.0f s by the camera, a picture each 0.8 s; %d pushes over several places " \
        "with nobody near" % (took[0], took[1], chained)


@check
def level_use():
    """A way file's "use" line. The wait is for a shaft under a
    lift; the unit stands on the platform at the way's end, steps up to the
    switch, looks at it, holds the action button, and is carried down.
    Without the line nothing in reach of it brings the unit there; a switch
    that does nothing is let go after so many presses, the other one tried."""
    class LiftWorld(LevelWorld):
        """LevelWorld with the control at CENTRE as a lift's switch: held for 6 reads it lets the platform down."""
        def __init__(self, *a, **k):
            LevelWorld.__init__(self, *a, **k)
            self.centre, self.radius, self.front = [4.0, 0.0, 1.5], 0.3, 180.0
            self.pitch, self.began, self.over = 40.0, None, 0

        def settle(self):
            # (this world's volumes keep a box's place under the control's position's name)
            self.over = self.over + 1 if self.pressed is not None and self.target_taken() else 0
            if self.began is None and self.over >= 6:
                self.began = self.t
            if self.began is not None and self.eye[2] > -6.0:
                self.eye[2] -= 0.5 * self.FRAME

    boxes = {9: ((3.0, 0.0, -4.0), 0.0, (3.0, 3.0, 7.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "holds": {}, "avoid": {}, "file": "stand-in",
            "ways": {9: [[1.0, 0.0, 0.0], [2.0, 0.0, 0.0], [2.9, 0.0, 0.0]]}}

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=LiftWorld, ways=dict(ways, **more))
        return w, a.level
    w, lv = go(120.0, uses={9: [[4.0, 0.0, 0.5]]})
    used = lv.hop.get("uses") or lv.summary()["hops"][0]["uses"]
    assert [q[0] for q in w.passed] == [9] and used["presses"] <= 2 and w.began is not None, (w.passed, used, w.eye)
    w2, _ = go(120.0)
    assert not w2.passed and w2.began is None, (w2.passed, w2.began)
    # the first of two does nothing: the second after USE_TRIES presses
    w3, lv3 = go(200.0, uses={9: [[2.9, 1.0, 0.5], [4.0, 0.0, 0.5]]})
    used3 = lv3.summary()["hops"][0]["uses"]
    assert [q[0] for q in w3.passed] == [9] and run.USE_TRIES < used3["presses"] <= run.USE_TRIES + 2, (w3.passed, used3)
    # one out of reach is nobody's
    w4, lv4 = go(90.0, uses={9: [[8.0, 0.0, 0.5]]})
    assert not w4.passed and "uses" not in lv4.summary()["hops"][0], w4.passed
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1 0\nuse 9 1 2 3\nuse 9 4 5 6\n")
        assert run.read_ways(path)["uses"] == {9: [[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]]}
    return "the lift set going at %.0f s with %d press, the wait passed at %.0f s; without the line not in 120 s; the second of " \
        "two switches after %d presses" % (w.began, used["presses"], w.passed[0][1], used3["presses"])


@check
def level_switch_on_way():
    """A way file's "press" line: a switch beside the way opens what lies
    across it. The unit stops at the way's place nearest to the switch, uses
    it until something near it has moved, once, and walks on; without the
    line the way stays shut. The line belongs to a way that leads into the
    one walked, too."""
    class SwitchWorld(LevelWorld):
        """LevelWorld with a wall at x 5 that the control at 2.0 0.9 takes away: held for 6 reads, its arm swings."""
        def __init__(self, *a, **k):
            LevelWorld.__init__(self, *a, **k)
            self.centre, self.radius, self.front = [2.0, 1.1, 1.5], 0.3, -90.0
            self.over, self.used = 0, None

        def settle(self):
            self.over = self.over + 1 if self.pressed is not None and self.target_taken() else 0
            if self.used is None and self.over >= 6:
                self.used = self.t
            if (self.used is None or self.t < self.used + 3.0) and self.eye[0] > 5.0:
                self.eye[0] = 5.0

    class SwitchWatcher(UnitWatcher):
        """UnitWatcher with a machine (60) beside the switch and one far off (61) that moves all the while."""
        def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
            return [(60, run.OBJECT_MACHINE, 0x3d0000), (61, run.OBJECT_MACHINE, 0x3e0000)] if run.OBJECT_MACHINE in types else []

        def read_at(self, address, size):
            w, at = self.world, run.MACHINE_AT
            if address not in (0x3d0000, 0x3e0000):
                return UnitWatcher.read_at(self, address, size) if address < 0x3d0000 else None
            raw = bytearray(size)
            struct.pack_into("<3f", raw, at["centre"], *((3.0, 1.5, 1.0) if address == 0x3d0000 else (40.0, 0.0, 1.0)))
            struct.pack_into("<f", raw, at["open"], w.t if address == 0x3e0000 else 0.0 if w.used is None else
                             min(1.0, (w.t - w.used) / 3.0))
            return bytes(raw)
    SwitchWorld.watcher_class = SwitchWatcher
    SwitchWorld.body = SwitchWorld.shield = 1.0
    SwitchWorld.foe, SwitchWorld.foe_until = [90.0, 90.0, 1.0], -1.0
    boxes = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "holds": {}, "avoid": {}, "file": "stand-in",
            "ways": {9: [[1.0, 0.0, 0.0], [2.0, 0.2, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0], [8.0, 0.0, 0.0]]}}

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=SwitchWorld, cell=0, fine=0, ways=dict(ways, **more))
        return w, a.level
    w, lv = go(120.0, presses={9: [[2.0, 1.1, 0.5]]})
    s = lv.summary()["switches"]
    assert [q[0] for q in w.passed] == [9] and w.used and len(s) == 1 and 1 <= s[0]["presses"] <= 3 and s[0]["moved"] == [60], (
        w.passed, w.used, s, [q["what"] for q in lv.rows][-12:])
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "The switch beside the way to volume 9, at 2.0 1.1 0.5" in text and "it moved object 60" in text, text
    w2, lv2 = go(120.0)
    assert not w2.passed and w2.used is None and not lv2.summary()["switches"], (w2.passed, w2.used)
    # the way in two pieces, the switch beside the first of them
    line = ways["ways"][9]
    w3, lv3 = go(120.0, ways={7: line[:3], 9: line[2:]}, presses={7: [[2.0, 1.1, 0.5]]})
    assert [q[0] for q in w3.passed] == [9] and [n["moved"] for n in lv3.summary()["switches"]] == [[60]], (
        w3.passed, lv3.summary()["switches"])
    return "used at %.0f s with %d press%s, passed at %.0f s; without the line not in 120 s" % (
        w.used, s[0]["presses"], "" if s[0]["presses"] == 1 else "es", w.passed[0][1])


@check
def level_cut():
    """A way file's "cut" and "blade" lines: two things hang there that only
    a blade takes anything from. The unit takes the blade that lies at the
    line's place in place of its empty weapon, goes to each and strikes until
    it is gone, and only then to the waits; not before a script global tells
    that it is time, and not at all without the lines."""
    class CutWorld(ArmsWorld):
        """ArmsWorld with the named objects 380 and 379, struck at the marks 91 and 92 by weapon 12 alone."""
        def __init__(self, *a, **k):
            ArmsWorld.__init__(self, *a, **k)
            self.hung, self.struck_at = {380: 1.0, 379: 1.0}, {91: [3.0, -3.5, 1.8], 92: [-2.5, -4.0, 1.8]}
            self.flags, self.was_struck, self.first_blow = {31: 0}, False, None

        def read(self):
            ArmsWorld.read(self)
            if self.t >= 40.0:
                self.flags[31] = 1
            on = self.pressed is not None and self.buttons.get(self.pressed) == "right-trigger"
            if on and not self.was_struck and self.held_weapons[self.slot][0] == 12:
                for thing, mark in ((380, 91), (379, 92)):
                    if run.flat(self.unit(), self.struck_at[mark]) <= 1.3 and \
                            abs(run.off(self.yaw, run.bearing(self.eye, self.struck_at[mark]))) <= 30.0:
                        self.first_blow = self.first_blow or self.t
                        self.hung[thing] = max(0.0, self.hung[thing] - 0.4)
            self.was_struck = on

    class CutWatcher(ArmsWatcher):
        def named_object(self, name):
            return {380: 0x10000 * 41, 379: 0x10000 * 42, 91: 0x10000 * 43, 92: 0x10000 * 44}.get(name)

        def value(self, spec):
            return self.world.flags[31] if spec[0] == run.script_global_spec(31) else ArmsWatcher.value(self, spec)

        def read_at(self, address, size):
            w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
            if idx in (40, 41) and at == run.OBJECT_VITALITY:
                return struct.pack("<4f", 1.0, 0.0, w.hung[380 if idx == 40 else 379], 0.0)
            if idx in (42, 43) and at == run.UNIT_CENTRE:
                return struct.pack("<3f", *w.struck_at[91 if idx == 42 else 92])
            if at == 0 and 10 <= idx <= 12:
                return struct.pack("<i", 0x7000 + (4 if idx == 12 else 1))     # (weapon 12 is of a kind of its own)
            return ArmsWatcher.read_at(self, address, size) if idx < 10 or at == run.WEAPON_ROUNDS or idx == 12 else None

        def record(self, group, handle):
            return None
    rule = {"cuts": {9: {"tests": [(31, "is", 1)], "things": [(380, 91), (379, 92)]}}, "blades": {9: [[1.0, 2.5, 0.0]]}}
    ways = {"ways": {}, "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    go = lambda **kw: fire_world_run(watcher=CutWatcher, kind=CutWorld, foe_until=-1.0, foe=(30.0, 30.0, 1.0), fight=True,
                                     rounds=((0, 0), (30, 0)), lying=[[1.0, 2.5, 1.0], [30, 90]], limit=260.0, **kw)
    w, lv = go(ways=dict(ways, **rule))
    w2, lv2 = go(ways=dict(ways))
    s = lv.summary()["struck down"]
    assert [n["object"] for n in s] == [380, 379] and all(n["gone"] and n["strokes"] >= 3 for n in s) and w.first_blow > 40.0 and \
        [q[0] for q in w.passed] == [9, 12], (s, w.hung, w.first_blow, w.passed, [q["what"] for q in lv.rows][-14:])
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "Object 380, struck at with a blade" in text and "down at" in text, text
    assert w2.hung == {380: 1.0, 379: 1.0} and not lv2.summary()["struck down"], (w2.hung, lv2.summary()["struck down"])
    # with no script waiting for anything a set back is seen all the same, and the way walked before it is not gone on with
    class NoWaitWorld(CutWorld):
        def __init__(self, start, boxes, waits, **k):
            CutWorld.__init__(self, start, boxes, (), **k)
    w3, lv3 = fire_world_run(watcher=CutWatcher, kind=NoWaitWorld, foe_until=-1.0, foe=(30.0, 30.0, 1.0), fight=True, back_at=48.0,
                             rounds=((0, 0), (30, 0)), lying=[[1.0, 2.5, 1.0], [30, 90]], limit=200.0, ways=dict(ways, **rule))
    assert w3.backs == 1 and len(lv3.backs) == 1 and abs(lv3.backs[0]["run second"] - 48.0) < 3.0 and not lv3.passed and \
        not any(w3.hung.values()), (w3.backs, lv3.backs, w3.hung, [q["what"] for q in lv3.rows][-12:])
    # a gun dropped beside one of three places is no blade; of one place's line, what lies there is
    three = [[0.0, 0.0, 0.0], [9.0, 0.0, 0.0], [0.0, 9.0, 0.0]]
    lie = [("blade", 1, [0.1, 0.0, 0.0]), ("blade", 2, [9.0, 0.2, 0.0]), ("gun", 3, [0.0, 8.5, 0.0]), ("gun", 4, [4.0, 4.0, 0.0])]
    assert run.blade_kinds(lie, three) == {"blade"} and run.blade_kinds(lie, three[2:]) == {"gun"} and \
        run.blade_kinds(lie, []) == set() and run.blade_kinds([], three) == set()
    # the lines read, and one without the other refused
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "way.txt")
        with open(path, "w") as f:
            f.write("level 7\ncut 9 global 31 is 1 380/91 379/92\nblade 9 1.0 2.5 0.0\n")
        assert (lambda got: (got["cuts"], got["blades"]))(run.read_ways(path)) == (rule["cuts"], rule["blades"])
        for bad in ("cut 9 380/91\n", "cut 9 380\nblade 9 1 2 0\n", "cut 9 global 31 380/91\nblade 9 1 2 0\n"):
            with open(path, "w") as f:
                f.write(bad)
            try:
                run.read_ways(path)
            except ValueError:
                continue
            raise AssertionError("taken: %r" % bad)
    return "both down at %.0f s with %d strokes; without the lines never" % (s[-1]["gone"], sum(n["strokes"] for n in s))


@check
def level_kept_files():
    """Every way file kept in ways/ reads, each for a level of its own; a volume that a rule names (a place to stand, edges, a
    wait too early, something to strike, a flight) is one the file leads to or has among its goals; and a flight has the place
    of its vehicle."""
    folder, levels, places = os.path.join(HERE, "ways"), {}, 0
    for name in sorted(n for n in os.listdir(folder) if n.endswith(".txt")):
        got = run.read_ways(os.path.join(folder, name))
        assert got["level"] is not None and got["level"] not in levels, (name, got["level"], levels)
        levels[got["level"]] = name
        known = set(got["ways"]) | {v for g in got.get("goals") or [] for v in g} | set(got["flies"])
        for rule in ("stands", "edges", "afters", "cuts", "blades", "flies", "boards", "holds"):
            lost = [v for v in got.get(rule) or () if v not in known]
            assert not lost or not got.get("goals"), (name, rule, lost)       # (without goals any volume may be asked for)
        assert set(got["flies"]) <= set(got["boards"]) and set(got["cuts"]) <= set(got["blades"]), name
        places += sum(len(q) for q in got["ways"].values())
    assert len(levels) >= 6, levels
    return "%d files, %d places" % (len(levels), places)


@check
def level_other_way():
    """A way file's "or" line: one door of two opens, by chance. At the
    first way's door, which stays shut, the unit takes the file's other way
    to the volume; without the line it does not get there."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.2, 0.0, 0.0], [3.5, 0.0, 0.0], [5.2, 0.0, 0.0], [7.0, 0.0, 0.0]]},
            "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    keep, worlds, flags = (run.LevelAnswer.read_doors, run.WAY_JUMP), [], {}
    other = [[2.2, 0.0, 0.0], [2.4, -3.0, 0.0], [5.5, -3.0, 0.0], [6.0, -1.0, 0.0], [7.0, 0.0, 0.0]]

    def read_doors(self, second):
        u = worlds[-1].unit()
        self.doors_near = {5: {"index": 5, "second": second, "centre": [4.0, 0.0, u[2] + 0.3], "away": run.flat(u, (4.0, 0.0)),
                               "radius": 1.5, "open": 0.0, "state": "shut", "flags": 0, "front": True, "others": 0}}
        self.door_states = {5: "shut"}
        if flags:
            self.door_states[6] = "shut"
            self.door_places = {5: [4.0, 0.0, u[2] + 0.3], 6: [4.0, -3.0, u[2] + 0.3]}
            self.door_held = dict((idx, bool(f & run.DOOR_NOT_ITSELF)) for idx, f in flags.items())
        return self.doors_near

    class World(WallWorld):
        def __init__(self, *args, **kw):
            worlds.append(self)
            WallWorld.__init__(self, *args, **kw)
    got = []
    try:
        run.LevelAnswer.read_doors = read_doors
        for more in ({"ors": {9: [list(other)]}}, {}):
            got.append(level_world_run(limit=240.0, boxes=boxes, waits=(9,), kind=World, cell=0, fine=0, walls=(
                ((4.0, -1.5), (4.0, 30.0)),), ways=dict(ways, ways={9: list(ways["ways"][9])}, **more)))
    finally:
        run.LevelAnswer.read_doors, run.WAY_JUMP = keep
    (w, a), (x, b) = got
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and s["other ways"] == {"9": 1}, (w.passed, s["other ways"], [q["what"] for q in a.level.rows][-12:])
    assert "The way to volume 9 was changed for another of the file's at a shut door, 1 time" in "\n".join(
        run.level_text(dict(s, rows=a.level.rows)))
    assert not x.passed, x.passed
    # a door that opens for nobody who comes near: the other way from the start, with no stand at it
    flags.update({5: run.DOOR_NOT_ITSELF, 6: 0})
    try:
        run.LevelAnswer.read_doors = read_doors
        for both in (0, run.DOOR_NOT_ITSELF):
            flags[6] = both
            got.append(level_world_run(limit=240.0, boxes=boxes, waits=(9,), kind=World, cell=0, fine=0, walls=(
                ((4.0, -1.5), (4.0, 30.0)),), ways=dict(ways, ways={9: list(ways["ways"][9])}, ors={
                    # (it begins past the first way's door, for a unit that turns back from there)
                    9: [[[5.2, 0.0, 0.0], [3.5, 0.0, 0.0]] + other]})))
    finally:
        run.LevelAnswer.read_doors = keep[0]
    (y, c), (z, d) = got[2:]
    assert [q[0] for q in y.passed] == [9] and y.passed[0][1] < w.passed[0][1] - 20.0 and not c.level.other_ways and any(
        "does not open by itself: another of the file's ways" in q["what"] for q in c.level.rows), (
            y.passed, w.passed, [q["what"] for q in c.level.rows][-12:])
    assert not any("does not open by itself" in q["what"] for q in d.level.rows)
    return "passed at %.0f s by the other way, at %.0f s where the first way's door opens for nobody; without the line not in " \
        "240 s" % (w.passed[0][1], y.passed[0][1])


@check
def level_flight():
    """A way file's "board" and "fly" lines: a volume in the air. The unit
    walks round a vehicle to its side, takes the seat, flies along the
    places over a wall it cannot pass on foot, stays in the air until the
    wait has passed, and gets out over the flight's end; one that somebody
    drives, one that is a wreck and one that lies on its back are left alone;
    without the lines it does not get there. And the four new lines as the
    file has them."""
    class FlyWorld(RuleWorld):
        """RuleWorld with a vehicle (40) at 4.0 3.0, facing along x; the action button, held within 1.1 of its middle with
        the view on it, puts the unit in, and again takes it out. In it the move stick ahead flies where the view points."""
        AT, SPEED_AIR = [4.0, 3.0, 1.0], 6.0

        def __init__(self, *a, **k):
            RuleWorld.__init__(self, *a, **dict(k, circle=0.0, foe_until=-1.0))
            self.car, self.inside_car, self.taken, self.left_car, self.held_for, self.done = list(self.AT), False, None, None, 0, False

        def read(self):
            was = list(self.eye)
            RuleWorld.read(self)
            if self.inside_car:
                ahead, d = self.sticks["left"][1], self.direction()
                self.car = [max(1.0, c + x * ahead * self.SPEED_AIR * self.FRAME) if k == 2 else c + x * ahead * self.SPEED_AIR * self.FRAME
                            for k, (c, x) in enumerate(zip(self.car, d))]
                self.eye = [self.car[0], self.car[1], self.car[2] + 0.6]
            elif self.eye[0] > 8.0 and was[0] <= 8.0 and self.left_car is None:
                self.eye[0] = 8.0           # (a cliff: nobody goes on from there on foot)
            if not self.inside_car and self.left_car is not None and self.eye[2] > 1.6:
                self.eye[2] = max(1.6, self.eye[2] - 3.0 * self.FRAME)
            self.held_for = self.held_for + 1 if self.pressed is not None else 0
            self.done = self.done and self.held_for > 0
            if self.held_for >= 6 and not self.done:
                if self.inside_car:
                    self.done, self.inside_car, self.left_car = True, False, self.t
                elif run.flat(self.eye, self.car) <= 1.1 and abs(run.off(self.yaw, run.bearing(self.eye, self.car))) <= 25.0:
                    self.done, self.inside_car, self.taken = True, True, self.t

    class FlyWatcher(RuleWatcher):
        """RuleWatcher with the vehicle, and three nobody can take: one driven (41), a wreck (42), one on its back (43)."""
        THINGS = {41: [2.5, 3.0, 1.0], 42: [3.0, 2.2, 1.0], 43: [3.0, 3.8, 1.0]}

        def objects(self, types=run.OBJECT_UNIT_TYPES, most=run.OBJECT_MOST):
            return (RuleWatcher.objects(self, types, most) if 0 in types else []) + (
                [(k, 1, 0x10000 * (k + 1)) for k in (40, 41, 42, 43)] if 1 in types else [])

        def object_type(self, handle):
            return 1 if 40 <= handle & 0xffff <= 43 else 0

        def read_at(self, address, size):
            w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
            if idx == 1 and at == run.OBJECT_PARENT:
                return struct.pack("<i", 0x00010028 if w.inside_car else -1)
            if at == run.UNIT_SEAT:
                return struct.pack("<h", 0)
            if idx == 50:
                return struct.pack("<i", -1)            # (the driver of 41 has no sibling)
            if idx not in (40, 41, 42, 43):
                return RuleWatcher.read_at(self, address, size)
            raw = bytearray(0x138)
            struct.pack_into("<2i", raw, 0x10, 0x00010032 if idx == 41 else -1, -1)
            struct.pack_into("<3f", raw, run.UNIT_CENTRE, *(w.car if idx == 40 else self.THINGS[idx]))
            struct.pack_into("<3f", raw, run.VEHICLE_FACING, 1.0, 0.0, 0.0)
            struct.pack_into("<3f", raw, run.VEHICLE_UP, 0.0, 0.0, -1.0 if idx == 43 else 1.0)
            if idx == 42:
                raw[run.VEHICLE_WRECK[0]] |= run.VEHICLE_WRECK[1]
            return bytes(raw[at:at + size])
    boxes = {9: ((40.0, 0.0, 12.0), 0.0, (16.0, 6.0, 6.0), 0xffff), 12: ((60.0, 4.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1 0\nway 9 1 0 0 2 1 0\nor 9 1 1 0 0 3 0 0\npress 9 1 1 0\nonce 9 12\n"
                    "board 9 4 3 0\nfly 9 6 3 4 20 0 11 40 0 11 52 0 10 60 0 0.5\nway 12 60 0 0 60 2 0 60 4 0\n")
        ways = run.read_ways(path)
        assert ways["once"] == {9, 12} and ways["ors"] == {9: [[[1.0, 0.0, 0.0], [3.0, 0.0, 0.0]]]} and ways["presses"] == {9: [[1.0, 1.0, 0.0]]} and \
            ways["boards"][9] == [[4.0, 3.0, 0.0]] and len(ways["flies"][9]) == 5, ways
        for bad in ("fly 9 1 2 3\n", "or 9 1 1 2 3\n"):
            with open(path, "w") as f:
                f.write(bad)
            try:
                run.read_ways(path)
            except ValueError:
                continue
            raise AssertionError("taken: %r" % bad)
    del ways["ors"], ways["presses"]
    keep, got = (DeviceWorld.FRAME,), []
    try:
        DeviceWorld.FRAME = 0.05
        for w in (ways, dict(ways, flies={}, boards={})):
            got.append(fire_world_run(watcher=FlyWatcher, kind=FlyWorld, ways=w, boxes=boxes, fight=True, limit=150.0, read_every=0.1))
    finally:
        DeviceWorld.FRAME = keep[0]
    (w, lv), (x, _) = got
    told = [q["what"] for q in lv.rows]
    s = lv.summary()
    assert w.taken and [q[0] for q in w.passed] == [9, 12] and w.left_car > w.passed[0][1], (
        w.taken, w.passed, w.left_car, w.eye, s["flights"], told[-15:])
    assert [n["volume"] for n in s["flights"]] == [9] and s["flights"][0]["to"] and s["flights"][0]["seat"] == 0, s["flights"]
    assert any("object 40 at" in q for q in told) and not any("object 4%d at" % k in q for k in (1, 2, 3) for q in told), told
    assert "In a vehicle's seat 0 from" in "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert x.taken is None and not x.passed, (x.taken, x.passed)

    # A volume in the air that the scripts wait for only once the player sits in a vehicle: an "onward" line leads to it
    class LaterWorld(FlyWorld):
        def threads(self):
            keep = self.waits
            if keep and keep[0] == 12 and self.taken is None:
                self.waits = []
            got = FlyWorld.threads(self)
            self.waits = keep
            return got
    later = dict(ways, goals=[[9], [12]], once={9}, onwards={9: (12, 0.0)}, boards={12: ways["boards"][9]}, flies={12: ways["flies"][9]},
                 ways={9: [[1.0, 0.0, 0.0], [2.0, 1.0, 0.0]], 12: [[2.0, 1.0, 0.0], [2.6, 1.0, 0.0]]})
    got, over = [], {9: ((2.0, 1.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: boxes[9]}
    try:
        DeviceWorld.FRAME = 0.05
        for q in (later, dict(later, onwards={})):
            got.append(fire_world_run(watcher=FlyWatcher, kind=LaterWorld, ways=q, boxes=over, fight=True, limit=150.0, read_every=0.1))
    finally:
        DeviceWorld.FRAME = keep[0]
    (y, ly), (z, lz) = got
    assert [q[0] for q in y.passed] == [9, 12] and y.passed[0][1] < y.taken < y.passed[1][1] < y.left_car, (
        y.taken, y.passed, y.left_car, y.eye, ly.summary()["flights"], [q["what"] for q in ly.rows][-15:])
    assert [q[0] for q in z.passed] == [9] and z.taken is None, (z.taken, z.passed)
    # and a volume of a "once" line is not gone for again, whichever script asks
    assert (77, 9) not in ly.goal_waits([(77, 9), (77, 12)]) and (77, 12) in ly.goal_waits([(77, 9), (77, 12)]), ly.passed
    # (nor one before a goal that has passed, in a run that began after it)
    ly.passed, before = [(77, 12)], ly.passed
    assert (77, 9) not in ly.goal_waits([(77, 9), (77, 12)]), (ly.goals(), ly.passed)
    ly.passed = []
    assert ly.goal_waits([(77, 9), (77, 12)]) == [(77, 9), (77, 12)], (ly.goals(), ly.passed)
    ly.passed = before
    # (beside an edge the unit steps back only to where it, or the way, has been)
    ways, track, ly.track = ly.ways, ly.track, [{"at": [float(k), 0.0, 1.0]} for k in range(5)]
    ly.passed, ly.target, ly.kept, spot = [], (77, 9), None, [4.0, 0.0, 1.0]
    got = [ly.footing(spot, 90.0, 1.0)]
    ly.ways = dict(ways, edges={9}, ways={9: [[4.0, 0.0, 0.0], [4.0, -3.0, 0.0]]})
    got += [ly.footing(spot, d, 1.0) for d in (90.0, 180.0, 0.0, -90.0)]
    ly.target = (77, 12)
    got.append(ly.footing(spot, 90.0, 1.0))
    assert ly.frame is not None and got == [True, False, True, False, True, True], (got, ly.frame)
    ly.ways["avoid"] = {9: [(5.0, 2.0, 1.0)], 12: [(8.0, 2.0, 1.0)]}
    assert ly.edge_holes() == [], ly.edge_holes()
    ly.target = (77, 9)
    assert len(ly.edge_holes()) == 1 and ly.edge_holes()[0][2] == 1.0, ly.edge_holes()
    ly.ways, ly.track, ly.target = ways, track, None
    # (nor one of an "over" line, once the level's script globals tell that the story is past it)
    ly.passed, value = [], ly.watch_value
    for told, left in ((1, [(77, 12)]), (0, [(77, 9), (77, 12)]), (None, [(77, 9), (77, 12)])):
        ly.watch_value = lambda spec: told
        ly.ways = dict(ly.ways, overs={9: {"tests": [(23, "is", 1)], "most": 900.0}})
        assert ly.goal_waits([(77, 9), (77, 12)]) == left, (told, left)
    ly.passed, ly.watch_value = before, value
    del ly.ways["overs"]
    # (while the wait for a flight is too early the unit stays by the vehicles, whoever a script wants dead)
    early, flown, ly.early, ly.flown = ly.early, ly.flown, {}, set()
    got = [ly.flight_waited()]
    for ly.early, ly.flown in (({(77, 12): {"to": None}}, set()), ({(77, 12): {"to": 5.0}}, set()),
                               ({(77, 12): {"to": None}}, {12}), ({(77, 9): {"to": None}}, set())):
        got.append(ly.flight_waited())
    assert got == [False, True, False, False, False], got
    # (and so with no script asking for it yet: the goal after the last one passed, or after the one in whose box the unit stands)
    ly.early, ly.flown, value, at, box = {}, set(), ly.watch_value, ly.unit_at, ly.read_box(9)
    ly.ways, got = dict(ways, afters={12: {"tests": [(33, "not", 0)], "most": 900.0}}), []
    inside = run.volume_centre(*[box["volume " + k] for k in ("position", "forward", "up", "extents")])
    for told, ly.passed, ly.unit_at in ((0, [(77, 9)], inside), (1, [(77, 9)], inside), (0, [(77, 12)], inside), (0, [], inside),
                                        (0, [], [900.0, 900.0, 0.0])):
        ly.watch_value = lambda spec: told
        got.append(ly.flight_waited())
    ly.early, ly.flown, ly.watch_value, ly.unit_at, ly.ways, ly.passed = early, flown, value, at, ways, before
    assert got == [True, False, False, True, False], (got, ly.goals())
    return "in the seat at %.0f s, the first wait passed in the air at %.0f s, out at %.0f s, the next on foot at %.0f s" % (
        w.taken, w.passed[0][1], w.left_car, w.passed[1][1])


@check
def port_base_of_its_own():
    """Each run has a base for the game's network ports that no other
    program holds; one given by --env is left as it is."""
    import socket
    base = run.port_base()
    assert run.PORT_BASE_FIRST <= base < run.PORT_BASE_FIRST + run.PORT_BASE_STEP * run.PORT_BASES, base
    held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        held.bind(("", base + run.PORT_NUMBERS[3]))
        assert run.port_base() != base
    finally:
        held.close()
    return "a base with one of its ports held is passed over"


@check
def level_search_to_way():
    """A unit that stood too far from the way file's way to join
    it searches; once the search brings it to that way the search ends and
    the way is walked, twice for one wait at most."""
    walls = [((1.5, -2.0), (1.5, 3.0)), ((1.5, 3.0), (-2.0, 3.0)), ((1.5, -2.0), (-2.0, -2.0))]
    boxes = {9: ((12.0, 0.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    # (its nearest place 6.3 from the start, round the pocket's corner)
    line = [[3.0, -5.6, 0.0], [5.0, -5.6, 0.0], [7.0, -4.0, 0.0], [9.0, -2.0, 0.0], [11.0, -0.5, 0.0], [12.0, 0.5, 0.0]]

    def go(path):
        return level_world_run(limit=2400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=1.0, ways={
            "level": None, "start": (0.0, 0.0, 1.0, 0.0), "ways": {9: path}, "holds": {}, "avoid": {}, "file": "stand-in"})
    w, a = go(line)
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and [x["ended"] for x in s["searches"]] == ["the way file's way was come to"] and \
        s["way file"]["walked"][-1]["joined"] and s["way file"]["walked"][-1]["reached"] >= 2, (
            w.passed, s["searches"], s["way file"]["walked"])
    # a way whose places lead into a wall: joined again twice, then the search is left to find its own
    w2, a2 = go([[-2.6, 0.5, 0.0], [-1.0, 0.5, 0.0], [12.0, 0.5, 0.0]])
    s2 = a2.level.summary()
    joins = [x for x in s2["searches"] if x["ended"] == "the way file's way was come to"]
    assert len(joins) <= run.SEARCH_JOINS and [q[0] for q in w2.passed] == [9], (s2["searches"], w2.passed)
    # a goal taken out of the file while it is searched for is given up, and the wait for the next one gone for
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")

        def write(goals):
            with open(path, "w") as f:
                f.write("level 30\nstart 0 0 1 0\ngoals %s\n" % goals)
        write("9 7")

        class Rewritten(WallWorld):
            done = None

            def read(self):
                if self.done is None and self.t >= 120.0:
                    self.done = self.t
                    write("7")
                WallWorld.read(self)
        shut = [((10.0, -2.0), (10.0, 3.0)), ((10.0, 3.0), (14.0, 3.0)), ((14.0, 3.0), (14.0, -2.0)), ((14.0, -2.0), (10.0, -2.0))]
        _, a3 = level_world_run(limit=300.0, boxes={**boxes, 7: ((4.0, 6.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                                also=(42, 7), kind=Rewritten, walls=shut, cell=1.0, ways=run.read_ways(path))
        s3 = a3.level.summary()
        assert [h["index"] for h in s3["hops"]] == [9, 7] and s3["searches"][0]["ended"] == "the volume is no goal any more" and \
            120.0 <= s3["searches"][0]["to"] <= 123.0, (s3["hops"], s3["searches"])
    return "searched %.0f s, then %d places of the way, in the box at %.0f s; a way into a wall joined %d times in a search; " \
        "a goal taken out given up %.1f s after" % (
            s["searches"][0]["to"] - s["searches"][0]["from"], s["way file"]["walked"][-1]["reached"], w.passed[0][1],
            len(joins), s3["searches"][0]["to"] - 120.0)


@check
def level_carried():
    """A box placed on an object is where the object's node has it
    now, as the game works it out; it is gone for only while it stands, the
    walk to it ends when it moves off, and one whose object is not in the
    level is left alone as before."""
    import struct
    names, tags, scenario = 0x10000, 0x20000, 0x30000
    volumes, model, nodes, thing, definition = 0x40000, 0x50000, 0x60000, 0x70000, 0x80000

    class CarrierWatcher(LevelWatcher):
        """Volume 9's box in the frame of node 1 of object 7, which the level names 102."""
        base = run.IMAGE_BASE

        def __init__(self, world):
            LevelWatcher.__init__(self, world)
            self.addresses = {"g_object_indices_by_name": 0x1000, "g_tag_instances": 0x1004, "g_scenario": 0x1008}

        def object_address(self, handle):
            return thing if handle & 0xffff == 7 else None

        def read_at(self, address, size):
            w = self.world
            known = {0x1000: ("<I", names), 0x1004: ("<I", tags), 0x1008: ("<I", scenario),
                     scenario + 0x10c: ("<I", volumes), volumes + 0x44 * 9 + 8: ("<i", 0x1234),
                     names + 4 * 102: ("<i", 0x120007), names + 4 * 103: ("<i", -1),
                     thing: ("<I", 0xe1230005), thing + 0x116: ("<h", 0x200),
                     tags + 16 * 5 + 8: ("<I", definition), definition + 0x38: ("<i", 0x770006),
                     tags + 16 * 6 + 8: ("<I", model), model + 0x78: ("<i", 2), model + 0x7c: ("<I", nodes),
                     nodes: ("<i", 0x99), nodes + 0x5c: ("<i", 0x1234)}
            if address in known:
                raw = struct.pack(*known[address])
                return raw if len(raw) == size else None
            if address == thing + 0x200 + 0x34 and size == 0x34:
                # half the size again, turned a quarter to the left
                return struct.pack("<13f", 1.5, 0, 1, 0, -1, 0, 0, 0, 0, 1, *w.carrier())
            return None

    class CarrierWorld(LevelWorld):
        """The object goes along x, stands from 40 to 55 s, goes on, and
        stands for good from 70 s."""
        watcher_class = CarrierWatcher

        def carrier(self):
            t = self.t
            return [52.0 - min(t, 40.0) - (0.6 * (min(t, 70.0) - 55.0) if t > 55.0 else 0.0), 1.0, 0.0]

        def inside_box(self, k):
            if k != 9:
                return LevelWorld.inside_box(self, k)
            x, y, _ = self.carrier()
            u = self.unit()
            return abs(u[0] - x - 0.25) < 0.5 and abs(u[1] - y + 0.25) < 0.5

    # its middle 0.25 to each side of the node (the game scales the box's place, not its extents)
    carried = {9: ((0.0, 0.0, 0.5), 0.0, (1.0, 1.0, 2.0), 102), 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w, a = level_world_run(kind=CarrierWorld, boxes=carried, waits=(9, 12), limit=260.0)
    gone, b = level_world_run(kind=CarrierWorld, boxes={9: carried[9][:3] + (103,), 12: carried[12]}, waits=(9, 12),
                              limit=80.0)
    told = [r["what"] for r in a.level.rows]
    first = [r for r in a.level.rows if "is carried by object 7" in r["what"]]
    assert [r["what"].endswith("it stands") for r in first][:4] == [False, True, False, True], [r["what"] for r in first]
    assert [t for t in told if "moved off with object 7: the walk to it ends" in t], told[:60]
    assert [k for k, _ in w.passed] == [9, 12] and w.passed[0][1] > 70.0, w.passed
    alone = [r["what"] for r in b.level.rows if "placed on an object (its object name 103): left alone" in r["what"]]
    assert alone and not gone.passed, (alone, gone.passed)
    box = run.carried_box(CarrierWatcher(w), 9, {"volume object": 102, "volume position": [1.0, 0.0, 0.0],
                                                 "volume forward": [1.0, 0.0, 0.0], "volume up": [0.0, 0.0, 1.0]})
    at = w.carrier()
    assert [round(c, 4) for c in box["volume position"]] == [round(at[0], 4), round(at[1] + 1.5, 4), 0.0] and \
        box["volume forward"] == [0.0, 1.0, 0.0] and box["volume up"] == [0.0, 0.0, 1.0] and \
        box["carried by"] == 7, box
    return "stood from %.0f, moved off, stood again; passed at %.0f s; one with no object left alone" % (
        [r["run second"] for r in first if r["what"].endswith("it stands")][0], w.passed[0][1])


@check
def plan_carried():
    """The surfaces of an object that moves, in plan.py: read once
    from its model's collision meshes, each placed where its node's matrix
    is at the moment of the question. A wall of the object is between two
    places while it stands there and not once the object has gone on, nor
    for a question that does not name it; its floor is laid out for a way
    where it stands, and again once it has moved; an object with no
    collision model has none."""
    import plan
    tags, thing, definition, model, shape = 0x100000, 0x200000, 0x300000, 0x400000, 0x500000
    regions, looks, meshes, bare = 0x600000, 0x610000, 0x620000, 0x700000
    at = [10.0, 0.0, 0.0]

    class Memory:
        reads = 0

        def words(self):
            got = {thing: ("<I", 0xe0000005), thing + run.CARRIER_MATRICES: ("<h", 0x200), bare: ("<I", 0xe0000008),
                   bare + run.CARRIER_MATRICES: ("<h", 0x200),
                   tags + 16 * 5 + 8: ("<I", definition), definition + run.CARRIER_MODEL: ("<I", 0xe0000006),
                   tags + 16 * 6 + 8: ("<I", model), tags + 16 * 7 + 8: ("<I", shape), tags + 16 * 8 + 8: ("<I", 0x710000),
                   0x710000 + run.CARRIER_MODEL: ("<I", 0xffffffff),
                   shape + plan.SHAPE_REGIONS: ("<iI", 1, regions), regions + plan.SHAPE_LOOKS: ("<iI", 2, looks),
                   looks + plan.SHAPE_MESHES: ("<iI", 2, meshes), meshes: ("<h", 0), meshes + plan.SHAPE_MESH: ("<h", 1)}
            for node, turned in ((0, (1, 0, 0, 0, 1, 0)), (1, (0, 1, 0, -1, 0, 0))):
                got[thing + 0x200 + run.CARRIER_MATRIX * node] = ("<13f", 1.0) + turned + (0, 0, 1) + tuple(at)
            return got

        def bytes(self, address, size):
            if address == model:
                Memory.reads += 1
                return struct.pack("<64I", *([0] * 10 + [plan.SHAPE_GROUP, 0xffffffff, 0, plan.SHAPE_GROUP, 0xe0000007] + [0] * 49))
            raw = struct.pack(*self.words()[address]) if address in self.words() else None
            return raw if raw is not None and len(raw) == size else None

        def get(self, address, form):
            raw = self.bytes(address, struct.calcsize(form))
            return None if raw is None else struct.unpack(form, raw)

        def word(self, address):
            got = self.get(address, "<I")
            return got[0] if got else 0

    class Mesh:
        """Mesh 0 a floor 4 by 4, mesh 1 a wall across its node's x, 1 ahead."""
        @staticmethod
        def polygons(memory, mesh):
            if mesh == meshes + plan.SHAPE_POLYGONS:
                return [([[-2, -2, 0], [2, -2, 0], [2, 2, 0], [-2, 2, 0]], [0, 0, 1])]
            return [([[1, -2, 0], [1, 2, 0], [1, 2, 3], [1, -2, 3]], [1, 0, 0])]
    p = plan.Planner(type("Source", (), {"Mesh": Mesh}), Memory())
    p.level, p.surfaces, laid = lambda: None, lambda eye: [], []
    on, ask = [thing, tags], {"id": 1, "eye": [10.0, -1.0, 1.0], "at": [[10.0, 3.0, 1.0], [10.0, 0.5, 1.0], [10.0, -1.0, -2.0]]}
    # (node 1 is turned a quarter to the left: its wall lies across the world's y, at 1; the floor hides what is under it)
    first = p.answer(dict(ask, on=on))["sees"]
    assert first == [False, True, False] and p.answer(dict(ask))["sees"] == [True] * 3 and \
        p.answer(dict(ask, on=[bare, tags]))["sees"] == [True] * 3, first
    at[0] = 30.0
    assert p.answer(dict(ask, on=on))["sees"] == [True] * 3 and Memory.reads == 1, Memory.reads
    # what a way is laid out over
    p.lots, p.ways = [], "laid out"
    p.ride(None)
    assert p.ways == "laid out" and p.riding == []
    p.ride(on)
    low, high = p.riding[0][2]
    assert p.ways is None and len(p.riding) == 2 and low == [28.0, -2.0, 0.0] and high == [32.0, 2.0, 0.0], p.riding
    for step, anew in ((0.04, False), (0.5, True)):
        p.ways, at[0] = "laid out", at[0] + step
        p.ride(on)
        assert (p.ways is None) == anew, (step, p.ways)
    # (several objects named at once, one of them with no collision model)
    p.ride([[bare, tags], on])
    assert len(p.riding) == 2 and p.answer(dict(ask, on=[[bare, tags], on]))["sees"] == p.answer(dict(ask, on=on))["sees"], p.riding
    p.ways = "laid out"
    p.ride(None)
    assert p.ways is None and not p.riding
    return "a wall of it between two places where it stands, gone with it; its 2 meshes read once"


@check
def way_file_check():
    """The way file's check against a level with no game running
    (plan.py --check): the legs a planner finds no way for, or only one much
    longer, by their numbers; the weapons lying within NEAR_WAY of a way, each
    at the leg that passes nearest, and whether near enough for its rounds;
    a file's own frame turned to the world's. No level is read here."""
    import math
    import plan
    asked = []

    def answer(req):
        asked.append(req)
        a, b = req["from"], req["to"]
        shut = a[0] < 5.0 < b[0]
        long = b[1] > 3.0
        return {"whole": not shut, "length": (9.0 if long else 1.0) * math.dist(a, b)}
    places = [[0.0, 0.0, 0.0], [4.0, 0.0, 0.0], [8.0, 0.0, 0.0], [8.0, 2.0, 0.0], [8.0, 6.0, 0.0]]
    assert plan.legs_held(answer, places) == [2, 4] and len(asked) == 4 and all(q["margins"] == [plan.LEG_ROOM] for q in asked)
    ways = {"start": [10.0, 20.0, 1.0, 90.0], "ways": {7: places, 9: [[0.0, 9.0, 0.0], [4.0, 9.0, 0.0]]}}
    world = plan.world_ways(ways)
    assert max(abs(p - q) for p, q in zip(world[7][2], [10.0, 28.0, 1.0])) < 1e-6, world[7]
    lying = [(2, 72, (4.0, 0.5, -0.3)), (4, 20, (8.6, 3.0, -0.3)), (6, 8, (2.0, 7.0, -0.3)), (7, 32, (30.0, 30.0, 0.0))]
    got = plan.passed_by(ways["ways"], lying)
    assert [(v, k, round(d, 2), one[0]) for v, k, d, one in got] == [(7, 1, 0.58, 2), (7, 4, 0.67, 4), (9, 1, 2.02, 6)], got
    assert got[0][2] < plan.TAKEN_WITHIN < got[1][2]
    # a floor 4 by 2 in two halves, 0.35 under the places: in its middle, 0.1 from its edge, 0.1 past it, on a floor far below
    floors = [plan.Planner.flat_of([[x, 0.0, 0.0], [x + 2.0, 0.0, 0.0], [x + 2.0, 2.0, 0.0], [x, 2.0, 0.0]]) for x in (0.0, 2.0)]
    stand = [[2.0, 1.0, 0.35], [3.9, 1.0, 0.35], [4.1, 1.0, 0.35], [1.0, 1.0, 3.0]]
    assert plan.off_floor(floors, stand) == [(2, True), (3, False), (4, False)], plan.off_floor(floors, stand)
    return "4 legs, 2 told; 3 weapons of 4 by a way, one near enough; 3 places of 4 at or past a floor's edge"


@check
def level_on_board():
    """The fight on board of an object, by a way file's deck
    lines. The unit that comes on board goes to the post and not down into
    the volume below; one of the crew that no line reaches is not fired at;
    after a while a shot down the slope brings it up to where the unit sees
    it, and it is gone; then the unit goes down until the volume's wait has
    passed, comes up again, and with nobody left the walk goes on. Hurt on
    the upper floor it goes to the roof until it is whole. Without the
    lines it goes straight down to the one below. Nothing of the retreat,
    the step back or a grenade close by while on board; a weapon that bursts
    is changed for the other."""
    names, tags, scenario, volumes, model, nodes, thing, definition = (0x900000 + 0x10000 * k for k in range(8))
    # the object's frame: its front toward the start, its middle 10 from it, its upper floor at the world's
    matrix = (1.0, 0.0, -1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 10.0, -2.31)

    class DeckWatcher(FightWatcher):
        base = run.IMAGE_BASE

        def __init__(self, world):
            FightWatcher.__init__(self, world)
            self.addresses = {"g_object_indices_by_name": 0x800000, "g_tag_instances": 0x800004, "g_scenario": 0x800008}

        def object_address(self, handle):
            return thing if handle & 0xffff == 7 else FightWatcher.object_address(self, handle)

        def read_at(self, address, size):
            if address < 0x800000:
                return FightWatcher.read_at(self, address, size)
            known = {0x800000: ("<I", names), 0x800004: ("<I", tags), 0x800008: ("<I", scenario),
                     scenario + 0x10c: ("<I", volumes), volumes + 0x44 * 9 + 8: ("<i", 0x1234), names + 4 * 102: ("<i", 0x120007),
                     thing: ("<I", 0xe1230005), thing + 0x116: ("<h", 0x200), tags + 16 * 5 + 8: ("<I", definition),
                     definition + 0x38: ("<i", 0x770006), tags + 16 * 6 + 8: ("<I", model), model + 0x78: ("<i", 1),
                     model + 0x7c: ("<I", nodes), nodes: ("<i", 0x1234), thing + 0x200: ("<13f",) + matrix}
            raw = struct.pack(*known[address]) if address in known else None
            return raw if raw is not None and len(raw) == size else None

    class DeckWorld(FightWorld):
        """The one of the crew stands on the lower floor beside the slope's foot; a trigger pulled near the slope's
        head brings it up, 3 s later, to stand in the slope's head."""
        called, most_down = None, 9.0
        hurt, below = None, None

        def frame(self, point=None):
            return run.to_node(matrix, point or self.unit())

        def play(self, now, steps):
            x, y, z = self.frame()
            if self.called is None and -1.2 <= x <= 0.6 and z > 3.0 and any(
                    s[1] == "press" and s[2][0].endswith("trigger") for s in steps):
                self.called = self.t
            return FightWorld.play(self, now, steps)

        def read(self):
            FightWorld.read(self)
            x, y, _ = self.frame()
            if self.t > self.scene_end and -6.0 <= x <= 7.0:
                floor = 3.31 if abs(y) > 0.7 or x > -0.6 else max(1.55, 3.31 - (-0.6 - x) * 0.52)
                self.eye[2] = run.from_node(matrix, [x, y, floor])[2] + 0.6
                self.most_down = min(self.most_down, x)
            up = self.called is not None and self.t - self.called >= 3.0
            self.foe = run.from_node(matrix, [0.0, 0.0, 3.31] if up else [-5.2, 1.6, 1.55])
            if self.hurt is not None and 3.6 <= self.frame()[0] <= 4.4 and self.t >= self.hurt:
                self.shield, self.hurt, self.quiet = 0.2, None, 0.0
            if self.below == "slope" and self.t > self.scene_end and x <= -1.6:
                self.shield, self.below, self.quiet = 0.2, self.t, 0.0

        def inside_box(self, k):
            if k != 9:
                return FightWorld.inside_box(self, k)
            x, y, z = self.frame()
            return -4.91 <= x <= -2.93 and abs(y) <= 1.7 and 1.18 <= z <= 3.02

    class Eyes:
        problem, sights = None, True

        def __init__(self):
            self.answers, self.named = {}, 0

        def ask(self, request):
            n = len(self.answers) + 1
            if "eye" in request:
                self.named += 1 if request.get("on") == [thing, tags] else 0
                high = lambda q: run.to_node(matrix, q)[2] > 3.0
                self.answers[n] = {"id": n, "sees": [high(request["eye"]) == high(q) for q in request["at"]]}
            else:
                self.answers[n] = {"id": n, "way": None, "whole": False, "why": "no way", "seconds": 0.1}
            return n

        def answer(self, number):
            return self.answers.get(number)

        take = answer
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "way.txt")
        text = "level 30\ngoals 9 12\ndeck 9  -6 -2.9 0.95  7 2.9 5.65\ndeck 9 post  0.8 1.6 3.31  3.4 1.5 3.31\n" \
            "deck 9 post 3.7 0.6 3.31  4 0 3.31\ndeck 9 down  4 0 3.31  2 0 3.31  -0.6 0 3.31  -2.6 0 2.39  -3.3 0 1.9  -4 0 1.55\n" \
            "deck 9 call  4 0 3.31  2 0 3.31  -0.5 0 3.31\ndeck 9 foot  -4.3 0 1.3\ndeck 9 face  -1.2 0 3.55\n"
        roof = "deck 9 roof  3.4 1.5 3.31  0.8 1.6 3.31  -0.5 1.6 3.31\n"
        read = {}
        for name, lines in (("deck", text), ("roof", text + roof)):
            with open(path, "w") as f:
                f.write(lines)
            read[name] = dict(run.read_ways(path), path=None)
        for bad in ("deck 9 aft 1 2 3\n", "deck 9 post 1 2 3\n", "deck 9 1 2 3 4 5\n"):
            with open(path, "w") as f:
                f.write("level 30\n" + bad)
            try:
                run.read_ways(path)
            except ValueError:
                continue
            raise AssertionError("taken: " + bad)
    boxes = {9: ((0.0, 0.0, 0.0), 0.0, (1.98, 3.41, 1.84), 102), 12: ((-6.0, -6.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}

    def go(ways, **world):
        begin, eyes = run.LevelAnswer.__init__, Eyes()

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.planner = eyes

        class World(DeckWorld):
            hurt, below = world.pop("hurt", None), world.pop("below", None)

            def __init__(self, *a, **k):
                DeckWorld.__init__(self, *a, **k)
                self.boxes[9] = ([-4.91, -1.74, 1.18], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [1.98, 3.41, 1.84], 102)
        run.LevelAnswer.__init__ = noted
        try:
            return fire_world_run(watcher=DeckWatcher, kind=World, foe_until=1e9, fight=True, foe=(0.0, 3.0, 1.0),
                                  boxes=boxes, ways=ways, shield=0.02, foe_shield=0.2, **world) + (eyes,)
        finally:
            run.LevelAnswer.__init__ = begin
    w, lv, eyes = go(read["deck"], limit=480.0)
    rows, d = [r["what"] for r in lv.rows], lv.summary()["on board"]
    assert [p[0] for p in w.passed] == [9, 12] and w.foe_gone is not None and w.called is not None and eyes.named > 20, (
        w.passed, w.foe_gone, w.called, d, rows[-25:])
    order = [next((k for k, q in enumerate(rows) if t in q), -1) for t in (
        "on board of object 7", "the call down the slope", "a fight begins", "down to volume 9", "the walk's turn")]
    assert -1 not in order and order == sorted(order) and d[0]["posts"] >= 3 and d[0]["calls"] == d[0]["throws"] == 1 and \
        d[0]["downs"] == 1 and w.deaths == 0 and -3.9 < w.most_down < -2.93, (order, d, w.most_down, rows)
    first = [r["run second"] for r in lv.rows if "a burst" in r["what"] or "the view kept on" in r["what"]]
    assert first and min(first) > w.called and not lv.retreats, (first[:3], w.called)
    text = "\n".join(run.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "On board of an object" in text, text
    # without the lines: down among them at once
    w2, lv2, _ = go(dict(read["deck"], decks={}), limit=120.0)
    assert w2.called is None and w2.most_down < -2.0 and not lv2.summary()["on board"], (w2.called, w2.most_down)
    w3, lv3, _ = go(read["roof"], limit=220.0, hurt=55.0)
    d3 = lv3.summary()["on board"]
    assert w3.hurt is None and d3[0]["roofs"] == 1 and d3[0]["posts"] >= 2 and w3.deaths == 0, (w3.hurt, d3)
    # hurt on the slope: up again to the post, and down once more when it is whole
    w4, lv4, _ = go(read["deck"], limit=480.0, below="slope")
    d4 = lv4.summary()["on board"]
    assert isinstance(w4.below, float) and d4[0]["ups"] == 1 and [q[0] for q in w4.passed] == [9, 12] and w4.deaths == 0, (
        w4.below, d4, w4.passed, [r["what"] for r in lv4.rows][-25:])
    # the rules one by one
    lv.planner, lv.deck, lv.sight, lv.last_second = eyes, {"released": False}, {}, 10.0
    assert not lv.in_sight({"index": 5, "distance": 3.0, "height": 0.0}) and lv.in_sight({"index": 5, "distance": 1.0, "height": 0.0})
    lv.deck = None
    assert lv.in_sight({"index": 5, "distance": 3.0, "height": 0.0})
    lv.with_rounds, lv.most_loaded = {1, 2}, {1: 8, 2: 36}
    assert lv.bursting({"index": 1}) and not lv.bursting({"index": 2}) and not lv.bursting({"index": 3})
    lv.grenades, lv.threw_at, foe = 2, None, {"index": 5, "distance": 3.5, "shield": 1.0, "at": [0.0, 0.0, 0.0]}
    got = []
    for deck in (None, {}):
        lv.deck, lv.others = deck, []
        got.append(lv.may_throw(foe, [foe], {}, 10.0, False))
    assert got == [True, False], got
    # a place under an edge 0.3 before the unit: a push long enough to step off it, with no jump however often it was tried;
    # one as near on the unit's own floor: a short one, and a jump after three that gained nothing
    pushed = []
    lv._push = lambda *a, **k: pushed.append((len(a[6]), k["reads"]))
    lv.carrier = {"matrix": (1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0), "lines": {}}
    for low in (True, False):
        at = [2.8, 0.0, 5.24 if low else 3.31]
        lv.deck = {"walk": {"name": "post", "places": [[3.3, 0.0, 3.31]], "at": 0, "held": 4, "best": 0.5}, "note": {}}
        assert lv.deck_walk(None, None, 0.0, 10.0, {"unit centre": at, "direction": [1.0, 0.0, 0.0]}, "post", at)
    assert pushed[0][0] == 2 and pushed[0][1] >= run.DECK_DOWN > pushed[1][1] and pushed[1][0] == 3, pushed
    # a weapon that lies there and is gone for comes before the walk back to the post, until it is let be or the unit is hit
    said = []
    lv.carrier = {"matrix": (1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0), "volume": 9, "by": 7, "lines": {
        "box": [-9.0] * 3 + [9.0] * 3, "post": [[2.0, 0.0, 3.31], [4.0, 0.0, 3.31]]}}
    lv.crew, lv.in_hand, lv.fight_step, lv.load_step = lambda: [], lambda: None, lambda *a: False, lambda *a: False
    lv.arm_step, lv.deck_walk = lambda *a: said.append("weapon") or True, lambda *a: said.append(a[5]) or True
    for arm, hit in ((None, None), ({"index": 12}, None), ({"index": 12}, 9.5)):
        lv.arm, lv.hit_at, lv.last_second = arm, hit, 10.0
        lv.deck = {"since": 0.0, "on at": 9.9, "phase": "post", "note": {}, "walk": None, "calls": 0, "post at": 5.0, "fought": 2.0,
                   "called": None, "released": False, "waits": True}
        assert lv.deck_step(None, None, 0.0, 10.0, {"unit centre": [1.0, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}, None)
    assert said == ["post", "weapon", "post"], said
    # just set back, a place on board is one of before it: no push, and none of the rest of its rules
    lv.deck, lv.deck_height, told = None, (8.0, 3.31), len(said)
    for back, on in ((10.0 - 0.5 * run.DECK_STALE, False), (10.0 - 2.0 * run.DECK_STALE, True)):
        lv.back_at, lv.deck_height = back, (8.0, 3.31)
        assert lv.deck_step(None, None, 0.0, 10.0, {"unit centre": [1.0, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}, None) == on and \
            (lv.deck is not None) == on, (back, on, lv.deck)
    assert len(said) == told + 1, said
    # hurt: up to the roof, but behind the wall when that way leads past one of the crew and the wall is near
    lv.carrier["lines"].update(roof=[[2.0, 1.5, 3.31], [-4.0, 1.4, 3.91]], hide=[[3.6, 0.8, 3.31], [2.5, 0.7, 3.31]],
                               down=[[4.0, 0.0, 3.31], [-0.6, 0.0, 3.31], [-4.0, 0.0, 1.55]])
    lv.arm, lv.fight, lv.vital, got = None, None, dict(lv.vital, shield=0.2, **{"max shield": 70.0}), []
    for x, foe in ((4.0, [-1.3, -0.6, 3.4]), (4.0, [-1.3, -0.6, 1.6]), (4.0, [-1.3, -1.8, 3.4]), (0.0, [-1.3, -0.6, 3.4])):
        lv.crew, lv.hit_at = (lambda: [(foe, None)]), 9.5
        lv.deck = {"since": 0.0, "on at": 9.9, "phase": "watch", "note": {"roofs": 0, "hides": 0}, "walk": None, "calls": 0,
                   "post at": 5.0, "fought": 2.0, "called": None, "released": False, "waits": True}
        lv.deck_step(None, None, 0.0, 10.0, {"unit centre": [x, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}, None)
        got.append((lv.deck["phase"], said[-1], lv.deck["note"]["hides"]))
    assert got == [("hide", "hide", 1), ("roof", "roof", 0), ("roof", "roof", 0), ("roof", "roof", 0)], got
    # a line is joined where the unit can come up to it: not at a place far over it, nor past one with a wall between
    lv.carrier["lines"].update(roof=[[3.4, 1.5, 3.31], [0.8, 1.6, 3.31], [-3.8, 1.4, 3.91], [-3.6, 0.0, 4.07], [-2.4, 0.0, 4.65]])
    lv._push, got = lambda *a, **k: None, []
    for at in ([-1.3, 0.0, 3.3], [-1.7, 1.3, 3.5], [3.5, 1.0, 3.31], [-3.0, 0.1, 4.4]):
        lv.deck.update(walk=None, side=1)
        assert run.LevelAnswer.deck_walk(lv, None, None, 0.0, 10.0, {"unit centre": at, "direction": [1.0, 0.0, 0.0]}, "roof", at)
        got.append(lv.deck["walk"]["at"] + 1)
    assert got == [2, 3, 1, 5], got
    return "at the post, called up after %.0f s, gone at %.0f; down and up again; on to 12 at %.0f s; without the lines " \
        "down at once" % (w.called - d[0]["run second"], w.foe_gone, w.passed[1][1])


@check
def address_room():
    """The addresses a run's process holds and its largest free
    piece, by its own list of them (this process's: one whose first 4 GB
    are free but for what lies there), a row each ROOM_EVERY seconds, the
    lowest in the report's summary; a process that is gone adds none."""
    held, free = run.read_room(os.getpid())
    assert held >= 0 and 0 < free <= 4096 and run.read_room(2 ** 30) is None, (held, free)
    with tempfile.TemporaryDirectory() as folder:
        path, got = os.path.join(folder, "room.tsv"), iter([(10, 900), None, (30, 300), (20, 500)])
        log = run.RoomLog(path, lambda pid: next(got))
        assert log.summary() is None
        log.poll(None, 1.0)
        for second in (2.0, 30.0, 62.0, 122.5, 150.0, 190.0):
            log.poll(7, second)
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    assert rows[1:] == [["2.0", "10", "900"], ["122.5", "30", "300"], ["190.0", "20", "500"]] and len(rows[0]) == 3, rows
    assert log.summary() == {"reads": 3, "lowest": [122.5, 30, 300], "last": [190.0, 20, 500]}, log.summary()
    return "this process: %d MB held, %d MB free in one piece" % (held, free)


@check
def level_nobody():
    """A stand for a script that waits for a count of the living
    in which nobody is found: after STAND_FAR seconds ways are asked for to
    enemies three times as far off, after STAND_NOBODY the level's own
    checkpoint is gone back to, STUCK_BACKS times at most as for a stuck
    unit. A fight, a hit or a way to an enemy begins the count again, and a
    script that waits for anything else has none. And at a shut door on the
    way that units keep shut the clock of a stuck unit stands still, for
    DOOR_KEPT_MOST seconds, not at one with nobody at it and no squad
    waited for."""
    living = ("call", 5, None, [("call", run.LEVEL_LIVING[0], None, [("value", 7, 20)]), ("value", 6, 0)])
    other = ("call", 34, None, [("value", 5, 12)])
    thread = lambda expr: [(1, 40, 21, expr, 0, [21, 0])]

    def answer():
        w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
        lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
        lv.stand_for, lv.hop, lv.gain_at, lv.passed = [40, 0.0], {}, 0.0, [(40, 9)]
        lv._row = lambda *a: None
        return lv
    here = {"unit centre": [0.0, 0.0, 1.0]}
    lv = answer()
    asked = lv.planner = type("Planner", (), {"problem": None, "asked": [], "ask": lambda self, q: self.asked.append(q) or 1})()
    foe = {"index": 6, "kind": 0, "peace": False, "body": 1.0, "distance": 90.0, "height": 0.0, "at": [90.0, 0.0, 1.0],
           "shield": 0.0}
    lv.others, whys, first = [foe], {}, None
    for t in range(0, 200, 5):
        lv.last_second = lv.gain_at = float(t)
        lv.note_nobody(float(t), thread(living))
        if first is None and lv.plan_hunt(float(t), here):
            first, lv.planned = t, None
        why = lv.stuck(here, float(t))
        if why:
            whys[t] = why
    assert first == run.STAND_FAR and min(whys) == run.STAND_NOBODY and "nobody was found for 150 s" in whys[150], (first, whys)
    lv.stuck_tries = run.STUCK_BACKS
    assert lv.stuck(here, 199.0) is None
    got = []
    for case in ("a hit", "a fight", "another wait", "a wait gone for", "near", "nothing"):
        lv = answer()
        for t in range(0, 160, 5):
            lv.last_second = lv.gain_at = float(t)
            if t == 100:
                lv.hit_at = 100.0 if case == "a hit" else None
                lv.fight = {} if case == "a fight" else None
                lv.others = [dict(foe, distance=5.0)] if case == "near" else []
            elif t == 105:
                lv.fight, lv.others = None, []
            lv.target = (40, 12) if case == "a wait gone for" else None
            lv.note_nobody(float(t), thread(other if case == "another wait" else living))
        got.append(lv.stuck(here, 155.0) is not None)
    assert got == [False] * 5 + [True], got
    # the door
    held = []
    for others, expr, most in ((2, other, 0), (0, living, 0), (0, other, 0), (2, other, run.DOOR_KEPT_MOST)):
        lv = answer()
        lv.stand_for, lv.target, lv.box = None, (40, 9), {}
        lv.door_kept = {"index": 3, "from": -most, "last": 300.0, "others": others}
        lv.note_gain(here, 1.0, thread(expr))
        lv.gain_at = 0.0
        lv.note_gain(here, 320.0, thread(expr))
        held.append(lv.stuck(here, 320.0) is None)
    assert held == [True, True, False, False], held
    # a long way with no wait on it: each of its places counts once, whether walked by the file or round one of them
    lv, went = answer(), []
    lv.stand_for, lv.target, lv.box, lv.stuck_on, lv.saving, lv.dropped, lv.hop = None, (40, 9), {}, True, None, None, {"volume": 9}
    along = [[2.0 * k, 0.0, 0.0] for k in range(200)]
    for t in range(0, 1600, 4):
        at = min(t // 4, 150)
        if t < 400 or t >= 480:
            lv.kept = {"volume": 9, "places": along, "at": at}
        else:
            lv.kept = {"volume": 9, "places": [[0.0, 9.0, 0.0]] * 3 + along[at:], "at": 3}
        lv.note_gain({"unit centre": [2.0 * at, 0.0, 0.0]}, float(t), thread(other))
        went.append(lv.stuck({"unit centre": [2.0 * at, 0.0, 0.0]}, float(t)) is not None)
    # (the last of them come to at 600 s, and the place it stands at then counted once more as a new one)
    assert went.index(True) * 4 == 604 + run.STUCK_AFTER, went.index(True) * 4
    return "ways three times as far off after %d s, the checkpoint after %d s; the clock still at a door that is kept shut" % (
        first, min(whys))


@check
def level_vehicles():
    """Each vehicle near the unit is kept once, as first read: its
    place, whether anybody sits in it (its children in the object list),
    whether it is a wreck or closed to the player; one further off is not,
    until the unit is near; and the report tells how many could be driven."""
    def raw(child=0xffff, parent=0xffff, wreck=False, closed=False):
        got = bytearray(0x138)
        struct.pack_into("<I", got, 0, 0xe0000030)
        struct.pack_into("<II", got, 0x10, 0xffff0000 | child, 0xffff0000 | parent)
        struct.pack_into("<f", got, 0x84, 1.0)
        got[0x10a], got[0x135] = 4 if wreck else 0, 0x10 if closed else 0
        return bytes(got)
    things = {10: raw(), 11: raw(child=20), 12: raw(wreck=True), 13: raw(closed=True), 14: raw()}

    class Pool:
        def objects(self, types=(0, 1), most=0):
            return [(i, 1, i << 16) for i in things if 1 in types] + ([(21, 0, 21 << 16)] if 0 in types else [])

        def object_address(self, handle):
            return (handle & 0xffff) << 16

        def read_at(self, address, size):
            i, at = address >> 16, address & 0xffff
            if at == 0xc:
                # (a weapon rides first, then the driver, then nothing)
                return struct.pack("<I", {20: 0xffff0015}.get(i, 0xffffffff))
            return things.get(i) if size == 0x138 else None
    w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
    lv = run.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
    seen = lambda i, d: {"index": i, "kind": 1, "distance": d, "height": 0.5, "at": [d, 0.0, 1.0], "peace": True}
    lv.others = [seen(i, 5.0 * (i - 9)) for i in (10, 11, 12, 13)] + [seen(14, 60.0), dict(seen(15, 3.0), kind=0)]
    lv.note_vehicles(Pool(), 10.0)
    lv.others = [seen(10, 30.0), seen(14, 20.0)]
    lv.note_vehicles(Pool(), 20.0)
    got = lv.summary()["vehicles"]
    assert [(v["index"], v["run second"], v["away"], v["sit in it"], v["wreck"], v["closed"]) for v in got] == [
        (10, 10.0, 5.0, 0, False, False), (11, 10.0, 10.0, 1, False, False), (12, 10.0, 15.0, 0, True, False),
        (13, 10.0, 20.0, 0, False, True), (14, 20.0, 20.0, 0, False, False)], got
    text = "\n".join(run.level_text(dict(lv.summary(), rows=[])))
    assert "Vehicles within 40 of the unit: 5, of them 2 that nobody sat in" in text and "1 in it" in text, text
    return "5 vehicles, 2 of them free"


@check
def level_holes():
    """A way file's "hole" line: a push of any kind that would lead over the hole is turned to pass by its rim. A way whose leg
    crosses the hole is walked round it to the next volume, where without the line, or with the hole on another floor, the
    unit walks straight over the place; a unit on the rim is turned away from the middle, not on to it."""
    class HoleWorld(BackWorld):
        """Notes how near the unit came to the hole's middle."""
        nearest = 99.0

        def read(self):
            BackWorld.read(self)
            self.nearest = min(self.nearest, run.flat(self.unit(), (0.5, 3.0)))
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-2.0, 4.0, 0.8), 0.0, (1.2, 0.8, 2.0), 0xffff)}
    got = {}
    for name, holes in (("line", [(0.5, 3.0, 0.0, 0.8)]), ("none", []), ("other floor", [(0.5, 3.0, 5.0, 0.8)])):
        w, a = level_world_run(limit=300.0, boxes=boxes, kind=HoleWorld, cell=0.0, ways={
            "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "holes": holes,
            "ways": {12: [[2.5, 2.5, 0.0], [-1.5, 3.5, 0.0], [-2.0, 4.0, 0.0]]}})
        assert [p[0] for p in w.passed] == [9, 12], (name, w.passed, [r["what"] for r in a.level.rows][-8:])
        got[name] = (w.nearest, a.level.holes_passed, w.passed[-1][1])
    assert got["line"][0] >= 0.7 and got["line"][1] >= 1 and all(got[k][0] < 0.4 and not got[k][1] for k in (
        "none", "other floor")), got
    lv = a.level
    lv.ways["holes"] = [(0.5, 3.0, 0.0, 0.8)]
    here = {"unit centre": [0.0, 3.0, 1.0], "direction": [1.0, 0.0, 0.0]}      # (0.5 from the middle, facing it)
    steps, note = lv.past_holes(here, [("stick", ["left", "0.00", "1.00"]), ("stick", ["left", "0", "0"], "+4r")], "a push", 4)
    assert abs(float(steps[0][1][1])) > 0.99 and abs(float(steps[0][1][2])) < 0.01 and "turned 90 degrees" in note and \
        len(steps) == 2, (steps, note)
    away = [("stick", ["left", "0.00", "-1.00"]), ("stick", ["left", "0", "0"], "+4r")]
    assert lv.past_holes(here, away, "a push", 4) == (away, "a push")
    # beside an edge a push that gained nothing jumps only at a place that is higher (a jump on to a window's sill took units out)
    level_ways = lv.ways
    lv.passed.append((0, 12, 0.0))
    for edges, up, want in (((), 0.0, True), ((12,), 0.0, False), ((12,), 0.1, False), ((12,), 0.5, True), ((9,), 0.0, True)):
        lv.ways, lv.target, lv.kept = dict(level_ways, edges=set(edges)), None, None
        assert lv.blind_jump([0.0, 3.0, 1.0], [1.0, 3.0, 1.0 + up]) is want, (edges, up)
    lv.ways = level_ways
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1.6 0\nhole 1 2 3 0.5\nhole 4 5 6 1\n")
        assert run.read_ways(path)["holes"] == [(1.0, 2.0, 3.0, 0.5), (4.0, 5.0, 6.0, 1.0)]
    return "past the hole's middle at %.2f with the line, at %.2f without; %d pushes turned; volume 12 at %.0f and %.0f s" % (
        got["line"][0], got["none"][0], got["line"][1], got["line"][2], got["none"][2])


@check
def level_go_back():
    """A unit that fell off a way to a floor no way leads up from,
    or that does not get on, goes back to the level's own checkpoint by the
    game's save and quit, counted in the report with no set back and no copy;
    three times in a row from one checkpoint at most; not with --no-go-back."""
    class PitWorld(SaveWorld):
        """SaveWorld with a pit across the way from 9 to 12: the unit falls
        into it FALLS times, 9 deep, and only the checkpoint, where 9 was
        passed, gets it out."""
        falls, deep, fell, save = 1, 9.0, 0, None

        def read(self):
            was = list(self.eye)
            left = self.left_at is not None
            SaveWorld.read(self)
            if self.passed and self.save is None:
                self.save = list(self.eye), self.game_time()
            if left and self.left_at is None:
                self.eye, self.base = list(self.save[0]), self.t - self.save[1] / 30.0
            elif self.pit(was):
                if not self.pit(self.eye):
                    self.eye = was
            elif self.fell < self.falls and self.passed and run.flat(self.eye, (0.0, 4.0)) <= 0.8:
                self.fell += 1
                self.eye[2] -= self.deep

        def pit(self, q):
            return q[2] < 0.0 and run.flat(q, (0.0, 4.0)) <= 1.2

    def go(limit=400.0, on=True, **world):
        copies, begin = [], run.LevelAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.stuck_on, self.keep_saves = on, lambda v: copies.append(v) or ("stand-in", 1)
        run.LevelAnswer.__init__ = noted
        for k, v in dict({"falls": 1, "deep": 9.0}, **world).items():
            setattr(PitWorld, k, v)
        try:
            w, a = level_world_run(limit=limit, kind=PitWorld, cell=0.0, ways={
                "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {},
                "ways": {12: [[2.0, 3.0, 0.0], [1.0, 3.5, 0.0], [0.0, 4.0, 0.0], [-1.0, 4.0, 0.0], [-2.0, 4.0, 0.0]]}},
                boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                       12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)})
        finally:
            run.LevelAnswer.__init__ = begin
        return w, a.level, a.level.summary(), copies
    w, lv, s, copies = go()
    back = [n for n in s["saves"] if n.get("back")]
    assert w.fell == 1 and [p[0] for p in w.passed][-1] == 12 and len(back) == 1 and "dropped" in back[0]["back"] and \
        not s["set back"] and not copies and back[0]["kept as"] is None, (w.fell, w.passed, back, s["set back"], copies)
    text = "\n".join(run.level_text(dict(s, rows=lv.rows)))
    assert "back to the level's own checkpoint, stuck: 1 time" in text and "no way leads up again" in text, text
    # a hole that is no fall (0.5 deep), left by nothing but the checkpoint: the clock finds it
    w2, _, s2, _ = go(deep=1.7, limit=600.0)
    back2 = [n for n in s2["saves"] if n.get("back")]
    assert [p[0] for p in w2.passed][-1] == 12 and len(back2) == 1 and "did not get on" in back2[0]["back"], (w2.passed, back2)
    w3, _, s3, _ = go(falls=99, limit=700.0)
    assert len([n for n in s3["saves"] if n.get("back")]) == run.STUCK_BACKS and w3.fell >= run.STUCK_BACKS and \
        [p[0] for p in w3.passed] == [9], (s3["saves"], w3.fell, w3.passed)
    w4, _, s4, _ = go(on=False)
    assert not s4["saves"] and [p[0] for p in w4.passed] == [9], (s4["saves"], w4.passed)
    # a drop with a wait passed after it led on: forgotten, not gone back for (the third level's last way ends in one)
    fell = {"second": 0.0, "height": 9.0, "volume": 12}
    lv.stuck_on, lv.saving, lv.stuck_tries, lv.kept, lv.planned, lv.gain_at = True, None, 0, None, None, 100.0
    lv.hop = lv.hop or {}
    for passed, want in ((len(lv.passed), True), (len(lv.passed) - 1, False)):
        lv.dropped = dict(fell, passed=passed)
        why = lv.stuck({"unit centre": [0.0, 0.0, 0.0]}, 100.0)
        assert ("dropped 9.0" in why) if want else (why is None and lv.dropped is None), (passed, why, lv.dropped)
    # in a stand, its wait passed, a fall is gone back for too, but the clock alone is not
    lv.hop, lv.stand_for, lv.dropped = None, [40, 90.0], dict(fell, passed=len(lv.passed))
    assert "dropped 9.0" in lv.stuck({"unit centre": [0.0, 0.0, 0.0]}, 100.0)
    lv.dropped = None
    assert lv.stuck({"unit centre": [0.0, 0.0, 9.0]}, 1000.0) is None
    return "fell at %.0f s, on again at %.0f s, 12 passed at %.0f s; a hole found by the clock at %.0f s; %d times at most" % (
        back[0]["run second"], back[0]["went on at"], w.passed[-1][1], back2[0]["run second"], run.STUCK_BACKS)


@check
def pad_step_forms():
    """The runtime's step notes in each form the harness reads (
    port/runtime's ): a step timed in seconds, one timed in reads, and
    the two forms of a step timed in the level's ticks; a line that is not
    a step note is not taken for one."""
    head = "port runtime: gamepad script: 12.50 s "
    for extra in ("", ", read 40", ", tick 300 of level 2", ", level 2, its tick 300"):
        m = run.PAD_STEP_RE.match(head + "(line 7%s): a-button down" % extra)
        assert m and m.group(1) == "12.50" and m.group(2) == "7" and m.group(3) == "a-button down", extra
    for text in (head + "(line x): a-button down", "port runtime: gamepad script: 3.00 s: the script ended (4 steps)",
                 head + "(line 7, read 4: a-button down"):
        assert not run.PAD_STEP_RE.match(text), text
    lines = [(10.0, head + "(line 7, tick 300 of level 2): a-button down"),
             (11.0, head.replace("12.50", "13.50") + "(line 7, level 2, its tick 300): a-button up")]
    assert run.presses(lines, 5.0) == [(5.0, 6.0, 7)] and run.first_down(lines, 5.0) == 5.0
    return "4 forms read, 3 other lines left"


class LookWorld(DeviceWorld):
    """DeviceWorld with the second level's four look tests:
    from TESTS_FROM seconds, test k waits for the pitch at or past 15
    degrees its way (up, down, up, down), GAP reads after the one before
    passed. Global 17 counts an answer made with the look stick let go or
    held the asked way, global 18 one made with the stick held against the
    waiting test (a push run on into the next test), each setting the
    other to 0; their slots read with other bits above the count, as the
    level's do. WALL: the move stick does nothing while the player faces
    within 45 degrees of turn angle 0. SECOND_VIEW: every third read of
    the camera is a view 57 away, turned. SCENE_UNTIL: a scene's camera
    until then; SKIPPABLE_FROM: an A press from then ends the scene."""

    def __init__(self, start, tests_from=10.0, gap=3, wall=False, second_view=False, pitch_at=0.0, scene_until=0.0,
                 skippable_from=None, **world):
        DeviceWorld.__init__(self, start, **world)
        self.pitch = pitch_at
        self.scene_until = scene_until     # until then the camera is a scene's, its point still, tilting on its own
        self.skippable_from = skippable_from    # and from then an A press ends the scene (the tests 2 s later)
        self.a_lines, self.skipped_at = set(), None
        self.tests_from, self.gap, self.wall, self.second_view = tests_from, gap, wall, second_view
        self.test, self.g17, self.g18, self.wait_reads = 0, 0, 0, 0
        self.passes = []

    def play(self, now, steps):
        for step in steps:
            if step[1] == "press" and step[2][0] == "a-button":
                self.a_lines.add(step[0])
        return DeviceWorld.play(self, now, steps)

    def read(self):
        before = list(self.eye)
        DeviceWorld.read(self)
        if self.wall and abs(self.yaw) <= 45.0:
            self.eye = before
        if self.skippable_from is not None and self.skippable_from <= self.t < self.scene_until and \
                any(line in self.made_lines for line in self.a_lines):
            self.skipped_at, self.scene_until, self.tests_from = self.t, self.t, self.t + 2.0
        self.a_lines -= set(self.made_lines)
        if self.t < self.tests_from or self.test >= 4:
            return
        if self.wait_reads > 0:
            self.wait_reads -= 1
            return
        want = (1, -1, 1, -1)[self.test]
        if self.sticks["right"][1] * want <= -0.3:
            self.g17, self.g18, way = 0, self.g18 + 1, "inverted"
        elif self.pitch * want >= 15.0:
            self.g17, self.g18, way = self.g17 + 1, 0, "normal"
        else:
            return
        self.passes.append((self.t, way))
        self.test += 1
        self.wait_reads = self.gap

    def values(self):
        v = DeviceWorld.values(self)
        self.calls = getattr(self, "calls", 0) + 1
        if self.t < self.scene_until:
            p = self.math.radians(-((self.t * 7.0) % 50.0))
            v[0], v[1] = [3.0, 3.0, 3.0], [self.math.cos(p), 0.0, self.math.sin(p)]
        if self.second_view and self.calls % 3 == 0:
            v[0], v[1] = [self.eye[0] + 57.0, self.eye[1] + 3.0, self.eye[2] + 9.0], [0.0, 0.8, -0.6]
        return v + [-0x10000 + self.g17, 0x3f800000 + self.g18 if self.g18 else -0x10000]


def look_world_run(limit=300.0, skip=False, **world):
    """The view answer by the counts against a LookWorld, from its look
    phase to its first walk of the spiral: (world, answer)."""
    w = LookWorld([0.0, 0.0, 1.6], **world)
    a = run.ViewAnswer(0.0, camera=(0, 1), counts=(14, 15))
    a.skip = skip
    a.frame_time = DeviceWorld.FRAME
    a.phase, a.next_at = "look", 0.0
    samples, t, next_read = [], 0.0, 0.0
    while t < limit and a.phase != "walk":
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def look_counts():
    """--look-by counts: the four look tests answered by taps
    of a few reads, each judged by the level's globals 17 and 18, never
    held on into the next test; the normal path, then walk tries with a
    turn between two that did not walk; the render view's second view
    dropped; the counts' watches added, and refused with --pad live."""
    notes = []
    for case in ({}, {"pitch": 20.0, "gap": 1}, {"pitch": 1.5}, {"pitch_at": 40.0}, {"tests_from": 60.0},
                 {"second_view": True}, {"wall": True}, {"pitch": -4.0}, {"scene_until": 40.0, "tests_from": 42.0},
                 {"skip": True, "scene_until": 250.0, "tests_from": 252.0, "skippable_from": 20.0}):
        w, a = look_world_run(**case)
        s = a.summary()
        # (an inverted look's stick: each answer fits the inverted look,
        # and the level sets it so)
        way = "inverted" if case.get("pitch", 4.0) < 0 else "normal"
        assert [p[1] for p in w.passes] == [way] * 4, (case, w.passes, a.rows[-6:])
        assert s["branch"] == way and s["look answers"] == 4 and a.phase == "walk", (case, s)
        assert [p["way"] for p in s["passes"]] == [way] * 4 and \
            [p["asked"] for p in s["passes"]] == ["up", "down", "up", "down"], (case, s["passes"])
        assert s["walks from run second"] is not None and w.passes[-1][0] <= s["walks from run second"] + 1.0, case
        taps = [r for r in a.rows if r["phase"] == "look" and r.get("stick") is not None]
        assert taps and max(int(r["what"].split(", ")[1].split()[0]) for r in taps) <= run.LOOK_TAP_MOST, case
        if case.get("pitch_at"):
            assert w.passes[0][0] <= 10.5, w.passes      # met as it began: no tap needed
        if case.get("tests_from") and not case.get("scene_until"):
            held = [r for r in a.rows if "held for the count" in (r.get("what") or "")]
            assert held and held[0]["run second"] < 60.0, a.rows[:6]
        if case.get("second_view"):
            assert s["second-view reads dropped"] >= 10, s["second-view reads dropped"]
        if case.get("wall"):
            turns = [r for r in a.rows if r["phase"] == "turn"]
            tries = [r for r in a.rows if r["phase"] == "try"]
            assert turns and tries[0]["answered"] is False and tries[-1]["answered"] is True, a.rows[-6:]
        if case.get("pitch", 4.0) < 0:
            assert a.inverted, "the stick's way not learnt"
        if case.get("scene_until"):
            # a scene's camera tilting on its own as the taps come does not
            # turn the stick's way over (earlier runs)
            assert not a.inverted and not any("the stick's way" in (r.get("way") or "") for r in a.rows), a.rows[:8]
        if case.get("skip"):
            # --skip-scenes: an A press ends a long scene soon after it can,
            # and the presses stop once a tap moves the view
            assert w.skipped_at is not None and w.skipped_at <= 26.0 and w.passes[0][0] < 60.0, (w.skipped_at, w.passes)
            assert s["skip presses"] >= 4 and a.control_seen and \
                not [line for line in w.made_lines if line in w.a_lines], s["skip presses"]
            assert s["skip presses"] <= 2 + int(w.passes[0][0] / run.SKIP_EVERY), s["skip presses"]
        notes.append("%s: %d taps" % (",".join("%s=%s" % kv for kv in sorted(case.items())) or "plain", len(taps)))
    # the slots' other bits: the count is the low 16 bits, signed
    assert run.short16(-0x10000 + 2) == 2 and run.short16(0x40400003) == 3 and run.short16(0xffff) == -1 and \
        run.short16(None) is None
    # a count set back and counted again is one pass
    a = run.ViewAnswer(0.0, camera=(0, 1), counts=(0, 1))
    for g17, g18 in ((0, 0), (1, 0), (2, 0), (0, 1), (1, 0)):
        a.note_counts([(1.0, [g17, g18])])
    assert [p["way"] for p in a.passes] == ["normal", "normal", "inverted", "normal"], a.passes
    # the keeper: a cut to a new place is kept once four reads agree on it
    k = run.ViewKeeper((0, 1))
    seq = [[1.0, 1.0, 1.0]] * 3 + [[58.0, 1.0, 1.0], [1.1, 1.0, 1.0]] + [[200.0, 1.0, 1.0]] * 5
    k.update([(i, [p, [0.0, 1.0, 0.0]]) for i, p in enumerate(seq)])
    assert k.kept == [True] * 3 + [False, True] + [True] * 5 and k.dropped == 1, k.kept
    # the watches added with --pad follow; refused with --pad live
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view"),
                                   stage.env())
        assert status == 0 and "the look tests by the level's counts" in out, out + err
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert all(spec in settings["watch"] for spec in run.LOOK_COUNTS) and settings["look_by"] == "counts", \
            settings
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "live", "--answer-view",
                                              "--look-by", "counts"), stage.env())
        assert status != 0 and "--look-by counts needs --pad follow" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--look-by", "camera", "--skip-scenes"), stage.env())
        assert status != 0 and "--skip-scenes needs --look-by counts" in err, err
        # --device-near: how near the flag the spiral hands over, kept in
        # the settings; a distance under 0.5 refused
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--device-near", "6"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_device"]["near"] == 6.0, settings["answer_device"]
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--device-near", "0.1"), stage.env())
        assert status != 0 and "--device-near is a distance" in err, err
        # (6 is the default: the device answer takes over
        # as the walk begins)
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_device"]["near"] == 6.0 == run.DEVICE_NEAR, settings["answer_device"]
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--look-by", "camera"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and not any(spec in settings["watch"] for spec in run.LOOK_COUNTS), settings
    finally:
        stage.close()
    return "; ".join(notes)


class RevertWorld(LookWorld):
    """LookWorld with the game time (6 ticks a read) and the level's
    trigger volume count (7) read after the counts. At LEVEL_START the
    game time goes back to 0 (a level's start, before any test). At
    REVERT_AT the level is set back (a death): the game time to
    7, held there HOLD reads (a load), the player back at the start, the
    four look tests again from 5 s later; with OTHER the count becomes 52
    then (another level, not a revert)."""

    def __init__(self, start, revert_at=None, level_start=None, hold=0, other=False, **world):
        LookWorld.__init__(self, start, **world)
        self.start_eye = list(start)
        self.revert_at, self.level_start, self.hold, self.other = revert_at, level_start, hold, other
        self.ticks, self.count, self.held_reads, self.reverted_at = 500, 7, 0, None

    def read(self):
        LookWorld.read(self)
        if self.level_start is not None and self.t >= self.level_start:
            self.level_start, self.ticks = None, 0
        if self.revert_at is not None and self.t >= self.revert_at:
            self.revert_at, self.reverted_at, self.ticks, self.held_reads = None, self.t, 7, self.hold
            self.eye, self.pitch, self.yaw = list(self.start_eye), 0.0, 0.0
            if self.other:
                self.count = 52
            else:
                self.test, self.g17, self.g18, self.wait_reads = 0, 0, 0, 0
                self.tests_from = self.t + 5.0
            return
        if self.held_reads:
            self.held_reads -= 1
        else:
            self.ticks += 6

    def values(self):
        return LookWorld.values(self) + [self.ticks, self.count]


def revert_world_run(limit=200.0, **world):
    """The view answer by the counts with --answer-revert against a
    RevertWorld, from its look phase, to LIMIT: (world, answer)."""
    w = RevertWorld([0.0, 0.0, 1.6], **world)
    a = run.ViewAnswer(0.0, camera=(0, 1), counts=(14, 15))
    a.revert_cols = (16, 17)
    a.frame_time = DeviceWorld.FRAME
    a.phase, a.next_at = "look", 0.0
    samples, t, next_read = [], 0.0, 0.0
    while t < limit:
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def revert_answer():
    """--answer-revert: a revert in the level of the look tests
    (the game time back, the volume count the same, after a test passed)
    lets the sticks go and answers the four tests again, then walks again;
    judged only once the game time runs on (a load's hold); a step back
    before any test (a level's start) or with another count (another
    level) is none; the device and volume answers begin again, rows kept;
    the watches added, and the refusals."""
    w, a = revert_world_run(revert_at=120.0, level_start=4.0)
    s = a.summary()
    assert [p[1] for p in w.passes] == ["normal"] * 8, w.passes
    assert all(p[0] > 120.0 for p in w.passes[4:]), w.passes
    assert len(s["reverts"]) == 1 and 7 <= s["reverts"][0]["game time to"] <= 13 and \
        s["reverts"][0]["phase"] in ("try", "walk") and s["reverts"][0]["look answers"] == 4, s["reverts"]
    assert s["look answers"] == 4 and a.phase == "walk" and a.walked_at > 120.0, (s["look answers"], a.phase)
    rows = [r for r in a.rows if r["phase"] == "revert"]
    assert len(rows) == 1 and "tick" in rows[0]["what"], rows
    text = "\n".join(run.answer_text(s))
    assert "--answer-revert: a revert at 120 s (the game time from tick" in text, text[:600]
    # a load's hold: judged once the game time runs on again
    w, a = revert_world_run(revert_at=120.0, hold=20)
    assert len(a.reverts) == 1 and a.reverts[0]["judged at"] >= 120.0 + 20 * DeviceWorld.FRAME - 0.6, a.reverts
    assert len(w.passes) == 8, w.passes
    # another level: no revert, and none looked for after
    w, a = revert_world_run(revert_at=120.0, other=True)
    assert not a.reverts and a.revert_off and "another level" in a.revert_off and a.phase == "walk", \
        (a.reverts, a.revert_off, a.phase)
    assert "no more looked for" in "\n".join(run.answer_text(a.summary()))
    # no revert: the answers as without the setting
    w, a = revert_world_run(limit=100.0)
    assert not a.reverts and a.phase == "walk" and len(w.passes) == 4, (a.reverts, a.phase)
    assert "no revert in the tests' level" in "\n".join(run.answer_text(a.summary()))
    # the device and volume answers begin again, as made, rows kept
    d = run.DeviceAnswer(dict(DEVICE_COLS), 79, 6, 6.0)
    d.watcher, d.keeper = "the watcher", "the keeper"
    d.state, d.presses, d.rows = "done", 5, [{"run second": 1.0, "what": "a press"}]
    d.restart(50.0)
    assert d.state == "waiting" and d.presses == 0 and d.near_flag == 6.0 and d.restarts == 1, vars(d)
    assert d.watcher == "the watcher" and d.keeper == "the keeper" and len(d.rows) == 2 and \
        "begun again" in d.rows[-1]["what"], d.rows
    v = run.VolumeAnswer({"point": 0}, 3, -1, 120.0, {"x": 1})
    v.state, v.visited, v.rows = "carried", [3, 4], []
    v.restart(60.0)
    assert v.state == "waiting" and v.visited == [3] and v.index == 3 and v.wait_most == 120.0 and \
        v.others == {"x": 1} and len(v.rows) == 1, vars(v)
    # the watches with --answer-revert; refused without the view answer or
    # with the camera's look
    stage = Stage()
    try:
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-revert"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and all(spec in settings["watch"] for spec in run.REVERT_SPECS) and \
            settings["answer_revert"] == {"back": run.REVERT_BACK, "most": run.REVERT_MOST}, settings
        assert "after a revert in the tests' level, the look tests again" in out, out
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--answer-revert"), stage.env())
        assert status != 0 and "--answer-revert needs --answer-view" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--look-by", "camera", "--answer-revert"), stage.env())
        assert status != 0 and "--answer-revert needs --look-by counts" in err, err
    finally:
        stage.close()
    return "1 revert answered (8 passes), a load's hold, another level, none; restarts; the watches"


@check
def live_run():
    """A whole run with --pad live --answer-view against a stand-in Wine
    that maps the image's file and the stand-in library's file and plays a
    level whose three look tests want the view down, up and down: the run
    gets the library and no script, the harness finds the library in the
    process and plays the first script's press on its record, then answers
    the three tests from the camera (a test inverted the other way round
    too, with another value watched before the camera) and walks; the
    report has the steps, the answer's rows and the walk; --answer-view
    without --pad live, or with --then, is refused."""
    stage = Stage()
    try:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--answer-view"), stage.env())
        assert status != 0 and "--answer-view needs --pad follow or --pad live" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "live", "--answer-view", "--then",
                                            "walk"), stage.env())
        assert status != 0 and "no --then" in err, err
        library = fake_pad_library(os.path.join(stage.dir, "port_fake_gamepads.dll"))
        script = os.path.join(stage.dir, "first.txt")
        with open(script, "w") as f:
            f.write("0.5 press start-button 0.5 # title screen: start\n")
        results = []
        for name, inverted in (("live", ""), ("live-inverted", "1")):
            seen = os.path.join(stage.dir, name + "-seen.json")
            # the inverted run watches another value first: the answer finds the camera by its name
            more = ["--watch", "g_example"] if inverted else []
            status, o, err = capture(stage.argv("--no-data", "--pad", "live", "--pad-library", library, "--answer-view",
                                                "--answer-pace", "0.2", "--watch-every", "0.1", "--script", script,
                                                "--script-delay", "0", "--seconds", "18", "--name", name, *more),
                                     dict(stage.env("live"), FAKE_PAD_SEEN=seen, FAKE_LEVEL_AT="3",
                                          FAKE_INVERTED=inverted))
            assert status == 0, err + o
            run_env = stage.seen_runs()[-1]["env"]
            assert "HALO2_PORT_GAMEPAD_SCRIPT" not in run_env and \
                run_env["HALO2_PORT_GAMEPAD_LIBRARY"] == "Z:" + library, run_env
            with open(seen) as f:
                game = json.load(f)
            report, text = stage.report(name), stage.text(name)
            lp, a = report["summary"]["live pad"], report["summary"]["answer"]
            # (a write may fail as the program ends: it unmaps the library)
            assert lp["found at run second"] is not None and lp["steps made"] == 2 and lp["writes"] >= 10 and \
                lp["failed writes"] <= 2, lp
            assert [1, 0x10] in [s[1:] for s in game["seen"]] and game["seen"][-1][1:] == [1, 0], game
            pads = [(g["what"], g.get("note")) for g in report["summary"]["gamepad"] if "line" in g]
            assert pads[:2] == [("start-button down", "title screen: start"), ("start-button up", "title screen: start")], \
                pads[:3]
            assert game["tests"] == 3 and a["look answers"] == 3 and a["walks from run second"] is not None, (game, a)
            looks = [r for r in a["rows"] if r["phase"] == "look" and r["answered"]]
            assert [r["what"] for r in looks[:3]] == ["the view down", "the view up", "the view down"], looks
            assert game["x"] > 5.5 and a["spiral walks"] >= 1, (game["x"], a)
            assert ("look test 1: the view down" in [p[1] for p in pads]) and "The view answer" in text and \
                "gamepad: played by the harness" in text, text
            if inverted:
                assert a["inverted at the end"] and any(r.get("way") == "inverted" for r in looks), looks
            else:
                assert not a["inverted at the end"] and looks[0]["stick"] == -1, looks
            with open(os.path.join(stage.out, name, "answer.tsv")) as f:
                assert f.readline().startswith("run second\tphase\twhat") and len(f.readlines()) == len(a["rows"])
            results.append("%s: %d pushes, walking from %.1f s" % (name, a["look pushes"], a["walks from run second"]))
    finally:
        stage.close()
    return "; ".join(results)


@check
def followed_pieces():
    """--pad follow's parts: the runtime's source is read for the setting;
    a round of a second script moved to its start on the script's clock
    with its heading, its comments in the first round only and its +TIME
    lines kept; the pad
    adds the view answer's steps as lines made at once and gives their
    lines back; it is ready once the runtime says it reads the copy, and
    says so when the runtime does not follow it."""
    d = scratch()
    try:
        source = os.path.join(d, "gamepad_script.c")
        with open(source, "w") as f:
            f.write("/* reads HALO2_PORT_GAMEPAD_SCRIPT */\n")
        assert not run.follow_known(source) and not run.follow_known(os.path.join(d, "none.c"))
        with open(source, "a") as f:
            f.write('/* getenv("%s") */\n' % run.FOLLOW_SETTING)
        assert run.follow_known(source)
        raws = ["# a walk", "0 stick left 0 1 # forward", "+2 stick left 0 0", "3.5 press a-button 0.5", ""]
        one = run.follow_round(raws, 42.0, 1, 3)
        assert one == ["# the second script, round 1, from script second 42", "# a walk",
                       "42 stick left 0 1 # forward", "+2 stick left 0 0", "45.5 press a-button 0.5", ""], one
        two = run.follow_round(raws, 46.0, 2, 3)
        assert two == ["# the second script, round 2, from script second 46", "46 stick left 0 1 # forward",
                       "+2 stick left 0 0", "49.5 press a-button 0.5"], two
        assert run.THEN_HEAD_RE.match(one[0]) and run.THEN_HEAD_RE.match(two[0]).group(1) == "2"
        copy = os.path.join(d, "copy.txt")
        with open(copy, "w") as f:
            f.write("0.5 press start-button 8\n")
        lines = []
        pad = run.FollowPad(copy, lines, run.pad_events([{"time": 0.5, "line": 1, "action": "press",
                                                          "words": ["start-button", "8"]}]))
        assert not pad.ready and not pad.attach(None, 10.0, 1.0)
        lines.append((10.0, "port runtime: gamepad script: Z:%s: 1 lines, 1 steps; a gamepad in the first port; "
                            "the file is followed" % copy))
        assert pad.attach(None, 10.5, 1.5) and pad.ready and pad.followed and pad.found_at == 1.0
        got = pad.play(11.0, [(100001, "stick", ["right", "0", "-1"], "look test 1: the view down"),
                              (100002, "stick", ["left", "0", "0"], "look test 1: the view down")])
        assert got == [2, 3] and pad.where()["lines added"] == 2, (got, pad.where())
        with open(copy) as f:
            text = f.read().splitlines()
        assert text[1:] == ["+0 stick right 0 -1  # look test 1: the view down",
                            "+0 stick left 0 0  # look test 1: the view down"], text
        # lines that somebody else adds (a push made by hand) are counted, one with no end of line too
        for by_hand, first, others in (("+0 stick left 0 1  # by hand\n+9 stick left 0 0  # by hand\n", 6, 2), ("+0 tap a-button", 8, 3)):
            with open(copy, "a") as f:
                f.write(by_hand)
            assert pad.play(12.0, [(100003, "tap", ["b-button"], "after it")]) == [first] and pad.by_others == others, pad.count
        with open(copy) as f:
            text = f.read().splitlines()
        assert len(text) == 8 and text[5] == text[7] == "+0 tap b-button  # after it" and text[6] == "+0 tap a-button", text
        other = run.FollowPad(copy, [(1.0, "port runtime: gamepad script: Z:x: 1 lines, 1 steps; a gamepad in "
                                           "the first port")], [])
        assert other.attach(None, 2.0, 1.0) and other.followed is False and "does not say it follows" in \
            other.problem, other.where()
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "2 rounds on the script's clock, 2 answer lines added, a reader that does not follow it named"


@check
def follow_run():
    """Whole runs with --pad follow against a stand-in Wine whose script
    reader follows the run's copy: the first script's press read from the
    copy, then the three look tests answered by lines added to it and the
    walk (the same level as live_run's); and a repeated second script added
    a round at a time, each once the round before was made. --pad follow is
    refused when port/runtime's reader does not follow its file."""
    stage = Stage()
    try:
        plain = os.path.join(stage.dir, "plain.c")
        with open(plain, "w") as f:
            f.write("/* no following */\n")
        source = os.path.join(stage.dir, "gamepad_script.c")
        with open(source, "w") as f:
            f.write('/* getenv("%s") */\n' % run.FOLLOW_SETTING)
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--script-source", plain),
                                 stage.env())
        assert status != 0 and "does not follow its file" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--script-source", source),
                                 stage.env())
        assert status == 0 and "follows the run's copy" in o, o + err
        script = os.path.join(stage.dir, "first.txt")
        with open(script, "w") as f:
            f.write("0.5 press start-button 0.5 # title screen: start\n")
        seen = os.path.join(stage.dir, "follow-seen.json")
        # (a slower pace than live_run's: the gaps then outlast the level's
        # still second after each test by more on a busy machine)
        status, o, err = capture(stage.argv("--no-data", "--pad", "follow", "--script-source", source,
                                            "--answer-view", "--answer-pace", "0.3", "--watch-every", "0.1",
                                            "--script", script, "--script-delay", "0", "--seconds", "18",
                                            "--name", "follow"),
                                 dict(stage.env("follow"), FAKE_PAD_SEEN=seen, FAKE_LEVEL_AT="3"))
        assert status == 0, err + o
        run_env = stage.seen_runs()[-1]["env"]
        copy = os.path.join(stage.out, "follow", "gamepad-script.txt")
        assert run_env["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy and run_env[run.FOLLOW_SETTING] == "1" and \
            "HALO2_PORT_GAMEPAD_LIBRARY" not in run_env, run_env
        with open(seen) as f:
            game = json.load(f)
        report, text = stage.report("follow"), stage.text("follow")
        fp, a = report["summary"]["followed script"], report["summary"]["answer"]
        assert fp["followed"] and fp["lines added"] >= 6 and fp["steps made"] >= 8, fp
        # (on a busy machine a walk try can come out short: one more look
        # push then comes between two tries, and is answered too)
        assert game["tests"] == 3 and a["look answers"] >= 3 and a["walks from run second"] is not None, (game, a)
        # (--look-by counts is the default with --pad follow; the stand-in's
        # map has no script globals, so the camera judges)
        assert report["settings"]["look_by"] == "counts" and a["look by"] == "camera", (report["settings"], a)
        looks = [r for r in a["rows"] if r["phase"] == "look" and r["answered"]]
        assert [r["what"] for r in looks[:3]] == ["the view down", "the view up", "the view down"], looks
        assert game["x"] > 5.5 and a["spiral walks"] >= 1, (game["x"], a)
        pads = [(g["what"], g.get("note")) for g in report["summary"]["gamepad"] if "line" in g]
        assert pads[:2] == [("start-button down", "title screen: start"), ("start-button up", "title screen: start")], \
            pads[:3]
        assert "look test 1: the view down" in [p[1] for p in pads], pads
        with open(copy) as f:
            added = f.read().splitlines()[1:]
        assert added[0].startswith("+0 stick right 0 -1") and "# look test 1: the view down" in added[0], added[:2]
        assert "which it follows" in text and "and said it follows it" in text and "The view answer" in text, text
        # the menus' presses are the first script's: the lines the answer
        # adds (after the copy's first line here) are not counted there
        assert report["settings"]["script_lines"] == 1, report["settings"].get("script_lines")
        # the second script, a round at a time
        second = os.path.join(stage.dir, "second.txt")
        with open(second, "w") as f:
            f.write("# a step forward\n0 stick left 0 1 # forward\n1 stick left 0 0 # stop\n")
        seen = os.path.join(stage.dir, "rounds-seen.json")
        status, o, err = capture(stage.argv("--no-data", "--pad", "follow", "--script-source", source,
                                            "--script", script, "--script-delay", "0", "--then", second,
                                            "--then-at", "2", "--then-repeat", "--seconds", "9", "--name", "rounds"),
                                 dict(stage.env("follow"), FAKE_PAD_SEEN=seen, FAKE_LEVEL_AT="100"))
        assert status == 0, err + o
        report, text = stage.report("rounds"), stage.text("rounds")
        fp, then = report["summary"]["followed script"], report["settings"]["then"]
        with open(seen) as f:
            game = json.load(f)
        firsts = [m[0] for m in game["made"] if m[2] == "left stick 0.00 1.00"]
        assert fp["rounds added"] >= 3 and then["rounds added"] == fp["rounds added"] and then["later_line"], (fp, then)
        assert len(firsts) >= 3 and all(0.8 <= b - a <= 1.6 for a, b in zip(firsts, firsts[1:])), firsts
        # on the runtime's clock: the rounds do not drift (each a script
        # length after the one before, however late a round was added)
        assert all(abs(f - firsts[0] - k) <= 0.6 for k, f in enumerate(firsts)), firsts
        # the first round at --then-at: 1 s after the first script's press came up
        assert 1.8 <= firsts[0] <= 2.8, firsts
        with open(os.path.join(stage.out, "rounds", "gamepad-script.txt")) as f:
            copy_text = f.read()
        assert copy_text.count("# the second script, round ") == fp["rounds added"] and \
            copy_text.count("# a step forward") == 1, copy_text
        steps = report["summary"]["watch"]["second script steps"] if report["summary"].get("watch") else None
        assert steps is None and "a round at a time" in text, text
    finally:
        stage.close()
    return "the answer by %d lines added (%d look pushes, walking from %.1f s); %d rounds a round at a time" % (
        len(added), a["look pushes"], a["walks from run second"], fp["rounds added"])


@check
def title_times():
    """The title screen's time from a run's frame notes, the table of
    measured times, and the delay --script-delay auto makes of them."""
    start = [(0.25 * i, 6 * i) for i in range(1, 6)]            # the start: frames 6 to 30 in 1.25 s
    notes = start + [(4.0, 31), (6.5, 32), (9.0, 33)]
    assert run.title_frame(notes) == (4.0, 31, 1.25), run.title_frame(notes)
    assert run.title_frame(start) is None, "a run with no pause has no title time"
    assert run.title_frame([(0.5, 1), (3.0, 2), (5.5, 3)]) is None, "a pause in the start's first frames counted"
    assert run.title_frame(start + [(4.0, 60)]) is None, "many frames across a gap is no pause"
    assert run.title_frame(start + [(1.25 + run.TITLE_PAUSE - 0.1, 31)]) is None, "a short gap is no pause"
    assert run.title_frame(start + [(1.25 + run.TITLE_PAUSE, 32)]) == (1.25 + run.TITLE_PAUSE, 32, 1.25)
    # a few slow frames before the pause are not the pause (a busy
    # machine's start: 1 to 2 s apart, then the pause of seconds)
    slow = start + [(2.9, 31), (4.7, 32), (10.7, 33), (14.2, 34)]
    assert run.title_frame(slow) == (10.7, 33, 4.7), run.title_frame(slow)
    # a pause that begins after the second press went down is not the
    # title screen's (the menus took that press; its images drew
    # their start with no pause, and the first came in the level's load)
    assert run.title_frame(slow, before=5.0) == (10.7, 33, 4.7)
    assert run.title_frame(slow, before=4.7) is None and run.title_frame(slow, before=1.0) is None
    assert run.second_down([(30.0, 38.0, 16)]) is None and run.second_down([(30.0, 38.0, 16), (55.0, None, 17)]) == 55.0
    play = run.load_play()
    steps, _ = play.read_script(run.timed_script(play, play.find_script("campaign")))
    first = run.first_press(steps)
    assert first == min(s["time"] for s in steps) and run.first_press([]) is None
    # the delay: whole seconds, the first press MARGIN after the latest
    # time measured, never before the script's own time
    delay, why = run.auto_delay(8.0, [11.0, 17.4, 12.3])
    assert delay == 15.0 and "11.0 to 17.4 s in the 3 runs" in why, (delay, why)
    assert run.auto_delay(8.0, [11.0], margin=1.0)[0] == 4.0
    assert run.auto_delay(8.0, [1.0])[0] == 0.0 and run.auto_delay(None, [30.0])[0] == 0.0
    delay, why = run.auto_delay(8.0, [])
    assert delay == float(-int(-(run.TITLE_FALLBACK + run.TITLE_MARGIN - 8.0) // 1)) and "no title time" in why
    # the table: only runs with the same graphics backend and trace
    # setting count, and only the newest of them
    d = scratch()
    try:
        table = os.path.join(d, "sub", run.TITLE_TIMES_NAME)
        assert run.read_title_times(table, "vulkan", False) == []
        for i in range(run.TITLE_SAMPLE + 3):
            run.note_title_time(table, "run%d" % i, "msvcrt", "vulkan", False, (10.0 + i, 137), 20.5, 12)
        run.note_title_time(table, "soft", "msvcrt", "software", False, (99.0, 137), None, 0)
        run.note_title_time(table, "traced", "ucrtbase", "vulkan", True, (77.5, 138), 80.0, 0)
        got = run.read_title_times(table, "vulkan", False)
        assert got == [13.0 + i for i in range(run.TITLE_SAMPLE)], got
        assert run.read_title_times(table, "software", False) == [99.0]
        assert run.read_title_times(table, "vulkan", True) == [77.5]
        with open(table) as f:
            rows = f.read().splitlines()
        assert rows[0].split("\t") == list(run.TITLE_TIMES_HEAD) and len(rows) == run.TITLE_SAMPLE + 6
        assert all(len(r.split("\t")) == len(run.TITLE_TIMES_HEAD) for r in rows)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    # the scripted gamepad's first button down among a run's lines
    lines = [(100.0, "port windows: start-up done; calling main"),
             (120.5, "port runtime: gamepad script: 20.00 s (line 9): start-button down"),
             (123.5, "port runtime: gamepad script: 23.00 s (line 9): start-button up")]
    assert run.first_down(lines, 100.0) == 20.5 and run.first_down(lines[:1], 100.0) is None
    assert run.first_down([(5.0, "port runtime: gamepad script: 1.00 s (line 2): left-trigger down 0.50")], 1.0) == 4.0
    assert run.first_down(lines[2:], 100.0) is None
    # the presses of a run's lines (a button's down with its next up; one
    # still down at the end has no up), and the frames drawn while one
    # was down
    lines += [(130.6, "port runtime: gamepad script: 30.00 s (line 10): a-button down"),
              (131.9, "port runtime: gamepad script: 31.00 s (line 11): left-trigger down 0.50"),
              (133.5, "port runtime: gamepad script: 33.00 s (line 10): a-button up"),
              (140.7, "port runtime: gamepad script: 40.00 s (line 12): start-button down")]
    # each at the runtime's own second, however late its note was read
    #: the soonest read ones give where that clock began
    assert [round(x, 3) for x in run.pad_seconds(lines).values()] == [120.5, 123.5, 130.5, 131.5, 133.5, 140.5] and \
        not run.pad_seconds(lines[:1])
    assert run.presses(lines, 100.0) == [(20.5, 23.5, 9), (30.5, 33.5, 10), (31.5, None, 11), (40.5, None, 12)], \
        run.presses(lines, 100.0)
    # two clocks that go apart, 0.1 s in 1,000: a step is counted from the notes near it, whatever a late one says
    apart = [(100.0 + 1.0001 * t + (4.0 if t == 500 else 0.05 * (t % 3)), "port runtime: gamepad script: %.2f s (line 9): "
              "left stick 0.00 1.00" % t) for t in range(0, 3000, 7)] + [(3500.0, "another line")]
    off = [got - (100.0 + 1.0001 * t) for t, got in zip(range(0, 3000, 7), run.pad_seconds(apart).values())]
    assert -0.031 <= min(off) and max(off) <= 0.001, (min(off), max(off))
    notes = [(19.0, 136), (21.0, 137), (23.6, 138), (26.0, 139), (34.0, 140)]
    assert run.frames_while_down(notes, 20.5, 23.5) == 2, "a frame noted just after the release counts"
    assert run.frames_while_down(notes, 20.5, 23.5, not_before=23.0) == 1
    assert run.frames_while_down(notes, 20.5, 23.5, not_before=24.0) == 0
    assert run.frames_while_down(notes, 30.0, 33.0) == 0, "no frame while the press was down"
    # the first press and the title screen: the game takes a press as it
    # goes down, at the first frame drawn while it is down; the title
    # screen is ready from the frame before its pause
    title = run.title_frame(slow)
    assert run.first_press_lost(slow, 11.0, 14.0, title) is None, "a press after the title's first frame"
    assert run.first_press_lost(slow, 5.0, 11.0, title) is None, "a press that went down in the pause"
    assert run.first_press_lost(slow, 4.0, 7.0, title) is None, "first seen at the frame before the pause"
    assert "no frame" in run.first_press_lost(slow, 5.0, 8.0, title), "a press over within the pause"
    assert "before the title screen was ready" in run.first_press_lost(slow, 2.0, 12.0, title), \
        "a press that went down before the title was ready, held across its first frame"
    assert "before the title screen was ready" in run.first_press_lost(slow, 0.9, 2.0, title)
    return "6 note lists, 4 delays, a table of %d rows, 4 presses, 6 first presses" % (run.TITLE_SAMPLE + 5)


@check
def early_press_started_again():
    """--script-delay auto against a stand-in whose title screen comes at
    5 s: a run whose first press was over before it (no frame drawn while
    it was down) is stopped and started again with the delay its own
    title time gives, and so is one whose press went down before the
    title screen was ready and was held across its first frame; a delay
    given as a number is run as it is; a press that goes down in the
    pause and is still down at the title's first frame is not started
    again; the report counts the frames drawn under each press."""
    stage = Stage()
    try:
        script = os.path.join(stage.dir, "press.txt")
        with open(script, "w") as f:
            f.write("# a test script\n1 press start-button 0.5   # the title: start\n")
        table = os.path.join(stage.out, run.TITLE_TIMES_NAME)
        # an earlier run on a quiet machine: the title at 0.6 s
        run.note_title_time(table, "earlier", "msvcrt", "vulkan", False, (0.6, 26), 2.0, 0)
        argv = stage.argv("--script", script, "--data", stage.data, "--every", "0.5", "--title-margin", "1",
                          "--name", "auto")
        argv[argv.index("--seconds") + 1] = "10"
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        report, text = stage.report("auto"), stage.text("auto")
        runs = [s for s in stage.seen_runs() if s["argv"][0] != "cmd"]
        assert len(runs) == 2, "the run was not started again: %d runs" % len(runs)
        again = report["settings"]["restarts"]
        assert len(again) == 1 and again[0]["script delay"] == 1.0 and again[0]["frame"] == 26, again
        assert 4.5 <= again[0]["title second"] <= 6.5 and again[0]["first press began"] < again[0]["title second"], again
        assert again[0]["why"] == "no frame was drawn while it was down", again
        # the second run: the delay from the first one's own title time
        want = run.auto_delay(1.0, [0.6, round(again[0]["title second"], 1)], margin=1.0)[0]
        assert report["settings"]["script_delay"] == want and want >= 4.0, (report["settings"], want)
        copy = os.path.join(stage.out, "auto", "gamepad-script.txt")
        assert runs[1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        play = run.load_play()
        later, problems = play.read_script(copy)
        assert not problems and later[0]["time"] == 1.0 + want and later[0]["note"] == "the title: start", later
        title = report["summary"]["title"]
        assert title["frame"] == 26 and title["after the title"] > 0, title
        assert "started again: the title screen's first frame (frame 26)" in text and "before it" in text, text
        assert "and no frame was drawn while it was down: the game cannot have taken it" in text, text
        assert "the first press began" in text and "after it" in text and "BEFORE" not in text, text
        assert "the title screen can have taken it" in text and "NOT taken" not in text, text
        assert title["lost"] is None and 0.75 <= title["ready"] <= 1.5, title
        # the press of the second run was down while a frame was drawn
        done = report["summary"]["presses"]
        assert len(done) == 1 and done[0]["line"] == 2 and done[0]["frames while down"] >= 1, done
        assert "presses the game cannot have taken (it reads the gamepad once a frame and takes a press as it " \
            "goes down" in text and "title screen was ready): 0 of 1" in text, text
        assert report["summary"]["stop"]["kind"] == "time limit", report["summary"]["stop"]
        assert report["summary"]["data"] == {"files": 1, "unchanged": True}
        for sub in ("root", "live", "work"):
            assert not os.path.exists(os.path.join(stage.out, "auto", sub)), "%s was left" % sub
        # the frames kept are the second run's own
        assert report["frames"] and all(f["second"] <= 10.5 for f in report["frames"]), report["frames"]
        with open(table) as f:
            rows = [r.split("\t") for r in f.read().splitlines()[1:]]
        assert [r[1] for r in rows] == ["earlier", "auto", "auto"] and rows[1][8] == "1" and rows[2][8] == "%g" % want
        # a delay given as a number: run as it is, and the report says the
        # press came before its screen
        argv = stage.argv("--script", script, "--data", stage.data, "--every", "0.5", "--script-delay", "1",
                          "--name", "fixed")
        argv[argv.index("--seconds") + 1] = "7"
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        assert len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"]) == 3
        report, text = stage.report("fixed"), stage.text("fixed")
        assert report["settings"]["restarts"] == [] and report["settings"]["script_delay"] == 1.0
        assert report["summary"]["title"]["after the title"] < 0 and "BEFORE it" in text, text
        assert report["summary"]["presses"][0]["frames while down"] == 0, report["summary"]["presses"]
        assert "title screen was ready): 1 of 1 (script lines 2)" in text, text
        assert "BEFORE it: NOT taken (no frame was drawn while it was down)" in text, text
        # a press that goes down in the pause before the title screen and
        # is still down when that screen's first frame is drawn: its first
        # frame is the title's, so it is not started again
        held = os.path.join(stage.dir, "held.txt")
        with open(held, "w") as f:
            f.write("2.2 press start-button 4.0   # the title: start, held across its first frame\n")
        argv = stage.argv("--script", held, "--data", stage.data, "--every", "0.5", "--title-margin", "1",
                          "--name", "held")
        argv[argv.index("--seconds") + 1] = "8"
        before = len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"])
        os.unlink(table)
        run.note_title_time(table, "earlier", "msvcrt", "vulkan", False, (0.6, 26), 2.0, 0)
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        assert len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"]) == before + 1, "started again"
        report = stage.report("held")
        assert report["settings"]["restarts"] == [] and report["settings"]["script_delay"] == 0.0, report["settings"]
        assert report["summary"]["title"]["after the title"] < 0, report["summary"]["title"]
        assert report["summary"]["title"]["lost"] is None, report["summary"]["title"]
        assert report["summary"]["presses"][0]["frames while down"] >= 1, report["summary"]["presses"]
        assert "BEFORE it, and the title screen can have taken it" in stage.text("held"), stage.text("held")
        # a press that goes down among the start's frames, before the
        # title screen is ready, and is held across its first frame: the
        # game takes a press as it goes down, so this one is lost. Run as
        # it is, the report says so; with auto the run is started again
        early = os.path.join(stage.dir, "early.txt")
        with open(early, "w") as f:
            f.write("0.4 press start-button 6.0   # the title: start, down too early and held\n")
        argv = stage.argv("--script", early, "--data", stage.data, "--every", "0.5", "--script-delay", "0",
                          "--name", "early")
        argv[argv.index("--seconds") + 1] = "8"
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        report, text = stage.report("early"), stage.text("early")
        assert report["settings"]["restarts"] == [], report["settings"]
        assert "before the title screen was ready" in report["summary"]["title"]["lost"], report["summary"]["title"]
        done = report["summary"]["presses"]
        assert done[0]["frames while down"] >= 2 and done[0]["lost"], done
        assert ", not taken]" in text and "title screen was ready): 1 of 1 (script lines 1)" in text, text
        assert "NOT taken (it went down before the title screen was ready" in text, text
        assert "--script-hold" not in text.split("the longest time between two frames")[1].split("\n")[0], text
        os.unlink(table)
        run.note_title_time(table, "earlier", "msvcrt", "vulkan", False, (0.1, 26), 2.0, 0)
        argv = stage.argv("--script", early, "--data", stage.data, "--every", "0.5", "--title-margin", "0",
                          "--name", "early-auto")
        argv[argv.index("--seconds") + 1] = "7"
        before = len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"])
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        assert len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"]) == before + 2, "not started again"
        again = stage.report("early-auto")["settings"]["restarts"]
        assert len(again) == 1 and again[0]["script delay"] == 0.0, again
        assert "before the title screen was ready" in again[0]["why"], again
        assert "it went down before the title screen was ready" in stage.text("early-auto")
        assert stage.report("early-auto")["settings"]["script_delay"] >= 4.0
        # the first pause comes after the second press went down (the
        # menus took both): no title screen is taken from it, and the run is
        # not started again (three runs were started again 200 s
        # on, from a pause in the level's load)
        two = os.path.join(stage.dir, "two.txt")
        with open(two, "w") as f:
            f.write("1 press start-button 0.5 # the title: start\n3 press start-button 0.5 # a menu\n")
        os.unlink(table)
        run.note_title_time(table, "earlier", "msvcrt", "vulkan", False, (0.1, 26), 2.0, 0)
        argv = stage.argv("--script", two, "--data", stage.data, "--every", "0.5", "--title-margin", "0",
                          "--name", "late-pause")
        argv[argv.index("--seconds") + 1] = "11"
        before = len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"])
        status, out, err = capture(argv, dict(stage.env("title"), FAKE_LATE_PAUSE="1"))
        assert status == 0, err + out
        assert len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"]) == before + 1, "started again"
        report = stage.report("late-pause")
        assert report["settings"]["restarts"] == [] and "title" not in report["summary"] or \
            not report["summary"].get("title", {}).get("frame"), report["summary"].get("title")
        # started again with a followed script: the run started again reads
        # the new copy and still follows it (a run started again
        # lost the live pad's library)
        source = os.path.join(stage.dir, "gamepad_script.c")
        with open(source, "w") as f:
            f.write('/* getenv("%s") */\n' % run.FOLLOW_SETTING)
        os.unlink(table)
        run.note_title_time(table, "earlier", "msvcrt", "vulkan", False, (0.1, 26), 2.0, 0)
        argv = stage.argv("--script", early, "--data", stage.data, "--every", "0.5", "--title-margin", "0",
                          "--pad", "follow", "--script-source", source, "--name", "early-follow")
        argv[argv.index("--seconds") + 1] = "7"
        before = len([s for s in stage.seen_runs() if s["argv"][0] != "cmd"])
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        runs = [s for s in stage.seen_runs() if s["argv"][0] != "cmd"][before:]
        copy = os.path.join(stage.out, "early-follow", "gamepad-script.txt")
        assert len(runs) == 2 and all(r["env"].get(run.FOLLOW_SETTING) == "1" and
                                      r["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy for r in runs), \
            [dict((k, v) for k, v in r["env"].items() if k.startswith("HALO2_PORT_GAMEPAD")) for r in runs]
        # no frame asked: nothing times the title, and the report says so
        argv = stage.argv("--script", script, "--data", stage.data, "--name", "blind")
        argv[argv.index("--seconds") + 1] = "6"
        status, out, err = capture(argv, stage.env("title"))
        assert status == 0, err + out
        assert "the title screen: not timed (the run asked for no frame" in stage.text("blind")
        assert "title" not in stage.report("blind")["summary"]
    finally:
        stage.close()
    return "a run started again once, with its first press %g s later" % want


@check
def player_executable():
    """--xbe (or HALO2_PORT_XBE): the player's own executable reaches the
    run spelled for Wine's Z: drive, is found unchanged after it, and is
    never named in a report; the loader's line when it found no start-up
    values is read."""
    path = os.path.join(ROOT, "port", "library", "startup.c")
    lines = 0
    if os.path.isfile(path):
        with open(path) as f:
            text = f.read()
        assert run.LOADER_MISSING_TEXT in text and 'getenv("%s")' % run.LOADER_SETTING in text, \
            "port/library/startup.c no longer writes the line or reads the setting the harness knows"
        lines = 1
    stage = Stage()
    try:
        xbe = os.path.join(stage.dir, "players-own-program.bin")
        with open(xbe, "wb") as f:
            f.write(b"not an executable: a file of port/winplay/test.py's own\n")
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--xbe", xbe), stage.env())
        assert status == 0, err
        assert "%s=(the player's executable)" % run.LOADER_SETTING in out and "players-own-program" not in out, out
        status, out, err = capture(stage.argv("--no-data", "--xbe", xbe, "--name", "with"), stage.env())
        assert status == 0, err + out
        seen = stage.seen_runs()[-1]["env"]
        assert seen[run.LOADER_SETTING] == "Z:" + xbe, seen.get(run.LOADER_SETTING)
        report, text = stage.report("with"), stage.text("with")
        assert report["settings"]["xbe"] is True and report["summary"]["start-up values"] == "asked for"
        assert report["summary"]["executable"] == {"unchanged": True}
        assert "the player's executable: not changed by the run" in text
        assert "the player's executable was named and the port's loader did not say it found none" in text
        assert "players-own-program" not in text + json.dumps(report) + out, "the executable is named in the report"
        # the setting from the caller's environment, as the data folder's is
        status, out, err = capture(stage.argv("--no-data", "--name", "env"),
                                   dict(stage.env("no-values"), HALO2_PORT_XBE=xbe))
        assert status == 0, err + out
        assert stage.seen_runs()[-1]["env"][run.LOADER_SETTING] == "Z:" + xbe
        report, text = stage.report("env"), stage.text("env")
        assert report["summary"]["start-up values"] == "not found", report["summary"]["start-up values"]
        assert "start-up values: NOT loaded" in text and "the player's executable was named" in text
        # a layer's line that names the file: the report does not
        assert "port example: could not read (the player's executable)" in text, text
        assert "players-own-program" not in text + json.dumps(report), "the executable is named in the report"
        # without it: nothing passed, and the loader's line still read
        status, out, err = capture(stage.argv("--no-data", "--name", "without"), stage.env("no-values"))
        assert status == 0, err + out
        assert run.LOADER_SETTING not in stage.seen_runs()[-1]["env"]
        report, text = stage.report("without"), stage.text("without")
        assert report["settings"]["xbe"] is False and "executable" not in report["summary"]
        assert "start-up values: NOT loaded" in text and "name the player's executable with --xbe" in text
        status, out, err = capture(stage.argv("--no-data", "--name", "plain"), stage.env())
        assert status == 0 and stage.report("plain")["summary"]["start-up values"] == "not asked for"
        assert "start-up values" not in stage.text("plain")
        status, out, err = capture(stage.argv("--no-data", "--xbe", os.path.join(stage.dir, "none")), stage.env())
        assert status != 0 and "--xbe names no file" in err and "none" not in err.replace("names no", ""), err
    finally:
        stage.close()
    return "4 runs, 1 dry run%s" % (", the loader's own line" if lines else " (port/library has no loader here: "
                                                                     "its line not compared)")


@check
def executable_beside_the_data():
    """--xbe-beside: the run's d: is a folder of two links, the data's
    maps folder and the executable under its own name; the loader's
    setting is not passed; the folder is gone after the run, the data and
    the executable are as they were, and no report names the executable."""
    stage = Stage()
    try:
        xbe = os.path.join(stage.dir, "players-own-program.bin")
        with open(xbe, "wb") as f:
            f.write(b"not an executable: a file of port/winplay/test.py's own\n")
        status, out, err = capture(stage.argv("--no-data", "--xbe", xbe, "--xbe-beside"), stage.env())
        assert status != 0 and "--xbe-beside needs the data" in err, err
        status, out, err = capture(stage.argv("--data", stage.data, "--xbe-beside"), stage.env())
        assert status != 0 and "--xbe-beside needs the data" in err, err
        assert not os.path.exists(stage.seen), "something ran"
        status, out, err = capture(stage.argv("--dry-run", "--data", stage.data, "--xbe", xbe, "--xbe-beside"),
                                   stage.env())
        assert status == 0 and run.LOADER_SETTING + "=" not in out and "a folder of two links" in out, out + err
        assert "players-own-program" not in out, out
        for mode, values in (("limit", "asked for"), ("no-values", "not found")):
            name = "beside-" + mode
            status, out, err = capture(stage.argv("--data", stage.data, "--xbe", xbe, "--xbe-beside", "--trace-files",
                                                  "--name", name), stage.env(mode))
            assert status == 0, err + out
            seen = stage.seen_runs()[-1]
            side = os.path.join(stage.out, name, "side")
            assert run.LOADER_SETTING not in seen["env"], "the executable was named to the run"
            assert seen["env"]["HALO2_PORT_DRIVE_D"] == "Z:" + side, seen["env"]["HALO2_PORT_DRIVE_D"]
            assert seen["d"] == {"maps": os.path.join(stage.data, "maps"), "players-own-program.bin": xbe}, seen["d"]
            assert not os.path.lexists(side), "the folder of links was left behind"
            assert os.path.isfile(xbe) and os.path.isfile(os.path.join(stage.data, "maps", "example_level.map"))
            report, text = stage.report(name), stage.text(name)
            assert report["settings"]["xbe_beside"] is True and report["summary"]["start-up values"] == values
            assert report["summary"]["executable"] == {"unchanged": True}
            assert report["summary"]["data"]["unchanged"] is True
            assert "the player's executable beside it" in text, text
            assert ("beside the data, not named, and the port's loader did not say" in text) == (mode == "limit")
            assert ("found none; the player's executable was beside the data, not named)" in text) == \
                (mode == "no-values")
            assert "players-own-program" not in text + json.dumps(report) + out, "the executable is named"
        # a kept side folder (a run stopped hard) goes with --clean; what its links point at stays
        side = os.path.join(stage.out, "beside-limit", "side")
        run.make_side(side, stage.data, xbe)
        status, out, err = capture(["--out", stage.out, "--clean"], stage.env())
        assert status == 0 and not os.path.lexists(side), out + err
        assert os.path.isfile(xbe) and os.path.isfile(os.path.join(stage.data, "maps", "example_level.map"))
    finally:
        stage.close()
    return "2 runs, 1 dry run, 2 refusals"


@check
def names_missing():
    """Names the link left with no definition in the image (its list
    beside the image): the report says how many and which files refer to
    them, only the rows missing with the run's C library; a crash in a
    file that refers to one is tied to them, by the faulting place or by a
    caller on its stack; a crash elsewhere and a run that ends at its time
    limit are not; an image with no such list says nothing."""
    stage = Stage()
    try:
        mine = "src/%s.cpp" % stage.source
        env = dict(stage.env("crash"), FAKE_NAMES_MISSING=mine)
        status, out, err = capture(stage.argv("--no-data", "--tag", "holes", "--name", "holes"), env)
        assert status == 0, err + out
        report, text = stage.report("holes"), stage.text("holes")
        assert report["settings"]["names_missing"] == [
            {"name": "example_slot", "by": [mine]},
            {"name": "example_table", "by": [mine, "port/runtime/files.c"]}], report["settings"]
        assert "the link left 2 names with no definition in this image" in text and \
            "example_slot (referred to by %s)" % mine in text and "example_other" not in text, text
        assert "a likely cause: the faulting place is in %s, which refers to 2 of the 2 names" % mine in text, text
        # the other C library's image has one more row, of another file
        status, out, err = capture(stage.argv("--no-data", "--tag", "holes", "--library", "ucrtbase", "--name",
                                              "holes-u"), env)
        assert status == 0, err + out
        text = stage.text("holes-u")
        assert "the link left 3 names with no definition" in text and "which refers to 2 of the 3 names" in text, text
        # names that another file refers to: said, and not tied to the crash
        env = dict(stage.env("crash"), FAKE_NAMES_MISSING="port/runtime/files.c")
        status, out, err = capture(stage.argv("--no-data", "--tag", "others", "--name", "others"), env)
        assert status == 0, err + out
        text = stage.text("others")
        assert "the link left 2 names with no definition" in text and "a likely cause" not in text, text
        # a run that ends at its time limit: said, no cause
        env = dict(stage.env(), FAKE_NAMES_MISSING=mine)
        status, out, err = capture(stage.argv("--no-data", "--tag", "limit", "--name", "limit"), env)
        assert status == 0, err + out
        text = stage.text("limit")
        assert "the link left 2 names with no definition" in text and "a likely cause" not in text, text
        # no list beside the image: nothing said
        status, out, err = capture(stage.argv("--no-data", "--tag", "whole", "--name", "whole"), stage.env("crash"))
        assert status == 0, err + out
        assert stage.report("whole")["settings"]["names_missing"] == [] and \
            "with no definition" not in stage.text("whole")
        # the tie by a caller on the stack, and by an object named for a port file
        rows = [{"name": "example_slot", "by": ["port/example/pixel.c"]}]
        stop = {"kind": "crash", "at": {"text": "x", "source": "src/other.cpp"},
                "stack": [{"source": "port__example__raster.obj"}, {"source": "port__example__pixel.obj"}]}
        got = run.names_missing_text(stop, rows)
        assert len(got) == 1 and "caller 2 on the stack is in port__example__pixel.obj" in got[0], got
        assert run.names_missing_text(dict(stop, kind="time limit"), rows) == []
        assert run.names_missing_text(dict(stop, stack=[]), rows) == []
        assert run.image_names_missing(os.path.join(stage.dir, "nowhere", "image-msvcrt.exe"), "msvcrt") == []
    finally:
        stage.close()
    return "5 runs: 2 crashes tied to the names, 1 crash and 1 time limit not, 1 image with no list"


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
        # four words point into the image: one into its data, three into
        # its code, and one of those follows a call
        assert stop["stack words"] == 4 and stop["not after a call"] == 3 and len(stop["stack"]) == 1, stop
        assert "g_example" not in json.dumps(stop["stack"]), "a word that points into the image's data was listed"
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
    # (an answer's own guard must not take the stop for a fault)
    assert not issubclass(run.Stopped, Exception)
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
    under different numbers; a run's stop line at the time limit, its own
    end and a signal's."""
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
    # the time limit's own end, and one a signal ended after the runtime's
    # lines (once in 13 runs)
    limit = windows["summary"]["stop"]
    assert run.stop_text(limit) == ["stopped: still going at the time limit of 2 s (the program ended itself, "
                                    "exit status 5)"], run.stop_text(limit)
    assert run.stop_text(dict(limit, status=-9)) == [
        "stopped: still going at the time limit of 2 s (the runtime said so, then the process was ended by signal 9, "
        "not by its own exit)"], run.stop_text(dict(limit, status=-9))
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


def fault_file(path, threads, signal_code, address, ranges, files, call_page=0xf7f00000):
    """A made-up record of a fault as a 32-bit host writes it: THREADS as
    (instruction, stack pointer) or (instruction, stack pointer, {register:
    value}), each with a thread id of its own (the first thread's the
    highest: the newest thread faults), RANGES as (start, end, flags,
    bytes kept), FILES as (start, end, offset, name)."""
    def note(kind, desc):
        return struct.pack("<III", 5, len(desc), kind) + b"CORE\0\0\0\0" + desc + b"\0" * (-len(desc) % 4)
    notes = b""
    for n, t in enumerate(threads):
        ip, sp = t[0], t[1]
        named = dict(cs=0x23, ss=0x2b, ds=0x2b, es=0x2b, fs=0x3b + 8 * n, gs=0x63)
        named.update(t[2] if len(t) > 2 else {})
        regs = [named.get(name, 0) for name in run.FAULT_REGS_32]
        regs[12], regs[15] = ip, sp
        thread_id = 5000 + (len(threads) if n == 0 else n)
        notes += note(1, struct.pack("<iiiHH", 11, 0, 0, 11, 0) + b"\0" * 8 + struct.pack("<i", thread_id) +
                      b"\0" * 44 + struct.pack("<17I", *regs) + b"\0" * 4)
        if n == 0:
            notes += note(0x53494749, struct.pack("<iiiI", 11, 0, signal_code, address) + b"\0" * 112)
            notes += note(6, struct.pack("<4I", 33, call_page, 0, 0))
            names = b"".join(name.encode() + b"\0" for _, _, _, name in files)
            notes += note(0x46494c45, struct.pack("<II", len(files), 4096) + b"".join(
                struct.pack("<III", start, end, offset // 4096) for start, end, offset, _ in files) + names)
    count = 1 + len(ranges)
    at = 52 + 32 * count
    table = struct.pack("<8I", 4, at, 0, 0, len(notes), 0, 0, 4)
    body_at = at + len(notes)
    body = b""
    for start, end, flags, kept in ranges:
        table += struct.pack("<8I", 1, body_at + len(body), start, 0, kept, end - start, flags, 4096)
        body += b"\0" * kept
    head = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 4, 3, 1, 0, 52, 0, 0, 52, 32, count,
                                                              0, 0, 0)
    with open(path, "wb") as f:
        f.write(head + table + notes + body)


def host_library(path, functions, base=0x1000, code_at=0x400):
    """A made-up 32-bit host library with no code in it: one loaded part
    (the file from CODE_AT on, at address BASE) and a table of the names
    it gives other files, FUNCTIONS as (name, address, bytes)."""
    text = b"\0" + b"".join(name.encode() + b"\0" for name, _, _ in functions)
    table, at = b"\0" * 16, 1
    for name, address, size in functions:
        table += struct.pack("<IIIBBH", at, address, size, 0x12, 0, 1)
        at += len(name) + 1
    parts_at, sections_at = 52, 52 + 32
    table_at = sections_at + 3 * 40
    text_at = table_at + len(table)
    assert text_at + len(text) <= code_at
    head = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 3, 3, 1, 0, parts_at, sections_at, 0,
                                                              52, 32, 1, 40, 3, 0)
    part = struct.pack("<8I", 1, code_at, base, base, 0x2000, 0x2000, 5, 0x1000)
    sections = b"\0" * 40 + struct.pack("<10I", 0, 11, 2, 0, table_at, len(table), 2, 1, 4, 16) + \
        struct.pack("<10I", 0, 3, 2, 0, text_at, len(text), 0, 0, 1, 0)
    body = head + part + sections + table + text
    with open(path, "wb") as f:
        f.write(body + b"\0" * (code_at + 0x2000 - len(body)))


class FaultMap:
    """A stand-in for the image's map: a place is its address."""

    def __init__(self):
        self.learnt = []

    def learn(self, addresses):
        self.learnt += list(addresses)

    def where(self, address):
        return {"text": "function_at_0x%x" % (address & ~0xfff)}


@check
def fault_record():
    """--fault-record: the host's record of a fault that ends the process
    by a signal is read as counts and places and holds none of the
    process's memory: where the faulting thread's instruction, the address
    at fault and the stack pointer lie (a place of the image, a mapped file
    by its own name, memory no file backs, no mapped range), a file of the
    data or of the run's folders never named; a record with some of the
    process's memory in it deleted unread; the record let on only for a
    process whose folder is inside the run's; and the stop's wording.
    A place in a host library is named by the library's own
    table of names (a made-up library file here), the faulting thread's
    place among the threads by their ids, its segment registers beside
    the other threads' (one that no other thread has is said), and where
    each general register points, a register that is no address and no
    small number not kept."""
    d = scratch()
    child = None
    try:
        image = os.path.join(d, "image.exe")
        with open(image, "wb") as f:
            head = bytearray(0x400)
            head[:2] = b"MZ"
            struct.pack_into("<I", head, 0x3c, 0x80)
            head[0x80:0x84] = b"PE\0\0"
            struct.pack_into("<I", head, 0x80 + 24 + 56, 0x300000)      # the image's extent once loaded
            f.write(bytes(head))
        data = os.path.join(d, "data")
        os.makedirs(os.path.join(data, "maps"))
        level = os.path.join(data, "maps", "example_level.map")
        library = "/usr/lib/made-up/libhostdraw.so.1"
        ranges = [(0x400000, 0x401000, 4, 0), (0x401000, 0x700000, 5, 0),           # the image
                  (0x20000000, 0x20010000, 7, 0),                                   # code made at run time
                  (0x30000000, 0x30100000, 4, 0),                                   # a data file, mapped
                  (0x7f000000, 0x7f100000, 6, 0),                                   # a thread's stack
                  (0xf0000000, 0xf0200000, 5, 0),                                   # a host library
                  (0xf7efc000, 0xf7f00000, 4, 0x4000), (0xf7f00000, 0xf7f02000, 5, 0x2000)]  # the host's own pages
        files = [(0x400000, 0x401000, 0, image), (0x401000, 0x700000, 0x1000, image),
                 (0x30000000, 0x30100000, 0, level), (0xf0000000, 0xf0200000, 0, library)]
        core = os.path.join(d, "core")
        # 1. a fault in a host library's code on a thread whose stack ran out
        fault_file(core, [(0xf0012345, 0x7effffe0), (0x402000, 0x7f080000), (0x20000100, 0x7f090000),
                          (0xf0000010, 0x7f0a0000)], 1, 0x7effffdc, ranges, files)
        record = run.read_fault_file(core)
        assert record["signal"] == 11 and record["code"] == 1 and record["address"] == 0x7effffdc and \
            len(record["threads"]) == 4 and len(record["ranges"]) == 8 and len(record["files"]) == 4 and \
            record["memory kept"] == 0 and record["host pages kept"] == 0x6000, record
        places = FaultMap()
        got = run.fault_words(record, image, places, None, (data,))
        text = "\n".join(got["lines"])
        assert "4 threads, 8 mapped ranges, 3 mapped files; none of the process's memory in it, 24576 bytes of the " \
            "host's own pages): signal 11 (a bad memory access), code 1" in text, text
        assert "the faulting thread's instruction 0xf0012345: in the file libhostdraw.so.1, 0x12345 above where its " \
            "first mapped range begins" in text, text
        assert "the address at fault 0x7effffdc: in no mapped range (0x4eefffdc above the end of the range under " \
            "it, 0x24 under the start of the range above it)" in text, text
        assert "its stack pointer 0x7effffe0: in no mapped range" in text, text
        assert "the other 3 threads' instructions: 1 in memory no file backs, 1 in the file libhostdraw.so.1, " \
            "1 in the image" in text, text
        assert "made-up/" not in text and "example_level" not in text and d not in text, text
        assert "the faulting thread is number 4 of the process's 4 threads by the host's thread ids" in text and \
            "its segment registers: cs 0x23, ss 0x2b, ds 0x2b, es 0x2b, fs 0x3b, gs 0x63" in text and \
            "the other 3 threads' gs: 0x63 in 3" in text and "the other 3 threads' fs: 0x43 in 1, 0x4b in 1, 0x53 " \
            "in 1" in text and "the faulting thread's" not in text.split("its segment registers")[1], text
        assert got["thread"] == [4, 4] and got["segments"]["gs"] == "0x63" and "odd segments" not in got
        # 1b. the same fault on a thread whose gs register holds no selector,
        # in a function of a host library that has a table of names; its
        # registers point into the library, the image, a stack and nowhere
        made = os.path.join(d, "libmadeup.so.3")
        host_library(made, (("made_up_first", 0x1100, 0x40), ("made_up_key_read", 0x1200, 0x30),
                            ("made_up_last", 0x1300, 0)))
        files_b = files[:3] + [(0xf0000000, 0xf0001000, 0, made), (0xf0001000, 0xf0003000, 0x1000, made)]
        fault_file(core, [(0xf000061a, 0x7f0ff000, dict(gs=0, eax=0x10, ebx=0xf0001000, esi=0x523456,
                                                         edi=0x7f0ff040, ebp=0x41424344, ecx=0xf0000650)),
                          (0x402000, 0x7f080000), (0x20000100, 0x7f090000)], 128, 0, ranges, files_b)
        got = run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,))
        text = "\n".join(got["lines"])
        assert "the faulting thread's instruction 0xf000061a: in the file libmadeup.so.3, 0x61a above where its " \
            "first mapped range begins: made_up_key_read+0x1a by the names it gives other files" in text, text
        assert "its segment registers: cs 0x23, ss 0x2b, ds 0x2b, es 0x2b, fs 0x3b, gs 0x0" in text and \
            "the other 2 threads' gs: 0x63 in 2" in text and "the faulting thread's gs is 0x0 where every other " \
            "thread's is 0x63 (no selector at all: any read through it is a protection fault)" in text, text
        assert got["odd segments"] and got["thread"] == [3, 3], got
        general = [line for line in got["lines"] if line.startswith("its general registers")][0]
        assert "eax 0x10;" in general and "ebx 0xf0001000 (in the file libmadeup.so.3, 0x1000 above where its " \
            "first mapped range begins: made_up_last+0x900 by" in general and \
            "ecx 0xf0000650 (in the file libmadeup.so.3, 0x650 above where its first mapped range begins: 0x20 past " \
            "the end of made_up_key_read, the nearest function under it" in general and \
            "esi 0x523456 (in the image, function_at_0x523000)" in general and \
            "edi 0x7f0ff040 (in memory no file backs" in general and \
            "ebp no address of the process (not kept)" in general and "41424344" not in text, general
        # whose thread it was: with the threads' names and
        # blocked signals as read while the process ran, a faulting thread
        # that blocks Wine's own signal is one a host library made, and
        # its fault with the segment registers gone is a second fault; a
        # thread that leaves that signal open is one Wine made
        assert "the host's name of that thread" not in text and "second fault" not in text and \
            "thread name" not in got, text
        blocks = 0xffffffff3ffbfaff     # every signal but 9, 11, 19, 31 and 32, as the driver's threads do
        seen = {5003: ("pool-0", blocks), 5001: ("image.exe", 0), 5002: ("pool-1", blocks)}
        got = run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,), seen)
        text = "\n".join(got["lines"])
        assert "the host's name of that thread: pool-0; it blocks the signal Wine stops its own threads with: a " \
            "thread a host library made for itself, as 2 of the 3 threads are" in text and \
            "so this is the record of a second fault: a first fault came on a thread Wine did not make" in text and \
            got["thread name"] == "pool-0" and got["thread host-made"] is True and got["second fault"] is True, text
        seen[5003] = ("image.exe", 0)
        got = run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,), seen)
        text = "\n".join(got["lines"])
        assert "the host's name of that thread: image.exe; it leaves Wine's own signals open, as a thread Wine " \
            "made does" in text and "second fault" not in text and got["thread host-made"] is False, text
        got = run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,), {7: ("other", 0)})
        assert "the host's name of that thread" not in "\n".join(got["lines"])
        names = run.HostNames()
        assert names.name(made, 0x500) == "made_up_first+0x0 by the names it gives other files" and \
            names.name(made, 0x4ff) is None and names.name(made, 0x10) is None and \
            names.name(image, 0x500) is None and names.name(os.path.join(d, "none"), 0) is None
        # a library under a hidden folder is neither named nor read
        hidden = os.path.join(data, "libmadeup.so.3")
        shutil.copy(made, hidden)
        fault_file(core, [(0xf000061a, 0x7f0ff000)], 1, 8, ranges, files[:3] + [(0xf0000000, 0xf0003000, 0, hidden)])
        text = "\n".join(run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,))["lines"])
        assert "made_up" not in text and "libmadeup" not in text, text
        os.remove(hidden)
        # 2. a fault in the image's own code, reading a mapped data file: the
        # place by the map, the file not named
        fault_file(core, [(0x523456, 0x7f0ff000)], 2, 0x30000040, ranges, files)
        got = run.fault_words(run.read_fault_file(core), image, places, None, (data,))
        text = "\n".join(got["lines"])
        assert "the faulting thread's instruction 0x523456: in the image, function_at_0x523000" in text and \
            places.learnt == [0x523456], (text, places.learnt)
        assert "the address at fault 0x30000040: in a file of the run's own folders or the user's data (not named)" \
            ", 0x40 above" in text and "example_level" not in text, text
        assert "its stack pointer 0x7f0ff000: in memory no file backs (a range of 0x100000 bytes, rw-, 0xff000 into " \
            "it)" in text and "other" not in text, text
        # an image Wine copied into memory at another base: no file names it
        fault_file(core, [(0x10123456, 0x7f0ff000)], 1, 0, [(0x10000000, 0x10300000, 7, 0)] + ranges[2:], files[2:])
        got = run.fault_words(run.read_fault_file(core), image, FaultMap(), 0x10000000, (data,))
        assert "0x10123456: in the image, function_at_0x523000" in "\n".join(got["lines"]) and \
            "the address at fault 0x0: in no mapped range (0x10000000 under the start of the range above it)" in \
            "\n".join(got["lines"]), got["lines"]
        # a signal a process sent has no address at fault
        fault_file(core, [(0x402000, 0x7f0ff000)], 0, 0x3e8, ranges, files)
        got = run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,))
        assert "the signal was sent by a process" in "\n".join(got["lines"]) and "address at fault" not in \
            "\n".join(got["lines"]), got["lines"]
        # not a record: a text file, and a program that is no record
        with open(os.path.join(d, "core.txt"), "w") as f:
            f.write("not a record\n")
        assert run.read_fault_file(os.path.join(d, "core.txt")) is None and run.read_fault_file(image) is None
        # 3. the record in a run's folder: read, then deleted; one with some
        # of the process's memory in it deleted unread
        run_dir = os.path.join(d, "run")
        work = os.path.join(run_dir, "work")
        os.makedirs(work)
        fr = run.FaultRecord(run_dir)
        fr.folder = work
        fault_file(os.path.join(work, "core"), [(0xf0012345, 0x7f0ff000)], 1, 8, ranges, files)
        got = fr.read(image, FaultMap(), None, (data,))
        assert got and got["threads"] == 1 and got["address"] == "0x8" and os.listdir(work) == [], \
            (got, os.listdir(work))
        fault_file(os.path.join(work, "core.77"), [(0xf0012345, 0x7f0ff000)], 1, 8,
                   ranges[:2] + [(0x20000000, 0x20010000, 7, 0x3000)] + ranges[3:], files)
        fr.problem = None
        got = fr.read(image, FaultMap(), None, (data,))
        assert got is None and os.listdir(work) == [] and "12288 bytes of the process's memory: deleted unread" in \
            fr.problem, (got, fr.problem)
        # 4. a real process of the host's: the record let on only when its
        # folder is inside the run's
        fr = run.FaultRecord(run_dir)
        host_note = "the host writes no record into a process's folder here"
        if fr.problem is None:
            outside = subprocess.Popen(["sleep", "30"], cwd=d)
            child = outside
            time.sleep(0.2)
            fr.poll(outside.pid, time.time())
            assert fr.pid is None and "outside the run's folder" in fr.problem, fr.problem
            outside.kill()
            outside.wait()
            assert not [n for n in os.listdir(d) if n.startswith("core") and n not in ("core", "core.txt")]
            fr = run.FaultRecord(run_dir)
            child = subprocess.Popen(["sleep", "30"], cwd=work)
            time.sleep(0.2)
            fr.poll(child.pid, time.time())
            if fr.problem is None:
                assert fr.where() == {"on": True, "problem": None} and fr.folder == os.path.realpath(work)
                with open("/proc/%d/coredump_filter" % child.pid) as f:
                    assert int(f.read().strip(), 16) == 0
                child.send_signal(signal.SIGSEGV)
                assert child.wait() == -signal.SIGSEGV
                got = fr.read(image, FaultMap(), None, (data,))
                assert got and got["signal"] == 11 and got["threads"] == 1 and got["memory kept"] == 0 and \
                    os.listdir(work) == [], (got, os.listdir(work))
                # its thread's name and blocked signals were read while it ran
                assert fr.names.get(child.pid) == ("sleep", 0) and got.get("thread name") == "sleep" and \
                    got.get("thread host-made") is False, (fr.names, got.get("thread name"))
                assert "none of the process's memory in it" in got["lines"][0] and \
                    "the signal was sent by a process" in got["lines"][1], got["lines"]
                host_note = "a real process's record read (%d mapped ranges, %d bytes of the host's own pages) " \
                    "and deleted" % (got["ranges"], got["host pages kept"])
            else:
                host_note = "no real record here (%s)" % fr.problem
                child.kill()
                child.wait()
            child = None
        # 5. the stop's wording, and the option
        stop = run.find_stop(-11, "", "port windows: the game's main begins\n", FaultMap(), 100.0)
        assert stop["kind"] == "exit" and stop["by signal"] == 11, stop
        lines = run.stop_text(stop)
        assert "the host ended the program by signal 11 (a bad memory access), exit status -11; no crash line came " \
            "from the start-up" in lines[0] and lines[1] == \
            "  no record of the fault from the host: --fault-record was not given", lines
        lines = run.stop_text(dict(stop, **{"fault record": {"on": True, "problem": None}}))
        assert lines[1] == "  no record of the fault from the host: the host wrote none into the process's folder"
        fault_file(core, [(0xf0012345, 0x7effffe0)], 1, 0x7effffdc, ranges, files)
        rec = run.fault_words(run.read_fault_file(core), image, FaultMap(), None, (data,))
        stop = run.find_stop(-11, "", "", FaultMap(), 100.0, None, None, rec)
        lines = run.stop_text(stop)
        assert len(lines) == 8 and lines[1].startswith("  the host's record of the fault (1 threads") and \
            lines[3].startswith("  the faulting thread's instruction 0xf0012345") and \
            lines[5].startswith("  the faulting thread is number 1 of the process's 1 threads") and \
            lines[6].startswith("  its segment registers: cs 0x23") and \
            lines[7].startswith("  its general registers, by where each points: eax 0x0;"), lines
        assert "by signal" not in run.find_stop(3, "", "", FaultMap(), 100.0), "an exit status of the program's own"
        stage = Stage()
        try:
            status, o, err = capture(stage.argv("--dry-run", "--no-data", "--fault-record"), stage.env())
            assert status == 0 and '"fault_record": true' in o and "fault record: on" in o, err + o
            status, o, err = capture(stage.argv("--dry-run", "--no-data"), stage.env())
            assert status == 0 and '"fault_record": false' in o and "fault record: on" not in o, err + o
        finally:
            stage.close()
        return "6 made-up records, one in a made-up host library with a table of names; %s" % host_note
    finally:
        if child is not None and child.poll() is None:
            child.kill()
            child.wait()
        shutil.rmtree(d, ignore_errors=True)


class LobbyLists:
    """The lobby's lists, the squad settings, the game options and a
    setting's values as games.py steers them: a made-up game that moves by
    the taps it is sent, with games.Lobby's reading of it."""

    VALUES = {0: [0, 1, 5, 10, 15, 25, 50], 0xa: [0, 300, 480, 900]}

    def __init__(self, games, kind=2, points=25, limit=480):
        self.g, self.kind, self.now = games, kind, {kind: points, 0xa: limit}
        self.stack, self.row, self.setting = [games.SCREEN_LOBBY], 1, None
        self.rows = [7, kind, 0xa, 9]
        self.starts = 0

    def values(self):
        return self.VALUES[0xa if self.setting == 0xa else 0]

    def read(self, copy):
        top = self.stack[-1]
        return {"top": top, "row": self.row, "variant": (self.kind, self.now[self.kind], self.now[0xa]),
                "rows": self.rows if top == self.g.SCREEN_OPTIONS else [],
                "setting": self.setting if top == self.g.SCREEN_VALUES else None,
                "values": self.values() if top == self.g.SCREEN_VALUES else []}

    def tap(self, button):
        g, top = self.g, self.stack[-1]
        if button in ("dpad-down", "dpad-up"):
            self.row += 1 if button == "dpad-down" else -1
        elif button in ("dpad-right", "dpad-left"):
            self.row = 2 if button == "dpad-right" else 1
        elif button == "b-button":
            self.stack.pop()
            assert self.stack, "the lobby was left"
            self.row = {g.SCREEN_LOBBY: 2, g.SCREEN_SQUAD: g.SQUAD_OPTIONS_ROW, g.SCREEN_OPTIONS: 1}[self.stack[-1]]
        elif top == g.SCREEN_LOBBY:
            assert self.row == 2, "the game was started by the options' step"
            self.stack.append(g.SCREEN_SQUAD)
            self.row = 1
        elif top == g.SCREEN_SQUAD:
            assert self.row == g.SQUAD_OPTIONS_ROW, "another entry of the squad settings opened"
            self.stack.append(g.SCREEN_OPTIONS)
            self.row = 1
        elif top == g.SCREEN_OPTIONS:
            self.setting = self.rows[self.row - 1]
            assert self.setting in self.now, "another setting opened"
            self.stack.append(g.SCREEN_VALUES)
            self.row = 1
        else:
            self.now[self.setting] = self.values()[self.row - 1]
            self.stack.pop()
            self.row = self.rows.index(self.setting) + 1


def load_script(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@check
def games_options():
    """games.py: the score to win and the time limit set through the lobby's
    lists, begun from a lobby that is shown with another screen under it."""
    g = load_script("winplay_games_test", os.path.join(HERE, "games.py"))
    assert g.nearest([0, 1, 5, 25], 5) == 2 and g.nearest([0, 300, 480], 360) == 1
    assert g.nearest([0, 5], 0) == 0 and g.nearest([1, 5], 0) is None and g.nearest([0], 5) is None
    made = []

    class Copy:
        windows = ("image", "map")

    class Base:
        def __init__(self, copy, plan):
            self.copy, self.steps, self.index, self.wait_until = copy, plan, 0, 0
            self.shown, self.since, self.stopped, self.notes, self.passed = None, None, None, [], []

        def step(self, t, screens, history):
            self.passed.append(self.index)

        def note(self, t, text):
            self.notes.append(text)

        def tap(self, t, button, why):
            made.append(button)
            self.game.tap(button)

        def halt(self):
            self.stopped, self.index = self.index + 1, len(self.steps)

    class Menus:
        Planner, LOBBY_SCREEN, SETTLE, MOVE_WAIT = Base, "lobby", 1.0, 2.0

    for wanted, screens in (((5, 0), ("lobby",)), ((0, 300), ("under", "lobby")), ((7, 0), ("under", "lobby"))):
        del made[:]
        game = LobbyLists(g)
        planner = g.with_options(Menus, None, {"image": game})(Copy(), [("options",) + wanted, ("next",)])
        planner.game = game
        t = 0.0
        while planner.index == 0 and t < 400:
            planner.step(t, screens if len(game.stack) == 1 else ("another",), [])
            t += 0.5
        want = {(5, 0): (5, 0), (0, 300): (0, 300), (7, 0): (5, 0)}[wanted]
        assert (game.now[2], game.now[0xa]) == want, (wanted, game.now, planner.notes)
        assert planner.index == 1 and game.stack == [g.SCREEN_LOBBY] and game.row == 1, (game.stack, game.row, t)
        planner.step(t + 5, screens, [])
        assert planner.passed == [1], "the steps of menu_run.py's own do not go on"
    menu = LobbyLists(g)
    menu.main_menu = lambda copy: menu.item
    planner = g.with_options(Menus, None, {"image": menu})(Copy(), [("menu", 2), ("next",)])
    for menu.item, passes, focus in ((None, 0, 0), (2, 1, 2), (3, 2, 2)):
        planner.focus = 0 if menu.item is None else planner.focus
        planner.step(1.0, ("menu",), [])
        assert (len(planner.passed), planner.focus) == (passes, focus), "the main menu's focus is read once, and first"
    stuck = LobbyLists(g)
    stuck.tap = lambda button: None
    planner = g.with_options(Menus, None, {"image": stuck})(Copy(), [("options", 5, 0), ("next",)])
    planner.game, t = stuck, 0.0
    while planner.stopped is None and t < 400:
        planner.step(t, ("lobby",), [])
        t += 0.5
    assert planner.stopped == 1 and g.OPTION_SECONDS < t < g.OPTION_SECONDS + 10, (planner.stopped, t)
    return "three lobbies set, one that takes no press given up after %d s" % g.OPTION_SECONDS


@check
def games_account():
    """games.py: the plans for each kind of end, and what it makes of a run."""
    g = load_script("winplay_games_test", os.path.join(HERE, "games.py"))

    class Menus:
        TO_MAIN_MENU, TO_SYSTEM_LINK = [("title",)], [("title",), ("link",)]
        LOBBY_SCREEN, RESULTS_SCREEN, SIGN_IN_SCREEN = "lobby", "results", "sign-in"
        SESSION_MARK, SESSION_PRE_GAME, SESSION_POST_GAME, RESULTS_SECONDS = "=state %d", 1, 4, 20

    made = g.plans(Menus, ["pause", "score", "time"], 5, 300)
    split, host, guest = (made["winplay-" + n] for n in ("split", "host", "guest"))
    assert [s for s in split if s[0] == "options"] == [("options", 5, 0), ("options", 0, 300)], split
    assert [s[0] for s in split].count("results") == 3 and [s[0] for s in split].count("end-game") == 1
    assert not [s for s in split if s[0] == "after"], "one program waits for no other"
    assert [s for s in host if s == ("after", "*", "=state 1", 10)] and len(guest) == len([
        s for s in guest if s[0] != "options"]), "only the copy that leads sets the options"
    assert g.games_seen([(1, 1), (5, 3), (9, 4), (12, 1), (20, 3), (30, 4)]) == [[5, 9, 12], [20, 30, None]]

    class Plan:
        stopped, index, steps = None, 4, [0] * 4

    class Copy:
        name, windows, status, fighter, planner = "split", ("i", "m"), 5, None, Plan
        lines, state_log = [], [(1, 1), (5, 3), (9, 4), (12, 1), (20, 3), (30, 4), (33, 1)]
    lines, whole = g.verdict(["pause", "pause"], [Copy])
    assert whole and "results at 9 s, the lobby again at 12 s" in lines[1], lines
    lines, whole = g.verdict(["pause", "pause", "pause"], [Copy])
    assert not whole and "NOT BEGUN" in lines[3], lines
    Copy.lines = [(40, "port windows: crash: exception 0xc0000005")]
    lines, whole = g.verdict(["pause", "pause"], [Copy])
    assert not whole and "crash" in lines[-1], lines
    Copy.lines, Copy.state_log = [], [(5, 3), (9, 4)]
    assert not g.verdict(["pause"], [Copy])[1], "a game whose lobby never came back counts as whole"
    return "three ends, two programs or one; four accounts"


@check
def driven_pieces():
    """driven.py: port/play's driver has what the bridge uses of it, its
    script is cut as port/play's own runs cut it, the presses for the
    screens of an online image reach the copy of the driver that plays, and
    the view holds the newest reading only."""
    d = load_script("winplay_driven_test", os.path.join(HERE, "driven.py"))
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
            d.with_presses(driver)
            driver.begin(view)
            made = driver.BESIDE[0].get()
            table = type(made).menus.__globals__["MENUS"]
            assert set(d.ONLINE_MENUS) <= set(table) and table is not driver.MENUS, "the press is not in the playing copy"
            assert driver.WATCHES.count("g_tag_instances") == 1, "arms.py cannot find a weapon's definition"
            driver.end(view)
        for i in range(50):
            view.take(None, i / 10.0, 7, ["a line"] if i == 49 else [])
        assert view.reads == {"a": 4.9, "b": None} and view.scripts == (147, []) and view.pid == 7, view.reads
        assert view.errors == ["a line"] and view.number == 50 and len(view.sampler.samples) == 2, view.number
    return "%d watches, %d lines held" % (len(driver.WATCHES), len(lines))


class ShoreWorld:
    """A made-up shore for flight.py: a unit on foot, vehicles beside it (one driven, one that rolls, one that
    cannot fly, one free farther off), and in the air a vehicle that goes where the view points, climbs a little by
    itself, more so when it is slow, and stops at the ground, at the landing's floor and at the rock behind it."""
    TO = (19.6, 149.4, 23.1)

    def __init__(self, flight, climb=0.01, start=(172.0, -38.0, 13.0)):
        self.flight, self.climb, self.at, self.view_at = flight, climb, list(start), [90.0, 0.0]
        self.flyer, self.head = [162.0, 7.0, 13.0], 1.0
        self.tick, self.seated, self.stick, self.turn, self.presses, self.lines, self.over = 0, False, 0.0, (0.0, 0.0), [], [], set()

        class Own:
            """What flight.add() finds of the driver, and what it calls."""
            goals, o = property(lambda d: self.later.LEVELS[81]["goals"]), {"fight_range": 9.0, "fight_near": 4.0}

            def rides(d, every=False):
                return {}

            def by_road(d, pos):
                return False

            def unwanted(d, tick, reads, pos):
                self.lines.append("unwanted")
                return True

            def later_walk(d, seconds, tick, reads, pos, fw, goal):
                self.lines.append("walk %s" % (goal,))

            def later_ground(d, tick, reads, pos):
                pass

            def fight(d, seconds, tick, pos, fw, stand=False):
                self.lines.append("fight")
                return math.dist(d.s["actors"][0][3], pos) <= d.o["fight_near"]

            def shield(d, seconds, tick, pos, fw):
                return True

            def hidden(d, a, far, tick):
                return True

            def restored(d, seconds, tick, pos):
                return bool(d.s.get("restored"))

            def look_at(d, place, pos, fw, tick, most=12.0):
                return False

            def vehicles(d, reads, every=False):
                got = [(1, 0, (171.0, -36.0, 13.0), 1.0, 0.0, 1, 0.0), (2, 0, (170.0, -39.0, 13.0), 1.0, 0.4, 0, 0.0),
                       (3, 5, (173.0, -37.0, 13.0), 1.0, 0.0, 0, 0.0),
                       (4, 0, tuple(self.flyer), 1.0, 0.0, int(self.seated), self.head)]
                return [v for v in got if v[1] in d.rides(every) and (every or not v[5])]

            def later_go(d, seconds, tick, reads, pos, fw, key, to):
                self.step(to["point"], 0.066 * 4, to["near"])

            def push(d, pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
                self.step(target, 0.066 * ticks, 0.05)

            def later_hunt(d, seconds, tick, reads, pos, fw, reach=60.0):
                return False

            def look_to(d, place, pos, fw, tick, most=5.0):
                return False

            def passed(d, seconds, tick, pos, note):
                self.lines.append("passed: " + note)
                d.s["goal"] += 1

            def send(d, lines):
                self.dropped = "+0 drop" in lines
                self.presses += [self.tick] if any("press x-button" in l for l in lines) else []

            def send_timed(d, lines, pace, f):
                for _, line in lines:
                    if line.startswith("stick left") and line != "stick left 0 0":
                        self.stick = float(line.split()[3])
                    elif line.startswith("stick right") and line != "stick right 0 0":
                        self.turn = tuple(float(v) for v in line.split()[2:])

            def box_of(d, reads, n):
                return {80: ((74.0, 164.0), (23.5, 55.0), (-8.0, 69.0)), 67: ((-150.0, 144.0), (0.0, 392.0), (-15.0, 69.0)),
                        64: ((15.8, 32.0), (127.0, 163.0), (21.4, 42.0))}[n]

            def inside_of(d, pos, b):
                return all(low <= x <= high for x, (low, high) in zip(pos, b))

            def log(d, text):
                self.lines.append(text)
            flat = staticmethod(lambda a, b: math.hypot(a[0] - b[0], a[1] - b[1]))
            where = staticmethod(lambda p: "(%.1f %.1f %.1f)" % tuple(p))
            running_pace = staticmethod(lambda: 30.0)
            look_held = (0.0, 0.0)
            look = type("L", (), {"push": staticmethod(lambda ex, ey, least, held: ((ex, ey), least)),
                                  "stick": staticmethod(lambda x, y: (x, y))})
            later_stop = reset_walk = fight_end = lambda d, *a: None

            @staticmethod
            def along(way, i, pos, ahead):
                a, b = way[max(0, i - 1)], way[i]
                long = math.dist(a, b) or 1.0
                t = max(0.0, min(long, sum((p - q) * (e - q) for p, q, e in zip(pos, a, b)) / long)) + ahead
                t = min(t, long) / long
                return tuple(q + t * (e - q) for q, e in zip(a, b))
        steps = (("wait", ("ticks", 1)),)
        self.later = type("later", (), {"LEVELS": {81: {"goals": (12058, 12045, 12080, 12067, 12068, 12043, 12064, "over15"),
                                                        "waits": {"over15": steps, "last15": (
                                                            ("stand", (-26.0, 197.0, 25.5), ("global", 20)),)}}}, "ALL_GOALS": ()})
        self.driver = type("Driver", (Own,), {})
        self.added = flight.add(self.driver, self.later)
        self.d = self.driver()
        self.d.now, self.d.s = 0.0, {"later": 81, "play": 0.0, "goal": 2, "fw_seen": (0.0, 1.0, 0.0)}

    def step(self, to, far, near):
        d = math.hypot(to[0] - self.at[0], to[1] - self.at[1])
        k = min(1.0, max(0.0, d - near) / d, far / d) if d > 1e-6 else 0.0
        for i in (0, 1):
            self.at[i] += k * (to[i] - self.at[i])

    def one(self):
        """Four ticks of it."""
        d, pressed = self.d, len(self.presses)
        self.tick += 4
        d.now = self.tick / 30.0
        yaw, pitch = (math.radians(v) for v in self.view_at)
        d.s["view"] = tuple(self.view_at)
        d.s["seat"] = {"seat": 0, "handle": 4} if self.seated else None
        pos = tuple(self.flyer if self.seated else self.at)
        self.stick, self.turn = 0.0, (0.0, 0.0)
        if self.seated:
            d.unwanted(self.tick, {}, pos)
            self.view_at[0] += max(-14.0, min(14.0, -self.turn[0]))
            self.view_at[1] += max(-8.0, min(8.0, self.turn[1]))
            old = list(self.flyer)
            for i, v in enumerate((math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))):
                self.flyer[i] += 4 * 0.42 * self.stick * v
            self.flyer[2] += 4 * self.climb * (2.0 - abs(self.stick))
            x, y, z = self.flyer
            floor = 23.4 if 15.0 <= x <= 22.0 and 147.0 <= y <= 155.0 else 12.6 if y < 20.0 else -1.0
            if y > 155.0 or 15.0 <= x <= 22.0 and 147.0 <= y and old[2] < 23.0 or z > 60.0:
                self.flyer = old
            self.flyer[2] = max(self.flyer[2], floor)
        else:
            d.later_walk(d.now, self.tick, {}, pos, (0.0, 1.0, 0.0), d.goals[d.s["goal"]])
        if len(self.presses) > pressed:
            if self.seated:
                self.seated, self.at = False, [self.flyer[0], self.flyer[1], self.flyer[2] - 0.3]
            else:
                mark, around = self.flight.spots(self.flyer, self.head)
                self.seated = min(math.dist(self.at[:2], p) for p in around) < 0.4

    def run(self, most):
        while self.tick < most and self.d.goals[self.d.s["goal"]] == self.flight.GOAL:
            self.one()
        return self.d.goals[self.d.s["goal"]]


@check
def driven_flight():
    """flight.py: its goal takes the place of the volumes that nobody can walk
    to, once and only in a driver that has them; the unit passes over the
    vehicles it cannot take, gets into the free one, flies it over both
    volumes and gets out on the landing. A vehicle that climbs is held on its
    way by what it has been off it."""
    flight = load_script("winplay_flight_test", os.path.join(HERE, "flight.py"))
    world = ShoreWorld(flight)
    level = world.later.LEVELS[81]
    assert world.added and level["goals"] == (12058, 12045, "air15", 12064, "over15") and "air15" in level["waits"], level
    assert world.later.ALL_GOALS == level["goals"] and not flight.add(world.driver, world.later), "added twice"
    down, fight = level["waits"]["last15"]
    assert down[1][0] == "below" and fight[-1] == ("global", 20), (down, fight)
    assert not flight.add(world.driver, type("m", (), {})) and not flight.add(world.driver, type("m", (), {"LEVELS": {81: {
        "goals": (12045, "fly15", 12064), "waits": {}}}})), "added to a driver that has no such stretch"
    assert world.run(9000) == 12064, (world.tick, world.at, world.flyer, world.lines[-6:])
    text = "\n".join(world.lines)
    assert "in volume 80" in text and "in volume 67" in text and "on the landing in volume 64" in text, text[-900:]
    assert math.dist(world.at, world.TO) < 3.0 and len(world.presses) == 2, (world.at, world.presses)
    assert "unwanted" not in world.lines and "that nobody sits in, at (162.0 7.0 13.0)" in text, text[:900]
    took = world.tick
    # one that climbs by itself all the way, and the same with the height never made good
    held, loose = ShoreWorld(flight, 0.06), ShoreWorld(load_script("winplay_flight_loose", os.path.join(HERE, "flight.py")), 0.06)
    loose.flight.SAG = 0.0
    high = []
    for w in (held, loose):
        off = []
        while w.tick < 9000 and w.d.goals[w.d.s["goal"]] == flight.GOAL:
            w.one()
            if w.seated and w.d.s.get("air") and 1 < w.d.s["air"]["i"] < len(flight.WAY) - 2:
                off.append(w.flyer[2] - w.d.along(flight.WAY, w.d.s["air"]["i"], w.flyer, 0.0)[2])
        high.append(sum(off[len(off) // 2:]) / max(1, len(off) - len(off) // 2))
    assert held.d.goals[held.d.s["goal"]] == 12064 and high[0] < 0.6 * high[1], high
    # the last hall's guards: not beaten before they have come, nor while one is left, nor at once when none is read
    s, got = {"later_step": {"guards15": (0, 5)}, "actors": []}, []
    for tick, step, left in ((10, 0, ()), (400, 0, ()), (410, 1, (91, 26)), (900, 1, (92,)), (910, 1, (26,)), (1139, 1, ()),
                             (1141, 1, ()), (300, 1, ()), (539, 1, ()), (541, 1, ())):
        s["later_step"]["guards15"], s["actors"] = (step, 5), [(0, squad, 7, (0.0, 0.0, 0.0)) for squad in left]
        got.append(flight.beaten(s, tick))
    assert got == [False] * 6 + [True, False, False, True], got
    # another goal, and another kind of vehicle's seat, are the driver's own
    world.d.later_walk(0.0, 1, {}, (0.0, 0.0, 0.0), (0.0, 1.0, 0.0), 12064)
    world.d.s["seat"] = {"seat": 0, "handle": 4}
    world.d.unwanted(1, {}, (0.0, 0.0, 0.0))
    assert world.lines[-2:] == ["walk 12064", "unwanted"], world.lines[-2:]
    # set down on the shore half way: the same vehicle again, and on from there
    again = ShoreWorld(flight, start=(40.0, 118.0, 0.0))
    again.flyer = [44.0, 120.0, 1.0]
    assert again.run(9000) == 12064, (again.tick, again.flyer, again.lines[-6:])
    return "over the shore in %d ticks, from half way in %d; a vehicle that climbs %.1f over its way, not %.1f" % (
        took, again.tick, high[0], high[1])


@check
def driven_last_fight():
    """flight.py: on the round floor the unit keeps on the outer ring and away
    from an opponent that runs after it, fires only in the window the scripts
    count down and not at arm's length, and leaves all else to the driver: another goal, the ledge
    above, and the floor once the opponent is gone."""
    flight = load_script("winplay_last_fight_test", os.path.join(HERE, "flight.py"))
    world = ShoreWorld(flight, start=(-19.5, 196.5, 21.0))
    d, s = world.d, world.d.s
    world.later.LEVELS[81]["goals"] += (flight.HALL,)
    s["goal"], s["ex"], foe = len(d.goals) - 1, {"g3": 0, "g15": 0, "g20": 0}, [-25.5, 197.0, 21.0]
    near, out, fired, should = [], [], [], []
    d.push = lambda pos, fw, to, ticks, tick, why, **more: world.dropped and world.step(
        to, 0.066 * (ticks if more.get("jump") else min(ticks, 12)), 0.05)      # (a sample's length of it, but for a jump)

    def one(tick):
        s["actors"] = [(0, flight.CHIEF, 7, tuple(foe))]
        pos = tuple(world.at)
        assert not d.shield(0.0, tick, pos, (0.0, 1.0)), "the driver's own way back is used"
        if d.fight(0.0, tick, pos, (0.0, 1.0)):
            fired.append(tick)
        else:
            d.later_walk(0.0, tick, {}, pos, (0.0, 1.0, 0.0), flight.HALL)
    for tick in range(0, 3000, 12):
        s["ex"]["g3"], s["ex"]["g15"] = 40 if 1500 <= tick < 1560 or 2400 <= tick < 2460 else 0, int(tick >= 2436)
        gap = math.dist(foe[:2], world.at[:2])
        should += [tick] if s["ex"]["g3"] and not s["ex"]["g15"] and gap >= flight.TOUCH else []
        one(tick)
        gap = math.dist(foe[:2], world.at[:2])
        for k in (0, 1):
            foe[k] += (world.at[k] - foe[k]) / max(gap, 0.01) * min(gap, 0.05 * 12)
        near += [gap] if tick < 1500 or 1700 < tick < 2400 else []
        out.append(math.hypot(world.at[0] - flight.MIDDLE[0], world.at[1] - flight.MIDDLE[1]))
    assert fired == should and len(fired) >= 3, (fired, should)
    assert min(near) > 2.5 and 8.4 < min(out) and max(out) < 11.0, (min(near), min(out), max(out))
    # on the unit's own radius, a little to either side of it in turn: the way round is kept
    ways, way = [], 0.0
    for k in range(6):
        place, way, _ = flight.round_to(flight.ring_place(40.0), (-29.0 + 5.0 * math.cos(math.radians(40 + (-1) ** k)),
                                                               198.0 + 5.0 * math.sin(math.radians(40 + (-1) ** k)), 21.0), True, way)
        ways.append(way)
    assert len(set(ways)) == 1 and flight.round_to(flight.ring_place(40.0), flight.ring_place(70.0), True, 1.0)[1] == -1.0, ways
    # a shot through an opening, over the wall, past a pillar and along the ring; and where to wait
    gate, shut = flight.ring_place(31.0), flight.ring_place(0.0)
    assert flight.clear(gate, (-25.5, 199.5, 21.0)) and not flight.clear(shut, (-24.0, 198.0, 21.0))
    assert not flight.clear(flight.ring_place(50.0), gate) and flight.clear(flight.ring_place(60.0), flight.ring_place(80.0))
    assert flight.post(shut, (-26.0, 205.0, 21.0)) == flight.ring_place(301.0) and flight.post(shut, (-29.0, 190.0, 21.0)) == gate
    # all the way round, either way, with a jump at each of the four blocks before the unit is at it, and only there
    for side in (1.0, -1.0):
        at, jumps = 0.0, []
        for k in range(200):
            to, way, over = flight.round_to(flight.ring_place(at), flight.ring_place(at - side * 60.0), True, side)
            assert way == side, (at, way)
            jumps += [at % 90.0] if over else []
            went = ((math.degrees(math.atan2(to[1] - 198.0, to[0] + 29.0)) - at) * side + 180.0) % 360.0 - 180.0
            assert went > 0.0, (at, to)
            at += side * (went if over else min(went, 4.0))
        assert abs(at) > 700.0 and len(jumps) >= 7 and all(3.0 < (40.0 - j) * side % 90.0 < 13.1 for j in jumps), (at, jumps)
    # at the wall's foot, out from it first
    out_first = flight.round_to(flight.ring_place(0.0, 8.75), flight.ring_place(-30.0), True, 1.0)[0]
    assert out_first[0] - flight.ring_place(0.0, 8.75)[0] > abs(out_first[1] - 198.0), out_first
    # far from the opponent, a block before the opening it waits at: over it, not against it
    world.at[:], s["ex"], jumped, foe[:] = list(flight.ring_place(-46.0)), {"g3": 0, "g15": 0, "g20": 0}, [], [-35.0, 206.0, 21.0]
    d.push = lambda pos, fw, to, ticks, tick, why, **more: jumped.append((bool(more.get("jump")), to))
    s["leaping"] = 0
    one(5000)
    assert len(jumped) == 1 and jumped[0][0] and math.dist(jumped[0][1], flight.ring_place(-63.0)) < 0.1, jumped
    # one that stands still far off is drawn out: the unit waits at an opening first, then goes nearer
    for k in ("ring_at", "round", "later_moves", "stood"):
        s.pop(k, None)
    world.at[:], foe[:], jumped[:], s["leaping"] = list(flight.ring_place(-59.0)), [-35.0, 206.0, 21.0], [], 0
    one(5400), one(5400 + flight.STILL - 1)
    assert not jumped, jumped
    one(5401 + flight.STILL)
    assert len(jumped) == 1 and math.dist(jumped[0][1][:2], foe[:2]) < math.dist(world.at[:2], foe[:2]), jumped
    # held by something the mesh does not show: two jumps at it, then the other way round
    for k in ("ring_at", "round", "later_moves"):
        s.pop(k, None)
    world.at[:], foe[:], jumped[:], s["leaping"] = list(flight.ring_place(-108.0)), list(flight.ring_place(-75.0, 6.0)), [], 0
    for tick in range(6000, 6240, 12):
        one(tick)
    ways = [(leap, math.copysign(1.0, (math.degrees(math.atan2(to[1] - 198.0, to[0] + 29.0)) + 108.0 + 180.0) % 360.0 - 180.0))
            for leap, to in jumped]
    held = ways.index((False, 1.0))
    assert [leap for leap, _ in ways[:held]].count(True) == 2 and all(way == -1.0 for _, way in ways[:held]), ways
    # the opponent gone, or the scripts' word that it is beaten: the driver's own walk
    for left, beaten in ((), 0), (((0, flight.CHIEF, 7, tuple(foe)),), 1):
        s["actors"], s["ex"]["g20"], world.lines[:] = list(left), beaten, []
        d.later_walk(0.0, 3000, {}, tuple(world.at), (0.0, 1.0, 0.0), flight.HALL)
        assert world.lines == ["walk last15"], world.lines
    # above the floor, and at another goal, the driver fights as it does; no stand by the guards after a set back
    s["actors"], s["ex"]["g20"] = [(0, flight.CHIEF, 7, tuple(foe))], 0
    foe[:] = [-14.0, 197.0, 22.7]
    s["actors"] = [(0, flight.CHIEF, 7, tuple(foe))]
    assert d.o["fight_near"] == 4.0 and d.fight(0.0, 1, (-11.0, 197.0, 22.7), (0.0, 1.0)) and d.shield(0.0, 1, (-11.0, 197.0, 22.7), (0.0, 1.0))
    s["restored"] = {"tick": 0, "n": 2}
    assert d.restored(0.0, 1, (-7.0, 196.0, 22.7)), "it stands at any other goal"
    world.later.LEVELS[81]["goals"] += (flight.DOOR,)
    s["goal"] += 1
    assert not d.restored(0.0, 1, (-7.0, 196.0, 22.7)) and "restored" not in s, "it stood by the guards"
    s["actors"] = [(0, 104, 7, (-9.0, 196.0, 22.7))]
    assert not d.fight(0.0, 1, (-7.0, 196.0, 22.7), (0.0, 1.0)) and not d.shield(0.0, 1, (-7.0, 196.0, 22.7), (0.0, 1.0))
    assert d.shield(0.0, 1, (-2.0, 196.0, 23.1), (0.0, 1.0)), "past the ledge the driver is its own again"
    return "never nearer than %.1f to an opponent that ran after it, %.1f to %.1f from the middle; %d samples of fire" % (
        min(near), min(out), max(out), len(fired))


@check
def driven_loose_arms():
    """arms.py: with its weapons all but dry the driver is given the nearest
    loaded weapon that nobody carries, by the game's own list, in place of the
    falls it remembers; a fight fought with nothing waits for one close by; one
    gone to is not gone to again at once; and with rounds left, or on an earlier
    level, nothing changes. What a weapon is it reads from its definition."""
    arms, pool, table = load_script("winplay_arms_test", os.path.join(HERE, "arms.py")), 0x10000, 0x80000
    held, records = {}, {}

    def define(kind, most=0, does=0, triggers=1, barrel=0, recovers=0.05):
        at = 0x90000 + 0x1000 * kind
        records.update({table + 16 * kind + 8: struct.pack("<I", at), at + 0x900 + arms.MOST: struct.pack("<h", most),
                        at + 0xa00 + arms.TRIGGER: struct.pack("<2h", does, barrel),
                        at + 0xb00 + arms.BARREL * barrel + arms.RECOVERS: struct.pack("<f", recovers),
                        at + arms.LISTS: struct.pack("<iIiIiI", 1 if most else 0, at + 0x900, triggers, at + 0xa00, 2 * triggers, at + 0xb00)})
    define(7, 30)
    define(8)
    define(9)
    define(10, 18, 4, barrel=1, recovers=0.35)
    define(33, triggers=0)              # (a blade)

    def lay(i, place, rounds=(0, 0), spent=0.0, kind=7, sort=2, parent=0xffffffff, flags=1):
        raw = bytearray(0x240)
        struct.pack_into("<I", raw, 0, kind)
        struct.pack_into("<I", raw, arms.PARENT, parent)
        struct.pack_into("<3f", raw, arms.PLACE, *place)
        struct.pack_into("<f", raw, arms.SPENT, spent)
        struct.pack_into("<2h", raw, arms.COUNTS, *rounds)
        records[0x20000 + 0x1000 * i], held[i] = bytes(raw), (0x100 + i, flags, sort, 0, 0x20000 + 0x1000 * i)

    class Own:
        """What add() finds of the driver, and what it calls."""
        o = {"step_away": 2.2, "melee": 1.5, "fight_range": 9.0, "fight_near": 4.0}

        def __init__(self):
            self.s, self.said, self.calls = {"later": 112, "play": 0.0, "rounds": (0, 0), "fallen": [((1.0, 1.0, 0.0), 5)]}, [], []

        def memory(self, at, size):
            if at == pool:
                return b"".join(struct.pack("<HBBII", *held.get(i, (0, 0, 0, 0, 0))) for i in range(2048))[:size]
            return records[at][:size] if at in records else None

        def log(self, line):
            self.said.append(line)

        def where(self, p):
            return "(%.1f %.1f)" % p[:2]

        def enemy(self, team):
            return team not in (1, 9)

        def dry(self):
            return self.s["rounds"] == (0, 0) and not self.s.get("fresh")

        def actors(self, seconds, tick, reads, pos, fw):
            self.calls.append("actors")

        def single(self):
            return "own"

        def trigger(self, f, tick, fire):
            return names["PULL"], names["PULL_ON"]

        def calm(self, tick):
            return not self.s.get("hit")

        def later_sample(self, seconds, tick, reads, scripts, pos, fw):
            self.calls.append("sample")

        def later_level(self):
            return {"waits": {"there": (("wait", ("ticks", 9)), ("hold", ("ticks", 9))), "car": (("board", (137,)),)}}

        def later_walk(self, seconds, tick, reads, pos, fw, goal):
            self.calls.append("walk")

        def push(self, pos, fw, to, n, tick, why):
            self.calls.append(("push", to[0]))

        def later_go(self, seconds, tick, reads, pos, fw, key, to):
            self.calls.append((key, to["point"][0]))

        def shield(self, seconds, tick, pos, fw):
            self.calls.append("back")
            return True

        def restored(self, seconds, tick, pos):
            return self.o.get("restore_stand", 300)

        def run_for(self, seconds, tick, pos, why, most=None):
            self.calls.append("run")

        def later_safe(self, pos, to, reach):
            return to[0] != 2.5                 # (a hole before the one at 2.5)

        def throw(self, f, tick, pos, d, a):
            return "own"

        def take(self, tick, pos, fw):
            self.s["took"] = self.s.get("take")             # (what add()'s rule has begun before it)
            self.s["take"] = {"t0": tick, "place": self.s["fallen"].pop()[0]} if self.s["fallen"] else getattr(self, "take_own", None)
            return bool(self.s["take"])

        def fight(self, seconds, tick, pos, fw, stand=False):
            self.calls.append("fight")
            self.fought = self.o
            return True
    armoured = {}
    names = {"ARMOURED": armoured, "HELD": "held", "POOL": "pool", "VOLUMES": "volumes", "magazine_specs": lambda i: ["kind%d" % i],
             "charged": lambda reads, i: reads.get("charged%d" % i), "weapon_specs": lambda i: ("h%d" % i, "c%d" % i, "s%d" % i),
             "PULL": 12, "PULL_ON": 5, "rounds": lambda reads, blade=None: [(reads.get("c%d" % i), reads.get("s%d" % i)) for i in range(4)]}
    assert not arms.add(Own, {}) and arms.add(Own, names) and not arms.add(Own, names), "added without the list, or twice"
    here, reads = (0.0, 0.0, 0.0), {"pool": pool, arms.TABLE: table, "volumes": 112}
    lay(3, (1.0, 0.0, 0.0))                                     # (empty, by a definition whose weapons have magazines)
    lay(4, (1.5, 0.0, 0.0), (0, 30), parent=0x1230005)          # (somebody carries it)
    lay(5, (1.2, 0.0, 0.0), (0, 30), sort=0)                    # (no weapon)
    lay(6, (1.2, 0.0, 0.0), (0, 30), flags=0)                   # (a free place of the list)
    lay(7, (1.0, 0.0, 3.0), (60, 30))                           # (a floor above)
    lay(8, (6.0, 0.0, 0.1), (60, 30))
    lay(9, (3.0, 0.0, 0.1), spent=0.4, kind=8)                  # (sixty hundredths of a charge)
    lay(10, (2.0, 0.0, 0.0), (0, 5))                            # (not worth the way)
    lay(14, (0.6, 0.0, 0.0), (0, 30), kind=12)                  # (its definition cannot be read)
    lay(13, (0.4, 0.0, 0.0), (0, 80), kind=33)                  # (a blade)
    d = Own()
    for later, have, spent in ((112, (0, 0), True), (112, (0, None), True), (112, (0, 9), False), (None, (0, 0), False)):
        d.s.update({"later": later, "rounds": have, "fresh": 5})        # (one just picked up, by what is read of it)
        assert d.dry() is spent, (later, have)
    d.s.update({"later": 112, "rounds": (0, 0)})
    d.s.pop("fresh")
    d.later_sample(0.0, 100, reads, None, here, here)
    assert d.s["fallen"] == [((3.0, 0.0, struct.unpack("<f", struct.pack("<f", 0.1))[0]), 100)] and d.calls == ["sample"], d.s
    assert len(d.said) == 1 and "5 weapons lie about: one with 60" in d.said[0], d.said
    assert not d.fight(0.0, 101, here, here) and d.calls == ["sample"], "it fought with nothing, a weapon 3.0 away"
    assert d.take(102, here, here) and not d.fight(0.0, 103, here, here), d.s
    assert d.fight(0.0, 102 + 301, here, here), "it never fights again"
    # the one gone to is left out; then a full one behind a hole, over a way; then the farther one, for which no fight waits,
    # over a way too; none left; and later the first again
    lay(11, (2.5, 0.0, 0.0), kind=8)
    got, ways = [], []
    for tick in (500, 1200, 1850):
        d.s["take"] = None
        d.later_sample(0.0, tick, reads, None, here, here)
        d.calls[:] = []
        got.append((d.s["loose"] and round(d.s["loose"][1][0], 1), bool(d.s["fallen"]), d.fight(0.0, tick + 1, here, here)))
        d.calls[:] = []
        # (a volume; a wait; a car that is away; and one in reach, and a step that says stand still)
        for goal, step, car in ((9001, 0, None), ("there", 0, None), ("car", 0, None), ("car", 0, 5), ("there", 1, None)):
            d.s["later_step"], d.s["car_since"] = {"there": (step, 0)}, car
            d.later_walk(0.0, tick + 2, reads, here, here, goal)
        ways.append(d.calls[:])
        d.later_walk(0.0, tick + 2 + arms.LONG + 1, reads, here, here, 9001)     # (never come to: given up)
    assert got == [(2.5, False, False), (6.0, False, True), (None, False, True)], got
    assert [[c if isinstance(c, str) else round(c[1], 1) for c in w] for w in ways] == [
        [2.5] * 3 + ["walk"] * 2, [6.0] * 3 + ["walk"] * 2, ["walk"] * 5], ways
    d.s["take"] = None
    d.later_sample(0.0, 102 + arms.AGAIN, reads, None, here, here)
    assert round(d.s["fallen"][0][0][0], 1) == 3.0, d.s
    # a straight walk to one behind a rim is given up once it comes no nearer; one that comes nearer, or is there, goes on
    g, kept = Own(), []
    g.send, g.take_own = g.calls.extend, {"t0": 100, "place": (4.0, 0.0, 0.0), "held": None}
    for tick, x in ((100, 0.0), (180, 1.0), (260, 1.1), (280, 1.1)):
        g.s["take"], g.s["fallen"] = g.take_own, []
        kept.append(g.take(tick, (x, 0.0, 0.0), here))
    assert kept == [True, True, True, False] and "take" not in g.s and g.calls == ["+0 stick left 0 0"], (kept, g.calls)
    g.take_own = {"t0": 300, "place": (4.0, 0.0, 0.0), "held": None}
    for tick in (300, 300 + 2 * arms.STUCK):
        g.s["take"] = g.take_own
        assert g.take(tick, (3.4, 0.0, 0.0), here), "beside it"
    # after so many that gave it nothing it goes on without one, until it has something in hand again or time has passed
    v, went = Own(), []
    v.s["loose_tried"] = dict((n, 90) for n in range(arms.VAIN))
    for tick, left in ((100, 0), (100 + arms.EVERY, 5), (100 + 2 * arms.EVERY, 0)):
        v.s.update({"rounds": (left, 0), "take": None})
        v.later_sample(0.0, tick, reads, None, here, here)
        went.append(bool(v.s["loose"]))
    assert went == [False, True, True] and len(v.s["loose_tried"]) == 1, (went, v.s)
    # one carried along by a car is where its body is, not where the game noted it last; one that walks is let be
    g.middle_of_actor = lambda reads, a: {1: (2.0, 0.0, 6.4), 2: (3.0, 0.0, 4.2)}[a[0]]
    g.s["actors"] = [(1, 137, 4, (2.0, 0.0, 4.0), 3, 2.0), (2, 137, 4, (3.0, 0.0, 4.0), 3, 1.0)]
    assert arms.carried(g, {}) == [(1, 137, 4, (2.0, 0.0, 6.4), 3, 2.0), g.s["actors"][1]], arms.carried(g, {})
    # between two it stays with the one it chose, until the other is nearer by more than a step
    two = [(1, (2.0, 0.0, 0.0), 50), (2, (-2.5, 0.0, 0.0), 50)]
    assert [arms.choice(two, (x, 0.0, 0.0), {}, 10, last)[0] for x, last in ((0.0, None), (-0.5, 1), (-1.5, 1), (0.2, 2), (1.0, 2))] == [1, 1, 2, 2, 1]
    deep = [(1, (2.0, 0.0, z), 50) for z in (-1.4, 1.4)]          # (up 1.4 is a way; out of a trench as deep there may be none)
    assert not arms.choice(deep[:1], here, {}, 10) and arms.choice(deep[1:], here, {}, 10)
    assert arms.choice(two, here, {}, 10, None, 38)[0] == 1 and arms.choice(two, here, {}, 10, None, 39) is None, "for the same again"
    for more in ({"rounds": (40, 0)}, {"later": None}, {"take": {"t0": 1}}):
        e = Own()
        e.s.update(more)
        e.later_sample(0.0, 100, reads, None, here, here)
        assert e.s["fallen"] == [((1.0, 1.0, 0.0), 5)] and not e.said, (more, e.s)
    # with a few rounds left the unit fetches one too, the poorer weapon into its hand first: where nobody is at it, or before the
    # fight goes on where one lies close by, for so long at the most; not while it is hit, one a way off
    for rounds, hit, x, spare in (((7, 4), False, 1.0, True), ((4, 7), False, 1.0, False), ((7, 4), True, 1.0, True),
                                  ((7, 4), True, 4.2, None), ((7, 4), False, 4.2, True), ((40, 4), False, 1.0, None)):
        c = Own()
        c.send = c.calls.extend
        c.s.update({"rounds": rounds, "hit": hit, "loose": (9, (x, 0.0, 0.0), 85), "fallen": [], "loose_went": {}})
        c.take_own = None
        fights = [bool(c.fight(0.0, 99, here, here))]
        c.take(100, here, here)
        c.s["take"] = begun = c.s.get("took")
        fights += [bool(c.fight(0.0, tick, here, here)) for tick in (101, 101 + arms.FETCH)]
        assert (begun or {}).get("spare") is spare and fights == [x > arms.QUICK or spare is None, spare is None, True], (rounds, hit, x, fights)
        # (and what is left is fired from close by only, by a unit that goes up for a blow after the first burst)
        assert (c.fought["fight_range"], c.fought.get("charge")) == ((9.0, None) if sum(rounds) > arms.SCANT else (arms.NIGH, 1)), (rounds, c.fought)
        assert c.o is Own.o, "the rule outlived the fight's step"
        # (nor does it stand at a checkpoint for more than its shield)
        assert c.restored(0.0, 100, here) == (0 if sum(rounds) <= arms.SCANT else 300) and c.o is Own.o, rounds
    # on the third level the driver's own rule goes to where enemies fell: it is told of those places that have something to fire,
    # and not again of the one it has gone to; not with rounds left, and not on the sixth
    for volumes, rounds, places in ((52, (0, 0), [3.0, 2.5, 6.0]), (52, (9, 0), [1.0]), (123, (0, 0), [1.0])):
        c = Own()
        c.s.update({"later": None, "rounds": rounds})
        c.actors(0.0, 100, dict(reads, volumes=volumes), here, here)
        assert sorted(round(x[0][0], 1) for x in c.s["fallen"]) == sorted(places), (volumes, rounds, c.s["fallen"])
        if len(places) > 1:
            c.take(101, here, here)
            c.s["take"] = None
            c.actors(0.0, 100 + arms.EVERY, dict(reads, volumes=volumes), here, here)
            assert len(c.s["fallen"]) == len(places) - 1, c.s["fallen"]
    # what a weapon is: one that fires once a pull is pulled as such from the first, on every level; one held for its shots is not;
    # and where the definition is not read the driver goes by what it has seen itself. A blade's charge counts for nothing, and
    # one that fires from a charge is counted by that alone: its other count holds what it likes
    b = Own()
    define(6, 0, 2)
    assert b.trigger({}, 100, 0) == [(0, "up right-trigger")] and b.s["trigger"] is False, "pulled with nothing in it"
    b.s["rounds"] = (30, 0)
    for kind, once, pulls in ((10, True, (13, 10)), (6, True, (6, 3)), (7, False, (12, 5)), (12, "own", (12, 5)), (33, False, (12, 5))):
        b.actors(0.0, 100, dict(reads, held=2, kind2=kind), here, here)
        assert b.single() is once and b.calls[-1] == "actors" and b.trigger({}, 100, 0) == pulls, (kind, b.s, b.trigger({}, 100, 0))
    assert (names["PULL"], names["PULL_ON"]) == (12, 5)
    b.actors(0.0, 100, dict(reads, kind0=33, kind1=9, kind2=7), here, here)
    count = {"kind0": 33, "c0": 80, "s0": 0.2, "kind1": 9, "c1": 42, "s1": 0.25, "charged1": True, "kind2": 7, "c2": 12, "s2": 0.0, "charged2": False}
    assert names["rounds"](count) == [(0, 1.0), (0, 0.25), (12, 0.0), (None, None)], names["rounds"](count)
    raw = bytearray(0x240)
    struct.pack_into("<f", raw, arms.SPENT, 0.25)
    struct.pack_into("<2h", raw, arms.COUNTS, 42, 3)
    assert [arms.left_in(bytes(raw), {"charged": c}) for c in (True, False)] == [75, 45]
    # (another level's definitions have the same numbers for other things)
    define(7, 18, 1)
    b.actors(0.0, 100, dict(reads, held=2, kind2=7), here, here)
    was = b.single()
    b.actors(0.0, 100, dict(reads, held=2, kind2=7, volumes=79), here, here)
    assert (was, b.single()) == (False, True), "kept from the level before"
    define(7, 30)
    # a grenade at an armoured one, as long as the unit has any, and not beside a friend
    d.s.update({"armoured": {62}, "grenades": (0, 2), "actors": [[5, 62, 3, (4.0, 0.0, 0.0), 3, 0.8]]})
    foe, thrown = d.s["actors"][0], [d.throw({}, tick, here, 4.0, d.s["actors"][0]) for tick in (100, 110, 100 + arms.THROWN)]
    assert thrown == ["press left-trigger 4t", None, "press left-trigger 4t"], thrown
    for more in ({"grenades": (0, 0)}, {"grenades": (1, 0), "actors": [foe, [6, 9, 1, (4.5, 0.5, 0.0), 0, 1.0]]}, {"armoured": set(), "actors": [foe]}):
        d.s.update(more)
        assert d.throw({}, 300, here, 4.0, foe) == (None if d.s["armoured"] else "own"), more
    # a hold on a firm floor is no ship
    f = Own()
    f.later_level = lambda: {"waits": {"there": (("hold", 1),), arms.FIRM[0]: (("hold", 1),)}}
    assert [arms.step_of(f, g) for g in ("there", arms.FIRM[0], 9001)] == ["hold", "stand", None]
    # with an armoured one about and hardly a grenade left the nearest that lies there is gone to, before the fight; the
    # unit takes it up as it walks over it, and it is not gone to again
    lay(20, (3.0, 0.0, 0.0), sort=arms.GRENADE)
    lay(21, (2.0, 0.0, 0.0), sort=arms.GRENADE, parent=0x1230005)
    lay(22, (1.0, 0.0, 3.0), sort=arms.GRENADE)
    m, hard = Own(), [5, 62, 3, (0.0, 6.0, 0.0), 3, 0.8]
    m.s.update({"armoured": {62}, "grenades": (1, 0), "actors": [hard], "rounds": (90, 90), "bombs_looked": -100})
    m.later_sample(0.0, 100, reads, None, here, here)
    assert m.s["bomb"][1] == (3.0, 0.0, 0.0) and "1 lie near" in m.said[-1] and m.fight(0.0, 101, here, here) is False, (m.s, m.said)
    m.calls[:] = []
    m.later_walk(0.0, 102, reads, here, here, 9001)
    hard[3] = (0.0, 2.0, 0.0)
    assert m.calls == [("push", 3.0)] and m.fight(0.0, 103, here, here) is True, m.calls      # (one at its side: that first)
    m.later_walk(0.0, 104, reads, (2.8, 0.0, 0.0), here, 9001)
    assert m.s["bomb"] is None and list(m.s["bombs_went"].values()) == [104], m.s
    for change in ({"grenades": (2, 0)}, {"grenades": (0, 0), "armoured": set()}, {"armoured": {62}}):
        m.s.update(change, bombs_looked=-100)
        m.later_sample(0.0, 200, reads, None, here, here)
        assert m.s["bomb"] is None, change          # (enough of them; none armoured; and the one gone to)
    for i in (20, 21, 22):
        del held[i]
    armoured.clear()
    # blows that take nothing: the enemy is left out of the fight while the unit has nothing, and back in it after
    d.s.update({"loose": None, "take": None, "fight": {"blows": 0, "target": 5}})
    far, reach, listed = [], [], []
    seen, foe, soft = [], [5, 62, 3, (1.0, 0.0, 0.0), 3, 0.8], [6, 68, 7, (2.0, 0.0, 0.0), 3, 0.9]
    d.s["actors"] = [foe, soft]
    struck, Own.goals, d.s["goal"] = Own.fight, ("here", "there", 9001), 1
    d.s["later_step"] = {}

    def blow(self, *more):
        seen.append([a[0] for a in self.s["actors"]])
        far.append(self.o["step_away"])
        listed.append(armoured.get("there"))
        reach.append(self.o["fight_range"])
        self.s["fight"]["blows"] += 1
        self.s["fight"]["target"] = seen[-1][0] if seen[-1] else None
        soft[5] -= 0.1 if self.s["fight"]["target"] == 6 else 0.0
        return bool(seen[-1])
    e = type("Again", (Own,), {"later_sample": lambda *a: None, "take": lambda *a: None, "fight": blow, "looks_for_arms": False})
    assert arms.add(e, names)
    for tick in range(3000, 3080, 10):          # (the first from too far off to count)
        e.fight(d, 0.0, tick, (-0.5, 0.0, 0.0) if tick == 3000 else here, here)
    n = arms.BLOWS + 1
    assert n == 6 and seen == [[5, 6]] * n + [[6]] * (8 - n) and d.s["actors"] == [foe, soft], seen
    assert sum("blows took nothing from actor 5" in l for l in d.said) == 1 and not any("actor 6" in l for l in d.said), d.said
    assert far == [2.2] * 8 and armoured == {"there": (62,)}, far
    # with rounds in hand it is fired at as far as any, stepped back from, and for that out of the driver's own table
    d.s["rounds"] = (30, 0)
    e.fight(d, 0.0, 3090, here, here)
    assert seen[-1] == [5, 6] and Own.fight is struck and (far[-1], listed[-1]) == (arms.APART, ()), (seen[-1], far, listed)
    assert armoured == {"there": (62,)} and d.o["step_away"] == 2.2 and listed[-2] == (62,), (armoured, listed)
    d.s["rounds"] = (0, 0)
    e.fight(d, 0.0, 3090 + arms.PAST, here, here)
    assert seen[-1] == [6] and d.s["armoured"] == {62}, "forgotten"
    # on the way to a volume it is run past, not every moment, and known there from the first
    d.s["goal"], n, d.calls[:] = 2, len(seen), []
    got = [e.fight(d, 0.0, tick, here, here) for tick in (6000, 6010, 6000 + arms.RUN + 300)]
    assert got == [False, True, False] and d.calls == ["run", "run"] and len(seen) == n + 1 and armoured[9001] == (62,), (got, d.calls)
    assert d.s["actors"] == [foe, soft]
    # a third of its squad, or harm to one of it: blows had only missed it
    d.s["actors"] = [foe, soft, [7, 62, 3, (9.0, 0.0, 0.0), 0, 1.0], [8, 62, 3, (9.0, 1.0, 0.0), 0, 1.0]]
    e.fight(d, 0.0, 6900, here, here)
    assert d.s["armoured"] == set() and armoured == {"there": (), 9001: ()} and seen[-1] == [5, 6, 7, 8], (d.s["armoured"], armoured)
    d.s["armoured"], d.s["actors"] = {62}, [foe, soft]
    for tick, left, marked in ((6910, 0.8, {62}), (6920, 0.7, {62}), (6930, 0.3, set())):
        foe[5] = left
        e.fight(d, 0.0, tick, here, here)
        assert d.s["armoured"] == marked, (tick, d.s["armoured"])
    d.s["goal"] = 1
    # where a level's step holds the unit still, as far as it can fire
    assert e.shield(d, 0.0, 8990, here, here) is True, "it goes back anywhere else"
    d.s["later_step"], d.s["trail"], d.s["retreat"] = {"there": (1, 0)}, [here], 8990
    assert e.shield(d, 0.0, 8995, here, here) is False and "trail" not in d.s and "retreat" not in d.s, "back, where all moves"
    e.fight(d, 0.0, 9000, here, here)
    d.s["rounds"] = (9, 0)
    e.fight(d, 0.0, 9010, here, here)
    assert set(reach[:-2]) == {9.0} and reach[-2:] == [2.2, arms.HELD_RANGE] and d.o["fight_range"] == 9.0, reach
    d.s["rounds"] = (0, 0)
    d.s["rounds"] = (0, 0)
    d.s["loose"] = None
    d.later_sample(0.0, 9000, {}, None, here, here)
    assert d.s["fallen"] == [], "a list that is not read gives none"
    return "of 9 things that lie there the one with 60 left, then the full one behind a hole, then 90"


@check
def driven_boarding():
    """boarding.py: at the ninth level's last fight the unit goes for the car
    as long as that is low and near, past its guards and with a falling shield,
    and strikes at one at arm's length; on the car it does nothing but strike;
    a car it does not come upon is let go for a while; and at any other goal
    nothing changes."""
    boarding = load_script("winplay_boarding_test", os.path.join(HERE, "boarding.py"))

    class Own:
        """What add() finds of the driver, and what it calls."""
        goals = [6089, boarding.GOAL, "board15", 6080, 10033]

        def __init__(self):
            self.s, self.said, self.calls, self.sent = {"later": 112, "goal": 1, "restored": {"tick": 1}}, [], [], []

        def log(self, line):
            self.said.append(line)

        def where(self, p):
            return "(%.1f %.1f)" % p[:2]

        def dry(self):
            return bool(self.s.get("spent_all"))

        def send(self, lines):
            self.sent.append(list(lines))

        def enemy(self, team):
            return team == 3

        def middle_of_actor(self, reads, a):
            return reads.get(a[0], a[3])

        def later_level(self):
            return {"waits": {boarding.GOAL: (("board", (137,), ("global", 26)),), "board15": (("board", (60,), ("runs", 1)),)}}

        def later_sample(self, seconds, tick, reads, scripts, pos, fw):
            self.calls.append("sample")

        def later_board(self, seconds, tick, reads, pos, fw, squads):
            self.calls.append("board")

        def fight(self, seconds, tick, pos, fw, stand=False):
            self.calls.append("fight")
            return True

        def later_walk(self, seconds, tick, reads, pos, fw, goal):
            self.calls.append("walk")

        def later_go(self, seconds, tick, reads, pos, fw, key, to):
            self.calls.append(("go", to["point"]))

        def later_hunt(self, seconds, tick, reads, pos, fw, reach=60.0):
            self.calls.append("hunt")
            return True

        def later_stop(self):
            self.calls.append("stop")

        def passed(self, seconds, tick, pos, why):
            self.calls.append("passed")

        def fight_end(self, tick, why):
            self.s["fight"]["on"] = False
            self.calls.append("end")

        def shield(self, seconds, tick, pos, fw):
            self.calls.append("back")
            return True

        def restored(self, seconds, tick, pos):
            self.calls.append("stand")
            return True

        def take(self, tick, pos, fw):
            self.calls.append("take")
            return True
    levels = type("Later", (), {"LEVELS": {112: {"goals": (6073, 6080, 6081, 6082, 6089), "waits": {}}, 79: {"goals": (8000,)}}})
    assert not boarding.add(type("Other", (), {})) and boarding.add(Own, {"later": levels}) and not boarding.add(Own), \
        "added to one that has no such step, or twice"
    level = levels.LEVELS[112]
    assert level["goals"] == (6073, 6080, "foot9", 6081, 6082, 6089) and level["waits"]["foot9"][0][0] == "fall", level
    assert levels.ALL_GOALS == level["goals"] + (8000,)
    here = (0.0, 0.0, 0.0)

    def tried(d, tick, car, *guards):
        """What the driver does at a tick, the car's place given and those of its guards."""
        d.s["actors"] = [(7, 137, 3, (0.0, 0.0, 50.0), 3, 1.5)] + [(8 + i, 156, 3, g, 3, 1.0) for i, g in enumerate(guards)]
        d.later_sample(0.0, tick, {7: car}, None, here, here)
        d.calls[:] = []
        got = (d.shield(0.0, tick, here, here), d.fight(0.0, tick, here, here), d.take(tick, here, here), d.restored(0.0, tick, here))
        return got, d.calls
    d = Own()
    d.s["fight"], d.s["retreat"] = {"on": True}, 5
    got, calls = tried(d, 100, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))
    assert got == (False,) * 4 and calls == ["end"] and "retreat" not in d.s and "restored" not in d.s, (got, calls, d.s)
    assert len(d.said) == 1 and "1.50 of body and shield, 5.0 away and +1.0 high" in d.said[0], d.said
    assert tried(d, 110, (5.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0] == (False, True, False, False), "one at arm's length is let be"
    for car in ((5.0, 0.0, 3.0), (12.0, 0.0, 0.0), (5.0, 0.0, -3.0)):
        assert tried(d, 120, car, (3.0, 0.0, 0.0))[0] == (True,) * 4, "a car out of reach at %s" % (car,)
    # (no longer than GIVE_UP for one it does not come upon; and after PAUSE again)
    seen = [tried(d, 200 + k, (5.0, 0.0, 1.0))[0][1] for k in (0, boarding.GIVE_UP, boarding.GIVE_UP + 1,
                                                              boarding.GIVE_UP + boarding.PAUSE + 1)]
    assert seen == [False, False, True, False], seen
    assert tried(d, 50, (5.0, 0.0, 1.0))[0][1] is False and d.s["car_since"] == 50, "a time of before a set back kept"
    # on the car: blows, as often as BLOW, and nothing else, its shield low or not
    d.s["seat"], d.s["fight"], d.sent[:] = {"seat": 1}, {"on": True}, []
    got, calls = tried(d, 60, (0.5, 0.0, 0.5), (0.5, 0.0, 0.0))
    assert got[:2] == (False, False) and calls[0] == "end", (got, calls)
    for tick in range(60, 60 + 3 * boarding.BLOW, 2):
        d.later_board(0.0, tick, {}, here, here, (137,))
    assert len(d.sent) == 3 and all(x[-1] == "+0 press b-button 4t" for x in d.sent) and "board" not in d.calls, d.sent
    assert d.s["later_on"] == 60 and "seat 1" in d.said[-1], d.said
    # on the way to the hall: past them, wherever the car is
    d.s.update(goal=0, seat=None)
    assert tried(d, 65, (50.0, 0.0, 1.0), (3.0, 0.0, 0.0))[0] == (False, False, False, True) and \
        not tried(d, 66, (50.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0][1], "not past them before the hall"
    d.s["later_way"] = {"best": (1, 2.0, 66)}
    assert [tried(d, 66 + k, (50.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0][1] for k in (1, boarding.HELD)] == [False, True], "held up, and it does nothing"
    # (but the pair with blades is fought by the driver's own rules, where it is near and the unit has something to fire)
    d.s.pop("later_way")
    got = []
    for squad, place, dry in ((149, (4.0, 0.0, 0.0), False), (149, (12.0, 0.0, 0.0), False), (149, (4.0, 0.0, 0.0), True), (150, (4.0, 0.0, 0.0), False)):
        d.s["actors"], d.s["spent_all"] = [[9, squad, 3, place, 3, 2.0]], dry
        got.append(d.fight(0.0, 67, here, here))
    assert got == [True, False, False, False], got
    # before the ramp, and before the volume behind which they do not end: after those near until nobody has been for a while
    foe, seen = [9, 131, 3, (6.0, 0.0, 1.0), 3, 2.0], []
    d.s.update(actors=[foe], spent_all=False)
    for tick, actors in ((1000, [foe]), (1050, []), (1050 + boarding.CLEAR_FOR - 1, []), (1000 + boarding.CLEAR_FOR, [])):
        d.s["actors"], d.calls[:] = actors, []
        d.later_walk(0.0, tick, {}, here, here, "foot9")
        seen += d.calls
    d.s["actors"] = [foe]
    for tick, goal in ((1100, 6082), (1101, 6081), (1100 + boarding.CLEAR_MOST, 6082)):
        d.calls[:] = []
        d.later_walk(0.0, tick, {}, here, here, goal)
        seen += d.calls
    d.s["later_threads"], d.calls[:] = {boarding.ENDLESS: 1}, []
    d.later_walk(0.0, 1102, {}, here, here, 6082)
    d.s.pop("later_threads")
    assert seen == ["hunt", "hunt", "walk", "walk", "hunt", "walk", "walk"] and d.calls == ["walk"], (seen, d.calls)
    # (and one that went up the ramp after them does not come down again for its foot)
    d.s["actors"], d.calls[:] = [], []
    for tick in (9000, 9000 + boarding.CLEAR_FOR):
        d.later_walk(0.0, tick, {}, (-9.0, 134.0, 20.5), here, "foot9")
    assert d.calls == ["hunt", "stop", "passed"], d.calls
    # a group of the twelfth level is waited for a step back and not gone after, and not for ever
    back = boarding.AWAIT[9075]
    beside = (back[0] + 3.0, back[1], back[2])
    d.s["actors"], d.calls[:] = [[9, 222, 3, (back[0] + 9.0, back[1], back[2]), 3, 1.0]], []
    far = (back[0] + boarding.CLEAR_NEAR + 1.0, back[1], back[2])       # (set down beyond it by a checkpoint: on, and not back)
    for tick, at in ((20000, beside), (20010, back), (20020, far), (20000 + boarding.AWAIT_MOST, back)):
        d.later_walk(0.0, tick, {}, at, here, 9075)
    assert d.calls == [("go", back), "stop", "walk", "walk"], d.calls
    # one stretch is run only below a height: above it the unit fights as anywhere
    d.s.update(goal=4, seat=None)
    d.s.pop("later_way", None)
    d.s["actors"] = [(8, 63, 3, (3.0, 0.0, 0.0), 3, 1.0)]
    runs = [d.shield(0.0, 70, (0.0, 0.0, z), here) for z in (boarding.BELOW[10033] + 1.0, boarding.BELOW[10033] - 1.0)]
    assert runs == [True, False], runs
    # another level's boarding, and any other goal: as it was
    for goal, seat in ((2, {"seat": 1}), (2, None), (3, None)):
        d.s.update(goal=goal, seat=seat)
        assert tried(d, 70, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))[0] == (True,) * 4, goal
        d.later_board(0.0, 70, {}, here, here, (60,))
        assert d.calls[-1] == "board" and len(d.sent) == 3
    return "the car first, then blows alone every %d ticks" % boarding.BLOW


@check
def driven_checkpoint():
    """checkpoint.py: a small world in which the game waits 240 ticks to make
    a checkpoint, by its own rule for enemies: the unit goes back round a
    corner and gets it, and one without the rule, which walks on, does not. It
    stands still with nobody in the way, and does not stop on a ship, in a
    seat, with a low shield, for one at arm's length, or for a request that
    comes too soon after a checkpoint."""
    cp = load_script("winplay_checkpoint_test", os.path.join(HERE, "checkpoint.py"))

    class Own:
        """What add() finds of the driver, in a corridor along x with a corner at 0: who stands past 0 is seen from (9, 0)."""
        def __init__(self, x=1.0, foe=(9.0, 0.0, 0.0)):
            self.at, self.x, self.tick, self.stage, self.since, self.safe, self.saw, self.made = [], x, 1000, 1, 1000, 0, 1000, None
            self.goals, self.foe, self.said, self.sent = (9000, "there"), foe, [], []
            self.s = {"later": 75, "goal": 0, "checkpoint": 0, "vit_now": (30.0, 70.0, 1.0, 1.0),
                      "trail": [(-8.0 + 0.5 * n, 0.0, 0.0) for n in range(int(2 * (x + 8.0)) + 1)]}

        def later_level(self):
            return {"waits": {"there": (("stand", 1), ("aboard", 1))}}

        def later_sample(self, *more):
            pass

        def enemy(self, team):
            return team != 1

        def sees(self, a):
            return a[4] > 0

        def send(self, lines):
            self.sent += lines

        def log(self, line):
            self.said.append(line)

        def where(self, p):
            return "%.1f" % p[0]

        def shield(self, seconds, tick, pos, fw):
            return False

        def fight(self, seconds, tick, pos, fw):
            return abs(self.foe[0] - pos[0]) < 9.0

        def fight_end(self, tick, why):
            self.s["fight"]["on"] = False

        def retreat_step(self, tick, pos, fw):
            path = self.s["retreat_path"]
            while path and abs(path[0][0] - pos[0]) < 0.45:
                path.pop(0)
            if path:
                self.x -= 4 * 0.066
            return bool(path)

        def play(self, ticks, walks=0.05):
            """The world for so many ticks: the unit's own rules, else it walks on; and the game's look every eleven."""
            for self.tick in range(self.tick, self.tick + ticks, 4):
                pos, d = (self.x, 0.0, 0.0), abs(self.foe[0] - self.x)
                if self.x > 0.0:
                    self.saw = self.tick
                self.s["actors"] = [(5, 58, 7, self.foe, 3 if self.x > 0.0 else 0, 1.0)]
                self.later_sample(0.0, self.tick, {cp.STAGE: self.stage, cp.SINCE: self.since}, None, pos, None)
                if not self.shield(0.0, self.tick, pos, None) and not self.fight(0.0, self.tick, pos, None):
                    self.x += 4 * walks
                self.at.append(self.x)
                if self.stage == 1 and self.tick % 12 == 0:
                    self.safe = 0 if d < 4.0 or d < 12.0 and self.tick - self.saw < 90 or d < 15.0 and self.x > 0.0 else self.safe + 1
                    if self.safe == 3:
                        self.stage, self.made = 0, self.tick
                    elif self.tick - self.since >= 240:
                        self.stage = 0
    without = Own()
    without.play(400)
    kept = type("Kept", (Own,), {})
    names = {"WATCHES": ["a", cp.STAGE]}
    assert cp.add(kept, names) and not cp.add(kept, names) and names["WATCHES"] == ["a", cp.STAGE, cp.SINCE, cp.HOLDS], names
    assert not cp.add(type("Less", (), {}), names), "added to a driver that has nothing of it"
    unit = kept()
    unit.play(400)
    assert without.made is None and unit.made and min(unit.at) < -1.0 and unit.at[-1] > 0.0, (without.made, unit.made, min(unit.at), unit.at[-1])
    assert "keeping" not in unit.s and unit.s["return"] and unit.s["return"][-1][0] == 1.0, unit.s.get("return")
    assert len([l for l in unit.said if "waits to make" in l]) == 1 and any("has made its checkpoint" in l for l in unit.said), unit.said
    # near the middle of its volume the driver asks for no way back, only for a fight: the rule holds there too
    near = kept()
    near.shield, near.s["fight"] = lambda *a: False, {"on": True}
    near.play(400)
    assert near.made and min(near.at) < -1.0 and near.s["fight"] == {"on": False}, (near.made, near.at)
    # nobody in the way: it stands still until the checkpoint is made
    calm = kept(foe=(30.0, 0.0, 0.0))
    calm.play(60)
    assert calm.made and set(calm.at[:9]) == {1.0}, (calm.made, calm.at)
    # where it does not stop
    for change in ({"goal": 1, "later_step": {"there": (1, 0)}}, {"seat": {"seat": 0}}, {"vit_now": (30.0, 70.0, 1.0, 0.2)}, {"later": None},
                   {"checkpoint": 950}, {"kept_at": 900}, {"retreat": 990}):
        one = kept()
        one.s.update(change)
        one.play(20)
        assert "keeping" not in one.s and not one.said, change
    beside = kept(foe=(2.0, 0.0, 0.0))
    beside.play(20)
    assert not beside.said, "it turned its back on one at arm's length"
    beside.foe = (30.0, 0.0, 0.0)               # (that one is beaten: the rest of the time is used)
    beside.play(60)
    assert beside.made and len(beside.said) == 2, (beside.made, beside.said)
    # and with one in the way that only the game has found
    told = kept()
    told.s["actors"] = [(5, 58, 7, (20.0, 0.0, 0.0), 0, 1.0)]
    for tick, holds in ((1000, cp.NOBODY), (1004, 77), (1000 + cp.LOOK, 77)):
        told.later_sample(0.0, tick, {cp.STAGE: 1, cp.SINCE: 1000, cp.HOLDS: holds}, None, (1.0, 0.0, 0.0), None)
        assert told.shield(0.0, tick, (1.0, 0.0, 0.0), None) and bool(told.s.get("retreat_path")) is (tick == 1000 + cp.LOOK), tick
    # nor in a lift, as long as that carries it
    ride = kept()
    for tick, z in ((1000, 0.0), (1004, 1.0), (1008, 2.0), (1012, 2.0), (1008 + cp.SINCE_LIFT, 2.0)):
        ride.s["actors"] = []
        ride.later_sample(0.0, tick, {cp.STAGE: 1, cp.SINCE: 1000}, None, (1.0, 0.0, z), None)
        assert ride.shield(0.0, tick, (1.0, 0.0, z), None) is (tick in (1000, 1008 + cp.SINCE_LIFT)), tick
    # one that stays in the way: after the request's time the unit goes on, and does not wait for the next one at once
    held = kept()
    held.s["trail"] = [(1.0, 0.0, 0.0)]
    held.play(8)
    assert held.made is None and "keeping" not in held.s and len(held.said) == 2 and held.s["kept_at"] == 1000, held.said
    # (and not back to one that it left behind)
    held = kept()
    held.s["trail"] = [(-6.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)]
    held.s["actors"] = [(5, 58, 7, (9.0, 0.0, 0.0), 3, 1.0), (6, 58, 7, (-7.0, 0.0, 0.0), 0, 1.0)]
    held.later_sample(0.0, 1000, {cp.STAGE: 1, cp.SINCE: 1000}, None, (3.0, 0.0, 0.0), None)
    held.shield(0.0, 1000, (3.0, 0.0, 0.0), None)
    assert held.s["retreat_path"] == [(0.0, 0.0, 0.0)], held.s
    assert cp.way_back([(-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)], (1.0, 0.0, 0.0), [(-4.0, 0.0, 0.0)], 9.0) == [], "toward the enemy"
    # (up and down a hall and back again: the way is the hall's length, not the trail's)
    hall = [(-0.5 * n, 0.0, 0.0) for n in range(17)]
    loops = cp.way_back(hall[::-1] + hall + hall[::-1], (0.0, 0.0, 0.0), [(5.0, 0.0, 0.0)], 9.0)
    assert loops[-1] == (-8.0, 0.0, 0.0) and len(loops) <= 9, loops
    return "behind the corner at %.1f, made after %d ticks" % (min(unit.at), unit.made - unit.since)


@check
def driven_record():
    """driven.py: a row of what a program holds every so many seconds and one
    as the run ends, for a process that is there and one that is not."""
    d = load_script("winplay_driven_test", os.path.join(HERE, "driven.py"))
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
    test_settings.own(os.path.join(ROOT, "build", "winplay", "test-root"))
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
