"""Build and run the tests for network_limits_test.py, file_limits_test.py and level_limits_test.py.

Each test calls a game function with valid data and with made-up data that exceeds a limit.
By default, run each Linux test at -O0 and -O2, both with and without the port's checks.
The test must pass with the checks and fail without them (GAME_BUILD=0). This catches tests
that would miss the absence of a check.

At the top of a test, "// @with FILE..." names the other files to link.
"// @without passes: WHY" explains why the test must pass even without the port's checks.

    --wine    run Windows programs under Wine
    --arm     run both 32-bit and 64-bit ARM programs in an emulator
    NAME      run only the named tests

Selecting either or both platforms replaces the Linux runs. These platforms run only
the optimized build with the port's checks.

The tests need clang and a 32-bit host C library. --wine also needs lld-link and a Wine
prefix. --arm needs Debian's cross libraries and qemu. No game data is needed."""

import argparse
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests

HOST = "port/compat/limits_test_host.c"
RUNTIME = "port/compat/msvc_runtime.c"
ARM = "port/compat/not_x86"
TIMEOUT_STATUS = 124
SECONDS = 120       # of a run that never ends by itself


def run(command, **more):
    try:
        return subprocess.run([str(word) for word in command], capture_output=True, text=True, errors="replace", timeout=SECONDS,
                              **more)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(command, TIMEOUT_STATUS, "", "")


class Failed(Exception):
    """a step of a build that failed, with the tool's words"""


def must(command, **more):
    done = run(command, **more)
    if done.returncode:
        raise Failed("%s\n%s" % (" ".join(map(str, command))[:300], (done.stdout + done.stderr)[-2000:]))
    return done.stdout


class Linux:
    """Run Linux tests at -O0 and -O2 with the port's checks enabled and disabled by GAME_BUILD."""
    name = ""

    def __init__(self, compiler, folder):
        self.compiler = compiler
        self.forms = [(level, on) for level in compiler.levels for on in (1, 0)]

    def play(self, sources, level, on, stem):
        done = game_tests.build_and_run(self.compiler, sources + [HOST, RUNTIME], self.compiler.levels[level] +
                                        ["-UGAME_BUILD", "-DGAME_BUILD=%d" % on], stem)
        if done.stderr.strip():     # (the tests write nothing there: a compiler or linker that failed does)
            raise Failed(done.stderr[-2000:])
        return done


class Wine:
    """A Windows program with the older of Windows's C libraries, run under Wine."""
    name = ", under Wine"
    forms = [("-O2", 1)]

    def __init__(self, compiler, folder):
        self.compiler, self.probe = compiler, compiler.probe
        self.wine, why_not = self.probe.wine_ready()
        self.tools, dlls = self.probe.windows_tools(), self.probe.windows_dll_dir(argparse.Namespace())
        if not (self.wine and self.tools and dlls):
            raise Failed(why_not or "lld-link, its LLVM tools or 32-bit Windows DLLs are missing")
        out = Path(folder) / "windows"
        out.mkdir()
        self.start, bad = self.probe.windows_start_objects(out, run)
        if bad:
            raise Failed("%s does not compile" % bad)
        self.library = self.probe.windows_import_libraries(self.tools, dlls, out, run)["msvcrt"][0]
        host = out / "limits_test_host.obj"
        must(self.probe.WINDOWS_PORT_CC + ["-c", HOST, "-o", host])
        runtime = out / "msvc_runtime.obj"
        must(self.probe.windows_runtime_command(argparse.Namespace(compat="port/compat"), runtime))
        self.host = [host, runtime, self.start["start"], self.start["msvcrt"]]
        self.system = self.probe.windows_decorated_libraries(self.tools, dlls, out, run, self.host)[0]

    def play(self, sources, level, on, stem):
        objects = []
        for i, source in enumerate(sources):
            objects.append("%s-%d.obj" % (stem, i))
            if source.endswith(".c"):
                must(self.probe.WINDOWS_PORT_CC + [word for folder in self.probe.host_include_dirs() for word in ("-idirafter", folder)] +
                     ["-c", source, "-o", objects[-1]])
            else:
                must(self.compiler.command(source, os.path.dirname(stem), target="msvc") + self.compiler.levels[level] +
                     ["-c", "-o", objects[-1]])
        must([self.tools["lld"], *self.probe.WINDOWS_LINK_FLAGS, "/FORCE:UNRESOLVED", "/ENTRY:" + self.probe.WINDOWS_ENTRY,
              "/OUT:%s.exe" % stem, *objects, *self.host, self.library, *self.system])
        return run([self.wine, stem + ".exe"], env=dict(os.environ, WINEDEBUG="-all"))


class Arm:
    """A program for one of the two kinds of ARM, run in an emulator."""
    forms = [("-O2", 1)]

    def __init__(self, compiler, folder, kind):
        self.compiler = compiler
        self.name = ", " + {"arm": "32-bit ARM", "arm64-32": "64-bit ARM"}[kind]
        answers = game_tests.load("same_answers", ARM + "/same_answers.py")
        self.own = game_tests.load("link_arm", ARM + "/link_arm.py")
        self.target, self.cc, self.link, self.start = answers.KINDS[kind]
        self.nm, self.objcopy = self.own.tool("llvm-nm"), self.own.tool("llvm-objcopy")
        self.low = kind == "arm64-32"       # its addresses have four bytes, so its stack and heap lie below 4 GB
        self.host = [HOST, RUNTIME] + ([ARM + "/low_memory.c"] if self.low else [])

    def linkable(self, obj):
        """Prepare the object for linking in place. Replace @ with ~ in symbol names
        because the linker treats @ as a version separator.
        On 64-bit ARM, rename .init_array to game_starts so low_memory.c can run
        the startup functions on its low stack."""
        names = sorted({line.split()[0] for line in must([self.nm, "-P", obj]).splitlines()})
        pairs = obj + ".names"
        Path(pairs).write_text("".join("%s %s\n" % (name, name.replace("@", "~")) for name in names if "@" in name))
        must([self.objcopy, "--redefine-syms=" + pairs] + ["--rename-section=.init_array=game_starts"] * self.low + [obj])

    def try_link(self, objects, stem, *more):
        """Run the linker once and return its status and diagnostics."""
        return run(["clang", self.cc[0], *self.link, "-no-pie", "-pthread", "-Wl,--error-limit=0", "-Wl,--no-demangle", *objects, *more] +
                   ["-Wl,--wrap=pthread_create"] * self.low + ["-lm", "-o", stem])

    def link_with_stubs(self, objects, stem):
        """Link the test program with substitutes for missing symbols in code the test never reaches.
        Read the undefined symbols from the first link attempt. Give missing console library calls
        a function that returns immediately. Set the other missing symbols to address 0.
        Link again with these definitions."""
        lacking = sorted(set(re.findall(r"undefined symbol: (\S+)", self.try_link(objects, stem).stderr)))
        source, back = stem + "-lacking.s", "ret" if self.low else "bx lr"
        Path(source).write_text('.section .note.GNU-stack,"",%progbits\n.text\n' + "".join(
            '.globl "%s"\n' % name + ('"%s": %s\n' % (name, back) if re.fullmatch(r"_\w+~\d+", name) else '.set "%s", 0\n' % name)
            for name in lacking))
        must(["clang", self.cc[0], "-c", source, "-o", stem + "-lacking.o"])
        done = self.try_link(objects, stem, stem + "-lacking.o")
        if done.returncode:
            raise Failed(done.stderr[-2000:])

    def play(self, sources, level, on, stem):
        objects = []
        for i, source in enumerate(sources + self.host):
            objects.append("%s-%d.o" % (stem, i))
            if self.low and source in self.own.GAME_C:      # (it hands the game structures with addresses in them)
                done = self.own.game_c(self.compiler.probe, source, Path(objects[-1]))
                if done.returncode:
                    raise Failed(done.stderr[-2000:])
            elif source.endswith(".c"):
                must(["clang", *self.cc, "-std=gnu11", "-O2", "-ffp-contract=off", "-w", "-fms-extensions", "-Iport/platform",
                      "-I" + ARM, "-include", ARM + "/x86_names.h", "-c", source, "-o", objects[-1]])
            else:
                command = self.compiler.command(source, os.path.dirname(stem), target=self.target, cc="cdecl")
                done = self.compiler.probe.arm_object(
                    command[:-1] + [level] + ["-Dmain=port_low_main"] * self.low + command[-1:], objects[-1],
                    dict(os.environ, LC_ALL="C"))
                if done.returncode:
                    raise Failed(done.stderr[-2000:])
            self.linkable(objects[-1])
        self.link_with_stubs(objects, stem)
        return run(self.start + [stem])


def requested_systems(args, compiler, folder):
    """Prepare the requested systems in run order, defaulting to Linux."""
    systems = []
    if args.wine:
        systems.append(Wine(compiler, folder))
    if args.arm:
        for kind in ("arm", "arm64-32"):
            systems.append(Arm(compiler, folder, kind))
    if not systems:
        systems.append(Linux(compiler, folder))
    return systems


def main(folder, what, description):
    ap = argparse.ArgumentParser(description=description, epilog=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--wine", action="store_true", help="as Windows programs, under Wine")
    ap.add_argument("--arm", action="store_true", help="for both kinds of ARM, in an emulator")
    ap.add_argument("tests", nargs="*", metavar="NAME", help="a file of %s, without .cpp (all)" % folder)
    args = ap.parse_args()
    compiler = game_tests.Compiler()
    tests = [test for test in game_tests.tests_in(folder) if not args.tests or test.stem in args.tests]
    unknown = set(args.tests) - {test.stem for test in tests}
    if unknown or not tests:
        sys.exit("no such test: " + ", ".join(sorted(unknown)))
    failed = total = 0
    with tempfile.TemporaryDirectory() as made, concurrent.futures.ThreadPoolExecutor(4) as pool:
        try:
            systems = requested_systems(args, compiler, made)
        except Failed as why:
            sys.exit("%s: %s" % (what, why))
        runs = []
        for test in tests:
            sources = game_tests.sources_for(test)
            for number, system in enumerate(systems):
                for level, on in system.forms:
                    runs.append((test, system, level, on, pool.submit(
                        system.play, sources, level, on, "%s/%s%s%d%d" % (made, test.stem, level, on, number))))
        for test, system, level, on, job in runs:
            try:
                done = job.result()
                status, words = "status %d" % done.returncode, done.stdout + done.stderr
                expect_success = bool(on or game_tests.words_of(test, "without"))
                good = (done.returncode == 0) == expect_success
            except Failed as why:
                status, words, good = "not built", str(why), False
            total += 1
            failed += not good
            print("%s %s%s, %s, %s: %s" % ("ok  " if good else "FAIL", test.stem, system.name, level,
                                           "as the port" if on else "without the port's part", status), flush=True)
            if not good:
                print(words[-2000:])
    print("%s: %d of %d pass" % (what, total - failed, total))
    return 1 if failed else 0
