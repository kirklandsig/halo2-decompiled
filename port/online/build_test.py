#!/usr/bin/env python3
"""port/online/build_test.py: build the offline stand-ins
(online_offline.cpp) and their test (online_offline_test.cpp) as game files
are built, link them with the host's C library, run the test, and list the
names the stand-ins define. With --native, build the native networking too
(NATIVE_GAME_SIDE as game files, and the host side's files; all with
PORT_ONLINE_NATIVE), and run both
tests: the offline one checks that every family not yet native still
answers offline, and online_native_test.cpp drives the native families on
the loopback interface. The native programs link the runtime's file with
the fault calls too (RUNTIME_FAULTS: the sound headset's threads ask it
for their alternate signal stack), and the native test is then run twice
more, each time with one of the headset's two threads made to run its
stack out (the test's stand-in for the sound library does it): the run
must write the runtime's line for a stack overflow on a thread that is not
the main one, and then end by the fault itself. That is a POSIX host's
part: a Windows program has the call from the runtime's host layer, whose
thread start keeps the room for the start-up's crash report.

The compile command is port/probe.py's command() (object code at -O1 in
place of the syntax check), so the stand-ins see the same compiler layer and
platform headers as every game file. Without a port/probe.py in the tree, it
falls back to a GCC command like the probe's.

Usage, from any directory:

    python3 port/online/build_test.py                     # the port's compiler: clang, msvc-elf,
                                                          #   gnu++11, __fastcall default
    python3 port/online/build_test.py --cc cdecl --std gnu++98
    python3 port/online/build_test.py --compiler gcc      # GCC, the probe's own command
    python3 port/online/build_test.py --tree DIR          # port/probe.py and the layers of
                                                          #   another checkout (a scratch tree)
    python3 port/online/build_test.py --native            # the native families as well

What it writes under <tree>/build/port/<tag>/ (default tag: online-test,
online-test-native or online-test-windows, with the compiler or the
Windows C library after it when that is not the default one, so that two
kinds can be built in one tree at the same time): the objects, the test
programs, build.log (every command and its output) and defined.txt (the
external names the game-side objects define, as the linker sees them:
online_offline.o, and with --native the native files'; native-defined.txt
lists the native ones' alone). Exit status: 0 when every step succeeds
and every check passes.

With --windows (and clang) the native families are built as a Windows
program instead: the game-side files for the probe's msvc target, the host
files as port/link.py's Windows image builds them (the probe's
WINDOWS_PORT_CC, and over the runtime's stand-in headers when a C or POSIX
header is missing), with the runtime's host layer and the port's Windows
start-up, linked by lld-link against import libraries made from the export
lists of a folder of 32-bit Windows DLLs (--windows-dlls, by default a Wine
installation's). The test's stand-in for the sound library is built as a
DLL beside the programs. The link map must show every name the game side
shares with a system DLL defined by the port's own object, and none
imported. With --wine both tests then run under Wine, in a prefix that
needs no update (the probe's wine_ready(); nothing here starts or stops a
Wine service). Output: <tag>/windows/.

    python3 port/online/build_test.py --windows           # build and link
    python3 port/online/build_test.py --windows --wine    # and run both tests under Wine
    python3 port/online/build_test.py --windows --wine --windows-library ucrtbase

With --native it also checks the name rule between the two sides (README,
"On Windows"): no host object may refer to a name the game side defines
with C linkage (the standard-call names the game's objects reference, such
as the socket start-up, clean-up, last error, close and control calls). A
host object that did would get the port's own function instead of the
host's, and on Windows would pull the system library's function of the
same name into the link beside the port's. host-names.txt lists what each
host object refers to.
"""
import argparse
import importlib.util
import os
import re
import signal
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.dirname(HERE))
import test_settings  # noqa: E402  (port/test_settings.py)
SOURCES = ("online_offline.cpp", "online_offline_test.cpp")
# the native families' game side (online_native.h)
NATIVE_GAME_SIDE = ("online_native.cpp", "online_machines.cpp", "online_sockets.cpp", "online_probes.cpp",
                    "online_accounts.cpp", "voice_engine.cpp")
NATIVE_SOURCES = ("online_offline.cpp",) + NATIVE_GAME_SIDE + ("online_offline_test.cpp", "online_native_test.cpp")
# both hosts' parts are built on every host: the one that is not this
# host's is an empty object
# (voice_speakers_test_stand_in.c stands in for the sound device's voice
# source, which these programs do not link; port/link.py leaves it out)
HOST_SOURCES = ("online_host.c", "online_host_posix.c", "online_host_windows.c", "voice_headset.c", "voice_codec.c",
                "voice_sound.c", "voice_sound_posix.c", "voice_sound_windows.c", "voice_speakers_test_stand_in.c", "online_native_test_host.c")
PORT_HOST_SOURCES = HOST_SOURCES[:-1]
# --windows: what a real Windows PC does and Wine does not show, a program
# of its own over the host's parts
WINDOWS_TEST_SOURCE = "online_windows_test.c"
# the sound headset's test runs with this library in front of the host's
SERVER_SOURCE = "online_native_test_server.c"
SERVER_LIBRARY = "libpulse-simple.so.0"
NATIVE_FLAG = "-DPORT_ONLINE_NATIVE"

# The runtime's file with the fault calls on a POSIX host (its fix-up of
# aligned SSE moves and port_host_fault_stack; read, not changed), which
# the native programs link since voice_sound.c's threads call it;
# it needs the C library and the threads' only. On Windows the call
# is the host layer's (WINDOWS_HOST_LAYER below).
RUNTIME_FAULTS = "port/runtime/sse_fixup.c"
# the stand-in sound library's setting that runs a stream's thread's stack
# out (online_native_test_server.c), its two kinds, and the runtime's line
# for it (port/runtime/sse_fixup.c; the thread's stack kept by its call)
OVERFLOW_SETTING = "PORT_TEST_SERVER_OVERFLOW"
OVERFLOW_KINDS = (("recording", "the microphone's thread"), ("playing", "the earpiece's thread"))
# the two sound files such a run leaves (it ends before it deletes them)
OVERFLOW_FILES = ("voice-overflow-spoken.wav", "voice-overflow-played.raw")
OVERFLOW_LINE_RE = re.compile(
    r"^port runtime: stack overflow on thread \d+ \(not the main thread\): at 0x[0-9a-f]{8}, "
    r"address 0x[0-9a-f]{8}, stack pointer 0x[0-9a-f]{8}; the thread's stack 0x[0-9a-f]{8} to 0x[0-9a-f]{8} "
    r"\((\d+) KB\), the address (\d+) bytes below its bottom; callers", re.M)

# --windows: the test's stand-in for the system's multimedia library, a DLL
# beside the test, and the system's name for each call it exports
WINDOWS_WAVE_LIBRARY = "port_test_wave.dll"
WINDOWS_WAVE_EXPORTS = {
    "waveInOpen": "_port_test_wave_in_open@24", "waveInPrepareHeader": "_port_test_wave_in_prepare@12",
    "waveInAddBuffer": "_port_test_wave_in_add@12", "waveInStart": "_port_test_wave_in_start@4",
    "waveInReset": "_port_test_wave_in_reset@4", "waveInUnprepareHeader": "_port_test_wave_in_unprepare@12",
    "waveInClose": "_port_test_wave_in_close@4", "waveOutOpen": "_port_test_wave_out_open@24",
    "waveOutPrepareHeader": "_port_test_wave_out_prepare@12", "waveOutWrite": "_port_test_wave_out_write@12",
    "waveOutReset": "_port_test_wave_out_reset@4", "waveOutUnprepareHeader": "_port_test_wave_out_unprepare@12",
    "waveOutClose": "_port_test_wave_out_close@4",
    # the sound device's output's pause and restart (for the game test's
    # --host-sound, where this library serves the output too)
    "waveOutPause": "_port_test_wave_out_pause@4", "waveOutRestart": "_port_test_wave_out_restart@4",
}
# the runtime's host layer, which gives the host files C's and POSIX's names
# on Windows (read, not changed)
WINDOWS_HOST_LAYER = "port/runtime/host_windows.c"
# how long a test may run under Wine before the port's start-up ends it
WINDOWS_SECONDS = 600

# The command this folder's host code (the *.c files) is built with: the
# host's own 32-bit ABI, and the stack realigned on entry, since the game's
# code keeps it 4-byte aligned and the host's code may assume 16 (as the
# port's runtime is built). Floating point in SSE2 registers: the i686
# target's default processor has no SSE, so without -msse2 -mfpmath=sse the
# voice codec's and the speakers' float math is x87 code; the port's link
# builds every port C file on Linux this way, and the Windows build's
# command names SSE2 already. Without PORT_ONLINE_NATIVE the files are
# empty. A literal list: the port's link reads it (port/link.py,
# folder_c_command), and GCC's command below takes the same flags.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign",
              "-msse2", "-mfpmath=sse", "-Wall", "-Wextra"]
GCC_HOST_CC = ["gcc", "-m32"] + RUNTIME_CC[2:]

# The probe's GCC command as the round prompts give it, for a tree without
# port/probe.py.
FALLBACK_GCC = ["g++", "-m32", "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
                "-fms-extensions", "-fshort-wchar", "-malign-double", "-fpermissive",
                "-w", "-fmax-errors=50", "-include", "port/compat/msvc.h",
                "-Iport/compat", "-Iport/platform", "-Iinclude", "-Ibuild/port/shim"]


def load_probe(tree):
    path = os.path.join(tree, "port", "probe.py")
    if not os.path.exists(path):
        return None
    spec = importlib.util.spec_from_file_location("port_probe", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def compile_command(probe, args, src):
    """The probe's command for src, turned from a syntax check into an
    object build."""
    if probe is None:
        if args.compiler != "gcc":
            sys.exit("this tree has no port/probe.py; only --compiler gcc has a fallback command")
        cmd = list(FALLBACK_GCC) + [src]
        if args.std:
            cmd = [("-std=" + args.std) if c.startswith("-std=") else c for c in cmd]
    else:
        ns = argparse.Namespace(compiler=args.compiler, target=args.target, std=args.std,
                                cc=args.cc, compat="port/compat", strip_asm=False,
                                objects=True, host_headers=args.host_headers)
        ns.host_dirs = probe.host_include_dirs() if args.host_headers else []
        cmd = probe.command(ns, src, None)
    cmd = [c for c in cmd if c != "-fsyntax-only" and not c.startswith("-fmax-errors")
           and not c.startswith("-ferror-limit") and c != "-w"]
    return cmd[:-1] + ["-Wall", "-Wextra", "-O1", "-c", cmd[-1]]


def windows(args, tree, probe, out, step, log, env):
    """--windows: the native families and both tests as Windows programs
    (the module's text says how). Returns the exit status."""
    win = os.path.join(out, "windows")
    os.makedirs(win, exist_ok=True)
    for name in os.listdir(win):
        if os.path.isfile(os.path.join(win, name)):
            os.remove(os.path.join(win, name))
    needed = ("windows_tools", "windows_dll_dir", "WINDOWS_PORT_CC", "WINDOWS_HOST_HEADERS", "WINDOWS_START",
              "WINDOWS_START_LIBRARY", "WINDOWS_START_CC", "WINDOWS_ENTRY", "WINDOWS_LINK_FLAGS",
              "WINDOWS_DECORATED_LIBRARIES", "wine_ready")
    missing = [n for n in needed if not hasattr(probe, n)] if probe else ["port/probe.py"]
    if missing:
        print("windows: this tree's probe lacks %s; no Windows build here" % ", ".join(missing))
        return 2
    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=args.windows_dlls))
    if not tools or not dll_dir:
        print("windows: needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit Windows "
              "DLLs (--windows-dlls)")
        return 2
    library = args.windows_library
    if library not in probe.WINDOWS_START_LIBRARY:
        print("windows: no start-up part for %s.dll (%s)" % (library, ", ".join(sorted(probe.WINDOWS_START_LIBRARY))))
        return 2

    def quiet(cmd):
        p = subprocess.run(cmd, cwd=tree, env=env, capture_output=True, text=True, errors="replace")
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        return p

    built = {}
    # the game side, as the probe compiles a game file for its msvc target
    for src in NATIVE_SOURCES:
        obj = os.path.join(win, src[:-4] + ".obj")
        cmd = compile_command(probe, args, os.path.join(HERE, src))
        if step("compile %s (msvc target)" % src, cmd[:-1] + [NATIVE_FLAG, cmd[-1], "-o", obj]).returncode:
            return 1
        built[src] = obj
    # the host side, as the Windows image builds a port C file: the
    # compiler's own headers first, then over the runtime's stand-in headers
    host_cc = [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-Wall", "-Wextra", NATIVE_FLAG]
    for src in HOST_SOURCES + (SERVER_SOURCE, WINDOWS_TEST_SOURCE):
        obj = os.path.join(win, src[:-2] + ".obj")
        cmd = host_cc + ["-c", os.path.join(HERE, src), "-o", obj]
        p = quiet(cmd)
        how = "the compiler's own headers"
        if p.returncode and re.search(r"'[\w./]+' file not found", p.stderr):
            cmd = host_cc + ["-I" + probe.WINDOWS_HOST_HEADERS, "-c", os.path.join(HERE, src), "-o", obj]
            p = quiet(cmd)
            how = "over " + probe.WINDOWS_HOST_HEADERS
        text = (p.stdout + p.stderr).strip()
        print("compile %s (Windows host, %s): exit %d" % (src, how, p.returncode))
        if text:
            print(text[-4000:])
        if p.returncode:
            return 1
        built[src] = obj
    # the runtime's host layer and the port's Windows start-up
    others = [("host layer", WINDOWS_HOST_LAYER), ("start", probe.WINDOWS_START),
              ("start, " + library, probe.WINDOWS_START_LIBRARY[library])]
    for key, src in others:
        obj = os.path.join(win, "runtime_" + os.path.basename(src)[:-2] + ".obj")
        if step("compile %s (the runtime's %s)" % (src, key), probe.WINDOWS_START_CC + ["-c", src, "-o", obj]).returncode:
            return 1
        built[key] = obj
    start = [built["start"], built["start, " + library]]
    if library == "ucrtbase":
        # the host layer's print is made over a call this DLL lacks, which
        # the compiler layer's runtime defines (port/runtime/test.py)
        obj = os.path.join(win, "compat_msvc_runtime.obj")
        cmd = probe.windows_runtime_command(argparse.Namespace(compat="port/compat"), obj)
        if step("compile the compiler layer's runtime", [str(c) for c in cmd]).returncode:
            return 1
        start.append(obj)

    def names(obj, defined):
        nm = subprocess.run([tools["nm"], obj], capture_output=True, text=True, env=env)
        found = []
        for line in nm.stdout.splitlines():
            parts = line.split()
            if defined and len(parts) == 3 and parts[1] in "TDBR":
                found.append(parts[2])
            elif not defined and len(parts) == 2 and parts[0] == "U":
                found.append(parts[1])
        return found

    game_side = [built[src] for src in ("online_offline.cpp",) + NATIVE_GAME_SIDE]
    host_side = [built[src] for src in HOST_SOURCES]
    # the name rule on the objects: no host object refers to a C name the
    # game side defines, in any form (_Name, _Name@N, __imp__Name@N)
    own, owner = {}, {}
    for obj in game_side:
        for n in names(obj, True):
            m = re.match(r"^_(\w+)@(\d+)$", n)
            if m:
                own[m.group(1)] = int(m.group(2))
                owner[n] = os.path.basename(obj)

    def plain(name):
        return re.sub(r"@\d+$", "", re.sub(r"^(__imp_)?_?", "", name))
    clashes, lines, imported = [], [], {}
    for src in HOST_SOURCES + (SERVER_SOURCE, WINDOWS_TEST_SOURCE):
        refs = sorted(set(names(built[src], False)))
        lines.append("%s: %s\n" % (src, " ".join(refs)))
        clashes += ["%s refers to %s" % (src, r) for r in refs if plain(r) in own]
    with open(os.path.join(win, "host-names.txt"), "w") as f:
        f.write("".join(lines))
    print("name rule: the game side defines %d C names; the Windows host objects refer to %s of them "
          "(windows/host-names.txt)" % (len(own), len(clashes) if clashes else "none"))
    status = 0
    if clashes:
        print("\n".join(clashes))
        status = 1
    # import libraries from the DLLs' export lists; in the system ones the
    # standard calls the objects define or import carry their argument
    # bytes, as a Windows SDK's import library has them
    for obj in host_side + [built["host layer"], built[SERVER_SOURCE]] + start:
        for n in names(obj, False):
            m = re.match(r"^__imp__(\w+)@(\d+)$", n)
            if m:
                imported[m.group(1)] = int(m.group(2))

    def import_library(name, decorated):
        dll = os.path.join(dll_dir, name + ".dll")
        if not os.path.exists(dll):
            return None, set()
        listed = subprocess.run([tools["readobj"], "--coff-exports", dll], capture_output=True, text=True, env=env)
        exports = re.findall(r"^\s*Name: (\S+)$", listed.stdout, re.M)
        definition = os.path.join(win, name + ".def")
        with open(definition, "w") as f:
            f.write("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(
                ("%s@%d" % (e, decorated[e])) if e in decorated else e for e in exports)))
        lib = os.path.join(win, name + ".lib")
        p = quiet([tools["dlltool"], "-m", "i386", "-k", "-d", definition, "-l", lib, "-D", name + ".dll"])
        return (lib if p.returncode == 0 else None), set(exports)

    c_import, _ = import_library(library, {})
    if not c_import:
        print("windows: no import library for %s.dll" % library)
        return 1
    libraries, namesakes = [], {}
    for name in probe.WINDOWS_DECORATED_LIBRARIES:
        lib, exports = import_library(name, dict((n, b) for n, b in list(own.items()) + list(imported.items())))
        if not lib:
            print("windows: no import library for %s.dll" % name)
            return 1
        libraries.append(lib)
        for n in own:
            if n in exports:
                namesakes[n] = name

    def link(name, objects, extra=()):
        image = os.path.join(win, name)
        cmd = [tools["lld"]] + list(probe.WINDOWS_LINK_FLAGS) + ["/MAP:" + image[:-4] + ".map", "/OUT:" + image] + \
            list(extra) + objects + [c_import] + libraries
        return step("link " + name, cmd).returncode == 0 and os.path.exists(image)

    # the test's sound library: its own copy of the host layer, no entry point
    exports = ["/EXPORT:%s=%s" % (n, sym) for n, sym in sorted(WINDOWS_WAVE_EXPORTS.items())]
    if not link(WINDOWS_WAVE_LIBRARY, [built[SERVER_SOURCE], built["host layer"]], ["/DLL", "/NOENTRY"] + exports):
        status = 1
    port = host_side[:-1] + [built["host layer"]] + game_side
    programs = [("online_offline_test.exe", port + [built["online_offline_test.cpp"]] + start),
                ("online_native_test.exe", port + [host_side[-1], built["online_native_test.cpp"]] + start),
                ("online_windows_test.exe", port + [built[WINDOWS_TEST_SOURCE]] + start)]
    linked = []
    for name, objects in programs:
        if not link(name, objects, ["/ENTRY:" + probe.WINDOWS_ENTRY]):
            status = 1
            continue
        linked.append(name)
        # the map: who defines each name the game side shares with a system
        # DLL, and whether the image imports one of them
        defined_by, imports = {}, set()
        with open(os.path.join(win, name[:-4] + ".map"), errors="replace") as f:
            for line in f:
                parts = line.split()
                if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]):
                    defined_by.setdefault(parts[1], parts[-1])
                    if parts[1].startswith("__imp__"):
                        imports.add(parts[1])
        symbol = dict((n, "_%s@%d" % (n, own[n])) for n in namesakes)
        wrong = sorted(n for n in namesakes
                       if os.path.basename(defined_by.get(symbol[n], "?").split(":")[-1]) != owner[symbol[n]])
        pulled = sorted(n for n in namesakes if "__imp_" + symbol[n] in imports)
        print("%s: %d of %d names the game side shares with a system DLL (%s) are defined by the port's own "
              "object%s; imported: %s" % (name, len(namesakes) - len(wrong), len(namesakes),
                                         ", ".join(sorted(namesakes)), " (not: %s)" % ", ".join(wrong) if wrong else "",
                                         ", ".join(pulled) or "none"))
        if wrong or pulled or not namesakes:
            status = 1
    if not args.wine:
        print("windows: built and linked, not run (give --wine)")
    else:
        wine, why_not = probe.wine_ready()
        if not wine:
            print("windows: built and linked, not run under Wine: %s" % why_not)
            status = status or 3
        else:
            # a settings-free environment, the stand-in sound library by its
            # name, and the start-up's own time limit, so a test that hangs
            # ends itself and no Wine process is ever stopped from here
            run_env = {k: v for k, v in env.items() if not k.startswith("PORT_")}
            run_env.update(WINEDEBUG="-all", PORT_ONLINE_HEADSET_LIBRARY=WINDOWS_WAVE_LIBRARY,
                           HALO2_PORT_WINDOWS_SECONDS=str(WINDOWS_SECONDS))
            for name in linked:
                # output in files, not pipes: Wine's own services may outlive
                # the program and would keep a pipe open
                paths = [os.path.join(win, name[:-4] + ".out"), os.path.join(win, name[:-4] + ".err")]
                with open(paths[0], "wb") as o, open(paths[1], "wb") as e:
                    code = subprocess.run([wine, os.path.join(win, name)], cwd=win, env=run_env,
                                          stdin=subprocess.DEVNULL, stdout=o, stderr=e).returncode
                texts = [open(q, errors="replace").read().replace("\r", "") for q in paths]
                log.append("$ wine %s\n%s%s" % (name, texts[0], texts[1]))
                print("run %s under Wine: exit %d" % (name, code))
                if (texts[0] + texts[1]).strip():
                    print((texts[0] + texts[1]).strip()[-4000:])
                if code:
                    status = 1
    return status


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tree", default=os.path.normpath(os.path.join(HERE, "..", "..")),
                    help="the checkout whose port/probe.py, port/compat and port/platform "
                         "are used (default: this script's own)")
    ap.add_argument("--tag", default=None,
                    help="output folder under <tree>/build/port (default: one for each kind of "
                         "build, online-test, online-test-native or online-test-windows)")
    ap.add_argument("--compiler", choices=("clang", "gcc"), default="clang")
    ap.add_argument("--target", default="msvc-elf",
                    help="clang's target, one port/probe.py names; msvc-elf or linux, since "
                         "the test runs on this host (default: msvc-elf)")
    ap.add_argument("--std", default=None,
                    help="the C++ standard (default: gnu++11 for clang, as the probe's; the "
                         "probe's own for GCC)")
    ap.add_argument("--cc", choices=("cdecl", "fastcall"), default=None,
                    help="the convention of functions that name none (default: fastcall for "
                         "clang, as the console build; GCC has only cdecl)")
    ap.add_argument("--host-headers", action="store_true",
                    help="clang msvc targets: the host's C headers after port/compat")
    ap.add_argument("--native", action="store_true",
                    help="build the native families too (PORT_ONLINE_NATIVE) and run "
                         "online_native_test.cpp as well")
    ap.add_argument("--windows", action="store_true",
                    help="build the native families and both tests as Windows programs (clang, "
                         "the probe's msvc target) and link them with lld-link")
    ap.add_argument("--wine", action="store_true",
                    help="with --windows: run both tests under Wine")
    ap.add_argument("--windows-library", default="msvcrt", metavar="NAME",
                    help="with --windows: the Windows C library DLL, msvcrt or ucrtbase "
                         "(default: msvcrt)")
    ap.add_argument("--windows-dlls", default=None, metavar="DIR",
                    help="with --windows: the folder of 32-bit Windows DLLs whose export lists "
                         "make the import libraries (default: a Wine installation's)")
    args = ap.parse_args()

    tree = os.path.abspath(args.tree)
    if args.windows:
        if args.compiler != "clang":
            sys.exit("--windows needs --compiler clang")
        args.target = "msvc"
        args.native = True
    if args.compiler == "clang":
        args.std = args.std or "gnu++11"
        args.cc = args.cc or "fastcall"
        if args.target == "msvc" and not args.windows:
            sys.exit("--target msvc makes COFF objects, which do not link on this host; "
                     "use msvc-elf")
    else:
        if args.cc == "fastcall":
            sys.exit("--cc fastcall needs --compiler clang")
        args.cc = "cdecl"
    if args.tag is None:
        args.tag = "online-test" + ("-windows" if args.windows else "-native" if args.native else "")
        if args.compiler != "clang":
            args.tag += "-" + args.compiler
        if args.windows and args.windows_library != "msvcrt":
            args.tag += "-" + args.windows_library
    probe = load_probe(tree)
    out = os.path.join(tree, "build", "port", args.tag)
    os.makedirs(out, exist_ok=True)
    shim = os.path.join(tree, "build", "port", "shim")
    os.makedirs(shim, exist_ok=True)
    for h in getattr(probe, "SHIM_HEADERS", ("xtl.h", "xonline.h", "xhv.h")):
        if not os.path.exists(os.path.join(shim, h)):
            open(os.path.join(shim, h), "w").close()

    test_settings.own(os.path.join(out, "root"))
    env = dict(os.environ, LC_ALL="C", LANG="C")
    log = []
    objects = []

    def step(name, cmd, cwd=tree, env=env):
        p = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True,
                           errors="replace")
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        text = (p.stdout + p.stderr).strip()
        print("%s: exit %d" % (name, p.returncode))
        if text:
            print(text[-4000:])
        return p

    if args.windows:
        status = windows(args, tree, probe, out, step, log, env)
        with open(os.path.join(out, "windows", "build.log"), "w") as f:
            f.write("\n".join(log))
        print("tree %s, clang msvc (a Windows program, %s.dll), %s, %s, native: %s"
              % (tree, args.windows_library, args.std, args.cc, "pass" if status == 0 else "FAIL"))
        return status

    status = 0
    built = {}
    for src in (NATIVE_SOURCES if args.native else SOURCES):
        obj = os.path.join(out, src[:-4] + ".o")
        cmd = compile_command(probe, args, os.path.join(HERE, src))
        if args.native:
            cmd = cmd[:-1] + [NATIVE_FLAG, cmd[-1]]
        if step("compile " + src, cmd + ["-o", obj]).returncode:
            status = 1
            break
        built[src] = obj
    if args.native and not status:
        host_cc = GCC_HOST_CC if args.compiler == "gcc" else RUNTIME_CC
        for src in HOST_SOURCES:
            obj = os.path.join(out, src[:-2] + ".o")
            cmd = host_cc + [NATIVE_FLAG, "-c", os.path.join(HERE, src), "-o", obj]
            if step("compile " + src + " (host)", cmd).returncode:
                status = 1
                break
            built[src] = obj
        if not status:
            # the runtime's own file, built as the host files are, without
            # this folder's warnings (it is not this folder's)
            obj = os.path.join(out, "runtime_" + os.path.basename(RUNTIME_FAULTS)[:-2] + ".o")
            cmd = [c for c in host_cc if c not in ("-Wall", "-Wextra")] + ["-w", "-c", RUNTIME_FAULTS, "-o", obj]
            if step("compile %s (the runtime's fault calls)" % RUNTIME_FAULTS, cmd).returncode:
                status = 1
            built[RUNTIME_FAULTS] = obj
    run_env = env
    if args.native and not status:
        # a settings-free environment, and the stand-in sound server
        folder = os.path.join(out, "server")
        os.makedirs(folder, exist_ok=True)
        cmd = host_cc + [NATIVE_FLAG, "-fPIC", "-shared", os.path.join(HERE, SERVER_SOURCE),
                         "-o", os.path.join(folder, SERVER_LIBRARY)]
        if step("build " + SERVER_LIBRARY + " (the test's sound server)", cmd).returncode:
            status = 1
        run_env = {k: v for k, v in env.items() if not k.startswith("PORT_")}
        run_env["LD_LIBRARY_PATH"] = folder + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    if not status:
        if args.compiler == "gcc":
            link = ["g++", "-m32", "-pthread"]
        else:
            # GNU ld keeps Microsoft's decorated names whole; the msvc
            # targets' code is not position-independent
            link = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie",
                    "-pthread"]
        port = [built["online_offline.cpp"]]
        if args.native:
            port += [built[src] for src in NATIVE_GAME_SIDE + PORT_HOST_SOURCES] + [built[RUNTIME_FAULTS]]
        programs = [("online_offline_test", port + [built["online_offline_test.cpp"]])]
        if args.native:
            programs.append(("online_native_test", port + [built["online_native_test_host.c"],
                                                           built["online_native_test.cpp"]]))
        for name, objs in programs:
            exe = os.path.join(out, name)
            if step("link " + name, link + objs + ["-o", exe]).returncode:
                status = 1
            elif step("run " + name, [exe], cwd=out, env=run_env).returncode:
                status = 1
        if args.native and not status:
            # a stack overflow on each of the sound headset's threads: the
            # runtime's line (the thread has its alternate signal stack),
            # then the fault's own end of the process
            exe = os.path.join(out, "online_native_test")
            for kind, whose in OVERFLOW_KINDS:
                p = subprocess.run([exe], cwd=out, env=dict(run_env, **{OVERFLOW_SETTING: kind}),
                                   capture_output=True, text=True, errors="replace")
                log.append("$ %s=%s %s\n%s%s" % (OVERFLOW_SETTING, kind, exe, p.stdout, p.stderr))
                for left in OVERFLOW_FILES:
                    if os.path.exists(os.path.join(out, left)):
                        os.remove(os.path.join(out, left))
                lines = OVERFLOW_LINE_RE.findall(p.stderr)
                good = p.returncode == -signal.SIGSEGV and len(lines) == 1 and int(lines[0][1]) < 0x10000
                print("a stack overflow on %s: %s (exit %d, %d report line%s%s)" % (
                    whose, "reported, then the process ends by the fault" if good else "FAIL", p.returncode,
                    len(lines), "" if len(lines) == 1 else "s",
                    ", a stack of %s KB, the address %s bytes below it" % lines[0] if lines else ""))
                if not good:
                    print((p.stdout + p.stderr).strip()[-2000:])
                    status = 1

        def defined(objs):
            names = set()
            for obj in objs:
                nm = subprocess.run(["nm", "-g", "--defined-only", obj], capture_output=True,
                                    text=True, env=env)
                names.update(l.split()[-1] for l in nm.stdout.splitlines() if l.strip())
            return sorted(names)
        native_side = [built[src] for src in NATIVE_GAME_SIDE] if args.native else []
        game_side = [built["online_offline.cpp"]] + native_side
        names = defined(game_side)
        with open(os.path.join(out, "defined.txt"), "w") as f:
            f.write("".join(n + "\n" for n in names))
        print("defined: %d external names (defined.txt)" % len(names))
        if args.native:
            native = defined(native_side)
            with open(os.path.join(out, "native-defined.txt"), "w") as f:
                f.write("".join(n + "\n" for n in native))
            print("of them native: %d (native-defined.txt)" % len(native))
            # the name rule: the game side's C names (standard calls are
            # _Name@N to the linker, an import of one __imp__Name@N) against
            # every name a host object refers to, in any of those forms
            def plain(name):
                return re.sub(r"@\d+$", "", re.sub(r"^(__imp_)?_?", "", name))
            game_c = set(m.group(1) for m in (re.match(r"^_(\w+)@\d+$", n) for n in names) if m)
            clashes, lines = [], []
            for src in HOST_SOURCES:
                nm = subprocess.run(["nm", "-u", built[src]], capture_output=True, text=True, env=env)
                refs = sorted(set(l.split()[-1] for l in nm.stdout.splitlines() if l.strip()))
                lines.append("%s: %s\n" % (src, " ".join(refs)))
                clashes += ["%s refers to %s" % (src, r) for r in refs if plain(r) in game_c]
            with open(os.path.join(out, "host-names.txt"), "w") as f:
                f.write("".join(lines))
            print("name rule: the game side defines %d C names; the host objects refer to %s of them "
                  "(host-names.txt)" % (len(game_c), len(clashes) if clashes else "none"))
            if clashes:
                print("\n".join(clashes))
                status = 1
    with open(os.path.join(out, "build.log"), "w") as f:
        f.write("\n".join(log))
    print("tree %s, %s%s, %s, %s%s: %s" % (tree, args.compiler,
          " " + args.target if args.compiler == "clang" else "", args.std or "probe's std",
          args.cc, ", native" if args.native else "", "pass" if status == 0 else "FAIL"))
    return status


if __name__ == "__main__":
    sys.exit(main())
