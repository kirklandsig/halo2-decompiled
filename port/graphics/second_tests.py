"""Test the second drawing thread in graphics_second.h and check for data races.
run_second_test compares pictures from second_test.cpp with the thread off and on.
The game reuses the memory it passes to each call. The pictures must match even when
the thread runs late, except as SECOND_ROUNDED allows. A separate run deliberately
overwrites vertices to check that the memory check catches it.
run_race_test runs second_test.cpp and merge_test.cpp under ThreadSanitizer."""

import concurrent.futures
import os
import re

import test_settings
from card_tests import build_layer_tests, vulkan_line
from graphics_tools import OUT, ROOM_256, SOFTWARE_VULKAN_DEVICE, build_test, run, run_built

SECOND_TEST = "second_test.cpp"
SECOND_CHECKS = 47              # thirteen rows in each of three pictures, three on states, two on tests, the asking, a
                                # release, a full queue
SECOND_PICTURES = 4             # those three, and the one rounded another way
VULKAN = {"HALO2_PORT_GRAPHICS": "vulkan"}
# the runs compared with the first one. In "late" no queued call runs before the game's thread waits for it
SECOND_MODES = {
    "off": VULKAN,
    "on": dict(VULKAN, HALO2_PORT_SECOND_THREAD="1"),
    "late": dict(VULKAN, HALO2_PORT_SECOND_THREAD="late"),
    "check": dict(VULKAN, HALO2_PORT_SECOND_THREAD="check"),
    "late, with the backend's check": dict(VULKAN, HALO2_PORT_SECOND_THREAD="late", HALO2_PORT_GRAPHICS_CHECK="1"),
    "software": {"HALO2_PORT_SECOND_THREAD": "1"},      # the software way keeps to the game's thread
}
SECOND_QUEUES = {"off": False, "software": False}       # whether a run queues any call: the others do
# These runs show the processor's pixels. The processor follows the thread's
# rounding mode, while the card does not. Require all four pictures but compare
# only the first three with the Vulkan run that has the second thread off.
SECOND_ROUNDED = ("software", "late, with the backend's check")

# ThreadSanitizer, the compiler's own finder of accesses that two threads make in no order. It checks all of the device
# and comes for 64-bit programs alone. The vertical blank's thread (port_vblank_main) is left out: it counts the blanks
# beside the game, with the second thread's setting or without
RACE_TESTS = (SECOND_TEST, "merge_test.cpp")
RACE_WORDS = ("-fsanitize=thread",)
RACE_LEFT_OUT = "race:port_vblank_main\n"


def vulkan_device():
    """Return the caller's device choice, falling back to the software driver only when unset."""
    return os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)


def second_numbers(result, start):
    """the numbers of the test's line that begins with START"""
    line = next((l for l in result["output"].splitlines() if l.startswith(start + " ")), "")
    return [int(word) for word in line.split() if word.isdigit()]


def run_second_test(objs, log, report):
    """Run second_test.cpp in each of SECOND_MODES and compare the pictures with the second thread off.
    An extra run overwrites vertices while a queued draw still needs them. The memory check must
    report exactly one changed range and identify a vertex buffer.
    Return 1 if the build fails. Return 0 if the run with the second thread off reports no Vulkan backend.
    Otherwise return 0 if the regular runs pass and report no changes, the pictures compared match
    and the extra run reports the expected change. Return 1 otherwise. For the extra run, check
    only its output."""
    exe = build_test(SECOND_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SECOND_TEST)
        return 1

    def run_mode(settings, tag, words=()):
        env = dict(test_settings.fresh(), HALO2_PORT_RASTER_THREADS="4", **settings)
        env["HALO2_PORT_VULKAN_DEVICE"] = vulkan_device()
        return run_built(exe, log, env, "".join(c if c.isalnum() else "-" for c in tag), words=words)

    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        broken = pool.submit(run_mode, SECOND_MODES["check"], "broken", ("broken",))
        got = dict(zip(SECOND_MODES, pool.map(lambda mode: run_mode(SECOND_MODES[mode], mode), SECOND_MODES)))
        broken = broken.result()
    if not vulkan_line(got["off"]["output"]):
        report.append("a second thread for the drawing (%s): NOT RUN: no Vulkan here" % SECOND_TEST)
        return 0
    status = 0
    pictures = {mode: [l for l in result["output"].splitlines() if l.startswith("picture ")] for mode, result in got.items()}
    for mode, result in got.items():
        checks = result["checks"].get("second", [])
        wrong = ["FAIL second: %s" % what for state, what in checks if state != "PASS"]
        queued, waits = (second_numbers(result, "queued") + [0, 0])[:2]
        kept, changed = (second_numbers(result, "kept") + [0, 0])[:2]
        if len(checks) != SECOND_CHECKS or result["status"] != 0 or not result["done"]:
            wrong.append("%d checks, not the %d it has (exit %s)" % (len(checks), SECOND_CHECKS, result["status"]))
        same = SECOND_PICTURES - (mode in SECOND_ROUNDED)
        if len(pictures[mode]) != SECOND_PICTURES or pictures[mode][:same] != pictures["off"][:same]:
            wrong.append("the pictures are not those without a second thread")
        if (queued > 0) != SECOND_QUEUES.get(mode, True):
            wrong.append("%d calls were queued" % queued)
        if changed or (kept > 0) != (mode == "check"):
            wrong.append("the check compared %d pieces, and %d had changed" % (kept, changed))
        report.append("a second thread for the drawing (%s, %s): %d checks pass, %d calls queued, %d waits" %
                      (SECOND_TEST, mode, sum(state == "PASS" for state, _ in checks), queued, waits))
        report += ["  " + line for line in wrong]
        status |= bool(wrong)
    found = second_numbers(broken, "kept")[1:] == [1] and "a vertex buffer" in broken["output"]
    report.append("a game that writes over what a queued draw needs: %s" % ("found by the check" if found else "NOT FOUND"))
    return status | (not found)


def run_race_test(_objs, log, report):
    """Run RACE_TESTS under ThreadSanitizer with the second drawing thread on.
    Ignore reports from the display thread. Skip the suite if the compiler
    cannot build the probe or the probe cannot run. Skip individual programs
    that do not report a Vulkan backend.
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
    # (no code written as the program runs: the finder would not see its accesses. The driver is not built with it)
    env = dict(test_settings.fresh(), HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_SECOND_THREAD="1", HALO2_PORT_RASTER_THREADS="2",
               HALO2_PORT_VERTEX_CODE="0", HALO2_PORT_PIXEL_CODE="0", HALO2_PORT_DRIVER_CODE="0", **ROOM_256,
               HALO2_PORT_VULKAN_DEVICE=vulkan_device(),
               TSAN_OPTIONS="ignore_noninstrumented_modules=1 exitcode=0 suppressions=%s" % left_out)
    env.setdefault("LP_NUM_THREADS", "2")
    status = 0
    for test, program in programs.items():
        result = run_built(program, log, env, "race-" + test.split("_")[0])
        if not vulkan_line(result["output"]):
            report.append("accesses without order (%s): NOT RUN: no Vulkan here" % test)
            continue
        states = [state for checks in result["checks"].values() for state, _ in checks]
        found = sorted(set(re.findall(r"SUMMARY: ThreadSanitizer: (.*)", result["output"])))
        fine = not found and states and "FAIL" not in states and result["done"]
        report.append("accesses without order (%s, the second thread on, 64 bits): %d checks pass, %d fail; %s" % (
            test, states.count("PASS"), states.count("FAIL"), "none found" if not found else "FOUND: %d" % len(found)))
        report += ["  FAIL race: %s" % what.replace(str(OUT), "") for what in found[:12]]
        status |= not fine
    return status
