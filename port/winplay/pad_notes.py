"""port/winplay/pad_notes.py: when each step of the scripted gamepad was made, and whether the game can have taken a press.

The runtime writes a line as it makes a step, with the step's own second. The game reads the gamepad once a frame, so a press
that no frame was drawn during is lost, and the title screen takes the first press only once it is ready: from the frame
before the pause in which the menus' map loads. The frame notes [(run second, frame number)] say when that was."""

import os
import re

# the runtime's line of a step; the brackets after the line's number may say more
PAD_LINE = "port runtime: gamepad script: "
PAD_STEP_RE = re.compile(r"^port runtime: gamepad script: ([\d.]+) s \(line (\d+)(?:, [^)]*)?\): (.*)$")
PAD_CLOCK_SPAN = 300.0          # seconds to each side of a step whose notes tell where the runtime's clock began
PRESS_SLACK = 0.25              # a frame noted this long after a button went up was drawn while it was down
# the title's first frame comes after a pause this long or longer, across which at most so many frames are drawn, once the
# start's first frames are through
TITLE_PAUSE, TITLE_PAUSE_FRAMES, TITLE_AFTER_FRAME = 2.5, 3, 20


def pad_seconds(lines):
    """When each step was made, on the harness's clock: {the number of its note among LINES [(time, text)]: time}. A note is
    read some time after its step. The one read soonest, of those near the step, tells where the runtime's clock began, and
    the step's own second is counted from there; not one start for a whole run, for the two clocks drift apart."""
    steps = [(k, when, float(m.group(1))) for k, when, m in (
        (k, when, PAD_STEP_RE.match(text)) for k, (when, text) in enumerate(lines)) if m]
    got, soonest, upto = {}, [], 0          # (soonest: the window's candidates, their starts rising)
    for k, _, own in steps:
        while upto < len(steps) and steps[upto][2] <= own + PAD_CLOCK_SPAN:
            start = steps[upto][1] - steps[upto][2]
            while soonest and soonest[-1][1] >= start:
                soonest.pop()
            soonest.append((steps[upto][2], start))
            upto += 1
        while soonest[0][0] < own - PAD_CLOCK_SPAN:
            soonest.pop(0)
        got[k] = soonest[0][1] + own
    return got


# ---- the presses

def paired(steps):
    """The presses among the steps [(run second, script line, what)]: [(second down, second up or None, script line)], a
    button's down with the next up of the same button."""
    got, held = [], {}
    for second, line, what in steps:
        words = what.split()
        if words[1:2] == ["down"]:
            held[words[0]] = len(got)
            got.append([second, None, line])
        elif words[1:2] == ["up"] and words[0] in held:
            got[held.pop(words[0])][1] = second
    return [tuple(g) for g in got]


def presses(lines, origin):
    """The presses so far, from the run's lines [(time, text)]; ORIGIN: the time of the run's second 0."""
    made, steps = pad_seconds(lines), []
    for k, second in made.items():
        m = PAD_STEP_RE.match(lines[k][1])
        steps.append((second - origin, int(m.group(2)), m.group(3)))
    return paired(steps)


def presses_of_steps(steps):
    """A finished run's presses, from its summary's gamepad steps."""
    return paired([(p["run second"], p["line"], p["what"]) for p in steps if "line" in p])


def first_down(lines, origin):
    """The run second at which the first button went down, or None."""
    return next((down for down, _, _ in presses(lines, origin)), None)


def second_down(pressed):
    """The run second at which the second of the PRESSED went down, or None."""
    return pressed[1][0] if len(pressed) > 1 else None


# ---- what the game can have taken

def title_frame(progress, before=None):
    """The title screen's first frame: (run second, frame number, the second of the note before the pause), or None when the
    frame notes show no such pause. BEFORE: when the second press went down; the menus took that one, so a later pause is not
    the title screen's."""
    for (a, first), (b, last) in zip(progress, progress[1:]):
        if before is not None and a >= before:
            return None
        if first >= TITLE_AFTER_FRAME and last - first <= TITLE_PAUSE_FRAMES and b - a >= TITLE_PAUSE:
            return b, last, a
    return None


def frames_while_down(progress, down, up):
    """The seconds of the frames drawn while a button was down."""
    return [second for second, _ in progress if down < second <= up + PRESS_SLACK]


def first_press_lost(progress, down, up, title):
    """Why the title screen cannot have taken the first press, or None when it can have. The game takes a press as it goes
    down, at the first frame drawn while the button is down."""
    seen = frames_while_down(progress, down, up)
    if not seen:
        return "no frame was drawn while it was down"
    if seen[0] < title[2]:
        return "it went down before the title screen was ready, and the game takes a press as it goes down"
    return None


def note_presses(summary, progress, pressed, title):
    """What the frame notes say of the title screen and of each press, put into a run's summary. TITLE: what title_frame()
    gave, None for a run without data."""
    for key in ("title", "presses", "menu frame seconds"):
        summary.pop(key, None)
    began = pressed[0][0] if pressed else None
    if title:
        summary["title"] = {"second": title[0], "frame": title[1], "ready": title[2], "first press began": began,
                            "after the title": None if began is None else began - title[0]}
    if not progress:
        return
    counted = summary["presses"] = []
    for i, (down, up, line) in enumerate(pressed):
        if up is None:
            continue
        seen, first = frames_while_down(progress, down, up), title and i == 0
        told = {"frames while down": sum(1 for s in seen if not first or s >= title[2])}
        if first:
            told["lost"] = summary["title"]["lost"] = first_press_lost(progress, down, up, title)
        counted.append(dict({"line": line, "down": down, "up": up}, **told))
        for p in summary.get("gamepad") or []:
            if p.get("line") == line and abs(p.get("run second", -1) - down) < 1e-6:
                p.update(told)
    if counted:
        # (the longest wait for a frame from the first press to the last)
        span = [s for s, _ in progress if counted[0]["down"] - 10 <= s <= counted[-1]["up"] + 10]
        summary["menu frame seconds"] = max([b - a for a, b in zip(span, span[1:])], default=None)


def read_progress(run_dir):
    """A finished run's frame notes, from its folder."""
    got = []
    try:
        with open(os.path.join(run_dir, "progress.tsv")) as f:
            for line in f.read().splitlines()[1:]:
                second, number = line.split("\t")[:2]
                got.append((float(second), int(number)))
    except (OSError, ValueError):
        pass
    return got
