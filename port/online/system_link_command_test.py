"""Check the system link runner's commands without starting a game or Wine."""
import os
import unittest
from types import SimpleNamespace
from unittest.mock import patch

import system_link_test as runner


class CopyCommandTest(unittest.TestCase):
    def test_windows_link_arguments(self):
        words = ["lld-link", "@game.rsp", "@game.rsp.more", "/OUT:game.exe", "/MAP:game.map", "/MAPINFO:exports"]
        actual = [runner.whole_game.windows_test_argument(w, "@game.rsp", "test.rsp", "game.test.exe") for w in words]
        self.assertEqual(actual, ["lld-link", "@test.rsp", "@game.rsp.more", "/OUT:game.test.exe",
                                  "/MAP:game.test.map", "/MAPINFO:exports"])

    def test_mixed_copies(self):
        args = SimpleNamespace(windows=False, mixed=True, no_join=False)
        programs = {False: "game", True: "game.exe"}
        before = object()
        with patch.object(os, "makedirs"), patch.object(runner.whole_game, "free_base", side_effect=range(1, 6)), \
                patch.object(runner.whole_game, "start_copy") as start:
            for group in runner.the_copies(args, "work"):
                for copy in group:
                    copy.start(programs, ("wine", before))
        find = os.path.join("work", "exchange")
        join = os.path.join("work", "exchange-join")
        windows = runner.whole_game.windows_path
        self.assertEqual([call.args[0] for call in start.call_args_list], [
            ["wine", "game.exe", "host", windows(find)],
            ["game", "client", find],
            ["wine", "game.exe", "client", windows(find), "alone"],
            ["game", "host", join, "join"],
            ["wine", "game.exe", "client", windows(join), "join"],
        ])
        self.assertEqual([call.args[3] for call in start.call_args_list], [before, None, before, None, before])


if __name__ == "__main__":
    unittest.main()
