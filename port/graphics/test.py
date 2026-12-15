#!/usr/bin/env python3
"""port/graphics/test.py: builds the port's headless graphics device (the
graphics calls under port/graphics/), builds its test program the way the
game's objects are built (clang for the Microsoft ABI in ELF objects, the
platform layer's <xtl.h>), links them, runs the test, and counts the calls
whose checks all pass.

Run from the worktree root, with Python 3 and clang (no Wine):

    python3 port/graphics/test.py                # build, screen, test
    python3 port/graphics/test.py --compat DIR   # with another compiler layer

With a compiler layer that compiles the game's C headers (--compat), it
also runs game_graphics_test.cpp: the game's own texture, palette and
push buffer code (two src/ files) linked with the device.

It also runs record_test.cpp, the push recorder's checks (what the game
writes into the push buffer itself, recorded when HALO2_PORT_PUSH_RECORD
names a file), and frame_test.cpp, the frame's pixels (the clear within
the viewport, the game's own writes into the back buffer, the frame
presented), draw_test.cpp, the first geometry (immediate primitives
through the game's own built-in vertex program, drawn by the software
rasteriser and by the Vulkan pipeline) and pixel_test.cpp, the pixel
stage (textures, the game's pixel program words, the alpha test, the
blend, the cull mode, drawn as the game draws its loading text): once on the headless device and once with the Vulkan drawing
backend on (HALO2_PORT_GRAPHICS=vulkan, on the host's software Vulkan
device unless HALO2_PORT_VULKAN_DEVICE names another; a third run adds
the backend's own check, HALO2_PORT_GRAPHICS_CHECK, and a fourth the
check with the host device's blend, HALO2_PORT_VULKAN_HOST_BLEND, as a
host without ordered reads of its colour attachment has it), each run writing
one frame to a file; the files must be byte-identical and hold the
frame the test computed itself (draw_test.cpp also prints a checksum of
a frame of triangles with corners anywhere, which must be the same in
every run: the headless device is the Vulkan pipeline's reference). A host with no Vulkan device gets a line
saying the second run was not made (--require-vulkan makes that a
failure). And it runs two screens: every name the device defines for the game is
one the game's source uses, and each one's symbol is the one a game object
compiled with the platform headers references (name, calling convention,
argument bytes). Output goes to build/port/graphics/ (objects, the
program, its output, summary.txt).
"""

import argparse
import importlib.util
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
GRAPHICS = ROOT / "port" / "graphics"
OUT = ROOT / "build" / "port" / "graphics"

TESTS = ["device_test.cpp"]

# the push recorder's test (graphics_record.c, on with
# HALO2_PORT_PUSH_RECORD): its checks are the recorder's, not a call's
RECORD_TESTS = ["record_test.cpp"]

# the frame's pixels (graphics_target.c and the Vulkan drawing backend,
# graphics_vulkan.c): run on the headless device and with the backend on.
# Each run writes the frame with this number (the fourth the test
# presents: every byte value in every channel, and the game's pixels)
FRAME_TESTS = ["frame_test.cpp", "draw_test.cpp", "pixel_test.cpp"]

# the game's built-in vertex program, which draw_test.cpp runs: its words
# are read from the game's source (the array function_1c2e0 hands out
# when a shader has no program of its own) into a header in OUT
GAME_PROGRAM = ("src/unknown_01cf50.cpp", "g_43f2b0")
FRAME_FILE_NUMBER = 4
# the host's software Vulkan device, by a part of its name
SOFTWARE_VULKAN_DEVICE = "llvmpipe"

# tests that run the game's own graphics code on the device: the test and
# the game sources it links (they need the compiler layer's C headers, so
# they are skipped, and said so, when the layer cannot compile them)
GAME_TESTS = {"game_graphics_test.cpp": ["src/unknown_0158f0.cpp", "src/unknown_015d00.cpp"]}

# the device: host code for the host's own 32-bit ABI, built as
# port/runtime is (-mstackrealign: the game's code keeps the stack 4-byte
# aligned, the host's may assume 16 bytes), its floats in SSE registers
# (the software rasteriser rounds in single precision, as the drawing
# backend's device does; the game itself is built for SSE2). A literal
# list: the port's link reads it (port/link.py, folder_c_command).
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g",
              "-mstackrealign", "-msse2", "-mfpmath=sse", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-Wall", "-Wextra", "-Wno-unused-parameter",
              "-Iport/platform"]

# the runtime's files the device calls: the block of memory seen at two
# addresses (port/runtime/host_memory.h; graphics_memory.c maps the video
# memory with it) and the error word that file sets. They are built with
# the runtime's own command (port/runtime/test.py's RUNTIME_CC, read as
# port/link.py reads a folder's) and linked into every test program, as
# the whole game's link has them; they are no part of the name screens
RUNTIME_FILES = ["port/runtime/memory.c", "port/runtime/errors.c"]

# a game object: the port's clang command, taken from port/probe.py's own
# command() (the msvc-elf target, gnu++11, the fastcall default, the whole
# game's build, the probe's include path with --compat's layer), as
# port/library/test.py and port/link.py take it, so its flags cannot drift
# from the probe's; object code at -O1 in place of the syntax check
GAME_STD = "gnu++11"
GAME_OPT = "-O1"

LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]
# the device starts a thread (the vertical blank), loads the host's
# Vulkan loader by name when the drawing backend is asked for, and its
# vertex stage and rasteriser use the C library's float functions (the
# whole game's link, through the C++ driver, has that library already)
LINK_LIBS = ["-lpthread", "-ldl", "-lm"]

# the C++ names the device defines (the game declares their scopes itself),
# with the readable name the checks use and the expression a game object
# uses to reference each
CPP_NAMES = {
    "?MakeRequestedSpace@D3D@@YGPCKKK@Z": ("D3D::MakeRequestedSpace", "(void *)&D3D::MakeRequestedSpace"),
    "?SetFence@D3D@@YGKK@Z": ("D3D::SetFence", "(void *)&D3D::SetFence"),
    "?LazySetStateVB@CDevice@D3D@@QAEXK@Z": ("D3D::CDevice::LazySetStateVB", None),
    "?BlockOnResource@D3D@@YGXPAUD3DResource@@@Z": ("D3D::BlockOnResource", "(void *)&D3D::BlockOnResource"),
    "?FindSurfaceWithinTexture@PixelJar@D3D@@YGXPAUD3DPixelContainer@@KIPAPAEPAK222@Z":
        ("D3D::PixelJar::FindSurfaceWithinTexture", "(void *)&D3D::PixelJar::FindSurfaceWithinTexture"),
    "?m_PushSegmentSize@CDevice@D3D@@2KA": ("D3D::CDevice::m_PushSegmentSize", "(void *)&D3D::CDevice::m_PushSegmentSize"),
}

# the device's data the game reads and writes by its C name
DATA_NAMES = ["D3D__pDevice", "D3D__RenderState", "D3D__TextureState", "D3D__DirtyFlags",
              "D3DSIMPLERENDERSTATEENCODE"]

# lane 7's run order (port/link.py --run 30 --run-through, this round's
# scratch runs with each call noting its first use): the calls the game
# reaches, in that order. The first 23 are the start-up, up to where the
# run stops (the voice start-up, after the sound start-up fails); the
# rest are from a diagnostic run that got past the sound start-up into
# the frames.
RUN_ORDER = ["Direct3D_CreateDevice", "D3DDevice_Swap", "D3DDevice_Release", "Direct3D_SetPushBufferSize",
             "D3DDevice_CreatePalette2", "D3DPalette_Lock2", "D3DPalette_Unlock", "D3DDevice_SetPalette",
             "D3DDevice_SetShaderConstantMode", "D3DDevice_SetRenderState", "D3DDevice_SetTextureStageState",
             "D3DDevice_GetBackBuffer", "D3DDevice_GetDepthStencilSurface", "D3DDevice_CreateTexture2",
             "D3DTexture_GetSurfaceLevel2", "D3DResource_Register", "D3DTexture_LockRect",
             "D3DTexture_UnlockRect", "D3DVolumeTexture_LockBox", "D3DVolumeTexture_UnlockBox",
             "D3DCubeTexture_LockRect", "D3DCubeTexture_UnlockRect", "D3DDevice_SetVerticalBlankCallback",
             "D3DResource_Release", "D3DDevice_SetDepthClipPlanes", "D3DDevice_SetVertexShaderConstant",
             "D3DDevice_SetRenderTarget", "D3DDevice_SetViewport", "D3DDevice_Clear",
             "D3DDevice_SetVertexData4f", "D3DDevice_SetIndices", "D3DDevice_SetPixelShader",
             "D3DDevice_SetBackBufferScale", "D3DDevice_SetFlickerFilter", "D3DDevice_SetSoftDisplayFilter"]

COMPAT = "port/compat"


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


def game_cxx():
    """The probe's command for a game object without its file: port/probe.py
    loaded and its command() asked, with the settings port/link.py gives it
    for the port's compiler, -fsyntax-only replaced by -O1. When the
    compiler layer has no string.h yet (a seed copy named by --compat), an
    empty stand-in under build/ comes last on the include path, as
    build/port/shim does for headers no lane has written: <xtl.h> includes
    it, and the tests use nothing from it."""
    global _GAME_CXX
    if _GAME_CXX is None:
        sys.dont_write_bytecode = True
        spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
        probe = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(probe)
        settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target="msvc-elf",
                                      compat=COMPAT, platform="port/platform", host_dirs=[],
                                      game_build=True)
        cmd = probe.command(settings, "-", OUT)
        _GAME_CXX = [c for c in cmd[:-1] if c != "-fsyntax-only"] + [GAME_OPT]
        if not (ROOT / COMPAT / "string.h").exists():
            stand_in = OUT / "stand-in"
            stand_in.mkdir(parents=True, exist_ok=True)
            (stand_in / "string.h").write_text("/* empty stand-in: the compiler layer has no string.h yet */\n")
            _GAME_CXX += ["-I" + str(stand_in.relative_to(ROOT))]
    return list(_GAME_CXX)


_GAME_CXX = None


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


def build_device(log):
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    objs, ok = [], True
    for src in sorted(GRAPHICS.glob("*.c")):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0 or p.stderr.strip():
            print("device: %s: %s" % (src.name, "failed" if p.returncode else "warnings"))
            print(p.stderr.strip()[-3000:])
            ok = ok and p.returncode == 0 and not p.stderr.strip()
        objs.append(str(obj))
    return ok, objs


def runtime_cc():
    """the command the runtime's own files are built with: the RUNTIME_CC
    list in port/runtime/test.py (a literal), or the device's command
    without its float options when that file has none"""
    import ast
    path = ROOT / "port" / "runtime" / "test.py"
    try:
        for node in ast.parse(path.read_text()).body:
            if isinstance(node, ast.Assign) and any(isinstance(target, ast.Name) and target.id == "RUNTIME_CC"
                                                    for target in node.targets):
                return list(ast.literal_eval(node.value))
    except (OSError, SyntaxError, ValueError):
        pass
    return [c for c in RUNTIME_CC if c not in ("-msse2", "-mfpmath=sse")]


def build_runtime_files(log):
    """the runtime's files the device calls, as objects; None when one
    does not build"""
    objdir = OUT / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    cc, objs = runtime_cc(), []
    for name in RUNTIME_FILES:
        obj = objdir / ("runtime_" + pathlib.Path(name).stem + ".o")
        p = run(cc + ["-c", name, "-o", str(obj)], log)
        if p.returncode != 0:
            print("runtime: %s failed" % name)
            print(p.stderr.strip()[-3000:])
            return None
        objs.append(str(obj))
    return objs


def readable(symbol):
    """the name a check uses for an exported symbol, or None for host code"""
    m = re.match(r"^_([A-Za-z0-9_]+)@(\d+)$", symbol)
    if m:
        return m.group(1)
    if symbol in CPP_NAMES:
        return CPP_NAMES[symbol][0]
    if symbol in DATA_NAMES:
        return symbol
    return None


def game_source_words():
    words = set()
    for base in ("src", "include"):
        for path in (ROOT / base).rglob("*"):
            if path.suffix in (".c", ".cpp", ".h", ".hpp", ".inl") and path.is_file():
                words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", path.read_text(errors="replace")))
    return words


def screen_exports(objs, log):
    """every name the device exports is one the game's source uses, and each
    export's symbol is the one a game object built with the platform headers
    references"""
    exports = {}
    for obj in objs:
        for s in symbols(obj, True):
            name = readable(s)
            if name:
                exports[name] = s
    words = game_source_words()
    unused = sorted(n for n in exports if n.split("::")[-1] not in words)
    refs = OUT / "symbol_check.cpp"
    lines = ['/* generated by port/graphics/test.py: references every name the device defines,',
             '   through the declarations a game file sees */',
             '#include "../../../port/graphics/test.h"',
             'void symbol_check_member(D3D::CDevice *device) { device->LazySetStateVB(0); }',
             'void *symbol_check_table[] = {']
    for name, s in sorted(exports.items()):
        if s in CPP_NAMES:
            expression = CPP_NAMES[s][1]
            if expression:
                lines.append('\t%s,' % expression)
        else:
            lines.append('\t(void *)&%s,' % name)
    lines += ['};', '']
    refs.write_text("\n".join(lines))
    obj = OUT / "symbol_check.o"
    p = run(game_cxx() + ["-c", str(refs), "-o", str(obj)], log)
    if p.returncode != 0:
        print("symbol check: the reference file did not compile")
        print(p.stderr.strip()[-3000:])
        return exports, unused, sorted(exports)
    referenced = set(symbols(str(obj), False))
    mismatched = sorted(n for n, s in exports.items() if s not in referenced)
    return exports, unused, mismatched


def build_game_sources(sources, log):
    """compiles the game sources a game test links; returns their objects,
    or the first error when the compiler layer cannot compile one"""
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


def write_game_program():
    """OUT/game_program.h: the words of the game's built-in vertex program
    as the game's source has them; False when they are not found"""
    path, name = GAME_PROGRAM
    text = (ROOT / path).read_text(errors="replace")
    m = re.search(r"\b%s\[(\d+)\]\s*=\s*\{([^}]*)\}" % re.escape(name), text)
    if not m:
        return False
    words = re.findall(r"0x[0-9a-fA-F]+", m.group(2))
    if len(words) != int(m.group(1)):
        return False
    rows = ["\t" + ", ".join(words[i:i + 5]) + "," for i in range(0, len(words), 5)]
    (OUT / "game_program.h").write_text(
        "/* written by port/graphics/test.py: the game's built-in vertex program (%s in %s) */\n"
        "static DWORD const game_program[%d] = {\n%s\n};\n" % (name, path, len(words), "\n".join(rows)))
    return True


def run_test(test, objs, log, env=None, tag=None):
    """builds, links and runs one test program; env and tag give a run its
    own environment and its own output file"""
    src = GRAPHICS / test
    obj = OUT / (src.stem + ".o")
    exe = OUT / src.stem
    p = run(game_cxx() + ["-I", str(OUT), "-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
    if p.returncode != 0:
        print("%s: the test did not compile" % test)
        print(p.stderr.strip()[-3000:])
        return None
    p = run(LINK + [str(obj)] + objs + LINK_LIBS + ["-o", str(exe)], log)
    if p.returncode != 0:
        print("%s: the test did not link" % test)
        print(p.stderr.strip()[-3000:])
        return None
    try:
        p = run([str(exe)], log, timeout=300, env=env)
        output, status = p.stdout, p.returncode
        if p.stderr.strip():
            output += "".join("stderr: " + line + "\n" for line in p.stderr.splitlines())
    except subprocess.TimeoutExpired as e:
        output = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        status = "timeout"
    (OUT / (src.stem + ("-" + tag if tag else "") + ".out")).write_text(output)
    calls = {}
    for line in output.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            calls.setdefault(m.group(2), []).append((m.group(1), m.group(3)))
    return {"calls": calls, "status": status, "done": "\ndone " in "\n" + output, "output": output}


def picture_rows(path):
    """the pixels of a frame file (a 32-bit bitmap picture, bottom row
    first) as (width, height, bytes from the top row down), or None"""
    try:
        data = path.read_bytes()
    except OSError:
        return None
    if len(data) < 54 or data[:2] != b"BM" or int.from_bytes(data[28:30], "little") != 32:
        return None
    start = int.from_bytes(data[10:14], "little")
    width = int.from_bytes(data[18:22], "little")
    height = int.from_bytes(data[22:26], "little")
    if len(data) != start + width * height * 4:
        return None
    rows = [data[start + y * width * 4:start + (y + 1) * width * 4] for y in range(height)]
    return width, height, b"".join(reversed(rows))


def checksum(data):
    """frame_test.cpp's checksum of a frame's bytes"""
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def run_frame_tests(objs, log, report, require_vulkan):
    """frame_test.cpp on the headless device and with the Vulkan backend
    on; returns 0 when every check passes, both frame files hold the frame
    the test computed and the two files are the same bytes"""
    status = 0
    if not write_game_program():
        report.append("draw: the game's built-in vertex program was not found in %s" % GAME_PROGRAM[0])
        return 1
    for test in FRAME_TESTS:
        stem = pathlib.Path(test).stem
        files = {}
        drawn = {}
        apart = {}
        depth_words = {}
        for mode in ("headless", "headless-one-thread", "vulkan", "vulkan-check", "vulkan-host-blend", "headless-newest",
                     "vulkan-refused"):
            frame_file = OUT / ("%s-%s.bmp" % (stem, mode))
            if frame_file.exists():
                frame_file.unlink()
            env = dict(os.environ, HALO2_PORT_FRAME_FILE=str(frame_file))
            for name in ("HALO2_PORT_GRAPHICS", "HALO2_PORT_GRAPHICS_CHECK", "HALO2_PORT_FRAME_NUMBER",
                         "HALO2_PORT_VULKAN_HOST_BLEND", "HALO2_PORT_VULKAN_HOST_WEIGHING"):
                env.pop(name, None)
            # the software rasteriser's drawing threads: four (shared draws
            # whatever the host's processors), or the drawing thread alone,
            # whose frame must be the same bytes
            env["HALO2_PORT_RASTER_THREADS"] = "1" if mode == "headless-one-thread" else "4"
            if mode != "headless-newest":
                env["HALO2_PORT_FRAME_NUMBER"] = str(FRAME_FILE_NUMBER)
            if mode.startswith("vulkan"):
                env["HALO2_PORT_GRAPHICS"] = "vulkan"
                env.setdefault("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
            if mode in ("vulkan-check", "vulkan-host-blend"):
                # the image and the headless device's memory side by side,
                # compared at every presented frame
                env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
            if mode == "vulkan-host-blend":
                # a host device without ordered reads of its colour
                # attachment (the rasterization order attachment access
                # extension): the shaders leave the blend to the host
                # device's blend unit, which rounds in its own steps; the
                # checks allow that (a step or a few apart, where blended)
                env["HALO2_PORT_VULKAN_HOST_BLEND"] = "1"
            if mode == "vulkan-refused":
                # the switch on and no host device to be had: one note, and
                # the headless device's own paths go on
                env["HALO2_PORT_VULKAN_DEVICE"] = "no such device"
            # the visibility tests' log (HALO2_PORT_VISIBILITY_LOG): a line
            # for each test ended and each result read
            visibility_log = OUT / ("%s-%s-visibility.txt" % (stem, mode))
            if visibility_log.exists():
                visibility_log.unlink()
            if stem == "pixel_test":
                env["HALO2_PORT_VISIBILITY_LOG"] = str(visibility_log)
            # round 349: where each frame's time went (graphics_time.c), a
            # row per presented frame, on the headless device and on Vulkan
            times_file = OUT / ("%s-%s-times.tsv" % (stem, mode))
            if times_file.exists():
                times_file.unlink()
            env.pop("HALO2_PORT_GRAPHICS_TIMES", None)
            if mode in ("headless", "vulkan"):
                env["HALO2_PORT_GRAPHICS_TIMES"] = str(times_file)
            result = run_test(test, objs, log, env=env, tag=mode)
            if result is None:
                report.append("%s (%s): did not build" % (test, mode))
                return 1
            backend = next((line[8:] for line in result["output"].splitlines() if line.startswith("backend ")), "?")
            if mode in ("headless", "vulkan") and (mode == "headless" or backend.startswith("vulkan")):
                fine, what = frame_times_fine(times_file, mode, result)
                # round 349: the copies back to memory, by what asked for
                # them, add up to all of them
                notes = pathlib.Path(str(frame_file) + ".txt")
                lines = notes.read_text().splitlines() if notes.exists() else []
                total = [line.split("\t")[1] for line in lines
                         if line.startswith("copies of the backend's image to the memory\t")]
                by = [line.split("\t")[1] for line in lines if line.startswith("of them, by what asked: a lock,")]
                summed = bool(total) and bool(by) and int(total[0]) == sum(int(x) for x in by[0].split(", "))
                what += "; copies back to memory by what asked: %s" % (
                    "%s, adding up to %s" % (by[0], total[0]) if summed else "FAILS (%r, %r)" % (total, by))
                report.append("frame times (%s, %s): %s" % (test, mode, what))
                if not fine or not summed:
                    status = 1
            if stem == "pixel_test" and mode in ("headless", "vulkan", "vulkan-check") and \
                    (mode == "headless" or backend.startswith("vulkan")):
                # pixel_test.cpp's two tests: ended, then read in the other
                # order, 2,800 and 60,800 pixels, none waiting for a query
                rows = [line.split("\t") for line in visibility_log.read_text().splitlines()[1:]] \
                    if visibility_log.exists() else []
                ends = [row for row in rows if row[0] == "end"]
                reads = [(int(row[2]), int(row[4]), int(row[6])) for row in rows if row[0] == "read"]
                fine = len(ends) == 2 and reads == [(23, 2800, 0), (13, 60800, 0)]
                report.append("visibility log (%s, %s): %s" % (test, mode,
                    "2 tests ended, read as 2,800 and 60,800 pixels" if fine else "FAILS (%r)" % rows))
                if not fine:
                    status = 1
            if mode == "vulkan-refused":
                checks = result["calls"].get("frame", []) + result["calls"].get("depth", []) + \
                    result["calls"].get("draw", []) + result["calls"].get("pixel", [])
                good = sum(1 for state, _ in checks if state == "PASS")
                noted = sum(1 for line in result["output"].splitlines() if line.startswith("stderr: graphics: Vulkan backend off"))
                fine = backend == "headless" and checks and good == len(checks) and noted == 1 and \
                    result["status"] == 0 and result["done"]
                report.append("frame (%s, the switch on and no Vulkan device to be had): %s" % (
                    test, "one note and the headless device goes on, %d checks pass" % good if fine else
                    "FAILS (backend %s, %d of %d checks, %d notes)" % (backend, good, len(checks), noted)))
                if not fine:
                    status = 1
                continue
            if mode.startswith("vulkan") and not backend.startswith("vulkan"):
                note = next((line for line in result["output"].splitlines() if line.startswith("stderr: graphics:")), "")
                if result["status"] != 0 or not result["done"]:
                    # no backend line because the test stopped (its own
                    # output lost with it), not because the host has no
                    # Vulkan device: a failure
                    report.append("frame (%s, %s): FAILS: stopped early or failed (exit %s; %s)" % (
                        test, mode, result["status"], note[8:] or "no note"))
                    status = 1
                    continue
                report.append("frame (%s): NOT RUN on the Vulkan backend: this host gave none (%s)" % (
                    test, note[8:] or "no note"))
                if require_vulkan:
                    status = 1
                continue
            # the frame's colour ("frame"), its depth and stencil buffer
            # ("depth"), the draws ("draw") and the pixel stage ("pixel")
            checks = result["calls"].get("frame", []) + result["calls"].get("depth", []) + \
                result["calls"].get("draw", []) + result["calls"].get("pixel", [])
            depth_checks = result["calls"].get("depth", [])
            drawn[mode] = [line for line in result["output"].splitlines() if line.startswith("drawn ")]
            # round 346: the checksums of depth words the test prints
            # (pixel_test.cpp's light passes): the same in every way
            depth_words[mode] = [line for line in result["output"].splitlines() if line.startswith("depth words ")]
            apart[mode] = [line for line in result["output"].splitlines() if line.startswith("apart ")]
            good = sum(1 for state, _ in checks if state == "PASS")
            frames = {}
            for line in result["output"].splitlines():
                m = re.match(r"^frame (\d+) (\d+) (\d+) ([0-9a-f]{8})$", line)
                if m:
                    frames[int(m.group(1))] = (int(m.group(2)), int(m.group(3)), int(m.group(4), 16))
            picture = picture_rows(frame_file)
            if mode == "headless-newest":
                # without a frame number the first frame is written, then
                # the newest at most once a second: one of the test's frames
                held = picture is not None and any(
                    picture[:2] == shape[:2] and checksum(picture[2]) == shape[2] for shape in frames.values())
                report.append("frame file without a number (%s, headless): %s" % (
                    test, "holds a frame the test presented, byte for byte" if held else "FAILS"))
                if not held:
                    status = 1
                continue
            wanted = frames.get(FRAME_FILE_NUMBER)
            held = picture is not None and wanted is not None and picture[:2] == wanted[:2] and \
                checksum(picture[2]) == wanted[2]
            report.append("frame (%s, %s): %d checks pass (%d of them the depth buffer's, %d the draws', "
                          "%d the pixel stage's), %d fail; frame file: frame %d %s" % (
                test, backend + (", one drawing thread" if mode == "headless-one-thread" else "") +
                (", the host device's blend (as on a host without ordered attachment reads)"
                 if mode == "vulkan-host-blend" else ""), good, sum(1 for state, _ in depth_checks if state == "PASS"),
                sum(1 for state, _ in result["calls"].get("draw", []) if state == "PASS"),
                sum(1 for state, _ in result["calls"].get("pixel", []) if state == "PASS"), len(checks) - good,
                FRAME_FILE_NUMBER,
                "(%d x %d) holds the test's own frame byte for byte" % picture[:2] if held else "FAILS"))
            for state, what in checks:
                if state != "PASS":
                    report.append("  FAIL frame (%s): %s" % (mode, what))
            if good != len(checks) or not checks or not held or result["status"] != 0 or not result["done"]:
                status = 1
                if result["status"] != 0 or not result["done"]:
                    report.append("%s (%s): stopped early or failed (exit %s)" % (test, mode, result["status"]))
            files[mode] = frame_file
        if len(files) > 1:
            a = files["headless"].read_bytes()
            same = all(path.read_bytes() == a for path in files.values())
            report.append("frame files (%s): the headless device's and %s are %s (%d bytes)" % (
                test, run_names([mode for mode in files if mode != "headless"]),
                "byte-identical" if same else "DIFFERENT", len(a)))
            if not same:
                status = 1
        if "headless" in files and "headless-one-thread" in files:
            # the frame's notes (its counts) with four drawing threads and
            # with one: the same lines but the threads' own
            def counted(path):
                notes = pathlib.Path(str(path) + ".txt")
                # (round 349: and not the times, which differ from run to run)
                return [line for line in notes.read_text().splitlines()
                        if not line.startswith("draws shared between the drawing threads") and
                        not line.startswith("time:")] if notes.exists() else None
            threaded, alone = counted(files["headless"]), counted(files["headless-one-thread"])
            agree = threaded is not None and threaded == alone
            report.append("frame notes (%s): with four drawing threads and with one, %s" % (
                test, "the same counts (%d lines)" % len(threaded) if agree else "DIFFERENT counts"))
            if not agree:
                status = 1
        if any(depth_words.values()):
            first = depth_words.get("headless", [])
            same = bool(first) and all(lines == first for lines in depth_words.values())
            report.append("depth words (%s): %s in %s: %s" % (
                test, "the same" if same else "DIFFERENT", ", ".join(depth_words),
                "; ".join(line[12:] for line in first) if same else "; ".join(
                    "%s: %s" % (mode, " ".join(line[12:] for line in lines)) for mode, lines in depth_words.items())))
            if not same:
                status = 1
        if any(drawn.values()):
            # the frames with no copy of their own: the same in every run
            first = drawn.get("headless", [])
            others = [mode for mode in drawn if mode in ("vulkan", "vulkan-check") and mode in files]
            same = bool(first) and all(drawn[mode] == first for mode in others)
            # equal checksums are the whole frame byte for byte; else the run
            # with the check has counted the pixels apart (its own checks)
            report.append("drawn frames (%s): the headless device's checksum%s %s %s: %s%s" % (
                test, "s" if len(first) > 1 else "",
                ("equal" if same else "differ from") if len(first) > 1 else ("equals" if same else "differs from"),
                run_names(others) or "no other run's",
                "; ".join(line[6:] for line in first) or "none printed",
                "" if same else " (pixels apart, with the check: %s)" % "; ".join(
                    line[6:] for line in apart.get("vulkan-check", [])) or "?"))
            if not first:
                status = 1
            if "vulkan-host-blend" in files and drawn.get("vulkan-host-blend"):
                # the host device's blend: what its checks allowed, in pixels
                report.append("drawn frames (%s), the host device's blend (as on a host without ordered attachment "
                              "reads): %s %s" % (
                    test, "the same checksums" if drawn["vulkan-host-blend"] == first else "pixels apart, with the check:",
                    "" if drawn["vulkan-host-blend"] == first else
                    "; ".join(line[6:] for line in apart.get("vulkan-host-blend", [])) or "?"))
            if "headless-one-thread" in files:
                one = drawn.get("headless-one-thread", [])
                report.append("drawn frames (%s): with one drawing thread the headless device's checksum%s %s" % (
                    test, "s" if len(first) > 1 else "", ("are" if len(first) > 1 else "is") + " the same" if one == first
                    else "DIFFER: %s" % (
                        "; ".join(line[6:] for line in one) or "none printed")))
                if one != first:
                    status = 1
    return status


def frame_times_fine(path, mode, result):
    """round 349: the frame times' file (HALO2_PORT_GRAPHICS_TIMES) of a
    frame test's run: a header, then one row per presented frame numbered
    from 1, at least up to the frame the file was asked for; each row's
    parts add up to its time (within a microsecond each, the rounding);
    some time in the draws (the tests give no interval to wait for: the
    device's blank thread is not started); the backend's counts (render
    passes, framebuffer switches, barriers, copies) after the triangles,
    with render passes on Vulkan where there are draws and none headless;
    on Vulkan the host device waited, by the parts that asked, and on the headless
    device it never did while the software rasteriser drew. Returns
    (passes, the report's words)."""
    try:
        lines = path.read_text().splitlines()
    except OSError:
        return False, "FAILS (no file)"
    header = lines[0].split("\t") if lines else []
    counted = ["waits", "draws", "triangles", "passes", "switches", "barriers", "copies"]
    parts = header[2:-len(counted)]
    wanted = ["game", "push", "vertex", "draw", "record", "hash", "texture", "pipeline", "memory", "wait", "raster",
              "clear", "present", "check", "file", "pace"]
    if header[:2] != ["frame", "us"] or parts != wanted or header[-len(counted):] != counted:
        return False, "FAILS (header %r)" % header
    rows = []
    for line in lines[1:]:
        cells = line.split("\t")
        if len(cells) != len(header) or not all(c.isdigit() for c in cells):
            return False, "FAILS (row %r)" % line
        rows.append([int(c) for c in cells])
    numbers = [row[0] for row in rows]
    if not rows or numbers != list(range(1, len(rows) + 1)) or len(rows) < FRAME_FILE_NUMBER:
        return False, "FAILS (frames %r)" % numbers[:10]
    column = {name: i + 2 for i, name in enumerate(parts)}
    for row in rows:
        if abs(sum(row[2:2 + len(parts)]) - row[1]) > len(parts) + 1:
            return False, "FAILS (frame %d: parts %d us, frame %d us)" % (row[0], sum(row[2:2 + len(parts)]), row[1])
    total = lambda name: sum(row[column[name]] for row in rows)
    waits = sum(row[-7] for row in rows)
    draws = sum(row[-6] for row in rows)
    passes = sum(row[-4] for row in rows)
    drawing = total("draw") + total("record") + total("raster") + total("vertex")
    if mode == "vulkan":
        fine = waits > 0 and total("wait") > 0 and (draws == 0 or passes > 0)
    else:
        fine = waits == 0 and total("wait") == 0 and passes == 0 and (draws == 0 or total("raster") > 0)
    fine = fine and (draws == 0 or drawing > 0)
    words = "%d rows, one per presented frame; parts add up to each frame's time; %d draws, %d waits for the host " \
        "device, %d render passes; %s" % (len(rows), draws, waits, passes, ", ".join(
            "%s %.1f ms" % (name, total(name) / 1000.0) for name in parts if total(name)))
    return fine, words if fine else "FAILS (%s)" % words


def run_names(modes):
    """The other runs a frame is compared with, in words."""
    vulkan = ["with the check" if mode == "vulkan-check" else
              "with the check and the host device's blend" if mode == "vulkan-host-blend" else "plain"
              for mode in modes if mode.startswith("vulkan")]
    names = ["the Vulkan backend's (%s)" % " and ".join(vulkan)] if vulkan else []
    if "headless-one-thread" in modes:
        names.append("the headless device's with one drawing thread")
    return " and ".join(names)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compat", default="port/compat",
                    help="the compiler layer's folder, relative to the root (default port/compat)")
    ap.add_argument("--require-vulkan", action="store_true",
                    help="fail when the host gives the frame test no Vulkan device")
    args = ap.parse_args()
    global COMPAT
    COMPAT = args.compat.rstrip("/")
    OUT.mkdir(parents=True, exist_ok=True)
    log = []
    ok, objs = build_device(log)
    if not ok:
        (OUT / "test.log").write_text("\n".join(log))
        print("device: build failed (build/port/graphics/test.log)")
        return 1
    exports, unused, mismatched = screen_exports(objs, log)
    runtime_objs = build_runtime_files(log)
    if runtime_objs is None:
        (OUT / "test.log").write_text("\n".join(log))
        print("runtime: the files the device calls did not build (build/port/graphics/test.log)")
        return 1
    objs = objs + runtime_objs
    report = ["graphics device: %d names defined for the game (%d calls, %d data)" % (
        len(exports), len([n for n in exports if n not in DATA_NAMES and "m_PushSegmentSize" not in n]),
        len([n for n in exports if n in DATA_NAMES or "m_PushSegmentSize" in n]))]
    report.append("  not used by the game's source: %s" % (", ".join(unused) or "none"))
    report.append("  symbol not what a game object references: %s" % (", ".join(mismatched) or "none"))
    status = 0 if not unused and not mismatched else 1
    passing, failing, checks_pass, checks_fail = set(), set(), 0, 0
    for test in TESTS:
        result = run_test(test, objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        for call, checks in result["calls"].items():
            for state, _ in checks:
                if state == "PASS":
                    checks_pass += 1
                else:
                    checks_fail += 1
            if all(state == "PASS" for state, _ in checks):
                passing.add(call)
            else:
                failing.add(call)
        if result["status"] != 0 or not result["done"]:
            status = 1
            report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
        for call in sorted(failing):
            for state, what in result["calls"].get(call, []):
                if state == "FAIL":
                    report.append("  FAIL %s: %s" % (call, what))
    passing -= failing
    untested = sorted(n for n in exports if n not in passing and n not in failing)
    unknown = sorted(n for n in passing | failing if n not in exports)
    if failing or untested or unknown:
        status = 1
    report.append("run order: %s" % ", ".join("%s %s" % (n, "passes" if n in passing else "FAILS") for n in RUN_ORDER))
    report.append("all names: %d defined, %d passing their checks, failing: %s; untested: %s" % (
        len(exports), len([n for n in exports if n in passing]), ", ".join(sorted(failing)) or "none",
        ", ".join(untested) or "none"))
    if unknown:
        report.append("checks of names the device does not define: %s" % ", ".join(unknown))
    report.append("checks: %d pass, %d fail" % (checks_pass, checks_fail))
    for test in RECORD_TESTS:
        result = run_test(test, objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        checks = result["calls"].get("record", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        report.append("push record (%s): %d checks pass, %d fail" % (test, good, len(checks) - good))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL record: %s" % what)
        if good != len(checks) or not checks or result["status"] != 0 or not result["done"]:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    if run_frame_tests(objs, log, report, args.require_vulkan):
        status = 1
    for test, sources in GAME_TESTS.items():
        game_objs, error = build_game_sources(sources, log)
        if game_objs is None:
            report.append("%s: skipped, the compiler layer (%s) cannot compile the game's code: %s" % (
                test, COMPAT, error))
            continue
        result = run_test(test, game_objs + objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        game_pass = sum(1 for checks in result["calls"].values() for state, _ in checks if state == "PASS")
        game_fail = sum(1 for checks in result["calls"].values() for state, _ in checks if state != "PASS")
        functions = sorted(result["calls"])
        report.append("%s (the game's %s on the device): %d checks pass, %d fail; functions: %s" % (
            test, " and ".join(sources), game_pass, game_fail, ", ".join(
                "%s %s" % (f, "passes" if all(st == "PASS" for st, _ in result["calls"][f]) else "FAILS")
                for f in functions)))
        for f in functions:
            for state, what in result["calls"][f]:
                if state != "PASS":
                    report.append("  FAIL %s: %s" % (f, what))
        if game_fail or result["status"] != 0 or not result["done"]:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    (OUT / "summary.txt").write_text("\n".join(report) + "\n")
    (OUT / "test.log").write_text("\n".join(log))
    print("\n".join(report))
    return status


if __name__ == "__main__":
    sys.exit(main())
