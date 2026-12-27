"""Test how Vulkan prepares pipelines before their first draw.
Start with run_shapes_test for shapes saved between runs. It compares drawing
immediately with waiting for Vulkan to build pipelines from the saved shapes.
run_levels_test checks preparation, reuse and memory use as levels change.
run_own_test checks the game's own passes with and without saved shapes.
The last two compare pictures with the software path."""

import concurrent.futures
import os
import shutil
from collections import namedtuple

import test_settings
from graphics_tools import OUT, SOFTWARE_VULKAN_DEVICE, build_test, run_built, run_test_program

LEVELS_SHAPES = 62               # the ways of a level's 24 materials
# the shapes kept from run to run: the test that draws with the most of them, and the fewest pipelines its draws need
SHAPES_TEST = "pixel_test.cpp"
SHAPES_AT_LEAST = 60
LEVELS_TEST = "levels_test.cpp"
LEVELS = 7
LEVELS_DRAWN = 28       # passes actually drawn out of LEVELS_SHAPES
LEVELS_OWN = 49         # distinct shapes those passes use across both small and full bitmaps
LEVELS_ROOM = 96        # pipelines kept, less than two levels have
LEVELS_PLACES = 24      # a list cut short: fewer than a level's shapes,
LEVELS_FEW = 8          # and than those its first frame draws with
LEVELS_AGAIN, LEVELS_KEPT = 10, 20     # materials drawn before their level comes again, and the room then
LEVELS_SETTLED = 3      # from this many levels on the memory stays
LEVELS_GROWN = 100      # MB: less than one level's pipelines take
LEVELS_RUNS = (("damage", ["damage", 4000], None), ("headless", ["levels", LEVELS], None),
               ("ahead", ["levels", LEVELS], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("short", ["levels", 4], {"HALO2_PORT_LEVEL_SHAPES": "0.02", "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("off", ["levels", LEVELS], {"HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
               ("young", ["levels", 2], {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % LEVELS_ROOM}),
               ("quiet", ["quiet"], {"HALO2_PORT_VULKAN_PIPELINES": "1,0"}),
               ("trails-headless", ["trails"], None), ("trails", ["trails"], {"HALO2_PORT_OWN_SHAPES": "0"}),
               ("few", ["few"], {"HALO2_PORT_VULKAN_PIPELINES": "20,0"}),
               # (less room than a level's shapes, some of which it drew before: just now, or longer ago than a use counts)
               ("kept", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,1" % LEVELS_KEPT,
                                                                 "HALO2_PORT_OWN_SHAPES": "0"}),
               ("stayed", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 40], {"HALO2_PORT_VULKAN_PIPELINES": "%d,1" % LEVELS_KEPT,
                                                                    "HALO2_PORT_OWN_SHAPES": "0"}),
               # open shapes alone, as where the processor draws
               ("open", ["levels", LEVELS], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "1",
                                             "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

# the game's own passes (own_test.cpp): the shapes no material names made before their draws, on a computer's first
# start and later
OWN_TEST = "own_test.cpp"
OWN_PASSES = 220        # all of them, and those drawn on more maps than one
OWN_USUAL = 39
# (a room as large as the list: own_test.cpp's presents fill it with other pipelines, but the game's unused passes stay)
OWN_RUNS = (("headless", [1], None), ("first", [0], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_USUAL}),
            ("every", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}),
            # (every pipeline kept: else those unused for 20 seconds go, which is no longer than this test on a busy PC)
            ("seed", [1, "few"], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
            ("check", [1], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_GRAPHICS_CHECK": "1"}),
            ("off", [1], {"HALO2_PORT_OWN_SHAPES": "0"}),
            # (a level's shapes not wanted: these have a setting of their own)
            ("alone", [1], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_LEVEL_SHAPES": "0"}))
OWN_FILED = 147         # the other list's shapes (fill_own_list), and a room for all the passes and some of these
OWN_ROOM = OWN_PASSES + 36


# The five columns of port_vulkan_shapes_counts in graphics_test_calls.h.
ShapeCounts = namedtuple("ShapeCounts", "listed made_ahead taken waited made_at_draw")
AgainCounts = namedtuple("AgainCounts", "level_passes unused_released used_released second_draw third_draw")


def numeric_rows(lines, prefix, skip=1):
    """Return one list of integers for each line that starts with prefix and a space.
    Ignore the first skip words, including the label and any level number."""
    return [[int(n) for n in line.split()[skip:]] for line in lines if line.startswith(prefix + " ")]


def remove_lists(paths):
    """Remove the saved shape lists, including any left by an interrupted run."""
    for path in paths:
        path.unlink(missing_ok=True)


def run_shapes_test(objs, log, report):
    """Run SHAPES_TEST on Vulkan without a saved list, then run two copies in parallel with the list it writes.
    The first run draws an extra shape first so that the same shapes have different numbers in later runs.
    One copy waits for every pipeline and must reuse all but the extra one, writing no shader at a draw. The other
    starts drawing at once and may make any pipeline it needs. All three runs must pass their checks and draw
    identical frames.
    Returns 0 also when Vulkan is unavailable."""
    exe = build_test(SHAPES_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SHAPES_TEST)
        return 1
    lists = dict((tag, OUT / ("shapes-%s.bin" % tag)) for tag in ("first", "waits", "draws"))
    remove_lists(lists.values())
    clean = test_settings.fresh()
    clean.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="4",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE),
                 # (the whole list made, none of it given back: more shapes than the software device keeps)
                 HALO2_PORT_VULKAN_PIPELINES="0",
                 # (nor the game's own passes, one of which has a shape of this test's)
                 HALO2_PORT_OWN_SHAPES="0")

    def kept(tag):
        env = dict(clean, **{"first": {"PIXEL_TEST_SHAPE_FIRST": "1"}, "waits": {"HALO2_PORT_SHAPES_WAIT": "1"},
                             "draws": {}}[tag])
        result = run_built(exe, log, env, "vulkan-shapes-" + tag, lists[tag])
        lines = result["output"].splitlines()
        rows, written = numeric_rows(lines, "shapes"), numeric_rows(lines, "shaders written", skip=2)
        counts = ShapeCounts(*rows[0]) if rows else ShapeCounts(0, 0, 0, 0, 0)
        checks = [state for checks in result["calls"].values() for state, _ in checks]
        fine = result["status"] == 0 and result["done"] and checks and all(state == "PASS" for state in checks)
        return {"counts": counts, "written": written[0][0] if written else -1, "fine": fine,
                "drawn": [line for line in lines if line.startswith("drawn ")],
                "vulkan": any(line.startswith("backend vulkan") for line in lines), "checks": len(checks)}

    runs = {"first": kept("first")}
    if not runs["first"]["vulkan"]:
        report.append("the shapes kept from run to run (%s): NOT RUN: no Vulkan here" % SHAPES_TEST)
        return 0
    if not lists["first"].exists():
        report.append("the shapes kept from run to run (%s): the first run left no list" % SHAPES_TEST)
        return 1
    for tag in ("waits", "draws"):
        shutil.copy(lists["first"], lists[tag])
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        runs.update(zip(("waits", "draws"), pool.map(kept, ("waits", "draws"))))
    first, waits, draws = (runs[tag]["counts"] for tag in ("first", "waits", "draws"))
    written = {tag: r["written"] for tag, r in runs.items()}
    shared = first.made_at_draw - 1  # Only the first run draws the extra shape.
    same = all(r["fine"] and r["drawn"] == runs["first"]["drawn"] for r in runs.values())
    good = (same and runs["first"]["drawn"] and first.made_at_draw >= SHAPES_AT_LEAST
            and first.listed == first.made_ahead == first.taken == first.waited == 0
            and waits == ShapeCounts(first.made_at_draw, first.made_at_draw, shared, 0, 0)
            and draws.listed == first.made_at_draw and draws.taken + draws.made_at_draw == shared
            and 0 < written["first"] <= first.made_at_draw and written["waits"] == 0
            and 0 <= written["draws"] <= draws.made_at_draw)
    report.append("the shapes kept from run to run (%s, vulkan): %s: the first run made %d at its draws; on its list, "
                  "waited for: %d made ahead, %d taken, %d made at a draw and %d shaders written there; drawing at "
                  "once: %d taken (%d waited for), %d made at a draw; every run's %d checks and %d drawn frames %s" % (
                      SHAPES_TEST, "passes" if good else "FAILS", first.made_at_draw, waits.made_ahead, waits.taken,
                      waits.made_at_draw, written["waits"], draws.taken, draws.waited, draws.made_at_draw,
                      runs["first"]["checks"], len(runs["first"]["drawn"]),
                      "the same" if same else "NOT the same or not all passing"))
    remove_lists(lists.values())
    return 0 if good else 1


def run_levels(exe, tag, words, settings):
    """one run of levels_test.cpp with these words, on the backend with these settings, or on the headless device (None):
    its status, its lines, and the numbers of some of them"""
    env = test_settings.fresh()
    env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
    env.setdefault("LP_NUM_THREADS", "2")
    if settings is not None:
        env.update(HALO2_PORT_VULKAN_OPEN_SHAPES="0")        # (as on a card)
        env.update(settings, HALO2_PORT_GRAPHICS="vulkan",
                   HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
    output, _, status = run_test_program([exe, *words], env)
    (OUT / ("levels-%s.out" % tag)).write_text(output)
    lines = output.splitlines()

    # Only "levels" prefixes its kept counts with a level number. The "kept" scenario prints two totals.
    kept_skip = 2 if words and words[0] == "levels" else 1
    return {"status": status, "lines": lines, "level": numeric_rows(lines, "level", 2),
            "kept": numeric_rows(lines, "kept", kept_skip),
            "memory": [row[0] for row in numeric_rows(lines, "memory", 2) if row],
            "hash": [line for line in lines if line.startswith("hash ")]}


def run_levels_with_lists(exe):
    """Run groups of levels_test.cpp tests that share saved shapes.
    Each group runs its tests in order so later tests can read the list an
    earlier test writes. The groups run in parallel with separate files.
    Return a dictionary of results keyed by test name."""
    def on_list(kept, **settings):
        return dict({"HALO2_PORT_SHAPES": str(kept), "HALO2_PORT_OWN_SHAPES": "0"},
                    **{"HALO2_PORT_" + name: value for name, value in settings.items()})
    room = "%d,0" % LEVELS_ROOM

    def second_start(kept):
        """the first level's shapes come from the list of a run with it alone, are given back while the others are there,
        and are wanted once more at the end"""
        got = {"listing": run_levels(exe, "listing", ["levels", 1], on_list(kept))}
        # (and read by a start that makes the open shapes alone: none of the list's is one of its draws')
        settled_list = kept.with_suffix(".settled")
        if kept.exists():
            shutil.copy(kept, settled_list)
        got["settled"] = run_levels(exe, "settled", ["levels", 1], on_list(settled_list, VULKAN_OPEN_SHAPES="1", SHAPES_WAIT="1"))
        settled_list.unlink(missing_ok=True)
        got["listed"] = run_levels(exe, "listed", ["levels", LEVELS], on_list(kept, VULKAN_PIPELINES=room))
        return got

    def half_a_list(kept):
        """a list with only one of the two forms its materials are drawn in"""
        return {"half": run_levels(exe, "half", ["levels", 1, "whole"], on_list(kept)),
                "halved": run_levels(exe, "halved", ["levels", 3], on_list(kept, VULKAN_PIPELINES=room))}

    def longer_than_the_room(kept):
        """Save three levels of shapes, then start a new run at the third level.
        Its shapes come after the part of the list that fits at startup."""
        return {"filling": run_levels(exe, "filling", ["levels", 3], on_list(kept)),
                "behind": run_levels(exe, "behind", ["levels", 1, "small", 2],
                                     on_list(kept, SHAPES_WAIT="1", VULKAN_PIPELINES=room))}

    def half_a_level(kept):
        """Save shapes for half the materials, then compare the first frame with and without that list.
        Making both the open and settled forms of each saved shape first would leave no room for the rest."""
        few = on_list(kept, LEVEL_SHAPES_MOST=str(LEVELS_PLACES))
        run_levels(exe, "knowing", ["part", LEVELS_PLACES // 2], few)
        got = {"known": run_levels(exe, "known", ["part"], few),
               "unknown": run_levels(exe, "unknown", ["part"], dict(few, HALO2_PORT_SHAPES="0"))}
        # "known" saves the whole level. Only LEVELS_FEW pipelines fit at startup.
        # When the level loads, its saved shapes may exceed that limit.
        got["filed"] = run_levels(exe, "filed", ["part"], on_list(kept, LEVEL_SHAPES_MOST=str(LEVELS_FEW),
                                                                  VULKAN_PIPELINES="%d,600" % LEVELS_FEW))
        return got

    def with_its_list(chain):
        kept = OUT / ("levels-%s.shapes" % chain.__name__)
        kept.unlink(missing_ok=True)
        got = chain(kept)
        kept.unlink(missing_ok=True)
        return got
    chains = (second_start, half_a_list, longer_than_the_room, half_a_level)
    with concurrent.futures.ThreadPoolExecutor(len(chains)) as pool:
        return {name: result for got in pool.map(with_its_list, chains) for name, result in got.items()}


def level_return_ready(row):
    """Check the first level's return, when its open pipelines and the draws' own pipelines must all be ready."""
    if len(row) < 11:
        return False
    _, passes, available, listed, made, ready, taken, made_at_draw, _, temporary, remaining = row[:11]
    found = passes == LEVELS_SHAPES and available == 0
    prepared = listed == made == ready == LEVELS_SHAPES + LEVELS_OWN
    used = taken == LEVELS_OWN and made_at_draw == 0
    return found and prepared and used and temporary == remaining == 0


# For the "levels" scenario, run_levels drops the level number from both rows printed by levels_part.
# "level"  0 levels loaded, 1 passes found, 2 already available, 3 shapes listed, 4 made ahead,
#          5 ready before the wait ends, 6 taken by draws, 7 made at a draw, 8 milliseconds waited,
#          9 shapes using an open pipeline at first, 10 still using one at the end, 11 after the first frames.
# "kept"   0 released after use, 1 released unused, 2 made again, 3 still held after use, 4 ready but unused.
def check_levels_made(got, check):
    """Check which pipelines are ready when a level loads, which its draws use and which the device releases."""
    ahead, short, off, young = (got[name] for name in ("ahead", "short", "off", "young"))
    check(len(ahead["level"]) == LEVELS + 1 and all(
        l[1] == l[3] == l[4] == l[5] == LEVELS_SHAPES and l[6] == LEVELS_DRAWN and l[7] == 0 and l[9] >= LEVELS_OWN and
        l[10] == 0 for l in ahead["level"][:-1]),
          "ahead: a level's shapes not all made before its first frame, or not all its draws found one: %s" % ahead["level"])
    # On the return to the first level, prepare both its open shapes and every shape its draws used before.
    check(ahead["level"] and level_return_ready(ahead["level"][-1]),
          "ahead: a level come again without what it drew before: %s" % ahead["level"][-1:])
    check(ahead["kept"] and all(k[3] + k[4] <= LEVELS_ROOM + LEVELS_OWN for k in ahead["kept"]) and
          sum(ahead["kept"][-1][:2]) >= (LEVELS - 2) * (LEVELS_SHAPES + LEVELS_OWN) and ahead["kept"][-1][2] > 0,
          "ahead: the pipelines past the room of %d not given back, or none made again: %s" % (LEVELS_ROOM, ahead["kept"][-1:]))
    # One open pipeline serves each pass with either bitmap. No draw needs a temporary replacement.
    check(len(got["open"]["level"]) == LEVELS + 1 and all(
        l[1] == l[3] == l[4] == LEVELS_SHAPES and l[6] == LEVELS_DRAWN and l[7] == l[9] == l[10] == 0
        for l in got["open"]["level"]),
          "open: more than one pipeline for a material, or one made at a draw: %s" % got["open"]["level"])
    settled = [line.split()[1:] for line in got["settled"]["lines"] if line.startswith("list ")]
    check(settled == [[str(LEVELS_OWN), "0"]], "settled: of a list of settled shapes (on it, made at the start) some were made "
          "though the open ones are alone: %s" % settled)
    check(short["level"] and any(l[5] < l[1] for l in short["level"]), "short: the time given was enough for every level")
    check(short["level"] and all(l[10] == 0 for l in short["level"]), "short: a draw's own pipeline never came")
    check(off["level"] and all(l[0] == l[4] == l[9] == 0 for l in off["level"]) and
          off["kept"] and off["kept"][-1][:2] == [0, 0],
          "off: something made ahead or given back")
    check(young["kept"] and young["kept"][-1][:2] == [0, 0], "young: a pipeline given back before its time: %s" % young["kept"][-1:])


def check_levels_listed(got, want, check):
    """what a list left by another run does for a level. WANT: the headless device's pictures"""
    check(len(got["listed"]["level"]) == LEVELS + 1 and all(l[7] == l[10] == 0 for l in got["listed"]["level"]),
          "listed: a shape of the list made at a draw: %s" % got["listed"]["level"])
    # (what the list knows of a level is made for it once more, so no draw needs an open one)
    check(len(got["listed"]["level"]) == LEVELS + 1 and got["listed"]["level"][-1][9] == 0,
          "listed: the level the list knows drawn with other shapes: %s" % got["listed"]["level"][-1:])
    # (and a form the list does not have finds the pass's open shape made)
    check(len(got["halved"]["level"]) == 4 and all(l[7] == l[10] == 0 for l in got["halved"]["level"]) and
          got["halved"]["level"][0][9] > 0,
          "halved: a form of a known pass that the list does not have made at a draw: %s" % got["halved"]["level"])
    # columns of "list": the shapes on the file's list, and those made at the start: the room's. The level drawn then has
    # all its shapes behind those: made when it comes, none at a draw and none stood in for
    behind = got["behind"]
    long_list = numeric_rows(behind["lines"], "list")
    check(long_list == [[3 * LEVELS_OWN, LEVELS_ROOM]], "behind: the list, or what the start made of it: %s" % long_list)
    check(len(behind["level"]) == 2 and all(l[7] == l[9] == l[10] == 0 for l in behind["level"]),
          "behind: shapes past the room on the list not made when their level came: %s" % behind["level"])
    check(len(want) > 2 and [line.split()[2:] for line in behind["hash"]] == [want[2].split()[2:]] * 2,
          "behind: not the headless device's pictures")
    # columns of "part": the shapes on the level's list, those it has no places for, pipelines made at the first frame's draws
    parts = [numeric_rows(got[name]["lines"], "part") for name in ("known", "unknown")]
    check(all(parts) and all(p[0][0] == LEVELS_PLACES for p in parts) and parts[0][0][2] <= parts[1][0][2],
          "known: more made at the draws of a level that the list half knows than with no list: %s, %s" % tuple(parts))
    # columns of "kept": the pipelines there once the room's rule had its say, made at the draws of what was drawn before
    for name in ("kept", "stayed"):
        again = got[name]["kept"]
        check(again and len(again[0]) >= 2 and again[0][0] <= LEVELS_KEPT and again[0][1] == 0,
              "%s: what the level drew before went for the room's sake, and shapes never drawn stayed: %s" % (name, again))
    filed = numeric_rows(got["filed"]["lines"], "part")
    check(filed and filed[0][0] > LEVELS_FEW and filed[0][2] == 0,
          "filed: what the list knows of a level made at its draws, past the most of its shapes: %s" % filed)


def check_levels_other(got, check):
    """the pipelines given back while nothing is drawn, a trail's shapes, and room for few"""
    # columns of "quiet": used pipelines there before the presents alone, after them, given back in them, the running
    # count of picture mismatches and stale states
    quiet = numeric_rows(got["quiet"]["lines"], "quiet")
    check(len(quiet) == 2 and all(q[0] > 20 and q[1] <= 1 and q[3] == 0 for q in quiet),
          "quiet: the pipelines did not go, or the state sent last names one that did: %s" % quiet)
    # (what leaves a trail is no material, and is found among the level's tags all the same)
    trails = [line for line in got["trails"]["lines"] if line.startswith("trails ")]
    check(trails and trails[0].startswith("trails 0 made at a draw, ") and " 0 drawn" not in trails[0],
          "trails: a trail's shape not made before its draw: %s" % trails)
    check(len(got["trails"]["hash"]) == 2 and got["trails"]["hash"] == got["trails-headless"]["hash"],
          "trails: not the headless device's pictures: %s, %s" % (got["trails"]["hash"], got["trails-headless"]["hash"]))
    # columns of "few": made ahead for the level, of them there after presents alone with room for 20, and those though a
    # likelier one went
    few = [line.split()[1:] for line in got["few"]["lines"] if line.startswith("few ")]
    check(few == [[str(LEVELS_SHAPES), "20", "0"]], "few: not the least likely shapes given back: %s" % few)


def levels_memory(got, check):
    """Return memory growth in MB since LEVELS_SETTLED. Use the peak with pipeline releases and the last
    new level with every pipeline kept."""
    ahead, off = got["ahead"]["memory"], got["off"]["memory"]
    # Both runs print one sample per level and one more on the return to the first.
    grown = grown_off = "unknown"
    if len(ahead) > LEVELS:
        grown = max(ahead[LEVELS_SETTLED:-1]) - ahead[LEVELS_SETTLED - 1]
        check(grown <= LEVELS_GROWN, "ahead: %d MB more after the last levels than after level %d" % (grown, LEVELS_SETTLED))
    else:
        check(False, "ahead: missing memory samples (%d of %d)" % (len(ahead), LEVELS + 1))
    if len(off) > LEVELS:
        grown_off = off[LEVELS - 1] - off[LEVELS_SETTLED - 1]
        check(grown_off > 2 * LEVELS_GROWN, "off: only %d MB more, so the memory says nothing" % grown_off)
    else:
        check(False, "off: missing memory samples (%d of %d)" % (len(off), LEVELS + 1))
    return grown, grown_off


def check_runs(got):
    """Record failed runs in order and return their failures and a check that adds to the same list."""
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)

    for name, result in got.items():
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        wrong.extend("%s: %s" % (name, line) for line in result["lines"] if line.startswith("FAIL "))
    return wrong, check


def run_levels_test(objs, log, report):
    """levels_test.cpp in each of LEVELS_RUNS and with lists of shapes, at the same time: levels one after another with
    materials of their own. Checks the pictures against the headless device's, the shapes made ahead, the release of
    unused pipelines, memory growth from the third level on, and the walk through damaged tables.
    Returns 0 when the checks pass. Without Vulkan it skips the pipeline and picture comparisons."""
    exe = build_test(LEVELS_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % LEVELS_TEST)
        return 1
    with concurrent.futures.ThreadPoolExecutor(len(LEVELS_RUNS) + 1) as pool:
        listed = pool.submit(run_levels_with_lists, exe)
        got = dict(zip([job[0] for job in LEVELS_RUNS], pool.map(lambda job: run_levels(exe, *job), LEVELS_RUNS)))
        got.update(listed.result())
    wrong, check = check_runs(got)
    want = got["headless"]["hash"]
    check(len(want) == LEVELS + 1 and len(set(line.split()[2] for line in want)) == LEVELS, "the levels' pictures differ")
    if not any(line.startswith("backend vulkan") for line in got["ahead"]["lines"]):
        report.append("levels one after another (%s): the walk through a level's materials %s; the rest NOT RUN: no Vulkan "
                      "here" % (LEVELS_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name in ("ahead", "short", "off", "young", "listed", "halved", "filling", "open", "settled"):
        have = got[name]["hash"]
        check(have and have[:-1] == want[:len(have) - 1], "%s: not the headless device's pictures" % name)
    check_levels_made(got, check)
    check_levels_listed(got, want, check)
    check_levels_other(got, check)
    grown, grown_off = levels_memory(got, check)
    report.append("levels one after another (%s): %d runs, %d wrong; %d levels, each with %d shapes made before its first "
                  "frame; %d of them drawn, for %d shapes of the draws, none made at a draw; %s MB more from level %d to the "
                  "last with %d pipelines kept, %s MB with every one kept" % (
                      LEVELS_TEST, len(got), len(wrong), LEVELS, LEVELS_SHAPES, LEVELS_DRAWN, LEVELS_OWN, grown,
                      LEVELS_SETTLED, LEVELS_ROOM, grown_off))
    report.extend("  FAIL levels: %s" % line for line in wrong[:20])
    return 1 if wrong else 0


def run_own(exe, job):
    """one run of own_test.cpp: its status, its lines, the counts of its "own" line and its pictures' sums. A fourth word in
    the job names the list of shapes the run begins with"""
    tag, arguments, settings = job[:3]
    env = test_settings.fresh()
    env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
    env.setdefault("LP_NUM_THREADS", "2")
    if settings is not None:
        shapes = OUT / ("own-%s.shapes" % tag)
        shapes.unlink(missing_ok=True)
        if len(job) > 3:
            shutil.copy(OUT / ("own-%s.shapes" % job[3]), shapes)
        # Allow up to 60 seconds for a level's shapes on a busy PC.
        env.update({"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SHAPES": str(shapes), "HALO2_PORT_SHAPES_WAIT": "1",
                    "HALO2_PORT_LEVEL_SHAPES": "60",
                    "HALO2_PORT_VULKAN_DEVICE": os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)}, **settings)
    output, _, status = run_test_program([exe, *arguments], env)
    (OUT / ("own-%s.out" % tag)).write_text(output)
    lines = output.splitlines()
    own = numeric_rows(lines, "own")
    return {"status": status, "lines": lines, "own": own[0] if own else [0] * 5,
            "pictures": [line.split()[2] for line in lines if line.startswith("pass ")]}


def fill_own_list(filler, full):
    """Run three levels of levels_test.cpp to write their shapes to full.
    The list contains more shapes than some runs can prepare at startup."""
    env = test_settings.fresh()
    env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_SHAPES=str(full),
               HALO2_PORT_OWN_SHAPES="0", HALO2_PORT_VULKAN_OPEN_SHAPES="0", LP_NUM_THREADS="2",
               HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
    run_test_program([filler, "levels", "3"], env)


def run_own_all(exe, filler):
    """OWN_RUNS side by side, then the runs that begin with the list "seed" left or with a list of other shapes:
    {name: result}"""
    full = OUT / "own-full.shapes"
    full.unlink(missing_ok=True)
    with concurrent.futures.ThreadPoolExecutor(len(OWN_RUNS) + 1) as pool:
        filled = pool.submit(fill_own_list, filler, full) if filler else None
        got = dict(zip([job[0] for job in OWN_RUNS], pool.map(lambda job: run_own(exe, job), OWN_RUNS)))
    if filled:
        filled.result()
    jobs = [("later", [1], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": str(3 * OWN_PASSES)}, "seed"),
            ("late", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}, "seed")]
    if full.exists():
        jobs += [("behind", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % OWN_ROOM, "HALO2_PORT_OWN_SHAPES": "2",
                                  "HALO2_PORT_VULKAN_OPEN_SHAPES": "0"}, "full"),
                 ("turn", [1, "turn"], {"HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_OWN_SHAPES": "2",
                                        "HALO2_PORT_VULKAN_OPEN_SHAPES": "0", "HALO2_PORT_SHAPES_WAIT": "0"}, "full")]
    with concurrent.futures.ThreadPoolExecutor(len(jobs)) as pool:
        got.update(zip([job[0] for job in jobs], pool.map(lambda job: run_own(exe, job), jobs)))
    remove_lists(OUT / ("own-%s.shapes" % tag) for tag in [*got, "full"])
    return got


def check_own_made(got, check):
    """which passes' shapes were made ahead and which at their draws. Columns of "own": passes, their shapes put on the
    list, made, taken by a draw, pipelines made at a draw"""
    check(got["first"]["own"] == [OWN_USUAL] * 4 + [0], "first: a usual pass's shape not made ahead: %s" % got["first"]["own"])
    check(got["every"]["own"] == [OWN_PASSES] * 4 + [0], "every: a pass's shape not made ahead: %s" % got["every"]["own"])
    check(got["check"]["own"][0] == OWN_PASSES and got["check"]["own"][4] == 0, "check: a pipeline made at a draw")
    check(got["off"]["own"] == [OWN_PASSES, 0, 0, 0, OWN_PASSES], "off: not every shape made at its draw: %s" % got["off"]["own"])
    check(got["alone"]["own"] == [OWN_PASSES] * 4 + [0], "alone: a pass's shape not made ahead as a level's are off: %s" %
          got["alone"]["own"])
    # (a file with more shapes than there is room for leaves the game's own their places, and their turn before its own)
    check("behind" in got and got["behind"]["own"] == [OWN_PASSES] * 4 + [0],
          "behind: a pass's shape not made ahead with a file that fills the room: %s" % got.get("behind", {}).get("own"))
    turn = numeric_rows(got["turn"]["lines"], "turn") if "turn" in got else []
    check(turn and len(turn[0]) >= 4 and turn[0][:3] == [OWN_PASSES, OWN_PASSES, OWN_FILED] and turn[0][3] < OWN_FILED // 2,
          "turn: the game's own passes made after the file's: %s" % turn)
    # (what the list has by its draw's own shape is not taken from the game's)
    check(got["later"]["own"][4] == 0 and got["later"]["own"][1] < OWN_PASSES, "later: a shape of the list made again: %s" %
          got["later"]["own"])


def check_own_again(got, check):
    """Checks how many pipelines the device releases and rebuilds when the game's passes are drawn again after a level loads.
    The "again" columns count passes used in levels, unused pipelines released before the first draws, used ones released
    afterward, and pipelines made at the second and third draws. The third draws must make none."""
    # ("late" has them from the list "seed" left, which fills its room: those go before the first draws)
    records = {}
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES), ("late", OWN_PASSES)):
        rows = numeric_rows(got[name]["lines"], "again")
        failure = "%s: the game's own given back before a draw, kept after it, or not made again for a level: " % name
        if not rows or len(rows[0]) != len(AgainCounts._fields):
            check(False, failure + "missing or incomplete again record: %s" % rows)
            continue
        again = AgainCounts(*rows[0])
        records[name] = again
        check((again.unused_released == 0) == (name != "late") and again.used_released >= passes
              and again.level_passes > 0 and 0 < again.second_draw <= passes - again.level_passes and again.third_draw == 0,
              failure + str(rows[0]))
    # ("still": what was there when a level came stays for the next seconds, but for the menus' passes)
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES)):
        again = records.get(name)
        still = [row[0] for row in numeric_rows(got[name]["lines"], "still") if row]
        check(len(still) == 1 and again and still[0] <= passes - again.level_passes,
              "%s: pipelines that were there when a level came went before its draws: %s" % (name, still))
    # (nothing given back: a level's arrival costs a draw nothing, also one whose own pipeline was just being made)
    for name in ("seed", "check", "later"):
        check(any(line.startswith("again ") and line.split()[4:] == ["0", "0"] for line in got[name]["lines"]),
              "%s: a pipeline made at a draw after a level came: %s" % (
                  name, [line for line in got[name]["lines"] if line.startswith("again ")]))


def run_own_test(objs, log, report):
    """Compare the game's own passes with the software path, with and without saved shapes.
    Check which pipelines are ready before the first draws and which are rebuilt when a level loads.
    With preparation disabled, every pass must make its pipeline at its first draw."""
    exe = build_test(OWN_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % OWN_TEST)
        return 1
    got = run_own_all(exe, build_test(LEVELS_TEST, objs, log))
    wrong, check = check_runs(got)
    want = got["headless"]["pictures"]
    check(len(want) == OWN_PASSES and len(set(want)) == OWN_PASSES, "headless: %d pictures, %d different, not %d" % (
        len(want), len(set(want)), OWN_PASSES))
    if not any(line.startswith("backend vulkan") for line in got["every"]["lines"]):
        report.append("the game's own passes (%s): the table %s; the rest NOT RUN: no Vulkan here" % (
            OWN_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name, result in got.items():
        check(result["pictures"] == want[:len(result["pictures"])], "%s: not the headless device's pictures" % name)
    check_own_made(got, check)
    check_own_again(got, check)
    report.append("the game's own passes (%s): %d runs, %d wrong; %d passes, each drawn as the software path draws it with a "
                  "pipeline made before its draw; %d of them made with the default on the processor" % (
                      OWN_TEST, len(got), len(wrong), OWN_PASSES, OWN_USUAL))
    report.extend("  FAIL own: %s" % line for line in wrong[:20])
    return 1 if wrong else 0
