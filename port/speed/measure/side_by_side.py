"""Kept runs compared. Those made at the same time met the same load on the host, so their processor time a frame
compares; frames a second move with the load."""
import collections
import json
import os

from measure.folders import shown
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
    """A run's frames, seconds and processor-seconds over SPAN (two seconds), from its slices that lie wholly inside
    it: those of all sampled threads, the host device's among them."""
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
    """A window's row for one run: the processor-seconds are every sampled thread's, the host device's among them."""
    a_frame = (w["to"] - w["from"]) / w["frames"] if w["frames"] else 0.0
    return (label, name, "%d" % w["frames"], "%.2f" % w["fps"], "%.2f" % ((w["main busy"] + w["others"]) * a_frame),
            "%.2f" % (w["device"] * a_frame))


def shader_line(name, run):
    frames = sum(w["frames"] for w in run["windows"])
    samples = sum(n for _, _, stage, n in run["functions"] if stage == JIT)
    seconds = samples * run["header"].get("interval_us", 2000) / 1e6
    return "%s: the host device's compiled shaders %.3f processor-seconds a frame (%d samples, %d frames)" % (
        name, seconds / frames if frames else 0.0, samples, frames)


def compare_runs(names, out, span=None):
    """The runs NAMES of the folder OUT window by window, the shaders' time of each, and with SPAN that part of each."""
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
    """The lines for runs' scenes, [(name, scenes.find_scene's answer)]: a column a run, the frames, then the main
    thread's milliseconds a frame by owner and by function, the TOP that are largest in any run."""
    names, found = [name for name, _ in named], [scene for _, scene in named]
    lines = table([""] + names, [[label] + [form % scene[key] for scene in found] for label, key, form in (
        ("Frames", "frames", "%d"), ("Frames a second", "fps", "%.2f"),
        ("Triangles a frame", "triangles a frame", "%.0f"), ("Main thread, ms a frame", "main ms a frame", "%.2f"),
        ("Other threads, processor-seconds a frame", "others processor-seconds a frame", "%.3f"))])
    owners = list(dict.fromkeys(owner for scene in found for owner, _ in scene["owners"]))
    lines += [""] + table(["Main thread by owner, ms a frame"] + names, [
        [owner] + ["%.2f" % dict(scene["owners"]).get(owner, 0.0) for scene in found] for owner in owners])
    each, most = [collections.Counter() for _ in found], collections.Counter()
    for functions, scene in zip(each, found):
        for name, stage, ms in scene["functions"]:
            functions[(name, stage)] += ms
        most |= functions
    return lines + [""] + table(["Main thread's function, ms a frame", "Stage"] + names, [
        ["`%s`" % name, stage] + ["%.3f" % functions[(name, stage)] for functions in each]
        for (name, stage), _ in most.most_common(top)]) + [""]
