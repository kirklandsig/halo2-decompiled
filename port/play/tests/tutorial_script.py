"""tutorial.txt: the menus as campaign-timed.txt has them, then the second level's tests, its way to the lift, and the
third level's first steps. The view turns by the run's seconds and the player walks by the game's ticks, so a look is
timed in the one and a step in the other."""
import math
import os

from harness import pad_script
from tests.common import check

BACK, FORWARD, LEFT, RIGHT = ["0", "-1"], ["0", "1"], ["-1", "0"], ["1", "0"]


def is_stick(s, which):
    return s["action"] == "stick" and s["words"][0] == which


def pushed(s):
    return s["words"][1:] != ["0", "0"]


def way(s):
    """Where a stick is pushed, as the script writes it: to the side, then forward."""
    return s["words"][1:]


def at(s):
    return "line %d" % s["line"]


class Tutorial:
    """The script's steps by what they are for. walk is the walk test's step, wait the pause for the device test, mark
    the next level's start."""

    def __init__(self):
        path = os.path.join(pad_script.SCRIPTS, "tutorial.txt")
        steps, problems = pad_script.read_script(path)
        assert not problems, problems
        with open(path) as f:
            self.lines = f.readlines()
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
        """The +N of a step that is timed in ticks."""
        text = self.lines[s["line"] - 1].split()[0]
        assert s["clock"] == "ticks" and text.startswith("+") and text.endswith("t"), (at(s), text)
        return int(text[1:-1])


def menu_steps():
    return pad_script.read_script(os.path.join(pad_script.SCRIPTS, "campaign-timed.txt"))[0]


def full_push(to):
    """Whether a stick pushed that way is at the edge of its round."""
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
        assert end["line"] == p["line"] + 1 and 8 <= t.ticks(end) <= 12, at(end)
    assert ends[-1]["clock"] == "seconds" and ends[-1]["time"] - pushes[-1]["time"] >= 3, at(ends[-1])


@check
def tutorial_moves():
    """Every move is stopped before the next one begins, and from the walk test on is timed in ticks."""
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
    """A wait of 200 ticks or more, and only then the look stick, at half deflection or less, and the action button,
    each press held for 4 ticks or more: the control takes a hold of several reads, not a tap. Up to the first press the
    look is in seconds: at half deflection 155 ticks at 25 a second left the view 40 degrees short."""
    t = Tutorial()
    assert way(t.wait) == ["0", "0"] and t.ticks(t.wait) >= 200, at(t.wait)
    assert t.presses and all(s["line"] > t.wait["line"] for s in t.presses), "X before the route's end"
    for s in t.looks_later:
        assert all(abs(float(v)) <= 0.5 for v in way(s)), at(s) + ": the look past half"
        assert s["clock"] == "seconds" or not t.wait["line"] < s["line"] < t.presses[0]["line"], at(s)
    assert not pushed(t.looks_end), "the look stick left pushed"
    for p in t.presses:
        held = p["words"][1]
        assert p["clock"] == "ticks" and held.endswith("t") and int(held[:-1]) >= 4, at(p)


@check
def tutorial_steps_along_the_console():
    """X while still, then steps right and left along the console, each followed by a push forward into it, and each
    stopped after 8 ticks at the most."""
    t = Tutorial()
    steps = [s for s in t.console if pushed(s)]
    assert steps and t.presses[0]["line"] < steps[0]["line"], "no X while still, before the steps"
    assert [way(s) == FORWARD for s in steps] == [k % 2 == 1 for k in range(len(steps))], [way(s) for s in steps]
    assert {tuple(way(s)) for s in steps[::2]} == {tuple(RIGHT), tuple(LEFT)}, "the steps do not cross back"
    assert all(t.ticks(s) <= 8 for s in t.console if not pushed(s)), "a step longer than 8 ticks"


@check
def tutorial_way_to_the_lift():
    """A step back off the console, moves left, forward and back, and a last full push forward and left into volume 0:
    left at 0.6 or more, for with less a run stalled beside the guide."""
    t = Tutorial()
    pushes = [way(s) for s in t.to_lift if pushed(s)][:-2]
    assert len(pushes) >= 3 and pushes[0] == BACK and all(p in (LEFT, FORWARD, BACK) for p in pushes[:-1]), pushes
    x, y = (float(v) for v in pushes[-1])
    assert x <= -0.6 and y > 0 and full_push(pushes[-1]), pushes[-1]


@check
def tutorial_off_the_lift():
    """2,500 ticks or more later, once the lift is up, a step right of 4 to 12 ticks on its top (about 0.5) and one back
    off it of 45 to 70: 55 put the player 0.95 into volume 3's 1.74, whose wait wants the player and the second
    character there at once."""
    t = Tutorial()
    right, stop, back, last = t.to_lift[-4:]
    assert [way(right), way(back)] == [RIGHT, BACK] and t.ticks(right) >= 2500, at(right)
    assert 4 <= t.ticks(stop) <= 12 and 45 <= t.ticks(last) <= 70, at(stop)


@check
def tutorial_next_level():
    """One `level5 mark` (the next level's play is the fifth level the runtime counts), and that level's walk in ticks
    from it, begun 250 to 450 after its play's start, for the player can move from about tick 250 on. No press and no
    look comes after the mark."""
    t = Tutorial()
    assert len(t.marks) == 1 and (t.marks[0]["clock"], t.marks[0]["time"]) == ("levels", 5), t.marks
    mark, steps = t.marks[0]["line"], t.next_level
    assert t.looks_end["line"] < mark and t.presses[-1]["line"] < mark, "a press or a look push after the mark"
    assert steps and all(s["clock"] == "ticks" for s in steps), "a step of the next level not timed in ticks"
    assert steps[0]["line"] == mark + 1 and 250 <= t.ticks(steps[0]) <= 450, at(steps[0])


@check
def tutorial_two_volumes():
    """Full pushes forward and left (20 to 40 degrees, from the start's settled facing) into trigger volume 27, whose
    near side is some 4.5 away and whose middle 9.4, and after 60 ticks or more (its test comes every 10, then two
    devices and a sleep of 15) on into volume 28, whose middle is about 7.9 farther: at 0.055 to 0.067 a tick."""
    t = Tutorial()
    first, stop, second, last = t.next_level[:4]
    assert [pushed(s) for s in (first, stop, second, last)] == [True, False, True, False], at(first)
    for s in (first, second):
        x, y = (float(v) for v in way(s))
        assert full_push(way(s)) and 20 <= math.degrees(math.atan2(-x, y)) <= 40, at(s)
    assert 70 <= t.ticks(stop) <= 140 and t.ticks(second) >= 60 and 80 <= t.ticks(last) <= 140, at(stop)


@check
def tutorial_after_the_device():
    """The player stands in volume 28 until the device there is down, 357 to 460 ticks: what follows begins 450 ticks or
    more after the stop, is full pushes, and ends stopped."""
    t = Tutorial()
    rest = t.next_level[4:]
    assert rest and pushed(rest[0]) and t.ticks(rest[0]) >= 450 and not pushed(rest[-1]), rest[:1]
    assert all(full_push(way(s)) for s in rest if pushed(s)), "not a full push"
