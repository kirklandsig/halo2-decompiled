"""Test the runner's steps for flags, bombs and balls on simulated levels.
Start with MadeUpField for the rules of flag captures, bomb planting and overtime.
The tests also check marker visibility and carrier settings. They compare the
memory layouts and rules the runner uses with the game's source."""
import glob
import itertools
import math
import os
import re
import struct
import types

from measures.bombs import arm_bomb
from measures.carrying import (
    BASE_SIDES, CARRIER_SPEEDS, EXTRA, EXTRA_SECONDS, IN_THE_OPEN, LIES_FOR, MARKERS, MARKER_SIZE, REACH, drop_thing,
    may_take, outlast_round)
from measures.flags import bring_home, send_home
from measures.game import (
    ARMED, ASSAULT, BASES, BOUNDS_APART, CARRIERS, CHARGE_AT, CLOCK, CTF, FLAG_AWAY, FLAG_SECONDS, FLAG_STATE,
    GOALS_AT, GOAL_BOUNDS, NEAR_RULES, NEUTRAL, ODDBALL, OWN_AT, PLANTED, REQUESTED_ROUND_STATE, SCORES, SCORE_SIZE,
    THINGS, THING_SIZE, UNIT_CAMOUFLAGE, UNIT_PLACE)
from measures.layout import HEADER_SIZE, MAP_GLOBALS, OBJECTS, SCENARIO, UNIT_WEAPONS
from measures.markers import (
    DRAWS_FOR, DRAWS_MOST, MARKS, MARK_HEIGHT, STACK_READ, marker_due, stack_ends, watch_markers)
from measures.probe import Probe
from measures.variant import FIELDS, OFFERED, VARIANT_AT
from measures.words import measurement_faults
from runner import ROOT
from runner.gamepads import BUTTONS
from runner.screens import POOL_DATA
from runner.source_numbers import source_in_numbers
from tests.common import bit_place, check, field_places, hold_places, place_read, read_file, replaced
from tests.made_up import PlayedGame, walking_sticks

# the source of the rules of flags and bombs
CARRYING = "src/ctf_assault.cpp"


@check
def a_flag_that_lies_about_goes_home_by_its_settings():
    """{game drops N} and {game returns N}: a made-up flag that a touch sends home, or that waits for its time, and ones
    that do not keep to the settings. The first player, of the flag's side, walks to it in one game and carries it
    and lets it fall in another."""
    FLAG, MINE = 0x10001, 0
    where = {"me": 0.0, "flag": 0.0, "ahead": 0.0, "to": 1, "tap": False}

    class Level:
        def __init__(self, probe):
            pass

        def carried(self, unit):
            return (1.0, 0.0, [0, 0], [], (where["me"], 0.0, 0.0))

        def place(self, index):
            return (where["flag"], 0.0, 0.0)

        def object(self, index):
            return 0x7800

    def line(text, pad=None):
        words = text.split()
        if words[:2] == ["stick", "left"]:
            where["ahead"] = float(words[3])
        where["tap"] = where["tap"] or words[0] == "tap" and words[1] == BUTTONS[7]

    def play(steps, probe, game, touch, seconds, carried, holds=False):
        """The step's results, in a game in which a TOUCH sends the flag home or not and it lies so many SECONDS."""
        wait, left, away = lambda: True, seconds, True
        for tick in range(6000):
            probe.tick = game.tick = tick
            probe.now = tick / 30.0
            where["me"] += where["to"] * where["ahead"] * 0.075
            game.put(0x7800 + UNIT_PLACE, "<3f", where["me"], 0.0, 0.0)
            if carried:
                where["flag"] = where["me"]
            if where["tap"] and carried and not holds:
                carried, where["fell"] = False, where["me"]
            if away and not carried and tick % 30 == 29:
                left -= 1
            if away and (left <= 0 or touch and where["to"] > 0 and abs(where["me"] - where["flag"]) < 1):
                away = False
            at = game.ENGINE + OWN_AT
            game.put(at + FLAG_STATE + MINE, "<B", int(away))
            game.put(at + FLAG_SECONDS + 2 * MINE, "<h", left if away and not carried else -1)
            game.put(game.ENGINE + THINGS, "<I", 1)
            game.put(game.ENGINE + THINGS + 4, "<ih2xii", FLAG, MINE, 0, 0 if carried else -1)
            if wait():
                try:
                    wait = next(steps)
                except StopIteration:
                    break
        return [w.split(",")[0] for w in measurement_faults(probe.results)], probe.results
    with replaced(Level=Level, player_at=lambda probe, pad=None: 0, feet=walking_sticks):
        for drop, asks, does, touch, holds, wrong in (
                (False, {0x34: 1, 0x36: 60}, 60, True, False, []), (False, {0x34: 0, 0x36: 30}, 30, False, False, []),
                (False, {0x34: 1, 0x36: 60}, 60, False, False, ["a touch of its own side"]),
                (False, {0x34: 0, 0x36: 60}, 60, True, False, ["a touch of its own side", "its way home"]),
                (True, {0x34: 0, 0x36: 30}, 30, False, False, []),
                (True, {0x34: 0, 0x36: 30}, 50, False, False, ["its way home"]),
                (True, {0x34: 0, 0x36: 30}, 30, False, True, ["the flag", "its way home", "the player"])):
            game = PlayedGame(1, asks, teams=[MINE, 1])
            probe = Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line = game, line
            probe.control = lambda pad=None: (1, math.pi if where["to"] < 0 else 0.0, 0.0)
            where.update(me=0.1 if drop else -8.0, flag=0.0, ahead=0.0, to=1, tap=False)
            step = drop_thing(probe, 6) if drop else send_home(probe, 4)
            found, results = play(step, probe, game, touch, does,
                                  drop, holds)
            assert results and found == wrong, (drop, asks, does, touch, holds, results)
            assert not drop or holds or where["fell"] - 0.1 >= IN_THE_OPEN, where
    code, lies_for = source_in_numbers(CARRYING), VARIANT_AT + FIELDS[0x36][1]
    seconds, setting = re.search(r"(\w+->\w+)\[slot\] = (ctf_options\(\)->\w+);", code).groups()
    assert (place_read(CARRYING, seconds, "s_slot_table") == FLAG_SECONDS
            and place_read(CARRYING, setting, "s_ctf_options") == lies_for), (seconds, setting)
    ceiling = re.search(r"dword return_seconds = (ctf_options\(\)->\w+);", code).group(1)
    assert place_read(CARRYING, ceiling, "s_ctf_options") == lies_for
    assert re.search(r"->cannot_be_stowed\)\)\s*\{[^}]*if \(action->buttons & %d\)\s*"
                     r"player_drop_hand_weapon\(player_index, true\);" % 0x4010000,
                     source_in_numbers("src/player_lifecycle.cpp"))
    assert re.search(r"SET_FLAG\(\w+->action_buttons, 16,\s*\w+\[7\] != 0\);",
                     source_in_numbers("src/player_control_gamepad_input.cpp"))


class MadeUpField:
    """A made-up flat level with a base at either end, for the steps that carry a flag or a bomb: players walk and turn
    as the runner's sticks say, and each tick models some rules of c_game_engine_markers (src/ctf_carrier_scoring.cpp,
    src/ctf_assault.cpp), with the faults WRONG names. Side 0 has its base at -20 and side 1 at 20. Each side's thing
    is [place, carrier]. PLAYERS gives where each stands and HAS which side's thing each has."""

    WALK, FUSE, PLANTS, EVERY = 0.09, 3, 1.0, 30

    def __init__(self, engine, variant, players, has, wrong=()):
        self.engine, self.v, self.wrong = engine, {0x0: 0, 0xa: 60}, set(wrong)
        self.v.update(variant)
        self.game = PlayedGame(engine, self.v, players=len(players), teams=list(range(len(players))))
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
        game.put(0x110, "<I", 0x7000), game.put(0x7000 + MARKERS, "<I", 0x7200)
        for base in range(BASES):
            game.put(game.ENGINE + BASE_SIDES + 2 * base, "<h", base if base in self.homes else -1)
            for at in GOALS_AT:
                game.put(game.ENGINE + OWN_AT + at + 2 * base, "<h", -1)
        for side, (x, y) in self.homes.items():
            game.put(game.ENGINE + OWN_AT + GOALS_AT[0] + 2 * side, "<h", side)
            game.put(0x7200 + side * MARKER_SIZE, "<3f", x, y, 0.0)
            game.put(game.ENGINE + OWN_AT + GOAL_BOUNDS + 12 * side, "<3f", 2.0, 0.1, 0.9)
        self.probe = Probe(None, game.names.get, lambda mem: None)
        self.probe.mem, self.probe.pad_line, self.probe.control = game, self.line, lambda pad=None: (
            1, self.yaw[self.probe.pad if pad is None else pad], 0.0)
        game.put(0x200 + NEAR_RULES, "<I", 0xa00), game.put(0xa00 + REACH, "<f", 2.0)
        self.rules, self.mem = 0x200, game

    def line(self, text, pad=None):
        words, pad = text.split(), self.probe.pad if pad is None else pad
        if words[0] == "stick":
            self.sticks[pad][words[1]] = (float(words[2]), float(words[3]))
        elif words == ["tap", BUTTONS[7]]:
            for side, thing in self.things.items():
                if thing[1] == pad:
                    thing[1] = None
                    self.left[side] = self.v[LIES_FOR[self.engine]]
                    if self.engine == ASSAULT and bool(self.v.get(0x61)) == ("keeps" in self.wrong):
                        self.charge[side] = -1

    def carried(self, unit):
        return (1.0, 0.0, [0, 0], [], (self.at[unit - 0x10][0], self.at[unit - 0x10][1], 0.0))

    def place(self, index):
        x, y = self.things[index - 0x100][0]
        return x, y, 0.0

    def object(self, index):
        return 0x7c00 + (index - 0x10) * 0x40

    def home(self, side):
        self.things[side][:] = [list(self.homes[side]), None]
        self.away[side], self.left[side], self.charge[side], self.state[side] = False, -1, -1, 0

    def tick(self, tick):
        v, near = self.v, lambda a, b, far: math.dist(a, b) < far
        for i, sticks in enumerate(self.sticks):
            self.yaw[i] -= math.radians(sticks["right"][0] * 8)
            step = sticks["left"][1] * self.WALK
            self.at[i] = [self.at[i][0] + step * math.cos(self.yaw[i]), self.at[i][1] + step * math.sin(self.yaw[i])]
        if self.over is None:
            for side, thing in self.things.items():
                who = thing[1]
                if who is not None:
                    thing[0], self.away[side], self.left[side] = list(self.at[who]), True, -1
                    other = 1 - who
                    if self.engine == ASSAULT and not self.state[side] & ARMED:
                        if near(self.at[who], self.homes[other], 2.0):
                            self.charge[side] += 1
                            if self.charge[side] == (v[0x3f] + 2 * ("slow" in self.wrong)) * 30:
                                self.state[side] |= ARMED
                        else:
                            self.charge[side] = max(self.charge[side] - 3, -1)
                    elif (self.engine == ASSAULT and near(self.at[who], self.homes[other], self.PLANTS)
                          and "never" not in self.wrong):
                        self.planter, thing[:], self.left[side] = who, [list(self.homes[other]), None], self.FUSE
                        self.state[side] |= PLANTED
                    elif (self.engine == CTF and near(self.at[who], self.homes[who], 1.0) and "never" not in self.wrong
                          and (not v[0x35] or not self.away[who] or "bars" in self.wrong)):
                        self.score[who] += 1
                        self.home(side)
                elif self.away[side] and tick % self.EVERY == 0:
                    takers = [i for i in range(len(self.at))
                              if (i == side) == (self.engine == ASSAULT) and near(self.at[i], thing[0], 2.0)]
                    if self.state[side] & PLANTED or not takers:
                        self.left[side] -= 1
                    if self.left[side] <= 0:
                        if self.state[side] & PLANTED:
                            self.score[self.planter] += 1
                        self.home(side)
            held = any(t[1] is not None or self.away[s] and any(
                (i == s) == (self.engine == ASSAULT) and near(self.at[i], t[0], 2.0) for i in range(len(self.at)))
                       for s, t in self.things.items())
            left = max(v[0xa] * 30 - tick, 0)
            if left <= 150:
                on = bool(v.get(EXTRA[self.engine])) != ("time" in self.wrong)
                self.extra = 0 if not on else 150 if held else self.extra - 1
                left = max(left, self.extra)
            if left <= 0:
                self.over = tick
            self.game.put(self.game.ENGINE + CLOCK, "<h", left // 30)
        put, at = self.game.put, self.game.ENGINE
        put(at + REQUESTED_ROUND_STATE, "<i", 1 if self.over is None else 2)
        put(at + THINGS, "<I", len(self.things))
        for n, (side, (place, who)) in enumerate(sorted(self.things.items())):
            put(at + THINGS + 4 + n * THING_SIZE, "<ih2xii", 0x100 + side, side, 0, -1 if who is None else who)
            put(at + OWN_AT + FLAG_STATE + side, "<B", self.state[side] | bool(self.away[side]))
            put(at + OWN_AT + FLAG_SECONDS + 2 * side, "<h", self.left[side])
            put(at + OWN_AT + CHARGE_AT + 2 * side, "<h", self.charge[side])
        for i, points in enumerate(self.score):
            put(at + SCORES + i * SCORE_SIZE, "<h", points)
            put(self.object(0x10 + i) + UNIT_PLACE, "<3f", self.at[i][0], self.at[i][1], 0.0)

    def play(self, step, asked, pad=0, begins=0, ticks=5400):
        """The names of the step's failed verdicts, and all its verdicts."""
        self.probe.pad = pad
        steps, wait, said = step(self.probe, asked), lambda: True, len(self.probe.results)
        with replaced(Level=lambda probe: self, player_at=lambda probe, at=None: probe.pad if at is None else at,
                      feet=walking_sticks):
            for tick in range(begins, begins + ticks):
                self.probe.tick = self.game.tick = tick
                self.probe.now = tick / 30.0
                self.tick(tick)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        self.last = tick
        got = [v for r in self.probe.results[said:] for v in r["said"]]
        assert got, "the step said nothing by tick %d" % tick
        return [what for what, _, _, right in got if not right], got


@check
def a_carrier_scores_by_where_its_own_flag_is():
    """{game scores N}: a made-up carrier that comes to its own goal with its own flag at home or away, by setting 0x35,
    and games that give a point where none is due, or none where one is. Another player of this screen who stands on the
    goal steps aside."""
    for on, own_away, wrong, wants in ((1, False, (), []), (1, True, (), []), (0, True, (), []), (0, False, (), []),
                                       (1, True, ("bars",), ["the point"]), (0, True, ("never",), ["the point"]),
                                       (1, False, ("never",), ["the point"])):
        field = MadeUpField(CTF, {0x35: on, 0x32: 0, 0x36: 60, 0xa: 600}, [(15.0, 3.0), (-20.0, 0.3)],
                            {0: 1, 1: 0} if own_away else {0: 1}, wrong)
        found, got = field.play(bring_home, 4)
        assert found == wants, (on, own_away, wrong, got)
    assert re.search(r"if \(\(g_current_game->engine_flags & %d\) &&\s+\S+->team_mode != 1 &&\s+"
                     r"\S+->team_mode != 2 &&\s+\S+->engine_index != %d\)" % (1 << FIELDS[0x35][2], ASSAULT),
                     source_in_numbers("src/ctf_carrier_scoring.cpp"))
    assert "CHECK_OFFSET(s_current_game, team_mode, 0x240);" in read_file(os.path.join(ROOT, "include", "globals.h"))
    assert [FIELDS[n] for n in (0x35, 0x32, 0x3f)] == [("bit", 0xf0, 3), ("long", 0x240 - VARIANT_AT),
                                                       ("word", 0x244 - VARIANT_AT)]


@check
def a_bomb_is_armed_and_let_fall_by_its_settings():
    """{game arms N}, {game plants N} and {game primes N}: a made-up bomb that is armed in its setting's seconds,
    planted and gone off, or let fall with its charge or without it; and ones that take longer, are never planted, have
    too short a fuse, or keep a charge they should lose."""
    for ends, asked, variant, wrong, wants in (
            ("gone off", 1, {0x3f: 5, 0x3d: 60, 0x61: 0}, (), []),
            ("gone off", 1, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("slow",), ["arming it"]),
            ("gone off", 1, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("never",), ["the bomb", "the point"]),
            ("planted", 3, {0x3f: 5, 0x3d: 60, 0x61: 0}, (), []),
            ("planted", 4, {0x3f: 5, 0x3d: 60, 0x61: 0}, (), ["the bomb"]),
            ("planted", 3, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("never",), ["the bomb"]),
            ("falls", 2, {0x3f: 5, 0x3d: 60, 0x61: 1}, (), []), ("falls", 2, {0x3f: 5, 0x3d: 60, 0x61: 0}, (), []),
            ("falls", 2, {0x3f: 5, 0x3d: 60, 0x61: 1}, ("keeps",), ["its charge"]),
            ("falls", 2, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("keeps",), ["its charge"])):
        field = MadeUpField(ASSAULT, variant, [(12.0, 2.0), (30.0, 9.0)], {0: 0}, wrong)
        field.v[0xa] = 600
        found, got = field.play(lambda probe, n: arm_bomb(probe, n, ends), asked)
        assert found == wants, (ends, variant, wrong, got)
        # (the next steps have the bomb before them, and not one that is gone)
        assert field.away[0] == (ends != "gone off" or "never" in wrong), got
    # (planted and gone before the next look: its point tells it, and a bomb that only went home has none)
    for fuse, wants in ((0, []), (0, ["the bomb", "the point"])):
        field = MadeUpField(ASSAULT, {0x3f: 5, 0x3d: 60, 0x61: 0, 0xa: 600}, [(12.0, 2.0), (30.0, 9.0)], {0: 0})
        field.FUSE, field.PLANTS, home = fuse, 1.6, field.home
        if wants:
            field.home = lambda side: (field.score.__setitem__(0, 0), home(side))
        field.EVERY = 1
        found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
        assert found == wants, (wants, got)
    # (the other player stands on the goal, and gets out of the way)
    field = MadeUpField(ASSAULT, {0x3f: 5, 0x3d: 60, 0x61: 0, 0xa: 600}, [(12.0, 2.0), (20.1, 0.0)], {0: 0})
    found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
    assert found == [] and math.dist(field.at[1], field.homes[1]) > 2, (got, field.at)
    # (planted in the tick after it is armed, between two looks)
    field = MadeUpField(ASSAULT, {0x3f: 5, 0x3d: 60, 0x61: 0, 0xa: 600}, [(12.0, 2.0), (30.0, 9.0)], {0: 0})
    field.PLANTS = 1.6
    found, got = field.play(lambda probe, n: arm_bomb(probe, n, "gone off"), 1)
    assert found == [], got
    assert [FIELDS[n] for n in (0x61, 0x5c, 0x3d)] == [("bit", 0xf0, 5), ("bit", 0xf0, 2), ("long", 0xf4)]
    charge = re.search(r"else if \(!\(ctf_options\(\)->engine_flags\.flags & %d\)\)\s*(\w+->\w+)\[slot\] = -1;" %
                       (1 << FIELDS[0x61][2]), source_in_numbers(CARRYING))
    assert charge and place_read(CARRYING, charge.group(1), "s_slot_table") == CHARGE_AT


@check
def a_bomb_that_lies_about_ignores_the_other_sides_touch():
    """{game returns N} for a bomb: the other side's player comes to it, but it waits for its time even when setting
    0x5c calls for it to go home at once."""
    for touch, does, wants in ((0, 0, []), (1, 0, ["a touch of the other side"])):
        field = MadeUpField(ASSAULT, {0x3f: 5, 0x3d: 20, 0x5c: touch, 0x61: 0, 0xa: 600}, [(-9.0, 2.0), (12.0, 0.0)],
                            {})
        field.things[0][0], field.away[0], field.left[0] = [5.0, 0.0], True, 20
        found, got = field.play(send_home, 4, pad=1)
        assert found == wants, (touch, got)
        assert got[1][1].startswith("setting 0x5c")


@check
def a_round_goes_on_while_somebody_has_a_flag():
    """{game extends N}: a made-up round that goes on past its time with setting 0x33 or 0x3c for as long as somebody
    has the thing, and ends five seconds after nobody has it or stands near it; one that ends with its time without the
    setting; and ones that do the other thing."""
    for engine, setting in ((CTF, 0x33), (ASSAULT, 0x3c)):
        for on, wrong, wants in ((1, (), []), (0, (), []), (1, ("time",), ["the round", "its clock"]),
                                 (0, ("time",), ["the round"])):
            field = MadeUpField(engine, {setting: on, 0xa: 60, LIES_FOR[engine]: 60, 0x3f: 5, 0x61: 0, 0x35: 0},
                                [(0.0, 3.0), (0.0, 60.0)], {0: 1 if engine == CTF else 0}, wrong)
            field.probe.seen.games.append({})
            found, got = field.play(outlast_round, 8, begins=1500)
            assert found == wants, (engine, on, wrong, got)
            if not wrong:
                # (the time runs on while the thing has fallen and the player still stands near it)
                extra = field.probe.seen.games[0]["extra"]
                assert abs(extra * 30 + 1800 - field.over) <= 6 and (extra > 13.5 if on else extra == 0), (
                        extra, field.over)
    assert [FIELDS[n] for n in (0x33, 0x3c)] == [("bit", 0xf0, 1)] * 2
    assert ("->overtime_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * %d.0f);" % EXTRA_SECONDS
            in source_in_numbers(CARRYING))
    assert ("CHECK_OFFSET(s_map_item_constants, pickup_radius, 0x%x);" % REACH
            in read_file(os.path.join(ROOT, "include", "multiplayer_starting_weapons.h")))


@check
def the_flag_and_bomb_table_is_where_the_source_keeps_it():
    """The offsets in the types' own table, under the console's layout of s_slot_table: the goals, their bounds, the
    seconds, the state and the charge; and the bits of the state."""
    text = read_file(os.path.join(ROOT, "include", "game_engine_markers.h"))
    hold_places(["game_engine_markers.h"], [
        ("offsetof(s_slot_table, first_goal_markers)", GOALS_AT[0]),
        ("offsetof(s_slot_table, second_goal_markers)", GOALS_AT[1]),
        ("offsetof(s_slot_table, bounds)", GOAL_BOUNDS),
        ("sizeof(*((s_slot_table *)0)->bounds)", BOUNDS_APART),
        ("offsetof(s_slot_table, seconds_left)", FLAG_SECONDS),
        ("offsetof(s_slot_table, flags)", FLAG_STATE),
        ("offsetof(s_slot_table, charge_ticks)", CHARGE_AT)])
    bits = re.findall(r"byte (\w+) : 1;", text[text.index("struct s_slot_flags"):])
    names = "is_away_from_home", "is_planted", "is_fully_charged"
    assert [1 << bits.index(name) for name in names] == [FLAG_AWAY, PLANTED, ARMED]


@check
def a_marker_is_found_where_its_setting_wants_one():
    """{game marks N}: the rules of who sees a marker over what, and the step on made-up stacks: a marker that is there
    or is not, one of another thing, one for another player of the screen, and one that is there where none may be. A
    run that has found none yet proves nothing by finding none. A busy PC, where the game goes on for four seconds from
    one look to the next, takes as many looks."""
    N = NEUTRAL
    for engine, value, side, state, carrier, wants in (
            (CTF, 0, 0, 0, None, 0), (CTF, 1, 0, 0, None, 1), (CTF, 2, 0, 1, 1, 1), (CTF, 2, 0, 0, None, 0),
            (CTF, 0, 0, 1, None, 1), (CTF, 3, 0, 1, None, 0), (CTF, 3, 1, 0, None, 1), (CTF, 3, 1, 1, 0, 0),
            (CTF, 3, N, 0, None, 0), (CTF, 0, N, 1, 1, 0), (CTF, 1, N, 1, 1, 1), (CTF, 1, N, 1, 0, 0),
            (ASSAULT, 3, 0, 0, None, 1), (ASSAULT, 3, 1, 0, None, 0), (ASSAULT, 0, 1, 1, 1, 1),
            (ASSAULT, 1, 1, 1, 1, 0), (ASSAULT, 2, 1, 9, 1, 1), (ASSAULT, 2, N, 0, None, 1),
            (ASSAULT, 3, N, 0, None, 0), (ASSAULT, 0, N, 1, 1, 1), (ODDBALL, 0, 0, 0, None, 1),
            (ODDBALL, 0, 0, 0, 1, 1), (ODDBALL, 0, 0, 0, 0, 0), (ODDBALL, 1, 0, 0, 1, 0), (ODDBALL, 2, 0, 0, None, 0)):
        assert marker_due(engine, value, side, state, carrier, 0) == bool(wants), (engine, value, side, state, carrier)

    def record(thing, height, first=b"\1\0", pad=0):
        return first + bytes(2) + struct.pack("<i3f3fi", 1, 4.0, 5.0, 6.0, height, 0.1, 0.0, thing) + struct.pack(
            "<4I", 3, 0x8001000 + DRAWS_MOST, 0x8001033, pad)
    with replaced(player_at=lambda probe, pad=None: 0, stacks=lambda probe: [0x70000, 0x90000, 0xa0000],
                  time=types.SimpleNamespace(time=lambda: next(clock) * 0.05)):
        for engine, value, there, known, wants, *leap in (
                (CTF, 1, record(0x5001, 0.8), False, [], 120), (CTF, 0, b"", True, [], 120),
                (CTF, 1, record(0x5001, 0.8), False, []), (CTF, 1, record(0x5002, 0.8), False, ["the marker"]),
                (CTF, 1, record(0x5001, 0.1), False, ["the marker"]),
                (CTF, 1, record(0x5001, 0.8, b"\0\0"), False, ["the marker"]), (CTF, 0, b"", True, []),
                (CTF, 1, record(0x5001, 0.8, pad=1), False, ["the marker"]),
                (CTF, 0, record(0x5001, 0.8, pad=1), True, []),
                (CTF, 0, b"", False, ["the marker"]), (CTF, 0, record(0x5001, 0.8), True, ["the marker"]),
                (ODDBALL, 0, record(0x5001, 0.1), False, []), (ODDBALL, 2, b"", True, [])):
            game = PlayedGame(engine, {MARKS[engine]: value}, players=1)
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
                probe.tick, probe.now = tick * sum(leap or [1]), tick / 30.0
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
            assert [w.split(",")[0] for w in measurement_faults(probe.results)] == wants, (
                    engine, value, there, known, leap, probe.results)
            assert probe.kept.get("marked in", [0x90000]) == [0x90000], probe.kept
    # where the stacks are looked for: the one the system names, and a thread's by its own record, not by a page that
    # only looks like one
    pages = {0x7ffd0000: bytearray(0x3000), 0x10000: bytearray(0x1000)}
    struct.pack_into("<4x2I12xI", pages[0x7ffd0000], 0x1000, 0x240000, 0x23c000, 0x7ffd1000)
    struct.pack_into("<4x2I12xI", pages[0x7ffd0000], 0x2000, 0x240000, 0x23c000, 0x7ffd1000)
    struct.pack_into("<4x2I12xI", pages[0x10000], 0, 0x340010, 0x33c000, 0x10000)
    lines = ["00010000-00011000 rw-p 00000000 00:00 0", "7ffd0000-7ffd3000 rw-p 00000000 00:00 0",
             "08048000-08049000 rw-p 00000000 08:01 5 /a/program", "20000000-30000000 rw-p 00000000 00:00 0",
             "ffc10000-ffc38000 rw-p 00000000 00:00 0 [stack]",
             "7ffe00000000-7ffe00021000 rw-p 00000000 00:00 0 [stack]"]
    assert stack_ends(lines, lambda at, size: bytes(pages[at][:size])) == [0x240000, 0xffc38000]
    code = source_in_numbers(CARRYING)
    built = code[code.index("bool ctf_build_objective_marker("):][:900]
    assert re.findall(r"list->base_height = ([\d.]+)f;", built) == ["%g" % MARK_HEIGHT[ASSAULT],
                                                                    "%g" % MARK_HEIGHT[CTF]]
    assert ("list->ignored_object_index = object_index;" in built
            and [FIELDS[n] for n in (0x3a, 0x43, 0x2f)] == [("long", 0x100)] * 2 + [("word", 0xfa)])
    places = field_places("map_marker_lists.h", "s_marker_list", ["never_fades", "label_index", "base_height", "maximum_lift",
                                                                  "screen_height_offset", "ignored_object_index"])
    assert not places or list(places.values()) == [0, 4, 0x14, 0x18, 0x1c, 0x20], places
    calls = [name for name in glob.glob(os.path.join(ROOT, "src", "*.cpp")) if "->draw_player_hud(" in read_file(name)]
    code = " ".join(read_file(calls[0]).split())
    assert len(calls) == 1 and (
        "void %s(long user_index) { c_game_engine_interface *engine = game_engine_get(); "
        "if (engine && user_index != NONE) { engine->draw_player_hud(user_index); } }" %
        DRAWS_FOR) in code, calls


@check
def who_carries_a_thing_is_held_to_the_types_settings():
    """The carriers' settings against the source (get_player_speed_multiplier and player_has_bonus), and
    {game takes N} on a made-up level: the player goes to the ball, picks it up and keeps it."""
    bits = {}
    for engines, name, own in (((CTF, ASSAULT), "ctf_assault", "c_game_engine_markers"),
                               ((ODDBALL,), "team_ball_scoring", "c_ball_possession_engine")):
        body = source_in_numbers("src/%s.cpp" % name).split("bool %s::player_has_bonus(" % own)[1].split("\n}")[0]
        asks = dict((int(kind), what) for kind, what in re.findall(r"type == (\d)\)\s*result = ([^;]*);", body))
        declared = CARRYING if name == "ctf_assault" else "include/globals.h"
        bits.update((e, tuple(bit_place(declared, *re.search(r"(\w+)\.(\w+)$", asks[kind]).groups())
                              for kind in (1, 3))) for e in engines)
        assert asks[2].endswith("== 0"), asks
    for engine, (speed, hides, harm, takes) in CARRIERS.items():
        assert (FIELDS[hides], FIELDS[takes]) == (("bit", 0xf0, bits[engine][0]),
                                                  ("bit", 0xf0, bits[engine][1])), engine
        assert {speed, hides, harm, takes} <= set(OFFERED[engine]), engine
    for name, way in (("game_engine_defaults", "c_ball_possession_engine::get_player_speed_multiplier("),
                      ("ctf_assault", "c_game_engine_markers::get_player_speed_multiplier(")):
        body = source_in_numbers("src/%s.cpp" % name).split(way)[1].split("\n}")[0]
        assert ([float(x) for x in re.findall(r"result = ([\d.]+)f;", body)] ==
                [1.0] + [CARRIER_SPEEDS[n] for n in (1, 2, 0)]), way
    for way, may in (((3, -1, 0), True), ((1, 0, 0), False), ((1, 1, 0), True), ((1, 8, 0), True),
                     ((9, 0, 0), True), ((9, 1, 0), False), ((9, 8, 1), True)):
        assert may_take(*way) == may, way

    with replaced(feet=walking_sticks):
        for hides, hidden, keeps, wrong in (
                (1, 0.8, True, []), (0, 0.0, True, []), (1, 0.0, True, ["the carrier's camouflage"]),
                (0, 0.8, True, ["the carrier's camouflage"]), (0, 0.0, False, ["the carrier"])):
            game = PlayedGame(3, {0x2b: 1, 0x64: hides})
            headers, units, ball, sticks, yaw = 0x7c00, 0x7000, 0x7800, {"left": (0.0, 0.0), "right": (0.0, 0.0)}, [0.0]
            game.names.update({OBJECTS: 0x110, MAP_GLOBALS: 0x114})
            game.put(0x110, "<I", 0x120)
            game.put(0x120 + POOL_DATA, "<I", headers)
            for index, at in ((0x10, units), (0x11, units + 0x400), (0x12, ball)):
                game.put(headers + index * HEADER_SIZE + 8, "<I", at)
            for i in range(2):
                game.put(units + i * 0x400 + UNIT_WEAPONS, "<4i", -1, -1, -1, -1)
            game.put(ball + UNIT_PLACE, "<3f", 8.0, 1.0, 0.0)
            game.put(game.ENGINE + THINGS, "<Iihxxii", 1, 0x12, -1, -1, -1)
            at = [0.0, 0.0]
            probe = Probe(None, game.names.get, None)

            def line(text, pad=None):
                words = text.split()
                if words[0] == "stick":
                    sticks[words[1]] = tuple(x if abs(x) >= 0.3 else 0.0 for x in map(float, words[2:4]))
                elif words == ["down", BUTTONS[2]] and math.dist(at, (8.0, 1.0)) < 1.3:
                    game.put(game.ENGINE + THINGS, "<Iihxxii", 1, 0x12, -1, 0x10, 0x710000)
                    game.put(units + UNIT_CAMOUFLAGE, "<f", hidden)
                    probe.until_drop = probe.tick + 90
            probe.pad_line, probe.control = line, lambda pad=None: (1, yaw[0], 0.0, 0.0, 0.0, False)
            probe.until_drop = None
            tick = 0
            while not probe.done("game takes 5") and tick < 6000:
                tick += 1
                yaw[0] -= math.radians(5) * sticks["right"][0]
                at = [at[0] + 0.07 * sticks["left"][1] * math.cos(yaw[0]),
                      at[1] + 0.07 * sticks["left"][1] * math.sin(yaw[0])]
                game.put(units + UNIT_PLACE, "<3f", at[0], at[1], 0.0)
                if not keeps and probe.until_drop and tick >= probe.until_drop:
                    game.put(game.ENGINE + THINGS, "<Iihxxii", 1, 0x12, -1, -1, -1)
                probe.look(game, tick, tick / 30.0)
            said = probe.results[-1]["said"]
            assert [v[0] for v in said if not v[3]] == wrong and said[0][3] and tick < 1500, (
                    hides, hidden, keeps, said, tick)
