"""Check the menu runner, the home network relay and the host test program.

Start with OnlineTools for the relay, menu choices and fighting tests.
These tests use made-up screens, memory and packets. HostChecks tests
how the host program restarts in a private network and checks warnings.

Run python3 port/online/online_tools_test.py without a game or network.
"""
import contextlib
import io
import struct
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, call, patch

import home_network_test
import menu_fight
import menu_plans
import menu_report
import menu_screens
import online_host_test
from menu_copies import Copy, png_of_bmp
from menu_planner import Planner
from menu_screens import DIALOG_END_GAME, DIALOG_LEAVE, PROFILE_LIST, RESULTS_SCREEN, SESSION_POST_GAME


class OnlineTools(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.copy = Copy("client", None, folder.name)
        self.pad = self.folder / "pad"
        self.plan = Planner(self.copy, [("profile",)], self.pad)

    def test_relay_both_directions(self):
        host, client = 11, 18
        ready = [([client, host], [], []), InterruptedError]
        with patch.object(home_network_test.select, "select", side_effect=ready), \
                patch.object(home_network_test.os, "read", side_effect=[b"join", b"answer"]) as read, \
                patch.object(home_network_test.os, "write") as write:
            with self.assertRaises(InterruptedError):
                home_network_test.forward_packets([host, client])
        self.assertEqual(read.call_args_list, [call(client, 65536), call(host, 65536)])
        self.assertEqual(write.call_args_list, [call(host, b"join"), call(client, b"answer")])

    def test_stderr(self):
        with patch("menu_copies.time.time", return_value=12):
            self.copy.reader(io.BytesIO(b"one\r\ntwo\xff"), 10)
        self.assertEqual(self.copy.lines, [(2, "one\r"), (2, "two\ufffd")])
        self.assertEqual((self.folder / "stderr.txt").read_bytes(), b"    2.00 one\r\n    2.00 two\xef\xbf\xbd\n")

    def test_desktop_stderr(self):
        # Split a multibyte character across reads, then finish without a newline.
        path = self.folder / "desktop"
        first = "x" * 65535 + "\u00e9"
        path.write_bytes((first + "\r\n\nlast\r").encode())
        self.copy.proc = SimpleNamespace(poll=lambda: 0)
        with patch("menu_copies.time.time", side_effect=[13, 14]):
            self.copy.follower(path, 10)
        self.assertEqual(self.copy.lines, [(3, first), (3, ""), (4, "last")])
        self.assertEqual((self.folder / "stderr.txt").read_text(), "    3.00 %s\n    3.00 \n    4.00 last\n" % first)

    def test_picture_header(self):
        bmp_header, pixel_bytes = 54, 4
        bmp = bytearray(bmp_header + pixel_bytes)
        bmp[:2] = b"BM"
        struct.pack_into("<I4xii2xH", bmp, 10, bmp_header, 1, -1, pixel_bytes * 8)
        width, height, depth, rgb = 1, 1, 8, 2
        compression, filtering, interlace = 0, 0, 0
        expected = (width, height, depth, rgb, compression, filtering, interlace)
        self.assertEqual(struct.unpack_from(">IIBBBBB", png_of_bmp(bmp), 16), expected)
        self.assertIsNone(png_of_bmp(bmp[:-1]))

    def test_title_steps(self):
        prefix = [("press", "c_press_start_screen", "start-button", 3), ("profile",)]
        self.assertEqual(menu_plans.PLANS["title-profile"], prefix + [("stay", 60)])
        self.assertEqual(menu_plans.TO_MAIN_MENU, prefix + [("accounts", None, "a-button", 2)])

    def test_lobby_steps(self):
        browser = "c_network_squad_browser_screen"
        for name, plan in menu_plans.PLANS.items():
            if name.startswith("system-link-host"):
                self.assertEqual(plan[6], ("press", browser, "a-button", 2))
            if name.startswith("system-link-join"):
                self.assertEqual(plan[6:8], [("after", "host", "c_session_lobby_screen", 20), ("join", browser)])
        self.assertEqual(menu_plans.HOST_GAME[0], ("after", "*", "=state 1", 10))

    def test_results_after_host_quits(self):
        args = SimpleNamespace(games=2, fight=True)
        steps = menu_plans.games_without_the_host("client", args, "host", ["other", "client"])
        results = ("results-any", menu_plans.RESULTS_SECONDS + menu_plans.QUIT_STAGGER)
        self.assertEqual(steps[3:5], [("wait", RESULTS_SCREEN, SESSION_POST_GAME), results])
        self.assertEqual(steps[-2:], [("fight",), results])

    def test_combined_taps(self):
        self.plan.join_asked(2, [])
        self.plan.profile_down(3, [])
        self.assertEqual(self.pad.read_text(), "tap dpad-down a-button\n" * 2)
        self.assertEqual(self.plan.notes, [
            (2, "tap dpad-down a-button (join 1: the game under the first item)"),
            (3, "tap dpad-down a-button (step 1, the list of profiles: the item under the first)")])

    def start_scroll(self):
        view = dict(items=[dict(index=1, name="first", account="")], data=2, focus=0)
        self.plan.read_list = lambda: view
        self.plan.profile_name = "second"
        self.plan.profile_step(0, [PROFILE_LIST], True)
        return view

    def test_create_profile(self):
        create = dict(index=None, name="create new profile", account="")
        saved = dict(index=1, name="first", account="")
        view = dict(items=[create, saved, create], focus=1, data=3)
        self.plan.profile_want = "new"
        self.plan.read_list = lambda: view
        self.plan.guest = [0, "asked", 0, 1]
        self.plan.since = 0
        self.assertEqual(self.plan.profile_target(view), (0, None))
        self.plan.guest_picks(10, [PROFILE_LIST], {}, True, True, None)
        view.update(items=[saved], focus=0, data=1)
        self.assertIn('no "create new profile"', self.plan.profile_target(view)[1])
        self.plan.guest_picks(20, [PROFILE_LIST], {}, True, True, None)
        self.assertEqual(self.pad.read_text(), "pad 2 tap dpad-up\npad 2 tap a-button\n")

    def test_cached_profile(self):
        cached = dict(index=(1 << 21) | 3, name="Default", account="")
        saved = dict(cached, index=3)
        view = dict(items=[cached, saved], focus=0, data=2)
        self.plan.profile_want = "kept"
        self.assertEqual(self.plan.profile_target(view), (1, None))
        self.assertIn("the game's own, cached 2097155", menu_screens.ProfileList.describe(view))
        for item, expected in ((cached, "the game's own cached profile 2097155"), (saved, "file 3")):
            self.plan.profile_item = item
            self.assertIn(expected, menu_report.describe_profile(self.plan))

    def test_unread_named_profile(self):
        self.plan.profile_name = "first"
        self.plan.read_list = lambda: None
        self.plan.profile_step(0, [PROFILE_LIST], True)
        self.assertEqual(self.plan.stopped, 1)
        self.assertFalse(self.pad.exists())

    def test_selection_after_signin_cancel(self):
        # After returning through the title, the focus may be on a different saved profile.
        items = [dict(index=1, name="first", account=""), dict(index=2, name="second", account="")]
        self.plan.profile_want = "kept"
        self.plan.profile_item = items[0]
        self.plan.profile = ["retitle", [menu_plans.PROFILE_TITLE], 0, 1]
        self.plan.read_list = lambda: dict(items=items, focus=1, data=2)
        self.plan.profile_step(1, [PROFILE_LIST], True)
        self.plan.profile_step(2, [PROFILE_LIST], True)
        self.assertTrue(self.plan.profile_retaken)
        self.assertEqual(self.plan.profile_item, items[1])
        self.assertEqual(self.pad.read_text(), "press a-button 2\n")

    def test_profile_scroll(self):
        view = self.start_scroll()
        view["focus"] = None
        self.plan.profile_step(menu_plans.MOVE_WAIT - 1, [PROFILE_LIST], True)
        self.plan.profile_step(menu_plans.MOVE_WAIT, [PROFILE_LIST], True)
        view["focus"] = 0
        view["items"][0].update(index=2, name="second")
        self.plan.profile_step(menu_plans.MOVE_WAIT + 1, [PROFILE_LIST], False)
        self.assertEqual(self.pad.read_text(), "tap dpad-down\ntap dpad-down\npress a-button 2\n")
        self.assertEqual(self.plan.profile_moves, 1)
        self.assertEqual(self.plan.profile_item["index"], 2)

    def test_profile_timeout(self):
        self.start_scroll()
        for i in range(1, menu_plans.PRESSES + 1):
            self.plan.profile_step(i * menu_plans.MOVE_WAIT, [PROFILE_LIST], True)
        self.assertEqual(self.pad.read_text(), "tap dpad-down\n" * menu_plans.PRESSES)
        self.assertEqual(self.plan.stopped, 1)
        self.assertIn("the focus did not move after 8 taps", self.plan.notes[-1][1])

    def test_leave_or_stay(self):
        view = dict(number=DIALOG_LEAVE, default=1, focus=0,
                    items=[dict(choice=1, name="stay"), dict(choice=0, name="leave")])
        self.plan.since = 0
        self.plan.read_choice = lambda: view
        self.plan.results_dialog(4)
        self.plan.answer_leaving(5, 0)
        view["focus"] = 1
        self.plan.answer_leaving(6, 0)
        self.assertEqual(self.pad.read_text(), "tap b-button\ntap dpad-down\ntap a-button\n")
        view["number"] = DIALOG_END_GAME
        self.assertEqual(self.plan.dialog_target(7, view, False)[0], 1)
        view["items"].pop()
        self.assertEqual(self.plan.dialog_target(8, view, False), (None, None))
        self.assertEqual(self.plan.stopped, 1)

    def test_unexpected_dialog(self):
        view = dict(number=DIALOG_END_GAME, default=0, focus=0, items=[dict(choice=0, name="end")])
        for leave in (True, False):
            plan = Planner(self.copy, [("leave-results", 0)], self.pad)
            plan.since = 0
            plan.read_choice = lambda: view
            if leave:
                plan.answer_leaving(5, 0)
            else:
                plan.results_dialog(5)
            self.assertEqual(plan.stopped, 1)
            self.assertIn("not the results' question", plan.notes[-1][1])
            self.assertFalse(self.pad.exists())

    def test_menu_choice_retries_are_shared(self):
        main = ["c_main_menu_screen"]
        plan = Planner(self.copy, [("menu", 3), ("expect", "browser", 2)], self.pad)
        for _ in range(3):
            plan.index = 1
            plan.expect_step(1, main, True, "browser", 2)
            self.assertEqual(plan.index, 0)
            self.assertIsNone(plan.stopped)
        plan.menu = ["chosen", main, 1]
        plan.menu_step(2, ["c_settings_screen"], {}, 3, True)
        self.assertEqual(plan.stopped, 1)
        self.assertEqual(plan.menu_choice_failures, 4)

    def test_retry_last_menu(self):
        plan = Planner(self.copy, [("menu", 0), ("menu", 3), ("expect", "browser", 2), ("join", "browser")], self.pad)
        main = ["c_main_menu_screen"]
        plan.index = 2
        plan.expect_step(1, main, True, "browser", 2)
        self.assertEqual(plan.index, 1)
        plan.join = ["failed", [], 0]
        plan.index = 3
        plan.join_step(2, main, {}, "browser", True)
        self.assertEqual(plan.index, 1)

    def test_wide_text(self):
        for raw, size, expected in ((b"", 0, ""), ("é\0x".encode("utf-16-le"), 3, "é"),
                                    (b"A\0B\0C\0", 2, "AB"), (b"\x00\xd8", 1, "\ufffd")):
            self.assertEqual(menu_screens.read_wide_text(b"xx" + raw, 2, size), expected)

    def test_session_marks(self):
        self.assertIsNone(menu_screens.session_state({"=leads": 0}))
        self.assertEqual(menu_screens.session_state({"=leads": 0, "=state 3": 5}), 3)

    def test_linux_stack_and_steps(self):
        frame = "port link: frame 0x%08x"
        self.copy.lines = [(1, frame % 1), (2, "port link: signal 0x0000000b at 0x00000040, address 0x00000000"),
                           (2, frame % 17), (2, frame % 18), (3, "unrelated"), (3, frame % 33), (3, frame % 17),
                           (4, "port runtime: gamepad script: start")]
        names = SimpleNamespace(where={16: "one", 17: "one", 32: "two", 64: "here"}.__getitem__)
        lines = menu_report.summarise(self.copy, names, 10)
        self.assertIn("  frame chain: one <- two <- one", lines)
        self.assertIn("  gamepad script steps: 1", lines)
        self.assertIn("        4.0 s  start", lines)

    def test_mesh_layers(self):
        mesh = menu_fight.Mesh()
        self.assertEqual(mesh.layers(-201, -199.75), 0b111)
        self.assertEqual(mesh.layers(-199, -200), 0)
        corners = [(0, 0, -199.75), (1, 0, -199.75), (1, 1, -199.75), (0, 1, -199.75)]
        mesh.share([([(corners, (0, 0, 1))], None)])
        self.assertEqual(mesh.solid[0, 0], 0b100)
        self.assertFalse(mesh.clear((0, 0, -199.75), (1, 1, -199.75)))
        self.assertTrue(mesh.clear((0, 0, -199.5), (1, 1, -199.5)))

    def test_mesh_with_its_own_origin(self):
        # The campaign planners set layer zero close to the part that they search.
        mesh = menu_fight.Mesh()
        mesh.low = 9.0
        self.assertEqual(mesh.layers(8, 9.25), 0b111)
        corners = [(0, 0, 9.25), (1, 0, 9.25), (1, 1, 9.25), (0, 1, 9.25)]
        mesh.lay([(corners, (0, 0, 1))], None)
        self.assertEqual(mesh.solid[0, 0], 0b100)
        self.assertFalse(mesh.clear((0, 0, 9.25), (1, 1, 9.25)))
        self.assertTrue(mesh.clear((0, 0, 9.5), (1, 1, 9.5)))

    def test_instance_limits(self):
        memory = Mock()
        memory.pointer.return_value = memory.word.return_value = 0
        memory.bytes.return_value = bytes(menu_fight.INSTANCE_SIZE)
        with patch.object(menu_fight.Mesh, "polygons", return_value=[]), patch.object(menu_fight.Mesh, "share"):
            for count, expected in ((-1, 0), (0, 0), (1, 1), (4097, 4096)):
                memory.get.return_value = (count, 0)
                self.assertEqual(menu_fight.Mesh(memory).instances, expected)
            memory.get.return_value = (3, 0)
            memory.bytes.side_effect = [bytes(menu_fight.INSTANCE_SIZE), None]
            self.assertEqual(menu_fight.Mesh(memory).instances, 1)

    def test_mesh_record_limit(self):
        memory = Mock()
        plane_count, plane_address = 199999, 1
        faces, edges, vertices = (200000, 2), (0, 3), (-1, 4)
        bytes_per_plane = 16
        memory.get.side_effect = [(plane_count, plane_address), faces, edges, vertices]
        memory.bytes.return_value = None
        self.assertEqual(menu_fight.Mesh.polygons(memory, 0), [])
        memory.bytes.assert_called_once_with(plane_address, plane_count * bytes_per_plane)

    def test_mesh_slope_overlap(self):
        mesh = menu_fight.Mesh()
        seen = []
        mesh.level = lambda corners, normal: seen.append(("level", normal[2]))
        mesh.steep = lambda corners: seen.append(("steep", corners[0]))
        matrix = (2, 0, 1, 0, -1, 0, 0, 0, 0, 1, 10, 20, 30)
        mesh.lay([([(1, 2, 3)], (0, 0, z)) for z in (0.35, -0.95)], matrix)
        self.assertEqual(seen, [("level", 0.35), ("steep", [6, 22, 36]), ("level", -0.95)])

    def test_player_and_ammunition(self):
        # Supply one player, a unit in slot 2 and its weapon in slot 3.
        data = bytearray(0x2000)
        memory = menu_fight.Memory.__new__(menu_fight.Memory)
        memory.symbols = {name: 4 * i for i, name in enumerate(menu_fight.SYMBOLS)}
        pool, local, objects, control = 0x100, 0x200, 0x300, 0x400
        players, headers, unit, weapon = 0x500, 0x600, 0x800, 0x1000
        for name, address in (("g_player_records", pool), ("g_local_player_assignments", local),
                              ("g_object_headers", objects), ("g_player_control_globals", control)):
            struct.pack_into("<I", data, memory.symbols[name], address)
        struct.pack_into("<I", data, pool + menu_fight.POOL_HIGH_WATER, 1)
        struct.pack_into("<I", data, pool + menu_fight.POOL_DATA, players)
        struct.pack_into("<I", data, local + menu_fight.FIRST_LOCAL_PLAYER, 0x10000)
        struct.pack_into("<I", data, objects + menu_fight.POOL_DATA, headers)
        struct.pack_into("<H", data, players, 1)
        struct.pack_into("<I", data, players + menu_fight.PLAYER_UNIT, 0x80010002)
        for slot, address in ((2, unit), (3, weapon)):
            struct.pack_into("<I", data, headers + slot * menu_fight.HEADER_SIZE + menu_fight.HEADER_OBJECT, address)
        struct.pack_into("<f", data, unit + menu_fight.OBJECT_BODY, 0.75)
        struct.pack_into("<4i", data, unit + menu_fight.UNIT_WEAPONS, 0x10003, -1, -1, -1)
        struct.pack_into("<2h", data, weapon + menu_fight.WEAPON_ROUNDS, 7, 5)
        fighter = menu_fight.Fighter(self.copy, {}, self.pad, fires=False)
        fighter.memory = memory
        memory.file = io.BytesIO(data)
        self.assertTrue(fighter.look_round())
        self.assertEqual((fighter.players[0].body, fighter.rounds), (0.75, 12))
        memory.file.truncate(unit + menu_fight.OBJECT_BODY + 4)  # a partial vitality record
        self.assertIsNone(fighter.player(0, players).at)

        # A missing middle slot must leave the later player's original index intact.
        third = players + 2 * menu_fight.PLAYER_SIZE
        struct.pack_into("<I", data, pool + menu_fight.POOL_HIGH_WATER, 3)
        struct.pack_into("<H", data, third, 1)
        struct.pack_into("<i", data, third + menu_fight.PLAYER_UNIT, -1)
        memory.file = io.BytesIO(data)
        with patch.object(fighter, "player", wraps=fighter.player) as read:
            self.assertTrue(fighter.look_round())
            self.assertEqual(list(fighter.players), [0, 2])
            self.assertEqual(read.call_args_list, [call(i, players) for i in range(3)])


class HostChecks(unittest.TestCase):
    def test_private_restart(self):
        for arguments in ([], ["unexpected"], ["--alone", "extra"]):
            with patch.object(online_host_test.sys, "argv", ["test"] + arguments), \
                    patch.object(online_host_test.subprocess, "run") as run:
                run.return_value.returncode = 7
                self.assertEqual(online_host_test.main(), 7)
                run.assert_called_once_with(["unshare", "-Urn", online_host_test.sys.executable,
                                             online_host_test.__file__, "--alone"])

    def test_warnings(self):
        player = Mock()
        with patch.object(online_host_test, "copy", return_value=contextlib.nullcontext(player)), \
                contextlib.redirect_stdout(io.StringIO()) as output:
            for text, ok in (("a\nb", True), ("b\na", False), ("a\nb\nb", False), ("a\nb private", False)):
                player.communicate.return_value = ("", text)
                self.assertEqual(online_host_test.check_warnings({}, ["a", "b"], "case", "private"), ok)
            self.assertEqual(output.getvalue().count("FAIL: case:"), 3)


if __name__ == "__main__":
    unittest.main()
