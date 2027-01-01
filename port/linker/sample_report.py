"""Write the reports for --sample.

Start with write_samples. It uses SampleReport to write samples.tsv, scripts.tsv,
watch.tsv and script-bodies.txt as requested. It returns the summary and rows for run.txt."""

import collections

from .call_chains import WINDOWS_IN_IMAGE
from .common import plural, write_table
from .run_threads import linux_thread_state
from .scripts import (
    HS_BODY_ARGUMENTS, HS_BODY_DEPTH, HS_BODY_NODES, HS_THREAD_KINDS, SCENARIO_GLOBAL, hs_type_names,
    script_body_lines, sleep_words
)
from .watches import watch_text


def watch_additions(sampler):
    """Return a list of (time in seconds, number of new watches) pairs as recorded rows gain watches.
    Skip watches recorded at the first sample. A time of None marks watches that no row records."""
    first = sampler.samples[0][0] if sampler.samples else None
    counts, known = [], 0
    for seconds, vals in sampler.watched:
        if len(vals) > known:
            if seconds != first:
                counts.append((seconds, len(vals) - known))
            known = len(vals)
    if sampler.samples and len(sampler.watches) > known:
        counts.append((None, len(sampler.watches) - known))
    return counts


def write_script_bodies(out, bodies, name_of, addrs):
    """Write script-bodies.txt and return run.txt's words for it. The file has each body that --script-body read, with the
    time of its sample, then the indexes that were asked for and never read. bodies is a ScriptBodies. name_of names a
    function by its address. addrs, the script globals' addresses, only helps to say why nothing was read."""
    types = hs_type_names()
    asked = "every script" if bodies.wanted is None else \
        "script%s %s" % (plural(len(bodies.wanted)), ", ".join(str(i) for i in bodies.wanted))
    read = sorted(set(r[3] for r in bodies.rows))
    never = [] if bodies.wanted is None else [i for i in bodies.wanted if i not in read]
    counts = sorted(bodies.counts)
    had = "%d" % counts[0] if len(counts) == 1 else "%d to %d" % (counts[0], counts[-1]) if counts else ""
    if bodies.reads:
        why = "the scenario had %s scripts" % had
    elif SCENARIO_GLOBAL not in (addrs or {}):
        why = "the image lacks %s, the scenario's global, or the script runtime's" % SCENARIO_GLOBAL
    else:
        why = "no sample found the scenario's scripts and the runtime's nodes set up"
    with open(out / "script-bodies.txt", "w") as f:
        f.write("The scripts' bodies (--script-body: %s), read from the scenario's script block at each sample as "
                "the runtime walks them, each under its index and its name as its record holds it (none for an "
                "empty one; a byte outside printable ASCII as \\xNN). A body is written when first read, again "
                "whenever it or its name reads otherwise, and "
                "every body again when the script block does (another map). One node a line, a call's arguments "
                "one step in below it: a call by its "
                "evaluator's name and function index, a script call by its index, a global by its index, a "
                "constant by its type (include/scripts/hs.h) and value; '...' where a limit (%d levels of calls, %d "
                "arguments a call, %d nodes a body) or an unreadable node cut it.\n" % (
                    asked, HS_BODY_DEPTH, HS_BODY_ARGUMENTS, HS_BODY_NODES))
        for seconds, gt, count, i, (stype, rtype, root, n, expr, name) in bodies.rows:
            f.write("\n== script %d of %d%s, read at %.2f s (game time %s): type %d, returns %s, root node 0x%08x, "
                    "%d nodes\n" % (i, count, ' named "%s"' % name if name else "", seconds,
                                    "unknown" if gt is None else gt, stype,
                                    types.get(rtype, "type %d" % rtype), root, n))
            f.write("\n".join(script_body_lines(expr, name_of, types)) + "\n")
        if never:
            f.write("\nNever read: script%s %s (%s)\n" % (plural(len(never)),
                                                     ", ".join(str(i) for i in never), why))
    return "the scripts' bodies (script-bodies.txt, %s asked): %d bodies written, of %d script%s, read at %d samples; %s%s" % (
        asked, len(bodies.rows), len(read), plural(len(read)), bodies.reads, why,
        "; never read: %s" % ", ".join(str(i) for i in never) if never else "")


class SampleReport:
    """Write the sample files and collect notes and rows for run.txt.
    where(address) describes an address that sampler.code cannot name.
    game_code(function) tests whether a function returned by sampler.code.function belongs to the game.
    On Windows, only samples with an answer from the start-up code have thread locations.
    requests is a Windows sampler's WindowsPlaceRequests, or None. samples.tsv has a row per thread
    on Linux and on Windows once any sample has thread rows, even if they report errors."""

    def __init__(self, out, sampler, where, game_code):
        self.out, self.sampler, self.code, self.where, self.game_code = out, sampler, sampler.code, where, game_code
        self.requests = getattr(sampler, "requests", None)
        self.has_thread_rows = getattr(sampler, "has_threads", True)
        self.named, self.notes, self.rows = {}, [], []

    def tell(self, what, words, file):
        """Report one finding. words becomes part of the run summary. On Linux the summary starts run.txt.
        On both systems run.txt gets a row of what, words and file, the list that has the details."""
        self.notes.append(words)
        self.rows.append(("samples", what, words, file, ""))

    def place(self, at):
        if at not in self.named:
            function = self.code.function(at)
            if function:
                start, name, owner = function
                owner = owner or getattr(self.sampler, "unowned", "the host's code")
                self.named[at] = "%s+0x%x (%s)" % (name, at - start, owner)
            else:
                self.named[at] = self.where(at)
        return self.named[at]

    def short_name(self, at):
        f = self.code.function(at) if at else None
        return f[1].split("(")[0].split()[-1] if f else "?"

    # ---- the threads

    def sample_rows(self):
        """Yield samples.tsv's rows: one for each thread of each sample. A Windows sample without an answer gets one row that
        says so. If no Windows sample has threads, each sample gets one short row: seconds, game time and picture."""
        for seconds, threads, scripts, picture in self.sampler.samples:
            clock = "" if not scripts or scripts[0] is None else scripts[0]
            shown = "%s %d" % picture[:2] if picture else ""
            if not self.has_thread_rows:
                yield "%.2f" % seconds, clock, shown
                continue
            if not threads and self.requests is not None:
                yield "%.2f" % seconds, "", "no thread's place (no request made, or none answered)", "", "", clock, shown
            for thread, is_main, call, _, place, callers in threads:
                yield ("%.2f" % seconds,
                       ("0x%08x" if self.requests is not None else "%d") % thread + (" (main)" if is_main else ""),
                       self.doing(call), self.place(place) if place is not None else "",
                       " <- ".join(self.place(at - 1) + ("?" if how == "indirect" else "") for at, how in callers),
                       clock if is_main else "", shown if is_main else "")

    @staticmethod
    def doing(call):
        """What a thread did, by its system call; a Windows sample has the words there."""
        return call if isinstance(call, str) else linux_thread_state(call, "running (stopped)")

    def how_taken(self):
        """How the samples were taken, in words."""
        sampler, held = self.sampler, sorted(getattr(self.sampler, "held", []))
        words = "%d samples every %g s (samples.tsv)" % (len(sampler.samples), sampler.every)
        if self.requests is not None:
            return words + ", read while the run went (it is never stopped from here, so one sample's values are read a moment " \
                "apart); %s: %s" % ("the threads' places by the start-up on request, each thread held still in turn for its own "
                                    "read" if self.has_thread_rows else "no thread's place is read", self.requests.words())
        if not self.has_thread_rows:
            return words + ", read while the run went (it is never stopped, so one sample's values are read a moment apart; no " \
                "thread's place is read)"
        alone = {"main": "; the main thread's call chains alone", "none": "; no call chains"}.get(sampler.chains, "")
        return words + ", the run stopped %d times to read them%s%s" % (
            sampler.stops, " (%.2f s in all, half of the stops under %.0f ms, the longest %.0f ms)" % (
                sum(held), 1000 * held[len(held) // 2], 1000 * held[-1]) if held else "", alone)

    def say_threads(self):
        write_table(self.out / "samples.tsv", (
            "seconds", "thread", "doing", "at", "calls (innermost first; ? a return address that may be stale)", "game time",
            "picture") if self.has_thread_rows else ("seconds", "game time", "picture"), self.sample_rows())
        self.notes.append(self.how_taken())
        if getattr(self.sampler, "module", None):
            self.notes.append(self.sampler.module_words())
        self.say_main_thread()

    def say_main_thread(self):
        """Where the main thread spent its samples: the functions on its chain, and the innermost of the game's."""
        taken = running = 0
        called, innermost = collections.Counter(), collections.Counter()
        for _, is_main, call, _, place, callers in (thread for sample in self.sampler.samples for thread in sample[1]):
            if not is_main or place is None:
                continue
            taken += 1
            # Count Linux threads reported running or stopped outside a system call.
            # WINDOWS_IN_IMAGE is the Windows sampler's word for a thread in the program's own code.
            running += call in (None, -1, WINDOWS_IN_IMAGE)
            # Look up the current instruction as is and each caller just before its return address.
            # Skip calls marked "indirect" because their return addresses may be stale.
            chain = [self.code.function(place)]
            chain.extend(self.code.function(at - 1) for at, how in callers if how != "indirect")
            chain = list(dict.fromkeys(f for f in chain if f))
            called.update(f[1] for f in chain)
            innermost.update([f[1] for f in chain if self.game_code(f)][:1])
        if not taken:
            return
        calls, inner = (", ".join("%s %d%%" % (name, 100 * n // taken) for name, n in counted.most_common(most))
                        for counted, most in ((called, 12), (innermost, 8)))
        self.notes.append("the main thread %s in %d of %d, its calls by share of samples: %s; the innermost game function: %s" % (
            getattr(self.sampler, "ran_words", "ran"), running, taken, calls, inner or "none"))
        self.rows += [("samples", "main thread", calls, "samples.tsv", ""),
                      ("samples", "innermost game function", inner, "samples.tsv", "")]

    # ---- the game

    def say_game_time(self):
        """Reports the first and last game times sampled and any steps backward.
        A step back can mean starting a level or going back to a save."""
        times = [(seconds, scripts[0]) for seconds, _, scripts, _ in self.sampler.samples if scripts and scripts[0] is not None]
        if not times:
            return
        backs = ["at %.1f s from %d to %d" % (now[0], before[1], now[1]) for before, now in zip(times, times[1:])
                 if now[1] < before[1]]
        self.tell("game time", "the game time %d to %d ticks from %.0f s to %.0f s%s" % (
            times[0][1], times[-1][1], times[0][0], times[-1][0], ", %d steps back (%s)" % (
                len(backs), ", ".join(backs[:6]) + (", ..." if len(backs) > 6 else "")) if backs else ", never back"), "samples.tsv")

    def expression(self, node):
        """An expression of a script, its calls by the functions that evaluate them."""
        what = node[0]
        if what in ("global", "value"):
            return "global %d" % node[1] if what == "global" else "0x%x" % node[2]
        if what not in ("call", "script"):
            return "..."
        head = "script %d" % node[1] if what == "script" else "%s (function %d)" % (self.short_name(node[2]), node[1])
        return head + ("[%s]" % ", ".join(self.expression(argument) for argument in node[-1]) if node[-1] else "")

    def frame(self, frame):
        """Name the function, script or value in one script thread frame."""
        if frame[0] == "function":
            _, index, evaluator, *_ = frame
            function = self.code.function(evaluator) if evaluator else None
            return "%s (function %d)" % (function[1] if function else "?", index)
        if frame[0] == "script":
            _, index = frame
            return "script %d" % index
        return "a value"

    def say_scripts(self):
        """scripts.tsv: a row when a script thread first shows, does something else or goes."""
        if not self.sampler.script_addrs:
            return
        rows, last = [], {}
        for seconds, _, scripts, _ in self.sampler.samples:
            if not scripts:
                continue
            clock, now = scripts[0], {}
            for thread, kind, script, sleep, _, frames in scripts[1]:
                doing = self.expression(frames[0][3]) if frames and len(frames[0]) > 3 else ""
                frames = " <- ".join(self.frame(frame) for frame in frames)
                # Compare negative sleep states separately. A change of wake tick alone adds no row.
                now[thread] = kind, script, sleep if sleep < 0 else "time", frames, doing
                if last.get(thread) != now[thread]:
                    rows.append(("%.2f" % seconds, clock, "0x%08x" % thread, HS_THREAD_KINDS[kind] if kind < len(HS_THREAD_KINDS)
                                 else kind, script, sleep_words(sleep, clock), frames, doing))
            rows += [("%.2f" % seconds, clock, "0x%08x" % thread, "", "", "gone", "", "")
                     for thread in last if thread not in now]
            last = now
        write_table(self.out / "scripts.tsv", (
            "seconds", "game time", "thread", "kind", "script", "sleep", "evaluating (innermost first)",
            "the innermost frame's expression (calls by evaluator, [arguments])"), rows)
        self.tell("script threads", "the script threads (scripts.tsv): %d rows of changes, %d threads at the last sample" % (
            len(rows), len(last)), "scripts.tsv")

    def say_script_bodies(self):
        if self.sampler.bodies is not None:
            self.tell("script bodies",
                      write_script_bodies(self.out, self.sampler.bodies, self.short_name, self.sampler.script_addrs),
                      "script-bodies.txt")

    def say_watches(self):
        """Write the first set of watched values and each change to watch.tsv.
        Leave cells blank before a watch starts. Its first reading counts as no change.
        A watch is (spec, address, steps, kind), so watch[0] is its text and watch[3] its kind."""
        sampler = self.sampler
        if not sampler.watches and not sampler.watch_bad:
            return
        clocks = dict((round(seconds, 3), scripts[0]) for seconds, _, scripts, _ in sampler.samples if scripts)
        rows, changes, before = [], [0] * len(sampler.watches), None
        for seconds, values in sampler.watched:
            if values == before:
                continue
            for i, (old, new) in enumerate(zip(before or (), values)):
                changes[i] += old != new
            clock = clocks.get(round(seconds, 3))
            rows.append(["%.2f" % seconds, "" if clock is None else clock] +
                        [watch_text(value, watch[3]) for value, watch in zip(values, sampler.watches)] +
                        [""] * (len(sampler.watches) - len(values)))
            before = values
        write_table(self.out / "watch.tsv", ["seconds", "game time"] + [watch[0] for watch in sampler.watches], rows)
        added = ["%d watch%s %s" % (n, plural(n, "", "es"), "after the last sample, never read" if seconds is None else
                                    "read from %.1f s" % seconds) for seconds, n in watch_additions(sampler)]
        why = getattr(sampler, "watch_why", {})
        unread = ["%s (%s)" % (watch, why[watch]) if watch in why else watch for watch in sampler.watch_bad]
        self.tell("watched", "the watched values (watch.tsv): %s%s%s" % (
            ", ".join("%s changed %d times" % (watch[0], n) for watch, n in zip(sampler.watches, changes)),
            "; added while the run went: " + ", ".join(added) if added else "",
            "; not read: " + ", ".join(unread) if unread else ""), "watch.tsv")

    def say_pictures(self):
        """How many of the pictures were new, and when one came again."""
        first, again, last_reported_repeat = {}, [], None
        pictures = [(seconds, picture[0]) for seconds, _, _, picture in self.sampler.samples if picture]
        for seconds, checksum in pictures:
            if checksum in first and last_reported_repeat != checksum:
                again.append((seconds, first[checksum]))
                last_reported_repeat = checksum
            first.setdefault(checksum, seconds)
        if pictures:
            self.tell("pictures", "the pictures sampled: %d, %d distinct%s" % (
                len(pictures), len(first), ", a picture seen again %d times (first at %.1f s, as at %.1f s)" % (
                    len(again), *again[0]) if again else ""), "samples.tsv")


def write_samples(out, sampler, where, game_code):
    """Write the sample files and return (summary, rows) for run.txt. With no samples, return a note and [] only."""
    if not sampler.samples:
        return "no sample taken", []
    report = SampleReport(out, sampler, where, game_code)
    report.say_threads()
    report.say_game_time()
    report.say_scripts()
    report.say_script_bodies()
    report.say_watches()
    report.say_pictures()
    return "; ".join(report.notes), report.rows
