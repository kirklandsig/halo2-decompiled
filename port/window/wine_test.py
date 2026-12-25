"""port/window/wine_test.py: the Windows program of the window's test under Wine, with no display. The window's Windows objects
and window_test_windows.c are linked with the runtime's host layer and the port's Windows start-up (import libraries are made
from the export lists of Wine's own DLLs) and run on a desktop of Wine's own that has no display driver, where a window opens,
takes drawing and gives its pixels back. The program ends itself, by a watchdog at the latest; nothing of Wine is ever stopped,
and it runs only in a prefix that needs no update. test.py runs it with --wine."""

import argparse
import concurrent.futures
import fcntl
import os
import pathlib
import pty
import re
import select
import shutil
import struct
import subprocess
import termios
import time

from test_tools import (asked_for, CHANGES, changes_check, CLEARED, demo_module, EVENTS_RE, frame_lines, frame_summary,
    key_states, key_states_differ, KEYS_ALONE, KEYS_REFUSED, keys_scripts, KEYS_TWINS, literal, OUT, RATE_RE,
    ROOM_CASES, ROOT, run, SCRIPT_LINES, state_said, STATE_SETTING, symbols, TEST_MAP, TEST_ROOM, walk_value,
    windows_cc)

# --wine: the Windows test program, the C library DLL it links against,
# the system DLLs its objects import from, its modes, and the status of a
# program the system's Ctrl+C ended (the window's close gives the same)
WINDOWS_TEST = "window_test_windows.c"
WINE_C_LIBRARY = "msvcrt"
# how often a mode is run in all when a check failed while the
# display Wine's programs share read no size, and the test program's line
# for each time it did (wine_checks)
WINE_TRIES = 3
MOMENT_RE = re.compile(r"^MOMENT display ", re.M)
WINE_SYSTEM_LIBRARIES = ("kernel32", "ntdll", "winmm", "user32", "gdi32", "imm32")
WINE_MODES = ("no-display", "frames", "input", "resize", "wide", "scale-auto", "fullscreen-display", "display-fail",
              "display-none", "cut", "script", "filter-linear", "filter-sharp", "vsync", "title", "close", "answer",
              "events", "keys", "changes", "walk", "walk-quarter", "pc", "pc-old", "pc-refused",
              "session-end", "text-window-front", "text-window-owner", "text-window-key", "text-window-late")
# the window's own thread (README.md, "Held
# by its title bar"). The modes above post a message and look at the next
# frame's or read's answer, so they run twice: once with the events taken there,
# by the presenting thread (HALO2_PORT_WINDOW_THREAD=0), and, named with OWN,
# once with the window's own thread, which the test program then waits for
# (PORT_WINDOW_TEST_SETTLE, window_test_windows.c). The held modes run that
# thread with nobody waiting for it, and once more without it, where the old
# stop must show
OWN = "+own"
WINE_MODES += tuple(mode + OWN for mode in WINE_MODES if mode not in ("no-display", "answer"))
# what a held mode is started with (None: nothing set, the thread is there)
HELD_MODES = {"held": None, "held-old": "0", "held-pc": "yes", "close-held": None, "close-held-old": "0", "close-stuck": None}
WINE_MODES += tuple(HELD_MODES)
# the line of the window's own thread and the system's loops, under each
# line of counts
THREAD_RE = re.compile(r"^port window: (the window's own thread|no thread of the window's own): (\d+) messages since the "
                       r"last line, ([\d.]+) ms in them; held by its title bar, a border or its menu (\d+) times so far, "
                       r"([\d.]+) s, (\d+) frames shown meanwhile( \(held now\))?$")
# the pc modes: a map whose bindings show
# the keys two of which share a code, one only European keyboards have,
# the walk key and the wheel
PC_MAP = ("keyboard,pc,a:pause,b:numlock,x:lctrl,y:wheelup,start:key100,dpup:up,"
          "dpdown:key135,dpleft:key104,dpright:key137,back:key115,-lefty:w,+lefty:s,walk:lshift,"
          "rightx:mousex,righty:mousey,lefttrigger:mouseright,righttrigger:mouseleft,platform:Windows,")
WINDOWS_CLOSE_STATUS = 0xC000013A


def coff_exports(tools, dll):
    p = subprocess.run([tools["readobj"], "--coff-exports", dll], capture_output=True, text=True)
    return re.findall(r"^\s*Name: (\S+)$", p.stdout, re.M)


# the start file of a Windows PC's folder (demo.py --windows-folder) under
# Wine's own command interpreter: (name, the data folder given: "data" as
# its argument, "beside" for the maps folder beside the start file, None or
# "empty" for a folder with no maps, the program's PORT_WINDOW_TEST_PLAY,
# more settings, the status, words its output must have, words it must not)
PLAY_LETTERS = "\u00dcbung \u043a\u0430\u0440\u0442\u044b \u65e5\u672c"
PLAY_PAGE = "850"
PLAY_CASES = [
    ("argument", "data", "own on", {"HALO2_PORT_WINDOW_SCALE": "3"}, 0,
     ["open: a stand-in's window", "graphics: Vulkan backend on (a stand-in)", "The game ended by itself.",
      "At the game's title press Escape (start).", "Close the game's window to end", "not this text window",
      "In a game, press Escape first and leave by the last line of the menu that opens."],
     ["the processor did", "stopped at a fault", "nothing: the game", "no Vulkan loader", "To ask for help", "Where to send"]),
    ("beside", "beside", "closed off", {}, WINDOWS_CLOSE_STATUS,
     ["graphics: Vulkan backend off (a stand-in)", "So no graphics card drew it: the processor did",
      "ended by its window's close or by Ctrl+C"], ["The game ended by itself.", "stopped at a fault"]),
    ("fault", "data", "fault on", {}, 3,
     ["The game stopped at a fault: the end of", "start-up values were not found, which every game needs",
      "named default.xbe, beside the maps folder"], ["The game ended by itself.", "the processor did"]),
    ("other", "data", "limit on", {}, 5, ["The game ended with status 5: the end of", "Where to send it: https://"],
     ["The game ended by itself.", "stopped at a fault", "ended by its window's close", "its time was up", "Nothing is"]),
    # the same status in the two cases it has words for: the time a setting
    # gives the game, and a game that was not let start (no window's line)
    ("time", "data", "limit on", {"HALO2_PORT_WINDOWS_SECONDS": "77"}, 5,
     ["The game ended because its time was up. Nothing is broken:", "\n77. Take the setting away"],
     ["ended with status", "ended the game with", "To ask for help", "held back"]),
    ("held-back", "data", "held on", {}, 5,
     ["Windows ended the game with status 5: Windows or a virus scanner did not let it run.", "Nothing is broken.",
      "allow halo2-port.exe", "Double-click check-pc.exe", "To ask for help", "nothing: the game ended before"],
     ["The game ended with status", "its time was up"]),
    ("again", "data", "again on", {}, 0,
     ["cannot be written: a game started from this folder still runs", "the second start's status 2",
      "open: a stand-in's window", "The game ended by itself."], ["nothing: the game", "ended with status"]),
    ("data-lines", "data", "data on", {}, 0,
     ["What is wrong with the folder of the game's files:", "port link: game data: a stand-in's file is cut short",
      "port link: game data: a stand-in's folder is missing", "The game ended by itself."],
     ["the processor did", "stopped at a fault", "nothing: the game"]),
    # a log and a window's line that name a folder with letters outside
    # ASCII, on a console with another code page
    ("data-page", "data", "data page on", {}, 0,
     ["What is wrong with the folder of the game's files:", "open: a stand-in's window in " + PLAY_LETTERS + "\n",
      'port link: game data: there is no maps folder in "%s", a stand-in\'s\n' % PLAY_LETTERS,
      "port link: game data: a stand-in's folder is missing", "graphics: Vulkan backend on (a stand-in)",
      "The game ended by itself."], ["\ufffd", "nothing: the game"]),
    # a line on the folders the game writes in: the program shows it itself
    # (port/runtime/drives.c), the start file waits before the game
    ("drives", "data", "drives on", {}, 0, ["Read the line above first.", "The game starts", "The game ended by itself."],
     ["stopped at a fault", "nothing: the game"]),
    ("second", "data", "second on", {}, 2, ["The game did not start: another copy of it runs with the same folder."],
     ["Read the line above first.", "ended with status", "The game ended by itself."]),
    # a PC without the decoder of the game's music (port/sound/music.c)
    ("music", "data", "music on", {}, 0, ["What drew the game:", "an N in its name", "The game ended by itself."],
     ["stopped at a fault", "nothing: the game"]),
    ("music-piece", "data", "piece on", {}, 0, ["What drew the game:", "an N in its name", "The game ended by itself."],
     ["stopped at a fault", "nothing: the game"]),
    ("no-data", None, "own on", {}, 2, ["Drag the folder that holds the game's own maps folder"],
     ["The game starts", "ended by itself"]),
    ("no-image", "unpacked", "own on", {}, 2, ["is not beside this file.", "unpack the whole ZIP file into a folder"],
     ["The game starts", "ended by itself", "Drag the folder"]),
    ("a-file", "file", "own on", {}, 2, ["is no folder: give the folder", "A disc image has to be unpacked"],
     ["The game starts", "ended by itself", "There is no maps folder"]),
    ("no-maps", "empty", "own on", {}, 2, ["There is no maps folder in"], ["The game starts", "ended by itself"]),
]
# what the start file says of the data's folder, and only when the game's
# log has a line on it (the data-lines case)
PLAY_DATA_WORDS = "What is wrong with the folder of the game's files"
# and of its music, only when the log says that it was silent
# (the music case)
PLAY_MUSIC_WORDS = "The game's music was silent: this Windows has no decoder for it."
# a cause the start file knows, and its request for the report, which comes
# after it (the fault case)
PLAY_CAUSE_WORDS = "The physics library's start-up values were not found"
PLAY_HELP_WORDS = "To ask for help, double-click make-report.cmd in this folder and send report.txt,"
# what the command interpreter says of a line it cannot read, Wine's and
# Windows's: a bracket in what an "if" echoes, for one
PLAY_COMPLAINTS = ["Syntax error", "unexpected at this time", "is not recognized as an internal"]


def on_terminal(command, env, folder=ROOT, seconds=120):
    """what a command shows on a terminal 240 columns wide, which Wine gives
    the program as its console; without the terminal's own codes (Wine
    writes the letters of the locale, so that must be a UTF-8 one)"""
    ours, theirs = pty.openpty()
    fcntl.ioctl(theirs, termios.TIOCSWINSZ, struct.pack("HHHH", 60, 240, 0, 0))
    p = subprocess.Popen(command, cwd=folder, env=env, stdin=theirs, stdout=theirs, stderr=theirs, start_new_session=True)
    os.close(theirs)
    shown, end = b"", time.monotonic() + seconds
    while time.monotonic() < end:
        if select.select([ours], [], [], 0.5)[0]:
            try:
                more = os.read(ours, 65536)
            except OSError:
                break  # the terminal's last user has gone
            if not more:
                break
            shown += more
        elif p.poll() is not None:
            break
    os.close(ours)
    try:
        p.wait(10)
    except subprocess.TimeoutExpired:
        pass  # nothing here stops a Wine process; its checks fail
    return re.sub(r"\x1b\[[?0-9;]*[A-Za-z]|\r", "", shown.decode("utf-8", "replace"))


# folders with odd names dropped on the start
# file. The Explorer gives a name with a space in quotation marks and any
# other name bare, and the command interpreter reads the signs in it itself:
# (case, the data folder's name, the name of the game's own folder). A name
# that has "&mark" in it would start mark.cmd, which leaves a file
PLAY_FOLDER = "play (1) x86"
PLAY_NAMES = [
    ("plain", "plain", PLAY_FOLDER), ("and", "copy&mark", PLAY_FOLDER), ("and-space", "copy & mark (1)", PLAY_FOLDER),
    ("percent", "100%OS%", PLAY_FOLDER), ("percent-space", "50% %OS% off", PLAY_FOLDER), ("carets", "a^^b^&mark", PLAY_FOLDER),
    ("exclaims", "a !OS! ^b", PLAY_FOLDER), ("round", "a)b(c!", PLAY_FOLDER), ("comma", "a,b;c=d", PLAY_FOLDER),
    ("others", "it's~#@{}[]+$`", PLAY_FOLDER), ("front-space", " front", PLAY_FOLDER),
    ("letters", PLAY_LETTERS.replace(" ", "&"), PLAY_FOLDER), ("long", "L" * 120 + "/" + "M" * 120, PLAY_FOLDER),
    ("own", "data", "play&mark^1!"), ("own-space", "data", "play & mark ^1! (50) " + PLAY_LETTERS),
]


def play_run(wine, command, folder, env):
    """one start of the start file, from its own folder (Wine's messages
    go nowhere)"""
    subprocess.run([wine, "cmd", "/c", command], cwd=folder, env=env, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def play_text(file):
    return file.read_text(encoding="utf-8", errors="replace").replace("\r", "") if file.exists() else ""


def play_settings(text):
    return dict(line[len("PLAY "):].split("=", 1) for line in text.splitlines() if line.startswith("PLAY "))


def play_case(wine, exe, out, windows_path, base, start, demo, case):
    """one of PLAY_CASES, in folders of its own: (its checks, its log)"""
    name, given, how, settings, want, has, has_not = case
    on_console = name == "data-page"
    top = out / ("play-" + name)
    folder = top / "play (apart) x86"
    data, empty, disc = top / "play data (1)", top / "play empty", top / "play disc (1).iso"
    folder.mkdir(parents=True)
    (folder / demo.WINDOWS_START).write_bytes(start.encode("ascii"))
    if given != "unpacked":
        shutil.copyfile(str(exe), str(folder / demo.WINDOWS_PROGRAM))
    if given == "beside":
        (folder / "maps").mkdir()
    (data / "maps").mkdir(parents=True)
    empty.mkdir()
    disc.write_bytes(b"a stand-in")
    # the case on another code page runs on a console, since what a player
    # reads there depends on the console's page (a file would hold the same
    # bytes with any)
    argument = {"data": data, "empty": empty, "file": disc}.get(given)
    lines = ["@echo off", 'set "PORT_WINDOW_TEST_PLAY=%s"' % how]
    lines += ['set "%s=%s"' % pair for pair in settings.items()]
    if on_console:
        lines += ["chcp %s > nul" % PLAY_PAGE, "chcp > page-before.txt"]
    lines += ['call "%s"%s < nul%s' % (windows_path(folder / demo.WINDOWS_START),
                                       ' "%s"' % windows_path(argument) if argument else "",
                                       "" if on_console else " > screen.txt 2>&1"),
              "echo status %errorlevel% > status.txt"]
    if on_console:
        lines += ["chcp > page-after.txt"]
    (top / "start.cmd").write_text("\r\n".join(lines) + "\r\n")
    if on_console:
        (top / "screen.txt").write_text(on_terminal([wine, "cmd", "/c", windows_path(top / "start.cmd")],
                                                    dict(base, TERM="xterm", LC_ALL="C.UTF-8"), top), encoding="utf-8")
    else:
        play_run(wine, "start.cmd", top, base)
    has_not = has_not + PLAY_COMPLAINTS
    if name not in ("data-lines", "data-page"):
        has_not = has_not + [PLAY_DATA_WORDS]
    if name.startswith("music"):
        has = has + [PLAY_MUSIC_WORDS]
    else:
        has_not = has_not + [PLAY_MUSIC_WORDS]
    screen, output, end = play_text(top / "screen.txt"), play_text(folder / "output.txt"), play_text(top / "status.txt")
    m = re.search(r"status (-?\d+)", end)
    status = int(m.group(1)) & 0xffffffff if m else None
    ran = {} if want == 2 and name != "second" else {
        "HALO2_PORT_DRIVE_D": windows_path(data if given == "data" else folder),
        "HALO2_PORT_ROOT": windows_path(folder / "drives"), "HALO2_PORT_GRAPHICS": "vulkan",
        "HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_SCALE": settings.get("HALO2_PORT_WINDOW_SCALE", "auto"),
        "HALO2_PORT_WINDOW_TITLE_RATE": "0"}
    got = play_settings(output)
    # (what a second start said is among the first one's output)
    said = screen + output
    lacking = [words for words in has if words not in said] + \
        ["not: " + words for words in has_not if words in said] + \
        ["%s=%s" % (key, got.get(key)) for key in sorted(set(ran) | set(got)) if ran.get(key) != got.get(key)]
    # a cause the start file knows stands before its request for the log: a
    # player who puts it right has nothing to send
    if name == "fault" and not -1 < screen.find(PLAY_CAUSE_WORDS) < screen.find(PLAY_HELP_WORDS):
        lacking.append("the cause before the request for the log")
    checks = [("PASS" if status == want and not lacking else "FAIL", "windows",
               "play %s: the start file of a Windows PC's folder, by Wine's command interpreter: %s, status "
               "%s%s" % (name, "the game given its settings (the data's folder, the drives beside it, a "
                         "setting made before kept) and the player told how it ended" if ran else
                         "the game not started and the player told what to give",
                         "0x%X" % status if status is not None else "none",
                         " (wrong: %s)" % "; ".join(lacking) if lacking else ""))]
    if on_console:
        pages = [(re.findall(r"\d+", play_text(top / ("page-%s.txt" % when))) or ["none"])[0] for when in ("before", "after")]
        checks.append(("PASS" if pages == [PLAY_PAGE] * 2 else "FAIL", "windows",
                       "play data-page: the console's code page is %s before the start file and the same after it "
                       "(%s, %s)" % (PLAY_PAGE, pages[0], pages[1])))
    return checks, "$ (under Wine) play.cmd, %s\n%s%s%s" % (name, screen, output, end)


def play_drop(wine, exe, out, windows_path, base, start, demo, case):
    """one of PLAY_NAMES: the folder dropped on the start file, with the
    command line the Explorer makes. Windows's interpreter keeps that line
    in CMDCMDLINE; Wine's does not, so the test gives it in the environment"""
    name, data_name, own_name = case
    top = out / ("play-drop-" + name)
    folder, data = top / own_name, top / data_name
    folder.mkdir(parents=True)
    (data / "maps").mkdir(parents=True)
    shutil.copyfile(str(exe), str(folder / demo.WINDOWS_PROGRAM))
    (folder / demo.WINDOWS_START).write_bytes(start.encode("ascii"))
    (top / "mark.cmd").write_text("@echo started> mark.txt\r\n")
    (top / "start.cmd").write_text("@setlocal enabledelayedexpansion\r\n@cmd /c !PLAY_LINE! < nul > screen.txt 2>&1\r\n"
                                   "@echo status !errorlevel! > status.txt\r\n")
    given = windows_path(data)
    line = '""%s" %s"' % (windows_path(folder / demo.WINDOWS_START), '"%s"' % given if " " in given else given)
    play_run(wine, "start.cmd", top, dict(base, LC_ALL="C.UTF-8", PORT_WINDOW_TEST_PLAY="own on", PLAY_LINE=line,
                                          CMDCMDLINE="C:\\windows\\system32\\cmd.exe /c " + line))
    screen, output, end = play_text(top / "screen.txt"), play_text(folder / "output.txt"), play_text(top / "status.txt")
    got = play_settings(output)
    wrong = ["%s=%s" % (key, got.get(key)) for key, value in (
        ("HALO2_PORT_DRIVE_D", given), ("HALO2_PORT_ROOT", windows_path(folder / "drives"))) if got.get(key) != value]
    if (top / "mark.txt").exists() or "recognize" in screen:
        wrong.append("what stands behind a sign in the name was started as a command")
    if not re.search(r"status 0\b", end):
        wrong.append(end.strip() or "no status")
    return [("PASS" if not wrong else "FAIL", "windows", "play drop %s: a folder dropped on the start file, its name %s, "
             "%d letters with its path, the game's own folder %s: the game gets both names whole and no part of one is "
             "started as a command%s" % (name, ascii(data_name if len(data_name) < 40 else data_name[:8] + "..."),
                                         len(given), ascii(own_name), " (wrong: %s)" % "; ".join(wrong) if wrong else ""))], \
        "$ (under Wine) a folder dropped on play.cmd, %s\n%s%s%s" % (name, screen, output, end)


def play_checks(wine, exe, out, windows_path, env, log, notes):
    """the start file demo.py --windows-folder writes, run by Wine's command
    interpreter from a folder whose name has a space and parentheses, with
    the Windows test program in the game's place (its play_stand_in): what
    it sets for the game, and what it tells the player; and folders with odd
    names dropped on it. Each case has folders of its own, so they run side
    by side"""
    demo = demo_module()
    cases, names = PLAY_CASES, PLAY_NAMES
    start, _ = demo.windows_texts({"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_WINDOW_SCALE": "auto",
                                   "HALO2_PORT_WINDOW_TITLE_RATE": "0"})
    if not hasattr(demo, "DATA_LINE"):
        cases = [case for case in cases if case[0] not in ("data-lines", "data-page")]
        notes.append("play data-lines, data-page: this tree's start file says nothing of the data's folder: "
                     "not checked")
    if not hasattr(demo, "DRIVES_LINE"):
        cases = [case for case in cases if case[0] not in ("drives", "second")]
        notes.append("play drives, second: this tree's start file has no words on the folders the game writes in: "
                     "not checked")
    if "goto noimage" not in start:
        cases = [case[:5] + ([words for words in case[5] if "press Escape" not in words],) + case[6:] for case in cases
                 if case[0] not in ("no-image", "a-file")]
        notes.append("play no-image, a-file and the title's keys: this tree's start file has no words on them: "
                     "not checked")
    if "CMDCMDLINE" not in start:
        names = []
        notes.append("play drop: this tree's start file does not read a dropped folder's whole name: "
                     "not checked")
    base = dict((name, value) for name, value in env.items() if not name.startswith("HALO2_PORT_"))
    checks = []
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        runs = [pool.submit(play_case, wine, exe, out, windows_path, base, start, demo, case) for case in cases]
        runs += [pool.submit(play_drop, wine, exe, out, windows_path, base, start, demo, case) for case in names]
        for one in runs:
            result, text = one.result()
            checks += result
            log.append(text)
    return checks


def wine_objects(probe, win_objs, out, log):
    """the Windows test's objects: the window's, the test's own, the runtime's host layer and the port's start-up: (objects,
    or None; what went wrong)"""
    host_cc = literal(ROOT / "port" / "runtime" / "test.py", "WINDOWS_CC")
    objects = list(win_objs)
    jobs = [(windows_cc(probe), "port/window/" + WINDOWS_TEST),
            (host_cc, "port/runtime/host_windows.c"),
            (probe.WINDOWS_START_CC, probe.WINDOWS_START),
            (probe.WINDOWS_START_CC, probe.WINDOWS_START_LIBRARY[WINE_C_LIBRARY])]
    for cc, src in jobs:
        obj = out / (pathlib.Path(src).stem + ".obj")
        p = run(cc + ["-c", src, "-o", str(obj)], log)
        if p.returncode != 0:
            return None, "%s did not compile for Windows: %s" % (src, p.stderr.strip()[-800:])
        objects.append(str(obj))
    return objects, None


def wine_libraries(tools, dll_dir, objects, out, log):
    """import libraries from the DLLs' export lists; a name the objects call
    with its argument bytes (_Name@N) carries them in the library too: (libraries, or None; what went wrong)"""
    defined = {s for obj in objects for s in symbols(obj, False)}
    wanted = {s for obj in objects for s in symbols(obj, True)} - defined
    libraries = []
    for name in (WINE_C_LIBRARY,) + WINE_SYSTEM_LIBRARIES:
        exports = coff_exports(tools, os.path.join(dll_dir, name + ".dll"))
        sized = {}
        for s in wanted:
            m = re.match(r"^(?:__imp_)?_(\w+)@(\d+)$", s)
            if m and m.group(1) in exports:
                sized[m.group(1)] = m.group(2)
        definition = out / (name + ".def")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (
            name, "\n".join("%s@%s" % (e, sized[e]) if e in sized else e for e in exports)))
        library = out / (name + ".lib")
        p = run([tools["dlltool"], "-m", "i386", "-k", "-d", str(definition), "-l", str(library), "-D", name + ".dll"],
                log)
        if p.returncode != 0:
            return None, "no import library for %s.dll" % name
        libraries.append(str(library))
    return libraries, None


def windows_path(path):
    """a path as a program under Wine writes it"""
    return "Z:" + str(path).replace("/", "\\")


def wine_link(tools, probe, exe, objects, libraries, log):
    """one Windows program, linked"""
    return run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + probe.WINDOWS_ENTRY,
                "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/OUT:" + str(exe)] + objects + libraries, log)


def wine_environment():
    """what every program under Wine is started with: no display, and a window of twice the frame's size"""
    env = {name: value for name, value in os.environ.items() if name not in CLEARED and not name.startswith("HALO2_PORT_WINDOW")}
    env.update(WINEDEBUG="-all", LC_ALL="C", HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_SCALE="2",
               HALO2_PORT_GAMEPADS="0")
    assert "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env
    return env


def wine_alone(probe, tools, objects, libraries, wine, out, env, log):
    """the programs without a window: the watch on the program's addresses
    with the system's own calls for them, and the map of keys"""
    checks, alone = [], {}
    for test, tested in ((TEST_ROOM, "window_room"), (TEST_MAP, "window_map")):
        obj = out / (pathlib.Path(test).stem + ".obj")
        alone[test] = obj.with_suffix(".exe")
        p = run(windows_cc(probe) + ["-c", "port/window/" + test, "-o", str(obj)], log)
        if p.returncode == 0:
            p = wine_link(tools, probe, alone[test], [str(obj)] + [o for o in objects if pathlib.Path(o).stem == tested] +
                          objects[-3:], libraries, log)
        if p.returncode != 0 or not alone[test].exists():
            checks.append(("FAIL", "windows", "%s did not build for Windows: %s" % (test, (p.stdout + p.stderr).strip()[-800:])))
    if alone[TEST_ROOM].exists() and asked_for("windows-room"):
        checks += wine_room(wine, alone[TEST_ROOM], out, env, log)
    if alone[TEST_MAP].exists() and asked_for("windows-map"):
        p = run([wine, windows_path(alone[TEST_MAP]), windows_path(out / "map.txt")], log, env=env)
        checks += [(state, "windows", "map: " + what) for state, what in re.findall(r"^(PASS|FAIL) map (.*?)\r?$", p.stdout, re.M)]
        checks.append(("PASS" if re.search(r"^done 0\r?$", p.stdout, re.M) else "FAIL", "windows",
                       "map: the program ends by itself, every check passed"))
    return checks


def wine_room(wine, room_exe, out, env, log):
    """every case of the watch on the program's addresses, each a program, started by one command file"""
    checks = []
    batch = out / "room.bat"
    batch.write_text("@echo off\r\n" + "".join(
        'set "HALO2_PORT_WINDOW_ROOM=%s"\r\nset "HALO2_PORT_WINDOW_CLOSE=%s"\r\n"%s" %s > "%s" 2> "%s"\r\n' % (
            setting, "now" if case == "close-now" else "", windows_path(room_exe), case, windows_path(out / ("room-%s.out" % case)),
            windows_path(out / ("room-%s.err" % case))) for case, setting in ROOM_CASES))
    run([wine, "cmd", "/c", windows_path(batch)], log, env=env)
    for case, _ in ROOM_CASES:
        said = out / ("room-%s.out" % case)
        text = said.read_text(errors="replace") if said.exists() else ""
        log.append("windows room %s:\n%s" % (case, text))
        for state, what in re.findall(r"^(PASS|FAIL) room (.*?)\r?$", text, re.M):
            checks.append((state, "windows", "room %s: %s" % (case, what)))
        checks.append(("PASS" if re.search(r"^done 0\r?$", text, re.M) else "FAIL", "windows",
                       "room %s: the program ends by itself, every check passed" % case))
    return checks


# ---- a mode of the Windows test: what is read out of its run ----

class WineResult:
    """a mode's run: the lines of the test's own results (text), what the window said on the standard error (said, lines),
    the program's status (none: it gave none), and where its files lie"""

    def __init__(self, mode, text, said, status, out, notes, linux_done):
        self.mode, self.text, self.said, self.status, self.out = mode, text, said, status, out
        self.lines, self.notes, self.linux_done = said.splitlines(), notes, linux_done


def wine_session_end(r):
    """the program's own end, as at the close; its exit-time check
    must be there"""
    checks = []
    text, status = r.text, r.status
    ended = status == WINDOWS_CLOSE_STATUS and "the program ended before the answer" not in text and \
        "PASS session at the end of the session" in text
    checks.append(("PASS" if ended else "FAIL", "windows",
                   "session-end: the program ends within the message, its exit-time functions run, with the "
                   "close's status (status %s)" % ("0x%X" % status if status is not None else "none")))
    return checks


def wine_close(r):
    """the close's status and its line, and the test's checks made at the exit"""
    checks = []
    mode, text, status = r.mode, r.text, r.status
    closed = status == WINDOWS_CLOSE_STATUS and "the program ended at the close" not in text
    checks.append(("PASS" if closed else "FAIL", "windows",
                   "%s: the program ends with the status the system's Ctrl+C gives, 0x%X (status %s)"
                   % (mode, WINDOWS_CLOSE_STATUS, "0x%X" % status if status is not None else "none")))
    said = sum("the window was closed" in line for line in r.lines)
    checks.append(("PASS" if said == 1 else "FAIL", "windows",
                   "%s: one line says the window was closed" % mode))
    # the test's exit-time checks (the window hidden, the mouse let
    # go, nothing held; with a thread that stands still the time alone): made
    # at the exit the close started, so they must all be there
    wanted = 1 if mode == "close-stuck" else 3
    at_exit = sum(bool(re.match(r"^(PASS|FAIL) close at the exit after the close: ", line))
                  for line in text.splitlines())
    checks.append(("PASS" if at_exit == wanted else "FAIL", "windows",
                   "%s: the test's checks at the exit the close started were made (%d)" % (mode, at_exit)))
    return checks


def wine_own_end(r):
    """the modes that go on to their last check"""
    checks = []
    mode, text, status = r.mode, r.text, r.status
    checks.append(("PASS" if status == 0 and "\ndone 0" in "\n" + text else "FAIL", "windows",
                   "%s: the program ends by itself, every check passed (status %s)" % (mode, status)))
    return checks


def wine_frames(r):
    """the lines of counts: the frame rate, and each line's frame"""
    checks = []
    rates = [(int(m.group(1)), float(m.group(2)), int(m.group(3)))
             for m in map(RATE_RE.match, r.lines) if m]
    checks.append(("PASS" if [(total, last) for total, _, last in rates] == [(50, 50), (100, 50)] and
                   all(0 < rate < 1e5 for _, rate, _ in rates) else "FAIL", "windows",
                   "frames: with HALO2_PORT_WINDOW_COUNTS=50 the lines of counts give the frames a second "
                   "over each 50 frames by the Windows clock (%s)" % (
                       ", ".join("%.2f" % rate for _, rate, _ in rates) or "no line")))
    # frames 50 and 100 are the test's 160 x 120 frame of seed 31
    # (window_test_windows.c, make_frame): its numbers worked out here
    lit, total = frame_summary(160, 120, lambda x, y: ((x + 31) & 255, (y * 3 + 31) & 255, (x * 5 + y * 7) & 255))
    frames = frame_lines(r.lines)
    checks.append(("PASS" if [line[0] for line in frames] == [50, 100] and
                   all(line[2:] == (160, 120, lit, 160 * 120, total) for line in frames) and
                   0 <= frames[0][1] <= frames[1][1] else "FAIL", "windows",
                   "frames: each line of counts tells its frame: the number, the seconds since the window "
                   "opened, 160 x 120, and this script's own count of pixels not black and checksum for "
                   "the test's frame (%s)" % (", ".join(
                       "frame %d at %.2f s: %d not black, %08x" % (line[0], line[1], line[4], line[6])
                       for line in frames) or "no line")))
    return checks


def wine_held(r):
    """the line of the window's thread and the system's loops under
    each line of counts; a word that is neither 0 nor 1 said so"""
    checks = []
    mode = r.mode
    told = [m for m in map(THREAD_RE.match, r.lines) if m]
    counts = sum(" frames shown (" in line for line in r.lines)
    who = "no thread of the window's own" if mode == "held-old" else "the window's own thread"
    loops = 4 if mode == "held-old" else 5
    checks.append(("PASS" if told and (mode == "held-old" or len(told) == counts) and
                   all(m.group(1) == who for m in told) and
                   int(told[-1].group(4)) in (loops - 1, loops) and
                   (sum(int(m.group(2)) for m in told) > 0) == (mode != "held-old") else "FAIL", "windows",
                   "%s: with HALO2_PORT_WINDOW_COUNTS=50 a line under the counts names %s, its messages and the "
                   "times the window was held (%d lines; the last: %s)" % (
                       mode, who, len(told), told[-1].group(0)[len("port window: "):] if told else "none")))
    said = sum("HALO2_PORT_WINDOW_THREAD is not 0 or 1; the window has a thread of its own" in line
               for line in r.lines)
    checks.append(("PASS" if said == (mode == "held-pc") else "FAIL", "windows",
                   "%s: %s" % (mode, "HALO2_PORT_WINDOW_THREAD=yes is told in one line" if mode == "held-pc"
                               else "no line about HALO2_PORT_WINDOW_THREAD")))
    return checks


def wine_no_display(r):
    """one line says that there is no window"""
    checks = []
    lines = [line for line in r.lines if line.startswith("port window: ")]
    checks.append(("PASS" if len(lines) == 1 and "no display" in lines[0] else "FAIL", "windows",
                   "no-display: one line on the standard error says so (%d)" % len(lines)))
    return checks


def wine_state_file(r):
    """the file that tells a script whether there is a window"""
    checks = []
    mode = r.mode
    lines = [line for line in r.lines if line.startswith("port window: ")]
    ok, said = state_said(r.out / (mode + ".state"), lines, "open" if mode == "frames" else "none")
    checks.append(("PASS" if ok else "FAIL", "windows",
                   "%s: the state file (%s, by its Windows path) holds one line, %s (%s)" % (
                       mode, STATE_SETTING, "\"open: \" and the opening line's words" if mode == "frames" else
                       "\"none: \" and the window's own words for why", said.strip()[:90])))
    return checks


def wine_display_none(r):
    """a display that never reads a size"""
    checks = []
    said = sum("full screen cannot be had here" in line for line in r.lines)
    checks.append(("PASS" if said == 1 and "as the display's free room is not known" in r.said else "FAIL",
                   "windows", "display-none: the opening line says the free room is not known, and one "
                              "line says full screen cannot be had (%d)" % said))
    return checks


def wine_cut(r):
    """a size that the system cut is asked for again, and that is said once"""
    checks = []
    said = sum("the system cut the window's size while the display read no size" in line
               for line in r.lines)
    checks.append(("PASS" if said == 1 else "FAIL", "windows",
                   "cut: one line on the standard error says the window asked for its size again (%d)" % said))
    return checks


def wine_filter(r):
    """the opening line names the picture's filter"""
    checks = []
    mode = r.mode
    word = mode[len("filter-"):]
    checks.append(("PASS" if sum(("system's own window calls, filter %s;" % word) in line
                                 for line in r.lines) == 1 else "FAIL", "windows",
                   "%s: the opening line names the filter" % mode))
    return checks


def wine_vsync(r):
    """the system's calls add no wait: one line says so, the opening
    line names none, and the counts give no waiting time"""
    checks = []
    lines = [line for line in r.lines if line.startswith("port window: ")]
    said = [line for line in lines if "the system's own window calls add no wait for the display's refresh"
            in line]
    opening = [line for line in lines if "keyboard and mouse map" in line]
    counts = [line for line in lines if " frames shown (" in line]
    checks.append(("PASS" if len(said) == 1 and len(opening) == 1 and "refresh" not in opening[0] and
                   len(counts) == 2 and all(line.endswith("; of the showing, the hand-over that waits for "
                                                          "the display's refresh 0.000 ms a frame")
                                            for line in counts)
                   else "FAIL", "windows",
                   "vsync: with HALO2_PORT_WINDOW_VSYNC=1 one line says the system's own calls add no wait "
                   "for the display's refresh, the opening line names none, and the two lines of counts "
                   "give no time waiting (%d, %d)" % (len(said), len(counts))))
    return checks


def wine_title(r):
    """the opening line names the rate in the title, and no line says
    the system lacks the call that sets it"""
    checks = []
    lines = [line for line in r.lines if line.startswith("port window: ")]
    opening = [line for line in lines if "keyboard and mouse map" in line]
    checks.append(("PASS" if len(opening) == 1 and
                   "the system's own window calls, the game's frame rate in its title; keyboard and mouse "
                   "map" in opening[0] and not any("call to set the window's title" in line for line in lines)
                   else "FAIL", "windows", "title: the opening line names the frame rate in the title, and "
                                           "no line says the system lacks the call that sets it"))
    return checks


def wine_events(r):
    """the line of the events by part beside each line of
    counts, each counting the 40 frames' takings"""
    checks = []
    counts = [line for line in r.lines if " frames shown (" in line]
    parts = [m for m in map(EVENTS_RE.match, r.lines) if m]
    checks.append(("PASS" if len(counts) >= 2 and len(parts) == len(counts) and
                   all(int(m.group(1)) + int(m.group(2)) == 40 for m in parts) and
                   int(parts[0].group(2)) > 0 else "FAIL", "windows",
                   "events: with HALO2_PORT_WINDOW_COUNTS=40 a line of the events by part follows each line "
                   "of counts, each counting the 40 frames' takings and those left to the next read, and the "
                   "first, in the game's rhythm, has frames left to the read (%d lines; the first %s)" % (
                       len(parts), "%s and %s" % parts[0].group(1, 2) if parts else "none")))
    return checks


def wine_keys(r):
    """the Windows program's reads of the key script
    against the Linux program's (window_test.cpp's keys mode, there
    equal read for read to the runtime's scripted gamepad)"""
    checks = []
    mode, text = r.mode, r.text
    steps = len(KEYS_TWINS) + len(KEYS_ALONE)
    lines = [line for line in r.lines if line.startswith("port window: key script: ")]
    checks.append(("PASS" if "port window: key script: %d steps read, %d lines left out" % (
        steps, len(KEYS_REFUSED)) in lines and
                   any("the last step is made (%d steps)" % steps in line for line in lines) else "FAIL",
                   "windows", "%s: the window's lines give the script's %d steps, the %d lines left out "
                   "and the last step made" % (mode, steps, len(KEYS_REFUSED))))
    theirs, after = key_states(text)
    r.linux_done.wait()  # that run is made beside these
    native = OUT / "keys-dummy.out"
    ours = key_states(native.read_text(errors="replace"))[0] if native.exists() else []
    if not ours:
        r.notes.append("windows under Wine, %s: no Linux run of the keys mode to compare with (no window "
                     "library on this host); the Windows program's %d reads not compared" % (mode, len(theirs)))
    else:
        differ = key_states_differ(ours, theirs)
        checks.append(("PASS" if differ is None and len(theirs) >= 150 else "FAIL", "windows",
                       "%s: the Windows program's reads of the key script, through the system's own calls, "
                       "give the states the Linux program's reads give, read for read, up to the last step "
                       "timed on the reads (%d reads; %s)" % (
                           mode, len(theirs), differ or "none differs")))
    held = [state for state in after if state[1] != "0" * 16 or state[0] != "0000"]
    checks.append(("PASS" if held and all(state[1] == "00ff000000000000" and state[0] == "0000"
                                          for state in held) else "FAIL", "windows",
                   "%s: the press timed and held in seconds after them: B, for some reads (%d)" % (
                       mode, len(held))))
    return checks


def wine_changes(r):
    """a player's line of changes to the map, with a slip"""
    return [changes_check(r.lines, "windows")]


def wine_script(r):
    """a gamepad script keeps its port"""
    checks = []
    checks.append(("PASS" if "as a gamepad in port 1 (port 0 left to the gamepad script)" in r.said
                   else "FAIL", "windows", "script: the opening line says the window's port and the one "
                                           "left to the script"))
    return checks


# what is read out of the modes beside their results and their status, by the mode's name
WINE_READS = {"frames": (wine_frames, wine_state_file), "no-display": (wine_no_display, wine_state_file),
              "display-none": (wine_display_none,), "cut": (wine_cut,), "filter-linear": (wine_filter,),
              "filter-sharp": (wine_filter,), "vsync": (wine_vsync,), "title": (wine_title,), "events": (wine_events,),
              "keys": (wine_keys,), "changes": (wine_changes,), "script": (wine_script,), "held": (wine_held,),
              "held-old": (wine_held,), "held-pc": (wine_held,)}
WINE_CLOSES = ("close", "close-held", "close-held-old", "close-stuck")


class WineModes:
    """the modes of the Windows test under Wine, one after another: each a program on a desktop of Wine's own"""

    def __init__(self, wine, exe, out, env, log, linux_done):
        self.wine, self.exe, self.out, self.env, self.log, self.linux_done = wine, exe, out, env, log, linux_done
        self.checks, self.notes, self.desktop = [], [], "port-window-test-%d" % os.getpid()

    @staticmethod
    def words(mode):
        """the test program's own word for a mode, and what comes after its results' file"""
        if mode.startswith("walk"):
            # the walk key at the default half, and at a quarter
            # by the setting; the value a held key must then give
            return "walk", " %d" % walk_value(0.25 if mode == "walk-quarter" else 0.5)
        if mode.startswith("text-window-"):
            # how the text window comes in front
            return "text-window", " " + mode[len("text-window-"):]
        if mode in HELD_MODES and mode != "close-stuck":
            return ("close", " held") if mode.startswith("close") else ("held", " pc" if mode == "held-pc" else "")
        # filter-linear and filter-sharp: the program's filter mode with
        # that word; vsync: its frames mode with the wait asked for
        return "filter" if mode.startswith("filter-") else "frames" if mode == "vsync" else mode, ""

    def settings(self, mode, own):
        """the settings a mode is started with; own: with the window's own thread"""
        def script(name, text):
            (self.out / name).write_text(text)
            return windows_path(self.out / name)
        more = {}
        if mode.startswith("filter-"):
            more = {"HALO2_PORT_WINDOW_FILTER": mode[len("filter-"):]}
        elif mode == "wide":
            more = {"HALO2_PORT_WIDESCREEN": "1", "HALO2_PORT_WINDOW_SCALE": "3"}
        elif mode in ("scale-auto", "display-fail", "display-none"):
            more = {"HALO2_PORT_WINDOW_SCALE": "auto"}
        elif mode in ("title", "answer"):
            more = {"HALO2_PORT_WINDOW_TITLE_RATE": "1"}
        elif mode == "events":
            # the title's rate on, a line of counts every 40 frames
            more = {"HALO2_PORT_WINDOW_TITLE_RATE": "1", "HALO2_PORT_WINDOW_COUNTS": "40"}
        elif mode == "frames" or mode in HELD_MODES:
            # (frames: 103 of them, with a line of counts every 50, the frame rate
            # by the Windows clock)
            more = {"HALO2_PORT_WINDOW_COUNTS": "50"}
        elif mode == "vsync":
            more = {"HALO2_PORT_WINDOW_COUNTS": "50", "HALO2_PORT_WINDOW_VSYNC": "1"}
        elif mode == "script":
            more = {"HALO2_PORT_GAMEPAD_SCRIPT": script("gamepad-script.txt", SCRIPT_LINES)}
        elif mode in ("pc", "pc-old", "pc-refused"):
            more = {"HALO2_PORT_WINDOW_MAP": PC_MAP}
        elif mode == "changes":
            more = {"HALO2_PORT_WINDOW_MAP": CHANGES}
        elif mode == "walk-quarter":
            more = {"HALO2_PORT_WINDOW_WALK": "0.25"}
        elif mode == "keys":
            # the key script the Linux test runs, by its Windows path
            more = {"HALO2_PORT_WINDOW_KEY_SCRIPT": script("keys-key-script.txt", keys_scripts()[1])}
        if mode in ("frames", "no-display"):
            # the window's state at the first frame, in a file
            # named by its Windows path
            (self.out / (mode + ".state")).unlink(missing_ok=True)
            more[STATE_SETTING] = windows_path(self.out / (mode + ".state"))
        if own:
            more["PORT_WINDOW_TEST_SETTLE"] = "1"
        thread = HELD_MODES[mode] if mode in HELD_MODES else None if own else "0"
        return dict(self.env, **more, **({"HALO2_PORT_WINDOW_THREAD": thread} if thread else {}))

    def start(self, given, where):
        """starts one mode of the Windows test under Wine; the program ends
        itself (its watchdog at the latest), it is waited for, never stopped"""
        own = given.endswith(OWN)
        mode = given[:-len(OWN)] if own else given
        file = lambda end: self.out / (given + end)
        word, more = self.words(mode)
        file(".bat").write_text('@echo off\r\n"%s" %s "%s"%s 2> "%s"\r\necho status %%errorlevel%% > "%s"\r\n' % (
            windows_path(self.exe), word, windows_path(file(".out")), more, windows_path(file(".err")),
            windows_path(file(".status"))))
        cmd = [self.wine] + where + ["cmd", "/c", windows_path(file(".bat"))]
        with open(file(".wine.out"), "wb") as o, open(file(".wine.err"), "wb") as e:
            process = subprocess.Popen(cmd, cwd=ROOT, env=self.settings(mode, own), stdin=subprocess.DEVNULL, stdout=o, stderr=e)
        return given, mode, cmd, process

    def finish(self, started):
        """one mode's checks, under the name it was started with: the text of its results"""
        given, mode, cmd, process = started
        file = lambda end: self.out / (given + end)
        read = lambda end: file(end).read_text(errors="replace").replace("\r", "") if file(end).exists() else ""
        waited = 0.0
        while not file(".status").exists() and waited < 150:
            time.sleep(0.5)
            waited += 0.5
        time.sleep(0.2)
        try:
            process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            self.notes.append("windows under Wine, %s: Wine's command had not returned 60 s after the program's status "
                              "(left running)" % given)
        m = re.search(r"status (-?\d+)", read(".status"))
        r = WineResult(mode, read(".out"), read(".err"), int(m.group(1)) & 0xffffffff if m else None, self.out, [],
                       self.linux_done)
        self.log.append("$ %s\n%s%s(status %s)" % (" ".join(cmd), r.text, r.said, r.status))
        checks = self.results(r)
        checks += wine_session_end(r) if mode == "session-end" else wine_close(r) if mode in WINE_CLOSES else wine_own_end(r)
        for reads in WINE_READS.get(mode, ()):
            checks += reads(r)
        self.checks += [(state, part, what.replace(mode + ": ", given + ": ", 1)) for state, part, what in checks]
        self.notes += [what.replace(", %s: " % mode, ", %s: " % given, 1) for what in r.notes]
        return r.text

    @staticmethod
    def results(r):
        """the test program's own checks and notes"""
        checks = []
        # (the check that stands behind an end that must come before it)
        never = "the program ended at the close" if r.mode in WINE_CLOSES else \
            "the program ended before the answer" if r.mode == "session-end" else None
        for state, part, what in re.findall(r"^(PASS|FAIL|NOTE) (\S+) (.*)$", r.text, re.M):
            if state == "NOTE":
                r.notes.append("windows under Wine, %s: %s" % (r.mode, what))
            elif not never or never not in "%s %s" % (part, what):
                checks.append((state, "windows", "%s: %s" % (r.mode, what)))
        return checks

    def once(self, mode):
        """one run of a mode"""
        # the modes with a window: a desktop of Wine's own with no display
        # driver; no-display: Wine's ordinary desktop, which has no display here
        where = [] if mode == "no-display" else ["explorer", "/desktop=%s,800x600,null" % self.desktop]
        started = self.start(mode, where)
        return self.beside_another(mode, started) if mode.startswith("fullscreen-display") else self.finish(started)

    def beside_another(self, mode, started):
        """during its hold, another program of Wine's on another desktop
        of another size: the moment a program starts in the same
        prefix is when the display can read as another's (README.md,
        "Full screen and the display's size")"""
        result, status_file = self.out / (mode + ".out"), self.out / (mode + ".status")
        holds = lambda: result.exists() and "hold begins" in result.read_text(errors="replace")
        waited = 0.0
        while waited < 150 and not status_file.exists() and not holds():
            time.sleep(0.2)
            waited += 0.2
        other = None
        if holds():
            time.sleep(1.5)
            other = self.start("display", ["explorer", "/desktop=%s-other,1600x900,null" % self.desktop])
        text = self.finish(started)
        if other:
            self.finish(other)
        else:
            self.checks.append(("FAIL", "windows", "fullscreen-display: the hold began, so the second program could "
                                                   "start during it"))
        return text

    def every(self):
        """The programs of one Wine prefix share the display's size,
        and while another of them starts (anybody's on this machine) it reads
        as none for some 30 to 150 ms, and a window the system places in that
        moment is cut to nothing (README.md, "Full screen and the display's
        size"). The test program writes a MOMENT line each time that happens.
        A mode with a check that failed and such a moment in its run is run
        again, at most WINE_TRIES times in all, and a note says what failed;
        one that failed with no such moment stands"""
        checks, notes = self.checks, self.notes
        for mode in filter(asked_for, WINE_MODES):
            for tried in range(1, WINE_TRIES + 1):
                checks_before, notes_before = len(checks), len(notes)
                moments = len(MOMENT_RE.findall(self.once(mode)))
                failed = [what for state, _, what in checks[checks_before:] if state != "PASS"]
                if not failed or not moments or tried == WINE_TRIES:
                    break
                del checks[checks_before:], notes[notes_before:]
                notes.append("windows under Wine, %s: run again (run %d of at most %d): %d checks failed in a run in which "
                             "the display Wine's programs share read no size %d time%s; the first: %s" % (
                                 mode, tried + 1, WINE_TRIES, len(failed), moments, "" if moments == 1 else "s", failed[0]))


def wine_checks(probe, win_objs, log, linux_done):
    """--wine: the Windows backend on the system's own calls, under Wine
    with no display: (checks, notes, why skipped or None)"""
    wine, why_not = probe.wine_ready()
    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    if not wine:
        return [], [], why_not
    if not tools or not dll_dir:
        return [], [], "needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and Wine's folder of 32-bit DLLs"
    out = OUT / "wine"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    objects, wrong = wine_objects(probe, win_objs, out, log)
    libraries, wrong = wine_libraries(tools, dll_dir, objects, out, log) if objects else (None, wrong)
    if not libraries:
        return [("FAIL", "windows", wrong)], [], None
    exe = out / "window_test_windows.exe"
    p = wine_link(tools, probe, exe, objects, libraries, log)
    if p.returncode != 0 or not exe.exists():
        return [("FAIL", "windows", "the Windows test did not link: %s" % (p.stdout + p.stderr).strip()[-1500:])], [], None
    env = wine_environment()
    modes = WineModes(wine, exe, out, env, log, linux_done)
    modes.checks.append(("PASS", "windows", "the Windows test links with the window's objects, the runtime's host layer and "
                         "the port's Windows start-up (%s)" % WINE_C_LIBRARY))
    modes.checks += wine_alone(probe, tools, objects, libraries, wine, out, env, log)
    if asked_for("play"):
        modes.checks += play_checks(wine, exe, out, windows_path, env, log, modes.notes)
    modes.every()
    return modes.checks, modes.notes, None
