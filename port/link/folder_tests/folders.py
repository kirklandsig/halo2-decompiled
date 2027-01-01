"""The folders and the archives: what is in them and what must not be, two builds with the same bytes, what the command
refuses, the libraries that the Linux program needs, the build's name in the start files and the settings in play.sh
and the Windows program. Start at check_folders."""

import io
import json
import os
import subprocess
import sys
import tarfile
import types
import zipfile
from pathlib import Path

from test_discs import make_folder

from .common import COMMIT, LINUX_FILES, ROOT, SYSTEMS, WINDOWS_FILES, first, linux_program, maker, marks, refused, script, windows_programs


def written_folders(base):
    """Build each system's folder twice. Return a dictionary keyed by system.
    Each value is a list of two triples (folder path, archive bytes, {file name: file bytes})."""
    made = {}
    base.mkdir(parents=True, exist_ok=True)
    (base / "make-report.cmd").write_bytes(b"@rem a line\r\n")
    for turn in (1, 2):
        # another time of the linker's, another folder of the machine's
        files = {"windows": maker.windows_files(windows_programs(turn), b"list\r\n", COMMIT, "a command",
                                                scripts=maker.windows_scripts(maker.windows_start(), base)),
                 "linux": maker.linux_files(linux_program(turn), {}, COMMIT, "a command")}
        for system in files:
            folder = base / str(turn) / ("halo2 " + system)
            archive = maker.write(folder, files[system], system, COMMIT.time)
            made.setdefault(system, []).append((folder, archive.read_bytes(), first.listing(folder)))
    return made


def check_archives(check):
    base = first.OUT / "folders"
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
        check("%s: the license" % system, listing["LICENSE.txt"].replace(b"\r\n", b"\n") == (ROOT / "LICENSE").read_bytes() and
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
        newer = words[words.find("A newer version"):words.find("Everything in one folder")]
        check("%s: the page on the files of an image, in a newer version and in one folder" % system,
              'a folder named "game files" or drives, move both into the new one' in newer and
              newer.find("move both") < newer.find("you can delete this folder") and
              'or as "game files", where the game puts the files of your disc\'s image' in words, newer)


def check_windows_folder(check, folder, packed, files):
    texts = [n for n in WINDOWS_FILES if not n.endswith((".exe", ".json"))]
    check("windows: line ends", files["make-report.cmd"] == b"@rem a line\r\n" and
          all(files[n].count(b"\n") == files[n].count(b"\r\n") > 0 for n in texts))
    check("windows: no folders in it, which update.cmd does not put in place", not any("/" in name for name in files), sorted(files))
    page = " ".join(files[maker.PAGE].decode().split())
    own = "If you built the program yourself"
    release = "If you downloaded a release"
    check("windows: a builder sees which steps to skip before the release instructions",
          0 < page.find(own) < page.find("Skip the comparison") < page.find(release) < page.find("certutil") and
          0 < page.rfind(own) < page.find("Leave update.cmd alone") < page.rfind(release) < page.find("Double-click update.cmd"))
    check("windows: the page on a newer version", "Double-click update.cmd." in page and
          'choose "Run" when you have the folder from this project\'s releases page, else "Cancel". The file says which' in page)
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
    make_folder(decoder, {name: name.encode() for name in names})
    films = maker.films_of(maker.demo_module(), str(decoder))
    whole = maker.windows_files(windows_programs(), b"list\r\n", COMMIT, "a command", films)
    check("windows: the films' decoder", {name: (name.encode(), False) for name in names} == films and names <= set(whole) and
          not maker.films_of(None, None))
    pages = [" ".join(text.decode().split()) for text in (whole[maker.PAGE][0], windows[maker.PAGE], linux[maker.PAGE])]
    says = ["The films play with the decoder beside the game" in text for text in pages], \
        ["unless it finds a decoder in the Windows system folder" in text for text in pages]
    check("the pages say what becomes of the films", says == ([True, False, False], [False, True, False]) and
          "The music and the films need" in pages[2] and all("the folder bink" in " ".join(text.split()) for text in pages), says)
    check("the pages say how a film ends and which line leaves a game", all(
        words in text for text in pages for words in ("begins with a film", "Don't Sign In", "the line that leaves is the first")))
    (decoder / "film-decoder.txt").unlink()
    check("windows: half a decoder", refused(lambda: maker.films_of(maker.demo_module(), str(decoder)), "film-decoder.txt"))


def check_names(check, unnamed):
    """Check the build name and the list of files that differ from the commit.
    unnamed contains the files of a Linux build with no build name."""
    text = lambda files, name: files[name][0].decode().replace("\r\n", "\n")
    build = [maker.windows_files(windows_programs(), b"list\r\n", COMMIT, "a command", None, "test build 7 (a)"),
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
    files = {"windows": maker.windows_files(windows_programs(), b"list\r\n", COMMIT, "a command"),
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
    built = first.OUT / "built"
    tag = built.relative_to(ROOT / "build" / "port").as_posix()
    built.mkdir(parents=True, exist_ok=True)
    # A real home folder can be called "root" or another word the source itself uses.
    home = built / ("nobodys" + "word")
    home.mkdir(exist_ok=True)

    def run(folder, **settings):
        """Ask the folder maker to package the Linux program already built under this tag."""
        command = [sys.executable, "-B", str(ROOT / "port" / "link" / "player_folder.py")]
        return subprocess.run(command + ["--built", tag, "--linux", str(folder)], cwd=str(ROOT), capture_output=True,
                              text=True, env=dict(os.environ, HOME=str(home), **settings))

    q = run(first.OUT / "command" / "no-git", PATH=str(home))
    check("the command: missing Git", q.returncode == 1 and "sudo apt install git" in q.stderr, q)
    for case, code, name, status, words in (
            ("clean", b"code", "clean", 0, "is ready"), ("the home folder", str(home).encode() + b"/x.c", "home", 1, "halo2-port has the home folder in it"),
            ("folder named like the program", b"/%s/test/file" % b"home", maker.LINUX_PROGRAM, 1, "halo2-port has a user's folder in it"),
            ("the user's name", b"\0" + home.name.encode("utf-16-le") + b"\0\0", "user", 1, "halo2-port has the home folder's name in it"),
            ("a folder called after the user", b"code", "for " + home.name, 1, "has the home folder's name in it")):
        (built / "image-run.elf").write_bytes(linux_program(code=code))
        folder = first.OUT / "command" / name
        q = run(folder)
        there = folder.exists(), maker.archive_name(folder, "linux").exists()
        check("the command: %s" % case, q.returncode == status and words in q.stdout + q.stderr and there == (not status,) * 2, q, there)
    # one that was linked before the source changed: the folder would name a commit it is not of
    os.utime(built / "image-run.elf", (1, 1))
    folder = first.OUT / "command" / "older"
    q = run(folder)
    check("the command: a program older than the source", q.returncode == 1 and not folder.exists() and
          "image-run.elf was linked before " in q.stderr and "Link it again" in q.stderr, q)


PCI_DISPLAY_CONTROLLER = "0x030000\n"
PCI_VENDOR_AMD = "0x1002\n"
APT = "    sudo dpkg --add-architecture i386\n    sudo apt update\n    sudo apt install "
# {system: (the commands up to the packages' names, the C library's package, the other packages)}, for a PC with an AMD card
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
    base = first.OUT / "needs"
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
    """Check the start files without the extra defaults that the Linux folder adds."""
    windows, linux = maker.windows_start(), maker.linux_start({})
    gone_to, there = marks(windows)
    check("play.cmd: plain letters, and every mark is gone to", windows.isascii() and gone_to == there, gone_to ^ there)
    named = [maker.windows_start("test build 5"), maker.linux_start({}, "test build 5")]
    check("the start files: the build's name", '=port build: test build 5"\n' in named[0] and "\nbuild='test build 5'\n" in named[1] and
          "test build" not in windows and "build='" not in linux, named)
    check("a build's name that is none", all(refused(lambda name=name: maker.build_name_of(name), "--build-name is up to 40 letters")
          for name in ("", "a'b", "x" * 41, " five", 'a"b')) and maker.build_name_of(None) is None)
    # of play.sh only the function choose and the folder's settings run here, and env then lists what they have set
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


def check_folders(check):
    for one in (check_archives, check_machine, check_command, check_needs, check_starts):
        one(check)
