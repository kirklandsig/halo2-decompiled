"""{game stands N}: a player walks into the hill and stands there: who has points for it, and whether it hides."""
import math

from measures.game import (
    HILL_HIDES, Level, check_camouflage, has_teams, in_hill, player_at, read_game, settings_of)
from measures.layout import PROBE_MOST, TICKS
from measures.walking import Walker


def hill_points(values, teams, sides, inside, seconds):
    """Return pairs of (player numbers, expected total points) for SECONDS with the same players INSIDE the hill.
    SIDES maps each player to a team. Players outside the hill earn nothing.
    hill_update_scores awards one point per second. With 0x26, only a single uncontested side scores.
    Without teams, each player scores separately. On a team, one player at a time earns the point,
    so check their combined score. With 0x27, each teammate inside earns a point separately."""
    players = sorted(inside)
    if teams:
        teams_inside = sorted({sides[i] for i in players})
        sides_inside = [tuple(i for i in players if sides[i] == team) for team in teams_inside]
    else:
        sides_inside = [(i,) for i in players]
    points_a_second = 0 if values[0x26] and len(sides_inside) > 1 else 1
    if teams and values[0x27]:
        sides_inside = [(i,) for side in sides_inside for i in side]
    expected = [(side, seconds * points_a_second) for side in sides_inside]
    return expected + [((i,), 0) for i in sorted(sides) if i not in inside]


def walk_into_hill(probe, most):
    """Walk the step's player into the hill and aim well inside the edge because another player may push.
    Stop trying at MOST or when the game ends. Return the player number if the last reading
    shows the player in the hill, or None otherwise."""
    walker = Walker(probe, probe.pad)
    while probe.now < most:
        got, me = read_game(probe.mem, probe.at), player_at(probe)
        if not got or me is None or got["finish"]:
            break
        unit = got["players"][me]["unit"]
        mine = Level(probe).carried(unit) if unit != -1 else None
        if mine is None:
            yield probe.ticks(10)
            continue
        position = mine.position
        middle = got["middle"]
        if in_hill(got, me) and math.dist(position[:2], middle[:2]) < 0.6 * middle[3]:
            break
        walker.step(position, middle[:3], 0.3)
        yield probe.ticks(4)
    walker.stop()
    return me if got and me in got["players"] and in_hill(got, me) else None


def stand_in_hill(probe, seconds):
    """The player at the step's gamepad walks into the hill and stands there for so many SECONDS: what each player's
    score gains meanwhile, by who stands in it (hill_points), and whether this one is hidden by setting 0x65 or 0x15."""
    began = probe.tick
    me = yield from walk_into_hill(probe, probe.now + PROBE_MOST - 60 - seconds)
    out = [("the hill", "it walks into it",
            "it did not come there" if me is None else "after %.0f s" % ((probe.tick - began) / TICKS), me is not None)]
    if me is not None:
        yield probe.ticks(20)           # (it stands still by then, and a camouflage has come up)
        first = got = read_game(probe.mem, probe.at)
        start, moved, inside = probe.tick, False, None
        while got and probe.tick < start + seconds * TICKS:
            now = sorted(i for i in got["players"] if in_hill(got, i))
            moved, inside = moved or inside not in (None, now), now
            last, end = got, probe.tick
            yield probe.ticks(3)
            got = read_game(probe.mem, probe.at)
        out.append(("in the hill", "nobody comes or goes meanwhile",
                    "player%s %s%s" % ("" if len(inside) == 1 else "s", " ".join(str(i + 1) for i in inside),
                                       ", not all the time" if moved else ""), not moved and me in inside))
        out.append(judge_points(first, last, inside, (end - start) / TICKS))
        out.append(judge_hiding(first, Level(probe).carried(last["players"][me]["unit"])))
    probe.said(out)


def judge_points(first, last, inside, seconds):
    """Return the verdict on what the scores gained between two readings of a game, FIRST and LAST, so many SECONDS
    apart, with the players INSIDE in the hill. A gain may be up to 1.5 points off what hill_points expects. Where it
    expects none, there must be none."""
    values, engine = settings_of(first)
    teams = has_teams(values, engine)
    gains = {i: last["players"][i]["score"] - player["score"] for i, player in first["players"].items()
             if i in last["players"]}
    sides = {i: player["team"] for i, player in first["players"].items()}
    expected = hill_points(values, teams, sides, inside, seconds)
    asks = ["%.0f for %s" % (points, " and ".join("player %d" % (i + 1) for i in players))
            for players, points in expected]
    right = all(abs(sum(gains.get(i, 0) for i in players) - points) <= (1.5 if points else 0)
                for players, points in expected)
    return ("the hill's points", "settings 0x26 at %d, 0x27 at %d%s: %s" % (
        values[0x26], values[0x27], ", teams" if teams else "", ", ".join(asks)),
            "%s in %.1f s" % (", ".join("%d for player %d" % (n, i + 1) for i, n in sorted(gains.items())), seconds),
            right)


def judge_hiding(got, body):
    """Return a verdict on the camouflage of the player in the hill.
    BODY is the reading from Level.carried. The player should be hidden if either
    the hill setting or the setting for all players calls for camouflage.
    The check passes if the measured camouflage matches that expectation."""
    values, _ = settings_of(got)
    hides = bool(values[HILL_HIDES] or values[0x15])
    return ("camouflage in the hill", "setting 0x%x %s" % (HILL_HIDES, "on" if values[HILL_HIDES] else "off"),
            *check_camouflage(body, hides))
