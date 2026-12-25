#!/usr/bin/env python3
"""port/compat/reciprocal_test.py: builds and runs reciprocal_test.c, the test
of the table that stands in for the processor's approximate reciprocal root
(port/compat/reciprocal.h, HALO2_PORT_RECIPROCAL=table).

    python3 port/compat/reciprocal_test.py [all] [--windows]

With "all" every one of the 2^32 arguments is held against the processor's
instruction (a quarter of a minute); without it every 256th. Then the setting
itself: a small program linked with the compiler layer's runtime
(msvc_runtime.c) says whether the runtime turned the table on, with the
setting, without it and with another word in it. Then the runtime's five
routines that stand in the game's assembly blocks where the instruction stood
(reciprocal_block_test.c): each is called from a state of the whole processor
and must change the result alone, to the instruction's word without the table
and to the table's word with it. Needs clang with a 32-bit host C library.

With --windows the same three programs are built as Windows programs, each
once for each Windows C library the port links with, and run under Wine: the
routines are then the ones a Windows object holds. Needs what the probe's
Windows link needs (lld-link and the LLVM tools, a Wine installation for the
libraries' export lists and an up-to-date prefix); where a part is missing the
exit status is 2. The exit status is 0 when every check passes."""

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description="the table for the processor's approximate reciprocals")
    parser.add_argument("all", nargs="?", choices=["all"], help="hold all of the 2^32 arguments against the instruction")
    parser.add_argument("--windows", action="store_true", help="as Windows programs, under Wine")
    args = parser.parse_args()
    more = ["all"] if args.all else []
    if args.windows:
        return windows(more)
    with tempfile.TemporaryDirectory() as folder:
        program = str(Path(folder) / "reciprocal_test")
        build = ["clang", "--target=i686-linux-gnu", "-O2", "-msse2", "-mfpmath=sse", "-I", str(ROOT / "port/compat"),
                 "-o", program, str(ROOT / "port/compat/reciprocal_test.c"), "-lm"]
        made = subprocess.run(build, capture_output=True, text=True)
        if made.returncode:
            print(made.stdout + made.stderr)
            print("FAIL: the test program was not built")
            return 1
        ran = subprocess.run([program] + more, capture_output=True, text=True)
        print(ran.stdout, end="")
        return 1 if ran.returncode or setting(folder) or blocks(folder) else 0


SETTING = "HALO2_PORT_RECIPROCAL"
ASKS = "extern int port_reciprocal_by_table;\nint main(void) { return port_reciprocal_by_table ? 7 : 3; }\n"


def setting(folder):
    """the runtime reads the setting before main: 0 when it does, as said"""
    source, runtime, program = (str(Path(folder) / name) for name in ("asks.c", "runtime.o", "asks"))
    Path(source).write_text(ASKS)
    host = ["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-mstackrealign"]
    for build in (host + ["-std=c99", "-O1", "-c", str(ROOT / "port/compat/msvc_runtime.c"), "-o", runtime],
                  host + ["-no-pie", source, runtime, "-o", program, "-lm"]):
        made = subprocess.run(build, capture_output=True, text=True)
        if made.returncode:
            print(made.stdout + made.stderr)
            print("FAIL: the program that asks the runtime was not built")
            return 1
    return setting_read([program])


def setting_read(command):
    """runs the program that asks the runtime, with the setting and without: 0 when every answer is right"""
    clean = {name: value for name, value in os.environ.items() if name != SETTING}
    wrong = 0
    for value, expected in ((None, 3), ("table", 7), ("1", 3), ("", 3)):
        env = dict(clean) if value is None else dict(clean, **{SETTING: value})
        wrong += subprocess.run(command, env=env).returncode != expected
    print("%s: the runtime turns the table on with %s=table only" % ("FAIL" if wrong else "ok", SETTING))
    return wrong


def blocks(folder):
    """the routines the game's assembly blocks call, with the runtime setting() built: 0 when every check passes"""
    runtime, program = (str(Path(folder) / name) for name in ("runtime.o", "blocks"))
    build = ["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-O1", "-no-pie", "-I", str(ROOT / "port/compat"),
             str(ROOT / "port/compat/reciprocal_block_test.c"), runtime, "-o", program, "-lm"]
    made = subprocess.run(build, capture_output=True, text=True)
    if made.returncode:
        print(made.stdout + made.stderr)
        print("FAIL: the test of the assembly blocks' routines was not built")
        return 1
    clean = {name: value for name, value in os.environ.items() if name != SETTING}
    ran = subprocess.run([program], env=clean, capture_output=True, text=True)
    print(ran.stdout, end="")
    if ran.returncode:
        print("FAIL: the assembly blocks' routines (exit status %d)" % ran.returncode)
    return ran.returncode


def run(command):
    return subprocess.run([str(word) for word in command], cwd=ROOT, capture_output=True, text=True, errors="replace")


def made(what, command):
    """whether a part of the Windows programs was built; what went wrong is printed"""
    done = run(command)
    if done.returncode:
        print(done.stdout + done.stderr)
        print("FAIL: %s was not built" % what)
    return not done.returncode


# the three Windows programs: the optimiser's level and the source (None: ASKS); the first alone needs no runtime
PROGRAMS = {"table": ("-O2", "reciprocal_test.c"), "asks": ("-O1", None), "blocks": ("-O1", "reciprocal_block_test.c")}


def windows_objects(probe, folder):
    """{part: its object} of the programs and of the runtime, or None"""
    compat = str(ROOT / "port/compat")
    cc = ["clang", "--target=i686-pc-windows-msvc", "-w"] + probe.HOST_FP_FLAGS + ["-I", compat]
    host = [word for d in probe.host_include_dirs() for word in ("-idirafter", d)]
    (folder / "asks.c").write_text(ASKS)
    objects = {part: folder / (part + ".obj") for part in ["runtime", *PROGRAMS]}
    if not made("the runtime", probe.windows_runtime_command(probe.settings(compat=compat), objects["runtime"])):
        return None
    for part, (optimise, source) in PROGRAMS.items():
        source = Path(compat, source) if source else folder / "asks.c"
        if not made("the program %s" % part, cc + [optimise, "-c", source, "-o", objects[part]] + host):
            return None
    return objects


def windows_checks(wine, programs, more):
    """runs the three programs of one C library: how many of them fail"""
    failed, clean = 0, {name: value for name, value in os.environ.items() if name != SETTING}
    for part, arguments in (("table", more), ("blocks", [])):
        ran = subprocess.run([wine, str(programs[part])] + arguments, env=clean, capture_output=True, text=True,
                             errors="replace", stdin=subprocess.DEVNULL)
        text = ran.stdout.replace("\r", "")
        print(text, end="")
        if ran.returncode or "ok: " not in text:
            print("FAIL: the program %s (exit status %d)" % (part, ran.returncode))
            failed += 1
    return failed + (setting_read([wine, str(programs["asks"])]) != 0)


def windows(more):
    """the three programs as Windows programs, with each C library: 0 when every check of every one passes"""
    sys.path.insert(0, str(ROOT / "port"))
    import probe

    tools, dll_dir = probe.windows_tools(), probe.windows_dll_dir(None)
    wine, why_not = probe.wine_ready()
    if not tools or not dll_dir or not wine:
        print("not run: %s" % (why_not or "lld-link, the LLVM tools or the folder of 32-bit Windows DLLs is missing"))
        return 2
    os.environ["WINEDEBUG"] = "-all"
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        os.environ.pop(name, None)
    with tempfile.TemporaryDirectory() as name:
        folder, failed = Path(name), 0
        objects = windows_objects(probe, folder)
        if not objects:
            return 1
        start, bad = probe.windows_start_objects(folder, run)
        if not start:
            print("FAIL: the start-up's %s was not built" % bad)
            return 1
        libraries = probe.windows_import_libraries(tools, dll_dir, folder, run)
        system = probe.windows_decorated_libraries(tools, dll_dir, folder, run, list(start.values()))[0]
        for library in probe.WINDOWS_C_LIBRARIES:
            if library not in libraries:
                print("not run: no %s.dll in %s" % (library, dll_dir))
                return 2
            programs = {part: folder / ("%s-%s.exe" % (part, library)) for part in PROGRAMS}
            for part, program in programs.items():
                parts = [objects[part]] + ([] if part == "table" else [objects["runtime"]])
                if not made("the program %s with %s" % (part, library), [tools["lld"]] + probe.WINDOWS_LINK_FLAGS +
                            ["/ENTRY:" + probe.WINDOWS_ENTRY, "/OUT:%s" % program] + parts +
                            [start["start"], start[library], libraries[library][0]] + system):
                    return 1
            print("with %s.dll:" % library)
            failed += windows_checks(wine, programs, more)
        return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
