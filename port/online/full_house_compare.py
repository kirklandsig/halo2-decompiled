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
One copy leads the game. It is called the leader or the host here, and
leader_of finds it. Most checks compare the lists of the other copies, the
clients, with the leader's list. messages_that_came only prints which kinds
of messages arrived and gives no verdict.
LATER is the filename suffix for a later game. full_house_compare_test.py
tests these functions with made-up lists."""
import collections
import itertools
import math
import os
import re
import sys

CLOCK_SKEW_MS = 200            # a change may appear this much earlier on another copy
TEST_MOVE_MS = 2000            # time for a move made by the test to appear on a copy
SAME_JUMP_MS = 1500            # two copies must see the same jump less than this many milliseconds apart
JUMP_DISTANCE_ON_FOOT = 1.5    # landing points must be less than this many world units apart
JUMP_DISTANCE_DRIVING = 6
ONE_SLIP_MS = 150              # group consecutive jumps by one player up to this far apart
TICKS_PER_MINUTE = 30 * 60
SAMPLE_WORD_BYTES = 4          # full_house_test.cpp writes the sample count, then the local player mask
OWN_MASK_OFFSET = SAMPLE_WORD_BYTES
STILL_DISTANCE = 0.1           # smaller movements in world units count as standing still
STILL_NEIGHBORS = 8            # samples to examine on each side
STILL_ALLOWANCE_MS = 300       # extra time to find samples spanning the full interval
STILL_GAP_LIMIT_MS = 1000      # gaps this long interrupt the observation
OBJECTIVE_SAMPLE_TOLERANCE_MS = 600
WORLD_SAMPLE_TOLERANCE_MS = 1100
LATE = 1.5                     # a client may be so many seconds behind the host with what it says of the game
PLACE_TOLERANCE = 0.5          # distance from the host's position for a stationary object, in world units
SANK = 2.0                     # what a crate that came before the one below it is off by, at most
TURN_TOLERANCE = 0.05          # allowed difference as a fraction of a machine's full range of motion
BENT = 0.2                     # of the rounds that were aimed beside so many may hit by their own spread
CHARGES = 2.0                  # extra seconds allowed for an overshield to grow on the host (0xd5de0)
SHOWN = 0.75                   # of the rounds that went, the copies that only look on have to show so many between them

# The object kinds in include/objects/object_kinds.h that full_house_test_world.h records.
OBJECT_VEHICLE, OBJECT_WEAPON, OBJECT_EQUIPMENT = 1, 2, 3
OBJECT_SCENERY, OBJECT_MACHINE, OBJECT_CONTROL, OBJECT_CRATE = 6, 7, 8, 11
WORLD = {OBJECT_VEHICLE: "vehicle", OBJECT_WEAPON: "weapon", OBJECT_EQUIPMENT: "grenade", OBJECT_SCENERY: "scenery",
         OBJECT_MACHINE: "machine", OBJECT_CONTROL: "control", OBJECT_CRATE: "crate"}

# First key of each group in full_house_test_objective.h and full_house_test_board.h.
NOTE_PLAYER_SCORE, NOTE_TEAM_SCORE = 0, 16
NOTE_CARRIER, NOTE_THING = 24, 33
NOTE_HILL, NOTE_ON_THE_HILL, NOTE_JUGGERNAUTS, NOTE_HOLDER = 42, 43, 44, 45
BOARD_VEHICLE = 100

BENT_WAYS = ("beside", "scope")            # aimed beside: the game's help with the aim or a round's own spread makes these hit
UNCOUNTED_WAYS = ("blow", "grenade", "stick", "17")     # a blow, a throw and the sword's stroke are no rounds that another copy could count
APART = {"beside": 10, "scope": 18, "needles": 10, "charged": 10}   # a meeting counts only if its two are nearer than this, in world units; 4 for any other way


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


def lists_of(exchange, names, what, read, missing="  {name} wrote no {file}"):
    """What each copy wrote in its file of that name, or None."""
    lists = {}
    for name in names:
        try:
            lists[name] = read(os.path.join(exchange, name + what))
        except OSError:
            print(missing.format(name=name, file=name + what))
            return None
    return lists


def leader_of(exchange, names, later):
    """Return the copy that marked itself as leader, defaulting to the first copy."""
    return next((n for n in names if os.path.exists(os.path.join(exchange, n + "-leads" + later))), names[0])


def remove_end_markers(lists):
    """Remove each copy's -1 record and return the earliest time any copy stopped looking."""
    return min(notes.pop(-1)[0][0] for notes in lists.values())


def ride_key_name(key):
    """Describe a player seat or vehicle orientation in the rides list."""
    if key < BOARD_VEHICLE:
        return "where player %d sits" % key
    return "whether vehicle %d lies on its roof" % (key - BOARD_VEHICLE)


def key_name(key):
    """What a line of a copy's NAME-objective is about (full_house_test_objective.h's NOTE_ numbers)."""
    for first, name in ((NOTE_HOLDER, "territory %d's holder"), (NOTE_JUGGERNAUTS, "the juggernauts"),
                        (NOTE_ON_THE_HILL, "who is on the hill"), (NOTE_HILL, "the hill"),
                        (NOTE_THING, "thing %d's state"), (NOTE_CARRIER, "thing %d's carrier"),
                        (NOTE_TEAM_SCORE, "team %d's score"), (NOTE_PLAYER_SCORE, "player %d's score")):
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
    """Return the total time the client disagrees with the host and a list of delays, both in seconds.
    Allow CLOCK_SKEW_MS for an early client reading and late seconds for a late one.
    Start counting disagreement late seconds after the first host reading.
    The late argument defaults to LATE.
    For each client change after its first reading, find the latest host change to the same value.
    It can be up to CLOCK_SKEW_MS after the client change or any time before it.
    Skip unmatched changes and count an early match as zero delay."""
    late, wrong, behind = int(late * 1000), 0, []
    # Allow for clocks ahead of the host at the start and network delay at the end.
    spans = [(at - CLOCK_SKEW_MS, (host[i + 1][0] if i + 1 < len(host) else end) + late, value) for i, (at, value) in enumerate(host)]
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
        last = [a for a, said in host if said == value and a <= client[i][0] + CLOCK_SKEW_MS]
        if last and i:
            behind.append(max(0, client[i][0] - last[-1]) / 1000)
    return wrong / 1000, behind


def lay_wrong_for(host, client, end):
    """Return for how many seconds the host had a vehicle on its roof, or on its
    wheels, and the client did not have it so within LATE seconds of then. The
    first and the last second of each of the host's states do not count. A
    client's own physics can turn a vehicle over before the host's does. The
    host's word then puts it back on its roof until it is over there too."""
    late, wrong = int(LATE * 1000), 0
    for (at, value), (until, _) in zip(host, host[1:] + [(end, None)]):
        for now in range(at + 1000, until - 1000, 250):
            wrong += not any(said == value and since <= now + late and before >= now - late
                             for (since, said), (before, _) in zip(client, client[1:] + [(end, None)]))
    return wrong / 4


def objective_summary(host):
    """Summarize what the leader recorded about objectives and positive scores."""
    says = []
    carriers = [v for key, changes in host.items() if NOTE_CARRIER <= key < NOTE_THING for _, v in changes if v >= 0]
    if carriers:
        says.append("a thing taken %d times, by %d players" % (len(carriers), len(set(carriers))))
    if NOTE_ON_THE_HILL in host:
        occupants = 0
        for _, players in host[NOTE_ON_THE_HILL]:
            occupants |= players
        says.append("%d players on the hill at one time or another" % bin(occupants).count("1"))
    holders = [v for key, changes in host.items() if key >= NOTE_HOLDER for _, v in changes if v >= 0]
    if holders:
        says.append("a territory taken %d times, by %d players" % (len(holders), len(set(holders))))
    if NOTE_JUGGERNAUTS in host:
        says.append("%d changes of the juggernaut" % (len(host[NOTE_JUGGERNAUTS]) - 1))
    scores = [(key, max(v for _, v in changes)) for key, changes in sorted(host.items()) if key < NOTE_CARRIER]
    says.append("points: " + ", ".join("%s %d" % (key_name(key).replace("'s score", ""), score) for key, score in scores if score > 0))
    return says


def observation_summary(values):
    """Sort a nonempty list and return its upper middle, 95th percentile and maximum."""
    values.sort()
    count = len(values)
    return values[count // 2], values[int(count * 0.95)], values[-1]


def same_objective(exchange, names, kind, later="", what="-objective"):
    """Return True if every client's game says the same of the objective as the
    host's, and print what happened in it. KIND is the label to print. WHAT is
    the filename suffix of the lists. With "-rides" they tell who sits in which
    vehicle and which vehicles lie on their roofs (full_house_test_board.h)."""
    lists = lists_of(exchange, names, what + later, objective_notes, "  {name} wrote nothing about the objective")
    if lists is None:
        return False
    leader = leader_of(exchange, names, later)
    host, rides = lists[leader], what == "-rides"
    about = ride_key_name if rides else key_name
    end = remove_end_markers(lists)
    good, behind = True, []
    for name in (n for n in names if n != leader):
        for key in sorted(set(host) | set(lists[name])):
            if key not in host or key not in lists[name]:
                good = False
                print("  only %s says anything of %s" % (leader if key in host else name, about(key)))
                continue
            its = [c for c in lists[name][key] if c[0] < end]
            if rides and key >= BOARD_VEHICLE:
                wrong, late = lay_wrong_for(host[key], its, end), []
            else:
                wrong, late = wrong_for(host[key], its, end)
            behind += late
            if wrong > 0:
                good = False
                print("  %s was wrong about %s for %.1f s" % (name, about(key), wrong))
    says = ["%d changes on the leader, %s" % (sum(len(c) for c in host.values()), leader)]
    if rides:
        says.append("somebody took a seat %d times" % sum(v >= 0 for key, changes in host.items() if key < BOARD_VEHICLE for _, v in changes))
        says.append("a vehicle came to lie on its roof %d times" % sum(v == 1 for key, changes in host.items() if key >= BOARD_VEHICLE for _, v in changes))
    else:
        says.extend(objective_summary(host))
    if behind:
        says.append("the others behind by %.2f s in the middle, %.2f at 95 of 100, %.2f at most" %
                    observation_summary(behind))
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


def all_looked(lists):
    """From when to when every copy looked, one that joined the running game
    too; takes each list's last line out."""
    end = remove_end_markers(lists)
    return max(min(rows[0][0] for rows in slots.values()) if slots else end for slots in lists.values()), end


def lay_still(rows, begin, end):
    """The rows of a thing that had not moved for LATE seconds and did not
    for as long after."""
    margin, still = int(LATE * 1000), []
    for i, row in enumerate(rows):
        if not begin + margin <= row[0] <= end - margin:
            continue
        neighbors = rows[max(0, i - STILL_NEIGHBORS):i + STILL_NEIGHBORS + 1]
        near = [r for r in neighbors if abs(r[0] - row[0]) <= margin + STILL_ALLOWANCE_MS]
        if near[0][0] <= row[0] - margin and near[-1][0] >= row[0] + margin and \
                all(b[0] - a[0] < STILL_GAP_LIMIT_MS for a, b in zip(near, near[1:])) and \
                all(math.dist(row[1], r[1]) < STILL_DISTANCE for r in near):
            still.append(row)
    return still


def nearest_sample_index(rows, k, at):
    """Advance from k to the sample closest to at, taking the later one on a tie.
    An empty list leaves k unchanged. The caller checks the time limit."""
    while k + 1 < len(rows) and abs(rows[k + 1][0] - at) <= abs(rows[k][0] - at):
        k += 1
    return k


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
                k = nearest_sample_index(its, k, at)
                if not its or abs(its[k][0] - at) > OBJECTIVE_SAMPLE_TOLERANCE_MS:
                    print("  %s has no thing %d where it lies on %s at %d" % (name, slot, leader, at))
                    good = False
                    break
                away_by = math.dist(place, its[k][1])
                if away_by > PLACE_TOLERANCE and not ground and math.dist(place[:2], its[k][1][:2]) < 0.1 and its[k][1][2] < place[2]:
                    fell.add((name, slot) + tuple(round(x) for x in place))
                    continue
                apart.append(away_by)
                worst = max(worst, (away_by, at))
            if worst[0] > PLACE_TOLERANCE:
                good = False
                print("  %s had thing %d %.2f from where it lay on %s" % (name, slot, worst[0], leader))
    if apart:
        print("  what lay still did so in %d places; on the others %.2f from there in the middle, %.2f at 95 of 100, %.2f at most" % (
            len(spots), *observation_summary(apart)))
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
    """Return how far the values lie outside the way a machine went between two
    looks, the k-th of rows and the next, or 0 if they lie on it. This is only for
    a machine that moved between these looks and stood still just before or just
    after them: it started or stopped, and nobody saw when. Return None for any
    other."""
    ends = [row[1] for row in rows[max(0, k - 1):k + 3]]
    still = [max(abs(a - b) for a, b in zip(one, two)) < 0.01 for one, two in zip(ends, ends[1:])]
    between = min(k, 1)  # The slice includes one earlier interval unless k is zero.
    if len(still) < 2 or still[between] or not any(still):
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
            if math.dist(row[1], place) >= STILL_DISTANCE:
                break
            since = row[0]
    earliest = since - WORLD_SAMPLE_TOLERANCE_MS
    latest = at + WORLD_SAMPLE_TOLERANCE_MS
    left = next((row[1] for row in its if earliest <= row[0] <= latest and place[2] - row[1][2] > PLACE_TOLERANCE), there)
    through = place[2] - left[2] > max(2 * math.dist(place[:2], left[:2]), PLACE_TOLERANCE)
    return not (ground and through) and any(
        earliest <= one[0] <= at and passed_by(one[1], two[1], place) <= PLACE_TOLERANCE for one, two in zip(its, its[1:]))


class MachineWay:
    """How far a machine had come on its way on the leader, for looks at it on
    another copy, each later than the one before."""

    def __init__(self, host, wheel):
        self.host, self.wheel, self.k = host, wheel, 0

    def off(self, look, turned):
        """Return the smallest difference between this reading and the leader's machine motion
        from 500 milliseconds before the reading through 100 milliseconds after it.
        The copies can sample a frame or two apart. When a machine starts or stops, also
        allow any value between the two readings on the leader. Append the difference
        at the reading's own time with this allowance to the list the caller passes as turned."""
        host, ways = self.host, []
        for before in range(-100, 501, 50):
            then = look[0] - before
            while self.k > 0 and host[self.k][0] > then:
                self.k -= 1
            while self.k + 2 < len(host) and host[self.k + 1][0] < then:
                self.k += 1
            off = max(turned_by(a, b, self.wheel) for a, b in zip(had_turned(host, then, self.k, self.wheel), look[1]))
            way = on_its_way(host, self.k, look[1])
            if way is not None:
                off = min(off, way)
            ways.append(off)
            if before == 0:
                turned.append(off)
        return min(ways)


def settled_lower(its, k, away_by, early):
    """Return True if the crate is less than SANK from the leader's position
    and lies still, or is that close while the round is just starting.
    This allows for a crate that arrives before the one below it."""
    return away_by < SANK and (early or max(math.dist(its[k][1], row[1]) for row in its[max(0, k - 3):k + 4]) < STILL_DISTANCE)


class WorldComparison:
    """Compare samples within the time all copies watched and collect differences for the final report."""

    def __init__(self, lists, names, leader):
        self.lists = lists
        self.leader = leader
        self.clients = [name for name in names if name != leader]
        self.begin, self.end = all_looked(lists)
        self.late_ms = int(LATE * 1000)
        self.first = self.begin + self.late_ms
        self.last = self.end - self.late_ms
        self.counts = collections.Counter()
        self.moved = collections.Counter()
        self.apart, self.turned = [], []
        self.sank, self.fell = [], set()

    def compare_object(self, number, host):
        """Count one leader object and return True if every client agrees on its position or motion."""
        kind = WORLD.get(host[0][2], "thing")
        machine = kind in ("machine", "control")
        wheel = machine and goes_round(host)
        self.counts[kind] += 1
        distance = max(math.dist(host[0][1], row[1]) for row in host)
        self.moved[kind] += distance > (0.02 if machine else PLACE_TOLERANCE)
        if machine:
            rows = [row for row in host if self.first <= row[0] <= self.last]
        else:
            rows = lay_still(host, self.begin, self.end)

        later_crate = kind == "crate" and host[0][0] > self.first
        good = True
        for name in self.clients:
            its = self.lists[name].get(number, [])
            k = wrong = missing = 0
            worst = max_crate_offset = 0.0
            way = MachineWay(host, wheel) if machine else None
            for at, place, _, ground in rows:
                k = nearest_sample_index(its, k, at)
                if not its or abs(its[k][0] - at) > WORLD_SAMPLE_TOLERANCE_MS:
                    missing += 1
                    continue
                away_by = way.off(its[k], self.turned) if machine else math.dist(place, its[k][1])
                if not machine and away_by > PLACE_TOLERANCE:
                    if later_crate and math.dist(host[0][1], place) < 0.05 and settled_lower(
                            its, k, away_by, at < host[0][0] + 2 * self.late_ms):
                        max_crate_offset = max(max_crate_offset, away_by)
                        continue
                    if kind != "vehicle" and went_on(host, its, at, place, its[k][1], kind in ("weapon", "grenade"), ground):
                        self.fell.add((name, kind, number & 0xffffffff))
                        continue
                if not machine:
                    self.apart.append(away_by)
                wrong += away_by > (TURN_TOLERANCE if machine else PLACE_TOLERANCE)
                worst = max(worst, away_by)
            if max_crate_offset:
                self.sank.append((name, number & 0xffffffff, max_crate_offset))
            if wrong or missing:
                good = False
                print("  %s: the %s %x was somewhere else in %d of %d looks, by %.2f at most, and not there in %d" % (
                    name, kind, number & 0xffffffff, wrong, len(rows), worst, missing))
        return good

    def check_extra_objects(self):
        """Return False if a client sees an object more than twice outside its lifetime on the leader
        after allowing LATE seconds at each end. Count only sightings from self.first through self.last."""
        good = True
        for name in self.clients:
            for number, its in sorted(self.lists[name].items()):
                # Each number belongs to one object from the leader's first sighting to its last.
                host = self.lists[self.leader].get(number)
                left = [at for at, *_ in its if self.first <= at <= self.last
                        and not (host and host[0][0] - self.late_ms <= at <= host[-1][0] + self.late_ms)]
                if len(left) > 2:       # what lay there for a moment can fall between two of the leader's looks
                    good = False
                    print("  %s has a %s %x in %d looks from %d on that %s has not" % (
                        name, WORLD.get(its[0][2], "thing"), number & 0xffffffff, len(left), left[0], self.leader))
        return good

    def report(self):
        """Print movement and position differences and return True if few enough objects kept moving."""
        counts = ["%d %s%s, %d moved" % (n, kind, "" if n == 1 or kind == "scenery" else "s", self.moved[kind])
                  for kind, n in sorted(self.counts.items())]
        print("  the map's own things: " + (", ".join(counts) or "none"))
        items = sum(self.counts[kind] for kind in ("weapon", "grenade", "crate"))
        few = len({number for _, _, number in self.fell}) <= 2 + items / 20
        if self.fell:
            print("  what rests on the leader and went on from there: %s: %s" % (", ".join(
                "%s %x on %s" % (kind, number, name) for name, kind, number in sorted(self.fell)), "the game's own" if few else "TOO MANY"))
        if self.sank:
            print("  crates of a later round that settled lower or beside: %s: the game's own" % ", ".join(
                "%x on %s, by %.2f" % (number, name, offset) for name, number, offset in self.sank))
        for what, by in (("what lay still did so on the others", self.apart), ("the machines had come as far there", self.turned)):
            if by:
                print("  %s, %.2f apart in the middle, %.2f at 95 of 100, %.2f at most, in %d looks" % (
                    what, *observation_summary(by), len(by)))
        return few


def same_world(exchange, names, later=""):
    """Return True if the copies agree on the map's objects and machine motion within the allowed limits.
    Compare vehicles, crates, weapons, grenades and scenery where they lie still on the leader.
    The game itself corrects a position that is more than 0.2 off (0xa9f70).
    For each machine reading on the leader in the comparison period, find the nearest client reading.
    Count it as missing if none is within WORLD_SAMPLE_TOLERANCE_MS milliseconds.
    Otherwise compare it with the leader's motion from 500 milliseconds before the client reading
    through 100 milliseconds after it.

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
    leader = leader_of(exchange, names, later)
    world = WorldComparison(lists, names, leader)
    good = True
    for number, host in sorted(lists[leader].items()):
        good = world.compare_object(number, host) and good
    good = world.check_extra_objects() and good
    return world.report() and good


# These bounds define the three jump sizes that same_jumps counts.
# A player's step is in world units. A vehicle's change of motion is in world units per tick.
JUMPS = (0, 0.5, 1.0, 1e9)
JUMP_VEHICLE_CODES = ("3", "4")  # JUMP_OTHERS_VEHICLE and JUMP_OWN_VEHICLE in full_house_test_jumps.h
Jump = collections.namedtuple("Jump", "clock player step to drives")


def jumps_of(path):
    """Return a copy's jumps and its four counts of position or motion comparisons.
    Each jump gives the time, player, distance or change in vehicle motion, destination and whether
    the player drives (codes 3 and 4 in full_house_test_jumps.h). A zero distance means the test moves
    the player. The counts cover other players on foot, local players on foot, other drivers and local
    drivers, in that order. A comparison counts once even if several ticks pass between readings."""
    jumps = []
    with open(path) as f:
        for line in f:
            clock, player, whose, step, *places = line.split()
            if player == "-1":
                return jumps, [int(n) for n in (whose, step, *places[:2])]
            jumps.append(Jump(int(clock), int(player), float(step), tuple(map(float, places[3:])), whose in JUMP_VEHICLE_CODES))
    raise OSError("%s has no end" % path)


def really_moved(jump, lists, others):
    """Return True if the test moved the player or a copy in others saw the same jump.
    For a remote player, only the player's own copy can confirm the jump."""
    if any(one.player == jump.player and not one.step and -CLOCK_SKEW_MS < jump.clock - one.clock < TEST_MOVE_MS
           for jumps, _ in lists.values() for one in jumps):
        return True
    near = JUMP_DISTANCE_DRIVING if jump.drives else JUMP_DISTANCE_ON_FOOT
    return any(one.player == jump.player and one.step and one.drives == jump.drives
               and abs(one.clock - jump.clock) < SAME_JUMP_MS and math.dist(one.to, jump.to) < near
               for name in others for one in lists[name][0])


def own_players(exchange, names, later):
    """A bit for each copy's own players, from its samples (full_house_test.cpp)."""
    own = {}
    for name in names:
        with open(os.path.join(exchange, name + "-samples" + later), "rb") as f:
            header = f.read(OWN_MASK_OFFSET + SAMPLE_WORD_BYTES)
            own[name] = int.from_bytes(header[OWN_MASK_OFFSET:], sys.byteorder)
    return own


def same_jumps(exchange, names, later=""):
    """Report jumps on foot and in vehicles that appear to come from network delays.
    Return False only if a copy's jump list is missing or unfinished.
    The number of jumps depends on the network.

    Skip moves the test makes. For a local player, skip a jump if any other
    copy sees the same jump. For a remote player, skip it if the player's
    own copy sees it too. A teleporter, a push or a bump can cause a real jump."""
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
                at, index = last.get(jump.player, (-1000, 0))
                if jump.clock - at > ONE_SLIP_MS:
                    index = len(seen)
                    seen.append(0)
                seen[index] = max(seen[index], jump.step)
                last[jump.player] = jump.clock, index
            minutes = ticks[whose + 2 * drives] / TICKS_PER_MINUTE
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
    """Report differences in a player's appearance after allowing for early and late readings.
    Also report a player whose records are missing on one copy."""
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
    """Whether every player the host records looks the same on all copies: its name, colors and
    emblem, the weapon in each hand, camouflage and an overshield. FINDS: the
    host put players where second weapons lie, so somebody has to have had one."""
    lists = lists_of(exchange, names, "-looks" + later, objective_notes)
    if not lists:
        return False
    leader = leader_of(exchange, names, later)
    end = remove_end_markers(lists)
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


# Allow time to send an announcement again if a datagram is lost.
WORD_LATE = 4.0                # seconds allowed after the host first estimates the announcement's size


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
            got = next((one for one in its if one[1] == word and -CLOCK_SKEW_MS <= one[0] - at <= WORD_LATE * 1000), None)
            if got:
                its.remove(got)
                behind.append(max(0, got[0] - at) / 1000)
            else:
                missing += begin <= at <= until
        extra = sum(begin <= at <= until for at, _ in its)
        if missing or extra:
            good = False
            print("  %s lacks %d announcements of %s's, and has %d that %s did not send" % (name, missing, leader, extra, leader))
    delay = ""
    if behind:
        middle, _, longest = observation_summary(behind)
        delay = ", %.2f s later in the middle and %.2f at most" % (middle, longest)
    print("  %d announcements of %d kinds: %s%s" % (
        len(host), len({word[:2] for _, word in host}), "all copies have them" if good else "the copies do NOT all have them", delay))
    return good


MEETING_END_MS = 4000            # HITS_FIRE plus HITS_AFTER in full_house_test_hits.h
MEETING_END_TOLERANCE_MS = 1000  # copies may disagree on events this close to the end

# The fields of a line of a copy's NAME-hits after its number (full_house_test_hits.h).
# runs: whether the victim runs. at: the clock when the first shot is due.
# shot, hurt, dead: the clock when this copy first saw each, or 0.
# rounds, hurts: how many rounds went, and how many times the victim was hurt.
# For blows, grenade throws and sword attacks, the shooter's copy counts button presses as rounds.
# apart: how far apart the two were as it began, or -1 if unknown. sees: whether nothing was between them.
# mouse, scope: whether this copy's own player was the shooter and used the mouse or requested zoom.
MEETING = ("shooter", "victim", "runs", "at", "shot", "hurt", "dead", "rounds", "hurts", "apart", "sees", "mouse", "scope")


def meetings_of(path):
    """A copy's meetings by their numbers."""
    with open(path) as f:
        return {int(number): dict(zip(MEETING, map(float, rest))) for number, *rest in (line.split() for line in f)}


def came_about(on_shooter, on_victim, on_leader, way):
    """Whether a meeting counts: both copies hear of it in time, the player
    attacks and the zoom request matches the plan. At the last look before
    firing is due, the leader must see the two close enough with a clear line of fire."""
    return on_shooter and on_victim and on_shooter["shot"] and on_leader["sees"] and 0 <= on_leader["apart"] < APART.get(way, 4) and \
        on_shooter["scope"] == (way == "scope")


def saw_the_same(number, name, seen, leader, on_leader):
    """Whether one of the two copies of a meeting saw a hit and a death when
    the leader did; says what it did not. The copies stop looking 4 seconds
    after a meeting's time, so what is near that moment may be on one alone."""
    good = True
    for what, words in (("hurt", "a hit"), ("dead", "a death")):
        if (seen[what] > 0) == (on_leader[what] > 0):
            continue
        elapsed = (seen[what] or on_leader[what]) - on_leader["at"]
        if abs(elapsed - MEETING_END_MS) > MEETING_END_TOLERANCE_MS:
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
            if not times:
                return "never"
            typical, _, longest = observation_summary(times.copy())
            return "%d ms (%d at most)" % (typical, longest)

        print("  %s fires at %s, who %s: %d of %d meetings hit, %d killed, %d rounds, the shield fell in %d ticks; from the first shot "
              "to the first hit: it counts after %s, who fired sees it after %s, who is hit after %s; the kill counts after %s, who fired sees it after %s" % (
                  shooter, victim, "runs" if runs else "stands", self.hit, self.meetings, self.killed, self.rounds, self.hurts,
                  *map(middle, (self.counts, self.seen, self.felt, self.dies, self.falls))))
        if self.went:
            print("    the copies that look on showed %d of %d rounds, the first after %s" % (self.shown, self.went, middle(self.looks_on)))


def shots_beside(kinds):
    """Return True if the leader records at most BENT damage events per round
    when mouse players aim beside the target. The test estimates hits by
    counting each observation in which the victim loses more than 0.015 of shield or health
    since the last observation, dies, disappears or gets a different unit.
    The rifle's spread can cause a few hits. Aim assistance can make more than
    half the rounds hit, but mouse players get no assistance. If nobody tries
    this with a mouse, report that the run does not test it and return True."""
    missed = [fights for (shooter, _, _), fights in kinds.items() if shooter.endswith("the mouse")]
    rounds, hurts = sum(fights.rounds for fights in missed), sum(fights.hurts for fights in missed)
    if hurts > rounds * BENT:
        print("  the shots beside with the mouse were bent: %d of %d rounds hit" % (hurts, rounds))
        return False
    if not missed:
        print("  nobody aimed beside with the mouse, so this run does not show that such a shot is not bent")
    return True


def same_hits(exchange, names, far, later="", way="start"):
    """Return True if the copies agree on hits and deaths and the attacks pass the accuracy and visibility checks.
    A meeting is a planned attack by one player on another (full_house_test_hits.h).
    Skip meetings that fail came_about. Enough stationary targets must take a hit, and observers must
    show enough rounds. For shots aimed beside the target, also check how often mouse shots hit.

    Report how long each copy takes to see the shot, hit or death. FAR names clients to report separately
    from the other clients. The reported delays do not decide whether the test passes.

    WAY says what the meetings are fought with. It is a name from WAYS in full_house_test.py, or a weapon's
    number as text, such as "17" for the sword. "start" is the weapon that the kind of game gives."""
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
