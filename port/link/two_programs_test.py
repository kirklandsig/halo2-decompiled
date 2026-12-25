#!/usr/bin/env python3
"""port/link/two_programs_test.py: whether the Linux program and the Windows program ask the same functions.

Both programs are made from one source by one compiler, in two object formats. The compiler still knows which system it
writes for, and may call one function of the C library for Linux and another for Windows for the same source line: clang
writes pow(2.0, x) as a call of exp2 only where it takes the system to have one. Two functions can round differently,
and then a game over a network between a Linux PC and a Windows PC drifts apart. No run shows where; the objects do.

This test reads the objects of a link made with --windows and holds them against each other, one game function at a
time:

  calls  the functions outside the game's code that a game function calls must be the same in both programs. Three kinds
         of difference are by design: a call the port answers itself on Linux and leaves to Windows's C library there
         (compat's headers name them), a short copy or length that the compiler writes out on one side (WRITTEN_OUT), and
         a call that stands in the function on one side and in a game function it calls on the other, put inline in one
         program only. Any other difference fails the test, with the source file, the function and the names.
  order  the calls of a game function must be made in the same order. The compiler works out the arguments of a call from
         the last to the first, as the console's does, but those of a C library function it knows itself from the first to
         the last; and which functions it knows depends on the system (compat's headers give some another name on Linux).
         So copy(a(), b(), size) may call b first in one program and a first in the other. Only an unoptimised build has
         its calls in the order they are made, so only there is this looked at.
  code   how many functions have the same instructions once the addresses the linker fills in are left out. (The compiler
         fills in some itself: a call of a function beside it in the Linux object. Such a call is the same when it leads
         to the function the Windows object names there.) Some functions differ
         (another register, a copy written out on one side), so this fails only below SAME_AT_LEAST: then something, a
         flag or a header, makes the compiler treat the two systems differently everywhere.
  plant  the check itself: a small file that asks each system for another function must be reported, and one with a power
         of two must not, since the game's command keeps clang from writing it as exp2 for Linux alone (port/probe.py); a
         copy with two calls among its arguments must be reported for their order; and what lies between two functions must
         be told from code.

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
# compat's headers give these calls a name of the port's own, on Linux alone or on both systems: port/README.md, "The host's
# C library"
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
    """({name: (its code without the addresses, the names it calls)}, {name: {a place in the code: the names of the function
    that the call there leads to}} for the calls the compiler has filled in itself, the same for those it has left open) of
    an ELF object"""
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
    """the first of these for a COFF object, whose functions have no length (lengths gives the Linux object's), and {name: {a
    place in the code: the name of the function the call there is of}}"""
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
    """(the function Linux calls, the one Windows calls) where the calls of one function first differ, or None: linux, [the
    names of the function called], windows, [its name]; without what is written out on one side"""
    ours = [{own.get(n, n) for n in names} for names in linux]
    ours = [names for names in ours if not names & WRITTEN_OUT]
    theirs = [n for n in (own.get(n, n) for n in windows) if n not in WRITTEN_OUT]
    for names, name in itertools.zip_longest(ours, theirs):
        if not names or name not in names:
            return min(names or {"nothing"}), name or "nothing"
    return None


def read_pair(job):
    """(the functions of a file's two objects, {function: first_turned's answer}); a call that only the Linux object has
    filled in counts as open there too when it leads to the function the Windows object names in that place"""
    linux, filled, left_open = elf_functions(job[0])
    windows, named = coff_functions(job[1], {n: len(f[0]) for n, f in linux.items()})
    turned = {}
    for name in set(linux) & set(named) if job[2] is not None else ():
        theirs = [to for _, to in sorted(named[name].items())]
        # what looks like a call the compiler filled in may be a number: it counts when Windows calls that function here too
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
    """(functions in both programs, with the same instructions, [(object, function, only on Linux, only on Windows)], [(object,
    function, what Linux calls, what Windows calls in its place)]); the last only with in_order, for unoptimised objects"""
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


def compile_command(target, level="-O2"):
    """the probe's own command for a game file of this target, as the player's build has it (-O2), or as the plain one has"""
    spec = importlib.util.spec_from_file_location("probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    return [w for w in probe.command(probe.settings(target=target), "", ROOT) if w and w != "-fsyntax-only" and not (w.startswith("-O") and level != "-O2")] + [level]


def planted(text, level="-O2", in_order=False):
    """compare's answer for a small file, compiled for both systems as the game is"""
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


def plant_filling():
    """the room behind a function, as three compilers fill it, and code there"""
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
    ok = all([plant(), plant_filling()])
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
    try:
        plain = not optimised(json.loads((folder / "results.json").read_text())["command"])
    except (OSError, ValueError, KeyError):
        plain = False
    total, same, rows, turned = compare([(str(linux[s]), str(windows[s])) for s in pairs], max(1, args.jobs), plain)
    print("files: %d in both programs, %d in one only%s" % (len(pairs), len(alone), "  FAIL" if alone else ""))
    if alone:
        print("  " + ", ".join(alone[:20]))
    print("calls: %d functions held against each other, %d ask for something else%s"
          % (total, len(rows), "  FAIL" if rows else ""))
    show(rows)
    print("order: %s" % ("not looked at: the build is optimised" if not plain else "%d functions make their calls in another "
                         "order%s" % (len(turned), "  FAIL" if turned else "")))
    show(turned, "Linux calls %s where Windows calls %s")
    enough = total and same >= SAME_AT_LEAST * total
    print("code: %d of %d functions have the same instructions (%.1f %%; at least %.0f %%)%s"
          % (same, total, 100 * same / max(total, 1), 100 * SAME_AT_LEAST, "" if enough else "  FAIL"))
    return 0 if ok and enough and not rows and not turned and not alone else 1


if __name__ == "__main__":
    sys.exit(main())
