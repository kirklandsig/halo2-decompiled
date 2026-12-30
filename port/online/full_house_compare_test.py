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
import collections
import contextlib
import io
import os
import random
import sys
import tempfile
from functools import partial

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import full_house_compare as compare               # noqa: E402

END = 110000                                       # when every copy stopped looking, in milliseconds
TICK_MS = 33                                       # one tick of the simulated game clock
COPIES = ("host", "client", "client2")
CARRIER = compare.NOTE_CARRIER                     # who carries the first thing
FIRST_SCORE = compare.NOTE_PLAYER_SCORE
OTHER_SCORE = compare.NOTE_PLAYER_SCORE + 1
VEHICLE_SLOT = 7

# Ownership codes in full_house_test_jumps.h. Code 2 marks a move by the test.
JUMP_OTHERS, JUMP_OWN = 0, 1
JUMP_OTHERS_VEHICLE, JUMP_OWN_VEHICLE = 3, 4
TWO_MINUTES_TICKS = 2 * compare.TICKS_PER_MINUTE


def game():
    """A game with one ball and two players: either may take it each time, and has
    a point for it a moment later."""
    at, carrier, score = 1000, -1, [0, 0]
    notes = [(at, CARRIER, carrier), (at, FIRST_SCORE, 0), (at, OTHER_SCORE, 0)]
    while at < 100000:
        at += random.randrange(300, 4000)
        carrier = -1 if carrier >= 0 else random.randrange(2)
        notes.append((at, CARRIER, carrier))
        if carrier >= 0:
            score[carrier] += 1
            notes.append((at + 100, compare.NOTE_PLAYER_SCORE + carrier, score[carrier]))
    return notes


def later(notes, milliseconds):
    return [(clock + milliseconds, key, value) for clock, key, value in notes]


def fits(notes):
    """The same list, 50 ms later, as a client has it."""
    return later(notes, 50)


OBJECTIVES = (
    ("a client 50 ms behind", True, fits),
    ("a client 1.2 s behind", True, lambda notes: later(notes, 1200)),
    ("a client 4 s behind", False, lambda notes: later(notes, 4000)),
    ("a carrier the host never had", False,
     lambda notes: [(c, k, 3 if k == CARRIER and 30000 < c < 45000 else v) for c, k, v in fits(notes)]),
    ("a score that never came", False, lambda notes: [n for n in fits(notes) if not (n[1] == FIRST_SCORE and n[2] >= 3)]),
    ("a score 2 s before the host has it", False,
     lambda notes: [(c - 2000 if (k, v) == (FIRST_SCORE, 4) else c, k, v) for c, k, v in fits(notes)]),
    ("nothing new after the middle", False, lambda notes: [n for n in fits(notes) if n[0] < 50000]),
    ("the last change missing", False, lambda notes: fits(notes)[:-1]),
    ("a player the client knows nothing of", False, lambda notes: [n for n in fits(notes) if n[1] != OTHER_SCORE]),
)


def write_sample_header(exchange, name, own):
    """Write the two words own_players reads, a zero sample count and the local player mask."""
    with open(os.path.join(exchange, name + "-samples"), "wb") as f:
        f.write((0).to_bytes(compare.SAMPLE_WORD_BYTES, sys.byteorder) + own.to_bytes(compare.SAMPLE_WORD_BYTES, sys.byteorder))


def comparison_report(suffix, texts, compare_lists, masks=()):
    """Write each copy's list and optional local player mask, then return the verdict and printed report."""
    assert 2 <= len(texts) <= len(COPIES)
    assert not masks or len(masks) == len(texts)
    names = COPIES[:len(texts)]
    said = io.StringIO()
    with tempfile.TemporaryDirectory() as exchange:
        for name, text in zip(names, texts):
            with open(os.path.join(exchange, name + suffix), "w") as f:
                f.write(text)
        for name, mask in zip(names, masks):
            write_sample_header(exchange, name, mask)
        with contextlib.redirect_stdout(said):
            agreement = compare_lists(exchange, names)
    return agreement, said.getvalue()


def lists_judged_right(suffix, texts, compare_lists, expected_agreement, masks=()):
    """Return whether the verdict matched the expectation, along with the printed report."""
    agreement, report = comparison_report(suffix, texts, compare_lists, masks)
    return agreement == expected_agreement, report


def format_objective(notes):
    """Sort the changes and include the game tick and the final clock reading."""
    return "".join("%d %d %d %d\n" % (clock, clock // TICK_MS, key, value)
                   for clock, key, value in sorted(notes) + [(END, -1, 0)])


def objective_judged_right(expected_agreement, change):
    """Compare the host's objective list with a copy that CHANGE makes of it.
    Return whether the verdict was EXPECTED_AGREEMENT, and the printed report."""
    notes = game()
    client = change(notes)
    return lists_judged_right("-objective", (format_objective(notes), format_objective(client)),
                              partial(compare.same_objective, kind="ball"), expected_agreement)


def lying(moved=lambda clock, place: place, begin=1000, until=END, ground=1):
    """A flag's places, twice a second: it lies in one place, is carried
    away for five seconds, and lies in another."""
    rows = []
    for clock in range(begin, until, 500):
        if clock % 20000 < 15000:
            rows.append("%d 1 %.3f %.3f %.3f" % ((clock,) + tuple(moved(clock, (3.0 * (clock // 20000), 7.0, 1.0)))))
    return "\n".join(["%s %d" % (row, ground) for row in rows] + ["%d -1 0 0 0 0" % END]) + "\n"


def falling(clock, place):
    """The flag falls straight down at its second stop."""
    return place[:2] + (place[2] - (4.0 * (clock - 20000) / 1000 if 20000 <= clock < 40000 else 0),)


def displace_flag(clock, place):
    """Move the flag two units along the x axis during its third stop."""
    if 40000 <= clock < 60000:
        return (place[0] + 2,) + place[1:]
    return place


PLACES = (
    ("a flag 0.02 away", True, lying(lambda clock, place: (place[0] + 0.02,) + place[1:])),
    ("a flag that comes to rest a second later", True, lying(lambda clock, place: (place[0] - 2 * (clock % 20000 < 1000),) + place[1:])),
    ("a copy that joined the running game", True, lying(begin=45000)),
    ("a flag 2 away, once", False, lying(displace_flag)),
    ("a flag that never came to its third place", False, lying(lambda clock, place: (min(place[0], 3.0),) + place[1:])),
    ("no flag any more after the middle", False, lying(until=END // 2)),
    ("a flag that falls through the ground", False, lying(falling)),
)
PLACES_OVER_A_PIT = (
    ("a flag that falls from the edge of a pit", True, lying(falling, ground=0)),
    ("a flag 2 away over a pit", False, lying(displace_flag, ground=0)),
)


def places_judged_right(expected_agreement, client, ground=1):
    return lists_judged_right("-lies", (lying(ground=ground), client), compare.same_places, expected_agreement)


def world(vehicle=lambda clock, place: place, wheel=lambda clock, turn: turn, vehicles=lambda clock: True, crate=lambda clock: 0.0,
          rolls=lambda clock: 0.0, grenade=(30000, 30000), rim=0, fallen=0):
    """Return a copy's list of the map's own things, twice a second: a vehicle
    that a grenade moves in the middle of the game, a wheel that turns round in
    three seconds, 40 weapons, and a crate that a second round brings.

    VEHICLE changes the vehicle's place and WHEEL the wheel's turn, from 0 to 1.
    VEHICLES says whether the vehicle is there. CRATE is how far the crate has
    sunk, and ROLLS how far it has rolled along the x axis. GRENADE is from when
    to when a loose grenade lies on the map. RIM is 1 if the crate has no ground
    under it. FALLEN is how many weapons fall through the floor."""
    rows = []
    for clock in range(1000, END, 500):
        if vehicles(clock):
            place = vehicle(clock, (4.0 if clock < 50000 else 6.0, 2.0, 1.0))
            rows.append("%d %d %d %.3f %.3f %.3f 1" % (clock, VEHICLE_SLOT, compare.OBJECT_VEHICLE, *place))
        rows.append("%d 8 %d %.3f %.3f 0 1" % (clock, compare.OBJECT_MACHINE, 1.0, wheel(clock, clock % 3000 / 3000)))
        for i in range(40):
            height = -(clock - 25000) / 100 if i < fallen and clock > 25000 else 0.0
            rows.append("%d %d %d %.3f 5.000 %.3f 1" % (clock, 100 + i, compare.OBJECT_WEAPON, i, height))
        if grenade[0] <= clock < grenade[1]:
            rows.append("%d 10 %d 9.000 9.000 1.000 1" % (clock, compare.OBJECT_EQUIPMENT))
        if clock >= 60000:
            rows.append("%d 9 %d %.3f 1.000 %.3f %d" % (clock, compare.OBJECT_CRATE, 1.0 + rolls(clock), 3.0 - crate(clock), not rim))
    return "\n".join(rows + ["%d -1 0 0 0 0 0" % END]) + "\n"


def falls(clock):
    """How far a crate has fallen that tipped over at 70 seconds."""
    return 5.0 * ((clock - 70000) / 1000) ** 2 if clock > 70000 else 0.0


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


def world_judged_right(expected_agreement, client, host=world()):
    return lists_judged_right("-world", (host, client), compare.same_world, expected_agreement)


def meetings(change=lambda name, number, row: row):
    """Six meetings of the host's player 0 and the client's player 1 as both
    copies and a third one saw them, the clients seeing hits and deaths 90 ms later;
    each row as change makes it."""
    text = {name: "" for name in COPIES}
    for number in range(1, 7):
        fires, at = number % 2, 10000 * number
        for name, late in zip(COPIES, (0, 90, 90)):
            shot = at + (0 if name == ("host", "client")[fires] else 90)
            row = dict(shooter=fires, victim=1 - fires, runs=0, at=at, shot=shot, hurt=at + 150 + late,
                       dead=at + 1900 + late, rounds=20, hurts=12, apart=2.5, sees=1, mouse=0, scope=0)
            row = change(name, number, row)
            if row:
                text[name] += "%d " % number + " ".join(str(row[field]) for field in compare.MEETING) + "\n"
    return text


def nobody_hit(row):
    return dict(row, hurt=0, dead=0, rounds=20, hurts=0)


def without_a_hit(which):
    return lambda name, number, row: nobody_hit(row) if name == which and number == 3 else row


def looks_on(rounds):
    """The third copy shows so many of the 20 rounds."""
    return meetings(lambda name, number, row: dict(row, rounds=rounds) if name == "client2" else row)


def aimed_beside(hits, scope=0):
    """The client's player aims beside the other with the mouse, and the host's
    with a gamepad: the game's help brings the gamepad's shots to the other. So many
    of the mouse's 20 rounds hit all the same. Both look through a scope, or not."""
    def change(name, number, row):
        if row["shooter"] == 0:
            return dict(row, scope=scope)
        return dict(row, hurt=row["hurt"] if hits else 0, dead=0, hurts=hits, mouse=int(name == "client"), scope=scope)
    return meetings(change)


MEETINGS = (
    ("both saw every hit and death", True, meetings()),
    ("a hit that the client never saw", False, meetings(without_a_hit("client"))),
    ("a hit that never counted on the host", False, meetings(without_a_hit("host"))),
    ("a death the client never saw", False, meetings(lambda name, number, row: dict(row, dead=0) if name == "client" and number == 2 else row)),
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


def meetings_judged_right(expected_agreement, text, way="start"):
    texts = [text[name] for name in COPIES]
    masks = [1 << member for member in range(len(COPIES))]
    return lists_judged_right("-hits", texts, partial(compare.same_hits, far=[], way=way), expected_agreement, masks)


def jump_report(host, client):
    """Write both jump lists and return the verdict and printed counts for two local player masks."""
    return comparison_report("-jumps", (host, client), compare.same_jumps, masks=(1, 2))


def jumps_counted_right():
    """Return whether the jump counts are correct, along with the printed report.
    Both copies see the host's player 0 teleport. Only the client sees a second
    jump. The client should count one jump by another player. The other three
    counts should be zero."""
    teleport = "%d 0 %d 9.00 0 0 0 9 0 0\n"
    extra = "50000 0 %d 1.40 0 0 0 1.4 0 0\n" % JUMP_OTHERS
    counts = "0 -1 %d %d 0 0 0 0 0 0\n" % (TWO_MINUTES_TICKS, TWO_MINUTES_TICKS)
    agreement, told = jump_report(teleport % (20000, JUMP_OWN) + counts, teleport % (20100, JUMP_OTHERS) + extra + counts)
    return (agreement and told.count(" jumped on its screen 0 times") == 3
            and "client: others' players jumped on its screen 1 times" in told), told


def hops_counted_right():
    """Return whether the vehicle jump counts are correct, along with the printed report.
    Both copies see the host's player 0 bump the vehicle into something.
    Only the client sees it stop for a tick and catch up on the next tick.
    The client should count those three records as one jump of 0.60, the
    largest change. The host should count no jumps by its own vehicles."""
    bump = "%d 0 %d 0.40 0 0 0 0 0 0\n"
    slip = "".join("%d 0 %d %s 5 0 0 5 0 0\n" % (50000 + TICK_MS * i, JUMP_OTHERS_VEHICLE, step)
                   for i, step in enumerate(("0.30", "0.60", "0.30")))
    counts = "0 -1 0 0 %d %d 0 0 0 0\n"
    host = bump % (20000, JUMP_OWN_VEHICLE) + counts % (0, TWO_MINUTES_TICKS)
    client = bump % (20100, JUMP_OTHERS_VEHICLE) + slip + counts % (TWO_MINUTES_TICKS, 0)
    agreement, told = jump_report(host, client)
    return agreement and "host: its own vehicles jumped on its screen 0 times" in told and \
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


def format_rides(notes):
    """A copy's list: player 0 rides in no vehicle, then each change of the vehicle between upright (0) and on its roof
    (1), then the end of the trial."""
    key = compare.BOARD_VEHICLE + VEHICLE_SLOT
    changes = "".join("%d 0 %d %d\n" % (clock, key, value) for clock, value in notes)
    return "0 0 0 -1\n" + changes + "50000 0 -1 0\n"


def roofs_judged_right(expected_agreement, client):
    host = ((0, 0), (10000, 1), (12500, 0), (30000, 1), (32500, 0))
    return lists_judged_right("-rides", (format_rides(host), format_rides(client)),
                              partial(compare.same_objective, kind="", what="-rides"), expected_agreement)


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
    ("another color on one copy", False, looks(lambda clock, key, value: (clock, key, 12 if key == compare.NAME else value))),
    ("no emblem on a body", False, looks(lambda clock, key, value: (clock, key, -1 if key == compare.EMBLEM else value))),
    ("a second weapon that one copy never shows", False,
     looks(lambda clock, key, value: None if key == compare.SECOND_WEAPON and value > 0 else (clock, key, value))),
    ("a camouflaged player whom one copy still sees", False,
     looks(lambda clock, key, value: None if key == compare.CAMOUFLAGE and value == 1 else (clock, key, value))),
    ("an overshield that ends 5 s late", False,
     looks(lambda clock, key, value: (clock + 5000 * (key > len(compare.LOOKS) and clock == 50000), key, value))),
    ("a player whom one copy lacks", False, looks(lambda clock, key, value: (clock, key, value) if key < len(compare.LOOKS) else None)),
)


def format_looks(notes):
    """Write appearance changes in clock order, followed by the end marker."""
    return "".join("%d 0 %d %d\n" % note for note in sorted(notes) + [(END, -1, 0)])


def looks_judged_right(expected_agreement, client):
    host = format_looks(looks())
    return lists_judged_right("-looks", (host, host, format_looks(client)),
                              partial(compare.same_looks, finds=True), expected_agreement)


# The comparison matches whole records. These subtypes stand for two distinct
# announcements in this fixture only. The field order follows words_end.
TEST_KILL, TEST_NEW_LEADER = 1, 7
Announcement = collections.namedtuple("Announcement", "type subtype recipient_player_index cause_player_index cause_team "
                                      "effect_player_index effect_team display_count territory_index")


def announcement(subtype, cause, effect=-1):
    """Build a broadcast announcement for this test's players without teams."""
    return Announcement(type=0, subtype=subtype, recipient_player_index=-1, cause_player_index=cause, cause_team=-1,
                        effect_player_index=effect, effect_team=-1, display_count=0, territory_index=-1)


def words(change=lambda clock, word: [(clock, word)]):
    """A copy's announcements: four kills, the last two the same, and a new leader."""
    host = [(20000, announcement(TEST_KILL, 0, 3)), (40000, announcement(TEST_KILL, 2, 1)),
            (60000, announcement(TEST_KILL, 3, 0)), (75000, announcement(TEST_KILL, 3, 0)),
            (75000, announcement(TEST_NEW_LEADER, 3))]
    return [line for clock, word in host for line in change(clock, word)]


WORDS = (
    ("announcements 0.1 s later", True, words(lambda clock, word: [(clock + 100, word)])),
    ("one that came at the third try", True, words(lambda clock, word: [(clock + 3000 * (clock == 40000), word)])),
    ("a kill that one copy never heard of", False, words(lambda clock, word: [(clock, word)] * (clock != 40000))),
    ("a kill told twice", False, words(lambda clock, word: [(clock, word)] * (1 + (clock == 60000)))),
    ("a kill by somebody else", False, words(lambda clock, word: [(clock, word._replace(cause_player_index=2) if clock == 20000 else word)])),
)


def format_words(lines):
    """Write the announcements in delivery order. The last line has the clocks when the copy began and stopped looking."""
    return "".join(" ".join(map(str, (clock,) + word)) + "\n" for clock, word in lines) + "1000 %d\n" % END


def words_judged_right(expected_agreement, client):
    host = format_words(words())
    return lists_judged_right("-words", (host, host, format_words(client)), compare.same_words, expected_agreement)


def report_case(name, expected_agreement, result):
    """Print the expected verdict and any failure diagnostics. Return the number of failures to add."""
    right, said = result
    print("%-6s  %s: %s" % ("ok" if right else "FAILED", name, "agrees" if expected_agreement else "found wrong"))
    if not right:
        print(said)
    return int(not right)


def main():
    random.seed(5)
    wrong = 0
    for cases, ground in ((PLACES, 1), (PLACES_OVER_A_PIT, 0)):
        for name, expected_agreement, client in cases:
            wrong += report_case(name, expected_agreement, places_judged_right(expected_agreement, client, ground))
    for name, expected_agreement, *lists in WORLDS:
        wrong += report_case(name, expected_agreement, world_judged_right(expected_agreement, *lists))
    for name, expected_agreement, text, *way in MEETINGS:
        wrong += report_case(name, expected_agreement, meetings_judged_right(expected_agreement, text, *way))
    wrong += report_case("a player who jumps on one screen alone", True, jumps_counted_right())
    wrong += report_case("a vehicle that slips a tick on one screen alone", True, hops_counted_right())
    for cases, judge in ((ROOFS, roofs_judged_right), (LOOKS, looks_judged_right),
                         (WORDS, words_judged_right), (OBJECTIVES, objective_judged_right)):
        for name, expected_agreement, client in cases:
            wrong += report_case(name, expected_agreement, judge(expected_agreement, client))
    print("full house compare test: %s" % ("FAIL" if wrong else "pass"))
    return 1 if wrong else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
