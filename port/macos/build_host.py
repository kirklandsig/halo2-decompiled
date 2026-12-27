#!/usr/bin/env python3
"""port/macos/build_host.py: builds the loader that runs the game image on the Mac (build/port/macos/loader).
It compiles the Mac's own calls and the port's C files. Where these files use the game's addresses,
pass/host_bias.cpp moves those addresses into the loader's memory window. Mac addresses stay unchanged.
After link_game.py, it uses build/port/macos/stand_ins.txt to build the table of names the Mac supplies, including libm's.

    --silent   for tests: build/port/macos/loader-silent, whose sound output can reach only the stand-in for Apple's
               audio calls (sound/coreaudio_stand_in.c). Only the normal loader links the real audio frameworks."""

import concurrent.futures
import importlib.util
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LLVM = "/opt/homebrew/opt/llvm@22/bin/"
# port/runtime/memory.c, player.c and the files for other systems are not built (host/ has what is needed of them);
# the library's blocks, checksum, encode and pages are part of the image
LEFT_OUT = re.compile(r"windows|alsa\.c|pulse\.c|evdev|older_linux|arm_faults|sse_fixup|window_system|runtime/memory|runtime/code_memory|runtime/places_linux|sound/android|"
                      r"runtime/player|"
                      r"library/(blocks|checksum|encode|pages)|online/(online_host|voice_)")
# libm: the same rules on both sides, and no addresses
MATH = "acos asin atan atan2 cos exp fmod log log10 pow sin sqrt tan".split()
def port_files():
    spec = importlib.util.spec_from_file_location("port_link", ROOT / "port/link.py")
    link = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(link)
    return [str(f) for f in link.port_link_files() if str(f).endswith(".c") and not LEFT_OUT.search(str(f))]


def flags_for(source):
    more = []
    if source.startswith("port/online/"):
        more.append("-DPORT_ONLINE_NATIVE")
    if source.startswith(("port/sound/", "port/library/")):
        more.append("-fms-extensions")
    if source.startswith("port/sound/"):
        more += ["-Ibuild/port"]
    if source.endswith("msvc_runtime.c"):
        more.append("-D__ELF__=1")  # its functions for an ELF host's game
    return more


def run(command):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    if done.returncode:
        sys.exit("build_host.py: %s failed:\n%s" % (command[0], done.stderr[-4000:]))
    return done.stdout


def main():
    os.chdir(ROOT)
    out = ROOT / "build/port/macos"
    silent = "--silent" in sys.argv[1:]
    obj = out / ("host-silent" if silent else "host")
    obj.mkdir(parents=True, exist_ok=True)
    plugin = out / "host_bias.dylib"
    flags = run([LLVM + "llvm-config", "--cxxflags"]).split()
    run([LLVM + "clang++"] + flags + ["-shared", "-fPIC", "-undefined", "dynamic_lookup",
                                      "port/macos/pass/host_bias.cpp", "-o", plugin])
    sdk = run(["xcrun", "--show-sdk-path"]).strip()
    base = [LLVM + "clang", "-isysroot", sdk, "-std=gnu11", "-O3", "-g", "-w", "-D_DARWIN_C_SOURCE",
            "-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-fno-strict-return"]
    ported = base + ["-DPORT_LOW_LINK", "-ffp-contract=off", "-fsigned-char", "-Iport/platform", "-Iport/runtime",
                     "-Iport/compat/not_x86", "-Iport/macos/host", "-include", "port/compat/not_x86/x86_names.h",
                     "-include", "port/macos/host/compat.h", "-fpass-plugin=" + str(plugin)]
    many = []
    # the image's C++ names, for the port's C that reads or calls them by name (pass/host_bias.cpp). Not the stand-ins:
    # those lead back to the Mac's own
    variables = out / "image_variables.txt"
    stand_ins = set((out / "stand_ins.txt").read_text().split())
    variables.write_text("".join("%s %d\n" % (w[0], int(w[2], 16)) for w in
                                 (line.split() for line in run([LLVM + "llvm-nm", "-P", "--no-demangle",
                                                                out / "game.elf"]).splitlines())
                                 if len(w) > 2 and w[0].startswith("?") and w[1] in "BbDdRrGgSsTtWwVv" and
                                 w[0] not in stand_ins))
    os.environ["HALO2_HOST_IMAGE_VARIABLES"] = str(variables)

    def compile_one(job):
        source, name, command = job
        done = subprocess.run([str(c) for c in command + ["-c", source, "-o", obj / name]], capture_output=True, text=True)
        if done.returncode:
            sys.exit("build_host.py: %s:\n%s" % (source, done.stderr[-3000:]))
        many.extend(re.findall(r"^many-arguments (\S+)", done.stderr, re.M))
        return obj / name

    jobs = [(f, f.replace("/", "__")[:-2] + ".o", ported + flags_for(f)) for f in port_files()]
    # compat.c carries the game's addresses to the system, so the pass, without the header that would rename it into itself
    plugged = base + ["-fpass-plugin=" + str(plugin), "-Iport/macos/host"]
    for source in sorted(Path("port/macos/host").glob("*.c")) + [Path("port/macos/loader/loader.c")]:
        if source.name != "table.c":
            jobs.append((str(source), source.stem + ".o",
                         plugged if source.name in ("compat.c", "crt.c", "net_off.c") else base))
    # the sound output: Apple's headers, and no address of the game's reaches it, so neither the pass nor compat.h
    output, audio = [], ["-framework", "AudioToolbox", "-framework", "CoreAudio"]
    if silent:
        stand_in = out / "coreaudio_stand_in.dylib"
        run(base + ["-dynamiclib", "port/macos/sound/coreaudio_stand_in.c", "-o", stand_in])
        output, audio = ['-DPORT_COREAUDIO_STAND_IN="%s"' % stand_in], []
    jobs.append(("port/macos/sound/coreaudio.c", "coreaudio.o", base + output))
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        objects = list(pool.map(compile_one, jobs))

    # try host_ first, then the game's name as it is, then with the Mac's leading underscore
    defined = {}
    for line in run([LLVM + "llvm-nm", "-g", "--defined-only", "--no-demangle", "-P"] + objects).splitlines():
        words = line.split()
        if len(words) > 1 and words[1] in "TDS":
            # the image has ~ where the symbols have @
            defined[words[0].replace("@", "~")] = words[0]
    table = []
    for name in (out / "stand_ins.txt").read_text().split():
        for raw in ("_host_" + name, name, "_" + name):
            if raw in defined:
                table.append((name, defined[raw]))
                break
        else:
            if name in MATH:
                table.append((name, "_" + name))
    text = ['#include "table.h"'] + ['extern void f%d(void) __asm__("%s");' % (i, raw) for i, (_, raw) in enumerate(table)]
    text += ["const struct host_function host_functions[] = {"] + \
        ['    {"%s", (void *)f%d},' % (name, i) for i, (name, _) in enumerate(table)] + ["    {0, 0},", "};"]
    (obj / "table.c").write_text("\n".join(text) + "\n")
    run(base + ["-Iport/macos/host", "-c", obj / "table.c", "-o", obj / "table.o"])
    done = subprocess.run([str(c) for c in base + objects + [obj / "table.o", "-Wl,-U,_port_host_fopen", "-Wl,-U,_port_startup_values_missing",
                                                  # the game's own side (waits_game.cpp): off until the host can
                                                  # call it there
                                                  "-Wl,-U,_sound_game_update_waiting",
                                                  "-framework", "CoreFoundation", *audio, "-o", out / ("loader-silent" if silent else "loader")]],
                          capture_output=True, text=True)
    if done.returncode:
        print("the program does not link; names it lacks:")
        print(" ".join(re.findall(r'"(\S+)", referenced from', done.stderr)) or done.stderr[-3000:])
        sys.exit(1)
    lacking = sorted(set((out / "stand_ins.txt").read_text().split()) - {name for name, _ in table})
    (out / "lacking.txt").write_text("\n".join(lacking) + "\n")
    handed = {raw.lstrip("_") for _, raw in table}
    print("%d Mac functions handed to the image, %d names still lacking" % (len(table), len(lacking)))
    print("with more than eight arguments:", " ".join(sorted(n for n in set(many) if n.lstrip("\1_") in handed)) or "none")


if __name__ == "__main__":
    main()
