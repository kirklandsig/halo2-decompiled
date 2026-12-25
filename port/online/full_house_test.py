#!/usr/bin/env python3
r"""port/online/full_house_test.py: a full system link game: up to 16
players on 2 to 16 copies of the game, and somebody who leaves.

    python3 port/online/full_house_test.py --drive-d DIR --reuse                       # four copies, 16 players, 3 minutes
    python3 port/online/full_house_test.py --drive-d DIR --reuse --time-limit 480      # the game's own 8 minutes
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene client-leaves # in the game, and comes back
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene host-leaves   # in the game
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene lobby         # the host leaves in the lobby
    python3 port/online/full_house_test.py --drive-d DIR --reuse --scene sleeps        # a client's PC sleeps for a minute in the game
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 16 --players 1
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 2 --players 1
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 16 --players 1 --voice --windows 4
    python3 port/online/full_house_test.py --drive-d DIR --reuse --windows host        # a Windows program leads
    python3 port/online/full_house_test.py --drive-d DIR --reuse --type flag           # or ball, juggernaut, hill, bomb, territories
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --one-pc  # four copies on one PC
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --map every --time-limit 75 --type flag --then hill,ball
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --copies 8 --houses 2 --voice
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --time-limit 90 --hits --delay 90 --loss 1 --far client3
    python3 port/online/full_house_test.py --drive-d DIR --reuse --players 2 --time-limit 120 --map NAME --drive
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 3 --players 2 --time-limit 90 --voice --mute
    python3 port/online/full_house_test.py --drive-d DIR --reuse --copies 3 --players 1 --scene joins \
        --map-seconds 180 --delay 150 --loss 10      # no game: each client joins the lobby and leaves it, again and again

The program is full_house_test.cpp (its head says what each copy does);
the copies run as poor_network_test.py's do, each in a network of its own
with that file's relay between them, which delays and loses nothing unless
asked to (--delay, --loss, --swap). It passes when every check of every
copy passes, no copy's transport stopped, and every copy that saw the game
to its end shows the same results: each player's identifier, name, score,
place, numbers, medals, and whom it killed how often. (In the scene in which a PC sleeps its
transport may stop and start.) It also says what each copy sent a second
in the map, how fast each copy's game ran, how far the copies had the
players from where the host had them, and the most memory each copy held.

With --voice the first player of every copy has the scripted headset: in
the lobby they talk one after another and then all at once, in the map two
at a time while everybody plays, and each copy counts what it hears. In a
game of teams (--type) every second turn in the map is by radio. With
--loss a turn may lack what that network takes away (frames_lost).

With --type the game is of another kind than slayer. The host puts players
where the kind wants one (full_house_test_objective.h), and each copy writes
down what its own game says of it: the scores, who carries the ball, a flag
or the bomb, the hill and who is on it, who holds a territory, who the
juggernaut is. Each other copy's list has to say at every moment what the
leader's said within the last LATE seconds, also after somebody left, or
joined the running game, and a ball, a flag or a bomb that lies still has to
lie within PLACE of where the leader has it. Flags, bombs and territories are
played by two teams, on the first map of the game's own tables unless --map
names one. "flag:2" is the second ready-made flag game of the game's own
menu (it has 9 of slayer, 6 ball, 5 juggernaut, 5 hill, 4 flag, 5 bomb and 5
territories); those may be of teams or not, and go in rounds of --time-limit
each: three, where the game would go on until somebody has won three.

With --then the same people play on: a game of each kind it names, one after
another, each judged as the first. --map can name a map for each game, and
"every" takes all the multiplayer maps there; the shorter of the two lists goes
round. Each copy also writes down where it has the map's own vehicles and
crates and how far its machines have moved (full_house_test_world.h).

With --houses 2 half of the copies play a session of their own beside the
others', on the same network: every client has to find both on its list and
join its own, and no session may hear or see anything of the other.

With --lacks the last client's folder has no file of the first map: the lobby
has to say so on every copy and start nothing, and all play on the next map.

With --switch a player presses the map's switch, on another machine in each
game, and the gate has to open on every copy (full_house_test_world.h). With
--board players take vehicles from each other and turn over those that lie on
their roofs ("--board roofs": only that), and every copy has to have the
same player in the same seat (full_house_test_board.h). With --drive they get
into vehicles and drive at each other at full speed (full_house_test_drive.h).
The map has to have a switch, or vehicles with a seat for that.

With --delay, --spread, --loss and --swap the network is a worse one, or with
--far only the ways to and from the copies it names. Each copy writes down who
jumps on its screen, on foot or with a vehicle (full_house_test_jumps.h). How
much they jump is told and not judged.

With --hits players of two copies meet again and again and one fires at the
other: when does the hit count, when does who fired see it, and do all copies
say the same (full_house_test_hits.h). "--hits 8,17,blow,grenade" plays a game
for each way: the weapons of these numbers in the game's own setting for the
first weapon (8 the rocket launcher, 17 the sword), blows, grenades. With
--mouse the first player of the named copies aims with the mouse itself, which
the game gives no help with the aim (full_house_test_mouse.h): "--hits
beside,scope" aims a rifle a little beside the other, the second time through
its scope, so that only that help makes a hit. "needles" and "charged" aim
beside too, with what flies after its target, and hit with either.

With --slow the named copies take longer for each frame, as a slow PC does.

With --mute the first client's player mutes the host's and then its guest does,
and what the headsets and the speakers play has to go by it
(full_house_test_mute.h).

With --one-pc the copies share one PC and start at the same moment: each has
to find ports of its own. With --vpn every PC is at a home of its own, and a VPN
joins them one by one: no broadcast reaches anybody, a datagram holds 1,280 bytes
at most, and each client's setting names the host and nobody else.

With --windows some of the copies are Windows programs, under Wine: "host",
"client", "client2" and so on, or a number for so many of the last clients,
with commas between them. All programs of one Wine prefix are in the network
its first one started in, so each has a prefix of its own: a layer (overlay)
over one copy of the user's, which has to be up to date. Nothing stops a
Windows copy: it ends itself.

A copy draws nothing, so four of them take less than one processor. Needs
Linux with user namespaces, the ip and nsenter commands, and the game's
maps. HALO2_PORT_XBE names the player's executable, as for the other
whole-game runs. Output: build/port/TAG/full-house/ (--name)."""
import argparse
import collections
import functools
import itertools
import json
import math
import os
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import home_network_test as home                  # noqa: E402
import poor_network_test as poor                  # noqa: E402
import private_network                             # noqa: E402
import whole_game                                  # noqa: E402

KINDS = ("slayer", "ball", "juggernaut", "hill", "flag", "bomb", "territories")
BY_TEAMS = KINDS[4:]
WITH_THINGS = ("ball", "flag", "bomb")
ROUNDS = 4                                        # a ready-made variant is cut to three rounds; their overtime comes on top
PLACE = 0.5                                       # and have a thing that lies still so far from where the host has it, in world units
SANK = 2.0                                        # what a crate that came before the one below it is off by, at most
TURNED = 0.05                                     # a machine may be so far from where it has to be, of its whole way
BENT = 0.2                                        # of the rounds that were aimed beside so many may hit by their own spread
LATE = 1.5                                        # a client may be so many seconds behind the host with what it says of the game
WORLD = {1: "vehicle", 2: "weapon", 3: "grenade", 6: "scenery", 7: "machine", 8: "control", 11: "crate"}      # the types of the map's own things
BOARD = ("all", "roofs")
WAYS = {"start": 0, "blow": 100, "grenade": 101, "beside": 102, "scope": 103, "needles": 104, "charged": 105}   # what the meetings of --hits
                                                  # are fought with, by full_house_test_hits.h's numbers
BENT_WAYS = ("beside", "scope")                   # aimed beside: only the game's help with the aim makes these hit
APART = {"beside": 10, "scope": 18, "needles": 10, "charged": 10}  # the two of a meeting are nearer than this, or something came between; else 4
SCENES = ("whole", "client-leaves", "host-leaves", "lobby", "joins", "sleeps")
START_SECONDS = 300                               # from the start to the map, at most
END_SECONDS = 420                                 # from the end of the first play in the map to the end
GAMES = 16                                        # one after another, at most
ANOTHER_SECONDS = 150                             # the lobby, the map's loading and the results of each game after it


def same_results(exchange, names, players, later=""):
    """Whether these copies hold the same results of the game; says who
    has what."""
    held = {}
    for name in names:
        try:
            with open(os.path.join(exchange, name + "-results" + later)) as f:
                held[name] = f.read().splitlines()
        except OSError:
            print("  %s has no results" % name)
    if not held:
        return False
    first = next(iter(held))
    scores = [re.search(r" score (\S*) place (-?\d+) numbers (-?\d+) (-?\d+) (-?\d+) ", line) for line in held[first]]
    print("  the results, a player's score and its row's numbers: " + ", ".join("%s (%s %s %s)" % m.group(1, 3, 4, 5) for m in scores if m))
    teams = [line for line in held[first] if line.startswith("team ")]
    if teams:
        print("  and the teams': " + ", ".join(teams))
    good = len(held) == len(names)
    for name, lines in held.items():
        other = [(a, b) for a, b in itertools.zip_longest(held[first], lines, fillvalue="(nothing)") if a != b]
        good = good and not other
        for a, b in other[:4]:
            print("  %s has: %s\n  %s has: %s" % (first, a[:300], name, b[:300]))
    rows = sum(l.startswith("player ") for l in held[first])
    print("  the results of %d copies: %s, %d players" % (len(held), "the same" if good else "NOT the same", rows))
    return good and rows >= players


def key_name(key):
    """What a line of a copy's NAME-objective is about (full_house_test_objective.h's NOTE_ numbers)."""
    for first, name in ((45, "territory %d's holder"), (44, "the juggernauts"), (43, "who is on the hill"), (42, "the hill"),
                        (33, "thing %d's state"), (24, "thing %d's carrier"), (16, "team %d's score"), (0, "player %d's score")):
        if key >= first:
            return name % (key - first) if "%" in name else name


def objective_notes(path):
    """A copy's list: for each key, the clock and the value of each change."""
    notes = {}
    with open(path) as f:
        for clock, _, key, value in (line.split() for line in f):
            notes.setdefault(int(key), []).append((int(clock), int(value)))
    return notes


def wrong_for(host, client, end):
    """For how long, in seconds, the client said something the host had not
    said within LATE seconds, and how far behind it was with the changes
    that both have, each in seconds."""
    late, wrong, behind = int(LATE * 1000), 0, []
    # when the host said what, stretched by how late the client may be; both clocks may be a frame apart
    spans = [(at - 200, (host[i + 1][0] if i + 1 < len(host) else end) + late, value) for i, (at, value) in enumerate(host)]
    for i, (at, value) in enumerate(client):
        until = client[i + 1][0] if i + 1 < len(client) else end
        at = max(at, host[0][0] + late)
        for start, stop in sorted((a, b) for a, b, said in spans if said == value):
            if start > at:
                wrong += max(0, min(start, until) - at)
            at = max(at, stop)
            if at >= until:
                break
        wrong += max(0, until - at)
        last = [a for a, said in host if said == value and a <= client[i][0] + 200]
        if last and i:
            behind.append(max(0, client[i][0] - last[-1]) / 1000)
    return wrong / 1000, behind


def lay_wrong_for(host, client, end):
    """For how long, in seconds, a vehicle lay on its roof on the host and not
    within LATE seconds of then on the client, or the other way round. Only what
    the host's kept for a second before and after counts: a client's own physics
    can have a vehicle over before the host's is, whose word then puts it back
    on its roof until it is over there too."""
    late, wrong = int(LATE * 1000), 0
    for (at, value), (until, _) in zip(host, host[1:] + [(end, None)]):
        for now in range(at + 1000, until - 1000, 250):
            wrong += not any(said == value and since <= now + late and before >= now - late
                             for (since, said), (before, _) in zip(client, client[1:] + [(end, None)]))
    return wrong / 4


def same_objective(exchange, names, kind, later="", what="-objective"):
    """Whether the clients' games said of the objective what the host's
    did; says what happened in it. With what "-rides" the same about who sits
    in which vehicle (full_house_test_board.h)."""
    lists = {}
    for name in names:
        try:
            lists[name] = objective_notes(os.path.join(exchange, name + what + later))
        except OSError:
            print("  %s wrote nothing about the objective" % name)
            return False
    leader = next((n for n in names if os.path.exists(os.path.join(exchange, n + "-leads" + later))), names[0])
    host, rides = lists[leader], what == "-rides"
    about = (lambda key: "where player %d sits" % key if key < 100 else "whether vehicle %d lies on its roof" % (key - 100)) if rides else key_name
    # as long as every copy looked: one that froze has to be found wrong, and not to end the comparison
    end = min(notes.pop(-1)[0][0] for notes in lists.values())
    good, behind = True, []
    for name in (n for n in names if n != leader):
        for key in sorted(set(host) | set(lists[name])):
            if key not in host or key not in lists[name]:
                good = False
                print("  only %s says anything of %s" % (leader if key in host else name, about(key)))
                continue
            its = [c for c in lists[name][key] if c[0] < end]
            if rides and key >= 100:
                wrong, late = lay_wrong_for(host[key], its, end), []
            else:
                wrong, late = wrong_for(host[key], its, end)
            behind += late
            if wrong > 0:
                good = False
                print("  %s was wrong about %s for %.1f s" % (name, about(key), wrong))
    says = ["%d changes on the leader, %s" % (sum(len(c) for c in host.values()), leader)]
    if rides:
        says.append("somebody took a seat %d times" % sum(v >= 0 for key, changes in host.items() if key < 100 for _, v in changes))
        says.append("a vehicle came to lie on its roof %d times" % sum(v == 1 for key, changes in host.items() if key >= 100 for _, v in changes))
        host = {}
    carriers = [v for key, changes in host.items() if 24 <= key < 33 for _, v in changes if v >= 0]
    if carriers:
        says.append("a thing taken %d times, by %d players" % (len(carriers), len(set(carriers))))
    if 43 in host:
        says.append("%d players on the hill at one time or another" % bin(functools.reduce(int.__or__, (v for _, v in host[43]))).count("1"))
    holders = [v for key, changes in host.items() if key >= 45 for _, v in changes if v >= 0]
    if holders:
        says.append("a territory taken %d times, by %d players" % (len(holders), len(set(holders))))
    if 44 in host:
        says.append("%d changes of the juggernaut" % (len(host[44]) - 1))
    if not rides:
        says.append("points: " + ", ".join("%s %d" % (key_name(key).replace("'s score", ""), max(v for _, v in changes))
                                           for key, changes in sorted(host.items()) if key < 24 and max(v for _, v in changes) > 0))
    behind.sort()
    if behind:
        says.append("the others behind by %.2f s in the middle, %.2f at 95 of 100, %.2f at most" % (
            behind[len(behind) // 2], behind[int(len(behind) * 0.95)], behind[-1]))
    print("  %s: %s\n  the %d copies' games %s about it" % (kind, "; ".join(says), len(names), "agree" if good else "do NOT agree"))
    return good


def kind_of(name):
    """The kind of a game by its name in --type and --then: "flag:2" is the
    second of the game's own ready-made variants of its kind."""
    return name.partition(":")[0]


def places(path):
    """Where a copy had each thing that nobody carried: for each the clock,
    the place, and whether there is ground under it, twice a second."""
    lists = {}
    with open(path) as f:
        for clock, slot, x, y, z, ground in (line.split() for line in f):
            lists.setdefault(int(slot), []).append((int(clock), (float(x), float(y), float(z)), ground == "1"))
    return lists


def lists_of(exchange, names, what, read):
    """What each copy wrote in its file of that name, or None."""
    lists = {}
    for name in names:
        try:
            lists[name] = read(os.path.join(exchange, name + what))
        except OSError:
            print("  %s wrote no %s" % (name, name + what))
            return None
    return lists


def leader_of(exchange, names, later):
    return next((n for n in names if os.path.exists(os.path.join(exchange, n + "-leads" + later))), names[0])


def all_looked(lists):
    """From when to when every copy looked, one that joined the running game
    too; takes each list's last line out."""
    end = min(slots.pop(-1)[0][0] for slots in lists.values())
    return max(min(rows[0][0] for rows in slots.values()) if slots else end for slots in lists.values()), end


def lay_still(rows, begin, end):
    """The rows of a thing that had not moved for LATE seconds and did not
    for as long after."""
    margin, still = int(LATE * 1000), []
    for i, row in enumerate(rows):
        if not begin + margin <= row[0] <= end - margin:
            continue
        near = [r for r in rows[max(0, i - 8):i + 9] if abs(r[0] - row[0]) <= margin + 300]
        if near[0][0] <= row[0] - margin and near[-1][0] >= row[0] + margin and all(b[0] - a[0] < 1000 for a, b in zip(near, near[1:])) and \
                all(math.dist(row[1], r[1]) < 0.1 for r in near):
            still.append(row)
    return still


def same_places(exchange, names, later=""):
    """Whether a thing that lies still on the leader (a dropped flag, a ball,
    one at its home) lies at the same place on the others. A thing that came
    to rest on the very edge of a pit may tip over and fall on the others:
    the game puts it to rest there and then moves it to the leader's place,
    in this order (0xa2140), which wakes it. Whoever takes it next puts that
    right. So one that falls straight down from where the leader has it with
    no ground under it is counted, and is not wrong."""
    lists = lists_of(exchange, names, "-lies" + later, places)
    if not lists:
        return False
    leader, good, apart, spots, fell = leader_of(exchange, names, later), True, [], set(), set()
    begin, end = all_looked(lists)
    for slot, host in lists[leader].items():
        still = lay_still(host, begin, end)
        spots |= {(slot,) + tuple(round(x) for x in place) for _, place, _ in still}
        for name in (n for n in names if n != leader):
            its, k, worst = lists[name].get(slot, []), 0, (0.0, 0)
            for at, place, ground in still:
                while k + 1 < len(its) and abs(its[k + 1][0] - at) <= abs(its[k][0] - at):
                    k += 1
                if not its or abs(its[k][0] - at) > 600:
                    print("  %s has no thing %d where it lies on %s at %d" % (name, slot, leader, at))
                    good = False
                    break
                away_by = math.dist(place, its[k][1])
                if away_by > PLACE and not ground and math.dist(place[:2], its[k][1][:2]) < 0.1 and its[k][1][2] < place[2]:
                    fell.add((name, slot) + tuple(round(x) for x in place))
                    continue
                apart.append(away_by)
                worst = max(worst, (away_by, at))
            if worst[0] > PLACE:
                good = False
                print("  %s had thing %d %.2f from where it lay on %s" % (name, slot, worst[0], leader))
    apart.sort()
    if apart:
        print("  what lay still did so in %d places; on the others %.2f from there in the middle, %.2f at 95 of 100, %.2f at most" % (
            len(spots), apart[len(apart) // 2], apart[int(len(apart) * 0.95)], apart[-1]))
    for name, slot, *place in sorted(fell):
        print("  on %s thing %d fell from the edge at %s, where it lay on %s: the game's own" % (name, slot, tuple(place), leader))
    return good


def world_rows(path):
    """What a copy wrote of the map's own things: for each number the clock,
    the values, the type and whether there is ground under it, twice a second."""
    lists = {}
    with open(path) as f:
        for clock, number, kind, x, y, z, ground in (line.split() for line in f):
            lists.setdefault(int(number), []).append((int(clock), (float(x), float(y), float(z)), int(kind), ground == "1"))
    return lists


def goes_round(rows):
    """Whether a machine is a wheel: one of its motions falls from near 1 to
    near 0 and rises before and after that, where a gate stops at either."""
    for i in (0, 1):
        steps = [two[1][i] - one[1][i] for one, two in zip(rows, rows[1:])]
        if any(step < -0.5 and before > 0 and after > 0 for before, step, after in zip(steps, steps[1:], steps[2:])):
            return True
    return False


def turned_by(a, b, wheel):
    """How far two values of a machine's motion are apart."""
    return min(abs(a - b), 1 - abs(a - b)) if wheel else abs(a - b)


def had_turned(rows, at, k, wheel):
    """How far a machine's motions had come at a time between two looks, the
    k-th of rows and the next; a wheel takes the shorter way round."""
    (before, first), (after, then) = rows[k][:2], rows[k + 1][:2]
    part = (at - before) / max(1, after - before)
    return [(a + part * ((b - a + 0.5) % 1 - 0.5)) % 1 if wheel and abs(b - a) > 0.5 else a + part * (b - a) for a, b in zip(first, then)]


def on_its_way(rows, k, values):
    """How far the values are from what a machine passes between two looks, the
    k-th of rows and the next, when it starts or stops between them: nobody
    saw when. Else None."""
    ends = [row[1] for row in rows[max(0, k - 1):k + 3]]
    still = [max(abs(a - b) for a, b in zip(one, two)) < 0.01 for one, two in zip(ends, ends[1:])]
    if len(still) < 2 or still[min(k, 1)] or not any(still):
        return None
    return max(max(min(a, b) - v, v - max(a, b), 0) for a, b, v in zip(rows[k][1], rows[k + 1][1], values))


def passed_by(one, two, place):
    """How near the straight way from one look's place to the next goes."""
    way = [b - a for a, b in zip(one, two)]
    length = sum(w * w for w in way)
    part = min(1, max(0, sum((p - a) * w for p, a, w in zip(place, one, way)) / length)) if length else 0
    return math.dist(place, [a + part * w for a, w in zip(one, way)])


def went_on(host, its, at, place, there, item, ground):
    """Whether a thing was where the leader's came to rest, and has gone on
    from there. A weapon or a grenade may fall, also through the floor, and
    may have done so before anybody looked. A crate may roll down a slope or
    fall from a rim, also from one it first rolled to, but not through the
    ground the leader has under it: how it left the place tells, not how deep
    it is by now."""
    if item and place[2] > there[2]:
        return True
    since = at
    for row in reversed(host):
        if row[0] <= at:
            if math.dist(row[1], place) >= 0.1:
                break
            since = row[0]
    left = next((row[1] for row in its if since - 1100 <= row[0] <= at + 1100 and place[2] - row[1][2] > PLACE), there)
    through = place[2] - left[2] > max(2 * math.dist(place[:2], left[:2]), PLACE)
    return not (ground and through) and any(
        since - 1100 <= one[0] <= at and passed_by(one[1], two[1], place) <= PLACE for one, two in zip(its, its[1:]))


class MachineWay:
    """How far a machine had come on its way on the leader, for looks at it on
    another copy, each later than the one before."""

    def __init__(self, host, wheel):
        self.host, self.wheel, self.k = host, wheel, 0

    def off(self, look, turned):
        """How far a look is from where the leader had it half a second before at
        the most (both copies' looks may be a frame or two off); how far from
        where it was at that very time goes into TURNED."""
        host, ways = self.host, []
        for before in range(-100, 501, 50):
            then = look[0] - before
            while self.k > 0 and host[self.k][0] > then:
                self.k -= 1
            while self.k + 2 < len(host) and host[self.k + 1][0] < then:
                self.k += 1
            off = max(turned_by(a, b, self.wheel) for a, b in zip(had_turned(host, then, self.k, self.wheel), look[1]))
            way = on_its_way(host, self.k, look[1])
            ways.append(off if way is None else min(off, way))
        turned.append(ways[2])
        return min(ways)


def settled_lower(its, k, away_by, early):
    """Whether a crate that lies elsewhere on a copy came there before the one below
    it: not far off, and lying still (or EARLY, the round has just begun)."""
    return away_by < SANK and (early or max(math.dist(its[k][1], row[1]) for row in its[max(0, k - 3):k + 4]) < 0.1)


def same_world(exchange, names, later=""):
    """Whether the vehicles, crates, weapons and grenades that lie still on the
    leader lie there on the others too (the game itself puts one right that is more than 0.2
    off, 0xa9f70), and the machines are where the leader's were half a second
    before at the most.

    Two differences are the game's own, and are counted and not wrong. A thing
    that comes to rest on the leader may still spin. A client's is laid to rest
    first and then given that spin (0xa2140), which wakes it (0xb77d0), and an
    item that is awake looks for the floor from a hair under it (0x10b850): it
    falls through, on every client alike. The leader sends only what has moved
    again (0xa5e70), so nothing puts it right until somebody moves the leader's.
    That is one in some 160; more than one in twenty is wrong. Crates can
    go on too, down a slope or over a rim (went_on). And a new round's crates come
    to a client one by one, the nearest first (0x8a460), so one that stands on
    another may be there before it, and sinks."""
    lists = lists_of(exchange, names, "-world" + later, world_rows)
    if not lists:
        return False
    leader, good, apart, turned, moved, has = leader_of(exchange, names, later), True, [], [], {}, {}
    begin, end = all_looked(lists)
    late, sank, fell = int(LATE * 1000), [], set()
    for number, host in sorted(lists[leader].items()):
        kind = WORLD.get(host[0][2], "thing")
        machine = kind in ("machine", "control")
        wheel = machine and goes_round(host)
        has[kind] = has.get(kind, 0) + 1
        moved[kind] = moved.get(kind, 0) + (max(math.dist(host[0][1], row[1]) for row in host) > (0.02 if machine else PLACE))
        rows = [row for row in host if begin + late <= row[0] <= end - late] if machine else lay_still(host, begin, end)
        for name in (n for n in names if n != leader):
            its, k, wrong, worst, missing, slept = lists[name].get(number, []), 0, 0, 0.0, 0, 0.0
            way = MachineWay(host, wheel) if machine else None
            for at, place, _, ground in rows:
                while k + 1 < len(its) and abs(its[k + 1][0] - at) <= abs(its[k][0] - at):
                    k += 1
                if not its or abs(its[k][0] - at) > 1100:
                    missing += 1
                    continue
                away_by = way.off(its[k], turned) if machine else math.dist(place, its[k][1])
                if not machine and away_by > PLACE:
                    if kind == "crate" and host[0][0] > begin + late and math.dist(host[0][1], place) < 0.05 and settled_lower(
                            its, k, away_by, at < host[0][0] + 2 * late):
                        slept = max(slept, away_by)
                        continue
                    if kind != "vehicle" and went_on(host, its, at, place, its[k][1], kind in ("weapon", "grenade"), ground):
                        fell.add((name, kind, number & 0xffffffff))
                        continue
                if not machine:
                    apart.append(away_by)
                wrong += away_by > (TURNED if machine else PLACE)
                worst = max(worst, away_by)
            if slept:
                sank.append((name, number & 0xffffffff, slept))
            if wrong or missing:
                good = False
                print("  %s: the %s %x was somewhere else in %d of %d looks, by %.2f at most, and not there in %d" % (
                    name, kind, number & 0xffffffff, wrong, len(rows), worst, missing))
    for name in (n for n in names if n != leader):
        for number, its in sorted(lists[name].items()):
            clocks = [row[0] for row in lists[leader].get(number, [])]
            # its number is new for each thing, so the leader had it all the time from its first look to its last
            left = [at for at, *_ in its if begin + late <= at <= end - late and not (clocks and clocks[0] - late <= at <= clocks[-1] + late)]
            if len(left) > 2:       # what lay there for a moment can fall between two of the leader's looks
                good = False
                print("  %s has a %s %x in %d looks from %d on that %s has not" % (
                    name, WORLD.get(its[0][2], "thing"), number & 0xffffffff, len(left), left[0], leader))
    print("  the map's own things: " + (", ".join("%d %s%s, %d moved" % (n, kind, "" if n == 1 or kind == "scenery" else "s", moved[kind])
                                                  for kind, n in sorted(has.items())) or "none"))
    if fell:
        few = len({number for _, _, number in fell}) <= 2 + sum(has.get(kind, 0) for kind in ("weapon", "grenade", "crate")) / 20
        good = good and few
        print("  what rests on the leader and went on from there: %s: %s" % (", ".join(
            "%s %x on %s" % (kind, number, name) for name, kind, number in sorted(fell)), "the game's own" if few else "TOO MANY"))
    if sank:
        print("  crates of a later round that settled lower or beside: %s: the game's own" % ", ".join("%x on %s, by %.2f" % (n, c, by) for c, n, by in sank))
    for what, by in (("what lay still did so on the others", apart), ("the machines had come as far there", turned)):
        if by:
            by.sort()
            print("  %s, %.2f apart in the middle, %.2f at 95 of 100, %.2f at most, in %d looks" % (
                what, by[len(by) // 2], by[int(len(by) * 0.95)], by[-1], len(by)))
    return good


JUMPS = (0, 0.5, 1.0, 1e9)                         # what a player who jumps on the screen is counted by, in world units a tick
Jump = collections.namedtuple("Jump", "clock player step to drives")


def jumps_of(path):
    """Who jumped on a copy's screen: when, who, how far (0: the test moved it),
    to where, and whether it was a vehicle that the player drove
    (full_house_test_jumps.h's 3 and 4); and the ticks it looked at others'
    players and at its own, and at both kinds of drivers."""
    jumps = []
    with open(path) as f:
        for line in f:
            clock, player, whose, step, *places = line.split()
            if player == "-1":
                return jumps, [int(n) for n in (whose, step, *places[:2])]
            jumps.append(Jump(int(clock), int(player), float(step), tuple(map(float, places[3:])), whose in ("3", "4")))
    raise OSError("%s has no end" % path)


def really_moved(jump, lists, others):
    """Whether a player jumped not on one screen alone: the test had moved it,
    or one of the others saw it jump there too."""
    near = 6 if jump.drives else 1.5
    return any(one.player == jump.player and not one.step and -200 < jump.clock - one.clock < 2000 for jumps, _ in lists.values() for one in jumps) or \
        any(one.player == jump.player and one.step and one.drives == jump.drives and abs(one.clock - jump.clock) < 1500 and
            math.dist(one.to, jump.to) < near for name in others for one in lists[name][0])


def own_players(exchange, names, later):
    """A bit for each copy's own players, from its samples (full_house_test.cpp)."""
    own = {}
    for name in names:
        with open(os.path.join(exchange, name + "-samples" + later), "rb") as f:
            own[name] = int.from_bytes(f.read(8)[4:], sys.byteorder)
    return own


def same_jumps(exchange, names, later=""):
    """Who jumps on whose screen, on foot or with a vehicle. One that also
    jumps where the player is somebody's own (a teleporter, a push, a bump)
    really moved so, one's own player when it does so on another copy too, and
    one that the test had moved; the rest is what the network between the
    copies does. Told, and wrong only when a copy wrote nothing: how much there
    may be depends on the network."""
    lists = lists_of(exchange, names, "-jumps" + later, jumps_of)
    if not lists:
        return False
    own = own_players(exchange, names, later)
    for name in names:
        jumps, ticks = lists[name]
        for whose, drives in itertools.product((0, 1), (False, True)):
            seen, last = [], {}
            for jump in jumps:
                if (own[name] >> jump.player & 1) != whose or not jump.step or jump.drives != drives:
                    continue
                if really_moved(jump, lists, [n for n in names if n != name and (whose or own[n] >> jump.player & 1)]):
                    continue
                # one that stops for a tick and then makes up for it is one, and not three
                at, place = last.get(jump.player, (-1000, 0))
                if jump.clock - at > 150:
                    place = len(seen)
                    seen.append(0)
                seen[place], last[jump.player] = max(seen[place], jump.step), (jump.clock, place)
            minutes = ticks[whose + 2 * drives] / 1800
            if drives and not minutes:
                continue
            counts = ["%d of %s" % (sum(low <= step < high for step in seen), words) for low, high, words in zip(
                JUMPS, JUMPS[1:], ("less than 0.5", "0.5 to 1", "more than 1"))]
            print("  %s: %s jumped on its screen %d times in %.0f minutes of %s: %s%s" % (
                name, ("its own %s" if whose else "others' %s") % ("vehicles" if drives else "players"), len(seen), minutes,
                "driving" if drives else "players", ", ".join(counts), "; the farthest %.1f" % max(seen) if seen else ""))
    return True


def same_hits(exchange, names, far, later="", way="start"):
    """What became of the meetings (full_house_test_hits.h): whether the
    copies agree about who was hurt and who died, and how long after the
    shot each saw it."""
    lists, own = {}, own_players(exchange, names, later)
    for name in names:
        try:
            with open(os.path.join(exchange, name + "-hits" + later)) as f:
                rows = [line.split() for line in f]
        except OSError:
            print("  %s wrote nothing of the meetings" % name)
            return False
        lists[name] = {int(row[0]): dict(zip(("shooter", "victim", "runs", "at", "shot", "hurt", "dead", "rounds", "hurts", "apart", "sees", "mouse", "scope"),
                                             map(float, row[1:]))) for row in rows}
    leader, good, kinds, left_out = leader_of(exchange, names, later), True, {}, 0

    def side(name, mouse=False):
        return (name if name == leader or name in far else "a client") + (" with the mouse" if mouse else "")

    for number, on_leader in sorted(lists[leader].items()):
        shooter, victim = (next((n for n in names if own[n] >> int(on_leader[who]) & 1), None) for who in ("shooter", "victim"))
        mine, theirs = lists.get(shooter, {}).get(number), lists.get(victim, {}).get(number)
        # it heard of it too late, had an empty weapon or no scope, or somebody had pushed one of them away or run between them
        if not mine or not theirs or not mine["shot"] or not 0 <= on_leader["apart"] < APART.get(way, 4) or not on_leader["sees"] or \
                mine["scope"] != (way == "scope"):
            left_out += 1
            continue
        kind = kinds.setdefault((side(shooter, mine["mouse"]), side(victim), on_leader["runs"]), {
            "meetings": 0, "hit": 0, "killed": 0, "rounds": 0, "hurts": 0, "counts": [], "seen": [], "felt": [], "dies": [], "falls": []})
        kind["meetings"] += 1
        kind["rounds"] += mine["rounds"]
        kind["hurts"] += on_leader["hurts"]
        for what, key in (("hurt", "hit"), ("dead", "killed")):
            kind[key] += on_leader[what] > 0
            for name, one in ((shooter, mine), (victim, theirs)):
                if (one[what] > 0) != (on_leader[what] > 0) and abs((one[what] or on_leader[what]) - on_leader["at"] - 4000) > 1000:
                    good = False
                    print("  meeting %d, player %d fires at player %d: %s saw %s, %s %s" % (
                        number, on_leader["shooter"], on_leader["victim"], leader if on_leader[what] else name,
                        "a hit" if key == "hit" else "a death", name if on_leader[what] else leader, "none"))
        if on_leader["hurt"]:
            kind["counts"].append(on_leader["hurt"] - mine["shot"])
        for key, one, what in (("seen", mine, "hurt"), ("felt", theirs, "hurt"), ("dies", on_leader, "dead"), ("falls", mine, "dead")):
            if one[what] and on_leader["hurt"]:
                kind[key].append(one[what] - mine["shot"])

    def middle(times):
        times = sorted(times)
        return "%d ms (%d at most)" % (times[len(times) // 2], times[-1]) if times else "never"

    for (shooter, victim, runs), kind in sorted(kinds.items()):
        print("  %s fires at %s, who %s: %d of %d meetings hit, %d killed, %d rounds, the shield fell in %d ticks; from the first shot "
              "to the first hit: it counts after %s, who fired sees it after %s, who is hit after %s; the kill counts after %s, who fired sees it after %s" % (
                  shooter, victim, "runs" if runs else "stands", kind["hit"], kind["meetings"], kind["killed"], kind["rounds"], kind["hurts"],
                  middle(kind["counts"]), middle(kind["seen"]), middle(kind["felt"]), middle(kind["dies"]), middle(kind["falls"])))
    # aimed beside, only the game's help brings the shots to the other, and who aims with the mouse has none: a round
    # or two of theirs hit by the rifle's own spread, and of the bent ones more than half
    misses = {key: kind for key, kind in kinds.items() if way in BENT_WAYS and key[0].endswith("the mouse")}
    stands = [kind for key, kind in kinds.items() if not key[2] and key not in misses]
    rounds, hurts = (sum(kind[what] for kind in misses.values()) for what in ("rounds", "hurts"))
    if hurts > rounds * BENT:
        good = False
        print("  the shots beside with the mouse were bent: %d of %d rounds hit" % (hurts, rounds))
    elif way in BENT_WAYS and not misses:
        print("  nobody aimed beside with the mouse, so this run does not show that such a shot is not bent")
    # a grenade can roll past
    enough = sum(kind["hit"] for kind in stands) >= (0.5 if way == "grenade" else 0.75) * sum(kind["meetings"] for kind in stands) > 0
    if left_out:
        print("  and %d meetings that did not come about" % left_out)
    if not enough:
        print("  too few of those who stand still were hit")
    print("  the copies %s about the hits" % ("agree" if good else "do NOT agree"))
    return good and enough


def windows_names(asked, names):
    """The copies --windows names, or None when it names no copy."""
    chosen = set()
    for word in asked.split(",") if asked else ():
        if word.isdigit() and 0 < int(word) < len(names):
            chosen.update(names[-int(word):])
        elif word in names:
            chosen.add(word)
        else:
            return None
    return [name for name in names if name in chosen]


def hide_windows(prefix):
    """Gives the programs of a copied Wine prefix Wine's driver without a
    display: they can open a window, and nobody sees it."""
    with open(os.path.join(prefix, "user.reg"), "r+", encoding="utf-8", errors="surrogateescape", newline="") as f:
        if '"Graphics"="null"' not in f.read():
            f.write('\n[Software\\\\Wine\\\\Drivers]\n"Graphics"="null"\n')


def wine_layer(base, folder):
    """A Wine prefix for one copy, over the one copy of the user's. In a
    mount namespace of the test's own, so the mounts go with it."""
    for part in ("own", "work", "prefix"):
        os.makedirs(os.path.join(folder, part))
    subprocess.run(["mount", "-t", "overlay", "overlay", "-o", "userxattr,lowerdir=%s,upperdir=%s,workdir=%s" % (
        base, os.path.join(folder, "own"), os.path.join(folder, "work")), os.path.join(folder, "prefix")], check=True)
    return os.path.join(folder, "prefix")


def frames_lost(percent, packets=15, frames=5):
    """the most frames of a turn of talk in the lobby (15 datagrams of five
    frames each) that a network losing so many in a hundred takes away, but
    for once in ten thousand turns"""
    p, most, left = percent / 100.0, -1, 1.0
    while left > 1e-4:
        most += 1
        left -= math.comb(packets, most) * p ** most * (1 - p) ** (packets - most)
    return most * frames


def without(drive, lacks, folder):
    """A folder with links to everything of the player's folder but one map."""
    os.makedirs(os.path.join(folder, "maps"))
    for part in ("", "maps"):
        for name in os.listdir(os.path.join(drive, part)):
            if name != "maps" and name.lower() != lacks + ".map":
                os.symlink(os.path.abspath(os.path.join(drive, part, name)), os.path.join(folder, part, name))
    return folder


def same_games(args, exchange, names):
    """Whether the copies of one session agree about all its games."""
    good, first = True, os.path.join(exchange, "host-samples")
    for name in names[1:]:
        mine = os.path.join(exchange, name + "-samples")
        if not (args.scene == "whole" and os.path.exists(first) and os.path.exists(mine)):
            continue
        theirs, here = poor.samples_of(first, 16), poor.samples_of(mine, 16)
        apart = sorted(d for player in set(theirs) & set(here) for d in poor.apart(here[player], theirs[player]))
        if apart:
            print("  %s has the %d players from where the host has them: %.2f in the middle, %.2f at 95 of 100, %.2f at most" % (
                name, len(set(theirs) & set(here)), apart[len(apart) // 2], apart[int(len(apart) * 0.95)], apart[-1]))
    if args.scene == "joins":
        return good
    if args.scene in ("host-leaves", "lobby"):
        names = names[1:]
    for number, kind in enumerate(args.kinds, 1):
        later = "-%d" % number if number > 1 else ""
        if number > 1:
            print("  game %d%s:" % (number, ", " + kind if kind != "slayer" else ""))
        if kind != "slayer":
            good = same_objective(exchange, names, kind, later) and good
        if kind_of(kind) in WITH_THINGS:
            good = same_places(exchange, names, later) and good
        if args.board or args.drive:
            good = same_objective(exchange, names, "who sits in which vehicle", later, "-rides") and good
        if args.hits:
            print("  fought with: %s" % args.ways[number - 1])
            good = same_hits(exchange, names, args.far.split(","), later, args.ways[number - 1]) and good
        good = same_jumps(exchange, names, later) and good
        good = same_world(exchange, names, later) and good
        good = same_results(exchange, names, len(names) * args.players, later) and good
    return good


def settings(args, name, number, each, folder, on_windows):
    """A copy's settings but for what a Windows copy needs. NUMBER: its place among
    all copies; EACH: the copies of a session."""
    numbers = {"MEMBERS": each, "CLIENT": number % each, "LOCAL": args.players, "HOUSES": args.houses, "SCENE": SCENES.index(args.scene),
               "MAP_SECONDS": args.map_seconds, "TIME_LIMIT": args.time_limit if args.scene == "whole" else 0, "REST": args.rest * 1000,
               "SWITCH": args.switch, "BOARD": BOARD.index(args.board) + 1 if args.board else 0, "HITS": args.hits is not None,
               "DRIVE": args.drive}
    for game, kind in enumerate(args.kinds, 1):
        later = game if game > 1 else ""
        numbers["VARIANT%s" % later] = KINDS.index(kind_of(kind))
        numbers["PRESET%s" % later] = kind.partition(":")[2] or 0
        if args.ways:
            numbers["WAY%s" % later] = WAYS.get(args.ways[game - 1], args.ways[game - 1])
    if name in args.slow:
        numbers["SLOW"] = args.slow[name]
    if args.lacks:
        numbers["LACKS"] = 1
    if args.voice:
        numbers.update(MUTE=args.mute, VOICE=1, VOICE_LOST=frames_lost(args.loss))
    env = whole_game.copy_environment(folder, "HALO2_PORT_XBE")
    env.update(("PORT_TEST_" + key, str(int(value))) for key, value in numbers.items())
    env.update(HALO2_PORT_DRIVE_D=os.path.abspath(args.drive_d), PORT_ONLINE_TRACE="1")
    if args.lacks and number % each == each - 1:
        env["HALO2_PORT_DRIVE_D"] = without(args.drive_d, args.map.partition("/")[2].split(",")[0], os.path.join(folder, "d"))
    if args.trace:
        env["PORT_ONLINE_TRACE_PACKETS"] = "1"
    if args.voice:
        env["PORT_ONLINE_HEADSET"] = "0"
    if args.vpn and number % each:
        env["PORT_ONLINE_BROADCAST"] = poor.ADDRESS % (11 + number - number % each)
    if name in args.mouse:
        env.update(HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_MOUSE_AIM="1", HALO2_PORT_WINDOW_PLAYER="first")
        if not on_windows:
            env.update(HALO2_PORT_WINDOW_DRIVER="offscreen", HALO2_PORT_WINDOW_RENDERER="surface")
    return env


class Copy:
    """A copy of the game on a PC of its own (or, with --one-pc, beside the others)."""

    def __init__(self, args, work, name, number, each, holder, on_windows):
        self.name, self.number, self.each, self.holder, self.on_windows = name, number, each, holder, on_windows
        self.folder = os.path.join(work, name)
        self.memory = 0                           # the most it held, in MB
        self.wine_folder = None

    def start(self, args, programs, exchange, seconds, wine):
        """EXCHANGE: its session's folder; SECONDS: the run's, by which a Windows copy
        ends itself; WINE: whole_game.wine_command's."""
        os.makedirs(self.folder)
        env, program = settings(args, self.name, self.number, self.each, self.folder, self.on_windows), [programs.get("posix")]
        if self.on_windows:
            self.wine_folder = wine_layer(args.wine_base, os.path.join(os.path.dirname(self.folder), "wine", self.name))
            program, exchange = [wine[0], programs["windows"]], whole_game.windows_path(exchange)
            for key in ("HALO2_PORT_ROOT", "HALO2_PORT_DRIVE_D", "HALO2_PORT_XBE"):
                if key in env:
                    env[key] = whole_game.windows_path(env[key])
            env.update(WINEDEBUG="-all", WINEPREFIX=self.wine_folder, HALO2_PORT_WINDOWS_SECONDS=str(seconds))
        words = ["client" if self.number % self.each else "host", exchange, "0", args.map]
        self.process = whole_game.start_copy(private_network.enter(self.holder) + program + words, self.folder, env,
                                             wine[1] if self.on_windows else None)

    def text(self):
        return whole_game.output_of(self.folder)

    def look(self):
        """Notes the most memory it held."""
        try:
            with open("/proc/%d/status" % self.process.pid) as f:
                self.memory = max(self.memory, int(re.search(r"VmHWM:\s+(\d+)", f.read()).group(1)) // 1024)
        except (OSError, AttributeError):
            pass

    def sleep(self, seconds):
        """Its PC sleeps: its program stands still and its card is down, then both go
        on, the card first."""
        self.process.send_signal(signal.SIGSTOP)
        private_network.sh("ip link set card0 down; ip addr flush dev card0", self.holder)
        time.sleep(seconds)
        private_network.sh("ip addr add %s/26 brd 203.0.113.63 dev card0; ip link set card0 up" % (poor.ADDRESS % (11 + self.number)), self.holder)
        self.process.send_signal(signal.SIGCONT)

    def judge(self, may_restart):
        """Tells how it ended and what it said of the game: whether every check passed
        and its transport never stopped (MAY_RESTART: its PC slept, so it may have)."""
        if self.process.poll() is None and self.on_windows:
            code = whole_game.wait_windows(self.process, whole_game.WINDOWS_GRACE_SECONDS)
        else:
            if self.process.poll() is None:
                self.process.terminate()
            code = self.process.wait()
        words = self.text()
        starts, stops = (words.count("port online: call %s " % call) for call in ("XOnlineStartup", "XOnlineCleanup"))
        lines = words.splitlines()
        checks, failed = [l for l in lines if l.endswith("checks pass")], [l for l in lines if l.startswith("FAIL")]
        if may_restart and starts > 1:
            print("  %s: its transport stopped and started again %d time(s)" % (self.name, stops))
            starts, stops = 1, 0
        steady = starts == 1 and stops == 0
        print("  %s: %s%s; %d MB at most" % (
            self.name, checks[-1].split(") ", 1)[-1] if checks else "no end, exit %s: %s" % (code, words.strip()[-600:]),
            "" if steady else "; the transport started %d time(s) and stopped %d" % (starts, stops), self.memory))
        for line in failed:
            print("    " + line)
        for line in lines:
            if re.search(TOLD, line):
                print("    " + line.split(") ", 1)[-1])
        return bool(checks) and code == 0 and steady

    def leave(self, keep_drives):
        """Takes away what the run needs no more."""
        if not keep_drives:
            shutil.rmtree(os.path.join(self.folder, "root"), ignore_errors=True)
        if self.wine_folder:
            # its server outlives the program by some seconds; this waits for its own end and stops nothing
            subprocess.run(["wineserver", "-w"], env=dict(os.environ, WINEPREFIX=self.wine_folder), timeout=90)
            subprocess.run(["umount", self.wine_folder], check=False)


# what is shown of a copy's output, besides its failures
TOLD = (r"\) played for |noticed after|\) the kind of game|\) the objective: |\) slept for |after waking: |\) voice in the |"
        r"\) muting with guests|\) voice turn |\) joins: |\) try \d+ .* ended with (?!2 )")


def follow(args, copies, exchange, limit):
    """Until every copy has ended, or LIMIT: the time when all were in the map, or None."""
    in_map, slept = None, args.scene != "sleeps"
    while any(copy.process.poll() is None for copy in copies) and time.monotonic() < limit:
        for copy in copies:
            copy.look()
        if in_map is None and all("into the map: there" in copy.text() for copy in copies
                                  if not (args.scene == "lobby" and copy.name == "host")):
            in_map = time.time()
        if not slept and os.path.exists(os.path.join(exchange, copies[-1].name + "-tired")):
            slept = True
            copies[-1].sleep(args.sleep)
        time.sleep(0.5)
    return in_map


def heard_somebody(args, copies, each):
    """--voice: tells how many turns of talk were heard; whether there were enough."""
    def turns(said):
        return sum(int(n) for copy in copies for n in re.findall(said + r" (\d+)", copy.text()))

    near = turns("surely in reach in")
    print("  voice: %d turns on all copies with a talker surely in reach%s" % (near, "" if near else ": nobody met anybody for long"))
    if kind_of(args.type) in BY_TEAMS:
        radio = turns("never near was heard in")
        # on a small map nobody may talk from far away; a radio that does not work fails a copy's own check of the turn
        print("  voice: %d turns heard by radio alone, from a talker of the team who was never near%s" % (
            radio, "" if radio else ": nobody talked from out of reach, so this run does not show it"))
    # few players may never meet on a large map
    return near > 0 or each < 8


def own_ports(copies):
    """--one-pc: tells which ports each copy took; whether no two took the same."""
    others = [re.search(r"this copy takes (\d+) to", copy.text()) for copy in copies]
    first = [m.group(1) if m else "31000" for m in others]
    print("  one PC: the copies took the ports from " + ", ".join(first))
    return len(set(first)) == len(copies)


def play(args, programs, work, names, holders, between):
    """Plays the games on the networks that HOLDERS hold and judges them: the
    exit status. BETWEEN: the relay's process (poor_network_test.network)."""
    each = len(names) // args.houses
    # one folder for each session's copies, which take their roles by the first names
    exchanges = [os.path.join(work, "exchange%s" % (house or "")) for house in range(args.houses)]
    for folder in exchanges:
        os.makedirs(folder)
    on_windows = windows_names(args.windows, names)
    wine = whole_game.wine_command()[:2] if on_windows else None
    played = args.time_limit if args.scene == "whole" else args.map_seconds
    # a ready-made variant may be played in rounds, each with its own time
    seconds = START_SECONDS + END_SECONDS + (len(args.kinds) - 1) * ANOTHER_SECONDS + sum(
        played * (ROUNDS if ":" in kind else 1) for kind in args.kinds)
    copies = [Copy(args, work, name, number, each, holders["host" if args.one_pc else name], name in on_windows)
              for number, name in enumerate(names)]
    for copy in copies:
        copy.start(args, programs, exchanges[copy.number // each], seconds, wine)
    in_map = follow(args, copies, exchanges[0], time.monotonic() + seconds)
    print("%d copies with %d player(s) each, scene %s%s%s; load %.0f" % (
        len(names), args.players, args.scene, ", " + args.type if args.type != "slayer" else "", ", Windows: " + ", ".join(on_windows) if on_windows else "", os.getloadavg()[0]))
    good = in_map is not None or args.scene == "joins"
    for copy in copies:
        good = copy.judge(may_restart=args.scene == "sleeps" and copy is copies[-1]) and good
    if args.voice and args.scene != "joins":
        good = heard_somebody(args, copies, each) and good
    for copy in copies:
        copy.leave(args.keep_drives)
    # here and not later: a layer's own work folder is closed to everybody but this namespace's root
    shutil.rmtree(os.path.join(work, "wine"), ignore_errors=True)
    relayed = poor.ended(between, work)
    if args.one_pc:
        good = own_ports(copies) and good
    elif in_map:
        for name in names:
            print("  %s sent in the map: %s" % (name, poor.SENT % poor.sent(relayed, name, int(in_map) + 2, int(in_map) + min(played, 600) - 2)))
    for house, exchange in enumerate(exchanges):
        if args.houses > 1:
            print("  session %d, %s:" % (house + 1, ", ".join(names[house * each:(house + 1) * each])))
        good = same_games(args, exchange, poor.NAMES[:each]) and good
    print("full house test: %s" % ("pass" if good else "FAIL"), flush=True)
    return 0 if good else 1


def options():
    """The parser of this script's options, and what it read."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="online-system-link", help="link.py's output folder (default: online-system-link)")
    ap.add_argument("--jobs", default="8", help="link.py's --jobs (default: 8)")
    ap.add_argument("--reuse", action="store_true", help="use an earlier link.py build of the same tag")
    ap.add_argument("--name", default="full-house", help="the run's folder under the tag's (default: full-house)")
    ap.add_argument("--drive-d", default=os.environ.get("HALO2_PORT_DRIVE_D"), metavar="DIR",
                    help="the folder with the game's maps/ (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--map", default=None, metavar="NAME,NAME", help="the map's name, or one for each game, or \"every\": "
                    "a game on each multiplayer map there (default: the first of them)")
    ap.add_argument("--scene", choices=SCENES, default="whole", help="who leaves, and when (default: nobody)")
    ap.add_argument("--type", default="slayer", metavar="KIND", help="the kind of game: %s; KIND:N is the N-th of the "
                    "game's own ready-made variants of it, from 1 (default: slayer)" % ", ".join(KINDS))
    ap.add_argument("--then", default="", metavar="KIND,KIND", help="games of these kinds after the first, by the same people (default: none)")
    ap.add_argument("--copies", type=int, default=4, choices=range(2, 17), metavar="N", help="the host and its clients, 2 to 16 (default: 4)")
    ap.add_argument("--houses", type=int, default=1, metavar="N", help="so many sessions on the one network at once, each with "
                    "as many of the copies and a game of its own (default: 1)")
    ap.add_argument("--players", type=int, default=4, choices=(1, 2, 3, 4), help="the players of each copy, 16 in all at most (default: 4)")
    ap.add_argument("--sleep", type=float, default=60, metavar="S", help="--scene sleeps: how long the PC sleeps (default: 60)")
    ap.add_argument("--time-limit", type=int, default=180, metavar="S", help="the game's own end, for --scene whole (default: 180)")
    ap.add_argument("--map-seconds", type=int, default=30, metavar="S", help="the play before somebody leaves, or how long --scene joins goes on (default: 30)")
    ap.add_argument("--rest", type=float, default=12, metavar="S",
                    help="--scene joins: from one try to the next; where a leaver's last word is lost, the host keeps "
                    "its channel for some seconds, and a join meanwhile fails (default: 12)")
    ap.add_argument("--delay", type=float, default=0, metavar="MS", help="one way (default: 0)")
    ap.add_argument("--spread", type=float, default=None, metavar="MS", help="more or less by so much (default: a quarter of the delay)")
    ap.add_argument("--loss", type=float, default=0, metavar="PERCENT", help="(default: 0)")
    ap.add_argument("--swap", type=float, default=0, metavar="PERCENT", help="(default: 0)")
    ap.add_argument("--seed", type=int, default=None, help="the relay's dice (default: other ones each time)")
    ap.add_argument("--far", default="", metavar="COPY,COPY", help="only what goes to or comes from these copies is late or lost, "
                    "the others are near each other (default: everybody's)")
    ap.add_argument("--slow", default="", metavar="COPY:MS,COPY:MS", help="each frame of these copies takes so many milliseconds longer, as on "
                    "a PC that is slow at drawing: 70 leaves about ten a second")
    ap.add_argument("--hits", nargs="?", const="start", metavar="WAY,WAY", help="players of two copies meet again and again, and one fires at the "
                    "other: how long until a hit counts; slayer, and nobody else shoots. A game for each way it names: start (the weapon the "
                    "kind of game gives, the default), blow, grenade, beside and scope (shots that hit only by the game's help with the "
                    "aim), needles and charged (shots beside that fly after the other), or the "
                    "number of a weapon in the game's own setting, 3 to 18")
    ap.add_argument("--mouse", default="", metavar="COPY,COPY", help="with --hits: the first player of these copies aims with the mouse itself, "
                    "in a window that nobody sees")
    ap.add_argument("--drive", action="store_true", help="players take vehicles and drive at each other at full speed, on a map that has some")
    ap.add_argument("--trace", action="store_true", help="a line for each datagram in each copy's output.txt")
    ap.add_argument("--voice", action="store_true", help="the first player of every copy has a headset, and they all talk")
    ap.add_argument("--mute", action="store_true", help="with --voice and two players a copy or more: the first client's player mutes the "
                    "host's, then its guest does, and the headsets and speakers have to go by it")
    ap.add_argument("--windows", default="", metavar="COPY,COPY|N", help="these copies are Windows programs, under Wine (default: none)")
    ap.add_argument("--lacks", action="store_true", help="the last client's folder lacks the first map of --map: the lobby has "
                    "to say so, and everybody plays on the next one")
    ap.add_argument("--board", nargs="?", const="all", choices=BOARD, help="players take vehicles from each other, and turn over those that "
                    "lie on their roofs (\"roofs\": only that), on a map that has some; nobody shoots")
    ap.add_argument("--switch", action="store_true", help="a player uses the map's switch, on a map that has one: in each game one of "
                    "the next copy's, the first client's in the first")
    ap.add_argument("--one-pc", action="store_true",
                    help="every copy runs on the same PC, four at most, with no setting but its own folder (default: a PC each)")
    ap.add_argument("--vpn", action="store_true",
                    help="every copy's PC is at a home of its own, and a VPN joins them one by one (default: one network)")
    ap.add_argument("--keep-drives", action="store_true", help="keep each copy's drives")
    ap.add_argument("--built", default=None, help=argparse.SUPPRESS)      # inside the network: the program
    return ap, ap.parse_args()


def check_options(ap, args):
    """Refuses options that do not go together, and works out what follows from
    them: the kind of each game, how each is fought, and the map's name as the copies take it."""
    names = poor.NAMES[:args.copies]
    if args.copies % args.houses or args.copies // args.houses < 2 or args.copies // args.houses * args.players > 16:
        ap.error("a session takes 2 copies at least and 16 players at most, and --houses as many copies each")
    if args.houses > 1 and (args.scene != "whole" or args.one_pc):
        ap.error("--houses goes with whole games, and a PC for each copy")
    on_windows = windows_names(args.windows, names)
    if on_windows is None:
        ap.error("--windows takes host, client, client2 and so on, or how many of the last clients")
    if args.scene == "sleeps" and names[-1] in on_windows:
        ap.error("--scene sleeps stops the last client's program, and no Windows copy is ever stopped")
    if set(args.far.split(",") if args.far else ()) - set(names):
        ap.error("--far takes host, client, client2 and so on")
    slow = [one.partition(":")[::2] for one in args.slow.split(",") if one]
    if any(name not in names or not ms.isdigit() or int(ms) > 1000 for name, ms in slow):
        ap.error("--slow takes host, client, client2 and so on, each with a colon and 1000 milliseconds at most")
    args.slow = dict(slow)
    if args.mute and (not args.voice or args.players < 2):
        ap.error("--mute goes with --voice and two players a copy")
    args.ways = args.hits.split(",") if args.hits else []
    if args.hits and (args.type != "slayer" or args.then or args.board or args.drive):
        ap.error("--hits goes with games of slayer, and no vehicles")
    args.mouse = args.mouse.split(",") if args.mouse else []
    if args.mouse and (not args.hits or set(args.mouse) - set(names)):
        ap.error("--mouse goes with --hits, and takes host, client, client2 and so on")
    if any(way not in WAYS and not (way.isdigit() and 3 <= int(way) <= 18) for way in args.ways):
        ap.error("--hits takes %s, and numbers from 3 to 18" % ", ".join(WAYS))
    if args.drive and args.board:
        ap.error("--drive and --board move the same vehicles: one of them")
    if kind_of(args.type) != "slayer" and args.scene not in ("whole", "client-leaves", "host-leaves"):
        ap.error("--type goes with a game that is played, and nobody asleep")
    if args.vpn and (args.one_pc or args.scene == "sleeps"):
        ap.error("--vpn goes with a PC for each copy, and nobody asleep")
    if args.one_pc and (args.copies > 4 or args.scene == "sleeps"):
        ap.error("--one-pc takes four copies at most, and the PC stays awake")
    if args.spread is None:
        args.spread = args.delay / 4
    if not args.drive_d or not os.path.isdir(os.path.join(args.drive_d, "maps")):
        sys.exit("--drive-d (or HALO2_PORT_DRIVE_D) must name a folder with the game's maps/")
    there = whole_game.multiplayer_maps(os.path.join(args.drive_d, "maps"))
    if args.map == "every":
        args.map = ",".join(there)
    maps, kinds = args.map.split(",") if args.map else [], [args.type] + (args.then.split(",") if args.then else [])
    if args.lacks and (len(maps) < 2 or args.scene != "whole"):
        ap.error("--lacks takes a --map of two maps or more, and a whole game")
    games = max(len(maps) - args.lacks, len(kinds), len(args.ways))
    args.kinds = [kinds[i % len(kinds)] for i in range(games)]
    args.ways = [args.ways[i % len(args.ways)] for i in range(games if args.ways else 0)]
    if any(not re.fullmatch("(%s)(:[1-9][0-9]?)?" % "|".join(KINDS), kind) for kind in kinds) or games > GAMES or games > 1 and args.scene != "whole":
        ap.error("--type takes one of %s, or one of them and :N; --then and --map up to %d games, after a whole one" % (", ".join(KINDS), GAMES))
    if len(maps) > 1 or any(kind_of(kind) in BY_TEAMS or ":" in kind for kind in kinds):
        args.map = "tables/" + args.map if args.map else "tables"      # they say how many teams a map takes
    args.map = args.map or there[0]


def build(args, work):
    """The programs that the copies need, by the system; None when one is not built."""
    programs, on_windows = {}, windows_names(args.windows, poor.NAMES[:args.copies])
    if on_windows:
        wine, _, why_not = whole_game.wine_command()
        if not wine:
            sys.exit("full house test: Wine cannot be used: %s" % why_not)
        home.copy_wine_folder(args.wine_base)
        hide_windows(args.wine_base)
        programs["windows"] = whole_game.build_quietly(args, os.path.join(work, "program-windows"), "full house test",
                                                       "full_house_test.cpp", windows=True)
    if len(on_windows) < args.copies:
        programs["posix"] = whole_game.build_quietly(args, os.path.join(work, "program"), "full house test", "full_house_test.cpp")
    return None if None in programs.values() else programs


def main():
    ap, args = options()
    check_options(ap, args)
    work = os.path.join(whole_game.ROOT, "build", "port", args.tag, args.name)
    args.wine_base = os.path.join(whole_game.ROOT, "build", "port", args.tag, "full-house-wine")
    if args.built:
        work, names, programs = os.path.join(work, "run"), poor.NAMES[:args.copies], json.loads(args.built)
        return poor.network(args, names, work, lambda holders, between: play(args, programs, work, names, holders, between), args.vpn)
    programs = build(args, work)
    if programs is None:
        return 1
    shutil.rmtree(os.path.join(work, "run"), ignore_errors=True)
    os.makedirs(os.path.join(work, "run"))
    return private_network.start_again(__file__, ["--built", json.dumps(programs)], mounts=True)


if __name__ == "__main__":
    sys.exit(main())
