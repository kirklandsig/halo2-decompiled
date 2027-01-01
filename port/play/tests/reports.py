"""Check run reports, saved frames, map letters and the play guides.
Start with time_per_frame for report calculations and frames_counts_and_png for saved pictures.
The map letter checks start at map_letters_text. readme_is_a_document checks the README and its guides."""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from types import SimpleNamespace

from harness import frame_time, map_letters, outcome, pictures, report
from tests.common import HERE, a_driver, check, scratch, write_bmp


@check
def time_per_frame():
    """Use the frame count from progress.tsv to convert each group's share of main-thread samples to milliseconds
    per frame. Check which game calls enter the port, skip addresses marked '?' and list the frame loop once."""
    key = "calls (innermost first; ? a return address that may be stale)"
    loop = " <- render_draw_game_views+0x2a3 (src/a.cpp) <- main_loop_run_frame+0x31d (src/b.cpp) <- " \
           "main+0x28 (port/link/start.cpp)"
    flush_chain = ("port_vk_flush+0x13 (port/graphics/graphics_vulkan.c) <- c_text_widget::v4+0x1a8 (src/c.cpp)" + loop)
    draw_chain = ("_D3DDevice_DrawIndexedVertices@12+0x2d (port/graphics/graphics_draw.c) <- "
                  "geometry_part_draw_triangles+0x2cd (src/d.cpp) <- old_function+0x10 (src/e.cpp)? <- "
                  "render_player_view+0x1 (src/d.cpp)"
                  + loop)
    game_chain = "render_player_view+0x40 (src/d.cpp)" + loop
    flush = (flush_chain, "0xecdce1ec (outside the image's code)", "waiting (a futex)")
    draw = (draw_chain, "port_stream_draw+0x4 (port/graphics/graphics_draw.c)", "running (stopped)")
    game = (game_chain, "function_9+0x1 (src/d.cpp)", "running (stopped)")
    samples = []
    for i in range(40):
        t = 10 + i * 0.5
        chain, at, doing = (flush, flush, draw, game)[i % 4]
        samples.append({"seconds": "%.2f" % t, "thread": "100 (main)", "doing": doing, "at": at, key: chain})
        samples.append({"seconds": "%.2f" % t, "thread": "101", "doing": "waiting (a futex)", "at": "", key: ""})
    progress = [{"seconds": "0.00", "frames presented": "0"}, {"seconds": "10.00", "frames presented": "100"},
                {"seconds": "29.50", "frames presented": "139"}, {"seconds": "40.00", "frames presented": "150"}]
    ft = frame_time.frame_time(samples, progress, 10.0, 29.5)
    assert ft["frames"] == 39 and ft["samples"] == 40 and abs(ft["ms per frame"] - 500.0) < 0.1, ft
    nearly_always = ft["in 95% of the samples or more"]
    assert nearly_always == ["main_loop_run_frame", "render_draw_game_views"], nearly_always
    calls = dict((t["name"], (t["share"], t["ms per frame"])) for t in ft["game call into the port"])
    assert calls["c_text_widget::v4+0x1a8 -> port_vk_flush"] == (50.0, 250.0), calls
    assert calls["geometry_part_draw_triangles+0x2cd -> _D3DDevice_DrawIndexedVertices@12"] == (25.0, 125.0), calls
    assert calls["function_9+0x1 itself (game code)"] == (25.0, 125.0), calls
    under = dict((t["name"], t["share"]) for t in ft["under game function"])
    assert under["render_player_view"] == 50.0 and "old_function" not in under, under
    doing = dict((t["name"], t["share"]) for t in ft["doing"])
    assert doing == {"waiting": 50.0, "running": 50.0}, doing
    text = "\n".join(frame_time.frame_time_text(ft))
    assert "39 frames in 19.5 s" in text and "250.0 ms  c_text_widget::v4+0x1a8 -> port_vk_flush" in text, text
    assert frame_time.frame_time(samples, progress, 50.0) is None, "a window with no sample gives nothing"


@check
def work_in_a_frame():
    """Take the counters from the notes beside the frames and divide each one's change by the frames between.
    Only the notes for frames 100 and 104 fall in the time window."""
    with tempfile.TemporaryDirectory(prefix="notes-", dir=scratch()) as work:
        notes = []
        for second, frame, draws, copies in ((5.0, 90, 100, 3), (12.0, 100, 600, 3), (20.0, 104, 2600, 7),
                                             (30.0, 110, 9000, 9)):
            path = os.path.join(work, "frame-%06d.bmp.txt" % frame)
            with open(path, "w") as f:
                f.write("backend\tvulkan: a device\nframe\t%d\nsize\t640 x 480\ndraws\t%d\ncopies\t%d\n"
                        "still\t5\nmixed\t1, 2\n" % (frame, draws, copies))
                if frame == 104:
                    f.write("new counter\t7\n")
            notes.append((second, path))
        w = frame_time.work_per_frame(notes, 10.0, 25.0)
        assert (w["from frame"], w["to frame"], w["frames"]) == (100, 104, 4), w
        assert w["counters"] == [{"name": "draws", "per frame": 500.0}, {"name": "copies", "per frame": 1.0}], w
        assert frame_time.work_per_frame(notes, 25.0, 40.0) is None, "one note gives no difference"


@check
def sampler_stops():
    """Check how the report sums up the sampler's pauses and omits the summary when the game never stops."""
    note = ("image-run.elf linked, 1 bytes; the run was still going after 100 s; 802 samples every 0.12 s "
            "(samples.tsv), the run stopped 800 times to read them (25.50 s in all, half of the stops under 31 ms, the "
            "longest 3780 ms); x")
    want = {"samples": 802, "stops": 800, "seconds": 25.5, "middle": 0.031, "longest": 3.78, "share": 25.5}
    assert outcome.sampler_stops(note, 100.0) == want, outcome.sampler_stops(note, 100.0)
    assert outcome.sampler_stops(note, None)["share"] is None
    for none in ("", "the run ended; no samples", "802 samples every 0.12 s (samples.tsv), the run stopped 0 times to "
                 "read them; x",
                 "802 samples every 0.12 s (samples.tsv), read while the run went (it is never stopped, so one "
                 "sample's values)"):
        assert outcome.sampler_stops(none, 100.0) is None, none
    folder = os.path.join(scratch(), "stops")
    os.makedirs(folder)
    with open(os.path.join(folder, "run.txt"), "w") as f:
        f.write(note + "\nended\tlimit\tthe time limit\n")
    with open(os.path.join(folder, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\n0.0\t0\n50.0\t40\n")
    summary = outcome.summarize(folder, map_letters.MapLetters(os.path.join(folder, "key.tsv")))
    # The last progress row puts the run at 50 s, so the same 25.5 s of pauses account for 51% of it.
    assert summary["sampler"] == dict(want, share=51.0), summary["sampler"]
    settings = {"name": "n", "script": "s", "seconds": 1, "graphics": "vulkan", "port_opt": "3", "data": False,
                "defines": [], "trace": False}
    text = report.report_text(settings, summary, [])
    assert "held still by the sampler: 800 stops, 25.5 s in all, 51.0% of the run, half of them under 31 ms, " \
           "the longest 3.78 s" in text, text
    summary.pop("sampler")
    assert "held still" not in report.report_text(settings, summary, [])


@check
def damaged_run_txt():
    """A run's table that is not there reads as empty, and one with bytes that are no text is read all the same."""
    path = os.path.join(scratch(), "damaged-run.txt")
    assert outcome.read_run_txt(path) == ("", []) and outcome.read_tsv(path) == []
    with open(path, "wb") as f:
        f.write(b"head\nbad\xff\n\n")
    with open(path) as f:
        bad = b"bad\xff".decode(f.encoding, errors="replace")
    assert outcome.read_run_txt(path) == ("head", [[bad], [""]])
    assert outcome.read_tsv(path) == [{"head": bad}]


@check
def stops_in_the_status_line():
    """The driver's status line counts only the sampler's stops since the line before."""
    d, _, _ = a_driver()
    assert d.held_still() == ""
    d.sampler = SimpleNamespace(held=[])
    assert d.held_still() == ""
    d.sampler.held = [0.03, 0.05, 1.5]
    assert d.held_still() == "; held still by 3 samples for 1.58 s, the longest 1.50"
    assert d.held_still() == ""
    d.sampler.held.append(0.02)
    assert d.held_still() == "; held still by 1 samples for 0.02 s, the longest 0.02"
    d.s.pop("held_told")                # (as a level's beginning does: not the whole run's sum over again)
    assert d.held_still() == ""


@check
def held_frames_and_pace():
    """Count frames during each button hold or stick push and measure the frame gaps around it.
    Frames between two progress rows take the later row's time. Both ends of a hold need a matching control
    and a known run time."""
    assert outcome.pressed("left stick -0.0 0") is None
    _, released = outcome.pressed("left stick 0 1")
    assert not released("left stick 1 0") and not released("left stick 0 -1") and released("left stick 0 -0.0")
    progress = [{"seconds": "%.2f" % t, "frames presented": str(n)} for t, n in (
        (0.0, 0), (98.0, 1), (100.5, 2), (101.5, 3), (103.5, 4), (104.5, 5), (106.0, 7), (108.0, 8),
        (110.0, 8), (112.0, 9))]
    assert outcome.frame_instants(progress) == [98.0, 100.5, 101.5, 103.5, 104.5, 106.0, 106.0, 108.0, 112.0]
    pad = [{"line": 3, "what": "dpad-up down", "run second": 100.0, "note": "main menu: up one"},
           {"line": 4, "what": "left stick 0.00 -1.00", "run second": 101.0, "note": "the list: down"},
           {"line": 3, "what": "dpad-up up", "run second": 103.0, "note": "main menu: up one"},
           {"line": 5, "what": "left stick 0.00 0.00", "run second": 101.2, "note": "the list: back"},
           {"line": 6, "what": "a-button down", "run second": 105.0, "note": "A"},
           {"line": 6, "what": "a-button up", "run second": None, "note": "A"},
           {"line": 7, "what": "b-button down", "run second": 109.0, "note": "never let go"},
           {"what": "the script ended"}]
    for p in pad:
        if "line" in p:
            p["script second"] = (p["run second"] or 105.0) - 0.1
    held = outcome.held_frames(pad, progress, around=5.0)
    assert [(h["line"], h["press"], h["frames"]) for h in held] == [
        (3, "dpad-up", 2), (4, "left stick 0.00 -1.00", 0)], held
    d = held[0]
    # instants from 95 to 108 s: 98, 100.5, 101.5, 103.5, 104.5, 106, 106, 108
    assert (d["from"], d["to"], d["longest gap"], d["shortest two"]) == (100.0, 103.0, 2.5, 1.5), d
    assert d["median gap"] == 1.5, d
    text = "\n".join(report.held_text(held))
    assert "the pace 5 s around it" in text, text
    default = outcome.held_frames(pad, progress)
    assert "the pace 20 s around it" in report.held_text(default)[0]
    assert all("around" not in h for h in default)
    assert "line 3   dpad-up" in text and "2 frames; pace 1.50 / 2.50 / 1.50  main menu: up one" in text, text
    summary = {"gamepad": pad, "held": held}
    settings = {"name": "x", "script": "s", "seconds": 1, "graphics": "vulkan", "port_opt": 3, "data": "",
                "defines": [], "trace": False}
    assert "presses and the frames presented while each was held" in report.report_text(settings, summary, [])
    one = outcome.held_frames(pad, progress[1:3])[0]
    assert one["frames"] == 1 and one["median gap"] is None and one["longest gap"] is None, one
    assert "1 frame; too few frames to measure the pace" in report.held_text([one])[1]
    assert "0 frames; too few frames to measure the pace" in report.held_text(outcome.held_frames(pad, []))[1]
    for window, measured in ((5.0, held), (20.0, default)):
        assert outcome.held_frames(pad, [], around=window) == [
            dict(h, **{"frames": 0, "median gap": None, "longest gap": None, "shortest two": None}) for h in measured]


@check
def frames_counts_and_png():
    with tempfile.TemporaryDirectory(prefix="frames-", dir=scratch()) as work:
        path = os.path.join(work, "f.bmp")
        write_bmp(path, 4, 3, lambda x, y: (255, 0, 0) if (x, y) == (0, 0) else (0, 0, 0))
        n = pictures.picture_counts(path)
        assert n["lit"] == 1 and n["colors"] == 2 and n["pixels"] == 12
        width, height, rows = pictures.bmp_pixels(path)
        assert (width, height) == (4, 3) and rows[0][:4] == bytes((0, 0, 255, 255)), "the top row comes first"
        pictures.bmp_to_png(path, path + ".png")
        with open(path + ".png", "rb") as f:
            data = f.read()
        # The header: width, height, bits of a channel, color type (2 is RGB), and three fields that are zero.
        assert struct.unpack_from(">IIBBBBB", data, data.index(b"IHDR") + 4) == (4, 3, 8, 2, 0, 0, 0)
        # The four bytes before IDAT give the compressed length. Each decoded row begins with a filter byte.
        idat = data.index(b"IDAT")
        length, = struct.unpack_from(">I", data, idat - 4)
        start = idat + 4
        raw = zlib.decompress(data[start:start + length])
        assert raw[:4] == bytes((0, 255, 0, 0)), "the PNG's first pixel is the top left, red"
        note = path + ".txt"
        assert pictures.frame_note_number(note) is None
        for first, expected in (("7", 7), ("-1", -1), ("bad", None), ("", None)):
            with open(note, "w") as f:
                f.write("frame\t%s\nframe\t8\n" % first)
            assert pictures.frame_note_number(note) == expected, first
            assert frame_time.note_counts(note) == (8, {})
        same = os.path.join(work, "g.bmp")
        shutil.copyfile(path, same)
        assert pictures.picture_counts(same)["crc"] == n["crc"]
        with open(path + ".bad", "wb") as f:
            f.write(b"not a picture")
        try:
            pictures.bmp_pixels(path + ".bad")
            raise AssertionError("a file that is no picture was read")
        except ValueError:
            pass


@check
def map_letters_text():
    with tempfile.TemporaryDirectory(prefix="letters-", dir=scratch()) as work:
        letters = map_letters.MapLetters(os.path.join(work, "k.tsv"))
        assert letters.letter("maps/one.map") == "map A"
        assert letters.text("read two.map and ONE.MAP") == "read [map B] and [map A]"
        assert letters.text("copied to cache001.map") == "copied to cache001.map"
        assert letters.path_of("cache002.map", "n") == "cache002.map"
        assert letters.path_of("maps/two.map", "d:") == "maps/[map B]"
        for i in range(30):
            letters.letter("m%d.map" % i)
        assert letters.letter("m29.map") == "map AF"
        again = map_letters.MapLetters(os.path.join(work, "k.tsv"))
        assert again.letter("maps/two.map") == "map B"
        assert [map_letters.letter_label(n) for n in (0, 25, 26, 31, 701, 702)] == ["A", "Z", "AA", "AF", "ZZ", "AAA"]
        assert all(map_letters.label_index(map_letters.letter_label(n)) == n for n in range(800))
        assert map_letters.label_index("a") == map_letters.label_index("") == map_letters.label_index("A1") == -1


LETTERS_CHILD = r"""
import json, os, random, sys, time
sys.dont_write_bytecode = True
sys.path.insert(0, sys.argv[1])
from harness import map_letters
key, go, seed = sys.argv[2], sys.argv[3], int(sys.argv[4])
names = ["map%02d.map" % i for i in range(int(sys.argv[5]))]
random.Random(seed).shuffle(names)
while not os.path.exists(go):
    time.sleep(0.001)
letters = map_letters.MapLetters(key)
print(json.dumps(dict((n, letters.letter("maps/" + n)) for n in names)))
"""


@check
def map_letters_side_by_side():
    """Checks that concurrent runs agree on a shared key with each map and letter listed once, even when the runs
    request letters in different orders. A duplicate name keeps its first letter, but both letters remain reserved.
    A stale lock can be reclaimed."""
    with tempfile.TemporaryDirectory(prefix="letters2-", dir=scratch()) as work:
        key = os.path.join(work, "k.tsv")
        go = os.path.join(work, "go")
        count = 40
        procs = [subprocess.Popen([sys.executable, "-c", LETTERS_CHILD, HERE, key, go, str(seed), str(count)],
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
                 for seed in range(8)]
        open(go, "w").close()
        views = []
        for p in procs:
            out, err = p.communicate(timeout=120)
            assert p.returncode == 0, err
            views.append(json.loads(out))
        rows = [line.rstrip("\n").split("\t") for line in open(key)]
        assert len(rows) == count, "%d lines in the key for %d maps" % (len(rows), count)
        assert sorted(r[0] for r in rows) == sorted(map_letters.letter_label(i) for i in range(count)), \
                "a letter given twice"
        assert len(set(r[1] for r in rows)) == count, "a map lettered twice"
        file_key = dict((r[1], "map " + r[0]) for r in rows)
        for view in views:
            assert view == file_key, "a run's letters differ from the key's"
        assert not os.path.exists(key + ".lock"), "the lock was left behind"

        old = os.path.join(work, "old.tsv")
        with open(old, "w") as f:
            f.write("A\tone.map\nB\ttwo.map\nC\tone.map\nD\t\nE\textra\ttab\nbad\tthree.map\n")
        letters = map_letters.MapLetters(old)
        assert letters.letter("ONE.MAP") == "map A"
        assert letters.letter("three.map") == "map D", "the next letter follows the last one in the file"

        os.mkdir(old + ".lock")
        past = time.time() - map_letters.LETTERS_LOCK_STALE - 5
        os.utime(old + ".lock", (past, past))
        assert map_letters.MapLetters(old).letter("four.map") == "map E"
        assert not os.path.exists(old + ".lock")


@check
def readme_is_a_document():
    """Check the length and non-table line widths of the README and its pages in docs/. Check that they name the Python
    and text files outside scripts/, except __init__.py, and each script. A script's name may omit -slow.
    (tests/test_links.py looks for the headings that a script names.)
    Also check for numbered rounds and lanes and runs named by a single letter.
    The pages and the Python and text files use different patterns below.
    In Python and text files, look for round numbers with at least three digits and lane numbers with one or two.
    Both must start with a nonzero digit. Allow matches in reports.py."""
    readme = open(os.path.join(HERE, "README.md")).read()
    pages = {name: open(os.path.join(HERE, "docs", name)).read() for name in os.listdir(os.path.join(HERE, "docs"))}
    assert len(readme.split("\n")) <= 200, "README.md: %d lines" % len(readme.split("\n"))
    for name, text in pages.items():
        assert len(text.split("\n")) <= 400, "%s: %d lines" % (name, len(text.split("\n")))
        assert "(docs/%s)" % name in readme, "README.md has no link to docs/%s" % name
    text = readme + "".join(pages.values())
    wide = [l for l in text.split("\n") if len(l) > 120 and not l.startswith("|")]
    assert not wide, wide[:3]
    found = re.findall(r"(?i)\b(?:rounds? \d+|lanes? \d+|runs? [a-z] (?:and|was|had|came|did)\b|run [b-z]\b)", text)
    assert not found, found[:5]
    for folder, _, names in os.walk(HERE):
        for name in [n for n in names if n.endswith((".py", ".txt"))]:
            dated = re.findall(r"(?i)\brounds? [1-9]\d\d|\blanes? [1-9]\d?\b|\b[Rr]uns? [b-z]\b",
                               open(os.path.join(folder, name)).read())
            assert not dated or name == "reports.py", (name, dated[:5])
            assert name in text or "scripts" in folder or name == "__init__.py", "%s is not in README.md or docs/" % name
    for name in os.listdir(os.path.join(HERE, "scripts")):
        stem = name[:-4]
        assert stem in text or stem.endswith("-slow") and stem[:-5] in text, "%s is not in README.md or docs/" % name
