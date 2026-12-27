"""Check the scripted player's choices and the made-up game's responses without a running game.

From port/longrun run python3 -B -m unittest tests.test_actions.
"""

import struct
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, call, patch

from keys import KeyCases
from person import body
from person.things import Things
from person.vehicles import FLIES, TUMBLES, Vehicles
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
        self.assertEqual(list(player.ride()), [True, False, False, True, True, False, False, False])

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
        self.assertEqual(memory.bytes.call_args_list, [call(motion + FLIES, 8), call(vehicle + 0x70, 12)])
        self.assertEqual(memory.poke.call_args_list, [call(motion + FLIES + 8, struct.pack("<f", 4)),
                                                     call(motion + TUMBLES, struct.pack("<3f", 0, 2, 0))])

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
