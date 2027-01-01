"""Which triangles the drawing puts together, and in what order draws and their blocks are drawn."""
from tests.common import check
from tests.programs import host_test, right, told

# named_corners_test.c defines the pixel stage's counts itself, so it is linked without these files
NO_PIXELS = ["graphics_pixel.c", "graphics_samplers.c"]


def named_corners():
    """Compare draws that refer to vertices by index with draws that list every vertex in full.
    Check that both produce the same triangles, clipping results, counts and order, also where the vertices
    get their colors and texture coordinates only when a triangle needs them.
    Verify that the test detects four deliberate faults."""
    what = "the different vertices"
    runs = host_test(what, "named_corners_test.c", [
        (200000, fault, ("fault %d" % fault if fault else "as set", {})) for fault in range(5)], without=NO_PIXELS)
    if not runs:
        return
    # draws, given, with a cut, triangles, past a side, vertices unfinished to the end, refused, wrong
    ok, bad = right(runs[:1], "200000 draws, ", 8)
    numbers = runs[0].numbers
    check(what + ": the same triangles, cuts, counts and order as the list written out, draw by draw",
          ok and numbers[1] > 150000 and numbers[2] > 20000 and numbers[4] > 100000 and numbers[5] > 500000,
          bad or runs[0].line)
    detected, bad = told(runs[1:], 8, 0)
    check(what + ": each fault put in on purpose is told",
          detected and [r.numbers[0] for r in runs[1:]] == [200000] * 4, bad)


def queued_corners():
    """Compare the triangles that the queue keeps with those it was given, in order. A draw given by vertex indices keeps
    one copy of each vertex that its triangles name. A draw given written out keeps a vertex for every corner. The runs
    also make the numbering of the vertices begin again, bring the memory to its bound and have draws refused for lack
    of memory. The program's second argument picks its random sequence."""
    what = "a queued draw's corners"
    runs = host_test(what, "queued_corners_test.c", [(6000, n, "as set") for n in (0, 1)], without=["graphics_queue.c"])
    if not runs:
        return
    ok, bad = right(runs, "6000 draws, ", 9)
    numbers = [r.numbers for r in runs]
    check(what + ": the same triangles in the same order, each vertex of an indexed draw once, and the memory counted right",
          ok, bad)

    def covers_every_case(run_numbers):
        """Whether draws were joined, vertices shared by corners, the numbering begun again, memory given back and memory
        refused often enough in one run."""
        _, joined, _, corners, vertices, restarts, given_back, refused, _ = run_numbers
        return joined > 10000 and vertices < corners * 2 / 3 and restarts > 40 and given_back > 3 and refused > 3
    check(what + ": thousands of draws joined, the count begun again, the memory given back and missing many times",
          ok and all(covers_every_case(n) for n in numbers), numbers)


def hidden_blocks():
    """Compare scenes drawn with hidden blocks left out with the same scenes drawn without that shortcut.
    A hidden block is eight columns by eight rows in which a triangle lies behind what is drawn. The shortcut trims
    whole hidden columns and rows of blocks from the edges of the band's triangle box before walking the rows.
    Each scene is also drawn with the shortcut's own check on.
    The form that walks one column at a time has no such shortcut."""
    what = "hidden blocks"
    runs = host_test(what, "hidden_blocks_test.c", [(300, form) for form in (
        "as set", "four", "eight by halves", "one thread", "no queue", "every second row", "every second row and column",
        "one")])
    if not runs:
        return
    check(what + " of a triangle left out: the same colors, depths and stencils in eight forms", *right(runs, "300 scenes, ", 5))
    # scenes, draws, triangle boxes made smaller or left out, pixels left out, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": thousands of triangles made smaller or left out, each of their pixels through the test itself",
          all(len(n) == 5 and n[2] > 3000 and n[3] > 1000000 for n in numbers[:-1]) and numbers[-1][2:3] == [0], numbers)


def joined_draws():
    """Compare joined draws with separate draws that list every vertex in full.
    The queue joins small draws with the same state. Each run draws every scene twice:
    first with all draws separate, then with small draws joined and about half of all
    draws given by vertex indices. With the queue off or in check mode, no draws join."""
    what = "small draws"
    runs = host_test(what + " joined", "joined_draws_test.c", [(60, form) for form in (
        "as set", "four", "eight by halves", "one", "one thread", "every second row",
        ("clears at once", {"HALO2_PORT_RASTER_CLEAR": "0"}), "no queue",
        ("the queue's check", {"HALO2_PORT_RASTER_QUEUE": "check"}))])
    if not runs:
        return
    check(what + " joined in the queue, half of them given by their corners: the same colors, depths and copies as apart and "
          "written out, in nine forms",
          *right(runs, "60 scenes, 24000 draws, "))
    # The first seven forms join over half the draws. Only the first six must agree on the count.
    joined = [r.numbers[2] if len(r.numbers) > 2 else -1 for r in runs]
    check(what + ": over half of them joined, the same ones each time; none without the queue or under its check",
          min(joined[:7]) > 12000 and len(set(joined[:6])) == 1 and joined[7:] == [0, 0], joined)


def waiting_bands():
    """Compare queued and immediate drawing on pictures that overlap in memory.
    The queue can assign draws to bands while they wait for earlier draws or specific rows.
    Each form gives the scene count, optionally a processor limit and a flag to refuse most
    requests for list memory, then the form's name and settings."""
    what = "the bands that wait"

    def threads(count, **more):
        return {"HALO2_PORT_RASTER_THREADS": str(count),
                **{"HALO2_PORT_RASTER_" + key: value for key, value in more.items()}}

    with_rows = [(20, form) for form in (
        "one thread", ("what is not copied filled with a pattern", threads(4, KEEP="check")), ("two threads", threads(2)),
        ("three, asleep at once", threads(3, PIPE_SPIN="0")), ("four threads", threads(4)),
        ("eight, a draw a band", threads(8, PIPE_TAKE="1")), ("a count that changes", {"HALO2_PORT_RASTER_FOLLOW": "shake"}),
        ("eight draws in flight", threads(6, FLIGHT="8")), ("128 in flight", threads(6, FLIGHT="128")))]
    with_rows += [(20, count, ("%d processors, one of them the device's" % count, {})) for count in (2, 4)]
    with_rows += [(4, ("bands held back", threads(4, DELAY="4"))), (20, ("none set up ahead", threads(4, AHEAD="0")))]
    whole_only = [(20, ("whole draws waited for", threads(4, PASSES="0"))), (20, ("the bands' check", threads(4, PIPE="check")))]
    forms = with_rows + whole_only + [(20, 4, 1, ("most lists refused memory", {}))]
    runs = host_test(what, "waiting_bands_test.c", forms)
    if not runs:
        return
    ok, bad = right(runs, "", 9)
    check(what + ": the same memory, copies and pixels counted as with each draw at once, in sixteen forms",
          ok and [r.numbers[0] for r in runs] == [form[0] for form in forms], bad)

    def waits_as_expected(counts, expect_rows):
        """Check how many draws wait for a whole earlier draw and how many depend on specific rows."""
        scenes, _, waiting_for_draw, depending_on_rows, opened, _, _, second_waits, _ = counts
        return (waiting_for_draw > 10 * scenes and (depending_on_rows > 0) == expect_rows and
                opened > 50 * scenes and second_waits > scenes)

    # Skip the last form here. Refusing memory forces immediate draws that empty the queue.
    numbers = [r.numbers for r in runs[:-1]]
    check(what + ": draws wait for whole earlier draws and bands reopen, with row dependencies only when enabled",
          ok and all(waits_as_expected(n, i < len(with_rows)) for i, n in enumerate(numbers)), numbers)
