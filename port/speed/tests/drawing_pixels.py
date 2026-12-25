"""How the drawing gives its pixels their colours, and which it leaves alone."""
from tests.common import check
from tests.programs import ARM, PC, host_test, lacks_arm, right, told

PLAIN_FORMS = ["as set", ("other draws", {}), "four", "each band both ways", "eight by halves", "by halves, each band both ways",
               "one thread"]


def alpha_kill():
    """Draws that leave a pixel out where a texel's alpha is 0, side by side against a pixel at a time, and two faults put
    in on purpose."""
    what = "the pixels an alpha of 0 leaves out"
    forms = [(2000, 3 if n == 1 else 0, 0, form) for n, form in enumerate(PLAIN_FORMS + [
        "no level kept", ("turned off", {"HALO2_PORT_PIXEL_KILL": "0"})])]
    runs = host_test(what, "alpha_kill_test.c", forms + [
        (2000, 0, 1, ("a stage forgotten", {})), (2000, 0, 2, ("a stage more", {}))])
    if not runs:
        return
    # draws, side by side, pixels shaded, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": colour, depth and counts as a pixel at a time, in nine forms", *right(runs[:9], "2000 draws, ", 4))
    check(what + ": most draws side by side, none with the setting off, over a million pixels",
          all(len(n) == 4 for n in numbers) and all(n[1] > 1000 and n[2] > 1000000 for n in numbers[:8]) and
          numbers[8][1] == 0, numbers)
    check(what + ": each fault put in on purpose is told", *told(runs[9:], 4, 20))


def unchanged_pixels():
    """Draws that leave a pixel as it was where a texel, two of them or a corner's colour is 0, against the same draws with
    every span worked out, and four faults put in on purpose. The bands drawn both ways also hold the stages that go a
    pixel at a time against the walk that always does."""
    what = "the pixels a draw leaves as they were"
    forms = [(3000, 3 if n == 1 else 0, 0, form) for n, form in enumerate(PLAIN_FORMS + [
        ("no machine code", {"HALO2_PORT_PIXEL_CODE": "0"}), ("turned off", {"HALO2_PORT_PIXEL_DARK": "0"})])]
    faults = ("the alpha forgotten", "another blend", "any program", "one of two")
    runs = host_test(what, "unchanged_pixels_test.c", forms + [(3000, 0, n, (fault, {})) for n, fault in enumerate(faults, 1)])
    if not runs:
        return
    # draws, with such a texel, pixels shaded, left as they were, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": colour, depth and counts as with every span worked out, in nine forms", *right(runs[:9], "3000 draws, ", 5))
    check(what + ": hundreds of such draws, none with the setting off", all(len(n) == 5 for n in numbers) and
          all(n[1] > 500 and n[3] > 500000 for n in numbers[:8]) and numbers[8][1] == 0, numbers)
    check(what + ": each fault put in on purpose is told", *told(runs[9:], 5, 2))


def colour_programs():
    """The colour program for eight pixels, as code in AVX2's steps and in SSE4.1's and as a list of steps, against the
    plan's own steps. On ARM, where no code is written, every run is a list's."""
    what = "the colour programs"
    runs = host_test(what, "colour_program_test.c", [
        (40000, 0, "as set"), (40000, 3, ("other programs", {})), (40000, 0, "eight by halves"),
        (40000, 5, ("by halves, other programs", {"HALO2_PORT_PIXEL_WIDE": "halves"})),
        (40000, 7, ("a list", {"HALO2_PORT_PIXEL_CODE": "0"})),
        (40000, 8, ("a list by halves", {"HALO2_PORT_PIXEL_CODE": "0", "HALO2_PORT_PIXEL_WIDE": "halves"}))])
    if not runs or runs[0].numbers[:1] == [0]:
        return                  # (a processor without SSE4.1 has no such programs)
    # programs, choosing by the highest bit, by the lowest, lanes, wrong
    check(what + ": every lane as the plan's own steps give it, in six runs", *right(runs, "", 5))
    check(what + ": tens of thousands, many that choose between two sums", all(
        len(r.numbers) == 5 and r.numbers[0] > 30000 and min(r.numbers[1:3]) > 10000 for r in runs), [r.numbers for r in runs])


def vector_steps():
    """The vector steps that 64-bit ARM takes in its own way against this PC's, the same numbers through both: the last
    line sums up every answer. Left out where there is no ARM compiler or emulator."""
    what = "the vector steps"
    if lacks_arm():
        print("%s: not compared, %s" % (what, lacks_arm()))
        return
    pairs = [host_test(what, "vector_steps_test.c", [("as set",)], host=host) for host in (PC, ARM)]
    if all(pairs):
        (here,), (arm,) = pairs
        check(what + ": 64-bit ARM's answers are the PC's, in every rounding", here.code == arm.code == 0 and
              here.line == arm.line and here.line.startswith("vector_steps: 100 sums, together "), (here.line, arm.line))


def stipple():
    """The stipple pattern's holes: every pixel of a draw against the same draw without the pattern, at once and queued."""
    what = "the stipple pattern"
    runs = host_test(what, "stipple_test.c", [(400, form) for form in (
        "eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "one thread", "no queue")])
    if not runs:
        return
    check(what + ": a hole keeps the target, the depth and the stencil, every other pixel is "
          "the draw's, in seven forms", *right(runs, "100 draws at once, ", 7))
    # draws at once, their pixels, their holes, the same queued, wrong
    numbers = runs[0].numbers
    check(what + ": pixels and holes many, at once and queued",
          len(numbers) == 7 and min(numbers[1:3] + numbers[4:6]) > 50000, runs[0].line)


def half_rows():
    """The setting that works out every second row of a scene, and with its second value every second column of those too:
    where it reaches a draw the others copy them, and where it does not every row is drawn."""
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


def one_colour():
    """Triangles of one colour, worked out once, against every pixel's own colour. One column at a time has no short way."""
    what = "one colour a triangle"
    runs = host_test(what, "one_colour_test.c", [(60, form) for form in (
        "as set", "four", "eight by halves", "by halves, each band both ways", "one thread", "no queue", "no level kept",
        "each band both ways", "every second row", "one")])
    if not runs:
        return
    ok, bad = right(runs, "60 scenes, 2400 draws, ")
    sums = set(r.line.partition("sum ")[2].partition(",")[0] for r in runs)
    check(what + ": the same colours and depths as each pixel's own, in ten forms", ok and len(sums) == 1, bad or sums)
    # scenes, draws, pixels in runs, groups another way, wrong
    ways = [r.numbers[2:4] for r in runs]
    check(what + ": over a hundred thousand pixels in runs and as many groups another way, but one column at a time",
          all(len(w) == 2 and min(w) > 100000 for w in ways[:-1]) and ways[-1] == [0, 0], ways)
