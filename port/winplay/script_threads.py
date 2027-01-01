"""Sample the level's script threads while the game runs (--scripts).

Start with ScriptReader.poll_and_sample for sampling, newest for the threads the player uses and write for the report.
WindowsSampler from port/link.py reads the running process through the Watcher without stopping it.
With --scripts and --script-places, Windows startup code suspends one thread at a time to read its location.
Each script thread read gives the script, sleep state and stack frames, innermost first. An innermost
function can show part of a wait. At FAULTS_MOST faults, later polls skip sampling and the run continues."""

import collections
import os
import time
from pathlib import Path

from winplay.memory import Watcher, told_fault
from winplay.paths import wine_path

SCRIPTS_EVERY = 2.0             # --scripts' default: seconds between two reads
# Report the first 40 drops in game time that exceed 50 ticks between successive readings.
TIME_BACK, TIMES_BACK_KEPT = 50, 40
FAULTS_MOST = 20                # skip later polls once the reader has this many faults
LIVE_HEAD = "seconds\tgame time\tthread\tkind\tscript\tsleep\tevaluating (innermost first)\tthe innermost frame's expression\n"

# a script's thread at one read. Its innermost frame: the function and what that evaluates; and the functions of all frames,
# the innermost first
LevelThread = collections.namedtuple("LevelThread", "id script function expression sleep functions")
ThreadWords = collections.namedtuple("ThreadWords", "id kind script sleep frames expression")     # the same for the tables
# One of the sampler's samples is (run second, rows of the Windows threads, scripts, picture). scripts is (game time, script
# threads) or None. A frame has the four parts that whole_frame() gives. These two stand for a missing sample and frame
NO_SAMPLE, NO_FRAME = (None, None, (None, ()), None), (None,) * 4


def function_words(code, evaluator, index):
    """Name a script function as "NAME (function INDEX)". EVALUATOR is the address of the game code that computes
    the result. NAME is that code's name in the image's map, or "?" when there is none."""
    fn = code.function(evaluator) if evaluator else None
    return "%s (function %d)" % (fn[1].split("(")[0].split()[-1] if fn else "?", index)


def script_expression(code, t):
    """Write an expression in one line, with CODE to name its functions. T is the expression as port/link.py's reader gives
    it: ("call", index, evaluator, [arguments]), ("script", index, [arguments]), ("global", index), ("value", type, value)
    or ("...",) for a part that was cut off or not read."""
    kind, *more = t
    if kind == "global":
        return "global %d" % tuple(more)
    if kind == "value":
        _, value = more
        return "0x%x" % value
    if kind not in ("call", "script"):
        return "..."
    number, *evaluator, arguments = more
    head = function_words(code, *evaluator, number) if kind == "call" else "script %d" % number
    return head + ("[" + ", ".join(script_expression(code, a) for a in arguments) + "]" if arguments else "")


def whole_frame(frame):
    """A frame of linker/scripts.py's Thread at its full length: (kind, number, evaluator, expression), None for what this
    kind does not have."""
    return (*frame, None, None, None)[:4]


class ScriptReader:
    """Samples the level's script threads during one run using the port/link.py module passed as link.
    bodies requests every script body. live names the table of thread changes, deleted at the start.
    places names the file used to request the Windows threads' locations from the program."""

    def __init__(self, link, map_file, every=SCRIPTS_EVERY, bodies=False, live=None, places=None):
        self.link, self.every, self.live = link, every, live
        self.requests = link.WindowsPlaceRequests(places, os.path.join(os.path.dirname(places), "stderr.txt")) \
            if places and hasattr(link, "WindowsPlaceRequests") else None
        # A link module can read scripts without accepting the requests keyword for Windows thread locations.
        self.sampler = link.WindowsSampler(Path(map_file), every, None, (), link.ScriptBodies(None) if bodies else None,
                                           **({"requests": self.requests} if self.requests else {}))
        self.base_set = False       # whether the sampler knows where the image is
        self.faults, self.fault = 0, None
        self.shown = {}             # the live table's threads: last change key for each, ignoring wake-up ticks
        self.drop(live)             # (a run started again begins its rows again)
        self.problem = None if self.sampler.script_addrs else \
            "the image's map lacks the script runtime's globals (%s)" % ", ".join(link.SCRIPT_GLOBALS)

    @staticmethod
    def drop(path):
        if path and os.path.exists(str(path)):
            os.unlink(str(path))

    def environment(self, env):
        """Delete any old request file and add its setting to ENV in place."""
        if self.requests:
            self.drop(self.requests.file)
            env[self.link.WINDOWS_PLACES_FILE_SETTING] = wine_path(str(self.requests.file))
        return env

    # ---- the reads

    def guarded(self, what):
        """Call what() and return True on success. On failure, record the exception and return False."""
        try:
            what()
            return True
        except Exception as e:
            self.faults += 1
            self.fault = told_fault(e)
            return False

    def poll_and_sample(self, watcher, second):
        """Collect any pending thread locations, then sample if due.
        The monotonic clock sets the interval. The run's elapsed time, second, dates the sample."""
        s = self.sampler
        if not s.script_addrs or watcher is None or watcher.mem is None or self.faults >= FAULTS_MOST:
            return
        if not self.base_set:
            s.move_base(watcher.base)
            self.base_set = True
        if self.requests:           # (the answer to the request that is out, before a new read)
            self.guarded(lambda: s.poll(watcher.pid))
        if not s.due(time.monotonic()):
            return

        def read():
            s.take(lambda address, size: Watcher._read(watcher.mem, address, size), round(second, 3))
            if self.live:
                self.note_live(s.samples[-1])
        if not self.guarded(read):
            s.last = time.monotonic()

    def finish(self, pid):
        """After the program's end: the request still out is answered or dropped."""
        if self.requests:
            self.guarded(lambda: self.sampler.poll(pid, last=True))
            self.drop(self.requests.file)

    def note_live(self, sample):
        """Append a row when a thread appears, changes or disappears.
        Ignore changes to the wake-up tick while the thread remains asleep until a tick."""
        second, _, scripts, _ = sample
        game_time, _ = scripts or ("", None)
        at, now, rows = ("%.1f" % second, game_time), dict((t.id, t) for t in self.threads(sample)), []
        for thread, t in now.items():
            key = t._replace(sleep="until a tick" if t.sleep.startswith("until tick") else t.sleep)
            if self.shown.get(thread) != key:
                self.shown[thread] = key
                rows.append(at + t)
        for thread in [t for t in self.shown if t not in now]:
            del self.shown[thread]
            rows.append(at + (thread, "", "", "gone", "", ""))
        if rows:
            fresh = not os.path.exists(self.live)
            with open(self.live, "a") as f:
                f.write((LIVE_HEAD if fresh else "") + "".join(
                    "\t".join("" if x is None else str(x) for x in r) + "\n" for r in rows))

    # ---- what they gave

    def threads(self, sample):
        """A read's threads in words, each a ThreadWords."""
        _, _, scripts, _ = sample
        if not scripts:
            return []
        code, kinds, (game_time, threads), got = self.sampler.code, self.link.HS_THREAD_KINDS, scripts, []
        for thread, kind, script, sleep, _, frames in threads:
            calls = [whole_frame(frame) for frame in frames]
            words = [function_words(code, evaluator, number) if what == "function" else
                     "script %d" % number if what == "script" else
                     "a value" for what, number, evaluator, _ in calls]
            _, _, _, expression = calls[0] if calls else NO_FRAME
            got.append(ThreadWords("0x%08x" % thread, kinds[kind] if kind < len(kinds) else str(kind), script,
                                   self.link.sleep_words(sleep, game_time), " <- ".join(words),
                                   "" if expression is None else script_expression(code, expression)))
        return got

    def last_read(self):
        """Return the newest sample with script data, or None. Its thread list may be empty."""
        for sample in reversed(self.sampler.samples):
            _, _, scripts, _ = sample
            if scripts:
                return sample
        return None

    def newest(self):
        """Return (threads, run second) for the latest script sample, or ([], None) before the first.
        Each thread is a LevelThread. Missing expressions and non-function frames give None."""
        (second, _, (_, threads), _), got = self.last_read() or NO_SAMPLE, []
        for thread in threads:
            functions = [number if kind == "function" else None for kind, number, *_ in map(whole_frame, thread.frames)]
            _, _, _, expression = whole_frame(thread.frames[0]) if thread.frames else NO_FRAME
            got.append(LevelThread(thread.id, thread.script, functions[0] if functions else None, expression, thread.sleep,
                                   functions))
        return got, second

    def game_time(self):
        """The newest read's game time in ticks, or None."""
        _, _, (game_time, _), _ = self.last_read() or NO_SAMPLE
        return game_time

    def spans(self):
        """Return one row for each pair of thread ID and script index, sorted by first second and then script index.
        Each row is [script, kind, first second, last second, sample count]. The thread ID groups
        the samples but does not appear in the row."""
        seen = {}
        for sample in self.sampler.samples:
            second, *_ = sample
            for t in self.threads(sample):
                _, _, first, _, count = seen.get((t.id, t.script), (None, None, second, None, 0))
                seen[t.id, t.script] = [t.script, t.kind, first, second, count + 1]

        def begun(span):
            script, _, first, *_ = span
            return first, script
        return sorted(seen.values(), key=begun)

    def write(self, run_dir):
        """Write the sample tables with port/link.py and return the script thread summary for the report.
        With no samples, return the reader's settings and status without writing tables."""
        s = self.sampler
        got = {"every": self.every, "reads": len(s.samples), "problem": self.problem, "faults": self.faults,
               "fault": self.fault, "bodies": s.bodies is not None}
        if self.requests:
            got.update({"places": self.requests.words(), "reads with threads": sum(1 for _, threads, *_ in s.samples if threads)})
        if not s.samples:
            return got
        try:
            got["note"] = self.link.write_samples(Path(run_dir), s, lambda a: "0x%x" % a, lambda fn: False)[0]
        except Exception as e:
            got["note"] = "link.py's writer failed (%s)" % told_fault(e)
        last = self.last_read()
        last_second, _, (last_time, _), _ = last or NO_SAMPLE
        times = [(second, scripts[0]) for second, _, scripts, _ in s.samples if scripts and scripts[0] is not None]
        got.update({
            "last second": last_second, "last game time": last_time,
            "last": [list(t) for t in self.threads(last)] if last else [], "spans": self.spans(),
            "game time": [times[0], times[-1]] if times else None,
            # (a level's start, the end of a scene that sets the time again, or a set back to a checkpoint)
            "game time back": [[second, before, after] for (_, before), (second, after) in zip(times, times[1:])
                               if after < before - TIME_BACK][:TIMES_BACK_KEPT]})
        return got


def scripts_text(sc):
    """The report's lines on the script threads. SC is the summary that ScriptReader.write() gave."""
    lines = ["", "the script threads (--scripts, every %g s, port/link.py's reader%s): %d reads%s%s" % (
        sc["every"], " with every script's body" if sc["bodies"] else "", sc["reads"],
        "; %s" % sc["problem"] if sc["problem"] else "",
        "; the reader's own faults: %d, the last %s" % (sc["faults"], sc["fault"]) if sc["faults"] else "")]
    if sc.get("note"):
        lines.append("  %s" % sc["note"])
    if sc.get("places"):
        lines.append("  the threads' places asked of the start-up at each read (--script-places): %s; %d reads have a row a "
                     "thread" % (sc["places"], sc["reads with threads"]))
    if sc.get("game time"):
        (first, tick), (last, end) = sc["game time"]
        lines.append("  the game time: tick %d at %.1f s to tick %d at %.1f s" % (tick, first, end, last))
    if sc.get("game time back"):
        lines.append("  the game time went back (a level's start, a scene's end or a revert): %s" % "; ".join(
            "at %.1f s, tick %d to %d" % tuple(t) for t in sc["game time back"]))
    if sc.get("spans"):
        lines.append("  each script thread (script, kind: from, to, reads):")
        lines += ["    script %s, %s: %.1f to %.1f s, %d reads" % tuple(span) for span in sc["spans"]]
    if sc.get("last second") is not None:
        lines.append("  at the last read (%.1f s, game time %s), each thread (thread, kind, script, sleep, what it evaluates, "
                     "innermost first; the innermost frame's expression):" % (sc["last second"], sc["last game time"]))
        lines += ["    %s %s, script %s, %s: %s%s" % (
            thread, kind, script, sleep, frames or "nothing", "; %s" % expression if expression else "")
            for thread, kind, script, sleep, frames, expression in sc["last"]]
    return lines
