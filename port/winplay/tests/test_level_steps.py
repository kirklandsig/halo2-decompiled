"""Check individual decisions the level player makes from a reading or a gamepad push.
Start with search_stair_progress for movement and level_hit_record for combat.
See script_nested_calls for script reading and device_axis_feedback for gamepad feedback.
level_damage and level_loose_weapon_fields check the stand-ins of fight_worlds.py, not the player."""

import math
import struct
from types import SimpleNamespace
from unittest.mock import Mock

from winplay import memory
from winplay.player import common, deck, device, riding, scripts_read, volume, way_search, weapons
from winplay.tests.fight_worlds import (
    LOOSE_WEAPON_FLAGS, LOOSE_WEAPON_INDEX, ArmsWatcher, ArmsWorld, FightWorld, at_east, quiet_answer)
from winplay.tests.support import check
from winplay.tests.worlds import VOLUME_ROLES


@check
def search_stair_progress():
    """Continuing up a stair changes the reported destination floor only on the last step."""
    lv = quiet_answer()
    grid = lv.search = way_search.WaySearch([0, 0, 1], [0, 1, 3], [1, 0, 0], [0, 0, 1], [1, 1, 1], 1.0)
    lv.fine_cell, lv.search_note = 0, {"from": 0.0}
    lv.walk_to = Mock()
    here, next_place = (0, 0, 0), (0, 1, 0)
    for route, expected in (([here, next_place], "1 cells to go, 1 floor up"),
                            ([here, next_place, (0, 2, 2)], "2 cells to go, 2 floors up")):
        grid.plan = lambda start: route
        lv.climb_step = (grid, (1, 0))
        lv.search_step(None, None, 0.0, 10.0, at_east(0))
        args, options = lv.walk_to.call_args
        assert options["step"] == (here, (1, 0)) and expected in args[-1] and lv.climb_step is None, lv.walk_to.call_args
    grid.shut.add((here, (1, 0)))
    lv.climb_step = (grid, (1, 0))
    lv.search_step(None, None, 0.0, 10.0, at_east(0))
    assert lv.walk_to.call_args.kwargs["step"] == (here, (0, 1)) and grid.steps == 3, lv.walk_to.call_args


@check
def search_circles():
    """The grid and edge plans rotate and translate the centers and preserve the radii and order."""
    lv = quiet_answer()
    lv.frame, lv.index = ([10, 20, 1], math.pi / 2), 9
    lv.ways = {"avoid": {9: [(2, 3, 0.75)]}, "holes": [(1, 0, 4, 0.5)]}
    lv.by_edges = lambda: {9}
    assert lv.avoided() == [(7, 22, 0.75)]
    assert lv.edge_holes() == [(10, 21, 0.5), (7, 22, 0.75)]


@check
def flight_destination():
    """Try the requested flight first, then the boarding destination, looking up each at most once."""
    flights = {9: [[1, 2, 3]]}
    for target, board, expected in ((9, 12, [9]), (12, 9, [12, 9]), (12, 12, [12])):
        lv = quiet_answer()
        lv.target, lv.boarding = (40, target), {"volume": board}
        lv.fly_way = Mock(side_effect=flights.get)
        assert lv.begin_flight({"seat": 0}, [0, 0, 0], 1.0, {})
        asked = [call.args[0] for call in lv.fly_way.call_args_list]
        assert asked == expected and lv.flight["volume"] == expected[-1], asked
        assert lv.flight["whole"] == (9 in expected)
    lv = quiet_answer()
    lv.air_asked = lambda: 9
    lv.fly_way = flights.get
    assert not lv.begin_flight({"seat": 0}, [0, 0, 0], 0.0, {})
    assert lv.begin_flight({"seat": 0}, [0, 0, 0], riding.FLY_ASK, {})
    assert lv.flight["volume"] == 9 and lv.flight["whole"]


@check
def level_count_read():
    """volume_total() returns the level's count of volumes and reads its watch only once.
    It returns None for a count that is missing, not an integer, zero or negative."""
    lv = quiet_answer()
    for value, expected in ((None, None), (-1, None), (0, None), (3.0, None), (3, 3)):
        lv.watch_value = Mock(return_value=value)
        assert lv.volume_total() == expected, value
        lv.watch_value.assert_called_once_with(common.VOLUME_COUNT_SPEC)


@check
def volume_watch_roles():
    """Read the box fields in order, including the object for other volumes and the count for script waits."""
    specs = volume.volume_specs(1)
    other = volume.volume_specs_all(2)[1]
    roles = VOLUME_ROLES[:VOLUME_ROLES.index("unit center")]
    assert tuple(other) == roles[1:]
    assert other == {role: specs[role] for role in other}
    answer = volume.VolumeAnswer({})
    answer.newest_read = Mock()
    answer.read([], after=1)
    answer.newest_read.assert_called_once_with([], 1, (*roles[2:], "unit center"))
    lv = quiet_answer()
    lv.watch_value = Mock(return_value=None)
    assert lv.read_box(1) == dict.fromkeys(roles)
    assert [call.args[0] for call in lv.watch_value.call_args_list] == [specs[role] for role in roles]


@check
def volume_path_start():
    """Each gap resets the start time to the first point of the new path."""
    answer = volume.VolumeAnswer({"point": 0, "direction": 1})
    samples = [(t, ([x, 0, 1], [1, 0, 0])) for t, x in enumerate((0, 1, 5, 6, 9, 10))]
    assert answer.path(SimpleNamespace(walked_at=None), samples) == [[9, 0, 1], [10, 0, 1]]
    assert answer.path_from == 4


@check
def way_stops_at_join():
    """way_stops() gives the rests and the switches of a way by the index of their place on it.
    It keeps a rest near a running waypoint at or after the join. It keeps an unused switch even after
    the unit passes it only on the destination's own way.
    A kind with no places left has no key."""
    lv = quiet_answer()
    lv.frame, runs = ([0, 0, 0], 0), [True, True]
    places = [(1, 0, 0), (2, 0, 0)]
    ways = {"rests": {9: places}, "presses": {9: [places[0]]}}
    assert lv.way_stops(ways, [9], places, 1, runs) == {"rests": {1}, "presses": {0: places[0]}}
    lv.pressed.add(places[0])
    assert lv.way_stops(ways, [9], places, 1, runs) == {"rests": {1}}
    assert lv.way_stops(ways, [9], places, 2, runs) == {}


@check
def way_rejoin_limits():
    """After a shove, the unit rejoins the way at a place within WAY_JOIN (4.0, flat) and WAY_HIGH (0.6, in height).
    A place exactly at both limits counts. Without one a unit with a planner saves the rest for a detour."""
    lv = quiet_answer()
    lv.planner = object()
    assert (common.WAY_JOIN, common.WAY_HIGH) == (4.0, 0.6)
    places = [(10, 0, 0), (11, 0, 0), (0, 0, common.WAY_HIGH + 0.01),
              (common.WAY_JOIN, 0, common.WAY_HIGH), (common.WAY_JOIN + 0.01, 0, 0)]
    way = {"places": places, "at": 1, "note": {}}
    assert not lv.pushed_off(way, (0, 0, 0), 10.0, {})
    assert way["at"] == 3 and way["note"]["rejoined"] == 1, way
    way["at"] = 1
    places.pop(3)
    lv.keep_remainder, lv.end_way = Mock(), Mock()
    assert lv.pushed_off(way, (0, 0, 0), 10.0, {})
    lv.keep_remainder.assert_called_once_with(way)


@check
def switch_unknown_distance():
    """An unknown distance neither selects a new switch nor sends the unit back to a missed one."""
    lv = quiet_answer()
    lv.frame, lv.index = ([0, 0, 0], 0), 9
    switch = (1, 0, 0)
    lv.ways, lv.trip = {"uses": {9: [switch]}}, {}
    lv.current_way = {"presses": {0: switch}, "at": 1, "volume": 9}
    lv.work_switch = Mock(return_value=True)
    push = (None, None, 0.0, 10.0, at_east(math.nan))
    assert not lv.use_step(*push)
    assert lv.press_step(*push) and "press back" not in lv.current_way
    lv.work_switch.assert_called_once()


@check
def level_hit_record():
    """Keep the action, losses and time of a hit alongside the selected fields of the reading."""
    lv = quiet_answer()
    lv.state, lv.target = "walk", (40, 9)
    lv.current_way = {"volume": 9, "at": 2, "note": {"aim": "door"}}
    fields = {"game time": 300, "body": 0.75, "shield": 0.125, "place": [1, 2, 3], "others within": [1], "nearest": []}
    lv.note_read(dict(fields, body=1.0, shield=0.5), dict(fields, second=10.0, team=1), 10.02)
    assert lv.hits == [{**fields, "answering": [40, 9], "state": "walk", "way place": [9, 3], "way aim": "door",
                        "fell": [0.25, 0.375], "run second": 10.0}], lv.hits


@check
def level_strike_limits():
    """Skip an absent unit and discard zero, excessive and unreadable damage before dating the latest strike."""
    lv, watcher = quiet_answer(), Mock()
    lv.read_strikes(watcher, None, 1, True)
    watcher.read_at.assert_not_called()
    damage = (999999, 1000000, math.nan, 0)
    records = b"".join(struct.pack("<ifii", tick, amount, -1, -1) for tick, amount in enumerate(damage, 1))
    watcher.read_at.side_effect = [records, struct.pack("<4f", 1, 1, 1, 0)]
    lv.read_strikes(watcher, 1, 2, False)
    assert [(a["amount"], a["ago"]) for a in lv.strike["by"]] == [(999999, 0)]


@check
def level_damage():
    """One blow breaks the shield, the next kills, and later blows leave the death time alone."""
    world = FightWorld([0, 0, 1], {}, ())
    world.t = 3.0
    world.damage_foe(1.5)
    assert world.foe_vital == [1.0, 0.0] and world.foe_gone is None
    world.t = 4.0
    world.damage_foe(1.0)
    world.t = 5.0
    world.damage_foe(1.0)
    assert world.foe_vital == [0.0, 0.0] and world.foe_gone == world.foe_until == 4.0


@check
def level_loose_weapon_fields():
    """A loose weapon has a center and flags, with -1 for an unrecognized field."""
    world = ArmsWorld([0, 0, 1], {}, (), lying=[[1, 2, 3], [10, 0]])
    watcher = ArmsWatcher(world)
    weapon = watcher.object_address(LOOSE_WEAPON_INDEX)
    assert watcher.read_at(weapon + memory.UNIT_CENTER, 12) == struct.pack("<3f", 1, 2, 3)
    assert watcher.read_at(weapon + weapons.ITEM_FLAGS, 4) == struct.pack("<I", LOOSE_WEAPON_FLAGS)
    assert watcher.read_at(weapon + 1, 4) == struct.pack("<i", -1)


@check
def volume_stall_progress():
    """A stall resets progress even on the last point or a direct walk with no waypoints."""
    for count, expected in ((0, 0), (1, 0), (2, 1)):
        answer = volume.VolumeAnswer({})
        answer.center = [5, 0, 1]
        answer.way = [[3, 0, 1], answer.center][:count]
        answer.goal_best, answer.goal_best_at, answer.blocked = 1.0, 0.0, 2
        second = volume.VOLUME_STALL + 1
        answer.act(None, None, second, second, at_east(0))
        assert answer.at == expected and answer.goal_best is None and answer.goal_best_at == second
        assert answer.stalls == 1 and answer.blocked == 0 and answer.push is None


@check
def switch_travel_limits():
    """Ignore missing and invalid machine readings without losing the next switch."""
    lv = quiet_answer()
    readings = [None, math.nan, math.inf, -1000.0, 1000.0, -0.25, 0.0]

    def read(address, size):
        value = readings[address]
        if value is None:
            return None
        raw = bytearray(size)
        struct.pack_into("<f", raw, common.MACHINE_AT["open"], value)
        return raw

    objects = [(i, common.OBJECT_MACHINE, i) for i in range(len(readings) - 1)] + [(6, common.DEVICE_TYPE, 6)]
    lv.program = lambda: SimpleNamespace(objects=lambda kinds: [o for o in objects if o[1] in kinds], read_at=read)
    assert lv.travel_near([0, 0, 0]) == {5: -0.25, 6: 0.0}


@check
def way_planned_and_file_legs():
    """A calm walk combines legs only from the file portion. A dash needs three reads to start a partial leg."""
    lv = quiet_answer()
    lv.door_ahead = lambda a, b: None
    lv.calm, lv.running, lv.hasty, lv.pace = lambda second: True, lambda: False, lambda: False, lambda: 1.0
    places = [(0, 0, 1), (5, 0, 1), (10, 0, 1)]
    way = {"places": places, "at": 0, "runs": [False] * 3, "planned": True, "volume": 9}
    lv.planner = object()
    lv.keep_remainder(way)
    assert lv.detour is None
    way["file from"] = 1
    lv.keep_remainder(way)
    assert lv.detour["places"] == places[1:]
    assert lv.legs_on(way, at_east(0), 1, reads=4, most=None) == []
    way["at"] = 1
    assert lv.legs_on(way, at_east(0), 1, reads=4, most=None) == [(0.0, 5)]
    assert lv.legs_on(way, at_east(0), 1, reads=4, most=6) == []
    assert lv.legs_on(way, at_east(0), 1, reads=4, most=7) == [(0.0, 3)]


@check
def way_ride_read_spacing():
    """Ignore reads less than half a second apart. Both intervals must show motion in the same direction."""
    lv = quiet_answer()
    for second, height in ((0, 0), (0.49, -1), (0.5, 1), (1, 2)):
        lv.note_ride([0, 0, height], second)
    assert lv.ride == (1, [0, 0, 2])
    for heights, moving in (((0, 1, 0), False), ((0, 1, 1), False), ((0, 1, 2), True), ((2, 1, 0), True)):
        lv = quiet_answer()
        for second, z in enumerate(heights):
            lv.note_ride([0, 0, z], second)
        assert (lv.ride is not None) == moving, heights


@check
def way_height_limits():
    """A unit can stand one unit above a waypoint, but can only rejoin within 0.6 in either direction."""
    lv = quiet_answer()
    way = {"at": 0, "places": [(0, 0, 0)]}
    for height, reached in ((-0.61, False), (-0.6, True), (1, True), (1.01, False), (math.nan, False)):
        assert lv.reached(way, (0, 0, height), 0, False) == reached, height
    lv.stuck_on = True
    for place, under in (((6, 0, 0.6), 0), ((6, 0, -0.6), 0), ((6.01, 0, 0), 2), ((0, 0, -0.61), 2)):
        way = {"at": 0, "places": [(0, 0, 3), place], "under": 1}
        assert not lv.dropped_off(way, (0, 0, 0), False, 1, {})
        assert way["under"] == under, place
    for heights in ((2, 4), (4, 2)):
        way = {"at": 1, "places": [(0, 0, z) for z in heights], "under": 1}
        assert not lv.dropped_off(way, (0, 0, 0), False, 1, {})
        assert way["under"] == 0, heights


@check
def way_jump_retries():
    """Beyond WAY_FAR, planned jumps use odd tries. A blocked walk jumps every other retry if the edge permits."""
    lv = quiet_answer()
    lv.blind_jump = Mock(return_value=True)
    way = {"at": 0, "places": [(1, 0, 0)], "hows": ["jump"]}
    for attempt in range(1, 5):
        way["tries"] = attempt
        assert lv.stride(way, (0, 0, 0), 1).jump == (attempt % 2 == 1)
    way["stuck"] = common.WAY_STUCK
    assert not lv.stride(way, (0, 0, 0), common.WAY_FAR).jump
    way["hows"] = ["crouched"]
    assert lv.stride(way, (0, 0, 0), 1).jump
    lv.blind_jump.assert_not_called()
    way["hows"] = ["walk"]
    for blocked, jump in enumerate((False, False, True, False, True)):
        way["stuck"] = blocked
        assert lv.stride(way, (0, 0, 0), 1).jump == jump, blocked
    lv.blind_jump.return_value = False
    assert not lv.stride(way, (0, 0, 0), 1).jump


@check
def search_step_costs():
    """A failed approach adds doubt only on its floor, until enough failures block that place."""
    grid = way_search.WaySearch([0, 0, 0], [1, 1, 0], [1, 0, 0], [0, 0, 1], [2, 2, 2])
    start = (0, 0, 0)
    grid.fail((2, 0, 0), (1, 0))
    costs = dict(grid.steps_from(start))
    assert costs[1, 0, 0] == 1 + way_search.SEARCH_DOUBT
    assert costs[1, 0, 1] == 1 + grid.climb and costs[1, 1, 1] == 1.4142 + grid.climb
    grid.fail((1, 1, 0), (1, 0))
    grid.fail((1, -1, 0), (1, 0))
    assert (1, 0, 0) not in dict(grid.steps_from(start))


@check
def deck_waypoint_progress():
    """Both arrival and skipping reset the count of stalled pushes before the next point."""
    lv = quiet_answer()
    lv.carrier = {"matrix": [1, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]}
    for distance, skipped in ((0, 0), (2, 1)):
        walk = {"name": "post", "places": [[distance, 0, 1], [4, 0, 1]], "at": 0, "held": deck.DECK_LEFT - 1, "best": 1}
        lv.deck = {"walk": walk, "note": {"passed over": 0}}
        assert lv.deck_walk(None, None, 0, 10, at_east(0), "post", [0, 0, 1])
        assert walk["at"] == 1 and walk["held"] == 0 and lv.deck["note"]["passed over"] == skipped
        assert walk["best"] == (None if skipped else 4)


@check
def script_nested_calls():
    """Collect each called function once and stop at script references and unreadable nodes."""
    leaf = ("call", common.LEVEL_GO_ON[0], None, [])
    other_script = ("script", 7, [("call", 8, None, [])])
    expr = ("call", 1, None, [leaf, leaf, other_script, ("...",), None])
    assert scripts_read.expr_calls(expr) == {1, common.LEVEL_GO_ON[0]}
    assert not scripts_read.expr_calls(None) and not scripts_read.expr_calls(other_script)


@check
def device_axis_feedback():
    """Learn both stick directions, ignoring recoil and keeping fast turns separate."""
    answer = device.DeviceAnswer({})
    answer._row = lambda *args: {}
    answer.turn_fast = None
    push = {"before": at_east(0), "began": 0, "note": "", "want": 90, "reads": 10}
    right, down = {"direction": [0, -1, 0]}, {"direction": [0, 0, -1]}
    turn, tilt = dict(push, kind="turn"), dict(push, kind="tilt")
    answer.judge(None, dict(turn, fast=True), right, 1)
    answer.judge(None, dict(tilt, fired=True), down, 1)
    assert answer.turn_fast and answer.turn_sign == answer.pitch_sign == 1
    answer.judge(None, turn, right, 2)
    answer.judge(None, tilt, down, 2)
    assert answer.turn_sign == answer.pitch_sign == -1
    assert (answer.turn_rate, answer.pitch_rate) == (8.5, 7.5)
    answer.judge(None, turn, at_east(0), 3)
    answer.judge(None, tilt, at_east(0), 3)
    assert answer.turn_deflect == answer.pitch_deflect == device.DEVICE_DEFLECT + 0.1


@check
def level_missing_unit_fields():
    """Skip units with missing vitality. Skip units with no body left unless they are marked for finishing off.
    Keep unknown teams friendly even without an alliance table.
    The unit of team 4 has no vitality to read. The unit of team 5 has zero body strength."""
    lv = quiet_answer()
    records, objects = {}, []
    for index, team in enumerate((None, -1, 1, 2, 3, 4, 5)):
        obj = (index + 1) * 0x1000
        objects.append((index, riding.OBJECT_BIPED, obj))
        records[obj + memory.UNIT_CENTER] = struct.pack("<3f", index, 0, 0)
        if team is not None:
            records[obj + common.OBJECT_TEAM] = struct.pack("<h", team)
        if team != 4:
            records[obj + common.OBJECT_VITALITY] = struct.pack("<4f", 1, 1, 0 if team == 5 else 1, 0)
    watcher = SimpleNamespace(objects=lambda: objects, read_at=lambda address, size: records.get(address))
    for mask in (None, 1 << 2):
        lv.watch_value = lambda spec: mask
        others = lv.read_others(watcher, 10, [0, 0, 0], 1)
        assert [o["team"] for o in others] == [None, -1, 1, 2, 3]
        assert [o["peace"] for o in others] == [True, True, True, mask is not None, False]


@check
def level_timed_move():
    """Only steer around the hole when the first stick step has no time of its own."""
    lv = quiet_answer()
    lv.frame, lv.ways, lv.ways_off = ([0, 0, 1], 0), {"holes": [[1, 0, 0, 0.5]]}, False
    move = ("stick", ["left", "0", "1"])
    for steps in ([], [move + ("+1r",)]):
        assert lv.past_holes(at_east(0), steps, "walk", 10) == (steps, "walk")
    assert lv.past_holes(at_east(0), [move], "walk", 10)[0] != [move]
