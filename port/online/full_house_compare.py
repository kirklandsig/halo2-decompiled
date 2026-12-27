"""Compare what each copy of the game records during a full house test.
full_house_test.cpp plays the games. The full_house_test_*.h files record
what each copy sees in a separate file for each subject.

Start with the same_ function for the subject you want to check.
same_results checks scores and results. same_objective checks objectives
or vehicle seats and rollovers. same_places checks where flags and balls
lie. same_world checks objects and machines on the map. same_hits checks
attacks, same_looks checks player appearance and equipment, and same_words
checks announcements. same_jumps reports sudden movements. Their number
depends on the network, so it fails only for missing or unfinished jump lists.

Each same_ function takes the folder containing the files and the names of
the copies. It prints its findings and returns True if its checks pass.
LATER is the filename suffix for a later game. full_house_compare_test.py
tests these functions with made-up lists."""
import collections
import functools
import itertools
import math
import os
import re
import sys

LATE = 1.5                     # a client may be so many seconds behind the host with what it says of the game
PLACE = 0.5                    # and have a thing that lies still so far from where the host has it, in world units
SANK = 2.0                     # what a crate that came before the one below it is off by, at most
TURNED = 0.05                  # a machine may be so far from where it has to be, of its whole way
BENT = 0.2                     # of the rounds that were aimed beside so many may hit by their own spread
CHARGES = 2.0                  # an overshield grows for so long on the host, which tells the others of it when it is full (0xd5de0)
SHOWN = 0.75                   # of the rounds that went, the copies that only look on have to show so many between them
WORLD = {1: "vehicle", 2: "weapon", 3: "grenade", 6: "scenery", 7: "machine", 8: "control", 11: "crate"}   # the types of the map's own things
BENT_WAYS = ("beside", "scope")            # aimed beside: the game's help with the aim or a round's own spread makes these hit
UNCOUNTED_WAYS = ("blow", "grenade", "stick", "17")     # a blow, a throw and the sword's stroke are no rounds that another copy could count
APART = {"beside": 10, "scope": 18, "needles": 10, "charged": 10}   # the two of a meeting are nearer than this, or something came between; else 4


def same_results(exchange, names, players, later=""):
    """Return True if every copy records identical results with at least PLAYERS player rows.
    Print the scores and show where the results differ."""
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


def wrong_for(host, client, end, late=LATE):
    """For how long, in seconds, the client said something the host had not
    said within LATE seconds, and how far behind it was with the changes
    that both have, each in seconds."""
    late, wrong, behind = int(late * 1000), 0, []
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
    # as long as every copy looked: stop when the first copy stopped looking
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
    the values, the type and whether there is ground under a crate, twice a second."""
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
    length_squared = sum(w * w for w in way)
    part = sum((p - a) * w for p, a, w in zip(place, one, way)) / length_squared if length_squared else 0
    part = min(1, max(0, part))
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
        """Return the smallest difference between this reading and the leader's machine motion
        from 500 milliseconds before the reading through 100 milliseconds after it.
        The copies can sample a frame or two apart. Append the difference at the reading's
        own time to TURNED."""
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
    That is one in some 160; more than two plus one in twenty is wrong. Crates can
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


JUMPS = (0, 0.5, 1.0, 1e9)                         # a player's step in world units, or a vehicle's change of motion in world units a tick
Jump = collections.namedtuple("Jump", "clock player step to drives")


def jumps_of(path):
    """Who jumped on a copy's screen: when, who, how far (0: the test moved it),
    or how much a vehicle's motion changed, to where, and whether the player drove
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
    copies does. Told, and wrong only when a copy's list is missing or unfinished: how much there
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


# what a line of a copy's NAME-looks is about (full_house_test_looks.h's LOOK_ numbers)
LOOKS = ("name, colours, emblem or team", "emblem on the body", "first weapon", "second weapon", "camouflage", "overshield")
NAME, EMBLEM, WEAPON, SECOND_WEAPON, CAMOUFLAGE, OVERSHIELD = range(len(LOOKS))


def looks_different(player, lists, leader, end):
    """What of a player looked different on another copy than on the leader for
    longer than a copy may be late: a line for each."""
    for name in (n for n in lists if n != leader):
        for kind, words in enumerate(LOOKS):
            key = player * len(LOOKS) + kind
            host, its = lists[leader].get(key), [c for c in lists[name].get(key, []) if c[0] < end]
            if not host and not its:
                continue
            if not host or not its:
                yield "only %s has player %d" % (leader if host else name, player)
                break
            wrong, _ = wrong_for(host, its, end, LATE + (CHARGES if kind == OVERSHIELD else 0))
            if wrong > 0:
                yield "player %d's %s: %s had it wrong for %.1f s" % (player, words, name, wrong)


def same_looks(exchange, names, later="", finds=False):
    """Whether every player looks the same on all copies: its name, colours and
    emblem, the weapon in each hand, camouflage and an overshield. FINDS: the
    host put players where second weapons lie, so somebody has to have had one."""
    lists = lists_of(exchange, names, "-looks" + later, objective_notes)
    if not lists:
        return False
    leader = leader_of(exchange, names, later)
    end = min(notes.pop(-1)[0][0] for notes in lists.values())
    host = lists[leader]
    players = sorted({key // len(LOOKS) for key in host})
    different = [line for player in players for line in looks_different(player, lists, leader, end)]
    for line in different:
        print("  " + line)

    def times(kind, had):
        return sum(had(value) for player in players for _, value in host.get(player * len(LOOKS) + kind, []))

    faces = len({value for player in players for _, value in host.get(player * len(LOOKS) + NAME, [])})
    pairs = times(SECOND_WEAPON, lambda weapon: weapon != -1)
    print("  %d players with %d names, colours and emblems; a weapon came to a first hand %d times and to a second %d times; "
          "camouflaged %d times, an overshield %d times: they look %s on all %d copies" % (
              len(players), faces, times(WEAPON, lambda weapon: weapon != -1), pairs, times(CAMOUFLAGE, lambda on: on == 1),
              times(OVERSHIELD, lambda on: on == 1), "NOT the same" if different else "the same", len(lists)))
    if finds and not pairs:
        print("  nobody found a second weapon")
    return not different and (pairs > 0 or not finds)


# the kinds of messages between the copies, in the order of the game's e_simulation_event
MESSAGES = ("a hit's effects", "a damaged part", "damaged glass", "a projectile that sticks", "a projectile's end",
            "a projectile that meets the world", "a projectile that meets something", "a word of the game's rules", "a vehicle boarded",
            "a thing taken", "the bomb's end", "a vehicle left", "a shot", "a weapon reloaded", "a grenade's throw begun", "a blow begun",
            "a wish to take a weapon", "a wish to put a weapon away", "a wish to drop a weapon", "a wish to turn a vehicle over",
            "a vehicle's roll or loop", "a wish to use a switch", "a grenade let go", "a blow that hits", "a wish to enter a vehicle",
            "a wish to boot a betrayer")


def messages_that_came(exchange, names):
    """Tells how often each kind of message came from one copy to another in all
    games of a run, and which never did: what the run does not test."""
    came = collections.Counter()
    for name in names:
        try:
            with open(os.path.join(exchange, name + "-messages")) as f:
                came.update({int(kind): int(times) for kind, _, times in map(str.split, f)})
        except OSError:
            pass        # a copy that left wrote none
    print("  messages that came from another copy: " + ", ".join("%s %d" % (words, came[kind]) for kind, words in enumerate(MESSAGES) if came[kind]))
    print("  and none about " + ", ".join(words for kind, words in enumerate(MESSAGES) if not came[kind]))


WORD_LATE = 4.0                # an announcement may come so many seconds after the host sent it, when datagrams are lost


def words_of(path):
    """A copy's announcements, each with its clock, and from when to when it looked."""
    with open(path) as f:
        lines = [tuple(map(int, line.split())) for line in f]
    return [(line[0], line[1:]) for line in lines[:-1]], lines[-1]


def same_words(exchange, names, later=""):
    """Whether every client got each announcement of the host's (who killed whom,
    a flag taken, a new leader), once, and no other. Those near the play's begin and
    end may be on one side alone."""
    lists = lists_of(exchange, names, "-words" + later, words_of)
    if not lists:
        return False
    leader, good, behind = leader_of(exchange, names, later), True, []
    begin, until = max(first for _, (first, _) in lists.values()) + 1000, min(last for _, (_, last) in lists.values()) - WORD_LATE * 1000
    host = lists[leader][0]
    for name in (n for n in names if n != leader):
        its, missing = list(lists[name][0]), 0
        for at, word in host:
            got = next((one for one in its if one[1] == word and -200 <= one[0] - at <= WORD_LATE * 1000), None)
            if got:
                its.remove(got)
                behind.append(max(0, got[0] - at) / 1000)
            else:
                missing += begin <= at <= until
        extra = sum(begin <= at <= until for at, _ in its)
        if missing or extra:
            good = False
            print("  %s lacks %d announcements of %s's, and has %d that %s did not send" % (name, missing, leader, extra, leader))
    behind.sort()
    print("  %d announcements of %d kinds: %s%s" % (
        len(host), len({word[:2] for _, word in host}), "all copies have them" if good else "the copies do NOT all have them",
        ", %.2f s later in the middle and %.2f at most" % (behind[len(behind) // 2], behind[-1]) if behind else ""))
    return good


# a line of a copy's NAME-hits after its number (full_house_test_hits.h)
MEETING = ("shooter", "victim", "runs", "at", "shot", "hurt", "dead", "rounds", "hurts", "apart", "sees", "mouse", "scope")


def meetings_of(path):
    """A copy's meetings by their numbers."""
    with open(path) as f:
        return {int(number): dict(zip(MEETING, map(float, rest))) for number, *rest in (line.split() for line in f)}


def came_about(on_shooter, on_victim, on_leader, way):
    """Whether a meeting counts: both copies heard of it in time, the player
    attacked and used a scope exactly when asked for, and nobody had
    pushed one of the two away or run between them."""
    return on_shooter and on_victim and on_shooter["shot"] and on_leader["sees"] and 0 <= on_leader["apart"] < APART.get(way, 4) and \
        on_shooter["scope"] == (way == "scope")


def saw_the_same(number, name, seen, leader, on_leader):
    """Whether one of the two copies of a meeting saw a hit and a death when
    the leader did; says what it did not. The copies stop looking 4 seconds
    after a meeting's time, so what is near that moment may be on one alone."""
    good = True
    for what, words in (("hurt", "a hit"), ("dead", "a death")):
        if (seen[what] > 0) != (on_leader[what] > 0) and abs((seen[what] or on_leader[what]) - on_leader["at"] - 4000) > 1000:
            good = False
            print("  meeting %d, player %d fires at player %d: %s saw %s, %s none" % (
                number, on_leader["shooter"], on_leader["victim"], leader if on_leader[what] else name, words, name if on_leader[what] else leader))
    return good


class Fights:
    """The meetings of one kind, by whose player fires at whose and whether
    the other runs: what became of them, and after how many milliseconds from
    the first shot."""

    def __init__(self):
        self.meetings = self.hit = self.killed = self.rounds = self.hurts = 0
        # the times: until a hit counts on the leader, who fired sees it and who is hit does; until a kill counts, and who fired sees it
        self.counts, self.seen, self.felt, self.dies, self.falls = [], [], [], [], []
        # of the copies that only look on: the rounds they had to show, once for each copy, those they showed, and the times to the first
        self.went = self.shown = 0
        self.looks_on = []

    def add(self, on_shooter, on_victim, on_leader, others):
        self.meetings += 1
        self.hit += on_leader["hurt"] > 0
        self.killed += on_leader["dead"] > 0
        self.rounds += on_shooter["rounds"]
        self.hurts += on_leader["hurts"]
        for other in others:
            self.went += on_shooter["rounds"]
            self.shown += min(other["rounds"], on_shooter["rounds"])
            if other["shot"]:
                self.looks_on.append(other["shot"] - on_shooter["shot"])
        if on_leader["hurt"]:
            for times, seen, what in ((self.counts, on_leader, "hurt"), (self.seen, on_shooter, "hurt"), (self.felt, on_victim, "hurt"),
                                      (self.dies, on_leader, "dead"), (self.falls, on_shooter, "dead")):
                if seen[what]:
                    times.append(seen[what] - on_shooter["shot"])

    def tell(self, shooter, victim, runs):
        def middle(times):
            times = sorted(times)
            return "%d ms (%d at most)" % (times[len(times) // 2], times[-1]) if times else "never"

        print("  %s fires at %s, who %s: %d of %d meetings hit, %d killed, %d rounds, the shield fell in %d ticks; from the first shot "
              "to the first hit: it counts after %s, who fired sees it after %s, who is hit after %s; the kill counts after %s, who fired sees it after %s" % (
                  shooter, victim, "runs" if runs else "stands", self.hit, self.meetings, self.killed, self.rounds, self.hurts,
                  *map(middle, (self.counts, self.seen, self.felt, self.dies, self.falls))))
        if self.went:
            print("    the copies that look on showed %d of %d rounds, the first after %s" % (self.shown, self.went, middle(self.looks_on)))


def shots_beside(kinds):
    """Return True if at most a fraction BENT of the mouse rounds aimed beside the target hit.
    The rifle's spread can cause a few hits. Aim assistance can make more than half the rounds
    hit, but mouse players get no assistance. If nobody tries this with a mouse, report that
    the run does not test it and return True."""
    missed = [fights for (shooter, _, _), fights in kinds.items() if shooter.endswith("the mouse")]
    rounds, hurts = sum(fights.rounds for fights in missed), sum(fights.hurts for fights in missed)
    if hurts > rounds * BENT:
        print("  the shots beside with the mouse were bent: %d of %d rounds hit" % (hurts, rounds))
        return False
    if not missed:
        print("  nobody aimed beside with the mouse, so this run does not show that such a shot is not bent")
    return True


def same_hits(exchange, names, far, later="", way="start"):
    """What became of the meetings (full_house_test_hits.h): whether the
    copies agree about who was hurt and who died, whether enough were hit, how
    long after the shot each saw it, and whether the others saw the shots."""
    lists, own = lists_of(exchange, names, "-hits" + later, meetings_of), own_players(exchange, names, later)
    if not lists:
        return False
    leader, good, kinds, left_out = leader_of(exchange, names, later), True, {}, 0

    def side(name, mouse=False):
        return (name if name == leader or name in far else "a client") + (" with the mouse" if mouse else "")

    for number, on_leader in sorted(lists[leader].items()):
        shooter, victim = (next((n for n in names if own[n] >> int(on_leader[who]) & 1), None) for who in ("shooter", "victim"))
        on_shooter, on_victim = lists.get(shooter, {}).get(number), lists.get(victim, {}).get(number)
        if not came_about(on_shooter, on_victim, on_leader, way):
            left_out += 1
            continue
        for name, seen in ((shooter, on_shooter), (victim, on_victim)):
            good = saw_the_same(number, name, seen, leader, on_leader) and good
        others = [] if way in UNCOUNTED_WAYS else [lists[n][number] for n in names if n not in (shooter, victim) and number in lists[n]]
        kinds.setdefault((side(shooter, on_shooter["mouse"]), side(victim), on_leader["runs"]), Fights()).add(on_shooter, on_victim, on_leader, others)

    for kind, fights in sorted(kinds.items()):
        fights.tell(*kind)
    if way in BENT_WAYS:
        good = shots_beside(kinds) and good
    if left_out:
        print("  and %d meetings that did not come about" % left_out)
    # those who run may be missed, and so may those aimed beside with the mouse
    stands = [fights for (shooter, _, runs), fights in kinds.items() if not runs and not (way in BENT_WAYS and shooter.endswith("the mouse"))]
    # a grenade can roll past
    enough = sum(fights.hit for fights in stands) >= (0.5 if way in ("grenade", "stick") else 0.75) * sum(fights.meetings for fights in stands) > 0
    if not enough:
        print("  too few of those who stand still were hit")
    if sum(fights.shown for fights in kinds.values()) < SHOWN * sum(fights.went for fights in kinds.values()):
        good = False
        print("  the copies that look on showed too few of the shots")
    print("  the copies %s about the hits" % ("agree" if good else "do NOT agree"))
    return good and enough
