#!/usr/bin/env python3
"""Build a player folder and its archive for Windows, Linux or both.

Start at main near the end of this file. It checks the options and builds
the programs. For each system, folder_files collects the files and
make_folder checks them for names from this machine before writing them.
player_page.py has the text of READ ME FIRST.txt.

    python3 port/link/player_folder.py --windows DIR
    python3 port/link/player_folder.py --linux DIR
    python3 port/link/player_folder.py --windows DIR --linux OTHER

It builds the game with port/link.py (optimized, with the networking) and
writes the files into DIR and, beside it, into one file to hand on: DIR.zip for
Windows, DIR.tar.gz for Linux, which keeps the marks of programs. Older, unrelated
files stay in DIR and do not go into the archive. In both:

- the game's program, which a double click starts, and a start file. By
  default the program asks for the player's own copy of the game if it
  cannot find one (port/link/first_start.c);
- the program that says what a PC lacks;
- the page for the player, the text of the license, and built-from.txt, which
  names the commit the folder was built from.

The folder contains none of the game's data. The script checks file names
and contents for paths and names that identify this machine or its user.
It rejects the source and home paths it checks and paths that look like
users' folders. It also checks the user name, home folder name and computer
name. If a name occurs as a word in the source, the script rejects that
name only between two path separators.

The script also rejects a Linux program that needs more than the system's
C library at startup or a newer version than Ubuntu 22.04 and Debian 12
both have. The program opens other libraries by name as it runs.
check-pc.sh says which package supplies each one. Two builds of one state of the tree with the same
tools and options are the same, byte for byte, wherever the tree lies:
the files' dates are the commit's.

On Windows the program chooses the settings and reports errors
(port/runtime/launch_windows.c). play.cmd starts it and keeps the text
window open unless RECOMPLAUNCHER is set.

On Linux a double click on the program runs the neighboring play.sh
(port/runtime/start_beside.c) unless HALO2_PORT_DRIVE_D has a nonempty
value in the environment. This script adds LOGGED to play.sh to keep
the log in the saves folder and link to it beside play.sh.

    --set NAME=VALUE   a setting (port/docs/settings.md) that a player's
                       start gives the game where the player has set none
    --build-name TEXT  this build's name, such as "test build 5": the window's
                       title, the first line of log.txt, the page and
                       built-from.txt say it. On Linux the start file checks
                       it, on Windows the program does.
    --film-decoder DIR the decoder of the game's films for a Windows PC, as
                       port/library/film_decoder_build.sh left it in DIR (a
                       Linux PC has its own)
    --jobs N           compiles at once (all processors without it)
    --built TAG        takes the programs of build/port/TAG as they are unless
                       a file it checks is newer than the program. It misses
                       deleted files and changes that keep an older timestamp.
    --dry-run          says what would be done
    -- OPTION ...      more options for port/link.py
"""

import argparse
import getpass
import gzip
import hashlib
import io
import os
import pathlib
import re
import socket
import struct
import subprocess
import sys
import tarfile
import time
import zipfile

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parents[2]
# Some tests load this script by path from another folder.
if str(ROOT / "port") not in sys.path:
    sys.path.append(str(ROOT / "port"))
from linker.common import load_file  # noqa: E402  (linker also puts port/link/ in reach)
import player_page  # noqa: E402
import whole  # noqa: E402

SOURCE = "https://github.com/kirklandsig/halo2-decompiled"
TAG = "player-folder"
LINK = ["--compiler", "clang", "--reuse", "--game-opt", "2", "--port-opt", "3", "--online-native", "--no-loops", "--short"]
WINDOWS_LINK = ["--windows", "--windows-library", "msvcrt"]
# the places whose changes make a build another one than the commit's, but for
# the Markdown pages and some of the tests there
BUILT_OF, NOT_BUILT = ("port", "src", "include"), re.compile(r"\.md$|_test[._]|(^|/)test\.py$|(^|/)__pycache__/")
PAGE, LICENSE, BUILT_FROM = "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt"
WINDOWS_IMAGE = "image-msvcrt.exe"         # as the link names it
WINDOWS_PROGRAM, LINUX_PROGRAM = "halo2-port.exe", "halo2-port"
WINDOWS_START, WINDOWS_REPORT, WINDOWS_UPDATE = "play.cmd", "make-report.cmd", "update.cmd"
# port_folder_settings in runtime/launch_windows.c includes the marker and terminating zero.
WINDOWS_SETTINGS_CAPACITY = 1024
LAUNCHER = ROOT / "recomplauncher.json"    # the folder as RecompLauncher installs it (port/window/docs/demo.md)
WINDOWS_CHECK, BY_HAND = "check-pc.exe", "by-hand.txt"
WINDOWS_SETTINGS_WINDOW = "halo2-settings.exe"
# Allow only libraries that come with the system's C library package.
LINUX_LIBRARIES = {"libc.so.6", "libm.so.6"}
MAX_GLIBC_MINOR = 35  # Highest N in GLIBC_2.N supported by both Ubuntu 22.04 (2.35) and Debian 12 (2.36).
# what a player wants and neither the program nor play.sh does by itself: the
# largest window that fits the display among them (the Windows program chooses
# for a player itself, port/runtime/launch_windows.c)
LINUX_SETTINGS = {"HALO2_PORT_WINDOW_COUNTS": "100", "HALO2_PORT_WINDOW_SCALE": "auto"}


class Refused(Exception):
    """why no folder is made, a sentence for the one who asked for it"""


# ---- the start files ----

def demo_module():
    return load_file(ROOT / "port" / "window" / "demo.py", "port_window_demo")


def windows_start(build=None):
    """Return play.cmd with the build name that the Windows program checks at startup."""
    text = (ROOT / "port" / "runtime" / "windows" / "play.cmd").read_text(encoding="ascii")
    if text.count('=port build: "\n') != 1:
        raise Refused("port/runtime/windows/play.cmd has changed: --build-name does not know where to put the name in it.")
    return text.replace('=port build: "\n', '=port build: %s"\n' % (build or ""))


LINUX_RUN = '"$program"\nstatus=$?\n'
# LOGGED replaces LINUX_RUN in play.sh. It runs the game and keeps its log.
# Descriptor 9 is the open log.txt, which flock locks. logged calls itself
# again with the word new after it has moved the last game's log.
# Without a reader the game keeps the log itself. With one, give the game
# the foreground and its own exit status, and drain its lines even after
# the log is full or the reader has gone away.
# Limit only the saved log copy, in the shell's ulimit -f blocks (512 or 1024 bytes).
SAVED_LOG_BLOCKS = 16384
LOGGED = r'''play()
{
	"$program"
	status=$?
}

logged()
{
	# A game started from the desktop locks the file itself (player.c).
	# Keep the new file locked too after moving the last game's log.
	if ! flock -n 9
	then
		log=$saves/log-second.txt
	elif [ -z "$1" ] && [ -s "$log" ] && mv -f "$log" "$saves/log-before.txt"
	then
		logged new 9>> "$log" || play
		return
	fi
	pipe=$(mktemp -d "$saves/.log.XXXXXXXX") || { play; return; }
	if [ ! -x /usr/bin/tee ] || ! mkfifo "$pipe/lines" "$pipe/log"
	then
		rm -f "$pipe/lines" "$pipe/log"
		rmdir "$pipe"
		play
		return
	fi
	# Ctrl+C goes to the game. Keep its last lines while it shuts down.
	trap ':' INT
	( trap '' INT
	  # Only the copy has a size limit. tee keeps writing to the
	  # terminal or file after the copy reaches it.
	  ( trap '' XFSZ; ulimit -f @SAVED_LOG_BLOCKS@; cat 2> /dev/null > "$log" ) < "$pipe/log" &
	  /usr/bin/tee -p "$pipe/log" < "$pipe/lines" >&2
	  wait
	) &
	reader=$!
	"$program" 2> "$pipe/lines"
	status=$?
	wait "$reader"
	trap - INT
	rm -f "$pipe/lines" "$pipe/log"
	rmdir "$pipe"
	return 0
}

keep=$HALO2_PORT_LOG
[ "$keep" ] || keep=$(in_file HALO2_PORT_LOG)
if [ "$keep" = 0 ] || ! mkdir -p "$saves" 2> /dev/null || [ ! -w "$saves" ] || ! saves=$(readlink -f "$saves")
then
	play
else
	for name in log.txt log-before.txt
	do
		[ "$saves" = "$here" ] && break
		if [ -L "$here/$name" ] || [ ! -e "$here/$name" ]
		then
			ln -sfn "$saves/$name" "$here/$name" 2> /dev/null
		fi
	done
	if read_by_somebody
	then
		log=$saves/log.txt
		logged 9>> "$log" || play
	else
		play
	fi
fi
'''.replace("@SAVED_LOG_BLOCKS@", str(SAVED_LOG_BLOCKS))


def linux_start(settings, build=None):
    text = (ROOT / "port" / "runtime" / "linux" / "play.sh").read_text()
    if build:
        if text.count("\nbuild=\n") != 1:
            raise Refused("port/runtime/linux/play.sh has changed: --build-name does not know where to put the name in it.")
        text = text.replace("\nbuild=\n", "\nbuild='%s'\n" % build)
    if text.count(LINUX_RUN) != 1 or "\nchoose()\n" not in text or "\nsaves=" not in text:
        raise Refused("port/runtime/linux/play.sh has changed: the settings or the step that keeps the log cannot be found.")
    more = "".join("choose %s '%s'\n" % row for row in sorted(settings.items()))
    if more:
        # choose keeps the first value, so the folder's settings precede play.sh's window, graphics and sound defaults.
        mark = "\nchoose HALO2_PORT_WINDOW 1\n"
        if text.count(mark) != 1:
            raise Refused("port/runtime/linux/play.sh has changed: --set does not know where to put a setting in it.")
        text = text.replace(mark, "\n# the settings this folder was made with\n" + more + mark)
    return text.replace(LINUX_RUN, LOGGED)


# ---- what it was built from ----

class Commit:
    """the commit the tree is at, and what is changed in it since"""

    def __init__(self):
        def git(*words):
            try:
                q = subprocess.run(["git", "--no-optional-locks", "-c", "core.quotePath=false"] + list(words), cwd=str(ROOT),
                                   capture_output=True, text=True)
            except OSError:
                raise Refused("The folder names the commit it was built from, and git is not on this PC. "
                              "On Debian or Ubuntu run sudo apt install git.")
            if q.returncode:
                raise Refused("The folder names the commit it was built from, and git finds none here: %s (Get the "
                              "source with git clone, not as a ZIP file.)" % q.stderr.strip().split("\n")[0])
            return q.stdout
        self.name = git("rev-parse", "HEAD").strip()
        self.time = int(git("show", "-s", "--format=%ct", "HEAD"))
        changes = [line[3:] for line in git("status", "--porcelain", "--untracked-files=all", "--", *BUILT_OF, "LICENSE",
                                              "recomplauncher.json").splitlines()]
        self.changes = sorted(name for name in changes if not NOT_BUILT.search(name))


def changed_since(program):
    """Return the relative path of the first build input newer than program, or None.
    With --built this helps avoid naming a newer source than the program uses.
    The check misses deleted files and changes that keep an older timestamp."""
    linked = program.stat().st_mtime_ns
    for top in BUILT_OF:
        for folder, _, names in os.walk(ROOT / top):
            for name in names:
                file = os.path.join(folder, name)
                rel = os.path.relpath(file, ROOT)
                if not NOT_BUILT.search(rel) and os.stat(file).st_mtime_ns > linked:
                    return rel
    return None


def built_from(commit, command, programs):
    day = time.strftime("%Y-%m-%d", time.gmtime(commit.time))
    lines = ["What this folder was built from", "===============================", "",
             "The source is at", "", "    " + SOURCE, "", "and this is its commit", "",
             "    %s of %s" % (commit.name, day), ""]
    if commit.changes:
        lines += ["with changes since then that are in no commit, so this is a build to try and not", "one to hand on:", ""] + \
            ["    " + name for name in commit.changes[:20]] + \
            (["    and %d more" % (len(commit.changes) - 20)] if len(commit.changes) > 20 else []) + [""]
    lines += ["To make the same folder, byte for byte, with the same tools",
              "(port/docs/building.md, \"The tools\"), in a clone of the source:", "",
              "    git checkout " + commit.name, "    " + command, "",
              "The programs in it, with the SHA-256 of each:", ""]
    lines += ["    %s  %s" % (hashlib.sha256(data).hexdigest(), name) for name, data in programs]
    try:
        clang = subprocess.run(["clang", "--version"], capture_output=True, text=True).stdout.split("\n")[0].strip()
    except OSError:
        clang = ""
    return "\n".join(lines + (["", "The compiler was: " + clang] if clang else []) + [""])


# ---- the folder ----

PE_TIMESTAMP_OFFSET = 8       # from the PE signature
PE_TIMESTAMP = struct.Struct("<I")
ZIP_UNIX = 3
ZIP_REGULAR_0644 = 0o100644 << 16   # Unix file type and mode occupy the high half of the external attributes.


def stamped(image, when):
    """a Windows program with the commit's time where the linker wrote its own"""
    pe = len(image)
    if image[:2] == b"MZ" and len(image) > whole.PE_HEADER_OFFSET + whole.PE_HEADER_POINTER.size:
        pe, = whole.PE_HEADER_POINTER.unpack_from(image, whole.PE_HEADER_OFFSET)
    if image[pe:pe + len(whole.PE_SIGNATURE)] != whole.PE_SIGNATURE:
        raise Refused("The link's program for Windows is none.")
    at = pe + PE_TIMESTAMP_OFFSET
    return image[:at] + PE_TIMESTAMP.pack(when & 0xffffffff) + image[at + PE_TIMESTAMP.size:]


def settled(image):
    """Remove the build directory's influence on the Linux program's bytes.
    Clear the checksum of the separate debug file, which the player does
    not receive. Recompute the build ID from the program with both fields zeroed."""
    if len(image) < whole.ELF_HEADER_SIZE or image[:5] != b"\x7fELF\x01" or \
            struct.unpack_from("<H", image, whole.ELF_MACHINE_OFFSET)[0] != whole.ELF_I386:
        raise Refused("The link's program for Linux is no 32-bit program.")
    image, build_id_slice = bytearray(image), None
    sections = whole.elf_sections(image)
    for name, section in zip(whole.elf_titles(image, sections), sections):
        end = section.start + section.length
        if name == ".note.gnu.build-id":
            # The note starts with three words and the four-byte name GNU.
            build_id_slice = slice(section.start + 16, end)
            build_id_size = build_id_slice.stop - build_id_slice.start
            image[build_id_slice] = bytes(build_id_size)
        elif name == ".gnu_debuglink":
            image[end - 4:end] = bytes(4)
    if build_id_slice:
        image[build_id_slice] = hashlib.sha256(image).digest()[:build_id_size]
    return bytes(image)


def with_settings(image, settings):
    """a Windows program with a folder's settings in it, where its start for a player looks for them
    (port/runtime/launch_windows.c). One without that start is refused: a double click on it would do nothing a player wants"""
    mark = b"port folder settings:"
    available = WINDOWS_SETTINGS_CAPACITY - len(mark) - 1
    words, at = "|".join("%s=%s" % pair for pair in sorted(settings.items())).encode("ascii"), image.find(mark) + len(mark)
    if image.count(mark) != 1:
        raise Refused("The program for Windows has no start for a player in it (port/runtime/launch_windows.c): it is not one of this tree's.")
    if len(words) > available:
        raise Refused("--set's settings are too long for the program for Windows: %d letters, and %d fit." % (len(words), available))
    return image[:at] + words + image[at + len(words):]


DT_NEEDED = 1       # a dynamic entry naming a required library


def linux_needs(image):
    """Return (linked library names, highest N in GLIBC_2.N), with N defaulting to zero."""
    sections = whole.elf_sections(image)
    libraries, versions = set(), {0}
    for section in sections:
        if section.kind != whole.ELF_DYNAMIC:
            continue
        strings = sections[section.link]
        names = image[strings.start:strings.start + strings.length]
        versions |= {int(v) for v in re.findall(rb"\0GLIBC_2\.(\d+)", names)}
        entries = image[section.start:section.start + section.length]
        libraries |= {names[value:names.index(b"\0", value)].decode() for tag, value in
                      struct.iter_unpack("<II", entries) if tag == DT_NEEDED}
    return libraries, max(versions)


def ascii_class(pattern, kind):
    """Match one ASCII character, including its zero high byte in UTF-16LE."""
    return pattern + (b"\0" if kind == "utf-16-le" else b"")


def folder_of_a_user(kind):
    """Return a compiled pattern that finds a path into a user's folder on Linux, the Mac or Windows.
    kind is the encoding of the bytes to search, "utf-8" or "utf-16-le"."""
    roots = b"|".join(re.escape(path.encode(kind)) for path in ("/home/", "/Users/", ":\\Users\\"))
    one = ascii_class(rb"[A-Za-z0-9._-]", kind)
    return re.compile(rb"(?:%s)(?:%s)+" % (roots, one))


def as_word(name, kind):
    """Match a name ignoring ASCII case, with no adjacent ASCII letter, digit or underscore."""
    word = ascii_class(rb"[A-Za-z0-9_]", kind)
    return re.compile(rb"(?<!%s)%s(?!%s)" % (word, re.escape(name.encode(kind)), word), re.I)


def in_the_source(name):
    """whether the source has a name as a word of its own: then a program may have it from there"""
    word = as_word(name, "utf-8")
    return any(word.search(path.read_bytes()) for path in [ROOT / "LICENSE"] + [
        path for folder in BUILT_OF for path in sorted((ROOT / folder).rglob("*")) if path.is_file() and path.suffix != ".pyc"])


def machine_names():
    """Return the paths and names that identify the build machine or its user.
    The first dictionary holds full paths, the second user, home folder and host names.
    Both use descriptions as keys for error messages.
    Paths of four characters or fewer and empty names are left out."""
    home = pathlib.Path.home()
    places = {"the source's folder": str(ROOT), "the home folder": str(home), "the home folder's own place": os.path.realpath(home),
              "the folder the command was given in": os.getcwd()}
    try:
        user = getpass.getuser()
    except (KeyError, OSError):                                  # a user the system has no name for
        user = ""
    return {k: v for k, v in places.items() if len(v) > 4}, {k: v for k, v in (
        ("the user's name", user), ("the home folder's name", home.name), ("the computer's name", socket.gethostname().split(".")[0])) if v}


def machine_in(files, places, names, known=in_the_source):
    """Search file names and contents for paths and names from machine_names().
    files maps each file name to a tuple starting with its bytes.
    Return a sorted list of (file name, description) pairs.

    A name such as "port" or "root" may also occur in the source. If known(name)
    is true, report that name only between two path separators."""
    found = set()
    for file, (data, *_) in files.items():
        data = file.encode("utf-8") + b"\n" + data
        for kind in ("utf-8", "utf-16-le"):
            found |= {(file, what) for what, place in places.items() if re.search(
                re.escape(place.encode(kind)) + rb"(?![A-Za-z0-9_])", data, re.I)}
            for what, name in names.items():
                if as_word(name, kind).search(data):
                    in_a_path = re.search(ascii_class(rb"[/\\]", kind) +
                                          re.escape(name.encode(kind)) + rb"[/\\]", data, re.I)
                    if in_a_path or not known(name):
                        found.add((file, what))
            if folder_of_a_user(kind).search(data):
                found.add((file, "a user's folder"))
    return sorted(found)


def version_file(commit):
    """version.txt, which goes into the build section of report.txt (port/runtime/build_version.py)"""
    module = load_file(ROOT / "port" / "runtime" / "build_version.py", "port_build_version")
    return module.NAME, module.text(commit.time)


def films_of(demo, folder):
    """the files of the films' decoder, which lie beside the Windows program: {name: (bytes, False)}"""
    files, wrong = demo.film_decoder_files(folder) if folder else ([], None)
    if wrong:
        raise Refused("--film-decoder names the folder port/library/film_decoder_build.sh made for Windows: %s." % wrong)
    return {file.name: (file.read_bytes(), False) for file in files}


def named(text, build):
    """a page's text with the build's name under its first line"""
    head, line, rest = text.split("\n", 2)
    return "\n".join([head, line, "", "This is " + build + ".\n", rest.lstrip("\n")]) if build else text


def encode_player_texts(words, programs, commit, command, build, newline):
    """Encode the player page, license, build record and version with the target system's line endings."""
    texts = {PAGE: named(player_page.page(words, SOURCE, demo_module()), build),
             LICENSE: (ROOT / "LICENSE").read_text(encoding="utf-8"),
             BUILT_FROM: named(built_from(commit, command, programs), build)}
    name, version = version_file(commit)
    texts[name] = version
    return {name: (text.replace("\n", newline).encode("utf-8"), False) for name, text in texts.items()}


def windows_update():
    """Return the bytes of update.cmd, with Windows's line ends. It fetches a newer build when the player starts it. The game
    knows nothing of it."""
    text = (ROOT / "port" / "runtime" / "windows" / WINDOWS_UPDATE).read_text(encoding="ascii")
    return text.replace("\n", "\r\n").encode("ascii")


def windows_scripts(start, folder=None):
    """Return (play.cmd bytes with Windows line endings, make-report.cmd bytes or None without a PC check folder)."""
    play = start.replace("\n", "\r\n").encode("utf-8")
    report = (folder / WINDOWS_REPORT).read_bytes() if folder is not None else None
    return play, report


def windows_files(programs, listed, commit, command, films=None, build=None, scripts=None):
    """{name: (bytes, whether it is a program)} of a Windows PC's folder. programs: {name: bytes}, the game first.
    listed: the bytes of by-hand.txt."""
    programs = [(name, stamped(program, commit.time)) for name, program in programs.items()]
    words = player_page.WINDOWS_PAGE
    music = words["MUSIC"].replace("@FILMS@", player_page.FILMS[bool(films)])
    play, report = scripts if scripts is not None else windows_scripts(windows_start(build))
    files = {WINDOWS_START: (play, False), WINDOWS_UPDATE: (windows_update(), False)}
    files.update(encode_player_texts(dict(words, MUSIC=music), programs, commit, command, build, "\r\n"))
    files[BY_HAND] = (listed, False)
    if report is not None:
        files[WINDOWS_REPORT] = (report, False)
    files[LAUNCHER.name] = (LAUNCHER.read_bytes(), False)
    files.update((name, (data, True)) for name, data in programs)
    files.update(films or {})
    return files


def linux_folder_start(settings, build):
    """Apply the folder's settings over the Linux defaults for play.sh."""
    return linux_start(dict(LINUX_SETTINGS, **settings), build)


def linux_files(program, settings, commit, command, build=None, start=None):
    program = settled(program)
    libraries, version = linux_needs(program)
    more = sorted(libraries - LINUX_LIBRARIES)
    if more or version > MAX_GLIBC_MINOR:
        raise Refused("The Linux program does not start on a PC that has only the C library its system came with: it is linked "
                      "with %s. (port/link/docs/player_folder.md, \"What the folders need\")" % (
                          ", ".join(more) if more else "version 2.%d of it, and 2.%d is the newest that Ubuntu 22.04 and Debian 12 "
                          "both have" % (version, MAX_GLIBC_MINOR)))
    files = encode_player_texts(player_page.LINUX_PAGE, [(LINUX_PROGRAM, program)], commit, command, build, "\n")
    if start is None:
        start = linux_folder_start(settings, build)
    files["play.sh"] = (start.encode("utf-8"), True)
    for name, runs in (("check-pc.sh", True), ("make-report.sh", True), (BY_HAND, False)):
        files[name] = ((ROOT / "port" / "runtime" / "linux" / name).read_bytes(), runs)
    files[LINUX_PROGRAM] = (program, True)
    return files


def archive_name(folder, system):
    return folder.with_name(folder.name + (".zip" if system == "windows" else ".tar.gz"))


def write(folder, files, system, when):
    """Write the files into the folder and into an archive beside it. Return the archive's path.
    files maps each name to (bytes, whether it is a program). when is the time that each file gets.
    Older, unrelated files stay in the folder and do not go into the archive."""
    if folder.exists() and not folder.is_dir():
        raise Refused("%s is a file, not a folder." % folder)
    folder.mkdir(parents=True, exist_ok=True)
    for name, (data, program) in files.items():
        part = folder / (name + ".part")
        part.write_bytes(data)
        part.chmod(0o755 if program else 0o644)
        os.utime(part, (when, when))
        os.replace(part, folder / name)
    out = io.BytesIO()
    if system == "windows":
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for name in sorted(files):
                info = zipfile.ZipInfo("%s/%s" % (folder.name, name), time.gmtime(when)[:6])
                info.compress_type, info.create_system, info.external_attr = zipfile.ZIP_DEFLATED, ZIP_UNIX, ZIP_REGULAR_0644
                z.writestr(info, files[name][0])
    else:
        with gzip.GzipFile(filename="", mode="wb", fileobj=out, compresslevel=9, mtime=when) as g:
            with tarfile.open(fileobj=g, mode="w", format=tarfile.USTAR_FORMAT) as t:
                for name in [""] + sorted(files):
                    info = tarfile.TarInfo(folder.name + ("/" + name if name else ""))
                    data, program = files[name] if name else (b"", True)
                    info.type, info.size = tarfile.REGTYPE if name else tarfile.DIRTYPE, len(data)
                    info.mode, info.mtime = 0o755 if program else 0o644, when
                    t.addfile(info, io.BytesIO(data))
    archive = archive_name(folder, system)
    part = archive.with_name(archive.name + ".part")
    part.write_bytes(out.getvalue())
    os.replace(part, archive)
    return archive


def run_maker(script, folder, jobs, build_name, made):
    """Has a script of port/runtime make its program in folder. made names the program in the words of a failure.
    jobs is the number of compiles at once, 0 for the usual one. Raises Refused if the script fails."""
    words = (["--jobs", str(jobs)] if jobs else []) + (["--build-name", build_name] if build_name else [])
    q = subprocess.run([sys.executable, str(ROOT / "port" / "runtime" / script), str(folder), *words],
                       cwd=str(ROOT), capture_output=True, text=True)
    if q.returncode:
        raise Refused("%s was not made (port/runtime/%s ended with status %d): %s" % (
            made, script, q.returncode, (q.stdout + q.stderr).strip()[-1500:]))


def pc_check(folder, jobs, build_name):
    """Make check-pc.exe and by-hand.txt in folder. Return the bytes of both.
    by-hand.txt lists what only a person can see. The same run puts make-report.cmd into the folder,
    so call this before windows_scripts reads it there."""
    run_maker("pc_check.py", folder, jobs, build_name, "The check of the PC")
    return (folder / WINDOWS_CHECK).read_bytes(), (folder / BY_HAND).read_bytes()


def settings_window(folder, jobs, build_name):
    """Make halo2-settings.exe, a window for the player's settings.txt, in folder. Return its bytes."""
    run_maker("settings_window.py", folder, jobs, build_name, "The window for the settings")
    return (folder / WINDOWS_SETTINGS_WINDOW).read_bytes()


def build_name_of(name):
    """Check that the build name is valid and return it, or return None for an unnamed build."""
    if name is not None and not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 .()-]{0,39}", name):
        raise Refused("--build-name is up to 40 letters, digits, spaces, points, hyphens and round brackets, "
                      "the first a letter or a digit.")
    return name


def settings_of(words):
    settings = {}
    for word in words:
        name, _, value = word.partition("=")
        if not re.fullmatch(r"(?:HALO2_PORT|PORT_ONLINE)_[A-Z0-9_]+", name) or not re.fullmatch(r"[A-Za-z0-9 .,:;/_+()%#=-]+", value):
            raise Refused("--set takes HALO2_PORT_NAME=VALUE or PORT_ONLINE_NAME=VALUE, the value in letters, digits, "
                          "spaces and . , : ; / _ + ( ) %% # = - (not %s)." % word)
        settings[name] = value
    return settings


def read_options(words):
    """(the options, those after "--" for port/link.py, [(system, its folder)])"""
    more = []
    if "--" in words:
        separator = words.index("--")
        words, more = words[:separator], words[separator + 1:]
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog="-- OPTION ...: more options for port/link.py")
    ap.add_argument("--windows", metavar="DIR", help="the folder for a Windows PC; DIR.zip is the same as one file")
    ap.add_argument("--linux", metavar="DIR", help="the folder for a Linux PC; DIR.tar.gz is the same as one file")
    ap.add_argument("--set", metavar="NAME=VALUE", action="append", default=[], help="a setting a player's start gives the game")
    ap.add_argument("--build-name", metavar="TEXT", help="this build's name, such as \"test build 5\"")
    ap.add_argument("--film-decoder", metavar="DIR", help="for --windows: the films' decoder, from port/library/film_decoder_build.sh")
    ap.add_argument("--jobs", type=int, default=0, help="compiles at once (0: as many as the PC has processors)")
    ap.add_argument("--built", metavar="TAG", help="no build: the programs that lie in build/port/TAG")
    ap.add_argument("--dry-run", action="store_true", help="says what would be done")
    args = ap.parse_args(words)
    asked = [(system, pathlib.Path(os.path.abspath(folder))) for system, folder in
             (("windows", args.windows), ("linux", args.linux)) if folder]
    if not asked or len({folder for _, folder in asked}) != len(asked):
        ap.error("--windows DIR, --linux DIR or both, each with a folder of its own")
    if args.film_decoder and not args.windows:
        ap.error("--film-decoder goes with --windows: a Linux PC has a decoder of its own")
    if args.built and more:
        ap.error("--built takes the programs as they are, so it goes with no option for port/link.py")
    try:
        build_name_of(args.build_name)
    except Refused as e:
        ap.error(str(e))
    return args, more, asked


def command_again(args, more, systems, settings):
    """Return a rebuild command for built-from.txt using the options given here.
    Leave out --built and the folder's location on this machine.
    When --built selects an existing program, its original link options are unknown."""
    return " ".join(["python3 port/link/player_folder.py"] +
                    ["--%s FOLDER%s" % (system, "-" + system if len(systems) > 1 else "") for system in systems] +
                    ["--set '%s=%s'" % pair for pair in sorted(settings.items())] + ["--film-decoder DECODER"] * bool(args.film_decoder) +
                    ["--build-name '%s'" % args.build_name] * bool(args.build_name) + (["--"] + more if more else []))


def link_programs(args, more, systems):
    """Has port/link.py make the programs, or with --dry-run says how it would."""
    link = [sys.executable, "port/link.py", "--tag", TAG, "--jobs", str(args.jobs)] + LINK + \
        (WINDOWS_LINK if "windows" in systems else []) + \
        (["--define", 'PORT_BUILD_NAME="%s"' % args.build_name] if args.build_name else []) + more
    print("  command: " + " ".join(link))
    sys.stdout.flush()
    status = 0 if args.dry_run else subprocess.run(link, cwd=str(ROOT)).returncode
    if status:
        raise Refused("The build ended with status %d (its lines above say why), so no folder was made." % status)


def folder_files(system, args, settings, commit, command, films, start):
    """The files of one system's folder, {name: (bytes, whether it is a program)}."""
    out = ROOT / "build" / "port" / (args.built or TAG)
    program = out / "windows" / WINDOWS_IMAGE if system == "windows" else out / "image-run.elf"
    try:
        changed = changed_since(program) if args.built else None
        if changed:
            raise Refused("%s was linked before %s changed, so it is not of the commit the folder would name. Link it again, or "
                          "leave --built out." % (os.path.relpath(program, ROOT), changed))
        if system == "linux":
            return linux_files(program.read_bytes(), settings, commit, command, args.build_name, start)
        game = with_settings(program.read_bytes(), settings)
        check, listed = pc_check(out / "pc-check", args.jobs, args.build_name)
        programs = {WINDOWS_PROGRAM: game, WINDOWS_CHECK: check,
                    WINDOWS_SETTINGS_WINDOW: settings_window(out / "settings-window", args.jobs, args.build_name)}
        return windows_files(programs, listed, commit, command, films, args.build_name, windows_scripts(start, out / "pc-check"))
    except FileNotFoundError as e:
        raise Refused("The build has not made %s, so no folder was made." % e.filename)


def make_folder(system, folder, files, commit):
    """The folder and the one file to hand on, unless a name of this machine is in them."""
    # The folder's name is in the archive too. A file of the same name supplies its own bytes.
    found = machine_in({folder.name: (b"",), **files}, *machine_names())
    if found:
        raise Refused("A folder for a player names neither this machine nor its user, so none was made: %s." % "; ".join(
            "%s has %s in it" % row for row in found))
    archive = write(folder, files, system, commit.time)
    print("player folder: %s is ready: %s" % (folder, ", ".join(sorted(files))))
    others = sorted(set(os.listdir(folder)) - set(files))
    if others:
        print("  (also there, from before, and not in %s: %s)" % (archive.name, ", ".join(others)))
    print("  hand on %s (%.1f MB)" % (archive, archive.stat().st_size / 1e6))


def main():
    args, more, asked = read_options(sys.argv[1:])
    systems = [system for system, _ in asked]
    try:
        settings, commit = settings_of(args.set), Commit()
        command = command_again(args, more, systems, settings)
        # Check both templates before the build. Only a Linux folder needs the extra defaults.
        starts = {"windows": windows_start(args.build_name)}
        if args.linux and not args.dry_run:
            starts["linux"] = linux_folder_start(settings, args.build_name)
        else:
            linux_start(settings, args.build_name)
        films = films_of(demo_module(), args.film_decoder)
        for system, folder in asked:
            print("player folder: for %s, %s and %s" % (system.capitalize(), folder, archive_name(folder, system).name))
        if not args.built:
            link_programs(args, more, systems)
        for system, folder in asked if not args.dry_run else ():
            files = folder_files(system, args, settings, commit, command, films, starts[system])
            make_folder(system, folder, files, commit)
        if commit.changes and not args.dry_run:
            print("  built from commit %s with %d changed files, which built-from.txt lists: a build to try. Commit them "
                  "before you hand one on" % (commit.name[:12], len(commit.changes)))
    except (Refused, OSError) as e:
        print("player_folder.py: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
