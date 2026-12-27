"""Check the system link runner's commands without starting a game or Wine."""
import os
import unittest
from types import SimpleNamespace
from unittest.mock import patch

import system_link_test as runner


class CopyCommandTest(unittest.TestCase):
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
