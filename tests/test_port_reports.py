"""Check speed and window reports on small inputs without running the game.

The speed tests cover sample tables, processor selection and the helpers in
port/speed/tests. The window tests cover log messages, graphics card advice
and the demo's check for a missing card.
"""

from pathlib import Path
import sys
from unittest.mock import Mock

import pytest

PORT = Path(__file__).resolve().parents[1] / "port"


@pytest.fixture
def speed_path(monkeypatch):
    """Let the speed tools import their own tests package for the duration of this test."""
    monkeypatch.syspath_prepend(str(PORT / "speed"))
    # Restore any previously imported tests package and leave no speed helpers under its name.
    def test_modules():
        return [name for name in sys.modules if name == "tests" or name.startswith("tests.")]

    for name in test_modules():
        monkeypatch.delitem(sys.modules, name)
    yield
    for name in test_modules():
        del sys.modules[name]


def test_sample_order_and_boundaries(speed_path, tmp_path):
    """The scene and main table break ties in file order, even when a scene has a gap in it.
    The window table breaks ties in time order.

    A sample is (milliseconds, thread, address). A row of progress is (seconds, frames, draws, triangles)."""
    from measure import run_files, run_tables, scenes, source_lines, stages
    from tests.common import MAIN, write_samples

    samples = [(4000, MAIN, 0x20), (0, MAIN, 0x10), (2007, MAIN, 0x10), (6000, MAIN, 0x10)]
    write_samples(tmp_path, samples)
    run_files.write_progress(tmp_path / "progress.tsv", [(0, 0, 0, 0), (2, 1, 5, 0), (4, 2, 6, 0), (6, 3, 11, 0)])
    run = run_files.KeptRun(tmp_path)
    run.maps = [(0x10, 0x20, 0, stages.PIXEL_CODE_MAP), (0x20, 0x30, 0, stages.VERTEX_CODE_MAP)]
    scene = scenes.find_scene(run, 5)
    assert [stage for _, stage, _ in scene["functions"]] == [stages.VERTEX_CODE, stages.PIXEL_CODE]
    assert scene["owners"] == [(stages.owner_of(stage), 1.0) for stage in (stages.VERTEX_CODE, stages.PIXEL_CODE)]
    table = run_tables.MainTable(run)
    lines, _ = table.windows("Windows", "Time", [("tie", 2, 6), ("empty", 7, 8)])
    assert lines[-3].endswith(stages.PIXEL_CODE + " 50.0% |")
    assert lines[-2].endswith(" - |")
    _, tied = table.make(5, (0, 6), 0)
    assert [stage for _, stage, _ in tied["stages"]] == [stages.VERTEX_CODE, stages.PIXEL_CODE]
    _, tied = table.make(5, (2, 6), 0)
    assert [stage for _, _, stage, _ in tied["functions"]] == [stages.VERTEX_CODE, stages.PIXEL_CODE]
    _, empty = table.make(5, (7, 8), 0)
    assert (empty["groups"], empty["stages"], empty["functions"]) == ({}, [], [])
    # All three readers include the sample at the start and exclude the one at the end.
    span = (2.007, 6)
    _, kept = table.make(5, span, 0)
    assert kept["groups"] == {"main thread": 2}
    assert run.between(*span) == [samples[2], samples[0]]
    assert source_lines.samples_of(run, span, None) == [samples[0], samples[2]]


def test_scene_owner_rows(speed_path):
    """Keep first appearance order across scenes and fill absent owners with zero."""
    from measure.side_by_side import compare_scenes

    scene = {"frames": 1, "fps": 1, "triangles a frame": 0, "main ms a frame": 3,
             "others processor-seconds a frame": 0, "functions": []}
    lines = compare_scenes([("a", dict(scene, owners=[("port", 2), ("game", 1)])),
                            ("b", dict(scene, owners=[("game", 2), ("host", 1)]))])
    start = lines.index("| Main thread by owner, ms a frame | a | b |") + 2
    assert lines[start:start + 3] == ["| port | 2.00 | 0.00 |", "| game | 1.00 | 2.00 |", "| host | 0.00 | 1.00 |"]


def test_other_processor_time(speed_path):
    """The frame filter uses the measured difference. Only the displayed processor count has a floor."""
    from measure.frame_times import processors_in, quiet_frames

    first = dict(seconds=0, busy=0, ran=0, frames=0, main=0, load=0)
    last = dict(first, seconds=2, busy=1, ran=2)
    rows = [{"at": 1}]
    assert quiet_frames(rows, [first, first, last], -0.5) == rows
    assert processors_in([first, last], 0, 2)["others"] == 0


def test_quiet_processor_ties(speed_path):
    """Processor number breaks ties within a node and across the full set."""
    from measure.processors import quietest

    free = [3, 2, 1]
    assert quietest({}, {}, 2, free, [free]) == [1, 2]
    assert quietest({}, {}, 2, free) == [1, 2]


def test_host_test_uses_last_matching_line(speed_path, monkeypatch):
    from tests import programs

    monkeypatch.setattr(programs, "built", lambda *args: (sys.executable, ""))
    runs = programs.host_test("output", "draw_test.c", [
        ("-c", "print('draw: 1\\ndraw: 2\\nother: 3')", "as set"),
        ("-c", "print('other: 4')", "as set")])
    assert [(r.code, r.line, r.numbers) for r in runs] == [(0, "draw: 2", [2]), (0, "", [])]


def test_sampler_read_failures(speed_path, tmp_path, monkeypatch):
    from tests import sampled

    failed = Mock()
    monkeypatch.setattr(sampled, "check", failed)
    samples = tmp_path / "samples.bin"
    for description in ("missing", "short"):
        assert sampled.read_test_run(samples, None, description) is None
        samples.touch()
    assert [call.args[:2] for call in failed.call_args_list] == [("missing", False), ("short", False)]
    assert failed.call_args_list[1].args[2] == "short header"


def test_pixel_draws_and_missing_arm_tools(speed_path, monkeypatch, capsys):
    from tests import drawing_pixels

    draws, random_thousands_skipped, no_fault = 17, 3, 0
    runs = drawing_pixels.draw_forms(draws, ["no level kept"])
    assert [form for _, _, _, form in runs] == drawing_pixels.PLAIN_FORMS + ["no level kept"]
    usual = (draws, 0, no_fault)
    second = (draws, random_thousands_skipped, no_fault)
    assert [args[:3] for args in runs] == [usual, second] + [usual] * (len(runs) - 2)
    missing = Mock(return_value="missing: qemu-aarch64")
    monkeypatch.setattr(drawing_pixels, "lacks_arm", missing)
    drawing_pixels.vector_steps()
    missing.assert_called_once_with()
    assert capsys.readouterr().out == "the vector steps: not compared, missing: qemu-aarch64\n"


@pytest.fixture
def window_path(monkeypatch):
    """Make the demo modules importable as they are from port/window."""
    monkeypatch.syspath_prepend(str(PORT / "window"))


def test_run_folder_messages(window_path, tmp_path, capsys):
    """Data messages precede drive messages, even when the log interleaves them."""
    import demo_run

    (tmp_path / "run.log").write_bytes(b"port runtime: drives: bad \xff\nport link: game data: caf\xc3\xa9\n"
                                       b"other: ignored\nport link: game data: second\n")
    demo_run.report_run(tmp_path, 0, False)
    assert capsys.readouterr().out.splitlines()[-5:] == [
        "what is wrong with the folder of the game's data (the game's own lines in the run's log):",
        "  café", "  second",
        "what is wrong with the folders the game's drives are on (the game's own lines in the run's log):",
        "  bad \ufffd"]


def test_missing_card_and_software_driver_give_the_same_advice(window_path, monkeypatch, capsys):
    import demo_cards

    monkeypatch.setattr(demo_cards, "host_cards", lambda: [("NVIDIA", "nvidia")])
    monkeypatch.setattr(demo_cards, "drivers_only_64", lambda: [demo_cards.NVIDIA_LIBRARY])
    monkeypatch.setattr(demo_cards, "nvidia_version", lambda: "550.1")
    expected = demo_cards.card_advice([("NVIDIA", "nvidia")], [demo_cards.NVIDIA_LIBRARY], "550.1")
    for devices, status in (([], 1), ([(demo_cards.CARD_SOFTWARE, "software")], 0)):
        monkeypatch.setattr(demo_cards, "graphics_devices", lambda env: (devices, "no card"))
        assert demo_cards.print_cards("") == status
        assert capsys.readouterr().out.splitlines()[-len(expected):] == expected
        taken = demo_cards.device_taken(devices, "")
        assert demo_cards.graphics_said(devices, "no card", taken, "")[1] == expected
    second = demo_cards.second_card_advice([("NVIDIA", "nvidia")], [demo_cards.NVIDIA_LIBRARY], "550.1")
    assert second[1:] == [line for line in expected if line.startswith("  ")]


def test_failed_probe_stops_the_card_check_before_a_real_build(window_path, tmp_path, monkeypatch):
    pytest.importorskip("fcntl")
    import demo_test

    probe = Mock(returncode=0, stdout="  what draws the game: not known (probe failed)\n")
    run = Mock(return_value=probe)
    monkeypatch.setattr(demo_test, "run", run)
    assert not demo_test.missing_card_refused([], {}, tmp_path, tmp_path)
    run.assert_called_once()
    assert "--dry-run" in run.call_args.args[0]
