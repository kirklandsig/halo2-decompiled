"""Check the test runner's selection when no window library is installed."""

import unittest
from types import SimpleNamespace
from unittest.mock import patch

import test as runner


class Selection(unittest.TestCase):
    def test_missing_library(self):
        """A mode that would have opened a window is skipped. A misspelling is still unknown."""
        runner.OUT.mkdir(parents=True, exist_ok=True)
        runner.ONLY.extend(["keys-dummy", "keys-typo", "resize-dummy"])
        self.addCleanup(runner.ONLY.clear)
        self.addCleanup(runner.ONLY_USED.clear)
        self.addCleanup(setattr, runner.Checks, "dropping", False)
        probe = SimpleNamespace(returncode=0, stdout="LIBRARY no")
        with patch.object(runner, "run", return_value=probe) as run, patch.object(runner, "fallback_runs"), \
             patch.object(runner.subprocess, "run", side_effect=AssertionError("opened a window")):
            skipped = runner.linux_runs("probe", [], runner.Checks(), [], SimpleNamespace(frame_file=None))
        self.assertTrue(skipped)
        run.assert_called_once()
        self.assertEqual(runner.ONLY_USED, {"keys-dummy", "resize-dummy"})


if __name__ == "__main__":
    unittest.main()
