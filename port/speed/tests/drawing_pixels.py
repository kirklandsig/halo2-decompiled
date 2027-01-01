"""Tests of how the drawing gives its pixels their colors, and which it leaves alone.
Each builds a C program of host/ and runs it in several forms or on both hosts (tests/programs.py)."""
import re

from tests.common import check
from tests.programs import ARM, PC, host_test, lacks_arm, right, told

PLAIN_FORMS = ["as set", ("other draws", {}), "four", "each band both ways", "eight by halves",
               "by halves, each band both ways", "one thread"]


def draw_forms(draws, extra):
    """Build the runs without a fault. The arguments of each are the number of draws, how many thousand random numbers
    to skip (3 for the second form, which so gets other draws) and the fault, 0 for none."""
    return [(draws, 3 if index == 1 else 0, 0, form) for index, form in enumerate(PLAIN_FORMS + extra)]


def alpha_kill():
    """Compare parallel and single-pixel shading when a texel's zero alpha discards a pixel.
    Check that the test catches both a missing stage and an extra one."""
    what = "the pixels an alpha of 0 leaves out"
    forms = draw_forms(2000, ["no level kept", ("turned off", {"HALO2_PORT_PIXEL_KILL": "0"})])
    runs = host_test(what, "alpha_kill_test.c", forms + [
        (2000, 0, 1, ("a stage forgotten", {})), (2000, 0, 2, ("a stage more", {}))])
    if not runs:
        return
    # draws, side by side, pixels shaded, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": color, depth and counts as a pixel at a time, in nine forms", *right(runs[:9], "2000 draws, ", 4))
    check(what + ": most draws side by side, none with the setting off, over a million pixels",
          all(len(n) == 4 for n in numbers) and all(n[1] > 1000 and n[2] > 1000000 for n in numbers[:8]) and
          numbers[8][1] == 0, numbers)
    check(what + ": each fault put in on purpose is told", *told(runs[9:], 4, 20))


def unchanged_pixels():
    """Compare draws that skip unchanged pixels with draws that shade every span.
    A zero color at a corner or in one or two texels can leave a pixel unchanged.
    Check the plain and wide walks too, and verify that the test catches five deliberate faults."""
    what = "the pixels a draw leaves as they were"
    forms = draw_forms(3000, [("no machine code", {"HALO2_PORT_PIXEL_CODE": "0"}),
                              ("every count asked for", {"HALO2_PORT_RASTER_COUNTS": "1"}),
                              ("turned off", {"HALO2_PORT_PIXEL_DARK": "0"})])
    faults = ("the alpha forgotten", "another blend", "any program", "one of two", "a corner's red alone")
    runs = host_test(what, "unchanged_pixels_test.c",
                     forms + [(6000, 1, n, (fault, {})) for n, fault in enumerate(faults, 1)])
    if not runs:
        return
    # draws, with such a texel or corner color, passes by rows of that kind, pixels shaded,
    # blends minus changed target words in qualifying draws, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": color, depth and counts as with every span worked out, in ten forms",
          *right(runs[:10], "3000 draws, ", 6))
    check(what + ": hundreds of qualifying draws, none with the setting off",
          all(len(n) == 6 for n in numbers) and all(n[1] > 500 for n in numbers[:9]) and numbers[9][1:3] == [0, 0], numbers)
    bad_estimates = [r.line for r in runs[:9] if len(r.numbers) != 6 or r.numbers[4] <= 500000 or
                     "%d pixels estimated unchanged" % r.numbers[4] not in r.line]
    check(what + ": over half a million pixels estimated unchanged with the shortcut on", not bad_estimates, bad_estimates)
    check(what + ": many of them passes that go by rows, where eight pixels go together",
          all(n[2] > 300 for n in numbers[:2]) and numbers[2][2] == 0, numbers)
    check(what + ": each fault put in on purpose is told", *told(runs[10:], 6, 2))


def dark_rows():
    """Compare draws that leave out stretches of a row whose texels change nothing with draws that shade every span.
    Compare the count of second levels weighed only with raster counts on and the wide check off.
    That combination turns the shortcut off."""
    what = "the stretches of a row left as they are"
    taken = ["as set", "eight by halves", "one thread", "no queue", "each band both ways", "by halves, each band both ways"]
    others = ["four", "no level kept",
              ("every count asked for", {"HALO2_PORT_RASTER_COUNTS": "1"}), ("turned off", {"HALO2_PORT_PIXEL_DARK": "0"})]
    runs = host_test(what, "dark_rows_test.c", [(3000, k, form) for k, form in enumerate(taken + others)])
    if not runs:
        return
    # draws, pixels shaded, in stretches left out, wrong
    check(what + ": color, depth, stencil and counts as with every span worked out, in ten forms",
          *right(runs, "3000 draws, ", 4))
    left = [r.numbers[2] if len(r.numbers) == 4 else -1 for r in runs]
    check(what + ": over a million pixels, and none where the shortcut does not reach",
          min(left[:len(taken)]) > 1000000 and left[len(taken):] == [0] * len(others), left)


def color_programs():
    """Compare eight-pixel color programs with the plan's individual steps.
    Some programs read a pair, a texel of two bytes whose parts may be signed.
    Test generated AVX2 or SSE4.1 code where available and lists of steps. ARM uses lists throughout."""
    what = "the color programs"
    runs = host_test(what, "color_program_test.c", [
        (40000, 0, "as set"), (40000, 3, ("other programs", {})), (40000, 0, "eight by halves"),
        (40000, 5, ("by halves, other programs", {"HALO2_PORT_PIXEL_WIDE": "halves"})),
        (40000, 7, ("a list", {"HALO2_PORT_PIXEL_CODE": "0"})),
        (40000, 8, ("a list by halves", {"HALO2_PORT_PIXEL_CODE": "0", "HALO2_PORT_PIXEL_WIDE": "halves"}))])
    if not runs:
        return
    if all(r.code == 0 and r.numbers == [0] * 6 for r in runs):
        print(what + ": not run, no color programs on this processor")
        return
    # programs, choosing by the highest bit, by the lowest, reading a signed part, lanes, wrong
    check(what + ": every lane as the plan's own steps give it, in six runs", *right(runs, "", 6))
    check(what + ": tens of thousands, many that choose between two sums, thousands that read a signed part", all(
        len(r.numbers) == 6 and r.numbers[0] > 30000 and min(r.numbers[1:3]) > 10000 and r.numbers[3] > 3000 for r in runs),
          [r.numbers for r in runs])


def vector_steps():
    """Compare the final checksums of the same vector operations on this PC and emulated 64-bit ARM.
    Skip the comparison if the ARM build or emulator tools are missing."""
    what = "the vector steps"
    missing = lacks_arm()
    if missing:
        print("%s: not compared, %s" % (what, missing))
        return
    pairs = [host_test(what, "vector_steps_test.c", [("as set",)], host=host) for host in (PC, ARM)]
    if all(pairs):
        (here,), (arm,) = pairs
        check(what + ": 64-bit ARM's answers are the PC's, in every rounding", here.code == arm.code == 0 and
              here.line == arm.line and re.fullmatch(r"vector_steps: 100 sums, together [0-9a-f]{16}", here.line),
              (here.line, arm.line))


def stipple():
    """Check that stipple holes preserve color, depth and stencil in both immediate and queued draws."""
    what = "the stipple pattern"
    runs = host_test(what, "stipple_test.c", [(400, form) for form in (
        "eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "one thread", "no queue")])
    if not runs:
        return
    check(what + ": a hole keeps the target, the depth and the stencil, every other pixel is "
          "the draw's, in seven forms", *right(runs, "100 draws at once, ", 7))
    # draws at once, words the unstippled draw changes at kept pixels and at holes, the same queued, wrong
    numbers = runs[0].numbers
    check(what + ": pixels and holes many, at once and queued",
          len(numbers) == 7 and min(numbers[1:3] + numbers[4:6]) > 50000, runs[0].line)


def half_rows():
    """Check that odd rows copy the even row above, optionally copying even columns into odd columns too.
    Draws outside this mode must match the full-resolution draw."""
    what = "every second row"
    wide = "HALO2_PORT_PIXEL_WIDE"
    reached = [(240, "eight or four columns at a time"), (240, "four"), (240, "one thread"), (240, "count", "no queue"),
               (240, "columns", "as set"), (240, "columns", ("columns too, four at a time", {wide: "4"})),
               (240, "count", "columns", ("columns too, no queue", {"HALO2_PORT_RASTER_QUEUE": "0"})),
               (240, "eight by halves"), (240, "columns", ("columns too, by halves", {wide: "halves"}))]
    whole = [(240, "whole", "one"), (240, "whole", "each band both ways"),
             (240, "whole", ("the band's check", {"HALO2_PORT_RASTER_BAND": "check"})),
             (240, "whole", "columns", ("columns too, each band both ways", {wide: "check"}))]
    runs = host_test(what, "half_rows_test.c", reached + whole)
    if not runs:
        return
    check(what + ": the even rows as they were, each odd one as the row above, other draws whole, "
          "in eight forms; every second column too, in five", *right(runs, "240 draws, ", 4))
    halves = [r.numbers[1] if len(r.numbers) == 4 else -1 for r in runs]
    check(what + ": many draws where the setting reaches, none where it does not",
          min(halves[:len(reached)]) > 100 and halves[len(reached):] == [0] * len(whole), halves)


def one_color():
    """Compare shading every pixel with reusing a triangle's color within each band.
    The single-column path skips the shortcut."""
    what = "one color a triangle"
    runs = host_test(what, "one_color_test.c", [(60, form) for form in (
        "as set", "four", "eight by halves", "by halves, each band both ways", "one thread", "no queue", "no level kept",
        "each band both ways", "every second row", "one")])
    if not runs:
        return
    ok, bad = right(runs, "60 scenes, 2400 draws, ")
    sums = set(r.line.partition("sum ")[2].partition(",")[0] for r in runs)
    check(what + ": the same colors and depths as each pixel's own, in ten forms", ok and len(sums) == 1 and
          re.fullmatch(r"[0-9a-f]{16}", next(iter(sums))), bad or sums)
    # The line gives scenes, draws, pixels in runs, groups another way, a hexadecimal checksum and errors.
    ways = [r.numbers[2:4] for r in runs]
    check(what + ": over a hundred thousand pixels in runs and as many groups another way, but one column at a time",
          all(len(w) == 2 and min(w) > 100000 for w in ways[:-1]) and ways[-1] == [0, 0], ways)
