#!/usr/bin/env python3
"""Build a player folder and its archive for Windows, Linux or both.

Start at main near the end of this file. It checks the options and builds
the programs. For each system, folder_files collects the files and
make_folder checks them for names from this machine before writing them.
The long section headed "the page for the player" supplies the instructions
that go into READ ME FIRST.txt.

    python3 port/link/player_folder.py --windows DIR
    python3 port/link/player_folder.py --linux DIR
    python3 port/link/player_folder.py --windows DIR --linux OTHER

It builds the game with port/link.py (optimised, with the networking) and
writes DIR and, beside it, the same as one file to hand on: DIR.zip for
Windows, DIR.tar.gz for Linux, which keeps the marks of programs. In both:

- the game's program, which a double click starts, and a start file. The first
  time the program asks for the player's own copy of the game
  (port/link/first_start.c);
- the program that says what a PC lacks;
- the page for the player, the text of the licence, and built-from.txt, which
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
window open.

On Linux a double click on the program runs the neighbouring play.sh
(port/runtime/start_beside.c). This script adds LOGGED to play.sh to keep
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
    --built TAG        takes the programs of build/port/TAG as they are, where
                       nothing they are made of has changed since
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
import textwrap
import time
import zipfile

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parents[2]
# Some tests load this script by path from another folder.
if str(ROOT / "port") not in sys.path:
    sys.path.append(str(ROOT / "port"))
from linker.common import load_file  # noqa: E402  (linker also puts port/link/ in reach)
import whole  # noqa: E402

SOURCE = "https://github.com/kirklandsig/halo2-decompiled"
TAG = "player-folder"
LINK = ["--compiler", "clang", "--reuse", "--game-opt", "2", "--port-opt", "3", "--online-native", "--no-loops", "--short"]
WINDOWS_LINK = ["--windows", "--windows-library", "msvcrt"]
# the places whose changes make a build another one than the commit's, but for
# the Markdown pages and some of the tests there
BUILT_OF, NOT_BUILT = ("port", "src", "include"), re.compile(r"\.md$|_test[._]|(^|/)test\.py$|(^|/)__pycache__/")
PAGE, LICENCE, BUILT_FROM = "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt"
WINDOWS_IMAGE = "image-msvcrt.exe"         # as the link names it
WINDOWS_PROGRAM, LINUX_PROGRAM = "halo2-port.exe", "halo2-port"
WINDOWS_START, WINDOWS_REPORT, WINDOWS_UPDATE = "play.cmd", "make-report.cmd", "update.cmd"
# port_folder_settings in runtime/launch_windows.c includes the marker and terminating zero.
WINDOWS_SETTINGS_CAPACITY = 1024
LAUNCHER = ROOT / "recomplauncher.json"    # the folder as RecompLauncher installs it (port/window/docs/demo.md)
WINDOWS_CHECK, BY_HAND = "check-pc.exe", "by-hand.txt"
# what a Linux program may be linked with: both are of the C library's package, whose version is 2.35 on Ubuntu 22.04 and
# 2.36 on Debian 12
LINUX_LIBRARIES, LINUX_VERSION = {"libc.so.6", "libm.so.6"}, 35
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


# ---- the page for the player ----

PAGE_TEXT = """\
Halo 2 (native port) for @SYSTEM@
@LINE@

This is the game as a program of your PC's own. It is free, and none of the
game's data is in it: you need your own copy of Halo 2 for the Xbox, as one of
these:

- the image of your disc: one file, whose name mostly ends in .iso
- a folder with the disc's files: the file default.xbe, the folder maps, and the
  folder bink, which has the films

To play

@UNPACK@
2. Double-click @START@.@START_MORE@
3. The first time, a window asks for your copy. Choose the disc's image, or the
   file default.xbe in the folder of the disc's files. The game looks at it and
   says in plain words when something is missing, cut short or of another game.
   With an image it asks once more: play straight from the image, or copy its
   files. Playing from it is the usual way: nothing is copied, and the image has
   to stay where it is. Copy when the image is on a slow disk or on one that you
   take out: that is 4 to 5 GB and some minutes, and you can delete the image after
   it. A folder is used where it is. The game only reads your copy. Its own files
   and your saves take 2 GB beside that.
4. The next time the game starts at once.

The game begins with a film of about 19 seconds. A key that is a button of the
gamepad ends it (Escape, Enter), once the menu behind it is loaded. Where the films
or their decoder are missing it begins with its loading screen instead, for some
seconds at every start. After three dark seconds the title comes. When its words are
there, press Escape. Then the arrow keys move, Enter chooses
and Backspace goes back. A new profile's name is picked on the screen's own
keyboard, not typed; Escape there takes the name offered. When the game then asks
about an account for online play, take the first line, "Don't Sign In": Enter.

@OPENING@

To leave a level of the campaign press Escape, go down to the last line of the menu
that opens, which saves, and press Enter. In a game of several players the line that
leaves is the first. Both ask once more, with the way back chosen: up, then Enter.
The main menu has no line that ends the program: close the game's window there.
Closed in a level of a campaign that you play alone, the game first saves it at its
last checkpoint and is gone some seconds later. A campaign for several players keeps
no checkpoint, and the game ends at once.
@LEAVE@
If it does not start

@CHECK@

The game needs a graphics card with a Vulkan driver for 32-bit programs, which the
card's current driver brings. Without one the processor draws, many times slower.
@MUSIC@
Where things are

@PLACES@
A newer version
@UPDATE@
Unpack it into a new folder, anywhere, and start it there. It finds your copy of
the game and your saved games by itself. Then you can delete this folder. (When
you made a folder named drives here, move it into the new one first.)
@OLD_SAVES@
Everything in one folder

Make an empty folder named drives in this one before you start the game. Your
profiles, your saved games, settings.txt and the game's cache are then in it and
no longer in the place named above. What you have there already you can move into
it while no game runs. Your copy of the game may lie in this folder too.

Two games at once on this PC

Each needs a folder for its saves. Unpack this a second time into another folder,
and make an empty folder named drives in that one: the game started there keeps
its saves in it and does not disturb the first. It asks for your copy of the
game once more: choose default.xbe in the folder the first one uses. (Whoever
knows the settings can give HALO2_PORT_ROOT another folder instead.)

Map packs

The game's downloaded map packs work here too, from your own console. Make a folder
named content beside the maps folder of your copy. If you gave the game an image,
make it in the folder d of your saves instead (make d too where there is none). Put
each pack into it as a folder of its own, with all its files as they are. Then start
the game: the maps are in the list of a custom game. In a system link game everybody
needs the same pack.

Playing with others at home

System Link in the main menu finds other PCs on the same network that play this
version of the port. The firewall has to let the UDP ports 31000 to 31006 through
(and 31100 to 31106 for a second game on the same PC):
@FIREWALL@
The controls

Whoever presses first at the title is player one: with the keyboard and the mouse,
or with a gamepad, on which start opens the game. The others can join on the split
screen. A fourth gamepad plays for the player at the keyboard.

@CONTROLS@

Settings

The game speaks the language your PC does, where it has it, and has a window of
the largest size that fits. The port's settings change that and much more:
they are in the file settings.txt, which the first start makes beside your saves
("Where things are" names the folder). Open it in a text editor. It says what each
line does: take the # away from the front of a line, put your value behind the =,
save the file and start the game again. When the mouse is too slow, for example:

    HALO2_PORT_WINDOW_MOUSE = 2

The mouse stands for the gamepad's right stick, with the game's own help for it. To
aim with the mouse itself, as other PC games have it, and without that help:

    HALO2_PORT_WINDOW_MOUSE_AIM = 1

Your own keys are a line of that file too: a button of the gamepad (the table above
says what each one does), a colon and the key, with commas between:

    HALO2_PORT_WINDOW_MAP = lefttrigger:f, white:v, rightstick:mouseright

F throws the grenade now, V is the light and the right mouse button zooms. A button
you name has just the keys you give it, a key you give away is taken from the button
that had it, and all else stays as it is. Buttons work in the menus too, where A
chooses and B goes back. One that needs two keys is named twice: a:f, a:enter
One that is to be out of reach gets the word none: back:none

    The buttons    a, b, x, y, black, white, lefttrigger, righttrigger, start, back,
                   leftstick and rightstick (the sticks pressed), leftstickup,
                   leftstickdown, leftstickleft, leftstickright (move), the same
                   with rightstick (look), dpup, dpdown, dpleft, dpright (the
                   directions), walk
    The keys       a to z, 0 to 9, f1 to f12, space, enter, tab, lshift, rshift,
                   lctrl, rctrl, lalt, ralt, up, down, left, right, mouseleft,
                   mousemiddle, mouseright, mouse4, mouse5, wheelup, wheeldown,
                   none (no key)

When a key does not do what you wrote, log.txt says which part of the line the game
could not use, and names all the keys there are.

The picture has the shape of an old television, 4:3, as on a console that was told
nothing else, so a wide display has black bars at its sides. For the console's
wide picture, 16:9, which shows more of a level at the sides:

    HALO2_PORT_WIDESCREEN = 1

Two can play the campaign on one screen, as in the original game. Three or four can
as an experiment. The levels are made for two: where one has machines for two
alone, as in the seventh level's flight, players three and four wait until one of
the two gets out. No later level was played to its end by more than two. For four
players, a gamepad each or the keyboard for one of them:

    HALO2_PORT_CAMPAIGN_PLAYERS = 4

F11 or Alt and Enter switch to the full screen and back.

The list of all settings is port/docs/settings.md in the source.

The source

The port is free software under the GNU General Public License, version 3, which
is in LICENSE.txt. built-from.txt names the source it was made from. Faults and
questions can be told at @SOURCE@/issues
Whoever wants to help to try the port: by-hand.txt lists what only a person at a
real PC can see.
"""


def report_instructions(command):
    """Wrap the help paragraph for the player's page with this system's command."""
    return textwrap.fill(
        "To ask for help, " + command + " and send the file it leaves here, report.txt: which build this is, "
        "the settings you changed, what the last two games said, and the check's answer. Your name, your folders "
        "and network addresses are left out of it, and so is everything of the game's own files. Read it before "
        "you send it. Make it before you play twice more: the words of two games are kept.", width=82)


WINDOWS_PAGE = {
    "SYSTEM": "Windows", "START": "halo2-port.exe",
    "UNPACK": """\
1. Unpack the whole ZIP file into a folder of your own; nothing here runs from
   inside it. A folder that is not synced to the net is best.""",
    "START_MORE": """ If Windows asks whether to start a program
   it does not know, choose "More info" and then "Run anyway".""",
    "LEAVE": """\
The text window belongs to the game. Do not close it while the game runs: the game
would end at once. It closes by itself after the game, but when something went wrong
it stays and says what. (A start by play.cmd is the same, and keeps it open always.)
""",
    "CHECK": """\
Double-click check-pc.exe. In half a minute it says what this PC lacks and what to
do about it, and leaves the same in pc-check.txt.

""" + report_instructions("double-click " + WINDOWS_REPORT) + """

If a virus scanner takes the program away: this is a new program that few PCs
have, so a scanner may guess. Leave the scanner on. Before you take anything back
from its list, compare the ZIP file with the release page. In a command prompt

    certutil -hashfile "%USERPROFILE%\\Downloads\\NAME.zip" SHA256

shows its checksum (give the file's own name and place). If the release page has
another one, or none, delete the ZIP file and this folder. If it is the same, the
file is the one that was put there; that is no promise that it is safe, and the
choice is yours. The list is in Windows Security, under Protection history.""",
    "MUSIC": """\
The music needs a decoder that the editions of Windows with an N in their name do
not have: add the Media Feature Pack, one of Windows's optional features.
@FILMS@
""",
    "PLACES": """\
Your profiles, your saved games, the game's cache and the files copied from an
image, if you had them copied, are in the folder

    %LOCALAPPDATA%\\halo2-port

(type that into the address line of the file manager). In it, u has the profiles
and saved games: the folder to keep a copy of. d has the files copied from your
disc's image, if any. When you need room: the files cache000 to cache005 in z and n, 1.5 GB
together, are made again when you delete them. To remove everything, delete that
folder and this one.

To play from another copy of the game, or from an image that you moved, drop the
image or the folder on halo2-port.exe, or delete data-folder.txt in that folder, and
you are asked again.
""",
    "OLD_SAVES": """\

The first test version kept the saved games in a folder named drives beside its
play.cmd. Unpack this version near that one, in the same folder for example, and
the first start copies them. Or move that drives folder here, beside
halo2-port.exe: then they are used where they are.
""",
    "UPDATE": """
Double-click update.cmd. If Windows says that it cannot verify the publisher, choose
"Run" when you have the folder from this project's releases page, else "Cancel". The
file says which build this folder has and which one is the newest, and asks. If you
type yes, it fetches the newest and puts it in this folder, where your saves, settings
and map packs stay as they are. If an update was stopped in the middle, start
update.cmd again: it first puts the build from before back, without a question.
The game itself never looks for a newer build. You can do it by hand too:
""",
    "FIREWALL": """\
when Windows asks at the first start, allow private networks.
"""}
LINUX_PAGE = {
    "SYSTEM": "Linux", "START": "halo2-port",
    "UNPACK": """\
1. Unpack the whole file into your home folder. A USB stick or a disk shared
   with Windows may refuse to run programs.""",
    "START_MORE": """ If nothing happens, right-click play.sh and choose
   "Run as a Program" (other desktops say "Run" or "Execute").""",
    "LEAVE": "",
    "CHECK": """\
Right-click check-pc.sh and choose "Run as a Program", or type sh check-pc.sh in a
terminal in this folder. It says what this PC lacks and leaves the same in
pc-check.txt, which you can send to whoever helps you. After a game that ended with
a fault log.txt, the link beside play.sh, says why: that helps too, but it can hold
names of folders on this PC, so look before you send it. When the check ends with a
command to install something:

1. Open the program named Terminal (on some desktops Konsole or Console).
2. Copy one line of the command at a time. In a terminal, paste is
   Ctrl+Shift+V. Press Enter.
3. It asks for the password you log in with. Nothing shows while you type it, not
   even dots: type it and press Enter.
4. When it asks whether to go on, answer y and press Enter.
5. Start the game again.

""" + report_instructions('right-click make-report.sh and choose "Run as a Program",'),
    "MUSIC": """\
The music and the films need the system's decoder for them, libavcodec, in its
32-bit form. Without it the game plays, silent where the music is, and passes the
films over.
""",
    "PLACES": """\
Your profiles, your saved games, the game's cache, the files copied from an image,
if you had them copied, and log.txt, what the game said the last time, are in a
hidden folder of your home folder. Beside play.sh is a link to log.txt, and one to log-before.txt, the game
before that.

    .local/share/halo2-port

(in the file manager press Ctrl+H to see hidden folders). In it, u has the
profiles and saved games: the folder to keep a copy of. d has the files copied
from your disc's image, if any. When you need room: the files cache000 to cache005 in z and
n, 1.5 GB together, are made again when you delete them. To remove everything,
delete that folder and this one, and the entry in the desktop's menu, if you made
one: .local/share/applications/halo2-port.desktop

To play from another copy of the game, or from an image that you moved, delete
data-folder.txt in that folder, and you are asked again.

To put the game into the desktop's menu, type sh play.sh --menu in a terminal in
this folder. If you move the folder later, start the game once from its new place,
and the menu's entry starts it there too.
""",
    "OLD_SAVES": "", "UPDATE": "",
    "FIREWALL": """\
where one is on, type one of these in a terminal:

    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp
"""}


# what a Windows folder's page says of the films, by whether their decoder is in it
FILMS = {True: """\
The films play with the decoder beside the game: the two files whose names begin
with av. film-decoder.txt says what they are made from.""", False: """\
This folder has no decoder for the game's films, so the game passes them over."""}


def page(words, demo):
    text = PAGE_TEXT
    for name, value in dict(
            words, SOURCE=SOURCE,
            LINE="=" * len(text.split("\n")[0].replace("@SYSTEM@", words["SYSTEM"])),
            OPENING="\n".join(demo.OPENING_SCENE),
            CONTROLS="\n".join("    " + line for line in demo.controls_table()).replace(
                "(--walk for", "(HALO2_PORT_WINDOW_WALK for")).items():
        text = text.replace("@%s@" % name, value)
    left = re.search(r"@[A-Z_]+@", text)
    if left:
        raise Refused("the page for the player has no words for %s" % left.group(0))
    return text


# ---- what it was built from ----

class Commit:
    """the commit the tree is at, and what is changed in it since"""

    def __init__(self):
        def git(*words):
            try:
                q = subprocess.run(["git", "--no-optional-locks", "-c", "core.quotePath=false"] + list(words), cwd=str(ROOT),
                                   capture_output=True, text=True)
            except OSError:
                raise Refused("The folder names the commit it was built from, and git is not on this PC.")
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
    With --built this prevents the folder from claiming a newer source than the program."""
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


def folder_of_a_user(kind):
    """the usual paths to users' folders on the three systems, in one of the two encodings"""
    letters = "".join
    text = lambda words: letters(re.escape(c) + ("\\0" if kind == "utf-16-le" else "") for c in words)
    one = r"[A-Za-z0-9._-]" + (r"\0" if kind == "utf-16-le" else "")
    return re.compile(("(?:%s|%s|%s)(?:%s)+" % (text("/home/"), text("/Users/"), text(":\\Users\\"), one)).encode("latin-1"))


def as_word(name, kind):
    """Match a name ignoring ASCII case, with no adjacent ASCII letter, digit or underscore."""
    wide = rb"\0" if kind == "utf-16-le" else b""
    return re.compile(rb"(?<![A-Za-z0-9_]" + wide + rb")" + re.escape(name.encode(kind)) +
                      rb"(?![A-Za-z0-9_]" + wide + rb")", re.I)


def in_the_source(name):
    """whether the source has a name as a word of its own: then a program may have it from there"""
    word = as_word(name, "utf-8")
    return any(word.search(path.read_bytes()) for path in [ROOT / "LICENSE"] + [
        path for folder in BUILT_OF for path in sorted((ROOT / folder).rglob("*")) if path.is_file() and path.suffix != ".pyc"])


def machine_names():
    """Return the paths and names that identify the build machine or its user.
    The first dictionary holds full paths, the second user, home folder and host names.
    Both use descriptions as keys for error messages."""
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
                    in_a_path = re.search(rb"[/\\]" + (b"\0" if kind == "utf-16-le" else b"") +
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
    """Encode the player page, licence, build record and version with the target system's line endings."""
    texts = {PAGE: named(page(words, demo_module()), build),
             LICENCE: (ROOT / "LICENSE").read_text(encoding="utf-8"),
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
    """Encode play.cmd and include make-report.cmd when given the Windows PC check folder."""
    play = start.replace("\n", "\r\n").encode("utf-8")
    report = (folder / WINDOWS_REPORT).read_bytes() if folder is not None else None
    return play, report


def windows_files(program, check, listed, commit, command, films=None, build=None, scripts=None):
    """{name: (bytes, whether it is a program)} of a Windows PC's folder"""
    programs = [(WINDOWS_PROGRAM, stamped(program, commit.time)), (WINDOWS_CHECK, stamped(check, commit.time))]
    music = WINDOWS_PAGE["MUSIC"].replace("@FILMS@", FILMS[bool(films)])
    play, report = scripts if scripts is not None else windows_scripts(windows_start(build))
    files = {WINDOWS_START: (play, False), WINDOWS_UPDATE: (windows_update(), False)}
    files.update(encode_player_texts(dict(WINDOWS_PAGE, MUSIC=music), programs, commit, command, build, "\r\n"))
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
    if more or version > LINUX_VERSION:
        raise Refused("The Linux program does not start on a PC that has only the C library its system came with: it is linked "
                      "with %s. (port/link/docs/player_folder.md, \"What the folders need\")" % (
                          ", ".join(more) if more else "version 2.%d of it, and 2.%d is the newest that Ubuntu 22.04 and Debian 12 "
                          "both have" % (version, LINUX_VERSION)))
    files = encode_player_texts(LINUX_PAGE, [(LINUX_PROGRAM, program)], commit, command, build, "\n")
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
    """the folder and its archive beside it; older, unrelated files stay in the folder alone"""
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


def pc_check(folder):
    """the check of a Windows PC and the list for the eye, from the program that makes them"""
    q = subprocess.run([sys.executable, str(ROOT / "port" / "runtime" / "pc_check.py"), str(folder)], cwd=str(ROOT),
                       capture_output=True, text=True)
    if q.returncode:
        raise Refused("The check of the PC was not made (port/runtime/pc_check.py ended with status %d): %s" % (
            q.returncode, (q.stdout + q.stderr).strip()[-1500:]))
    return (folder / WINDOWS_CHECK).read_bytes(), (folder / BY_HAND).read_bytes()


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
    """Return the command to make the same player folder again, for built-from.txt.
    Leave out --built and the folder's location on this machine."""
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
        return windows_files(with_settings(program.read_bytes(), settings), *pc_check(out / "pc-check"), commit, command, films,
                             args.build_name, windows_scripts(start, out / "pc-check"))
    except FileNotFoundError as e:
        raise Refused("The build has not made %s, so no folder was made." % e.filename)


def make_folder(system, folder, files, commit):
    """The folder and the one file to hand on, unless a name of this machine is in them."""
    # (the folder's own name is in every name of the file to hand on)
    found = machine_in(dict(files, **{folder.name: (b"",)}), *machine_names())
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
