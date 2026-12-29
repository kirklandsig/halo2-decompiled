"""Check the player's decisions at the limits of a route, a reading or a gamepad push."""

import math
from unittest.mock import Mock

from winplay.player import common, look_tests, plans, structures, view, vitals, volume, walking, way_files
from winplay.tests.fight_worlds import at_east, quiet_answer
from winplay.tests.support import check


@check
def player_watch_fields():
    """The look counts are named in normal then inverted order, and the alliances of team 1 are read by the watch that
    structure_specs() lists. An unknown team, or a number past the last team, reads nothing."""
    assert look_tests.LOOK_COUNTS == ("g_hs_global_values->0x44->0x2174:i32", "g_hs_global_values->0x44->0x217c:i32")
    read = Mock(return_value=0)
    assert vitals.peace_mask(read, None) is None and vitals.peace_mask(read, common.TEAMS) is None
    read.assert_not_called()
    assert vitals.peace_mask(read, 1) == 0
    read.assert_called_once_with(structures.structure_specs()[-1])
    assert vitals.peace_mask(read, 15) == 0
    read.assert_called_with("g_game_allegiance_globals->0xe2:u16")


@check
def player_watch_reader():
    """Reject malformed watches before looking for the reader. Keep one reader for a successful watch."""
    lv = quiet_answer()
    reader = Mock()
    reader.value.return_value = 0
    lv.program = Mock(return_value=reader)
    assert lv.watch_value("!") is None
    lv.program.assert_not_called()
    assert lv.watch_value(structures.STRUCTURE_NOW) == 0
    lv.program.assert_called_once_with()
    reader.value.assert_called_once()
    lv.program.return_value = None
    assert lv.watch_value(structures.STRUCTURE_NOW) is None


@check
def player_hunt_length():
    """Accept the longer enemy route exactly when the search radius grows."""
    lv = quiet_answer()
    lv.nobody_from = 5.0
    widened = lv.nobody_from + common.STAND_FAR
    answer = {"whole": True, "way": [[1, 2, 3, "walk"]], "length": plans.PLAN_HUNT_LONG * common.STAND_FARTHER}
    note = {"volume": None}
    assert lv.way_worth(answer, note, widened - 0.1, {}) is None and note["why"] == "210 long"
    assert lv.way_worth(answer, {"volume": None}, widened, {}) == answer["way"]
    answer["length"] += 0.1
    assert lv.way_worth(answer, {"volume": None}, widened, {}) is None


@check
def player_fetch_return():
    """After a fetch the unit goes back over the detour and on along the old way. The new way drops the legs walked before
    the fetch, and "file from", the index where the way file's own places begin, moves to match."""
    lv = quiet_answer()
    lv.target = (40, 9)
    places = [[x, 0, 1] for x in range(3)]
    for fields, boundary in (({}, 2), ({"planned": True}, 4), ({"planned": True, "file from": 2}, 3)):
        old = dict(volume=9, places=places, at=1, runs=[True] * 3, **fields)
        lv.fetch = {"old": old, "note": {}, "from": places[0], "way": [[0, 1, 1, "jump"]], "came": 1}
        assert not lv.end_fetch(4.0, {}, "done")
        assert lv.kept["file from"] == boundary and lv.kept["places"] == [[0, 1, 1]] + places, lv.kept


@check
def player_route_join():
    """Join up to six units away. Only an onward way can assume a moving floor."""
    lv = quiet_answer()
    lv.frame = ([0, 0, 1], 0)
    lv.ways = way_files.complete({"ways": {9: [[6, 0, 0], [4, 0, 2]]}})
    lv.begin_way(9, None, 1.0, at_east(0))
    assert lv.kept["at"] == 0 and lv.ride is None
    lv.ways["ways"][9][0][0] = 7
    lv.begin_way(9, None, 2.0, at_east(0))
    assert lv.kept is None and "7.00 away" in lv.kept_notes[-1]["ended"]
    lv.begin_way(9, None, 3.0, at_east(0), on=True)
    assert lv.kept["at"] == 1 and lv.ride == (3.0, [0, 0, 1])


@check
def player_rejoin_order():
    """A retreat checks reach after finding the nearest place. A shove skips unreadable distances first."""
    lv = quiet_answer()
    lv.planner = object()
    here = (0, 0, 0)
    places = [(math.nan, 0, 0), (10, 0, 0), (11, 0, 0), (4, 0, 0.6), (-4, 0, 0)]
    way = {"places": places, "at": 2, "fails": 3, "backs": 1, "note": {}}
    lv.join_nearest(way, here)
    assert way["at"] == 2 and way["fails"] == 3 and way["backs"] == 1 and not way["note"]
    assert not lv.pushed_off(way, here, 10.0, {})
    assert way["at"] == 3 and way["fails"] == way["backs"] == 0 and way["note"]["rejoined"] == 1
    places[0] = (3, 0, 0)
    lv.join_nearest(way, here)
    assert way["at"] == 0 and way["note"]["rejoined"] == 2


@check
def player_fall_tie():
    """A fallen unit goes back to the earlier place with the lowest sum of the flat distance and twice the height
    difference. Of two equal sums the later place wins."""
    lv = quiet_answer()
    for height, expected in ((0.5, 1), (0.51, 0)):
        places = [(1.5, 0, 0), (0.5, 0, height), (0, 0, 2), (1, 0, 2)]
        way = {"places": places, "at": 3, "fails": 1, "note": {}}
        lv.off_height(way, (0, 0, 0), False, 5.0, {})
        assert way["at"] == expected and way["fails"] == 0 and way["note"]["falls"] == 1, way


@check
def player_detour_wait():
    """Keep waiting until the deadline or a planner fault. Accept a complete reply even at the deadline."""
    lv = quiet_answer()
    lv.target = (40, 9)
    lv.planner = Mock(problem=None)
    lv.planner.answer.return_value = None
    lv.take_detour = Mock()
    end = 1.0 + common.PLAN_WAIT
    asked = {"id": 7, "at": 1.0, "from": [0, 0, 1]}
    for problem, second in ((None, end), ("stopped", 2.0)):
        lv.detour = {"asked": asked, "volume": 9, "tries": len(walking.DETOUR_ON)}      # no other place to ask for
        lv.planner.problem = None
        assert lv.detour_step(end - 0.1, {}) and lv.detour["asked"] == asked
        lv.planner.problem = problem
        assert not lv.detour_step(second, {}) and lv.detour is None
    lv.take_detour.assert_not_called()
    lv.detour = {"asked": asked, "volume": 9}
    answer = lv.planner.answer.return_value = {"whole": True, "way": [[1, 0, 1, "walk"]]}
    assert lv.detour_step(end, at_east(0))
    lv.take_detour.assert_called_once_with(lv.detour, answer, end, at_east(0))


@check
def player_switch_retry():
    """Return to a missed switch again and report only the first four movements in observation order."""
    lv = quiet_answer()
    lv._row = Mock()
    switch = (0, 0, 1)
    way = lv.kept = {"at": 1, "places": [switch], "presses": {0: switch}, "volume": 9}
    for _ in range(2):
        way["at"] = 1
        assert not lv.press_step(None, None, 0, 1, at_east(3)) and way["at"] == 0
    lv._row.assert_called_once()
    way["at"] = 1
    note = lv.press_note(way, switch, 2)
    note.update(presses=1, was=dict.fromkeys([9, 7, 5, 3, 1], 0.0))
    lv.moved_by = lambda at: dict.fromkeys(note["was"], 0.5)
    assert not lv.press_step(None, None, 0, 3, at_east(0))
    assert note["moved"] == [9, 7, 5, 3]
    changes = "; ".join("object %d went from 0.00 to 0.50" % i for i in note["moved"])
    assert lv._row.call_args.args[1] == "the switch beside the way was used 1 time: " + changes


@check
def player_stand_turns():
    """A turn to either side and a look around respect the same rate floor and read limit."""
    lv = quiet_answer()
    lv.look_push = Mock()

    def last_turn_reads():
        return lv.look_push.call_args.args[-2]
    for rate, expected in ((0, 12), (10, 4)):
        lv.turn_rate = rate
        for angle in (-40, 40):
            point = [1, math.tan(math.radians(angle)), 1]
            lv.turn_view(None, None, 0, 1, at_east(0), point, "standing", "target")
            assert last_turn_reads() == expected
        lv.looked_at = 0
        lv.look_round(None, None, 0, 100, at_east(0), 0)
        assert last_turn_reads() == expected
    assert lv.look_push.call_count == 6


@check
def player_stick_release():
    """Centre both sticks before the device takes over, after a reset and between dropping a flight and getting out."""
    lv, answer = quiet_answer(), view.ViewAnswer(0, device=Mock())
    answer.phase, answer._step = "walk", Mock()
    answer.poll(Mock(ready=True), 0, 0, [])
    releases = [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])]
    assert answer._step.call_args.args[2] == releases
    lv.state = "walk"
    lv.set_back(answer, None, 0, 1, 0, "opening scene")
    assert answer._step.call_args.args[2] == releases and not lv.backs
    button = ("press", ["x-button", "12r"])
    lv.stop_flight(answer, None, 2, [button])
    assert answer._step.call_args.args[2] == [("drop", [])] + releases + [button]
    assert answer._step.call_count == 3


@check
def player_strike_text():
    """Keep zero distances, omit zero ages, and stop after four attackers in the order read."""
    unknown = dict(itself=False, index=None, away=None, peace=False, amount=1, ago=0)
    strike = {"body": 0, "shield": 0.25, "by": [
        unknown, dict(unknown, itself=True, ago=45), dict(unknown, index=3, kind=99, definition=None),
        dict(unknown, index=2, kind=0, definition=13, away=0, peace=True), unknown]}
    assert vitals.strike_words(strike) == (
        "; hurt last by nobody known 1.00 in all, itself or its fall 1.00 in all 1.5 s before, "
        "object 3 (definition -) 1.00 in all, a biped 2 (definition 0xd) 0.0 away of its own side 1.00 in all "
        "(body 0.00, shield 0.25 then)")
    assert vitals.strike_words(None) == vitals.strike_words({"by": []}) == ""


@check
def player_volume_time():
    """Both reports count a stay once, even when it is still in progress or the last read predates entry."""
    for answer in (volume.VolumeAnswer({}), quiet_answer()):
        answer.inside_seconds, answer.inside_since, answer.last_second = 2.0, 5.0, 4.0
        assert answer.summary()["seconds inside"] == 2.0
        answer.last_second = 6.23
        assert answer.summary()["seconds inside"] == 3.2
        answer.state, answer.extents = "inside", [1, 1, 1]
        answer.came_out = Mock()
        answer.note_place(6.23, {"second": 6.23, "unit centre": [2, 0, 0], "volume position": [0, 0, 0],
                                 "volume forward": [1, 0, 0], "volume up": [0, 0, 1], "volume extents": answer.extents})
        assert answer.inside_since is None and answer.summary()["seconds inside"] == 3.2


@check
def player_walk_progress():
    """The same minimum gain counts as progress on a way and on a search grid."""
    lv = quiet_answer()
    start, target = (0, 0, 0), (1, 0)
    for free, minimum in ((0.2, 0.1), (2.0, 0.6)):
        for gain, failed in ((minimum, False), (minimum - 0.01, True)):
            lv.gained_on = Mock(return_value=(gain, free))
            lv.rows = [{"what": "walk"}]
            way = lv.kept = {"places": [target], "fails": 0, "note": {"failed": 0}}
            lv.judge_way((way, 0), start, start, 1)
            assert way["fails"] == int(failed), way
            grid = Mock(tries={})
            grid.stand.return_value = start
            lv.judge_step((start, target), grid, start, start, 1)
            assert grid.fail.called == failed, (gain, free)


@check
def player_flight_delay():
    """After a turn, wait at least one tick and substitute a short frame at the slow-frame cutoff."""
    lv = quiet_answer()
    lv.flight = {"way": [(10, 0, 0)], "at": 0, "back": 0, "told": 0}
    turn_seconds = 0.25
    lv.rule, lv.look_lag = Mock(), 0.1
    lv.rule.push.return_value = ((1, 0), turn_seconds)
    lv.look_stick = lambda view, stick: stick
    lv.look_held = lambda: [0, 0]
    for frame, delay in ((0, 1 / 30), (0.19, 0.19), (0.2, 0.05), (math.nan, 0.05)):
        lv.fly_on(Mock(frame_time=frame), None, 0, 0, (0, 0, 0), (0, 0))
        assert lv.flight["till"] == turn_seconds + lv.look_lag + delay, lv.flight
