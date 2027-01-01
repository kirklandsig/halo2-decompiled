"""Test --pad follow while the harness adds lines to the running game's script.
Start with followed_pieces for the reader and follow_run for a whole run."""

import json
import os

from winplay import follow_pad, pad_scripts, report, watched
from winplay.player.view import ANSWER_LINE
from winplay.tests.support import capture, check, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.test_pad_scripts import script_copy_path, write_follow_source, written


@check
def followed_pieces():
    """Checks how --pad follow detects runtime support, prepares script rounds and adds view answers to the run's copy.
    Each round keeps relative times and only the first keeps comment lines. The pad returns the line numbers of
    the steps it adds and reports when the runtime reads the copy without saying it follows it."""
    with scratch_folder() as d:
        source = written(d, "gamepad_script.c", "/* reads HALO2_PORT_GAMEPAD_SCRIPT */\n")
        assert not follow_pad.follow_known(source) and not follow_pad.follow_known(os.path.join(d, "none.c"))
        with open(source, "a") as f:
            f.write('/* getenv("%s") */\n' % follow_pad.FOLLOW_SETTING)
        assert follow_pad.follow_known(source)
        raws = ["# a walk", "0 stick left 0 1 # forward", "+2 stick left 0 0", "3.5 press a-button 0.5", ""]
        one = pad_scripts.round_lines(raws, 42.0, 1, 3)
        assert one == ["# the second script, round 1, from script second 42", "# a walk",
                       "42 stick left 0 1 # forward", "+2 stick left 0 0", "45.5 press a-button 0.5", ""], one
        two = pad_scripts.round_lines(raws, 46.0, 2, 3)
        assert two == ["# the second script, round 2, from script second 46", "46 stick left 0 1 # forward",
                       "+2 stick left 0 0", "49.5 press a-button 0.5"], two
        assert watched.THEN_HEAD_RE.match(one[0]) and watched.THEN_HEAD_RE.match(two[0]).group(1) == "2"
        copy = written(d, "copy.txt", "0.5 press start-button 8\n")
        lines = []
        pad = follow_pad.FollowPad(copy, lines, pad_scripts.pad_events([{"time": 0.5, "line": 1, "action": "press",
                                                          "words": ["start-button", "8"]}]))
        assert not pad.ready and not pad.read_script_header(10.0, 1.0)
        lines.append((10.0, "port runtime: gamepad script: Z:%s: 1 lines, 1 steps; a gamepad in the first port; "
                            "the file is followed" % copy))
        assert pad.read_script_header(10.5, 1.5) and pad.ready and pad.followed and pad.found_at == 1.0
        got = pad.play(11.0, [(ANSWER_LINE + 1, "stick", ["right", "0", "-1"], "look test 1: the view down"),
                              (ANSWER_LINE + 2, "stick", ["left", "0", "0"], "look test 1: the view down")])
        assert got == [2, 3] and pad.where()["lines added"] == 2, (got, pad.where())
        with open(copy) as f:
            text = f.read().splitlines()
        assert text[1:] == ["+0 stick right 0 -1  # look test 1: the view down",
                            "+0 stick left 0 0  # look test 1: the view down"], text
        # lines that somebody else adds (a push made by hand) are counted, one with no end of line too
        for by_hand, first, others in (("+0 stick left 0 1  # by hand\n+9 stick left 0 0  # by hand\n", 6, 2), ("+0 tap a-button", 8, 3)):
            with open(copy, "a") as f:
                f.write(by_hand)
            got = pad.play(12.0, [(ANSWER_LINE + 3, "tap", ["b-button"], "after it")])
            assert got == [first] and pad.count == 1 + pad.added + others, pad.count
        with open(copy) as f:
            text = f.read().splitlines()
        assert len(text) == 8 and text[5] == text[7] == "+0 tap b-button  # after it" and text[6] == "+0 tap a-button", text
        assert pad.play(13.0, []) == []
        steps = [(1, "tap", ["b-button"], "", when) for when in (None, "", "0", "+2r")]
        assert pad.play(13.0, steps) == [9, 10, 11, 12]
        with open(copy) as f:
            assert f.read().splitlines()[8:] == ["+0 tap b-button", "+0 tap b-button", "0 tap b-button", "+2r tap b-button"]
        other = follow_pad.FollowPad(copy, [(1.0, "port runtime: gamepad script: Z:x: 1 lines, 1 steps; a gamepad in "
                                           "the first port")], [])
        assert other.read_script_header(2.0, 1.0) and other.followed is False and "does not say it follows" in \
            other.problem, other.where()
    return "2 rounds on the script's clock, 2 answer lines added, a reader that does not follow it named"


@check
def followed_actions():
    """Check that the report counts an added press as one action, though the game writes two notes of it.
    The number of notes is made up here. The count is also read from its old key, "steps added"."""
    with scratch_folder() as folder:
        pad = follow_pad.FollowPad(written(folder, "pad.txt", ""), [], [])
        pad.found_at, pad.followed = 0, True
        pad.play(0, [(1, "press", ["a-button"], "")])
        pad.notes_seen = 2
        counts = pad.where()
    assert counts["actions added"] == 1 and "steps added" not in counts
    for key in ("actions added", "steps added"):
        saved = counts.copy()
        saved[key] = saved.pop("actions added")
        line, = report.pad_text({"pad": "follow"}, {"followed script": saved})
        assert "1 line (1 action)" in line and "2 notes of steps" in line


def follow_stage(stage):
    """For a run with --pad follow in STAGE: (a script source naming the follow setting, a first script of one press)."""
    source = write_follow_source(stage.dir)
    script = written(stage.dir, "first.txt", "0.5 press start-button 0.5 # title screen: start\n")
    return source, script


def followed_run(stage, name, level_at, *arguments):
    """A run NAME of the stand-in game that follows the copy, its level from LEVEL_AT seconds on: (its report, its text, the
    copy's text, what the game saw)."""
    source, script = follow_stage(stage)
    seen = os.path.join(stage.dir, name + "-seen.json")
    status, o, err = capture(stage.argv("--no-data", "--pad", "follow", "--script-source", source, "--script", script,
                                        "--script-delay", "0", "--name", name, *arguments),
                             dict(stage.env("follow"), FAKE_PAD_SEEN=seen, FAKE_LEVEL_AT=level_at))
    assert status == 0, err + o
    with open(seen) as f, open(script_copy_path(stage, name)) as g:
        return stage.report(name), stage.text(name), g.read(), json.load(f)


@check
def follow_run():
    """A whole run with --pad follow against a stand-in Wine whose script reader follows the run's copy: the first script's
    press read from the copy, then the four look tests answered by lines added to it, and the walk."""
    with Stage() as stage:
        report, text, copy, game = followed_run(stage, "follow", "3", "--answer-view", "--answer-pace", "0.3",
                                                "--watch-every", "0.1", "--seconds", "20")
        env = stage.seen_runs()[-1]["env"]
        path = script_copy_path(stage, "follow")
    assert env["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + path and env[follow_pad.FOLLOW_SETTING] == "1" and \
        "HALO2_PORT_GAMEPAD_LIBRARY" not in env, env
    fp, a, settings = report["summary"]["followed script"], report["summary"]["answer"], report["settings"]
    assert fp["followed"] and fp["lines added"] >= 6 and fp["step notes"] >= 8, fp
    assert game["tests"] == 4 and a["look answers"] == 4 and a["walks from run second"] is not None, (game, a)
    assert [p["asked"] for p in a["passes"]] == ["up", "down", "up", "down"] and a["branch"] == "normal", a["passes"]
    assert game["x"] > 5.5 and a["spiral walks"] >= 1, (game["x"], a)
    pad = [(g["what"], g.get("note")) for g in report["summary"]["gamepad"] if "line" in g]
    assert pad[:2] == [("start-button down", "title screen: start"), ("start-button up", "title screen: start")], pad[:3]
    assert any(note.startswith("look test 1: the view up") for _, note in pad), pad
    added = copy.splitlines()[1:]
    assert added[0].startswith("+0 stick right 0 0.75") and "# look test 1: the view up" in added[0], added[:2]
    assert "which it follows" in text and "and said it follows it" in text and "The view answer" in text, text
    # (the menus' presses are the first script's one line: those that the answer adds are not counted there)
    assert settings["script_lines"] == 1, settings.get("script_lines")
    return "the answer by %d lines added (%d look pushes, walking from %.1f s)" % (
        len(added), a["look pushes"], a["walks from run second"])


@check
def follow_pad_release():
    """A round ending with a press on pad 2 must wait for the up note on that line."""
    with scratch_folder() as folder:
        lines = []
        then = {"at": 0, "length": 2, "rounds": 2}
        pad = follow_pad.FollowPad(written(folder, "pad.txt", ""), lines, [], then, ["1 pad 2 press a-button 1"])
        pad.began = 0
        pad.poll(0)
        assert pad.rounds == 1
        lines.append((1, "port runtime: gamepad script: 1.00 s (line 2): pad 2: a-button down"))
        pad.poll(1)
        assert pad.rounds == 1, pad.where()
        lines.append((2, "port runtime: gamepad script: 2.00 s (line 2): pad 2: a-button up"))
        pad.poll(2)
        assert pad.rounds == 2, pad.where()


@check
def follow_rounds():
    """Each new round of the second script waits for the note on the previous round's last action line.
    Scheduled start times stay evenly spaced on the runtime's clock. A late addition can delay execution."""
    with Stage() as stage:
        second = written(stage.dir, "second.txt", "# a step forward\n0 stick left 0 1 # forward\n1 stick left 0 0 # stop\n")
        report, text, copy, game = followed_run(stage, "rounds", "100", "--then", second, "--then-at", "2", "--then-repeat",
                                                "--seconds", "9")
    rounds, then = report["summary"]["followed script"]["rounds added"], report["settings"]["then"]
    firsts = [m[0] for m in game["made"] if m[2] == "left stick 0.00 1.00"]
    assert rounds >= 3 and then["rounds added"] == rounds and then["later_line"], (rounds, then)
    assert len(firsts) >= 3 and all(0.8 <= b - a <= 1.6 for a, b in zip(firsts, firsts[1:])), firsts
    assert all(abs(f - firsts[0] - k) <= 0.6 for k, f in enumerate(firsts)), firsts
    assert 1.8 <= firsts[0] <= 2.8, firsts          # (--then-at: 1 s after the first script's press came up)
    assert copy.count("# the second script, round ") == rounds and copy.count("# a step forward") == 1, copy
    assert not report["summary"].get("watch") and "a round at a time" in text, text
    return "%d rounds a round at a time" % rounds


@check
def follow_source():
    """--pad follow is refused when the reader's source lacks the follow setting's name."""
    with Stage() as stage:
        source, _ = follow_stage(stage)
        plain = written(stage.dir, "plain.c", "/* no following */\n")
        dry = ("--dry-run", "--no-data", "--pad", "follow", "--script-source")
        status, _, err = capture(stage.argv(*dry, plain), stage.env())
        assert status != 0 and "does not follow its file" in err, err
        status, o, err = capture(stage.argv(*dry, source), stage.env())
        assert status == 0 and "follows the run's copy" in o, o + err
