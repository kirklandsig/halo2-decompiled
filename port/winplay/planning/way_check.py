"""port/winplay/planning/way_check.py: a way file against the player's own copy of its level, with no game running.

The level's file is read in place, by port/play's reader, and numbers alone are printed: the legs of a way that a unit cannot
walk on the level's own floors, its places that have no floor under them or stand at a floor's edge, and the weapons the
level lays out beside it, with how near it passes."""

import math
import os

from winplay.geometry import frame_to_world
from winplay.paths import ROOT, load_script
from winplay.planning.search import Planner
from winplay.planning.surfaces import crosses
from winplay.player.way_files import read_ways

LEG_LONGER, LEG_ROOM = 1.35, 3.0    # a leg whose planned way is so much longer cannot be walked; looked for so far round it
# a leg that cuts a corner is short enough to pass for one that can be walked, so the floor is looked for this far to each side of a
# place too, from so far over the unit's centre to so far under it
FOOT_ROOM, FOOT_OVER, FOOT_UNDER = 0.25, 0.2, 1.2
# the game gives a unit the rounds of a lying weapon of a kind it holds within the unit's radius and 0.3 (src/player_interaction.cpp);
# weapons farther than the first are not named
NEAR_WAY, TAKEN_WITHIN = 3.0, 0.66
WEAPONS_AT, WEAPON_BYTES, WEAPON_ROUNDS_AT = 0x90, 0x54, 0x4c       # the level's list of weapons, a record's size, its rounds


def world_ways(ways):
    """{volume: its way's places as points of the world}."""
    x, y, z, yaw = ways["start"] or [0.0] * 4
    frame = ([x, y, z], math.radians(yaw))
    return {v: [frame_to_world(frame, q) for q in places] for v, places in ways["ways"].items()}


def legs_held(answer, places):
    """The numbers of the legs of a way that ANSWER (a planner's) finds no way for, or one LEG_LONGER as long."""
    got = []
    for k, (a, b) in enumerate(zip(places, places[1:]), 1):
        r = answer({"id": k, "from": a, "to": b, "margins": [LEG_ROOM]})
        if not r["whole"] or r["length"] > LEG_LONGER * math.dist(a, b) + 0.5:
            got.append(k)
    return got


def off_floor(surfaces, places):
    """The numbers of PLACES (each a unit's centre) with no floor among SURFACES under them or under one of the four places
    FOOT_ROOM beside them: [(number, whether there is one right under it)]."""
    got = []
    for k, (x, y, z) in enumerate(places, 1):
        # (a hair off round numbers: a line through an edge two surfaces share crosses neither)
        x, y = x + 0.0013, y + 0.0017
        near = [s for s in surfaces if s[0][0] - FOOT_ROOM <= x <= s[1][0] + FOOT_ROOM and s[0][1] - FOOT_ROOM <= y <=
                s[1][1] + FOOT_ROOM and s[0][2] <= z + FOOT_OVER and s[1][2] >= z - FOOT_UNDER]
        floor = [any(crosses([x + a, y + b, z + FOOT_OVER], [x + a, y + b, z - FOOT_UNDER], s) for s in near)
                 for a, b in ((0.0, 0.0), (FOOT_ROOM, 0.0), (-FOOT_ROOM, 0.0), (0.0, FOOT_ROOM), (0.0, -FOOT_ROOM))]
        if not all(floor):
            got.append((k, floor[0]))
    return got


def passed_by(ways, lying):
    """[(volume, number of the leg, how near it passes, the weapon)] for each of LYING ((kind, rounds, place), ...) within
    NEAR_WAY of a way: its nearest leg."""
    got = []
    for one in lying:
        near = []
        for v, places in ways.items():
            for k, (a, b) in enumerate(zip(places, places[1:]), 1):
                ab, ap = [b[j] - a[j] for j in range(3)], [one[2][j] - a[j] for j in range(3)]
                part = min(1.0, max(0.0, sum(p * q for p, q in zip(ab, ap)) / (sum(p * p for p in ab) or 1.0)))
                near.append((math.dist([a[j] + part * ab[j] for j in range(3)], one[2]), v, k))
        if near and min(near)[0] <= NEAR_WAY:
            away, v, k = min(near)
            got.append((v, k, away, one))
    return sorted(got)


def ways_held(level, maps, points):
    """{volume: (the structure its way belongs to, the legs that cannot be walked, off_floor() of its places)}. Of a level's
    several structures a way belongs to the one that holds most of its legs."""
    held = {}
    for index in range(level.list(level.scenario + maps.STRUCTURES)[0]):
        level.structure(index)
        planner = Planner(maps.menu_fight, level)
        if planner.level() is not None:
            continue
        for v, places in points.items():
            bad = legs_held(planner.answer, places)
            if v not in held or len(bad) < len(held[v][1]):
                about = planner.within([min(p[k] for p in places) - 2.0 for k in range(3)],
                                       [max(p[k] for p in places) + 2.0 for k in range(3)])
                held[v] = (index, bad, off_floor(about, places))
    return held


def weapons(level):
    """The weapons the level lays out: [(kind, rounds, place)]."""
    count, first = level.list(level.scenario + WEAPONS_AT)
    # (the first of a record's two numbers is all the rounds the weapon has in the running game)
    return [(level.get(at, "<h")[0], level.get(at + WEAPON_ROUNDS_AT, "<h")[0], level.get(at + 8, "<3f"))
            for at in (first + k * WEAPON_BYTES for k in range(count))]


def numbered(numbers):
    """" 4" or "s 2, 4", after a word."""
    return ("" if len(numbers) == 1 else "s") + " " + ", ".join(map(str, numbers))


def check_file(path, folder):
    """The lines of the check of the way file at PATH against the level in FOLDER with as many trigger volumes as it names."""
    maps = load_script("winplay_play_ways", os.path.join(ROOT, "port", "play", "ways.py"))
    ways = read_ways(path)
    level, _ = maps.level(folder, ways["level"])
    points, lines = world_ways(ways), []
    for v, (index, bad, off) in sorted(ways_held(level, maps, points).items()):
        lines.append("way to volume %d: %d legs, on structure %d; %s" % (
            v, len(points[v]) - 1, index, "no way over the level's own floors for leg" + numbered(bad) if bad else "each can be walked"))
        for under, what in ((False, "no floor under place"), (True, "a floor's edge within %g of place" % FOOT_ROOM)):
            some = [k for k, right in off if right == under]
            if some:
                lines.append("  " + what + numbered(some))
    for v, k, away, (kind, rounds, place) in passed_by(points, weapons(level)):
        lines.append("a weapon of kind %d with %d rounds lies at %s: leg %d of the way to %d passes %.2f from it%s" % (
            kind, rounds, " ".join("%.1f" % x for x in place), k, v, away,
            ", near enough for its rounds" if away <= TAKEN_WITHIN else ""))
    return lines
