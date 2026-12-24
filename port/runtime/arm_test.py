#!/usr/bin/env python3
"""port/runtime/arm_test.py: the runtime's tests (port/runtime/test.py) as programs for ARM Linux.

    python3 port/runtime/arm_test.py [--arm64] [FAMILY...]      # clock_threads files ...: a test's file without _test.cpp

Each family is a game object, made as the whole game's are for ARM (port/probe.py's arm target), that calls the runtime's
C code: so they show that the two agree on how numbers, structures, text and functions go from one to the other. test.py
does the work; its compile and link commands are turned to ARM here, and each program is started through the emulator.
The family msvc_runtime is port/compat's own test of the console's C runtime.

Left out, with the reason: LEFT_OUT. Needs what port/compat/not_x86/README.md names. The exit status is 0 when every
family passes."""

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
LEFT_OUT = {
    "sse_fixup_test.cpp": "the PC's vector moves",
    "places_test.cpp": "it starts itself again, which a program in the emulator cannot",
    "log_test.cpp": "it ends in a crash, whose last line is then the emulator's own",
    "player_test.cpp": "it looks at how a PC's desktop starts a program",
}


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--no-small-disk", action="store_true", help="skip tests on a separate small file system")
    ap.add_argument("--arm64", action="store_true", help="64-bit ARM with four-byte game addresses")
    ap.add_argument("families", nargs="*", metavar="FAMILY")
    ap.add_argument("--jobs", type=int, default=6, help="families at once (6)")
    args = ap.parse_args()
    os.chdir(ROOT)
    OUT = ROOT / "build" / "port" / ("runtime-arm64" if args.arm64 else "runtime-arm")
    sys.path[:0] = [str(ROOT / "port"), str(ROOT / "port" / "runtime")]
    import test_settings
    test_settings.own(ROOT / "build" / "port" / "runtime-root", rootless=())
    tests, x86 = load("runtime_test", "port/runtime/test.py"), load("x86_in_c_test", "port/compat/x86_in_c_test.py")
    arm_link = load("link_arm", "port/compat/not_x86/link_arm.py")
    probe, plain = tests.load_probe(), tests.run
    target, cc = "arm", x86.ARM_CC
    if args.arm64:
        target, cc, link, start = load("answers", "port/compat/not_x86/same_answers.py").KINDS["arm64-32"]
    else:
        start = x86.arm_run()
    OUT.mkdir(parents=True, exist_ok=True)
    tests.OUT = OUT
    settings = argparse.Namespace(compiler="clang", target=target, std="gnu++11", cc="cdecl", compat="port/compat",
                                  platform="port/platform", host_dirs=[], game_build=True, no_game_build=False)

    def renamed(obj):
        """a copy of the object with ~ for @ in its names: a linker takes what follows @@ for a version, and two
        functions of one name and other parameters would become one"""
        text = subprocess.run([arm_link.tool("llvm-nm"), "-P", obj], capture_output=True, text=True).stdout
        names = sorted({line.split()[0] for line in text.splitlines() if "@" in line.split()[0]})
        # A game's constructor list has four-byte entries. Keep native lists for libc.
        game = obj in game_objects
        if not names and not (args.arm64 and game):
            return obj
        copy, pairs = obj[:-2] + ".%d.renamed.o" % threading.get_ident(), obj[:-2] + ".%d.names" % threading.get_ident()
        Path(pairs).write_text("".join("%s %s\n" % (name, name.replace("@", "~")) for name in names))
        flags = arm_link.GAME_COPY if args.arm64 and game else []
        subprocess.run([arm_link.tool("llvm-objcopy"), "--redefine-syms=" + pairs] + flags + [obj, copy], check=True)
        Path(pairs).unlink()
        return copy

    game_objects = set()

    def run(cmd, log, **more):
        cmd = [str(word) for word in cmd]
        # (ahead of clang a PC's game object has port/compat/float_unit.py)
        at = [i for i, word in enumerate(cmd[:4]) if word in ("clang", "clang++")]
        if not at:
            return plain(cmd, log, **more)
        cmd = cmd[at[0]:]
        if any("windows-msvc-elf" in word for word in cmd):
            # a game object: the two steps of port/probe.py, with the defines that the test adds
            source, obj = cmd[cmd.index("-c") + 1], cmd[cmd.index("-o") + 1]
            game_objects.add(obj)
            own = [word for word in probe.command(settings, source, OUT) if word != "-fsyntax-only"]
            words = own[:-1] + [word for word in cmd if word.startswith("-D") and word not in own] + ["-O1", own[-1]]
            done = probe.arm_object(words, Path(obj), dict(os.environ, LC_ALL="C"))
            log.append("$ %s\n%s" % (" ".join(words), done.stderr))
            return done
        links = "-c" not in cmd
        if links:
            if args.arm64:
                if not any("msvc_runtime.o" in word or ".library.o" in word for word in cmd):
                    cmd.append(str(OUT / "msvc_runtime.o"))
                if Path(cmd[cmd.index("-o") + 1]).name == "gamepad_test":
                    cmd += ["-Wl,--wrap=stat64", "port/compat/not_x86/gamepad_test_host.c"]
                cmd += [str(OUT / "low_memory.o"), str(OUT / "host_test.o"), "-Wl,--wrap=pthread_create", "-lgcc_s"] + link
            cmd = [renamed(word) if word.endswith(".o") else word for word in cmd]
        words = [word for word in cmd[1:] if not word.startswith("--target") and
                 word not in ("-m32", "-msse2", "-mfpmath=sse", "-mstackrealign")]
        arm = [word for word in cc if links or not word.startswith("-fuse-ld")]
        done = plain([cmd[0]] + arm + ["-ffp-contract=off", "-Wno-ignored-attributes", "-Iport/compat/not_x86"] + words,
                     log, **more)
        for word in cmd:
            if word.endswith(".renamed.o"):
                Path(word).unlink(missing_ok=True)
        if links and done.returncode == 0:
            program = os.path.abspath(cmd[cmd.index("-o") + 1])
            os.replace(program, program + ".arm")
            Path(program).write_text("#!/bin/sh\nexec %s \"%s.arm\" \"$@\"\n" % (" ".join(start), program))
            os.chmod(program, 0o755)
        return done

    tests.run = run
    log = []
    if args.arm64:
        for source in ("compat/msvc_runtime", "compat/not_x86/low_memory", "compat/not_x86/host_test"):
            obj = OUT / (Path(source).name + ".o")
            done = run(["clang", "-O2", "-c", "port/" + source + ".c", "-o", obj], log)
            if done.returncode:
                sys.exit(done.stderr)
    if args.no_small_disk:
        print("the separate small disk: left out by request")
        tests.small_disk = lambda: None
    good, objects = tests.build_runtime(log)
    if not good:
        (OUT / "test.log").write_text("\n".join(log))
        return 1

    def c_runtime(level):
        """port/compat's own test of the console's C runtime, as a game object: casts, moves of vectors at any address,
        the text and the number calls. At -O0 every cast is made at run time; at -O2 the compiler joins moves."""
        test, stem = "port/compat/msvc_runtime_test.cpp", str(OUT / ("msvc_runtime_test" + level))
        words = [word for word in probe.command(settings, test, OUT) if word != "-fsyntax-only"]
        game_objects.add(stem + ".o")
        done = probe.arm_object(words[:-1] + [level, words[-1]], Path(stem + ".o"), dict(os.environ, LC_ALL="C"))
        if done.returncode == 0:
            done = run(["clang", "-std=c99", "-O1", "-c", "port/compat/msvc_runtime.c", "-o", stem + ".library.o"], log)
        if done.returncode == 0:
            done = run(["clang++", "-no-pie", "-o", stem, stem + ".o", stem + ".library.o", "-lpthread", "-lm"], log)
        if done.returncode:
            return 0, "does not build:\n" + done.stderr[-600:]
        done = subprocess.run([stem], capture_output=True, text=True, timeout=120)
        log.append(done.stdout + done.stderr)
        last = re.search(r"(\d+) of (\d+) runtime checks pass", done.stdout)
        if last and done.returncode == 0:
            return int(last.group(1)), ""
        return 0, "status %d\n%s" % (done.returncode, "\n".join(done.stdout.splitlines()[-6:]))

    chosen = [(name, test) for name, test in tests.FAMILIES if test and test.endswith(".cpp") and
              (not args.families or test.replace("_test.cpp", "") in args.families)]
    levels = ["-O0", "-O2"] if not args.families or "msvc_runtime" in args.families else []
    if not chosen and not levels:
        ap.error("no such family")
    if not args.arm64 and not args.families:
        LEFT_OUT["memory_test.cpp"] = "qemu-arm accepts protection changes after unmap (run memory explicitly to check)"
    elif any(test == "memory_test.cpp" for _, test in chosen):
        print("memory: left out the dynamic code checks, which write and run x86 instructions")
    status, passed = 0, 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        going = [(name, test, None if test in LEFT_OUT else pool.submit(tests.run_family, name, test, objects, log))
                 for name, test in chosen]
        for level, family in [(level, pool.submit(c_runtime, level)) for level in levels]:
            count, wrong = family.result()
            passed += count
            print("the console's C runtime at %s: %s" % (level, wrong and "FAILS, " + wrong or "passes, %d checks" % count))
            status = status or (1 if wrong else 0)
        for name, test, family in going:
            if family is None:
                print("%s: left out: %s" % (name, LEFT_OUT[test]))
                continue
            result = family.result()
            checks = [(call, state, what) for call, found in (result or {}).get("calls", {}).items() for state, what in found]
            bad = [(call, what) for call, state, what in checks if state == "FAIL"]
            fine = bool(result) and result["built"] and not bad and result["done"] and not result["status"]
            passed += sum(state == "PASS" for _, state, _ in checks)
            print("%s: %s, %d checks%s" % (name, "passes" if fine else "FAILS", len(checks), "" if fine or not result or
                                           bad else " (built %s, status %s)" % (result["built"], result.get("status"))))
            for note in (result or {}).get("notes", []):
                print("  " + note)
            for call, what in bad:
                print("  FAIL %s: %s" % (call, what))
            status = status or (0 if fine else 1)
    (OUT / "test.log").write_text("\n".join(log))
    print("on ARM: %d checks pass%s" % (passed, "" if status == 0 else "; not every family does"))
    return status


if __name__ == "__main__":
    sys.exit(main())
