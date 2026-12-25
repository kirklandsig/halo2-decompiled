"""port/winplay/tests/stage.py: stand-ins for port/link.py and for Wine that write what a build and a run write, and one
whole run of the harness against them."""

import json
import os
import shutil
import tempfile

from winplay import wine
from winplay.paths import ROOT
from winplay.tests.support import scratch_folder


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
    """A scratch folder with the stand-ins, a data folder with one file in its maps folder (a file of the test's own), and
    what a harness run needs to be pointed at them."""

    def __init__(self):
        self.folder = scratch_folder()
        self.dir = self.folder.name
        self.out = os.path.join(self.dir, "winplay")
        self.port_out = os.path.join(self.dir, "port")
        self.link = os.path.join(self.dir, "fake_link.py")
        self.wine = os.path.join(self.dir, "fake-wine")
        self.data = os.path.join(self.dir, "data")
        self.seen = os.path.join(self.dir, "seen.jsonl")
        self.calls = os.path.join(self.dir, "link-calls.txt")
        # the stand-in prefix: outside the checkout, as the harness asks
        # (in the harness's own cache folder, not the system's temporary one)
        home = os.path.dirname(wine.default_prefix())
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

    def link_calls(self):
        """The options of each call of the stand-in link."""
        with open(self.calls) as f:
            return f.read().splitlines()

    def seen_runs(self):
        with open(self.seen) as f:
            return [json.loads(line) for line in f if line.strip()]

    def report(self, name):
        with open(os.path.join(self.out, name, "report.json")) as f:
            return json.load(f)

    def text(self, name):
        with open(os.path.join(self.out, name, "report.txt")) as f:
            return f.read()

    def __enter__(self):
        return self

    def __exit__(self, *error):
        self.close()

    def close(self):
        self.folder.cleanup()
        shutil.rmtree(self.prefix_home, ignore_errors=True)
