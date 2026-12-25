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

make-report.sh runs with a made-up person's names, folders and addresses in
everything it reads, and none may be in the file it makes (report_checks).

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
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import report_cases

ROOT = pathlib.Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "port" / "runtime" / "linux" / "check-pc.sh"
OUT = ROOT / "build" / "port" / "pc-check-linux"
# the newest version of the C library the program may ask for, 2.N: Ubuntu
# 22.04 has 2.35, Debian 12 has 2.36
NEWEST_LIBRARY = 34
SHELLS = ("dash", "bash", "ksh", "mksh", "zsh")
# words of the made folders that must not come back
SECRET = "Zyx folder \u0418\u0433\u0440\u044b"
ELF_32, ELF_64 = (b"\x7fELF" + bytes([kind, 1, 1]) + bytes(11) + bytes([machine, 0]) + bytes(44) for kind, machine in ((1, 3), (2, 62)))
# a 32-bit form for the processor's 64-bit programs (x32), which a developer's PC can have: of no use to the game
ELF_X32 = ELF_32[:18] + b"\x3e\0" + ELF_32[20:]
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
    "alma": 'ID="almalinux"\nID_LIKE="rhel centos fedora"\nPRETTY_NAME="AlmaLinux 9.9"\nVERSION_ID="9.9"\n',
    "alma 10": 'ID="almalinux"\nID_LIKE="rhel centos fedora"\nPRETTY_NAME="AlmaLinux 10.3"\nVERSION_ID="10.3"\n',
    "leap": 'ID="opensuse-leap"\nID_LIKE="suse opensuse"\nPRETTY_NAME="openSUSE Leap 15.6"\nVERSION_ID="15.6"\n',
    "leap 16": 'ID="opensuse-leap"\nID_LIKE="suse opensuse"\nPRETTY_NAME="openSUSE Leap 16.0"\nVERSION_ID="16.0"\n',
    "arch": 'ID=arch\nPRETTY_NAME="Arch Linux"\n',
    "suse": 'ID="opensuse-tumbleweed"\nID_LIKE="opensuse suse"\nPRETTY_NAME="openSUSE Tumbleweed"\nVERSION_ID="20261220"\n',
    "other": 'ID=slack\nPRETTY_NAME="A system of its own"\n',
}
# the ends of a report that has no command: on a release without 32-bit packages, and for what Arch's users keep
GONE = ("\n\nThis release of the system has given up most libraries for 32-bit programs, and no package of\nits own brings what is missing "
        "here. Current releases of Debian, Ubuntu, Fedora, openSUSE\nTumbleweed and Arch have them.")
AUR = ("\n\nMissing too, and not in pacman's lists: these are in the AUR, the packages of Arch's users\n(https://aur.archlinux.org), which a "
       "helper such as yay or paru installs:\n    ")
DEBIAN = "    sudo dpkg --add-architecture i386\n    sudo apt update\n    sudo apt install "

# the keys an Xbox pad says it has, as a 64-bit kernel writes them
XBOX_KEYS = "7cdb000000000000 0 0 0 0"
KEYBOARD_KEYS = "1000000000000 0 0 0 fffffffffffffffe"  # and the A button

# what a PC in order has; a case changes some of it
ORDER = {
    "system": "ubuntu", "machine": "x86_64", "library": "glibc 2.39", "loader": 0,
    "lacks": (),              # libraries that are here in their 64-bit form alone
    "without": {},            # what a library needs in turn and lacks
    "x32": False,             # whether those are here in a developer's third form
    "listed": True,           # whether ldconfig lists them
    "ostree": False,          # a system whose own part is one image
    "fixed": False,           # one that mounts its own part read-only
    "packages": (),           # the libavcodec packages the system's own list has
    "layer": None,            # "SDL 3": the window library is a layer over it; "alone": and SDL 3 is not here
    "music": None,            # the decoder's library under another version
    "decoders": ("music", "films"),  # what that library can play
    "another": None,          # a second version of it, and what that can play
    "beside": None,           # what one beside the game's program can play
    "copies": 0,              # how many of the game's six copies of its maps are there, 250 MB each here
    "cards": ("0x1002",), "nvidia": None, "drivers": ("libvulkan_radeon.so", "libvulkan_lvp.so"), "node": 0o666,
    "pads": (("event5", 0o644),), "room": 90000, "writes": True, "log": None,
    "desktop": True, "window": False,
    "started": "with words",  # or "a double click": the program and the copy found by the script itself
    "program": "starts",      # the game's program: None: not given
    "data": True, "needs": 34,  # data: whether play.sh has written down a copy of the game
    "copy": ("Maps", "Default.xbe"),  # the player's own files, in letters of any case
    "films": True,            # and the folder of the films among them
    "xbe": False,             # whether a setting names the executable
    "file": None,             # the player's settings file; COPY in it: the copy, with the mark a Windows editor puts first
    "home": "set",            # "listed": the list of users alone has it; "none": nothing does
}

# what the game's program says of a wrong copy (port/link/data_folder.c), a folder's name in it
WRONG_COPY = "there is no maps folder in /made/up folder. Start the game with play.sh\nport link: game data: "
NO_EXECUTABLE = "the game's executable, default.xbe, is not beside the maps folder. The menus work"
BAD_EXECUTABLE = "the game's executable, default.xbe, is not one this program can read"
SHUT_EXECUTABLE = "the game's executable, default.xbe, cannot be opened"
FIXED = "\nThis system keeps its own part read-only, so it may refuse that, and its next update may take\n" \
    "the packages away again. Its own guide says how it takes packages."
NO_MUSIC = "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form"
NO_WMA = "The game's music will be silent: the 32-bit libavcodec here was built without the decoder for it."
NO_FILMS = "Your copy has the game's films, and the 32-bit libavcodec here was built without the decoder for them"
# what is in every libavcodec, the names of all codecs, and the words of the two decoders themselves
CODEC_NAMES = b"\0wmav2\0binkvideo\0Bink video\0binkaudio_rdft\0"
DECODER_WORDS = {"music": b"prev_block_len_bits %d out of range\n\0", "films": b"Too many block type values\n\0"}
NO_PACKAGE = ("to know", "This check does not know the decoder's package on this release")

# the last game's log: a good one, with a folder's name in it, and one in which much went wrong
GAME_LOG = "port build: 5\nport runtime: this game's settings: HALO2_PORT_GRAPHICS=vulkan\n"
GOOD_LOG = GAME_LOG + "graphics: Vulkan backend on (A Card), depth buffer: 24-bit depth\n" + "".join(
    "port window: %d00 frames shown (%s a second over the last 100), 2 events\n" % row for row in enumerate(
        ("29.97", "4.43", "26.86", "30.00", "26.10", "11.45"), 1))
BAD_LOG = GAME_LOG + "graphics: Vulkan backend on (llvmpipe (LLVM 20.1.2, 256 bits)), depth buffer: 24-bit depth\n" \
    "port runtime: the game's window could not be opened, so the game has ended. The reason: no display.\n" \
    "port runtime: drives: the disk of /made/up is full: the game could not write its copy of a map\n" \
    "port runtime: drives: the game may not write in /made/up, so it can keep no profile\n" \
    "port runtime: drives: the folder /made/up is no longer there: its drive was unplugged, or its network is down.\n" \
    "sound: music: the game's music is silent: the 32-bit libavcodec is not installed.\n" \
    "port online: another program on this PC has the ports 31000 to 31006; this copy takes 31100 to 31106\n"
SOUND_LOST = "sound: pulse output: no sound device now, silence until one opens. Plug in or switch on speakers or headphones: the sound comes by itself\n"
SOUND_BACK = "sound: pulse output: a sound device opened, playing on it\n"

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
    ("a mathematical library for x32 programs alone", {"lacks": ("libm.so.6",), "x32": True, "program": "library"}, [
        ("DID NOT PASS", "The game's program does not start without this library in its 32-bit form: libm.so.6."),
        ("DID NOT PASS", "The game's program does not start here (status 127: the library libm.so.6 is not here"),
    ], DEBIAN + "libc6:i386"),
    ("no window library", {"lacks": ("libSDL2-2.0.so.0",)}, [
        ("DID NOT PASS", "The window library (SDL 2) is not here in its 32-bit form.")], DEBIAN + "libsdl2-2.0-0:i386"),
    ("no window library, Arch", {"system": "arch", "lacks": ("libSDL2-2.0.so.0",)}, [
        ("DID NOT PASS", "The window library (SDL 2) is not here in its 32-bit form.")], "What did not pass: 1." + AUR + "lib32-sdl2-compat"),
    ("no window library, openSUSE", {"system": "suse", "lacks": ("libSDL2-2.0.so.0",)}, [
        ("DID NOT PASS", "The window library (SDL 2) is not here in its 32-bit form.")],
     "    sudo zypper install libSDL2-2_0-0-32bit libSDL3-0-32bit"),
    ("no window library, a release without such packages", {"system": "leap 16", "lacks": ("libSDL2-2.0.so.0",)}, [
        ("DID NOT PASS", "The window library (SDL 2) is not here in its 32-bit form.")], "What did not pass: 1." + GONE),
    ("a window library over SDL 3", {"layer": "SDL 3"}, [], None),
] + [
    ("such a one without SDL 3, " + system, {"system": system, "layer": "alone"}, [
        ("DID NOT PASS", "The window library (SDL 2) is here in its 32-bit form, but not SDL 3,")], command)
    for system, command in (("ubuntu 26", DEBIAN + "libsdl3-0:i386"), ("fedora", "    sudo dnf install SDL3.i686"),
                            ("arch", "    sudo pacman -Syu lib32-sdl3"), ("suse", "    sudo zypper install libSDL3-0-32bit"))
] + [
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
    ("no driver, another card, openSUSE Leap 15", {"system": "leap", "cards": ("0x10de",), "drivers": ()}, [
        ("DID NOT PASS", "No graphics card's driver is here in its 32-bit form: the processor"),
        ("to know", "This release has no 32-bit Vulkan driver for a card that is neither AMD's nor Intel's.")], None),
    ("no driver at all, a release without such packages", {"system": "alma 10", "drivers": ()}, [
        ("DID NOT PASS", "No graphics card's driver is here in its 32-bit form: the processor")], "What did not pass: 1." + GONE),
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
    ("the music decoder under its second number", {"system": "leap", "music": "libavcodec.so.58.134"}, [
        ("to know", "Your copy has the game's films, and the game finds this system's libavcodec for its music alone")], None),
    ("a decoder of the music alone", {"system": "fedora", "decoders": ("music",)}, [("to know", NO_FILMS)], None),
    ("a decoder of the films alone", {"system": "fedora", "decoders": ("films",)}, [("DID NOT PASS", NO_WMA)], None),
    ("a decoder of neither", {"decoders": ()}, [("DID NOT PASS", NO_WMA), ("to know", NO_FILMS)], None),
    ("a decoder of the films beside the program", {"system": "fedora", "decoders": ("music",), "beside": ("films",)}, [], None),
    ("one beside the program that has none", {"system": "fedora", "decoders": ("music",), "beside": ()}, [("to know", NO_FILMS)], None),
    ("no libavcodec but one beside the program", {"system": "fedora", "lacks": ("libavcodec.so.60",), "beside": ("films",)}, [
        ("DID NOT PASS", NO_MUSIC), ("passed", "Your copy has the game's films, and their decoder is here")],
     "    sudo dnf install libavcodec-free.i686"),
    ("two decoders, each with one half", {"music": "libavcodec.so.61", "decoders": ("music",), "another": ("libavcodec.so.59", ("films",))},
     [], None),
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
        ("arch", {"fixed": True}, [], "What did not pass: 1." + AUR + "lib32-ffmpeg\n" + FIXED),
        ("suse", {"fixed": True}, [], "    sudo zypper install libavcodec62-32bit\n" + FIXED),
        ("suse", {}, [], "    sudo zypper install libavcodec62-32bit"), ("leap", {}, [], "    sudo zypper install libavcodec58_134-32bit"),
        ("leap 16", {}, [], "What did not pass: 1." + GONE), ("alma 10", {}, [], "What did not pass: 1." + GONE),
        ("arch", {}, [], "What did not pass: 1." + AUR + "lib32-ffmpeg"),
        ("other", {}, [], "What is missing: the 32-bit (i386 or i686) packages of your system for\n    libavcodec, version 58 to 63"))
] + [
    ("no gamepad", {"pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("a gamepad with buttons of its own numbers", {"pads": (("event5", 0o644, "fff00000000 0 0 0 0"), ("event7", 0o644))}, [
        ("to know", "Gamepads that number their buttons in a way of their own: 1 of 2.")], None),
    ("a keyboard that claims a gamepad's button", {"pads": (("event5", 0, KEYBOARD_KEYS, "0"),)}, [
        ("to know", "No gamepad is plugged in.")], None),
    ("the same beside a gamepad", {"pads": (("event5", 0, KEYBOARD_KEYS, "0"), ("event7", 0o644))}, [], None),
    ("a gamepad with a direction pad alone", {"pads": (("event5", 0o644, XBOX_KEYS, "30000"),)}, [], None),
    ("a wheel with an A button too", {"pads": (("event5", 0o644, "10fff00000000 0 0 0 0"),)}, [], None),
    ("a gamepad that Steam shows too", {"pads": (("event5", 0o644), ("event7", 0o644, "made"))}, [
        ("to know", "A program shows 1 more")], None),
    ("a gamepad that a program alone shows", {"pads": (("event5", 0o644, "made"),)}, [
        ("passed", "Gamepads that a program shows: 1.")], None),
    ("a gamepad that is closed", {"pads": (("event5", 0o644), ("event7", 0))}, [
        ("DID NOT PASS", "1 of 2 gamepads may not be read by your account.")], None),
    ("a folder that takes nothing", {"writes": False}, [("DID NOT PASS", "The folder cannot be written to")], None),
    ("such a folder in a home that no variable names", {"writes": False, "home": "listed"}, [
        ("DID NOT PASS", "The folder cannot be written to")], None),
    ("such a folder beside the program, for a user with no home", {"writes": False, "home": "none"}, [
        ("DID NOT PASS", "The folder cannot be written to")], None),
    ("little room", {"room": 300}, [("DID NOT PASS", "The folder's disk has 300 MB free.")], None),
    ("little room beside the copies of the maps", {"room": 300, "copies": 6}, [
        ("passed", "The folder's disk has 300 MB free beside the copies of the maps that are there.")], None),
    ("little room beside two of them", {"room": 300, "copies": 2}, [("DID NOT PASS", "The folder's disk has 300 MB free.")], None),
    ("half a disk before the first start", {"room": 3000, "started": "a double click", "data": False}, [
        ("passed", "The folder's disk has room for the game's copies of its maps (3000 MB free)."),
        ("to know", "If you play from the image of your disc, its files are copied there too, once")], None),
    ("half a disk later", {"room": 3000, "started": "a double click"}, [
        ("passed", "The folder's disk has room for the game's copies of its maps (3000 MB free).")], None),
    ("a crash before", {"log": "port runtime: the game crashed: a bad address (signal 11), a read of 0x00000000, at "
                               "0x08050000; callers 0x08051234\n"}, [
        ("to know", "The last game started with no terminal ended in a crash: a bad address (signal 11).")], None),
    ("a good game before", {"log": GOOD_LOG}, [
        ("passed", "The last game opened its window."), ("passed", "The last game was drawn through the graphics card's driver."),
        ("to know", "The last game showed 26 pictures a second as a rule and 4 at the slowest (the menus")], None),
    ("a bad game before", {"log": BAD_LOG}, [
        ("DID NOT PASS", "The last game could open no window."), ("DID NOT PASS", "The processor drew the last game"),
        ("DID NOT PASS", "The disk ran full in the last game."), ("DID NOT PASS", "The last game could not write in the folder"),
        ("DID NOT PASS", "In the last game a disk went away or failed"), ("DID NOT PASS", "The last game had no music."),
        ("to know", "The last game took other network ports")], None),
    ("a game whose sound went and came back", {"log": GAME_LOG + "port window: 100 frames shown (29.97 a second over the last 100), 2 events\n" +
                                               SOUND_LOST + SOUND_BACK}, [
        ("passed", "The last game opened its window."),
        ("to know", "The last game was without a sound device for a while (1) and found one again each time.")], None),
    ("a game with no sound server", {"log": GAME_LOG + "port window: 100 frames shown (29.97 a second over the last 100), 2 events\n" + SOUND_LOST}, [
        ("passed", "The last game opened its window."),
        ("DID NOT PASS", "The last game had no sound device at its end")], None),
    ("a game with no way to the speakers", {"log": GAME_LOG + "port window: 100 frames shown (29.97 a second over the last 100), 2 events\n"
                                            "sound: auto output: silence, as no way to the speakers opened: check-pc, beside the program, says "
                                            "what is missing\n"}, [
        ("passed", "The last game opened its window."),
        ("DID NOT PASS", "The last game had no sound: no way to the speakers opened.")], None),
    ("a game that ended at once", {"log": GAME_LOG}, [("DID NOT PASS", "The last game ended before its window opened")], None),
    ("a program with no mark", {"program": "no mark"}, [("DID NOT PASS", "The game's program is not marked as one")], None),
    ("a disk that runs no programs", {"program": "no programs"}, [("DID NOT PASS", "This folder is on a disk that runs no programs")], None),
    ("no program there", {"program": "nothing"}, [
        ("to know", "The C library is version 2.39."), ("DID NOT PASS", "The game's program could not be opened.")], None),
    ("the wrong folder of files", {"program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy")], None),
    ("no executable beside the maps", {"program": "no executable", "copy": ("maps",)}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not beside the maps folder.")], None),
    ("an executable beside the maps that is not the game's", {"program": "other executable"}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not one that the game can use")], None),
    ("an executable beside the maps that may not be opened", {"program": "shut executable"}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) may not be opened by your account")], None),
    ("no films in the copy", {"films": False}, [("to know", "Your copy has no films")], None),
    ("a double click", {"started": "a double click"}, [], None),
    ("a double click, a user with no home", {"started": "a double click", "home": "none"}, [], None),
    ("a double click, no executable beside the maps", {"started": "a double click", "program": "no executable", "copy": ("maps",)}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not beside the maps folder.")], None),
    ("a double click, the wrong folder of files", {"started": "a double click", "program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy of the game's files.")], None),
    ("the wrong folder of files, in a window", {"window": True, "program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy of the game's files.")], None),
    ("an executable that a setting names", {"copy": ("maps",), "xbe": True}, [], None),
    ("a double click, the copy named in the settings file", {"started": "a double click", "copy": ("maps",), "xbe": "in the file",
        "file": "# mine\r\nHALO2_PORT_DRIVE_D = \"COPY\"\r\nHALO2_PORT_XBE = ~/another name.xbe\r\n"}, [], None),
    ("a settings file with nothing of the check's", {"program": "no executable", "copy": ("maps",), "file": "HALO2_PORT_XBE =\n#HALO2_PORT_XBE = x\n"}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not beside the maps folder.")], None),
    ("a settings file with lines nobody can use", {"program": "settings"}, [
        ("to know", "The settings file, settings.txt, has lines that the game cannot use (21 of them)")], None),
    ("one such line", {"program": "one setting"}, [("to know", "The settings file, settings.txt, has lines that the game cannot use (1 of them)")], None),
    ("no fixed memory", {"program": "memory"}, [("DID NOT PASS", "The game's program starts and cannot have the memory")], None),
    ("a double click", {"window": True, "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("a double click on an older desktop", {"window": "file", "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
]
# the lines of the PC in order a case's line stands in place of: by the
# case's line's beginning, the beginnings of those that go
INSTEAD = [
    ("The C library is version", ["The C library is new enough", "The game's program starts here", "The folder of your copy"]),
    ("Your copy has ", ["Your copy has the game's films"]),
    ("Your copy of the game's exec", ["Your copy of the game's exec", "The folder of your copy"]),
    ("This was not started", ["There is a desktop"]), ("This is a 32-bit", ["A 64-bit system"]), ("This PC's proc", ["A 64-bit system"]),
    ("This system's C library", ["The C library is new"]), ("The game's program was made", ["The C library is new"]),
    ("This system has no 32-bit", ["32-bit programs start"]), ("This system's kernel", ["32-bit programs start"]),
    ("The game's program does not start without", ["The library the game's"]),
    ("The game's program does not start here", ["The game's program starts here", "The folder of your copy"]),
    ("The window library (SDL 2) is not", ["The window library"]), ("The window library (SDL 2) is here in its 32-bit form, but", ["The window library"]), ("The 32-bit window library", ["The window library"]),
    ("The graphics drivers' loader (Vulkan) is not", ["The graphics drivers' loader"]),
    ("No graphics card's driver", ["A graphics card's driver"]), ("Your account may not", ["Your account may use"]),
    ("The game's music will", ["The music's decoder"]),
    # (with no library at all nothing is said of the films' decoder but there)
    ("The game's music will be silent: its decoder", ["Your copy has the game's films"]),
    ("The sound card's library", ["The sound library"]), ("No sound library", ["The sound library"]),
    ("The library that plays the game's music (libavcodec)", ["The library that plays the game's music is here"]),
    ("This folder is on a disk", ["The game's program starts here", "The folder of your copy"]),
    ("No gamepad", ["Gamepads that"]), ("1 of 2 gamepads", ["Gamepads that"]), ("Gamepads that number", ["Gamepads that can"]),
    ("Gamepads that a program", ["Gamepads that can"]),
    ("The folder cannot", ["The folder can be"]), ("The folder's disk has 300", ["The folder's disk has room"]),
    ("The folder's disk has room for the game's copies of its maps (3000", ["The folder's disk has room"]),
    ("If you play from the image", ["The folder of your copy", "Your copy of the game's exec", "Your copy has the game's films"]),
    ("The game's program is not marked", ["The game's program starts here", "The folder of your copy"]),
    ("The game's program could", ["The game's program starts here", "The folder of your copy"]),
    ("Something is wrong", ["The folder of your copy", "Your copy of the game's exec", "Your copy has the game's films"]),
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
    (system / "proc/mounts").write_text("proc /proc proc rw,nosuid 0 0\n/dev/made1 / btrfs %s,relatime 0 0\n"
                                        "/dev/made2 /boot vfat ro,relatime 0 0\n" % ("ro" if pc["fixed"] else "rw"))
    (system / "etc/os-release").write_text(SYSTEMS[pc["system"]])
    listed = ["2 libs found in cache `/etc/ld.so.cache'"]
    for name in LIBRARIES + (("libSDL3.so.0",) if pc["layer"] == "SDL 3" else ()):
        for place, kind, flags in ((FOLDER_64, ELF_64, "libc6,x86-64"), (FOLDER_32, ELF_32, "libc6")):
            if kind == ELF_32 and name in pc["lacks"]:
                continue
            if kind == ELF_32 and pc["music"] and name == "libavcodec.so.60":
                name = pc["music"]
            (system / place[1:]).mkdir(parents=True, exist_ok=True)
            words = b"\0libSDL3.so.0\0" if pc["layer"] and "SDL2" in name else b""
            forms = [(name, pc["decoders"])] + [pc["another"]] * bool(pc["another"] and kind == ELF_32) if "avcodec" in name else [(name, ())]
            for name, plays in forms:
                words += CODEC_NAMES * ("avcodec" in name) + b"".join(DECODER_WORDS[what] for what in plays)
                (system / place[1:] / name).write_bytes(kind + words)
                listed.append("\t%s (%s) => %s/%s" % (name, flags, place, name))
                words = b""
    for name in pc["lacks"] if pc["x32"] else ():
        (system / "libx32").mkdir(exist_ok=True)
        (system / "libx32" / name).write_bytes(ELF_X32)
        listed.insert(1, "\t%s (libc6,x32) => /libx32/%s" % (name, name))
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
    # (it counts the files it is asked about, the disc's own among them)
    script(tools / "du", "n=0\nfor f\ndo\n\tcase $f in */d | */halo2-port) n=9000000 ;; esac\n\t[ -f \"$f\" ] && "
           "n=$((n + 256000))\ndone\necho \"$n total\"\n")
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
    for number, (event, mode, *keys) in enumerate(pc["pads"]):
        made = keys == ["made"]
        place = "virtual/input" if made else "pci0000:00/usb1/1-1/input"
        pads.append("I: Bus=0003\nN: Name=\"A gamepad\"\nS: Sysfs=/devices/%s/input%d\nH: Handlers=%s js%d\nB: KEY=%s\nB: ABS=%s\n" % (
            place, number, event, number, keys[0] if keys and not made else XBOX_KEYS, keys[1] if keys[1:] else "3003f"))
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
    for i in range(pc["copies"]):
        (saves / "zn"[i > 1]).mkdir(parents=True, exist_ok=True)
        (saves / "zn"[i > 1] / ("cache%03d.map" % i)).write_bytes(b"")
    if not pc["writes"]:
        saves.chmod(0o555)
    if not pc["program"]:
        return []
    program, data = folder / "the game", folder / "copy"
    data.mkdir()
    for name in pc["copy"]:
        (data / name).mkdir() if name.lower() == "maps" else (data / name).write_bytes(b"")
    if pc["films"]:
        (data / "Bink").mkdir()
        (data / "Bink" / "Intro.BIK").write_bytes(b"")
    if pc["beside"] is not None:
        (folder / "libavcodec.so.62").write_bytes(ELF_32 + CODEC_NAMES + b"".join(DECODER_WORDS[what] for what in pc["beside"]))
    if pc["program"] != "nothing":
        ends = {"starts": "exit 0", "no mark": "exit 0", "no programs": "exit 0", "data": "echo 'port build: 5' >&2; echo \"port link: game data: %s%s\" >&2; exit 1" % (WRONG_COPY, NO_EXECUTABLE),
                "no executable": "echo \"port link: game data: %s\" >&2; exit 1" % NO_EXECUTABLE,
                "other executable": "echo \"port link: game data: %s\" >&2; exit 1" % BAD_EXECUTABLE,
                "shut executable": "echo \"port link: game data: %s\" >&2; exit 1" % SHUT_EXECUTABLE,
                "settings": "echo 'port runtime: settings: /made/up/settings.txt, line 4: HALO2_PORT_LOG = yes cannot be used' >&2; "
                            "echo 'port runtime: settings: 20 more lines of that file cannot be used' >&2; exit 0",
                "one setting": "echo 'port runtime: settings: /made/up/settings.txt, line 4: HALO2_PORT_LOG = yes cannot be used' >&2; exit 0",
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
    if pc["xbe"] is True:
        env["HALO2_PORT_XBE"] = str(folder / "elsewhere.xbe")
    if pc["started"] == "a double click" and words:
        # no words: the program lies beside the script, and play.sh has
        # written down where the copy is
        saves = (place if pc["home"] == "none" else folder / "home") / ".local/share/halo2-port"
        saves.mkdir(parents=True, exist_ok=True)
        if pc["data"] and not pc["file"]:
            (saves / "data-folder.txt").write_text(words[1] + "\n")
        shutil.copy(words[0], place / "halo2-port")
        words = []
    if pc["file"]:
        saves = folder / "home/.local/share/halo2-port"
        saves.mkdir(parents=True, exist_ok=True)
        (saves / "settings.txt").write_bytes(("\ufeff" + pc["file"].replace("COPY", str(folder / "copy"))).encode())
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
    if pc["program"] == "data":    # this stand-in has a build name in it
        lines = lines + [("passed", "This is 5.")]
    gone = [begin for label, words in lines for start, begins in INSTEAD if words.startswith(start) for begin in begins]
    if pc["xbe"] or not pc["program"]:
        gone.append("Your copy of the game's exec")  # nothing is said of it
    if not pc["program"]:
        gone.append("Your copy has the game's films")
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
    if ("read-only" in run["text"]) != bool(pc["fixed"]):
        wrong.append("the words on a read-only system")
    if run["errors"]:
        wrong.append("on the standard error: %r" % run["errors"][:300])
    # what the program says of a wrong copy names folders: it is for the eye, and not for the file
    seen, words = run["window"] if pc["window"] else run["screen"], WRONG_COPY.split("\n")[0]
    if (words in seen) != (pc["program"] == "data") or "/made/up" in run["text"] or NO_EXECUTABLE in seen or BAD_EXECUTABLE in seen or SHUT_EXECUTABLE in seen:
        wrong.append("the program's own words on the copy")
    if pc["window"]:
        if run["text"] not in run["window"] or "--text-info" not in run["window"]:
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

    def __init__(self, shell, number, build=None):
        self.build = build
        self.shell, self.base = shell, OUT / shell / ("play-%02d" % number)
        self.folder, self.copy, self.home = self.base / "a \"b\" $c `d` 100% \\e '\u0418'", self.base / "my copy", self.base / "home"
        self.started, self.shown, self.tools = self.base / "started.txt", self.base / "shown.txt", self.base / "bin"
        (self.copy / "maps").mkdir(parents=True)
        self.home.mkdir()
        program = self.base / "image-run.elf"
        program.write_bytes(ELF_32[:18] + b"\x03\x00" + ELF_32[20:] + (b"\0port build: %s\n\0" % build.encode() if build else b""))
        made = subprocess.run([sys.executable, str(SCRIPT.parent / "folder.py"), str(self.folder), str(program)],
                              capture_output=True, text=True)
        self.made = made.returncode == 0 and sorted(p.name for p in self.folder.iterdir()) == [
            "READ ME FIRST.txt", "check-pc.sh", "halo2-port", "make-report.sh", "play.sh", "version.txt"] \
            and all(os.access(p, os.X_OK) for p in self.folder.iterdir() if p.suffix != ".txt")
        self.game()
        self.window("exit 1")

    def game(self, status=0, build=None):
        """the stand-in for the game's program; build: whose it is, when not this folder's"""
        script(self.folder / "halo2-port", "# port build: %s\n" % (build or self.build) * bool(build or self.build) + "env | grep '^HALO2_PORT_' | sort > \"$PORT_TEST_STARTED\"\nexit %d\n" % status)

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
        self.status, self.said, self.output, self.given = p.returncode, p.stderr or "", p.stdout, settings
        self.window_text = self.shown.read_text() if self.shown.exists() else ""
        rows = self.started.read_text().splitlines() if self.started.exists() else None
        self.settings = None if rows is None else dict(row.split("=", 1) for row in rows)
        return self

    def plays(self, copy="ask", named=False, **more):
        """the game was started with these words for the player's copy (port/link/first_start.c) and the settings of every
        start, and knows which of them the start file chose: the copy too, unless the player NAMED it"""
        chosen = ([] if named or self.given.get("HALO2_PORT_DRIVE_D") else ["HALO2_PORT_DRIVE_D"]) + [
            name for name in PLAY_SETTINGS if not self.given.get(name)]
        first = ([self.given["HALO2_PORT_FILE_FIRST"]] if self.given.get("HALO2_PORT_FILE_FIRST") else []) + chosen
        return self.settings == dict(dict(PLAY_SETTINGS, HALO2_PORT_DRIVE_D=str(copy), HALO2_PORT_FILE_FIRST=" ".join(first)), **more)

    def given_copy(self, copy=None, **more):
        """the same with a copy behind play.sh, which is the player's own word"""
        return self.plays("ask:%s" % (copy or self.copy), True, **more)

    def file(self, text, name=".local/share/halo2-port/settings.txt"):
        """the player's settings file; no TEXT: none"""
        path = self.home / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text) if text else path.unlink()
        return str(path)

    def refused(self, words):
        return self.status == 1 and self.settings is None and words in (self.said or self.window_text)

    def remembers(self, copy, folder=".local/share/halo2-port"):
        """what the game leaves beside the saves once it has the player's copy"""
        (self.home / folder).mkdir(parents=True, exist_ok=True)
        (self.home / folder / "data-folder.txt").write_text("%s\n" % copy)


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


# a program that calls all that a header of a new C library makes names of 2.38, but for the calls for wide text
OLDER_PROGRAM = """#define _GNU_SOURCE
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
static int values(int which, const char *text, FILE *file, const char *format, ...)
{
	va_list list;
	int read;
	va_start(list, format);
	read = which == 0 ? vsscanf(text, format, list) : which == 1 ? vfscanf(file, format, list) : vscanf(format, list);
	va_end(list);
	return read;
}
int main(void)
{
	char *end;
	int whole = 0, read, a = 0, b = 0, c = 0, d = 0, e = 0;
	char word[8] = "";
	float part = 0;
	FILE *file = tmpfile();
	printf("%lld %llu %lld %llu ", strtoll("-9000000000", NULL, 10), strtoull("0xffffffffff", NULL, 16),
		(long long)strtoimax("-7000000000", NULL, 0), (unsigned long long)strtoumax("7000000000", NULL, 10));
	fputs("21 22", file);
	rewind(file);
	read = fscanf(file, "%d", &a);
	read += values(1, NULL, file, "%d", &b);
	read += scanf("%d", &c);
	read += values(2, NULL, NULL, "%d", &d);
	read += values(0, "25", NULL, "%d", &e);
	printf("%d %d %d %d %d %d ", read, a, b, c, d, e);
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
    p = subprocess.run(["nm", "-D", str(program)], capture_output=True, text=True)
    offered = re.findall(r"__isoc23_\w+", p.stdout)
    checks.append(("and offers the libraries it loads none of its own names for them %s" % (p.stderr or offered), not offered and not p.returncode))
    p = subprocess.run([str(program)], env={"HALO2_PORT_LOG": "0", "HALO2_PORT_ROOT": str(folder / "root")}, capture_output=True, text=True,
                       input="23 24\n")
    checks.append(("and it reads numbers and texts as ever (status %d, %r)" % (p.returncode, p.stdout),
                   p.returncode == 0 and p.stdout ==
                   "-9000000000 1099511627775 -7000000000 7000000000 5 21 22 23 24 25 -31 4294967295 63 , 1 3 12 abc 1.5\n"))
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-no-pie", "-o", str(plain), str(source)], capture_output=True, text=True)
    if p.returncode == 0:
        print("note: without the runtime's own names for them it asks for 2.%d on this system" % asked(plain))
    return checks


def play_checks(shell):
    """[(what, whether it is so)]"""
    checks = []

    def check(what, good, play):
        checks.append((what if good else "%s (status %s, settings %s, %r, %r)" % (
            what, play.status, play.settings, play.said[-300:], play.window_text[-300:]), good))

    play = Play(shell, 1)
    checks.append(("folder.py puts the program, the two scripts and a text in a folder", play.made))
    check("no word: the program takes the copy of last time, or asks", play.start().plays() and play.status == 0 and not play.said, play)
    check("the folder it is given", play.start(str(play.copy)).given_copy() and play.status == 0 and not play.said, play)
    check("a folder's name from where the player stands", play.start("my copy/").given_copy("%s/my copy/" % play.base), play)
    check("the image of a disc", play.start(str(play.base / "a disc.iso")).given_copy(play.base / "a disc.iso"), play)
    check("HALO2_PORT_DRIVE_D's folder", play.start(HALO2_PORT_DRIVE_D=str(play.copy)).plays(play.copy), play)
    check("a folder it is given goes before that one", play.start("/x", HALO2_PORT_DRIVE_D=str(play.copy)).given_copy("/x"), play)
    check("settings that are made already stay", play.start(HALO2_PORT_GRAPHICS="software", HALO2_PORT_SOUND_OUTPUT="0").plays(
        HALO2_PORT_GRAPHICS="software", HALO2_PORT_SOUND_OUTPUT="0"), play)
    check("nothing is written for the copy: the program does that", not any(play.home.iterdir()), play)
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
        # (the program was started last by the check, with the copy of last time: none, so the saves' folder)
        check("status %d: and the check does not ask for the copy" % status, "ask" not in (play.settings or {}).get("HALO2_PORT_DRIVE_D", "ask"), play)
        if report.exists():
            report.unlink()
    log = play.home / ".local/share/halo2-port/log.txt"
    log.parent.mkdir(parents=True, exist_ok=True)
    for words, what in (("Failed loading SDL3 library.", "a window library without the SDL 3 it is made on: the check says why"),
                        ("port runtime: the game crashed: a bad address (signal 11)", "another fault is the log's alone")):
        log.write_text("a line\n%s\n" % words)
        play.game(99)
        play.start()
        check("status 99, " + what, play.status == 99 and report.exists() == ("SDL3" in words), play)
        if report.exists():
            report.unlink()
    log.unlink()
    (play.folder / "halo2-port").unlink()
    check("no program beside it", play.start().refused("is not beside play.sh"), play)
    check("that is a message window with no terminal", play.start(errors=subprocess.DEVNULL).refused("--text=The game's program, halo2-port, is not"), play)
    with open(str(play.base / ".xsession-errors"), "w") as file:
        check("and where a desktop collects every program's words", play.start(errors=file).refused("--text=The game's program"), play)
    with open(str(play.base / "words.txt"), "w") as file:
        play.start(errors=file)
    check("a file of the player's own has them, and no window comes", play.status == 1 and not play.window_text and
          "is not beside play.sh" in (play.base / "words.txt").read_text(), play)

    # the settings file is the program's to read, by HALO2_PORT_FILE_FIRST (settings.c); play.sh and the check find the
    # folder of the saves by it (settings_test.py has the rules)
    play = Play(shell, 6)
    file = play.file("HALO2_PORT_ROOT = saves\n", "my settings.txt")
    play.remembers(play.copy, "saves")
    play.game(4)
    play.start(HALO2_PORT_SETTINGS_FILE=file)
    check("another settings file, which moves the saves: the check of the PC finds the copy remembered there",
          (play.settings or {}).get("HALO2_PORT_DRIVE_D") == str(play.copy), play)
    play.game()
    check("and none", play.start(HALO2_PORT_SETTINGS_FILE="0").plays(HALO2_PORT_SETTINGS_FILE="0"), play)

    # a folder named drives beside the start file has the saves, for a second copy of the game on one PC
    play = Play(shell, 7)
    drives = play.folder / "drives"
    drives.mkdir()
    first = " ".join(["HALO2_PORT_ROOT", "HALO2_PORT_DRIVE_D"] + list(PLAY_SETTINGS))
    beside = dict(HALO2_PORT_ROOT=str(drives), HALO2_PORT_FILE_FIRST=first)
    check("a folder drives beside it has the saves", play.start().plays(**beside), play)
    (drives / "data-folder.txt").write_text("%s\n" % play.copy)
    play.start(command=[shutil.which(shell), str(play.folder / "check-pc.sh")])
    check("the check of the PC, started by itself, finds the copy remembered there", (play.settings or {}).get("HALO2_PORT_DRIVE_D") == str(play.copy) and
          play.settings.get("HALO2_PORT_ROOT") == str(drives) and "HALO2_PORT_ROOT" in play.settings.get("HALO2_PORT_FILE_FIRST", ""), play)
    root = str(play.base / "root")
    check("a folder in the environment goes before it", play.start(HALO2_PORT_ROOT=root).plays(HALO2_PORT_ROOT=root), play)

    # a build with a name: the start file starts no program of another one
    name, older = "test build 5", "test build 4 (x)"
    play = Play(shell, 8, name)
    play.start()
    check("a program with a build's name gives it to the start file", play.made and "\nbuild='%s'\n" % name in (
        play.folder / "play.sh").read_text() and play.plays() and play.status == 0 and
        play.said == "Halo 2, the native port: %s.\n" % name, play)
    check("with no terminal it is not a message", play.start(errors=subprocess.DEVNULL).plays() and not play.window_text, play)
    checked = lambda: play.start(command=[shutil.which(shell), str(play.folder / "check-pc.sh")]).output.replace("\n" + " " * 17, " ")
    check("the check of the PC names the build", "This is %s: the program and play.sh are of one build." % name in checked(), play)
    refusal = "The game's program in this folder, halo2-port, is not the one of %s" % name
    for what, other in (("an older build's program", older), ("one whose name begins the same", name + "0"), ("one with no name", None)):
        play.game(build=other)
        if not other:
            script(play.folder / "halo2-port", "exit 0\n")
        whose = ": it is of %s" % other if other else ""
        check("%s beside it is not started" % what, play.start().refused(refusal + whose + ". ") and "finds them" in play.said, play)
        check("%s: with no terminal that is a message window" % what, play.start(errors=subprocess.DEVNULL).refused("--text=" + refusal), play)
        check("%s: the check of the PC says so" % what, "The game's program is not the one of %s, which play.sh here belongs to%s. " % (
            name, whose) in checked() and "This is " not in play.output, play)
    (play.folder / "drives").mkdir()
    check("with the saves in the folder it says to move them", play.start().refused("are in the folder drives: move it there first."), play)
    play = Play(shell, 9)
    play.game(build=older)
    check("a start file that names no build starts any", play.start().plays() and not play.said and "\nbuild=\n" in (
        play.folder / "play.sh").read_text(), play)
    check("and the check of the PC names the program's", "This is %s." % older in checked(), play)

    play = Play(shell, 3)
    (play.folder / "maps").mkdir()
    check("beside the maps folder", play.start().plays("ask:%s" % play.folder), play)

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
        check("the program by itself, a double click on it: play.sh's settings", play.start(command=alone).plays(), play)
        check("with a folder dropped on it", play.start(str(play.copy), command=alone).given_copy(), play)
        # a setting in the whole desktop's environment does not make a
        # double click the bare program; the folder of files does
        check("with another setting in the environment it is still play.sh's start",
              play.start(command=alone, HALO2_PORT_WINDOW_SCALE="2").plays(HALO2_PORT_WINDOW_SCALE="2"), play)
        check("and that setting is kept", play.start(command=alone, HALO2_PORT_WINDOW="0").settings.get("HALO2_PORT_WINDOW") == "0", play)
        check("an empty folder setting names no folder", play.start(command=alone, HALO2_PORT_DRIVE_D="").plays(), play)
        check("with the folder of files set it is the program itself", play.start(command=alone, HALO2_PORT_DRIVE_D="/x").settings ==
              {"HALO2_PORT_DRIVE_D": "/x"}, play)
        # the settings file is no setting in the environment, and goes before what play.sh chose
        play.file("HALO2_PORT_DRIVE_D = %s\nHALO2_PORT_GRAPHICS = software\nHALO2_PORT_LOG_MB = 3\n" % play.copy)
        play.start(command=alone)
        check("with the folder named in the settings file it is play.sh's start, and the file's values count", play.plays(play.copy,
            HALO2_PORT_GRAPHICS="software", HALO2_PORT_LOG_MB="3", HALO2_PORT_FILE_FIRST=" ".join(
                ["HALO2_PORT_DRIVE_D"] + list(PLAY_SETTINGS) + ["HALO2_PORT_LOG_MB"])), play)
        check("a folder dropped on it goes before the file's", play.start("/x", command=alone).settings.get("HALO2_PORT_DRIVE_D") == "ask:/x", play)
        play.file(None)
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
        (home / kept).parent.mkdir(parents=True)
        (home / kept).write_text("%s\n" % play.copy)
        play.start(command=[shutil.which(shell), str(play.folder / "check-pc.sh")], HOME="")
        check(what, (play.settings or {}).get("HALO2_PORT_DRIVE_D") == str(play.copy), play)
        check(what + ": the start file", play.start(HOME="").plays(), play)
    return checks


# a program that says its settings as the game's does (settings.c)
REPORT_PROGRAM = """# GLIBC_2.4 GLIBC_2.17
[ "$HALO2_PORT_DRIVE_D" ] || exec sh "$(dirname "$0")/play.sh"
[ "$HALO2_PORT_DATA_CHECK" = settings ] || exit 9
cat >&2 <<'END'
port runtime: settings: HALO2_PORT_DRIVE_D = (a folder), from the environment
port runtime: settings: HALO2_PORT_LOG_MB = 20, from the settings file
port runtime: settings: HALO2_PORT_DATA_CHECK = settings, from the environment
port runtime: settings: HALO2_PORT_WINDOW = 1, from the start file
END
exit %d
"""
PACKAGE_LINES = r"in its 32-bit form(\.|:| \(any)|no 32-bit programs' C library|is here, but not what it needs in turn|the processor draws, far|the processor would draw"
REPORT_FILE = "HALO2_PORT_DRIVE_D = COPY\r\n# HALO2_PORT_WINDOW = 0\r\nHALO2_PORT_LOG_MB = 20\r\nHALO2_PORT_GRAPHICS=vulkan\r\n" \
              "HALO2_PORT_SOUND_ALSA_DEVICE = desk of zyxolina\r\nPORT_ONLINE_ADDRESS = 192.0.2.7\r\n"
# what is changed: the awk there is on the system, a folder that takes nothing,
# a program that does not start, a double click, a log that is far too long,
# a player who has not said yet where the copy of the game is: the program with
# no folder named becomes play.sh, which would ask for one
# the saves in a folder named drives beside the program
# a program of another build than play.sh's, and one with no name
REPORT_RUNS = ("as it is", "another build", "a build with no name", "another awk", "read only", "no start", "a double click", "a long log", "no copy yet", "saves beside it")


def report_checks(shell):
    """[(what, whether it is so)] of make-report.sh"""
    def one(how):
        base = OUT / shell / ("report-" + how.replace(" ", "-"))
        own, home, copy = base / "Zyx port", base / "homes" / report_cases.USER, base / "the copy of Bob"
        if how == "saves beside it":
            home = own
        saves, tools, shown = own / "drives" if how == "saves beside it" else home / ".local/share/halo2-port", base / "bin", base / "shown.txt"
        for folder in (own, saves, copy, tools):
            folder.mkdir(parents=True)
        of_the_game = report_cases.put_game(copy)
        for name in ("check-pc.sh", "make-report.sh"):
            shutil.copy(SCRIPT.parent / name, own)
        version = "Halo 2 (native port)\nSource: 0123456789 of 2026-01-02\n"
        (own / "version.txt").write_text(report_cases.long_version(version) if how == "a long log" else version)
        script(own / "halo2-port", ("" if how == "a build with no name" else "# port build: %s\n" % (
            "test build 4" if how == "another build" else "test build 5")) + REPORT_PROGRAM % (127 if how == "no start" else 0))
        (own / "play.sh").write_text("#!/bin/sh\nbuild='test build 5'\n" if how != "a build with no name" else "#!/bin/sh\nbuild=\n")
        script(tools / "uname", "case $1 in -n) echo %s ;; *) echo x86_64 ;; esac\n" % report_cases.PC)
        script(tools / "getent", "echo '%s:x:1000:1000:%s,room 5,,:%s:/bin/sh'\n" % (report_cases.USER, report_cases.PERSON, home))
        script(tools / "id", 'case $1 in -un) echo %s ;; *) echo 1000 ;; esac\n' % report_cases.ACCENT_USER)
        script(base / "system/lib/ld-linux.so.2", "exit 0\n")
        script(tools / "zenity", "cat > \"$PORT_TEST_SHOWN\"\n")
        if how == "another awk":
            script(tools / "awk", "exec %s \"$@\"\n" % other)
        places = {"own": str(own), "saves": str(saves), "copy": str(copy), "home": str(home)}
        log = report_cases.COPY_LINE + (report_cases.SHARE if how == "as it is" else str(copy)) + "\n"
        if how == "a long log":
            log += "".join("a line of the beginning, %d of %s\n" % (i, report_cases.USER) for i in range(30000))
        (saves / "log.txt").write_bytes((log + "\n".join(line for line, _ in report_cases.lines(False, places))).encode("utf-8", "surrogateescape"))
        (saves / "log-before.txt").write_text("written by %s\nport link: stack 0x00401000 0x7a797821\n" % report_cases.PERSON)
        file = REPORT_FILE.replace("COPY", str(copy))
        if how == "no copy yet":
            file = file.split("\r\n", 1)[1]
            script(own / "play.sh", "echo asked > \"$PORT_TEST_SHOWN\"\nexit 1\n")
        else:
            (saves / "data-folder.txt").write_text("%s\n" % copy)
        (saves / "settings.txt").write_bytes(file.encode())
        if how == "read only":
            own.chmod(0o555)
        env = {"HOME": str(home), "PATH": "%s:/usr/bin:/bin" % tools, "USER": report_cases.USER, "LANG": "de_DE.UTF-8", "DISPLAY": ":port-test",
               "PORT_PC_CHECK_ROOT": str(base / "system"), "PORT_TEST_SHOWN": str(shown)}
        (base / "system/etc").mkdir(parents=True)
        (base / "system/etc/hostname").write_text(report_cases.ACCENT_PC + "\n")
        double = how == "a double click"
        p = subprocess.run([shutil.which(shell), "make-report.sh"], env=env, cwd=str(own), stdin=subprocess.DEVNULL, text=True, errors="replace",
                           stdout=subprocess.DEVNULL if double else subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
        own.chmod(0o755)
        path = (saves if how == "read only" else own) / "report.txt"
        if not path.exists():
            return ["no report.txt (status %d, %r)" % (p.returncode, p.stderr[-400:])]
        text = path.read_text(errors="replace")
        wrong = report_cases.problems(text, False, places, ["Zyx", getpass.getuser(), socket.gethostname(), str(ROOT)] + of_the_game)
        if p.returncode or p.stderr:
            wrong.append("status %d, %r on the standard error" % (p.returncode, p.stderr[-400:]))
        if (own / "pc-check.txt").exists():
            wrong.append("pc-check.txt was written too")
        if how == "no copy yet" and shown.exists():
            wrong.append("the player was asked for a folder")
        if double and text not in (shown.read_text() if shown.exists() else ""):
            wrong.append("the message window does not show the file")
        if not double and "%s:\nthat is the file to send." % path not in p.stdout.replace("./report.txt", str(path)):
            wrong.append("the screen does not name the file: %r" % p.stdout[-300:])
        size, total = (own / "halo2-port").stat().st_size, subprocess.run(["cksum", str(own / "halo2-port")], capture_output=True, text=True).stdout.split()[0]
        wants = [("The build", "Source: 0123456789 of 2026-01-02\nThe game's program: halo2-port, %d bytes, checksum %s (cksum)\n" % (size, total)),
                 ("Settings", "HALO2_PORT_LOG_MB = 20\nHALO2_PORT_GRAPHICS = vulkan\nHALO2_PORT_SOUND_ALSA_DEVICE = (a text, left out here)\n"
                  "PORT_ONLINE_ADDRESS = (an address)\n" if
                  how == "no start" else "HALO2_PORT_LOG_MB = 20 (settings.txt)\nHALO2_PORT_WINDOW = 1 (a start file)\n"),
                 ("The game before it", "written by (user)\n"),
                 ("The check of this PC", "What check-pc.sh found on this PC")]
        wants.append(("The build", {
            "another build": "NOT OF ONE BUILD: the program is test build 4, play.sh is test build 5\n",
            "a build with no name": "The build's name: none\n"}.get(how, "The build's name: %s\n" % "test build 5")))
        if how == "as it is":
            wants.append(("The last game", report_cases.COPY_LINE + report_cases.FOLDER + "\n"))
            wants.append(("The check of this PC", "The folder of your copy of the game's files is in order."))
        if how == "a long log":
            wants.append(("The last game", " KB of this file are left out here)\n"))
            if "Quar" in text:
                wrong.append("part of a name from version.txt")
        for title, words in wants:
            if words not in (report_cases.section(text, title) or ""):
                wrong.append("the part \"%s\" lacks %r: %r" % (title, words, (report_cases.section(text, title) or "")[:400]))
        if len(text) > 700000:
            wrong.append("the file is long: %d" % len(text))
        return wrong

    # the awk that awk is not here
    default = pathlib.Path(shutil.which("awk")).resolve().name
    others = [name for name in ("gawk", "mawk", "original-awk") if shutil.which(name) and name != default] + (
        ["busybox awk"] if shutil.which("busybox") else [])
    other = others[0] if others else None
    runs = [how for how in REPORT_RUNS if how != "another awk" or other]
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        return [("make-report.sh, %s: %s" % (how, "; ".join(wrong)), not wrong) for how, wrong in zip(runs, pool.map(one, runs))]


def main():
    sys.path.insert(0, str(ROOT / "port"))
    import test_settings
    test_settings.own(ROOT / "build" / "port" / "pc-check-linux-root", rootless=("halo2-port",))
    chosen = [(i, case) for i, case in enumerate(CASES) if not sys.argv[1:] or i == 0 or case[0] in sys.argv[1:]]
    shells = [shell for shell in SHELLS if shutil.which(shell)]
    if OUT.exists():
        shutil.rmtree(OUT)
    bad = 0
    # (a line about what a package brings has its next step in the packages' list at the end)
    failing = re.findall(r'\bfailed "((?:[^"\\]|\\.)*)"', SCRIPT.read_text())
    failing = [text for text in failing if not re.search(PACKAGE_LINES, text)]
    for problem in report_cases.same_texts((SCRIPT.parents[1] / "windows/report.h").read_text(), SCRIPT.read_text()) + \
            report_cases.without_a_step(failing) + (["only %d failing lines were found" % len(failing)] if len(failing) < 14 else []):
        print("FAIL: " + problem)
        bad += 1
    older = [] if sys.argv[1:] else older_checks()
    for what, good in older:
        print("%s: %s" % ("ok" if good else "FAIL", what))
        bad += not good
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for shell in shells:
            runs = list(pool.map(lambda one: run_case(shell, *one), chosen))
            order = said(runs[0]["text"])
            if [label for label, _ in order] != ["passed"] * 18:
                print("FAIL %s: %s: the lines of a PC in order: %s" % (shell, CASES[0][0], order))
                bad += 1
            for (_, case), run in zip(chosen, runs):
                wrong = problems(case, run, order)
                bad += bool(wrong)
                if wrong:
                    print("FAIL %s: %s: %s" % (shell, case[0], "; ".join(wrong)))
            starts = [] if sys.argv[1:] else play_checks(shell) + report_checks(shell)
            bad += sum(1 for _, good in starts if not good)
            for what, good in starts:
                if not good:
                    print("FAIL %s: %s" % (shell, what))
            print("%s: check-pc.sh on %d PCs, play.sh and make-report.sh %d checks" % (shell, len(chosen), len(starts)))
    print("%d fail" % bad if bad else "all as they must be (%s)" % ", ".join(shells))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
