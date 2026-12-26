"""Whether a game kept its variant's rules: its rounds, waits, lives, hills and end."""
import time

from measures.game import (
    ASSAULT, BACK_SLACK, CLOCK_SLACK, CTF, GRENADE_PLACE, JUGGERNAUT, KING, NEUTRAL, ODDBALL, POWER_PLACE,
    TEAMS_MOST, TERRITORIES, WAIT_SLACK, WEAPON_PLACE, Level, has_teams, limit_of, placed, read_game, settings_of,
    start_choices, values_of_game)
from measures.layout import TICKS
from measures.places import respawn_seconds
from runner import ROOT
from runner.facts import VARIANT_ENGINE
from runner.memory import read_block

# game_engine_win_round: the rounds a game has, by setting 0x0: so many, or the first to win so many
ROUNDS = {0: 1, 1: 2, 2: 4, 3: 6}
WINS_NEEDED = {4: 2, 5: 3, 6: 4}
SHIELDS = {0: 1.0, 1: 0.0, 2: 3.0}                       # game_engine_get_maximum_shield, by setting 0x13
HANDICAPS = {0: 1.0, 1: 0.75, 2: 0.5, 3: 0.25}           # the same, by the player's handicap
NOTHING = 0xffff                                         # a tag's number that is none
# what each gamepad's player is shown; whether the motion sensor is
HUDS, HUD_SIZE, HUD_SENSOR = "g_new_hud_drawn_statuses", 0x270, 0x3f
WAYS_BACK = {0: "with the first of its side", 1: "in waves", 2: "each for itself"}        # setting 0x19


class Rules:
    """The games of one run, as look() found them."""

    def __init__(self, address):
        self.address, self.games, self.now, self.last, self.tick, self.own = address, [], None, None, None, []

    def at(self, name):
        return self.address(name)

    def look(self, mem, tick):
        """One look, at the level's TICK (None while no level runs)."""
        got = read_game(mem, self.at) if tick is not None else None
        if got is None or got["state"] < 1:
            self.close()
            return
        if self.now is not None and tick < self.tick:
            self.close()
        if self.now is None:
            if got["finish"]:
                return              # (the game that is over, seen once more on the way out)
            raw = got["variant"]
            self.now = {"bytes": raw[VARIANT_ENGINE:].hex(), "began": tick, "players": len(got["players"]),
                        "rounds": [], "deaths": [], "hills": [], "alive": [], "finish": None, "over": None}
            self.games.append(self.now)
        self.now["over"] = tick
        self.now["table"] = [list(p["table"]) for _, p in sorted(got["players"].items())]
        self.now["players"] = max(self.now["players"], len(got["players"]))
        self.rounds(got, tick)
        self.lives(got, tick)
        sides = sorted([p["team"], i, p["unit"] != -1] for i, p in got["players"].items())
        if got["going"] == 1 and (not self.now["alive"] or self.now["alive"][-1][1:] != [got["round"], sides]):
            self.now["alive"].append([tick, got["round"], sides])
        hills = self.now["hills"]
        if got["going"] == 1 and (not hills or hills[-1][:2] != [got["round"], got["hill"][0]]):
            # (the tick it came, from what is left of its time)
            hills.append([got["round"], got["hill"][0], tick, got["hill"][1]])
        if got["finish"] and self.now["finish"] is None:
            self.now["finish"] = tick
        self.last, self.tick = got, tick

    def close(self):
        self.now = self.last = None

    def rounds(self, got, tick):
        rounds, last = self.now["rounds"], self.last
        if not rounds or rounds[-1]["number"] != got["round"]:
            if rounds and rounds[-1]["ended"] is None:
                self.end(rounds[-1], last, tick)
            rounds.append({"number": got["round"], "began": got["began"], "ended": None})
        now = rounds[-1]
        now["sides"] = max(now.get("sides", 0), len(set(p["team"] for p in got["players"].values())))
        if got["going"] == 1:
            now["began"] = got["began"]
            # what stands at the map's places as the round begins, and as it ends
            if tick - got["began"] >= TICKS:
                now.setdefault("came", got["stands"])
                if got["guest"]:
                    now.setdefault("found", [tick, got["clock"]])
            now["went"] = got["stands"]
        elif now["ended"] is None and "went" in now:            # (a round has its number a second before it begins)
            self.end(now, got, tick)
        if now["ended"] is None:
            now.update(self.scores(got))        # (as it stands when the pause screen ends the game)

    @staticmethod
    def scores(got):
        teams = sorted(set(p["team"] for p in got["players"].values()))
        return {"scores": [[i, p["team"], p["score"], p["wins"]] for i, p in sorted(got["players"].items())],
                "team_scores": [[t] + got["teams"][t] for t in teams if 0 <= t < TEAMS_MOST]}

    def end(self, entry, got, tick):
        """A round that is over: its clock and scores as it ended."""
        playing = [p for p in got["players"].values() if p["lives"] != 0 or p["unit"] != -1]      # (not out of lives)
        entry.update(ended=tick, clock=got["clock"], guest=got["guest"], left=len(playing),
                     teams=sorted(set(p["team"] for p in playing if p["team"] >= 0)), **self.scores(got))

    def lives(self, got, tick):
        """The deaths and next lives seen by comparing this look with the last."""
        waiting = dict((d["player"], d) for d in self.now["deaths"] if d["back"] is None)
        for i, p in got["players"].items():
            before = self.last and self.last["players"].get(i)
            if i in waiting and p["unit"] != -1:
                waiting[i]["back"] = tick
            elif i in waiting and waiting[i]["asked"] is None and p["wait"] > 0:
                waiting[i]["asked"] = p["wait"] + tick - waiting[i]["tick"]
            elif before and before["unit"] != -1 and p["unit"] == -1 and got["going"] == 1:
                died = tick if got["guest"] else got["began"] + p["died"]
                self.now["deaths"].append({
                    "player": i, "team": p["team"], "tick": died, "round": got["round"], "lives": p["lives"],
                    "back": None, "asked": p["wait"] + tick - died if p["wait"] > 0 else None, "owes": before["owes"],
                    "own": any(o[0] == i and abs(o[1] - died) < 90 for o in self.own)})
            elif i in waiting:
                waiting[i]["lives"] = p["lives"]

    def suicide(self, player, tick):
        """The runner had PLAYER end its own life at about TICK."""
        self.own.append((player, tick))
        for d in self.games[-1]["deaths"] if self.games else []:
            if d["player"] == player and abs(d["tick"] - tick) < 90:
                d["own"] = True


def why_ended(entry, values, teams, players):
    """Why a round ended, from what stood there as it did: the time (game_engine_update_round_clock), a side's score
    (game_engine_add_player_score, game_engine_add_team_score), or fewer than two sides where there were more
    (game_engine_find_last_side_in_play)."""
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


def judge_end(game, asked):
    """The verdicts of {game ends ASKED} for one of Rules' games."""
    if not game or not game["rounds"]:
        return [("the end", asked, "no game was seen", False)]
    values, engine = values_of_game(game)
    teams, rounds, out = has_teams(values, engine), game["rounds"], []
    whole = [r for r in rounds if r["ended"] is not None]
    whys = [why_ended(r, values, teams, game["players"]) for r in whole]
    seen = whys[-1] if whys and rounds[-1]["ended"] is not None else "menu"
    words = {"score": "the score, %s to win" % (limit_of(values) or "none"),
             "time": "the time, %d s a round" % values[0xa], "left": "too few left", "menu": "the pause screen"}
    out.append(("the end", words.get(asked, asked), "%s, at tick %s of the game, %d player%s, engine %d" % (
        words[seen], game["finish"] if game["finish"] is not None else game["over"], game["players"],
        "" if game["players"] == 1 else "s", engine), seen == asked))
    kind, wins = values[0x0], max([w[3] for w in rounds[-1].get("scores") or []] or [0])
    if teams and rounds[-1].get("team_scores"):
        wins = max(w[2] for w in rounds[-1]["team_scores"])
    asks = "%d" % ROUNDS[kind] if kind in ROUNDS else "until one has won %d" % WINS_NEEDED.get(kind, 0)
    right = len(rounds) == ROUNDS[kind] if kind in ROUNDS else wins == WINS_NEEDED.get(kind)
    if asked in ("time", "score"):
        out.append(("rounds", "setting 0x0 at %d: %s" % (kind, asks), "%d, the most won %d" % (len(rounds), wins),
                    right))
    tied = [(a, b) for a, b in zip([None] + rounds, rounds)
            if b in whole and whys[whole.index(b)] == "time" and is_tie(b, teams)]
    if tied and kind in WINS_NEEDED:
        # (game_engine_get_sole_leader names no winner when the first place is shared, and game_engine_win_round then
        # counts no win)
        got = [wins_of(b, teams) - (wins_of(a, teams) if a else 0) for a, b in tied]
        out.append(("a tie", "nobody wins the round, and another follows",
                    "%d of %d tied rounds won; %d rounds in all" % (sum(n > 0 for n in got), len(got), len(rounds)),
                    not any(got) and rounds[-1] is not tied[-1][1]))
    # (the clock is the host's. A guest counts ticks of its own from the moment it came in, more of them than the host's
    # clock where the host is slow and fewer where it is slow itself, so there only the clock can be held: it ran down
    # to 0)
    timed = [r for r, why in zip(whole, whys) if why == "time"]
    if timed:
        lasted = [(r["ended"] - (r["found"][0] if r.get("guest") and r.get("found") else r["began"])) / TICKS
                  for r in timed]
        more = game.get("extra", 0.0)           # ({game extends N} held the one round open for so many seconds)
        out.append(("the clock", "%d s a round%s" % (values[0xa], ", and %.1f more" % more if more else ""), ", ".join(
            "from %d s as this guest came in to %d, in %.1f s of its own" % (r["found"][1], r["clock"], t)
            if r.get("guest") and r.get("found") else
            "%.1f s" % t for r, t in zip(timed, lasted)),
            all(r["clock"] <= 0 < r["found"][1] <= values[0xa] if r.get("guest") and r.get("found") else
                abs(t - values[0xa] - more) <= CLOCK_SLACK for r, t in zip(timed, lasted))))
    scored = [r for r, why in zip(whole, whys) if why == "score"]
    if scored:
        out.append(("the score", "%d to win" % limit_of(values), "; ".join(
            " ".join(str(s[2]) for s in r["scores"]) + (" (teams %s)" % " ".join(str(t[1]) for t in r["team_scores"])
                                                        if teams else "") for r in scored), True))
    if teams and 0x17 in values:
        said = [(t[0], t[1], team_score(values[0x17], [w[2] for w in r["scores"] if w[1] == t[0]]))
                for r in rounds for t in r["team_scores"]]
        out.append(("team scoring", "setting 0x17 at %d: %s" % (values[0x17], {
            0: "the sum", 1: "the least", 2: "the most"}.get(values[0x17], "?")),
                    "; ".join("team %d has %d of %d" % row for row in said),
                    all(shows == asks for _, shows, asks in said)))
    again = [(a["went"], b["came"]) for a, b in zip(rounds, rounds[1:]) if "went" in a and "came" in b]
    nothing = (0, -1)       # (past the map's places the table is zeros)
    stood = sum(thing not in nothing for went, _ in again for thing in went)
    if stood:
        # (game_engine_clear_map_for_round: with the setting on every thing at the map's places goes and is made anew,
        # else they all stay)
        stayed = sum(thing not in nothing and thing == now for went, came in again for thing, now in zip(went, came))
        out.append(("the map between rounds",
                    "setting 0xb at %d: %s" % (values[0xb], "all made anew" if values[0xb] else "all stays"),
                    "%d of %d things stayed" % (stayed, stood), stayed == (0 if values[0xb] else stood)))
    if engine == KING:
        out.append(judge_hills(game, values[0x28]))
    return out + judge_deaths(game, values, teams)


def is_tie(entry, teams):
    """Whether two sides or more share the first place of a round."""
    points = [row[1] for row in entry["team_scores"]] if teams else [row[2] for row in entry["scores"]]
    return len(points) > 1 and points.count(max(points)) > 1


def wins_of(entry, teams):
    return sum(row[2] for row in entry["team_scores"]) if teams else sum(row[3] for row in entry["scores"])


def standings(table, settled):
    """The places from scoreboard_get_player_rank for a game without teams that nobody left, from the players'
    score TABLE: rounds won, total points plus the current round's points, and with setting 0xc (SETTLED) the lives
    taken, the fewer lives lost and the assists (game_engine_compare_player_criterion's criteria 4, 6, 7, 8 and 9).
    Players who are equal in all of them share a place."""
    keys = [(-v[9], -(v[3] + v[2])) + ((-v[4], v[5], -v[8]) if settled else ()) for v in table]
    return [sum(other < key for other in keys) for key in keys]


def judge_standings(game, shown):
    """{game places NAME}: the verdict on the places SHOWN, regardless of which player has each."""
    values, _ = values_of_game(game)
    want = sorted(standings(game["table"], values[0xc]))
    deaths = ", ".join("%d taken and %d lost" % (v[4], v[5]) for v in game["table"])
    return ("the places", "setting 0xc at %d, %s: %s" % (
        values[0xc], "ties are settled" if values[0xc] else "ties stay", " ".join(str(n + 1) for n in want)),
            "%s, with lives %s" % (" ".join(str(n + 1) for n in sorted(shown)), deaths), sorted(shown) == want)


def team_score(way, scores):
    """What game_engine_add_team_score makes of a team's players' SCORES by setting 0x17: their sum, or the least or the
    most of them, which only rises."""
    return sum(scores) if way == 0 else max(0, min(scores) if way == 1 else max(scores))


def judge_hills(game, seconds):
    """Setting 0x28 (c_hill_game_engine::prepare_round and update): a new hill each so many seconds, 0 for never."""
    came = {}
    for number, _, tick, left in game["hills"]:
        came.setdefault(number, []).append(tick - (seconds * TICKS - left if seconds else 0))
    stood = [b - a for ticks in came.values() for a, b in zip(ticks, ticks[1:])]
    return ("the hill",
            "setting 0x28 at %d: %s" % (seconds, "a new one each %d s" % seconds if seconds else "one for the round"),
            "%d hills in %d rounds%s" %
            (len(game["hills"]), len(came),
             ", each for %s s" % " ".join("%.1f" % (n / TICKS) for n in stood) if stood else ""),
            bool(stood) and all(abs(n - seconds * TICKS) <= WAIT_SLACK for n in stood) if seconds else not stood)


def wait_of(d, game, values, teams):
    """The wait game_engine_player_death gives death D of GAME, in ticks. With teams setting 0x19 says how: 0 with the
    first of its own side that is to come back (player_join_team_respawn), 1 at the round's next whole number of waits,
    2 each for itself."""
    base = values[0x11] * TICKS
    more = (values[0x12] * TICKS if d["own"] else 0) + d["owes"]
    least, most, way = max(more, TICKS), max(base + more, TICKS), values.get(0x19, 2) if teams else 2
    if way == 1 and base:
        now = d["tick"] - next((r["began"] for r in game["rounds"] if r["number"] == d["round"]), 0)
        due = (now // base + 1) * base
        while due < now + least:
            due += base
        return due - now
    if way == 0:
        left = [o["tick"] + o["asked"] - d["tick"] for o in game["deaths"] if o is not d and o["asked"] is not None and
                o["round"] == d["round"] and o["team"] == d["team"] and o["tick"] <= d["tick"]]
        most = min([n for n in left if n > 0 and least <= n < most] or [most])
    return most


def judge_deaths(game, values, teams):
    """The waits for the next life and the lives of a game's deaths (game_engine_player_death,
    player_is_out_of_lives)."""
    out, deaths = [], [d for d in game["deaths"] if d["asked"] is not None]
    if deaths:
        wrong = [d for d in deaths if abs(d["asked"] - wait_of(d, game, values, teams)) > WAIT_SLACK]
        out.append(("respawn time", "setting 0x11 at %d s, 0x12 at %d s more for the player's own doing%s" % (
            values[0x11], values[0x12], ", 0x19 at %d: %s" % (values[0x19], WAYS_BACK[values[0x19]]) if teams else ""),
            "%d deaths, waits of %s s" % (len(deaths), ", ".join(sorted(set(
                "%.1f%s" % (d["asked"] / TICKS, " (own)" if d["own"] else "") for d in deaths)))), not wrong))
        owed = [d["owes"] for d in deaths if d["owes"]]
        if owed:
            out.append(("betrayal", "setting 0x1a: %d s more for each" % values[0x1a],
                        "%s s owed" % ", ".join("%.1f" % (n / TICKS) for n in owed),
                        values[0x1a] and all(n % (values[0x1a] * TICKS) == 0 for n in owed)))
        back = [d for d in deaths if d["back"] is not None]
        if game.get("alive") and places_of(game["alive"][-1][2], values, teams):
            out += judge_active(game, deaths, values, teams)
        elif back:
            late = [d["back"] - d["tick"] - d["asked"] for d in back]
            out.append(("the next life", "as the wait is over", "%d came, %.1f to %.1f s after it" % (
                len(back), min(late) / TICKS, max(late) / TICKS), -WAIT_SLACK <= min(late) and max(late) <= BACK_SLACK))
    if 0x1d in values and len(game["rounds"]) == 1 and game["deaths"] and all(d["own"] for d in game["deaths"]):
        # (the first type's 0x2bc000: a point less for a player's own doing with 0x1d, and for any death with 0x1e)
        each = -(values[0x1d] + values[0x1e])
        rows = []
        for i, _, score, _ in game["rounds"][0]["scores"]:
            seen = sum(d["player"] == i for d in game["deaths"])
            if seen:        # (a last life ends the game with it, before a look can see that death)
                seen += seen + 1 == values[0x10] and score == each * (seen + 1)
                rows.append((i + 1, score, each * seen))
        out.append(("points for one's own death",
                    "settings 0x1d at %d, 0x1e at %d: %d each" % (values[0x1d], values[0x1e], each),
                    "; ".join("player %d has %d of %d" % row for row in rows),
                    all(shows == asks for _, shows, asks in rows)))
    if values[0x10] and game["deaths"]:
        out.append(judge_lives(game, values[0x10]))
    return out


def places_of(players, values, teams):
    """How many players of each side may play at once, {side: number}, where fewer than it has: by setting 0x5a
    (player_respawn_is_queued: so many, of each side with teams) and 0x6f (player_respawn_is_balance_limited: with teams
    no side more than the smallest has, and never fewer than two). PLAYERS: [side, player, whether it plays] of each.
    The side is None without teams."""
    sides, caps = [side for side, _, _ in players], {}
    for side in set(sides) if teams else (None,):
        size = sides.count(side) if teams else len(sides)
        least = [values[0x5a]] if values[0x5a] else []
        if teams and values.get(0x6f) and len(set(sides)) > 1:
            least.append(max(2, min(map(sides.count, set(sides)))))
        if least and min(least) < size:
            caps[side] = min(least)
    return caps


def judge_active(game, deaths, values, teams):
    """A side with more players than may play at once (places_of): nobody comes in while so many of it play, and the
    wait for the next life runs only while a place is free for the player (game_engine_update_player_respawn): whoever
    died before it goes first."""
    out, looks = [], [(tick, players, places_of(players, values, teams)) for tick, _, players in game["alive"]]

    def play(players, side):
        return sum(on for of, _, on in players if side in (None, of))
    for side, most in sorted(looks[-1][2].items(), key=str):
        grew = [play(b, side) for (_, a, _), (_, b, caps) in zip(looks, looks[1:])
                if side in caps and play(b, side) > play(a, side)]
        mine, kept, wrong = [d for d in deaths if side in (None, d["team"])], 0, []
        for d in mine:
            end, ran = game["over"] if d["back"] is None else d["back"], 0
            for (tick, players, caps), after in zip(looks, [look[0] for look in looks[1:]] + [end]):
                died = dict((o["player"], o["tick"]) for o in deaths if o["tick"] <= tick)
                first = [i for of, i, on in players if not on and i != d["player"] and side in (None, of) and
                         (died.get(i, -1), i) < (d["tick"], d["player"])]
                if side not in caps or play(players, side) + len(first) < caps[side]:
                    ran += max(0, min(after, end) - max(tick, d["tick"]))
            kept += end - d["tick"] > d["asked"] + BACK_SLACK
            if ran > d["asked"] + BACK_SLACK or d["back"] is not None and ran < d["asked"] - BACK_SLACK:
                wrong.append("player %d waited %.1f s with a place free" % (d["player"] + 1, ran / TICKS))
        out.append(("players at once", "%d of %s" % (most, "all" if side is None else "side %d" % side),
                    "%d at the most as one came in; %d of %d had to wait for a place%s" % (
                        max(grew or [0]), kept, len(mine), "".join("; " + w for w in wrong)),
                    bool(mine) and max(grew or [0]) <= most and not wrong))
    return out


def judge_lives(game, lives):
    """Setting 0x10: each death of a round takes one life, and no life follows the last."""
    wrong, seen = [], []
    for i in sorted(set(d["player"] for d in game["deaths"])):
        for number in sorted(set(d["round"] for d in game["deaths"] if d["player"] == i)):
            those = [d for d in game["deaths"] if d["player"] == i and d["round"] == number]
            left = [d["lives"] for d in those]
            seen.append("player %d: %s" % (i + 1, " ".join(map(str, left))))
            if (left != [max(lives - 1 - n, 0) for n in range(len(left))] or len(left) > lives
                    or left[-1] == 0 and those[-1]["back"] is not None
                    and not game_round_after(game, number, those[-1]["back"])):
                wrong.append(i)
    return ("lives", "setting 0x10 at %d a round" % lives, "left after each death: " + "; ".join(seen), not wrong)


def game_round_after(game, number, tick):
    """Whether a round after NUMBER had begun by TICK, allowing WAIT_SLACK ticks more."""
    return any(r["number"] > number and r["began"] <= tick + WAIT_SLACK for r in game["rounds"])


class LevelLook:
    """One look GOT at a running game, for the verdicts of {game holds NAME}."""

    def __init__(self, probe, got):
        self.probe, self.got, self.level, self.players = probe, got, Level(probe), got["players"]
        self.values, self.engine = settings_of(got)
        units = {i: self.level.carried(player["unit"]) for i, player in self.players.items() if player["unit"] != -1}
        self.alive = {i: unit for i, unit in sorted(units.items()) if unit}         # what each player who lives has
        self.juggernauts = [i for i in self.alive if self.engine == JUGGERNAUT and got["juggernauts"] >> i & 1]

    def setting(self, i, juggernauts, others):
        """A setting's value for player I: a juggernaut has some of its own."""
        return self.values[juggernauts if i in self.juggernauts else others]


def judge_level(probe, got, choices):
    """{game holds NAME}: the verdicts of one look GOT at the running game. CHOICES: the weapons each value of setting
    0x53 puts on the map (weapon_choices)."""
    look = LevelLook(probe, got)
    return (judge_players(look) + judge_type(look) + judge_bodies(look) + judge_hands(look) +
            judge_weapons(look, choices) + judge_equipment(look))


def judge_players(look):
    """The sides, the lives left and the round's clock."""
    values, got = look.values, look.got
    teams, shown = has_teams(values, look.engine), [player["team"] for _, player in sorted(look.players.items())]
    lives = [player["lives"] for player in look.players.values()]
    gone = (look.probe.tick - got["began"]) / TICKS
    wants = values[0xa] - gone if values[0xa] else gone
    return [("teams", "on" if teams else "off", "players on teams %s" % " ".join(map(str, shown)),
             all(0 <= t < TEAMS_MOST for t in shown) if teams else len(set(shown)) == len(shown) or set(shown) == {-1}),
            ("lives", "setting 0x10 at %d" % values[0x10], " ".join(map(str, lives)),
             all(0 <= n <= values[0x10] for n in lives) if values[0x10] else set(lives) <= {-1}),
            ("the clock", "setting 0xa at %d s: %s" % (values[0xa], "counts down" if values[0xa] else "counts up"),
             "%d s after %.1f s" % (got["clock"], gone), abs(got["clock"] - wants) <= CLOCK_SLACK)]


def judge_type(look):
    """What one type of game has of its own: a juggernaut, territories, a hill, balls, flags or bombs."""
    values, got, engine = look.values, look.got, look.engine
    if engine == JUGGERNAUT:
        ones = look.juggernauts
        return [("juggernaut", "one of the players",
                 "player%s %s" % ("" if len(ones) == 1 else "s", " ".join(str(i + 1) for i in ones)), bool(ones))]
    if engine == TERRITORIES:
        want = tuple(max(values[n], 1) * TICKS for n in (0x62, 0x63)) + (values[0x4a],)
        return [("territories",
                 "settings 0x62 at %d s, 0x63 at %d s, 0x4a at %d" % (values[0x62], values[0x63], values[0x4a]),
                 "%d and %d ticks, %d" % got["territories"], got["territories"] == want)]
    if engine == KING:
        return [("the hill", "setting 0x28 at %d s" % values[0x28], "%d ticks left of it" % got["hill"][1],
                 0 < got["hill"][1] <= values[0x28] * TICKS if values[0x28] else True)]
    if engine == ODDBALL:
        return [("balls", "setting 0x2b at %d" % values[0x2b], "%d in the level" % len(got["things"]),
                 len(got["things"]) == values[0x2b])]
    if engine not in (CTF, ASSAULT):
        return []
    # (ctf_slot_is_active: with 1 the flag is that of one side that plays, and the bombs those of all the others that
    # do)
    what, setting, one_sides = (("flags", 0x32, "one side's") if engine == CTF
                                else ("bombs", 0x3b, "one for each side but the first"))
    value, sides = values[setting], set(player["team"] for player in look.players.values())
    there = sorted(got["things"])
    right = there == [NEUTRAL] if value == 2 else sides <= set(there) and NEUTRAL not in there if value != 1 else \
        len(there) == (1 if engine == CTF else len(sides) - 1) and set(there) <= sides
    return [(what, "setting 0x%x at %d: %s" %
                   (setting, value, ("one for each side", one_sides, "one that is nobody's")[value]),
             "%d in the level, of side%s %s, with %d side%s playing" %
             (len(there), "" if len(there) == 1 else "s", " ".join(map(str, there)) or "none", len(sides),
              "" if len(sides) == 1 else "s"),
             right)]


def judge_bodies(look):
    """What the players who live are like: shields, camouflage, the motion sensor and grenades."""
    values, alive, players, out = look.values, look.alive, look.players, []
    if values[0x13] in SHIELDS:
        # (game_engine_get_maximum_shield: a juggernaut's own are 3 with setting 0x47, else no more than 1)
        shield = SHIELDS[values[0x13]]
        want = {i: ((3.0 if values[0x47] else min(shield, 1.0)) if i in look.juggernauts else shield) *
                HANDICAPS.get(players[i]["handicap"], 1.0) for i in alive}
        out.append(("shields", "setting 0x13 at %d, handicaps %s: %s" %
                               (values[0x13], " ".join(str(players[i]["handicap"]) for i in alive),
                                " ".join("%g" % want[i] for i in alive)),
                    " ".join("%.2f" % unit[0] for unit in alive.values()), bool(alive) and all(abs(
                        unit[0] - want[i]) < 0.02 or values[0x13] == 2 and unit[0] > 0.9 for i, unit in alive.items())))
    probe = look.probe
    sensors = [read_block(probe.mem, probe.at(HUDS) + players[i]["local"] * HUD_SIZE + HUD_SENSOR, 1) for i in alive]
    want = [bool(look.setting(i, 0x49, 0x14)) for i in alive]
    out.append(("motion sensor", " ".join("on" if on else "off" for on in want),
                " ".join("shown" if s and s[0] else "none" for s in sensors),
                bool(sensors) and [bool(s and s[0]) for s in sensors] == want))
    want = [bool(look.setting(i, 0x48, 0x15)) for i in alive]
    out.append(("camouflage", " ".join("on" if on else "off" for on in want),
                " ".join("%.2f" % unit[1] for unit in alive.values()),
                bool(alive) and [unit[1] > 0.5 for unit in alive.values()] == want))
    out.append(("grenades", "on" if values[0x58] else "off",
                " ".join("%d+%d" % tuple(unit[2]) for unit in alive.values()),
                bool(alive) and all((sum(unit[2]) > 0) == bool(values[0x58]) for unit in alive.values())))
    return out


def judge_hands(look):
    """The weapons that the players who live have in their hands."""
    listed, hands, starts = look.level.listed(), [look.values[0x59], look.values[0x5e]], start_choices(ROOT)
    if not look.alive or not listed or not any(hands):
        return []
    tags = [(v, listed[starts[v]]) for v in hands if v in starts and starts[v] < len(listed)]
    # (the rules' list has numbers without a weapon: such a hand stays empty)
    want, lacks = set(tag for _, tag in tags if tag != NOTHING), [v for v, tag in tags if tag == NOTHING]
    shown = [unit[3] for unit in look.alive.values()]
    return [("starting weapons", "settings 0x59 at %d, 0x5e at %d%s" % (hands[0], hands[1], "".join(
        " (the map's rules have no weapon %d)" % v for v in lacks)),
             "; ".join(" ".join("number %d" % listed.index(t) if t in listed else "another" for t in held) or "none"
                       for held in shown),
             all(want <= set(held) and len(held) <= 2 - hands.count(1) and all(t in listed for t in held)
                 for held in shown))]


def judge_weapons(look, choices):
    """The weapons on the map, and the waits of the places where none stands."""
    values, listed = look.values, look.level.listed()
    guns = [p for p in look.level.places((WEAPON_PLACE,)) if any(t in listed for t in p.names)]
    if not guns or not listed:
        return []
    value = values[0x53]

    def others(way):
        """The places where something stands that this WAY of choosing would not put there."""
        out = []
        for place in guns:
            puts = [placed(choices, way, listed.index(t)) for t in place.names if t in listed]
            if place.stands is not None and place.stands not in [listed[n] for n in puts if 0 <= n < len(listed)]:
                out.append(place)
        return out

    wrong = min((others(way) for way in (range(2, 19) if value == 19 else [value])), key=len)
    empty = sum(p.stands is None for p in guns)
    out = [("weapons on the map", "setting 0x53 at %d" % value, "%d places, %d kinds, %d empty%s" % (
        len(guns), len(set(p.stands for p in guns) - {None}), empty, ", %d not as asked" % len(wrong) if wrong else ""),
        not wrong and (empty == len(guns) if value == 1 else empty <= len(guns) // 3))]
    waits = [(respawn_seconds(p.seconds, values[0x57]), p.wait) for p in guns if p.stands is None and p.wait != 1]
    gone = (look.probe.tick - look.got["began"]) / TICKS
    if waits:       # (the check counts repeating waits from the round's beginning, except for no respawn)
        out.append(("weapon respawn", "setting 0x57 at %d: %s" % (values[0x57], ", ".join(
            sorted(set("never" if s < 0 else "%d s" % s for s, _ in waits)))),
                    "the waits now: %s" % " ".join(map(str, sorted(set(w for _, w in waits)))),
                    all(w < 0 if s < 0 else min((w + gone) % s, -(w + gone) % s) <= 2 for s, w in waits)))
    return out


def judge_equipment(look):
    """Checks whether grenades, overshields and camouflage appear on the map as the game settings allow.
    game_engine_filter_item_by_options goes by the items a place names, not by its kind, and lets other items through."""
    values, (grenades, powers), out = look.values, look.level.extras(), []
    places = look.level.places((POWER_PLACE, GRENADE_PLACE))
    lets = dict([(t, values[0x56]) for t in grenades] +
                list(zip(powers, (values[0x55], values[0x54] and values[0x13] != 1))))
    for those, what in ((grenades, "grenades on the map"), (powers[1:], "overshields on the map"),
                        (powers[:1], "camouflage on the map")):
        named = [p for p in places if set(p.names) & set(those)]
        if not named:
            continue
        sure = [p for p in named if len(set(bool(lets.get(t, True)) for t in p.names)) == 1]
        on, there = bool(lets[those[0]]), sum(p.stands is not None for p in sure)
        out.append((what, "on" if on else "off", "%d of %d places full%s" % (
            there, len(sure),
            ", %d more with other things in turn" % (len(named) - len(sure)) if len(named) > len(sure) else ""),
                    not sure or (there > len(sure) // 2 if on else there == 0)))
    return out


def is_grown(probe):
    """Whether a juggernaut has the shields and the camouflage its settings give it: both come up over some seconds."""
    got = read_game(probe.mem, probe.at)
    values, engine = settings_of(got) if got else ({}, None)
    if engine != JUGGERNAUT:
        return True
    ones = [Level(probe).carried(p["unit"]) for i, p in got["players"].items()
            if p["unit"] != -1 and got["juggernauts"] >> i & 1]
    return any(ones) and all(a[0] > 2.99 or not values[0x47] for a in ones if a) and all(
        a[1] > 0.5 or not values[0x48] for a in ones if a)


def clock_within(got, seconds):
    """Whether a round goes on and its clock shows at most SECONDS, counting up or down."""
    return bool(got) and got["going"] == 1 and got["clock"] <= seconds


def same_end_as_others(probe, game):
    """In a game of several copies: whether this one's players, teams and scores at the end match the last other
    copy asked in the past 90 seconds."""
    if not game or not game["rounds"]:
        return []
    mine = [[i, team, score, wins] for i, team, score, wins in game["rounds"][-1].get("scores") or []]
    said = probe.shared.setdefault("ends", [])
    others = [e for e in said if e[0] is not probe and time.time() - e[1] < 90]
    said.append((probe, time.time(), mine))
    if not others:
        return []

    def words(rows):
        return "; ".join("player %d of team %d has %d, %d won" % (i + 1, team, score, wins)
                         for i, team, score, wins in rows)
    return [("the other copy", "the same: %s" % words(others[-1][2]), words(mine), mine == others[-1][2])]
