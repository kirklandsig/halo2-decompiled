"""port/winplay/tests/test_runs.py: whole runs against the stand-ins: how each ends, what its report says, and two of them
compared."""

import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time

from winplay import faults, frame_compare, image, paths, report, title_times, wine
from winplay.paths import ROOT
from winplay.tests.support import HERE, Skip, capture, check, scratch
from winplay.tests.stage import Stage


@check
def program_threads():
    """--new-threads: the run is given the setting, the start-up's thread lines are counted apart from the layers' other
    lines (the main thread, the stacks' sizes, the threads still running), and a run without it has neither; the lines'
    pattern reads what port/runtime/windows/start.c writes."""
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
    path = os.path.join(ROOT, "port", "runtime", "windows", "start.c")
    if os.path.isfile(path):
        with open(path) as f:
            text = f.read()
        for piece in ("port windows: new thread ", " (the main thread)", "; stack ", " to ",
                      "port windows: ended thread ", wine.NEW_THREADS_SETTING):
            assert piece in text, "the start-up no longer writes %r" % piece
    return "2 runs: 3 lines counted apart, 1 run without the setting"


@check
def start_up_lines():
    """The harness's copies of the Windows start-up's lines and statuses are what port/runtime/windows/start.c writes."""
    path = os.path.join(ROOT, "port", "runtime", "windows", "start.c")
    if not os.path.isfile(path):
        raise Skip("port/runtime/windows/start.c is not there")
    with open(path) as f:
        text = f.read()
    assert '"%s\\n"' % faults.STARTED_TEXT in text, "the start-up no longer says: %s" % faults.STARTED_TEXT
    pieces = ["port windows: crash: exception ", " at ", " (image base ", "; writing ", "; reading ", "; stack: ",
              "port windows: still running after "]
    for piece in pieces:
        assert '"%s"' % piece in text, "the start-up no longer writes %r" % piece
    # a crash line put together from the start-up's own pieces
    line = pieces[0] + "0xc0000005" + pieces[1] + "0x00b1e3d3" + pieces[2] + "0x00400000)" + pieces[4] + \
        "0x00000000" + pieces[5] + "0x00b1e638 0x006f0001"
    m = faults.CRASH_RE.search(line)
    assert m and m.group(1) == "c0000005" and m.group(2) == "00b1e3d3" and m.group(4) == "reading" and \
        m.group(6).split() == ["0x00b1e638", "0x006f0001"], "the crash line's pattern does not read %r" % line
    assert faults.TIME_RE.search(pieces[6] + "420 s; the program ends itself").group(1) == "420"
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
    crash_body = own_body("port_crashed(", "/* ---- exit and on_exit")
    assert ends_with_status(crash_body, faults.CRASH_STATUS), "the crash report's exit status changed"
    watchdog = own_body("port_watchdog(", "/* ---- the entry point")
    assert ends_with_status(watchdog, faults.TIME_STATUS), "the time limit's exit status changed"
    assert "HALO2_PORT_WINDOWS_SECONDS" in text
    return "the start-up's line before main, its crash line's pieces, the time limit's line and both statuses"


@check
def dry_run():
    """The commands and the environment of a run, with nothing built or started: no display, the harness's own prefix, the
    data only when asked, host paths spelled for Wine's Z: drive."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--dry-run", "--script", "title", "--stand-in", "g_484b38",
                                              "--define", "A=1", "--every", "5", "--name", "dry", "--data",
                                              stage.data, "--env", "HALO2_PORT_LANGUAGE=1", "--script-delay", "0"),
                                   stage.env())
        assert status == 0, err
        lines = dict(l.split(": ", 1) for l in out.splitlines() if ": " in l)
        assert "--windows" in lines["build (no image yet)"] and "--stand-in g_484b38" in lines["build (no image yet)"] \
            and "--define A=1" in lines["build (no image yet)"] and "--port-opt 3" in lines["build (no image yet)"], out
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
        lines = dict(l.split(": ", 1) for l in out.splitlines() if ": " in l)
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
    """A whole run against the stand-ins: the image built once and used again, the prefix made in the scratch folder, no
    display, the frames kept, the gamepad's steps with their screens, the report and what is deleted."""
    with Stage() as stage:
        play = paths.load_play()
        script = play.find_script("title")
        steps, problems = play.read_script(script)
        assert steps and not problems
        argv = stage.argv("--script", "title", "--data", stage.data, "--every", "0.5", "--frames", "5", "--png",
                          "--stand-in", "g_484b38", "--name", "one", "--script-delay", "0")
        status, out, err = capture(argv, stage.env(pad_line=steps[0]["line"]))
        assert status == 0, err + out
        written = stage.report("one")
        text = stage.text("one")
        with open(stage.calls) as f:
            calls = f.read().splitlines()
        assert len(calls) == 1 and "--windows" in calls[0] and "--stand-in g_484b38" in calls[0], calls
        seen = stage.seen_runs()
        assert [s["argv"][0] for s in seen] == ["cmd", os.path.join(stage.port_out, "winplay", "windows",
                                                                    "image-msvcrt.exe")], seen
        for s in seen:
            assert "DISPLAY" not in s["env"] and "WAYLAND_DISPLAY" not in s["env"], "Wine was given a display"
            assert s["env"]["WINEPREFIX"] == stage.prefix
            assert "HALO2_PORT_WINDOW" not in s["env"] and "HALO2_PORT_SOUND_OUTPUT" not in s["env"]
        env = seen[1]["env"]
        assert env["HALO2_PORT_ROOT"] == "Z:" + os.path.join(stage.out, "one", "root")
        assert env["HALO2_PORT_DRIVE_D"] == "Z:" + stage.data and env["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + script
        assert env["HALO2_PORT_FRAME_FILE"] == "Z:" + os.path.join(stage.out, "one", "live", "frame.bmp")
        assert env["HALO2_PORT_WINDOWS_SECONDS"] == "2" and env["WINEDEBUG"] == "-all"
        # what it reached and where it stopped
        stop = written["summary"]["stop"]
        assert stop["kind"] == "time limit" and stop["status"] == 5 and stop["started"], stop
        assert written["summary"]["reached"]["frames"] == 9, written["summary"]["reached"]
        assert "still going at the time limit of 2 s" in text
        numbers = [f["number"] for f in written["frames"]]
        assert 5 in numbers and numbers == sorted(numbers) and len(numbers) >= 2, numbers
        five = next(f for f in written["frames"] if f["number"] == 5)
        # each kept frame against the one before: the stand-in's pictures are one colour each
        assert written["frames"][0]["changed"] is None, written["frames"][0]
        for before, f in zip(written["frames"], written["frames"][1:]):
            assert f["changed"] == (0 if f["crc"] == before["crc"] else 32), (before, f)
        assert "pixels that differ from the kept frame before" in stage.text("one")
        row, other = bytes([1, 2, 3, 255] * 4), bytes([1, 2, 3, 0, 9, 2, 3, 255, 1, 2, 3, 255, 1, 2, 4, 255])
        assert frame_compare.pixels_changed([row, row], [row, row]) == 0
        assert frame_compare.pixels_changed([row, row], [row, other]) == 2, "the fourth byte counted, or a pixel missed"
        assert frame_compare.pixels_changed([row], [row, row]) is None and frame_compare.pixels_changed([row], [row[:8]]) is None
        # colour values far apart: 16 levels or more always, 8 or fewer never, the fourth byte never
        def one(blue, green, red, fourth=255):
            return bytes([blue, green, red, fourth])
        near, far = [one(10, 10, 10) + one(100, 100, 100)], [one(18, 2, 10, 0) + one(116, 84, 100)]
        assert frame_compare.values_far(near, near) == 0 and frame_compare.values_far(near, far) == 2, frame_compare.values_far(near, far)
        assert frame_compare.pixels_changed(near, far) == 2
        assert frame_compare.values_far([one(0, 0, 0)], [one(255, 255, 255, 0)]) == 3
        assert frame_compare.values_far([one(40, 40, 40)], [one(47, 33, 44)]) == 0
        assert frame_compare.values_far([row], [row, row]) is None
        for before, f in zip(written["frames"], written["frames"][1:]):
            assert f["far"] == (0 if f["crc"] == before["crc"] else 32), (before, f)
        assert written["frames"][0]["far"] is None
        assert five["size"] == "8 x 4" and five["lit"] == 32 and five["colours"] == 1 and "frame 5 asked" in five["why"]
        assert os.path.exists(os.path.join(ROOT, five["file"])) and os.path.exists(
            os.path.join(ROOT, five["file"][:-4] + ".png"))
        pad = [p for p in written["summary"]["gamepad"] if "line" in p]
        assert len(pad) == 2 and pad[0]["note"] == steps[0]["note"] and pad[0]["what"] == "start-button down", pad
        assert pad[0]["run second"] <= pad[1]["run second"]
        assert all(p["run second"] <= p["read second"] + 1e-6 for p in pad) and \
            "by the runtime's clock; the harness read these notes" in text, pad
        assert any("stand-in: g_example" in s["text"] for s in written["summary"]["said"])
        # the drives' counts, then the scratch folders gone
        drives = dict((d["drive"], d) for d in written["summary"]["drives"])
        assert drives["z"]["files"] == 1 and drives["z"]["bytes"] == 4096 and drives["n"]["bytes"] == 100, drives
        for sub in ("root", "live", "work"):
            assert not os.path.exists(os.path.join(stage.out, "one", sub)), "%s was left" % sub
        assert written["summary"]["data"] == {"files": 1, "unchanged": True}
        assert "the data folder: 1 files, not changed by the run" in text
        # no map file's name, and no path of this checkout, in the report
        whole = text + json.dumps(written)
        assert "example_level" not in whole, "a map file's name is in the report"
        assert "[map A]" in whole and "cache000.map" in whole
        assert ROOT not in text, "a local path is in the report"
        # a second run uses the image again; another setting builds anew
        status, out, err = capture(stage.argv("--no-data", "--stand-in", "g_484b38", "--name", "two"), stage.env())
        assert status == 0, err
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 1, "the image was built again"
        assert "built before with these settings" in stage.text("two")
        assert stage.report("two")["summary"].get("data") is None and not stage.report("two")["frames"]
        status, out, err = capture(stage.argv("--no-data", "--name", "three"), stage.env())
        assert status == 0, err
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 2, "other settings did not build anew"
        # --clean deletes the kept frames and keeps the reports and the prefix
        status, out, err = capture(["--out", stage.out, "--clean"], stage.env())
        assert status == 0 and not os.path.exists(os.path.join(stage.out, "one", "frames")), out + err
        assert os.path.exists(os.path.join(stage.out, "one", "report.txt"))
        assert os.path.isdir(os.path.join(stage.prefix, "drive_c"))
        assert os.path.isfile(os.path.join(stage.prefix, wine.PREFIX_MARK)), "the new prefix has no mark"
    return "3 runs, 1 clean"


@check
def stop_at_a_crash():
    """A crash report read by the image's map: the faulting function, its offset and source file, the access, and of the
    stack's words only those that follow a call instruction."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--no-data", "--name", "crash"), stage.env("crash"))
        assert status == 0, err + out
        stop = stage.report("crash")["summary"]["stop"]
        assert stop["kind"] == "crash" and stop["status"] == 3 and stop["exception"] == "0xc0000005", stop
        assert stop["at"]["offset"] == "0x63" and "function_example" in stop["at"]["function"], stop["at"]
        assert stop["at"]["source"] == "src/%s.cpp" % stage.source, stop["at"]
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
        with open(stage.calls) as f:
            assert len(f.read().splitlines()) == 1, "one build makes both images"
    return "2 runs and their comparison"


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
        assert subprocess.run(["pgrep", "-f", stage.wine], capture_output=True).returncode != 0, \
            "the stand-in program is still there"
    return "stopped 2 s after its limit"


@check
def stopped_from_outside():
    """The harness stopped (SIGTERM) while a run goes: the program is gone, and the scratch folders with it."""
    # (an answer's own guard must not take the stop for a fault)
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
        assert subprocess.run(["pgrep", "-f", stage.wine], capture_output=True).returncode != 0, \
            "the stand-in program is still there"
    return "the run and its scratch root gone"


@check
def comparison():
    """Two runs' frames side by side, a port/play run's report among them: the same number and the same picture, and a
    picture both saw under different numbers; a run's stop line at the time limit, its own end and a signal's."""
    def frame(number, crc, lit=10, second=1.0):
        return {"number": number, "second": second, "size": "8 x 4", "lit": lit, "pixels": 32, "colours": 2,
                "crc": crc, "why": "test"}
    windows = {"settings": {"name": "w"}, "frames": [frame(1, "aa"), frame(5, "bb"), frame(9, "cc")],
               "summary": {"reached": {"frames": 9, "frames_last_changed": 2.0},
                           "stop": {"kind": "time limit", "seconds": 2, "status": 5, "started": True}}}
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
    # the time limit's own end, and one a signal ended after the runtime's lines (once in 13 runs)
    limit = windows["summary"]["stop"]
    assert report.stop_text(limit) == ["stopped: still going at the time limit of 2 s (the program ended itself, "
                                    "exit status 5)"], report.stop_text(limit)
    assert report.stop_text(dict(limit, status=-9)) == [
        "stopped: still going at the time limit of 2 s (the runtime said so, then the process was ended by signal 9, "
        "not by its own exit)"], report.stop_text(dict(limit, status=-9))
    d = scratch()
    try:
        for name, written in (("w", windows), ("l", linux)):
            os.makedirs(os.path.join(d, name))
            with open(os.path.join(d, name, "report.json"), "w") as f:
                json.dump(written, f)
        status, out, err = capture(["--out", d, "--compare", "w", os.path.join(d, "l", "report.json")])
        assert status == 0 and out == text, err + out
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "2 reports, by name and by path"
