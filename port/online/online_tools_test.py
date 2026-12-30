"""Check the Python tools for test builds, menus, network relays and host tests.

BuildNames checks how builds handle a failed symbol lookup. PartsHeaders
checks how the full house and system link tests select headers with --online.
Only the check for direct and nested header overrides needs clang++.
It stops at compilation.

HomeNetwork checks shared PCs and the relay in home_network_test.py. MenuPlans checks
which steps to take and PlannerSteps checks how the runner takes them.
CopyFiles, ScreenReaders, MenuReport and Fighting check the other menu tools.
WalkChecks holds the walks that some tests leave out against the texts of the game test's checks.
These tests use made-up screens, memory and packets. HostChecks tests
how online_host_test.py restarts in a private network and checks warnings.

Run python3 port/online/online_tools_test.py without a game or network.
"""
import contextlib
import io
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, call, patch

import build_test
import build_test_windows
import code_addresses
import home_network_test
import menu_copies
import menu_fight
import menu_plans
import menu_report
import menu_run
import menu_screens
import network_away_test
import online_host_test
from menu_copies import PROFILE_FILE_ACCOUNT, PROFILE_FILE_NAME, Copy, png_of_bmp, profile_accounts
from menu_end_steps import END_STEP_TAPS
from menu_planner import Planner
from menu_screens import (
    DIALOG_END_GAME, DIALOG_LEAVE, PROFILE_LIST, RESULTS_SCREEN, SESSION_IN_GAME, SESSION_MARK, SESSION_POST_GAME)


class WithFolder(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)


class CodeAddresses(WithFolder):
    def test_relocated_windows_code(self):
        image = str(self.folder / "sample.exe")
        (self.folder / "sample.map").write_text(""" Preferred load address is 00500000
 0001:00000000 00000020H .data DATA
 0002:00000000 00000020H .text CODE
 0003:00000000 00000020H .other CODE
 0001:00000000 _data 00501000 sample.obj
 0002:00000000 _first 00502000 sample.obj
 0003:00000000 _second 00503000 sample.obj
""")
        report = code_addresses.namer(image, 0x700000)
        self.assertEqual(report(0x701000), "0x00701000 ? +0x0")
        self.assertEqual(report(0x702003), "0x00702003 _first +0x3")
        self.assertEqual(report(0x703005), "0x00703005 _second +0x5")
        self.assertEqual(menu_screens.Names(image).where(0x503005), "second+0x5")

    def test_elf_function_with_spaces(self):
        nm = "00001000 W draw(int, float)\n00001008 D other\n"
        with patch.object(code_addresses.subprocess, "run", return_value=SimpleNamespace(stdout=nm)):
            report = code_addresses.namer("sample.elf")
        self.assertEqual(report(0x1009), "0x00001009 draw(int, float) +0x9")


class BuildNames(WithFolder):
    def test_failed_name_reader(self):
        build = SimpleNamespace(env={}, out=self.folder, probe=None, args=SimpleNamespace(windows_library="msvcrt"))
        windows = build_test_windows.WindowsBuild(build)
        windows.tools = {"nm": "nm"}
        missing = str(self.folder / "missing.o")
        with self.subTest("host"), self.assertRaisesRegex(SystemExit, "missing.o"):
            build_test.names_of(build, ["-u"], [missing])
        with self.subTest("Windows"), self.assertRaisesRegex(SystemExit, "missing.o"):
            windows.names(missing, defined=True)


class PartsHeaders(WithFolder):
    scripts = ("full_house_plans_test.py", "system_link_game_parts_test.py")

    def build(self, script, online):
        return subprocess.run([sys.executable, Path(build_test.HERE) / script,
                               "--online", online, "--tag", self.folder / "out"], capture_output=True, text=True)

    def test_missing_online_folder(self):
        for script in self.scripts:
            with self.subTest(script=script):
                result = self.build(script, self.folder / "missing")
                self.assertEqual(result.returncode, 2)
                self.assertIn("--online", result.stderr)

    @unittest.skipUnless(shutil.which("clang++"), "needs clang++ to read the test headers")
    def test_online_overrides_nested_headers(self):
        here = Path(build_test.HERE)
        # Both tests include test_output.h directly and voice_heard_test.h
        # through a voice header. Stop at compilation even on a broken build.
        for name in ("test_output.h", "voice_heard_test.h"):
            (self.folder / name).write_text((here / name).read_text() + "\n#error selected " + name + "\n")
        for script in self.scripts:
            with self.subTest(script=script):
                result = self.build(script, self.folder)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn("selected test_output.h", result.stdout)
                self.assertIn("selected voice_heard_test.h", result.stdout)


class HomeNetwork(WithFolder):
    def test_shared_pc_layouts(self):
        layouts = home_network_test.LAYOUTS
        shared = {"two-copies", "two-copies-virtual"}
        self.assertEqual({name for name, layout in layouts.items() if layout.one_pc}, shared)
        self.assertEqual({name for name, layout in layouts.items() if layout.cards["client"] is None}, shared)
        self.assertFalse(home_network_test.Layout("client without cards", [], []).one_pc)

    def test_tunnel_host_description(self):
        layout = home_network_test.LAYOUTS["tunnel-host"]
        self.assertEqual(set(layout.settings), {"host"})
        self.assertIn("only the host names the client", layout.about)

    def check_wine_prefix(self, layout, windows, prefix_name):
        args = SimpleNamespace(on_windows=windows, trace=False, wine_folder=self.folder)
        game = Mock()
        game.wine_command.return_value = ("wine", None, None)
        game.copy_environment.return_value = {}
        game.end_of.return_value = game.wait_windows.return_value = 0
        game.output_of.side_effect = [
            "port online:  call ignored\nport online: +12\nport online:  ready\n1 of 1 checks pass",
            "port online:  43\nport online: joined\n1 of 1 checks pass"]
        with patch.object(home_network_test, "whole_game", game), \
                patch.object(home_network_test, "make_network", return_value=dict(host=1, client=1)), \
                patch.object(home_network_test, "private_network") as network, \
                patch.object(home_network_test.subprocess, "run") as wait, contextlib.redirect_stdout(io.StringIO()) as output:
            network.enter.return_value = []
            programs = {"windows": "game.exe", "posix": "game"}
            self.assertTrue(home_network_test.play(args, programs, layout, self.folder / layout))
        prefix = str(self.folder / prefix_name)
        self.assertEqual([c.args[2].get("WINEPREFIX") for c in game.start_copy.call_args_list],
                         [prefix if copy in windows else None for copy in ("host", "client")])
        wait.assert_called_once()
        self.assertEqual(wait.call_args.kwargs["env"]["WINEPREFIX"], prefix)
        self.assertEqual(output.getvalue(), "  not found\n  host says:  ready\n  client says: joined\n")

    def test_shared_wine_prefix_and_log(self):
        self.check_wine_prefix("two-copies", ["host", "client"], "host")

    def test_windows_client_on_one_pc(self):
        for layout in ("two-copies", "two-copies-virtual"):
            with self.subTest(layout=layout):
                self.check_wine_prefix(layout, ["client"], "client")

    def test_layout_results(self):
        names = "one-card,no-broadcasts,tunnel-host,firewall-host"
        out = io.StringIO()
        with patch.object(home_network_test.sys, "argv", ["test", "--only", names]), \
                patch.object(home_network_test, "build", return_value={}), \
                patch.object(home_network_test.shutil, "rmtree"), \
                patch.object(home_network_test.test_witness, "Witness") as witness, \
                patch.object(home_network_test.private_network, "start_again", side_effect=[0, 0, 1, 1]), \
                contextlib.redirect_stdout(out):
            witness.return_value.__enter__.return_value.saw_a_hold_up.return_value = False
            self.assertEqual(home_network_test.main(), 1)
        self.assertEqual(out.getvalue().splitlines()[1::2], [
            "one-card: they meet: pass", "no-broadcasts: they do not meet: pass",
            "tunnel-host: FAIL", "firewall-host: FAIL"])

    def test_relay_both_directions(self):
        host, client = 11, 18
        ready = [([client, host], [], []), InterruptedError]
        with patch.object(home_network_test.select, "select", side_effect=ready), \
                patch.object(home_network_test.os, "read", side_effect=[b"join", b"answer"]) as read, \
                patch.object(home_network_test.os, "write") as write:
            with self.assertRaises(InterruptedError):
                home_network_test.forward_packets([host, client])
        packet_room = 65536
        self.assertEqual(read.call_args_list, [call(client, packet_room), call(host, packet_room)])
        self.assertEqual(write.call_args_list, [call(host, b"join"), call(client, b"answer")])


class WalkChecks(unittest.TestCase):
    def test_each_text_is_a_check_of_the_game_test(self):
        """Each of network_away_test.WALKS is in the text of a check. One that no check prints any more leaves nothing out,
        and the test then fails for a walk that only the network set apart."""
        source = Path(network_away_test.HERE, "system_link_game_test_map.h").read_text()
        for words in network_away_test.WALKS:
            with self.subTest(words):
                self.assertTrue(re.search(r"\bcheck\([^;]*\"[^\"\n]*%s" % re.escape(words), source), "no check has this text")


class WithCopy(WithFolder):
    def setUp(self):
        super().setUp()
        self.copy = Copy("client", None, str(self.folder))
        self.pad = self.folder / "pad"


class CopyFiles(WithCopy):
    def test_stderr(self):
        with patch("menu_copies.time.time", return_value=12):
            self.copy.reader(io.BytesIO(b"one\r\ntwo\xff"), 10)
        self.assertEqual(self.copy.lines, [(2, "one\r"), (2, "two\ufffd")])
        self.assertEqual((self.folder / "stderr.txt").read_bytes(), b"    2.00 one\r\n    2.00 two\xef\xbf\xbd\n")

    def test_desktop_stderr(self):
        # Split a multibyte character across reads, then finish without a newline.
        path = self.folder / "desktop"
        read_size = 65536
        first = "x" * (read_size - 1) + "\u00e9"
        path.write_bytes((first + "\r\n\nlast\r").encode())
        self.copy.proc = SimpleNamespace(poll=lambda: 0)
        with patch("menu_copies.time.time", side_effect=[13, 14]):
            self.copy.follower(path, 10)
        self.assertEqual(self.copy.lines, [(3, first), (3, ""), (4, "last")])
        self.assertEqual((self.folder / "stderr.txt").read_text(), "    3.00 %s\n    3.00 \n    4.00 last\n" % first)

    def test_desktop_stderr_at_exit(self):
        path = self.folder / "desktop"
        path.touch()

        def finish():
            if not path.stat().st_size:
                path.write_bytes(b"last\xff\r\npartial\xff\r")
            return 0

        self.copy.proc = SimpleNamespace(poll=finish)
        with patch("menu_copies.time.time", side_effect=[13, 14]):
            self.copy.follower(path, 10)
        self.assertEqual(self.copy.lines, [(3, "last\ufffd"), (4, "partial\ufffd")])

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

    def test_snapshot_count(self):
        (self.folder / "frames").mkdir()
        bmp = self.folder / "frame.bmp"
        with patch.object(menu_copies, "png_of_bmp", side_effect=[None, b"png"]), \
                patch("menu_copies.time.time", return_value=15):
            bmp.write_bytes(b"partial")
            menu_copies.snapshot(self.copy, 10)
            bmp.write_bytes(b"complete")
            menu_copies.snapshot(self.copy, 10)
            menu_copies.snapshot(self.copy, 10)
        self.assertEqual(self.copy.snapshots_kept, 1)
        self.assertEqual((self.folder / "frames" / "0001-0005.0s.png").read_bytes(), b"png")

    def test_frame_times(self):
        symbols = [(0, "b", "menu_pad_reads"), (4, "R", "menu_pad_reads")]
        with patch.object(menu_copies, "image_symbols", return_value=(symbols, 0)):
            times = menu_copies.FrameTimes("game")
        self.copy.memory = lambda: (1, 4)
        for t, data in [(0, b""), (1, b"abc"), (2, struct.pack("<I", 10)), (4, struct.pack("<I", 18))]:
            with patch("menu_copies.open", return_value=io.BytesIO(b"skip" + data)):
                times.look(self.copy, t)
        self.assertEqual(times.samples, {"client": [(2, 10), (4, 18)]})
        self.assertEqual(times.lines("client", [(2, 4, "joined", ["host"])]), [
            "  frame times (the game's reads of its gamepad, one a frame): 8 frames from 2 to 4 s, 0.25 s a frame",
            "    each minute from 2 s: 0.25",
            "    join from 2.0 to 4.0 s (joined): 8 frames here, 0.25 s a frame; host 0 frames, - s a frame"])
        times.samples["client"] = [(2, 10), (2, 11)]
        self.assertTrue(times.lines("client")[0].endswith("- s a frame"))

    def test_watch_bytes_and_pointers(self):
        symbols = [(0, "R", "value"), (4, "D", "next")]
        with patch.object(menu_copies, "image_symbols", return_value=(symbols, 0)):
            watch = menu_copies.Watch("game", ["value:4", "next->0:5", "next->4:4"])
        self.copy.memory = lambda: (1, 4)
        data = bytearray(menu_screens.MIN_POINTER + 8)
        struct.pack_into("<II", data, menu_screens.MIN_POINTER, 22, 33)

        def open_file(path, mode, **options):
            return io.BytesIO(data) if mode == "rb" else open(path, mode, **options)

        # Relocate symbols only. A change in the fifth byte counts even though only the first word prints.
        for t, pointer in enumerate([menu_screens.MIN_POINTER - 1, menu_screens.MIN_POINTER, menu_screens.MIN_POINTER]):
            struct.pack_into("<II", data, 4, 11, pointer)
            if t == 2:
                data[-4] += 1
            with patch("menu_copies.open", open_file):
                watch.look(self.copy, t)
        self.assertEqual((self.folder / "watch.txt").read_text().splitlines(), [
            "     0.0 value:4 0000000b", "     0.0 next->0:5 (null)", "     0.0 next->4:4 (null)",
            "     1.0 next->0:5 00000016", "     1.0 next->4:4 00000021",
            "     2.0 next->0:5 00000016", "     2.0 next->4:4 00000022"])

    def test_watch_stops_at_read_error(self):
        with patch.object(menu_copies, "image_symbols", return_value=([(0, "B", "value")], 0)):
            watch = menu_copies.Watch("game", ["value:4", "value+4:4", "value+8:4"])
        self.copy.memory = lambda: (1, 0)
        memory = Mock()
        memory.read.side_effect = [b"abcd", OSError]
        with patch("menu_copies.open", side_effect=[contextlib.nullcontext(memory), io.StringIO()]):
            watch.look(self.copy, 0)
        self.assertEqual(watch.last, {("client", "value:4"): b"abcd"})
        self.assertEqual(memory.seek.call_args_list, [call(0), call(4)])

    def test_profile_files(self):
        # A full name touches the account field. Ignore the incomplete middle file.
        for slot, name, account in (("a", "é" * 32, b"0123456789abcdef"), ("b", "short", b"x"),
                                    ("c", "last\0ignored", b"\xff\0".ljust(16, b"x"))):
            folder = self.folder / "u" / slot
            folder.mkdir(parents=True)
            settings = bytes(PROFILE_FILE_NAME)
            name_field = name.encode("utf-16-le").ljust(PROFILE_FILE_ACCOUNT - PROFILE_FILE_NAME, b"\0")
            (folder / "profile").write_bytes(settings + name_field + account)
        self.assertEqual(profile_accounts(self.folder), [("é" * 32, "0123456789abcdef"), ("last", "\ufffd")])


class MenuPlans(unittest.TestCase):
    def test_title_steps(self):
        prefix = [("press", "c_press_start_screen", "start-button", 3), ("profile",)]
        self.assertEqual(menu_plans.PLANS["title-profile"], prefix + [("stay", 60)])
        self.assertEqual(menu_plans.TO_MAIN_MENU, prefix + [("accounts", None, "a-button", 2)])

    def test_steps_from_browser_to_lobby(self):
        browser_step = len(menu_plans.TO_SYSTEM_LINK)
        browser = "c_network_squad_browser_screen"
        for name, plan in menu_plans.PLANS.items():
            if name.startswith("system-link-host"):
                self.assertEqual(plan[browser_step], ("press", browser, "a-button", 2))
            if name.startswith("system-link-join"):
                self.assertEqual(plan[browser_step:browser_step + 2], [
                    ("after", "host", "c_session_lobby_screen", 20), ("join", browser)])
        self.assertEqual(menu_plans.HOST_GAME[0], ("after", "*", "=state 1", 10))

    def test_copy_plan_uses_session_order(self):
        scripts = {"host": "system-link-host-game-end", "first": "system-link-join-game-end",
                   "last": "system-link-join-game-end"}
        args = SimpleNamespace(root_from=None, games=1, fight=False, review=False, pause_look=False,
                               leave=[], quit=["host"], last_stay=0)
        with tempfile.TemporaryDirectory() as folder:
            copy = menu_run.make_copy(args, "last", scripts, folder, {"first": 1}, {"last": 1})
        steps = copy.planner.steps
        sign_in = steps.index(("press", menu_plans.SIGN_IN_SCREEN, "a-button", 2))
        self.assertEqual(steps[sign_in - 1], ("make-guests",))
        self.assertIn(("guests",), steps)
        self.assertIn(("after", "host", "=left", menu_plans.QUIT_AFTER + menu_plans.QUIT_STAGGER), steps)
        self.assertEqual(steps[-1], ("stay", 0))

    def test_results_after_host_quits(self):
        args = SimpleNamespace(games=2, fight=True)
        steps = menu_plans.games_without_the_host("client", args, "host", ["other", "client"])
        results = ("results-any", menu_plans.RESULTS_SECONDS + menu_plans.QUIT_STAGGER)
        # Play and wait for the delay after the host's "=left" mark, which a timeout can also set.
        # End the game if elected leader. Then come the results.
        self.assertEqual(steps[3:5], [("wait", RESULTS_SCREEN, SESSION_POST_GAME), results])
        self.assertEqual(steps[-2:], [("fight",), results])


class PlannerSteps(WithCopy):
    def setUp(self):
        super().setUp()
        self.plan = Planner(self.copy, [("profile",)], self.pad)

    def test_final_stay(self):
        args = SimpleNamespace(end_after_join=None)
        plan = self.copy.planner = Planner(self.copy, [("stay", 2)], self.pad)
        plan.step(1, [], {})
        self.assertTrue(plan.no_steps_left())
        self.assertIsNone(menu_run.why_to_end(args, [self.copy], None, None, [], 2))
        self.assertEqual(menu_run.why_to_end(args, [self.copy], None, None, [], 3), "every plan is done")

    def test_join_key(self):
        # The key can be logged up to a second before the tap, even at time zero.
        key = "port online: call XNetCreateKey "
        self.copy.lines = [(0, key), (1, key)]
        self.plan.join_asked(1, ["browser"])
        self.plan.join_answered(2, [menu_screens.LOBBY_SCREEN], {}, 1)
        self.assertIn("a key made at 0.0 s", self.plan.notes[-2][1])
        self.plan.join_asked(3, ["browser"])
        self.plan.join_answered(4, [menu_screens.LOBBY_SCREEN], {}, 3)
        self.assertEqual(self.plan.join_windows, [(1, 2, "a game of its own"), (3, 4, "joined")])

    def test_join_limit_after_unchanged_screens(self):
        browser = ["browser"]
        now = 0
        for _ in range(menu_plans.JOIN_TRIES - 1):
            self.plan.join_step(now, browser, {}, "browser", True)
            now += 2 * menu_plans.CHANGE_WAIT
            self.plan.join_step(now, browser, {}, "browser", True)
        self.plan.join_step(now, browser, {}, "browser", True)
        self.copy.lines = [(now, "port online: call XNetCreateKey ")]
        self.plan.join_step(now + 1, [menu_screens.LOBBY_SCREEN], {}, "browser", True)
        self.assertEqual(self.plan.stopped, 1)
        self.assertEqual(self.plan.notes[-1][1], "%d join attempts, the last made a game of its own "
                         "(a key made at %.1f s): the plan stops" % (menu_plans.JOIN_TRIES, now))

    def test_combined_taps(self):
        self.plan.join_asked(2, [])
        self.plan.profile_down(3, [])
        self.assertEqual(self.pad.read_text(), "tap dpad-down a-button\n" * 2)
        self.assertEqual(self.plan.notes, [
            (2, "tap dpad-down a-button (join 1: the game under the first item)"),
            (3, "tap dpad-down a-button (step 1, the list of profiles: the item under the first)")])

    def test_create_profile(self):
        create = dict(index=None, name="create new profile", account="")
        saved = dict(index=1, name="first", account="")
        view = dict(items=[create, saved, create], focus=1, data=3)
        self.plan.profile_want = "new"
        self.plan.read_list = lambda: view
        guest_index, phase, at, presses = 0, "asked", 0, 1
        self.plan.guest = [guest_index, phase, at, presses]
        self.plan.since = 0
        self.assertEqual(self.plan.profile_target(view), (0, None))
        self.plan.guest_picks(10, [PROFILE_LIST], {}, settled=True, make=True, home=None)
        view.update(items=[saved], focus=0, data=1)
        self.assertIn('no "create new profile"', self.plan.profile_target(view)[1])
        self.plan.guest_picks(20, [PROFILE_LIST], {}, settled=True, make=True, home=None)
        self.assertEqual(self.pad.read_text(), "pad 2 tap dpad-up\npad 2 tap a-button\n")

    def test_guest_failure(self):
        plan = Planner(self.copy, [("profile",), ("guests",), ("stay", 1)], self.pad)
        plan.index = 1
        plan.guest = [0, "taken", 2, 1]
        plan.guests_step(4, ["c_dialog_ok_screen"], {}, settled=True, make=False)
        self.assertEqual(plan.guest_outcomes, [(4, 1, "a dialog")])
        self.assertEqual(plan.notes, [(4, "guest 1: a dialog follows its A: the plan stops at step 2")])
        self.assertEqual(plan.stopped, 2)
        self.assertTrue(plan.no_steps_left())

    def test_guest_note_failure(self):
        self.plan.guest = [0, "taken", 2, 1]
        with patch.object(self.plan, "note", side_effect=OSError), self.assertRaises(OSError):
            self.plan.guest_fails(4, "a dialog", "a dialog follows its A")
        self.assertEqual(self.plan.guest_outcomes, [])
        self.assertIsNone(self.plan.stopped)

    def test_cached_profile(self):
        cached = dict(index=menu_screens.PROFILE_CACHED_FLAG | 3, name="Default", account="")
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
        self.plan.profile_step(0, [PROFILE_LIST], settled=True)
        self.assertEqual(self.plan.stopped, 1)
        self.assertFalse(self.pad.exists())

    def test_selection_after_signin_cancel(self):
        # After returning through the title, the focus may be on a different saved profile.
        items = [dict(index=1, name="first", account=""), dict(index=2, name="second", account="")]
        self.plan.profile_want = "kept"
        self.plan.profile_item = items[0]
        phase, previous_screens, at, count = "retitle", [menu_plans.PROFILE_TITLE], 0, 1
        self.plan.profile = [phase, previous_screens, at, count]
        self.plan.read_list = lambda: dict(items=items, focus=1, data=2)
        self.plan.profile_step(1, [PROFILE_LIST], settled=True)
        self.plan.profile_step(2, [PROFILE_LIST], settled=True)
        self.assertTrue(self.plan.profile_retaken)
        self.assertEqual(self.plan.profile_item, items[1])
        self.assertEqual(self.pad.read_text(), "press a-button 2\n")

    def start_scroll(self):
        """Start looking for the second profile while only the first is visible."""
        view = dict(items=[dict(index=1, name="first", account="")], data=2, focus=0)
        self.plan.read_list = lambda: view
        self.plan.profile_name = "second"
        self.plan.profile_step(0, [PROFILE_LIST], settled=True)
        return view

    def test_visible_profile_move(self):
        items = [dict(index=i, name=str(i), account="") for i in (4, 5)]
        for start, target, button in [(0, 1, "dpad-down"), (1, 0, "dpad-up")]:
            plan = Planner(self.copy, [("profile",)], self.pad)
            plan.profile_name = items[target]["name"]
            plan.read_list = lambda: dict(items=items, focus=start, data=2)
            plan.profile_step(3, [PROFILE_LIST], settled=True)
            self.assertEqual(plan.profile_move, [3, 1, (start, items[start]["index"]), button])
            self.assertEqual(plan.notes[-1], (3, "tap %s (step 1, the list of profiles: from item %d toward item %d)"
                                            % (button, start + 1, target + 1)))

    def test_profile_scroll(self):
        view = self.start_scroll()
        view["focus"] = None
        self.plan.profile_step(menu_plans.MOVE_WAIT - 1, [PROFILE_LIST], settled=True)
        self.plan.profile_step(menu_plans.MOVE_WAIT, [PROFILE_LIST], settled=True)
        view["focus"] = 0
        view["items"][0].update(index=2, name="second")
        self.plan.profile_step(menu_plans.MOVE_WAIT + 1, [PROFILE_LIST], settled=False)
        self.assertEqual(self.pad.read_text(), "tap dpad-down\ntap dpad-down\npress a-button 2\n")
        self.assertEqual(self.plan.profile_moves, 1)
        self.assertEqual(self.plan.profile_item["index"], 2)

    def test_focus_missing_from_lists(self):
        item = dict(index=1, name="first", account="")
        self.plan.read_list = lambda: dict(items=[item], focus=None, data=1)
        self.plan.profile_name = "first"
        self.plan.profile_step(0, [PROFILE_LIST], settled=True)
        self.assertIn("the focus not read", self.plan.notes[0][1])
        self.assertFalse(self.pad.exists())

        plan = Planner(self.copy, [("accounts", None, "a-button", 2)], self.pad)
        plan.read_accounts = lambda: dict(items=[], focus=0, data=0)
        plan.accounts_step(1, [menu_screens.PROFILE_ACCOUNTS], settled=True, want=None, history={})
        self.assertEqual(self.pad.read_text(), "press a-button 2\n")

    def test_list_move_limits(self):
        # Each limit is two moves for each item, and two more. The list of profiles scrolls, so all of its
        # items count (data, 4). Of the accounts only the visible rows count (items, 2).
        limit_for_four_profiles, limit_for_two_accounts = 10, 6
        items = [dict(index=i, name=str(i), account="", kind="account") for i in range(2)]
        view = dict(items=items, focus=0, data=4)
        self.plan.read_list = lambda: view
        self.plan.profile_name = "1"
        self.plan.profile_moves = limit_for_four_profiles - 1
        self.plan.take_listed_profile(1, [PROFILE_LIST])
        self.assertEqual(self.plan.profile_moves, limit_for_four_profiles)
        self.plan.take_listed_profile(2, [PROFILE_LIST])
        self.assertEqual(self.plan.stopped, 1)
        self.assertEqual(self.plan.notes[-1], (
            2, "the list of profiles: 10 moves and the focus not on the item wanted: the plan stops at step 1"))
        plan = Planner(self.copy, [("accounts", 2, "a-button", 2)], self.pad)
        plan.read_accounts = lambda: view
        plan.account_moves = limit_for_two_accounts
        plan.accounts_step(3, [menu_screens.PROFILE_ACCOUNTS], settled=True, want=2, history={})
        self.assertEqual(plan.stopped, 1)
        self.assertEqual(self.pad.read_text(), "tap dpad-down\n")

    def test_profile_timeout(self):
        self.start_scroll()
        for i in range(1, menu_plans.PRESSES + 1):
            self.plan.profile_step(i * menu_plans.MOVE_WAIT, [PROFILE_LIST], settled=True)
        self.assertEqual(self.pad.read_text(), "tap dpad-down\n" * menu_plans.PRESSES)
        self.assertEqual(self.plan.stopped, 1)
        self.assertIn("the focus did not move after %d taps" % menu_plans.PRESSES, self.plan.notes[-1][1])

    def test_first_visible_pause_target_or_scroll(self):
        target = (menu_screens.PAUSE_END_GAME, "end game")
        view = dict(items=[dict(item=0), dict(item=target[0]), dict(item=target[0])], data=3)
        self.assertEqual(self.plan.pause_target(1, view, target, quit=False, if_leader=False), (1, "end game"))
        view["items"] = [dict(item=0)]
        self.assertEqual(self.plan.pause_target(2, view, target, quit=False, if_leader=False), (1, "end game"))
        view["data"] = 1
        self.assertEqual(self.plan.pause_target(3, view, target, quit=False, if_leader=False), (None, None))
        self.assertEqual(self.plan.stopped, 1)

    def test_end_game_without_history(self):
        plan = Planner(self.copy, [("end-game",)], self.pad)
        plan.step(1, [RESULTS_SCREEN], {})
        self.assertEqual(plan.index, 1)
        self.assertIsNone(plan.ending)
        self.assertFalse(self.pad.exists())

    def test_end_owner_state(self):
        self.plan.end_game_step(1, [], {}, if_leader=True)
        self.assertEqual(self.plan.notes, [(1, "the game has ended (the session's owner state: not read): nothing to end")])
        self.plan.leaving = ["confirmed", 2, 1]
        history = {"client": {SESSION_MARK % 0: 1}}
        self.plan.leave_results_step(3, [], history, 0)
        self.assertEqual(self.plan.notes[-1], (3, "left: the session's owner state is 0 none; screens: none"))
        self.assertEqual(history["client"]["=left"], 3)

    def test_pause_look_waits_for_play(self):
        for game, closed in [(0, 3), (3, 0), (0, 0)]:
            plan = Planner(self.copy, [("pause-look", 5)], self.pad)
            history = {"client": {SESSION_MARK % SESSION_IN_GAME: game}}
            plan.pause_look_step(1, ["loading"], history, 5)
            self.assertIsNone(plan.look)
            plan.since = closed
            start = max(game, closed)
            plan.pause_look_step(start + 4, [], history, 5)
            self.assertEqual(plan.look, ["wait", start, 0])
            plan.pause_look_step(start + 5, [], history, 5)
            self.assertEqual(plan.look, ["opening", start + 5, 1])

    def test_pause_look_ends_once(self):
        playing = {"client": {SESSION_MARK % SESSION_IN_GAME: 0}}
        for phase, history in [("shown", playing), ("opening", playing), ("wait", {})]:
            self.plan.look = [phase, 0, END_STEP_TAPS]
            previous = self.plan.index
            self.plan.pause_look_step(menu_plans.END_WAIT, [], history, 0)
            self.assertIsNone(self.plan.look)
            self.assertEqual(self.plan.index, previous + 1)
        self.assertFalse(self.pad.exists())

    def test_review_checks_before_each_press(self):
        self.plan.review = ["opening", 0, 1]
        self.plan.read_review = Mock(side_effect=[True, True, None])
        for t in [1, 2, 2 + menu_plans.CHANGE_WAIT]:
            self.plan.review_step(t, [RESULTS_SCREEN], {}, seconds=1, settled=True)
        self.assertEqual(self.plan.read_review.call_count, 3)
        self.assertEqual(self.pad.read_text(), "tap b-button\n")
        self.assertEqual(self.plan.stopped, 1)

    def test_unconfirmed_review(self):
        for flag in [None, False]:
            plan = Planner(self.copy, [("review", 1)], self.pad)
            plan.review = ["opening", 0, 1]
            if flag is False:
                plan.read_review = lambda: False
            plan.review_step(1, [RESULTS_SCREEN], {}, seconds=1, settled=True)
            self.assertIn("(%s): the plan stops at step 1, B not pressed" % flag, plan.notes[-1][1])
            self.assertFalse(self.pad.exists())

    def test_results_taps(self):
        history = {"client": {SESSION_MARK % SESSION_POST_GAME: 0, RESULTS_SCREEN: 0}}
        for i in range(END_STEP_TAPS + 1):
            self.plan.results_step(i * menu_plans.CHANGE_WAIT, [RESULTS_SCREEN], history, 0)
        self.assertEqual(self.pad.read_text(), "tap b-button\n" * END_STEP_TAPS)
        self.assertEqual(self.plan.stopped, 1)

    def test_play_times_and_early_results(self):
        # Play begins at 2 s, when the last screen closes. The pause screen from 4 to 6 s starts the time of
        # "in-game" again, but not that of the fight. The results at 7 s do not count, because the session
        # is still in the game. The game ends at 9 s, and the plan sees it at 10 s.
        # ADVANCED is how many steps are then done: an "end-game" step that comes next is skipped.
        playing = {"client": {SESSION_MARK % SESSION_IN_GAME: 0}}
        ended = {"client": {SESSION_MARK % SESSION_POST_GAME: 9}}
        for step, following, advanced in [(("in-game", 60), [], 1), (("in-game", 60), [("end-game",)], 2),
                                          (("in-game", 60), [("results", 0)], 1), (("fight",), [], 1)]:
            plan = Planner(self.copy, [step] + following, self.pad)
            fighter = self.copy.fighter = Mock(games=[dict(ended=None)])
            plan.step(0, [RESULTS_SCREEN], ended)
            plan.step(1, ["loading"], playing)
            self.assertIsNone(plan.game_since)
            fighter.begin.assert_not_called()
            plan.step(2, [], playing)
            self.assertEqual(plan.game_since, 2)
            if step == ("fight",):
                fighter.begin.assert_called_once_with()
            plan.step(4, ["pause"], playing)
            plan.step(6, [], playing)
            self.assertEqual(plan.game_since, 2 if step == ("fight",) else 6)
            plan.step(7, [RESULTS_SCREEN], playing)
            self.assertEqual(plan.index, 0)
            fighter.stop.assert_not_called()
            plan.step(10, [RESULTS_SCREEN], ended)
            self.assertEqual(plan.index, advanced)
            self.assertIsNone(plan.game_since)
            if step == ("fight",):
                self.assertEqual(fighter.method_calls, [call.begin(), call.stop()])
                self.assertEqual(plan.notes[-1][0], 10)
                self.assertIn("after 7 s", plan.notes[-1][1])
            else:
                self.assertIn("after 3 s", plan.notes[-1][1])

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
        self.assertEqual(self.plan.dialog_target(7, view, quit=False)[0], 1)
        view["items"].pop()
        self.assertEqual(self.plan.dialog_target(8, view, quit=False), (None, None))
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

    BROWSER_STEPS = (("menu", menu_plans.SYSTEM_LINK), ("expect", "browser", menu_plans.SPLIT_SCREEN))

    def browser_plan(self):
        """A plan that chooses system link in the main menu and expects its browser."""
        return Planner(self.copy, self.BROWSER_STEPS, self.pad)

    @staticmethod
    def miss_browser(plan, t):
        """Take the plan to the step that expects the browser, with the main menu still on the screen."""
        plan.index = 1
        plan.expect_step(t, ["c_main_menu_screen"], settled=True, screen="browser", item=menu_plans.SPLIT_SCREEN)

    def test_menu_choice_retries_are_shared(self):
        main = ["c_main_menu_screen"]
        plan = self.browser_plan()
        for _ in range(menu_plans.MENU_CHOICE_RETRIES):
            self.miss_browser(plan, 1)
            self.assertEqual(plan.index, 0)
            self.assertIsNone(plan.stopped)
        plan.menu = ["chosen", main, 1]
        plan.menu_step(2, ["c_settings_screen"], {}, menu_plans.SYSTEM_LINK, settled=True)
        failures = menu_plans.MENU_CHOICE_RETRIES + 1
        self.assertEqual(plan.stopped, 1)
        self.assertEqual(plan.menu_choice_failures, failures)
        self.assertEqual(plan.notes[-1][1], "main menu: item 4 chosen in place of 3, the menu's failure number %d: "
                                            "the plan stops at step 1" % failures)

    def test_expected_screen_exhausts_retries(self):
        plan = self.browser_plan()
        failures = menu_plans.MENU_CHOICE_RETRIES + 1
        for attempt in range(failures):
            self.miss_browser(plan, attempt)
        self.assertEqual(plan.stopped, 2)
        self.assertEqual(plan.menu_choice_failures, failures)
        self.assertEqual(plan.notes[-1][1],
                         "browser not shown, the menu's failure number %d: the plan stops at step 2" % failures)
        self.assertFalse(self.pad.exists())

    def test_accounts_skipped_at_main_menu(self):
        main = "c_main_menu_screen"
        history = {self.copy.name: {main: 0}}
        self.plan.accounts_step(menu_plans.MENU_SETTLE - 1, [main], settled=True, want=None, history=history)
        self.assertEqual(self.plan.index, 0)
        self.plan.accounts_step(menu_plans.MENU_SETTLE, [main], settled=True, want=None, history=history)
        self.assertEqual(self.plan.index, 1)
        self.assertFalse(self.pad.exists())

    def test_menu_message(self):
        main = "c_main_menu_screen"
        screens = [main, "c_dialog_ok_screen"]
        plan = self.browser_plan()
        plan.menu = ["chosen", [main], 0]
        plan.menu_step(1, screens, {}, menu_plans.SYSTEM_LINK, settled=True)
        self.assertEqual(plan.menu, ["back", screens, 1])
        plan.menu_step(1 + menu_plans.CHANGE_WAIT, screens, {}, menu_plans.SYSTEM_LINK, settled=True)
        self.assertEqual(self.pad.read_text(), "press a-button 2\n" * 2)

    def test_retry_last_menu(self):
        steps = [("menu", 0), *self.BROWSER_STEPS, ("join", "browser")]
        plan = Planner(self.copy, steps, self.pad)
        main = ["c_main_menu_screen"]
        plan.index = 2
        plan.expect_step(1, main, settled=True, screen="browser", item=menu_plans.SPLIT_SCREEN)
        self.assertEqual(plan.index, 1)
        plan.join = ["failed", [], 0]
        plan.index = 3
        plan.join_step(2, main, {}, "browser", settled=True)
        self.assertEqual(plan.index, 1)


class ScreenReaders(WithCopy):
    def test_wide_text(self):
        for raw, size, expected in ((b"", 0, ""), ("é\0x".encode("utf-16-le"), 3, "é"),
                                    (b"A\0B\0C\0", 2, "AB"), (b"\x00\xd8", 1, "\ufffd")):
            self.assertEqual(menu_screens.read_wide_text(b"xx" + raw, 2, size), expected)

    def test_programs_in_summary(self):
        args = SimpleNamespace(tag="test", graphics="software", windows_library="msvcrt", windows_desktop=None,
                               offline=False, seconds=10, root_from=None)
        linux = Copy("linux", None, self.folder)
        one, two = Copy("one", None, self.folder), Copy("two", None, self.folder)
        one.windows = two.windows = ("game.exe", 0)
        readers = {False: Mock(image="linux"), True: Mock(image="windows")}
        for reader in readers.values():
            reader.frame_times.lines.return_value = [reader.image]
        for copies, programs in (([], ""), ([linux], ""), ([one], " (Windows programs under Wine, msvcrt.dll)"),
                                 ([linux, one], " (one: Windows program under Wine, msvcrt.dll; the rest Linux programs)"),
                                 ([one, linux, two], " (one, two: Windows programs under Wine, msvcrt.dll; the rest Linux programs)")):
            with patch.object(menu_run, "Names", side_effect=lambda image: image), \
                    patch.object(menu_run, "summarize", side_effect=lambda copy, names, ended: [names]):
                lines = menu_run.summary(args, copies, readers, menu_copies.CacheSlots(), "run", 5, None, 6)
            self.assertEqual(lines[0], "menu run run: tag test, %d copies%s, software graphics, loopback network, "
                             "limit 10 s, 6.0 s in all" % (len(copies), programs))
            expected = []
            for copy in copies:
                platform = "linux" if copy is linux else "windows"
                expected.extend([platform, platform])
            self.assertEqual([line for line in lines if line in ("linux", "windows")], expected)

    def test_cache_completion(self):
        args = SimpleNamespace(until_cached="0,5", end_after_join=None)
        cache = menu_copies.CacheSlots()
        copies = [self.copy, Copy("host", None, self.folder)]
        for copy in copies:
            cache.last[copy.name, 0] = "first"
        cache.last["host", 5] = "last"
        self.assertIsNone(menu_run.why_to_end(args, copies, cache, [0, 5], [], 1))
        cache.last[self.copy.name, 5] = "last"
        self.assertIsNone(menu_run.why_to_end(args, copies, cache, None, [], 1))
        self.assertEqual(menu_run.why_to_end(args, copies, cache, [0, 5], [], 1), "every copy's cache holds slots 0,5")
        for slots in ("-1", "0,6"):
            with patch.object(menu_run.sys, "argv", ["test", "--tag", "test", "--drive-d", str(self.folder),
                                                     "--copy", "a=system-link-host", "--until-cached", slots]):
                with self.assertRaisesRegex(SystemExit, "--until-cached: slots 0 to 5"):
                    menu_run.main()

    def test_session_reader_for_guests(self):
        with patch.object(menu_screens, "image_symbols", return_value=([], 0)), \
                patch.object(menu_copies, "image_symbols", return_value=([], 0)):
            readers = menu_run.ImageReaders("game", [], {})
        plan = self.copy.planner = Planner(self.copy, [("guests",)], self.pad)
        readers.connect_planner(self.copy, [self.copy], None)
        plan.guest = [0, "taken", 0, 1]
        details = dict(local=[True, True, False, False], members=1, players=2)
        with patch.object(readers.session, "read_session_details", return_value=details) as read:
            plan.guest_waits(1, [], {}, True, False, None)
        read.assert_called_once_with(self.copy)
        self.assertEqual(plan.guest_outcomes, [(1, 1, "in")])

    def test_data_symbol_matches(self):
        # Only the fighter accepts read-only data. The session uses the last writable match.
        symbols = []
        for name in (menu_screens.SESSION_MANAGER, menu_screens.RESULTS_COUNT):
            symbols.extend([(1, "T", name), (2, "R", name), (3, "b", "_" + name), (4, "D", name), (5, "r", name)])
        self.copy.planner = SimpleNamespace(steps=[("fight",)], pad_file=self.pad)
        with patch.object(menu_screens, "image_symbols", return_value=(symbols, 0)), \
                patch.object(menu_fight, "SYMBOLS", [menu_screens.RESULTS_COUNT]):
            session = menu_screens.Session("game")
            results = menu_screens.Results("game")
            menu_run.make_fighters(SimpleNamespace(fight_copy=["host"]), [self.copy], {False: SimpleNamespace(image="game")})
        self.assertEqual(session.address, 4)
        self.assertIsNone(session.slots)
        self.assertEqual(results.addresses, {menu_screens.RESULTS_COUNT: 3})
        self.assertEqual(self.copy.fighter.symbols, {menu_screens.RESULTS_COUNT: 2})

    def test_short_words(self):
        symbols = [(0, "D", menu_screens.SESSION_MANAGER), (4, "D", menu_screens.SLOTS),
                   (0, "D", menu_screens.RESULTS_COUNT), (4, "D", menu_screens.RESULTS_TYPE),
                   (8, "D", menu_screens.RESULTS_ROWS)]
        with patch.object(menu_screens, "image_symbols", return_value=(symbols, 0)):
            session = menu_screens.Session("game")
            results = menu_screens.Results("game")
        self.copy.memory = lambda: (1, 4)
        for length in range(4):
            data = b"skip" + struct.pack("<i", 0) + b"X" * length
            with patch("menu_screens.open", side_effect=[io.BytesIO(data), io.BytesIO(data)]):
                results.look(self.copy, 0, [RESULTS_SCREEN])
                self.assertFalse(self.copy.results_shown)
                self.assertEqual(session.read_session_details(self.copy)["local"], [False] * 4)
        # An incomplete leader index cannot match even a local index of zero.
        manager = bytearray(menu_screens.SESSION_OBJECT + 4)
        manager[menu_screens.SESSION_INITIALIZED] = 1
        struct.pack_into("<I", manager, menu_screens.SESSION_OBJECT, menu_screens.MIN_POINTER)
        mem = Mock()
        mem.read.side_effect = [struct.pack("<i", 3), bytes(4), bytes(3)]
        self.assertFalse(session.leads(mem, manager))
        # A failed read leaves no sample, even when an incomplete word would count as zero.
        mem.read.side_effect = [bytes(4), OSError]
        with patch("menu_screens.open", return_value=contextlib.nullcontext(mem)):
            self.assertIsNone(session.read_session_details(self.copy))

    def test_results_row_limits(self):
        results = menu_screens.Results.__new__(menu_screens.Results)
        results.addresses = {menu_screens.RESULTS_COUNT: 0, menu_screens.RESULTS_TYPE: 4, menu_screens.RESULTS_ROWS: 8}
        self.copy.memory = lambda: (0, 0)
        limit = menu_screens.RESULTS_MAX_PLAYERS
        for count, rows in ((-1, 0), (0, 0), (1, 1), (limit, limit), (limit + 1, limit)):
            data = struct.pack("<ii", count, 0) + bytes((limit + 1) * menu_screens.RESULTS_ROW_SIZE)
            with patch.object(menu_screens, "open", side_effect=[io.BytesIO(data), io.StringIO()], create=True):
                results.look(self.copy, 1, [RESULTS_SCREEN])
            self.assertEqual(self.copy.results_log[-1][1].count("standing"), rows)

    def test_session_marks(self):
        self.assertIsNone(menu_screens.session_state({"=leads": 0}))
        self.assertEqual(menu_screens.session_state({"=leads": 0, SESSION_MARK % SESSION_IN_GAME: 5}), SESSION_IN_GAME)


class MenuReport(WithCopy):
    def test_profile_file_changes_in_drive_order(self):
        self.copy.profiles_start = [("same", "A"), ("deleted", ""), ("lost", "B"), ("changed", "C")]
        end = [("lost", ""), ("new", ""), ("same", "A"), ("changed", "D")]
        with patch.object(menu_report, "profile_accounts", return_value=end):
            line, = menu_report.summarize_profile_files(self.copy)
            self.assertTrue(line.endswith("(lost forgot B; new is new; changed now remembers D; deleted is gone)"), line)
            self.copy.profiles_start = end
            self.assertTrue(menu_report.summarize_profile_files(self.copy)[0].endswith(", the same"))

    def test_game_transitions(self):
        self.copy.state_log = [(0, SESSION_IN_GAME), (2, SESSION_POST_GAME), (3, menu_screens.SESSION_PRE_GAME),
                               (4, SESSION_IN_GAME), (6, None), (7, SESSION_IN_GAME), (8, SESSION_POST_GAME),
                               (9, SESSION_IN_GAME)]
        self.assertEqual(menu_report.summarize_session(self.copy)[-4:], [
            "  game 1: in the game from 0.0 s; post-game (the results) from 2.0 s, 2.0 s in the game; "
            "the lobby again from 3.0 s",
            "  game 2: in the game from 4.0 s; out of it at 6.0 s with no post-game state "
            "(the owner state then: no session manager), 2.0 s in the game",
            "  game 3: in the game from 7.0 s; post-game (the results) from 8.0 s, 1.0 s in the game; "
            "not back in the lobby in this run",
            "  game 4: in the game from 9.0 s; not ended in this run"])

    def test_online_errors(self):
        self.copy.lines = [(0, "  prefix port online: ERROR: one  \r"), (1, "port online: other"),
                           (2, "port online: two port online: ERROR: ")]
        self.assertEqual(menu_report.summarize(self.copy, None, 3)[-3:], [
            "  the port's error lines: 2", "        0.0 s  port online: ERROR: one",
            "        2.0 s  port online: two port online: ERROR:"])

    def test_windows_exit_priority(self):
        self.copy.windows = ("game.exe", 0)
        self.copy.status = 1
        names = SimpleNamespace(where=str)
        self.copy.lines = [(0, "port windows: still running after 10 s")]
        self.assertIn("still going when the run ended (10 s)", menu_report.summarize_windows(self.copy, names, 10)[0])
        self.copy.lines += [(t, "port windows: an interrupt from the program") for t in (1, 2)]
        self.assertIn("ended itself at 1.0 s", menu_report.summarize_windows(self.copy, names, 10)[0])
        crash = "port windows: crash: exception 0x00000001 at 0x%08x (image base 0x00000000)"
        self.copy.lines += [(t, crash % t) for t in (3, 4)]
        lines = menu_report.summarize_windows(self.copy, names, 10)
        self.assertIn("stopped at 3.0 s", lines[0])
        self.assertEqual(lines[1], "  exception 0x00000001 at 3")
        self.copy.status = None
        self.assertIn("still running", menu_report.summarize_windows(self.copy, names, 10)[0])

    def test_caller_limit(self):
        names = SimpleNamespace(where=str)
        addresses = ["0x%08x" % i for i in range(1, 18)]
        expected = " <- ".join(str(i) for i in range(16))
        self.copy.lines = [(0, "port link: signal 0x0000000b at 0x00000040, address 0x00000000")]
        self.copy.lines.extend((1, "port link: frame " + a) for a in addresses)
        self.assertEqual(menu_report.summarize_end(self.copy, names, 10)[-1], "  frame chain: " + expected)
        self.copy.windows = ("game.exe", 0)
        main = "port windows: the main thread at 0x00000040 (image base 0x00000000)"
        self.copy.lines = [(0, main + "; stack: " + " ".join(addresses))]
        self.assertEqual(menu_report.summarize_windows(self.copy, names, 10)[-1].split(": ")[-1], expected)

    def test_linux_stack_and_steps(self):
        # The report looks up the byte before each return address, so 17 and 18 are both in "one" and 33 is
        # in "two". It leaves out the frame before the signal and shows neighbors with the same name once.
        frame = "port link: frame 0x%08x"
        self.copy.lines = [(1, frame % 1), (2, "port link: signal 0x0000000b at 0x00000040, address 0x00000000"),
                           (2, frame % 17), (2, frame % 18), (3, "unrelated"), (3, frame % 33), (3, frame % 17),
                           (4, "port runtime: gamepad script: start")]
        names = SimpleNamespace(where={16: "one", 17: "one", 32: "two", 64: "here"}.__getitem__)
        lines = menu_report.summarize(self.copy, names, 10)
        self.assertIn("  frame chain: one <- two <- one", lines)
        self.assertIn("  gamepad script steps: 1", lines)
        self.assertIn("        4.0 s  start", lines)


class Fighting(WithCopy):
    def test_fight_reset(self):
        fighter = menu_fight.Fighter(self.copy, {}, self.pad, fires=False)
        self.assertFalse(fighter.active)
        fighter.begin()
        fighter.note(1, 2, "first game")
        fighter.ticks_a_read, fighter.reads_a_line = 3.0, 2.0
        fighter.reads = 12
        fighter.scores[0] = 1
        fighter.track.append((2, (0, 0, 0)))
        fighter.way = [(0, None)]
        fighter.target = (1, (0, 0, 0))
        fighter.alive = True
        fighter.stuck = fighter.lines = 1
        fighter.jump_until = 10
        fighter.stop()
        self.assertFalse(fighter.active)
        fighter.begin()
        self.assertTrue(fighter.active)
        self.assertEqual(fighter.games[0]["events"], [(1, 2, "first game")])
        self.assertEqual(fighter.games[1]["events"], [])
        self.assertEqual((fighter.ticks_a_read, fighter.reads_a_line), (3.0, 2.0))
        self.assertEqual((fighter.reads, fighter.way, fighter.target), (None, None, None))
        self.assertEqual((fighter.scores, fighter.track, fighter.alive), ({}, [], False))
        self.assertEqual((fighter.stuck, fighter.lines, fighter.jump_until), (0, 0, -1))

    def test_jump_and_drop(self):
        # A solid layer over the intervening column can block either move.
        for height, move, clearance in [(0.4, "jump", 0.57), (-0.4, "drop", 0.15)]:
            mesh = menu_fight.Mesh()
            mesh.low = 0.06
            mesh.floors = {(0, 0): [0.0], (2, 0): [height]}
            ways = menu_fight.Ways(mesh)
            start = (0, 0, 0)
            self.assertEqual(ways.edge(start), 8)
            self.assertEqual([how for _, _, how in ways.steps(start)], [move])
            mesh.solid[1, 0] = mesh.layers(clearance, clearance)
            self.assertEqual(menu_fight.Ways(mesh).steps(start), [])

    def test_route_over_a_step(self):
        mesh = menu_fight.Mesh()
        mesh.floors = {(0, 0): [0.0], (1, 0): [0.2], (2, 0): [0.2]}
        ways = menu_fight.Ways(mesh)
        start, middle, goal = (0, 0, 0), (1, 0, 0), (2, 0, 0)
        self.assertIsNone(ways.way(None, goal))
        self.assertIsNone(ways.way(start, goal, most=2))
        self.assertEqual(ways.way(start, goal), [(start, None), (middle, "walk"), (goal, "walk")])

    @staticmethod
    def square_floor(height):
        """Build one horizontal square with its normal pointing up."""
        corners = [(0, 0, height), (1, 0, height), (1, 1, height), (0, 1, height)]
        return [(corners, (0, 0, 1))]

    def check_layer_two(self, mesh, height):
        """Check that only layer two is solid and a path above it stays clear."""
        self.assertEqual(mesh.solid[0, 0], 1 << 2)
        self.assertFalse(mesh.clear((0, 0, height), (1, 1, height)))
        above = height + 0.25
        self.assertTrue(mesh.clear((0, 0, above), (1, 1, above)))

    def test_mesh_layers(self):
        mesh = menu_fight.Mesh()
        origin = menu_fight.LAYER_ORIGIN
        layer_two = origin + 0.25
        self.assertEqual(mesh.layers(origin - 1, layer_two), 0b111)  # layers zero through two
        self.assertEqual(mesh.layers(origin + 1, origin), 0)
        mesh.share([(self.square_floor(layer_two), None)])
        self.check_layer_two(mesh, layer_two)

    def test_mesh_with_its_own_origin(self):
        # The campaign planners set layer zero close to the part that they search.
        mesh = menu_fight.Mesh()
        mesh.low = 9.0
        layer_two = mesh.low + 0.25
        self.assertEqual(mesh.layers(mesh.low - 1, layer_two), 0b111)
        mesh.lay(self.square_floor(layer_two), None)
        self.check_layer_two(mesh, layer_two)

    def test_instance_limits(self):
        memory = Mock()
        memory.pointer.return_value = memory.word.return_value = 0
        memory.bytes.return_value = bytes(menu_fight.INSTANCE_SIZE)
        with patch.object(menu_fight.Mesh, "polygons", return_value=[]), patch.object(menu_fight.Mesh, "share"):
            limit = menu_fight.MAX_INSTANCES
            for count, expected in ((-1, 0), (0, 0), (1, 1), (limit + 1, limit)):
                memory.get.return_value = (count, 0)
                self.assertEqual(menu_fight.Mesh(memory).instances, expected)
            memory.get.return_value = (3, 0)
            memory.bytes.side_effect = [bytes(menu_fight.INSTANCE_SIZE), None]
            self.assertEqual(menu_fight.Mesh(memory).instances, 1)

    def test_mesh_record_limit(self):
        memory = Mock()
        plane_count, plane_address = menu_fight.MESH_RECORD_LIMIT - 1, 1
        faces, edges, vertices = (menu_fight.MESH_RECORD_LIMIT, 2), (0, 3), (-1, 4)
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
        scale, position = 2, (10, 20, 30)
        forward, left, up = (0, 1, 0), (-1, 0, 0), (0, 0, 1)
        matrix = (scale, *forward, *left, *up, *position)
        level_min, steep_limit = menu_fight.LEVEL_MIN_Z, -menu_fight.STEEP_MAX_Z
        self.assertEqual((level_min, steep_limit), (0.35, -0.95))
        mesh.lay([([(1, 2, 3)], (0, 0, z)) for z in (level_min, steep_limit)], matrix)
        self.assertEqual(seen, [("level", level_min), ("steep", [6, 22, 36]), ("level", steep_limit)])

    def test_player_and_ammunition(self):
        # The low half of each handle selects its slot. The unit also has the sign bit set.
        player_slot, unit_slot, weapon_slot = 0, 2, 3
        player_handle = (1 << 16) | player_slot
        unit_handle = (0x8001 << 16) | unit_slot
        weapon_handle = (1 << 16) | weapon_slot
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
        struct.pack_into("<I", data, local + menu_fight.FIRST_LOCAL_PLAYER, player_handle)
        struct.pack_into("<I", data, objects + menu_fight.POOL_DATA, headers)
        struct.pack_into("<H", data, players, 1)
        struct.pack_into("<I", data, players + menu_fight.PLAYER_UNIT, unit_handle)
        for slot, address in ((unit_slot, unit), (weapon_slot, weapon)):
            struct.pack_into("<I", data, headers + slot * menu_fight.HEADER_SIZE + menu_fight.HEADER_OBJECT, address)
        struct.pack_into("<f", data, unit + menu_fight.OBJECT_BODY, 0.75)
        struct.pack_into("<4i", data, unit + menu_fight.UNIT_WEAPONS, weapon_handle, -1, -1, -1)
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
