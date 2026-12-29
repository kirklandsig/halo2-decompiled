#!/usr/bin/env python3
"""port/link/library_windows_test.py: port/library's own tests on a Windows build.

Start at build_and_run. Tree builds what every program shares. Family builds one family's program and links
it for each C library DLL. run_programs runs the programs under Wine. The probe, below, is port/probe.py,
which has the commands for Windows. The compiler layer is port/compat.

port/library/test.py builds the library's four families (the movie decoder's calls, the compression, the
network page allocator and the physics start-up loader) and their fixtures for the Linux host and runs
them. This script builds the same files as Windows programs and runs the same checks under Wine, so a
file of the library that has a Windows form of its own (port/library/startup.c) is held
to the same cases on both builds:

- the library's C files with the probe's command for the port's C files on Windows (WINDOWS_PORT_CC),
  with the compiler's own headers. A file that does not compile with those is built over the runtime's
  stand-in headers. The Windows link tries the two in the same order. Warnings are on and treated as
  errors as port/library/test.py has them;
- each fixture (port/library/<family>_test.cpp) and the game files it calls as game objects for the msvc
  target (the probe's command); the lists of files are port/library/test.py's own (its SOURCES and
  CALLERS tables; the support files and the loader's units are copied below from its two measure
  functions and must follow them);
- the compiler layer's runtime, the runtime's host layer (host_windows*.c) and the port's Windows start-up
  with the part for the C library DLL;
- the library's, the runtime's and the compiler layer's C commands with the port's floating point, as
  port/link.py's Windows step builds them (its with_host_fp: -msse2 -mfpmath=sse unless a
  command names its own; --host-fp folder keeps each owner's command as it is). The start-up is the
  probe's own build (windows_start_objects), whose files compile to the same instructions either way;
- import libraries made from the export lists of a folder of 32-bit Windows DLLs, and lld-link with the
  probe's flags; once for each C library DLL (msvcrt, ucrtbase).

Three things differ from the Linux build, each for the object format's sake:

- The Linux link drops every section nothing reaches and then has no name missing. lld-link drops them
  too (/OPT:REF) but reports a name that only dropped code uses, so the link allows missing names
  (/FORCE:UNRESOLVED, as the whole game's Windows link does). A missing name stands at address zero: a
  check that reached one would stop with the start-up's crash report and fail its family.
- A name both a library file and a fixture's file define (the page allocator's table of virtual
  functions, which the game's file emits weak on Linux) is the library's: the link keeps the first
  definition (/FORCE:MULTIPLE), the library's objects come first, and any other pair fails the family.
- The page fixture counts the calls of the game's scalar delete:
  port/library/test.py links it with the linker's --wrap of that name, which lld-link has no form of for
  a Microsoft name. So the link's copies of the objects are renamed to the same effect
  (Family.wrap_calls): each object that calls the name calls the fixture's observer, and the observer's call of
  the real one calls the name. LLVM's object copier does it, from the package the Windows link's other
  tools come from, or else the system's: that one reads a Windows object on some systems and not on
  others.

The movie, compression and page allocator fixtures print one line for each check and DONE at the end:
a family passes when its program ends with status 0, DONE is its last line and no line says FAIL. The
loader's cases come from port/library/startup_test.py's measure(), which starts the program it is given
with one argument and an environment of its own. It is given a small launcher (written beside the
program) that starts the Windows program under Wine: the two folder and file variables the cases set
become Windows paths (drive Z: is the host's root under Wine), the program's error text goes through a
file (a Windows program's text ends its lines with a carriage return and a line feed; the launcher takes
the carriage returns out, so the cases compare the same bytes as on Linux), and the program's exit
status is the launcher's. Each case makes its own executable file from made-up bytes; no case reads a
real one unless HALO2_PORT_XBE names it, and then only pass or fail is reported, as on Linux.

The script never starts Wine in a prefix that would be updated first and never stops a Wine process: a
program or launcher that is stopped at its time limit leaves the Windows program to end by itself (each
ends in well under a second of its own time).

Products and the log go under build/port/library-windows/. Exit status 0 when every check passed for
every family and C library DLL asked for, 1 when a build or a check failed, 2 when the tools, the DLL
folder or Wine are missing (--build-only needs no Wine: it builds and links, and runs nothing).
"""
import argparse
import concurrent.futures
import importlib.util
import os
import re
import runpy
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path += [str(ROOT / "port"), str(ROOT / "tools")]
import source_tree  # noqa: E402  (tools/source_tree.py)
import test_programs  # noqa: E402  (port/test_programs.py)
import test_settings  # noqa: E402  (port/test_settings.py)
from linker.commands import with_host_fp  # noqa: E402
from linker.common import find_tool  # noqa: E402
OUT = ROOT / "build" / "port" / "library-windows"
LIBRARY = "port/library"
# What a fixture's link needs besides the library's files and the game's callers, as (kind, file). "game" is a
# file under src/, "runtime" a file of port/runtime's Windows list. Keep the lists in step with measure() and
# measure_startup() in port/library/test.py. The movie's list there also has code_memory and places_linux, which
# this one leaves out. The compiler layer's runtime and the host layer are in every Windows link here.
DISC = (("runtime", "disc_files"), ("runtime", "disc_image"))      # the player's copy, a folder or the disc's image
SUPPORT = {"movie": (("runtime", "memory"), ("runtime", "errors"), *DISC),
           "compression": (("game", "loop_allocator"), ("game", "loop_allocator_zlib"), ("runtime", "clock_threads"),
                           ("runtime", "game_waits")),
           "pages": (),
           "startup": DISC}
# {family: (the game file left out of the link, the library's file built in its place)}. The factory includes
# the game file, because the page allocator's holder is private to it. Linux does the same.
FACTORY = {"pages": ("network_memory_initialize", "pages_test_factory")}
# the loader's family: its one file and the game files its fixture needs (measure_startup's list)
STARTUP_SOURCES = ("startup",)
STARTUP_UNITS = ("physlib_solver_operation_writers", "physlib_solver_startup_values", "physlib_solver_startup", "physlib_iterative_constraint_solver", "physlib_system_time")
# {family: (the name of a call its fixture watches, the observer, the observer's name for the real one)}, as
# a Windows object names them. None stands for MICROSOFT_SCALAR_DELETE of port/library/test.py, the game's
# scalar delete. Family.wrap_calls uses these, and the head of this file has the reason.
WRAPPED = {"pages": (None, "_observe_page_delete", "_real_page_delete")}
# the object copiers Family.copier tries, in this order (link.py's find_tool: also by a versioned name)
COPIERS = ("llvm-objcopy", "objcopy")
# the library's files are held to the warnings port/library/test.py holds them to on Linux
STRICT = ["-Wall", "-Wextra", "-Werror"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
# the loader fixture's call that ends a failed run, and the older C library DLL's call of the same kind
FIXTURE_END = ("__Exit", "__exit")
RUN_SECONDS = 90
RUNS_AT_ONCE = 4            # programs, each of which waits for Wine most of its time
# the one setting of the caller's these tests take: a player's executable, named for the loader's last case, which
# is read there alone
KEPT_SETTING = "HALO2_PORT_XBE"
# names a Windows object gives the compiler's own constants (a string's bytes, a number's), which an ELF
# object keeps private: they are not names the file defines for the game
COMPILER_CONSTANTS = ("??_C@", "__real@", "__xmm@", "__ymm@")

LAUNCHER = """#!/bin/sh
# generated by port/link/library_windows_test.py: starts the Windows fixture under Wine for one case of
# port/library/startup_test.py. A host path becomes a Windows path on drive Z:, the error text goes
# through a file and loses its carriage returns, and the exit status is the program's.
wine=@WINE@
program=@PROGRAM@
windows_path() {
    case "$1" in
        /*) printf 'Z:%s' "$1" | tr / '\\\\' ;;
        *) printf '%s' "$1" ;;
    esac
}
if [ -n "${HALO2_PORT_XBE-}" ]; then
    HALO2_PORT_XBE=$(windows_path "$HALO2_PORT_XBE")
    export HALO2_PORT_XBE
fi
if [ -n "${HALO2_PORT_DRIVE_D-}" ]; then
    HALO2_PORT_DRIVE_D=$(windows_path "$HALO2_PORT_DRIVE_D")
    export HALO2_PORT_DRIVE_D
fi
errors=$(mktemp @ERRORS@.XXXXXX) || exit 97
WINEDEBUG=-all "$wine" "$program" "$@" > /dev/null 2> "$errors" < /dev/null
status=$?
tr -d '\\r' < "$errors" >&2
rm -f "$errors"
exit $status
"""


def load(name, path):
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def windows_path(path):
    """A host path as Wine's drive Z: names it."""
    return "Z:" + str(path).replace("/", "\\")


class NotBuilt(Exception):
    """why a family's program is not built"""


class NoCopier(NotBuilt):
    """a tool or a C library DLL is missing, not a check failed: exit status 2"""


class Commands:
    """The compilers' commands, each from the program that owns it, and the log of what was run.
    game, library and runtime are the commands for the game's, the library's and the runtime's files, without a file.
    library_over_stand_ins is library with the runtime's stand-in headers. layer(obj) gives the whole command that
    builds the compiler layer's runtime as obj."""

    def __init__(self, probe, runtime_test, host_fp):
        self.log = []
        settings = argparse.Namespace(compiler="clang", cc="fastcall", std="gnu++11", target="msvc",
                                      compat="port/compat", platform="port/platform", host_dirs=[], game_build=True)
        self.game = [c for c in probe.command(settings, "-", OUT)[:-1] if c != "-fsyntax-only"] + ["-O1"] + SECTIONS
        self.library = with_host_fp([c for c in probe.WINDOWS_PORT_CC if c != "-w"], host_fp) + STRICT + SECTIONS
        self.library_over_stand_ins = self.library + ["-I" + probe.WINDOWS_HOST_HEADERS]
        self.runtime = with_host_fp(list(runtime_test.WINDOWS_CC), host_fp) + SECTIONS
        self.layer = lambda obj: with_host_fp(probe.windows_runtime_command(argparse.Namespace(compat="port/compat"), obj), host_fp)

    def run(self, command, **more):
        p = subprocess.run([str(word) for word in command], cwd=ROOT, env=dict(os.environ, LC_ALL="C", LANG="C"),
                           capture_output=True, text=True, errors="replace", **more)
        self.log.append("$ " + " ".join(str(word) for word in command) + "\n" + p.stdout + p.stderr)
        return p

    def compiled(self, file, *commands):
        """Compile a file with the first of commands that accepts it. Return (the object, the command that built it).
        Raise NotBuilt if none does."""
        obj = OUT / (Path(file).stem + ".obj")
        for command in commands:
            p = self.run(command + ["-c", file, "-o", obj])
            if p.returncode == 0:
                return obj, command
        raise NotBuilt("%s does not compile for Windows:\n%s" % (file, p.stderr.strip()[-3000:]))


class Family:
    """One family's program: the library's objects (own), the fixture, the game files it calls (callers) and what else its link
    needs (more). how: the words on how it was built."""

    def __init__(self, tree, name):
        self.tree, self.name, self.how = tree, name, []
        self.compile_library()
        self.compile_callers()
        self.compile_fixture()
        # of a name defined twice the link keeps the first definition: the library's
        self.objects = self.own + [self.fixture] + self.callers + self.more + tree.shared
        if name in WRAPPED:
            self.wrap_calls()

    def compile_library(self):
        commands, self.own = self.tree.commands, []
        for n in STARTUP_SOURCES if self.name == "startup" else self.tree.library_test.SOURCES[self.name]:
            obj, used = commands.compiled("%s/%s.c" % (LIBRARY, n), commands.library, commands.library_over_stand_ins)
            self.own.append(obj)
            self.how.append("%s.c %s" % (n, "with the compiler's own headers" if used is commands.library else
                                         "over the runtime's stand-in headers"))

    def compile_callers(self):
        """Compile the game files that call the library, and check the names between the two as port/library/test.py does.
        Raise NotBuilt unless the game files name everything that the library's files define, and leave exactly
        IMPORT_COUNTS of those names for the library to define. The startup family has no such check."""
        tree = self.tree
        self.callers = [tree.game_object(n) for n in (STARTUP_UNITS if self.name == "startup" else tree.library_test.CALLERS[self.name])]
        if self.name == "startup":
            return
        together = lambda objects, flag: set().union(*(tree.names(obj, flag) for obj in objects))
        defined = set(n for n in together(self.own, "--defined-only") if not n.startswith(COMPILER_CONSTANTS))
        asked, count = together(self.callers, "--undefined-only"), tree.library_test.IMPORT_COUNTS[self.name]
        unknown = defined - asked - together(self.callers, "--defined-only")
        if unknown or len(defined & asked) != count:
            raise NotBuilt("the names do not pair: %s defined by the library's files and named by no game file; %d asked for by "
                           "the game files (expected %d)" % (sorted(unknown) or "none", len(defined & asked), count))
        self.how.append("%d names the game files ask for" % count)

    def compile_fixture(self):
        """Compile the fixture and the files of SUPPORT that its link needs.
        For a family in FACTORY, also build the factory and take the game file it includes out of the callers."""
        commands = self.tree.commands
        self.fixture, _ = commands.compiled("%s/%s_test.cpp" % (LIBRARY, self.name), commands.game)
        self.more = [self.tree.game_object(n) if kind == "game" else commands.compiled("port/runtime/%s.c" % n, commands.runtime)[0]
                     for kind, n in SUPPORT[self.name]]
        if self.name in FACTORY:
            leave, factory = FACTORY[self.name]
            self.callers = [obj for obj in self.callers if obj.stem != leave]
            self.more.append(commands.compiled("%s/%s.cpp" % (LIBRARY, factory), commands.game)[0])

    def wrap_calls(self):
        """Send the calls that the fixture watches (WRAPPED) to its observer, as the Linux link's --wrap does.
        Renamed copies take the place of the objects in self.objects and self.own. In each object that calls the name and
        does not define it, the fixture apart, the call goes to the fixture's observer. In the fixture, the observer's call
        of the real one goes to the name. The fixture's own calls stay the real one's.
        Raise NotBuilt if no object calls the name or a copy cannot be made."""
        tree, (name, observer, real) = self.tree, WRAPPED[self.name]
        name = name or getattr(tree.library_test, "MICROSOFT_SCALAR_DELETE", None)
        if not name:
            raise NotBuilt("port/library/test.py names no scalar delete for the fixture to watch")
        tool, wrapped, callers = self.copier(name, real), [], []
        for obj in self.objects:
            change = (real, name) if obj == self.fixture else (name, observer) if \
                name in tree.names(obj, "--undefined-only") and name not in tree.names(obj, "--defined-only") else None
            if change is None:
                wrapped.append(obj)
                continue
            if obj != self.fixture:
                callers.append(obj.stem)
            copy = OUT / ("%s_wrapped.obj" % obj.stem)
            p = tree.commands.run([tool, "--redefine-sym", "%s=%s" % change, obj, copy])
            if p.returncode or not copy.exists():
                raise NotBuilt("%s renamed no name in %s: %s" % (tool, obj.name, p.stderr.strip()[-300:]))
            wrapped.append(copy)
        if not callers:
            raise NotBuilt("no object of the family calls %s, which its fixture watches" % name)
        self.objects, self.own = wrapped, wrapped[:len(self.own)]
        self.how.append("%s wrapped for the fixture in %d objects (%s) with %s, as the Linux link's --wrap" % (
            name, len(callers), ", ".join(callers), os.path.basename(tool)))

    def copier(self, name, real):
        """The first of COPIERS that can rename a name in the fixture's object: some systems' own cannot."""
        trial, refused = OUT / ("%s_trial.obj" % self.fixture.stem), []
        for candidate in COPIERS:
            tool = find_tool(candidate)
            if not tool:
                refused.append("%s is not installed" % candidate)
                continue
            trial.unlink(missing_ok=True)
            p = self.tree.commands.run([tool, "--redefine-sym", "%s=%s" % (real, name), self.fixture, trial])
            asked = self.tree.names(trial, "--undefined-only") if p.returncode == 0 and trial.exists() else set()
            trial.unlink(missing_ok=True)
            if name in asked and real not in asked:
                return tool
            refused.append("%s: %s" % (tool, p.stderr.strip()[-300:] or "the copy still calls %s" % real))
        raise NoCopier("no object copier here can rename a name in a Windows object (%s); llvm-objcopy can, from the package the "
                       "Windows link's other tools come from (llvm on Debian and Ubuntu)" % "; ".join(refused))

    def link(self):
        """{C library: the program}"""
        tree = self.tree
        system = tree.probe.windows_decorated_libraries(tree.tools, tree.dlls, OUT, tree.commands.run,
                                                        self.objects + list(tree.start.values()))[0]
        return dict((library, self.link_with(library, system)) for library in tree.libraries)

    def link_with(self, library, system):
        """Link the program for one C library DLL and return its path.
        If a name is defined twice, link again and keep the first definition. Only one of the library's files and
        one other file may share a name. Raise NotBuilt for any other pair, or if the linker makes no program."""
        tree, image = self.tree, OUT / ("%s_test-%s.exe" % (self.name, library))
        import_library, exported = tree.c_libraries[library][:2]
        # the loader's fixture ends a failed run with C99's _Exit, which the older C library DLL does not export: there the name
        # is given that DLL's own call of the same kind
        flags = ["/OPT:REF", "/FORCE:UNRESOLVED"] + (["/ALTERNATENAME:%s=%s" % FIXTURE_END] if FIXTURE_END[0] not in exported and
                                                     FIXTURE_END[1] in exported else [])

        def linked(*more):
            image.unlink(missing_ok=True)
            p = tree.commands.run([tree.tools["lld"]] + list(tree.probe.WINDOWS_LINK_FLAGS) + flags + list(more) + [
                "/ENTRY:" + tree.probe.WINDOWS_ENTRY, "/MAP:%s" % image.with_suffix(".map"), "/OUT:%s" % image] + self.objects +
                [tree.start["start"], tree.start[library], import_library] + system)
            return p.stdout + p.stderr
        text = linked()
        twice = dict((name, set(os.path.basename(path) for path in re.findall(r">>> defined at (\S+)", places)))
                     for name, places in re.findall(r"duplicate symbol: (\S+)\n((?:>>> .*\n?)*)", text))
        if twice:
            own = set(obj.name for obj in self.own)
            if any(len(files) != 2 or len(files & own) != 1 for files in twice.values()):
                raise NotBuilt("(%s) names defined twice, and not by one library file and one other: %s" % (
                    library, "; ".join("%s in %s" % (n, ", ".join(sorted(files))) for n, files in sorted(twice.items()))))
            text = linked("/FORCE:MULTIPLE")
        if not image.exists():
            raise NotBuilt("(%s) the test does not link:\n%s" % (library, text.strip()[-3000:]))
        words = ["%d names only unreached code uses left missing" % len(set(re.findall(r"undefined symbol: (.*)", text)))] + \
            ["the library's definition kept of %s" % ", ".join(sorted(twice))] * bool(twice)
        self.how += [line for line in words if line not in self.how]
        return image


class Tree:
    """What every family's build takes: the port's programs that own its commands and lists, the tools, the C libraries asked for,
    and the objects every link has (shared: the compiler layer's runtime and the runtime's host layer; start: the start-up)."""

    def __init__(self, probe, library_test, args, tools, dlls):
        self.probe, self.library_test, self.tools, self.dlls = probe, library_test, tools, dlls
        runtime_test = load("port_runtime_test", ROOT / "port" / "runtime" / "test.py")
        self.commands = commands = Commands(probe, runtime_test, args.host_fp)
        self.libraries = args.windows_library or list(probe.WINDOWS_C_LIBRARIES)
        self.c_libraries = probe.windows_import_libraries(tools, dlls, OUT, commands.run)
        missing = [library for library in self.libraries if library not in self.c_libraries]
        if missing:
            raise NoCopier("no %s.dll in %s" % (missing[0], dlls))
        layer = OUT / "msvc_runtime.obj"
        p = commands.run(commands.layer(layer))
        if p.returncode:
            raise NotBuilt("the compiler layer's msvc_runtime.c does not compile for Windows:\n%s" % p.stderr.strip()[-3000:])
        self.shared = [layer] + [commands.compiled("port/runtime/" + name, commands.runtime)[0]
                                 for name in runtime_test.WINDOWS_HOST_LAYER]
        self.start, bad = probe.windows_start_objects(OUT, commands.run)
        if not self.start:
            raise NotBuilt("the start-up's %s does not compile" % bad)

    def game_object(self, name):
        return self.commands.compiled(source_tree.path_of(name + ".cpp"), self.commands.game)[0]

    def names(self, obj, flag):
        p = self.commands.run([self.tools["nm"], "-g", flag, "-P", obj])
        return set(line.split()[0] for line in p.stdout.splitlines() if line.split())


def run_startup(wine, library, image):
    """Run port/library/startup_test.py's cases, with the program begun through its launcher.
    Return (how many checks passed, words). On a failure the count is None and the words give the reason."""
    folder = OUT / ("startup-" + library)
    folder.mkdir(exist_ok=True)
    launcher = test_programs.write_program(folder / "start.sh", LAUNCHER.replace("@WINE@", shlex.quote(wine)).replace(
        "@PROGRAM@", shlex.quote(str(image))).replace("@ERRORS@", shlex.quote(str(folder / "errors"))))
    try:
        return runpy.run_path(str(ROOT / LIBRARY / "startup_test.py"))["measure"](str(launcher), folder)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        return None, str(error)


def run_fixture(wine, library, image, imports):
    """Run a fixture that prints a line for each check, with PASS or FAIL in front, and DONE at the end.
    Return the same pair as run_startup."""
    env = dict(os.environ, WINEDEBUG="-all", HALO2_PORT_ROOT=windows_path(OUT / ("host-" + image.stem)))
    for name in ("DISPLAY", "WAYLAND_DISPLAY", KEPT_SETTING):
        env.pop(name, None)
    try:
        p = subprocess.run([wine, str(image)], cwd=OUT, env=env, capture_output=True, text=True, errors="replace",
                           timeout=RUN_SECONDS, stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return None, "no end in %d s" % RUN_SECONDS
    (OUT / (image.stem + ".log")).write_text(p.stdout.replace("\r", "") + p.stderr.replace("\r", ""))
    lines = p.stdout.replace("\r", "").splitlines()
    failed, count = [line for line in lines if line.startswith("FAIL ")], sum(line.startswith("PASS ") for line in lines)
    if p.returncode or lines[-1:] != ["DONE"] or failed or not count:
        return None, "\n    ".join(["exit %d, %d checks passed, %d failed, the last line %r; %s" % (
            p.returncode, count, len(failed), lines[-1:], p.stderr.replace("\r", "").strip()[-400:])] + failed[:20])
    return count, "%d game imports" % imports


def run_programs(tree, wine, built):
    """The report's lines on every program's run, a few at once, and how many checks passed (None when one failed)."""
    def run(case):
        family, library, image = case
        return run_startup(wine, library, image) if family == "startup" else run_fixture(
            wine, library, image, tree.library_test.IMPORT_COUNTS[family])
    cases = [(family, library, image) for family, programs in built.items() for library, image in sorted(programs.items())]
    with concurrent.futures.ThreadPoolExecutor(RUNS_AT_ONCE) as pool:
        results = list(pool.map(run, cases))
    lines = ["%s, Windows (%s): %s%s" % (family, library, "FAILED: " if count is None else "%d checks passed, " % count, words)
             for (family, library, _), (count, words) in zip(cases, results)]
    counts = [count for count, _ in results]
    return lines, None if None in counts else sum(counts)


def build_and_run(args, families, probe, library_test, report, log):
    """The test's exit status; its lines go to report, and what was run to log."""
    tools, dlls = probe.windows_tools(), probe.windows_dll_dir(args)
    if not tools or not dlls:
        report.append("the library, Windows: not built: it needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of "
                      "32-bit Windows DLLs (--windows-dlls)")
        return 2
    try:
        tree = Tree(probe, library_test, args, tools, dlls)
    except NotBuilt as error:
        report.append("the library, Windows: %s" % error)
        return 2 if isinstance(error, NoCopier) else 1
    built, status = {}, 0
    log.append(tree.commands.log)
    for name in families:
        try:
            family = Family(tree, name)
            built[name] = family.link()
        except NotBuilt as error:
            report.append("%s, Windows: NOT BUILT: %s" % (name, error))
            status = 2 if isinstance(error, NoCopier) and status == 0 else 1
            continue
        report.append("%s, Windows: built with no warnings (%s); linked with %s" % (
            name, "; ".join(family.how), ", ".join("%s.dll" % library for library in tree.libraries)))
    if args.build_only:
        report.append("the library, Windows: built and linked only (--build-only); no check was run")
        return status
    wine, why_not = probe.wine_ready()
    if not wine:
        report.append("the library, Windows: not run: %s" % why_not)
        return status or 2
    lines, total = run_programs(tree, wine, built)
    report += lines
    fp = "; the C files with their owners' floating point (--host-fp folder)" if args.host_fp == "folder" else ""
    status = status or total is None
    report.append(("the library, Windows: not every family passed" if status else "Total, Windows: %d library checks passed "
                                                                                  "(%s)" % (
        total, ", ".join("%s.dll" % library for library in tree.libraries))) + fp)
    return int(status)


def main():
    probe = load("port_probe", ROOT / "port" / "probe.py")
    library_test = load("port_library_test", ROOT / "port" / "library" / "test.py")
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--family", choices=library_test.FAMILIES, action="append",
                    help="a family of port/library/test.py to build and run (default: all of them)")
    ap.add_argument("--windows-dlls", help="the folder of 32-bit Windows DLLs whose export lists make the import "
                                           "libraries (default: a Wine installation's)")
    ap.add_argument("--windows-library", choices=("msvcrt", "ucrtbase"), action="append",
                    help="the C library DLL to link against and run with (default: both)")
    ap.add_argument("--build-only", action="store_true", help="build and link; run nothing (no Wine needed)")
    ap.add_argument("--host-fp", choices=("sse", "folder"), default="sse",
                    help="the port's C files' floating point, as port/link.py's --host-fp: 'sse' (the default) "
                         "adds -msse2 -mfpmath=sse to each C command that names no -mfpmath of its own; "
                         "'folder' keeps each owner's command as it is")
    args = ap.parse_args()
    test_settings.own(OUT / "host", keep=(KEPT_SETTING,))
    OUT.mkdir(parents=True, exist_ok=True)
    report, log = [], []
    status = build_and_run(args, [f for f in library_test.FAMILIES if f in (args.family or library_test.FAMILIES)], probe,
                           library_test, report, log)
    (OUT / "test.log").write_text("\n".join(line for part in log for line in part) + "\n")
    (OUT / "summary.txt").write_text("\n".join(report) + "\n")
    print("\n".join(report))
    return status


if __name__ == "__main__":
    sys.exit(main())
