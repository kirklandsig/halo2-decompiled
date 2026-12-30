"""Start port/link.py, watch for the game's window and report the run's outcome.
Start with run_link to follow the running game or report_run to read its logs and reports.

The link runs in a separate session so that only demo.py receives the terminal's Ctrl+C.
LinkRun.hand_on decides which processes to signal. A window that fails to open also requests a stop."""

import os
import re
import signal
import subprocess
import time

from demo_library import WINDOW_LIBRARY_ADVICE
from demo_log import (
    FRAMES_FILE, frame_rows, frame_table, frames_file_text, physics_startup_lines, log_text, print_restored_streams,
    run_end, run_end_lines, run_lines, run_logs, run_reports, stretch_table)

# At the first frame window.c writes "open: " and the opening message or "none: " and the reason.
# NO_WINDOW_STATUS is demo.py's exit status for the latter.
WINDOW_STATE_SETTING = "HALO2_PORT_WINDOW_STATE_FILE"
WINDOW_STATE_FILE = "window-state.txt"
WINDOW_STATE_RE = re.compile(r"^(open|none): (.*)$")
NO_WINDOW_STATUS = 4
# port/link.py's options that run the Windows program under Wine, before the Linux one: for so many seconds, and on a
# desktop of Wine's own that shows nothing
WINDOWS_RUN_OPTION = "--windows-run"
WINDOWS_RUN_SECONDS = 30.0
WINDOWS_DESKTOP_OPTION = "--windows-desktop"
# lines of the game's log: what draws it; what is wrong with the folder of its data, and with
# the folders and the disk it writes on (port/runtime/drives.c)
CARD_LINE_RE = re.compile(r"^graphics: Vulkan backend (on|off)\b.*$", re.M)
DATA_LINE = "port link: game data: "
DRIVES_LINE = "port runtime: drives: "


def window_state(path):
    """the window's state from the file the game's window writes at its
    first frame: {"kind": "open" or "none", "words": the rest of the
    line}, or None while the file is not there or its line not whole"""
    try:
        with open(path, "r", errors="replace") as f:
            text = f.read()
    except OSError:
        return None
    if not text.endswith("\n"):
        return None
    m = WINDOW_STATE_RE.match(text.splitlines()[0])
    return {"kind": m.group(1), "words": m.group(2)} if m else None


def no_window_advice(words, program="linux"):
    """Return advice for a failed window opening.
    Match the Linux library's error text in words. For the Windows program
    under Wine, always give the display advice."""
    if program == "windows":
        return ["Under Wine the Windows program's window needs a display, or a desktop of Wine's own with none (%s "
                "after --), where it opens and nothing shows." % WINDOWS_DESKTOP_OPTION]
    if "is not there" in words or "lacks a call" in words:
        return ["The window library could not be loaded into the game (its 32-bit form is not there, or a library "
                "it needs in turn is not), or the file is not the library."] + WINDOW_LIBRARY_ADVICE
    if "no display" in words:
        return ["The window library found no display to open the window on. Run demo.py in a terminal of your "
                "desktop session (where DISPLAY or WAYLAND_DISPLAY is set); if SDL_VIDEODRIVER is set in your "
                "environment, it names the library's display driver (x11 or wayland), so check it."]
    if "could not open a window" in words:
        return ["The display did not give the window library a window; its own words for why are above."]
    return []


def windows_run_asked(link):
    """Return the seconds requested by the last --windows-run after --, or None if absent.
    Use WINDOWS_RUN_SECONDS when the option has no numeric value."""
    seconds = None
    for i, word in enumerate(link):
        name, separator, text = word.partition("=")
        if name != WINDOWS_RUN_OPTION:
            continue
        if not separator and i + 1 < len(link):
            text = link[i + 1]
        try:
            seconds = float(text)
        except ValueError:
            seconds = WINDOWS_RUN_SECONDS
    return seconds


def windows_desktop_asked(words):
    """Return whether these words of a link ask for the Windows program on a desktop of Wine's own (--windows-desktop,
    alone or with =SIZE)."""
    return any(word == WINDOWS_DESKTOP_OPTION or word.startswith(WINDOWS_DESKTOP_OPTION + "=") for word in words)


def windows_game(out):
    """Find the PID of a process mapping an .exe from out/windows, or None.
    A game on Wine's desktop may run outside the link's process tree."""
    folder = str(out / "windows") + os.sep
    try:
        entries = [name for name in os.listdir("/proc") if name.isdigit()]
    except OSError:
        return None
    for name in entries:
        try:
            with open("/proc/%s/maps" % name) as f:
                if any(folder in line and line.rstrip("\n").endswith(".exe") for line in f):
                    return int(name)
        except (OSError, ValueError):
            continue
    return None


def running_game(link_pid, out):
    """Search the descendants of link_pid for an executable under out.
    Return its PID or None if no such process is found."""
    todo, seen = [link_pid], set()
    while todo:
        pid = todo.pop()
        if pid in seen:
            continue
        seen.add(pid)
        try:
            program = os.readlink("/proc/%d/exe" % pid)
        except OSError:
            program = ""
        if pid != link_pid and program.startswith(str(out) + os.sep):
            return pid
        try:
            for task in os.listdir("/proc/%d/task" % pid):
                with open("/proc/%d/task/%s/children" % (pid, task)) as f:
                    todo += [int(word) for word in f.read().split()]
        except (OSError, ValueError):
            pass
    return None


def ignores_interrupt(pid):
    """whether the process ignores the interrupt signal (the ignored
    signals' mask in /proc/PID/status): port/link.py
    starts the game so and ends the run itself at an interrupt"""
    try:
        with open("/proc/%d/status" % pid) as f:
            for line in f:
                if line.startswith("SigIgn:"):
                    return bool(int(line.split()[1], 16) & (1 << (signal.SIGINT - 1)))
    except (OSError, ValueError, IndexError):
        pass
    return False


class LinkRun:
    """The link while it runs, in a session of its own: what the window says of itself, and an interrupt handed on to whoever
    ends the run well."""

    def __init__(self, command, tree, env, out, state, window, images):
        self.out, self.state, self.window, self.images = out, state, window, images
        self.waiting = list(images)     # the programs whose windows have said nothing yet
        self.desktop = windows_desktop_asked(command)
        self.began = time.time()
        self.link = subprocess.Popen(command, cwd=tree, env=env, start_new_session=True)
        self.handled = 0                # the interrupts so far
        self.ends_by_link = False       # the game ignores an interrupt, so the link gets them
        self.ends_by_group = False      # the link's process group gets them; a game on Wine's desktop may be outside it

    def look(self):
        """Print the next window's message once and return whether to keep running.
        Return True while waiting for a complete message or if the window opens.
        Return False if it fails to open. Remove the file for the next program."""
        said = window_state(self.state) if self.state is not None and self.waiting else None
        if not said:
            return True
        if len(self.waiting) > 1 and run_reports(self.out, self.began):
            # A report exists, so assume this message belongs to the next program.
            # The first program can finish before we read its message.
            self.waiting.pop(0)
        program = self.waiting.pop(0)
        whose = "the Windows program's" if program == "windows" else "the"
        self.window.clear()
        self.window.update(said, program=program)
        if self.waiting:
            try:
                self.state.unlink()
            except OSError:
                pass
        opened = said["kind"] == "open"
        print(("demo.py: %s window is open: %s" if opened else "demo.py: %s window could not open (%s); ending the run, "
               "which would go on with nothing to see") % (whose, said["words"]), flush=True)
        return opened

    def hand_on(self, count):
        """Send a signal to stop the run. COUNT is the number of stop requests so far.
        A failed window also counts as a request.

        On the first request, send an interrupt to a game that accepts it.
        The game ends as it does when its window closes. If the game ignores
        interrupts, send one to the link, which ends the run as at its time limit.
        For a Windows game or no game yet, signal the link's process group.

        On the second request, repeat the interrupt if the first request
        targeted the link alone or its group for a Windows game.
        A Windows game on Wine's own desktop may be outside that group.
        If the first request targeted the game alone or found no game,
        send the link's group a termination signal. Further requests also
        send the group a termination signal."""
        self.handled = count
        first = count == 1
        game = running_game(self.link.pid, self.out) if first else None
        if game and ignores_interrupt(game):
            self.ends_by_link = True
        elif first and not game and "windows" in self.images and windows_game(self.out):
            self.ends_by_group = True
        if self.ends_by_link and count <= 2:
            words = "ending the run (the interrupt goes to the link, which ends the run as at its time limit and writes " \
                "its report)" if first else \
                "ending the run at once (a second interrupt to the link; it still writes its report)"
            send, whom, number = os.kill, self.link.pid, signal.SIGINT
        elif self.ends_by_group and count <= 2:
            # Under Wine the link expects the game to receive the interrupt too and waits for it before reporting.
            # If the game receives a second console event, its handler lets the system end it immediately.
            words = self.windows_words(first)
            send, whom, number = os.killpg, self.link.pid, signal.SIGINT
        elif game:
            words = "ending the run (the interrupt goes to the game; the link then writes its report)"
            send, whom, number = os.kill, game, signal.SIGINT
        else:
            words = "stopping the link" + (" (no game is running yet)" if first else "")
            send, whom, number = os.killpg, self.link.pid, signal.SIGINT if first else signal.SIGTERM
        print("demo.py: " + words, flush=True)
        try:
            send(whom, number)
        except OSError:
            pass

    def windows_words(self, first):
        if not first:
            return "ending the run at once (a second interrupt to the link and the Windows program)"
        if self.desktop:
            return "ending the run (the interrupt goes to the link; the Windows program, on a desktop of Wine's own, gets " \
                "none: the link waits for it a little, writes its report, and the program goes on to its own time limit)"
        return "ending the run (the interrupt goes to the link and the Windows program, which ends as at Ctrl+C in its " \
            "console; the link then writes its report)"


def run_link(command, tree, env, out, state=None, window=None, images=("linux",)):
    """Run command in tree with environment env and return the link's exit status, negative if a signal ended it.

    out is the link's output folder, where the game and the reports are looked for.
    images names the programs the link runs, in order: "windows", "linux", both or none.
    Poll the optional state file while the link runs. Remove it after reading a message
    if another program is expected. A program can finish before its message is read.
    Print each message read and replace window's contents with the latest kind, words and program.

    Ctrl+C, hang-up, termination and a failed window all request a stop,
    which LinkRun.hand_on passes to whoever ends the run well."""
    asked = []
    names = [signal.SIGINT, signal.SIGTERM] + ([signal.SIGHUP] if hasattr(signal, "SIGHUP") else [])
    before = dict((number, signal.signal(number, lambda number, frame: asked.append(number))) for number in names)
    try:
        run = LinkRun(command, tree, env, out, state, {} if window is None else window, images)
        while True:
            try:
                return run.link.wait(timeout=0.2)
            except subprocess.TimeoutExpired:
                pass
            if not run.look():
                asked.append("no window")
            if len(asked) > run.handled:
                run.hand_on(len(asked))
    finally:
        for number, handler in before.items():
            signal.signal(number, handler)


def print_folder_lines(lines, prefix, heading):
    """Print matching folder messages under one heading, decoding the original bytes as UTF-8."""
    messages = [line[len(prefix):] for line in lines if line.startswith(prefix)]
    if messages:
        print(heading)
        print("\n".join("  " + message.encode("latin-1", "replace").decode("utf-8", "replace")
                        for message in messages))


def report_run(out, began, sound):
    """Summarize logs and reports in out written since began.
    Print window and frame data, graphics and file diagnostics, physics
    messages, sound messages and the reason the run ended.
    sound is the dict of the run's sound settings. If it is empty, the run
    is silent and the sound messages are left out.
    Save the full frame table beside each log that contains frame rows."""
    for log in run_logs(out, began):
        text, read = log_text(log, began)
        window, sound_lines = run_lines(text)
        print("the window's own lines in the run's log (%s):" % log)
        print_restored_streams(read)
        print("\n".join("  " + line for line in window) or "  none: the window did not open")
        rows = frame_rows(text)
        if rows:
            # what the window showed over the run, by its lines of counts:
            # the rows, the stretches, and the whole table in a file
            # beside the log
            print("the frames the window's lines of counts tell (seconds since the window opened; frames a second "
                  "since the line before):")
            print("\n".join("  " + line for line in frame_table(rows)))
            print("the run's stretches by those rows (black, the same picture as the row before, changing "
                  "pictures; frames a second over the stretch):")
            print("\n".join("  " + line for line in stretch_table(rows)))
            table_file = log.with_name(FRAMES_FILE)
            try:
                table_file.write_text(frames_file_text(rows))
                print("  the whole table, a row for every line of counts: %s" % table_file)
            except OSError as e:
                print("  the whole table could not be written to %s: %s" % (table_file, e.strerror))
        drawn = CARD_LINE_RE.search(text)
        if drawn:
            # the graphics device's own word on what drew the frames
            print("what drew the game (the graphics device's line in the run's log):")
            print("  " + drawn.group(0))
            if drawn.group(1) == "off":
                print("  so no graphics device drew it: the game drew with its own software path, on the processor, "
                      "its slowest (--cards lists the devices here)")
        # Repeat the log's lines on the game's data and drives, since the picture may not tell the cause.
        # A missing map can give only a black picture. For a full disk, an unwritable folder or a second
        # copy of the game, the game's screens can give a wrong reason.
        lines = text.splitlines()
        print_folder_lines(lines, DATA_LINE,
                           "what is wrong with the folder of the game's data (the game's own lines in the run's log):")
        print_folder_lines(lines, DRIVES_LINE,
                           "what is wrong with the folders the game's drives are on (the game's own lines in the run's log):")
        physics = physics_startup_lines(text)
        if physics:
            # If the values are missing, the first level stops at its first physics step.
            print("the first level's lines in the run's log:")
            print("\n".join("  " + line for line in physics))
        if sound:
            # the output's choice or its failure, and its losses at the end
            # (a run stopped at its time limit can report them too)
            print("the sound's lines in the run's log:")
            print("\n".join("  " + line for line in sound_lines) or "  none (the sound device was not made, or a host "
                                                              "output named on its own opened without a word)")
    for report in run_reports(out, began):
        # the last thing said: why the window went away (the link's own
        # note of the run's end, and what the run's log adds to it)
        log = report.with_name("run.log")
        ended = run_end_lines(run_end(report.read_text(errors="replace")),
                              log_text(log, began)[0] if log.is_file() else "")
        if ended:
            print("how the run ended (the link's report, %s):" % report)
            print("\n".join("  " + line for line in ended))
