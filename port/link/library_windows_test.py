#!/usr/bin/env python3
"""port/link/library_windows_test.py: port/library's own tests on a Windows build.

port/library/test.py builds the library's four families (the movie decoder's calls, the compression, the
network page allocator and the physics start-up loader) and their fixtures for the Linux host and runs
them. This script builds the same files as Windows programs and runs the same checks under Wine, so a
file of the library that has a Windows form of its own (port/library/startup.c since round 324) is held
to the same cases on both builds:

- the library's C files with the probe's command for the port's C files on Windows (WINDOWS_PORT_CC),
  first with the compiler's own headers and then over the runtime's stand-in headers, as the Windows
  link builds them, with warnings on and treated as errors as port/library/test.py has them;
- each fixture (port/library/<family>_test.cpp) and the game files it calls as game objects for the msvc
  target (the probe's command); the lists of files are port/library/test.py's own (its SOURCES and
  CALLERS tables; the support files and the loader's units are copied below from its two measure
  functions and must follow them);
- the compiler layer's runtime, the runtime's host layer (host_windows.c) and the port's Windows start-up
  with the part for the C library DLL;
- the library's, the runtime's and the compiler layer's C commands with the port's floating point, as
  port/link.py's Windows step builds them since round 330 (its with_host_fp: -msse2 -mfpmath=sse unless a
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
- The page fixture counts the calls of the game's scalar delete (since main's Codex lane B round 641):
  port/library/test.py links it with the linker's --wrap of that name, which lld-link has no form of for
  a Microsoft name. So the link's copies of the objects are renamed to the same effect (round 327,
  wrap_copies): each object that calls the name calls the fixture's observer, and the observer's call of
  the real one calls the name. LLVM's object copier does it, from the package the Windows link's other
  tools come from, or else the system's: that one reads a Windows object on some systems and not on
  others (round 355).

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
import importlib.util
import os
import re
import runpy
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "library-windows"
LIBRARY = "port/library"
# what a fixture's link needs besides the library's files and the game's callers: port/library/test.py's
# measure() has the same lists (kind "game": a file under src/; "runtime": a file of port/runtime's
# Windows list). The compiler layer's runtime and the host layer are in every Windows link here.
SUPPORT = {"movie": (("runtime", "memory"), ("runtime", "errors")),
           "compression": (("game", "loop_allocator"), ("game", "unknown_24f850"), ("runtime", "clock_threads")),
           "pages": (),
           "startup": ()}
# the page allocator's holder is made in its declaring file, through the factory, as on Linux
FACTORY = {"pages": ("unknown_081780", "pages_test_factory")}
# the loader's family: its one file and the game files its fixture needs (measure_startup's list)
STARTUP_SOURCES = ("startup",)
STARTUP_UNITS = ("unknown_31c520", "unknown_31c540", "unknown_31c7d0", "unknown_31c940", "unknown_3724f0")
# a call a fixture watches: port/library/test.py links the page fixture with the linker's --wrap of the
# game's scalar delete (its MICROSOFT_SCALAR_DELETE), so every call of it reaches the fixture's observer and
# the observer's own call reaches the real one. lld-link has no wrap for a Microsoft name, so the link's
# copies of the objects are renamed to the same effect (wrap_copies): (the name, the observer, the
# observer's name for the real one), as a Windows object names them
WRAPPED = {"pages": (None, "_observe_page_delete", "_real_page_delete")}
# the object copiers wrap_copies tries, in this order (link.py's find_tool: also by a versioned name)
COPIERS = ("llvm-objcopy", "objcopy")
# the library's files are held to the warnings port/library/test.py holds them to on Linux
STRICT = ["-Wall", "-Wextra", "-Werror"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
# the loader fixture's call that ends a failed run, and the older C library DLL's call of the same kind
FIXTURE_END = ("__Exit", "__exit")
RUN_SECONDS = 90
# the port's settings by how their names begin, and the folders its drives lie in where no setting says: none
# reaches a program this script starts but the ones it gives (round 356; port/runtime/test.py does the same).
# A player's executable, named for the loader's last case, is read there alone
PORT_SETTINGS = ("HALO2_PORT_", "PORT_")
HOME_FOLDERS = ("XDG_DATA_HOME", "LOCALAPPDATA")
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


def main():
    probe = load("port_probe", ROOT / "port" / "probe.py")
    runtime_test = load("port_runtime_test", ROOT / "port" / "runtime" / "test.py")
    library_test = load("port_library_test", ROOT / "port" / "library" / "test.py")
    link = load("port_link", ROOT / "port" / "link.py")
    families = tuple(library_test.FAMILIES)

    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--family", choices=families, action="append",
                    help="a family of port/library/test.py to build and run (default: all of them)")
    ap.add_argument("--windows-dlls", help="the folder of 32-bit Windows DLLs whose export lists make the import "
                                           "libraries (default: a Wine installation's)")
    ap.add_argument("--windows-library", choices=("msvcrt", "ucrtbase"), action="append",
                    help="the C library DLL to link against and run with (default: both, one after the other)")
    ap.add_argument("--build-only", action="store_true", help="build and link; run nothing (no Wine needed)")
    ap.add_argument("--host-fp", choices=("sse", "folder"), default="sse",
                    help="the port's C files' floating point, as port/link.py's --host-fp: 'sse' (the default) "
                         "adds -msse2 -mfpmath=sse to each C command that names no -mfpmath of its own; "
                         "'folder' keeps each owner's command as it is")
    args = ap.parse_args()
    for name in list(os.environ):
        if name.startswith(PORT_SETTINGS) and name != KEPT_SETTING or name in HOME_FOLDERS:
            del os.environ[name]
    wanted_families = [f for f in families if f in (args.family or families)]

    OUT.mkdir(parents=True, exist_ok=True)
    log = []
    report = []

    def run(cmd, **kw):
        p = subprocess.run([str(c) for c in cmd], cwd=ROOT, env=dict(os.environ, LC_ALL="C", LANG="C"),
                           capture_output=True, text=True, errors="replace", **kw)
        log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
        return p

    def done(status):
        (OUT / "test.log").write_text("\n".join(log) + "\n")
        (OUT / "summary.txt").write_text("\n".join(report) + "\n")
        print("\n".join(report))
        return status

    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(args)
    if not tools or not dll_dir:
        report.append("the library, Windows: not built: it needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and "
                      "a folder of 32-bit Windows DLLs (--windows-dlls)")
        return done(2)
    c_libraries = probe.windows_import_libraries(tools, dll_dir, OUT, run)
    wanted = args.windows_library or list(probe.WINDOWS_C_LIBRARIES)
    for library in wanted:
        if library not in c_libraries:
            report.append("the library, Windows: no %s.dll in %s" % (library, dll_dir))
            return done(2)

    # the commands: a game object, a library file, a file of the runtime's Windows list
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std="gnu++11", target="msvc",
                                  compat="port/compat", platform="port/platform", host_dirs=[], game_build=True)
    game = [c for c in probe.command(settings, "-", OUT)[:-1] if c != "-fsyntax-only"] + ["-O1", "-Isrc"] + SECTIONS
    own_cc = link.with_host_fp([c for c in probe.WINDOWS_PORT_CC if c != "-w"], args.host_fp) + STRICT + SECTIONS
    runtime_cc = link.with_host_fp(list(runtime_test.WINDOWS_CC), args.host_fp) + SECTIONS

    class NotBuilt(Exception):
        pass

    class NoCopier(NotBuilt):
        """a tool is missing, not a check failed: exit status 2"""

    def build(what, cmd, source, obj, again=None):
        """source built to obj with cmd, or with again when cmd fails; the command that worked"""
        used = cmd
        p = run(cmd + ["-c", source, "-o", obj])
        if p.returncode != 0 and again:
            used = again
            p = run(again + ["-c", source, "-o", obj])
        if p.returncode != 0:
            raise NotBuilt("%s %s does not compile for Windows:\n%s" % (what, source, p.stderr.strip()[-3000:]))
        return used

    def names(obj, flag):
        p = run([tools["nm"], "-g", flag, "-P", obj])
        return set(line.split()[0] for line in p.stdout.splitlines() if line.split())

    def wrap_copies(family, objects, fixture):
        """The family's objects with a watched call wrapped (WRAPPED), as the Linux link's --wrap does:
        in a copy of each object that calls the name and does not define it, the fixture's own apart,
        the call goes to the fixture's observer; in a copy of the fixture, the observer's call of the
        real one goes to the name. The fixture's own calls of the name stay the real one's. The copies are
        made with the first of the object copiers here (LLVM's, then the system's) that can rename a name
        in one of these objects. Returns (the objects, a line on what was done); NoCopier when none can."""
        name, observer, real = WRAPPED[family]
        name = name or getattr(library_test, "MICROSOFT_SCALAR_DELETE", None)
        if not name:
            raise NotBuilt("port/library/test.py names no scalar delete for the fixture to watch")
        tool, refused = None, []
        for candidate in COPIERS:
            path = link.find_tool(candidate)
            trial = OUT / ("%s_trial.obj" % fixture.stem)
            trial.unlink(missing_ok=True)
            if not path:
                refused.append("%s is not installed" % candidate)
                continue
            p = run([path, "--redefine-sym", "%s=%s" % (real, name), fixture, trial])
            if p.returncode == 0 and trial.exists() and name in names(trial, "--undefined-only") \
                    and real not in names(trial, "--undefined-only"):
                tool = path
                break
            refused.append("%s: %s" % (path, p.stderr.strip()[-300:] or "the copy still calls %s" % real))
        (OUT / ("%s_trial.obj" % fixture.stem)).unlink(missing_ok=True)
        if not tool:
            raise NoCopier("no object copier here can rename a name in a Windows object (%s); llvm-objcopy can, "
                           "from the package the Windows link's other tools come from (llvm on Debian and Ubuntu)"
                           % "; ".join(refused))
        done, callers = [], []
        for obj in objects:
            renames = []
            if obj == fixture:
                renames = ["--redefine-sym", "%s=%s" % (real, name)]
            elif name in names(obj, "--undefined-only") and name not in names(obj, "--defined-only"):
                renames = ["--redefine-sym", "%s=%s" % (name, observer)]
                callers.append(obj.stem)
            if not renames:
                done.append(obj)
                continue
            copy = OUT / ("%s_wrapped.obj" % obj.stem)
            p = run([tool] + renames + [obj, copy])
            if p.returncode != 0 or not copy.exists():
                raise NotBuilt("%s renamed no name in %s: %s" % (tool, obj.name, p.stderr.strip()[-300:]))
            done.append(copy)
        if not callers:
            raise NotBuilt("no object of the family calls %s, which its fixture watches" % name)
        return done, "%s wrapped for the fixture in %d objects (%s) with %s, as the Linux link's --wrap" % (
            name, len(callers), ", ".join(callers), os.path.basename(tool))

    # the objects every family's link has: the host layer, the compiler layer's runtime, the start-up
    try:
        host = OUT / "host_windows.obj"
        build("the runtime's host layer", runtime_cc, "port/runtime/host_windows.c", host)
    except NotBuilt as error:
        report.append("the library, Windows: %s" % error)
        return done(1)
    compat = OUT / "msvc_runtime.obj"
    p = run(link.with_host_fp(probe.windows_runtime_command(argparse.Namespace(compat="port/compat"), compat),
                              args.host_fp))
    if p.returncode != 0:
        report.append("the library, Windows: the compiler layer's msvc_runtime.c does not compile for Windows:")
        report.append(p.stderr.strip()[-3000:])
        return done(1)
    start_objects, bad = probe.windows_start_objects(OUT, run)
    if not start_objects:
        report.append("the library, Windows: the start-up's %s does not compile" % bad)
        return done(1)

    def build_family(family):
        """{C library: program} for a family, and a line on how it was built; NotBuilt with the reason"""
        sources = STARTUP_SOURCES if family == "startup" else library_test.SOURCES[family]
        callers = list(STARTUP_UNITS if family == "startup" else library_test.CALLERS[family])
        own, how = [], []
        for n in sources:
            obj = OUT / (n + ".obj")
            used = build("the library's", own_cc, "%s/%s.c" % (LIBRARY, n), obj,
                         own_cc + ["-I" + probe.WINDOWS_HOST_HEADERS])
            how.append("%s.c %s" % (n, "over the runtime's stand-in headers" if used is not own_cc
                                    else "with the compiler's own headers"))
            own.append(obj)
        call_objs = []
        for n in callers:
            obj = OUT / (n + ".obj")
            build("the game file", game, "src/%s.cpp" % n, obj)
            call_objs.append(obj)
        if family != "startup":
            # as port/library/test.py: every name the library's files define is one these game files
            # name, and the family's count of them is asked for by the game files
            exports = set(n for n in set.union(*(names(o, "--defined-only") for o in own))
                          if not n.startswith(COMPILER_CONSTANTS))
            imports = set.union(*(names(o, "--undefined-only") for o in call_objs))
            game_names = imports | set.union(*(names(o, "--defined-only") for o in call_objs))
            count = library_test.IMPORT_COUNTS[family]
            if exports - game_names or len(exports & imports) != count:
                raise NotBuilt("the names do not pair: %s defined by the library's files and named by no game "
                               "file; %d asked for by the game files (expected %d)"
                               % (sorted(exports - game_names) or "none", len(exports & imports), count))
            how.append("%d names the game files ask for" % count)
        more = []
        for kind, n in SUPPORT[family]:
            obj = OUT / (n + ".obj")
            if kind == "game":
                build("the game file", game, "src/%s.cpp" % n, obj)
            else:
                build("the runtime's", runtime_cc, "port/runtime/%s.c" % n, obj)
            more.append(obj)
        fixture = OUT / (family + "_test.obj")
        build("the fixture", game, "%s/%s_test.cpp" % (LIBRARY, family), fixture)
        if family in FACTORY:
            leave, factory = FACTORY[family]
            call_objs = [o for o in call_objs if o.stem != leave]
            obj = OUT / (factory + ".obj")
            build("the fixture's", game, "%s/%s.cpp" % (LIBRARY, factory), obj)
            more.append(obj)
        # the library's objects first: of a name defined twice the link keeps the first
        objects = own + [fixture] + call_objs + more + [compat, host]
        if family in WRAPPED:
            objects, wrapped = wrap_copies(family, objects, fixture)
            own = objects[:len(own)]         # the library's objects (or their copies) are still the first
            how.append(wrapped)
        system, _, _, _ = probe.windows_decorated_libraries(tools, dll_dir, OUT, run,
                                                            objects + list(start_objects.values()))
        programs, lacking = {}, 0
        for library in wanted:
            image = OUT / ("%s_test-%s.exe" % (family, library))
            if image.exists():
                image.unlink()
            # the loader's fixture ends a failed run with C99's _Exit, which the older C library DLL does
            # not export: there the name is given that DLL's own call of the same kind
            exported = c_libraries[library][1]
            flags = ["/OPT:REF", "/FORCE:UNRESOLVED"]
            if FIXTURE_END[0] not in exported and FIXTURE_END[1] in exported:
                flags.append("/ALTERNATENAME:%s=%s" % FIXTURE_END)

            def link():
                return run([tools["lld"]] + list(probe.WINDOWS_LINK_FLAGS) + flags +
                           ["/ENTRY:" + probe.WINDOWS_ENTRY, "/MAP:" + str(image.with_suffix(".map")),
                            "/OUT:" + str(image)] + objects +
                           [start_objects["start"], start_objects[library], c_libraries[library][0]] + system)
            p = link()
            text = p.stdout + p.stderr
            twice = {}
            for m in re.finditer(r"duplicate symbol: (.*)\n((?:>>> .*\n?)*)", text):
                twice.setdefault(m.group(1).strip(), set()).update(
                    os.path.basename(w) for w in re.findall(r">>> defined at (\S+)", m.group(2)))
            own_names = set(o.name for o in own)
            if twice:
                if any(len(where) != 2 or len(where & own_names) != 1 for where in twice.values()):
                    raise NotBuilt("(%s) names defined twice, and not by one library file and one other: %s"
                                   % (library, "; ".join("%s in %s" % (n, ", ".join(sorted(w)))
                                                         for n, w in sorted(twice.items()))))
                flags.append("/FORCE:MULTIPLE")
                p = link()
                text = p.stdout + p.stderr
            if not image.exists():
                raise NotBuilt("(%s) the test does not link:\n%s" % (library, text.strip()[-3000:]))
            lacking = len(set(re.findall(r"undefined symbol: (.*)", text)))
            programs[library] = image
        how.append("%d names only unreached code uses left missing" % lacking)
        if twice:
            how.append("the library's definition kept of %s" % ", ".join(sorted(twice)))
        return programs, "; ".join(how)

    built, status = {}, 0
    for family in wanted_families:
        try:
            built[family], how = build_family(family)
        except NotBuilt as error:
            report.append("%s, Windows: NOT BUILT: %s" % (family, error))
            status = 2 if isinstance(error, NoCopier) and status == 0 else 1
            continue
        report.append("%s, Windows: built with no warnings (%s); linked with %s"
                      % (family, how, ", ".join("%s.dll" % l for l in wanted)))
    if args.build_only:
        report.append("the library, Windows: built and linked only (--build-only); no check was run")
        return done(status)

    wine, why_not = probe.wine_ready()
    if not wine:
        report.append("the library, Windows: not run: %s" % why_not)
        return done(status or 2)
    tmp = OUT / "tmp"
    tmp.mkdir(exist_ok=True)
    (OUT / "host").mkdir(exist_ok=True)
    total = 0
    for family in wanted_families:
        for library, image in sorted(built.get(family, {}).items()):
            if family == "startup":
                # the cases of port/library/startup_test.py, the program through its launcher
                cases = runpy.run_path(str(ROOT / LIBRARY / "startup_test.py"))
                launcher = OUT / ("startup_test-%s.sh" % library)
                launcher.write_text(LAUNCHER.replace("@WINE@", shlex.quote(wine))
                                    .replace("@PROGRAM@", shlex.quote(str(image)))
                                    .replace("@ERRORS@", shlex.quote(str(tmp / ("errors-" + library)))))
                launcher.chmod(0o755)
                try:
                    count, detail = cases["measure"](str(launcher), OUT)
                except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                    report.append("startup, Windows (%s): FAILED: %s" % (library, error))
                    log.append("%s: %s" % (library, error))
                    status = 1
                    continue
            else:
                # the fixture's own lines: one for each check, DONE at the end
                env = dict(os.environ, WINEDEBUG="-all", HALO2_PORT_ROOT=windows_path(OUT / "host"))
                for name in ("DISPLAY", "WAYLAND_DISPLAY", KEPT_SETTING):
                    env.pop(name, None)
                try:
                    p = subprocess.run([wine, str(image)], cwd=OUT, env=env, capture_output=True, text=True,
                                       errors="replace", timeout=RUN_SECONDS, stdin=subprocess.DEVNULL)
                except subprocess.TimeoutExpired:
                    report.append("%s, Windows (%s): FAILED: no end in %d s" % (family, library, RUN_SECONDS))
                    status = 1
                    continue
                lines = p.stdout.replace("\r", "").splitlines()
                log.append("$ wine %s\n%s%s" % (image, p.stdout.replace("\r", ""), p.stderr.replace("\r", "")))
                failed = [l for l in lines if l.startswith("FAIL ")]
                count = sum(l.startswith("PASS ") for l in lines)
                if p.returncode != 0 or not lines or lines[-1] != "DONE" or failed or not count:
                    report.append("%s, Windows (%s): FAILED: exit %d, %d checks passed, %d failed, the last line %r%s"
                                  % (family, library, p.returncode, count, len(failed), lines[-1:],
                                     "; " + p.stderr.replace("\r", "").strip()[-400:] if p.stderr.strip() else ""))
                    report.extend("    " + l for l in failed[:20])
                    status = 1
                    continue
                detail = "%d game imports" % library_test.IMPORT_COUNTS[family]
            total += count
            report.append("%s, Windows (%s): %d checks passed, %s" % (family, library, count, detail))
            log.append("%s, %s: %d checks passed, %s" % (family, library, count, detail))
    fp = "; the C files with their owners' floating point (--host-fp folder)" if args.host_fp == "folder" else ""
    report.append("Total, Windows: %d library checks passed (%s%s)" % (total, ", ".join("%s.dll" % l for l in wanted),
                                                                       fp)
                  if status == 0 else "the library, Windows: not every family passed" + fp)
    return done(status)


if __name__ == "__main__":
    sys.exit(main())
