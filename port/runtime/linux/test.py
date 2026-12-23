#!/usr/bin/env python3
"""port/runtime/linux/test.py: tests check-pc.sh, the check of a Linux PC,
and play.sh, the game's start file there.

    python3 port/runtime/linux/test.py [CASE ...]

For the check it makes up a folder that stands in front of the system's places for each PC
(CASES): one in order, and ones that lack a thing or have one wrong. The
check runs on each with the small programs of this system that say what
the PC is (uname, ldconfig, getconf, df) replaced by stand-ins, in a folder
whose names hold words that must not come back. Of every run it checks the
exit status, that each line the case must give is there, that every other
line is the one of the PC in order, the command to install what is missing,
and that the text file is what the screen said, plain and with no name of
the user or the folders in it. No program of the PC's own shows a window:
a stand-in for the message program writes down what it was given.

play.sh runs in a folder folder.py made, with a script in the game's place
that writes down what it was started with (play_checks).

Every shell on this system out of SHELLS runs every case.
"""

import concurrent.futures
import getpass
import os
import pathlib
import re
import shutil
import socket
import subprocess
import sys
import time

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "port" / "runtime" / "linux" / "check-pc.sh"
OUT = ROOT / "build" / "port" / "pc-check-linux"
# the newest version of the C library the program may ask for, 2.N: Ubuntu
# 22.04 has 2.35, Debian 12 has 2.36
NEWEST_LIBRARY = 34
SHELLS = ("dash", "bash", "ksh", "mksh", "zsh")
# words of the made folders that must not come back
SECRET = "Zyx folder \u0418\u0433\u0440\u044b"
ELF_32, ELF_64 = b"\x7fELF\x01\x01\x01" + bytes(57), b"\x7fELF\x02\x01\x01" + bytes(57)
FOLDER_32, FOLDER_64 = "/usr/lib/i386-linux-gnu", "/usr/lib/x86_64-linux-gnu"
LIBRARIES = ("libm.so.6", "libSDL2-2.0.so.0", "libvulkan.so.1", "libpulse-simple.so.0",
             "libasound.so.2", "libavcodec.so.60", "libvulkan_radeon.so", "libvulkan_intel.so", "libvulkan_lvp.so", "libGLX_nvidia.so.0")
SYSTEMS = {
    "ubuntu": 'PRETTY_NAME="Ubuntu 24.04 LTS"\nVERSION_ID="24.04"\nVERSION_CODENAME=noble\nID=ubuntu\nID_LIKE=debian\nUBUNTU_CODENAME=noble\n',
    "ubuntu 22": 'PRETTY_NAME="Ubuntu 22.04.5 LTS"\nVERSION_ID="22.04"\nID=ubuntu\nID_LIKE=debian\nUBUNTU_CODENAME=jammy\n',
    "ubuntu 26": 'PRETTY_NAME="Ubuntu 26.04 LTS"\nVERSION_ID="26.04"\nID=ubuntu\nID_LIKE=debian\n',
    "mint": 'ID=linuxmint\nID_LIKE="ubuntu debian"\nPRETTY_NAME="Linux Mint 22"\nVERSION_ID="22"\nVERSION_CODENAME=wilma\nUBUNTU_CODENAME=noble\n',
    "mint debian": 'ID=linuxmint\nID_LIKE=debian\nPRETTY_NAME="LMDE 6 (faye)"\nVERSION_ID="6"\nVERSION_CODENAME=faye\nDEBIAN_CODENAME=bookworm\n',
    "debian": 'ID=debian\nPRETTY_NAME="Debian GNU/Linux 13 (trixie)"\nVERSION_ID="13"\nVERSION_CODENAME=trixie\n',
    "debian 11": 'ID=debian\nPRETTY_NAME="Debian GNU/Linux 11 (bullseye)"\nVERSION_ID="11"\nVERSION_CODENAME=bullseye\n',
    "debian testing": 'ID=debian\nPRETTY_NAME="Debian GNU/Linux forky/sid"\nVERSION_CODENAME=forky\n',
    "fedora": 'ID=fedora\nPRETTY_NAME="Fedora Linux 43 (Workstation Edition)"\nVERSION_ID=43\n',
    "alma": 'ID="almalinux"\nID_LIKE="rhel centos fedora"\nPRETTY_NAME="AlmaLinux 10.1"\nVERSION_ID="10.1"\n',
    "leap": 'ID="opensuse-leap"\nID_LIKE="suse opensuse"\nPRETTY_NAME="openSUSE Leap 15.6"\nVERSION_ID="15.6"\n',
    "leap 16": 'ID="opensuse-leap"\nID_LIKE="suse opensuse"\nPRETTY_NAME="openSUSE Leap 16.0"\nVERSION_ID="16.0"\n',
    "arch": 'ID=arch\nPRETTY_NAME="Arch Linux"\n',
    "suse": 'ID="opensuse-tumbleweed"\nID_LIKE="opensuse suse"\nPRETTY_NAME="openSUSE Tumbleweed"\nVERSION_ID="20261220"\n',
    "other": 'ID=slack\nPRETTY_NAME="A system of its own"\n',
}
DEBIAN = "    sudo dpkg --add-architecture i386\n    sudo apt update\n    sudo apt install "

# what a PC in order has; a case changes some of it
ORDER = {
    "system": "ubuntu", "machine": "x86_64", "library": "glibc 2.39", "loader": 0,
    "lacks": (),              # libraries that are here in their 64-bit form alone
    "without": {},            # what a library needs in turn and lacks
    "listed": True,           # whether ldconfig lists them
    "ostree": False,          # a system whose own part is one image
    "packages": (),           # the libavcodec packages the system's own list has
    "music": None,            # the decoder's library under another version
    "cards": ("0x1002",), "nvidia": None, "drivers": ("libvulkan_radeon.so", "libvulkan_lvp.so"), "node": 0o666,
    "pads": (("event5", 0o644),), "room": 90000, "writes": True, "log": None,
    "desktop": True, "window": False,
    "started": "with words",  # or "a double click": the program and the copy found by the script itself
    "program": "starts",      # the game's program: None: not given
    "data": True, "needs": 34,
    "copy": ("Maps", "Default.xbe"),  # the player's own files, in letters of any case
    "xbe": False,             # whether a setting names the executable
    "home": "set",            # "listed": the list of users alone has it; "none": nothing does
}

NO_MUSIC = "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form"
NO_PACKAGE = ("to know", "This check does not know the decoder's package on this release")

# a case: its name, what differs from ORDER, the lines it must give
# (a label and the words' beginning; in place of the line of the PC in
# order at the same part, or added), and the packages it must name
CASES = [
    ("a PC in order", {}, [], None),
    ("no libraries in the loader's list", {"listed": False}, [], None),
    ("no word of a program", {"program": None}, [("to know", "The C library is version 2.39.")], None),
    ("no desktop", {"desktop": False}, [("DID NOT PASS", "This was not started from a desktop")], None),
    ("a 32-bit system", {"machine": "i686"}, [("DID NOT PASS", "This is a 32-bit system.")], None),
    ("another processor", {"machine": "aarch64"}, [("DID NOT PASS", "This PC's processor is no x86 one (aarch64)")], None),
    ("another C library", {"library": None}, [("DID NOT PASS", "This system's C library is not the GNU one")], None),
    ("an older system", {"library": "glibc 2.31"}, [("DID NOT PASS", "The game's program was made for a newer system: it "
                                                    "needs version 2.34 of the C library, and this system has 2.31.")], None),
    ("no 32-bit programs", {"loader": None, "lacks": LIBRARIES, "program": "refused"}, [
        ("DID NOT PASS", "This system has no 32-bit programs' C library"),
        ("DID NOT PASS", "The game's program does not start without this library in its 32-bit form: libm.so.6."),
        ("DID NOT PASS", "The window library (SDL 2) is not here"), ("DID NOT PASS", "The graphics drivers' loader (Vulkan) is not"),
        ("DID NOT PASS", "No graphics card's driver is here in its 32-bit form (2 in the 64-bit form alone): the processor"),
        ("DID NOT PASS", "No sound library is here"), ("DID NOT PASS", NO_MUSIC),
        ("DID NOT PASS", "The game's program does not start here: no 32-bit program does."),
    ], DEBIAN + "libc6:i386 libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 "
       "libpulse0:i386 libavcodec60:i386"),
    ("32-bit programs switched off", {"loader": 2, "program": "refused"}, [
        ("DID NOT PASS", "This system's kernel starts no 32-bit programs."),
        ("DID NOT PASS", "The game's program does not start here: no 32-bit program does.")], None),
    ("no mathematical library", {"lacks": ("libm.so.6",), "program": "library"}, [
        ("DID NOT PASS", "The game's program does not start without this library in its 32-bit form: libm.so.6."),
        ("DID NOT PASS", "The game's program does not start here (status 127: the library libm.so.6 is not here"),
    ], DEBIAN + "libc6:i386"),
    ("no window library", {"lacks": ("libSDL2-2.0.so.0",)}, [
        ("DID NOT PASS", "The window library (SDL 2) is not here in its 32-bit form.")], DEBIAN + "libsdl2-2.0-0:i386"),
    ("half a window library", {"without": {"libSDL2-2.0.so.0": "libX11.so.6"}}, [
        ("DID NOT PASS", "The 32-bit window library (SDL 2) is here, but not what it needs in turn: libX11.so.6.")],
     DEBIAN + "libsdl2-2.0-0:i386"),
    ("no driver's loader", {"lacks": ("libvulkan.so.1",)}, [
        ("DID NOT PASS", "The graphics drivers' loader (Vulkan) is not here")], DEBIAN + "libvulkan1:i386"),
    ("no 32-bit driver, Intel's card, Fedora", {"system": "fedora", "cards": ("0x8086",), "lacks": (
        "libvulkan_radeon.so", "libvulkan_intel.so"), "drivers": ("libvulkan_intel.so", "libvulkan_lvp.so")}, [
        ("DID NOT PASS", "No graphics card's driver is here in its 32-bit form (1 in the 64-bit form alone), only the one with "
         "which the processor draws")], "    sudo dnf install mesa-vulkan-drivers.i686"),
    ("no driver at all, Arch", {"system": "arch", "drivers": ()}, [
        ("DID NOT PASS", "No graphics card's driver is here in its 32-bit form: the processor")],
     "    sudo pacman -Syu lib32-vulkan-radeon"),
    ("NVIDIA's driver, Ubuntu", {"cards": ("0x10de",), "nvidia": 580, "lacks": ("libGLX_nvidia.so.0",),
                                "drivers": ("libGLX_nvidia.so.0", "libvulkan_lvp.so")}, [
        ("DID NOT PASS", "No graphics card's driver is here in its 32-bit form (1 in the 64-bit form alone), only")],
     DEBIAN + "libnvidia-gl-580:i386"),
    ("NVIDIA's driver, Debian", {"system": "debian", "cards": ("0x10de",), "nvidia": 550, "drivers": ()}, [
        ("DID NOT PASS", "No graphics card's driver")], DEBIAN + "nvidia-vulkan-icd:i386"),
    ("NVIDIA's driver in order", {"cards": ("0x8086", "0x10de"), "nvidia": 580, "drivers": ("libGLX_nvidia.so.0",)}, [], None),
    ("NVIDIA's driver without its card", {"cards": ("0x8086",), "drivers": ("libGLX_nvidia.so.0",)}, [
        ("DID NOT PASS", "No graphics card's driver is here")], DEBIAN + "mesa-vulkan-drivers:i386"),
    ("the card's device closed", {"node": 0}, [("DID NOT PASS", "Your account may not use the graphics card")], None),
    ("the sound card's library alone", {"system": "suse", "lacks": ("libpulse-simple.so.0",)}, [
        ("passed", "The sound card's library (ALSA) is here")], "    sudo zypper install libpulse0-32bit"),
    ("no sound library", {"system": "other", "lacks": ("libpulse-simple.so.0", "libasound.so.2")}, [
        ("DID NOT PASS", "No sound library is here")],
     "What is missing: the 32-bit (i386 or i686) packages of your system for\n    libpulse-simple.so.0"),
    ("half a music decoder", {"without": {"libavcodec.so.60": "libvpx.so.9"}}, [
        ("DID NOT PASS", "The game's music will be silent: its decoder, the 32-bit libavcodec, is here, but not what it needs in "
         "turn: libvpx.so.9.")], DEBIAN + "libavcodec60:i386"),
    ("the newest music decoder", {"system": "arch", "music": "libavcodec.so.63"}, [], None),
    ("the music decoder under its second number", {"system": "leap", "music": "libavcodec.so.58.134"}, [], None),
    ("a music decoder that is too old", {"music": "libavcodec.so.57"}, [("DID NOT PASS", NO_MUSIC)], DEBIAN + "libavcodec60:i386"),
] + [
    ("no music decoder, " + system, dict({"system": system, "lacks": ("libavcodec.so.60",)}, **more), [("DID NOT PASS", NO_MUSIC)] + told, command)
    for system, more, told, command in (
        ("ubuntu", {}, [], DEBIAN + "libavcodec60:i386"), ("ubuntu 22", {}, [], DEBIAN + "libavcodec58:i386"),
        ("ubuntu 26", {}, [], DEBIAN + "libavcodec62:i386"), ("mint", {}, [], DEBIAN + "libavcodec60:i386"),
        ("mint debian", {}, [], DEBIAN + "libavcodec59:i386"), ("debian 11", {}, [], DEBIAN + "libavcodec58:i386"),
        ("debian", {}, [], DEBIAN + "libavcodec61:i386"),
        ("debian testing", {}, [NO_PACKAGE], None),
        ("debian testing", {"packages": ("62", "63", "64")}, [], DEBIAN + "libavcodec63:i386"),
        ("ubuntu", {"packages": ("61", "-extra61")}, [], DEBIAN + "libavcodec61:i386"),
        ("fedora", {}, [], "    sudo dnf install libavcodec-free.i686"), ("alma", {}, [NO_PACKAGE], None),
        ("fedora", {"ostree": True}, [], "    sudo rpm-ostree install libavcodec-free.i686"),
        ("suse", {}, [], "    sudo zypper install libavcodec62-32bit"), ("leap", {}, [], "    sudo zypper install libavcodec58_134-32bit"),
        ("leap 16", {}, [NO_PACKAGE], None),
        ("arch", {}, [("to know", "The decoder's package on this system is lib32-ffmpeg, from the AUR; pacman alone")], None),
        ("other", {}, [], "What is missing: the 32-bit (i386 or i686) packages of your system for\n    libavcodec, version 58 to 63"))
] + [
    ("no gamepad", {"pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("a gamepad that is closed", {"pads": (("event5", 0o644), ("event7", 0))}, [
        ("DID NOT PASS", "1 of 2 gamepads may not be read by your account.")], None),
    ("a folder that takes nothing", {"writes": False}, [("DID NOT PASS", "The folder cannot be written to")], None),
    ("such a folder in a home that no variable names", {"writes": False, "home": "listed"}, [
        ("DID NOT PASS", "The folder cannot be written to")], None),
    ("such a folder beside the program, for a user with no home", {"writes": False, "home": "none"}, [
        ("DID NOT PASS", "The folder cannot be written to")], None),
    ("little room", {"room": 300}, [("DID NOT PASS", "The folder's disk has 300 MB free.")], None),
    ("a crash before", {"log": "port runtime: the game crashed: a bad address (signal 11), a read of 0x00000000, at "
                               "0x08050000; callers 0x08051234\n"}, [
        ("to know", "The last game started with no terminal ended in a crash: a bad address (signal 11).")], None),
    ("a program with no mark", {"program": "no mark"}, [("DID NOT PASS", "The game's program is not marked as one")], None),
    ("a disk that runs no programs", {"program": "no programs"}, [("DID NOT PASS", "This folder is on a disk that runs no programs")], None),
    ("no program there", {"program": "nothing"}, [
        ("to know", "The C library is version 2.39."), ("DID NOT PASS", "The game's program could not be opened.")], None),
    ("the wrong folder of files", {"program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy")], None),
    ("no executable beside the maps", {"copy": ("maps",)}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not beside the maps folder.")], None),
    ("a double click", {"started": "a double click"}, [], None),
    ("a double click, a user with no home", {"started": "a double click", "home": "none"}, [], None),
    ("a double click, no executable beside the maps", {"started": "a double click", "copy": ("maps",)}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not beside the maps folder.")], None),
    ("a double click, the wrong folder of files", {"started": "a double click", "program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy of the game's files.")], None),
    ("an executable that a setting names", {"copy": ("maps",), "xbe": True}, [], None),
    ("no fixed memory", {"program": "memory"}, [("DID NOT PASS", "The game's program starts and cannot have the memory")], None),
    ("a double click", {"window": True, "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("a double click on an older desktop", {"window": "file", "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
]
# the lines of the PC in order a case's line stands in place of: by the
# case's line's beginning, the beginnings of those that go
INSTEAD = [
    ("The C library is version", ["The C library is new enough", "The game's program starts here", "The folder of your copy"]),
    ("Your copy of the game's exec", ["Your copy of the game's exec"]),
    ("This was not started", ["There is a desktop"]), ("This is a 32-bit", ["A 64-bit system"]), ("This PC's proc", ["A 64-bit system"]),
    ("This system's C library", ["The C library is new"]), ("The game's program was made", ["The C library is new"]),
    ("This system has no 32-bit", ["32-bit programs start"]), ("This system's kernel", ["32-bit programs start"]),
    ("The game's program does not start without", ["The library the game's"]),
    ("The game's program does not start here", ["The game's program starts here", "The folder of your copy"]),
    ("The window library (SDL 2) is not", ["The window library"]), ("The 32-bit window library", ["The window library"]),
    ("The graphics drivers' loader (Vulkan) is not", ["The graphics drivers' loader"]),
    ("No graphics card's driver", ["A graphics card's driver"]), ("Your account may not", ["Your account may use"]),
    ("The game's music will", ["The music's decoder"]),
    ("The sound card's library", ["The sound library"]), ("No sound library", ["The sound library"]),
    ("The library that plays the game's music (libavcodec)", ["The library that plays the game's music is here"]),
    ("This folder is on a disk", ["The game's program starts here", "The folder of your copy"]),
    ("No gamepad", ["Gamepads that"]), ("1 of 2 gamepads", ["Gamepads that"]),
    ("The folder cannot", ["The folder can be"]), ("The folder's disk has 300", ["The folder's disk has room"]),
    ("The game's program is not marked", ["The game's program starts here", "The folder of your copy"]),
    ("The game's program could", ["The game's program starts here", "The folder of your copy"]),
    ("Something is wrong", ["The folder of your copy", "Your copy of the game's exec"]),
    ("The game's program starts and", ["The game's program starts here", "The folder of your copy"]),
]
LINE_RE = re.compile(r"^  (passed|DID NOT PASS|to know|not checked| {12})\s+(\S.*)$")


def script(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\n" + text)
    path.chmod(0o755)


def make_pc(folder, pc):
    """the made-up PC: its system's places under folder/system, the stand-ins
    under folder/bin; the arguments the check is started with"""
    system, tools, home = folder / "system", folder / "bin", folder / "home"
    for place in ("etc", "usr/share/vulkan/icd.d", "dev/dri", "dev/input", "proc/bus/input", "sys/bus/pci/devices", "lib"):
        (system / place).mkdir(parents=True)
    home.mkdir()
    if pc["ostree"]:
        (system / "run").mkdir()
        (system / "run/ostree-booted").write_bytes(b"")
    (system / "etc/os-release").write_text(SYSTEMS[pc["system"]])
    listed = ["2 libs found in cache `/etc/ld.so.cache'"]
    for name in LIBRARIES:
        for place, kind, flags in ((FOLDER_64, ELF_64, "libc6,x86-64"), (FOLDER_32, ELF_32, "libc6")):
            if kind == ELF_32 and name in pc["lacks"]:
                continue
            if kind == ELF_32 and pc["music"] and name == "libavcodec.so.60":
                name = pc["music"]
            (system / place[1:]).mkdir(parents=True, exist_ok=True)
            (system / place[1:] / name).write_bytes(kind)
            listed.append("\t%s (%s) => %s/%s" % (name, flags, place, name))
    script(tools / "ldconfig", "cat <<'END'\n%s\nEND\n" % "\n".join(listed) if pc["listed"] else "exit 1\n")
    if pc["loader"] is not None:
        turns = "".join("*/%s) echo '\t%s => not found' ;;\n" % turn for turn in pc["without"].items())
        script(system / "lib/ld-linux.so.2", "[ \"$1\" = --list ] || exit %d\ncase $2 in\n%s*) echo '\tlibc.so.6 => /lib/libc.so.6 "
               "(0xf7d00000)' ;;\nesac\n" % (pc["loader"], turns))
    script(tools / "apt-cache", "".join("echo 'libavcodec%s - a library'\n" % number for number in pc["packages"]) or "exit 1\n")
    script(tools / "uname", "echo %s\n" % pc["machine"])
    script(tools / "getconf", "echo %s\n" % pc["library"] if pc["library"] else "exit 1\n")
    script(tools / "df", "echo 'Filesystem 1024-blocks Used Available Capacity Mounted on'\necho '/dev/made 200000000 1 %d 1%% /a'\n"
           % (pc["room"] * 1024))
    script(tools / "zenity", "{ printf '%s\\n' \"$@\"; cat; } > \"$PORT_TEST_SHOWN\"\n")
    for number, maker in enumerate(("0x15ad",) + pc["cards"]):
        card = system / "sys/bus/pci/devices" / ("0000:0%d:00.0" % number)
        card.mkdir()
        # the first is no graphics card
        (card / "class").write_text("0x030000\n" if number else "0x020000\n")
        (card / "vendor").write_text(maker + "\n")
    if pc["nvidia"]:
        (system / "proc/driver/nvidia").mkdir(parents=True)
        (system / "proc/driver/nvidia/version").write_text(
            "NVRM version: NVIDIA UNIX x86_64 Kernel Module  %d.95.05  Tue Sep 23 10:11:16 UTC 2025\nGCC version: 14\n" % pc["nvidia"])
    for name in pc["drivers"]:
        # one with its name alone and one with its whole place, as they come
        library = name if name != "libvulkan_lvp.so" else "%s/%s" % (FOLDER_32, name)
        (system / "usr/share/vulkan/icd.d" / (name + ".json")).write_text(
            '{\n    "ICD": {\n        "api_version": "1.4.0",\n        "library_path": "%s"\n    },\n'
            '    "file_format_version": "1.0.0"\n}\n' % library)
    (system / "dev/dri/renderD128").write_bytes(b"")
    (system / "dev/dri/renderD128").chmod(pc["node"])
    pads = ["N: Name=\"A keyboard\"\nH: Handlers=sysrq kbd event3 leds\n"]
    for number, (event, mode) in enumerate(pc["pads"]):
        pads.append("N: Name=\"A gamepad\"\nH: Handlers=%s js%d\n" % (event, number))
        (system / "dev/input" / event).write_bytes(b"")
        (system / "dev/input" / event).chmod(mode)
    (system / "proc/bus/input/devices").write_text("\n".join(pads))
    if pc["home"] != "set":
        script(tools / "getent", "echo 'player:x:1000:1000::%s:/bin/sh'\n" % home if pc["home"] == "listed" else "exit 2\n")
    saves = (folder if pc["home"] == "none" else home) / ".local/share/halo2-port"
    if pc["log"] or not pc["writes"]:
        saves.mkdir(parents=True)
    if pc["log"]:
        (saves / "log.txt").write_text(pc["log"])
    if not pc["writes"]:
        saves.chmod(0o555)
    if not pc["program"]:
        return []
    program, data = folder / "the game", folder / "copy"
    data.mkdir()
    for name in pc["copy"]:
        (data / name).mkdir() if name.lower() == "maps" else (data / name).write_bytes(b"")
    if pc["program"] != "nothing":
        ends = {"starts": "exit 0", "no mark": "exit 0", "no programs": "exit 0", "data": "echo 'port link: game data: the folder is wrong' >&2; exit 1",
                "memory": "exit 2",
                # a kernel that refuses the program makes a shell try it as a script
                "refused": "exit 2",
                "library": "echo \"$0: error while loading shared libraries: libm.so.6: cannot open shared object file: No "
                           "such file\" >&2; exit 127"}[pc["program"]]
        script(program, "# GLIBC_2.4 GLIBC_2.%d GLIBC_2.17\n[ \"$HALO2_PORT_DATA_CHECK\" ] && [ -d \"$HALO2_PORT_DRIVE_D\" ] || exit 9\n%s\n"
               % (pc["needs"], ends))
        if pc["program"] in ("no mark", "no programs"):
            program.chmod(0o644)
        if pc["program"] == "no programs":
            # the mark is there and the system still says that it cannot be started
            script(tools / "ls", "echo '-rwxr-xr-x 1 player player 100 Jan  1 00:00 a program'\n")
    return [str(program), str(data)]


def said(text):
    """[(label, words)] of a report's lines, each folded one whole again"""
    lines = []
    for row in text.splitlines():
        m = LINE_RE.match(row)
        if m and m.group(1).strip():
            lines.append([m.group(1), m.group(2)])
        elif m and lines:
            lines[-1][1] += " " + m.group(2)
    return [tuple(line) for line in lines]


def run_case(shell, number, case):
    name, differs, _, _ = case
    pc = dict(ORDER, **differs)
    folder = OUT / shell / ("%02d" % number) / SECRET
    folder.mkdir(parents=True)
    words = make_pc(folder, pc)
    place = folder / "place"
    place.mkdir()
    shutil.copy(SCRIPT, place / "check-pc.sh")
    shown = folder / "shown.txt"
    env = {"HOME": str(folder / "home") if pc["home"] == "set" else "", "PATH": "%s:/usr/bin:/bin" % (folder / "bin"), "PORT_PC_CHECK_ROOT": str(folder / "system"),
           "PORT_TEST_SHOWN": str(shown), "USER": getpass.getuser(), "LANG": "de_DE.UTF-8"}
    if pc["desktop"]:
        env["DISPLAY"] = ":port-test"
    if pc["xbe"]:
        env["HALO2_PORT_XBE"] = str(folder / "elsewhere.xbe")
    if pc["started"] == "a double click" and words:
        # no words: the program lies beside the script, and play.sh has
        # written down where the copy is
        saves = (place if pc["home"] == "none" else folder / "home") / ".local/share/halo2-port"
        saves.mkdir(parents=True, exist_ok=True)
        (saves / "data-folder.txt").write_text(words[1] + "\n")
        shutil.copy(words[0], place / "halo2-port")
        words = []
    command = [shutil.which(shell), "check-pc.sh"] + words
    # with no reader: the null device, or the file of every program's words
    out = open(str(folder / ".xsession-errors") if pc["window"] == "file" else os.devnull, "w") if pc["window"] else subprocess.PIPE
    p = subprocess.run(command, env=env, cwd=str(place), stdin=subprocess.DEVNULL, text=True, errors="replace", timeout=60,
                       stdout=out, stderr=subprocess.PIPE)
    if pc["window"]:
        out.close()
    text = (place / "pc-check.txt").read_text() if (place / "pc-check.txt").exists() else ""
    window = shown.read_text() if shown.exists() else ""
    for home in (folder / "home", folder):
        if (home / ".local/share/halo2-port").exists():
            (home / ".local/share/halo2-port").chmod(0o755)
    return {"status": p.returncode, "screen": p.stdout, "errors": p.stderr, "text": text, "window": window}


def problems(case, run, order):
    """what is wrong with a case's run; order: the lines of the PC in order"""
    name, differs, lines, packages = case
    pc, wrong = dict(ORDER, **differs), []
    got = said(run["text"])
    gone = [begin for label, words in lines for start, begins in INSTEAD if words.startswith(start) for begin in begins]
    if pc["xbe"] or not pc["program"]:
        gone.append("Your copy of the game's exec")  # nothing is said of it
    want = [line for line in order if not any(line[1].startswith(begin) for begin in gone)]
    if pc["system"] != ORDER["system"]:
        want = [(label, re.sub(r"(processors: ).*\.", r"\1NAME.", words)) for label, words in want]
        got = [(label, re.sub(r"(processors: ).*\.", r"\1NAME.", words)) for label, words in got]
    for label, words in lines:
        found = [line for line in got if line[0] == label and line[1].startswith(words)]
        if len(found) != 1:
            wrong.append("no line, or more than one: %s: %s" % (label, words))
        got = [line for line in got if line not in found]
    wrong += ["a line that must not be: %s: %s" % line for line in got if line not in want]
    wrong += ["a line that lacks: %s: %s" % line for line in want if line not in got]
    failed = sum(1 for label, _ in lines if label == "DID NOT PASS")
    if run["status"] != (1 if failed else 0):
        wrong.append("it ends with %s" % run["status"])
    if ("What did not pass: %d." % failed if failed else "All passed.") not in run["text"]:
        wrong.append("the count at the end")
    if packages and packages + "\n" not in run["text"] or not packages and "What is missing" in run["text"]:
        wrong.append("the packages: %r" % run["text"].split("What is missing", 1)[-1][:300] if "What is missing" in run["text"] else
                     "no packages")
    if run["errors"]:
        wrong.append("on the standard error: %r" % run["errors"][:300])
    if pc["window"]:
        if not run["window"].endswith(run["text"]) or "--text-info" not in run["window"]:
            wrong.append("the message window's words are not the text's")
    elif not run["screen"].startswith(run["text"]) or not run["text"] or run["window"]:
        wrong.append("the screen's words are not the text's, or a window came")
    try:
        run["text"].encode("ascii")
    except UnicodeEncodeError:
        wrong.append("the text is not plain")
    for word in ("Zyx", str(ROOT), "/home", getpass.getuser(), socket.gethostname()):
        if word and word in run["text"]:
            wrong.append("the text holds a name")
    # (a command to copy is one line, however long)
    if max([len(row) for row in run["text"].splitlines() if not row.startswith("    ")] or [0]) > 100:
        wrong.append("a line of the text is too long")
    return wrong


# the settings play.sh makes, and one it leaves as it is
PLAY_SETTINGS = {"HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_NEEDED": "1", "HALO2_PORT_WINDOW_TITLE_RATE": "1", "HALO2_PORT_GRAPHICS": "vulkan",
                 "HALO2_PORT_SOUND_OUTPUT": "auto"}


class Play:
    """a player's folder made by folder.py, their copy of the game and their
    home, all under names that a careless script trips over"""

    def __init__(self, shell, number):
        self.shell, self.base = shell, OUT / shell / ("play-%02d" % number)
        self.folder, self.copy, self.home = self.base / "a \"b\" $c `d` 100% \\e '\u0418'", self.base / "my copy", self.base / "home"
        self.started, self.shown, self.tools = self.base / "started.txt", self.base / "shown.txt", self.base / "bin"
        (self.copy / "maps").mkdir(parents=True)
        self.home.mkdir()
        program = self.base / "image-run.elf"
        program.write_bytes(ELF_32[:18] + b"\x03\x00" + ELF_32[20:])
        made = subprocess.run([sys.executable, str(SCRIPT.parent / "folder.py"), str(self.folder), str(program)],
                              capture_output=True, text=True)
        self.made = made.returncode == 0 and sorted(p.name for p in self.folder.iterdir()) == ["READ ME FIRST.txt", "check-pc.sh", "halo2-port", "play.sh"] \
            and all(os.access(p, os.X_OK) for p in self.folder.iterdir() if p.suffix != ".txt")
        self.game()
        self.window("exit 1")

    def game(self, status=0):
        script(self.folder / "halo2-port", "env | grep '^HALO2_PORT_' | sort > \"$PORT_TEST_STARTED\"\nexit %d\n" % status)

    def window(self, asked):
        """the stand-in for the message program; asked: its answer when it
        asks for a folder"""
        script(self.tools / "zenity", "case $1 in --file-selection) %s ;; esac\n{ printf '%%s\\n' \"$@\"; cat; } > \"$PORT_TEST_SHOWN\"\n"
               % asked)

    def start(self, *words, desktop=True, errors=subprocess.PIPE, command=None, cwd=None, **settings):
        for file in (self.started, self.shown):
            if file.exists():
                file.unlink()
        env = {"HOME": str(self.home), "PATH": "%s:/usr/bin:/bin" % self.tools, "PORT_TEST_STARTED": str(self.started),
               "PORT_TEST_SHOWN": str(self.shown), "LANG": "C.UTF-8"}
        if desktop:
            env["DISPLAY"] = ":port-test"
        p = subprocess.run((command or [shutil.which(self.shell), str(self.folder / "play.sh")]) + list(words),
                           env=dict(env, **settings), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=errors, text=True,
                           cwd=str(cwd or self.base), timeout=60)
        self.status, self.said, self.output = p.returncode, p.stderr or "", p.stdout
        self.window_text = self.shown.read_text() if self.shown.exists() else ""
        rows = self.started.read_text().splitlines() if self.started.exists() else None
        self.settings = None if rows is None else dict(row.split("=", 1) for row in rows)
        return self

    def plays(self, copy=None, **more):
        """the game was started with this copy and the settings of every start"""
        return self.settings == dict(PLAY_SETTINGS, HALO2_PORT_DRIVE_D=str(copy or self.copy), **more)

    def refused(self, words):
        return self.status == 1 and self.settings is None and words in (self.said or self.window_text)


def with_runtime(source, program):
    """a 32-bit program of this source and the whole runtime, as port/link.py
    links the game: what start-up functions there are and in which order is
    part of what is tested. What went wrong, or nothing"""
    folder = OUT / "runtime"
    files = sorted((ROOT / "port/runtime").glob("*.c"))
    if not folder.exists():
        folder.mkdir(parents=True)
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            for p in pool.map(lambda file: subprocess.run(
                    ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64",
                     "-msse2", "-mfpmath=sse", "-I" + str(ROOT / "port/platform"), "-c", str(file), "-o", str(folder / (file.stem + ".o"))],
                    capture_output=True, text=True), files):
                if p.returncode:
                    return p.stderr
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-no-pie", "-o", str(program), str(source)] +
                       [str(folder / (file.stem + ".o")) for file in files] + ["-lpthread"], capture_output=True, text=True)
    return p.stderr if p.returncode else ""


# a program that calls what a header of a new C library makes names of 2.38
OLDER_PROGRAM = """#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
int main(void)
{
	char *end;
	int whole = 0, read;
	char word[8] = "";
	float part = 0;
	printf("%ld %lu %ld", strtol(" -0x1f,", &end, 0), strtoul("4294967295", NULL, 10), strtol("077", NULL, 0));
	printf(" %c", *end);
	errno = 0;
	printf(" %d", strtol("99999999999", NULL, 10) == LONG_MAX && errno == ERANGE);
	read = sscanf("12:abc 1.5", "%d:%7s %f", &whole, word, &part);
	printf(" %d %d %s %.1f\\n", read, whole, word, part);
	return 0;
}
"""


def older_checks():
    """[(what, whether it is so)]: the program asks the C library for nothing
    newer than an older system has (port/runtime/older_linux.c)"""
    folder = OUT / "older"
    folder.mkdir(parents=True)
    source, program, plain = folder / "older.c", folder / "older", folder / "plain"
    source.write_text(OLDER_PROGRAM)
    asked = lambda path: max(int(n) for n in re.findall(rb"GLIBC_2\.(\d+)", path.read_bytes()))
    built = with_runtime(source, program)
    if built:
        return [("a program with the port's runtime is built: %s" % built[-300:], False)]
    checks = [("a program with the whole runtime asks for version 2.%d of the C library, 2.%d at most" % (
        asked(program), NEWEST_LIBRARY), asked(program) <= NEWEST_LIBRARY)]
    p = subprocess.run([str(program)], env={"HALO2_PORT_LOG": "0", "HALO2_PORT_ROOT": str(folder / "root")}, capture_output=True, text=True)
    checks.append(("and it reads numbers and texts as ever (status %d, %r)" % (p.returncode, p.stdout),
                   p.returncode == 0 and p.stdout == "-31 4294967295 63 , 1 3 12 abc 1.5\n"))
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-no-pie", "-o", str(plain), str(source)], capture_output=True, text=True)
    if p.returncode == 0:
        print("note: without the runtime's own three names it asks for 2.%d on this system" % asked(plain))
    return checks


def play_checks(shell):
    """[(what, whether it is so)]"""
    checks = []

    def check(what, good, play):
        checks.append((what if good else "%s (status %s, settings %s, %r, %r)" % (
            what, play.status, play.settings, play.said[-300:], play.window_text[-300:]), good))

    play = Play(shell, 1)
    checks.append(("folder.py puts the program, the two scripts and a text in a folder", play.made))
    check("the folder it is given", play.start(str(play.copy)).plays() and play.status == 0 and not play.said, play)
    check("the folder of last time", play.start().plays(), play)
    check("the maps folder itself", play.start(str(play.copy / "maps")).plays(), play)
    check("a folder's name from where the player stands", play.start("my copy/").plays(), play)
    other = play.base / "other"
    (other / "MAPS").mkdir(parents=True)
    check("a folder with another case in its name", play.start(str(other)).plays(other), play)
    check("HALO2_PORT_DRIVE_D's folder", play.start(HALO2_PORT_DRIVE_D=str(play.copy)).plays(), play)
    check("settings that are made already stay", play.start(HALO2_PORT_GRAPHICS="software", HALO2_PORT_SOUND_OUTPUT="0").plays(
        HALO2_PORT_GRAPHICS="software", HALO2_PORT_SOUND_OUTPUT="0"), play)
    (play.copy / "default.xbe").write_bytes(b"")
    check("the copy's own executable", play.start().plays(HALO2_PORT_XBE=str(play.copy / "default.xbe")), play)
    (play.copy / "default.xbe").unlink()
    check("a folder that is not there", play.start(str(play.base / "none")).refused("There is no maps folder in"), play)
    check("a folder with no maps folder", play.start(str(play.home)).refused("There is no maps folder in"), play)
    check("that is a message window with no terminal", play.start(str(play.home), errors=subprocess.DEVNULL).refused(
        "--text=There is no maps folder in %s." % play.home), play)
    with open(str(play.base / ".xsession-errors"), "w") as file:
        check("and where a desktop collects every program's words", play.start(str(play.home), errors=file).refused(
            "--text=There is no maps folder in %s." % play.home), play)
    with open(str(play.base / "words.txt"), "w") as file:
        play.start(str(play.home), errors=file)
    check("a file of the player's own has them, and no window comes", play.status == 1 and not play.window_text and
          "There is no maps folder" in (play.base / "words.txt").read_text(), play)
    (play.folder / "halo2-port").chmod(0o644)
    check("a program that lost its mark", play.start().plays(), play)
    play.game(37)
    check("the game's own status", play.start().plays() and play.status == 37, play)
    link = play.base / "link"
    link.symlink_to(play.folder / "play.sh")
    play.game()
    check("a link to it", play.start(command=[shutil.which(shell), str(link)]).plays(), play)
    for status in (126, 127, 4):
        play.game(status)
        report = play.folder / "pc-check.txt"
        play.start()
        check("status %d: the check of the PC says why" % status, play.status == status and report.exists() and
              "What check-pc.sh found on this PC" in play.output, play)
        if report.exists():
            report.unlink()
    (play.folder / "halo2-port").unlink()
    check("no program beside it", play.start().refused("is not beside play.sh"), play)

    play = Play(shell, 2)
    check("no folder and no desktop", play.start(desktop=False).refused("sh play.sh /path/to/copy"), play)
    play.start()
    check("the question for the folder, taken back", play.status == 1 and play.settings is None and not play.window_text, play)
    play.window("echo '%s'; exit 0" % play.home)
    check("a wrong answer: no word of a terminal, the next start asks again", play.start().refused(
        "There is no maps folder in %s. Start the game again and choose" % play.home), play)
    play.window("echo '%s'; exit 0" % play.copy)
    check("the question for the folder", play.start().plays(), play)
    play.window("exit 1")
    check("which is asked once", play.start().plays(), play)
    # the player's copy moved, or its disk not connected: said before the question
    moved = play.base / "moved copy"
    play.copy.rename(moved)
    words = "there is no maps folder in %s now" % play.copy
    check("the copy of last time is gone: that is said, then the question", play.start().status == 1 and
          play.settings is None and words in play.said, play)
    play.window("echo '%s'; exit 0" % moved)
    check("and its new place is taken", play.start().plays(moved) and words in play.said, play)
    play.window("exit 1")
    check("and kept, with no more words", play.start().plays(moved) and not play.said, play)
    moved.rename(play.copy)
    check("with nobody reading it is a message window", play.start(errors=subprocess.DEVNULL).status == 1 and
          "there is no maps folder in %s now" % moved in play.window_text, play)
    check("with no desktop it is said too", "there is no maps folder in %s now" % moved in play.start(desktop=False).said and
          "sh play.sh /path/to/copy" in play.said, play)
    kept = play.home / ".local/share/halo2-port/data-folder.txt"
    kept.write_text("%s\n" % play.copy)
    os.utime(kept, (1000000000, 1000000000))
    check("the file that names it is not written anew", play.start().plays() and kept.stat().st_mtime == 1000000000, play)

    play = Play(shell, 3)
    (play.folder / "maps").mkdir()
    check("beside the maps folder", play.start().plays(play.folder), play)

    # the program started by itself (port/runtime/start_beside.c), a small
    # one in the game's place
    play = Play(shell, 5)
    small = play.base / "small.c"
    small.write_text('#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\nextern char **environ;\nint main(void)\n{\n'
                     '\tFILE *file = fopen(getenv("PORT_TEST_STARTED"), "w");\n\tchar **e;\n\tfor (e = environ; *e; e++)\n'
                     '\t\tif (!strncmp(*e, "HALO2_PORT_", 11))\n\t\t\tfprintf(file, "%s\\n", *e);\n\treturn fclose(file);\n}\n')
    program = play.folder / "halo2-port"
    program.unlink()
    built = with_runtime(small, program)
    checks.append(("a program with the port's runtime is built %s" % built[-300:], not built))
    if not built:
        alone = [str(program)]
        play.start(str(play.copy))
        check("the program by itself, a double click on it: play.sh's settings", play.start(command=alone).plays(), play)
        other = play.base / "other"
        (other / "maps").mkdir(parents=True)
        check("with a folder dropped on it", play.start(str(other), command=alone).plays(other), play)
        # play.sh must find the streams as the desktop left them, not as the
        # runtime changes them for the game (player.c)
        play.window("echo '%s'; exit 0" % play.home)
        (play.home / ".local/share/halo2-port/data-folder.txt").unlink()
        check("a wrong answer, with nobody reading: a message window", play.start(command=alone, errors=subprocess.DEVNULL).refused(
            "--text=There is no maps folder in %s. Start the game again" % play.home), play)
        play.window("echo '%s'; exit 0" % play.copy)
        check("and the next double click asks again", play.start(command=alone, errors=subprocess.DEVNULL).plays(), play)
        # a setting in the whole desktop's environment does not make a
        # double click the bare program; the folder of files does
        check("with another setting in the environment it is still play.sh's start",
              play.start(command=alone, HALO2_PORT_WINDOW_SCALE="2").plays(HALO2_PORT_WINDOW_SCALE="2"), play)
        check("and that setting is kept", play.start(command=alone, HALO2_PORT_WINDOW="0").settings.get("HALO2_PORT_WINDOW") == "0", play)
        check("an empty folder setting names no folder", play.start(command=alone, HALO2_PORT_DRIVE_D="").plays(), play)
        check("with the folder of files set it is the program itself", play.start(command=alone, HALO2_PORT_DRIVE_D="/x").settings ==
              {"HALO2_PORT_DRIVE_D": "/x"}, play)
        (play.folder / "play.sh").unlink()
        check("and so it is with no play.sh beside it", play.start(command=alone).settings == {}, play)

    play = Play(shell, 4)
    play.start(str(play.copy))
    play.start("--menu")
    entry = play.home / ".local/share/applications/halo2-port.desktop"
    check("the desktop's menu", play.status == 0 and entry.exists() and play.settings is None, play)
    if entry.exists() and shutil.which("desktop-file-validate"):
        p = subprocess.run(["desktop-file-validate", str(entry)], capture_output=True, text=True)
        checks.append(("its entry is as the desktops want it %s" % p.stdout.strip(), p.returncode == 0 and not p.stdout.strip()))
    if entry.exists():
        # another copy of the game leaves the entry alone while its own
        # file is there; the game's folder moved, the next start mends it
        text, place = entry.read_text(), play.folder
        second = play.base / "another copy"
        shutil.copytree(place, second)
        play.start(command=[shutil.which(shell), str(second / "play.sh")])
        check("another copy's start leaves the menu's entry", play.plays() and entry.read_text() == text, play)
        play.folder = place.with_name(place.name + " (moved)")
        place.rename(play.folder)
        check("the game's folder moved: a start from its new place", play.start().plays(), play)
        checks.append(("and the menu's entry starts it there", entry.read_text() == text.replace("/play.sh\"", " (moved)/play.sh\"")))
    if entry.exists() and shutil.which("gio"):
        # the start a desktop makes of it, which does not wait for the game
        play.start(command=["gio", "launch", str(entry)], errors=subprocess.DEVNULL)
        end = time.monotonic() + 15
        while time.monotonic() < end and not (play.started.exists() and "WINDOW_TITLE_RATE" in play.started.read_text()):
            time.sleep(0.05)
        play.settings = dict(row.split("=", 1) for row in play.started.read_text().splitlines()) if play.started.exists() else None
        check("the start by its entry", play.plays(), play)
    play.home.chmod(0o555)
    play.start("--menu", XDG_DATA_HOME=str(play.home / "nowhere"))
    play.home.chmod(0o755)
    check("a menu that takes nothing", play.refused("could not be put into the desktop's menu"), play)
    # the same places as the runtime's (port/runtime/paths.c) with no HOME
    listed, kept = play.base / "a listed home", ".local/share/halo2-port/data-folder.txt"
    listed.mkdir()
    for what, answer, home in (("with no HOME the home in the list of users", "echo 'player:x:1000:1000::%s:/bin/sh'\n" % listed, listed),
                               ("with no home at all the folder beside the program", "exit 2\n", play.folder)):
        script(play.tools / "getent", answer)
        play.start(str(play.copy), HOME="")
        check(what, play.plays() and (home / kept).is_file(), play)
    return checks


def main():
    sys.path.insert(0, str(ROOT / "port"))
    import test_settings
    test_settings.own(ROOT / "build" / "port" / "pc-check-linux-root", rootless=("halo2-port",))
    chosen = [(i, case) for i, case in enumerate(CASES) if not sys.argv[1:] or i == 0 or case[0] in sys.argv[1:]]
    shells = [shell for shell in SHELLS if shutil.which(shell)]
    if OUT.exists():
        shutil.rmtree(OUT)
    bad = 0
    older = [] if sys.argv[1:] else older_checks()
    for what, good in older:
        print("%s: %s" % ("ok" if good else "FAIL", what))
        bad += not good
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for shell in shells:
            runs = list(pool.map(lambda one: run_case(shell, *one), chosen))
            order = said(runs[0]["text"])
            if [label for label, _ in order] != ["passed"] * 17:
                print("FAIL %s: %s: the lines of a PC in order: %s" % (shell, CASES[0][0], order))
                bad += 1
            for (_, case), run in zip(chosen, runs):
                wrong = problems(case, run, order)
                bad += bool(wrong)
                if wrong:
                    print("FAIL %s: %s: %s" % (shell, case[0], "; ".join(wrong)))
            starts = [] if sys.argv[1:] else play_checks(shell)
            bad += sum(1 for _, good in starts if not good)
            for what, good in starts:
                if not good:
                    print("FAIL %s: play.sh: %s" % (shell, what))
            print("%s: check-pc.sh on %d PCs, play.sh %d checks" % (shell, len(chosen), len(starts)))
    print("%d fail" % bad if bad else "all as they must be (%s)" % ", ".join(shells))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
