"""Each press of a script with what the game made of it: its read, the screen and the row it came on, and the picture
after it."""
from runner.gamepads import DPAD, dpad_moves
from runner.pictures_drawn import BLACK_PART, frame_at
from runner.run_report import pad_presses, press_button, reads_of_presses, tap_releases
from runner.saves_folders import saves_at
from runner.screens import describe, focus_on_screen, state_at, top_screen
from runner.scripts import expected_row, expected_screen

# own_times needs at least so many presses that have a time on both clocks
OWN_LEAST = 3
# A change can appear in the screen readings just before the runner sees the button count.
READ_LOOKBACK_SECONDS = 0.015
CUTOFF_MARGIN_SECONDS = 0.01

# what a press's row keeps of the picture beside it
FRAME_KEYS = ("number", "second", "lit", "pixels", "colours", "crc")


def own_times(report, rows, made):
    """Converts the runtime's script seconds to the runner's clock and updates the report's run seconds in place.
    Returns True if enough presses have times on both clocks. Otherwise leaves the report unchanged.

    MADE maps each script line to the second when the runner makes the step. Subtract the runtime's script second
    from that second for each matching press. The runtime gets a step no earlier than the runner makes it.
    Some steps reach it at once, so the largest difference gives the offset to add to the runtime's clock.

    The Linux harness records a press when it reads the runtime's line. The Windows harness estimates the
    press time from nearby timestamps. A move can change the row before the line arrives.
    The game's own reads cannot set the clock because the delay
    from a press to its read is what we want to measure."""
    apart = [made[r["line"]] - r["script second"] for r in rows
             if r["line"] in made and r.get("script second") is not None]
    if len(apart) < OWN_LEAST:
        return False
    offset = max(apart)
    for p in report.get("summary", {}).get("gamepad") or []:
        if "line" in p and p.get("script second") is not None:
            p["run second"] = round(p["script second"] + offset, 3)
    return True


def presses_without_report(steps, watch, reads, made, moves):
    """Reconstruct the presses in time order when a run leaves no report. This happens when the guard stops the run.
    MADE maps script lines to the seconds when the runner made the steps. MOVES lists the runner's own taps, each
    in the form [second, button, ...]. If MADE is empty, use the script's times up to the last reading of the run.
    Those count from the game's input start-up, a tenth of a second or so after its start."""
    last = max([watch[-1][0] if watch else 0.0] + [read["second"] for read in reads])
    seconds = made or {s["line"]: s["time"] for s in steps if s["time"] is not None and s["time"] <= last}
    presses = [{"line": s["line"], "run second": seconds[s["line"]], "what": "%s%s %s (%s time)" % (
        "pad %d: " % s["pad"] if s["pad"] != 1 else "", s["words"][0], "tap" if s["action"] == "tap" else "down",
        "runner's" if made else "script"), "note": s["note"], "pad": s["pad"] - 1, "button": s["words"][0]}
               for s in steps if s["action"] in ("press", "tap") and s["words"] and s["line"] in seconds]
    own = [{"line": None, "run second": move[0], "what": "%s tap" % move[1], "button": move[1], "pad": 0}
           for move in moves or ()]
    return sorted(presses + own, key=lambda press: press["run second"])


def released_read(press, releases, made):
    """Recover a tap the runner missed between polls. Its count can disappear on the next gamepad read.
    The runtime's release says that the game has read it by then. None where there is no such release."""
    at = press.get("run second")
    if at is None or not press["what"].endswith(" tap"):
        return None
    # Allow half a second for the harness to log a tap.
    earliest_tap = at - 0.5
    up = next((t for t in releases.get((press["line"], press_button(press)), []) if t >= earliest_tap), None)
    if up is None:
        return None
    # The row can move before the tap is logged, but the tap cannot precede the runner's own press.
    earliest = max(made[press["line"]], earliest_tap) if press["line"] in made else at
    return {"second": up, "most": 1, "top": None, "before": min(earliest, at - READ_LOOKBACK_SECONDS),
            "up": up, "by": "runtime"}


def screen_verdict(expected, screen):
    """Return "yes" or "no" for whether a press came on the screen EXPECTED that its step names.
    SCREEN is the one it came on. Return "-" if the step names no screen or allows any, and "no screen read"
    if SCREEN is None."""
    if expected is None or expected == "any":
        return "-"
    return "no screen read" if screen is None else "yes" if screen == expected else "no"


def row_verdict(expected, row):
    """Return "yes" or "no" according to whether the focused row matches EXPECTED.
    Each pair gives the row number and the number of rows. Ignore a number that the script leaves as None.
    Return "-" if EXPECTED is None and "no row read" if a row is expected but ROW is None."""
    if expected is None:
        return "-"
    return "no row read" if row is None else "yes" if all(e is None or e == r for e, r in zip(expected, row)) else "no"


def press_rows(report, watch, names, steps, reads=(), progress=(), saves=(), line_map=None, known=None, focus=(),
               made=None, moves=None):
    """Return one row for each script press and check its screen and focused row against the script.
    Record the top screen when the press arrives. Use where_it_acted to find the screen and row to check.
    For a read, record its second, frame, screen, highest count of reads down and estimated number of d-pad moves.
    Record the screen before the next press or the end of the run. Keep the numbers from the newest frame
    before that boundary and, with SAVES, the save folder count.

    WATCH and FOCUS give the screen and row readings. READS gives the button readings. PROGRESS gives the
    number of frames presented. KNOWN says whether the runner could read the button counts. By default,
    any observed read establishes this. When KNOWN is true, a press with no read gets "not read" whatever
    screen was on top.
    With --ready, MADE maps script lines to the seconds when the runner makes the steps. MOVES lists the
    runner's extra presses to reach a step's row, each in the form [second, button, ...]."""
    known, made = bool(reads) if known is None else known, made or {}
    notes = {s["line"]: s["note"] for s in steps}
    presses = pad_presses(report, line_map)
    if not presses and not report.get("frames"):
        presses = presses_without_report(steps, watch, reads, made, moves)
    frames = sorted(report.get("frames", []), key=lambda frame: frame["second"])
    # (with no report, the run was read until the newest of the runner's own readings)
    end = (report.get("summary", {}).get("reached", {}).get("seconds")
           or max([watch[-1][0] if watch else 0.0] + [at for at, _ in saves or ()] +
                  [read.get("up") or read["second"] for read in reads]))
    claimed, releases = reads_of_presses(presses, list(reads)), tap_releases(report, line_map)
    rows = []
    for i, press in enumerate(presses):
        if press["line"] is None:
            continue            # the runner's own: it can claim a read, and has no line to judge
        at, note = press.get("run second"), notes.get(press["line"], press.get("note", ""))
        later = next((p.get("run second") for p in presses[i + 1:] if p.get("run second") is not None), None)
        until = end if later is None else later
        before = state_at(watch, at) if at is not None else None
        cutoff = until - CUTOFF_MARGIN_SECONDS
        after = state_at(watch, cutoff)
        # Include the final save count even when it was recorded at the end of the run.
        saves_after = saves_at(saves, cutoff if later is not None else end)
        read, top = claimed[i] or released_read(press, releases, made), top_screen(before[1]) if before else None
        read_on, screen, row = where_it_acted(watch, focus, at, read, top)
        expected, wanted, unread = expected_screen(note), expected_row(note), known and read is None
        frame = next((frame for frame in reversed(frames) if frame["second"] < until), None) if at is not None else None
        rows.append({"line": press["line"], "script second": press.get("script second"), "run second": at,
                     "step": press["what"], "pad": press.get("pad", 0) + 1, "note": note, "expected": expected,
                     "as expected": "not read" if unread else screen_verdict(expected, screen), "top before": top,
                     "screen before": describe(before[1], before[2], names) if before else "not read yet",
                     "top after": top_screen(after[1]) if after else None,
                     "screen after": describe(after[1], after[2], names) if after else "not read yet",
                     "saves after": saves_after,
                     "frame": frame and {key: frame[key] for key in FRAME_KEYS if key in frame},
                     "read": read and press_read(press, read, read_on, progress), "expected row": wanted,
                     "row": row, "row as expected": "-" if unread else row_verdict(wanted, row)})
    return rows


def where_it_acted(watch, focus, at, read, top):
    """Return the screen where the game reads the press, the screen used for the verdict and its focused row.
    Use the last readings before the runner sees the button count. A reading at the same moment can already
    show the screen the press opens. If the read gives no screen, use TOP from the time of the press for
    the verdict. If there is no read, return None for the first screen and look up the focus at AT."""
    moment, read_on = read["before"] if read else at, None
    if read:
        acted_on = state_at(watch, moment)
        read_on = top_screen(acted_on[1]) if acted_on else read.get("top")
    screen = read_on if read_on is not None else top
    focused = state_at(focus, moment) if moment is not None else None
    return read_on, screen, focus_on_screen(focused, screen)


def press_read(press, read, read_on, progress):
    """The game's read of a press as the table has it."""
    out = {"second": read["second"], "frame": frame_at(progress, read["second"]), "on": read_on, "top": read.get("top"),
           "most": read["most"], "moves": dpad_moves(read["most"]) if press_button(press) in DPAD else 1,
           "up": read.get("up")}
    return dict(out, by=read["by"]) if read.get("by") else out


def press_read_times(rows):
    """Return each press's read time in run seconds, keeping None for a missing read."""
    return [r["read"]["second"] if r.get("read") else None for r in rows]


def answers(rows, turns, pictures):
    """Record when the game read each press, when the screen or focus changed and when its picture appeared.
    TURNS lists screen and focus changes in time order. PICTURES holds (second, frame number) pairs.
    Look for a change from just before the read until the next read. Skip the frame already underway
    when the change appears. Leave the answer as None if the read, the change or a later frame is missing."""
    reads = press_read_times(rows)
    for i, r in enumerate(rows):
        r["answer"] = None
        if reads[i] is None:
            continue
        until = next((x for x in reads[i + 1:] if x is not None), float("inf"))
        turn = next((t for t in turns if reads[i] - READ_LOOKBACK_SECONDS < t < until), None)
        if turn is not None:
            # (the next picture was already begun when the change was seen: the one after it is the first made after)
            newest = max((number for at, number in pictures if at <= turn), default=0)
            first = next((at for at, number in pictures if at > turn and number > newest + 1), None)
            if first is not None:
                r["answer"] = [round(reads[i], 3), round(turn, 3), round(first, 3)]


def answer_lines(rows):
    """The presses' times to their pictures in words, the slowest first."""
    timed = sorted(((r["answer"][2] - r["run second"], r) for r in rows if r.get("answer") and r.get("run second")),
                   key=lambda x: -x[0])
    if not timed:
        return []
    out = ["press to picture: %d presses, median %.2f s, longest %.2f s" % (
        len(timed), timed[len(timed) // 2][0], timed[0][0])]
    for whole, r in timed[:5]:
        read, turn, picture = r["answer"]
        out.append("  %.2f s: %.2f to the game's read, %.2f to the change, %.2f to its picture; line %s, %s" % (
            whole, read - r["run second"], turn - read, picture - turn, r["line"], r["note"]))
    return out


def own_pictures(rows):
    """Counts presses with a picture of their own and presses with any picture, in that order.
    A press has its own picture if one was kept at or after the game's read (or the press if no read was seen)
    and before the next press or the end of the run. Otherwise the picture may predate the press."""
    seen = [r for r in rows if r.get("frame") and (r.get("read") or r["run second"] is not None)]
    return [sum(r["frame"]["second"] >= (r["read"]["second"] if r.get("read") else r["run second"]) for r in seen),
            len(seen)]


def read_words(read, names):
    if not read:
        return "not read by the game"
    text = "read at %.1f s" % read["second"]
    if read.get("by") == "runtime":
        text = ("read by %.1f s (the runtime's release of the tap; the runner's poll missed its one frame's "
                "count)" % read["second"])
    if read.get("frame") is not None:
        text += " (frame %d)" % read["frame"]
    if read.get("on") is not None:
        text += " on %s (0x%x)" % (names.get(read["on"], "screen"), read["on"])
    if read.get("top") is not None and read["top"] != read.get("on"):
        text += ", then %s (0x%x) on top" % (names.get(read["top"], "screen"), read["top"])
    text += ", counted down %d frame%s" % (read["most"], "" if read["most"] == 1 else "s")
    if read.get("moves") is not None and read["moves"] != 1:
        text += ", MOVED %d TIMES" % read["moves"]
    return text


def black_presses(presses):
    """Return the presses that leave a black picture.
    A level fades in from black, so the picture before its first step can still show the fade.
    If a press clears the last screen and leaves a black picture, excuse it only when the next press
    has a picture that is not black."""
    def is_black(r):
        frame = r.get("frame") or {}
        return frame.get("lit", 0) * BLACK_PART < frame.get("pixels", 0)
    out = []
    for i, r in enumerate(presses):
        began = r.get("top before") is not None and r.get("top after") is None
        after = presses[i + 1] if began and i + 1 < len(presses) else {}
        if is_black(r) and (not after.get("frame") or is_black(after)):
            out.append(r)
    return out
