"""Checks for port/link/link_test.py, grouped by subject. Case.run supplies each check_... function with the Case
attributes named by its parameters. Checks print ok, FAIL or skip and return a failure count.
sources/ contains the larger C and C++ files the checks compile."""


def skipped(words):
    """Report a check that did not run. Like a pass it adds no failures."""
    print("skip " + words)
    return 0
