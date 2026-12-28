"""Read a run's logs and reports for demo.py.
Start with print_frames to inspect saved logs. For a new run,
demo_run.report_run calls run_logs and run_reports to find the files.

The summaries cover window and sound messages, stretches of black,
repeated or changing pictures, and the reason the run ended.
HALO2_PORT_WINDOW_COUNTS sets the sampling interval in frames."""

from collections import namedtuple
import pathlib
import re
import signal
import sys

# how the run ended, among the notes in the first line of the link's run.txt. The second one is what is kept of a note
# that goes on with where the game was
RUN_END_RE = re.compile(r"^the run (?:stopped|ended|was interrupted|was still going)\b")
# a time limit's or an interrupt's note goes on with where the game was at
# that moment ("...: at the time limit it was in ...") or with "(stopped;
# run.log)": the words before that are kept
RUN_STILL_RE = re.compile(r"^the run was (?:still going|interrupted \(Ctrl\+C\)) after [\d.]+ s")
RUN_FAULT_RE = re.compile(r"^the run stopped at signal %d\b" % signal.SIGSEGV)
# the same in rows of its own: "ended" with its kind and its words, and "end", how the game went after a time limit or
# Ctrl+C
ENDED_ROW, AFTER_ROW = "ended", "end"
# lines of the game's log that help explain its end: the loader's at startup and the window's at close
VALUES_NOT_FOUND = "start-up values were not found"
WINDOW_CLOSED = "port window: the window was closed"
# the window's lines of counts and of single frames (window_counts.c)
COUNTS_RE = re.compile(r"^port window: (\d+) frames shown \(([\d.]+) a second over the last (\d+)\)")
FRAME_RE = re.compile(r"^port window: frame (\d+), ([\d.]+) s after the window opened: (\d+) x (\d+), "
                      r"(\d+) of (\d+) pixels not black, checksum ([0-9a-f]{8})$")
# the most rows printed unless the whole table is asked for: the first and the last
FRAME_ROWS_FIRST, FRAME_ROWS_LAST = 20, 40
# port/link.py keeps the end of a long stream in run.log and names the file that has all of it
WHOLE_STREAM_RE = re.compile(r"its last (\d+) characters; the whole of it in (run-std(?:out|err)\.txt)")
# Windows stream headings omit the length. Each entry gives the heading,
# the delimiter after the stream and the file containing the full stream.
WINDOWS_RUN_FOLDER = "run"
WINDOWS_STREAMS = (("--- standard output\n", "\n--- standard error\n", "stdout.txt"),
                   ("\n--- standard error\n", "\n\n--- Wine's own standard error\n", "stderr.txt"))
# a stretch is rows one after another that are black, show the picture of the row before, or a new one; and the most of
# them that are printed, the first and the last
STRETCH_BLACK, STRETCH_SAME, STRETCH_CHANGING = "black", "the same picture", "changing pictures"
STRETCH_ROWS_FIRST, STRETCH_ROWS_LAST = 20, 20
# a stretch of new pictures ends where the share of pixels that are not black moves by more than so many points: the
# menus, a load's screen and an opening scene are then stretches of their own
STRETCH_SHARE_STEP = 10.0
# the whole table, beside the run's log
FRAMES_FILE = "frames.tsv"


def read_stream(path, began):
    """Read the full stream as Latin-1 and convert line endings to newlines.
    Return None for an older or unreadable file."""
    try:
        if path.stat().st_mtime < began:
            return None
        return path.read_text(encoding="latin-1")
    except OSError:
        return None


def log_text(log, began=0.0):
    """Return (log text, files used to restore truncated streams).
    Read the log and streams as Latin-1 and convert line endings to newlines.
    Ignore stream files older than began.

    For the link's log, the full file's advertised tail must occur exactly
    once in the log. For Windows, the full file must end with the text
    between the stream's delimiters. In both cases it must be longer."""
    text = log.read_text(encoding="latin-1")
    read = []
    for keep, name in WHOLE_STREAM_RE.findall(text):
        whole_file = log.with_name(name)
        whole = read_stream(whole_file, began)
        if whole is None:
            continue
        tail = whole[-int(keep):]
        if len(whole) > int(keep) and tail and text.count(tail) == 1:
            text = text.replace(tail, whole, 1)
            read.append(whole_file)
    folder = log.with_name(WINDOWS_RUN_FOLDER)
    for heading, after, name in WINDOWS_STREAMS if folder.is_dir() else ():
        start = text.find(heading)
        if start < 0:
            continue
        start += len(heading)
        end = text.find(after, start)
        if end < 0:
            if heading != WINDOWS_STREAMS[-1][0]:
                continue
            # the last stream: the log's own last line ends it
            end = len(text) - 1 if text.endswith("\n") else len(text)
        kept = text[start:end]
        whole_file = folder / name
        whole = read_stream(whole_file, began)
        if whole is None:
            continue
        if kept and len(whole) > len(kept) and whole.endswith(kept):
            text = text[:start] + whole + text[end:]
            read.append(whole_file)
    return text, read


def print_restored_streams(files):
    """Name the files used to restore the log's truncated streams in the order read."""
    for path in files:
        print("  (its stream read whole from %s: the log keeps only its last part)" % path)


def run_lines(text):
    """the window's lines and the sound's in a run's log: the window's
    first four and last four (the frames' own lines apart: frame_rows
    takes those), and every line of the sound's"""
    lines = text.splitlines()
    window = [line for line in lines if line.startswith("port window: ") and not FRAME_RE.match(line)]
    sound = [line for line in lines if line.startswith("sound: ")]
    if len(window) > 8:
        window = window[:4] + ["..."] + window[-4:]
    return window, sound


FrameRow = namedtuple("FrameRow", "number seconds rate width height lit checksum")


def frame_rows(text):
    """Return one row per frame line in log order.
    Each row holds (frame number, seconds since opening, frames per second,
    width, height, non-black pixel count, checksum). The rate is None if
    no counts line for that frame precedes it."""
    rates, rows = {}, []
    for line in text.splitlines():
        counts = COUNTS_RE.match(line)
        if counts:
            rates[int(counts.group(1))] = float(counts.group(2))
            continue
        frame = FRAME_RE.match(line)
        if frame:
            number = int(frame.group(1))
            rows.append(FrameRow(number, float(frame.group(2)), rates.get(number), int(frame.group(3)),
                                 int(frame.group(4)), int(frame.group(5)), frame.group(7)))
    return rows


def row_kind(row, before):
    """what a row of the frames' table shows: black (no pixel lit), the
    same picture as the row before (its checksum), or a changing picture"""
    if row.lit == 0:
        return STRETCH_BLACK
    if before is not None and before.checksum == row.checksum:
        return STRETCH_SAME
    return STRETCH_CHANGING


def classified_frames(rows):
    """Yield each frame and its kind relative to the preceding frame in log order."""
    before = None
    for row in rows:
        if not isinstance(row, FrameRow):
            row = FrameRow(*row)
        yield row, row_kind(row, before)
        before = row


def shorten_table(lines, first, last, unit):
    """Show both ends of a long table with the number of omitted rows or stretches between them."""
    omitted = len(lines) - first - last
    if omitted <= 0:
        return lines
    return lines[:first] + ["  ... (%d %s left out)" % (omitted, unit)] + lines[first + omitted:]


def format_frame_fields(row, missing_rate):
    """Format elapsed seconds and frame rate for both tables, keeping pixel counts as numbers."""
    number, seconds, rate, width, height, lit, checksum = row
    rate_text = missing_rate if rate is None else "%.2f" % rate
    return number, "%.2f" % seconds, rate_text, width, height, lit, checksum


def frame_table(rows, whole=False):
    """the frames' table for a person: a heading and a row a frame, the
    first FRAME_ROWS_FIRST and the last FRAME_ROWS_LAST of a longer run
    (every row when whole).
    A row says when the frame is black, or when a non-black frame is the
    same picture as the row before (the same checksum: nothing moved, or
    the game stood still)"""
    if not rows:
        return []
    lines = ["%7s  %9s  %9s  %-17s  %s" % ("frame", "seconds", "a second", "not black", "checksum")]
    made = []
    notes = {STRETCH_BLACK: "  black", STRETCH_SAME: "  the same picture as the row before", STRETCH_CHANGING: ""}
    for row, kind in classified_frames(rows):
        number, seconds, rate, width, height, lit, checksum = format_frame_fields(row, "-")
        made.append("%7d  %9s  %9s  %-17s  %s%s" % (
            number, seconds, rate, "%d of %d" % (lit, width * height),
            checksum, notes[kind]))
    if not whole:
        made = shorten_table(made, FRAME_ROWS_FIRST, FRAME_ROWS_LAST, "rows")
    return lines + made


def row_share(row):
    """a row's share of pixels not black, in percent"""
    pixels = row.width * row.height
    return 100.0 * row.lit / pixels if pixels else 0.0


def group_frames(rows):
    """Group consecutive rows of the same kind. Split changing pictures
    when the non-black share changes by more than STRETCH_SHARE_STEP
    percentage points between samples."""
    group = []
    previous_kind = None
    for row, kind in classified_frames(rows):
        if group and (kind != previous_kind or
                      kind == STRETCH_CHANGING and abs(row_share(row) - row_share(group[-1])) > STRETCH_SHARE_STEP):
            yield previous_kind, group
            group = []
        group.append(row)
        previous_kind = kind
    if group:
        yield previous_kind, group


def frame_stretches(rows):
    """Return (kind, first row, last row, row count, frames per second,
    minimum non-black percentage, maximum non-black percentage) per group.
    Measure the rate from the preceding row to the last row, starting at
    frame 0 and time 0 for the first group. Use None for a nonpositive span."""
    stretches = []
    start_frame, start_seconds = 0, 0.0
    for kind, group in group_frames(rows):
        first, last = group[0], group[-1]
        span = last.seconds - start_seconds
        rate = (last.number - start_frame) / span if span > 0 else None
        shares = [row_share(row) for row in group]
        stretches.append((kind, first, last, len(group), rate, min(shares), max(shares)))
        start_frame, start_seconds = last.number, last.seconds
    return stretches


def share_text(share):
    """a share of pixels not black, in percent, to a tenth: "0" for none,
    and a share that rounds to none but is not, "<0.1" (a few pixels)"""
    return "0" if share == 0 else "<0.1" if share < 0.05 else "%.1f" % share


def stretch_table(rows):
    """the stretches' table for a person: a heading and a line a stretch
    (its frames and seconds, first to last, its rows, its frames a second,
    the share of pixels not black, what it shows), the first
    STRETCH_ROWS_FIRST and the last STRETCH_ROWS_LAST of a longer run"""
    stretches = frame_stretches(rows)
    if not stretches:
        return []
    lines = ["%-19s  %-21s  %5s  %8s  %-16s  %s" % ("frames", "seconds", "rows", "a second", "not black", "what")]
    made = []
    for kind, first, last, count, rate, least, most in stretches:
        frames = "%d" % first.number if count == 1 else "%d to %d" % (first.number, last.number)
        seconds = "%.2f" % first.seconds if count == 1 else "%.2f to %.2f" % (first.seconds, last.seconds)
        low, high = share_text(least), share_text(most)
        share = "%s %%" % low if low == high else "%s to %s %%" % (low, high)
        made.append("%-19s  %-21s  %5d  %8s  %-16s  %s" % (frames, seconds, count,
                                                          "%.2f" % rate if rate is not None else "-", share, kind))
    return lines + shorten_table(made, STRETCH_ROWS_FIRST, STRETCH_ROWS_LAST, "stretches")


def frames_file_text(rows):
    """Returns the full frame table as tab-separated text with a heading
    and a final column for row_kind. Leaves the rate blank for a frame
    without a matching counts line."""
    lines = ["frame\tseconds\ta second\twidth\theight\tnot black\tchecksum\twhat"]
    for row, kind in classified_frames(rows):
        fields = format_frame_fields(row, "")
        lines.append("%d\t%s\t%s\t%d\t%d\t%d\t%s\t%s" % (*fields, kind))
    return "\n".join(lines) + "\n"


def physics_startup_lines(text):
    """the lines in a run's log about the physics library's start-up
    values (the loader says when they were not found)"""
    return [line for line in text.splitlines() if "start-up values" in line.lower()]


def current_run_files(out, began, name):
    """List files of this name written since the run began, the link's first and Windows' second."""
    paths = [out / name, out / "windows" / name]
    return [path for path in paths if path.is_file() and path.stat().st_mtime >= began]


def run_logs(out, began):
    """the logs of this run in the link's output folder: the run's own
    (run.log) and, with the link's --windows-run, the Windows program's
    (windows/run.log); a log older than the run's start is an earlier
    run's and left out"""
    return current_run_files(out, began, "run.log")


def run_reports(out, began):
    """the link's reports of this run in its output folder: the run's own
    (run.txt) and, with the link's --windows-run, the Windows program's
    (windows/run.txt), each only when written since the run began"""
    return current_run_files(out, began, "run.txt")


def run_end(text):
    """Return the reason the run ended, or None if run.txt gives none.
    Prefer the "ended" row, then the first line's note, then the Windows
    "status" row. For a time limit or Ctrl+C, keep the elapsed time and
    append the "end" row's account of what happened next."""
    lines = text.splitlines()
    rows = [line.split("\t") for line in lines[1:]]
    notes = [fields[2] for fields in rows if fields[0] == ENDED_ROW and len(fields) >= 3 and fields[1] and
             fields[2].strip()]
    notes += [note for note in (lines[0].split("; ") if lines else []) if RUN_END_RE.match(note)]
    if notes:
        note = notes[0]
        still = RUN_STILL_RE.match(note)
        if not still:
            return note
        after = [fields[2] for fields in rows if fields[0] == AFTER_ROW and len(fields) >= 3 and fields[2].strip()]
        return still.group(0) + ("; " + after[0] if after else "")
    for line in lines:
        fields = line.split("\t")
        if fields[0] == "status" and len(fields) >= 3 and fields[1]:
            return "the Windows program ended with status %s: %s" % (fields[1], fields[2])
    return None


def run_end_lines(end, log):
    """Return the run_end note and any explanation the log supports.
    Missing physics values can explain a memory fault at the first level,
    but only the link can identify where the fault occurred. Also recognise
    a window close followed by SIGINT and a run stopped by its time limit."""
    if not end:
        return []
    lines = [end]
    if RUN_FAULT_RE.match(end) and VALUES_NOT_FOUND in log.lower():
        lines.append("the physics library's start-up values were not found in this run. If the stop came as the "
                     "first level began (a read through a null pointer in the physics solver), it is the level's "
                     "first physics step, which needs them: --xbe FILE names your copy of the game's "
                     "executable, from which the port reads them")
    elif end.startswith("the run ended by signal %d " % signal.SIGINT) and WINDOW_CLOSED in log:
        lines.append("the window was closed: the close ends the game by the interrupt signal")
    elif end.startswith("the run was still going"):
        lines.append("the run's time limit (--seconds) ended it")
    return lines


def print_frames(logs):
    """Print every frame row and the stretch summary for each named log.
    Return 2 if any log is unreadable, otherwise 1 if any has no frame
    rows, otherwise 0."""
    status = 0
    for name in logs:
        try:
            text, read = log_text(pathlib.Path(name))
        except OSError as e:
            print("demo.py: %s: %s" % (name, e.strerror), file=sys.stderr)
            status = 2
            continue
        rows = frame_rows(text)
        print("the frames of %s:" % name)
        print_restored_streams(read)
        if not rows:
            print("  none: no line of counts with its frame's line (the window's HALO2_PORT_WINDOW_COUNTS)")
            status = max(status, 1)
            continue
        print("\n".join("  " + line for line in frame_table(rows, whole=True)))
        print("its stretches:")
        print("\n".join("  " + line for line in stretch_table(rows)))
    return status
