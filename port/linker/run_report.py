"""run.txt: how a run ended and what it reached."""

import re
import shutil
import struct
import time

from .common import from_root, plural
from .fault_report import (
    FAULT_RE, RUNTIME_STOP_RE, fault_description, frame_chain, runtime_overflow_words, runtime_overflows, short_place
)
from .objects import symbol_at
from .progress import progress_summary
from .run_endings import SIGNAL_END_LINE_RE, STOP_EXIT, TIME_GRACE, TIME_LINE_RE, TIME_SIGNAL, TIME_STATUS
from .run_files import companion_file, drive_summary, files_summary, frame_numbers, remove_run_files, traced_files, write_run_log
from .run_names import RunNames
from .run_threads import WAIT_WORDS, census_summary, census_thread_words
from .sample_report import write_samples
from .stand_ins import STAND_INS_FILE, STAND_IN_LINE_RE

# the lines of the program's own that a report quotes
MISSING_RE = re.compile(r"port link: missing ([\w-]+): (.*) \[(.*)\]\n(?:port link: called from 0x([0-9a-f]{8}))?")
STACK_RE = re.compile(r"port link: stack 0x([0-9a-f]{8})")
FIXUP_END_RE = re.compile(r"^port link: sse fix-up: (\d+) moves made unaligned in the run, at (\d+) places?$", re.M)
DATA_LINE_RE = re.compile(r"^port link: game data: (.*)$", re.M)
RUNTIME_PAD_RE = re.compile(r"^port runtime: gamepad script: (.*)$", re.M)


def time_end_note(ended, errs, where=None):
    """How a run stopped at the time limit ended after the signal, in words, from Run.ended and its standard error: through
    port/link/time_limit.c's exit, at the handler with no exit-time function, by a fault or a signal after the exit began, or
    killed. where names an address. None when the run did not reach the time limit."""
    if not ended:
        return None
    tl = TIME_LINE_RE.search(errs)
    after = [l for l in errs[tl.end():].splitlines() if l.strip() and not l.startswith("port link: ")] \
        if tl else []
    status = ended.get("status")
    if ended.get("killed") and ended.get("again"):
        return "a second Ctrl+C killed it %.1f s after the signal (%s)" % (
            ended["seconds"], "its exit had begun" if tl else "no exit had begun")
    if ended.get("killed"):
        return "it was still going %d s after the signal and was killed (%s)" % (
            TIME_GRACE, "its exit had begun: an exit-time function did not finish" if tl else "no exit had begun")
    if tl and status == TIME_STATUS:
        return "then it ended through exit with the exit-time functions (exit %d, %.1f s after the signal; " \
            "%s)" % (status, ended["seconds"], "the standard error got %d line%s after the exit began, the last: "
                     "%r" % (len(after), "" if len(after) == 1 else "s", after[-1][:160])
                     if after else "nothing on the standard error after the exit began")
    name = where or (lambda a: "0x%08x" % a)
    later = list(FAULT_RE.finditer(errs, tl.end())) if tl else []
    if later:
        # the exit-time functions run on time_limit.c's thread, which lets the signals of its own faults in
        g = later[0]
        over = runtime_overflows(errs[tl.end():g.start()])
        return "its exit began, then a fault ended it: the run image reported signal %d in %s (address 0x%s)%s, " \
            "and it ended with exit %s %.1f s after the time limit's signal (run.log)" % (
                int(g.group(1), 16), name(int(g.group(2), 16)), g.group(3),
                "; the port runtime's line first: %s" % runtime_overflow_words(over[-1], where) if over else "",
                status, ended["seconds"])
    if tl and status is not None and status < 0:
        return "its exit began, then signal %d ended it %.1f s after the time limit's signal with nothing " \
            "written: no handler ran (a fault on a thread that blocks the signal, or a stack overflow on a " \
            "thread with no alternate signal stack)" % (-status, ended["seconds"])
    if tl:
        return "its exit began, then it ended with exit %s %.1f s after the signal (run.log)" % (
            status, ended["seconds"])
    if status == STOP_EXIT:
        return "then the handler ended it at once, with no exit-time function (exit %d: the image has no " \
            "port/link/time_limit.c, or its thread had not started)" % status
    return "then it ended with exit %s, %.1f s after the signal (run.log)" % (status, ended["seconds"])


def data_words(text):
    """What a run's program said of the game's data (port/link/data_folder.c) on its standard error, which has one character a
    byte: (run.txt's "data" rows, the summary's words); ([], "") when it had nothing to say."""
    lines = [x.encode("latin-1", "replace").decode("utf-8", "replace") for x in DATA_LINE_RE.findall(text)]
    return [("data", "", x, "", "") for x in lines], \
        "the game's data: %s" % " ".join(lines) if lines else ""


class Report:
    """run.txt, made of a finished Run: rows, [(what, detail, words, more, more)], and notes, the parts of its first line, which
    the summary has too."""

    def __init__(self, link, run, folder, drives):
        self.link, self.args, self.run, self.folder = link, link.args, run, folder
        self.root, self.root_before, self.root_shown = drives
        self.rows, self.notes, self.kind, self.ending = [], [link.run_note], None, ""
        # what stopped the run from here: the time limit, or Ctrl+C, which ends it the same way
        interrupted = run.ended.get("interrupted")
        self.stopped_by = "the time limit" if interrupted is None else "Ctrl+C after %.0f s" % interrupted
        self.limit_kind = "time limit" if interrupted is None else "interrupt"
        self.still_going = "the run was still going after %.0f s" % self.args.run if interrupted is None else \
            "the run was interrupted (Ctrl+C) after %.0f s" % interrupted

    def row(self, *cells):
        self.rows.append(tuple(cells) + ("",) * (5 - len(cells)))

    def end(self, kind, words):
        """How the run ended: one kind, in a word or two, and the note's words."""
        self.kind, self.ending = kind, words
        self.notes.append(words)

    # ---- the end

    def name_addresses(self, sources):
        names = self.names = RunNames(self.link.program_file, self.link.unlink, sources, self.run.maps)
        self.where, self.host_frames = names.where, names.host_frames

    def code_on_stack(self, words):
        """The places in the program's code that a stack's words name: the calls that led there, and some stale."""
        for word in words:
            name, offset = symbol_at(self.names.syms, word - 1)
            if name is not None and offset < 0x100000 and not name.startswith("port_link_") and \
                    any(low < word <= high for low, high in self.names.ranges):
                yield self.where(word - 1)

    def say_missing(self):
        """The missing functions the program called, in their order."""
        calls = list(MISSING_RE.finditer(self.run.err))
        for call in calls:
            self.row("missing", *call.group(1, 2, 3), self.where(int(call.group(4), 16) - 1) if call.group(4) else "")
        if self.args.run_through:
            platform = [call.group(2) for call in calls if call.group(1) == "platform"]
            self.notes.append("the run went through %d missing functions (%d platform; first: %s)" % (
                len(calls), len(platform), ", ".join(platform[:3]) or "none"))
            self.link.list("run-order.tsv", ("order", "group", "symbol", "mangled", "first called from"),
                           ((number,) + row[1:] for number, row in enumerate(self.rows, 1)))
        return calls[-1] if calls else None

    def say_end(self):
        """What ended the run: a missing function, a fault, a signal, the time limit, Ctrl+C or its own exit."""
        run, last = self.run, self.say_missing()
        self.overflows = runtime_overflows(run.err)
        for o in self.overflows:
            self.row("overflow", "%d%s" % (o["thread"], " (main)" if o["main"] else ""), self.where(o["ip"]),
                     runtime_overflow_words(o), " <- ".join(self.where(c - 1) for c in o["callers"]))
        fault = FAULT_RE.search(run.err)
        goes_on = self.args.run_through and last is not None and \
            any(f[0] == last.group(3) and f[3] is not None for f in self.link.functions)
        if last is not None and run.status == STOP_EXIT and not goes_on:
            self.end("missing function", "the run stopped at %s: %s (%s)%s" % (
                "a missing function whose stand-in cannot return" if self.args.run_through else "the first missing function",
                last.group(2), last.group(1),
                ", called from " + self.where(int(last.group(4), 16) - 1) if last.group(4) else ""))
        elif fault:
            self.say_fault(fault)
        elif run.status is None:
            self.end(self.limit_kind, "%s (stopped; run.log)" % self.still_going)
            self.say_after_limit()
        elif run.status < 0:
            self.say_signal(-run.status)
        else:
            self.end("exit", "the run ended with exit %s (run.log)" % run.status)
        self.row("ended", self.kind, self.ending)

    def say_fault(self, fault):
        """The handler's report: of a fault, or of where the program was when the time limit's signal came."""
        number, place, near = fault_description(self.names, self.run.err, fault, len(self.link.unanswered))
        limit = number == TIME_SIGNAL and self.run.status is None
        if limit:
            near = self.stopped_by
            self.end(self.limit_kind, "%s: at %s it was in %s" % (
                self.still_going, "the time limit" if self.limit_kind == "time limit" else "the interrupt", self.where(place)))
            self.say_threads()
            self.say_after_limit()
        else:
            self.end("signal" if number == TIME_SIGNAL else "fault", "the run stopped at signal %d in %s: %s" % (
                number, self.where(place), near))
        self.row("signal", str(number), self.where(place), near)
        # the first report's words: a fault in an exit-time function writes a report of its own
        following = FAULT_RE.search(self.run.err, fault.end())
        words = [int(w, 16) for w in STACK_RE.findall(self.run.err[:following.start()] if following else self.run.err)]
        if number != TIME_SIGNAL:
            for frame in self.host_frames(words):
                self.row("stack", "", frame, "a host library")
        frames = list(self.code_on_stack(words))
        for frame in frames:
            self.row("stack", "", frame)
        if frames:
            self.notes.append("code addresses on the stack: %s" % ", ".join(frames[:4]))
        callers = frame_chain(self.names, self.run.err) if number != TIME_SIGNAL else []
        for depth, caller in enumerate(callers, 1):
            self.row("frame", str(depth), caller)
        if callers:
            self.notes.append("its callers by the frame pointer chain (%d, innermost first; run.txt): %s" % (
                len(callers), " <- ".join(short_place(caller) for caller in callers[:16])))

    def say_threads(self):
        """Each thread as the time limit found it: what it waited in, and the program's code on its stack."""
        census = self.run.census
        for thread, is_main, call, _, place, data in self.run.threads:
            words = [w for w, in struct.iter_unpack("<I", data[:len(data) // 4 * 4])]
            frames = []
            for frame in self.code_on_stack(words):
                if frames[-1:] != [frame]:
                    frames.append(frame)
            doing = "running" if call is None else "running (read with the run stopped)" if call == -1 else \
                WAIT_WORDS.get(call, "in system call %d" % call)
            short = doing
            if place is not None:
                doing += " at %s" % self.where(place)
                name, offset = symbol_at(self.names.syms, place)
                above = self.host_frames(words) if name is None or offset >= 0x100000 else []
                short = doing + (", from %s" % " <- ".join(above[:2]) if above else "")
                doing += ", from %s" % " <- ".join(above) if above else ""
            self.row("thread", "%d%s" % (thread, " (main)" if is_main else ""), doing, " <- ".join(frames[:24]),
                     census_thread_words(census, thread))
            if is_main:
                self.notes.append("the main thread was %s%s" % (
                    short, ", with the image's code on its stack (innermost first, some stale): %s" % " <- ".join(frames[:8])
                    if frames else ""))
        if self.run.threads:
            self.notes.append("%d threads (run.txt)" % len(self.run.threads))
        words = census_summary(census)
        if words:
            self.notes.append(words)
            self.row("threads", "census", words)
        fixup = FIXUP_END_RE.search(self.run.err)
        if fixup:
            self.notes.append("the runtime's SSE fix-up made %s aligned moves unaligned in the run, at %s place%s" % (
                fixup.group(1), fixup.group(2), plural(int(fixup.group(2)))))

    def say_after_limit(self):
        """How the program ended after the signal."""
        words = time_end_note(self.run.ended, self.run.err, self.where)
        if words:
            self.notes.append(words)
            self.ending += "; " + words
            self.row("end", "time limit" if self.limit_kind == "time limit" else "Ctrl+C", words)

    def say_signal(self, number):
        """An end by a signal the handler did not report."""
        words = "the run ended by signal %d (run.log)" % number
        if any(int(m.group(1)) == number for m in SIGNAL_END_LINE_RE.finditer(self.run.err)):
            words += "; first through exit (port/link/time_limit.c), so the exit-time functions registered after main started ran"
        refused = list(RUNTIME_STOP_RE.finditer(self.run.err))
        if refused:
            what, of, caller = refused[-1].groups()
            words += "; the port runtime refused %s of %s, called from %s" % (
                what, self.names.data_where(int(of, 16)), self.where(int(caller, 16) - 1))
        if self.overflows:
            words += "; the port runtime wrote a stack overflow's line first: %s (run.txt's overflow rows)" % (
                runtime_overflow_words(self.overflows[-1], self.where))
        self.end("signal", words)

    # ---- what the run reached and left

    def say_files(self):
        if self.run.trace is None:
            return
        rows, others = traced_files(self.run.trace, self.root)
        self.link.list("files.tsv", ("drive", "path in the drive's folder", "opens", "failed opens", "opens for writing",
                                     "first failure", "bytes now", "kind"), rows)
        words = files_summary(rows)
        self.notes.append("files the run opened (files.tsv): %s%s" % (
            words or "none in a console drive", "; %d other host paths" % others if others else ""))
        self.row("files", "", words, "files.tsv")

    def say_progress(self, unread):
        fields, rows = self.run.fields, self.run.progress
        if fields:
            self.link.list("progress.tsv", ["seconds"] + [f[0] for f in fields],
                           (["%.2f" % seconds] + list(values) for seconds, values in rows))
            words = progress_summary(fields, rows)[0]
            self.notes.append("what it reached (progress.tsv): %s%s" % (words, "; " + unread if unread else ""))
            self.row("progress", "", words, "progress.tsv", unread)
        elif unread:
            self.row("progress", "", "", "", unread)
        rows, words = data_words(self.run.err)
        self.rows += rows
        self.notes += [words] if words else []

    def say_gamepad(self, script):
        """The scripted gamepad's steps as the program wrote them, each with the second of the run it came in."""
        if script is None:
            return
        came = dict((line, seconds) for seconds, line in reversed(self.run.stamps))
        steps = ["%s (at %.1f s of the run)" % (m.group(1), came[m.group(0)]) if m.group(0) in came else m.group(1)
                 for m in RUNTIME_PAD_RE.finditer(self.run.err)]
        told = steps[:1] + [s for s in steps if re.search(r"\): \S+ down", s)] + \
            [s for s in steps if "left out" in s or "cannot be read" in s]
        self.notes.append("the runtime's scripted gamepad (%s): %s" % (
            script, "; ".join(told) if steps else "it never started"))
        for step in steps:
            self.row("pad", "runtime", step)

    def say_stand_ins(self):
        said = STAND_IN_LINE_RE.findall(self.run.out + "\n" + self.run.err)
        if self.args.stand_in or said:
            self.notes.append("stand-ins (--stand-in %s): %s" % (
                ", ".join(self.args.stand_in) or "none asked", "; ".join(said) or "none said it set its global"))
        for words in said:
            self.row("stand-in", "", words, STAND_INS_FILE)
        for words in self.args.stand_in_left.values():
            self.notes.append(words)
            self.row("stand-in", "left out", words, STAND_INS_FILE)

    def say_samples(self):
        if self.run.sampler is None:
            return
        note, rows = write_samples(self.link.out, self.run.sampler, self.where,
                                   lambda f: f[2].startswith("src/") or "/keep/" in f[2])
        self.notes.append("samples: " + note)
        self.rows += rows

    def say_picture(self, file):
        """The picture's numbers, and the drawing layer's counts beside it."""
        if file is None:
            return
        which, numbers = "frame %d" % self.args.frame if self.args.frame else "the newest frame", frame_numbers(file)
        words = "%s: %d x %d, %d pixels not black (%.1f%%), %d distinct colours" % (
            which, *numbers[:3], 100.0 * numbers[2] / (numbers[0] * numbers[1]), numbers[3]) if numbers else \
            "%s: none written" % which
        self.notes.append("the frame file: " + words)
        self.row("frame", "", words, "run/frame.bmp" if numbers else "")
        if companion_file(file).exists():
            shutil.copyfile(companion_file(file), self.link.out / "frame-counts.tsv")
            self.row("frame counts", "", "the drawing layer's counts", "frame-counts.tsv")

    def say_drives(self, file):
        """What the run left in the console's drives; what it made there then goes, with the picture."""
        words = drive_summary(self.root)
        if words:
            self.notes.append("the drives after the run (%s): %s" % (self.root_shown, words))
            self.row("drives", "", words, self.root_shown)
        if self.args.keep_run_files:
            return
        gone = remove_run_files(self.root, self.root_before, [file, companion_file(file)] if file else [])
        if gone:
            self.notes.append(gone + " (--keep-run-files keeps them)")
            self.row("deleted", "", gone, self.root_shown)

    def write_log(self):
        run = self.run
        ended = "" if not run.ended else " (%s; then %s)" % (
            self.stopped_by, "killed" if run.ended["killed"] else "exit %s, %.1f s after the signal" % (
                run.ended["status"], run.ended["seconds"]))
        return write_run_log(self.link.out, "%s (in %s, drives in %s), %.1f s, exit %s%s" % (
            from_root(self.link.program_file), from_root(self.folder), self.root_shown, time.monotonic() - run.began, run.status,
            ended), run.out, run.err)

    def write(self):
        words = "; ".join(self.notes)
        with open(self.link.out / "run.txt", "w") as f:
            f.write(words + "\n" + "".join("\t".join(row) + "\n" for row in self.rows))
        return words
