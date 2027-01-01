"""The processes of a run: what they get of this program's environment, whose child is whose, when each began, and how a
run is ended."""
import os
import signal
import subprocess
import threading
import time

# set by a termination request: every run in progress ends the way the guard ends one, and no new one starts
STOPPING = threading.Event()
# A small program for "python -c". It gives the interrupt (SIGINT) its default action again and then becomes the command
# in its arguments, the Linux or Windows harness. A shell can start background jobs with the interrupt ignored.
# On Linux, link.py would then ignore it too, and end_game could not end the run.
TAKES_INTERRUPT = "import os, signal, sys; signal.signal(signal.SIGINT, signal.SIG_DFL); " \
                  "os.execv(sys.argv[1], sys.argv[1:])"
STATE, PARENT, STARTED = 0, 1, 19       # in process_fields
ZOMBIE, DEAD = "Z", "X"


def environment_without_display(*names):
    """This program's environment for a game that shows nothing: without the displays, the setting for a window and NAMES,
    further settings to leave out."""
    unset = ("DISPLAY", "WAYLAND_DISPLAY", "HALO2_PORT_WINDOW") + names
    return {name: value for name, value in os.environ.items() if name not in unset}


def process_fields(pid):
    """What the kernel says of the process PID (/proc/PID/stat) after its name, or None."""
    try:
        with open("/proc/%s/stat" % pid) as f:
            stat = f.read()
        return stat[stat.rindex(")") + 2:].split()
    except (OSError, ValueError):
        return None


def descendants(pid):
    """Descendants of PID found in /proc entries."""
    children = {}
    for entry in filter(str.isdigit, os.listdir("/proc")):
        fields = process_fields(entry)
        if fields:
            children.setdefault(int(fields[PARENT]), []).append(int(entry))
    found, ahead = [], [pid]
    while ahead:
        ahead = [child for one in ahead for child in children.get(one, [])]
        found += ahead
    return found


def process_start(pid):
    """The wall-clock second PID started, or None."""
    fields = process_fields(pid)
    if fields is None:
        return None
    return time.time() - (time.clock_gettime(time.CLOCK_BOOTTIME) - int(fields[STARTED]) / os.sysconf("SC_CLK_TCK"))


def alive(pid):
    """Whether PID still runs (a dead one its parent has not taken yet does not)."""
    fields = process_fields(pid)
    return fields is not None and fields[STATE] not in (ZOMBIE, DEAD)


def end_game(game):
    """Ask the parent link.py to end the run with SIGINT so it writes the full report.
    If another program started GAME, send SIGTERM directly to the game process."""
    fields = process_fields(game)
    if not fields:
        return
    parent = fields[PARENT]
    try:
        with open("/proc/%s/cmdline" % parent, "rb") as f:
            link = any(os.path.basename(word) == b"link.py" for word in f.read().split(b"\0"))
        os.kill(int(parent) if link else game, signal.SIGINT if link else signal.SIGTERM)
    except (OSError, TypeError):
        pass


def stop_on_term(signum, frame):
    """The runner's answer to SIGTERM: each watch ends its run, and the runner writes the tables it has and ends, so
    that a stopped runner leaves no game going."""
    STOPPING.set()


def end_run(process, wait=120):
    """Asks a running harness to stop with SIGTERM and gives it WAIT seconds to stop the game and clean up.
    On timeout, kills the harness and sends SIGKILL to the descendants it finds, including those in other groups."""
    if process.poll() is not None:
        return
    process.send_signal(signal.SIGTERM)
    try:
        process.wait(wait)
    except subprocess.TimeoutExpired:
        below = descendants(process.pid)
        process.kill()
        for pid in below:
            try:
                os.kill(pid, signal.SIGKILL)
            except OSError:
                pass
        process.wait()
