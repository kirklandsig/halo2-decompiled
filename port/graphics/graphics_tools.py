"""Build and run graphics tests and read their output and pictures.

Start with run_test for a test built with the game's compiler settings or
run_host_test for a host C test. Both use run_test_program to limit the run.
This module also builds the device, game objects and a stand-in for the
host's Vulkan loader. test.py runs the tests. Each *_tests.py covers one subject.
"""

import argparse
import ast
import importlib.util
import os
import pathlib
import re
import shutil
import subprocess
import sys
import threading
import time


ROOT = pathlib.Path(__file__).resolve().parents[2]
GRAPHICS = ROOT / "port" / "graphics"
OUT = ROOT / "build" / "port" / "graphics"
WATCH_FILE = "host/vulkan_watch.c"      # and the files of its name (build_watch)
WATCH_CC = ["clang", "--target=i686-linux-gnu", "-std=gnu99", "-O1", "-g", "-mstackrealign", "-msse2", "-mfpmath=sse",
            "-Wall", "-Wextra", "-Wno-unused-parameter", "-shared", "-fPIC"]
# the backend with room for 256 textures (1,024 without it), for the checks of what happens once the room is full
ROOM_256 = {"HALO2_PORT_VULKAN_TEXTURE_ROOM": "256"}
# the host's software Vulkan device, by a part of its name
SOFTWARE_VULKAN_DEVICE = "llvmpipe"

# Link these runtime objects directly into each test for video memory at two addresses, generated code,
# fixed address ranges and error handling. Compile them with the runtime's own flags. The export checks
# in test.py examine only the device objects.
RUNTIME_FILES = ["port/runtime/memory.c", "port/runtime/code_memory.c", "port/runtime/places_linux.c",
                 "port/runtime/errors.c"]

# the window (port/window), which the device hands the drawn frames (graphics_present.c, port_window_frame). Its C
# files, built with the window's own command (the RUNTIME_CC list in port/window/test.py, read as port/link.py reads a
# folder's), and the runtime's other files (the gamepad the window plugs in, and what that calls), built with the
# runtime's, go into one archive linked after the device, so each test program takes only the files its calls need
WINDOW = ROOT / "port" / "window"
# Tests that open a window use the dummy video driver. Clear the host's display and driver settings
# before selecting it so the tests cannot open a window on the user's screen.
WINDOW_DRIVER = "dummy"
WINDOW_CLEARED = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")

# a game object: the port's clang command, taken from port/probe.py's own command() (the msvc-elf target, gnu++11, the
# fastcall default, the whole game's build, the probe's include path with --compat's layer), as port/window/test.py and
# port/link.py take it, so its flags cannot drift from the probe's; object code at -O1 in place of the syntax check
GAME_STD = "gnu++11"
GAME_OPT = "-O1"

LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]
# the device starts a thread (the vertical blank), loads the host's Vulkan loader by name when the drawing backend is
# asked for, and its vertex stage and rasterizer use the C library's float functions (the whole game's link, through the
# C++ driver, has that library already)
LINK_LIBS = ["-lpthread", "-ldl", "-lm"]

# Stop a test after PROCESSOR_SECONDS of CPU time or STILL_SECONDS with almost no CPU use.
# A busy machine can stretch the elapsed time of a working test without increasing its CPU time.
PROCESSOR_SECONDS = 900
STILL_SECONDS = 120
MIN_PROGRESS_SECONDS = 0.5  # Reset the inactivity timer after more than this much CPU time.

DIAGNOSTIC_CHARS = 3000

COMPAT = "port/compat"    # the compiler layer's folder (test.py's --compat)
_GAME_CXX = []            # the command for a game object, once it was asked for (game_cxx), by one thread at a time
_GAME_CXX_LOCK = threading.Lock()


def log_command(log, command, stdout, stderr):
    """Keep the command and both output streams together in one log entry."""
    log.append("$ " + " ".join(map(str, command)) + "\n" + stdout + stderr)


def print_diagnostic(stderr):
    """Print the end of the build diagnostic, where the final error usually appears."""
    print(stderr.strip()[-DIAGNOSTIC_CHARS:])


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log_command(log, cmd, p.stdout, p.stderr)
    return p


def processor_seconds(pid):
    """The processor time that all threads of a running process have used, or None where the system has no /proc."""
    try:
        stat = pathlib.Path("/proc/%d/stat" % pid).read_text()
    except OSError:
        return None
    # The name in brackets may contain spaces. User and system time are the 12th and 13th fields after it.
    fields = stat.rpartition(")")[2].split()
    return (int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK")


def no_card_limit(env):
    """The environment without the backend's limit on a wait for the card (HALO2_PORT_VULKAN_WAIT), where a test does not make
    a card hang or name a limit itself. The processor draws by default. On a busy PC a single wait for the card
    can reach the limit. The backend then gives the card up. A test that reads the frame gets the pixels in memory,
    which can be out of date."""
    return env if "WATCH_HANG" in env else dict({"HALO2_PORT_VULKAN_WAIT": "0"}, **env)


def run_test_program(command, env, most=PROCESSOR_SECONDS, still=STILL_SECONDS):
    """Run a test program and return (stdout, stderr, status).
    The status is the exit code or "timeout" if the test reaches a limit.
    Keep both output streams even after a timeout. Without /proc, use most
    as the elapsed time limit in seconds and skip the inactivity check."""
    env = no_card_limit(env)
    with subprocess.Popen([str(word) for word in command], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          text=True, errors="replace", env=env) as program:
        started = moved_at = time.monotonic()
        moved = 0
        try:
            while True:
                try:
                    output, errors = program.communicate(timeout=1)
                    return output, errors, program.returncode
                except subprocess.TimeoutExpired:
                    now, used = time.monotonic(), processor_seconds(program.pid)
                if used is None:
                    stop = now - started > most
                else:
                    if used - moved > MIN_PROGRESS_SECONDS:
                        moved, moved_at = used, now
                    stop = used > most or now - moved_at > still
                if stop:
                    program.kill()
                    output, errors = program.communicate()
                    return output, errors, "timeout"
        finally:
            program.kill()    # (nothing, once it has ended)


def game_cxx():
    """Return a copy of the compiler command for a game object, without the source file.
    Call port/probe.py with the game build settings and replace -fsyntax-only
    with -O1. If the --compat folder lacks string.h, put an empty header last
    on the include path so <xtl.h> can include it. Some tests need the memcpy
    declaration from a real string.h. The empty header supplies no declarations."""
    with _GAME_CXX_LOCK:
        if not _GAME_CXX:
            sys.dont_write_bytecode = True
            spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
            probe = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(probe)
            settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target="msvc-elf",
                                          compat=COMPAT, platform="port/platform", host_dirs=[],
                                          game_build=True)
            cmd = probe.command(settings, "-", OUT)
            cmd = [c for c in cmd[:-1] if c != "-fsyntax-only"] + [GAME_OPT]
            if not (ROOT / COMPAT / "string.h").exists():
                stand_in = OUT / "stand-in"
                stand_in.mkdir(parents=True, exist_ok=True)
                (stand_in / "string.h").write_text("/* empty stand-in: the compiler layer has no string.h yet */\n")
                cmd.append("-I" + str(stand_in.relative_to(ROOT)))
            _GAME_CXX.extend(cmd)
    return list(_GAME_CXX)


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


# nm marks global code, initialized data, zero-initialized data and read-only data with these letters.
NM_DEFINITIONS = "TDBR"
NM_UNDEFINED = "U"


def symbols(obj, defined):
    p = subprocess.run([nm_tool(), obj], capture_output=True, text=True, check=True)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if defined and len(parts) == 3 and parts[1] in NM_DEFINITIONS:
            out.append(parts[2])
        elif not defined and len(parts) == 2 and parts[0] == NM_UNDEFINED:
            out.append(parts[1])
    return out


def build_device(log):
    """Compile every C file directly under graphics. Return (ok, object paths).
    A compiler error or any diagnostic on stderr makes ok false."""
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    objs, ok = [], True
    for src in sorted(GRAPHICS.glob("*.c")):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            print("device: %s: %s" % (src.name, "failed" if p.returncode else "warnings"))
            print_diagnostic(p.stderr)
            ok = False
        objs.append(str(obj))
    return ok, objs


def folder_cc(test_py, fallback):
    """the RUNTIME_CC list (a literal) in a port folder's test.py, or the
    fallback when it has none"""
    try:
        for node in ast.parse(test_py.read_text()).body:
            if isinstance(node, ast.Assign) and any(isinstance(target, ast.Name) and target.id == "RUNTIME_CC"
                                                    for target in node.targets):
                return list(ast.literal_eval(node.value))
    except (OSError, SyntaxError, ValueError):
        pass
    return list(fallback)


# the command the device's own files are built with, as the port's link reads it
RUNTIME_CC = folder_cc(GRAPHICS / "test.py", [])


def runtime_cc():
    """the command the runtime's own files are built with; without that, the device's own without its float options"""
    return folder_cc(ROOT / "port" / "runtime" / "test.py",
                     [c for c in RUNTIME_CC if c not in ("-msse2", "-mfpmath=sse")])


def compile_objects(jobs, objdir, label, log):
    """Compile each (command, source, prefix) and return the object paths in job order.
    Stop at the first failure, report it and return None."""
    objects = []
    for cc, src, prefix in jobs:
        name = src.relative_to(ROOT).as_posix()
        obj = objdir / (prefix + src.stem + ".o")
        p = run(cc + ["-c", name, "-o", str(obj)], log)
        if p.returncode != 0:
            print("%s: %s failed" % (label, name))
            print_diagnostic(p.stderr)
            return None
        objects.append(str(obj))
    return objects


def build_runtime_files(log):
    """the runtime's files the device calls, as objects; None when one
    does not build"""
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    cc = runtime_cc()
    jobs = [(cc, ROOT / name, "runtime_") for name in RUNTIME_FILES]
    return compile_objects(jobs, objdir, "runtime", log)


def build_window_archive(log):
    """the window's C files and the runtime's other files as one
    archive (the device calls the window at the drawn frames); None
    if the window has no sources, compilation fails or the archive cannot be made"""
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    archiver = next((tool for tool in ("llvm-ar", "llvm-ar-18", "ar") if shutil.which(tool)), None)
    if archiver is None:
        print("window: no archive tool found")
        return None
    rt_cc = runtime_cc()
    window_cc = folder_cc(WINDOW / "test.py", rt_cc)
    jobs = [(rt_cc, src, "runtime_") for src in sorted((ROOT / "port" / "runtime").glob("*.c"))
            if "_test" not in src.name and src.relative_to(ROOT).as_posix() not in RUNTIME_FILES]
    jobs += [(window_cc, src, "window_") for src in sorted(WINDOW.glob("*.c")) if "_test" not in src.name]
    if not any(prefix == "window_" for _, _, prefix in jobs):
        print("window: no port/window C files")
        return None
    objs = compile_objects(jobs, objdir, "window", log)
    if objs is None:
        return None
    archive = objdir / "window_and_runtime.a"
    if archive.exists():
        archive.unlink()
    p = run([archiver, "rcs", str(archive)] + objs, log)
    if p.returncode != 0:
        print("window: the archive was not made")
        print_diagnostic(p.stderr)
        return None
    return str(archive)


def build_game_sources(sources, log):
    """Compile the game sources a game test links. Return (object paths, None),
    or (None, the first error) when the compiler layer cannot compile one."""
    objdir = OUT / "game"
    objdir.mkdir(parents=True, exist_ok=True)
    objs = []
    for source in sources:
        obj = objdir / (pathlib.Path(source).stem + ".o")
        p = run(game_cxx() + ["-c", source, "-o", str(obj)], log)
        if p.returncode != 0:
            first = next((line for line in p.stderr.splitlines() if "error:" in line), p.stderr.strip()[:200])
            return None, "%s: %s" % (source, first.strip())
        objs.append(str(obj))
    return objs, None


def run_test(test, objs, log, env=None, tag=None):
    """Build, link and run one test program. Return its record (test_result),
    or None if it does not build. env and tag give a run its own environment
    and its own output file."""
    exe = build_test(test, objs, log)
    return exe and run_built(exe, log, env, tag)


def compile_and_link_test(test, objs, log, compiler, tag="", *, require_clean=False):
    """Build a test and return its executable path or None. Host tests also fail on compiler diagnostics."""
    src = GRAPHICS / test
    stem = src.stem + tag
    obj = OUT / (stem + ".o")
    exe = OUT / stem
    p = run(compiler + ["-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
    if p.returncode != 0 or (require_clean and p.stderr.strip()):
        print("%s: the test did not compile%s" % (test, " cleanly" if require_clean else ""))
        print_diagnostic(p.stderr)
        return None
    p = run(LINK + [str(obj)] + objs + LINK_LIBS + ["-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % test)
        print_diagnostic(p.stderr)
        return None
    return exe


def build_test(test, objs, log):
    """builds and links one test program: its path, or None"""
    return compile_and_link_test(test, objs, log, game_cxx() + ["-I", str(OUT)])


# main() saves the stand-in loader's folder here. run_built uses it with HALO2_PORT_GRAPHICS=vulkan
# and no WATCH_LOG. Parallel runs share the run count and the list of reported rule violations.
WATCHED = {"folder": None, "runs": 0, "faults": [], "lock": threading.Lock()}


def test_result(output, status):
    """Return the record of a test's run.
    "checks" groups the PASS and FAIL lines by their second word, in output order,
    as {word: [(PASS or FAIL, the rest of the line)]}. "status" is the exit code
    or "timeout". "done" says whether the test reached its done line. "output" is
    the text itself."""
    checks = {}
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            checks.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    return {"checks": checks, "status": status, "done": "\ndone " in "\n" + output, "output": output}


def headless_fallback(result):
    """Only a completed software run establishes that Vulkan was unavailable."""
    return result["status"] == 0 and result["done"] and "backend headless" in result["output"].splitlines()


def run_built(exe, log, env=None, tag=None, shapes="0", words=()):
    """Run the executable with words as arguments and save its output under the optional tag.
    shapes selects the shape file. The default disables it to protect the user's list.
    Return checks grouped by name, exit status or 'timeout', whether the test printed
    its done line, and the captured output."""
    env = dict(os.environ if env is None else env, HALO2_PORT_SHAPES=str(shapes))
    kept = None
    if WATCHED["folder"] and env.get("HALO2_PORT_GRAPHICS") == "vulkan" and "WATCH_LOG" not in env:
        with WATCHED["lock"]:
            WATCHED["runs"] += 1
            kept = WATCHED["folder"] / ("%s-%d.log" % (exe.name, WATCHED["runs"]))
        kept.unlink(missing_ok=True)
        env["WATCH_LOG"] = str(kept)
        env["LD_LIBRARY_PATH"] = str(WATCHED["folder"]) + (
            ":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    command = [exe, *words]
    output, errors, status = run_test_program(command, env)
    log_command(log, command, output, errors)
    if errors.strip():
        output += "".join("stderr: " + line + "\n" for line in errors.splitlines())
    if kept is not None:
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        faults = sorted(set(line for line in found if line.startswith("REPORT ")))
        with WATCHED["lock"]:
            WATCHED["faults"] += ["%s%s: %s" % (exe.name, " (%s)" % tag if tag else "", line) for line in faults]
    (OUT / (exe.name + ("-" + tag if tag else "") + ".out")).write_text(output)
    return test_result(output, status)


def run_host_test(test, objs, log, tag=""):
    """Build, link and run one host C test (HOST_TESTS) and return its record (test_result).
    Return None if compilation or linking fails or the compiler writes diagnostics.
    tag identifies the device build under test."""
    exe = compile_and_link_test(test, objs, log, RUNTIME_CC, tag, require_clean=True)
    if exe is None:
        return None
    env = dict(os.environ)
    env["HALO2_PORT_SHAPES"] = "0"
    env["SHAPES_TEST_FILE"] = str(OUT / ("shapes-host%s.bin" % tag))
    env["CODE_TEST_FOLDER"] = str(OUT / ("code-host%s" % tag))
    command = [exe]
    output, errors, status = run_test_program(command, env)
    log_command(log, command, output, errors)
    exe.with_name(exe.name + ".out").write_text(output)
    return test_result(output, status)


BMP_HEADER_BYTES = 14 + 40  # File header and bitmap information header written by graphics_frame_file.c.


def picture_rows(path):
    """the pixels of a frame file (a 32-bit bitmap picture, bottom row
    first) as (width, height, bytes from the top row down), or None"""
    try:
        data = path.read_bytes()
    except OSError:
        return None
    if len(data) < BMP_HEADER_BYTES or data[:2] != b"BM" or int.from_bytes(data[28:30], "little") != 32:
        return None
    start = int.from_bytes(data[10:14], "little")
    width = int.from_bytes(data[18:22], "little")
    height = int.from_bytes(data[22:26], "little")
    if len(data) != start + width * height * 4:
        return None
    rows = [data[start + y * width * 4:start + (y + 1) * width * 4] for y in range(height)]
    return width, height, b"".join(reversed(rows))


FNV1A_32_OFFSET_BASIS = 2166136261
FNV1A_32_PRIME = 16777619


def checksum(data):
    """frame_test.cpp's checksum of a frame's bytes"""
    value = FNV1A_32_OFFSET_BASIS
    for byte in data:
        value = ((value ^ byte) * FNV1A_32_PRIME) & 0xffffffff
    return value


def drawn_lines(output):
    """a test's "drawn N <checksum>" lines: {N: checksum}, the checksum of
    the test buffer after a back buffer read, possibly from memory, before presenting frame N"""
    found = {}
    for line in output.splitlines():
        m = re.match(r"^drawn (\d+) ([0-9a-f]{8})$", line)
        if m:
            found[int(m.group(1))] = int(m.group(2), 16)
    return found


def frame_file_known(frame_file, picture, frames, drawn):
    """Check the picture against the frame number and size in its notes.
    picture is what picture_rows returns. frames holds the test's "frame" lines
    as {number: (width, height, checksum)}, drawn its "drawn" lines (drawn_lines).
    Match the size and checksum against the frame line, or the checksum alone
    against the drawn line. Return (matched, frame number, explanation)."""
    notes = pathlib.Path(str(frame_file) + ".txt")
    lines = notes.read_text().splitlines() if notes.exists() else []
    number = next((int(line.split("\t")[1]) for line in lines if line.startswith("frame\t")), 0)
    size = next((tuple(int(x) for x in line.split("\t")[1].split(" x ")) for line in lines
                 if line.startswith("size\t")), None)
    if picture is None or not number or size is None or picture[:2] != size:
        return False, number, "FAILS (frame %d in the notes, size %r, picture %r)" % (
            number, size, picture[:2] if picture else None)
    value = checksum(picture[2])
    if number in frames and frames[number][:2] == size and frames[number][2] == value:
        return True, number, "its frame line"
    if number in drawn and drawn[number] == value:
        return True, number, "its drawn line"
    line = frames.get(number)
    return False, number, "FAILS (frame %d: %d x %d %08x; its frame line %s, its drawn line %s)" % (
        number, picture[0], picture[1], value, "%d x %d %08x" % line if line else "none",
        "%08x" % drawn[number] if number in drawn else "none")


def build_watch(name, log, report, lacks=None):
    """Build the Vulkan loader stand-in and return its folder, or None on failure.
    If lacks names a function, rename it so the program cannot find the usual symbol."""
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    files = [str(src.relative_to(ROOT)) for src in sorted((GRAPHICS / "host").glob("vulkan_watch*.c"))]
    renamed = ["-D%s=not_%s" % (lacks, lacks)] if lacks else []
    p = run(WATCH_CC + renamed + ["-o", str(folder / "libvulkan.so.1")] + files + ["-ldl", "-lpthread"], log)
    if p.returncode != 0 or p.stderr.strip():
        report.append("%s: did not build: %s" % (WATCH_FILE, p.stderr.strip()[-1500:]))
        return None
    return folder
