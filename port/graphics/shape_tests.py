"""Test how Vulkan prepares pipelines before their first draw.
A shape is the set of states that determines a draw's shaders and pipeline.
A settled shape has the way its texture levels are read written into its shader.
An open shape takes that from the draw, so it also serves while a small bitmap
stands in for the full one. docs/shapes.md and docs/shaders.md say more.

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

LEVELS_SHAPES = 62               # the passes a level's 24 materials can be drawn with (damage_part in levels_test.cpp counts them)
# the shapes kept from run to run: the test that draws with the most of them, and the fewest pipelines its draws need
SHAPES_TEST = "pixel_test.cpp"
SHAPES_AT_LEAST = 60
LEVELS_TEST = "levels_test.cpp"
LEVELS = 7
LEVELS_DRAWN = 28       # passes actually drawn out of LEVELS_SHAPES
LEVELS_OWN = 49         # distinct shapes those passes use across both small and full bitmaps
LEVELS_ROOM = 96        # target pipeline count, less than two levels have
LEVELS_PLACES = 24      # a list cut short: fewer than a level's shapes,
LEVELS_FEW = 8          # and than those its first frame draws with
LEVELS_AGAIN, LEVELS_KEPT = 10, 20     # materials drawn before their level comes again, and the room then
LEVELS_SETTLED = 3      # measure memory growth from this level on
LEVELS_GROWN = 100      # MB of growth allowed with pipeline releases
# Floating-point depth has the backend measure layers at a level's start, with pipelines of its own. They would take
# places in a small room, so the runs that count such a room leave the measurement out.
LEVELS_SMALL_ROOM = {"HALO2_PORT_VULKAN_DEPTH_FLOAT": "1", "HALO2_PORT_LAYERS_NEARER": "0"}
# The runs of levels_test.cpp: a name, the program's arguments and the settings. None selects the headless device.
# HALO2_PORT_VULKAN_PIPELINES gives the target pipeline count and, after a comma, the idle time in seconds
# for releasing excess pipelines. Eligible pipelines can go after 600 seconds even with a longer setting.
# They also need 30 idle presents. A target of 0 disables periodic releases.
# The check_levels functions below say what the runs must show.
LEVELS_RUNS = (("damage", ["damage", 4000], None), ("headless", ["levels", LEVELS], None),
               ("ahead", ["levels", LEVELS], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("short", ["levels", 4], {"HALO2_PORT_LEVEL_SHAPES": "0.02", "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("off", ["levels", LEVELS], {"HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
               ("young", ["levels", 2], {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % LEVELS_ROOM}),
               ("quiet", ["quiet"], {"HALO2_PORT_VULKAN_PIPELINES": "1,0"}),
               ("layers", ["layers"], {"HALO2_PORT_VULKAN_DEPTH_FLOAT": "1", "HALO2_PORT_VULKAN_OPEN_SHAPES": "1"}),
               ("layers-light", ["layers"], {"HALO2_PORT_VULKAN_LIGHT": "1", "HALO2_PORT_VULKAN_OPEN_SHAPES": "1"}),
               ("trails-headless", ["trails"], None), ("trails", ["trails"], {"HALO2_PORT_OWN_SHAPES": "0"}),
               ("few", ["few"], dict(LEVELS_SMALL_ROOM, HALO2_PORT_VULKAN_PIPELINES="20,0")),
               # The level comes again with less room than its shapes need. It drew some of them before another level
               # stayed for 1 or 40 frames of 40 ms: just now, or longer ago than the 1 second in the setting.
               ("kept", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 1],
                dict(LEVELS_SMALL_ROOM, HALO2_PORT_VULKAN_PIPELINES="%d,1" % LEVELS_KEPT, HALO2_PORT_OWN_SHAPES="0")),
               ("stayed", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 40],
                dict(LEVELS_SMALL_ROOM, HALO2_PORT_VULKAN_PIPELINES="%d,1" % LEVELS_KEPT, HALO2_PORT_OWN_SHAPES="0")),
               # open shapes alone, as where the processor draws
               ("open", ["levels", LEVELS], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "1",
                                             "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

# the game's own passes (own_test.cpp): the shapes no material names made before their draws, on a computer's first
# start and later
OWN_TEST = "own_test.cpp"
OWN_PASSES = 220        # all of them, and the usual ones (rank 0 in graphics_own.c)
OWN_USUAL = 43
# (a room as large as the list: own_test.cpp's presents fill it with other pipelines, but the game's unused passes stay)
OWN_RUNS = (("headless", [1], None), ("first", [0], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_USUAL}),
            ("every", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}),
            # (every pipeline kept: over capacity, used pipelines can go after 20 idle seconds and 30 presents,
            # which this test can reach on a busy PC)
            ("seed", [1, "few"], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
            ("check", [1], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_GRAPHICS_CHECK": "1"}),
            ("off", [1], {"HALO2_PORT_OWN_SHAPES": "0"}),
            # skip the comparison with software for the lighter path. own_test.cpp still compares redraws.
            ("light", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2",
                            "HALO2_PORT_VULKAN_LIGHT": "1"}),
            # (a level's shapes not wanted: these have a setting of their own)
            ("alone", [1], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_LEVEL_SHAPES": "0"}))
OWN_FILED = 147         # the other list's shapes (fill_own_list), and a room for all the passes and some of these
OWN_ROOM = OWN_PASSES + 36


# The five columns of port_vulkan_shapes_counts in graphics_test_calls.h.
ShapeCounts = namedtuple("ShapeCounts", "listed made_ahead taken waited made_at_draw")
AgainCounts = namedtuple("AgainCounts", "level_passes unused_released used_released second_draw third_draw")

# The last three columns count shapes using an open pipeline in place of their own.
# They count all such shapes, those still waiting at the end and those waiting after the first frames.
LevelCounts = namedtuple("LevelCounts", "loaded passes available listed made_ahead ready taken made_at_draw "
                         "wait_ms temporary remaining before_wait", defaults=(None, None))
PipelineCounts = namedtuple("PipelineCounts", "used_released unused_released rebuilt used unused")


def record_fields(lines, prefix, skip=1):
    """Return the fields after skip leading words, preserving their spelling for exact checks and reports."""
    return [line.split()[skip:] for line in lines if line.startswith(prefix + " ")]


def numeric_rows(lines, prefix, skip=1):
    """Return one list of integers for each line that starts with prefix and a space.
    Ignore the first skip words, including the label and any level number."""
    return [[int(n) for n in row] for row in record_fields(lines, prefix, skip)]


def remove_lists(paths):
    """Remove the saved shape lists, including any left by an interrupted run."""
    for path in paths:
        path.unlink(missing_ok=True)


def shape_vulkan_settings():
    """Select Vulkan and the caller's device or the default software driver."""
    return dict(HALO2_PORT_GRAPHICS="vulkan",
                HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))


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
    clean.update(shape_vulkan_settings(), HALO2_PORT_RASTER_THREADS="4",
                 # (disable periodic pipeline releases so all the shapes can stay)
                 HALO2_PORT_VULKAN_PIPELINES="0",
                 # (skip the game's own passes, one of which has a shape of this test's)
                 HALO2_PORT_OWN_SHAPES="0")

    def run_shape_case(tag):
        """Run one drawing case and collect its checks, pipeline counts, shader count and frame hashes."""
        env = dict(clean, **{"first": {"PIXEL_TEST_SHAPE_FIRST": "1"}, "waits": {"HALO2_PORT_SHAPES_WAIT": "1"},
                             "draws": {}}[tag])
        result = run_built(exe, log, env, "vulkan-shapes-" + tag, lists[tag])
        lines = result["output"].splitlines()
        rows, written = numeric_rows(lines, "shapes"), numeric_rows(lines, "shaders written", skip=2)
        counts = ShapeCounts(*rows[0]) if rows else ShapeCounts(0, 0, 0, 0, 0)
        checks = [state for checks in result["checks"].values() for state, _ in checks]
        fine = result["status"] == 0 and result["done"] and checks and all(state == "PASS" for state in checks)
        return {"counts": counts, "written": written[0][0] if written else -1, "fine": fine,
                "drawn": [line for line in lines if line.startswith("drawn ")],
                "vulkan": any(line.startswith("backend vulkan") for line in lines), "checks": len(checks)}

    runs = {"first": run_shape_case("first")}
    if not runs["first"]["fine"]:
        report.append("%s: first run failed or incomplete" % SHAPES_TEST)
        return 1
    if not runs["first"]["vulkan"]:
        report.append("the shapes kept from run to run (%s): NOT RUN: no Vulkan here" % SHAPES_TEST)
        return 0
    if not lists["first"].exists():
        report.append("the shapes kept from run to run (%s): the first run left no list" % SHAPES_TEST)
        return 1
    for tag in ("waits", "draws"):
        shutil.copy(lists["first"], lists[tag])
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        runs.update(zip(("waits", "draws"), pool.map(run_shape_case, ("waits", "draws"))))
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


def settings_for_shapes():
    """Return the environment for a level or pass test.
    It has two raster threads, and no shape file unless the case selects one."""
    env = test_settings.fresh()
    env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
    env.setdefault("LP_NUM_THREADS", "2")
    return env


def run_levels(exe, tag, words, settings):
    """Run levels_test.cpp and collect its status, output lines, counts and hashes. None selects the headless device."""
    env = settings_for_shapes()
    if settings is not None:
        env["HALO2_PORT_VULKAN_OPEN_SHAPES"] = "0"  # as on a card
        env.update(settings, **shape_vulkan_settings())
    output, _, status = run_test_program([exe, *words], env)
    (OUT / ("levels-%s.out" % tag)).write_text(output)
    lines = output.splitlines()

    # Only "levels" prefixes its kept counts with a level number. The "kept" scenario prints two totals.
    kept_skip = 2 if words and words[0] == "levels" else 1
    return {"status": status, "lines": lines, "level": numeric_rows(lines, "level", 2),
            "kept": numeric_rows(lines, "kept", kept_skip),
            "memory": [row[0] for row in numeric_rows(lines, "memory", 2) if row],
            "hash": [line for line in lines if line.startswith("hash ")]}


def run_levels_with_lists(exe, preparation=None):
    """Run groups of levels_test.cpp tests that share saved shapes.
    Each group runs its tests in order so later tests can read the list an
    earlier test writes. The groups run in parallel with separate files.
    Return results by test name. Keep list preparation separate from the reported run count."""
    if preparation is None:
        preparation = {}
    def on_list(kept, **settings):
        return dict({"HALO2_PORT_SHAPES": str(kept), "HALO2_PORT_OWN_SHAPES": "0"},
                    **{"HALO2_PORT_" + name: value for name, value in settings.items()})
    room = "%d,0" % LEVELS_ROOM

    def second_start(kept):
        """Save the first level's shapes and run two tests with that list.
        "settled" requests only open pipelines. "listed" visits the other levels
        so the device releases the first level's pipelines, then returns to it."""
        got = {"listing": run_levels(exe, "listing", ["levels", 1], on_list(kept))}
        # This run makes open pipelines alone, so it must make none of the list's settled shapes at its start.
        settled_list = kept.with_suffix(".settled")
        if kept.exists():
            shutil.copy(kept, settled_list)
        got["settled"] = run_levels(exe, "settled", ["levels", 1], on_list(settled_list, VULKAN_OPEN_SHAPES="1", SHAPES_WAIT="1"))
        settled_list.unlink(missing_ok=True)
        got["listed"] = run_levels(exe, "listed", ["levels", LEVELS], on_list(kept, VULKAN_PIPELINES=room))
        return got

    def half_a_list(kept):
        """Save shapes from draws with full bitmaps alone.
        Run again with small bitmaps first and full bitmaps later."""
        return {"half": run_levels(exe, "half", ["levels", 1, "whole"], on_list(kept)),
                "halved": run_levels(exe, "halved", ["levels", 3], on_list(kept, VULKAN_PIPELINES=room))}

    def longer_than_the_room(kept):
        """Save three levels of shapes, then start a new run at the third level.
        Its shapes come after the part of the list that fits at startup."""
        filling = run_levels(exe, "filling", ["levels", 3], on_list(kept))
        limited = run_levels(exe, "past_startup_limit", ["levels", 1, "small", 2],
                             on_list(kept, SHAPES_WAIT="1", VULKAN_PIPELINES=room))
        return {"filling": filling, "past_startup_limit": limited}

    def half_a_level(kept):
        """Save shapes for half the materials. Compare how many pipelines the first frame's draws
        build with and without that list. Making both the open and settled forms of each saved
        shape first would leave no room for the rest."""
        few = on_list(kept, LEVEL_SHAPES_MOST=str(LEVELS_PLACES))
        preparation["knowing"] = run_levels(exe, "knowing", ["part", LEVELS_PLACES // 2], few)
        got = {"known": run_levels(exe, "known", ["part"], few),
               "unknown": run_levels(exe, "unknown", ["part"], dict(few, HALO2_PORT_SHAPES="0"))}
        # "known" saves the first program of each material with full bitmaps.
        # Only LEVELS_FEW pipelines fit at startup.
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


def level_counts(row):
    """Name the counts after the level number in a levels_part record."""
    return LevelCounts(*row[:len(LevelCounts._fields)])


def levels_in(run):
    """Give each level's counts names while keeping the original rows for failure reports."""
    return [level_counts(row) for row in run["level"]]


def level_return_ready(row):
    """Check the first level's return, when its open pipelines and the draws' own pipelines must all be ready."""
    if len(row) < 11:
        return False
    level = level_counts(row)
    found = level.passes == LEVELS_SHAPES and level.available == 0
    prepared = level.listed == level.made_ahead == level.ready == LEVELS_SHAPES + LEVELS_OWN
    used = level.taken == LEVELS_OWN and level.made_at_draw == 0
    return found and prepared and used and level.temporary == level.remaining == 0


def no_releases(run):
    """Require a final record with zero releases of both used and unused pipelines."""
    kept = run["kept"]
    return bool(kept) and kept[-1][:2] == [0, 0]


def check_levels_made(got, check):
    """Check which pipelines are ready when a level loads, which its draws use and which the device releases."""
    ahead, short, off, young = (got[name] for name in ("ahead", "short", "off", "young"))
    first_visits = [level_counts(row) for row in ahead["level"][:-1]]
    check(len(ahead["level"]) == LEVELS + 1 and all(
        level.passes == level.listed == level.made_ahead == level.ready == LEVELS_SHAPES and
        level.taken == LEVELS_DRAWN and level.made_at_draw == 0 and level.temporary >= LEVELS_OWN and
        level.remaining == 0 for level in first_visits),
          "ahead: a level's shapes not all made before its first frame, or not all its draws found one: %s" % ahead["level"])
    check(ahead["level"] and level_return_ready(ahead["level"][-1]),
          "ahead: a level come again without what it drew before: %s" % ahead["level"][-1:])
    kept = [PipelineCounts(*row[:len(PipelineCounts._fields)]) for row in ahead["kept"]]
    check(kept and all(p.used + p.unused <= LEVELS_ROOM + LEVELS_OWN for p in kept) and
          kept[-1].used_released + kept[-1].unused_released >= (LEVELS - 2) * (LEVELS_SHAPES + LEVELS_OWN) and
          kept[-1].rebuilt > 0,
          "ahead: the pipelines past the room of %d not given back, or none made again: %s" % (LEVELS_ROOM, ahead["kept"][-1:]))
    # One open pipeline serves each pass with either bitmap. No draw needs a temporary replacement.
    opened = levels_in(got["open"])
    check(len(opened) == LEVELS + 1 and all(
        level.passes == level.listed == level.made_ahead == LEVELS_SHAPES and level.taken == LEVELS_DRAWN and
        level.made_at_draw == level.temporary == level.remaining == 0 for level in opened),
          "open: more than one pipeline for a material, or one made at a draw: %s" % got["open"]["level"])
    settled = record_fields(got["settled"]["lines"], "list")
    check(settled == [[str(LEVELS_OWN), "0"]], "settled: of a list of settled shapes (on it, made at the start) some were made "
          "though the open ones are alone: %s" % settled)
    limited = levels_in(short)
    check(limited and any(level.ready < level.passes for level in limited), "short: the time given was enough for every level")
    check(limited and all(level.remaining == 0 for level in limited), "short: a draw's own pipeline never came")
    disabled = levels_in(off)
    check(disabled and all(level.loaded == level.made_ahead == level.temporary == 0 for level in disabled) and
          no_releases(off),
          "off: something made ahead or given back")
    check(no_releases(young), "young: a pipeline given back before its time: %s" % young["kept"][-1:])


def check_levels_listed(got, want, check):
    """Check what a list left by another run does for a level. WANT holds the headless device's pictures."""
    listed = levels_in(got["listed"])
    check(len(listed) == LEVELS + 1 and all(level.made_at_draw == level.remaining == 0 for level in listed),
          "listed: a shape of the list made at a draw: %s" % got["listed"]["level"])
    # The returning level has all its own pipelines, so no draw needs an open one.
    check(len(listed) == LEVELS + 1 and listed[-1].temporary == 0,
          "listed: the level the list knows drawn with other shapes: %s" % got["listed"]["level"][-1:])
    # A form missing from the list can use the pass's open pipeline.
    halved = levels_in(got["halved"])
    check(len(halved) == 4 and all(level.made_at_draw == level.remaining == 0 for level in halved) and
          halved[0].temporary > 0,
          "halved: a form of a known pass that the list does not have made at a draw: %s" % got["halved"]["level"])
    # columns of "list": the shapes on the file's list, and those made at the start: the room's.
    # This level's shapes all come later in the list. The backend must build them when the level loads
    # so draws need neither new pipelines nor substitutes.
    limited = got["past_startup_limit"]
    long_list = numeric_rows(limited["lines"], "list")
    check(long_list == [[3 * LEVELS_OWN, LEVELS_ROOM]],
          "past_startup_limit: unexpected counts of saved shapes and pipelines built at startup: %s" % long_list)
    visits = levels_in(limited)
    check(len(visits) == 2 and all(level.made_at_draw == level.temporary == level.remaining == 0 for level in visits),
          "past_startup_limit: missing pipelines when the level loaded: %s" % limited["level"])
    check(len(want) > 2 and [line.split()[2:] for line in limited["hash"]] == [want[2].split()[2:]] * 2,
          "past_startup_limit: not the headless device's pictures")
    # columns of "part": the shapes on the level's list, those it has no places for,
    # attempts to build pipelines at the first frame's draws
    parts = [numeric_rows(got[name]["lines"], "part") for name in ("known", "unknown")]
    check(all(parts) and all(p[0][0] == LEVELS_PLACES for p in parts) and parts[0][0][2] <= parts[1][0][2],
          "known: more made at the draws of a level that the list half knows than with no list: %s, %s" % tuple(parts))
    # columns of "kept": the pipelines left after the wait, attempts to build pipelines when drawing the same
    # materials again
    for name in ("kept", "stayed"):
        again = got[name]["kept"]
        check(again and len(again[0]) >= 2 and again[0][0] <= LEVELS_KEPT and again[0][1] == 0,
              "%s: what the level drew before went for the room's sake, and shapes never drawn stayed: %s" % (name, again))
    filed = numeric_rows(got["filed"]["lines"], "part")
    check(filed and filed[0][0] > LEVELS_FEW and filed[0][2] == 0,
          "filed: what the list knows of a level made at its draws, past the most of its shapes: %s" % filed)


def check_levels_other(got, check):
    """Check that idle frames release pipelines and that trails have pipelines ready before drawing.
    With room for only a few pipelines, check that the least likely ones go first."""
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
    # Count pipelines prepared, those kept after presents alone and those kept at a likelier candidate's expense.
    few = record_fields(got["few"]["lines"], "few")
    check(few == [[str(LEVELS_SHAPES), "20", "0"]], "few: not the least likely shapes given back: %s" % few)
    # (without Vulkan this part ends before its check)
    for name in ("layers", "layers-light"):
        check(any(line.startswith("PASS layers ") for line in got[name]["lines"]), "%s: nothing was checked" % name)


def levels_memory(got, check):
    """Return both growth figures in MB since LEVELS_SETTLED, or "unknown" for a short series.
    Use the peak over later new levels with pipeline releases and the last new level with every pipeline kept."""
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
        preparation = {}
        listed = pool.submit(run_levels_with_lists, exe, preparation)
        got = dict(zip([job[0] for job in LEVELS_RUNS], pool.map(lambda job: run_levels(exe, *job), LEVELS_RUNS)))
        got.update(listed.result())
    wrong, check = check_runs({**preparation, **got})
    want = got["headless"]["hash"]
    # Expect LEVELS distinct first-picture hashes in LEVELS + 1 samples, including the return visit.
    check(len(want) == LEVELS + 1 and len(set(line.split()[2] for line in want)) == LEVELS, "the levels' pictures differ")
    if not any(line.startswith("backend vulkan") for line in got["ahead"]["lines"]):
        report.append("levels one after another (%s): the walk through a level's materials %s; the rest NOT RUN: no Vulkan "
                      "here" % (LEVELS_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    visits = {name: args[1] for name, args, _ in LEVELS_RUNS if args[0] == "levels" and name != "headless"}
    visits.update(listing=1, listed=LEVELS, halved=3, filling=3, settled=1)
    for name, count in visits.items():
        # The final visit draws the first pair again, under the next visit number.
        have = got[name]["hash"]
        check(len(have) == count + 1 and have[:-1] == want[:count] and
              have[-1].split() == ["hash", str(count), *want[0].split()[2:]],
              "%s: not the headless device's pictures" % name)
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
    env = settings_for_shapes()
    if settings is not None:
        shapes = OUT / ("own-%s.shapes" % tag)
        shapes.unlink(missing_ok=True)
        if len(job) > 3:
            shutil.copy(OUT / ("own-%s.shapes" % job[3]), shapes)
        # Allow up to 60 seconds for a level's shapes on a busy PC.
        env.update(shape_vulkan_settings(), HALO2_PORT_SHAPES=str(shapes), HALO2_PORT_SHAPES_WAIT="1",
                   HALO2_PORT_LEVEL_SHAPES="60")
        env.update(settings)
    output, _, status = run_test_program([exe, *arguments], env)
    (OUT / ("own-%s.out" % tag)).write_text(output)
    lines = output.splitlines()
    own = numeric_rows(lines, "own")
    return {"status": status, "lines": lines, "own": own[0] if own else [0] * 5,
            "pictures": [line.split()[2] for line in lines if line.startswith("pass ")]}


def fill_own_list(filler, full):
    """Run three levels of levels_test.cpp to write their shapes to full.
    In the "reserved_passes" run, the saved shapes and the game's own passes together
    need more pipelines than the device keeps."""
    env = settings_for_shapes()
    env.update(shape_vulkan_settings(), HALO2_PORT_SHAPES=str(full), HALO2_PORT_OWN_SHAPES="0",
               HALO2_PORT_VULKAN_OPEN_SHAPES="0", LP_NUM_THREADS="2")
    output, _, status = run_test_program([filler, "levels", "3"], env)
    return {"status": status, "lines": output.splitlines()}


def run_own_all(exe, filler):
    """Run OWN_RUNS side by side, then the runs that start with the seed list or a list of other shapes.
    Return separate dictionaries of runs and preparation results by name."""
    full = OUT / "own-full.shapes"
    full.unlink(missing_ok=True)
    with concurrent.futures.ThreadPoolExecutor(len(OWN_RUNS) + 1) as pool:
        filled = pool.submit(fill_own_list, filler, full) if filler else None
        got = dict(zip([job[0] for job in OWN_RUNS], pool.map(lambda job: run_own(exe, job), OWN_RUNS)))
    preparation = {"full": filled.result()} if filled else {}
    jobs = [("later", [1], {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": str(3 * OWN_PASSES)}, "seed"),
            ("late", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}, "seed")]
    if full.exists():
        jobs += [("reserved_passes", [1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % OWN_ROOM,
                                           "HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_OPEN_SHAPES": "0"}, "full"),
                 ("turn", [1, "turn"], {"HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_OWN_SHAPES": "2",
                                        "HALO2_PORT_VULKAN_OPEN_SHAPES": "0", "HALO2_PORT_SHAPES_WAIT": "0"}, "full")]
    with concurrent.futures.ThreadPoolExecutor(len(jobs)) as pool:
        got.update(zip([job[0] for job in jobs], pool.map(lambda job: run_own(exe, job), jobs)))
    remove_lists(OUT / ("own-%s.shapes" % tag) for tag in [*got, "full"])
    return got, preparation


def check_own_made(got, check):
    """Check which passes have pipelines ready before their draws and which build them at draw time.
    The five "own" columns count passes, shapes added to the list, pipelines built ahead,
    pipelines taken by a draw and attempts to build pipelines at a draw."""
    check(got["first"]["own"] == [OWN_USUAL] * 4 + [0], "first: a usual pass's shape not made ahead: %s" % got["first"]["own"])
    check(got["every"]["own"] == [OWN_PASSES] * 4 + [0], "every: a pass's shape not made ahead: %s" % got["every"]["own"])
    check(got["check"]["own"][0] == OWN_PASSES and got["check"]["own"][4] == 0, "check: a pipeline made at a draw")
    # (the lighter way has fewer shapes than passes, as the card does some of what the exact shaders do)
    light = got["light"]["own"]
    check(light[1] > OWN_USUAL and light == [OWN_PASSES] + [light[1]] * 3 + [0], "light: a pass's shape not made ahead: %s" % light)
    check(got["off"]["own"] == [OWN_PASSES, 0, 0, 0, OWN_PASSES], "off: not every shape made at its draw: %s" % got["off"]["own"])
    check(got["alone"]["own"] == [OWN_PASSES] * 4 + [0], "alone: a pass's shape not made ahead as a level's are off: %s" %
          got["alone"]["own"])
    # "reserved_passes" must reserve room for all 220 of the game's passes. That leaves
    # 36 places for the 147 saved shapes. "turn" checks that the device prepares
    # the game's passes before it finishes half the saved list.
    reserved = got.get("reserved_passes", {}).get("own")
    check(reserved == [OWN_PASSES] * 4 + [0],
          "reserved_passes: a full list left a pass without a prepared pipeline: %s" % reserved)
    turn = numeric_rows(got["turn"]["lines"], "turn") if "turn" in got else []
    check(turn and len(turn[0]) >= 4 and turn[0][:3] == [OWN_PASSES, OWN_PASSES, OWN_FILED] and turn[0][3] < OWN_FILED // 2,
          "turn: the game's own passes made after the file's: %s" % turn)
    # (what the list has by its draw's own shape is not taken from the game's)
    check(got["later"]["own"][4] == 0 and got["later"]["own"][1] < OWN_PASSES, "later: a shape of the list made again: %s" %
          got["later"]["own"])


def check_own_again(got, check):
    """Checks how many pipelines the device releases and rebuilds when the game's passes are drawn again after a level loads.
    The "again" columns count level passes, unused pipelines released before the first draws, draw table entries
    released during and after those draws, and build attempts at the second and third draws. The third draws must
    make no attempts."""
    # "late" must release at least one unused pipeline before the first draws. The other two must release none.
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
    # "still" counts build attempts at the draws after 16 presents. Allow at most the number of menu-only passes.
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES)):
        again = records.get(name)
        still = [row[0] for row in numeric_rows(got[name]["lines"], "still") if row]
        check(len(still) == 1 and again and still[0] <= passes - again.level_passes,
              "%s: pipelines that were there when a level came went before its draws: %s" % (name, still))
    # (check for no build attempts on either redraw, regardless of how many pipelines were released)
    for name in ("seed", "check", "later"):
        again_lines = [line for line in got[name]["lines"] if line.startswith("again ")]
        # Only the two draw counts matter here. Keep the full lines in the failure message.
        check(any(line.split()[4:] == ["0", "0"] for line in again_lines),
              "%s: a pipeline made at a draw after a level came: %s" % (name, again_lines))


def run_own_test(objs, log, report):
    """Compare the game's own passes with the software path, with and without saved shapes.
    Check which pipelines are ready before the first draws and which are rebuilt when a level loads.
    With preparation disabled, compare the total build attempts at the first draws with the pass count."""
    exe = build_test(OWN_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % OWN_TEST)
        return 1
    got, preparation = run_own_all(exe, build_test(LEVELS_TEST, objs, log))
    wrong, check = check_runs({**preparation, **got})
    want = got["headless"]["pictures"]
    check(len(want) == OWN_PASSES and len(set(want)) == OWN_PASSES, "headless: %d pictures, %d different, not %d" % (
        len(want), len(set(want)), OWN_PASSES))
    if not any(line.startswith("backend vulkan") for line in got["every"]["lines"]):
        report.append("the game's own passes (%s): the table %s; the rest NOT RUN: no Vulkan here" % (
            OWN_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name, result in got.items():
        if name == "turn":  # Reports pipeline order without drawing the passes.
            continue
        count = OWN_USUAL if name == "first" else OWN_PASSES
        check(len(result["pictures"]) == count and (name == "light" or result["pictures"] == want[:count]),
              "%s: not the headless device's pictures" % name)
    check_own_made(got, check)
    check_own_again(got, check)
    report.append("the game's own passes (%s): %d runs, %d wrong; %d passes, each drawn as the software path draws it with a "
                  "pipeline made before its draw; %d of them made with the default on the processor" % (
                      OWN_TEST, len(got), len(wrong), OWN_PASSES, OWN_USUAL))
    report.extend("  FAIL own: %s" % line for line in wrong[:20])
    return 1 if wrong else 0
