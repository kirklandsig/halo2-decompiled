#!/usr/bin/env python3
"""port/link/player_folder_test.py checks the folders that player_folder.py makes for players.

Start at main. It runs the checks for folders and game directly.
PARTS maps each other part to its test function.

    python3 port/link/player_folder_test.py [PART ...] [--no-wine]
    python3 port/link/player_folder_test.py game --program FILE --data COPY [--xbe FILE] [--only NAME,NAME]

By default, all parts except game run with stand-ins and made-up game files. The first-start tests use the small
program from first_start_test.py. It links the port's first_start.c, disc_image.c and data_folder.c to find
and check the player's copy.
Only game needs a program built by port/link.py and the player's own files. No test opens a window.
Commands that run different parts can run at the same time.

folders  Check the files, dates, permissions, line endings, licence and commit in the folders and archives.
         Two builds must give identical bytes. Check that the command refuses invalid programs and reports
         names and paths from the build machine. Try each name in the test files in UTF-8 and UTF-16LE.
         Check Linux library requirements and package advice on Debian, Ubuntu, Fedora and Arch.
         Check the build name and settings in the start files and Windows program.
linux    Start play.sh with simulated desktop dialogs and in a terminal. Try disc images, folders, remembered
         paths, maps and drives beside the program, cancellation and a program that cannot start.
windows  Under Wine, start the program directly and through play.cmd. Try dropped paths with special characters,
         an upgrade with existing saves, settings, missing game files and interruptions during the copy check.
shells   Run play.sh in each available shell in SHELLS with a script in the game's place. Check settings,
         an environment with only HOME, a read-only folder, logging with and without a reader, two games
         at once, Ctrl+C and the exit status.
pc       Use bubblewrap (bwrap) to hide selected 32-bit libraries. Check the messages and package advice
         from check-pc.sh for each system in SYSTEMS.
other    Run check-pc.sh and launch the menu entry made by play.sh on the installed GNOME and KDE Flatpak
         platforms with their 32-bit libraries. GNOME uses gio and KDE uses its own menu entry parser.
game     Run FILE from a read-only folder with the libraries listed in LACKING missing in turn. Also try
         the desktop menu entries on the available Flatpak platforms. Check the message against LACKS
         and, outside Flatpak, the exit status or continued play. Check for crashes. Each run takes about a minute.
         Use --only to select cases.
"""
import argparse
import collections
import concurrent.futures
import importlib.util
import io
import json
import os
import pty
import re
import select
import shutil
import signal
import struct
import subprocess
import sys
import tarfile
import time
import types
import zipfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]


def load(name):
    spec = importlib.util.spec_from_file_location("port_link_" + name, ROOT / "port" / "link" / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


first, maker = load("first_start_test"), load("player_folder")
import whole  # noqa: E402
OUT = ROOT / "build" / "port" / "player-folder-test"         # (a folder in it for each part: main)
COMMIT = types.SimpleNamespace(name="0123456789" * 4, time=1800000000, changes=[])
WINDOWS_FILES = {"halo2-port.exe", "play.cmd", "check-pc.exe", "by-hand.txt", "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt",
                 "recomplauncher.json", "make-report.cmd", "version.txt"}
LINUX_FILES = {"halo2-port", "play.sh", "check-pc.sh", "by-hand.txt", "make-report.sh", "version.txt", "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt"}
GIVEN_NONE = "The game needs your copy of its files, so it did not start."


def refused(call, *words):
    """whether a call is refused, with these words"""
    try:
        call()
    except maker.Refused as e:
        return all(word in str(e) for word in words)
    return False


def windows_program(stamp):
    """the head of a Windows program with the linker's time in it"""
    header = 0x80
    dos = b"MZ".ljust(0x3c, b"\0") + struct.pack("<I", header)
    return dos.ljust(header, b"\0") + b"PE\0\0" + struct.pack("<HHI", 0x14c, 3, stamp) + bytes(200)


def linux_program(turn=1, libraries=("libc.so.6", "libm.so.6"), version=34, code=b"code"):
    """Return a made-up ELF image with the given code, libraries and required GLIBC_2.version.
    The value of turn sets both the 20-byte build ID and the debug file checksum."""
    names = b"\0.names\0.note.gnu.build-id\0.gnu_debuglink\0"
    needs = b"\0" + b"".join(x.encode() + b"\0" for x in libraries) + b"GLIBC_2.4\0GLIBC_2.%d\0" % version
    build_id = struct.pack("<3I", 4, 20, 3) + b"GNU\0" + bytes([turn] * 20)
    debug_link = b"a.debug\0" + struct.pack("<I", turn)
    dynamic = b"".join(struct.pack("<II", maker.DT_NEEDED, needs.index(x.encode() + b"\0")) for x in libraries) + bytes(8)
    parts = [(0, b""), (names.index(b".names"), names), (names.index(b".note.gnu.build-id"), build_id),
             (names.index(b".gnu_debuglink"), debug_link), (0, code), (0, needs), (0, dynamic)]
    name_table, strings, loader = 1, 5, 6
    head = bytearray(b"\x7fELF\x01\x01\x01".ljust(whole.ELF_HEADER_SIZE, b"\0"))
    body, table = b"", b""
    for i, (name, data) in enumerate(parts):
        kind, link = (whole.ELF_DYNAMIC, strings) if i == loader else (1, 0)
        table += whole.ELF_SECTION_HEADER.pack(name, kind, 0, 0, len(head) + len(body), len(data), link, 0, 4, 0)
        body += data
    struct.pack_into("<H", head, whole.ELF_MACHINE_OFFSET, whole.ELF_I386)
    struct.pack_into("<I", head, whole.ELF_SECTION_TABLE_OFFSET, len(head) + len(body))
    struct.pack_into("<3H", head, whole.ELF_SECTION_STRIDE_OFFSET, whole.ELF_SECTION_HEADER.size, len(parts), name_table)
    return bytes(head) + body + table


def written_folders(base):
    """Build each system's folder twice. Return a dictionary keyed by system.
    Each value is a list of two triples (folder path, archive bytes, {file name: file bytes})."""
    made = {}
    base.mkdir(parents=True, exist_ok=True)
    (base / "make-report.cmd").write_bytes(b"@rem a line\r\n")
    for turn in (1, 2):
        # another time of the linker's, another folder of the machine's
        files = {"windows": maker.windows_files(windows_program(turn), windows_program(turn + 5), b"list\r\n", COMMIT, "a command",
                                                report=maker.report_files(base)),
                 "linux": maker.linux_files(linux_program(turn), {}, COMMIT, "a command")}
        for system in files:
            folder = base / str(turn) / ("halo2 " + system)
            archive = maker.write(folder, files[system], system, COMMIT.time)
            made.setdefault(system, []).append((folder, archive.read_bytes(), first.listing(folder)))
    return made


def check_folders(check):
    base = OUT / "folders"
    made = written_folders(base)
    check_what_is_in(check, made)
    check_windows_folder(check, *made["windows"][0])
    check_linux_folder(check, *made["linux"][0])
    check_films(check, base / "decoder", *[made[system][0][2] for system in ("windows", "linux")])
    check_names(check, made["linux"][0][2])
    check("no program for Linux", refused(lambda: maker.linux_files(b"MZ" + bytes(99), {}, COMMIT, ""), "no 32-bit program"))
    check("no program for Windows", refused(lambda: maker.stamped(linux_program(), 1), "is none"))
    check("a file in the folder's place", refused(lambda: maker.write(base / "1" / "halo2 linux.tar.gz", {}, "linux", 1), "not a folder"))
    check("settings", maker.settings_of(["PORT_ONLINE_ADDRESS=off", "HALO2_PORT_WINDOW_SCALE=2", "HALO2_PORT_A=50% (b)=c"]) ==
          {"PORT_ONLINE_ADDRESS": "off", "HALO2_PORT_WINDOW_SCALE": "2", "HALO2_PORT_A": "50% (b)=c"} and
          all(refused(lambda word=word: maker.settings_of([word]), "--set takes") for word in
              ("PATH=x", "HALO2_PORT_A", "HALO2_PORT_A=", "HALO2_PORT_A=\"b", "HALO2_PORT_A=$(x)", "HALO2_PORT_A='b", "HALO2_PORT_A=a\nb")))


def check_what_is_in(check, made):
    """The files of either folder, and the ones that both have."""
    for system, names in (("windows", WINDOWS_FILES), ("linux", LINUX_FILES)):
        (folder, packed, listing), (_, packed_again, listing_again) = made[system]
        check("%s: its files" % system, set(listing) == names, sorted(listing))
        check("%s: the same bytes twice" % system, packed == packed_again and listing == listing_again)
        check("%s: the files' dates and marks" % system, all(
            os.stat(folder / n).st_mtime == COMMIT.time and
            bool(os.stat(folder / n).st_mode & 0o111) == n.endswith((".exe", ".sh", "-port")) for n in names))
        check("%s: the licence" % system, listing["LICENSE.txt"].replace(b"\r\n", b"\n") == (ROOT / "LICENSE").read_bytes() and
              b"GNU GENERAL PUBLIC LICENSE" in listing["LICENSE.txt"][:200])
        check("%s: what it was built from" % system, COMMIT.name.encode() in listing["built-from.txt"] and
              maker.SOURCE.encode() in listing["built-from.txt"] and b"no commit" not in listing["built-from.txt"],
              listing["built-from.txt"])
        text = listing["READ ME FIRST.txt"].decode("ascii")
        check("%s: the page" % system, "@" not in text and "default.xbe" in text and "HALO2_PORT_ROOT" in text and
              "LICENSE.txt" in text and all(len(x) < 120 for x in text.splitlines()), text[:300])
        words = " ".join(text.split())
        check("%s: the page on a closed window, and where the settings are listed" % system,
              "a level of a campaign that you play alone, the game first saves it" in words and
              "is port/docs/settings.md in the source" in words)
        check("%s: the page on map packs" % system, "Make a folder named content beside the maps folder of your copy" in words and
              "d has the files copied from your disc's image" in words)


def check_windows_folder(check, folder, packed, files):
    texts = [n for n in WINDOWS_FILES if not n.endswith((".exe", ".json"))]
    check("windows: line ends", files["make-report.cmd"] == b"@rem a line\r\n" and
          all(files[n].count(b"\n") == files[n].count(b"\r\n") > 0 for n in texts))
    # the launcher starts the start file with the folder it puts the copy in and the saves' given, and nobody at a keyboard
    launcher = json.loads(files["recomplauncher.json"])
    begins, drives = launcher["start"], launcher["start"]["env"].get("HALO2_PORT_ROOT", "")
    start = files["play.cmd"].decode("ascii").split("\r\n")
    pauses = [line for line in start if "pause" in line.split() and not line.startswith("rem")]
    check("windows: what the launcher starts", begins["program"] == ["play.cmd"] and begins["env"] == {
        "HALO2_PORT_DRIVE_D": "{install}/" + launcher["inputs"][0]["into"], "HALO2_PORT_ROOT": drives} and drives.startswith("{data}/") and
        launcher["saves"][0] == drives + "/u" and all(place.startswith(drives + "/") for place in launcher["saves"]) and
        all(line.startswith("if not defined RECOMPLAUNCHER ") for line in pauses) and pauses, launcher, pauses)
    with zipfile.ZipFile(io.BytesIO(packed)) as z:
        check("windows: the ZIP file", z.testzip() is None and {n: z.read(n) for n in z.namelist()} ==
              {folder.name + "/" + n: data for n, data in files.items()}, z.namelist())


def check_linux_folder(check, folder, packed, files):
    program = files["halo2-port"]
    number = program.split(b"GNU\0")[1][:20]
    check("linux: the program's build number is its own", len(set(number)) > 5 and program.count(b"code") == 1 and
          number == maker.hashlib.sha256(program.replace(number, bytes(20))).digest()[:20], number)
    with tarfile.open(fileobj=io.BytesIO(packed)) as t:
        members = {m.name: m for m in t}
        check("linux: the file to hand on", {n: t.extractfile(m).read() for n, m in members.items() if m.isfile()} ==
              {folder.name + "/" + n: data for n, data in files.items()} and members[folder.name + "/play.sh"].mode == 0o755 and
              members[folder.name + "/LICENSE.txt"].mode == 0o644 and all(m.uid == 0 and not m.uname for m in members.values()),
              sorted(members))


def check_films(check, decoder, windows, linux):
    """The films' decoder in a Windows folder, and what each page says of the films. windows, linux: the folders' files"""
    names = {"avcodec-1.dll", "avutil-1.dll", "film-decoder-licence.txt", "film-decoder.txt"}
    first.make_folder(decoder, {name: name.encode() for name in names})
    films = maker.films_of(maker.demo_module(), str(decoder))
    whole = maker.windows_files(windows_program(1), windows_program(2), b"list\r\n", COMMIT, "a command", films)
    check("windows: the films' decoder", {name: (name.encode(), False) for name in names} == films and names <= set(whole) and
          not maker.films_of(None, None))
    pages = [" ".join(text.decode().split()) for text in (whole[maker.PAGE][0], windows[maker.PAGE], linux[maker.PAGE])]
    says = ["The films play with the decoder beside the game" in text for text in pages], ["so the game passes them over" in text for text in pages]
    check("the pages say what becomes of the films", says == ([True, False, False], [False, True, False]) and
          "The music and the films need" in pages[2] and all("the folder bink" in " ".join(text.split()) for text in pages), says)
    check("the pages say how a film ends and which line leaves a game", all(
        words in text for text in pages for words in ("begins with a film", "Don't Sign In", "the line that leaves is the first")))
    (decoder / "film-decoder.txt").unlink()
    check("windows: half a decoder", refused(lambda: maker.films_of(maker.demo_module(), str(decoder)), "film-decoder.txt"))


def check_names(check, unnamed):
    """The name of a build, and the names of what changed since the commit. unnamed: the files of a Linux folder without one"""
    text = lambda files, name: files[name][0].decode().replace("\r\n", "\n")
    build = [maker.windows_files(windows_program(1), windows_program(2), b"list\r\n", COMMIT, "a command", None, "test build 7 (a)"),
             maker.linux_files(linux_program(), {}, COMMIT, "a command", "test build 7 (a)")]
    start = text(build[0], maker.WINDOWS_START)
    check("a build's name",
          all("\n\nThis is test build 7 (a).\n\n" in text(files, name)
              for files in build for name in (maker.PAGE, maker.BUILT_FROM)) and
          '=port build: test build 7 (a)"' in start and
          not any(b"This is test build" in data for data in unnamed.values()) and
          "@" not in start.replace("@echo", ""), start[:300])
    changed = maker.built_from(types.SimpleNamespace(**dict(vars(COMMIT), changes=["port/a.c", "src/b.cpp"])), "x", [])
    check("what makes a build another one", [bool(maker.NOT_BUILT.search(n)) for n in (
        "port/link/README.md", "port/link/x_test.py", "port/link/x_test.cpp", "port/library/test.py", "port/a/__pycache__/b.pyc", "port/link/x.c",
        "port/test_settings.py", "src/unknown_1.cpp")] == [True] * 5 + [False] * 3)
    check("a tree with changes", "in no commit" in changed and "    port/a.c\n    src/b.cpp\n" in changed, changed)


def check_machine(check):
    """no name of this machine in a folder"""
    places, names = maker.machine_names()
    check("the machine: its places and names", str(ROOT) in places.values() and str(Path.home()) in places.values() and
          set(names) >= {"the home folder's name"}, sorted(places), sorted(names))
    files = {"windows": maker.windows_files(windows_program(1), windows_program(2), b"list\r\n", COMMIT, "a command"),
             "linux": maker.linux_files(linux_program(), {}, COMMIT, "a command")}
    for system in files:
        check("the machine: none of its names in the %s folder" % system, maker.machine_in(files[system], places, names) == [],
              maker.machine_in(files[system], places, names))
    # names that are nobody's, so that the test says the same on every machine; the folders are put together here, so that
    # no line of this file reads as somebody's
    homes, users, windows = "/%s/" % "home", "/%s/" % "Users", "C:\\%s\\" % "Users"
    places = {"the home folder": homes + "zyx quux", "the source's folder": "/srv/zyx-tree/port"}
    names = {"the user's name": "Zyxquux", "the computer's name": "port"}
    known = {"port"}.__contains__
    planted = [("the home folder", homes + "zyx quux/a"), ("the home folder", homes.upper() + "Zyx Quux"), ("the source's folder", "x/srv/zyx-tree/port/link/a.c"),
               ("the user's name", "by zyxquux."), ("the user's name", "ZYXQUUX"), ("the user's name", "D:\\zyxquux\\a"),
               ("the computer's name", "\\\\port\\share"), ("the computer's name", "/net/port/a"), ("a user's folder", homes + "other/.local"),
               ("a user's folder", windows + "other"), ("a user's folder", users + "other/x")]
    for system in files:
        missed = [(name, kind, what) for name in files[system] for kind in ("utf-8", "utf-16-le") for what, words in planted if
                  (name, what) not in maker.machine_in({name: (files[system][name][0] + words.encode(kind) + b"\0\0",)}, places, names, known)]
        check("the machine: each name in each %s file, in both encodings (%d cases)" % (system, 2 * len(planted) * len(files[system])),
              not missed, missed[:5])
    plain = ("zyxquuxes azyxquux zyxquux2 _zyxquux the port link: port/link /srv/zyx-tree/ports %s %s %%LOCALAPPDATA%%" % (homes, windows)).encode()
    got = maker.machine_in({"a": (plain,), "b": (plain.decode().encode("utf-16-le"),)}, places, names, known)
    check("the machine: words that only look like its names", got == [], got)
    check("the machine: a file's own name", maker.machine_in({"zyxquux.txt": (b"",)}, places, names, known) == [("zyxquux.txt", "the user's name")])
    check("the machine: a word of the source", maker.in_the_source("runtime") and not maker.in_the_source("nobodys" + "word"))


def check_command(check):
    """The command itself, with programs that lie there already."""
    built = OUT / "built"
    tag = built.relative_to(ROOT / "build" / "port").as_posix()
    built.mkdir(parents=True, exist_ok=True)

    def run(folder):
        """Ask the folder maker to package the Linux program already built under this tag."""
        command = [sys.executable, "-B", str(ROOT / "port" / "link" / "player_folder.py")]
        return subprocess.run(command + ["--built", tag, "--linux", str(folder)], cwd=str(ROOT), capture_output=True, text=True)

    for case, code, name, status, words in (
            ("clean", b"code", "clean", 0, "is ready"), ("the home folder", str(Path.home()).encode() + b"/x.c", "home", 1, "halo2-port has the home folder in it"),
            ("the user's name", b"\0" + Path.home().name.encode("utf-16-le") + b"\0\0", "user", 1, "halo2-port has the home folder's name in it"),
            ("a folder called after the user", b"code", "for " + Path.home().name, 1, "has the home folder's name in it")):
        (built / "image-run.elf").write_bytes(linux_program(code=code))
        folder = OUT / "command" / name
        q = run(folder)
        there = folder.exists(), maker.archive_name(folder, "linux").exists()
        check("the command: %s" % case, q.returncode == status and words in q.stdout + q.stderr and there == (not status,) * 2, q, there)
    # one that was linked before the source changed: the folder would name a commit it is not of
    os.utime(built / "image-run.elf", (1, 1))
    folder = OUT / "command" / "older"
    q = run(folder)
    check("the command: a program older than the source", q.returncode == 1 and not folder.exists() and
          "image-run.elf was linked before " in q.stderr and "Link it again" in q.stderr, q)


SYSTEMS = {
    "Debian": 'ID=debian\nVERSION_ID="13"\nVERSION_CODENAME=trixie\nPRETTY_NAME="Debian GNU/Linux 13 (trixie)"\n',
    "Ubuntu": 'ID=ubuntu\nID_LIKE=debian\nVERSION_ID="24.04"\nUBUNTU_CODENAME=noble\nPRETTY_NAME="Ubuntu 24.04 LTS"\n',
    "Fedora": 'ID=fedora\nVERSION_ID=43\nPRETTY_NAME="Fedora Linux 43 (Workstation Edition)"\n',
    "Arch": 'ID=arch\nPRETTY_NAME="Arch Linux"\n',
    "openSUSE": 'ID="opensuse-tumbleweed"\nID_LIKE="opensuse suse"\nPRETTY_NAME="openSUSE Tumbleweed"\nVERSION_ID="20261220"\n'}
PCI_DISPLAY_CONTROLLER = "0x030000\n"
PCI_VENDOR_AMD = "0x1002\n"
APT = "    sudo dpkg --add-architecture i386\n    sudo apt update\n    sudo apt install "
# (the C library's packages, then the others', of a PC with an AMD card)
PACKAGES = {
    "Debian": (APT, "libc6:i386", "libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386 libavcodec61:i386"),
    "Ubuntu": (APT, "libc6:i386", "libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386 libavcodec60:i386"),
    "Fedora": ("    sudo dnf install ", "glibc.i686", "libSDL2-2.0.so.0 vulkan-loader.i686 mesa-vulkan-drivers.i686 pulseaudio-libs.i686 libavcodec-free.i686"),
    "Arch": ("    sudo pacman -Syu ", "lib32-glibc", "lib32-vulkan-icd-loader lib32-vulkan-radeon lib32-libpulse")}


def check_needs(check):
    """what the Linux program needs, and what the folder's own check says on a PC that lacks it"""
    needs = maker.linux_needs(linux_program())
    check("needs: read", needs == ({"libc.so.6", "libm.so.6"}, 34), needs)
    for what, program, words in (
            ("another library", linux_program(libraries=("libc.so.6", "libSDL2-2.0.so.0")), "linked with libSDL2-2.0.so.0"),
            ("a newer C library", linux_program(version=38), "version 2.38 of it")):
        check("needs: %s is refused" % what, refused(lambda program=program: maker.linux_files(program, {}, COMMIT, ""), words))
    base = OUT / "needs"
    files = maker.linux_files(linux_program(), {}, COMMIT, "a command")
    for system, release in SYSTEMS.items():
        if system not in PACKAGES:
            continue
        for bare in (True, False):
            pc = base / ("%s %s" % (system, "bare" if bare else "C library"))
            root, folder = pc / "root", pc / "halo2"
            card = root / "sys" / "bus" / "pci" / "devices" / "0"
            for path in (root / "etc", root / "lib", root / "usr" / "lib32", card, folder, pc / "home", pc / "bin"):
                path.mkdir(parents=True)
            (root / "etc" / "os-release").write_text(release)
            (card / "class").write_text(PCI_DISPLAY_CONTROLLER)
            (card / "vendor").write_text(PCI_VENDOR_AMD)
            if not bare:
                # what the C library's package brings: the loader, which starts here, and the mathematical part
                script(root / "lib" / "ld-linux.so.2", "exit 0\n")
                (root / "usr" / "lib32" / "libm.so.6").write_bytes(b"\x7fELF\x01\x01\x01" + bytes(11) + b"\x03" + bytes(45))  # (3: this processor's 32-bit kind)
            for name, (data, program) in files.items():
                (folder / name).write_bytes(data)
                (folder / name).chmod(0o755 if program else 0o644)
                first.test_programs.ready_to_start(folder / name)
            for name in ("ldconfig", "apt-cache"):               # this PC's own lists say nothing of that one
                script(pc / "bin" / name, "")
            q = subprocess.run(["sh", str(folder / "check-pc.sh")], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60, env={
                "PATH": "%s:/usr/bin:/bin" % (pc / "bin"), "HOME": str(pc / "home"), "PORT_PC_CHECK_ROOT": str(root)})
            install, own, others = PACKAGES[system]
            want = install + (own + " " if bare else "") + others + "\n"
            check("needs: %s with %s: every package is named" % (system, "no 32-bit library at all" if bare else "the 32-bit C library alone"),
                  q.returncode == 1 and want in q.stdout and ("so the game's program does not start" in " ".join(q.stdout.split())) == bare and
                  (folder / "pc-check.txt").read_text() in q.stdout and str(pc) not in (folder / "pc-check.txt").read_text(), q.stdout[-1500:], q.stderr)


def check_starts(check):
    """the start files as the folders have them"""
    windows, linux = maker.windows_start(), maker.linux_start({})
    goes = {x.split("goto ")[1].split()[0].lower() for x in windows.split("\n") if "goto " in x and not x.startswith(("rem", "echo"))}
    marks = {x[1:].lower() for x in windows.split("\n") if x.startswith(":")}
    check("play.cmd: plain letters, and every mark is gone to", windows.isascii() and goes == marks, goes ^ marks)
    named = [maker.windows_start("test build 5"), maker.linux_start({}, "test build 5")]
    check("the start files: the build's name", '=port build: test build 5"\n' in named[0] and "\nbuild='test build 5'\n" in named[1] and
          "test build" not in windows and "build='" not in linux, named)
    check("a build's name that is none", all(refused(lambda name=name: maker.build_name_of(name), "--build-name is up to 40 letters")
          for name in ("", "a'b", "x" * 41, " five", 'a"b')) and maker.build_name_of(None) is None)
    text = maker.linux_start({"HALO2_PORT_VULKAN_DEVICE": "50% Card (2)"})
    part = "choose()" + text.split("\nchoose()")[1].split("\n}\n")[0] + "\n}\n"
    part += text.split("# the settings this folder was made with\n")[1].split("\n\n")[0]
    got = [subprocess.run(["sh", "-c", part + "\nenv"], env=dict(more, PATH="/usr/bin:/bin"), capture_output=True, text=True).stdout
           for more in ({}, {"HALO2_PORT_VULKAN_DEVICE": "mine"})]
    check("play.sh: a setting of the folder's", "\nHALO2_PORT_VULKAN_DEVICE=50% Card (2)\n" in "\n" + got[0] and
          "\nHALO2_PORT_FILE_FIRST=HALO2_PORT_VULKAN_DEVICE\n" in "\n" + got[0] and
          "\nHALO2_PORT_VULKAN_DEVICE=mine\n" in "\n" + got[1] and "FILE_FIRST" not in got[1], part, got)
    # (for Windows they go into the finished program: check_windows starts one with some)
    image, asked = b"MZ..port folder settings:" + bytes(1100) + b"..", {"HALO2_PORT_B": "2", "HALO2_PORT_A": "1"}
    made = maker.with_settings(image, asked)
    check("the program for Windows: the folder's settings", len(made) == len(image) and maker.with_settings(image, {}) == image and
          made.startswith(b"MZ..port folder settings:HALO2_PORT_A=1|HALO2_PORT_B=2\0") and
          refused(lambda: maker.with_settings(b"MZ", asked), "no start for a player") and
          refused(lambda: maker.with_settings(image, {"HALO2_PORT_A": "x" * 1000}), "too long"), made[:80])


# ---- a Linux player ----

class Player(first.Place):
    """a folder with the start file, the small program in the game's place and a desktop"""

    def __init__(self, name, image):
        super().__init__(name, image)
        self.folder = self.base / "the game"
        self.folder.mkdir()
        shutil.copyfile(image, self.folder / "halo2-port")  # its mark lost, as some ways of unpacking do
        first.test_programs.ready_to_start(self.folder / "halo2-port")
        (self.folder / "play.sh").write_text(maker.linux_start({}))
        (self.folder / "check-pc.sh").write_text('printf "the check [%s] [%s]\\n" "$HALO2_PORT_DRIVE_D" "$*"\n')

    def play(self, *words, setting=None, cwd=None, **more):
        q = subprocess.run(["sh", str(self.folder / "play.sh")] + list(map(str, words)), env=self.environment(setting, more),
                           stdin=subprocess.DEVNULL, capture_output=True, timeout=120, cwd=str(cwd or self.base))
        return q.returncode, q.stdout.decode(), q.stderr.decode()

    def in_terminal(self, answer):
        """(the status, what was seen) of a start in a terminal without a desktop; the answer is typed at the question"""
        words, env = ["/bin/sh", str(self.folder / "play.sh")], self.environment(None, {})
        for name in ("DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(name, None)
        child, terminal = pty.fork()
        if child == 0:
            os.chdir(str(self.base))
            os.execve(words[0], words, env)
        return read_terminal(child, terminal, b"nothing to end: ", answer)


def read_terminal(child, terminal, at=None, typed=b"", seconds=60):
    """Return (exit status, terminal output as bytes). Send typed once when the output contains at.
    Kill the child if the terminal stays open past the time limit. Close the terminal and reap the child."""
    seen, until = b"", time.time() + seconds
    while time.time() < until:
        if not select.select([terminal], [], [], 1)[0]:
            continue
        try:
            part = os.read(terminal, 4096)
        except OSError:                                          # its end, on Linux
            break
        if not part:
            break
        seen += part
        if at is not None and at in seen:
            os.write(terminal, typed)
            at = None
    else:
        os.kill(child, signal.SIGKILL)
    os.close(terminal)
    return os.waitstatus_to_exitcode(os.waitpid(child, 0)[1]), seen


def check_linux(check):
    image = first.build(ROOT / "port")
    files = first.game_files()
    copies = OUT / "cases" / "copies"
    whole = first.make_folder(copies / "it's my game (1)", files)
    iso = copies / "my disc.iso"
    first.make_image(iso, files)
    p = Player("linux", image)
    got = p.play(**p.desktop(["0", "0 %s" % iso]))
    check("play.sh: the first start, with an image", first.ran(got, p.root / "d") and p.copy() == first.taken(files), got)
    got = p.play(**p.desktop([]))
    check("play.sh: the next start", first.ran(got, p.root / "d") and not p.asked(), got)
    got = p.play(whole)
    check("play.sh: a folder behind it", first.ran(got, whole) and p.memory() == "%s\n" % whole, got)
    got = p.play()
    check("play.sh: and it is remembered", first.ran(got, whole), got)
    got = p.play("my disc.iso", cwd=copies)
    check("play.sh: an image near it", first.ran(got, p.root / "d"), got)
    got = p.play(setting=whole)
    check("play.sh: the setting", first.ran(got, whole) and p.memory() == "%s\n" % (p.root / "d"), got, p.memory())
    p = Player("linux none", image)
    got = p.play(**p.desktop(["1"]))
    check("play.sh: no copy", first.ended(got, "no copy of the game was given"), got)
    got = p.play(copies, **p.desktop(["1"]))
    check("play.sh: a folder that is no copy", first.ended(got) and "There is no maps folder in %s" % copies in p.asked()[0], got, p.asked())
    p = Player("linux beside", image)
    first.make_folder(p.folder, files)
    got = p.play()
    check("play.sh: the maps folder beside it", first.ran(got, p.folder), got)
    p = Player("linux drives", image)
    (p.folder / "drives").mkdir()
    got = p.play(iso, HALO2_PORT_ROOT="")
    check("play.sh: a folder drives beside it", first.ran(got, p.folder / "drives" / "d") and not p.root.exists(), got)
    # a question in a terminal, with the start file between the program and the player, for the log
    p = Player("linux terminal", image)
    status, seen = p.in_terminal(b"%s\r" % str(whole).encode())
    log = p.root / "log.txt"
    check("play.sh: the question in a terminal", status == 0 and b"The file's name" in seen and b"main ran [%s]" % str(whole).encode() in seen and
          p.memory() == "%s\n" % whole and (p.folder / "log.txt").is_symlink() and log.exists(), status, seen)
    status, seen = p.in_terminal(b"")
    check("play.sh: and the next start asks nothing", status == 0 and b"The file's name" not in seen and b"main ran" in seen, status, seen)
    # the folder's check starts the program too: with no copy known that is no first start, which would ask the player
    p = Player("linux check", image)
    (p.folder / "check-pc.sh").write_bytes((ROOT / "port" / "runtime" / "linux" / "check-pc.sh").read_bytes())
    # (without a folder's name the game's program becomes play.sh: port/runtime/start_beside.c)
    os.replace(p.folder / "halo2-port", p.folder / "the program")
    (p.folder / "the program").chmod(0o755)
    script(p.folder / "halo2-port", 'here=$(dirname "$0")\n[ "$HALO2_PORT_DRIVE_D" ] || exec sh "$here/play.sh"\nexec "$here/the program"\n')
    q = subprocess.run(["sh", str(p.folder / "check-pc.sh")], env=p.environment(None, p.desktop(["0", "0 %s" % iso])), stdin=subprocess.DEVNULL,
                       capture_output=True, text=True, timeout=120)
    check("check-pc.sh: no copy is known, and none is asked for", "The game's program starts here." in " ".join(q.stdout.split()) and
          not p.asked() and p.memory() is None, q, p.asked())
    p = Player("linux broken", image)
    (p.folder / "halo2-port").write_text("#!/no/such/program\n")
    got = p.play()
    check("play.sh: a program that does not start", got[0] in (126, 127) and got[1] == "the check [] [%s]\n" % (p.folder / "halo2-port"), got)
    got = p.play(setting=whole)
    check("play.sh: the same with the setting", got[1] == "the check [%s] [%s]\n" % (whole, p.folder / "halo2-port"), got)


# ---- a Windows player ----

# what a start chooses for the player, and which of it is named for their settings file
CHOSEN = {"HALO2_PORT_FILE_FIRST": "", "HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_WINDOW_COUNTS": "100",
          "HALO2_PORT_WINDOW_SCALE": "3", "HALO2_PORT_WINDOW_TITLE_RATE": "1", "HALO2_PORT_VULKAN_DEVICE": "50% Card (2)",
          "HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_STATE_FILE": "", "HALO2_PORT_WINDOW_NEEDED": "1", "HALO2_PORT_DATA_SAID": "1"}
NAMED = ("HALO2_PORT_GRAPHICS", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_WINDOW_COUNTS", "HALO2_PORT_WINDOW_SCALE",
         "HALO2_PORT_WINDOW_TITLE_RATE", "HALO2_PORT_VULKAN_DEVICE")


# given is the path on the command line, answers supplies the dialog replies and settings sets the environment.
# how selects a call to play.cmd ("call"), a path dropped on it ("drop") or a direct launch of the program ("itself").
# again names an earlier start whose folder and saves this one reuses.
WindowsStart = collections.namedtuple("WindowsStart", "name given answers settings how again",
                                      defaults=(None, (), {}, "call", None))

# Each result holds the exit status, console text, dialog prompts, contents of output.txt
# and the case's top folder. We read output.txt after all starts finish. Starts that share
# a folder therefore see the last start's output.
WindowsLeft = collections.namedtuple("WindowsLeft", "status screen asked output top")

WINDOWS_BUILD = "test build 7"
# PORT_TEST_ENDS gives the stand-in an exit status and a message that simulates a copy check.
# The stand-in prints the message before first_start runs. A dash in place of the status
# makes it print the message and continue.
LOOKS_ENDED = {"broken off": "1 port link: disc image: half is copied",
               "broken off by hand": "-1073741510 port link: disc image: half is copied",
               "taken": "2 port runtime: a place is taken: the game cannot run without it", "blocked": "-1073741790 nothing",
               "whole, then a fault": "3 port link: disc image: all files are copied, and whole",
               "one failed, another chosen": "- port link: disc image: half is copied"}


class WindowsPlayer:
    """A Windows player's starts of the folder, under Wine: the copies of the game they have (whole, signs, faulty, iso, cut) and
    left, {a start's name: a WindowsLeft}."""

    def __init__(self, exe, wine):
        self.wine, self.base, self.files = wine, OUT / "cases" / "windows", first.game_files()
        self.program = maker.with_settings(exe.read_bytes(), {"HALO2_PORT_VULKAN_DEVICE": "50% Card (2)", "HALO2_PORT_WINDOW_SCALE": "3"})
        self.whole = first.make_folder(self.base / "my game (1)", self.files)
        self.signs = first.make_folder(self.base / "a&b,c;d=e^f%g", self.files)
        self.faulty = first.make_folder(self.base / "no fonts", {
            name: data for name, data in self.files.items() if "font" not in name.lower()})
        self.iso, self.cut = self.base / "my disc.iso", self.base / "cut.iso"
        for image in (self.iso, self.cut):
            first.make_image(image, self.files)
        os.truncate(self.cut, 60 * first.SECTOR)
        starts = self.starts()
        for start in starts:
            if not start.again:
                self.make_folder(start.name)
        first.make_folder(self.folder("beside"), self.files)
        (self.folder("drives") / "drives").mkdir()
        first.make_folder(self.base / "update" / "halo2 (old)", {
            "play.cmd": b"", "drives/u/a profile/name": b"mine", "drives/z/x": b"cache"})
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            for group in ([s for s in starts if not s.again], [s for s in starts if s.again]):
                list(pool.map(self.run, group))
        self.left = {start.name: self.what_it_left(start) for start in starts}

    def starts(self):
        w, whole = first.windows_path, first.windows_path(self.whole)
        chosen, own_place, temp = {"PORT_TEST_SETTINGS": "|".join(CHOSEN)}, {"HALO2_PORT_ROOT": ""}, {"TEMP": w(self.base)}
        return [
            WindowsStart("first", answers=[w(self.iso)]),
            WindowsStart("next", again="first"),
            WindowsStart("typed", whole),
            WindowsStart("none"),
            WindowsStart("wrong", w(self.cut), [w(self.whole / "default.xbe")]),
            WindowsStart("setting", settings={"HALO2_PORT_DRIVE_D": whole}),
            WindowsStart("beside"),
            WindowsStart("drives", w(self.iso), settings=own_place),
            WindowsStart("own place", w(self.iso), settings=own_place),
            WindowsStart("update", whole, settings=own_place),
            WindowsStart("dropped", w(self.iso), how="drop"),
            WindowsStart("dropped signs", w(self.signs), how="drop"),
            WindowsStart("chosen", whole, settings=chosen),
            WindowsStart("the player's", whole, settings=dict(chosen, HALO2_PORT_GRAPHICS="software", HALO2_PORT_VULKAN_DEVICE="mine")),
            # (their settings.txt, or what else lies among their saves: make_folder)
            WindowsStart("another in the settings", whole),
            WindowsStart("not written down", answers=[w(self.iso)]),
            WindowsStart("no card's loader", whole, settings={"WINEDLLOVERRIDES": "vulkan-1="}),
            WindowsStart("the processor by the settings", whole, settings={"WINEDLLOVERRIDES": "vulkan-1="}),
            WindowsStart("another build", whole),
            WindowsStart("faulty", w(self.faulty)),
            WindowsStart("launcher", settings={"HALO2_PORT_DRIVE_D": w(self.faulty), "RECOMPLAUNCHER": "1"}),
            WindowsStart("itself zipped", settings=dict(own_place, HALO2_PORT_START_FILE="port build: " + WINDOWS_BUILD, **temp), how="itself"),
            WindowsStart("itself first", answers=[w(self.iso)], settings=own_place, how="itself"),
            WindowsStart("itself next", settings=own_place, how="itself", again="itself first"),
            WindowsStart("itself signs", w(self.signs), settings=dict(own_place, **temp), how="itself"),
            WindowsStart("itself nearby", "my game (1)", settings=own_place, how="itself"),
            WindowsStart("itself none", settings=own_place, how="itself"),
            WindowsStart("itself chosen", whole, settings=dict(own_place, **chosen), how="itself"),
            *(WindowsStart(name, whole, settings={"PORT_TEST_ENDS": how}) for name, how in LOOKS_ENDED.items())]

    def folder(self, name):
        return self.base / name / "halo2 (new)"

    def make_folder(self, name):
        folder = self.folder(name)
        folder.mkdir(parents=True)
        (folder / "halo2-port.exe").write_bytes(self.program)
        shutil.copyfile(OUT / "windows" / "ask-test.dll", folder / "ask-test.dll")
        if name != "itself zipped":
            build = "test build 8" if name == "another build" else WINDOWS_BUILD
            (folder / "play.cmd").write_bytes(maker.windows_start(build).replace("\n", "\r\n").encode("ascii"))
        saves, own = self.base / name / "saves", {"another in the settings": "HALO2_PORT_DRIVE_D = " + first.windows_path(self.faulty),
                                                  "the processor by the settings": "HALO2_PORT_GRAPHICS = software"}
        if name in own:
            saves.mkdir()
            (saves / "settings.txt").write_text(own[name] + "\n")
        if name == "not written down":
            (saves / "data-folder.txt.part").mkdir(parents=True)

    def run(self, start):
        """One start, by a batch file of its own. Wait for Wine for up to 15 minutes, then stop it."""
        w, top, at = first.windows_path, self.base / (start.again or start.name), self.base / start.name
        command = w(top / "halo2 (new)" / ("halo2-port.exe" if start.how == "itself" else "play.cmd"))
        screen, status = w(at.with_name(start.name + ".screen")), w(at.with_name(start.name + ".status"))
        env = {k: v for k, v in first.test_settings.fresh(windows=True).items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        env.update({k: v for k, v in start.settings.items() if k.startswith("WINE")})        # (Wine's own are not a program's)
        env.update(WINEDEBUG="-all", PORT_TEST_ASKED=w(at.with_name(start.name + ".asked")), PORT_TEST_ANSWERS="|".join(start.answers))
        settings = dict({"HALO2_PORT_ROOT": w(top / "saves"), "LOCALAPPDATA": w(top / "local")}, **start.settings)
        lines = ["@echo off"] + ['set "%s=%s"' % pair for pair in settings.items()]
        if start.how == "drop":
            # the line the Explorer makes; Wine does not keep it in CMDCMDLINE, so it is given
            line = '""%s" %s"' % (command, '"%s"' % start.given if " " in start.given else start.given)
            env.update(PLAY_LINE=line, CMDCMDLINE="C:\\windows\\system32\\cmd.exe /c " + line)
            lines += ["setlocal enabledelayedexpansion", 'cmd /c !PLAY_LINE! < nul > "%s" 2>&1' % screen, '>"%s" echo !errorlevel!' % status]
        else:
            given = ' "%s"' % start.given.replace("%", "%%") if start.given else ""
            lines += ['%s"%s"%s < nul > "%s" 2>&1' % ("" if start.how == "itself" else "call ", command, given, screen),
                      '>"%s" echo %%errorlevel%%' % status]
        batch = at.with_name(start.name + ".bat")
        batch.write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))
        subprocess.run([self.wine, "cmd", "/c", w(batch)], cwd=str(self.base), env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)

    @staticmethod
    def text(path):
        return path.read_bytes().replace(b"\r", b"").decode("utf-8", "replace") if path.exists() else ""

    def what_it_left(self, start):
        top = self.base / (start.again or start.name)
        status, screen, asked = (self.text(self.base / (start.name + end)) for end in (".status", ".screen", ".asked"))
        return WindowsLeft(status.strip(), screen, asked, self.text(top / "halo2 (new)" / "output.txt"), top)

    def went(self, name, folder, screen=()):
        """the game ran with this folder, and the player saw these words"""
        left = self.left[name]
        return left.status == "0" and GIVEN_NONE not in left.screen and all(words in left.screen for words in screen) and \
            left.output.strip().replace("\\", "/") == "main ran [%s]" % first.windows_path(folder).replace("\\", "/")

    def remembers(self, folder, copy):
        """the saves' folder says which copy the next start takes"""
        return first.windows_path(copy) in self.text(folder / "data-folder.txt")


def check_start_file(player, check):
    """play.cmd: where each start finds the player's copy, and where the saves lie."""
    left, went, whole = player.left, player.went, player.whole

    def said(what, name, right, *more):
        check("play.cmd: " + what, right, left[name], *more)
    top = left["first"].top
    said("the first start, with an image", "first", went("first", top / "saves" / "d", ["small window asks for it"]) and
         first.listing(top / "saves" / "d") == first.taken(player.files) and left["first"].asked.count("MESSAGE|") == 1)
    said("the next start", "next", went("next", top / "saves" / "d") and not left["next"].asked)
    said("a folder behind it", "typed", went("typed", whole) and player.remembers(left["typed"].top / "saves", whole) and
         not left["typed"].asked)
    none = left["none"]
    said("no copy", "none", none.status == "1" and GIVEN_NONE in none.screen and not none.output and none.asked.count("MESSAGE|") == 1)
    said("a cut image, then a folder", "wrong", went("wrong", whole) and "it is cut short" in left["wrong"].asked)
    said("the setting", "setting", went("setting", whole) and not (left["setting"].top / "saves" / "data-folder.txt").exists())
    said("the maps folder beside it", "beside", went("beside", player.folder("beside")))
    said("a folder drives beside it", "drives", went("drives", player.folder("drives") / "drives" / "d") and
         not (left["drives"].top / "local").exists())
    there = os.listdir(player.folder("own place"))
    said("the user's own place", "own place", went("own place", left["own place"].top / "local" / "halo2-port" / "d") and
         set(there) == {"halo2-port.exe", "ask-test.dll", "play.cmd", "log.txt", "output.txt"}, there)
    saves = first.listing(left["update"].top / "local" / "halo2-port")
    said("a newer version finds the saves of the first one", "update", went("update", whole) and
         saves.get("u/a profile/name") == b"mine" and "z/x" not in saves, sorted(saves))
    said("an image dropped on it", "dropped", went("dropped", left["dropped"].top / "saves" / "d"))
    said("a name with the interpreter's signs", "dropped signs", went("dropped signs", player.signs))
    said("a folder behind it, and another one in the settings file", "another in the settings", went("another in the settings", whole))
    said("a copy whose place cannot be written down", "not written down",
         went("not written down", left["not written down"].top / "saves" / "d") and left["not written down"].asked.count("MESSAGE|") == 1)
    off, loader = "was broken off before its end", "has no Vulkan loader for 32-bit programs"
    said("an image that failed, then a folder", "one failed, another chosen", went("one failed, another chosen", whole) and
         off not in left["one failed, another chosen"].screen)
    said("a PC without the graphics cards' loader", "no card's loader", went("no card's loader", whole, [loader]))
    said("the same, where the settings file has the processor draw", "the processor by the settings",
         went("the processor by the settings", whole) and loader not in left["the processor by the settings"].screen)
    other = left["another build"]
    said("another build's program", "another build", other.status == "2" and "is not the one of this file's" in other.screen and
         not other.output and not (player.folder("another build") / "log.txt").exists())
    wrong, goes_on = "What is wrong with the folder of the game's files:", "The game starts all the same when you press Enter"
    said("a copy without fonts", "faulty", went("faulty", player.faulty, [wrong, "the fonts folder is missing", goes_on, "any key"]))
    said("a launcher, with nobody at the keyboard", "launcher", went("launcher", player.faulty, [wrong]) and
         goes_on not in left["launcher"].screen and "any key" not in left["launcher"].screen)


def check_chosen_settings(player, check):
    """What a start chooses for the player, and names for their settings file; the folder's own settings come before the
    program's."""
    for name, mine in (("chosen", {}), ("the player's", {"HALO2_PORT_GRAPHICS": "software", "HALO2_PORT_VULKAN_DEVICE": "mine"}),
                       ("itself chosen", {})):
        want = dict(CHOSEN, HALO2_PORT_WINDOW_STATE_FILE=first.windows_path(player.folder(name) / "window.txt"), **mine)
        want["HALO2_PORT_FILE_FIRST"] = {one for one in NAMED if one not in mine}
        got = dict(line.split("=", 1) for line in player.left[name].output.splitlines() if "=" in line)
        got["HALO2_PORT_FILE_FIRST"] = set(got.get("HALO2_PORT_FILE_FIRST", "").split())
        check("the settings of a start: " + name, got == want, sorted(got.items()), sorted(want.items()))


def check_program_itself(player, check):
    """The program started by itself, as a double click does."""
    left, went = player.left, player.went
    top, asked = left["itself first"].top, left["itself first"].asked
    check("the program: the first start, with an image", went("itself first", top / "local" / "halo2-port" / "d", ["small window asks for it"]) and
          asked.count("MESSAGE|") == 1, left["itself first"])
    check("the program: the next start", went("itself next", top / "local" / "halo2-port" / "d") and not left["itself next"].asked,
          left["itself next"])
    check("the program: a name with the interpreter's signs", went("itself signs", player.signs), left["itself signs"])
    nearby = left["itself nearby"]
    check("the program: a name that starts from the prompt's folder", went("itself nearby", player.whole) and
          player.remembers(nearby.top / "local" / "halo2-port", player.whole), nearby)
    none, zipped = left["itself none"], left["itself zipped"]
    check("the program: no copy", none.status == "1" and GIVEN_NONE in none.screen and not none.output, none)
    check("the program: opened inside a ZIP file", zipped.status == "1" and "as one opened inside a ZIP" in zipped.screen and
          not zipped.output and not (player.folder("itself zipped") / "log.txt").exists(), zipped)


def check_looks_ended(player, check):
    """Check the message when the copy check stops early. The first line of log.txt tells the next start
    whether to keep the log (port/runtime/launch_windows.c, log_take)."""
    off = "was broken off before its end"
    for name, by_itself, said, unsaid in (
            ("broken off", False, [off, "choose the same image"], ["ended with status"]),
            ("broken off by hand", False, [off], ["ended with status"]),
            ("taken", True, ["The game cannot run on this PC as it is now", "a place is taken"], [off, "still runs"]),
            ("blocked", True, ["Windows or a virus scanner did not let it run", "To ask for help"], [off]),
            ("whole, then a fault", True, ["The game stopped at a fault", "To ask for help"], [off])):
        got, log = player.left[name], player.text(player.folder(name) / "log.txt")
        check("play.cmd: a look that ended early: " + name, got.status == "1" and not got.output and all(x in got.screen for x in said) and
              not any(x in got.screen for x in unsaid) and log.startswith(
                  "port start: this start " + ("ended by itself while" if by_itself else "got as far as")), got, log)


def check_windows(check):
    exe, wine = first.build_windows(ROOT / "port", ['-DPORT_BUILD_NAME="%s"' % WINDOWS_BUILD])
    if exe is None:
        return "skipped (%s)" % wine
    player = WindowsPlayer(exe, wine)
    for part in (check_start_file, check_chosen_settings, check_program_itself, check_looks_ended):
        part(player, check)
    return "%d starts" % len(player.left)


# ---- the start file in each shell ----

SHELLS = ("dash", "bash", "ksh", "mksh", "busybox")
NAME = "a \"b\" $c `d` 100% \\e '\u0418'"                       # a folder's name that a careless script trips over
FIRST = "HALO2_PORT_FILE_FIRST"


def script(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    first.test_programs.write_program(path, "#!/bin/sh\n" + text)


class Start:
    """the folder with a script in the game's place, in one shell"""

    def __init__(self, shell):
        self.base = OUT / shell
        self.folder, self.copy, self.home = self.base / NAME, self.base / "my copy & more", self.base / "home"
        self.saves = self.home / ".local" / "share" / "halo2-port"
        (self.copy / "maps").mkdir(parents=True)
        self.home.mkdir()
        maker.write(self.folder, maker.linux_files(linux_program(), {}, COMMIT, "a command"), "linux", COMMIT.time)
        self.words = [shutil.which(shell)] + (["sh"] if shell == "busybox" else []) + [str(self.folder / "play.sh")]

    def game(self, last):
        script(self.folder / "halo2-port", "env | grep '^HALO2_PORT_' | sort > '%s'\necho to the player\necho \"line of $PORT_TEST_GAME\" >&2\n%s\n"
               % (self.base / "settings.txt", last))

    def env(self, **more):
        return dict({"HOME": str(self.home), "PATH": "/usr/bin:/bin", "PORT_TEST_GAME": "one"}, **more)

    def play(self, *words, errors=subprocess.PIPE, env=None, **more):
        (self.base / "settings.txt").unlink(missing_ok=True)
        p = subprocess.run(self.words + list(words), env=self.env(**more) if env is None else env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=errors, text=True, cwd="/", timeout=60)
        file = self.base / "settings.txt"
        self.settings = dict(row.split("=", 1) for row in file.read_text().splitlines()) if file.exists() else {}
        return p

    def log(self, name="log.txt", at=None):
        file = (at or self.folder) / name
        return file.read_text(errors="replace") if file.exists() else None


def check_shell(check, shell):
    """play.sh in one shell. The steps share one folder: each begins with what the one before it left."""
    s, said = Start(shell), "%s: " % shell
    for step in (check_first_starts, check_settings, check_log, check_second_game, check_beside):
        step(check, s, said)


def check_first_starts(check, s, said):
    s.game("exit 7")
    p = s.play(str(s.copy))
    check(said + "the lines go to who reads them and into the log beside play.sh, the status comes back",
          p.returncode == 7 and p.stdout == "to the player\n" and p.stderr == "line of one\n" and s.log() == "line of one\n" and
          (s.folder / "log.txt").is_symlink() and s.settings["HALO2_PORT_DRIVE_D"] == "ask:%s" % s.copy, p, s.log(), s.settings)
    check(said + "a copy the player names goes before a settings file", "HALO2_PORT_DRIVE_D" not in s.settings.get(FIRST, "").split(), s.settings)
    s.game("exit 0")
    p = s.play(PORT_TEST_GAME="two")
    check(said + "the next start, and the log before is kept", p.returncode == 0 and s.settings["HALO2_PORT_DRIVE_D"] == "ask" and
          s.log() == "line of two\n" and s.log("log-before.txt") == "line of one\n", p, s.log(), s.log("log-before.txt"))


def check_settings(check, s, said):
    """The player's settings file goes before what play.sh chose, for each setting it made; the program knows them by their
    names in one more setting."""
    chosen = set(s.settings) - {FIRST}
    check(said + "every setting it chooses is named for the settings file", set(s.settings.get(FIRST, "").split()) == chosen >= {
        "HALO2_PORT_DRIVE_D", "HALO2_PORT_WINDOW", "HALO2_PORT_GRAPHICS", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_WINDOW_SCALE"} and
          s.settings["HALO2_PORT_WINDOW_SCALE"] == "auto", s.settings)
    mine = {"HALO2_PORT_WINDOW_SCALE": "3", "HALO2_PORT_GRAPHICS": "software", "HALO2_PORT_LANGUAGE": "1", "HALO2_PORT_DRIVE_D": str(s.copy)}
    s.play(**mine)
    check(said + "the player's own settings are left alone and not named, the others are made", mine.items() <= s.settings.items() and
          set(s.settings.get(FIRST, "").split()) == set(s.settings) - set(mine) - {FIRST} and s.settings["HALO2_PORT_WINDOW"] == "1", s.settings)
    p = s.play(env={"HOME": str(s.home)})
    check(said + "it starts with an environment that has a home alone", p.returncode == 0 and s.settings["HALO2_PORT_WINDOW_SCALE"] == "auto", p)


def check_log(check, s, said):
    p = s.play(errors=subprocess.DEVNULL)
    check(said + "with nobody to read the lines the program keeps its own log, and nothing is put before it",
          p.returncode == 0 and "line of" in s.log() and s.log("log-before.txt") is not None, p, s.log())
    p = s.play(HALO2_PORT_LOG="0", PORT_TEST_GAME="none")
    check(said + "HALO2_PORT_LOG=0 leaves the lines where they go", p.stderr == "line of none\n" and "none" not in s.log(), p, s.log())
    if "\nin_file()\n" in (s.folder / "play.sh").read_text():        # (a play.sh that knows of the player's settings file)
        (s.saves / "settings.txt").write_text("HALO2_PORT_LOG = 0\n")
        p = s.play(PORT_TEST_GAME="none")
        check(said + "the same in the settings file", p.stderr == "line of none\n" and "none" not in s.log(), p, s.log())
    s.game("head -c 40000000 /dev/zero | tr '\\0' x >&2; echo its last line >&2; exit 5")
    with open(s.base / "read.txt", "wb") as reader:
        p = s.play(HALO2_PORT_LOG="1", errors=reader)
    read, kept = (s.base / "read.txt").stat().st_size, (s.folder / "log.txt").stat().st_size
    check(said + "a game that writes 40 MB: who reads its lines gets them all, the log ends at 32 MB or less, the status comes back",
          p.returncode == 5 and read > 40000000 and 8 << 20 <= kept <= 32 << 20, p.returncode, read, kept)
    (s.base / "read.txt").unlink()


def check_second_game(check, s, said):
    """A second game while the first one runs, and Ctrl+C."""
    shutil.rmtree(s.saves)
    s.play()
    script(s.folder / "halo2-port", "trap 'echo it ends in its own time >&2; sleep 0.3; echo its last line >&2; exit 130' INT\n"
           "echo line of $PORT_TEST_GAME >&2\n[ $PORT_TEST_GAME = second ] && exit 2\n: > '%s'\nwhile :; do sleep 0.1; done\n" % (s.base / "runs"))
    child, terminal = pty.fork()
    if child == 0:
        os.chdir("/")
        os.execve(s.words[0], s.words, s.env(PORT_TEST_GAME="first"))
    until = time.time() + 30
    while (not (s.base / "runs").exists() or "line of first" not in (s.log() or "")) and time.time() < until:
        time.sleep(0.05)
    second = s.play(PORT_TEST_GAME="second")
    check(said + "a second game has a log of its own and leaves the first one's", second.returncode == 2 and s.log() == "line of first\n" and
          s.log("log-second.txt", s.saves) == "line of second\n", second, s.log(), s.log("log-second.txt", s.saves))
    os.write(terminal, b"\x03")
    status, seen = read_terminal(child, terminal)
    check(said + "Ctrl+C in a terminal ends the game in its own time: its last lines are seen and in the log, its status comes back",
          status == 130 and b"its last line" in seen and s.log().endswith("its last line\n"), status, seen, s.log())


def check_beside(check, s, said):
    """The maps folder and a folder drives beside play.sh; a folder that cannot be written to."""
    s.game("exit 0")
    shutil.rmtree(s.saves)
    for name in ("log.txt", "log-before.txt"):
        (s.folder / name).unlink(missing_ok=True)
    for name in ("maps", "drives"):
        (s.folder / name).mkdir()
    p = s.play()
    check(said + "the maps folder beside play.sh, and the folder drives with its log", p.returncode == 0 and not s.saves.exists() and
          s.settings["HALO2_PORT_DRIVE_D"] == "ask:%s" % s.folder and s.settings["HALO2_PORT_ROOT"] == str(s.folder / "drives") and
          {"HALO2_PORT_DRIVE_D", "HALO2_PORT_ROOT"} <= set(s.settings.get(FIRST, "").split()) and
          s.log("log.txt", s.folder / "drives") == "line of one\n", p, s.settings)
    (s.folder / "log.txt").unlink()
    elsewhere = s.base / "drives elsewhere"
    s.folder.chmod(0o555)
    try:
        p = s.play(HALO2_PORT_ROOT=str(elsewhere))
        check(said + "from a folder that cannot be written to, with the drives elsewhere, it starts, and the log is with the drives",
              p.returncode == 0 and s.log("log.txt", elsewhere) == "line of one\n" and p.stderr == "line of one\n" and
              not (s.folder / "log.txt").exists(), p, s.log("log.txt", elsewhere))
    finally:
        s.folder.chmod(0o755)


def check_shells(check):
    shells = [shell for shell in SHELLS if shutil.which(shell)]
    with concurrent.futures.ThreadPoolExecutor(len(shells)) as pool:
        for done in [pool.submit(check_shell, check, shell) for shell in shells]:
            done.result()
    return ", ".join(shells)


# ---- made-up PCs ----

LIBRARY_FOLDER = "/usr/lib/i386-linux-gnu"
SMALL = """#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
static void *thread(void *p) { return p; }
int main(int c, char **v) { pthread_t t; (void)v; pthread_create(&t, 0, thread, 0); pthread_join(t, 0);
	puts(getenv("HALO2_PORT_DRIVE_D") ? "a start" : "a start with no folder"); return exp(c) < 0; }
"""


def package_names(*, debian, fedora, arch, opensuse):
    """Map each simulated system to the package named by its PC check."""
    return {"Debian": debian, "Ubuntu": debian, "Fedora": fedora, "Arch": arch, "openSUSE": opensuse}


C_PACKAGES = package_names(debian="libc6:i386", fedora="glibc.i686", arch="lib32-glibc", opensuse="glibc-32bit")
SDL_PACKAGES = package_names(debian="libsdl2-2.0-0:i386", fedora="libSDL2-2.0.so.0",
                             arch="lib32-sdl2-compat", opensuse="libSDL2-2_0-0-32bit")
PULSE_PACKAGES = package_names(debian="libpulse0:i386", fedora="pulseaudio-libs.i686",
                               arch="lib32-libpulse", opensuse="libpulse0-32bit")
VULKAN_PACKAGES = package_names(debian="libvulkan1:i386", fedora="vulkan-loader.i686",
                                arch="lib32-vulkan-icd-loader", opensuse="libvulkan1-32bit")
DECODER_PACKAGES = package_names(debian="libavcodec6", fedora="libavcodec-free.i686",
                                 arch="lib32-ffmpeg", opensuse="libavcodec62-32bit")
# Each case gives the files missing, the check's sentence and the packages it should suggest.
LACKING = {
    "nothing": ((), None, {}),
    "every 32-bit library": (("*",), "This system has no 32-bit programs' C library", C_PACKAGES),
    "the C library's mathematics": (("libm.so*", "libm-*"), "does not start without this library in its 32-bit form: libm.so.6", C_PACKAGES),
    "the window library": (("libSDL2*",), "The window library (SDL 2) is not here in its 32-bit form", SDL_PACKAGES),
    "the window library's own needs": (("libX11.so*",), "The 32-bit window library (SDL 2) is here, but not what it needs in turn: "
                                       "libX11.so.6", SDL_PACKAGES),
    "the graphics loader": (("libvulkan.so*",), "The graphics drivers' loader (Vulkan) is not here in its 32-bit form",
                            VULKAN_PACKAGES),
    "every graphics driver": (("libvulkan_*", "libGLX_nvidia*"), "No graphics card's driver is here in its 32-bit form", {}),
    "the desktop's sound library": (("libpulse.so*",), "The sound card's library (ALSA) is here in its 32-bit form; the desktop's",
                                    PULSE_PACKAGES),
    "both sound libraries": (("libpulse.so*", "libasound.so*"), "No sound library is here in its 32-bit form", PULSE_PACKAGES),
    "the music's decoder": (("libavcodec*",), "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form",
                            DECODER_PACKAGES),
}


class PC:
    """Simulate a PC missing the 32-bit libraries matched by lacks, using bubblewrap without a display or network.
    Replace OUT/name with a fresh setup that has its own loader cache and writable home (OWN).
    The game folder and supplied copy are read-only."""
    FOLDER, COPY, OWN = ("/%s/player/" % "home" + name for name in ("My games/Halo 2", "my copy", "own"))
    ANY = ["bwrap", "--unshare-all", "--die-with-parent"]

    def __init__(self, name, lacks, folder, system=None, copy=None, xbe=None):
        self.base, self.path = OUT / name, "/usr/bin:/bin"
        shutil.rmtree(self.base, ignore_errors=True)
        for place in ("own", "none", "libraries"):
            (self.base / place).mkdir(parents=True)
        self.words = self.system(lacks) + ["--bind", str(self.base / "own"), self.OWN, "--ro-bind", str(folder), self.FOLDER]
        # the copy as a player has it, the executable in it; all of it is only looked at, where it lies
        inside = {file.name: file for file in sorted(Path(copy).iterdir())} if copy else {}
        if xbe:
            inside["default.xbe"] = xbe
        for file, there in inside.items():
            self.words += ["--ro-bind", str(there), "%s/%s" % (self.COPY, file)]
        if not copy:
            self.words += ["--dir", self.COPY + "/maps"]
        if system:
            (self.base / "os-release").write_text(SYSTEMS[system])
            self.words += ["--ro-bind", str(self.base / "os-release"), os.path.realpath("/etc/os-release")]
        self.list_libraries()
        self.words += ["--ro-bind", str(self.base / "list"), "/etc/ld.so.cache", "--remount-ro", "/" + "home", "--chdir", "/"]

    def system(self, lacks):
        self.list_words = ["/sbin/ldconfig", "-X"]
        links = self.base / "libraries"
        for file in Path(LIBRARY_FOLDER).iterdir():
            if not any(file.match(pattern) for pattern in lacks):
                (links / file.name).symlink_to("/tmp/libraries/" + file.name)
        words = self.ANY + ["--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/run", "--tmpfs", "/tmp",
                            "--tmpfs", "/" + "home", "--ro-bind", LIBRARY_FOLDER, "/tmp/libraries", "--ro-bind", str(links), LIBRARY_FOLDER]
        for other in ("/usr/lib32", "/usr/libx32"):              # second folders of such libraries, which some systems have
            if os.path.isdir(other):
                words += ["--ro-bind", str(self.base / "none"), other]
        return words

    def list_libraries(self):
        """Makes this PC's own list of libraries, BASE/list, inside it. A sandbox that fails is told of with its own words."""
        p = subprocess.run(self.words + self.list_words + ["-C", self.OWN + "/list"], capture_output=True, text=True, errors="replace")
        if p.returncode:
            raise RuntimeError("the made-up PC in %s made no list of its libraries: status %d, and it said: %s" % (
                self.base.name, p.returncode, (p.stdout + p.stderr).strip()[-2000:] or "nothing"))
        os.replace(self.base / "own" / "list", self.base / "list")

    def command(self, *words, **env):
        env = dict({"HOME": self.OWN, "PATH": self.path}, **env)
        return self.words + ["/usr/bin/env", "-i"] + ["%s=%s" % row for row in env.items()] + list(words)

    def run(self, *words, **env):
        return subprocess.run(self.command(*words, **env), capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=150)


def small_program(name):
    """Build a 32-bit Linux program and return its bytes.
    It uses the C and math libraries and creates and joins a thread."""
    (OUT / (name + ".c")).write_text(SMALL)
    subprocess.run(["clang", "--target=i686-linux-gnu", "-O1", "-no-pie", "-pthread", "-o", str(OUT / name), str(OUT / (name + ".c")), "-lm"],
                   check=True)
    return (OUT / name).read_bytes()


def made(name, program):
    """a folder with this program"""
    maker.write(OUT / name, maker.linux_files(program, maker.settings_of([]), COMMIT, "a command"), "linux", COMMIT.time)
    return OUT / name


def one_pc(what, system, folder):
    lacks, sentence, packages = LACKING[what]
    pc = PC("%s, %s" % (system, what), lacks, folder, system)
    p = pc.run("sh", pc.FOLDER + "/check-pc.sh")
    text = " ".join(p.stdout.split())
    package = packages[system] if packages else ""
    good = not p.stderr and p.returncode in (0, 1) and p.stdout.startswith((pc.base / "own" / "pc-check.txt").read_text())
    others = [other for name, (_, other, _) in LACKING.items() if other and other != sentence and other in text]
    if sentence:
        # (what these three lack, other libraries need too, and the check says so of each)
        good = good and sentence in text and package in text and (not others or what in (
            "every 32-bit library", "the C library's mathematics", "the window library's own needs"))
    else:
        good = good and set(others) <= {LACKING["every graphics driver"][1]}
    return "%s without %s: %s" % (system, what, "its own sentence%s" % (" and package" if package else "") if sentence else "no sentence"), good, \
        p.returncode, p.stderr, p.stdout[-1200:]


def check_pc(check):
    if not shutil.which("bwrap"):
        return "skipped (no bubblewrap)"
    folder = made("halo2", small_program("small"))
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for job in [pool.submit(one_pc, what, system, folder) for system in SYSTEMS for what in LACKING]:
            check(*job.result())
    return "%d PCs" % (len(SYSTEMS) * len(LACKING))


# ---- a system of another family ----

FLATPAK = (Path("/var/lib/flatpak/runtime"), Path.home() / ".local" / "share" / "flatpak" / "runtime")
PLATFORMS = {"GNOME": "org.gnome.Platform", "KDE": "org.kde.Platform"}
# how each desktop starts an entry of its menu: GNOME's own program for it, and KDE's library for such files, called
# without a display (it has no program that does without one)
RULES = {"GNOME": ["gio", "launch"], "KDE": ["python3", PC.OWN + "/kde.py"]}
KDE_RULES = """\
# generated by port/link/player_folder_test.py: starts a menu's entry as KDE's desktop reads it (KIO::DesktopExecParser)
import ctypes, os, sys
P = ctypes.c_void_p
OBJECT_BYTES = 256
# Fields in the 64-bit Qt 5 QByteArray header.
LENGTH_OFFSET, DATA_OFFSET = 4, 16
QT_VERSION = 0x050f00  # 5.15.0
core, service, kio = (ctypes.CDLL(n, ctypes.RTLD_GLOBAL) for n in ("libQt5Core.so.5", "libKF5Service.so.5", "libKF5KIOCore.so.5"))
def call(library, name, *words):
    function = getattr(library, name)
    function.restype = None
    function(*words)
def room():
    return ctypes.create_string_buffer(OBJECT_BYTES)
def text(words):
    data, string = words.encode(), room()
    call(core, "_ZN7QString15fromUtf8_helperEPKci", string, data, len(data))
    return string
def words(string):
    data = room()
    call(core, "_ZN7QString13toUtf8_helperERKS_", data, string)
    at = P.from_buffer(data).value
    offset = ctypes.c_ssize_t.from_address(at + DATA_OFFSET).value
    length = ctypes.c_int.from_address(at + LENGTH_OFFSET).value
    return ctypes.string_at(at + offset, length).decode()
count, names, program, entry, none, parser, given, line = ctypes.c_int(1), (ctypes.c_char_p * 2)(b"desktop", None), *(room() for _ in range(6))
call(core, "_ZN16QCoreApplicationC1ERiPPci", program, ctypes.byref(count), names, QT_VERSION)
call(service, "_ZN8KServiceC1ERK7QString", entry, text(sys.argv[1]))
P.from_buffer(none).value = ctypes.addressof(ctypes.c_char.in_dll(core, "_ZN9QListData11shared_nullE"))
call(kio, "_ZN3KIO17DesktopExecParserC1ERK8KServiceRK5QListI4QUrlE", parser, entry, none)
call(kio, "_ZNK3KIO17DesktopExecParser18resultingArgumentsEv", given, parser)
call(core, "_ZN9QtPrivate16QStringList_joinEPK11QStringListPK5QChari", line, given, (ctypes.c_ushort * 1)(10), 1)
command = words(line).split("\\n")
if os.fork() == 0:
    os.chdir(os.path.expanduser("~"))
    os.execvp(command[0], command)
"""
# a desktop's session: the entry is started, and the game is sent an interrupt after so many seconds if still running
SESSION = """\
# generated by port/link/player_folder_test.py
import os, signal, subprocess, sys, time
def game():
    for place in os.listdir("/proc"):
        try:
            if place.isdigit() and os.readlink("/proc/%s/exe" % place).endswith("/halo2-port"):
                return int(place)
        except OSError:
            pass
seconds, words = float(sys.argv[1]), sys.argv[2:]
with open(os.path.expanduser("~/said.txt"), "wb") as said:
    started = subprocess.run(words, stdin=subprocess.DEVNULL, stdout=said, stderr=subprocess.DEVNULL).returncode
until, there = time.time() + 20, None
while time.time() < until and not there:
    there = game()
    time.sleep(0.05)
    if os.path.getsize(os.path.expanduser("~/said.txt")):
        break
until = time.time() + seconds
while game() and time.time() < until:
    time.sleep(0.2)
if game():
    os.kill(game(), signal.SIGINT)
until = time.time() + 30
while game() and time.time() < until:
    time.sleep(0.2)
print("started with status %d, %s" % (started, "it did not end" if game() else "it ended"))
"""


def other_system(desktop):
    """[the folders of a flatpak platform, its 32-bit part and that one's drivers], or None"""
    for base in FLATPAK:
        for platform in sorted(base.glob(PLATFORMS[desktop] + "/x86_64/*/active/files")):
            for part in sorted(base.glob("org.freedesktop.Platform.Compat.i386/x86_64/*/active/files"), reverse=True):
                drivers = base / "org.freedesktop.Platform.GL32.default" / "x86_64" / part.parts[-3] / "active" / "files"
                if (platform / "lib" / "i386-linux-gnu").is_symlink() and drivers.is_dir():
                    return [platform, part, drivers]
    return None


class OtherPC(PC):
    """a PC with Flatpak's system in the place of this PC's: another C library and no host system folders under /usr.
    A stand-in for zenity answers what the player is asked, once: default.xbe in COPY"""

    def __init__(self, desktop, name, folder, copy=None, xbe=None):
        self.desktop, self.parts = desktop, other_system(desktop)
        super().__init__(name, (), folder, None, copy, xbe)
        own = self.base / "own"
        self.path = self.OWN + "/bin:" + self.path
        script(own / "bin" / "zenity", '[ "$(grep -c -e "$1" ~/asked 2> /dev/null)" = 1 ] && exit 1\necho "$1" >> ~/asked\n'
               '[ "$1" = --file-selection ] && echo "%s/default.xbe"\nexit 0\n' % self.COPY)
        (own / "kde.py").write_text(KDE_RULES)
        (own / "session.py").write_text(SESSION)

    def system(self, lacks):
        platform, part, drivers = self.parts
        there = "/app/lib/i386-linux-gnu"
        words = self.ANY + ["--dev", "/dev", "--proc", "/proc", "--tmpfs", "/tmp", "--tmpfs", "/run", "--tmpfs", "/var", "--tmpfs", "/" + "home",
                            "--tmpfs", "/app", "--ro-bind", str(platform), "/usr", "--ro-bind", str(part), there, "--tmpfs", there + "/GL",
                            "--ro-bind", str(drivers), there + "/GL/default", "--dir", "/etc/vulkan",
                            "--ro-bind", str(drivers / "vulkan" / "icd.d"), "/etc/vulkan/icd.d"]
        for name, to in (("bin", "usr/bin"), ("sbin", "usr/bin"), ("lib", "usr/lib"), ("lib64", "usr/lib64"), ("etc/os-release", "/usr/lib/os-release")):
            words += ["--symlink", to, "/" + name]
        for file in sorted((platform / "etc").iterdir()):
            if file.name not in ("os-release", "vulkan", "ld.so.cache"):
                words += ["--symlink", "/usr/etc/" + file.name, "/etc/" + file.name]
        (self.base / "folders").write_text("%s\n%s/GL/default/lib\n" % (there, there))
        self.list_words = ["/usr/bin/ldconfig", "-X", "-f", "/tmp/folders"]
        return words + ["--ro-bind", str(self.base / "folders"), "/tmp/folders"]

    def click(self, seconds, **env):
        """the entry in the desktop's menu, started by the desktop's own rules"""
        # (the display is one that is not there: the start file looks for the names alone, and the stand-in opens nothing)
        return self.run("python3", self.OWN + "/session.py", str(seconds), *RULES[self.desktop],
                        self.OWN + "/.local/share/applications/halo2-port.desktop", DISPLAY=":none", XDG_CURRENT_DESKTOP=self.desktop, **env)

    def text(self, name):
        file = self.base / "own" / name
        return file.read_text(errors="replace") if file.exists() else ""


def check_other_one(check, desktop, folder, copy):
    said = "another system, %s: " % desktop
    pc = OtherPC(desktop, desktop, folder, copy)
    p = pc.run("sh", pc.FOLDER + "/check-pc.sh", DISPLAY=":none")
    text = " ".join(p.stdout.split())
    check(said + "the check passes all of it", p.returncode == 0 and "All passed." in text and "32-bit programs start here" in text and
          "The game's program starts here" in text and not pc.text("asked"), p)
    p = pc.run("sh", pc.FOLDER + "/play.sh", "--menu")
    entry = pc.text(".local/share/applications/halo2-port.desktop")
    good = p.returncode == 0 and "Exec=sh " in entry
    if desktop == "GNOME":
        kinds = pc.run("gio", "info", "-a", "standard::content-type,access::can-execute", pc.FOLDER + "/halo2-port").stdout
        check(said + "the program is of a kind that a double click starts", re.search(
            r"content-type: application/x-(pie-)?executable\n", kinds) and "can-execute: TRUE" in kinds, kinds)
        valid = pc.run("desktop-file-validate", pc.OWN + "/.local/share/applications/halo2-port.desktop")
        good = good and valid.returncode == 0 and not (valid.stdout + valid.stderr).strip()
    check(said + "the entry in the menu", good, p, entry)
    # (the stand-in's own part knows no home)
    p = pc.click(20, HALO2_PORT_ROOT=pc.OWN + "/saves")
    data = pc.text("saves/data-folder.txt")
    check(said + "a click on it: the copy is asked for, the game starts", "status 0, it ended" in p.stdout and
          pc.text("said.txt") == "main ran [%s]\n" % pc.COPY and data == pc.COPY + "\n" and pc.text("asked").count("--file-selection") == 1,
          p, pc.text("said.txt"), pc.text("asked"))
    (pc.base / "own" / "asked").unlink(missing_ok=True)
    p = pc.click(20, HALO2_PORT_ROOT=pc.OWN + "/saves")
    check(said + "the next click asks nothing", pc.text("said.txt") == "main ran [%s]\n" % pc.COPY and not pc.text("asked"), p, pc.text("said.txt"))


def check_other(check):
    desktops = [desktop for desktop in PLATFORMS if other_system(desktop)] if shutil.which("bwrap") else []
    if not desktops:
        return "skipped (no bubblewrap, or no flatpak platform with its 32-bit part)"
    folder = made(NAME, linux_program())
    # (the first start's program can need a newer C library than the maker allows)
    (folder / "halo2-port").write_bytes(first.build(ROOT / "port").read_bytes())
    PC.FOLDER = PC.FOLDER.replace("Halo 2", NAME)                # (the entry's reader has every sign to undo; later PCs keep this name)
    copy = first.make_folder(OUT / "copy", first.game_files())
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        for done in [pool.submit(check_other_one, check, desktop, folder, copy) for desktop in desktops]:
            done.result()
    return " and ".join(desktops)


# ---- the game itself ----

# what it is without: what it ends with (None: it plays on until it is ended), and the line it says on it
LACKS = {
    "nothing": (None, r"^graphics: Vulkan backend on"),
    "every 32-bit library": (127, r"This system has no 32-bit programs' C library"),
    "the C library's mathematics": (127, r"libm\.so\.6"),
    "the window library": (4, r"^port runtime: the game's window could not be opened.*libSDL2-2\.0\.so\.0"),
    "the window library's own needs": (4, r"^port runtime: the game's window could not be opened.*libX11\.so\.6"),
    "the graphics loader": (None, r"^graphics: Vulkan backend off"),
    "every graphics driver": (None, r"^graphics: Vulkan backend off"),
    # (silence where the card's library plays through the desktop's sound server, and its 32-bit part for that is not here)
    "the desktop's sound library": (None, r"^sound: auto output: (alsa|silence)"),
    "both sound libraries": (None, r"^sound: auto output: silence"),
    "the music's decoder": (None, r"music is silent"),
}
# where the window library is itself linked with a sound library (Debian, Ubuntu), a PC without that one has no window either
NO_SOUND_NO_WINDOW = (4, r"^port runtime: the game's window could not be opened.*lib(asound|pulse)\.so")
SOUND_LINKED = {"the desktop's sound library": "libpulse.so.0", "both sound libraries": "libasound.so.2"}
OTHERS = {"another system, " + desktop: desktop for desktop in PLATFORMS}
GAME_SECONDS = 45
FAULT = r"^.*(?:the game crashed|\(signal \d+\)|Segmentation fault|core dumped).*$"


def one_game(check, what, folder, data, xbe, seconds):
    status, line = LACKS.get(what, LACKS["nothing"])
    env, began = {"HALO2_PORT_WINDOW_DRIVER": "dummy", "LP_NUM_THREADS": "2"}, time.time()
    if what in OTHERS:
        # the copy is asked for, and the program keeps its log itself
        pc = OtherPC(OTHERS[what], what, folder, data, xbe)
        pc.run("sh", pc.FOLDER + "/play.sh", "--menu")
        p = pc.click(seconds, **env)
        ended, good = p.stdout.strip(), "status 0, it ended" in p.stdout and pc.text("asked").count("--file-selection") == 1
        text = pc.text(".local/share/halo2-port/log.txt")
    else:
        if SOUND_LINKED.get(what) in maker.linux_needs(Path(LIBRARY_FOLDER, "libSDL2-2.0.so.0").read_bytes())[0]:
            status, line = NO_SOUND_NO_WINDOW
        pc = PC(what, LACKING[what][0], folder, None, data, xbe)
        with open(pc.base / "said.txt", "wb") as said:
            game = subprocess.Popen(pc.command("timeout", "-s", "INT", str(seconds), "sh", pc.FOLDER + "/play.sh", pc.COPY, **env),
                                    stdin=subprocess.DEVNULL, stdout=said, stderr=subprocess.STDOUT)
            try:
                ended = game.wait(seconds + 60)
            except subprocess.TimeoutExpired:
                game.send_signal(signal.SIGKILL)
                ended = "none: it did not end at the interrupt"
        text = (pc.base / "said.txt").read_text(errors="replace")
        # A game expected to keep playing runs until timeout interrupts it and returns 124.
        good = ended == (124 if status is None else status)
    fault = re.search(FAULT, text, re.M)
    frames = re.findall(r"^port window: (\d+) frames shown", text, re.M)
    name = "the game, %s%s: %s (%.0f s, %s)" % ("" if what in OTHERS else "without ", what, "it plays on" if status is None else
                                                  "it ends with status %d" % status, time.time() - began, "%s frames" % frames[-1] if frames else "no count of frames")
    print("     " + name, flush=True)
    check(name, good and not fault and re.search(line, text, re.M), ended, fault.group(0) if fault else "no fault", text[-3000:])
    shutil.rmtree(pc.base / "own", ignore_errors=True)           # its cache and its saves: hundreds of megabytes


def check_game(check, program, data, xbe, only, seconds):
    # Each process gets its own game folder. Parallel runs need disjoint --only lists because PCs share case names.
    folder = made("folder-%d" % os.getpid(), Path(program).read_bytes())
    names = only or list(LACKS) + [name for name, desktop in OTHERS.items() if other_system(desktop)]
    for what in names:
        one_game(check, what, folder, data, xbe, seconds)
    shutil.rmtree(folder)
    maker.archive_name(folder, "linux").unlink()
    return "%d runs" % len(names)


PARTS = {"linux": check_linux, "windows": check_windows, "shells": check_shells, "pc": check_pc, "other": check_other}


def main():
    global OUT
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("parts", nargs="*", metavar="PART", help="folders, linux, windows, shells, pc, other or game (default: all but game)")
    ap.add_argument("--no-wine", action="store_true", help="leave the part windows out, unless it is named")
    ap.add_argument("--keep", action="store_true", help="leave the made-up files there")
    ap.add_argument("--program", metavar="FILE", help="for game: the game's program, as port/link.py made it")
    ap.add_argument("--data", metavar="COPY", help="for game: the folder that holds the game's maps folder")
    ap.add_argument("--xbe", metavar="FILE", help="for game: your copy of the executable, which is only read")
    ap.add_argument("--only", metavar="NAME,NAME", help="for game: these of " + "; ".join(list(LACKS) + list(OTHERS)))
    ap.add_argument("--seconds", type=int, default=GAME_SECONDS, help="for game: how long one that plays on is left to (default %(default)s)")
    args = ap.parse_args()
    parts = args.parts or ["folders"] + [part for part in PARTS if part != "windows" or not args.no_wine]
    # (a name of these has a comma in it)
    only = [name for name in list(LACKS) + list(OTHERS) if args.only and re.search("(^|,)%s(,|$)" % re.escape(name), args.only)]
    if set(parts) - set(PARTS) - {"folders", "game"} or args.only and len(",".join(only)) != len(args.only) or \
            "game" in parts and not (args.program and args.data):
        ap.error("the parts are folders, %s and game; game goes with --program and --data, and --only with its names" % ", ".join(PARTS))
    # a script that starts this in the background hands on the interrupt signal as ignored, and Ctrl+C would end no game
    signal.signal(signal.SIGINT, signal.default_int_handler)
    first.test_settings.own(OUT.parent / "player-folder-root", rootless=("halo2-port.exe", "halo2-port", "play.cmd"))
    base, wrong = OUT, 0
    for part in parts:
        OUT = first.OUT = base / part
        if part != "game":
            shutil.rmtree(OUT, ignore_errors=True)
        (OUT / "cases").mkdir(parents=True, exist_ok=True)
        (OUT / "host.c").write_text(first.HOST)
        check, began = first.Checks(), time.time()
        if part == "folders":
            for one in (check_folders, check_machine, check_command, check_needs, check_starts):
                one(check)
            more = None
        elif part == "game":
            more = check_game(check, args.program, args.data, args.xbe, only, args.seconds)
        else:
            more = PARTS[part](check)
        if part != "game" and not args.keep and not check.wrong:
            shutil.rmtree(OUT, ignore_errors=True)
        wrong += len(check.wrong)
        print("%s player folder, %s: %d checks, %d failed%s (%.0f s)" % (
            "FAIL" if check.wrong else "ok  ", part, check.count, len(check.wrong), "; " + more if more else "", time.time() - began), flush=True)
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
