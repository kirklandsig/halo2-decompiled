"""Check how pictures.py compares pictures of the same screen and how the runner measures the time
from a press to the finished screen.
Start with pictures_of_the_same_screen_are_compared_by_their_writing for picture comparisons.
Start with the_frames_of_a_press_are_counted_to_its_finished_screen for frame timing."""
import os
import shutil
import struct
import subprocess
import tempfile
import time
from typing import NamedTuple

import pictures
from runner import MENUS
from runner.arguments import parse
from runner.linux_program import image_symbols
from runner.loading import load_play_run
from runner.path_run import PathRun
from runner.press_times import (
    FrameSample, FrameWatcher, frame_counter, frame_lines, linux_counter, press_frames, read_parts, read_samples,
    sample_key, timed_presses, upper_median_or_zero, windows_counter, write_samples)
from runner.screens import SCREEN_ID, WINDOWS
from runner.scripts import script_paths, script_settings
from tests.common import build_stand_in, check, replaced, run_python, scratch_root, wait_for, written
from tests.made_up import FakeMemory


def write_bitmap(path, width, height, data):
    """Write a 32-bit BMP without changing the order of the supplied pixel bytes.
    Supply rows from bottom to top for a positive height and from top to bottom for a negative height."""
    with open(path, "wb") as f:
        f.write(b"BM" + struct.pack("<IIIIiiHHIIiiII", 54 + len(data), 0, 54, 40, width, height, 1, 32, 0, len(data),
                                    0, 0, 0, 0) + data)


def draw_picture(path, lines, shift=0, width=160, height=120):
    """A 32-bit picture as the graphics device writes one (its rows bottom up): a backdrop that slopes, moved by SHIFT,
    and at each (row, column, marks) of LINES a line of writing, a bright stroke for each '#'."""
    pixels = [bytes((40 + (x + shift) % 64 // 2,) * 3 + (0,)) for y in range(height) for x in range(width)]
    for y, x, marks in lines:
        for i, c in enumerate(marks):
            if c == "#":
                for down in range(6):
                    pixels[(y + down) * width + x + i] = bytes((230, 220, 210, 0))
    data = b"".join(b"".join(pixels[y * width:(y + 1) * width]) for y in reversed(range(height)))
    write_bitmap(path, width, height, data)


class PictureComparison(NamedTuple):
    """Hold the two missing fractions and the verdict from one row of pictures.py's report.
    Each fraction is the largest share of writing pixels without a nearby match in any sampled
    band of rows. The two fractions measure opposite directions."""
    missing_from_second: float
    missing_from_first: float
    different: bool


@check
def pictures_of_the_same_screen_are_compared_by_their_writing():
    """Checks that pictures.py compares screens by their writing and ignores a moving backdrop.
    A missing row counts as extra in the other direction, and a moved row counts both ways.
    Also checks screens unique to either run and the choice of pairs for the sheets."""
    text = [(10, 20, "#      " * 8), (30, 20, "#       " * 9), (90, 60, "#        " * 7)]
    # (thin dashes that run across the backdrop are no writing)
    dark, dashes = [0] * 160, [200 * (x // 4 % 3 == 0) for x in range(160)]
    marks = pictures.writing([dark] * 5 + [dashes] * 2 + [dark] * 5 + [[200 * (x % 9 == 4) for x in range(160)]] * 7)
    assert not any(marks[:12]) and all(marks[12:]), marks
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        a, b, sheets = (os.path.join(d, n) for n in ("a", "b", "sheets"))
        os.makedirs(a)
        os.makedirs(b)
        for name, lines in (("p-one-010-0x6", text), ("p-one-012-0x13", text[:2]), ("p-one-014-0xe", text),
                            ("p-one-016-0xd", text), ("p-one-018-0x9", text)):
            draw_picture(os.path.join(a, name + ".bmp"), lines)
        for name, lines in (("p-one-010-0x6", text), ("p-one-012-0x13", text), ("p-one-014-0xe", text[:2]),
                            ("p-one-016-0xd", text[:1] + [(38, 20, text[1][2])] + text[2:]), ("p-one-020-0x7", text)):
            draw_picture(os.path.join(b, name + ".bmp"), lines, shift=9)
        # (a level with no menu open moves as it likes)
        draw_picture(os.path.join(a, "p-one-030-0x0.bmp"), text)
        draw_picture(os.path.join(b, "p-one-030-0x0.bmp"), [])
        p = run_python(os.path.join(MENUS, "pictures.py"), (a, b, "--sheets", sheets), timeout=60)
        assert p.returncode == 1, p.stdout + p.stderr
        comparisons = {}
        for line in p.stdout.splitlines():
            if line.startswith("0x"):
                screen, _, _, missing, extra, *_ = line.split()
                comparisons[screen] = PictureComparison(float(missing), float(extra), line.endswith("DIFFERENT"))
        assert comparisons["0x6"] == PictureComparison(0, 0, False), comparisons
        assert comparisons["0x13"] == PictureComparison(0, 1, True), comparisons
        assert comparisons["0xe"] == PictureComparison(1, 0, True), comparisons
        moved = comparisons["0xd"]
        assert moved.missing_from_second > 0.5 and moved.missing_from_first > 0.5 and moved.different, comparisons
        assert "only the first run has a picture of: 0x9" in p.stdout, p.stdout
        assert "only the second run has a picture of: 0x7" in p.stdout, p.stdout
        assert "4 screens compared, 4 pairs of pictures, 3 of them different" in p.stdout, p.stdout
        assert "different in every pair: 0xd (1 of 1), 0xe (1 of 1), 0x13 (1 of 1)" in p.stdout, p.stdout
        assert "0x0" not in comparisons and "not compared: 1 pairs of a level with no menu open" in p.stdout, p.stdout
        files = sorted(os.listdir(sheets))
        assert files == ["sheet-001.png", "sheet-002.png"], files
        # no more than three pairs a screen, from different paths first
        for path in ("q", "r", "s"):
            for folder in (a, b):
                for line in (1, 2):
                    shutil.copy(os.path.join(a, "p-one-010-0x6.bmp"), os.path.join(folder, "%s-%03d-0x6.bmp" % (path,
                                                                                                             line)))
        chosen = pictures.pairs_by_screen(a, b)[0]
        assert [name for name, _, _ in chosen[6]] == ["p-one line 10", "q line 1", "r line 1"], chosen[6]


def made_up_frames(places, frame=0.05, cpu=0.2):
    """Make FrameWatcher samples starting at second 0 and frame 100.
    Each entry in PLACES is (topmost screen, opening ms, closing ms). A positive duration marks a moving frame.
    FRAME and CPU give elapsed and processor seconds per frame."""
    return [FrameSample(round(i * frame, 4), 100 + i, int(1000 * i * frame), i * cpu, i * 0.01, i * 0.002,
                        i * 4096, 0, top, int(opens + goes > 0), opens, goes)
            for i, (top, opens, goes) in enumerate(places)]


@check
def the_frame_counter_and_sample_fields_keep_their_meaning():
    """Check that frame_counter takes the first counter with the right name, and which fields make a sample a new one.
    Also check that a saved file gives its samples back. A row with too many or too few fields keeps those it has.
    A number that cannot be read leaves no samples at all."""
    fields = [("clears", 4, "<I"), ("frames presented", 8, "<Q"), ("frames presented", 16, "<I")]
    assert frame_counter(fields) == (8, "<Q") and frame_counter(fields[:1]) is None
    sample = made_up_frames([(None, 0, 0)])[0]
    assert sample_key(sample) == sample_key(sample._replace(second=1, cpu=2, run=3, queue=4, read=5, clock=6))
    for field in ("frame", "jobs", "top", "moving", "opens", "goes"):
        assert sample_key(sample) != sample_key(sample._replace(**{field: 1})), field
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "frames.tsv")
        write_samples(path, [sample])
        with open(path) as f:
            assert f.readline().split() == "second frame clock cpu run queue read jobs top moving opens goes".split()
        saved = read_samples(path)
        assert saved == [sample] and saved[0].top is None
        with open(path, "a") as f:
            f.write("1\t101\t1000\t1\t0\t0\t1\t0\t6\t0\t0\t0\t9\n2\t102")
        first, extended, short = read_samples(path)
        assert first == sample and extended.top == 6 and extended[-1] == 9 and short == (2, 102)
        written(path, "second\tframe\n1\t101\n2\tbad\n3\t103\n")
        assert read_samples(path) == []


@check
def the_frames_of_a_press_are_counted_to_its_finished_screen():
    """Check the frame count from a press through the first frame presented after the target screen settles.
    One screen closes for four frames while the next opens for six.
    Other cases cover a focus change on the same screen, a temporary screen before the next press
    and presses for which the runner cannot give a count.
    Then check the rows of several presses, their text report and the files of samples and timings."""
    still, new, between = (0x6, 0, 0), (0x13, 0, 0), (0xb6, 0, 0)
    opening = [(0x13, 320, 250)] * 4 + [(0x13, 320, 0)] * 2
    samples = made_up_frames([still] * 10 + opening + [new] * 10)
    parts = dict((n, {"us": 0.05, "game": 0.004, "wait": 0.04, "vertex": 0.001, "pace": 0.005, "draws": 9, "cpu": 0.01})
                 for n in range(101, 130))
    # Pressed in frame 108, read in frame 110, moving from 111 to 116. Frame 117 finishes the measurement.
    got = press_frames(samples, parts, 0.36, 0.46, 0.51, 0x13, 1.2)
    assert (got["frames"], got["to read"], got["moves"], got["opens"], got["goes"]) == (10, 2, 6, 320, 250), got
    assert abs(got["seconds"] - 0.49) < 0.001 and abs(got["cpu"] - 2.0) < 0.001 and abs(got["run"] - 0.1) < 0.001, got
    drawing = got["drawing"]
    assert drawing == {"wait": 0.4, "vertex": 0.01}, got
    assert abs(got["game"] - 0.04) < 0.001 and abs(got["pace"] - 0.05) < 0.001 and got["bytes"] == 40960, got
    # the focus moves on a screen that stays: the runner's own look says when
    got = press_frames(made_up_frames([still] * 20), {}, 0.36, 0.41, 0.41, 0x6, 0.9)
    assert (got["frames"], got["to read"], got["moves"], got["drawing"]) == (2, 1, 0, {}), got
    # a look that came late sees two frames of 0.05 s at once: they are not one of 0.1 s
    got = press_frames(samples[:12] + samples[13:], {}, 0.36, 0.46, 0.51, 0x13, 1.2)
    assert (got["frames"], got["slowest"]) == (10, 0.05), got
    # a screen of its own in between: the one the next press finds is the finished one
    twice = made_up_frames([still] * 5 + [(0xb6, 250, 0)] * 3 + [between] * 4 + [(0x13, 0, 250)] * 3 + [new] * 5)
    got = press_frames(twice, {}, 0.16, 0.21, 0.26, 0x13, 0.99)
    assert (got["frames"], got["moves"], got["opens"], got["goes"]) == (13, 6, 250, 250), got
    # never at rest before the next press; and a press from before the first sample
    assert press_frames(samples, {}, 0.36, 0.46, 0.51, 0x13, 0.7) is None
    assert press_frames(samples, {}, -1.0, 0.46, 0.51, 0x13, 1.2) is None
    # Check the press rows and their text report. Only the first press has a recorded screen change.
    rows = [{"line": 1, "note": "one", "run second": 0.36, "read": {"second": 0.46, "before": 0.45, "on": 0x6}},
            {"line": 2, "note": "two", "run second": 1.2, "read": {"second": 1.21, "before": 1.2, "on": 0x13},
             "top after": 0x13}, {"line": 3, "note": "three", "run second": 1.22, "read": None}]
    timed_presses(rows, [0.51], samples, parts)
    assert rows[0]["frames"]["frames"] == 10 and rows[1]["frames"] is None and rows[2]["frames"] is None, rows
    text = "\n".join(frame_lines(rows))
    assert "1 presses, median 10 frames" in text and "line 1, one" in text and "80%" in text, text
    assert frame_lines(rows[1:]) == []
    # If the next press with a read has a missing or zero time, its read sets the deadline.
    # The last press with a read and a press time uses its own final screen.
    for at in (None, 0.0):
        following = {**rows[1], "run second": at}
        pair = [rows[0].copy(), following]
        timed_presses(pair, [0.51], samples, parts)
        assert pair[0]["frames"] == rows[0]["frames"], pair
        following["read"] = {"second": 0.7, "on": 0x13}
        timed_presses(pair, [0.51], samples, parts)
        assert pair[0]["frames"] is None, pair
    last = {**rows[0], "top after": 0x13}
    timed_presses([last], [0.51], samples, parts)
    assert last["frames"] == rows[0]["frames"], last
    summary = "\n".join(frame_lines([rows[0], last]))
    assert "2 presses" in summary and "wait 80%" in summary, summary
    assert upper_median_or_zero([]) == 0.0
    assert upper_median_or_zero([8, 1, 3, 2]) == 3
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "x.tsv")
        write_samples(path, samples)
        assert read_samples(path) == samples
        written(path, "frame\tus\tgame\twait\tdraws\n1\t50000\t4000\t40000\t9\n2\t500")
        assert read_parts(path) == {1: {"us": 0.05, "game": 0.004, "wait": 0.04, "draws": 9 / 1e6}}
        assert read_parts(path + "-none") == {} and read_samples(path + "-none") == []


FRAMES_STAND_IN = """
/* a program whose memory is laid out as the window manager's: a screen that
   opens for ten frames, then stands still. It goes on to the next frame when
   it is given a byte */
#include <stdio.h>
#include <string.h>
enum
{
	current_screen = 0x40c, previous_screen = current_screen + 0x28, clock_ms = 0x20,
	screen_id = 0x70, animation = 0x34, duration = 0x54,
	opening = 0, closing = 3, idle = 4
};
static unsigned char manager[0x700], screen[0x80], old[0x80];
static unsigned int frames;
static void put(unsigned char *at, unsigned int value) { memcpy(at, &value, 4); }
int main(void)
{
	int i;
	put(manager + current_screen, (unsigned int)(size_t)screen);
	put(screen + screen_id, 0x13);
	put(screen + animation, opening);
	put(screen + duration, 320);
	put(manager + previous_screen, (unsigned int)(size_t)old);
	put(old + screen_id, 0x6);
	put(old + animation, closing);
	put(old + duration, 250);
	printf("%u %u\\n", (unsigned int)(size_t)manager, (unsigned int)(size_t)&frames);
	fflush(stdout);
	for (i = 0; i < 60; i++)
	{
		if (i == 10)
		{
			put(screen + animation, idle);
			put(manager + previous_screen, 0);
		}
		put(manager + clock_ms, i * 20);
		if (getchar() == EOF)
			return 1;
		frames++;
	}
	return 0;
}
"""


@check
def the_frames_are_read_from_a_running_program():
    """Check that FrameWatcher sees each of the stand-in's 60 frames, which go on once they are seen, reads both animation
    lengths during the transition and stops when the program exits."""
    with tempfile.TemporaryDirectory() as d:
        image = build_stand_in(os.path.join(d, "frames"), FRAMES_STAND_IN)
        game = subprocess.Popen([image], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        manager, frames = [int(x) for x in game.stdout.readline().split()]
        watcher = FrameWatcher(game.pid, lambda: {"manager": manager, "frames": (frames, "<I"), "jobs": None},
                               WINDOWS, time.time(), every=0.002)
        watcher.start()
        for frame in range(60):
            seen = wait_for(lambda: watcher.samples and watcher.samples[-1].frame == frame)
            assert seen, "frame %d was not seen" % frame
            game.stdin.write("+")
            game.stdin.flush()
        game.wait(300)
        watcher.join(300)
        assert not watcher.is_alive(), "the watcher outlives its program"
        got = watcher.samples
        read = [s for s in got if s.top is not None]  # The final look can coincide with the program's exit.
        assert set(range(60)) <= {s.frame for s in got} and len(got) - len(read) <= 1 and read[-1].top == 0x13, got[-3:]
        # (the stand-in counts frame 10 first and stops its two screens after that, one by one)
        moving = [s for s in got if s.moving]
        whole = [s for s in moving if s.frame < 10]
        assert whole and all((s.top, s.moving, s.opens, s.goes) == (0x13, 1, 320, 250) for s in whole), whole[-2:]
        assert moving[-1].frame in (9, 10), moving[-2:]
        assert all(b.cpu >= a.cpu and b.run >= a.run for a, b in zip(got, got[1:])), "a processor time that goes back"


class MemoryInMotion(FakeMemory):
    """A program that goes on from frame 0 to frame 1, which is on another screen, as soon as its window manager has
    been read."""
    FRAMES, MANAGER, SCREENS = 0x100, 0x1000, (0x3000, 0x4000)

    def __init__(self):
        FakeMemory.__init__(self)
        self.show(0)

    def show(self, frame):
        """Set the frame counter and point the window manager to screen 0x6 for frame 0 or 0x13 for frame 1."""
        self.put(self.FRAMES, frame)
        self.put(self.MANAGER + WINDOWS[0][1], self.SCREENS[frame])
        self.put(self.SCREENS[frame] + SCREEN_ID, (0x6, 0x13)[frame])

    def read(self, n):
        got = FakeMemory.read(self, n)
        if self.at == self.MANAGER:
            self.show(1)
        return got


@check
def a_frame_that_comes_while_the_program_is_read_leaves_no_sample():
    """A sample whose screens were read while the game went on to its next frame is left out, and the next one has the
    count and the screen of the same frame."""
    mem = MemoryInMotion()
    watcher = FrameWatcher(os.getpid(), None, WINDOWS, time.time())
    watcher.addresses = {"manager": mem.MANAGER, "frames": (mem.FRAMES, "<I"), "jobs": None}
    with open("/proc/self/schedstat", "rb") as thread, open("/proc/self/io", "rb") as files:
        assert watcher.look(mem, thread, files) is None, "a sample from between two frames"
        sample = watcher.look(mem, thread, files)
    assert (sample.frame, sample.top) == (1, 0x13), sample


@check
def the_devices_count_of_frames_is_found_in_both_programs():
    """--times reads the graphics device's count of frames where port/linker/ finds it: here in a small Linux program,
    and in a Windows program's map, that have the device's record under its own name."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        source = "char port_graphics[0x10000];\nint main(void) { return port_graphics[1]; }\n"
        image = build_stand_in(os.path.join(d, "device"), source)
        starts = dict((name, at) for at, name in image_symbols(image))["port_graphics"]
        at, kind = linux_counter(image, d)
        assert 0 <= at - starts < 0x10000 and kind in ("<I", "<Q"), (at, starts, kind)
        row = " 0003:00000000       _port_graphics      00500000     device.obj\n"
        at, kind = windows_counter(written(os.path.join(d, "device.map"), row), d)
        assert 0 <= at - 0x500000 < 0x10000 and kind in ("<I", "<Q"), (at, kind)


@check
def runs_side_by_side_find_the_frame_count_apart():
    """Each run gives the program that finds the frame count a folder of its own. With one folder for all,
    a run could start the program while another run is still writing it."""
    folders = []

    class NoWatch:
        def __init__(self, *words):
            folders.append(words[-1])

        def run(self, command):
            return None
    args, play = parse("", ["settings", "profiles"]), load_play_run()
    with replaced(Watch=NoWatch):
        for path in script_paths(args.scripts):
            PathRun(args, play, path, [], script_settings(path)[0], None, print).watch(None, None)
    assert len(folders) == len(set(folders)) == 2, folders


@check
def bitmap_rows_keep_their_order_and_colors():
    """Both row orders give the same brightness and half-size RGB, including the last of three rows.
    Also check which strokes tall keeps: those three rows high, with a pixel of sideways movement allowed."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, "rows.bmp")
        rows = [bytes((b, g, r, 255)) + bytes(4) for b, g, r in ((3, 2, 1), (4, 6, 5), (7, 8, 9))]
        for height, order in ((-3, rows), (3, reversed(rows))):
            write_bitmap(path, 2, height, b"".join(order))
            # The reader also accepts uncompressed pictures with both length fields left at zero.
            with open(path, "r+b") as f:
                for offset in (2, 34):  # file size and pixel data size
                    f.seek(offset)
                    f.write(bytes(4))
            assert pictures.read_gray(path) == (2, 3, [[3, 0], [6, 0], [9, 0]])
            assert pictures.read_rows(path) == [bytes((1, 2, 3)), bytes((9, 8, 7))]
    assert pictures.tall([]) == []
    assert pictures.tall([1, 2, 1]) == [1, 2, 1]
    assert pictures.tall([1, 2, 4]) == [0, 2, 0]
