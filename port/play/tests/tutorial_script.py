"""Check tutorial.txt from the campaign menus through the tutorial and lift ride to the third level's first steps.
The script uses seconds to start the look tests and game ticks to time most movement."""
import math

from harness import pad_script
from tests.common import check
from tests.pad_scripts import bundled_script

BACK, FORWARD, LEFT, RIGHT = ["0", "-1"], ["0", "1"], ["-1", "0"], ["1", "0"]


def is_stick(s, which):
    return s["action"] == "stick" and s["words"][0] == which


def way(s):
    """Where a stick is pushed, as the script writes it: to the side, then forward."""
    return s["words"][1:]


def pushed(s):
    return way(s) != ["0", "0"]


def line_of(s):
    return "line %d" % s["line"]


class Tutorial:
    """Group the script's steps by task. walk starts the walk test, wait ends the pause before the device test,
    and the first entry in marks starts play in the next level."""

    def __init__(self):
        path = bundled_script("tutorial")
        with open(path) as f:
            self.lines = f.readlines()
        steps, problems = pad_script.script_steps(self.lines)
        assert not problems, problems
        first = len(menu_steps())
        self.menus, self.level = steps[:first], steps[first:]
        self.presses = [s for s in self.level if s["action"] == "press"]
        left, right = ([s for s in self.level if is_stick(s, which)] for which in ("left", "right"))
        self.walk = left[0]
        self.looks = [s for s in right if s["line"] < self.walk["line"]]
        self.looks_later = [s for s in right if s["line"] > self.walk["line"]]
        self.wait, self.looks_end = self.looks_later[0], right[-1]
        self.marks = [s for s in self.level if s["action"] == "mark"]
        mark = self.marks[0]["line"]
        # the moves: to the console, along it, to the lift and off it, and in the next level
        self.route = [s for s in left if s["line"] < self.wait["line"]]
        self.console = [s for s in left if self.wait["line"] < s["line"] < self.looks_end["line"]]
        self.to_lift = [s for s in left if self.looks_end["line"] < s["line"] < mark]
        self.next_level = [s for s in left if s["line"] > mark]

    def ticks(self, s):
        """Return the game ticks from the step before this one to this one.
        For a stop right after a push, that is how long the push lasts. The number comes from the step's own +Nt token,
        because its absolute time may be unknown."""
        text = self.lines[s["line"] - 1].split()[0]
        assert s["clock"] == "ticks" and text.startswith("+") and text.endswith("t"), (line_of(s), text)
        return int(text[1:-1])


def menu_steps():
    return pad_script.read_script(bundled_script("campaign-timed"))[0]


def full_push(to):
    """Whether a stick pushed to this (side, forward) position is at full deflection.
    The square of its distance from the center must be less than 0.05 away from 1."""
    x, y = (float(v) for v in to)
    return abs(x * x + y * y - 1) < 0.05


@check
def tutorial_menus():
    """campaign-timed.txt's presses at its times first, and nothing in the second level before 600 s: its look tests
    begin no sooner. After the menus only the sticks, the action button and one mark."""
    t = Tutorial()
    assert [(s["time"], s["action"], s["words"]) for s in t.menus] == \
        [(s["time"], s["action"], s["words"]) for s in menu_steps()]
    assert t.level[0]["time"] is not None and t.level[0]["time"] >= 600, t.level[0]
    assert {s["action"] for s in t.level} == {"stick", "press", "mark"}
    assert all(s["words"][0] == "x-button" for s in t.presses), t.presses


@check
def tutorial_look_tests():
    """Four pushes, up, down, up and down, straight and full, 15 s apart or more. The first three are let go after 8 to
    12 ticks: one held on past its test's pass runs into the next test, which wants the other way. The fourth is held
    for 3 s or more, since a short one leaves the view above level."""
    t = Tutorial()
    pushes = [s for s in t.looks if pushed(s)]
    assert [way(s) for s in pushes] == [FORWARD, BACK, FORWARD, BACK], pushes
    assert all(s["clock"] == "seconds" and s["time"] is not None for s in pushes), "look pushes begin at a second"
    assert all(b["time"] - a["time"] >= 15 for a, b in zip(pushes, pushes[1:])), "look pushes too close"
    ends = [next(s for s in t.looks if s["line"] > p["line"]) for p in pushes]
    for p, end in zip(pushes[:-1], ends):
        assert end["line"] == p["line"] + 1 and 8 <= t.ticks(end) <= 12, line_of(end)
    assert ends[-1]["clock"] == "seconds" and ends[-1]["time"] - pushes[-1]["time"] >= 3, line_of(ends[-1])


@check
def tutorial_moves():
    """On each part of the tutorial route, pushes alternate with stops and end at rest.
    After the first step of each part, all delays are in ticks."""
    t = Tutorial()
    for moves in (t.route, t.console, t.to_lift):
        assert moves and not pushed(moves[-1]), "the move stick left pushed"
        assert all(pushed(a) != pushed(b) for a, b in zip(moves, moves[1:])), "a move not stopped before the next"
        assert all(s["clock"] == "ticks" for s in moves[1:]), "a step after the walk test not timed in ticks"


@check
def tutorial_way_to_the_console():
    """The walk test's step forward, then right, forward and back only, last a strafe right and a push forward into the
    console: into trigger volume 5, where the device test wants the player."""
    t = Tutorial()
    moved = [way(s) for s in t.route if pushed(s)]
    assert way(t.walk) == FORWARD and len(moved) >= 5, moved
    assert all(m in (RIGHT, FORWARD, BACK) for m in moved) and moved[-2:] == [RIGHT, FORWARD], moved


@check
def tutorial_device_test():
    """Checks the wait, look adjustments and X presses for the device test. Each look axis stays within half
    deflection, and adjustments before the first press use seconds. Each press lasts long enough for the game
    to see it across several reads."""
    t = Tutorial()
    assert not pushed(t.wait) and t.ticks(t.wait) >= 200, line_of(t.wait)
    assert t.presses and all(s["line"] > t.wait["line"] for s in t.presses), "X before the route's end"
    for s in t.looks_later:
        assert all(abs(float(v)) <= 0.5 for v in way(s)), line_of(s) + ": the look past half"
        assert s["clock"] == "seconds" or not t.wait["line"] < s["line"] < t.presses[0]["line"], line_of(s)
    assert not pushed(t.looks_end), "the look stick left pushed"
    still = [p for p in t.presses if p["line"] < t.console[0]["line"]]
    assert len(still) == 14 and all(16 <= t.ticks(p) <= 23 for p in still[1:]), still
    for p in t.presses:
        held = p["words"][1]
        assert p["clock"] == "ticks" and held.endswith("t") and int(held[:-1]) >= 4, line_of(p)


@check
def tutorial_steps_along_the_console():
    """X while still, then steps right and left along the console, each followed by a push forward into it, and each
    stopped after 8 ticks at the most."""
    t = Tutorial()
    steps = [s for s in t.console if pushed(s)]
    assert steps and t.presses[0]["line"] < steps[0]["line"], "no X while still, before the steps"
    directions = [way(s) for s in steps]
    sideways = directions[::2]
    assert all(d == FORWARD for d in directions[1::2]) and FORWARD not in sideways, directions
    assert {tuple(d) for d in sideways} == {tuple(RIGHT), tuple(LEFT)}, "the steps do not cross back"
    assert all(t.ticks(s) <= 8 for s in t.console if not pushed(s)), "a step longer than 8 ticks"


@check
def tutorial_way_to_the_lift():
    """Back away from the console and approach the lift. The final push into volume 0 needs at least 0.6 left
    to clear the guide. The last two pushes in to_lift belong to the exit and are checked separately."""
    t = Tutorial()
    pushes = [way(s) for s in t.to_lift if pushed(s)][:-2]
    assert len(pushes) >= 3 and pushes[0] == BACK and all(p in (LEFT, FORWARD, BACK) for p in pushes[:-1]), pushes
    x, y = (float(v) for v in pushes[-1])
    assert x <= -0.6 and y > 0 and full_push(pushes[-1]), pushes[-1]


@check
def tutorial_off_the_lift():
    """Checks that the script waits for the lift to rise, steps right to clear the obstruction and backs off the lift.
    The next trigger volume needs both the player and the second character inside."""
    t = Tutorial()
    right, stop, back, last = t.to_lift[-4:]
    assert [way(right), way(back)] == [RIGHT, BACK] and t.ticks(right) >= 2500, line_of(right)
    assert 4 <= t.ticks(stop) <= 12 and 45 <= t.ticks(last) <= 70, line_of(stop)


@check
def tutorial_next_level():
    """Checks that the script marks the start of play in the next level and times the walk in ticks from that mark.
    The runtime counts the opening scene and playable start separately, so play begins at `level5 mark`.
    Only movement follows the mark, starting when the player can move."""
    t = Tutorial()
    assert len(t.marks) == 1 and (t.marks[0]["clock"], t.marks[0]["time"]) == ("levels", 5), t.marks
    mark, steps = t.marks[0]["line"], t.next_level
    assert t.looks_end["line"] < mark and t.presses[-1]["line"] < mark, "a press or a look push after the mark"
    assert steps and all(s["clock"] == "ticks" for s in steps), "a step of the next level not timed in ticks"
    assert steps[0]["line"] == mark + 1 and 250 <= t.ticks(steps[0]) <= 450, line_of(steps[0])


@check
def tutorial_two_volumes():
    """Two full pushes 20 to 40 degrees left of forward, with at least 60 ticks at rest between them.
    The first reaches an edge. The second clears it and stops inside both trigger volumes 27 and 28."""
    t = Tutorial()
    first, stop, second, last = t.next_level[:4]
    assert [pushed(s) for s in (first, stop, second, last)] == [True, False, True, False], line_of(first)
    for s in (first, second):
        x, y = (float(v) for v in way(s))
        assert full_push(way(s)) and 20 <= math.degrees(math.atan2(-x, y)) <= 40, line_of(s)
    assert 70 <= t.ticks(stop) <= 140 and t.ticks(second) >= 60 and 80 <= t.ticks(last) <= 140, line_of(stop)


@check
def tutorial_after_the_device():
    """Checks that the script allows time for the device to lower, then uses full pushes for the rest of the route
    and ends with the stick centered."""
    t = Tutorial()
    rest = t.next_level[4:]
    assert rest and pushed(rest[0]) and t.ticks(rest[0]) >= 450 and not pushed(rest[-1]), rest[:1]
    assert all(full_push(way(s)) for s in rest if pushed(s)), "not a full push"
