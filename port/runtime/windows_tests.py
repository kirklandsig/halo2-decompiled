"""port/runtime/windows_tests.py builds and checks the runtime's Windows programs for test.py --windows.

Start with run_all(). WindowsBuild prepares the objects and import libraries. With --wine, run_parts() builds
and runs the selected families, host layer tests and startup tests.

Every program is linked with lld-link, the port's own Windows start (windows/start.c and the part for one of Windows's
two C libraries) and import libraries made from the DLLs' lists of names. In those the system calls carry the size of
their arguments, as a Windows SDK's have them, so where Windows also exports one of the game's calls (_Sleep@4),
the import uses the runtime's very name. The port's objects precede the import libraries on the link line, and

- the link map has to show each of those names in the port's own object, and none imported (link_namesakes);
- a host object that imports one of them has to stop the link ("duplicate symbol"), so that no wrong one passes unseen
  (the guard: check_guard);
- a program without the runtime has to get Windows's own, which shows that the test can tell the two apart (the control:
  link_control and run_control).

Under Wine the family tests, the host layer tests (port/runtime/windows/host_layer_test.c) and the startup tests
(windows_start_tests.py) run side by side because most of a run is waiting. The family tests share a build folder.
Each family and each host layer program gets a separate folder for its drives."""

import concurrent.futures
import os
import pathlib
import re
import shutil
import time

import disc_checks
import map_pack_checks
import map_pack_form_checks
import output_checks
import pc_check
import saves_test
import test_tools as tools
import windows_start_tests

# the calls Windows's libraries export under the same names
NAMESAKES_TEST = "namesakes_test.cpp"
# the other tests: (the family, its test)
FAMILIES = [
    ("the scripted gamepad", "gamepad_script_test.cpp"),
    ("input", "input_test.cpp"),
    ("who is player one", "gamepad_first_test.cpp"),
    ("times", "times_test.cpp"),
    ("clock and threads", "clock_threads_test.cpp"),
    ("the processor's time stamp counter", "time_stamp_test.cpp"),
    ("console", "console_test.cpp"),
    ("map packs", "map_packs_test.cpp"),
    ("map packs with a list of another form", "map_pack_forms_test.cpp"),
    ("files", "files_test.cpp"),
    ("drive d: as the image of a disc", "disc_files_test.cpp"),
    ("the copies of the maps", "map_copies_test.cpp"),
    ("a disk that goes away and comes back", "lost_files_test.cpp"),
    ("the drives' folders", "drives_test.cpp"),
    ("saves at the program's end", "finish_test.cpp"),
    ("a save cut off", "saves_test.cpp"),
    ("the host layer's edges", "host_edges_test.cpp"),
    ("memory", "memory_test.cpp"),
    ("the fixed places", "places_test.cpp"),
    ("the log's length", "log_test.cpp"),
    ("the player's settings file", "settings_file_test.cpp"),
    ("the game's file layer", "game_files_test.cpp"),
    ("the game's task queue and file tasks", "game_async_test.cpp"),
    ("gamepads (the system's gamepad library)", "gamepad_windows_test.cpp"),
    ("the fix-up of SSE instructions at unaligned addresses", "sse_fixup_test.cpp"),
    ("who called the place of a crash", "crash_frames_test.cpp"),
]


# ---------------------------------------------------------------------------
# The runs of a test that has several

# The last matching mapping wins. For an unknown pad, the first mapping must
# win because the next three are for another system, use another way to read
# the pad or have a condition that fails. The fifth mapping is for a pad
# that the port already knows. The sixth is for a second unknown pad: its
# direction pad and half an axis push the left stick, and four buttons are
# the right stick.
JOYPAD_MAPS = "\n".join([
    "# a remark",
    "03000000341200000300000000000000,Pad,a:b6,b:b1,lefttrigger:+a2,righttrigger:-a2,leftx:a0,lefty:a1~,dpup:-a3,dpdown:+a3,"
    "back:h0.1,guide:b5,platform:Windows,",
    "03000000341200000300000000000000,Pad,a:b2,b:b2,platform:Linux,",
    "0300000034120000030000000000680c,Pad,a:b2,b:b2,platform:Windows,",
    "03000000341200000300000000000000,Pad,a:b2,b:b2,platform:Windows,hint:!PORT_TEST_NO_SUCH_HINT:=1,",
    "030000004c050000e60c000000000000,DualSense,a:b2,b:b1,lefttrigger:+a0~,righttrigger:-a0~,platform:Windows,",
    "03000000341200000400000000000000,Pad,a:b0,leftx:a0,lefty:a1,-leftx:h0.8,+leftx:h0.2,-rightx:b1,+rightx:b2,-righty:b3,"
    "+righty:b4,-lefty:+a2,lefttrigger:b5,lefttrigger:b6,platform:Windows,"])
# lines that take a PlayStation pad and a Switch Pro Controller to the joystick reader
DUALSENSE_MAP = ("030000004c050000e60c000000000000,DualSense,a:b1,b:b2,x:b0,y:b3,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
                 "back:b8,start:b9,leftstick:b10,rightstick:b11,leftshoulder:b4,rightshoulder:b5,leftx:a0,lefty:a1,rightx:a2,"
                 "righty:a5,lefttrigger:a3,righttrigger:a4,platform:Windows,")
SWITCH_MAP = ("030000007e0500000920000000000000,Switch,a:b0,b:b1,x:b2,y:b3,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,back:b8,start:b9,"
              "leftstick:b10,rightstick:b11,leftshoulder:b4,rightshoulder:b5,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:b6,"
              "righttrigger:b7,platform:Windows,")
# a line for a pad that is there, with its controls numbered another way
OTHER_PAD_MAP = "03000000341200000300000000006800,Pad,a:b1,platform:Windows,"


def pads(shows, mode, **more):
    """a run of the gamepad test with the stand-in for Windows's library"""
    return shows, {"HALO2_PORT_TEST_MODE": mode, "HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll", **more}


# {a test: [(what the run shows, its settings)]}. SCRIPT and LINES stand for files made in the run's folder, LETTERS for a
# folder with LETTERS in its name. The tables from output_checks.py and map_pack_checks.py also have ROOT for the run's
# folder, SMALL for a folder on a small disk and LONG for one with a very long path (output_checks.run_settings).
# After the two folder refusal checks, a test outside this table runs once with HALO2_PORT_GAMEPADS=0,
# so it sees none of the PC's own gamepads. The saves and settings file tests have their own runs.
RUNS = {
    "gamepad_first_test.cpp": output_checks.FIRST_RUNS,
    "drives_test.cpp": output_checks.DRIVES_RUNS,
    "map_packs_test.cpp": map_pack_checks.PACK_RUNS,
    "map_pack_forms_test.cpp": map_pack_form_checks.FORM_RUNS,
    "finish_test.cpp": output_checks.FINISH_RUNS,
    "log_test.cpp": output_checks.LOG_RUNS_WINDOWS,
    "places_test.cpp": output_checks.PLACES_RUNS_WINDOWS,
    "gamepad_windows_test.cpp": [
        ("a stand-in library", {"HALO2_PORT_GAMEPAD_LIBRARY": "port_fake_gamepads.dll"}),
        pads("turned off", "off", HALO2_PORT_GAMEPADS="0"),
        ("a library that is not there", {"HALO2_PORT_TEST_MODE": "missing",
                                         "HALO2_PORT_GAMEPAD_LIBRARY": "port_no_such_gamepads.dll"}),
        pads("a script set", "script", HALO2_PORT_GAMEPAD_SCRIPT="SCRIPT"),
        ("the system's own library", {"HALO2_PORT_TEST_MODE": "system"}),
        pads("short presses between two reads", "taps"),
        pads("pads the system's library does not know", "others"),
        pads("the same with lines of the player's that are for none", "others",
             HALO2_PORT_GAMEPAD_MAP=OTHER_PAD_MAP, HALO2_PORT_GAMEPAD_MAP_FILE="LINES"),
        pads("such pads beside one that plays", "others-playing"),
        pads("such pads that go and come back", "returning"),
        # (a line of the player's takes a pad with reports of its own to the joystick reader)
        pads("pads read by a list of their buttons", "joypads", HALO2_PORT_GAMEPAD_MAP=DUALSENSE_MAP + "\n" + SWITCH_MAP),
        pads("a mapped pad returning during a search", "joypads-search", HALO2_PORT_GAMEPAD_MAP=DUALSENSE_MAP + "\n" + SWITCH_MAP),
        pads("one pad that Windows shows twice", "joypads-twin", HALO2_PORT_GAMEPAD_MAP=DUALSENSE_MAP),
        pads("pads of other makers with a PlayStation pad's form", "joypads-form"),
        pads("pads whose triggers are buttons", "joypads-sticks"),
        # (a launcher's list of pads to leave out keeps the Switch pad out of the game)
        pads("the player's own lists of buttons", "joypads-map", HALO2_PORT_GAMEPAD_MAP=JOYPAD_MAPS,
             SDL_GAMECONTROLLER_IGNORE_DEVICES="0x28de/0x11ff,0x057e/0x2009"),
        pads("PlayStation pads", "playstation"),
        pads("PlayStation pads beside an Xbox pad", "playstation-beside"),
        pads("a PlayStation pad in the maker's own form", "playstation-form"),
        pads("PlayStation pads without a cable", "playstation-wireless",
             SDL_GAMECONTROLLER_IGNORE_DEVICES="0x28de/0x11ff,0x057e/0x2009"),
        pads("three PlayStation pads, there from the start", "playstation-order"),
        pads("a PlayStation pad that a launcher keeps", "playstation-kept",
             SDL_GAMECONTROLLER_IGNORE_DEVICES="0x28de/0x11ff,0x054c/0x0ce6"),
        pads("a PlayStation pad's motor stop at a crash", "playstation-crash"),
        pads("the wireless adapter for a PlayStation 4 pad", "playstation-adapter"),
        pads("a pad that keeps what it is sent", "playstation-busy"),
        pads("a stop while a pad is being opened", "switch-open"),
        pads("Switch Pro Controllers", "switch"),
        pads("Switch Pro Controllers that do not do as they are told", "switch-silent"),
        pads("a Switch Pro Controller's motor stop at the end", "switch-end"),
        pads("a Switch Pro Controller's motor stop at a crash", "switch-crash"),
        pads("gamepads in two halves", "halves"),
        pads("two pairs of halves, there from the start", "halves-together"),
        pads("pairs beside a half that never answers", "halves-mute"),
        pads("halves in the charging grip, and one that does not do as it is told", "halves-grip"),
        pads("two halves that Windows shows as an Xbox pad too", "halves-beside"),
        pads("the crash report's motor stop", "crash"),
        pads("the time limit's motor stop", "timed", HALO2_PORT_WINDOWS_SECONDS="5"),
        pads("the main thread's stack overflow's motor stop", "overflow"),
        pads("a game thread's stack overflow's motor stop", "overflow-thread"),
        pads("a second Ctrl+C's motor stop", "interrupt-twice"),
        pads("the console's closing's motor stop", "close"),
    ],
    # Ask Wine for German. The test checks the language Windows actually reports.
    "console_test.cpp": [
        (None, {}),
        ("on a German Windows", {"HALO2_PORT_TEST_MODE": "german", "LC_ALL": "de_DE.UTF-8"}),
    ],
    # (the crash is in code written at run time, whose block the start's report names)
    "memory_test.cpp": [
        (None, {}),
        ("a crash in written code", {"HALO2_PORT_TEST_MODE": "crash"}),
        ("no addresses above 2 GB, as on a 32-bit Windows", {"HALO2_PORT_TEST_MODE": "low"}),
    ],
    "files_test.cpp": [
        (None, {}),
        ("under a folder named in Cyrillic, with a space", {"HALO2_PORT_ROOT": "LETTERS", "HALO2_PORT_GAMEPADS": "0"}),
        ("for a user Windows names no folder for", {"HALO2_PORT_TEST_MODE": "no-user-folder", "HALO2_PORT_GAMEPADS": "0"}),
    ],
    "map_copies_test.cpp": [
        (None, {}),
        ("under a folder named in Cyrillic, with a space", {"HALO2_PORT_ROOT": "LETTERS", "HALO2_PORT_GAMEPADS": "0"}),
    ],
    # (a fault the fix-up leaves, with no handler of the test's, ends in the start's crash report)
    "sse_fixup_test.cpp": [
        (None, {}),
        ("a fault it leaves ends in the crash report", {"HALO2_PORT_TEST_MODE": "crash"}),
        ("a call to address 0 does too, and the report names who made it", {"HALO2_PORT_TEST_MODE": "nowhere"}),
    ],
}
# The runs whose program is linked once more over a Windows as strict as its documents (STRICT below), since Wine lets more
# pass: with no addresses above 2 GB, as on a 32-bit Windows; and in places_test.cpp a new process with something in a
# place from its making, a start by a shortcut's key, and a process that cannot be put into a second job
LOW_MODES = ("low",)
STOPPED_MODES = ("stopped", "lacking", "lacking-first", "key", "one-job")
# A folder's name with a space and letters outside ASCII and outside the old Western code page. Wine reads the names of the
# host's files by the host's locale, so these runs have one with UTF-8; a real Windows needs no such setting.
LETTERS = "with a space \u0418\u0433\u0440\u044b"
LETTERS_LOCALE = "C.UTF-8"
# the exit status of a mode, where it is not 0: the runtime gives 2 where it says that the game cannot run, the crash report
# 3, the time limit 5, an event of the text window the system's 0xc000013a
STATUS = {"low": 2, "endless": 3, "interrupt": windows_start_tests.CONSOLE_EVENT_STATUS, "crash": 3, "nowhere": 3,
          "playstation-crash": 3, "switch-crash": 3, "timed": 5, "overflow": 3, "overflow-thread": 3,
          "interrupt-twice": windows_start_tests.CONSOLE_EVENT_STATUS, "close": windows_start_tests.CONSOLE_EVENT_STATUS,
          **output_checks.DRIVES_STATUS, **output_checks.PLACES_STATUS, **output_checks.FINISH_STATUS}
# the modes in which Ctrl+C is typed: the line of the output it waits for, and how many times
PRESSES = {"interrupt-twice": ("waiting for Ctrl+C", 2), "interrupt": ("waiting for Ctrl+C", 1)}
# the gamepad script of the run "a script set": an early press, which the test waits for, and a step long after its end, so
# that the script's thread is asleep, neither starting nor ending, when the program ends
PAD_SCRIPT = ("# one button held from 0.05 s; the next step comes long after the test\n"
              "0.05 down a-button\n120 up a-button\n")

# ---------------------------------------------------------------------------
# How the programs are built

WINDOWS_START = "windows/start.c"
WINDOWS_START_LIBRARY = {"msvcrt": "windows/start_msvcrt.c", "ucrtbase": "windows/start_ucrtbase.c"}
WINDOWS_ENTRY = "port_windows_start"
# kernel32 and ws2_32 have the game's own names, ntdll the counter and the compiler's helpers, winmm the timer's period
WINDOWS_SYSTEM = ("kernel32", "ntdll", "ws2_32", "winmm")
# The library that the host layer's test loads by its file name: the test's own source built again with a define. Its entry
# point, and {the export's name: the object's}. The third is a stand-in for one of the sound calls.
HOST_TEST_LIBRARY = ("port_host_layer_library.dll", "-DPORT_HOST_LAYER_LIBRARY", "port_library_entry@12",
                     {"port_library_sum": "_port_library_sum@8", "port_library_mode": "port_library_mode,DATA",
                      "waveOutOpen": "_port_library_wave_open@24"})
# A Windows as strict as its documents: the header in front of the host layer, the test's define, the stand-ins. The linker
# would remark that a call declared as a DLL's is in the program itself.
STRICT = ("windows/strict_system.h", "-DPORT_STRICT_SYSTEM", "windows/strict_system.c")
STRICT_LINK = ["/IGNORE:4217"]
# the calls a test puts its own in place of: log_test.cpp makes the one that cuts the log slow, files_test.cpp has Windows
# name no folder for the user and gives letters two bytes, map_copies_test.cpp a disk that is slow, fails or has no room, lost_files_test.cpp one that goes away
CLOCK_WRAPS = ["/WRAP:port_host_clock_gettime", "/WRAP:port_host_nanosleep"]     # test_clock.h
WRAPS = {"gamepad_script_test.cpp": CLOCK_WRAPS, "gamepad_windows_test.cpp": CLOCK_WRAPS,
         "saves_test.cpp": ["/WRAP:" + call for call in saves_test.WINDOWS_WRAPS],
         "log_test.cpp": ["/WRAP:port_host_ftruncate"],
         "times_test.cpp": ["/WRAP:port_host_localtime_r"],
         "drives_test.cpp": ["/WRAP:port_host_unlink", "/WRAP:port_player_say_end"],
         "settings_file_test.cpp": ["/WRAP:_commit", "/WRAP:_close", "/WRAP:port_host_ftruncate"],
         "files_test.cpp": ["/WRAP:port_host_user_folder", "/WRAP:port_host_opendir", "/WRAP:port_host_letter_size"],
         "map_copies_test.cpp": ["/WRAP:_write", "/WRAP:_commit", "/WRAP:port_host_clock_gettime", "/WRAP:port_host_ftruncate",
                                 "/WRAP:port_host_disk_fills_room", "/WRAP:port_copies_fit"],
         "lost_files_test.cpp": ["/WRAP:port_host_open", "/WRAP:_read", "/WRAP:port_host_read_at", "/WRAP:_write", "/WRAP:_commit",
                                "/WRAP:_close", "/WRAP:port_host_stat", "/WRAP:port_host_ftruncate",
                                "/WRAP:port_host_fstat", "/WRAP:port_host_lstat", "/WRAP:port_host_rename",
                                "/WRAP:port_host_unlink", "/WRAP:port_host_mkdir", "/WRAP:port_host_rmdir",
                                "/WRAP:port_host_opendir"]}
# the C library's calls that take a file's name as bytes, or have a fault of their own (host_windows_names.c, "names"): no file of
# the runtime's may call one
PLAIN_FILE_CALLS = ("fopen", "remove", "rename", "_open", "_unlink", "_mkdir", "_rmdir", "_chsize", "_chsize_s",
                    "_stat64", "_stat", "_findfirst64", "_access")
# Calls that came with Windows 7 or later. Where the port uses one it asks for it by name and does without it if absent.
# An older Windows refuses a program that imports one before its first line.
LATER_CALLS = (
    # Windows 8 and later
    "GetSystemTimePreciseAsFileTime", "SetProcessInformation", "SetProcessMitigationPolicy",
    "WaitOnAddress", "WakeByAddressSingle", "WakeByAddressAll", "CreateFile2", "CreateFileMappingFromApp",
    "MapViewOfFileFromApp", "MapViewOfFile3", "VirtualAlloc2", "VirtualAllocFromApp", "GetSystemCpuSetInformation",
    "SetThreadInformation", "SetThreadDescription", "GetThreadDescription", "CopyFile2",
    "PrefetchVirtualMemory", "SetProcessDefaultCpuSets", "GetDpiForSystem",
    # Windows 7
    "K32GetMappedFileNameW", "K32GetMappedFileNameA", "K32GetModuleFileNameExW", "K32EnumProcessModules",
    "TryAcquireSRWLockExclusive", "TryAcquireSRWLockShared", "SetWaitableTimerEx", "CreateRemoteThreadEx",
    "GetLogicalProcessorInformationEx", "QueryUnbiasedInterruptTime", "RaiseFailFastException")


def import_library(llvm, dlls, name, sizes, out, log):
    """An import library for a DLL, from its list of names. The names in sizes carry the bytes of their arguments, as
    Microsoft's import libraries give them (_Sleep@4 for the stub, __imp__Sleep@4 for the pointer), while the DLL's own
    stays Sleep. Returns (the library or None, the DLL's names)."""
    listed = tools.run([llvm["readobj"], "--coff-exports", os.path.join(dlls, name + ".dll")], []).stdout
    exports = re.findall(r"^\s*Name: (\S+)$", listed, re.M)
    definition, library = out / (name + ".def"), out / (name + ".lib")
    definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(
        "%s@%d" % (export, sizes[export]) if export in sizes else export for export in exports)))
    done = tools.run([llvm["dlltool"], "-m", "i386", "-k", "-d", definition, "-l", library, "-D", name + ".dll"], log)
    return None if done.returncode else library, set(exports)


def call_sizes(objects, defined, prefix, *, require_letter=True):
    """Return each matching symbol's name and argument size in bytes.
    Read symbols the objects define if defined is true, or symbols they need
    otherwise. Match names that start with prefix and end in @ followed by
    the argument size. Leave both parts out of the returned names.
    The PC check also accepts names that start with an underscore or digit."""
    first = "[A-Za-z]" if require_letter else r"\w"
    call = re.compile(re.escape(prefix) + r"(%s\w*)@(\d+)$" % first)
    found = {}
    for obj in objects:
        for name in tools.symbols(str(obj), defined):
            m = call.match(name)
            if m:
                found[m.group(1)] = int(m.group(2))
    return found


class WindowsBuild:
    """The runtime's Windows objects and all that a test program is linked with."""

    def __init__(self, args, lists):
        """Builds the Windows objects and import libraries for the tests.
        Clears the chosen Windows build folder first. args holds the options
        from test.py. lists is the test.py module, which supplies the runtime's
        Windows files and compiler flags."""
        self.lists, self.library, self.log = lists, args.windows_library, []
        self.probe = tools.load_probe()
        self.out = tools.OUT / ("windows" if self.library == "msvcrt" else "windows-" + self.library)
        shutil.rmtree(self.out, ignore_errors=True)
        self.out.mkdir(parents=True)
        self.llvm = self.probe.windows_tools()
        self.dlls = self.probe.windows_dll_dir(args)
        if not self.llvm or not self.dlls:
            raise tools.BuildFailed("needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit Windows DLLs "
                                    "(--windows-dlls)")
        self.compile_all()
        self.make_import_libraries()

    # ---- objects

    def compile(self, command, source, name, log=None):
        """an object in the test's folder; a warning stops the test like an error"""
        obj = self.out / (name + ".obj")
        done = tools.run([*command, "-c", source, "-o", obj], self.log if log is None else log)
        if done.returncode or done.stderr.strip():
            raise tools.BuildFailed("%s %s:\n%s" % (source, "does not compile" if done.returncode else "has warnings",
                                                    done.stderr.strip()[-3000:]))
        return obj

    def host_object(self, source, more=(), name=None):
        """Compiles a C file under port/runtime/ and returns the path to its object file."""
        return self.compile([*self.lists.WINDOWS_CC, *more], "port/runtime/" + source, name or pathlib.Path(source).stem)

    def game_object(self, source, name, more=(), log=None):
        return self.compile([*tools.game_cxx("msvc"), *more], source, name, log)

    def compile_all(self):
        self.runtime = [self.host_object(name) for name in self.lists.WINDOWS_RUNTIME]
        self.online = [self.game_object(source, pathlib.Path(source).stem) for source in tools.GAME_SOURCES[NAMESAKES_TEST]]
        self.start = {key: self.host_object(name) for key, name in [("start", WINDOWS_START), *WINDOWS_START_LIBRARY.items()]}
        # the compiler layer's runtime: programs with the host layer over ucrtbase.dll take it as the game's does,
        # for a _vsnprintf which that DLL does not export. Over msvcrt.dll the ones with files of the game's do
        self.compiler_runtime = self.out / "msvc_runtime.obj"
        done = tools.run(self.probe.windows_runtime_command(self.probe.settings(), self.compiler_runtime), self.log)
        if done.returncode:
            raise tools.BuildFailed("msvc_runtime.c does not compile for Windows:\n" + done.stderr.strip()[-3000:])
        # the host layer over a Windows as strict as its documents, for what Wine lets pass
        header, _, source = STRICT
        front = ["-include", "port/runtime/" + header]
        self.strict = [self.host_object(name, front, pathlib.Path(name).stem + "_strict") for name in self.lists.WINDOWS_HOST_LAYER]
        self.strict.append(self.host_object(source))
        self.strict_places = self.host_object("places_windows.c", front, "places_windows_strict")
        self.host_layer = [obj for obj in self.runtime if obj.with_suffix(".c").name in self.lists.WINDOWS_HOST_LAYER]
        self.start_library = self.host_object(windows_start_tests.TEST,
                                              [windows_start_tests.TEST_LIBRARY[1]], "port_start_library")

    # ---- names and libraries

    def make_import_libraries(self):
        # what the runtime and the online files give the game, and what the runtime and the start ask Windows for
        self.own = call_sizes(self.runtime + self.online, True, "_")
        self.imported = call_sizes([*self.runtime, *self.start.values()], False, "__imp__")
        for_tests = call_sizes([*self.strict, self.start_library], False, "__imp__")
        sizes = {**self.own, **self.imported, **for_tests}
        self.c_libraries = {name: self.import_library(name, {})[0] for name in ("msvcrt", "ucrtbase")}
        self.system, self.namesakes = [], {}   # namesakes: {the game's name: the DLL that exports it too}
        for name in WINDOWS_SYSTEM:
            library, exports = self.import_library(name, sizes)
            self.system.append(library)
            self.namesakes.update({call: name for call in self.own if call in exports})

    def import_library(self, name, sizes):
        library, exports = import_library(self.llvm, self.dlls, name, sizes, self.out, self.log)
        if not library:
            raise tools.BuildFailed("no import library for %s.dll" % name)
        return library, exports

    # ---- programs

    def start_files(self):
        return [self.start["start"], self.start[self.library]] + [self.compiler_runtime] * (self.library == "ucrtbase")

    def launch_files(self, library):
        """what a program with a player's start in it needs beside the start's own files (launch_windows.c)"""
        launch = [obj for obj in self.runtime if obj.stem == "launch_windows"]
        return launch + self.host_layer + [self.compiler_runtime] * (library == "ucrtbase")

    def try_link(self, objects, program, extra=(), library=None, log=None):
        """Run lld-link and return its process result even if the link fails."""
        return tools.run([self.llvm["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + WINDOWS_ENTRY,
                          "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/MAP:%s" % program.with_suffix(".map"),
                          "/OUT:%s" % program, *extra, *objects, self.c_libraries[library or self.library], *self.system],
                         self.log if log is None else log)

    def link(self, objects, program, extra=(), library=None, log=None):
        done = self.try_link(objects, program, extra, library, log)
        if done.returncode or not program.exists():
            raise tools.BuildFailed("%s does not link:\n%s" % (program.name, (done.stdout + done.stderr).strip()[-3000:]))
        return program

    def link_dll(self, obj, dll, entry=None, exports=None, libraries=()):
        """a DLL of a test's own, with no C library. exports: {its name: the object's}"""
        done = tools.run([self.llvm["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/ENTRY:" + entry if entry else "/NOENTRY",
                          "/NODEFAULTLIB", "/SAFESEH:NO", "/OUT:%s" % dll,
                          *("/EXPORT:%s=%s" % one for one in sorted((exports or {}).items())), obj, *libraries], self.log)
        if done.returncode or not dll.exists():
            raise tools.BuildFailed("the test's library %s does not build:\n%s" % (dll.name, (done.stdout + done.stderr).strip()[-3000:]))

    # ---- under Wine

    def use_wine(self, wine):
        """the default environment under Wine: a folder that no test may write in stands for the drives, so that a
        program that names none does not get the player's"""
        self.wine = wine
        self.no_root = tools.test_environment(WINEDEBUG="-all", HALO2_PORT_ROOT="Z:%s" % (self.out / "root_of_none"))
        self.env = dict(self.no_root, HALO2_PORT_GAMEPADS="0")

    def refusals(self, program, stem, log, **more):
        """Starts the program under Wine with folders that are not the tests' own, which it has to refuse. Returns the
        checks of that (test_tools.refusal_checks)."""
        return tools.refusal_checks(lambda settings: tools.run_under_wine(
            [self.wine, str(program)], log, self.out / (stem + ".refused.out"), env=dict(self.env, **settings, **more),
            timeout=120), "Z:")


# ---------------------------------------------------------------------------
# The names and the link

def check_names(build, part):
    clash = sorted(set(build.imported) & set(build.own))
    counts = ["%d in %s" % (list(build.namesakes.values()).count(name), name) for name in WINDOWS_SYSTEM
              if name in build.namesakes.values()]
    part.say("windows: the game's names a Windows system library also exports: %d (%s); the runtime's files and the start-up "
             "import %d host calls, %s of them a game name"
             % (len(build.namesakes), ", ".join(counts), len(build.imported), ", ".join(clash) or "none"))
    later = sorted(set(build.imported) & set(LATER_CALLS))
    part.say("windows: calls among them that an older Windows (Vista, 7) lacks: %s" % (", ".join(later) or "none"), bool(later))
    # (the start-up uses _access for make-report.cmd beside the program and _access and _unlink for the thread report
    # request file. The standalone startup test links without the host layer. The launcher test includes it)
    plain = sorted("%s in %s" % (name[1:], obj.name) for obj in build.runtime
                   for name in set(tools.symbols(str(obj), False)) & {"_" + name for name in PLAIN_FILE_CALLS})
    part.say("windows: the C library's plain file calls the runtime's files make: %s" % (", ".join(plain) or "none"), bool(plain))


def link_namesakes(build, part):
    """The test of the names, linked: each has to be the port's own in the link map, and none imported."""
    test = build.game_object("port/runtime/" + NAMESAKES_TEST, "namesakes_test")
    objects = [test, *build.online, *build.runtime, *build.start_files()]
    program = build.link(objects, build.out / "namesakes_test.exe")
    defined_by = {}
    for line in program.with_suffix(".map").read_text(errors="replace").splitlines():
        words = line.split()
        if len(words) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", words[0]):
            defined_by.setdefault(words[1], words[-1])
    symbols = {name: "_%s@%d" % (name, build.own[name]) for name in build.namesakes}
    owners = {symbol: obj.name for obj in build.runtime + build.online for symbol in tools.symbols(str(obj), True)}
    wrong = sorted(name for name, symbol in symbols.items() if defined_by.get(symbol) != owners[symbol])
    pulled = sorted(name for name, symbol in symbols.items() if "__imp_" + symbol in defined_by)
    part.say("windows link (lld-link; runtime first, then %s, %s): %d of %d namesakes defined by the port's objects%s; "
             "imported: %s" % (build.library, ", ".join(WINDOWS_SYSTEM), len(symbols) - len(wrong), len(symbols),
                               " (not: %s)" % ", ".join(wrong) if wrong else "", ", ".join(pulled) or "none"),
             bool(wrong or pulled))
    return program, objects


def plain_object(build, name, text):
    """a host object with none of the port's headers"""
    source = build.out / (name + ".c")
    source.write_text(text)
    return build.compile(["clang", "--target=i686-pc-windows-msvc", "-O1"], source, name)


def check_guard(build, part, objects):
    guard = plain_object(build, "guard", "/* a host file that calls Windows's own Sleep (dllimport) */\n"
                         "__declspec(dllimport) void __stdcall Sleep(unsigned long milliseconds);\n"
                         "void port_guard_sleep(void) { Sleep(1); }\n")
    done = build.try_link([*objects, guard], build.out / "guard.exe", ["/INCLUDE:_port_guard_sleep"])
    stopped = done.returncode != 0 and "duplicate symbol: _Sleep@4" in done.stdout + done.stderr
    part.say("guard: a host object importing Sleep %s" % (
        "stops the link (duplicate symbol: _Sleep@4)" if stopped else "does NOT stop the link (exit %d)" % done.returncode),
        not stopped)


def link_control(build):
    control = plain_object(build, "control", "/* without the runtime the game's Sleep is the import library's stub: exit 0 "
                           "when the\n   address check sees the stub (FF 25), 1 when it does not */\n"
                           "void __stdcall Sleep(unsigned long milliseconds);\n"
                           "int __cdecl main(void)\n{\n"
                           "\tconst unsigned char *code = (const unsigned char *)&Sleep;\n"
                           "\treturn code[0] == 0xFF && code[1] == 0x25 ? 0 : 1;\n}\n")
    return build.link([control, *build.start_files()], build.out / "control.exe")


def run_control(build, part, program):
    code = tools.run_under_wine([build.wine, str(program)], build.log, build.out / "control.out", env=build.no_root, timeout=600)[1]
    part.say("control under Wine: without the runtime the game's Sleep is %s" % (
        "Windows's import stub, and the address check sees it" if code == 0 else "not a stub the check sees (exit %s)" % code),
        code != 0)


def run_namesakes(build, part, program):
    root = build.out / "root"
    root.mkdir()
    tools.mark_test_root(root)
    results = tools.Results()
    results.add(build.refusals(program, "namesakes_test", build.log))
    output, code = tools.run_under_wine([build.wine, str(program)], build.log, build.out / "namesakes_test.out",
                                        env=dict(build.env, HALO2_PORT_ROOT="Z:" + str(root)), timeout=600)
    results.read(output)
    missing = sorted(set(build.namesakes) - set(results.calls))
    wrong = bool(results.bad or missing or code != 0 or "\ndone ok" not in "\n" + output)
    part.say("namesakes test under Wine (exit %s): %d of %d checks pass; %d of %d calls pass all theirs%s"
             % (code, results.passed, results.count, len(results.good), len(build.namesakes),
                "; failing: " + ", ".join(results.bad) if results.bad else ""))
    part.lines += results.failures() + ["  not checked: " + ", ".join(missing)] * bool(missing)
    part.programs += 1
    part.count(results, wrong, "the test of the names")
    shutil.rmtree(root)


# ---------------------------------------------------------------------------
# A family's test

def report_wine_run(part, name, code, results, notes=()):
    """Add a family or host test's counts, notes and individual failures to the Windows report."""
    part.say("%s under Wine (exit %s): %d of %d checks pass; %d calls pass all theirs (%s)%s%s"
             % (name, code, results.passed, results.count, len(results.good), ", ".join(results.good),
                "; failing: " + ", ".join(results.bad) if results.bad else "", "".join("; " + note for note in notes)))
    part.lines += results.failures()


class FamilyTest:
    """One of FAMILIES: its program, and its runs one after another except in the test of a save cut off."""

    def __init__(self, build, family, test):
        self.build, self.family, self.test, self.stem = build, family, test, pathlib.Path(test).stem
        self.objects = [build.game_object("port/runtime/" + test, self.stem)]
        self.objects += [build.game_object(unit, "game_%s_%s" % (self.stem, pathlib.Path(source).stem))
                         for source, unit in tools.game_units(test, build.out)]
        if len(self.objects) > 1 and build.library != "ucrtbase":
            self.objects.append(build.compiler_runtime)
        self.program = build.link([*self.objects, *build.runtime, *build.start_files()], build.out / (self.stem + ".exe"),
                                  WRAPS.get(test, ()))
        if test in build.lists.WINDOWS_TEST_LIBRARIES:
            library, define, exports = build.lists.WINDOWS_TEST_LIBRARIES[test]
            obj = build.game_object("port/runtime/" + test, pathlib.Path(library).stem, [define])
            build.link_dll(obj, build.out / library, exports=exports)

    def run(self):
        """one Part for all the family's runs"""
        part = tools.Part()
        part.programs = 1
        refusals = self.build.refusals(self.program, self.stem, part.log)
        if self.test == "saves_test.cpp":
            self.run_saves(part, refusals)
            return part
        for shows, extra in output_checks.runs_of(self.test, RUNS, True):
            name = self.family + (", " + shows if shows else "")
            if "SMALL" in extra.values() and not tools.small_disk():
                part.say("%s: not run, the host has no small disk" % name)
                continue
            try:
                self.run_once(part, name, extra, refusals)   # (the refusals count with the first run)
            except tools.BuildFailed as failed:
                part.say("%s: %s" % (name, failed), True)
            refusals = []
        return part

    def run_saves(self, part, refusals):
        """saves_test.py starts the program itself, many times"""
        found, output = saves_test.checks([self.build.wine, str(self.program)], self.build.env, self.build.out, tools.mark_test_root,
                                          "Z:", tools.SAVE_KILLS, tools.EVERY_CUT)
        (self.build.out / (self.stem + ".out")).write_text("".join("%s %s %s\n" % check for check in found) + output)
        results = tools.Results()
        results.add(refusals + found)
        part.say("%s under Wine: %d of %d checks pass" % (self.family, results.passed, results.count))
        part.lines += results.failures()
        part.count(results, bool(results.bad), self.family)

    def run_once(self, part, name, extra, refusals):
        mode, letters = extra.get("HALO2_PORT_TEST_MODE"), extra.get("HALO2_PORT_ROOT") == "LETTERS"
        root = self.build.out / ("root_" + self.stem + (" " + LETTERS if letters else ""))
        small = tools.small_folder() if "SMALL" in extra.values() else None
        root.mkdir()
        tools.make_kept_times(root, self.stem)
        output_checks.make_drives_folders(root, self.stem)
        disc_checks.make_disc_folder(root, self.stem)
        env = self.environment(extra, root, small, letters)
        settings_run = output_checks.SettingsRun(extra, root, "Z:") if self.test == output_checks.SETTINGS_TEST else None
        out_path = self.build.out / (self.stem + (".%s" % mode if mode else ".letters" if letters else "") + ".out")
        program = map_pack_checks.make_pack_folder(self.program_for(mode, root, part.log), root, mode, "Z:")
        if settings_run:
            program = settings_run.program(program)
        output, errors, code, problems = self.start(program, mode, env, out_path, part.log)

        results = tools.Results()
        results.add(refusals)
        results.read(output)
        if settings_run:
            results.add(settings_run.checks(output, errors))
        if self.test in output_checks.ERROR_CHECKS:
            results.add(output_checks.ERROR_CHECKS[self.test](output, errors, mode))
        if self.test in output_checks.FILE_CHECKS:
            results.add(output_checks.FILE_CHECKS[self.test](root, output, mode))
        notes = [line[len("NOTE "):] for line in output.splitlines() if line.startswith("NOTE ")]
        report_wine_run(part, name, code, results, notes)
        part.judge(name, results, output, code, STATUS.get(mode, 0) & 0xff, problems)   # (Linux sees a status's lowest byte)
        for folder in filter(None, (root, small)):
            shutil.rmtree(folder)

    def environment(self, extra, root, small, letters):
        env = dict(self.build.env, HALO2_PORT_ROOT="Z:" + str(root))
        if extra:
            env.pop("HALO2_PORT_GAMEPADS")   # Drop the default even if the run leaves gamepads unset.
            env.update(output_checks.run_settings(extra, root, small, "Z:"), HALO2_PORT_ROOT="Z:" + str(root))
        if extra.get("HALO2_PORT_GAMEPAD_SCRIPT") == "SCRIPT":
            (root / "script.txt").write_text(PAD_SCRIPT)
            env["HALO2_PORT_GAMEPAD_SCRIPT"] = "Z:" + str(root / "script.txt")
        if extra.get("HALO2_PORT_GAMEPAD_MAP_FILE") == "LINES":
            (root / "maps.txt").write_bytes(b"\xff\xfe" + "a line with no number\r\n".encode("utf-16-le"))
            env["HALO2_PORT_GAMEPAD_MAP_FILE"] = "Z:" + str(root / "maps.txt")
        if letters:
            env["LC_ALL"] = LETTERS_LOCALE
        return env

    def program_for(self, mode, root, log):
        build = self.build
        if self.test == "log_test.cpp":
            # its log is the one beside the program
            return pathlib.Path(shutil.copyfile(self.program, root / self.program.name))
        if mode not in LOW_MODES + STOPPED_MODES:
            return self.program
        own = [obj for obj in build.runtime if obj not in build.host_layer and obj.stem != "places_windows"]
        return build.link([*self.objects, *own, *build.strict, build.strict_places, *build.start_files()],
                          build.out / ("%s_%s.exe" % (self.stem, mode)),
                          ["/LARGEADDRESSAWARE:NO"] * (mode in LOW_MODES) + STRICT_LINK, log=log)

    def start(self, program, mode, env, out_path, log):
        """Runs the program under Wine. Returns (the output, the standard error, the status or "timeout",
        what went wrong with the keys)."""
        command = [self.build.wine, str(program)] + output_checks.TEST_WORDS.get(self.test, [])
        before = tools.no_randomization if self.test in tools.FIXED_LAYOUT else None
        problems = []
        if mode in PRESSES:
            line, presses = PRESSES[mode]
            output, code, typed = tools.run_under_wine_terminal(command, log, out_path, line, presses, env=env, before_start=before)
            problems = ["Ctrl+C typed %d times, not %d" % (typed, presses)] * (typed != presses)
        else:
            output, code = tools.run_under_wine(command, log, out_path, env=env, timeout=600, preexec_fn=before)
        if self.test == "places_test.cpp":
            time.sleep(output_checks.PLACES_LATE.get(mode, 0))
        return output, pathlib.Path(str(out_path) + ".err").read_text(errors="replace"), code, problems


# ---------------------------------------------------------------------------
# The host layer's test

SETTINGS_TEST = "windows/settings_change_test.c"


def build_settings_change(build):
    obj = build.host_object(SETTINGS_TEST, ["-Iport/runtime/windows"])
    return build.link([obj, *build.host_layer, *build.start_files()], build.out / "settings_change_test.exe")


def run_settings_change(build, program):
    """The standalone test creates and removes its folder. It prints failures and a final count, without PASS lines."""
    part = tools.Part()
    part.programs = part.runs = 1
    folder = tools.windows_path(build.out / "settings change")
    output, code = tools.run_under_wine([build.wine, str(program), folder], part.log, build.out / "settings_change_test.out",
                                        env=build.env, timeout=600)
    summary = re.search(r"^the changes to the settings file: (\d+) checks, (\d+) failed\n?\Z", output, re.M)
    if summary:
        checks, failed = map(int, summary.groups())
        if failed <= checks:
            part.checks, part.passed = checks, checks - failed
    failures = [line for line in output.splitlines() if line.startswith("FAIL ")]
    name = "settings changes"
    if code != 0 or not part.checks or part.passed != part.checks or failures:
        part.failed = True
        part.wrong_runs.append(name)
    part.say("%s under Wine (exit %s): %d of %d checks pass" % (name, code, part.passed, part.checks))
    part.lines += failures
    if not part.checks:
        part.say("  FAIL missing or invalid final count")
    return part


class HostLayerTest:
    """Plain host C over the stand-in headers of windows/, linked with the host layer alone, and once more over a Windows
    as strict as its documents. Its folder's name has a space and letters outside ASCII, and so has every path in it."""

    PROGRAMS = (("host_layer_test", ""), ("host_layer_strict", ", over a Windows as strict as its documents"))

    def __init__(self, build):
        self.build, self.folder = build, build.out / ("host layer " + LETTERS)
        self.folder.mkdir()
        header_folder = "-Iport/runtime/windows"
        plain = build.host_object(tools.HOST_TEST, [header_folder], "host_layer_test")
        strict = build.host_object(tools.HOST_TEST, [header_folder, STRICT[1]], "host_layer_strict")
        build.link([plain, *build.host_layer, *build.start_files()], self.folder / "host_layer_test.exe")
        build.link([strict, *build.strict, *build.start_files()], self.folder / "host_layer_strict.exe", STRICT_LINK)
        library, define, entry, exports = HOST_TEST_LIBRARY
        build.link_dll(build.host_object(tools.HOST_TEST, [header_folder, define], pathlib.Path(library).stem),
                       self.folder / library, entry, exports, build.system)

    def parts(self):
        """the runs, as calls that each give a Part"""
        return [lambda one=one: self.run(*one) for one in self.PROGRAMS] + [self.run_message]

    def run(self, stem, shows):
        part, program, root = tools.Part(), self.folder / (stem + ".exe"), self.folder / ("root_" + stem)
        part.programs = 1
        root.mkdir()
        tools.make_kept_times(root, "host_layer_test")
        output, code = tools.run_under_wine([self.build.wine, str(program)], part.log, self.build.out / (stem + ".out"), timeout=600,
                                            env=dict(self.build.env, HALO2_PORT_ROOT="Z:" + str(root), LC_ALL=LETTERS_LOCALE))
        results = tools.Results()
        results.read(output)
        results.add([tools.host_stdout_check(output)])
        results.add(self.build.refusals(program, stem, part.log, LC_ALL=LETTERS_LOCALE))
        name = "the host layer's C and POSIX calls" + shows
        report_wine_run(part, name, code, results)
        part.judge(name, results, output, code)
        shutil.rmtree(root)
        return part

    def run_message(self):
        """The system's own message window, on a desktop of its own that has no display. Wine's explorer opens the
        desktop, and a batch file writes the output."""
        part, build, out_path = tools.Part(), self.build, self.build.out / "host_layer_message.out"
        batch = build.out / "host_layer_message.bat"
        # Pass the Cyrillic path through the environment to avoid relying on the batch file's code page.
        batch.write_bytes(('@echo off\r\n"%%PORT_TEST_PROGRAM%%" > "%s" 2>&1 < nul\r\n' % tools.windows_path(out_path)).encode())
        code = tools.run_under_wine(
            [build.wine, "explorer", "/desktop=port-runtime-%d,800x600,null" % os.getpid(), "cmd", "/c", tools.windows_path(batch)],
            part.log, build.out / "host_layer_message.wine", timeout=120,
            env=dict(build.env, HALO2_PORT_TEST_MODE="message", LC_ALL=LETTERS_LOCALE,
                     PORT_TEST_PROGRAM=tools.windows_path(self.folder / "host_layer_test.exe")))[1]
        output = out_path.read_text(errors="replace").replace("\r", "") if out_path.exists() else ""
        part.log.append(output)
        results = tools.Results()
        results.read(output)
        part.say("the system's own message window under Wine, on a desktop with no display (exit %s): %d of %d checks pass"
                 % (code, results.passed, results.count))
        part.lines += results.failures()
        # (the explorer's status is its own and says nothing of the program's)
        part.judge("the system's own message window", results, output, 0)
        return part


# ---------------------------------------------------------------------------

def run_all(args, lists):
    """Runs the Windows link checks and, with Wine, the selected runtime tests for test.py --windows.
    Returns 0 when no failure is reported, 1 on a failure, 2 when --family names nothing.
    lists is test.py, which supplies the runtime's Windows files and flags."""
    families = [one for one in FAMILIES if not args.family or args.family in (*one, one[1].replace("_test.cpp", ""))]
    with_host = not args.family or args.family in ("host layer", tools.HOST_TEST)
    with_start = not args.family or args.family in ("start-up", windows_start_tests.TEST)
    with_settings = not args.family or args.family in ("settings_change", SETTINGS_TEST, "host layer")
    if not families and not with_host and not with_start and not with_settings:
        print("no family %s; there are: %s, host layer, settings_change, start-up" % (
            args.family, ", ".join(test.replace("_test.cpp", "") for _, test in FAMILIES)))
        return 2
    whole, build = tools.Part(), None
    try:
        build = WindowsBuild(args, lists)
        check_names(build, whole)
        program, objects = link_namesakes(build, whole)
        check_guard(build, whole, objects)
        control = link_control(build)
        if not args.family:
            build_pc_check(whole, args.windows_dlls)
        settings = build_settings_change(build) if with_settings else None
        wine, why_not = build.probe.wine_ready() if args.wine else (None, "give --wine to run them")
        if wine:
            build.use_wine(wine)
            run_control(build, whole, control)
            run_namesakes(build, whole, program)
            if settings:
                whole.add(run_settings_change(build, settings))
            run_parts(build, whole, families, with_host, with_start)
            summarize(build, whole, args.family)
        else:
            whole.say("control and test: built, not run (%s)" % why_not)
            if settings:
                whole.say("settings changes: built, not run (%s)" % why_not)
    except tools.BuildFailed as failed:
        whole.say("windows: %s" % failed, True)
    text = "\n".join(whole.lines) + "\n"
    print(text, end="")
    if build:
        (build.out / "windows.log").write_text("\n".join(build.log + whole.log))
        (build.out / "summary.txt").write_text(text)
    return 1 if whole.failed else 0


def build_pc_check(whole, windows_dlls):
    """Builds check-pc.exe (pc_check.py) with the network's Windows part and the runtime.
    pc_check_test.py builds and runs its own copy."""
    folder = pc_check.OUT / "suite"
    try:
        pc_check.Builder("msvcrt", folder, windows_dlls).program()
        whole.say("the check of the PC, %s: builds" % pc_check.PROGRAM)
    except RuntimeError as error:
        whole.say("the check of the PC, %s: %s" % (pc_check.PROGRAM, error), True)


def run_parts(build, whole, families, with_host, with_start):
    """Builds the initial test programs in sequence and runs tests in parallel.
    Each family can start as soon as its program is built. The startup tests
    wait for all their initial programs. Some runs link another program.
    The report lists the results in the order the tests were submitted."""
    family_pool = concurrent.futures.ThreadPoolExecutor(4)
    host_pool = concurrent.futures.ThreadPoolExecutor(3)
    pool_at_start = concurrent.futures.ThreadPoolExecutor(4)
    going = []
    for family, test in families:
        try:
            going.append(family_pool.submit(FamilyTest(build, family, test).run))
        except tools.BuildFailed as failed:
            whole.say("%s: %s" % (family, failed), True)
    try:
        going += [host_pool.submit(part) for part in (HostLayerTest(build).parts() if with_host else ())]
    except tools.BuildFailed as failed:
        whole.say("the host layer: %s" % failed, True)
    programs = windows_start_tests.programs(build, whole) if with_start else []
    starts = [pool_at_start.submit(program.run) for program in programs]
    for one in going + starts:
        whole.add(one.result())
    if with_start:
        whole.say(windows_start_tests.summary([one.result() for one in starts]))


def summarize(build, whole, family):
    """the last line: the runtime's own calls that pass every check of every program (a run can fail with every check
    it made passing, by its status or by ending early, so the wrong runs are counted apart)"""
    if family:
        return
    exported = sorted(call_sizes(build.runtime, True, "_"))
    passing = [name for name in exported if name in whole.good - whole.bad]
    left = [name for name in exported if name not in passing]
    whole.say("on Windows (%s.dll): %d test programs under Wine (%d runs%s), %d of %d checks pass; the runtime's Windows objects "
              "export %d calls, %d pass every check there%s"
              % (build.library, whole.programs, whole.runs, ", %d of them wrong: %s" % (
                  len(whole.wrong_runs), "; ".join(whole.wrong_runs)) if whole.wrong_runs else "",
                 whole.passed, whole.checks, len(exported), len(passing),
                 "; not passing or not run: " + ", ".join(left) if left else ""))
