"""Which triangles the drawing puts together, and in what order draws and their blocks are drawn."""
from tests.common import check
from tests.programs import host_test, right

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
    check(what + ": each fault put in on purpose is told",
          all(r.code != 0 and r.numbers[:1] == [200000] and r.numbers[-1] for r in runs[1:]), [r.line for r in runs[1:]])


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
    The form that draws one pixel at a time has no such shortcut."""
    what = "hidden blocks"
    runs = host_test(what, "hidden_blocks_test.c", [(300, form) for form in (
        "as set", "four", "eight by halves", "one thread", "no queue", "every second row", "every second row and column",
        "one")])
    if not runs:
        return
    check(what + " of a triangle left out: the same colours, depths and stencils in eight forms", *right(runs, "300 scenes, ", 5))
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
    check(what + " joined in the queue, half of them given by their corners: the same colours, depths and copies as apart and "
          "written out, in nine forms",
          *right(runs, "60 scenes, 24000 draws, "))
    # The first seven forms join over half the draws. Only the first six must agree on the count.
    joined = [r.numbers[2] if len(r.numbers) > 2 else -1 for r in runs]
    check(what + ": over half of them joined, the same ones each time; none without the queue or under its check",
          min(joined[:7]) > 12000 and len(set(joined[:6])) == 1 and joined[7:] == [0, 0], joined)


def waiting_bands():
    """Draws that wait for an earlier one, handed to their bands all the same: draws, clears, copies and the game's own
    writes over pictures that overlap in one memory, at once and through the queue, under sixteen settings of it.
    A form is the number of scenes, for some the number of processors to hold the test to, for one also a 1 that has
    most of the lists' memory refused, and then its name and settings."""
    what = "the bands that wait"

    def threads(count, **more):
        return {"HALO2_PORT_RASTER_THREADS": str(count),
                **{"HALO2_PORT_RASTER_" + key: value for key, value in more.items()}}

    forms = [(20, form) for form in (
        "one thread", ("what is not copied filled with a pattern", threads(4, KEEP="check")), ("two threads", threads(2)),
        ("three, asleep at once", threads(3, PIPE_SPIN="0")), ("four threads", threads(4)),
        ("eight, a draw a band", threads(8, PIPE_TAKE="1")), ("a count that changes", {"HALO2_PORT_RASTER_FOLLOW": "shake"}),
        ("eight draws in flight", threads(6, FLIGHT="8")), ("128 in flight", threads(6, FLIGHT="128")))]
    forms += [(20, count, ("%d processors, one of them the device's" % count, {})) for count in (2, 4)]
    forms += [(4, ("bands held back", threads(4, DELAY="4"))), (20, ("none set up ahead", threads(4, AHEAD="0"))),
              (20, ("whole draws waited for", threads(4, PASSES="0"))), (20, ("the bands' check", threads(4, PIPE="check"))),
              (20, 4, 1, ("most lists refused memory", {}))]
    runs = host_test(what, "waiting_bands_test.c", forms)
    if not runs:
        return
    ok, bad = right(runs, "", 9)
    check(what + ": the same memory, copies and pixels counted as with each draw at once, in sixteen forms",
          ok and [r.numbers[0] for r in runs] == [form[0] for form in forms], bad)
    # scenes, draws, behind an earlier one, behind some rows, opened, sleeps, called, the second thread's waits, wrong
    # The last form has draws made at once, which empties the queue, so few of its draws wait.
    numbers = [r.numbers for r in runs[:-1]]
    # The others must open bands and record waits by the second thread. The first thirteen
    # must also report draws with row dependencies between bands. The last two must report none.
    check(what + ": draws behind an earlier one and behind some rows in every form, and bands opened after",
          ok and all(n[2] > 10 * n[0] and n[4] > 50 * n[0] and n[7] > n[0] for n in numbers) and
          [n[3] == 0 for n in numbers] == [False] * 13 + [True] * 2, numbers)
