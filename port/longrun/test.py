#!/usr/bin/env python3
"""port/longrun/test.py: the graphics device's counters across 2^32, which a game reaches after days, tried in a minute or two.

    python3 port/longrun/test.py            # every edge, on the host's software Vulkan device where there is one
    python3 port/longrun/test.py --list     # the edges and when a game reaches them

The port's sources are copied to build/port/longrun/, and each counter in the copy gets a start value from the
environment, just below 2^32. Every run must end, and its count must go past the edge. Each drawing run (merge_test)
must match a run from zero in its exit status, check results and picture sums. In the pace test (host/pace_test.cpp)
showing a frame may take four vertical blanks, not counting the time in which a thread was ready to run and had no
processor. One more run stops the program for some seconds, as a PC's sleep does, and counts the vertical blanks that
come at once after it.

The exit status is 0 when every edge holds, 1 when one fails, and 3 when none
fails but the edges of the Vulkan backend could not be tried here.

Start with COUNTERS for what each counter measures and RUNS for the starting
points to try. main builds the programs and reports the results. run_edges
runs the comparisons and the stop test.

docs/counters.md lists the counters and what can happen at each edge.
The tests need Python 3 and clang. They need no game data or window.
"""
import argparse
import collections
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
from itertools import zip_longest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
TREE = ROOT / "build" / "port" / "longrun"
LINKED = ("src", "include", "config", "docs", "tools")
# seconds a run may take, on the Vulkan backend and off it: one that needs more never ends (15 and 3 on a quiet PC,
# 60 and 25 on a loaded one)
LIMITS = {True: 3600, False: 1200}
# The child sets up its device and waits 0.3 s before stopping, leaving roughly 12 s before SIGCONT.
RESUME_DELAY_SECONDS = 13
MAX_BLANKS_AFTER_RESUME = 60
NOT_ALL_RUN = 3     # the exit status when nothing failed and the Vulkan edges were not tried

START = """
/* port/longrun/test.py: this counter's start value, below 2^32, and a line at the program's end once the count has gone
   past the edge: a count of 64 bits stands above 2^32 then, and one of 32 bits near 0 again */
#include <stdio.h>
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
static void __attribute__((destructor)) longrun_%(name)s_end(void)
{
	unsigned long long const edge = 0x100000000ull, count = %(count)s;
	if (getenv("LONGRUN_%(name)s") && (sizeof(%(count)s) > 4 ? count >= edge : count < edge / 2))
		printf("%(past)s\\n");
}
"""
# file: the source file that has the count; set: the statement that starts it at the edge; count: the count itself; what: what
# it counts; when: how soon a game reaches 2^32 (docs/counters.md has the sums)
Counter = collections.namedtuple("Counter", "file set count what when")
COUNTERS = {
    "draws": Counter("graphics_vulkan.c", "port_vk_draw_now = start;", "port_vk_draw_now",
                     "the Vulkan backend's pixel stage draws", "about 3 days in a level"),
    "images": Counter("graphics_vulkan.c", "port_vulkan_clock = start;", "port_vulkan_clock",
                      "uses of the Vulkan backend's images", "about 1.5 days in a level"),
    "given": Counter("graphics_vulkan.c", "port_vk_submitted = port_vk_finished = start;", "port_vk_submitted",
                     "the Vulkan backend's submissions", "about 550 days"),
    "queued": Counter("graphics_queue.c", "port_raster_number_from((unsigned long)start);", "port_raster_queued_count",
                      "the software path's queued draws", "3 to 11 days in a level"),
    "blanks": Counter("graphics_device.c", "port_blanks = port_pacing_blank = (unsigned long)start;", "port_blanks",
                      "the vertical blanks", "828 days"),
    # A new epoch starts when the device calls port_memory_changes.
    # Marking individual textures with port_memory_changes_of leaves the epoch unchanged.
    "epoch": Counter("graphics_target.c", "port_memory_epoch = (unsigned long)start;", "port_memory_epoch",
                     "the memory's epochs", "35 days at least"),
}
PAST = "longrun: %s went past 2^32"         # a run's line at its end (START)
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
    """Replace the copy of port/ in build/port/longrun/, set the counters' start values and link to the rest."""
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
    for name, counter in COUNTERS.items():
        path = graphics / counter.file
        text = path.read_text()
        path.write_text(text + START % {"name": name, "set": counter.set, "count": counter.count, "past": PAST % name})


def load_graphics_test():
    """Load the graphics device's own test script from the copy."""
    spec = importlib.util.spec_from_file_location("longrun_graphics_test", TREE / "port" / "graphics" / "test.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    module.OUT.mkdir(parents=True, exist_ok=True)
    return module


def build(module):
    """Build the two test programs with MODULE, the device's test script. Return {name: path}, or None if one does not build."""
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
    programs = {name: module.build_test(name + ".cpp", objects, log) for name in (MERGE, PACE)}
    (TREE / "build.log").write_text("\n".join(log))
    return programs if all(programs.values()) else None


def run(program, vulkan, settings):
    """Return the exit status and output lines. A timeout or SIGALRM gives a status of None."""
    env = {n: v for n, v in test_settings.fresh().items() if not n.startswith("LONGRUN_")}
    env.update(settings, HALO2_PORT_RASTER_THREADS="4", LP_NUM_THREADS="2")
    if vulkan:
        # (room for 256 textures, as the device's own test has it: with the 1,024 of a game none is ever let go here.
        # No limit on a wait for the card. When the processor draws, the backend normally allows 120 s per fence wait.
        # A timeout can leave the test reading the previous picture. LIMITS is for a run that stands still)
        env.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_VULKAN_WAIT="0", HALO2_PORT_VULKAN_TEXTURE_ROOM="256",
                   HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", "llvmpipe"))
    try:
        p = subprocess.run([str(program)], cwd=TREE, env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, timeout=LIMITS[vulkan], text=True, errors="replace")
        return (None if p.returncode == -signal.SIGALRM else p.returncode), p.stdout.splitlines()
    except subprocess.TimeoutExpired as e:
        text = e.stdout or b""
        return None, (text.decode(errors="replace") if isinstance(text, bytes) else text).splitlines()


def results(lines):
    """Return the checks and picture sums from merge_test for comparison between runs.
    Remove trailing source line numbers from the results."""
    return [re.sub(r" \(line \d+\)$", "", line) for line in lines if line.startswith(("PASS ", "FAIL ", "merge "))]


def whole(status, lines):
    """Return whether a merge_test run came to its end by itself."""
    return status in (0, 1) and any(line.startswith("done ") for line in lines) and bool(results(lines))


def stopped(program):
    """Have the pace test stop itself and let it go on. Return the blanks in the first 0.2 seconds after that, or None."""
    env = test_settings.fresh()
    p = subprocess.Popen([str(program), "stop"], cwd=TREE, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         text=True)
    try:
        time.sleep(RESUME_DELAY_SECONDS)
        p.send_signal(signal.SIGCONT)
        found = re.search(r"after the stop: (\d+)", p.communicate(timeout=30)[0])
        return int(found.group(1)) if found else None
    except subprocess.TimeoutExpired:
        p.kill()
        p.communicate()
        return None


def from_zero(reference_runs):
    """Return the faults in the reference runs that start from zero.
    REFERENCE_RUNS maps each choice of Vulkan or software to its exit status and output lines.
    Each reference run that we check must finish because two incomplete runs can give identical
    empty results. We skip the Vulkan run unless it reports "backend vulkan". Otherwise it must pass.
    Three checks apply only to Vulkan, so the software run may finish with
    status 0 or 1. We do not check which tests fail in that run. Runs near
    the edge must match its status and results."""
    unfit = []
    for vulkan, (status, lines) in reference_runs.items():
        if vulkan and not vulkan_there(reference_runs):
            continue
        if status is None:
            unfit.append((vulkan, "it never ended"))
        elif not whole(status, lines) or vulkan and status:
            wrong = [line for line in lines if line.startswith("FAIL ")] if vulkan else []
            unfit.append((vulkan, "; ".join(["exit status %d after %d lines" % (status, len(lines))] + wrong[:3])))
    return ["%s: %s" % ("Vulkan" if vulkan else "no picture", what) for vulkan, what in unfit]


def vulkan_there(reference_runs):
    return any(line.startswith("backend vulkan") for line in reference_runs[True][1])


def fault_at(program, status, lines, reference_run):
    """What is wrong with a run near an edge, or None. Only drawing runs are held against REFERENCE_RUN."""
    if status is None:
        return "the run never ended"
    if program == PACE:
        if status == 0:
            return None
        # The line that the count went past its edge comes last and says nothing about the fault.
        said = [line for line in lines if not line.startswith("longrun: ")]
        return said[-1] if said else "exit %s" % status
    reference_status, reference_lines = reference_run
    if status != reference_status or not whole(status, lines):
        return "exit status %d after %d lines" % (status, len(lines))
    pairs = zip_longest(results(reference_lines), results(lines))
    differences = sum(expected != actual for expected, actual in pairs)
    return "%d results differ" % differences if differences else None


def fault_past(edge, program, status, lines, reference_run):
    """What is wrong with a run that has to go past EDGE, or None. One whose count stayed below 2^32 proves nothing."""
    fault = fault_at(program, status, lines, reference_run)
    if fault is None and PAST % edge not in lines:
        return "its count did not go past 2^32"
    return fault


def run_edges(programs, jobs):
    """Run the counter tests and the stop test.
    Return the runs from zero, the faults for each edge and the blank count after
    the stop. A Vulkan edge gets None if the reference run does not report Vulkan."""
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        reference_jobs = {vulkan: pool.submit(run, programs[MERGE], vulkan, {}) for vulkan in (True, False)}
        near = [(edge, program, vulkan, left, pool.submit(run, programs[program], vulkan, {"LONGRUN_" + edge: str(left)}))
                for edge, program, vulkan, lefts in RUNS for left in lefts]
        stop = pool.submit(stopped, programs[PACE])
        reference_runs = {vulkan: job.result() for vulkan, job in reference_jobs.items()}
        faults = {}
        for edge, program, vulkan, left, job in near:
            status, lines = job.result()
            if vulkan and not vulkan_there(reference_runs):
                faults[edge] = None
                continue
            fault = fault_past(edge, program, status, lines, reference_runs[vulkan])
            faults.setdefault(edge, []).extend(["from %d below, %s" % (left, fault)] if fault else [])
        return reference_runs, faults, stop.result()


def tell(what, runs, faults):
    """An edge's line; whether it holds, or None when it was not tried."""
    if faults is None:
        print("%s: NOT RUN: no Vulkan here" % what)
        return None
    if faults:
        print("%s: FAILS in %d of %d runs (%s)" % (what, len(faults), runs, "; ".join(faults[:3])))
    else:
        print("%s: holds in %d of %d runs" % (what, runs, runs))
    return not faults


def main():
    """Build the test programs, run them from zero and from below each edge, and tell which edges hold."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--list", action="store_true", help="say what is counted and when 2^32 comes, run nothing")
    parser.add_argument("--jobs", type=int, default=6, help="runs at a time (default 6)")
    args = parser.parse_args()
    test_settings.own(ROOT / "build" / "port" / "longrun-root", keep=("HALO2_PORT_VULKAN_DEVICE",))
    if args.list:
        for name, counter in COUNTERS.items():
            print("%-7s %s (%s): %s" % (name, counter.what, counter.file, counter.when))
        return 0
    make_tree()
    programs = build(load_graphics_test())
    if programs is None:
        print("the device or its test programs did not build (build/port/longrun/build.log)")
        return 1
    reference_runs, faults, blanks = run_edges(programs, args.jobs)
    unfit = from_zero(reference_runs)
    if unfit:
        print("the run from zero did not reach its end, so no edge is told (%s)" % "; ".join(unfit))
        return 1
    held = [tell(counter.what, sum(len(lefts) for edge, _, _, lefts in RUNS if edge == name), faults[name])
            for name, counter in COUNTERS.items()]
    resumed = blanks is not None and blanks <= MAX_BLANKS_AFTER_RESUME
    held.append(tell("a stop of 12 s, as a PC's sleep", 1, [] if resumed else ["%s blanks at once" % blanks]))
    print("%d edges failed, %d not run" % (held.count(False), held.count(None)))
    return 1 if False in held else NOT_ALL_RUN if None in held else 0


if __name__ == "__main__":
    sys.exit(main())
