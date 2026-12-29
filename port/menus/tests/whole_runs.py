"""Check run.py on whole runs, with small programs in place of the game and of the harness that starts it.
The checks cover the guard, which stops a run at a campaign screen or at a game start that the script did not ask for.
They also cover when a path is called good, --ready, the Windows program, and that no game is left running.

Start with guard_stops_a_campaign_screen. Like most checks here it builds a game from tests/stand_ins.py, runs run.py
on it and reads the table. watch_in_process runs the watch alone, without run.py."""
import argparse
import contextlib
import json
import multiprocessing.pool
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import textwrap

from runner import MENUS, PLAYERS_GAME, ROOT
from runner.commands import FOLLOW_ENV
from runner.gamepads import INPUT, INPUT_STATES, READ_BUTTONS
from runner.linux_program import LinuxProgram, symbol_address
from runner.pictures_drawn import frame_counts
from runner.presses import press_rows
from runner.processes import alive, end_run
from runner.run_report import STILL_ENDED, STILL_GOING
from runner.screens import MANAGER, state_at
from runner.session import slots_words
from runner.watch import ROW_LOST_AFTER, Watch
from runner.windows_program import WINDOWS_LIBRARY, WINDOWS_TAG
from winplay import image as winplay_image
from tests.common import (
    check, processes_running, read_file, read_json, read_table, replaced, run_on_watch_clock, run_py, scratch_root,
    wait_for, written)
from tests.stand_ins import (
    GAME_C, GAME_START_C, GUARD_PLAY, GUARD_SCRIPT, HELD_GAME_C, HELD_SCRIPT, LOBBY_GAME_C, READY_GAME_C,
    READY_PLAY, READY_SCRIPT, SCRIPT, STAND_IN, WHOLE_GAME_C, WHOLE_PLAY, WHOLE_SCRIPT, WINDOWS_GAME_AT,
    WINDOWS_GAME_C, WINE_SH, build_game)
from tests.watch_clock import WatchTime, replacements

# what a table says of the preferences where port/play began the run on new ones
FORGOTTEN = "reset (port/play's --forget-preferences: no word in its report)"


@check
def parallel_runs_each_tag_in_a_thread():
    """--parallel plays scripts with different link tags side by side and writes every table and one summary."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        fake = written(os.path.join(d, "fake_play.py"), STAND_IN)
        sdir = os.path.join(d, "scripts")
        os.makedirs(sdir)
        paths = []
        for name, tag in (("one", ""), ("two", " --tag menus-other")):
            paths.append(os.path.join(sdir, name + ".txt"))
            written(paths[-1], SCRIPT.replace("# menus: --seconds 60\n", "# menus: --seconds 60%s\n" % tag))
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = run_py(*paths, "--play", fake, "--out", out, "--menus-out", mout, "--parallel")
        assert p.returncode == 1, p.stdout + p.stderr
        for name in ("one", "two"):
            data = read_table(mout, name)
            assert [r["line"] for r in data["presses"]] == [3, 4, 5] and data["stop"].startswith("signal 11"), (
                    data["presses"])
        assert read_table(mout, "two")["settings"]["tag"] == "menus-other"
        summary = read_file(os.path.join(mout, "summary.txt"))
        assert "one: 0 of 3" in summary and "two: 0 of 3" in summary, summary


@check
def guard_stops_a_campaign_screen():
    """The guard stops a run when a screen of the campaign's opens, and --table-only writes the same readings again.
    The stand-in game shows the main menu (0x6) for two seconds and then the campaign options (0xda)."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C)
        fake = written(os.path.join(d, "guard_play.py"), GUARD_PLAY)
        script = written(os.path.join(d, "path.txt"), GUARD_SCRIPT)
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = run_on_watch_clock(script, "--play", fake, "--out", out, "--menus-out", mout, "--port-out",
                               os.path.join(d, "port"), env=env)
        assert p.returncode == 1, p.stdout + p.stderr
        assert os.path.exists(image + ".stopped"), "the run was not stopped: " + p.stdout
        data = read_table(mout, "path")
        assert data["guard"]["screen"] == 0xda, data["guard"]
        assert "guard stopped the run" in data["stop"], data["stop"]
        assert [o["top"] for o in data["screens"]][:2] == [6, 0xda], data["screens"]
        assert data["seen"], "the guard's readings are not kept"
        # no run report: the presses come from the script's own times
        assert [(r["step"], r["as expected"]) for r in data["presses"]] == [
            ("start-button down (script time)", "yes")], data["presses"]
        # the stopped run's table again, from the readings the table keeps
        p = run_on_watch_clock(script, "--table-only", "--play", fake, "--out", out, "--menus-out", mout, "--port-out",
                               os.path.join(d, "port"), env=env)
        assert p.returncode == 1, p.stdout + p.stderr
        again = read_table(mout, "path")
        for key in ("guard", "screens", "presses", "stop"):
            assert again[key] == data[key], (key, again[key], data[key])


def has_open(pid, path):
    """Whether the process PID has PATH open."""
    folder = "/proc/%d/fd" % pid
    try:
        return any(os.readlink(os.path.join(folder, n)) == path for n in os.listdir(folder))
    except OSError:                     # (a file that was closed in this moment: the next look tells)
        return False


@contextlib.contextmanager
def stand_in_runs(d, with_runner=True):
    """Run a stand-in game under the guard check's harness in D, which run.py starts unless WITH_RUNNER is false.
    Yields the process started here, the game's process id, and a function that lists which of these processes are
    left. Whatever is left at the end is killed."""
    image, fake = build_game(d, GAME_C), written(os.path.join(d, "guard_play.py"), GUARD_PLAY)
    script = written(os.path.join(d, "path.txt"), GUARD_SCRIPT)
    command = [os.path.join(MENUS, "run.py"), script, "--no-guard", "--play", fake, "--out", os.path.join(d, "play"),
               "--menus-out", os.path.join(d, "menus"), "--port-out", os.path.join(d, "port")] if with_runner else [
                   fake, "--name", "x", "--out", d]
    process = subprocess.Popen([sys.executable] + command, cwd=ROOT, env=dict(os.environ, MENUS_TEST_GAME=image),
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def left():
        return processes_running(image, fake)
    try:
        game = wait_for(lambda: [pid for pid, _, command in left() if fake not in command])
        assert game, "the stand-in game never started"
        yield process, game[0], left
    finally:
        for pid, _, _ in left():
            with contextlib.suppress(OSError):
                os.kill(pid, signal.SIGKILL)
        process.kill()
        process.wait()


@check
def nothing_is_left_of_a_runner_that_is_killed():
    """The runner is killed outright while the game is stopped, as the guard's gate stops it: the harness ends its game
    and itself."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d, stand_in_runs(d) as (runner, game, left):
        os.kill(game, signal.SIGSTOP)
        runner.kill()
        runner.wait(300)
        wait_for(lambda: not left())
        assert not left(), "left behind after the runner was killed: %s" % left()


@check
def a_runner_asked_to_end_stops_its_run():
    """SIGTERM to the runner: it stops its run the guard's way (port/play's SIGTERM) and ends, with no good word."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d, stand_in_runs(d) as (runner, game, left):
        assert wait_for(lambda: has_open(runner.pid, "/proc/%d/mem" % game)), "the runner never read its game"
        runner.send_signal(signal.SIGTERM)
        assert runner.wait(300) == 1, "the runner did not end on SIGTERM, or called a stopped run good"
        assert os.path.exists(os.path.join(d, "port", "menus", "image-run.elf.stopped")), (
                "the runner did not stop its run on SIGTERM")
        assert not left(), "left behind after the runner's SIGTERM: %s" % left()


@check
def the_harness_ends_with_its_game():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d, stand_in_runs(d, with_runner=False) as (
            harness, game, _):
        os.kill(game, signal.SIGKILL)
        assert harness.wait(300) == 0, "the harness did not end with its game"


@check
def guard_stops_a_lobby_start():
    """The guard stops a run the moment the lobby's session shows a game start asked for, and the table keeps the
    session manager's readings."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, LOBBY_GAME_C)
        fake = written(os.path.join(d, "guard_play.py"), GUARD_PLAY)
        script = written(os.path.join(d, "lobby.txt"), "# a test path for the lobby's start\n"
                "1     press start-button 8    # split screen lobby [0xe]: start (the stand-in reads no pad)\n")
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = run_on_watch_clock(script, "--play", fake, "--out", out, "--menus-out", mout, "--port-out",
                               os.path.join(d, "port"), env=env)
        assert p.returncode == 1, p.stdout + p.stderr
        assert os.path.exists(image + ".stopped"), "the run was not stopped: " + p.stdout
        data = read_table(mout, "lobby")
        assert data["guard"]["screen"] == 0xe and "countdown" in data["guard"]["text"], data["guard"]
        assert data["guard"]["second"] == data["sessions"][-1][0] and 2 <= data["guard"]["second"] < 2.2, data["guard"]
        assert "guard stopped the run" in data["stop"] and "countdown" in data["stop"], data["stop"]
        # (each row after its second: manager state, session state, countdown flag, machines, players)
        assert [row[1:] for row in data["sessions"]] == [[1, 3, 0, 2, 2], [1, 3, 1, 2, 2]], data["sessions"]
        text = read_file(os.path.join(mout, "lobby.txt"))
        assert "session manager (second: manager state / session state / countdown flag" in text, text
        # the player slots: the first pad alone, then the second with the same profile handle
        first = [0x1ec00000, 0, 0]
        assert [row[1:] for row in data["slots"]][-2:] == [[first, None, None, None],
                                                           [first, [0x1ec00000, 1, -1], None, None]], data["slots"]
        assert "player slots (second: pads 1 to 4" in text, text
        assert "0x1ec00000 (controller 0, session user 0) - - -" in text, text
        assert ("0x1ec00000 (controller 0, session user 0) 0x1ec00000 (controller 1, session user -1) - - "
                "(pads 1 and 2 hold one handle)") in text, text
        assert slots_words([2.0, (0x1ec00000, 0, -1), None, (0x1ec00100, 2, 1), None]) == \
            "2.0: 0x1ec00000 (controller 0, session user -1) - 0x1ec00100 (controller 2, session user 1) -"
        summary = read_file(os.path.join(mout, "summary.txt"))
        assert re.search(r"the guard stopped the run at [0-9.]+ s: the lobby's start", summary), summary
        # the stopped run's table again, from the readings the table keeps
        p = run_on_watch_clock(script, "--table-only", "--play", fake, "--out", out, "--menus-out", mout, "--port-out",
                               os.path.join(d, "port"), env=env)
        assert p.returncode == 1, p.stdout + p.stderr
        again = read_table(mout, "lobby")
        for key in ("guard", "screens", "presses", "stop", "sessions", "slots"):
            assert again[key] == data[key], (key, again[key], data[key])


@check
def guard_lets_a_game_start_go_on():
    """With --game-start the guard lets the lobby's start, the session manager's start and in-game states and a pause
    screen in a second player's window (channel 5, window 1) go on, and still stops the run at a campaign screen; the
    table names the pause screen and the dialog in that window. The table also has the variants, the game options'
    rows, the handicap and the finish countdown, and --table-only writes the same readings again."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_START_C)
        fake = written(os.path.join(d, "guard_play.py"), GUARD_PLAY)
        script = written(os.path.join(d, "start.txt"),
                         "# a test path for a game start\n# menus: --game-start --cache test-game\n"
                         "1     press start-button 8    # split screen lobby [0xe]: start (the stand-in reads no pad)\n"
                         "level mark                    # [any]: the level begins\n"
                         "+60   tap start-button        # in the game [any]: start\n"
                         "+15   tap b-button            # pause screen [0xc3]: B\n")
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        # The script itself goes to port/play, and the runtime makes its level mark. Only with --ready does the runner
        # write a copy in run-scripts that the runtime goes on reading. The runner reads no level start of its own.
        p = run_on_watch_clock(script, "--play", fake, "--out", out, "--menus-out", mout, "--port-out",
                               os.path.join(d, "port"), env=env)
        assert p.returncode == 1, p.stdout + p.stderr
        assert " --script %s " % script in p.stdout and FOLLOW_ENV not in p.stdout, p.stdout
        assert not os.path.exists(os.path.join(mout, "run-scripts")), os.listdir(mout)
        data = read_table(mout, "start")
        assert data["settings"]["level mark"] == "runtime", data["settings"]
        assert "levels" not in data and "game" not in data and data["taps"] is None, sorted(data)
        assert data["guard"] and data["guard"]["screen"] == 0xda, data["guard"]
        assert 4 <= data["guard"]["second"] < 4.2, data["guard"]
        states = [row[1] for row in data["sessions"]]
        assert 2 in states and 3 in states, data["sessions"]        # (2: start game, 3: in game)
        text = read_file(os.path.join(mout, "start.txt"))
        assert "5.1 c_mp_pause_game_screen (0xc3)" in text, text
        assert "5.1 c_dialog_choice_screen (0x7) dialog 0xaf" in text, text
        assert data["settings"]["game start"] == {"executable": bool(os.environ.get("HALO2_PORT_XBE"))}, \
            data["settings"]
        # the table says the mark was not made (the stand-in has no runtime to make it)
        assert "steps in the game: on the runtime's own level mark, which was not made (2 steps after it" in text, text
        assert "level starts read" not in text, text
        # the readings of teams: the built-in variants, the lobby's variant before and after the countdown, the game
        # options' rows, the handicap and the finish countdown. A variant reads [engine, team flags], and a built-in one
        # has its file's type in front.
        assert data["builtins"] and data["builtins"][-1][1] == [[7, 1, 0x41], [1, 2, 0x40]], data["builtins"]
        assert ("2 built-in variants; engine 1: 1 (teams 1; no-team entry none; team changes 1); engine 2: 1 "
                "(teams none; no-team entry none; team changes 1)") in text, text
        variants = [f["variant"] for _, f in data["facts"] if f["variant"]]
        assert variants[0] == [2, 0] and variants[-1] == [1, 0x41], data["facts"]
        assert any(f["options"] == ["3.4", 0x16, [0x2, 0x16]] for _, f in data["facts"]), data["facts"]
        handicaps = [f["players"][0][1] for _, f in data["facts"] if f["players"] and f["players"][0]]
        assert handicaps[0] == 0 and handicaps[-1] == 2, data["facts"]
        assert "game options in window 3.4, category 0x16, rows' settings 0x2 0x16" in text, text
        assert re.search(r"finish countdown: on at [0-9.]+ s \(tick \d+, \d+ ticks left\), ran out at [0-9.]+ s",
                         text), text
        assert data["settings"]["preferences"] == FORGOTTEN, data["settings"]
        # the table again with the executable setting the other way: what only the run knew stays the run's, and the
        # readings are the same
        again_env = dict(env)
        if again_env.pop("HALO2_PORT_XBE", None) is None:
            again_env["HALO2_PORT_XBE"] = "/nonexistent/stand-in"
        p = run_on_watch_clock(script, "--table-only", "--play", fake, "--out", out, "--menus-out", mout, "--port-out",
                               os.path.join(d, "port"), env=again_env)
        assert p.returncode == 1, p.stdout + p.stderr
        again = read_table(mout, "start")
        assert again["settings"]["game start"] == data["settings"]["game start"], again["settings"]
        assert again["settings"]["preferences"] == FORGOTTEN, again["settings"]
        assert again["settings"]["level mark"] == "runtime", again["settings"]
        for key in ("facts", "builtins", "presses"):
            assert again[key] == data[key], (key, again[key], data[key])


@check
def a_dpad_press_that_moves_again_is_called_wrong():
    """A d-pad press that the game reads down more than twice moves the focus again at each slow frame
    (controller_button_pressed_or_held): the table counts the moves the game made of it, and the path is called wrong.
    The save folders that came and went over the run are counted as they came."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image, result = build_game(d, HELD_GAME_C, ("menus",)), os.path.join(d, "counted.txt")
        fake = written(os.path.join(d, "guard_play.py"), GUARD_PLAY)
        script, mout = written(os.path.join(d, "path.txt"), HELD_SCRIPT), os.path.join(d, "menus")
        p = run_on_watch_clock(script, "--play", fake, "--out", os.path.join(d, "play"), "--menus-out", mout,
                               "--port-out", os.path.join(d, "port"),
                               env={"MENUS_TEST_GAME": image, "MENUS_TEST_HOLD": "3", "MENUS_TEST_OUT": result,
                                    "MENUS_TEST_SAVES": "1"})
        assert p.returncode == 1, p.stdout + p.stderr
        most, moves = [int(x) for x in read_file(result).split()]
        # (held for 3 s and read every 0.3 s: 10 reads; a move at the first and at each from the third on: 9 moves)
        assert (most, moves) == (10, 9), "the stand-in counted %d frames and moved %d times" % (most, moves)
        data = read_table(mout, "path")
        read, = [r for r in data["reads"] if r["button"] == "dpad-up"]
        assert read["most"] == most and read["gamepad"] == 0 and read["second"] == 1.2 and read["top"] == 6, read
        press = data["presses"][-1]
        assert (press["read"]["moves"] == moves
                and any("1 d-pad press moved more than once" in w for w in data["wrong"])), (press, data["wrong"])
        assert "MOVED %d TIMES" % moves in read_file(os.path.join(mout, "path.txt"))
        # the save folders the stand-in made and deleted: counted as they came
        counts = [n for _, n in data["saves"]]
        assert counts == [0, 1, 0], data["saves"]
        assert press["saves after"] == 0, (data["saves"], press)
        assert ("save folders over the run: " + " > ".join(str(n) for n in counts) in
                read_file(os.path.join(mout, "summary.txt")))


@check
def a_path_is_good_only_when_all_of_it_went_as_written():
    """The runner ends with status 0, and its summary calls a path good, only when every press came, was read by the
    game on the screen its comment names, the run lasted to its time limit and it ended on the main menu (the last
    press's own result). A press that never came, a last press the game did not read, a run that ended by a fault, one
    that ended on another screen, one that drew nothing after a press, one that left nothing and one that had the right
    screen with the focus on another row or with a row missing are each called wrong. The table of the path that left
    nothing takes the place of an older good one. A report the runner cannot read is that path's failure alone: the
    good path comes after it in the same thread. Half a table and an older runner's summary in the folder stop
    nothing."""
    modes = {
        "good": None, "missed": "1 press never came, the first line 6",
        "unread": "1 press not read, or read on another screen, the first line 6",
        "fault": "the run did not last to its time limit: signal 11",
        "ends": "the run ended on another screen than 0x6: ", "black": "1 press left a black picture, the first line 6",
        "silent": "the run left no report",
        "row": "1 press on another row, or in a list of another length, the first line 6 (main menu [0x6 1/5]: the "
               "menu still answers): the script names row 1 of 5, the game had row 2 of 5",
        "rows": "1 press on another row, or in a list of another length, the first line 6 (main menu [0x6 1/5]: the "
                "menu still answers): the script names row 1 of 5, the game had row 1 of 4"}
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tags = ["menus-" + m for m in sorted(modes)]
        first = INPUT_STATES
        build_game(d, WHOLE_GAME_C, tags, [(name, first + READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))])
        fake, mout = os.path.join(d, "whole_play.py"), os.path.join(d, "menus")
        written(fake, WHOLE_PLAY)
        paths = []
        # (sorted, so 'broken' plays before 'good' on its tag)
        for mode, tag in sorted(list(zip(sorted(modes), tags)) + [("broken", "menus-good")]):
            paths.append(os.path.join(d, mode + ".txt"))
            written(paths[-1], WHOLE_SCRIPT % tag)
        os.makedirs(mout)
        old = {"name": "silent", "settings": {}, "presses": [], "screens": [], "stop": STILL_GOING}
        for name, text in (("silent.json", json.dumps(old)), ("half.json", json.dumps(old)[:40]),
                           ("summary.json", json.dumps([old])[:50])):
            written(os.path.join(mout, name), text)

        def run(which, *extra):
            return run_on_watch_clock(*which, "--play", fake, "--out", os.path.join(d, "play"), "--menus-out", mout,
                                      "--port-out", os.path.join(d, "port"), *list(extra),
                                      env={"MENUS_TEST_PORT": os.path.join(d, "port")})
        p = run(paths, "--parallel")
        assert p.returncode == 1, "a pass with wrong paths ended with status %d: %s" % (
            p.returncode, p.stdout[-3000:] + p.stderr)
        assert "this time 1 of 10 paths went as their scripts are written" in p.stdout, p.stdout[-3000:]
        assert "broken.txt: the runner failed" in p.stdout, p.stdout[-3000:]
        for mode, words in modes.items():
            data = read_table(mout, mode)
            if words is None:
                assert data["wrong"] == [], (mode, data["wrong"], data["reads"])
            else:
                assert len(data["wrong"]) == 1 or mode == "silent", (mode, data["wrong"])
                assert any(w.startswith(words) for w in data["wrong"]), (mode, data["wrong"])
        summary = read_file(os.path.join(mout, "summary.txt"))
        assert "good: 4 of 4 presses" in summary and "missed: 3 of 4 presses" in summary, summary
        assert "1 of 9 paths went as their scripts are written" in summary, summary
        assert "rows: 4 of 4 presses on the screen named, 2 of 3 on the row named;" in summary, summary
        assert not [n for n in os.listdir(mout) if ".part-" in n], os.listdir(mout)
        p = run([os.path.join(d, "good.txt")])
        assert p.returncode == 0, "a good path ended with status %d: %s" % (p.returncode, p.stdout + p.stderr)


@check
def ready_plays_a_path_on_a_game_that_stands_still():
    """A stand-in game that stands still for seconds after every press: its script's presses come too early and the path
    is called wrong; with --ready the same script goes as written, the run ends by itself a while after the last step,
    long before its time limit, and the table says what waited. With --pictures one picture of each press's screen is
    kept, and nothing of the run's own frames. --ready on two copies of one game without --parallel, and a wait out of
    its range, are refused."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        first = INPUT_STATES
        build_game(d, READY_GAME_C, ("menus",), [(name, first + READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))])
        fake, path, timed, seen, mout, kept = (os.path.join(d, n) for n in (
            "ready_play.py", "still.txt", "timed.txt", "seen.txt", "menus", "kept"))
        for name, text in ((fake, READY_PLAY), (path, READY_SCRIPT), (timed, READY_SCRIPT), (seen, READY_SCRIPT)):
            written(name, text)
        # (a port folder of its own for the run with pictures: its game alone draws there)
        drawing = shutil.copytree(os.path.join(d, "port"), os.path.join(d, "port-drawing"))
        frame = os.path.join(drawing, "menus", "run", "frame.bmp")
        os.makedirs(os.path.dirname(frame), exist_ok=True)

        def run(port, *extra):
            env = {"MENUS_TEST_PORT": port}
            if port == drawing:
                env["MENUS_TEST_PICTURES"] = frame
            return run_on_watch_clock(*list(extra), "--play", fake, "--out", os.path.join(d, "play"), "--menus-out", mout,
                                      "--port-out", port, env=env)

        # (side by side: most of each run is waiting)
        plain = os.path.join(d, "port")
        with multiprocessing.pool.ThreadPool(5) as pool:
            late, p, pictured, short, long, pair = pool.starmap(run, [
                (plain, timed), (plain, path, "--ready", "15"), (drawing, seen, "--ready", "15", "--pictures", kept),
                (plain, path, "--ready", "2"), (plain, path, "--ready", "900"),
                (plain, "game-link-host", "game-link-guest", "--ready", "30")])
        assert late.returncode == 1 and "not read" in late.stdout, late.stdout[-3000:] + late.stderr
        assert p.returncode == 0, p.stdout[-4000:] + p.stderr
        assert pictured.returncode == 0 and "5 pictures kept" in pictured.stdout, pictured.stdout[-3000:]
        assert sorted(os.listdir(kept)) == ["seen-003-0x9.bmp", "seen-004-0x6.bmp", "seen-005-0x6.bmp",
                                            "seen-006-0x13.bmp", "seen-007-0x6.bmp"], os.listdir(kept)
        for name in os.listdir(kept):
            with open(os.path.join(kept, name), "rb") as f:
                assert frame_counts(f.read()) is not None, "%s is no whole picture" % name
        assert not os.path.exists(os.path.join(d, "play", "menus-seen", "frames")), "the frames were kept"
        for refused in (short, long):
            assert refused.returncode == 1 and "--ready takes" in refused.stdout, refused.stdout
        assert pair.returncode == 1 and "with --parallel" in pair.stdout, pair.stdout
        data = read_table(mout, "still")
        assert data["wrong"] == [] and data["ended"]["whole"] and len(data["presses"]) == 5, data["wrong"]
        assert [r["line"] for r in data["presses"]] == [3, 4, 5, 6, 7], data["presses"]
        assert data["stop"].startswith(STILL_ENDED) and "after the last step" in data["stop"], data["stop"]
        assert [r["row"] for r in data["presses"]] == [[1, 1], [1, 5], [5, 5], [1, 3], [5, 5]], data["presses"]
        table = read_file(os.path.join(mout, "still.txt"))
        assert "steps made by the runner, each once its screen and row were up (--ready): 5, of which " in table, table
        # the table written again from the kept run says the same after its first three lines, the path and the settings
        p = run(plain, path, "--table-only")
        assert read_file(os.path.join(mout, "still.txt")).split("\n", 3)[3] == table.split("\n",
                3)[3], "--table-only wrote another table"


@check
def a_path_plays_on_the_windows_program():
    """run.py --windows on port/winplay's own harness, with stand-ins for Wine and for the program: the game is found in
    the run by its image, its screens and reads are read at the map's addresses, the steps are made as on Linux, the
    program is asked to end by an interrupt it handles, and the table says the path went as written; a program that dies
    half way is called wrong with its end in words. --windows without --ready, and the options that are port/play's, are
    refused."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d, tempfile.TemporaryDirectory() as outside:
        first = INPUT_STATES
        defines = [(name, first + READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))]
        game = build_game(d, WINDOWS_GAME_C, ("menus",), defines + [("WHERE", WINDOWS_GAME_AT)])
        image, map_file, note = winplay_image.image_files(os.path.join(d, "port"), WINDOWS_TAG, WINDOWS_LIBRARY)
        os.makedirs(os.path.dirname(image))
        # Write what port/winplay looks at in a linked program: an image header by which it finds the game's process,
        # a map with the addresses of two globals, and the note of the build's settings.
        head = bytearray(4096)
        head[:2], head[0x3c:0x40], head[0x80:0x84] = b"MZ", (0x80).to_bytes(4, "little"), b"PE\0\0"
        head[0x84:0xbc] = bytes(range(1, 57))
        with open(image, "wb") as f:
            f.write(head)
        with open(map_file, "w") as f:
            for name in (MANAGER, INPUT):
                at = symbol_address(game, name) - WINDOWS_GAME_AT + winplay_image.IMAGE_BASE
                f.write(" 0003:00000000       ?%s@@3PADA  %08x     x.obj\n" % (name, at))
        args = argparse.Namespace(port_opt=winplay_image.DEFAULT_PORT_OPT, define=[], link_arg=list(PLAYERS_GAME))
        with open(note, "w") as f:
            json.dump(winplay_image.build_settings(args), f)
        path, mout, tools = os.path.join(d, "still.txt"), os.path.join(d, "menus"), os.path.join(d, "bin")
        written(path, READY_SCRIPT)
        os.makedirs(tools)
        for name, text in (("wine", WINE_SH),
                           ("dies", "#!/bin/sh\nMENUS_TEST_DIES=4 exec '%s' \"$1\"\n" % game)):
            written(os.path.join(tools, name), text)
            os.chmod(os.path.join(tools, name), 0o755)

        def run(name, which, *extra):
            # (port/winplay has to take DISPLAY away: the stand-in game ends with status 9 where it finds one)
            env = dict(os.environ, MENUS_TEST_GAME=which, HALO2_PORT_WINPLAY_PREFIX=os.path.join(outside, name),
                       PATH=tools + os.pathsep + os.environ["PATH"], DISPLAY=":77")
            return run_on_watch_clock(path, "--windows", *list(extra), "--menus-out", os.path.join(mout, name),
                                      "--port-out", os.path.join(d, "port"), "--winplay-out",
                                      os.path.join(d, "winplay-" + name), env=env)
        with multiprocessing.pool.ThreadPool(4) as pool:
            good, dead, early, handed = pool.starmap(run, [
                ("good", game, "--ready", "15"), ("dead", os.path.join(tools, "dies"), "--ready", "15"),
                ("early", game), ("handed", game, "--ready", "15", "--play-arg=--png")])
        assert good.returncode == 0, good.stdout[-4000:] + good.stderr[-3000:]
        data = read_json(os.path.join(mout, "good", "still.json"))
        assert data["wrong"] == [] and data["settings"]["windows"] and data["ended"]["whole"], data["wrong"]
        assert data["stop"].startswith(STILL_ENDED), data["stop"]
        assert [r["line"] for r in data["presses"]] == [3, 4, 5, 6, 7], data["presses"]
        assert [r["row"] for r in data["presses"]] == [[1, 1], [1, 5], [5, 5], [1, 3], [5, 5]], data["presses"]
        assert dead.returncode == 1 and "the program ended by itself with status -9 (signal 9)" in dead.stdout, \
            dead.stdout[-3000:] + dead.stderr[-2000:]
        assert early.returncode == 1 and "--windows needs --ready" in early.stdout, early.stdout
        assert handed.returncode == 1 and "takes no --play-arg" in handed.stdout, handed.stdout


def watch_in_process(d, image, **stand_ins):
    """Run the watch in this process over the guard check's stand-in harness, on its game's clock.
    D is the folder for the run's files and IMAGE the stand-in game. STAND_INS take the place of names of the runner's.
    Return a pair: what the watch read, or the RuntimeError it raised, and the path of the harness."""
    fake = written(os.path.join(d, "guard_play.py"), GUARD_PLAY)
    os.environ["MENUS_TEST_GAME"] = image
    try:
        with replaced(**replacements(WatchTime()), **stand_ins):
            return Watch(LinuxProgram(image)).run([sys.executable, fake, "--name", "x", "--out", d]), fake
    except RuntimeError as e:
        return e, fake
    finally:
        del os.environ["MENUS_TEST_GAME"]


@check
def no_game_is_left_when_the_runner_fails():
    """An error of the runner's own while it watches a run ends the run first (the game would go on with nothing
    guarding it)."""
    def broken(mem, addrs):
        raise RuntimeError("a reading that fails")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C)
        got, fake = watch_in_process(d, image, read_facts=broken)
        left = processes_running(image, fake)
        for pid, _, _ in left:
            os.kill(pid, signal.SIGKILL)
        assert isinstance(got, RuntimeError), got
        assert not left, "left running after the runner's error: %s" % left


@check
def a_press_right_after_a_move_is_held_to_the_moved_row():
    """A press the game reads 40 ms after a d-pad move is held to the row the move went to: the row is read closely for
    a second after a d-pad press. With the row read every tenth of a second only, most of twelve such presses here have
    the row from before the move."""
    text = WHOLE_GAME_C.split("int main(void)")[0] + textwrap.dedent("""\
        int main(void)
        {
            int i;
            menu(6, 5, 1);
            pass(500);
            for (i = 0; i < 12; i++) {
                pass(237);
                g_input_globals[UP] = 1;
                pass(15);
                menu(6, 5, 1 + (i + 1) % 2 * 4);
                pass(15);
                g_input_globals[UP] = 0;
                pass(25);
                g_input_globals[A] = i + 1; /* (says which press it is) */
                pass(60);
                g_input_globals[A] = 0;
            }
            pass(300);
            return 0;
        }
    """)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        first = INPUT_STATES
        image = build_game(d, text, ("menus",), [(name, first + READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))])
        got, _ = watch_in_process(d, image)
        reads = [r for r in got["reads"] if r["button"] == "a-button"]
        # The count of A is the press's number N, and the move before press N goes to row 1 + N % 2 * 4.
        # A reading of the focus is [second, window, screen, row, rows], so [3] is the row.
        late = [r["most"] for r in reads if state_at(got["focus"], r["before"])[3] != 1 + r["most"] % 2 * 4]
        assert len(reads) == 12 and not late, "%d reads, the row from before the move at %s" % (len(reads), late)


@check
def a_row_that_stays_unreadable_is_no_row():
    """One reading of the row that fails leaves the last one standing (a list being built again); when they go on
    failing, a mark takes its place, so a press after it is not held to a row the game no longer shows."""
    calls = []

    def fading(mem, base):
        calls.append(None)
        return ["5.4", 6, 1 + (len(calls) > 3), 5] if len(calls) < 6 and len(calls) != 3 else None
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C)
        got, _ = watch_in_process(d, image, read_focus=fading)
        rows = [row[1:] for row in got["focus"]]
        assert rows == [["5.4", 6, 1, 5], ["5.4", 6, 2, 5], [None] * 4], (rows, len(calls))
        assert got["focus"][2][0] - got["focus"][1][0] > ROW_LOST_AFTER, got["focus"]
    report = {"summary": {"reached": {"seconds": 30.0}, "gamepad": [
        {"line": 1, "run second": 10.0, "what": "a-button down", "note": ""}]}}
    row = press_rows(report, [(0.0, {"5.4": 6}, {})], {}, [{"line": 1, "note": "main menu [0x6 2/5]: A"}],
                     [{"button": "a-button", "gamepad": 0, "second": 10.1, "most": 1, "top": 6, "before": 10.08}],
                     known=True, focus=[[1.0, "5.4", 6, 2, 5], [5.0] + [None] * 4])[0]
    assert row["row as expected"] == "no row read", row


@check
def guard_stops_a_run_it_cannot_see():
    """A run whose screens cannot be read (an image without the window manager) is stopped: the guard would let the
    campaign open."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C.replace("g_window_manager", "g_000000"))
        got, _ = watch_in_process(d, image, BLIND_AFTER=1.0)
        assert got["guard"] and "could not read the game's screens" in got["guard"]["text"], got["guard"]
        assert os.path.exists(image + ".stopped"), "the run was not stopped"
        assert not got["reads known"] and not got["seen"], got


@check
def a_run_that_will_not_stop_is_ended_whole():
    """A harness that does not end on SIGTERM is killed with everything it started, the game in a process group of its
    own among it."""
    text = ("import signal, subprocess, sys, time\n"
            "signal.signal(signal.SIGTERM, signal.SIG_IGN)\n"
            "p = subprocess.Popen(['sleep', '61.5'], start_new_session=True)\n"
            "print(p.pid, flush=True)\ntime.sleep(60)\n")
    proc = subprocess.Popen([sys.executable, "-c", text], stdout=subprocess.PIPE, text=True)
    child = int(proc.stdout.readline())
    end_run(proc, 0.5)
    proc.stdout.close()
    left = not wait_for(lambda: not alive(child), 60)
    if left:
        os.kill(child, signal.SIGKILL)
    assert not left, "the game was left running"
