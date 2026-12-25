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

With --windows (and clang) the native families and both tests are built as
Windows programs instead (build_test_windows.py says how), and with --wine
they then run under Wine. Output: <tag>/windows/.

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
HOST_SOURCES = ("online_host.c", "online_host_lag.c", "online_host_trace.c", "online_host_posix.c", "online_host_windows.c",
                "voice_headset.c", "voice_codec.c", "voice_sound.c", "voice_sound_posix.c", "voice_sound_windows.c",
                "voice_speakers_test_stand_in.c", "online_native_test_host.c")
PORT_HOST_SOURCES = HOST_SOURCES[:-1]
# the sound headset's test runs with this library in front of the host's
SERVER_SOURCE = "online_native_test_server.c"
SERVER_LIBRARY = "libpulse-simple.so.0"
NATIVE_FLAG = "-DPORT_ONLINE_NATIVE"

# The runtime's file with the fault calls on a POSIX host (its fix-up of
# aligned SSE moves and port_host_fault_stack; read, not changed), which
# the native programs link since voice_sound.c's threads call it;
# it needs the C library and the threads' only. On Windows the call
# is the host layer's (port/runtime/host_windows_threads.c).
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

# A GCC command like the probe's, for a tree without port/probe.py.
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


class Build:
    """One build: its options, the tree's probe, the output folder, and the log
    of every command."""

    def __init__(self, args):
        self.args = args
        self.tree = os.path.abspath(args.tree)
        self.probe = load_probe(self.tree)
        self.out = os.path.join(self.tree, "build", "port", args.tag)
        os.makedirs(self.out, exist_ok=True)
        self.shims()
        test_settings.own(os.path.join(self.out, "root"))
        self.env = dict(os.environ, LC_ALL="C", LANG="C")
        self.log = []

    def shims(self):
        """Empty stand-ins for the platform headers that the tree may lack."""
        folder = os.path.join(self.tree, "build", "port", "shim")
        os.makedirs(folder, exist_ok=True)
        for h in getattr(self.probe, "SHIM_HEADERS", ("xtl.h", "xonline.h", "xhv.h")):
            if not os.path.exists(os.path.join(folder, h)):
                open(os.path.join(folder, h), "w").close()

    def quiet(self, cmd, cwd=None, env=None):
        """Runs a command and logs it."""
        p = subprocess.run(cmd, cwd=cwd or self.tree, env=env or self.env, capture_output=True, text=True, errors="replace")
        self.log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        return p

    def step(self, name, cmd, cwd=None, env=None):
        """The same, and says how it ended and what it wrote: true when it succeeded."""
        p = self.quiet(cmd, cwd, env)
        text = (p.stdout + p.stderr).strip()
        print("%s: exit %d" % (name, p.returncode))
        if text:
            print(text[-4000:])
        return p.returncode == 0

    def compile_game_side(self, sources, folder, suffix, kind=""):
        """{source: object} for game files, or None when one does not compile."""
        built = {}
        for src in sources:
            obj = os.path.join(folder, src[:-4] + suffix)
            cmd = compile_command(self.probe, self.args, os.path.join(HERE, src))
            if self.args.native:
                cmd = cmd[:-1] + [NATIVE_FLAG, cmd[-1]]
            if not self.step("compile " + src + kind, cmd + ["-o", obj]):
                return None
            built[src] = obj
        return built

    def write_log(self, folder):
        with open(os.path.join(folder, "build.log"), "w") as f:
            f.write("\n".join(self.log))


def without_settings(env):
    """An environment with none of the port's network settings."""
    return {k: v for k, v in env.items() if not k.startswith("PORT_")}


def plain_name(name):
    """A C name as the linker has it, in any form (_Name, _Name@N, an import
    of one __imp__Name@N), without the form."""
    return re.sub(r"@\d+$", "", re.sub(r"^(__imp_)?_?", "", name))


def name_rule(folder, game_side, refers, words):
    """The name rule between the two sides: whether no host object refers to a C
    name that the game side defines. GAME_SIDE: those names; REFERS: {source: the
    names its object refers to}, written to host-names.txt; WORDS: what the
    host objects and that file are called."""
    clashes = ["%s refers to %s" % (src, name) for src, names in refers.items() for name in names if plain_name(name) in game_side]
    with open(os.path.join(folder, "host-names.txt"), "w") as f:
        f.write("".join("%s: %s\n" % (src, " ".join(names)) for src, names in refers.items()))
    print("name rule: the game side defines %d C names; the %s refer to %s of them (%s)" % (
        len(game_side), words[0], len(clashes) if clashes else "none", words[1]))
    if clashes:
        print("\n".join(clashes))
    return not clashes


# ---------------------------------------------------------------- the programs for this host

def compile_host_side(build, host_cc):
    """{source: object} for the host files and the runtime's file with the
    fault calls, or None when one does not compile."""
    built = {}
    for src in HOST_SOURCES:
        obj = os.path.join(build.out, src[:-2] + ".o")
        if not build.step("compile " + src + " (host)", host_cc + [NATIVE_FLAG, "-c", os.path.join(HERE, src), "-o", obj]):
            return None
        built[src] = obj
    # the runtime's file is not this folder's, so without this folder's warnings
    obj = os.path.join(build.out, "runtime_" + os.path.basename(RUNTIME_FAULTS)[:-2] + ".o")
    cmd = [c for c in host_cc if c not in ("-Wall", "-Wextra")] + ["-w", "-c", RUNTIME_FAULTS, "-o", obj]
    if not build.step("compile %s (the runtime's fault calls)" % RUNTIME_FAULTS, cmd):
        return None
    built[RUNTIME_FAULTS] = obj
    return built


def build_sound_server(build, host_cc):
    """The stand-in for the sound server's library: the folder it is in, or None."""
    folder = os.path.join(build.out, "server")
    os.makedirs(folder, exist_ok=True)
    cmd = host_cc + [NATIVE_FLAG, "-fPIC", "-shared", os.path.join(HERE, SERVER_SOURCE), "-o", os.path.join(folder, SERVER_LIBRARY)]
    return folder if build.step("build " + SERVER_LIBRARY + " (the test's sound server)", cmd) else None


def link_and_run(build, built, env):
    """Links the test programs and runs each: true when all of it succeeds."""
    if build.args.compiler == "gcc":
        link = ["g++", "-m32", "-pthread"]
    else:
        # GNU ld keeps Microsoft's decorated names whole; the msvc targets'
        # code is not position-independent
        link = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", "-pthread"]
    port, good = [built["online_offline.cpp"]], True
    if build.args.native:
        port += [built[src] for src in NATIVE_GAME_SIDE + PORT_HOST_SOURCES] + [built[RUNTIME_FAULTS]]
    programs = [("online_offline_test", port + [built["online_offline_test.cpp"]])]
    if build.args.native:
        programs.append(("online_native_test", port + [built["online_native_test_host.c"], built["online_native_test.cpp"]]))
    for name, objects in programs:
        exe = os.path.join(build.out, name)
        if not (build.step("link " + name, link + objects + ["-o", exe]) and
                build.step("run " + name, [exe], cwd=build.out, env=env)):
            good = False
    return good


def pad_test(build, host_cc, env):
    """The scripted gamepads' own test: true when it passes. It has the runtime's
    input calls in itself, so it stands alone."""
    exe = os.path.join(build.out, "menu_pad_test")
    cmd = host_cc + [NATIVE_FLAG, "-pthread", os.path.join(HERE, "menu_pad_test.c"), "-lm", "-o", exe]
    return build.step("build menu_pad_test", cmd) and build.step("run menu_pad_test", [exe], cwd=build.out, env=env)


def overflow_runs(build, env):
    """A stack overflow on each of the sound headset's threads: the runtime's
    line (the thread has its alternate signal stack), then the fault's own end
    of the process."""
    exe, all_good = os.path.join(build.out, "online_native_test"), True
    for kind, whose in OVERFLOW_KINDS:
        p = build.quiet([exe], cwd=build.out, env=dict(env, **{OVERFLOW_SETTING: kind}))
        for left in OVERFLOW_FILES:
            if os.path.exists(os.path.join(build.out, left)):
                os.remove(os.path.join(build.out, left))
        lines = OVERFLOW_LINE_RE.findall(p.stderr)
        good = p.returncode == -signal.SIGSEGV and len(lines) == 1 and int(lines[0][1]) < 0x10000
        print("a stack overflow on %s: %s (exit %d, %d report line%s%s)" % (
            whose, "reported, then the process ends by the fault" if good else "FAIL", p.returncode,
            len(lines), "" if len(lines) == 1 else "s",
            ", a stack of %s KB, the address %s bytes below it" % lines[0] if lines else ""))
        if not good:
            print((p.stdout + p.stderr).strip()[-2000:])
            all_good = False
    return all_good


def names_of(build, option, objects):
    """The external names that nm lists of objects under one of its options."""
    names = set()
    for obj in objects:
        nm = subprocess.run(["nm"] + option + [obj], capture_output=True, text=True, env=build.env)
        names.update(line.split()[-1] for line in nm.stdout.splitlines() if line.strip())
    return sorted(names)


def list_names(build, built):
    """Lists what the game side defines (defined.txt, native-defined.txt), and
    holds the host side to the name rule: true when it keeps it."""
    def written(file, sources):
        names = names_of(build, ["-g", "--defined-only"], [built[src] for src in sources])
        with open(os.path.join(build.out, file), "w") as f:
            f.write("".join(n + "\n" for n in names))
        return names

    native = NATIVE_GAME_SIDE if build.args.native else ()
    names = written("defined.txt", ("online_offline.cpp",) + native)
    print("defined: %d external names (defined.txt)" % len(names))
    if not native:
        return True
    print("of them native: %d (native-defined.txt)" % len(written("native-defined.txt", native)))
    game_side = set(m.group(1) for m in (re.match(r"^_(\w+)@\d+$", n) for n in names) if m)
    return name_rule(build.out, game_side, {src: names_of(build, ["-u"], [built[src]]) for src in HOST_SOURCES},
                     ("host objects", "host-names.txt"))


def this_host(build):
    """The programs for this host, built and run: true when all of it succeeds."""
    native, env = build.args.native, build.env
    built = build.compile_game_side(NATIVE_SOURCES if native else SOURCES, build.out, ".o")
    if built is None:
        return False
    if native:
        host_cc = GCC_HOST_CC if build.args.compiler == "gcc" else RUNTIME_CC
        host = compile_host_side(build, host_cc)
        server = build_sound_server(build, host_cc) if host else None
        if server is None:
            return False
        built.update(host)
        env = without_settings(env)
        env["LD_LIBRARY_PATH"] = server + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    good = link_and_run(build, built, env)
    if native and good:
        good = pad_test(build, host_cc, env) and overflow_runs(build, env)
    return list_names(build, built) and good


def options():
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
    return args


def main():
    args = options()
    build = Build(args)
    if args.windows:
        import build_test_windows
        status = build_test_windows.windows(build)
        build.write_log(os.path.join(build.out, "windows"))
        kind = "clang msvc (a Windows program, %s.dll), %s" % (args.windows_library, args.std)
    else:
        status = 0 if this_host(build) else 1
        build.write_log(build.out)
        kind = "%s, %s" % ("clang " + args.target if args.compiler == "clang" else args.compiler, args.std or "probe's std")
    print("tree %s, %s, %s%s: %s" % (build.tree, kind, args.cc, ", native" if args.native else "", "pass" if status == 0 else "FAIL"))
    return status


if __name__ == "__main__":
    sys.exit(main())
