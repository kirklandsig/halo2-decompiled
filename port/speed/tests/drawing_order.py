"""Which triangles the drawing puts together, and in what order draws and their blocks are drawn."""
from tests.common import check
from tests.programs import host_test, right

# these tests have counts and a near and a far plane of their own
NO_PIXELS = ["graphics_pixel.c", "graphics_samplers.c"]


def dropped_triangles():
    """The triangles never put together against the assembly, the device's cuts and its cull."""
    what = "the corners' places"
    runs = host_test(what, "dropped_triangles_test.c", [(200000, "as set")], without=NO_PIXELS)
    if runs:
        ok, bad = right(runs, "200000 draws, ")
        check(what + ": the assembly's triangles, cuts and cull, draw by draw", ok and runs[0].numbers[1] > 50000,
              bad or runs[0].line)


def named_corners():
    """A draw made from its different vertices against the device's whole way with the list written out, that way with the
    triangles before the near plane left out against it with all of them, and four faults put in on purpose."""
    what = "the different vertices"
    runs = host_test(what, "named_corners_test.c", [
        (200000, fault, ("fault %d" % fault if fault else "as set", {})) for fault in range(5)], without=NO_PIXELS)
    if not runs:
        return
    # draws, given, with a cut, triangles, past a side, refused, left out before the near plane, wrong
    ok, bad = right(runs[:1], "200000 draws, ", 8)
    numbers, line = runs[0].numbers, bad or runs[0].line
    check(what + ": the same triangles, cuts, counts and order as the list written out, draw by draw",
          ok and numbers[1] > 150000 and numbers[2] > 20000 and numbers[4] > 100000, line)
    check("the triangles before the near plane: left out as the list is put together, the same list and counts",
          ok and numbers[6] > 50000, line)
    check(what + ": each fault put in on purpose is told",
          all(r.code != 0 and r.numbers[:1] == [200000] and r.numbers[-1] for r in runs[1:]), [r.line for r in runs[1:]])


def hidden_blocks():
    """The hidden blocks of a triangle left out before its rows are walked, against the same scenes with the short way off,
    and with its check. One pixel at a time has no short way."""
    what = "hidden blocks"
    runs = host_test(what, "hidden_blocks_test.c", [(300, form) for form in (
        "as set", "four", "eight by halves", "one thread", "no queue", "every second row", "every second row and column",
        "one")])
    if not runs:
        return
    check(what + " of a triangle left out: the same colours, depths and stencils in eight forms", *right(runs, "300 scenes, ", 5))
    # scenes, draws, triangles made smaller or left out, pixels of theirs, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": thousands of triangles made smaller or left out, each of their pixels through the test itself",
          all(len(n) == 5 and n[2] > 3000 and n[3] > 1000000 for n in numbers[:-1]) and numbers[-1][2:3] == [0], numbers)


def joined_draws():
    """Small draws of one state joined in the queue against the same with every draw apart. Without the queue, and under
    its check, nothing is joined."""
    what = "small draws"
    runs = host_test(what + " joined", "joined_draws_test.c", [(60, form) for form in (
        "as set", "four", "eight by halves", "one", "one thread", "every second row",
        ("clears at once", {"HALO2_PORT_RASTER_CLEAR": "0"}), "no queue",
        ("the queue's check", {"HALO2_PORT_RASTER_QUEUE": "check"}))])
    if not runs:
        return
    check(what + " joined in the queue: the same colours, depths and copies as apart, in nine forms",
          *right(runs, "60 scenes, 24000 draws, "))
    joined = [r.numbers[2] if len(r.numbers) > 2 else -1 for r in runs]
    check(what + ": over half of them joined, the same ones each time; none without the queue or under its check",
          min(joined[:7]) > 12000 and len(set(joined[:6])) == 1 and joined[7:] == [0, 0], joined)


def waiting_bands():
    """Draws that wait for an earlier one, handed to their bands all the same: draws, clears, copies and the game's own
    writes over pictures that overlap in one memory, at once and through the queue, under thirteen settings of it."""
    what = "the bands that wait"

    def threads(count, **more):
        return dict({"HALO2_PORT_RASTER_THREADS": str(count)}, **{"HALO2_PORT_RASTER_" + k: v for k, v in more.items()})
    forms = [(20, form) for form in (
        "one thread", ("what is not copied filled with a pattern", threads(4, KEEP="check")), ("two threads", threads(2)),
        ("three, asleep at once", threads(3, PIPE_SPIN="0")), ("four threads", threads(4)),
        ("eight, a draw a band", threads(8, PIPE_TAKE="1")), ("a count that changes", {"HALO2_PORT_RASTER_FOLLOW": "shake"}),
        ("eight draws in flight", threads(6, FLIGHT="8")), ("128 in flight", threads(6, FLIGHT="128")))]
    forms += [(4, ("bands held back", threads(4, DELAY="4"))), (20, ("none set up ahead", threads(4, AHEAD="0"))),
              (20, ("whole draws waited for", threads(4, PASSES="0"))), (20, ("the bands' check", threads(4, PIPE="check")))]
    runs = host_test(what, "waiting_bands_test.c", forms)
    if not runs:
        return
    ok, bad = right(runs, "", 9)
    check(what + ": the same memory, copies and pixels counted as with each draw at once, in thirteen forms",
          ok and [r.numbers[0] for r in runs] == [scenes for scenes, _ in forms], bad)
    # scenes, draws, behind an earlier one, behind some rows, opened, sleeps, called, the second thread's waits, wrong
    numbers = [r.numbers for r in runs]
    check(what + ": draws behind an earlier one and behind some rows in every form, and bands opened after",
          ok and all(n[2] > 10 * n[0] and n[4] > 50 * n[0] and n[7] > n[0] for n in numbers) and
          [n[3] == 0 for n in numbers] == [False] * 11 + [True] * 2, numbers)
