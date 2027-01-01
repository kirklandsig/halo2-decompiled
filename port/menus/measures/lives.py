"""Whether the players of a game that is over came back as its variant says: each death's wait and what follows it.
Start with judge_deaths. GAME is a record made by games_seen.GamesSeen. Each of its "deaths" has the "tick" it came at,
the wait "asked" for in ticks or None, the penalty the player "owes" in ticks, whether it was the player's "own" doing
and the tick the player was "back" or None. "alive" has a row [tick, round, players] for each change of who is active.
docs/measuring.md names most settings by their numbers ("How a game ends")."""
from itertools import pairwise

from measures.game import BACK_SLACK, WAIT_SLACK
from measures.games_seen import LAST_TICK
from measures.layout import TICKS

RESPAWN_WITH_TEAMMATE, RESPAWN_IN_WAVES, RESPAWN_INDEPENDENTLY = 0, 1, 2  # Setting 0x19.
WAYS_BACK = {RESPAWN_WITH_TEAMMATE: "with the first of its side", RESPAWN_IN_WAVES: "in waves",
             RESPAWN_INDEPENDENTLY: "each for itself"}


def wait_of(death, game, values, teams):
    """Return the respawn wait in ticks that game_engine_player_death assigns to DEATH in GAME.
    The base wait is setting 0x11. The penalties are setting 0x12, for a death of the player's own doing, and the ticks
    the player owes. The minimum wait is the longer of one second and the player's penalties.
    With teams, setting 0x19 selects the rule. At 0, join the earliest teammate due back
    after at least the minimum wait if that shortens the wait (player_join_team_respawn).
    At 1, use the first wave that allows the minimum wait. Waves fall on multiples of the
    base wait from the start of the round. At 2, each player waits independently."""
    base_ticks = values[0x11] * TICKS
    penalty_ticks = (values[0x12] * TICKS if death["own"] else 0) + death["owes"]
    minimum_wait = max(penalty_ticks, TICKS)
    wait_ticks = max(base_ticks + penalty_ticks, TICKS)
    respawn_rule = values.get(0x19, RESPAWN_INDEPENDENTLY) if teams else RESPAWN_INDEPENDENTLY
    if respawn_rule == RESPAWN_IN_WAVES and base_ticks:
        now = death["tick"] - next((r["began"] for r in game["rounds"] if r["number"] == death["round"]), 0)
        due = (now // base_ticks + 1) * base_ticks
        while due < now + minimum_wait:
            due += base_ticks
        return due - now
    if respawn_rule == RESPAWN_WITH_TEAMMATE:
        for other in game["deaths"]:
            if other is death or other["asked"] is None or other["tick"] > death["tick"]:
                continue
            if other["round"] == death["round"] and other["team"] == death["team"]:
                left = other["tick"] + other["asked"] - death["tick"]
                if minimum_wait <= left < wait_ticks:
                    wait_ticks = left
    return wait_ticks


def judge_deaths(game, values, teams):
    """Return verdicts on respawn waits and remaining lives under the game's settings.
    Check recorded waits against game_engine_player_death, including any betrayal penalty.
    When the number of active players is limited, count time with a place free.
    In a single Slayer round with only self-inflicted deaths, also check any score penalties.
    With limited lives, check each death against the rules of player_is_out_of_lives."""
    out, deaths = [], [death for death in game["deaths"] if death["asked"] is not None]
    if deaths:
        wrong = [death for death in deaths if abs(death["asked"] - wait_of(death, game, values, teams)) > WAIT_SLACK]
        waits = {"%.1f%s" % (death["asked"] / TICKS, " (own)" if death["own"] else "") for death in deaths}
        out.append(("respawn time", "setting 0x11 at %d s, 0x12 at %d s more for the player's own doing%s" % (
            values[0x11], values[0x12], ", 0x19 at %d: %s" % (values[0x19], WAYS_BACK[values[0x19]]) if teams else ""),
            "%d deaths, waits of %s s" % (len(deaths), ", ".join(sorted(waits))), not wrong))
        owed = [death["owes"] for death in deaths if death["owes"]]
        if owed:
            out.append(("betrayal", "setting 0x1a: %d s more for each" % values[0x1a],
                        "%s s owed" % ", ".join("%.1f" % (n / TICKS) for n in owed),
                        values[0x1a] and all(n % (values[0x1a] * TICKS) == 0 for n in owed)))
        back = [death for death in deaths if death["back"] is not None]
        active_verdicts = judge_active(game, deaths, values, teams)
        if active_verdicts:
            out += active_verdicts
        elif back:
            late = [death["back"] - death["tick"] - death["asked"] for death in back]
            out.append(("the next life", "as the wait is over", "%d came, %.1f to %.1f s after it" % (
                len(back), min(late) / TICKS, max(late) / TICKS), -WAIT_SLACK <= min(late) and max(late) <= BACK_SLACK))
    if (0x1d in values and len(game["rounds"]) == 1 and game["deaths"]
            and all(death["own"] for death in game["deaths"])):
        # (c_kill_scoring_engine::on_player_kill, the Slayer rule: a point less for a player's own doing with 0x1d,
        # and for any death with 0x1e)
        each = -(values[0x1d] + values[0x1e])
        rows = []
        for i, _, score, _ in game["rounds"][0]["scores"]:
            seen = sum(death["player"] == i for death in game["deaths"])
            if seen:        # (losing the last life can end the game before a look sees that death)
                if seen + 1 == values[0x10] and score == each * (seen + 1):
                    seen += 1
                rows.append((i + 1, score, each * seen))
        out.append(("points for one's own death",
                    "settings 0x1d at %d, 0x1e at %d: %d each" % (values[0x1d], values[0x1e], each),
                    "; ".join("player %d has %d of %d" % row for row in rows),
                    all(shows == asks for _, shows, asks in rows)))
    if values[0x10] and game["deaths"]:
        out.append(judge_lives(game, values[0x10]))
    return out


def places_of(players, values, teams, out=()):
    """Return {side: maximum active players} for sides that cannot field all their players at once.
    PLAYERS contains [side, player, whether the player is active] for each player.
    Setting 0x5a limits active players per side, or across all players under the key None
    without teams (player_respawn_is_queued).
    With multiple teams and setting 0x6f, use the size of the smallest team or two players,
    whichever is larger. The game counts only living players and players with lives left
    who are not queued (player_respawn_is_balance_limited).
    Use the lower of the limits that apply."""
    sides, caps = [side for side, _, _ in players], {}
    eligible = [side for side, i, active in players if active or i not in out]
    for side in set(sides) if teams else (None,):
        size = sides.count(side) if teams else len(sides)
        least = [values[0x5a]] if values[0x5a] else []
        if teams and values.get(0x6f) and len(set(sides)) > 1:
            balanced = max(2, min(map(eligible.count, set(sides))))
            if eligible.count(side) > balanced:
                least.append(balanced)
        if least and min(least) < size:
            caps[side] = min(least)
    return caps


def judge_active(game, deaths, values, teams):
    """Check the active count when it rises, for sides limited in the last reading.
    Return no verdicts if the last reading has no limit or there are no readings.
    places_of gives the limits. Players who die first have priority. Count time only while
    a place is free after allowing for players ahead who still have lives this round
    (game_engine_update_player_respawn).
    For deaths with a recorded wait and lives left, allow BACK_SLACK ticks either way
    on the time with a place free. If the player never returns, check only the upper bound."""
    def add_limits(reading):
        """Only players still in play count for team balance or take a place."""
        tick, number, players = reading
        out = {d["player"] for d in last_lives if d["round"] == number and d["tick"] <= tick}
        eligible = [(side, i, active) for side, i, active in players if active or i not in out]
        return tick, eligible, places_of(players, values, teams, out)

    def active_count(players, side):
        """Count occupied places on this side, or across all players without teams."""
        return sum(active for player_side, _, active in players if side in (None, player_side))

    readings = game.get("alive")
    if not readings:
        return []
    # The last life can end without a recorded wait, so look at all deaths in the game.
    last_lives = [d for d in game["deaths"] if d["lives"] == 0] if values.get(0x10) else []
    last = add_limits(readings[-1])
    _, _, limits = last
    if not limits:
        return []
    looks = [add_limits(reading) for reading in readings[:-1]]
    looks.append(last)
    out = []
    for side, limit in sorted(limits.items(), key=str):
        grew = [active_count(b, side) for (_, a, _), (_, b, caps) in pairwise(looks)
                if side in caps and active_count(b, side) > active_count(a, side)]
        side_deaths = [death for death in deaths if side in (None, death["team"])]
        delayed_count, wrong = 0, []
        for death in side_deaths:
            if death in last_lives:
                continue
            end = game[LAST_TICK] if death["back"] is None else death["back"]
            ticks_with_room = 0
            # The last reading lasts until the player returns or the game ends.
            for (tick, players, caps), (after, _, _) in pairwise([*looks, (end, None, None)]):
                died = {other["player"]: other["tick"] for other in deaths if other["tick"] <= tick}
                players_ahead = [i for player_side, i, active in players
                                 if not active and i != death["player"] and side in (None, player_side)
                                 and (died.get(i, -1), i) < (death["tick"], death["player"])]
                if side not in caps or active_count(players, side) + len(players_ahead) < caps[side]:
                    ticks_with_room += max(0, min(after, end) - max(tick, death["tick"]))
            if end - death["tick"] > death["asked"] + BACK_SLACK:
                delayed_count += 1
            if (ticks_with_room > death["asked"] + BACK_SLACK
                    or death["back"] is not None and ticks_with_room < death["asked"] - BACK_SLACK):
                wrong.append("player %d waited %.1f s with a place free" % (
                    death["player"] + 1, ticks_with_room / TICKS))
        most_active = max(grew, default=0)
        out.append(("players at once", "%d of %s" % (limit, "all" if side is None else "side %d" % side),
                    "%d at the most as one came in; %d of %d had to wait for a place%s" % (
                        most_active, delayed_count, len(side_deaths), "".join("; " + w for w in wrong)),
                    bool(side_deaths) and most_active <= limit and not wrong))
    return out


def judge_lives(game, lives):
    """Check that each death costs one life under setting 0x10.
    A player who loses the last life can return only in a later round."""
    wrong, seen = [], []
    for i in sorted(set(death["player"] for death in game["deaths"])):
        for number in sorted(set(death["round"] for death in game["deaths"] if death["player"] == i)):
            those = [death for death in game["deaths"] if death["player"] == i and death["round"] == number]
            left = [death["lives"] for death in those]
            seen.append("player %d: %s" % (i + 1, " ".join(map(str, left))))
            if (left != [max(lives - 1 - n, 0) for n in range(len(left))] or len(left) > lives
                    or left[-1] == 0 and those[-1]["back"] is not None
                    and not game_round_after(game, number, those[-1]["back"])):
                wrong.append(i)
    return ("lives", "setting 0x10 at %d a round" % lives, "left after each death: " + "; ".join(seen), not wrong)


def game_round_after(game, number, tick):
    """Whether a round after NUMBER had begun by TICK, allowing WAIT_SLACK ticks more."""
    return any(r["number"] > number and r["began"] <= tick + WAIT_SLACK for r in game["rounds"])
