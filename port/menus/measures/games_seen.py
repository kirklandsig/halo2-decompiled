"""The games that a run plays, as the runner's looks at them found them: rounds, scores, deaths and lives."""
from measures.game import TEAMS_MOST, read_game
from measures.layout import TICKS
from runner.facts import VARIANT_ENGINE

LAST_TICK = "over"          # The JSON table keeps the last observation here, even if no finish flag was seen.
LOOK_TICKS = 3              # how far the level may go on while one look reads the game
SUICIDE_WINDOW = 90         # ticks between the report and the death, in either order


def matches_suicide(death, player, tick):
    """Return True if the report is for the same player and close enough to the observed death."""
    return death["player"] == player and abs(death["tick"] - tick) < SUICIDE_WINDOW


class GamesSeen:
    """The games of one run, as look() found them, the newest last: what the verdicts on a game's end and on its
    players' lives (endings.py, lives.py) go by. ADDRESS gives a global's place by its name, CLOCK the level's tick at
    the moment it is asked.

    A game's record: "bytes" is the variant from its engine field on, in hexadecimal. "began" is the tick of the first
    look, "finish" that of the first look with the finish flag set, or None, and "over" that of the last look. "players"
    is the most players seen at once, "table" each player's row of scores at the last look. "hills" lists [round, hill,
    the tick it was first seen, the ticks it had left then]. "alive" lists [tick, round, [[team, player, whether the
    player has a unit], ...]] for changes in play. {game extends N} adds "extra", the expected extra time in seconds.

    A round in "rounds": "number", "began" and "ended" (a tick, None while it goes on), "sides" (the most seen), "scores"
    and "team_scores". "came" and "went" record the objects at the map's places on the first reading at least a second
    into play and the last reading in play. A guest also saves [tick, clock] in "found" when it records "came".
    end() adds the clock, the players left and their teams.

    A death in "deaths": "player", "team", "round", "tick", "lives" (those left), "asked" (the wait in ticks from the
    death, or None), "owes" (the penalty in ticks), "back" (the tick of the next life, or None) and "own" (whether the
    runner reported it as a suicide)."""

    def __init__(self, address, clock=None):
        self.address, self.clock = address, clock
        self.games, self.game = [], None
        self.last = self.tick = None    # Last reading that counted and its level tick.
        self.suicides = []              # (player, tick) for each suicide the runner reported.

    def look(self, mem, tick):
        """Update the current game's record from one reading at the level's TICK.
        TICK is None while no level runs. Close the record if the game disappears,
        its state falls below 1 or the level clock goes backward."""
        got = read_game(mem, self.address) if tick is not None else None
        if got is None or got["state"] < 1:
            self.close()
            return
        if self.was_held_up(tick):
            return
        if self.game is not None and tick < self.tick:
            self.close()
        if self.game is None:
            if got["finish"]:
                return              # (the game that is over, seen once more on the way out)
            raw = got["variant"]
            self.game = {"bytes": raw[VARIANT_ENGINE:].hex(), "began": tick, "players": len(got["players"]),
                         "rounds": [], "deaths": [], "hills": [], "alive": [], "finish": None, LAST_TICK: None}
            self.games.append(self.game)
        if self.changes_round(got):
            return
        self.game[LAST_TICK] = tick
        self.game["table"] = [list(p["table"]) for _, p in sorted(got["players"].items())]
        self.game["players"] = max(self.game["players"], len(got["players"]))
        self.rounds(got, tick)
        self.lives(got, tick)
        sides = sorted([p["team"], i, p["unit"] != -1] for i, p in got["players"].items())
        if got["going"] == 1 and (not self.game["alive"] or self.game["alive"][-1][1:] != [got["round"], sides]):
            self.game["alive"].append([tick, got["round"], sides])
        hills = self.game["hills"]
        if got["going"] == 1 and (not hills or hills[-1][:2] != [got["round"], got["hill"][0]]):
            # Save the tick when we first see this hill and its remaining ticks.
            # judge_hills in endings.py uses both to find when the hill appeared.
            hills.append([got["round"], got["hill"][0], tick, got["hill"][1]])
        if got["finish"] and self.game["finish"] is None:
            self.game["finish"] = tick
        self.last, self.tick = got, tick

    def was_held_up(self, tick):
        """Whether what a look just read of the game is too late to belong to the look's TICK. A busy PC can stop the runner for a
        while between the two. The level's clock, read once more, tells: it has gone on by more than LOOK_TICKS, or back as
        when another level begins, or there is none any more. The watch aims for ten looks a second.
        If the runner gave no way to read the clock (self.clock), every reading counts."""
        level_tick = self.clock() if self.clock else tick
        return level_tick is None or not 0 <= level_tick - tick <= LOOK_TICKS

    def changes_round(self, got):
        """Return True if the reading catches the game partway through a round change.
        "going" says play is active, but the start tick matches the last recorded round
        with a different number. On the host, "going" is the requested state.
        game_engine_apply_round_state sets the start tick after game_engine_prepare_round,
        which may have partly cleared the map. Discard the whole reading."""
        before = [r["began"] for r in self.game["rounds"] if r["number"] != got["round"]]
        return got["going"] == 1 and bool(before) and got["began"] == before[-1]

    def close(self):
        self.game = self.last = None

    def rounds(self, got, tick):
        """Bring the game's rounds up to date from the reading GOT: add a new round, and close one that is over."""
        rounds, last = self.game["rounds"], self.last
        if not rounds or rounds[-1]["number"] != got["round"]:
            if rounds and rounds[-1]["ended"] is None:
                self.end(rounds[-1], last, tick)
            rounds.append({"number": got["round"], "began": got["began"], "ended": None})
        current_round = rounds[-1]
        sides = {p["team"] for p in got["players"].values()}
        current_round["sides"] = max(current_round.get("sides", 0), len(sides))
        if got["going"] == 1:
            current_round["began"] = got["began"]
            # Keep the first placements seen at least a second into play and the latest ones seen in play.
            if tick - got["began"] >= TICKS:
                current_round.setdefault("came", got["stands"])
                if got["guest"]:
                    current_round.setdefault("found", [tick, got["clock"]])
            current_round["went"] = got["stands"]
        elif current_round["ended"] is None and "went" in current_round:
            # A round has its number a second before it begins. Only a round seen in play can end here.
            self.end(current_round, got, tick)
        if current_round["ended"] is None:
            current_round.update(self.scores(got))        # (as it stands when the pause screen ends the game)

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
        waiting = {death["player"]: death for death in self.game["deaths"] if death["back"] is None}
        for i, p in got["players"].items():
            before = self.last and self.last["players"].get(i)
            if i in waiting and p["unit"] != -1:
                waiting[i]["back"] = tick
            elif i in waiting and waiting[i]["asked"] is None and p["wait"] > 0:
                waiting[i]["asked"] = p["wait"] + tick - waiting[i]["tick"]
            elif before and before["unit"] != -1 and p["unit"] == -1 and got["going"] == 1:
                died = tick if got["guest"] else got["began"] + p["died"]
                death = {
                    "player": i, "team": p["team"], "tick": died, "round": got["round"], "lives": p["lives"],
                    "back": None, "asked": p["wait"] + tick - died if p["wait"] > 0 else None, "owes": before["owes"],
                }
                death["own"] = any(matches_suicide(death, player, reported) for player, reported in self.suicides)
                self.game["deaths"].append(death)
            elif i in waiting:
                waiting[i]["lives"] = p["lives"]

    def suicide(self, player, tick):
        """The runner had PLAYER end its own life at about TICK."""
        self.suicides.append((player, tick))
        for death in self.games[-1]["deaths"] if self.games else []:
            if matches_suicide(death, player, tick):
                death["own"] = True
