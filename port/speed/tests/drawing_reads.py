"""How the drawing reads its textures."""
from tests.common import check
from tests.programs import PC, host_test, right


def level_as_bytes():
    """A level straight to the bytes a card's image takes against the texels decoded, once with the stage's own check of
    each level too."""
    what = "a level as bytes"
    runs = host_test(what, "card_bytes_test.c", [
        (2500, 0, "as set"), (2500, 1, "as set"), (2500, 2, "as set"),
        (300, 3, ("each level both ways", {"HALO2_PORT_PIXEL_DECODE": "check"}))], host=PC)
    if not runs:
        return
    # levels, texels, kinds, refused, wrong
    check(what + ": each over its divisor is the texel's value to the bit, nothing past the level is written, "
          "and four together are the texel and its neighbours", *right(runs, "", 5))
    check(what + ": every kind of texel, millions of texels, and what has no such bytes refused",
          all(r.numbers[2] == 14 and r.numbers[1] > 300000 and r.numbers[3] == 3 * r.numbers[0] for r in runs),
          [r.numbers for r in runs])


def level_bound():
    """The bound that gives a triangle's stage level 0 on a whole band against the level at each pixel."""
    what = "the levels' bound"
    runs = host_test(what, "level_bound_test.c", [
        (40000, "as set"), (40000, "cubes", "as set"), (40000, "eight by halves"), (40000, "cubes", "eight by halves")])
    if not runs:
        return
    # cases, at the edge, of them bound, ...
    ok, bad = right(runs[:1], "40000 cases, ")
    check(what + ": level 0 at every pixel, each case at the bound's edge",
          ok and runs[0].numbers[1] > 30000 and runs[0].numbers[2] > 25000, bad or runs[0].line)
    ok, bad = right(runs[1:2], "40000 cases, ")
    check(what + ": a cube map's stage, each case at the bound's edge",
          ok and runs[1].numbers[1] > 30000 and runs[1].numbers[2] > 2500, bad or runs[1].line)
    check(what + ": the same with the eight done by halves", *right(runs[2:], "40000 cases, "))


def wide_reads(halves=False):
    """Eight reads of one level at once against the reads that take any lanes, volumes with their borders against the
    plain read of each pixel, and the levels kept worked out against the memory's bytes. With HALVES the eight are done
    with registers of four."""
    how = " by halves" if halves else ""
    what = "the eight reads at once" + how
    runs = host_test(what, "wide_reads_test.c", [(5000, part, "eight by halves" if halves else "as set") for part in range(4)],
                     name="wide-reads" + how.replace(" ", "-"), words=["-DTEST_HALVES"] if halves else [])
    if not runs:
        return
    lines = [r.line for r in runs]
    here = lines[0] != "wide_reads: no eight lanes here"
    # draws, spans, in blocks, swizzled, in rows, of cube maps, of kept levels, worked out again, stale, of volumes, past a
    # border, wrong: the sums of the four parts
    sums = [sum(x) for x in zip(*(r.numbers for r in runs))]
    check(what + ": the same bits and counts as the reads that take any lanes",
          all(r.code == 0 for r in runs) and (not here or (sums[0] == 20000 and sums[-1] == 0)), lines)
    check(what + ": blocks, swizzled texels, rows and cube maps each taken often", not here or min(sums[2:6]) > 3000, sums)
    check(what + ": volumes in every address mode, many of their pixels past a border",
          not here or (len(sums) == 12 and sums[9] > 100000 and sums[10] > 500000), sums)
    check("the kept levels" + how + ": read often, worked out again when their bytes changed, never stale",
          not here or (sums[6] > 50000 and sums[7] > 200 and sums[8] == 0), sums)


def wide_reads_by_halves():
    wide_reads(True)


def row_reads():
    """The shorter ways of a pass that steps along a texture's rows, of a stage whose texture is one colour, and of places
    millions of texels away, against each pixel's own reads."""
    what = "the simple reads"
    forms = [(10000, 0, "as set"), (10000, 2, ("other draws", {})), (10000, 0, "four"), (10000, 0, "eight by halves"),
             (10000, 0, "by halves, each band both ways"), (10000, 0, "each band both ways"), (10000, 0, "one thread"),
             (10000, 0, "no queue"), (10000, 0, "no level kept"),
             (10000, 0, ("both turned off", {"HALO2_PORT_PIXEL_EVEN": "0", "HALO2_PORT_PIXEL_ALIKE": "0"}))]
    runs = host_test(what, "row_reads_test.c", forms)
    if not runs:
        return
    ok, bad = right(runs, "10000 draws, ", 9)
    check(what + ": by rows, of one colour and far away, every pixel as its own reads give it, in ten forms", ok, bad)
    if not ok:
        return
    with open("/proc/cpuinfo") as f:
        eight = "sse4_1" in f.read().split()
    # draws, by rows, of these larger or smaller, off the grid, with a moved read, of one colour, far away, pixels, wrong
    numbers = [r.numbers for r in runs]
    wide = [n for n in (numbers[0], numbers[1], numbers[3])] if eight else []
    check(what + ": each way taken often, and none where it is turned off",
          all(n[1] > 150 and n[2] > 100 and n[3] > 150 and n[4] > 70 for n in wide) and
          all(n[5] > 150 for n in numbers[:4]) and all(n[6] > 100 for n in numbers[:2]) and numbers[9][1:6] == [0] * 5, numbers)


def several_reads():
    """A texture read several times along a pixel's longer side, and the alpha state of a stage of mode 6, against the rule
    worked out in double and in another way. One read a pixel (the setting for a comparison) must not pass."""
    what = "several reads a pixel"
    forms = ["eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "no plan", "no queue",
             "one thread", ("the levels' planes both ways", {"HALO2_PORT_RASTER_SETUP": "check"}),
             ("a read after another", {"HALO2_PORT_PIXEL_SPREAD_TOGETHER": "0"}), ("one read", {"HALO2_PORT_PIXEL_SPREAD": "0"})]
    runs = host_test(what, "several_reads_test.c", [(210, form) for form in forms])
    if not runs:
        return
    *runs, single = runs
    check(what + " and a moved stage's alpha state: every pixel by the rule, in ten forms", *right(runs, "210 draws, "))
    check(what + ": the same bits in every form", len(set(r.line for r in runs)) == 1)
    # draws, pixels, passed over, of several reads, left out, wrong
    numbers = runs[0].numbers
    check(what + ": many of them, and many pixels the alpha state leaves out",
          len(numbers) >= 6 and numbers[3] > 500000 and numbers[4] > 40000, runs[0].line)
    check(what + ": one read each is told apart", single.code != 0 and single.line, single.line)


def water():
    """The water's texture mode and its texture of pairs of bytes against the rule worked out in double and in another
    way; each draw keeps the numbers it was queued with."""
    what = "the water"
    runs = host_test(what, "water_test.c", [(300, form) for form in (
        "eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "one thread", "no queue")])
    if not runs:
        return
    check(what + ": texture mode 6 and the pairs of bytes, every pixel by the rule, in seven forms", *right(runs, "300 draws, "))
    # draws, pixels, passed over, of signed pairs, fed by a stage of mode 6, its number, wrong
    numbers = runs[0].numbers
    check(what + ": signed pairs, and stages fed by one of the same mode, both many",
          len(numbers) == 7 and min(numbers[3:5]) > 300000, runs[0].line)


def shadow_maps():
    """The reads of the lights' depth maps through the shadow compare against the rule worked out in double and in another
    way; the wild places the rule says nothing of are the same in every way of drawing."""
    what = "the lights' depth maps"
    runs = host_test(what, "shadow_maps_test.c", [(400, form) for form in (
        "eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "no plan", "no queue",
        "one thread")])
    if not runs:
        return
    check(what + ": every compare, filter and edge, every pixel by the rule, in eight forms", *right(runs, "400 draws, "))
    lines = sorted(set(r.line for r in runs))
    check(what + ": the same bits and the same number of reads in every form, wild places too", len(lines) == 1, lines)
    # draws, pixels, passed over, partly lit, past an edge with a border, wrong
    numbers = runs[0].numbers
    check(what + ": many pixels partly lit, and many past an edge with a border",
          len(numbers) >= 6 and numbers[3] > 200000 and numbers[4] > 200000, runs[0].line)
