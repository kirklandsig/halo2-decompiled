#!/usr/bin/env python3
"""port/compat/type_reports.py: what a game built with the type checks has reported.

    HALO2_PORT_TYPE_CHECKS=1 python3 port/link.py --compiler clang --tag TAG ...      # builds such a game
    python3 port/compat/type_reports.py build/port/TAG/image-run.elf LOG [LOG ...]    # LOG: a run's standard error

The runtime (runtime/checks.h) reports failed assumptions and selected compiler checks as the game runs.
For calls through a pointer of another type, report_calls looks up function names from the logged
addresses and groups differences in calling convention, parameter count and widths.
If no difference is found, the types may still differ in more than their names. The check counts void
as zero bytes and other types missing from WIDTHS in narrow_parameters.py as four bytes.
It skips the result comparison when the pointer's return type is void.
--list shows each logged call site and pointer type with the distinct function names,
with or without a difference.
Several logs have to be of one program. It needs nm and llvm-undname."""

import argparse
import bisect
import collections
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import narrow_parameters  # noqa: E402

# The lines the runtime writes. The report leaves out float conversions: look for them in the log itself.
# FLOAT is for msvc_runtime_test.py.
ASSUME = re.compile(r"port runtime: __assume\(0\) reached at (\S+):(\d+) \((\w+)\): ([^\n]*)")
BOOL = re.compile(r"port runtime: bool read at (\S+):(\d+) holds 0x([0-9a-f]{2}): true on the console(, false)?")
FLOAT = re.compile(r"port runtime: float to integer at (\S+):(\d+) of (\S+) to (\d+) bits: 0x([0-9a-f]+) in the console's "
                   r"x87 code, 0x([0-9a-f]+) here")
CALL = re.compile(r"port runtime: call at (\S+):(\d+) of 0x([0-9a-f]{8}) through '?([^\r\n]*?)'?\r?$", re.M)
# (the second is a host library's own report, without an address)
STACK = re.compile(r"port runtime: a write past the variables of the function at 0x([0-9a-f]{8}): its stack frame held "
                   r"0x([0-9a-f]{8}) in place of 0x([0-9a-f]{8})|\*\*\* stack smashing detected \*\*\*")

CONVENTION = re.compile(r"__attribute__\(\((\w+)\)\)\s*$")


def tool(*names):
    path = next(filter(None, map(shutil.which, names)), None)
    return path or sys.exit("type_reports.py: needs %s" % names[0])


class Functions:
    """the functions of a program, by their addresses"""

    def __init__(self, image):
        self.names = {}
        for line in subprocess.run([tool("llvm-nm", "llvm-nm-18", "nm"), image], capture_output=True, text=True,
                                   check=True).stdout.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in "tTwW":
                # port/link.py can write the "@" of a Microsoft name as "~"
                name = parts[2].replace("~", "@") if parts[2].startswith("?") else parts[2]
                self.names.setdefault(int(parts[0], 16), name)
        self.starts, self.plain = sorted(self.names), {}

    def read_names(self, addresses):
        """asks for the plain form of these functions' names, all at once: a start of the tool for each takes long"""
        names = sorted({name for name in map(self.names.get, addresses) if name and name.startswith("?")})
        said = subprocess.run([tool("llvm-undname", "llvm-undname-18")], input="\n".join(names) + "\n",
                              capture_output=True, text=True).stdout
        self.plain.update(block.split("\n")[:2] for block in said.split("\n\n") if "\n" in block.strip("\n"))

    def name(self, address):
        name = self.names.get(address, "0x%08x" % address)
        return self.plain.get(name, name)

    def around(self, address):
        """the nearest named function start at or below the address, or None"""
        i = bisect.bisect_right(self.starts, address)
        return self.starts[i - 1] if i else None


def declared_type(text):
    """(the convention, the result, [the parameters]) of a function as llvm-undname prints it, such as
    "short __stdcall name(long, struct s *)", or None. A nonstatic member function's object is its first parameter."""
    m = re.match(r"^((?:public|protected|private): )?(static |virtual )?(.*?)\s*__(\w+) ([^(]*?)\((.*)\)(?:const)?\s*$",
                 text.strip())
    if not m:
        return None
    member, kind, result, convention, _, parameters = m.groups()
    of_object = ["the object"] if member and kind != "static " else []
    return convention, result.strip(), of_object + narrow_parameters.split_parameters(parameters)


def call_differences(function, pointer_text):
    """Compare the function's declared type with the pointer type used for the call.
    Return a list of differences in calling convention, parameter count or widths.
    An empty list means the checks find no difference. None means either type cannot be read."""
    own, pointer = declared_type(function), narrow_parameters.function_type(pointer_text)
    if not own or not pointer:
        return None
    convention, result, parameters = own
    through = CONVENTION.search(pointer_text)
    through = through.group(1) if through else "cdecl"
    differences = []
    # with no parameter at all every convention makes the same call
    if through != convention and (parameters or pointer[1]):
        differences.append("%s called as %s" % (convention, through))
    widths = narrow_parameters.width_differences((result, parameters), pointer)
    if widths is None:
        differences.append("%d parameters called with %d" % (len(parameters), len(pointer[1])))
    return differences + (widths or [])


def report_calls(log, functions, every):
    """Yield a summary of the distinct calls. A call is its place, the function's address and the pointer's type.
    Yield one row for each combination of differences at a place.
    If every is set, also yield each place with each pointer type used there."""
    calls = sorted({(m.group(1), int(m.group(2)), int(m.group(3), 16), m.group(4)) for m in CALL.finditer(log)})
    functions.read_names(address for _, _, address, _ in calls)
    rows = collections.defaultdict(list)
    by_site_and_type = collections.defaultdict(set)
    no_detected_difference = unreadable_types = 0
    for where, line, address, through in calls:
        function = functions.name(address)
        if every:
            by_site_and_type[where, line, through].add(function)
        differences = call_differences(function, through)
        if differences is None:
            unreadable_types += 1
        elif differences:
            rows[where, line, "; ".join(differences)].append(function)
        else:
            no_detected_difference += 1
    yield ("calls through a pointer of another type: %d that differ in place, function address or pointer type; in %d the check "
           "finds no difference, in %d it cannot read a type, %d differ in what is handed over (%d rows):"
           % (len(calls), no_detected_difference, unreadable_types, sum(map(len, rows.values())), len(rows)))
    for (where, line, what), called in sorted(rows.items()):
        yield "  %s:%d %s: %s%s" % (where, line, what, called[0], " and %d more" % (len(called) - 1) if called[1:] else "")
    if every:
        yield "every place of such a call with each pointer type used there: %d" % len(by_site_and_type)
        for (where, line, through), called in sorted(by_site_and_type.items()):
            yield "  %s:%d through %s: %s" % (where, line, through, "; ".join(sorted(called)))


def report_bools(log):
    """Count distinct reports. One location can produce several values or test results."""
    reads = sorted({(m.group(1), int(m.group(2)), m.group(3), bool(m.group(4))) for m in BOOL.finditer(log)})
    yield "bools read that hold neither 0 nor 1: %d that differ in place, value or result" % len(reads)
    for where, line, value, false_here in reads:
        yield "  %s:%d holds 0x%s: %s" % (where, line, value,
                                          "true on the console, false where clang tests the lowest bit alone" if false_here else
                                          "true in both")


def report_assumes(log):
    places = sorted({(m.group(1), int(m.group(2)), m.group(3)) for m in ASSUME.finditer(log)})
    yield "__assume(0) reached: %d places" % len(places)
    for place in places:
        yield "  %s:%d in %s" % place


def report_stack(log, functions):
    writes = [m.group(1) and int(m.group(1), 16) for m in STACK.finditer(log)]
    yield "writes past a function's variables (the stack check, which ends the program): %d" % len(writes)
    functions.read_names(functions.around(address) for address in writes if address)
    for address in writes:
        start = functions.around(address) if address else None
        if address is None:
            yield "  the host library's report, without an address"
        elif start is None:
            yield "  at 0x%08x, outside the program's named code" % address
        else:
            yield "  in %s (+0x%x)" % (functions.name(start), address - start)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("image", help="the program the logs are from, a Linux one")
    ap.add_argument("logs", nargs="+", metavar="LOG", help="a run's standard error")
    ap.add_argument("--list", action="store_true", help="every place of a call through a pointer of another type")
    args = ap.parse_args()
    log = "\n".join(Path(name).read_text(errors="replace") for name in args.logs).replace("\r", "")
    functions = Functions(args.image)
    for part in (report_calls(log, functions, args.list), report_bools(log), report_assumes(log), report_stack(log, functions)):
        print("\n".join(part))


if __name__ == "__main__":
    main()
