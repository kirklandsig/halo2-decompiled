#!/usr/bin/env python3
"""Report checks in the link tests. Run this file to check the output and failure lists."""

import contextlib
import io
import unittest


class CheckResults:
    """Print each result and keep this test's failed check names in order."""

    def __init__(self):
        self.fails = []

    def __call__(self, name, good, *seen):
        if not good:
            self.fails.append(name)
            print("FAIL %s: %s" % (name, seen))
        else:
            print("ok   %s" % name)

    def finish(self):
        """Print the summary and return the test's exit status."""
        print("FAILED: %d" % len(self.fails) if self.fails else "all checks passed")
        return 1 if self.fails else 0


class TestCheckResults(unittest.TestCase):
    def test_separate_runs(self):
        check, other = CheckResults(), CheckResults()
        with contextlib.redirect_stdout(io.StringIO()) as output:
            check("first", False, 1, "two")
            other("second", True, "hidden")
            check("third", False)
            self.assertEqual(check.finish(), 1)
            self.assertEqual(other.finish(), 0)
        self.assertEqual(check.fails, ["first", "third"])
        self.assertEqual(output.getvalue().splitlines(), [
            "FAIL first: (1, 'two')", "ok   second", "FAIL third: ()", "FAILED: 2", "all checks passed"])

    def test_failure_shows_the_lines_that_were_checked(self):
        import first_start_test as first

        reports, evidence = {}, []

        def said(file):
            self.assertNotIn(file, reports)
            reports[file] = ["unexpected line for " + file]
            return reports[file]

        def check(name, good, *seen):
            self.assertFalse(good)
            evidence.append(seen[-1])

        first.check_given_up(check, "test", said)
        self.assertEqual(len(reports), len(first.GIVEN_UP) + 1)
        self.assertEqual(evidence, list(reports.values()))


if __name__ == "__main__":
    unittest.main()
