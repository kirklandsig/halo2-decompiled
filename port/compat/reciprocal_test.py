#!/usr/bin/env python3
"""port/compat/reciprocal_test.py: builds and runs reciprocal_test.c, the test
of the tables that stand in for the processor's approximate reciprocal and
reciprocal square root (port/compat/reciprocal.h, HALO2_PORT_RECIPROCAL=table).

    python3 port/compat/reciprocal_test.py [all] [--windows]

On Intel processors the test compares every 256th input with the instructions.
With "all" it compares all 2^32 inputs in about a quarter of a minute.

reciprocal_block_test.c checks the five routines that replace instructions in
the game's assembly blocks. Each must give the instruction's result with the
table off and the table's result with it on. The rest of the processor state
must match an empty call, except for the x87 pointers. A mark below the stack
shows whether the routine uses the table even when the two results agree.

A small program linked with the runtime (msvc_runtime.c) checks whether the
runtime turns the table on. It tries the setting with "table", with another
value, empty and absent. The Linux build needs clang and a 32-bit host C library.

With --windows the same three programs are built as Windows programs, each
once for each Windows C library the port links with, and run under Wine: the
routines are then the ones a Windows object holds. Needs what port/probe.py
needs for its Windows link (lld-link and the LLVM tools, a Wine installation for the
libraries' export lists and an up-to-date prefix); where a part is missing the
exit status is 2. The exit status is 0 when every check passes."""

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPAT = ROOT / "port" / "compat"
SETTING = "HALO2_PORT_RECIPROCAL"
TABLE_ON, TABLE_OFF = 7, 3
ASKS = """extern int port_reciprocal_by_table;
int main(void) { return port_reciprocal_by_table ? %d : %d; }
""" % (TABLE_ON, TABLE_OFF)
# the three programs: the optimiser's level and the source (None: ASKS); the first alone needs no runtime
PROGRAMS = {"table": ("-O2", "reciprocal_test.c"), "asks": ("-O1", None), "blocks": ("-O1", "reciprocal_block_test.c")}


def run(command):
    return subprocess.run([str(word) for word in command], cwd=ROOT, capture_output=True, text=True, errors="replace")


def made(what, command):
    """Run a build command and return True if it succeeds. If it fails, print its output and a message.
    what names the part in that message."""
    done = run(command)
    if done.returncode:
        print(done.stdout + done.stderr)
        print("FAIL: %s was not built" % what)
    return not done.returncode


def built(folder, compiler, headers, runtime):
    """Compile the runtime and the three programs. Return {part: its object}, or None if one does not compile.
    runtime is a function that takes the path of the runtime's object and returns the command to make it."""
    (folder / "asks.c").write_text(ASKS)
    objects = {part: folder / (part + ".obj") for part in ["runtime", *PROGRAMS]}
    if not made("the runtime", runtime(objects["runtime"])):
        return None
    for part, (optimise, source) in PROGRAMS.items():
        source = COMPAT / source if source else folder / "asks.c"
        if not made("the program %s" % part, compiler + [optimise, "-I", COMPAT, "-c", source, "-o", objects[part]] + headers):
            return None
    return objects


def parts_of(part, objects):
    return [objects[part]] + ([] if part == "table" else [objects["runtime"]])


def without_setting():
    """Copy the environment without the caller's choice of reciprocal table."""
    env = os.environ.copy()
    env.pop(SETTING, None)
    return env


def setting_read(command):
    """Run the program that asks the runtime, with several values of the setting and without it.
    Return True if every answer is right."""
    clean = without_setting()
    wrong = 0
    for value, expected in ((None, TABLE_OFF), ("table", TABLE_ON), ("1", TABLE_OFF), ("", TABLE_OFF)):
        env = clean if value is None else {**clean, SETTING: value}
        wrong += subprocess.run(command, env=env).returncode != expected
    print("%s: the runtime turns the table on with %s=table only" % ("FAIL" if wrong else "ok", SETTING))
    return not wrong


def checks(command_prefix, programs, table_arguments):
    """Return True if all three programs pass. Prefix each command with Wine on Windows."""
    good, clean = True, without_setting()
    for part, arguments in (("table", table_arguments), ("blocks", [])):
        command = command_prefix + [str(programs[part])] + arguments
        ran = subprocess.run(command, env=clean, capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL)
        text = ran.stdout.replace("\r", "")
        print(text, end="")
        if ran.returncode or "ok: " not in text:
            print("FAIL: the program %s (exit status %d)" % (part, ran.returncode))
            good = False
    return setting_read(command_prefix + [str(programs["asks"])]) and good


def linux(folder, table_arguments):
    """Build and run the three Linux programs.
    Return 0 if all checks pass or 1 if a build or check fails."""
    compiler = ["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-mstackrealign"]
    objects = built(folder, compiler, [], lambda made_object: compiler + [
        "-std=c99", "-O1", "-c", COMPAT / "msvc_runtime.c", "-o", made_object])
    if not objects:
        return 1
    programs = {part: folder / part for part in PROGRAMS}
    for part, program in programs.items():
        if not made("the program %s" % part, ["clang", "--target=i686-linux-gnu", "-no-pie", *parts_of(part, objects),
                                              "-o", program, "-lm"]):
            return 1
    return 0 if checks([], programs, table_arguments) else 1


def windows(folder, table_arguments):
    """Build the three Windows programs with each C library and run them under Wine.
    Return 0 if all checks pass. Return 2 if the required link tools, Wine or the DLL folder are unavailable,
    or if a Windows C library is missing from the import libraries built.
    Return 1 for other build or check failures."""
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
    objects = built(folder, ["clang", "--target=i686-pc-windows-msvc", "-w"] + probe.HOST_FP_FLAGS,
                    [word for d in probe.host_include_dirs() for word in ("-idirafter", d)],
                    lambda made_object: probe.windows_runtime_command(probe.settings(compat=str(COMPAT)), made_object))
    if not objects:
        return 1
    start, bad = probe.windows_start_objects(folder, run)
    if not start:
        print("FAIL: the start-up's %s was not built" % bad)
        return 1
    libraries = probe.windows_import_libraries(tools, dll_dir, folder, run)
    system = probe.windows_decorated_libraries(tools, dll_dir, folder, run, list(start.values()))[0]
    good = True
    for library in probe.WINDOWS_C_LIBRARIES:
        if library not in libraries:
            print("not run: no %s.dll in %s" % (library, dll_dir))
            return 2
        programs = {part: folder / ("%s-%s.exe" % (part, library)) for part in PROGRAMS}
        for part, program in programs.items():
            if not made("the program %s with %s" % (part, library), [tools["lld"]] + probe.WINDOWS_LINK_FLAGS +
                        ["/ENTRY:" + probe.WINDOWS_ENTRY, "/OUT:%s" % program] + parts_of(part, objects) +
                        [start["start"], start[library], libraries[library][0]] + system):
                return 1
        print("with %s.dll:" % library)
        good = checks([wine], programs, table_arguments) and good
    return 0 if good else 1


def main():
    parser = argparse.ArgumentParser(description="the table for the processor's approximate reciprocals")
    parser.add_argument("all", nargs="?", choices=["all"], help="hold all of the 2^32 arguments against the instruction")
    parser.add_argument("--windows", action="store_true", help="as Windows programs, under Wine")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        return (windows if args.windows else linux)(Path(folder), ["all"] if args.all else [])


if __name__ == "__main__":
    sys.exit(main())
