"""Test who can carry a flag, bomb or ball and how carrying it affects play.

A "thing" is a flag, a bomb or a ball, and THING is its object number. SIDE is the team that a flag or a bomb belongs
to, NEUTRAL for one that nobody owns, or the number of a ball.
Start with pick_up and drop_thing for taking and dropping an object.
outlast_round checks extra time while a flag or bomb stays in play.
run_ahead checks the speed of ordinary players, carriers and Juggernauts.
"""
import math
import struct

from measures.game import (
    ASSAULT, BASES, BOUNDS_APART, CARRIERS, CHARGE_AT, CLOCK_SLACK, CTF, FLAG_AWAY, GOALS_AT,
    GOAL_BOUNDS, JUGGERNAUT, NEAR_RULES, NEUTRAL, ODDBALL, OWN_AT, Level, carries_something, check_camouflage, held_by,
    player_for_pad, read_game, read_game_and_player, settings_of, slot_state, unit_of)
from measures.layout import ENGINE, SCENARIO, TICKS, WALK_MOST
from measures.profile import FIRE, INTERACT
from measures.variant import engine_of
from measures.walking import Walker, button_for, center_sticks, explore, feet, ground_of, read_in_one_tick
from runner.gamepads import PADS
from runner.memory import read_block, read_word

# c_juggernaut_engine::get_player_speed_multiplier reads setting 0x60
JUGGERNAUT_SPEEDS = {0: 0.75, 1: 1.0, 2: 1.5}
CARRIER_SPEEDS = {0: 0.75, 1: 1.0, 2: 1.25}
# in the engine's globals, the side of each base; in the scenario, the address of its markers; the bytes of one marker
BASE_SIDES, MARKERS, MARKER_SIZE = 0x10, 0x11c, 0x20
# in the rules' constants (NEAR_RULES): how close an eligible player must be to count as nearby
REACH = 0xd8
# the number of a type's setting for the seconds until a flag or a bomb that lies about goes home, and of that for extra time
RETURN_SETTING, EXTRA_SETTING = {CTF: 0x36, ASSAULT: 0x3d}, {CTF: 0x33, ASSAULT: 0x3c}
# c_ctf_assault_engine::get_round_ticks_remaining: what is left, for as long as somebody has a thing
EXTRA_SECONDS = 5
IN_THE_OPEN = 22.0         # how far from the place where it was taken a thing is let fall
WALK_CLEAR = 3             # how far beyond a thing's reach a player walks who has let it fall


def taken_by_team(engine, side, own):
    """Whether a player of team OWN picks up the flag or the bomb of team SIDE: a flag of another team, but the bomb of
    their own. The caller deals with things that nobody owns."""
    return side == own if engine == ASSAULT else side != own


def may_take(engine, side, own):
    """Whether a player of side OWN picks up a thing of SIDE: a ball, a thing nobody owns, another side's flag, its own
    bomb."""
    if engine == ODDBALL or side in (NEUTRAL, -1):
        return True
    return taken_by_team(engine, side, own)


def walk_and_take(probe):
    """Guide the player at this step's gamepad to the nearest flag, bomb or ball it may take, and have it take that.
    Gives (the player, how near it came, whether it has the thing)."""
    most, walker = probe.now + WALK_MOST - 30, Walker(probe, probe.pad)
    take = button_for(probe, INTERACT)
    me, near, had = None, math.inf, None
    while probe.now < most:
        got, me = read_game_and_player(probe)
        if me is None or got["finish"]:
            break
        level = Level(probe)
        had = carries_something(got, me)
        mine = level.carried(got["players"][me]["unit"])
        if had:
            break
        if not mine:
            yield probe.ticks(10)
            continue
        engine = engine_of(got["variant"])
        places = [level.position_of(thing) for thing, side, who in got["objectives"]
                  if who == -1 and may_take(engine, side, got["players"][me]["team"])]
        places = [p for p in places if p]
        if not places:
            yield probe.ticks(10)
            continue
        position = mine.position
        there = min(places, key=lambda p: math.dist(p, position))
        distance = math.dist(there, position)
        near = min(near, distance)
        walker.step(position, walker.via(position, there), 0.2)
        if distance < 1.2:
            probe.pad_line("down %s" % take)
            yield probe.ticks(20)
            probe.pad_line("up %s" % take)
        yield probe.ticks(4)
    walker.stop()
    return me, near, bool(had)


def pick_up(probe, seconds):
    """Guide the player at this step's gamepad to the nearest flag, bomb or ball the player may take.
    Check that the player picks it up, still carries it after SECONDS and has camouflage
    only when the game type enables it for carriers.
    After this step, {game runs N} tests the carrier's speed. Another player's {game hits N}
    tests how much damage the carrier takes."""
    began = probe.tick
    me, near, had = yield from walk_and_take(probe)
    took = (probe.tick - began) / TICKS
    out = [("the carrier", "it picks the thing up",
            "after %.0f s" % took if had else "no: %.1f from it at the nearest" % near, had)]
    if had:
        yield probe.ticks(int(seconds * TICKS))
        got, level = read_game(probe.mem, probe.at), Level(probe)
        values, engine = settings_of(got)
        setting = CARRIERS[engine].camouflage
        body, hides = level.carried(got["players"][me]["unit"]), bool(values[setting])
        kept = carries_something(got, me) and body is not None
        out.append(("the carrier", "has it after %d s" % seconds, "so" if kept else "no", kept))
        if kept:
            out.append(("the carrier's camouflage", "setting 0x%x %s" % (setting, "on" if hides else "off"),
                        *check_camouflage(body, hides)))
    probe.said(out)


def goals(probe, got, team, own):
    """Return the goals of TEAM's own bases if OWN is true, or those of the other sides that play if it is false.
    Each goal is (place, radius, how far it reaches down, how far it reaches up)."""
    engine, scenario = read_word(probe.mem, probe.at(ENGINE)), read_word(probe.mem, probe.at(SCENARIO))
    raw = read_block(probe.mem, engine, OWN_AT + CHARGE_AT)
    entries = read_word(probe.mem, scenario and scenario + MARKERS)
    plays, out = set(p["team"] for p in got["players"].values()), []
    for base, side in enumerate(struct.unpack_from("<%dh" % BASES, raw, BASE_SIDES) if raw and entries else ()):
        if side not in plays or (side == team) != own:
            continue
        for k, at in enumerate(GOALS_AT):
            marker, = struct.unpack_from("<h", raw, OWN_AT + at + 2 * base)
            place = read_block(probe.mem, entries + marker * MARKER_SIZE, 12) if marker != -1 else None
            if place:
                out.append((struct.unpack("<3f", place),) +
                           struct.unpack_from("<3f", raw, OWN_AT + GOAL_BOUNDS + k * BOUNDS_APART + 12 * base))
    return out


def nearest_goal(places, position):
    """Return the goal whose center is closest to POSITION, keeping the first in a tie."""
    return min(places, key=lambda goal: math.dist(goal[0], position))


def reach_of(probe):
    """Return the radius within which an eligible player counts as nearby (ctf_has_eligible_player_nearby).
    A nearby eligible player pauses the return timer of a dropped flag or unarmed bomb."""
    rules = read_word(probe.mem, Level(probe).rules + NEAR_RULES)
    return struct.unpack("<f", read_block(probe.mem, rules + REACH, 4))[0]


def let_fall(probe, walker, me, thing, side, units, look=lambda: False, back=None):
    """The player ME lets THING fall and walks UNITS away from it: (whether it fell, the seconds it was given until it
    goes home by itself or None, how far off the player came). A true word from LOOK ends the wait for a drop or the
    walk, but the player may try to drop it again. BACK: a place it walks to by a known way."""
    got = read_game(probe.mem, probe.at)
    if not got or me not in got["players"]:
        walker.stop()
        return False, None, 0.0
    level, fire, tries = Level(probe), button_for(probe, FIRE), 0
    # (player_perform_action_requests: the button that fires a weapon lets a thing fall that cannot be put away)
    while tries < 4 and carries_something(got, me):
        probe.pad_line("tap %s" % fire)
        tries, asked = tries + 1, probe.tick
        while carries_something(got, me) and probe.tick < asked + 3 * TICKS and not look():
            yield probe.ticks(3)
            got = read_game(probe.mem, probe.at) or got
    fell, spare = not carries_something(got, me), {"seconds": None, "off": 0.0}

    def gone():
        """Return True when the walk can stop.
        Stop if LOOK says so, the game or player is missing, the object is
        no longer away from home, or the player is far enough away.
        Record the first available return time and the latest distance in spare."""
        now = read_game(probe.mem, probe.at)
        if look() or not now or me not in now["players"]:
            return True
        state, left, _ = slot_state(probe, side)
        if state & FLAG_AWAY and spare["seconds"] is None and left >= 0:
            spare["seconds"] = left
        unit = now["players"][me]["unit"]
        at, mine = level.position_of(thing), level.carried(unit) if unit != -1 else None
        if at and mine:
            spare["off"] = math.dist(at, mine.position)
        return not state & FLAG_AWAY or spare["off"] >= units
    # The player has to walk away because a nearby eligible player pauses the return timer
    # (ctf_has_eligible_player_nearby). An armed bomb keeps counting down.
    end = probe.now + 30
    while fell and back and probe.now < end and not gone():
        mine = level.carried(unit_of(probe, me))
        if not mine or not walker.ground.route(mine.position, back):
            break
        walker.step(mine.position, walker.via(mine.position, back), 0.5)
        yield probe.ticks(3)
    if fell and not gone():
        yield from explore(probe, gone, probe.now + 60)
    walker.stop()
    return fell, spare["seconds"], spare["off"]


def way_home(values, engine, seconds):
    """The verdict on the SECONDS a flag or a bomb has as it falls."""
    asks = max(values[RETURN_SETTING[engine]], 0)
    return ("its way home", "setting 0x%x: %d s until it goes by itself" % (RETURN_SETTING[engine], asks),
            "none shown" if seconds is None else "%d s" % seconds, seconds is not None and asks - 2 <= seconds <= asks)


def walk_out(probe, me, start):
    """The player ME, who carries something, walks out of the base in which it stands at START, whichever way leads
    out."""
    level = Level(probe)

    def out():
        now = read_game(probe.mem, probe.at)
        mine = (level.carried(now["players"][me]["unit"])
                if now and me in now["players"] and now["players"][me]["unit"] != -1 else None)
        return (mine is None or not carries_something(now, me)
                or math.dist(mine.position[:2], start[:2]) >= IN_THE_OPEN)
    yield from explore(probe, out, probe.now + 70)


def set_out(probe, me, places):
    """Guide player ME out of the base if the nearest goal in PLACES is far away and has no known route.
    If the goal belongs to another side and the player knows no ground near it, try to guess
    its routes by turning the known routes at the home base half a circle."""
    got, level = read_game(probe.mem, probe.at), Level(probe)
    mine = level.carried(got["players"][me]["unit"]) if got and me in got["players"] else None
    if mine and places:
        position = mine.position
        there = nearest_goal(places, position)[0]
        ground = ground_of(probe)
        if math.dist(there, position) > 2 * IN_THE_OPEN and not ground.route(position, there):
            yield from walk_out(probe, me, position)
            home = [g[0] for g in goals(probe, got, got["players"][me]["team"], True)]
            if (home and there not in home
                    and min((math.dist(p[:2], there[:2]) for p in ground.places.values()), default=0) > 10):
                ground.turned_round(min(home, key=lambda p: math.dist(p, position)), there)


def drop_thing(probe, units):
    """The player at the step's gamepad, who carries a flag or a bomb, takes it out of the base it stood in, lets it
    fall and walks so many UNITS away: it lies there, and has its setting's seconds until it goes home by itself."""
    got, me = read_game_and_player(probe)
    walker, level = Walker(probe, probe.pad), Level(probe)
    values, engine = settings_of(got)
    (thing, side), start = held_by(got, me), level.carried(got["players"][me]["unit"])
    fell, seconds, off = False, None, 0.0
    if thing != -1 and start:       # (try to leave it in the open for whoever comes for it)
        yield from walk_out(probe, me, start.position)
        fell, seconds, off = yield from let_fall(probe, walker, me, thing, side, units)
    what = "flag" if engine == CTF else "bomb"
    probe.said([("the " + what, "it falls", "it lies there" if fell else "no " + what if thing == -1
                 else "the player still has it", fell), way_home(values, engine, seconds),
                ("the player", "walks %d units away from it" % units, "%.1f" % off, fell and off >= units)])


def step_aside(probe, got, me, place, walkers):
    """Move other local players away from the goal at PLACE so ME can reach it.
    Each call advances them one step. Keep WALKERS between calls. It maps
    gamepad numbers to walkers and drops each walker once the player clears
    the goal. Stop any remaining walkers when the approach ends."""
    level = Level(probe)
    for i, p in got["players"].items():
        pad = p["pad"]
        if i == me or not 0 <= pad < PADS or p["unit"] == -1:
            continue
        theirs = level.carried(p["unit"])
        if not theirs:
            continue
        position = theirs.position
        distance = math.dist(position, place)
        if pad not in walkers and distance < 2:
            walkers[pad] = Walker(probe, pad)
        if pad in walkers:
            if distance < 3:
                off = [a - b for a, b in zip(position, place)]
                size = math.hypot(*off[:2]) or 1.0
                walkers[pad].step(
                    position, (place[0] + 5 * off[0] / size, place[1] + 5 * off[1] / size, position[2]), 0.5)
            else:
                walkers.pop(pad).stop()


class HeldRound:
    """A round whose time runs out while THING, a flag or a bomb of SIDE, is held: when it was last held, when the round
    ended, and what its clock showed past its time."""

    def __init__(self, probe, thing, side):
        self.probe, self.level, self.thing, self.side = probe, Level(probe), thing, side
        got = read_game(probe.mem, probe.at)
        self.values, self.engine = settings_of(got)
        # The round is due to end at the tick in due. Setting 0xa is its time limit in seconds.
        self.number, self.due = got["round"], got["began"] + int(self.values[0xa] * TICKS)
        self.reach = reach_of(probe)
        self.last = self.ended = None
        self.clocks = set()

    def is_held(self, got):
        """Return True if the player at this step's gamepad carries any objective
        or if any player stands within reach of this one and may take it."""
        if carries_something(got, player_for_pad(got["players"], self.probe.pad)):
            return True
        at = self.level.position_of(self.thing)
        for player in got["players"].values() if at else ():
            unit = self.level.carried(player["unit"]) if player["unit"] != -1 else None
            if (unit and may_take(self.engine, self.side, player["team"])
                    and math.dist(unit.position, at) < self.reach):
                return True
        return False

    def over(self):
        """Record the first tick when the round appears to be over and return True from then on.
        While the round continues, record the latest tick that counts as holding the object.
        Also collect clock readings while it is held more than a second past the time limit."""
        got, tick = read_game(self.probe.mem, self.probe.at), self.probe.tick
        if self.ended is None and (not got or got["finish"] or got["going"] != 1 or got["round"] != self.number):
            self.ended = tick
        if self.ended is not None:
            return True
        if self.is_held(got):
            self.last = tick
            if tick > self.due + TICKS:
                self.clocks.add(got["clock"])
        return False

    def judge(self, seconds):
        """Return the verdicts on the round and the expected extra time in seconds.
        SECONDS is how long the player tries to hold the flag or bomb past the time limit.
        With extra time enabled, the round should end five seconds after the last observation
        that counts as holding it, but never before the time limit. Without extra time or
        without an observed hold, the expected end is the time limit."""
        due, last, ended, on = self.due, self.last, self.ended, bool(self.values[EXTRA_SETTING[self.engine]])
        more = max(0, last + EXTRA_SECONDS * TICKS - due) / TICKS if on and last is not None else 0.0
        past = None if ended is None else (ended - due) / TICKS
        out = [("the thing", "it is held as the time runs out", "no" if last is None else "until %.1f s %s" % (
            abs(last - due) / TICKS, "past it" if last > due else "before"),
                last is not None and last >= due - 2 * TICKS),
               ("the round", "setting 0x%x %s: %s" % (
                   EXTRA_SETTING[self.engine], "on" if on else "off",
                   "over %.1f s past its %d s, five after nobody has it or is near it" % (more, self.values[0xa]) if on
                   else "over with its %d s" % self.values[0xa]),
                "it goes on" if past is None else "over %.1f s past them" % past,
                past is not None and abs(past - more) <= CLOCK_SLACK and (not on or past > seconds))]
        if on:
            out.append(("its clock", "%d s, for as long as it is held" % EXTRA_SECONDS,
                        " ".join(map(str, sorted(self.clocks))) or "not seen",
                        bool(self.clocks) and self.clocks <= {EXTRA_SECONDS - 1, EXTRA_SECONDS}))
        return out, more


def outlast_round(probe, seconds):
    """The player at the step's gamepad, who carries a flag or a bomb, keeps it until the round's time is over and
    SECONDS more, then lets it fall and walks off. With setting 0x33 or 0x3c, the game resets the clock to five
    seconds in the last five seconds of the round while somebody carries a thing, an eligible player stands
    near it or a bomb is planted. Otherwise the clock counts down. A winning score can still end the round.
    Without extra time the clock runs out at the time limit."""
    got, me = read_game_and_player(probe)
    thing, side = held_by(got, me)
    if thing == -1:
        probe.said([("the thing", "it is held as the time runs out", "no", False)])
        return
    held = HeldRound(probe, thing, side)
    while not held.over() and probe.tick < held.due + seconds * TICKS:
        yield probe.ticks(2)
    if not held.over():
        yield from let_fall(probe, Walker(probe, probe.pad), me, thing, side, held.reach + WALK_CLEAR, held.over)
        end = probe.now + 40
        while not held.over() and probe.now < end:
            yield probe.ticks(2)
    verdicts, more = held.judge(seconds)
    if held.ended is not None and probe.seen.games:
        probe.seen.games[-1]["extra"] = more        # (what the end's own verdict on the clock goes by)
    probe.said(verdicts)


def run_ahead(probe, seconds):
    """Run ahead for SECONDS, turn when blocked and check the player's speed.
    Use the second fastest sample over a third of a second when there are at
    least three samples. A position can be a tick old and make one sample
    too fast. With fewer samples, use the fastest speed seen.
    Divide the first run's speed by its multiplier to get the base speed.
    Setting 0x60 gives a Juggernaut a multiplier of 0.75, 1 or 1.5.
    A carrier uses the speed setting for the object carried."""
    axes, _ = feet(probe)
    got, me = read_game_and_player(probe)
    best = 0.0
    unit, end = got["players"][me]["unit"], probe.tick + seconds * TICKS
    values, engine = settings_of(got)
    quick = JUGGERNAUT_SPEEDS[values[0x60]] if engine == JUGGERNAUT and got["juggernauts"] >> me & 1 else 1.0
    if carries_something(got, me):
        quick = CARRIER_SPEEDS[values[CARRIERS[engine].speed]]
    probe.pad_line("stick %s 0 1" % axes["ahead"][0])
    turning, each = False, []
    while probe.tick < end:
        tick, before = read_in_one_tick(probe, unit)
        yield probe.ticks(10)
        then, after = read_in_one_tick(probe, unit)
        if not before or not after or then <= tick:
            break
        speed = math.dist(before.position[:2], after.position[:2]) * TICKS / (then - tick)
        each.append(speed)
        best = max(best, speed)
        if (speed < 0.5 * best or speed < 0.5) != turning:
            turning = not turning
            probe.pad_line("stick %s %d 0" % (axes["turn"][0], turning))
    center_sticks(probe.pad_line)
    yield probe.ticks(5)
    best = sorted(each)[-2] if len(each) > 2 else best
    first = probe.kept.setdefault("speed", best / quick)
    probe.said([("speed", "%g times the first one's" % quick, "%.2f a second, %.2f times" % (best, best / (first or 1)),
                 best > 0.5 and abs(best / (first or 1) - quick) < 0.12)])
