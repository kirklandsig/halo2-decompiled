"""Sample a running Linux program at the interval set by --sample.

Start with Sampler.take to see when it reads threads, game memory and the frame file.
MemorySampler handles scripts, watches and pictures for both Linux and Windows.
SampleView describes what a --sample-module function can read and how it adds watches."""

import bisect
import contextlib
import importlib.machinery
import importlib.util
import os
import shlex
import signal
import sys
import threading
import time
import traceback
import zlib
from pathlib import Path

from .call_chains import ImageCode
from .common import plural
from .run_files import BMP_HEADER_BYTES, frame_numbers
from .run_threads import read_maps, stand_still, thread_snapshot
from .scripts import read_scripts, script_globals
from .watches import WATCH_LABEL_RE, watch_text, watched_row, WatchList


# At each sample link.py tries to stop the game with SIGSTOP before it copies the thread
# registers and stacks and reads game memory. If it sends SIGSTOP, it sends SIGCONT afterward.
# It skips the stop under strace because strace would intercept it. It also takes the sample
# if it cannot send SIGSTOP. A running thread gives no instruction pointer.
#
# Find callers after the game resumes. Search the first SAMPLE_STACK_BYTES for a chain of frames,
# then follow it through the rest of the copy, up to SAMPLE_STACK_COPY bytes in all.
SAMPLE_STACK_BYTES = 8192
SAMPLE_STACK_COPY = 0x100000

SAMPLE_MODULE_LOG = "sample-module.log"         # what a --sample-module file says, and the tracebacks of its failed calls
SAMPLE_MODULE_KEPT = 5                          # how many failed calls are logged before the log leaves any out
SAMPLE_MODULE_EVERY = 100                       # after those, one failed call in this many is logged
SAMPLE_MODULE_NAME = "port_link_sample_module"
WATCH_ADDED_FILE = "watch-added.tsv"            # the watches added while a run goes, and whether each can be read


class SampleView(object):
    """What the functions of a --sample-module file get:

    words         the option's words after the file
    folder        the tag's folder, where run.txt goes
    sampler       the Sampler; sampler.code.function(address) names a code address, and sampler.chains may be set to "all",
                  "main" or "none": the threads whose callers are worked out from the next sample on
    pid, seconds, number    the run's process (strace in begin and end under tracing), seconds so far, and sample number
                            from 1 (0 in begin and end)
    reads, texts  maps from watch specifications to raw values and their text in watch.tsv
                  In a recorded row, an unreadable value is None in reads and "" in texts.
                  Both maps are empty when the sample has no recorded watch row.
    labels        {LABEL: value} of the watches with one
    game_time     the game's clock, or None
    scripts       (game time, the script threads) as read_scripts gives them, or None
    threads       a list with one row for each thread:
                  (thread id, is the main thread, system call number, stack pointer, place, its callers)
                  The call number is None for a running thread and -1 for a thread stopped in its own code.
    picture       (checksum, pixels not black, distinct colours) of the frame file, or None
    output, errors    the lines the run wrote since the last call, on its two streams
    streams       the two StreamLines, whose chunks hold every line so far
    say(text)     writes a line to the module's log
    watch(spec, ...)    adds watches from the next sample on; returns {spec: why} for those that cannot be read"""


def load_sample_module(text):
    """Load the Python file that --sample-module names. Return (the loaded module, its file's path, the words after it).
    Exit link.py with a message, before anything is built, if the value cannot be read, the file is missing or does not
    load, or it has no sample function."""
    try:
        words = shlex.split(text)
    except ValueError as e:
        sys.exit("--sample-module: %s" % e)
    if not words:
        sys.exit("--sample-module: no file named")
    path = Path(words[0]).resolve()
    if not path.is_file():
        sys.exit("--sample-module: no such file: %s" % words[0])
    try:        # read as Python source whatever its name ends with
        loader = importlib.machinery.SourceFileLoader(SAMPLE_MODULE_NAME, str(path))
        spec = importlib.util.spec_from_loader(SAMPLE_MODULE_NAME, loader)
        mod = importlib.util.module_from_spec(spec)
        sys.modules[SAMPLE_MODULE_NAME] = mod
        spec.loader.exec_module(mod)
    except Exception as e:
        sys.modules.pop(SAMPLE_MODULE_NAME, None)
        sys.exit("--sample-module: %s does not load: %s: %s" % (words[0], type(e).__name__, e))
    if not callable(getattr(mod, "sample", None)):
        sys.exit("--sample-module: %s has no sample(view) function" % words[0])
    return mod, path, words[1:]


def stopped_to_be_read(pid):
    """Ask the run to stop for a sample. True means SIGSTOP was sent, even if the wait timed out."""
    try:
        os.kill(pid, signal.SIGSTOP)
        stand_still(pid)
    except OSError:
        return False
    return True


def sample_reader(memory):
    """Return a reader for the process's memory file. Keep short reads and return None when a read fails."""
    def read(address, size):
        if memory is None or address is None or address <= 0 or size <= 0:
            return None
        try:
            memory.seek(address)
            return memory.read(size)
        except (OSError, ValueError, OverflowError):
            return None
    return read


class MemorySampler(WatchList):
    """Read what a Linux and a Windows sample have in common: the scripts, the watched values and the frame file.
    A subclass calls start_watches once. For each sample it calls begin_sample, sample_memory and picture and appends the
    row to samples."""

    def __init__(self, every, frame_file, script_addrs, bodies):
        self.every, self.frame_file = every, frame_file
        self.script_addrs, self.bodies = script_addrs, bodies
        self.samples, self.last, self.now = [], 0.0, None

    def due(self, now):
        """Return True when the interval has elapsed and save the caller's clock reading for take."""
        self.now = now
        return now - self.last >= self.every

    def begin_sample(self, seconds):
        """Record when the sample began and include any watches added since the last one."""
        self.last = time.monotonic() if self.now is None else self.now
        self.look_for_watches(seconds)

    def sample_memory(self, read, seconds):
        """Record script bodies and watched values and return the game clock and script threads if available."""
        scripts = read_scripts(read, self.script_addrs) if self.script_addrs else None
        if self.bodies is not None:
            self.bodies.take(read, self.script_addrs, seconds, scripts[0] if scripts else None)
        values = watched_row(read, self.watches) if self.watches else None
        if values is not None:
            self.watched.append((seconds, values))
        return scripts

    def picture(self):
        """Return (hex CRC32 of the bytes after the 54-byte header, nonblack pixel count, distinct colour count)
        or None if the frame is unavailable."""
        if self.frame_file is None:
            return None
        try:
            raw = Path(self.frame_file).read_bytes()
            # frame_numbers reads the file again. Check the bytes used for the checksum too, in case the frame changed.
            numbers = frame_numbers(self.frame_file) if raw[:2] == b"BM" else None
        except OSError:
            return None
        return ("%08x" % (zlib.crc32(raw[BMP_HEADER_BYTES:]) & 0xffffffff), numbers[2], numbers[3]) if numbers else None


class Sampler(MemorySampler):
    """Sample a Linux process every `every` seconds.
    Each entry in samples is (elapsed seconds, thread rows, scripts, picture).
    A thread row holds (id, is main, system call number, stack pointer, instruction pointer, callers).
    The call number is None for a running thread and -1 for a thread stopped in its own code.
    scripts is (game time, script threads) or None. picture is (checksum, nonblack pixels, distinct colours) or None.
    held records each stop's duration in seconds. Set chains to "all", "main" or "none" between samples
    to choose which threads get call chains.
    Initialization clears the watch log and any active module's log."""

    def __init__(self, image, every, unlink=None, symbol_sources=None, frame_file=None, watch=(), bodies=None,
                 module=None, module_log=None, watch_file=None, watch_log=None):
        self.chains, self.held, self.stops = "all", [], 0
        self.kept = {}                  # chain_rows: each thread's place, stack and callers at the last sample
        self.ends, self.ends_of = [], None      # mapping_ends: the last read, and the threads it was read for
        self.code = ImageCode(image, unlink, symbol_sources)
        super().__init__(every, frame_file, script_globals(image), bodies)
        self.start_watches(image, None, watch, watch_file, watch_log)
        # --sample-module: (the module, its path, the option's words), its log, its calls, the run's two streams, how many of
        # their lines it has seen, and a lock, since the run's end may come during a sample's call
        self.module, self.module_log, self.module_runs = module, module_log, []
        self.streams, self.streams_seen, self.module_raised = None, [0, 0], 0
        self.module_lock = threading.Lock()
        if module and module_log is not None:
            open(module_log, "w").close()

    def take(self, pid, seconds, may_stop):
        """Record threads and memory, stopping the game when possible. Resume it before finding callers."""
        self.begin_sample(seconds)
        stack_bytes = self.stack_copy_size(pid)
        began = time.monotonic()
        stopped = may_stop and stopped_to_be_read(pid)
        try:
            threads, scripts = thread_snapshot(pid, stack_bytes), self.read_memory(pid, seconds)
        finally:
            if stopped:
                self.stops += 1
                try:
                    os.kill(pid, signal.SIGCONT)
                except OSError:
                    pass
                self.held.append(time.monotonic() - began)
        self.samples.append((seconds, self.chain_rows(threads, self.chains), scripts, self.picture()))
        if self.module:
            self.run_module("sample", pid, seconds)

    def stack_copy_size(self, pid):
        """Return the function thread_snapshot calls with (is_main, sp) to get the stack copy size in bytes."""
        chains = self.chains
        ends = self.mapping_ends(pid) if chains != "none" else []

        def stack_bytes(is_main, sp):
            if chains == "none" or chains == "main" and not is_main:
                return 0
            # The first saved mapping end above sp usually marks the end of this stack.
            # A stack created after we read the map may end sooner.
            i = bisect.bisect_right(ends, sp)
            return min(ends[i] - sp, SAMPLE_STACK_COPY) if i < len(ends) else SAMPLE_STACK_BYTES
        return stack_bytes

    def read_memory(self, pid, seconds):
        """Return (game time, script threads) or None if the script globals are missing.
        Record requested script bodies and watched values separately on the sampler."""
        try:
            memory = open("/proc/%d/mem" % pid, "rb")
        except OSError:
            memory = contextlib.nullcontext()

        with memory as mem:
            return self.sample_memory(sample_reader(mem), seconds)

    def mapping_ends(self, pid):
        """Where the run's mappings end, in order, read before a sample stops it when the thread list changes or cannot
        be read. A stack's end stays while its thread lives, and a game's map takes long to read."""
        try:
            tids = set(os.listdir("/proc/%d/task" % pid))
        except OSError:
            tids = None
        if tids is None or tids != self.ends_of:
            self.ends, self.ends_of = [m[1] for m in read_maps(pid)], tids
        return self.ends

    def chain_rows(self, threads, chains):
        """A sample's rows, each thread's copied stack made into its call chain, for the threads that chains names. The run
        goes on meanwhile, so nothing of it is read. A thread whose place and stack are the last sample's keeps that chain."""
        copies = sorted((sp, data) for tid, is_main, nr, sp, pc, data in threads if data)
        starts = [c[0] for c in copies]

        def copied(addr, n):
            # call_chain's read of a stack past the bytes it searches
            i = bisect.bisect_right(starts, addr) - 1
            if i < 0:
                return None
            at = addr - starts[i]
            return copies[i][1][at:at + n] if at + n <= len(copies[i][1]) else None
        rows, kept = [], {}
        for tid, is_main, nr, sp, pc, data in threads:
            chain = []
            if sp is not None and (chains == "all" or chains == "main" and is_main):
                before = self.kept.get(tid)
                if before is not None and before[0] == (sp, pc, data):
                    chain = before[1]
                else:
                    chain = self.code.call_chain(sp, pc, data[:SAMPLE_STACK_BYTES], copied)
                kept[tid] = ((sp, pc, data), chain)
            rows.append((tid, is_main, nr, sp, pc, chain))
        self.kept = kept
        return rows

    def module_view(self, pid, seconds, sample):
        """Build the SampleView for one call of the module. It has the newest sample's reads if sample is true, and none of
        them in begin and end. It always has the streams' new lines and counts them as seen, so build one view for a call."""
        view = SampleView()
        view.words = list(self.module[2])
        view.folder = Path(self.module_log).parent if self.module_log is not None else None
        view.sampler, view.pid, view.seconds = self, pid, seconds
        view.number = len(self.samples) if sample else 0
        view.say = self.module_say
        view.watch = lambda *specs: self.add_watches(specs, seconds)
        view.scripts, view.threads, view.picture = None, [], None
        view.reads, view.texts, view.labels = {}, {}, {}
        if sample and self.samples:
            row = self.samples[-1]
            view.threads, view.scripts, view.picture = list(row[1]), row[2], row[3]
            if self.watches and self.watched and self.watched[-1][0] == row[0]:
                for (spec, _, _, kind), value in zip(self.watches, self.watched[-1][1]):
                    view.reads[spec] = value
                    view.texts[spec] = watch_text(value, kind)
                    label = WATCH_LABEL_RE.match(spec.strip())
                    if label:
                        view.labels[label.group(1)] = value
        view.game_time = view.scripts[0] if view.scripts else None
        lines = []
        for i in (0, 1):
            st = self.streams[i] if self.streams else None
            n = len(st.chunks) if st is not None else 0
            lines.append([c.decode("latin-1").rstrip("\n") for c in st.chunks[self.streams_seen[i]:n]] if n else [])
            self.streams_seen[i] = n
        view.output, view.errors = lines
        view.streams = tuple(self.streams) if self.streams else ()
        return view

    def module_say(self, text):
        """A line of a --sample-module file's own in its log."""
        if self.module_log is not None:
            with open(self.module_log, "a") as log:
                log.write(str(text).rstrip("\n") + "\n")

    def run_module(self, which, pid, seconds):
        """Call begin, sample or end if the module defines it.
        Record (which, seconds, last error line or None, duration) in module_runs for every call.
        Log tracebacks for the first SAMPLE_MODULE_KEPT failures and every SAMPLE_MODULE_EVERYth failure."""
        call = getattr(self.module[0], which, None)
        if call is None:
            return
        with self.module_lock:
            t, error = time.monotonic(), None
            try:
                call(self.module_view(pid, seconds, which == "sample"))
            except Exception:
                text = traceback.format_exc()
                error = text.strip().splitlines()[-1]
                self.module_raised += 1
                if self.module_raised <= SAMPLE_MODULE_KEPT or self.module_raised % SAMPLE_MODULE_EVERY == 0:
                    self.module_say("== %s at %.3f s raised (%d so far):\n%s" % (
                        which, seconds, self.module_raised, text))
            self.module_runs.append((which, seconds, error, time.monotonic() - t))

    def module_words(self):
        """run.txt's words for --sample-module's calls."""
        runs = [r for r in self.module_runs if r[0] == "sample"]
        others = [r[0] for r in self.module_runs if r[0] != "sample"]
        bad = [r for r in self.module_runs if r[2] is not None]
        return "the sample module (%s) called %d time%s%s, %s, the longest %.2f s (%s)" % (
            " ".join([str(self.module[1])] + list(self.module[2])), len(runs), plural(len(runs)),
            " and for its %s" % " and ".join(others) if others else "",
            "no call raised" if not bad else "%d raised (the first, %s at %.1f s: %s)" % (
                len(bad), bad[0][0], bad[0][1], bad[0][2][:160]),
            max([r[3] for r in self.module_runs] or [0.0]), SAMPLE_MODULE_LOG)
