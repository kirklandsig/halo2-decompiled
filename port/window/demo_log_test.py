"""port/window/demo_log_test.py: what demo.py reads out of a run's log: the window's lines and counts, the stretches of frames,
the files of frames, and a long log's end.
Start with demo_logs, which demo_test.py calls. Each part returns a list of checks: (PASS or FAIL, "demo", what was checked)."""

import contextlib
import io
import re
import shutil
import sys
import time

import demo_log
import demo_run
from test_tools import demo_check, LOADER_LINE, new_files_alone, OUT, run

# lines of a run's log, as the window, the sound and the link write them
WINDOW_LINES = ["port window: line %d" % i for i in range(12)]
DEMO_LINES = "\n".join(["link: building"] + WINDOW_LINES +
                       ["sound: auto output: alsa", "port graphics: other", "sound: alsa output: 3 underruns, 0 frames "
                        "dropped", "  sound: not at the start"])


def counts_group(frame, seconds, rate, lit, checksum):
    """the window's lines of counts for one frame"""
    return ["port window: %d frames shown (%.2f a second over the last 100), 3 events, 0 reads of port 1; the "
            "window's own time: showing 1.000 ms a frame" % (frame, rate),
            "port window: the picture 640 x 480 at 0, 0 in the window's 640 x 480; full-screen switches 0",
            "port window: frame %d, %.2f s after the window opened: 640 x 480, %d of 307200 pixels not black, "
            "checksum %s" % (frame, seconds, lit, checksum)]


# (frame, seconds, frames a second, pixels not black, checksum), and a log that has them
DEMO_GROUPS = [(100, 2.5, 40.0, 307200, "0000aaaa"), (200, 70.25, 1.48, 62000, "0000bbbb"), (300, 80.0, 10.26, 0, "811c9dc5"),
               (400, 90.0, 10.0, 0, "811c9dc5"), (500, 190.5, 1.0, 230400, "0000cccc"), (600, 200.0, 10.53, 230400, "0000cccc")]
DEMO_COUNTED = "\n".join(["port window: 640 x 480 (scale 1), the opening line"] +
                        [line for group in DEMO_GROUPS for line in counts_group(*group)] +
                        ["port window: frame 700, 1.00 s after the window opened: 640 x 480, 5 of 307200 pixels not "
                         "black, checksum 0000dddd and more",
                         "a note: port window: frame 800, 2.00 s after the window opened: 640 x 480, 5 of 307200 "
                         "pixels not black, checksum 0000ffff", "sound: auto output: alsa"])


# a row of the frames' table that demo.py prints: the frame, its second, its rate and its pixels not black
TABLE_ROW_RE = re.compile(r"^  +\d+ +[\d.]+ +[\d.]+ +\d+ of 307200 ")


def frames_told(text):
    """how many rows of the frames' table are in what demo.py printed"""
    return sum(1 for line in text.splitlines() if TABLE_ROW_RE.match(line))


def report_lines(out, began):
    """Return the lines demo.py prints for reports and logs in out written since began.
    Pass empty sound settings so the report omits sound lines."""
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo_run.report_run(out, began, {})
    return printed.getvalue().splitlines()


def demo_run_lines():
    """what demo.py prints of a run's log: the window's and the sound's lines, and a row for each frame that the
    window's lines of counts tell of"""
    checks = []
    window, sound = demo_log.run_lines(DEMO_LINES)
    short = all(demo_log.run_lines("\n".join(WINDOW_LINES[:n])) == (WINDOW_LINES[:n], []) for n in range(9))
    checks.append(demo_check(
        "after a run demo.py prints the window's first and last four lines of the run's log and every "
        "line of the sound's (its choice of output, its losses)",
        short and window == WINDOW_LINES[:4] + ["..."] + WINDOW_LINES[-4:] and
        sound == ["sound: auto output: alsa", "sound: alsa output: 3 underruns, 0 frames dropped"]))
    rows = demo_log.frame_rows(DEMO_COUNTED)
    table = demo_log.frame_table(rows)
    window, _ = demo_log.run_lines(DEMO_COUNTED)
    checks.append(demo_check(
        "after a run demo.py prints a table of the frames the window's lines of counts tell: a row for "
        "each line's frame (the seconds since the window opened, the frames a second of the counts line "
        "of the same frame, the pixels not black, the checksum), a black frame and a picture seen again "
        "said so, a line that only looks like a frame's or only holds one left out, and the frames' lines kept out of the "
        "window's first and last four",
        rows == [(f, t, r, 640, 480, lit, c) for f, t, r, lit, c in DEMO_GROUPS] and
        len(table) == 7 and table[0].split() == ["frame", "seconds", "a", "second", "not", "black", "checksum"] and
        table[1].split() == ["100", "2.50", "40.00", "307200", "of", "307200", "0000aaaa"] and
        table[3].endswith("811c9dc5  black") and table[4].endswith("811c9dc5  black") and
        table[5].split()[:3] == ["500", "190.50", "1.00"] and
        table[6].endswith("0000cccc  the same picture as the row before") and
        not any("s after the window opened" in line and "checksum" in line and "and more" not in line
                for line in window) and len(window) == 9 and
        demo_log.frame_table([]) == [] and demo_log.frame_rows(DEMO_LINES) == []))
    many = demo_log.frame_table([(n * 100, n * 10.0, 5.0, 640, 480, n, "%08x" % n) for n in range(1, 91)])
    lone = demo_log.frame_table([(100, 2.0, None, 640, 480, 7, "0000eeee")])
    checks.append(demo_check(
        "the frames' table of a long run keeps its first %d and last %d rows and says how many it left "
        "out; a frame's line with no counts line beside it has no rate, and a frame with a few pixels "
        "lit is not called black" % (
            demo_log.FRAME_ROWS_FIRST, demo_log.FRAME_ROWS_LAST),
        len(many) == 1 + demo_log.FRAME_ROWS_FIRST + 1 + demo_log.FRAME_ROWS_LAST and
        many[demo_log.FRAME_ROWS_FIRST].split()[0] == "2000" and "30 rows left out" in many[demo_log.FRAME_ROWS_FIRST + 1] and
        many[demo_log.FRAME_ROWS_FIRST + 2].split()[0] == "5100" and many[-1].split()[0] == "9000" and
        lone[1].split() == ["100", "2.00", "-", "7", "of", "307200", "0000eeee"]))
    return checks


def demo_stretches():
    """Check frame stretches, stretch_table formatting and the TSV from frames_file_text.
    Each stretch groups consecutive rows of one kind. Its rate is measured from
    the preceding row, or from the window opening for the first stretch."""
    checks = []
    rows = demo_log.frame_rows(DEMO_COUNTED)
    stretches = demo_log.frame_stretches(rows)
    lines = demo_log.stretch_table(rows)
    expect = [("changing pictures", 100, 100, 1, 100 / 2.5, 100.0, 100.0),
              ("changing pictures", 200, 200, 1, 100 / 67.75, 100.0 * 62000 / 307200, 100.0 * 62000 / 307200),
              ("black", 300, 400, 2, 200 / 19.75, 0.0, 0.0),
              ("changing pictures", 500, 500, 1, 100 / 100.5, 75.0, 75.0),
              ("the same picture", 600, 600, 1, 100 / 9.5, 75.0, 75.0)]
    checks.append(demo_check(
        "after the frames' table demo.py prints the run's stretches: rows in a row that are black, the "
        "same picture as the row before or changing pictures (a full picture and the load's screen "
        "apart), each with its frames and seconds, its rows, its frames a second from the row before it "
        "(from the window's opening for the first) and the least and most share of pixels not black",
        len(stretches) == len(expect) and
        all(got[0] == want[0] and got[1][0] == want[1] and got[2][0] == want[2] and got[3] == want[3] and
            got[4] is not None and abs(got[4] - want[4]) < 1e-9 and abs(got[5] - want[5]) < 1e-9 and
            abs(got[6] - want[6]) < 1e-9
            for got, want in zip(stretches, expect)) and
        len(lines) == 6 and lines[0].split() == ["frames", "seconds", "rows", "a", "second", "not", "black",
                                                 "what"] and
        lines[1].split() == ["100", "2.50", "1", "40.00", "100.0", "%", "changing", "pictures"] and
        lines[2].split() == ["200", "70.25", "1", "1.48", "20.2", "%", "changing", "pictures"] and
        lines[3].split() == ["300", "to", "400", "80.00", "to", "90.00", "2", "10.13", "0", "%", "black"] and
        lines[4].split() == ["500", "190.50", "1", "1.00", "75.0", "%", "changing", "pictures"] and
        lines[5].split() == ["600", "200.00", "1", "10.53", "75.0", "%", "the", "same", "picture"] and
        demo_log.frame_stretches([]) == [] and demo_log.stretch_table([]) == []))
    # changing pictures split where the share lit moves by more than the
    # step from the row before; a slow drift stays one stretch
    def lit_rows(shares):
        return [((i + 1) * 100, (i + 1) * 10.0, 10.0, 640, 480, int(307200 * share / 100), "%08x" % (i + 1))
                for i, share in enumerate(shares)]
    jumps = demo_log.frame_stretches(lit_rows([100, 95, 80, 85, 75, 74, 90]))
    drift = demo_log.frame_stretches(lit_rows([100, 92, 84, 76, 68]))
    checks.append(demo_check(
        "a stretch of changing pictures ends where the share of pixels not black moves by more than %g "
        "points from the row before, down or up (100, 95 | 80, 85, 75, 74 | 90), and a slow drift by "
        "less each row stays one stretch (100, 92, 84, 76, 68); each stretch's least and most share are "
        "its rows' own" % demo_log.STRETCH_SHARE_STEP,
        demo_log.STRETCH_SHARE_STEP == 10.0 and
        [(st[1][0], st[2][0], st[3], st[5], st[6]) for st in jumps] ==
        [(100, 200, 2, 95.0, 100.0), (300, 600, 4, 74.0, 85.0), (700, 700, 1, 90.0, 90.0)] and
        [(st[1][0], st[2][0], st[5], st[6]) for st in drift] == [(100, 500, 68.0, 100.0)]))
    few = demo_log.stretch_table([(100, 1.0, None, 640, 480, 3, "0000aaaa"), (200, 2.0, None, 640, 480, 0, "811c9dc5"),
                              (300, 2.0, None, 640, 480, 0, "811c9dc5")])
    long_run = [(n * 100, n * 10.0, 10.0, 640, 480, 0 if n % 2 else 1000 + n, "%08x" % n) for n in range(1, 51)]
    cut = demo_log.stretch_table(long_run)
    checks.append(demo_check(
        "a stretch of a few lit pixels is not said to have none (<0.1 %%), a stretch whose rows share one "
        "time has its rate from the row before, and the stretches of a long run keep their first %d and "
        "last %d and say how many were left out" % (demo_log.STRETCH_ROWS_FIRST, demo_log.STRETCH_ROWS_LAST),
        few[1].split()[-4:] == ["<0.1", "%", "changing", "pictures"] and
        few[2].split() == ["200", "to", "300", "2.00", "to", "2.00", "2", "200.00", "0", "%", "black"] and
        len(cut) == 1 + demo_log.STRETCH_ROWS_FIRST + 1 + demo_log.STRETCH_ROWS_LAST and
        "10 stretches left out" in cut[1 + demo_log.STRETCH_ROWS_FIRST] and
        cut[1].split()[0] == "100" and cut[demo_log.STRETCH_ROWS_FIRST].split()[0] == "2000" and
        cut[demo_log.STRETCH_ROWS_FIRST + 2].split()[0] == "3100" and cut[-1].split()[0] == "5000"))
    text = demo_log.frames_file_text(rows + [(700, 300.0, None, 640, 480, 5, "0000dddd")])
    file_rows = [line.split("\t") for line in text.splitlines()]
    checks.append(demo_check(
        "the whole frames' table as a file: a heading and a tab-separated row for every line of counts, "
        "with what each row shows, an empty rate where the counts line is missing",
        text.endswith("\n") and len(file_rows) == 8 and
        file_rows[0] == ["frame", "seconds", "a second", "width", "height", "not black", "checksum",
                         "what"] and
        file_rows[1] == ["100", "2.50", "40.00", "640", "480", "307200", "0000aaaa", "changing pictures"] and
        file_rows[3][-1] == file_rows[4][-1] == "black" and file_rows[6][-1] == "the same picture" and
        file_rows[7] == ["700", "300.00", "", "640", "480", "5", "0000dddd", "changing pictures"]))
    return checks


def read_frames(folder):
    """Return the frame table beside the log, or "" if the file is missing."""
    path = folder / demo_log.FRAMES_FILE
    return path.read_text() if path.is_file() else ""


def demo_frame_files(log, work):
    """Check the whole frames' table: printed for an earlier run's log (--frames), and written to a file beside a run's
    own log."""
    checks = []
    rows = demo_log.frame_rows(DEMO_COUNTED)
    (work / "out" / "windows").mkdir(parents=True)
    long_log = "\n".join(["port window: 640 x 480 (scale 1), the opening line"] +
                         [line for n in range(1, 91) for line in counts_group(
                             n * 100, n * 2.0, 50.0, 0 if n in (40, 41) else 1000 + n % 3, "%08x" % (n % 3))])
    (work / "long.log").write_text(long_log)
    (work / "plain.log").write_text("port window: 640 x 480 (scale 1), the opening line\n")
    frames_cmd = [sys.executable, "port/window/demo.py", "--frames"]
    p_long = run(frames_cmd + [str(work / "long.log")], log)
    p_plain = run(frames_cmd + [str(work / "plain.log")], log)
    p_none = run(frames_cmd + [str(work / "no-such.log"), str(work / "long.log")], log)
    out_long = p_long.stdout.splitlines()
    checks.append(demo_check(
        "demo.py --frames LOG prints an earlier run's whole frames' table (all 90 rows) and its stretches "
        "without running anything; a log with no lines of counts says so (status 1), one that cannot be "
        "read too (status 2), and the others are still printed",
        p_long.returncode == 0 and "rows left out" not in p_long.stdout and
        frames_told(p_long.stdout) == 90 and
        "its stretches:" in out_long and
        any(line.split()[:3] == ["4000", "to", "4100"] and line.endswith("black") for line in out_long) and
        p_plain.returncode == 1 and "none: no line of counts" in p_plain.stdout and
        p_none.returncode == 2 and "no-such.log" in p_none.stderr and
        p_none.stdout.count("its stretches:") == 1))
    out = work / "out"
    (out / "run.log").write_text(DEMO_COUNTED)
    (out / "windows" / "run.log").write_text(long_log)
    (out / "run.txt").write_text("the run was still going after 30.0 s: at the time limit it was in the frame loop\n")
    said = report_lines(out, time.time() - 5)
    tsv = read_frames(out)
    tsv_windows = read_frames(out / "windows")
    heading = [i for i, line in enumerate(said) if line.startswith("the run's stretches by those rows")]
    checks.append(demo_check(
        "after a run demo.py prints the run's stretches after the frames' table, writes the whole table "
        "beside each log (%s, the Windows program's too) and says where, and still ends with how the run "
        "ended" % demo_log.FRAMES_FILE,
        tsv == demo_log.frames_file_text(rows) and
        tsv_windows == demo_log.frames_file_text(demo_log.frame_rows(long_log)) and len(heading) == 2 and
        said[heading[0] + 1].split()[:3] == ["frames", "seconds", "rows"] and
        said[heading[0] + 2 + len(demo_log.frame_stretches(rows))] == "  the whole table, a row for every line of counts: %s" % (
            out / demo_log.FRAMES_FILE) and
        "  the whole table, a row for every line of counts: %s" % (out / "windows" / demo_log.FRAMES_FILE) in said and
        said[-3].startswith("how the run ended") and said[-2] == "  the run was still going after 30.0 s" and
        said[-1] == "  the run's time limit (--seconds) ended it"))
    return checks


# a long run's standard error, and how much of its end the link keeps in run.log
DEMO_OPENING = "port window: 640 x 480 (scale 1), the opening line of a long run"
DEMO_LONG = "\n".join([DEMO_OPENING, LOADER_LINE] + [line for n in range(1, 31) for line in counts_group(
    n * 100, n * 3.0, 33.3, 0 if n in (10, 11) else 2000 + n % 4, "%08x" % (n % 4))]) + "\n"
DEMO_KEPT = 1500


def demo_long_log(log, work):
    """Check that demo.py reads a long stream whole when the log has only its end.
    The link keeps the last part of each stream in run.log and the whole stream beside it (port/linker, write_run_log),
    naming the file in the stream's heading. With the whole stream the opening line, the first level's lines and every
    frame are there.
    Two whole files must be passed over: one older than the run (old_text, old_read) and one that does not end with the
    part the log kept (odd_read)."""
    cut_out = work / "cut"
    cut_out.mkdir(parents=True)
    stdout = "a line of the game's own\n"
    cut_log = "image-run.elf: 30 frames\n# standard output\n%s\n# standard error (its last %d characters; the whole of " \
              "it in run-stderr.txt)\n%s" % (stdout, DEMO_KEPT, DEMO_LONG[-DEMO_KEPT:])
    (cut_out / "run.log").write_text(cut_log, encoding="latin-1")
    (cut_out / "run-stderr.txt").write_text(DEMO_LONG, encoding="latin-1")
    (cut_out / "run.txt").write_text("the run stopped at signal 11 (a memory fault) in a function of the physics "
                                     "library\n")
    began = time.time() - 5
    whole_text, read = demo_log.log_text(cut_out / "run.log", began)
    old_text, old_read = demo_log.log_text(cut_out / "run.log", time.time() + 60)
    (cut_out / "run-other.log").write_text(cut_log.replace(DEMO_LONG[-DEMO_KEPT:], DEMO_LONG[-DEMO_KEPT:-1] + "?"),
                                           encoding="latin-1")
    _, odd_read = demo_log.log_text(cut_out / "run-other.log", began)
    (cut_out / "run-other.log").unlink()
    p_cut = run([sys.executable, "port/window/demo.py", "--frames", str(cut_out / "run.log")], log)
    said = report_lines(cut_out, began)
    table = read_frames(cut_out)

    restored = read == [cut_out / "run-stderr.txt"] and whole_text.endswith(DEMO_LONG) and \
        len(demo_log.frame_rows(whole_text)) == 30
    older_passed_over = old_read == [] and 0 < len(demo_log.frame_rows(old_text)) < 30
    other_tail_passed_over = odd_read == []
    told_after_the_run = "  (its stream read whole from %s: the log keeps only its last part)" % (
        cut_out / "run-stderr.txt") in said and "  " + DEMO_OPENING in said and "  " + LOADER_LINE in said and \
        any("--xbe" in line for line in said[-2:])
    table_written = len(table.splitlines()) == 31
    told_by_frames = p_cut.returncode == 0 and frames_told(p_cut.stdout) == 30 and "its stream read whole from" in p_cut.stdout
    return [demo_check(
        "a long run's log whose standard error the link cut (its last part in run.log, the whole in "
        "run-stderr.txt, named in the stream's heading): demo.py reads the stream whole, so the "
        "window's opening line, all 30 frames, the loader's line and the word on --xbe after the fault "
        "are there (after a run and with --frames), and says it did; a whole file older than the run, or one that does not end with the "
        "part the log kept, is not read",
        restored and older_passed_over and other_tail_passed_over and told_after_the_run and table_written and
        told_by_frames)]


def demo_long_windows_log(work):
    """Check that demo.py reads a long stream of the Windows program whole.
    windows/run.log keeps the last part of each stream under headings that do not say so. The run's folder beside it keeps
    the program's streams whole (run/stdout.txt and run/stderr.txt, with the system's carriage returns), and demo.py reads
    the cut stream from there.
    w_old: a whole file older than the run, passed over. w_odd: one that does not end with the part the log kept, passed
    over. w_plain: a log with no stream of Wine's own after the program's, read whole."""
    win_out = work / "wcut"
    win_dir = win_out / "windows"
    (win_dir / "run").mkdir(parents=True)
    win_stdout = "port windows: start-up done; calling main\n"
    win_tail = "\n--- Wine's own standard error\nwine: a line of its own\n"
    win_log = "image-run-msvcrt.exe under Wine on a desktop with no display driver (a desktop, 1920x1080), 30.0 s, " \
              "exit 5\n--- standard output\n%s\n--- standard error\n%s\n%s" % (win_stdout, DEMO_LONG[-DEMO_KEPT:], win_tail)
    (win_dir / "run.log").write_text(win_log, encoding="latin-1")
    (win_dir / "run" / "stderr.txt").write_bytes(DEMO_LONG.replace("\n", "\r\n").encode("latin-1"))
    (win_dir / "run" / "stdout.txt").write_bytes(win_stdout.replace("\n", "\r\n").encode("latin-1"))
    (win_dir / "run.txt").write_text("image-run-msvcrt.exe under Wine, 30.0 s, exit 5\nended\ttime limit\tthe run was "
                                     "still going after 30.0 s\n")
    began = time.time() - 5
    w_text, w_read = demo_log.log_text(win_dir / "run.log", began)
    w_old_text, w_old_read = demo_log.log_text(win_dir / "run.log", time.time() + 60)
    (win_dir / "run-other.log").write_text(win_log.replace(DEMO_LONG[-DEMO_KEPT:], DEMO_LONG[-DEMO_KEPT:-1] + "?"), encoding="latin-1")
    w_odd_text, w_odd_read = demo_log.log_text(win_dir / "run-other.log", began)
    (win_dir / "run-other.log").unlink()
    (win_dir / "run-plain.log").write_text(win_log.replace("\n%s\n%s" % (DEMO_LONG[-DEMO_KEPT:], win_tail), "\n%s\n" % (
        DEMO_LONG[-DEMO_KEPT:])), encoding="latin-1")
    w_plain_text, w_plain_read = demo_log.log_text(win_dir / "run-plain.log", began)
    (win_dir / "run-plain.log").unlink()
    said = report_lines(win_out, began)
    table = read_frames(win_dir)

    whole_file = win_dir / "run" / "stderr.txt"
    restored = w_read == [whole_file] and w_text.endswith("\n--- standard error\n%s\n%s" % (DEMO_LONG, win_tail)) and \
        len(demo_log.frame_rows(w_text)) == 30
    output_left_as_it_is = ("--- standard output\n%s\n" % win_stdout) in w_text
    older_passed_over = w_old_read == [] and 0 < len(demo_log.frame_rows(w_old_text)) < 30
    other_tail_passed_over = w_odd_read == [] and 0 < len(demo_log.frame_rows(w_odd_text)) < 30
    restored_without_wines = w_plain_read == [whole_file] and w_plain_text.endswith(DEMO_LONG + "\n")
    told_after_the_run = "  (its stream read whole from %s: the log keeps only its last part)" % whole_file in said and \
        "  " + DEMO_OPENING in said and said[-1] == "  the run's time limit (--seconds) ended it"
    table_written = len(table.splitlines()) == 31
    return [demo_check(
        "a long Windows run's log whose standard error the link cut (its last part in windows/run.log "
        "under a heading that does not say so, the program's whole stream with its carriage returns in "
        "the run's folder beside it, windows/run/stderr.txt): demo.py reads the stream whole, with or "
        "without Wine's own stream after it, so the window's opening line and all 30 frames are there, "
        "and says it did; the standard output, not cut, is left as it is; a whole file older than the "
        "run, or one that does not end with the part the log kept, is not read",
        restored and output_left_as_it_is and older_passed_over and other_tail_passed_over and restored_without_wines and
        told_after_the_run and table_written)]


def demo_physics_startup_lines():
    """Check which line of a log tells of the physics library's start-up values."""
    log = ["port link: building", "port window: line 1", LOADER_LINE, "sound: auto output: alsa"]
    physics = demo_log.physics_startup_lines("\n".join(log))
    return [demo_check(
        "after a run demo.py prints the first level's line of the run's log: the loader's word on the "
        "physics library's start-up values, and nothing else",
        physics == [LOADER_LINE] and demo_log.physics_startup_lines(DEMO_LINES) == [])]


def demo_which_logs():
    """Check that demo.py reads only logs written since the run began, the Windows program's among them."""
    return [demo_check(
        "demo.py reads those lines from the run's log and the Windows program's (with the link's "
        "--windows-run), each only when written since the run began",
        new_files_alone(demo_log.run_logs, "run.log"))]


def demo_logs(log):
    """Run all demo.py log checks and return their combined list of results.
    Append subprocess commands and output to log."""
    work = OUT / "demo-frames"
    checks = demo_run_lines() + demo_stretches()
    for part in (lambda: demo_frame_files(log, work), lambda: demo_long_log(log, work),
                 lambda: demo_long_windows_log(work)):
        shutil.rmtree(work, ignore_errors=True)
        checks += part()
        shutil.rmtree(work, ignore_errors=True)
    return checks + demo_physics_startup_lines() + demo_which_logs()
