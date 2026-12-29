#!/usr/bin/env python3
"""Builds and runs an AArch64 test of calls between game code with four-byte pointers and native 64-bit C.

    python3 port/compat/not_x86/arm64_test.py

arm64.py builds arm64_test_game.cpp and the game's array_sort.cpp with four-byte pointers. They call native 64-bit C
and receive calls from it. The C side comprises arm64_test.c, port/compat/msvc_runtime.c and low_memory.c.
The last supplies the heap and stacks below 4 GB.

Before building the programs, check how the compiler rewrites calls and float returns.
Also check that the cache completion flags are volatile.

The programs test arguments in registers and on the stack, narrow values with extra bits set, records,
function pointers, variadic calls, constructors, threads and x86 results for shifts and float-to-integer conversions.

Build the game code at -O0 and -O2. Run each program directly on AArch64 or under qemu-aarch64 elsewhere.
No game data is needed. Exit with zero when all checks pass."""

import argparse
import os
import platform
import re
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import arm64
from link_arm import HERE, ROOT, load, source_tree, tool

OUT = ROOT / "build" / "port" / "arm64-test"
ENV = dict(os.environ, LC_ALL="C", LANG="C")


def run(cmd):
    done = subprocess.run([str(word) for word in cmd], cwd=ROOT, env=ENV, capture_output=True, text=True)
    if done.returncode:
        sys.exit("%s\n%s" % (" ".join(map(str, cmd))[:400], (done.stdout + done.stderr)[-3000:]))
    return done.stdout


def cache_flags(probe, settings):
    """Check that completion flags are volatile. The caches also read them outside the common wait."""
    for source, flag in (("cache_copy_requests", "s_cache_copy_globals::done"),
                         ("geometry_cache_blocks", "s_cache_block::done"),
                         ("animation_cache", "s_animation_cache_load::done"),
                         ("texture_cache_bitmaps", "s_texture_cache_entry::resident")):
        check = OUT / (source + ".cpp")
        check.write_text('#include "%s"\nstatic_assert(__is_volatile(decltype(%s)), "plain completion flag");\n'
                         % (ROOT / source_tree.path_of(source + ".cpp"), flag))
        run(probe.command(settings, str(check), OUT))


def check_call_rewrite():
    """Check how the compiler rewrites variadic calls with and without fixed parameters.
    In the saved assembly, check that malloc gets a zero-extended 32-bit size
    and that the load of the optional symbol's address reads all eight bytes.
    """
    # Removing the call modifier must preserve the first result's name for the second call.
    code = '''target datalayout = "e-p:32:32"
target triple = "thumbv7-pc-windows-msvc"
declare i32 @empty(...)
declare i32 @fixed(i32, ...)
declare ptr @malloc(i32)
@optional = extern_weak global i32
define i32 @test() {
  %nocall = notail call i32 (...) @empty()
  %value = tail call i32 (i32, ...) @fixed(i32 %nocall, i32 1, double 2.0)
  ret i32 %value
}
define ptr @allocate(i32 %size) {
  %p = call ptr @malloc(i32 %size)
  ret ptr %p
}
define ptr @address() {
  ret ptr @optional
}
'''
    converted = arm64.convert(code)
    assert "@port_values_empty(ptr noundef)" in converted
    assert "@port_values_fixed(i32, ptr noundef)" in converted
    assert "%nocall = call i32 (ptr)" in converted
    assert "%value = call i32 (i32, ptr)" in converted
    assembly = OUT / "calls.s"
    status, message = arm64.make_object(code, OUT / "calls.o", keep=assembly)
    if status:
        sys.exit(message)
    text = assembly.read_text()
    assert re.search(r"mov\s+w0, w0\s+bl?\s+malloc", text)
    assert re.search(r"ldr\s+x\d+, \[x\d+, :got_lo12:optional\]", text)


def check_musttail_return():
    """Check that only the function making the musttail call can return its result without widening it."""
    import console_floats
    code = '''declare float @"?called@@YAMM@Z"(float)
define float @"?relay@@YAMM@Z"(float %input) {
  %value = musttail call float @"?called@@YAMM@Z"(float %input)
  ret float %value
}
define float @"?same@@YAMM@Z"(float %value) {
  ret float %value
}
'''
    converted = console_floats.returned_as_doubles(code)
    assert 'musttail call double @"?called@@YAMM@Z"(float %input)\n  ret double %value' in converted
    assert "fpext float %value to double" in converted


def main():
    argparse.ArgumentParser(description=__doc__.split("\n")[0]).parse_args()
    os.chdir(ROOT)
    OUT.mkdir(parents=True, exist_ok=True)
    probe, answers = load("port_probe", "port/probe.py"), load("same_answers", HERE + "/same_answers.py")
    _, cc, link, start = answers.KINDS["arm64-32"]
    settings = probe.settings(target="arm64-32", cc="cdecl")

    check_call_rewrite()
    check_musttail_return()
    cache_flags(probe, settings)

    def linkable(obj):
        """Return a copy of the object with @ replaced by ~ in symbol names to avoid linker version syntax.
        Rename .init_array to game_starts so low_memory.c can run the constructors on a low stack."""
        names, pairs, new = run([tool("llvm-nm"), "-P", obj]), obj.with_suffix(".names"), obj.with_suffix(".linkable.o")
        pairs.write_text("".join("%s %s\n" % (name, name.replace("@", "~")) for name in
                                 sorted({line.split()[0] for line in names.splitlines()}) if "@" in name))
        run([tool("llvm-objcopy"), "--redefine-syms=%s" % pairs, "--rename-section=.init_array=game_starts", obj, new])
        return new

    c_command = ["clang"] + cc + ["-std=gnu11", "-O2", "-ffp-contract=off", "-w", "-c"]
    host_objects = []
    for source, more in ((HERE + "/arm64_test.c", ["-Dmain=port_low_main"]), (HERE + "/low_memory.c", []),
                         ("port/compat/msvc_runtime.c", [])):
        obj = OUT / (Path(source).stem + ".o")
        run(c_command + more + [source, "-o", obj])
        host_objects.append(linkable(obj))

    status = 0
    for level in ("0", "2"):
        game = []
        for source in (HERE + "/arm64_test_game.cpp", source_tree.path_of("array_sort.cpp")):
            obj = OUT / ("%s-O%s.o" % (Path(source).stem, level))
            cmd = [word for word in probe.command(settings, source, OUT) if word != "-fsyntax-only"]
            done = probe.arm_object(cmd[:-1] + ["-O" + level, cmd[-1]], obj, ENV)
            if done.returncode:
                sys.exit("%s:\n%s" % (source, done.stderr[-3000:]))
            game.append(linkable(obj))
        program = OUT / ("arm64-test-O" + level)
        run(["clang", cc[0]] + link + ["-no-pie", "-pthread", "-Wl,--wrap=pthread_create"]
            + host_objects + game + ["-lm", "-o", program])

        done = subprocess.run(([] if platform.machine() == "aarch64" else start) + [str(program)],
                              capture_output=True, text=True, timeout=120)
        lines = done.stdout.splitlines()
        print("the game's side at -O%s: %s" % (
            level,
            lines[-1] if lines and not done.returncode else
            "FAILS, status %d\n%s%s" % (
                done.returncode,
                "\n".join(line for line in lines if not line.startswith("ok")),
                done.stderr[-1500:])))
        status = status or done.returncode
    return 1 if status else 0


if __name__ == "__main__":
    sys.exit(main())
