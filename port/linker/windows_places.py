"""Read the thread locations that the Windows startup code reports.
Start at WindowsPlaceRequests to ask for a sample during a run.
Start at windows_thread_places for the report at a crash or the time limit."""

import itertools
import re
import struct
import time
from pathlib import Path

from .common import plural
from .windows_objects import WINDOWS_BASE


WINDOWS_CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]+) at 0x([0-9a-f]+) \(image base "
                              r"0x([0-9a-f]+)\)(?:; (reading|writing|running) 0x([0-9a-f]+))?(?:; stack: ([0-9a-fx ]+))?")
# The return addresses along the crashed thread's frame pointers, if any. The startup code can also put
# a return address found on the stack for a call into a library first.
WINDOWS_FRAMES_RE = re.compile(r"^port windows: the frames at the crash:((?: 0x[0-9a-f]{8})+)$", re.M)

# the exceptions the Windows run's summary names
WINDOWS_EXCEPTION_WORDS = {"c0000005": "an access violation", "c00000fd": "a stack overflow"}


def windows_exception_words(code):
    """The words for a crash line's exception code (its hex digits), or ""."""
    try:
        return WINDOWS_EXCEPTION_WORDS.get("%08x" % int(code, 16), "")
    except ValueError:
        return ""


def fuller_stack(words, callers):
    """Return words if it contains every address in callers in order, with gaps allowed. Otherwise return callers.
    words holds the crashed thread's stack words from the thread list. callers holds the return addresses
    from the crash line. Both searches start at the stack pointer and have limits. The crash line can
    include callers farther up the stack."""
    left = iter(words)
    return words if all(caller in left for caller in callers) else callers


# The start-up's lines for its threads' places (port/runtime/windows/start_places.h), at a time limit or crash: a line before
# them, a line a thread (its id, its instruction and stack pointers, its stack's top and words, or why it could not be read),
# and a line after them; each count is checked against the lines.
WINDOWS_PLACES_HEAD_RE = re.compile(r"^port windows: the threads at (the time limit|the crash): (\d+) .*?up to (\d+) "
                                    r"stack words each.*$", re.M)
WINDOWS_PLACES_END_RE = re.compile(r"^port windows: the threads' places end \(lines written: (\d+)\)$", re.M)
WINDOWS_PLACES_FAILED_RE = re.compile(r"^port windows: the threads' places(?::| were) .*$", re.M)
# a list's last line wherever it stands in a stream's raw bytes
WINDOWS_PLACES_LAST_RE = re.compile(r"port windows: the threads' places end \(lines written: \d+\)")
WINDOWS_PLACE_RE = re.compile(
    r"^port windows: thread 0x([0-9a-f]{8})( \(the main thread\))?(?: at 0x(?P<pc>[0-9a-f]{8}) \(image base "
    r"0x([0-9a-f]{8})\); stack pointer 0x([0-9a-f]{8}), top (0x[0-9a-f]{8}|unknown)(?:; stack words:(?:(?P<words>(?: "
    r"0x[0-9a-f]{8})+)| none \(([^)]*)\)))?| (could not be opened \(.*\))| at (an unknown place \(.*\)))$", re.M)
WINDOWS_PLACE_FRAMES = 24           # the callers a thread's row gives at most, as the Linux run's
WINDOWS_SUMMARY_FRAMES = 8          # callers shown in the thread summary
WINDOWS_STACK_WORDS_SETTING = "HALO2_PORT_WINDOWS_STACK_WORDS"   # the start-up's words a thread (at most 4,096)

# The same on request, which is how a sample reads the threads of a Windows program without stopping it: a thread of the
# start-up's looks for the file this setting names, writes the places under a line that counts the requests from 1, and
# removes the file. A request is waited for WINDOWS_REQUEST_WAIT seconds; one without an answer doubles the next one's wait, up
# to WINDOWS_REQUEST_LONGEST, since a busy machine is slow. If none of the first WINDOWS_REQUEST_TRIES gets an answer,
# even a late one, no more are made.
WINDOWS_PLACES_FILE_SETTING = "HALO2_PORT_WINDOWS_PLACES_FILE"
WINDOWS_REQUEST_HEAD_RE = re.compile(r"^port windows: the threads at request (\d+): (\d+) .*?up to (\d+) stack words "
                                     r"each.*$", re.M)
WINDOWS_REQUEST_FAILED_RE = re.compile(r"^port windows: the threads on request: .*$", re.M)
WINDOWS_REQUEST_POLL_SECONDS = 0.005
WINDOWS_REQUEST_WAIT = 2.0
WINDOWS_REQUEST_LONGEST = 10.0
WINDOWS_REQUEST_TRIES = 3


def windows_request_lists(text, mark=None):
    """Return the thread lists written on request and the text that remains after removing them.

    Each list is a dictionary with these fields.
        number    The request number.
        said      The thread count in the first line.
        words     The maximum number of stack words per thread.
        places    The matches for WINDOWS_PLACE_RE.
        lines     The number of thread lines, including those that do not match.
        ended     The count in the last line, or None if that line is missing.

    A list ends at its closing line or where the next list begins. Messages from other threads
    stay in the remaining text. If supplied, mark takes a list's dictionary and returns a line
    to put in the remaining text where that list began."""
    heads = list(WINDOWS_REQUEST_HEAD_RE.finditer(text))
    if not heads:
        return [], text
    starts = sorted([m.start() for m in heads] + [m.start() for m in WINDOWS_PLACES_HEAD_RE.finditer(text)])
    # cuts has (start, end, the line put there or None) for each stretch that is taken out of text.
    lists, cuts = [], []
    for head in heads:
        stop = next((start for start in starts if start > head.start()), len(text))
        end_line = WINDOWS_PLACES_END_RE.search(text, head.end(), stop)
        last = end_line.start() if end_line else stop
        thread_lines, places = [], []
        at = head.end()
        while at < last:
            line_end = text.find("\n", at, last)
            if line_end < 0:
                line_end = last
            if text.startswith("port windows: thread ", at):
                thread_lines.append((at, line_end, None))
                match = WINDOWS_PLACE_RE.match(text, at, line_end)
                if match:
                    places.append(match)
            at = line_end + 1
        number, said, words = map(int, head.groups())
        lists.append({"number": number, "said": said, "words": words, "places": places,
                      "lines": len(thread_lines), "ended": int(end_line.group(1)) if end_line else None})
        cuts.append((head.start(), head.end(), mark(lists[-1]) if mark else None))
        cuts.extend(thread_lines)
        if end_line:
            cuts.append((end_line.start(), end_line.end(), None))
    rest, at = [], 0
    for start, stop, line in cuts:
        rest.append(text[at:start])
        if line is not None:
            rest.append(line + "\n")
        at = stop + 1 if text.startswith("\n", stop) else stop
    rest.append(text[at:])
    return lists, "".join(rest)


class WindowsThread:
    """A reported thread's registers and stack words, or the reason the startup code could not read them."""

    def __init__(self, match):
        number, main, pc, base, sp, self.top, words, self.no_words, unopened, unknown = match.groups()
        self.number, self.main, self.error = int(number, 16), bool(main), unopened or unknown
        self.words = [int(word, 16) for word in (words or "").split()]
        if not self.error:
            self.pc, self.base, self.sp = int(pc, 16), int(base, 16), int(sp, 16)

    def call_chain(self, code):
        """Find callers in the reported stack words, with no further reads from the thread."""
        data = struct.pack("<%dI" % len(self.words), *self.words)
        return code.call_chain(self.sp, self.pc, data, lambda address, size: None)


class ThreadPlaces:
    """Report where the Windows program's threads are at a crash or the time limit.
    text is the program's standard error. code is its WindowsCode instance.
    rows holds the entries for run.txt, one per thread plus any errors.
    note() returns the text for the run summary."""

    def __init__(self, text, code):
        self.code = code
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

    def read(self, match, crashed):
        """Append a report row for one thread.
        For a readable thread, adjust the code addresses to the reported image base.
        Save a summary for the thread that crashed or, otherwise, for the main thread."""
        thread = WindowsThread(match)
        label = "0x%08x%s" % (thread.number, " (main)" if thread.main else "")
        if thread.error:
            self.rows.append(("thread", label, thread.error, "",
                              "the thread that crashed" if crashed else ""))
            return
        self.code.delta = thread.base - WINDOWS_BASE
        chain = thread.call_chain(self.code)
        frames = [frame for frame, _ in itertools.groupby(self.code.place(caller - 1) for caller, _ in chain)]
        where = "at " + (self.code.place(thread.pc) or "0x%08x (outside the image)" % thread.pc)
        shown = ", called from (innermost first): %s" % " <- ".join(frames[:WINDOWS_SUMMARY_FRAMES]) if frames else ""
        if crashed:
            who = "the main thread" if thread.main else label
            self.crashed = "the thread that crashed (%s) %s%s" % (who, where, shown)
        elif thread.main:
            self.main = "the main thread %s%s" % (where, shown)
        self.rows.append(("thread", label, where, " <- ".join(frames[:WINDOWS_PLACE_FRAMES]), "%sstack pointer 0x%08x, top %s; %s" % (
            "the thread that crashed, as the exception left it; " if crashed else "", thread.sp, thread.top,
            "%d stack words, %d callers among them" % (len(thread.words), len(chain)) if thread.words else
            "no stack words (%s)" % thread.no_words if thread.no_words else "no stack words asked")))

    def check_counts(self):
        """Add a warning row unless the opening and closing counts agree with both the number
        of thread lines and the number we can parse. Require exactly one opening and one closing line."""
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


def windows_thread_places(text, code):
    """(run.txt's rows, the summary's words) of ThreadPlaces; ([], "") where the text has no such line."""
    found = ThreadPlaces(text, code)
    return (found.rows, found.note()) if found.heads or found.lines or found.failed else ([], "")


class WindowsPlaceRequests:
    """Ask the startup code where the threads of a running Windows program are executing.
    begin() creates the request file. answer() returns None while the request is pending.
    Once the file is gone, it returns the newest complete answer in the form windows_request_lists gives.
    It returns False if there is no pending request, no answer or the wait ends with the file still present.
    ask() makes the request and waits for the answer. off says why requests stop.
    asked counts attempts and answered counts requests that return a list.
    late counts new complete lists that answer() leaves unused. These include older lists in the
    same read and lists found when the wait ends with the request file still present."""

    def __init__(self, request_file, errs_path, wait=WINDOWS_REQUEST_WAIT):
        self.file, self.errs_path, self.wait = Path(request_file), Path(errs_path), wait
        self.first_wait = wait
        self.asked = self.answered = self.late = self.number = 0
        self.offset, self.off, self.said, self.until = 0, "", [], None

    def read(self):
        """Return the complete thread lists written since the last read, newest last. A list is complete if its last line is
        there. The next read starts after the last of them.
        Also add to said each new line in which the start-up reports that it cannot answer requests. Once there is one, the
        next request without an answer is the last."""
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
        """Check for an answer to the current request. With last set, end the wait now.
        Return None while waiting. Once the request file disappears, return the newest
        complete list if one is available. Return False if there is no request, the file
        disappears without an answer or the wait ends with the file still present."""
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
            # take the newest list for this request's and count any before it as late and leave them out
            self.late += len(lists) - 1
            self.answered += 1
            return lists[-1]
        # the file was still there, or it went without a new complete list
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
            time.sleep(WINDOWS_REQUEST_POLL_SECONDS)

    def words(self):
        """The requests in a few words, for the samples' note."""
        return "%d request%s, %d answered%s%s" % (
            self.asked, plural(self.asked), self.answered,
            ", %d answer%s late and left out (the wait grown from %g s to %g s)" % (
                self.late, plural(self.late), self.first_wait, self.wait) if self.late else "",
            "; no more were made: " + self.off if self.off else "")
