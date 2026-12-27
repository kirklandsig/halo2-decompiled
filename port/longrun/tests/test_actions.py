"""Test the scripted player without running the game.

Start with Actions for movement, weapons, vehicles and button presses.
Readings checks how the player reads game memory, sends input and judges results.
It also checks memory classifications and the result of the pace test.

From port/longrun run python3 -B -m unittest tests.test_actions.
"""

import struct
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, call, patch

import test as counters
from keys import KeyCases, Shown
from pads import LinuxPads, WindowsPads
from person import addresses, body, reading
from person.hands import GaveUp
from person.things import Things
from person.troubled import Troubled
from person.vehicles import LINEAR_VELOCITY, ANGULAR_VELOCITY, Vehicles
from rules import keys, presses
from tests.key_presses import Read
from tests.made_up import Lobby, heard


class Actions(unittest.TestCase):
    def test_walk_stops(self):
        """Arrival, an offer or loss of the player's body stops the walk and releases the keys."""
        player = KeyCases.__new__(KeyCases)
        player.now, player.game = 0, SimpleNamespace(tick=0)
        player.wait = lambda seconds: [seconds]
        for there, distance, offered in ((True, 0.1, False), (True, 10, True), (False, 10, False)):
            player.say = Mock()
            with patch("person.walking.Reading", return_value=Read(there=there)):
                self.assertEqual(list(player.go_to((distance, 0, 0), until=lambda: offered)), [1])
            player.say.assert_called_once_with("+0 mouse 0 0", "+0 up w")

    def test_weapon_search(self):
        """A failed walk counts as a try. Each new search skips it and takes the nearest remaining weapon."""
        player = Things()
        weapons = [(i, i, (i, 0, 0)) for i in range(1, 10)]
        searches = []

        def lying(flag=0, carried=False):
            searches.append((flag, carried))
            return weapons

        player.lying = lying
        player.fault = Mock()

        def walk(place, seconds):
            yield place
            return False

        player.go_to = walk
        for action, limit, filters in ((player.second_weapon, 8, (body.EITHER_HAND, False)),
                                       (player.swap_at_one, 6, (0, True))):
            searches.clear()
            self.assertEqual(list(action()), [place for _, _, place in weapons[:limit]])
            self.assertEqual(searches, [filters] * limit)
            self.assertIn("(%d tried)" % limit, player.fault.call_args.args[0])

    def test_rolled_weapon(self):
        """After a successful walk the player follows the same weapon to its new position."""
        player = Things()
        first, rolled = (1, 0, 0), (2, 0, 0)
        player.lying = Mock(side_effect=[[(1, 7, first)], [(1, 8, first), (2, 7, rolled)]])

        def walk(place, near=None, seconds=None, slowly=False):
            yield place, near, seconds, slowly
            return True

        def steady(rule):
            yield rule(SimpleNamespace(there=True, target=7))
            return True

        player.go_to, player.steadily = walk, steady
        player.wait = lambda seconds: [seconds]
        player.one_by_one = lambda actions: [actions]
        self.assertEqual(list(player.swap_at_one()), [(first, None, 25, False), 1, (rolled, 0.3, 15, True), True, presses.SWAPS])

    def test_vehicle_route(self):
        """Only a failed walk with no offer calls for a route over the floors."""
        player = Vehicles()
        player.game = SimpleNamespace(memory=Mock())
        player.game.memory.bytes.return_value = struct.pack("<3f", 1, 2, 3)
        player.by_the_floors = lambda place, until: ["route"]

        def steady(rule, seconds):
            yield "check"
            return True

        player.steadily = steady
        for reached, offer, expected in ((True, 0, ["check"]), (False, body.TURN_OVER, ["check"]), (False, 0, ["route", "check"])):
            def walk(place, near, seconds, until):
                yield place, near, seconds
                return reached

            player.go_to = walk
            with patch("person.vehicles.Reading", return_value=SimpleNamespace(there=True, offer=offer)):
                self.assertEqual(list(player.to_the_overturned(0)), [((1, 2, 3), 1.0, 20)] + expected)

    def test_driver_seats(self):
        """Both driver tests match signed targets to unsigned handles and reject other seats and vehicles."""
        player = Vehicles()
        player.game = SimpleNamespace(memory=None)
        armed = 0x80000001
        signed_target = armed - (1 << 32)
        player.about = Mock(return_value=[(1, armed, (0, 0, 0)), (2, 2, (1, 0, 0))])
        player.things = Mock(return_value=[(3, 0, bytes(body.PARENT) + struct.pack("<I", armed))])
        player.fault = Mock()

        def sit(near, wanted, actions):
            if actions in (presses.DRIVES, (presses.GETS_IN,)):
                for seat, target in ((0, signed_target), (1, signed_target), (0, 3), (0, 2)):
                    yield wanted(SimpleNamespace(seat=seat, target=target))
            return False

        player.sit = sit
        # Vehicle 2 has a driver's seat but no mounted gun.
        all_vehicles = [True, False, False, True]
        armed_vehicles = [True, False, False, False]
        self.assertEqual(list(player.ride()), all_vehicles + armed_vehicles)

    def test_vehicle_push(self):
        """Wait for horizontal motion, then push up and spin along the vehicle's forward vector."""
        player, memory = Vehicles(), Mock()
        player.game = SimpleNamespace(memory=memory)
        player.say, player.note = Mock(), Mock()
        vehicle, motion = 1000, 2000
        memory.pointed.return_value = 0
        # Component index, parts, rigid body, motion, then two readings of the up vector.
        memory.word.side_effect = [0, 0, 0, motion, -1.0, -1.0]
        memory.bytes.side_effect = [struct.pack("<2f", 0, 2), struct.pack("<3f", 0, 1, 0)]
        player.until = lambda moving, seconds: [moving()]

        def steady(rule, seconds, within):
            yield rule(None)
            return True

        player.steadily = steady
        self.assertEqual(list(player.turned_over(vehicle)), [True, True])
        # s_object_common_datum.forward starts at 0x70. The push changes only vertical velocity and spin.
        self.assertEqual(memory.bytes.call_args_list, [call(motion + LINEAR_VELOCITY, 8), call(vehicle + 0x70, 12)])
        self.assertEqual(memory.poke.call_args_list, [call(motion + LINEAR_VELOCITY + 8, struct.pack("<f", 4)),
                                                     call(motion + ANGULAR_VELOCITY, struct.pack("<3f", 0, 2, 0))])

    def test_repeated_presses(self):
        """Keep both shots in order with the reloads, and both changes of grenade and light."""
        self.assertEqual([key for key, _, _ in presses.ARMS[:4]], ["mouseleft", "r", "mouseleft", "e"])
        for actions, count in ((presses.ARMS, 2), (presses.SITS_BESIDE, 1), (presses.OWN, 1)):
            shots = [(lines, rule) for key, lines, rule in actions if key == "mouseleft"]
            self.assertEqual(len(shots), count)
            for lines, rule in shots:
                self.assertEqual(lines, ["+0 press mouseleft 0.6"])
                self.assertIsNone(rule(Read(), [], Read(rounds=[(60, 29, 0)])))
                self.assertIsNotNone(rule(Read(), [], Read()))
        self.assertEqual([rule for _, _, rule in presses.KINDS], [keys.other_kind, keys.throws] * 2)
        self.assertEqual([rule for _, _, rule in presses.LAMP], [keys.lights] * 2)

    def test_empty_walk(self):
        """No samples give zero speed and fail the slow walk check."""
        self.assertEqual(keys.slower(None, [], None, 1), "goes at 0.000 where the full speed is 1.000")

    def test_lobby_presses(self):
        """Record the batch once and send each tap in order. Vertical taps keep the side and stop the clock again."""
        game = Lobby()
        player = Mock()
        say = player.say
        heard(player, game)
        lines = ("+0 tap dpad-left", "+1 tap dpad-right")
        player.say(*lines)
        say.assert_called_once_with(*lines)
        self.assertEqual(game.side, 1)
        game.look()
        self.assertEqual(game.stands, 4)
        game.tapped("dpad-up")
        self.assertEqual((game.side, game.stands), (1, 5))


def advance_clocks(player):
    """Give the player a wait that advances both clocks without suspending the test."""
    def wait(seconds):
        player.now += seconds
        player.game.tick += seconds * 30
        return ()
    return wait


class Readings(unittest.TestCase):
    def test_front_window(self):
        """A lobby reading takes both fields from the same window, even when nothing is in front."""
        game = SimpleNamespace(top=Mock(side_effect=[("5.4", 7), (None, None)]), rows={"5.4": 3})
        first, empty = Shown(game), Shown(game)
        self.assertEqual((first.screen, first.row, empty.screen, empty.row), (7, 3, None, None))

    def test_watched_object(self):
        """Check that the roof and switch readings use the same address for the watched object.
        The player's body has a separate address."""
        game = Lobby()
        game.watched, game.memory = 7, Mock()
        game.memory.word.return_value = 100
        game.memory.bytes.side_effect = [b"\0", bytes(body.CONTROL_SIZE), bytes(body.BODY_READ_SIZE)]
        with patch.object(body, "thing", side_effect=[200, 300]) as lookup, \
                patch.object(body.Reading, "read_body"), patch.object(body.Reading, "read_ride"), \
                patch.object(body, "roof") as roof, patch.object(body, "switched") as switched:
            body.Reading(game)
        self.assertEqual(lookup.call_args.args[-1], 7)
        roof.assert_called_once_with(game.memory, 300)
        switched.assert_called_once_with(game.memory, 300)

    def test_input_records(self):
        """Button ports count from one and stick slots from zero."""
        memory = Mock()
        memory.at.return_value = 100
        game = reading.Game(memory)
        for slot in range(4):
            base = 100 + reading.INPUT_STATES + slot * reading.INPUT_STATE_SIZE
            memory.word.return_value = slot
            self.assertEqual(game.held(slot + 1, "a-button"), bool(slot))
            memory.word.assert_called_with(base + reading.INPUT_FRAMES, "<B")
            values = (-32768, 0, 32767, slot)
            memory.bytes.return_value = struct.pack("<4h", *values)
            self.assertEqual(game.sticks(slot), values)
            memory.bytes.assert_called_with(base + reading.INPUT_STATE_SIZE - 8, 8)
        memory.bytes.return_value = None
        self.assertIsNone(game.sticks(0))

    def test_pad_release(self):
        """Linux sends one report with keys first and each axis centered once, including both directions of the D-pad."""
        hands = LinuxPads.__new__(LinuxPads)
        hands.send = Mock()
        hands.release(2)
        keys = [(hands.KEY, code, 0) for code in hands.KEYS.values()]
        axes = [(hands.AXIS, code, 0) for code in (0, 1, 2, 3, 4, 5, 16, 17)]
        hands.send.assert_called_once_with(2, *keys, *axes)

    def test_pad_button(self):
        """An extra release is harmless. Unplugged pads send no updates."""
        hands = WindowsPads.__new__(WindowsPads)
        hands.states = {2: hands.State()}
        hands.tell = Mock()
        for pad, down in ((1, True), (2, True), (2, False), (2, False)):
            hands.button(pad, "a-button", down)
            self.assertEqual(hands.states[2].down, {"a-button"} if pad == 2 and down else set())
        self.assertEqual(hands.tell.call_args_list, [call(2)] * 3)

    def test_campaign_tick(self):
        """The resume check tolerates a timeout. Starting play requires a nonzero campaign tick."""
        player = Troubled.__new__(Troubled)
        player.game, player.progress, player.now = Lobby(), Mock(), 0
        player.main_row = player.row = lambda *args: ()
        player.tap = Mock()
        player.game.tick = 1
        resume, start = player.goes_on(), player.in_level()
        next(resume)
        next(start)
        player.game.state, player.game.tick, player.now = reading.CAMPAIGN, 0, 420
        with self.assertRaises(StopIteration) as stopped:
            next(resume)
        self.assertIsNone(stopped.exception.value)
        with self.assertRaisesRegex(GaveUp, "the campaign did not start"):
            next(start)
        player.game.tick = 1
        with self.assertRaises(StopIteration) as resumed:
            next(player.goes_on())
        self.assertEqual(resumed.exception.value, (player.game.map_key, 1))

    def test_rule_arguments(self):
        """Only the slow walk needs the reference speed. A press without a rule still counts."""
        player = KeyCases.__new__(KeyCases)
        player.game, player.full, player.tried = Lobby(), 2, []
        player.note, player.fault = Mock(), Mock()

        def watched(lines, by_pad):
            yield
            return [Read(speed=1)]

        player.watched = watched
        with patch("person.keyboard.Reading", return_value=Read(there=True)):
            for rule in (None, keys.slower, keys.lights):
                list(player.do("key", (), rule))
        self.assertEqual(player.tried, [("key", None), ("key", None), ("key", "the light stays off")])

    def test_mouse_log(self):
        """Read once per poll until the last mouse command appears, then reread after settling."""
        player = KeyCases.__new__(KeyCases)
        player.game, player.run, player.now, player.lines_said = Lobby(), Mock(), 0, 2
        player.say, player.note, player.judged = Mock(), Mock(), Mock()
        player.wait = lambda seconds: ()
        lines = ["key script: %d s (line %d, read 1): the mouse at" % (i, i) for i in (1, 2)]
        player.run.lines.side_effect = [[], lines[:1], lines, lines]
        with patch("person.keyboard.Reading", side_effect=[Read(across=0), Read(across=5)]):
            self.assertEqual(list(player.aims(-100, 0)), [None, None])
        player.judged.assert_called_once_with("mousex", None)

    def test_settings_directions(self):
        """Look speed follows the request. Toggles move down from row zero or unknown, up from row one."""
        player = Troubled.__new__(Troubled)
        player.game, player.expect = Lobby(), {}
        player.tap, player.note, player.fault, player.stop = Mock(), Mock(), Mock(), Mock()
        player.to_controller = player.choose = player.wait = player.take = player.press = lambda *args, **kwargs: ()
        for row, toggle in ((0, "dpad-down"), (None, "dpad-down"), (1, "dpad-up")):
            player.game.rows["5.4"] = row
            player.tap.reset_mock()
            list(player.settings(-1, True, True))
            self.assertEqual(player.tap.call_args_list, [call("dpad-up"), call(toggle), call(toggle)])

    def test_measurement_reports(self):
        """Sleep and card measurements appear once each in the event log and case summary, in order."""
        player = Troubled.__new__(Troubled)
        player.game, player.run, player.now = Mock(tick=1), Mock(told=[]), 0
        player.game.sounds.return_value = (2,)
        player.run.lines.return_value = ["sound: no sound device now", "sound: a sound device opened"]
        player.note = Mock()

        player.wait = advance_clocks(player)
        list(player.sleep("level"))
        list(player.card_gone(3, "1,2"))
        self.assertEqual([line.split()[0] for line in player.run.told], ["SLEPT", "CARD"])
        self.assertEqual(player.note.call_args_list, [call(line) for line in player.run.told])

    def test_mapping_priority(self):
        """A library in shared memory counts as a library. A named executable mapping counts as a file."""
        mappings = [(0, 4, "r-xp", "/dev/shm/code.so"), (4, 8, "r-xp", "/data"), (8, 12, "r-xp", "[stack]")]
        kinds = ("libraries and programs", "other files", "the stack and the system's own")
        self.assertEqual(addresses.kinds(mappings), {(kind, "to 64 KB"): (1, 4) for kind in kinds})

    def test_pace_result(self):
        """Use the last diagnostic if present and the status otherwise, even for a silent failure."""
        for status, lines, expected in ((0, ["ok"], None), (1, ["first", "last"], "last"), (2, [], "exit 2"),
                                        (1, [""], ""), (None, [], "the run never ended")):
            self.assertEqual(counters.fault_at(counters.PACE, status, lines, None), expected)

    def test_walk_checks_each_pad(self):
        """Two pads on the first turn move in opposite directions. Only the one with a reversed stick fails."""
        player = Troubled.__new__(Troubled)
        player.game, player.now = Lobby(), 0
        player.game.state = reading.SHARED
        player.game.sticks = Mock(return_value=(0, 32767, 0, 0))
        player.say, player.fault = Mock(), Mock()

        player.wait = advance_clocks(player)
        list(player.walk(1, [1, 3]))
        self.assertEqual(player.game.sticks.call_args_list, [call(0), call(2)])
        player.fault.assert_called_once_with("gamepad 3's stick reads (0, 32767) where it is at 0 -1")

    def test_blocked_folder_action(self):
        """The player can start the blocked-save test while keeping the log directory in folder."""
        player = Troubled.__new__(Troubled)
        player.folder = "logs"
        player.begin = lambda kept: ["begin"]
        self.assertEqual(next(player.test_blocked_folder(None)), "begin")
        self.assertEqual(player.folder, "logs")

    def test_reconnect_buttons(self):
        """An unrelated entry at the front of the gamepad table must leave all three reconnect checks in place."""
        player = KeyCases.__new__(KeyCases)
        player.run, player.now = Mock(), 0
        player.asked_for = Mock(side_effect=[[1], []])
        player.say = Mock()
        player.wait = lambda seconds: ()
        player.both_kinds = lambda: ()
        player.one_by_one = lambda actions: ()
        player.do = lambda name, lines, rule, by_pad: [name]
        with patch("person.keyboard.BY_PAD", (presses.BY_PAD[-1], *presses.BY_PAD[:-1])):
            self.assertEqual(list(player.pad_pulled()), ["left trigger", "white", "a"])
