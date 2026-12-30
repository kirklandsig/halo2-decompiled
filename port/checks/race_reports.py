"""port/checks/race_reports.py: the reports of races.c as findings, for reports.py.

A report is one line: where the memory is, what a thread did to it and by which calls it had come there, and what another
thread had done before, with nothing in between that puts the two in an order. All places are numbers, and their names are
looked up in the program itself. Each log's first line names that program. A line "kept as" gives a second name of it, which
is still there when a test has built its next program at the same place. A Windows program has its names in the linker's map
beside it.

A finding is a pair of functions, whichever of the two came first in this run, with the variables they met at."""

import bisect
import collections
import functools
import re
import subprocess
from pathlib import Path, PureWindowsPath

PROGRAM_LINE = re.compile(r"^races of (.+)\n", re.M)
KEPT_LINE = re.compile(r"^kept as (.+)$", re.M)
FULL_LINE = re.compile(r"^race: (?!0x)(.+)$", re.M)
# race: ADDRESS KIND HOW thread NUMBER FIRST... at PLACE CALLER... after KIND HOW thread NUMBER FIRST... at PLACE
# (KIND is read or write, HOW is plain or atomic, FIRST are places in the functions that the thread began in)
RACE_LINE = re.compile(r"^race: 0x(\w+) (\w+) (\w+) thread((?: 0x\w+)+) at((?: 0x\w+)+) "
                       r"after (\w+) (\w+) thread((?: 0x\w+)+) at 0x(\w+)$", re.M)
# a line of the map: where a name lies in its part of the program, the name, its address
# (a C name has a "_" in front there, and "@" with the size of its arguments after it where the system calls it)
MAP_NAME = re.compile(r"^ *\w{4}:\w{8} +(?:_([^\s@]+)(?:@\d+)?|(\S+)) +([0-9a-f]{16})\b", re.M)
# the port's functions that a thread begins in before the one it was started for
STARTERS = {"port_link_thread_begin", "port_thread_start", "port_thread_entry", "port_thread_run"}


def names_in_program(program):
    """[(address, size, name)] of a Linux program, by its own table."""
    listed = subprocess.run(["nm", "-n", "-S", "--defined-only", program], capture_output=True, text=True).stdout
    rows = [line.split(None, 3) for line in listed.splitlines()]
    return [(int(row[0], 16), int(row[1], 16), row[3]) for row in rows if len(row) == 4]


def names_in_map(program):
    """[(address, size, name)] of a Windows program, by the linker's map beside it; an empty list without a map. The program's
    path is Wine's: its drive stands for the host's root. A map has no sizes: a name goes on to the next one."""
    path = Path("/", *PureWindowsPath(program).with_suffix(".map").parts[1:])
    text = path.read_text(errors="replace") if path.exists() else ""
    rows = sorted((int(address, 16), c_name or name) for c_name, name, address in MAP_NAME.findall(text))
    ends = [address for address, _ in rows[1:]] + [rows[-1][0] + 1 if rows else 0]
    return [(address, end - address, name) for (address, name), end in zip(rows, ends) if end > address]


class Names:
    """What lies where in a program, by its symbols. plain: the function that takes the compiler's form off a name
    (plain_function of reports.py)."""

    def __init__(self, program, plain):
        self.rows = names_in_map(program) if program.endswith(".exe") else names_in_program(program)
        self.starts = [row[0] for row in self.rows]
        self.plain = plain

    def at(self, address):
        """The name of the function or the variable that an address lies in, and how far in it: None for no name."""
        i = bisect.bisect_right(self.starts, address) - 1
        if i < 0 or address >= self.rows[i][0] + self.rows[i][1]:
            return None, 0
        return self.plain(self.rows[i][2]), address - self.rows[i][0]

    def function(self, place):
        """The function that a call lies in, by the return address after the call."""
        return self.at(int(place, 16) - 1)[0] or "a library"

    def memory(self, address):
        name, offset = self.at(int(address, 16))
        return "memory with no name" if name is None else name + (" +0x%x" % offset if offset else "")

    def thread(self, words):
        """A thread by its number and the first functions that it was in."""
        number, *places = words.split()
        first = [self.function(place) for place in places if int(place, 16)]
        return "the main thread" if not int(number, 16) else \
            "the thread of " + next((name for name in first if name not in STARTERS), "a library")


def add_race(found, names, race):
    """One report, put to the finding of its pair of functions."""
    address, kind, how, thread, places, kind_before, how_before, thread_before, place_before = race
    stack = [names.function(place) for place in places.split()]
    now, before, where = stack[0], names.function(place_before), names.memory(address)
    pair = " and ".join(sorted({now, before}))
    row = found.setdefault(pair, {
        "checker": "threads", "kind": "race", "file": "", "function": pair, "where": where, "count": 0, "details": [],
        "callers": stack[1:4], "acts": collections.Counter(), "types": {}})
    row["count"] += 1
    row["details"].append("%s: %s %s in %s by %s after %s %s in %s by %s" % (
        where, how, kind, now, names.thread(thread), how_before, kind_before, before, names.thread(thread_before)))


def race_findings(text, plain):
    """The races in the text of one or more logs as reports.py has its findings; plain: its plain_function."""
    found, names_of = collections.OrderedDict(), functools.lru_cache(lambda program: Names(program, plain))
    _, *logs = PROGRAM_LINE.split(text)
    for program, log in zip(logs[::2], logs[1::2]):
        kept = KEPT_LINE.search(log)
        for race in RACE_LINE.findall(log):
            add_race(found, names_of(kept[1] if kept else program), race)
    return list(found.values())


def race_limits(text):
    """What races.c had no room for in these logs, each once."""
    return sorted(set(FULL_LINE.findall(text)))
