"""Check individual decisions of the level player with a single reading or gamepad push."""

import math
import struct
from types import SimpleNamespace
from unittest.mock import Mock

from winplay import memory
from winplay.player import common, riding, volume, way_search, weapons
from winplay.tests.fight_worlds import ArmsWatcher, ArmsWorld, FightWorld, at_east, quiet_answer
from winplay.tests.support import check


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
        lv.onward = (grid, (1, 0))
        lv.search_step(None, None, 0.0, 10.0, at_east(0))
        args, options = lv.walk_to.call_args
        assert options["step"] == (here, (1, 0)) and expected in args[-1] and lv.onward is None, lv.walk_to.call_args
    grid.shut.add((here, (1, 0)))
    lv.onward = (grid, (1, 0))
    lv.search_step(None, None, 0.0, 10.0, at_east(0))
    assert lv.walk_to.call_args.kwargs["step"] == (here, (0, 1)) and grid.steps == 3, lv.walk_to.call_args


@check
def search_circles():
    """The grid and edge plans rotate and translate the centres and preserve the radii and order."""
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
    """The volume count requires one watch, even when there is no usable count."""
    lv = quiet_answer()
    for value, expected in ((None, None), (-1, None), (0, None), (3.0, None), (3, 3)):
        lv.watch_value = Mock(return_value=value)
        assert lv.volume_total() == expected, value
        lv.watch_value.assert_called_once_with(common.VOLUME_COUNT_SPEC)


@check
def volume_path_start():
    """Each gap resets the start time to the first point of the new path."""
    answer = volume.VolumeAnswer({"point": 0, "direction": 1})
    samples = [(t, ([x, 0, 1], [1, 0, 0])) for t, x in enumerate((0, 1, 5, 6, 9, 10))]
    assert answer.path(SimpleNamespace(walked_at=None), samples) == [[9, 0, 1], [10, 0, 1]]
    assert answer.path_from == 4


@check
def way_stops_at_join():
    """Keep a missed switch and a rest ahead, omitting each key once it has no places left."""
    lv = quiet_answer()
    lv.frame, lv.kept = ([0, 0, 0], 0), {"runs": [True, True]}
    places = [(1, 0, 0), (2, 0, 0)]
    ways = {"rests": {9: places}, "presses": {9: [places[0]]}}
    assert lv.way_stops(ways, [9], places, 1) == {"rests": {1}, "presses": {0: places[0]}}
    lv.pressed.add(places[0])
    assert lv.way_stops(ways, [9], places, 1) == {"rests": {1}}
    assert lv.way_stops(ways, [9], places, 2) == {}


@check
def way_rejoin_limits():
    """After a shove, accept a place exactly at both limits and skip places beyond either one."""
    lv = quiet_answer()
    lv.planner = object()
    places = [(10, 0, 0), (11, 0, 0), (0, 0, 0.61), (4, 0, 0.6), (4.01, 0, 0)]
    way = {"places": places, "at": 1, "note": {}}
    assert not lv.pushed_off(way, (0, 0, 0), 10.0, {})
    assert way["at"] == 3 and way["note"]["rejoined"] == 1, way
    way["at"] = 1
    places.pop(3)
    lv.keep_rest, lv.end_way = Mock(), Mock()
    assert lv.pushed_off(way, (0, 0, 0), 10.0, {})
    lv.keep_rest.assert_called_once_with(way)


@check
def switch_unknown_distance():
    """An unknown distance neither selects a new switch nor sends the unit back to a missed one."""
    lv = quiet_answer()
    lv.frame, lv.index = ([0, 0, 0], 0), 9
    switch = (1, 0, 0)
    lv.ways, lv.hop = {"uses": {9: [switch]}}, {}
    lv.kept = {"presses": {0: switch}, "at": 1, "volume": 9}
    lv.work_switch = Mock(return_value=True)
    push = (None, None, 0.0, 10.0, at_east(math.nan))
    assert not lv.use_step(*push)
    assert lv.press_step(*push) and "press back" not in lv.kept
    lv.work_switch.assert_called_once()


@check
def level_hit_record():
    """Keep the action, losses and time of a hit alongside the selected fields of the reading."""
    lv = quiet_answer()
    lv.state, lv.target = "walk", (40, 9)
    lv.kept = {"volume": 9, "at": 2, "note": {"aim": "door"}}
    fields = {"game time": 300, "body": 0.75, "shield": 0.125, "place": [1, 2, 3], "others within": [1], "nearest": []}
    lv.note_read(dict(fields, body=1.0, shield=0.5), dict(fields, second=10.0, team=1), 10.02)
    assert lv.hits == [{**fields, "answering": [40, 9], "state": "walk", "way place": [9, 3], "way aim": "door",
                        "fell": [0.25, 0.375], "run second": 10.0}], lv.hits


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
    """A loose weapon has a centre and flags, with -1 for an unrecognised field."""
    world = ArmsWorld([0, 0, 1], {}, (), lying=[[1, 2, 3], [10, 0]])
    watcher = ArmsWatcher(world)
    weapon = watcher.object_address(12)
    assert watcher.read_at(weapon + memory.UNIT_CENTRE, 12) == struct.pack("<3f", 1, 2, 3)
    assert watcher.read_at(weapon + weapons.ITEM_FLAGS, 4) == struct.pack("<I", 4)
    assert watcher.read_at(weapon + 1, 4) == struct.pack("<i", -1)
