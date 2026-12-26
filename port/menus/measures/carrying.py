"""Steps with a hill, a flag, a bomb or a ball: who may take it, how far it is brought, and when it goes home."""
import math
import struct

from measures.game import (
    ARMED, ASSAULT, BASES, BOUNDS_APART, CARRIERS, CHARGE_AT, CLOCK_SLACK, CTF, FLAG_AWAY, GOALS_AT, GOAL_BOUNDS,
    HILL_HIDES, JUGGERNAUT, NEAR_RULES, NEUTRAL, ODDBALL, OWN_AT, PLANTED, Level, carries_something, has_teams,
    held_by, in_hill, player_at, read_game, settings_of, slot_state, unit_of)
from measures.layout import ENGINE, PROBE_MOST, SCENARIO, TICKS, WALK_MOST
from measures.walking import Walker, explore, feet, ground_of, read_in_one_tick
from runner.facts import VARIANT_ENGINE
from runner.gamepads import BUTTONS
from runner.memory import read_block, read_word

# c_juggernaut_engine::get_player_speed_multiplier reads setting 0x60
JUGGERNAUT_SPEEDS = {0: 0.75, 1: 1.0, 2: 1.5}
CARRIER_SPEEDS = {0: 0.75, 1: 1.0, 2: 1.25}
# (ctf_search_team_goals: nearer than that to a goal)
BASE_SIDES, MARKERS, MARKER_SIZE, GOAL_NEAR = 0x10, 0x11c, 0x20, 1.0
# in the rules' constants (NEAR_RULES): from how far off a thing is taken
REACH = 0xd8
# a type's setting for a touch of a flag's own side, or a bomb's other one, for the seconds one that lies about has, and
# for extra time
TOUCHES, LIES_FOR, EXTRA = {1: 0x34, 9: 0x5c}, {1: 0x36, 9: 0x3d}, {1: 0x33, 9: 0x3c}
# c_game_engine_markers::get_round_ticks_remaining: what is left, for as long as somebody has a thing
EXTRA_SECONDS = 5


def hill_points(values, teams, sides, inside, seconds):
    """The points each player of SIDES (player: team) must have made in so many SECONDS in which those INSIDE stood in
    the hill, one lot for each that is counted together: ((players), points). hill_update_scores: a point a second; with
    setting 0x26 only while a single side is in it; of a team in it one player at a time has the point, and each with
    0x27."""
    apart = [[i] for i in sorted(inside)] if not teams else [
        [i for i in sorted(inside) if sides[i] == t] for t in sorted(set(sides[i] for i in inside))]
    counts = 0 if values[0x26] and len(apart) > 1 else 1
    lots = [(tuple(lot), seconds * counts) for lot in apart] if not (teams and values[0x27]) else [
        ((i,), seconds * counts) for lot in apart for i in lot]
    return lots + [((i,), 0) for i in sorted(sides) if i not in inside]


def stand_in_hill(probe, seconds):
    """The player at the step's gamepad walks into the hill and stands there for so many SECONDS: what each player's
    score gains meanwhile, by who stands in it (hill_points), and whether this one is hidden by setting 0x65 or 0x15."""
    most, walker, got, me = probe.now + PROBE_MOST - 60 - seconds, Walker(probe, probe.pad), None, None
    began, there = probe.tick, None
    while probe.now < most:
        got, me = read_game(probe.mem, probe.at), player_at(probe)
        if not got or me is None or got["finish"]:
            break
        mine = Level(probe).carried(got["players"][me]["unit"]) if got["players"][me]["unit"] != -1 else None
        if mine is None:
            yield probe.ticks(10)
            continue
        there = got["middle"]
        # (inside, and well away from its edge: the other player may push)
        if in_hill(got, me) and math.dist(mine[4][:2], there[:2]) < 0.6 * there[3]:
            break
        walker.step(mine[4], there[:3], 0.3)
        yield probe.ticks(4)
    walker.stop()
    came = bool(got and me in got["players"] and in_hill(got, me))
    out = [("the hill", "it walks into it",
            "after %.0f s" % ((probe.tick - began) / TICKS) if came else "it did not come there", came)]
    if came:
        yield probe.ticks(20)           # (it stands still by then, and a camouflage has come up)
        first = got = read_game(probe.mem, probe.at)
        start, moved, inside = probe.tick, False, None
        while got and probe.tick < start + seconds * TICKS:
            now = sorted(i for i in got["players"] if in_hill(got, i))
            moved, inside = moved or inside not in (None, now), now
            last, end = got, probe.tick
            yield probe.ticks(3)
            got = read_game(probe.mem, probe.at)
        took, (values, engine) = (end - start) / TICKS, settings_of(first)
        teams = has_teams(values, engine)
        gains = dict((i, last["players"][i]["score"] - p["score"]) for i, p in first["players"].items()
                     if i in last["players"])
        lots = hill_points(values, teams, dict((i, p["team"]) for i, p in first["players"].items()), inside, took)
        out.append(("in the hill", "nobody comes or goes meanwhile",
                    "player%s %s" % ("" if len(inside) == 1 else "s", " ".join(str(i + 1) for i in inside)) +
                    (", not all the time" if moved else ""),
                    not moved and me in inside))
        out.append(("the hill's points", "settings 0x26 at %d, 0x27 at %d%s: %s" % (
            values[0x26], values[0x27], ", teams" if teams else "", ", ".join(
                "%.0f for %s" % (points, " and ".join("player %d" % (i + 1) for i in lot)) for lot, points in lots)),
                    "%s in %.1f s" %
                    (", ".join("%d for player %d" % (n, i + 1) for i, n in sorted(gains.items())), took),
                    all(abs(sum(gains.get(i, 0) for i in lot) - points) <= (1.5 if points else 0)
                        for lot, points in lots)))
        body = Level(probe).carried(last["players"][me]["unit"])
        hides = bool(values[HILL_HIDES] or values[0x15])
        out.append(("camouflage in the hill", "setting 0x%x %s" % (HILL_HIDES, "on" if values[HILL_HIDES] else "off"),
                    "%.2f" % body[1] if body else "no player",
                    body is not None and (body[1] > 0.5 if hides else body[1] < 0.05)))
    probe.said(out)


def may_take(engine, side, own):
    """Whether a player of side OWN picks up a thing of SIDE: a ball, a thing nobody owns, another side's flag, its own
    bomb."""
    return engine == ODDBALL or side in (NEUTRAL, -1) or (side == own) == (engine == ASSAULT)


def pick_up(probe, seconds):
    """The player at the step's gamepad goes to the nearest flag, bomb or ball it may take, picks it up and keeps it for
    so many SECONDS: its camouflage comes with the type's setting for a carrier and not without. A setting of the
    carrier's speed is {game runs N}'s after this step, and one of the harm it takes another player's {game hits N}."""
    most, walker = probe.now + WALK_MOST - 30, Walker(probe, probe.pad)
    take = BUTTONS[feet(probe)[1]["actions"][2]]
    began, near, had = probe.tick, math.inf, None
    while probe.now < most:
        got, level, me = read_game(probe.mem, probe.at), Level(probe), player_at(probe)
        if not got or me is None or got["finish"]:
            break
        had = carries_something(got, me)
        mine = level.carried(got["players"][me]["unit"])
        if had or not mine:
            if had:
                break
            yield probe.ticks(10)
            continue
        engine, = struct.unpack_from("<i", got["variant"], VARIANT_ENGINE)
        places = [level.place(thing) for thing, side, who in got["objectives"]
                  if who == -1 and may_take(engine, side, got["players"][me]["team"])]
        places = [p for p in places if p]
        if not places:
            yield probe.ticks(10)
            continue
        there = min(places, key=lambda p: math.dist(p, mine[4]))
        near = min(near, math.dist(there, mine[4]))
        walker.step(mine[4], walker.via(mine[4], there), 0.2)
        if math.dist(there, mine[4]) < 1.2:
            probe.pad_line("down %s" % take)
            yield probe.ticks(20)
            probe.pad_line("up %s" % take)
        yield probe.ticks(4)
    walker.stop()
    took = (probe.tick - began) / TICKS
    out = [("the carrier", "it picks the thing up",
            "after %.0f s" % took if had else "no: %.1f from it at the nearest" % near, bool(had))]
    if had:
        yield probe.ticks(int(seconds * TICKS))
        got, level = read_game(probe.mem, probe.at), Level(probe)
        values, engine = settings_of(got)
        body, hides = level.carried(got["players"][me]["unit"]), bool(values[CARRIERS[engine][1]])
        kept = carries_something(got, me) and body is not None
        out.append(("the carrier", "has it after %d s" % seconds, "so" if kept else "no", kept))
        if kept:
            out.append(("the carrier's camouflage", "setting 0x%x %s" % (CARRIERS[engine][1], "on" if hides else "off"),
                        "%.2f" % body[1], body[1] > 0.5 if hides else body[1] < 0.05))
    probe.said(out)


IN_THE_OPEN = 22.0         # how far the carrier walks from its starting place to get out of a base


def goals(probe, got, team, own):
    """The goals of TEAM's bases (OWN), or of those of the other sides that play: [(place, radius, how far down, how far
    up)]."""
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


def let_fall(probe, walker, me, thing, side, units, look=lambda: False, back=None):
    """The player ME lets THING fall and walks UNITS away from it: (whether it fell, the seconds it was given until it
    goes home by itself or None, how far off the player came). A true word from LOOK ends the wait for a drop or the
    walk, but the player may try to drop it again. BACK: a place it walks to by a known way."""
    level, fire, tries, got = Level(probe), BUTTONS[feet(probe)[1]["actions"][7]], 0, read_game(probe.mem, probe.at)
    # (player_apply_unit_action: the button that fires a weapon lets a thing fall that cannot be put away)
    while tries < 4 and carries_something(got, me):
        probe.pad_line("tap %s" % fire)
        tries, asked = tries + 1, probe.tick
        while carries_something(got, me) and probe.tick < asked + 3 * TICKS and not look():
            yield probe.ticks(3)
            got = read_game(probe.mem, probe.at) or got
    fell, spare = not carries_something(got, me), {"seconds": None, "off": 0.0}

    def gone():
        """One look: the seconds it was given, and whether the player is far enough from it (or it lies there no
        more)."""
        now = read_game(probe.mem, probe.at)
        if look() or not now or me not in now["players"]:
            return True
        state, left, _ = slot_state(probe, side)
        if state & FLAG_AWAY and spare["seconds"] is None and left >= 0:
            spare["seconds"] = left
        unit = now["players"][me]["unit"]
        at, mine = level.place(thing), level.carried(unit) if unit != -1 else None
        if at and mine:
            spare["off"] = math.dist(at, mine[4])
        return not state & FLAG_AWAY or spare["off"] >= units
    # (its time stands still while somebody who may take it is near it: ctf_has_eligible_player_nearby)
    end = probe.now + 30
    while fell and back and probe.now < end and not gone():
        mine = level.carried(unit_of(probe, me))
        if not mine or not walker.ground.route(mine[4], back):
            break
        walker.step(mine[4], walker.via(mine[4], back), 0.5)
        yield probe.ticks(3)
    if fell and not gone():
        yield from explore(probe, gone, probe.now + 60)
    walker.stop()
    return fell, spare["seconds"], spare["off"]


def way_home(values, engine, seconds):
    """The verdict on the SECONDS a flag or a bomb has as it falls."""
    asks = max(values[LIES_FOR[engine]], 0)
    return ("its way home", "setting 0x%x: %d s until it goes by itself" % (LIES_FOR[engine], asks),
            "none shown" if seconds is None else "%d s" % seconds, seconds is not None and asks - 2 <= seconds <= asks)


def walk_out(probe, me, start):
    """The player ME, who carries something, walks out of the base in which it stands at START, whichever way leads
    out."""
    level = Level(probe)

    def out():
        now = read_game(probe.mem, probe.at)
        mine = (level.carried(now["players"][me]["unit"])
                if now and me in now["players"] and now["players"][me]["unit"] != -1 else None)
        return mine is None or not carries_something(now, me) or math.dist(mine[4][:2], start[:2]) >= IN_THE_OPEN
    yield from explore(probe, out, probe.now + 70)


def set_out(probe, me, places):
    """The player ME comes out of a base first if the goals of PLACES are far off and no known way leads to one."""
    got, level = read_game(probe.mem, probe.at), Level(probe)
    mine = level.carried(got["players"][me]["unit"]) if got and me in got["players"] else None
    if mine and places:
        there = min((g[0] for g in places), key=lambda p: math.dist(p, mine[4]))
        ground = ground_of(probe)
        if math.dist(there, mine[4]) > 2 * IN_THE_OPEN and not ground.route(mine[4], there):
            yield from walk_out(probe, me, mine[4])
            home = [g[0] for g in goals(probe, got, got["players"][me]["team"], True)]
            if (home and there not in home
                    and min((math.dist(p[:2], there[:2]) for p in ground.places.values()), default=0) > 10):
                ground.turned_round(min(home, key=lambda p: math.dist(p, mine[4])), there)


def drop_flag(probe, units):
    """The player at the step's gamepad, who carries a side's flag, takes it out of the base it stood in, lets it fall
    and walks so many UNITS away: it lies there, and has setting 0x36's seconds until it goes home by itself."""
    me, walker, level = player_at(probe), Walker(probe, probe.pad), Level(probe)
    got = read_game(probe.mem, probe.at)
    values, engine = settings_of(got)
    (thing, side), start = held_by(got, me), level.carried(got["players"][me]["unit"])
    fell, seconds, off = False, None, 0.0
    if thing != -1 and start:       # (no wall is between it and who comes for it then)
        yield from walk_out(probe, me, start[4])
        fell, seconds, off = yield from let_fall(probe, walker, me, thing, side, units)
    probe.said([("the flag", "it falls",
                 "it lies there" if fell else "no flag" if thing == -1 else "the player still has it", fell),
                way_home(values, engine, seconds),
                ("the player", "walks %d units away from it" % units, "%.1f" % off, fell and off >= units)])


def arm_bomb(probe, seconds_or_points, whole):
    """The player at the step's gamepad, who carries a bomb, goes to the other side's goal, where it is armed while its
    carrier stands within the goal's reach. With WHOLE it stays until it is, which takes setting 0x3f's seconds, puts it
    down, and gains so many points once it goes off. Else it stays for so many seconds and lets it fall: the charge
    stays with setting 0x61 and is gone without it."""
    got, walker, began = read_game(probe.mem, probe.at), Walker(probe, probe.pad), probe.tick
    me, values = player_at(probe), settings_of(got)[0]
    thing, side = held_by(got, me)
    points = got["players"][me]["score"]
    first, charge, near = None, -1, math.inf
    if thing != -1:
        most = math.inf if whole else seconds_or_points * TICKS
        first, charge, near = yield from charge_bomb(probe, walker, me, side, most)
    out = [("the bomb", "its carrier comes to the other side's goal",
            "after %.0f s" % ((probe.tick - began) / TICKS) if first is not None else "no bomb" if thing == -1
            else "%.1f from it at the nearest" % near,
            first is not None)]
    if first is not None and whole:
        out += yield from plant_bomb(probe, walker, me, side, first, values[0x3f], points, seconds_or_points)
    elif first is not None:
        out += yield from drop_charged_bomb(probe, walker, me, thing, side, charge)
    probe.said(out)


def charge_bomb(probe, walker, me, side, most):
    """Brings SIDE's bomb to the other side's goal and stands there until it is armed, or has MOST ticks of its charge.
    Gives (the tick at which its charge began, or None; the charge; how near the player came)."""
    level, late, aside = Level(probe), probe.now + WALK_MOST - 80, {}
    got = read_game(probe.mem, probe.at)
    team = got["players"][me]["team"]
    first, charge, near = None, -1, math.inf
    yield from set_out(probe, me, goals(probe, got, team, False))
    while probe.now < late:
        got = read_game(probe.mem, probe.at)
        state, _, now = slot_state(probe, side)
        # (once it is armed the next tick plants it, if the player stands near enough: both may lie between two looks)
        if state & (ARMED | PLANTED) or not got or got["finish"] or not carries_something(got, me):
            break
        # (the tick at which it began, by the charge it has: outside it loses three ticks for each)
        if now >= 0 and (first is None or now < charge):
            first = probe.tick - now
        first, charge = first if now >= 0 else None, now
        if charge >= most:
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, False)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        place, reach, down, up = min(places, key=lambda g: math.dist(g[0], mine[4]))
        near = min(near, math.dist(place, mine[4]))
        step_aside(probe, got, me, place, aside)
        if math.dist(place[:2], mine[4][:2]) < 0.6 * reach and -down < mine[4][2] - place[2] < up:
            walker.stop()
        else:
            walker.step(mine[4], walker.via(mine[4], place), 0.2)
        yield probe.ticks(2)
    for one in [walker] + list(aside.values()):
        one.stop()
    return first, charge, near


def drop_charged_bomb(probe, walker, me, thing, side, charge):
    """The player lets its bomb fall and walks off: what is left of its CHARGE, and the seconds until it goes home."""
    got = read_game(probe.mem, probe.at)
    values, engine = settings_of(got) if got else ({}, None)
    home = goals(probe, got, got["players"][me]["team"], True) if got else []
    fell, lay, off = yield from let_fall(probe, walker, me, thing, side, 6, back=home[0][0] if home else None)
    _, _, now = slot_state(probe, side)
    keeps = bool(values[0x61])
    return [("the bomb", "it falls", "it lies there" if fell else "the player still has it", fell),
            ("its charge", "setting 0x61 %s: %s" % (("on", "it stays") if keeps else ("off", "it is gone")),
             "%s where it had %d ticks" % ("none" if now < 0 else "%d ticks" % now, charge),
             fell and (now >= charge if keeps else now == -1)),
            way_home(values, engine, lay),
            ("the player", "walks 6 units away from it", "%.1f" % off, fell and off >= 6)]


def plant_bomb(probe, walker, me, side, first, asks, points, more):
    """A bomb whose charge began at the tick FIRST and takes ASKS seconds is armed; its carrier steps on the goal's
    middle, where it is planted, and it goes off after its fuse: MORE points beside the POINTS its planter had."""
    level, took = Level(probe), (probe.tick - first) / TICKS
    armed = bool(slot_state(probe, side)[0] & (ARMED | PLANTED))
    out = [("arming it", "setting 0x3f: %d s" % asks, "after %.1f s" % took if armed else "not in %.0f s" % took,
            armed and abs(took - asks) <= 0.5)]
    planted, late, state = None, probe.now + 60, 0
    while armed and probe.now < late:
        got, (state, left, _) = read_game(probe.mem, probe.at), slot_state(probe, side)
        if not got or got["finish"] or not state & FLAG_AWAY:
            break
        if state & PLANTED and planted is None:
            planted = probe.tick, left
            walker.stop()
        player = got["players"][me]
        mine = level.carried(player["unit"]) if player["unit"] != -1 else None
        if planted is None and mine and carries_something(got, me):
            walker.step(mine[4], min((g[0] for g in goals(probe, got, player["team"], False)),
                                     key=lambda p: math.dist(p, mine[4])),
                        0.2)
        yield probe.ticks(2)
    walker.stop()
    gone, ended = armed and not state & FLAG_AWAY, probe.tick
    yield probe.ticks(15)
    got = read_game(probe.mem, probe.at)
    has = got["players"][me]["score"] - points if got and me in got["players"] else None
    if planted:
        after = "gone %.1f s later" % ((ended - planted[0]) / TICKS) if gone else "and still there"
        shows = "planted with a fuse of %d s, %s" % (planted[1], after)
    else:
        # (on a slow machine it may be planted and gone between two looks: its point tells it from one that was only
        # sent home)
        shows = "gone, and seen by its point only" if gone and has == more else "not planted"
    return (out + [("the bomb", "it is planted at the goal, and goes off", shows,
                    gone and (planted is not None or has == more)),
                   ("the point", "%d for who planted it" % more, "%s" % has, has == more)])


def step_aside(probe, got, me, place, walkers):
    """Another player of this screen who stands on the goal at PLACE, where ME is to go, walks off it: one step of it;
    WALKERS has whoever does so."""
    level = Level(probe)
    for i, p in got["players"].items():
        theirs = level.carried(p["unit"]) if i != me and 0 <= p["local"] < 4 and p["unit"] != -1 else None
        if theirs and p["local"] not in walkers and math.dist(theirs[4], place) < 2:
            walkers[p["local"]] = Walker(probe, p["local"])
        if p["local"] in walkers and theirs:
            if math.dist(theirs[4], place) < 3:
                off = [a - b for a, b in zip(theirs[4], place)]
                size = math.hypot(*off[:2]) or 1.0
                walkers[p["local"]].step(
                    theirs[4], (place[0] + 5 * off[0] / size, place[1] + 5 * off[1] / size, theirs[4][2]), 0.5)
            else:
                walkers.pop(p["local"]).stop()


def bring_home(probe, seconds):
    """The player at the step's gamepad, who carries the other side's flag, brings it to its own goal: a point for it,
    and the flag is home again; in a game with a flag for each side, with setting 0x35 and its own flag away,
    there is none, however long it
    stands there (SECONDS)."""
    me, walker, level, began = player_at(probe), Walker(probe, probe.pad), Level(probe), probe.tick
    got, most = read_game(probe.mem, probe.at), probe.now + WALK_MOST - 30
    values = settings_of(got)[0]
    (thing, side), team, points = held_by(got, me), got["players"][me]["team"], got["players"][me]["score"]
    there, near, away, barred, aside = None, math.inf, None, None, {}
    if thing != -1:
        yield from set_out(probe, me, goals(probe, got, team, True))
    while thing != -1 and probe.now < most:
        got = read_game(probe.mem, probe.at)
        if not got or got["finish"] or not carries_something(got, me):
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, True)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        place = min((g[0] for g in places), key=lambda p: math.dist(p, mine[4]))
        far, now = math.dist(place, mine[4]), got["flags"][team][0]
        near, away = min(near, far), now if away is None or far >= GOAL_NEAR else away or now
        barred = bool(values[0x35]) and away and values[0x32] not in (1, 2)
        step_aside(probe, got, me, place, aside)
        if far < 0.8 * GOAL_NEAR:
            there = probe.tick if there is None else there
            walker.stop()
            if probe.tick - there >= seconds * TICKS:
                break
        else:
            walker.step(mine[4], walker.via(mine[4], place), 0.2)
        yield probe.ticks(3)
    for one in [walker] + list(aside.values()):
        one.stop()
    yield probe.ticks(10)
    got = read_game(probe.mem, probe.at)
    has = got["players"][me]["score"] - points if got and me in got["players"] else None
    came = there is not None or near < GOAL_NEAR or bool(has)
    keeps = bool(got) and carries_something(got, me)
    home = bool(got) and thing != -1 and not slot_state(probe, side)[0] & FLAG_AWAY
    out = [("the flag", "its carrier comes to its own goal",
            "after %.0f s" % ((probe.tick - began) / TICKS) if came else "no flag" if thing == -1
            else "%.1f from it at the nearest" % near,
            came)]
    if came:
        out.append(("the point", "setting 0x35 %s, its own flag %s: %s" % (
            "on" if values[0x35] else "off", "away" if away else "at home", "none" if barred else "one"), "%s, %s" % (
                has, "it still has the flag after %.1f s there" % ((probe.tick - there) / TICKS) if keeps and there
                     else "the flag is home" if home else "the flag is gone from it"),
                    has == 0 and keeps and there is not None if barred else has == 1 and home))
    probe.said(out)


def outlast_round(probe, seconds):
    """The player at the step's gamepad, who carries a flag or a bomb, keeps it until the round's time is over and
    SECONDS more, then lets it fall and walks off: with setting 0x33 or 0x3c the round goes on for as long as somebody
    has a thing or stands near one he may take, with five seconds on its clock, and is over five seconds after that.
    Without it the round ends with its time."""
    me, walker, level = player_at(probe), Walker(probe, probe.pad), Level(probe)
    got = read_game(probe.mem, probe.at)
    values, engine = settings_of(got)
    (thing, side), on = held_by(got, me), bool(values[EXTRA[engine]])
    due, number = got["began"] + int(values[0xa] * TICKS), got["round"]
    reach = struct.unpack("<f", read_block(probe.mem, read_word(probe.mem, level.rules + NEAR_RULES) + REACH, 4))[0]
    seen = {"last": None, "ended": None, "clocks": set()}

    def over():
        """One look: whether the round is over, and else whether there is a reason for it to go on, and its clock past
        its time."""
        now = read_game(probe.mem, probe.at)
        if seen["ended"] is None and (not now or now["finish"] or now["going"] != 1 or now["round"] != number):
            seen["ended"] = probe.tick
        if seen["ended"] is not None:
            return True
        at, reason = level.place(thing), carries_something(now, me)
        for p in now["players"].values() if not reason and at else ():
            mine = level.carried(p["unit"]) if p["unit"] != -1 else None
            takes_it = side == NEUTRAL or (p["team"] == side) == (engine == ASSAULT)
            reason = reason or bool(mine) and takes_it and math.dist(mine[4], at) < reach
        if reason:
            seen["last"] = probe.tick
        if probe.tick > due + TICKS and reason:
            seen["clocks"].add(now["clock"])
        return False
    while thing != -1 and not over() and probe.tick < due + seconds * TICKS:
        yield probe.ticks(2)
    if thing != -1 and not over():
        yield from let_fall(probe, walker, me, thing, side, reach + 3, over)
        end = probe.now + 40
        while not over() and probe.now < end:
            yield probe.ticks(2)
    walker.stop()
    last, ended = seen["last"], seen["ended"]
    asks = max(due, last + EXTRA_SECONDS * TICKS) if on and last is not None else due
    out = [("the thing", "it is held as the time runs out",
            "no" if thing == -1 or last is None
            else "until %.1f s %s" % (abs(last - due) / TICKS, "past it" if last > due else "before"),
            last is not None and last >= due - 2 * TICKS)]
    out.append(("the round", "setting 0x%x %s: %s" % (
        EXTRA[engine], "on" if on else "off",
        "over %.1f s past its %d s, five after nobody has it or is near it" % ((asks - due) / TICKS, values[0xa]) if on
        else "over with its %d s" % values[0xa]),
                "it goes on" if ended is None else "over %.1f s past them" % ((ended - due) / TICKS),
                ended is not None and abs(ended - asks) <= CLOCK_SLACK * TICKS
                and (not on or ended > due + seconds * TICKS)))
    if on:
        out.append(("its clock", "%d s, for as long as it is held" % EXTRA_SECONDS,
                    " ".join(map(str, sorted(seen["clocks"]))) or "not seen",
                    bool(seen["clocks"]) and seen["clocks"] <= {EXTRA_SECONDS - 1, EXTRA_SECONDS}))
    if ended is not None and probe.rules.games:
        probe.rules.games[-1]["extra"] = (asks - due) / TICKS
    probe.said(out)


def send_home(probe, seconds):
    """The player at the step's gamepad goes to its own side's flag where that lies about, and stands at it for so many
    SECONDS: with setting 0x34 its touch sends the flag home at once, and without it the flag waits for its time. A bomb
    is sent home by the other side, with setting 0x5c."""
    me, walker, level, began = player_at(probe), Walker(probe, probe.pad), Level(probe), probe.tick
    most = probe.now + WALK_MOST - 90
    got = read_game(probe.mem, probe.at)
    (values, engine), team = settings_of(got), got["players"][me]["team"]
    thing, side = next(((t, s) for t, s, who in got["objectives"]
                        if who == -1 and s != NEUTRAL and (s == team) == (engine == CTF)),
                       (-1, team))
    away, touch, what = got["flags"][side][0], TOUCHES[engine], "the flag" if engine == CTF else "the bomb"
    lay, there, left = away and thing != -1, None, None
    last = got["flags"][side][1]                     # the seconds it had when it was last seen
    while lay and probe.now < most:
        got = read_game(probe.mem, probe.at)
        away, now = got["flags"][side]
        if not away:
            break
        last = now
        at, unit = level.place(thing), got["players"][me]["unit"]
        mine = level.carried(unit) if unit != -1 else None
        if at and mine:
            near = math.dist(at, mine[4]) < 0.7
            if there is None and near:
                there, left = probe.tick, now
            if there is not None and probe.tick - there > seconds * TICKS:
                break
            walker.step(mine[4], walker.via(mine[4], at), 0.2)
        yield probe.ticks(3)
    walker.stop()
    touched = None if there is None else (probe.tick - there) / TICKS
    out = [(what, "lies away from its home", "so" if lay else "no", lay)]
    whose = "a touch of %s side" % ("its own" if engine == CTF else "the other")
    if values[touch]:
        # (the touch counts from farther off than the flag's middle, so the player may never stand on it)
        out.append((whose, "setting 0x%x on: it goes home at once" % touch,
                    "it is still there" if away else "home with %d s left" % last, not away and last > 1))
    else:
        out.append((whose, "setting 0x%x off: nothing" % touch,
                    "not reached" if touched is None
                    else "%s after %.1f s at it" % ("still there" if away else "gone", touched),
                    touched is not None and touched >= min(seconds, left) - 1))
        start, stood = probe.tick, last
        while away and probe.tick < start + (max(stood, 0) + 15) * TICKS:
            yield probe.ticks(5)
            got = read_game(probe.mem, probe.at)
            away = got["flags"][side][0] if got else False
        took = (probe.tick - start) / TICKS
        out.append(("its way home", "by itself, once its %d s are over" % stood,
                    "still away" if away else "after %.1f s" % took, not away and abs(took - stood) <= 2.5))
    probe.said(out)


def run_ahead(probe, seconds):
    """The player at the step's gamepad runs ahead for so many SECONDS, turning where a wall holds it. The second
    quickest third of a second counts (a place may be a tick old, which makes one of them quicker than the player was):
    a juggernaut's is 0.75, 1 or 1.5 times (setting 0x60) the first run's speed with its multiplier taken out."""
    axes, _ = feet(probe)
    got, me, best = read_game(probe.mem, probe.at), player_at(probe), 0.0
    unit, end = got["players"][me]["unit"], probe.tick + seconds * TICKS
    values, engine = settings_of(got)
    quick = JUGGERNAUT_SPEEDS[values[0x60]] if engine == JUGGERNAUT and got["juggernauts"] >> me & 1 else 1.0
    if carries_something(got, me):
        quick = CARRIER_SPEEDS[values[CARRIERS[engine][0]]]
    probe.pad_line("stick %s 0 1" % axes["ahead"][0])
    turning, each = False, []
    while probe.tick < end:
        tick, before = read_in_one_tick(probe, unit)
        yield probe.ticks(10)
        then, after = read_in_one_tick(probe, unit)
        if not before or not after or then <= tick:
            break
        speed = math.dist(before[4][:2], after[4][:2]) * TICKS / (then - tick)
        each.append(speed)
        best = max(best, speed)
        if (speed < 0.5 * best or speed < 0.5) != turning:
            turning = not turning
            probe.pad_line("stick %s %d 0" % (axes["turn"][0], turning))
    for text in ("stick left 0 0", "stick right 0 0"):
        probe.pad_line(text)
    yield probe.ticks(5)
    best = sorted(each)[-2] if len(each) > 2 else best
    first = probe.kept.setdefault("speed", best / quick)
    probe.said([("speed", "%g times the first one's" % quick, "%.2f a second, %.2f times" % (best, best / (first or 1)),
                 best > 0.5 and abs(best / (first or 1) - quick) < 0.12)])
