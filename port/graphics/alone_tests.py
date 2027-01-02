"""Build and run the host tests that need neither a driver nor the device that test.py builds.
Each includes the file it checks, to reach what is private in it. storage_test.c also links seven files of the device.
watch_limits_test.c links the rest of the watch, the stand-in for the Vulkan loader (host/vulkan_watch_*.c).
vulkan_test.py builds the rest of the device for itself. test.py runs them all as one of its parts.
To run them without the rest, from the worktree's root:

    python3 -B port/graphics/alone_tests.py"""

import concurrent.futures
import pathlib
import sys

sys.path.append(str(pathlib.Path(__file__).resolve().parents[1]))
import test_settings  # noqa: E402  (port/test_settings.py)
from graphics_tools import GRAPHICS, OUT, run, run_test_program, test_result  # noqa: E402

HOST = GRAPHICS / "host"
ALONE_CC = ["clang", "-std=gnu99", "-O2", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
            "-Iport/platform", "-Wno-ignored-attributes"]
ALONE_LIBRARIES = ["-lm", "-ldl", "-lpthread"]
# each test, the files it links and the words its build adds. A shape is the set of states that determines a draw's
# shaders and pipeline (docs/words.md). In 64 bits its record has gaps, which its own check refuses, so
# texture_cache_test.c is a 32-bit program like the game. vertices_test.c is one too, built as the game's link builds its loops
GAME_BITS = ["--target=i686-linux-gnu", "-msse2", "-mfpmath=sse"]
ALONE_TESTS = {
    "tests/bands_test.c": ([GRAPHICS / "graphics_planes.c"], []),
    "host/threads_test.c": ([], []),
    "host/cores_test.c": ([], []),
    "host/kept_test.c": ([GRAPHICS / "graphics_texel_reads.c"], []),
    "host/storage_test.c": ([GRAPHICS / ("graphics_%s.c" % name) for name in (
        "draw", "files", "formats", "frame_file", "frames", "log", "present")], []),
    "host/pixel_checks_test.c": ([], []),
    "host/triangle_draw_test.c": ([], []),
    "host/texture_cache_test.c": ([], GAME_BITS),
    "host/vertices_test.c": ([], [*GAME_BITS, "-O3", "-ffp-contract=off", "-fsigned-char"]),
    "host/watch_limits_test.c": (sorted(HOST.glob("vulkan_watch_*.c")), []),
}
BACKEND_TEST = "host/vulkan_test.py"     # builds and runs vulkan_test.c, which links the rest of the device


def alone_program(test, log):
    """Return the command that runs the test. Build a C test first and return None if the build fails.
    The Vulkan script builds its own test when it runs.
    """
    if test == BACKEND_TEST:
        return [sys.executable, "-B", GRAPHICS / test]
    files, words = ALONE_TESTS[test]
    program = OUT / pathlib.Path(test).stem
    built = run(ALONE_CC + words + [GRAPHICS / test] + files + ALONE_LIBRARIES + ["-o", program], log)
    return None if built.returncode else [program]


def run_alone_test(test):
    """(whether a test passes, its line and its failures for the report, what it said)"""
    log = []
    command = alone_program(test, log)
    if command is None:
        return False, ["%s: did not build" % test], log
    output, errors, status = run_test_program(command, test_settings.fresh())
    log.append("$ %s\n%s%s" % (" ".join(map(str, command)), output, errors))
    result = test_result(output, status)
    checks = [(state, "%s: %s" % (subject, what)) for subject, found in result["checks"].items() for state, what in found]
    failed = [what for state, what in checks if state == "FAIL"]
    whole = status == 0 and result["done"] and bool(checks)
    lines = ["%s, built alone: %d checks pass, %d fail%s" % (
        test, len(checks) - len(failed), len(failed), "" if whole or failed else "; stopped early (exit %s)" % status)]
    lines.extend(f"  {test}: {line}" for line in output.splitlines() if line.startswith("SKIP "))
    return whole and not failed, lines + ["  FAIL %s" % what for what in failed], log


def run_alone_tests(_objs, log, report):
    """every one of these tests; returns 0 when every check of every one passes"""
    status = 0
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        for good, lines, said in pool.map(run_alone_test, [BACKEND_TEST, *ALONE_TESTS]):
            status |= not good
            report.extend(lines)
            log.extend(said)
    return status


def main():
    test_settings.own(OUT / "root", keep=("HALO2_PORT_VULKAN_DEVICE",))
    OUT.mkdir(parents=True, exist_ok=True)
    log, report = [], []
    status = run_alone_tests([], log, report)
    print("\n".join((log if status else []) + report))
    return status


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
