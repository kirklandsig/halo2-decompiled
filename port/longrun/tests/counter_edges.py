"""Test what test.py says of its runs and how it ends: with every edge held, with one that fails, and on a PC without Vulkan."""

import contextlib
import importlib.util
import io
import sys
from unittest import mock

from tests.checks import ROOT, check


def counter_edges(_):
    """Run test.py's main with made-up results in the place of the programs."""
    spec = importlib.util.spec_from_file_location("longrun_counters", ROOT / "port" / "longrun" / "test.py")
    counters = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(counters)
    held = {name: [] for name in counters.COUNTERS}
    no_vulkan = {edge: None for edge, _, vulkan, _ in counters.RUNS if vulkan}
    bad = 0
    for what, faults, blanks, status, last in (
            ("every edge holds", held, 12, 0, "0 edges failed, 0 not run"),
            ("no blanks after the stop", held, 0, 1, "1 edges failed, 0 not run"),
            ("one edge fails", dict(held, blanks=["from 40 below, exit 1"]), 12, 1, "1 edges failed, 0 not run"),
            ("no Vulkan", dict(held, **no_vulkan), 12, 3, "0 edges failed, 4 not run"),
            ("no Vulkan, and one edge fails", dict(held, blanks=["from 40 below, exit 1"], **no_vulkan), 12, 1, "1 edges failed, 4 not run")):
        said = io.StringIO()
        with mock.patch.multiple(counters, make_tree=mock.DEFAULT, load_graphics_test=mock.DEFAULT, build=mock.DEFAULT,
                                 test_settings=mock.DEFAULT, from_zero=lambda plain: [],
                                 run_edges=lambda programs, jobs: ({}, faults, blanks)), \
                mock.patch.object(sys, "argv", ["test.py"]), contextlib.redirect_stdout(said):
            got = counters.main()
        bad += check(got == status and said.getvalue().splitlines()[-1] == last, "the counters' test, %s: status %d" % (what, status),
                     "%s, %s" % (got, said.getvalue()))
    return bad
