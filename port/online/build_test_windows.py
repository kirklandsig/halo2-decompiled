"""Build the offline, native networking, Windows host and network card tests for build_test.py --windows.
Start at windows(). It calls the methods of WindowsBuild to compile the files,
check names, build import libraries, link the tests and optionally run them.

Compile the game files for the probe's msvc target. Compile the host files
as port/link.py does, retrying with the runtime's stand-in headers if a
C or POSIX header is missing.

lld-link links the tests with the runtime's host layer and Windows start-up.
The import libraries come from the exports of 32-bit Windows DLLs
(--windows-dlls, by default Wine's). The stand-in sound DLL goes beside
the tests.

Check the link map of each test executable. The game and the system DLLs
must share at least one stdcall name. The port's own object must supply
each shared name and the executable must not import it.

With --wine, run the tests if the Wine prefix needs no update (wine_ready).
This script neither starts nor stops Wine services.
"""
import argparse
import os
import re
import subprocess

from build_test import (
    CARDS_TEST, CARDS_WRAPS, HERE, HOST_SOURCES, NATIVE_FLAG, NATIVE_GAME_SIDE, NATIVE_SOURCES,
    NATIVE_TEST_HOST, PORT_HOST_SOURCES, SERVER_SOURCE, TEST_CLOCK,
    cards_runs, name_rule, without_settings)

# A separate test for Windows socket, network adapter and headset behaviour that Wine misses.
WINDOWS_TEST_SOURCE = "online_windows_test.c"
# the test's stand-in for the system's multimedia library, a DLL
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
    # the sound device's output's pause and restart
    "waveOutPause": "_port_test_wave_out_pause@4", "waveOutRestart": "_port_test_wave_out_restart@4",
    # the test's own clock for the streams
    "stand_in_clock": "stand_in_clock", "stand_in_go_on": "stand_in_go_on",
}
# how long a test may run under Wine before the port's start-up ends it
WINDOWS_SECONDS = 600

# Names that missing() checks for in port/probe.py before the build starts.
FROM_THE_PROBE = ("windows_tools", "windows_dll_dir", "WINDOWS_PORT_CC", "WINDOWS_HOST_HEADERS", "WINDOWS_START",
                  "WINDOWS_START_LIBRARY", "WINDOWS_START_CC", "WINDOWS_ENTRY", "WINDOWS_LINK_FLAGS",
                  "WINDOWS_DECORATED_LIBRARIES", "wine_ready")


class WindowsBuild:
    """A build's Windows part: the probe's tools, the folder of DLLs, the objects.
    Removes the files in the Windows output folder on creation.
    Call the methods in the order that windows() does. missing, compile, check_names and make_libraries
    each keep in the object what the later ones read."""

    def __init__(self, build):
        self.build, self.probe = build, build.probe
        self.folder = os.path.join(build.out, "windows")
        os.makedirs(self.folder, exist_ok=True)
        for name in os.listdir(self.folder):
            if os.path.isfile(os.path.join(self.folder, name)):
                os.remove(os.path.join(self.folder, name))
        self.library = build.args.windows_library
        self.built = {}

    def missing(self):
        """Find the Windows tools and DLL folder and check for startup code for the chosen C library.
        Call this before compiling. Return None on success or a message explaining what is missing."""
        lacks = [n for n in FROM_THE_PROBE if not hasattr(self.probe, n)] if self.probe else ["port/probe.py"]
        if lacks:
            return "this tree's probe lacks %s; no Windows build here" % ", ".join(lacks)
        self.tools = self.probe.windows_tools()
        self.dll_dir = self.probe.windows_dll_dir(argparse.Namespace(windows_dlls=self.build.args.windows_dlls))
        if not self.tools or not self.dll_dir:
            return ("needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit Windows DLLs "
                    "(--windows-dlls)")
        if self.library not in self.probe.WINDOWS_START_LIBRARY:
            return "no start-up part for %s.dll (%s)" % (self.library, ", ".join(sorted(self.probe.WINDOWS_START_LIBRARY)))
        return None

    # ---- the objects

    def compile_host_file(self, src):
        """Compile one host C file as the Windows build does. Return True on success.
        Try the compiler's own headers first. If the compiler reports a missing
        header, retry with the runtime's stand-in headers on the include path."""
        obj = os.path.join(self.folder, src[:-2] + ".obj")
        cc = [c for c in self.probe.WINDOWS_PORT_CC if c != "-w"] + ["-Wall", "-Wextra", NATIVE_FLAG]
        rest = ["-c", os.path.join(HERE, src), "-o", obj]
        p, how = self.build.quiet(cc + rest), "the compiler's own headers"
        if p.returncode and re.search(r"'[\w./]+' file not found", p.stderr):
            p, how = self.build.quiet(
                cc + ["-I" + self.probe.WINDOWS_HOST_HEADERS] + rest), "over " + self.probe.WINDOWS_HOST_HEADERS
        success = self.build.report_step("compile %s (Windows host, %s)" % (src, how), p)
        self.built[src] = obj
        return success

    def compile_runtime(self):
        """Compile the C and POSIX host layer and the port's Windows start-up."""
        layer = [("host layer, " + name, "port/runtime/" + name)
                 for name in self.probe.load_runtime_test().WINDOWS_HOST_LAYER]
        for key, src in layer + [("start", self.probe.WINDOWS_START),
                                 ("start, " + self.library, self.probe.WINDOWS_START_LIBRARY[self.library])]:
            self.built[key] = os.path.join(self.folder, "runtime_" + os.path.basename(src)[:-2] + ".obj")
            if not self.build.step("compile %s (the runtime's %s)" % (src, key),
                                   self.probe.WINDOWS_START_CC + ["-c", src, "-o", self.built[key]]):
                return False
        self.host_layer = [self.built[key] for key, _ in layer]
        self.start = [self.built["start"], self.built["start, " + self.library]]
        if self.library == "ucrtbase":
            # The host layer calls _vsnprintf. ucrtbase.dll lacks it, so
            # link the compiler runtime that supplies it (port/runtime/windows_tests.py).
            obj = os.path.join(self.folder, "compat_msvc_runtime.obj")
            cmd = self.probe.windows_runtime_command(argparse.Namespace(compat="port/compat"), obj)
            if not self.build.step("compile the compiler layer's runtime", [str(c) for c in cmd]):
                return False
            self.start.append(obj)
        return True

    def compile(self):
        game = self.build.compile_game_side(NATIVE_SOURCES, self.folder, ".obj", " (msvc target)")
        if game is None:
            return False
        self.built.update(game)
        if not all(self.compile_host_file(src)
                   for src in HOST_SOURCES + (SERVER_SOURCE, WINDOWS_TEST_SOURCE, CARDS_TEST + ".c")):
            return False
        self.game_side = [self.built[src] for src in ("online_offline.cpp",) + NATIVE_GAME_SIDE]
        self.host_side = [self.built[src] for src in HOST_SOURCES]
        return self.compile_runtime()

    # ---- the names

    def names(self, obj, defined):
        """The names an object defines, or refers to."""
        nm = subprocess.run([self.tools["nm"], obj], capture_output=True, text=True, env=self.build.env)
        lines = [line.split() for line in nm.stdout.splitlines()]
        if defined:
            return [parts[2] for parts in lines if len(parts) == 3 and parts[1] in "TDBR"]
        return [parts[1] for parts in lines if len(parts) == 2 and parts[0] == "U"]

    def check_names(self):
        """Return True if the objects in HOST_SOURCES, the sound server and the Windows host test
        have no references to stdcall names that the game defines. Save each game name's argument
        byte count and defining object for the link checks."""
        self.own, self.owner = {}, {}
        for obj in self.game_side:
            for name in self.names(obj, True):
                m = re.match(r"^_(\w+)@(\d+)$", name)
                if m:
                    self.own[m.group(1)] = int(m.group(2))
                    self.owner[name] = os.path.basename(obj)
        refers = {src: sorted(set(self.names(self.built[src], False)))
                  for src in HOST_SOURCES + (SERVER_SOURCE, WINDOWS_TEST_SOURCE)}
        return name_rule(self.folder, self.own, refers, ("Windows host objects", "windows/host-names.txt"))

    # ---- the import libraries

    def import_library(self, name, decorated):
        """Build an import library from the DLL's exports. decorated maps
        names to argument byte counts for the @N suffix in the library.
        Return (library path or None, set of original export names)."""
        dll = os.path.join(self.dll_dir, name + ".dll")
        if not os.path.exists(dll):
            return None, set()
        listed = subprocess.run([self.tools["readobj"], "--coff-exports", dll], capture_output=True, text=True, env=self.build.env)
        exports = re.findall(r"^\s*Name: (\S+)$", listed.stdout, re.M)
        definition, lib = os.path.join(self.folder, name + ".def"), os.path.join(self.folder, name + ".lib")
        with open(definition, "w") as f:
            f.write("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(
                ("%s@%d" % (e, decorated[e])) if e in decorated else e for e in exports)))
        p = self.build.quiet([self.tools["dlltool"], "-m", "i386", "-k", "-d", definition, "-l", lib, "-D", name + ".dll"])
        return (lib if p.returncode == 0 else None), set(exports)

    def make_libraries(self):
        """Build the import libraries. For system DLLs, take argument byte
        counts from game definitions and host imports. Save the names shared
        by the game and system DLLs for check_map()."""
        decorated = dict(self.own)
        for obj in self.host_side + self.host_layer + [self.built[SERVER_SOURCE]] + self.start:
            for name in self.names(obj, False):
                m = re.match(r"^__imp__(\w+)@(\d+)$", name)
                if m:
                    decorated[m.group(1)] = int(m.group(2))
        self.libraries, self.namesakes = [], set()
        for name in (self.library,) + tuple(self.probe.WINDOWS_DECORATED_LIBRARIES):
            system = name != self.library
            lib, exports = self.import_library(name, decorated if system else {})
            if not lib:
                print("windows: no import library for %s.dll" % name)
                return False
            self.libraries.append(lib)
            if system:
                self.namesakes |= set(self.own) & exports
        return True

    # ---- the programs

    def link(self, name, objects, extra):
        image = os.path.join(self.folder, name)
        cmd = [self.tools["lld"]] + list(self.probe.WINDOWS_LINK_FLAGS) + ["/MAP:" + image[:-4] + ".map", "/OUT:" + image] + \
            list(extra) + objects + self.libraries
        return self.build.step("link " + name, cmd) and os.path.exists(image)

    def check_map(self, program):
        """The link map: every stdcall name the game side shares with a system DLL is defined
        by the port's own object, and the image imports none of them. Expect at least one."""
        defined_by, imports = {}, set()
        with open(os.path.join(self.folder, program[:-4] + ".map"), errors="replace") as f:
            for line in f:
                parts = line.split()
                if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]):
                    defined_by.setdefault(parts[1], parts[-1])
                    if parts[1].startswith("__imp__"):
                        imports.add(parts[1])
        symbol = {n: "_%s@%d" % (n, self.own[n]) for n in self.namesakes}
        wrong = sorted(n for n in self.namesakes
                       if os.path.basename(defined_by.get(symbol[n], "?").split(":")[-1]) != self.owner[symbol[n]])
        pulled = sorted(n for n in self.namesakes if "__imp_" + symbol[n] in imports)
        print("%s: %d of %d names the game side shares with a system DLL (%s) are defined by the port's own "
              "object%s; imported: %s" % (program, len(self.namesakes) - len(wrong), len(self.namesakes),
                                         ", ".join(sorted(self.namesakes)), " (not: %s)" % ", ".join(wrong) if wrong else "",
                                         ", ".join(pulled) or "none"))
        return not wrong and not pulled and bool(self.namesakes)

    def link_all(self):
        """Link the sound DLL and the test programs. Return a pair of a success flag and a list of executable names.
        The flag is true if every link and every executable's map check succeeds.
        The list includes each executable that links, even if its map check fails."""
        built = self.built
        # the test's sound library: its own copy of the host layer, no entry point
        exports = ["/EXPORT:%s=%s" % pair for pair in sorted(WINDOWS_WAVE_EXPORTS.items())]
        good = self.link(WINDOWS_WAVE_LIBRARY, [built[SERVER_SOURCE]] + self.host_layer, ["/DLL", "/NOENTRY"] + exports)
        port = [built[src] for src in PORT_HOST_SOURCES] + self.host_layer + self.game_side
        linked = []
        for name, objects, wraps in (("online_offline_test.exe", [built["online_offline_test.cpp"]], []),
                                     ("online_native_test.exe", [built[NATIVE_TEST_HOST], built["online_native_test.cpp"]],
                                      ["/WRAP:" + TEST_CLOCK]),
                                     ("online_windows_test.exe", [built[WINDOWS_TEST_SOURCE]], []),
                                     (CARDS_TEST + ".exe", [built[CARDS_TEST + ".c"]], ["/WRAP:" + w for w in CARDS_WRAPS])):
            if self.link(name, port + objects + self.start, ["/ENTRY:" + self.probe.WINDOWS_ENTRY] + wraps):
                linked.append(name)
                good = self.check_map(name) and good
            else:
                good = False
        return good, linked

    def start_program(self, wine, program, words=(), settings=()):
        """A program under Wine: its exit status and all it wrote. With the test's root,
        the stand-in sound library by its name, and the start-up's own time limit, so a
        test that hangs ends itself and no Wine process is ever stopped from here."""
        env = dict(without_settings(self.build.env), **dict(settings))
        env.update(WINEDEBUG="-all", PORT_ONLINE_HEADSET_LIBRARY=WINDOWS_WAVE_LIBRARY, HALO2_PORT_WINDOWS_SECONDS=str(WINDOWS_SECONDS))
        # output in files, not pipes: Wine's own services may outlive the
        # program and would keep a pipe open
        paths = [os.path.join(self.folder, program[:-4] + end) for end in (".out", ".err")]
        with open(paths[0], "wb") as o, open(paths[1], "wb") as e:
            code = subprocess.run([wine, os.path.join(self.folder, program), *words], cwd=self.folder, env=env,
                                  stdin=subprocess.DEVNULL, stdout=o, stderr=e).returncode
        text = "".join(open(path, errors="replace").read().replace("\r", "") for path in paths)
        self.build.log.append("$ wine %s\n%s" % (" ".join((program,) + tuple(words)), text))
        return code, text

    def run(self, wine, program):
        """A test under Wine: whether it succeeds."""
        if program == CARDS_TEST + ".exe":
            return cards_runs(lambda words, settings: self.start_program(wine, program, words, settings))
        code, text = self.start_program(wine, program)
        print("run %s under Wine: exit %d" % (program, code))
        if text.strip():
            print(text.strip()[-4000:])
        return code == 0


def windows(build):
    """Builds the programs and, with --wine, runs them. The exit status: 0; 1 for
    a failure, 2 when nothing can be built here, 3 when Wine is not ready."""
    this = WindowsBuild(build)
    why_not = this.missing()
    if why_not:
        print("windows: " + why_not)
        return 2
    if not this.compile():
        return 1
    good = this.check_names()
    if not this.make_libraries():
        return 1
    right, linked = this.link_all()
    good = good and right
    if not build.args.wine:
        print("windows: built and linked, not run (give --wine)")
        return 0 if good else 1
    wine, why_not = this.probe.wine_ready()
    if not wine:
        print("windows: built and linked, not run under Wine: %s" % why_not)
        return 3 if good else 1
    for program in linked:
        good = this.run(wine, program) and good
    return 0 if good else 1
