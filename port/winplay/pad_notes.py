"""Match scripted gamepad presses to frames to tell which presses the game could see.

The game reads the pad once per frame. A press between frames is lost.
The title screen accepts the first press from the frame before the menu map loads.
Look for the loading pause in the frame notes [(run second, frame number)]."""

import collections
import os
import re

# the runtime's line of a step; the brackets after the line's number may say more
PAD_LINE = "port runtime: gamepad script: "
PAD_STEP_RE = re.compile(r"^port runtime: gamepad script: ([\d.]+) s \(line (\d+)(?:, [^)]*)?\): (.*)$")
PAD_CLOCK_SPAN = 300.0          # seconds to each side of a step whose notes tell where the runtime's clock began
MENU_MARGIN_SECONDS = 10        # include frame gaps this far before and after the menu presses
PRESS_SLACK = 0.25              # seconds allowed for a frame note to arrive after the button is released
# Identify the title pause by its minimum duration, maximum frame advance and earliest starting frame.
TITLE_PAUSE, TITLE_PAUSE_FRAMES, TITLE_AFTER_FRAME = 2.5, 3, 20

ClockPair = collections.namedtuple("ClockPair", "second offset")  # runtime time and how far the harness clock is ahead
PadStep = collections.namedtuple("PadStep", "second script_second line what")


def timed_steps(lines):
    """Map each step's log index to its estimated harness time, runtime time, script line and action.

    Subtract the runtime timestamp from the time the harness reads the note. The smallest difference
    nearby gives the clock offset with the least reading delay. Estimate it locally because the clocks drift."""
    steps = []
    for k, (when, text) in enumerate(lines):
        match = PAD_STEP_RE.match(text)
        if match:
            steps.append((k, when, float(match.group(1)), int(match.group(2)), match.group(3)))
    # Keep the pairs in increasing order of offset. The first is the minimum.
    got, soonest, upto = {}, collections.deque(), 0      # (soonest: ClockPairs)
    for k, _, own, line, what in steps:
        while upto < len(steps):
            _, when, second, _, _ = steps[upto]
            if second > own + PAD_CLOCK_SPAN:
                break
            while soonest and soonest[-1].offset >= when - second:
                soonest.pop()
            soonest.append(ClockPair(second, when - second))
            upto += 1
        while soonest[0].second < own - PAD_CLOCK_SPAN:
            soonest.popleft()
        got[k] = PadStep(soonest[0].offset + own, own, line, what)
    return got


def pad_seconds(lines):
    """Map each step's index in LINES [(time, text)] to its estimated time on the harness clock."""
    return {k: step.second for k, step in timed_steps(lines).items()}


# ---- the presses

def paired(steps):
    """Return the first pad's presses as [(second down, second up or None, script line)].
    Each input step is (run second, script line, what). Match each up with the most recent down
    of the same button. Skip taps and entries that start with a pad number."""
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
    return paired((step.second - origin, step.line, step.what) for step in timed_steps(lines).values())


def presses_of_steps(steps):
    """A finished run's presses, from its summary's gamepad steps."""
    return paired([(p["run second"], p["line"], p["what"]) for p in steps if "line" in p])


def first_script_presses(pressed, then, script_lines):
    """Keep only menu presses, excluding the second script and actions added while following the file.
    A missing line count leaves the upper bound open. A count of zero leaves no menu presses."""
    first = (then or {}).get("first_line")
    return [p for p in pressed if (first is None or p[2] < first) and (script_lines is None or p[2] <= script_lines)]


def first_down(lines, origin):
    """The run second at which the first button went down, or None."""
    return next((down for down, _, _ in presses(lines, origin)), None)


def second_down(pressed):
    """The run second at which the second of the PRESSED went down, or None."""
    return pressed[1][0] if len(pressed) > 1 else None


# ---- what the game can have taken

# the title screen's first frame: its run second, its number, and the second of the frame before the pause that ends with it
TitleFrame = collections.namedtuple("TitleFrame", "second number ready")


def title_frame(progress, before=None):
    """Estimates the title screen's first frame from the loading pause in the frame notes.
    Returns a TitleFrame, or None if no pause qualifies.
    If given, BEFORE is the time of the second button press. The pause must start before it but may end later."""
    for (a, first), (b, last) in zip(progress, progress[1:]):
        if before is not None and a >= before:
            return None
        if first >= TITLE_AFTER_FRAME and last - first <= TITLE_PAUSE_FRAMES and b - a >= TITLE_PAUSE:
            return TitleFrame(b, last, a)
    return None


def frames_while_down(progress, down, up):
    """The seconds of the frame notes while a button was down, allowing PRESS_SLACK after release."""
    return [second for second, _ in progress if down < second <= up + PRESS_SLACK]


def lost_reason(seen, title):
    """Explain a missed press or return None. The game takes a press at the first frame while the button is down."""
    if not seen:
        return "no frame was drawn while it was down"
    if seen[0] < title.ready:
        return "it went down before the title screen was ready, and the game takes a press as it goes down"
    return None


def first_press_lost(progress, down, up, title):
    """Why the title screen cannot have taken the first press, or None when it can have."""
    return lost_reason(frames_while_down(progress, down, up), title)


def note_presses(summary, progress, pressed, title):
    """What the frame notes say of the title screen and of each press, put into a run's summary. TITLE: what title_frame()
    gave, None for a run without data."""
    for key in ("title", "presses", "menu frame seconds"):
        summary.pop(key, None)
    began, *_ = pressed[0] if pressed else (None,)
    if title:
        summary["title"] = {"second": title.second, "frame": title.number, "ready": title.ready, "first press began": began,
                            "after the title": None if began is None else began - title.second}
    if not progress:
        return
    counted = summary["presses"] = []
    for i, (down, up, line) in enumerate(pressed):
        if up is None:
            continue
        seen, first = frames_while_down(progress, down, up), title and i == 0
        told = {"frames while down": sum(1 for s in seen if not first or s >= title.ready)}
        if first:
            told["lost"] = summary["title"]["lost"] = lost_reason(seen, title)
        counted.append(dict({"line": line, "down": down, "up": up}, **told))
        for p in summary.get("gamepad") or []:
            if p.get("line") == line and abs(p.get("run second", -1) - down) < 1e-6:
                p.update(told)
    if counted:
        start = counted[0]["down"] - MENU_MARGIN_SECONDS
        end = counted[-1]["up"] + MENU_MARGIN_SECONDS
        span = [s for s, _ in progress if start <= s <= end]
        summary["menu frame seconds"] = max((b - a for a, b in zip(span, span[1:])), default=None)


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
