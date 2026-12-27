#!/usr/bin/env python3
"""Build and run tests of the port's C runtime (msvc_runtime.c) with a caller compiled like the game.

    python3 port/compat/msvc_runtime_test.py                       # as the port's Linux program is built
    python3 port/compat/msvc_runtime_test.py --target linux        # with the host's layout
    python3 port/compat/msvc_runtime_test.py --compiler gcc
    python3 port/compat/msvc_runtime_test.py --target msvc --wine  # as Windows programs, one for each C library

Start at main to see which programs the driver builds and runs.
RUNS pairs each test with the function that checks its output.
try_prints compares the results of the number formatting tests.

Compile msvc_runtime_test.cpp with the game's flags and link it with the runtime.
Run the ordinary checks and each applicable stop test separately. A second build
with clang's type and stack checks tests the runtime's diagnostic messages.

Compare random numbers printed by print_test.c with print_model.py for floats
and the Linux C library for integers.

Windows builds need lld-link and 32-bit Windows DLLs. The default DLLs are Wine's.
Running under Wine requires an existing prefix that is up to date or has updates disabled.
Otherwise the driver only links the Windows programs. Build files and logs go in build/port/msvc-runtime/.
The exit status is 0 if no check or build step fails."""

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

sys.path[:0] = [str(folder) for folder in Path(__file__).resolve().parents[:2]]
import print_model  # noqa: E402
import probe  # noqa: E402
import type_reports  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
TEST = "port/compat/msvc_runtime_test.cpp"
RUNTIME = "port/compat/msvc_runtime.c"
PRINTS = "port/compat/print_test.c"
HOST_CLANG = ["clang", "--target=i686-linux-gnu"]


# Each check takes (exit status, stdout, stderr) and returns (failure, summary).
# An empty failure string means the check passed. The driver prints the summary on success.

REFUSAL_RE = re.compile(r"port runtime: operator delete of 0x([0-9A-F]{8}), called from 0x([0-9A-F]{8}): operator new did "
                        r"not return this address")


def everything_passes(status, output, errors):
    """Every check of the test, and each __assume(0) it reaches reported once while the program goes on."""
    if status:
        return "exit %d: %s" % (status, output.strip()[-3000:]), ""
    said = re.search(r"__assume\(0\) places reached: (\d+)", output)
    places = [m.groups()[:3] for m in type_reports.ASSUME.finditer(errors) if "goes on with the next" in m.group(4)]
    reports_match = (said and places and len(places) == len(set(places)) == int(said.group(1)) and
                     all(Path(file).name == Path(TEST).name for file, _, _ in places))
    wrong = "" if reports_match else "the test reached %s places with __assume(0), the runtime named %s" % (
        said and said.group(1), places)
    return wrong, "%s; each reported once (%s)" % (
        output.strip().replace("\n", "; "), ", ".join("%s line %s" % (name, line) for _, line, name in places))


def stops_at_assume(status, output, errors):
    said = type_reports.ASSUME.search(output + "\n" + errors)
    wrong = ""
    if "__assume(0) returned" in output or not status:
        wrong = "the program went on past the place"
    elif not said or "Stopping" not in said.group(4):
        wrong = "no message of the runtime"
    return wrong, "the program stops at the place (exit %d)" % status


def refuses_delete(status, output, errors):
    """Check that the runtime stops an attempt to delete a pool object and reports the address the test printed."""
    address, said = output.split("\n")[0].strip(), REFUSAL_RE.search(output + "\n" + errors)
    wrong = ""
    if "operator delete returned" in output or not status:
        wrong = "the delete returned"
    elif not said:
        wrong = "no message of the runtime"
    elif said.group(1) != address:
        wrong = "the message names 0x%s, the object is at 0x%s" % (said.group(1), address)
    return wrong, "the message names the object, and the program stops (exit %d)" % status


def reports_types(status, output, errors):
    """Expect four invalid bool reports, two different targets at one call site and two float conversion reports.
    Check that the bool reads and the sum of the calls still give the expected results."""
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
    """A write inside a function's variables passes, one past them ends the program."""
    right = status and "stack check: inside 0" in output and "returned" not in output and \
        type_reports.STACK.search(errors)
    return "" if right else "exit %d: %s" % (status, (output + errors).strip()[-200:]), \
        "a write past a function's variables ends the program (exit %d)" % status


# what it shows, the build ("test", or "checks" with clang's own checks), the settings, the check
RUNS = (
    ("the test", "test", {}, everything_passes),
    ("a stop at __assume(0)", "test",
     {"PORT_RUNTIME_TEST": "assume-stop", "HALO2_PORT_ASSUME_STOP": "1"}, stops_at_assume),
    ("delete of an object in a pool", "test", {"PORT_RUNTIME_TEST": "delete-pool-object"}, refuses_delete),
    ("the type checks", "checks", {"PORT_RUNTIME_TEST": "type-checks"}, reports_types),
    ("the stack check", "checks", {"PORT_RUNTIME_TEST": "stack-check"}, reports_stack),
)


class BuildError(Exception):
    """a step of a build that failed: which one, and the tool's own words"""


class Build:
    """The test and the runtime, built in one way. programs(kind) gives (the C library, the program) for each program
    that can be linked from the objects of a kind; start runs one of them."""

    def __init__(self, args):
        self.args, self.log = args, []
        self.out = ROOT / "build" / "port" / "msvc-runtime" / (args.compiler if args.compiler == "gcc" else args.target)
        self.out.mkdir(parents=True, exist_ok=True)

    def run(self, command, **more):
        """Run a command from the repository root, log its output and return the CompletedProcess.
        The probe helpers also use this callback. Pass environment overrides in settings."""
        done = subprocess.run([str(word) for word in command], cwd=ROOT, capture_output=True,
                              text=True, errors="replace",
                              env=dict(os.environ, LC_ALL="C", LANG="C", **more.pop("settings", {})), **more)
        self.log.append("$ %s\n%s%s" % (" ".join(map(str, command)), done.stdout[-20000:], done.stderr[-20000:]))
        return done

    def must(self, what, command):
        done = self.run(command)
        if done.returncode:
            raise BuildError("%s failed (exit %d)\n%s" % (what, done.returncode, (done.stdout + done.stderr).strip()[-3000:]))

    def test_object(self, kind):
        """Compile the test with the game's flags and return the object path.
        Only the "checks" build enables clang's bool, call, float and stack checks."""
        before = os.environ.pop("HALO2_PORT_TYPE_CHECKS", None)
        if kind == "checks":
            os.environ["HALO2_PORT_TYPE_CHECKS"] = "1,float,stack"
        command = probe.command(self.args, TEST, self.out)
        os.environ.pop("HALO2_PORT_TYPE_CHECKS", None)
        if before is not None:
            os.environ["HALO2_PORT_TYPE_CHECKS"] = before
        # Remove the probe's final source argument, syntax-only flag and diagnostic limits.
        command = [word for word in command[:-1]
                   if word != "-fsyntax-only" and "-errors" not in word and "-error-limit" not in word]
        obj = self.out / (kind + ".o")
        self.must("compiling the test", command + ["-O" + self.args.opt, "-c", TEST, "-o", obj])
        return obj

    def start(self, program, **more):
        """(the exit status, the output, the errors)"""
        done = self.run([*self.front, program], **more)
        return done.returncode, done.stdout.replace("\r", ""), done.stderr.replace("\r", "")


class LinuxBuild(Build):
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
    for kind in ("test", "checks"):
        runs = [run for run in runs_of(build.args) if run[1] == kind]
        for library, program in build.programs(kind) if runs else ():
            for shows, _, settings, check in runs:
                wrong, seen = check(*build.start(program, settings=settings))
                say(library, shows, wrong, seen)


def try_prints(build, host, count, say):
    """Compare each program's printed floats with print_model.py and its integers with the Linux host's C library.
    Use count random inputs of each kind. Ignore the programs' exit statuses."""
    cases = [("f", *case) for case in print_model.random_doubles(count)] + \
            [("i", *case) for case in print_model.random_integers(count)]
    lines = "".join("%s %s %x\n" % (kind, form.replace(" ", "_"), bits) for kind, form, bits in cases)

    def printed(on, program):
        return on.start(program, input=lines)[1].split("\n")

    # Each Linux integer line gives the runtime's answer, a tab and the host library's answer.
    # Keep the float lines too so the indices still match cases.
    library, program = host.print_programs()[0]
    linux = printed(host, program)
    hosts = [line.partition("\t")[2] for line in linux]
    expected = [print_model.printed(form, bits) if kind == "f" else hosts[i]
                for i, (kind, form, bits) in enumerate(cases)]
    if build is host:
        outputs = [(library, linux)]
    else:
        outputs = ((name, printed(build, path)) for name, path in build.print_programs())
    for library, output in outputs:
        got = [line.partition("\t")[0] for line in output] + [""] * len(cases)
        for kind, shows in (("f", "floats"), ("i", "integers")):
            wrong = ["%s of %x: %r, not %r" % (*case[1:], have, want)
                     for case, have, want in zip(cases, got, expected) if case[0] == kind and have != want]
            say(library, "%d random %s" % (count, shows),
                "%d differ: %s" % (len(wrong), "; ".join(wrong[:10])) if wrong else "",
                "printed as they have to be")


def options():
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
