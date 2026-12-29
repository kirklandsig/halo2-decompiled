"""Test how the Windows harness makes a run, reports each stop and compares two runs. The stand-ins of stage.py take the
place of port/link.py and of Wine.

Start with whole_run_to_the_limit for a complete run. The first checks also verify the names other programs
import and the messages and exit statuses in the Windows startup source. The checks from dry_run_ways to dry_run
verify the options, and what a dry run says."""

import argparse
import ast
import glob
import importlib.util
import json
import os
import re
import signal
import subprocess
import sys
import time

from winplay import faults, frame_compare, image, options, paths, report, session, title_times, wine
from winplay.dry_run import gamepad_text
from winplay.paths import ROOT
from winplay.tests.support import HERE, Skip, capture, check, scratch_folder
from winplay.tests.stage import Stage


def start_up_text():
    """Return the text of the Windows start_*.h files in name order, followed by start.c.
    Return an empty string if none of these files exist."""
    paths = sorted(glob.glob(os.path.join(ROOT, "port", "runtime", "windows", "start_*.h")))
    text = ""
    for path in paths + glob.glob(os.path.join(ROOT, "port", "runtime", "windows", "start.c")):
        with open(path) as f:
            text += f.read()
    return text


@check
def names_for_others():
    """The modules here have every name imported from them by a program directly in another folder under port/."""
    taken = []
    for path in sorted(glob.glob(os.path.join(ROOT, "port", "*", "*.py"))):
        with open(path) as f:
            text = f.read()
        if os.path.dirname(path) == HERE or "from winplay" not in text:
            continue
        for node in ast.walk(ast.parse(text)):
            if isinstance(node, ast.ImportFrom) and (node.module or "").split(".")[0] == "winplay":
                taken += [(os.path.relpath(path, ROOT), node.module, a.name) for a in node.names]
    for path, module, name in taken:
        there = importlib.import_module(module)
        assert hasattr(there, name) or importlib.util.find_spec("%s.%s" % (module, name)), "%s: no %s in %s" % (path, name, module)
    if not taken:
        raise Skip("no other folder imports from this one")
    return "%d names in %d programs" % (len(taken), len(set(path for path, _, _ in taken)))


@check
def program_threads():
    """Check that --new-threads sets the environment variable and gives thread messages their own report section.
    Check the thread counts, the main thread, stack sizes and which threads still run at the end.
    Without the option, the run has no such variable or section. Check the message fragments against
    the Windows startup source, which includes port/runtime/windows/start_watch.h."""
    with Stage() as stage:
        status, o, err = capture(stage.argv("--no-data", "--new-threads", "--name", "threads"), stage.env())
        assert status == 0, err + o
        assert stage.seen_runs()[-1]["env"].get(wine.NEW_THREADS_SETTING) == "1"
        report, text = stage.report("threads"), stage.text("threads")
        t = report["summary"]["threads"]
        assert (t["new"], t["ended"], t["most at once"], t["main"], t["running"]) == (2, 1, 2, "0x00000024",
                                                                                    ["0x00000024"]), t
        assert t["stacks"] == {"8192": 2}, t
        assert not [x for x in report["summary"]["said"] if "thread 0x" in x["text"]], report["summary"]["said"]
        assert "the program's threads (the start-up's lines, --new-threads): 2 began, 1 ended, at most 2 at once, " \
            "1 still running at the end; the main thread 0x00000024; stack sizes 8192 KB: 2" in text, text
        status, o, err = capture(stage.argv("--no-data", "--name", "plain"), stage.env())
        assert status == 0, err + o
        assert wine.NEW_THREADS_SETTING not in stage.seen_runs()[-1]["env"]
        assert "threads" not in stage.report("plain")["summary"]
    text = start_up_text()
    if text:
        for piece in ("port windows: new thread ", " (the main thread)", "; stack ", " to ",
                      "port windows: ended thread ", wine.NEW_THREADS_SETTING):
            assert piece in text, "the start-up no longer writes %r" % piece
    return "2 runs: 3 lines counted apart, 1 run without the setting"


@check
def start_up_lines():
    """The harness's copies of the Windows start-up's lines and statuses match start.c and its headers."""
    text = start_up_text()
    if not text:
        raise Skip("port/runtime/windows/start.c is not there")
    assert '"%s\\n"' % faults.STARTED_TEXT in text, "the start-up no longer says: %s" % faults.STARTED_TEXT
    pieces = ["port windows: crash: exception ", " at ", " (image base ", "; writing ", "; reading ", "; stack: ",
              "port windows: still running after "]
    for piece in pieces:
        assert '"%s"' % piece in text, "the start-up no longer writes %r" % piece
    crash, at, base, writing, reading, stack, timeout = pieces
    for access, action in ((reading, "reading"), (writing, "writing")):
        line = (f"{crash}0xc0000005{at}0x00b1e3d3{base}0x00400000)"
                f"{access}0x00000000{stack}0x00b1e638 0x006f0001")
        m = faults.CRASH_RE.search(line)
        assert m and m.group(1) == "c0000005" and m.group(2) == "00b1e3d3" and m.group(4) == action and \
            m.group(6).split() == ["0x00b1e638", "0x006f0001"], "the crash line's pattern does not read %r" % line
    assert faults.TIME_RE.search(timeout + "420 s; the program ends itself").group(1) == "420"
    # each ends the program with its own status: the last call of its function
    def ends_with_status(body, status):
        # the status written as its number or as a name the start-up defines to it
        names = [str(status)] + re.findall(r"^#define (\w+) %d\b" % status, text, re.M)
        return any(re.search(r"\b\w+\(%s\);\s*\}\s*$" % re.escape(name), body) for name in names)
    def own_body(name, end):
        # the function's own body, up to its closing brace at a line's start: a function the start-up adds after it, before
        # the next section, is not part of it
        body = text[text.index(name):text.index(end)]
        return body[:body.index("\n}\n") + 2] if "\n}\n" in body else body
    crash_body = own_body("port_crashed(", "/* ---- room for a stack overflow")
    assert ends_with_status(crash_body, faults.CRASH_STATUS), "the crash report's exit status changed"
    watchdog = own_body("port_watchdog(", "/* ---- the threads on request")
    assert ends_with_status(watchdog, faults.TIME_STATUS), "the time limit's exit status changed"
    assert "HALO2_PORT_WINDOWS_SECONDS" in text
    return "the start-up's line before main, its crash line's pieces, the time limit's line and both statuses"


def dry_run_fields(out):
    """Read the labelled lines of a single dry run, keeping any further colons in each value."""
    return dict(line.split(": ", 1) for line in out.splitlines() if ": " in line)


@check
def dry_run_ways():
    """Check the gamepad line with and without way files, and with a second script or no added steps."""
    args = options.parser("").parse_args(["--answer-view", "--answer-volume", "--answer-level"])
    for way in (None, "one.txt, two.txt"):
        run = argparse.Namespace(args=args, settings={"answer_level": {"way": way}})
        text = gamepad_text(run)
        assert ("way file " in text) == bool(way)
        if way:
            assert "way file %s first" % way in text
    args.answer_view = False
    for then, added in ((None, "nothing"), ({"rounds": 2}, "the second script a round at a time")):
        text = gamepad_text(argparse.Namespace(args=args, then=then))
        assert "the harness adds %s to it" % added in text


@check
def frame_requests():
    """Check how a request for frames affects the capture interval, the frame file and the progress report.
    A nonempty --frames or --at list or a nonzero --every interval requests frames.
    Only when there is no request does --answer-view supply the default interval.
    A run with a request gets a frame file and reports the frame number.
    With a script and data but no title timing, the report also says the frame notes show no pause."""
    def parsed(*words, **more):
        args = options.parser("").parse_args(words)
        vars(args).update(more)
        return args
    for option in ({"frames": [1]}, {"every": 2}, {"at": [0.0]}, {"frames": [], "every": 0, "at": []}, {}):
        lines = report.reached_text(dict(option, script="test", data=True), {"reached": {"frames": 7}})
        counted = any(option.values())
        args = parsed("--answer-view", **option)
        options.add_answer_watches(args)
        assert args.every == (option.get("every") if counted else options.ANSWER_FRAME_EVERY)
        run = session.Run(parsed("--no-data", "--rebuild", **option), None, "msvcrt", "test", None, [])
        assert (run.frame_file is not None) == counted, option
        assert ("reached: frame 7 " in lines[0]) == counted, lines
        assert ("the frame notes show no pause" in lines[1]) == counted, lines


@check
def executable_path_forms():
    """Reports hide the entire path, including Wine's drive letter with either separator."""
    path = os.path.join(ROOT, "build", "example.exe")
    before = paths.HIDDEN[:]
    try:
        paths.HIDDEN[:] = options.executable_paths(path)
        for name in (path, "Z:" + path, "Z:" + path.replace("/", "\\")):
            assert paths.tidy(name) == "(the player's executable)"
    finally:
        paths.HIDDEN[:] = before


@check
def answer_errors_in_order():
    """The first unmet dependency, range or gamepad condition still gives the reason for refusal."""
    for extra, reason in (([], "--answer-level needs --answer-view"),
                          (["--answer-view", "--scripts", "0.1"], "--scripts is 0.2 seconds or more"),
                          (["--answer-view"], "--answer-view needs --pad follow"),
                          (["--answer-view", "--pad", "follow"], "--answer-level needs --answer-volume")):
        args = options.parser("").parse_args(["--answer-level", *extra])
        try:
            options.needs(args)
        except SystemExit as e:
            assert str(e).startswith("run.py: " + reason), str(e)
        else:
            raise AssertionError(extra)


@check
def answer_watch_order():
    """Keep the user's order and repetitions, appending each extra watch once without changing the original list."""
    args = options.parser("").parse_args(["--answer-view", "--pad", "follow", "--watch", "camera", "--watch", "camera"])
    original = args.watch
    options.add_answer_watches(args)
    assert original == ["camera", "camera"]
    assert args.watch == original + list(options.LOOK_COUNTS)


@check
def dry_run():
    """The commands and the environment of a run, with nothing built or started: no display, the harness's own prefix, the
    data only when asked, host paths spelled for Wine's Z: drive."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--dry-run", "--script", "title", "--define", "A=1",
                                              "--every", "5", "--name", "dry", "--data",
                                              stage.data, "--env", "HALO2_PORT_LANGUAGE=1", "--script-delay", "0"),
                                   stage.env())
        assert status == 0, err
        lines = dry_run_fields(out)
        assert "--windows" in lines["build (no image yet)"] and "--define A=1" in lines["build (no image yet)"] \
            and "--port-opt 3" in lines["build (no image yet)"], out
        assert "--run" not in lines["build (no image yet)"] and "--windows-run" not in lines["build (no image yet)"]
        assert lines["run"].endswith("image-msvcrt.exe"), lines["run"]
        env = dict(e.split("=", 1) for e in lines["run environment"].split(", "))
        assert env["HALO2_PORT_DRIVE_D"] == "(the data folder)"
        assert env["HALO2_PORT_GAMEPAD_SCRIPT"] == "port/play/scripts/title.txt", env
        assert env["HALO2_PORT_WINDOWS_SECONDS"] == "2" and env["HALO2_PORT_GRAPHICS"] == "vulkan"
        assert env["HALO2_PORT_LANGUAGE"] == "1" and env["WINEDEBUG"] == "-all"
        assert "HALO2_PORT_WINDOW" not in env and "HALO2_PORT_SOUND_OUTPUT" not in env, \
            "a window or sound setting of the caller's reached the run"
        assert lines["no display"] == "yes" and lines["script delay"] == "0 s", lines
        assert not os.path.exists(stage.out) and not os.path.exists(stage.calls), "the dry run made something"
        # the delay left to the harness: nothing measured in this scratch folder yet, so the fallback; the run would read a
        # copy
        status, out, err = capture(stage.argv("--dry-run", "--script", "title", "--name", "dry", "--data",
                                              stage.data), stage.env())
        assert status == 0, err
        lines = dry_run_fields(out)
        play = paths.load_play()
        first = title_times.first_press(play.read_script(play.find_script("title"))[0])
        want = title_times.auto_delay(first, [])[0]
        assert want > 0 and lines["script delay"].startswith("%g s (auto: no title time measured here yet" % want), lines
        assert "gamepad-script.txt" in lines["run environment"], lines
        assert not os.path.exists(stage.out), "the dry run made something"
        # no data unless asked; both libraries; software graphics
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--library", "both", "--graphics",
                                              "software"), stage.env())
        assert status == 0, err
        runs = [l for l in out.splitlines() if l.startswith("run: ")]
        assert len(runs) == 2 and runs[0].endswith("image-msvcrt.exe") and runs[1].endswith("image-ucrtbase.exe")
        assert "HALO2_PORT_DRIVE_D" not in out and "HALO2_PORT_GRAPHICS" not in out
        # the Z: spelling of a host path
        assert paths.wine_path("/a/b") == "Z:/a/b"
    return "3 dry runs"


@check
def whole_run_to_the_limit():
    """A whole run against the stand-ins, up to the program's own time limit: what the link and Wine were given, no display
    among it, how far the run came and where it stopped, the frames kept, the gamepad's steps, the drives' counts, and the
    scratch folders gone. The report hides the level map's name and the path of this checkout. --clean deletes the frames, and
    keeps the reports and the prefix."""
    play = paths.load_play()
    script = play.find_script("title")
    steps, problems = play.read_script(script)
    assert steps and not problems
    with Stage() as stage:
        status, out, err = capture(stage.argv(
            "--script", "title", "--data", stage.data, "--every", "0.5", "--frames", "5", "--png",
            "--name", "one", "--script-delay", "0"), stage.env(pad_line=steps[0]["line"]))
        assert status == 0, err + out
        written, text, run = stage.report("one"), stage.text("one"), os.path.join(stage.out, "one")
        summary = written["summary"]
        assert summary["output"]["standard output lines"] == 1, summary["output"]
        calls = stage.link_calls()
        assert len(calls) == 1 and "--windows" in calls[0], calls
        check_wine_environment(stage, script)
        stop = summary["stop"]
        assert stop["kind"] == "time limit" and stop["status"] == faults.TIME_STATUS and stop["started"], stop
        assert summary["reached"]["frames"] == 9 and "still going at the time limit of 2 s" in text, summary["reached"]
        check_kept_frames(written["frames"])
        assert "pixels that differ from the kept frame before" in text
        pad = [p for p in summary["gamepad"] if "line" in p]
        assert len(pad) == 2 and pad[0]["note"] == steps[0]["note"] and pad[0]["what"] == "start-button down", pad
        assert pad[0]["run second"] <= pad[1]["run second"] and all(p["run second"] <= p["read second"] + 1e-6 for p in pad) and \
            "by the runtime's clock; the harness read these notes" in text, pad
        assert any("a word of the program's own start" in s["text"] for s in summary["said"])
        drives = dict((d["drive"], d) for d in summary["drives"])
        assert drives["z"]["files"] == 1 and drives["z"]["bytes"] == 4096 and drives["n"]["bytes"] == 100, drives
        temporary = [os.path.join(run, sub) for sub in ("root", "live", "work")]
        assert not any(map(os.path.exists, temporary)), os.listdir(run)
        assert summary["data"] == {"files": 1, "unchanged": True} and "the data folder: 1 files, not changed by the run" in text
        whole = text + json.dumps(written)
        assert "example_level" not in whole and "[map A]" in whole and "cache000.map" in whole, "a map file's name"
        assert ROOT not in text, "a local path is in the report"

        # An interrupted run can leave all three temporary folders beside the saved frames.
        for folder in temporary:
            os.mkdir(folder)
        status, out, err = capture(["--out", stage.out, "--clean"], stage.env())
        assert status == 0 and not os.path.exists(os.path.join(run, "frames")), out + err
        assert not any(map(os.path.exists, temporary)), os.listdir(run)
        assert os.path.exists(os.path.join(run, "report.txt")) and os.path.isdir(os.path.join(stage.prefix, "drive_c"))
        assert os.path.isfile(os.path.join(stage.prefix, wine.PREFIX_MARK)), "the new prefix has no mark"
    return "%d frames kept" % len(written["frames"])


def check_wine_environment(stage, script):
    """Wine made its prefix and ran the image, with no display and the program's settings."""
    seen = stage.seen_runs()
    image_file = os.path.join(stage.port_out, "winplay", "windows", "image-msvcrt.exe")
    assert [s["argv"][0] for s in seen] == ["cmd", image_file], seen
    for s in seen:
        assert "DISPLAY" not in s["env"] and "WAYLAND_DISPLAY" not in s["env"], "Wine was given a display"
        assert s["env"]["WINEPREFIX"] == stage.prefix
        assert "HALO2_PORT_WINDOW" not in s["env"] and "HALO2_PORT_SOUND_OUTPUT" not in s["env"]
    run = os.path.join(stage.out, "one")
    for name, value in (("HALO2_PORT_ROOT", "Z:" + os.path.join(run, "root")), ("HALO2_PORT_DRIVE_D", "Z:" + stage.data),
                        ("HALO2_PORT_GAMEPAD_SCRIPT", "Z:" + script), ("HALO2_PORT_WINDOWS_SECONDS", "2"),
                        ("HALO2_PORT_FRAME_FILE", "Z:" + os.path.join(run, "live", "frame.bmp")), ("WINEDEBUG", "-all")):
        assert seen[1]["env"][name] == value, (name, seen[1]["env"][name])


def check_kept_frames(frames):
    """The frame asked for by its number is there with its picture, and each frame is held against the one before: the
    stand-in's pictures are 8 x 4 of one colour each."""
    numbers = [f["number"] for f in frames]
    assert 5 in numbers and numbers == sorted(numbers) and len(numbers) >= 2, numbers
    assert frames[0]["changed"] is None and frames[0]["far"] is None, frames[0]
    for before, f in zip(frames, frames[1:]):
        differ = 0 if f["crc"] == before["crc"] else 32
        assert f["changed"] == differ and f["far"] == differ, (before, f)
    five = frames[numbers.index(5)]
    assert five["size"] == "8 x 4" and five["lit"] == 32 and five["colours"] == 1 and "frame 5 asked" in five["why"], five
    assert os.path.exists(os.path.join(ROOT, five["file"])) and os.path.exists(os.path.join(ROOT, five["file"][:-4] + ".png"))


@check
def pictures_compared():
    """Two pictures' counts: the pixels that differ at all, and the colour values that are far apart, 16 levels or more always,
    8 or fewer never. The fourth byte of a pixel never counts, and pictures of two sizes have none."""
    changed, far = frame_compare.pixels_changed, frame_compare.values_far
    row, other = bytes([1, 2, 3, 255] * 4), bytes([1, 2, 3, 0, 9, 2, 3, 255, 1, 2, 3, 255, 1, 2, 4, 255])
    assert changed([row, row], [row, row]) == 0 and changed([row, row], [row, other]) == 2
    assert changed([row], [row, row]) is None and changed([row], [row[:8]]) is None and far([row], [row, row]) is None

    def one(blue, green, red, fourth=255):
        return bytes([blue, green, red, fourth])
    a, b = [one(10, 10, 10) + one(100, 100, 100)], [one(18, 2, 10, 0) + one(116, 84, 100)]
    assert far(a, a) == 0 and far(a, b) == 2 and changed(a, b) == 2, far(a, b)
    assert far([one(0, 0, 0)], [one(255, 255, 255, 0)]) == 3 and far([one(40, 40, 40)], [one(47, 33, 44)]) == 0


@check
def image_used_again():
    """A second run uses the image that is there; another setting builds anew."""
    with Stage() as stage:
        for name, options, built in (("one", ("--define", "A=1"), 1), ("two", ("--define", "A=1"), 1), ("three", (), 2)):
            status, _, err = capture(stage.argv("--no-data", *options, "--name", name), stage.env())
            assert status == 0 and len(stage.link_calls()) == built, (name, stage.link_calls(), err)
            assert ("built before with these settings" in stage.text(name)) == (name == "two"), stage.text(name)
        two = stage.report("two")
        assert two["summary"].get("data") is None and not two["frames"], two["summary"]
    return "3 runs, 2 builds"


@check
def stop_at_a_crash():
    """A crash report read by the image's map: the faulting function, its offset and source file, the access, and the
    stack words that the image's code does not rule out as return addresses."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--no-data", "--name", "crash"), stage.env("crash"))
        assert status == 0, err + out
        stop = stage.report("crash")["summary"]["stop"]
        assert stop["kind"] == "crash" and stop["status"] == faults.CRASH_STATUS and stop["exception"] == "0xc0000005", stop
        assert stop["at"]["offset"] == "0x63" and "function_example" in stop["at"]["function"], stop["at"]
        assert stop["at"]["source"] == stage.source_path, stop["at"]
        assert stop["access"] == "writing 0x00000010"
        # four words point into the image: one into its data, three into its code, and one of those follows a call
        assert stop["stack words"] == 4 and stop["not after a call"] == 3 and len(stop["stack"]) == 1, stop
        assert "g_example" not in json.dumps(stop["stack"]), "a word that points into the image's data was listed"
        assert "caller_example" in stop["stack"][0]["function"] and stop["stack"][0]["offset"] == "0xf"
        text = stage.text("crash")
        assert "an access violation (0xc0000005) at" in text and "writing 0x00000010" in text
        # the report written again from the run's folder says the same
        status, out, err = capture(stage.argv("--report-only", "--name", "crash"), stage.env("crash"))
        assert status == 0 and stage.report("crash")["summary"]["stop"] == stop, err
        # a crash before the game's main, outside the image
        status, out, err = capture(stage.argv("--no-data", "--name", "early"), stage.env("no-start"))
        assert status == 0, err
        stop = stage.report("early")["summary"]["stop"]
        assert stop["kind"] == "crash" and not stop["started"] and "outside the image" in stop["at"]["text"], stop
        assert "the start-up did not reach the game's main" in stage.text("early")
        # a missing function of an image built with the link's stand-ins
        status, out, err = capture(stage.argv("--no-data", "--name", "missing"), stage.env("missing"))
        assert status == 0, err
        stop = stage.report("missing")["summary"]["stop"]
        assert stop["kind"] == "missing" and "example_call" in stop["missing"] and \
            "caller_example" in stop["called from"]["function"], stop
    return "a crash, a crash before main and a missing function"


@check
def report_only_menu_and_map():
    """A supplied image uses its own map in both reports. Without a count of the script's lines every press before the
    second script counts as a menu press. With neither a count nor a second script every press counts.
    With a count of 0 none does."""
    with Stage() as stage:
        program = os.path.join(stage.dir, "test.build.exe")
        with open(program, "wb") as f:
            f.write(b"stand-in")
        with open(os.path.join(stage.dir, "test.build.map"), "w") as f:
            f.write(" 0001:00000000 _test_caller 00403000 test.obj\n")
        argv = stage.argv("--no-data", "--image", program, "--name", "custom")
        status, out, err = capture(argv, stage.env("missing"))
        assert status == 0, err + out
        data = stage.report("custom")
        caller = data["summary"]["stop"]["called from"]
        assert caller["function"] == "test_caller" and caller["offset"] == "0xf"
        folder = os.path.join(stage.out, "custom")
        with open(os.path.join(folder, "progress.tsv"), "w") as f:
            f.write("seconds\tframe\n1\t1\n")
        data["summary"]["gamepad"] = [{"script second": t, "run second": t, "line": 1, "what": "a-button " + what,
                                      "note": ""} for t, what in ((0, "down"), (2, "up"))]
        del data["settings"]["script_lines"]
        for count in (None, 0):
            if count is not None:
                data["settings"]["script_lines"] = count
            with open(os.path.join(folder, "report.json"), "w") as f:
                json.dump(data, f)
            status, out, err = capture(argv + ["--report-only"], stage.env())
            assert status == 0, err + out
            summary = stage.report("custom")["summary"]
            assert summary["stop"]["called from"] == caller
            assert len(summary["presses"]) == (1 if count is None else 0), (count, summary["presses"])


@check
def both_libraries():
    """--library both: one run for each C library DLL's image and their frames compared."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--no-data", "--library", "both", "--frames", "1,5,9", "--name",
                                              "pair"), stage.env())
        assert status == 0, err + out
        a, b = stage.report("pair-msvcrt"), stage.report("pair-ucrtbase")
        assert a["settings"]["library"] == "msvcrt" and b["settings"]["library"] == "ucrtbase"
        images = [s["argv"][0] for s in stage.seen_runs() if s["argv"][0] != "cmd"]
        assert [os.path.basename(i) for i in images] == ["image-msvcrt.exe", "image-ucrtbase.exe"], images
        with open(os.path.join(stage.out, "pair-msvcrt", "compare.txt")) as f:
            text = f.read()
        kept = len(set(f["number"] for f in a["frames"]) & set(f["number"] for f in b["frames"]))
        assert kept >= 1 and "kept under the same number in both: %d, of them the same picture (size and checksum): %d" \
            % (kept, kept) in text, text
        assert len(stage.link_calls()) == 1, "one build makes both images"
    return "2 runs and their comparison"


def check_wine_gone(stage):
    """Check that no process still runs this stage's stand-in Wine."""
    assert subprocess.run(["pgrep", "-f", stage.wine], capture_output=True).returncode != 0, \
        "the stand-in program is still there"


@check
def outlives_its_limit():
    """A program that does not end itself is stopped by the harness, by its own process group, and the report says so."""
    with Stage() as stage:
        argv = stage.argv("--no-data", "--name", "hang")
        argv[argv.index("--grace") + 1] = "2"
        t0 = time.time()
        status, out, err = capture(argv, stage.env("hang"))
        assert status == 0, err
        assert time.time() - t0 < 60, "the harness waited for a program that never ends"
        stop = stage.report("hang")["summary"]["stop"]
        assert stop["kind"] == "stopped by the harness" and "after its time limit" in stop["why"], stop
        assert not os.path.exists(os.path.join(stage.out, "hang", "root"))
        check_wine_gone(stage)
    return "stopped 2 s after its limit"


STOPPED_TWICE = """
import os, signal, sys
sys.path.insert(0, sys.argv[1])
from winplay import image
signal.signal(signal.SIGTERM, image.stop_signal)
try:
    os.kill(os.getpid(), signal.SIGTERM)
except image.Stopped:
    os.kill(os.getpid(), signal.SIGTERM)
    print("ended its program")
"""


@check
def stopped_twice():
    """A second SIGTERM, as the timeout command sends one, does not cut the end of a run short: what ends the program
    still runs."""
    done = subprocess.run([sys.executable, "-c", STOPPED_TWICE, os.path.join(ROOT, "port")], capture_output=True, text=True)
    assert done.stdout == "ended its program\n" and done.returncode == 0, (done.returncode, done.stdout, done.stderr)


@check
def stopped_from_outside():
    """The harness stopped (SIGTERM) while a run goes: the program is gone, and the scratch folders with it."""
    # The player's handlers catch Exception. A request to stop must pass through them.
    assert not issubclass(image.Stopped, Exception)
    with Stage() as stage:
        argv = [sys.executable, os.path.join(HERE, "run.py")] + stage.argv("--no-data", "--name", "stopped")
        argv[argv.index("--seconds") + 1] = "300"
        proc = subprocess.Popen(argv, env=stage.env("hang"), cwd=ROOT, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL,
                                preexec_fn=lambda: signal.signal(signal.SIGTERM, signal.SIG_DFL))
        root = os.path.join(stage.out, "stopped", "root")
        limit = time.time() + 60
        while time.time() < limit and not os.path.isdir(os.path.join(root, "z")):
            time.sleep(0.1)
        assert os.path.isdir(os.path.join(root, "z")), "the run did not start"
        proc.send_signal(signal.SIGTERM)
        proc.wait(60)
        assert not os.path.exists(root), "the scratch root was left"
        check_wine_gone(stage)
    return "the run and its scratch root gone"


@check
def comparison():
    """Two runs' frames side by side, a port/play run's report among them: the same number and the same picture, and a
    picture both saw under different numbers; a run's stop line at the time limit, its own end and a signal's."""
    def frame(number, crc, lit=10):
        return {"number": number, "second": 1.0, "size": "8 x 4", "lit": lit, "pixels": 32, "colours": 2,
                "crc": crc, "why": "test"}
    windows = {"settings": {"name": "w"}, "frames": [frame(1, "aa"), frame(5, "bb"), frame(9, "cc")],
               "summary": {"reached": {"frames": 9, "frames_last_changed": 2.0},
                           "stop": {"kind": "time limit", "seconds": 2, "status": faults.TIME_STATUS, "started": True}}}
    linux = {"settings": {"name": "l"}, "frames": [frame(1, "aa"), frame(5, "xx", 11), frame(12, "cc")],
             "summary": {"reached": {"frames": 12, "frames_last_changed": 3.0, "seconds": 3.0},
                         "stop": {"signal": 11, "at": {"text": "function_example+0x63 (src/example.cpp)"},
                                  "what": "a read at address 0x0"}}}
    text = frame_compare.compare_text(windows, linux, "w", "l", report.reached_line)
    assert "kept under the same number in both: 2, of them the same picture (size and checksum): 1" in text, text
    assert "frame      1: the same picture" in text and "frame      5: differs" in text
    assert "pictures both runs kept, under any number: 2" in text and "frame 9 of w is frame 12 of l" in text
    assert "screens by their count of pixels not black: 1 counts in w, 2 in l, 1 in both; of those, 1 with a " \
        "picture of the same checksum in both" in text, text
    assert "     10 pixels: frames 1,5,9 | 1,12: the same picture (colours 2,2,2 | 2,2)" in text, text
    assert "l: frame 12 (last change at 3.0 s); stopped: signal 11 at function_example+0x63" in text
    assert "w: frame 9 (last change at 2.0 s); stopped: still going at the time limit of 2 s" in text
    # After the runtime reports the time limit, the program either exits on its own or ends on a signal.
    limit = windows["summary"]["stop"]
    assert report.stop_text(limit) == ["stopped: still going at the time limit of 2 s (the program ended itself, "
                                    "exit status 5)"], report.stop_text(limit)
    assert report.stop_text(dict(limit, status=-9)) == [
        "stopped: still going at the time limit of 2 s (the runtime said so, then the process was ended by signal 9, "
        "not by its own exit)"], report.stop_text(dict(limit, status=-9))
    with scratch_folder() as d:
        for name, written in (("w", windows), ("l", linux)):
            os.makedirs(os.path.join(d, name))
            with open(os.path.join(d, name, "report.json"), "w") as f:
                json.dump(written, f)
        status, out, err = capture(["--out", d, "--compare", "w", os.path.join(d, "l", "report.json")])
        assert status == 0 and out == text, err + out
    return "2 reports, by name and by path"
