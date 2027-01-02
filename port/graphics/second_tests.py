"""Test the second drawing thread in graphics_second.h and check for data races.
run_second_test compares pictures from second_test.cpp with the thread off and on.
The test reuses memory between calls. The pictures must match even when
the thread runs late, except as SECOND_ROUNDED allows. A separate run deliberately
overwrites vertices to check that the memory check catches it.
run_race_test checks drawing, worker startup, slot reuse and device failure under ThreadSanitizer."""

import concurrent.futures
import os
import re

import test_settings
from card_tests import LAYER_CC, build_layer_tests
from graphics_tools import GRAPHICS, OUT, WATCHED, ROOM_256, SOFTWARE_VULKAN_DEVICE, build_test, headless_fallback, run, run_built

SECOND_TEST = "second_test.cpp"
# Three pictures of thirteen rows, nine checks within a picture, fifteen
# across the swap, one for the queue order and one for device shutdown.
SECOND_CHECKS = 3 * 13 + 9 + 15 + 2
SECOND_PICTURES = 4             # those three, and the one rounded another way
VULKAN = {"HALO2_PORT_GRAPHICS": "vulkan"}
# the runs compared with the first one. In "late" queued calls start when the game's thread waits
# for room or for queued calls to finish.
SECOND_MODES = {
    "off": VULKAN,
    "on": dict(VULKAN, HALO2_PORT_SECOND_THREAD="1"),
    "late": dict(VULKAN, HALO2_PORT_SECOND_THREAD="late"),
    "check": dict(VULKAN, HALO2_PORT_SECOND_THREAD="check"),
    "late, with the backend's check": dict(VULKAN, HALO2_PORT_SECOND_THREAD="late", HALO2_PORT_GRAPHICS_CHECK="1"),
    "software": {"HALO2_PORT_SECOND_THREAD": "1"},      # software skips the second device thread
}
SECOND_QUEUES = {"off": False, "software": False}       # whether a run queues any call: the others do
# These runs show the processor's pixels. The processor follows the thread's
# rounding mode, while the card does not. Require all four pictures but compare
# only the first three with the Vulkan run that has the second thread off.
SECOND_ROUNDED = ("software", "late, with the backend's check")

# ThreadSanitizer, the compiler's own finder of accesses that two threads make in no order. It checks all of the device
# and comes for 64-bit programs alone. Suppress races involving port_vblank_main, which counts
# vertical blanks with the second thread's setting or without.
RACE_TESTS = (SECOND_TEST, "merge_test.cpp")
# Request notes often enough to read the counters while workers draw this short scene.
RACE_WORDS = ("-fsanitize=thread", "-DPORT_RASTER_NOTE_DRAWS=8")
RACE_LEFT_OUT = "race:port_vblank_main\n"
FALLBACK_TEST = "host/fallback_test.c"
WORKER_TEST = "host/worker_test.c"
# VkResult, raster settings and workers still active after a blank wait on two cores.
FALLBACK_RUNS = (
    ("device-lost", -4, {}, 1),
    ("device-memory", -2, {}, 1),
    ("timeout", 2, {}, 1),
    ("host-memory", -1, {"HALO2_PORT_RASTER_THREADS": "2"}, 2),
    ("other-error", -3, {"HALO2_PORT_RASTER_FOLLOW": "0"}, 2),
)


def vulkan_device():
    """Return the caller's device choice, falling back to the software driver only when unset."""
    return os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)


def second_numbers(result, start):
    """Return the unsigned integers on the first line beginning with START, or an empty list if absent."""
    line = next((l for l in result["output"].splitlines() if l.startswith(start + " ")), "")
    return [int(word) for word in line.split() if word.isdigit()]


def run_second_test(objs, log, report):
    """Run second_test.cpp in each of SECOND_MODES and compare the pictures with the second thread off.
    An extra run overwrites vertices after the draw. The memory check must
    report exactly one changed range and identify a vertex buffer.
    Return 1 if the build fails. Return 0 if all runs finish on the headless device.
    Otherwise require passing checks, matching pictures, the expected queue and memory counts,
    and the expected change in the completed extra run. With the watch, the loss
    and pacing runs must pass too. Return 0 on success and 1 on failure."""
    exe = build_test(SECOND_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SECOND_TEST)
        return 1

    def run_mode(settings, tag, words=()):
        env = dict(test_settings.fresh(), HALO2_PORT_RASTER_THREADS="4", **settings)
        env["HALO2_PORT_VULKAN_DEVICE"] = vulkan_device()
        return run_built(exe, log, env, "".join(c if c.isalnum() else "-" for c in tag), words=words)

    def run_named_mode(mode):
        """Pair each regular run with the mode name used in the report."""
        return mode, run_mode(SECOND_MODES[mode], mode)

    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        broken = pool.submit(run_mode, SECOND_MODES["check"], "broken", ("broken",))
        got = dict(pool.map(run_named_mode, SECOND_MODES))
        broken = broken.result()
    if headless_fallback(broken) and all(headless_fallback(result) for result in got.values()):
        report.append("a second thread for the drawing (%s): NOT RUN: no Vulkan here" % SECOND_TEST)
        return 0
    def unavailable(result):
        """Skip only checks of queued work when the device explicitly fell back and the run succeeded."""
        return result["done"] and result["status"] == 0 and "second thread unavailable" in result["output"].splitlines()

    status = 0
    pictures = {mode: [l for l in result["output"].splitlines() if l.startswith("picture ")] for mode, result in got.items()}
    for mode, result in got.items():
        checks = result["checks"].get("second", [])
        wrong = ["FAIL second: %s" % what for state, what in checks if state != "PASS"]
        queue, memory = second_numbers(result, "queued"), second_numbers(result, "kept")
        if len(queue) < 2 or len(memory) != 2:
            wrong.append("missing queue or memory counts")
        queued, waits = (queue + [0, 0])[:2]
        kept, changed = (memory + [0, 0])[:2]
        if len(checks) != SECOND_CHECKS or result["status"] != 0 or not result["done"]:
            wrong.append("%d checks, not the %d it has (exit %s)" % (len(checks), SECOND_CHECKS, result["status"]))
        same = SECOND_PICTURES - (mode in SECOND_ROUNDED)
        if len(pictures[mode]) != SECOND_PICTURES or pictures[mode][:same] != pictures["off"][:same]:
            wrong.append("the pictures are not those without a second thread")
        expect_queue = SECOND_QUEUES.get(mode, True) and not unavailable(result)
        if unavailable(result):
            report.append("second thread (%s): NOT RUN: unavailable" % mode)
        if (queued > 0) != expect_queue:
            wrong.append("%d calls were queued" % queued)
        if changed or (kept > 0) != (mode == "check" and expect_queue):
            wrong.append("the check compared %d pieces, and %d had changed" % (kept, changed))
        report.append("a second thread for the drawing (%s, %s): %d checks pass, %d calls queued, %d waits" %
                      (SECOND_TEST, mode, sum(state == "PASS" for state, _ in checks), queued, waits))
        report += [line for line in result["output"].splitlines() if line.startswith("60 pictures ")]
        report += ["  " + line for line in wrong]
        status |= bool(wrong)
    if WATCHED["folder"]:
        lost = run_mode(dict(SECOND_MODES["late"], WATCH_LOST="1"), "lost", ("lost",))
        ok = lost["done"] and lost["status"] == 0 and "PASS second loss during the queued picture" in lost["output"]
        report.append("card lost with a swap in the queue: " + ("NOT RUN" if unavailable(lost) else "pass" if ok else "FAIL"))
        status |= not (ok or unavailable(lost))
        paced = run_mode(SECOND_MODES["on"], "pace", ("pace",))
        ok = paced["done"] and paced["status"] == 0 and "PASS second two blanks per picture" in paced["output"]
        report += [line for line in paced["output"].splitlines() if line.startswith("300 paced pictures ")]
        if unavailable(paced):
            report.append("pace: NOT RUN: no second thread")
        elif not ok:
            report.append("  FAIL the pace over ten seconds")
            status = 1
    if unavailable(broken):
        report.append("overwritten vertices: NOT RUN: no second thread")
        return status
    found = (broken["status"] == 0 and broken["done"] and second_numbers(broken, "kept")[1:] == [1]
             and "a vertex buffer" in broken["output"])
    report.append("a game that writes over what a queued draw needs: %s" % ("found by the check" if found else "NOT FOUND"))
    return status | (not found)


def run_race_test(_objs, log, report):
    """Check the software queue and the Vulkan drawing thread under ThreadSanitizer.
    Suppress races involving port_vblank_main. Skip the suite if the compiler
    cannot build the probe or the probe cannot run. Skip Vulkan runs that
    do not report a Vulkan backend.
    Return 0 if all tests that run pass without race reports, including when
    all tests are skipped. Return 1 if the test build or a check fails."""
    probe = OUT / "race-probe"
    if run(["clang", *RACE_WORDS, "-x", "c", "-", "-o", str(probe)], log, input="int main(void) { return 0; }\n").returncode or \
            run([str(probe)], log).returncode:
        report.append("accesses without order: NOT RUN: this computer's compiler has no finder for them")
        return 0
    programs, why = build_layer_tests(log, RACE_TESTS, "race", RACE_WORDS)
    if programs is None:
        report.append("accesses without order: %s" % why)
        return 1
    left_out = OUT / "race" / "left-out.txt"
    left_out.write_text(RACE_LEFT_OUT)
    # Disable generated CPU code because the finder cannot see its accesses. The driver is not built with it.
    env = dict(test_settings.fresh(), HALO2_PORT_VERTEX_CODE="0", HALO2_PORT_PIXEL_CODE="0", HALO2_PORT_DRIVER_CODE="0",
               TSAN_OPTIONS="ignore_noninstrumented_modules=1 exitcode=0 suppressions=%s" % left_out)
    env.setdefault("LP_NUM_THREADS", "2")

    def check_race(test, settings, backend, words=()):
        program = programs[test]
        result = run_built(program, log, settings, "race-" + program.name.split("_")[0] + "-" + backend, words=words)
        if backend == "vulkan" and headless_fallback(result):
            report.append("accesses without order (%s): NOT RUN: no Vulkan here" % test)
            return 0
        states = [state for checks in result["checks"].values() for state, _ in checks]
        found = sorted(set(re.findall(r"SUMMARY: ThreadSanitizer: (.*)", result["output"])))
        fine = not found and states and "FAIL" not in states and result["done"] and result["status"] == 0
        if result["status"] != 0 or not result["done"]:
            report.append("  FAIL %s, %s: stopped early or failed (exit %s)" % (test, backend, result["status"]))
        report.append("accesses without order (%s, %s, 64 bits): %d checks pass, %d fail; %s" % (
            test, backend, states.count("PASS"), states.count("FAIL"), "none found" if not found else "FOUND: %d" % len(found)))
        report.extend("  FAIL race: %s" % what.replace(str(OUT), "") for what in found[:12])
        if backend == "headless-queue-check":
            for subject in ("queue's check", "bands' check"):
                if not re.search(r"raster notes, %s: stages compared [1-9]" % subject, result["output"]):
                    report.append("  FAIL %s: no stages compared in the notes" % subject)
                    fine = False
            if re.search(r"raster (queue|pipe) check:", result["output"]):
                report.append("  FAIL the queue or the bands reported a difference")
                fine = False
        return 0 if fine else 1

    # The card takes most draws on the Vulkan runs. Exercise setup and reuse of
    # software slots with eight draws at most in flight and several threads drawing bands.
    software = dict(env, HALO2_PORT_RASTER_THREADS="4", HALO2_PORT_RASTER_FLIGHT="8")
    vulkan = dict(env, HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_VULKAN_DEVICE=vulkan_device(), **ROOM_256,
                  HALO2_PORT_SECOND_THREAD="1", HALO2_PORT_RASTER_THREADS="2")
    status = check_race(SECOND_TEST, software, "headless")
    # The queue check reads texture and palette bytes while earlier draws can still finish.
    checked = dict(software, HALO2_PORT_RASTER_QUEUE="check", HALO2_PORT_RASTER_PIPE="check")
    status |= check_race(SECOND_TEST, checked, "headless-queue-check")
    for test in programs:
        status |= check_race(test, vulkan, "vulkan")

    # Each host test includes the files whose private state it needs.
    folder = OUT / "race"
    for test, includes in ((WORKER_TEST, ("bands",)), (FALLBACK_TEST, ("vulkan", "threads"))):
        skip = {"graphics_graphics_%s.o" % name for name in includes}
        objects = [obj for obj in sorted((folder / "obj").glob("*.o")) if obj.name not in skip]
        programs[test] = folder / (GRAPHICS / test).stem
        if run([*LAYER_CC, *RACE_WORDS, "-I", folder / "platform", GRAPHICS / test, *objects,
                "-no-pie", "-lm", "-ldl", "-lpthread", "-o", programs[test]], log).returncode:
            report.append("accesses without order: %s did not build" % test)
            return 1
    status |= check_race(WORKER_TEST, env, "workers")
    mac = "host/mac_warm_test.c"
    programs[mac] = folder / "mac_warm_test"
    if run([*LAYER_CC, *RACE_WORDS, GRAPHICS / mac, "-no-pie", "-pthread", "-o", programs[mac]], log).returncode:
        report.append("accesses without order: %s did not build" % mac)
        return 1
    for name, settings in (("no-cache", {}), ("warm", {"HALO2_PORT_DRIVER_CODE": "1"}),
                           ("on", {"HALO2_PORT_DRIVER_CODE": "1", "HALO2_PORT_MAC_WARM": "2"}),
                           ("off", {"HALO2_PORT_DRIVER_CODE": "1", "HALO2_PORT_MAC_WARM": "0"})):
        status |= check_race(mac, dict(env, **settings), name)
    for name, error, settings, after in FALLBACK_RUNS:
        status |= check_race(FALLBACK_TEST, dict(env, HALO2_PORT_SECOND_THREAD="1", **settings), name, (str(error), str(after)))
    return status
