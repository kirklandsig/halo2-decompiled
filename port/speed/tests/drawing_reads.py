"""Tests of how the drawing reads its textures.
Each builds a C program of host/ and runs it in several forms (tests/programs.py)."""
import re

from tests.common import check
from tests.programs import PC, host_test, right


def level_as_bytes():
    """Compare direct conversion of a texture level to image bytes with decoding its texels.
    One run also enables the decoder's own check of each level."""
    what = "a level as bytes"
    runs = host_test(what, "card_bytes_test.c", [
        (2500, 0, "as set"), (2500, 1, "as set"), (2500, 2, "as set"),
        (300, 3, ("each level both ways", {"HALO2_PORT_PIXEL_DECODE": "check"}))], host=PC)
    if not runs:
        return
    # The fields are levels, texels, kinds, refusals and errors.
    # The test covers 14 supported texel formats. Each level must reject a divisor
    # that is one too small, a volume texture and either depth or a byte pair.
    check(what + ": each over its divisor is the texel's value to the bit, nothing past the level is written, "
          "and four together are the texel and its neighbors", *right(runs, "", 5))
    check(what + ": every kind of texel, millions of texels, and what has no such bytes refused",
          all(r.numbers[2] == 14 and r.numbers[1] > 300000 and r.numbers[3] == 3 * r.numbers[0] for r in runs),
          [r.numbers for r in runs])


def level_bound():
    """Check that every sampled pixel uses texture level 0 when the bound predicts it for the whole band.
    Test ordinary textures and cube maps near the largest scale the bound accepts."""
    what = "the levels' bound"
    runs = host_test(what, "level_bound_test.c", [
        (40000, "as set"), (40000, "cubes", "as set"), (40000, "eight by halves"), (40000, "cubes", "eight by halves")])
    if not runs:
        return
    # The fields are cases, cases at the bound, close cases, pixels and errors.
    # A case is close if increasing the scale gives a nonzero level or the
    # eight-pixel calculation fails.
    for run, description, minimum_changed in ((runs[0], "level 0 at every pixel", 25000),
                                              (runs[1], "a cube map's stage", 2500)):
        ok, bad = right([run], "40000 cases, ")
        check(what + ": " + description + ", each case at the bound's edge",
              ok and run.numbers[1] > 30000 and run.numbers[2] > minimum_changed, bad or run.line)
    check(what + ": the same with the eight done by halves", *right(runs[2:], "40000 cases, "))


def wide_reads(halves=False):
    """Compare eight simultaneous texture reads with the general lane reads, and volume reads with individual pixels.
    Check cached levels against memory. HALVES splits the eight lanes into two groups of four."""
    how = " by halves" if halves else ""
    what = "the eight reads at once" + how
    runs = host_test(what, "wide_reads_test.c",
                     [(5000, part, "eight by halves" if halves else "as set") for part in range(4)],
                     name="wide-reads" + how.replace(" ", "-"), words=["-DTEST_HALVES"] if halves else [])
    if not runs:
        return
    lines = [r.line for r in runs]
    if all(r.code == 0 and r.line == "wide_reads: no eight lanes here" for r in runs):
        print(what + ": not run, no eight lanes here")
        return
    # Totals across four runs in output order
    # draws, spans, blocks, swizzled, rows, pairs, cube maps,
    # spans with cached texels at the first lane's integer level index,
    # changes detected in cached levels, stale levels, volume spans, pixels past a border, wrong
    complete = len(runs) == 4 and all(len(r.numbers) == 13 and r.numbers[0] == 5000 for r in runs)
    sums = [sum(x) for x in zip(*(r.numbers for r in runs))] if complete else []
    check(what + ": the same bits and counts as the reads that take any lanes",
          complete and all(r.code == 0 for r in runs) and sums[-1] == 0, lines)
    check(what + ": blocks, swizzled texels, rows, pairs and cube maps each taken often", complete and min(sums[2:7]) > 3000, sums)
    check(what + ": volumes in every address mode, many of their pixels past a border",
          complete and sums[10] > 100000 and sums[11] > 500000, sums)
    check("the kept levels" + how + ": read often, worked out again when their bytes changed, never stale",
          complete and sums[7] > 50000 and sums[8] > 200 and sums[9] == 0, sums)


def wide_reads_by_halves():
    wide_reads(True)


def row_reads():
    """Compare three shortcuts with per-pixel reads for texture rows, solid textures and distant coordinates."""
    what = "the simple reads"
    forms = [(10000, 0, "as set"), (10000, 2, ("other draws", {})), (10000, 0, "four"), (10000, 0, "eight by halves"),
             (10000, 0, "by halves, each band both ways"), (10000, 0, "each band both ways"), (10000, 0, "one thread"),
             (10000, 0, "no queue"), (10000, 0, "no level kept"),
             (10000, 0, ("both turned off", {"HALO2_PORT_PIXEL_EVEN": "0", "HALO2_PORT_PIXEL_ALIKE": "0"}))]
    runs = host_test(what, "row_reads_test.c", forms)
    if not runs:
        return
    ok, bad = right(runs, "10000 draws, ", 9)
    check(what + ": by rows, of one color and far away, every pixel as its own reads give it, in ten forms", ok, bad)
    if not ok:
        return
    with open("/proc/cpuinfo") as f:
        eight = "sse4_1" in f.read().split()
    # draws, by rows, scaled on the grid, with coordinates from the rasterizer, with a moved read, of one color,
    # distant or nonfinite coordinates, pixels, wrong
    numbers = [r.numbers for r in runs]
    wide = (numbers[0], numbers[1], numbers[3]) if eight else ()
    check(what + ": each way taken often, and none where it is turned off",
          all(n[1] > 150 and n[2] > 100 and n[3] > 150 and n[4] > 70 for n in wide) and
          all(n[5] > 150 for n in numbers[:4]) and all(n[6] > 100 for n in numbers[:2]) and
          numbers[9][1:6] == [0] * 5, numbers)


def several_reads():
    """Check anisotropic filtering and mode 6 alpha handling against an independent double-precision calculation.
    The comparison run with one texture read per pixel must fail."""
    what = "several reads a pixel"
    forms = ["eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "no plan", "no queue",
             "one thread", ("the levels' planes both ways", {"HALO2_PORT_RASTER_SETUP": "check"}),
             ("a read after another", {"HALO2_PORT_PIXEL_SPREAD_TOGETHER": "0"}), ("one read", {"HALO2_PORT_PIXEL_SPREAD": "0"})]
    runs = host_test(what, "several_reads_test.c", [(210, form) for form in forms])
    if not runs:
        return
    *runs, single = runs
    check(what + " and a moved stage's alpha state: every pixel by the rule, in ten forms", *right(runs, "210 draws, "))
    check(what + ": the same bits in every form", len(set(r.line for r in runs)) == 1 and
          re.search(r", sum [0-9a-f]{16}$", runs[0].line), runs[0].line)
    # The line gives draws, pixels, passed over, of several reads, left out, errors and a hexadecimal checksum.
    numbers = runs[0].numbers
    check(what + ": many of them, and many pixels the alpha state leaves out",
          len(numbers) >= 6 and numbers[3] > 500000 and numbers[4] > 40000, runs[0].line)
    check(what + ": one read each is told apart", single.code == 1 and
          re.search(r" [1-9]\d* wrong, sum [0-9a-f]{16}$", single.line), (single.code, single.line))


def water():
    """Check the water's draws against a double-precision calculation in eight forms.
    A stage of texture mode 6 moves the place it reads by the two parts of another stage's texel. Textures of byte pairs
    are checked as that texel and as a color. Each queued draw must retain its original stage settings."""
    what = "the water"
    runs = host_test(what, "water_test.c", [(300, form) for form in (
        "eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "one thread", "no queue",
        ("no machine code", {"HALO2_PORT_PIXEL_CODE": "0"}))])
    if not runs:
        return
    check(what + ": texture mode 6 and the pairs of bytes, every pixel by the rule, in eight forms",
          *right(runs, "300 draws, "))
    # The parser also counts the 6 in "mode 6" as a separate number.
    # In order the fields are draws, pixels, skipped pixels, pixels of signed pairs, pixels that give one's own parts,
    # pixels fed by a mode 6 stage, the literal 6, pixels left out and wrong pixels.
    numbers = runs[0].numbers
    check(what + ": signed pairs, their own parts as a color, stages fed by one of the same mode, and pixels left out by "
          "an alpha of 0, all many", len(numbers) == 9 and numbers[3] > 300000 and min(numbers[4:6]) > 150000 and
          numbers[7] > 50000, runs[0].line)


def shadow_maps():
    """Check shadow comparisons against a double-precision calculation.
    Compare checksums across drawing modes for all pixels, including coordinates outside the reference calculation."""
    what = "the lights' depth maps"
    runs = host_test(what, "shadow_maps_test.c", [(400, form) for form in (
        "eight or four columns at a time", "four", "eight by halves", "one", "each band both ways", "no plan", "no queue",
        "one thread")])
    if not runs:
        return
    check(what + ": every compare, filter and edge, every pixel by the rule, in eight forms", *right(runs, "400 draws, ", 8))
    lines = sorted(set(r.line for r in runs))
    check(what + ": the same bits and the same number of reads in every form, wild places too",
          len(lines) == 1 and re.search(r" \d+ reads, checksum \d+$", lines[0]), lines)
    # draws, pixels, passed over, partly lit, past an edge with a border, wrong, reads, checksum
    numbers = runs[0].numbers
    check(what + ": many pixels partly lit, and many past an edge with a border",
          len(numbers) >= 6 and numbers[3] > 200000 and numbers[4] > 200000, runs[0].line)
