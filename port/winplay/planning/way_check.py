"""Check the main routes in a way file against the player's level file without running the game.
Check the routes of its "way" lines. Skip the alternate routes of its "or" lines.

Report legs the planner cannot follow closely, points near or beyond floor edges and the nearest
approach to each nearby weapon. Identify level objects by number."""

import math
import os

from winplay.geometry import frame_to_world
from winplay.paths import ROOT, load_script
from winplay.planning.search import Planner
from winplay.planning.surfaces import crosses
from winplay.player.way_files import read_ways

LEG_LONGER, LEG_ROOM = 1.35, 3.0    # route length multiplier and horizontal search margin
# A short detour can hide a corner cut. Probe the floor at the center and on four sides.
# FOOT_ROOM is the sideways offset. FOOT_OVER and FOOT_UNDER set the vertical range from the unit's center.
FOOT_ROOM, FOOT_OVER, FOOT_UNDER = 0.25, 0.2, 1.2
PROBE_SHIFT = (0.0013, 0.0017)     # shift x and y slightly to avoid probing exactly on shared edges
FLOOR_MARGIN = 2.0                 # padding around the route must cover all five probes, including their shift
# NEAR_WAY limits which weapons appear in the report. TAKEN_WITHIN estimates the reach for taking rounds
# from a matching weapon (unit radius plus 0.3 in src/players/player_interaction.cpp).
NEAR_WAY, TAKEN_WITHIN = 3.0, 0.66
WEAPONS_AT, WEAPON_BYTES = 0x90, 0x54   # the level's list of weapons and the size of one record
WEAPON_POSITION_AT, WEAPON_ROUNDS_AT = 0x08, 0x4c


def world_ways(ways):
    """{volume: its way's places as points of the world}."""
    x, y, z, yaw = ways["start"] or [0.0] * 4
    frame = ([x, y, z], math.radians(yaw))
    return {v: [frame_to_world(frame, q) for q in places] for v, places in ways["ways"].items()}


def failed_legs(answer, places):
    """Return one-based leg numbers where the planner fails to reach the end or the planned length
    exceeds LEG_LONGER times the direct 3D distance plus 0.5."""
    got = []
    for k, (a, b) in enumerate(zip(places, places[1:]), 1):
        r = answer({"id": k, "from": a, "to": b, "margins": [LEG_ROOM]})
        if not r["whole"] or r["length"] > LEG_LONGER * math.dist(a, b) + 0.5:
            got.append(k)
    return got


def off_floor(surfaces, places):
    """Report points where any of five floor probes misses. Each result is (one-based point number,
    whether the center probe hits). A probe counts any collision surface it crosses as a hit."""
    got = []
    for k, (x, y, z) in enumerate(places, 1):
        x, y = x + PROBE_SHIFT[0], y + PROBE_SHIFT[1]
        near = [s for s in surfaces if s[0][0] - FOOT_ROOM <= x <= s[1][0] + FOOT_ROOM and s[0][1] - FOOT_ROOM <= y <=
                s[1][1] + FOOT_ROOM and s[0][2] <= z + FOOT_OVER and s[1][2] >= z - FOOT_UNDER]
        floor = [any(crosses([x + a, y + b, z + FOOT_OVER], [x + a, y + b, z - FOOT_UNDER], s) for s in near)
                 for a, b in ((0.0, 0.0), (FOOT_ROOM, 0.0), (-FOOT_ROOM, 0.0), (0.0, FOOT_ROOM), (0.0, -FOOT_ROOM))]
        if not all(floor):
            got.append((k, floor[0]))
    return got


def passed_by(ways, lying):
    """Find the nearest leg across all routes for each weapon within NEAR_WAY.
    Return (volume, one-based leg number, distance, weapon) tuples. A weapon is (kind, rounds, position)."""
    got = []
    for one in lying:
        near = []
        for v, places in ways.items():
            for k, (a, b) in enumerate(zip(places, places[1:]), 1):
                ab, ap = [b[j] - a[j] for j in range(3)], [one[2][j] - a[j] for j in range(3)]
                part = min(1.0, max(0.0, sum(p * q for p, q in zip(ab, ap)) / (sum(p * p for p in ab) or 1.0)))
                near.append((math.dist([a[j] + part * ab[j] for j in range(3)], one[2]), v, k))
        if not near:
            continue
        away, v, k = min(near)
        if away <= NEAR_WAY:
            got.append((v, k, away, one))
    return sorted(got)


def check_routes_by_structure(level, map_file, points):
    """Choose the structure with the fewest failed legs for each route. Keep the first in a tie.
    Map each volume to (structure index, failed legs, floor probe results)."""
    held = {}
    for index in range(level.list(level.scenario + map_file.STRUCTURES)[0]):
        level.structure(index)
        planner = Planner(map_file.menu_fight, level)
        if planner.level() is not None:
            continue
        for v, places in points.items():
            bad = failed_legs(planner.answer, places)
            if v not in held or len(bad) < len(held[v][1]):
                about = planner.within([min(p[k] for p in places) - FLOOR_MARGIN for k in range(3)],
                                       [max(p[k] for p in places) + FLOOR_MARGIN for k in range(3)])
                held[v] = (index, bad, off_floor(about, places))
    return held


def weapons(level):
    """The weapons the level lays out: [(kind, rounds, place)]."""
    count, first = level.list(level.scenario + WEAPONS_AT)
    # (the first of a record's two numbers is the total rounds before the campaign ammunition modifier)
    return [(level.get(at, "<h")[0], level.get(at + WEAPON_ROUNDS_AT, "<h")[0], level.get(at + WEAPON_POSITION_AT, "<3f"))
            for at in (first + k * WEAPON_BYTES for k in range(count))]


def numbered(numbers):
    """Return what follows a singular noun: " 4" for one number, "s 2, 4" for several."""
    return ("" if len(numbers) == 1 else "s") + " " + ", ".join(map(str, numbers))


def check_file(path, folder):
    """The lines of the check of the way file at PATH against the level in FOLDER with as many trigger volumes as it names."""
    load_script("winplay_play_ways", os.path.join(ROOT, "port", "play", "ways.py"))     # puts its folder on the path
    from planner import map_file
    ways = read_ways(path)
    level, _ = map_file.level_file(folder, ways["level"])
    points, lines = world_ways(ways), []
    for v, (index, bad, off) in sorted(check_routes_by_structure(level, map_file, points).items()):
        legs = len(points[v]) - 1
        result = "no way over the level's own floors for leg" + numbered(bad) if bad else "each can be walked"
        lines.append("way to volume %d: %d %s, on structure %d; %s" % (
            v, legs, "leg" if legs == 1 else "legs", index, result))
        for under, what in ((False, "no floor under place"), (True, "a floor's edge within %g of place" % FOOT_ROOM)):
            some = [k for k, right in off if right == under]
            if some:
                lines.append("  " + what + numbered(some))
    for v, k, away, (kind, rounds, place) in passed_by(points, weapons(level)):
        lines.append("a weapon of kind %d with %d rounds lies at %s: leg %d of the way to %d passes %.2f from it%s" % (
            kind, rounds, " ".join("%.1f" % x for x in place), k, v, away,
            ", near enough for its rounds" if away <= TAKEN_WITHIN else ""))
    return lines
