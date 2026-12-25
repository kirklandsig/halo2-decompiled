"""Running the Linux program: its start, its time limit, Ctrl+C and its end."""

import os
import resource
import signal
import subprocess
import threading
import time

from .common import environment, find_tool
from .progress import ProgressReader
from .run_endings import TIME_GRACE, TIME_SIGNAL
from .run_files import TRACE_CALLS
from .run_threads import SNAPSHOT_TRIES, read_maps, stop_and_snapshot, thread_census, thread_snapshot
from .streams import stream_readers
from .tag_folder import HELD

WAIT_STEP = 0.25                # how often a run's wait looks for its end and for a noted Ctrl+C
STACK_LIMIT_LEAST = 64          # KB: the least --stack-limit
PR_SET_PDEATHSIG = 1            # prctl's option for the signal a process gets when its parent ends


class InterruptNotes(object):
    """Ctrl+C noted, not raised, from here to close(): it only adds its time to .times. Raised just after a wait had
    collected a program's end, KeyboardInterrupt loses the program's status; so a wait that must keep it looks at the notes
    instead. Only Python's own handler is replaced, and only on the main thread."""

    def __init__(self):
        self.times = []
        self.taken = 0
        main = threading.current_thread() is threading.main_thread()
        self.before = signal.getsignal(signal.SIGINT) if main else None
        self.noting = self.before is signal.default_int_handler
        if self.noting:
            signal.signal(signal.SIGINT, self.note)

    def note(self, signum, frame):
        self.times.append(time.monotonic())

    def take(self):
        """The times of the interrupts noted since the last take."""
        new = self.times[self.taken:]
        self.taken += len(new)
        return new

    def close(self):
        if self.noting:
            self.noting = False
            signal.signal(signal.SIGINT, self.before)


def hold_interrupt():
    """Ctrl+C ignored until release_interrupt, which takes what this returns (None off the main thread, which alone can
    change it)."""
    if threading.current_thread() is not threading.main_thread():
        return None
    before = signal.signal(signal.SIGINT, signal.SIG_IGN)
    return before if before is not None else signal.SIG_DFL


def release_interrupt(held):
    if held is not None:
        signal.signal(signal.SIGINT, held)


def ends_with_link(env, first):
    """What a run's program does before it starts (Popen's preexec_fn): it asks the system for TIME_SIGNAL for the moment
    link.py is gone, then calls first. A link.py that is killed would else leave a game behind that nobody sees. A game in a
    window is left alone: there a closed terminal ends link.py and the game with one signal each, and a second one would stop
    the game before its save is written."""
    if env.get("HALO2_PORT_WINDOW", "0") not in ("", "0"):
        return first
    try:
        import ctypes
        prctl = ctypes.CDLL(None).prctl
    except (ImportError, OSError, AttributeError):
        return first
    link = os.getpid()

    def begin():
        prctl(PR_SET_PDEATHSIG, TIME_SIGNAL, 0, 0, 0)
        if os.getppid() != link:         # gone already
            os.kill(os.getpid(), signal.SIGKILL)
        if first:
            first()
    return begin


def started_image(cmd, cwd, env, first=None):
    """The started process of a program, which ignores the terminal's interrupt, so that only link.py takes it, and ends when
    link.py is gone. first: called in it before the program."""
    held = hold_interrupt()
    env = dict(environment(), **(env or {}))
    try:
        return subprocess.Popen(cmd, cwd=str(cwd), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                env=env, stdin=subprocess.DEVNULL, preexec_fn=ends_with_link(env, first),
                                pass_fds=tuple(HELD))
    finally:
        release_interrupt(held)


def stack_limiter(limit):
    """What sets a program's own stack limit, in bytes, before it starts; None for link.py's."""
    if limit is None:
        return None
    hard = resource.getrlimit(resource.RLIMIT_STACK)[1]
    soft = limit if hard == resource.RLIM_INFINITY else min(limit, hard)
    return lambda: resource.setrlimit(resource.RLIMIT_STACK, (soft, hard))


def run_children(pid):
    """The processes pid started (its main thread's children)."""
    try:
        return [int(k) for k in open("/proc/%d/task/%d/children" % (pid, pid)).read().split()]
    except (OSError, ValueError):
        return []


class Run(object):
    """One run of a program: what it is given, and after go() how it ended and what was read of it.

    Given: words, its command line; env, variables added to its environment; trace, a file for the files it opens (it then
    runs under strace, which writes their names there and nothing they hold); fields, progress_fields' counters; sampler, a
    Sampler for --sample; stack_limit, in bytes; table, thread_table's, to know its threads by; notes, the caller's
    InterruptNotes; early, the EarlyRun that has started it already.

    After go(): status, its exit status, None when the time limit or Ctrl+C ended it; out and err, its two streams; stamps,
    [(seconds, line)] of the lines STAMPED_LINE_RE knows; progress, the counters' rows; maps, its memory map as last read;
    threads and census, its threads as the time limit found them; ended, for a run ended from here, how: "status" (None when
    it had to be killed), "seconds" after the signal, "killed", "again" (a second Ctrl+C) and, for Ctrl+C, "interrupted", the
    seconds it had run."""

    def __init__(self, program, folder, seconds, words=(), env=None, trace=None, fields=(), sampler=None,
                 stack_limit=None, table=None, notes=None, early=None):
        self.command, self.folder, self.seconds = [str(program)] + list(words), folder, seconds
        self.env, self.trace, self.fields, self.sampler = env, trace, fields, sampler
        self.stack_limit, self.table, self.notes, self.early = stack_limit, table, notes, early
        if trace:
            self.command = [find_tool("strace") or "strace", "-f", "-qq", "-e", "trace=" + ",".join(TRACE_CALLS),
                            "-e", "signal=none", "-s", "4096", "-o", str(trace)] + self.command
        self.status, self.out, self.err = None, "", ""
        self.stamps, self.progress, self.maps, self.threads, self.census, self.ended = [], [], [], [], {}, {}
        self.pressed = []           # the times of the Ctrl+C that ended the last wait

    def go(self):
        """Runs the program to its end or to the time limit, where it gets TIME_SIGNAL: its handler reports where it was,
        port/link/time_limit.c ends it through exit, and it is killed if it is still going TIME_GRACE seconds later. Ctrl+C
        ends it the same way. One that comes at the moment the program ends by itself changes nothing here: it is left in the
        caller's notes, or raised once the end is collected. However go() is left, no program stays behind."""
        own = self.notes is None
        if own:
            self.notes = InterruptNotes()
        late = False
        try:
            try:
                self.proc = self.early.proc if self.early is not None else \
                    started_image(self.command, self.folder, self.env, stack_limiter(self.stack_limit))
            except OSError as e:
                self.err = str(e)
                return self
            try:
                self.watch_to_the_end()
            finally:
                if self.proc.poll() is None:
                    self.kill()
                    self.wait(5)
            late = own and bool(self.notes.take())
            return self
        finally:
            if own:
                self.notes.close()
                if late:
                    raise KeyboardInterrupt

    def watch_to_the_end(self):
        """The run from its start to its end: its streams, counters and samples read beside the wait."""
        self.began = self.early.t0 if self.early is not None else time.monotonic()
        self.streams = self.early.streams if self.early is not None else stream_readers(self.proc, self.began)
        module = self.sampler is not None and self.sampler.module
        if self.sampler is not None:
            self.sampler.last = self.began          # the first sample one interval after the start
        if module:
            self.sampler.streams = self.streams
            self.sampler.run_module("begin", self.proc.pid, 0.0)
        self.reader = ProgressReader(self.proc, self.fields, bool(self.trace), self.maps, self.sampler, self.began)
        self.reader.start()
        limit = self.seconds
        if self.early is not None and limit is not None:
            limit = max(WAIT_STEP, limit - (time.monotonic() - self.began))
        if self.wait(limit):
            self.status = self.proc.returncode
        else:
            self.end()
        self.stop_reader()
        self.progress.extend(self.reader.rows)
        self.stamps.extend(self.streams[1].stamps)
        if module:
            self.sampler.run_module("end", self.proc.pid, time.monotonic() - self.began)
        self.out, self.err = (stream.text().decode("latin-1") for stream in self.streams)

    def wait(self, limit):
        """Whether the program ended within limit seconds (None: no limit) and before a Ctrl+C, whose times self.pressed then
        holds. Its end comes first: a step that collects it says so whatever came at that moment."""
        self.pressed = []
        until = None if limit is None else time.monotonic() + limit
        try:
            while True:
                step = WAIT_STEP if until is None else min(WAIT_STEP, until - time.monotonic())
                if step <= 0:
                    return False
                try:
                    self.proc.wait(timeout=step)
                    for stream in self.streams:
                        stream.join(5)
                    return True
                except subprocess.TimeoutExpired:
                    self.pressed.extend(self.notes.take())
                if self.pressed:
                    return False
        except KeyboardInterrupt:           # raised by a handler of the caller's own
            self.pressed.append(time.monotonic())
            return False

    def end(self):
        """The end of a run at its time limit or at Ctrl+C: its threads are read, then it gets the signal."""
        if self.pressed:
            self.ended["interrupted"] = max(0.0, self.pressed[0] - self.began)
        held = hold_interrupt()             # a second Ctrl+C waits while the run is read and signalled
        try:
            self.stop_reader()
            pid = self.proc.pid
            if self.trace:
                pid = (run_children(pid) or [pid])[0]
            self.read_threads(pid)
            self.maps[:] = read_maps(pid) or self.maps
            try:
                os.kill(pid, TIME_SIGNAL)
            except OSError:
                pass
        finally:
            release_interrupt(held)
        signalled = time.monotonic()
        if self.wait(TIME_GRACE):
            self.ended.update(status=self.proc.returncode, seconds=time.monotonic() - signalled, killed=False)
            return
        again = bool(self.pressed)
        self.kill()
        self.wait(None)
        self.ended.update(status=None, seconds=time.monotonic() - signalled, killed=True, again=again)

    def read_threads(self, pid):
        """The threads before the signal. A running thread gives no registers, so a main thread caught between two waits is
        read again, up to SNAPSHOT_TRIES times, and at last with the run stopped (not under strace, which would take the stop
        for its own)."""
        for _ in range(SNAPSHOT_TRIES):
            threads = thread_snapshot(pid)
            if not any(is_main and call is None for _, is_main, call, *_ in threads):
                break
            time.sleep(0.02)
        if not self.trace and any(thread[2] is None for thread in threads):
            threads = stop_and_snapshot(pid, threads)
        self.threads.extend(threads)
        self.census.update(thread_census(pid, self.table))

    def stop_reader(self):
        self.reader.done.set()
        self.reader.join(5)

    def kill(self):
        """Kills the program; under strace the program first, which strace's end would leave running."""
        for child in run_children(self.proc.pid) if self.trace else ():
            try:
                os.kill(child, signal.SIGKILL)
            except OSError:
                pass
        try:
            self.proc.kill()
        except OSError:
            pass
