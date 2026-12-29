#!/usr/bin/env python3
"""port/link/name_report.py: which functions a player's game was in when it crashed or stopped showing pictures.

    python3 port/link/name_report.py REPORT PROGRAM

REPORT is the player's report.txt or log.txt. PROGRAM must match the build that crashed.

  Linux    halo2-port from the player's folder, or the image-run.elf that link.py built.
  Windows  windows/image-msvcrt.exe from link.py, with its .map file beside it.

"The build" in report.txt gives the source commit. The player's built-from.txt gives the command to rebuild it.

For each crash the output gives the crash line, the function when known and its callers, innermost first.
Linux reports the callers directly. On Windows the stack can contain return addresses from calls that
have already ended. The script finds the chain of calls that fits best and marks uncertain callers
of the crashed thread with "perhaps". The script treats the reported frames as certain. The first
may be a possible call into a library found on the stack.
The other Windows threads follow, those in the same place on one line.

When the game shows no new picture for 10 seconds, the log can include its threads too. The game reports
up to 20 such stops per run. The script shows only stops with thread records. They come behind the crashes
in the same form, the main thread first when present.

To read the code, start at report_lines. windows_crashes, linux_crashes and standstills read the report.
Program names the addresses, and crash_lines makes the lines for one crash.

Exit status is 0 for a crash or such a standstill, 1 for neither and 2 for unreadable input or an unsuitable program.
"""

import argparse
import collections
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "port"))

from linker.call_chains import ImageCode  # noqa: E402
from linker.fault_report import FAULT_RE, FRAME_RE  # noqa: E402
from linker.names import bare_name  # noqa: E402
from linker.objects import text_symbols  # noqa: E402
from linker.windows_objects import WINDOWS_BASE, WindowsCode, windows_map  # noqa: E402
from linker.windows_places import WINDOWS_CRASH_RE, WINDOWS_FRAMES_RE, WINDOWS_PLACE_RE, fuller_stack  # noqa: E402

# port/runtime/fault_report_linux.h writes the crash and callers on one line.
# port/linker/missing_code.s writes a signal line and a separate line for each frame.
LINUX_LINE_RE = re.compile(
    r"^(?P<crash>port runtime: (?:the game crashed: |stack overflow on thread ).*?"
    r"(?:(?:, called from|: at|, at) 0x(?P<at>[0-9a-f]{8})(?: in .*?, called from 0x(?P<library_caller>[0-9a-f]{8}))?.*?)?)"
    r"; callers(?P<callers>(?: 0x[0-9a-f]{8})*).*$"
    r"|^port link: (?:signal|frame) 0x.*$", re.M)
# what the report's maker writes behind a thread's words, or in the place of them all (port/runtime/windows/report.c)
LEFT_OUT_RE = re.compile(r"(?:; stack words:)? \(\d+ that are no place in the program are left out\)$", re.M)
# the crash in words, behind the threads (port/runtime/windows/start_crash.h): it names the library that a place lies in
WINDOWS_WORDS_RE = re.compile(r"^port windows: the program crashed: .*?, exception 0x[0-9a-f]{8} at 0x([0-9a-f]{8})", re.M)
# a game that shows no new picture any more, and one that does again (port/link/standstill.c); between them a line a thread
# (port/runtime/fault_report_linux.h, port/runtime/windows/start_watch.h)
STANDSTILL_RE = re.compile(r"^port link: (no new picture for \d+ s)\b.*$|^port link: (a new picture again, after \d+ s)$", re.M)
STANDSTILL_THREAD_RE = re.compile(
    r"^port (?P<system>runtime|windows): at the standstill (?P<thread>thread \w+)(?P<main> \(the main thread\))? was at "
    r"0x(?P<at>[0-9a-f]{8}).*?(?: \(image base 0x(?P<base>[0-9a-f]{8})\))?(?:, called from 0x(?P<library_caller>[0-9a-f]{8}))?"
    r"; callers(?P<callers>(?: 0x[0-9a-f]{8})*).*$", re.M)
BUILD_RE = re.compile(r"^(?:Source|The game's program): .*$", re.M)
CALLERS, OTHER_CALLERS = 12, 4      # as many as are shown of the thread that crashed, and of another one


class Unusable(Exception):
    """Explains to the user why the report or program cannot be used to name the functions in a crash."""


# A thread's description (said), instruction address (at, possibly None),
# caller addresses on Linux or candidate stack words on Windows (stack),
# the Windows image base (base, None on Linux), and the callers that the
# Windows program found itself (frames): those of the thread that crashed
# or of any thread at a standstill. A possible call into a library can
# come before the callers found along the frame pointers.
Place = collections.namedtuple("Place", "said at stack base frames", defaults=[()])
# One crash, or a standstill with the main thread's place. known: the return addresses that the player's program itself
# found; others: the other threads' Places.
Crash = collections.namedtuple("Crash", "place known others")
# Linux can report the same crash twice. Keep the runtime's callers and the signal handler's frames
# separate until we know which list is longer. A missing address gives at=None. The library caller,
# when known, is a one-element list to put before either chain.
LinuxCrash = collections.namedtuple("LinuxCrash", "said at callers frames library_caller")


def numbers(text):
    return [int(word, 16) for word in (text or "").split()]


def windows_crashes(text):
    """Return one Crash per crash line, with the thread records up to the next crash.
    Keep the crash line's return addresses in known to check the program's identity."""
    text = LEFT_OUT_RE.sub("", text)
    lines, crashes = list(WINDOWS_CRASH_RE.finditer(text)), []
    for line, following in zip(lines, lines[1:] + [None]):
        at, base, known = int(line.group(2), 16), int(line.group(3), 16), numbers(line.group(6))
        listed = text[line.end():following.start() if following else len(text)]
        words = WINDOWS_WORDS_RE.search(listed)
        said = words.group() if words and int(words.group(1), 16) == at else line.group().split("; stack: ")[0]
        frames = WINDOWS_FRAMES_RE.search(listed)
        crash = Place(said, at, known, base, numbers(frames.group(1)) if frames else [])
        others = [Place("thread 0x" + thread.group(1) + (thread.group(2) or ""),
                        int(thread.group(3), 16), numbers(thread.group(7)), base)
                  for thread in WINDOWS_PLACE_RE.finditer(listed) if thread.group(3)]
        # The first thread is the one that crashed. Its stack may give us more callers.
        if others and others[0].at == at:
            crash = crash._replace(stack=fuller_stack(others.pop(0).stack, known))
        crashes.append(Crash(crash, known, others))
    return crashes


def linux_crashes(text):
    """Read crashes from either the runtime or the link's signal handler.
    Merge a signal line with the preceding crash at the same address.
    Keep the longer of the two caller lists, behind the runtime's word on who called the library that a crash is in."""
    crashes = []
    for line in LINUX_LINE_RE.finditer(text):
        fault, frame = FAULT_RE.match(line.group()), FRAME_RE.match(line.group())
        if line.group("crash"):
            at = int(line.group("at"), 16) if line.group("at") else None
            crashes.append(LinuxCrash(line.group("crash"), at, numbers(line.group("callers")), [],
                                      numbers(line.group("library_caller"))))
        elif fault:
            at = int(fault.group(2), 16)
            if not crashes or crashes[-1].at != at:
                crashes.append(LinuxCrash(line.group(), at, [], [], []))
        elif frame and crashes:
            crashes[-1].frames.append(int(frame.group(1), 16))
    result = []
    for crash in crashes:
        chain = crash.library_caller + max(crash.callers, crash.frames, key=len)
        result.append(Crash(Place(crash.said, crash.at, chain, None), chain, []))
    return result


def standstills(text, system):
    """A Crash for each time that the game's pictures stopped, with the threads that SYSTEM's program wrote, up to the next
    such line: the main thread's place, and the others'. system is the word behind "port" in a thread's line: "windows",
    or "runtime" for Linux."""
    found, heads = [], list(STANDSTILL_RE.finditer(text))
    for head, following in zip(heads, heads[1:] + [None]):
        if not head.group(1):
            continue
        said = head.group(1) + (", and then " + following.group(2) if following and following.group(2) else "")
        main, others, known = None, [], []
        for thread in STANDSTILL_THREAD_RE.finditer(text, head.end(), following.start() if following else len(text)):
            if thread.group("system") != system:
                continue
            chain, base = numbers(thread.group("library_caller")) + numbers(thread.group("callers")), thread.group("base")
            known += chain
            place = Place(thread.group("thread"), int(thread.group("at"), 16), [] if base else chain,
                          int(base, 16) if base else None, chain if base else [])
            if thread.group("main"):
                main = place._replace(said=said + ": the main thread")
            else:
                others.append(place)
        if main or others:
            found.append(Crash(main or Place(said, None, [], others[0].base), known, others))
    return found


class Program:
    """The program with its names. code: its functions (port/linker/call_chains.py, windows_objects.py)."""

    def __init__(self, path):
        try:
            kind = path.read_bytes()[:5]
        except OSError as e:
            raise Unusable("%s cannot be read (%s)" % (path, e.strerror))
        self.path, self.windows = path, kind[:2] == b"MZ"
        if self.windows:
            rows, owner = windows_map(path.with_suffix(".map"))
            if not rows:
                raise Unusable("%s has no %s beside it, which has the names" % (path, path.with_suffix(".map").name))
            self.code = WindowsCode(rows, 0, path, owner)
        elif kind == b"\x7fELF\x01":
            names = {name: name.replace("~", "@") for _, name in text_symbols(path)}
            if not names:
                raise Unusable("%s has no names in it: link.py's image-run.elf of the same build has them" % path)
            self.code = ImageCode(path, names)
        else:
            raise Unusable("%s is no 32-bit program" % path)

    def lies_at(self, base):
        """Adjust Windows address lookups to the image base recorded for this crash."""
        if self.windows:
            self.code.delta = base - WINDOWS_BASE

    def is_the_players(self, crashes):
        """Accept the program if at least three quarters of the reported return addresses
        within its functions follow a call instruction. Ignore addresses outside its functions.
        With no addresses to check, accept the program."""
        right = []
        for crash in crashes:
            self.lies_at(crash.place.base)
            right += [self.code.call_before(word) is not None for word in crash.known if self.code.function(word)]
        return sum(right) * 4 >= len(right) * 3

    def words(self, address, before=0):
        """An address as FUNCTION+0x12 (its source); before: 1 for a return address, since the call before it may be the
        function's last."""
        function = self.code.function(address - before)
        if function is None:
            return "0x%08x, outside the program" % address
        source = re.sub(r"\.obj$", "", function[2] or "").replace("__", "/")
        return "%s+0x%x%s" % (bare_name(function[1]), address - function[0], " (%s)" % source if source else "")

    def callers(self, place):
        """[(a caller in words, whether it is sure)], innermost first."""
        if not place.stack and not place.frames:
            return []
        found = self.code.callers_by_frames(place.stack, place.frames, place.at) if self.windows else \
            [(word, True) for word in place.stack if self.code.function(word - 1)]
        return [(self.words(word, 1), sure) for word, sure in found]


def crash_lines(program, crash):
    """Return the crash description, the function when known, and its callers.
    Give each caller a line. Group other threads on one line when their
    displayed function and caller chain match."""
    program.lies_at(crash.place.base)
    lines = [crash.place.said]
    if crash.place.at is not None:
        lines.append("  in " + program.words(crash.place.at))
    lines += ["  %s from %s" % ("called" if sure else "perhaps", caller)
              for caller, sure in program.callers(crash.place)[:CALLERS]]
    alike = {}                      # {where a thread was: every thread that was there}
    for place in crash.others:
        where = " <- ".join([program.words(place.at)] + [
            caller.split(" (")[0] for caller, _ in program.callers(place)[:OTHER_CALLERS]])
        alike.setdefault(where, []).append(place.said)
    return lines + ["%s%s: in %s" % (threads[0], " and %d more" % (len(threads) - 1) if threads[1:] else "", where)
                    for where, threads in alike.items()]


def report_lines(text, program):
    """The answer for a report's text: (its lines, whether there was a crash or a standstill)."""
    windows, linux = windows_crashes(text) + standstills(text, "windows"), linux_crashes(text) + standstills(text, "runtime")
    crashes, theirs = (windows, linux) if program.windows else (linux, windows)
    build = [line.strip() for line in BUILD_RE.findall(text)][:2]
    if not crashes and theirs:
        raise Unusable("the report is of the game on the other system: give that program")
    if not program.is_the_players(crashes):
        raise Unusable("the report is of another program than %s%s" % (program.path, ": " + "; ".join(build) if build else ""))
    if not crashes:
        return build + ["The report has no crash in it, and no game whose pictures stopped."], False
    return build + [line for crash in crashes for line in [""] + crash_lines(program, crash)], True


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("report", type=Path, metavar="REPORT", help="the player's report.txt or log.txt")
    ap.add_argument("program", type=Path, metavar="PROGRAM", help="the same program, with its names")
    args = ap.parse_args(argv)
    try:
        try:
            text = args.report.read_bytes().decode("utf-8", "replace").replace("\r", "")
        except OSError as e:
            raise Unusable("%s cannot be read (%s)" % (args.report, e.strerror))
        # (the tools that read the program run in the repository's root, not in this folder)
        lines, crashed = report_lines(text, Program(args.program.resolve()))
    except Unusable as e:
        print("name_report.py: %s" % e)
        return 2
    print("\n".join(lines))
    return 0 if crashed else 1


if __name__ == "__main__":
    sys.exit(main())
