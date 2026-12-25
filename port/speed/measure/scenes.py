"""Parts of a run found by what they draw or cost and not by the clock: a run beside others reaches a scene later than
one alone, so a span of seconds does not name the same frames in both."""
import argparse
import bisect
import collections
import re

from measure import run_files
from measure.stages import owner_of
from measure.symbols import NAME_MOST
from measure.text_table import table

SCENE_NEAR = 0.02               # draws a frame that differ by this share are of one scene
SCENE_SECONDS = 2.0             # the windows a run is cut into to find a scene
SLOWEST_FRAMES = 3              # a window with fewer frames is a load or a film
SLOWEST_FUNCTIONS, SLOWEST_NAME = 5, 60         # the functions of a slow place, and the characters of a name

Window = collections.namedtuple("Window", "name start end draws")


def parse_window(text):
    """NAME:FROM-TO, seconds of the run; or NAME:DRAWS (NAME:=DRAWS too), the scene with about so many draws a frame."""
    found = re.match(r"^([^:]+):(\d+(?:\.\d+)?)-(\d+(?:\.\d+)?)$", text)
    if found and float(found.group(2)) < float(found.group(3)):
        return Window(found.group(1), float(found.group(2)), float(found.group(3)), None)
    found = re.match(r"^([^:]+):=?(\d+(?:\.\d+)?)$", text)
    if found:
        return Window(found.group(1), None, None, float(found.group(2)))
    raise argparse.ArgumentTypeError("a window is NAME:FROM-TO in seconds or NAME:DRAWS, not %r" % text)


def in_scene(draws, wanted):
    """Whether so many draws a frame are those of the scene with WANTED."""
    return abs(draws - wanted) <= SCENE_NEAR * wanted


def find_scene(run, draws):
    """The frames of a run (run_files.KeptRun) with about DRAWS draws each, found in windows of SCENE_SECONDS: how many
    they are, and what the threads spent on them, the main one's milliseconds by owner and by function. That does not
    move with the host's load as frames a second do. None for a run with no such window."""
    windows, frames, seconds, triangles = [], 0.0, 0.0, 0.0
    for _, a, b in run_files.slices(run.last_frame, SCENE_SECONDS):
        new_frames, new_draws, new_triangles = run.added(a, b)
        if b - a < SCENE_SECONDS or new_frames <= 0 or not in_scene(new_draws / float(new_frames), draws):
            continue
        windows.append((a, b))
        frames += new_frames
        seconds += b - a
        triangles += new_triangles
    if not windows:
        return None
    starts = [a for a, _ in windows]
    main, others = [], 0
    for sample in run.samples:
        second = sample[0] / 1000.0
        i = bisect.bisect_right(starts, second) - 1
        if i < 0 or second >= windows[i][1]:
            continue
        if sample[1] == run.main_thread:
            main.append(sample)
        else:
            others += 1
    named, readable = run.names(main)
    functions = collections.Counter((named[s[2]][1], named[s[2]][0]) for s in main)
    owners = collections.Counter(owner_of(named[s[2]][0]) for s in main)
    ms = run.sample_ms / frames         # what one sample comes to a frame
    return {"draws": draws, "windows": len(windows), "first": windows[0][0], "last": windows[-1][1],
            "frames": int(frames), "seconds": seconds, "fps": frames / seconds, "triangles a frame": triangles / frames,
            "main ms a frame": len(main) * ms, "others processor-seconds a frame": others * ms / 1000.0,
            "owners": sorted(((owner, n * ms) for owner, n in owners.items()), key=lambda x: -x[1]),
            "functions": sorted(((readable[name][:NAME_MOST], stage, n * ms) for (name, stage), n in functions.items()),
                                key=lambda x: -x[2])}


def scene_lines(name, scene, top=30):
    """The table of one run's scene."""
    return ["# port/speed: %s, the scene of about %g draw calls a frame" % (name, scene["draws"]), "",
            "%d windows of the run between %g and %g s: %d frames in %g s, %.2f frames a second, %.0f triangles a "
            "frame. The main thread's processor time: %.2f ms a frame; the other sampled threads': %.3f "
            "processor-seconds a frame." % (
                scene["windows"], scene["first"], scene["last"], scene["frames"], scene["seconds"], scene["fps"],
                scene["triangles a frame"], scene["main ms a frame"], scene["others processor-seconds a frame"]), "",
            "## The main thread by owner", ""] + table(
                ["Owner", "Milliseconds a frame"], [(owner, "%.2f" % ms) for owner, ms in scene["owners"]]) + [
            "", "## The main thread's functions (the %d largest)" % top, ""] + table(
                ["Function", "Stage", "Milliseconds a frame"],
                [("`%s`" % name, stage, "%.3f" % ms) for name, stage, ms in scene["functions"][:top]]) + [""]


def slowest(run, count=10, every=10.0):
    """The COUNT slowest places of a run: of its windows of EVERY seconds, those whose frames took the most processor
    time of all sampled threads (which does not go by how many processors the host had free), the dearest first, each
    with the functions it went to."""
    rows = []
    for _, a, b in run_files.slices(run.last_frame, every):
        frames, draws, triangles = run.added(a, b)
        if frames < SLOWEST_FRAMES or b - a < every:
            continue
        samples, ms = run.between(a, b), run.sample_ms / frames
        rows.append({"from": a, "to": b, "frames": frames, "fps": frames / (b - a), "work": len(samples) * ms,
                     "main": sum(1 for s in samples if s[1] == run.main_thread) * ms, "draws": draws / float(frames),
                     "triangles": triangles / float(frames), "samples": samples})
    rows = sorted(rows, key=lambda r: (-r["work"], r["from"]))[:count]
    named, readable = run.names([s for r in rows for s in r["samples"]])
    for r in rows:
        functions = collections.Counter(named[s[2]][1] for s in r.pop("samples"))
        r["functions"] = [(readable[name][:SLOWEST_NAME], n * run.sample_ms / r["frames"])
                          for name, n in functions.most_common(SLOWEST_FUNCTIONS)]
    return rows


def slowest_lines(name, rows):
    return ["# port/speed: %s, its slowest places" % name, ""] + table(
        ["Seconds", "Work a frame, ms", "Main thread, ms", "Frames a second", "Draws a frame", "Triangles a frame",
         "Its largest functions, ms a frame"],
        [("%g-%g" % (r["from"], r["to"]), "%.1f" % r["work"], "%.1f" % r["main"], "%.1f" % r["fps"], "%.0f" % r["draws"],
          "%.0f" % r["triangles"], ", ".join("%s %.1f" % f for f in r["functions"])) for r in rows]) + [""]
