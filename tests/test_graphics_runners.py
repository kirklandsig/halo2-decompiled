"""Exercise the graphics test reports with small logs, including interrupted runs."""

import importlib.util
from pathlib import Path

from xbe import ROOT

# Loading the runner also puts its sibling modules on the import path.
spec = importlib.util.spec_from_file_location("graphics_test", Path(ROOT) / "port/graphics/test.py")
graphics = importlib.util.module_from_spec(spec)
spec.loader.exec_module(graphics)
import shape_tests as shapes  # noqa: E402


def test_vulkan_defaults_and_overrides(monkeypatch):
    monkeypatch.delenv("HALO2_PORT_VULKAN_DEVICE", raising=False)
    env = {}
    graphics.set_vulkan_environment(env)
    assert env == {"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_VULKAN_DEVICE": graphics.SOFTWARE_VULKAN_DEVICE,
                   "LP_NUM_THREADS": "4"}
    monkeypatch.setenv("HALO2_PORT_VULKAN_DEVICE", "other")
    env["LP_NUM_THREADS"] = "2"
    graphics.set_vulkan_environment(env)
    assert env["HALO2_PORT_VULKAN_DEVICE"] == "other" and env["LP_NUM_THREADS"] == "2"


def test_counts_and_early_exit():
    lines = []
    runs = {"one": ("PASS first\nFAIL second\ndone 0\n", "", 0), "two": ("", "", 3)}
    assert graphics.count_passed_checks(runs, lines) == (1, 1)
    assert lines == ["  FAIL (one) second", "  two: stopped early or failed (exit 3)"]


def test_saved_lists_can_be_removed_twice(tmp_path):
    paths = [tmp_path / name for name in ("first", "waits", "draws")]
    paths[0].touch()
    paths[2].touch()
    shapes.remove_lists(paths)
    shapes.remove_lists(paths)
    assert not any(path.exists() for path in paths)


def test_kept_totals_and_per_level_rows(tmp_path, monkeypatch):
    monkeypatch.setattr(shapes, "OUT", tmp_path)
    monkeypatch.setattr(shapes.test_settings, "fresh", dict)
    logs = {"levels": "kept 2 1 3 4 5 6\nmemory 2 340\nmemory 3\n", "kept": "kept 12 0\n"}
    monkeypatch.setattr(shapes, "run_test_program", lambda args, env: (logs[args[1]], "", 0))
    levels = shapes.run_levels("test", "ahead", ["levels", 4], None)
    assert levels["kept"] == [[1, 3, 4, 5, 6]]
    assert levels["memory"] == [340]
    assert shapes.run_levels("test", "kept", ["kept"], None)["kept"] == [[12, 0]]


def test_failures_keep_run_order():
    wrong, check = shapes.check_runs({"a": {"status": 2, "lines": ["PASS first", "FAIL second"]},
                                     "b": {"status": 0, "lines": ["FAIL third"]}})
    check(True, "ok")
    check(False, "pictures differ")
    assert wrong == ["a: ended with 2", "a: FAIL second", "b: FAIL third", "pictures differ"]


def test_return_to_first_level():
    row = [8, 62, 0, 111, 111, 111, 49, 0, 1846, 0, 0, 0]
    assert shapes.level_return_ready(row)
    assert not shapes.level_return_ready(row[:10])
    for column in range(len(row)):
        changed = row.copy()
        changed[column] += 1
        assert shapes.level_return_ready(changed) == (column in (0, 8, 11))


def test_memory_ignores_revisit_and_requires_samples():
    wrong, check = shapes.check_runs({})
    got = {"ahead": {"memory": [0, 0, 100, 110, 140, 103, 98, 999]},
           "off": {"memory": [0, 0, 100, 200, 500, 300, 350, 999]}}
    assert shapes.levels_memory(got, check) == (40, 250)
    assert not wrong
    got["ahead"]["memory"] = []
    got["off"]["memory"].pop()
    assert shapes.levels_memory(got, check) == ("unknown", "unknown")
    assert wrong == ["ahead: missing memory samples (0 of 8)", "off: missing memory samples (7 of 8)"]


def test_again_and_still_use_the_same_level_pass_count():
    got = {name: {"lines": ["again 0 0 0 0 0"]} for name in ("seed", "check", "later")}
    got["first"] = {"lines": ["again 34 0 196 5 0", "still 5"]}
    every = shapes.OWN_PASSES  # Fourteen of them are the menus', the others the levels'.
    got["every"] = {"lines": ["again %d 0 %d 14 0" % (every - 14, every), "still 14"]}
    got["late"] = {"lines": ["again %d 1 %d 14 0" % (every - 14, every)]}
    wrong, check = shapes.check_runs({})
    shapes.check_own_again(got, check)
    assert not wrong
    got["first"]["lines"].pop(0)
    got["every"]["lines"][1] = "still 15"
    shapes.check_own_again(got, check)
    assert [line.split(":")[0] for line in wrong] == ["first", "first", "every"]
    assert "missing or incomplete again record" in wrong[0]


def test_missing_kept_and_reference_picture_are_reported():
    wrong, check = shapes.check_runs({})
    names = ("ahead", "off", "young", "open", "short", "settled", "listed", "halved", "behind",
             "known", "unknown", "kept", "stayed", "filed")
    got = {name: {"level": [], "kept": [], "hash": [], "lines": []} for name in names}
    got["off"]["level"] = [[0] * 12]
    shapes.check_levels_made(got, check)
    shapes.check_levels_listed(got, [], check)
    assert "off: something made ahead or given back" in wrong
    assert "behind: not the headless device's pictures" in wrong
