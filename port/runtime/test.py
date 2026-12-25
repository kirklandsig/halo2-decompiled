#!/usr/bin/env python3
"""port/runtime/test.py: builds the port's runtime (the system services
under port/runtime/), builds one test program per family the way the
game's objects are built (clang for the Microsoft ABI in ELF objects, the
platform layer's <xtl.h>), links each with the runtime, runs it, and counts
the calls whose checks all pass.

Run from the worktree root, with Python 3 and clang (no Wine):

    python3 port/runtime/test.py                 # every family
    python3 port/runtime/test.py --family files  # one family

It also runs two screens: every name the runtime exports is one the game's
source uses, and each export's symbol is the one a game object compiled
with the platform headers references (name, calling convention, argument
bytes). Output goes to build/port/runtime/ (objects, programs, logs,
summary.txt); each test runs with HALO2_PORT_ROOT set to a fresh folder
there and no other setting of the port's (test_environment), so no test
touches the user's own data. Three things see to that: the environment; the
test programs, which refuse any folder without this script's mark
(test_root.h; each is started twice more to show it); and stand-ins for the
player's folders, which every setting names for as long as the tests run and
which have to be as they were at the end (StandIns).
"""

import argparse
import concurrent.futures
import importlib.util
import os
import pathlib
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import saves_test  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
RUNTIME = ROOT / "port" / "runtime"
OUT = ROOT / "build" / "port" / "runtime"

# the test program of each family, in the order of work
FAMILIES = [
    ("clock and threads", "clock_threads_test.cpp"),
    ("the processor's time stamp counter", "time_stamp_test.cpp"),
    ("files", "files_test.cpp"),
    ("the drives' folders", "drives_test.cpp"),
    ("saves at the program's end", "finish_test.cpp"),
    ("a save cut off", "saves_test.cpp"),
    ("the host layer's edges", "host_review_test.cpp"),
    ("times", "times_test.cpp"),
    ("memory", "memory_test.cpp"),
    ("the fixed places", "places_test.cpp"),
    ("console", "console_test.cpp"),
    ("input", "input_test.cpp"),
    ("gamepads (Linux event devices)", "gamepad_test.cpp"),
    ("gamepad maps (Linux event devices)", "gamepad_map_test.cpp"),
    ("a gamepad that is there twice (Linux event devices)", "gamepad_twice_test.cpp"),
    ("the gamepads' whole range (Linux event devices)", "gamepad_range_test.cpp"),
    ("kinds of gamepad with numbers of their own (Linux event devices)", "gamepad_kinds_test.cpp"),
    ("the scripted gamepad", "gamepad_script_test.cpp"),
    ("the game's file layer", "game_files_test.cpp"),
    ("the game's input layer", "game_input_test.cpp"),
    ("the game's task queue and file tasks", "game_async_test.cpp"),
    ("the names Windows's system libraries also export", "namesakes_test.cpp"),
    ("the fix-up of SSE instructions at unaligned addresses", "sse_fixup_test.cpp"),
    ("the fix-up where Linux refuses its calls", "linux/sse_refused_test.c"),
    ("a start with no terminal", "player_test.cpp"),
    ("the log's length", "log_test.cpp"),
    ("the player's settings file", "settings_file_test.cpp"),
    ("the host layer's C and POSIX calls, on Linux's own library", "windows/host_layer_test.c"),
]

# game sources a test links with (compiled as the game's objects are); such
# a test needs the compiler layer's C headers, and links the compiler
# layer's runtime (msvc_runtime.c: _chkstk and the rest) when it has one. A
# (source, names) pair is a file with inline functions other files call:
# its object comes from a generated unit that includes the file and takes
# each name's address, so the compiler emits them (as port/link.py does).
GAME_SOURCES = {
    "time_stamp_test.cpp": ["src/timing_counters_and_fixups.cpp", "src/havok_processor_clock.cpp"],
    "game_files_test.cpp": ["src/files.cpp", "src/file_search.cpp"],
    "game_input_test.cpp": ["src/input_gamepads.cpp"],
    "gamepad_range_test.cpp": ["src/input_gamepads.cpp", "src/input_gamepad_mapping.cpp"],
    "game_async_test.cpp": [("src/async.cpp", ["async_task_submit", "async_wait_until_done"]),
                            "src/async_file_tasks.cpp", "src/string_append.cpp", "src/file_reference_path.cpp",
                            "src/file_search.cpp"],
    # the five socket calls of the namesakes come from port/online's
    # offline file (built as a game object, as port/link.py builds it)
    "namesakes_test.cpp": ["port/online/online_offline.cpp"],
}

# the platform names the game's objects reference most, ranked by how many
# reference each, with the three the game declares itself
RANKED = [
    "GetTickCount", "XGetLanguage", "SwitchToThread", "GetLastError",
    "XPhysicalProtect", "ReadFile", "SetFilePointer", "SetLastError",
    "CloseHandle", "CompareFileTime", "CreateFileA", "GetSystemTimeAsFileTime",
    "VirtualAlloc", "VirtualFree", "SetEndOfFile", "WriteFile",
    "XCreateSaveGame", "CreateDirectoryA", "DeleteFileA", "GetCurrentThreadId",
    "GetFileSize", "XCalculateSignatureBegin",
    "QueryPerformanceCounter", "QueryPerformanceFrequency", "OutputDebugStringA",
]

# plain C calls the runtime gives the port's other host code (no game
# name, the C calling convention on both sides): the console-path mapping
# the compiler layer's fopen uses (host_paths.h), and from host_input.h
# the Linux gamepad backend's stream attach, the scripted gamepad's check
# and its port,
# the calls of a backend that reads when asked, the call before a read kept
# for one port, and the stop of every
# motor (the Windows backend's own report, port_windows_gamepad_library,
# is checked by the Windows run), and from host_memory.h the block seen at
# two addresses (the graphics memory's), mapped and taken away, and the
# call host code gives the runtime to hear of memory with a new user (the
# graphics backend's copies; XPhysicalProtect makes it), and from
# host_faults.h the fix-up of SSE instructions put in front of a fault
# handler set later, its count, a thread's alternate signal stack for a
# stack overflow's report (Linux's here; on Windows the call's result),
# and the program's own interrupt (Linux's half here; the Windows
# start-up's test runs Windows's), and from host_memory.h again the memory
# that instructions written at run time run in, given and taken away, and
# the name of the block an address is in, and the program's fixed places,
# the starts it took to have them and what sits in one, and from
# host_player.h the lines for the player, with and without a message
HOST_CALLS = ["port_host_path", "port_host_saves_rest", "port_evdev_attach", "port_gamepad_script_check", "port_gamepad_script_port",
              "port_gamepad_backend_calls", "port_gamepad_port_calls", "port_gamepad_stop_rumble",
              "port_host_map_twin", "port_host_unmap_twin", "port_host_physical_protect_call",
              "port_sse_fixup_install", "port_sse_fixup_moves", "port_host_fault_stack", "port_host_interrupt",
              "port_host_code_memory", "port_host_code_memory_free", "port_host_code_memory_name",
              "port_host_places", "port_host_places_again", "port_host_place_holder",
              "port_host_player_say", "port_host_player_note", "port_host_player_unread",
              "port_host_player_no_window", "port_settings_load"]

# the runtime: host code for the host's own 32-bit ABI. -mstackrealign:
# the game's code keeps the stack 4-byte aligned, as Microsoft's ABI does,
# and the host's code may assume 16 bytes, so each runtime function
# realigns it on entry. 64-bit file offsets and times: the game's files
# and saves can pass 2 GB (async_file_tasks.cpp seeks with a high word), and
# a 32-bit time ends in 2038. -msse2 -mfpmath=sse: float and double
# arithmetic in the SSE unit, not the x87 (the target's own processor, the
# i686, has no SSE), as port/link.py builds every port C file and as the
# game's own files are built; so the tests build the code the link runs.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g",
              "-mstackrealign", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-msse2", "-mfpmath=sse",
              "-Wall", "-Wextra", "-Wno-unused-parameter", "-Iport/platform"]

# a game object: the port's clang command, taken from port/probe.py's own
# command() (the msvc-elf target, gnu++11, the fastcall default, the whole
# game's build, the probe's include path with --compat's layer), as
# port/library/test.py and port/link.py take it, so its flags cannot drift
# from the probe's; object code at -O1 in place of the syntax check
GAME_STD = "gnu++11"
GAME_OPT = "-O1"

LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]

# a test whose stand-in device answers a runtime object's ioctl calls: the
# test is linked with the linker's --wrap for the ioctl name that object
# calls (ioctl, or the C library's name for it with 64-bit times), and is
# told the name as HOST_IOCTL (test_rumble.h's stand-in rumble device, and
# gamepad_map_test.cpp's stand-in pads)
WRAP_IOCTL = {"gamepad_test.cpp": "gamepad_evdev.o", "game_input_test.cpp": "gamepad_evdev.o",
              "gamepad_map_test.cpp": "gamepad_evdev.o", "gamepad_range_test.cpp": "gamepad_evdev.o",
              "gamepad_twice_test.cpp": "gamepad_evdev.o", "gamepad_kinds_test.cpp": "gamepad_evdev.o"}

# the variables the Linux gamepad backend reads its maps and device lists
# from (gamepad_evdev.c), beside the port's own settings: taken out of every
# test's environment too (test_environment), so the
# user's own settings change no result (gamepad_map_test.cpp sets its own)
GAMEPAD_MAP_VARIABLES = ("SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE", "HALO2_PORT_GAMEPAD_MAP",
                         "HALO2_PORT_GAMEPAD_MAP_FILE", "SDL_GAMECONTROLLER_IGNORE_DEVICES",
                         "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "SDL_GAMECONTROLLER_USE_BUTTON_LABELS")
IOCTL_NAMES = ("ioctl", "__ioctl_time64")

# the port's settings, by how their names begin: none reaches a test but the
# ones the test is given
PORT_SETTINGS = ("HALO2_PORT_", "PORT_")
# the folders of the user's that the port has its drives in where no setting
# says (paths.c)
HOME_FOLDERS = ("XDG_DATA_HOME", "LOCALAPPDATA")
# what a folder has to hold for a test to write in it, and how a test ends
# that was given another (test_root.h)
TEST_ROOT_MARK = "a test may write here.txt"
TEST_ROOT_STATUS = 9


def test_environment(**own):
    """the environment a test starts with: this script's own without any
    setting of the port's, without the gamepad maps', and without the
    folders the port falls back on, so nothing in it names a folder of the
    player's; then the test's own settings"""
    env = {name: value for name, value in os.environ.items()
           if not name.startswith(PORT_SETTINGS) and name not in GAMEPAD_MAP_VARIABLES + HOME_FOLDERS}
    return dict(dict(env, LC_ALL="C"), **own)


def mark_test_root(folder):
    """lets the tests write in a folder this script made for them"""
    (pathlib.Path(folder) / TEST_ROOT_MARK).write_text("made by port/runtime/test.py\n")


class StandIns:
    """stand-ins for the player's folders. While the tests run, every
    setting that names a folder or a file of the player's names one of
    these: a setting that still reaches a test shows here, and not in the
    copy of the game or the saves of whoever runs the tests"""

    FILES = {"HALO2_PORT_GAMEPAD_SCRIPT": "script.txt", "HALO2_PORT_GAMEPAD_MAP_FILE": "maps.txt",
             "HALO2_PORT_WINDOWS_PLACES_FILE": "places.txt", "HALO2_PORT_XBE": "drive/game.xbe",
             "SDL_GAMECONTROLLERCONFIG_FILE": "maps.txt"}

    def __init__(self, prefix=""):
        self.top = pathlib.Path(tempfile.mkdtemp(prefix="not-the-tests-", dir=OUT))
        for name in ("drive", "drive/maps", "root", "root/d", "root/u", "root/z", "home/halo2-port/u", "input"):
            (self.top / name).mkdir(parents=True, exist_ok=True)
            (self.top / name / "kept.bin").write_bytes(b"the player's\n")
        for name in self.FILES.values():
            (self.top / name).write_bytes(b"# the player's\n")
        where = prefix + str(self.top)
        self.settings = {"HALO2_PORT_DRIVE_%c" % letter: where + "/drive" for letter in range(ord("A"), ord("Z") + 1)}
        self.settings.update({name: where + "/home" for name in HOME_FOLDERS})
        self.settings.update({name: where + "/" + file for name, file in self.FILES.items()})
        self.settings.update(HALO2_PORT_ROOT=where + "/root", HALO2_PORT_INPUT_DIR=where + "/input")
        os.environ.update(self.settings)
        self.before = self.listing()

    def listing(self):
        return {str(path.relative_to(self.top)): (path.lstat().st_mtime_ns, path.lstat().st_size)
                for path in self.top.rglob("*")}

    def end(self):
        """takes them away: (whether they were as they were made, the
        report's line)"""
        after = self.listing()
        changed = sorted(name for name in set(self.before) | set(after) if self.before.get(name) != after.get(name))
        shutil.rmtree(self.top)
        return not changed, "stand-ins for the player's folders, named by %d settings: %s" % (
            len(self.settings), "FAIL, a test changed " + ", ".join(changed) if changed else "as they were")


def refusal_checks(start, prefix=""):
    """a test program given a folder that is not its own: it has to end at
    once with TEST_ROOT_STATUS and leave that folder as it is. start: runs
    the program with settings, (its output, its status)"""
    checks = []
    with tempfile.TemporaryDirectory(prefix="refused-", dir=OUT) as top:
        own, other = pathlib.Path(top) / "own", pathlib.Path(top) / "own of the player"
        for folder in (own, other):
            folder.mkdir()
        mark_test_root(own)
        for setting, settings in (("HALO2_PORT_ROOT", {"HALO2_PORT_ROOT": other}),
                                  ("HALO2_PORT_DRIVE_D", {"HALO2_PORT_ROOT": own, "HALO2_PORT_DRIVE_D": other})):
            output, code = start({name: prefix + str(folder) for name, folder in settings.items()})
            wrong = [] if code == TEST_ROOT_STATUS and "REFUSED: %s " % setting in output else ["exit %s" % code]
            wrong += ["it left %s there" % path.name for path in other.iterdir()]
            checks.append(("FAIL" if wrong else "PASS", "own-folder", "refuses a %s that is not the test's own%s" % (
                setting, " (%s)" % ", ".join(wrong) if wrong else "")))
    return checks


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


COMPAT = "port/compat"


def game_cxx():
    """The probe's command for a game object without its file: port/probe.py
    loaded and its command() asked, with the settings port/link.py gives it
    for the port's compiler, -fsyntax-only replaced by -O1. When the
    compiler layer has no string.h yet (a seed copy named by --compat), an
    empty stand-in under build/ comes last on the include path, as
    build/port/shim does for headers nobody has written: <xtl.h> includes
    it, and the tests use nothing from it."""
    global _GAME_CXX
    if _GAME_CXX is None:
        cmd = game_command("msvc-elf")
        _GAME_CXX = [c for c in cmd[:-1] if c != "-fsyntax-only"] + [GAME_OPT]
        if not (ROOT / COMPAT / "string.h").exists():
            stand_in = OUT / "stand-in"
            stand_in.mkdir(parents=True, exist_ok=True)
            (stand_in / "string.h").write_text("/* empty stand-in: the compiler layer has no string.h yet */\n")
            _GAME_CXX += ["-I" + str(stand_in.relative_to(ROOT))]
    return list(_GAME_CXX)


_GAME_CXX = None
_PROBE = None


def load_probe():
    """port/probe.py as a module (its command() and its Windows helpers)"""
    global _PROBE
    if _PROBE is None:
        sys.dont_write_bytecode = True
        spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
        _PROBE = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(_PROBE)
    return _PROBE


def probe_survey_check():
    """port/probe.py's only_stubs over a small tree of its own: a function
    with a stub alone is told, also where a comment or a test names it; one
    that a port file has, by either of its names, and one without a stub
    are not. Returns the faults."""
    tree = OUT / "survey"
    shutil.rmtree(tree, ignore_errors=True)
    files = {
        "src/stubs/a.cpp": "long __stdcall function_10(long a)\n{\n}\nvoid function_20(void) {}\n"
                           "void function_30(void) {}\nlong function_40(void) {}\n",
        "port/part/a.c": "/* function_10 is\n   missing */\n// and function_10 again\n"
                         "int part(void) __asm__(\"?function_20@@YGXXZ\");\n",
        "port/part/a_test.cpp": "long function_10(long a);\n",
        "port/part/b.cpp": "void function_30(void)\n{\n}\n"}
    for name, text in files.items():
        (tree / name).parent.mkdir(parents=True, exist_ok=True)
        (tree / name).write_text(text)
    names = ["?function_10@@YGJJ@Z", "?function_20@@YGXXZ", "?function_30@@YGXXZ", "?function_40@@YGJXZ",
             "?function_50@@YGXXZ", "??2@YAPAXI@Z"]
    told = load_probe().only_stubs(names, tree)
    shutil.rmtree(tree, ignore_errors=True)
    return [] if told == ["function_10", "function_40"] else ["port/probe.py, only_stubs: told %s" % told]


def game_command(target):
    """the probe's command for a game object for a clang target ("msvc-elf"
    for the host, "msvc" for Windows), without its file"""
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target=target,
                                  compat=COMPAT, platform="port/platform", host_dirs=[],
                                  game_build=True)
    return load_probe().command(settings, "-", OUT)


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, defined):
    p = subprocess.run([nm_tool(), obj], capture_output=True, text=True)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if defined and len(parts) == 3 and parts[1] in "TDBR":
            out.append(parts[2])
        elif not defined and len(parts) == 2 and parts[0] == "U":
            out.append(parts[1])
    return out


def build_runtime(log):
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    objs = []
    ok = True
    for src in sorted(RUNTIME.glob("*.c")):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            print("runtime: %s: %s" % (src.name, "failed" if p.returncode else "warnings"))
            print(p.stderr.strip()[-3000:])
            ok = ok and p.returncode == 0 and not p.stderr.strip()
        objs.append(str(obj))
    return ok, objs


def game_source_words():
    words = set()
    for base in ("src", "include"):
        for path in (ROOT / base).rglob("*"):
            if path.suffix in (".c", ".cpp", ".h", ".hpp", ".inl") and path.is_file():
                words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", path.read_text(errors="replace")))
    return words


def screen_exports(objs, log):
    """every name the runtime exports is one the game's source uses, and
    each export's symbol is the one a game object built with the platform
    headers references"""
    exports = {}
    for obj in objs:
        for s in symbols(obj, True):
            m = re.match(r"^_([A-Za-z0-9_]+)@(\d+)$", s)
            if m:
                exports[m.group(1)] = s
    words = game_source_words()
    unused = sorted(n for n in exports if n not in words)
    # a game object that takes the address of every exported call through
    # the game's declarations
    refs = OUT / "symbol_check.cpp"
    lines = ['#include <xtl.h>',
             '/* the game declares these itself (havok_processor_clock.cpp, havok_debug_writer.cpp) */',
             'extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);',
             'extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);',
             'extern "C" void __stdcall OutputDebugStringA(char const *text);',
             '/* profile_selection_callbacks.cpp */',
             'extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);',
             'void *symbol_check_table[] = {']
    lines += ['\t(void *)&%s,' % n for n in sorted(exports)]
    lines += ['};', '']
    refs.write_text("\n".join(lines))
    obj = OUT / "symbol_check.o"
    p = run(game_cxx() + ["-c", str(refs), "-o", str(obj)], log)
    mismatched = []
    if p.returncode != 0:
        print("symbol check: the reference file did not compile")
        print(p.stderr.strip()[-3000:])
        mismatched = sorted(exports)
    else:
        referenced = set(symbols(str(obj), False))
        mismatched = sorted(n for n, s in exports.items() if s not in referenced)
    return exports, unused, mismatched


# the host layer's test writes three lines to the standard output: printf's,
# one made with fputs, fprintf and fputc to stdout, and printf's again; they
# must come out whole and in this order, which shows that stdout is the
# stream printf writes to (on Windows each C library DLL gives that stream
# its own way: windows/start_msvcrt.c, windows/start_ucrtbase.c)
HOST_STDOUT_LINES = "STDOUT one: printf\nSTDOUT two: fputs, fprintf 2, fputc!\nSTDOUT three: printf\n"


def host_stdout_check(output):
    """(PASS or FAIL, the call, what) for the three lines in output"""
    return ("PASS" if HOST_STDOUT_LINES in output.replace("\r", "") else "FAIL", "stdout",
            "is printf's stream: what fputs, fprintf and fputc send to it comes out in its place")


# files with a write time of their own, in nanoseconds since 1970, for the
# file tests on both hosts (files_test.cpp's y:\\times, the host layer
# test's times folder under its root): two in one second, the later one a
# single unit of 100 ns before the next second, and one from 2000. The
# tests hold the same numbers in the game's units, so the Linux and the
# Windows program must read one time from one file. A link to
# the first has the first's time.
KEPT_TIMES = {"one.bin": 1766454400123456789, "two.bin": 1766454400999999999, "old.bin": 946684800000000199}
KEPT_TIMES_FOLDER = {"files_test": "y/times", "host_layer_test": "times"}


def make_kept_times(root, stem):
    """the mark of a test's fresh root; and the files of KEPT_TIMES for the
    two tests that read them (KEPT_TIMES_FOLDER), and for the file test a
    folder with a link whose file is gone"""
    mark_test_root(root)
    if stem not in KEPT_TIMES_FOLDER:
        return
    folder = root / KEPT_TIMES_FOLDER[stem]
    folder.mkdir(parents=True)
    for name, when in KEPT_TIMES.items():
        (folder / name).write_bytes(b"kept\n")
        os.utime(folder / name, ns=(when, when))
    (folder / "link.bin").symlink_to("one.bin")
    if stem == "files_test":
        # a folder with a file and a link whose file is gone, for the search
        links = root / "y" / "links"
        links.mkdir()
        (links / "here.bin").write_bytes(b"here\n")
        (links / "gone.bin").symlink_to("no such file")


def linux_start(exe, log, settings):
    """a test program started with these settings alone: (output, status)"""
    try:
        p = run([str(exe)], log, env=test_environment(**settings), timeout=60)
        return p.stdout, p.returncode
    except subprocess.TimeoutExpired:
        return "", "timeout"


def run_host_test(name, src, log, objs=()):
    """A test that is plain host C (a .c file): built with the runtime's own
    compiler and flags and linked with the host's libraries alone, since
    on Linux the calls it checks are the system's (or with the runtime's
    objects, for one of linux/)."""
    stem = src.stem
    obj, exe = OUT / (stem + ".o"), OUT / stem
    p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode != 0 or p.stderr.strip():
        print("%s: %s" % (name, "the test did not compile" if p.returncode else "warnings"))
        print(p.stderr.strip()[-3000:])
        return {"built": False, "calls": {}}
    p = run(LINK + [str(obj), *objs, "-lm", "-ldl", "-lpthread", "-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % name)
        print(p.stderr.strip()[-3000:])
        return {"built": False, "calls": {}}
    data = OUT / "root" / stem
    if data.exists():
        shutil.rmtree(data)
    data.mkdir(parents=True)
    make_kept_times(data, stem)
    try:
        p = run([str(exe)], log, env=test_environment(HALO2_PORT_ROOT=str(data), HOME=str(data / "home")), timeout=600)
        output, status = p.stdout, p.returncode
    except subprocess.TimeoutExpired:
        output, status = "", "timeout"
    calls = {}
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    if stem + ".c" == pathlib.Path(WINDOWS_HOST_TEST).name:
        state, call, what = host_stdout_check(output)
        calls.setdefault(call, []).append((state, what))
    for state, call, what in refusal_checks(lambda settings: linux_start(exe, log, settings)):
        calls.setdefault(call, []).append((state, what))
    (OUT / (stem + ".out")).write_text(output)
    return {"built": True, "calls": calls, "status": status, "done": "\ndone " in "\n" + output}


# Windows tests that run with the host's address randomisation off. With it
# on something of the host's sits in one of the program's fixed places
# (host_memory.h) in about 1 start in 11 under Wine, whose own host side
# shares the program's 32-bit space, and in 1 in 14 on Linux.
# The program then starts again by itself, so every test, the memory test
# among them, runs with it on, as a player's PC has it, but for the one
# that counts those starts
FIXED_LAYOUT = {"places_test.cpp"}
ADDR_NO_RANDOMIZE = 0x0040000


def no_randomisation():
    """in the test's process, before it starts: the host's address
    randomisation off (personality(2), Linux)"""
    import ctypes
    libc = ctypes.CDLL(None, use_errno=True)
    persona = libc.personality(0xffffffff)
    if persona != -1:
        libc.personality(persona | ADDR_NO_RANDOMIZE)


# a test whose standard error is checked too: a call that takes the
# output, the standard error and the run's mode (None on Linux) and gives
# (PASS or FAIL, the call, what) for each check
# a line of the fix-up's report of a place (sse_fixup.c)
FIXUP_LINE_RE = re.compile(r"^port runtime: sse fix-up: (0x[0-9a-f]{8}) (mov(?:ap|ntp)[sd]|movdqa|movntdq|(?!mov)[a-z]+[0-9a-z]*), "
                           r"a (?:load from|store to) 0x[0-9a-f]{8} \(xmm[0-7]\), made unaligned; move \d+; callers"
                           r"(?: 0x[0-9a-f]{8})*(?: \(none found\))?$")
# a count line of it, at 1000 moves and each power of ten after: the moves,
# the places, and the word (sse_fixup.c keeps 64 places)
FIXUP_COUNT_RE = re.compile(r"^port runtime: sse fix-up: (\d+) moves made unaligned so far, at (\d+) "
                            r"(place|places|places or more)$")
FIXUP_PLACES_KEPT = 64


# a line of the runtime's report of a stack overflow on Linux
# (sse_fixup.c): the thread, the instruction, the address, the stack pointer,
# the thread's stack kept by port_host_fault_stack and how far below its
# bottom the address lies, and the callers
STACK_OVERFLOW_LINE_RE = re.compile(
    r"^port runtime: stack overflow on thread \d+ \((the main thread|not the main thread)\): at 0x[0-9a-f]{8}, "
    r"address 0x[0-9a-f]{8}, stack pointer 0x[0-9a-f]{8}; the thread's stack 0x[0-9a-f]{8} to 0x[0-9a-f]{8} "
    r"\((\d+) KB\), the address (\d+) bytes below its bottom; callers((?: 0x[0-9a-f]{8})+| \(none found\))$")
STACK_OVERFLOW_REACH = 0x10000


def stack_overflow_checks(output, errors):
    """On Linux: the runtime's report of each stack overflow the test's
    children made (its NOTE line counts them), one whole line each, the
    address within 64 KB below the thread's kept stack, on the main thread
    and on the others as many times as counted."""
    counted = re.search(r"^NOTE stack overflow reports: (\d+) \(main thread (\d+), others (\d+)\)$", output, re.M)
    lines = [line for line in errors.splitlines() if line.startswith("port runtime: stack overflow on thread ")]
    matched = [STACK_OVERFLOW_LINE_RE.match(line) for line in lines]
    whole = [m for m in matched if m and int(m.group(3)) < STACK_OVERFLOW_REACH]
    if not counted:
        return [("FAIL", "port_host_fault_stack", "the test counted the stack overflows it made (no NOTE line)")]
    main = sum(1 for m in whole if m.group(1) == "the main thread")
    callers = sum(1 for m in whole if "none" not in m.group(4))
    return [("PASS" if len(lines) == int(counted.group(1)) and len(whole) == len(lines) else "FAIL",
             "port_host_fault_stack", "each stack overflow is reported in one whole line, its address within 64 KB "
             "below the thread's stack (%d lines, %d whole, %s made)" % (len(lines), len(whole), counted.group(1))),
            ("PASS" if main == int(counted.group(2)) and len(whole) - main == int(counted.group(3)) else "FAIL",
             "port_host_fault_stack", "on the main thread and on the others as made (%d and %d; %s and %s made)"
             % (main, len(whole) - main, counted.group(2), counted.group(3))),
            ("PASS" if whole and callers == len(whole) else "FAIL", "port_host_fault_stack",
             "each names callers from the frame pointer chain (%d of %d)" % (callers, len(whole)))]


def fixup_report_checks(output, errors, mode):
    """The fix-up's report on the test's standard error: every line of it
    whole, and a line for each place the test counted (its NOTE line; the
    Linux run's child adds one of its own); in the crash way, the
    start-up's crash report of the fault the fix-up left; on Linux the
    stack overflows' reports (stack_overflow_checks)."""
    lines = [line for line in errors.replace("\r", "").splitlines() if line.startswith("port runtime: sse fix-up: 0x")]
    matched = [FIXUP_LINE_RE.match(line) for line in lines]
    places = set(m.group(1) for m in matched if m)
    checks = [("PASS" if lines and all(matched) else "FAIL", "port_sse_fixup_install",
               "each place's report on the standard error is whole (%d lines)" % len(lines)),
              ("PASS" if lines and len(places) == len(lines) else "FAIL", "port_sse_fixup_install",
               "each place is reported once (%d lines, %d places)" % (len(lines), len(places)))]
    # the count lines, at 1000 moves and each power of ten after: one place
    # is "place", more "places", a full list "places or more";
    # the test makes 1000 moves at one place and then 10000 at two
    counts = [line for line in errors.replace("\r", "").splitlines()
              if line.startswith("port runtime: sse fix-up: ") and " moves made unaligned so far" in line]
    count_matched = [FIXUP_COUNT_RE.match(line) for line in counts]
    worded = [m for m in count_matched if m and m.group(3) == (
        "places or more" if int(m.group(2)) == FIXUP_PLACES_KEPT else "place" if int(m.group(2)) == 1 else "places")]
    said = set((m.group(1), m.group(2), m.group(3)) for m in worded)
    checks.append(("PASS" if counts and len(worded) == len(counts) else "FAIL", "port_sse_fixup_moves",
                   "each count line is whole, one place said \"place\" and more \"places\" (%d lines, %d worded so)"
                   % (len(counts), len(worded))))
    checks.append(("PASS" if ("1000", "1", "place") in said and ("10000", "2", "places") in said else "FAIL",
                   "port_sse_fixup_moves", "the count at 1000 moves says \"at 1 place\" and at 10000 \"at 2 places\""))
    counted = re.search(r"^NOTE moves made: (\d+), at (\d+) places$", output, re.M)
    if counted:
        checks.append(("PASS" if len(places) >= int(counted.group(2)) else "FAIL", "port_sse_fixup_moves",
                       "the standard error names every place counted (%d named, %s counted)"
                       % (len(places), counted.group(2))))
    if mode == "crash":
        checks.append(("PASS" if "port windows: crash: exception 0xc0000005 at " in errors else "FAIL",
                       "port_sse_fixup_install", "the fault it left is the crash report's"))
    if "NOTE stack overflow reports: " in output or "port runtime: stack overflow on thread " in errors:
        checks += stack_overflow_checks(output, errors.replace("\r", ""))
    return checks


# the line console.c writes when the game asks for the dashboard, with the
# launch data console_test.cpp gives (the online menu's reason, 9)
DASHBOARD_LINE = ("port runtime: the game asked for the dashboard (reason 9, context 1, parameters 2 3): its online "
                  "menu page; the port has no dashboard, so the program ends through exit with status 0")


# and the one for the player, who chose that page
DASHBOARD_PLAYER_LINE = r"port runtime: the game asked for the console's page for online accounts\. .*, and the game has ended\. .+"


def dashboard_line_checks(output, errors, mode):
    """the dashboard's end says so on the standard error, once"""
    lines = errors.replace("\r", "").splitlines()
    return [("PASS" if lines.count(DASHBOARD_LINE) == 1 else "FAIL", "XLaunchNewImage",
             "NULL (the dashboard) says so on the standard error, with the launch data's reason, context and "
             "parameters and the page the reason names"),
            ("PASS" if sum(re.fullmatch(DASHBOARD_PLAYER_LINE, line) is not None for line in lines) == 1 else "FAIL",
             "XLaunchNewImage", "NULL (the dashboard) tells the player in words why the game has ended")]


# the lines drives.c writes, by drives_test.cpp's mode and in its order: the
# folder under the test's root, and how the line begins and goes on after the
# folder's name (None: a line the test writes between them). The two sizes
# are the host's.
DRIVES_NEXT = r"\. (Make room|Give your account|End programs|Plug it in|Close the other)|until it is back: plug it in"   # what to do, in every line
DRIVES_LINES = {
    None: [
        ("full", "the disk of ", " is full: the game could not write its copy of a map, its settings or a level's checkpoint there."),
        ("full", "the disk of ", " is full: the profile or the saved game could not be written, "),
        ("forbidden", "the game may not write in ", ", where it keeps its settings and its copies of the maps."),
        ("forbidden", "the game may not write in ", ", so it can keep no profile and no saved game, "),
        ("held", "a file in ", " could not be opened for writing: another program holds it, "),
        ("failing", "", " cannot be read: "),
        (None, "-- the folder is there now", ""),
        ("copy", "the folder of your copy of the game, ", ", is no longer there: its drive was unplugged, "),
        ("stick", "the folder ", " is no longer there: its drive was unplugged, "),
    ],
    "small": [("SMALL", "the disk of ", " has little free, and the game may take 754 MB more there ")],
    "small-both": [("SMALL", "the disk of ", " has little free, and the game may take 1.4 GB more there ")],
    "second": [("z", "another copy of the game runs with ", ": two would write over each other's maps ")],
    "second-saves": [("shared", "another copy of the game runs with ", ": two would write over each other's maps ")],
    "second-maps": [("shared", "another copy of the game runs with ", ": two would write over each other's maps ")],
    "one-folder": [],
    "keep": [],
    "ending": [],
    "look": [("forbidden", "the game may not write in ", ", so it can keep no profile and no saved game, ")],
}
# the last line of the runs in which the game asks for the console's page for
# making room for its saves, by mode; FOLDER is the one of u:
DRIVES_ROOM_LINES = {
    "room": r"the disk of FOLDER is full: the game wants ([0-9.]+) MB for what it saves and ([0-9.]+) MB are free "
            r"there, so ([0-9.]+) MB are missing\. .* so the game has ended\. Make room on that disk \(the 2 profiles and other "
            r"saves in that folder take 0\.3 MB\) and start the game again, or take the page's other choice, .*",
    "room-now": r"the game could not save in FOLDER, and has ended\. There is room now \([0-9.]+ MB free\) and it may write "
                r"there: start it again\.",
    "room-forbidden": r"the game cannot write in FOLDER \([^)]+\), so it can keep no profile and no saved game, and it has "
                      r"ended\. .*",
    "room-many": r"there are as many profiles and other saves in FOLDER as the game can list: 2\. .* so the game has ended\. "
                 r"Start it again and delete those .*",
}
DRIVES_PREFIX = "port runtime: drives: "
# drives_test.cpp's runs on both hosts, as WINDOWS_TEST_RUNS has them: (what
# the run shows, its extra environment). ROOT stands for the test's root,
# SMALL for a folder made on a small disk (no run where the host has none)
DRIVES_RUNS = [
    (None, {}),
    ("a disk with little room", {"HALO2_PORT_TEST_MODE": "small", "HALO2_PORT_DRIVE_N": "SMALL"}),
    ("a disk with little room for every copy", {"HALO2_PORT_TEST_MODE": "small-both", "HALO2_PORT_DRIVE_N": "SMALL",
                                                "HALO2_PORT_DRIVE_Z": "SMALL"}),
    ("a second copy of the game", {"HALO2_PORT_TEST_MODE": "second"}),
    ("a second copy with the first one's saved games", {"HALO2_PORT_TEST_MODE": "second-saves", "HALO2_PORT_DRIVE_U": "ROOT/shared"}),
    ("a second copy with the first one's maps", {"HALO2_PORT_TEST_MODE": "second-maps", "HALO2_PORT_DRIVE_N": "ROOT/shared"}),
    ("every drive in one folder", {"HALO2_PORT_TEST_MODE": "one-folder", "HALO2_PORT_DRIVE_Z": "ROOT/shared",
                                   "HALO2_PORT_DRIVE_N": "ROOT/shared", "HALO2_PORT_DRIVE_U": "ROOT/shared/."}),
    ("the copies of an earlier start kept", {"HALO2_PORT_TEST_MODE": "keep", "HALO2_PORT_KEEP_COPIES": "1"}),
    ("a second copy while the first is still ending", {"HALO2_PORT_TEST_MODE": "ending"}),
    ("the look before the game", {"HALO2_PORT_TEST_MODE": "look", "HALO2_PORT_DATA_CHECK": "1",
                                  "HALO2_PORT_DRIVE_U": "ROOT/forbidden", "HALO2_PORT_DRIVE_Z": "ROOT/failing"}),
    ("too little room for a save", {"HALO2_PORT_TEST_MODE": "room", "HALO2_PORT_DRIVE_U": "SMALL"}),
    ("room for a save after all", {"HALO2_PORT_TEST_MODE": "room-now", "HALO2_PORT_DRIVE_U": "ROOT/shared"}),
    ("no right to write a save", {"HALO2_PORT_TEST_MODE": "room-forbidden", "HALO2_PORT_DRIVE_U": "ROOT/forbidden"}),
    ("as many saves as the game can list", {"HALO2_PORT_TEST_MODE": "room-many", "HALO2_PORT_DRIVE_U": "ROOT/shared"}),
]
# the second copy's exit status, which a start file may look for
DRIVES_STATUS = {"second": 2, "second-saves": 2, "second-maps": 2}
# a small disk, for the look at the room the copies of the maps may take: a
# folder of the host's that anyone may write in, on a disk of its own
DRIVES_SMALL_DISKS = ("/run/lock", "/dev/shm", "/tmp")


def small_folder():
    """a folder of a test's own on the small disk"""
    folder = tempfile.mkdtemp(prefix="port-runtime-test-", dir=small_disk())
    mark_test_root(folder)
    return folder


def small_disk():
    """a folder with less free room than the copies of the maps may take (they
    take 1.5 GB), or None"""
    for folder in DRIVES_SMALL_DISKS:
        try:
            disk = os.statvfs(folder)
        except OSError:
            continue
        if os.access(folder, os.W_OK) and 0 < disk.f_bavail * disk.f_frsize < 1000000000:
            return folder
    return None


def run_settings(extra, root, small, prefix=""):
    """a run's extra environment with ROOT and SMALL put in"""
    return {name: prefix + small if value == "SMALL" else
            prefix + str(root) + value[4:] if value.startswith("ROOT") else value for name, value in extra.items()}


def make_drives_folders(root, stem):
    """the folders drives_test.cpp reads: files on a full device, a folder
    nobody may write in, a file nobody may open, a file that cannot be read,
    and saved games"""
    if stem != "drives_test":
        return
    for name in ("full", "forbidden", "held", "failing"):
        (root / name).mkdir()
    for name in ("cache004.map", "profile"):
        (root / "full" / name).symlink_to("/dev/full")
    (root / "held" / "cache003.map").write_bytes(b"")
    (root / "held" / "cache003.map").chmod(0)
    (root / "failing" / "a.map").symlink_to("/proc/self/mem")
    (root / "forbidden").chmod(0o555)
    # saved games as an earlier program left them (console.c,
    # port_saves_start): two it was ended in the middle of making, a whole
    # one, one that another program may be making just now, two that a folder
    # kept the same on two PCs has not whole yet, two with empty files, one of
    # them with a byte in another, a folder with a name the runtime gives
    # none, and a file with a save folder's name; then two whose files have
    # nothing in them, a new name whose campaign is a copy of the whole
    # save's, and one with a campaign that is its own
    (root / "u").mkdir()
    long_ago, today = time.time() - 2 * 86400, time.time() - 3600
    for name, files, when in (("00000001", ("savename.port",), long_ago), ("00000002", (), long_ago),
                              ("00000003", ("savename.port", "profile"), long_ago),
                              ("00000004", ("savename.port",), time.time() + 3600), ("Halo", ("savename.port",), long_ago),
                              ("00000006", ("savename.port",), today), ("00000007", ("savename.port", "profile="), today),
                              ("00000008", ("savename.port", "SaveImage.xbx", "profile="), long_ago),
                              ("00000009", ("savename.port", "profile=", "other"), long_ago)):
        folder = root / "u" / name
        folder.mkdir()
        for file in files:
            (folder / file.rstrip("=")).write_bytes(b"" if file.endswith("=") else name.encode("utf-16-le"))   # "=": empty
        os.utime(folder, (when, when))
    (root / "u" / "00000005").write_bytes(b"")
    os.utime(root / "u" / "00000005", (long_ago, long_ago))
    (root / "u" / "00000003" / "auxilary.bin").write_bytes(b"campaign" * 8)
    for name, profile, campaign in (("0000000A", b"\0" * 500, b""), ("0000000B", b"\0" * 500, b"campaign" * 8),
                                    ("0000000C", b"\0" * 500, b"another " * 8)):
        folder = root / "u" / name
        folder.mkdir()
        for file, data in (("savename.port", name.encode("utf-16-le")), ("SaveImage.xbx", b"picture"), ("profile", profile),
                           ("auxilary.bin", campaign)):
            if data:
                (folder / file).write_bytes(data)
        os.utime(folder, (long_ago, long_ago))


def room_line_checks(output, lines, mode):
    """the last line says which folder it is, and the sizes in it agree with
    each other and with the blocks the test asked for"""
    line = lines[-1] if lines else ""
    m = re.fullmatch(DRIVES_ROOM_LINES[mode].replace("FOLDER", r"(?P<folder>\S.*?)"), line)
    folder = m.group("folder") if m else ""
    ends = {"room-forbidden": "/forbidden", "room-now": "/shared", "room-many": "/shared"}.get(mode)
    good = bool(m) and (folder.endswith(ends) if ends else "port-runtime-test-" in folder)
    if good and mode == "room":
        wants, free, missing = (float(m.group(i)) for i in (2, 3, 4))
        blocks = re.search(r"^BLOCKS (\d+)", output, re.M)
        good = bool(blocks) and abs(wants - int(blocks.group(1)) * 0x4000 / 1e6) < 0.11 and \
            abs(free + missing - wants) < 0.01 and missing > 1.5
    return [("PASS" if good else "FAIL", "XLaunchNewImage", "tells the player why the page for making room ended the game%s"
             % ("" if good else " (it says: %s)" % (line or "nothing")))]


def drives_line_checks(output, errors, mode):
    """drives.c says each reason once, in the order the test meets them, with
    the folder's name, and nothing else"""
    root = re.search(r"^ROOT (.*)$", output.replace("\r", ""), re.M)
    root = root.group(1).replace("\\", "/") if root else ""
    lines = [line[len(DRIVES_PREFIX):].replace("\\", "/") for line in errors.replace("\r", "").splitlines()
             if line.startswith(DRIVES_PREFIX)]
    if mode in DRIVES_ROOM_LINES:
        return room_line_checks(output, lines, mode)
    want = DRIVES_LINES[mode]
    if not (mode or "").startswith("small"):
        # the host's own disk may be too full for the copies of the maps
        lines = [line for line in lines if " free, and the game may take " not in line]
    checks = []
    for i, (folder, begins, goes_on) in enumerate(want):
        line = lines[i] if i < len(lines) else ""
        if folder is None:
            if line != begins:
                checks.append(("FAIL", "port_drive_fault", "says nothing of a folder that was never there (it says: %s)"
                               % line))
            continue
        if folder == "SMALL":
            good = re.match(r"^the disk of \S+ has \d+ MB free" + re.escape(goes_on.replace(" has little free", "")), line)
        else:
            good = line.startswith(begins + root + "/" + folder + goes_on)
            if mode in DRIVES_STATUS:   # and the setting that gives this copy another folder
                good = good and line.endswith("a folder of its own with the setting HALO2_PORT_%s." % {
                    "second": "ROOT", "second-saves": "DRIVE_U", "second-maps": "DRIVE_N"}[mode])
        good = good and bool(re.search(DRIVES_NEXT, line))
        checks.append(("PASS" if good else "FAIL", "port_drive_fault", "says for the folder '%s': %s...%s%s" % (
            folder, begins, goes_on, "" if good else " (it says: %s)" % (line or "nothing"))))
    checks.append(("PASS" if len(lines) == len(want) else "FAIL", "port_drive_fault",
                   "says each reason once: %d lines of %d" % (len(lines), len(want))))
    return checks


def user_folder_line_checks(output, errors, mode):
    """paths.c says once where the saves are for a user Windows names no
    folder for, and nothing where it names one"""
    told = re.findall(r"port runtime: Windows names no folder for this user's files: .* are in [A-Z]:\\.*\\halo2-port \(", errors)
    good = len(told) == (mode == "no-user-folder")
    return [("PASS" if good else "FAIL", "port_root_folder", "says where the saves are only where Windows names no folder "
             "for them (said %d times)" % len(told))]


# the crash report's line after a stack overflow (windows/start.c, written
# by the filter's own thread): the exception, its address and twelve
# callers (a function that calls itself fills the stack with them)
OVERFLOW_LINE_RE = re.compile(r"^port windows: crash: exception 0xc00000fd at 0x[0-9a-f]{8} \(image base "
                              r"0x[0-9a-f]{8}\); stack: 0x[0-9a-f]{8}(?: 0x[0-9a-f]{8}){11}$")


def overflow_report_checks(output, errors, mode):
    """In the gamepad test's stack overflow ways: the crash report is one
    line on the standard error, the exception's with its callers, and
    nothing of the filter's fallback (the filter's own thread wrote it and
    ended the program)."""
    if mode not in ("overflow", "overflow-thread"):
        return []
    lines = [line for line in errors.replace("\r", "").splitlines() if line.startswith("port windows: crash: ")]
    return [("PASS" if len(lines) == 1 and OVERFLOW_LINE_RE.match(lines[0]) else "FAIL", "port_windows_stack_room",
             "the stack overflow's report is one line, the exception's with its callers (%d lines)" % len(lines))]


# the crash report's own line for a crash inside code written at run time
# (windows/start.c; memory_test.cpp's crash way: byte 0x1230 of its block)
WRITTEN_CODE_LINE_RE = re.compile(r"^port windows: the crash is in written code: (0x[0-9a-f]{8}) is byte 0x00001230 of "
                                  r"the block \"port test code\"$")


# the runtime's line where the game's fixed memory cannot be had for want
# of addresses above 2 GB (memory.c; memory_test.cpp's "low" way)
LOW_MEMORY_WORDS = "port runtime: the game cannot run on this Windows"
LOW_MEMORY_LINE_RE = re.compile("^" + LOW_MEMORY_WORDS + r": it needs a 64-bit one, and this is a 32-bit one\. \(The game's "
                                r"memory, 0x80061000 to 0x83145000, lies past the highest address this system gives the "
                                r"program, 0x7ffeffff\.\)$")


def closed_gamepad_checks(output, errors, mode):
    """the Linux backend's line about a gamepad the user may not read: once,
    and none about a keyboard"""
    if mode != "unreadable" or "NOTE unreadable: not tried" in output:
        return []
    told = re.findall(r"^port runtime: gamepads: a gamepad is plugged in \((\w+)\) that your account may not read", errors, re.M)
    return [("PASS" if told == ["event7"] else "FAIL", "port_evdev_attach",
             "a gamepad the user may not read is named once, a keyboard is not (%s)" % (", ".join(told) or "none"))]


def map_line_checks(output, errors, mode):
    """what the Linux backend says of a pad with buttons of its own numbers, and of a player's lines that are none for it"""
    lines = [line[len("port runtime: gamepads: "):] for line in errors.splitlines() if line.startswith("port runtime: gamepads: ")]
    if mode == "no-line":
        want = [r"HALO2_PORT_GAMEPAD_MAP has lines for another system alone\. Copy .* platform:Linux ",
                r"a gamepad or joystick is plugged in \(7777:0001\) that numbers .* HALO2_PORT_GAMEPAD_MAP, the one with 777700000100 in"]
    elif mode in ("editors", "editors-16"):
        want = [r"HALO2_PORT_GAMEPAD_MAP has no line that can be read\. Copy ", r"the gamepad in port 1 follows the map "]
    else:
        return []
    return [("PASS" if len(lines) == len(want) and all(map(re.match, want, lines)) else "FAIL", "port_evdev_attach",
             "says once why a player's line does nothing, and names a pad that needs one (%s)" % " / ".join(lines))]


def joypad_line_checks(errors):
    """the same on Windows: lines for another way to read pads, and a file with none"""
    lines = re.findall(r"^port runtime: gamepads: (HALO2_PORT_GAMEPAD_MAP\w* has .*)", errors.replace("\r", ""), re.M)
    good = len(lines) == 2 and lines[0].startswith("HALO2_PORT_GAMEPAD_MAP has lines alone that number") and lines[1].startswith(
        "HALO2_PORT_GAMEPAD_MAP_FILE has no line that can be read. Copy")
    return [("PASS" if good else "FAIL", "XGetDeviceChanges", "says once why a player's lines do nothing (%s)" % " / ".join(lines))]


def gamepad_line_checks(output, errors, mode):
    """the backend's line about a pad that Windows has and its gamepad library
    does not know: one for each model, once, and none while a gamepad plays"""
    if (mode or "").startswith("switch"):
        said = [len(re.findall(r"port runtime: gamepads: (?:a|the) Switch Pro Controller \(057e:2009\) " + words, errors)) for words in (
            r"plays in port \d", "is plugged in and does not answer", "takes nothing for its motors", "")]
        wanted = {"switch": [4, 0, 0, 4], "switch-silent": [5, 1, 1, 7], "switch-end": [2, 0, 0, 2], "switch-crash": [2, 0, 0, 2]}[mode]
        return [("PASS" if said == wanted else "FAIL", "port_report_pads_search",
                 "what is said of the pads (it plays: %d, it does not answer: %d, its motors are kept: %d, all lines: %d)" % tuple(said))]
    if (mode or "").startswith("playstation"):
        said = [(name, len(re.findall(words, errors.replace("\r", "")))) for name, words in (
            ("it plays", r"a PlayStation gamepad \(054c:0(?:ce6|9cc|ba0)\) plays in port \d"),
            ("it is there beside an Xbox pad", r"a PlayStation gamepad \(054c:0ce6\) is there beside an Xbox pad"),
            ("it is that one", r"the PlayStation gamepad \(054c:0ce6\) in port 1 is shown to Windows as an Xbox pad too"),
            ("its form is its own", r"a PlayStation gamepad \(054c:0ce6\) reports in a form of its own"),
            ("nobody knows it", r"gamepad library does not know"),
            ("its motors are kept", r"the PlayStation gamepad \(054c:09cc\) takes nothing for its motors"),
            ("it refuses them", r"the PlayStation gamepad \(054c:(?:09cc|0ce6)\) refuses what its motors are sent"))]
        wanted = {"playstation": [6, 0, 0, 0, 0, 1, 1], "playstation-beside": [5, 3, 1, 0, 0, 0, 0],
                  "playstation-form": [1, 0, 0, 1, 0, 0, 0], "playstation-wireless": [3, 0, 0, 0, 0, 0, 0],
                  "playstation-crash": [1, 0, 0, 0, 0, 0, 0], "playstation-kept": [1, 0, 0, 0, 0, 0, 0],
                  "playstation-adapter": [3, 0, 0, 0, 0, 0, 0], "playstation-busy": [3, 0, 0, 0, 0, 0, 1]}[mode]
        return [("PASS" if [n for _, n in said] == wanted else "FAIL", "port_report_pads_search",
                 "what is said of the pads (%s)" % ", ".join("%s: %d" % one for one in said))]
    if mode == "others":
        lines = re.findall(r"\((\w+:\w+)\) that its .* the one with (\w+) in its first word\.", errors.replace("\r", ""))
        if lines != [("1234:0003", "341200000300"), ("1234:0004", "341200000400")]:
            return [("FAIL", "port_host_other_gamepads", "says which line such a pad needs (%s)" % lines)]
        if "HALO2_PORT_GAMEPAD_MAP has" in errors:
            return joypad_line_checks(errors)
    if mode not in ("others", "others-playing"):
        return overflow_report_checks(output, errors, mode)
    kept = len(re.findall(r"a PlayStation gamepad \(054c:0ce6\) is plugged in, but another program keeps", errors))
    told = re.findall(r"^port runtime: gamepads: Windows has a gamepad or joystick \((\w+:\w+)\) that its gamepad library does not "
                      r"know and the port has no list of buttons for", errors.replace("\r", ""), re.M)
    if mode == "others":
        return [("PASS" if told == ["1234:0003", "1234:0004"] and kept == 2 else "FAIL", "port_host_other_gamepads",
                 "each pad the game cannot use is named once (%s; %d that another program keeps)" % (", ".join(told) or "none", kept))]
    return [("PASS" if not told and kept == 2 else "FAIL", "port_host_other_gamepads",
             "nothing is said of a pad the library does not know while another plays (%s; %d that another program keeps)" % (
                 ", ".join(told) or "none", kept))]


def written_code_report_checks(output, errors, mode):
    """In the memory test's crash way: the crash report's line (a read of
    address 0x10), and right after it the line that names the block, with
    the same address. In its way without addresses above 2 GB: the line
    that says what the game needs, once; in every other way, no such
    line."""
    if mode == "low":
        said = [line for line in errors.replace("\r", "").splitlines() if line.startswith(("port runtime: the game's", LOW_MEMORY_WORDS))]
        return [("PASS" if len(said) == 1 and LOW_MEMORY_LINE_RE.match(said[0]) else "FAIL", "XPhysicalAlloc",
                 "says once that the system gives the program no such address and that the game needs a 64-bit "
                 "Windows")]
    if mode != "crash":
        # the test asks for the two addresses again while it has them: that
        # is no fault of the host's
        return [("PASS" if "port runtime: the game's memory" not in errors and LOW_MEMORY_WORDS not in errors else "FAIL", "XPhysicalAlloc",
                 "says nothing where the memory can be had"),
                ("PASS" if "port runtime: the graphics memory's" not in errors else "FAIL",
                 "port_host_map_twin", "says nothing of its own block at the second address")]
    lines = errors.replace("\r", "").splitlines()
    at = [i for i, line in enumerate(lines) if WINDOWS_CRASH_AT.match(line)]
    named = [WRITTEN_CODE_LINE_RE.match(line) for line in lines[at[0] + 1:at[0] + 2]] if at else []
    return [("PASS" if len(at) == 1 and named and named[0] and "; reading 0x00000010" in lines[at[0]] and
             named[0].group(1) == WINDOWS_CRASH_AT.match(lines[at[0]]).group(1) else "FAIL",
             "port_host_code_memory_name", "a crash in written code is reported with the block's name and the "
             "address's place in it, right after the crash's line")]


# places_test.cpp's runs: (what the run shows, its extra environment).
# PORT_TEST_SITS is where something of the host's sits and in how many of the
# program's first starts. On Linux every start is laid out anew, so what sits
# there in each start stays; on Windows a new process has its places before
# anything else is in it
PLACES_SITS = "the second view's place taken as the program starts"
PLACES_RUNS_LINUX = [
    (None, {}),
    (PLACES_SITS, {"HALO2_PORT_TEST_MODE": "once", "PORT_TEST_SITS": "f3800000 1", "PORT_TEST_AGAIN": "1"}),
    ("the first view's place taken", {"HALO2_PORT_TEST_MODE": "first", "PORT_TEST_SITS": "83800000 1", "PORT_TEST_AGAIN": "1"}),
    ("the game's memory taken", {"HALO2_PORT_TEST_MODE": "game", "PORT_TEST_SITS": "81000000 1", "PORT_TEST_AGAIN": "1"}),
    ("taken in three starts", {"HALO2_PORT_TEST_MODE": "three", "PORT_TEST_SITS": "f3800000 3", "PORT_TEST_AGAIN": "3+"}),
    ("no leave to choose the layout", {"HALO2_PORT_TEST_MODE": "no-leave", "PORT_TEST_SITS": "f3800000 2",
                                       "PORT_TEST_AGAIN": "2+", "PORT_TEST_NO_PERSONALITY": "1"}),
    ("a stack of 200 MB allowed and the layout not random", {"HALO2_PORT_TEST_MODE": "stack", "PORT_TEST_AGAIN": "1"}),
    ("the program's own status", {"HALO2_PORT_TEST_MODE": "status", "PORT_TEST_SITS": "f3800000 1", "PORT_TEST_AGAIN": "1"}),
    ("taken in every start", {"HALO2_PORT_TEST_MODE": "lacking", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "20"}),
]
PLACES_RUNS_WINDOWS = [
    (None, {"PORT_TEST_AGAIN": "0"}),
    (PLACES_SITS, {"HALO2_PORT_TEST_MODE": "once", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("the first view's place taken", {"HALO2_PORT_TEST_MODE": "first", "PORT_TEST_SITS": "83800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("the game's memory taken", {"HALO2_PORT_TEST_MODE": "game", "PORT_TEST_SITS": "81000000 1000", "PORT_TEST_AGAIN": "1"}),
    ("the program's own status", {"HALO2_PORT_TEST_MODE": "status", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("a crash after the new start", {"HALO2_PORT_TEST_MODE": "crash", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("Ctrl+C after the new start", {"HALO2_PORT_TEST_MODE": "interrupt", "PORT_TEST_SITS": "f3800000 1000",
                                    "PORT_TEST_AGAIN": "1"}),
    ("the first process ended from outside", {"HALO2_PORT_TEST_MODE": "ended", "PORT_TEST_SITS": "f3800000 1000",
                                              "PORT_TEST_AGAIN": "1"}),
    ("the text window closed, the first process asked first", {
        "HALO2_PORT_TEST_MODE": "closed", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("started by a shortcut's key", {"HALO2_PORT_TEST_MODE": "key", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_KEY": "1",
                                     "PORT_TEST_AGAIN": "1"}),
    ("on a Windows that knows one job for a process", {"HALO2_PORT_TEST_MODE": "one-job", "PORT_TEST_SITS": "f3800000 1000",
                                                       "PORT_TEST_ONE_JOB": "1", "PORT_TEST_AGAIN": "1"}),
    ("taken in three new processes from their making", {"HALO2_PORT_TEST_MODE": "stopped", "PORT_TEST_SITS": "f3800000 1000",
                                                        "PORT_TEST_STOPPED": "3", "PORT_TEST_AGAIN": "4"}),
    ("taken in every new process", {"HALO2_PORT_TEST_MODE": "lacking", "PORT_TEST_SITS": "f3800000 1000",
                                    "PORT_TEST_STOPPED": "1000", "PORT_TEST_AGAIN": "20"}),
    ("taken from its first byte on, and all new starts made before", {
        "HALO2_PORT_TEST_MODE": "lacking", "PORT_TEST_SITS": "f3140000 1000", "PORT_TEST_AGAIN": "20",
        "HALO2_PORT_START_AGAIN": "20 other memory of the program sits there"}),
]
# the stack's room a run is given (its soft limit, in bytes), by mode, with
# the host's address randomisation off: the libraries then lie in the second
# view's place every time, until the runtime lowers the limit
PLACES_STACK = {"stack": 200 << 20}
PLACES_STATUS = {"status": 37, "lacking": 2, "ended": 41, "closed": 42}
# the runs whose standard error is read this many seconds after their end:
# a second process that is still there says so on it
PLACES_LATE = {"ended": 4, "closed": 4}
# the words a test is started with
TEST_WORDS = {"places_test.cpp": ["a word", 'a "quoted\\ one\\', ""]}
PLACES_HOLDER = r"\S.* sits there"
PLACES_AGAIN_RE = re.compile(r"^port runtime: a fixed place of the program was taken as it started \((%s)\), so it started "
                             r"again by itself and has it now \((\d+) more starts?\)$" % PLACES_HOLDER, re.M)
PLACES_TAKEN_RE = re.compile(r"^port runtime: the graphics memory's fixed place \(0xf314[05]000 to 0xf4000000\) is taken: "
                             r"%s, after 20 more starts; the game cannot run without it\. \S.*\.$" % PLACES_HOLDER, re.M)


def places_line_checks(output, errors, mode):
    """the runtime's words on its fixed places: on Windows one line when the
    program had to start again, on Linux, where a start in some dozen does,
    none; one that says what sits there and that the game cannot run when no
    start helped; and nothing else"""
    errors = errors.replace("\r", "")
    said = [line for line in errors.splitlines() if line.startswith("port runtime: ")]
    host = re.search(r"^on (Linux|Windows), (\d+) more starts$", output, re.M)
    lacking = mode == "lacking"
    new = 1 if host and host.group(1) == "Windows" and host.group(2) != "0" and not lacking else 0
    lines = PLACES_AGAIN_RE.findall(errors)
    checks = [("PASS" if host and len(lines) == new and (not new or lines[0][1] == host.group(2)) else "FAIL",
               "port_host_places_again", "the standard error says so once on Windows, and not on Linux"),
              ("PASS" if len(PLACES_TAKEN_RE.findall(errors)) == (1 if lacking else 0) else "FAIL", "port_host_map_twin",
               "says once what sits in the place when no start helped, else nothing"),
              ("PASS" if len(said) == new + (1 if lacking else 0) else "FAIL", "port_host_places", "and nothing else is said")]
    if mode == "interrupt":
        checks.append(("PASS" if errors.count("port windows: Ctrl+C; the program ends through exit") == 1 else "FAIL",
                       "port_host_places_again", "one of the two processes answers Ctrl+C"))
    if mode == "ended":
        checks.append(("FAIL" if "the second process still runs" in errors else "PASS",
                       "port_host_places_again", "the second process ends with the first"))
    if mode == "closed":
        checks.append(("PASS" if "the second process goes on" in errors and "the first process did not answer" not in errors
                       and "could not be made" not in errors else "FAIL", "port_host_places_again",
                       "at the text window's closing the second process is not ended with the first"))
    if mode == "crash":
        checks.append(("PASS" if errors.count("port windows: crash: exception 0xc0000005") == 1 else "FAIL",
                       "port_host_places_again", "a crash is reported once"))
    return checks


# finish_test.cpp's runs, on both hosts: the program ended in the middle of
# a save, by what (HALO2_PORT_TEST_MODE), and how long the end may wait, in
# milliseconds (files.c: 250 quiet after a save, no new one after 1,000,
# 3,000 at most), with room for a busy host above and for the clocks'
# rounding below
FINISH_RUNS = [
    ("the window closed in the middle of a save", {"HALO2_PORT_TEST_MODE": "window"}),
    ("the program ended in the middle of a save", {"HALO2_PORT_TEST_MODE": "exit"}),
    ("one save after another without end", {"HALO2_PORT_TEST_MODE": "again"}),
    ("a map copied, no save", {"HALO2_PORT_TEST_MODE": "copy"}),
    ("a save nobody goes on with", {"HALO2_PORT_TEST_MODE": "stuck"}),
    ("the first write of all by an exit-time function", {"HALO2_PORT_TEST_MODE": "late"}),
]
FINISH_STATUS = {"window": 0xC000013A, "exit": 38, "again": 38, "copy": 38, "stuck": 38, "late": 38}
FINISH_WAITS = {"exit": (240, 3000), "again": (990, 3000), "copy": (0, 990), "stuck": (2990, 9000)}
FINISH_PIECES, FINISH_WORDS, FINISH_MARK = 16, 64, b"WHOLE SAVE\0"


def finish_save(path):
    """the number of a whole save finish_test.cpp wrote, or what is wrong"""
    data = path.read_bytes()
    body = FINISH_PIECES * FINISH_WORDS * 4
    numbers = sorted({int.from_bytes(data[i:i + 4], "little") for i in range(0, min(len(data), body), 4)})
    if len(data) != body + len(FINISH_MARK) or data[body:] != FINISH_MARK or len(numbers) != 1:
        return "cut: %d bytes, of the saves %s" % (len(data), numbers)
    return numbers[0]


def finish_file_checks(root, output, mode):
    """what the player finds after finish_test.cpp has ended: the save under
    way is whole and the new one, the next has its file if it has its
    folder, and the end waited as long as it had to and no longer"""
    checks = []
    drive = next((d for d in (root / "u", root / "U") if d.is_dir()), root / "u")
    if mode in ("window", "exit", "again"):
        found = finish_save(drive / "profile")
        checks.append(("PASS" if found in (range(2, 10000) if mode == "again" else (2,)) else "FAIL", "WriteFile",
                       "the save under way at the end is whole, and the new one%s" % (
                           "" if isinstance(found, int) else " (%s)" % found)))
    if mode in ("window", "exit"):
        folders = [f for f in drive.iterdir() if f.is_dir() and (f / "SaveMeta.xbx").exists() or
                   f.is_dir() and any(f.iterdir())]
        files = [finish_save(f / "profile") if (f / "profile").exists() else "no file" for f in folders]
        checks.append(("PASS" if files == [3] else "FAIL", "XCreateSaveGame",
                       "a save made at the end has its folder and its whole file%s" % (
                           "" if files == [3] else " (%s)" % files)))
    if mode == "late":
        said = "a save at the end is made" in output
        found = finish_save(drive / "late") if (drive / "late").exists() else "no file"
        checks.append(("PASS" if said and found == 4 else "FAIL", "port_writing_begin",
                       "a file an exit-time function writes is whole, while another thread begins the first of "
                       "all%s" % ("" if said and found == 4 else " (%s)" % found)))
    if mode in FINISH_WAITS:
        least, most = FINISH_WAITS[mode]
        said = re.search(r"^the end waited (\d+) ms$", output, re.M)
        checks.append(("PASS" if said and least <= int(said.group(1)) <= most else "FAIL", "port_files_finish",
                       "the end waits %d to %d ms%s" % (least, most, "" if said and least <= int(said.group(1)) <= most else
                                                       " (%s)" % (said.group(1) if said else "no line"))))
    return checks


# a test whose files are looked at after its end: a call that takes the
# run's root, its output and its mode and gives checks as ERROR_CHECKS does
# log_test.cpp's runs on both hosts, and Linux's own
LOG_RUNS = [
    ("past the limit, twice", {"HALO2_PORT_TEST_MODE": "long", "HALO2_PORT_LOG_MB": "1"}),
    ("two threads at once", {"HALO2_PORT_TEST_MODE": "two", "HALO2_PORT_LOG_MB": "1"}),
    ("no setting", {"HALO2_PORT_TEST_MODE": "whole"}),
    ("no limit", {"HALO2_PORT_TEST_MODE": "whole", "HALO2_PORT_LOG_MB": "0"}),
    ("a limit that is no number", {"HALO2_PORT_TEST_MODE": "wrong", "HALO2_PORT_LOG_MB": "1 MB"}),
    ("a crash while the middle is taken out", {"HALO2_PORT_TEST_MODE": "crash", "HALO2_PORT_LOG_MB": "1"}),
    ("the settings of the start", {
        "HALO2_PORT_TEST_MODE": "whole", "HALO2_PORT_LOG_MB": "0", "HALO2_PORT_RASTER_HALF": "1", "HALO2_PORT_DRAW_FRAMES": "10s",
        "HALO2_PORT_WIDESCREEN": "1", "HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_VULKAN_PIPELINES": "1024,2.5",
        "HALO2_PORT_VULKAN_DEVICE": "someone", "HALO2_PORT_LANGUAGE": "", "HALO2_PORT_SHAPES": "folder/of/somebody",
        "PORT_ONLINE_ADDRESS": "192.0.2.7"}),
]
LOG_SETTINGS = "port runtime: this game's settings: "
LOG_RUNS_WINDOWS = LOG_RUNS + [
    ("a crash while a cut never ends", {"HALO2_PORT_TEST_MODE": "endless", "HALO2_PORT_LOG_MB": "1"}),
]
LOG_RUNS_LINUX = LOG_RUNS + [
    ("no place for a log", {"HALO2_PORT_TEST_MODE": "memory", "HALO2_PORT_LOG_MB": "1"}),
]
# the first and the last line of the Windows start-up's report of a crash
LOG_CRASH_WINDOWS = re.compile(r"\nport windows: crash: exception 0xc0000005 .*\nport windows: the program crashed: .*\n\Z", re.S)
LOG_LINE = re.compile(r"([ab])(\d{7}) [a-z]{90}\n")
LOG_CUT = re.compile(r"port runtime: the log had grown past 1 MB: (\d+) KB of lines are left out here "
                     r"\(HALO2_PORT_LOG_MB says how long it may get\)\n")


def log_file_checks(root, output, mode):
    """the log log_test.cpp left: its length; whole lines alone; the first
    ones and the last ones, with nothing missing in either part; one line
    between them that says how much is"""
    whole = (root / "log.txt").read_bytes()
    text = whole.replace(b"\r\n", b"\n").decode(errors="replace")
    cuts = list(LOG_CUT.finditer(text))
    begin, end = (text[:cuts[0].start()], text[cuts[0].end():]) if cuts else (text, "")
    numbers = [[(m.group(1), int(m.group(2))) for m in LOG_LINE.finditer(part)] for part in (begin, end)]
    # what is left of a part when its own lines are taken out: the runtime's
    # others, whole
    others = [line for part in (begin, end) for line in LOG_LINE.sub("", part).split("\n") if line]
    strange = [line[:60] for line in others if not line.startswith(("port runtime: ", "port test: ", "port windows: "))]
    follow = [all(b == a + 1 for a, b in zip(row, row[1:]))
              for part in numbers for who in "ab" for row in [[n for w, n in part if w == who]]]
    last = {who: max([n for part in numbers for w, n in part if w == who] or [0]) for who in "ab"}
    if mode == "endless":
        # (the cut's own last part is behind the first by then, and the crash's lines behind that)
        return [("PASS" if LOG_CRASH_WINDOWS.search(text) else "FAIL", "port_log_settle",
                 "a crash's lines are written after two seconds when a cut does not end")]
    checks = [(not strange, "every line of the log is whole" + ("; not: %r" % strange[:3] if strange else "")),
              (all(follow), "no line is missing within a part of it")]
    settings = [line[len(LOG_SETTINGS):] for line in begin.split("\n") if line.startswith(LOG_SETTINGS)]
    given = set(settings[0].split(", ")) if settings else set()
    checks.append((len(settings) == 1 and {"HALO2_PORT_ROOT (given)", "HALO2_PORT_TEST_MODE=" + mode} <= given,
                   "one line says which settings the game was started with"))
    if any(word.startswith("HALO2_PORT_RASTER_HALF") for word in given):
        checks += [({"HALO2_PORT_RASTER_HALF=1", "HALO2_PORT_WIDESCREEN=1", "HALO2_PORT_SOUND_OUTPUT=auto",
                     "HALO2_PORT_VULKAN_PIPELINES=1024,2.5", "HALO2_PORT_DRAW_FRAMES=10s"} <= given,
                    "its numbers and plain words are there"),
                   ({"HALO2_PORT_VULKAN_DEVICE (given)", "HALO2_PORT_SHAPES (given)", "PORT_ONLINE_ADDRESS (given)"} <= given and
                    not re.search(r"someone|somebody|192\.0", text) and "HALO2_PORT_LANGUAGE" not in text,
                    "a name, a folder and an address are not, nor a setting that is empty")]
    if mode in ("whole", "wrong"):
        checks.append((("HALO2_PORT_LOG_MB is no whole number" in text) == (mode == "wrong"),
                       "a setting that is no number is said" if mode == "wrong" else "nothing is said of the setting"))
        checks += [(not cuts and last["a"] == 20000 and numbers[0][0] == ("a", 1), "the whole log is there")]
        return [("PASS" if good else "FAIL", "port_log_watch", what) for good, what in checks]
    want = {"long": 60010, "memory": 60010, "crash": 60000, "two": 30000}[mode]
    written = 100 * (last["a"] + last["b"]) * (whole.count(b"\r\n") > 0 and 1.01 or 1)
    kept = sum(100 * len(part) for part in numbers) * (whole.count(b"\r\n") > 0 and 1.01 or 1)
    said = int(cuts[0].group(1)) * 1024 if cuts else 0
    checks += [
        # (and the ten lines after the last look)
        (len(whole) <= (1 << 20) + 2000, "the log is no longer than its limit (%d bytes)" % len(whole)),
        (len(cuts) == 1, "one line says that some are left out (%d do)" % len(cuts)),
        # of two threads either may write the first line
        (numbers[0][:1] in ([[("a", 1)], [("b", 1)]] if mode == "two" else [[("a", 1)]]) and 2000 < len(numbers[0]) < 2700,
         "its beginning stays (%d lines)" % len(numbers[0])),
        (last["a"] == want and last["b"] == (want if mode == "two" else 0) and len(numbers[1]) > 2000,
         "and its end (%d lines)" % len(numbers[1])),
        (abs(written - kept - said) < 4096, "the line says how much (%d KB; %d are)" % (said >> 10, (written - kept) / 1024))]
    if mode == "crash":
        checks.append((re.search(r"\nport runtime: the game crashed: .*\n\Z", text) is not None or
                       LOG_CRASH_WINDOWS.search(end) is not None, "the crash's lines are there and the last ones"))
    if mode == "memory":
        checks.append((text.endswith("\nport test: the last line\n"), "the lines go from the memory to the log"))
    return [("PASS" if good else "FAIL", "port_log_watch", what) for good, what in checks]


# the settings file: settings_test.py has the files and what each has to
# give (it is loaded by the runs alone: link.py and probe.py load this file as
# a module, from other folders)
SETTINGS_TEST = "settings_file_test.cpp"


def runs_of(test, runs, windows=False):
    """a test's runs, by the table for its system: [(what a run shows, its extra environment)]"""
    if test == SETTINGS_TEST:
        import settings_test
        return settings_test.runs(windows)
    return runs.get(test, [(None, {})])


class SettingsRun:
    """one run of the settings file's test: its file is put into the root, and what it said and left is looked at"""

    def __init__(self, extra, root, prefix=""):
        import settings_test
        self.test, self.extra, self.root, self.prefix = settings_test, extra, root, prefix
        self.limit = settings_test.put_file(extra, root, prefix)

    def checks(self, output, errors):
        return self.test.run_checks(self.extra, self.root, self.prefix, output, errors)


def counter_reading_checks(root, output, mode):
    """the processor's counter in the whole of the game's source: each file
    that names the instruction is built. A reading calls port_time_stamp
    (which reads and scales), or scales the instruction's result at once. A
    header that names it has to be in one of those files, or a new one would
    pass unseen"""
    naming = {}
    for base in ("src", "include"):
        for path in (ROOT / base).rglob("*"):
            if path.suffix in (".cpp", ".h") and path.is_file():
                text = re.sub(r"//[^\n]*|/\*.*?\*/", " ", path.read_text(errors="replace"), flags=re.S)
                if re.search(r"\brdtsc\b", text):
                    naming[path] = set(re.findall(r'#include\s*[<"]([^">]+)[">]', text))
    files = sorted(path for path in naming if path.suffix == ".cpp")
    included = set().union(*(naming[path] for path in files))
    wrong = ["%s is in no file built here" % path.name for path in naming
             if path.suffix == ".h" and path.name not in included]

    command = game_cxx()

    def readings(path):
        p = subprocess.run(command + ["-S", str(path.relative_to(ROOT)), "-o", "-"], cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            return 0, 0
        direct = len(re.findall(r"\bcalll?\s+port_time_stamp\b", p.stdout))
        return (direct + len(re.findall(r"\brdtsc\b", p.stdout)),
                direct + len(re.findall(r"\brdtsc\s+calll?\s+port_time_stamp_scale\b", p.stdout)))

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        found = list(pool.map(readings, files))
    wrong += ["%s: %d of %d" % (path.name, scaled, all_of_them) for path, (all_of_them, scaled) in zip(files, found)
              if not all_of_them or scaled != all_of_them]
    return [("FAIL" if wrong or not files else "PASS", "port_time_stamp_scale",
             "scales every reading in the %d game files that name the instruction%s" % (
                 len(files), " (%s)" % "; ".join(wrong) if wrong else ""))]


FILE_CHECKS = {"time_stamp_test.cpp": counter_reading_checks,
               "finish_test.cpp": finish_file_checks, "log_test.cpp": log_file_checks}

ERROR_CHECKS = {"memory_test.cpp": written_code_report_checks, "places_test.cpp": places_line_checks, "sse_fixup_test.cpp": fixup_report_checks, "console_test.cpp": dashboard_line_checks,
                "drives_test.cpp": drives_line_checks, "files_test.cpp": user_folder_line_checks,
                "gamepad_windows_test.cpp": gamepad_line_checks, "gamepad_test.cpp": closed_gamepad_checks,
                "gamepad_map_test.cpp": map_line_checks}


# the Linux tests that run more than once
LINUX_TEST_RUNS = {"gamepad_test.cpp": [(None, {}), ("a gamepad the user may not read", {"HALO2_PORT_TEST_MODE": "unreadable"})],
                   "gamepad_map_test.cpp": [
                       (None, {}),
                       ("a pad that needs a line", {"HALO2_PORT_TEST_MODE": "no-line", "HALO2_PORT_GAMEPAD_MAP":
                                                    "03000000777700000100000000000000,Pad,a:b1,platform:Windows,"}),
                       ("lines in a file with a mark in front", {"HALO2_PORT_TEST_MODE": "editors", "HALO2_PORT_GAMEPAD_MAP":
                                                                 "3000000777700000100000000000000,Pad,a:b0,platform:Linux,"}),
                       ("lines in a file of 16-bit letters", {"HALO2_PORT_TEST_MODE": "editors-16", "HALO2_PORT_GAMEPAD_MAP": "a:b0"})],
                   "drives_test.cpp": DRIVES_RUNS, "finish_test.cpp": FINISH_RUNS, "places_test.cpp": PLACES_RUNS_LINUX,
                   "log_test.cpp": LOG_RUNS_LINUX}
# (the window's close is the interrupt signal here)
LINUX_TEST_STATUS = {**DRIVES_STATUS, **PLACES_STATUS, **FINISH_STATUS, "window": -2, "crash": -11}
# a system call of the host's a test puts its own in place of, for the
# runtime's calls of it (the linker's --wrap)
LINUX_TEST_WRAPS = {"places_test.cpp": ["personality"], "player_test.cpp": ["getpeername", "getpwuid_r"],
                    "log_test.cpp": ["ftruncate64"], "files_test.cpp": ["fsync", "ftruncate64"],
                    "saves_test.cpp": saves_test.LINUX_WRAPS}
SAVE_KILLS = None   # --kills
EVERY_CUT = False   # --every-cut


def stack_limit(room):
    """in the test's process, before it starts: the stack's soft limit, and
    the randomisation off"""
    import resource
    no_randomisation()
    hard = resource.getrlimit(resource.RLIMIT_STACK)[1]
    if hard == resource.RLIM_INFINITY or hard >= room:
        resource.setrlimit(resource.RLIMIT_STACK, (room, hard))


# player_test.cpp's message, as test.py must find it in the log and in the
# message window
PLAYER_MESSAGE = "a message with \"quotes\", 'more', $HOME, `ls`, 100%s & <b>letters</b>: \u00e9."
# the lines its "play" way writes, in their order
PLAYER_PLAY_LINES = ["a line before the game"] + ["a line in the middle of a save"] * 8 + ["the saves are written"]
PLAYER_SAVES = {name: b"0123456789abcdef" * 8 for name in ("one", "two", "three", "four")}
PLAYER_LOGS = ("log.txt", "log-before.txt", "log-second.txt")
# how each crash is said: the words, the signal it ends by
PLAYER_CRASHES = {
    "crash": (r"a bad address \(signal 11\), a read of 0x00000008, at 0x[0-9a-f]{8}; callers.*", 11),
    "crash-thread": (r"a bad address \(signal 11\), a read of 0x00000008, at 0x[0-9a-f]{8}; callers.*", 11),
    "crash-library": (r"a bad address \(signal 11\), a read of 0x00000000, at (?P<at>0x[0-9a-f]{8}) in libc\.so\.6 \+ "
                      r"(?P<past>0x[0-9a-f]{8}); callers.*", 11),
    "divide": (r"an arithmetic fault \(signal 8\), at 0x[0-9a-f]{8}; callers.*", 8),
    "abort": (r"it stopped itself \(signal 6\); callers.*", 6),
}


class PlayerRun:
    """one start of player_test.cpp as a desktop makes it: its own root, a
    standard error of the kind named (null, closed, pipe, broken, socket,
    journal, xsession or file), and a desktop with stand-ins for the message
    programs named (None: no desktop). No program of the host's own can
    show a window: the runs' PATH is the stand-ins' folder alone, and the
    display they are told of is none of the host's."""

    def __init__(self, exe, folder, env, desktop=None, name="GNOME"):
        self.exe, self.folder, self.root, self.shown = exe, folder, folder / "root", folder / "shown.txt"
        self.root.mkdir(parents=True)
        mark_test_root(self.root)
        self.env = dict(env, HALO2_PORT_ROOT=str(self.root), PORT_TEST_SHOWN=str(self.shown), PATH=str(folder / "bin"))
        for variable in ("DISPLAY", "WAYLAND_DISPLAY", "JOURNAL_STREAM", "HALO2_PORT_LOG", "HALO2_PORT_DATA_CHECK"):
            self.env.pop(variable, None)
        (folder / "bin").mkdir()
        for tool in ("fold", "sleep"):
            if shutil.which(tool):
                (folder / "bin" / tool).symlink_to(shutil.which(tool))
        if desktop is not None:
            self.env.update(DISPLAY=":port-test", XDG_CURRENT_DESKTOP=name)
            for program in desktop:
                stand_in = folder / "bin" / program
                stand_in.write_text("#!/bin/sh\n{ printf '%%s\\n' %s \"$@\"; echo END; } > \"$PORT_TEST_SHOWN\"\n"
                                    "exec sleep 3\n" % program)      # the player closes it a while later
                stand_in.chmod(0o755)

    def start(self, mode, errors="null", word="a run", before=None, **extra):
        env = dict(self.env, HALO2_PORT_TEST_MODE=mode, PORT_TEST_WORD=word, **extra)
        ours = theirs = None
        self.written = b""
        if errors == "pipe" or errors == "broken":
            ours, theirs = os.pipe()
        elif errors in ("socket", "journal"):
            pair = socket.socketpair()
            ours, theirs = pair[0].detach(), pair[1].detach()
            status = os.fstat(theirs)
            env["JOURNAL_STREAM"] = "%d:%d" % (status.st_dev, status.st_ino + (errors == "socket"))
        elif errors in ("xsession", "file"):
            self.file = self.folder / {"xsession": ".xsession-errors", "file": "my.log"}[errors]
            theirs = os.open(self.file, os.O_WRONLY | os.O_CREAT | os.O_APPEND)
        if errors == "broken":
            os.close(ours)
            ours = None

        def child():
            if errors == "closed":
                for number in range(3):
                    os.close(number)
            (before or no_randomisation)()
        self.process = subprocess.Popen(
            [str(self.exe)], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL if theirs is None else theirs, preexec_fn=child)
        if theirs is not None:
            os.close(theirs)
        self.ours = ours
        return self

    def end(self, timeout=60):
        try:
            output = self.process.communicate(timeout=timeout)[0]
        except subprocess.TimeoutExpired:
            self.process.kill()
            output = self.process.communicate()[0]
        if self.ours is not None:
            with os.fdopen(self.ours, "rb") as f:
                self.written = f.read()
        self.status = self.process.returncode
        self.output = output.decode(errors="replace")
        return self

    def lines(self, name="log.txt"):
        """the program's own lines of a log, or None where there is none"""
        path = self.root / name
        if not path.exists():
            return None
        return [line[len("port test: "):] for line in path.read_text(errors="replace").splitlines()
                if line.startswith("port test: ")]

    def last(self):
        """the log's last line of the program's own"""
        return (self.lines() or [""])[-1]

    def logs(self):
        return [name for name in PLAYER_LOGS if (self.root / name).exists()]

    def saves(self):
        found = {name: (self.root / "u" / name).read_bytes() if (self.root / "u" / name).exists() else b""
                 for name in PLAYER_SAVES}
        return found == PLAYER_SAVES

    def message(self, wait=10.0):
        """what the message program was started with, one word a line; None
        when none was in time"""
        end = time.monotonic() + wait
        while True:
            text = self.shown.read_text() if self.shown.exists() else ""
            if text.endswith("\nEND\n"):
                return text[:-len("END\n")]
            if time.monotonic() >= end:
                return None
            time.sleep(0.02)


# how long a run is watched for a message that must not come
PLAYER_QUIET = 0.7


def player_checks(exe, data, env):
    """player_test.cpp started each way (PlayerRun), several at a time:
    ([(PASS or FAIL, the call, what)], the runs' outputs, whether each
    ended as it had to)"""
    env = {name: value for name, value in env.items() if name != "HALO2_PORT_INPUT_DIR"}
    play = lambda word="a run": ["%s: %s" % (word, line) for line in PLAYER_PLAY_LINES]

    def new(folder, **desktop):
        return PlayerRun(exe, data / folder, env, **desktop)

    def said(call, what, good, run):
        return ("PASS" if good else "FAIL", call, what + ("" if good else " (status %s, logs %s, %s; %r; %r)" % (
            run.status, run.logs(), run.lines(), run.written[-300:], run.message(0)))), run

    def root():
        import pwd
        run = new("root").start("root", "pipe", PORT_TEST_HOME=pwd.getpwuid(os.getuid()).pw_dir).end()
        yield said("port_root_folder", "the folder's checks are made", run.status == 0 and "done ok" in run.output, run)
        run = new("homeless").start("homeless", "pipe", PORT_TEST_HOME=str(exe.resolve().parent), PORT_TEST_NO_ENTRY="1").end()
        told = [line for line in run.written.decode(errors="replace").splitlines() if "no home folder" in line]
        yield said("port_root_folder", "a user with no home is told once where the saves are", run.status == 0 and
                   "done ok" in run.output and len(told) == 1 and str(exe.resolve().parent) + "/.local/share/halo2-port" in told[0], run)

    def null_device():
        run = new("null").start("play", word="first").end()
        yield said("port_player_keep", "with the null device every line is in log.txt, the first ones too",
                   run.status == 0 and run.lines() == play("first") and run.logs() == ["log.txt"] and run.saves(), run)
        run.start("play", word="second").end()
        yield said("port_host_player_unread", "nobody reads the null device", "unread 1\n" in run.output, run)
        yield said("port_player_keep", "the next game's log is its own, and the last one's stays as log-before.txt",
                   run.status == 0 and run.lines() == play("second") and run.lines("log-before.txt") == play("first"), run)
        run.start("play", word="third").end()
        yield said("port_player_keep", "and no older one", run.lines() == play("third") and
                   run.lines("log-before.txt") == play("second") and run.logs() == ["log.txt", "log-before.txt"], run)

    def closed():
        run = new("closed").start("play", "closed").end()
        yield said("port_player_start", "with the three streams closed no line is in a saved game, and all are in the log",
                   run.status == 0 and run.saves() and run.lines() == play(), run)

    def early():
        run = new("early").start("end").end()
        yield said("port_player_start", "a program that ends before the game leaves no log",
                   run.status == 0 and run.logs() == [] and "done ok" in run.output, run)

    def journal():
        run = new("journal").start("play", "journal").end()
        yield said("port_player_start", "the system's own log is told where the lines go, and has no other",
                   run.status == 0 and run.lines() == play() and
                   run.written.decode() == "port runtime: the game's lines go to %s/log.txt\n" % run.root, run)
        for number, peer in enumerate(("/run/systemd/journal/stdout", "/run/systemd/journal.games/stdout")):
            run = new("journal-peer-%d" % number).start("play", "socket", PORT_TEST_PEER=peer).end()
            yield said("port_player_start", "and so is a stream of the program's own to it (%s)" % peer, run.status == 0 and
                       run.lines() == play() and run.written.decode().startswith("port runtime: the game's lines go to "), run)
        run = new("socket").start("play", "socket", PORT_TEST_PEER="/run/user/1000/a-reader-of-its-own/stdout").end()
        yield said("port_player_start", "a socket that is not the system's log has a reader",
                   run.logs() == [] and run.written.decode().count("port test: ") == len(play()), run)

    def desktop_file():
        run = new("xsession").start("play", "xsession").end()
        yield said("port_player_start", "the file of every program's lines gets none", run.status == 0 and
                   run.lines() == play() and run.file.read_bytes() == b"", run)

    def readers():
        for kind, what in (("pipe", "a pipe"), ("file", "a file of the player's own")):
            run = new("read-" + kind, desktop=["zenity"]).start("say", kind).end()
            text = run.written.decode() if kind == "pipe" else run.file.read_text()
            yield said("port_host_player_say", "%s has a reader: the line is there, no log, no message" % what,
                       run.status == 0 and "port test: " + PLAYER_MESSAGE + "\n" in text and run.logs() == [] and
                       run.message(PLAYER_QUIET) is None, run)

            yield said("port_host_player_unread", "%s is read" % what, "unread 0\n" in run.output, run)

    def broken_pipe():
        run = new("broken").start("play", "broken").end()
        yield said("port_player_start", "a pipe whose reader has ended does not end the game: its saves are whole",
                   run.status == 0 and run.saves(), run)

    def again():
        run = new("again").start("play", before=lambda: stack_limit(PLACES_STACK["stack"])).end()
        yield said("port_player_start", "a program that starts itself again keeps its lines", run.status == 0 and
                   "again 0\n" not in run.output and "again " in run.output and run.lines() == play(), run)

    def programs():
        whole = PLAYER_MESSAGE[0].upper() + PLAYER_MESSAGE[1:]
        title = "Halo 2 (native port)"
        for name, desk, programs, words in (
                ("zenity", "GNOME", ["zenity", "kdialog", "xmessage", "notify-send"],
                 "zenity\n--error\n--no-markup\n--width=520\n--title=%s\n--text=%%s\n" % title),
                ("kdialog", "KDE", ["zenity", "kdialog", "xmessage", "notify-send"],
                 "kdialog\n--title\n%s\n--error\n%%s\n" % title),
                ("zenity-kde", "KDE", ["zenity", "notify-send"],
                 "zenity\n--error\n--no-markup\n--width=520\n--title=%s\n--text=%%s\n" % title),
                ("notify", "sway", ["notify-send"], "notify-send\n-u\ncritical\n--\n%s\n%%s\n" % title)):
            run = new("window-" + name, desktop=programs, name=desk).start("say").end()
            want = words % ("%s\n\nThe game's log: %s/log.txt" % (whole, run.root))
            yield said("port_host_player_say", "the message is shown by %s on %s, every letter of it, with the log's place"
                       % (words.split("\n")[0], desk), run.status == 0 and run.message() == want and
                       run.last() == PLAYER_MESSAGE, run)
        run = new("window-xmessage", desktop=["xmessage"], name="").start("say").end()
        text = run.message() or ""
        yield said("port_host_player_say", "the message is shown by xmessage, in lines", text.startswith("xmessage\n-center\n") and
                   whole.replace(" ", "") in text.replace("\n", "").replace(" ", "") and
                   max(map(len, text.replace(str(run.root), "").splitlines())) <= 72, run)

    def quiet():
        run = new("window-none", desktop=[]).start("say").end()
        yield said("port_host_player_say", "a desktop with none of the programs: the log alone",
                   run.status == 0 and run.last() == PLAYER_MESSAGE, run)
        run = new("no-desktop", desktop=["zenity"])
        run.env.pop("DISPLAY")
        run.start("say").end()
        yield said("port_host_player_say", "no desktop: the log alone", run.status == 0 and
                   run.last() == PLAYER_MESSAGE and run.message(PLAYER_QUIET) is None, run)
        run = new("wayland", desktop=["zenity"])
        run.env.pop("DISPLAY")
        run.start("say", WAYLAND_DISPLAY="port-test").end()
        yield said("port_host_player_say", "a desktop with no X server is one too", run.message() is not None, run)

    def notes():
        run = new("note", desktop=["zenity"]).start("note").end()
        yield said("port_host_player_note", "a note is in the log and is no message", run.status == 0 and
                   run.last() == PLAYER_MESSAGE and run.message(PLAYER_QUIET) is None, run)

        if small_disk():
            # the copies of the maps on a disk with little room
            small = small_folder()
            run = new("little-room", desktop=["zenity"]).start("note", HALO2_PORT_DRIVE_Z=small).end()
            text = (run.root / "log.txt").read_text() if run.logs() else ""
            yield said("port_host_player_note", "a disk with little room for the maps is a note", run.status == 0 and
                       " free, and the game may take " in text and run.message(PLAYER_QUIET) is None, run)
            shutil.rmtree(small)

    def no_window():
        words = "the game's window could not be opened, so the game has ended. The reason: no display: the test has none. " \
                "check-pc.sh, beside the game, says what the game lacks on this PC."
        run = new("no-window", desktop=["zenity"]).start("window").end()
        log = (run.root / "log.txt").read_text() if run.logs() else ""
        yield said("port_host_player_no_window", "with nobody to read its lines the program says why in a message and ends with "
                   "status 4", run.status == 4 and "port runtime: " + words + "\n" in log and run.last() == "a run: a line before the "
                   "game" and "--text=" + words[0].upper() + words[1:] in (run.message() or ""), run)
        run = new("no-window-needed", desktop=["zenity"]).start("window", "pipe", HALO2_PORT_WINDOW_NEEDED="1").end()
        yield said("port_host_player_no_window", "a start file asks for a window: the line is where it reads, and status 4",
                   run.status == 4 and run.written.decode().endswith("port runtime: " + words + "\n") and
                   run.message(PLAYER_QUIET) is None, run)
        run = new("no-window-read", desktop=["zenity"]).start("window", "pipe").end()
        yield said("port_host_player_no_window", "a run whose lines are read goes on, with no line of this file's",
                   run.status == 0 and "port runtime: " not in run.written.decode().replace(LOG_SETTINGS, "") and
                   "on without a window" in run.written.decode(), run)
        run = new("no-window-off", desktop=["zenity"]).start("window", HALO2_PORT_WINDOW_NEEDED="0").end()
        yield said("port_host_player_no_window", "HALO2_PORT_WINDOW_NEEDED=0: it goes on in any case", run.status == 0 and
                   run.last() == "a run: on without a window" and run.message(PLAYER_QUIET) is None, run)

    def turned_off():
        run = new("off", desktop=["zenity"]).start("say", HALO2_PORT_LOG="0").end()
        yield said("port_player_start", "HALO2_PORT_LOG=0: no log and no message", run.status == 0 and run.logs() == [] and
                   run.message(PLAYER_QUIET) is None, run)
        run = new("look", desktop=["zenity"]).start("say", HALO2_PORT_DATA_CHECK="1").end()
        yield said("port_player_start", "the look at the player's data leaves no log", run.logs() == [] and
                   run.message(PLAYER_QUIET) is None, run)

    def no_place():
        run = new("no-place", desktop=["zenity"])
        run.root.chmod(0o555)
        run.start("say").end()
        run.root.chmod(0o755)
        text = run.message() or ""
        yield said("port_host_player_say", "no place for a log: the message comes, and names none", run.status == 0 and
                   run.logs() == [] and text.endswith("The game's log: ") is False and "log.txt" not in text and text != "", run)

    def two_copies():
        first = new("two", desktop=["zenity"]).start("hold", word="first")
        first.process.stdout.readline()
        second = PlayerRun.__new__(PlayerRun)
        second.__dict__.update(first.__dict__)
        second.start("play", word="second").end()
        text = second.message() or ""
        yield said("port_player_keep", "a second copy says that it is one, in a message and in a log of its own",
                   "--text=Another copy of the game runs with " in text and text.endswith("/log-second.txt\n") and
                   second.lines("log-second.txt") == ["second: a line before the game"], second)
        first.end()
        yield said("port_player_keep", "and leaves the first one's alone", first.status == 0 and
                   first.lines() == ["first: a line before the game", "first: the end"] and
                   first.logs() == ["log.txt", "log-second.txt"], first)

    def crash(mode):
        words, number = PLAYER_CRASHES[mode]
        want = re.compile(r"^port runtime: the game crashed: " + words + r"$", re.M)
        run = new("log-" + mode, desktop=["zenity"]).start(mode).end()
        text = (run.root / "log.txt").read_text() if run.logs() else ""
        shown = run.message() or ""
        yield said("port_player_crashed", "%s: its line is in the log and a message says so, and it ends by the signal" % mode,
                   run.status == -number and len(want.findall(text)) == 1 and text.count("the game crashed") == 1 and
                   run.last() == "a run: the last line" and "--text=The game stopped at a fault" in shown and
                   shown.endswith("\n\nThe game's log: %s/log.txt\n" % run.root), run)
        run = new("read-" + mode, desktop=["zenity"]).start(mode, "pipe").end()
        at, start = want.search(run.written.decode()), re.search(r"^library at (0x[0-9a-f]{8})$", run.output, re.M)
        if start:
            yield said("port_player_crashed", "%s: the place in the library counts from its start" % mode, bool(at) and
                       int(at.group("at"), 16) - int(at.group("past"), 16) == int(start.group(1), 16), run)
        yield said("port_player_crashed", "%s: a reader has its line, and no message comes" % mode, run.status == -number and
                   len(want.findall(run.written.decode())) == 1 and run.logs() == [] and run.message(PLAYER_QUIET) is None, run)

    def named():
        # make-report.sh beside the program: the crash's line and the message name the file it makes
        for mode in ("crash", "abort"):
            run = new("named-" + mode, desktop=["zenity"])
            run.exe = run.folder / "a game"
            shutil.copy(str(exe), str(run.exe))
            (run.folder / "make-report.sh").write_text("#!/bin/sh\n")
            run.start(mode).end()
            log = (run.root / "log.txt").read_text(errors="replace") if run.logs() else ""
            crash = [line for line in log.splitlines() if line.startswith("port runtime: the game crashed: ")]
            shown = " ".join((run.message() or "").split())
            yield said("port_player_has_report", "%s: the crash's line and the message name the file to send" % mode, len(crash) == 1 and
                       crash[0].endswith(". For help send report.txt, which make-report.sh beside the program makes") and
                       "start make-report.sh, beside the game's program, before you play twice more" in shown and "report.txt" in shown, run)

    def reported():
        for mode, lines in (("crash", 0), ("crash-library", 1)):
            run = new("reported-" + mode).start(mode, "pipe", PORT_TEST_HANDLER="1").end()
            text = run.written.decode()
            yield said("port_player_crashed", "%s with a report of the program's own: %s" % (
                mode, "the runtime's line comes too, since only it names the library" if lines else "the runtime adds none"),
                       run.status == 99 and text.count("the game crashed") == lines and
                       text.endswith("port test: a run: the program's own report\n"), run)

    def stopped():
        run = new("stopped", desktop=["zenity"]).start("hold")
        run.process.stdout.readline()
        run.process.send_signal(signal.SIGSEGV)
        run.end()
        text = (run.root / "log.txt").read_text() if run.logs() else ""
        yield said("port_player_crashed", "another program's signal ends it at once and is no crash", run.status == -signal.SIGSEGV and
                   "crashed" not in text and run.message(PLAYER_QUIET) is None, run)

    ways = [root, null_device, closed, early, journal, desktop_file, readers, broken_pipe, again, programs, quiet, notes,
            no_window, turned_off, no_place, two_copies, named, reported, stopped] + [lambda mode=mode: crash(mode) for mode in PLAYER_CRASHES]
    checks, outputs = [], []
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for found in pool.map(lambda way: list(way()), ways):
            for check, run in found:
                checks.append(check)
                outputs.append(run.output)
    return checks, outputs


def run_family(name, test, objs, log):
    src = RUNTIME / test
    if not src.exists():
        return None
    if src.suffix == ".c":
        return run_host_test(name, src, log, objs if src.parent.name == "linux" else ())
    stem = src.stem
    obj = OUT / (stem + ".o")
    exe = OUT / stem
    game_objs = []
    if test in GAME_SOURCES:
        if not (ROOT / COMPAT / "string.h").exists():
            return {"skipped": "needs the compiler layer's C headers (--compat)"}
        for game_src in GAME_SOURCES[test]:
            if isinstance(game_src, tuple):
                game_src, keep = game_src
                unit = OUT / ("%s_keep_%s.cpp" % (stem, pathlib.Path(game_src).stem))
                unit.write_text('/* generated by test.py: %s with its inline functions emitted */\n'
                                '#include "%s"\n'
                                'void *port_keep_%s[] = {\n%s};\n' % (
                                    game_src, (ROOT / game_src).as_posix(), pathlib.Path(game_src).stem,
                                    "".join("\t(void *)&%s,\n" % name for name in keep)))
                compiled = str(unit)
            else:
                compiled = game_src
            game_obj = OUT / ("%s_game_%s.o" % (stem, pathlib.Path(game_src).stem))
            p = run(game_cxx() + ["-c", compiled, "-o", str(game_obj)], log)
            if p.returncode != 0:
                print("%s: %s did not compile" % (name, game_src))
                print(p.stderr.strip()[-3000:])
                return {"built": False, "calls": {}}
            game_objs.append(str(game_obj))
        compat_runtime = ROOT / COMPAT / "msvc_runtime.c"
        if compat_runtime.exists():
            compat_obj = OUT / (stem + "_compat_msvc_runtime.o")
            p = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-msse2", "-mfpmath=sse", "-mstackrealign",
                     "-c", str(compat_runtime), "-o", str(compat_obj)], log)
            if p.returncode != 0:
                print("%s: the compiler layer's msvc_runtime.c did not compile" % name)
                print(p.stderr.strip()[-3000:])
                return {"built": False, "calls": {}}
            game_objs.append(str(compat_obj))
    defines, wraps = [], []
    if test in WRAP_IOCTL:
        called = [s for s in symbols(str(OUT / "obj" / WRAP_IOCTL[test]), False) if s in IOCTL_NAMES]
        if called:
            defines = ["-DHOST_IOCTL=" + called[0]]
            wraps = ["-Wl,--wrap=" + called[0]]
    wraps += ["-Wl,--wrap=" + call for call in LINUX_TEST_WRAPS.get(test, [])]
    p = run(game_cxx() + defines + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode != 0:
        print("%s: the test did not compile" % name)
        print(p.stderr.strip()[-3000:])
        return {"built": False, "calls": {}}
    p = run(LINK + wraps + [str(obj)] + game_objs + objs + ["-lpthread", "-lm", "-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % name)
        print(p.stderr.strip()[-3000:])
        return {"built": False, "calls": {}}
    data = OUT / "root" / stem
    env = test_environment(HALO2_PORT_ROOT=str(data), HALO2_PORT_INPUT_DIR=str(data / "input"), HOME=str(data / "home"))
    calls, status, done, outputs, notes = {}, 0, True, [], []
    for state, call, what in refusal_checks(lambda settings: linux_start(exe, log, settings)):
        calls.setdefault(call, []).append((state, what))
    if test == "player_test.cpp":
        if data.exists():
            shutil.rmtree(data)
        checks, outputs = player_checks(exe, data, env)
        for output in outputs:
            for line in output.splitlines():
                m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
                if m:
                    calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
        for state, call, what in checks:
            calls.setdefault(call, []).append((state, what))
        outputs = ["".join("%s %s %s\n" % check for check in checks)] + outputs
        (OUT / (stem + ".out")).write_text("".join(outputs))
        return {"built": True, "calls": calls, "status": 0, "done": True, "notes": notes}
    if test == "saves_test.cpp":
        found, output = saves_test.checks([str(exe)], env, data.parent, mark_test_root, kills=SAVE_KILLS)
        for state, call, what in found:
            calls.setdefault(call, []).append((state, what))
        (OUT / (stem + ".out")).write_text("".join("%s %s %s\n" % check for check in found) + output)
        return {"built": True, "calls": calls, "status": 0, "done": True, "notes": notes}
    for shows, extra in runs_of(test, LINUX_TEST_RUNS):
        mode, small = extra.get("HALO2_PORT_TEST_MODE"), None
        if "SMALL" in extra.values():
            if not small_disk():
                notes.append("%s: not run, the host has no small disk" % shows)
                continue
            small = small_folder()
        errors = ""
        # a fresh root for each run
        if data.exists():
            shutil.rmtree(data)
        data.mkdir(parents=True)
        make_kept_times(data, stem)
        make_drives_folders(data, stem)
        # the gamepad backend searches an empty folder, so no test sees the
        # machine's own event devices
        (data / "input").mkdir()
        settings_run = SettingsRun(extra, data) if test == SETTINGS_TEST else None
        try:
            room = PLACES_STACK.get(mode) if test == "places_test.cpp" else None
            command = [str(exe)]
            if test == "log_test.cpp":
                # nobody reads its lines
                command = ["sh", "-c", "exec \"$0\" 2> /dev/null", str(exe)]
                if mode == "memory":
                    data.chmod(0o555)
            p = run(command + TEST_WORDS.get(test, []), log, env=dict(env, **run_settings(extra, data, small)),
                    timeout=600, preexec_fn=(lambda: stack_limit(room)) if room else settings_run and settings_run.limit)
            output, code, errors = p.stdout, p.returncode, p.stderr
        except subprocess.TimeoutExpired as e:
            output, code = (e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or ""), "timeout"
        finally:
            if small:
                shutil.rmtree(small)
        for line in output.splitlines():
            m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
            if m:
                calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
        if test in ERROR_CHECKS:
            for state, call, what in ERROR_CHECKS[test](output, errors, mode):
                calls.setdefault(call, []).append((state, what))
        if test in FILE_CHECKS:
            for state, call, what in FILE_CHECKS[test](data, output, mode):
                calls.setdefault(call, []).append((state, what))
        if settings_run:
            for state, call, what in settings_run.checks(output, errors):
                calls.setdefault(call, []).append((state, what))
        if code != LINUX_TEST_STATUS.get(mode, 0):
            status = code or "0 in the run '%s'" % shows
        done = done and "\ndone " in "\n" + output
        outputs.append(output)
    (OUT / (stem + ".out")).write_text("".join(outputs))
    return {"built": True, "calls": calls, "status": status, "done": done, "notes": notes}


# ---------------------------------------------------------------------------
# --windows: the runtime's own versions of the calls a Windows system
# library also exports, in a Windows program.

# the runtime's files for Windows, built for i686-pc-windows-msvc with
# host_windows.h in place of POSIX (only the compiler's own headers): every
# file but the Linux event-device backend (gamepad_evdev.c), with the
# Windows gamepad backend in its place (gamepad_windows.c). port/probe.py
# --windows-link takes this list for the whole game's Windows link. Float
# arithmetic in the SSE unit (-msse2 -mfpmath=sse), as on Linux (RUNTIME_CC)
# and in the Windows build of the port's other C files (clang's
# i686-pc-windows-msvc picks a processor with no SSE).
WINDOWS_RUNTIME = ["clock_threads.c", "errors.c", "handles.c", "files.c", "saves.c", "paths.c", "drives.c", "times.c",
                   "memory.c", "code_memory.c", "console.c", "input.c", "gamepad_script.c", "gamepad_windows.c",
                   "gamepad_windows_maps.c", "gamepad_reports.c", "gamepad_playstation.c", "gamepad_nintendo.c",
                   "host_windows.c", "places_windows.c",
                   "player.c", "log_limit.c", "sse_fixup.c", "settings.c"]
WINDOWS_CC = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1", "-msse2", "-mfpmath=sse",
              "-Wall", "-Wextra", "-Wno-unused-parameter", "-Iport/platform"]
WINDOWS_TEST = "namesakes_test.cpp"
# the other tests run as Windows programs: (family, test)
WINDOWS_MORE_TESTS = [("the scripted gamepad", "gamepad_script_test.cpp"), ("input", "input_test.cpp"),
                      ("times", "times_test.cpp"), ("clock and threads", "clock_threads_test.cpp"),
                      ("the processor's time stamp counter", "time_stamp_test.cpp"),
                      ("console", "console_test.cpp"), ("files", "files_test.cpp"),
                      ("the drives' folders", "drives_test.cpp"), ("saves at the program's end", "finish_test.cpp"),
                      ("a save cut off", "saves_test.cpp"),
                      ("the host layer's edges", "host_review_test.cpp"),
                      ("memory", "memory_test.cpp"), ("the fixed places", "places_test.cpp"),
                      ("the log's length", "log_test.cpp"),
                      ("the player's settings file", "settings_file_test.cpp"),
                      ("the game's file layer", "game_files_test.cpp"),
                      ("the game's task queue and file tasks", "game_async_test.cpp"),
                      ("gamepads (the system's gamepad library)", "gamepad_windows_test.cpp"),
                      ("the fix-up of SSE instructions at unaligned addresses", "sse_fixup_test.cpp")]
# a library a Windows test needs beside it: the test's own source built
# again with a define, linked as a DLL with no C library and no entry
# point, its calls exported under other names (export name: the object's
# name as the linker's /EXPORT takes it: a standard call's whole symbol, a
# plain C name without its leading underscore)
WINDOWS_TEST_LIBRARIES = {
    "gamepad_windows_test.cpp": ("port_fake_gamepads.dll", "-DPORT_FAKE_GAMEPAD_LIBRARY",
                                 {"XInputGetState": "_port_fake_get_state@8",
                                  "XInputSetState": "_port_fake_set_motors@8",
                                  "port_fake_gamepads": "port_fake_gamepads,DATA",
                                  "port_fake_motor_hook": "port_fake_motor_hook,DATA",
                                  "port_fake_slow_hook": "port_fake_slow_hook,DATA",
                                  "GetRawInputDeviceList": "_port_fake_device_list@12",
                                  "GetRawInputDeviceInfoA": "_port_fake_device_told@16",
                                  "joyGetDevCapsA": "_port_fake_joy_caps@12",
                                  "joyGetPosEx": "_port_fake_joy_state@8",
                                  "joyConfigChanged": "_port_fake_joy_anew@4",
                                  "port_fake_joypads": "port_fake_joypads,DATA",
                                  "port_fake_anew": "port_fake_anew,DATA",
                                  "port_fake_listed": "port_fake_listed,DATA",
                                  "port_fake_report_pads": "port_fake_report_pads,DATA",
                                  "port_fake_switch_pads": "port_fake_switch_pads,DATA",
                                  "port_fake_switch_hook": "port_fake_switch_hook,DATA",
                                  "port_fake_wait_hook": "port_fake_wait_hook,DATA",
                                  "CreateFileW": "_port_fake_open@28",
                                  "CloseHandle": "_port_fake_close@4",
                                  "ReadFile": "_port_fake_read@20",
                                  "WriteFile": "_port_fake_write@20",
                                  "CancelIoEx": "_port_fake_cancel@8",
                                  "port_fake_report_motor_hook": "port_fake_report_motor_hook,DATA",
                                  "HidD_GetPreparsedData": "_port_fake_describe@8",
                                  "HidD_FreePreparsedData": "_port_fake_forget@4",
                                  "HidP_GetCaps": "_port_fake_sizes@8",
                                  "HidP_GetUsageValue": "_port_fake_value@32",
                                  "HidP_GetUsages": "_port_fake_buttons@32"}),
}
# lines a player has: for the pad nobody knows, and behind that one, since the
# last that fits counts, a line for another system, one for another way to
# read pads and one whose condition does not hold; and for a pad the port has
# a list for
JOYPAD_MAPS = "\n".join([
    "# a remark",
    "03000000341200000300000000000000,Pad,a:b6,b:b1,lefttrigger:+a2,righttrigger:-a2,leftx:a0,lefty:a1~,dpup:-a3,dpdown:+a3,"
    "back:h0.1,guide:b5,platform:Windows,",
    "03000000341200000300000000000000,Pad,a:b2,b:b2,platform:Linux,",
    "0300000034120000030000000000680c,Pad,a:b2,b:b2,platform:Windows,",
    "03000000341200000300000000000000,Pad,a:b2,b:b2,platform:Windows,hint:!PORT_TEST_NO_SUCH_HINT:=1,",
    "030000004c050000e60c000000000000,DualSense,a:b2,b:b1,platform:Windows,"])
DUALSENSE_MAP = ("030000004c050000e60c000000000000,DualSense,a:b1,b:b2,x:b0,y:b3,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
                 "back:b8,start:b9,leftstick:b10,rightstick:b11,leftshoulder:b4,rightshoulder:b5,leftx:a0,lefty:a1,rightx:a2,"
                 "righty:a5,lefttrigger:a3,righttrigger:a4,platform:Windows,")
SWITCH_MAP = ("030000007e0500000920000000000000,Switch,a:b0,b:b1,x:b2,y:b3,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,back:b8,start:b9,"
              "leftstick:b10,rightstick:b11,leftshoulder:b4,rightshoulder:b5,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:b6,"
              "righttrigger:b7,platform:Windows,")
# a Windows test that runs more than once: (what the run shows, its extra
# environment). SCRIPT stands for a script file test.py writes into the
# run's root. Every other test runs once with HALO2_PORT_GAMEPADS=0, so no
# test sees the host's own gamepads (as the Linux run searches an empty
# folder).
WINDOWS_TEST_RUNS = {
    "drives_test.cpp": DRIVES_RUNS,
    "finish_test.cpp": FINISH_RUNS,
    "log_test.cpp": LOG_RUNS_WINDOWS,
    "places_test.cpp": PLACES_RUNS_WINDOWS,
    "gamepad_windows_test.cpp": [
        ("a stand-in library", {"HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("turned off", {"HALO2_PORT_TEST_MODE": "off", "HALO2_PORT_GAMEPADS": "0",
                        "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a library that is not there", {"HALO2_PORT_TEST_MODE": "missing",
                                         "HALO2_PORT_GAMEPAD_LIBRARY": "port_no_such_gamepads.dll"}),
        ("a script set", {"HALO2_PORT_TEST_MODE": "script", "HALO2_PORT_GAMEPAD_SCRIPT": "SCRIPT",
                          "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the system's own library", {"HALO2_PORT_TEST_MODE": "system"}),
        ("short presses between two reads", {"HALO2_PORT_TEST_MODE": "taps",
                                             "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("pads the system's library does not know", {"HALO2_PORT_TEST_MODE": "others",
                                                     "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the same with lines of the player's that are for none", {
            "HALO2_PORT_TEST_MODE": "others", "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll",
            "HALO2_PORT_GAMEPAD_MAP": "03000000341200000300000000006800,Pad,a:b1,platform:Windows,", "HALO2_PORT_GAMEPAD_MAP_FILE": "LINES"}),
        ("such pads beside one that plays", {"HALO2_PORT_TEST_MODE": "others-playing",
                                             "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        # (a line of the player's takes a pad with reports of its own to the joystick reader)
        ("pads read by a list of their buttons", {"HALO2_PORT_TEST_MODE": "joypads",
                                                  "HALO2_PORT_GAMEPAD_MAP": DUALSENSE_MAP + "\n" + SWITCH_MAP,
                                                  "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("one pad that Windows shows twice", {"HALO2_PORT_TEST_MODE": "joypads-twin", "HALO2_PORT_GAMEPAD_MAP": DUALSENSE_MAP,
                                              "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the player's own lists of buttons", {"HALO2_PORT_TEST_MODE": "joypads-map", "HALO2_PORT_GAMEPAD_MAP": JOYPAD_MAPS,
                                               "SDL_GAMECONTROLLER_IGNORE_DEVICES": "0x28de/0x11ff,0x057e/0x2009",
                                               "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("pads of other makers with a PlayStation pad's form", {"HALO2_PORT_TEST_MODE": "joypads-form",
                                                                "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("PlayStation pads", {"HALO2_PORT_TEST_MODE": "playstation",
                              "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("PlayStation pads beside an Xbox pad", {"HALO2_PORT_TEST_MODE": "playstation-beside",
                                                 "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a PlayStation pad in the maker's own form", {"HALO2_PORT_TEST_MODE": "playstation-form",
                                                       "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        # (a launcher's list that names other pads changes nothing for these)
        ("PlayStation pads without a cable", {"HALO2_PORT_TEST_MODE": "playstation-wireless",
                                              "SDL_GAMECONTROLLER_IGNORE_DEVICES": "0x28de/0x11ff,0x057e/0x2009",
                                              "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a PlayStation pad that a launcher keeps", {"HALO2_PORT_TEST_MODE": "playstation-kept",
                                                     "SDL_GAMECONTROLLER_IGNORE_DEVICES": "0x28de/0x11ff,0x054c/0x0ce6",
                                                     "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a PlayStation pad's motor stop at a crash", {"HALO2_PORT_TEST_MODE": "playstation-crash",
                                                       "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the wireless adapter for a PlayStation 4 pad", {"HALO2_PORT_TEST_MODE": "playstation-adapter",
                                                          "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a pad that keeps what it is sent", {"HALO2_PORT_TEST_MODE": "playstation-busy",
                                              "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("Switch Pro Controllers", {"HALO2_PORT_TEST_MODE": "switch",
                                    "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("Switch Pro Controllers that do not do as they are told", {"HALO2_PORT_TEST_MODE": "switch-silent",
                                                                    "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a Switch Pro Controller's motor stop at the end", {"HALO2_PORT_TEST_MODE": "switch-end",
                                                             "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a Switch Pro Controller's motor stop at a crash", {"HALO2_PORT_TEST_MODE": "switch-crash",
                                                             "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the crash report's motor stop", {"HALO2_PORT_TEST_MODE": "crash",
                                            "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the time limit's motor stop", {"HALO2_PORT_TEST_MODE": "timed", "HALO2_PORT_WINDOWS_SECONDS": "5",
                                          "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the main thread's stack overflow's motor stop", {"HALO2_PORT_TEST_MODE": "overflow",
                                                           "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a game thread's stack overflow's motor stop", {"HALO2_PORT_TEST_MODE": "overflow-thread",
                                                         "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("a second Ctrl+C's motor stop", {"HALO2_PORT_TEST_MODE": "interrupt-twice",
                                           "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        ("the console's closing's motor stop", {"HALO2_PORT_TEST_MODE": "close",
                                                 "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
    ],
    # the memory test, and a crash inside code written at run time, whose
    # block the start-up's crash report names
    # the console test, and once more on a Windows that speaks German (the
    # host's locale is Wine's language)
    "console_test.cpp": [
        (None, {}),
        ("on a German Windows", {"HALO2_PORT_TEST_MODE": "german", "LC_ALL": "de_DE.UTF-8"}),
    ],
    "memory_test.cpp": [
        (None, {}),
        ("a crash in written code", {"HALO2_PORT_TEST_MODE": "crash"}),
        ("no addresses above 2 GB, as on a 32-bit Windows", {"HALO2_PORT_TEST_MODE": "low"}),
    ],
    # the file test, and once more under a folder whose name has a space
    # and letters of another alphabet: LETTERS, below
    "files_test.cpp": [
        (None, {}),
        ("under a folder named in Cyrillic, with a space", {"HALO2_PORT_ROOT": "LETTERS", "HALO2_PORT_GAMEPADS": "0"}),
        ("for a user Windows names no folder for", {"HALO2_PORT_TEST_MODE": "no-user-folder", "HALO2_PORT_GAMEPADS": "0"}),
    ],
    # the fix-up's test, and its way out: a fault the fix-up leaves, with
    # no handler of the test's, ends in the start-up's crash report
    "sse_fixup_test.cpp": [
        (None, {}),
        ("a fault it leaves ends in the crash report", {"HALO2_PORT_TEST_MODE": "crash"}),
    ],
}
# the runs whose program gets no addresses above 2 GB, as on a 32-bit
# Windows: the program linked once more without the header's word for them
# ("large addresses"), over the strict Windows of the host layer's test
# (WINDOWS_STRICT; Wine alone still maps a fixed address up there)
WINDOWS_LOW_MODES = ("low",)
# and the runs over that strict Windows with every address: a new process
# with something in a place from its making, a start by a shortcut's key, and
# a process that cannot be put into a second job (places_test.cpp)
WINDOWS_STOPPED_MODES = ("stopped", "lacking", "key", "one-job")
# a folder's name with a space and letters outside ASCII and outside the
# old Western code page, for the runs that must not lose them. Wine reads
# the names of the host's files by the host's locale, so those runs have
# one with UTF-8 (WINDOWS_LETTERS_LOCALE); a real Windows needs no such
# setting
WINDOWS_LETTERS = "with a space \u0418\u0433\u0440\u044b"
WINDOWS_LETTERS_LOCALE = "C.UTF-8"
# a run that must end with another status than 0, by its mode: the
# start-up's crash report ends a program with 3 (a stack overflow's too),
# its time limit with 5, a console event with the system's 0xc000013a (the
# host sees its lowest byte)
WINDOWS_TEST_STATUS = {"low": 2, "endless": 3, "interrupt": 0xC000013A, "crash": 3, "playstation-crash": 3, "switch-crash": 3, "timed": 5, "overflow": 3,
                       "overflow-thread": 3, "interrupt-twice": 0xC000013A, "close": 0xC000013A, **DRIVES_STATUS, **PLACES_STATUS, **FINISH_STATUS}
# the Windows test runs test.py types Ctrl+C in, by mode, as
# WINDOWS_START_PRESSES: the line it waits for and how many times
WINDOWS_TEST_PRESSES = {"interrupt-twice": ("waiting for Ctrl+C", 2), "interrupt": ("waiting for Ctrl+C", 1)}
# the script of the gamepad test's script run: one press early, which the
# test waits for, and a step long after the test has ended, so the
# script's thread is asleep, neither starting nor ending, when the
# program ends
WINDOWS_TEST_SCRIPT = ("# test.py: one button held from 0.05 s; the next step comes long after the test\n"
                       "0.05 down a-button\n120 up a-button\n")
# the host layer's test: plain host C, the same file the Linux run builds
# against the system's headers
WINDOWS_HOST_TEST = "windows/host_layer_test.c"
# the library the host layer's test loads by its file name: the test's own
# source built again with a define, linked as a DLL with no C library, its
# entry point and its three exports (export name: the object's name, as
# WINDOWS_TEST_LIBRARIES gives them; the third, a stand-in wave call, for
# the wave loader's check)
WINDOWS_HOST_TEST_LIBRARY = ("port_host_layer_library.dll", "-DPORT_HOST_LAYER_LIBRARY", "port_library_entry@12",
                             {"port_library_sum": "_port_library_sum@8", "port_library_mode": "port_library_mode,DATA",
                              "waveOutOpen": "_port_library_wave_open@24"})
# the same test over a Windows as strict as its documents:
# host_windows.c compiled once more with the header in front, the test with
# the define, and the stand-ins linked in
WINDOWS_STRICT = ("windows/strict_system.h", "-DPORT_STRICT_SYSTEM", "windows/strict_system.c")
# the layer declares the calls the stand-ins take over as a DLL's; the
# linker says so of each one it finds in the program itself
WINDOWS_STRICT_LINK = ["/IGNORE:4217"]
# the same for the Windows program: the linker's own words for it
# (log_test.cpp makes the call that cuts the log off slow; files_test.cpp has
# Windows name no folder for the user)
WINDOWS_TEST_WRAPS = {"saves_test.cpp": ["/WRAP:" + call for call in saves_test.WINDOWS_WRAPS],
                      "log_test.cpp": ["/WRAP:port_host_ftruncate"], "files_test.cpp": ["/WRAP:port_host_user_folder", "/WRAP:_commit",
                                                                                                "/WRAP:port_host_ftruncate", "/WRAP:port_host_disk_fills_room",
                                                                                                "/WRAP:port_copies_fit"]}
# the C library's calls that take a file's name as bytes or have a fault of
# their own on Windows (host_windows.c, "names"): no runtime file may call
# one (as the C source has them)
WINDOWS_PLAIN_FILE_CALLS = ("fopen", "remove", "rename", "_open", "_unlink", "_mkdir", "_rmdir", "_chsize", "_chsize_s",
                            "_stat64", "_stat", "_findfirst64", "_access")
# the port's Windows start-up: the entry point (start.c) and, for each C
# library DLL, the part that goes with it. Every Windows program here is
# linked with start.c and the part for its C library DLL (msvcrt.dll, or
# ucrtbase.dll with --windows-library ucrtbase); port/probe.py takes the
# same files for its Windows images
WINDOWS_START = "windows/start.c"
WINDOWS_START_LIBRARY = {"msvcrt": "windows/start_msvcrt.c", "ucrtbase": "windows/start_ucrtbase.c"}
WINDOWS_ENTRY = "port_windows_start"
# the start-up's own test (plain C), linked with the start-up for each C
# library DLL, and once more with main under the plain symbol "main"; its
# runs: (mode, extra environment, the exit status, the lines its output
# must have, in this order, the lines it must not have, what its standard
# error must have: a text, or a list of texts and patterns, each a text it
# must hold or a compiled pattern one of its lines must match)
WINDOWS_START_TEST = "windows/start_test.c"
# the status of a program the start-up's console handler ended, which is
# the one Windows's default handler gives; a Linux host sees a Wine
# program's status through the host's own, which keeps its lowest byte
WINDOWS_CONSOLE_EVENT_STATUS = 0xC000013A
# a thread's line at the time limit (start.c, port_thread_place): its id,
# whether it is the main thread, its instruction and stack pointers, its
# stack's top and its words from the stack pointer up (group 2); or a
# thread that ended or could not be read
WINDOWS_THREAD_LINE = re.compile(
    r"^port windows: thread 0x[0-9a-f]{8}( \(the main thread\))?(?: at 0x[0-9a-f]{8} \(image base 0x[0-9a-f]{8}\); "
    r"stack pointer 0x[0-9a-f]{8}, top (?:0x[0-9a-f]{8}|unknown)(?:; stack words:((?: 0x[0-9a-f]{8})+| none \(the "
    r"stack pointer is outside the thread's stack\)))?| could not be opened \(it may have ended\)| at an unknown "
    r"place \((?:its registers could not be read|it could not be held still)\))$")
WINDOWS_THREADS_HEAD = re.compile(r"^port windows: the threads at the time limit: (\d+) \(the time limit's own two left "
                                  r"out\), each held still in turn; up to (\d+) stack words each, from the stack "
                                  r"pointer up$")
WINDOWS_THREADS_END = re.compile(r"^port windows: the threads' places end \(lines written: (\d+)\)$")
# the same list at a crash: the
# line before it, and the crash line's address, which the first thread's
# line (the thread that crashed, as the exception left it) must give too
WINDOWS_CRASH_THREADS_HEAD = re.compile(r"^port windows: the threads at the crash: (\d+) \(the thread that crashed "
                                        r"first, as the exception left it; the report's own thread left out\), each "
                                        r"other held still in turn; up to (\d+) stack words each, from the stack "
                                        r"pointer up$")
WINDOWS_CRASH_AT = re.compile(r"^port windows: crash: exception 0x[0-9a-f]{8} at (0x[0-9a-f]{8}) ")
WINDOWS_THREAD_AT = re.compile(r"^port windows: thread 0x[0-9a-f]{8}( \(the main thread\))? at (0x[0-9a-f]{8}) ")
# the same list at a request (HALO2_PORT_WINDOWS_PLACES_FILE)
WINDOWS_REQUEST_THREADS_HEAD = re.compile(r"^port windows: the threads at request (\d+): (\d+) \(the requests' own "
                                          r"thread left out\), each held still in turn; up to (\d+) stack words "
                                          r"each, from the stack pointer up$")
# the line that says the list was not done in its time
WINDOWS_PLACES_LATE = "port windows: the threads' places were not done in 10 s; the process ends at once"
# the word the start-up test's waiting thread keeps on its stack (timed-threads)
WINDOWS_THREAD_MARK = "0x7e57c0de"
# a thread as it starts and ends (start.c, port_thread_seen; with
# HALO2_PORT_WINDOWS_NEW_THREADS=1): its id, whether it is the main thread,
# its stack's lowest address and its top; and its id at its end
WINDOWS_NEW_THREAD_LINE = re.compile(r"^port windows: new thread (0x[0-9a-f]{8})( \(the main thread\))?; stack "
                                     r"(0x[0-9a-f]{8}) to (0x[0-9a-f]{8})$")
WINDOWS_ENDED_THREAD_LINE = re.compile(r"^port windows: ended thread (0x[0-9a-f]{8})$")
# the start-up test's own lines in that run: a thread's id and a word of
# its stack
WINDOWS_NEW_THREAD_SAID = re.compile(r"^(main|new) thread (0x[0-9a-f]{8}) word (0x[0-9a-f]{8})$")
WINDOWS_START_RUNS = [
    ("", {}, 7,
     ["checks failed: 0", "exit-time atexit registered after on_exit", "exit-time on_exit status 7 data ok",
      "exit-time atexit registered before on_exit"], [], None),
    ("return", {}, 9, ["ok on_exit takes a function", "exit-time on_exit status 9 data ok"], [], None),
    ("end", {}, 5, ["exit-time atexit registered after on_exit", "exit-time end status 5 data ok"],
     ["exit-time atexit registered before on_exit"], None),
    ("graphics", {}, 18, ["exit-time graphics ended", "exit-time atexit registered last",
                          "exit-time atexit registered before on_exit"], [], None),
    ("places", {}, 0,
     ["ok on_exit refuses a fifth function", "exit-time place 3 status 0", "exit-time place 2 status 0",
      "exit-time place 1 status 0", "exit-time place 0 status 0"], [], None),
    # a crash: the line, then every thread's place (the lines' count and
    # form, the thread that crashed first: WINDOWS_CRASH_PLACES below)
    ("crash", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at ",
                              re.compile(r"^port windows: crash: .*; stack: 0x[0-9a-f]{8}(?: 0x[0-9a-f]{8})*$"),
                              "port windows: the threads at the crash: 1 (", "up to 256 stack words each"]),
    # a call into data: the report says "running", with the crash's own
    # address
    ("crash-data", {}, 3, [], ["the data ran"],
     [re.compile(r"^port windows: crash: exception 0xc0000005 at (0x[0-9a-f]{8}) \(image base 0x[0-9a-f]{8}\); running "
                 r"\1; stack: ")]),
    ("crash-thread", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at ",
                                     "port windows: the threads at the crash: 2 ("]),
    # the main thread's crash with a thread of the test's waiting: its
    # line holds its word
    ("crash-threads", {}, 3, ["ok the marked thread waits"], [],
     ["port windows: crash: exception 0xc0000005 at ", "port windows: the threads at the crash: 2 (",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} at .*; stack words: .*" + WINDOWS_THREAD_MARK),
      "port windows: the threads' places end (lines written: 2)"]),
    ("crash-words", {"HALO2_PORT_WINDOWS_STACK_WORDS": "3"}, 3, ["ok the marked thread waits"], [],
     ["port windows: crash: exception 0xc0000005 at ", "up to 3 stack words each",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} \(the main thread\) at .*; stack words: 0x[0-9a-f]{8} "
                 r"0x[0-9a-f]{8} 0x[0-9a-f]{8}$")]),
    # the list cannot be made (the thread that crashed holds the heap's
    # lock): the crash line, the line that says so after the list's time,
    # no list
    ("crash-locked", {}, 3, ["ok the main thread holds the heap's lock"], [],
     ["port windows: crash: exception 0xc0000005 at ", WINDOWS_PLACES_LATE]),
    # the time limit comes while a crash's report is being written: it
    # says nothing, and the crash ends the program
    ("crash-timed", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 3, ["ok the main thread holds the heap's lock"], [],
     ["port windows: crash: exception 0xc0000005 at ", WINDOWS_PLACES_LATE]),
    # a crash in an exit-time function after the time limit's list: the
    # crash line alone, the one list the time limit's
    ("timed-crash", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 3, ["exit-time function crashes"],
     ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      "port windows: the threads at the time limit: ", "port windows: crash: exception 0xc0000005 at "]),
    # the callers past the first 4096 words: the three functions above the
    # one that crashed, main and the start-up
    ("crash-deep", {}, 3, [], [], [re.compile(r"^port windows: crash: exception 0xc0000005 at .*; stack: "
                                              r"0x[0-9a-f]{8}(?: 0x[0-9a-f]{8}){4,}$")]),
    # a stack overflow of the main thread: the line with its callers, once
    # (by the filter's own thread, in the room the start-up kept; checked
    # below), and the threads' places after it
    ("overflow", {}, 3, [], [], [OVERFLOW_LINE_RE, "port windows: the threads at the crash: 1 ("]),
    ("abort", {}, 3, [], [], None),
    ("timed", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 5,
     ["exit-time thread: another", "exit-time atexit registered after on_exit", "exit-time on_exit status 5 data ok",
      "exit-time atexit registered before on_exit"], ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      re.compile(r"^port windows: the main thread at 0x[0-9a-f]{8} \(image base 0x[0-9a-f]{8}\); stack: "
                 r"0x[0-9a-f]{8}(?: 0x[0-9a-f]{8})+$")]),
    # every thread's place at the limit: the
    # main thread's line and the waiting thread's with its word (and the
    # lines' count and form, below)
    ("timed-threads", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 5,
     ["ok the marked thread waits", "exit-time thread: another", "exit-time atexit registered after on_exit",
      "exit-time on_exit status 5 data ok", "exit-time atexit registered before on_exit"],
     ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      "port windows: the threads at the time limit: ", "up to 256 stack words each",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} \(the main thread\) at 0x[0-9a-f]{8} \(image base "
                 r"0x[0-9a-f]{8}\); stack pointer 0x[0-9a-f]{8}, top 0x[0-9a-f]{8}; stack words(?:: 0x[0-9a-f]{8})"
                 r"(?: 0x[0-9a-f]{8})+$"),
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} at .*; stack words: .*" + WINDOWS_THREAD_MARK),
      "port windows: the threads' places end ("]),
    ("timed-words", {"HALO2_PORT_WINDOWS_SECONDS": "1", "HALO2_PORT_WINDOWS_STACK_WORDS": "3"}, 5,
     ["ok the marked thread waits", "exit-time thread: another", "exit-time on_exit status 5 data ok"],
     ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit", "up to 3 stack words each",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} \(the main thread\) at .*; stack words: 0x[0-9a-f]{8} "
                 r"0x[0-9a-f]{8} 0x[0-9a-f]{8}$")]),
    ("timed-hang", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 5,
     ["exit-time thread: another", "exit-time function begins and does not finish"],
     ["exit-time function done", "exit-time on_exit status 5 data ok", "the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      "port windows: the exit-time functions did not finish in 5 s; the process ends at once"]),
    # the threads' places on request: two requests, two whole lists (the
    # lists themselves checked below, request_places_problems)
    ("request", {"HALO2_PORT_WINDOWS_PLACES_FILE": "REQUEST"}, 0,
     ["ok the marked thread waits", "ok the request file is named",
      "ok request 1: the file was made and the start-up removed it",
      "ok request 2: the file was made and the start-up removed it"], [],
     ["port windows: the threads at request 1: ", "port windows: the threads at request 2: "]),
    ("timed-return", {"HALO2_PORT_WINDOWS_SECONDS": "30"}, 3, [], [], None),
    # the threads as they start:
    # the lines themselves checked below, new_thread_problems
    ("new-threads", {"HALO2_PORT_WINDOWS_NEW_THREADS": "1"}, 0, ["ok a thread of the test's begins"], [],
     [WINDOWS_NEW_THREAD_LINE, WINDOWS_ENDED_THREAD_LINE]),
    # an exit-time function that never finishes: 15 s, on every way out
    ("exit-hang", {}, 15, ["exit-time function begins and does not finish"],
     ["exit-time function done", "exit-time on_exit status 15 data ok"],
     "port windows: the exit-time functions did not finish in 15 s; the process ends at once"),
    ("window-hang", {}, WINDOWS_CONSOLE_EVENT_STATUS, ["exit-time function begins and does not finish"],
     ["exit-time function done", "no end came"],
     "port windows: the exit-time functions did not finish in 15 s; the process ends at once"),
    # a library whose last call must not be waited for (WINDOWS_LAST_CALL)
    ("library-exit", {}, 16, ["ok the library is loaded"], [], None),
    ("library-end", {}, 17, ["ok the library is loaded", "exit-time end status 17 data ok"], [], None),
    ("library-window", {}, WINDOWS_CONSOLE_EVENT_STATUS, ["ok the library is loaded"], ["no end came"], None),
    ("library-crash", {}, 3, ["ok the library is loaded"], [], ["port windows: crash: exception 0xc0000005 at "]),
    # a crash in a library's code, and one that is no bad address
    ("crash-library", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at "]),
    ("crash-divide", {}, 3, [], [], ["port windows: crash: exception 0xc0000094 at "]),
    ("two-exits", {}, 11,
     ["exit-time slow function begins", "exit-time slow function done", "exit-time on_exit status 11 data ok"],
     [], None),
    ("exit-in-exit", {}, 13, ["exit-time function calls exit"], [], None),
    ("interrupt", {}, WINDOWS_CONSOLE_EVENT_STATUS,
     ["waiting for Ctrl+C", "exit-time thread: another", "exit-time atexit registered after on_exit",
      "exit-time on_exit status -1073741510 data ok", "exit-time atexit registered before on_exit"],
     ["no event came"], "port windows: Ctrl+C; the program ends through exit"),
    ("interrupt-hang", {}, WINDOWS_CONSOLE_EVENT_STATUS,
     ["waiting for Ctrl+C", "exit-time thread: another", "exit-time function begins and does not finish"],
     ["exit-time function done", "exit-time on_exit status -1073741510 data ok", "no event came"],
     "port windows: Ctrl+C; the program ends through exit"),
    ("host-interrupt", {}, WINDOWS_CONSOLE_EVENT_STATUS,
     ["exit-time thread: another", "exit-time atexit registered after on_exit",
      "exit-time on_exit status -1073741510 data ok", "exit-time atexit registered before on_exit"],
     ["no end came"], "port windows: an interrupt from the program (port_host_interrupt); the program ends through "
                      "exit, as at Ctrl+C"),
    ("interrupt-main", {}, 14,
     ["exit-time function waits for Ctrl+C", "exit-time function done", "exit-time on_exit status 14 data ok"],
     [], "port windows: Ctrl+C; the program ends through exit"),
    ("break", {}, WINDOWS_CONSOLE_EVENT_STATUS,
     ["exit-time thread: another", "exit-time atexit registered after on_exit",
      "exit-time on_exit status -1073741510 data ok", "exit-time atexit registered before on_exit"],
     ["no event came"], "port windows: Ctrl+Break; the program ends through exit"),
    ("close", {}, WINDOWS_CONSOLE_EVENT_STATUS,
     ["exit-time thread: the event's", "exit-time atexit registered after on_exit",
      "exit-time on_exit status -1073741510 data ok", "exit-time atexit registered before on_exit"],
     ["no event came", "the system's routine returned"], "port windows: the console closed; the program ends through exit"),
]
# the crash runs whose report lists the threads: whether the thread that
# crashed, the first of the list, is the main thread
WINDOWS_CRASH_PLACES = {"crash": True, "crash-thread": False, "crash-threads": True, "crash-words": True,
                        "crash-deep": True, "overflow": True}
# the crash runs with no list of the crash's own, and what the standard
# error must not have in each
WINDOWS_CRASH_NO_PLACES = {
    "crash-locked": ["port windows: the threads at ", "port windows: thread "],
    "crash-timed": ["port windows: the threads at ", "port windows: thread ", "port windows: still running"],
    "timed-crash": ["port windows: the threads at the crash"],
}
# the last line of the report after a crash, which the start file shows the
# player: what it was and whose code it came in (LIBRARY: the C library DLL
# the program is linked against), with the crash line's own exception and
# address
WINDOWS_CRASH_WORDS = {
    **{mode: ("it wrote to memory it does not have, at 0x00000010", "the program itself")
       for mode in ("crash", "crash-thread", "crash-threads", "crash-words", "crash-locked", "crash-timed",
                    "timed-crash", "crash-deep", "library-crash")},
    "crash-data": ("it ran memory that holds no code, at 0x[0-9a-f]{8}", "the program itself"),
    "crash-library": ("it wrote to memory it does not have, at 0x000000[0-9a-f]{2}", "LIBRARY"),
    "crash-divide": ("it divided a number by zero", "the program itself"),
    "overflow": ("a thread's stack was full", "the program itself"),
}


def crash_words_problems(errors, mode, library):
    """what is wrong with the crash report's last line"""
    lines = [line for line in errors.splitlines() if line.strip()]
    what, where = WINDOWS_CRASH_WORDS[mode]
    crash = next((m for m in map(re.compile(r"^port windows: crash: exception (0x[0-9a-f]{8}) at (0x[0-9a-f]{8}) ").match,
                                 lines) if m), None)
    if not crash:
        return ["no crash line"]
    want = r"port windows: the program crashed: %s; in %s, exception %s at %s \(the line \"port windows: crash:\" further " \
           r"up has its callers\)" % (what, where.replace("LIBRARY", re.escape(library + ".dll")), *crash.groups())
    if not lines or not re.fullmatch(want, lines[-1]):
        return ["the last line is '%s'" % (lines[-1] if lines else "")]
    return [] if errors.count("port windows: the program crashed: ") == 1 else ["the crash's words more than once"]


# the library of the start-up test's "library-" runs: the test's own source
# built with a define, its entry point, and what its last call writes
WINDOWS_START_LIBRARY_TEST = ("port_start_library.dll", "-DPORT_START_LIBRARY", "port_start_library_entry@12")
WINDOWS_LAST_CALL = "the library's last call"
# system calls Windows 7 or a later one brought, which the port asks for by
# name and does without where there are none: a program that imports one is
# refused by an older Windows before its first line
WINDOWS_LATER_CALLS = ("GetSystemTimePreciseAsFileTime", "SetProcessInformation", "SetProcessMitigationPolicy",
                       "WaitOnAddress", "WakeByAddressSingle", "WakeByAddressAll", "CreateFile2", "CreateFileMappingFromApp",
                       "MapViewOfFileFromApp", "MapViewOfFile3", "VirtualAlloc2", "VirtualAllocFromApp", "GetSystemCpuSetInformation",
                       "SetThreadInformation", "SetThreadDescription", "GetThreadDescription", "CopyFile2",
                       "PrefetchVirtualMemory", "SetProcessDefaultCpuSets", "GetDpiForSystem",
                       # Windows 7's
                       "K32GetMappedFileNameW", "K32GetMappedFileNameA", "K32GetModuleFileNameExW", "K32EnumProcessModules",
                       "TryAcquireSRWLockExclusive", "TryAcquireSRWLockShared", "SetWaitableTimerEx", "CreateRemoteThreadEx",
                       "GetLogicalProcessorInformationEx", "QueryUnbiasedInterruptTime", "RaiseFailFastException")
# the runs test.py types Ctrl+C in: the line of the program's output it
# waits for, and how many times it types (0.3 s after the line, then 1 s
# apart). Such a run has a terminal of its own for its standard input,
# which makes Wine give the program a console (run_under_wine_terminal)
WINDOWS_START_PRESSES = {
    "interrupt": ("waiting for Ctrl+C", 1),
    "interrupt-hang": ("waiting for Ctrl+C", 2),
    "interrupt-main": ("exit-time function waits for Ctrl+C", 1),
}
WINDOWS_START_ARGUMENTS = ["first", "two words"]
# the game's program started by itself (start.c, "Started by itself"): one
# more run of each program for each of these, by a copy of it with the name
# given in a folder of its own: (what it is, the copy's name, whether
# play.cmd is beside it, one of play.cmd's settings, whether its text
# window is its alone and Enter closes it, the words it must say on its
# standard error, or None where it must start as ever). "return" is the
# mode, so a program that started ends with 9, one that did not with 2
WINDOWS_ALONE_MODE, WINDOWS_ALONE_STARTED, WINDOWS_ALONE_NOT = "return", 9, 2
WINDOWS_ALONE_BESIDE = "and play.cmd starts it: drag the folder that holds the"
WINDOWS_ALONE_ZIP = "If you opened this file inside a ZIP file, unpack the whole ZIP file into a folder"
WINDOWS_ALONE_WAIT = "Press Enter to close this window."
WINDOWS_ALONE_RUNS = [
    ("beside play.cmd", "image-test.exe", True, None, False, WINDOWS_ALONE_BESIDE),
    ("beside play.cmd, by the name a player has it under", "Halo2-Port.exe", True, None, False, WINDOWS_ALONE_BESIDE),
    ("in capitals", "IMAGE-TEST.EXE", True, None, False, WINDOWS_ALONE_BESIDE),
    ("by a double click", "image-test.exe", True, None, True, WINDOWS_ALONE_BESIDE),
    ("from inside a ZIP file", "image-test.exe", False, None, True, WINDOWS_ALONE_ZIP),
    ("by play.cmd", "image-test.exe", True, "HALO2_PORT_DRIVE_D", False, None),
    ("with a drives folder set", "image-test.exe", True, "HALO2_PORT_ROOT", False, None),
    ("with the window set", "image-test.exe", True, "HALO2_PORT_WINDOW", True, None),
    ("by another program, no play.cmd", "image-test.exe", False, None, False, None),
    ("another program by a double click", "check-test.exe", True, None, True, None),
]
# the start-up test in the game's place behind the start file a Windows PC's
# folder has (port/window/demo.py's play.cmd), run by Wine's command
# interpreter, one after another in one folder up to a None and in the next
# folder after it, the folders side by side: (the start, the mode, the
# status the system ends the program with, the status play.cmd must end
# with, the words it must say, words it must not say, whether a crash is in
# log.txt afterwards, and in log-before.txt). Before WINDOWS_PLAY_CLOSED's
# the folder is as a player leaves it who closed the text window while it
# told them what is wrong with their files: that log is no game's, and the
# crash's stays
WINDOWS_PLAY_HELP = "To ask for help, "
WINDOWS_PLAY_CLOSED = "closed while it spoke"
WINDOWS_PLAY_RUNS = [
    ("a first game", "play-fine", 0, 0, ["Close the game's window to end", "not this text window", "The game ended by itself."],
     [WINDOWS_PLAY_HELP, "the program crashed", "ended with status"], False, False),
    ("a crash", "play-crash", 0, 3, ["The game stopped at a fault: the end of", "port windows: the program crashed: ",
                                     "in the program itself, exception 0xc0000005", WINDOWS_PLAY_HELP], ["ended by itself"], True, False),
    ("a start after the crash", "play-fine", 0, 0, ["The game ended by itself."], [WINDOWS_PLAY_HELP, "the program crashed"], False, True),
    ("a second crash", "play-crash", 0, 3, ["port windows: the program crashed: "], [], True, False),
    ("a start that was " + WINDOWS_PLAY_CLOSED, "play-fine", 0, 0, ["The game ended by itself."], [], False, True),
    None,
    ("no fixed place", "play-refused", 0, 2, ["The game cannot run on this PC as it is now:",
                                              "port runtime: a place of the test's is taken", WINDOWS_PLAY_HELP], ["may say why"], False, False),
    ("a library missing", "play-status", 0xc0000135, 0xc0000135, ["a library of Windows that it needs is missing"], ["may say why"], False, False),
    ("an older Windows", "play-status", 0xc0000139, 0xc0000139, ["this Windows is older than"], ["may say why"], False, False),
    ("a library that does not start", "play-status", 0xc0000142, 0xc0000142, ["a library it needs could not start"], [], False, False),
    ("a start that is not allowed", "play-status", 0xc0000022, 0xc0000022, ["a virus scanner did not let it run"], [], False, False),
    ("a fault with no report", "play-status", 0xc0000005, 0xc0000005, ["its own report did not catch"], [], False, False),
    None,
    ("a damaged heap", "play-status", 0xc0000374, 0xc0000374, ["its memory was damaged"], [], False, False),
    ("a library that stops the program", "play-status", 0xc0000409, 0xc0000409, ["the graphics card's driver"], [], False, False),
    ("a start refused", "play-status", 5, 5, ["Windows ended the game with status 5: Windows or a virus scanner"], [], False, False),
    ("another status", "play-status", 77, 77, ["The game ended with status 77: the end of", WINDOWS_PLAY_HELP], ["Windows ended"], False, False),
    ("the window's close", "play-status", 0xc000013a, 0xc000013a, ["ended by its window's close"], [WINDOWS_PLAY_HELP], False, False),
    None,
    ("a crash with make-report.cmd beside the program", "play-crash", 0, 3, [
        "has its callers). For help send report.txt, which make-report.cmd beside the program makes"], [], True, False),
]
# the helper that runs a Windows program of the port's for a set time
# (windows/run_program.py), with the start-up test as the program, side by
# side: (what it is, the mode, by a start file, how long it may run, the
# seconds each request to end gets, what it takes to end it, the program's
# status, words its output must have). The first two are programs of one
# name at one time: the second is asked to close and the first is not. The
# last cannot be ended in the time given (its exit-time function hangs): it
# must be named as left, and the start-up ends it 15 s after the request
WINDOWS_RUNNER = "windows/run_program.py"
WINDOWS_RUNNER_RUNS = [
    ("a program of the same name beside it", "window-short", False, 100, 20, "itself", 21, ["ok the window is open"]),
    ("the window's close", "window-open", False, 3, 20, "window", 0xC000013A, ["the window is asked to close"]),
    ("the window's close, by a start file", "window-open", True, 3, 20, "window", 0xC000013A, ["the window is asked to close"]),
    ("a window that does not answer", "window-deaf", False, 2, 3, "interrupt", 0xC000013A,
     ["the window is asked to close", "port windows: Ctrl+C"]),
    ("a program that does not end", "window-stuck", False, 2, 1, "left", None,
     ["port windows: Ctrl+C", "exit-time function begins and does not finish"]),
]
# what the start-up test's own checks (no mode) print about the C library
# DLL it is linked against, which each run names in HALO2_PORT_TEST_LIBRARY:
# ucrtbase.dll holds the start-up's abort setting (no fault reported to
# the system); msvcrt.dll has no such setting
WINDOWS_START_LIBRARY_LINES = {
    "msvcrt": ["the C library: msvcrt.dll"],
    "ucrtbase": ["the C library: ucrtbase.dll", "ok ucrtbase.dll has _set_abort_behavior",
                 "ok ucrtbase.dll's abort reports no fault to the system",
                 "ok ucrtbase.dll's abort still writes its message"],
}
# The start-up's calls into the system's and the C library's DLLs, as
# Wine's trace of calls into its DLLs (WINEDEBUG=+relay) shows them in one
# more run of the start-up test with no mode ("trace"): the calls the
# image makes on its first thread before the program's own first call (the
# first constructor's getenv of HALO2_PORT_TEST_VALUE), each as (its name,
# a pattern its arguments must match, the value it must return, or None
# for any), in this order and no others. Wine's DLLs make the program's
# arguments and environment as they load, so a run cannot show that the
# start-up asks for them (Microsoft's make them only when asked); the
# trace shows that it does ask, with the arguments as given (msvcrt.dll:
# no file name patterns expanded; ucrtbase.dll: mode 1), and in the order
# Microsoft's own start-up has (ucrtbase.dll: _configure_narrow_argv and
# _initialize_narrow_environment, both 0, before the three calls that read
# what they made); that the abort setting goes to ucrtbase.dll before main;
# that the timer's 1 ms period is asked for and given (0), and kept while
# the window is hidden (Windows 11's rule, which Wine takes and has no use
# for; an older Windows refuses the call), and that no window comes up for
# a drive that is not ready (the mode's lowest bit); that the
# console handler is in place (1) before any constructor runs; and the
# start-up's questions to the environment, the threads' lines' first,
# each unset here. What Microsoft's DLLs and Windows then do with each is
# for a run on Windows.
WINDOWS_START_TRACE_STOP = ("getenv", r'[0-9a-f]{8} "HALO2_PORT_TEST_VALUE"')
WINDOWS_START_TRACE = {
    "msvcrt": [
        ("SetUnhandledExceptionFilter", r"[0-9a-f]{8}", None),
        ("NtQueryVirtualMemory", r"ffffffff,[0-9a-f]{8},00000000,[0-9a-f]{8},0000001c,00000000", "00000000"),
        ("SetThreadStackGuarantee", r"[0-9a-f]{8}", "00000001"),
        ("NtQueryVirtualMemory", r"ffffffff,[0-9a-f]{4}4000,00000000,[0-9a-f]{8},0000001c,00000000", "00000000"),
        ("VirtualProtectEx", r"ffffffff,[0-9a-f]{4}4000,00001000,00000104,[0-9a-f]{8}", "00000001"),
        ("timeBeginPeriod", r"00000001", "00000000"),
        ("LoadLibraryA", r'[0-9a-f]{8} "kernel32.dll"', None),
        ("GetProcAddress", r'[0-9a-f]{8},[0-9a-f]{8} "SetProcessInformation"', None),
        ("SetProcessInformation", r"ffffffff,00000004,[0-9a-f]{8},0000000c", None),
        ("GetErrorMode", r"", None),
        ("SetErrorMode", r"0000000[13579bdf]", None),
        ("__set_app_type", r"00000001", None),
        ("__getmainargs", r"[0-9a-f]{8},[0-9a-f]{8},[0-9a-f]{8},00000000,[0-9a-f]{8}", "00000000"),
        ("SetConsoleCtrlHandler", r"[0-9a-f]{8},00000001", "00000001"),
        # (the program's folder copied, for the file that a crash's last line names)
        ("memcpy", r"[0-9a-f]{8},[0-9a-f]{8},[0-9a-f]{8}", None),
        ("_access", r'[0-9a-f]{8} "[^"]*make-report\.cmd",00000000', "ffffffff"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_NEW_THREADS"', "00000000"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_SECONDS"', "00000000"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_STACK_WORDS"', "00000000"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_PLACES_FILE"', "00000000"),
    ],
    "ucrtbase": [
        ("SetUnhandledExceptionFilter", r"[0-9a-f]{8}", None),
        ("NtQueryVirtualMemory", r"ffffffff,[0-9a-f]{8},00000000,[0-9a-f]{8},0000001c,00000000", "00000000"),
        ("SetThreadStackGuarantee", r"[0-9a-f]{8}", "00000001"),
        ("NtQueryVirtualMemory", r"ffffffff,[0-9a-f]{4}4000,00000000,[0-9a-f]{8},0000001c,00000000", "00000000"),
        ("VirtualProtectEx", r"ffffffff,[0-9a-f]{4}4000,00001000,00000104,[0-9a-f]{8}", "00000001"),
        ("timeBeginPeriod", r"00000001", "00000000"),
        ("LoadLibraryA", r'[0-9a-f]{8} "kernel32.dll"', None),
        ("GetProcAddress", r'[0-9a-f]{8},[0-9a-f]{8} "SetProcessInformation"', None),
        ("SetProcessInformation", r"ffffffff,00000004,[0-9a-f]{8},0000000c", None),
        ("GetErrorMode", r"", None),
        ("SetErrorMode", r"0000000[13579bdf]", None),
        ("_set_app_type", r"00000001", None),
        ("_set_abort_behavior", r"00000000,00000002", None),
        ("_configure_narrow_argv", r"00000001", "00000000"),
        ("_initialize_narrow_environment", r"", "00000000"),
        ("__p___argc", r"", None),
        ("__p___argv", r"", None),
        ("__p__environ", r"", None),
        ("SetConsoleCtrlHandler", r"[0-9a-f]{8},00000001", "00000001"),
        # (the program's folder copied, for the file that a crash's last line names)
        ("memcpy", r"[0-9a-f]{8},[0-9a-f]{8},[0-9a-f]{8}", None),
        ("_access", r'[0-9a-f]{8} "[^"]*make-report\.cmd",00000000', "ffffffff"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_NEW_THREADS"', "00000000"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_SECONDS"', "00000000"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_STACK_WORDS"', "00000000"),
        ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_PLACES_FILE"', "00000000"),
    ],
}
# The status as a Windows parent reads it ("shell", one more run of each
# program): a batch file beside the program runs it in the "break" mode
# under the system's command shell (Wine's cmd.exe) and prints the status
# the shell got (%errorlevel%). The Linux host sees only the status's
# lowest byte; the shell must see the whole of 0xC000013A, as a signed
# number. (Under Wine a Ctrl+C typed at a batch file's console ends the
# shell as well, with no "terminate batch job" question, so that question
# is for Windows itself.)
WINDOWS_START_SHELL_MODE = "break"
WINDOWS_START_SHELL_LINE = "status %d" % (WINDOWS_CONSOLE_EVENT_STATUS - (1 << 32))
TRACE_CALL_RE = re.compile(r"^([0-9a-f]{4}):Call [\w.-]+\.(\w+)\((.*)\) ret=([0-9a-f]{8})$")
TRACE_RET_RE = re.compile(r"^([0-9a-f]{4}):Ret  [\w.-]+\.(\w+)\(\) retval=([0-9a-f]{8}) ret=([0-9a-f]{8})$")
# the system libraries: kernel32 and ws2_32 hold the game's namesakes,
# ntdll the counter and the compiler's helpers, winmm the timer period the
# start-up asks for; the C library is msvcrt (--windows-library: the
# Windows C library DLL the programs are linked against)
WINDOWS_SYSTEM = ("kernel32", "ntdll", "ws2_32", "winmm")


def image_span(exe):
    """a 32-bit Windows image's load address and size, from its PE header"""
    data = pathlib.Path(exe).read_bytes()
    pe = int.from_bytes(data[0x3c:0x40], "little")
    return int.from_bytes(data[pe + 0x34:pe + 0x38], "little"), int.from_bytes(data[pe + 0x50:pe + 0x54], "little")


def traced_calls(text, exe):
    """the calls an image makes into DLLs on the first thread that makes
    one, in Wine's trace of calls (WINEDEBUG=+relay): [name, arguments,
    returned value or None, return address], in order. A call counts as
    the image's when its return address is inside the image."""
    base, size = image_span(exe)
    calls, thread = [], None
    for line in text.splitlines():
        m = TRACE_CALL_RE.match(line)
        if m:
            if not base <= int(m.group(4), 16) < base + size or (thread is not None and m.group(1) != thread):
                continue
            thread = m.group(1)
            calls.append([m.group(2), m.group(3), None, m.group(4)])
            continue
        m = TRACE_RET_RE.match(line)
        if m and m.group(1) == thread:
            for call in reversed(calls):
                if call[0] == m.group(2) and call[3] == m.group(4) and call[2] is None:
                    call[2] = m.group(3)
                    break
    return calls


def start_file_problems(exe, library, wine, env):
    """the start file port/window/demo.py puts in a Windows PC's folder,
    with the start-up test as the game's program: WINDOWS_PLAY_RUNS, one
    command file for each folder. (each run's name with what was wrong with
    it, the log's text)"""
    spec = importlib.util.spec_from_file_location("port_window_demo", ROOT / "port" / "window" / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    start = demo.windows_texts({})[0].encode("ascii")
    run_env = {key: value for key, value in env.items() if not key.startswith("HALO2_PORT_")}
    run_env.update(HALO2_PORT_TEST_LIBRARY=library, LC_ALL="C.UTF-8")
    groups = [[]]
    for one in WINDOWS_PLAY_RUNS:
        if one:
            groups[-1].append(one)
        else:
            groups.append([])

    def play(number, group):
        top = exe.parent / ("%s.play-%d" % (exe.stem, number))
        folder = top / "play (1) x86"
        shutil.rmtree(top, ignore_errors=True)
        (top / "data" / "maps").mkdir(parents=True)
        folder.mkdir()
        (folder / demo.WINDOWS_START).write_bytes(start)
        shutil.copyfile(exe, folder / demo.WINDOWS_PROGRAM)
        if "make-report.cmd" in group[0][0]:
            (folder / "make-report.cmd").write_bytes(b"@rem the test's\r\n")
        lines = ["@echo off", "cd /d \"%~dp0" + folder.name + "\""]
        for at, (name, mode, ends, _, _, _, _, _) in enumerate(group):
            if name.endswith(WINDOWS_PLAY_CLOSED):
                # the start before it moved the crash's log aside, looked at
                # the player's files, spoke, and was closed
                lines += ["move /y log.txt log-before.txt > nul", "echo port link: game data: a stand-in's> log.txt",
                          "echo a look> log-look.txt"]
            lines += ["set HALO2_PORT_TEST_MODE=" + mode, "set HALO2_PORT_TEST_STATUS=%d" % (ends - (1 << 32) if ends >> 31 else ends),
                      "cmd /c %s \"%%~dp0data\" < nul > ..\\screen-%d.txt 2>&1" % (demo.WINDOWS_START, at),
                      "(echo status %%errorlevel%%)> ..\\status-%d.txt" % at,
                      "copy log.txt ..\\log-%d.txt > nul" % at,
                      "if exist log-before.txt copy log-before.txt ..\\before-%d.txt > nul" % at]
        (top / "all.cmd").write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))
        said, results = [], []
        run_under_wine([wine, "cmd", "/c", "Z:" + str(top / "all.cmd").replace("/", "\\")], said, top / "all.out", env=run_env,
                       timeout=300)

        def text(name):
            return (top / name).read_text(errors="replace").replace("\r", "") if (top / name).exists() else ""

        for at, (name, mode, _, status, has, has_not, crash, crash_before) in enumerate(group):
            screen, ended = text("screen-%d.txt" % at), re.search(r"status (-?\d+)", text("status-%d.txt" % at))
            wrong = [] if ended and int(ended.group(1)) & 0xffffffff == status else \
                ["%s, not status 0x%x" % (ended.group(0) if ended else "no status", status)]
            wrong += ["no '%s'" % words for words in has if words not in screen]
            wrong += ["it says '%s'" % words for words in has_not if words in screen]
            for log, where, want in (("log-%d.txt", "log.txt", crash), ("before-%d.txt", "log-before.txt", crash_before)):
                kept = "port windows: the program crashed: " in text(log % at)
                if kept != want and (want or where == "log.txt"):
                    wrong.append("the crash is %s %s" % ("in" if kept else "not in", where))
            said.append("$ (under Wine) play.cmd, %s\n%s" % (name, screen))
            results.append((name, wrong))
        shutil.rmtree(top)
        return results, said

    with concurrent.futures.ThreadPoolExecutor(len(groups)) as pool:
        played = list(pool.map(play, range(len(groups)), groups))
    return [one for results, _ in played for one in results], "\n".join(line for _, said in played for line in said)


def runner_problems(exe, library, env):
    """WINDOWS_RUNNER_RUNS with this program: (each run's name with what was
    wrong with it, the log's text)"""
    spec = importlib.util.spec_from_file_location("port_run_program", ROOT / "port" / "runtime" / WINDOWS_RUNNER)
    runner = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(runner)
    run_env = {key: value for key, value in env.items() if not key.startswith("HALO2_PORT_")}
    said = []

    def running(number):
        """whether the process is there and has not ended (one that has, and
        nobody asked for its status yet, has no command line)"""
        try:
            return bool(pathlib.Path("/proc/%d/cmdline" % number).read_bytes())
        except OSError:
            return False

    def one(number, name, mode, by_file, seconds, patience, how, status, has):
        # names a start file must hold whole (Wine's %~dp0, which play.cmd
        # asks for its own folder, loses a "%")
        folder = exe.parent / ("%s.run (%d) %s" % (exe.stem, number, "x86" if by_file else "100%"))
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir()
        program = pathlib.Path(shutil.copyfile(exe, folder / exe.name))
        if by_file:
            program = folder / "play.cmd"
            program.write_bytes(b'@echo off\r\n"%%~dp0%s"\r\n' % exe.name.encode())
        # a start file as a person names one: by its name in the run's folder
        named, place = (program.name, folder) if by_file else (program, None)
        begun = time.monotonic()
        result = runner.run([named, "two words"], seconds, folder / "out", place, patience=patience, environment=run_env,
                            settings={"HALO2_PORT_TEST_MODE": mode, "HALO2_PORT_TEST_LIBRARY": library})
        text = (folder / "out" / "output.txt").read_text(errors="replace")
        said.append("$ (under Wine) run_program.py, %s: %s\n%s" % (name, result, text))
        if how == "left" and not result.left and time.monotonic() - begun - result.seconds > 15:
            # on a busy host the asking alone took longer than the start-up gives a program that hangs: it has ended this one
            how, status = "interrupt", 0xC000013A
        wrong = [] if (result.how, result.status) == (how, status) else ["ended by %s, status %s" % result[:2]]
        wrong += ["no '%s'" % words for words in has if words not in text]
        if how == "itself" and "asked to close" in text:
            wrong.append("it was asked to close with the other one")
        if bool(result.left) != (how == "left"):
            wrong.append("left: %s" % result.left)
        # the start-up's own time limit ends what was left
        end = time.monotonic() + 40
        while any(running(number) for number, _ in result.left) and time.monotonic() < end:
            time.sleep(0.2)
        if time.monotonic() >= end:
            wrong.append("what was left did not end")
        else:
            shutil.rmtree(folder)
        return name, wrong

    with concurrent.futures.ThreadPoolExecutor(len(WINDOWS_RUNNER_RUNS)) as pool:
        results = [f.result() for f in [pool.submit(one, n, *run) for n, run in enumerate(WINDOWS_RUNNER_RUNS)]]
    return results, "\n".join(said)


def start_trace_problems(calls, library):
    """what differs between the image's traced calls before the program's
    own first one and WINDOWS_START_TRACE[library]"""
    stop_name, stop_args = WINDOWS_START_TRACE_STOP
    ends = [i for i, c in enumerate(calls) if c[0] == stop_name and re.fullmatch(stop_args, c[1])]
    if not ends:
        return ["the program's own first call (%s of HALO2_PORT_TEST_VALUE) is not in the trace" % stop_name]
    seen, want = calls[:ends[0]], WINDOWS_START_TRACE[library]
    problems = []
    for i in range(max(len(seen), len(want))):
        if i >= len(seen):
            problems.append("no call %s where the start-up's call %d should be" % (want[i][0], i + 1))
        elif i >= len(want):
            problems.append("an extra call %s(%s)" % (seen[i][0], seen[i][1]))
        elif seen[i][0] != want[i][0] or not re.fullmatch(want[i][1], seen[i][1]) or \
                (want[i][2] is not None and seen[i][2] != want[i][2]):
            problems.append("call %d is %s(%s) returning %s, not %s with %s returning %s"
                            % (i + 1, seen[i][0], seen[i][1], seen[i][2], want[i][0], want[i][1] or "nothing",
                               want[i][2] or "anything"))
    return problems


def thread_places_problems(lines, crash_main=None):
    """What is wrong with the threads' places a timed start-up test run
    wrote on its standard error (start.c, port_threads_places): the count
    before them, the lines and the count after them must agree, every
    line must have its form (WINDOWS_THREAD_LINE), the main thread must be
    listed once, and no line may give more words than the count before
    them says. For a crash's list (crash_main: whether the main thread
    crashed) the line before them is the crash's, the crash line comes
    before it, once, and the first thread's line is the thread that
    crashed: at the crash line's address, the main thread or not as
    given, with stack words."""
    problems = []
    if crash_main is not None:
        crashes = [i for i, l in enumerate(lines) if l.startswith("port windows: crash: ")]
        heads_at = [i for i, l in enumerate(lines) if WINDOWS_CRASH_THREADS_HEAD.match(l)]
        if len(crashes) != 1 or len(heads_at) != 1 or crashes[0] > heads_at[0]:
            return ["the threads' places at a crash: %d crash lines and %d lines before the places, not one each in "
                    "that order" % (len(crashes), len(heads_at))]
        if any(WINDOWS_THREADS_HEAD.match(l) for l in lines):
            problems.append("the threads' places: the time limit's list as well as the crash's")
        first = lines[heads_at[0] + 1] if heads_at[0] + 1 < len(lines) else ""
        at, crash_at = WINDOWS_THREAD_AT.match(first), WINDOWS_CRASH_AT.match(lines[crashes[0]])
        if not at or not crash_at or at.group(2) != crash_at.group(1):
            problems.append("the threads' places: the first line is not the thread that crashed, at the crash "
                            "line's address (%s)" % first[:120])
        elif bool(at.group(1)) != crash_main:
            problems.append("the threads' places: the thread that crashed is %sthe main thread"
                            % ("" if at.group(1) else "not "))
        elif "; stack words: 0x" not in first:
            problems.append("the threads' places: the thread that crashed has no stack words")
    heads = [m for m in ((WINDOWS_THREADS_HEAD if crash_main is None else WINDOWS_CRASH_THREADS_HEAD).match(l)
                         for l in lines) if m]
    ends = [m for m in (WINDOWS_THREADS_END.match(l) for l in lines) if m]
    places = [l for l in lines if l.startswith("port windows: thread ")]
    if len(heads) != 1 or len(ends) != 1:
        return ["the threads' places: %d lines before them and %d after, not one each" % (len(heads), len(ends))]
    count, words = int(heads[0].group(1)), int(heads[0].group(2))
    if not count or count != len(places) or count != int(ends[0].group(1)):
        problems.append("the threads' places: %d said before them, %d lines, %s said after them"
                        % (count, len(places), ends[0].group(1)))
    bad = [l for l in places if not WINDOWS_THREAD_LINE.match(l)]
    if bad:
        problems.append("the threads' places: %d lines not in their form, the first: %s" % (len(bad), bad[0][:200]))
    main = [l for l in places if " (the main thread) " in l]
    if len(main) != 1:
        problems.append("the threads' places: the main thread listed %d times, not once" % len(main))
    many = [l for l in places if WINDOWS_THREAD_LINE.match(l) and WINDOWS_THREAD_LINE.match(l).group(2)
            and len(re.findall(r"0x[0-9a-f]{8}", WINDOWS_THREAD_LINE.match(l).group(2))) > words]
    if many:
        problems.append("the threads' places: %d lines give more than %d words" % (len(many), words))
    return problems


def new_thread_problems(lines, errors):
    """What is wrong with the lines a start-up test run wrote as its
    threads began and ended (start.c, port_thread_seen; the "new-threads"
    run): every such line in its form, one "new thread" line a thread, the
    main thread's marked and the other's not, the word each thread said it
    keeps on its stack inside the stack its line gives, and the second
    thread's "ended thread" line after its "new thread" line."""
    problems, new, ended, said = [], {}, {}, {}
    for at, line in enumerate(errors):
        if line.startswith("port windows: new thread") or line.startswith("port windows: ended thread"):
            m, e = WINDOWS_NEW_THREAD_LINE.match(line), WINDOWS_ENDED_THREAD_LINE.match(line)
            if m:
                if m.group(1) in new:
                    problems.append("thread %s: two 'new thread' lines" % m.group(1))
                new[m.group(1)] = (at, bool(m.group(2)), int(m.group(3), 16), int(m.group(4), 16))
            elif e:
                ended[e.group(1)] = at
            else:
                problems.append("a thread's line not in its form: %s" % line[:200])
    for line in lines:
        m = WINDOWS_NEW_THREAD_SAID.match(line)
        if m:
            said[m.group(1)] = (m.group(2), int(m.group(3), 16))
    if set(said) != {"main", "new"}:
        return problems + ["the test did not say both threads' ids and words: %s" % sorted(said)]
    for who, (tid, word) in sorted(said.items()):
        if tid not in new:
            problems.append("the %s thread %s: no 'new thread' line" % (who, tid))
            continue
        _, main, low, top = new[tid]
        if main != (who == "main"):
            problems.append("the %s thread %s: marked %s" % (who, tid, "the main thread" if main else "not the main"))
        if not low <= word < top:
            problems.append("the %s thread %s: its word 0x%08x outside its line's stack 0x%08x to 0x%08x"
                            % (who, tid, word, low, top))
    tid = said["new"][0]
    if tid not in ended:
        problems.append("the second thread %s: no 'ended thread' line" % tid)
    elif tid in new and ended[tid] < new[tid][0]:
        problems.append("the second thread %s: its 'ended thread' line before its 'new thread' line" % tid)
    if sum(1 for v in new.values() if v[1]) != 1:
        problems.append("%d lines marked the main thread, not one" % sum(1 for v in new.values() if v[1]))
    return problems


def request_places_problems(lines, requests):
    """What is wrong with the threads' places a start-up test run wrote
    at its requests (start.c, port_requests): a list for each request, in
    order, each with its line before and after, their counts the lines',
    every line in its form, the main thread once in each, and the test's
    marked thread's word in each."""
    problems, lists, now = [], [], None
    for line in lines:
        head = WINDOWS_REQUEST_THREADS_HEAD.match(line)
        if head:
            now = {"request": int(head.group(1)), "said": int(head.group(2)), "places": [], "ended": None}
            lists.append(now)
        elif now is not None and line.startswith("port windows: thread "):
            now["places"].append(line)
        elif now is not None and WINDOWS_THREADS_END.match(line):
            now["ended"] = int(WINDOWS_THREADS_END.match(line).group(1))
            now = None
    if [l["request"] for l in lists] != list(range(1, requests + 1)):
        return ["the threads' places on request: lists for requests %s, not 1 to %d"
                % ([l["request"] for l in lists], requests)]
    for l in lists:
        if not l["said"] or l["said"] != len(l["places"]) or l["ended"] != l["said"]:
            problems.append("request %d: %d said before the places, %d lines, %s said after them"
                            % (l["request"], l["said"], len(l["places"]), l["ended"]))
        bad = [p for p in l["places"] if not WINDOWS_THREAD_LINE.match(p)]
        if bad:
            problems.append("request %d: %d lines not in their form, the first: %s" % (l["request"], len(bad), bad[0][:200]))
        if sum(1 for p in l["places"] if " (the main thread) " in p) != 1:
            problems.append("request %d: the main thread not listed once" % l["request"])
        if not any(WINDOWS_THREAD_MARK in p for p in l["places"]):
            problems.append("request %d: no line holds the marked thread's word" % l["request"])
    return problems


def coff_exports(probe, tools, dll):
    p = subprocess.run([tools["readobj"], "--coff-exports", dll], capture_output=True, text=True)
    return re.findall(r"^\s*Name: (\S+)$", p.stdout, re.M)


def import_library(tools, dll_dir, name, decorated, out, log):
    """an import library for a DLL in dll_dir, made from its export list, in
    which the names in decorated carry their argument bytes as Microsoft's
    import libraries give them (_Sleep@4 for the stub, __imp__Sleep@4 for
    the pointer; the DLL's own name stays Sleep): what a Windows SDK's
    kernel32.lib holds. Returns the library and the decorated names."""
    probe = load_probe()
    dll = os.path.join(dll_dir, name + ".dll")
    exports = coff_exports(probe, tools, dll)
    lines = [("%s@%d" % (e, decorated[e])) if e in decorated else e for e in exports]
    definition = out / (name + ".def")
    definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(lines)))
    lib = out / (name + ".lib")
    p = run([tools["dlltool"], "-m", "i386", "-k", "-d", str(definition), "-l", str(lib), "-D", name + ".dll"], log)
    return (lib if p.returncode == 0 else None), set(exports)


def coff_symbols(obj, defined):
    """an object's defined (T) or undefined (U) names"""
    p = subprocess.run([nm_tool(), obj], capture_output=True, text=True)
    names = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if defined and len(parts) == 3 and parts[1] in "TDBR":
            names.append(parts[2])
        elif not defined and len(parts) == 2 and parts[0] == "U":
            names.append(parts[1])
    return names


def run_under_wine(cmd, log, out_path, **kw):
    """Runs a Windows program with its output in files (out_path and
    out_path.err), not pipes, and waits for the program alone. Wine may
    start background services for the program (its device services, when
    the system's gamepad library is loaded) that inherit the program's
    output and outlive it; a pipe would then stay open after the program
    has ended. Returns the output without carriage returns and the exit
    status ("timeout" when it did not end in time)."""
    err_path = pathlib.Path(str(out_path) + ".err")
    with open(out_path, "wb") as stdout_file, open(err_path, "wb") as err_file:
        try:
            code = subprocess.run(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=stdout_file, stderr=err_file,
                                  **kw).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    output = out_path.read_text(errors="replace").replace("\r", "")
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + output + err_path.read_text(errors="replace"))
    out_path.write_text(output)
    return output, code


def run_under_wine_terminal(cmd, log, out_path, wait_line, presses, timeout=120, delay=0.3, before_start=None,
                            key=b"\x03", **kw):
    """As run_under_wine, for a run in which Ctrl+C is typed. The program's
    standard input is a terminal of its own (a pseudo-terminal, in a session
    of its own), which makes Wine give the program a console; its output
    still goes to the two files. When wait_line shows in the output (either
    file), the byte 03 is written to the terminal, as a keyboard's Ctrl+C:
    presses times, delay seconds after the line and then 1 s apart. Only
    that terminal's own program gets the key (key: another one than Ctrl+C,
    typed once Wine's console has the terminal, which it takes from line
    mode as it begins to read: a key typed before that is thrown away).
    before_start, if given, runs in the program's process before it starts.
    Returns the output, the exit status and the number of presses typed."""
    import fcntl
    import pty
    import termios
    err_path = pathlib.Path(str(out_path) + ".err")
    master, slave = pty.openpty()

    def own_terminal():
        os.setsid()
        fcntl.ioctl(0, termios.TIOCSCTTY, 0)
        if before_start:
            before_start()

    typed, seen, code = 0, None, None
    with open(out_path, "wb") as stdout_file, open(err_path, "wb") as err_file:
        p = subprocess.Popen(cmd, cwd=ROOT, stdin=slave, stdout=stdout_file, stderr=err_file,
                             preexec_fn=own_terminal, close_fds=True, **kw)
        os.close(slave)
        began = time.time()
        while time.time() - began < timeout:
            code = p.poll()
            if code is not None:
                break
            if seen is None and (wait_line.encode() in out_path.read_bytes() or
                                 wait_line.encode() in err_path.read_bytes()) and \
                    (key == b"\x03" or not termios.tcgetattr(master)[3] & termios.ICANON):
                seen = time.time()
            if seen is not None and typed < presses and time.time() - seen >= delay + typed:
                os.write(master, key)
                typed += 1
            time.sleep(0.02)
        if code is None:
            p.kill()
            p.wait()
            code = "timeout"
    os.close(master)
    output = out_path.read_text(errors="replace").replace("\r", "")
    log.append("$ " + " ".join(str(c) for c in cmd) + " (a terminal of its own; %s typed %d times)\n" % (
        "Ctrl+C" if key == b"\x03" else "a key", typed) +
               output + err_path.read_text(errors="replace"))
    out_path.write_text(output)
    return output, code, typed


def run_windows(args):
    """--windows [--wine]: builds the runtime's files for Windows
    (WINDOWS_RUNTIME), namesakes_test.cpp and port/online's offline file
    as game objects for the msvc target, and links them with lld-link
    against import libraries made from Wine's DLLs' export lists, with the
    game's 46 namesakes decorated in kernel32's and ws2_32's as Microsoft's
    are, so the system library offers every one of them. The runtime's
    objects come first on the link line. Checks:
    - the link map: each namesake is defined by the runtime's (or the online
      file's) object, and none is imported (no __imp__ name for it);
    - the guard: a host object that imports one of them (Sleep) makes the
      link fail with "duplicate symbol", so a wrong binding cannot pass
      silently;
    - the control: a program without the runtime takes Windows's stub for
      Sleep, which the test's address check sees (run under Wine);
    - with --wine, the test program under Wine: every check passes.
    Every program is linked with the port's Windows start-up
    (windows/start.c and the part for the C library DLL: msvcrt.dll, or
    ucrtbase.dll with --windows-library ucrtbase, whose run has its own
    folder, build/port/runtime/windows-ucrtbase); with --wine, the start-up's
    own test (windows/start_test.c) runs too, linked with each C library
    DLL's part (WINDOWS_START_RUNS).
    Prints the summary; returns the exit status."""
    # --family: one test alone, or the host layer's or the start-up's part
    # (the namesakes and the link are looked at each time)
    def wanted(*names):
        chosen = getattr(args, "family", None)
        return not chosen or chosen in names or chosen in [n.replace("_test.cpp", "") for n in names]

    parts = [(family, test) for family, test in WINDOWS_MORE_TESTS] + [("host layer", WINDOWS_HOST_TEST), ("start-up", WINDOWS_START_TEST)]
    if not any(wanted(*one) for one in parts):
        print("no family %s; there are: %s" % (args.family, ", ".join(t.replace("_test.cpp", "") for _, t in parts)))
        return 2
    probe = load_probe()
    log = []
    c_library = getattr(args, "windows_library", None) or "msvcrt"
    out = OUT / ("windows" if c_library == "msvcrt" else "windows-" + c_library)
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    report = []

    def done(status):
        (out / "windows.log").write_text("\n".join(log))
        (out / "summary.txt").write_text("\n".join(report) + "\n")
        print("\n".join(report))
        return status

    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=args.windows_dlls))
    if not tools or not dll_dir:
        report.append("windows: needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit "
                      "Windows DLLs (--windows-dlls)")
        return done(2)

    # the runtime's files
    runtime = []
    for name in WINDOWS_RUNTIME:
        obj = out / (pathlib.Path(name).stem + ".obj")
        p = run(WINDOWS_CC + ["-c", "port/runtime/" + name, "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            report.append("windows: port/runtime/%s: %s" % (name, "does not compile" if p.returncode else "warnings"))
            report.append(p.stderr.strip()[-3000:])
            if p.returncode:
                return done(1)
        runtime.append(obj)
    # the game objects: the test and port/online's offline calls
    game = [c for c in game_command("msvc")[:-1] if c != "-fsyntax-only" and not c.startswith("-ferror-limit")]
    game += [GAME_OPT]
    test_obj, online_obj = out / "namesakes_test.obj", out / "online_offline.obj"
    for src, obj in (("port/runtime/" + WINDOWS_TEST, test_obj), ("port/online/online_offline.cpp", online_obj)):
        p = run(game + ["-c", src, "-o", str(obj)], log)
        if p.returncode != 0:
            report.append("windows: %s does not compile as a game object for the msvc target" % src)
            report.append(p.stderr.strip()[-3000:])
            return done(1)
    # the start-up: start.c and each C library DLL's part, as the runtime's
    # files are built (no warnings); the programs below link start.c with
    # the part for the C library DLL (c_library)
    start_objects = {}
    for key, name in [("start", WINDOWS_START)] + sorted(WINDOWS_START_LIBRARY.items()):
        obj = out / (pathlib.Path(name).stem + ".obj")
        p = run(WINDOWS_CC + ["-c", "port/runtime/" + name, "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            report.append("windows: the start-up's port/runtime/%s %s" % (name, "does not compile" if p.returncode
                                                                         else "has warnings"))
            report.append(p.stderr.strip()[-3000:])
            return done(1)
        start_objects[key] = obj
    start = [start_objects["start"], start_objects[c_library]]
    # with ucrtbase.dll every program also takes the compiler layer's
    # runtime, as the game's image does: the host layer's snprintf is made
    # over _vsnprintf, which that DLL does not export and the compiler
    # layer's runtime defines (msvcrt.dll exports its own)
    compat_obj = out / "compat_msvc_runtime.obj"
    if c_library == "ucrtbase":
        p = run(probe.windows_runtime_command(argparse.Namespace(compat=COMPAT), compat_obj), log)
        if p.returncode != 0:
            report.append("windows: the compiler layer's msvc_runtime.c does not compile for Windows")
            report.append(p.stderr.strip()[-3000:])
            return done(1)
        start.append(compat_obj)

    # the host layer over a Windows as strict as its documents
    # (WINDOWS_STRICT), for the runs that ask what Wine lets pass
    strict_header, strict_define, strict_source = WINDOWS_STRICT
    strict_objects = [out / "host_windows_strict.obj", out / "strict_system.obj"]
    strict_places = out / "places_windows_strict.obj"
    for front, source, obj in ((["-include", "port/runtime/" + strict_header], "host_windows.c", strict_objects[0]),
                               (["-include", "port/runtime/" + strict_header], "places_windows.c", strict_places),
                               ([], strict_source, strict_objects[1])):
        p = run(WINDOWS_CC + front + ["-c", "port/runtime/" + source, "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            report.append("the strict Windows: %s %s:\n%s" % (source, "does not compile" if p.returncode else
                                                             "has warnings", p.stderr.strip()[-3000:]))
            return done(1)

    # the library of the start-up test's "library-" runs
    # (WINDOWS_START_LIBRARY_TEST)
    library_name, define, library_entry = WINDOWS_START_LIBRARY_TEST
    start_library_obj = out / (pathlib.Path(library_name).stem + ".obj")
    p = run(WINDOWS_CC + [define, "-c", "port/runtime/" + WINDOWS_START_TEST, "-o", str(start_library_obj)], log)
    if p.returncode != 0 or p.stderr.strip():
        report.append("the start-up: its test's library %s:\n%s" % ("does not compile" if p.returncode else "has warnings",
                                                                   p.stderr.strip()[-3000:]))
        return done(1)

    # the namesakes and their argument bytes: what the runtime and the
    # online file define for the game (_Name@N)
    own = {}
    owner = {}
    for obj in runtime + [online_obj]:
        for s in coff_symbols(str(obj), True):
            m = re.match(r"^_([A-Za-z]\w*)@(\d+)$", s)
            if m:
                own[m.group(1)] = int(m.group(2))
                owner[s] = obj.name
    # the host calls the runtime's files import (__imp__Name@N)
    imported = {}
    for obj in runtime + list(start_objects.values()):
        for s in coff_symbols(str(obj), False):
            m = re.match(r"^__imp__(\w+)@(\d+)$", s)
            if m:
                imported[m.group(1)] = int(m.group(2))
    # and what the strict Windows's stand-ins and the test's library call
    # themselves: for the import libraries only, the program has none of it
    strict_calls = {}
    for obj in strict_objects + [start_library_obj]:
        for s in coff_symbols(str(obj), False):
            m = re.match(r"^__imp__(\w+)@(\d+)$", s)
            if m:
                strict_calls[m.group(1)] = int(m.group(2))
    libraries, namesakes = [], {}
    msvcrt, _ = import_library(tools, dll_dir, "msvcrt", {}, out, log)
    ucrtbase, _ = import_library(tools, dll_dir, "ucrtbase", {}, out, log)
    c_import = {"msvcrt": msvcrt, "ucrtbase": ucrtbase}[c_library]
    if not c_import:
        report.append("windows: no import library for %s.dll" % c_library)
        return done(1)
    for name in WINDOWS_SYSTEM:
        exports = set(coff_exports(probe, tools, os.path.join(dll_dir, name + ".dll")))
        decorated = dict((n, b) for n, b in [*own.items(), *imported.items(), *strict_calls.items()]
                         if n in exports)
        lib, _ = import_library(tools, dll_dir, name, decorated, out, log)
        if not lib:
            report.append("windows: no import library for %s.dll" % name)
            return done(1)
        libraries.append(lib)
        for n in own:
            if n in exports:
                namesakes[n] = name
    clash = sorted(n for n in imported if n in own)
    report.append("windows: the game's names a Windows system library also exports: %d (%s); the runtime's files "
                  "and the start-up import %d host calls, %s of them a game name"
                  % (len(namesakes), ", ".join("%d in %s" % (sum(1 for v in namesakes.values() if v == lib_name),
                                                                   lib_name)
                                                for lib_name in WINDOWS_SYSTEM
                                                if any(v == lib_name for v in namesakes.values())),
                     len(imported), ", ".join(clash) if clash else "none"))
    later = sorted(n for n in imported if n in WINDOWS_LATER_CALLS)
    report.append("windows: calls among them that an older Windows (Vista, 7) lacks: %s" % (", ".join(later) or "none"))
    # no runtime file calls the C library with a file's name as bytes (the
    # start-up does, for the one file of its own setting: it is linked
    # without the host layer in its own test)
    plain = sorted("%s in %s" % (n, obj.name) for obj in runtime
                   for n in set(coff_symbols(str(obj), False)) & {"_" + n for n in WINDOWS_PLAIN_FILE_CALLS})
    report.append("windows: the C library's plain file calls the runtime's files make: %s" % (", ".join(plain) or "none"))
    if plain:
        return done(1)

    def link(objects, image, extra=(), log=log):
        p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + WINDOWS_ENTRY,
                 "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/MAP:" + str(image.with_suffix(".map")),
                 "/OUT:" + str(image)] + list(extra) + [str(o) for o in objects] + [str(c_import)] +
                [str(l) for l in libraries], log)
        return p

    status = 1 if later else 0
    image = out / "namesakes_test.exe"
    p = link([test_obj, online_obj] + runtime + start, image)
    if p.returncode != 0 or not image.exists():
        report.append("windows: the test does not link:")
        report.append((p.stdout + p.stderr).strip()[-3000:])
        return done(1)
    # the map: who defines each namesake, and whether any is imported
    defined_by, imported_in_map = {}, set()
    for line in image.with_suffix(".map").read_text(errors="replace").splitlines():
        parts = line.split()
        if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]):
            defined_by.setdefault(parts[1], parts[-1])
            if parts[1].startswith("__imp__"):
                imported_in_map.add(parts[1])
    wrong = sorted(n for n in namesakes if defined_by.get("_%s@%d" % (n, own[n])) != owner.get("_%s@%d" % (n, own[n])))
    pulled = sorted(n for n in namesakes if "__imp__%s@%d" % (n, own[n]) in imported_in_map)
    report.append("windows link (lld-link; runtime first, then " + c_library + ", %s): %d of %d namesakes defined by the "
                  "port's objects%s; imported: %s"
                  % (", ".join(WINDOWS_SYSTEM), len(namesakes) - len(wrong), len(namesakes),
                     " (not: %s)" % ", ".join(wrong) if wrong else "", ", ".join(pulled) or "none"))
    status = status or (1 if wrong or pulled else 0)

    # the guard: a host object that imports a namesake
    guard_src, guard_obj = out / "guard.c", out / "guard.obj"
    guard_src.write_text("/* a host file that calls Windows's own Sleep (dllimport) */\n"
                         "__declspec(dllimport) void __stdcall Sleep(unsigned long milliseconds);\n"
                         "void port_guard_sleep(void) { Sleep(1); }\n")
    run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-c", str(guard_src), "-o", str(guard_obj)], log)
    g = link([test_obj, online_obj] + runtime + start + [guard_obj], out / "guard.exe", ["/INCLUDE:_port_guard_sleep"])
    text = g.stdout + g.stderr
    guarded = g.returncode != 0 and "duplicate symbol: _Sleep@4" in text
    report.append("guard: a host object importing Sleep %s"
                  % ("stops the link (duplicate symbol: _Sleep@4)" if guarded else
                     "does NOT stop the link (exit %d)" % g.returncode))
    status = status or (0 if guarded else 1)

    # the control: no runtime, so Sleep is Windows's stub
    control_src, control_obj = out / "control.c", out / "control.obj"
    control_src.write_text("/* without the runtime the game's Sleep is the import library's stub: exit 0 when the\n"
                           "   address check sees the stub (FF 25), 1 when it does not */\n"
                           "void __stdcall Sleep(unsigned long milliseconds);\n"
                           "int __cdecl main(void)\n{\n"
                           "\tconst unsigned char *code = (const unsigned char *)&Sleep;\n"
                           "\treturn code[0] == 0xFF && code[1] == 0x25 ? 0 : 1;\n}\n")
    run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-c", str(control_src), "-o", str(control_obj)], log)
    control = out / "control.exe"
    c = link([control_obj] + start, control)
    wine, why_not = probe.wine_ready() if args.wine else (None, "give --wine to run them")
    if not wine:
        report.append("control and test: built, not run (%s)" % why_not)
        return done(status)
    # a root for the programs that name none (the start-up's test and the
    # like write no file, but none may have the player's folder)
    wine_env = test_environment(WINEDEBUG="-all", HALO2_PORT_ROOT="Z:" + str(out / "root_of_none"))
    if c.returncode == 0 and control.exists():
        _, control_code = run_under_wine([wine, str(control)], log, out / "control.out",
                                         env=dict(wine_env, HALO2_PORT_ROOT="Z:" + str(out / "root")), timeout=600)
        report.append("control under Wine: without the runtime the game's Sleep is %s"
                      % ("Windows's import stub, and the address check sees it" if control_code == 0 else
                         "not a stub the check sees (exit %s)" % control_code))
        status = status or (0 if control_code == 0 else 1)
    else:
        report.append("control: does not link")
        status = 1

    # the test under Wine, its drives under a fresh root (a Windows path:
    # Wine's Z: is the host's /)
    root = out / "root"
    root.mkdir()
    mark_test_root(root)
    env = dict(wine_env, HALO2_PORT_ROOT="Z:" + str(root), HALO2_PORT_GAMEPADS="0")

    def refused(program, stem, log, **more):
        """refusal_checks under Wine"""
        return refusal_checks(lambda settings: run_under_wine(
            [wine, str(program)], log, out / (stem + ".refused.out"),
            env=dict(wine_env, HALO2_PORT_GAMEPADS="0", **settings, **more), timeout=120), "Z:")

    output, code = run_under_wine([wine, str(image)], log, out / "namesakes_test.out", env=env, timeout=600)
    calls = {}
    for state, call, what in refused(image, "namesakes_test", log):
        calls.setdefault(call, []).append((state, what))
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    good = sorted(n for n, checks in calls.items() if all(s == "PASS" for s, _ in checks))
    bad = sorted(n for n, checks in calls.items() if any(s == "FAIL" for s, _ in checks))
    checks = sum(len(v) for v in calls.values())
    passed = sum(1 for v in calls.values() for s, _ in v if s == "PASS")
    windows_good, windows_bad = set(good), set(bad)
    windows_checks, windows_passed, windows_programs, windows_runs = checks, passed, 1, 1
    report.append("namesakes test under Wine (exit %s): %d of %d checks pass; %d of %d calls pass all theirs%s"
                  % (code, passed, checks, len(good), len(namesakes),
                     "" if not bad else "; failing: " + ", ".join(bad)))
    for n in bad:
        for s, what in calls[n]:
            if s == "FAIL":
                report.append("  FAIL %s: %s" % (n, what))
    missing = sorted(n for n in namesakes if n not in calls)
    if missing:
        report.append("  not checked: " + ", ".join(missing))
    namesakes_wrong = bool(bad or missing or code != 0 or "\ndone ok" not in "\n" + output)
    status = status or (1 if namesakes_wrong else 0)
    windows_wrong = 1 if namesakes_wrong else 0
    if root.exists():
        shutil.rmtree(root)

    # a test's runs, one after another; the tests themselves run four at a
    # time (most of a run is waiting)
    def family_runs(family, test, stem, exe, obj, game_objs):
        """makes a built test's runs: (their tally, the report's lines, the
        log's)"""
        report, log = [], []
        tally = {"wrong": 0, "good": set(), "bad": set(), "checks": 0, "passed": 0, "runs": 0}
        refusals = refused(exe, stem, log)
        if test == "saves_test.cpp":
            found, output = saves_test.checks([wine, str(exe)], env, out, mark_test_root, "Z:", SAVE_KILLS, EVERY_CUT)
            (out / (stem + ".out")).write_text("".join("%s %s %s\n" % check for check in found) + output)
            found = refusals + found
            bad = ["  FAIL %s: %s" % (call, what) for state, call, what in found if state == "FAIL"]
            report += ["%s under Wine: %d of %d checks pass" % (family, len(found) - len(bad), len(found))] + bad
            tally.update(wrong=1 if bad else 0, checks=len(found), passed=len(found) - len(bad), runs=1,
                         good={call for _, call, _ in found}, bad={call for state, call, _ in found if state == "FAIL"})
            return tally, report, log
        for shows, extra in runs_of(test, WINDOWS_TEST_RUNS, True):
            letters = extra.get("HALO2_PORT_ROOT") == "LETTERS"
            test_root = out / ("root_" + stem + (" " + WINDOWS_LETTERS if letters else ""))
            small = None
            if "SMALL" in extra.values():
                if not small_disk():
                    report.append("%s, %s: not run, the host has no small disk" % (family, shows))
                    continue
                small = small_folder()
            test_root.mkdir()
            make_kept_times(test_root, stem)
            make_drives_folders(test_root, stem)
            test_env = dict(env)
            if extra:
                # a run with gamepad settings of its own
                test_env.pop("HALO2_PORT_GAMEPADS", None)
                test_env.update(run_settings(extra, test_root, small, "Z:"))
                if extra.get("HALO2_PORT_GAMEPAD_SCRIPT") == "SCRIPT":
                    (test_root / "script.txt").write_text(WINDOWS_TEST_SCRIPT)
                    test_env["HALO2_PORT_GAMEPAD_SCRIPT"] = "Z:" + str(test_root / "script.txt")
                if extra.get("HALO2_PORT_GAMEPAD_MAP_FILE") == "LINES":
                    (test_root / "maps.txt").write_bytes(b"\xff\xfe" + "a line with no number\r\n".encode("utf-16-le"))
                    test_env["HALO2_PORT_GAMEPAD_MAP_FILE"] = "Z:" + str(test_root / "maps.txt")
            test_env["HALO2_PORT_ROOT"] = "Z:" + str(test_root)
            if letters:
                test_env["LC_ALL"] = WINDOWS_LETTERS_LOCALE
            mode = extra.get("HALO2_PORT_TEST_MODE")
            settings_run = SettingsRun(extra, test_root, "Z:") if test == SETTINGS_TEST else None
            run_exe = exe
            if test == "log_test.cpp":
                # its log is the one beside the program
                run_exe = test_root / exe.name
                shutil.copyfile(exe, run_exe)
            if mode in WINDOWS_LOW_MODES + WINDOWS_STOPPED_MODES:
                run_exe = out / (stem + "_%s.exe" % mode)
                p = link([obj] + game_objs + [o for o in runtime if o.name not in ("host_windows.obj", "places_windows.obj")] +
                         strict_objects + [strict_places] + start, run_exe,
                         (["/LARGEADDRESSAWARE:NO"] if mode in WINDOWS_LOW_MODES else []) + WINDOWS_STRICT_LINK, log)
                if p.returncode != 0:
                    report.append("%s, %s: does not link:\n%s" % (family, shows, (p.stdout + p.stderr).strip()[-3000:]))
                    tally["wrong"] += 1
                    continue
            run_name = stem + (".%s" % mode if mode else ".letters" if letters else "") + ".out"
            typed_problem = []
            if mode in WINDOWS_TEST_PRESSES:
                wait_line, presses = WINDOWS_TEST_PRESSES[mode]
                output, code, typed = run_under_wine_terminal(
                    [wine, str(exe)] + TEST_WORDS.get(test, []), log, out / (stem + ".%s.out" % mode), wait_line, presses, env=test_env,
                    before_start=no_randomisation if test in FIXED_LAYOUT else None)
                if typed != presses:
                    typed_problem = ["Ctrl+C typed %d times, not %d" % (typed, presses)]
            else:
                output, code = run_under_wine([wine, str(run_exe)] + TEST_WORDS.get(test, []), log, out / run_name, env=test_env, timeout=600,
                                              preexec_fn=no_randomisation if test in FIXED_LAYOUT else None)
            results = {}
            for state, call, what in refusals: # with the first run's
                results.setdefault(call, []).append((state, what))
            refusals = []
            for line in output.splitlines():
                m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
                if m:
                    results.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
            if settings_run:
                for state, call, what in settings_run.checks(output, pathlib.Path(str(out / run_name) + ".err").read_text(errors="replace")):
                    results.setdefault(call, []).append((state, what))
            if test in ERROR_CHECKS:
                err_path = pathlib.Path(str(out / run_name) + ".err")
                time.sleep(PLACES_LATE.get(mode, 0) if test == "places_test.cpp" else 0)
                errors = err_path.read_text(errors="replace") if err_path.exists() else ""
                for state, call, what in ERROR_CHECKS[test](output, errors, mode):
                    results.setdefault(call, []).append((state, what))
            if test in FILE_CHECKS:
                for state, call, what in FILE_CHECKS[test](test_root, output, mode):
                    results.setdefault(call, []).append((state, what))
            good = sorted(n for n, checks in results.items() if all(s == "PASS" for s, _ in checks))
            bad = sorted(n for n, checks in results.items() if any(s == "FAIL" for s, _ in checks))
            checks = sum(len(v) for v in results.values())
            passed = sum(1 for v in results.values() for s, _ in v if s == "PASS")
            notes = [line[5:] for line in output.splitlines() if line.startswith("NOTE ")]
            report.append("%s%s under Wine (exit %s): %d of %d checks pass; %d calls pass all theirs (%s)%s%s"
                          % (family, ", %s" % shows if shows else "", code, passed, checks, len(good), ", ".join(good),
                             "" if not bad else "; failing: " + ", ".join(bad),
                             "" if not notes else "; " + "; ".join(notes)))
            for n in bad:
                for s, what in results[n]:
                    if s == "FAIL":
                        report.append("  FAIL %s: %s" % (n, what))
            # a run whose checks all passed can still fail as a whole: the
            # wrong status, or no "done ok" (it ended before its last line)
            want_status = WINDOWS_TEST_STATUS.get(mode, 0) & 0xff
            whole = (["exit %s, not %d" % (code, want_status)] if code != want_status else []) + \
                (["no line 'done ok'"] if "\ndone ok" not in "\n" + output else []) + typed_problem
            if whole and not bad:
                report.append("  FAIL %s%s: %s" % (family, ", %s" % shows if shows else "", "; ".join(whole)))
            tally["wrong"] += 1 if bad or not checks or whole else 0
            tally["good"].update(good)
            tally["bad"].update(bad)
            tally["checks"] += checks
            tally["passed"] += passed
            tally["runs"] += 1
            if test_root.exists():
                shutil.rmtree(test_root)
            if small:
                shutil.rmtree(small)
        return tally, report, log

    # the other tests as Windows programs, each linked with the runtime and
    # run under Wine with a fresh root of its own
    family_built = []
    for family, test in WINDOWS_MORE_TESTS:
        if not wanted(family, test):
            continue
        stem = pathlib.Path(test).stem
        obj, exe = out / (stem + ".obj"), out / (stem + ".exe")
        p = run(game + ["-c", "port/runtime/" + test, "-o", str(obj)], log)
        if p.returncode != 0:
            report.append("%s: %s does not compile as a game object for the msvc target" % (family, test))
            report.append(p.stderr.strip()[-3000:])
            status = 1
            continue
        # the game files the test links with, as the Linux run builds them
        # (GAME_SOURCES), for the msvc target, with the compiler layer's
        # runtime for Windows
        game_objs, failed = [], False
        for game_src in GAME_SOURCES.get(test, []):
            if isinstance(game_src, tuple):
                game_src, keep = game_src
                unit = out / ("keep_" + pathlib.Path(game_src).stem + ".cpp")
                unit.write_text('/* generated by test.py: %s with its inline functions emitted */\n'
                                '#include "%s"\n'
                                'void *port_keep_%s[] = {\n%s};\n' % (
                                    game_src, (ROOT / game_src).as_posix(), pathlib.Path(game_src).stem,
                                    "".join("\t(void *)&%s,\n" % name for name in keep)))
                compiled = str(unit)
            else:
                compiled = game_src
            game_obj = out / ("game_" + pathlib.Path(game_src).stem + ".obj")
            if game_obj in game_objs:
                continue
            q = run(game + ["-c", compiled, "-o", str(game_obj)], log)
            if q.returncode != 0:
                report.append("%s: %s does not compile for the msvc target" % (family, game_src))
                report.append(q.stderr.strip()[-3000:])
                failed = True
                break
            game_objs.append(game_obj)
        if game_objs and not failed and compat_obj not in start:
            if not compat_obj.exists() and \
                    run(probe.windows_runtime_command(argparse.Namespace(compat=COMPAT), compat_obj), log).returncode:
                report.append("%s: the compiler layer's msvc_runtime.c does not compile for Windows" % family)
                failed = True
            game_objs.append(compat_obj)
        if failed:
            status = 1
            continue
        p = link([obj] + game_objs + runtime + start, exe, WINDOWS_TEST_WRAPS.get(test, []))
        if p.returncode != 0 or not exe.exists():
            report.append("%s: %s does not link:" % (family, test))
            report.append((p.stdout + p.stderr).strip()[-3000:])
            status = 1
            continue
        if test in WINDOWS_TEST_LIBRARIES:
            # the library the test needs beside it
            library, define, exports = WINDOWS_TEST_LIBRARIES[test]
            library_obj = out / (pathlib.Path(library).stem + ".obj")
            p = run(game + [define, "-c", "port/runtime/" + test, "-o", str(library_obj)], log)
            if p.returncode == 0:
                p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
                         "/OUT:" + str(out / library)] +
                        ["/EXPORT:%s=%s" % (name, symbol) for name, symbol in sorted(exports.items())] +
                        [str(library_obj)], log)
            if p.returncode != 0 or not (out / library).exists():
                report.append("%s: the test's library %s does not build:" % (family, library))
                report.append((p.stdout + p.stderr).strip()[-3000:])
                status = 1
                continue
        windows_programs += 1
        family_built.append((family, test, stem, exe, obj, game_objs))
    # the families' runs, the host layer's and the start-up's go on side by
    # side, each part a few at a time (most of a run is waiting): started as
    # each part is built, gathered at the end in the report's order
    family_pool = concurrent.futures.ThreadPoolExecutor(4)
    family_results = [family_pool.submit(family_runs, *one) for one in family_built]
    if args.family:
        # one family: with neither the host layer's test nor the start-up's
        for tally, lines, texts in (one.result() for one in family_results):
            report += lines
            log += texts
            status = status or (1 if tally["wrong"] else 0)
        if not family_built and not status:
            report.append("no Windows form of %s; there are: %s" % (args.family, ", ".join(
                test.replace("_test.cpp", "") for _, test in WINDOWS_MORE_TESTS)))
            status = 2
        return done(status)

    # the host layer's own test: plain host C over the stand-in headers
    # (port/runtime/windows first on the include path), linked with
    # host_windows.c alone; and once more over a Windows as strict as its
    # documents (WINDOWS_STRICT). Both run from a folder whose name has a
    # space and letters outside ASCII, with their drives under it, so every
    # path of theirs has them (the library the test loads from beside the
    # program too)
    host_dir = out / ("host layer " + WINDOWS_LETTERS)
    host_dir.mkdir()
    test_flags = WINDOWS_CC + ["-Iport/runtime/windows"]
    host_programs, wrong = [], None
    for shows, stem, defines in ((None, "host_layer_test", []),
                                 ("over a Windows as strict as its documents", "host_layer_strict", [strict_define])
                                 ) if wanted("host layer", WINDOWS_HOST_TEST) else ():
        exe, obj = host_dir / (stem + ".exe"), out / (stem + ".obj")
        p = run(test_flags + defines + ["-c", "port/runtime/" + WINDOWS_HOST_TEST, "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            wrong = "%s %s:\n%s" % (WINDOWS_HOST_TEST, "does not compile" if p.returncode else "has warnings",
                                   p.stderr.strip()[-3000:])
        else:
            p = link([obj] + (strict_objects if defines else [out / "host_windows.obj"]) + start, exe,
                     WINDOWS_STRICT_LINK if defines else [])
            if p.returncode != 0 or not exe.exists():
                wrong = "%s does not link:\n%s" % (stem, (p.stdout + p.stderr).strip()[-3000:])
        host_programs.append((shows, stem, exe))
    # the test's own library, beside the programs
    library, define, entry, exports = WINDOWS_HOST_TEST_LIBRARY
    library_obj = out / (pathlib.Path(library).stem + ".obj")
    if not wrong:
        p = run(test_flags + [define, "-c", "port/runtime/" + WINDOWS_HOST_TEST, "-o", str(library_obj)], log)
        if p.returncode == 0:
            p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/ENTRY:" + entry, "/NODEFAULTLIB", "/SAFESEH:NO",
                     "/OUT:" + str(host_dir / library)] +
                    ["/EXPORT:%s=%s" % (name, symbol) for name, symbol in sorted(exports.items())] +
                    [str(library_obj)] + [str(l) for l in libraries], log)
        if p.returncode != 0 or not (host_dir / library).exists():
            wrong = "the test's library %s does not build:\n%s" % (library, (p.stdout + p.stderr).strip()[-3000:])
    if wrong:
        report.append("the host layer: " + wrong)
        status = 1
        host_programs = []
    def host_run(shows, stem, exe):
        """one host layer program's run: (wrong or not, checks, checks that
        pass, the report's lines, the log's)"""
        report, log = [], []
        test_root = host_dir / ("root_" + stem)
        test_root.mkdir()
        make_kept_times(test_root, "host_layer_test")
        output, code = run_under_wine([wine, str(exe)], log, out / (stem + ".out"),
                                      env=dict(env, HALO2_PORT_ROOT="Z:" + str(test_root), LC_ALL=WINDOWS_LETTERS_LOCALE),
                                      timeout=600)
        results = {}
        for line in output.splitlines():
            m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
            if m:
                results.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
        state, call, what = host_stdout_check(output)
        results.setdefault(call, []).append((state, what))
        for state, call, what in refused(exe, stem, log, LC_ALL=WINDOWS_LETTERS_LOCALE):
            results.setdefault(call, []).append((state, what))
        good = sorted(n for n, checks in results.items() if all(s == "PASS" for s, _ in checks))
        bad = sorted(n for n, checks in results.items() if any(s == "FAIL" for s, _ in checks))
        checks = sum(len(v) for v in results.values())
        passed = sum(1 for v in results.values() for s, _ in v if s == "PASS")
        report.append("the host layer's C and POSIX calls%s under Wine (exit %s): %d of %d checks pass; %d calls pass "
                      "all theirs (%s)%s" % (", " + shows if shows else "", code, passed, checks, len(good),
                                             ", ".join(good), "" if not bad else "; failing: " + ", ".join(bad)))
        for n in bad:
            for s, what in results[n]:
                if s == "FAIL":
                    report.append("  FAIL %s: %s" % (n, what))
        if test_root.exists():
            shutil.rmtree(test_root)
        return bool(bad or not checks or code != 0 or "\ndone ok" not in "\n" + output), checks, passed, report, log

    def message_run(exe):
        """the system's own message window, on a desktop of its own that has
        no display (Wine's explorer opens it, and a batch file writes the
        output): as host_run"""
        log, out_path = [], out / "host_layer_message.out"
        batch = out / "host_layer_message.bat"
        # (the program's folder has letters a batch file cannot hold)
        batch.write_bytes(('@echo off\r\n"%%PORT_TEST_PROGRAM%%" > "Z:%s" 2>&1 < nul\r\n'
                           % str(out_path).replace("/", "\\")).encode())
        code = run_under_wine([wine, "explorer", "/desktop=port-runtime-%d,800x600,null" % os.getpid(), "cmd", "/c",
                               "Z:" + str(batch).replace("/", "\\")], log, out / "host_layer_message.wine",
                              env=dict(env, HALO2_PORT_TEST_MODE="message", LC_ALL=WINDOWS_LETTERS_LOCALE,
                                       PORT_TEST_PROGRAM="Z:" + str(exe).replace("/", "\\")), timeout=120)[1]
        output = out_path.read_text(errors="replace").replace("\r", "") if out_path.exists() else ""
        checks = re.findall(r"^(PASS|FAIL) (\S+) (.*)$", output, re.M)
        passed = sum(state == "PASS" for state, _, _ in checks)
        wrong = passed != len(checks) or not checks or not output.endswith("done ok\n")
        report = ["the system's own message window under Wine, on a desktop with no display (exit %s): %d of %d checks pass"
                  % (code, passed, len(checks))]
        report += ["  FAIL %s: %s" % (call, what) for state, call, what in checks if state == "FAIL"]
        return wrong, len(checks), passed, report, log + [output]

    host_pool = concurrent.futures.ThreadPoolExecutor(3)
    host_results = [host_pool.submit(host_run, *one) for one in host_programs]
    host_results += [host_pool.submit(message_run, exe) for _, stem, exe in host_programs if stem == "host_layer_test"]

    # the start-up's own test: plain C, linked with start.c and each C
    # library DLL's part (and once more with main under the plain symbol
    # "main", as port/link/start.cpp names its own), run once per mode
    # (WINDOWS_START_RUNS) with two arguments and a variable of its own
    # (each program's runs two at a time, the four programs side by side:
    # most of a run is waiting)
    def start_program(variant, test_obj_s, library, import_lib):
        """links one start-up program and makes its runs: (built, runs made,
        runs as they must be, the report's lines, the log's)"""
        report, log = [], []
        exe = out / ("start_test%s_%s.exe" % (variant, library))
        if not import_lib:
            report.append("the start-up: no import library for %s.dll" % library)
            return 0, 0, 0, report, log
        p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + WINDOWS_ENTRY,
                 "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/MAP:" + str(exe.with_suffix(".map")),
                 "/OUT:" + str(exe), str(test_obj_s), str(start_objects["start"]), str(start_objects[library]),
                 str(import_lib)] + [str(l) for l in libraries], log)
        if p.returncode != 0 or not exe.exists():
            report.append("the start-up: %s does not link:" % exe.name)
            report.append((p.stdout + p.stderr).strip()[-3000:])
            return 0, 0, 0, report, log
        def start_run(mode, extra, want_code, want_lines, unwanted, want_err):
            """one run: what was wrong with it, and the log's texts"""
            log = []
            run_env = dict(env, HALO2_PORT_TEST_VALUE="start", HALO2_PORT_TEST_LIBRARY=library)
            run_env.pop("HALO2_PORT_TEST_MODE", None)
            run_env.pop("HALO2_PORT_WINDOWS_SECONDS", None)
            run_env.pop("HALO2_PORT_WINDOWS_STACK_WORDS", None)
            run_env.pop("HALO2_PORT_WINDOWS_PLACES_FILE", None)
            run_env.pop("HALO2_PORT_WINDOWS_NEW_THREADS", None)
            run_env.update(extra)
            if run_env.get("HALO2_PORT_WINDOWS_PLACES_FILE") == "REQUEST":
                # the request file, beside the program (a Windows path)
                request_file = out / ("%s.request" % exe.stem)
                if request_file.exists():
                    request_file.unlink()
                run_env["HALO2_PORT_WINDOWS_PLACES_FILE"] = "Z:" + str(request_file)
            if mode:
                run_env["HALO2_PORT_TEST_MODE"] = mode
            out_path = out / ("%s.%s.out" % (exe.stem, mode or "checks"))
            problems = []
            if mode in WINDOWS_START_PRESSES:
                wait_line, presses = WINDOWS_START_PRESSES[mode]
                output, code, typed = run_under_wine_terminal([wine, str(exe)] + WINDOWS_START_ARGUMENTS, log,
                                                              out_path, wait_line, presses, env=run_env)
                if typed != presses:
                    problems.append("Ctrl+C typed %d times, not %d" % (typed, presses))
            else:
                output, code = run_under_wine([wine, str(exe)] + WINDOWS_START_ARGUMENTS, log, out_path,
                                              env=run_env, timeout=600)
            errors = pathlib.Path(str(out_path) + ".err").read_text(errors="replace").replace("\r", "")
            lines = output.splitlines()
            # the host sees the lowest byte of a Windows status
            if code != (want_code & 0xff):
                problems.append("exit %s, not %d" % (code, want_code & 0xff))
            problems += ["failed: " + line[5:] for line in lines if line.startswith("FAIL ")]
            at = 0
            for want in want_lines:
                if want in lines[at:]:
                    at = lines.index(want, at) + 1
                else:
                    problems.append("no line '%s'%s" % (want, " in its place" if want in lines else ""))
            problems += ["the line '%s'" % line for line in unwanted if line in lines]
            if not mode:
                problems += ["no line '%s'" % line for line in WINDOWS_START_LIBRARY_LINES[library]
                             if line not in lines]
            for want in ([want_err] if isinstance(want_err, str) else want_err or []):
                if isinstance(want, str) and want not in errors:
                    problems.append("no '%s' on the standard error" % want)
                elif not isinstance(want, str) and not any(want.match(line) for line in errors.splitlines()):
                    problems.append("no line like '%s' on the standard error" % want.pattern)
            if mode == "host-interrupt" and errors.count("(port_host_interrupt)") != 1:
                problems.append("the interrupt's line %d times on the standard error, not once"
                                % errors.count("(port_host_interrupt)"))
            if mode == "timed-return" and "still running" in errors:
                problems.append("the time limit spoke after main had returned")
            if mode == "overflow" and errors.count("port windows: crash: ") != 1:
                problems.append("%d crash lines on the standard error, not one (the filter's fallback spoke)"
                                % errors.count("port windows: crash: "))
            if mode in ("timed-threads", "timed-words", "timed-crash"):
                problems += thread_places_problems(errors.splitlines())
            if mode in WINDOWS_CRASH_PLACES:
                problems += thread_places_problems(errors.splitlines(), WINDOWS_CRASH_PLACES[mode])
            if mode == "request":
                problems += request_places_problems(errors.splitlines(), 2)
            if mode == "new-threads":
                problems += new_thread_problems(lines, errors.splitlines())
            elif "port windows: new thread" in errors or "port windows: ended thread" in errors:
                problems.append("a thread's start or end on the standard error with the setting unset")
            if mode in WINDOWS_CRASH_WORDS:
                problems += crash_words_problems(errors, mode, library)
            if WINDOWS_LAST_CALL in errors:
                problems.append("the end waits for a library's last call")
            for text in WINDOWS_CRASH_NO_PLACES.get(mode, []):
                if text in errors:
                    problems.append("'%s' on the standard error" % text)
            if mode in WINDOWS_CRASH_NO_PLACES and errors.count("port windows: crash: ") != 1:
                problems.append("%d crash lines on the standard error, not one"
                                % errors.count("port windows: crash: "))
            return problems, log

        runs, good = 0, 0
        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            for one, (problems, texts) in zip(WINDOWS_START_RUNS, pool.map(lambda one: start_run(*one), WINDOWS_START_RUNS)):
                log += texts
                runs += 1
                if problems:
                    report.append("  FAIL the start-up, %s, %s: %s" % (exe.stem, one[0] or "checks", "; ".join(problems)))
                else:
                    good += 1
        # the "trace" run: the checks run once more under Wine's trace
        # of calls into its DLLs, and the start-up's calls before the
        # program's own first one are WINDOWS_START_TRACE's
        run_env = dict(env, HALO2_PORT_TEST_VALUE="start", HALO2_PORT_TEST_LIBRARY=library,
                       WINEDEBUG="-all,+relay")
        for name in ("HALO2_PORT_TEST_MODE", "HALO2_PORT_WINDOWS_SECONDS", "HALO2_PORT_WINDOWS_STACK_WORDS",
                     "HALO2_PORT_WINDOWS_PLACES_FILE", "HALO2_PORT_WINDOWS_NEW_THREADS"):
            run_env.pop(name, None)
        out_path = out / ("%s.trace.out" % exe.stem)
        output, code = run_under_wine([wine, str(exe)] + WINDOWS_START_ARGUMENTS, [], out_path,
                                      env=run_env, timeout=600)
        log.append("$ WINEDEBUG=-all,+relay %s %s %s (the trace in %s.err)\n%s"
                   % (wine, exe, " ".join(WINDOWS_START_ARGUMENTS), out_path.name, output))
        trace = pathlib.Path(str(out_path) + ".err").read_text(errors="replace").replace("\r", "")
        calls = traced_calls(trace, exe)
        if not calls:
            report.append("  NOTE the start-up, %s, trace: Wine's trace of calls (WINEDEBUG=+relay) gave no "
                          "call of the image's here; the start-up's calls are not checked" % exe.stem)
        else:
            problems = [] if code == 7 else ["exit %s, not 7" % code]
            problems += ["failed: " + line[5:] for line in output.splitlines() if line.startswith("FAIL ")]
            problems += start_trace_problems(calls, library)
            runs += 1
            if problems:
                report.append("  FAIL the start-up, %s, trace: %s" % (exe.stem, "; ".join(problems)))
            else:
                good += 1
            # the trace is large; the calls are what the run is for
            (out / ("%s.trace.calls" % exe.stem)).write_text(
                "".join("%s(%s) = %s from %s\n" % tuple(c) for c in calls))
            pathlib.Path(str(out_path) + ".err").write_text(
                "(Wine's trace of calls: %d lines; the image's calls are in %s.trace.calls)\n"
                % (trace.count("\n"), exe.stem))
        # the program started by itself (WINDOWS_ALONE_RUNS)
        def alone_run(at, what, name, start_file, setting, alone, said):
            log, folder = [], out / ("%s.alone-%d" % (exe.stem, at))
            folder.mkdir()
            shutil.copyfile(exe, folder / name)
            if start_file:
                (folder / "play.cmd").write_text("@rem a stand-in\r\n")
            run_env = {key: value for key, value in env.items() if not key.startswith("HALO2_PORT_")}
            run_env["HALO2_PORT_TEST_MODE"] = WINDOWS_ALONE_MODE
            if setting:
                run_env[setting] = "Z:" + str(folder)
            command, out_path = [wine, str(folder / name)], folder / "run.out"
            typed = 0
            if alone:
                output, code, typed = run_under_wine_terminal(command, log, out_path, WINDOWS_ALONE_WAIT, 1, env=run_env,
                                                              key=b"\r")
            else:
                output, code = run_under_wine(command, log, out_path, env=run_env, timeout=600)
            errors = pathlib.Path(str(out_path) + ".err").read_text(errors="replace").replace("\r", "")
            want = WINDOWS_ALONE_NOT if said else WINDOWS_ALONE_STARTED
            problems = [] if code == want else ["exit %s, not %d" % (code, want)]
            for words in (WINDOWS_ALONE_BESIDE, WINDOWS_ALONE_ZIP, WINDOWS_ALONE_WAIT):
                if (words in errors) != (words == said or (words == WINDOWS_ALONE_WAIT and bool(said) and alone)):
                    problems.append("'%s' %s the standard error" % (words, "on" if words in errors else "not on"))
            if (typed != 0) != (bool(said) and alone):
                problems.append("Enter typed %d times" % typed)
            if bool(output.strip()) == bool(said):
                problems.append("main %s" % ("ran" if said else "did not run"))
            return what, problems, log

        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            for what, problems, texts in pool.map(lambda one: alone_run(one[0], *one[1]), enumerate(WINDOWS_ALONE_RUNS)):
                log += texts
                runs += 1
                if problems:
                    report.append("  FAIL the start-up, %s, started by itself, %s: %s" % (exe.stem, what, "; ".join(problems)))
                else:
                    good += 1
        # the program behind the start file (WINDOWS_PLAY_RUNS)
        if not variant:
            problems, said = start_file_problems(exe, library, wine, env)
            log.append(said)
            for run_name, wrong in problems:
                runs += 1
                if wrong:
                    report.append("  FAIL the start-up, %s, behind play.cmd, %s: %s" % (exe.stem, run_name, "; ".join(wrong)))
                else:
                    good += 1
            # and by the helper that ends it when its time is over
            problems, said = runner_problems(exe, library, env)
            log.append(said)
            for run_name, wrong in problems:
                runs += 1
                if wrong:
                    report.append("  FAIL run_program.py, %s, %s: %s" % (exe.stem, run_name, "; ".join(wrong)))
                else:
                    good += 1
        # the "shell" run: the status as the system's command shell
        # reads it, through a batch file beside the program
        batch = out / ("%s.status.bat" % exe.stem)
        batch.write_bytes(("@echo off\r\ncd /d \"%%~dp0\"\r\n%s %s\r\necho status %%errorlevel%%\r\n"
                           % (exe.name, " ".join('"%s"' % a if " " in a else a for a in WINDOWS_START_ARGUMENTS))
                           ).encode())
        run_env = dict(env, HALO2_PORT_TEST_VALUE="start", HALO2_PORT_TEST_LIBRARY=library,
                       HALO2_PORT_TEST_MODE=WINDOWS_START_SHELL_MODE)
        run_env.pop("HALO2_PORT_WINDOWS_SECONDS", None)
        out_path = out / ("%s.shell.out" % exe.stem)
        output, code = run_under_wine([wine, "cmd", "/c", "Z:" + str(batch).replace("/", "\\")], log, out_path,
                                      env=run_env, timeout=600)
        errors = pathlib.Path(str(out_path) + ".err").read_text(errors="replace").replace("\r", "")
        problems = [] if WINDOWS_START_SHELL_LINE in output.splitlines() else \
            ["no line '%s' from the shell (%s)" % (WINDOWS_START_SHELL_LINE,
                                                 ", ".join(l for l in output.splitlines() if l.startswith("status"))
                                                 or "no status line")]
        if "port windows: Ctrl+Break; the program ends through exit" not in errors:
            problems.append("no handler's line on the standard error")
        runs += 1
        if problems:
            report.append("  FAIL the start-up, %s, shell: %s" % (exe.stem, "; ".join(problems)))
        else:
            good += 1
        return 1, runs, good, report, log

    # the library of its "library-" runs, beside the programs
    p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/ENTRY:" + library_entry, "/NODEFAULTLIB", "/SAFESEH:NO",
             "/OUT:" + str(out / library_name), str(start_library_obj)] + [str(l) for l in libraries], log)
    if p.returncode != 0 or not (out / library_name).exists():
        report.append("the start-up: its test's library does not build:\n%s" % (p.stdout + p.stderr).strip()[-3000:])
        status = 1
    start_built, start_runs, start_good, start_programs = 0, 0, 0, []
    with_start = wanted("start-up", WINDOWS_START_TEST)
    for variant, defines in (("", []), ("_plain", ["-DPORT_TEST_PLAIN_MAIN"])) if with_start else ():
        test_obj_s = out / ("start_test%s.obj" % variant)
        p = run(WINDOWS_CC + defines + ["-c", "port/runtime/" + WINDOWS_START_TEST, "-o", str(test_obj_s)], log)
        if p.returncode != 0 or p.stderr.strip():
            report.append("the start-up: %s%s %s" % (WINDOWS_START_TEST, " " + " ".join(defines) if defines else "",
                                                     "does not compile" if p.returncode else "has warnings"))
            report.append(p.stderr.strip()[-3000:])
            status = 1
            continue
        start_programs += [(variant, test_obj_s, "msvcrt", msvcrt), (variant, test_obj_s, "ucrtbase", ucrtbase)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        start_results = pool.map(lambda one: start_program(*one), start_programs)
        for tally, lines, texts in (one.result() for one in family_results):
            report += lines
            log += texts
            status = status or (1 if tally["wrong"] else 0)
            windows_wrong += tally["wrong"]
            windows_good.update(tally["good"])
            windows_bad.update(tally["bad"])
            windows_checks += tally["checks"]
            windows_passed += tally["passed"]
            windows_runs += tally["runs"]
        for host_wrong, checks, passed, lines, texts in (one.result() for one in host_results):
            report += lines
            log += texts
            status = status or (1 if host_wrong else 0)
            windows_wrong += 1 if host_wrong else 0
            windows_checks += checks
            windows_passed += passed
            windows_runs += 1
        windows_programs += len(host_programs) # (one of them runs twice: message_run)
        for built, runs, good, lines, texts in start_results:
            start_built += built
            start_runs += runs
            start_good += good
            report += lines
            log += texts
            status = 1 if not built or good != runs else status
    windows_programs += start_built
    windows_runs += start_runs
    windows_wrong += start_runs - start_good
    if with_start:
        report.append("the start-up (%s, with msvcrt.dll and ucrtbase.dll, main as _main and as \"main\") under Wine: "
                      "%d programs, %d of %d runs as they must be (%s)"
                      % (WINDOWS_START, start_built, start_good, start_runs,
                         ", ".join([mode or "checks" for mode, _, _, _, _, _ in WINDOWS_START_RUNS] +
                                   ["trace", "shell"] + ["started by itself, " + run[0] for run in WINDOWS_ALONE_RUNS] +
                                   ["behind play.cmd, " + run[0] for run in WINDOWS_PLAY_RUNS if run] +
                                   ["by run_program.py, " + run[0] for run in WINDOWS_RUNNER_RUNS])))
    if with_start and start_built < 4:
        status = 1

    # the runtime's own calls (its Windows objects' _Name@N) that passed
    # every check of every Windows program; a name starts with a letter,
    # so a float constant's symbol (__real@45610000, all digits) is none
    exported = sorted(set(m.group(1) for o in runtime for s in coff_symbols(str(o), True)
                          for m in [re.match(r"^_([A-Za-z]\w*)@\d+$", s)] if m))
    passing = [n for n in exported if n in windows_good and n not in windows_bad]
    # a run can fail with every check it made passing (a check it never
    # reached, a wrong status), so the wrong runs are counted apart
    report.append("on Windows (%s.dll): %d test programs under Wine (%d runs%s), %d of %d checks pass; the runtime's "
                  "Windows objects export %d calls, %d pass every check there%s"
                  % (c_library, windows_programs, windows_runs,
                     ", %d of them wrong" % windows_wrong if windows_wrong else "",
                     windows_passed, windows_checks, len(exported), len(passing),
                     "" if len(passing) == len(exported) else
                     "; not passing or not run: " + ", ".join(n for n in exported if n not in passing)))
    return done(status)


def main():
    sys.path.insert(0, str(ROOT / "port"))
    import test_settings
    # (a double click on the Windows program names no root)
    test_settings.own(ROOT / "build" / "port" / "runtime-root", rootless=("image-test.exe", "Halo2-Port.exe", "check-test.exe"))
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--family", help="run only this family's test (its name or file)")
    ap.add_argument("--compat", default="port/compat",
                    help="the compiler layer's folder, relative to the root (default port/compat)")
    ap.add_argument("--windows", action="store_true",
                    help="build the runtime's own versions of the calls a Windows system library also exports, "
                         "and their test (namesakes_test.cpp), as a Windows program; check the link")
    ap.add_argument("--wine", action="store_true", help="with --windows: run the program under Wine")
    ap.add_argument("--windows-dlls", help="with --windows: the folder of 32-bit Windows DLLs whose export lists "
                                           "make the import libraries (default: Wine's)")
    ap.add_argument("--windows-library", choices=("msvcrt", "ucrtbase"), default="msvcrt",
                    help="with --windows: the Windows C library DLL the programs are linked against (default "
                         "msvcrt; the start-up's own test runs with both either way)")
    ap.add_argument("--kills", type=int, help="how many times the test of a save cut off ends the program at any moment "
                                              "(default %d)" % saves_test.KILLS)
    ap.add_argument("--every-cut", action="store_true", help="with --windows: start on every disk a power cut can leave of a "
                                                             "save, and not on one in four")
    args = ap.parse_args()
    global COMPAT, SAVE_KILLS, EVERY_CUT
    COMPAT, SAVE_KILLS, EVERY_CUT = args.compat.rstrip("/"), args.kills, args.every_cut
    OUT.mkdir(parents=True, exist_ok=True)
    stand_ins = StandIns("Z:" if args.windows else "")
    try:
        status = run_windows(args) if args.windows else run_linux(args, ap)
    finally:
        untouched, line = stand_ins.end()
        print(line)
    return status if untouched else status or 1


def run_linux(args, ap):
    """every family's test on Linux; returns the exit status"""
    log = []
    ok, objs = build_runtime(log)
    if not ok:
        (OUT / "test.log").write_text("\n".join(log))
        print("runtime: build failed (build/port/runtime/test.log)")
        return 1
    exports, unused, mismatched = screen_exports(objs, log)
    report = []
    report.append("runtime exports: %d calls" % len(exports))
    report.append("  not used by the game's source: %s" % (", ".join(unused) or "none"))
    report.append("  symbol not what a game object references: %s" % (", ".join(mismatched) or "none"))
    passing = set()
    failing = set()
    status = 0 if not unused and not mismatched else 1
    # the families, built and run eight at a time (a test mostly waits; each
    # has its own objects and its own root), reported in their order
    chosen = [(name, test) for name, test in FAMILIES
              if not args.family or args.family in (name, test, test.replace("_test.cpp", ""))]
    if not chosen:
        ap.error("no family %s; there are: %s" % (args.family, ", ".join(test.replace("_test.cpp", "") for _, test in FAMILIES if test)))
    logs = [[] for _ in chosen]
    if any(test in GAME_SOURCES or test.endswith(".cpp") for _, test in chosen):
        game_cxx()  # made once, before the threads ask for it
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        results = list(pool.map(lambda one: run_family(one[0][0], one[0][1], objs, one[1]), zip(chosen, logs)))
    for (name, test), result, family_log in zip(chosen, results, logs):
        log += family_log
        if result is None:
            report.append("%s: no test yet" % name)
            continue
        if "skipped" in result:
            report.append("%s: skipped, %s" % (name, result["skipped"]))
            continue
        good = sorted(c for c, checks in result["calls"].items() if all(s == "PASS" for s, _ in checks))
        bad = sorted(c for c, checks in result["calls"].items() if any(s == "FAIL" for s, _ in checks))
        passing.update(good)
        failing.update(bad)
        state = "built" if result["built"] else "did not build"
        if result["built"] and (result["status"] != 0 and not bad or not result["done"]):
            state = "stopped early (exit %s)" % result["status"]
            status = 1
        if bad or not result["built"]:
            status = 1
        report.append("%s (%s): %d calls pass: %s%s" % (name, state, len(good), ", ".join(good),
                                                       "".join("; " + note for note in result.get("notes", []))))
        for c in bad:
            for s, what in result["calls"][c]:
                if s == "FAIL":
                    report.append("  FAIL %s: %s" % (c, what))
    passing -= failing
    untested = sorted(n for n in exports if n not in passing and n not in failing)
    ranked_done = [n for n in RANKED if n in passing and n in exports]
    report.append("ranked list: %d of %d implemented and passing; left: %s" % (
        len(ranked_done), len(RANKED), ", ".join(n for n in RANKED if n not in ranked_done) or "none"))
    report.append("all calls: %d exported, %d passing their tests, untested: %s" % (
        len(exports), len([n for n in exports if n in passing]), ", ".join(untested) or "none"))
    host_defined = set()
    for obj in objs:
        host_defined.update(symbols(obj, True))
    host_missing = [n for n in HOST_CALLS if n not in host_defined]
    host_passing = [n for n in HOST_CALLS if n in passing and n not in host_missing]
    if host_missing:
        status = 1
    if not args.family:
        report.append("C calls for the port's host code: %d defined, %d passing their tests (%s); not defined: %s" % (
            len(HOST_CALLS) - len(host_missing), len(host_passing), ", ".join(host_passing) or "none",
            ", ".join(host_missing) or "none"))
        # the settings and the READMEs that explain them (here and not above:
        # link.py and probe.py load this file as a module, from other folders)
        import settings_test
        settings_faults, settings_line = settings_test.check()
        report += ["  FAIL " + fault for fault in settings_faults] + [settings_line]
        status = 1 if settings_faults else status
        survey_faults = probe_survey_check()
        report += ["  FAIL " + fault for fault in survey_faults]
        report.append("the probe's list of functions with a stub alone: %s" % ("wrong" if survey_faults else "right"))
        status = 1 if survey_faults else status
    (OUT / "summary.txt").write_text("\n".join(report) + "\n")
    (OUT / "test.log").write_text("\n".join(log))
    print("\n".join(report))
    return status


if __name__ == "__main__":
    sys.exit(main())
