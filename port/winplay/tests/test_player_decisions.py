"""Check the player's decisions at the limits of a route, a reading or a gamepad push.

Start with player_watch_reader. A watch says which value to read from the running game.
quiet_answer() disables the level player's _row and _push. Direct calls to view._step still send commands."""

import math
import struct
from types import SimpleNamespace
from unittest.mock import Mock

from winplay.level_report import arms_text
from winplay.memory import WATCH_ALIASES
from winplay.player import common, look_tests, plans, riding, saves, setup, structures, view, vitals, volume, walking, way_files
from winplay.tests.fight_worlds import at_east, beside_enemy, fight_answer, quiet_answer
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
def player_level_columns():
    """Find the camera and unit even when other watches separate them and a column repeats."""
    point, direction = WATCH_ALIASES["camera"]
    unit = WATCH_ALIASES["player"][0]
    watcher = SimpleNamespace(specs=[(spec,) for spec in (direction, unit, point, unit)])
    args = SimpleNamespace(level_cell=0, level_fine=0, ways=None, plan_ways=False, save_at=[], keep_saves=False)
    level = setup.make_level(args, setup.Columns(watcher), watcher, None, None, "", None)
    assert level.cols == {"point": 2, "direction": 0, "unit center": 1}


@check
def player_watch_reader():
    """Reject malformed watches before looking for the reader. Look up the reader once per valid watch."""
    player = quiet_answer()
    reader = Mock()
    reader.value.return_value = 0
    player.program = Mock(return_value=reader)
    assert player.watch_value("!") is None
    player.program.assert_not_called()
    assert player.watch_value(structures.STRUCTURE_NOW) == 0
    player.program.assert_called_once_with()
    reader.value.assert_called_once()
    player.program.return_value = None
    assert player.watch_value(structures.STRUCTURE_NOW) is None


@check
def player_hunt_length():
    """Accept the longer enemy route exactly when the search radius grows."""
    player = quiet_answer()
    player.nobody_from = 5.0
    widened = player.nobody_from + common.STAND_FAR
    answer = {"whole": True, "way": [[1, 2, 3, "walk"]], "length": plans.PLAN_HUNT_LONG * common.STAND_FARTHER}
    note = {"volume": None}
    assert player.way_worth(answer, note, widened - 0.1, {}) is None and note["why"] == "210 long"
    assert player.way_worth(answer, {"volume": None}, widened, {}) == answer["way"]
    answer["length"] += 0.1
    assert player.way_worth(answer, {"volume": None}, widened, {}) is None


@check
def player_vertical_hunt():
    """An unseen enemy directly above or below needs a plan. There is no horizontal step toward it."""
    for height in (-1, 1):
        player = beside_enemy(0)
        player.fight_on = True
        enemy = player.others[0]
        enemy["height"] = height
        enemy["at"][2] += height
        player.sight[enemy["index"]] = {"at": player.last_second, "seen": -10, "sees": False}
        here = at_east(0)
        player.begin_hunt(0, here["unit center"])
        assert not player.hunt_step(None, None, 0, common.LEVEL_HUNT_AFTER, here)
        assert not player.hunts and not player.hunt_left
        player.planner = Mock()
        assert player.hunt_step(None, None, 0, common.LEVEL_HUNT_AFTER, here)
        assert player.planner.ask.call_args.args[0]["to"] == enemy["at"]


@check
def player_fetch_return():
    """After a fetch the unit retraces the detour and resumes the old way if its wait still applies.
    The new way drops the legs walked before the fetch, and "file from", the index where the way file's own
    places begin, moves to match."""
    player = quiet_answer()
    player.target = (40, 9)
    places = [[x, 0, 1] for x in range(3)]
    for fields, boundary in (({}, 2), ({"planned": True}, 4), ({"planned": True, "file from": 2}, 3)):
        old = dict(volume=9, places=places, at=1, runs=[True] * 3, rests={0, 1, 2}, stuck=2, tries=1, **fields)
        # The fetch ended before the unit reached the second point.
        player.fetch = {"old": old, "note": {}, "from": places[0], "way": [[0, 1, 1, "jump"], [0, 2, 1, "walk"]], "came": 1}
        assert not player.end_fetch(4.0, {}, "done")
        assert player.current_way["file from"] == boundary and player.current_way["places"] == [[0, 1, 1]] + places, player.current_way
        assert player.current_way["rests"] == {2, 3} and player.current_way["runs"] == [False, False, True, True]
        assert player.current_way["hows"] == ["jump", "walk", "walk", "walk"]
        assert "stuck" not in player.current_way and "tries" not in player.current_way and old["stuck"] == 2

    player.target, player.current_way = (40, 12), None
    player.fetch = {"old": {"volume": 9}, "note": {}}
    assert not player.end_fetch(5.0, {}, "the wait passed") and player.current_way is None


@check
def player_fetch_marks():
    """The two places back from a weapon replace one walked leg. The switch and leap move one place on."""
    player = quiet_answer()
    player.pace = lambda: 0.1
    places = [[x, 0, 1] for x in (0, 1, 2, 6)]
    old = {"places": places, "at": 1, "runs": [True] * 4, "hows": ["walk"] * 3 + ["leap"],
           "rests": {2}, "presses": {0: (0, 0, 1), 2: (2, 0, 1)}, "leap run": {3: 2.0}, "press back": 0}
    way = player.resume_way({"from": places[0], "way": [[0, 1, 1, "walk"]], "came": 1}, old)
    way["at"] = 4
    stride = player.stride(way, places[2], 4)
    assert stride.leap == 20, stride
    assert way["rests"] == {3} and way["presses"] == {3: (2, 0, 1)}, way
    assert "press back" not in way
    assert old["leap run"] == {3: 2.0} and set(old["presses"]) == {0, 2}


@check
def player_retreat_marks():
    """Retracing a retreat shifts the indices at and after the insertion. The same rule applies to the first file leg."""
    player = quiet_answer()
    for boundary, expected in ((0, 0), (1, 2), (2, 3)):
        way = {"places": [[x, 0, 1] for x in (0, 1, 2, 6)], "at": 1, "runs": [True] * 4, "note": {},
               "planned": True, "file from": boundary, "hows": ["walk"] * 3 + ["leap"], "leap run": {3: 2.0},
               "rests": {0, 2}, "presses": {0: (0, 0, 1), 2: (2, 0, 1)}, "stay at": 2, "leaps": {3: 1}}
        player.forward_again(way, [[0, 1, 1]])
        assert way["rests"] == {0, 3} and way["presses"] == {0: (0, 0, 1), 3: (2, 0, 1)}, way
        assert way["leap run"] == {4: 2.0} and way["hows"][4] == "leap" and not way["runs"][1]
        assert way["file from"] == expected and way["at"] == 1, way
        assert way["stay at"] == 3 and way["leaps"] == {4: 1}


@check
def player_detour_marks():
    """When building a detour, keep the switch and the leap on the remaining file legs."""
    player = quiet_answer()
    player.planner = object()
    places = [[x, 0, 1] for x in (0, 1, 4, 5, 9)]
    player.keep_remainder({"volume": 9, "places": places, "at": 1, "runs": [True] * 5,
                           "hows": ["walk"] * 4 + ["leap"], "rests": {3}, "presses": {3: (5, 0, 1)},
                           "leap run": {4: 2.0}})
    assert player.detour_place(player.detour) == places[2]
    player.take_detour(player.detour, {"way": [[1, 1, 1, "walk"], [4, 0, 1, "walk"]]}, 1, {})
    way = player.current_way
    assert way["rests"] == {2} and way.get("presses") == {2: (5, 0, 1)} and way.get("leap run") == {3: 2.0}, way


@check
def player_plan_marks():
    """Joining a file route by a plan keeps the instructions after the join, even if the file changes meanwhile."""
    player = quiet_answer()
    player.planner = Mock()
    player.index, player.target = 9, (40, 9)
    player.box = {"volume " + key: [1, 0, 0] for key in ("position", "forward", "up", "extents")}
    places = [[x, 0, 1] for x in (7, 9, 13)]
    player.frame = ([0, 0, 0], 0)
    player.ways = way_files.complete({"ways": {9: places}, "runs": {9}, "rests": {9: [places[1]]},
                                      "presses": {9: [places[1]]}, "leaps": {9: [(places[2], 2.0)]}})
    assert player.plan_step(1, at_east(0))
    assert player.planner.ask.call_args.args[0]["via"] == places
    player.ways = way_files.complete({})
    player.walk_plan([[3, 0, 1, "walk"], [7, 0, 1, "walk"]], {"via": 0, "length": 7}, {"volume": 9}, 2, {})
    way = player.current_way
    assert way["file from"] == 2 and way["hows"][-1] == "leap" and way["runs"][2:] == [True, True], way
    assert way["rests"] == {2} and way["presses"] == {2: (9, 0, 1)} and way["leap run"] == {3: 2.0}


@check
def player_route_join():
    """Join up to six units away. Only an onward way can assume a moving floor."""
    player = quiet_answer()
    player.frame = ([0, 0, 1], 0)
    player.ways = way_files.complete({"ways": {9: [[6, 0, 0], [4, 0, 2]]}})
    player.begin_way(9, None, 1.0, at_east(0))
    assert player.current_way["at"] == 0 and player.ride is None
    player.ways["ways"][9][0][0] = 7
    player.begin_way(9, None, 2.0, at_east(0))
    assert player.current_way is None and "7.00 away" in player.kept_notes[-1]["ended"]
    player.begin_way(9, None, 3.0, at_east(0), on=True)
    assert player.current_way["at"] == 1 and player.ride == (3.0, [0, 0, 1])


@check
def player_rejoin_order():
    """A retreat checks reach after finding the nearest place. A shove skips unreadable distances first."""
    player = quiet_answer()
    player.planner = object()
    here = (0, 0, 0)
    places = [(math.nan, 0, 0), (10, 0, 0), (11, 0, 0), (4, 0, 0.6), (-4, 0, 0)]
    way = {"places": places, "at": 2, "fails": 3, "backs": 1, "note": {}}
    player.join_nearest(way, here)
    assert way["at"] == 2 and way["fails"] == 3 and way["backs"] == 1 and not way["note"]
    assert not player.pushed_off(way, here, 10.0, {})
    assert way["at"] == 3 and way["fails"] == way["backs"] == 0 and way["note"]["rejoined"] == 1
    places[0] = (3, 0, 0)
    player.join_nearest(way, here)
    assert way["at"] == 0 and way["note"]["rejoined"] == 2


@check
def player_fall_tie():
    """When a fallen unit must backtrack, it picks the place with the lowest sum of the flat distance and
    twice the height difference. Of two equal sums the later place wins."""
    player = quiet_answer()
    for height, expected in ((0.5, 1), (0.51, 0)):
        places = [(1.5, 0, 0), (0.5, 0, height), (0, 0, 2), (1, 0, 2)]
        way = {"places": places, "at": 3, "fails": 1, "note": {}}
        player.off_height(way, (0, 0, 0), False, 5.0, {})
        assert way["at"] == expected and way["fails"] == 0 and way["note"]["falls"] == 1, way


@check
def player_detour_wait():
    """Keep waiting until the deadline or a planner fault. Accept a complete reply even at the deadline."""
    player = quiet_answer()
    player.target = (40, 9)
    player.planner = Mock(problem=None)
    player.planner.answer.return_value = None
    player.take_detour = Mock()
    end = 1.0 + common.PLAN_WAIT
    asked = {"id": 7, "at": 1.0, "from": [0, 0, 1]}
    for problem, second in ((None, end), ("stopped", 2.0)):
        player.detour = {"asked": asked, "volume": 9, "tries": len(walking.DETOUR_ON)}      # no other place to ask for
        player.planner.problem = None
        assert player.detour_step(end - 0.1, {}) and player.detour["asked"] == asked
        player.planner.problem = problem
        assert not player.detour_step(second, {}) and player.detour is None
    player.take_detour.assert_not_called()
    player.detour = {"asked": asked, "volume": 9}
    answer = player.planner.answer.return_value = {"whole": True, "way": [[1, 0, 1, "walk"]]}
    assert player.detour_step(end, at_east(0))
    player.take_detour.assert_called_once_with(player.detour, answer, end, at_east(0))


@check
def player_switch_retry():
    """Return to a missed switch again and report only the first four movements in observation order."""
    player = quiet_answer()
    player._row = Mock()
    switch = (0, 0, 1)
    way = player.current_way = {"at": 1, "places": [switch], "presses": {0: switch}, "volume": 9}
    for _ in range(2):
        way["at"] = 1
        assert not player.press_step(None, None, 0, 1, at_east(3)) and way["at"] == 0
    player._row.assert_called_once()
    way["at"] = 1
    note = player.press_note(way, switch, 2)
    note.update(presses=1, was=dict.fromkeys([9, 7, 5, 3, 1], 0.0))
    player.travel_near = lambda at: dict.fromkeys(note["was"], 0.5)
    assert not player.press_step(None, None, 0, 3, at_east(0))
    assert note["moved"] == [9, 7, 5, 3]
    changes = "; ".join("object %d went from 0.00 to 0.50" % i for i in note["moved"])
    assert player._row.call_args.args[1] == "the switch beside the way was used 1 time: " + changes


@check
def player_stand_turns():
    """A turn to either side and a look around respect the same rate floor and read limit."""
    player = quiet_answer()
    player.look_push = Mock()

    def last_turn_reads():
        return player.look_push.call_args.args[-2]
    for rate, expected in ((0, 12), (10, 4)):
        player.turn_rate = rate
        for angle in (-40, 40):
            point = [1, math.tan(math.radians(angle)), 1]
            player.turn_view(None, None, 0, 1, at_east(0), point, "standing", "target")
            assert last_turn_reads() == expected
        player.looked_at = 0
        player.look_round(None, None, 0, 100, at_east(0), 0)
        assert last_turn_reads() == expected
    assert player.look_push.call_count == 6

    # With the real look_push, the player counts the turn and returns a pitch error only once it faces the target.
    player = quiet_answer()
    reading = at_east(0)
    push = (None, None, 0, 1, reading)
    assert player.turn_and_pitch(push, [0, 1, 1.6], 1, "standing", "target") is None
    assert player.turn_and_pitch(push, [1, 0, 1.6], 1, "standing", "target") == 0
    assert player.turns == 1


@check
def player_stick_release():
    """Check the order of stick releases at handovers, resets, vehicle exits and saves."""
    player, answer = quiet_answer(), view.ViewAnswer(0, device=Mock())
    answer.phase, answer._step = "walk", Mock()
    answer.poll(Mock(ready=True), 0, 0, [])
    releases = [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])]
    assert answer._step.call_args.args[2] == releases
    player.state = "walk"
    player.set_back(answer, None, 0, 1, 0, "opening scene")
    assert answer._step.call_args.args[2] == releases and not player.backs
    button = ("press", ["x-button", "12r"])
    player.stop_flight(answer, None, 2, [button])
    assert answer._step.call_args.args[2] == [("drop", [])] + releases + [button]
    assert answer._step.call_count == 3
    answer.level_count = 30
    answer.begin_again(None, 3, 3, 2, 100, 0)
    assert answer._step.call_args.args[2] == releases
    for still in (True, False):
        player.save_presses(answer, None, 4, saves.SAVE_QUIT, "save", still)
        taps = [("tap", [button], when) for when, button in saves.SAVE_QUIT]
        assert answer._step.call_args.args[2] == (releases if still else []) + taps


@check
def player_save_clock():
    """A missing reading preserves the last tick. A reset to tick zero sets a new baseline for the load."""
    player = quiet_answer()
    player.saving = {"last": None, "note": {}}
    for second, tick, last in ((1, None, None), (2, 10, 10), (3, None, 10), (4, 0, 0), (5, 0, 0)):
        player.save_loaded(None, None, 0, second, tick)
        assert player.saving == {"last": last, "note": {}}
    player.save_loaded(None, None, 0, 6, 1)
    assert player.saving["runs"] == 6


@check
def player_resume_count():
    """A different level must stay loaded for the whole delay before the player selects its way file."""
    answer = view.ViewAnswer(0)
    answer.resume, answer.level = 30, Mock()
    pad = Mock()
    pad.second.return_value = 0
    for second, count in ((0, 1), (1, 31), (5, 1), (6, 31), (10, None), (11, 31), (15, 32), (19, 32)):
        answer.level.watch_value.return_value = count
        answer.play_resumed(pad, 0, second, [])
        assert answer.phase == "waiting"
        answer.level.ways_here.assert_not_called()
    answer.play_resumed(pad, 0, 20, [])
    answer.level.ways_here.assert_called_once_with(32)
    answer.level.begin_resumed.assert_called_once_with(20)
    assert answer.phase == "level"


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
        answer.note_place(6.23, {"second": 6.23, "unit center": [2, 0, 0], "volume position": [0, 0, 0],
                                 "volume forward": [1, 0, 0], "volume up": [0, 0, 1], "volume extents": answer.extents})
        assert answer.inside_since is None and answer.summary()["seconds inside"] == 3.2


@check
def player_walk_progress():
    """The same minimum gain counts as progress on a way and on a search grid."""
    player = quiet_answer()
    start, target = (0, 0, 0), (1, 0)
    player.walk_rate, player.rate_best = 0, 0
    assert player.pace() == 0.01 and player.gained_on(target, start, start, 2) == (0, 0.02)
    player.walk_rate = 0.2
    assert player.pace() == 0.2 and player.gained_on(target, start, start, 2) == (0, 0.02)
    for free, minimum in ((0.2, 0.1), (2.0, 0.6)):
        for gain, failed in ((minimum, False), (minimum - 0.01, True)):
            player.gained_on = Mock(return_value=(gain, free))
            player.rows = [{"what": "walk"}]
            way = player.current_way = {"places": [target], "fails": 0, "note": {"failed": 0}}
            player.judge_way((way, 0), start, start, 1)
            assert way["fails"] == int(failed), way
            grid = Mock(tries={})
            grid.stand.return_value = start
            player.judge_step((start, target), grid, start, start, 1)
            assert grid.fail.called == failed, (gain, free)


@check
def player_flight_presses():
    """Wait the same time between boarding attempts and between attempts to leave a passenger seat."""
    player = quiet_answer()
    player.ways = {"flies": {9: [[0, 0, 1]]}, "boards": {9: []}}
    player.fly_way = Mock(return_value=[[0, 0, 1]])
    player.free_vehicles = Mock(return_value=[])
    player.boarding = {"volume": 9, "last": 0, "tries": {}, "told": [4]}
    player._row = Mock()
    assert player.board_step(None, None, 0, 2.49, at_east(0), 9)
    player.free_vehicles.assert_not_called()
    assert not player.board_step(None, None, 0, 2.5, at_east(0), 9)
    player.free_vehicles.assert_called_once()
    assert not player.board_step(None, None, 0, 3, at_east(0), 9)
    player._row.assert_called_once_with(2.5, "vehicles that nobody drives by the flight's start: none", at_east(0))
    player.seat_now = Mock(return_value={"address": 1, "seat": 1})
    player.watcher.read_at = Mock(return_value=riding.VECTOR3.pack(0, 0, 1))
    player.look_now, player.look_rule = Mock(return_value=(0, 0)), Mock()
    player.flight = {"way": [[20, 0, 1]], "at": 0, "was": [0, 0, 1], "whole": True, "out": 0}
    player.stop_flight = Mock()
    assert player.fly_step(None, None, 0, 2.49, at_east(0))
    player.stop_flight.assert_not_called()
    assert player.fly_step(None, None, 0, 2.5, at_east(0))
    player.stop_flight.assert_called_once_with(None, None, 0, [("press", ["x-button", "12r"])])


@check
def player_flight_delay():
    """After a turn, wait at least one tick and substitute a short frame at the slow-frame cutoff."""
    player = quiet_answer()
    player.flight = {"way": [(10, 0, 0)], "at": 0, "back": 0, "told": 0}
    turn_seconds = 0.25
    player.rule, player.look_lag = Mock(), 0.1
    player.rule.push.return_value = ((1, 0), turn_seconds)
    player.look_stick = lambda view, stick: stick
    player.look_held = lambda: [0, 0]
    for frame, delay in ((0, 1 / 30), (0.19, 0.19), (0.2, 0.05), (math.nan, 0.05)):
        player.fly_on(Mock(frame_time=frame), None, 0, 0, (0, 0, 0), (0, 0))
        assert player.flight["till"] == turn_seconds + player.look_lag + delay, player.flight

    # The full 90-degree error stops forward motion even though the turn and its report are capped at 60.
    player._row = Mock()
    answer = Mock(frame_time=0.05)
    player.fly_on(answer, None, 3, 3, (0, 0, 0), (0, -90))
    assert player.rule.push.call_args.args[:2] == (60, 0)
    assert answer._step.call_args.args[2][1] == ("stick", ["left", "0", "0.00"])
    assert player._row.call_args.args[1].endswith("correction of +60 degrees yaw and +0 degrees pitch")


@check
def player_attack_records():
    """Only fire during a turn at the right height. Later bursts leave the pending record alone.
    A blow or grenade replaces it."""
    player = beside_enemy(2.0, shield=0.5)
    assert player.begin_fight(player.others, 10, {})
    shot = SimpleNamespace(enemy=player.others[0], hand=dict(index=7, loaded=3, spare=5), away=2.0, keep=False,
                           unarmed=False, may_have_rounds=True, reach=False, pulls=True, tilt=9, high=8)
    steps, held, words = player.look_steps(shot, 10, ["1", "0"], 30, 2, True)
    assert not held and not words and player.pull() not in steps
    assert player.fight["fired"] is None and player.fight["note"]["bursts"] == 0
    shot.tilt = 8
    for second in (10, 11):
        steps, held, words = player.look_steps(shot, second, ["1", "0"], 30, 2, True)
        assert steps[-1] == player.pull() and not held and words == " and a burst"
    assert player.fight["note"]["bursts"] == 2
    assert player.fight["fired"] == {"index": 4, "total": 1.5, "second": 11, "weapon": 7, "rounds": 8,
                                 "near": "2 to 4", "sure": False, "from": 10}
    assert player.give_blow(None, None, 12, 12, {}, shot)
    assert player.fight["fired"] == {"index": 4, "total": 1.5, "second": 12.5, "weapon": None}
    assert player.fight["struck"] == (4, 1.5)
    shot.enemy["shield"] = 0
    assert player.throw(None, None, 13, 13, {}, shot)
    assert player.fight["fired"] == {"index": 4, "total": 1, "second": 15, "weapon": None, "sure": False}


@check
def player_charge_progress():
    """A charge teaches the walking rate even when it takes the unit farther from the volume."""
    player = fight_answer()
    player._row = Mock(return_value={})
    player.center, player.no_gain = [-5, 0, 1], 2
    player.fight = {"charges": 0, "note": {"charges": 0}}
    shot = SimpleNamespace(enemy={"index": 4, "distance": 3, "at": [3, 0, 1]})
    answer = view.ViewAnswer(0)
    answer._step = Mock(return_value=[7])
    assert player.charge(answer, None, 10, 10, at_east(0), shot)
    player.push["ended"] = 11
    player.judge(answer, player.push, at_east(1), 12)
    assert player.blocked == 0 and player.no_gain == 2 and player.rate_best > 0


@check
def player_way_selection():
    """A known count must match the file's level if given. An unknown count leaves the file's status unchanged."""
    player = quiet_answer()
    assert player.ways_here(None) is None and player.rules("edges") == {} and player.goals() == []
    player.take_ways([{"level": 30, "goals": [[9]]}, {"level": 52, "goals": [[12]], "edges": {12}}])
    assert player.ways_here(None) is player.ways_all[0] and player.goals() == [[9]]
    assert player.ways_here(52) is player.ways_all[1] and player.goals() == [[12]] and player.rules("edges") == {12}
    assert player.ways_here(60) is None and player.goals() == [] and player.rules("edges") == {}
    assert player.ways_here(None) is None and not player.way_through(12, 9, [0, 0, 1])


@check
def player_way_target():
    """Start the way with the volume count in the current box, even when the count is zero or absent."""
    player, r = quiet_answer(), at_east(0)
    player.index, player.center, player.begin_way = 9, [4, 0, 1], Mock()
    for box, count in ((None, None), ({}, None), ({"volume count": 0}, 0), ({"volume count": 30}, 30)):
        player.box, player.trip = box, {"view at": None}
        player.begin_walk(5, r)
        player.begin_way.assert_called_once_with(9, count, 5, r)
        player.begin_way.reset_mock()


@check
def player_tap_end():
    """Wait at least two frames after the note. A lost note and a missing camera reading each get a full timeout."""
    a = view.ViewAnswer(0)
    a.frame_time, a._step = 0.5, Mock(return_value=[7])
    still = view.ViewRead(0, [0, 0, 1], [1, 0, 0])
    pad = SimpleNamespace(made_lines={7: SimpleNamespace(notes=0, at=102)})
    a.give_tap(pad, 100, 0, still, "try", [], 1, 1, "walk")
    a.tap_over(pad, 102, 2, [])
    pad.made_lines[7].notes = 1
    samples = [(3, ([1, 0, 1], still.direction))]
    a.tap_over(pad, 102.5, 2.5, samples)
    assert not a.rows
    a.tap_over(pad, 103, 3, samples)
    assert a.rows[-1]["answered"] and a.phase == "walk"

    a = view.ViewAnswer(0)
    a.frame_time, a._step = 0.5, Mock(return_value=[])
    a.give_tap(pad, 0, 0, still, "try", [], 1, 1, "walk")
    for second in (20, 21, 41):
        a.tap_over(pad, second, second, [])
        assert not a.rows
    a.tap_over(pad, 42, 42, [])
    assert not a.rows[-1]["answered"] and a.need_turn


@check
def player_dodge_velocity():
    """Only readings 0.4 to 1.5 seconds apart contribute to the velocity used for a dodge."""
    player = quiet_answer()
    player.vital_recent = []
    assert player.own_velocity() == [0, 0]
    for gap in (0.39, 0.4, 1.5, 1.51, math.nan):
        player.vital_recent = [{"second": 0, "center": [0, 0, 0]}, {"second": gap, "center": [gap, -gap, 1]}]
        expected = [1, -1] if gap in (0.4, 1.5) else [0, 0]
        assert player.own_velocity() == expected, gap


@check
def player_shield_reading():
    """An unreadable shield can allow retreat during a fight but does not postpone a pickup."""
    player = beside_enemy(4.0)
    player.state, player.target = "walk", (40, 9)
    player.arms = {"held": [{"loaded": 1, "spare": 0}]}
    player.back_path = Mock(return_value=([0, 0, 1], 4, 0))
    for shield, retreat, postpone in ((0, True, True), (0.45, False, False), (math.nan, True, False)):
        player.vital["shield"] = shield
        assert player.back_from_fight(player.others, 10, [0, 0, 1]) == retreat, shield
        assert player.going_back(10) == postpone, shield


@check
def player_fight_distance():
    """A shield or hunt extends the range until repeated misses. On deck even that enemy counts."""
    player = beside_enemy(common.LEVEL_FIGHT_RANGE)
    assert not player.one_near([]) and not player.one_near(player.others)
    player.shielded.add(player.others[0]["index"])
    assert player.one_near(player.others)
    player.shielded.clear()
    player.begin_hunt(10, [0, 0, 1])
    assert player.one_near(player.others)
    player.vain.add(player.others[0]["index"])
    assert not player.one_near(player.others)
    player.deck = {}
    assert player.one_near(player.others)
    player.others[0]["distance"] += 0.01
    assert not player.one_near(player.others)


@check
def player_inverted_pass():
    """Learning the stick direction does not turn an inverted pass into a normal one."""
    a = view.ViewAnswer(0)
    a.inverted, a.against, a.answers, a.passes = True, 1, 1, [{"way": "inverted"}]
    before = view.ViewRead(0, [0, 0, 1], [1, 0, 0])
    tap = dict(answers=0, want=1, reads=1, quiet=True, stick=-1, before=before)
    a.judge_look(tap, view.ViewRead(1, before.point, [1, 0, -0.2]), {})
    assert not a.inverted and not a.way_known and a.short_tap


@check
def player_blocked_retreat():
    """Give each blocked waypoint two pushes, even when skipping straight to the next."""
    a = quiet_answer()
    a.retreat_on, a.vital = True, {"shield": 0.1}
    a.retreat = dict(places=[[x, 0, 1] for x in (1, 6, 9)], stand=None, at=0, tries=0, walked=[],
                     note={"passed over": 0, "pushes": 0})
    a.walk_to, a.fire_back, a.pace = Mock(), Mock(return_value=False), Mock(return_value=0.1)
    for second in range(4):
        a.retreat_step(None, None, second, second, at_east(0))
    targets = [call.args[5][0] for call in a.walk_to.call_args_list]
    assert targets == [1, 1, 6, 6], targets
    a.retreat["places"][-1] = [0.2, 0, 1]
    a.retreat["note"]["back"] = 1
    a.retreat_step(None, None, 4, 4, at_east(0))
    assert a.retreat["walked"] == [[0.2, 0, 1]] and a.retreat["stand"] == 4


@check
def player_switch_delays():
    """Search up to six polls, merging equivalent switch states."""
    paths, seen = [()], set()
    for _ in range(6):
        more = []
        for path in paths:
            for gap in (1, 5, 61):
                a = quiet_answer()
                a.current_way = {"at": 1, "presses": {0: (0, 0, 1)}, "volume": 9}
                a.travel_near, a.turn_and_pitch, a._push = Mock(return_value={}), Mock(return_value=0), Mock()
                second = 0
                for delay in path + (gap,):
                    second += delay
                    a.press_step(None, None, second, second, at_east(0))
                note = a.current_way["press note"]
                assert a._push.call_count <= 4, path + (gap,)
                if note["over"]:
                    assert note["at"] in a.pressed and note["moved"] == []
                state = a._push.call_count, note["over"], bool(a.pressed), second - note["last"]
                if state not in seen:
                    seen.add(state)
                    more.append(path + (gap,))
        paths = more


@check
def player_onward_zero():
    """A failed join to volume zero is tried once in a stand."""
    a = quiet_answer()
    a.open_stand = Mock(return_value={"script": 1, "from": 0})
    a.passed, a.current_way, a.chained = [(1, 9)], None, None
    a.way_on_from, a.begin_way, a.watch_value = Mock(return_value=(0, 1)), Mock(), Mock()
    for second in (2, 3):
        a.walk_onward(second, at_east(0))
    a.begin_way.assert_called_once()


@check
def player_strokes_sent():
    """Count strokes at an undamaged target up to and including the decision to stop."""
    a = quiet_answer()
    a.cut = dict(health=1, vain=0, last=None, tilts=0, note={"strokes": 0})
    target = dict(health=1, place=[0, 0, 1], away=0, object=1)
    a.cut_walk, a.turn_and_pitch = Mock(return_value=False), Mock(return_value=0)
    a.gained, a.let_thing_be, a._push = Mock(), Mock(return_value=False), Mock()
    for second in range(37):
        if not a.strike_down(None, None, second, second, at_east(0), target):
            break
    assert a.cut["note"]["strokes"] == a._push.call_count == 35, a.cut
    assert a.let_thing_be.call_args.args[1].startswith("35 strokes")


@check
def player_empty_slot():
    """Report the weapon in hand even with no readable weapon in the first slot."""
    a = quiet_answer()
    a.watcher = Mock()
    a.watcher.object_address.return_value = 200
    a.watcher.read_at.side_effect = [bytes([1, 0]), struct.pack("<4i", -1, 7, -1, -1),
                                     struct.pack("<hh", 3, 2), bytes(2)]
    a.held_weapon = Mock(return_value=dict(index=7, slot=1, loaded=2, spare=3))
    a.read_arms(100, 1)
    lines = arms_text(a.unit_summary()["arms"])
    assert "*2+3" in lines[0], lines
