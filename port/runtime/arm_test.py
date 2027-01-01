#!/usr/bin/env python3
"""port/runtime/arm_test.py: the runtime's tests (port/runtime/test.py) as programs for ARM Linux.

    python3 port/runtime/arm_test.py [--arm64] [FAMILY...]

A family is a test filename without _test.cpp or _test.c, for example clock_threads or program_end.
msvc_runtime selects port/compat's tests of the console's C runtime.

This script adapts test.py's build commands for ARM Linux. It compiles the C++ tests as game code
to check that the game and the runtime agree on how to pass data and call functions.
It compiles the C tests as host programs.
The default target is 32-bit ARM. --arm64 keeps four-byte game addresses on 64-bit ARM.
The 32-bit tests run directly on hosts identified as ARM and under an emulator elsewhere. --arm64 uses qemu-aarch64.

LEFT_OUT lists the skipped families and the reasons. The script also skips individual runs of some families.
See port/compat/not_x86/README.md for prerequisites.
The exit status is 0 if every family run passes."""

import argparse
import concurrent.futures
import importlib.util
import os
import re
import subprocess
import sys
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path[:0] = [str(ROOT / "port"), str(ROOT / "port" / "runtime")]
import test_tools as tools  # noqa: E402

LEFT_OUT = {
    "sse_fixup_test.cpp": "the PC's vector moves",
    "linux/sse_refused_test.c": "the PC's vector moves",
    "windows/host_layer_test.c": "the PC's float unit",
    "crash_frames_test.cpp": "a PC program's calls and stack",
    "places_test.cpp": "it starts itself again, which a program in the emulator cannot",
    "log_test.cpp": "it ends in a crash, whose last line is then the emulator's own",
    "player_test.cpp": "it looks at how a PC's desktop starts a program",
}
# flags of a PC's that mean nothing here
PC_FLAGS = ("-m32", "-msse2", "-mfpmath=sse", "-mstackrealign")
RUNTIME_TEST, RUNTIME = "port/compat/msvc_runtime_test.cpp", "port/compat/msvc_runtime.c"


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class ArmTools:
    """The commands of a PC's tests, turned to ARM: run stands in the place of test_tools.run.
    cc has the compiler's flags for the port's own C files, and link_words the linker's. start has the words in front of
    a program: the emulator's command, or nothing for the 32-bit tests on an ARM host."""

    def __init__(self, arm64, out):
        x86 = load("x86_in_c_test", "port/compat/x86_in_c_test.py")
        self.arm64, self.out = arm64, out
        self.link_arm = load("link_arm", "port/compat/not_x86/link_arm.py")
        self.probe, self.plain_run = tools.load_probe(), tools.run
        if arm64:
            target, self.cc, self.link_words, self.start = load(
                "answers", "port/compat/not_x86/same_answers.py").KINDS["arm64-32"]
        else:
            target, self.cc, self.link_words, self.start = "arm", x86.ARM_CC, [], x86.arm_run()
        self.settings = self.probe.settings(target=target, cc="cdecl")
        self.game_objects = set()
        # One launcher for all programs, written before the threads begin: a file that is open for writing as another thread
        # starts a program stays open in that one for a moment, and Linux starts no such file ("Text file busy").
        self.launcher = (out / "launch-arm").resolve()
        self.launcher.write_text("#!/bin/sh\nexec %s \"$0.arm\" \"$@\"\n" % " ".join(self.start))
        self.launcher.chmod(0o755)

    def run(self, cmd, log, **more):
        cmd = [str(word) for word in cmd]
        # (a PC game build can put port/compat/float_unit.py ahead of clang)
        at = next((i for i, word in enumerate(cmd[:4]) if word in ("clang", "clang++")), None)
        if at is None:
            return self.plain_run(cmd, log, **more)
        cmd = cmd[at:]
        if any("windows-msvc-elf" in word for word in cmd):
            defines = [word for word in cmd if word.startswith("-D")]
            return self.game_object(cmd[cmd.index("-c") + 1], cmd[cmd.index("-o") + 1], "-O1", log, defines)
        if "-c" in cmd:
            return self.host_command(cmd, [word for word in self.cc if not word.startswith("-fuse-ld")], log, more)
        return self.link(cmd, log, more)

    def game_object(self, source, obj, level, log, defines=()):
        """Compile a test as game code for ARM Linux and return the compiler result.
        Keep the test's extra defines. The first step produces intermediate code with
        Microsoft's data layout. The second turns it into a Linux object.
        If the first step fails, return its result."""
        self.game_objects.add(obj)
        own = [word for word in self.probe.command(self.settings, source, self.out) if word != "-fsyntax-only"]
        words = own[:-1] + [word for word in defines if word not in own] + [level, own[-1]]
        done = self.probe.arm_object(words, Path(obj), dict(os.environ, LC_ALL="C"))
        log.append("$ %s\n%s" % (" ".join(words), done.stderr))
        return done

    def host_command(self, cmd, flags, log, more):
        words = [word for word in cmd[1:] if not word.startswith("--target") and word not in PC_FLAGS]
        return self.plain_run([cmd[0], *flags, "-ffp-contract=off", "-Wno-ignored-attributes",
                               "-Iport/compat/not_x86", *words], log, **more)

    def link(self, cmd, log, more):
        """Link the ARM program, rename it with a .arm suffix and leave a link to the launcher at the path test.py runs.
        A 64-bit program needs more objects. low_memory.o keeps the game's heap and stacks below 4 GB.
        It wraps pthread_create. host_test.o passes on calls with a variable number of arguments. For gamepad_test,
        gamepad_test_host.c takes the place of stat64 and shows event files as devices."""
        program = os.path.abspath(cmd[cmd.index("-o") + 1])
        Path(program).unlink(missing_ok=True)       # (a link of an earlier run: the linker would write to the launcher)
        if self.arm64:
            if not any("msvc_runtime.o" in word for word in cmd):
                cmd.append(str(self.out / "msvc_runtime.o"))
            if Path(program).name == "gamepad_test":
                cmd += ["-Wl,--wrap=stat64", "port/compat/not_x86/gamepad_test_host.c"]
            cmd += [str(self.out / "low_memory.o"), str(self.out / "host_test.o"),
                    "-Wl,--wrap=pthread_create", "-lgcc_s",
                    *self.link_words]
        cmd = [self.renamed(word) if word.endswith(".o") else word for word in cmd]
        done = self.host_command(cmd, self.cc, log, more)
        for word in cmd:
            if word.endswith(".renamed.o"):
                Path(word).unlink(missing_ok=True)
        if done.returncode == 0:
            os.replace(program, program + ".arm")
            os.symlink(self.launcher, program)
        return done

    def renamed(self, obj):
        """Prepare an object for the ARM linker and return its path, making a copy only if needed.
        Replace @ with ~ so the linker cannot read part of an overloaded function's name as a version.
        ARM64 game objects also need GAME_COPY to rename the constructor section and main."""
        text = subprocess.run([self.link_arm.tool("llvm-nm"), "-P", obj], capture_output=True, text=True, check=True).stdout
        names = sorted({line.split()[0] for line in text.splitlines() if "@" in line.split()[0]})
        # (a game object's list of constructors has entries of 4 bytes, the C library's its own)
        flags = self.link_arm.GAME_COPY if self.arm64 and obj in self.game_objects else []
        if not names and not flags:
            return obj
        copy, pairs = obj[:-2] + ".%d.renamed.o" % threading.get_ident(), obj[:-2] + ".%d.names" % threading.get_ident()
        Path(pairs).write_text("".join("%s %s\n" % (name, name.replace("@", "~")) for name in names))
        subprocess.run([self.link_arm.tool("llvm-objcopy"), "--redefine-syms=" + pairs, *flags, obj, copy], check=True)
        Path(pairs).unlink()
        return copy

    def common_objects(self, log):
        """Compile the objects shared by all 64-bit ARM tests. Do nothing for 32-bit ARM.
        Exit with the compiler's error message if a compilation fails."""
        for source in ("compat/msvc_runtime", "compat/not_x86/low_memory",
                       "compat/not_x86/host_test") if self.arm64 else ():
            done = self.run(["clang", "-O2", "-c", "port/" + source + ".c",
                             "-o", self.out / (Path(source).name + ".o")], log)
            if done.returncode:
                sys.exit(done.stderr)

    def console_runtime(self, level, log):
        """Compile the test at the requested optimization level and the C runtime at -O1, then run the test.
        -O0 exercises casts at run time. -O2 lets the compiler combine vector moves.
        Return (checks passed, error message), with an empty message on success."""
        stem = str(self.out / ("msvc_runtime_test" + level))
        library = stem + ".msvc_runtime.o"
        done = self.game_object(RUNTIME_TEST, stem + ".o", level, log)
        if done.returncode == 0:
            done = self.run(["clang", "-std=c99", "-O1", "-c", RUNTIME, "-o", library], log)
        if done.returncode == 0:
            done = self.run(["clang++", "-no-pie", "-o", stem, stem + ".o", library, "-lpthread", "-lm"], log)
        if done.returncode:
            return 0, "does not build:\n" + done.stderr[-600:]
        done = subprocess.run([stem], capture_output=True, text=True, timeout=120)
        log.append(done.stdout + done.stderr)
        totals = re.findall(r"^(\d+) of (\d+) runtime checks pass$", done.stdout, re.M)
        if len(totals) == 1 and done.returncode == 0:
            passed, count = map(int, totals[0])
            if passed == count and count:
                return count, ""
        return 0, "status %d\n%s" % (done.returncode, "\n".join(done.stdout.splitlines()[-6:]))


def leave_out_second_starts():
    """Leave out the runs of settings_file_test.cpp in which the program starts itself again, as places_test.cpp does."""
    import settings_test
    every_run = settings_test.runs
    settings_test.runs = lambda windows: [
        (shows, extra) for shows, extra in every_run(windows) if extra.get("HALO2_PORT_TEST_MODE") != "start-again"]


def report(name, outcome):
    """Print a family's total checks and return how many pass."""
    results = outcome.results
    print("%s: %s, %d checks%s" % (name, "passes" if outcome.fine() else "FAILS", results.count,
                                   "" if outcome.fine() or results.bad else
                                   " (built %s, status %s)" % (outcome.built, outcome.status)))
    for line in ["  " + note for note in outcome.notes] + results.failures():
        print(line)
    return results.passed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--no-small-disk", action="store_true", help="skip tests on a separate small file system")
    ap.add_argument("--arm64", action="store_true", help="64-bit ARM with four-byte game addresses")
    ap.add_argument("families", nargs="*", metavar="FAMILY")
    ap.add_argument("--jobs", type=int, default=6, help="families at once (6)")
    args = ap.parse_args()
    os.chdir(ROOT)
    import test_settings
    test_settings.own(ROOT / "build" / "port" / "runtime-root", rootless=())
    tests, log = load("runtime_test", "port/runtime/test.py"), []
    del tests.LINUX_TEST_RUNS["memory_test.cpp"]        # its other run writes x86 code and crashes in it
    tools.OUT = ROOT / "build" / "port" / ("runtime-arm64" if args.arm64 else "runtime-arm")
    tools.OUT.mkdir(parents=True, exist_ok=True)
    if args.no_small_disk:
        print("the separate small disk: left out by request")
        tools.small_disk = lambda: None

    chosen = [(name, test) for name, test in tests.FAMILIES
              if not args.families or Path(test).stem.removesuffix("_test") in args.families]
    levels = ["-O0", "-O2"] if not args.families or "msvc_runtime" in args.families else []
    unknown = set(args.families) - {"msvc_runtime"} - {Path(test).stem.removesuffix("_test") for _, test in chosen}
    if unknown:
        ap.error("unknown families: " + ", ".join(sorted(unknown)))
    if args.arm64:
        LEFT_OUT["linux/program_end_test.c"] = "a test in C has a main of its own, and so has low_memory.c"
    if not args.arm64 and not args.families:
        LEFT_OUT["memory_test.cpp"] = "qemu-arm accepts protection changes after unmap (run memory explicitly to check)"
    elif any(test == "memory_test.cpp" for _, test in chosen):
        print("memory: left out the dynamic code checks, which write and run x86 instructions")
    if any(test == "settings_file_test.cpp" for _, test in chosen):
        print("settings: left out the program that starts itself again, which a program in the emulator cannot")
        leave_out_second_starts()

    if not levels and all(test in LEFT_OUT for _, test in chosen):
        ap.error("no runnable family: " + ", ".join("%s (%s)" % (name, LEFT_OUT[test]) for name, test in chosen))
    arm = ArmTools(args.arm64, tools.OUT)
    tools.run = arm.run
    arm.common_objects(log)
    try:
        runtime = tests.build_runtime(log)
    except tools.BuildFailed as failed:
        sys.exit("runtime: %s" % failed)
    passed, wrong = 0, []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        families = {name: pool.submit(tests.run_family, name, test, runtime, log)
                    for name, test in chosen if test not in LEFT_OUT}
        for level, going in [(level, pool.submit(arm.console_runtime, level, log)) for level in levels]:
            count, problem = going.result()
            passed += count
            wrong += [level] if problem else []
            print("the console's C runtime at %s: %s" % (
                level, "FAILS, " + problem if problem else "passes, %d checks" % count))
        for name, test in chosen:
            if test in LEFT_OUT:
                print("%s: left out: %s" % (name, LEFT_OUT[test]))
                continue
            outcome = families[name].result()
            passed += report(name, outcome)
            wrong += [] if outcome.fine() else [name]
    (tools.OUT / "test.log").write_text("\n".join(log))
    print("on ARM: %d checks pass%s" % (passed, "; not every family does" if wrong else ""))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
