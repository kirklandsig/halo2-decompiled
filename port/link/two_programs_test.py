#!/usr/bin/env python3
"""port/link/two_programs_test.py: whether the Linux program and the Windows program ask the same functions.

The same compiler can translate the same source line into different library calls on Linux and Windows.
For example, it can turn pow(2.0, x) into exp2(x) on just one system. Different rounding can make the two
players' games drift apart over a network.

Compare the Linux and Windows objects of a link made with port/link.py --windows, one game function at a time.
Start with compare for the checks across files. read_pair compares one pair of objects.
main runs the examples first and decides whether the build passes. port/linker/windows_link.py calls compare too,
and the exit status of link.py depends on its answer.

  calls  Compare the external functions each game function calls. Allow for the port's library names,
         operations the compiler can write out directly (WRITTEN_OUT), race detector calls and calls
         moved into a function by inlining. Report other differences with the source file and function name.

  order  Compare call order in unoptimized builds. The compiler can evaluate arguments in a different
         order when it recognizes a library function. For example, copy(a(), b(), size) can call a first
         on one system and b first on the other.

  code   Count functions with identical instructions after clearing addresses. A local call resolved by
         the Linux compiler also counts as a match if Windows names the same target at the same offset.
         Register choices and inlining can change the bytes. This test requires a fraction of SAME_AT_LEAST.
         link.py applies that threshold only to a full game build with functions to compare.

  plant  Check the test on small examples. It must catch different library calls and a change in argument
         order, accept pow(2.0, x) with the probe's flags at -O2, and distinguish padding from code.

    python3 port/link/two_programs_test.py                  # the objects of build/port/link
    python3 port/link/two_programs_test.py --tag TAG        # of another link made with --windows
    python3 port/link/two_programs_test.py --plant-only     # no link needed

It runs nothing of the game and needs no game data and no Wine. Exit status is 0 if every check passes.
It is 2 if the compiler is missing or the build has no matching pair of objects.
It is 1 if a check fails, including when some objects have partners and others do not.
"""
import argparse
import collections
import concurrent.futures
import itertools
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path += [str(ROOT / "port"), str(ROOT / "tools")]
import source_tree  # noqa: E402
from linker.commands import load_probe  # noqa: E402
import whole  # noqa: E402

SAME_AT_LEAST = 0.98
ELF_RESERVED_SECTION = 0xff00      # first section index reserved for special meanings
IMAGE_REL_I386_REL32 = 20          # distance from the end of a four-byte field
# compat's headers give these calls a name of the port's own, on Linux alone or on both systems: see
# port/compat/docs/c_library.md, "The host's C library"
OWN_NAME = re.compile(r"PORT_(?:WIDE|MICROSOFT|RUNTIME)\((\w+)\)")
WRITTEN_OUT = {"memcpy", "memmove", "memset", "memcmp", "strlen", "strcmp", "strcpy", "wcslen"}
RACE_DETECTOR = "__tsan_"       # how the calls begin that the compiler adds for port/checks' race detector
# what a compiler fills the room between two functions with: single bytes, or no-operations of up to 15 bytes
FILLING = re.compile(rb"(?:[\xcc\0]|[\x66\x2e]*(?:\x90|\x0f\x1f(?:\0|\x40.|\x44..|\x80.{4}|\x84.{5})))*", re.S)
PLANT_OTHERS = """#include <math.h>
#ifdef __ELF__
double plant(double x) { return floor(x); }
#else
double plant(double x) { return ceil(x); }
#endif
"""
PLANT_POWER = "#include <math.h>\ndouble plant(double x) { return pow(2.0, x); }\n"
PLANT_ORDER = """#include <string.h>
void *plant_to(void *); void *plant_from(void *);
void plant_copy(void *a, size_t size) { memcpy(plant_to(a), plant_from(a), size); }
void plant_copy_in_steps(void *a, size_t size) { void *from = plant_from(a); memcpy(plant_to(a), from, size); }
"""


def plain(name):
    """Return the Windows symbol name in the form used for comparison with Linux.
    Remove the import prefix __imp_ first. Then remove one leading underscore unless
    the name ends in @ followed by a decimal byte count."""
    if name.startswith("__imp_"):
        name = name[6:]
    if name.startswith("_") and not ("@" in name and name.rsplit("@", 1)[1].isdigit()):
        return name[1:]
    return name


def without_addresses(code, places):
    code = bytearray(code)
    for at in places:
        code[at:at + 4] = bytes(4)
    return bytes(code)


def elf_functions(path):
    """Reads each function's code and call targets from a Linux object.
    found maps names to (code with relocation fields cleared, names in PC-relative relocations). filled and
    left_open map each function's offsets to possible targets of calls and jumps resolved in the object or
    left to the linker."""
    elf = whole.Elf(Path(path).read_bytes(), encoding="latin1")
    fields = collections.defaultdict(list)
    for table in elf.sections:
        if table.kind == whole.ELF_REFERENCES:
            fields[table.of].extend(elf.references(table))
    begins = collections.defaultdict(set)
    for name, symbol in elf.named_symbols():
        if symbol.type == whole.STT_FUNC and name:
            begins[symbol.section, symbol.value].add(name)
    found, filled, left_open = {}, {}, {}
    for name, symbol in elf.named_symbols():
        section, value, length = symbol.section, symbol.value, symbol.size
        if symbol.type != whole.STT_FUNC or not length or not 0 < section < ELF_RESERVED_SECTION:
            continue
        start = elf.sections[section].start + value
        code = elf.data[start:start + length]
        calls, open_, left_open[name] = set(), set(), {}
        for at, index, kind, added in fields[section]:
            if not value <= at < value + length:
                continue
            place = at - value
            open_.add(place)
            if kind not in whole.ELF_DISTANCES:
                continue
            target = elf.names[index]
            if target:
                calls.add(target)
                left_open[name][place] = {target}
            else:
                # A local call can name a section. Its addend is four less than the target's offset.
                local = elf.symbols[index]
                left_open[name][place] = begins[local.section, local.value + 4 + added]
        filled[name] = {}
        for place in range(1, length - 3):
            if code[place - 1] in (0xe8, 0xe9) and place not in open_:      # call and jmp, by a distance
                there = begins.get((section, value + place + 4 + struct.unpack_from("<i", code, place)[0]))
                if there:
                    filled[name][place] = there
        found[name] = without_addresses(code, open_), frozenset(calls)
    return found, filled, left_open


def coff_functions(path, lengths):
    """Reads each function's code and call targets from a Windows object.
    Returns a found map in the same form as elf_functions and a map of relative relocation targets by
    function name and offset. Uses the Linux function lengths to trim recognized padding between symbols."""
    coff = whole.Coff(Path(path).read_bytes(), encoding="latin1")
    starts = collections.defaultdict(set)
    for symbol in coff.symbols.values():
        if symbol.section > 0:
            starts[symbol.section].add(symbol.value)
    found, named = {}, {}
    for symbol in coff.symbols.values():
        if symbol.section <= 0 or symbol.type != whole.COFF_FUNCTION:
            continue
        section = coff.sections[symbol.section]
        value = symbol.value
        after = (v for v in starts[symbol.section] if v > value)
        length = min(after, default=section.length) - value
        name = plain(symbol.name)
        known = lengths.get(name)
        start = section.start + value
        if known and known <= length and FILLING.fullmatch(coff.data, start + known, start + length):
            length = known
        places, named[name] = [], {}
        for at, index, kind in coff.references(section):
            if value <= at < value + length:
                places.append(at - value)
                if kind == IMAGE_REL_I386_REL32:
                    named[name][at - value] = plain(coff.symbols[index].name)
        found[name] = without_addresses(coff.data[start:start + length], places), frozenset(named[name].values())
    return found, named


def may_differ(name):
    """Whether one system's program may make this call where the other's does not: it says nothing of the game's results."""
    return name in WRITTEN_OUT or name.startswith(RACE_DETECTOR)


def own_names():
    """{the port's name: the C library's} for the calls compat's headers rename.
    OWN_NAME also matches the definitions of the macros themselves, whose parameter is called name. They are left out.
    Windows objects ask for time as _time32 (port/compat/time.h)."""
    text = "\n".join(p.read_text(errors="replace") for p in sorted((ROOT / "port" / "compat").glob("*.h")))
    names = {"port_" + n: n for n in OWN_NAME.findall(text) if n != "name"}
    names["_time32"] = "time"
    return names


def first_turned(linux, windows, own):
    """Return the first mismatched pair of call targets, or None if the sequences agree.
    Each Linux call has a set of possible names. Each Windows call has one name.
    Translate the port's names with own and skip calls that may_differ allows."""
    ours = [{own.get(n, n) for n in names} for names in linux]
    ours = [names for names in ours if not any(may_differ(n) for n in names)]
    theirs = [n for n in (own.get(n, n) for n in windows) if not may_differ(n)]
    for names, name in itertools.zip_longest(ours, theirs):
        if not names or name not in names:
            return min(names or {"nothing"}), name or "nothing"
    return None


def read_pair(job):
    """Read (Linux path, Windows path, name translations) and return both function maps and order differences.
    None in place of the translations skips the order check. For the byte comparison, clear a resolved
    Linux call's address only if Windows names the same target at the same offset."""
    linux, filled, left_open = elf_functions(job[0])
    windows, named = coff_functions(job[1], {n: len(f[0]) for n, f in linux.items()})
    turned = {}
    for name in set(linux) & set(named) if job[2] is not None else ():
        theirs = [to for _, to in sorted(named[name].items())]
        # A number can look like a resolved call. For the order check, require its target anywhere in this
        # Windows function. Requiring the same offset here would hide changes in order.
        targets = set(theirs)
        ours = {**left_open[name], **{at: to for at, to in filled[name].items() if to & targets}}
        first = first_turned([to for _, to in sorted(ours.items())], theirs, job[2])
        if first:
            turned[name] = first
    for name, (code, calls) in linux.items():
        same = [(at, to) for at, to in named.get(name, {}).items() if to in filled[name].get(at, ())]
        if same:
            linux[name] = without_addresses(code, [at for at, _ in same]), calls | {to for _, to in same}
    return linux, windows, turned


def other_calls(name, linux, windows, own):
    """Return two sorted lists of external calls unique to this function on Linux and on Windows.
    Skip calls that may_differ allows. Also skip a call if the other program makes it inside a function
    that only the other program calls here. The compiler may have inlined that function."""
    calls = [{own.get(n, n) for n in side[name][1]} for side in (linux, windows)]
    result = []
    for mine, side, other, theirs in ((0, linux, 1, windows), (1, windows, 0, linux)):
        alone = {n for n in calls[mine] - calls[other] if n not in side and n not in theirs and not may_differ(n)}
        inline = {own.get(n, n) for g in calls[other] - calls[mine] if g in theirs for n in theirs[g][1]}
        result.append(sorted(alone - inline))
    return result


def compare(pairs, jobs=1, in_order=False):
    """Compares the instructions and calls of functions common to paired Linux and Windows objects.
    Returns the counts of common functions and those with identical code after clearing addresses, then two lists
    by object and function: external calls unique to each side and, when in_order is true, the first call order
    mismatch."""
    own, linux, windows, where = own_names(), {}, {}, []
    pairs = [tuple(p[:2]) + (own if in_order else None,) for p in pairs]
    if jobs > 1:
        with concurrent.futures.ProcessPoolExecutor(jobs) as pool:
            read = list(pool.map(read_pair, pairs, chunksize=16))
    else:
        read = [read_pair(p) for p in pairs]
    turned = []
    for (path, _, _), (a, b, other) in zip(pairs, read):
        turned += [(Path(path).stem, n) + other[n] for n in sorted(other)]
        where += [(Path(path).stem, n, a, b) for n in a if n in b]
        for n, f in a.items():
            linux.setdefault(n, f)
        for n, f in b.items():
            windows.setdefault(n, f)
    rows = []
    for stem, name, a, b in where:
        left, right = other_calls(name, collections.ChainMap(a, linux), collections.ChainMap(b, windows), own)
        if left or right:
            rows.append((stem, name, left, right))
    return len(where), sum(a[n][0] == b[n][0] for _, n, a, b in where), rows, turned


def show(rows, words="only on Linux: %s; only on Windows: %s", limit=20):
    game_files = source_tree.by_name()
    for where, name, left, right in rows[:limit]:
        print("  %s: %s: %s" % (game_files.get(where + ".cpp", where), name, words % tuple(
            side if isinstance(side, str) else ", ".join(side) or "nothing" for side in (left, right))))
    if len(rows) > limit:
        print("  and %d more" % (len(rows) - limit))


def optimized(command):
    return any(re.match(r"-O[1-9sz]", word) for word in command)


OPTIMIZED = "the build is optimized"
NO_COMMAND = "the link's results.json is missing or damaged, so make the link again  FAIL"


def order_left_out(folder):
    """Why the order of the calls is not compared for the link in this folder: OPTIMIZED, NO_COMMAND, or None where it is."""
    try:
        command = json.loads((folder / "results.json").read_text())["command"]
    except (OSError, ValueError, KeyError, TypeError):
        return NO_COMMAND
    if not isinstance(command, list) or not command or not all(isinstance(word, str) for word in command):
        return NO_COMMAND
    return OPTIMIZED if optimized(command) else None


def compile_command(target, level="-O2"):
    """the probe's own command for a game file of this target, with the requested optimization level (default: -O2)"""
    probe = load_probe()
    return [w for w in probe.command(probe.settings(target=target), "", ROOT)
            if w and w != "-fsyntax-only" and not (w.startswith("-O") and level != "-O2")] + [level]


def planted(text, level="-O2", in_order=False):
    """compare's answer for a small file compiled for both systems with compile_command. Exits if compilation fails."""
    with tempfile.TemporaryDirectory(prefix="two-programs-") as folder:
        source, objects = Path(folder) / "plant.cpp", []
        source.write_text(text)
        for target in ("msvc-elf", "msvc"):
            objects.append(str(Path(folder) / (target + ".o")))
            q = subprocess.run(compile_command(target, level) + ["-c", "-o", objects[-1], str(source)], cwd=str(ROOT),
                               capture_output=True, text=True)
            if q.returncode:
                sys.exit("plant: the small file does not compile for %s: %s" % (target, q.stderr.strip()[:300]))
        return compare([objects], in_order=in_order)


def plant():
    """Return True if the comparison catches the different math calls and the change in argument order.
    It must accept the power of two and the copy whose arguments are evaluated in separate statements."""
    ok = True
    for what, text, wanted in (("another function for each system", PLANT_OTHERS, True), ("a power of two", PLANT_POWER, False)):
        both, _, rows, _ = planted(text)
        good = both == 1 and bool(rows) == wanted
        ok = ok and good
        print("plant: %s: %s%s" % (what, "reported" if rows else "nothing reported", "" if good else "  FAIL"))
    turned = [name.split("@")[0] for _, name, _, _ in planted(PLANT_ORDER, "-O0", True)[3]]
    good = turned == ["?plant_copy"]
    print("plant: a copy with two calls among its arguments: %s%s" % (
        "their order reported, and not that of the same calls one after the other" if good else turned, "" if good else "  FAIL"))
    return ok and good


def plant_results():
    """Return True if order_left_out gives the expected answer for every sample link.
    Check call order for a plain build and skip it for an optimized build.
    A missing or damaged results.json must give NO_COMMAND, which fails the test."""
    wanted = {'{"command": ["clang++", "-O0"]}': None, '{"command": ["clang++", "-O2"]}': OPTIMIZED,
              '{"command": "-O2"}': NO_COMMAND, '{"command": []}': NO_COMMAND, '{"command": ["clang++", 2]}': NO_COMMAND,
              "[]": NO_COMMAND, "{": NO_COMMAND, None: NO_COMMAND}
    wrong = []
    for text, want in wanted.items():
        with tempfile.TemporaryDirectory() as folder:
            if text is not None:
                (Path(folder) / "results.json").write_text(text)
            if order_left_out(Path(folder)) != want:
                wrong.append(str(text))
    print("plant: whether the order is compared: %s" % ("wrong for %s  FAIL" % ", ".join(wrong) if wrong else
                                                       "as the link's results.json says, and it has to be there"))
    return not wrong


def plant_filling():
    """Return True if FILLING accepts all three compilers' padding samples and rejects every code sample."""
    filled = ["cc" * 7, "90" * 15, "00" * 3, "6666662e0f1f840000000000" + "0f1f4000" + "90", "0f1f00" + "0f1f440000" + "0f1f8000000000"]
    code = ["c3", "90c3", "0f1f4000" + "31c0", "0f1f84", "558bec5dc3"]
    wrong = [text for text in filled + code if bool(FILLING.fullmatch(bytes.fromhex(text))) != (text in filled)]
    print("plant: padding after a function: %s" % ("read wrongly: %s  FAIL" % ", ".join(wrong) if wrong else "told from code"))
    return not wrong


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tag", default="link", help="the folder under build/port of a link made with --windows (default: link)")
    ap.add_argument("--jobs", type=int, default=8, help="objects read at once (default: 8)")
    ap.add_argument("--plant-only", action="store_true", help="only the check of the check itself; no link needed")
    args = ap.parse_args()
    if not shutil.which("clang++"):
        print("two_programs_test: clang++ is missing", file=sys.stderr)
        return 2
    ok = all([plant(), plant_filling(), plant_results()])
    if args.plant_only:
        return 0 if ok else 1
    folder = ROOT / "build" / "port" / args.tag
    linux = {p.stem: p for p in (folder / "obj").glob("*.o")}
    windows = {p.stem: p for p in (folder / "windows" / "obj").glob("*.obj")}
    pairs = sorted(set(linux) & set(windows))
    if not pairs:
        print("two_programs_test: no objects of both programs under %s; make them with\n  python3 port/link.py --tag %s "
              "--windows" % (os.path.relpath(folder, ROOT), args.tag), file=sys.stderr)
        return 2
    alone = sorted(set(linux) ^ set(windows))
    left_out = order_left_out(folder)
    total, same, rows, turned = compare([(str(linux[s]), str(windows[s])) for s in pairs],
                                        max(1, args.jobs), left_out is None)
    print("files: %d in both programs, %d in one only%s" % (len(pairs), len(alone), "  FAIL" if alone else ""))
    if alone:
        print("  " + ", ".join(alone[:20]))
    print("calls: %d functions held against each other, %d ask for something else%s"
          % (total, len(rows), "  FAIL" if rows else ""))
    show(rows)
    print("order: %s" % ("not looked at: " + left_out if left_out else
                         "%d functions make their calls in another "
                         "order%s" % (len(turned), "  FAIL" if turned else "")))
    show(turned, "Linux calls %s where Windows calls %s")
    enough = total and same >= SAME_AT_LEAST * total
    print("code: %d of %d functions have the same instructions (%.1f %%; at least %.0f %%)%s"
          % (same, total, 100 * same / max(total, 1), 100 * SAME_AT_LEAST, "" if enough else "  FAIL"))
    return 0 if ok and enough and not rows and not turned and not alone and left_out != NO_COMMAND else 1


if __name__ == "__main__":
    sys.exit(main())
