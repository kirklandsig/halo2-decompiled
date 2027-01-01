"""port/winplay/title_times.py: record estimated title times and choose a delay for --script-delay auto.

Use the slowest of the most recent starts with the same graphics backend and file trace setting.
With data and a script, allow time between the estimated title screen and the first press or down action."""

import math
import os
import time

TITLE_TIMES_NAME = "title-times.tsv"
TITLE_TIMES_HEAD = ("when (UTC)", "run", "library", "graphics", "file trace", "title second", "frame",
                    "first press began (run second)", "script delay", "load (1 min)")
GRAPHICS_COLUMN = TITLE_TIMES_HEAD.index("graphics")
TRACE_COLUMN = TITLE_TIMES_HEAD.index("file trace")
TITLE_COLUMN = TITLE_TIMES_HEAD.index("title second")
TITLE_MARGIN = 5.0              # default minimum seconds from the estimated title time to the first press
TITLE_SAMPLE = 12               # number of recent matching measurements to use
TITLE_FALLBACK = 21.4           # seconds to the title screen on a busy machine, used when no measurements match


def trace_word(trace):
    """The file trace's setting as the table has it."""
    return "on" if trace else "off"


def first_press(steps):
    """Return the earliest script time of a press or down action, or None if there is neither.
    Their times must be known and on the same clock."""
    return min((s["time"] for s in steps if s["action"] in ("press", "down")), default=None)


def read_title_times(path, graphics, trace):
    """The newest title times measured with these graphics and this setting of the file trace, in seconds."""
    got = []
    try:
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    except OSError:
        return got
    trace_setting = trace_word(trace)
    for cells in rows:
        if len(cells) <= TITLE_COLUMN or cells[GRAPHICS_COLUMN] != graphics or cells[TRACE_COLUMN] != trace_setting:
            continue
        try:
            got.append(float(cells[TITLE_COLUMN]))
        except ValueError:
            pass
    return got[-TITLE_SAMPLE:]


def note_title_time(path, name, library, graphics, trace, title, began, delay):
    """Appends the run's title screen time to the table in a single write so concurrent runs keep their rows separate.
    TITLE is a pad_notes.TitleFrame. BEGAN is the first press's run second, or None. DELAY is the script delay in
    seconds."""
    try:
        load = "%.1f" % os.getloadavg()[0]
    except OSError:
        load = "?"
    row = (time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), name, library, graphics, trace_word(trace),
           "%.1f" % title.second, "%d" % title.number, "-" if began is None else "%.1f" % began, "%g" % delay, load)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    head = "" if os.path.exists(path) else "\t".join(TITLE_TIMES_HEAD) + "\n"
    fd = os.open(path, os.O_WRONLY | os.O_APPEND | os.O_CREAT, 0o644)
    try:
        os.write(fd, (head + "\t".join(row) + "\n").encode())
    finally:
        os.close(fd)


def auto_delay(first, measured, margin=TITLE_MARGIN):
    """Return the script delay in seconds and an explanation.
    FIRST is the script second of the first press or down action, or None for neither, giving zero delay.
    MEASURED lists title times in seconds. Allow at least MARGIN seconds after the slowest of them, or after
    TITLE_FALLBACK if the list is empty. Round the delay up to whole seconds and never move the script earlier.
    Raise ValueError if the gap between the required and scripted press times is not finite."""
    if first is None:
        return 0.0, "auto: the script has no button step"
    latest = max(measured) if measured else TITLE_FALLBACK
    why = "auto: the title's first frame came at %.1f to %.1f s in the %d runs measured last here" % (
        min(measured), latest, len(measured)) if measured else \
        "auto: no title time measured here yet, so %.1f s is taken" % latest
    gap = latest + margin - first
    if not math.isfinite(gap):
        # Keep the same rounding error for infinite gaps and NaN.
        raise ValueError("cannot convert float NaN to integer")
    delay = float(max(0, math.ceil(gap)))
    return delay, why + "; the first press, at script second %g, begins %.1f s after that" % (first, delay + first - latest)
