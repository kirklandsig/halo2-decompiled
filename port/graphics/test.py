#!/usr/bin/env python3
"""port/graphics/test.py: every test of the port's graphics device.

Run from the worktree's root, with Python 3 and clang (no Wine):

    python3 port/graphics/test.py                  # build, screen, test
    python3 port/graphics/test.py --compat DIR     # with another compiler layer
    python3 port/graphics/test.py --require-vulkan # a host with no Vulkan device is a failure

It builds the device (the C files here), and the usual 32-bit C++ tests as the game's objects are built: clang for the
Microsoft ABI in ELF objects, over the platform layer's <xtl.h>. A test prints a line for each check. Many run on the
headless device and on the Vulkan backend (the host's software device, unless HALO2_PORT_VULKAN_DEVICE names another),
and leave the same pictures, byte for byte. A test that finds no Vulkan device says so in its line. No run opens a
window that can be seen.

This file has the device's calls, its parts in C, the software drawing's faults, the list of what the device passes
over, and the game's own texture and push buffer code on the device. The other tests are in the files beside it:

    frame_tests.py      the frame's pixels, with every setting that must not change them
    picture_tests.py    one part of the drawing each, the same picture on every path
    shape_tests.py      pipelines made ahead of their draws
    code_tests.py       the driver's finished code kept from start to start
    watch_tests.py      a card lost, memory running out, long runs, frames left out
    card_tests.py       other cards than this computer's, and what a player is told
    second_tests.py     a second thread for the drawing, and checks for races
    alone_tests.py      host tests, most of which include the file they check
    graphics_tools.py   what they all use

Start at main. It calls build_all to build the shared files, then runs the functions in PARTS in report order.

Two checks cover the names the device exports for the game. The first looks for each unqualified name as a word
in the game's source or headers. The second compiles a file that references the exports through test.h.
It compares the resulting symbol names, including calling conventions and argument sizes where encoded.
Output goes to build/port/graphics/ (objects, programs, their output, summary.txt, test.log).
"""

import argparse
import concurrent.futures
import importlib.util
import os
import pathlib
import re
import sys

# (other folders' tests load this file by its path)
sys.path += [str(folder) for folder in pathlib.Path(__file__).resolve().parents[:2]]
sys.path.append(str(pathlib.Path(__file__).resolve().parents[2] / "tools"))
import graphics_tools  # noqa: E402
import source_tree  # noqa: E402  (tools/source_tree.py)
import test_settings  # noqa: E402  (port/test_settings.py)
from alone_tests import run_alone_tests  # noqa: E402
from card_tests import (
    run_cardless_test, run_layer_test, run_least_test, run_light_test, run_made_test, run_rules_test, run_told_test,
    write_layer_headers)
from code_tests import run_code_test
from frame_tests import run_frame_tests
from graphics_tools import (
    GRAPHICS, OUT, ROOT, SOFTWARE_VULKAN_DEVICE, WATCHED, WATCH_FILE, build_device, build_game_sources,
    build_runtime_files, build_test, build_watch, build_window_archive, game_cxx, run, run_host_test, run_test,
    run_test_program, symbols)
from picture_tests import (
    backend_name, run_combine_test, run_depth_test, run_division_test, run_merge_test, run_outside_test, run_sides_test,
    run_spread_test, run_stipple_test, run_water_test)
from second_tests import run_race_test, run_second_test
from shape_tests import run_levels_test, run_own_test, run_shapes_test, shape_vulkan_settings
from watch_tests import run_behind_test, run_frames_test, run_room_test, run_watch_test

# main keeps the caller's choice of Vulkan device and whether a second thread draws.
# Tests must also work with the second thread enabled. Runs that use test_settings.fresh()
# drop both settings unless they put them back.
KEPT_SETTINGS = ("HALO2_PORT_VULKAN_DEVICE", "HALO2_PORT_SECOND_THREAD")

CALLS_TEST = "device_test.cpp"      # every call the game makes
RECORD_TEST = "record_test.cpp"     # the push recorder (graphics_record.c, HALO2_PORT_PUSH_RECORD)

# the device's own parts tested in C: (test, the second word of its PASS and FAIL lines, how the line with its counts
# begins, its title in the report). They lie one folder down. port/link.py skips tests by name even directly in a
# folder of port/
HOST_TESTS = (
    ("host/program_test.c", "program", "random programs ", "vertex stage on random programs"),
    ("host/wide_test.c", "wide", "random records ", "triangles' records in one pass on random triangles"),
    ("host/stream_test.c", "stream", "random streams ",
     "vertex streams read into the vertex stage's rows on random attributes"),
    ("host/limits_test.c", "limits", "limits checked ", "the device at its limits"),
    ("host/boundaries_test.c", "boundaries", "boundaries checked ", "push vertices, texture levels and queued reads"),
    ("host/shapes_test.c", "shapes", "random runs ", "the shapes kept from run to run"),
    ("host/decode_test.c", "decode", "random textures ", "a texture's texels as bytes"),
    ("host/stages_test.c", "stages", "stages checked ", "texture stages and their state"),
    ("host/code_test.c", "code", "code tries ", "the driver's code kept from run to run"),
    ("host/fraction_test.c", "fraction", "fraction words ", "a depth word's fraction, the exact inverse and root"),
    ("host/half_test.c", "half", "half precision: ", "what the lighter way's shaders leave to half precision"),
    ("host/slow_test.c", "slow", "slow frames' lines", "the lines for slow frames"),
    ("host/blank_test.c", "blank", "waits for a blank", "the game's wait for the display"),
    ("host/threads_end_test.c", "threads-end", "threads ended ", "the drawing threads' end when an app stops the game"))

# checks of single places in the drawing (faults_test.cpp), a run of the program for each part: on the headless device
# with eight drawing threads, and on the backend the parts that say something of it (room, rows, wrap and half are the
# software queue's). A literal: port/macos/graphics/build.py reads it
FAULTS_TEST = "faults_test.cpp"
FAULTS_PARTS = {"headless": ["filter", "kill", "caster", "room", "rows", "wrap", "half", "sliver", "zcut", "rain", "blue", "range", "sum",
                             "self", "bias", "nowhere", "busy", "tint", "strips", "larger", "border", "counted"],
                "vulkan": ["filter", "kill", "caster", "sliver", "zcut", "rain", "blue", "range", "sum", "self", "bias", "nowhere",
                           "busy", "tint", "strips", "larger", "border", "counted"]}

# the game's built-in vertex program, which draw_test.cpp and others run: its words are read from the game's source (the
# array vertex_shader_get_program hands out when the tag is NONE and the index is 0) into a header in OUT
# (port/macos/graphics/build.py reads this line)
GAME_PROGRAM = ("render_device.cpp", "g_vertex_shader_builtin_code")

# the test that runs the game's own graphics code on the device, and the game's sources it links
GAME_TESTS = {"game_graphics_test.cpp": [source_tree.path_of("texture_creation.cpp"),
                                         source_tree.path_of("push_buffer_reserve.cpp")]}

# the device's C files: host code for the host's own 32-bit ABI, as port/runtime's (-mstackrealign: the game keeps the
# stack aligned to 4 bytes, the host's code may assume 16), its floats in SSE registers, as the software drawing rounds in
# single precision like the backend's device. A literal list: port/link.py reads it (folder_c_command)
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g",
              "-mstackrealign", "-msse2", "-mfpmath=sse", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64",
              "-Wall", "-Wextra", "-Wno-unused-parameter",
              # (every program with these files is linked with -no-pie: a register more for the code, 1.4 to 1.8% less of it run)
              "-fno-pic", "-Iport/platform"]

# the C++ names the device defines (the game declares their scopes itself), with the readable name the checks use and
# the expression a game object uses to reference each. None marks a member function, which screen_exports references
# with a call of its own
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

# the calls the game makes up to its first frames, in the order it first makes them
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


def run_windows_compile(_objs, log, report):
    """the device's files as the Windows build compiles them (the probe's command, the runtime's stand-in headers): a call
    those headers do not declare shows here, not at the next Windows link; returns 0 when all compile"""
    spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    folder = OUT / "windows"
    folder.mkdir(parents=True, exist_ok=True)
    cc = list(probe.WINDOWS_PORT_CC) + ["-I" + probe.WINDOWS_HOST_HEADERS]
    sources = sorted(GRAPHICS.glob("*.c"))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = list(pool.map(lambda src: run(cc + ["-c", src.relative_to(ROOT).as_posix(), "-o", str(folder / (src.stem + ".obj"))],
                                            log), sources))
    wrong = [(src, p) for src, p in zip(sources, got) if p.returncode != 0]
    report.append("compiled for Windows: %d of %d files" % (len(sources) - len(wrong), len(sources)))
    for src, p in wrong:
        report.append("  FAIL windows: %s: %s" % (src.name, next(iter(p.stderr.strip().splitlines()), "no message")))
    return 1 if wrong else 0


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
    for path in source_tree.by_name().values():
        words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", (ROOT / path).read_text(errors="replace")))
    return words


def screen_exports(objs, log):
    """Return the exports, names absent from the game's source and headers, and symbols that fail to match.

    Look for the last part of each name as a word. Compile a reference file with test.h to check
    the symbols. If compilation fails, report every export as a mismatch.
    """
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


def write_game_program(folder=None):
    """Write the game's built-in vertex program to game_program.h in folder (default OUT) and return True.
    Copy the hexadecimal words from the game's source. Return False if the array is missing
    or the number of words differs from its declared size."""
    file, name = GAME_PROGRAM
    path = source_tree.path_of(file)
    text = (ROOT / path).read_text(errors="replace")
    m = re.search(r"\b%s\[(\d+)\]\s*=\s*\{([^}]*)\}" % re.escape(name), text)
    words = re.findall(r"0x[0-9a-fA-F]+", m.group(2)) if m else []
    if not m or len(words) != int(m.group(1)):
        return False
    rows = ["\t" + ", ".join(words[i:i + 5]) + "," for i in range(0, len(words), 5)]
    if folder is None:
        folder = OUT
    (folder / "game_program.h").write_text(
        "/* written by port/graphics/test.py: the game's built-in vertex program (%s in %s) */\n"
        "static DWORD const game_program[%d] = {\n%s\n};\n" % (name, path, len(words), "\n".join(rows)))
    return True


def write_pixel_headers(folder):
    """Give small_tests.py the headers of the 64-bit layer tests without building the device."""
    write_layer_headers(folder / "layer")
    if not write_game_program(folder):
        raise ValueError("%s: %s was not found" % GAME_PROGRAM)


# trap out-of-range floating-point conversions to integers and pointer arithmetic overflow in the device
STOPS_CC = ["-fsanitize=float-cast-overflow,pointer-overflow", "-fsanitize-trap=all"]


def run_stops_tests(objs, log, report):
    """Run the host C tests on a build of the device made with STOPS_CC. It traps floating-point conversions outside
    the integer range and pointer arithmetic overflow. Return 0 when every test passes."""
    objdir = OUT / "obj-stops"
    objdir.mkdir(parents=True, exist_ok=True)

    def one(src):
        obj = objdir / (src.stem + ".o")
        p = run(RUNTIME_CC + STOPS_CC + ["-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
        return str(obj) if p.returncode == 0 else None
    sources = sorted(GRAPHICS.glob("*.c"))
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        built = list(pool.map(one, sources))
    if None in built:
        report.append("the host C tests on a build that stops at a bad number: did not build")
        return 1
    device = set(src.stem + ".o" for src in sources)
    built += [o for o in objs if pathlib.Path(o).name not in device]
    tests = [test for test, _, _, _ in HOST_TESTS]
    with concurrent.futures.ThreadPoolExecutor(len(tests)) as pool:
        got = list(pool.map(lambda test: run_host_test(test, built, log, "-stops"), tests))
    wrong = []
    for (test, kind, _, _), result in zip(HOST_TESTS, got):
        if result is None:
            wrong.append("%s: did not build" % test)
            continue
        if not result["checks"].get(kind):
            wrong.append("%s: no %s checks" % (test, kind))
        wrong.extend("%s: %s" % (test, what) for checks in result["checks"].values() for state, what in checks if state != "PASS")
        if result["status"] != 0 or not result["done"]:
            wrong.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    report.append("the host C tests on a build that stops at a number no whole one holds and at an address past the end: %d "
                  "tests, %d wrong" % (len(tests), len(wrong)))
    for line in wrong[:20]:
        report.append("  FAIL stops: %s" % line)
    return 1 if wrong else 0


def set_vulkan_environment(env):
    """Select the requested Vulkan device and keep any thread limit set by the caller."""
    env.update(shape_vulkan_settings())
    env.setdefault("LP_NUM_THREADS", "4")


def counted(checks):
    """(how many pass, how many fail)"""
    good = sum(1 for state, _ in checks if state == "PASS")
    return good, len(checks) - good


def output_with_errors(output, errors):
    """Append each diagnostic with a prefix so it cannot be mistaken for a check."""
    return output + "".join("stderr: " + line + "\n" for line in errors.splitlines())


def checks_in_output(output, status):
    """Return the pass count, failures in order and whether the run exited cleanly with checks
    and a line starting with done 0."""
    checks = re.findall(r"^(PASS|FAIL) (.*)$", output, re.M)
    failed = [what for state, what in checks if state == "FAIL"]
    complete = status == 0 and "\ndone 0" in output and bool(checks)
    return len(checks) - len(failed), failed, complete


def run_faults_test(objs, log, report):
    """Run faults_test.cpp once for each part listed in FAULTS_PARTS.
    Skip the Vulkan results if no part reports a Vulkan backend.
    Return 0 if every remaining part finishes with all its checks passing."""
    exe = build_test(FAULTS_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % FAULTS_TEST)
        return 1

    def one(job):
        mode, part = job
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "8"
        if mode == "vulkan":
            set_vulkan_environment(env)
        output, errors, status = run_test_program([exe, part], env)
        output = output_with_errors(output, errors)
        (OUT / ("%s-%s-%s.out" % (exe.name, mode, part))).write_text(output)
        return output, status

    jobs = [(mode, part) for mode in FAULTS_PARTS for part in FAULTS_PARTS[mode]]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    failed = 0
    for mode in FAULTS_PARTS:
        lines, bad = [], []
        passed = failed_checks = 0
        backends = [backend_name(got[mode, part][0].splitlines()) for part in FAULTS_PARTS[mode]]
        if mode == "vulkan" and all(b == "headless" for b in backends) and all(
                checks_in_output(*got[mode, part])[2] for part in FAULTS_PARTS[mode]):
            report.append("single places in the drawing (%s, vulkan): NOT RUN: no Vulkan here" % FAULTS_TEST)
            continue
        for part in FAULTS_PARTS[mode]:
            output, status = got[mode, part]
            good, failures, complete = checks_in_output(output, status)
            passed += good
            failed_checks += len(failures)
            lines += ["  FAIL %s" % what for what in failures]
            if not complete or failures:
                bad.append(part)
                if status == "timeout" or "\ndone " not in output:
                    lines.append("  %s: stopped early or failed (exit %s)" % (part, status))
        report.append("single places in the drawing (%s, %s): %d parts, %d checks pass, %d fail%s" % (
            FAULTS_TEST, mode, len(FAULTS_PARTS[mode]), passed, failed_checks,
            "; parts failing: " + ", ".join(bad) if bad else ""))
        report += lines
        failed += len(bad)
    return 1 if failed else 0


# Test the device's list of states the game sets and the device passes over
# (passed_test.cpp and graphics_passed.c).
# Run the same scene on the headless device and on Vulkan. Send the list to a file or to standard
# error. Turn the count off by leaving the setting unset or setting it to "0". The pixels must agree.
# Stop the program without running its exit handlers to simulate an abrupt end.
# A list written during the run must survive. As a control, a list written only at exit must be absent.
# Check the rules against the other files. A state marked as read must appear by name in a reference
# to its table. A state marked as unread must have no such reference. Writes count too.
# Guard against an incomplete table or report even if the remaining entries agree.
MIN_PASSED_RULES = 40
MIN_PASSED_ROWS = 10
PASSED_TEST = "passed_test.cpp"
PASSED_FILE = "graphics_passed.c"
PASSED_SETTING = "HALO2_PORT_PASSED_OVER"
PASSED_BEFORE = "passed over\tthe list of the time before\n"
PASSED_MODES = ("headless", "vulkan")
PASSED_NOT_READ = ("HOW_FIXED", "HOW_OWN", "HOW_UNUSED")
PASSED_ROWS = (("render state", "D3DRS_FILLMODE", "not read", "0x1b01: 2 sets, 5 draws"),
               ("render state", "D3DRS_SRCBLEND", "read, but not with this value", "0x309: 2 sets, 2 draws"),
               ("render state", "a state the game's source does not name", "not read", "0x7: 1 sets, 1 draws"),
               ("stage state 0", "D3DTSS_COLORKEYOP", "not read", "0x1: 2 sets, 3 draws"),
               ("stage state 0", "D3DTSS_ADDRESSU", "read, but not with this value", "0x7: 1 sets, 1 draws"),
               ("render state", "D3DRS_DEPTHCLIPCONTROL", "read before the game set it", "draws 2"))


def passed_rules():
    """Return the number of rules checked and the names whose rules disagree with the source.
    Check whether the other files refer to each state by name in its table. Writes count too.
    Skip HOW_PROGRAM rules because the setter stores those values in the pixel program or its final constants."""
    text = (GRAPHICS / PASSED_FILE).read_text()
    others = "\n".join(path.read_text() for path in sorted(GRAPHICS.glob("graphics*.[ch]")) + sorted(GRAPHICS.glob("vulkan/*.h"))
                       if path.name != PASSED_FILE)
    rules, differ = 0, []
    for table, read in (("render", r"D3D__RenderState\[%s\]"), ("stage", r"D3D__TextureState\[[^\]]*\]\[%s\]")):
        body = re.search(r"port_passed_%s_rules\[\] = \{(.*?)\n\};" % table, text, re.S)
        for name, how in re.findall(r"\{ (D3D[A-Z0-9_]+), (HOW_[A-Z]+),", body.group(1) if body else ""):
            if how == "HOW_PROGRAM":
                continue        # a word of the pixel program: the state's setter moves it there by its number
            rules += 1
            if bool(re.search(read % name, others)) != (how not in PASSED_NOT_READ):
                differ.append(name)
    return rules, differ


# Check that the rules agree with named references to the state tables in the other files.
def check_passed_rules_match_reads(report):
    rules, differ = passed_rules()
    report.append("what the device passes over, its rules against the files that read the states (%s): %d rules, "
                  "differing: %s" % (PASSED_FILE, rules, ", ".join(differ) or "none"))
    return 1 if differ or rules < MIN_PASSED_RULES else 0


# Return the environment for one run of passed_test.cpp and prepare its files.
# mode is the backend and word the program's argument. setting is the value of PASSED_SETTING, and every is the number
# of draws between two writes of the list. None leaves either unset. Remove the files of an earlier run, and write the
# previous list for the full disk test.
def prepare_passed_run(mode, word, setting, every):
    env = test_settings.fresh()
    if mode == "vulkan":
        set_vulkan_environment(env)
    if setting is not None:
        env[PASSED_SETTING] = setting
    if every is not None:
        env[PASSED_SETTING + "_EVERY"] = every
    if setting not in (None, "0", "1"):
        for old in (pathlib.Path(setting), pathlib.Path(setting + ".part"), pathlib.Path(setting + ".last")):
            old.unlink(missing_ok=True)
    if word == "full":
        pathlib.Path(setting).write_text(PASSED_BEFORE)
    return env


# Run the scene with each setting on one backend and save each run's output.
def run_passed_cases(exe, mode):
    runs = {}
    cases = (("file", "on", str(OUT / ("passed-%s.txt" % mode)), None),
             ("error", "on", "1", None),
             ("unset", "off", None, None),
             ("zero", "off", "0", None),
             ("going", "stop", str(OUT / ("passed-%s-going.txt" % mode)), "1"),
             ("end", "stop", str(OUT / ("passed-%s-end.txt" % mode)), "0"),
             ("beside", "beside", str(OUT / ("passed-%s-beside.txt" % mode)), "1"),
             ("full", "full", str(OUT / ("passed-%s-full.txt" % mode)), "0"),
             ("nowhere", "on", str(OUT / "no-such-folder" / "passed.txt"), None))
    for name, word, setting, every in cases:
        env = prepare_passed_run(mode, word, setting, every)
        output, errors, status = run_test_program([exe, word], env)
        runs[name] = output, errors, status
        (OUT / ("%s-%s-%s.out" % (exe.name, mode, name))).write_text(output_with_errors(output, errors))
    return runs


# Count the program's checks and report any failures or early stops in run order.
def count_passed_checks(runs, lines):
    good, bad = 0, 0
    for name, (out, _, status) in runs.items():
        passed, failures, complete = checks_in_output(out, status)
        good += passed
        bad += len(failures)
        lines += ["  FAIL (%s) %s" % (name, what) for what in failures]
        if not complete:
            lines.append("  %s: stopped early or failed (exit %s)" % (name, status))
    return good, bad


# Check the first and last lines and the mark on every line of a list.
def passed_list_is_whole(rows):
    return (bool(rows) and rows[0].startswith("passed over\tthe list") and rows[-1] == "passed over\tend of the list"
            and all(line.startswith("passed over\t") for line in rows))


# Check that the list gives the expected counts for the states in PASSED_ROWS.
def check_passed_rows_match_scene(where, rows, lines):
    if not any("stages with a texture format not read, stages in a texture mode not run" in line for line in rows):
        lines.append("  the list in %s does not count unread formats and modes by stage" % where)
    for table, state, kind, counted in PASSED_ROWS:
        counts = re.compile(r"\b" + re.escape(counted) + r"\b")
        if not any(line.split("\t")[1:2] == [table] and state in line and kind in line and counts.search(line)
                   for line in rows):
            lines.append("  the list in %s has no row: %s, %s, %s, %s" % (where, table, state, kind, counted))


# Use the run that writes only at exit to check that stopping bypassed the exit handler.
def check_stop_skips_exit_write(at_end, lines):
    if at_end.exists():
        lines.append("  control: a program stopped with the list written at its end alone left one all the same")


# Check that writing at each draw left no unfinished file when the program stopped.
def check_stop_leaves_no_partial_list(going, lines):
    if pathlib.Path(str(going) + ".part").exists():
        lines.append("  a stopped program left the half-written list beside its file")


# Check that the choice of output leaves every line of the list unchanged.
def check_passed_file_matches_stderr(in_file, on_error, lines):
    if in_file != on_error:
        lines.append("  the list in the file and on the standard error differ")


# Check the three lists and compare the file with standard error.
# The last draw of the stopped run completes the counts in PASSED_ROWS, so its periodic list must have those rows too.
def check_passed_lists(mode, runs, lines):
    listed = OUT / ("passed-%s.txt" % mode)
    in_file = listed.read_text().splitlines() if listed.exists() else []
    on_error = [line for line in runs["error"][1].splitlines() if line.startswith("passed over\t")]
    going, at_end = OUT / ("passed-%s-going.txt" % mode), OUT / ("passed-%s-end.txt" % mode)
    stopped = going.read_text().splitlines() if going.exists() else []
    check_stop_skips_exit_write(at_end, lines)
    check_stop_leaves_no_partial_list(going, lines)
    for where, rows in (("the file", in_file), ("the standard error", on_error), ("a stopped program's file", stopped)):
        if len(rows) < MIN_PASSED_ROWS or not passed_list_is_whole(rows):
            lines.append("  the list in %s is not whole (%d lines)" % (where, len(rows)))
        check_passed_rows_match_scene(where, rows, lines)
    check_passed_file_matches_stderr(in_file, on_error, lines)


# Check that the list set aside at exit is whole and stays the last one.
# Another thread ends the program while the drawing thread still tries to write at every draw.
def check_thread_exit_leaves_one_final_list(mode, lines):
    beside, last, part = (OUT / ("passed-%s-beside.txt%s" % (mode, end)) for end in ("", ".last", ".part"))
    rows = last.read_text().splitlines() if last.exists() else []
    if not passed_list_is_whole(rows):
        lines.append("  the list of a program that another thread ended is not whole (%d lines)" % len(rows))
    if beside.exists() or part.exists():
        lines.append("  a program that another thread ended wrote its list again after the last one")


# Check that each run that cannot write the list says so exactly once.
def check_write_failure_is_reported_once(runs, lines):
    for name in ("nowhere", "full"):
        if len(re.findall(r"^graphics: the list of what the device passes over .* could not be written$", runs[name][1],
                          re.M)) != 1:
            lines.append("  %s: a list that cannot be written: no line says so, or more than one" % name)


# Check that a full disk leaves the previous list intact and no partial replacement.
def check_full_disk_preserves_previous_list(mode, lines):
    kept, part = (OUT / ("passed-%s-full.txt%s" % (mode, end)) for end in ("", ".part"))
    if not kept.exists() or kept.read_text() != PASSED_BEFORE or part.exists():
        lines.append("  a full disk: the list of the time before is gone, or half a new one stands beside it")


# Check that both ways of turning the count off suppress the list.
def check_disabled_count_writes_no_list(runs, lines):
    for name in ("unset", "zero"):
        if "passed over\t" in runs[name][0] + runs[name][1]:
            lines.append("  %s: a list was written with the count off" % name)


# Check that the scene's sample pixels are the same in every run.
def check_counting_preserves_pixels(runs, lines):
    pixels = {name: re.findall(r"^note pixel (.*)$", out, re.M) for name, (out, _, _) in runs.items()}
    if not pixels["file"] or any(pixels[name] != pixels["file"] for name in pixels):
        lines.append("  the scene's pixels differ between the runs: %s" % pixels)


# Check the results for one backend and put its totals before the failure messages.
def report_passed_runs(mode, runs, report):
    lines = []
    good, bad = count_passed_checks(runs, lines)
    check_passed_lists(mode, runs, lines)
    check_thread_exit_leaves_one_final_list(mode, lines)
    check_write_failure_is_reported_once(runs, lines)
    check_full_disk_preserves_previous_list(mode, lines)
    check_disabled_count_writes_no_list(runs, lines)
    check_counting_preserves_pixels(runs, lines)
    report.append("what the device passes over (%s, %s): %d runs, %d checks pass, %d fail; the list's file and "
                  "its rows, the same pixels counted or not, the list of a stopped program: %s" % (
                      PASSED_TEST, mode, len(runs), good, bad, "FAIL" if lines else "fine"))
    report += lines
    return 1 if lines or bad else 0


def run_passed_test(objs, log, report):
    """Check the rules and run passed_test.cpp with the count on and off. Return 0 when all checks pass."""
    failed = check_passed_rules_match_reads(report)
    exe = build_test(PASSED_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % PASSED_TEST)
        return 1
    for mode in PASSED_MODES:
        runs = run_passed_cases(exe, mode)
        if mode == "vulkan" and all(backend_name(out.splitlines()) == "headless" and checks_in_output(out, status)[2]
                                    for out, _, status in runs.values()):
            report.append("what the device passes over (%s, vulkan): NOT RUN: no Vulkan here" % PASSED_TEST)
            continue
        if report_passed_runs(mode, runs, report):
            failed = 1
    return failed


def judged(test, result, checks, report):
    """whether a test ran to its end with every check passing. Report an early stop or a failed exit."""
    whole = result["status"] == 0 and result["done"]
    if not whole:
        report.append("%s: stopped early or failed (exit %s)" % (test, result["status"]))
    return whole and bool(checks) and all(state == "PASS" for state, _ in checks)


def failures(name, checks):
    return ["  FAIL %s: %s" % (name, what) for state, what in checks if state != "PASS"]


def all_checks(calls):
    """Return the checks of all calls. A call's checks stand together, in their order. The calls stand in the order in which the
    first check of each was printed."""
    return [check for checks in calls.values() for check in checks]


def run_calls_test(objs, log, report):
    """Check the device's exports against the game's source and declarations, then run device_test.cpp.
    Return 0 if every name occurs in the game's source or headers, every symbol matches,
    the test checks exactly the exported names and it finishes with all checks passing."""
    device = [str(OUT / "obj" / (src.stem + ".o")) for src in sorted(GRAPHICS.glob("*.c"))]
    exports, unused, mismatched = screen_exports(device, log)
    data = [name for name in exports if name in DATA_NAMES or "m_PushSegmentSize" in name]
    report.append("graphics device: %d names defined for the game (%d calls, %d data)" % (
        len(exports), len(exports) - len(data), len(data)))
    report.append("  not used by the game's source: %s" % (", ".join(unused) or "none"))
    report.append("  symbol not what a game object references: %s" % (", ".join(mismatched) or "none"))
    result = run_test(CALLS_TEST, objs, log)
    if result is None:
        report.append("%s: did not build" % CALLS_TEST)
        return 1
    calls = result["checks"]
    checks = all_checks(calls)
    fine = judged(CALLS_TEST, result, checks, report)
    failing = sorted(call for call in calls if counted(calls[call])[1])
    for call in failing:
        report.extend(failures(call, calls[call]))
    passing = set(calls) - set(failing)
    untested = sorted(set(exports) - set(calls))
    unknown = sorted(set(calls) - set(exports))
    report.append("run order: %s" % ", ".join("%s %s" % (n, "passes" if n in passing else "FAILS") for n in RUN_ORDER))
    report.append("all names: %d defined, %d passing their checks, failing: %s; untested: %s" % (
        len(exports), len(passing & set(exports)), ", ".join(failing) or "none", ", ".join(untested) or "none"))
    if unknown:
        report.append("checks of names the device does not define: %s" % ", ".join(unknown))
    report.append("checks: %d pass, %d fail" % counted(checks))
    return 0 if fine and not (unused or mismatched or untested or unknown) else 1


def run_record_test(objs, log, report):
    """record_test.cpp: what the game writes into the push buffer itself, recorded; returns 0 when every check passes"""
    result = run_test(RECORD_TEST, objs, log)
    if result is None:
        report.append("%s: did not build" % RECORD_TEST)
        return 1
    checks = result["checks"].get("record", [])
    report.append("push record (%s): %d checks pass, %d fail" % ((RECORD_TEST,) + counted(checks)))
    report.extend(failures("record", checks))
    return 0 if judged(RECORD_TEST, result, checks, report) else 1


def run_host_tests(objs, log, report):
    """each of HOST_TESTS; returns 0 when every check of every one passes"""
    status = 0
    for test, kind, counts, title in HOST_TESTS:
        result = run_host_test(test, objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        checks = result["checks"].get(kind, [])
        said = [line for line in result["output"].splitlines() if line.startswith(counts)]
        report.append("%s (%s): %d checks pass, %d fail; %s" % (
            (title, test) + counted(checks) + ("; ".join(said) or "no counts",)))
        report.extend(failures(kind, checks))
        if not judged(test, result, checks, report):
            status = 1
    return status


# Tests that build 64-bit programs of their own: the game's choices of detail, and the corners of the lighter way.
OWN_PROGRAM_TESTS = ("host/model_detail_test.py", "host/corners_test.py")
# The exit status of such a test where something it needs is missing here.
NOT_RUN = 77


def run_own_program_tests(_objs, log, report):
    """Copy PASS and NOT RUN lines for successful or skipped runs of OWN_PROGRAM_TESTS. Return 1 if any run fails."""
    status = 0
    for test in OWN_PROGRAM_TESTS:
        result = run([sys.executable, "-B", GRAPHICS / test], log)
        if result.returncode not in (0, NOT_RUN):
            report.append(f"FAIL {test} (exit {result.returncode}), see test.log")
            status = 1
            continue
        lines = result.stdout.splitlines()
        expected = "NOT RUN" if result.returncode == NOT_RUN else "PASS "
        if not any(line.startswith(expected) for line in lines):
            report.append(f"FAIL {test}: no {expected.strip()} line, see test.log")
            status = 1
        report.extend(f"{test} {line}" for line in lines if line.startswith(("PASS ", "NOT RUN")))
    return status


def run_game_tests(objs, log, report):
    """each of GAME_TESTS, left out where the compiler layer (--compat) cannot compile the game's sources; returns 0 when
    every check passes"""
    status = 0
    for test, sources in GAME_TESTS.items():
        game_objs, error = build_game_sources(sources, log)
        if game_objs is None:
            report.append("%s: skipped, the compiler layer (%s) cannot compile the game's code: %s" % (
                test, graphics_tools.COMPAT, error))
            continue
        result = run_test(test, game_objs + objs, log)
        if result is None:
            status = 1
            report.append("%s: did not build" % test)
            continue
        calls = result["checks"]
        checks = all_checks(calls)
        good, bad = counted(checks)
        report.append("%s (the game's %s on the device): %d checks pass, %d fail; functions: %s" % (
            test, " and ".join(sources), good, bad, ", ".join(
                "%s %s" % (function, "FAILS" if counted(calls[function])[1] else "passes") for function in sorted(calls))))
        for function in sorted(calls):
            report.extend(failures(function, calls[function]))
        if not judged(test, result, checks, report):
            status = 1
    return status


# A truncated settings table can still agree with a partial scan of the source.
MIN_GRAPHICS_SETTINGS = 51


def run_settings_screen(_objs, _log, report):
    """Check the device's setting names against port/docs/settings.md.

    Return 0 if the source names at least one setting, the graphics groups document at least MIN_GRAPHICS_SETTINGS,
    every source setting appears in the documentation and every setting in those groups appears
    in the source. Count groups for graphics alone or for graphics and speed together.
    """
    code = "".join(path.read_text() for path in sorted(GRAPHICS.glob("*.[ch]")) + sorted(GRAPHICS.glob("vulkan/*.h")))
    read = set(re.findall(r'"(HALO2_PORT_[A-Z0-9_]+)"', re.sub(r"/\*.*?\*/", "", code, flags=re.S)))
    documented, graphics_settings = set(), set()
    in_graphics_group = False
    for line in (GRAPHICS.parent / "docs" / "settings.md").read_text().splitlines():
        group = re.match(r"\| \*\*.*\((`.*`)\)\*\* \|", line)
        if group or not line.startswith("|"):
            folders = set(re.findall(r"`(\w+)/`", group.group(1))) if group else set()
            in_graphics_group = "graphics" in folders and folders <= {"graphics", "speed"}
        names = set(re.findall(r"HALO2_PORT_[A-Z0-9_]+", line.split("|")[1])) if line.startswith("|") else set()
        documented.update(names)
        if in_graphics_group:
            graphics_settings.update(names)
    report.append("settings: %d read; not in port/docs/settings.md: %s; there as this folder's and read by no file here: %s" % (
        len(read), ", ".join(sorted(read - documented)) or "none", ", ".join(sorted(graphics_settings - read)) or "none"))
    enough_settings = bool(read) and len(graphics_settings) >= MIN_GRAPHICS_SETTINGS
    agree = read <= documented and graphics_settings <= read
    return 0 if enough_settings and agree else 1


# every part, in the report's order: a function of the objects to link, the log and the report that returns 0 when all of
# it holds
PARTS = (run_calls_test, run_settings_screen, run_record_test, run_host_tests,
         run_alone_tests, run_own_program_tests, run_windows_compile,
         run_stops_tests, run_frame_tests, run_behind_test, run_stipple_test, run_depth_test, run_sides_test,
         run_spread_test, run_combine_test, run_cardless_test, run_least_test, run_division_test, run_made_test,
         run_light_test, run_rules_test, run_told_test, run_water_test, run_shapes_test, run_levels_test, run_own_test,
         run_room_test, run_watch_test, run_code_test, run_outside_test, run_merge_test, run_faults_test,
         run_passed_test, run_frames_test, run_layer_test, run_game_tests, run_second_test, run_race_test)


def build_all(log):
    """Build the files the tests link and write the game's built-in vertex program to a header.
    Return the device and runtime objects followed by the window archive.
    On failure, print the reason and return None."""
    fine, objs = build_device(log)
    if not fine:
        print("device: build failed (build/port/graphics/test.log)")
        return None
    runtime_objs = build_runtime_files(log)
    if runtime_objs is None:
        print("runtime: the files the device calls did not build (build/port/graphics/test.log)")
        return None
    window_archive = build_window_archive(log)
    if window_archive is None:
        print("window: the window's files did not build (build/port/graphics/test.log)")
        return None
    if not write_game_program():
        print("%s: %s was not found" % GAME_PROGRAM)
        return None
    return objs + runtime_objs + [window_archive]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compat", default=graphics_tools.COMPAT,
                    help="the compiler layer's folder, relative to the root (default %(default)s)")
    ap.add_argument("--look", action="store_true", help="only compare look-key reports on the 64-bit device")
    ap.add_argument("--require-vulkan", action="store_true",
                    help="fail if the frame, draw or pixel test finds no Vulkan device")
    args = ap.parse_args()
    test_settings.own(OUT / "root", keep=KEPT_SETTINGS)
    graphics_tools.COMPAT = args.compat.rstrip("/")
    OUT.mkdir(parents=True, exist_ok=True)
    # nothing here may read or write the player's own folder: a run that names none of its own finds none there.
    # Setting the Mesa cache limit leaves the caller's choice of cache directory alone (graphics_code_posix.h).
    os.environ["XDG_DATA_HOME"] = str(OUT / "home")
    os.environ.setdefault("MESA_SHADER_CACHE_MAX_SIZE", "1G")
    log, report, watch_report = [], [], []
    if args.look:
        status = run_layer_test([], log, report, look_only=True)
        (OUT / "look.log").write_text("\n".join(log))
        print("\n".join(report))
        return status
    objs = build_all(log)
    if objs is None:
        (OUT / "test.log").write_text("\n".join(log))
        return 1
    WATCHED["folder"] = build_watch("watched", log, watch_report)
    status = 0
    for part in PARTS:
        needs = {"require_vulkan": args.require_vulkan} if part is run_frame_tests else {}
        if part(objs, log, report, **needs):
            status = 1
    # Diagnostics from building the stand-in for the Vulkan loader.
    report.extend(watch_report)
    report.append("the specification's rules in every other run on the Vulkan backend (%s): %d runs, %d reports" % (
        WATCH_FILE, WATCHED["runs"], len(WATCHED["faults"])))
    report.extend("  FAIL rules in a run: %s" % line for line in WATCHED["faults"][:60])
    if WATCHED["faults"] or WATCHED["folder"] is None:
        status = 1
    (OUT / "summary.txt").write_text("\n".join(report) + "\n")
    (OUT / "test.log").write_text("\n".join(log))
    print("\n".join(report))
    return status


if __name__ == "__main__":
    sys.exit(main())
