"""port/winplay/run_summary.py: what a finished run reached and where it stopped, from its output and frame progress.

The report's numbers come from here: the gamepad's steps with the run second of each, what the port's layers said, the
program's threads (--new-threads) and the kept frames."""

import os
import re

from winplay.faults import find_stop
from winplay.frame_compare import pixels_changed, values_far
from winplay.pad_notes import PAD_LINE, timed_steps
from winplay.paths import ROOT, tidy

SAID_RE = re.compile(r"^(port [a-z]+|graphics|sound|online|window): ")   # prefixes of the port's log lines
SAID_KEPT, SAID_LONG = 60, 300  # maximum port log lines in the report and characters per line
THREAD_LINE_RE = re.compile(r"^port windows: (new|ended) thread 0x([0-9a-f]{8})( \(the main thread\))?"
                            r"(?:; stack 0x([0-9a-f]{8}) to 0x([0-9a-f]{8}))?\s*$")
THREAD_ROWS_KEPT = 80
LOADER_MISSING_TEXT = "Physics library start-up values were not found"     # no message on success


def kept_frames(play, kept):
    """Return the measurements for each readable frame and compare it with the previous readable frame."""
    frames, before = [], None
    for number, second, path, why in kept:
        try:
            counts, rows = play.picture_counts(path), play.bmp_pixels(path)[2]
        except (OSError, ValueError):
            continue
        counts.update({"number": number, "second": second, "file": os.path.relpath(path, ROOT), "why": why,
                       "changed": pixels_changed(rows, before) if before is not None else None,
                       "far": values_far(rows, before) if before is not None else None})
        before = rows
        frames.append(counts)
    return frames


def output(run_dir, name):
    """One of the run's output files as text."""
    try:
        with open(os.path.join(run_dir, name), errors="replace") as f:
            return f.read().replace("\r", "")
    except OSError:
        return ""


def thread_summary(lines):
    """Summarize thread starts and exits from (run second, line) pairs.
    Count all events, peak and remaining threads, and stack sizes in KB. Keep the first THREAD_ROWS_KEPT
    events as [second, event, thread ID, is main, stack low, stack top]."""
    got = {"rows": [], "new": 0, "ended": 0, "most at once": 0, "main": None, "running": [], "stacks": {}}
    running = got["running"]
    for second, line in lines:
        m = THREAD_LINE_RE.match(line.strip())
        if not m:
            continue
        kind, thread, main_mark, low, top = m.groups()
        main = bool(main_mark)
        thread = "0x" + thread
        if low:
            low, top = "0x" + low, "0x" + top
        if len(got["rows"]) < THREAD_ROWS_KEPT:
            got["rows"].append([None if second is None else round(second, 1), kind, thread, main, low, top])
        got[kind] += 1
        if kind == "ended":
            if thread in running:
                running.remove(thread)
            continue
        got["main"] = thread if main else got["main"]
        if thread not in running:
            running.append(thread)
        got["most at once"] = max(got["most at once"], len(running))
        if low:
            size = "%d" % ((int(top, 16) - int(low, 16)) // 1024)
            got["stacks"][size] = got["stacks"].get(size, 0) + 1
    return got


def summarize(run_dir, settings, places, letters, script_steps, status, harness_stop, reader_lines, started,
              launched, progress, code=None, record=None):
    """Build the report summary from the run's output, exit status and frame progress.
    letters is port/play's MapLetters, which puts a letter in the place of each map's name. places names
    addresses by the image's map. harness_stop is the harness's reason for ending the run, or None.
    code and record are the image's code and the host's fault record for find_stop(), or None.
    reader_lines holds (time, text) pairs from stderr, including the runtime's gamepad notes.
    Run seconds start when the harness reads the call to main (started), or at process launch
    (launched) if that line never arrives. progress holds (run second, frame number) pairs."""
    outs, errs = output(run_dir, "stdout.txt"), output(run_dir, "stderr.txt")
    origin, notes = started or launched, dict((s["line"], s["note"]) for s in script_steps)
    pad, said, steps = [], [], timed_steps(reader_lines)

    def told(second, line):
        said.append({"run second": second, "text": letters.text(tidy(line))[:SAID_LONG]})

    # A step can take effect before the harness reads its log line. Keep both times.
    for k, (when, line) in enumerate(reader_lines):
        step = steps.get(k)
        if step:
            pad.append({"script second": step.script_second, "line": step.line, "what": step.what,
                        "run second": step.second - origin, "read second": when - origin,
                        "note": notes.get(step.line, "")})
        elif line.startswith(PAD_LINE):
            pad.append({"what": letters.text(tidy(line[len(PAD_LINE):]))})
        elif SAID_RE.match(line) and not line.startswith("port windows: crash:") and not THREAD_LINE_RE.match(line):
            told(when - origin, line)

    # Standard output has no timestamps.
    stdout_lines = outs.splitlines()
    for line in stdout_lines:
        if SAID_RE.match(line):
            told(None, line)
    changed_at, frames = progress[-1] if progress else (None, 0)
    got = {"stop": find_stop(status, outs, errs, places, settings["seconds"], harness_stop, code, record),
           "reached": {"frames": frames, "frames_last_changed": changed_at,
                       "seconds": (reader_lines[-1][0] - origin) if reader_lines else 0.0,
                       "start-up seconds": (started - launched) if started else None},
           "gamepad": pad, "said": said[:SAID_KEPT],
           "start-up values": "not found" if LOADER_MISSING_TEXT in errs + outs else
           "asked for" if settings.get("xbe") else "not asked for",
           "output": {"standard output lines": len(stdout_lines), "standard error lines": len(errs.splitlines())}}
    threads = thread_summary([(when - origin, line) for when, line in reader_lines])
    if threads["rows"]:
        got["threads"] = threads
    return got
