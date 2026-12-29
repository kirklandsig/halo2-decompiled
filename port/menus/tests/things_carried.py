"""Test the runner's steps for flags, bombs and balls on simulated levels.
Start with MadeUpField for the rules of flag captures, bomb planting and overtime.
The tests also check marker visibility and carrier settings. They compare the
memory layouts and rules the runner uses with the game's source."""
import itertools
import math
import os
import re
import struct
import types

from measures.bombs import NOTHING_READ_YET, arm_bomb, charge_bomb
from measures.carrying import (
    BASE_SIDES, CARRIER_SPEEDS, EXTRA_SECONDS, EXTRA_SETTING, IN_THE_OPEN, MARKERS, MARKER_SIZE, REACH, RETURN_SETTING,
    drop_thing, let_fall, may_take, nearest_goal, outlast_round, pick_up, step_aside)
from measures.flags import bring_home, lying_about, send_home
from measures.game import (
    ARMED, ASSAULT, BASES, BOUNDS_APART, CARRIERS, CHARGE_AT, CLOCK, CTF, FLAG_AWAY, FLAG_SECONDS, FLAG_STATE,
    GOALS_AT, GOAL_BOUNDS, NEAR_RULES, NEUTRAL, ODDBALL, OWN_AT, PLANTED, PLAYER_LOCAL, PLAYER_PAD,
    REQUESTED_ROUND_STATE, SCORES, SCORE_SIZE, THINGS, THING_SIZE, UNIT_CAMOUFLAGE, UNIT_PLACE, Carried,
    read_game, slot_state)
from measures.layout import ENGINE, MAP_GLOBALS, SCENARIO, TICKS
from measures.markers import (
    DRAWS_FOR, DRAWS_MOST, MARKS, MARK_HEIGHT, STACK_READ, marker_due, stack_ends, watch_markers)
from measures.probe import Probe
from measures.variant import FIELDS, OFFERED, VARIANT_AT
from measures.words import measurement_faults
from runner.gamepads import BUTTONS
from runner.source_numbers import source_in_numbers
import source_tree
from tests.common import bit_place, check, field_places, hold_places, place_read, read_source, replaced
from tests.made_up import (
    ROUND_ACTIVE, ROUND_FINISHED, ROUND_FORMAT, TIME_LIMIT, PlayedGame, advance_steps, walking_sticks)

# the source of the rules of flags and bombs
CARRYING = "ctf_assault.cpp"


def failed_measurement_names(results):
    """Return the names before the first comma in the failure messages, in report order."""
    return [message.partition(",")[0] for message in measurement_faults(results)]


@check
def a_flag_that_lies_about_goes_home_by_its_settings():
    """{game drops N} and {game returns N}: a made-up flag that a touch sends home, or that waits for its time, and ones
    that do not keep to the settings. The first player, of the flag's side, walks to it in one game and carries it
    and lets it fall in another."""
    FLAG, MINE = 0x10001, 0
    where = {}

    class Level:
        def __init__(self, probe):
            pass

        def carried(self, unit):
            return Carried(1.0, 0.0, [0, 0], [], (where["me"], 0.0, 0.0))

        def position_of(self, index):
            return (where["flag"], 0.0, 0.0)

        def object(self, index):
            return 0x7800

    def line(text, pad=None):
        words = text.split()
        if words[:2] == ["stick", "left"]:
            where["ahead"] = float(words[3])
        where["tap"] = where["tap"] or words[0] == "tap" and words[1] == BUTTONS[7]

    def play(steps, probe, game, touch, seconds, carried, holds=False):
        """Run the step and return the names of failed measurements and the full results.
        TOUCH lets a player on the flag's side send it home by touching it. The countdown starts
        at SECONDS and falls by one on the last tick of each game second while the flag lies away
        from home. The flag goes home at zero. CARRIED starts the player with the flag.
        If HOLDS is true, the player keeps the flag even when told to drop it."""
        wait, left, away = lambda: True, seconds, True
        for tick in range(6000):
            probe.tick = game.tick = tick
            probe.now = tick / TICKS
            where["me"] += where["ahead"] * 0.075
            game.put(0x7800 + UNIT_PLACE, "<3f", where["me"], 0.0, 0.0)
            if carried:
                where["flag"] = where["me"]
            if where["tap"] and carried and not holds:
                carried, where["fell"] = False, where["me"]
            if away and not carried and (tick + 1) % TICKS == 0:
                left -= 1
            if away and (left <= 0 or touch and abs(where["me"] - where["flag"]) < 1):
                away = False
            at = game.ENGINE + OWN_AT
            game.put(at + FLAG_STATE + MINE, "<B", int(away))
            game.put(at + FLAG_SECONDS + 2 * MINE, "<h", left if away and not carried else -1)
            game.put(game.ENGINE + THINGS, "<I", 1)
            game.put(game.ENGINE + THINGS + 4, "<ih2xii", FLAG, MINE, 0, 0 if carried else -1)
            wait = advance_steps(steps, wait)
            if wait is None:
                break
        return failed_measurement_names(probe.results), probe.results
    with replaced(Level=Level, feet=walking_sticks):
        for drop, settings, return_seconds, touch, holds, wrong in (
                (False, {0x34: 1, 0x36: 60}, 60, True, False, []), (False, {0x34: 0, 0x36: 30}, 30, False, False, []),
                (False, {0x34: 1, 0x36: 60}, 60, False, False, ["a touch of its own side"]),
                (False, {0x34: 0, 0x36: 60}, 60, True, False, ["a touch of its own side", "its way home"]),
                (True, {0x34: 0, 0x36: 30}, 30, False, False, []),
                (True, {0x34: 0, 0x36: 30}, 50, False, False, ["its way home"]),
                (True, {0x34: 0, 0x36: 30}, 30, False, True, ["the flag", "its way home", "the player"])):
            game = PlayedGame(CTF, settings, teams=[MINE, 1])
            probe = Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line = game, line
            probe.control = lambda pad=None: (1, 0.0, 0.0)
            where.update(me=0.1 if drop else -8.0, flag=0.0, ahead=0.0, tap=False)
            step = drop_thing(probe, 6) if drop else send_home(probe, 4)
            found, results = play(step, probe, game, touch, return_seconds, drop, holds)
            assert results and found == wrong, (drop, settings, return_seconds, touch, holds, results)
            assert not drop or holds or where["fell"] - 0.1 >= IN_THE_OPEN, where


@check
def a_flags_time_and_the_button_that_drops_it_are_the_sources():
    """The steps read a fallen flag's seconds, and the setting they begin with, where the game's rules have them. The
    button that they press to let a flag fall is the one that the game drops it by."""
    code, lies_for = source_in_numbers(CARRYING), VARIANT_AT + FIELDS[0x36][1]
    seconds, setting = re.search(r"(\w+->\w+)\[slot\] = (ctf_options\(\)->\w+);", code).groups()
    assert (place_read(CARRYING, seconds, "s_ctf_assault_state") == FLAG_SECONDS
            and place_read(CARRYING, setting, "s_ctf_options") == lies_for), (seconds, setting)
    ceiling = re.search(r"dword countdown_ceiling_seconds = (ctf_options\(\)->\w+);", code).group(1)
    assert place_read(CARRYING, ceiling, "s_ctf_options") == lies_for
    assert re.search(r"->cannot_be_stowed\)\)\s*\{[^}]*if \(action->buttons & %d\)\s*"
                     r"player_drop_hand_weapon\(player_index, true\);" % 0x4010000,
                     source_in_numbers("player_lifecycle.cpp"))
    assert re.search(r"SET_FLAG\(\w+->action_buttons, 16,\s*\w+\[7\] != 0\);",
                     source_in_numbers("player_control_gamepad_input.cpp"))


class MadeUpField:
    """Simulate a flat level for steps that carry a flag or a bomb. The runner's sticks move and turn the players.
    Each tick applies some rules of c_ctf_assault_engine (ctf_carrier_scoring.cpp, ctf_assault.cpp).
    WRONG names the faults to simulate. Side 0 has its base at -20 and side 1 at 20.
    Each side's flag or bomb is [place, carrier]. PLAYERS gives each player's starting position.
    HAS maps each carrier's player number to the side that owns the flag or bomb."""

    WALK, FUSE, PLANTS, PICKUP_RANGE = 0.09, 3, 1.0, 2.0
    ZONE = 2.0      # the radius within which a carrier arms its bomb at a goal
    BODY = 0.0      # how near the middles of two players can come to each other
    STANDS = ()     # the players who cannot be moved from their place
    TIMER_INTERVAL = int(TICKS)   # Ticks between updates of a dropped flag or planted bomb.
    OVERTIME_TICKS = int(EXTRA_SECONDS * TICKS)

    def __init__(self, engine, variant, players, has, wrong=()):
        self.engine, self.settings, self.wrong = engine, {ROUND_FORMAT: 0, TIME_LIMIT: 60}, set(wrong)
        self.settings.update(variant)
        self.game = PlayedGame(engine, self.settings, players=len(players), teams=list(range(len(players))))
        self.at, self.yaw = [list(p) for p in players], [0.0 for _ in players]
        self.sticks = [{"left": (0.0, 0.0), "right": (0.0, 0.0)} for _ in players]
        self.homes = {0: (-20.0, 0.0), 1: (20.0, 0.0)}
        self.things = dict((side, [list(self.homes[side]), None]) for side in self.homes)
        for player, side in has.items():
            self.things[side][1] = player
        self.away = dict((s, t[1] is not None) for s, t in self.things.items())
        self.left, self.charge = {0: -1, 1: -1}, {0: -1, 1: -1}
        self.state, self.score, self.over, self.extra = {0: 0, 1: 0}, [0] * len(players), None, 0
        self.game.names.update({SCENARIO: 0x110})
        game = self.game
        game.put(0x110, "<I", 0x7000)
        game.put(0x7000 + MARKERS, "<I", 0x7200)
        for base in range(BASES):
            game.put(game.ENGINE + BASE_SIDES + 2 * base, "<h", base if base in self.homes else -1)
            for at in GOALS_AT:
                game.put(game.ENGINE + OWN_AT + at + 2 * base, "<h", -1)
        for side, (x, y) in self.homes.items():
            game.put(game.ENGINE + OWN_AT + GOALS_AT[0] + 2 * side, "<h", side)
            game.put(0x7200 + side * MARKER_SIZE, "<3f", x, y, 0.0)
            game.put(game.ENGINE + OWN_AT + GOAL_BOUNDS + 12 * side, "<3f", self.ZONE, 0.1, 0.9)
        self.probe = Probe(None, game.names.get, lambda mem: None)
        self.probe.mem, self.probe.pad_line, self.probe.control = game, self.line, lambda pad=None: (
            1, self.yaw[self.probe.pad if pad is None else pad], 0.0)
        game.put(0x200 + NEAR_RULES, "<I", 0xa00)
        game.put(0xa00 + REACH, "<f", self.PICKUP_RANGE)
        self.rules, self.mem = 0x200, game

    def line(self, text, pad=None):
        words, pad = text.split(), self.probe.pad if pad is None else pad
        if words[0] == "stick":
            self.sticks[pad][words[1]] = (float(words[2]), float(words[3]))
        elif words == ["tap", BUTTONS[7]]:
            for side, thing in self.things.items():
                if thing[1] == pad:
                    thing[1] = None
                    self.left[side] = self.settings[RETURN_SETTING[self.engine]]
                    if self.engine == ASSAULT and bool(self.settings.get(0x61)) == ("reverse_charge_rule" in self.wrong):
                        self.charge[side] = -1

    def carried(self, unit):
        x, y = self.at[unit - self.game.FIRST_UNIT]
        return Carried(1.0, 0.0, [0, 0], [], (x, y, 0.0))

    def position_of(self, index):
        x, y = self.things[index - 0x100][0]
        return x, y, 0.0

    def object(self, index):
        return 0x7c00 + (index - self.game.FIRST_UNIT) * 0x40

    def home(self, side):
        self.things[side][:] = [list(self.homes[side]), None]
        self.away[side], self.left[side], self.charge[side], self.state[side] = False, -1, -1, 0

    def can_pick_up(self, side):
        """Return whether a nearby player can take this side's bomb or steal this side's flag."""
        place = self.things[side][0]
        for player, at in enumerate(self.at):
            eligible = player == side if self.engine == ASSAULT else player != side
            if eligible and math.dist(at, place) < self.PICKUP_RANGE:
                return True
        return False

    def advance_objectives(self, tick):
        """Move carried objectives, count down dropped ones and award points for captures and explosions."""
        for side, thing in self.things.items():
            who = thing[1]
            if who is not None:
                thing[0], self.away[side], self.left[side] = list(self.at[who]), True, -1
                other = 1 - who
                if self.engine == ASSAULT and not self.state[side] & ARMED:
                    if math.dist(self.at[who], self.homes[other]) < self.ZONE:
                        self.charge[side] += 1
                        if self.charge[side] == (self.settings[0x3f] + 2 * ("slow" in self.wrong)) * TICKS:
                            self.state[side] |= ARMED
                    else:
                        self.charge[side] = max(self.charge[side] - 3, -1)
                elif (self.engine == ASSAULT and math.dist(self.at[who], self.homes[other]) < self.PLANTS
                      and "never" not in self.wrong):
                    self.planter, thing[:], self.left[side] = who, [list(self.homes[other]), None], self.FUSE
                    self.state[side] |= PLANTED
                elif (self.engine == CTF and math.dist(self.at[who], self.homes[who]) < 1.0
                      and "never" not in self.wrong
                      and (not self.settings[0x35] or not self.away[who] or "allow_capture_while_away" in self.wrong)):
                    self.score[who] += 1
                    self.home(side)
            elif self.away[side] and tick % self.TIMER_INTERVAL == 0:
                if self.state[side] & PLANTED or not self.can_pick_up(side):
                    self.left[side] -= 1
                if self.left[side] <= 0:
                    if self.state[side] & PLANTED:
                        self.score[self.planter] += 1
                    self.home(side)

    def update_round_clock(self, tick):
        """A carrier, a player within pickup range even at home, or a planted bomb can sustain overtime."""
        eligible = any(carrier is not None or self.can_pick_up(side)
                       or self.engine == ASSAULT and self.state[side] & PLANTED
                       for side, (_, carrier) in self.things.items())
        left = max(self.settings[TIME_LIMIT] * int(TICKS) - tick, 0)
        if left <= self.OVERTIME_TICKS:
            on = bool(self.settings.get(EXTRA_SETTING[self.engine])) != ("time" in self.wrong)
            if not on:
                self.extra = 0
            elif eligible:
                self.extra = self.OVERTIME_TICKS
            else:
                self.extra -= 1
            left = max(left, self.extra)
        if left <= 0:
            self.over = tick
        self.game.put(self.game.ENGINE + CLOCK, "<h", left // int(TICKS))

    def write_readings(self):
        """Write this tick's round state, objectives, scores and player positions into the simulated game's memory."""
        put, at = self.game.put, self.game.ENGINE
        put(at + REQUESTED_ROUND_STATE, "<i", ROUND_ACTIVE if self.over is None else ROUND_FINISHED)
        put(at + THINGS, "<I", len(self.things))
        for n, (side, (_, who)) in enumerate(sorted(self.things.items())):
            put(at + THINGS + 4 + n * THING_SIZE, "<ih2xii", 0x100 + side, side, 0, -1 if who is None else who)
            away = FLAG_AWAY if self.away[side] else 0
            put(at + OWN_AT + FLAG_STATE + side, "<B", self.state[side] | away)
            put(at + OWN_AT + FLAG_SECONDS + 2 * side, "<h", self.left[side])
            put(at + OWN_AT + CHARGE_AT + 2 * side, "<h", self.charge[side])
        for i, points in enumerate(self.score):
            put(at + SCORES + i * SCORE_SIZE, "<h", points)
            put(self.object(self.game.FIRST_UNIT + i) + UNIT_PLACE, "<3f", self.at[i][0], self.at[i][1], 0.0)

    def tick(self, tick):
        """Move the players, apply the rules of an active round and publish the readings for this tick."""
        for i, sticks in enumerate(self.sticks):
            self.yaw[i] -= math.radians(sticks["right"][0] * 8)
            step = sticks["left"][1] * self.WALK
            to = [self.at[i][0] + step * math.cos(self.yaw[i]), self.at[i][1] + step * math.sin(self.yaw[i])]
            if i in self.STANDS:
                continue
            for other in self.at[:i] + self.at[i + 1:]:     # (one player slides round another)
                apart = math.dist(to, other)
                if 0 < apart < self.BODY:
                    to = [b + (a - b) * self.BODY / apart for a, b in zip(to, other)]
            self.at[i] = to
        if self.over is None:
            self.advance_objectives(tick)
            self.update_round_clock(tick)
        self.write_readings()

    def play(self, step, asked, pad=0, begins=0, ticks=5400):
        """The names of the step's failed verdicts, and all its verdicts."""
        self.probe.pad = pad
        steps, wait, said = step(self.probe, asked), lambda: True, len(self.probe.results)
        with replaced(Level=lambda probe: self, feet=walking_sticks):
            for tick in range(begins, begins + ticks):
                self.probe.tick = self.game.tick = tick
                self.probe.now = tick / TICKS
                self.tick(tick)
                wait = advance_steps(steps, wait)
                if wait is None:
                    break
        got = [v for r in self.probe.results[said:] for v in r["said"]]
        assert got, "the step said nothing by tick %d" % tick
        return [what for what, _, _, right in got if not right], got


@check
def the_nearest_goal_uses_all_three_coordinates():
    """Check that the nearest goal uses three-dimensional distance.
    When two goals are equally far away, the first one in the list wins."""
    high = ((0, 0, 3), 2, 1, 1)
    left = ((-1, 0, 0), 1, 1, 1)
    right = ((1, 0, 0), 2, 1, 1)
    assert nearest_goal([high, left, right], (0, 0, 0)) == left
    assert nearest_goal([left, right, high], (0, 0, 2.5)) == high


@check
def a_player_returns_its_own_flag_or_an_opposing_bomb():
    """A player can send home their own team's flag and the other team's bomb. One that somebody carries and one that
    nobody owns do not count, even when they come first in the list."""
    got = {"objectives": [(1, 0, 2), (2, NEUTRAL, -1)]}
    assert lying_about(got, 0, CTF) == (-1, 0)
    got["objectives"] += [(3, 1, -1), (4, 0, -1)]
    assert lying_about(got, 0, CTF) == (4, 0)
    assert lying_about(got, 0, ASSAULT) == (3, 1)


@check
def both_flag_readings_keep_the_signed_countdown():
    """Check that both readings keep the signed countdown.
    The game summary keeps only the away bit of the state. The slot keeps all state bits and the charge."""
    field = MadeUpField(ASSAULT, {}, [(0, 0), (10, 0)], {0: 0})
    field.state[0], field.state[1] = ARMED, PLANTED
    field.charge[0], field.left[1] = 90, 3
    field.write_readings()
    assert read_game(field.game, field.game.names.get)["flags"][:2] == [(True, -1), (False, 3)]
    assert slot_state(field.probe, 0) == (FLAG_AWAY | ARMED, -1, 90)
    assert slot_state(field.probe, 1) == (PLANTED, 3, -1)
    assert slot_state(field.probe, BASES) == (0, -1, -1)


@check
def a_pickup_can_arrive_while_the_player_is_unreadable():
    """A pickup counts although the player's position cannot be read. Each wait for the flag is ten ticks long; once the
    player has it, the next wait is the second that they are to keep it."""
    field = MadeUpField(CTF, {}, [(0, 0), (10, 0)], {})
    field.carried = lambda unit: None
    probe = field.probe
    probe.pad, probe.now, probe.tick = 0, 0, 0
    field.write_readings()
    with replaced(Level=lambda probe: field, feet=walking_sticks):
        steps = pick_up(probe, 1)
        waiting = next(steps)
        probe.tick = 9
        assert not waiting()
        probe.tick = 10
        assert waiting()
        field.things[1][1] = 0
        field.write_readings()
        holding = next(steps)
        probe.tick += 10
        assert not holding()
        probe.tick = 10 + TICKS
        assert holding()


@check
def a_carrier_remembers_an_absent_flag_only_near_the_goal():
    """A flag away for one reading bars a point only if the carrier stays at the goal."""
    for distance, faults in ((0, []), (1, ["the point"])):
        field = MadeUpField(CTF, {0x35: 1}, [(-20, 0), (10, 0)], {0: 1})

        def show_flag(tick):
            field.away[0] = tick == 1
            field.at[0][0] = -20 + distance if tick == 4 else -20
            field.write_readings()

        field.tick = show_flag
        found, got = field.play(bring_home, 1, begins=1)
        assert found == faults, got


@check
def a_carrier_scores_by_where_its_own_flag_is():
    """{game scores N}: a made-up carrier that comes to its own goal with its own flag at home or away, by setting 0x35,
    and games that give a point where none is due, or none where one is. Another player of this screen who stands on the
    goal steps aside."""
    for on, own_away, wrong, wants in ((1, False, (), []), (1, True, (), []), (0, True, (), []), (0, False, (), []),
                                       (1, True, ("allow_capture_while_away",), ["the point"]),
                                       (0, True, ("never",), ["the point"]),
                                       (1, False, ("never",), ["the point"])):
        field = MadeUpField(CTF, {0x35: on, 0x32: 0, 0x36: 60, TIME_LIMIT: 600}, [(15.0, 3.0), (-20.0, 0.3)],
                            {0: 1, 1: 0} if own_away else {0: 1}, wrong)
        found, got = field.play(bring_home, 4)
        assert found == wants, (on, own_away, wrong, got)
    assert re.search(r"if \(\(g_current_game->engine_flags & %d\) &&\s+\S+->team_mode != 1 &&\s+"
                     r"\S+->team_mode != 2 &&\s+\S+->engine_index != %d\)" % (1 << FIELDS[0x35][2], ASSAULT),
                     source_in_numbers("ctf_carrier_scoring.cpp"))
    assert "CHECK_OFFSET(s_current_game, team_mode, 0x240);" in read_source("globals.h")
    assert [FIELDS[n] for n in (0x35, 0x32, 0x3f)] == [("bit", 0xf0, 3), ("long", 0x240 - VARIANT_AT),
                                                       ("word", 0x244 - VARIANT_AT)]


@check
def only_the_other_local_players_controller_moves_aside():
    field = MadeUpField(ASSAULT, {}, [(1, 0), (1, 0), (1, 0)], {0: 0})
    game, probe, walkers = field.game, field.probe, {}
    for i, pad in enumerate((1, 0, -1)):
        game.put(game.player(i) + PLAYER_PAD, "<i", pad)
    game.put(game.player(2) + PLAYER_LOCAL, "<h", -1)
    probe.pad, probe.tick = 1, 0
    with replaced(Level=lambda probe: field, feet=walking_sticks):
        step_aside(probe, read_game(game, game.names.get), 0, (0, 0, 0), walkers)
    assert list(walkers) == [0] and walkers[0].pad == 0, walkers
    assert field.sticks[0]["left"] != (0, 0) and field.sticks[1]["left"] == (0, 0)


@check
def a_bomb_step_reports_a_missing_game_or_carrier_before_walking():
    for missing in ("game", "player", "bomb"):
        field = MadeUpField(ASSAULT, {}, [(0, 0), (10, 0)], {} if missing == "bomb" else {0: 0})
        field.write_readings()
        if missing == "game":
            field.game.put(field.game.names[ENGINE], "<I", 0)
        elif missing == "player":
            field.game.put(field.game.player(0), "<h", 0)
        with replaced(feet=walking_sticks):
            assert list(arm_bomb(field.probe, 1, "gone off")) == []
        verdict, = field.probe.results[0]["said"]
        assert verdict[2:] == ["no " + missing, False], verdict


@check
def a_bomb_approach_or_drop_stops_without_the_game_or_carrier():
    """Check that both steps stop without success if the first reading lacks the game or carrier."""
    field = MadeUpField(ASSAULT, {}, [(0, 0), (10, 0)], {0: 0})
    field.write_readings()
    got = read_game(field.game, field.game.names.get)
    del got["players"][0]
    stopped = []
    walker = types.SimpleNamespace(stop=lambda: stopped.append(True))
    for reading in (None, got):
        with replaced(read_game=lambda mem, address: reading, feet=walking_sticks):
            for steps, expected in ((charge_bomb(field.probe, walker, 0, 0, 30), NOTHING_READ_YET),
                                    (let_fall(field.probe, walker, 0, 0x100, 0, 5), (False, None, 0.0))):
                stopped.clear()
                try:
                    next(steps)
                except StopIteration as end:
                    assert end.value == expected and stopped, (end.value, stopped)
                else:
                    raise AssertionError("the step continued without a game or carrier")


@check
def a_bomb_step_stops_if_the_carrier_leaves_after_charging():
    """Check that the step stops when the bomb still names a carrier whose player record is gone."""
    def charged(probe, walker, me, side, most):
        field.game.put(field.game.player(me), "<h", 0)
        field.state[side] = ARMED
        field.write_readings()
        yield from ()
        return probe.tick, 0, (0.0, 0.0), 0.0

    with replaced(charge_bomb=charged):
        for ends in ("falls", "planted"):
            field = MadeUpField(ASSAULT, {}, [(0, 0), (10, 0)], {0: 0})
            found, got = field.play(lambda probe, n: arm_bomb(probe, n, ends), 1)
            assert "the bomb" in found and field.probe.tick == 0, got


@check
def a_bomb_is_armed_and_let_fall_by_its_settings():
    """{game arms N}, {game plants N} and {game primes N}: a made-up bomb that is armed in its setting's seconds,
    planted and gone off, or let fall with its charge or without it; and ones that take longer, are never planted, have
    too short a fuse, or reverse the rule for keeping a charge."""
    def bomb_variant(keep_charge):
        """Allow five seconds to arm the bomb and sixty for its return after a drop."""
        return {0x3f: 5, 0x3d: 60, 0x61: keep_charge}

    def bomb_field(settings, other_player=(30.0, 9.0), wrong=()):
        """A made-up level whose first player carries their side's bomb, a little over eight units from the other side's goal."""
        return MadeUpField(ASSAULT, settings, [(12.0, 2.0), other_player], {0: 0}, wrong)

    for ends, asked, variant, wrong, wants in (
            ("gone off", 1, bomb_variant(0), (), []),
            ("gone off", 1, bomb_variant(0), ("slow",), ["arming it"]),
            ("gone off", 1, bomb_variant(0), ("never",), ["the bomb", "the point"]),
            ("planted", 3, bomb_variant(0), (), []),
            ("planted", 4, bomb_variant(0), (), ["the bomb"]),
            ("planted", 3, bomb_variant(0), ("never",), ["the bomb"]),
            ("falls", 2, bomb_variant(1), (), []), ("falls", 2, bomb_variant(0), (), []),
            ("falls", 2, bomb_variant(1), ("reverse_charge_rule",), ["its charge"]),
            ("falls", 2, bomb_variant(0), ("reverse_charge_rule",), ["its charge"])):
        field = bomb_field(variant, wrong=wrong)
        field.settings[TIME_LIMIT] = 600  # Extend the simulated clock after the game has recorded the variant.
        found, got = field.play(lambda probe, n: arm_bomb(probe, n, ends), asked)
        assert found == wants, (ends, variant, wrong, got)
        # (the next steps have the bomb before them, and not one that is gone)
        assert field.away[0] == (ends != "gone off" or "never" in wrong), got
    # (planted and gone before the next look: its point tells it, and a bomb that only went home has none)
    long_round = {**bomb_variant(0), TIME_LIMIT: 600}
    for wants in ([], ["the bomb", "the point"]):
        field = bomb_field(long_round)
        field.FUSE, field.PLANTS, home = 0, 1.6, field.home
        if wants:
            field.home = lambda side: (field.score.__setitem__(0, 0), home(side))
        field.TIMER_INTERVAL = 1
        found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
        assert found == wants, (wants, got)
    # (the other player stands on the goal, and gets out of the way)
    field = bomb_field(long_round, other_player=(20.1, 0.0))
    found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
    assert found == [] and math.dist(field.at[1], field.homes[1]) > 2, (got, field.at)
    # (another player stands on the goal and cannot be moved: the carrier arms the bomb beside that player, at the edge
    # of a small zone)
    class HeldGoal(MadeUpField):
        ZONE, BODY, STANDS = 0.5, 0.4, (1,)
    field = HeldGoal(ASSAULT, long_round, [(12.0, 2.0), (20.0, 0.0)], {0: 0})
    found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
    assert found == [] and field.probe.tick < 600, (got, field.probe.tick)
    # (planted in the tick after it is armed, between two looks)
    field = bomb_field(long_round)
    field.PLANTS = 1.6
    found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
    assert found == [], got
    # (a goal on the floor above: the table says how near the carrier came, and that it was under it)
    field = bomb_field(long_round)
    field.homes[1] = (60.0, 60.0)
    with replaced(goals=lambda *asked: [((20.0, 0.0, 3.0), 1.5, 0.5, 0.5)], WALK_MOST=120.0):
        found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
    assert found == ["the bomb"] and got[0][2].endswith(" from it at the nearest, 3.0 below it; at the end 3.0 below it"), got
    assert [FIELDS[n] for n in (0x61, 0x5c, 0x3d)] == [("bit", 0xf0, 5), ("bit", 0xf0, 2), ("long", 0xf4)]
    charge = re.search(r"else if \(!\(ctf_options\(\)->engine_flags\.flags & %d\)\)\s*(\w+->\w+)\[slot\] = -1;" %
                       (1 << FIELDS[0x61][2]), source_in_numbers(CARRYING))
    assert charge and place_read(CARRYING, charge.group(1), "s_ctf_assault_state") == CHARGE_AT


@check
def a_bomb_that_lies_about_ignores_the_other_sides_touch():
    """{game returns N} for a bomb: the other side's player comes to it, but it waits for its time even when setting
    0x5c calls for it to go home at once."""
    for touch, wants in ((0, []), (1, ["a touch of the other side"])):
        field = MadeUpField(ASSAULT, {0x3f: 5, 0x3d: 20, 0x5c: touch, 0x61: 0, TIME_LIMIT: 600},
                            [(-9.0, 2.0), (12.0, 0.0)], {})
        field.things[0][0], field.away[0], field.left[0] = [5.0, 0.0], True, 20
        found, got = field.play(send_home, 4, pad=1)
        assert found == wants, (touch, got)
        assert got[1][1].startswith("setting 0x5c")


@check
def overtime_needs_no_carrier_at_home_or_after_planting():
    """At the time limit, only the eligible player at home or a planted bomb keeps the round going."""
    for engine, players, planted, extends in (
            (CTF, [(0, 0), (-20, 0)], False, True),
            (CTF, [(-20, 0), (0, 0)], False, False),
            (ASSAULT, [(-20, 0), (0, 0)], False, True),
            (ASSAULT, [(0, 0), (0, 0)], True, True),
            (ASSAULT, [(0, 0), (0, 0)], False, False)):
        field = MadeUpField(engine, {EXTRA_SETTING[engine]: 1}, players, {})
        if planted:
            field.things[0][0] = list(field.homes[1])
            field.away[0], field.state[0] = True, PLANTED
        field.update_round_clock(int(field.settings[TIME_LIMIT] * TICKS))
        assert (field.over is None) == extends, (engine, players, planted, field.over)


@check
def a_round_goes_on_while_somebody_has_a_flag():
    """Check that {game extends N} detects both missing and unwanted overtime.
    Setting 0x33 for flags or 0x3c for bombs enables overtime. The round continues while a player
    carries the flag or bomb or can pick it up. It ends five seconds after both conditions cease.
    With overtime off, the round ends when its time runs out. The faulty games reverse the setting."""
    for engine, setting in ((CTF, 0x33), (ASSAULT, 0x3c)):
        # Only the eligible side can keep the round alive, and the boundary itself is out of reach.
        field = MadeUpField(engine, {}, [(0.0, 0.0), (0.0, 0.0)], {})
        eligible = 1 if engine == CTF else 0
        field.things[0][0] = [0.0, 0.0]
        field.at[eligible] = [field.PICKUP_RANGE, 0.0]
        assert not field.can_pick_up(0), engine
        field.at[eligible][0] -= 0.01
        assert field.can_pick_up(0), engine
        for on, wrong, wants in ((1, (), []), (0, (), []), (1, ("time",), ["the round", "its clock"]),
                                 (0, ("time",), ["the round"])):
            field = MadeUpField(engine, {setting: on, TIME_LIMIT: 60, RETURN_SETTING[engine]: 60, 0x3f: 5, 0x61: 0, 0x35: 0},
                                [(0.0, 3.0), (0.0, 60.0)], {0: 1 if engine == CTF else 0}, wrong)
            field.probe.seen.games.append({})
            found, got = field.play(outlast_round, 8, begins=int(50 * TICKS))
            assert found == wants, (engine, on, wrong, got)
            if not wrong:
                # (the time runs on while the thing has fallen and the player still stands near it)
                extra = field.probe.seen.games[0]["extra"]
                assert abs(extra * TICKS + 60 * TICKS - field.over) <= 6 and (extra > 13.5 if on else extra == 0), (
                        extra, field.over)
    assert [FIELDS[n] for n in (0x33, 0x3c)] == [("bit", 0xf0, 1)] * 2
    assert ("->overtime_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * %d.0f);" % EXTRA_SECONDS
            in source_in_numbers(CARRYING))
    assert ("CHECK_OFFSET(s_map_item_constants, pickup_radius, 0x%x);" % REACH
            in read_source("multiplayer_starting_weapons.h"))


@check
def the_flag_and_bomb_table_is_where_the_source_keeps_it():
    """The offsets in the types' own table, under the console's layout of s_ctf_assault_state: the goals, their bounds, the
    seconds, the state and the charge; and the bits of the state."""
    text = read_source("ctf_assault_engine.h")
    hold_places(["ctf_assault_engine.h"], [
        ("offsetof(s_ctf_assault_state, first_goal_markers)", GOALS_AT[0]),
        ("offsetof(s_ctf_assault_state, second_goal_markers)", GOALS_AT[1]),
        ("offsetof(s_ctf_assault_state, bounds)", GOAL_BOUNDS),
        ("sizeof(*((s_ctf_assault_state *)0)->bounds)", BOUNDS_APART),
        ("offsetof(s_ctf_assault_state, seconds_left)", FLAG_SECONDS),
        ("offsetof(s_ctf_assault_state, flags)", FLAG_STATE),
        ("offsetof(s_ctf_assault_state, charge_ticks)", CHARGE_AT)])
    bits = re.findall(r"byte (\w+) : 1;", text[text.index("struct s_slot_flags"):])
    names = "is_away_from_home", "is_planted", "is_fully_charged"
    assert [1 << bits.index(name) for name in names] == [FLAG_AWAY, PLANTED, ARMED]


def check_marker_rules():
    """Check which team sees a marker for each game type, setting and carrier."""
    for engine, value, side, state, carrier, wants in (
            (CTF, 0, 0, 0, None, 0), (CTF, 1, 0, 0, None, 1),
            (CTF, 2, 0, FLAG_AWAY, 1, 1), (CTF, 2, 0, 0, None, 0),
            (CTF, 0, 0, FLAG_AWAY, None, 1), (CTF, 3, 0, FLAG_AWAY, None, 0),
            (CTF, 3, 1, 0, None, 1), (CTF, 3, 1, FLAG_AWAY, 0, 0),
            (CTF, 3, NEUTRAL, 0, None, 0), (CTF, 0, NEUTRAL, FLAG_AWAY, 1, 0),
            (CTF, 2, NEUTRAL, 0, 1, 1), (CTF, 0, NEUTRAL, 0, None, 1),
            (CTF, 1, NEUTRAL, FLAG_AWAY, 1, 1), (CTF, 1, NEUTRAL, FLAG_AWAY, 0, 0),
            (ASSAULT, 3, 0, 0, None, 1), (ASSAULT, 3, 1, 0, None, 0),
            (ASSAULT, 0, 1, FLAG_AWAY, 1, 1), (ASSAULT, 1, 1, FLAG_AWAY, 1, 0),
            (ASSAULT, 2, 1, FLAG_AWAY | ARMED, 1, 1), (ASSAULT, 2, NEUTRAL, 0, None, 1),
            (ASSAULT, 2, NEUTRAL, ARMED, 1, 1), (ASSAULT, 2, NEUTRAL, FLAG_AWAY, 1, 0),
            (ASSAULT, 3, NEUTRAL, 0, None, 0), (ASSAULT, 0, NEUTRAL, FLAG_AWAY, 1, 1),
            (ODDBALL, 0, 0, 0, None, 1),
            (ODDBALL, 0, 0, 0, 1, 1), (ODDBALL, 0, 0, 0, 0, 0), (ODDBALL, 1, 0, 0, 1, 0), (ODDBALL, 2, 0, 0, None, 0)):
        assert marker_due(engine, value, side, state, carrier, 0) == bool(wants), (engine, value, side, state, carrier)


def check_marker_readings():
    """Check {game marks N} on simulated stacks, including markers for a different player or object.
    A missing marker counts as evidence only after the runner finds the drawing thread.
    Check that the runner still takes enough samples when four seconds of game time pass
    between samples on a busy PC."""
    def record(thing, height, first=b"\1\0", user=1):
        return first + bytes(2) + struct.pack("<i3f3fi", 1, 4.0, 5.0, 6.0, height, 0.1, 0.0, thing) + struct.pack(
            "<4I", 3, 0x8001000 + DRAWS_MOST, 0x8001033, user)
    with replaced(stacks=lambda probe: [0x70000, 0x90000, 0xa0000],
                  time=types.SimpleNamespace(time=lambda: next(clock) * 0.05)):
        for engine, value, there, known, wants, tick_stride in (
                (CTF, 1, record(0x5001, 0.8), False, [], 120), (CTF, 0, b"", True, [], 120),
                (CTF, 1, record(0x5001, 0.8), False, [], 1), (CTF, 1, record(0x5002, 0.8), False, ["the marker"], 1),
                (CTF, 1, record(0x5001, 0.1), False, ["the marker"], 1),
                (CTF, 1, record(0x5001, 0.8, b"\0\0"), False, ["the marker"], 1), (CTF, 0, b"", True, [], 1),
                (CTF, 1, record(0x5001, 0.8, user=0), False, ["the marker"], 1),
                (CTF, 0, record(0x5001, 0.8, user=0), True, [], 1),
                (CTF, 0, b"", False, ["the marker"], 1), (CTF, 0, record(0x5001, 0.8), True, ["the marker"], 1),
                (ODDBALL, 0, record(0x5001, 0.1), False, [], 1), (ODDBALL, 2, b"", True, [], 1)):
            game = PlayedGame(engine, {MARKS[engine]: value}, players=1)
            game.put(game.player(0) + PLAYER_LOCAL, "<h", 1)
            game.put(game.ENGINE + THINGS, "<I", 1)
            game.put(game.ENGINE + THINGS + 4, "<ih2xii", 0x5001, 0, 0, -1)
            probe = Probe(None, dict(game.names, **{DRAWS_FOR: 0x8001000}).get, lambda mem: None)
            probe.mem, wait = game, lambda: True
            probe.kept.update({"marked in": [0x90000]} if known else {})
            stack, clock = bytearray(STACK_READ), itertools.count()
            stack[0x1000:0x1000 + len(there)] = there
            look, game.read = game.read, lambda size: bytes(stack) if game.at == 0x90000 - STACK_READ else look(size)
            steps = watch_markers(probe, 3)
            for tick in range(400):
                probe.tick, probe.now = tick * tick_stride, tick / TICKS
                wait = advance_steps(steps, wait)
                if wait is None:
                    break
            assert failed_measurement_names(probe.results) == wants, (
                engine, value, there, known, tick_stride, probe.results)
            assert probe.kept.get("marked in", [0x90000]) == [0x90000], probe.kept


def check_stack_discovery():
    """Find the system stack and a thread's stack, rejecting pages that only resemble thread records."""
    pages = {0x7ffd0000: bytearray(0x3000), 0x10000: bytearray(0x1000)}
    struct.pack_into("<4x2I12xI", pages[0x7ffd0000], 0x1000, 0x240000, 0x23c000, 0x7ffd1000)
    struct.pack_into("<4x2I12xI", pages[0x7ffd0000], 0x2000, 0x240000, 0x23c000, 0x7ffd1000)
    struct.pack_into("<4x2I12xI", pages[0x10000], 0, 0x340010, 0x33c000, 0x10000)
    lines = ["00010000-00011000 rw-p 00000000 00:00 0", "7ffd0000-7ffd3000 rw-p 00000000 00:00 0",
             "08048000-08049000 rw-p 00000000 08:01 5 /a/program", "20000000-30000000 rw-p 00000000 00:00 0",
             "ffc10000-ffc38000 rw-p 00000000 00:00 0 [stack]",
             "7ffe00000000-7ffe00021000 rw-p 00000000 00:00 0 [stack]"]
    assert stack_ends(lines, lambda at, size: bytes(pages[at][:size])) == [0x240000, 0xffc38000]


def check_marker_layout():
    """Check marker heights, field offsets and the call that draws each player's markers against the source."""
    code = source_in_numbers(CARRYING)
    built = code[code.index("bool ctf_build_objective_marker("):][:900]
    assert re.findall(r"hud_marker->base_height = ([\d.]+)f;", built) == ["%g" % MARK_HEIGHT[ASSAULT],
                                                                    "%g" % MARK_HEIGHT[CTF]]
    assert ("hud_marker->ignored_object_index = object_index;" in built
            and [FIELDS[n] for n in (0x3a, 0x43, 0x2f)] == [("long", 0x100)] * 2 + [("word", 0xfa)])
    places = field_places("hud_marker.h", "s_hud_marker", [
        "never_fades", "label_index", "base_height", "maximum_lift", "screen_height_offset", "ignored_object_index"])
    assert not places or list(places.values()) == [0, 4, 0x14, 0x18, 0x1c, 0x20], places
    calls = [name for name in map(os.path.basename, source_tree.sources()) if "->draw_player_hud(" in read_source(name)]
    code = " ".join(read_source(calls[0]).split())
    assert len(calls) == 1 and (
        "void %s(long user_index) { c_game_engine_interface *engine = game_engine_get(); "
        "if (engine && user_index != NONE) { engine->draw_player_hud(user_index); } }" %
        DRAWS_FOR) in code, calls


@check
def a_marker_is_found_where_its_setting_wants_one():
    """Check marker visibility, the runner's stack readings and the game's marker layout."""
    check_marker_rules()
    check_marker_readings()
    check_stack_discovery()
    check_marker_layout()


def check_carrier_settings():
    """Check carrier bonuses, speed settings and pickup eligibility against the game rules."""
    bits = {}
    for engines, name, own in (((CTF, ASSAULT), "ctf_assault", "c_ctf_assault_engine"),
                               ((ODDBALL,), "team_ball_scoring", "c_ball_possession_engine")):
        body = source_in_numbers("%s.cpp" % name).split("bool %s::player_has_bonus(" % own)[1].split("\n}")[0]
        bonus_rules = {int(kind): what for kind, what in re.findall(r"type == (\d)\)\s*result = ([^;]*);", body)}
        declared = CARRYING if name == "ctf_assault" else "globals.h"
        bits.update((e, tuple(bit_place(declared, *re.search(r"(\w+)\.(\w+)$", bonus_rules[kind]).groups())
                              for kind in (1, 3))) for e in engines)
        assert bonus_rules[2].endswith("== 0"), bonus_rules
    for engine, (speed, hides, harm, takes) in CARRIERS.items():
        assert (FIELDS[hides], FIELDS[takes]) == (("bit", 0xf0, bits[engine][0]),
                                                  ("bit", 0xf0, bits[engine][1])), engine
        assert {speed, hides, harm, takes} <= set(OFFERED[engine]), engine
    for name, way in (("game_engine_defaults", "c_ball_possession_engine::get_player_speed_multiplier("),
                      ("ctf_assault", "c_ctf_assault_engine::get_player_speed_multiplier(")):
        body = source_in_numbers("%s.cpp" % name).split(way)[1].split("\n}")[0]
        assert ([float(x) for x in re.findall(r"result = ([\d.]+)f;", body)] ==
                [1.0] + [CARRIER_SPEEDS[n] for n in (1, 2, 0)]), way
    for way, may in (((ODDBALL, -1, 0), True), ((CTF, 0, 0), False), ((CTF, 1, 0), True),
                     ((CTF, NEUTRAL, 0), True), ((ASSAULT, 0, 0), True), ((ASSAULT, 1, 0), False),
                     ((ASSAULT, NEUTRAL, 1), True)):
        assert may_take(*way) == may, way


def check_ball_pickup():
    """Check that the runner notices a lost ball or the wrong camouflage after pickup."""
    with replaced(feet=walking_sticks):
        for hides, hidden, keeps, wrong in (
                (1, 0.8, True, []), (0, 0.0, True, []), (1, 0.0, True, ["the carrier's camouflage"]),
                (0, 0.8, True, ["the carrier's camouflage"]), (0, 0.0, False, ["the carrier"])):
            game = PlayedGame(ODDBALL, {0x2b: 1, 0x64: hides})
            units, ball = (0x7000, 0x7400), 0x7800
            ball_number = game.FIRST_UNIT + len(units)
            game.names[MAP_GLOBALS] = 0x114
            game.install_unarmed_players(*units)
            game.install_objects((ball_number, ball))
            sticks, yaw = {"left": (0.0, 0.0), "right": (0.0, 0.0)}, 0.0

            def record_ball(unit=-1, player=-1):
                """Record the ball and its carrier, leaving both references empty when it lies on the ground."""
                game.put(game.ENGINE + THINGS, "<Iihxxii", 1, ball_number, -1, unit, player)

            game.put(ball + UNIT_PLACE, "<3f", 8.0, 1.0, 0.0)
            record_ball()
            at = [0.0, 0.0]
            probe = Probe(None, game.names.get, None)

            def line(text, pad=None):
                words = text.split()
                if words[0] == "stick":
                    sticks[words[1]] = tuple(x if abs(x) >= 0.3 else 0.0 for x in map(float, words[2:4]))
                elif words == ["down", BUTTONS[2]] and math.dist(at, (8.0, 1.0)) < 1.3:
                    record_ball(game.FIRST_UNIT, 0x710000)
                    game.put(units[0] + UNIT_CAMOUFLAGE, "<f", hidden)
                    probe.until_drop = probe.tick + 3 * TICKS
            probe.pad_line, probe.control = line, lambda pad=None: (1, yaw, 0.0, 0.0, 0.0, False)
            probe.until_drop = None
            tick = 0
            while not probe.done("game takes 5") and tick < 6000:
                tick += 1
                yaw -= math.radians(5) * sticks["right"][0]
                at = [at[0] + 0.07 * sticks["left"][1] * math.cos(yaw),
                      at[1] + 0.07 * sticks["left"][1] * math.sin(yaw)]
                game.put(units[0] + UNIT_PLACE, "<3f", at[0], at[1], 0.0)
                if not keeps and probe.until_drop and tick >= probe.until_drop:
                    record_ball()
                probe.look(game, tick, tick / TICKS)
            said = probe.results[-1]["said"]
            assert [v[0] for v in said if not v[3]] == wrong and said[0][3] and tick < 50 * TICKS, (
                    hides, hidden, keeps, said, tick)


@check
def who_carries_a_thing_is_held_to_the_types_settings():
    """The carriers' settings against the source (get_player_speed_multiplier and player_has_bonus), and
    {game takes N} on a made-up level: the player goes to the ball, picks it up and either keeps it or loses it."""
    check_carrier_settings()
    check_ball_pickup()
