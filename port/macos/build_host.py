#!/usr/bin/env python3
"""port/macos/build_host.py: builds the loader that runs the game image on the Mac (build/port/macos/loader).
It compiles the Mac's own calls and the port's C files. Where these files use the game's addresses,
pass/host_bias.cpp moves those addresses into the loader's memory window. Mac addresses stay unchanged.
After link_game.py, it uses build/port/macos/stand_ins.txt to build the table of names the Mac supplies, including libm's.

    --silent   for tests: build/port/macos/loader-silent, whose sound output can reach only the stand-in for Apple's
               audio calls (sound/coreaudio_stand_in.c). Only the normal loader links the real audio frameworks."""

import concurrent.futures
import os
import re
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "port"))
from linker.common import load_file  # noqa: E402

LLVM = "/opt/homebrew/opt/llvm@22/bin/"
# port/runtime/memory.c, player.c and the files for other systems are not built (host/ has what is needed of them);
# the library's blocks, checksum, encode and pages are part of the image
LEFT_OUT = re.compile(r"windows|alsa\.c|pulse\.c|evdev|older_linux|arm_faults|sse_fixup|window_system|runtime/memory|runtime/code_memory|runtime/places_linux|sound/android|"
                      r"runtime/player|"
                      r"library/(blocks|checksum|encode|pages)|online/(online_host|voice_)")
# libm: the same rules on both sides, and no addresses
MATH = "acos asin atan atan2 cos exp fmod log log10 pow sin sqrt tan".split()

# llvm-nm reports local and global names in the image, but only exported code and data for the host table.
IMAGE_DEFINITIONS = "BbDdRrGgSsTtWwVv"
HOST_DEFINITIONS = "TDS"


def port_files():
    """Select the shared C files that run in the Mac loader."""
    link = load_file(ROOT / "port/link.py", "port_link")
    return [str(f) for f in link.port_link_files() if str(f).endswith(".c") and not LEFT_OUT.search(str(f))]


def flags_for(source):
    """Return the extra compiler flags a port source needs."""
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
    """Return standard output or stop with the end of the command's diagnostics."""
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    if done.returncode:
        sys.exit("build_host.py: %s failed:\n%s" % (command[0], done.stderr[-4000:]))
    return done.stdout


def build_host_pass(out):
    """Build the LLVM pass that moves game addresses into the loader's window."""
    plugin = out / "host_bias.dylib"
    flags = run([LLVM + "llvm-config", "--cxxflags"]).split()
    run([LLVM + "clang++"] + flags + ["-shared", "-fPIC", "-undefined", "dynamic_lookup",
                                      "port/macos/pass/host_bias.cpp", "-o", plugin])
    return "-fpass-plugin=" + str(plugin)


def compiler_command():
    """Return the compiler and flags common to every loader source."""
    sdk = run(["xcrun", "--show-sdk-path"]).strip()
    return [LLVM + "clang", "-isysroot", sdk, "-std=gnu11", "-O3", "-g", "-w", "-D_DARWIN_C_SOURCE",
            "-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-fno-strict-return"]


def write_image_variables(out, stand_ins):
    """Tell the pass where to find the image's C++ symbols, excluding calls back into the loader."""
    variables = out / "image_variables.txt"
    symbols = run([LLVM + "llvm-nm", "-P", "--no-demangle", out / "game.elf"])
    addresses = []
    for line in symbols.splitlines():
        words = line.split()
        if len(words) < 3:
            continue
        name, kind, address = words[:3]
        if name.startswith("?") and kind in IMAGE_DEFINITIONS and name not in stand_ins:
            addresses.append("%s %d\n" % (name, int(address, 16)))
    variables.write_text("".join(addresses))
    os.environ["HALO2_HOST_IMAGE_VARIABLES"] = str(variables)


def compile_sources(out, obj, base, plugin, silent):
    """Compile the loader and return its objects, audio link flags and names reported by the pass."""
    ported = base + ["-DPORT_LOW_LINK", "-ffp-contract=off", "-fsigned-char", "-Iport/platform", "-Iport/runtime",
                     "-Iport/compat/not_x86", "-Iport/macos/host", "-include", "port/compat/not_x86/x86_names.h",
                     "-include", "port/macos/host/compat.h", plugin]

    def compile_one(job):
        """Compile one source and collect warnings about calls with stack arguments."""
        source, name, command = job
        done = subprocess.run([str(c) for c in command + ["-c", source, "-o", obj / name]], capture_output=True, text=True)
        if done.returncode:
            sys.exit("build_host.py: %s:\n%s" % (source, done.stderr[-3000:]))
        return obj / name, re.findall(r"^many-arguments (\S+)", done.stderr, re.M)

    jobs = [(f, f.replace("/", "__")[:-2] + ".o", ported + flags_for(f)) for f in port_files()]
    # The host wrappers need the pass but must call the system functions that compat.h renames.
    plugged = base + [plugin, "-Iport/macos/host"]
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
    objects, possible_stack_calls = [], set()
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for path, names in pool.map(compile_one, jobs):
            objects.append(path)
            possible_stack_calls.update(names)
    return objects, audio, possible_stack_calls


def resolve_names(objects, stand_ins):
    """Match names in image order, preferring host_ wrappers to direct and underscored names."""
    defined = {}
    for line in run([LLVM + "llvm-nm", "-g", "--defined-only", "--no-demangle", "-P"] + objects).splitlines():
        words = line.split()
        if len(words) > 1 and words[1] in HOST_DEFINITIONS:
            # the image has ~ where the symbols have @
            defined[words[0].replace("@", "~")] = words[0]
    table = []
    for name in stand_ins:
        for raw in ("_host_" + name, name, "_" + name):
            if raw in defined:
                table.append((name, defined[raw]))
                break
        else:
            if name in MATH:
                table.append((name, "_" + name))
    return table


def build_host_table(obj, base, table):
    """Write and compile the loader's table of names and Mac function addresses."""
    text = ['#include "table.h"']
    for i, (_, raw) in enumerate(table):
        text.append('extern void f%d(void) __asm__("%s");' % (i, raw))
    text.append("const struct host_function host_functions[] = {")
    for i, (name, _) in enumerate(table):
        text.append('    {"%s", (void *)f%d},' % (name, i))
    text += ["    {0, 0},", "};"]
    (obj / "table.c").write_text("\n".join(text) + "\n")
    run(base + ["-Iport/macos/host", "-c", obj / "table.c", "-o", obj / "table.o"])
    return obj / "table.o"


def link_loader(loader, base, objects, audio):
    """Link the loader or report the unresolved names in linker order."""
    # The game side of waits_game.cpp stays off until the host can call it in the image.
    command = base + objects + ["-Wl,-U,_port_host_fopen", "-Wl,-U,_port_startup_values_missing",
                                "-Wl,-U,_sound_game_update_waiting", "-framework", "CoreFoundation",
                                *audio, "-o", loader]
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    if done.returncode:
        print("the program does not link; names it lacks:")
        print(" ".join(re.findall(r'"(\S+)", referenced from', done.stderr)) or done.stderr[-3000:])
        sys.exit(1)


def main():
    """Build the loader and report which requested names and calling conventions need attention."""
    os.chdir(ROOT)
    out = ROOT / "build/port/macos"
    silent = "--silent" in sys.argv[1:]
    obj = out / ("host-silent" if silent else "host")
    obj.mkdir(parents=True, exist_ok=True)

    plugin = build_host_pass(out)
    base = compiler_command()
    stand_ins = (out / "stand_ins.txt").read_text().split()
    requested = set(stand_ins)
    write_image_variables(out, requested)
    objects, audio, possible_stack_calls = compile_sources(out, obj, base, plugin, silent)
    table = resolve_names(objects, stand_ins)
    objects.append(build_host_table(obj, base, table))
    link_loader(out / ("loader-silent" if silent else "loader"), base, objects, audio)

    lacking = sorted(requested - {name for name, _ in table})
    (out / "lacking.txt").write_text("\n".join(lacking) + "\n")
    handed = {raw.lstrip("_") for _, raw in table}
    print("%d Mac functions handed to the image, %d names still lacking" % (len(table), len(lacking)))
    reported = sorted(n for n in possible_stack_calls if n.lstrip("\1_") in handed)
    print("with more than eight arguments:", " ".join(reported) or "none")


if __name__ == "__main__":
    main()
