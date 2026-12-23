#!/usr/bin/env python3
"""port/longrun/test.py: the graphics device's counters across the end of
their 32 bits, which a run reaches after days, tried in a minute.

    python3 port/longrun/test.py            # every edge, on the host's software Vulkan device where there is one
    python3 port/longrun/test.py --list     # the edges and when a game reaches them

The device's sources are copied to build/port/longrun/ and each counter
there gets a start value from the environment, just below 2^32 (the port's
own files are only read). Then the device's test programs run with it and
the results are compared with a run from zero: the same pictures and counts,
no wait more, and no run that never ends. One more run stops the program for
some seconds, as a PC's sleep does, and counts the vertical blanks that come
at once after it.

An edge whose mend is not in the port's sources yet is reported as "waits
for its mend" and does not fail the test; the same result with the mend in
does (README.md has the list). Python 3 and clang, no game data, no window.
"""
import argparse
import concurrent.futures
import importlib.util
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
TREE = ROOT / "build" / "port" / "longrun"
LINKED = ("src", "include", "config", "docs", "tools")
# seconds a run may take, on the Vulkan backend and off it: one that needs more never ends (15 and 3 on a quiet PC,
# 60 and 25 on a loaded one)
LIMITS = {True: 180, False: 90}

START = """
#ifndef PORT_WIDE_LANES
/* port/longrun/test.py: this counter's start value, below 2^32 */
#include <stdlib.h>
static void __attribute__((constructor)) longrun_%(name)s(void)
{
	char const *left = getenv("LONGRUN_%(name)s");
	if (left)
	{
		unsigned long long const start = 0x100000000ull - strtoul(left, NULL, 0);
		%(set)s
	}
}
#endif
"""
# (graphics_raster.c includes itself with PORT_WIDE_LANES set: the start value belongs to the whole file once)
# name: the file, what is set, what it counts, when a game reaches 2^32 (README.md has the sums)
COUNTERS = {
    "draws": ("graphics_vulkan.c", "%s = start - 1;", "the Vulkan backend's pixel stage draws", "about 3 days in a level"),
    "images": ("graphics_vulkan.c", "port_vulkan_clock = start;", "uses of the Vulkan backend's images",
               "about 1.5 days in a level"),
    "given": ("graphics_vulkan.c", "port_vk_submitted = port_vk_finished = start;",
              "the Vulkan backend's submissions", "about 550 days"),
    "queued": ("graphics_raster.c", "port_raster_queued_count = port_raster_drawn_count = port_pipe_claimed = "
               "port_pipe_dispatched = (unsigned long)start;", "the software path's queued draws",
               "3 to 11 days in a level"),
    "blanks": ("graphics_device.c", "port_blanks = port_shown_blank = (unsigned long)start;",
               "the vertical blanks", "828 days"),
    "epoch": ("graphics_target.c", "port_memory_epoch = (unsigned long)start;", "the memory's epochs", "35 days at least"),
}
# the text each mend takes away: while it is there the edge waits for the mend
UNMENDED = {
    "draws": ("graphics_vulkan.c", "static unsigned long port_vk_draw_now;"),
    "given": ("graphics_vulkan.c", "static unsigned long port_vk_submitted;"),
    "queued": ("graphics_raster.c", "if (number >= port_pipe_flight)"),
    "blanks": ("graphics_device.c", "if (port_blanks >= target)"),
    "stop": ("graphics_device.c", None),
}
MERGE, PACE = "merge_test", "pace_test"
# edge, program, on the Vulkan backend, the counts left before 2^32: one run each
RUNS = [
    ("draws", MERGE, True, (10900, 10500)),
    ("images", MERGE, True, (9000,)),
    ("given", MERGE, True, (60,)),
    ("epoch", MERGE, True, (700,)),
    ("queued", MERGE, False, (400, 1720, 3370, 5020, 6340, 7660)),
    ("blanks", PACE, False, tuple(range(40, 48))),
]


def make_tree():
    """build/port/longrun/ with a copy of port/, the counters' start values in it, and links to the rest"""
    TREE.mkdir(parents=True, exist_ok=True)
    if (TREE / "port").exists():
        shutil.rmtree(TREE / "port")
    shutil.copytree(ROOT / "port", TREE / "port", ignore=shutil.ignore_patterns("__pycache__", "longrun"))
    for name in LINKED:
        if not (TREE / name).exists():
            (TREE / name).symlink_to(ROOT / name)
    graphics = TREE / "port" / "graphics"
    shutil.copy(HERE / "host" / "pace_test.cpp", graphics / "pace_test.cpp")
    shim = ROOT / "build" / "port" / "shim"
    if shim.is_dir() and not (TREE / "build" / "port" / "shim").exists():
        shutil.copytree(shim, TREE / "build" / "port" / "shim")
    for name, (file, words, _, _) in COUNTERS.items():
        path = graphics / file
        text = path.read_text()
        if name == "draws":
            # before its mend the count is a function's own: it is moved to the file's level
            own = "\tstatic unsigned long draws;\n\tstruct port_vulkan_image *image = NULL"
            if own in text:
                text = text.replace(own, own.split("\n", 1)[1])
                at = text.rindex("static int port_vulkan_pixel_draw_timed(")
                text = text[:at] + "static unsigned long draws;\n" + text[at:]
                words = words % "draws"
            else:
                words = words % "port_vk_draw_now"
        path.write_text(text + START % {"name": name, "set": words})


def load_graphics_test():
    """the device's own test script, on the copy"""
    spec = importlib.util.spec_from_file_location("longrun_graphics_test", TREE / "port" / "graphics" / "test.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    module.OUT.mkdir(parents=True, exist_ok=True)
    return module


def build(module):
    """the two programs: {name: path}, or None when something does not build"""
    log = []
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        device = pool.submit(module.build_device, log)
        runtime = pool.submit(module.build_runtime_files, log)
        window = pool.submit(module.build_window_archive, log)
        ok, objects = device.result()
        if not ok or runtime.result() is None or window.result() is None:
            (TREE / "build.log").write_text("\n".join(log))
            return None
        objects = objects + runtime.result() + [window.result()]
    programs = dict((name, module.build_test(name + ".cpp", objects, log)) for name in (MERGE, PACE))
    (TREE / "build.log").write_text("\n".join(log))
    return programs if all(programs.values()) else None


def run(program, vulkan, settings, words=()):
    """one run: (exit status, None when it never ended; its lines)"""
    env = dict((n, v) for n, v in test_settings.fresh().items() if not n.startswith("LONGRUN_"))
    env.update(settings, HALO2_PORT_RASTER_THREADS="4", LP_NUM_THREADS="2")
    if vulkan:
        # (room for 256 textures, as the device's own test has it: with the 1,024 of a game none is ever let go here)
        env.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_VULKAN_TEXTURE_ROOM="256",
                   HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", "llvmpipe"))
    try:
        p = subprocess.run([str(program)] + list(words), cwd=TREE, env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, timeout=LIMITS[vulkan], text=True, errors="replace")
        return (None if p.returncode == -signal.SIGALRM else p.returncode), p.stdout.splitlines()
    except subprocess.TimeoutExpired as e:
        text = e.stdout or b""
        return None, (text.decode(errors="replace") if isinstance(text, bytes) else text).splitlines()


def results(lines):
    """the lines of a merge_test run two runs share: its checks, its pictures' sums"""
    return [re.sub(r" \(line \d+\)$", "", line) for line in lines if line.startswith(("PASS ", "FAIL ", "merge "))]


def whole(status, lines):
    """whether a merge_test run came to its end by itself"""
    return status in (0, 1) and any(line.startswith("done ") for line in lines) and bool(results(lines))


def stopped(program):
    """the blanks that come at once after a stop of 12 seconds, or None"""
    env = test_settings.fresh()
    p = subprocess.Popen([str(program), "stop"], cwd=TREE, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         text=True)
    try:
        time.sleep(13)
        p.send_signal(signal.SIGCONT)
        found = re.search(r"after the stop: (\d+)", p.communicate(timeout=30)[0])
        return int(found.group(1)) if found else None
    except subprocess.TimeoutExpired:
        p.kill()
        p.communicate()
        return None


def unmended(edge):
    file, words = UNMENDED.get(edge, (None, None))
    if file is None:
        return False
    text = (ROOT / "port" / "graphics" / file).read_text()
    if edge == "stop":
        return "clock_gettime(CLOCK_MONOTONIC, &now)" not in text[text.index("port_vblank_main"):text.index("port_vblank_start")]
    return words in text


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--list", action="store_true", help="say what is counted and when 2^32 comes, run nothing")
    parser.add_argument("--jobs", type=int, default=6, help="runs at a time (default 6)")
    args = parser.parse_args()
    test_settings.own(ROOT / "build" / "port" / "longrun-root", keep=("HALO2_PORT_VULKAN_DEVICE",))
    if args.list:
        for name, (file, _, what, when) in COUNTERS.items():
            print("%-7s %s (%s): %s" % (name, what, file, when))
        return 0
    make_tree()
    module = load_graphics_test()
    programs = build(module)
    if programs is None:
        print("the device or its test programs did not build (build/port/longrun/build.log)")
        return 1
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        plain = dict((v, pool.submit(run, programs[MERGE], v, {})) for v in (True, False))
        jobs = [(edge, program, vulkan, left, pool.submit(run, programs[program], vulkan, dict(
            [("LONGRUN_" + edge, str(left))]))) for edge, program, vulkan, lefts in RUNS for left in lefts]
        stop = pool.submit(stopped, programs[PACE])
        there = any(line.startswith("backend vulkan") for line in plain[True].result()[1])
        first = dict((v, results(p.result()[1])) for v, p in plain.items())
        # what the runs near an edge are held to must be a whole run itself: two that end at once agree in nothing too.
        # (three of its checks are the backend's alone, so the one with no picture ends with failures: the same ones)
        plain = dict((v, p.result()) for v, p in plain.items())
        unfit = ["%s: %s" % ("Vulkan" if v else "no picture", "it never ended" if status is None else
                             "exit status %d after %d lines" % (status, len(lines)))
                 for v, (status, lines) in plain.items() if (there or not v) and (not whole(status, lines) or v and status)]
        if unfit:
            print("the run from zero did not reach its end, so no edge is told (%s)" % "; ".join(unfit))
            return 1
        bad = {}
        for edge, program, vulkan, left, job in jobs:
            status, lines = job.result()
            if vulkan and not there:
                bad.setdefault(edge, "NOT RUN")
                continue
            faults = bad.setdefault(edge, [])
            if status is None:
                faults.append("from %d below, the run never ended" % left)
            elif program == PACE and status != 0:
                faults.append("from %d below, %s" % (left, lines[-1] if lines else "exit %s" % status))
            elif program == MERGE and (status != plain[vulkan][0] or not whole(status, lines)):
                faults.append("from %d below, exit status %d after %d lines" % (left, status, len(lines)))
            elif program == MERGE and results(lines) != first[vulkan]:
                faults.append("from %d below, %d results differ" % (left, sum(
                    1 for a in results(lines) if a not in first[vulkan])))
        blanks = stop.result()
        bad["stop"] = [] if blanks is not None and blanks <= 60 else ["%s blanks at once" % blanks]
    failed = 0
    for edge in list(COUNTERS) + ["stop"]:
        what = COUNTERS[edge][2] if edge in COUNTERS else "a stop of 12 s, as a PC's sleep"
        total = sum(len(lefts) for name, _, _, lefts in RUNS if name == edge) or 1
        if bad[edge] == "NOT RUN":
            print("%s: NOT RUN: no Vulkan here" % what)
        elif not bad[edge]:
            print("%s: holds in %d of %d runs" % (what, total, total))
        else:
            waits = unmended(edge)
            failed += not waits
            print("%s: %s in %d of %d runs (%s)" % (what, "waits for its mend, breaks" if waits else "FAILS",
                                                    len(bad[edge]), total, "; ".join(bad[edge][:3])))
    print("%d edges failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
