"""Check how the graphics test runners interpret small logs without a Vulkan driver.

The shape and pipeline checks use port/graphics/shape_tests.py (shapes).
The runners fixture lets the card and cache tests check reports without
compiling the test programs.
"""

import importlib.util
import subprocess
from pathlib import Path
from unittest.mock import MagicMock

import pytest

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


def test_checks_in_call_order():
    checks = {"z": [("PASS", "first"), ("FAIL", "second")], "empty": [], "a": [("PASS", "last")]}
    assert graphics.all_checks(checks) == [("PASS", "first"), ("FAIL", "second"), ("PASS", "last")]
    assert graphics.all_checks({}) == []


def test_counts_and_early_exit():
    lines = []
    runs = {"one": ("PASS first\nFAIL second\ndone 0\n", "", 0), "two": ("", "", 3)}
    assert graphics.count_passed_checks(runs, lines) == (1, 1)
    assert lines == ["  FAIL (one) second", "  two: stopped early or failed (exit 3)"]


def test_faults_and_passed_logs_keep_diagnostics_separate(tmp_path, monkeypatch):
    monkeypatch.setattr(graphics, "OUT", tmp_path)
    monkeypatch.setattr(graphics.test_settings, "fresh", dict)
    monkeypatch.setattr(graphics, "build_test", lambda *args: tmp_path / "faults")
    runs = {"on": ("PASS first\ndone 0\n", "FAIL diagnostic\n\nlast", 0),
            "bad": ("FAIL second\nFAIL third\ndone 1\n", "", 1),
            "late": ("PASS fourth\n", "", "timeout")}
    monkeypatch.setattr(graphics, "FAULTS_PARTS", {"headless": tuple(runs)})
    monkeypatch.setattr(graphics, "run_test_program", lambda args, env: runs.get(args[1], runs["on"]))
    report = []
    assert graphics.run_faults_test([], [], report) == 1
    assert report[0].endswith("3 parts, 2 checks pass, 2 fail; parts failing: bad, late")
    assert report[1:] == ["  FAIL second", "  FAIL third", "  late: stopped early or failed (exit timeout)"]
    passed = graphics.run_passed_cases(tmp_path / "passed", "headless")
    assert passed["error"] == runs["on"]
    for name in ("faults-headless-on.out", "passed-headless-error.out"):
        assert (tmp_path / name).read_text() == runs["on"][0] + "stderr: FAIL diagnostic\nstderr: \nstderr: last\n"


def test_shape_cases_keep_their_own_settings(tmp_path, monkeypatch):
    monkeypatch.setattr(shapes, "OUT", tmp_path)
    monkeypatch.setattr(shapes.test_settings, "fresh", lambda: {"LP_NUM_THREADS": "6"})
    monkeypatch.setenv("HALO2_PORT_VULKAN_DEVICE", "selected")
    runs = []

    def run(args, env):
        runs.append(env)
        return "", "", 0

    monkeypatch.setattr(shapes, "run_test_program", run)
    shapes.run_levels("levels", "headless", ["levels", 1], None)
    shapes.run_levels("levels", "listed", ["levels", 1], {"HALO2_PORT_SHAPES": "saved"})
    shapes.run_own("own", ("turn", [1], {"HALO2_PORT_SHAPES_WAIT": "0"}))
    shapes.fill_own_list("levels", tmp_path / "full")
    headless, listed, own, full = runs
    assert "HALO2_PORT_GRAPHICS" not in headless and headless["HALO2_PORT_SHAPES"] == "0"
    assert all(env["HALO2_PORT_RASTER_THREADS"] == "2" for env in runs)
    assert all(env["HALO2_PORT_VULKAN_DEVICE"] == "selected" for env in runs[1:])
    assert [env["LP_NUM_THREADS"] for env in runs] == ["6", "6", "6", "2"]
    assert listed["HALO2_PORT_SHAPES"] == "saved" and listed["HALO2_PORT_VULKAN_OPEN_SHAPES"] == "0"
    assert own["HALO2_PORT_SHAPES"] == str(tmp_path / "own-turn.shapes") and own["HALO2_PORT_SHAPES_WAIT"] == "0"
    assert full["HALO2_PORT_SHAPES"] == str(tmp_path / "full") and full["HALO2_PORT_OWN_SHAPES"] == "0"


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


def level_row(**counts):
    """Return a log row in LevelCounts order, filling unspecified counts with zero."""
    return list(shapes.LevelCounts(**dict(dict.fromkeys(shapes.LevelCounts._fields, 0), **counts)))


# Expected counts on the first visit to a level and on the return visit.
FIRST_VISIT = dict(loaded=1, passes=62, listed=62, made_ahead=62, ready=62, taken=28, wait_ms=10, temporary=49,
                   before_wait=1)
RETURN = dict(loaded=8, passes=62, listed=111, made_ahead=111, ready=111, taken=49, wait_ms=12)


def test_return_to_first_level():
    """Check that only loaded, wait_ms and before_wait may vary on a return visit."""
    row = level_row(**RETURN)
    assert shapes.level_return_ready(row)
    assert not shapes.level_return_ready(row[:10])
    for name in shapes.LevelCounts._fields:
        changed = level_row(**dict(RETURN, **{name: RETURN.get(name, 0) + 1}))
        assert shapes.level_return_ready(changed) == (name in ("loaded", "wait_ms", "before_wait"))


def test_level_counts_and_exact_lists():
    first = level_row(**FIRST_VISIT)
    pipelines = list(shapes.PipelineCounts(used_released=500, unused_released=55, rebuilt=1, used=96, unused=49))
    none_released = list(shapes.PipelineCounts(used_released=0, unused_released=0, rebuilt=0, used=1, unused=1))
    got = {"ahead": {"level": [first] * shapes.LEVELS + [level_row(**RETURN)], "kept": [pipelines]},
           "open": {"level": [level_row(**dict(FIRST_VISIT, temporary=0, before_wait=0))] * (shapes.LEVELS + 1)},
           "short": {"level": [level_row(**dict(FIRST_VISIT, ready=61))]},
           "off": {"level": [level_row()], "kept": [none_released]},
           "young": {"kept": [none_released]}, "settled": {"lines": ["list 49 0"]},
           "quiet": {"lines": ["quiet 25 1 24 0"] * 2}, "few": {"lines": ["few 62 20 0"]},
           "trails": {"lines": ["trails 0 made at a draw, 1 drawn"], "hash": ["a", "b"]},
           "trails-headless": {"hash": ["a", "b"]},
           "layers": {"lines": ["PASS layers taken"]}, "layers-light": {"lines": ["PASS layers taken"]}}
    wrong, check = shapes.check_runs({})
    shapes.check_levels_made(got, check)
    shapes.check_levels_other(got, check)
    assert not wrong
    got["settled"]["lines"] = ["list 49 00"]
    got["few"]["lines"] = ["few 62 missing 0"]
    shapes.check_levels_made(got, check)
    shapes.check_levels_other(got, check)
    assert len(wrong) == 2
    assert wrong[0].endswith("[['49', '00']]") and wrong[1].endswith("[['62', 'missing', '0']]")
    wrong.clear()
    got["few"]["lines"] = ["few 62 20 0"]
    got["layers"]["lines"] = ["backend headless", "done 0"]
    shapes.check_levels_other(got, check)
    assert wrong == ["layers: nothing was checked"]


def test_memory_ignores_revisit_and_requires_samples():
    """Check memory growth in MB since the third level.

    With pipeline releases, use the peak on later levels (140 - 100).
    With all pipelines kept, use the last new level (350 - 100).
    Both runs need a sample for the return visit, but its value (999)
    does not enter either calculation.
    """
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
    empty = shapes.AgainCounts(level_passes=0, unused_released=0, used_released=0, second_draw=0, third_draw=0)

    def again(**counts):
        """Format the five pipeline counts in the order used by the log."""
        row = empty._replace(**counts)
        return "again " + " ".join(map(str, row))

    got = {name: {"lines": [again()]} for name in ("seed", "check", "later")}
    first = again(level_passes=34, used_released=196, second_draw=5)
    got["first"] = {"lines": [first, "still 5"]}
    menu_passes = 14
    every = dict(level_passes=shapes.OWN_PASSES - menu_passes, used_released=shapes.OWN_PASSES, second_draw=menu_passes)
    got["every"] = {"lines": [again(**every), f"still {menu_passes}"]}
    got["late"] = {"lines": [again(**every, unused_released=1)]}
    wrong, check = shapes.check_runs({})
    shapes.check_own_again(got, check)
    assert not wrong
    got["seed"]["lines"] = ["again 1 2 3 0", "again 1 2 3 0 0 0"]
    shapes.check_own_again(got, check)
    assert wrong == ["seed: a pipeline made at a draw after a level came: ['again 1 2 3 0', 'again 1 2 3 0 0 0']"]
    wrong.clear()
    got["seed"]["lines"].append(again(level_passes=1, unused_released=2, used_released=3))
    got["first"]["lines"].pop(0)
    got["every"]["lines"][1] = f"still {menu_passes + 1}"
    shapes.check_own_again(got, check)
    assert [line.split(":")[0] for line in wrong] == ["first", "first", "every"]
    assert "missing or incomplete again record" in wrong[0]


def test_the_guide_names_as_many_runs_of_the_levels_as_the_report_counts(tmp_path, monkeypatch):
    monkeypatch.setattr(shapes, "OUT", tmp_path)
    monkeypatch.setattr(shapes, "run_levels", lambda exe, name, *job: name)
    runs = len(shapes.LEVELS_RUNS) + len(shapes.run_levels_with_lists("levels_test"))
    guide = (Path(ROOT) / "port/graphics/docs/tests.md").read_text()
    words = {23: "twenty-three", 24: "twenty-four", 25: "twenty-five"}
    assert "| levels | `levels_test.cpp`, %s runs |" % words[runs] in guide


def test_missing_kept_and_reference_picture_are_reported():
    wrong, check = shapes.check_runs({})
    names = ("ahead", "off", "young", "open", "short", "settled", "listed", "halved", "past_startup_limit",
             "known", "unknown", "kept", "stayed", "filed")
    got = {name: {"level": [], "kept": [], "hash": [], "lines": []} for name in names}
    got["off"]["level"] = [level_row()]
    shapes.check_levels_made(got, check)
    shapes.check_levels_listed(got, [], check)
    assert "off: something made ahead or given back" in wrong
    assert "past_startup_limit: not the headless device's pictures" in wrong


@pytest.fixture
def runners(monkeypatch, tmp_path):
    """Return card_tests and code_tests with stubbed builders and tmp_path as the watch folder.

    Start each run with an empty environment so host settings cannot affect the checks.
    """
    import card_tests
    import code_tests

    for module in (card_tests, code_tests):
        monkeypatch.setattr(module, "build_watch", lambda *args: tmp_path)
        monkeypatch.setattr(module, "build_test", lambda test, *args: test)
    monkeypatch.setattr(card_tests.test_settings, "fresh", dict)
    return card_tests, code_tests


def test_card_reports_keep_their_order(runners, monkeypatch, tmp_path):
    """Check simultaneous failures, repeated reports and the one allowed blend difference."""
    cards, _ = runners
    monkeypatch.setattr(cards.test_settings, "fresh", lambda: {"LD_LIBRARY_PATH": "first:second"})

    def draw(test, log, env, tag):
        output = "backend headless\npicture 10 00000001\n"
        checks = [("PASS", "pixels")]
        if "WATCH_LOG" in env:
            assert env["LD_LIBRARY_PATH"] == str(tmp_path) + ":first:second"
            output = "backend vulkan watch\npicture 10 00000001\n"
            if test == "pixel_test.cpp":
                output = output.replace("00000001", "00000002")
            if tag in ("least-draws", "made-red") and test == "pixel_test.cpp":
                Path(env["WATCH_LOG"]).write_text("REPORT b\nsummary\nREPORT a\nREPORT b\n")
                output = output.replace("watch", "other")
                checks = [("FAIL", "pixels")]
            else:
                output += "card counts 0 computes 1\n"
        return dict(output=output, checks={"draw": checks}, status=0, done=True)

    monkeypatch.setattr(cards, "run_built", draw)
    report = []
    assert cards.run_least_test([], [], report) == 1
    assert report[1:] == ["  FAIL least card: pixel_test.cpp, draws: " + problem for problem in
                          ("pixels", "REPORT a", "REPORT b", "not the queue or the counts this card has")]
    report = []
    assert cards.run_made_test([], [], report) == 1
    assert report[1:] == ["  FAIL made card: pixel_test.cpp, red: " + problem for problem in
                          ("drawn by backend vulkan other, not by the card", "pixels", "REPORT a", "REPORT b")]


def test_cache_folder_prepared_once(runners, tmp_path, monkeypatch):
    """A missing Vulkan device ends the store test after its first start."""
    _, code = runners
    runs = code.CodeRuns(tmp_path, {})
    prepared = []
    root = runs.root

    def prepare(name):
        prepared.append(name)
        return root(name)

    monkeypatch.setattr(runs, "root", prepare)
    monkeypatch.setattr(runs, "go", lambda *args, **kwargs: {"lines": ["backend headless"]})
    assert runs.store() is None
    assert prepared == ["store"]


@pytest.mark.parametrize("change", ["none", "paths", "picture"])
def test_cache_folder_compares_paths_and_picture(runners, tmp_path, monkeypatch, change):
    """Check that CodeRuns.store accepts an unchanged cache and flags new paths or a changed picture hash.

    Renaming a file changes its path while keeping the file count the same.
    """
    _, code = runners
    runs = code.CodeRuns(tmp_path, {})

    def start(home, name, **settings):
        cache = home / code.CODE_FOLDER
        if name == "store-first":
            cache.mkdir()
            (cache / "first").write_bytes(b"cache")
        elif name == "store-second":
            (cache / "index").touch()
            if change == "paths":
                (cache / "first").rename(cache / "second")
        elif name == "store-damaged":
            kept = "second" if change == "paths" else "first"
            assert (cache / kept).read_bytes() == b"ca"
        elif name == "store-own":
            Path(settings["MESA_SHADER_CACHE_DIR"]).mkdir()
        picture = "hash 2" if name == "store-second" and change == "picture" else "hash 1"
        return {"lines": ["backend vulkan"], "hashes": [picture]}

    monkeypatch.setattr(runs, "go", start)
    assert runs.store() == 1
    if change == "paths":
        assert runs.wrong == ["store: the cache file paths changed on the second start (before 1, after 1)"]
    elif change == "picture":
        assert runs.wrong == ["store: the picture hashes changed on the second start"]
    else:
        assert not runs.wrong


def test_cache_worker_failure_survives_a_skipped_store(runners, monkeypatch):
    """The last worker's exception must reach the caller even if the first worker skipped its test."""
    _, code = runners
    monkeypatch.setattr(code, "build_program", lambda name, *args: name)
    for method in ("store", "off", "damaged", "cards", "killed", "most", "slow", "lost"):
        monkeypatch.setattr(code.CodeRuns, method, lambda self: None)

    def fail(self):
        raise RuntimeError("lost device")

    monkeypatch.setattr(code.CodeRuns, "lost_last", fail)
    with pytest.raises(RuntimeError, match="lost device"):
        code.run_code_test([], [], [])


def test_checks_keep_loader_reports_before_incomplete_run(runners):
    cards, _ = runners
    run = dict(checks={"first": [("PASS", "ok"), ("FAIL", "wrong")], "second": [("PASS", "ok")]},
               status=0, done=True)
    assert cards.check_results(run, ["report"], ", not in the lighter way") == (
        2, ["wrong", "report", "ended with 0 after 3 checks, not in the lighter way"])
    assert cards.check_results(dict(run, checks={})) == (0, ["ended with 0 after 0 checks"])
    assert cards.check_results(dict(run, status="timeout", done=False)) == (
        2, ["wrong", "ended with timeout after 3 checks"])


def test_vulkan_backend_must_start_a_line(runners):
    cards, _ = runners
    for prefix in ("", "note\n", "backend headless\r\n"):
        assert cards.vulkan_line(prefix + "backend vulkan watch\ndone 0") == "backend vulkan watch"
    for output in ("", "stderr: backend vulkan", " backend vulkan"):
        assert cards.vulkan_line(output) is None


def test_light_clears_only_its_own_log(runners, tmp_path, monkeypatch):
    cards, _ = runners
    log = tmp_path / "pixel_test-halftexels.log"
    log.write_text("REPORT stale\n")
    other = tmp_path / "pixel_test-half.log"
    other.touch()

    def draw(exe, lines, env, tag):
        assert Path(env["WATCH_LOG"]) == log and not log.exists()
        assert tag == "light-halftexels"
        return {"output": "PASS first\nstderr: " + cards.LIGHT_CHOSEN + "\nPASS second"}

    monkeypatch.setattr(cards, "run_built", draw)
    got = cards.run_with_light("test", "pixel_test.cpp", "half texels", {}, tmp_path, [])
    assert got["way"] == cards.LIGHT_CHOSEN and not got["faults"] and other.exists()


def test_cache_loader_and_recovery_arguments(runners, tmp_path, monkeypatch):
    cards, code = runners
    runs = code.CodeRuns(tmp_path, {})
    log = tmp_path / "watch.log"
    assert cards.watch_lines(log) == []
    log.write_bytes(b"one\ntwo\xff\n")
    assert cards.watch_lines(log) == ["one", "two\ufffd"]
    for path in ("", "first:second"):
        monkeypatch.setenv("LD_LIBRARY_PATH", path)
        assert runs.environment(tmp_path, log, {})["LD_LIBRARY_PATH"] == str(tmp_path) + (":" + path if path else "")
    assert code.recovery_args(losses=1, reopenings=1, backend_active=True, pause_ms=50) == ("again", 1, 1, 1, 50)
    assert code.recovery_args(losses=1, reopenings=0, backend_active=False, pause_ms=0) == ("again", 1, 0, 0, 0)


def test_checks_of_one_rule_share_a_run_per_card_whatever_the_order_of_settings(runners, monkeypatch):
    cards, _ = runners
    calls = []
    rules = [("sample", {"WATCH_CARDS": "red", "WATCH_LOST": "1"}, "bad call"),
             ("sample", {"WATCH_LOST": "1", "WATCH_CARDS": "red"}, -3),
             ("sample", {"WATCH_CARDS": "blue"}, None)]

    def run_rule(args, env):
        calls.append(env["WATCH_CARDS"])
        if env["WATCH_CARDS"] == "red":
            Path(env["WATCH_LOG"]).write_text("REPORT bad call\n")
            return "result -3\ndone sample\n", "", 0
        return "done sample\n", "", 0

    monkeypatch.setattr(cards, "RULES", rules)
    monkeypatch.setattr(cards, "run", lambda args, log: subprocess.CompletedProcess(args, 0, stderr=""))
    monkeypatch.setattr(cards, "run_test_program", run_rule)
    report = []
    assert cards.run_rules_test([], [], report) == 0
    assert sorted(calls) == ["blue", "red"]
    assert report[0].endswith("2 runs, 2 rules and refusals told, 1 runs that keep every rule and are reported for nothing, 0 wrong")


def test_cache_counts_keep_the_first_report_and_failure_text(runners, tmp_path, monkeypatch):
    _, code = runners
    runs = code.CodeRuns(tmp_path, {"plain": "unused"})
    monkeypatch.setattr(code.subprocess, "Popen", MagicMock())
    monkeypatch.setattr(runs, "finish", lambda process, until: 0)
    logs = iter([[], ["CODE compiled 5, found 2, bytes given 64, asked for 3 times", "CODE 0 0 0 0"], ["CODE compiled 4,"]])
    monkeypatch.setattr(code, "watch_lines", lambda path: next(logs))
    assert runs.go(tmp_path, "missing")["code"] == [0, 0, 0, 0]
    got = runs.go(tmp_path, "first")
    runs.first_of("first", got)
    assert runs.wrong == ["first: a first start that compiled nothing or was given code: [5, 2, 64, 3]"]
    assert runs.go(tmp_path, "interrupted")["code"] == [4]
    assert runs.wrong[1:] == ["interrupted: the CODE line breaks off after [4]"]
