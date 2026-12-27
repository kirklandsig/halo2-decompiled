#!/usr/bin/env python3
"""Test whether full_house_compare.py detects disagreements between copies of
a game. The tests cover the ball, scores, flags, vehicles, machines, hits,
player appearance and announcements. They also check how the script counts
players and vehicles that jump on one screen alone.

Start at main. Each table gives a case, the expected verdict and the data
or function that produces the case. Most made-up lists have one thing
wrong. Some agree with the host.

    python3 port/online/full_house_compare_test.py      # needs nothing, no time

An objective list is what full_house_test_objective.h writes: at each change the
clock, the game time, a number for what changed, and the value."""
import contextlib
import io
import os
import random
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import full_house_compare as compare               # noqa: E402

END = 110000                                       # when every copy stopped looking, in milliseconds
COPIES = ("host", "client", "client2")
CARRIER, OTHER_SCORE = 24, 1                       # the numbers for who carries the first thing, and the second player's score


def game():
    """A game with one ball and two players: either may take it each time, and has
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
            return compare.same_objective(exchange, ["host", "client"], "ball") == good, said.getvalue()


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
    ("a flag that never came to its third place", False, lying(lambda clock, place: (min(place[0], 3.0),) + place[1:])),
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
            return compare.same_places(exchange, ["host", "client"]) == good, said.getvalue()


def world(vehicle=lambda clock, place: place, wheel=lambda clock, turn: turn, vehicles=lambda clock: True, crate=lambda clock: 0.0,
          rolls=lambda clock: 0.0, grenade=(30000, 30000), rim=0, fallen=0):
    """The map's own things, twice a second: a vehicle that a grenade moves in
    the middle of the game, a wheel that turns round in three seconds, and a
    crate that a second round brings."""
    rows = []
    for clock in range(1000, END, 500):
        if vehicles(clock):
            rows.append("%d 7 1 %.3f %.3f %.3f 1" % ((clock,) + tuple(vehicle(clock, (4.0 if clock < 50000 else 6.0, 2.0, 1.0)))))
        rows.append("%d 8 7 %.3f %.3f 0 1" % (clock, 1.0, wheel(clock, clock % 3000 / 3000)))
        for i in range(40):
            rows.append("%d %d 2 %.3f 5.000 %.3f 1" % (clock, 100 + i, i, 0.0 - (i < fallen and clock > 25000) * (clock - 25000) / 100))
        if grenade[0] <= clock < grenade[1]:
            rows.append("%d 10 3 9.000 9.000 1.000 1" % clock)
        if clock >= 60000:
            rows.append("%d 9 11 %.3f 1.000 %.3f %d" % (clock, 1.0 + rolls(clock), 3.0 - crate(clock), not rim))
    return "\n".join(rows + ["%d -1 0 0 0 0 0" % END]) + "\n"


def falls(clock):
    """How far a crate has fallen that tipped over at 70 seconds."""
    return max(0.0, 5.0 * ((clock - 70000) / 1000) ** 2) if clock > 70000 else 0.0


def gate(clock):
    """A gate that opens in 0.9 seconds, beginning between two looks."""
    return min(1.0, max(0.0, (clock - 40300) / 900))


WORLDS = (
    ("a vehicle 0.1 away and a wheel 0.4 s behind", True, world(lambda clock, place: (place[0] + 0.1,) + place[1:],
                                                                lambda clock, turn: (clock - 400) % 3000 / 3000)),
    ("a vehicle 2 away for ten seconds", False, world(lambda clock, place: (place[0] + 2 * (20000 <= clock < 30000),) + place[1:])),
    ("a vehicle that the grenade never moved", False, world(lambda clock, place: (4.0,) + place[1:])),
    ("a vehicle that is gone", False, world(vehicles=lambda clock: clock < 70000)),
    ("a vehicle that the host took away", False, world(), world(vehicles=lambda clock: clock < 70000)),
    ("a grenade taken as it was dropped", True, world(grenade=(30000, 30600))),
    ("a grenade that the host has not", False, world(grenade=(30000, 34000))),
    ("a grenade the client has not", False, world(), world(grenade=(30000, 40000))),
    ("a crate that sank as its round began", True, world(crate=lambda clock: 1.0)),
    ("a crate that sank 3", False, world(crate=lambda clock: 3.0)),
    ("a crate that falls from the rim of a pit", True, world(crate=falls), world(rim=1)),
    ("a crate that rolls on down a slope", True, world(rolls=lambda clock: max(0, clock - 80000) / 4000, crate=lambda clock: max(0, clock - 80000) / 9000)),
    ("a crate that rolls to a rim and falls deep", True, world(rolls=lambda clock: min(3.0, max(0, clock - 80000) / 600),
                                                               crate=lambda clock: max(0, clock - 80000) ** 2 * 1.2e-6)),
    ("a crate that fell from the rim between two looks", True, world(crate=lambda clock: 3.0 * (clock >= 70000)), world(rim=1)),
    ("two weapons of 40 that fell through the floor", True, world(fallen=2)),
    ("ten weapons of 40 that fell through the floor", False, world(fallen=10)),
    ("a crate that was never where it is", False, world(rolls=lambda clock: 2.0)),
    ("a crate that falls through the ground", False, world(crate=falls), world()),
    ("a crate that moves by itself", False, world(crate=lambda clock: 0.8 + 0.6 * (clock // 500 % 2))),
    ("a gate that opens 0.3 s later", True, world(wheel=lambda clock, turn: gate(clock - 300)), world(wheel=lambda clock, turn: gate(clock))),
    ("a gate that opens 1.5 s later", False, world(wheel=lambda clock, turn: gate(clock - 1500)), world(wheel=lambda clock, turn: gate(clock))),
    ("a gate that opens half way", False, world(wheel=lambda clock, turn: gate(clock) / 2), world(wheel=lambda clock, turn: gate(clock))),
    ("a gate that never opens", False, world(wheel=lambda clock, turn: 0.0), world(wheel=lambda clock, turn: gate(clock))),
    ("a wheel that stands still", False, world(wheel=lambda clock, turn: 0.3)),
    ("a wheel 0.8 s behind", False, world(wheel=lambda clock, turn: (clock - 800) % 3000 / 3000)),
    ("a wheel half a turn ahead", False, world(wheel=lambda clock, turn: (turn + 0.5) % 1)),
)


def world_judged_right(good, client, host=world()):
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        for name, text in (("host", host), ("client", client)):
            with open(os.path.join(exchange, name + "-world"), "w") as f:
                f.write(text)
        with contextlib.redirect_stdout(said):
            return compare.same_world(exchange, ["host", "client"]) == good, said.getvalue()


def meetings(change=lambda name, number, row: row):
    """Six meetings of the host's player 0 and the client's player 1 as both
    copies and a third one saw them, the clients seeing hits and deaths 90 ms later;
    each row as change makes it."""
    text = {name: "" for name in COPIES}
    for number in range(1, 7):
        fires, at = number % 2, 10000 * number
        for name, late in zip(COPIES, (0, 90, 90)):
            shot = at + (0 if name == ("host", "client")[fires] else 90)
            row = [fires, 1 - fires, 0, at, shot, at + 150 + late, at + 1900 + late, 20, 12, 2.5, 1, 0, 0]
            row = change(name, number, row)
            text[name] += " ".join(map(str, [number] + row)) + "\n" if row else ""
    return text


def nobody_hit(row):
    return row[:5] + [0, 0, 20, 0] + row[9:]


def without_a_hit(which):
    return lambda name, number, row: nobody_hit(row) if name == which and number == 3 else row


def looks_on(rounds):
    """The third copy shows so many of the 20 rounds."""
    return meetings(lambda name, number, row: row[:7] + [rounds] + row[8:] if name == "client2" else row)


def aimed_beside(hits, scope=0):
    """The client's player aims beside the other with the mouse, and the host's
    with a gamepad: the game's help brings the gamepad's shots to the other. So many
    of the mouse's 20 rounds hit all the same. Both look through a scope, or not."""
    def change(name, number, row):
        if row[0] == 0:
            return row[:-1] + [scope]
        return row[:5] + [row[5] if hits else 0, 0, 20, hits, 2.5, 1, int(name == "client"), scope]
    return meetings(change)


MEETINGS = (
    ("both saw every hit and death", True, meetings()),
    ("a hit that the client never saw", False, meetings(without_a_hit("client"))),
    ("a hit that never counted on the host", False, meetings(without_a_hit("host"))),
    ("a death the client never saw", False, meetings(lambda name, number, row: row[:6] + [0] + row[7:] if name == "client" and number == 2 else row)),
    ("a meeting the client heard of too late", True, meetings(lambda name, number, row: None if name == "client" and number == 4 else row)),
    ("nobody hit in any", False, meetings(lambda name, number, row: nobody_hit(row))),
    ("a copy that looks on and shows nine rounds of ten", True, looks_on(18)),
    ("one that shows every other round", False, looks_on(10)),
    ("one that shows none", False, looks_on(0)),
    ("shots beside that hit by a gamepad and miss by the mouse", True, aimed_beside(0), "beside"),
    ("one round of the mouse's that hit by the rifle's spread", True, aimed_beside(1), "beside"),
    ("the mouse's shots beside that were bent", False, aimed_beside(11), "beside"),
    ("the same through a scope", False, aimed_beside(11, scope=1), "scope"),
    ("nobody found the scope", False, aimed_beside(0), "scope"),
    ("the mouse's needles, which fly after the other", True, aimed_beside(20), "needles"),
    ("the mouse's needles that flew straight on", False, aimed_beside(0), "needles"),
)


def meetings_judged_right(good, text, way="start"):
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        for member, name in enumerate(COPIES):
            with open(os.path.join(exchange, name + "-hits"), "w") as f:
                f.write(text[name])
            with open(os.path.join(exchange, name + "-samples"), "wb") as f:
                f.write((0).to_bytes(4, sys.byteorder) + (1 << member).to_bytes(4, sys.byteorder))
        with contextlib.redirect_stdout(said):
            return compare.same_hits(exchange, COPIES, [], way=way) == good, said.getvalue()


def jumps_counted_right():
    """Of the host's player 0 the client saw a teleporter's jump, which the
    host has too, and one that nobody else has: one jump is to be told."""
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        for name, own, extra in (("host", 1, ""), ("client", 2, "50000 0 0 1.40 0 0 0 1.4 0 0\n")):
            with open(os.path.join(exchange, name + "-samples"), "wb") as f:
                f.write((0).to_bytes(4, sys.byteorder) + own.to_bytes(4, sys.byteorder))
            with open(os.path.join(exchange, name + "-jumps"), "w") as f:
                f.write("%d 0 %d 9.00 0 0 0 9 0 0\n%s0 -1 3600 3600 0 0 0 0 0 0\n" % (20000 if own == 1 else 20100, own == 1, extra))
        with contextlib.redirect_stdout(said):
            good = compare.same_jumps(exchange, ["host", "client"])
    told = said.getvalue()
    return good and told.count(" jumped on its screen 0 times") == 3 and "client: others' players jumped on its screen 1 times" in told, told


def hops_counted_right():
    """The host's player 0 drives. Its vehicle bumps into something, which
    both see; and on the client's screen alone it stops for a tick and makes up
    for it in the next, three lines of one hop. One is to be told."""
    said, bump = io.StringIO(), "%d 0 %d 0.40 0 0 0 0 0 0\n"
    slip = "".join("%d 0 3 %s 5 0 0 5 0 0\n" % (50000 + 33 * i, step) for i, step in enumerate(("0.30", "0.60", "0.30")))
    with tempfile.TemporaryDirectory() as exchange:
        for name, own, text in (("host", 1, bump % (20000, 4)), ("client", 2, bump % (20100, 3) + slip)):
            with open(os.path.join(exchange, name + "-samples"), "wb") as f:
                f.write((0).to_bytes(4, sys.byteorder) + own.to_bytes(4, sys.byteorder))
            with open(os.path.join(exchange, name + "-jumps"), "w") as f:
                f.write(text + "0 -1 0 0 %d %d 0 0 0 0\n" % ((0, 3600) if own == 1 else (3600, 0)))
        with contextlib.redirect_stdout(said):
            good = compare.same_jumps(exchange, ["host", "client"])
    told = said.getvalue()
    return good and "host: its own vehicles jumped on its screen 0 times" in told and \
        "client: others' vehicles jumped on its screen 1 times in 2 minutes of driving: 0 of less than 0.5, 1 of 0.5 to 1" in told, told


# a vehicle that lies on its roof on the host for 2.5 seconds, twice: what a client shows of it, and whether that is right
ROOFS = (
    ("a vehicle turned over", True, ((0, 0), (10100, 1), (12600, 0), (30100, 1), (32600, 0))),
    ("one that a client's physics has over early, and the host's word puts back", True,
     ((0, 0), (10100, 1), (11000, 0), (11700, 1), (12600, 0), (30100, 1), (32600, 0))),
    ("one whose first time on its roof the client never showed", False, ((0, 0), (30100, 1), (32600, 0))),
    ("one that the client never sees upright again", False, ((0, 0), (10100, 1))),
    ("one that lies on the client alone", False, ((0, 0), (10100, 1), (12600, 0), (20000, 1), (24000, 0), (30100, 1), (32600, 0))),
)


def roofs_judged_right(good, client):
    host = ((0, 0), (10000, 1), (12500, 0), (30000, 1), (32500, 0))
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        for name, notes in (("host", host), ("client", client)):
            with open(os.path.join(exchange, name + "-rides"), "w") as f:
                f.write("0 0 0 -1\n" + "".join("%d 0 107 %d\n" % note for note in notes) + "50000 0 -1 0\n")
        with contextlib.redirect_stdout(said):
            return compare.same_objective(exchange, ["host", "client"], "", "", "-rides") == good, said.getvalue()


def looks(change=lambda clock, key, value: (clock, key, value)):
    """A copy's list of two players' looks: the first takes a second weapon, is
    camouflaged and dies; the second has an overshield. CHANGE: what else this
    copy has for a line, or None when it lacks it."""
    first, second = 0, len(compare.LOOKS)
    notes = [(1000, player + key, value) for player, name in ((first, 11), (second, 22)) for key, value in enumerate((name, name * 2, 7, -1, 0, 0))]
    notes += [(20000, first + compare.SECOND_WEAPON, 7), (30000, first + compare.CAMOUFLAGE, 1), (32000, second + compare.OVERSHIELD, 1),
              (50000, second + compare.OVERSHIELD, 0)]
    notes += [(60000, first + key, -1) for key in range(compare.EMBLEM, len(compare.LOOKS))]
    return [line for line in (change(*note) for note in notes) if line]


LOOKS = (
    ("everybody looks the same 0.3 s later", True, looks(lambda clock, key, value: (clock + 300, key, value))),
    ("another colour on one copy", False, looks(lambda clock, key, value: (clock, key, 12 if key == compare.NAME else value))),
    ("no emblem on a body", False, looks(lambda clock, key, value: (clock, key, -1 if key == compare.EMBLEM else value))),
    ("a second weapon that one copy never shows", False,
     looks(lambda clock, key, value: None if key == compare.SECOND_WEAPON and value > 0 else (clock, key, value))),
    ("a camouflaged player whom one copy still sees", False,
     looks(lambda clock, key, value: None if key == compare.CAMOUFLAGE and value == 1 else (clock, key, value))),
    ("an overshield that ends 5 s late", False,
     looks(lambda clock, key, value: (clock + 5000 * (key > len(compare.LOOKS) and clock == 50000), key, value))),
    ("a player whom one copy lacks", False, looks(lambda clock, key, value: (clock, key, value) if key < len(compare.LOOKS) else None)),
)


def looks_judged_right(good, client):
    with tempfile.TemporaryDirectory() as folder:
        for name, notes in zip(COPIES, (looks(), looks(), client)):
            with open(os.path.join(folder, name + "-looks"), "w") as f:
                f.writelines("%d 0 %d %d\n" % note for note in sorted(notes) + [(END, -1, 0)])
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            right = compare.same_looks(folder, COPIES, finds=True) == good
        return right, said.getvalue()


def words(change=lambda clock, word: [(clock, word)]):
    """A copy's announcements: four kills, the last two the same, and a new leader."""
    kills = [(20000, (1, 0, 3)), (40000, (1, 2, 1)), (60000, (1, 3, 0)), (75000, (1, 3, 0)), (75000, (7, 3, -1))]
    host = [(clock, (0, subtype, -1, cause, -1, effect, -1, 0, -1)) for clock, (subtype, cause, effect) in kills]
    return [line for clock, word in host for line in change(clock, word)]


WORDS = (
    ("announcements 0.1 s later", True, words(lambda clock, word: [(clock + 100, word)])),
    ("one that came at the third try", True, words(lambda clock, word: [(clock + 3000 * (clock == 40000), word)])),
    ("a kill that one copy never heard of", False, words(lambda clock, word: [(clock, word)] * (clock != 40000))),
    ("a kill told twice", False, words(lambda clock, word: [(clock, word)] * (1 + (clock == 60000)))),
    ("a kill by somebody else", False, words(lambda clock, word: [(clock, word[:3] + (2,) + word[4:] if clock == 20000 else word)])),
)


def words_judged_right(good, client):
    with tempfile.TemporaryDirectory() as folder:
        for name, lines in zip(COPIES, (words(), words(), client)):
            with open(os.path.join(folder, name + "-words"), "w") as f:
                f.writelines(" ".join(map(str, (clock,) + word)) + "\n" for clock, word in lines)
                f.write("1000 %d\n" % END)
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            right = compare.same_words(folder, COPIES) == good
        return right, said.getvalue()


def main():
    random.seed(5)
    wrong = 0
    for name, good, client, ground in [case + (1,) for case in PLACES] + [case + (0,) for case in PLACES_OVER_A_PIT]:
        right, said = places_judged_right(good, client, ground)
        wrong += not right
        print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if good else "found wrong"))
        if not right:
            print(said)
    for name, good, *lists in WORLDS:
        right, said = world_judged_right(good, *lists)
        wrong += not right
        print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if good else "found wrong"))
        if not right:
            print(said)
    for name, good, text, *way in MEETINGS + (("a player who jumps on one screen alone", True, jumps_counted_right),
                                             ("a vehicle that slips a tick on one screen alone", True, hops_counted_right)):
        right, said = text() if callable(text) else meetings_judged_right(good, text, *way)
        wrong += not right
        print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if good else "found wrong"))
        if not right:
            print(said)
    for name, good, client in ROOFS:
        right, said = roofs_judged_right(good, client)
        wrong += not right
        print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if good else "found wrong"))
        if not right:
            print(said)
    for name, good, client, judged in [case + (looks_judged_right,) for case in LOOKS] + [case + (words_judged_right,) for case in WORDS]:
        right, said = judged(good, client)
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
