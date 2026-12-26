"""port/window/demo_run.py: one run of port/link.py by demo.py: started, watched for the window's state, ended at Ctrl+C
or where no window could open, and what is told after it.

The link runs in a session of its own, so the terminal's Ctrl+C reaches demo.py alone. It hands the interrupt on to
the link, which ends the game itself and writes its report; or, with a link that leaves that to the game, to the game
(ignores_interrupt). A second interrupt, or one while the game is still being built, stops the link."""

import os
import re
import signal
import subprocess
import sys
import time

from demo_library import WINDOW_LIBRARY_ADVICE
from demo_log import (
    FRAMES_FILE, frame_rows, frame_table, frames_file_text, level_lines, log_text, run_end, run_end_lines,
    run_lines, run_logs, run_reports, stretch_table)

# the file in which the window says, at the game's first frame, "open: " and its opening line or "none: " and why there is
# none (window.c), and demo.py's own exit status for that
WINDOW_STATE_SETTING = "HALO2_PORT_WINDOW_STATE_FILE"
WINDOW_STATE_FILE = "window-state.txt"
WINDOW_STATE_RE = re.compile(r"^(open|none): (.*)$")
NO_WINDOW_STATUS = 4
# port/link.py's options that run the Windows program under Wine, before the Linux one: for so many seconds, and on a
# desktop of Wine's own that shows nothing
WINDOWS_RUN_OPTION = "--windows-run"
WINDOWS_RUN_SECONDS = 30.0
WINDOWS_DESKTOP_OPTION = "--windows-desktop"
# lines of the game's log: what draws it; what is wrong with the folder of its data (port/link/data_folder.c), and with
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
    m = WINDOW_STATE_RE.match(text.splitlines()[0]) if text.splitlines() else None
    return {"kind": m.group(1), "words": m.group(2)} if m else None


def no_window_advice(words, program="linux"):
    """what a player can do about a window that did not open, by the
    window's own words for it (window_library.c); for the Windows program
    under Wine (program "windows"), whose words name both its ways to a
    window, only the display can be the matter"""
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
    """the seconds the link's --windows-run after -- asks the Windows
    program to run (WINDOWS_RUN_SECONDS where it names no number), or None
    when it is not among the options"""
    seconds = None
    for i, word in enumerate(link):
        if word == WINDOWS_RUN_OPTION or word.startswith(WINDOWS_RUN_OPTION + "="):
            text = word[len(WINDOWS_RUN_OPTION) + 1:] if "=" in word else link[i + 1] if i + 1 < len(link) else ""
            try:
                seconds = float(text)
            except ValueError:
                seconds = WINDOWS_RUN_SECONDS
    return seconds


def windows_game(out):
    """the Windows program the link runs under Wine, by the image's file its
    memory maps (in the link's output folder's windows/), wherever Wine
    started it: its process id, or None"""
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
    """the game the link has started, among the link's descendants: the
    process whose program lies in the link's output folder (its process
    id), or None while the build still goes"""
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


def run_link(command, tree, env, out, state=None, window=None, images=("linux",)):
    """runs the link in a session of its own and waits for it. An
    interrupt, hang-up or termination signal to this script ends the
    running game the way the link takes it: where the game ignores the
    interrupt (the link's own way), it goes to
    the link, which ends the run as at its time limit, and at a second
    signal ends it at once (the report is written either way); where the
    game does not, it goes to the game as an interrupt (the end the
    window's close gives; the link then ends its run as usual). While the
    Windows program runs under Wine, it goes to the link's whole session,
    which the program is in too: the link expects both to get it, waits for
    the program and reports; a second one does the same (the program's
    start-up then ends it at once). With no game yet, or at a later signal,
    it goes to the link's whole session.
    state: the file the game's window writes its state to at the first
    frame (WINDOW_STATE_SETTING), read while the link goes; its line is
    printed at once, put in window (a dict: window_state's, and the
    program, as images names it), and a window
    that could not open ends the run as a first interrupt would. images:
    the programs the link runs, in its order ("windows", "linux"): each
    window's state is read in its turn, the file taken away between them.
    Returns the link's exit status."""
    asked = []
    names = [signal.SIGINT, signal.SIGTERM] + ([signal.SIGHUP] if hasattr(signal, "SIGHUP") else [])
    before = dict((number, signal.signal(number, lambda number, frame: asked.append(number))) for number in names)
    began = time.time()
    link = subprocess.Popen(command, cwd=tree, env=env, start_new_session=True)
    handled = 0
    to_link = False             # the link ends the run itself at an interrupt
    to_session = False          # the Windows program runs: the link and it both get the interrupt
    waiting = list(images)      # the programs whose windows' states are still to come
    if window is None:
        window = {}
    try:
        while True:
            try:
                return link.wait(timeout=0.2)
            except subprocess.TimeoutExpired:
                pass
            said = window_state(state) if state is not None and waiting else None
            if said:
                if len(waiting) > 1 and run_reports(out, began):
                    # the Windows program's run is over (its report is
                    # written) and its window never said: this is the next
                    waiting.pop(0)
                program = waiting.pop(0)
                whose = "the Windows program's" if program == "windows" else "the"
                window.clear()
                window.update(said, program=program)
                if waiting:
                    try:
                        state.unlink()
                    except OSError:
                        pass
                if said["kind"] == "open":
                    print("demo.py: %s window is open: %s" % (whose, said["words"]))
                else:
                    # nothing to see: the run ends here, as at Ctrl+C
                    print("demo.py: %s window could not open (%s); ending the run, which would go on with nothing "
                          "to see" % (whose, said["words"]))
                    asked.append("no window")
                sys.stdout.flush()
            if len(asked) == handled:
                continue
            handled = len(asked)
            game = running_game(link.pid, out) if handled == 1 else None
            if game and ignores_interrupt(game):
                to_link = True
            elif handled == 1 and not game and "windows" in images and windows_game(out):
                to_session = True
            try:
                if to_link and handled <= 2:
                    print("demo.py: ending the run (the interrupt goes to the link, which ends the run as at its time "
                          "limit and writes its report)" if handled == 1 else
                          "demo.py: ending the run at once (a second interrupt to the link; it still writes its report)")
                    sys.stdout.flush()
                    os.kill(link.pid, signal.SIGINT)
                elif to_session and handled <= 2:
                    desktop = any(word == WINDOWS_DESKTOP_OPTION or word.startswith(WINDOWS_DESKTOP_OPTION + "=")
                                  for word in command)
                    print("demo.py: ending the run at once (a second interrupt to the link and the Windows program)"
                          if handled == 2 else
                          "demo.py: ending the run (the interrupt goes to the link; the Windows program, on a desktop of "
                          "Wine's own, gets none: the link waits for it a little, writes its report, and the program "
                          "goes on to its own time limit)" if desktop else
                          "demo.py: ending the run (the interrupt goes to the link and the Windows program, which ends "
                          "as at Ctrl+C in its console; the link then writes its report)")
                    sys.stdout.flush()
                    os.killpg(link.pid, signal.SIGINT)
                elif game:
                    print("demo.py: ending the run (the interrupt goes to the game; the link then writes its report)")
                    sys.stdout.flush()
                    os.kill(game, signal.SIGINT)
                else:
                    print("demo.py: stopping the link" + (" (no game is running yet)" if handled == 1 else ""))
                    sys.stdout.flush()
                    os.killpg(link.pid, signal.SIGINT if handled == 1 else signal.SIGTERM)
            except OSError:
                pass
    finally:
        for number, handler in before.items():
            signal.signal(number, handler)


def report_run(out, began, sound):
    """what demo.py prints after a run, from the link's output folder out
    (the logs and reports written since began): the window's own lines, the
    frames' table and the run's stretches (the whole table written beside
    the log, FRAMES_FILE), the first level's lines, the sound's lines when
    the sound was on, and last how the run ended"""
    for log in run_logs(out, began):
        text, read = log_text(log, began)
        window, said = run_lines(text)
        print("the window's own lines in the run's log (%s):" % log)
        for whole in read:
            print("  (its stream read whole from %s: the log keeps only its last part)" % whole)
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
        data = [line for line in text.splitlines() if line.startswith(DATA_LINE)]
        if data:
            # the game's own words on its data's folder: a missing map
            # file's black picture has no other sign
            print("what is wrong with the folder of the game's data (the game's own lines in the run's log):")
            # the log is read as single bytes; a folder's name is UTF-8
            print("\n".join("  " + line[len(DATA_LINE):].encode("latin-1", "replace").decode("utf-8", "replace")
                            for line in data))
        drives = [line for line in text.splitlines() if line.startswith(DRIVES_LINE)]
        if drives:
            # a full disk, a folder that may not be written to, a second
            # copy: the game's own screens give other reasons for them
            print("what is wrong with the folders the game's drives are on (the game's own lines in the run's log):")
            print("\n".join("  " + line[len(DRIVES_LINE):].encode("latin-1", "replace").decode("utf-8", "replace")
                            for line in drives))
        level = level_lines(text)
        if level:
            # the start-up values were not found: the first level then stops at its first physics step
            print("the first level's lines in the run's log:")
            print("\n".join("  " + line for line in level))
        if sound:
            # the output's choice or its failure, and its losses at the end
            # (a run stopped at its time limit prints no end-of-run line)
            print("the sound's lines in the run's log:")
            print("\n".join("  " + line for line in said) or "  none (the sound device was not made, or a host "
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
