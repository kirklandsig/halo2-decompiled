#!/usr/bin/env python3
"""port/online/full_house_compare_test.py: full_house_test.py's comparison
of what the copies' games say of a ball, a flag or a hill, and of where a
flag lies, has to find a copy that is wrong. Made-up lists take the place of
the copies', most with one thing wrong, and some with nothing wrong.

    python3 port/online/full_house_compare_test.py      # needs nothing, no time

A list is what full_house_test_objective.h writes: at each change the
clock, the game time, a number for what changed, and the value."""
import contextlib
import io
import os
import random
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import full_house_test as house                    # noqa: E402

END = 110000                                       # when every copy stopped looking, in milliseconds
CARRIER, OTHER_SCORE = 24, 1                       # the numbers for who carries the first thing, and the second player's score


def game():
    """A game with one ball and two players: each carries it in turn, and has
    a point for it a moment later."""
    notes, at, carrier, score = [(1000, CARRIER, -1), (1000, 0, 0), (1000, OTHER_SCORE, 0)], 1000, -1, [0, 0]
    while at < 100000:
        at += random.randrange(300, 4000)
        carrier = -1 if carrier >= 0 else random.randrange(2)
        notes.append((at, CARRIER, carrier))
        if carrier >= 0:
            score[carrier] += 1
            notes.append((at + 100, carrier, score[carrier]))
    return notes


def later(notes, milliseconds):
    return [(clock + milliseconds, key, value) for clock, key, value in notes]


def fits(notes):
    """The same list, 50 ms later, as a client has it."""
    return later(notes, 50)


CASES = (
    ("a client 50 ms behind", True, fits),
    ("a client 1.2 s behind", True, lambda notes: later(notes, 1200)),
    ("a client 4 s behind", False, lambda notes: later(notes, 4000)),
    ("a carrier the host never had", False,
     lambda notes: [(c, k, 3 if k == CARRIER and 30000 < c < 45000 else v) for c, k, v in fits(notes)]),
    ("a score that never came", False, lambda notes: [n for n in fits(notes) if not (n[1] == 0 and n[2] >= 3)]),
    ("a score 2 s before the host has it", False,
     lambda notes: [(c - 2000 if (k, v) == (0, 4) else c, k, v) for c, k, v in fits(notes)]),
    ("nothing new after the middle", False, lambda notes: [n for n in fits(notes) if n[0] < 50000]),
    ("the last change missing", False, lambda notes: fits(notes)[:-1]),
    ("a player the client knows nothing of", False, lambda notes: [n for n in fits(notes) if n[1] != OTHER_SCORE]),
)


def judged_right(good, change):
    """Whether the comparison says of the changed list what it should; what
    it printed."""
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        notes = game()
        for name, its in (("host", notes), ("client", change(notes))):
            with open(os.path.join(exchange, name + "-objective"), "w") as f:
                for clock, key, value in sorted(its) + [(END, -1, 0)]:
                    f.write("%d %d %d %d\n" % (clock, clock // 33, key, value))
        with contextlib.redirect_stdout(said):
            return house.same_objective(exchange, ["host", "client"], "ball") == good, said.getvalue()


def lying(moved=lambda clock, place: place, begin=1000, until=END, ground=1):
    """A flag's places, twice a second: it lies in one place, is carried
    away for five seconds, and lies in another."""
    rows = []
    for clock in range(begin, until, 500):
        if clock % 20000 < 15000:
            rows.append("%d 1 %.3f %.3f %.3f" % ((clock,) + tuple(moved(clock, (3.0 * (clock // 20000), 7.0, 1.0)))))
    return "\n".join(["%s %d" % (row, ground) for row in rows] + ["%d -1 0 0 0 0" % END]) + "\n"


def falling(clock, place):
    """The second place is on an edge: there the flag tips over and falls."""
    return place[:2] + (place[2] - (4.0 * (clock - 20000) / 1000 if 20000 <= clock < 40000 else 0),)


PLACES = (
    ("a flag 0.02 away", True, lying(lambda clock, place: (place[0] + 0.02,) + place[1:])),
    ("a flag that comes to rest a second later", True, lying(lambda clock, place: (place[0] - 2 * (clock % 20000 < 1000),) + place[1:])),
    ("a copy that joined the running game", True, lying(begin=45000)),
    ("a flag 2 away, once", False, lying(lambda clock, place: (place[0] + 2 * (40000 <= clock < 60000),) + place[1:])),
    ("a flag that never came to its second place", False, lying(lambda clock, place: (min(place[0], 3.0),) + place[1:])),
    ("no flag any more after the middle", False, lying(until=END // 2)),
    ("a flag that falls through the ground", False, lying(falling)),
)
PLACES_OVER_A_PIT = (
    ("a flag that falls from the edge of a pit", True, lying(falling, ground=0)),
    ("a flag 2 away over a pit", False, lying(lambda clock, place: (place[0] + 2 * (40000 <= clock < 60000),) + place[1:], ground=0)),
)


def places_judged_right(good, client, ground=1):
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        for name, text in (("host", lying(ground=ground)), ("client", client)):
            with open(os.path.join(exchange, name + "-lies"), "w") as f:
                f.write(text)
        with contextlib.redirect_stdout(said):
            return house.same_places(exchange, ["host", "client"]) == good, said.getvalue()


def main():
    random.seed(5)
    wrong = 0
    for name, good, client, ground in [case + (1,) for case in PLACES] + [case + (0,) for case in PLACES_OVER_A_PIT]:
        right, said = places_judged_right(good, client, ground)
        wrong += not right
        print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if good else "found wrong"))
        if not right:
            print(said)
    for name, good, change in CASES:
        right, said = judged_right(good, change)
        wrong += not right
        print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if good else "found wrong"))
        if not right:
            print(said)
    print("full house compare test: %s" % ("FAIL" if wrong else "pass"))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
