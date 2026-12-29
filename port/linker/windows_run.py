"""Run the Windows program under Wine and report how it ends.

Start at run_windows_program(). WindowsRun.link_with_stand_ins() builds the program,
go() runs it, and report() writes the log and summarizes the results.
"""

import os
import shutil
import time

from .common import write_table
from .names import MS_DATA_RE
from .objects import STRONG_TYPES, WEAK_TYPES
from .progress import progress_summary
from .run_files import (
    RUN_LOG_KEEP, companion_file, drive_summary, frame_numbers, log_tail, remove_run_files, run_root, write_log
)
from .run_program import gamepad_script, run_environment
from .run_report import RUNTIME_PAD_RE, data_words
from .run_threads import THREAD_STACK_BYTES
from .runtime_calls import WORK_COUNTER, WORK_LABEL
from .sample_report import write_samples
from .samples import WATCH_ADDED_FILE
from .scripts import script_bodies
from .streams import FileLines, say_data_line
from .watches import watch_file_of
from .windows_objects import (
    WINDOWS_BASE, WINDOWS_GLOBAL_DEFAULT_SIZE, WINDOWS_GLOBAL_MIN_SIZE, WINDOWS_PORT_OBJECTS, WindowsCode,
    windows_elf_name, windows_map
)
from .windows_places import (
    WINDOWS_CRASH_RE, WINDOWS_FRAMES_RE, WINDOWS_PLACE_RE, WINDOWS_PLACES_FILE_SETTING, WINDOWS_STACK_WORDS_SETTING,
    WindowsPlaceRequests, fuller_stack, windows_exception_words, windows_request_lists, windows_thread_places
)
from .windows_samples import WindowsProgressReader, WindowsSampler, windows_progress_fields
from .windows_stand_ins import WINDOWS_MISSING_RE, windows_standins_text
from .wine import (
    WINDOWS_DESKTOP_GRACE, WINDOWS_DESKTOP_UNSET, WINDOWS_INTERRUPT_WAIT, WINDOWS_WAIT_STEP, child_subreaper,
    windows_desktop_start, windows_desktop_status, windows_run_env, windows_wait
)


# the program's streams, each kept whole in the run's folder
WINDOWS_RUN_STREAMS = (("the program's standard output", "run/stdout.txt"),
                       ("the program's standard error", "run/stderr.txt"),
                       ("Wine's own standard error", "run/wine-stderr.txt"))


def windows_log_cut(outs, errs, wine_errs=None):
    """windows/run.log's words for the streams longer than it keeps, with the file that has each whole; "" when every one
    fits."""
    cut = ["%s (%d characters, %d lines; the whole of it in windows/%s)" % (label, len(text), text.count("\n"), name)
           for (label, name), text in zip(WINDOWS_RUN_STREAMS, (outs, errs, wine_errs))
           if text is not None and len(text) > RUN_LOG_KEEP]
    return ("run.log keeps the last %d characters of each stream, so only the end of %s" % (
        RUN_LOG_KEEP, " and of ".join(cut))) if cut else ""


def windows_run_log(outs, errs, wine_errs=None):
    """windows/run.log's text after the run's line: up to RUN_LOG_KEEP characters from each stream's end under a plain '--- '
    heading, by which other programs find the whole ones in the run's folder."""
    tail = "\n--- Wine's own standard error\n%s\n" % log_tail(wine_errs) if wine_errs is not None else ""
    return "--- standard output\n%s\n--- standard error\n%s\n%s" % (log_tail(outs), log_tail(errs), tail)


WINDOWS_TIME_STATUS = 5            # the start-up's exit status when HALO2_PORT_WINDOWS_SECONDS ends a run
WINDOWS_STACK_WORD_BYTES = 4       # the Windows program has a 32-bit stack
WINDOWS_CRASH_CALLERS = 4          # callers in the crash summary. The report lists them all.


def windows_end_kind(missing, crashed, interrupted, waited_out, status, said_still):
    """How a Windows run ended, in the words the Linux run's report uses; "no status" when a desktop run's status file never
    came."""
    if missing:
        return "missing function"
    if crashed:
        return "fault"
    if interrupted:
        return "interrupt"
    if waited_out:
        return "no status"
    if status == WINDOWS_TIME_STATUS or said_still:
        return "time limit"
    return "exit"


WINDOWS_GLOBAL_TYPES = "DBRGSCV"    # nm letters for data, including common and weak variables


def missing_kinds(windows, library):
    """([(mangled, plain, group)] of the functions a program lacks, [(mangled, bytes)] of its globals), imports left out.
    Their Linux objects tell them apart and give their sizes where known."""
    kinds, sizes = {}, {}
    for symbols in windows.link.tables.values():
        for name, kind, size in symbols:
            if kind in STRONG_TYPES or kind in WEAK_TYPES:
                kinds[name] = kind
                sizes[name] = max(sizes.get(name, 0), size or 0)
    functions, variables = [], []
    for row, libraries in windows.rows:
        if library not in libraries or row.mangled.startswith("__imp_"):
            continue
        name = windows_elf_name(row.mangled)
        if name in kinds:
            is_global = kinds[name] in WINDOWS_GLOBAL_TYPES
        else:
            is_global = row.mangled.startswith("?") and (MS_DATA_RE.match(row.mangled) or "(" not in row.name)
        if is_global:
            variables.append((row.mangled, max(WINDOWS_GLOBAL_MIN_SIZE, sizes.get(name) or WINDOWS_GLOBAL_DEFAULT_SIZE)))
        else:
            functions.append((row.mangled, row.name, row.group))
    return functions, variables


class WindowsRun:
    """One run of a Windows program under Wine: the program with stand-ins for what it lacks, its start and its end, and its
    report (windows/run.log, run.txt). The program ends itself at the time limit; a Wine process is never stopped from here."""

    def __init__(self, windows):
        self.windows, self.args, self.out = windows, windows.args, windows.out
        self.folder, self.seconds = self.out / "run", max(1, int(windows.args.windows_run))
        self.rows, self.notes, self.where = [], [], ""
        self.stopped_at = self.whole_status = self.status = self.desktop = self.wine_errors = None

    def row(self, *cells):
        """Add a row to run.txt. It has five cells, the kind first. Cells that are not given stay empty."""
        self.rows.append(tuple(cells) + ("",) * (5 - len(cells)))

    def link_with_stand_ins(self):
        """The program for the first C library with stand-ins for missing names except imports. Returns why it fails, or None."""
        library, files = self.windows.libraries[0], self.windows.files
        functions, variables = missing_kinds(self.windows, library)
        source, obj = self.out / "stand-ins.c", self.out / "stand-ins.obj"
        source.write_text(windows_standins_text(functions, variables))
        if files.run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", source, "-o", obj]).returncode:
            return "the stand-ins do not compile (windows/stand-ins.c)"
        self.program = self.out / ("image-run-%s.exe" % library)
        p = self.windows.run_linker(library, self.program, more=[obj])
        if p.returncode or not self.program.exists():
            return "the image with stand-ins does not link: %s" % ((p.stdout + p.stderr).strip().splitlines() or ["?"])[-1][:200]
        self.title = "  windows run (%s, %d stand-ins: %d functions, %d globals)" % (
            self.program.name, len(functions) + len(variables), len(functions), len(variables))
        self.map = self.program.with_suffix(".map")
        rows, owner = windows_map(self.map)
        self.code = WindowsCode(rows, 0, self.program, owner)
        return None

    # ---- the run

    def environment(self):
        """What the program gets. Wine turns a path's letters by the locale's character set, so that with "C" a folder named
        outside ASCII could not be opened."""
        script, _ = gamepad_script(self.args, self.folder)
        self.picture = self.folder / "frame.bmp" if self.args.frame is not None else None
        env = dict(os.environ, **run_environment(self.args, self.root, script, self.picture))
        env.update(WINEDEBUG="-all", LC_ALL="C.UTF-8", HALO2_PORT_ROOT="Z:%s" % self.root,
                   HALO2_PORT_WINDOWS_SECONDS=str(self.seconds))
        env.setdefault(WINDOWS_STACK_WORDS_SETTING, str(THREAD_STACK_BYTES // WINDOWS_STACK_WORD_BYTES))
        if self.requests is not None:
            env[WINDOWS_PLACES_FILE_SETTING] = str(self.requests.file)
        return windows_run_env(env)

    def reader_of(self, env):
        """What is read from the program while it runs: the devices' counters, and --sample's samples."""
        args = self.args
        self.fields, self.unread = windows_progress_fields(self.windows.probe, self.out, self.code.rows)
        counter = next((at for at, name in self.code.rows if name == "_" + WORK_COUNTER), None)
        if counter is not None:
            self.fields.append((WORK_LABEL, counter, "<I"))
        self.sampler = WindowsSampler(self.map, args.sample, self.picture, args.watch, script_bodies(args), self.requests,
                                      watch_file_of(args), self.out / WATCH_ADDED_FILE) if args.sample else None
        return WindowsProgressReader(self.program, "HALO2_PORT_ROOT=" + env["HALO2_PORT_ROOT"], self.fields, self.began,
                                     self.sampler) if self.fields or self.sampler else None

    def go(self, wine):
        """Runs the program: its output goes to files, since a pipe can outlive it, and the PC's address randomisation is off."""
        self.folder.mkdir()
        self.root, self.root_before, self.root_shown = run_root(self.args.port_root, self.folder)
        self.out_file, self.err_file = self.folder / "stdout.txt", self.folder / "stderr.txt"
        self.requests = WindowsPlaceRequests(self.folder / "places-request", self.err_file) if self.args.sample else None
        env = self.environment()
        self.began = time.monotonic()
        self.reader = self.reader_of(env)
        if self.reader is not None:
            self.reader.start()
        told = FileLines(self.err_file, say_data_line)      # the program's words on the game's data, printed as it says them
        turn_off_randomisation = self.windows.runtime.no_randomisation
        if self.args.windows_desktop:
            self.run_on_desktop(wine, env, told, turn_off_randomisation)
        else:
            with open(self.out_file, "wb") as out, open(self.err_file, "wb") as err:
                self.status, self.stopped_at = windows_wait([wine, str(self.program)], self.folder, env, out, err,
                                                            turn_off_randomisation, told)
        self.took = time.monotonic() - self.began
        if self.reader is not None:
            self.reader.stop()
        if self.stopped_at is not None:
            self.windows.link.interrupted.append("the Windows run (Ctrl+C after %.0f s)" % self.stopped_at)

    def run_on_desktop(self, wine, env, told, turn_off_randomisation):
        """--windows-desktop: on a desktop of Wine's own with no display driver, where its windows open and nothing reaches a
        display. Its output and status come back through files; the status is waited for up to the time limit and
        WINDOWS_DESKTOP_GRACE more. The program is then an orphan a few processes down, so when reading its memory link.py
        tries to become its parent. A system may let a process read only its descendants' memory."""
        for name in WINDOWS_DESKTOP_UNSET:
            env.pop(name, None)
        self.desktop = "halo2-port-run-%d" % os.getpid()
        self.where = " on a desktop with no display driver (%s, %s)" % (self.desktop, self.args.windows_desktop)
        command, batch, text = windows_desktop_start(wine, self.program, self.folder, self.args.windows_desktop, self.desktop)
        with open(batch, "w", newline="") as f:
            f.write(text)
        parent = self.reader is not None and child_subreaper(True)
        errors, status = self.folder / "wine-stderr.txt", self.folder / "status.txt"
        with open(self.folder / "wine-stdout.txt", "wb") as out, open(errors, "wb") as err:
            self.wine_status, self.stopped_at = windows_wait(command, self.folder, env, out, err, turn_off_randomisation, told)
        until = time.monotonic() + WINDOWS_INTERRUPT_WAIT if self.stopped_at is not None else \
            self.began + self.seconds + WINDOWS_DESKTOP_GRACE
        while self.whole_status is None and time.monotonic() <= until:
            try:
                if status.exists():
                    self.whole_status = windows_desktop_status(status.read_text(errors="replace"))
                time.sleep(WINDOWS_WAIT_STEP if self.whole_status is None else 0)
            except KeyboardInterrupt:
                self.stopped_at = time.monotonic() - self.began if self.stopped_at is None else self.stopped_at
                until = time.monotonic()
        self.status = self.whole_status & 0xff if self.whole_status is not None else None   # as a plain start's parent gets it
        for path in (self.out_file, self.err_file):
            path.touch()
        self.wine_errors = self.text_of(errors)
        if parent:
            child_subreaper(False)

    @staticmethod
    def text_of(path):
        """A stream's file, a character a byte, without carriage returns."""
        return path.read_bytes().decode("latin-1").replace("\r", "")

    # ---- the report

    def read_streams(self):
        """Reads the program's standard output and error for the report and log.
        A single line replaces each list of thread locations requested by the sampler.
        run/stderr.txt has all the lists, samples.tsv only those used in samples."""
        self.text = self.text_of(self.out_file)
        self.lists, self.errors = windows_request_lists(self.text_of(self.err_file), lambda l: (
            "(port/link.py: the threads' places at request %d, %d lines, left out here: windows/run/stderr.txt has them, "
            "samples.tsv their names)" % (l["number"], l["lines"])))
        if self.requests is not None:
            self.requests.file.unlink(missing_ok=True)
        self.both = self.text + self.errors

    def write_log(self):
        """Write windows/run.log and return a description of the streams cut short, or an empty string if all fit."""
        first = "%s under Wine%s, %.1f s, exit %s" % (self.program.name, self.where, self.took, self.status)
        if self.desktop:
            first += " (the program's status %s; Wine's explorer exit %s)" % (
                "not written" if self.whole_status is None else "0x%08X" % self.whole_status, self.wine_status)
        if self.stopped_at is not None:
            first += " (Ctrl+C after %.0f s)" % self.stopped_at
        cut = windows_log_cut(self.text, self.errors, self.wine_errors)
        write_log(self.out / "run.log", first + ("; " + cut if cut else "") + "\n",
                  windows_run_log(self.text, self.errors, self.wine_errors))
        return cut

    def place(self, address, base):
        """An address of the run in words. base: where the program lay."""
        self.code.delta = base - WINDOWS_BASE
        return self.code.place(address) or "0x%08x, outside the image" % address

    def say_missing(self, m):
        """Report the first missing function and locate its caller one byte before the return address."""
        group, name, mangled, caller, base = m.groups()
        place = self.place(int(caller, 16) - 1, int(base, 16))
        self.row("missing", group, name, mangled, place)
        return "stopped at the first missing function: %s (%s), called from %s" % (name, group, place)

    def say_crash(self, m):
        """Reports where the program crashed and which functions called it.
        The first thread in the start-up's list is the one that crashed and can give more of its stack."""
        code, pc, image_base, access, address, stack_text = m.groups()
        at, base, exception = int(pc, 16), int(image_base, 16), windows_exception_words(code)
        thread = WINDOWS_PLACE_RE.search(self.both, m.end())
        # Match the printed addresses exactly, including leading zeros, before using the thread's stack words.
        words = (thread["words"] or "").split() if thread and thread["pc"] == pc else []
        stack = [int(word, 16) for word in fuller_stack(words, (stack_text or "").split())]
        chain = WINDOWS_FRAMES_RE.search(self.both, m.end())
        frames = [int(word, 16) for word in chain.group(1).split()] if chain else []
        said = "crashed (exception 0x%s%s) at %s%s" % (
            code, ", " + exception if exception else "", self.place(at, base),
            ", %s 0x%s" % (access, address) if access else "")
        self.row("crash", code, said)
        callers = [self.place(caller - 1, base) for caller, _ in self.code.callers_by_frames(stack, frames, at)]
        for caller in callers:
            self.row("stack", "", caller)
        return said + ("; called from (innermost first): " + " <- ".join(callers[:WINDOWS_CRASH_CALLERS]) if callers else "")

    def say_end(self):
        """Find out how the run ended and add the rows on it.
        said gets the words for the summary. started tells whether the start-up came as far as calling main."""
        missing, crash = WINDOWS_MISSING_RE.search(self.both), WINDOWS_CRASH_RE.search(self.both)
        still = "still running after" in self.both
        no_status = self.desktop is not None and self.whole_status is None
        kind = windows_end_kind(missing, crash, self.stopped_at is not None, no_status, self.status, still)
        if kind == "missing function":
            self.said = self.say_missing(missing)
        elif kind == "fault":
            self.said = self.say_crash(crash)
        elif kind == "interrupt":
            ended = "the program ended with exit %s" % self.status if self.status is not None else \
                "the program had not ended %d s later (it got the interrupt too; nothing was stopped)" % WINDOWS_INTERRUPT_WAIT
            self.said = "interrupted (Ctrl+C) after %.0f s: %s" % (self.stopped_at, ended)
        elif kind == "no status":
            self.said = "no status after %.0f s: the batch on the desktop did not end (Wine's own standard error is in run.log); " \
                        "nothing was stopped" % self.took
        elif kind == "time limit":
            self.said = "still going after %d s (the start-up ended it)" % self.seconds
        else:
            self.said = "ended with exit %s" % self.status
        self.started = "start-up done; calling main" in self.both
        self.row("status", str(self.status), self.said, "%.1f s" % self.took,
                 "" if self.started else "the start-up did not finish")
        self.row("ended", kind, self.said)
        if self.desktop:
            self.row("desktop", self.desktop, self.args.windows_desktop + ", no display driver", "no status written"
                     if self.whole_status is None else "the program's status 0x%08X" % self.whole_status)

    def append_report_rows(self, rows, summary):
        """Append this part of the report and keep its summary if it has one."""
        self.rows.extend(rows)
        if summary:
            self.notes.append(summary)

    def say_streams(self, cut):
        """What the streams say beside the end: the gamepad's steps, the game's data, the threads' places at the time limit
        or at a crash."""
        steps = RUNTIME_PAD_RE.findall(self.both)
        if steps:
            self.row("pad", "runtime", "%d lines; last: %s" % (len(steps), steps[-1]))
        self.append_report_rows(*data_words(self.both))
        if cut:
            self.row("log", "cut", cut, "run.log")
            self.notes.append(cut)
        self.append_report_rows(*windows_thread_places(self.errors, self.code))

    def say_progress(self):
        unread = "; " + self.unread if self.unread else ""
        if not self.fields:
            if self.unread:
                self.row("progress", "", "", "", self.unread)
        elif self.reader.rows:
            write_table(self.out / "progress.tsv", ["seconds"] + [f[0] for f in self.fields],
                        (["%.2f" % seconds] + list(values) for seconds, values in self.reader.rows))
            words = progress_summary(self.fields, self.reader.rows)[0]
            self.row("progress", "", words, "progress.tsv", self.unread)
            self.notes.append("what it reached (windows/progress.tsv): %s%s" % (words, unread))
        else:
            self.row("progress", "", "", "", "not read: " + self.reader.problem + unread)
            self.notes.append("what it reached: not read (%s)" % self.reader.problem)

    def say_samples(self):
        if self.sampler is None:
            return
        if not self.sampler.samples:
            self.row("samples", "", "", "", "none taken: " + self.reader.problem)
            self.notes.append("samples: none taken (%s)" % self.reader.problem)
            return

        def game_code(function):
            obj = function[2] or ""             # (with no owner known every name counts)
            return not obj or obj.endswith(".obj") and ":" not in obj and not obj.startswith(WINDOWS_PORT_OBJECTS)
        words, rows = write_samples(self.out, self.sampler, self.sampler.where, game_code)
        self.append_report_rows(rows, "samples: " + words)
        self.row("samples", "threads' places", self.requests.words(), "samples.tsv",
                 "%d lists in the run's standard error" % len(self.lists))

    def say_picture(self):
        if self.picture is None:
            return
        numbers = frame_numbers(self.picture)
        words = "the newest frame: %d x %d, %d pixels not black, %d distinct colours" % numbers[:4] if numbers else \
            "no frame file was written"
        self.row("frame", "", words)
        self.notes.append(words)

    def say_drives(self):
        """Report what the run leaves in the console's drives.
        Remove the files it creates and the picture unless --keep-run-files is set."""
        drives = drive_summary(self.root) or "none"
        self.row("drives", "", drives, self.root_shown)
        self.notes.append("the drives after the run (%s): %s" % (self.root_shown, drives))
        if self.args.keep_run_files:
            return
        gone = remove_run_files(self.root, self.root_before, [self.picture, companion_file(self.picture)] if self.picture else [])
        if gone:
            self.notes.append(gone + " (--keep-run-files keeps them)")
            self.row("deleted", "", gone, self.root_shown)
        if not self.args.port_root:
            shutil.rmtree(self.root, ignore_errors=True)

    def report(self):
        """Writes windows/run.log and run.txt, removes run files unless kept and returns the summary's line."""
        self.read_streams()
        cut = self.write_log()
        self.say_end()
        self.say_streams(cut)
        self.say_progress()
        self.say_samples()
        self.say_picture()
        self.say_drives()
        with open(self.out / "run.txt", "w") as f:
            f.write("".join("\t".join(row) + "\n" for row in self.rows))
        return self.title + " under Wine%s, %.1f s, exit %s: %s (windows/run.log, run.txt)" % (
            self.where, self.took, self.status, "; ".join(
                [("" if self.started else "(the start-up did not finish) ") + self.said] + self.notes))


def run_windows_program(windows):
    """--windows-run: runs the Windows program under Wine, in a prefix that needs no update; returns the summary's lines."""
    run = WindowsRun(windows)
    wrong = run.link_with_stand_ins()
    if wrong:
        return ["  windows run: " + wrong]
    wine, why_not = windows.probe.wine_ready()
    if not wine:
        return [run.title + ": linked, not run (%s)" % why_not]
    run.go(wine)
    return [run.report()]
