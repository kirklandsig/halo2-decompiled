"""Test individual drawing features and compare the software and Vulkan pictures.

Start with the run_*_test function for the feature. Its constants give the
test program, the modes to run and the expected counts. The tests cover
rectangles, stipple, depth, water, slanted texture reads, color programs,
division and joined draws. run_sides_test checks both sides of a triangle
and the gamma ramp in the frame file and the window.
"""

import concurrent.futures
import os
import re

import test_settings
from graphics_tools import (
    OUT, ROOM_256, SOFTWARE_VULKAN_DEVICE, WINDOW_CLEARED, WINDOW_DRIVER, build_test, picture_rows, run_built,
    run_test)

# Draw each scene twice, with and without discarding triangles outside the draw's rectangle.
# In vulkan-check mode the software path keeps every triangle for the frame comparison.
OUTSIDE_TEST = "outside_test.cpp"
OUTSIDE_MODES = ("headless", "vulkan", "vulkan-check")

# the stipple pattern's holes (stipple_test.cpp), on the headless device, on the backend and there with its check.
STIPPLE_TEST = "stipple_test.cpp"
STIPPLE_MODES = ("headless", "vulkan", "vulkan-check")
STIPPLE_CHECKS = 6
STIPPLE_FRAMES = 60     # presented in the run with the check, at least

# An equal-depth pass must cover every pixel of the first pass. Every run must match the headless
# pixel counts and depth checksums. Test both Vulkan depth formats with ordinary division and
# with reciprocal multiplication in all shaders or only those with an alpha test.
DEPTH_TEST = "depth_test.cpp"
DEPTH_FLOAT = {"HALO2_PORT_VULKAN_DEPTH_FLOAT": "1"}
DEPTH_MODES = (("headless", None), ("vulkan", {}), ("vulkan-float", DEPTH_FLOAT),
               ("vulkan-reciprocal", {"HALO2_PORT_VULKAN_DIVISION": "reciprocal"}),
               ("vulkan-float-reciprocal", dict(DEPTH_FLOAT, HALO2_PORT_VULKAN_DIVISION="reciprocal")),
               ("vulkan-some", {"HALO2_PORT_VULKAN_DIVISION": "reciprocal-some"}),
               ("vulkan-float-some", dict(DEPTH_FLOAT, HALO2_PORT_VULKAN_DIVISION="reciprocal-some")),
               ("vulkan-float-check", dict(DEPTH_FLOAT, HALO2_PORT_GRAPHICS_CHECK="1")))
# the software path's loops: each band drawn a pixel at a time and eight (or four) side by side, and compared
DEPTH_SOFT_MODES = (("headless-eight", "check"), ("headless-four", "check4"))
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
# the backend, and the backend with its check: as it is, with the levels' numbers settled in the shaders, with all of a
# stage's numbers from the uniform buffer, and with the exact quotients a card gets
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

# random colour programs, blends and alpha tests (combine_test.cpp): the backend's bytes have to be the software path's
# for every pixel
COMBINE_TEST = "combine_test.cpp"
COMBINE_MODES = {"headless": {}, "vulkan": {}, "vulkan-check": {"HALO2_PORT_GRAPHICS_CHECK": "1"}}
COMBINE_FRAMES = 8

# what hangs on a quotient of the pixel stage (division_test.cpp): places on the lines between texels, levels half-way
# between two, a shadow at its own depth. The backend as it is, with the exact quotients a card gets, and as a card that
# multiplies by the reciprocal; settled shapes, open ones, and the numbers from the uniform buffer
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
# Repeat the checked run with packing four neighbouring texels into one disabled.
MERGE_MODES += ("vulkan-check-floats",)


def run_outside_test(objs, log, report):
    """outside_test.cpp in each of OUTSIDE_MODES; returns 0 when its checks pass (and with the backend's check
    every presented frame was compared and none differed)"""
    status = 0
    for mode in OUTSIDE_MODES:
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        result = run_test(OUTSIDE_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % OUTSIDE_TEST)
            return 1
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("triangles outside the draw's rectangle (%s, %s): NOT RUN: no Vulkan here" % (OUTSIDE_TEST, mode))
            continue
        checks = result["calls"].get("outside", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        counts = [re.match(r"^outside \d: (\d+) triangles left out, (\d+) draws", line) for line in lines]
        counts = [(int(m.group(1)), int(m.group(2))) for m in counts if m]
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared[1] == 0 and (compared[0] >= 6 if mode == "vulkan-check" else True)
        fine = good == len(checks) == 6 and held and result["status"] == 0 and result["done"]
        report.append("triangles outside the draw's rectangle left out (%s, %s): %d triangles and %d whole draws; %d checks "
                      "pass, %d fail%s" % (OUTSIDE_TEST, mode, sum(c[0] for c in counts), sum(c[1] for c in counts), good,
                                           len(checks) - good, "; frames compared %d, different %d" % tuple(compared)
                                           if mode == "vulkan-check" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL outside: %s" % what)
        if not fine:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (OUTSIDE_TEST, result["status"]))
            elif len(checks) != 6:
                report.append("%s: %d checks, not the 6 it has" % (OUTSIDE_TEST, len(checks)))
    return status

# the colours of a triangle's front and back (twosided_test.cpp), by each of the vertex stage's ways and on the backend;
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
    """depth_test.cpp in each of DEPTH_MODES and DEPTH_SOFT_MODES; returns 0 when every run's checks pass, the runs
    asked to draw on the floating-point depth did, every run left the headless run's counts and depth words, and the
    software path's loops made the same bands"""
    status = 0
    first = None
    for mode, settings, loops in [m + (None,) for m in DEPTH_MODES] + [(m, None, how) for m, how in DEPTH_SOFT_MODES]:
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if loops:
            env["HALO2_PORT_PIXEL_WIDE"] = loops
        if settings is not None:
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
            env.update(settings)
        result = run_test(DEPTH_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % DEPTH_TEST)
            return 1
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if settings is not None and not backend.startswith("vulkan"):
            report.append("equal-depth passes (%s, %s): NOT RUN: no Vulkan here" % (DEPTH_TEST, mode))
            continue
        checks = result["calls"].get("depth", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        told = [line[len("depth "):] for line in lines if line.startswith("depth ")]
        if first is None:
            first = told
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        on_float = any("32-bit float depth" in line for line in lines)
        wrong = []
        if good != len(checks) or len(checks) != DEPTH_CHECKS:
            wrong.append("%d of %d checks pass" % (good, DEPTH_CHECKS))
        if told != first:
            wrong.append("not the headless run's counts and depth words")
        if settings is not None and on_float != ("HALO2_PORT_VULKAN_DEPTH_FLOAT" in settings):
            wrong.append("not on the depth format asked for")
        if settings and "HALO2_PORT_GRAPHICS_CHECK" in settings and not (compared[0] >= DEPTH_FRAMES and compared[1] == 0):
            wrong.append("frames compared %d, different %d" % tuple(compared))
        if loops:
            bands = re.findall(r"raster wide check: at the end, (\d+) bands drawn both ways, (\d+) different", result["output"])
            if not bands or int(bands[-1][0]) == 0 or int(bands[-1][1]) != 0:
                wrong.append("bands drawn both ways and different: %s" % (bands[-1:] or "none counted"))
        if result["status"] != 0 or not result["done"]:
            wrong.append("stopped early or failed (exit %s)" % result["status"])
        report.append("equal-depth passes (%s, %s): %d checks pass, %d fail%s" % (
            DEPTH_TEST, mode, good, len(checks) - good, "; FAIL " + "; ".join(wrong) if wrong else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL depth: %s" % what)
        if wrong:
            status = 1
            for line in told:
                report.append("    " + line)
    return status


def run_stipple_test(objs, log, report):
    """stipple_test.cpp in each of STIPPLE_MODES; returns 0 when its checks pass (and with the backend's check
    at least STIPPLE_FRAMES frames are compared and none differ)"""
    status = 0
    for mode in STIPPLE_MODES:
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        result = run_test(STIPPLE_TEST, objs, log, env=env, tag=mode)
        if result is None:
            report.append("%s: did not build" % STIPPLE_TEST)
            return 1
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("the stipple's holes (%s, %s): NOT RUN: no Vulkan here" % (STIPPLE_TEST, mode))
            continue
        checks = result["calls"].get("stipple", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared[1] == 0 and (compared[0] >= STIPPLE_FRAMES if mode == "vulkan-check" else True)
        report.append("the stipple's holes (%s, %s): %d checks pass, %d fail; %s%s" % (
            STIPPLE_TEST, mode, good, len(checks) - good,
            next((line[len("stipple "):] for line in lines if line.startswith("stipple ")), "no scene"),
            "; frames compared %d, different %d" % tuple(compared) if mode == "vulkan-check" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL stipple: %s" % what)
        if not (good == len(checks) == STIPPLE_CHECKS and held and result["status"] == 0 and result["done"]):
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (STIPPLE_TEST, result["status"]))
            elif len(checks) != STIPPLE_CHECKS:
                report.append("%s: %d checks, not the %d it has" % (STIPPLE_TEST, len(checks), STIPPLE_CHECKS))
    return status


def run_sides_test(objs, log, report):
    """twosided_test.cpp in each of SIDES_MODES and gamma_test.cpp's frames on both paths; returns 0 when
    every check passes and each picture shows the expected colors, with or without the ramp"""
    sides, gamma = (build_test(test, objs, log) for test in (SIDES_TEST, GAMMA_TEST))
    if sides is None or gamma is None:
        report.append("%s: did not build" % (SIDES_TEST if sides is None else GAMMA_TEST))
        return 1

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
        wrong = [] if result["status"] == 0 and wanted else ["ended with %s, %s" % (result["status"], wanted)]
        for name, path in files.items():
            got = picture_rows(path)
            # Sample row 100 at the centre of each 160-pixel band.
            # Reverse the bitmap's BGR bytes to match the RGB values printed by gamma_test.cpp.
            seen = got and [bytes(reversed(got[2][(100 * got[0] + band * 160 + 80) * 4:][:3])).hex()
                            for band in range(4)]
            if seen != wanted:
                wrong.append("the %s has %s, not %s" % (name, seen, wanted))
            for made in (path, path.with_name(path.name + ".txt")):
                made.unlink(missing_ok=True)
        return wrong
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        got = dict(zip(SIDES_MODES, pool.map(side, SIDES_MODES)))
        vulkan = "\nbackend vulkan" in "\n" + got["vulkan"]["output"]
        jobs = [(graphics, frame) for graphics in ("", "vulkan")[:1 + vulkan] for frame in GAMMA_FRAMES]
        pictures = dict(zip(jobs, pool.map(picture, jobs)))
    wrong, good = [], 0
    for mode, result in got.items():
        if mode.startswith("vulkan") and not vulkan:
            continue
        checks = result["calls"].get("twosided", [])
        passed = sum(1 for state, _ in checks if state == "PASS")
        good += passed
        if passed != SIDES_CHECKS or result["status"] != 0:
            wrong.append("%s: %d of %d checks pass, ended with %s%s" % (mode, passed, SIDES_CHECKS, result["status"], "".join(
                "; " + what for state, what in checks[:3] if state != "PASS")))
    wrong += ["the ramp, %s, frame %d: %s" % (graphics or "headless", frame, line) for (graphics, frame), lines in pictures.items()
              for line in lines]
    report.append("a triangle's back and the gamma ramp (%s, %s): %d checks pass in %d modes, %d pictures, %d wrong%s" % (
        SIDES_TEST, GAMMA_TEST, good, len(got), 2 * len(pictures), len(wrong), "" if vulkan else "; no Vulkan here"))
    report.extend("  FAIL sides: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_spread_test(objs, log, report):
    """spread_test.cpp in each of SPREAD_MODES; returns 0 when no frame of a run with the check differed and every run
    makes the headless device's pictures, or those of one read where it asks for one"""
    status, pictures = 0, {}
    exe = build_test(SPREAD_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SPREAD_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode.startswith("vulkan"):
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode.startswith("vulkan-check"):
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        env.update(modes[mode])
        return run_built(exe, log, env=env, tag=mode, words=["mean" if mode in SPREAD_MEAN else frames_of(mode)])

    def frames_of(mode):
        return SPREAD_MEAN_FRAMES if mode in SPREAD_MEAN else SPREAD_FRAME_LIMITS.get(mode, SPREAD_FRAMES)

    modes = dict(SPREAD_MODES, **SPREAD_MEAN)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(one, modes))
    for mode, result in zip(modes, results):
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        # (a run stopped at the time limit may say nothing about whether Vulkan is here)
        if result["status"] == "timeout":
            report.append("  FAIL spread (%s): stopped at the time limit" % mode)
            pictures[mode], status = [], 1
            continue
        if mode.startswith("vulkan") and not backend.startswith("vulkan"):
            report.append("reads along the slant (%s, %s): NOT RUN: no Vulkan here" % (SPREAD_TEST, mode))
            continue
        pictures[mode] = [line.split()[2] for line in lines if re.match(r"spread \d+ [0-9a-f]{8}$", line)]
        counts = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines if line.startswith("frames checked ")),
                      [0, 0, 0, 0])
        frames = frames_of(mode)
        if not (len(pictures[mode]) == frames and result["status"] == 0 and result["done"]):
            status = 1
            report.append("  FAIL spread (%s): %d pictures, exit %s" % (mode, len(pictures[mode]), result["status"]))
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
        for state, what in [check for calls in result["calls"].values() for check in calls]:
            if state != "PASS":
                status = 1
                report.append("  FAIL spread (%s): %s" % (mode, what))
    # The default and single-read runs must differ on every frame or agree on every frame.
    several = sum(a != b for a, b in zip(pictures["headless"], pictures["one-read"]))
    report.append("reads along the slant (%s): %d runs, %d pictures, %s; %s" % (
        SPREAD_TEST, len(results), sum(len(made) for made in pictures.values()), "the same on both paths" if not status else "NOT the same on both paths",
        "%d of them others than with one read" % several if several else "the software path takes one read here, and so does the "
        "backend"))
    if several not in (0, SPREAD_FRAMES):
        status = 1
    return status


def run_combine_test(objs, log, report):
    """combine_test.cpp in each of COMBINE_MODES; returns 0 when every run makes the headless device's pictures and the
    check finds no pixel apart"""
    status, pictures = 0, {}
    exe = build_test(COMBINE_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % COMBINE_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        env.update(COMBINE_MODES[mode])
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(len(COMBINE_MODES)) as pool:
        results = list(pool.map(one, COMBINE_MODES))
    for mode, result in zip(COMBINE_MODES, results):
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if result["status"] == "timeout":
            report.append("  FAIL combine (%s): stopped at the time limit" % mode)
            pictures[mode], status = [], 1
            continue
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("random colour programs (%s, %s): NOT RUN: no Vulkan here" % (COMBINE_TEST, mode))
            continue
        pictures[mode] = [line.split()[2] for line in lines if re.match(r"combine \d+ [0-9a-f]{8}$", line)]
        counts = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines if line.startswith("frames checked ")),
                      [0, 0, 0, 0])
        wrong = []
        if not (len(pictures[mode]) == COMBINE_FRAMES and result["status"] == 0 and result["done"]):
            wrong.append("%d pictures, exit %s" % (len(pictures[mode]), result["status"]))
        if mode != "headless" and (counts[2] < COMBINE_FRAMES or counts[3]):
            wrong.append("draws on the backend %d, left to the software path %d" % (counts[2], counts[3]))
        wrong += [line for line in result["output"].splitlines() if line.startswith("stderr: graphics: check: frame ")]
        others = [str(i) for i, (a, b) in enumerate(zip(pictures[mode], pictures["headless"])) if a != b]
        if others:
            wrong.append("not the software path's picture: frames %s" % ", ".join(others))
        status |= bool(wrong)
        report.extend("  FAIL combine (%s): %s" % (mode, what) for what in wrong)
    report.append("random colour programs (%s): %d runs, %d pictures, %s" % (
        COMBINE_TEST, len(results), sum(len(made) for made in pictures.values()),
        "the same on both paths" if not status else "NOT the same on both paths"))
    return status


def run_division_test(objs, log, report):
    """division_test.cpp in each of DIVISION_MODES; returns 0 when every run makes the software path's picture of every
    kind of read, all of them drawn by the backend"""
    exe = build_test(DIVISION_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % DIVISION_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if DIVISION_MODES[mode] is not None:
            env.update(DIVISION_MODES[mode], HALO2_PORT_GRAPHICS="vulkan",
                       HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = dict(zip(DIVISION_MODES, pool.map(one, DIVISION_MODES)))
    first, wrong, ran = None, [], 0
    for mode, result in results.items():
        backend = next((line[len("backend "):] for line in result["output"].splitlines() if line.startswith("backend ")), "none")
        if DIVISION_MODES[mode] is not None and not backend.startswith("vulkan"):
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
    """water_test.cpp in each of WATER_MODES, at the same time; returns 0 when its checks pass, the three make the same
    pictures and no frame of the run with the check differed"""
    status, pictures = 0, {}
    exe = build_test(WATER_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % WATER_TEST)
        return 1

    def one(mode):
        env = test_settings.fresh()
        env["HALO2_PORT_RASTER_THREADS"] = "4"
        if mode != "headless":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode == "vulkan-check":
            env["HALO2_PORT_GRAPHICS_CHECK"] = "1"
        return run_built(exe, log, env=env, tag=mode)
    with concurrent.futures.ThreadPoolExecutor(len(WATER_MODES)) as pool:
        results = list(pool.map(one, WATER_MODES))
    for mode, result in zip(WATER_MODES, results):
        lines = result["output"].splitlines()
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if mode != "headless" and not backend.startswith("vulkan"):
            report.append("the water (%s, %s): NOT RUN: no Vulkan here" % (WATER_TEST, mode))
            continue
        checks = result["calls"].get("water", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        pictures[mode] = [line.split()[2] for line in lines if re.match(r"water \d+ [0-9a-f]{8}$", line)]
        compared = next(([int(n) for n in re.findall(r"\d+", line)][:2] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared == [WATER_FRAMES, 0] if mode == "vulkan-check" else True
        same = len(set(pictures[mode])) == WATER_PICTURES and pictures[mode] == pictures.get("headless")
        # Reading a render target as a texture should require no copy back to the CPU.
        # The Vulkan comparison run is exempt because it reads images back for the check.
        brought = next((int(line.split()[-1]) for line in lines if line.startswith("brought back ")), -1)
        held = held and (brought == 0 or mode == "vulkan-check")
        report.append("the water (%s, %s): %d checks pass, %d fail; %d pictures%s, %d brought back%s" % (
            WATER_TEST, mode, good, len(checks) - good, len(pictures[mode]), "" if mode == "headless" else
            ", the headless device's" if same else ", NOT the headless device's", brought,
            "; frames compared %d, different %d" % tuple(compared) if mode == "vulkan-check" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL water: %s" % what)
        if not (good == len(checks) == WATER_CHECKS and held and same and result["status"] == 0 and result["done"]):
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (WATER_TEST, result["status"]))
    return status


def run_merge_test(objs, log, report):
    """Run merge_test.cpp in each of MERGE_MODES and return 0 if all checks pass.
    Each run with the backend's check must compare exactly MERGE_FRAMES frames
    and find no differences. The unchecked run must report zero comparisons
    and zero differences. Return 0 also if all runs skip for lack of Vulkan."""
    status = 0
    exe = build_test(MERGE_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % MERGE_TEST)
        return 1
    clean = test_settings.fresh()
    clean.update(HALO2_PORT_RASTER_THREADS="4", HALO2_PORT_GRAPHICS="vulkan",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE), **ROOM_256)
    checked = dict(clean, HALO2_PORT_GRAPHICS_CHECK="1")
    envs = {"vulkan": clean, "vulkan-check": checked,
            "vulkan-check-floats": dict(checked, HALO2_PORT_VULKAN_TEXTURE_FOURS="0")}
    with concurrent.futures.ThreadPoolExecutor(len(MERGE_MODES)) as pool:
        results = list(pool.map(lambda mode: run_built(exe, log, envs[mode], mode),
                                MERGE_MODES))
    for mode, result in zip(MERGE_MODES, results):
        lines = result["output"].splitlines()
        # (a run stopped at the time limit may say nothing about whether Vulkan is here)
        if result["status"] == "timeout":
            report.append("like draws made as one (%s, %s): FAIL: stopped at the time limit" % (MERGE_TEST, mode))
            status = 1
            continue
        backend = next((line[len("backend "):] for line in lines if line.startswith("backend ")), "none")
        if not backend.startswith("vulkan"):
            report.append("like draws made as one (%s, %s): NOT RUN: no Vulkan here" % (MERGE_TEST, mode))
            continue
        checks = result["calls"].get("merge", [])
        good = sum(1 for state, _ in checks if state == "PASS")
        counts = [re.match(r"^merge \d: (\d+) draws in (\d+) commands", line) for line in lines]
        counts = [(int(m.group(1)), int(m.group(2))) for m in counts if m]
        compared = next(([int(n) for n in re.findall(r"\d+", line)] for line in lines
                         if line.startswith("frames checked ")), [0, 0])
        held = compared == ([0, 0] if mode == "vulkan" else [MERGE_FRAMES, 0])
        fine = good == len(checks) == MERGE_CHECKS and held and result["status"] == 0 and result["done"]
        report.append("like draws made as one (%s, %s): %d draws in %d commands; %d checks pass, %d fail%s" % (
            MERGE_TEST, mode, sum(c[0] for c in counts), sum(c[1] for c in counts), good, len(checks) - good,
            "; frames compared %d, different %d" % tuple(compared) if mode != "vulkan" else ""))
        for state, what in checks:
            if state != "PASS":
                report.append("  FAIL merge: %s" % what)
        if not fine:
            status = 1
            if result["status"] != 0 or not result["done"]:
                report.append("%s: stopped early or failed (exit %s)" % (MERGE_TEST, result["status"]))
            elif len(checks) != MERGE_CHECKS:
                report.append("%s: %d checks, not the %d it has" % (MERGE_TEST, len(checks), MERGE_CHECKS))
    return status
