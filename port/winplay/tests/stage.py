"""port/winplay/tests/stage.py: stand-ins for port/link.py and for Wine that write what a build and a run write, and the
folder that a check runs the harness in against them.

Start with Stage. A check calls support.capture(stage.argv(...), stage.env(MODE)) and looks at what came of it with
report(), text(), link_calls() and seen_runs(). FAKE_LINK and FAKE_WINE are the two programs that Stage writes into its
folder. The comment above FAKE_WINE lists the modes."""

import json
import os
import shutil
import tempfile

from winplay import wine
from winplay.paths import source_tree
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
# lists it under each image's DLL line and makes no image without its flag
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
# The image's header. PE is the place of its signature. The other names are those of port/winplay/faults.py: places from the
# signature, from the optional header, and in a section's entry of the table behind that header
PE, OPTIONAL_HEADER_BYTES = 0x80, 0xe0
PE_OPTIONAL_SIZE, PE_OPTIONAL_HEADER, PE_IMAGE_BASE = 20, 24, 28
SECTION_SIZE, SECTION_VIRTUAL_SIZE, SECTION_FLAGS = 40, 8, 36
head = bytearray(0x400)
head[0:2] = b"MZ"
struct.pack_into("<I", head, 0x3c, PE)
head[PE:PE + 4] = b"PE\0\0"
struct.pack_into("<HH", head, PE + 4, 0x14c, 2)         # the machine, two sections
struct.pack_into("<H", head, PE + PE_OPTIONAL_SIZE, OPTIONAL_HEADER_BYTES)
struct.pack_into("<I", head, PE + PE_OPTIONAL_HEADER + PE_IMAGE_BASE, 0x400000)
code_section = PE + PE_OPTIONAL_HEADER + OPTIONAL_HEADER_BYTES
struct.pack_into("<IIII", head, code_section + SECTION_VIRTUAL_SIZE, 0x3000, 0x1000, 0x3000, 0x400)
struct.pack_into("<I", head, code_section + SECTION_FLAGS, 0x60000020)      # code, run and read
data_section = code_section + SECTION_SIZE
struct.pack_into("<IIII", head, data_section + SECTION_VIRTUAL_SIZE, 0x2000, 0x4000, 0, 0)
struct.pack_into("<I", head, data_section + SECTION_FLAGS, 0xc0000080)      # data with no bytes in the file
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
        f.write(" 0001:00002200       ?g_hs_global_values@@3PAXA     0000000000403200     %s.obj\n" % source)
        f.write(" 0002:00000000       ?g_example@@3HA            0000000000404000     %s.obj\n" % source)
    print("  %s.dll: image-%s.exe linked, 13312 bytes; 0 names missing (none)" % (library, library))
'''


# a stand-in for wine: it makes a prefix when asked for a command that
# does nothing, and for an image it plays a run: the start-up's line, the
# scripted gamepad's lines, three frames with their notes, files on the
# writable drives, and an end. FAKE_MODE says how the run goes. It ends
# by the time limit where nothing else is said:
#   limit      nothing more
#   no-values  the loader's line that it found no start-up values
#   no-start   a crash before the start-up's line
#   title      quick frames, a pause, then the title screen's frames, and
#              each press of the script at its time
#   steps      every step of the script noted at once
#   watch      the camera in the image's memory moves by the script's sticks
#   follow     the script's file is read on as it grows, and a level of
#              four look tests is played from it
#   traced     Wine's lines of the files opened, if WINEDEBUG asks for them
#   crash      a crash after the frames
#   missing    a missing function after the frames
#   hang       no end at all
# The other settings that a check can give:
#   FAKE_PAD_LINE    the script line that the gamepad's notes name, where the
#                    mode does not read the script itself (1)
#   FAKE_LATE_PAUSE  for title: the first pause comes later
#   FAKE_LEVEL_AT    for follow: the second at which the level begins (3)
#   FAKE_PAD_SEEN    for follow: the file that gets what the game saw. The
#                    check has to give it: follow ends with an error without it
# Begin at the end of the program, where FAKE_MODE chooses among the play_ functions.
FAKE_WINE = r'''#!/usr/bin/env python3
import collections, ctypes, json, math, mmap, os, struct, sys, time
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

TIME_STATUS = 5         # the exit status of a program whose time is over (port/winplay/faults.py)
READS_A_SECOND = 30.0   # of the gamepad by the game, and its ticks
VIEW_AT = 0x3100        # g_render_view_storage in the image (FAKE_LINK's map): the camera's point and direction
# one step of a gamepad script as it is played: its second, its line, the words of its note, and what it does to the
# sticks: (stick, x, y), ("release",), or None for a button
Step = collections.namedtuple("Step", "second line note sticks")


def host(path):
    assert path[:2] == "Z:", path
    return path[2:]


def picture(number):
    # the frame's file with its notes, as the graphics device leaves them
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


def script_words(lines):
    # (its number from 1, its words) of each line that has any before its comment
    for number, text in enumerate(lines, 1):
        words = text.split("#")[0].split()
        if words:
            yield number, words


def note_step(second, line, words):
    # what port/runtime writes of a step of the script as it makes it
    sys.stderr.write("port runtime: gamepad script: %.2f s (line %s): %s\n" % (second, line, words))


def end_at_limit():
    sys.stderr.write("port windows: still running after %s s; the program ends itself\n"
                     % os.environ["HALO2_PORT_WINDOWS_SECONDS"])
    sys.exit(TIME_STATUS)


def play_title():
    # a start of 25 quick frames, a pause, then the title screen's frames;
    # every press of the script is played at its own time
    # (FAKE_LATE_PAUSE: no pause at the start, frames every 0.2 s to 6 s,
    # and the first pause later, from 6 to 9 s)
    if os.environ.get("FAKE_LATE_PAUSE"):
        plan = [(0.2 * n, "frame", n) for n in range(1, 31)] + [(9.0 + 0.5 * n, "frame", 31 + n) for n in range(40)]
    else:
        plan = [(0.04 * n, "frame", n) for n in range(1, 26)] + [(5.0 + 0.5 * n, "frame", 26 + n) for n in range(40)]
    with open(host(script)) as f:
        for line, words in script_words(f):
            second, hold = float(words[0]), float(words[3]) if len(words) > 3 else 0.5
            plan += [(second, "pad", (line, "down")), (second + hold, "pad", (line, "up"))]
    began = time.time()
    for at, kind, what in sorted(plan):
        if at >= limit:
            break
        time.sleep(max(0.0, began + at - time.time()))
        if kind == "frame":
            picture(what)
        else:
            note_step(at, what[0], "start-button " + what[1])
            sys.stderr.flush()
    time.sleep(max(0.0, began + limit - time.time()))


def play_steps():
    # every step of the script the run was given, as the runtime notes them
    at = 0.0
    with open(host(script)) as f:
        for line, words in script_words(f):
            if len(words) < 2:
                continue
            at = at + float(words[0][1:]) if words[0][0] == "+" else float(words[0])
            if words[1] == "press":
                hold = float(words[3]) if len(words) > 3 else 0.5
                note_step(at, line, words[2] + " down")
                note_step(at + hold, line, words[2] + " up")
            else:
                note_step(at, line, " ".join(words[1:]))


def play_watch():
    # the image's file mapped as a program's copy of it (the harness finds
    # its header there), and the camera's two values written as the script's
    # sticks play: the left stick moves the point, the right stick's up turns
    # the direction up; held at the idle values until the first step
    image = open(args[0], "rb")
    view = mmap.mmap(image.fileno(), 0, access=mmap.ACCESS_COPY)
    with open(host(script)) as f:
        steps = [(float(words[0]), line, words[1:]) for line, words in script_words(f) if len(words) >= 2 and words[0][0] != "+"]
    began = last = time.time()
    x, up, left, right, made = 1.0, 0.0, 0.0, 0.0, 0
    struct.pack_into("<6f", view, VIEW_AT, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    while time.time() - began < limit:
        now = time.time()
        x, up, last = x + left * (now - last), up + right * 30.0 * (now - last), now
        while made < len(steps) and steps[made][0] <= now - began:
            second, line, words = steps[made]
            if words[0] == "stick" and len(words) == 4:
                if words[1] == "left":
                    left = float(words[3])
                else:
                    right = float(words[3])
            elif words[0] == "release":
                left = right = 0.0
            note_step(second, line, " ".join(words))
            sys.stderr.flush()
            made += 1
        if made:
            r = math.radians(up)
            struct.pack_into("<6f", view, VIEW_AT, x, 2.0, 3.0, math.cos(r), 0.0, math.sin(r))
        time.sleep(0.05)


class FollowedScript:
    # port/runtime's script reader as it follows its file: the lines there at the start, then the whole lines added since

    def __init__(self):
        self.steps, self.offset, self.lines_read, self.previous = [], 0, 0, 0.0
        self.take(self.new_text() or "", None)

    def new_text(self):
        # the whole lines added since the last read, without the last line's end; None when there are none
        with open(host(script)) as f:
            f.seek(self.offset)
            data = f.read()
        if "\n" not in data:
            return None
        whole = data[:data.rindex("\n") + 1]
        self.offset += len(whole)
        return whole[:-1]

    def seconds(self, amount):
        # an amount of time in seconds: a number of them, or "Nr" of the game's reads and "Nt" of its ticks
        return int(amount[:-1]) / READS_A_SECOND if amount[-1] in "rt" else float(amount)

    def take(self, text, read_at):
        # adds the steps of the whole lines TEXT to steps. READ_AT is the run second of this read, None for the first one: a
        # +TIME on the first of the lines counts from it, on the others from the line before
        first, lines = True, text.split("\n")
        for number, words in script_words(lines):
            line = self.lines_read + number
            if words[0].startswith("+"):
                second = (read_at if first and read_at is not None else self.previous) + self.seconds(words[0][1:])
            else:
                second = float(words[0])
            first, self.previous = False, second
            if words[1] == "press":
                hold = self.seconds(words[3]) if len(words) > 3 else 0.5
                self.steps += [Step(second, line, "%s down" % words[2], None), Step(second + hold, line, "%s up" % words[2], None)]
            elif words[1] == "stick":
                x, y = float(words[3]), float(words[4])
                self.steps.append(Step(second, line, "%s stick %.2f %.2f" % (words[2], x, y), (words[2], x, y)))
            else:
                self.steps.append(Step(second, line, words[1], ("release",)))
        self.lines_read += len(lines)


def level_in_memory():
    # (the image's memory with the script globals in it, where in it the count of the tests passed lies)
    image = open(args[0], "rb")
    # (below 4 GB, by Linux's MAP_32BIT, since the harness reads pointers of 32 bits)
    view = mmap.mmap(image.fileno(), 0, flags=mmap.MAP_PRIVATE | 0x40, prot=mmap.PROT_READ | mmap.PROT_WRITE)
    # The pool of the script globals. The map's place of g_hs_global_values has the pointer to the pool's record, and 0x44
    # in the record the pointer to the values. Script global 17 is 0x2174 bytes into them (0x20ec + 8 * 17,
    # port/winplay/player/scripts_read.py), and COUNT is where it lies
    pool_pointer, record, count = 0x3200, 0x3210, 0x33f4
    base = ctypes.addressof(ctypes.c_char.from_buffer(view))
    struct.pack_into("<I", view, pool_pointer, base + record)
    struct.pack_into("<I", view, record + 0x44, base + count - 0x2174)
    return view, count


def play_follow():
    # the script read on every 50 ms, each step made and noted when due; and
    # from FAKE_LEVEL_AT on a level, played from the script's sticks: four
    # look tests (the view up, down, up, down), each passed by the view 15
    # degrees that way, a pushed look stick moving it 900 degrees a second,
    # and counted in the script global 17; then the move stick walks.
    # FAKE_PAD_SEEN gets the steps made, the tests passed, the point and the
    # lines read
    view, count = level_in_memory()
    followed = os.environ.get("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW") == "1"
    began = last = time.time()
    level_at = float(os.environ.get("FAKE_LEVEL_AT", "3"))
    pad = FollowedScript()
    sys.stderr.write("port runtime: gamepad script: %s: %d lines, %d steps; a gamepad in the first port%s\n" % (
        script, pad.lines_read, len(pad.steps), "; the file is followed" if followed else ""))
    sys.stderr.flush()
    made, sticks, next_read = [], {"left": (0.0, 0.0), "right": (0.0, 0.0)}, 0.0
    pitch, x, test = 0.0, 5.0, 0
    struct.pack_into("<6f", view, VIEW_AT, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    while time.time() - began < limit:
        now = time.time()
        dt, last, t = now - last, now, now - began
        if followed and t >= next_read:
            next_read = t + 0.05
            text = pad.new_text()
            if text is not None:
                before = len(pad.steps)
                pad.take(text, t)
                sys.stderr.write("port runtime: gamepad script: %.2f s: %d more steps read (up to line %d)\n" % (
                    t, len(pad.steps) - before, pad.lines_read))
        for step in sorted((s for s in pad.steps if s.second <= t and s not in made), key=lambda s: (s.second, s.line)):
            made.append(step)
            if step.sticks and step.sticks[0] == "release":
                sticks = {"left": (0.0, 0.0), "right": (0.0, 0.0)}
            elif step.sticks:
                stick, across, along = step.sticks
                sticks[stick] = (across, along)
            note_step(t, step.line, step.note)
        sys.stderr.flush()
        ry, ly = sticks["right"][1], sticks["left"][1]
        if t >= level_at:
            pitch = max(-85.0, min(85.0, pitch + ry * 900.0 * dt))
            if test < 4 and pitch * (1, -1, 1, -1)[test] >= 15.0:
                test += 1
                struct.pack_into("<i", view, count, test)
            if test >= 4:
                x += ly * 2.0 * dt
            r = math.radians(pitch)
            struct.pack_into("<6f", view, VIEW_AT, x, 2.0, 3.0, math.cos(r), 0.0, math.sin(r))
        time.sleep(0.02)
    with open(os.environ["FAKE_PAD_SEEN"], "w") as f:
        json.dump({"made": [[round(s.second, 2), s.line, s.note] for s in made], "tests": test, "x": x,
                   "lines read": pad.lines_read}, f)


def play_frames(with_pad):
    # three frames, and WITH_PAD a press of the start button at the first two
    for i, number in enumerate((1, 5, 9)):
        if frame:
            picture(number)
        if with_pad and i < 2:
            note_step(0.5 * i, os.environ.get("FAKE_PAD_LINE", "1"), "start-button " + ("down" if i == 0 else "up"))
        sys.stderr.flush()
        time.sleep(0.7)


def note_files_opened():
    # Wine's lines of the +file channel for a map read and a copy written
    def name(path):
        return 'L"Z:%s"' % path.replace("/", "\\\\")
    sys.stderr.write("0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80\n"
                     % name(host(data) + "/maps/example_level.map"))
    sys.stderr.write("0024:trace:file:OpenFile returning 00000058\n")
    sys.stderr.write("0024:trace:file:OpenFile %s GENERIC_READ GENERIC_WRITE  creation 4 attributes 0x80\n"
                     % name(root + "/z/cache000.map"))
    sys.stderr.write("0024:trace:file:OpenFile returning 0000005C\n")


def end_by_mode():
    # the ends other than the time limit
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
limit = float(os.environ["HALO2_PORT_WINDOWS_SECONDS"])

if mode == "title":
    play_title()
elif mode == "watch" and script:
    play_watch()
elif mode == "follow":
    play_follow()
else:
    if mode == "steps" and script:
        play_steps()
    play_frames(script and mode != "steps")
    if mode == "traced" and "+file" in os.environ.get("WINEDEBUG", ""):
        note_files_opened()
    print("port link: a word of the program's own start")
    sys.stdout.flush()
    end_by_mode()
end_at_limit()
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
        self.source_path = source_tree.sources()[0]
        self.source = os.path.basename(self.source_path)[:-len(".cpp")]

    def env(self, mode="limit", pad_line="1"):
        """The environment for a run of the harness: the stand-ins' settings, and a display, a window and a sound output that
        the harness has to keep from the program. PAD_LINE: the script's line that the gamepad's notes name."""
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
        """Each start of the stand-in Wine but for --version, in order: its "argv", "cwd", "env", and "d", the names in the
        folder of its drive d: with where each link points (None for what is no link). The start that makes the prefix is
        among them: its argv begins with "cmd"."""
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
