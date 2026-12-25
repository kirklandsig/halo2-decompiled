"""port/menus/games.py: how a game ends, and whether its rules hold while it runs.

run.py looks at the running game ten times a second and hands each look to Rules, which keeps for every game that was
played its rounds (when each began and ended, the clock, the scores), its deaths (how long each player had to wait and
when the next life began) and its end. A step of a script asks for a verdict in its comment, before its press is made:

    {game ends WHY}    the game that is just over ended by WHY: time, score, left (too few players or teams were left)
                       or menu (the pause screen's end game); its rounds, waits and lives went by its variant
    {game holds NAME}  the running game shows what its variant sets: teams, shields, handicap, camouflage, grenades, what
                       a player carries, the weapons and equipment on the map, their waits, lives, the clock
    {game dies N}      the player at the step's gamepad ends N lives of its own, with grenades at its feet
    {game kills N}     the player at the step's gamepad walks to another player and ends N of that one's lives
    {game spares N}    the same with friendly fire off: N seconds of fire do another player of its team no harm
    {game fires N}     the same player fires for N seconds or until its weapon is loaded again: its rounds go down
    {game runs N}      it runs for N seconds: a juggernaut's or a carrier's speed against that of the first player asked
    {game takes N}     it picks up the nearest flag, bomb or ball it may and keeps it for N seconds
    {game hits N}      the same until N of its shots took something of the other's shields: how much one takes, against
                       the first time it was asked
    {game strikes N}   {game kills N} with strikes only, at the leader if there is one: the points it has for them (setting 0x1c)
    {game spites N}    of the two players who are no juggernaut one ends N lives of the other: what that costs it (setting 0x44)
    {game scores N}    who carries the other side's flag brings it to its own goal, and stands there for N seconds if it has no
                       point for it: by setting 0x35 there is none while its own flag is away
    {game primes N}    who carries a bomb arms it for N seconds at the other side's goal, lets it fall and walks off: its charge
                       (setting 0x61) and its way home (setting 0x3d)
    {game arms N}      it stands there until the bomb is armed (setting 0x3f), puts it down and has N points once it is gone off
    {game extends N}   it keeps a flag or a bomb N seconds past the round's time, lets it fall and walks off: with setting 0x33 or
                       0x3c the round goes on for that long, and without them it does not
    {game marks N}     for N seconds: whether the game draws its marker over each flag, bomb and ball, as setting 0x2f, 0x3a or 0x43
                       says for this screen's only player
    {game near over}   waits until the game is over
    {game near N}      waits until the round's clock has no more than N seconds left
    {game round N}     waits until the game's round N goes on
    {game places NAME} on the results: the players' places are those the game's own order of its criteria gives, with ties or,
                       by setting 0xc, with none
    {page N}           the results screen shows its page N (1 to 6)
    {session N}        waits until the session has N machines; {session N host} until this copy is its host too, {session N
                       guest} until another is
    {film comes}       the film over an idle title or main menu opens after the game's own wait and is left to its end;
                       {film ends BUTTON} ends one with a press, {film stays away} wants none (idle_film)
    {campaign WHAT}    a campaign's step did what the game's own code says (campaign_steps)

What each setting should do is read out of the game's source; test.py holds the offsets here to it.
Only numbers are read and kept. Python 3, standard library only.
"""

import heapq
import itertools
import math
import os
import random
import re
import struct
import time
import zlib

import films as showing
import settings as measuring
from settings import block, word

OPTIONS, ENGINE, PLAYERS = measuring.OPTIONS, measuring.ENGINE, measuring.PLAYERS
STATE_AT, CAMPAIGN, SHARED = 0x8, 1, 2                  # the game options' kind of game: 1 a campaign's, 2 a game of a lobby's
MODE_AT, GUEST = 0xc, 4                                  # their part in a network game: 4 for a copy that is not the host
FINISH_FLAG = 0x1128
# the engine's globals (s_game_engine_globals): the round's state and number, the tick it began at, its clock in seconds
# (what is left with a limit, what has gone by without one), each player's score and each team's, and the game's state (1: a round goes on)
GLOBALS_SIZE, ROUND_STATE, ROUND_NUMBER, ROUND_BEGAN, CLOCK, GOING = 0xcb0, 0x6c, 0x6e, 0x70, 0xe0, 0xc04
SCORES, SCORE_SIZE, TEAM_SCORES, TEAM_SCORE_SIZE, WINS, TEAMS_MOST = 0x308, 0x1c, 0x4c8, 0x12, 0xe, 8
# a player (s_engine_player): salt and flags, the player's unit, team and handicap, the ticks until the next life, the
# round's tick of the last death and the lives left (-1: no end of them); what it owes for a betrayal, in ticks
PLAYER_SIZE, PLAYERS_MOST, POOL_DATA = measuring.PLAYER_SIZE, measuring.PLAYERS_MOST, measuring.POOL_DATA
LEFT_FLAG, PLAYER_LOCAL, PLAYER_UNIT, PLAYER_TEAM, PLAYER_HANDICAP = 2, 0x28, measuring.PLAYER_UNIT, 0xc0, 0xc1
PLAYER_WAIT, PLAYER_OWES, PLAYER_LIVES, PLAYER_DIED = 0x164, 0x168, 0x1ac, 0x1b4
UNIT_PLACE, UNIT_CAMOUFLAGE = 0x30, 0x2b0
OBJECT_CARRIER, PLACE_LEFT, PLACE_AT = 0x14, 0x10, 0x40    # what carries an object; a place's rules and its middle
SEATS = (0x248, "driver"), (0x24c, "gunner")              # a vehicle's: the unit that drives it, and the one that fires its weapon
NEAR_RULES, NEAR_BY = 0x534, 0x28                         # in the rules: how near a player keeps a vehicle from being replaced
THINGS, THING_SIZE, THINGS_MOST = 0xc18, 0x10, 9          # a game's balls and flags: their count; an object, a side and a carrier each
ROUNDS_AT = 0x22a                                         # a weapon's rounds: those left over, and those loaded
TICKS = measuring.TICKS
# game_engine_win_round: the rounds a game has, by setting 0x0: so many, or the first to win so many
ROUNDS = {0: 1, 1: 2, 2: 4, 3: 6}
WINS_NEEDED = {4: 2, 5: 3, 6: 4}
# game_engine_is_team_game: teams are the variant's bit 0x5b, whatever the type; the menus offer it for three of the seven, three
# always have it set, and the juggernaut's never has
TEAM_ENGINES, LONE_ENGINES = (1, 8, 9), (7,)
CTF, SLAYER, ODDBALL, KING, JUGGERNAUT, TERRITORIES, ASSAULT, NEUTRAL = 1, 2, 3, 4, 7, 8, 9, 8     # the last: the side of a thing nobody owns
JUGGERNAUT_SPEEDS = {0: 0.75, 1: 1.0, 2: 1.5}            # c_juggernaut_engine::get_player_speed_multiplier reads setting 0x60
# who carries a flag, a bomb or a ball: the settings of its speed (get_player_speed_multiplier returns 0.75, 1 or 1.25), of its camouflage,
# of the harm it does (more at 0) and of the harm it takes (player_has_bonus, called by game_engine_damage_scale_between_players and game_engine_update_player_camouflage)
CARRIERS = {CTF: (0x37, 0x6b, 0x38, 0x6a), ASSAULT: (0x40, 0x6e, 0x41, 0x6d), ODDBALL: (0x2d, 0x64, 0x2c, 0x66)}
CARRIER_SPEEDS = {0: 0.75, 1: 1.0, 2: 1.25}
RIDES = {CTF: 0x39, ASSAULT: 0x42, ODDBALL: 0x2e}        # and the setting that lets it drive (game_engine_carrier_barred_from_vehicles)
# a type's own part of the engine's globals begins at +0xfc: the hill that is on and the ticks until the next one; the
# juggernauts, a bit a player; the territories' two waits in ticks and what 0x4a gives
# (c_territories_game_engine::initialize_for_map)
OWN_AT, HILL_AT, TERRITORIES_AT = 0xfc, 0x1a0, 0x110
# the hill that is on (s_hill_polygon): its middle and how far it reaches; and a player's ticks inside it (0: outside)
HILL_MIDDLE, PLAYER_INSIDE = 0x164, 0x1b8
# a side's flag (s_slot_table): the seconds until it goes home by itself (-1: it does not lie about), and whether it is away
FLAG_SECONDS, FLAG_STATE, FLAG_AWAY = 0x114, 0x170, 1
# more of the same table: a base's two goals (markers of the scenario, -1 for none), each goal's radius and how far it reaches
# down and up; a bomb's charge in ticks (-1: none) and what is known of it: planted, armed; and the side each base belongs to
GOALS_AT, GOAL_BOUNDS, BOUNDS_APART, BASES, CHARGE_AT, PLANTED, ARMED = (0x14, 0x26), 0x3c, 0x6c, 9, 0x1a0, 2, 8
BASE_SIDES, MARKERS, MARKER_SIZE, GOAL_NEAR = 0x10, 0x11c, 0x20, 1.0      # (ctf_search_team_goals: nearer than that to a goal)
REACH = 0xd8                                             # in the rules' constants (NEAR_RULES): from how far off a thing is taken
# a type's setting for a touch of a flag's own side, or a bomb's other one, for the seconds one that lies about has, and for extra time
TOUCHES, LIES_FOR, EXTRA = {1: 0x34, 9: 0x5c}, {1: 0x36, 9: 0x3d}, {1: 0x33, 9: 0x3c}
# the setting that says where a type's things are marked, how high over the thing the marker stands (ctf_build_objective_marker,
# marker_list_build_for_item)
MARKS, MARK_HEIGHT = {1: 0x3a, 9: 0x43, 3: 0x2f}, {1: 0.8, 9: 0.1, 3: 0.1}
STACK_READ, RECORDS_MOST = 0x8000, 0x200000               # how much of a stack's end is read; how large a piece of memory with threads' records may be
EXTRA_SECONDS = 5                                        # c_game_engine_markers::get_round_ticks_remaining: what is left, for as long as somebody has a thing
# what who stands in the hill has (c_hill_game_engine::player_has_bonus): camouflage, more harm done and less taken
HILL_HIDES, HILL_HARMS, HILL_RESISTS = 0x65, 0x29, 0x2a
JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS = 0x45, 0x6c         # and a juggernaut (c_juggernaut_engine::player_has_bonus)
SHIELDS = {0: 1.0, 1: 0.0, 2: 3.0}                       # game_engine_get_maximum_shield, by setting 0x13
HANDICAPS = {0: 1.0, 1: 0.75, 2: 0.5, 3: 0.25}           # the same, by the player's handicap
WEAPONS_LISTED, WEAPON_PLACE, POWER_PLACE, GRENADE_PLACE = 0x68, 0, 8, 9     # the rules' list; the kinds of place
NOTHING = 0xffff                                         # a tag's number that is none
EXTRAS = 0x7c, 0x84                                      # the rules' grenades, and their camouflage and overshield
# the results screen (c_postgame_statistics_screen): the page that has the focus, and where each of the six is in it
PAGE_AT, PAGES = 0x680, (0x684, 0x1540, 0x23fc, 0x32b8, 0x4178, 0x5034)
RESULTS = (0x10, 0xb9)
# the results' own list: how many players, and for each a record with its place (0 the first; players who tie share one)
ROWS, ROW_COUNT, ROW_SIZE, ROW_STANDING = "g_postgame_players", "g_postgame_player_count", 0x114, 0x70
# a player's count of points, wins and lives (s_score_table): fourteen words, two of them before the points of the round
SCORE_TABLE, SCORE_WORDS = 0x304, 14
# the campaign's kept state (s_game_state_globals, include/game_state_memory.h) and the difficulty in the game options
STORE, STORE_SAVED, STORE_TIME, DIFFICULTY, MAP_NAME = "g_allocator_storage", 0x2, 0x2518, 0x132, 0x24
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HUDS, HUD_SIZE, HUD_SENSOR = "g_new_hud_drawn_statuses", 0x270, 0x3f      # what each gamepad's player is shown; whether the motion sensor is
# the campaign's subtitles: the line that is on (cutscene_draw_subtitle draws it), and how the last text on the screen was drawn
LINE, SCENE_AT, LINE_AT, TEXT, TEXT_SIZE = "g_cutscene_globals", 0x5, 0x18, "g_text_draw_state", 0x20      # (SCENE_AT: a scene runs)
# (text_set_color darkens a colour that is brighter than 0.68 in all three parts)
LINE_COLOUR = tuple(x * 0.68 / 0.76078433 for x in (0.76078433, 0.92941177, 1.0))
# the menus' own time, the time of the last press, the music that was asked for (all in the window manager), the time the
# last film was over, and how long the title and the main menu wait for a film (attract_movie_due)
MENUS, MENU_TIME, LAST_PRESS, MUSIC, LAST_FILM, IDLE_WAIT = measuring.MANAGER, 0x20, 0x24, 0x1248, "g_attract_mode_idle_start_time", "g_attract_mode_delay"
FILM_SLACK, FILM_LONGEST = 500, 900.0                    # milliseconds, and seconds
NAMES = (OPTIONS, ENGINE, PLAYERS, STORE, HUDS, LINE, TEXT, ROWS, ROW_COUNT, LAST_FILM, IDLE_WAIT)
WAYS_BACK = {0: "with the first of its side", 1: "in waves", 2: "each for itself"}        # setting 0x19
WAIT_SLACK, BACK_SLACK, CLOCK_SLACK = 3, 40, 1.5         # ticks, ticks (a slow frame is many of them) and seconds


def read(mem, address):
    """One look at a lobby's game, or None: its variant, clock, scores and players."""
    options = word(mem, address(OPTIONS))
    if not options or word(mem, options + STATE_AT) != SHARED:
        return None
    engine, pool = word(mem, address(ENGINE)), word(mem, address(PLAYERS))
    raw, data = block(mem, engine, GLOBALS_SIZE), word(mem, pool and pool + POOL_DATA)
    players = block(mem, data, PLAYERS_MOST * PLAYER_SIZE)
    variant = block(mem, options + measuring.VARIANT_AT, measuring.VARIANT_SIZE)
    if raw is None or players is None or variant is None:
        return None
    # (only the host keeps GOING and the tick of a death: a guest goes by the round's state, game_engine_update_round_clock)
    guest, state = (block(mem, options + MODE_AT, 1) or b"\0")[0] == GUEST, struct.unpack_from("<h", raw, ROUND_STATE)[0]
    out = {"variant": variant, "state": state, "guest": guest,
           "round": struct.unpack_from("<H", raw, ROUND_NUMBER)[0], "began": struct.unpack_from("<i", raw, ROUND_BEGAN)[0],
           "clock": struct.unpack_from("<h", raw, CLOCK)[0], "going": state if guest else struct.unpack_from("<i", raw, GOING)[0],
           "finish": bool((block(mem, options + FINISH_FLAG, 1) or b"\0")[0]), "players": {}, "teams": {}}
    for i in range(PLAYERS_MOST):
        at = i * PLAYER_SIZE
        salt, flags = struct.unpack_from("<hH", players, at)
        if not salt or flags & LEFT_FLAG:
            continue
        out["players"][i] = {
            "local": struct.unpack_from("<h", players, at + PLAYER_LOCAL)[0],
            "unit": struct.unpack_from("<i", players, at + PLAYER_UNIT)[0],
            "team": struct.unpack_from("<b", players, at + PLAYER_TEAM)[0], "handicap": players[at + PLAYER_HANDICAP],
            "wait": struct.unpack_from("<i", players, at + PLAYER_WAIT)[0],
            "owes": struct.unpack_from("<i", players, at + PLAYER_OWES)[0],
            "lives": struct.unpack_from("<h", players, at + PLAYER_LIVES)[0],
            "died": struct.unpack_from("<i", players, at + PLAYER_DIED)[0],
            "inside": struct.unpack_from("<h", players, at + PLAYER_INSIDE)[0],
            "score": struct.unpack_from("<h", raw, SCORES + i * SCORE_SIZE)[0],
            "wins": struct.unpack_from("<h", raw, SCORES + i * SCORE_SIZE + WINS)[0],
            "table": struct.unpack_from("<%dh" % SCORE_WORDS, raw, SCORE_TABLE + i * SCORE_SIZE)}
    out["hill"] = struct.unpack_from("<2i", raw, OWN_AT + HILL_AT)
    out["middle"] = struct.unpack_from("<4f", raw, OWN_AT + HILL_MIDDLE)
    out["flags"] = [(bool(raw[OWN_AT + FLAG_STATE + t] & FLAG_AWAY), struct.unpack_from("<h", raw, OWN_AT + FLAG_SECONDS + 2 * t)[0])
                    for t in range(TEAMS_MOST)]
    out["juggernauts"] = struct.unpack_from("<H", raw, OWN_AT)[0]
    out["territories"] = struct.unpack_from("<3H", raw, OWN_AT + TERRITORIES_AT)
    count = min(struct.unpack_from("<I", raw, THINGS)[0], THINGS_MOST)
    things = [struct.unpack_from("<ih2xii", raw, THINGS + 4 + i * THING_SIZE) for i in range(count)]
    out["things"] = [side for thing, side, _, _ in things if thing != -1]
    out["loose"] = [(thing, side, -1 if who == -1 else who & 0xffff) for thing, side, _, who in things if thing != -1]
    out["stands"] = [struct.unpack_from("<i", raw, measuring.STATES_AT + i * measuring.STATE_SIZE)[0] for i in range(measuring.PLACES_MOST)]
    for t in range(TEAMS_MOST):
        out["teams"][t] = [struct.unpack_from("<h", raw, TEAM_SCORES + t * TEAM_SCORE_SIZE + at)[0] for at in (0, WINS)]
    return out


def has_teams(variant, engine):
    """Whether a game of ENGINE with these settings (settings.variant_values) has teams."""
    return engine in TEAM_ENGINES or engine not in LONE_ENGINES and bool(variant.get(0x5b))


def limit_of(values):
    """The variant's score to win (0: none): each type has a setting of its own for it, 0x1 to 0x9."""
    return next((values[i] for i in range(1, 10) if i in values), 0)


class Rules:
    """The games of one run, as look() found them."""

    def __init__(self, address):
        self.address, self.games, self.now, self.last, self.tick, self.own = address, [], None, None, None, []

    def at(self, name):
        return self.address(name)

    def look(self, mem, tick):
        """One look, at the level's TICK (None while no level runs)."""
        got = read(mem, self.at) if tick is not None else None
        if got is None or got["state"] < 1:
            self.close()
            return
        if self.now is not None and tick < self.tick:
            self.close()
        if self.now is None:
            if got["finish"]:
                return              # (the game that is over, seen once more on the way out)
            raw = got["variant"]
            self.now = {"bytes": raw[measuring.ENGINE_AT:].hex(), "began": tick, "players": len(got["players"]),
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
            if tick - got["began"] >= TICKS:            # what stands at the map's places as the round begins, and as it ends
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
        entry.update(ended=tick, clock=got["clock"], guest=got["guest"], left=len(playing), teams=sorted(set(p["team"] for p in playing if p["team"] >= 0)),
                     **self.scores(got))

    def lives(self, got, tick):
        """Each death and each next life since the last look."""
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
                    "player": i, "team": p["team"], "tick": died, "round": got["round"], "lives": p["lives"], "back": None,
                    "asked": p["wait"] + tick - died if p["wait"] > 0 else None, "owes": before["owes"],
                    "own": any(o[0] == i and abs(o[1] - died) < 90 for o in self.own)})
            elif i in waiting:
                waiting[i]["lives"] = p["lives"]

    def suicide(self, player, tick):
        """The runner had PLAYER end its own life at about TICK."""
        self.own.append((player, tick))
        for d in self.games[-1]["deaths"] if self.games else []:
            if d["player"] == player and abs(d["tick"] - tick) < 90:
                d["own"] = True


def values_of(game):
    """A finished game's settings and engine, from the variant's bytes kept in hexadecimal digits."""
    raw = bytes(measuring.ENGINE_AT) + bytes.fromhex(game["bytes"])
    return measuring.variant_values(raw), struct.unpack_from("<i", raw, measuring.ENGINE_AT)[0]


def why_ended(entry, values, teams, players):
    """Why a round ended, from what stood there as it did: the time (game_engine_update_round_clock), a side's score
    (game_engine_add_player_score, game_engine_add_team_score), or fewer than two sides where there were more (game_engine_find_last_side_in_play)."""
    limit, best = limit_of(values), max([s[2] for s in entry["scores"]] or [0])
    if teams:
        best = max([s[1] for s in entry["team_scores"]] or [0])
    if limit and best >= limit:
        return "score"
    if values[0xa] and entry["clock"] <= 0:
        return "time"
    if players > 1 and (not teams or entry.get("sides", 2) > 1) and (len(entry["teams"]) if teams else entry["left"]) < 2:
        return "left"
    return "menu"


def judge_end(game, asked):
    """The verdicts of {game ends ASKED} for one of Rules' games."""
    if not game or not game["rounds"]:
        return [("the end", asked, "no game was seen", False)]
    values, engine = values_of(game)
    teams, rounds, out = has_teams(values, engine), game["rounds"], []
    whole = [r for r in rounds if r["ended"] is not None]
    whys = [why_ended(r, values, teams, game["players"]) for r in whole]
    seen = whys[-1] if whys and rounds[-1]["ended"] is not None else "menu"
    words = {"score": "the score, %s to win" % (limit_of(values) or "none"), "time": "the time, %d s a round" % values[0xa],
             "left": "too few left", "menu": "the pause screen"}
    out.append(("the end", words.get(asked, asked), "%s, at tick %s of the game, %d player%s, engine %d" % (
        words[seen], game["finish"] if game["finish"] is not None else game["over"], game["players"],
        "" if game["players"] == 1 else "s", engine), seen == asked))
    kind, wins = values[0x0], max([w[3] for w in rounds[-1].get("scores") or []] or [0])
    if teams and rounds[-1].get("team_scores"):
        wins = max(w[2] for w in rounds[-1]["team_scores"])
    asks = "%d" % ROUNDS[kind] if kind in ROUNDS else "until one has won %d" % WINS_NEEDED.get(kind, 0)
    right = len(rounds) == ROUNDS[kind] if kind in ROUNDS else wins == WINS_NEEDED.get(kind)
    if asked in ("time", "score"):
        out.append(("rounds", "setting 0x0 at %d: %s" % (kind, asks), "%d, the most won %d" % (len(rounds), wins), right))
    tied = [(a, b) for a, b in zip([None] + rounds, rounds) if b in whole and whys[whole.index(b)] == "time" and tie(b, teams)]
    if tied and kind in WINS_NEEDED:
        # (game_engine_get_sole_leader names no winner when the first place is shared, and game_engine_win_round then counts no win)
        got = [wins_of(b, teams) - (wins_of(a, teams) if a else 0) for a, b in tied]
        out.append(("a tie", "nobody wins the round, and another follows", "%d of %d tied rounds won; %d rounds in all" % (
            sum(n > 0 for n in got), len(got), len(rounds)), not any(got) and rounds[-1] is not tied[-1][1]))
    # (the clock is the host's. A guest counts ticks of its own from the moment it came in, more of them than the host's clock
    # where the host is slow and fewer where it is slow itself, so there only the clock can be held: it ran down to 0)
    timed = [r for r, why in zip(whole, whys) if why == "time"]
    if timed:
        lasted = [(r["ended"] - (r["found"][0] if r.get("guest") and r.get("found") else r["began"])) / TICKS for r in timed]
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
        out.append(("team scoring", "setting 0x17 at %d: %s" % (values[0x17], {0: "the sum", 1: "the least", 2: "the most"}.get(
            values[0x17], "?")), "; ".join("team %d has %d of %d" % row for row in said), all(shows == asks for _, shows, asks in said)))
    again = [(a["went"], b["came"]) for a, b in zip(rounds, rounds[1:]) if "went" in a and "came" in b]
    nothing = (0, -1)       # (past the map's places the table is zeros)
    stood = sum(thing not in nothing for went, _ in again for thing in went)
    if stood:
        # (game_engine_clear_map_for_round: with the setting on every thing at the map's places goes and is made anew, else they all stay)
        stayed = sum(thing not in nothing and thing == now for went, came in again for thing, now in zip(went, came))
        out.append(("the map between rounds", "setting 0xb at %d: %s" % (values[0xb], "all made anew" if values[0xb] else "all stays"),
                    "%d of %d things stayed" % (stayed, stood), stayed == (0 if values[0xb] else stood)))
    if engine == KING:
        out.append(judge_hills(game, values[0x28]))
    return out + judge_deaths(game, values, teams)


def tie(entry, teams):
    """Whether two sides or more share the first place of a round."""
    points = [row[1] for row in entry["team_scores"]] if teams else [row[2] for row in entry["scores"]]
    return len(points) > 1 and points.count(max(points)) > 1


def wins_of(entry, teams):
    return sum(row[2] for row in entry["team_scores"]) if teams else sum(row[3] for row in entry["scores"])


def standings(table, settled):
    """The places scoreboard_get_player_rank gives the players of a game without teams that nobody left, from their score TABLE: the
    rounds' points, the points in all, and with setting 0xc (SETTLED) the lives taken, the fewer lives lost and the last
    count (game_engine_compare_player_criterion's criteria 4, 6, 7, 8 and 9). Players who are equal in all of them share a place."""
    keys = [(-v[9], -(v[3] + v[2])) + ((-v[4], v[5], -v[8]) if settled else ()) for v in table]
    return [sum(other < key for other in keys) for key in keys]


def judge_places(game, shown):
    """{game places NAME}: the verdict on the results' places SHOWN."""
    values, _ = values_of(game)
    want = sorted(standings(game["table"], values[0xc]))
    deaths = ", ".join("%d taken and %d lost" % (v[4], v[5]) for v in game["table"])
    return ("the places", "setting 0xc at %d, %s: %s" % (values[0xc], "ties are settled" if values[0xc] else "ties stay", " ".join(
        str(n + 1) for n in want)), "%s, with lives %s" % (" ".join(str(n + 1) for n in sorted(shown)), deaths), sorted(shown) == want)


def team_score(way, scores):
    """What game_engine_add_team_score makes of a team's players' SCORES by setting 0x17: their sum, or the least or the most of them,
    which only rises."""
    return sum(scores) if way == 0 else max(0, min(scores) if way == 1 else max(scores))


def judge_hills(game, seconds):
    """Setting 0x28 (c_hill_game_engine::prepare_round and update): a new hill each so many seconds, 0 for never."""
    came = {}
    for number, _, tick, left in game["hills"]:
        came.setdefault(number, []).append(tick - (seconds * TICKS - left if seconds else 0))
    stood = [b - a for ticks in came.values() for a, b in zip(ticks, ticks[1:])]
    return ("the hill", "setting 0x28 at %d: %s" % (seconds, "a new one each %d s" % seconds if seconds else "one for the round"),
            "%d hills in %d rounds%s" % (len(game["hills"]), len(came), ", each for %s s" % " ".join(
                "%.1f" % (n / TICKS) for n in stood) if stood else ""),
            bool(stood) and all(abs(n - seconds * TICKS) <= WAIT_SLACK for n in stood) if seconds else not stood)


def wait_of(d, game, values, teams):
    """The wait game_engine_player_death gives death D of GAME, in ticks. With teams setting 0x19 says how: 0 with the first of its
    own side that is to come back (player_join_team_respawn), 1 at the round's next whole number of waits, 2 each for itself."""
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
    """The waits for the next life and the lives of a game's deaths (game_engine_player_death, player_is_out_of_lives)."""
    out, deaths = [], [d for d in game["deaths"] if d["asked"] is not None]
    if deaths:
        wrong = [d for d in deaths if abs(d["asked"] - wait_of(d, game, values, teams)) > WAIT_SLACK]
        out.append(("respawn time", "setting 0x11 at %d s, 0x12 at %d s more for the player's own doing%s" % (
            values[0x11], values[0x12], ", 0x19 at %d: %s" % (values[0x19], WAYS_BACK[values[0x19]]) if teams else ""),
            "%d deaths, waits of %s s" % (len(deaths), ", ".join(sorted(set(
                "%.1f%s" % (d["asked"] / TICKS, " (own)" if d["own"] else "") for d in deaths)))), not wrong))
        owed = [d["owes"] for d in deaths if d["owes"]]
        if owed:
            out.append(("betrayal", "setting 0x1a: %d s more for each" % values[0x1a], "%s s owed" % ", ".join(
                "%.1f" % (n / TICKS) for n in owed), values[0x1a] and all(n % (values[0x1a] * TICKS) == 0 for n in owed)))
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
        out.append(("points for one's own death", "settings 0x1d at %d, 0x1e at %d: %d each" % (values[0x1d], values[0x1e], each),
                    "; ".join("player %d has %d of %d" % row for row in rows), all(shows == asks for _, shows, asks in rows)))
    if values[0x10] and game["deaths"]:
        out.append(judge_lives(game, values[0x10]))
    return out


def places_of(players, values, teams):
    """How many players of each side may play at once, {side: number}, where fewer than it has: by setting 0x5a
    (player_respawn_is_queued: so many, of each side with teams) and 0x6f (player_respawn_is_balance_limited: with teams no side more than the smallest
    has, and never fewer than two). PLAYERS: [side, player, whether it plays] of each. The side is None without teams."""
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
    """A side with more players than may play at once (places_of): nobody comes in while so many of it play, and the wait
    for the next life runs only while a place is free for the player (game_engine_update_player_respawn): whoever died before it goes first."""
    out, looks = [], [(tick, players, places_of(players, values, teams)) for tick, _, players in game["alive"]]

    def play(players, side):
        return sum(on for of, _, on in players if side in (None, of))
    for side, most in sorted(looks[-1][2].items(), key=str):
        grew = [play(b, side) for (_, a, _), (_, b, caps) in zip(looks, looks[1:]) if side in caps and play(b, side) > play(a, side)]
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
            if left != [max(lives - 1 - n, 0) for n in range(len(left))] or len(left) > lives or \
                    left[-1] == 0 and those[-1]["back"] is not None and not game_round_after(game, number, those[-1]["back"]):
                wrong.append(i)
    return ("lives", "setting 0x10 at %d a round" % lives, "left after each death: " + "; ".join(seen), not wrong)


def game_round_after(game, number, tick):
    """Whether a round after NUMBER had begun by TICK."""
    return any(r["number"] > number and r["began"] <= tick + WAIT_SLACK for r in game["rounds"])


# the running game against its variant


def weapon_choices(root):
    """game_engine_apply_weapon_set's switch, from the source: {value of setting 0x53: {the listed weapon a map names: the one that is
    placed} or one number for all of them}; -1 is nothing. (Value 19 draws one of 2 to 18 by lot.)"""
    with open(os.path.join(root, "src", "game_engine_shared_rules.cpp")) as f:
        text = f.read()
    text = text[text.index("\nlong game_engine_apply_weapon_set("):]
    text = text[:text.index("\n}")]
    out = {}
    for value, body in re.findall(r"\n    case (\d+):\n(.*?)\n        break;", text, re.S):
        if "switch" not in body:
            out[int(value)] = int(re.search(r"index = (-?\d+);", body).group(1))
            continue
        out[int(value)] = {}
        for names, to in re.findall(r"((?:case \d+:\s*)+)index = (-?\d+);", body):
            out[int(value)].update((int(n), int(to)) for n in re.findall(r"\d+", names))
    return out


def start_choices(root):
    """multiplayer_weapon_from_setting's switch, from the source: {value of settings 0x59 and 0x5e: the listed weapon a life begins with}.
    (0 is the type's own, 1 none, 2 one drawn by lot.)"""
    with open(os.path.join(root, "src", "multiplayer_starting_weapons.cpp")) as f:
        text = f.read()
    return dict((int(a), int(b)) for a, b in re.findall(r"case (\d+):\n\t\tresult = runtime->weapons->references\[(\d+)\]", text))


def placed(choices, value, named):
    """The listed weapon that stands where the map names NAMED, with setting 0x53 at VALUE."""
    way = choices.get(value)
    return named if way is None else way if isinstance(way, int) else way.get(named, named)


class Level:
    """What stands in the level, through a settings.Probe's memory."""

    def __init__(self, probe):
        self.probe, self.mem, self.at = probe, probe.mem, probe.at
        world = word(self.mem, self.at(measuring.MAP_GLOBALS))
        rules = probe.tag(word(self.mem, world + measuring.RULES_TAG)) if world else None
        self.rules = word(self.mem, rules and rules + measuring.RULES_DATA)
        pool = word(self.mem, self.at(measuring.OBJECTS))
        self.objects = word(self.mem, pool and pool + POOL_DATA)

    def listed(self):
        """The rules' list of weapons, a tag's number each."""
        count, at = (word(self.mem, self.rules + WEAPONS_LISTED + n) for n in (0, 4)) if self.rules else (0, 0)
        raw = block(self.mem, at, count * 8) if count and count < 64 else b""
        return [struct.unpack_from("<i", raw or b"", i * 8 + 4)[0] & 0xffff for i in range(len(raw or b"") // 8)]

    def extras(self):
        """The rules' two grenades, and their camouflage and overshield, a tag's number each."""
        return [[struct.unpack_from("<i", raw, i * 8 + 4)[0] & 0xffff for i in (0, 1)] if raw else [] for raw in (
            block(self.mem, word(self.mem, self.rules + at) if self.rules else 0, 16) for at in EXTRAS)]

    def named(self, group, tag):
        """What a place's own tag names: the thing itself, or a collection's things."""
        if tag == -1:
            return []
        if group not in (b"cmti", b"chev"):
            return [tag & 0xffff]
        at = self.probe.tag(tag)
        count, data = word(self.mem, at), word(self.mem, at and at + 4)
        raw = block(self.mem, data, count * 0x10) if count and count < 64 else None
        return [struct.unpack_from("<i", raw, i * 0x10 + 8)[0] & 0xffff for i in range(count)] if raw else []

    def object(self, index):
        return word(self.mem, self.objects + (index & 0xffff) * measuring.HEADER_SIZE + 8) if index != -1 else None

    def places(self, kinds):
        """[kind, the seconds the map gives, the tags it names, the tag that stands there or None, the wait, the place]."""
        m, engine = measuring, word(self.mem, self.at(ENGINE))
        scenario = word(self.mem, self.at(m.SCENARIO))
        count = min(word(self.mem, scenario and scenario + m.PLACES) or 0, m.PLACES_MOST)
        raw = block(self.mem, word(self.mem, scenario and scenario + m.PLACES + 4), count * m.PLACE_SIZE) if count else None
        states = block(self.mem, engine and engine + m.STATES_AT, count * m.STATE_SIZE) if count else None
        out = []
        for i in range(count if raw and states else 0):
            at = i * m.PLACE_SIZE
            kind, = struct.unpack_from("<b", raw, at + m.PLACE_KIND)
            if kind not in kinds:
                continue
            seconds, = struct.unpack_from("<h", raw, at + m.PLACE_SECONDS)
            group, tag = struct.unpack_from("<4si", raw, at + m.PLACE_GROUP)
            there, wait = struct.unpack_from("<ih", states, i * m.STATE_SIZE)
            if not seconds and tag != -1 and group in (b"cmti", b"chev"):
                seconds, = struct.unpack("<h", block(self.mem, (self.probe.tag(tag) or 0) + 8, 2) or bytes(2))
            unit = self.object(there)
            stands = word(self.mem, unit) if unit else None
            out.append([kind, seconds or 30, self.named(group, tag), None if stands is None else stands & 0xffff, wait, i])
        return out

    def harmed(self, unit):
        """Whether a unit's life or shield (each 1 when whole, and more with overshields) is below what it was."""
        raw = block(self.mem, self.object(unit), measuring.UNIT_LIFE + 8)
        return raw is not None and struct.unpack_from("<f", raw, measuring.UNIT_LIFE)[0] < 0.99

    def place(self, index):
        """Where an object that nothing carries is, or None."""
        raw = block(self.mem, self.object(index), UNIT_PLACE + 12)
        return struct.unpack_from("<3f", raw, UNIT_PLACE) if raw else None

    def rounds(self, unit):
        """The rounds of the weapons a unit carries: [those left over, those loaded]."""
        raw = block(self.mem, self.object(unit), measuring.UNIT_WEAPONS + 16) or bytes(measuring.UNIT_WEAPONS) + b"\xff" * 16
        weapons = [self.object(w) for w in struct.unpack_from("<4i", raw, measuring.UNIT_WEAPONS) if w != -1]
        each = [struct.unpack("<2h", block(self.mem, w and w + ROUNDS_AT, 4) or bytes(4)) for w in weapons]
        return tuple(sum(e[i] for e in each) for i in (0, 1))

    def carried(self, unit):
        """(shield, camouflage, grenades, the weapons' tags, the place) of a player's unit, or None."""
        at = self.object(unit)
        raw = block(self.mem, at, UNIT_CAMOUFLAGE + 4)
        if raw is None:
            return None
        weapons = [self.object(w) for w in struct.unpack_from("<4i", raw, measuring.UNIT_WEAPONS) if w != -1]
        return (struct.unpack_from("<f", raw, measuring.UNIT_LIFE + 4)[0], struct.unpack_from("<f", raw, UNIT_CAMOUFLAGE)[0],
                list(raw[measuring.UNIT_GRENADES:measuring.UNIT_GRENADES + 2]),
                [(word(self.mem, w) or 0) & 0xffff for w in weapons if w], struct.unpack_from("<3f", raw, UNIT_PLACE))


def judge_level(probe, got, choices):
    """{game holds NAME}: the verdicts of one look GOT at the running game."""
    raw, level, out = got["variant"], Level(probe), []
    values, engine = measuring.variant_values(raw), struct.unpack_from("<i", raw, measuring.ENGINE_AT)[0]
    players, teams = got["players"], has_teams(values, engine)
    alive = dict((i, level.carried(p["unit"])) for i, p in players.items() if p["unit"] != -1)
    alive = dict((i, a) for i, a in alive.items() if a)

    def say(what, asks, shows, right):
        out.append((what, asks, shows, bool(right)))
    shown = [p["team"] for _, p in sorted(players.items())]
    say("teams", "on" if teams else "off", "players on teams %s" % " ".join(map(str, shown)),
        all(0 <= t < TEAMS_MOST for t in shown) if teams else len(set(shown)) == len(shown) or set(shown) == {-1})
    lives = [p["lives"] for p in players.values()]
    say("lives", "setting 0x10 at %d" % values[0x10], " ".join(map(str, lives)),
        all(0 <= n <= values[0x10] for n in lives) if values[0x10] else set(lives) <= {-1})
    gone = (probe.tick - got["began"]) / TICKS
    wants = values[0xa] - gone if values[0xa] else gone
    say("the clock", "setting 0xa at %d s: %s" % (values[0xa], "counts down" if values[0xa] else "counts up"),
        "%d s after %.1f s" % (got["clock"], gone), abs(got["clock"] - wants) <= CLOCK_SLACK)
    ones = [i for i in alive if engine == JUGGERNAUT and got["juggernauts"] >> i & 1]
    if engine == JUGGERNAUT:
        say("juggernaut", "one of the players", "player%s %s" % ("" if len(ones) == 1 else "s", " ".join(str(i + 1) for i in ones)), ones)
    if engine == TERRITORIES:
        want = tuple(max(values[n], 1) * TICKS for n in (0x62, 0x63)) + (values[0x4a],)
        say("territories", "settings 0x62 at %d s, 0x63 at %d s, 0x4a at %d" % (values[0x62], values[0x63], values[0x4a]),
            "%d and %d ticks, %d" % got["territories"], got["territories"] == want)
    if engine == KING:
        say("the hill", "setting 0x28 at %d s" % values[0x28], "%d ticks left of it" % got["hill"][1],
            0 < got["hill"][1] <= values[0x28] * TICKS if values[0x28] else True)
    if engine == ODDBALL:
        say("balls", "setting 0x2b at %d" % values[0x2b], "%d in the level" % len(got["things"]), len(got["things"]) == values[0x2b])
    if engine in (CTF, ASSAULT):
        number = 0x32 if engine == CTF else 0x3b
        sides, there = set(shown), sorted(got["things"])
        # (ctf_slot_is_active: with 1 the flag is that of one side that plays, and the bombs those of all the others that do)
        some = 1 if engine == CTF else len(sides) - 1
        say("flags" if engine == CTF else "bombs", "setting 0x%x at %d: %s" % (number, values[number], (
            "one for each side", "one side's" if engine == CTF else "one for each side but the first",
            "one that is nobody's")[values[number]]),
            "%d in the level, of side%s %s, with %d side%s playing" % (
                len(there), "" if len(there) == 1 else "s", " ".join(map(str, there)) or "none", len(sides), "" if len(sides) == 1 else "s"),
            there == [NEUTRAL] if values[number] == 2 else len(there) == some and set(there) <= sides if values[number] == 1 else
            sides <= set(there) and NEUTRAL not in there)
    if values[0x13] in SHIELDS:
        shield = SHIELDS[values[0x13]]
        # (game_engine_get_maximum_shield: a juggernaut's own are 3 with setting 0x47, else no more than 1)
        want = dict((i, (3.0 if values[0x47] else min(shield, 1.0)) if i in ones else shield) for i in alive)
        want = dict((i, want[i] * HANDICAPS.get(players[i]["handicap"], 1.0)) for i in alive)
        say("shields", "setting 0x13 at %d, handicaps %s: %s" % (values[0x13], " ".join(
            str(players[i]["handicap"]) for i in sorted(alive)), " ".join("%g" % want[i] for i in sorted(alive))),
            " ".join("%.2f" % alive[i][0] for i in sorted(alive)),
            alive and all(abs(alive[i][0] - want[i]) < 0.02 or values[0x13] == 2 and alive[i][0] > 0.9 for i in alive))
    huds = [block(probe.mem, probe.at(HUDS) + p["local"] * HUD_SIZE + HUD_SENSOR, 1) for i, p in sorted(players.items()) if i in alive]
    # (a juggernaut has settings of its own for both: 0x49 and 0x48)
    want = [bool(values[0x49] if i in ones else values[0x14]) for i in sorted(alive)]
    say("motion sensor", " ".join("on" if w else "off" for w in want), " ".join("shown" if h and h[0] else "none" for h in huds),
        huds and [bool(h and h[0]) for h in huds] == want)
    want = [bool(values[0x48] if i in ones else values[0x15]) for i in sorted(alive)]
    say("camouflage", " ".join("on" if w else "off" for w in want), " ".join("%.2f" % alive[i][1] for i in sorted(alive)),
        alive and [alive[i][1] > 0.5 for i in sorted(alive)] == want)
    say("grenades", "on" if values[0x58] else "off", " ".join("%d+%d" % tuple(a[2]) for a in alive.values()),
        alive and all((sum(a[2]) > 0) == bool(values[0x58]) for a in alive.values()))
    listed, places = level.listed(), level.places((WEAPON_PLACE, POWER_PLACE, GRENADE_PLACE))
    hands, starts = [values[0x59], values[0x5e]], start_choices(ROOT)
    if alive and listed and any(hands):
        want = [listed[starts[v]] for v in hands if v in starts and starts[v] < len(listed)]
        lacks, want = [v for v in hands if v in starts and starts[v] < len(listed) and listed[starts[v]] == NOTHING], [
            t for t in want if t != NOTHING]        # (the rules' list has numbers without a weapon: such a hand stays empty)
        shown = [a[3] for a in alive.values()]
        most = 2 - hands.count(1)
        say("starting weapons", "settings 0x59 at %d, 0x5e at %d%s" % (hands[0], hands[1], "".join(
            " (the map's rules have no weapon %d)" % v for v in lacks)), "; ".join(
            " ".join("number %d" % listed.index(t) if t in listed else "another" for t in a) or "none" for a in shown),
            all(set(want) <= set(a) and len(a) <= most and all(t in listed for t in a) for a in shown))
    guns = [p for p in places if p[0] == WEAPON_PLACE and p[2] and any(t in listed for t in p[2])]
    if guns and listed:
        value = values[0x53]
        ways = range(2, 19) if value == 19 else [value]

        def fits(way):
            return [p for p in guns if p[3] is not None and p[3] not in [
                listed[n] for n in (placed(choices, way, listed.index(t)) for t in p[2] if t in listed) if 0 <= n < len(listed)]]
        wrong = min((fits(w) for w in ways), key=len)
        empty = sum(p[3] is None for p in guns)
        say("weapons on the map", "setting 0x53 at %d" % value, "%d places, %d kinds, %d empty%s" % (
            len(guns), len(set(p[3] for p in guns) - {None}), empty, ", %d not as asked" % len(wrong) if wrong else ""),
            not wrong and (empty == len(guns) if value == 1 else empty <= len(guns) // 3))
        waits = [(measuring.waited(p[1], values[0x57]), p[4]) for p in guns if p[3] is None and p[4] != 1]
        if waits:
            tick = probe.tick - got["began"]
            say("weapon respawn", "setting 0x57 at %d: %s" % (values[0x57], ", ".join(sorted(set(
                "never" if s < 0 else "%d s" % s for s, _ in waits)))), "the waits now: %s" % " ".join(map(str, sorted(
                    set(w for _, w in waits)))), all(w < 0 if s < 0 else min((w + tick / TICKS) % s, -(w + tick / TICKS) % s) <= 2
                                                     for s, w in waits))
    # (game_engine_filter_item_by_options: such a place goes by what it names, not by its kind, and other things than these always stand)
    grenades, powers = level.extras()
    lets = dict([(t, values[0x56]) for t in grenades] + [(t, on) for t, on in zip(powers, (
        values[0x55], values[0x54] and values[0x13] != 1))])
    for those, what in ((grenades, "grenades on the map"), (powers[1:], "overshields on the map"),
                        (powers[:1], "camouflage on the map")):
        named = [p for p in places if p[0] != WEAPON_PLACE and set(p[2]) & set(those)]
        sure = [p for p in named if len(set(bool(lets.get(t, True)) for t in p[2])) == 1]
        if named:
            on, there = bool(lets[those[0]]), sum(p[3] is not None for p in sure)
            say(what, "on" if on else "off", "%d of %d places full%s" % (
                there, len(sure), ", %d more with other things in turn" % (len(named) - len(sure)) if len(named) > len(sure) else ""),
                not sure or (there > len(sure) // 2 if on else there == 0))
    return out


# what the runner plays


def feet(probe, pad=None):
    """What each stick of a player's gamepad does (the probe's, or PAD), and what its profile asks for."""
    m = measuring
    slot = probe.at(m.SLOTS) + (probe.pad if pad is None else pad) * m.SLOT_SIZE
    profile = m.read_profile(block(probe.mem, slot + m.PROFILE, m.PROFILE_SIZE))
    wanted = m.wanted_preferences(profile)
    names = m.AXES[wanted["sticks"]]
    return dict((what, m.AXIS_STEPS[names.index(what)]) for what in names), wanted


def dies(probe, times):
    """The player at the step's gamepad throws grenades at its own feet until TIMES lives are gone, or its grenades are."""
    rules, done, most = probe.rules, 0, probe.now + measuring.PROBE_MOST - 20

    def dead():
        return (probe.control() or (-1,))[0] == -1

    def left():
        got = read(probe.mem, probe.at)
        units = [p["unit"] for i, p in (got or {"players": {}})["players"].items() if i == player_at(probe)]
        carried = Level(probe).carried(units[0]) if units and units[0] != -1 else None
        return sum(carried[2]) if carried else 0
    while done < times and probe.now < most:
        yield probe.until(lambda: not dead(), 1500)
        yield probe.ticks(20)
        axes, wanted = feet(probe)
        throw = measuring.BUTTONS[wanted["actions"][6]]
        me = player_at(probe)
        if me is None:
            yield probe.ticks(15)
            continue
        stick, down, lowest = axes["look"][0], 1 if wanted["inverted"] else -1, [0.0, probe.tick]

        def settled():
            if abs(probe.pitch() - lowest[0]) > 0.5:
                lowest[:] = probe.pitch(), probe.tick
            return dead() or lowest[0] < -60 and probe.tick - lowest[1] >= 15
        # (straight down, as far as the view goes, and held there: one that is thrown ahead rolls away)
        probe.pad_line("stick %s 0 %d" % (stick, down))
        yield probe.until(settled, 400)
        has = [0]
        while not dead() and probe.now < most:
            # (a single look that finds none proves nothing)
            yield probe.until(lambda: dead() or has.append(left()) or has[-1], 30)
            if dead() or not has[-1]:
                break
            probe.pad_line("down %s" % throw)
            yield probe.ticks(3)
            probe.pad_line("up %s" % throw)
            yield probe.until(dead, 40)
        probe.pad_line("stick %s 0 0" % stick)
        yield probe.until(dead, 120)
        if not dead() and not has[-1]:
            break
        if not dead():
            continue
        done += 1
        yield probe.ticks(4)
        rules.suicide(me, probe.tick)
    probe.said([("own deaths", "%d" % times, "%d" % done, done == times)])


def player_at(probe, pad=None):
    """The number of the player at a gamepad of this screen, or None."""
    got = read(probe.mem, probe.at)
    pad = probe.pad if pad is None else pad
    return next((i for i, p in (got or {"players": {}})["players"].items() if p["local"] == pad), None)


LEAP = 40            # ticks from a tap of the jump button until the player surely stands again


def apart(a, b):
    """How far two places are from each other for a walker: height counts three times."""
    return math.dist((a[0], a[1], 3 * a[2]), (b[0], b[1], 3 * b[2]))


class Ground:
    """The ground of a run's map as its players have walked it: cells of CELL units, and from each the ones that somebody came
    to from there. A stretch leads back as well unless that is too steep, as up a ledge."""

    CELL, NOTED, BROKEN = 0.8, 0.4, 1.6

    def __init__(self):
        self.places, self.ways, self.last, self.leapt = {}, {}, {}, set()

    def cell(self, place):
        cell = tuple(math.floor(x / self.CELL) for x in place)
        if cell not in self.places:
            self.places[cell] = tuple(place)
            for step in itertools.product((-1, 0, 1), repeat=3):    # (ground beside it, as good as level with it)
                beside = tuple(c + s for c, s in zip(cell, step))
                other = self.places.get(beside)
                if other and beside != cell and abs(other[2] - place[2]) < 0.35 and math.dist(other, place) < 1.3:
                    self.ways.setdefault(cell, set()).add(beside)
                    self.ways.setdefault(beside, set()).add(cell)
        return cell

    def turned_round(self, home, there, reach=30.0):
        """Takes what is known of the base at HOME for the one at THERE, turned by half a circle, as the bases of most maps are.
        It is a guess: a stretch that is not there is given up as a closed one is."""
        def over_there(cell):
            place = self.places[cell]
            return self.cell((home[0] + there[0] - place[0], home[1] + there[1] - place[1], place[2] + there[2] - home[2]))
        for cell, others in [(c, set(o)) for c, o in self.ways.items() if math.dist(self.places[c][:2], home[:2]) < reach]:
            here = over_there(cell)
            self.ways.setdefault(here, set()).update(x for x in map(over_there, others) if x != here)

    def note(self, who, place, leaps=False):
        """WHO is at PLACE now, or in the air above it (LEAPS): that is no ground, but where it comes down is, and leads on from
        where it leapt."""
        if leaps:
            self.leapt.add(who)
            return
        last, most = self.last.get(who), self.BROKEN * (2 if who in self.leapt else 1)
        self.leapt.discard(who)
        far = math.dist(last, place) if last else None
        if far is not None and far < self.NOTED:
            return
        self.last[who] = tuple(place)
        a, b = self.cell(last) if last else None, self.cell(place)
        if far is None or far > most or a == b:      # (another life, or through a teleporter)
            return
        self.ways.setdefault(a, set()).add(b)
        if last[2] - place[2] <= 0.3 + 0.8 * math.dist(last[:2], place[:2]):
            self.ways.setdefault(b, set()).add(a)

    def route(self, mine, there):
        """The known way from MINE that ends nearest to THERE: a list of cells, or None where none leads much nearer."""
        # (from any of the cells close by, but for those overhead: not all that lie side by side are known to lead to each other)
        begins = dict((c, 2 * apart(self.places[c], mine)) for c in self.ways if apart(self.places[c], mine) < 3 and self.places[c][2] - mine[2] < 0.5)
        if not begins:
            return None
        far, came, open_ways = dict(begins), {}, sorted((cost, c) for c, cost in begins.items())
        while open_ways:
            cost, cell = heapq.heappop(open_ways)
            for other in self.ways.get(cell, ()) if cost <= far[cell] else ():
                now = cost + math.dist(self.places[cell], self.places[other])
                if now < far.get(other, math.inf):
                    far[other], came[other] = now, cell
                    heapq.heappush(open_ways, (now, other))
        ends = min(far, key=lambda c: apart(self.places[c], there))
        if apart(self.places[ends], there) > max(2.0, 0.6 * apart(mine, there)):
            return None
        out = [ends]
        while out[-1] in came:
            out.append(came[out[-1]])
        return out[::-1] if len(out) > 1 else None


def ground_of(probe):
    """What the run's players have walked of the map that is loaded."""
    options = word(probe.mem, probe.at(OPTIONS)) if probe.mem and probe.at(OPTIONS) else None
    return probe.kept.setdefault("ground", {}).setdefault(block(probe.mem, options + MAP_NAME, 0x40) if options else None, Ground())


class Walker:
    """Brings one gamepad's player to a place: straight on, and where that does not bring it nearer for two seconds, some
    steps another way first; or over ground that is known (via)."""

    def __init__(self, probe, pad):
        self.probe, self.pad, self.chance = probe, pad, random.Random(pad)
        self.axes, wanted = feet(probe, pad)
        self.jump, self.up = measuring.BUTTONS[wanted["actions"][0]], -1 if wanted["inverted"] else 1
        self.best, self.since, self.turned, self.until, self.was = math.inf, probe.tick, 0.0, 0, None
        self.ground, self.aim, self.route, self.at, self.passed = ground_of(probe), None, None, 0, 0
        self.goal, self.planned, self.heading, self.strays, self.nearest_yet = None, -math.inf, None, 0, math.inf
        self.round, self.here, self.leapt, self.stood, self.patient = False, None, -math.inf, None, False      # (patient: who calls it knows better when it is held back)

    def via(self, mine, there):
        """Where to walk next from MINE to come to THERE: along what somebody walked before, where that leads much nearer."""
        tick, ground = self.probe.tick, self.ground
        if self.goal is None or math.dist(self.goal, there) > 2 or tick - self.planned > 300 or self.route is None and tick - self.planned > 30:
            if self.goal is None or math.dist(self.goal, there) > 2:
                self.nearest_yet = math.inf
            self.goal, self.planned = there, tick
            route = ground.route(mine, there) if apart(mine, there) > 2 else None
            if route != self.route:
                self.route, self.at, self.passed = route, 0, tick
        aim = there
        if self.route:
            left = [ground.places[c] for c in self.route[self.at:]]
            near = min(range(min(len(left), 8)), key=lambda i: apart(left[i], mine))
            if near:
                self.at, self.passed, left = self.at + near, tick, left[near:]
            if len(left) == 1 and math.dist(left[0], mine) < 1.2:
                self.route = None               # (as far as it leads; straight on from here)
            elif tick - self.passed > 120 or apart(left[0], mine) > 5:
                # (it does not lead on here any more: another way, if there is one)
                ground.ways.get(self.route[self.at], set()).difference_update(self.route[self.at + 1:self.at + 2])
                self.route, self.planned = None, -math.inf
            else:
                aim = next((p for p in left[1:] if math.dist(p, mine) > 1.2), left[-1])
        if self.aim is None or math.dist(self.aim, aim) > 0.5:
            self.aim, self.best, self.since = aim, math.inf, tick
        return aim

    def step(self, mine, there, near):
        """One step from MINE to THERE, no nearer than NEAR; how far the view is off it, in degrees (None on another way)."""
        tick, far = self.probe.tick, math.dist(mine, there)
        self.here = mine, there
        self.ground.note(self.pad, mine, tick - self.leapt < LEAP)
        if self.stood is None or math.dist(self.stood[1], mine) > 1.5 or self.turned or self.patient:
            self.stood = tick, mine
        elif far > near and tick - self.stood[0] > 90:      # (its aim may change meanwhile)
            self.stood = None
            self.astray()
        if tick >= self.until and self.turned:
            self.turned, self.best, self.since = 0.0, math.inf, tick
        whole = far if self.goal is None else math.dist(mine, self.goal)
        if whole < self.nearest_yet - 3:
            self.nearest_yet, self.strays = whole, 0
        if far < self.best - 0.5 or far <= near:
            self.best, self.since = far, tick
        elif not self.turned and tick - self.since > 60:
            self.astray()
        control = self.probe.control(self.pad)
        if control is None or control[0] == -1:
            return None
        yaw = math.atan2(there[1] - mine[1], there[0] - mine[0])
        if self.turned and self.round:      # (round what stands between: always so far off the straight way)
            yaw += math.radians(self.turned)
        elif self.turned:       # (another way: one heading, and another where it is blocked)
            if self.heading is None:
                self.heading, self.held = yaw + math.radians(self.turned), (tick, mine)
            elif tick - self.held[0] > 20:
                if math.dist(self.held[1], mine) < 0.5:
                    self.heading += math.radians(self.chance.choice((-1, 1)) * self.chance.uniform(40, 140))
                self.held = tick, mine
            yaw = self.heading
        pitch = 0.0 if self.turned else math.degrees(math.atan2(there[2] - mine[2], math.dist(there[:2], mine[:2]) + 0.01))
        off = measuring.turned(control[1], yaw)
        # (a turn is as hard as the angle that is left, and no softer than the stick's dead zone lets through)
        turn = self.push(-off / 45.0, 1.0, abs(off) > 4)
        rise = pitch - measuring.turned(0.0, control[2])
        tilt = self.push(rise / 30.0, 0.5, abs(rise) > 4) * self.up
        walk = (far > near or self.turned) and abs(off) < 50
        self.probe.pad_line("stick %s %.2f %.2f" % (self.axes["turn"][0], turn, tilt), self.pad)
        self.probe.pad_line("stick %s 0 %d" % (self.axes["ahead"][0], walk), self.pad)
        if walk and self.was and math.dist(self.was, mine) < 0.05:
            self.probe.pad_line("tap %s" % self.jump, self.pad)
            self.leapt = tick
        self.was = mine
        return None if self.turned else off

    def astray(self):
        """Some steps another way, then straight on again."""
        ways = [self.chance.choice((-1, 1)) * self.chance.uniform(40, 140) for _ in range(6)]
        self.turned = ways[0]
        self.round = close = bool(self.here) and math.dist(self.here[0], self.goal or self.here[1]) < 10
        if self.goal is not None and self.here and not close:   # (to where nobody has walked yet, rather than round and round)
            mine, there = self.here
            straight = math.atan2(there[1] - mine[1], there[0] - mine[0])

            def news(turn):
                ahead = tuple(m + 4 * f(straight + math.radians(turn)) for m, f in zip(mine, (math.cos, math.sin))) + (mine[2],)
                return min((apart(place, ahead) for place in self.ground.places.values()), default=0.0)
            self.turned = max(ways, key=news)
        # (longer each time it was of no use, but for a goal that is close: that one is found by many short tries)
        self.until, self.heading = self.probe.tick + int(self.chance.randint(40, 110) * (1 if close else min(1 + 0.5 * self.strays, 5))), None
        self.strays += 1

    @staticmethod
    def push(value, most, needed):
        return math.copysign(max(0.4, min(most, abs(value))), value) if needed else 0.0

    def stop(self):
        for text in ("stick left 0 0", "stick right 0 0"):
            self.probe.pad_line(text, self.pad)


def explores(probe, done, most):
    """The step's player walks through its level until DONE() or the second MOST: straight on by one heading, by another
    where that brings it no further, and by another from the last save after a fall or a lost life. It turns away from the
    places where it fell before."""
    axes, wanted = feet(probe)
    jump, up, chance = measuring.BUTTONS[wanted["actions"][0]], -1 if wanted["inverted"] else 1, random.Random(probe.pad)
    heading, last, edges, trail, side, ground, leapt = None, probe.tick, [], [], 1, ground_of(probe), -math.inf
    while not done() and probe.now < most:
        control, tick = probe.control(), probe.tick
        unit = Level(probe).object(control[0]) if control and tick is not None else None
        raw = block(probe.mem, unit + UNIT_PLACE, 12) if unit else None
        if tick is None or raw is None or trail and tick < last:
            if trail:               # (a life is lost, or the level is back at its save)
                high = [place for _, place in trail if place[2] > trail[-1][1][2] + 2]
                edges += high[-1:]
                heading, trail = heading + math.radians(137.5), []
        if tick is not None and raw is not None:
            mine = struct.unpack("<3f", raw)
            heading = control[1] if heading is None else heading
            trail = (trail + [(tick, mine)])[-60:]
            ground.note(probe.pad, mine, tick - leapt < LEAP)
            for edge in edges:
                aside = measuring.turned(heading, math.atan2(edge[1] - mine[1], edge[0] - mine[0]))
                if math.dist(edge, mine) < 3 and abs(aside) < 60:
                    heading -= math.radians(math.copysign(75, aside or side))
            old = [place for at, place in trail if at <= tick - 75]
            if old and math.dist(old[-1], mine) < 1:
                side = chance.choice((-1, 1))
                heading, trail = heading + side * math.radians(chance.uniform(40, 140)), []
                probe.pad_line("tap %s" % jump)
                leapt = tick
            off, rise = measuring.turned(control[1], heading), -measuring.turned(0.0, control[2])
            probe.pad_line("stick %s %.2f %.2f" % (axes["turn"][0], Walker.push(-off / 45.0, 1.0, abs(off) > 6),
                                                   Walker.push(rise / 30.0, 0.5, abs(rise) > 6) * up))
            probe.pad_line("stick %s 0 %d" % (axes["ahead"][0], abs(off) < 50))
        last = tick if tick is not None else last
        yield lambda at=probe.now: done() or probe.now > at + 0.15
    for text in ("stick left 0 0", "stick right 0 0"):
        probe.pad_line(text)


def kills(probe, times, spares=False, hits=False, by_hand=False, of=None, judge=None):
    """The player at the step's gamepad goes to the nearest other player, one of another team if there is one, which comes
    to meet it, and fires and strikes until TIMES lives of others are gone; with SPARES until it has fired for so many
    seconds, which must do the other no harm, and with HITS until so many shots took something of the other's shields: a
    shot takes 1.5 times as much of them with setting 0x68 and half as much with 0x69 (game_engine_damage_scale_between_players) as the run's first
    one did. Who carries a flag, a bomb or a ball strikes instead. Who stands in the hill stays there, and the type's own
    settings count for a shot from it and at it. BY_HAND: it only strikes; OF(game, player) says whom it goes for; and JUDGE
    has the players whose lives it took and gives the verdicts that go with them."""
    done, most, seen, walkers = 0, probe.now + measuring.PROBE_MOST - 20, {}, {}
    fired, hurt, falls, whole, down, who, struck, strikes, quiet = 0, False, [], {}, False, None, -99, False, probe.tick
    traits = (None, None)       # the settings that count for the shot: of who fires it, and of who takes it
    wanted = feet(probe)[1]
    fire, melee = (measuring.BUTTONS[wanted["actions"][n]] for n in (7, 4))
    began, taken = None, []
    while done < times and probe.now < most:
        got, level, me = read(probe.mem, probe.at), Level(probe), player_at(probe)
        if not got or me is None or got["going"] != 1:
            if got and me is not None and began is not None:    # (the last one may have ended the round, or the game)
                done = max(done, got["players"][me]["score"] - began)
            if got and got["finish"]:
                break
            yield probe.ticks(10)
            continue
        if began is None:
            began = got["players"][me]["score"]
        fired += 4 / TICKS if down else 0
        if spares and (hurt or fired >= times):
            break
        for i, p in got["players"].items():
            if i != me and seen.get(i, -1) != -1 and p["unit"] == -1:
                done += 1
                taken.append(i)
            seen[i] = p["unit"]
        units = dict((i, level.carried(p["unit"])) for i, p in got["players"].items() if p["unit"] != -1)
        side = got["players"][me]["team"]
        others = [(math.dist(units[me][4], o[4]), i) for i, o in units.items() if i != me and o] if units.get(me) else []
        others = [o for o in others if got["players"][o[1]]["team"] != side] or [
            o for o in others if all(p["team"] == side for p in got["players"].values())]
        others = [o for o in others if of is None or of(got, o[1])]
        if not others:
            yield probe.ticks(6)
            continue
        far, who = min(others)
        strikes = by_hand or hits and carries(got, me)     # (who carries something has no weapon to fire)
        local, mine, there = got["players"][who]["local"], units[me][4], units[who][4]
        hurt = hurt or level.harmed(got["players"][who]["unit"])
        if hits:
            shield, now = units[who][0], (trait_of(got, me)[0], trait_of(got, who)[1])
            if now != traits:
                traits, falls = now, []        # (another rule from here on)
            if shield <= 0 or shield < whole.get(who, 0) - 0.005:
                quiet = probe.tick
            if 0 < shield < whole.get(who, 0) - 0.005:
                falls.append(whole[who] - shield)
            whole[who] = shield
            if len(falls) >= times:
                break
        for pad in (probe.pad, local):
            if 0 <= pad < 4 and pad not in walkers:
                walkers[pad] = Walker(probe, pad)
        # (a shot that is counted, or must do no harm, is fired from close by: no hill or wall is between the two then)
        close = hits or spares
        # (far apart they come by a way that is known, if there is one)
        apart_yet = far > 8
        for walker in walkers.values():
            walker.patient = not apart_yet
        off = walkers[probe.pad].step(mine, walkers[probe.pad].via(mine, there) if apart_yet else there, 1.6 if close and not strikes else 0.9)
        # (a carrier stands where it is, and so does who holds the hill: nothing hides it there)
        if local in walkers and not (hits and (carries(got, who) or in_hill(got, who))):
            walkers[local].step(there, walkers[local].via(there, mine) if apart_yet else mine, 1.6 if close else 5.0)
        if off is None or far > 2.8:
            quiet = probe.tick
        elif hits and probe.tick - quiet > 120:         # (close by, and nothing gets through: a wall is between the two)
            for walker in walkers.values():
                walker.astray()
            quiet = probe.tick
        shoot = off is not None and far < (2.8 if close else 7) and abs(off) < 12 and not (hits and down or strikes)     # (hits: one at a time)
        if shoot != down:
            probe.pad_line("%s %s" % ("down" if shoot else "up", fire))
            down = shoot
        if off is not None and far < 1.3 and abs(off) < 30 and (not hits or strikes and probe.tick - struck > 45):
            probe.pad_line("tap %s" % melee)
            struck = probe.tick
        yield probe.ticks(2 if hits else 4)
    for walker in walkers.values():
        walker.stop()
    probe.pad_line("up %s" % fire)
    yield probe.ticks(5)
    if hits:
        now = read(probe.mem, probe.at)
        values, engine = values_of({"bytes": now["variant"][measuring.ENGINE_AT:].hex()})
        factor, one = (1.5 if values[0x68] else 1.0) * (0.5 if values[0x69] else 1.0), min(falls or [0])
        said = ""
        if whole and carries(now, who) and values[CARRIERS[engine][3]]:
            factor, said = factor * 0.5, "at a carrier with setting 0x%x, " % CARRIERS[engine][3]
        if strikes and not values[CARRIERS[engine][2]]:
            factor, said = factor * 1.5, "by a carrier with setting 0x%x at 0, " % CARRIERS[engine][2]
        where = "a juggernaut" if engine == JUGGERNAUT else "somebody in the hill"
        for setting, times_more, words in zip(traits, (1.5, 0.5), ("by", "at")):
            if setting and values[setting]:
                factor, said = factor * times_more, said + "%s %s with setting 0x%x, " % (words, where, setting)
            elif setting:
                said += "%s %s with setting 0x%x off, " % (words, where, setting)
        way = "a strike" if strikes else "a shot"
        # (one that was cut short is no measure for the others)
        first = probe.kept.setdefault(way, one / factor) if len(falls) >= times else probe.kept.get(way)
        probe.said([(way, "%ssettings 0x68 at %d, 0x69 at %d: %g times the first one's" % (said, values[0x68], values[0x69], factor),
                     "%.4f of the shields, %.2f times, the least of %d" % (one, one / (first or 1), len(falls)),
                     len(falls) >= times and abs(one / (first or 1) - factor) < 0.06)])
    elif spares:
        probe.said([("friendly fire", "off: no harm in %d s of fire" % times, "%s in %.0f s" % (
            "harm" if hurt or done else "none", fired), not hurt and not done and fired >= times)])
    else:
        yield probe.ticks(10)
        probe.said([("kills", "%d" % times, "%d" % done, done >= times)] + (judge(taken) if judge else []))


def points_of_a_strike(values, engine, points, ones, killer, victim):
    """The points KILLER has for a life of VICTIM taken with a strike, (least, most), by the POINTS each player had: in the first
    type one, and with setting 0x1c one more for the strike (an award of game_engine_player_death's) and one for the life of the leader
    (c_kill_scoring_engine::on_player_kill, which asks once the killer has its first point; who shares the lead is one by the other counts).
    In the juggernaut's one for a juggernaut (ONES), and between two who are none -1 with setting 0x44, else nothing."""
    if engine == JUGGERNAUT:
        if victim in ones:
            return 0, 0             # (it is one from then on)
        return (1, 1) if killer in ones else (-1, -1) if values[0x44] else (0, 0)
    if engine != SLAYER or not values[0x1c]:
        return 1, 1
    now = dict(points)
    now[killer] += 1
    ahead, level = (sum(n > now[victim] for n in now.values()), sum(n == now[victim] for n in now.values()) - 1)
    return 2 + (not ahead and not level), 2 + (not ahead)


def strikes(probe, times, spites=False):
    """The player at the step's gamepad takes TIMES lives with strikes, the leader's if one player leads, and what it has for
    them; with SPITES one of the two who are no juggernaut takes the other's."""
    got, kept = read(probe.mem, probe.at), probe.pad
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})

    def ones(now):
        return [i for i in now["players"] if engine == JUGGERNAUT and now["juggernauts"] >> i & 1]
    held = []           # who was a juggernaut, each time that changed: [tick, players]

    def role():
        """The juggernauts at this look, or None in a moment without a game."""
        now = read(probe.mem, probe.at)
        if now and now["going"] == 1 and (not held or held[-1][1] != ones(now)):
            held.append([probe.tick, ones(now)])
        return ones(now) if now else None
    if spites:          # (the game draws one by lot once somebody plays)
        most = probe.now + 20
        yield lambda: role() or probe.now > most
        yield probe.ticks(30, role)
        got = read(probe.mem, probe.at)
        others = sorted(i for i in got["players"] if i not in ones(got))
        probe.pad = got["players"][others[0]]["local"] if others else kept
    me, points = player_at(probe), dict((i, p["score"]) for i, p in got["players"].items())

    def of(now, player):
        role()
        if spites:
            return player not in ones(now)
        best = sorted(((p["score"], i) for i, p in now["players"].items()), reverse=True)
        leader = best[0][1] if len(best) > 1 and best[0][0] > best[1][0] else None
        return leader in (None, me, player)

    def judge(taken):
        now, had, asks = read(probe.mem, probe.at), dict(points), [0, 0]
        for victim in taken:
            # (the role as it was before that death gave it to another)
            died = next((d["tick"] for d in reversed(probe.rules.games[-1]["deaths"]) if d["player"] == victim), probe.tick) if probe.rules.games else probe.tick
            each = points_of_a_strike(values, engine, had, next((who for tick, who in reversed(held) if tick < died), []), me, victim)
            asks = [a + b for a, b in zip(asks, each)]
            had[me] += each[0]
        has = now["players"][me]["score"] - points[me] if now and me in now["players"] else None
        setting = 0x44 if engine == JUGGERNAUT else 0x1c
        return [("the points", "setting 0x%x %s: %s" % (setting, "on" if values.get(setting) else "off", "%d" % asks[0] if asks[0] == asks[1] else "%d to %d" % tuple(asks)),
                 "%s for %d li%s of player%s %s, with %s before%s" % (has, len(taken), "fe" if len(taken) == 1 else "ves", "" if len(taken) == 1 else "s", " ".join(
                     str(v + 1) for v in taken) or "none", " ".join("%d" % points[i] for i in sorted(points)),
                     ", the juggernaut player " + ", then ".join(" ".join(str(i + 1) for i in who) or "none" for _, who in held) if spites else ""),
                 bool(taken) and has is not None and asks[0] <= has <= asks[1])]
    yield from kills(probe, times, by_hand=True, of=of, judge=judge)
    probe.pad = kept


def carries(got, player):
    """Whether a player of the game GOT has its flag, bomb or ball."""
    return any(who == player for _, _, who in got["loose"])


def in_hill(got, player):
    """Whether a player of the game GOT stands in its hill (the type counts its ticks there)."""
    engine, = struct.unpack_from("<i", got["variant"], measuring.ENGINE_AT)
    return engine == KING and got["players"][player]["inside"] > 0


def trait_of(got, player):
    """The settings by which a player does more harm and takes less just now: who stands in the hill's, a juggernaut's, or none."""
    engine, = struct.unpack_from("<i", got["variant"], measuring.ENGINE_AT)
    if engine == JUGGERNAUT and got["juggernauts"] >> player & 1:
        return JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS
    return (HILL_HARMS, HILL_RESISTS) if in_hill(got, player) else (None, None)


def hill_points(values, teams, sides, inside, seconds):
    """The points each player of SIDES (player: team) must have made in so many SECONDS in which those INSIDE stood in the
    hill, one lot for each that is counted together: ((players), points). hill_update_scores: a point a second; with setting
    0x26 only while a single side is in it; of a team in it one player at a time has the point, and each with 0x27."""
    apart = [[i] for i in sorted(inside)] if not teams else [
        [i for i in sorted(inside) if sides[i] == t] for t in sorted(set(sides[i] for i in inside))]
    counts = 0 if values[0x26] and len(apart) > 1 else 1
    lots = [(tuple(lot), seconds * counts) for lot in apart] if not (teams and values[0x27]) else [
        ((i,), seconds * counts) for lot in apart for i in lot]
    return lots + [((i,), 0) for i in sorted(sides) if i not in inside]


def stands(probe, seconds):
    """The player at the step's gamepad walks into the hill and stands there for so many SECONDS: what each player's score
    gains meanwhile, by who stands in it (hill_points), and whether this one is hidden, as setting 0x65 says."""
    most, walker, got, me = probe.now + measuring.PROBE_MOST - 60 - seconds, Walker(probe, probe.pad), None, None
    began, there = probe.tick, None
    while probe.now < most:
        got, me = read(probe.mem, probe.at), player_at(probe)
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
    out = [("the hill", "it walks into it", "after %.0f s" % ((probe.tick - began) / TICKS) if came else "it did not come there", came)]
    if came:
        yield probe.ticks(20)           # (it stands still by then, and a camouflage has come up)
        first = got = read(probe.mem, probe.at)
        start, moved, inside = probe.tick, False, None
        while got and probe.tick < start + seconds * TICKS:
            now = sorted(i for i in got["players"] if in_hill(got, i))
            moved, inside = moved or inside not in (None, now), now
            last, end = got, probe.tick
            yield probe.ticks(3)
            got = read(probe.mem, probe.at)
        took, (values, engine) = (end - start) / TICKS, values_of({"bytes": first["variant"][measuring.ENGINE_AT:].hex()})
        teams = has_teams(values, engine)
        gains = dict((i, last["players"][i]["score"] - p["score"]) for i, p in first["players"].items() if i in last["players"])
        lots = hill_points(values, teams, dict((i, p["team"]) for i, p in first["players"].items()), inside, took)
        out.append(("in the hill", "nobody comes or goes meanwhile", "player%s %s" % (
            "" if len(inside) == 1 else "s", " ".join(str(i + 1) for i in inside)) + (", not all the time" if moved else ""),
            not moved and me in inside))
        out.append(("the hill's points", "settings 0x26 at %d, 0x27 at %d%s: %s" % (values[0x26], values[0x27], ", teams" if teams else "", ", ".join(
            "%.0f for %s" % (points, " and ".join("player %d" % (i + 1) for i in lot)) for lot, points in lots)),
            "%s in %.1f s" % (", ".join("%d for player %d" % (n, i + 1) for i, n in sorted(gains.items())), took),
            all(abs(sum(gains.get(i, 0) for i in lot) - points) <= (1.5 if points else 0) for lot, points in lots)))
        body = Level(probe).carried(last["players"][me]["unit"])
        hides = bool(values[HILL_HIDES] or values[0x15])
        out.append(("camouflage in the hill", "setting 0x%x %s" % (HILL_HIDES, "on" if values[HILL_HIDES] else "off"),
                    "%.2f" % body[1] if body else "no player", body is not None and (body[1] > 0.5 if hides else body[1] < 0.05)))
    probe.said(out)


def marked(engine, value, side, state, carrier, own):
    """Whether a player of side OWN has a marker over a thing of SIDE (draw_player_hud of c_game_engine_markers and
    c_ball_possession_engine), with the type's setting at VALUE: STATE has the thing's bits, CARRIER the side of who carries it,
    or None."""
    away = bool(state & FLAG_AWAY)
    if engine == ODDBALL:
        return value == 0 and carrier != own or value == 1 and carrier is None
    if carrier == own:
        return False                # (the carrier's own marker shows it then)
    if side == NEUTRAL:
        if carrier is None:
            return value != 3
        return value in (1, 2) if engine == CTF else value == 0 or value == 2 and bool(state & ARMED)
    if (side == own) == (engine == ASSAULT):
        return True                 # (what a player's own side is to take)
    if engine == CTF:
        return value == 1 or value == 0 and away and carrier is None or value == 2 and away
    return value == 0 or value == 1 and away and carrier is None or value == 2 and bool(state & ARMED)


def stack_ends(lines, look):
    """Where a game's stacks end, from the LINES of its memory's list and LOOK(address, size): on Linux the program's own, which the
    system names; in the Windows program that of every thread, by the thread's own record (at the start of a page: +4 where its
    stack ends, +8 how far it is used, +0x18 the record's own place)."""
    out = set()
    for line in lines:
        words = line.split()
        begins, ends = (int(x, 16) for x in words[0].split("-"))
        if ends > 1 << 32:
            continue
        if words[-1] == "[stack]":
            out.add(ends)
        if words[1][:2] != "rw" or len(words) > 5 or ends - begins > RECORDS_MOST:
            continue
        raw = look(begins, ends - begins) or b""
        for at in range(0, len(raw) - 0x1c, 0x1000):
            top, used, itself = struct.unpack_from("<4x2I12xI", raw, at)
            if itself == begins + at and used < top and not top & 0xfff:
                out.add(top)
    return sorted(out)


def stacks(probe):
    """The same for the game that is running, looked for once a run."""
    if "stacks" not in probe.kept:
        with open("/proc/%s/maps" % probe.mem.name.split("/")[2]) as f:
            probe.kept["stacks"] = stack_ends(f, lambda at, size: block(probe.mem, at, size))
    return probe.kept["stacks"]


def burst(probe, records, seconds):
    """Reads the ends of the game's stacks over and over for so many real SECONDS: ({the record's number: where it stood}, the readings).
    A record is there only while its marker is drawn, a small part of each picture's time."""
    found, count, end = {}, 0, time.time() + seconds
    while time.time() < end and len(found) < len(records):
        count += 1
        for top in stacks(probe):
            raw = block(probe.mem, top - STACK_READ, STACK_READ) or b""
            for n, (first, record) in enumerate(records):
                at = raw.find(record)
                if at >= len(first) and all(x is None or raw[at - len(first) + i] == x for i, x in enumerate(first)):
                    found[n] = top - STACK_READ + at
    return found, count


def marks(probe, seconds):
    """For so many SECONDS: over which flags, bombs and balls the game draws a marker for the player of the screen. It builds the
    marker's record on its stack just before it draws it, once a picture, and the runner reads the stack as fast as it can: none is there
    where none is drawn. That proves nothing before the run has found its first marker."""
    me = player_at(probe)
    seen, looks, reads, asks, start = {}, 0, 0, {}, probe.tick
    while probe.tick < start + seconds * TICKS:
        got = read(probe.mem, probe.at)
        if not got or me not in got["players"]:
            break
        values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
        own, things = got["players"][me]["team"], []
        for thing, side, who in got["loose"]:
            carrier = got["players"][who]["team"] if who in got["players"] else None
            due = marked(engine, values[MARKS[engine]], side, table_of(probe, side)[0] if engine != ODDBALL else 0, carrier, own)
            asks.setdefault(thing, set()).add((side, due))
            things.append(thing)
        # (b0 and b1, the label's number, the place, then these four)
        first = [1, 0, None, None, 1, 0, 0, 0] + [None] * 12
        found, count = burst(probe, [(first, struct.pack("<3fi", MARK_HEIGHT[engine], 0.1, 0.0, thing)) for thing in things], 0.25) if things else ({}, 0)
        for n in found:
            seen[things[n]] = seen.get(things[n], 0) + 1
            probe.kept["marker"] = True
        looks, reads = looks + 1, reads + count
        yield probe.ticks(2)
    known = "marker" in probe.kept
    out = [("the things", "in the level", "%d in %d looks" % (len(asks), looks), bool(asks) and looks > 5)]
    for thing, those in sorted(asks.items(), key=lambda row: sorted(row[1])):
        side, due = min(those)
        count = seen.get(thing, 0)
        out.append(("the marker", "setting 0x%x at %d, %s: %s" % (MARKS[engine], values[MARKS[engine]], "the ball" if engine == ODDBALL else "nobody's" if side == NEUTRAL else
                                                                    "its own side's" if side == own else "side %d's" % side, "shown" if due else "none"),
                    "found in %d of %d looks, %d readings%s" % (count, looks, reads, "" if known or due else ", and none was found in this run before"),
                    len(those) == 1 and (count > 1 if due else known and not count)))
    probe.said(out)


def may_take(engine, side, own):
    """Whether a player of side OWN picks up a thing of SIDE: a ball, a thing nobody owns, another side's flag, its own bomb."""
    return engine == ODDBALL or side in (NEUTRAL, -1) or (side == own) == (engine == ASSAULT)


def takes(probe, seconds):
    """The player at the step's gamepad goes to the nearest flag, bomb or ball it may take, picks it up and keeps it for so
    many SECONDS: its camouflage comes with the type's setting for a carrier and not without. A setting of the carrier's
    speed is {game runs N}'s after this step, and one of the harm it takes another player's {game hits N}."""
    most, walker = probe.now + measuring.WALK_MOST - 30, Walker(probe, probe.pad)
    take = measuring.BUTTONS[feet(probe)[1]["actions"][2]]
    began, near, had = probe.tick, math.inf, None
    while probe.now < most:
        got, level, me = read(probe.mem, probe.at), Level(probe), player_at(probe)
        if not got or me is None or got["finish"]:
            break
        had = carries(got, me)
        mine = level.carried(got["players"][me]["unit"])
        if had or not mine:
            if had:
                break
            yield probe.ticks(10)
            continue
        engine, = struct.unpack_from("<i", got["variant"], measuring.ENGINE_AT)
        places = [level.place(thing) for thing, side, who in got["loose"]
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
    out = [("the carrier", "it picks the thing up", "after %.0f s" % took if had else "no: %.1f from it at the nearest" % near, bool(had))]
    if had:
        yield probe.ticks(int(seconds * TICKS))
        got, level = read(probe.mem, probe.at), Level(probe)
        values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
        body, hides = level.carried(got["players"][me]["unit"]), bool(values[CARRIERS[engine][1]])
        kept = carries(got, me) and body is not None
        out.append(("the carrier", "has it after %d s" % seconds, "so" if kept else "no", kept))
        if kept:
            out.append(("the carrier's camouflage", "setting 0x%x %s" % (CARRIERS[engine][1], "on" if hides else "off"),
                        "%.2f" % body[1], body[1] > 0.5 if hides else body[1] < 0.05))
    probe.said(out)


IN_THE_OPEN = 22.0         # how far from the flag's stand it is let fall


def table_of(probe, side):
    """What the type's own table (s_slot_table) knows of SIDE's flag or bomb: (its state's bits, the seconds until it goes home
    or off, its charge in ticks)."""
    engine = word(probe.mem, probe.at(ENGINE))
    raw = block(probe.mem, engine and engine + OWN_AT, CHARGE_AT + 2 * BASES)
    if raw is None or not 0 <= side < BASES:
        return 0, -1, -1
    return raw[FLAG_STATE + side], struct.unpack_from("<h", raw, FLAG_SECONDS + 2 * side)[0], struct.unpack_from("<h", raw, CHARGE_AT + 2 * side)[0]


def goals(probe, got, team, own):
    """The goals of TEAM's bases (OWN), or of those of the other sides that play: [(place, radius, how far down, how far up)]."""
    engine, scenario = word(probe.mem, probe.at(ENGINE)), word(probe.mem, probe.at(measuring.SCENARIO))
    raw, entries = block(probe.mem, engine, OWN_AT + CHARGE_AT), word(probe.mem, scenario and scenario + MARKERS)
    plays, out = set(p["team"] for p in got["players"].values()), []
    for base, side in enumerate(struct.unpack_from("<%dh" % BASES, raw, BASE_SIDES) if raw and entries else ()):
        if side not in plays or (side == team) != own:
            continue
        for k, at in enumerate(GOALS_AT):
            marker, = struct.unpack_from("<h", raw, OWN_AT + at + 2 * base)
            place = block(probe.mem, entries + marker * MARKER_SIZE, 12) if marker != -1 else None
            if place:
                out.append((struct.unpack("<3f", place),) + struct.unpack_from("<3f", raw, OWN_AT + GOAL_BOUNDS + k * BOUNDS_APART + 12 * base))
    return out


def lets_fall(probe, walker, me, thing, side, units, look=lambda: False, back=None):
    """The player ME lets THING fall and walks UNITS away from it: (whether it fell, the seconds it was given until it goes
    home by itself or None, how far off the player came). LOOK is called at every look meanwhile, and ends it with a true word. BACK: a place to which it
    walks if it knows a way there."""
    level, fire, tries, got = Level(probe), measuring.BUTTONS[feet(probe)[1]["actions"][7]], 0, read(probe.mem, probe.at)
    # (player_apply_unit_action: the button that fires a weapon lets a thing fall that cannot be put away)
    while tries < 4 and carries(got, me):
        probe.pad_line("tap %s" % fire)
        tries, asked = tries + 1, probe.tick
        while carries(got, me) and probe.tick < asked + 3 * TICKS and not look():
            yield probe.ticks(3)
            got = read(probe.mem, probe.at) or got
    fell, spare = not carries(got, me), {"seconds": None, "off": 0.0}

    def gone():
        """One look: the seconds it was given, and whether the player is far enough from it (or it lies there no more)."""
        now = read(probe.mem, probe.at)
        if look() or not now or me not in now["players"]:
            return True
        state, left, _ = table_of(probe, side)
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
        yield from explores(probe, gone, probe.now + 60)
    walker.stop()
    return fell, spare["seconds"], spare["off"]


def way_home(values, engine, seconds):
    """The verdict on the SECONDS a flag or a bomb has as it falls."""
    asks = max(values[LIES_FOR[engine]], 0)
    return ("its way home", "setting 0x%x: %d s until it goes by itself" % (LIES_FOR[engine], asks), "none shown" if seconds is None else "%d s" % seconds,
            seconds is not None and asks - 2 <= seconds <= asks)


def held_by(got, player):
    """(the flag or bomb a player has, its side), or (-1, -1)."""
    return next(((t, s) for t, s, who in got["loose"] if who == player), (-1, -1))


def comes_out(probe, me, start):
    """The player ME, who carries something, walks out of the base in which it stands at START, whichever way leads out."""
    level = Level(probe)

    def out():
        now = read(probe.mem, probe.at)
        mine = level.carried(now["players"][me]["unit"]) if now and me in now["players"] and now["players"][me]["unit"] != -1 else None
        return mine is None or not carries(now, me) or math.dist(mine[4][:2], start[:2]) >= IN_THE_OPEN
    yield from explores(probe, out, probe.now + 70)


def sets_out(probe, me, places):
    """The player ME comes out of a base first if the goals of PLACES are far off and no known way leads to one."""
    got, level = read(probe.mem, probe.at), Level(probe)
    mine = level.carried(got["players"][me]["unit"]) if got and me in got["players"] else None
    if mine and places:
        there = min((g[0] for g in places), key=lambda p: math.dist(p, mine[4]))
        ground = ground_of(probe)
        if math.dist(there, mine[4]) > 2 * IN_THE_OPEN and not ground.route(mine[4], there):
            yield from comes_out(probe, me, mine[4])
            home = [g[0] for g in goals(probe, got, got["players"][me]["team"], True)]
            if home and there not in home and min((math.dist(p[:2], there[:2]) for p in ground.places.values()), default=0) > 10:
                ground.turned_round(min(home, key=lambda p: math.dist(p, mine[4])), there)


def drops(probe, units):
    """The player at the step's gamepad, who carries a side's flag, takes it out of the base it stood in, lets it fall and walks
    so many UNITS away: it lies there, and has setting 0x36's seconds until it goes home by itself."""
    me, walker, level = player_at(probe), Walker(probe, probe.pad), Level(probe)
    got = read(probe.mem, probe.at)
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
    (thing, side), start = held_by(got, me), level.carried(got["players"][me]["unit"])
    fell, seconds, off = False, None, 0.0
    if thing != -1 and start:       # (no wall is between it and who comes for it then)
        yield from comes_out(probe, me, start[4])
        fell, seconds, off = yield from lets_fall(probe, walker, me, thing, side, units)
    probe.said([("the flag", "it falls", "it lies there" if fell else "no flag" if thing == -1 else "the player still has it", fell),
                way_home(values, engine, seconds),
                ("the player", "walks %d units away from it" % units, "%.1f" % off, fell and off >= units)])


def arms(probe, seconds, whole):
    """The player at the step's gamepad, who carries a bomb, goes to the other side's goal, where it is armed while its carrier
    stands within the goal's reach: with WHOLE until it is, which takes setting 0x3f's seconds; the player then steps on the goal's
    middle and the bomb is planted, goes off after its fuse and gives its planter a point, SECONDS of them in all. Else for so many
    SECONDS: the player lets it fall, and the charge stays with setting 0x61 and is gone without it."""
    me, walker, level, began = player_at(probe), Walker(probe, probe.pad), Level(probe), probe.tick
    got, most = read(probe.mem, probe.at), probe.now + measuring.WALK_MOST - 80
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
    (thing, side), team, points = held_by(got, me), got["players"][me]["team"], got["players"][me]["score"]
    first, charge, state, near, aside = None, -1, 0, math.inf, {}
    if thing != -1:
        yield from sets_out(probe, me, goals(probe, got, team, False))
    while thing != -1 and probe.now < most:
        got = read(probe.mem, probe.at)
        tick, (state, _, now) = probe.tick, table_of(probe, side)
        # (once it is armed the next tick plants it, if the player stands near enough: both may lie between two looks)
        if state & (ARMED | PLANTED) or not got or got["finish"] or not carries(got, me):
            break
        # (the tick at which it began, by the charge it has: outside it loses three ticks for each)
        if now >= 0 and (first is None or now < charge):
            first = tick - now
        first, charge = first if now >= 0 else None, now
        if not whole and charge >= seconds * TICKS:
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, False)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        place, reach, down, up = min(places, key=lambda g: math.dist(g[0], mine[4]))
        near = min(near, math.dist(place, mine[4]))
        steps_aside(probe, got, me, place, aside)
        if math.dist(place[:2], mine[4][:2]) < 0.6 * reach and -down < mine[4][2] - place[2] < up:
            walker.stop()
        else:
            walker.step(mine[4], walker.via(mine[4], place), 0.2)
        yield probe.ticks(2)
    for one in [walker] + list(aside.values()):
        one.stop()
    out = [("the bomb", "its carrier comes to the other side's goal", "after %.0f s" % ((probe.tick - began) / TICKS) if first is not None else
            "no bomb" if thing == -1 else "%.1f from it at the nearest" % near, first is not None)]
    if first is None:
        probe.said(out)
        return
    if not whole:
        home = goals(probe, got, team, True) if got else []
        fell, lay, off = yield from lets_fall(probe, walker, me, thing, side, 6, back=home[0][0] if home else None)
        _, _, now = table_of(probe, side)
        keeps = bool(values[0x61])
        out += [("the bomb", "it falls", "it lies there" if fell else "the player still has it", fell),
                ("its charge", "setting 0x61 %s: %s" % (("on", "it stays") if keeps else ("off", "it is gone")), "%s where it had %d ticks" % (
                    "none" if now < 0 else "%d ticks" % now, charge), fell and (now >= charge if keeps else now == -1)),
                way_home(values, engine, lay), ("the player", "walks 6 units away from it", "%.1f" % off, fell and off >= 6)]
        probe.said(out)
        return
    took, asks = (probe.tick - first) / TICKS, values[0x3f]
    armed = bool(state & (ARMED | PLANTED))
    out.append(("arming it", "setting 0x3f: %d s" % asks, "after %.1f s" % took if armed else "not in %.0f s" % took, armed and abs(took - asks) <= 0.5))
    planted, end = None, probe.now + 60
    while armed and probe.now < end:
        got, (state, left, _) = read(probe.mem, probe.at), table_of(probe, side)
        if not got or got["finish"] or not state & FLAG_AWAY:
            break
        if state & PLANTED and planted is None:
            planted = probe.tick, left
            walker.stop()
        unit = got["players"][me]["unit"]
        mine = level.carried(unit) if unit != -1 else None
        if planted is None and mine and carries(got, me):
            place = min(goals(probe, got, team, False), key=lambda g: math.dist(g[0], mine[4]))[0]
            walker.step(mine[4], place, 0.2)
        yield probe.ticks(2)
    walker.stop()
    gone = armed and not state & FLAG_AWAY
    yield probe.ticks(15)
    got = read(probe.mem, probe.at)
    has = got["players"][me]["score"] - points if got and me in got["players"] else None
    # (on a slow machine it may be planted and gone between two looks: its point tells it from one that was only sent home)
    out += [("the bomb", "it is planted at the goal, and goes off", ("gone, and seen by its point only" if gone and has == seconds else "not planted") if planted is None else
             "planted with a fuse of %d s, %s" % (planted[1], "gone %.1f s later" % ((probe.tick - 15 - planted[0]) / TICKS) if gone else "and still there"),
             gone and (planted is not None or has == seconds)),
            ("the point", "%d for who planted it" % seconds, "%s" % has, has == seconds)]
    probe.said(out)


def steps_aside(probe, got, me, place, walkers):
    """Another player of this screen who stands on the goal at PLACE, where ME is to go, walks off it: one step of it; WALKERS has
    whoever does so."""
    level = Level(probe)
    for i, p in got["players"].items():
        theirs = level.carried(p["unit"]) if i != me and 0 <= p["local"] < 4 and p["unit"] != -1 else None
        if theirs and p["local"] not in walkers and math.dist(theirs[4], place) < 2:
            walkers[p["local"]] = Walker(probe, p["local"])
        if p["local"] in walkers and theirs:
            if math.dist(theirs[4], place) < 3:
                off = [a - b for a, b in zip(theirs[4], place)]
                size = math.hypot(*off[:2]) or 1.0
                walkers[p["local"]].step(theirs[4], (place[0] + 5 * off[0] / size, place[1] + 5 * off[1] / size, theirs[4][2]), 0.5)
            else:
                walkers.pop(p["local"]).stop()


def scores(probe, seconds):
    """The player at the step's gamepad, who carries the other side's flag, brings it to its own goal: a point for it, and the flag
    is home again; with setting 0x35, and its own flag away from home, there is none, however long it stands there (SECONDS)."""
    me, walker, level, began = player_at(probe), Walker(probe, probe.pad), Level(probe), probe.tick
    got, most = read(probe.mem, probe.at), probe.now + measuring.WALK_MOST - 30
    values = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})[0]
    (thing, side), team, points = held_by(got, me), got["players"][me]["team"], got["players"][me]["score"]
    there, near, away, barred, aside = None, math.inf, None, None, {}
    if thing != -1:
        yield from sets_out(probe, me, goals(probe, got, team, True))
    while thing != -1 and probe.now < most:
        got = read(probe.mem, probe.at)
        if not got or got["finish"] or not carries(got, me):
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, True)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        place = min((g[0] for g in places), key=lambda p: math.dist(p, mine[4]))
        far, now = math.dist(place, mine[4]), got["flags"][team][0]
        near, away = min(near, far), now if away is None or far >= GOAL_NEAR else away or now
        barred = bool(values[0x35]) and away and values[0x32] not in (1, 2)
        steps_aside(probe, got, me, place, aside)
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
    got = read(probe.mem, probe.at)
    has = got["players"][me]["score"] - points if got and me in got["players"] else None
    came = there is not None or near < GOAL_NEAR or bool(has)
    keeps, home = bool(got) and carries(got, me), bool(got) and thing != -1 and not table_of(probe, side)[0] & FLAG_AWAY
    out = [("the flag", "its carrier comes to its own goal", "after %.0f s" % ((probe.tick - began) / TICKS) if came else
            "no flag" if thing == -1 else "%.1f from it at the nearest" % near, came)]
    if came:
        out.append(("the point", "setting 0x35 %s, its own flag %s: %s" % ("on" if values[0x35] else "off", "away" if away else "at home",
                                                                       "none" if barred else "one"),
                    "%s, %s" % (has, "it still has the flag after %.1f s there" % ((probe.tick - there) / TICKS) if keeps and there else
                                "the flag is home" if home else "the flag is gone from it"),
                    has == 0 and keeps and there is not None if barred else has == 1 and home))
    probe.said(out)


def extends(probe, seconds):
    """The player at the step's gamepad, who carries a flag or a bomb, keeps it until the round's time is over and SECONDS more, then
    lets it fall and walks off: with setting 0x33 or 0x3c the round goes on for as long as somebody has a thing or stands near one
    he may take, with five seconds on its clock, and is over five seconds after that. Without it the round ends with its time."""
    me, walker, level = player_at(probe), Walker(probe, probe.pad), Level(probe)
    got = read(probe.mem, probe.at)
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
    (thing, side), on = held_by(got, me), bool(values[EXTRA[engine]])
    due, number, reach = got["began"] + int(values[0xa] * TICKS), got["round"], struct.unpack("<f", block(
        probe.mem, word(probe.mem, level.rules + NEAR_RULES) + REACH, 4))[0]
    seen = {"last": None, "ended": None, "clocks": set()}

    def over():
        """One look: whether the round is over, and else whether there is a reason for it to go on, and its clock past its time."""
        now = read(probe.mem, probe.at)
        if seen["ended"] is None and (not now or now["finish"] or now["going"] != 1 or now["round"] != number):
            seen["ended"] = probe.tick
        if seen["ended"] is not None:
            return True
        at, reason = level.place(thing), carries(now, me)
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
        yield from lets_fall(probe, walker, me, thing, side, reach + 3, over)
        end = probe.now + 40
        while not over() and probe.now < end:
            yield probe.ticks(2)
    walker.stop()
    last, ended = seen["last"], seen["ended"]
    asks = max(due, last + EXTRA_SECONDS * TICKS) if on and last is not None else due
    out = [("the thing", "it is held as the time runs out", "no" if thing == -1 or last is None else "until %.1f s %s" % (
        abs(last - due) / TICKS, "past it" if last > due else "before"), last is not None and last >= due - 2 * TICKS)]
    out.append(("the round", "setting 0x%x %s: %s" % (EXTRA[engine], "on" if on else "off", "over %.1f s past its %d s, five after nobody has it or is near it" % (
        (asks - due) / TICKS, values[0xa]) if on else "over with its %d s" % values[0xa]), "it goes on" if ended is None else "over %.1f s past them" % (
            (ended - due) / TICKS), ended is not None and abs(ended - asks) <= CLOCK_SLACK * TICKS and (not on or ended > due + seconds * TICKS)))
    if on:
        out.append(("its clock", "%d s, for as long as it is held" % EXTRA_SECONDS, " ".join(map(str, sorted(seen["clocks"]))) or "not seen",
                    bool(seen["clocks"]) and seen["clocks"] <= {EXTRA_SECONDS - 1, EXTRA_SECONDS}))
    if ended is not None and probe.rules.games:
        probe.rules.games[-1]["extra"] = (asks - due) / TICKS
    probe.said(out)


def returns(probe, seconds):
    """The player at the step's gamepad goes to its own side's flag where that lies about, and stands at it for so many
    SECONDS: with setting 0x34 its touch sends the flag home at once, and without it the flag waits for its time. A bomb
    is sent home by the other side, with setting 0x5c."""
    me, walker, level, began = player_at(probe), Walker(probe, probe.pad), Level(probe), probe.tick
    most = probe.now + measuring.WALK_MOST - 90
    got = read(probe.mem, probe.at)
    (values, engine), team = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()}), got["players"][me]["team"]
    thing, side = next(((t, s) for t, s, who in got["loose"] if who == -1 and s != NEUTRAL and (s == team) == (engine == CTF)), (-1, team))
    away, touch, what = got["flags"][side][0], TOUCHES[engine], "the flag" if engine == CTF else "the bomb"
    lay, there, left = away and thing != -1, None, None
    last = got["flags"][side][1]                     # the seconds it had when it was last seen
    while lay and probe.now < most:
        got = read(probe.mem, probe.at)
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
        out.append((whose, "setting 0x%x on: it goes home at once" % touch, "it is still there" if away else "home with %d s left" % last,
                    not away and last > 1))
    else:
        out.append((whose, "setting 0x%x off: nothing" % touch, "not reached" if touched is None else "%s after %.1f s at it" % (
            "still there" if away else "gone", touched), touched is not None and touched >= min(seconds, left) - 1))
        start, stood = probe.tick, last
        while away and probe.tick < start + (max(stood, 0) + 15) * TICKS:
            yield probe.ticks(5)
            got = read(probe.mem, probe.at)
            away = got["flags"][side][0] if got else False
        took = (probe.tick - start) / TICKS
        out.append(("its way home", "by itself, once its %d s are over" % stood, "still away" if away else "after %.1f s" % took,
                    not away and abs(took - stood) <= 2.5))
    probe.said(out)


class Vehicle:
    """A vehicle that stands at one of the map's places, and the place's state (game_engine_update_map_items): the seconds
    until the next one comes (0: none is to come), and the ones for which this one has stood left behind."""

    def __init__(self, level, index):
        m = measuring
        self.index, self.mem, engine = index, level.mem, word(level.mem, level.at(ENGINE))
        scenario = word(level.mem, level.at(m.SCENARIO))
        self.entry = engine + m.STATES_AT + index * m.STATE_SIZE
        raw = block(level.mem, word(level.mem, scenario + m.PLACES + 4) + index * m.PLACE_SIZE, m.PLACE_SIZE)
        # (it goes when the next one comes; the seconds after which one left behind goes; how it is missed: 0 moved, 1 destroyed)
        self.goes, (self.left, self.missed) = bool(raw[0] & 2), struct.unpack_from("<2h", raw, PLACE_LEFT)
        self.home = struct.unpack_from("<3f", raw, PLACE_AT)
        self.objects, self.first = level.objects, self.now()[0]

    def is_one(self):
        """Whether it is a vehicle, by its kind of object."""
        raw = block(self.mem, self.objects + (self.first & 0xffff) * measuring.HEADER_SIZE + 3, 1) if self.first != -1 else None
        return raw == b"\1"

    def now(self):
        """(the object that stands for the place, the seconds until the next, those this one was left behind)."""
        return struct.unpack("<i2h", block(self.mem, self.entry, measuring.STATE_SIZE) or b"\xff\xff\xff\xff" + bytes(4))


def is_there(level, index):
    """Whether an object's index still names it, and not another in its place in the pool."""
    raw = block(level.mem, level.objects + (index & 0xffff) * measuring.HEADER_SIZE, 2) if index != -1 else None
    return raw is not None and struct.unpack("<H", raw)[0] == index >> 16 & 0xffff


def sits_in(level, unit):
    """The vehicle a player's unit sits in, or -1 (the object that carries it)."""
    raw = block(level.mem, level.object(unit), OBJECT_CARRIER + 4) if unit != -1 else None
    return struct.unpack_from("<i", raw, OBJECT_CARRIER)[0] if raw else -1


def seat_of(level, unit):
    """The seat a player's unit has in what it sits in: "driver", "gunner", "passenger", or None outside."""
    index = sits_in(level, unit)
    if index == -1:
        return None
    return next((name for at, name in SEATS if word(level.mem, level.object(index) + at) == unit & 0xffffffff), "passenger")


# what the game offers a player, found anew each tick (player_find_interaction_target) and kept beside its gamepad's angles
# (player_control_build_action): the kind, 4 to 6 for a seat, its number and its object; and a unit's list of seats in its
# tag, with the flag of those that steer (s_unit_seat_definition)
OFFER, OFFERS_SEAT, SEATS_LISTED, SEAT_SIZE, STEERS = 0x6c, (4, 5, 6), 0x1cc, 0xb0, 4


def offered(probe, level):
    """The seat the game offers the step's player: (its object, whether it steers), or None where it offers none."""
    base = word(probe.mem, probe.at(measuring.CONTROL))
    raw = block(probe.mem, base and base + measuring.CONTROL_FIRST + probe.pad * measuring.CONTROL_SIZE + OFFER, 8)
    kind, seat, index = struct.unpack("<hhi", raw) if raw else (0, 0, -1)
    if kind not in OFFERS_SEAT or index == -1:
        return None
    tag = word(probe.mem, level.object(index))
    data = None if tag is None else probe.tag(tag)
    seats = word(probe.mem, data and data + SEATS_LISTED)
    return index, bool((word(probe.mem, seats and seats + seat * SEAT_SIZE) or 0) & STEERS)


def comes_back(wait, begun, moved_off, free, left):
    """The level's tick at which the next vehicle must come, or None for never: WAIT the seconds of setting 0x4b (below 0:
    never), BEGUN the tick at which they began, FREE the last one at which somebody sat in the old one or stood near it, and
    LEFT the seconds after which one that is left behind goes, if it was MOVED_OFF ten units or more."""
    if wait < 0:
        return None
    ways = [] if begun is None else [max(begun + wait * TICKS, free)]
    return min(ways + ([free + (left + 1) * TICKS] if left and moved_off else []), default=None)


NO_NEARER = 25.0          # seconds
# a vehicle may stand on another floor than the player, in the garage below it: a unit of height counts as so many of the way
# to it, and who is more than LEVEL_WITH above or below one does not stand at it
FLOORS_APART, LEVEL_WITH = 10.0, 1.8
SIDES = tuple(math.radians(angle) for angle in range(0, 360, 45))


def gets_in(probe, level, walker, unit, look=None, tries_most=8, total=None, longest=measuring.PROBE_MOST - 100):
    """The player at the step's gamepad (UNIT() is its unit) goes to the nearest vehicle on its floor that stands at its place and holds the
    button that gets it in once the game offers it the driver's seat; with a TOTAL of tries it holds the button wherever it can
    get no nearer, and gets out of any other seat again. Gives (the Vehicle it stood at last, whether it drives it). LOOK(vehicle) is called at each look; one it cannot get into in TRIES_MOST tries, or comes no nearer to
    for NO_NEARER seconds, is left for another, and TOTAL tries at all of them are the end. The walker's SEATS has the seats it had on the way, and its TRIES how often it stood at a vehicle, looked at it
    and held the button."""
    take, most = measuring.BUTTONS[feet(probe)[1]["actions"][2]], probe.now + longest
    refused, one, tries, since, side, first, off, begun, closest = set(), None, 0, probe.now, None, 0.0, False, 0, (math.inf, 0)
    walker.nearest, walker.seats, walker.tries, walker.patient, near = math.inf, [], 0, True, (math.inf, probe.now)
    while probe.now < most:
        mine = level.carried(unit())
        if mine and one is None:
            places = [Vehicle(level, p[5]) for p in level.places(range(1, 8)) if p[3] is not None and p[5] not in refused]
            places = [v for v in places if v.is_one() and math.dist(level.place(v.first), v.home) < 1]
            if not places:              # (a game's first moments have none yet; and once each was tried, they are tried again)
                if refused:
                    refused.clear()
                elif probe.now - since > 15:
                    break
                yield probe.ticks(10)
                continue
            one, tries, since, side = min(places, key=lambda v: math.dist(v.home, mine[4]) + FLOORS_APART * abs(v.home[2] - mine[4][2])), 0, probe.now, None
            near = (math.inf, probe.now)
        there = level.place(one.first) if one and is_there(level, one.first) else None
        if not mine or there is None:
            one = one if there else None
            yield probe.ticks(10)
            continue
        if look:
            look(one)
        # (a seat is offered by the side the player comes from and the way it looks, vehicle_seat_accepts_approach: straight on
        # first, and then from each of eight sides, a few steps off and up to the vehicle)
        far, bearing = math.dist(there[:2], mine[4][:2]), math.atan2(mine[4][1] - there[1], mine[4][0] - there[0])
        walker.nearest = min(walker.nearest, math.dist(there, mine[4]))
        if side is None:
            first = bearing if not tries else first
            side = first + SIDES[tries % len(SIDES)]
            off, begun, closest = tries > 0, probe.tick, (far, probe.tick)
            walker.best, walker.since = math.inf, probe.tick        # (another way from here)
        begin = (there[0] + 3.0 * math.cos(side), there[1] + 3.0 * math.sin(side), mine[4][2])
        if off and math.dist(begin, mine[4]) > 0.7 and probe.tick - begun < 8 * TICKS:
            # (round the vehicle, not through it)
            turn = measuring.turned(bearing, side)
            if abs(turn) > 50 and far < 5:
                part = bearing + math.radians(math.copysign(40, turn))
                begin = (there[0] + 3.4 * math.cos(part), there[1] + 3.4 * math.sin(part), mine[4][2])
            walker.since = probe.tick           # (its aim moves with it: no reason to stray)
            walker.step(mine[4], begin, 0.3)
            closest = (far, probe.tick)
        else:
            off, askew = False, walker.step(mine[4], there, 0.6)
            if far < closest[0] - 0.05 or askew is None or abs(askew) > 15:     # (nearer still, or it has yet to turn to it)
                closest = (far, probe.tick)
            steers = offered(probe, level) == (one.first, True)
            if steers or far < 3.2 and abs(there[2] - mine[4][2]) < LEVEL_WITH and probe.tick - closest[1] > 12:  # (up to it, and it stands in the way)
                walker.stop()
                if steers or total:
                    probe.pad_line("down %s" % take)
                    yield probe.ticks(24)
                    probe.pad_line("up %s" % take)
                    yield probe.ticks(20)
                tries, side, seat = tries + 1, None, seat_of(level, unit())
                walker.tries += 1
                if seat:
                    walker.seats.append(seat)
                if seat == "driver" and sits_in(level, unit()) == one.first:
                    break
                for _ in range(4):                          # (another seat: out of it again)
                    if seat_of(level, unit()) is None:
                        break
                    probe.pad_line("down %s" % take)
                    yield probe.ticks(24)
                    probe.pad_line("up %s" % take)
                    yield probe.ticks(40)
                near = (near[0], probe.now)
                if total and walker.tries >= total:
                    break
                if tries >= tries_most:
                    refused.add(one.index)
                    one = None
            elif probe.now - near[1] > NO_NEARER:
                refused.add(one.index)
                one = side = None
        near = (far, probe.now) if far < near[0] - 0.5 else near
        yield probe.ticks(3)
    walker.stop()
    walker.patient = False
    return one, one is not None and sits_in(level, unit()) == one.first and seat_of(level, unit()) == "driver"


def unit_of(probe, player):
    """The unit a player has now, or -1."""
    got = read(probe.mem, probe.at)
    return got["players"][player]["unit"] if got and player in got["players"] else -1


TRIED_LEAST = 3


def boards(probe, times):
    """The player at the step's gamepad, who carries a flag, a bomb or a ball, goes to the nearest vehicle and tries so many
    TIMES to drive it: setting 0x2e, 0x39 or 0x42 lets a carrier take the driver's seat, and without it the thing it carries
    keeps it out of that and of the gunner's (weapon_prevents_driver_seat, weapon_prevents_gunner_seat, which ask
    game_engine_bars_carrier_from_vehicles). A passenger's seat is open to it either way. That it stays out counts only if it has
    tried from TRIED_LEAST sides."""
    level, me = Level(probe), player_at(probe)
    got = read(probe.mem, probe.at)
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
    lets, had, began = bool(values.get(RIDES.get(engine))), carries(got, me), probe.tick
    walker = Walker(probe, probe.pad)
    one, sits = yield from gets_in(probe, level, walker, lambda: unit_of(probe, me), None, times, times, measuring.PROBE_MOST - 20)
    after = read(probe.mem, probe.at)
    kept = bool(after) and carries(after, me)
    probe.said([("the carrier", "has it as it comes to the vehicle", "so" if had else "no", had),
                ("the driver's seat", "setting 0x%x %s: %s" % (RIDES.get(engine, 0), "on" if lets else "off", "it gets in" if lets else "it stays out"),
                 "%s after %.0f s and %s, and %s it" % ("no vehicle" if one is None and not walker.tries else "in it" if sits else "not in it", (
                     probe.tick - began) / TICKS, "%d tries%s" % (walker.tries, ", as " + ", ".join(sorted(set(walker.seats))) if walker.seats else ""),
                     "still has" if kept else "has lost"),
                 kept and (sits if lets else not sits and walker.tries >= min(times, TRIED_LEAST) and
                           not {"driver", "gunner"} & set(walker.seats)))])


def drives(probe, units):
    """The player at the step's gamepad goes to the nearest vehicle that stands at its place, gets in, drives it so many
    UNITS away, gets out and leaves it: when the next one comes to the place, and what becomes of the old one."""
    level, me, walker = Level(probe), player_at(probe), Walker(probe, probe.pad)
    axes, take = walker.axes, measuring.BUTTONS[feet(probe)[1]["actions"][2]]
    most, near_by = probe.now + measuring.PROBE_MOST - 100, struct.unpack("<f", block(
        probe.mem, word(probe.mem, level.rules + NEAR_RULES) + NEAR_BY, 4))[0]
    began = probe.tick
    state = {"begun": None, "asked": None, "free": probe.tick, "far": 0.0, "came": None}

    def unit():
        return unit_of(probe, me)

    def watch(one):
        """One look at the place and its vehicle: where the vehicle is, or None once it is gone."""
        there, wait, _ = one.now()
        at, mine = level.place(one.first) if is_there(level, one.first) else None, level.carried(unit())
        if there != one.first:
            state["came"] = state["came"] or (probe.tick, there)
        elif wait > 0 and state["begun"] is None:
            state.update(begun=probe.tick, asked=wait)
        if at:
            state["far"] = max(state["far"], math.dist(at, one.home))
            if sits_in(level, unit()) == one.first or mine and math.dist(at, mine[4]) < near_by:
                state["free"] = probe.tick
        return at
    one, sits = yield from gets_in(probe, level, walker, unit, watch)
    out = [("the vehicle", "the player gets into it, to drive", "after %.0f s, at place %d" % ((probe.tick - began) / TICKS, one.index) if sits else
            "it did not drive one in %.0f s, %.1f from one at the nearest%s" % ((probe.tick - began) / TICKS, walker.nearest, "".join(
                ", as " + s for s in sorted(set(walker.seats)))), sits)]
    if sits:
        end, last, back = probe.tick + 40 * TICKS, [], False
        while probe.tick < end:                         # away with it: on, and where it is held back with a turn
            at = watch(one)
            if at is None or math.dist(at, one.home) >= units:
                break
            last = (last + [at])[-8:]
            if len(last) == 8 and math.dist(last[0], at) < 0.4:
                back, last = not back, []
                probe.pad_line("stick %s %.2f 0" % (axes["turn"][0], 0.8 if back else 0.0))
            probe.pad_line("stick %s 0 %d" % (axes["ahead"][0], -1 if back else 1))
            yield probe.ticks(5)
        walker.stop()
        for _ in range(6):                              # out of it, once it stands
            yield probe.ticks(20)
            watch(one)
            probe.pad_line("down %s" % take)
            yield probe.ticks(24)
            probe.pad_line("up %s" % take)
            yield probe.ticks(20)
            if sits_in(level, unit()) == -1:
                break
        end = probe.tick + 45 * TICKS
        while probe.tick < end and state["came"] is None:     # and away from it
            at, mine = watch(one), level.carried(unit())
            if at is None or mine and math.dist(at, mine[4]) > near_by + 3:
                break
            if mine:
                way = [m - a for m, a in zip(mine[4][:2], at[:2])]
                size = math.hypot(*way) or 1.0
                walker.step(mine[4], tuple(m + 8 * w / size for m, w in zip(mine[4][:2], way)) + (mine[4][2],), 0.5)
            yield probe.ticks(4)
        walker.stop()
        got = read(probe.mem, probe.at)
        value = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})[0][0x4b]
        seconds = next(p[1] for p in level.places(range(1, 8)) if p[5] == one.index)
        wait = measuring.waited(seconds, value)

        def due():
            return comes_back(wait, None if one.missed else state["begun"], state["far"] > 10, state["free"], one.left)
        # (where none may come it is watched past both times by which one could)
        while state["came"] is None and probe.now < most + 90 and probe.tick < (
                state["free"] + (max(seconds, one.left) + 12) * TICKS if due() is None else due() + 20 * TICKS):
            watch(one)
            yield probe.ticks(5)
        wanted, came = due(), state["came"]
        out.append(("the old vehicle", "driven %d units away" % units, "%.1f units from its place" % state["far"], state["far"] >= units - 1))
        if not one.missed:
            out.append(("the wait", "setting 0x4b at %d, a place of %d s: %s" % (value, seconds, "none" if wait < 0 else "%d s" % wait),
                        "none" if state["asked"] in (None, -1) else "%d s" % state["asked"],
                        state["asked"] in (None, -1) if wait < 0 else state["asked"] is not None and wait - 2 <= state["asked"] <= wait))
        said = "none in %.0f s" % ((probe.tick - state["free"]) / TICKS)
        if came:
            said = "%safter %.1f s with nobody near" % ("" if state["begun"] is None else "after %.1f s, " % (
                (came[0] - state["begun"]) / TICKS), (came[0] - state["free"]) / TICKS)
        # (a wait that never began, and should have, has no tick to hold the next one to)
        asks = "never" if wait < 0 or one.missed else "%d s after the wait begins" % wait
        if wanted is not None:
            asks = "%safter %.1f s with nobody near" % ("" if state["begun"] is None else "%.1f s after the wait began, " % (
                (wanted - state["begun"]) / TICKS), (wanted - state["free"]) / TICKS)
        out.append(("the next vehicle", asks, said, came is None and asks == "never" if wanted is None else
                    came is not None and abs(came[0] - wanted) <= 3 * TICKS))
        if came:
            yield probe.ticks(10)
            new, kept = Level(probe).place(came[1]), is_there(level, one.first)
            out.append(("the place", "the next one stands there, the old one is %s" % ("gone" if one.goes else "where it was left"),
                        "%s, the old one is %s" % ("%.1f units from it" % math.dist(new, one.home) if new else "nothing there", "there" if kept else "gone"),
                        new is not None and math.dist(new, one.home) < 1.5 and kept != one.goes))
    probe.said(out)


def fires(probe, seconds):
    """The player at the step's gamepad fires for so many SECONDS, or until its weapon is loaded again; the rounds left
    over then go down by those. A juggernaut's do as well with setting 0x46, but weapon_get_reserve_rounds answers with the most
    its weapon takes, so it goes on until one is loaded with nothing left over."""
    fire = measuring.BUTTONS[feet(probe)[1]["actions"][7]]
    got, me, level = read(probe.mem, probe.at), player_at(probe), Level(probe)
    unit = got["players"][me]["unit"]
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
    endless = engine == JUGGERNAUT and bool(got["juggernauts"] >> me & 1 and values[0x46])
    seen = [level.rounds(unit)]
    probe.pad_line("down %s" % fire)
    end = probe.tick + seconds * TICKS
    while probe.tick < end and not (len(seen) > 2 and seen[-1][1] > seen[-2][1] and not (endless and seen[-2][0])):
        yield probe.ticks(3)
        now = Level(probe).rounds(unit)
        if now != seen[-1]:
            seen.append(now)
    probe.pad_line("up %s" % fire)
    yield probe.ticks(5)
    loads = sum(b[1] > a[1] for a, b in zip(seen, seen[1:]))
    free = sum(b[1] > a[1] and not a[0] for a, b in zip(seen, seen[1:]))
    probe.said([("ammunition", "setting 0x46 on, a juggernaut: loaded again with nothing left over" if endless else
                 "no juggernaut with setting 0x46: what is loaded comes from what is left over",
                 "%d left over and %d loaded, %d and %d after %d reload%s" % (seen[0] + seen[-1] + (loads, "" if loads == 1 else "s")),
                 free if endless else loads and seen[-1][0] < seen[0][0])])


def steady(probe, unit):
    """(tick, what carried reads) of a unit, both of one moment: on a loaded PC the game goes on between a look's tick and
    its place."""
    for _ in range(20):
        tick = probe.clock()
        got = Level(probe).carried(unit)
        if probe.clock() == tick:
            break
    return tick, got


def runs(probe, seconds):
    """The player at the step's gamepad runs ahead for so many SECONDS, turning where a wall holds it. The second quickest
    third of a second counts (a place may be a tick old, which makes one of them quicker than the player was): a juggernaut's is 0.75, 1 or 1.5 times (setting 0x60) that of the run's first player of all, who
    is none."""
    axes, _ = feet(probe)
    got, me, best = read(probe.mem, probe.at), player_at(probe), 0.0
    unit, end = got["players"][me]["unit"], probe.tick + seconds * TICKS
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()})
    quick = JUGGERNAUT_SPEEDS[values[0x60]] if engine == JUGGERNAUT and got["juggernauts"] >> me & 1 else 1.0
    if carries(got, me):
        quick = CARRIER_SPEEDS[values[CARRIERS[engine][0]]]
    probe.pad_line("stick %s 0 1" % axes["ahead"][0])
    turning, each = False, []
    while probe.tick < end:
        tick, before = steady(probe, unit)
        yield probe.ticks(10)
        then, after = steady(probe, unit)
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


def grown(probe):
    """Whether a juggernaut has the shields and the camouflage its settings give it: both come up over some seconds."""
    got = read(probe.mem, probe.at)
    values, engine = values_of({"bytes": got["variant"][measuring.ENGINE_AT:].hex()}) if got else ({}, None)
    if engine != JUGGERNAUT:
        return True
    ones = [Level(probe).carried(p["unit"]) for i, p in got["players"].items() if p["unit"] != -1 and got["juggernauts"] >> i & 1]
    return any(ones) and all(a[0] > 2.99 or not values[0x47] for a in ones if a) and all(
        a[1] > 0.5 or not values[0x48] for a in ones if a)


def near(got, seconds):
    """Whether a round goes on and has no more than SECONDS left."""
    return bool(got) and got["going"] == 1 and got["clock"] <= seconds


def steps(probe, name):
    """The measurement NAME asks for, as settings.Probe plays one: a generator of waits."""
    what, asked = name.split(" ", 1)
    if what == "session":
        yield from session(probe, asked)
    elif what == "film":
        yield from idle_film(probe, asked)
    elif what == "page":
        most = probe.now + 4
        yield lambda: str(probe.page()) == asked or probe.now > most
        page = probe.page()
        probe.said([("results", "page %s" % asked, "page %s" % page, str(page) == asked)])
    elif what == "campaign":
        yield from campaign_steps(probe, asked)
    else:
        verb, which = asked.split()
        if verb == "ends":
            yield lambda: True
            game, page = probe.rules.games[-1] if probe.rules.games else None, probe.page()
            first = 1 if game and has_teams(*values_of(game)) else 2
            probe.said(judge_end(game, which) + same_end(probe, game) + [
                ("results", "open on page %d" % first, "page %s" % page, page == first)], game=game)
        elif verb == "places":
            yield lambda: True
            count = word(probe.mem, probe.at(ROW_COUNT)) or 0
            raw = block(probe.mem, probe.at(ROWS), min(count, PLAYERS_MOST) * ROW_SIZE) or b""
            shown = [struct.unpack_from("<h", raw, i * ROW_SIZE + ROW_STANDING)[0] for i in range(len(raw) // ROW_SIZE)]
            probe.said([judge_places(probe.rules.games[-1], shown)] if probe.rules.games else [("the places", which, "no game", False)])
        elif verb == "round":
            def there():
                got = read(probe.mem, probe.at)
                return got is not None and got["going"] == 1 and got["round"] + 1 >= int(which)
            most = probe.now + 180
            yield lambda: there() or probe.now > most
            yield probe.ticks(30)
            got = read(probe.mem, probe.at)
            probe.said([("the round", which, "round %d" % (got["round"] + 1) if got else "no game", there())])
        elif verb == "holds":
            yield lambda: any(p["unit"] != -1 for p in (read(probe.mem, probe.at) or {"players": {}})["players"].values())
            yield probe.ticks(30)
            most = probe.now + 10
            yield lambda: grown(probe) or probe.now > most
            got = read(probe.mem, probe.at)
            puts = [r for r in probe.results if r.get("what") in ("puts", "kept") and r["variant"] == which]
            now = {"what": "plays", "variant": which, "bytes": got["variant"][measuring.ENGINE_AT:].hex()}
            probe.said((measuring.judge_variant(now, puts) if puts else []) + judge_level(probe, got, weapon_choices(ROOT)))
        elif which == "over":
            most = probe.now + 90      # (a machine that is gone is missed after 22 s)

            def over():
                got = read(probe.mem, probe.at)
                return got is None or got["finish"]
            yield lambda: over() or probe.now > most
            yield lambda at=probe.now: probe.now > at + 3        # (its last pictures, with the dialog over them)
            probe.said([("the game", "over", "over" if over() else "it goes on", over())])
        elif verb == "near":
            yield lambda: near(read(probe.mem, probe.at), int(which))
            got = read(probe.mem, probe.at)
            probe.said([("the clock", "%s s left or less" % which, "%s s" % (got and got["clock"]), near(got, int(which)))])
        else:
            # (the step may come while the lobby still counts down to its game)
            most = probe.now + 120

            def plays():
                got, me = read(probe.mem, probe.at), player_at(probe)
                return got is not None and got["going"] == 1 and me in got["players"] and got["players"][me]["unit"] != -1
            yield lambda: plays() or probe.now > most
            if not plays():
                probe.said([("the game", "goes on", "no game with this player", False)])
                return
            yield from kills(probe, int(which), verb == "spares", verb == "hits") if verb in ("spares", "hits") else \
                {"dies": dies, "kills": kills, "fires": fires, "runs": runs, "takes": takes, "stands": stands, "drives": drives, "boards": boards, "drops": drops,
                 "returns": returns, "strikes": strikes, "spites": lambda probe, times: strikes(probe, times, True), "scores": scores, "extends": extends, "marks": marks,
                 "primes": lambda probe, seconds: arms(probe, seconds, False), "arms": lambda probe, points: arms(probe, points, True)}[verb](probe, int(which))


def same_end(probe, game):
    """In a game of several copies: whether this one's players, teams and scores at the end are those the copies asked
    before it had."""
    if not game or not game["rounds"]:
        return []
    mine = [[i, team, score, wins] for i, team, score, wins in game["rounds"][-1].get("scores") or []]
    said = probe.shared.setdefault("ends", [])
    others = [e for e in said if e[0] is not probe and time.time() - e[1] < 90]
    said.append((probe, time.time(), mine))
    if not others:
        return []

    def words(rows):
        return "; ".join("player %d of team %d has %d, %d won" % (i + 1, team, score, wins) for i, team, score, wins in rows)
    return [("the other copy", "the same: %s" % words(others[-1][2]), words(mine), mine == others[-1][2])]


def session(probe, asked):
    """{session N}, {session N host}, {session N guest}: waits until that is so. (A machine that goes without a word is
    left out by the others after the game's own 22 seconds, and hosting is settled after that.)"""
    count, _, part = asked.partition(" ")
    began, most = probe.now, probe.now + 120

    def right():
        got = probe.members()
        return got is not None and got["members"] == int(count) and (not part or got["hosts"] == (part == "host"))
    yield lambda: right() or probe.now > most
    got = probe.members() or {"members": 0, "players": 0, "hosts": False, "leads": False}
    probe.said([("the session", "%s machine%s%s" % (count, "" if count == "1" else "s", ", this copy a %s" % part if part else ""),
                 "%d machine%s with %d player%s, this copy %s and %s, after %.1f s" % (
                     got["members"], "" if got["members"] == 1 else "s", got["players"], "" if got["players"] == 1 else "s",
                     "hosts" if got["hosts"] else "is a guest", "leads" if got["leads"] else "does not lead", probe.now - began),
                 right())])


def idle_film(probe, asked):
    """{film comes}, {film ends BUTTON}, {film stays away}: the film the game opens over its title and its main menu once
    nobody has pressed for a while (attract_movie_due), left to its end or ended by one press of the step's gamepad, and
    another screen of the menus, over which none comes."""
    def number(name, at=0):
        base = probe.at(name)
        return word(probe.mem, base + at) if base else None

    def shown():
        return showing.read_film(probe.mem, probe.at(showing.FILM)) is not None

    def idle():
        """The menus' own time since the last press, or since the last film was over (whichever came later)."""
        return number(MENUS, MENU_TIME) - max(number(MENUS, LAST_PRESS), number(LAST_FILM))

    def music():
        return number(MENUS, MUSIC) == 1

    def picture():
        """(the picture the film is at, how many it has)."""
        movie = number(showing.FILM, showing.FILM_PLAYS)
        return (word(probe.mem, movie + 0xc), word(probe.mem, movie + 0x8)) if movie else (0, 0)
    wait, seen = number(IDLE_WAIT) or 0, {"idle": 0, "at": (0, 0), "music": None, "quiet": 0}
    # (the game opens none while it still copies maps, and the menus' own time is behind the clock on a slow machine)
    most = probe.now + wait / 1000.0 * 2.5

    def look():
        """Keeps the last reading from before the film; whether one has opened (or none has in that time)."""
        if shown():
            return True
        now = idle()
        if music():
            seen["quiet"] = now + 100
        seen.update(idle=now, music=music(), front=(probe.front() if probe.front else None))
        return probe.now > most or asked.startswith("stays") and now >= wait + 10000
    yield look
    if asked.startswith("stays"):
        probe.said([("the film", "none over this screen", "one came" if shown() else "none, %.1f s after the last press" % (
            seen["idle"] / 1000.0), not shown() and seen["idle"] >= wait)])
        return
    if not shown():
        probe.said([("the film", "after %.1f s with no press" % (wait / 1000.0), "none in %.1f s" % (seen["idle"] / 1000.0), False)])
        return
    out = [("the film", "after %.1f s with no press" % (wait / 1000.0), "after %.1f s" % (seen["idle"] / 1000.0),
            abs(seen["idle"] - wait) <= FILM_SLACK),
           ("the music", "over before the film", "it plays" if seen["music"] else "silent for the last %.1f s" % (
               (seen["idle"] - seen["quiet"]) / 1000.0), not seen["music"] and seen["quiet"] > 0)]
    before, began, front = seen["at"], probe.now, seen["front"]
    if asked != "comes":
        button = asked.split()[1]
        yield lambda: probe.now > began + 5 or not shown()
        at = picture()
        out.append(("the film", "goes on until a press", "at picture %d of %d" % at if shown() else "it was over by itself", shown()))
        probe.pad_line("tap " + button)
        pressed = probe.now
        yield lambda: not shown() or probe.now > pressed + 10
        out.append(("the press", "ends the film", "after %.1f s" % (probe.now - pressed) if not shown() else "it goes on", not shown()))
    else:
        last = [before]

        def over():
            if shown():
                last[0] = picture()
            return not shown() or probe.now > began + FILM_LONGEST
        yield over
        at, count = last[0]
        out.append(("the film", "to its last picture, and over by itself", "%d of %d pictures in %.1f s%s" % (
            at, count, probe.now - began, ", and it still plays" if shown() else ""), not shown() and count and at >= count - 5))
    closed = probe.now
    yield lambda: music() or probe.now > closed + 20
    out.append(("the music", "again after the film", "%.1f s after it" % (probe.now - closed) if music() else "silent", music()))
    yield lambda: probe.now > closed + 5
    out.append(("the screen", "the one the film came over, with the same row", "%s, and %s before" % tuple(
        "none" if x is None else "screen 0x%x, row %s" % (x[0], x[1]) for x in (probe.front and probe.front(), front)),
        front is not None and probe.front() == front))
    probe.said(out)


def results_page(mem, screen):
    """Which of its six pages the results SCREEN (its address) shows, or None."""
    at = word(mem, screen + PAGE_AT)
    return next((i + 1 for i, page in enumerate(PAGES) if at == screen + page), None) if at else None


# the campaign


def campaign_state(mem, address):
    """(the level's name as a number, the difficulty, whether a save is there, the save's tick), or None outside a campaign."""
    options, store = word(mem, address(OPTIONS)), address(STORE)
    if not options or word(mem, options + STATE_AT) != CAMPAIGN:
        return None
    name, difficulty = block(mem, options + MAP_NAME, 64), block(mem, options + DIFFICULTY, 2)
    saved, at = block(mem, store and store + STORE_SAVED, 1), block(mem, store and store + STORE_TIME, 4)
    if None in (name, difficulty, saved, at):
        return None
    return zlib.crc32(name.split(b"\0")[0]), struct.unpack("<h", difficulty)[0], bool(saved[0]), struct.unpack("<i", at)[0]


def saved_at(state):
    """The tick of the level's last save, 0 without one."""
    return state[3] if state[2] else 0


def subtitles(probe):
    """{campaign subtitles}: a scene's spoken lines are drawn, or not, as the players' profiles say (cutscene_subtitles_are_wanted)."""
    m, asked = measuring, []
    for pad in range(4):
        raw = block(probe.mem, probe.at(m.SLOTS) + pad * m.SLOT_SIZE, m.PROFILE + m.PROFILE_SIZE)
        if raw and raw[0] & 0x10:              # (signed in)
            asked.append(m.read_profile(raw[m.PROFILE:])["subtitles"])
    language = word(probe.mem, probe.at(m.LANGUAGE))
    spoken = word(probe.mem, (word(probe.mem, probe.at(m.MAP_GLOBALS)) or 0) + m.MAP_LANGUAGE)
    wanted = 1 in asked or 0 in asked and language != (spoken if spoken is not None and spoken < 9 else 0)
    lines, drawn, most = {}, 0, probe.now + 120
    while probe.now < most and (len(lines) < 3 or sum(lines.values()) < 40):
        yield lambda: True
        line = word(probe.mem, (word(probe.mem, probe.at(LINE)) or 0) + LINE_AT)
        if line:
            lines[line] = lines.get(line, 0) + 1
            raw = block(probe.mem, probe.at(TEXT), TEXT_SIZE)
            font, _, _, side = struct.unpack_from("<4i", raw)
            drawn += (font, side) == (9, 2) and math.dist(struct.unpack_from("<4f", raw, 16)[1:], LINE_COLOUR) < 0.02
    looks = sum(lines.values())
    probe.said([("subtitles", "the profiles' setting at %s: %s" % (" and ".join(map(str, asked)), "shown" if wanted else "not shown"),
                 "%d lines spoken, drawn in %d of %d looks" % (len(lines), drawn, looks),
                 bool(lines) and (drawn > looks // 2 if wanted else drawn == 0))])


def campaign_steps(probe, asked):
    """{campaign plays N}: a level runs at difficulty N (0 to 3), and is remembered. {campaign skips}: A is pressed until
    the scene is left out: the level stands where it was before the scene, or another level runs. {campaign subtitles}: a
    scene's spoken lines are drawn, or not, as the profiles say. {campaign walk}: the player walks for a while. {campaign
    checkpoint}: the player walks through the level until its own script makes a save, or has made one since the opening
    scene was left out. {campaign saved}: waits until the time has gone on past the level's last save, or without one past
    its beginning, and remembers both. {campaign reverted}: the level stands at that save again. {campaign restarted}: it
    began again. {campaign resumed}: the level that was left goes on from what was kept."""
    what, _, which = asked.partition(" ")
    kept = probe.kept
    if what == "skips":
        # (A puts the level back to the save its script made as the scene began, and the script then leaves the scene out;
        # a level that is one scene gives way to the next, once that is copied: players_clear_storage_references's part on the skip, 0x163b60)
        began, least, most, quiet, ran = probe.tick, probe.tick, probe.now + 230, None, False

        def another():
            state = campaign_state(probe.mem, probe.at)
            return state is not None and state[0] != kept.get("map")

        def scene():
            raw = block(probe.mem, (word(probe.mem, probe.at(LINE)) or 0) + SCENE_AT, 1)
            return bool(raw and raw[0])
        while not another() and probe.now < most and (quiet is None or probe.now < quiet + 3):
            if scene():
                ran, quiet = True, None
                probe.pad_line("tap a-button")
            elif quiet is None:
                quiet = probe.now
            yield lambda at=probe.now: another() or probe.now > at + (2 if quiet is None else 0.2)
            least = min(least, probe.tick if probe.tick is not None else least)
        gone, state = another(), campaign_state(probe.mem, probe.at)
        kept["scene"] = (state[0], saved_at(state)) if state else None         # (the save {campaign checkpoint} counts from)
        probe.said([("the opening scene", "A goes past it", "asked from tick %s; %s, at tick %s" % (
            began, "another level runs" if gone else "no scene ran" if not ran else "the scene still runs" if quiet is None
            else "the same level goes on without it", probe.tick), gone or ran and quiet is not None and least < began)])
        return
    if what == "subtitles":
        yield from subtitles(probe)
        return
    state = campaign_state(probe.mem, probe.at)
    if what == "checkpoint":
        first, most, scene = saved_at(state) if state else 0, probe.now + 220, kept.pop("scene", None)
        if state and scene and scene[0] == state[0]:
            first = scene[1]                    # (the level may have made its save since its opening scene)
        kept.update(map=state and state[0], difficulty=state and state[1])

        def made():
            now = campaign_state(probe.mem, probe.at)
            return now is not None and probe.tick is not None and now[2] and now[3] != first and now[3] <= probe.tick
        yield from explores(probe, made, most)
        state = campaign_state(probe.mem, probe.at)
        if state is None:
            probe.said([("a checkpoint", "the level saves by itself", "no level runs", False)])
            return
        kept.update(map=state[0], difficulty=state[1], save=saved_at(state), tick=probe.tick, saved=state[2])
        kept["left"] = dict(kept)
        probe.said([("a checkpoint", "the level saves by itself", "a save at tick %d, before it %s" % (
            state[3], "one at %d" % first if first else "none") if made() else "none in %.0f s" % (220 - (most - probe.now)), made())])
        return
    if what in ("plays", "saved", "walk"):
        most = probe.now + 200
        yield lambda: campaign_state(probe.mem, probe.at) is not None and probe.tick is not None or probe.now > most
        if what == "walk":
            axes, _ = feet(probe)
            probe.pad_line("stick %s 0 1" % axes["ahead"][0])
            yield probe.ticks(60)
            probe.pad_line("stick %s 0 0" % axes["ahead"][0])
            yield probe.ticks(5)
        if what == "saved":
            # (game_state_write_next_copy made one, or the level is without one: then what counts is its beginning)
            yield lambda: probe.tick > saved_at(campaign_state(probe.mem, probe.at)) + 150 or probe.now > most
        state = campaign_state(probe.mem, probe.at)
        kept.update(map=state[0], difficulty=state[1], save=saved_at(state), tick=probe.tick, saved=state[2])
        if what != "plays":
            kept["left"] = dict(kept)
        if what == "plays":
            probe.said([("difficulty", which, str(state[1]), str(state[1]) == which)])
        elif what == "saved":
            probe.said([("the time", "five seconds past the last save", "tick %d, %s" % (
                probe.tick, "a save at %d" % state[3] if state[2] else "no save yet in this level"), probe.tick > saved_at(state) + 150)])
        else:
            probe.said([("a walk", "the time goes on", "tick %d" % probe.tick, True)])
        return
    yield lambda: probe.tick is not None and campaign_state(probe.mem, probe.at) is not None
    state = campaign_state(probe.mem, probe.at)
    if what == "resumed":           # (another game may have been played since)
        kept = kept.get("left", kept)
    same = state[0] == kept.get("map") and state[1] == kept.get("difficulty")
    shows = "tick %d, %s, %s level and difficulty; before it tick %s and %s" % (
        probe.tick, "a save at %d" % state[3] if state[2] else "no save", "the same" if same else "ANOTHER", kept.get("tick"),
        "a save at %s" % kept.get("save") if kept.get("saved") else "no save")
    # (game_state_restore_last_save begins a level without a save again; game_state_save_to_profile keeps the save, or without one the moment of
    # the pause, some ticks after the look that asked for it, and game_state_load_from_profile makes a save as it loads that)
    room, slack = 30 * TICKS, 3 * TICKS
    back = kept.get("save", 0) if kept.get("saved") else kept.get("tick", 0) if what == "resumed" else 0
    wants = {"reverted": "the level as its last save has it" if kept.get("saved") else "no save yet: the level from its beginning",
             "resumed": "the level as its last save has it" if kept.get("saved") else "no save yet: the level as it was left",
             "restarted": "the level from its beginning"}[what]
    right = {"reverted": lambda: back <= probe.tick < back + room and (not kept.get("saved") or state[3] == back),
             "resumed": lambda: state[2] and back <= state[3] <= back + (0 if kept.get("saved") else slack) and
             state[3] <= probe.tick < state[3] + room,
             "restarted": lambda: probe.tick < room}[what]
    probe.said([(what, wants, shows, same and right())])
