#!/usr/bin/env python3
"""port/runtime/pc_check.py: makes the program a player starts first on a
Windows PC, and tests it.

    python3 port/runtime/pc_check.py FOLDER

builds port/runtime/windows/pc_check.c as check-pc.exe and puts it into
FOLDER with by-hand.txt, the list of what only a person can see (the items
under "What a person looks at" in port/README.md). FOLDER is best the one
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
ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "pc-check"
PROGRAM, REPORT, LIST = "check-pc.exe", "pc-check.txt", "by-hand.txt"
SOURCE = "port/runtime/windows/pc_check.c"
# the network's host part, the port's own (its shared part needs the voice's
# files too, and pc_check.c has the few calls this check needs of it)
NETWORK = "port/online/online_host_windows.c"
FLAGS = ["-DPORT_ONLINE_NATIVE", "-Iport/runtime/windows"]
LIBRARIES = ("msvcrt", "ucrtbase")
README, README_HEADING = "port/README.md", "### What a person looks at"
ITEM_RE = re.compile(r"^- \*\*(\d+)\. (.+?)\.\*\* (.+)$")

# the test's graphics loader: pc_check.c built again with a define
# (and with two others as the test's gamepad library and as the
# program that stands in for the game's)
PAD_LIBRARY = "port_test_gamepad.dll"
PAD_EXPORTS = {"XInputGetState": "_stand_in_state@8", "XInputSetState": "_stand_in_motors@8",
               "XInputGetBatteryInformation": "_stand_in_battery@12",
               "GetRawInputDeviceList": "_stand_in_devices@12", "GetRawInputDeviceInfoA": "_stand_in_device@16"}
GAME_PROGRAM, GAME_STAND_IN = "halo2-port.exe", "port_test_game.exe"
# (the check with a part that maps a file into the graphics
# memory's second place before its first instruction, and that file's name)
SITS_PROGRAM, SITS_FILE = "port_test_check.exe", "port_test_overlay.dll"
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
        files = [(SOURCE, FLAGS), (NETWORK, FLAGS)] + [("port/runtime/" + n, ()) for n in self.runtime.WINDOWS_RUNTIME]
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
        self.runtime_objects = [obj for obj in objects if obj.stem not in (pathlib.Path(SOURCE).stem, pathlib.Path(NETWORK).stem)]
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


def make_folder(folder, windows_dlls=None):
    """check-pc.exe and by-hand.txt into the player's folder"""
    if folder.exists() and not folder.is_dir():
        print("pc_check.py: %s is not a folder" % folder, file=sys.stderr)
        return 2
    image = Builder("msvcrt", OUT / "msvcrt", windows_dlls).program()
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(image, folder / PROGRAM)
    (folder / LIST).write_bytes(by_hand_text().replace("\n", "\r\n").encode("ascii"))
    print("pc_check.py: %s has %s (%d KB) and %s (%d items)" % (folder, PROGRAM, image.stat().st_size // 1024, LIST,
                                                               len(by_hand_items())))
    print("  on the PC start %s first, with a double click, or drag the folder that holds the game's maps folder onto it; "
          "%s, which it leaves beside itself, is the file to send" % (PROGRAM, REPORT))
    return 0


# ---- the test ----

# words in the made folders' and files' names and bytes: none may come back
FOLDER_WORD, FILE_WORD, BYTES_WORD = "Zyxfolder", "zyxlevel", b"ZYXBYTES"
LETTERS_LOCALE = "C.UTF-8"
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
    "drives": "one with a space and letters of other languages in its name works.",
    "replaced": "A file can be replaced while it is open.",
    "files": "200 small files were written",
    "room": "There is room for the game's copies and saves",
    "lock": "Two copies on one folder take turns",
    "card": "A graphics card can draw the game.",
    "sound": "The sound device opened in",
    "ports": "A second copy of the game on this PC is told when the port is taken.",
    "packets": "Packets arrive inside this PC, also after another copy has gone.",
    "free": "The game's ports (%d to %d) are free.",
}
# lines that come only in the case that asks for them
ONLY_WHEN_ASKED = ("This folder is in a synced one", "This program runs from Windows's temporary folder",
                   "Windows has marked the game's program as downloaded", "The last game ", "The processor drew the last game",
                   "Windows's firewall ", "Windows's privacy settings", "The microphone is switched off",
                   "The battery saver is on", "The battery is low", "A keyboard layout of this PC", "This is a remote desktop",
                   "The way out of this PC is a tunnel", "Windows keeps programs from writing here", "In 10 of the 10 ")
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
LOG_START = "port windows: start-up done; calling main\n"
LOG_CARD = "graphics: Vulkan backend on (a card of @USER@), depth buffer: 24-bit depth and 8-bit stencil\n"
LOG_FAULT = "port windows: crash: exception 0xc0000005 at 0x00401000 in C:\\Users\\@USER@\n"

# the cases: name, what is put in (settings, "folder": what is done to the
# made folders, "data": the folder given), the lines that must come with
# "DID NOT PASS" (or another label before a colon), and GOOD's lines that
# must not come. What does not meet is put into one run together: each has
# a line of its own that must come
CASES = [
    ("as it is", {}, ["not checked:No game was played from this folder yet."], []),
    ("a PC in order, after a good game", {"settings": IN_ORDER, "log": LOG_START + LOG_CARD, "window": "open: 640 x 480\n",
                                          "PORT_PC_CHECK_NETWORK": "one"},
     ["passed:The last game opened its window.", "passed:The last game was drawn through the graphics driver.",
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
        "settings": ["HKLM|%s|Value|Deny" % MICROPHONE] + OTHER_RULES, "PORT_PC_CHECK_NETWORK": "tunnel",
        "PORT_PC_CHECK_PC": "japanese pad-still deaf"},
     ["The way out of this PC is a tunnel (a VPN)", "The microphone is switched off for programs",
      "to know:Windows's firewall has no rule for the game's program yet.",
      "to know:A keyboard layout of this PC writes in a window of its own", "1 of them did not take a speed for the motors",
      "Ctrl+C did not end a program of the port as it should (status 4c)", "spared:21"], ["keys", "break"]),
    ("a last game that stopped at a fault", {"log": LOG_START + LOG_CARD + LOG_FAULT, "folder": "names left"},
     ["The last game ended before its window opened", "The last game stopped at a fault.",
      "2 files with a name that begins with port~ are left", "passed:The last game was drawn through the graphics driver."], ["left"]),
    ("a last game on a full disk, in a folder it may not write in, with its stick pulled out", {
        "window": "open: 640 x 480\n", "log": LOG_START + LOG_CARD + "".join("port runtime: drives: " + line + "\n" for line in (
            "the disk of D:\\@USER@\\n is full: the game could not write its copy of a map",
            "the game may not write in D:\\@USER@\\u, so it can keep no profile",
            "the folder of your copy of the game, E:\\@USER@, is no longer there: its drive was unplugged, or its network is down."))},
     ["The disk ran full in the last game.", "The last game could not write in the folder it keeps its saves",
      "In the last game a disk went away or failed"], []),
    ("a last game with no window, card or sound", {
        "window": "none: no display\n", "log": LOG_START + "graphics: Vulkan backend off, the headless device goes on: none\n" +
        "sound: windows output: no sound device now, silence until one opens\nsound: windows output: a sound device opened, playing "
        "on it\nsound: windows output: no sound device now, silence until one opens\n" +
        "port online: ERROR: cannot bind the game's port 1001 (the host's port 31001): taken\n" * 3},
     ["The last game could open no window", "The processor drew the last game",
      "to know:The last game was without a sound device 2 times and found one again 1 times.",
      "to know:3 of the last game's network ports were taken"], []),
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
     ["data", "executable"]),
    ("a folder without a maps folder", {"data": "maps itself"},
     ["The folder given for the game's files holds no maps folder."], ["data", "executable"]),
    ("a file given for the folder", {"data": "a file"},
     ["What was given as the folder with the game's files is a file."], ["data", "executable"]),
    ("the folder around the right one", {"data": "one further out"},
     ["holds no maps folder, but a folder in it does. Give that one."], ["data", "executable"]),
    ("a maps folder with no map file", {"folder": "other files"}, ["holds files, but no map file."], ["data"]),
    ("a map file with nothing in it", {"folder": "empty map"}, ["1 of the map files are empty"], ["data"]),
    ("no fonts folder", {"folder": "no fonts"}, ["The fonts folder is missing from the maps folder"], []),
    ("no executable of the game beside the maps folder", {"folder": "no executable"},
     ["(default.xbe) is not beside the maps folder. The menus work without it"], ["executable"]),
    ("a file that may not be opened", {"folder": "shut file"},
     ["1 of the files in the maps folder may not be opened by this user"], ["data"]),
    ("no folder given", {"data": None}, ["not checked:No folder with the game's files was given."],
     ["data", "executable"]),
    ("a folder that cannot be written to", {"folder": "read only", "temp": "own"},
     ["Windows does not let a program write here (as under Program Files)", "not checked:Two copies on one folder were not tried"],
     ["drives", "replaced", "files", "room", "lock", "left"]),
    ("opened inside a ZIP file", {"folder": "alone", "temp": "around", "data": None},
     ["This program runs from Windows's temporary folder", "not checked:No folder with the game's files was given."],
     ["program", "data", "executable", "start", "left"]),
    ("in a synced folder", {"synced": "OneDrive"}, ["to know:This folder is in a synced one (OneDrive)."], []),
    ("a synced folder elsewhere", {"synced elsewhere": "OneDrive"}, [], []),
    ("the game's program taken away", {"folder": "no image"}, ["play.cmd is here and the game's program is not"],
     ["program", "start"]),
    ("the game's program cut short", {"folder": "empty image"}, ["The game's program cannot be opened"],
     ["program", "start"]),
    ("no sound device", {"SOUND_STAND_IN_LOSE": SOUND_AWAY}, ["This PC has no sound device now."], ["sound"]),
    ("a sound device another program has", {"SOUND_STAND_IN_LOSE": "0:600000:taken"},
     ["Another program has the sound device to itself."], ["sound"]),
    ("a sound device that plays nothing", {"SOUND_STAND_IN_LOSE": "0:600000:stuck"},
     ["The sound device took half a second of silence and had not played it after 5 s."], ["sound"]),
    ("no network", {"PORT_PC_CHECK_NETWORK": "none"}, ["This PC is on no network now"], []),
    ("no sockets", {"PORT_PC_CHECK_NETWORK": "refused"}, ["Windows gives the game no network"], ["ports", "packets", "free"]),
    ("one of the game's ports held by another program", {"hold port": 31003},
     ["1 of the 7 ports the game uses (31000 to 31006) are held by another program"], ["free"]),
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
    ("a gamepad the library does not know", {"PORT_PC_CHECK_PC": "pad-none pad-other"},
     ["A gamepad or joystick is plugged in (054c:0ce6) that Windows's gamepad library does not know"], ["pad"]),
    ("the same beside one that it knows", {"PORT_PC_CHECK_PC": "pad-other"},
     ["to know:Windows also has 1 gamepad or joystick that its gamepad library does not know (054c:0ce6)."], []),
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


def make_case(folder, images, changes):
    """the made folders of a run: the game's folder with the check and a
    stand-in for the game's program, and a stand-in for the player's files"""
    # (the case started by a batch file has plain names: Wine's batch files
    # read no other letters)
    plain = changes.get("temp") or changes.get("desktop")
    own = folder / (FOLDER_WORD if plain else FOLDER_WORD + " \u0418\u0433\u0440\u044b")
    data = folder / (FOLDER_WORD + "data" if plain else FOLDER_WORD + " data")
    (own / "drives" / "u").mkdir(parents=True)
    (own / "drives" / "u" / "kept.bin").write_bytes(BYTES_WORD)
    (own / "play.cmd").write_text("@rem %s\r\n" % FILE_WORD)
    names = {GAME_STAND_IN: GAME_PROGRAM, SITS_PROGRAM: PROGRAM if "sits" in changes else None}
    for image in images: # (the check itself comes first)
        if names.get(image.name, image.name):
            shutil.copyfile(image, own / names.get(image.name, image.name))
    if "sits" in changes:
        (folder / changes["sits"].replace("@USER@", getpass.getuser()).rstrip("*+")).write_bytes(BYTES_WORD * 100)
    with open(own / GAME_PROGRAM, "ab") as f:
        f.write(BYTES_WORD)
    (data / "maps" / "fonts").mkdir(parents=True)
    for name in ("a.map", "b.map", "c.map"):
        (data / "maps" / (FILE_WORD + name)).write_bytes(BYTES_WORD * 100)
    (data / "default.xbe").write_bytes(BYTES_WORD)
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
        shutil.rmtree(own / "drives")
        own.chmod(0o555)
    for key, name in (("log", "log.txt"), ("window", "window.txt")):
        if key in changes:
            (own / name).write_bytes(changes[key].replace("@USER@", getpass.getuser()).replace("\n", "\r\n").encode())
    given = changes.get("data", "whole")
    given = {"whole": data, "gone": folder / (FOLDER_WORD + " gone"), "maps itself": data / "maps",
             "a file": data / "default.xbe", "one further out": folder, None: None}[given]
    return own, given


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


def run_case(case, images, wine, out, before_start, first_port=FIRST_PORT):
    """one run; its problems, its seconds and its report. before_start: the
    host's address randomisation off, without which Wine's own host side
    sits in the graphics memory's place in some starts (test.py).
    first_port: runs side by side take ports of their own, as each holds
    its seven for a moment"""
    name, changes, wanted, unwanted = case
    folder = out / re.sub(r"\W+", "-", name)
    own, data = make_case(folder, images, changes)
    before = listing(own)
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
               HALO2_PORT_SOUND_WINDOWS_LIBRARY="port_test_sound_wave.dll", PORT_PC_CHECK_GRAPHICS=CARD_LIBRARY,
               PORT_PC_CHECK_CARD="Test Card (one) 3060", SOUND_STAND_IN_RECORD=windows_path(folder / "sound.pcm"))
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
    if changes.get("temp"):
        # Wine keeps the host's TEMP from its programs, so a batch file sets it
        temporary.mkdir(exist_ok=True)
        start = folder / "start.cmd"
        start.write_bytes(("@set \"TEMP=%s\"\r\n@\"%s\"%s\r\n@exit /b %%errorlevel%%\r\n" % (
            windows_path(temporary), windows_path(own / PROGRAM),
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
        held.bind(("127.0.0.1", changes["hold port"]))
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
    # what to do next, where play.cmd is
    if ("drag the folder that holds the game's own maps folder onto play.cmd" in screen) != (own / "play.cmd").is_file():
        problems.append("what to do next is %s" % ("said with no play.cmd" if "onto play.cmd" in screen else "not said"))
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
    after = [f for f in listing(own) if f[0] != REPORT]
    if after != before:
        problems.append("the folder is not as it was: %s" % sorted(set(after) ^ set(before)))
    # (with what ends a folder's name, since one case's may begin as another's)
    left = still_running(str(folder) + "/") or still_running(windows_path(folder) + "\\")
    if left:
        problems.append("still running: %s" % ", ".join(left))
    return problems, seconds, text


def test(args):
    libraries = [args.windows_library] if args.windows_library else list(LIBRARIES)
    items = by_hand_items()
    status = 0
    if len(items) < 20 or any(len(text) < 40 for _, _, text in items) or not by_hand_text().isascii():
        print("by-hand.txt: the README's list reads as %d items" % len(items))
        status = 1
    else:
        print("by-hand.txt: %d items" % len(items))
    sound = load("port_sound_test", "port/sound/test.py")

    def build(library):
        out = OUT / library
        if out.exists():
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
                  builder.stand_in(CARD_LIBRARY, CARD_EXPORTS, [card])]
        (out / "build.log").write_text("\n".join(builder.log))
        return builder, images

    with concurrent.futures.ThreadPoolExecutor(len(libraries)) as pool:
        built = dict(zip(libraries, pool.map(build, libraries)))
    builder = built[libraries[0]][0]
    wine, why_not = builder.probe.wine_ready()
    if not wine:
        print("built for %s, not run: %s" % (" and ".join(libraries), why_not))
        return status or 3
    runs = [(library, case) for case in CASES if not args.case or args.case in case[0] for library in libraries]

    def one(run, first_port=FIRST_PORT):
        library, case = run
        return run_case(case, built[library][1], wine, OUT / library, builder.runtime.no_randomisation, first_port)

    # the game's own ports are the whole host's: the run with no fault and
    # the case that holds one take them one after another; every other run
    # has seven of its own, so they go on beside these
    alone = [run for run in runs if "hold port" in run[1][1] or not run[1][1]]
    together = [run for run in runs if run not in alone]
    with concurrent.futures.ThreadPoolExecutor(1) as chain, concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        after = chain.map(one, alone)
        ran = list(zip(together, pool.map(one, together, range(21000, 31000, 10))))
        ran += list(zip(alone, after))
    good = 0
    for (library, case), (problems, seconds, _) in ran:
        good += not problems
        print("%s, %s: %s (%.0f s)" % (library, case[0], "passes" if not problems else "FAILS", seconds))
        for problem in problems:
            print("    " + problem)
    print("%d of %d runs pass, %d cases with %s (load %.0f)" % (good, len(ran), len(ran) // len(libraries),
                                                              " and ".join(libraries), os.getloadavg()[0]))
    return status or (0 if good == len(ran) else 1)


def main():
    sys.path.insert(0, str(ROOT / "port"))
    import test_settings
    test_settings.own(ROOT / "build" / "port" / "pc-check-root", rootless=(PROGRAM,))
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("folder", nargs="?", help="the folder check-pc.exe and by-hand.txt are put into")
    ap.add_argument("--test", action="store_true", help="build it for both C libraries and run it under Wine")
    ap.add_argument("--windows-library", choices=LIBRARIES, help="with --test: only this C library")
    ap.add_argument("--case", help="with --test: only the cases with these words in their name")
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
