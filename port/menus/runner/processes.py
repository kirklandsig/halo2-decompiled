"""The processes of a run: whose child is whose, when each began, and how a run is ended."""
import os
import signal
import subprocess
import threading
import time

# set by a termination request: every run in progress ends the way the guard ends one, and no new one starts
STOPPING = threading.Event()
# port/play/run.py started with the interrupt's default action, whatever the runner itself was started with (a shell's
# background jobs ignore it, and so would link.py: end_game)
TAKES_INTERRUPT = "import os, signal, sys; signal.signal(signal.SIGINT, signal.SIG_DFL); " \
                  "os.execv(sys.argv[1], sys.argv[1:])"
STATE, PARENT, STARTED = 0, 1, 19       # in process_fields


def process_fields(pid):
    """What the kernel says of the process PID (/proc/PID/stat) after its name, or None."""
    try:
        with open("/proc/%s/stat" % pid) as f:
            stat = f.read()
        return stat[stat.rindex(")") + 2:].split()
    except (OSError, ValueError):
        return None


def descendants(pid):
    """Every process below PID."""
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
    return fields is not None and fields[STATE] not in ("Z", "X")


def end_game(game):
    """Ends the run of GAME before its time limit, with its whole report: link.py, which started it, takes an interrupt
    as it takes the time limit. Where another program started the game (a check's), the game itself is asked to end."""
    parent = (process_fields(game) or [None] * 2)[PARENT]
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
    """Ends a harness that is still going, by its own answer to SIGTERM, which stops link.py and the game and deletes
    the scratch root. Where that takes more than WAIT seconds it is killed with everything under it (link.py and the
    game are in a group of their own, which would outlive it)."""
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
