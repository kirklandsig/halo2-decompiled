"""port/runtime/linux/check_pc_cases.py: the PCs check_pc_checks.py makes up,
and the lines check-pc.sh must say on each of them.

Begin at ORDER, the PC on which everything passes. CASES has all the PCs: each
says what it changes of ORDER and which lines that brings. INSTEAD says which
lines of the PC in order go when such a line comes. What stands above ORDER,
and between ORDER and CASES, are the texts and numbers the cases are made of."""

FOLDER_32, FOLDER_64 = "/usr/lib/i386-linux-gnu", "/usr/lib/x86_64-linux-gnu"
LIBRARIES = ("libm.so.6", "libSDL2-2.0.so.0", "libvulkan.so.1", "libpulse.so.0",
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

# OWN_KEYS: the keys of a pad that numbers its buttons in a way of its own. PAD_LINE: the beginning of a line for it in a library's
# list of gamepads. \x00 is a byte of its own. The digits after it are the pad's bus (3), maker (0x1234), model (0x5678) and
# version (0x0111), each with its low byte first: the numbers make_gamepads gives a pad.
OWN_KEYS = "fff00000000 0 0 0 0"
PAD_LINE = b"\x0003000000341200007856000011010000,A Pad,a:b1,\0"
# the keys an Xbox pad says it has, as a 64-bit kernel writes them
XBOX_KEYS = "7cdb000000000000 0 0 0 0"
KEYBOARD_KEYS = "1000000000000 0 0 0 fffffffffffffffe"  # and the A button
# what the kernel says of the two halves of one of Nintendo's: keys, axes, model and maker
LEFT_HALF = ("f00000000 0 0 0 27e0000000000000 0 0 0 0", "3", 0x2006, 0x057e)
RIGHT_HALF = ("5bdb000000000000 0 0 0 0", "18", 0x2007, 0x057e)

# What a PC in order has, one on which everything passes. A case changes some of it. The keys with no word beside them:
#   system     its name in SYSTEMS
#   machine    what uname says of the processor
#   library    what getconf says of the C library; None: it is another one
#   loader     the status with which the 32-bit loader ends; None: there is no loader
#   cards      the makers' numbers of the graphics cards
#   nvidia     the version of NVIDIA's own driver, where the kernel has it
#   drivers    the graphics drivers that have a list for the Vulkan loader
#   node       the rights of the card's device
#   pads       for each gamepad its event device and that device's rights, then "made" for one that a program shows,
#              or its keys, axes, model and maker where they are not the usual ones
#   line       the library whose list of gamepads has PAD_LINE
#   room       MB free on the disk of the saves
#   writes     whether the folder of the saves can be written to
#   log        the last game's log
#   runs       whether a game that runs now holds that log
#   desktop    whether there is a display
#   window     whether nobody reads the screen, so that a message window comes; "file": an older desktop collects the
#              words in a file; "KDE": the desktop is KDE
#   needs      the second number of the C library the program needs: 34 is 2.34
ORDER = {
    "system": "ubuntu", "machine": "x86_64", "library": "glibc 2.39", "loader": 0,
    "lacks": (),              # libraries that are here in their 64-bit form alone
    "without": {},            # what a library needs in turn and lacks
    "x32": False,             # whether the libraries in lacks are here in the x32 form, which is of no use to the game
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
    "pads": (("event5", 0o644),), "line": None, "room": 90000, "writes": True, "log": None, "runs": False,
    "desktop": True, "window": False,
    "started": "with words",  # or "a double click": the program and the copy found by the script itself
    "program": "starts",      # what the game's program does: a word of PROGRAMS in check_pc_checks.py; "nothing": its file is not there; None: not given
    "data": True, "needs": 34,  # data: whether the game's program has written down the copy of last time
    "copy": ("Maps", "Default.xbe"),  # the player's own files, in letters of any case; "an image": one file, the image of the disc
    "image copied": False,    # whether a disc image's files lie beside the program, in "game files"
    "films": True,            # and the folder of the films among them
    "xbe": False,             # whether a setting names the executable; True: in the environment; "in the file": in the settings file
    "file": None,             # the player's settings file; COPY in it: the copy, with the mark a Windows editor puts first
    "home": "set",            # "listed": the list of users alone has it; "none": nothing does
}

# What the game's program says of a wrong copy (port/link/data_folder.c), a folder's name in it. answer() in check_pc_checks.py
# puts "port link: game data: " before each text. WRONG_COPY ends with the same words, the beginning of a second line:
# NO_EXECUTABLE follows it there (PROGRAMS in check_pc_checks.py).
WRONG_COPY = "there is no maps folder in /made/up folder. Start the game with play.sh\nport link: game data: "
NO_EXECUTABLE = "the game's executable, default.xbe, is not beside the maps folder. The menus work"
BAD_EXECUTABLE = "the game's executable, default.xbe, is not one this program can read"
SHUT_EXECUTABLE = "the game's executable, default.xbe, cannot be opened"
# what the program says of two map packs, one of them not whole (map_packs.c); the folder is for the screen alone. The x fills the
# line that answer() in check_pc_checks.py begins with "port link: game data: "
PACK_FOLDER = "The folder: /made/up/content/a pack"
PACKS = "x\nport runtime: map packs: 2 found with 4 maps, 3 of them good.\n" \
    "port runtime: map packs: fault: pack 2: the file of one of its maps is missing. Copy the pack again. " + PACK_FOLDER + "\n" \
    "port runtime: map packs: pack 1: patch.lvl has 185340 bytes; 1 map file. The folder: /made/up/content/one"
# What check-pc.sh itself says: FIXED at the end of the report on a system that mounts its own part read-only, and the NO_ texts
# as the beginning of a line.
FIXED = "\nThis system keeps its own part read-only, so it may refuse that, and its next update may take\n" \
    "the packages away again. Its own guide says how it takes packages."
NO_MUSIC = "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form"
NO_WMA = "The game's music will be silent: the 32-bit libavcodec here was built without the decoder for it."
NO_FILMS = "Your copy has the game's films, and the 32-bit libavcodec here was built without the decoder for them"
# what is in every libavcodec, the names of all codecs, and the words of the two decoders themselves
CODEC_NAMES = b"\0wmav2\0binkvideo\0Bink video\0binkaudio_rdft\0"
DECODER_WORDS = {"music": b"prev_block_len_bits %d out of range\n\0", "films": b"Too many block type values\n\0"}
# the label and the beginning of its line where it cannot name a package
NO_PACKAGE = ("to know", "This check does not know the decoder's package on this release")

# The last game's logs. GAME_LOG is the beginning of each one below. SHORT_LOG has one line on the pictures, GOOD_LOG is that of a
# good game, and BAD_LOG that of one in which much went wrong, with a folder's name in it.
GAME_LOG = "port build: 5\nport runtime: this game's settings: HALO2_PORT_GRAPHICS=vulkan\n"
# the line that every game ends with, but for one that crashed or was ended from outside
END_LINE = "port link: sse fix-up: 0 moves made unaligned in the run, at 0 places\n"
# its pictures stop, and come again
STOPPED = "port link: no new picture for 10 s\n"
GOES_ON = "port link: a new picture again, after 12 s\n"
SHORT_LOG = GAME_LOG + "port window: 100 frames shown (29.97 a second over the last 100), 2 events\n"
GOOD_LOG = GAME_LOG + "graphics: Vulkan backend on (A Card), depth buffer: 24-bit depth\n" + "".join(
    "port window: %d00 frames shown (%s a second over the last 100), 2 events\n" % row for row in enumerate(
        ("29.97", "4.43", "26.86", "30.00", "26.10", "11.45"), 1)) + END_LINE
KEYS_LINE = "port window: map: \"lefttriger:f\" is left out: the part before the colon is no button of the gamepad.\n"
KEYS_FILE_LINE = "port window: map: the file /made/up/keys.txt cannot be read, so its keys do not count. See whether it is there under that name\n"
BAD_LOG = GAME_LOG + "graphics: Vulkan backend on (llvmpipe (LLVM 20.1.2, 256 bits)), depth buffer: 24-bit depth\n" \
    "port runtime: the game's window could not be opened, so the game has ended. The reason: no display.\n" \
    "port runtime: drives: the disk of /made/up is full: the game could not write its copy of a map\n" \
    "port runtime: drives: the game may not write in /made/up, so it can keep no profile\n" \
    "port runtime: drives: the folder /made/up is no longer there: its drive was unplugged, or its network is down.\n" \
    "sound: music: the game's music is silent: the 32-bit libavcodec is not installed.\n" \
    "port online: another program on this PC has the ports 31000 to 31006; this copy takes 31100 to 31106\n" \
    "port online: ERROR: the copy of the game at 192.0.2.7 was built from another state of the port: the two cannot play together. " \
    "Everybody needs the same one.\n" + 2 * KEYS_LINE + KEYS_FILE_LINE
SOUND_LOST = "sound: pulse output: no sound device now, silence until one opens. Plug in or switch on speakers or headphones: the sound comes by itself\n"
SOUND_BACK = "sound: pulse output: a sound device opened, playing on it\n"

# A case: its name, what differs from ORDER, the lines it must give, and
# what the report must say of the packages to install.
# A line is its label and the beginning of its words. It comes in place of
# lines of the PC in order (INSTEAD), or is one more.
# The last part is a text that ends where a line of the report ends. None:
# the report must not say that a package is missing.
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
    ("the sound card's library alone", {"system": "suse", "lacks": ("libpulse.so.0",)}, [
        ("passed", "The sound card's library (ALSA) is here")], "    sudo zypper install libpulse0-32bit"),
    ("no sound library", {"system": "other", "lacks": ("libpulse.so.0", "libasound.so.2")}, [
        ("DID NOT PASS", "No sound library is here")],
     "What is missing: the 32-bit (i386 or i686) packages of your system for\n    libpulse.so.0"),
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
    # (what a row changes besides the system is in the case's name too)
    (", ".join(["no music decoder", system] + [
        {"packages": "newer packages", "ostree": "one image", "fixed": "read-only"}[key] for key in more]),
     dict({"system": system, "lacks": ("libavcodec.so.60",)}, **more), [("DID NOT PASS", NO_MUSIC)] + told, command)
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
    ("a gamepad with buttons of its own numbers", {"pads": (("event5", 0o644, OWN_KEYS), ("event7", 0o644))}, [
        ("to know", "Gamepads that number their buttons in a way of their own: 1 of 2.")], None),
    ("such a gamepad with a line in the window library", {"pads": (("event5", 0o644, OWN_KEYS),), "line": "SDL2"}, [], None),
    ("such a gamepad with a line in the library under it", {"pads": (("event5", 0o644, OWN_KEYS),), "line": "SDL3", "layer": "SDL 3"}, [], None),
    ("a line for another gamepad there", {"pads": (("event5", 0o644, OWN_KEYS, "3003f", 0x5679),), "line": "SDL2"}, [
        ("to know", "Gamepads that number their buttons in a way of their own: 1 of 1.")], None),
    ("a gamepad in two halves", {"pads": (("event5", 0o644, *LEFT_HALF), ("event7", 0o644, *RIGHT_HALF))}, [], None),
    ("three halves of one and a gamepad", {"pads": (("event5", 0o644, *LEFT_HALF), ("event7", 0o644, *LEFT_HALF), ("event8", 0o644),
                                                     ("event9", 0o644, *RIGHT_HALF))}, [
        ("passed", "Gamepads that can be read: 2."), ("to know", "Halves of a gamepad without their other half: 1.")], None),
    ("half a gamepad alone", {"pads": (("event5", 0o644, *RIGHT_HALF),)}, [
        ("to know", "Halves of a gamepad without their other half: 1.")], None),
    ("a gamepad of another maker with one stick", {"pads": (("event5", 0o644, *LEFT_HALF[:2]),)}, [], None),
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
    ("a gamepad that a program has closed and shows", {"pads": (("event5", 0), ("event7", 0o644, "made"))}, [
        ("to know", "1 of 1 gamepads may not be read by your account, and a program shows 1.")], None),
    ("two halves that a program has closed and shows as one", {"pads": (("event5", 0, *LEFT_HALF), ("event6", 0, *RIGHT_HALF),
                                                                         ("event7", 0o644, "made"))}, [
        ("to know", "2 of 2 gamepads may not be read by your account, and a program shows 1.")], None),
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
        ("to know", "If you want the files of your disc's image copied, that takes about 5 GB more")], None),
    ("half a disk, and the files of an image beside the program", {
        "room": 3000, "started": "a double click", "data": False, "image copied": True}, [
        ("passed", "The folder's disk has room for the game's copies of its maps (3000 MB free).")], None),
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
        ("to know", "The last game took other network ports"),
        ("to know", "The last game met a copy of the game on your network that is of another build"),
        ("to know", "Your own keys, HALO2_PORT_WINDOW_MAP in settings.txt, have something that the last game could not use (parts of "
                    "the line: 2)."),
        ("to know", "The last game could use nothing of your file of keys")], None),
    ("a game whose sound went and came back", {"log": SHORT_LOG + SOUND_LOST + SOUND_BACK + END_LINE}, [
        ("passed", "The last game opened its window."),
        ("to know", "The last game was without a sound device for a while (1) and found one again each time.")], None),
    ("a game with no sound server", {"log": SHORT_LOG + SOUND_LOST + END_LINE}, [
        ("passed", "The last game opened its window."),
        ("DID NOT PASS", "The last game had no sound device at its end")], None),
    ("a game with no way to the speakers", {"log": SHORT_LOG + "sound: auto output: silence, as no way to the speakers opened: "
                                                    "check-pc, beside the program, says what is missing\n" + END_LINE}, [
        ("passed", "The last game opened its window."),
        ("DID NOT PASS", "The last game had no sound: no way to the speakers opened.")], None),
    ("a game whose music the decoder refused", {"log": SHORT_LOG + "sound: music: libavcodec, the 32-bit one does not take the game's "
                                                         "music, the music is silent. Install your system's newest one\n" + END_LINE}, [
        ("passed", "The last game opened its window."),
        ("DID NOT PASS", "The last game had no music.")], None),
    # (nothing is said of the films' decoder where there is no libavcodec at all, also after a game)
    ("a game on a PC without libavcodec", {"log": SHORT_LOG + END_LINE, "lacks": ("libavcodec.so.60",)}, [
        ("passed", "The last game opened its window."), ("DID NOT PASS", NO_MUSIC)], "    sudo apt install libavcodec60:i386"),
    ("a game that was ended from outside", {"log": SHORT_LOG}, [
        ("passed", "The last game opened its window."),
        ("to know", "The last game was gone all at once, without a word of its own.")], None),
    ("a game whose pictures had stopped", {"log": SHORT_LOG + STOPPED + GOES_ON + STOPPED}, [
        ("passed", "The last game opened its window."),
        ("DID NOT PASS", "The last game showed no new picture for 10 seconds or more, and none came until it ended.")], None),
    ("a game whose pictures stopped for a while", {"log": SHORT_LOG + STOPPED + GOES_ON + END_LINE}, [
        ("passed", "The last game opened its window.")], None),
    ("a game that still runs", {"log": SHORT_LOG, "runs": True}, [("passed", "The last game opened its window.")], None),
    ("a game that crashed in play", {"log": SHORT_LOG + "port runtime: the game crashed: a bad address (signal 11), a read of 0x0, at 0x8050000\n"}, [
        ("to know", "The last game started with no terminal ended in a crash: a bad address (signal 11)."),
        ("passed", "The last game opened its window.")], None),
    ("a game that ended at once", {"log": GAME_LOG}, [("DID NOT PASS", "The last game ended before its window opened")], None),
    ("a program with no mark", {"program": "no mark"}, [("DID NOT PASS", "The game's program is not marked as one")], None),
    ("a disk that runs no programs", {"program": "no programs"}, [("DID NOT PASS", "This folder is on a disk that runs no programs")], None),
    ("no program there", {"program": "nothing"}, [
        ("to know", "The C library is version 2.39."), ("DID NOT PASS", "The game's program could not be opened.")], None),
    ("the wrong folder of files", {"program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy")], None),
    ("two map packs, one of them not whole", {"program": "packs"}, [
        ("to know", "Map packs: 2 found with 4 maps, 3 of them good."),
        ("DID NOT PASS", "Map packs: pack 2: the file of one of its maps is missing. Copy the pack again.")], None),
    ("no executable beside the maps", {"program": "no executable", "copy": ("maps",)}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not beside the maps folder.")], None),
    ("an executable beside the maps that is not the game's", {"program": "other executable"}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) is not one that the game can use")], None),
    ("an executable beside the maps that may not be opened", {"program": "shut executable"}, [
        ("DID NOT PASS", "Your copy of the game's executable (default.xbe) may not be opened by your account")], None),
    ("no films in the copy", {"films": False}, [("to know", "Your copy has no films")], None),
    ("the image of the disc", {"copy": "an image", "program": "from the image"}, [
        ("passed", "The image of your disc is in order, and the game can play from it.")], None),
    ("the image of last time", {"started": "a double click", "copy": "an image", "program": "from the image"}, [
        ("passed", "The image of your disc is in order, and the game can play from it.")], None),
    ("an image without films", {"copy": "an image", "program": "no films in the image"}, [
        ("passed", "The image of your disc is in order, and the game can play from it."),
        ("to know", "Your copy has no films")], None),
    ("a file that is no image", {"copy": "an image", "program": "no image"}, [
        ("DID NOT PASS", "The game cannot play from the file that was given as your copy of the game")], None),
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
    ("a settings file beside the program", {"program": "a file beside it"}, [
        ("to know", "There is a settings.txt beside the game's program, and the game does not read it.")], None),
    ("one such line", {"program": "one setting"}, [("to know", "The settings file, settings.txt, has lines that the game cannot use (1 of them)")], None),
    ("no fixed memory", {"program": "memory"}, [("DID NOT PASS", "The game's program starts and cannot have the memory")], None),
    ("a double click, in a message window", {"window": True, "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("a double click on an older desktop", {"window": "file", "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("a double click on KDE", {"window": "KDE", "pads": ()}, [("to know", "No gamepad is plugged in.")], None),
    ("the wrong folder of files, in a window on KDE", {"window": "KDE", "program": "data", "copy": ()}, [
        ("DID NOT PASS", "Something is wrong with the folder of your copy of the game's files.")], None),
]
# Which lines of the PC in order must not be there when a case has a line of
# its own. A row: how the case's line begins, and how each line begins that
# goes.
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
    # (with no libavcodec that loads, nothing is said of the films. The exception is one beside the program: that case has its own line)
    ("The game's music will be silent: its decoder", ["Your copy has the game's films"]),
    ("The sound card's library", ["The sound library"]), ("No sound library", ["The sound library"]),
    ("This folder is on a disk", ["The game's program starts here", "The folder of your copy"]),
    ("No gamepad", ["Gamepads that"]), ("1 of 2 gamepads", ["Gamepads that"]), ("1 of 1 gamepads", ["Gamepads that"]), ("2 of 2 gamepads", ["Gamepads that"]), ("Gamepads that number", ["Gamepads that can"]),
    ("Gamepads that a program", ["Gamepads that can"]),
    ("Halves of a gamepad", ["Gamepads that can"]),
    ("The folder cannot", ["The folder can be"]), ("The folder's disk has 300", ["The folder's disk has room"]),
    ("The folder's disk has room for the game's copies of its maps (3000", ["The folder's disk has room"]),
    ("If you want the files of your disc's image", ["The folder of your copy", "Your copy of the game's exec",
                                                    "Your copy has the game's films"]),
    ("The image of your disc", ["The folder of your copy"]),
    ("The game cannot play from the file", ["The folder of your copy", "Your copy of the game's exec", "Your copy has the game's films"]),
    ("The game's program is not marked", ["The game's program starts here", "The folder of your copy"]),
    ("The game's program could", ["The game's program starts here", "The folder of your copy"]),
    ("Something is wrong", ["The folder of your copy", "Your copy of the game's exec", "Your copy has the game's films"]),
    ("The game's program starts and", ["The game's program starts here", "The folder of your copy"]),
]
