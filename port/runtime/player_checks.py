"""Check how a Linux desktop launch affects the game's log and messages.

Start at checks, which test.py calls. Each method in Ways tests a way to
run player_test.cpp. PlayerRun sets up the run and collects its output.
Standard error can have a reader, go unread or go to the system log.
The tests try each message program and several kinds of crash.
"""

import concurrent.futures
import copy
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import time

import output_checks
import test_tools as tools

sys.path.append(str(tools.ROOT / "port"))
import test_programs  # noqa: E402  (port/test_programs.py)

# player_test.cpp's message as it appears in the log. The message window
# shows it with a capital first letter.
MESSAGE = "a message with \"quotes\", 'more', $HOME, `ls`, 100%s & <b>letters</b>: \u00e9."
REPORT_HELP_SUFFIX = ". For help send report.txt, which make-report.sh beside the program makes"
# the lines its "play" way writes, in their order
PLAY_LINES = ["a line before the game"] + ["a line in the middle of a save"] * 8 + ["the saves are written"]
SAVES = {name: b"0123456789abcdef" * 8 for name in ("one", "two", "three", "four")}
LOGS = ("log.txt", "log-before.txt", "log-second.txt")
HANDLER_EXIT_STATUS = 99  # handler in player_test.cpp exits after writing its own report.
# how each crash is said: the words, the signal it ends by
BAD_READ = (r"a bad address \(signal 11\), a read of 0x00000008, at 0x[0-9a-f]{8}; callers.*", 11)
CRASHES = {
    "crash": BAD_READ,
    "crash-thread": BAD_READ,
    "crash-library": (r"a bad address \(signal 11\), a read of 0x00000000, at (?P<at>0x[0-9a-f]{8}) in libc\.so\.6 \+ "
                      r"(?P<past>0x[0-9a-f]{8}), called from (?P<caller>0x[0-9a-f]{8}); callers.*", 11),
    "crash-driver": (r"a bad address \(signal 11\), a read of 0x00000000, at 0x[0-9a-f]{8} in libc\.so\.6 \+ "
                     r"0x[0-9a-f]{8}, called from (?P<caller>0x[0-9a-f]{8}); callers(?: 0x[0-9a-f]{8}){2,}", 11),
    "crash-nowhere": (r"a bad address \(signal 11\), a call to 0x00000000, where there is no code, called from "
                      r"(?P<caller>0x[0-9a-f]{8}); callers.*", 11),
    "divide": (r"an arithmetic fault \(signal 8\), at 0x[0-9a-f]{8}; callers.*", 8),
    "abort": (r"it stopped itself \(signal 6\); callers.*", 6),
}
# how many seconds a run is watched for a message that must not come
QUIET = 0.7


class PlayerRun:
    """A root and an environment of its own, in which start() runs
    player_test.cpp as a desktop does, once or several times. desktop lists
    the message programs that have stand-ins there (None: no desktop), and
    name is the desktop's own name. No program of the host's own can
    show a window: the runs' PATH is the stand-ins' folder alone, and the
    display they are told of is none of the host's."""

    def __init__(self, exe, folder, env, desktop=None, name="GNOME"):
        self.exe, self.folder, self.root, self.shown = exe, folder, folder / "root", folder / "shown.txt"
        self.root.mkdir(parents=True)
        tools.mark_test_root(self.root)
        self.env = dict(env, HALO2_PORT_ROOT=str(self.root), PORT_TEST_SHOWN=str(self.shown), PATH=str(folder / "bin"))
        for variable in ("DISPLAY", "WAYLAND_DISPLAY", "JOURNAL_STREAM", "HALO2_PORT_LOG", "HALO2_PORT_DATA_CHECK"):
            self.env.pop(variable, None)
        (folder / "bin").mkdir()
        for tool in ("fold", "sleep"):
            if shutil.which(tool):
                (folder / "bin" / tool).symlink_to(shutil.which(tool))
        if desktop is not None:
            self.env.update(DISPLAY=":port-test", XDG_CURRENT_DESKTOP=name)
            for program in desktop:
                test_programs.write_program(folder / "bin" / program, (
                    "#!/bin/sh\n{ printf '%%s\\n' %s \"$@\"; echo END; } > \"$PORT_TEST_SHOWN\"\n"
                    "exec sleep 3\n" % program))      # the player closes it a while later

    def start(self, mode, errors="null", word="a run", before=None, **extra):
        """Start the program in this mode, with errors as the kind of its standard error:
        null: the null device; closed: all three standard streams are closed;
        pipe: a pipe with a reader; broken: a pipe whose reader has ended;
        journal: a socket that JOURNAL_STREAM names, as systemd does for its log;
        socket: a socket while JOURNAL_STREAM names another one (its number is one off);
        xsession: the file .xsession-errors; file: a file of the player's own.
        end() reads what comes through a pipe or a socket. before is called in the child
        before the program begins, in the place of tools.no_randomisation. Return self."""
        env = dict(self.env, HALO2_PORT_TEST_MODE=mode, PORT_TEST_WORD=word, **extra)
        ours = theirs = None
        self.written = b""
        if errors == "pipe" or errors == "broken":
            ours, theirs = os.pipe()
        elif errors in ("socket", "journal"):
            pair = socket.socketpair()
            ours, theirs = pair[0].detach(), pair[1].detach()
            status = os.fstat(theirs)
            env["JOURNAL_STREAM"] = "%d:%d" % (status.st_dev, status.st_ino + (errors == "socket"))
        elif errors in ("xsession", "file"):
            self.file = self.folder / {"xsession": ".xsession-errors", "file": "my.log"}[errors]
            theirs = os.open(self.file, os.O_WRONLY | os.O_CREAT | os.O_APPEND)
        if errors == "broken":
            os.close(ours)
            ours = None

        def child():
            if errors == "closed":
                for number in range(3):
                    os.close(number)
            (before or tools.no_randomisation)()
        self.process = subprocess.Popen(
            [str(self.exe)], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL if theirs is None else theirs, preexec_fn=child)
        if theirs is not None:
            os.close(theirs)
        self.ours = ours
        return self

    def end(self, timeout=60):
        """Wait for the program, killing it if the time runs out."""
        try:
            output = self.process.communicate(timeout=timeout)[0]
        except subprocess.TimeoutExpired:
            self.process.kill()
            output = self.process.communicate()[0]
        if self.ours is not None:
            with os.fdopen(self.ours, "rb") as f:
                self.written = f.read()
        self.status = self.process.returncode
        self.output = output.decode(errors="replace")
        return self

    def full_log(self):
        """Return the current log including runtime lines, or an empty string if no log was written."""
        path = self.root / "log.txt"
        return path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""

    def lines(self, name="log.txt"):
        """the program's own lines of a log, or None where there is none"""
        path = self.root / name
        if not path.exists():
            return None
        return [line[len("port test: "):] for line in path.read_text(encoding="utf-8", errors="replace").splitlines()
                if line.startswith("port test: ")]

    def last(self):
        """the log's last line of the program's own"""
        return (self.lines() or [""])[-1]

    def logs(self):
        return [name for name in LOGS if (self.root / name).exists()]

    def saves_are_whole(self):
        found = {name: (self.root / "u" / name).read_bytes() if (self.root / "u" / name).exists() else b""
                 for name in SAVES}
        return found == SAVES

    def message(self, wait=10.0):
        """what the message program was started with, a newline after each argument; None
        when none was in time"""
        end = time.monotonic() + wait
        while True:
            text = self.shown.read_text() if self.shown.exists() else ""
            if text.endswith("\nEND\n"):
                return text[:-len("END\n")]
            if time.monotonic() >= end:
                return None
            time.sleep(0.02)


def lines_of_play(word="a run"):
    return ["%s: %s" % (word, line) for line in PLAY_LINES]


def said(call, what, good, run):
    """Return the check and its PlayerRun object.
    The check gives PASS or FAIL, the call and what it should do.
    On failure it also includes the status, logs and message details.
    checks reads the output after all the tests finish. If several checks
    share a PlayerRun, each gets the output of its last run."""
    return ("PASS" if good else "FAIL", call, what + ("" if good else " (status %s, logs %s, %s; %r; %r)" % (
        run.status, run.logs(), run.lines(), run.written[-300:], run.message(0)))), run


class Ways:
    """The ways the program is started, each a generator of checks."""

    def __init__(self, exe, data, env):
        self.exe, self.data = exe, data
        self.env = {name: value for name, value in env.items() if name != "HALO2_PORT_INPUT_DIR"}

    def new(self, folder, **desktop):
        return PlayerRun(self.exe, self.data / folder, self.env, **desktop)

    def root(self):
        import pwd
        run = self.new("root").start("root", "pipe", PORT_TEST_HOME=pwd.getpwuid(os.getuid()).pw_dir).end()
        yield said("port_root_folder", "the folder's checks are made", run.status == 0 and "done ok" in run.output, run)
        run = self.new("homeless").start("homeless", "pipe", PORT_TEST_HOME=str(self.exe.resolve().parent), PORT_TEST_NO_ENTRY="1").end()
        told = [line for line in run.written.decode(errors="replace").splitlines() if "no home folder" in line]
        yield said("port_root_folder", "a user with no home is told once where the saves are", run.status == 0 and
                   "done ok" in run.output and len(told) == 1 and str(self.exe.resolve().parent) + "/.local/share/halo2-port" in told[0], run)

    def null_device(self):
        run = self.new("null").start("play", word="first").end()
        yield said("port_player_keep", "with the null device every line is in log.txt, the first ones too",
                   run.status == 0 and run.lines() == lines_of_play("first") and run.logs() == ["log.txt"] and run.saves_are_whole(), run)
        run.start("play", word="second").end()
        yield said("port_host_player_unread", "nobody reads the null device", "unread 1\n" in run.output, run)
        yield said("port_player_keep", "the next game's log is its own, and the last one's stays as log-before.txt",
                   run.status == 0 and run.lines() == lines_of_play("second") and run.lines("log-before.txt") == lines_of_play("first"), run)
        run.start("play", word="third").end()
        yield said("port_player_keep", "and no older one", run.lines() == lines_of_play("third") and
                   run.lines("log-before.txt") == lines_of_play("second") and run.logs() == ["log.txt", "log-before.txt"], run)
        for name in LOGS[:2]:
            (run.root / name).chmod(0o444)
        run.start("play", word="fourth").end()
        yield said("port_player_keep", "logs marked against writing, as from a backup, make way like any other",
                   run.lines() == lines_of_play("fourth") and run.lines("log-before.txt") == lines_of_play("third"), run)

    def log_back(self):
        """The log's disk is away for one line, which is lost. The lines after it go behind those that the log has. In a
        second run, whose lines somebody reads, there is no log before or after."""
        run = self.new("log-back").start("log-back").end()
        yield said("port_player_log_back", "a log whose disk was away gets the lines from its return on, behind those before",
                   run.status == 0 and run.lines() == ["a run: " + line for line in (
                       "a line before the game", "before the log's disk went", "once it was back")], run)
        run = self.new("log-back-read").start("log-back", "pipe").end()
        yield said("port_player_log_back", "where somebody reads the lines there is none, and none is made", run.logs() == [], run)

    def closed(self):
        run = self.new("closed").start("play", "closed").end()
        yield said("port_player_start", "with the three streams closed no line is in a saved game, and all are in the log",
                   run.status == 0 and run.saves_are_whole() and run.lines() == lines_of_play(), run)

    def early(self):
        run = self.new("early").start("end").end()
        yield said("port_player_start", "a program that ends before the game leaves no log",
                   run.status == 0 and run.logs() == [] and "done ok" in run.output, run)

    def journal(self):
        run = self.new("journal").start("play", "journal").end()
        yield said("port_player_start", "the system's own log is told where the lines go, and has no other",
                   run.status == 0 and run.lines() == lines_of_play() and
                   run.written.decode() == "port runtime: the game's lines go to %s/log.txt\n" % run.root, run)
        for number, peer in enumerate(("/run/systemd/journal/stdout", "/run/systemd/journal.games/stdout")):
            run = self.new("journal-peer-%d" % number).start("play", "socket", PORT_TEST_PEER=peer).end()
            yield said("port_player_start", "and so is a stream of the program's own to it (%s)" % peer, run.status == 0 and
                       run.lines() == lines_of_play() and run.written.decode().startswith("port runtime: the game's lines go to "), run)
        run = self.new("socket").start("play", "socket", PORT_TEST_PEER="/run/user/1000/a-reader-of-its-own/stdout").end()
        yield said("port_player_start", "a socket that is not the system's log has a reader",
                   run.logs() == [] and run.written.decode().count("port test: ") == len(lines_of_play()), run)

    def desktop_file(self):
        run = self.new("xsession").start("play", "xsession").end()
        yield said("port_player_start", "the file of every program's lines gets none", run.status == 0 and
                   run.lines() == lines_of_play() and run.file.read_bytes() == b"", run)

    def readers(self):
        for kind, what in (("pipe", "a pipe"), ("file", "a file of the player's own")):
            run = self.new("read-" + kind, desktop=["zenity"]).start("say", kind).end()
            text = run.written.decode() if kind == "pipe" else run.file.read_text()
            yield said("port_host_player_say", "%s has a reader: the line is there, no log, no message" % what,
                       run.status == 0 and "port test: " + MESSAGE + "\n" in text and run.logs() == [] and
                       run.message(QUIET) is None, run)

            yield said("port_host_player_unread", "%s is read" % what, "unread 0\n" in run.output, run)

    def broken_pipe(self):
        run = self.new("broken").start("play", "broken").end()
        yield said("port_player_start", "a pipe whose reader has ended does not end the game: its saves are whole",
                   run.status == 0 and run.saves_are_whole(), run)

    def again(self):
        # With this much room for the stack Linux puts the libraries into one of the game's fixed places
        # (PORT_STACK_USUAL, places_linux.c), so the program has to start itself again.
        run = self.new("again").start("play", before=lambda: tools.stack_limit(output_checks.PLACES_STACK["stack"])).end()
        yield said("port_player_start", "a program that starts itself again keeps its lines", run.status == 0 and
                   "again 0\n" not in run.output and "again " in run.output and run.lines() == lines_of_play(), run)
        run = self.new("again-journal").start(
            "play", "journal", before=lambda: tools.stack_limit(output_checks.PLACES_STACK["stack"])).end()
        yield said("port_player_start", "and still tells the system's own log where they go", run.status == 0 and
                   "again 0\n" not in run.output and run.lines() == lines_of_play() and
                   run.written.decode() == "port runtime: the game's lines go to %s/log.txt\n" % run.root, run)

    def programs(self):
        whole = MESSAGE[0].upper() + MESSAGE[1:]
        title = "Halo 2 (native port)"
        for name, desk, programs, words in (
                ("zenity", "GNOME", ["zenity", "kdialog", "xmessage", "notify-send"],
                 "zenity\n--error\n--no-markup\n--width=520\n--title=%s\n--text=%%s\n" % title),
                ("kdialog", "KDE", ["zenity", "kdialog", "xmessage", "notify-send"],
                 "kdialog\n--title\n%s\n--error\n%%s\n" % title),
                ("zenity-kde", "KDE", ["zenity", "notify-send"],
                 "zenity\n--error\n--no-markup\n--width=520\n--title=%s\n--text=%%s\n" % title),
                ("notify", "sway", ["notify-send"], "notify-send\n-u\ncritical\n--\n%s\n%%s\n" % title)):
            run = self.new("window-" + name, desktop=programs, name=desk).start("say").end()
            want = words % ("%s\n\nThe game's log: %s/log.txt" % (whole, run.root))
            yield said("port_host_player_say", "the message is shown by %s on %s, every letter of it, with the log's place"
                       % (words.split("\n")[0], desk), run.status == 0 and run.message() == want and
                       run.last() == MESSAGE, run)
        run = self.new("window-xmessage", desktop=["xmessage"], name="").start("say").end()
        text = run.message() or ""
        yield said("port_host_player_say", "the message is shown by xmessage, in lines", text.startswith("xmessage\n-center\n-title\n%s\n" % title) and
                   whole.replace(" ", "") in text.replace("\n", "").replace(" ", "") and
                   max(map(len, text.replace(str(run.root), "").splitlines())) <= 72, run)

    def quiet(self):
        run = self.new("window-none", desktop=[]).start("say").end()
        yield said("port_host_player_say", "a desktop with none of the programs: the log alone",
                   run.status == 0 and run.last() == MESSAGE, run)
        run = self.new("no-desktop", desktop=["zenity"])
        run.env.pop("DISPLAY")
        run.start("say").end()
        yield said("port_host_player_say", "no desktop: the log alone", run.status == 0 and
                   run.last() == MESSAGE and run.message(QUIET) is None, run)
        run = self.new("wayland", desktop=["zenity"])
        run.env.pop("DISPLAY")
        run.start("say", WAYLAND_DISPLAY="port-test").end()
        yield said("port_host_player_say", "a desktop with no X server is one too", run.message() is not None, run)

    def notes(self):
        run = self.new("note", desktop=["zenity"]).start("note").end()
        yield said("port_host_player_note", "a note is in the log and is no message", run.status == 0 and
                   run.last() == MESSAGE and run.message(QUIET) is None, run)

        if tools.small_disk():
            # the copies of the maps on a disk with little room
            small = tools.small_folder()
            run = self.new("little-room", desktop=["zenity"]).start("note", HALO2_PORT_DRIVE_Z=small).end()
            text = run.full_log()
            yield said("port_host_player_note", "a disk with little room for the maps is a note", run.status == 0 and
                       " free, and the game may take " in text and run.message(QUIET) is None, run)
            shutil.rmtree(small)

    def no_window(self):
        words = "the game's window could not be opened, so the game has ended. The reason: no display: the test has none. " \
                "check-pc.sh, beside the game, says what the game lacks on this PC."
        run = self.new("no-window", desktop=["zenity"]).start("window").end()
        log = run.full_log()
        yield said("port_host_player_no_window", "with nobody to read its lines the program says why in a message and ends with "
                   "status 4", run.status == 4 and "port runtime: " + words + "\n" in log and run.last() == "a run: a line before the "
                   "game" and "--text=" + words[0].upper() + words[1:] in (run.message() or ""), run)
        run = self.new("no-window-needed", desktop=["zenity"]).start("window", "pipe", HALO2_PORT_WINDOW_NEEDED="1").end()
        yield said("port_host_player_no_window", "a start file asks for a window: the line is where it reads, and status 4",
                   run.status == 4 and run.written.decode().endswith("port runtime: " + words + "\n") and
                   run.message(QUIET) is None, run)
        run = self.new("no-window-read", desktop=["zenity"]).start("window", "pipe").end()
        yield said("port_host_player_no_window", "a run whose lines are read goes on, with no line of this file's",
                   run.status == 0 and "port runtime: " not in run.written.decode().replace(output_checks.LOG_SETTINGS, "") and
                   "on without a window" in run.written.decode(), run)
        run = self.new("no-window-off", desktop=["zenity"]).start("window", HALO2_PORT_WINDOW_NEEDED="0").end()
        yield said("port_host_player_no_window", "HALO2_PORT_WINDOW_NEEDED=0: it goes on in any case", run.status == 0 and
                   run.last() == "a run: on without a window" and run.message(QUIET) is None, run)

    def turned_off(self):
        run = self.new("off", desktop=["zenity"]).start("say", HALO2_PORT_LOG="0").end()
        yield said("port_player_start", "HALO2_PORT_LOG=0: no log and no message", run.status == 0 and run.logs() == [] and
                   run.message(QUIET) is None, run)
        run = self.new("look", desktop=["zenity"]).start("say", HALO2_PORT_DATA_CHECK="1").end()
        yield said("port_player_start", "the look at the player's data leaves no log", run.logs() == [] and
                   run.message(QUIET) is None, run)

    def no_place(self):
        run = self.new("no-place", desktop=["zenity"])
        run.root.chmod(0o555)
        run.start("say").end()
        run.root.chmod(0o755)
        text = run.message() or ""
        yield said("port_host_player_say", "no place for a log: the message comes, and names none", run.status == 0 and
                   run.logs() == [] and "The game's log: " not in text and "log.txt" not in text and text != "", run)

    def no_older_log(self):
        # (a folder of that name stands for one that a server or its owner keeps: nothing can take its place)
        run = self.new("no-older-log").start("play", word="first").end()
        (run.root / "log-before.txt" / "kept").mkdir(parents=True)
        run.start("note", word="second").end()
        yield said("port_player_keep", "where the last game's log cannot be put away, the new one has none of its lines",
                   run.status == 0 and run.lines() == ["second: a line before the game", MESSAGE], run)

    def two_copies(self):
        first = self.new("two", desktop=["zenity"]).start("hold", word="first")
        first.process.stdout.readline()
        second = copy.copy(first)
        second.start("play", word="second").end()
        text = second.message() or ""
        yield said("port_player_keep", "a second copy says that it is one, in a message and in a log of its own",
                   "--text=Another copy of the game runs with " in text and text.endswith("/log-second.txt\n") and
                   second.lines("log-second.txt") == ["second: a line before the game"], second)
        first.end()
        yield said("port_player_keep", "and leaves the first one's alone", first.status == 0 and
                   first.lines() == ["first: a line before the game", "first: the end"] and
                   first.logs() == ["log.txt", "log-second.txt"], first)

    def crash(self, mode):
        words, number = CRASHES[mode]
        want = re.compile(r"^port runtime: the game crashed: " + words + r"$", re.M)
        run = self.new("log-" + mode, desktop=["zenity"]).start(mode).end()
        text = run.full_log()
        shown = run.message() or ""
        yield said("port_player_crashed", "%s: its line is in the log and a message says so, and it ends by the signal" % mode,
                   run.status == -number and len(want.findall(text)) == 1 and text.count("the game crashed") == 1 and
                   run.last() == "a run: the last line" and "--text=The game stopped at a fault" in shown and
                   # (no make-report.sh beside it: the other way to the same file, since the log names the player's folders)
                   "run sh check-pc.sh --report in a terminal" in shown and "report.txt, without your name" in shown and
                   shown.endswith("\n\nThe game's log: %s/log.txt\n" % run.root), run)
        run = self.new("read-" + mode, desktop=["zenity"]).start(mode, "pipe").end()
        at, start = want.search(run.written.decode()), re.search(r"^library at (0x[0-9a-f]{8})$", run.output, re.M)
        if start:
            yield said("port_player_crashed", "%s: the place in the library counts from its start" % mode, bool(at) and
                       int(at.group("at"), 16) - int(at.group("past"), 16) == int(start.group(1), 16), run)
        made = re.search(r"^called in (0x[0-9a-f]{8})$", run.output, re.M)
        if made:
            yield said("port_player_crashed", "%s: the place named is in the function that made the call" % mode, bool(at) and
                       0 < int(at.group("caller"), 16) - int(made.group(1), 16) < output_checks.CALLER_LIMIT_BYTES, run)
        yield said("port_player_crashed", "%s: a reader has its line, and no message comes" % mode, run.status == -number and
                   len(want.findall(run.written.decode())) == 1 and run.logs() == [] and run.message(QUIET) is None, run)

    def with_report_maker(self, name, **desktop):
        """a run of a copy of the program with make-report.sh beside it"""
        run = self.new(name, **desktop)
        run.exe = run.folder / "a game"
        test_programs.ready_to_start(shutil.copy(str(self.exe), str(run.exe)))
        (run.folder / "make-report.sh").write_text("#!/bin/sh\n")
        return run

    def named(self):
        # make-report.sh beside the program: the crash's line and the message name the file it makes
        for mode in ("crash", "abort"):
            run = self.with_report_maker("named-" + mode, desktop=["zenity"]).start(mode).end()
            log = run.full_log()
            crash = [line for line in log.splitlines() if line.startswith("port runtime: the game crashed: ")]
            shown = " ".join((run.message() or "").split())
            yield said("port_player_has_report", "%s: the crash's line and the message name the file to send" % mode, len(crash) == 1 and
                       crash[0].endswith(REPORT_HELP_SUFFIX) and
                       "start make-report.sh, beside the game's program, before you play twice more" in shown and "report.txt" in shown, run)

    def reported(self):
        # with a report of the program's own, which can be long: the runtime's words are the first and the last line
        own = "port test: a run: the program's own report"
        last = 'port runtime: the game has ended at a fault. The line further up that begins "port runtime: the game crashed" says at which'
        for mode in ("crash", "crash-library"):
            run = self.new("reported-" + mode).start(mode, "pipe", PORT_TEST_HANDLER="1").end()
            lines = run.written.decode().splitlines()
            yield said("port_fault_last_words", "%s: the crash in words, the program's own report, and the last line" % mode,
                       run.status == HANDLER_EXIT_STATUS and len(lines) >= 3 and
                       lines[-3].startswith("port runtime: the game crashed: ") and lines[-2:] == [own, last], run)
        run = self.with_report_maker("reported-help").start("crash", "pipe", PORT_TEST_HANDLER="1").end()
        yield said("port_fault_last_words", "the last line names the file to send", run.status == HANDLER_EXIT_STATUS and
                   run.written.decode().endswith("\n" + last + REPORT_HELP_SUFFIX + "\n"), run)
        run = self.new("reported-alone").start("crash", "pipe", PORT_TEST_HANDLER="1", HALO2_PORT_SSE_FIXUP="0").end()
        yield said("port_fault_last_words", "where the runtime reports no crash it has no last line either",
                   run.status == HANDLER_EXIT_STATUS and run.written.decode().endswith("\n" + own + "\n"), run)

    def stopped(self):
        run = self.new("stopped", desktop=["zenity"]).start("hold")
        run.process.stdout.readline()
        run.process.send_signal(signal.SIGSEGV)
        run.end()
        text = run.full_log()
        yield said("port_player_crashed", "another program's signal ends it at once and is no crash", run.status == -signal.SIGSEGV and
                   "crashed" not in text and run.message(QUIET) is None, run)


def checks(exe, data, env):
    """Run the tests of player_test.cpp, up to eight Ways methods at a time.
    Return the checks and the runs' outputs."""
    ways = Ways(exe, data, env)
    calls = [ways.root, ways.null_device, ways.log_back, ways.closed, ways.early, ways.journal, ways.desktop_file,
             ways.readers, ways.broken_pipe, ways.again, ways.programs, ways.quiet, ways.notes,
             ways.no_window, ways.turned_off, ways.no_place, ways.no_older_log, ways.two_copies, ways.named, ways.reported,
             ways.stopped]
    calls += [lambda mode=mode: ways.crash(mode) for mode in CRASHES]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        found = [one for way in pool.map(lambda call: list(call()), calls) for one in way]
    return [check for check, _ in found], [run.output for _, run in found]
