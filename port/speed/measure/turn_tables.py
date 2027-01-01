"""Compare the cost per frame of different drawing configurations.
Each configuration is a form. Each turn measures one form between two frame readings.
This file sets the turn order and builds the comparison tables."""
import math

from measure.scenes import in_scene
from measure.text_table import table

# compare_forms.py writes these row keys directly to turns.json.
FRACTION_SAVED, SAVING_ERROR, MAX_FPS = "less", "less_error", "most"


def order_of(count, rounds):
    """Return each form's index once per round, reversing the order on alternate rounds (0 1 2, 2 1 0, ...)."""
    out = []
    for number in range(rounds):
        out += range(count) if number % 2 == 0 else reversed(range(count))
    return out


def turn_of(form, number, a, b):
    """Measure one turn between two FrameEnd readings. Work is CPU ms per frame and got is average processors used
    by the threads counted (the main thread alone with --main).
    The 32-bit frame and draw counters can wrap."""
    frames, seconds = float(max(1, (b.frames - a.frames) & 0xffffffff)), b.second - a.second
    return {"form": form, "round": number, "at": a.second,
            "work": 1000 * (b.work - a.work) / frames, "fps": frames / seconds,
            "got": (b.work - a.work) / seconds, "draws": ((b.draws - a.draws) & 0xffffffff) / frames}


def in_window(turns, window):
    """The turns of a window (scenes.Window): those begun in its seconds, or those of the rounds whose every turn drew
    the scene."""
    if window.draws is None:
        return [t for t in turns if window.start <= t["at"] < window.end]
    others = set(t["round"] for t in turns if not in_scene(t["draws"], window.draws))
    return [t for t in turns if t["round"] not in others]


def mean_error(values):
    """Return (mean, standard error). The mean needs one value and the error needs two. Otherwise each is None."""
    if not values:
        return None, None
    mean = sum(values) / len(values)
    if len(values) < 2:
        return mean, None
    return mean, math.sqrt(sum((v - mean) ** 2 for v in values) / (len(values) - 1) / len(values))


def summarize(names, turns, processors=None):
    """Return one row of averages per form. Compare each other form's work with form zero in the same round,
    then average the fractional savings. Skip comparisons where form zero's work is missing or zero.
    With PROCESSORS, estimate the frame rate at full processor use."""
    first = {t["round"]: t["work"] for t in turns if t["form"] == 0}
    rows = []
    for number, name in enumerate(names):
        mine = [t for t in turns if t["form"] == number]
        work, error = mean_error([t["work"] for t in mine])
        savings = [1.0 - t["work"] / first[t["round"]] for t in mine if number and first.get(t["round"])]
        fraction_saved, saving_error = mean_error(savings)
        max_fps = 1000.0 * processors / work if processors and work else None
        rows.append({"form": name, "turns": len(mine), "work": work, "error": error,
                     FRACTION_SAVED: fraction_saved, SAVING_ERROR: saving_error,
                     "fps": mean_error([t["fps"] for t in mine])[0], "got": mean_error([t["got"] for t in mine])[0],
                     "draws": mean_error([t["draws"] for t in mine])[0],
                     MAX_FPS: max_fps})
    return rows


# Each column: its heading, the row's key, the number format, and the factor that the value is multiplied by.
COLUMNS = (("Work a frame, ms of processor time", "work", "%.1f", 1), ("Standard error", "error", "%.1f", 1),
           ("Less than the first by", FRACTION_SAVED, "%.1f%%", 100), ("Standard error", SAVING_ERROR, "%.1f", 100),
           ("Frames a second", "fps", "%.1f", 1), ("Processors got", "got", "%.2f", 1),
           ("At most, with all of them", MAX_FPS, "%.1f", 1), ("Draws a frame", "draws", "%.0f", 1))


def turns_table(rows):
    return "\n".join(table(["Form", "Turns"] + [head for head, _, _, _ in COLUMNS], [
        [r["form"], "%d" % r["turns"]] +
        ["-" if r[key] is None else form % (times * r[key]) for _, key, form, times in COLUMNS]
        for r in rows]))
