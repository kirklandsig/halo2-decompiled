"""{game stands N}: a player walks into the hill and stands there: who has points for it, and whether it hides."""
import math

from measures.game import HILL_HIDES, Level, has_teams, in_hill, player_at, read_game, settings_of
from measures.layout import PROBE_MOST, TICKS
from measures.walking import Walker


def hill_points(values, teams, sides, inside, seconds):
    """Return pairs of (player numbers, expected total points) for SECONDS with the same players INSIDE the hill.
    SIDES maps each player to a team. Players outside the hill earn nothing.
    hill_update_scores awards one point per second. With 0x26, only a single uncontested side scores.
    Without teams, each player scores separately. On a team, one player at a time earns the point,
    so check their combined score. With 0x27, each teammate inside earns a point separately."""
    apart = [[i] for i in sorted(inside)] if not teams else [
        [i for i in sorted(inside) if sides[i] == t] for t in sorted(set(sides[i] for i in inside))]
    counts = 0 if values[0x26] and len(apart) > 1 else 1
    lots = [(tuple(lot), seconds * counts) for lot in apart] if not (teams and values[0x27]) else [
        ((i,), seconds * counts) for lot in apart for i in lot]
    return lots + [((i,), 0) for i in sorted(sides) if i not in inside]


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
        middle = got["middle"]
        if in_hill(got, me) and math.dist(mine[4][:2], middle[:2]) < 0.6 * middle[3]:
            break
        walker.step(mine[4], middle[:3], 0.3)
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
    """What the scores gained between two readings of a game, FIRST and LAST, so many SECONDS apart, with the players
    INSIDE in the hill."""
    values, engine = settings_of(first)
    teams = has_teams(values, engine)
    gains = {i: last["players"][i]["score"] - player["score"] for i, player in first["players"].items()
             if i in last["players"]}
    lots = hill_points(values, teams, {i: player["team"] for i, player in first["players"].items()}, inside, seconds)
    return ("the hill's points", "settings 0x26 at %d, 0x27 at %d%s: %s" % (
        values[0x26], values[0x27], ", teams" if teams else "", ", ".join(
            "%.0f for %s" % (points, " and ".join("player %d" % (i + 1) for i in lot)) for lot, points in lots)),
            "%s in %.1f s" % (", ".join("%d for player %d" % (n, i + 1) for i, n in sorted(gains.items())), seconds),
            all(abs(sum(gains.get(i, 0) for i in lot) - points) <= (1.5 if points else 0) for lot, points in lots))


def judge_hiding(got, body):
    """Whether who stands in the hill is hidden (BODY, of Level.carried): by the type's setting, or for everybody."""
    values, _ = settings_of(got)
    hides = bool(values[HILL_HIDES] or values[0x15])
    return ("camouflage in the hill", "setting 0x%x %s" % (HILL_HIDES, "on" if values[HILL_HIDES] else "off"),
            "%.2f" % body[1] if body else "no player",
            body is not None and (body[1] > 0.5 if hides else body[1] < 0.05))
