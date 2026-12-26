"""port/winplay/tests/test_pads.py: the two other ways of playing the pad: a gamepad library driven from here, and a script
the program goes on reading."""

import json
import os
import struct

from winplay import follow_pad, live_pad, pad_library, pad_scripts, paths, watched
from winplay.tests.support import Skip, capture, check, scratch_folder
from winplay.tests.stage import Stage


def fake_pad_library(path):
    """A file laid out as the stand-in gamepad library is in memory (each place in the file at its address from the start): a
    PE header whose export table names the four gamepad records at 0x400."""
    b = bytearray(0x1000)
    b[0:2] = b"MZ"
    struct.pack_into("<I", b, 0x3c, 0x80)
    b[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", b, 0x84, 0x14c, 0)
    struct.pack_into("<H", b, 0x98, 0x10b)                  # the optional header's kind: 32-bit
    struct.pack_into("<II", b, 0x98 + 0x60, 0x200, 0x100)    # the export table's place and size
    struct.pack_into("<IIIIIII", b, 0x200 + 12, 0x300, 1, 2, 2, 0x240, 0x250, 0x260)   # the export directory
    struct.pack_into("<II", b, 0x240, 0x400, 0x500)          # the records, the hook
    struct.pack_into("<II", b, 0x250, 0x320, 0x340)
    struct.pack_into("<HH", b, 0x260, 0, 1)
    b[0x300:0x316] = b"port_fake_gamepads.dll"
    b[0x320:0x332] = b"port_fake_gamepads"
    b[0x340:0x354] = b"port_fake_motor_hook"
    with open(path, "wb") as f:
        f.write(bytes(b))
    return path


def stand_in_layout():
    """The gamepad record of port/runtime's stand-in library, by its source."""
    if not os.path.isfile(pad_library.PAD_SOURCE) or not os.path.isfile(pad_library.RUNTIME_TEST):
        raise Skip("port/runtime's stand-in gamepad library or its test is not here")
    with open(pad_library.PAD_SOURCE) as f:
        return pad_library.pad_layout(f.read())


@check
def live_pad_library():
    """The stand-in gamepad library of --pad live: port/runtime/test.py's table entry for it (read, not run), and the gamepad
    record's layout and the button bits from its source; a source without a field is refused."""
    layout = stand_in_layout()
    entry = pad_library.pad_library_table()
    assert entry and entry[0].endswith(".dll") and pad_library.PAD_RECORDS in entry[2], entry
    fields = layout["fields"]
    assert fields["plugged_in"][0] == 0 and fields["buttons"] == (4, "<H") and fields["right_y"] == (14, "<h"), fields
    assert layout["size"] == 28 and layout["bits"]["START"] == 0x10 and layout["bits"]["A"] == 0x1000, layout
    try:
        pad_library.pad_layout("struct fake_gamepad\n{\n\tvolatile long plugged_in;\n};\n")
        raise AssertionError("a record with no buttons was taken")
    except ValueError as e:
        assert "buttons" in str(e), e
    with scratch_folder() as d:
        table = os.path.join(d, "table.py")
        for text, want in (
                ("X = 1\nWINDOWS_TEST_LIBRARIES = {\"other_test.cpp\": (\"o.dll\", \"-DO\", {})}\n", None),
                ("import os\nWINDOWS_TEST_LIBRARIES = {\"gamepad_windows_test.cpp\": (\"p.dll\", \"-DP\", "
                 "{\"port_fake_gamepads\": \"port_fake_gamepads,DATA\"})}\nos.exit(1)\n",
                 ("p.dll", "-DP", {"port_fake_gamepads": "port_fake_gamepads,DATA"}))):
            with open(table, "w") as f:
                f.write(text)
            assert pad_library.pad_library_table(table) == want, text
    return "the record of %d bytes" % layout["size"]


@check
def live_pad_steps():
    """--pad live: a script's steps in the runtime's order (a press as a down and an up), and each step on the record as
    gamepad_script.c makes it, with the runtime's own note."""
    layout = stand_in_layout()
    with scratch_folder() as d:
        script = os.path.join(d, "s.txt")
        with open(script, "w") as f:
            f.write("1 press start-button\n1 stick right 0 1\n2 press a-button 3\n2 down left-trigger 0.5\n3 release\n")
        events = live_pad.pad_events(paths.load_play().read_script(script)[0])
    assert [(e[0], e[3], e[4][:1]) for e in events] == [
        (1.0, "down", ["start-button"]), (1.0, "stick", ["right"]), (1.5, "up", ["start-button"]),
        (2.0, "down", ["a-button"]), (2.0, "down", ["left-trigger"]), (3.0, "release", []), (5.0, "up", ["a-button"])], events
    pad = live_pad.LivePad(layout, events, [])
    notes = [pad.apply(e[3], e[4]) for e in events[:5]]
    assert notes == ["start-button down", "right stick 0.00 1.00", "start-button up", "a-button down",
                     "left-trigger down 0.50"], notes
    assert pad.buttons == 0x1000 and pad.triggers == [128, 0] and pad.sticks == [0, 0, 0, 32767], (
        pad.buttons, pad.triggers, pad.sticks)
    assert pad.apply("down", ["white-button"]) == "white-button down" and pad.buttons == 0x1100
    assert pad.apply("stick", ["left", "-1", "0.5"]) == "left stick -1.00 0.50" and pad.sticks[:2] == [-32767, 16384], pad.sticks
    assert pad.apply("release", []) == "release" and pad.buttons == 0 and pad.sticks == [0, 0, 0, 0]
    return "%d steps in the runtime's order" % len(events)


@check
def live_pad_exports():
    """The address of the stand-in library's records, from a PE export table in memory."""
    with scratch_folder() as d:
        with open(fake_pad_library(os.path.join(d, "pad.dll")), "rb") as f:
            memory = b"\0" * 0x10000 + f.read()

    def read(address, size):
        return memory[address:address + size] if 0 <= address and address + size <= len(memory) else None
    got = live_pad.pe_exports(read, 0x10000)
    assert got == {"port_fake_gamepads": 0x10400, "port_fake_motor_hook": 0x10500}, got
    assert live_pad.pe_exports(read, 0) == {} and live_pad.pe_exports(read, 0x10400) == {}
    return "the records at 0x10400"


@check
def live_run():
    """A whole run with --pad live --answer-view against a stand-in Wine that maps the image's file and the stand-in
    library's file and plays a level whose three look tests want the view down, up and down: the run gets the library and no
    script, the harness finds the library in the process and plays the first script's press on its record, then answers the
    three tests from the camera (a test inverted the other way round too, with another value watched before the camera) and
    walks; the report has the steps, the answer's rows and the walk; --answer-view without --pad live or --pad follow,
    or with --then, is refused."""
    with Stage() as stage:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--answer-view"), stage.env())
        assert status != 0 and "--answer-view needs --pad follow or --pad live" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "live", "--answer-view", "--then",
                                            "walk"), stage.env())
        assert status != 0 and "no --then" in err, err
        library = fake_pad_library(os.path.join(stage.dir, "port_fake_gamepads.dll"))
        script = os.path.join(stage.dir, "first.txt")
        with open(script, "w") as f:
            f.write("0.5 press start-button 0.5 # title screen: start\n")
        results = []
        for name, inverted in (("live", ""), ("live-inverted", "1")):
            seen = os.path.join(stage.dir, name + "-seen.json")
            # the inverted run watches another value first: the answer finds the camera by its name
            more = ["--watch", "g_example"] if inverted else []
            status, o, err = capture(stage.argv("--no-data", "--pad", "live", "--pad-library", library, "--answer-view",
                                                "--answer-pace", "0.2", "--watch-every", "0.1", "--script", script,
                                                "--script-delay", "0", "--seconds", "18", "--name", name, *more),
                                     dict(stage.env("live"), FAKE_PAD_SEEN=seen, FAKE_LEVEL_AT="3",
                                          FAKE_INVERTED=inverted))
            assert status == 0, err + o
            run_env = stage.seen_runs()[-1]["env"]
            assert "HALO2_PORT_GAMEPAD_SCRIPT" not in run_env and \
                run_env["HALO2_PORT_GAMEPAD_LIBRARY"] == "Z:" + library, run_env
            with open(seen) as f:
                game = json.load(f)
            report, text = stage.report(name), stage.text(name)
            lp, a = report["summary"]["live pad"], report["summary"]["answer"]
            # (a write may fail as the program ends: it unmaps the library)
            assert lp["found at run second"] is not None and lp["steps made"] == 2 and lp["writes"] >= 10 and \
                lp["failed writes"] <= 2, lp
            assert [1, 0x10] in [s[1:] for s in game["seen"]] and game["seen"][-1][1:] == [1, 0], game
            pads = [(g["what"], g.get("note")) for g in report["summary"]["gamepad"] if "line" in g]
            assert pads[:2] == [("start-button down", "title screen: start"), ("start-button up", "title screen: start")], \
                pads[:3]
            assert game["tests"] == 3 and a["look answers"] == 3 and a["walks from run second"] is not None, (game, a)
            looks = [r for r in a["rows"] if r["phase"] == "look" and r["answered"]]
            assert [r["what"] for r in looks[:3]] == ["the view down", "the view up", "the view down"], looks
            assert game["x"] > 5.5 and a["spiral walks"] >= 1, (game["x"], a)
            assert ("look test 1: the view down" in [p[1] for p in pads]) and "The view answer" in text and \
                "gamepad: played by the harness" in text, text
            if inverted:
                assert a["inverted at the end"] and any(r.get("way") == "inverted" for r in looks), looks
            else:
                assert not a["inverted at the end"] and looks[0]["stick"] == -1, looks
            with open(os.path.join(stage.out, name, "answer.tsv")) as f:
                assert f.readline().startswith("run second\tphase\twhat") and len(f.readlines()) == len(a["rows"])
            results.append("%s: %d pushes, walking from %.1f s" % (name, a["look pushes"], a["walks from run second"]))
    return "; ".join(results)


@check
def followed_pieces():
    """--pad follow's parts: the runtime's source is read for the setting; a round of a second script moved to its start on
    the script's clock with its heading, its comment lines in the first round only and its +TIME lines kept; the pad adds
    the view
    answer's steps as lines made at once and gives their lines back; it is ready once the runtime says it reads the copy, and
    says so when the runtime does not follow it."""
    with scratch_folder() as d:
        source = os.path.join(d, "gamepad_script.c")
        with open(source, "w") as f:
            f.write("/* reads HALO2_PORT_GAMEPAD_SCRIPT */\n")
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
        copy = os.path.join(d, "copy.txt")
        with open(copy, "w") as f:
            f.write("0.5 press start-button 8\n")
        lines = []
        pad = follow_pad.FollowPad(copy, lines, live_pad.pad_events([{"time": 0.5, "line": 1, "action": "press",
                                                          "words": ["start-button", "8"]}]))
        assert not pad.ready and not pad.attach(None, 10.0, 1.0)
        lines.append((10.0, "port runtime: gamepad script: Z:%s: 1 lines, 1 steps; a gamepad in the first port; "
                            "the file is followed" % copy))
        assert pad.attach(None, 10.5, 1.5) and pad.ready and pad.followed and pad.found_at == 1.0
        got = pad.play(11.0, [(100001, "stick", ["right", "0", "-1"], "look test 1: the view down"),
                              (100002, "stick", ["left", "0", "0"], "look test 1: the view down")])
        assert got == [2, 3] and pad.where()["lines added"] == 2, (got, pad.where())
        with open(copy) as f:
            text = f.read().splitlines()
        assert text[1:] == ["+0 stick right 0 -1  # look test 1: the view down",
                            "+0 stick left 0 0  # look test 1: the view down"], text
        # lines that somebody else adds (a push made by hand) are counted, one with no end of line too
        for by_hand, first, others in (("+0 stick left 0 1  # by hand\n+9 stick left 0 0  # by hand\n", 6, 2), ("+0 tap a-button", 8, 3)):
            with open(copy, "a") as f:
                f.write(by_hand)
            assert pad.play(12.0, [(100003, "tap", ["b-button"], "after it")]) == [first] and pad.by_others == others, pad.count
        with open(copy) as f:
            text = f.read().splitlines()
        assert len(text) == 8 and text[5] == text[7] == "+0 tap b-button  # after it" and text[6] == "+0 tap a-button", text
        other = follow_pad.FollowPad(copy, [(1.0, "port runtime: gamepad script: Z:x: 1 lines, 1 steps; a gamepad in "
                                           "the first port")], [])
        assert other.attach(None, 2.0, 1.0) and other.followed is False and "does not say it follows" in \
            other.problem, other.where()
    return "2 rounds on the script's clock, 2 answer lines added, a reader that does not follow it named"


def follow_stage(stage):
    """For a run with --pad follow in STAGE: (a script source naming the follow setting, a first script of one press)."""
    source, script = os.path.join(stage.dir, "gamepad_script.c"), os.path.join(stage.dir, "first.txt")
    for path, text in ((source, '/* getenv("%s") */\n' % follow_pad.FOLLOW_SETTING),
                       (script, "0.5 press start-button 0.5 # title screen: start\n")):
        with open(path, "w") as f:
            f.write(text)
    return source, script


def followed_run(stage, name, level_at, *options):
    """A run NAME of the stand-in game that follows the copy, its level from LEVEL_AT seconds on: (its report, its text, the
    copy's text, what the game saw)."""
    source, script = follow_stage(stage)
    seen = os.path.join(stage.dir, name + "-seen.json")
    status, o, err = capture(stage.argv("--no-data", "--pad", "follow", "--script-source", source, "--script", script,
                                        "--script-delay", "0", "--name", name, *options),
                             dict(stage.env("follow"), FAKE_PAD_SEEN=seen, FAKE_LEVEL_AT=level_at))
    assert status == 0, err + o
    with open(seen) as f, open(os.path.join(stage.out, name, "gamepad-script.txt")) as g:
        return stage.report(name), stage.text(name), g.read(), json.load(f)


@check
def follow_run():
    """A whole run with --pad follow against a stand-in Wine whose script reader follows the run's copy: the first script's
    press read from the copy, then the three look tests answered by lines added to it, and the walk (the same level as
    live_run's)."""
    with Stage() as stage:
        # (a slower pace than live_run's: the gaps then outlast the level's still second after each test by more on a busy
        # machine)
        report, text, copy, game = followed_run(stage, "follow", "3", "--answer-view", "--answer-pace", "0.3",
                                                "--watch-every", "0.1", "--seconds", "18")
        env = stage.seen_runs()[-1]["env"]
        path = os.path.join(stage.out, "follow", "gamepad-script.txt")
    assert env["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + path and env[follow_pad.FOLLOW_SETTING] == "1" and \
        "HALO2_PORT_GAMEPAD_LIBRARY" not in env, env
    fp, a, settings = report["summary"]["followed script"], report["summary"]["answer"], report["settings"]
    assert fp["followed"] and fp["lines added"] >= 6 and fp["steps made"] >= 8, fp
    # (on a busy machine a walk try can come out short: one more look push then comes between two tries, and is answered too)
    assert game["tests"] == 3 and a["look answers"] >= 3 and a["walks from run second"] is not None, (game, a)
    # (--look-by counts is the default with --pad follow; the stand-in's map has no script globals, so the camera judges)
    assert settings["look_by"] == "counts" and a["look by"] == "camera", (settings, a)
    looks = [r["what"] for r in a["rows"] if r["phase"] == "look" and r["answered"]]
    assert looks[:3] == ["the view down", "the view up", "the view down"], looks
    assert game["x"] > 5.5 and a["spiral walks"] >= 1, (game["x"], a)
    pad = [(g["what"], g.get("note")) for g in report["summary"]["gamepad"] if "line" in g]
    assert pad[:2] == [("start-button down", "title screen: start"), ("start-button up", "title screen: start")], pad[:3]
    assert "look test 1: the view down" in [note for _, note in pad], pad
    added = copy.splitlines()[1:]
    assert added[0].startswith("+0 stick right 0 -1") and "# look test 1: the view down" in added[0], added[:2]
    assert "which it follows" in text and "and said it follows it" in text and "The view answer" in text, text
    # (the menus' presses are the first script's one line: those that the answer adds are not counted there)
    assert settings["script_lines"] == 1, settings.get("script_lines")
    return "the answer by %d lines added (%d look pushes, walking from %.1f s)" % (
        len(added), a["look pushes"], a["walks from run second"])


@check
def follow_rounds():
    """A repeated second script is added to the copy a round at a time, each once the round before was made, on the runtime's
    clock: the rounds do not drift, however late one was added."""
    with Stage() as stage:
        second = os.path.join(stage.dir, "second.txt")
        with open(second, "w") as f:
            f.write("# a step forward\n0 stick left 0 1 # forward\n1 stick left 0 0 # stop\n")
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
    """--pad follow is refused when port/runtime's reader does not follow its file."""
    with Stage() as stage:
        source, plain = follow_stage(stage)[0], os.path.join(stage.dir, "plain.c")
        with open(plain, "w") as f:
            f.write("/* no following */\n")
        dry = ("--dry-run", "--no-data", "--pad", "follow", "--script-source")
        status, _, err = capture(stage.argv(*dry, plain), stage.env())
        assert status != 0 and "does not follow its file" in err, err
        status, o, err = capture(stage.argv(*dry, source), stage.env())
        assert status == 0 and "follows the run's copy" in o, o + err
