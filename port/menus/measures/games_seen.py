"""The games that a run plays, as the runner's looks at them found them: rounds, scores, deaths and lives."""
from measures.game import TEAMS_MOST, read_game
from measures.layout import TICKS
from runner.facts import VARIANT_ENGINE

LOOK_TICKS = 3              # how far the level may go on while one look reads the game
SUICIDE_WINDOW = 90         # ticks between the report and the death, in either order


def matches_suicide(death, player, tick):
    """Return True if the report is for the same player and close enough to the observed death."""
    return death["player"] == player and abs(death["tick"] - tick) < SUICIDE_WINDOW


class GamesSeen:
    """The games of one run, as look() found them, the newest last: what the verdicts on a game's end and on its
    players' lives (endings.py, lives.py) go by. ADDRESS gives a global's place by its name, CLOCK the level's tick at
    the moment it is asked."""

    def __init__(self, address, clock=None):
        self.clock = clock
        self.address, self.games, self.now, self.last, self.tick, self.own = address, [], None, None, None, []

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
        if self.now is not None and tick < self.tick:
            self.close()
        if self.now is None:
            if got["finish"]:
                return              # (the game that is over, seen once more on the way out)
            raw = got["variant"]
            self.now = {"bytes": raw[VARIANT_ENGINE:].hex(), "began": tick, "players": len(got["players"]),
                        "rounds": [], "deaths": [], "hills": [], "alive": [], "finish": None, "over": None}
            self.games.append(self.now)
        if self.changes_round(got):
            return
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
            # Save the tick when we first see this hill and its remaining ticks.
            # judge_hills in endings.py uses both to find when the hill appeared.
            hills.append([got["round"], got["hill"][0], tick, got["hill"][1]])
        if got["finish"] and self.now["finish"] is None:
            self.now["finish"] = tick
        self.last, self.tick = got, tick

    def was_held_up(self, tick):
        """Whether what a look just read of the game is too late to belong to the look's TICK. A busy PC can stop the runner for a
        while between the two. The level's clock, read once more, tells: it has gone on by more than LOOK_TICKS, or back as
        when another level begins, or there is none any more. The next look is a tenth of a second away.
        If the runner gave no way to read the clock (self.clock), every reading counts."""
        now = self.clock() if self.clock else tick
        return now is None or not 0 <= now - tick <= LOOK_TICKS

    def changes_round(self, got):
        """Whether the game is just changing to its next round, which goes on already by its state and its number: its
        start is still the one of the round before (game_engine_on_round_state_changed notes it last), and its map can
        be half cleared (game_engine_prepare_round). Nothing in such a look counts."""
        before = [r["began"] for r in self.now["rounds"] if r["number"] != got["round"]]
        return got["going"] == 1 and bool(before) and got["began"] == before[-1]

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
                death = {
                    "player": i, "team": p["team"], "tick": died, "round": got["round"], "lives": p["lives"],
                    "back": None, "asked": p["wait"] + tick - died if p["wait"] > 0 else None, "owes": before["owes"],
                }
                death["own"] = any(matches_suicide(death, player, reported) for player, reported in self.own)
                self.now["deaths"].append(death)
            elif i in waiting:
                waiting[i]["lives"] = p["lives"]

    def suicide(self, player, tick):
        """The runner had PLAYER end its own life at about TICK."""
        self.own.append((player, tick))
        for d in self.games[-1]["deaths"] if self.games else []:
            if matches_suicide(d, player, tick):
                d["own"] = True
