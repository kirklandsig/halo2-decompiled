"""Guide players through a level and record routes as they walk.
Start with Walker to reach a goal or explore to walk without one. Ground stores the routes
that players share. Use read_in_one_tick to read a unit's state and the game clock together."""
import heapq
import itertools
import math
import random
import struct

from measures.game import UNIT_PLACE, Level
from measures.gamepad import AXIS_STEPS, read_pad_profile
from measures.layout import AXES, MAP_NAME
from measures.profile import JUMP, angle_between, wanted_preferences
from runner.facts import GAME_OPTIONS
from runner.gamepads import BUTTONS
from runner.memory import read_block, read_word


def feet(probe, pad=None):
    """What each stick of a player's gamepad does (the probe's, or PAD), and what its profile asks for."""
    profile = read_pad_profile(probe, probe.pad if pad is None else pad)
    wanted = wanted_preferences(profile)
    names = AXES[wanted["sticks"]]
    return dict(zip(names, AXIS_STEPS)), wanted


def button_for(probe, action):
    """Return the button the step's player uses for ACTION."""
    return BUTTONS[feet(probe)[1]["actions"][action]]


def walking_controls(probe, pad=None):
    """Return the stick axes, jump button and vertical stick direction for walking."""
    axes, wanted = feet(probe, pad)
    return axes, BUTTONS[wanted["actions"][JUMP]], -1 if wanted["inverted"] else 1


def random_turn(chance):
    """Draw a signed turn in degrees and its side for a detour or a stalled walk."""
    side = chance.choice((-1, 1))
    return side * chance.uniform(40, 140), side


LEAP = 40            # ticks to skip ground samples after a tap of the jump button


def apart(a, b):
    """How far two places are from each other for a walker: height counts three times."""
    return math.dist((a[0], a[1], 3 * a[2]), (b[0], b[1], 3 * b[2]))


class Ground:
    """A shared map of the ground the run's players have walked and the routes they have found or inferred.
    PLACES stores a position in each cell of width CELL. WAYS links cells a player may be able to walk between.
    A steep drop gives a one-way link. self.last has each walker's last noted position.
    self.leapt tracks walkers whose latest sample was skipped after a jump command."""

    CELL, MIN_SAMPLE_DISTANCE, MAX_LINK_DISTANCE = 0.8, 0.4, 1.6
    GOAL_DISTANCE, MAX_REMAINING_FRACTION = 2.0, 0.6

    def __init__(self):
        self.places, self.ways, self.last, self.leapt = {}, {}, {}, set()

    def cell(self, place):
        """Return the cell that PLACE is in. If the cell is new, store the place and link it to the level cells beside it."""
        cell = tuple(math.floor(x / self.CELL) for x in place)
        if cell not in self.places:
            self.places[cell] = tuple(place)
            for step in itertools.product((-1, 0, 1), repeat=3):    # (ground beside it, as good as level with it)
                beside = tuple(c + s for c, s in zip(cell, step))
                other = self.places.get(beside)
                if other and beside != cell and abs(other[2] - place[2]) < 0.35 and math.dist(other, place) < 1.3:
                    self.ways.setdefault(cell, set()).add(beside)
                    self.ways.setdefault(beside, set()).add(cell)
        return cell

    def turned_round(self, home, there, reach=30.0):
        """Guess the ways at the base THERE by turning the known ones at the base HOME by half a circle, as the bases of
        most maps are. Copy links whose starting cells are within REACH of HOME horizontally, including links
        that end beyond REACH. A stretch that is not there is given up as a closed one is (Walker.via)."""
        def over_there(cell):
            place = self.places[cell]
            return self.cell((home[0] + there[0] - place[0], home[1] + there[1] - place[1],
                              place[2] + there[2] - home[2]))
        for cell, others in [(c, set(o)) for c, o in self.ways.items()
                             if math.dist(self.places[c][:2], home[:2]) < reach]:
            here = over_there(cell)
            self.ways.setdefault(here, set()).update(x for x in map(over_there, others) if x != here)

    def note(self, who, place, leaps=False):
        """Record WHO's position and link it to the previous one if close enough.
        Skip samples marked by LEAPS and allow a longer link across the skipped samples."""
        if leaps:
            self.leapt.add(who)
            return
        last, most = self.last.get(who), self.MAX_LINK_DISTANCE * (2 if who in self.leapt else 1)
        self.leapt.discard(who)
        far = math.dist(last, place) if last else None
        if far is not None and far < self.MIN_SAMPLE_DISTANCE:
            return
        self.last[who] = tuple(place)
        a, b = self.cell(last) if last else None, self.cell(place)
        if far is None or far > most or a == b:      # A long gap can mean a new life or a teleporter.
            return
        self.ways.setdefault(a, set()).add(b)
        if last[2] - place[2] <= 0.3 + 0.8 * math.dist(last[:2], place[:2]):
            self.ways.setdefault(b, set()).add(a)

    def route(self, mine, there):
        """Return a route to the reachable cell nearest THERE, or None if too far off or only one cell long."""
        # Start the search from every nearby cell below the overhead cutoff. Neighboring cells may be disconnected.
        begins = dict((c, 2 * apart(self.places[c], mine)) for c in self.ways
                      if apart(self.places[c], mine) < 3 and self.places[c][2] - mine[2] < 0.5)
        if not begins:
            return None
        far, came, open_ways = dict(begins), {}, sorted((cost, c) for c, cost in begins.items())
        while open_ways:
            cost, cell = heapq.heappop(open_ways)
            for other in self.ways.get(cell, ()) if cost <= far[cell] else ():
                now = cost + math.dist(self.places[cell], self.places[other])
                if now < far.get(other, math.inf):
                    far[other], came[other] = now, cell
                    heapq.heappush(open_ways, (now, other))

        # The goal may be unexplored. Trace back from the reachable cell closest to it.
        ends = min(far, key=lambda c: apart(self.places[c], there))
        if apart(self.places[ends], there) > max(self.GOAL_DISTANCE, self.MAX_REMAINING_FRACTION * apart(mine, there)):
            return None
        out = [ends]
        while out[-1] in came:
            out.append(came[out[-1]])
        return out[::-1] if len(out) > 1 else None


def ground_of(probe):
    """What the run's players have walked of the map that is loaded."""
    options = read_word(probe.mem, probe.at(GAME_OPTIONS)) if probe.mem and probe.at(GAME_OPTIONS) else None
    return probe.kept.setdefault("ground", {}).setdefault(
        read_block(probe.mem, options + MAP_NAME, 0x40) if options else None, Ground())


def stick_push(value, most):
    """Push past the stick's dead zone even for a small correction."""
    return math.copysign(max(0.4, min(most, abs(value))), value)


def steer(pad_line, axes, off, rise, threshold, up, walk):
    """Aim by the yaw and pitch errors in degrees and return whether the player steps forward."""
    turn = stick_push(-off / 45.0, 1.0) if abs(off) > threshold else 0.0
    tilt = stick_push(rise / 30.0, 0.5) if abs(rise) > threshold else 0.0
    walk = walk and abs(off) < 50
    push_sticks(pad_line, axes, turn, tilt * up, walk)
    return walk


def push_sticks(pad_line, axes, turn, tilt, ahead):
    """Send both axes together even when turning and walking share a stick."""
    split = axes["turn"][0] == axes["ahead"][0]
    pad_line("stick %s %.2f %.2f" % (axes["look"][0], 0 if split else turn, tilt))
    pad_line("stick %s %g %d" % (axes["ahead"][0], turn if split else 0, ahead))


def center_sticks(pad_line):
    """Release both sticks on the selected gamepad."""
    pad_line("stick left 0 0")
    pad_line("stick right 0 0")


ROUTE_REFRESH_TICKS, ROUTE_RETRY_TICKS = 300, 30
BLOCKED_ROUTE_TICKS, STATIONARY_TICKS, STALLED_APPROACH_TICKS = 120, 90, 60
HEADING_CHECK_TICKS = 20
EXPLORATION_STALL_TICKS = 75
RESTART_TURN_DEGREES = 137.5


class Walker:
    """Brings one gamepad's player to a place: straight on, and where that does not bring it nearer for two seconds,
    some steps another way first; or over ground that is known (via).

    Progress: best is the distance used to judge progress and since the tick it was recorded or reset.
    Both update when the distance drops by more than 0.5 units or the player is within NEAR.
    was is the position at the last step, here the last position and aim, stood the (tick, position) it has stayed at since.
    A detour: turned is its angle off the straight way in degrees, 0 for none, and until the tick it ends. heading is its
    fixed heading in radians. With round it keeps the angle to the straight way instead, for a goal closer than 10 units.
    strays counts the detours since the player last came 3 units nearer to the goal than nearest_yet.
    A known way: goal is where via was asked to lead and planned the tick it last looked for a way. route has the cells,
    at the index of the one the player is at and passed the tick it last came on. aim is the place chosen to walk to."""

    def __init__(self, probe, pad):
        self.probe, self.pad, self.chance = probe, pad, random.Random(pad)
        self.axes, self.jump, self.up = walking_controls(probe, pad)
        self.best, self.since, self.turned, self.until, self.was = math.inf, probe.tick, 0.0, 0, None
        self.ground, self.aim, self.route, self.at, self.passed = ground_of(probe), None, None, 0, 0
        self.goal, self.planned, self.heading, self.strays, self.nearest_yet = None, -math.inf, None, 0, math.inf
        # A patient walker still detours without progress toward its aim, but ignores time spent in one place.
        self.round, self.here, self.leapt, self.stood, self.patient = False, None, -math.inf, None, False

    def via(self, mine, there):
        """Where to walk next from MINE to come to THERE, along a known way where that leads much nearer.
        Removes a blocked link from the shared map."""
        tick, ground = self.probe.tick, self.ground
        goal_changed = self.goal is None or math.dist(self.goal, there) > 2
        interval = ROUTE_RETRY_TICKS if self.route is None else ROUTE_REFRESH_TICKS
        if goal_changed or tick - self.planned > interval:
            if goal_changed:
                self.nearest_yet = math.inf
            self.goal, self.planned = there, tick
            route = ground.route(mine, there) if apart(mine, there) > 2 else None
            if route != self.route:
                self.route, self.at, self.passed = route, 0, tick
        aim = there
        if self.route:
            left = [ground.places[c] for c in self.route[self.at:]]
            near = min(range(min(len(left), 8)), key=lambda i: apart(left[i], mine))
            if near:
                self.at, self.passed, left = self.at + near, tick, left[near:]
            if len(left) == 1 and math.dist(left[0], mine) < 1.2:
                self.route = None               # (as far as it leads; straight on from here)
            elif tick - self.passed > BLOCKED_ROUTE_TICKS or apart(left[0], mine) > 5:
                # (it does not lead on here any more: another way, if there is one)
                ground.ways.get(self.route[self.at], set()).difference_update(self.route[self.at + 1:self.at + 2])
                self.route, self.planned = None, -math.inf
            else:
                aim = next((p for p in left[1:] if math.dist(p, mine) > 1.2), left[-1])
        if self.aim is None or math.dist(self.aim, aim) > 0.5:
            self.aim, self.best, self.since = aim, math.inf, tick
        return aim

    def pad_line(self, text):
        """Send a command to this walker's gamepad, which can differ from the step's gamepad."""
        self.probe.pad_line(text, self.pad)

    def step(self, mine, there, near):
        """Steer from MINE toward THERE, stopping forward movement within NEAR on a direct approach.
        Return the signed yaw error in degrees, or None during a detour or without control of a unit."""
        tick, far = self.probe.tick, math.dist(mine, there)
        self.here = mine, there
        self.ground.note(self.pad, mine, tick - self.leapt < LEAP)
        if self.stood is None or math.dist(self.stood[1], mine) > 1.5 or self.turned or self.patient:
            self.stood = tick, mine
        elif far > near and tick - self.stood[0] > STATIONARY_TICKS:  # its aim may change meanwhile
            self.stood = None
            self.astray()
        if tick >= self.until and self.turned:
            self.turned, self.best, self.since = 0.0, math.inf, tick
        whole = far if self.goal is None else math.dist(mine, self.goal)
        if whole < self.nearest_yet - 3:
            self.nearest_yet, self.strays = whole, 0
        if far < self.best - 0.5 or far <= near:
            self.best, self.since = far, tick
        elif not self.turned and tick - self.since > STALLED_APPROACH_TICKS:
            self.astray()
        control = self.probe.control(self.pad)
        if control is None or control[0] == -1:
            return None
        yaw = math.atan2(there[1] - mine[1], there[0] - mine[0])
        if self.turned and self.round:      # (round what stands between: always so far off the straight way)
            yaw += math.radians(self.turned)
        elif self.turned:       # (another way: one heading, and another where it is blocked)
            if self.heading is None:
                self.heading, self.held = yaw + math.radians(self.turned), (tick, mine)
            elif tick - self.held[0] > HEADING_CHECK_TICKS:
                if math.dist(self.held[1], mine) < 0.5:
                    turn, _ = random_turn(self.chance)
                    self.heading += math.radians(turn)
                self.held = tick, mine
            yaw = self.heading
        pitch = (0.0 if self.turned
                 else math.degrees(math.atan2(there[2] - mine[2], math.dist(there[:2], mine[:2]) + 0.01)))
        off = angle_between(control[1], yaw)
        rise = pitch - angle_between(0.0, control[2])
        walk = steer(self.pad_line, self.axes, off, rise, 4, self.up, far > near or self.turned)
        if walk and self.was and math.dist(self.was, mine) < 0.05:
            self.pad_line("tap %s" % self.jump)
            self.leapt = tick
        self.was = mine
        return None if self.turned else off

    def astray(self):
        """Some steps another way, then straight on again."""
        ways = [random_turn(self.chance)[0] for _ in range(6)]
        self.turned = ways[0]
        self.round = close = bool(self.here) and math.dist(self.here[0], self.goal or self.here[1]) < 10
        # (to where nobody has walked yet, rather than round and round)
        if self.goal is not None and self.here and not close:
            mine, there = self.here
            straight = math.atan2(there[1] - mine[1], there[0] - mine[0])

            def distance_from_known_ground(turn):
                ahead = (tuple(m + 4 * f(straight + math.radians(turn)) for m, f in zip(mine, (math.cos, math.sin))) +
                         (mine[2],))
                return min((apart(place, ahead) for place in self.ground.places.values()), default=0.0)
            self.turned = max(ways, key=distance_from_known_ground)
        # (allow longer tries after failures, up to a limit, but keep the tries short for a goal that is close)
        self.until = (self.probe.tick +
                      int(self.chance.randint(40, 110) * (1 if close else min(1 + 0.5 * self.strays, 5))))
        self.heading = None
        self.strays += 1

    def stop(self):
        center_sticks(self.pad_line)


def explore(probe, done, most):
    """Walk through the level until DONE() is true or probe.now reaches the deadline MOST.
    Keep one heading until progress stops, then jump and turn.
    With a trail, treat a missing tick or position or a backward tick as a possible death or return to a save.
    Try a new heading and turn away from suspected drops."""
    axes, jump, up = walking_controls(probe)
    chance = random.Random(probe.pad)
    heading, last, edges, trail, side, ground, leapt = None, probe.tick, [], [], 1, ground_of(probe), -math.inf
    while not done() and probe.now < most:
        control, tick = probe.control(), probe.tick
        unit = Level(probe).object(control[0]) if control and tick is not None else None
        raw = read_block(probe.mem, unit + UNIT_PLACE, 12) if unit else None
        if tick is None or raw is None or trail and tick < last:
            if trail:
                high = [place for _, place in trail if place[2] > trail[-1][1][2] + 2]
                edges += high[-1:]
                heading, trail = heading + math.radians(RESTART_TURN_DEGREES), []
        if tick is not None and raw is not None:
            mine = struct.unpack("<3f", raw)
            heading = control[1] if heading is None else heading
            trail = (trail + [(tick, mine)])[-60:]
            ground.note(probe.pad, mine, tick - leapt < LEAP)
            for edge in edges:
                aside = angle_between(heading, math.atan2(edge[1] - mine[1], edge[0] - mine[0]))
                if math.dist(edge, mine) < 3 and abs(aside) < 60:
                    heading -= math.radians(math.copysign(75, aside or side))
            old = [place for at, place in trail if at <= tick - EXPLORATION_STALL_TICKS]
            if old and math.dist(old[-1], mine) < 1:
                turn, side = random_turn(chance)
                heading, trail = heading + math.radians(turn), []
                probe.pad_line("tap %s" % jump)
                leapt = tick
            off, rise = angle_between(control[1], heading), -angle_between(0.0, control[2])
            steer(probe.pad_line, axes, off, rise, 6, up, walk=True)
        last = tick if tick is not None else last
        yield lambda at=probe.now: done() or probe.now > at + 0.15
    center_sticks(probe.pad_line)


def read_in_one_tick(probe, unit):
    """Tries to read the game tick and the unit's state at the same moment.
    On a busy PC the game can advance between the two reads. Returns (tick, Level.carried(unit)),
    using the last pair if the clock changes on every attempt."""
    for _ in range(20):
        tick = probe.clock()
        got = Level(probe).carried(unit)
        if probe.clock() == tick:
            break
    return tick, got
