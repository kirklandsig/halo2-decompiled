#!/usr/bin/env python3
"""port/link/two_programs_test.py: whether the Linux program and the Windows program ask the same functions.

The same compiler can translate the same source line into different library calls on Linux and Windows.
For example, it can turn pow(2.0, x) into exp2(x) on just one system. Different rounding can make the two
players' games drift apart over a network.

Compare the Linux and Windows objects from a --windows build, one game function at a time.
Start with compare for the checks across files. read_pair compares one pair of objects.
main runs the examples first and decides whether the build passes.

  calls  Compare the external functions each game function calls. Allow for the port's library names,
         operations the compiler can write out directly (WRITTEN_OUT), and calls moved into a function
         by inlining. Report other differences with the source file and function name.

  order  Compare call order in unoptimised builds. The compiler can evaluate arguments in a different
         order when it recognises a library function. For example, copy(a(), b(), size) can call a first
         on one system and b first on the other.

  code   Count functions with identical instructions after clearing addresses. A local call resolved by
         the Linux compiler also counts as a match if Windows names the same target at the same offset.
         Register choices and inlining can change the bytes. The required fraction is SAME_AT_LEAST.

  plant  Check the test on small examples. It must catch different library calls and a change in argument
         order, accept pow(2.0, x) with the probe's flags at -O2, and distinguish padding from code.

    python3 port/link/two_programs_test.py                  # the objects of build/port/link
    python3 port/link/two_programs_test.py --tag TAG        # of another link made with --windows
    python3 port/link/two_programs_test.py --plant-only     # no link needed

It runs nothing of the game and needs no game data and no Wine. Exit status 0 when every check passed, 1 when one
failed, 2 when the objects or the compiler are missing.
"""
import argparse
import collections
import concurrent.futures
import importlib.util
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

ROOT = Path(__file__).resolve().parents[2]
SAME_AT_LEAST = 0.98
# compat's headers give these calls a name of the port's own, on Linux alone or on both systems: see
# port/compat/docs/c_library.md, "The host's C library"
OWN_NAME = re.compile(r"PORT_(?:WIDE|MICROSOFT|RUNTIME)\((\w+)\)")
WRITTEN_OUT = {"memcpy", "memmove", "memset", "memcmp", "strlen", "strcmp", "strcpy", "wcslen"}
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


def text_at(data, at):
    return data[at:data.index(b"\0", at)].decode("latin1")


def plain(name):
    """a COFF name as ELF has it: without the underscore the format puts before a C name"""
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
    data = Path(path).read_bytes()
    table, = struct.unpack_from("<I", data, 32)
    size, count = struct.unpack_from("<HH", data, 46)
    heads = [struct.unpack_from("<10I", data, table + size * i) for i in range(count)]
    symtab = next(h for h in heads if h[1] == 2)
    names = heads[symtab[6]][4]
    symbols = []
    for at in range(symtab[4], symtab[4] + symtab[5], 16):
        name, value, length, info, _, section = struct.unpack_from("<IIIBBH", data, at)
        symbols.append((text_at(data, names + name) if name else "", value, length, info & 15, section))
    fields = collections.defaultdict(list)
    for head in heads:
        if head[1] == 9:                                    # SHT_REL
            for at in range(head[4], head[4] + head[5], 8):
                place, info = struct.unpack_from("<II", data, at)
                fields[head[7]].append((place, info & 255, info >> 8))
    begins = collections.defaultdict(set)
    for name, value, _, kind, section in symbols:
        if kind == 2 and name:
            begins[section, value].add(name)
    found, filled, left_open = {}, {}, {}
    for name, value, length, kind, section in symbols:
        if kind != 2 or not length or not 0 < section < 0xff00:
            continue
        start = heads[section][4] + value
        mine = [(place - value, how, symbols[which]) for place, how, which in fields[section]
                if value <= place < value + length]
        calls = {s[0] for _, how, s in mine if how in (2, 4) and s[0]}      # R_386_PC32 and R_386_PLT32
        code = data[start:start + length]
        open_ = {m[0] for m in mine}
        # a call of a function that only this file has may be written as a distance into its section
        left_open[name] = {place: {s[0]} if s[0] else begins[s[4], s[1] + 4 + struct.unpack_from("<i", code, place)[0]]
                           for place, how, s in mine if how in (2, 4)}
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
    data = Path(path).read_bytes()
    _, sections, _, symtab, count, optional, _ = struct.unpack_from("<HHIIIHH", data, 0)
    strings = symtab + 18 * count
    heads = [struct.unpack_from("<IIIIIIHHI", data, 20 + optional + 40 * i + 8) for i in range(sections)]
    symbols, i = {}, 0
    while i < count:
        at = symtab + 18 * i
        raw = data[at:at + 8]
        name = text_at(data, strings + struct.unpack_from("<I", raw, 4)[0]) if raw[:4] == bytes(4) \
            else raw.rstrip(b"\0").decode("latin1")
        value, section, kind, _, more = struct.unpack_from("<IhHBB", data, at + 8)
        symbols[i] = (name, value, section, kind)
        i += 1 + more
    starts = collections.defaultdict(set)
    for name, value, section, kind in symbols.values():
        if section > 0:
            starts[section].add(value)
    found, named = {}, {}
    for name, value, section, kind in symbols.values():
        if section <= 0 or kind != 0x20:
            continue
        _, _, held, begin, relocations, _, number, _, flags = heads[section - 1]
        after = [v for v in starts[section] if v > value]
        length = (min(after) if after else held) - value
        name = plain(name)
        known = lengths.get(name)
        if known and known <= length and FILLING.fullmatch(data, begin + value + known, begin + value + length):
            length = known
        mine = []
        for at in range(relocations, relocations + 10 * number, 10):
            place, which, how = struct.unpack_from("<IIH", data, at)
            if value <= place < value + length:
                mine.append((place - value, how, symbols[which]))
        named[name] = {place: plain(s[0]) for place, how, s in mine if how == 20}       # IMAGE_REL_I386_REL32
        found[name] = (without_addresses(data[begin + value:begin + value + length], [m[0] for m in mine]),
                       frozenset(named[name].values()))
    return found, named


def own_names():
    """{the port's name: the C library's} for the calls compat's headers rename"""
    text = "\n".join(p.read_text(errors="replace") for p in sorted((ROOT / "port" / "compat").glob("*.h")))
    names = {"port_" + n: n for n in OWN_NAME.findall(text) if n != "name"}
    names["_time32"] = "time"
    return names


def first_turned(linux, windows, own):
    """Return the first mismatched pair of call targets, or None if the sequences agree.
    Each Linux call has a set of possible names. Each Windows call has one name.
    Translate the port's names with own and skip calls in WRITTEN_OUT."""
    ours = [{own.get(n, n) for n in names} for names in linux]
    ours = [names for names in ours if not names & WRITTEN_OUT]
    theirs = [n for n in (own.get(n, n) for n in windows) if n not in WRITTEN_OUT]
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
        ours = {**left_open[name], **{at: to for at, to in filled[name].items() if to & set(theirs)}}
        first = first_turned([to for _, to in sorted(ours.items())], theirs, job[2])
        if first:
            turned[name] = first
    for name, (code, calls) in linux.items():
        same = [(at, to) for at, to in named.get(name, {}).items() if to in filled[name].get(at, ())]
        if same:
            linux[name] = without_addresses(code, [at for at, _ in same]), calls | {to for _, to in same}
    return linux, windows, turned


def other_calls(name, linux, windows, own):
    """what only one program's code of a function asks of the host: (names on Linux, names on Windows)"""
    calls = [{own.get(n, n) for n in side[name][1]} for side in (linux, windows)]
    result = []
    for mine, side, other, theirs in ((0, linux, 1, windows), (1, windows, 0, linux)):
        alone = {n for n in calls[mine] - calls[other] if n not in side and n not in theirs} - WRITTEN_OUT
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
    for where, name, left, right in rows[:limit]:
        print("  src/%s.cpp: %s: %s" % (where, name, words % tuple(
            side if isinstance(side, str) else ", ".join(side) or "nothing" for side in (left, right))))
    if len(rows) > limit:
        print("  and %d more" % (len(rows) - limit))


def optimised(command):
    return any(re.match(r"-O[1-9sz]", word) for word in command)


OPTIMISED = "the build is optimised"
NO_COMMAND = "the link's results.json is missing or damaged, so make the link again  FAIL"


def order_left_out(folder):
    """Why the order of the calls is not compared for the link in this folder: OPTIMISED, NO_COMMAND, or None where it is."""
    try:
        return OPTIMISED if optimised(json.loads((folder / "results.json").read_text())["command"]) else None
    except (OSError, ValueError, KeyError):
        return NO_COMMAND


def compile_command(target, level="-O2"):
    """the probe's own command for a game file of this target, with the requested optimization level (default: -O2)"""
    spec = importlib.util.spec_from_file_location("probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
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
    """whether what differs is reported, and what does not is not"""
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
    wanted = {'{"command": ["clang++", "-O0"]}': None, '{"command": ["clang++", "-O2"]}': OPTIMISED,
              "{": NO_COMMAND, None: NO_COMMAND}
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
    print("plant: the filling behind a function: %s" % ("read wrongly: %s  FAIL" % ", ".join(wrong) if wrong else "told from code"))
    return not wrong


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tag", default="link", help="the folder under build/port of a link made with --windows (default: link)")
    ap.add_argument("--jobs", type=int, default=8, help="objects read at once (default: 8)")
    ap.add_argument("--plant-only", action="store_true", help="only the check of the check itself; no link needed")
    args = ap.parse_args()
    if not shutil.which("clang++") and not shutil.which("clang"):
        print("two_programs_test: clang is missing", file=sys.stderr)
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
