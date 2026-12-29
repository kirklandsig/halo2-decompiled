#!/usr/bin/env python3
"""Build and run tests of the port's C runtime (msvc_runtime.c) with a caller compiled like the game.

    python3 port/compat/msvc_runtime_test.py                       # as the port's Linux program is built
    python3 port/compat/msvc_runtime_test.py --target linux        # with the host's layout
    python3 port/compat/msvc_runtime_test.py --compiler gcc
    python3 port/compat/msvc_runtime_test.py --target msvc --wine  # as Windows programs, one for each C library

Start at main to see which programs the driver builds and runs. There are two tests:

- msvc_runtime_test.cpp is compiled with the game's flags and linked with the runtime. RUNS has its runs, each with the
  function that checks what it says: all ordinary checks in one, and one for each way in which the runtime ends a program.
  A second build with clang's checks of types and of the stack tests the runtime's messages about those.
- print_test.c prints random numbers through the runtime. try_prints compares floats with print_model.py and integers
  with the Linux C library.

Windows builds need lld-link and 32-bit Windows DLLs, Wine's if no others are named. To run the programs, Wine needs a
prefix that is up to date or has updates disabled. Without one, or without --wine, the driver links only the ordinary
test build and says why it skips the runs. It skips the checks build and the print test.
Build files and logs go in build/port/msvc-runtime/. The exit status is 0 if no check or build step fails."""

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path
from unittest.mock import patch

sys.path[:0] = [str(folder) for folder in Path(__file__).resolve().parents[:2]]
import print_model  # noqa: E402
import probe  # noqa: E402
import type_reports  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
TEST = "port/compat/msvc_runtime_test.cpp"
RUNTIME = "port/compat/msvc_runtime.c"
PRINTS = "port/compat/print_test.c"
HOST_CLANG = ["clang", "--target=i686-linux-gnu"]
ERROR_LETTERS = 3000        # how much of the end of a failed step's output is printed
LOG_LETTERS = 20000         # how much of it goes into the log
MOST_WRONG_PRINTS = 10      # how many wrong numbers are named


# ---- the checks of the runs: each takes (exit status, stdout, stderr) and returns (failure, summary) ----
# An empty failure means that the check passed. The driver prints the summary then.

REFUSAL = re.compile(r"port runtime: operator delete of 0x([0-9A-F]{8}), called from 0x([0-9A-F]{8}): operator new did "
                        r"not return this address")


def everything_passes(status, output, errors):
    """Every check of the test, and each __assume(0) it reaches reported once while the program goes on."""
    if status:
        return "exit %d: %s" % (status, output.strip()[-ERROR_LETTERS:]), ""
    said = re.search(r"__assume\(0\) places reached: (\d+)", output)
    places = [m.groups()[:3] for m in type_reports.ASSUME.finditer(errors) if "goes on with the next" in m.group(4)]
    reports_match = (said and places and len(places) == len(set(places)) == int(said.group(1)) and
                     all(Path(file).name == Path(TEST).name for file, _, _ in places))
    wrong = "" if reports_match else "the test reached %s places with __assume(0), the runtime named %s" % (
        said and said.group(1), places)
    return wrong, "%s; each reported once (%s)" % (
        output.strip().replace("\n", "; "), ", ".join("%s line %s" % (name, line) for _, line, name in places))


def stops_at_assume(status, output, errors):
    """With HALO2_PORT_ASSUME_STOP=1 the runtime ends the program at an __assume(0), and says so."""
    said = type_reports.ASSUME.search(output + "\n" + errors)
    wrong = ""
    if "__assume(0) returned" in output or not status:
        wrong = "the program went on past the place"
    elif not said or "Stopping" not in said.group(4):
        wrong = "no message of the runtime"
    return wrong, "the program stops at the place (exit %d)" % status


def refuses_delete(status, output, errors):
    """The runtime ends a program that deletes an object of a pool, and names the address that the test printed."""
    address, said = output.split("\n")[0].strip(), REFUSAL.search(output + "\n" + errors)
    wrong = ""
    if "operator delete returned" in output or not status:
        wrong = "the delete returned"
    elif not said:
        wrong = "no message of the runtime"
    elif said.group(1) != address:
        wrong = "the message names 0x%s, the object is at 0x%s" % (said.group(1), address)
    return wrong, "the message names the object, and the program stops (exit %d)" % status


def reports_types(status, output, errors):
    """Check that the program continues and the runtime reports each case once.
    The four invalid bool values are read by their low bit. Clang reads 2 and 4 as false where the console reads
    them as true. One call site calls two functions through a pointer of the wrong type. Two reported conversions
    give different integers on the console and here. The float is too large for long and the double is too large
    for unsigned long."""
    bools = sorted((m.group(3), bool(m.group(4))) for m in type_reports.BOOL.finditer(errors))
    calls = [m.groups()[:3] for m in type_reports.CALL.finditer(errors)]
    floats = sorted(m.group(3, 4, 5, 6) for m in type_reports.FLOAT.finditer(errors))
    right = not status and \
        "type checks: reads 0110111010, sum 21, bool reports 4, call reports 2, float reports 2" in output and \
        bools == [("02", True), ("03", False), ("04", True), ("05", False)] and \
        len(calls) == len(set(calls)) == 2 and calls[0][:2] == calls[1][:2] and \
        floats == [("1e+030", "32", "0", "80000000"), ("3e+009", "32", "b2d05e00", "80000000")]
    return "" if right else "%d bools, %d calls and %d floats reported (exit %d): %s" % (
        len(bools), len(calls), len(floats), status, output.strip()[-200:]), \
        "four bools, two calls and two floats reported once each, and the program goes on"


def reports_stack(status, output, errors):
    """A write inside a function's variables passes. One past them ends the program with a report."""
    right = status and "stack check: inside 0" in output and "returned" not in output and \
        type_reports.STACK.search(errors)
    return "" if right else "exit %d: %s" % (status, (output + errors).strip()[-200:]), \
        "a write past a function's variables ends the program (exit %d)" % status


# The runs of the test: what each shows, the build ("test", or "checks" with clang's own checks), the settings in its
# environment, and the check of what it says. PORT_RUNTIME_TEST chooses a part of the test in the place of the ordinary checks.
RUNS = (
    ("the test", "test", {}, everything_passes),
    ("a stop at __assume(0)", "test",
     {"PORT_RUNTIME_TEST": "assume-stop", "HALO2_PORT_ASSUME_STOP": "1"}, stops_at_assume),
    ("delete of an object in a pool", "test", {"PORT_RUNTIME_TEST": "delete-pool-object"}, refuses_delete),
    ("the type checks", "checks", {"PORT_RUNTIME_TEST": "type-checks"}, reports_types),
    ("the stack check", "checks", {"PORT_RUNTIME_TEST": "stack-check"}, reports_stack),
)


class BuildError(Exception):
    """A step of a build failed. The message says which one, in the tool's own words."""


class Build:
    """The test and the runtime, built in one way.

    programs(kind) links the test, "test" or "checks" (RUNS), and print_programs the print test. Both return a list with
    (the name of the C library, the program) for each library that the build knows. start runs one of the programs.
    front is what stands before a program in a command: nothing, Wine, or None if the programs cannot run here."""

    def __init__(self, args):
        self.args, self.log = args, []
        self.out = ROOT / "build" / "port" / "msvc-runtime" / (args.compiler if args.compiler == "gcc" else args.target)
        self.out.mkdir(parents=True, exist_ok=True)

    def run(self, command, **more):
        """Run a command from the repository's root, log its output and return the CompletedProcess.
        settings has what to add to the environment, and more goes to subprocess.run. The probe's helpers call this too."""
        done = subprocess.run([str(word) for word in command], cwd=ROOT, capture_output=True,
                              text=True, errors="replace",
                              env=dict(os.environ, LC_ALL="C", LANG="C", **more.pop("settings", {})), **more)
        self.log.append("$ %s\n%s%s" % (" ".join(map(str, command)), done.stdout[-LOG_LETTERS:], done.stderr[-LOG_LETTERS:]))
        return done

    def must(self, what, command):
        """Run a step of the build, and raise BuildError if it fails. what names the step in the message."""
        done = self.run(command)
        if done.returncode:
            raise BuildError("%s failed (exit %d)\n%s" % (what, done.returncode,
                                                          (done.stdout + done.stderr).strip()[-ERROR_LETTERS:]))

    def test_object(self, kind):
        """Compile the test with the game's flags and return the object path.
        Only the "checks" build enables clang's bool, call, float and stack checks, whatever the caller's environment says."""
        with patch.dict(os.environ, {"HALO2_PORT_TYPE_CHECKS": "1,float,stack" if kind == "checks" else ""}):
            command = probe.command(self.args, TEST, self.out)
        # Remove the probe's final source argument, syntax-only flag and diagnostic limits.
        command = [word for word in command[:-1]
                   if word != "-fsyntax-only" and "-errors" not in word and "-error-limit" not in word]
        obj = self.out / (kind + ".o")
        self.must("compiling the test", command + ["-O" + self.args.opt, "-c", TEST, "-o", obj])
        return obj

    def start(self, program, **more):
        """Run a program and return (the exit status, the output, the errors)."""
        done = self.run([*self.front, program], **more)
        return done.returncode, done.stdout.replace("\r", ""), done.stderr.replace("\r", "")


class LinuxBuild(Build):
    """Linux programs with the host's C library, which has no name in what is printed."""
    front = []

    def __init__(self, args):
        super().__init__(args)
        # as port/link.py builds a C file of the port's: the game keeps its stack aligned to 4 bytes, SSE code needs 16
        cc = ["gcc", "-m32"] if args.compiler == "gcc" else HOST_CLANG
        self.cc = cc + ["-std=c99", "-O1", *probe.HOST_FP_FLAGS, "-mstackrealign"]
        self.link = ["g++", "-m32"] if args.compiler == "gcc" else ["clang++", *HOST_CLANG[1:], "-no-pie"]
        self.runtime = self.out / "msvc_runtime.o"
        self.must("compiling the runtime", self.cc + ["-c", RUNTIME, "-o", self.runtime])

    def programs(self, kind):
        program = self.out / kind
        self.must("linking the test", self.link + [self.test_object(kind), self.runtime, "-o", program])
        return [("", program)]

    def print_programs(self):
        program = self.out / "print_test"
        self.must("building the print test", self.cc + [PRINTS, self.runtime, "-o", program])
        return [("", program)]


class WindowsBuild(Build):
    """Windows programs, linked with lld-link and the port's own start (port/runtime/windows), once for each Windows C
    library. The import libraries are made from the DLLs' lists of names."""

    def __init__(self, args):
        super().__init__(args)
        self.tools, dlls = probe.windows_tools(), probe.windows_dll_dir(args)
        if not self.tools or not dlls:
            raise BuildError("needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit Windows DLLs "
                             "(--windows-dlls)")
        wine, self.why_not = probe.wine_ready() if args.wine else (None, "give --wine to run them")
        self.front = [wine] if wine else None
        self.runtime = self.out / "msvc_runtime.obj"
        self.must("compiling the runtime", probe.windows_runtime_command(args, self.runtime))
        self.start_objects, bad = probe.windows_start_objects(self.out, self.run)
        if not self.start_objects:
            raise BuildError("%s does not compile" % bad)
        self.libraries = probe.windows_import_libraries(self.tools, dlls, self.out, self.run)
        self.system = probe.windows_decorated_libraries(self.tools, dlls, self.out, self.run, self.start_objects.values())[0]

    def link(self, name, obj):
        """Link an object with each C library there is. Return [(the library, the program)]."""
        programs = []
        for library in probe.WINDOWS_C_LIBRARIES:
            if library in self.libraries:
                program = self.out / ("%s_%s.exe" % (name, library))
                self.must("linking with %s" % library, [
                    self.tools["lld"], *probe.WINDOWS_LINK_FLAGS, "/ENTRY:" + probe.WINDOWS_ENTRY, "/OUT:%s" % program,
                    obj, self.runtime, self.start_objects["start"], self.start_objects[library], self.libraries[library][0],
                    *self.system])
                programs.append((library, program))
        return programs

    def programs(self, kind):
        return self.link(kind, self.test_object(kind))

    def print_programs(self):
        obj = self.out / "print_test.obj"
        self.must("compiling the print test", ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1",
                                               *probe.HOST_FP_FLAGS, "-c", PRINTS, "-o", obj])
        return self.link("print_test", obj)

    def start(self, program, **more):
        return super().start(program, **dict(more, settings=dict(more.get("settings", {}), WINEDEBUG="-all")))


def runs_of(args):
    """Yield the runs supported by this build. GCC skips clang's checks.
    The pool deletion test needs a target that calls the runtime's new and delete."""
    for shows, kind, settings, check in RUNS:
        if (kind == "checks" and args.compiler == "gcc") or \
                (check is refuses_delete and (args.compiler == "gcc" or not args.target.startswith("msvc"))):
            continue
        yield shows, kind, settings, check


def try_runs(build, say):
    """Build the test in each of the two ways that has a run on this system, and check those runs. say takes the C library,
    what a run shows, the failure or "", and the summary."""
    for kind in ("test", "checks"):
        runs = [run for run in runs_of(build.args) if run[1] == kind]
        for library, program in build.programs(kind) if runs else ():
            for shows, _, settings, check in runs:
                wrong, seen = check(*build.start(program, settings=settings))
                say(library, shows, wrong, seen)


def try_prints(build, host, count, say):
    """Compare each program's printed floats with print_model.py and its integers with the Linux host's C library.
    host is the Linux build. Its program prints both the runtime's answer and the C library's answer for each integer.
    count is the number of random inputs of each kind. Ignore the exit status. Count a missing result from the program
    under test as wrong. A missing Linux reference answer also counts as wrong for an integer."""
    cases = [("f", *case) for case in print_model.random_doubles(count)] + \
            [("i", *case) for case in print_model.random_integers(count)]
    lines = "".join("%s %s %x\n" % (kind, form.replace(" ", "_"), bits) for kind, form, bits in cases)

    def printed(on, program):
        return on.start(program, input=lines)[1].splitlines()

    def host_library_answer(line):
        _, tab, answer = line.partition("\t")
        return answer if tab else None

    # Each Linux integer line gives the runtime's answer, a tab and the host library's answer.
    # Keep the float lines too so the indices still match cases.
    library, program = host.print_programs()[0]
    linux = printed(host, program)
    hosts = [host_library_answer(line) for line in linux] + [None] * len(cases)
    expected = [print_model.printed(form, bits) if kind == "f" else hosts[i]
                for i, (kind, form, bits) in enumerate(cases)]
    if build is host:
        outputs = [(library, linux)]
    else:
        outputs = ((name, printed(build, path)) for name, path in build.print_programs())
    for library, output in outputs:
        got = [line.partition("\t")[0] for line in output] + [None] * len(cases)
        for kind, shows in (("f", "floats"), ("i", "integers")):
            wrong = ["%s of %x: %r, not %r" % (*case[1:], have, want)
                     for case, have, want in zip(cases, got, expected) if case[0] == kind and (have is None or have != want)]
            say(library, "%d random %s" % (count, shows),
                "%d differ: %s" % (len(wrong), "; ".join(wrong[:MOST_WRONG_PRINTS])) if wrong else "",
                "printed as they have to be")


def options():
    """Read the command line. Return it as settings of port/probe.py, which gives the game's compiler command."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compiler", choices=("clang", "gcc"), default="clang")
    ap.add_argument("--target", choices=("msvc-elf", "msvc", "linux"), default="msvc-elf",
                    help="clang's target, as port/probe.py names them (default: msvc-elf)")
    ap.add_argument("--opt", choices=("0", "1", "2"), default="1", help="the test's optimisation level (default: 1)")
    ap.add_argument("--wine", action="store_true", help="with --target msvc: run the programs under Wine")
    ap.add_argument("--windows-dlls", metavar="DIR", help="the folder of 32-bit Windows DLLs (default: Wine's)")
    ap.add_argument("--prints", type=int, default=20000, metavar="N",
                    help="how many floats, and how many integers, are printed (default: 20000; 0: none)")
    args = ap.parse_args()
    own = dict(cc="cdecl", std=None) if args.compiler == "gcc" else {}   # (GCC has no option for the convention)
    return probe.settings(**vars(args), **own)


def main():
    """Build and run both tests in the way that the options ask for. Return 1 if anything failed."""
    args, failed = options(), []

    def say(library, shows, wrong, seen):
        print("%s %s%s: %s" % ("FAIL" if wrong else "PASS", shows, " (%s)" % library if library else "", wrong or seen))
        if wrong:
            failed.append(shows)

    on_windows = args.compiler == "clang" and args.target == "msvc"
    builds = []
    try:
        selected = WindowsBuild(args) if on_windows else LinuxBuild(args)
        builds.append(selected)
        if selected.front is None:
            print("the Windows programs link with %s; not run: %s" % (
                " and with ".join(library for library, _ in selected.programs("test")), selected.why_not))
        else:
            try_runs(selected, say)
            if args.prints:
                reference = selected
                if on_windows:
                    reference = LinuxBuild(argparse.Namespace(**dict(vars(args), target="msvc-elf")))
                    builds.append(reference)
                try_prints(selected, reference, args.prints, say)
    except BuildError as error:
        print("FAIL %s" % error)
        failed.append("build")
    for build in builds:
        (build.out / "test.log").write_text("\n".join(build.log))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
