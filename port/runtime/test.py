#!/usr/bin/env python3
"""port/runtime/test.py: builds the port's runtime (the system services
under port/runtime/), builds one test program per family the way the
game's objects are built (clang for the Microsoft ABI in ELF objects, the
platform layer's <xtl.h>), links each with the runtime, runs it, and counts
the calls whose checks all pass.

Run from the worktree root, with Python 3 and clang (no Wine):

    python3 port/runtime/test.py                 # every family
    python3 port/runtime/test.py --family files  # one family

It also runs two screens: every name the runtime exports is one the game's
source uses, and each export's symbol is the one a game object compiled
with the platform headers references (name, calling convention, argument
bytes). Output goes to build/port/runtime/ (objects, programs, logs,
summary.txt); each test runs with HALO2_PORT_ROOT set to a fresh folder
there, so no test touches the user's own data.
"""

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
RUNTIME = ROOT / "port" / "runtime"
OUT = ROOT / "build" / "port" / "runtime"

# the test program of each family, in the order of work
FAMILIES = [
    ("clock and threads", "clock_threads_test.cpp"),
    ("files", "files_test.cpp"),
    ("times", "times_test.cpp"),
    ("memory", "memory_test.cpp"),
    ("console", "console_test.cpp"),
    ("input", "input_test.cpp"),
    ("the game's file layer", "game_files_test.cpp"),
]

# game sources a test links with (compiled as the game's objects are); such
# a test needs the compiler layer's C headers
GAME_SOURCES = {
    "game_files_test.cpp": ["src/files.cpp", "src/unknown_136770.cpp"],
}

# the platform names the port's first link lacks, ranked by how many
# objects reference each (lane 7's list), with the three the game declares
# itself
RANKED = [
    "GetTickCount", "XGetLanguage", "SwitchToThread", "GetLastError",
    "XPhysicalProtect", "ReadFile", "SetFilePointer", "SetLastError",
    "CloseHandle", "CompareFileTime", "CreateFileA", "GetSystemTimeAsFileTime",
    "VirtualAlloc", "VirtualFree", "SetEndOfFile", "WriteFile",
    "XCreateSaveGame", "CreateDirectoryA", "DeleteFileA", "GetCurrentThreadId",
    "GetFileSize", "XCalculateSignatureBegin",
    "QueryPerformanceCounter", "QueryPerformanceFrequency", "OutputDebugStringA",
]

# the runtime: host code for the host's own 32-bit ABI. -mstackrealign:
# the game's code keeps the stack 4-byte aligned, as Microsoft's ABI does,
# and the host's code may assume 16 bytes, so each runtime function
# realigns it on entry. 64-bit file offsets and times: the game's files
# and saves can pass 2 GB (unknown_1a08d0.cpp seeks with a high word), and
# a 32-bit time ends in 2038.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g",
              "-mstackrealign", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-Wall", "-Wextra", "-Wno-unused-parameter",
              "-Iport/platform"]

# a game object: the port's clang command (port/probe.py's msvc-elf target
# with its defaults, object code at -O1)
GAME_CXX = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10",
            "-msse", "-msse2", "-std=gnu++11", "-fms-extensions", "-fms-compatibility",
            "-fasm-blocks", "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
            "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
            "-Xclang", "-fdefault-calling-conv=fastcall", "-O1"]

LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


COMPAT = "port/compat"


def game_includes():
    """The probe's include list. The compiler layer's msvc.h is included
    only when it is the layer's own (it has a clang part); the seed copy maps
    the calling conventions away for GCC, which would drop the game's
    standard calls. When the layer has no string.h yet (the seed copy), an
    empty stand-in under build/ takes its place, as build/port/shim does for
    headers no lane has written: <xtl.h> includes it, and the tests use
    nothing from it. --compat names another copy of the layer."""
    flags = []
    msvc_h = ROOT / COMPAT / "msvc.h"
    if msvc_h.exists() and "__clang__" in msvc_h.read_text(errors="replace"):
        flags += ["-include", COMPAT + "/msvc.h"]
    flags += ["-I" + COMPAT, "-Iport/platform", "-Iinclude", "-Ibuild/port/shim"]
    if not (ROOT / COMPAT / "string.h").exists():
        stand_in = OUT / "stand-in"
        stand_in.mkdir(parents=True, exist_ok=True)
        (stand_in / "string.h").write_text("/* empty stand-in: port/compat has no string.h yet */\n")
        flags += ["-I" + str(stand_in.relative_to(ROOT))]
    return flags


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, defined):
    p = subprocess.run([nm_tool(), obj], capture_output=True, text=True)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if defined and len(parts) == 3 and parts[1] in "TDBR":
            out.append(parts[2])
        elif not defined and len(parts) == 2 and parts[0] == "U":
            out.append(parts[1])
    return out


def build_runtime(log):
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    objs = []
    ok = True
    for src in sorted(RUNTIME.glob("*.c")):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            print("runtime: %s: %s" % (src.name, "failed" if p.returncode else "warnings"))
            print(p.stderr.strip()[-3000:])
            ok = ok and p.returncode == 0 and not p.stderr.strip()
        objs.append(str(obj))
    return ok, objs


def game_source_words():
    words = set()
    for base in ("src", "include"):
        for path in (ROOT / base).rglob("*"):
            if path.suffix in (".c", ".cpp", ".h", ".hpp", ".inl") and path.is_file():
                words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", path.read_text(errors="replace")))
    return words


def screen_exports(objs, log):
    """every name the runtime exports is one the game's source uses, and
    each export's symbol is the one a game object built with the platform
    headers references"""
    exports = {}
    for obj in objs:
        for s in symbols(obj, True):
            m = re.match(r"^_([A-Za-z0-9_]+)@(\d+)$", s)
            if m:
                exports[m.group(1)] = s
    words = game_source_words()
    unused = sorted(n for n in exports if n not in words)
    # a game object that takes the address of every exported call through
    # the game's declarations
    refs = OUT / "symbol_check.cpp"
    lines = ['#include <xtl.h>',
             '/* the game declares these itself (unknown_2da0d0.cpp, debug_writer_2d7c00.cpp) */',
             'extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);',
             'extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);',
             'extern "C" void __stdcall OutputDebugStringA(char const *text);',
             '/* unknown_249fa3.cpp */',
             'extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);',
             'void *symbol_check_table[] = {']
    lines += ['\t(void *)&%s,' % n for n in sorted(exports)]
    lines += ['};', '']
    refs.write_text("\n".join(lines))
    obj = OUT / "symbol_check.o"
    p = run(GAME_CXX + game_includes() + ["-c", str(refs), "-o", str(obj)], log)
    mismatched = []
    if p.returncode != 0:
        print("symbol check: the reference file did not compile")
        print(p.stderr.strip()[-3000:])
        mismatched = sorted(exports)
    else:
        referenced = set(symbols(str(obj), False))
        mismatched = sorted(n for n, s in exports.items() if s not in referenced)
    return exports, unused, mismatched


def run_family(name, test, objs, log):
    src = RUNTIME / test
    if not src.exists():
        return None
    stem = src.stem
    obj = OUT / (stem + ".o")
    exe = OUT / stem
    game_objs = []
    if test in GAME_SOURCES:
        if not (ROOT / COMPAT / "string.h").exists():
            return {"skipped": "needs the compiler layer's C headers (--compat)"}
        for game_src in GAME_SOURCES[test]:
            game_obj = OUT / ("game_" + pathlib.Path(game_src).stem + ".o")
            p = run(GAME_CXX + game_includes() + ["-c", game_src, "-o", str(game_obj)], log)
            if p.returncode != 0:
                print("%s: %s did not compile" % (name, game_src))
                print(p.stderr.strip()[-3000:])
                return {"built": False, "calls": {}}
            game_objs.append(str(game_obj))
    p = run(GAME_CXX + game_includes() + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode != 0:
        print("%s: the test did not compile" % name)
        print(p.stderr.strip()[-3000:])
        return {"built": False, "calls": {}}
    p = run(LINK + [str(obj)] + game_objs + objs + ["-lpthread", "-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % name)
        print(p.stderr.strip()[-3000:])
        return {"built": False, "calls": {}}
    data = OUT / "root" / stem
    if data.exists():
        shutil.rmtree(data)
    data.mkdir(parents=True)
    env = dict(os.environ, HALO2_PORT_ROOT=str(data), LC_ALL="C")
    try:
        p = run([str(exe)], log, env=env, timeout=600)
        output, status = p.stdout, p.returncode
    except subprocess.TimeoutExpired as e:
        output, status = (e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or ""), "timeout"
    calls = {}
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    (OUT / (stem + ".out")).write_text(output)
    return {"built": True, "calls": calls, "status": status, "done": "\ndone " in "\n" + output}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--family", help="run only this family's test (its name or file)")
    ap.add_argument("--compat", default="port/compat",
                    help="the compiler layer's folder, relative to the root (default port/compat)")
    args = ap.parse_args()
    global COMPAT
    COMPAT = args.compat.rstrip("/")
    OUT.mkdir(parents=True, exist_ok=True)
    log = []
    ok, objs = build_runtime(log)
    if not ok:
        (OUT / "test.log").write_text("\n".join(log))
        print("runtime: build failed (build/port/runtime/test.log)")
        return 1
    exports, unused, mismatched = screen_exports(objs, log)
    report = []
    report.append("runtime exports: %d calls" % len(exports))
    report.append("  not used by the game's source: %s" % (", ".join(unused) or "none"))
    report.append("  symbol not what a game object references: %s" % (", ".join(mismatched) or "none"))
    passing = set()
    failing = set()
    status = 0 if not unused and not mismatched else 1
    for name, test in FAMILIES:
        if args.family and args.family not in (name, test, test.replace("_test.cpp", "")):
            continue
        result = run_family(name, test, objs, log)
        if result is None:
            report.append("%s: no test yet" % name)
            continue
        if "skipped" in result:
            report.append("%s: skipped, %s" % (name, result["skipped"]))
            continue
        good = sorted(c for c, checks in result["calls"].items() if all(s == "PASS" for s, _ in checks))
        bad = sorted(c for c, checks in result["calls"].items() if any(s == "FAIL" for s, _ in checks))
        passing.update(good)
        failing.update(bad)
        state = "built" if result["built"] else "did not build"
        if result["built"] and (result["status"] != 0 and not bad or not result["done"]):
            state = "stopped early (exit %s)" % result["status"]
            status = 1
        if bad or not result["built"]:
            status = 1
        report.append("%s (%s): %d calls pass: %s" % (name, state, len(good), ", ".join(good)))
        for c in bad:
            for s, what in result["calls"][c]:
                if s == "FAIL":
                    report.append("  FAIL %s: %s" % (c, what))
    passing -= failing
    untested = sorted(n for n in exports if n not in passing and n not in failing)
    ranked_done = [n for n in RANKED if n in passing and n in exports]
    report.append("ranked list: %d of %d implemented and passing; left: %s" % (
        len(ranked_done), len(RANKED), ", ".join(n for n in RANKED if n not in ranked_done) or "none"))
    report.append("all calls: %d exported, %d passing their tests, untested: %s" % (
        len(exports), len([n for n in exports if n in passing]), ", ".join(untested) or "none"))
    (OUT / "summary.txt").write_text("\n".join(report) + "\n")
    (OUT / "test.log").write_text("\n".join(log))
    print("\n".join(report))
    return status


if __name__ == "__main__":
    sys.exit(main())
