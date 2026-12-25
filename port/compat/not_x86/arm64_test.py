#!/usr/bin/env python3
"""port/compat/not_x86/arm64_test.py: a small 64-bit ARM program of both kinds of code, and what they hand each other.

    python3 port/compat/not_x86/arm64_test.py

One side is the game's kind, with pointers of 4 bytes (arm64.py): arm64_test_game.cpp and a file of the game's source,
src/array_sort.cpp. The other is ordinary 64-bit C: arm64_test.c, the port's C runtime (port/compat/msvc_runtime.c) and
low_memory.c, which puts below 4 GB whatever the first side can point to. The program checks values of each kind in
registers and on the stack, narrow ones with other bits above them, records, functions through pointers, any number of
values, an object made before main, threads, and the answers a PC gives where C++ has none.

It runs at the optimiser's levels 0 and 2, in qemu-aarch64 where the processor is another. It needs what README.md beside
this file names, and no game data. The exit status is 0 when every check passes."""

import argparse
import importlib.util
import os
import platform
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = "port/compat/not_x86"
OUT = ROOT / "build" / "port" / "arm64-test"
ENV = dict(os.environ, LC_ALL="C", LANG="C")
sys.dont_write_bytecode = True


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(cmd):
    done = subprocess.run([str(word) for word in cmd], cwd=ROOT, env=ENV, capture_output=True, text=True)
    if done.returncode:
        sys.exit("%s\n%s" % (" ".join(map(str, cmd))[:400], (done.stdout + done.stderr)[-3000:]))
    return done.stdout


def cache_flags(probe, settings):
    """Each cache reads the worker's flag directly as well as through the common wait."""
    for source, flag in (("cache_copy_requests", "s_cache_copy_globals::done"),
                         ("geometry_cache_blocks", "s_cache_block::done"),
                         ("animation_cache", "s_animation_cache_load::done"),
                         ("texture_cache_bitmaps", "s_texture_cache_entry::resident")):
        check = OUT / (source + ".cpp")
        check.write_text('#include "src/%s.cpp"\nstatic_assert(__is_volatile(decltype(%s)), "plain completion flag");\n'
                         % (source, flag))
        run(probe.command(settings, str(check), OUT) + ["-I."])


def main():
    argparse.ArgumentParser(description=__doc__.split("\n")[0]).parse_args()
    os.chdir(ROOT)
    OUT.mkdir(parents=True, exist_ok=True)
    probe, answers = load("port_probe", "port/probe.py"), load("same_answers", HERE + "/same_answers.py")
    tool = load("link_arm", HERE + "/link_arm.py").tool
    _, cc, link, start = answers.KINDS["arm64-32"]
    settings = probe.settings(target="arm64-32", cc="cdecl")

    cache_flags(probe, settings)

    def linkable(obj):
        """a copy with ~ for @ in the names, which a linker takes for a version, and the functions that run before main
        where low_memory.c finds them"""
        names, pairs, new = run([tool("llvm-nm"), "-P", obj]), obj.with_suffix(".names"), obj.with_suffix(".linkable.o")
        pairs.write_text("".join("%s %s\n" % (name, name.replace("@", "~")) for name in
                                 sorted({line.split()[0] for line in names.splitlines()}) if "@" in name))
        run([tool("llvm-objcopy"), "--redefine-syms=%s" % pairs, "--rename-section=.init_array=game_starts", obj, new])
        return new

    c = ["clang"] + cc + ["-std=gnu11", "-O2", "-ffp-contract=off", "-w", "-c"]
    own = []
    for source, more in ((HERE + "/arm64_test.c", ["-Dmain=port_low_main"]), (HERE + "/low_memory.c", []),
                         ("port/compat/msvc_runtime.c", [])):
        obj = OUT / (Path(source).stem + ".o")
        run(c + more + [source, "-o", obj])
        own.append(linkable(obj))
    status = 0
    for level in ("0", "2"):
        game = []
        for source in (HERE + "/arm64_test_game.cpp", "src/array_sort.cpp"):
            obj = OUT / ("%s-O%s.o" % (Path(source).stem, level))
            cmd = [word for word in probe.command(settings, source, OUT) if word != "-fsyntax-only"]
            done = probe.arm_object(cmd[:-1] + ["-O" + level, cmd[-1]], obj, ENV)
            if done.returncode:
                sys.exit("%s:\n%s" % (source, done.stderr[-3000:]))
            game.append(linkable(obj))
        program = OUT / ("arm64-test-O" + level)
        run(["clang", cc[0]] + link + ["-no-pie", "-pthread", "-Wl,--wrap=pthread_create"] + own + game + ["-lm", "-o", program])
        done = subprocess.run(([] if platform.machine() == "aarch64" else start) + [str(program)], capture_output=True, text=True,
                              timeout=120)
        lines = done.stdout.splitlines()
        print("the game's side at -O%s: %s" % (level, lines[-1] if lines and not done.returncode else "FAILS, status %d\n%s%s" % (
            done.returncode, "\n".join(line for line in lines if not line.startswith("ok")), done.stderr[-1500:])))
        status = status or done.returncode
    return 1 if status else 0


if __name__ == "__main__":
    sys.exit(main())
