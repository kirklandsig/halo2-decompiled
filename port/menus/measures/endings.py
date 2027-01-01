"""Check that a game that is over ended as its variant says: why, after how many rounds, its clock, scores and places.
Start with judge_end. same_end_as_others compares the end of a game between the copies that played it."""
import time

from measures.game import CLOCK_SLACK, KING, WAIT_SLACK, has_teams, limit_of, values_of_game
from measures.games_seen import LAST_TICK
from measures.layout import TICKS
from measures.lives import judge_deaths

# game_engine_win_round: the rounds a game has, by setting 0x0: so many, or the first to win so many
ROUNDS = {0: 1, 1: 2, 2: 4, 3: 6}
WINS_NEEDED = {4: 2, 5: 3, 6: 4}
TEAM_SCORING = {0: "the sum", 1: "the least", 2: "the most"}        # game_engine_add_team_score, by setting 0x17

# A round's "scores" has a row [player, team, score, rounds won] for each player, and its "team_scores" a row
# [team, score, rounds won] for each team (GamesSeen.scores).
# The numbers below are the words of a player's row in a game's "table".
# read_game starts each score row two words before the player's round score in s_statborg.
ROUND_POINTS, TOTAL_POINTS, KILLS, DEATHS, ASSISTS, ROUNDS_WON = 2, 3, 4, 5, 8, 9
END_MATCH_SECONDS = 90


class EndedGame:
    """One of GamesSeen's games, once it is over: its variant's values, its rounds, and why each of them ended."""

    def __init__(self, game):
        self.game, self.rounds = game, game["rounds"]
        self.values, self.engine = values_of_game(game)
        self.teams = has_teams(self.values, self.engine)
        # The pause screen can cut the last round short.
        self.completed_rounds = [r for r in self.rounds if r["ended"] is not None]
        self.end_reasons = [why_ended(r, self.values, self.teams, game["players"]) for r in self.completed_rounds]

    def ended_by(self, why):
        """The rounds that ended for that reason."""
        return [r for r, reason in zip(self.completed_rounds, self.end_reasons) if reason == why]


def judge_end(game, asked):
    """Return the verdicts of {game ends ASKED} for GAME, one of GamesSeen's games.
    A verdict is (what is checked, what was asked, what the game showed, whether that is right), as Probe.said takes it."""
    if not game or not game["rounds"]:
        return [("the end", asked, "no game was seen", False)]
    ended = EndedGame(game)
    return (judge_reason(ended, asked) + (judge_rounds(ended) if asked in ("time", "score") else []) +
            judge_ties(ended) + judge_clock(ended) + judge_scores(ended) + judge_team_scoring(ended) +
            judge_map_between_rounds(ended) + (judge_hills(ended) if ended.engine == KING else []) +
            judge_deaths(game, ended.values, ended.teams))


def why_ended(entry, values, teams, players):
    """Return the first reason that fits the round's final state.
    "score" means a side reaches the limit (game_engine_add_player_score,
    game_engine_add_team_score). "time" means the round clock runs out
    (game_engine_update_round_clock). "left" means fewer than two sides
    remain where there were more (game_engine_find_last_side_in_play).
    Treat the end as "menu" if none of these tests applies."""
    limit, best = limit_of(values), max([s[2] for s in entry["scores"]] or [0])
    if teams:
        best = max([s[1] for s in entry["team_scores"]] or [0])
    if limit and best >= limit:
        return "score"
    if values[0xa] and entry["clock"] <= 0:
        return "time"
    if (players > 1 and (not teams or entry.get("sides", 2) > 1)
            and (len(entry["teams"]) if teams else entry["left"]) < 2):
        return "left"
    return "menu"


def judge_reason(ended, asked):
    """Why the game's last round ended."""
    game, values = ended.game, ended.values
    seen = ended.end_reasons[-1] if ended.end_reasons and ended.rounds[-1]["ended"] is not None else "menu"
    words = {"score": "the score, %s to win" % (limit_of(values) or "none"),
             "time": "the time, %d s a round" % values[0xa], "left": "too few left", "menu": "the pause screen"}
    return [("the end", words.get(asked, asked), "%s, at tick %s of the game, %d player%s, engine %d" % (
        words[seen], game["finish"] if game["finish"] is not None else game[LAST_TICK], game["players"],
        "" if game["players"] == 1 else "s", ended.engine), seen == asked)]


def judge_rounds(ended):
    """Setting 0x0: how many rounds the game had, or how many of them its winner won."""
    kind, last = ended.values[0x0], ended.rounds[-1]
    wins = max([w[3] for w in last.get("scores") or []] or [0])
    if ended.teams and last.get("team_scores"):
        wins = max(w[2] for w in last["team_scores"])
    count = len(ended.rounds)
    if kind in ROUNDS:
        asks, right = "%d" % ROUNDS[kind], count == ROUNDS[kind]
    else:
        asks, right = "until one has won %d" % WINS_NEEDED.get(kind, 0), wins == WINS_NEEDED.get(kind)
    return [("rounds", "setting 0x0 at %d: %s" % (kind, asks), "%d, the most won %d" % (count, wins), right)]


def judge_ties(ended):
    """Check that a timed round tied for first place gives nobody a win and another round follows.
    This check applies to games that end when a side wins a set number of rounds.
    The game also ends after round 32, even on a tie. This check assumes the game ends sooner.
    When first place is shared, game_engine_get_sole_leader names no winner, so
    game_engine_win_round counts no win."""
    rounds, teams, timed = ended.rounds, ended.teams, ended.ended_by("time")
    tied = [(before, r) for before, r in zip([None] + rounds, rounds) if r in timed and is_tie(r, teams)]
    if not tied or ended.values[0x0] not in WINS_NEEDED:
        return []
    won = [wins_of(r, teams) - (wins_of(before, teams) if before else 0) for before, r in tied]
    return [("a tie", "nobody wins the round, and another follows",
             "%d of %d tied rounds won; %d rounds in all" % (sum(n > 0 for n in won), len(won), len(rounds)),
             not any(won) and rounds[-1] is not tied[-1][1])]


def judge_clock(ended):
    """Check the clock in rounds that end on time.
    For a guest, use the first clock reading at least a second into play, if recorded.
    Check that it is positive and within the limit and the final reading is zero or less.
    The guest counts its own ticks after joining. Either machine can run slower
    than the other, so those ticks need not agree with the host's clock.
    Otherwise, compare elapsed ticks with the round limit plus any extra time."""
    asks, more = ended.values[0xa], ended.game.get("extra", 0.0)    # expected extra time from {game extends N}
    shown, right = [], True
    for r in ended.ended_by("time"):
        if r.get("guest") and r.get("found"):
            tick, clock = r["found"]
            shown.append("from %d s as this guest came in to %d, in %.1f s of its own" % (
                clock, r["clock"], (r["ended"] - tick) / TICKS))
            right = right and r["clock"] <= 0 < clock <= asks
        else:
            lasted = (r["ended"] - r["began"]) / TICKS
            shown.append("%.1f s" % lasted)
            right = right and abs(lasted - asks - more) <= CLOCK_SLACK
    return [("the clock", "%d s a round%s" % (asks, ", and %.1f more" % more if more else ""), ", ".join(shown),
             right)] if shown else []


def judge_scores(ended):
    """The scores of the rounds that a score ended (why_ended has held them to the limit)."""
    shown = [" ".join(str(score) for _, _, score, _ in r["scores"]) + (
        " (teams %s)" % " ".join(str(t[1]) for t in r["team_scores"]) if ended.teams else "")
             for r in ended.ended_by("score")]
    return [("the score", "%d to win" % limit_of(ended.values), "; ".join(shown), True)] if shown else []


def judge_team_scoring(ended):
    """Setting 0x17: what each team has for its players' points."""
    if not ended.teams or 0x17 not in ended.values:
        return []
    way = ended.values[0x17]
    rows = [(t[0], t[1], team_score(way, [score for _, team, score, _ in r["scores"] if team == t[0]]))
            for r in ended.rounds for t in r["team_scores"]]
    return [("team scoring", "setting 0x17 at %d: %s" % (way, TEAM_SCORING.get(way, "?")),
             "; ".join("team %d has %d of %d" % row for row in rows), all(has == asks for _, has, asks in rows))]


def judge_map_between_rounds(ended):
    """Check whether objects at the same map locations survive between rounds.
    Compare each occupied location's object number at the last reading in play
    with the first at least a second into the next round. With setting 0xb on,
    the check expects none of the old objects to remain. With it off,
    the check expects all of them to remain. Normal respawns can still replace objects."""
    nothing, stood, stayed = (0, -1), 0, 0      # (past the map's places the table is zeros)
    for before, after in zip(ended.rounds, ended.rounds[1:]):
        for thing, now in zip(before.get("went", ()), after.get("came", ())):
            stood += thing not in nothing
            stayed += thing not in nothing and thing == now
    anew = ended.values[0xb]
    return [("the map between rounds", "setting 0xb at %d: %s" % (anew, "all made anew" if anew else "all stays"),
             "%d of %d things stayed" % (stayed, stood), stayed == (0 if anew else stood))] if stood else []


def judge_hills(ended):
    """Setting 0x28 (c_hill_game_engine::prepare_round and update): a new hill each so many seconds, 0 for never."""
    seconds, hills, came = ended.values[0x28], ended.game["hills"], {}
    for number, _, tick, left in hills:
        came.setdefault(number, []).append(tick - (seconds * TICKS - left if seconds else 0))
    stood = [b - a for ticks in came.values() for a, b in zip(ticks, ticks[1:])]
    return [("the hill",
             "setting 0x28 at %d: %s" % (seconds, "a new one each %d s" % seconds if seconds else "one for the round"),
             "%d hills in %d rounds%s" % (len(hills), len(came), ", each for %s s" % " ".join(
                 "%.1f" % (n / TICKS) for n in stood) if stood else ""),
             bool(stood) and all(abs(n - seconds * TICKS) <= WAIT_SLACK for n in stood) if seconds else not stood)]


def is_tie(entry, teams):
    """Whether two sides or more share the first place of a round."""
    points = [row[1] for row in entry["team_scores"]] if teams else [row[2] for row in entry["scores"]]
    return len(points) > 1 and points.count(max(points)) > 1


def wins_of(entry, teams):
    return sum(row[2] for row in entry["team_scores"]) if teams else sum(row[3] for row in entry["scores"])


def standings(table, settled):
    """The places from scoreboard_get_player_rank for a game without teams that nobody left and in which
    nobody is out of lives, from the players'
    score TABLE: rounds won, total points plus the current round's points, and with setting 0xc (SETTLED) the lives
    taken, the fewer lives lost and the assists (game_engine_compare_player_criterion's criteria 4, 6, 7, 8 and 9).
    Players who are equal in all of them share a place."""
    keys = []
    for row in table:
        key = -row[ROUNDS_WON], -(row[TOTAL_POINTS] + row[ROUND_POINTS])
        if settled:
            key += -row[KILLS], row[DEATHS], -row[ASSISTS]
        keys.append(key)
    return [sum(other < key for other in keys) for key in keys]


def judge_standings(game, shown):
    """{game places NAME}: the verdict on the places SHOWN, regardless of which player has each."""
    values, _ = values_of_game(game)
    want = sorted(standings(game["table"], values[0xc]))
    deaths = ", ".join("%d taken and %d lost" % (row[KILLS], row[DEATHS]) for row in game["table"])
    return ("the places", "setting 0xc at %d, %s: %s" % (
        values[0xc], "ties are settled" if values[0xc] else "ties stay", " ".join(str(n + 1) for n in want)),
            "%s, with lives %s" % (" ".join(str(n + 1) for n in sorted(shown)), deaths), sorted(shown) == want)


def team_score(way, scores):
    """Return the expected team score for game_engine_add_team_score.
    Setting 0x17 selects the sum (0), minimum (1) or maximum (2) of the
    players' SCORES. Raise a negative minimum or maximum to zero.
    This assumes the previous team score is zero. The game keeps a higher previous minimum or maximum."""
    return sum(scores) if way == 0 else max(0, min(scores) if way == 1 else max(scores))


def same_end_as_others(probe, game):
    """In a game of several copies: whether this one's players, teams and scores at the end match the last other
    copy asked in the past 90 seconds."""
    if not game or not game["rounds"]:
        return []
    mine = [list(row) for row in game["rounds"][-1].get("scores") or []]
    said = probe.shared.setdefault("ends", [])
    others = [e for e in said if e[0] is not probe and time.time() - e[1] < END_MATCH_SECONDS]
    said.append((probe, time.time(), mine))
    if not others:
        return []

    def words(rows):
        return "; ".join("player %d of team %d has %d, %d won" % (i + 1, team, score, wins)
                         for i, team, score, wins in rows)
    return [("the other copy", "the same: %s" % words(others[-1][2]), words(mine), mine == others[-1][2])]
