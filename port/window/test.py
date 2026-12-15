#!/usr/bin/env python3
"""port/window/test.py: builds the port's window (port/window/*.c) with the
port's clang command for the 32-bit Linux host, builds its test program
(window_test.cpp) the way a game object is built (port/probe.py's
command: the msvc-elf target, the fastcall default, <xtl.h> from
port/platform), links them with the runtime's host code (port/runtime)
and runs one mode of the test a process. Run from the worktree root, with
Python 3 and clang:

    python3 port/window/test.py                      # build, screen, every mode
    python3 port/window/test.py --frame-file FILE    # also show a frame file of the graphics device

No window ever reaches a display: every run has the window library's
off-screen or dummy video driver (both open nothing), DISPLAY and
WAYLAND_DISPLAY taken out of its environment and its runtime folder
(XDG_RUNTIME_DIR) a fresh empty one, so no driver can find a display
server either. The library's other parts are not started (window.c starts
its video part only). The modes:

  off          HALO2_PORT_WINDOW not set: nothing shown, nothing loaded
  no-library   the library's file not there: one line, the run goes on
  no-display   the library's X11 driver with no DISPLAY: one line, the run goes on
  frames       frames presented and read back from the library's surface,
               on the off-screen and on the dummy driver
  input        keys, mouse buttons, motion, wheel and focus through the
               library's event queue, read as the game reads its gamepad
  map, map-file  a map from HALO2_PORT_WINDOW_MAP and from a file
  beside       the keyboard's port beside a gamepad of the event-device backend
  close, quit  the window closed: the program ends as at Ctrl+C (the
               interrupt signal's default)
  interrupt, terminate  Ctrl+C's signal and the termination signal sent
               after the library started: each still ends the program
               (the library's own handlers stay off)
  frame-file   (with --frame-file) a frame file of the graphics device
               (HALO2_PORT_FRAME_FILE) shown and read back

On a host without the window library the modes that need it are reported
as skipped and the rest must pass. Also: the window's C files compile for
Windows with the port's Windows command (port/probe.py's WINDOWS_PORT_CC,
the runtime's host layer headers first, as port/link.py builds them), and
two screens: no object names a window library or system window call as an
import (all are loaded at run time), and every name the window defines
begins with port_window_. Output: build/port/window/ (objects, the
program, each mode's output, summary.txt).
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

ROOT = pathlib.Path(__file__).resolve().parents[2]
WINDOW = ROOT / "port" / "window"
OUT = ROOT / "build" / "port" / "window"

# the window's host code: the host's own 32-bit ABI, the stack realigned on
# entry (the game's code keeps it 4-byte aligned, as Microsoft's ABI does).
# A literal list: the port's link reads it (port/link.py, folder_c_command)
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g", "-mstackrealign", "-Wall", "-Wextra",
              "-Wno-unused-parameter", "-Iport/platform"]
LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]
GAME_STD = "gnu++11"
LIBRARY = "libSDL2-2.0.so.0"
# the library's video drivers that put nothing on a display
SAFE_DRIVERS = ("offscreen", "dummy")
# a library file that is not there
ABSENT_LIBRARY = "libport-window-absent.so.0"
# the library's names and the system's window calls, none of which an
# object may import (window_library.c and window_system.c load them)
LOADED_NAME_RE = re.compile(r"^(?:__imp_)?_?(SDL_\w+|RegisterClassExA|CreateWindowExA|PeekMessageA|DispatchMessageA|"
                            r"DefWindowProcA|StretchDIBits|GetRawInputData|RegisterRawInputDevices|ClipCursor)(?:@\d+)?$")
# what the runtime's gamepad backend reads its maps and pads from, and the
# window's own settings: out of every run's environment
CLEARED = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER",
           "SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE", "SDL_GAMECONTROLLER_IGNORE_DEVICES",
           "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "HALO2_PORT_GAMEPAD_MAP", "HALO2_PORT_GAMEPAD_MAP_FILE",
           "HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_GAMEPAD_SWAP_XY", "HALO2_PORT_GAMEPADS")

# the map lines of the map mode: a gamepad's line (left alone), a first
# keyboard line, then the one that rules, with two pairs that bind
# nothing the window knows
MAP_LINES = "\n".join([
    "03000000de2800000112000001000000,Some pad,a:b0,b:b1,platform:Linux,",
    "keyboard,first,a:space,",
    "keyboard,test map,a:k,start:enter,+leftx:right,b:key6,righttrigger:mouse5,righty:mousey~,guide:h,"
    "y:nosuchkey,platform:Linux,",
    "keyboard,for Windows,a:w,platform:Windows,"])
MAP_FILE_LINES = "# a keyboard map: the last keyboard line rules\nkeyboard,early,x:e,\nkeyboard,file map,x:a,\n"


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


def literal(path, name):
    """a literal list assigned at a Python file's top level (read, not run)"""
    tree = ast.parse(path.read_text())
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == name for t in node.targets):
            return ast.literal_eval(node.value)
    return None


def load_probe():
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    return probe


def game_cxx(probe):
    """the probe's command for a game object, -fsyntax-only replaced by -O1"""
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target="msvc-elf",
                                  compat="port/compat", platform="port/platform", host_dirs=[], game_build=True)
    cmd = probe.command(settings, "-", OUT)
    return [c for c in cmd[:-1] if c != "-fsyntax-only"] + ["-O1"]


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, undefined):
    p = subprocess.run([nm_tool(), "-u" if undefined else "--defined-only", "-g", obj], capture_output=True, text=True)
    return [line.split()[-1] for line in p.stdout.splitlines() if line.strip()]


def window_sources():
    return sorted(p for p in WINDOW.glob("*.c") if "_test" not in p.name)


def build(log):
    """the program: (path, list of problems)"""
    probe = load_probe()
    problems = []
    objs = []
    (OUT / "obj").mkdir(parents=True, exist_ok=True)
    runtime_cc = literal(ROOT / "port" / "runtime" / "test.py", "RUNTIME_CC")
    for src in sorted((ROOT / "port" / "runtime").glob("*.c")):
        if "_test" in src.name:
            continue
        obj = OUT / "obj" / ("runtime_" + src.stem + ".o")
        p = run(runtime_cc + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("the runtime's %s did not compile" % src.name)
        objs.append(str(obj))
    compat = ROOT / "port" / "compat" / "msvc_runtime.c"
    if compat.exists():
        obj = OUT / "obj" / "compat_msvc_runtime.o"
        p = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-c", str(compat), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("the compiler layer's msvc_runtime.c did not compile")
        objs.append(str(obj))
    window_objs = []
    for src in window_sources():
        obj = OUT / "obj" / ("window_" + src.stem + ".o")
        p = run(RUNTIME_CC + ["-Werror", "-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("%s did not compile for Linux: %s" % (src.name, p.stderr.strip()[-600:]))
        window_objs.append(str(obj))
    test_obj = OUT / "obj" / "window_test.o"
    p = run(game_cxx(probe) + ["-Iport/runtime", "-c", "port/window/window_test.cpp", "-o", str(test_obj)], log)
    if p.returncode != 0:
        problems.append("window_test.cpp did not compile: %s" % p.stderr.strip()[-1500:])
    exe = OUT / "window_test"
    if not problems:
        p = run(LINK + [str(test_obj)] + window_objs + objs + ["-lpthread", "-ldl", "-o", str(exe)], log)
        if p.returncode != 0:
            problems.append("the test did not link: %s" % p.stderr.strip()[-1500:])
    return exe, window_objs, problems, probe


def windows_build(probe, log):
    """the window's C files compiled for Windows as port/link.py's Windows
    mode builds the port's other C files: (objects, problems)"""
    cc = getattr(probe, "WINDOWS_PORT_CC", None)
    headers = getattr(probe, "WINDOWS_HOST_HEADERS", "port/runtime/windows")
    if not cc:
        return [], ["port/probe.py names no Windows command (WINDOWS_PORT_CC)"]
    objs, problems = [], []
    (OUT / "windows").mkdir(parents=True, exist_ok=True)
    for src in window_sources():
        obj = OUT / "windows" / (src.stem + ".obj")
        cmd = [c for c in cc if c != "-w"] + ["-I" + headers, "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                                               "-c", str(src.relative_to(ROOT)), "-o", str(obj)]
        p = run(cmd, log)
        if p.returncode != 0:
            problems.append("%s did not compile for Windows: %s" % (src.name, p.stderr.strip()[-600:]))
        objs.append(str(obj))
    return objs, problems


def environment(mode, extra):
    root = OUT / "root" / mode
    if root.exists():
        shutil.rmtree(root)
    (root / "input").mkdir(parents=True)
    (root / "runtime").mkdir(mode=0o700)
    env = dict(os.environ)
    for name in list(env):
        if name in CLEARED or name.startswith("HALO2_PORT_WINDOW"):
            env.pop(name)
    env.update(HALO2_PORT_ROOT=str(root), HALO2_PORT_INPUT_DIR=str(root / "input"), XDG_RUNTIME_DIR=str(root / "runtime"),
               HALO2_PORT_GAMEPADS="0", LC_ALL="C")
    env.update(extra)
    driver = env.get("HALO2_PORT_WINDOW_DRIVER")
    if env.get("HALO2_PORT_WINDOW") == "1" and env.get("HALO2_PORT_WINDOW_LIBRARY") != ABSENT_LIBRARY:
        # the guard of this test: a window only on a driver that shows
        # nothing, or the X11 driver with no display to reach
        assert driver in SAFE_DRIVERS or (driver == "x11" and "DISPLAY" not in env), driver
        assert env.get("SDL_VIDEODRIVER") == driver
    for name in [n for n, v in env.items() if v is None]:
        env.pop(name)
    return env


def run_mode(exe, label, args, extra, log, expect_signal=None):
    env = environment(label, extra)
    try:
        p = subprocess.run([str(exe)] + args, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace",
                           timeout=300)
        out, err, status = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = e.stderr.decode(errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        status = "timeout"
    (OUT / (label + ".out")).write_text(out)
    (OUT / (label + ".err")).write_text(err)
    log.append("$ %s %s (%s)\n%s%s" % (exe.name, " ".join(args), label, out, err))
    checks = []
    for line in out.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            checks.append((m.group(1), m.group(2), m.group(3)))
    if expect_signal is None:
        checks.append(("PASS" if status == 0 and "\ndone 0" in "\n" + out else "FAIL", "run",
                       "%s: the program ends by itself, every check passed (status %s)" % (label, status)))
    else:
        checks.append(("PASS" if status == -expect_signal else "FAIL", "close",
                       "%s: the program ends by the interrupt signal, as at Ctrl+C (status %s)" % (label, status)))
    return checks, out, err


def window_lines(err):
    return [line for line in err.splitlines() if line.startswith("port window: ")]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--frame-file", metavar="FILE", help="a frame file of the graphics device to show and read back")
    ap.add_argument("--scale", type=int, default=1, help="the window's scale for --frame-file (default 1)")
    args = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    log = []
    checks = []
    exe, window_objs, problems, probe = build(log)
    win_objs, win_problems = windows_build(probe, log)
    for problem in problems + win_problems:
        checks.append(("FAIL", "build", problem))
    if not win_problems:
        checks.append(("PASS", "build", "the window's C files compile for Windows (%d objects)" % len(win_objs)))
    # the screens: nothing of the library or the system's window calls
    # imported, every defined name the window's own
    imported = sorted({s for obj in window_objs + win_objs if os.path.exists(obj) for s in symbols(obj, True)
                       if LOADED_NAME_RE.match(s)})
    checks.append(("PASS" if not imported else "FAIL", "screen",
                   "no object imports a window library or system window call (%s)" % (", ".join(imported) or "none")))
    foreign = sorted({s.lstrip("_") for obj in window_objs if os.path.exists(obj) for s in symbols(obj, False)
                      if not s.lstrip("_").startswith("port_window_")})
    checks.append(("PASS" if not foreign else "FAIL", "screen",
                   "every name the window defines begins with port_window_ (others: %s)" % (", ".join(foreign) or "none")))
    skipped = []
    if not problems:
        p = run([str(exe), "library"], log, env=environment("library", {}))
        has_library = "LIBRARY yes" in p.stdout
        print("window library %s: %s" % (LIBRARY, "found" if has_library else "not on this host"))
        on = {"HALO2_PORT_WINDOW": "1"}

        def driver(name):
            return dict(on, HALO2_PORT_WINDOW_DRIVER=name, SDL_VIDEODRIVER=name)

        c, out, err = run_mode(exe, "off", ["off"], {}, log)
        checks += c
        checks.append(("PASS" if not window_lines(err) else "FAIL", "fallback",
                       "off: the window says nothing when it is not asked for"))
        c, out, err = run_mode(exe, "no-library", ["no-library"], dict(on, HALO2_PORT_WINDOW_LIBRARY=ABSENT_LIBRARY), log)
        checks += c
        lines = window_lines(err)
        checks.append(("PASS" if len(lines) == 1 and "is not there" in lines[0] else "FAIL", "fallback",
                       "no-library: one line on the standard error says so (%d)" % len(lines)))
        if has_library:
            c, out, err = run_mode(exe, "no-display", ["no-display"], driver("x11"), log)
            checks += c
            lines = window_lines(err)
            checks.append(("PASS" if len(lines) == 1 and "no display" in lines[0] else "FAIL", "fallback",
                           "no-display: one line on the standard error says so (%d)" % len(lines)))
            for name in SAFE_DRIVERS:
                c, out, err = run_mode(exe, "frames-" + name, ["frames"], dict(driver(name), HALO2_PORT_WINDOW_SCALE="2"),
                                       log)
                checks += c
                lines = window_lines(err)
                checks.append(("PASS" if any(("video driver " + name) in line and "as a gamepad in port 0" in line
                                             for line in lines) else "FAIL", "port_window_present",
                               "frames-%s: the opening line names the driver, the map and the port" % name))
                c, out, err = run_mode(exe, "input-" + name, ["input"], driver(name), log)
                checks += c
            c, out, err = run_mode(exe, "map", ["map"], dict(driver("offscreen"), HALO2_PORT_WINDOW_MAP=MAP_LINES), log)
            checks += c
            lines = window_lines(err)
            checks.append(("PASS" if sum("binds nothing the window knows" in line for line in lines) == 2 else "FAIL",
                           "map", "map: each pair that binds nothing known is reported once (guide, a key not known)"))
            checks.append(("PASS" if any('map "test map" (6 bindings)' in line for line in lines) else "FAIL", "map",
                           "map: the opening line names the map that rules and its six bindings"))
            map_file = OUT / "keyboard-map.txt"
            map_file.write_text(MAP_FILE_LINES)
            c, out, err = run_mode(exe, "map-file", ["map-file"],
                                   dict(driver("offscreen"), HALO2_PORT_WINDOW_MAP_FILE=str(map_file)), log)
            checks += c
            extra = driver("offscreen")
            extra["HALO2_PORT_GAMEPADS"] = None  # the event-device backend on (an empty folder to search)
            c, out, err = run_mode(exe, "beside", ["beside"], extra, log)
            checks += c
            for label in ("close", "quit"):
                c, out, err = run_mode(exe, label, [label], driver("offscreen"), log, expect_signal=2)
                checks += c
                checks.append(("PASS" if any("the window was closed" in line for line in window_lines(err)) else "FAIL",
                               "close", "%s: one line says the window was closed" % label))
            for label, number in (("interrupt", 2), ("terminate", 15)):
                c, out, err = run_mode(exe, label, [label], driver("offscreen"), log, expect_signal=number)
                checks += [(state, "signals" if part == "close" else part, what.replace(
                    "the interrupt signal, as at Ctrl+C", "its signal's default action, as before the window"))
                    for state, part, what in c]
            if args.frame_file:
                c, out, err = run_mode(exe, "frame-file", ["frame-file", os.path.abspath(args.frame_file)],
                                       dict(driver("offscreen"), HALO2_PORT_WINDOW_SCALE=str(args.scale)), log)
                checks += c
                for line in out.splitlines():
                    if line.startswith("NOTE frame file"):
                        print(line[5:])
        else:
            skipped = ["no-display", "frames", "input", "map", "map-file", "beside", "close", "quit", "interrupt",
                       "terminate"] + \
                (["frame-file"] if args.frame_file else [])
    (OUT / "build.log").write_text("\n".join(log))
    parts = {}
    for state, part, what in checks:
        parts.setdefault(part, [0, 0])[0 if state == "PASS" else 1] += 1
        if state == "FAIL":
            print("FAIL %s %s" % (part, what))
    lines = ["%-24s %3d passing, %d failing" % (part, n[0], n[1]) for part, n in parts.items()]
    passing = sum(n[0] for n in parts.values())
    failing = sum(n[1] for n in parts.values())
    lines.append("all: %d checks passing, %d failing%s" % (
        passing, failing, ("; skipped (no window library on this host): " + ", ".join(skipped)) if skipped else ""))
    (OUT / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    sys.exit(1 if failing else 0)


if __name__ == "__main__":
    main()
