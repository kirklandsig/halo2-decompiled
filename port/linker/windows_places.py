"""Where a Windows program's threads are, asked of its start-up while it runs."""

import bisect
import itertools
import re
import time
from pathlib import Path

from .names import demangle_all
from .windows_objects import WINDOWS_BASE, follows_call, windows_where


WINDOWS_CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]+) at 0x([0-9a-f]+) \(image base "
                              r"0x([0-9a-f]+)\)(?:; (reading|writing) 0x([0-9a-f]+))?(?:; stack: ([0-9a-fx ]+))?")

# the exceptions the start-up's crash report treats on their own
WINDOWS_EXCEPTION_WORDS = (("c0000005", "an access violation"), ("c00000fd", "a stack overflow"))


def windows_exception_words(code):
    """The words for a crash line's exception code (its hex digits), or ""."""
    try:
        return dict(WINDOWS_EXCEPTION_WORDS).get("%08x" % int(code, 16), "")
    except ValueError:
        return ""


# The start-up's lines for its threads' places (port/runtime/windows/start.c), at its time limit and at a crash: a line before
# them, a line a thread (its id, its instruction and stack pointers, its stack's top and words, or why it could not be read),
# and a line after them; each count is checked against the lines.
WINDOWS_PLACES_HEAD_RE = re.compile(r"^port windows: the threads at (the time limit|the crash): (\d+) .*?up to (\d+) "
                                    r"stack words each.*$", re.M)
WINDOWS_PLACES_END_RE = re.compile(r"^port windows: the threads' places end \(lines written: (\d+)\)$", re.M)
WINDOWS_PLACES_FAILED_RE = re.compile(r"^port windows: the threads' places(?::| were) .*$", re.M)
# a list's last line wherever it stands in a stream's raw bytes
WINDOWS_PLACES_LAST_RE = re.compile(r"port windows: the threads' places end \(lines written: \d+\)")
WINDOWS_PLACE_RE = re.compile(
    r"^port windows: thread 0x([0-9a-f]{8})( \(the main thread\))?(?: at 0x([0-9a-f]{8}) \(image base "
    r"0x([0-9a-f]{8})\); stack pointer 0x([0-9a-f]{8}), top (0x[0-9a-f]{8}|unknown)(?:; stack words:(?:((?: "
    r"0x[0-9a-f]{8})+)| none \(([^)]*)\)))?| (could not be opened \(.*\))| at (an unknown place \(.*\)))$", re.M)
WINDOWS_PLACE_FRAMES = 24           # the image's return addresses a thread's row gives, as the Linux run's
WINDOWS_STACK_WORDS_SETTING = "HALO2_PORT_WINDOWS_STACK_WORDS"   # the start-up's words a thread (at most 4,096)

# The same on request, which is how a sample reads the threads of a Windows program without stopping it: a thread of the
# start-up's looks for the file this setting names, writes the places under a line that counts the requests from 1, and
# removes the file. A request is waited for WINDOWS_REQUEST_WAIT seconds; one without an answer doubles the next one's wait, up
# to WINDOWS_REQUEST_LONGEST, since a busy machine is slow; after WINDOWS_REQUEST_TRIES without any no more are made.
WINDOWS_PLACES_FILE_SETTING = "HALO2_PORT_WINDOWS_PLACES_FILE"
WINDOWS_REQUEST_HEAD_RE = re.compile(r"^port windows: the threads at request (\d+): (\d+) .*?up to (\d+) stack words "
                                     r"each.*$", re.M)
WINDOWS_REQUEST_FAILED_RE = re.compile(r"^port windows: the threads on request: .*$", re.M)
WINDOWS_REQUEST_WAIT = 2.0
WINDOWS_REQUEST_LONGEST = 10.0
WINDOWS_REQUEST_TRIES = 3


def windows_request_lists(text, mark=None):
    """The lists of threads' places a Windows run wrote on request, and the text without them: ([{number, said (the count its
    first line gives), words (the stack words a thread), places (WINDOWS_PLACE_RE's matches), lines (the thread lines, in that
    form or not), ended (the count its last line gives, or None)}], the rest). A list ends at its last line, or where the next
    one begins; a line another thread wrote meanwhile stays in the rest. mark: a function of a list's dict whose line stands
    in the rest where the list began."""
    heads = list(WINDOWS_REQUEST_HEAD_RE.finditer(text))
    if not heads:
        return [], text
    starts = sorted([m.start() for m in heads] + [m.start() for m in WINDOWS_PLACES_HEAD_RE.finditer(text)])
    lists, cuts = [], []
    for h in heads:
        stop = next((a for a in starts if a > h.start()), len(text))
        e = WINDOWS_PLACES_END_RE.search(text, h.end(), stop)
        last = e.start() if e else stop
        own, at = [], h.end()
        while at < last:
            nl = text.find("\n", at, last)
            nl = last if nl < 0 else nl
            if text.startswith("port windows: thread ", at):
                own.append((at, nl))
            at = nl + 1
        places = [m for a, b in own for m in [WINDOWS_PLACE_RE.match(text, a, b)] if m]
        lists.append({"number": int(h.group(1)), "said": int(h.group(2)), "words": int(h.group(3)),
                      "places": places, "lines": len(own), "ended": int(e.group(1)) if e else None})
        cuts.append((h.start(), h.end(), mark(lists[-1]) if mark else None))
        cuts += [(a, b, None) for a, b in own + ([(e.start(), e.end())] if e else [])]
    rest, at = [], 0
    for a, b, line in sorted(cuts, key=lambda c: c[0]):
        rest.append(text[at:a])
        if line is not None:
            rest.append(line + "\n")
        at = b + 1 if text[b:b + 1] == "\n" else b
    rest.append(text[at:])
    return lists, "".join(rest)


class ThreadPlaces:
    """The threads' places a Windows start-up writes at its time limit or at a crash, in words: rows, run.txt's, one a thread,
    and note, the summary's part. text: the program's standard error; places and keys, the program's map; plain, {name: as a
    person reads it}, which gets the names used; code, pe_reader's, by which a stack's word counts as a return address only
    where it follows a call."""

    def __init__(self, text, places, keys, plain, code):
        self.places, self.keys, self.plain, self.code = places, keys, plain, code
        self.rows, self.main, self.crashed = [], "", ""
        text = windows_request_lists(text)[1]               # the samples' own lists are not the end's
        self.heads, self.ends = WINDOWS_PLACES_HEAD_RE.findall(text), WINDOWS_PLACES_END_RE.findall(text)
        self.failed = [line[len("port windows: "):] for line in WINDOWS_PLACES_FAILED_RE.findall(text)]
        self.lines = sum(1 for line in text.split("\n") if line.startswith("port windows: thread "))
        self.threads = list(WINDOWS_PLACE_RE.finditer(text))
        at_crash = bool(self.heads) and self.heads[0][0] == "the crash"
        for number, thread in enumerate(self.threads):
            self.read(thread, at_crash and number == 0)     # the first line of a crash's list is the thread that crashed
        self.check_counts()
        self.rows += [("thread", "not read", words, "", "") for words in self.failed]

    def rebased(self, word, base):
        """An address of the running program as the map has it, or None outside the program."""
        return word - base + WINDOWS_BASE if 0 <= word - base < 0x4000000 else None

    def name(self, at):
        i = bisect.bisect_right(self.keys, at)
        if i and self.places[i - 1][1] not in self.plain:
            self.plain.update(demangle_all([self.places[i - 1][1]]))
        return windows_where(self.places, self.keys, self.plain, at)

    def callers(self, words, base):
        """The return addresses among a stack's words, as the map has them."""
        found = [self.rebased(word, base) for word in words]
        return [at for at in found if at is not None and
                (self.code is None or follows_call(self.code(at - WINDOWS_BASE - 7, 7)))]

    def read(self, thread, crashed):
        """One thread's line."""
        number, is_main = int(thread.group(1), 16), bool(thread.group(2))
        label = "0x%08x%s" % (number, " (main)" if is_main else "")
        if thread.group(9) or thread.group(10):             # it could not be opened, or read
            self.rows.append(("thread", label, thread.group(9) or thread.group(10), "",
                              "the thread that crashed" if crashed else ""))
            return
        at, base, stack = (int(thread.group(n), 16) for n in (3, 4, 5))
        words = [int(w, 16) for w in (thread.group(7) or "").split()]
        callers = self.callers(words, base)
        frames = [frame for frame, _ in itertools.groupby(self.name(a - 1) for a in callers)]
        inside = self.rebased(at, base)
        where = "at 0x%08x (outside the image)" % at if inside is None else "at " + self.name(inside)
        shown = ", with the image's return addresses on its stack (innermost first): %s" % " <- ".join(frames[:8]) if frames else ""
        if crashed:
            self.crashed = "the thread that crashed (%s) %s%s" % ("the main thread" if is_main else "0x%08x" % number, where, shown)
        elif is_main:
            self.main = "the main thread %s%s" % (where, shown)
        self.rows.append(("thread", label, where, " <- ".join(frames[:WINDOWS_PLACE_FRAMES]), "%sstack pointer 0x%08x, top %s; %s" % (
            "the thread that crashed, as the exception left it; " if crashed else "", stack, thread.group(6),
            "%d stack words, %d of them the image's return addresses" % (len(words), len(callers)) if words else
            "no stack words (%s)" % thread.group(8) if thread.group(8) else "no stack words asked")))

    def check_counts(self):
        """A row where the lines are not as many as the ones before and after them say."""
        said = int(self.heads[0][1]) if self.heads else None
        ended = int(self.ends[0]) if self.ends else None
        if len(self.heads) == len(self.ends) == 1 and said == ended == self.lines == len(self.threads):
            return
        self.rows.append(("thread", "count", "%s said before them, %d lines (%d in their form), %s said after them" % (
            "nothing" if said is None else said, self.lines, len(self.threads), "nothing" if ended is None else ended), "", ""))

    def note(self):
        """The summary's words."""
        return "; ".join(["the threads' places at %s (windows/run.txt): %d threads%s" % (
            self.heads[0][0] if self.heads else "the time limit", len(self.threads),
            ", up to %s stack words each" % self.heads[0][2] if self.heads else "")] +
            [words for words in (self.crashed, self.main) if words] + self.failed)


def windows_thread_places(text, places, keys, plain, code):
    """(run.txt's rows, the summary's words) of ThreadPlaces; ([], "") where the text has no such line."""
    found = ThreadPlaces(text, places, keys, plain, code)
    return (found.rows, found.note()) if found.heads or found.lines or found.failed else ([], "")


class WindowsPlaceRequests:
    """The threads' places of a running Windows program, asked of its start-up. begin() makes the request's file. answer() then
    says how it stands: None while it is waited for; the answer's list (windows_request_lists' form) once the start-up has
    removed the file; False when the wait is over, and the file is then taken away again. ask() does both and waits. off says
    why no more requests are made. asked, answered and late (answers that came after their wait) count."""

    def __init__(self, request_file, errs_path, wait=WINDOWS_REQUEST_WAIT):
        self.file, self.errs_path, self.wait = Path(request_file), Path(errs_path), wait
        self.first_wait = wait
        self.asked = self.answered = self.late = self.number = 0
        self.offset, self.off, self.said, self.until = 0, "", [], None

    def read(self):
        """The lists written since the last read whose last line is there, newest last; the next read starts after the last of
        them."""
        try:
            with open(self.errs_path, "rb") as f:
                f.seek(self.offset)
                text = f.read().decode("latin-1")
        except OSError:
            return []
        plain = text.replace("\r", "")
        lists = [l for l in windows_request_lists(plain)[0] if l["ended"] is not None]
        # the next read starts after the last list's last line, in the file's own bytes (one a character here, carriage
        # returns kept)
        ends = [m.end() for m in WINDOWS_PLACES_LAST_RE.finditer(text)]
        if ends:
            self.offset += ends[-1]
        for line in WINDOWS_REQUEST_FAILED_RE.findall(plain):
            if line not in self.said:
                self.said.append(line)
        return lists

    def begin(self):
        """Make a request: True when its file was made; False when none is made (no more are, or the last one is still out)."""
        if self.off or self.until is not None:
            return False
        self.asked += 1
        try:
            self.file.write_bytes(b"")
        except OSError as e:
            self.off = "the request's file could not be made (%s)" % (e.strerror or e)
            return False
        self.until = time.monotonic() + self.wait
        return True

    def answer(self, last=False):
        """How the request that is out stands (see the class); with last its wait ends now. False when none is out."""
        if self.until is None:
            return False
        gone = not self.file.exists()
        if not gone:
            if time.monotonic() < self.until and not last:
                return None
            try:
                self.file.unlink()
            except OSError:
                pass
        self.until = None
        lists = [l for l in self.read() if l["number"] > self.number]
        if lists:
            self.number = lists[-1]["number"]
        if gone and lists:
            # the newest list is this request's; one before it came after an earlier request's wait, and is counted and left
            # out
            self.late += len(lists) - 1
            self.answered += 1
            return lists[-1]
        # the file was still there (no list is this request's), or it went with no list written
        self.late += len(lists)
        self.wait = max(self.wait, min(2 * self.wait, WINDOWS_REQUEST_LONGEST))
        if self.said:
            self.off = "the start-up answers no more (%s)" % self.said[-1][len("port windows: "):]
        elif not self.answered and not self.late and self.asked >= WINDOWS_REQUEST_TRIES:
            self.off = "the start-up answered none of the first %d (an older one reads no %s)" % (
                self.asked, WINDOWS_PLACES_FILE_SETTING)
        return False

    def ask(self):
        """A request and its answer, waited for: the list, or None."""
        if not self.begin():
            return None
        while True:
            got = self.answer()
            if got is not None:
                return got or None
            time.sleep(0.005)

    def words(self):
        """The requests in a few words, for the samples' note."""
        return "%d request%s, %d answered%s%s" % (
            self.asked, "" if self.asked == 1 else "s", self.answered,
            ", %d answer%s late and left out (the wait grown from %g s to %g s)" % (
                self.late, "" if self.late == 1 else "s", self.first_wait, self.wait) if self.late else "",
            "; no more were made: " + self.off if self.off else "")
