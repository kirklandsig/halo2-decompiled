"""port/winplay/title_times.py: how much later a script's presses come for this machine (--script-delay auto).

Each run with data notes in a table when its title screen came. The first press is set some seconds after the latest of the
times that this machine's last runs with the same graphics gave."""

import os
import time

TITLE_TIMES_NAME = "title-times.tsv"
TITLE_TIMES_HEAD = ("when (UTC)", "run", "library", "graphics", "file trace", "title second", "frame",
                    "first press began (run second)", "script delay", "load (1 min)")
TITLE_MARGIN = 5.0              # the first press begins this long after the latest title time measured,
TITLE_SAMPLE = 12               # of the newest so many
TITLE_FALLBACK = 21.4           # with none measured: the latest one of a busy machine


def first_press(steps):
    """The script second at which a script's first button goes down, or None."""
    return min((s["time"] for s in steps if s["action"] in ("press", "down")), default=None)


def read_title_times(path, graphics, trace):
    """The newest title times measured with these graphics and this setting of the file trace, in seconds."""
    got = []
    try:
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    except OSError:
        return got
    for cells in rows:
        if len(cells) >= 6 and cells[3:5] == [graphics, "on" if trace else "off"]:
            try:
                got.append(float(cells[5]))
            except ValueError:
                pass
    return got[-TITLE_SAMPLE:]


def note_title_time(path, name, library, graphics, trace, title, began, delay):
    """One run's title time added to the table, in one write, so that runs side by side do not mix theirs."""
    try:
        load = "%.1f" % os.getloadavg()[0]
    except OSError:
        load = "?"
    row = (time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), name, library, graphics, "on" if trace else "off",
           "%.1f" % title[0], "%d" % title[1], "-" if began is None else "%.1f" % began, "%g" % delay, load)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    head = "" if os.path.exists(path) else "\t".join(TITLE_TIMES_HEAD) + "\n"
    fd = os.open(path, os.O_WRONLY | os.O_APPEND | os.O_CREAT, 0o644)
    try:
        os.write(fd, (head + "\t".join(row) + "\n").encode())
    finally:
        os.close(fd)


def auto_delay(first, measured, margin=TITLE_MARGIN):
    """(the whole seconds every step of the script goes later, why), so that its first press, at script second FIRST, begins
    MARGIN seconds after the latest title time. Never earlier than the script's own times."""
    if first is None:
        return 0.0, "auto: the script has no button step"
    latest = max(measured) if measured else TITLE_FALLBACK
    why = "auto: the title's first frame came at %.1f to %.1f s in the %d runs measured last here" % (
        min(measured), latest, len(measured)) if measured else \
        "auto: no title time measured here yet, so %.1f s is taken" % latest
    return float(max(0, -int(-(latest + margin - first) // 1))), \
        why + "; the first press, at script second %g, begins %g s after that" % (first, margin)
