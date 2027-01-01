"""Test individual drawing features and compare the software and Vulkan pictures.

Start with the run_*_test function for the feature. Its constants give the
test program, the modes to run and the expected counts. The tests cover
rectangles, stipple, depth, water, slanted texture reads, color programs,
division and joined draws. run_sides_test checks both sides of a triangle
and the gamma ramp in the frame file and the window.

A mode named headless draws on the software path, and one named vulkan on the
Vulkan backend. A vulkan mode with check in its name also compares each
presented frame with the software path's.
"""

import concurrent.futures
import os
import re

import test_settings
from graphics_tools import (
    OUT, ROOM_256, SOFTWARE_VULKAN_DEVICE, WINDOW_CLEARED, WINDOW_DRIVER, build_test, headless_fallback, picture_rows, run_built,
    run_test)

# Draw each of three scenes twice, with and without discarding triangles outside the draw's rectangle.
# Then draw three scenes of meshes twice: each vertex gets its color together with its place, or only if a triangle
# that is still to be drawn needs it. Each of the six scenes has two checks and presents two frames.
# In vulkan-check mode both mesh draws use complete vertices. For draws Vulkan checks, the software
# path keeps the triangles that the viewport test discards.
OUTSIDE_TEST = "outside_test.cpp"
OUTSIDE_CHECKS = 12
OUTSIDE_FRAMES = 12
OUTSIDE_MODES = ("headless", "vulkan", "vulkan-check")

# the stipple pattern's holes (stipple_test.cpp), on the headless device, on the backend and there with its check.
STIPPLE_TEST = "stipple_test.cpp"
STIPPLE_MODES = ("headless", "vulkan", "vulkan-check")
STIPPLE_CHECKS = 7
STIPPLE_FRAMES = 60     # presented in the run with the check, at least

# An equal-depth pass must cover every pixel of the first pass. Every run must match the headless
# pixel counts and depth checksums. Test both Vulkan depth formats with the default rounding and
# with a simulated rounding error in all exact fragment shaders or only those with an alpha test.
# Both simulations enable correction of reciprocals and square roots.
DEPTH_TEST = "depth_test.cpp"
DEPTH_FLOAT = {"HALO2_PORT_VULKAN_DEPTH_FLOAT": "1"}
DEPTH_MODES = (("headless", {}), ("vulkan", {}), ("vulkan-float", DEPTH_FLOAT),
               ("vulkan-reciprocal", {"HALO2_PORT_VULKAN_DIVISION": "reciprocal"}),
               ("vulkan-float-reciprocal", dict(DEPTH_FLOAT, HALO2_PORT_VULKAN_DIVISION="reciprocal")),
               ("vulkan-some", {"HALO2_PORT_VULKAN_DIVISION": "reciprocal-some"}),
               ("vulkan-float-some", dict(DEPTH_FLOAT, HALO2_PORT_VULKAN_DIVISION="reciprocal-some")),
               ("vulkan-float-check", dict(DEPTH_FLOAT, HALO2_PORT_GRAPHICS_CHECK="1")))
# The software path's loops: HALO2_PORT_PIXEL_WIDE draws each eligible band a pixel at a time and eight (or four)
# side by side, and compares the two. DEPTH_LOOPS holds two other settings at their default.
# The caller may ask for the check of either
# (port/speed/test.py --graphics), and under that check a band is drawn a pixel at a time alone
DEPTH_LOOPS = {"HALO2_PORT_PIXEL_PLAN": "1", "HALO2_PORT_RASTER_BAND": "1"}
DEPTH_SOFT_MODES = (("headless-eight", dict(DEPTH_LOOPS, HALO2_PORT_PIXEL_WIDE="check")),
                    ("headless-four", dict(DEPTH_LOOPS, HALO2_PORT_PIXEL_WIDE="check4")))
DEPTH_CHECKS = 6
DEPTH_FRAMES = 10       # presented in the run with the check

# the game's water (water_test.cpp): texture mode 6 and the textures of pairs of bytes, on the headless device, on the
# backend and there with its check; every path must make the same pictures.
WATER_TEST = "water_test.cpp"
WATER_MODES = ("headless", "vulkan", "vulkan-check")
WATER_CHECKS = 8
WATER_FRAMES = 18       # the rule's, six random ones, four comparing drawn and written textures, three with shared memory,
                        # four comparing pictures drawn and written a level at a time
WATER_PICTURES = 10     # (each four have one picture, the three one sum and the shared memory's)
# textures seen at a slant, read several times along it (spread_test.cpp): the software path, the same with one read,
# the backend, and the backend with its check: as it is, with some level settings fixed in the shaders, with a
# stage's sampling settings except the spread from the uniform buffer, with rounding correction forced
# without a simulated error, and with a single read
SPREAD_TEST = "spread_test.cpp"
SPREAD_MODES = {"headless": {}, "one-read": {"HALO2_PORT_PIXEL_SPREAD": "0"}, "vulkan": {}, "vulkan-check": {},
                "vulkan-check-settled": {"HALO2_PORT_VULKAN_OPEN_SHAPES": "0"},
                "vulkan-check-uniform": {"HALO2_PORT_VULKAN_FIXED_STATE": "0"},
                "vulkan-check-card": {"HALO2_PORT_VULKAN_DIVISION": "card"},
                "vulkan-check-one-read": {"HALO2_PORT_PIXEL_SPREAD": "0"}}
# With the argument "mean", the test first checks individual pixels against the mean
# of their texture reads, then draws SPREAD_MEAN_FRAMES random frames.
SPREAD_MEAN = {"headless-mean": {}, "vulkan-check-mean": {}}
SPREAD_FRAMES, SPREAD_MEAN_FRAMES = 6, 2
# Limit the runs whose shaders take longest on the driver.
SPREAD_FRAME_LIMITS = {"vulkan-check-card": 2, "vulkan-check-uniform": 3}

# random color programs, blends and alpha tests (combine_test.cpp): the backend's bytes have to be the software path's
# for every pixel
COMBINE_TEST = "combine_test.cpp"
COMBINE_MODES = ("headless", "vulkan", "vulkan-check")
COMBINE_FRAMES = 8

# Pictures that a small error in a division of the pixel stage can change (division_test.cpp): places on the lines
# between texels, levels half-way between two, a shadow at its own depth, blends and combiner programs. Each of the
# DIVISION_KINDS is one frame. The backend runs as it is and with rounding correction forced for reciprocals and
# square roots, with and without a simulated rounding error. The run with the error also runs with settled shapes
# (some level settings fixed in the shader), with the numbers from the uniform buffer, and with the check.
DIVISION_TEST = "division_test.cpp"
DIVISION_KINDS = 14
DIVISION_MODES = {"headless": None, "vulkan": {}, "vulkan-card": {"HALO2_PORT_VULKAN_DIVISION": "card"},
                  "vulkan-reciprocal": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal"},
                  "vulkan-reciprocal-settled": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal",
                                                "HALO2_PORT_VULKAN_OPEN_SHAPES": "0"},
                  "vulkan-reciprocal-uniform": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal",
                                                "HALO2_PORT_VULKAN_FIXED_STATE": "0"},
                  "vulkan-reciprocal-check": {"HALO2_PORT_VULKAN_DIVISION": "reciprocal",
                                              "HALO2_PORT_GRAPHICS_CHECK": "1"}}

# draws next to each other with the same state made as one (merge_test.cpp), on the backend and there with its check
MERGE_TEST = "merge_test.cpp"
MERGE_MODES = ("vulkan", "vulkan-check")

# Two checks per scene for three scenes, four for releasing textures, one for texel reads,
# one for small triangles and ten for clears, textures and render passes.
MERGE_CHECKS = 22
MERGE_FRAMES = 29       # presented, each compared in a run with the check
# Repeat the checked run with packing four neighboring texels into one disabled.
MERGE_MODES += ("vulkan-check-floats",)


def picture_environment(mode):
    """Prepare the base settings for a picture mode. Suffixes such as -one-read
    and -floats keep the backend and checking of the mode they extend."""
    env = test_settings.fresh(HALO2_PORT_RASTER_THREADS="4")
    if mode.startswith("vulkan"):
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
        env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
    if mode.startswith("vulkan-check"):
        env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
    return env


def backend_name(lines):
    """Return the first reported backend name, or "none" if the program printed none."""
    return next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")


def frames_checked(lines, missing=2):
    """Return the numbers of the "frames checked" line: frames compared, frames with a color byte more than
    one step apart and any draw counts.
    Return `missing` zeros if the program printed no such line."""
    for line in lines:
        if line.startswith("frames checked "):
            return [int(n) for n in re.findall(r"\d+", line)]
    return [0] * missing


def numbered_checksums(lines, name, *, sequential=False):
    """Keep the checksums in output order, including repeated frames."""
    pattern = re.compile(re.escape(name) + r" (\d+) ([0-9a-f]{8})")
    sums = []
    for line in lines:
        match = pattern.fullmatch(line)
        if match:
            if sequential and int(match[1]) != len(sums):
                return []
            sums.append(match[2])
    return sums


def picture_checks(result, test):
    """Return passes, individual failure lines and the reason for an incomplete run, if any.

    Depth prints that reason in its summary. The other tests print it after the individual failures.
    """
    name = test.removesuffix("_test.cpp")
    checks = result["checks"].get(name, [])
    failures = ["  FAIL %s: %s" % (name, what) for state, what in checks if state != "PASS"]
    stopped = None
    if result["status"] != 0 or not result["done"]:
        stopped = "stopped early or failed (exit %s)" % result["status"]
    return len(checks) - len(failures), failures, stopped


def picture_check_results(result, test, expected):
    """Count passes and failures and return the diagnostics to print after the scene summary."""
    good, problems, stopped = picture_checks(result, test)
    failed = len(problems)
    if stopped:
        problems.append("%s: %s" % (test, stopped))
    elif good + failed != expected:
        problems.append("%s: %d checks, not the %d it has" % (test, good + failed, expected))
    return good, failed, problems


def run_scene_test(objs, log, report, test, modes, expected, subject, summary):
    """Run a scene in each mode and return 0 if every run passes, or 1. A mode of the drawing backend is left out where there is
    no Vulkan. A run passes if it goes to its end with exit status 0, has exactly the expected number of checks, all of them
    good, and no color byte more than one step apart. In vulkan-check it must compare at least min_frames frames.
    expected is the pair (checks, min_frames). summary(lines, mode, good, failed) returns the run's line for the report."""
    checks, min_frames = expected
    status = 0
    for mode in modes:
        result = run_test(test, objs, log, env=picture_environment(mode), tag=mode)
        if result is None:
            report.append("%s: did not build" % test)
            return 1
        lines = result["output"].splitlines()
        if mode != "headless" and headless_fallback(result):
            report.append("%s (%s, %s): NOT RUN: no Vulkan here" % (subject, test, mode))
            continue
        good, failed, problems = picture_check_results(result, test, checks)
        compared = frames_checked(lines)
        held = compared[1] == 0 and (mode != "vulkan-check" or compared[0] >= min_frames)
        line = summary(lines, mode, good, failed)
        if mode == "vulkan-check":
            line += "; frames compared %d, different %d" % tuple(compared)
        report.append(line)
        report.extend(problems)
        if problems or not held:
            status = 1
    return status


def outside_summary(lines, mode, good, failed):
    """Sum the triangles and whole draws discarded in the three scenes before the mesh tests."""
    triangles = draws = 0
    for line in lines:
        match = re.match(r"outside \d: (\d+) triangles left out, (\d+) draws", line)
        if match:
            triangles += int(match[1])
            draws += int(match[2])
    return ("triangles outside the draw's rectangle left out (%s, %s): %d triangles and %d whole draws; "
            "%d checks pass, %d fail" % (OUTSIDE_TEST, mode, triangles, draws, good, failed))


def run_outside_test(objs, log, report):
    """Check that a picture stays the same when triangles outside the draw's rectangle are left out. Returns as run_scene_test."""
    return run_scene_test(objs, log, report, OUTSIDE_TEST, OUTSIDE_MODES, (OUTSIDE_CHECKS, OUTSIDE_FRAMES),
                          "triangles outside the draw's rectangle", outside_summary)


def stipple_summary(lines, mode, good, failed):
    """Include the first description of the stipple pattern's holes."""
    scene = next((line[len("stipple "):] for line in lines if line.startswith("stipple ")), "no scene")
    return "the stipple's holes (%s, %s): %d checks pass, %d fail; %s" % (STIPPLE_TEST, mode, good, failed, scene)


def run_stipple_test(objs, log, report):
    """Check the holes left by the stipple pattern in each drawing mode. Returns as run_scene_test."""
    return run_scene_test(objs, log, report, STIPPLE_TEST, STIPPLE_MODES, (STIPPLE_CHECKS, STIPPLE_FRAMES),
                          "the stipple's holes", stipple_summary)


# the colors of a triangle's front and back (twosided_test.cpp), by each of the vertex stage's ways and on the backend;
# and the gamma ramp the game sends, in the frame file and in the window's frame (gamma_test.cpp)
SIDES_TEST = "twosided_test.cpp"
SIDES_CHECKS = 27
SIDES_MODES = {"headless": {}, "the program's words": {"HALO2_PORT_VERTEX_PLAN": "0"}, "one vertex at a time": {"HALO2_PORT_VERTEX_FOUR": "0"},
               "no made code": {"HALO2_PORT_VERTEX_CODE": "0"},
               "the made code's check": {"HALO2_PORT_VERTEX_CODE": "check"}, "the plan's check": {"HALO2_PORT_VERTEX_PLAN": "check"},
               "vulkan": {"HALO2_PORT_GRAPHICS": "vulkan"},
               "vulkan-check": {"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_GRAPHICS_CHECK": "1"},
               "vulkan-places": {"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_PLACES": "check"}}
GAMMA_TEST = "gamma_test.cpp"
GAMMA_FRAMES = (1, 2, 3, 64)


def run_depth_test(objs, log, report):
    """Run depth_test.cpp in DEPTH_MODES and DEPTH_SOFT_MODES, skipping unavailable Vulkan modes.
    Return 0 when the checks pass, Vulkan uses the requested depth formats, the reported counts and depth
    checksums match the headless run's and the software path's loops made the same bands."""
    status = 0
    first = None
    for mode, settings in DEPTH_MODES + DEPTH_SOFT_MODES:
        on_card, both_ways = mode.startswith("vulkan"), mode in dict(DEPTH_SOFT_MODES)
        env = picture_environment("vulkan" if on_card else "headless")
        env.update(settings)
        result = run_test(DEPTH_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % DEPTH_TEST)
            return 1
        lines = result["output"].splitlines()
        if on_card and headless_fallback(result):
            report.append("equal-depth passes (%s, %s): NOT RUN: no Vulkan here" % (DEPTH_TEST, mode))
            continue
        good, failures, stopped = picture_checks(result, DEPTH_TEST)
        told = [line[len("depth "):] for line in lines if line.startswith("depth ")]
        if first is None:
            first = told
        compared = frames_checked(lines)
        on_float = any("32-bit float depth" in line for line in lines)
        wrong = []
        if failures or good != DEPTH_CHECKS:
            wrong.append("%d of %d checks pass" % (good, DEPTH_CHECKS))
        if not stopped and len(told) != 9:  # four equality rows, three clear/write rows and two offsets
            wrong.append("expected nine depth rows, got %d" % len(told))
        if told != first:
            wrong.append("not the headless run's counts and depth words")
        if on_card and on_float != ("HALO2_PORT_VULKAN_DEPTH_FLOAT" in settings):
            wrong.append("not on the depth format asked for")
        if "HALO2_PORT_GRAPHICS_CHECK" in settings and not (compared[0] >= DEPTH_FRAMES and compared[1] == 0):
            wrong.append("frames compared %d, different %d" % tuple(compared))
        if both_ways:
            bands = re.findall(r"raster wide check: at the end, (\d+) bands drawn both ways, (\d+) different", result["output"])
            if not bands or int(bands[-1][0]) == 0 or int(bands[-1][1]) != 0:
                wrong.append("bands drawn both ways and different: %s" % (bands[-1:] or "none counted"))
        if stopped:
            wrong.append(stopped)
        report.append("equal-depth passes (%s, %s): %d checks pass, %d fail%s" % (
            DEPTH_TEST, mode, good, len(failures), "; FAIL " + "; ".join(wrong) if wrong else ""))
        report.extend(failures)
        if wrong:
            status = 1
            for line in told:
                report.append("    " + line)
    return status


def ramp_samples(picture):
    """Read row 100 at the center of each band, reversing BGR to match gamma_test.cpp's RGB."""
    width, _, pixels = picture
    samples = []
    for band in range(4):
        offset = (100 * width + band * 160 + 80) * 4
        samples.append(pixels[offset:offset + 3][::-1].hex())
    return samples


def run_sides_test(objs, log, report):
    """Run twosided_test.cpp in SIDES_MODES and check gamma_test.cpp's frames on the available paths.
    Return 0 when the required checks pass and the four samples in each picture match, with or without the ramp."""
    sides, gamma = (build_test(test, objs, log) for test in (SIDES_TEST, GAMMA_TEST))
    if sides is None or gamma is None:
        report.append("%s: did not build" % (SIDES_TEST if sides is None else GAMMA_TEST))
        return 1

    # These tests use two raster threads and isolate the dummy window from the host display.
    def settings(more):
        env = dict((n, v) for n, v in test_settings.fresh().items() if n not in WINDOW_CLEARED)
        env.update(HALO2_PORT_RASTER_THREADS="2", **more)
        env.setdefault("LP_NUM_THREADS", "2")
        if more.get("HALO2_PORT_GRAPHICS"):
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        return env

    def side(mode):
        return run_built(sides, log, settings(SIDES_MODES[mode]), "".join(c if c.isalnum() else "-" for c in mode))

    def picture(job):
        graphics, frame = job
        folder = OUT / "gamma" / ("%s-%d" % (graphics or "headless", frame))
        folder.mkdir(parents=True, exist_ok=True)
        folder.chmod(0o700)
        files = {"frame file": folder / "frame.bmp", "window": folder / "window.bmp"}
        env = settings({"HALO2_PORT_GRAPHICS": graphics} if graphics else {})
        env.update(HALO2_PORT_FRAME_FILE=str(files["frame file"]), HALO2_PORT_FRAME_NUMBER=str(frame), HALO2_PORT_WINDOW="1",
                   HALO2_PORT_WINDOW_DRIVER=WINDOW_DRIVER, SDL_VIDEODRIVER=WINDOW_DRIVER, XDG_RUNTIME_DIR=str(folder),
                   HALO2_PORT_GAMEPADS="0", HALO2_PORT_WINDOW_FRAME_FILE=str(files["window"]))
        result = run_built(gamma, log, env, "%s-%d" % (graphics or "headless", frame))
        wanted = next((line.split()[2:] for line in result["output"].splitlines() if line.startswith("shown %d " % frame)), None)
        wrong = [] if result["status"] == 0 and result["done"] and wanted else [
            "incomplete or failed (exit %s, samples %s)" % (result["status"], wanted)]
        for name, path in files.items():
            got = picture_rows(path)
            seen = got and ramp_samples(got)
            if seen != wanted:
                wrong.append("the %s has %s, not %s" % (name, seen, wanted))
            for made in (path, path.with_name(path.name + ".txt")):
                made.unlink(missing_ok=True)
        return wrong
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(SIDES_MODES, pool.map(side, SIDES_MODES)))
        vulkan = "\nbackend vulkan" in "\n" + got["vulkan"]["output"]
        paths = ("", "vulkan") if vulkan else ("",)
        jobs = [(graphics, frame) for graphics in paths for frame in GAMMA_FRAMES]
        pictures = dict(zip(jobs, pool.map(picture, jobs)))
    wrong, good = [], 0
    for mode, result in got.items():
        if mode.startswith("vulkan") and not vulkan and headless_fallback(result):
            continue
        checks = result["checks"].get("twosided", [])
        passed = sum(1 for state, _ in checks if state == "PASS")
        good += passed
        if passed != len(checks) or passed != SIDES_CHECKS or result["status"] != 0 or not result["done"]:
            wrong.append("%s: %d of %d checks pass, ended with %s%s" % (mode, passed, SIDES_CHECKS, result["status"], "".join(
                "; " + what for state, what in checks[:3] if state != "PASS")))
    wrong += ["the ramp, %s, frame %d: %s" % (graphics or "headless", frame, line) for (graphics, frame), lines in pictures.items()
              for line in lines]
    report.append("a triangle's back and the gamma ramp (%s, %s): %d checks pass in %d modes, %d pictures, %d wrong%s" % (
        SIDES_TEST, GAMMA_TEST, good, len(got), 2 * len(pictures), len(wrong), "" if vulkan else "; no Vulkan here"))
    report.extend("  FAIL sides: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_spread_test(objs, log, report):
    """Run spread_test.cpp in each of SPREAD_MODES and SPREAD_MEAN. Return 0 if all runs pass, or 1.
    Vulkan modes are left out where there is no Vulkan. Each run must finish with all its frames, pass its own
    checks and make the headless run's pictures, or the one-read run's where it takes one read. A Vulkan run must
    leave no draw to the software path. A run with the check must compare at least as many frames as it
    draws random pictures and report zero different frames.
    The default and one-read runs must differ on every frame or on none."""
    status, pictures = 0, {}
    exe = build_test(SPREAD_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SPREAD_TEST)
        return 1

    def one(mode):
        env = picture_environment(mode)
        env.update(modes[mode])
        return run_built(exe, log, env=env, tag=mode, words=["mean" if mode in SPREAD_MEAN else frames_of(mode)])

    def frames_of(mode):
        return SPREAD_MEAN_FRAMES if mode in SPREAD_MEAN else SPREAD_FRAME_LIMITS.get(mode, SPREAD_FRAMES)

    modes = dict(SPREAD_MODES, **SPREAD_MEAN)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(one, modes))
    for mode, result in zip(modes, results):
        lines = result["output"].splitlines()
        # (a run stopped at the time limit may say nothing about whether Vulkan is here)
        if result["status"] == "timeout":
            report.append("  FAIL spread (%s): stopped at the time limit" % mode)
            pictures[mode], status = [], 1
            continue
        if mode.startswith("vulkan") and headless_fallback(result):
            report.append("reads along the slant (%s, %s): NOT RUN: no Vulkan here" % (SPREAD_TEST, mode))
            continue
        pictures[mode] = numbered_checksums(lines, "spread", sequential=True)
        counts = frames_checked(lines, missing=4)
        frames = frames_of(mode)
        if not (len(pictures[mode]) == frames and result["status"] == 0 and result["done"]):
            status = 1
            report.append("  FAIL spread (%s): %d pictures, exit %s" % (mode, len(pictures[mode]), result["status"]))
        if mode in SPREAD_MEAN and len(result["checks"].get("spread", [])) != 2:
            status = 1
            report.append("  FAIL spread (%s): expected both mean and mip level checks" % mode)
        if mode.startswith("vulkan-check") and (counts[0] < frames or counts[1]):
            status = 1
            report.append("  FAIL spread (%s): frames compared %d, different %d" % (mode, counts[0], counts[1]))
        if mode.startswith("vulkan") and (not counts[2] or counts[3]):
            status = 1
            report.append("  FAIL spread (%s): draws on the backend %d, left to the software path %d" % (
                mode, counts[2], counts[3]))
        if pictures[mode] != pictures["one-read" if "one-read" in mode else "headless"][:frames]:
            status = 1
            report.append("  FAIL spread (%s): not the software path's pictures" % mode)
        for state, what in [check for group in result["checks"].values() for check in group]:
            if state != "PASS":
                status = 1
                report.append("  FAIL spread (%s): %s" % (mode, what))
    # The default and single-read runs must differ on every frame or agree on every frame.
    differing_frames = sum(a != b for a, b in zip(pictures["headless"], pictures["one-read"]))
    report.append("reads along the slant (%s): %d runs, %d pictures, %s; %s" % (
        SPREAD_TEST, len(results), sum(len(made) for made in pictures.values()), "the same on both paths" if not status else "NOT the same on both paths",
        "%d of them others than with one read" % differing_frames if differing_frames else
        "the software path takes one read here, and so does the backend"))
    if differing_frames not in (0, SPREAD_FRAMES):
        status = 1
    return status


def run_combine_test(objs, log, report):
    """Run combine_test.cpp in COMBINE_MODES. Return 0 if the available runs finish with the headless
    checksums, each Vulkan run draws at least COMBINE_FRAMES times with no fallback and the check
    reports no differences."""
    status, pictures = 0, {}
    exe = build_test(COMBINE_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % COMBINE_TEST)
        return 1

    def one(mode):
        env = picture_environment(mode)
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(len(COMBINE_MODES)) as pool:
        results = list(pool.map(one, COMBINE_MODES))
    for mode, result in zip(COMBINE_MODES, results):
        lines = result["output"].splitlines()
        if result["status"] == "timeout":
            report.append("  FAIL combine (%s): stopped at the time limit" % mode)
            pictures[mode], status = [], 1
            continue
        if mode != "headless" and headless_fallback(result):
            report.append("random color programs (%s, %s): NOT RUN: no Vulkan here" % (COMBINE_TEST, mode))
            continue
        pictures[mode] = numbered_checksums(lines, "combine", sequential=True)
        counts = frames_checked(lines, missing=4)
        wrong = []
        if not (len(pictures[mode]) == COMBINE_FRAMES and result["status"] == 0 and result["done"]):
            wrong.append("%d pictures, exit %s" % (len(pictures[mode]), result["status"]))
        if mode != "headless" and (counts[2] < COMBINE_FRAMES or counts[3]):
            wrong.append("draws on the backend %d, left to the software path %d" % (counts[2], counts[3]))
        if mode == "vulkan-check" and (counts[0] < COMBINE_FRAMES or counts[1]):
            wrong.append("frames compared %d, different %d" % (counts[0], counts[1]))
        wrong += [line for line in lines if line.startswith("stderr: graphics: check: frame ")]
        others = [str(i) for i, (a, b) in enumerate(zip(pictures[mode], pictures["headless"])) if a != b]
        if others:
            wrong.append("not the software path's picture: frames %s" % ", ".join(others))
        status |= bool(wrong)
        report.extend("  FAIL combine (%s): %s" % (mode, what) for what in wrong)
    report.append("random color programs (%s): %d runs, %d pictures, %s" % (
        COMBINE_TEST, len(results), sum(len(made) for made in pictures.values()),
        "the same on both paths" if not status else "NOT the same on both paths"))
    return status


def run_division_test(objs, log, report):
    """Run division_test.cpp and compare the picture of each of its kinds with the headless run's.
    Skip unavailable Vulkan modes. Return 0 if all remaining runs finish successfully
    and match the reference pictures. Each Vulkan run must draw on the backend and
    leave no draws to the software path. The checked run must compare at least
    DIVISION_KINDS frames and report no color byte more than one step apart."""
    exe = build_test(DIVISION_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % DIVISION_TEST)
        return 1

    def one(mode):
        settings = DIVISION_MODES[mode]
        env = picture_environment("vulkan" if settings is not None else "headless")
        if settings is not None:
            env.update(settings)
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = dict(zip(DIVISION_MODES, pool.map(one, DIVISION_MODES)))
    first, wrong, ran = None, [], 0
    for mode, result in results.items():
        if DIVISION_MODES[mode] is not None and headless_fallback(result):
            report.append("what hangs on a quotient (%s, %s): NOT RUN: no Vulkan here" % (DIVISION_TEST, mode))
            continue
        ran += 1
        pictures = dict(re.findall(r"^division (\S+) ([0-9a-f]{8})$", result["output"], re.M))
        counts = re.search(r"^frames checked (\d+), different (\d+), draws on the backend (\d+), not drawn (\d+)$",
                           result["output"], re.M)
        checked, different, drawn, undrawn = [int(n) for n in counts.groups()] if counts else (0, 0, 0, -1)
        first = first or pictures
        if len(pictures) != DIVISION_KINDS or result["status"] != 0 or not result["done"] or undrawn:
            wrong.append("%s: %d pictures, draws not made %d, exit %s" % (mode, len(pictures), undrawn, result["status"]))
        wrong += ["%s: another picture of the reads \"%s\"" % (mode, kind) for kind in first if pictures.get(kind) != first[kind]]
        if DIVISION_MODES[mode] is not None and not drawn:
            wrong.append("%s: nothing drawn by the backend" % mode)
        if "HALO2_PORT_GRAPHICS_CHECK" in (DIVISION_MODES[mode] or {}) and (checked < DIVISION_KINDS or different):
            wrong.append("%s: frames compared %d, different %d" % (mode, checked, different))
    report.append("what hangs on a quotient (%s): %d runs, %d kinds of read each, %d wrong" % (
        DIVISION_TEST, ran, DIVISION_KINDS, len(wrong)))
    report.extend("  FAIL division: %s" % line for line in wrong[:20])
    return 1 if wrong else 0


def run_water_test(objs, log, report):
    """Run water_test.cpp in all three modes at once. Skip unavailable Vulkan modes.
    Return 0 if the remaining runs pass their checks and match the headless pictures.
    The checked Vulkan run must compare WATER_FRAMES frames with no color byte more than one step apart.
    Only that run may report copies back to the CPU when reading render targets
    as textures. The count excludes copies made to calculate checksums."""
    status, pictures = 0, {}
    exe = build_test(WATER_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % WATER_TEST)
        return 1

    def one(mode):
        env = picture_environment(mode)
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(len(WATER_MODES)) as pool:
        results = list(pool.map(one, WATER_MODES))
    for mode, result in zip(WATER_MODES, results):
        lines = result["output"].splitlines()
        if mode != "headless" and headless_fallback(result):
            report.append("the water (%s, %s): NOT RUN: no Vulkan here" % (WATER_TEST, mode))
            continue
        good, failures, stopped = picture_checks(result, WATER_TEST)
        pictures[mode] = numbered_checksums(lines, "water", sequential=True)
        compared = frames_checked(lines)[:2]
        held = compared == [WATER_FRAMES, 0] if mode == "vulkan-check" else True
        same = len(set(pictures[mode])) == WATER_PICTURES and pictures[mode] == pictures.get("headless")
        # Reading a render target as a texture should require no copy back to the CPU.
        # The Vulkan comparison run is exempt because it reads images back for the check.
        brought = next((int(line.split()[-1]) for line in lines if line.startswith("brought back ")), -1)
        held = held and (brought == 0 or mode == "vulkan-check")
        report.append("the water (%s, %s): %d checks pass, %d fail; %d pictures%s, %d brought back%s" % (
            WATER_TEST, mode, good, len(failures), len(pictures[mode]), "" if mode == "headless" else
            ", the headless device's" if same else ", NOT the headless device's", brought,
            "; frames compared %d, different %d" % tuple(compared) if mode == "vulkan-check" else ""))
        report.extend(failures)
        if stopped:
            report.append("%s: %s" % (WATER_TEST, stopped))
        if failures or stopped or good != WATER_CHECKS or not held or not same:
            status = 1
    return status


def run_merge_test(objs, log, report):
    """Run merge_test.cpp in each of MERGE_MODES and return 0 if all checks pass.
    Each run with the backend's check must compare exactly MERGE_FRAMES frames
    with no color byte more than one step apart. For the unchecked run, accept zero comparisons
    and zero differences or a missing counts line. Return 0 also if all runs
    skip for lack of Vulkan."""
    status = 0
    exe = build_test(MERGE_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % MERGE_TEST)
        return 1

    def one(mode):
        env = picture_environment(mode)
        env.update(ROOM_256)
        if mode == "vulkan-check-floats":
            env["HALO2_PORT_VULKAN_TEXTURE_FOURS"] = "0"
        return run_built(exe, log, env, mode)

    with concurrent.futures.ThreadPoolExecutor(len(MERGE_MODES)) as pool:
        results = list(pool.map(one, MERGE_MODES))
    for mode, result in zip(MERGE_MODES, results):
        lines = result["output"].splitlines()
        # (a run stopped at the time limit may say nothing about whether Vulkan is here)
        if result["status"] == "timeout":
            report.append("like draws made as one (%s, %s): FAIL: stopped at the time limit" % (MERGE_TEST, mode))
            status = 1
            continue
        if headless_fallback(result):
            report.append("like draws made as one (%s, %s): NOT RUN: no Vulkan here" % (MERGE_TEST, mode))
            continue
        good, failed, problems = picture_check_results(result, MERGE_TEST, MERGE_CHECKS)
        counts = [re.match(r"^merge \d: (\d+) draws in (\d+) commands", line) for line in lines]
        counts = [(int(m.group(1)), int(m.group(2))) for m in counts if m]
        compared = frames_checked(lines)
        held = compared == ([0, 0] if mode == "vulkan" else [MERGE_FRAMES, 0])
        report.append("like draws made as one (%s, %s): %d draws in %d commands; %d checks pass, %d fail%s" % (
            MERGE_TEST, mode, sum(c[0] for c in counts), sum(c[1] for c in counts), good, failed,
            "; frames compared %d, different %d" % tuple(compared) if mode != "vulkan" else ""))
        report.extend(problems)
        if problems or not held:
            status = 1
    return status
