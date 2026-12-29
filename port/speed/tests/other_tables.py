"""Tests of the tables that run.py writes from runs already made, on made-up runs: runs compared (--compare), one scene
(--scene), the slowest places (--slowest) and samples by source line (--lines)."""
import json
import os
import shutil
import subprocess

from measure import folders, scenes, side_by_side, source_lines, symbols
from measure.run_files import KeptRun
from measure.stages import JIT
from tests.common import MAIN, check, close, have, made_run, scratch, write_samples
from tests.sampled import sample_sites

OTHER = MAIN + 1


def window(start, end, frames, main, others, device=0.0):
    """Make a speed.json window. MAIN, OTHERS and DEVICE are average processor counts over the window."""
    return {"window": "%d-%d s" % (start, end), "from": float(start), "to": float(end), "frames": frames,
            "fps": frames / float(end - start), "main busy": main, "others": others, "device": device}


def analysed(out, name, **kept):
    """Write a simulated run's speed.json in the folder NAME under OUT.
    Create the folder if needed. KEPT supplies fields and can replace the default header and function list."""
    os.makedirs(os.path.join(out, name), exist_ok=True)
    folders.write(os.path.join(out, name, "speed.json"),
                  json.dumps(dict({"header": {"interval_us": 2000}, "functions": []}, **kept)))


def compared():
    """--compare gives each run's processor time a frame, for all sampled threads and for the host device's compiled
    shaders. The device's threads are among the sampled ones and must be counted once.
    The shaders' time is over the whole run."""
    out = scratch("compared")
    for name, others, device, frames, shaders in (("a", 1.5, 1.0, 10, 500), ("b", 0.5, 0.5, 20, 250)):
        analysed(out, name, windows=[window(0, 10, frames, 0.5, others, device)], functions=[
            ["host device threads (llvmpipe)", "(anonymous)", JIT, shaders], ["main thread", "f", "a stage", 7]])
    text = side_by_side.compare_runs(["a", "b"], out)
    check("--compare: processor-seconds a frame, the host device's among them, not twice",
          "| 0-10 s | a | 10 | 1.00 | 2.00 | 1.00 |" in text and "| 0-10 s | b | 20 | 2.00 | 0.50 | 0.25 |" in text, text)
    check("--compare: the compiled shaders' processor-seconds a frame",
          "a: the host device's compiled shaders 0.100 processor-seconds a frame" in text and
          "b: the host device's compiled shaders 0.025 processor-seconds a frame" in text, text)


def compared_parts():
    """--compare with --span: the slices wholly inside the part."""
    out = scratch("compared-parts")
    slices = [window(0, 30, 300, 0.5, 0.5), window(30, 60, 60, 0.5, 1.5), window(60, 90, 90, 1.0, 2.0),
              window(90, 120, 30, 0.2, 0.2)]
    analysed(out, "a", windows=[window(0, 120, 480, 0.5, 1.0)], slices=slices)
    text, part = side_by_side.compare_runs(["a"], out, (30.0, 90.0)), side_by_side.part_of(
        {"slices": slices}, (40.0, 120.0))
    check("--compare --span: the part's frames, frames a second and processor-seconds a frame",
          "30 to 90 s" in text and "| a | 150 | 2.50 | 150.0 | 1.000 |" in text, text)
    check("--compare --span: a slice across the part's start left out",
          part["frames"] == 120 and close(part["seconds"], 60.0) and close(part["processor"], 102.0), part)


def frames_by(second, rates):
    """Build cumulative progress rows through SECOND. RATES(t) gives the frames and draws added from t to t + 1."""
    rows, frames, draws = [], 0, 0
    for at in range(second + 1):
        rows.append((at, frames, draws, frames * 100))
        added_frames, added_draws = rates(at)
        frames += added_frames
        draws += added_draws
    return rows


def thread_samples(main, worker):
    """Sample the main thread every 100 ms and the worker every 50 ms starting 1 ms later."""
    return [(i * 100, MAIN, 0x10) for i in range(main)] + [(i * 50 + 1, OTHER, 0x20) for i in range(worker)]


def scene():
    """--scene: a run whose middle third has 7 draws a frame and whose ends have 3.
    A sample stands for 2 ms of processor time: 2.0 and 0.002 below are one sample in milliseconds and in seconds."""
    samples = thread_samples(300, 600)
    run = KeptRun(made_run("scene", samples, progress=frames_by(30, lambda at: (2, 14) if 10 <= at < 20 else (4, 12))))
    found, other = scenes.find_scene(run, 7), scenes.find_scene(run, 3)
    if not found or not other:
        check("the scene's frames: found", False, (found, other))
        return
    check("the scene's frames: the windows of about 7 draw calls a frame alone, wherever they are",
          (found["windows"], found["first"], found["last"], found["frames"], found["fps"]) == (5, 10, 20, 20, 2.0), found)
    check("the scene: the main thread's milliseconds a frame and the other threads' processor time a frame",
          close(found["main ms a frame"], 100 * 2.0 / 20) and
          close(found["others processor-seconds a frame"], 200 * 0.002 / 20) and
          close(sum(ms for _, ms in found["owners"]), found["main ms a frame"]) and
          close(sum(ms for _, _, ms in found["functions"]), found["main ms a frame"]), found)
    check("the scene: another draw count picks the other windows", (other["windows"], other["frames"]) == (10, 80) and
          close(other["main ms a frame"], 200 * 2.0 / 80), other)
    check("the scene: none where no window has about that many draw calls", scenes.find_scene(run, 50) is None)
    text = "\n".join(scenes.scene_lines("made-up", found))
    check("the scene: the table names the frames and has the owners' and the functions' rows", all(words in text for words in (
        "20 frames in 10 s, 2.00 frames a second", "10.00 ms a frame", "## The main thread by owner",
        "## The main thread's functions (the 30 largest)")), text[:600])
    both = side_by_side.compare_scenes([("a", found), ("b", other)])
    check("the scenes side by side: a column a run, the frames a second and the main thread's milliseconds a frame",
          {"| | a | b |", "| Frames a second | 2.00 | 4.00 |", "| Main thread, ms a frame | 10.00 | 5.00 |"} <= set(both),
          "\n".join(both[:8]))


def slowest():
    """Checks that scenes.slowest ranks windows by processor time per frame, highest first,
    and skips those with too few frames.
    The second window has half the first's frames for the same work. The last has only main-thread samples."""
    def rates(at):
        frames = 4 if at < 10 or at >= 30 else 2 if at < 20 else 1 if at < 22 else 0
        return frames, frames * 5
    samples = thread_samples(400, 600)
    run = KeptRun(made_run("slowest", samples, progress=frames_by(40, rates)))
    rows = scenes.slowest(run)
    # Each window has 100 main-thread samples. Only the first three have 200 worker samples. Each sample is 2 ms.
    check("the slowest places: the dearest frames first, a window of two frames left out",
          [(r["from"], round(r["work"], 6)) for r in rows] == [(10, 30.0), (0, 15.0), (30, 5.0)], rows)
    first = rows[0]
    check("the slowest places: the main thread's part, frames a second, draws and triangles, the functions' sum",
          (round(first["main"], 6), first["fps"], first["draws"], first["triangles"]) == (10.0, 2.0, 5.0, 100.0) and
          close(sum(ms for _, ms in first["functions"]), first["work"]), first)
    check("the slowest places: no more of them than asked", [r["from"] for r in scenes.slowest(run, 1)] == [10])
    lines = scenes.slowest_lines("made-up", rows)
    check("the slowest places: a row a place",
          len(lines) == 8 and lines[4].startswith("| 10-20 | 30.0 | 10.0 | 2.0 | 5 | 100 | "), "\n".join(lines))


def lines():
    """--lines: each function's samples on a line of its own source, a function and a span together, one thread alone."""
    sites = sample_sites()
    if not sites:
        return
    program, at, three, one, mapping = sites
    # 0 to 10 s: 60 samples in speed_test_three; 10 to 20: 30 in speed_test_one, and 10 in a library
    samples = [(i * 100, MAIN, three) for i in range(60)] + [(10000 + i * 300, MAIN, one) for i in range(30)]
    samples += [(10000 + i * 900, MAIN, 0xef000010) for i in range(10)]
    mapping += "ef000000-ef100000 r-xp 00000000 00:00 0 /lib/libc.so.6\n"
    folder = made_run("lines", samples, maps=mapping)
    text = source_lines.write_lines(KeptRun(folder, program))
    rows = [row for row in text.splitlines() if row.startswith("| `speed_test_")]
    check("lines: each function's samples on a line of its own source", all(
        any("%s` | speed_program.c:" % name in row and "| %d |" % n in row for row in rows)
        for name, n in (("speed_test_three", 60), ("speed_test_one", 30))), rows)
    check("lines: samples outside the image's code are counted in all, not named",
          "in the image's code: 90" in text and "Samples: 100" in text and "libc" not in text)

    # Resolve the same address before and after copying the stripped program with its separate debug file.
    if have("strip"):
        bare, kept = os.path.join(folder, "bare"), os.path.join(folder, "kept")
        subprocess.run(["strip", "--strip-debug", "-o", bare, program], check=True)
        files = []
        for path in (bare, kept):
            if path == kept:
                shutil.copy(program, bare + ".debug")
                symbols.copy_program(bare, kept)
            found = symbols.Symbols(path)
            found.find_files([at["speed_test_three"]])
            files += [os.path.basename(name) for name in found.files.values()]
        check("lines: a program that keeps its lines in a file of their own, copied with it",
              files[0].startswith("??") and files[1] == "speed_program.c" and os.access(kept, os.X_OK), files)
    text = source_lines.write_lines(KeptRun(folder, program), span=(10.0, 20.0), functions=("speed_test_one",))
    check("lines: a span and a function named alone", "Samples from 10 to 20 s: 40" in text and
          "speed_test_three" not in text and "| `speed_test_one` | 30 | 75.0% |" in text and
          os.path.exists(os.path.join(folder, "lines-10-20.md")))
    write_samples(folder, samples + [(5000 + i * 100, OTHER, three) for i in range(20)])
    text = source_lines.write_lines(KeptRun(folder, program), thread="main")
    check("lines: the main thread alone, by owner and by function over all its code", all(words in text for words in (
        "Samples of the main thread: 100", "in the image's code: 90", "## The thread's samples by owner",
        "| host: the C and maths libraries | 10 | 10.0% |")) and
          "| `speed_test_three` | 60 | 60.0% |" in text.partition("## Functions")[2] and
          os.path.exists(os.path.join(folder, "lines-main.md")), text[:600])
    text = source_lines.write_lines(KeptRun(folder, program), thread=str(OTHER))
    check("lines: another thread by its id", "Samples of the %d thread: 20" % OTHER in text and
          os.path.exists(os.path.join(folder, "lines-%d.md" % OTHER)))
