#!/usr/bin/env python3
"""port/link/player_folder_test.py: checks of the folder a player gets (player_folder.py).

Nothing is built through port/link.py here: a small program of the first start's test (first_start_test.py), which has
the program's own part that finds the copy of the game, lies in the game's place, and every disc image and game file is
made up. No window opens. The checks:

- the folders: which files each has, their dates, their line ends and their marks; the same in the one file to hand on;
  the same bytes when it is made twice; the licence whole, the commit named; a program that is none is refused;
- the machine's names: the source's folder, the home folder, any user's folder, the user's name and the computer's, put
  into each file of both folders in both encodings, are found, and a word that only looks like one is not; the command
  itself, given programs with such a name in them, makes no folder and says which file has what;
- what the Linux program needs: one that is linked with more than the C library, or with a newer one than the oldest
  system has, is refused; and with no 32-bit library at all on a PC, and with the C library alone, the folder's own
  check names every package, for Debian, Ubuntu, Fedora and Arch;
- the start files' changes: made once, taken as they are where they are made already, and a changed start file refused
  with the lines that are not found;
- a Linux player: play.sh with a desktop's windows stood in for: the first start with an image, the next one, a folder
  and an image named behind it, one near it, the maps folder beside it, a folder "drives" beside it, no answer, and a
  program that does not start;
- a Windows player, under Wine where there is one: play.cmd the same way, a name dropped on it, one with the
  interpreter's own signs in it, a newer version beside the first one with its saves, and what it says when no copy
  is given.

    python3 port/link/player_folder_test.py                # all, about a minute
    python3 port/link/player_folder_test.py --no-wine      # Linux alone

Products go under build/port/player-folder-test/. Exit status 0 when every check passes, 1 when one fails, 2 when a
program does not build.
"""
import argparse
import concurrent.futures
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import sys
import tarfile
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
OUT = first.OUT = ROOT / "build" / "port" / "player-folder-test"
COMMIT = types.SimpleNamespace(name="0123456789" * 4, time=1800000000, changes=[])
WINDOWS_FILES = {"halo2-port.exe", "play.cmd", "check-pc.exe", "by-hand.txt", "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt",
                 "recomplauncher.json"}
LINUX_FILES = {"halo2-port", "play.sh", "check-pc.sh", "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt"}
GIVEN_NONE = "The game needs your copy of its files, so it did not start."


def refused(call, *words):
    """whether a call is refused, with these words"""
    try:
        call()
    except maker.Refused as e:
        return all(word in str(e) for word in words)
    return False


def windows_program(stamp, more=b""):
    """the head of a Windows program with the linker's time in it"""
    return b"MZ".ljust(0x3c, b"\0") + struct.pack("<I", 0x80) + bytes(0x40) + b"PE\0\0" + struct.pack("<HHI", 0x14c, 3, stamp) + \
        bytes(200) + more


def linux_program(turn=1, libraries=("libc.so.6", "libm.so.6"), version=34, code=b"code"):
    """a Linux program with a build number, 20 bytes, and the sum of a debugger's file, each another one each time; what
    it is linked with, and the C library's version it asks for"""
    names = b"\0.names\0.note.gnu.build-id\0.gnu_debuglink\0"
    needs = b"\0" + b"".join(x.encode() + b"\0" for x in libraries) + b"GLIBC_2.4\0GLIBC_2.%d\0" % version
    parts = [(0, b""), (1, names), (8, struct.pack("<3I", 4, 20, 3) + b"GNU\0" + bytes([turn] * 20)),
             (27, b"a.debug\0" + struct.pack("<I", turn)), (0, code), (0, needs),
             (0, b"".join(struct.pack("<II", 1, needs.index(x.encode() + b"\0")) for x in libraries) + bytes(8))]
    head = bytearray(b"\x7fELF\x01\x01\x01".ljust(52, b"\0"))
    body, table = b"", b""
    for i, (name, data) in enumerate(parts):
        table += struct.pack("<10I", name, 6 if i == 6 else 1, 0, 0, 52 + len(body), len(data), 5 if i == 6 else 0, 0, 4, 0)
        body += data
    struct.pack_into("<H", head, 18, 3)
    struct.pack_into("<I", head, 0x20, 52 + len(body))
    struct.pack_into("<3H", head, 0x2e, 40, len(parts), 1)
    return bytes(head) + body + table


def check_folders(check):
    base = OUT / "folders"
    made = {}
    for turn in (1, 2):
        # another time of the linker's, another folder of the machine's
        files = {"windows": maker.windows_files(windows_program(turn), windows_program(turn + 5), b"list\r\n", {}, COMMIT, "a command"),
                 "linux": maker.linux_files(linux_program(turn), {}, COMMIT, "a command")}
        for system in files:
            folder = base / str(turn) / ("halo2 " + system)
            archive = maker.write(folder, files[system], system, COMMIT.time)
            made.setdefault(system, []).append((folder, archive.read_bytes(), first.listing(folder)))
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
    texts = [n for n in WINDOWS_FILES if not n.endswith((".exe", ".json"))]
    windows = made["windows"][0]
    check("windows: line ends", all(windows[2][n].count(b"\n") == windows[2][n].count(b"\r\n") > 0 for n in texts))
    # the launcher starts the start file with the copy's folder and the saves' given, and nobody at a keyboard
    launcher = json.loads(windows[2]["recomplauncher.json"])["start"]
    start = windows[2]["play.cmd"].decode("ascii").split("\r\n")
    pauses = [line for line in start if "pause" in line.split() and not line.startswith("rem")]
    check("windows: what the launcher starts", launcher["program"] == ["play.cmd"] and set(launcher["env"]) == {
        "HALO2_PORT_DRIVE_D", "HALO2_PORT_ROOT"} and "if defined HALO2_PORT_DRIVE_D goto known" in start and
          all(line.startswith("if not defined RECOMPLAUNCHER ") for line in pauses) and pauses, launcher, pauses)
    with zipfile.ZipFile(maker.archive_name(windows[0], "windows")) as z:
        check("windows: the ZIP file", z.testzip() is None and {n: z.read(n) for n in z.namelist()} ==
              {"halo2 windows/" + n: data for n, data in windows[2].items()}, z.namelist())
    linux = made["linux"][0]
    number = linux[2]["halo2-port"].split(b"GNU\0")[1][:20]
    check("linux: the program's build number is its own", len(set(number)) > 5 and linux[2]["halo2-port"].count(b"code") == 1 and
          number == maker.hashlib.sha256(linux[2]["halo2-port"].replace(number, bytes(20))).digest()[:20], number)
    with tarfile.open(maker.archive_name(linux[0], "linux")) as t:
        members = {m.name: m for m in t}
        check("linux: the file to hand on", {n: t.extractfile(m).read() for n, m in members.items() if m.isfile()} ==
              {"halo2 linux/" + n: data for n, data in linux[2].items()} and members["halo2 linux/play.sh"].mode == 0o755 and
              members["halo2 linux/LICENSE.txt"].mode == 0o644 and all(m.uid == 0 and not m.uname for m in members.values()),
              sorted(members))
    changed = maker.built_from(types.SimpleNamespace(**dict(vars(COMMIT), changes=["port/a.c", "src/b.cpp"])), "x", [])
    check("what makes a build another one", [bool(maker.NOT_BUILT.search(n)) for n in (
        "port/link/README.md", "port/link/x_test.py", "port/link/x_test.cpp", "port/library/test.py", "port/a/__pycache__/b.pyc", "port/link/x.c",
        "port/test_settings.py", "src/unknown_1.cpp")] == [True] * 5 + [False] * 3)
    check("a tree with changes", "in no commit" in changed and "    port/a.c\n    src/b.cpp\n" in changed, changed)
    check("no program for Linux", refused(lambda: maker.linux_files(b"MZ" + bytes(99), {}, COMMIT, ""), "no 32-bit program"))
    check("no program for Windows", refused(lambda: maker.stamped(linux_program(), 1), "is none"))
    check("a file in the folder's place", refused(lambda: maker.write(base / "1" / "halo2 linux.tar.gz", {}, "linux", 1), "not a folder"))
    check("settings", maker.settings_of(["HALO2_PORT_WINDOW_SCALE=2", "HALO2_PORT_A=50% (b)=c"]) ==
          {"HALO2_PORT_WINDOW_SCALE": "2", "HALO2_PORT_A": "50% (b)=c"} and
          all(refused(lambda word=word: maker.settings_of([word]), "--set takes") for word in
              ("PATH=x", "HALO2_PORT_A", "HALO2_PORT_A=", "HALO2_PORT_A=\"b", "HALO2_PORT_A=$(x)", "HALO2_PORT_A='b", "HALO2_PORT_A=a\nb")))


def check_machine(check):
    """no name of this machine in a folder"""
    places, names = maker.machine_names()
    check("the machine: its places and names", str(ROOT) in places.values() and str(Path.home()) in places.values() and
          set(names) >= {"the home folder's name"}, sorted(places), sorted(names))
    files = {"windows": maker.windows_files(windows_program(1), windows_program(2), b"list\r\n", {}, COMMIT, "a command"),
             "linux": maker.linux_files(linux_program(), {}, COMMIT, "a command")}
    for system in files:
        check("the machine: none of its names in the %s folder" % system, maker.machine_in(files[system], places, names) == [],
              maker.machine_in(files[system], places, names))
    # names that are nobody's, so that the test says the same on every machine
    # folders of people, put together here so that no line of this file looks like one
    home, user, windows = "/".join(("", "home", "")), "/".join(("", "Users", "")), "\\".join(("C:", "Users", ""))
    places = {"the home folder": home + "zyx quux", "the source's folder": "/srv/zyx-tree/port"}
    names = {"the user's name": "Zyxquux", "the computer's name": "port"}
    known = {"port"}.__contains__
    planted = [("the home folder", home + "zyx quux/a"), ("the home folder", home.upper() + "Zyx Quux"), ("the source's folder", "x/srv/zyx-tree/port/link/a.c"),
               ("the user's name", "by zyxquux."), ("the user's name", "ZYXQUUX"), ("the user's name", "D:\\zyxquux\\a"),
               ("the computer's name", "\\\\port\\share"), ("the computer's name", "/net/port/a"), ("a user's folder", home + "other/.local"),
               ("a user's folder", windows + "other"), ("a user's folder", user + "other/x")]
    for system in files:
        missed = [(name, kind, what) for name in files[system] for kind in ("utf-8", "utf-16-le") for what, words in planted if
                  (name, what) not in maker.machine_in({name: (files[system][name][0] + words.encode(kind) + b"\0\0",)}, places, names, known)]
        check("the machine: each name in each %s file, in both encodings (%d cases)" % (system, 2 * len(planted) * len(files[system])),
              not missed, missed[:5])
    plain = b"zyxquuxes azyxquux zyxquux2 _zyxquux the port link: port/link /srv/zyx-tree/ports /home/ C:\\Users\\ %LOCALAPPDATA%"
    got = maker.machine_in({"a": (plain,), "b": (plain.decode().encode("utf-16-le"),)}, places, names, known)
    check("the machine: words that only look like its names", got == [], got)
    check("the machine: a file's own name", maker.machine_in({"zyxquux.txt": (b"",)}, places, names, known) == [("zyxquux.txt", "the user's name")])
    check("the machine: a word of the source", maker.in_the_source("runtime") and not maker.in_the_source("nobodys" + "word"))
    # the command itself, with programs that lie there already
    tag = "player-folder-test/built"
    built = ROOT / "build" / "port" / tag
    built.mkdir(parents=True, exist_ok=True)
    for case, code, name, status, words in (
            ("clean", b"code", "clean", 0, "is ready"), ("the home folder", str(Path.home()).encode() + b"/x.c", "home", 1, "halo2-port has the home folder in it"),
            ("the user's name", b"\0" + Path.home().name.encode("utf-16-le") + b"\0\0", "user", 1, "halo2-port has the home folder's name in it"),
            ("a folder called after the user", b"code", "for " + Path.home().name, 1, "has the home folder's name in it")):
        (built / "image-run.elf").write_bytes(linux_program(code=code))
        folder = OUT / "command" / name
        q = subprocess.run([sys.executable, "-B", str(ROOT / "port" / "link" / "player_folder.py"), "--built", tag, "--linux", str(folder)],
                           cwd=str(ROOT), capture_output=True, text=True)
        there = folder.exists(), maker.archive_name(folder, "linux").exists()
        check("the command: %s" % case, q.returncode == status and words in q.stdout + q.stderr and there == (not status,) * 2, q, there)


SYSTEMS = {
    "Debian": 'ID=debian\nVERSION_ID="13"\nVERSION_CODENAME=trixie\nPRETTY_NAME="Debian GNU/Linux 13 (trixie)"\n',
    "Ubuntu": 'ID=ubuntu\nID_LIKE=debian\nVERSION_ID="24.04"\nUBUNTU_CODENAME=noble\nPRETTY_NAME="Ubuntu 24.04 LTS"\n',
    "Fedora": 'ID=fedora\nVERSION_ID=43\nPRETTY_NAME="Fedora Linux 43 (Workstation Edition)"\n',
    "Arch": 'ID=arch\nPRETTY_NAME="Arch Linux"\n'}
APT = "    sudo dpkg --add-architecture i386\n    sudo apt update\n    sudo apt install "
# (the C library's packages, then the others', of a PC with an AMD card)
PACKAGES = {
    "Debian": (APT, "libc6:i386", "libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386 libavcodec61:i386"),
    "Ubuntu": (APT, "libc6:i386", "libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386 libavcodec60:i386"),
    "Fedora": ("    sudo dnf install ", "glibc.i686", "libSDL2-2.0.so.0 vulkan-loader.i686 mesa-vulkan-drivers.i686 pulseaudio-libs.i686 libavcodec-free.i686"),
    "Arch": ("    sudo pacman -Syu ", "lib32-glibc", "lib32-sdl2 lib32-vulkan-icd-loader lib32-vulkan-radeon lib32-libpulse")}


def check_needs(check):
    """what the Linux program needs, and what the folder's own check says on a PC that lacks it"""
    check("needs: read", maker.linux_needs(linux_program()) == ({"libc.so.6", "libm.so.6"}, 34), maker.linux_needs(linux_program()))
    for what, program, words in (
            ("another library", linux_program(libraries=("libc.so.6", "libSDL2-2.0.so.0")), "linked with libSDL2-2.0.so.0"),
            ("a newer C library", linux_program(version=38), "version 2.38 of it")):
        check("needs: %s is refused" % what, refused(lambda program=program: maker.linux_files(program, {}, COMMIT, ""), words))
    base = OUT / "needs"
    files = maker.linux_files(linux_program(), {}, COMMIT, "a command")
    for system, release in SYSTEMS.items():
        for bare in (True, False):
            pc = base / ("%s %s" % (system, "bare" if bare else "C library"))
            root, folder = pc / "root", pc / "halo2"
            card = root / "sys" / "bus" / "pci" / "devices" / "0"
            for path in (root / "etc", root / "lib", root / "usr" / "lib32", card, folder, pc / "home", pc / "bin"):
                path.mkdir(parents=True)
            (root / "etc" / "os-release").write_text(release)
            (card / "class").write_text("0x030000\n")
            (card / "vendor").write_text("0x1002\n")
            if not bare:
                # what the C library's package brings: the loader, which starts here, and the mathematical part
                (root / "lib" / "ld-linux.so.2").write_text("#!/bin/sh\nexit 0\n")
                (root / "lib" / "ld-linux.so.2").chmod(0o755)
                (root / "usr" / "lib32" / "libm.so.6").write_bytes(b"\x7fELF\x01\x01\x01" + bytes(11) + b"\x03" + bytes(45))  # (3: this processor's 32-bit kind)
            for name, (data, program) in files.items():
                (folder / name).write_bytes(data)
                (folder / name).chmod(0o755 if program else 0o644)
            for name in ("ldconfig", "apt-cache"):               # this PC's own lists say nothing of that one
                (pc / "bin" / name).write_text("#!/bin/sh\n")
                (pc / "bin" / name).chmod(0o755)
            q = subprocess.run(["sh", str(folder / "check-pc.sh")], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60, env={
                "PATH": "%s:/usr/bin:/bin" % (pc / "bin"), "HOME": str(pc / "home"), "PORT_PC_CHECK_ROOT": str(root)})
            install, own, others = PACKAGES[system]
            want = install + (own + " " if bare else "") + others + "\n"
            check("needs: %s with %s: every package is named" % (system, "no 32-bit library at all" if bare else "the 32-bit C library alone"),
                  q.returncode == 1 and want in q.stdout and ("so the game's program does not start" in " ".join(q.stdout.split())) == bare and
                  (folder / "pc-check.txt").read_text() in q.stdout and str(pc) not in (folder / "pc-check.txt").read_text(), q.stdout[-1500:], q.stderr)


def check_changes(check):
    changes = [(("b", "c"), "B\nC"), (("e", "e"), None)]
    check("changes: made", maker.changed("a\nb\nx\nc\nd\ne", changes, "f") == "a\nB\nC\nd")
    check("changes: made already", maker.changed("a\nB\nC\nd", changes, "f") == "a\nB\nC\nd")
    for name, text in (("gone", "a\nd"), ("twice", "b\nc\nb\nc"), ("no end", "a\nb\nd")):
        check("changes: " + name, refused(lambda text=text: maker.changed(text, changes, "The file"), "The file has changed", '"b"', '"c"'))
    demo = maker.demo_module()
    windows, linux = maker.windows_start(demo, {}), maker.linux_start({})
    check("changes: play.cmd", maker.changed(windows, maker.WINDOWS_CHANGES, "f").count(":nocopy") == 1 and "@" not in
          windows.replace("@echo off", "") and windows.isascii() and not any(x in windows for x in (":nodata", ":nomaps", ":itself")))
    goes = {x.split("goto ")[1].split()[0].lower() for x in windows.split("\n") if "goto " in x and not x.startswith(("rem", "echo"))}
    marks = {x[1:].lower() for x in windows.split("\n") if x.startswith(":")}
    check("changes: play.cmd's marks", goes <= marks and marks <= goes | {"typed", "drives", "drew", "done", "play", "help", "ask", "known",
                                                                        "named", "start"}, goes ^ marks)
    check("changes: play.sh", maker.changed(linux, maker.LINUX_CHANGES, "f") == linux and "$data" not in linux)
    asked = {"HALO2_PORT_VULKAN_DEVICE": "50% Card (2)"}
    text = maker.linux_start(asked)
    part = "choose()" + text.split("\nchoose()")[1].split("\n}\n")[0] + "\n}\n"
    part += text.split("# the settings this folder was made with\n")[1].split("\n\n")[0]
    got = [subprocess.run(["sh", "-c", part + "\nenv"], env=dict(more, PATH="/usr/bin:/bin"), capture_output=True, text=True).stdout
           for more in ({}, {"HALO2_PORT_VULKAN_DEVICE": "mine"})]
    check("changes: a setting", "\nHALO2_PORT_VULKAN_DEVICE=50% Card (2)\n" in "\n" + got[0] and
          "\nHALO2_PORT_FILE_FIRST=HALO2_PORT_VULKAN_DEVICE\n" in "\n" + got[0] and
          "\nHALO2_PORT_VULKAN_DEVICE=mine\n" in "\n" + got[1] and "FILE_FIRST" not in got[1] and
          'if not defined HALO2_PORT_VULKAN_DEVICE set "HALO2_PORT_VULKAN_DEVICE=50%% Card (2)"\n' in
          maker.windows_start(demo, asked), part, got)


# ---- a Linux player ----

class Player(first.Place):
    """a folder with the start file, the small program in the game's place and a desktop"""

    def __init__(self, name, image):
        super().__init__(name, image)
        self.folder = self.base / "the game"
        self.folder.mkdir()
        shutil.copyfile(image, self.folder / "halo2-port")  # its mark lost, as some ways of unpacking do
        (self.folder / "play.sh").write_text(maker.linux_start({}))
        (self.folder / "check-pc.sh").write_text('printf "the check [%s] [%s]\\n" "$HALO2_PORT_DRIVE_D" "$*"\n')

    def play(self, *words, setting=None, cwd=None, **more):
        q = subprocess.run(["sh", str(self.folder / "play.sh")] + list(map(str, words)), env=self.environment(setting, more),
                           stdin=subprocess.DEVNULL, capture_output=True, timeout=120, cwd=str(cwd or self.base))
        return q.returncode, q.stdout.decode(), q.stderr.decode()


def check_linux(check, image):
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
    p = Player("linux broken", image)
    (p.folder / "halo2-port").write_text("#!/no/such/program\n")
    got = p.play()
    check("play.sh: a program that does not start", got[0] in (126, 127) and got[1] == "the check [] [%s]\n" % (p.folder / "halo2-port"), got)
    got = p.play(setting=whole)
    check("play.sh: the same with the setting", got[1] == "the check [%s] [%s]\n" % (whole, p.folder / "halo2-port"), got)


# ---- a Windows player ----

def check_windows(check):
    exe, wine = first.build_windows(first.load_link(), ROOT / "port")
    if exe is None:
        return "skipped (%s)" % wine
    files, w = first.game_files(), first.windows_path
    base = OUT / "cases" / "windows"
    whole = first.make_folder(base / "my game (1)", files)
    signs = first.make_folder(base / "a&b,c;d=e^f%g", files)
    iso, cut = base / "my disc.iso", base / "cut.iso"
    first.make_image(iso, files)
    first.make_image(cut, files)
    os.truncate(cut, 60 * first.SECTOR)
    start = maker.windows_start(maker.demo_module(), maker.WINDOWS_SETTINGS).replace("\n", "\r\n").encode("ascii")
    # name; the folder's case ("same": that case's folder and saves again); what is behind the start file; the player's
    # answers; the settings; how it is started
    cases = [("first", None, None, [w(iso)], {}, "call"), ("next", "first", None, [], {}, "call"),
             ("typed", None, w(whole), [], {}, "call"), ("none", None, None, [], {}, "call"),
             ("wrong", None, w(cut), [w(whole / "default.xbe")], {}, "call"),
             ("setting", None, None, [], {"HALO2_PORT_DRIVE_D": w(whole)}, "call"),
             ("beside", None, None, [], {}, "call"), ("drives", None, w(iso), [], {"HALO2_PORT_ROOT": ""}, "call"),
             ("own place", None, w(iso), [], {"HALO2_PORT_ROOT": ""}, "call"),
             ("update", None, w(whole), [], {"HALO2_PORT_ROOT": ""}, "call"),
             ("dropped", None, w(iso), [], {}, "drop"), ("dropped signs", None, w(signs), [], {}, "drop")]
    for name, same, _, _, _, _ in cases:
        folder = base / (same or name) / "halo2 (new)"
        if not same:
            folder.mkdir(parents=True)
            shutil.copyfile(exe, folder / "halo2-port.exe")
            shutil.copyfile(OUT / "windows" / "ask-test.dll", folder / "ask-test.dll")
            (folder / "play.cmd").write_bytes(start)
    first.make_folder(base / "beside" / "halo2 (new)", files)
    (base / "drives" / "halo2 (new)" / "drives").mkdir()
    first.make_folder(base / "update" / "halo2 (old)", {"play.cmd": b"", "drives/u/a profile/name": b"mine", "drives/z/x": b"cache"})

    def run(case):
        name, same, given, answers, more, how = case
        top = base / (same or name)
        command = w(top / "halo2 (new)" / "play.cmd")
        env = {k: v for k, v in first.test_settings.fresh(windows=True).items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        env.update(WINEDEBUG="-all", PORT_TEST_ASKED=w(base / (name + ".asked")), PORT_TEST_ANSWERS="|".join(answers))
        settings = dict({"HALO2_PORT_ROOT": w(top / "saves"), "LOCALAPPDATA": w(top / "local")}, **more)
        lines = ["@echo off"] + ['set "%s=%s"' % pair for pair in settings.items()]
        if how == "drop":
            # the line the Explorer makes; Wine does not keep it in CMDCMDLINE, so it is given
            line = '""%s" %s"' % (command, '"%s"' % given if " " in given else given)
            env.update(PLAY_LINE=line, CMDCMDLINE="C:\\windows\\system32\\cmd.exe /c " + line)
            lines += ["setlocal enabledelayedexpansion", 'cmd /c !PLAY_LINE! < nul > "%s" 2>&1' % w(base / (name + ".screen")),
                      '>"%s" echo !errorlevel!' % w(base / (name + ".status"))]
        else:
            lines += ['call "%s"%s < nul > "%s" 2>&1' % (command, ' "%s"' % given if given else "", w(base / (name + ".screen"))),
                      '>"%s" echo %%errorlevel%%' % w(base / (name + ".status"))]
        (base / (name + ".bat")).write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))
        # Wine is waited for, never stopped: every program here ends by itself
        subprocess.run([wine, "cmd", "/c", w(base / (name + ".bat"))], cwd=str(base), env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)

    def text(path):
        return path.read_bytes().replace(b"\r", b"").decode("utf-8", "replace") if path.exists() else ""

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        after = [case for case in cases if case[1]]
        list(pool.map(run, [case for case in cases if not case[1]]))
        list(pool.map(run, after))
    results = {}
    for name, same, _, _, _, _ in cases:
        top = base / (same or name)
        results[name] = (text(base / (name + ".status")).strip(), text(base / (name + ".screen")), text(base / (name + ".asked")),
                         text(top / "halo2 (new)" / "output.txt"), top)

    def went(name, folder, screen=()):
        """the game ran with this folder, and the player saw these words"""
        status, seen, _, output, _ = results[name]
        good = status == "0" and output.strip().replace("\\", "/") == "main ran [%s]" % w(folder).replace("\\", "/")
        return good and all(word in seen for word in screen) and GIVEN_NONE not in seen
    memory = "data-folder.txt"
    top = results["first"][4]
    check("play.cmd: the first start, with an image", went("first", top / "saves" / "d", ["a small window asks for it"]) and
          first.listing(top / "saves" / "d") == first.taken(files) and results["first"][2].count("MESSAGE|") == 1, results["first"])
    check("play.cmd: the next start", went("next", top / "saves" / "d") and not results["next"][2], results["next"])
    check("play.cmd: a folder behind it", went("typed", whole) and w(whole) in text(results["typed"][4] / "saves" / memory) and
          not results["typed"][2], results["typed"])
    check("play.cmd: no copy", results["none"][0] == "6" and GIVEN_NONE in results["none"][1] and not results["none"][3] and
          results["none"][2].count("MESSAGE|") == 1, results["none"])
    check("play.cmd: a cut image, then a folder", went("wrong", whole) and "it is cut short" in results["wrong"][2], results["wrong"])
    check("play.cmd: the setting", went("setting", whole) and not (results["setting"][4] / "saves" / memory).exists(), results["setting"])
    check("play.cmd: the maps folder beside it", went("beside", results["beside"][4] / "halo2 (new)"), results["beside"])
    drives = results["drives"][4]
    check("play.cmd: a folder drives beside it", went("drives", drives / "halo2 (new)" / "drives" / "d") and
          not (drives / "local").exists(), results["drives"])
    own = results["own place"][4]
    check("play.cmd: the user's own place", went("own place", own / "local" / "halo2-port" / "d") and
          set(os.listdir(own / "halo2 (new)")) == {"halo2-port.exe", "ask-test.dll", "play.cmd", "log.txt", "output.txt"},
          results["own place"], os.listdir(own / "halo2 (new)"))
    saves = first.listing(results["update"][4] / "local" / "halo2-port")
    check("play.cmd: a newer version finds the saves of the first one", went("update", whole) and
          saves.get("u/a profile/name") == b"mine" and "z/x" not in saves, results["update"], sorted(saves))
    check("play.cmd: an image dropped on it", went("dropped", results["dropped"][4] / "saves" / "d"), results["dropped"])
    check("play.cmd: a name with the interpreter's signs", went("dropped signs", signs), results["dropped signs"])
    return "%d starts" % len(cases)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--no-wine", action="store_true", help="leave the Windows start file out")
    ap.add_argument("--keep", action="store_true", help="leave the made-up files there")
    args = ap.parse_args()
    first.test_settings.own(OUT.parent / "player-folder-root", rootless=("halo2-port.exe", "halo2-port", "play.cmd"))
    shutil.rmtree(OUT, ignore_errors=True)
    (OUT / "cases").mkdir(parents=True)
    (OUT / "host.c").write_text(first.HOST)
    check = first.Checks()
    check_folders(check)
    check_machine(check)
    check_needs(check)
    check_changes(check)
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        linux = pool.submit(lambda: check_linux(check, first.build(ROOT / "port")))
        windows = "left out" if args.no_wine else check_windows(check)
        linux.result()
    if not args.keep and not check.wrong:
        shutil.rmtree(OUT, ignore_errors=True)
    print("%s player folder: %d checks, %d failed; Windows: %s" % (
        "FAIL" if check.wrong else "ok  ", check.count, len(check.wrong), windows))
    return 1 if check.wrong else 0


if __name__ == "__main__":
    sys.exit(main())
