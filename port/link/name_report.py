#!/usr/bin/env python3
"""port/link/name_report.py: which functions a player's game was in when it crashed.

    python3 port/link/name_report.py REPORT PROGRAM

REPORT is the report.txt that a player sends, or a log.txt, which has a crash as addresses. PROGRAM is the player's program
with its names: for Linux halo2-port from the player's folder, or link.py's image-run.elf that it was made of; for Windows
link.py's windows/image-msvcrt.exe with its .map beside it. The report's part "The build" says which commit it is of, and the
folder's built-from.txt has the command that makes it again.

For each crash it prints the line in which the game told of it, then the function it was in and that one's callers, the
innermost first. Linux's line has the callers. Windows' has every return address that lay on the stack, those of calls that
were over too: the ones whose call leads to the next function are taken, and "perhaps" stands before one that cannot be told
so. After a crash on Windows it says the same of the other threads.

Exit status: 0; 1 when the report has no crash in it; 2 when there is nothing to read, or PROGRAM is another program than the
player's.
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
from linker.windows_places import WINDOWS_CRASH_RE, WINDOWS_PLACE_RE  # noqa: E402

# A crash on Linux: port/runtime/sse_fixup.c's two lines (where the game was, or what called a place with no code; the callers),
# and those of the handler that every link has (port/linker/missing_code.s).
LINUX_LINE_RE = re.compile(
    r"^(?P<crash>port runtime: (?:the game crashed: |stack overflow on thread ).*?"
    r"(?:(?:, called from|: at|, at) 0x(?P<at>[0-9a-f]{8}).*?)?); callers(?P<callers>(?: 0x[0-9a-f]{8})*).*$"
    r"|^port link: (?:signal|frame) 0x.*$", re.M)
# what the report's maker writes behind a thread's words (port/runtime/windows/report.c)
LEFT_OUT_RE = re.compile(r" \(\d+ that are no place in the program are left out\)$", re.M)
BUILD_RE = re.compile(r"^(?:Source|The game's program): .*$", re.M)
CALLERS, OTHER_CALLERS = 12, 4      # as many as are shown of the thread that crashed, and of another one


class Unusable(Exception):
    """why there is nothing to say, a sentence for the one who asked"""


# Where a thread was. said: the report's words for it; at: the address, or None; stack: the addresses that may be its callers',
# innermost first; base: where Windows had put the program, or None for a Linux program, whose callers are all sure.
Place = collections.namedtuple("Place", "said at stack base")
# One crash. known: the return addresses that the player's program itself found; others: the other threads' Places.
Crash = collections.namedtuple("Crash", "place known others")


def numbers(text):
    return [int(word, 16) for word in (text or "").split()]


def windows_crashes(text):
    text = LEFT_OUT_RE.sub("", text)
    lines, crashes = list(WINDOWS_CRASH_RE.finditer(text)), []
    for line, following in zip(lines, lines[1:] + [None]):
        at, base, known = int(line.group(2), 16), int(line.group(3), 16), numbers(line.group(6))
        crash = Place(line.group(0).split("; stack: ")[0], at, known, base)
        listed = text[line.end():following.start() if following else len(text)]
        others = [Place("thread 0x" + thread.group(1) + (thread.group(2) or ""), int(thread.group(3), 16), numbers(thread.group(7)), base)
                  for thread in WINDOWS_PLACE_RE.finditer(listed) if thread.group(3)]
        if others and others[0].at == at:           # the thread that crashed is the first, with more of its stack than the line has
            crash = crash._replace(stack=others.pop(0).stack or known)
        crashes.append(Crash(crash, known, others))
    return crashes


def linux_crashes(text):
    """Behind the runtime's line for a crash comes the link's own report, whose callers go further out. Older programs wrote that
    one alone when the crash was in the program itself."""
    crashes = []
    for line in LINUX_LINE_RE.finditer(text):
        fault, frame = FAULT_RE.match(line.group()), FRAME_RE.match(line.group())
        if line.group("crash"):
            crashes.append([line.group("crash"), numbers(line.group("at"))[:1], numbers(line.group("callers")), []])
        elif fault and not (crashes and crashes[-1][1] == numbers(fault.group(2))):
            crashes.append([line.group(), numbers(fault.group(2)), [], []])
        elif frame and crashes:
            crashes[-1][3] += numbers(frame.group(1))
    chains = [max(callers, frames, key=len) for _, _, callers, frames in crashes]
    return [Crash(Place(said, at[0] if at else None, chain, None), chain, []) for (said, at, _, _), chain in zip(crashes, chains)]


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
            self.code = ImageCode(path, {name: name.replace("~", "@") for _, name in text_symbols(path)})
        else:
            raise Unusable("%s is no 32-bit program" % path)

    def lies_at(self, base):
        """The addresses to come are of a game in which Windows had put the program there."""
        if self.windows:
            self.code.delta = base - WINDOWS_BASE

    def is_the_players(self, crashes):
        """Whether the return addresses of the player's program are some in this one. (One in four may not be: a number on a stack
        can look like an address. Those in the system's libraries say nothing.)"""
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
        found = self.code.callers_among(place.stack, place.at) if self.windows else \
            [(word, True) for word in place.stack if self.code.function(word - 1)]
        return [(self.words(word, 1), sure) for word, sure in found]


def crash_lines(program, crash):
    """The function it was in and its callers, a line each, and then a line for each other thread."""
    program.lies_at(crash.place.base)
    lines = [crash.place.said]
    if crash.place.at is not None:
        lines.append("  in " + program.words(crash.place.at))
    lines += ["  %s from %s" % ("called" if sure else "perhaps", caller) for caller, sure in program.callers(crash.place)[:CALLERS]]
    for place in crash.others:
        lines.append("%s: in %s" % (place.said, " <- ".join(
            [program.words(place.at)] + [caller.split(" (")[0] for caller, _ in program.callers(place)[:OTHER_CALLERS]])))
    return lines


def report_lines(text, program):
    """The answer for a report's text: (its lines, whether there was a crash)."""
    ours, theirs = (windows_crashes, linux_crashes) if program.windows else (linux_crashes, windows_crashes)
    crashes, build = ours(text), [line.strip() for line in BUILD_RE.findall(text)][:2]
    if not crashes and theirs(text):
        raise Unusable("the report is of the game on the other system: give that program")
    if not program.is_the_players(crashes):
        raise Unusable("the report is of another program than %s%s" % (program.path, ": " + "; ".join(build) if build else ""))
    if not crashes:
        return build + ["The report has no crash in it."], False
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
        lines, crashed = report_lines(text, Program(args.program))
    except Unusable as e:
        print("name_report.py: %s" % e)
        return 2
    print("\n".join(lines))
    return 0 if crashed else 1


if __name__ == "__main__":
    sys.exit(main())
