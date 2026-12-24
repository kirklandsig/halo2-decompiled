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
  code   how many functions have the same instructions once the addresses the linker fills in are left out. Some differ
         (another register, a copy written out on one side), so this fails only below SAME_AT_LEAST: then something, a
         flag or a header, makes the compiler treat the two systems differently everywhere.
  plant  the check itself: a small file with a power of two, compiled for both systems without the flag that keeps
         exp2 out (port/probe.py), must be reported, and with the flag it must not.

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
PLANT = "#include <math.h>\ndouble plant_power_of_two(double x) { return pow(2.0, x); }\n"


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
    """{name: (its code without the addresses, the names it calls)} of an ELF object"""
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
    found = {}
    for name, value, length, kind, section in symbols:
        if kind != 2 or not length or not 0 < section < 0xff00:
            continue
        start = heads[section][4] + value
        mine = [(place - value, how, symbols[which]) for place, how, which in fields[section]
                if value <= place < value + length]
        calls = {s[0] for _, how, s in mine if how in (2, 4) and s[0]}      # R_386_PC32 and R_386_PLT32
        found[name] = without_addresses(data[start:start + length], [m[0] for m in mine]), frozenset(calls)
    return found


def coff_functions(path, lengths):
    """the same of a COFF object, whose functions have no length: lengths gives the Linux object's"""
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
    found = {}
    for name, value, section, kind in symbols.values():
        if section <= 0 or kind != 0x20:
            continue
        _, _, held, begin, relocations, _, number, _, flags = heads[section - 1]
        after = [v for v in starts[section] if v > value]
        length = (min(after) if after else held) - value
        name = plain(name)
        known = lengths.get(name)
        if known and known <= length and not data[begin + value + known:begin + value + length].strip(b"\xcc\x90\0"):
            length = known                                  # the rest is filling up to the next function
        mine = []
        for at in range(relocations, relocations + 10 * number, 10):
            place, which, how = struct.unpack_from("<IIH", data, at)
            if value <= place < value + length:
                mine.append((place - value, how, symbols[which]))
        calls = {plain(s[0]) for _, how, s in mine if how == 20}        # IMAGE_REL_I386_REL32
        found[name] = (without_addresses(data[begin + value:begin + value + length], [m[0] for m in mine]),
                       frozenset(calls))
    return found


def own_names():
    """{the port's name: the C library's} for the calls compat's headers rename"""
    text = "\n".join(p.read_text(errors="replace") for p in sorted((ROOT / "port" / "compat").glob("*.h")))
    names = {"port_" + n: n for n in OWN_NAME.findall(text) if n != "name"}
    names["_time32"] = "time"
    return names


def read_pair(job):
    linux = elf_functions(job[0])
    return linux, coff_functions(job[1], {n: len(f[0]) for n, f in linux.items()})


def other_calls(name, linux, windows, own):
    """what only one program's code of a function asks of the host: (names on Linux, names on Windows)"""
    calls = [{own.get(n, n) for n in side[name][1]} for side in (linux, windows)]
    result = []
    for mine, side, other, theirs in ((0, linux, 1, windows), (1, windows, 0, linux)):
        alone = {n for n in calls[mine] - calls[other] if n not in side and n not in theirs} - WRITTEN_OUT
        inline = {own.get(n, n) for g in calls[other] - calls[mine] if g in theirs for n in theirs[g][1]}
        result.append(sorted(alone - inline))
    return result


def compare(pairs, jobs=1):
    """(functions in both programs, with the same instructions, [(object, function, only on Linux, only on Windows)])"""
    own, linux, windows, where = own_names(), {}, {}, []
    if jobs > 1:
        with concurrent.futures.ProcessPoolExecutor(jobs) as pool:
            read = list(pool.map(read_pair, pairs, chunksize=16))
    else:
        read = [read_pair(p) for p in pairs]
    for (path, _), (a, b) in zip(pairs, read):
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
    return len(where), sum(a[n][0] == b[n][0] for _, n, a, b in where), rows


def show(rows, limit=20):
    for where, name, left, right in rows[:limit]:
        print("  src/%s.cpp: %s: only on Linux: %s; only on Windows: %s"
              % (where, name, ", ".join(left) or "nothing", ", ".join(right) or "nothing"))
    if len(rows) > limit:
        print("  and %d more" % (len(rows) - limit))


def compile_command(target):
    """the probe's own command for a game file of this target, as the player's build has it (-O2)"""
    spec = importlib.util.spec_from_file_location("probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    args = argparse.Namespace(compiler="clang", target=target, std="gnu++11", cc="fastcall", host_headers=False,
                              host_dirs=[], strip_asm=False, compat="port/compat", platform="port/platform",
                              platform_from=None, game_build=None, no_game_build=False, opt="2", tag="two-programs",
                              objects=False)
    return [w for w in probe.command(args, "", ROOT) if w and w != "-fsyntax-only"] + ["-O2"]


def plant():
    """both ways: without the flag the difference is reported, with it there is none"""
    ok = True
    with tempfile.TemporaryDirectory(prefix="two-programs-") as folder:
        source = Path(folder) / "plant.cpp"
        source.write_text(PLANT)
        for flag, wanted in ((False, True), (True, False)):
            objects = []
            for target in ("msvc-elf", "msvc"):
                command = [w for w in compile_command(target) if flag or w != "-fno-builtin-exp2"]
                objects.append(str(Path(folder) / ("%s-%d.o" % (target, flag))))
                q = subprocess.run(command + ["-c", "-o", objects[-1], str(source)], cwd=str(ROOT), capture_output=True,
                                   text=True)
                if q.returncode:
                    print("plant: the small file does not compile for %s: %s" % (target, q.stderr.strip()[:300]))
                    return False
            both, _, rows = compare([objects])
            good = both == 1 and bool(rows) == wanted
            ok = ok and good
            print("plant: a power of two %s the flag: %s%s"
                  % ("with" if flag else "without", "reported" if rows else "nothing reported", "" if good else "  FAIL"))
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tag", default="link", help="the folder under build/port of a link made with --windows (default: link)")
    ap.add_argument("--jobs", type=int, default=8, help="objects read at once (default: 8)")
    ap.add_argument("--plant-only", action="store_true", help="only the check of the check itself; no link needed")
    args = ap.parse_args()
    if not shutil.which("clang++") and not shutil.which("clang"):
        print("two_programs_test: clang is missing", file=sys.stderr)
        return 2
    ok = plant()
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
    total, same, rows = compare([(str(linux[s]), str(windows[s])) for s in pairs], max(1, args.jobs))
    print("files: %d in both programs, %d in one only%s" % (len(pairs), len(alone), "  FAIL" if alone else ""))
    if alone:
        print("  " + ", ".join(alone[:20]))
    print("calls: %d functions held against each other, %d ask for something else%s"
          % (total, len(rows), "  FAIL" if rows else ""))
    show(rows)
    enough = total and same >= SAME_AT_LEAST * total
    print("code: %d of %d functions have the same instructions (%.1f %%; at least %.0f %%)%s"
          % (same, total, 100 * same / max(total, 1), 100 * SAME_AT_LEAST, "" if enough else "  FAIL"))
    return 0 if ok and enough and not rows and not alone else 1


if __name__ == "__main__":
    sys.exit(main())
