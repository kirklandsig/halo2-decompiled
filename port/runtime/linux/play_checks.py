"""port/runtime/linux/play_checks.py tests how play.sh starts the game.

Start with play_checks for the list of cases. Play uses folder.py to make a
player's folder. A script in place of the game records the settings it gets.
alone_checks builds a small program with the port's runtime to test what
happens when the player starts the program directly.
"""

import concurrent.futures
import os
import re
import select
import shutil
import subprocess
import sys
import textwrap
import time

from older_linux_checks import with_runtime
from stand_ins import ELF_32, OUT, SCRIPTS, script

# the settings play.sh chooses where the player has not
PLAY_SETTINGS = {"HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_NEEDED": "1", "HALO2_PORT_WINDOW_TITLE_RATE": "1",
                 "HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SOUND_OUTPUT": "auto"}
# Exit statuses that send the player to check-pc.sh.
CANNOT_EXECUTE = 126
COMMAND_NOT_FOUND = 127
NO_WINDOW = 4


class Play:
    """a player's folder made by folder.py, their copy of the game and their
    home, all under names that a careless script trips over

    number names the folder that holds all of it. Each Play of a shell needs
    a number of its own, since the situations run at the same time.
    """

    def __init__(self, shell, number, build=None):
        self.build = build
        self.shell, self.base = shell, OUT / shell / ("play-%02d" % number)
        self.folder, self.copy, self.home = self.base / "a \"b\" $c `d` 100% \\e '\u0418'", self.base / "my copy", self.base / "home"
        self.started, self.shown, self.tools = self.base / "started.txt", self.base / "shown.txt", self.base / "bin"
        (self.copy / "maps").mkdir(parents=True)
        self.home.mkdir()
        program = self.base / "image-run.elf"
        program.write_bytes(ELF_32 + (b"\0port build: %s\n\0" % build.encode() if build else b""))
        made = subprocess.run([sys.executable, str(SCRIPTS / "folder.py"), str(self.folder), str(program)],
                              capture_output=True, text=True)
        self.made = made.returncode == 0 and sorted(p.name for p in self.folder.iterdir()) == [
            "READ ME FIRST.txt", "check-pc.sh", "halo2-port", "make-report.sh", "play.sh", "version.txt"] \
            and all(os.access(p, os.X_OK) for p in self.folder.iterdir() if p.suffix != ".txt")
        self.game()
        self.window("exit 1")

    def game(self, status=0, build=None, log=None):
        """Install a stand-in that records the game's settings and exits with status.
        It uses build if supplied and nonempty, or the folder's build otherwise.
        If log has lines, the stand-in renames the previous nonempty log before
        writing the new one, as the game does.
        """
        name = build or self.build
        keeps = "cd \"$HOME/.local/share/halo2-port\" || exit 1\n[ ! -s log.txt ] || mv -f log.txt log-before.txt\n" \
                "cat > log.txt << 'END'\n%s\nEND\n" % "\n".join(log) if log else ""
        script(self.folder / "halo2-port", ("# port build: %s\n" % name if name else "") +
               "env | grep '^HALO2_PORT_' | sort > \"$PORT_TEST_STARTED\"\n%sexit %d\n" % (keeps, status))

    def window(self, asked, before="true"):
        """Install a stand-in for zenity that handles file selection and records messages.
        It runs the command in asked for file selection.
        It runs the command in before before it records a message.
        """
        script(self.tools / "zenity", "case $1 in --file-selection) %s ;; esac\n%s\n{ printf '%%s\\n' \"$@\"; cat; } > \"$PORT_TEST_SHOWN\"\n"
               % (asked, before))

    def read_settings(self):
        """Return the settings the game recorded, or None if it left no file."""
        if not self.started.exists():
            return None
        return dict(row.split("=", 1) for row in self.started.read_text().splitlines())

    def start(self, *words, errors=subprocess.PIPE, command=None, **settings):
        """Start play.sh with words as its arguments and return self, which then holds the result.
        settings are added to the environment. command replaces the shell and play.sh.
        errors is where the standard error goes. said is empty unless it is a pipe.
        status, output and said are the exit status, the standard output and the standard error.
        settings are those the game recorded, or None. given are those passed here.
        window_text is what the message window was given. shown_at_exit tells whether
        the window had appeared when play.sh ended.
        """
        for file in (self.started, self.shown):
            if file.exists():
                file.unlink()
        env = {"HOME": str(self.home), "PATH": "%s:/usr/bin:/bin" % self.tools, "PORT_TEST_STARTED": str(self.started),
               "PORT_TEST_SHOWN": str(self.shown), "LANG": "C.UTF-8", "DISPLAY": ":port-test"}
        # The pipe lets the test wait for the message window even when play.sh
        # exits without waiting for it. Record whether the window has appeared
        # when play.sh exits. Then close our write end and wait up to 60 seconds
        # for the last process that inherits it to close its end.
        open_until, kept_open = os.pipe()
        p = subprocess.run((command or [shutil.which(self.shell), str(self.folder / "play.sh")]) + list(words),
                           env=dict(env, **settings), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=errors, text=True,
                           cwd=str(self.base), timeout=60, pass_fds=(kept_open,))
        self.shown_at_exit = self.shown.exists()
        os.close(kept_open)
        select.select([open_until], [], [], 60)
        os.close(open_until)
        self.status, self.said, self.output, self.given = p.returncode, p.stderr or "", p.stdout, settings
        self.window_text = self.shown.read_text() if self.shown.exists() else ""
        self.settings = self.read_settings()
        return self

    def plays(self, copy="ask", named=False, **more):
        """Return True if the game receives the expected path and settings.
        COPY is the value for HALO2_PORT_DRIVE_D (port/link/first_start.c).
        HALO2_PORT_FILE_FIRST keeps its original names and adds the names of
        the settings the launcher chooses. Add HALO2_PORT_DRIVE_D unless the
        player names the path on the command line (NAMED) or supplies a
        nonempty value in the environment. MORE overrides the expected values.
        """
        chosen = ([] if named or self.given.get("HALO2_PORT_DRIVE_D") else ["HALO2_PORT_DRIVE_D"]) + [
            name for name in PLAY_SETTINGS if not self.given.get(name)]
        first = ([self.given["HALO2_PORT_FILE_FIRST"]] if self.given.get("HALO2_PORT_FILE_FIRST") else []) + chosen
        return self.settings == dict(dict(PLAY_SETTINGS, HALO2_PORT_DRIVE_D=str(copy), HALO2_PORT_FILE_FIRST=" ".join(first)), **more)

    def given_copy(self, copy=None, **more):
        """Return True if the game receives the path passed to play.sh
        with the ask: prefix and the settings that plays expects for a
        path the player supplies. The default path is self.copy.
        """
        return self.plays("ask:%s" % (copy or self.copy), True, **more)

    def file(self, text, name=".local/share/halo2-port/settings.txt"):
        """the player's settings file; no TEXT: delete the existing file"""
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


class Checks(list):
    """Collect pairs of check descriptions and results.
    For a failed check, add the exit status, settings and the ends of the
    error and window messages to the description.
    """

    def __call__(self, what, good, play):
        self.append((what if good else "%s (status %s, settings %s, %r, %r)" % (
            what, play.status, play.settings, play.said[-300:], play.window_text[-300:]), good))


def start_checks(shell):
    """how the program is started: with which copy of the game, which settings and which status"""
    check = Checks()
    play = Play(shell, 1)
    check.append(("folder.py puts the program, its three scripts and two texts in a folder", play.made))
    asked = subprocess.run([sys.executable, str(SCRIPTS / "folder.py")], capture_output=True, text=True)
    check.append(("folder.py without words says how it is called", asked.returncode == 2 and "folder.py FOLDER PROGRAM" in asked.stderr))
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
    return check


def status_checks(shell):
    """what follows an end of the game that the check of the PC can explain"""
    check = Checks()
    play = Play(shell, 10)
    report = play.folder / "pc-check.txt"
    for status in (CANNOT_EXECUTE, COMMAND_NOT_FOUND, NO_WINDOW):
        play.game(status)
        play.start()
        check("status %d: the check of the PC says why" % status, play.status == status and report.exists() and
              "What check-pc.sh found on this PC" in play.output, play)
        # (the program was started last by the check, with the copy of last time: none, so the saves' folder)
        check("status %d: and the check does not ask for the copy" % status,
              "ask" not in (play.settings or {}).get("HALO2_PORT_DRIVE_D", "ask"), play)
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
    by_force = "The game was ended by force. If that was not you, the PC most likely had no memory left"
    stood_still = "The game had shown no new picture for a while when it was ended."
    play.game(137)
    check("status 137, a game that the system killed: the start file says so", play.start().status == 137 and
          play.said.startswith(by_force) and not report.exists(), play)
    check("and with no terminal it is a message window", play.start(errors=subprocess.DEVNULL).status == 137 and
          "--text=" + by_force in play.window_text, play)
    stopped, again = "port link: no new picture for 10 s", "port link: a new picture again, after 12 s"
    for status, ended in ((130, "by Ctrl+C"), (5, "by a request to end"), (137, "by force")):
        play.game(status, log=[stopped, again, stopped])
        check("a game whose pictures had stopped, ended %s: the start file says so" % ended, play.start().status == status and
              play.said.startswith(stood_still), play)
        play.game(status, log=[stopped, again])
        check("and nothing of it where they had come again", play.start().status == status and
              (play.said.startswith(by_force) if status == 137 else not play.said), play)
    log.write_text(stopped + "\n")
    play.game(137)
    check("nor by the last game's log, where this one kept none", play.start().status == 137 and play.said.startswith(by_force), play)
    log.unlink()
    # the desktop asks the start file to end too, as systemd does with all of a start when one of its programs lacked memory
    script(play.folder / "halo2-port", "kill -TERM $PPID\nkill -KILL $$\n")
    apart = play.base / "apart.txt"
    script(play.tools / "systemd-run", "while case $1 in --*) ;; *) false ;; esac; do shift; done\necho \"$1\" >> '%s'\nexec \"$@\"\n" % apart)
    check("and so it is when the start file was asked to end with the game: the window is in a group of its own",
          play.start(errors=subprocess.DEVNULL).status == 137 and "--text=" + by_force in play.window_text and
          apart.read_text() == "true\nzenity\n", play)
    script(play.tools / "systemd-run", "exit 1\n")
    check("and with no such groups on this PC, a window like any other",
          play.start(errors=subprocess.DEVNULL).status == 137 and "--text=" + by_force in play.window_text, play)
    return check


# what a game's log has of each thing that the message after it tells: (what, the log's lines, the message's)
AFTER = (
    ("no way to the speakers", ["sound: auto output: silence, as no way to the speakers opened: check-pc, beside the program, says "
                                "what is missing"],
     ["The game had no sound as it ended:", "auto output: silence, as no way to the speakers opened: check-pc, beside the "
      "program, says what is missing"]),
    ("a sound device that went and did not come back",
     ["sound: pulse output: no sound device now, silence until one opens. Plug one in",
      "sound: pulse output: a sound device opened, playing on it",
      "sound: pulse output: no sound device now, silence until one opens. Plug one in"],
     ["The game had no sound as it ended:", "pulse output: no sound device now, silence until one opens. Plug one in"]),
    ("no decoder for the music", ["sound: music: the game's music is silent: the 32-bit libavcodec is not installed. Install it"],
     ["The game had no music:", "the game's music is silent: the 32-bit libavcodec is not installed. Install it"]),
    ("map packs that are not whole", ["port runtime: map packs: 3 found with 4 maps, 2 of them good.",
                                      "port runtime: map packs: fault: pack 1: the file of one of its maps is missing. The folder: /a b/one",
                                      "port runtime: map packs: fault: pack 3: there is no patch.lvl in it. The folder: /a b/three",
                                      "port runtime: map packs: pack 1: patch.lvl has 185340 bytes"],
     ["What is wrong with your map packs:", "pack 1: the file of one of its maps is missing. The folder: /a b/one",
      "pack 3: there is no patch.lvl in it. The folder: /a b/three"]),
    ("lines of the settings file", ["port runtime: settings: /a b/settings.txt, line %d: 9 is not one of 0, 1" % n for n in range(1, 8)],
     ["What the game could not use of your settings file:"] +
     ["/a b/settings.txt, line %d: 9 is not one of 0, 1" % n for n in range(1, 6)] + ["and 2 more in the game's log"]),
    ("an own key", ["port window: map: \"lefttriger:f\" is left out: the part before the colon is no button of the gamepad."],
     ["What it could not use of your own keys in that file:",
      "\"lefttriger:f\" is left out: the part before the colon is no button of the gamepad."]),
    ("a file of keys", ["port window: map: the file /a b/keys.txt cannot be read, so its keys do not count."],
     ["What was wrong with your file of keys:", "the file /a b/keys.txt cannot be read, so its keys do not count."]),
)
# what 720 pixels hold above the message's button: 30 lines of 75 letters (after_game in play.sh)
SMALL_DISPLAY_LINES, SMALL_DISPLAY_LETTERS = 30, 75
GOOD_GAME = ["port runtime: this game's settings: HALO2_PORT_GRAPHICS=vulkan", "graphics: Vulkan backend on (a card)",
             "port runtime: map packs: 1 found with 1 map, 1 of them good.",
             "sound: pulse output: no sound device now, silence until one opens. Plug one in",
             "sound: pulse output: a sound device opened, playing on it",
             "port window: map: no key is left for white, since other buttons were given theirs"]


def after_checks(shell):
    """Check that play.sh shows one message about problems the player can fix
    for the next game. It stays quiet when the player can read the terminal,
    HALO2_PORT_FILE_FIRST omits HALO2_PORT_WINDOW, or the game reports its own crash.
    """
    check = Checks()
    play = Play(shell, 13)
    log = play.home / ".local/share/halo2-port/log.txt"
    log.parent.mkdir(parents=True)

    def message(parts):
        return "--text=%s\n\nThe game's log: %s\n" % ("\n\n".join("\n".join(part) for part in parts), log)

    def quiet(what, status=0, errors=subprocess.DEVNULL, **settings):
        play.start(errors=errors, **settings)
        check("no message " + what, play.status == status and play.settings and not play.window_text and not play.said, play)

    for what, lines, said in AFTER:
        play.game(log=GOOD_GAME + lines)
        check("a game with %s is followed by a message" % what, play.start(errors=subprocess.DEVNULL).status == 0 and
              play.window_text.endswith(message([said])), play)
    everything = [line for _, lines, _ in AFTER[1:] for line in lines]
    play.game(130, log=GOOD_GAME + everything)
    play.window("exit 1", before="sleep 1")
    check("all of it is one message, after a game whose window was closed too, and the start file does not wait for it",
          play.start(errors=subprocess.DEVNULL).status == 130 and not play.shown_at_exit and
          play.window_text.endswith(message([said for _, _, said in AFTER[1:]])), play)
    play.window("exit 1")

    def fits(larger=1):
        """whether the message shown has every heading and room for its button on a small display with letters so much larger"""
        # the lines are counted with a log where a player's lies: this test's own path is long, and as long as its folder's name
        shown = play.window_text.rpartition("--text=")[2].replace(str(log), "/srv/player/.local/share/halo2-port/log.txt")
        lines = [row for line in shown.splitlines() for row in textwrap.wrap(line, int(SMALL_DISPLAY_LETTERS / larger)) or [""]]
        return all(said[0] in shown for _, _, said in AFTER) and len(lines) <= SMALL_DISPLAY_LINES / larger

    much = everything + ["port runtime: map packs: fault: pack %d: %s The folder: /a b/%s" % (n, "It is not whole. " * 6, n) for n in range(4, 40)]
    play.game(130, log=GOOD_GAME + much)
    play.start(errors=subprocess.DEVNULL)
    check("a message with much of everything has a part of each thing, says how much more there is, and fits a small display",
          fits() and re.search(r"^and 3\d more in the game's log$", play.window_text, re.M), play)
    script(play.tools / "gsettings", "[ \"$*\" = \"get org.gnome.desktop.interface text-scaling-factor\" ] && echo 1.25\n")
    play.start(errors=subprocess.DEVNULL)
    check("it fits with GNOME's large letters too, and says at the least how much of each thing the log has",
          fits(1.25) and re.search(r"^\d+ lines in the game's log$", play.window_text, re.M), play)
    (play.tools / "gsettings").unlink()
    quiet("where a program said that the game has a window", 130, HALO2_PORT_WINDOW="1")
    quiet("in a terminal's place", 130, errors=subprocess.PIPE)
    play.game()
    quiet("by the last game's log, where this one kept none")
    play.game(log=GOOD_GAME)
    quiet("after a good game")
    play.game(99, log=GOOD_GAME + everything)
    quiet("after a crash, which the game has told itself", 99)
    return check


def no_program_checks(shell):
    """no program beside the start file: said where somebody reads it, else in a message window"""
    check = Checks()
    play = Play(shell, 11)
    (play.folder / "halo2-port").unlink()
    check("no program beside it", play.start().refused("is not beside play.sh"), play)
    check("that is a message window with no terminal",
          play.start(errors=subprocess.DEVNULL).refused("--text=The game's program, halo2-port, is not"), play)
    script(play.tools / "kdialog", "printf '%s\\n' \"$@\" > \"$PORT_TEST_SHOWN\"\n")
    check("on KDE by its own program", play.start(errors=subprocess.DEVNULL, XDG_CURRENT_DESKTOP="KDE").refused(
        "--title\nHalo 2 (native port)\n--error\nThe game's program, halo2-port, is not"), play)
    with open(str(play.base / ".xsession-errors"), "w") as file:
        check("and where a desktop collects every program's words", play.start(errors=file).refused("--text=The game's program"), play)
    with open(str(play.base / "words.txt"), "w") as file:
        play.start(errors=file)
    check("a file of the player's own has them, and no window comes", play.status == 1 and not play.window_text and
          "is not beside play.sh" in (play.base / "words.txt").read_text(), play)
    return check


def settings_checks(shell):
    """Checks that the PC check started by play.sh finds the copy remembered in the saves folder
    specified through an alternate settings file named by HALO2_PORT_SETTINGS_FILE, and that
    play.sh starts the game's stand-in with settings files disabled."""
    check = Checks()
    play = Play(shell, 6)
    file = play.file("HALO2_PORT_ROOT = saves\n", "my settings.txt")
    play.remembers(play.copy, "saves")
    play.game(NO_WINDOW)
    play.start(HALO2_PORT_SETTINGS_FILE=file)
    check("another settings file, which moves the saves: the check of the PC finds the copy remembered there",
          (play.settings or {}).get("HALO2_PORT_DRIVE_D") == str(play.copy), play)
    play.game()
    check("and none", play.start(HALO2_PORT_SETTINGS_FILE="0").plays(HALO2_PORT_SETTINGS_FILE="0"), play)
    return check


def drives_checks(shell):
    """a folder named drives beside the start file has the saves, for a second copy of the game on one PC"""
    check = Checks()
    play = Play(shell, 7)
    drives = play.folder / "drives"
    drives.mkdir()
    first = " ".join(["HALO2_PORT_ROOT", "HALO2_PORT_DRIVE_D"] + list(PLAY_SETTINGS))
    beside = dict(HALO2_PORT_ROOT=str(drives), HALO2_PORT_FILE_FIRST=first)
    check("a folder drives beside it has the saves", play.start().plays(**beside), play)
    (drives / "data-folder.txt").write_text("%s\n" % play.copy)
    play.start(command=[shutil.which(shell), str(play.folder / "check-pc.sh")])
    check("the check of the PC, started by itself, finds the copy remembered there",
          (play.settings or {}).get("HALO2_PORT_DRIVE_D") == str(play.copy) and
          play.settings.get("HALO2_PORT_ROOT") == str(drives) and "HALO2_PORT_ROOT" in play.settings.get("HALO2_PORT_FILE_FIRST", ""), play)
    root = str(play.base / "root")
    check("a folder in the environment goes before it", play.start(HALO2_PORT_ROOT=root).plays(HALO2_PORT_ROOT=root), play)
    return check


def build_checks(shell):
    """a build with a name: the start file starts no program of another one"""
    check = Checks()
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
    return check


def maps_checks(shell):
    """the start file in the disc's own folder"""
    check = Checks()
    play = Play(shell, 3)
    files = play.folder / "game files"
    files.mkdir()
    check("beside an empty folder for an image's files", play.start().plays(), play)
    (files / "Maps").mkdir()
    (files / "copy-begun.txt").write_text("an image\n")
    check("beside a copy of an image's files that was broken off", play.start().plays(), play)
    (files / "copy-begun.txt").unlink()
    check("beside an image's files, all copied", play.start().plays("ask:%s" % files), play)
    (play.folder / "maps").mkdir()
    check("beside the maps folder", play.start().plays("ask:%s" % play.folder), play)
    return check


def alone_checks(shell):
    """Check how a direct start of the program uses play.sh.
    A small program linked with the runtime exercises port/runtime/start_beside.c.
    It tries to start through play.sh when that script is readable beside it
    and HALO2_PORT_DRIVE_D is unset or empty. Otherwise it runs directly.
    """
    check = Checks()
    play = Play(shell, 5)
    small = play.base / "small.c"
    small.write_text('#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\nextern char **environ;\nint main(void)\n{\n'
                     '\tFILE *file = fopen(getenv("PORT_TEST_STARTED"), "w");\n\tchar **e;\n\tfor (e = environ; *e; e++)\n'
                     '\t\tif (!strncmp(*e, "HALO2_PORT_", 11))\n\t\t\tfprintf(file, "%s\\n", *e);\n\treturn fclose(file);\n}\n')
    program = play.folder / "halo2-port"
    program.unlink()
    built = with_runtime(small, program)
    check.append(("a program with the port's runtime is built %s" % built[-300:], not built))
    if not built:
        alone = [str(program)]
        check("the program by itself, a double click on it: play.sh's settings", play.start(command=alone).plays(), play)
        check("with a folder dropped on it", play.start(str(play.copy), command=alone).given_copy(), play)
        # a setting in the whole desktop's environment does not make a
        # double click the bare program; the folder of files does
        check("with another setting in the environment it is still play.sh's start",
              play.start(command=alone, HALO2_PORT_WINDOW_SCALE="2").plays(HALO2_PORT_WINDOW_SCALE="2"), play)
        play.start(command=alone, HALO2_PORT_WINDOW="0")
        check("and that setting is kept", (play.settings or {}).get("HALO2_PORT_WINDOW") == "0", play)
        check("an empty folder setting names no folder", play.start(command=alone, HALO2_PORT_DRIVE_D="").plays(), play)
        check("with the folder of files set it is the program itself", play.start(command=alone, HALO2_PORT_DRIVE_D="/x").settings ==
              {"HALO2_PORT_DRIVE_D": "/x"}, play)
        # the settings file is no setting in the environment, and goes before what play.sh chose
        play.file("HALO2_PORT_DRIVE_D = %s\nHALO2_PORT_GRAPHICS = software\nHALO2_PORT_LOG_MB = 3\n" % play.copy)
        play.start(command=alone)
        check("with the folder named in the settings file it is play.sh's start, and the file's values count", play.plays(play.copy,
            HALO2_PORT_GRAPHICS="software", HALO2_PORT_LOG_MB="3", HALO2_PORT_FILE_FIRST=" ".join(
                ["HALO2_PORT_DRIVE_D"] + list(PLAY_SETTINGS) + ["HALO2_PORT_LOG_MB"])), play)
        play.start("/x", command=alone)
        check("a folder dropped on it goes before the file's", (play.settings or {}).get("HALO2_PORT_DRIVE_D") == "ask:/x", play)
        play.file(None)
        (play.folder / "play.sh").unlink()
        check("and so it is with no play.sh beside it", play.start(command=alone).settings == {}, play)
    return check


def menu_checks(shell):
    """the entry in the desktop's menu, by play.sh --menu"""
    check = Checks()
    play = Play(shell, 4)
    play.start(str(play.copy))
    play.start("--menu")
    entry = play.home / ".local/share/applications/halo2-port.desktop"
    check("the desktop's menu", play.status == 0 and entry.exists() and play.settings is None, play)
    if entry.exists() and shutil.which("desktop-file-validate"):
        p = subprocess.run(["desktop-file-validate", str(entry)], capture_output=True, text=True)
        check.append(("its entry is as the desktops want it %s" % p.stdout.strip(), p.returncode == 0 and not p.stdout.strip()))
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
        check.append(("and the menu's entry starts it there", entry.read_text() == text.replace("/play.sh\"", " (moved)/play.sh\"")))
    if entry.exists() and shutil.which("gio"):
        # the start a desktop makes of it, which does not wait for the game
        play.start(command=["gio", "launch", str(entry)], errors=subprocess.DEVNULL)
        end = time.monotonic() + 15
        while time.monotonic() < end and not (play.started.exists() and "WINDOW_TITLE_RATE" in play.started.read_text()):
            time.sleep(0.05)
        play.settings = play.read_settings()
        check("the start by its entry", play.plays(), play)
    play.home.chmod(0o555)
    play.start("--menu", XDG_DATA_HOME=str(play.home / "nowhere"))
    play.home.chmod(0o755)
    check("a menu that takes nothing", play.refused("could not be put into the desktop's menu"), play)
    return check


def home_checks(shell):
    """no HOME: the same places as the runtime's (port/runtime/paths.c)"""
    check = Checks()
    play = Play(shell, 12)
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
    return check


def play_checks(shell):
    """play.sh in every situation, each with a folder of its own"""
    situations = (start_checks, status_checks, after_checks, no_program_checks, settings_checks, drives_checks, build_checks, maps_checks,
                  alone_checks, menu_checks, home_checks)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        return [one for found in pool.map(lambda checks: checks(shell), situations) for one in found]
