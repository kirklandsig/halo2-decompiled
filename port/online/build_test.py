#!/usr/bin/env python3
"""Build and test the port's offline services and optional native networking.
Start at main(). It calls this_host() for the local build or
build_test_windows.windows() for a Windows build.

full_house_plans_test.py and system_link_game_parts_test.py also build
their C++ tests here. Each calls parts_test_options() to select the headers
and output folder, then run_parts_test() to compile, link and run its test.

The default build compiles online_offline.cpp, online_service_offline.cpp
and online_offline_test.cpp as game files. It links them with the host's
C library, runs the test and lists the names the stand-ins define.

With --native, compile NATIVE_GAME_SIDE as game files and build the host
files too. Both sides use PORT_ONLINE_NATIVE. The offline test checks that
services without native support still answer offline. online_native_test.cpp
tests native networking over the loopback interface. menu_pad_test.c checks
the scripted gamepads. online_host_parts_test.c checks the POSIX port and
wait limits and the packet trace. online_windows_parts_test.c checks child process state,
socket waits and route lookup without Windows. network_cards_test.c checks that the game keeps
running while the system takes its time listing network cards.

On a POSIX host, the native programs also link RUNTIME_FAULTS. The headset
threads use it to get alternate signal stacks. The native test runs twice
more. On each run the stand-in sound library overflows a different headset
thread's stack. The runtime must report a stack overflow outside the main
thread. The fault itself must then end the process.

The call that gives a thread such a stack is port_host_fault_stack. On
Windows the runtime's host layer supplies it and sets up no other stack.
There each thread's start reserves room for the report on its own stack.

Use port/probe.py's command() to compile the game-side files with the game's
compiler layer and platform headers. Build objects at -O1 in place of the
syntax check. If the tree lacks port/probe.py, only --compiler gcc works.

Usage, from the tree's root:

    python3 port/online/build_test.py                     # the port's compiler: clang, msvc-elf,
                                                          #   gnu++11, __fastcall default
    python3 port/online/build_test.py --cc cdecl --std gnu++98
    python3 port/online/build_test.py --compiler gcc      # GCC, the probe's own command
    python3 port/online/build_test.py --tree DIR          # port/probe.py and the layers of
                                                          #   another checkout (a scratch tree)
    python3 port/online/build_test.py --native            # the native families as well

The build writes objects, test programs and build.log under <tree>/build/port/<tag>/.
The default tag is online-test, online-test-native or online-test-windows.
A nondefault compiler or Windows C library adds a suffix to the tag.

On this host, defined.txt lists the external names defined by the offline
and any native game-side objects. With --native, native-defined.txt lists
just the native definitions. Exit status 0 means every step and check passes.

With --windows, build_test_windows.py uses clang to build the offline,
native, Windows-specific and network card tests under <tag>/windows/. Add --wine to run them.

    python3 port/online/build_test.py --windows           # build and link
    python3 port/online/build_test.py --windows --wine    # and run the tests under Wine
    python3 port/online/build_test.py --windows --wine --windows-library ucrtbase

Native builds check the objects in HOST_SOURCES for references to stdcall
names that the game side defines. The Windows build also checks the sound
server and the Windows host test. host-names.txt lists the references
of the objects checked. A shared name could make a host call such as
closing a socket reach the port's own function. On Windows the system
library could also supply a second definition.
"""
import argparse
import importlib.util
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = Path(HERE).parents[1]
sys.path.append(os.path.dirname(HERE))
import test_settings  # noqa: E402  (port/test_settings.py)

OFFLINE_GAME_SIDE = ("online_offline.cpp", "online_service_offline.cpp")
SOURCES = OFFLINE_GAME_SIDE + ("online_offline_test.cpp",)
# the native families' game side (online_native.h)
NATIVE_GAME_SIDE = ("online_native.cpp", "online_machines.cpp", "online_sockets.cpp", "online_probes.cpp",
                    "online_accounts.cpp", "voice_engine.cpp")
NATIVE_SOURCES = OFFLINE_GAME_SIDE + NATIVE_GAME_SIDE + ("online_offline_test.cpp", "online_native_test.cpp")
# Both platforms compile the POSIX and Windows files. The other platform's files produce empty objects.
# The tests use a stand-in for the sound device's voice source.
PORT_HOST_SOURCES = ("online_host.c", "online_host_cards.c", "online_host_lag.c", "online_host_trace.c",
                     "online_host_posix.c", "online_host_windows.c",
                     "voice_headset.c", "voice_codec.c", "voice_sound.c", "voice_sound_posix.c", "voice_sound_windows.c",
                     "voice_speakers_test_stand_in.c")
NATIVE_TEST_HOST = "online_native_test_host.c"
HOST_SOURCES = PORT_HOST_SOURCES + (NATIVE_TEST_HOST,)
# the sound headset's test runs with this library in front of the host's
SERVER_SOURCE = "online_native_test_server.c"
SERVER_LIBRARY = "libpulse.so.0"
NATIVE_FLAG = "-DPORT_ONLINE_NATIVE"
# the port's clock, in front of which the native test has its own (online_native_test_host.c)
TEST_CLOCK = "port_net_milliseconds"

# Whether the game goes on while the system takes its time over its list of network cards. The test's own calls stand in
# front of CARDS_WRAPS. Its runs: the word it gets, and how often the log then tells of a system that does not answer.
CARDS_TEST = "network_cards_test"
CARDS_WRAPS = ("port_net_host_cards", "port_net_host_hardware", TEST_CLOCK, "pthread_attr_init")
CARDS_RUNS = (((), 1), (("late",), 0), (("alone",), 0))
CARDS_LATE = "the system has not answered for 10 seconds"

# The two voice_sound.c threads and the one of online_host_cards.c call port_host_fault_stack. POSIX builds get it from sse_fixup.c,
# Windows builds from port/runtime/host_windows_threads.c.
RUNTIME_FAULTS = "port/runtime/sse_fixup.c"
# Ask the stand-in sound library to overflow one thread's stack per run.
# OVERFLOW_LINE_RE matches the runtime's report and captures the stack size and fault distance.
OVERFLOW_SETTING = "PORT_TEST_SERVER_OVERFLOW"
OVERFLOW_KINDS = (("recording", "the microphone's thread"), ("playing", "the earpiece's thread"))
# the two sound files such a run leaves (it ends before it deletes them)
OVERFLOW_FILES = ("voice-overflow-spoken.wav", "voice-overflow-played.raw")
MAX_FAULT_DISTANCE_BYTES = 64 * 1024
OVERFLOW_LINE_RE = re.compile(
    r"^port runtime: stack overflow on thread \d+ \(not the main thread\): at 0x[0-9a-f]{8}, "
    r"address 0x[0-9a-f]{8}, stack pointer 0x[0-9a-f]{8}; the thread's stack 0x[0-9a-f]{8} to 0x[0-9a-f]{8} "
    r"\((\d+) KB\), the address (\d+) bytes below its bottom; callers", re.M)

# Build the host C files with the 32-bit host ABI. Realign the stack on entry because game code
# guarantees 4-byte alignment and host code may assume 16. Select SSE2 explicitly so the i686
# compiler uses it for voice arithmetic in place of x87.
# Keep RUNTIME_CC a literal list. port/linker/commands.py reads it without running this file.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign",
              "-msse2", "-mfpmath=sse", "-Wall", "-Wextra"]
GCC_HOST_CC = ["gcc", "-m32"] + RUNTIME_CC[2:]

# The parts tests and changing_network_test.py use the same game compiler options.
CLANG_TEST_OPTIONS = argparse.Namespace(compiler="clang", target="msvc-elf", std="gnu++11",
                                       cc="fastcall", host_headers=False)
# GNU ld keeps Microsoft's decorated names whole. The msvc targets generate
# code that needs a fixed load address.
CLANG_LINK = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie"]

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


def parts_test_options(description, tag):
    """Select headers and an output folder for the system link and full house parts tests."""
    ap = argparse.ArgumentParser(description=description)
    ap.add_argument("--online", type=Path, default=Path(HERE), metavar="DIR",
                    help="use headers from DIR and take missing ones from this folder")
    ap.add_argument("--tag", default=tag, help="output folder under build/port (default: %(default)s)")
    args = ap.parse_args()
    if not args.online.is_dir():
        ap.error("--online needs a folder: %s" % args.online)
    return args.online.absolute(), ROOT / "build" / "port" / args.tag


def run_parts_test(name, online, out, flags=()):
    """Build and run a C++ test of the system link or full house headers.
    Return 1 if compilation or linking fails, otherwise the test's exit status."""
    out.mkdir(parents=True, exist_ok=True)
    obj, program = str(out / (name + ".o")), str(out / name)
    # Quoted includes look beside the including file first. Put the test and only
    # the missing headers together so a fallback header cannot hide a nested override.
    with tempfile.TemporaryDirectory(dir=out) as fallback:
        source = shutil.copy(os.path.join(HERE, name + ".cpp"), fallback)
        for header in Path(HERE).glob("*.h"):
            if not (online / header.name).is_file():
                (Path(fallback) / header.name).symlink_to(header)
        # The headers define more than either test uses.
        command = compile_command(load_probe(ROOT), CLANG_TEST_OPTIONS, source)
        compile_flags = [*flags, "-iquote", str(online), "-iquote", fallback, "-iquote", HERE, "-w"]
        for step in (command[:-1] + compile_flags + [source, "-o", obj],
                     CLANG_LINK + [obj, "-o", program, "-lm"]):
            p = subprocess.run(step, cwd=ROOT, capture_output=True, text=True)
            if p.returncode:
                print(p.stderr[-3000:])
                return 1
    return subprocess.run([program], timeout=60).returncode


class Build:
    """One build: its options, the tree's probe, the output folder, and the log
    of the build and test commands. Clears inherited settings and sets the test's root."""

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
        """Runs a command, logs it and its output without printing them, and returns the completed process."""
        p = subprocess.run(cmd, cwd=cwd or self.tree, env=env or self.env,
                           capture_output=True, text=True, errors="replace")
        self.log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        return p

    @staticmethod
    def report_step(name, process):
        """Print the exit status and last 4,000 characters of output. Return True on success."""
        text = (process.stdout + process.stderr).strip()
        print("%s: exit %d" % (name, process.returncode))
        if text:
            print(text[-4000:])
        return process.returncode == 0

    def step(self, name, cmd, cwd=None, env=None):
        """Run, log and report the command. Return True if its exit status is zero."""
        return self.report_step(name, self.quiet(cmd, cwd, env))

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
    """Return a copy of ENV with every variable whose name starts with PORT_ removed."""
    return {k: v for k, v in env.items() if not k.startswith("PORT_")}


def nm_lines(build, command):
    """Read one object's symbols. An incomplete list could hide a name shared by the host and the game."""
    result = subprocess.run(command, capture_output=True, text=True, env=build.env)
    if result.returncode:
        sys.exit("%s failed (exit %d)\n%s" % (" ".join(command), result.returncode, result.stderr.strip()))
    return result.stdout.splitlines()


def plain_name(name):
    """Return the C name without the import prefix, leading underscore or argument byte count.
    For example, _Name, _Name@12 and __imp__Name@12 all give Name."""
    return re.sub(r"@\d+$", "", re.sub(r"^(__imp_)?_?", "", name))


def name_rule(folder, game_side, refers, object_label, report_path):
    """Returns True if no host object refers to a name in GAME_SIDE after linker decorations are removed.
    Writes each host object's references to host-names.txt. REFERS maps source files to linker names.
    OBJECT_LABEL and REPORT_PATH appear in the summary."""
    clashes = ["%s refers to %s" % (src, name)
               for src, names in refers.items() for name in names if plain_name(name) in game_side]
    with open(os.path.join(folder, "host-names.txt"), "w") as f:
        f.write("".join("%s: %s\n" % (src, " ".join(names)) for src, names in refers.items()))
    print("name rule: the game side defines %d C names; the %s refer to %s of them (%s)" % (
        len(game_side), object_label, len(clashes) if clashes else "none", report_path))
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
        if not build.step("compile " + src + " (host)",
                          host_cc + [NATIVE_FLAG, "-c", os.path.join(HERE, src), "-o", obj]):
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
    cmd = host_cc + [NATIVE_FLAG, "-fPIC", "-shared", os.path.join(HERE, SERVER_SOURCE),
                     "-o", os.path.join(folder, SERVER_LIBRARY)]
    return folder if build.step("build " + SERVER_LIBRARY + " (the test's sound server)", cmd) else None


def link_and_run(build, built, env):
    """Links the test programs and runs each: true when all of it succeeds."""
    link = (["g++", "-m32"] if build.args.compiler == "gcc" else CLANG_LINK) + ["-pthread"]
    port, good = [built[src] for src in OFFLINE_GAME_SIDE], True
    if build.args.native:
        port += [built[src] for src in NATIVE_GAME_SIDE + PORT_HOST_SOURCES] + [built[RUNTIME_FAULTS]]
    programs = [("online_offline_test", port + [built["online_offline_test.cpp"]])]
    if build.args.native:
        programs.append(("online_native_test", ["-Wl,--wrap=" + TEST_CLOCK] + port +
                         [built[NATIVE_TEST_HOST], built["online_native_test.cpp"]]))
    for name, objects in programs:
        exe = os.path.join(build.out, name)
        if not (build.step("link " + name, link + objects + ["-o", exe]) and
                build.step("run " + name, [exe], cwd=build.out, env=env)):
            good = False
    return good


def standalone_test(build, host_cc, env, name, flags, extra_sources=()):
    """Build and run a C test without the game. Return True if both steps succeed."""
    exe = os.path.join(build.out, name)
    sources = [os.path.join(HERE, src) for src in (name + ".c", *extra_sources)]
    cmd = host_cc + flags + ["-pthread", *sources, "-lm", "-o", exe]
    return build.step("build " + name, cmd) and build.step("run " + name, [exe], cwd=build.out, env=env)


def pad_test(build, host_cc, env):
    """The scripted gamepads' own test: true when it passes. It has the runtime's
    input calls in itself, so it stands alone."""
    return standalone_test(build, host_cc, env, "menu_pad_test", [NATIVE_FLAG])


def host_parts_test(build, host_cc, env):
    """Check broadcasts, port and wait limits and the packet trace with stand-ins for socket and bind."""
    return standalone_test(build, host_cc, env, "online_host_parts_test",
                           [NATIVE_FLAG, "-ffunction-sections", "-Wl,--gc-sections,--wrap=socket,--wrap=bind"],
                           ("online_host.c", "online_host_posix.c", "online_host_cards.c", "online_host_trace.c", "online_host_lag.c"))


def windows_parts_test(build, host_cc, env):
    """Build and run the Windows route lookup and child process state tests on this host.
    Return True if both the build and the test succeed. The test includes both Windows sources.
    Compile each function into its own section so the linker can discard unused functions
    that call Windows services."""
    return standalone_test(build, host_cc, env, "online_windows_parts_test", ["-ffunction-sections", "-Wl,--gc-sections"])


def cards_runs(start):
    """Run the network card tests and return True if every run passes and logs the expected number of delays.
    The default run must report an unresponsive system once. The late and alone runs must report none.
    START(words, settings) runs the test and returns its exit status and all its output."""
    good = True
    for words, told in CARDS_RUNS:
        code, text = start(words, {"PORT_ONLINE_PORT_BASE": "30000"})
        lines = text.count(CARDS_LATE)
        print("run %s: exit %d, %d lines about a system that does not answer%s\n%s" % (
            " ".join((CARDS_TEST,) + words), code, lines, "" if lines == told else " (FAIL: not %d)" % told, text.strip()[-4000:]))
        good = good and code == 0 and lines == told
    return good


def cards_test(build, built, host_cc, env):
    """The test of the network cards' list, built from the host's side alone and run: true when it passes."""
    exe = os.path.join(build.out, CARDS_TEST)
    cmd = host_cc + [NATIVE_FLAG, "-pthread", os.path.join(HERE, CARDS_TEST + ".c")] + \
        ["-Wl,--wrap=" + name for name in CARDS_WRAPS] + [built[src] for src in PORT_HOST_SOURCES + (RUNTIME_FAULTS,)] + \
        ["-lm", "-ldl", "-o", exe]

    def start(words, settings):
        p = build.quiet([exe, *words], cwd=build.out, env=dict(env, **settings))
        return p.returncode, p.stdout + p.stderr
    return build.step("build " + CARDS_TEST, cmd) and cards_runs(start)


def overflow_runs(build, env):
    """Test a stack overflow on each headset thread using its alternate signal stack.
    Return True if each run produces exactly one matching runtime report and ends
    with SIGSEGV. The reported fault address must be less than 64 KiB below the stack."""
    exe, all_good = os.path.join(build.out, "online_native_test"), True
    for kind, whose in OVERFLOW_KINDS:
        p = build.quiet([exe], cwd=build.out, env=dict(env, **{OVERFLOW_SETTING: kind}))
        for left in OVERFLOW_FILES:
            if os.path.exists(os.path.join(build.out, left)):
                os.remove(os.path.join(build.out, left))
        lines = OVERFLOW_LINE_RE.findall(p.stderr)
        good = p.returncode == -signal.SIGSEGV and len(lines) == 1 and int(lines[0][1]) < MAX_FAULT_DISTANCE_BYTES
        print("a stack overflow on %s: %s (exit %d, %d report line%s%s)" % (
            whose, "reported, then the process ends by the fault" if good else "FAIL", p.returncode,
            len(lines), "" if len(lines) == 1 else "s",
            ", a stack of %s KB, the address %s bytes below it" % lines[0] if lines else ""))
        if not good:
            print((p.stdout + p.stderr).strip()[-2000:])
            all_good = False
    return all_good


def names_of(build, option, objects):
    """Return the sorted external names that nm lists for OBJECTS. OPTION is the list of nm's options to use."""
    names = set()
    for obj in objects:
        lines = nm_lines(build, ["nm"] + option + [obj])
        names.update(line.split()[-1] for line in lines if line.strip())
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
    names = written("defined.txt", OFFLINE_GAME_SIDE + native)
    print("defined: %d external names (defined.txt)" % len(names))
    if not native:
        return True
    print("of them native: %d (native-defined.txt)" % len(written("native-defined.txt", native)))
    game_side = set(m.group(1) for m in (re.match(r"^_(\w+)@\d+$", n) for n in names) if m)
    return name_rule(build.out, game_side, {src: names_of(build, ["-u"], [built[src]]) for src in HOST_SOURCES},
                     "host objects", "host-names.txt")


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
        good = standalone_test(build, host_cc, env, "voice_codec_test", [NATIVE_FLAG]) and \
            pad_test(build, host_cc, env) and host_parts_test(build, host_cc, env) and \
            windows_parts_test(build, host_cc, env) and \
            cards_test(build, built, host_cc, env) and overflow_runs(build, env)
    return list_names(build, built) and good


def options():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tree", default=str(ROOT),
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
                    help="build the native families and the Windows tests (clang, "
                         "the probe's msvc target) and link them with lld-link")
    ap.add_argument("--wine", action="store_true",
                    help="with --windows: run the Windows tests under Wine")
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
        kind = "%s, %s" % ("clang " + args.target if args.compiler == "clang" else args.compiler,
                           args.std or "probe's std")
    print("tree %s, %s, %s%s: %s" % (build.tree, kind, args.cc, ", native" if args.native else "",
                                     "pass" if status == 0 else "FAIL"))
    return status


if __name__ == "__main__":
    sys.exit(main())
