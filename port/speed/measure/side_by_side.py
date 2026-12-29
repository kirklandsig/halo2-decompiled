"""Compare saved runs by screen, time interval or scene. Show both frame rate and processor time per frame,
since host load can affect the frame rate."""
import collections
import json
import os

from measure.folders import shown
from measure.launch import INTERVAL_US
from measure.run_tables import SPEED_JSON
from measure.stages import JIT
from measure.text_table import table


def read_run(out, name):
    path = os.path.join(out, name, SPEED_JSON)
    if not os.path.exists(path):
        raise SystemExit("speed: no %s (a run still going, or never analysed)" % shown(path))
    with open(path) as f:
        return json.load(f)


def part_of(run, span):
    """Sum frames, elapsed seconds and processor-seconds for slices wholly inside SPAN (start, end) in seconds.
    Processor time includes all sampled threads."""
    frames = seconds = processor = 0.0
    for s in run.get("slices") or []:
        if s["from"] >= span[0] and s["to"] <= span[1] and s["to"] > s["from"]:
            length = s["to"] - s["from"]
            frames += s["frames"]
            seconds += length
            processor += (s["main busy"] + s["others"]) * length
    return {"frames": int(frames), "seconds": seconds, "fps": frames / seconds if seconds else 0.0,
            "processor": processor, "a frame": processor / frames if frames else 0.0}


def window_row(label, name, w):
    """Format one run's comparison row for a window, with frame count, frame rate and processor-seconds per frame.
    The host counts device threads separately. Their samples already contribute to the total."""
    a_frame = (w["to"] - w["from"]) / w["frames"] if w["frames"] else 0.0
    return (label, name, "%d" % w["frames"], "%.2f" % w["fps"], "%.2f" % ((w["main busy"] + w["others"]) * a_frame),
            "%.2f" % (w["device"] * a_frame))


def shader_line(name, run):
    """Estimate the host graphics device's shader time per frame from the function rows saved in speed.json.
    The estimate counts samples in anonymous code classified as compiled shaders (JIT)."""
    frames = sum(w["frames"] for w in run["windows"])
    samples = sum(n for _, _, stage, n in run["functions"] if stage == JIT)
    # For a saved header without an interval, use the default shared by launch.py and host/sampler.c.
    seconds = samples * run["header"].get("interval_us", INTERVAL_US) / 1e6
    return "%s: the host device's compiled shaders %.3f processor-seconds a frame (%d samples, %d frames)" % (
        name, seconds / frames if frames else 0.0, samples, frames)


def compare_runs(names, out, span=None):
    """The runs NAMES of the folder OUT window by window, the shaders' time of each, and with SPAN
    the slices wholly inside it."""
    runs = [(name, read_run(out, name)) for name in names]
    labels = list(dict.fromkeys(w["window"] for _, run in runs for w in run["windows"]))
    lines = table(["Window", "Run", "Frames", "Frames a second", "Processor-seconds a frame", "of them the host device's"],
                  [window_row(label, name, w) for label in labels for name, run in runs for w in run["windows"]
                   if w["window"] == label]) + [""]
    lines += [shader_line(name, run) for name, run in runs]
    if span:
        parts = [(name, part_of(run, span)) for name, run in runs]
        lines += ["", "%g to %g s (the slices wholly inside it):" % span, ""] + table(
            ["Run", "Frames", "Frames a second", "Processor-seconds", "Processor-seconds a frame"],
            [(name, "%d" % p["frames"], "%.2f" % p["fps"], "%.1f" % p["processor"], "%.3f" % p["a frame"])
             for name, p in parts])
    return "\n".join(lines) + "\n"


def compare_scenes(named, top=30):
    """Compare scenes across runs by frame rate and processor time per frame, with one column per run.
    NAMED is a list of pairs, a run's name and its scene from scenes.find_scene. Return the report as a list of lines.
    Break down main-thread time by owner and function. Rank the TOP functions by their highest
    main-thread milliseconds per frame across the runs."""
    names, found = [name for name, _ in named], [scene for _, scene in named]
    lines = table([""] + names, [[label] + [form % scene[key] for scene in found] for label, key, form in (
        ("Frames", "frames", "%d"), ("Frames a second", "fps", "%.2f"),
        ("Triangles a frame", "triangles a frame", "%.0f"), ("Main thread, ms a frame", "main ms a frame", "%.2f"),
        ("Other threads, processor-seconds a frame", "others processor-seconds a frame", "%.3f"))])
    by_owner = [dict(scene["owners"]) for scene in found]
    owners = dict.fromkeys(owner for times in by_owner for owner in times)
    lines += [""] + table(["Main thread by owner, ms a frame"] + names, [
        [owner] + ["%.2f" % times.get(owner, 0.0) for times in by_owner] for owner in owners])

    each, peak_ms = [collections.Counter() for _ in found], collections.Counter()
    for functions, scene in zip(each, found):
        for name, stage, ms in scene["functions"]:
            functions[(name, stage)] += ms
        peak_ms |= functions
    return lines + [""] + table(["Main thread's function, ms a frame", "Stage"] + names, [
        ["`%s`" % name, stage] + ["%.3f" % functions[(name, stage)] for functions in each]
        for (name, stage), _ in peak_ms.most_common(top)]) + [""]
