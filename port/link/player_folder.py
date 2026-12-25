#!/usr/bin/env python3
"""port/link/player_folder.py: makes the folder a player gets, one for each
system, from this tree in one command.

    python3 port/link/player_folder.py --windows DIR
    python3 port/link/player_folder.py --linux DIR
    python3 port/link/player_folder.py --windows DIR --linux OTHER

It builds the game with port/link.py (optimised, with the networking) and
writes DIR and, beside it, the same as one file to hand on: DIR.zip for
Windows, DIR.tar.gz for Linux, which keeps the marks of programs. In both:

- the game's program and its start file, which a double click starts. The
  first time the program asks for the player's own copy of the game
  (port/link/first_start.c);
- the program that says what a PC lacks;
- the page for the player, the text of the licence, and built-from.txt, which
  names the commit the folder was built from.

Nothing of the game's data is in it. Every file is looked through for what
names this machine or its user (the source's folder, the home folder, any
other user's folder, the user's name, the computer's), and a folder with one
of them in it is not made. Nor is one whose Linux program needs more of the
system than its C library, or a newer one than Ubuntu 22.04 and Debian 12
have: what else it uses it opens by name as it runs, and check-pc.sh says
which package brings it. Two builds of one state of the tree are the same,
byte for byte, wherever the tree lies: the files' dates are the commit's.

The start files are those of port/window/demo.py (play.cmd) and
port/runtime/linux/play.sh, with the part that finds the copy of the game
left to the program (WINDOWS_CHANGES, LINUX_CHANGES). What they choose for the
player they name in HALO2_PORT_FILE_FIRST: a player's own settings file goes
before those, as the environment does. play.sh also gets a last step that
keeps what the game says in a log beside it (LOGGED). Where one of the two
files has changed so that a part is not found, this says which.

    --set NAME=VALUE   a setting (port/README.md, "Settings") that the start
                       file gives the game where the player has set none
    --build-name TEXT  this build's name, such as "test build 5": the window's
                       title, the first line of log.txt, the page and
                       built-from.txt say it. The start file checks it too.
    --film-decoder DIR the decoder of the game's films for a Windows PC, as
                       port/library/film_decoder_build.sh left it in DIR (a
                       Linux PC has its own)
    --jobs N           compiles at once (all processors without it)
    --built DIR        takes the programs of build/port/DIR as they are
    -- OPTION ...      more options for port/link.py
"""

import argparse
import getpass
import gzip
import hashlib
import importlib.util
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
SOURCE = "https://github.com/kirklandsig/halo2-decompiled"
TAG = "player-folder"
LINK = ["--compiler", "clang", "--reuse", "--game-opt", "2", "--port-opt", "3", "--online-native", "--no-loops", "--short"]
WINDOWS_LINK = ["--windows", "--windows-library", "msvcrt"]
# the places whose changes make a build another one than the commit's, but for
# the pages and the tests there
BUILT_OF, NOT_BUILT = ("port", "src", "include"), re.compile(r"\.md$|_test[._]|(^|/)test\.py$|(^|/)__pycache__/")
PAGE, LICENCE, BUILT_FROM = "READ ME FIRST.txt", "LICENSE.txt", "built-from.txt"
WINDOWS_IMAGE = "image-msvcrt.exe"         # as the link names it
WINDOWS_PROGRAM, LINUX_PROGRAM = "halo2-port.exe", "halo2-port"
WINDOWS_CHECK, BY_HAND = "check-pc.exe", "by-hand.txt"
# what a Linux program may be linked with: both are of the C library's package, whose version is 2.35 on Ubuntu 22.04 and
# 2.36 on Debian 12
LINUX_LIBRARIES, LINUX_VERSION = {"libc.so.6", "libm.so.6"}, 35
# what a player wants and the program does not do by itself (play.sh sets
# more of its own): the largest window that fits the display among them
LINUX_SETTINGS = {"HALO2_PORT_WINDOW_COUNTS": "100", "HALO2_PORT_WINDOW_SCALE": "auto"}
WINDOWS_SETTINGS = {"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_WINDOW_COUNTS": "100",
                    "HALO2_PORT_WINDOW_SCALE": "auto", "HALO2_PORT_WINDOW_TITLE_RATE": "1"}


class Refused(Exception):
    """why no folder is made, a sentence for the one who asked for it"""


# ---- the start files ----

# (what is found, from its first line to its last, or several such pairs, of
# which the first that is there counts; what stands there then)
WINDOWS_CHANGES = [
    (("rem The game in its window on this PC: made by port/window/demo.py --windows-folder.", "rem is left as it is."),
     r'''rem The game in its window on this PC: made by port/link/player_folder.py.
rem A double click starts it. The first time the game asks for your copy of its
rem files, the image of your disc or a folder, and remembers it. Either can also be
rem dropped on this file, or in a command prompt: play.cmd C:\path\to\copy
rem A setting made before this file is started is left as it is.'''),
    (('if not defined DATA set "DATA=%HALO2_PORT_DRIVE_D%"', 'set "HALO2_PORT_DRIVE_D=%DATA%"'),
     r'''set "ASKED="
if defined DATA goto named
if defined HALO2_PORT_DRIVE_D goto known
if not exist "%HERE%\maps" goto ask
set "HALO2_PORT_FILE_FIRST=%HALO2_PORT_FILE_FIRST% HALO2_PORT_DRIVE_D"
set "DATA=%HERE%"
:named
rem a name typed with quotation marks may have them in it
set "DATA=%DATA:"=%"
if not defined DATA goto ask
rem the command interpreter's own calls end at about 250 letters and the game's do
rem not: a longer name goes to the game as it is
if "%DATA:~0,240%"=="%DATA%" for /f "delims=" %%I in ("%DATA%") do set "DATA=%%~fI"
rem the game takes the folder or the disc's image, or says what is wrong with it
rem and asks for another
set "ASKED=1"
set "HALO2_PORT_DRIVE_D=ask:%DATA%"
goto known
:ask
set "ASKED=1"
rem this file's own choices are named here: a settings file of yours goes before them
set "HALO2_PORT_FILE_FIRST=%HALO2_PORT_FILE_FIRST% HALO2_PORT_DRIVE_D"
set "HALO2_PORT_DRIVE_D=ask"
:known'''),
    (('if not defined HALO2_PORT_ROOT set "HALO2_PORT_ROOT=%HERE%\\drives"',) * 2,
     r'''rem The saves are the user's, in the folder for programs' data, so a newer version
rem finds them. With a folder named drives beside this file they are in that one:
rem two copies of the game that run at once on one PC need one each
if not defined HALO2_PORT_ROOT if exist "%HERE%\drives" set "HALO2_PORT_FILE_FIRST=%HALO2_PORT_FILE_FIRST% HALO2_PORT_ROOT"
if not defined HALO2_PORT_ROOT if exist "%HERE%\drives" set "HALO2_PORT_ROOT=%HERE%\drives"'''),
    (("echo Looking at your copy of the game's files; this takes a few seconds.",) * 2,
     r'''echo Looking at your copy of the game's files; this takes a few seconds. The first
echo time a small window asks for it. The files of a disc's image are then copied,
echo once, which takes some minutes: this window says how far it is.'''),
    (('set "HALO2_PORT_DATA_CHECK="',) * 2,
     r'''set "STATUS=%errorlevel%"
set "HALO2_PORT_DATA_CHECK="
if "%STATUS%"=="6" goto nocopy
rem A copy of the disc's files that did not come to its end: the program was ended in
rem the middle of it, by the player or by a fault
"%SystemRoot%\System32\find.exe" "port link: disc image:" < "%HERE%\log.txt" > nul
if errorlevel 1 goto copied
"%SystemRoot%\System32\find.exe" "port link: disc image: all files are copied" < "%HERE%\log.txt" > nul
if not errorlevel 1 goto copied
echo The copy of your disc's files was broken off before its end, so the game did not
echo start. Start this file again and choose the same image: what is there and whole is
echo kept, and the copy goes on behind it.
if "%STATUS%"=="1" goto done
if "%STATUS%"=="-1073741510" goto done
goto stopped
:copied
rem 0 and 1 are the look's own ends. After any other the game would not start either,
rem and what is said of a game that ended says why
if "%STATUS%"=="0" goto looked
if "%STATUS%"=="1" goto looked
:stopped
if exist "%HERE%\log-look.txt" del "%HERE%\log-look.txt"
chcp 65001 > nul
goto ended
:looked
rem the game has the copy's place written down now
if defined ASKED set "HALO2_PORT_DRIVE_D=ask"'''),
    (('if "%STATUS%"=="0" echo The game ended by itself.',) * 2,
     r''':ended
if "%STATUS%"=="0" echo The game ended by itself.'''),
    ((":nodata", "goto done"),
     r''':nocopy
echo The game needs your copy of its files, so it did not start. Start this file again
echo to be asked again: choose the image of your disc, or the file default.xbe in the
echo folder that holds the disc's files.
goto done'''),
    ((":nofolder", "goto done"), None), ((":nomaps", "goto done"), None), ((":itself", "goto done"), None)]

# (play.sh asks for the copy by itself: nothing in it is another one here)
LINUX_CHANGES = []


def changed(text, changes, name):
    """a start file's text with its changes made. Every part must be there
    once, or be as it is to be already; what a change takes out may be gone"""
    lines = text.split("\n")
    for places, new in changes:
        new = new.split("\n") if new else []
        if new and any(lines[i:i + len(new)] == new for i in range(len(lines))):
            continue
        for first, last in [places] if isinstance(places[0], str) else places:
            at = [i for i, line in enumerate(lines) if line == first]
            end = next((i for i in range(at[0], len(lines)) if lines[i] == last), None) if len(at) == 1 else None
            if end is not None:
                break
        if not at and not new:
            continue
        if end is None:
            raise Refused("%s has changed: the lines from \"%s\" to \"%s\" are not in it once, so the start file cannot be "
                          "made. Bring the list of changes in port/link/player_folder.py up to it." % (name, first, last))
        lines[at[0]:end + 1] = new
    return "\n".join(lines)


def demo_module():
    spec = importlib.util.spec_from_file_location("port_window_demo", ROOT / "port" / "window" / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    return demo


# in play.cmd's words on a program that is another build's: the saves are the user's here
DRIVES_THERE = ("echo profile and saves are in the folder \"drives\": move it there.\n",
                "echo profile and saves stay where they are.\n")

# in play.cmd's words on the way out of a game: the last line is the campaign's alone
WAY_OUT = ("echo In a game, press Escape first and leave by the last line of the menu that opens.\n",
           "echo In a game, press Escape first and leave by the menu that opens: by its last line in\n"
           "echo the campaign, by its first in a game of several players.\n")


def windows_start(demo, settings, build=None):
    text = demo.windows_texts(settings, build)[0].replace("\r\n", "\n")
    if build and DRIVES_THERE[0] not in text:
        raise Refused("The start file in port/window/demo.py has changed: its words on another build's program are not those "
                      "port/link/player_folder.py knows.")
    text = text.replace(*DRIVES_THERE).replace(*WAY_OUT)
    text = changed(text, WINDOWS_CHANGES, "The start file in port/window/demo.py")
    return text.replace(demo.WINDOWS_GUIDE + " has all the controls", PAGE + " has all the controls")


LINUX_RUN = '"$program"\nstatus=$?\n'
# Without a reader the game keeps the log itself. With one, give the game
# the foreground and its own exit status, and drain its lines even after
# the log is full or the reader has gone away.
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
	  ( trap '' XFSZ; ulimit -f 16384; cat 2> /dev/null > "$log" ) < "$pipe/log" &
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
'''


def linux_start(settings, build=None):
    text = (ROOT / "port" / "runtime" / "linux" / "play.sh").read_text()
    if build:
        if text.count("\nbuild=\n") != 1:
            raise Refused("port/runtime/linux/play.sh has changed: --build-name does not know where to put the name in it.")
        text = text.replace("\nbuild=\n", "\nbuild='%s'\n" % build)
    text = changed(text, LINUX_CHANGES, "port/runtime/linux/play.sh")
    if text.count(LINUX_RUN) != 1 or "\nchoose()\n" not in text or "\nsaves=" not in text:
        raise Refused("port/runtime/linux/play.sh has changed: the settings or the step that keeps the log cannot be found.")
    more = "".join("choose %s '%s'\n" % row for row in sorted(settings.items()))
    if more:
        # choose keeps the first value, so the folder's settings precede play.sh's defaults.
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
   From an image it copies its files once, 4 to 5 GB, in some minutes. (You can
   delete the image after that.) A folder is used where it is, and only read. The
   game's own copies and your saves take 2 GB beside that.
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
Closed in a level of the campaign, the game first saves it at its last checkpoint and
is gone some seconds later.
@LEAVE@
If it does not start

@CHECK@

The game needs a graphics card with a Vulkan driver for 32-bit programs, which the
card's current driver brings. Without one the processor draws, many times slower.
@MUSIC@
Where things are

@PLACES@
A newer version

Unpack it into a new folder, anywhere, and start it there. It finds your copy of
the game and your saved games by itself. Then you can delete this folder. (When
you made a folder named drives here, move it into the new one first.)
@OLD_SAVES@
Two games at once on this PC

Each needs a folder for its saves. Unpack this a second time into another folder,
and make an empty folder named drives in that one: the game started there keeps
its saves in it and does not disturb the first. It asks for your copy of the
game once more: choose default.xbe in the folder the first one uses. (Whoever
knows the settings can give HALO2_PORT_ROOT another folder instead.)

Playing with others at home

System Link in the main menu finds other PCs on the same network that play this
version of the port. The firewall has to let the UDP ports 31000 to 31006 through
(and 31100 to 31106 for a second game on the same PC):
@FIREWALL@
The controls

The keyboard and the mouse are player one, the first gamepad is player two. A
fourth gamepad is player one's too.

@CONTROLS@

Settings

The game speaks the language your PC does, where it has it, and has a window of
the largest size that fits. The port's settings change that and much more:
@SETTINGS@
port/README.md in the source has the list.

The source

The port is free software under the GNU General Public License, version 3, which
is in LICENSE.txt. built-from.txt names the source it was made from. Faults and
questions can be told at @SOURCE@/issues
Whoever wants to help to try the port: by-hand.txt lists what only a person at a
real PC can see.
"""

WINDOWS_PAGE = {
    "SYSTEM": "Windows", "START": "play.cmd",
    "UNPACK": """\
1. Unpack the whole ZIP file into a folder of your own; nothing here runs from
   inside it. A folder that is not synced to the net is best.""",
    "START_MORE": """ If Windows asks whether to start a program it does not
   know, choose "More info" and then "Run anyway".""",
    "LEAVE": """\
The text window belongs to the game. Do not close it while the game runs: the game
would end at once.
""",
    "CHECK": """\
Double-click check-pc.exe. In half a minute it says what this PC lacks and what to
do about it, and leaves the same in pc-check.txt.

To ask for help, double-click make-report.cmd and send the file it leaves here,
report.txt: which build this is, the settings you changed, what the last two games
said, and the check's answer. Your name, your folders and network addresses are
left out of it, and so is everything of the game's own files. Read it before you
send it. Make it before you play twice more: the words of two games are kept.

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
Your profiles, your saved games, the files copied from an image and the game's
cache are in the folder

    %LOCALAPPDATA%\\halo2-port

(type that into the address line of the file manager). In it, u has the profiles
and saved games: the folder to keep a copy of. d has the files copied from your
disc's image. When you need room: the files cache000 to cache005 in z and n, 1.5 GB
together, are made again when you delete them. To remove everything, delete that
folder and this one.

To play from another copy of the game, drop its image or its folder on play.cmd,
or delete data-folder.txt in that folder, and you are asked again.
""",
    "OLD_SAVES": """\

The first test version kept the saved games in a folder named drives beside its
play.cmd. Unpack this version near that one, in the same folder for example, and
the first start copies them. Or move that drives folder here, beside this
play.cmd: then they are used where they are.
""",
    "FIREWALL": """\
when Windows asks at the first start, allow private networks.
""",
    "SETTINGS": """\
they are in the file settings.txt, which the first start makes beside your saves
("Where things are" names the folder). Open it in a text editor. It says what each
line does: take the # away from the front of a line, put your value behind the =,
save the file and start the game again. When the mouse is too slow, for example:

    HALO2_PORT_WINDOW_MOUSE = 2

The mouse stands for the gamepad's right stick, with the game's own help for it. To
aim with the mouse itself, as other PC games have it, and without that help:

    HALO2_PORT_WINDOW_MOUSE_AIM = 1

F11 or Alt and Enter switch to the full screen and back.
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

To ask for help, right-click make-report.sh and choose "Run as a Program", and
send the file it leaves here, report.txt: which build this is, the settings you
changed, what the last two games said, and the check's answer. Your name, your
folders and network addresses are left out of it, and so is everything of the
game's own files. Read it before you send it. Make it before you play twice more:
the words of two games are kept.""",
    "MUSIC": """\
The music and the films need the system's decoder for them, libavcodec, in its
32-bit form. Without it the game plays, silent where the music is, and passes the
films over.
""",
    "PLACES": """\
Your profiles, your saved games, the files copied from an image, the game's cache
and log.txt, what the game said the last time, are in a hidden folder of your home
folder. Beside play.sh is a link to log.txt, and one to log-before.txt, the game
before that.

    .local/share/halo2-port

(in the file manager press Ctrl+H to see hidden folders). In it, u has the
profiles and saved games: the folder to keep a copy of. d has the files copied
from your disc's image. When you need room: the files cache000 to cache005 in z and
n, 1.5 GB together, are made again when you delete them. To remove everything,
delete that folder and this one, and the entry in the desktop's menu, if you made
one: .local/share/applications/halo2-port.desktop

To play from another copy of the game, delete data-folder.txt in that folder, and
you are asked again.

To put the game into the desktop's menu, type sh play.sh --menu in a terminal in
this folder. If you move the folder later, start the game once from its new place,
and the menu's entry starts it there too.
""",
    "OLD_SAVES": "",
    "FIREWALL": """\
where one is on, type one of these in a terminal:

    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp
""",
    "SETTINGS": """\
they are in the file settings.txt, which the first start makes beside your saves
("Where things are" names the folder). Open it in a text editor. It says what each
line does: take the # away from the front of a line, put your value behind the =,
save the file and start the game again. When the mouse is too slow, for example:

    HALO2_PORT_WINDOW_MOUSE = 2

The mouse stands for the gamepad's right stick, with the game's own help for it. To
aim with the mouse itself, as other PC games have it, and without that help:

    HALO2_PORT_WINDOW_MOUSE_AIM = 1

F11 or Alt and Enter switch to the full screen and back.
"""}


# what a Windows folder's page says of the films, by whether their decoder is in it
FILMS = {True: """\
The films play with the decoder beside the game: the two files whose names begin
with av. film-decoder.txt says what they are made from.""", False: """\
This folder has no decoder for the game's films, so the game passes them over."""}


def page(words, demo):
    text = PAGE_TEXT
    for name, value in dict(words, SOURCE=SOURCE, LINE="=" * len(text.split("\n")[0].replace("@SYSTEM@", words["SYSTEM"])), OPENING="\n".join(demo.OPENING_SCENE), CONTROLS="\n".join(
            "    " + line for line in demo.controls_table()).replace("(--walk for", "(HALO2_PORT_WINDOW_WALK for")).items():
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


def built_from(commit, command, programs):
    day = time.strftime("%Y-%m-%d", time.gmtime(commit.time))
    lines = ["What this folder was built from", "===============================", "",
             "The source is at", "", "    " + SOURCE, "", "and this is its commit", "",
             "    %s of %s" % (commit.name, day), ""]
    if commit.changes:
        lines += ["with changes since then that are in no commit, so this is a build to try and not", "one to hand on:", ""] + \
            ["    " + name for name in commit.changes[:20]] + \
            (["    and %d more" % (len(commit.changes) - 20)] if len(commit.changes) > 20 else []) + [""]
    lines += ["To make the same folder, byte for byte, with the same tools (port/README.md lists", "them), in a clone of the "
              "source:", "", "    git checkout " + commit.name, "    " + command, "",
              "The programs in it, with the SHA-256 of each:", ""]
    lines += ["    %s  %s" % (hashlib.sha256(data).hexdigest(), name) for name, data in programs]
    try:
        clang = subprocess.run(["clang", "--version"], capture_output=True, text=True).stdout.split("\n")[0].strip()
    except OSError:
        clang = ""
    return "\n".join(lines + (["", "The compiler was: " + clang] if clang else []) + [""])


# ---- the folder ----

def stamped(image, when):
    """a Windows program with the commit's time where the linker wrote its own"""
    at = struct.unpack_from("<I", image, 0x3c)[0] if image[:2] == b"MZ" and len(image) > 0x40 else len(image)
    if image[at:at + 4] != b"PE\0\0":
        raise Refused("The link's program for Windows is none.")
    return image[:at + 8] + struct.pack("<I", when & 0xffffffff) + image[at + 12:]


def settled(image):
    """a Linux program without what follows from the place it was built in:
    its build number, which the linker works out from the debugger's part too,
    is one of the program alone, and the sum of the file for a debugger,
    which a player does not get, is 0"""
    if image[:5] != b"\x7fELF\x01" or image[18:20] != b"\x03\x00" or len(image) < 52:
        raise Refused("The link's program for Linux is no 32-bit program.")
    at, size, count, names = struct.unpack_from("<I", image, 0x20)[0], *struct.unpack_from("<3H", image, 0x2e)
    image, number = bytearray(image), None
    sections = [struct.unpack_from("<10I", image, at + i * size) for i in range(count)]
    for name, _, _, _, place, length, _, _, _, _ in sections:
        start = sections[names][4] + name
        name = bytes(image[start:image.index(b"\0", start)])
        if name == b".note.gnu.build-id":
            number = slice(place + 16, place + length)
            image[number] = bytes(length - 16)
        elif name == b".gnu_debuglink":
            image[place + length - 4:place + length] = bytes(4)
    if number:
        image[number] = hashlib.sha256(image).digest()[:number.stop - number.start]
    return bytes(image)


def linux_needs(image):
    """(the libraries a Linux program is linked with, the newest version 2.N of the C library it asks for)"""
    at, size, count = struct.unpack_from("<I", image, 0x20)[0], *struct.unpack_from("<2H", image, 0x2e)
    sections = [struct.unpack_from("<10I", image, at + i * size) for i in range(count)]
    libraries, versions = set(), {0}
    for _, kind, _, _, place, length, link, _, _, _ in sections:
        if kind != 6:                                            # the loader's list
            continue
        names = image[sections[link][4]:sections[link][4] + sections[link][5]]
        versions |= {int(v) for v in re.findall(rb"\0GLIBC_2\.(\d+)", names)}
        libraries |= {names[value:names.index(b"\0", value)].decode() for tag, value in
                      struct.iter_unpack("<II", image[place:place + length]) if tag == 1}
    return libraries, max(versions)


def folder_of_a_user(kind):
    """any user's folder, as the three systems have them, in one of the two encodings"""
    letters = "".join
    text = lambda words: letters(re.escape(c) + ("\\0" if kind == "utf-16-le" else "") for c in words)
    one = r"[A-Za-z0-9._-]" + (r"\0" if kind == "utf-16-le" else "")
    return re.compile(("(?:%s|%s|%s)(?:%s)+" % (text("/home/"), text("/Users/"), text(":\\Users\\"), one)).encode("latin-1"))


def as_word(name, kind):
    """a name with no letter or digit at either side of it, in letters of any case"""
    wide = rb"\0" if kind == "utf-16-le" else b""
    return re.compile(rb"(?<![A-Za-z0-9_]" + wide + rb")" + re.escape(name.encode(kind)) + rb"(?![A-Za-z0-9_]" + wide + rb")", re.I)


def in_the_source(name):
    """whether the source has a name as a word of its own: then a program may have it from there"""
    word = as_word(name, "utf-8")
    return any(word.search(path.read_bytes()) for path in [ROOT / "LICENSE"] + [
        path for folder in BUILT_OF for path in sorted((ROOT / folder).rglob("*")) if path.is_file() and path.suffix != ".pyc"])


def machine_names():
    """({what a place of this machine is: its name}, {what a name is: the name})"""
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
    """What names this machine or its user in a folder's files: [(the file, what it is)]. files: {name: (bytes, ...)};
    the files' own names count too. A name that is a word of the source (a user can be called port, or root) counts
    only as a folder's name, between two of the marks that part folders."""
    found = set()
    for file, (data, *_) in files.items():
        data = file.encode("utf-8") + b"\n" + data
        for kind in ("utf-8", "utf-16-le"):
            found |= {(file, what) for what, place in places.items() if re.search(
                re.escape(place.encode(kind)) + rb"(?![A-Za-z0-9_])", data, re.I)}
            for what, name in names.items():
                if as_word(name, kind).search(data):
                    in_a_path = re.search(rb"[/\\]" + (b"\0" if kind == "utf-16-le" else b"") + re.escape(name.encode(kind)) + rb"[/\\]", data, re.I)
                    if in_a_path or not known(name):
                        found.add((file, what))
            if folder_of_a_user(kind).search(data):
                found.add((file, "a user's folder"))
    return sorted(found)


def report_files(folder):
    """what makes the one file to send on Windows, from the program that makes the check of the PC"""
    return {name: (folder / name).read_bytes() for name in ("make-report.cmd",)}


def version_file(commit):
    """version.txt, with which that file begins (port/runtime/build_version.py)"""
    spec = importlib.util.spec_from_file_location("port_build_version", ROOT / "port" / "runtime" / "build_version.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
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


def windows_files(program, check, listed, settings, commit, command, films=None, build=None, report=None):
    """{name: (bytes, whether it is a program)} of a Windows PC's folder"""
    demo = demo_module()
    programs = [(WINDOWS_PROGRAM, stamped(program, commit.time)), (WINDOWS_CHECK, stamped(check, commit.time))]
    music = WINDOWS_PAGE["MUSIC"].replace("@FILMS@", FILMS[bool(films)])
    texts = {demo.WINDOWS_START: windows_start(demo, dict(WINDOWS_SETTINGS, **settings), build),
             PAGE: named(page(dict(WINDOWS_PAGE, MUSIC=music), demo), build),
             LICENCE: (ROOT / "LICENSE").read_text(encoding="utf-8"), BUILT_FROM: named(built_from(commit, command, programs), build)}
    texts.update([version_file(commit)])
    files = {name: (text.replace("\n", "\r\n").encode("utf-8"), False) for name, text in texts.items()}
    files[BY_HAND] = (listed, False)
    files.update((file, (data, False)) for file, data in (report or {}).items())
    launcher = getattr(demo, "WINDOWS_LAUNCHER", None)           # the folder as RecompLauncher installs it (port/window/README.md)
    if launcher is not None and launcher.is_file():
        files[launcher.name] = (launcher.read_bytes(), False)
    files.update((name, (data, True)) for name, data in programs)
    files.update(films or {})
    return files


def linux_files(program, settings, commit, command, build=None):
    program = settled(program)
    libraries, version = linux_needs(program)
    more = sorted(libraries - LINUX_LIBRARIES)
    if more or version > LINUX_VERSION:
        raise Refused("The Linux program does not start on a PC that has only the C library its system came with: it is linked "
                      "with %s. (port/link/README.md, \"What the folders need\")" % (
                          ", ".join(more) if more else "version 2.%d of it, and 2.%d is the newest that Ubuntu 22.04 and Debian 12 "
                          "both have" % (version, LINUX_VERSION)))
    texts = {PAGE: named(page(LINUX_PAGE, demo_module()), build), LICENCE: (ROOT / "LICENSE").read_text(encoding="utf-8"),
             BUILT_FROM: named(built_from(commit, command, [(LINUX_PROGRAM, program)]), build)}
    texts.update([version_file(commit)])
    files = {name: (text.encode("utf-8"), False) for name, text in texts.items()}
    files["play.sh"] = (linux_start(dict(LINUX_SETTINGS, **settings), build).encode("utf-8"), True)
    for name, runs in (("check-pc.sh", True), ("make-report.sh", True), (BY_HAND, False)):
        files[name] = ((ROOT / "port" / "runtime" / "linux" / name).read_bytes(), runs)
    files[LINUX_PROGRAM] = (program, True)
    return files


def archive_name(folder, system):
    return folder.with_name(folder.name + (".zip" if system == "windows" else ".tar.gz"))


def write(folder, files, system, when):
    """the folder, and the same as one file beside it"""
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
                info.compress_type, info.create_system, info.external_attr = zipfile.ZIP_DEFLATED, 3, 0o100644 << 16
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
    """the build's name, as port/window/demo.py takes it"""
    if name is not None and not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 .()-]{0,39}", name):
        raise Refused("--build-name is up to 40 letters, digits, spaces, points and hyphens.")
    return name


def settings_of(words):
    settings = {}
    for word in words:
        name, _, value = word.partition("=")
        if not re.fullmatch(r"HALO2_PORT_[A-Z0-9_]+", name) or not re.fullmatch(r"[A-Za-z0-9 .,:;/_+()%#=-]+", value):
            raise Refused("--set takes HALO2_PORT_NAME=VALUE, the value in letters, digits, spaces and . , : ; / _ + ( ) "
                          "%% # = - (not %s)." % word)
        settings[name] = value
    return settings


def main():
    words = sys.argv[1:]
    more = words[words.index("--") + 1:] if "--" in words else []
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog="-- OPTION ...: more options for port/link.py")
    ap.add_argument("--windows", metavar="DIR", help="the folder for a Windows PC; DIR.zip is the same as one file")
    ap.add_argument("--linux", metavar="DIR", help="the folder for a Linux PC; DIR.tar.gz is the same as one file")
    ap.add_argument("--set", metavar="NAME=VALUE", action="append", default=[], help="a setting the start file gives the game")
    ap.add_argument("--build-name", metavar="TEXT", help="this build's name, such as \"test build 5\"")
    ap.add_argument("--film-decoder", metavar="DIR", help="for --windows: the films' decoder, from port/library/film_decoder_build.sh")
    ap.add_argument("--jobs", type=int, default=0, help="compiles at once (0: as many as the PC has processors)")
    ap.add_argument("--built", metavar="TAG", help="no build: the programs that lie in build/port/TAG")
    ap.add_argument("--dry-run", action="store_true", help="says what would be done")
    args = ap.parse_args(words[:len(words) - len(more) - 1] if "--" in words else words)
    asked = [(system, pathlib.Path(os.path.abspath(folder))) for system, folder in
             (("windows", args.windows), ("linux", args.linux)) if folder]
    if not asked or len({folder for _, folder in asked}) != len(asked):
        ap.error("--windows DIR, --linux DIR or both, each with a folder of its own")
    if args.film_decoder and not args.windows:
        ap.error("--film-decoder goes with --windows: a Linux PC has a decoder of its own")
    if args.built and more:
        ap.error("--built takes the programs as they are, so it goes with no option for port/link.py")
    try:
        build = build_name_of(args.build_name)
    except Refused as e:
        ap.error(str(e))
    systems = [system for system, _ in asked]
    out = ROOT / "build" / "port" / (args.built or TAG)
    link = [sys.executable, "port/link.py", "--tag", TAG, "--jobs", str(args.jobs)] + LINK + \
        (WINDOWS_LINK if "windows" in systems else []) + (["--define", 'PORT_BUILD_NAME="%s"' % build] if build else []) + more
    try:
        settings = settings_of(args.set)
        commit = Commit()
        # the same command again: without the folder's place on this machine
        command = " ".join(["python3 port/link/player_folder.py"] + ["--%s FOLDER%s" % (s, "-" + s if len(asked) > 1 else "")
                                                                      for s in systems] +
                           ["--set '%s=%s'" % pair for pair in sorted(settings.items())] + ["--film-decoder DECODER"] * bool(args.film_decoder) +
                           ["--build-name '%s'" % build] * bool(build) + (["--"] + more if more else []))
        demo = demo_module()
        windows_start(demo, settings, build), linux_start(settings, build)  # a changed start file is said before the build
        films = films_of(demo, args.film_decoder)
        for system, folder in asked:
            print("player folder: for %s, %s and %s" % (system.capitalize(), folder, archive_name(folder, system).name))
        if not args.built:
            print("  command: " + " ".join(link))
        if args.dry_run:
            return 0
        sys.stdout.flush()
        if not args.built:
            status = subprocess.run(link, cwd=str(ROOT)).returncode
            if status:
                raise Refused("The build ended with status %d (its lines above say why), so no folder was made." % status)
        for system, folder in asked:
            try:
                if system == "windows":
                    files = windows_files((out / "windows" / WINDOWS_IMAGE).read_bytes(), *pc_check(out / "pc-check"),
                                          settings, commit, command, films, build, report_files(out / "pc-check"))
                else:
                    files = linux_files((out / "image-run.elf").read_bytes(), settings, commit, command, build)
            except FileNotFoundError as e:
                raise Refused("The build has not made %s, so no folder was made." % e.filename)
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
        if commit.changes:
            print("  built from commit %s with %d changed files, which built-from.txt lists: a build to try. Commit them "
                  "before you hand one on" % (commit.name[:12], len(commit.changes)))
    except (Refused, OSError) as e:
        print("player_folder.py: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
