"""Forms of the drawing in turns: their order, and what the turns say of each. compare_forms.py's tables."""
import math

from measure.scenes import in_scene
from measure.text_table import table


def order_of(count, rounds):
    """The forms' numbers turn by turn: each round every form once, every other round the other way round (0 1 2,
    2 1 0, ...)."""
    out = []
    for number in range(rounds):
        out += range(count) if number % 2 == 0 else reversed(range(count))
    return out


def turn_of(form, number, a, b):
    """A form's turn of round NUMBER, from two frames' ends (compare_forms.FrameEnd). The program's counts have 32 bits
    and may come round."""
    frames, seconds = float(max(1, (b.frames - a.frames) & 0xffffffff)), b.second - a.second
    return {"form": form, "round": number, "at": a.second, "work": 1000 * (b.work - a.work) / frames, "fps": frames / seconds,
            "got": (b.work - a.work) / seconds, "draws": ((b.draws - a.draws) & 0xffffffff) / frames}


def in_window(turns, window):
    """The turns of a window (scenes.Window): those begun in its seconds, or those of the rounds whose every turn drew
    the scene."""
    if window.draws is None:
        return [t for t in turns if window.start <= t["at"] < window.end]
    others = set(t["round"] for t in turns if not in_scene(t["draws"], window.draws))
    return [t for t in turns if t["round"] not in others]


def mean_error(values):
    """(mean, its standard error); None for what so few values do not give."""
    if not values:
        return None, None
    mean = sum(values) / len(values)
    if len(values) < 2:
        return mean, None
    return mean, math.sqrt(sum((v - mean) ** 2 for v in values) / (len(values) - 1) / len(values))


def summarise(names, turns, processors=None):
    """A row for each form of NAMES: the means over its turns, the frames a second its work leaves room for on
    PROCESSORS at most, and by what share its work is less than the first form's in the same round."""
    first = {t["round"]: t["work"] for t in turns if t["form"] == 0}
    rows = []
    for number, name in enumerate(names):
        mine = [t for t in turns if t["form"] == number]
        work, error = mean_error([t["work"] for t in mine])
        less, less_error = mean_error([1.0 - t["work"] / first[t["round"]] for t in mine if first.get(t["round"])]
                                      if number else [])
        rows.append({"form": name, "turns": len(mine), "work": work, "error": error, "less": less, "less_error": less_error,
                     "fps": mean_error([t["fps"] for t in mine])[0], "got": mean_error([t["got"] for t in mine])[0],
                     "draws": mean_error([t["draws"] for t in mine])[0],
                     "most": 1000.0 * processors / work if processors and work else None})
    return rows


COLUMNS = (("Work a frame, ms of processor time", "work", "%.1f", 1), ("Standard error", "error", "%.1f", 1),
           ("Less than the first by", "less", "%.1f%%", 100), ("Standard error", "less_error", "%.1f", 100),
           ("Frames a second", "fps", "%.1f", 1), ("Processors got", "got", "%.2f", 1),
           ("At most, with all of them", "most", "%.1f", 1), ("Draws a frame", "draws", "%.0f", 1))


def turns_table(rows):
    return "\n".join(table(["Form", "Turns"] + [head for head, _, _, _ in COLUMNS], [
        [r["form"], "%d" % r["turns"]] + ["-" if r[key] is None else form % (times * r[key]) for _, key, form, times in COLUMNS]
        for r in rows]))
