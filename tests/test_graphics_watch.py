"""Check watched runs in port/graphics/watch_tests.py with synthetic output.

Cover room timing and memory reports, shape-file cleanup, runs that fall
behind by a frame and private windows.
"""

from pathlib import Path
from types import SimpleNamespace

import pytest


@pytest.fixture
def watch(monkeypatch, tmp_path):
    port = Path(__file__).resolve().parents[1] / "port"
    monkeypatch.syspath_prepend(str(port))
    monkeypatch.syspath_prepend(str(port / "graphics"))
    import watch_tests

    monkeypatch.setattr(watch_tests, "OUT", tmp_path)
    monkeypatch.setenv("HALO2_PORT_ROOT", str(tmp_path))
    monkeypatch.setenv("HALO2_PORT_VULKAN_DEVICE", "chosen")
    monkeypatch.setenv("WATCH_LOST", "1")
    monkeypatch.setenv("LD_LIBRARY_PATH", "previous")
    return watch_tests


PEAK_MB = 80
TOTAL = f"TOTAL reports 1, submissions 12, allocations live at most 3 ({PEAK_MB} MB), made 16, failed calls 2"


def test_watched_runs_clear_old_logs_and_select_the_device(watch, tmp_path, monkeypatch):
    def run(command, env):
        assert "WATCH_LOST" not in env
        assert not log.exists()
        if command == ["late", "days"]:
            assert "WATCH_LOG" not in env and "HALO2_PORT_GRAPHICS" not in env
            assert env["LD_LIBRARY_PATH"] == "previous"
        else:
            assert command == ["levels", "late"]
            assert env["HALO2_PORT_VULKAN_DEVICE"] == "chosen"
            assert env["LD_LIBRARY_PATH"] == str(tmp_path) + ":previous"
            assert env["HALO2_PORT_SHAPES"] == "keep"
            assert Path(env["WATCH_LOG"]) == log
            log.write_text("REPORT 2 x wrong layout\n" + TOTAL + "\nCODE compiled 9\n")
        return "done\n", "", 0

    monkeypatch.setattr(watch, "run_test_program", run)
    programs = {"late": "late", watch.LEVELS_TEST: "levels"}
    log = tmp_path / "case.log"
    job = ("case", [watch.LEVELS_TEST, "late"], {"HALO2_PORT_SHAPES": "keep"})
    got = watch.run_watched(tmp_path, programs, job)
    assert got == dict(status=0, lines=["done"], faults=["REPORT 2 x wrong layout"], most=PEAK_MB, made=16, failed=2)
    got = watch.run_watched(tmp_path, programs, ("case", ["days"], None))
    assert got == dict(status=0, lines=["done"], faults=[], most=0, made=0, failed=0)


def test_work_keeps_repeated_pictures_in_order(watch):
    results = {
        "work-1-headless": dict(lines=["hash a", "hash a", "hash b"]),
        "work-1-room-1": dict(lines=["hash a", "message", "hash a", "hash b"], failed=1),
        "work-1-room-2": dict(lines=["hash a", "hash b", "hash a"], failed=0),
    }
    errors = []

    def check(ok, error):
        if not ok:
            errors.append(error)

    assert watch.check_watch_work(results, check) == 1
    assert errors == ["work-1-room-2: 3 lines read, 3 in the headless run, the first other: hash b"]


@pytest.mark.parametrize("case", ["build failure", "no Vulkan", "pass", "faults"])
def test_room_runs_and_report_order(watch, tmp_path, monkeypatch, case):
    runs = []
    report = []
    monkeypatch.setattr(watch, "build_watch", lambda *args: tmp_path)
    monkeypatch.setattr(watch, "run", lambda cmd, log: SimpleNamespace(
        returncode=int(case == "build failure" and str(Path("port/graphics/host/test_clock.c")) in cmd)))

    def link(test, objects, log):
        assert objects[-2:] == [str(tmp_path / "room_test_vulkan.o"), "rest.o"]
        return test

    def run(exe, log, env, name, words):
        runs.append(name)
        assert "WATCH_LOST" not in env
        assert ("HALO2_PORT_VULKAN_DEVICE" in env) == ("WATCH_CARDS" not in env)
        if name in dict(watch.ROOM_SMALL):
            assert watch.WATCH_SHORT == 3
            assert env["WATCH_MB"] == f"{PEAK_MB - watch.WATCH_SHORT:.1f}"
        lines = ["backend headless" if case == "no Vulkan" else "backend vulkan", "hash abc"]
        if name == "told" and case == "pass":
            lines += ["stderr: graphics: a slow frame, 0:01 into the run: 710 ms, those before it 1. "
                      "700 ms the card's driver made 1 shader that nothing had drawn with before",
                      "stderr: graphics: slow frames in this run: 1 of 1, the longest 710 ms, 700 ms shaders"]
        if name == "addresses-few":
            lines.append("short of addresses")
        if name == "hang-twice":
            period = "after the last" if case == "faults" else "after the first hang, excluding hangs"
            lines.append(f"the backend drew 7 {period}")
        checks = [] if name == "exit" else [("PASS", "finished")]
        text = TOTAL.split(", made")[0] if name == "small-enough" else TOTAL
        failed = case == "faults" and name == "small"
        if failed:
            checks = [("FAIL", "draw")]
            text = "REPORT 1 x layout\n" + text
            lines.remove("hash abc")
        Path(env["WATCH_LOG"]).write_text(text)
        return dict(checks={"room": checks}, output="\n".join(lines), status=0, done=not failed)

    monkeypatch.setattr(watch, "build_test", link)
    monkeypatch.setattr(watch, "run_built", run)
    status = watch.run_room_test(["graphics_vulkan.o", "rest.o"], [], report)
    if case == "build failure":
        assert status == 1 and not runs and report == ["room_test.cpp: did not build"]
        return
    assert runs.index("ahead") < runs.index("hang")
    if case == "no Vulkan":
        assert status == 0 and "small" not in runs
        assert report == ["time and too little memory (room_test.cpp): NOT RUN: no Vulkan here"]
        return
    assert runs[-len(watch.ROOM_SMALL):] == [name for name, _ in watch.ROOM_SMALL]
    assert len(runs) == len(watch.ROOM_RUNS)
    if case == "pass":
        assert status == 0 and report[0].endswith(f"{len(runs) - 1} checks pass, 0 wrong")
    else:
        assert status == 1
        assert report[1:] == [
            "  FAIL room: small: draw",
            "  FAIL room: small: REPORT 1 x layout",
            "  FAIL room: small: ended with 0 after 1 checks",
            "  FAIL room: hang-twice: the draw count must cover all non-hanging frames after the first hang",
            "  FAIL room: told: no line names the shader: none at all",
            "  FAIL room: told: no line sums the slow frames up at the end: none at all",
            "  FAIL room: small: another picture than small-enough: [[], ['hash abc']]",
        ]


def test_shape_files_are_cleared_before_and_after_the_runs(watch, monkeypatch, tmp_path):
    paths = tuple(tmp_path / f"watch-{name}.shapes" for name in ("own", "waited", "lost"))
    paths[0].touch()

    def jobs(*listed):
        assert listed == paths
        return [("inside", [], {})]

    def run(folder, programs, job):
        for path in paths:
            assert not path.exists()
            path.touch()
        return dict(lines=["backend headless", "done 0"], status=0)

    monkeypatch.setattr(watch, "build_watch", lambda *args: tmp_path)
    monkeypatch.setattr(watch, "build_watch_programs", lambda *args: {})
    monkeypatch.setattr(watch, "watch_jobs", jobs)
    monkeypatch.setattr(watch, "run_watched", run)
    report = []
    assert watch.run_watch_test([], [], report) == 0
    assert report == ["the backend in trouble (watch_test.cpp): NOT RUN: no Vulkan here"]
    assert not any(path.exists() for path in paths)


def test_behind_stops_if_build_fails(watch, monkeypatch, tmp_path):
    file_picture = tmp_path / "behind_test-file.bmp"
    window_picture = tmp_path / "behind_test-window.bmp"
    file_picture.touch()
    window_picture.touch()
    monkeypatch.setattr(watch, "build_test", lambda *args: None)
    monkeypatch.setattr(watch, "run_built", lambda *args: pytest.fail("ran after a failed build"))
    report = []
    assert watch.run_behind_test([], [], report) == 1
    assert report == ["behind_test.cpp: did not build"]
    assert not file_picture.exists() and window_picture.exists()


def test_saved_frames_and_private_windows(watch, monkeypatch, tmp_path):
    pixels = bytes(range(8))
    monkeypatch.setattr(watch, "picture_rows", lambda path: (2, 1, pixels))
    monkeypatch.setenv("DISPLAY", "unused")
    for stem in ("frames_test-headless-window", "behind_test-window"):
        (tmp_path / (stem + ".bmp")).touch()
        (tmp_path / (stem + ".bmp.txt")).touch()

    def check_window(env, directory, number):
        assert "DISPLAY" not in env and env["SDL_VIDEODRIVER"] == "dummy"
        assert Path(env["XDG_RUNTIME_DIR"]) == tmp_path / "window-runtime" / directory
        assert env["HALO2_PORT_FRAME_NUMBER"] == str(number)
        picture = Path(env["HALO2_PORT_WINDOW_FRAME_FILE"])
        assert not picture.exists() and not picture.with_suffix(".bmp.txt").exists()

    run = watch.prepare_frame_run(watch.test_settings.fresh(), "headless", "window")
    check_window(run.env, "frames_test-" + run.mode, watch.FRAMES_WINDOW)
    skipped = []
    assert watch.skip_unavailable_frame_run(run, ["stderr: port window: no window"], "frames", skipped)
    assert skipped == ["frames (frames_test.cpp, headless-window): NOT RUN: no window here"]
    line = "frame %d 2 1 %08x" % (watch.FRAMES_WINDOW, watch.checksum(pixels))
    assert watch.check_saved_frame(run, [line, line + " extra"], True)[0]
    assert not watch.check_saved_frame(run, [line.replace(" 2 1 ", " 1 2 ")], True)[0]
    assert not watch.check_saved_frame(run, [line, "frame %d 2 1 00000000" % watch.FRAMES_WINDOW], True)[0]

    events = []
    program = tmp_path / "behind_test"
    assert watch.BEHIND_CHECKS == 5

    def build(test, objs, log):
        events.append(test)
        return program

    def behind(exe, log, env, tag):
        assert exe == program
        events.append(tag)
        number = watch.BEHIND_FIRST
        if tag == "window":
            number = watch.BEHIND_WINDOW_FRAME
            check_window(env, "behind_test", number)
        else:
            assert env["HALO2_PORT_FRAME_FILE_SECONDS"] == "0"
            Path(env["HALO2_PORT_FRAME_FILE"] + ".txt").write_text(f"frame\t{number}\nsize\t2 x 1\n")
        return dict(output="frame %d 2 1 %08x" % (number, watch.checksum(pixels)),
                    checks={"behind": [("PASS", "draw")] * watch.BEHIND_CHECKS}, done=True, status=0)

    monkeypatch.setattr(watch, "build_test", build)
    monkeypatch.setattr(watch, "run_built", behind)
    report = []
    assert watch.run_behind_test([], [], report) == 0
    assert events == ["behind_test.cpp", "file", "window"]
    assert len(report) == 2
