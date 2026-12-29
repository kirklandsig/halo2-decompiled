"""Start the Linux program and follow it until it exits, reaches its time limit or gets Ctrl+C.

Start with Run.go. Run.watch_to_the_end collects output and samples while Run.wait watches for exit
or an interrupt. Run.end records the threads and stops the program when the wait ends early."""

import os
import resource
import signal
import subprocess
import threading
import time

from .common import environment, find_tool
from .progress import ProgressReader, child_ids
from .run_endings import TIME_GRACE, TIME_SIGNAL
from .run_files import TRACE_CALLS, TRACE_STRING_BYTES
from .run_threads import SNAPSHOT_TRIES, read_maps, stop_and_snapshot, thread_census, thread_snapshot
from .streams import stream_readers
from .tag_folder import HELD

WAIT_STEP = 0.25                # how often a run's wait looks for its end and for a noted Ctrl+C
CLEANUP_WAIT_SECONDS = 5
READER_JOIN_SECONDS = 5
SNAPSHOT_RETRY_SECONDS = 0.02
STACK_LIMIT_LEAST = 64          # KB: the least --stack-limit
PR_SET_PDEATHSIG = 1            # prctl's option for the signal a process gets when its parent ends


class InterruptNotes(object):
    """Record Ctrl+C times until close() so a wait can collect the program's exit status first.
    A KeyboardInterrupt just as the wait returns can lose that status.
    Replace only Python's default interrupt handler, and only on the main thread."""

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
    """Return a Popen preexec_fn that requests TIME_SIGNAL when link.py dies, then calls first if supplied.
    Return first unchanged if prctl is unavailable or HALO2_PORT_WINDOW is nonempty and differs from "0".
    Closing the terminal already signals a windowed game, and a second signal could interrupt its save."""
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
    """Start the child and return its Popen object.
    On the main thread, ignore Ctrl+C so the child inherits that setting, then restore the parent's handler.
    Other threads leave the handler unchanged. ends_with_link arranges what happens if link.py dies.
    first runs in the child before the program starts. The child inherits the lock on the tag's folder (HELD),
    so the folder can stay locked after link.py exits."""
    held = hold_interrupt()
    env = dict(environment(), **(env or {}))
    try:
        return subprocess.Popen(cmd, cwd=str(cwd), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                env=env, stdin=subprocess.DEVNULL, preexec_fn=ends_with_link(env, first),
                                pass_fds=tuple(HELD))
    finally:
        release_interrupt(held)


def stack_limiter(limit):
    """Return a function that sets the child's soft stack limit before the program starts.
    The limit is in bytes and cannot exceed the hard limit. If limit is None, return None
    so the child inherits link.py's stack limit."""
    if limit is None:
        return None
    hard = resource.getrlimit(resource.RLIMIT_STACK)[1]
    soft = limit if hard == resource.RLIM_INFINITY else min(limit, hard)
    return lambda: resource.setrlimit(resource.RLIMIT_STACK, (soft, hard))


def run_children(pid):
    """The processes pid started (its main thread's children)."""
    try:
        return [int(child) for child in child_ids(pid)]
    except (OSError, ValueError):
        return []


class Run(object):
    """Run a program in folder for up to seconds, or follow a program already started by early.

    words supplies arguments and env adds environment variables. trace names the strace log of file opens.
    fields and sampler select counters and samples. stack_limit is in bytes. table identifies threads.
    notes lets the caller collect interrupts that arrive as the program ends.

    After go(), out and err hold the streams and stamps holds (seconds, line) pairs for selected stderr lines.
    progress holds counter readings and maps holds the last memory map.

    status holds the program's own exit status if it exits during the first wait.
    If the program fails to start, status stays None, err holds the error and ended stays empty.
    began, the time of the start by time.monotonic(), is then not set.
    If the time limit or Ctrl+C stops the run, status also stays None.
    threads and census describe the threads before the signal. ended records the subsequent status, seconds
    after the signal and whether the program was killed. Its interrupted entry gives the time of Ctrl+C from the start.
    Its again entry records whether Ctrl+C cut short the wait for exit."""

    def __init__(self, program, folder, seconds, words=(), env=None, trace=None, fields=(), sampler=None,
                 stack_limit=None, table=None, notes=None, early=None):
        self.command, self.folder, self.seconds = [str(program)] + list(words), folder, seconds
        self.env, self.trace, self.fields, self.sampler = env, trace, fields, sampler
        self.stack_limit, self.table, self.notes, self.early = stack_limit, table, notes, early
        if trace:
            self.command = [find_tool("strace") or "strace", "-f", "-qq", "-e", "trace=" + ",".join(TRACE_CALLS),
                            "-e", "signal=none", "-s", str(TRACE_STRING_BYTES), "-o", str(trace)] + self.command
        self.status, self.out, self.err = None, "", ""
        self.stamps, self.progress, self.maps, self.threads, self.census, self.ended = [], [], [], [], {}, {}
        self.pressed = []           # the times of the Ctrl+C that ended the last wait

    def go(self):
        """Runs the program to its end or to the time limit, where it gets TIME_SIGNAL. Its handler reports where it was
        and asks port/link/time_limit.c to end it through exit. If the request fails or that file is absent, the handler
        ends it directly. The program is killed if it is still going TIME_GRACE seconds after the signal. Ctrl+C
        ends it the same way. If the wait collects the program's own exit first, a simultaneous Ctrl+C stays in the
        caller's notes or is raised once the end is collected. If the wait collects Ctrl+C first, ended records it.
        On leaving go(), if the process is still running, try to kill it and wait up to CLEANUP_WAIT_SECONDS."""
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
                    self.wait(CLEANUP_WAIT_SECONDS)
            late = own and bool(self.notes.take())
            return self
        finally:
            if own:
                self.notes.close()
                if late:
                    raise KeyboardInterrupt

    def watch_to_the_end(self):
        """Collect the program's output, counters and samples while waiting for it to finish.
        The stream readers start before the optional begin call to the module named by --sample-module.
        The counter reader starts next. The optional end call comes after the run."""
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
        self.out, self.err = (stream.joined_bytes().decode("latin-1") for stream in self.streams)

    def wait(self, limit):
        """Return True if the program exits, False on timeout or Ctrl+C. None means no time limit.
        Check for interrupts only after a wait times out, so a completed wait keeps the exit status.
        self.pressed holds the times of interrupts that end this wait."""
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
                        stream.join(READER_JOIN_SECONDS)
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
        held = hold_interrupt()             # Ignore Ctrl+C while reading the threads and sending the signal.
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
        """Record the threads before sending the signal. Retry up to SNAPSHOT_TRIES readings while the main
        thread is running and its registers are unavailable. If any thread still lacks registers, stop the
        process briefly to read it again, except under strace, which would intercept the stop."""
        for _ in range(SNAPSHOT_TRIES):
            threads = thread_snapshot(pid)
            if not any(is_main and call is None for _, is_main, call, *_ in threads):
                break
            time.sleep(SNAPSHOT_RETRY_SECONDS)
        if not self.trace and any(thread[2] is None for thread in threads):
            threads = stop_and_snapshot(pid, threads)
        self.threads.extend(threads)
        self.census.update(thread_census(pid, self.table))

    def stop_reader(self):
        self.reader.done.set()
        self.reader.join(READER_JOIN_SECONDS)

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
