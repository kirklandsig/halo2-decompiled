"""port/winplay/script_threads.py: the threads of the level's scripts, read while a run goes (--scripts).

WindowsSampler from port/link.py reads the running process through the Watcher without stopping it.
Each sample shows the script, sleep state and stack frames of each thread, innermost first. The innermost
expression shows what a waiting thread tests. After FAULTS_MOST reader faults, sampling stops and the run continues."""

import os
import time
from pathlib import Path

from winplay.memory import Watcher, told_fault
from winplay.paths import wine_path

SCRIPTS_EVERY = 2.0             # --scripts' default: seconds between two reads
# Report the first 40 drops in game time that exceed 50 ticks between successive readings.
TIME_BACK, TIMES_BACK_KEPT = 50, 40
FAULTS_MOST = 20                # the reading stops after this many faults of its own
LIVE_HEAD = "seconds\tgame time\tthread\tkind\tscript\tsleep\tevaluating (innermost first)\tthe innermost frame's expression\n"


def function_words(code, function, index):
    """A script function by its evaluator's name in the image's map, and its number."""
    fn = code.function(function) if function else None
    return "%s (function %d)" % (fn[1].split("(")[0].split()[-1] if fn else "?", index)


def script_expression(code, t):
    """An expression in one line, as port/link.py's reader gives it: ("call", index, evaluator, [arguments]), ("script",
    index, [arguments]), ("global", index), ("value", type, value) or ("...",)."""
    if t[0] == "global":
        return "global %d" % t[1]
    if t[0] == "value":
        return "0x%x" % t[2]
    if t[0] not in ("call", "script"):
        return "..."
    head = function_words(code, t[2], t[1]) if t[0] == "call" else "script %d" % t[1]
    return head + ("[" + ", ".join(script_expression(code, a) for a in t[-1]) + "]" if t[-1] else "")


class ScriptReader:
    """Samples the level's script threads during one run using the port/link.py module passed as link.
    bodies includes every script body. live names the table of thread changes, deleted at the start.
    places names the file used to request the Windows threads' locations from the program."""

    def __init__(self, link, map_file, every=SCRIPTS_EVERY, bodies=False, live=None, places=None):
        self.link, self.every, self.live = link, every, live
        self.requests = link.WindowsPlaceRequests(places, os.path.join(os.path.dirname(places), "stderr.txt")) \
            if places and hasattr(link, "WindowsPlaceRequests") else None
        self.sampler = link.WindowsSampler(Path(map_file), every, None, (), link.ScriptBodies(None) if bodies else None,
                                           **({"requests": self.requests} if self.requests else {}))
        self.moved = False          # whether the sampler knows where the image is
        self.faults, self.fault = 0, None
        self.shown = {}             # the live table's threads: what was last written of each
        self.drop(live)             # (a run started again begins its rows anew)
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

    def poll(self, watcher, now, second):
        """Collect any pending thread locations, then sample if due.
        The monotonic clock sets the interval. The run's elapsed time, second, dates the sample."""
        s = self.sampler
        if not s.script_addrs or watcher is None or watcher.mem is None or self.faults >= FAULTS_MOST:
            return
        if not self.moved:
            s.at(watcher.base)
            self.moved = True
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
        at = ("%.1f" % sample[0], sample[2][0] if sample[2] else "")
        now, rows = dict((t[0], t) for t in self.threads(sample)), []
        for thread, t in now.items():
            key = t[1:3] + t[4:] + ("until a tick" if t[3].startswith("until tick") else t[3],)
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
        """A read's threads in words: [(thread, kind, script, sleep, frames, expression)]."""
        if not sample[2]:
            return []
        code, kinds, (game_time, threads), got = self.sampler.code, self.link.HS_THREAD_KINDS, sample[2], []
        for thread, kind, script, sleep, _, frames in threads:
            words = [function_words(code, x[2], x[1]) if x[0] == "function" else
                     "script %d" % x[1] if x[0] == "script" else
                     "a value" for x in frames]
            got.append(("0x%08x" % thread, kinds[kind] if kind < len(kinds) else str(kind), script,
                        self.link.sleep_words(sleep, game_time), " <- ".join(words),
                        script_expression(code, frames[0][3]) if frames and len(frames[0]) > 3 else ""))
        return got

    def last_read(self):
        """Return the newest sample with script data, or None. Its thread list may be empty."""
        return next((s for s in reversed(self.sampler.samples) if s[2]), None)

    def newest(self):
        """Return (threads, run second) for the latest script sample, or ([], None) before the first.
        Each thread gives (ID, script index, innermost function index, innermost expression, sleep,
        function indexes innermost first). Missing expressions and non-function frames give None."""
        sample, got = self.last_read(), []
        for thread, _, script, sleep, _, frames in sample[2][1] if sample else ():
            functions = [x[1] if x[0] == "function" else None for x in frames]
            got.append((thread, script, functions[0] if frames else None,
                        frames[0][3] if frames and len(frames[0]) > 3 else None, sleep, functions))
        return got, sample[0] if sample else None

    def game_time(self):
        """The newest read's game time in ticks, or None."""
        sample = self.last_read()
        return sample[2][0] if sample else None

    def spans(self):
        """Returns when each script thread was first and last seen and how often it appeared in the samples.
        Each thread ID and script index pair gives [script, kind, first second, last second, sample count]."""
        seen = {}
        for sample in self.sampler.samples:
            for thread, kind, script, _, _, _ in self.threads(sample):
                span = seen.setdefault((thread, script), [script, kind, sample[0], sample[0], 0])
                span[3], span[4] = sample[0], span[4] + 1
        return sorted(seen.values(), key=lambda v: (v[2], v[0]))

    def write(self, run_dir):
        """The tables, as port/link.py writes them; and the report's part."""
        s = self.sampler
        got = {"every": self.every, "reads": len(s.samples), "problem": self.problem, "faults": self.faults,
               "fault": self.fault, "bodies": s.bodies is not None}
        if self.requests:
            got.update({"places": self.requests.words(), "reads with threads": sum(1 for x in s.samples if x[1])})
        if not s.samples:
            return got
        try:
            got["note"] = self.link.write_samples(Path(run_dir), s, lambda a: "0x%x" % a, lambda fn: False)[0]
        except Exception as e:
            got["note"] = "link.py's writer failed (%s)" % told_fault(e)
        last = self.last_read()
        times = [(x[0], x[2][0]) for x in s.samples if x[2] and x[2][0] is not None]
        got.update({
            "last second": last[0] if last else None, "last game time": last[2][0] if last else None,
            "last": [list(t) for t in self.threads(last)] if last else [], "spans": self.spans(),
            "game time": [times[0], times[-1]] if times else None,
            # (a level's start, the end of a scene that sets the time again, or a set back to a checkpoint)
            "game time back": [[b[0], a[1], b[1]] for a, b in zip(times, times[1:])
                               if b[1] < a[1] - TIME_BACK][:TIMES_BACK_KEPT]})
        return got


def scripts_text(sc):
    """The report's lines."""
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
