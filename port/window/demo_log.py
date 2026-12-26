"""port/window/demo_log.py: what the log of a run tells, for demo.py: the lines of the window, a row for every 100
frames, the stretches of black, still and moving pictures that these make, and how the run ended. port/link.py keeps
the last part of a long stream in run.log and the whole of it in a file beside that, so it is read from there."""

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
# lines of the game's log that belong to its end: the loader's (port/library) and the window's
VALUES_NOT_FOUND = "start-up values were not found"
WINDOW_CLOSED = "port window: the window was closed"
# the window's lines of counts and of single frames (window_counts.c)
COUNTS_RE = re.compile(r"^port window: (\d+) frames shown \(([\d.]+) a second over the last (\d+)\)")
FRAME_RE = re.compile(r"^port window: frame (\d+), ([\d.]+) s after the window opened: (\d+) x (\d+), "
                      r"(\d+) of (\d+) pixels not black, checksum ([0-9a-f]{8})$")
# the most rows of the table that are printed: the first and the last
FRAME_ROWS_FIRST, FRAME_ROWS_LAST = 20, 40
# port/link.py keeps the end of a long stream in run.log and names the file that has all of it
WHOLE_STREAM_RE = re.compile(r"its last (\d+) characters; the whole of it in (run-std(?:out|err)\.txt)")
# the Windows program's log does the same without a word. Of each stream: its heading there, what follows its part, and
# the file with all of it in the run's folder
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


def log_text(log, began=0.0):
    """a run's log for demo.py's reading: (its text, the files read
    whole). The link's run.log, with each stream it cut put back whole from
    the file its heading names (WHOLE_STREAM_RE), when that file was
    written since the run began; a stream whose file is older, missing or
    does not end with the part run.log kept stays cut. The Windows
    program's log the same way, each stream from its file in the run's
    folder beside the log (WINDOWS_STREAMS), when that is longer than the
    part the log kept and ends with it. Read as single bytes, as the link
    writes them"""
    text = log.read_text(encoding="latin-1")
    read = []
    for keep, name in WHOLE_STREAM_RE.findall(text):
        whole_file = log.with_name(name)
        try:
            if whole_file.stat().st_mtime < began:
                continue
            whole = whole_file.read_text(encoding="latin-1")
        except OSError:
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
        try:
            if whole_file.stat().st_mtime < began:
                continue
            whole = whole_file.read_text(encoding="latin-1")
        except OSError:
            continue
        if kept and len(whole) > len(kept) and whole.endswith(kept):
            text = text[:start] + whole + text[end:]
            read.append(whole_file)
    return text, read


def run_lines(text):
    """the window's lines and the sound's in a run's log: the window's
    first four and last four (the frames' own lines apart: frame_rows
    takes those), and every line of the sound's"""
    lines = text.splitlines()
    window = [line for line in lines if line.startswith("port window: ") and not FRAME_RE.match(line)]
    sound = [line for line in lines if line.startswith("sound: ")]
    return window[:4] + (["..."] if len(window) > 8 else []) + window[4:][-4:], sound


def frame_rows(text):
    """the frames the window's lines of counts tell, in a run's log:
    [(frame, seconds since the window opened, frames a second since the
    line before or None, width, height, pixels not black, checksum)]; the
    rate comes from the counts line of the same frame"""
    rates, rows = {}, []
    for line in text.splitlines():
        counts = COUNTS_RE.match(line)
        if counts:
            rates[int(counts.group(1))] = float(counts.group(2))
            continue
        frame = FRAME_RE.match(line)
        if frame:
            number = int(frame.group(1))
            rows.append((number, float(frame.group(2)), rates.get(number), int(frame.group(3)), int(frame.group(4)),
                         int(frame.group(5)), frame.group(7)))
    return rows


def frame_table(rows, whole=False):
    """the frames' table for a person: a heading and a row a frame, the
    first FRAME_ROWS_FIRST and the last FRAME_ROWS_LAST of a longer run
    (every row when whole).
    A row says when the frame is black, and when it is the same picture
    as the row before (the same checksum: nothing moved, or the game
    stood still)"""
    if not rows:
        return []
    lines = ["%7s  %9s  %9s  %-17s  %s" % ("frame", "seconds", "a second", "not black", "checksum")]
    before = None
    made = []
    for number, seconds, rate, width, height, lit, checksum in rows:
        note = "  black" if lit == 0 else "  the same picture as the row before" if checksum == before else ""
        made.append("%7d  %9.2f  %9s  %-17s  %s%s" % (
            number, seconds, "%.2f" % rate if rate is not None else "-", "%d of %d" % (lit, width * height),
            checksum, note))
        before = checksum
    if not whole and len(made) > FRAME_ROWS_FIRST + FRAME_ROWS_LAST:
        made = made[:FRAME_ROWS_FIRST] + ["  ... (%d rows left out)" % (len(made) - FRAME_ROWS_FIRST - FRAME_ROWS_LAST)] + \
            made[-FRAME_ROWS_LAST:]
    return lines + made


def row_kind(row, before):
    """what a row of the frames' table shows: black (no pixel lit), the
    same picture as the row before (its checksum), or a changing picture"""
    if row[5] == 0:
        return STRETCH_BLACK
    if before is not None and before[6] == row[6]:
        return STRETCH_SAME
    return STRETCH_CHANGING


def row_share(row):
    """a row's share of pixels not black, in percent"""
    return 100.0 * row[5] / (row[3] * row[4]) if row[3] * row[4] else 0.0


def frame_stretches(rows):
    """a run's stretches by the rows of its frames' table: rows in a row of
    one kind (row_kind), a stretch of changing pictures also ending where
    the share of pixels not black moves by more than STRETCH_SHARE_STEP
    points from the row before. [(kind, the first row, the last row, how
    many rows, the frames a second over the stretch, the least and the
    most share of its frames' pixels not black in percent)]; the rate runs
    from the row before the stretch (for the first, from the window's
    opening: frame 0 at 0 s) to the stretch's last row, None over no
    time"""
    runs = []
    for i, row in enumerate(rows):
        kind = row_kind(row, rows[i - 1] if i else None)
        if runs and runs[-1][0] == kind and not (
                kind == STRETCH_CHANGING and abs(row_share(row) - row_share(rows[i - 1])) > STRETCH_SHARE_STEP):
            runs[-1][2] = i
        else:
            runs.append([kind, i, i])
    stretches = []
    for kind, first, last in runs:
        frame, seconds = (rows[first - 1][0], rows[first - 1][1]) if first else (0, 0.0)
        span = rows[last][1] - seconds
        rate = (rows[last][0] - frame) / span if span > 0 else None
        shares = [row_share(row) for row in rows[first:last + 1]]
        stretches.append((kind, rows[first], rows[last], last - first + 1, rate, min(shares), max(shares)))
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
        frames = "%d" % first[0] if count == 1 else "%d to %d" % (first[0], last[0])
        seconds = "%.2f" % first[1] if count == 1 else "%.2f to %.2f" % (first[1], last[1])
        share = "%s %%" % share_text(least) if share_text(least) == share_text(most) else \
            "%s to %s %%" % (share_text(least), share_text(most))
        made.append("%-19s  %-21s  %5d  %8s  %-16s  %s" % (frames, seconds, count,
                                                          "%.2f" % rate if rate is not None else "-", share, kind))
    if len(made) > STRETCH_ROWS_FIRST + STRETCH_ROWS_LAST:
        made = made[:STRETCH_ROWS_FIRST] + ["  ... (%d stretches left out)" % (
            len(made) - STRETCH_ROWS_FIRST - STRETCH_ROWS_LAST)] + made[-STRETCH_ROWS_LAST:]
    return lines + made


def frames_file_text(rows):
    """the whole frames' table as tab-separated text, a heading and a row
    for every line of counts: the frame, the seconds since the window
    opened, the frames a second since the line before (empty when the
    counts line is missing), the frame's width and height, its pixels not
    black, its checksum and what it shows (row_kind)"""
    lines = ["frame\tseconds\ta second\twidth\theight\tnot black\tchecksum\twhat"]
    for i, row in enumerate(rows):
        number, seconds, rate, width, height, lit, checksum = row
        lines.append("%d\t%.2f\t%s\t%d\t%d\t%d\t%s\t%s" % (
            number, seconds, "%.2f" % rate if rate is not None else "", width, height, lit, checksum,
            row_kind(row, rows[i - 1] if i else None)))
    return "\n".join(lines) + "\n"


def level_lines(text):
    """the first level's lines in a run's log: the loader's word on the
    physics library's start-up values (it says when they were not found)"""
    return [line for line in text.splitlines() if "start-up values" in line.lower()]


def run_logs(out, began):
    """the logs of this run in the link's output folder: the run's own
    (run.log) and, with the link's --windows, the Windows program's
    (windows/run.log); a log older than the run's start is an earlier
    run's and left out"""
    logs = [out / "run.log", out / "windows" / "run.log"]
    return [log for log in logs if log.is_file() and log.stat().st_mtime >= began]


def run_reports(out, began):
    """the link's reports of this run in its output folder: the run's own
    (run.txt) and, with the link's --windows, the Windows program's
    (windows/run.txt), each only when written since the run began"""
    reports = [out / "run.txt", out / "windows" / "run.txt"]
    return [report for report in reports if report.is_file() and report.stat().st_mtime >= began]


def run_end(text):
    """how the run ended, from the link's run.txt: its "ended" row's note
    where it has one (the whole note: a refusal of the runtime's after a
    signal, say), else the note of its first line that says it; a time
    limit's or an interrupt's cut before where the game was at that
    moment, with the "end" row's words on how the game then ended. From
    the Windows program's run.txt, its status row. None when the file
    does not say"""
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
    """what demo.py says of a run's end: the link's note (run_end), and
    what the run's log adds to it. A memory fault after the loader's word
    that the physics library's start-up values were not found: the first
    level's first physics step ends a run so, and --xbe answers
    it (said as a condition: the fault's place is the link's to name).
    The interrupt signal after the window's word that it was closed: that
    is the close's own end. The time limit: --seconds sets it"""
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
    """--frames: the frames' table, every row, and the stretches of each
    earlier run's log named. 0 when each log could be read and had lines
    of counts; 1 when one had none; 2 when one could not be read"""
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
        for whole in read:
            print("  (its stream read whole from %s: the log keeps only its last part)" % whole)
        if not rows:
            print("  none: no line of counts with its frame's line (the window's HALO2_PORT_WINDOW_COUNTS)")
            status = max(status, 1)
            continue
        print("\n".join("  " + line for line in frame_table(rows, whole=True)))
        print("its stretches:")
        print("\n".join("  " + line for line in stretch_table(rows)))
    return status
