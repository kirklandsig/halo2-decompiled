#!/usr/bin/env python3
"""port/runtime/pc_check.py: makes the program a player starts first on a
Windows PC, and tests it.

    python3 port/runtime/pc_check.py FOLDER

builds port/runtime/windows/pc_check.c as check-pc.exe and puts it into
FOLDER with by-hand.txt, the list of what only a person can see (the items
under "What a person looks at" in port/README.md), make-report.cmd, which
starts it to make the one file to send to a helper (windows/report.c), and
version.txt. FOLDER is best the one
port/window/demo.py --windows-folder made: the check then looks at the
game's program beside it too. The player starts check-pc.exe with a double
click, or drags the folder that holds the game's maps folder onto it, and
sends pc-check.txt, which it leaves beside itself.

    python3 port/runtime/pc_check.py --test [--windows-library msvcrt|ucrtbase]

builds it for each Windows C library and runs it under Wine with no
display, as it is and with faults put in on purpose (CASES), from folders
made here whose names and files hold words that must not come back. Of
every run it checks the exit status, the lines the case must give and must
not give, that every other part passed as in the run without a fault, that
the text file is plain, short and holds no user's or computer's name, no
address, no folder and no word of the made files, that the screen said the
same, that nothing of the check is left in the folder and that no process of
it still runs. No sound device of the host is opened (a stand-in library
answers, port/sound/outputs_test_library.c) and no graphics driver of the
host is loaded (pc_check.c's own stand-in).

It needs clang, the LLVM tools and Wine's 32-bit DLLs, as port/probe.py
--windows-link does. Output: build/port/pc-check/.
"""

import argparse
import concurrent.futures
import getpass
import importlib.util
import os
import pathlib
import re
import shutil
import socket
import subprocess
import sys
import threading
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import build_version
import report_cases

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "pc-check"
PROGRAM, REPORT, LIST = "check-pc.exe", "pc-check.txt", "by-hand.txt"
SOURCE = "port/runtime/windows/pc_check.c"
REPORT_SOURCE = "port/runtime/windows/report.c"
# the network's host part, the port's own (its shared part needs the voice's
# files too, and pc_check.c has the few calls this check needs of it)
NETWORK = "port/online/online_host_windows.c"
# the search for the music's decoder, by the game's own code
MUSIC = ("port/runtime/windows/pc_check_music.c", "port/sound/music_windows.c")
MUSIC_FLAGS = ["-Iport/runtime/windows", "-fms-extensions"]
FLAGS = ["-DPORT_ONLINE_NATIVE", "-Iport/runtime/windows"]
LIBRARIES = ("msvcrt", "ucrtbase")
README, README_HEADING = "port/README.md", "### What a person looks at"
ITEM_RE = re.compile(r"^- \*\*(\d+)\. (.+?)\.\*\* (.+)$")

# the test's graphics loader: pc_check.c built again with a define
# (and with two others as the test's gamepad library and as the
# program that stands in for the game's)
# (the line for the one of its pads that the game has to be given a list for)
PAD_MAP = "03000000341200007956000000000000,Pad,a:b1,b:b2,platform:Windows,"
PAD_LIBRARY = "port_test_gamepad.dll"
PAD_EXPORTS = {"XInputGetState": "_stand_in_state@8", "XInputSetState": "_stand_in_motors@8",
               "XInputGetBatteryInformation": "_stand_in_battery@12",
               "GetRawInputDeviceList": "_stand_in_devices@12", "GetRawInputDeviceInfoA": "_stand_in_device@16"}
GAME_PROGRAM, GAME_STAND_IN = "halo2-port.exe", "port_test_game.exe"
# (the check with a part that maps a file into the graphics
# memory's second place before its first instruction, and that file's name)
SITS_PROGRAM, SITS_FILE = "port_test_check.exe", "port_test_overlay.dll"
# (and the films' decoder: one library under the names of its two files)
DECODER_LIBRARY, DECODER_EXPORTS = "port_test_films.dll", {"avcodec_find_decoder_by_name": "stand_in_decoder"}
DECODER = ("avcodec-62.dll", "avutil-60.dll")
CARD_LIBRARY = "port_test_graphics.dll"
CARD_EXPORTS = {"vkCreateInstance": "_stand_in_create@12", "vkEnumeratePhysicalDevices": "_stand_in_list@12",
                "vkGetPhysicalDeviceProperties": "_stand_in_properties@8"}

LIST_TEXT = """What a person looks at on this PC
=================================

check-pc.exe looks at what a program can see by itself. These need you: each
says what to do, then what should happen. Try the ones you can, write what you
saw after "Seen:", and send this file with pc-check.txt.
"""


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def by_hand_items():
    """the README's list: (number, title, text) for each item"""
    text = (ROOT / README).read_text()
    part = text[text.index("\n" + README_HEADING + "\n"):]
    end = re.search(r"\n##+ ", part[2 + len(README_HEADING):])
    lines = part[:end.start() + 2 + len(README_HEADING)] if end else part
    return [m.groups() for m in map(ITEM_RE.match, lines.splitlines()) if m]


def by_hand_text():
    out = [LIST_TEXT]
    for number, title, text in by_hand_items():
        line, rows = "%3s. %s." % (number, title), []
        for word in text.replace("`", "").split():
            if len(line) + 1 + len(word) > 78:
                rows.append(line)
                line = "    "
            line += " " + word
        out.append("\n".join(rows + [line, "     Seen:", ""]))
    return "\n".join(out)


class Builder:
    """the programs for one Windows C library"""

    def __init__(self, library, folder, windows_dlls=None):
        self.runtime = load("port_runtime_test", "port/runtime/test.py")
        self.probe = self.runtime.load_probe()
        self.library, self.out, self.log = library, folder, []
        self.tools = self.probe.windows_tools()
        self.dll_dir = self.probe.windows_dll_dir(argparse.Namespace(windows_dlls=windows_dlls))
        if not self.tools or not self.dll_dir:
            raise RuntimeError("needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit Windows DLLs "
                               "(--windows-dlls)")
        folder.mkdir(parents=True, exist_ok=True)

    def quiet(self, command, warnings=True):
        p = self.runtime.run([str(c) for c in command], self.log)
        if p.returncode or (warnings and p.stderr.strip()):
            raise RuntimeError("%s\n%s" % (" ".join(map(str, command)), (p.stdout + p.stderr).strip()[-4000:]))
        return p

    def compile(self, source, extra=(), name=None):
        obj = self.out / ((name or pathlib.Path(source).stem) + ".obj")
        self.quiet(self.runtime.WINDOWS_CC + list(extra) + ["-c", source, "-o", obj])
        return obj

    def import_libraries(self, objects):
        """an import library for the C library and each system library, with
        the argument bytes the objects' standard calls have"""
        bytes_of = {}
        for obj in objects:
            for symbol in self.runtime.coff_symbols(str(obj), False):
                m = re.match(r"^__imp__(\w+)@(\d+)$", symbol)
                if m:
                    bytes_of[m.group(1)] = int(m.group(2))
        libraries = []
        for name in (self.library,) + tuple(self.runtime.WINDOWS_SYSTEM):
            lib, _ = self.runtime.import_library(self.tools, self.dll_dir, name, {} if name == self.library else bytes_of,
                                                 self.out, self.log)
            if not lib:
                raise RuntimeError("no import library for %s.dll" % name)
            libraries.append(lib)
        return libraries

    def program(self):
        """check-pc.exe: the check, the whole runtime (so the game's memory is
        reserved before main as in the game), the network's host part and the
        start-up"""
        files = [(SOURCE, FLAGS), (REPORT_SOURCE, FLAGS), (NETWORK, FLAGS)] + [(n, MUSIC_FLAGS) for n in MUSIC] + [("port/runtime/" + n, ()) for n in self.runtime.WINDOWS_RUNTIME]
        files += [("port/runtime/" + n, ()) for n in (self.runtime.WINDOWS_START,
                                                      self.runtime.WINDOWS_START_LIBRARY[self.library])]
        with concurrent.futures.ThreadPoolExecutor(8) as pool:
            objects = list(pool.map(lambda f: self.compile(*f), files))
        if self.library == "ucrtbase":
            # a call of the host layer's print this DLL lacks (test.py)
            obj = self.out / "compat_msvc_runtime.obj"
            self.quiet(self.probe.windows_runtime_command(argparse.Namespace(compat="port/compat"), obj), warnings=False)
            objects.append(obj)
        self.host_layer = self.out / "host_windows.obj"
        self.libraries = self.import_libraries(objects)
        self.objects = objects
        self.runtime_objects = [obj for obj in objects if obj.stem not in [pathlib.Path(source).stem for source in (SOURCE, REPORT_SOURCE, NETWORK) + MUSIC]]
        return self.link(PROGRAM, objects)

    def link(self, name, objects):
        image = self.out / name
        self.quiet([self.tools["lld"]] + self.probe.WINDOWS_LINK_FLAGS + ["/ENTRY:" + self.probe.WINDOWS_ENTRY,
                   "/OUT:" + str(image)] + objects + self.libraries)
        return image

    def stand_in(self, name, exports, objects):
        libraries = self.import_libraries(objects)
        self.quiet([self.tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
                    "/OUT:" + str(self.out / name)] + ["/EXPORT:%s=%s" % pair for pair in sorted(exports.items())] +
                   objects + libraries)
        return self.out / name


# a double click that makes the file to send (windows/report.c). Its window
# stays open; the start with the folder's own name in quotes holds for every
# folder a batch file can name
MAKE_REPORT, REPORT_WHOLE = "make-report.cmd", "report.txt"
MAKE_REPORT_TEXT = """@echo off
rem Makes report.txt, the one file to send when you ask for help.
if not exist "%~dp0check-pc.exe" goto alone
"%~dp0check-pc.exe" --report
if errorlevel 2 goto none
echo.
pause
exit /b 0
:alone
echo check-pc.exe is not beside this file. Unpack the whole ZIP file into a
echo folder first, and start make-report.cmd there.
pause
exit /b 1
:none
echo The file was not made. Copy the game's folder to a place of your own, such as
echo Documents, and start make-report.cmd there again.
pause
exit /b 1
"""


def put_report_files(folder):
    """make-report.cmd and version.txt"""
    (folder / MAKE_REPORT).write_bytes(MAKE_REPORT_TEXT.replace("\n", "\r\n").encode("ascii"))
    build_version.write(folder, "\r\n")


def make_folder(folder, windows_dlls=None):
    """check-pc.exe, by-hand.txt, make-report.cmd and version.txt into the
    player's folder"""
    if folder.exists() and not folder.is_dir():
        print("pc_check.py: %s is not a folder" % folder, file=sys.stderr)
        return 2
    image = Builder("msvcrt", OUT / "msvcrt", windows_dlls).program()
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(image, folder / PROGRAM)
    (folder / LIST).write_bytes(by_hand_text().replace("\n", "\r\n").encode("ascii"))
    put_report_files(folder)
    print("pc_check.py: %s has %s (%d KB) and %s (%d items)" % (folder, PROGRAM, image.stat().st_size // 1024, LIST,
                                                               len(by_hand_items())))
    print("  on the PC start %s first, with a double click, or drag the folder that holds the game's maps folder onto it; "
          "%s, which it leaves beside itself, is the file to send" % (PROGRAM, REPORT))
    print("  %s makes %s, the file to send when something went wrong: the logs, the settings, the build and the check, "
          "without a name of the player's" % (MAKE_REPORT, REPORT_WHOLE))
    return 0


# ---- the test ----

# words in the made folders' and files' names and bytes: none may come back
FOLDER_WORD, FILE_WORD, BYTES_WORD = "Zyxfolder", "zyxlevel", b"ZYXBYTES"
LETTERS_LOCALE = "C.UTF-8"
# the user's folder for programs' data: under a user's name with letters of its own, as many have
LOCAL = "local J\u00fcrgen \u0418\u0432\u0430\u043d"
CASE_SECONDS = 400
SOUND_AWAY = "0:600000:absent"

# every part's line in a run without a fault; a case may turn some of them
# into others ("not": texts of this list that do not come then)
GOOD = {
    "windows": "A 64-bit Windows, version",
    "letters": "Folders with letters of any language in their names can be used.",
    "memory": "10 of 10 starts got the game's memory and the graphics memory where they must be.",
    "program": "The game's program is here and can be opened.",
    "start": "The game's program starts here: 3 of 3 times",
    "left": "Earlier games left no half-written files.",
    "break": "Ctrl+C in the text window ends a program of the port, after it has put its things away",
    "pad": "Gamepads found: 1.",
    "keys": "The keyboard layouts have no key that means two things to the game.",
    "data": "The game's folder and its maps folder are there, and every file can be opened.",
    "executable": "Your copy of the game's executable is beside the maps folder",
    "films": "Your copy has the game's films, and the decoder beside the game can play them.",
    "drives": "one with a space and letters of other languages in its name works.",
    "replaced": "A file can be replaced while it is open.",
    "files": "200 small files were written",
    "room": "There is room for the game's copies and saves",
    "lock": "Two copies on one folder take turns",
    "card": "A graphics card can draw the game.",
    "sound": "The sound device opened in",
    "music": "Windows has its decoder for the game's music, and it starts.",
    "ports": "A second copy of the game on this PC is told when the port is taken.",
    "packets": "Packets arrive inside this PC, also after another copy has gone.",
    "free": "The game's ports (%d to %d) are free.",
}
# lines that come only in the case that asks for them
ONLY_WHEN_ASKED = ("This folder is in a synced one", "The settings file", "This program runs from Windows's temporary folder",
                   "Windows has marked the game's program as downloaded", "The last game ", "The processor drew the last game",
                   "Windows's firewall ", "Windows's privacy settings", "The microphone is switched off",
                   "This is test build", "The battery saver is on", "The battery is low", "A keyboard layout of this PC", "This is a remote desktop",
                   "The way out of this PC is a tunnel", "Windows keeps programs from writing here", "In 10 of the 10 ",
                   "If you play from the image of your disc", "The game cannot write in \"halo2-port\"",
                   "Windows does not let a program write into the game's own folder")
# what depends on the host the test runs on, not on the check: how evenly it
# waits under load, and the kind of network it is on
HOST_LINES = ("Short waits are short", "200 waits of a millisecond took", "This PC is on ", "200 small files were written, but")

# Windows's settings for the test ("settings": lines of the file the check
# then reads in their place): the microphone's switches, the protected
# folders' and the firewall's rules, with the game's program as @IMAGE@
MICROPHONE = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone"
PROTECTED = "HKLM|SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access|" \
            "EnableControlledFolderAccess|%d"
FIREWALL = "HKLM|SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\FirewallRules|{%d}|v2.31|" \
           "Action=%s|Active=%s|Dir=%s|Protocol=17|Profile=Private|App=%s|Name=a rule|"
OTHER_RULES = [FIREWALL % (1, "Block", "TRUE", "In", "C:\\other\\halo2-port.exe"),
               FIREWALL % (2, "Block", "FALSE", "In", "@IMAGE@"), FIREWALL % (3, "Block", "TRUE", "Out", "@IMAGE@")]
IN_ORDER = ["HKLM|%s|Value|Allow" % MICROPHONE, "HKCU|%s|Value|Allow" % MICROPHONE,
            "HKCU|%s\\NonPackaged|Value|Allow" % MICROPHONE, PROTECTED % 0] + OTHER_RULES + [
            FIREWALL % (4, "Allow", "TRUE", "In", "@IMAGE@")]
# the last game's log.txt and window.txt ("log", "window")
LOG_START = "port runtime: this game's settings: HALO2_PORT_GRAPHICS=vulkan\n"
LOG_CARD = "graphics: Vulkan backend on (a card of @USER@), depth buffer: 24-bit depth and 8-bit stencil\n"
LOG_FAULT = "port windows: crash: exception 0xc0000005 at 0x00401000 in C:\\Users\\@USER@\n"

# the cases: name, what is put in (settings, "folder": what is done to the
# made folders, "data": the folder given), the lines that must come with
# "DID NOT PASS" (or another label before a colon), and GOOD's lines that
# must not come. What does not meet is put into one run together: each has
# a line of its own that must come
CASES = [
    ("as it is", {}, ["not checked:No game was played from this folder yet."], []),
    ("a PC in order, after a good game", {"build": ("test build 5", "test build 5"), "settings": IN_ORDER, "log": LOG_START + LOG_CARD, "window": "open: 640 x 480\n",
                                          "PORT_PC_CHECK_NETWORK": "one"},
     ["passed:This is test build 5: the program and play.cmd are of one build.",
      "passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver.",
      "passed:Windows's privacy settings let the game use a microphone.",
      "passed:Windows's firewall lets the game's program take part in network games.", "spared:16, 21, 22"], []),
    ("a notebook on two networks, a no to the firewall", {
        "settings": IN_ORDER[:2] + ["HKCU|%s\\NonPackaged|Value|Deny" % MICROPHONE] + IN_ORDER[3:] + [
            FIREWALL % (5, "Block", "TRUE", "In", "@IMAGE@")],
        "PORT_PC_CHECK_NETWORK": "two", "PORT_PC_CHECK_PC": "saver german pad-low remote abrupt"},
     ["The microphone is switched off for programs", "Windows's firewall keeps other PCs and consoles from the game",
      "to know:The battery saver is on", "to know:A keyboard layout of this PC has signs behind the right alt key",
      "to know:The battery is low in 1 of them.", "to know:This is a remote desktop", "to know:This PC is on 2 networks at once",
      "Ctrl+C did not end a program of the port as it should (status c000013a, its things not put away)", "spared:"],
     ["keys", "break"]),
    ("a tunnel, a Japanese keyboard, a deaf text window", {
        "build": ("test build 4", None),
        "settings": ["HKLM|%s|Value|Deny" % MICROPHONE] + OTHER_RULES, "PORT_PC_CHECK_NETWORK": "tunnel",
        "PORT_PC_CHECK_PC": "japanese pad-still deaf"},
     ["passed:This is test build 4.", "to know:The way out of this PC is a tunnel (a VPN)", "The microphone is switched off for programs",
      "to know:Windows's firewall has no rule for the game's program yet.",
      "to know:A keyboard layout of this PC writes in a window of its own", "1 of them did not take a speed for the motors",
      "Ctrl+C did not end a program of the port as it should (status 4c)", "spared:21"], ["keys", "break"]),
    ("an older build's program, and a last game that stopped at a fault", {"build": ("test build 4", "test build 5"), "log": LOG_START + LOG_CARD + LOG_FAULT, "folder": "names left"},
     ["The game's program is not the one of test build 5, which play.cmd here belongs to: it is of test build 4. One of the two",
      "The last game ended before its window opened", "The last game stopped at a fault.",
      "2 files with a name that begins with port~ are left", "passed:The last game was drawn through the graphics driver."], ["left"]),
    ("a last game on a full disk, in a folder it may not write in, with its stick pulled out", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "".join("port runtime: drives: " + line + "\n" for line in (
            "the disk of D:\\@USER@\\n is full: the game could not write its copy of a map",
            "the game may not write in D:\\@USER@\\u, so it can keep no profile",
            "the folder of your copy of the game, E:\\@USER@, is no longer there: its drive was unplugged, or its network is down."))},
     ["The disk ran full in the last game.", "The last game could not write in the folder it keeps its saves",
      "In the last game a disk went away or failed"], []),
    ("a program with no build's name, and a last game with no window, card or sound", {
        "build": (None, "test build 5"),
        "window": "none: no display\n", "log": LOG_START + "graphics: Vulkan backend off, the headless device goes on: none\n" +
        "sound: windows output: no sound device now, silence until one opens\nsound: windows output: a sound device opened, playing "
        "on it\nsound: windows output: no sound device now, silence until one opens\n" +
        "port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): taken\n" * 3 +
        "port online: another program on this PC has the ports 31000 to 31006; this copy takes 31100 to 31106\n"
        "sound: music: the game's music is silent: no decoder\n"},
     ["The game's program is not the one of test build 5, which play.cmd here belongs to. One of the two",
      "The last game could open no window", "The processor drew the last game",
      "The last game had no sound device at its end (it was without one 2 times, and found one again 1 time).",
      "to know:The last game could not have all of its network ports (it was refused one 3 times)", "to know:The last game took other network ports",
      "The last game had no music"], []),
    ("a last game whose sound went and came back", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "sound: windows output: no sound device now, silence until one opens\n"
        "sound: windows output: a sound device opened, playing on it\n"},
     ["to know:The last game was without a sound device 1 time and found one again 1 time."], []),
    ("a last game with no way to the speakers", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "sound: Windows wave output unavailable, using silence. Restart the PC\n"},
     ["The last game had no sound: no way to the speakers opened."], []),
    ("a last game that the processor drew", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD.replace("a card of @USER@", "llvmpipe (LLVM 20.1.2, 256 bits)") +
        "".join("port window: %d00 frames shown (%s a second over the last 100), 2 events\n" % row for row in enumerate(
            ("29.97", "4.43", "26.86", "30.00", "26.10", "11.45"), 1))},
     ["passed:The last game opened its window.", "The processor drew the last game",
      "to know:The last game showed 26 pictures a second as a rule and 4 at the slowest (the menus"], []),
    ("something in the graphics memory's place as each program starts", {
        "sits": SITS_FILE, "window": "open: 640 x 480\n",
        "log": "port runtime: a fixed place of the program was taken as it started (the library @USER@.dll sits there), so it "
               "started again by itself and has it now (1 more start)\n" + LOG_START},
     ["to know:In 10 of the 10 something was in one of these places first (a file, %s), and the program started again by "
      "itself until it had them, 1 time at most." % SITS_FILE,
      "to know:The last game found one of its places in memory taken as it began", "passed:The last game opened its window."], []),
    ("something there that no new start gets rid of", {
        "sits": SITS_FILE + "*", "log": LOG_START + "port runtime: the graphics memory's fixed place (0xf3140000 to 0xf4000000) "
        "is taken: the library @USER@.dll sits there, after 20 more starts. The game cannot run without it.\n"},
     ["The graphics memory's fixed place could not be had in 21 starts, one after another: something sits there (a file, %s)." % SITS_FILE,
      "Only 0 of 10 starts got", "The last game could not have a place in memory it needs",
      "The last game ended before its window opened"], ["memory"]),
    ("something there from a library named after the user", {"sits": "@USER@ overlay.dll+"},
     ["to know:In 10 of the 10 something was in one of these places first (a library, (its name is left out))"], []),
    ("a window nobody sees, short waits taken away", {"PORT_PC_CHECK_PC": "covered", "desktop": True},
     ["They get long in a program whose window nobody sees"], []),
    ("a window nobody sees", {"desktop": True}, ["passed:They stay short in a program whose window nobody sees"], []),
    ("the game's program ends at a fault", {"PORT_PC_CHECK_PC": "game-fault"},
     ["The game's program ended at its start (status 3, start 1 of 3)"], ["start"]),
    ("the game's program ends at a fault the second time", {"PORT_PC_CHECK_PC": "game-second"},
     ["The game's program ended at its start (status 3, start 2 of 3)"], ["start"]),
    ("the game's program does not come back", {"PORT_PC_CHECK_PC": "game-stuck"},
     ["The game's program started and did not come back from its look at the game's files in 20 s."], ["start"]),
    ("the game's program is no whole program", {"folder": "half image"}, ["The game's program is not whole"], ["start"]),
    ("a folder Windows protects", {"folder": "read only", "temp": "own", "settings": [PROTECTED % 1]},
     ["Windows keeps programs from writing here", "not checked:Two copies on one folder were not tried"],
     ["drives", "replaced", "files", "room", "lock", "left"]),
    ("a missing folder of the game's files", {"data": "gone", "log": "port link: game data: there is no folder\n"},
     ["The folder given for the game's files is not there", "not checked:No game was played from this folder yet."],
     ["data", "executable", "films"]),
    ("a folder without a maps folder", {"data": "maps itself"},
     ["The folder given for the game's files holds no maps folder."], ["data", "executable", "films"]),
    ("a file given for the folder, and a lock that keeps nobody out", {"data": "a file", "PORT_PC_CHECK_PC": "no-lock"},
     ["What was given as the folder with the game's files is a file.", "Two copies held the saves at once."], ["data", "executable", "films", "lock"]),
    ("the disc's image dropped on the check of a player's folder", {"layout": "player", "data": "a file"},
     ["What was given as the folder with the game's files is a file. The image of your disc is for play.cmd: drop it there"],
     ["data", "executable", "films", "left"]),
    ("default.xbe given for the folder it is in", {"data": "default.xbe"}, [], []),
    ("the folder around the right one, on a PC with much to do", {"data": "one further out", "PORT_PC_CHECK_PC": "busy"},
     ["holds no maps folder, but a folder in it does. Give that one.", "not checked:Whether two copies on one folder take turns was not seen"],
     ["data", "executable", "films", "lock"]),
    ("a maps folder with no map file", {"folder": "other files"}, ["holds files, but no map file."], ["data"]),
    ("a map file with nothing in it", {"folder": "empty map"}, ["1 of the map files are empty"], ["data"]),
    ("no fonts folder", {"folder": "no fonts"}, ["The fonts folder is missing from the maps folder"], []),
    ("no executable of the game beside the maps folder", {"folder": "no executable"},
     ["(default.xbe) is not beside the maps folder. The menus work without it"], ["executable"]),
    ("a copy with a map cut short", {"PORT_PC_CHECK_PC": "game-map", "aloud": ["the file @DATA@\\maps\\one.map is cut short: 5 of its 9"]},
     ["Something is wrong with your copy of the game's files. What it is stands at the end of this window"], []),
    ("a copy with another program's default.xbe", {"PORT_PC_CHECK_PC": "game-xbe"},
     ["(default.xbe) is not one that the game can use: it must be the console game's own"], ["executable"]),
    ("a copy with a default.xbe that may not be opened", {"PORT_PC_CHECK_PC": "game-shut"},
     ["(default.xbe) may not be opened by your account."], ["executable"]),
    ("a player's folder, the copy it used last cut short", {
        "layout": "player", "data": None, "last copy": "whole", "PORT_PC_CHECK_PC": "game-map game-xbe",
        "aloud": ["the file @DATA@\\maps\\one.map is cut short: 5 of its 9"]},
     ["Something is wrong with your copy of the game's files. What it is stands at the end of this window",
      "(default.xbe) is not one that the game can use"], ["executable"]),
    ("a copy without films", {"folder": "no films"}, ["to know:Your copy has no films"], ["films"]),
    ("no decoder of the music", {"HALO2_PORT_SOUND_MUSIC_LIBRARY": "port_no_such_library.dll"},
     ["The game's music will be silent: this Windows has no decoder for it"], ["music"]),
    ("a file of the music's decoder that makes none", {"HALO2_PORT_SOUND_MUSIC_LIBRARY": PAD_LIBRARY},
     ["The game's music will be silent: this Windows has no decoder for it"], ["music"]),
    ("no decoder of the films", {"decoder": ()}, ["to know:Your copy has the game's films, and the game's folder has no decoder"],
     ["films"]),
    ("half a decoder of the films", {"decoder": DECODER[:1]},
     ["One of the two files of the films' decoder is gone: the one whose name begins with avutil."], ["films"]),
    ("a decoder of the films cut short", {"decoder": DECODER, "folder": "cut decoder"},
     ["Windows does not load the films' decoder beside the game"], ["films"]),
    # the folder a player gets (port/link/player_folder.py): the saves are the
    # user's, and the program has written down where the copy of the game is
    ("a player's folder before its first start", {"layout": "player", "data": None, "PORT_PC_CHECK_PC": "half-disk"},
     ["not checked:No folder with the game's files was given. The game asks for your copy at its first start",
      "to know:If you play from the image of your disc, its files are copied there too, once"],
     ["data", "executable", "films", "left"]),
    ("a player's folder after a good game", {
        "layout": "player", "data": None, "last copy": "whole", "log": LOG_START + LOG_CARD, "window": "open: 640 x 480\n",
        "PORT_PC_CHECK_PC": "small-disk", "copies": 6},
     ["passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver.",
      "passed:900 MB are free there, beside the game's copies that are there already."], ["room"]),
    ("a player's folder, its copy of the game gone and its disk full", {
        "layout": "player", "data": None, "last copy": "gone", "PORT_PC_CHECK_PC": "small-disk", "copies": 1, "window": "open: 640 x 480\n",
        "log": LOG_START + LOG_CARD + "port runtime: drives: the disk of C:\\@USER@\\n is full: the game could not write\n"},
     ["The folder with your copy of the game's files, which the last start used, is not there now.",
      "Only 900 MB are free there. The game keeps up to about 1,500 MB of copies.",
      "The disk ran full in the last game.", "passed:The last game opened its window.",
      "passed:The last game was drawn through the graphics driver."],
     ["data", "executable", "films", "room"]),
    ("a player's folder with a folder drives in it", {"layout": "player with drives", "data": None, "last copy": "whole"}, [], []),
    ("a player's folder that cannot be written to", {
        "layout": "player", "data": None, "last copy": "whole", "folder": "read only", "temp": "own",
        "log": LOG_START + LOG_CARD + "port window: 100 frames shown (26.86 a second over the last 100), 2 events\n"},
     ["Windows does not let a program write into the game's own folder (as under Program Files), and play.cmd starts no game",
      "passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver."], []),
    ("a user whose programs' data cannot be written to", {"layout": "player", "data": None, "folder": "shut place"},
     ["The game cannot write in \"halo2-port\" in your programs' data", "not checked:Two copies on one folder were not tried",
      "not checked:No folder with the game's files was given."],
     ["data", "executable", "films", "drives", "replaced", "files", "room", "lock", "left"]),
    ("a file that may not be opened", {"folder": "shut file"},
     ["1 of the files in the maps folder may not be opened by this user"], ["data"]),
    ("the folder named in the settings file", {"data": None, "file": "\ufeffHALO2_PORT_DRIVE_D = \"@DATA@\"\r\n"}, [], []),
    ("the folder given goes before the settings file's, which has two lines nobody can use", {
        "file": "HALO2_PORT_DRIVE_D = C:\\none\r\nHALO2_PORT_LOG = yes\r\nHALO2_PORT_NONE = 1\r\n"},
     ["to know:The settings file, settings.txt, has lines that the game cannot use (2 of them)"], []),
    ("no folder given", {"data": None}, ["not checked:No folder with the game's files was given."],
     ["data", "executable", "films"]),
    ("a folder that cannot be written to", {"folder": "read only", "temp": "own"},
     ["Windows does not let a program write here (as under Program Files)", "not checked:Two copies on one folder were not tried"],
     ["drives", "replaced", "files", "room", "lock", "left"]),
    ("opened inside a ZIP file", {"folder": "alone", "temp": "around", "data": None},
     ["This program runs from Windows's temporary folder", "not checked:No folder with the game's files was given."],
     ["program", "data", "executable", "films", "start", "left"]),
    ("in a synced folder", {"synced": "OneDrive"}, ["to know:This folder is in a synced one (OneDrive)."], []),
    ("a synced folder elsewhere", {"synced elsewhere": "OneDrive"}, [], []),
    ("the game's program taken away", {"folder": "no image"}, ["play.cmd is here and the game's program is not"],
     ["program", "start", "films"]),
    ("the game's program cut short", {"folder": "empty image"}, ["The game's program cannot be opened"],
     ["program", "start"]),
    ("no sound device", {"SOUND_STAND_IN_LOSE": SOUND_AWAY}, ["This PC has no sound device now."], ["sound"]),
    ("a sound device another program has", {"SOUND_STAND_IN_LOSE": "0:600000:taken"},
     ["Another program has the sound device to itself."], ["sound"]),
    ("a sound device that plays nothing", {"SOUND_STAND_IN_LOSE": "0:600000:stuck"},
     ["The sound device took half a second of silence and had not played it after 5 s."], ["sound"]),
    ("no network", {"PORT_PC_CHECK_NETWORK": "none"}, ["This PC is on no network now"], []),
    ("an address for system link that this PC does not have", {"file": "PORT_ONLINE_ADDRESS = 198.51.100.200\r\n"},
     ["This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names"], []),
    ("one that it has, on two networks", {"file": "PORT_ONLINE_ADDRESS = @ADDRESS@\r\n", "PORT_PC_CHECK_NETWORK": "two"},
     ["passed:This PC has the address that PORT_ONLINE_ADDRESS in settings.txt names", "spared:16, 21, 22"], []),
    ("the address that every PC has for itself alone", {"file": "PORT_ONLINE_ADDRESS = 127.0.0.1\r\n"},
     ["This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names"], []),
    ("system link switched off in the settings file", {"file": "PORT_ONLINE_ADDRESS = off\r\n"},
     ["to know:System link is switched off"], []),
    ("no sockets", {"PORT_PC_CHECK_NETWORK": "refused"}, ["Windows gives the game no network"], ["ports", "packets", "free"]),
    ("one of the game's ports held by another program", {"hold port": 31003},
     ["to know:1 of the 7 ports the game takes first (31000 to 31006) are held by another program", ], ["free"]),
    ("one of the ports held that a setting names", {"hold port": 20003, "PORT_ONLINE_PORT_BASE": "19000"},
     ["1 of the 7 ports the game uses (20000 to 20006) are held by another program"], ["free"]),
    ("no graphics loader", {"PORT_PC_CHECK_GRAPHICS": "port_no_such_library.dll"},
     ["This PC has no Vulkan loader for 32-bit programs"], ["card"]),
    ("the processor alone draws", {"PORT_PC_CHECK_CARD": "software"},
     ["No graphics card draws for a 32-bit program", "to know:Vulkan offers a software driver (the processor draws): software."],
     ["card"]),
    ("a graphics driver that crashes", {"PORT_PC_CHECK_CARD": "crash"}, ["This part ended at a fault (status 3)"], ["card"]),
    ("a graphics driver that does not come back", {"PORT_PC_CHECK_CARD": "hang", "PORT_PC_CHECK_SECONDS": "25"},
     ["This part did not come back in 25 s"], ["card"]),
    ("a card named after the user", {"PORT_PC_CHECK_CARD": "Card of @USER@"},
     ["to know:Vulkan offers a graphics card: (its name is left out)."], []),
    ("a card named after the computer", {"PORT_PC_CHECK_CARD": "@COMPUTER@ card"},
     ["to know:Vulkan offers a graphics card: (its name is left out)."], []),
    ("a card with an address in its name", {"PORT_PC_CHECK_CARD": "Card at 192.0.2.7"},
     ["to know:Vulkan offers a graphics card: (its name is left out)."], []),
    ("a card with a folder in its name", {"PORT_PC_CHECK_CARD": "Card C:\\Players\\somebody"},
     ["to know:Vulkan offers a graphics card: (its name is left out)."], []),
    ("no gamepad library", {"HALO2_PORT_GAMEPAD_LIBRARY": "port_no_such_library.dll"},
     ["Windows's gamepad library is not here"], ["pad"]),
    ("no gamepad", {"PORT_PC_CHECK_PC": "pad-none"}, ["not checked:No gamepad is plugged in or switched on."], ["pad"]),
    ("a gamepad nobody knows", {"PORT_PC_CHECK_PC": "pad-none pad-other"},
     ["(1234:5678) that neither Windows's gamepad library nor the game knows: the game cannot use it as it is. Play with the keyboard and the "
      "mouse or with an Xbox pad, or start a program that shows this pad to Windows as an Xbox pad, or give the game a line for it in "
      "settings.txt, HALO2_PORT_GAMEPAD_MAP: the one for Windows in SDL's list of game controllers with 341200007856 in its first word."],
     ["pad"]),
    ("the same beside one that Windows knows", {"PORT_PC_CHECK_PC": "pad-other"},
     ["to know:Windows also has 1 gamepad or joystick that neither its gamepad library nor the game knows (1234:5678)."], []),
    ("a gamepad the player has a list for", {"PORT_PC_CHECK_PC": "pad-none pad-mapped", "HALO2_PORT_GAMEPAD_MAP": PAD_MAP},
     ["passed:Windows has a gamepad that its gamepad library does not know (1234:5679), and the game was given a list of its buttons"], ["pad"]),
    ("the same beside one that Windows knows, and one nobody does", {"PORT_PC_CHECK_PC": "pad-mapped pad-other", "HALO2_PORT_GAMEPAD_MAP": PAD_MAP},
     ["passed:Windows also has a gamepad that its gamepad library does not know (1234:5679)",
      "to know:Windows also has 1 gamepad or joystick that neither its gamepad library nor the game knows (1234:5678)."], []),
    ("a PlayStation gamepad", {"PORT_PC_CHECK_PC": "pad-none pad-playstation"},
     ["passed:PlayStation gamepads found: 1. The game reads them and drives their motors."], ["pad"]),
    ("a PlayStation gamepad beside an Xbox pad", {"PORT_PC_CHECK_PC": "pad-playstation"},
     ["to know:A PlayStation gamepad is plugged in too. It may be the same one as the Xbox pad"], []),
    ("a PlayStation gamepad and one the library does not know", {"PORT_PC_CHECK_PC": "pad-none pad-other pad-playstation"},
     ["passed:PlayStation gamepads found: 1.", "to know:Windows also has 1 gamepad or joystick"], ["pad"]),
    ("a Switch Pro Controller", {"PORT_PC_CHECK_PC": "pad-none pad-switch"},
     ["passed:Switch Pro Controllers found: 1. The game reads them and drives their motors."], ["pad"]),
    ("a Switch Pro Controller and a PlayStation gamepad beside an Xbox pad", {"PORT_PC_CHECK_PC": "pad-switch pad-playstation"},
     ["to know:A PlayStation gamepad is plugged in too.", "to know:A Switch Pro Controller is plugged in too. It may be the same one as the Xbox pad"], []),
]
LABELS = {"passed": "passed", "DID NOT PASS": "failed", "to know": "to know", "not checked": "not checked"}


def results(text):
    """the report's results in order: (label, words), its lines joined; the
    items of the list for a person that it leaves out, with "spared" """
    found = []
    for line in text.splitlines():
        m = re.match(r"^  (passed|DID NOT PASS|to know|not checked) +(\S.*)$", line)
        if line.startswith("In short:"):
            break
        if m:
            found.append([m.group(1), m.group(2)])
        elif found and re.match(r"^ {17}\S", line):
            found[-1][1] += " " + line.strip()
    m = re.search(r"^Of the list for you, by-hand\.txt, these have nothing to show on this PC now: ([\d, ]+)\.$", text, re.M)
    return [tuple(r) for r in found] + [("spared", m.group(1) if m else "")]


def windows_path(path):
    return "Z:" + str(path).replace("/", "\\")


def start_files():
    """the two start files the port makes: port/window/demo.py's, which keeps
    the saves in a folder drives beside itself, and the one of a player's
    folder, which leaves them among the user's own data"""
    maker = load("port_link_player_folder", "port/link/player_folder.py")
    demo = maker.demo_module()
    return {"beside": demo.windows_texts(maker.WINDOWS_SETTINGS)[0].replace("\r\n", "\n"),
            "player": maker.windows_start(demo, maker.WINDOWS_SETTINGS)}


def by_batch(changes):
    """whether a batch file starts the case: Wine keeps the host's TEMP and
    LOCALAPPDATA from its programs"""
    return changes.get("temp") or changes.get("layout") or changes.get("desktop")


def make_case(folder, images, changes, starts):
    """the made folders of a run: the game's folder with the check and a
    stand-in for the game's program, a stand-in for the player's files, and
    the user's folder for programs' data"""
    # (the case started by a batch file has plain names: Wine's batch files
    # read no other letters)
    plain, layout = by_batch(changes), changes.get("layout", "beside")
    own = folder / (FOLDER_WORD if plain else FOLDER_WORD + " \u0418\u0433\u0440\u044b")
    data = folder / (FOLDER_WORD + "data" if plain else FOLDER_WORD + " data")
    saves = folder / LOCAL / "halo2-port" if layout == "player" else own / "drives"
    own.mkdir(parents=True)
    (folder / LOCAL).mkdir()
    if layout != "player" or "last copy" in changes:
        (saves / "u").mkdir(parents=True)
        (saves / "u" / "kept.bin").write_bytes(BYTES_WORD)
        (saves / "u" / "port~saves.room").write_bytes(BYTES_WORD)       # (every game leaves this one: files.c)
    # (the game's copies of its maps, long and with nothing written in them)
    for i, size in enumerate((0xb400000, 0x20800000, 0x5000000, 0x5000000, 0x11800000, 0x11800000)[:changes.get("copies", 0)]):
        copy = saves / "zn"[i > 1] / ("cache%03d.map" % i)
        copy.parent.mkdir(exist_ok=True)
        copy.touch()
        os.truncate(copy, size)
    if "last copy" in changes:
        (saves / "data-folder.txt").write_text(windows_path(data if changes["last copy"] == "whole" else folder / "no copy") + "\n")
    name, start_name = changes.get("build", (None, None))
    start = starts[layout.split()[0]]
    if start_name:
        start += '"%%SystemRoot%%\\System32\\find.exe" "port build: %s" < log.txt\n' % start_name
    (own / "play.cmd").write_bytes((start + "rem %s\n" % FILE_WORD).replace("\n", "\r\n").encode("ascii"))
    names = {GAME_STAND_IN: GAME_PROGRAM, SITS_PROGRAM: PROGRAM if "sits" in changes else None, DECODER_LIBRARY: None}
    for decoder in changes.get("decoder", DECODER):
        shutil.copyfile(next(image for image in images if image.name == DECODER_LIBRARY), own / decoder)
    for image in images: # (the check itself comes first)
        if names.get(image.name, image.name):
            shutil.copyfile(image, own / names.get(image.name, image.name))
    if "sits" in changes:
        (folder / changes["sits"].replace("@USER@", getpass.getuser()).rstrip("*+")).write_bytes(BYTES_WORD * 100)
    with open(own / GAME_PROGRAM, "ab") as f:
        # (across the end of a block of the reader's, after a name that is none and right after a word like its beginning)
        f.write(b"port build: ?\0" + bytes(-(f.tell() + 24) % 65536) + b"port port build: %s\n" % name.encode() if name else b"")
        f.write(BYTES_WORD)
    (data / "maps" / "fonts").mkdir(parents=True)
    for name in ("a.map", "b.map", "c.map"):
        (data / "maps" / (FILE_WORD + name)).write_bytes(BYTES_WORD * 100)
    (data / "default.xbe").write_bytes(BYTES_WORD)
    (data / "bink").mkdir()
    (data / "bink" / (FILE_WORD + ".bik")).write_bytes(BYTES_WORD)
    change = changes.get("folder")
    if change == "alone":
        shutil.rmtree(own / "drives")
        for name in ("play.cmd", GAME_PROGRAM):
            (own / name).unlink()
    elif change == "other files":
        for path in (data / "maps").glob("*.map"):
            path.rename(path.with_suffix(".bin"))
    elif change == "empty map":
        (data / "maps" / (FILE_WORD + "b.map")).write_bytes(b"")
    elif change == "no fonts":
        (data / "maps" / "fonts").rmdir()
    elif change == "no films":
        (data / "bink" / (FILE_WORD + ".bik")).unlink()
    elif change == "cut decoder":
        (own / DECODER[0]).write_bytes((own / DECODER[0]).read_bytes()[:900])
    elif change == "shut place":
        (folder / LOCAL).chmod(0o555)
    elif change == "no executable":
        (data / "default.xbe").unlink()
    elif change == "shut file":
        (data / "maps" / (FILE_WORD + "b.map")).chmod(0)
    elif change == "no image":
        (own / GAME_PROGRAM).unlink()
    elif change == "empty image":
        (own / GAME_PROGRAM).write_bytes(b"")
    elif change == "half image":
        (own / GAME_PROGRAM).write_bytes((own / GAME_PROGRAM).read_bytes()[:600])
    elif change == "names left":
        for name in ("port~00000001.old", "u/port~00000002"):
            (own / "drives" / name).write_bytes(BYTES_WORD)
    elif change == "read only":
        shutil.rmtree(own / "drives", ignore_errors=True)
    for key, name in (("log", "log.txt"), ("window", "window.txt")):
        if key in changes:
            (own / name).write_bytes(changes[key].replace("@USER@", getpass.getuser()).replace("\n", "\r\n").encode())
    if "file" in changes:
        settings = changes["file"].replace("@DATA@", windows_path(data))
        if "@ADDRESS@" in settings:
            settings = settings.replace("@ADDRESS@", own_address())
        (saves / "settings.txt").write_bytes(settings.encode())
    if change == "read only":
        own.chmod(0o555)
    given = changes.get("data", "whole")
    given = {"whole": data, "gone": folder / (FOLDER_WORD + " gone"), "maps itself": data / "maps",
             "a file": data / "maps" / (FILE_WORD + "a.map"), "default.xbe": data / "default.xbe", "one further out": folder,
             None: None}[given]
    return own, given


def own_address():
    """an address this PC has now; on a PC with no network one that nobody has"""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as one:
        try:
            one.connect(("192.0.2.1", 9))      # (a datagram socket: nothing is sent)
            return one.getsockname()[0]
        except OSError:
            return "192.0.2.1"


def listing(folder):
    return sorted((str(p.relative_to(folder)), p.stat().st_size if p.is_file() else -1) for p in folder.rglob("*"))


def still_running(word):
    """the processes whose command names a folder"""
    found = []
    for entry in pathlib.Path("/proc").glob("[0-9]*/cmdline"):
        try:
            if word.encode() in entry.read_bytes():
                found.append(entry.parent.name)
        except OSError:
            continue
    return found


# the first of the seven ports the game uses, and how far it lies above the
# setting that moves them
FIRST_PORT, PORT_STEP = 31000, 1000
# how long the cases that need the game's own ports wait for another program that has them
PORTS_SECONDS = 600


def ports_free(first):
    """whether no program of this host holds one of the seven ports a run
    takes, from first on"""
    try:
        for port in range(first, first + 7):
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as one:
                one.bind(("0.0.0.0", port))
    except OSError:
        return False
    return True


def wait_for_ports(end):
    """waits until no other game or test on this host holds the game's own
    ports: a run that needs them would tell of that one, not of its case.
    Whether they are free before the time END"""
    while not ports_free(FIRST_PORT):
        if time.time() > end:
            return False
        time.sleep(0.5)
    return True


def run_case(case, images, wine, out, before_start, starts, first_port=FIRST_PORT):
    """one run; its problems, its seconds and its report. before_start: the
    host's address randomisation off, without which Wine's own host side
    sits in the graphics memory's place in some starts (test.py).
    first_port: runs side by side take ports of their own, as each holds
    its seven for a moment"""
    name, changes, wanted, unwanted = case
    folder = out / re.sub(r"\W+", "-", name)
    shutil.rmtree(folder, ignore_errors=True)   # (of a run before it, where the case is run again)
    own, data = make_case(folder, images, changes, starts)
    before = listing(own) + listing(folder / LOCAL)
    problems = []
    user, computer = getpass.getuser(), socket.gethostname()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_", "PORT_", "SOUND_STAND_IN_"))
           and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    if "settings" in changes:
        rows = "\n".join(changes["settings"]).replace("@IMAGE@", windows_path(own / GAME_PROGRAM).upper()
                                                      if own.name.isascii() else windows_path(own / GAME_PROGRAM))
        (folder / "settings.txt").write_text(rows + "\n", encoding="utf-8")
        env["PORT_PC_CHECK_REGISTRY"] = windows_path(folder / "settings.txt")
    env.update(WINEDEBUG="-all", LC_ALL=LETTERS_LOCALE, HALO2_PORT_GAMEPAD_LIBRARY=PAD_LIBRARY,
               PORT_PC_CHECK_MARK=windows_path(folder / "mark"), WINEDLLOVERRIDES="winepulse.drv,winealsa.drv,wineoss.drv,"
               "winecoreaudio.drv=d", PULSE_SERVER="unix:/nonexistent/port-pc-check",
               HALO2_PORT_SOUND_WINDOWS_LIBRARY="port_test_sound_wave.dll", HALO2_PORT_SOUND_MUSIC_LIBRARY="port_test_sound_wave.dll",
               PORT_PC_CHECK_GRAPHICS=CARD_LIBRARY, PORT_PC_CHECK_CARD="Test Card (one) 3060", SOUND_STAND_IN_RECORD=windows_path(folder / "sound.pcm"))
    if first_port != FIRST_PORT:
        env["PORT_ONLINE_PORT_BASE"] = str(first_port - PORT_STEP)
    for key, value in changes.items():
        if key.isupper() or key.startswith("HALO2"):
            env[key] = value.replace("@USER@", user).replace("@COMPUTER@", computer)
    if "sits" in changes:
        env["PORT_PC_CHECK_SITS"] = windows_path(folder / changes["sits"].replace("@USER@", user))
    if "synced" in changes:
        # (a small drive letter and a slash at the end: the same folder)
        env[changes["synced"]] = windows_path(folder).replace("Z:", "z:") + "\\"
    if "synced elsewhere" in changes:
        # a folder whose name begins as this one's
        (folder / FOLDER_WORD).mkdir()
        env[changes["synced elsewhere"]] = windows_path(folder / FOLDER_WORD)
    command = [wine, str(own / PROGRAM)] + ([windows_path(data)] if data else [])
    temporary = folder / "temp" if changes.get("temp") == "own" else folder
    if by_batch(changes) and not changes.get("desktop"):
        temporary.mkdir(exist_ok=True)
        start = folder / "start.cmd"
        # (a batch file of Wine's reads plain letters alone, and hands on what a variable of the host's has)
        env["PORT_PC_CHECK_LOCAL"] = windows_path(folder / LOCAL)
        places = [("TEMP", windows_path(temporary))] * bool(changes.get("temp")) + [("LOCALAPPDATA", "%PORT_PC_CHECK_LOCAL%")]
        start.write_bytes(("%s@\"%s\"%s\r\n@exit /b %%errorlevel%%\r\n" % (
            "".join("@set \"%s=%s\"\r\n" % place for place in places), windows_path(own / PROGRAM),
            ' "%s"' % windows_path(data) if data else "")).encode())
        command = [wine, "cmd", "/c", windows_path(start)]
    if changes.get("desktop"):
        # a window needs a desktop: one of Wine's own that no display shows.
        # A program started so has no output its starter can read
        start = folder / "start.cmd"
        start.write_bytes(('@cd /d "%s"\r\n@"%s"%s > screen.txt 2> errors.txt < nul\r\n@echo status %%errorlevel%% > status.txt\r\n' % (
            windows_path(folder), windows_path(own / PROGRAM), ' "%s"' % windows_path(data) if data else "")).encode())
        command = [wine, "explorer", "/desktop=port-pc-check-%d-%s,1280x1024,null" % (os.getpid(), out.name), "cmd", "/c",
                   windows_path(start)]
    held = None
    if "hold port" in changes:
        held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            held.bind(("127.0.0.1", changes["hold port"]))
        except OSError as e:
            problems.append("the port to hold: %s" % e.strerror)
    began = time.time()
    paths = [folder / "screen.txt", folder / "errors.txt"]
    outside = [folder / "outside.txt"] * 2 if changes.get("desktop") else paths
    with open(outside[0], "wb") as o, open(outside[1], "wb") as e:
        try:
            status = subprocess.run(command, cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=o, stderr=e,
                                    timeout=CASE_SECONDS, preexec_fn=before_start).returncode
        except subprocess.TimeoutExpired:
            status = "none in %d s" % CASE_SECONDS
        if changes.get("desktop") and status == 0:
            end = folder / "status.txt"
            while not (end.is_file() and end.read_text().endswith("\n")) and time.time() - began < CASE_SECONDS:
                time.sleep(0.1)
            said = re.match(r"status (\d+)", end.read_text() if end.is_file() else "")
            status = int(said.group(1)) if said else "none"
    seconds = time.time() - began
    if held:
        held.close()
    own.chmod(0o755)
    (folder / LOCAL).chmod(0o755)
    report = (temporary if changes.get("temp") == "own" else own) / REPORT
    raw = report.read_bytes() if report.is_file() else b""
    if not raw:
        problems.append("no %s" % REPORT)
    text = raw.decode("latin-1").replace("\r\n", "\n")
    screen = paths[0].read_bytes().decode("latin-1").replace("\r\n", "\n")
    # the text: plain, short, the screen's own words, and nothing of the PC
    if re.search(rb"[^\x20-\x7e]", raw.replace(b"\r\n", b"")):
        problems.append("the text file is not plain letters with Windows's line ends")
    if len(raw) > 8000 or any(len(line) > 96 for line in text.splitlines()):
        problems.append("the text file is long: %d bytes, longest line %d" % (
            len(raw), max(map(len, text.splitlines()), default=0)))
    if not screen.startswith(text):
        problems.append("the screen and the text file differ")
    # what the program itself says of the copy: at the end of the window alone, with the folders' names whole
    screen, _, aloud = screen.partition("What is wrong with your copy of the game's files (this part is not in pc-check.txt):\n")
    wanted_aloud = [words.replace("@DATA@", windows_path(folder / (FOLDER_WORD + ("data" if by_batch(changes) else " data"))))
                    for words in changes.get("aloud", ())]
    if bool(aloud) != bool(wanted_aloud) or not all(words in " ".join(aloud.split()) for words in wanted_aloud) or \
            any(len(line) > 96 for line in aloud.splitlines() if FOLDER_WORD not in line):
        problems.append("the words on the copy at the window's end: %r" % aloud)
    # what to do next, where play.cmd is
    next_steps = ["drag the folder that holds the game's own maps folder onto play.cmd", "double-click play.cmd"]
    said = [words in screen for words in next_steps]
    if said != [(own / "play.cmd").is_file() and bool(changes.get("layout")) == player for player in (False, True)]:
        problems.append("what to do next is not said, or wrong: %s" % said)
    private = {"the user's name": user, "the computer's name": computer, "a made folder's name": FOLDER_WORD,
               "a made file's name": FILE_WORD, "a made file's bytes": BYTES_WORD.decode(), "the Wine user's folder": "users"}
    for source, words in (("text file", text), ("screen", screen)):
        for what, word in private.items():
            if word.lower() in words.lower():
                problems.append("the %s holds %s" % (source, what))
        if re.search(r"\d+\.\d+\.\d+\.\d+|\\|\b[A-Za-z]:/|/home|/tmp", words):
            problems.append("the %s holds an address or a folder" % source)
    # the lines
    found = results(text)
    failed = [w for label, w in found if label == "DID NOT PASS"]
    expected_failures = 0
    # item 17 is about more than one display, and how many there are is the
    # host's affair: it is left out where the report lists a single one
    single = sum(1 for label, w in found if label == "to know" and re.match(r"Display \d+:", w)) == 1
    for want in wanted:
        m = re.match(r"^(to know|not checked|passed|spared):(.*)$", want)
        label, words = (m.group(1), m.group(2)) if m else ("DID NOT PASS", want)
        if label == "spared" and single:
            words = ", ".join(str(n) for n in sorted([17] + [int(n) for n in words.split(",") if n.strip()]))
        expected_failures += label == "DID NOT PASS"
        if not any(l == label and (words == w if label == "spared" else words in w) for l, w in found):
            problems.append("no line \"%s: %s\"" % (label, words))
    for key, words in GOOD.items():
        if key == "free":
            words %= (first_port, first_port + 6)
        there = any(words in w and label == "passed" for label, w in found)
        slow = key == "files" and any("200 small files were written, but" in w for _, w in found)
        if there == (key in unwanted) and not slow:
            problems.append(("a line that should not come: %s" if there else "no line \"passed: %s\"") % words)
    for words in ONLY_WHEN_ASKED:
        if any(w.startswith(words) for _, w in found) and not any(words in want for want in wanted):
            problems.append("a line that should not come: %s" % words)
    others = [w for w in failed if not any(want in w for want in wanted) and not w.startswith(HOST_LINES)]
    if others:
        problems.append("failed too: " + " | ".join(others))
    count = re.search(r"^In short: (\d+) passed, (\d+) did not pass, (\d+) to know, (\d+) not checked\.$", text, re.M)
    if not count or [int(n) for n in count.groups()] != [sum(1 for l, _ in found if l == label) for label in LABELS]:
        problems.append("the counts are not the lines'")
    if status != (1 if failed else 0):
        problems.append("exit status %s with %d failed" % (status, len(failed)))
    # what it leaves
    after = [f for f in listing(own) if f[0] != REPORT] + listing(folder / LOCAL)
    if after != before:
        problems.append("the folder is not as it was: %s" % sorted(set(after) ^ set(before)))
    # (with what ends a folder's name, since one case's may begin as another's)
    left = still_running(str(folder) + "/") or still_running(windows_path(folder) + "\\")
    if left:
        problems.append("still running: %s" % ", ".join(left))
    return problems, seconds, text


def words_of_the_log():
    """the words by which the check knows a line of the last game's log that
    are in no line the port's sources have"""
    text = (ROOT / SOURCE).read_text()
    table = text[text.index("log_words[] = {"):]
    table = table[:table.index("};")].replace("FRAMES_WORDS", '" frames shown ("').replace('on (llvmpipe"', 'on ("')
    words = re.findall(r'"((?:[^"\\]|\\.)*)"', table)
    said = ""
    for path in sorted((ROOT / "port").rglob("*.c")):
        if path.name != pathlib.Path(SOURCE).name and "_test" not in path.name:
            # (a line may be cut into pieces in the source)
            said += re.sub(r'"\s*\n\s*"', "", path.read_text())
    return [w for w in words if w.replace("drives: the", "the") not in said] if len(words) > 10 else ["(no table)"]


# the player's settings file for the runs of make-report.cmd, and what the
# file to send must say of it
REPORT_SETTINGS = [
    ("HALO2_PORT_DRIVE_D = \"@DATA@\"", None), ("HALO2_PORT_LOG_MB = 20", "HALO2_PORT_LOG_MB = 20 (settings.txt)"),
    ("HALO2_PORT_GAMEPAD_MAP_FILE = @HOME@\\pads of @USER@.txt", "HALO2_PORT_GAMEPAD_MAP_FILE = (a file) (settings.txt)"),
    ("HALO2_PORT_VULKAN_DEVICE = Card of @USER@", "HALO2_PORT_VULKAN_DEVICE = (a text, left out here) (settings.txt)"),
    ("PORT_ONLINE_ADDRESS = 192.0.2.7", "PORT_ONLINE_ADDRESS = (an address) (settings.txt)"),
    ("HALO2_PORT_GAMEPADS = 0", "HALO2_PORT_GAMEPADS = 0 (settings.txt)")]
# what is changed in the folder: nothing; it may not be written in; the check
# is not there; a log that is far too long
REPORT_RUNS = ("as it is", "read only", "no check", "a long log")
# the names of the builds of the program and of play.cmd in them, and what the file says of them
REPORT_BUILDS = {"as it is": (("test build 5", "test build 5"), "The build's name: test build 5"),
                 "a long log": (("test build 4", "test build 5"), "NOT OF ONE BUILD: the program is test build 4, play.cmd is test build 5")}


def run_report(how, images, wine, out, before_start, starts, first_port):
    """make-report.cmd as a made-up player starts it (report_cases.py): what is
    wrong, the seconds and the file"""
    folder = out / re.sub(r"\W+", "-", "report " + how)
    names, named = REPORT_BUILDS.get(how, ((None, None), "The build's name: none"))
    own, data = make_case(folder, images, {"temp": True, "build": names}, starts)
    of_the_game = report_cases.put_game(data)
    home = windows_path(own) if how == "read only" else "C:\\users\\" + report_cases.USER
    places = {"own": windows_path(own), "saves": windows_path(own / "drives"), "copy": windows_path(data), "home": home}
    lines = [line for line, _ in report_cases.lines(True, places)]
    log = report_cases.COPY_LINE + places["copy"] + "\n"
    if how == "a long log":
        log += "".join("a line of the beginning, %d of %s\n" % (i, report_cases.USER) for i in range(40000))
    (own / "log.txt").write_bytes((log + "\n".join(lines)).replace("\n", "\r\n").encode())
    # the game before in the letters of an older Windows
    drive, share = map(report_cases.root_lines, report_cases.ROOTS)
    (own / "log-before.txt").write_bytes((drive + "written by %s.\r\n" % report_cases.PERSON).encode("cp1252"))
    (own / "window.txt").write_bytes((share + "open: 640 x 480 on %s, %s\\x\r\n" % (report_cases.PC, home)).encode())
    (own / "drives" / "settings.txt").write_bytes("\r\n".join(line for line, _ in REPORT_SETTINGS).replace("@DATA@", places["copy"]).replace(
        "@HOME@", home).replace("@USER@", report_cases.USER).encode())
    put_report_files(own)
    if how == "no check":
        (own / PROGRAM).unlink()
    if how == "read only":
        own.chmod(0o555)
    temporary = folder / "temp"
    temporary.mkdir()
    # Wine sets these from the host, so a batch file gives them the made-up person's
    start = folder / "start.cmd"
    start.write_bytes("".join("@set \"%s=%s\"\r\n" % pair for pair in (
        ("TEMP", windows_path(temporary)), ("USERNAME", report_cases.USER), ("USERPROFILE", home), ("USERDOMAIN", report_cases.PC),
        ("COMPUTERNAME", report_cases.PC))).encode() + ("@call \"%s\"\r\n@exit /b %%errorlevel%%\r\n" % windows_path(own / MAKE_REPORT)).encode())
    env = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_", "PORT_", "SOUND_STAND_IN_"))
           and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(WINEDEBUG="-all", LC_ALL=LETTERS_LOCALE, HALO2_PORT_GAMEPAD_LIBRARY=PAD_LIBRARY, WINEDLLOVERRIDES="winepulse.drv,"
               "winealsa.drv,wineoss.drv,winecoreaudio.drv=d", PULSE_SERVER="unix:/nonexistent/port-pc-check",
               HALO2_PORT_SOUND_WINDOWS_LIBRARY="port_test_sound_wave.dll", PORT_PC_CHECK_GRAPHICS=CARD_LIBRARY,
               PORT_PC_CHECK_CARD="Card of " + report_cases.USER, SOUND_STAND_IN_RECORD=windows_path(folder / "sound.pcm"),
               PORT_PC_CHECK_NAME=report_cases.PERSON, PORT_ONLINE_PORT_BASE=str(first_port - PORT_STEP))
    began = time.time()
    p = subprocess.run([wine, "cmd", "/c", windows_path(start)], cwd=folder, env=env, stdin=subprocess.DEVNULL, capture_output=True,
                       timeout=CASE_SECONDS, preexec_fn=before_start)
    seconds = time.time() - began
    own.chmod(0o755)
    screen = p.stdout.decode("latin-1")
    path = (temporary if how == "read only" else own) / REPORT_WHOLE
    if how == "no check":
        good = p.returncode == 1 and "check-pc.exe is not beside this file" in screen and not path.exists()
        return [] if good else ["with no check beside it: status %d, %r" % (p.returncode, screen[-300:])], seconds, screen
    if not path.is_file():
        return ["no %s (status %d, %r)" % (REPORT_WHOLE, p.returncode, screen[-600:])], seconds, screen
    raw = path.read_bytes()
    text = raw.decode("utf-8", "replace").replace("\r\n", "\n")
    found = report_cases.problems(text, True, places, [getpass.getuser(), socket.gethostname(), FOLDER_WORD, FILE_WORD, BYTES_WORD.decode()] + of_the_game)
    if p.returncode:
        found.append("exit status %d" % p.returncode)
    if raw.count(b"\n") != raw.count(b"\r\n") or "\ufffd" in text:
        found.append("the file is not UTF-8 with Windows's line ends")
    for word in ("That is the file to send.", "in your temporary folder" if how == "read only" else "beside this program"):
        if word not in screen:
            found.append("the screen does not say %r" % word)
    if any((own / name).exists() for name in (REPORT,)):
        found.append("%s was written too" % REPORT)
    parts = {title: report_cases.section(text, title) or "" for title in (
        "The build", "Settings", "What the last game's window said", "The game before it", "The check of this PC")}
    settings = [want for _, want in REPORT_SETTINGS if want]
    if sorted(row for row in parts["Settings"].splitlines() if row and not row.startswith(("HALO2_PORT_SOUND_WINDOWS_LIBRARY",
            "HALO2_PORT_GAMEPAD_LIBRARY", "PORT_ONLINE_PORT_BASE"))) != sorted(settings):
        found.append("the settings: %r" % parts["Settings"])
    program = own / GAME_PROGRAM
    size, total = program.stat().st_size, subprocess.run(["cksum"], stdin=open(program, "rb"), capture_output=True, text=True).stdout.split()[0]
    if "Source: " not in parts["The build"] or "The game's program: %s, %d bytes, checksum %s (cksum)" % (GAME_PROGRAM, size, total) not in parts["The build"] or \
            named + "\n" not in parts["The build"]:
        found.append("the build: %r" % parts["The build"])
    for title in ("The game before it", "What the last game's window said"):
        if report_cases.COPY_LINE + report_cases.FOLDER + "\n" + report_cases.FOLDER + "\n" not in parts[title]:
            found.append("a drive or share in " + title)
    label = "(the port's folder)" if home == places["own"] else "(home)"
    if "open: 640 x 480 on (this PC), %s\\" % label not in parts["What the last game's window said"]:
        found.append("the window's words: %r" % parts["What the last game's window said"])
    if "written by (user) (user) (user)-(a word left out)." not in parts["The game before it"]:
        found.append("the log in older letters: %r" % parts["The game before it"])
    if "What check-pc.exe found on this PC" not in parts["The check of this PC"] or "In short: " not in parts["The check of this PC"]:
        found.append("the check's text is not whole")
    if how == "a long log" and (len(raw) > 700000 or not re.search(r"^\(\d+ KB of this file are left out here\)$", text, re.M) or
                                "a line of the beginning, 0 of (user)" not in text):
        found.append("a long log is not cut as it should be: %d bytes" % len(raw))
    return found, seconds, text


def test(args):
    libraries = [args.windows_library] if args.windows_library else list(LIBRARIES)
    items = by_hand_items()
    status = 0
    if len(items) < 20 or any(len(text) < 40 for _, _, text in items) or not by_hand_text().isascii():
        print("by-hand.txt: the README's list reads as %d items" % len(items))
        status = 1
    else:
        print("by-hand.txt: %d items" % len(items))
    unsaid = words_of_the_log()
    print("the words of the last game's log: %s" % ("the sources have a line for each" if not unsaid else "NO LINE HAS " +
                                                    ", ".join(unsaid)))
    status |= bool(unsaid)
    sound = load("port_sound_test", "port/sound/test.py")

    def build(library):
        out = OUT / library
        if out.exists():
            for folder, _, _ in os.walk(out):
                os.chmod(folder, 0o755)                     # (a run that was cut off leaves its locked ones so)
            shutil.rmtree(out)
        builder = Builder(library, out, args.windows_dlls)
        image = builder.program()
        wave = builder.compile("port/sound/outputs_test_library.c",
                               ["-DSTAND_IN_WAVE", "-Iport/runtime/windows", "-fms-extensions"], "stand_in_wave")
        # (the sound's table of names has the music decoder's one call too)
        music = builder.compile("port/sound/music_test_library.c", ["-Iport/runtime/windows", "-fms-extensions"],
                                "stand_in_music")
        extra = [out / "compat_msvc_runtime.obj"] if library == "ucrtbase" else []
        card = builder.compile(SOURCE, FLAGS + ["-DPORT_PC_CHECK_STAND_IN"], "stand_in_card")
        pad = builder.compile(SOURCE, FLAGS + ["-DPORT_PC_CHECK_PAD"], "stand_in_pad")
        game = builder.compile(SOURCE, FLAGS + ["-DPORT_PC_CHECK_GAME"], "stand_in_game")
        sits = builder.compile(SOURCE, FLAGS + ["-DPORT_PC_CHECK_SITS"], "stand_in_sits")
        # (the programs first: a library's import lists take the programs' place)
        images = [image, builder.link(SITS_PROGRAM, builder.objects + [sits]),
                  builder.link(GAME_STAND_IN, [game] + builder.runtime_objects),
                  builder.stand_in(PAD_LIBRARY, PAD_EXPORTS, [pad, builder.host_layer] + extra), builder.stand_in(sound.WINDOWS_STAND_IN, sound.WINDOWS_STAND_IN_EXPORTS,
                                          [wave, music, builder.host_layer] + extra),
                  builder.stand_in(CARD_LIBRARY, CARD_EXPORTS, [card]), builder.stand_in(DECODER_LIBRARY, DECODER_EXPORTS, [card])]
        (out / "build.log").write_text("\n".join(builder.log))
        return builder, images

    with concurrent.futures.ThreadPoolExecutor(len(libraries)) as pool:
        built = dict(zip(libraries, pool.map(build, libraries)))
    builder = built[libraries[0]][0]
    wine, why_not = builder.probe.wine_ready()
    if not wine:
        print("built for %s, not run: %s" % (" and ".join(libraries), why_not))
        return status or 3
    starts = start_files()
    runs = [(library, case) for case in CASES if not args.case or any(words in case[0] for words in args.case) for library in libraries]

    free, taking = (first for first in range(20000, 31000, 10) if ports_free(first)), threading.Lock()

    def own_ports():
        with taking:
            return next(free)

    began, unchecked = time.time(), []

    def one(run, first_port=FIRST_PORT):
        library, case = run
        taken, made = False, ([], 0.0, "")
        for _ in range(4):
            if first_port == FIRST_PORT:
                taken = taken or not ports_free(first_port)
                # (one time for all of these cases together)
                if not wait_for_ports(began + PORTS_SECONDS):
                    break
            made = run_case(case, built[library][1], wine, OUT / library, builder.runtime.no_randomisation, starts, first_port)
            # a game that somebody starts on this PC meanwhile takes these ports too: such a run says nothing, and the case
            # is run again
            if first_port != FIRST_PORT or not any("ports the game uses" in problem for problem in made[0]):
                return made
            taken = taken or not ports_free(first_port)
        if not taken:
            return made         # nobody else had them: the check's own fault
        unchecked.append("%s, %s" % (library, case[0]))
        return [], made[1], made[2]

    # the game's own ports are the whole host's: the run with no fault and
    # the case that holds one take them one after another; every other run
    # has seven of its own, so they go on beside these
    alone = [run for run in runs if "hold port" in run[1][1] or not run[1][1]]
    together = [run for run in runs if run not in alone]
    with concurrent.futures.ThreadPoolExecutor(1) as chain, concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        after = chain.map(one, alone)
        ran = list(zip(together, pool.map(lambda run: one(run, own_ports()), together)))
        ran += list(zip(alone, after))
    if not args.case or "report" in args.case:
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            whole = [(library, ("make-report.cmd, " + how,)) for library in libraries for how in REPORT_RUNS]
            ran += list(zip(whole, pool.map(lambda run: run_report(run[1][0].split(", ", 1)[1], built[run[0]][1], wine, OUT / run[0],
                                                                         builder.runtime.no_randomisation, starts, own_ports()), whole)))
    failing = re.findall(r'result\(FAILED,\s*((?:"(?:[^"\\\n]|\\.)*"\s*)+)', (ROOT / SOURCE).read_text())
    texts = ["".join(re.findall(r'"((?:[^"\\]|\\.)*)"', text)) for text in failing]
    for problem in report_cases.same_texts((ROOT / "port/runtime/windows/report.h").read_text(), (ROOT / "port/runtime/linux/check-pc.sh").read_text()) + \
            report_cases.without_a_step(texts) + (["only %d failing lines were found" % len(texts)] if len(texts) < 60 else []):
        print("the texts: " + problem)
        status = 1
    good = 0
    for (library, case), (problems, seconds, _) in ran:
        if "%s, %s" % (library, case[0]) in unchecked:
            print("%s, %s: NOT CHECKED: another program on this PC, a game most likely, has the game's own ports, %d to %d. End it, "
                  "and start this case again (--case)" % (library, case[0], FIRST_PORT, FIRST_PORT + 6))
            continue
        good += not problems
        print("%s, %s: %s (%.0f s)" % (library, case[0], "passes" if not problems else "FAILS", seconds))
        for problem in problems:
            print("    " + problem)
    print("%d of %d runs pass, %d not checked, %d cases with %s (load %.0f)" % (
        good, len(ran), len(unchecked), len(ran) // len(libraries), " and ".join(libraries), os.getloadavg()[0]))
    return status or (0 if good == len(ran) else 1)


def main():
    sys.path.insert(0, str(ROOT / "port"))
    import test_settings
    test_settings.own(ROOT / "build" / "port" / "pc-check-root", rootless=(PROGRAM,))
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("folder", nargs="?", help="the folder check-pc.exe and by-hand.txt are put into")
    ap.add_argument("--test", action="store_true", help="build it for both C libraries and run it under Wine")
    ap.add_argument("--windows-library", choices=LIBRARIES, help="with --test: only this C library")
    ap.add_argument("--case", action="append", help="with --test: only the cases with these words in their name "
                                                    "(report for make-report.cmd). May be given several times")
    ap.add_argument("--jobs", type=int, default=8, help="with --test: the runs at a time (default 8)")
    ap.add_argument("--windows-dlls", help="the folder of 32-bit Windows DLLs whose export lists make the import "
                                           "libraries (default: Wine's)")
    args = ap.parse_args()
    if bool(args.folder) == args.test:
        ap.error("give a folder, or --test")
    try:
        return test(args) if args.test else make_folder(pathlib.Path(os.path.abspath(args.folder)), args.windows_dlls)
    except RuntimeError as e:
        print("pc_check.py: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
