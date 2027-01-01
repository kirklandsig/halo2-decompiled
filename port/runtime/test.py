#!/usr/bin/env python3
"""port/runtime/test.py: builds the port's runtime and tries it: a test program for each family of calls, most made as
game objects are and linked with the runtime, each started in a folder of its own.

    python3 port/runtime/test.py                                # every family, as Linux programs
    python3 port/runtime/test.py --family files                 # one family, by its name or its file
    python3 port/runtime/test.py --windows --wine               # as Windows programs under Wine (windows_tests.py)

On Linux it also checks the runtime's names. Each exported game call's name has to be in the game's source,
its symbol the one a game object asks for. The output is in build/port/runtime/: objects, programs, logs and summary.txt.

No test touches the player's own folders. Each starts with none of the port's settings but those it is given
(test_tools.test_environment). Tests that call test_own_root() in test_root.h refuse a root without this script's mark.
The runner starts them twice more to check that. The Windows control, startup, settings change and host layer
message tests can run without a marked root.
Linux tests run from the checkout's root with a data folder per family. The stand-ins for the player's folders
must stay as they were (test_tools.StandIns).

Start at main. It sends Windows tests to windows_tests.run_all and Linux tests to run_linux.
On Linux, run_family builds and runs one family's test. A full Linux run also calls check_port to check the
settings and their documentation, the probe's list of stubs, and the log messages other programs look for.

The tests share helpers in test_tools.py. output_checks.py describes what each test must print and leave behind.
player_checks.py and saves_test.py run their own tests. settings_test.py supplies the settings file tests."""

import argparse
import concurrent.futures
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import disc_checks  # noqa: E402
import map_pack_checks  # noqa: E402
import map_pack_form_checks  # noqa: E402
import output_checks  # noqa: E402
import player_checks  # noqa: E402
import saves_test  # noqa: E402
import test_tools as tools  # noqa: E402
import windows_start_tests  # noqa: E402
import windows_tests  # noqa: E402

# ---------------------------------------------------------------------------
# How the runtime is built. Other folders' tools read RUNTIME_CC, WINDOWS_CC and WINDOWS_HOST_LAYER out of this file's text,
# so each of these three stays a plain list here.

# The Linux program's. The game keeps its stack aligned to 4 bytes, so each function realigns it (-mstackrealign); files can
# pass 2 GB and a 32-bit time ends in 2038 (the two sizes of 64 bits); arithmetic is in the SSE unit, as in the game's files.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g",
              "-mstackrealign", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-msse2", "-mfpmath=sse",
              "-Wall", "-Wextra", "-Wno-unused-parameter", "-Iport/platform"]
# The Windows program's: the host layer, which gives it and the port's other host code C's and POSIX's calls, and the
# runtime's files for Windows and for both systems.
WINDOWS_HOST_LAYER = ["host_windows.c", "host_windows_files.c", "host_windows_folders.c", "host_windows_names.c",
                      "host_windows_threads.c"]
WINDOWS_RUNTIME = ["clock_threads.c", "game_waits.c", "errors.c", "handles.c", "files.c", "file_search.c", "lost_files.c",
                   "map_copies.c", "disc_files.c", "disc_image.c", "paths.c", "drives.c", "times.c", "memory.c", "code_memory.c",
                   "console.c", "map_packs.c", "map_pack_records.c", "map_pack_maps.c",
                   "map_pack_entries.c", "saves.c", "save_full_disk.c", "save_lost_disk.c",
                   "save_folders.c", "save_contents.c", "save_known.c", "save_renames.c", "save_names.c",
                   "save_search.c", "save_signatures.c", "input.c", "gamepad_script.c",
                   "gamepad_windows.c", "gamepad_windows_maps.c", "gamepad_reports.c", "gamepad_reports_send.c",
                   "gamepad_reports_halves.c", "gamepad_reports_twice.c", "gamepad_playstation.c", "gamepad_nintendo.c",
                   "places_windows.c",
                   "player.c", "log_limit.c", "sse_fixup.c", "settings.c", "launch_windows.c"] + WINDOWS_HOST_LAYER
WINDOWS_CC = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1", "-msse2", "-mfpmath=sse",
              "-Wall", "-Wextra", "-Wno-unused-parameter", "-Iport/platform"]
# A library that a Windows test needs beside it: the test's own source, built again with a define, whose calls it exports
# under other names. {the export's name: the object's, as the linker's /EXPORT takes it: a system call's whole symbol, a
# plain C name without its first "_"}
WINDOWS_TEST_LIBRARIES = {
    "gamepad_windows_test.cpp": ("port_fake_gamepads.dll", "-DPORT_FAKE_GAMEPAD_LIBRARY",
                                 {"XInputGetState": "_port_fake_get_state@8",
                                  "XInputSetState": "_port_fake_set_motors@8",
                                  "port_fake_gamepads": "port_fake_gamepads,DATA",
                                  "port_fake_motor_hook": "port_fake_motor_hook,DATA",
                                  "port_fake_slow_hook": "port_fake_slow_hook,DATA",
                                  "GetRawInputDeviceList": "_port_fake_device_list@12",
                                  "GetRawInputDeviceInfoA": "_port_fake_device_info@16",
                                  "joyGetDevCapsA": "_port_fake_joy_caps@12",
                                  "joyGetPosEx": "_port_fake_joy_state@8",
                                  "joyConfigChanged": "_port_fake_joy_anew@4",
                                  "port_fake_joypads": "port_fake_joypads,DATA",
                                  "port_fake_anew": "port_fake_anew,DATA",
                                  "port_fake_listed": "port_fake_listed,DATA",
                                  "port_fake_keyboards": "port_fake_keyboards,DATA",
                                  "port_fake_open_hook": "port_fake_open_hook,DATA",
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
                                  "HidD_GetSerialNumberString": "_port_fake_number@12",
                                  "HidD_GetFeature": "_port_fake_number@12",
                                  "HidP_GetCaps": "_port_fake_sizes@8",
                                  "HidP_GetUsageValue": "_port_fake_value@32",
                                  "HidP_GetUsages": "_port_fake_buttons@32"}),
}

# What other folders' tools take from this file as a module.
ROOT, run, symbols, coff_symbols = tools.ROOT, tools.run, tools.symbols, tools.symbols
nm_tool, load_probe, game_command = tools.nm_tool, tools.load_probe, tools.game_command
no_randomization, stack_limit = tools.no_randomization, tools.stack_limit
call_sizes = windows_tests.call_sizes
import_library = windows_tests.import_library
WINDOWS_START, WINDOWS_START_LIBRARY = windows_tests.WINDOWS_START, windows_tests.WINDOWS_START_LIBRARY
WINDOWS_ENTRY, WINDOWS_SYSTEM = windows_tests.WINDOWS_ENTRY, windows_tests.WINDOWS_SYSTEM
WINDOWS_THREAD_LINE = windows_start_tests.THREAD_LINE

# ---------------------------------------------------------------------------
# The Linux programs

FAMILIES = [
    ("clock and threads", "clock_threads_test.cpp"),
    ("the processor's time stamp counter", "time_stamp_test.cpp"),
    ("files", "files_test.cpp"),
    ("drive d: as the image of a disc", "disc_files_test.cpp"),
    ("the copies of the maps", "map_copies_test.cpp"),
    ("a disk that goes away and comes back", "lost_files_test.cpp"),
    ("the drives' folders", "drives_test.cpp"),
    ("saves at the program's end", "finish_test.cpp"),
    ("a save cut off", "saves_test.cpp"),
    ("the host layer's edges", "host_edges_test.cpp"),
    ("times", "times_test.cpp"),
    ("memory", "memory_test.cpp"),
    ("the fixed places", "places_test.cpp"),
    ("console", "console_test.cpp"),
    ("map packs", "map_packs_test.cpp"),
    ("map packs with a list of another form", "map_pack_forms_test.cpp"),
    ("input", "input_test.cpp"),
    ("who is player one", "gamepad_first_test.cpp"),
    ("gamepads (Linux event devices)", "gamepad_test.cpp"),
    ("gamepad maps (Linux event devices)", "gamepad_map_test.cpp"),
    ("the ports that gamepads get (Linux event devices)", "gamepad_ports_test.cpp"),
    ("a gamepad that is there twice (Linux event devices)", "gamepad_twice_test.cpp"),
    ("the gamepads' whole range (Linux event devices)", "gamepad_range_test.cpp"),
    ("kinds of gamepad with numbers of their own (Linux event devices)", "gamepad_kinds_test.cpp"),
    ("a gamepad in two halves (Linux event devices)", "gamepad_halves_test.cpp"),
    ("the scripted gamepad", "gamepad_script_test.cpp"),
    ("the game's file layer", "game_files_test.cpp"),
    ("the game's input layer", "game_input_test.cpp"),
    ("the game's task queue and file tasks", "game_async_test.cpp"),
    ("the names Windows's system libraries also export", "namesakes_test.cpp"),
    ("the fix-up of SSE instructions at unaligned addresses", "sse_fixup_test.cpp"),
    ("the fix-up where Linux refuses its calls", "linux/sse_refused_test.c"),
    ("the program's own interrupt, and an end that never finishes", "linux/program_end_test.c"),
    ("who called the place of a crash", "crash_frames_test.cpp"),
    ("a start with no terminal", "player_test.cpp"),
    ("the log's length", "log_test.cpp"),
    ("the player's settings file", "settings_file_test.cpp"),
    ("the host layer's C and POSIX calls, on Linux's own library", "windows/host_layer_test.c"),
]

LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]

# For tests with a stand-in device, this object gives the C library's name for ioctl.
# HOST_IOCTL names it for the test and --wrap redirects references to that name at link time.
IOCTL_CALLER = "gamepad_evdev_maps.o"
IOCTL_NAMES = ("ioctl", "__ioctl_time64")
IOCTL_TESTS = ("gamepad_test.cpp", "game_input_test.cpp", "gamepad_map_test.cpp", "gamepad_range_test.cpp",
               "gamepad_twice_test.cpp", "gamepad_kinds_test.cpp", "gamepad_halves_test.cpp", "gamepad_ports_test.cpp")

# {a test that runs more than once: [(what the run shows, its settings)]}
LINUX_TEST_RUNS = {
    "gamepad_test.cpp": [
        (None, {}),
        ("a gamepad the user may not read", {"HALO2_PORT_TEST_MODE": "unreadable"}),
        ("a start with no room for one more open file", {"HALO2_PORT_TEST_MODE": "no-files"}),
    ],
    # (the crash is in x86 code written at run time)
    "memory_test.cpp": [
        (None, {}),
        ("a crash in written code", {"HALO2_PORT_TEST_MODE": "crash"}),
    ],
    "gamepad_twice_test.cpp": [
        (None, {}),
        ("a gamepad that a program has closed", {"HALO2_PORT_TEST_MODE": "taken"}),
    ],
    "gamepad_map_test.cpp": [
        (None, {}),
        ("a pad that needs a line", {
            "HALO2_PORT_TEST_MODE": "no-line",
            "HALO2_PORT_GAMEPAD_MAP": "03000000777700000100000000000000,Pad,a:b1,platform:Windows,"}),
        ("lines in a file with a mark in front", {
            "HALO2_PORT_TEST_MODE": "editors",
            "HALO2_PORT_GAMEPAD_MAP": "3000000777700000100000000000000,Pad,a:b0,platform:Linux,"}),
        ("lines in a file of 16-bit letters", {"HALO2_PORT_TEST_MODE": "editors-16", "HALO2_PORT_GAMEPAD_MAP": "a:b0"}),
    ],
    "gamepad_first_test.cpp": output_checks.FIRST_RUNS,
    "gamepad_script_test.cpp": [
        (None, {}),
        ("a step that never comes", {"HALO2_PORT_TEST_MODE": "never"}),
    ],
    "drives_test.cpp": output_checks.DRIVES_RUNS,
    "map_packs_test.cpp": map_pack_checks.PACK_RUNS,
    "map_pack_forms_test.cpp": map_pack_form_checks.FORM_RUNS,
    "finish_test.cpp": output_checks.FINISH_RUNS,
    "places_test.cpp": output_checks.PLACES_RUNS_LINUX,
    "log_test.cpp": output_checks.LOG_RUNS_LINUX,
}
# The exit status of a mode, where it is not 0. A negative one is the signal that ends the program: -2 is SIGINT, which is
# the window's close here, and -11 is SIGSEGV.
LINUX_TEST_STATUS = {**output_checks.DRIVES_STATUS, **output_checks.PLACES_STATUS, **output_checks.FINISH_STATUS,
                     "window": -2, "crash": -11}
# the calls that a test puts its own in place of, by the linker's --wrap
CLOCK_WRAPS = ["__clock_gettime64", "__nanosleep64", "clock_gettime", "nanosleep"]   # test_clock.h; the last two on 64-bit ARM
LINUX_TEST_WRAPS = {"gamepad_script_test.cpp": CLOCK_WRAPS,
                    "places_test.cpp": ["personality", "execve", "memfd_create"], "player_test.cpp": ["getpeername", "getpwuid_r"],
                    "log_test.cpp": ["ftruncate64"],
                    "drives_test.cpp": ["unlink", "port_player_say_end"],
                    "settings_file_test.cpp": ["fsync", "close", "ftruncate64"],
                    "files_test.cpp": ["readdir64", "opendir"],
                    # (the clock's names on 32-bit Linux and 64-bit ARM)
                    "map_copies_test.cpp": ["write", "fsync", "ftruncate64", "__clock_gettime64", "clock_gettime"],
                    # (file status calls on 32-bit Linux and 64-bit ARM)
                    "lost_files_test.cpp": ["open64", "read", "pread64", "write", "fsync", "close", "ftruncate64",
                                            "__stat64_time64", "stat64", "__fstat64_time64", "fstat64", "__lstat64_time64",
                                            "lstat64", "rename", "unlink", "mkdir", "rmdir", "opendir"],
                    "gamepad_kinds_test.cpp": ["dlopen", "dl_iterate_phdr"], "saves_test.cpp": saves_test.LINUX_WRAPS}


def compile_object(command, source, obj, log):
    """Compile one source file and return the path to its object file. A warning stops the test like an error."""
    p = tools.run([*command, "-c", source, "-o", obj], log)
    if p.returncode or p.stderr.strip():
        raise tools.BuildFailed("%s %s:\n%s" % (source, "does not compile" if p.returncode else "has warnings",
                                                p.stderr.strip()[-3000:]))
    return obj


def build_runtime(log):
    """Compile every .c file directly in the runtime folder for Linux.
    Return the object file paths in source name order."""
    folder = tools.OUT / "obj"
    folder.mkdir(parents=True, exist_ok=True)
    return [str(compile_object(RUNTIME_CC, source.relative_to(ROOT), folder / (source.stem + ".o"), log))
            for source in sorted(tools.RUNTIME.glob("*.c"))]


def build_host_test(source, runtime, log):
    """Compile a host C test and return its linker inputs and linker options.
    On Linux these tests use the system's own calls. Only tests in linux/
    also link with the runtime."""
    obj = compile_object(RUNTIME_CC, source.relative_to(ROOT), tools.OUT / (source.stem + ".o"), log)
    return [obj, *(runtime if source.parent.name == "linux" else ()), "-ldl"], []


def build_game_test(source, runtime, log):
    """Compile a test like a game object, along with any game files it needs.
    Return the linker inputs and the options that redirect calls to the
    test's replacements."""
    test, stem = source.name, source.stem
    objects = [compile_object(tools.game_cxx(), unit, tools.OUT / ("%s_game_%s.o" % (stem, pathlib.Path(name).stem)), log)
               for name, unit in tools.game_units(test, tools.OUT)]
    if objects:
        flags = [flag for flag in RUNTIME_CC if not flag.startswith(("-W", "-g"))]
        objects.append(compile_object(flags, "port/compat/msvc_runtime.c", tools.OUT / (stem + "_msvc_runtime.o"), log))
    defines, wraps = [], list(LINUX_TEST_WRAPS.get(test, ()))
    if test in IOCTL_TESTS:
        called = [name for name in tools.symbols(str(tools.OUT / "obj" / IOCTL_CALLER), False) if name in IOCTL_NAMES][:1]
        defines, wraps = ["-DHOST_IOCTL=" + name for name in called], wraps + called
    obj = compile_object(tools.game_cxx() + defines, source.relative_to(ROOT), tools.OUT / (stem + ".o"), log)
    return [obj, *objects, *runtime], ["-Wl,--wrap=" + call for call in wraps]


class Outcome:
    """How a family's test went. status: an unexpected exit status or a timeout. whole: every run checked by run_once
    printed its done line."""

    def __init__(self, built=True):
        self.built, self.results, self.status, self.whole, self.notes = built, tools.Results(), 0, True, []

    def fine(self):
        return self.built and not self.results.bad and self.whole and not self.status


def run_family(name, test, runtime, log):
    """Build and run one Linux test family and return its Outcome.
    runtime supplies the runtime object files. If the build fails, return
    an Outcome with built set to False. Otherwise check that the program
    refuses unsafe folders before running the family's test cases."""
    source = tools.RUNTIME / test
    program = tools.OUT / source.stem
    try:
        objects, flags = (build_host_test if source.suffix == ".c" else build_game_test)(source, runtime, log)
        p = tools.run([*LINK, *flags, *objects, "-lpthread", "-lm", "-o", program], log)
        if p.returncode:
            raise tools.BuildFailed("%s does not link:\n%s" % (test, p.stderr.strip()[-3000:]))
    except tools.BuildFailed as failed:
        print("%s: %s" % (name, failed))
        return Outcome(built=False)
    data = tools.OUT / "root" / source.stem
    env = tools.test_environment(HALO2_PORT_ROOT=str(data), HALO2_PORT_INPUT_DIR=str(data / "input"), HOME=str(data / "home"))
    if test in IOCTL_TESTS:
        env["HALO2_PORT_WINDOW_LIBRARY"] = "none"  # this PC's own has a list of gamepads
    outcome = Outcome()
    outcome.results.add(tools.refusal_checks(lambda settings: tools.linux_start(program, log, settings)))
    shutil.rmtree(data, ignore_errors=True)
    if test == "player_test.cpp":
        checks, outputs = player_checks.checks(program, data, env)
    elif test == "saves_test.cpp":
        checks, output = saves_test.checks([str(program)], env, data.parent, tools.mark_test_root, kills=tools.SAVE_KILLS)
        outputs = [output]
    else:
        checks, outputs = [], [run_once(test, program, data, env, shows, extra, outcome, log)
                               for shows, extra in output_checks.runs_of(test, LINUX_TEST_RUNS)]
    outcome.results.add(checks)
    for output in outputs if test != "saves_test.cpp" else ():
        outcome.results.read(output)
    (tools.OUT / (source.stem + ".out")).write_text("".join(["%s %s %s\n" % check for check in checks] + outputs))
    return outcome


def run_once(test, program, data, env, shows, extra, outcome, log):
    """Run one Linux test case and return its standard output.
    Remove the old folder and all its files before starting the program.
    Record extra checks, unexpected exit status and missing completion lines
    in outcome. run_family reads the printed checks. If a required small disk
    is unavailable, record a note and return an empty string without running."""
    mode, small = extra.get("HALO2_PORT_TEST_MODE"), None
    if "SMALL" in extra.values():
        if not tools.small_disk():
            outcome.notes.append("%s: not run, the host has no small disk" % shows)
            return ""
        small = tools.small_folder()
    shutil.rmtree(data, ignore_errors=True)
    (data / "input").mkdir(parents=True)   # an empty one, so that no test sees the PC's own gamepads
    tools.make_kept_times(data, program.name)
    output_checks.make_drives_folders(data, program.name)
    disc_checks.make_disc_folder(data, program.name)
    program = map_pack_checks.make_pack_folder(program, data, mode)
    settings_run = output_checks.SettingsRun(extra, data) if test == output_checks.SETTINGS_TEST else None
    room = output_checks.PLACES_STACK.get(mode) if test == "places_test.cpp" else None
    before = (lambda: tools.stack_limit(room)) if room else settings_run.limit if settings_run else None
    if settings_run:
        program = settings_run.program(program)
    command = [str(program)] + output_checks.TEST_WORDS.get(test, [])
    if test == "log_test.cpp":
        command = ["sh", "-c", 'exec "$0" 2> /dev/null'] + command   # nobody reads its lines
        if mode == "memory":
            data.chmod(0o555)
    # Only the first Linux drive run needs a folder it may search but not list.
    # Remove it while empty, since rmtree needs permission to list it.
    unlisted = data / "unlisted" if test == "drives_test.cpp" and not mode else None
    if unlisted:
        unlisted.mkdir(mode=0o100)
    try:
        p = tools.run(command, log, env=dict(env, **output_checks.run_settings(extra, data, small)), timeout=600, preexec_fn=before)
        output, errors, code = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as late:
        output, errors, code = (late.stdout or b"").decode(errors="replace"), "", "timeout"
    finally:
        if unlisted:
            unlisted.rmdir()
        if small:
            shutil.rmtree(small)
    results = outcome.results
    if test in output_checks.ERROR_CHECKS:
        results.add(output_checks.ERROR_CHECKS[test](output, errors, mode))
    if test in output_checks.FILE_CHECKS:
        results.add(output_checks.FILE_CHECKS[test](data, output, mode))
    if settings_run:
        results.add(settings_run.checks(output, errors))
    if program.name + ".c" == pathlib.Path(tools.HOST_TEST).name:
        results.add([tools.host_stdout_check(output)])
    if code != LINUX_TEST_STATUS.get(mode, 0):
        outcome.status = code or "0 in the run '%s'" % shows
    outcome.whole = outcome.whole and "\ndone " in "\n" + output
    return output


# ---------------------------------------------------------------------------
# The runtime's names

# the fixed list of game calls whose coverage report_calls counts separately
RANKED = [
    "GetTickCount", "XGetLanguage", "SwitchToThread", "GetLastError",
    "XPhysicalProtect", "ReadFile", "SetFilePointer", "SetLastError",
    "CloseHandle", "CompareFileTime", "CreateFileA", "GetSystemTimeAsFileTime",
    "VirtualAlloc", "VirtualFree", "SetEndOfFile", "WriteFile",
    "XCreateSaveGame", "CreateDirectoryA", "DeleteFileA", "GetCurrentThreadId",
    "GetFileSize", "XCalculateSignatureBegin",
    "QueryPerformanceCounter", "QueryPerformanceFrequency", "OutputDebugStringA",
]

# calls for the port's own host code (the host_*.h headers and runtime.h) checked in this Linux build
HOST_CALLS = ["port_host_path", "port_host_saves_rest", "port_host_game_waits",
              "port_evdev_attach", "port_gamepad_script_check",
              "port_gamepad_script_port", "port_gamepad_backend_calls", "port_gamepad_port_calls", "port_gamepad_stop_rumble",
              "port_host_map_twin", "port_host_unmap_twin", "port_host_physical_protect_call",
              "port_sse_fixup_install", "port_sse_fixup_count", "port_host_fault_stack", "port_host_interrupt",
              "port_host_code_memory", "port_host_code_memory_free", "port_host_code_memory_name",
              "port_host_places", "port_host_places_again", "port_host_place_holder",
              "port_host_player_say", "port_host_player_note", "port_host_player_unread",
              "port_host_player_no_window", "port_settings_load"]


def game_source_words():
    """Names matching the identifier pattern in game source and headers, including comments and strings."""
    words = set()
    for path in tools.source_tree.by_name().values():
        words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", (ROOT / path).read_text(errors="replace")))
    return words


def screen_exports(runtime, log):
    """(the runtime's exported game calls, the ones whose names are absent from the game's source, the ones a game
    object does not reference by the exported symbol). The test object takes the address of every call."""
    exports = {}
    for obj in runtime:
        for symbol in tools.symbols(obj, True):
            m = re.match(r"^_([A-Za-z0-9_]+)@(\d+)$", symbol)
            if m:
                exports[m.group(1)] = symbol
    source = tools.OUT / "symbol_check.cpp"
    source.write_text("\n".join([
        '#include <xtl.h>',
        '/* the game declares these itself (physlib_processor_clock.cpp, physlib_debug_writer.cpp) */',
        'extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);',
        'extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);',
        'extern "C" void __stdcall OutputDebugStringA(char const *text);',
        '/* profile_selection_callbacks.cpp */',
        'extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);',
        'void *symbol_check_table[] = {', *('\t(void *)&%s,' % name for name in sorted(exports)), '};', '']))
    obj = compile_object(tools.game_cxx(), source, tools.OUT / "symbol_check.o", log)
    asked = set(tools.symbols(str(obj), False))
    unused, mismatched = set(exports) - game_source_words(), {name for name, symbol in exports.items() if symbol not in asked}
    return exports, sorted(unused), sorted(mismatched)


def probe_survey_check():
    """Test port/probe.py's only_stubs on a small source tree and return any failures.
    It should report a function that has only a stub, even if a comment or a test names it.
    It should skip functions without stubs and functions the port supplies under either
    their source name or their linker symbol."""
    tree = tools.OUT / "survey"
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


# Fewer fragments suggest that the patterns below missed part of a reader.
MIN_LOG_FRAGMENTS = 9


def log_words_faults():
    """Return problems with the log text that other programs look for.
    Extract literal fragments from windows/log_words.h and the patterns
    in linux/check-pc.sh and linux/play.sh. Look for each fragment in
    the source that writes the log. The fragments can occur separately.
    Too few fragments suggest that the search missed part of a reader."""
    folder = tools.ROOT / "port/runtime"
    defines = re.findall(r"^#define LOG_\w+ (.*)", (folder / "windows/log_words.h").read_text(), re.M)
    words = {"windows/log_words.h": [word for line in defines for word in re.findall(r'"((?:[^"\\]|\\.)*)"', line)]}
    # In each script a pattern follows these words.
    for script, before in (("linux/check-pc.sh", r"\btold|grep -a -[cq]"), ("linux/play.sh", r'grep -a -c|\bpart ".*"|\bsilent=')):
        patterns = [pattern for _, pattern in re.findall(r"""(?:%s) ?(["'])\^?((?:\\.|(?!\1).)*)\1(?= *(?:\|\||&&|"\$log"|;|\n))""" % before,
                                                         (folder / script).read_text())]
        # (a pattern in its plain parts; the sources write a line's first words, whose they are, apart from the rest)
        words[script] = [word for pattern in patterns
                         for word in re.split(r"\.\*|\[0-9\]\*|\\+\||\$\w+|(?<=settings: )|(?<=drives: )|(?<=packs: )|(?<=window: )", pattern) if word]
    readers = ("launch_windows.c", "pc_check.c", "pc_check_game.c", "pc_check_stand_ins.c", "report.c")
    # Search the Windows startup headers and the Linux headers too.
    # A source file may split a long log message across several lines.
    parts = [*(folder / "windows").glob("start_*.h"), *folder.glob("*_linux.h")]
    sources = [path for path in [*(tools.ROOT / "port").rglob("*.c"), *parts]
               if path.name not in readers and "_test" not in path.name]
    said = "".join(re.sub(r'"\s*\n\s*"', "", path.read_text())
                   for path in sources + [tools.ROOT / "port/link/start.cpp"]).replace('\\"', '"')
    lacking = [name for name, looked_for in words.items() if len(looked_for) < MIN_LOG_FRAGMENTS]
    if lacking:
        return ["%s: the words it looks for are not found any more" % name for name in lacking]
    # (llvmpipe is the driver's own name for itself)
    return ["%s: no source writes \"%s\"" % (name, word) for name, looked_for in words.items() for word in looked_for
            if word.replace('\\"', '"').replace("llvmpipe", "") not in said]


# ---------------------------------------------------------------------------

def run_linux(args):
    """the chosen families' tests on Linux; returns the exit status"""
    chosen = [(name, test) for name, test in FAMILIES
              if not args.family or args.family in (name, test, test.replace("_test.cpp", ""))]
    if not chosen:
        print("no family %s; there are: %s" % (args.family, ", ".join(test.replace("_test.cpp", "") for _, test in FAMILIES)))
        return 2
    log, report = [], tools.Part()
    try:
        runtime = build_runtime(log)
        exports, unused, mismatched = screen_exports(runtime, log)
    except tools.BuildFailed as failed:
        print("runtime: %s" % failed)
        return 1
    report.say("runtime exports: %d calls" % len(exports))
    report.say("  not used by the game's source: %s" % (", ".join(unused) or "none"), bool(unused))
    report.say("  symbol not what a game object references: %s" % (", ".join(mismatched) or "none"), bool(mismatched))
    run_families(chosen, runtime, report, log)
    report_calls(exports, report)
    if not args.family:
        check_host_calls(runtime, report)
        check_port(report)
    text = "\n".join(report.lines) + "\n"
    (tools.OUT / "summary.txt").write_text(text)
    (tools.OUT / "test.log").write_text("\n".join(log))
    print(text, end="")
    return 1 if report.failed else 0


def run_families(chosen, runtime, report, log):
    """Run the selected families and record their results in the order given.
    Run up to eight at once because a test spends most of its time waiting."""
    logs = [[] for _ in chosen]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        outcomes = list(pool.map(lambda one, own_log: run_family(*one, runtime, own_log), chosen, logs))
    for (name, _), outcome, own_log in zip(chosen, outcomes, logs):
        log += own_log
        state = "built" if outcome.built else "did not build"
        if outcome.built and (not outcome.whole or outcome.status and not outcome.results.bad):
            state = "stopped early (exit %s)" % outcome.status
        good = outcome.results.good
        report.say("%s (%s): %d calls pass: %s%s" % (name, state, len(good), ", ".join(good),
                                                    "".join("; " + note for note in outcome.notes)))
        report.lines += outcome.results.failures()
        report.count(outcome.results, not outcome.fine(), name)


def report_calls(exports, report):
    passing = report.good - report.bad
    left = [name for name in RANKED if name not in passing or name not in exports]
    report.say("ranked list: %d of %d implemented and passing; left: %s"
               % (len(RANKED) - len(left), len(RANKED), ", ".join(left) or "none"))
    report.say("all calls: %d exported, %d passing their tests, untested: %s"
               % (len(exports), len(passing & set(exports)), ", ".join(sorted(set(exports) - report.good - report.bad)) or "none"))


def check_host_calls(runtime, report):
    defined = {symbol for obj in runtime for symbol in tools.symbols(obj, True)}
    missing = [name for name in HOST_CALLS if name not in defined]
    passing = [name for name in HOST_CALLS if name in report.good - report.bad and name not in missing]
    report.say("C calls for the port's host code: %d defined, %d passing their tests (%s); not defined: %s"
               % (len(HOST_CALLS) - len(missing), len(passing), ", ".join(passing) or "none", ", ".join(missing) or "none"),
               bool(missing))


def check_port(report):
    """three checks that reach beyond the runtime: the settings and port/docs/settings.md, the probe's list, and the
    lines of the log that other programs look for"""
    import settings_test   # (here, since other folders' tools load this file without it on their path)
    checks = [settings_test.check()]
    for what, check in (("the probe's list of functions with a stub alone", probe_survey_check),
                        ("the lines of the log that other programs look for", log_words_faults)):
        faults = check()
        checks.append((faults, "%s: %s" % (what, "wrong" if faults else "right")))
    for faults, line in checks:
        report.lines += ["  FAIL " + fault for fault in faults]
        report.say(line, bool(faults))


def main():
    sys.path.insert(0, str(ROOT / "port"))
    import test_settings
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--family", help="run only this family's test (its name or file)")
    ap.add_argument("--windows", action="store_true", help="build the tests as Windows programs and look at their link")
    ap.add_argument("--wine", action="store_true", help="with --windows: run them under Wine")
    ap.add_argument("--windows-dlls", help="with --windows: the folder of 32-bit Windows DLLs whose lists of names make the "
                                           "import libraries (default: Wine's)")
    ap.add_argument("--windows-library", choices=("msvcrt", "ucrtbase"), default="msvcrt",
                    help="with --windows: the Windows C library the programs are linked with (default: msvcrt; the start's "
                         "own test has both either way)")
    ap.add_argument("--kills", type=int, help="how many times the test of a save cut off ends the program at any moment "
                                              "(default: %d)" % saves_test.KILLS)
    ap.add_argument("--every-cut", action="store_true", help="with --windows: start on every disk a power cut can leave of a "
                                                             "save, and not on one in four")
    args = ap.parse_args()
    # (a double click on the Windows program names no root)
    test_settings.own(ROOT / "build" / "port" / "runtime-root",
                      rootless=("image-test.exe", "Halo2-Port.exe", "check-test.exe"))
    tools.SAVE_KILLS, tools.EVERY_CUT = args.kills, args.every_cut
    tools.OUT.mkdir(parents=True, exist_ok=True)
    stand_ins = tools.StandIns("Z:" if args.windows else "")
    try:
        status = windows_tests.run_all(args, sys.modules[__name__]) if args.windows else run_linux(args)
    finally:
        untouched, line = stand_ins.end()
        print(line)
    return status if untouched else status or 1


if __name__ == "__main__":
    sys.exit(main())
