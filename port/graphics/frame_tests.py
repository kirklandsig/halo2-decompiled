"""Run frame_test.cpp, draw_test.cpp and pixel_test.cpp on the headless device and on Vulkan.
Compare frames, depth words and frame files across runs. Check the work each backend
reports when a setting changes.

Start at run_frame_tests. FrameTest.go runs one test under the settings that affect it.
FrameTest.look_at checks each run on its own. FrameTest.compare checks the runs together."""

import concurrent.futures
import os
import pathlib
import re

from graphics_tools import (
    OUT, SOFTWARE_VULKAN_DEVICE, WINDOW_DRIVER, build_test, checksum, drawn_lines,
    frame_file_known, picture_rows, run_built)
from watch_tests import check_picture_matches_requested_frame, parse_frame_lines, prepare_frame_window

# All three tests know the expected pixels of frame 4. Use it for the file comparisons unless a run asks
# for another frame.
FRAME_TESTS = ["frame_test.cpp", "draw_test.cpp", "pixel_test.cpp"]
FRAME_FILE_NUMBER = 4
FRAME_RUNS_AT_ONCE = 3  # runs of a frame test side by side
WINDOW_MODES = ("headless-window", "vulkan-window")
# Test the background frame writer in graphics_frame_file.c. Run frame_test.cpp without a frame
# number or a delay between writes. The presenting thread writes the first frame. The writer
# thread writes every later frame it can take. The final picture must match the size and checksum
# of the frame named in its notes. That frame must be later than the first.
# The headless runs use copies made in the software queue. EVERY_CHECK_MODE also waits for
# the queued work and compares each copy with the target's memory.
EVERY_CHECK_MODE = "headless-every-check"
EVERY_MODES = ("headless-every", "vulkan-every", EVERY_CHECK_MODE)
# the frame file's notes alone, every frame, in frame_test.cpp: no picture written, the last presented frame's notes
# left, no temporary file
NOTES_MODE = "headless-notes"
# Limit the space for triangle corners so even a short run can use up a ring part. Each command buffer has
# its own part of the rings for corners, uniform slots and texels (vulkan/state.h). TURNS_ROOM limits the bytes
# usable for corners in each part. If a part fills while recording, submit without waiting and switch buffers.
# The notes count these turns.
TURNS_MODE = "vulkan-turns"
TURNS_ROOM = 8192
VERTEX_MODES = ("headless-vertex-words", "headless-vertex-check")
STREAM_ROWS_CHECK_MODE = "headless-stream-rows-check"
CODE_CHECK_MODE = "headless-vertex-code-check"
WAITS_MODE = "headless-waits"
SWIZZLED_CHECK_MODE = "headless-swizzled-check"
SWIZZLED_OPEN_MODE = "headless-swizzled-open"
DELAY_MODE = "headless-delay"
DELAY_US = 300
EARLY_OFF_MODE = "vulkan-no-early-depth"
FLOAT_DEPTH_MODE = "vulkan-float-depth"
BYTES_MODE = "vulkan-texture-bytes"
LANES_MODE = "vulkan-own-lanes"
STATE_READ_MODE = "vulkan-state-read"
FOURS_OFF_MODE = "vulkan-four-floats"
PLACES_CHECK_MODE = "vulkan-places-check"
# The runs with a setting turned: the tests each is made for, its settings (their names without HALO2_PORT_) and what it
# is, for the report. Every one must leave the plain run's own frames, depth words and frame file; what else the count
# of its work must show is held below, by the lines the tests print.
SETTING_MODES = {
    VERTEX_MODES[0]: (("draw_test", "pixel_test"), {"VERTEX_PLAN": "0", "VERTEX_REUSE": "0", "STREAM_PLAN": "0"},
                      "the vertex programs' words read at every vertex"),
    VERTEX_MODES[1]: (("draw_test", "pixel_test"), {"VERTEX_PLAN": "check", "STREAM_PLAN": "check"},
                      "every vertex run by the plan and by its program's words, and compared"),
    STREAM_ROWS_CHECK_MODE: (("draw_test",), {"STREAM_ROWS": "check"},
                             "the streams read into the rows and at the vertex, and compared"),
    CODE_CHECK_MODE: (("draw_test",), {"VERTEX_CODE": "check"}, "the vertex programs' code and the loops compared"),
    WAITS_MODE: (("pixel_test",), {"RASTER_CLEAR": "0", "RASTER_VISIBILITY": "0", "FRAME_FILE_QUEUE": "0",
                                   "RESOURCE_WAITS": "0", "OUTSIDE": "0"},
                 "every clear, swizzled copy, lock and visibility test's draw after a wait for all queued draws"),
    SWIZZLED_CHECK_MODE: (("pixel_test",), {"SWIZZLED_QUEUE": "check", "RESOURCE_WAITS": "check"},
                          "the queued swizzled copies compared with the device's own"),
    SWIZZLED_OPEN_MODE: (("pixel_test",), {"SWIZZLED_QUEUE": "open"},
                         "the swizzled copies into rows in the queue, those back the device's own"),
    # a delay makes it easier to catch a frame, texture or count read too early
    DELAY_MODE: (("pixel_test",), {"RASTER_DELAY": str(DELAY_US)}, "every band of a queued draw kept back %d us" % DELAY_US),
    EARLY_OFF_MODE: (("pixel_test",), {"VULKAN_DEPTH_READ": "0"}, "no early depth test"),
    # the depths read as colors, the shadow maps and the carried depths are then made from floats
    FLOAT_DEPTH_MODE: (("pixel_test",), {"VULKAN_DEPTH_FLOAT": "1"}, "the floating-point depth buffer"),
    BYTES_MODE: (("pixel_test",), {"VULKAN_TEXTURE_BYTES": "1"}, "the textures' images of bytes, as on a card"),
    LANES_MODE: (("pixel_test",), {"VULKAN_FIRST_LANE": "0"}, "the triangle's flat numbers read by each lane, as on a card"),
    STATE_READ_MODE: (("pixel_test",), {"VULKAN_FIXED_STATE": "0"}, "the texel reads' state from the uniform buffer"),
    FOURS_OFF_MODE: (("pixel_test",), {"VULKAN_TEXTURE_FOURS": "0"}, "the textures' images of four floats"),
    PLACES_CHECK_MODE: (("pixel_test",), {"PLACES": "check"}, "each draw's places compared with its triangles written out"),
}
# A timed write can land on a frame known only by its "drawn" checksum, such as frame 5 of draw_test.cpp.
# Request the first such frame by number to exercise that check regardless of timing. Skip this run if there is none.
DRAWN_MODE = "headless-drawn"


def only_drawn(frames, drawn):
    """the frames the test knows only by their drawn line (none, or another
    checksum, on their frame line), lowest first"""
    return sorted(n for n, value in drawn.items() if n not in frames or frames[n][2] != value)


def frame_file_presented(picture, frames, drawn):
    """Return matching frame numbers in ascending order, without consulting the notes.
    A "frame" line supplies both size and checksum. A "drawn" checksum counts only if
    all the "frame" lines give the picture's size."""
    if picture is None:
        return []
    sizes = set(shape[:2] for shape in frames.values())
    value = checksum(picture[2])
    return sorted(n for n in set(frames) | set(drawn)
                  if (n in frames and frames[n][:2] == picture[:2] and frames[n][2] == value) or
                  (n in drawn and drawn[n] == value and sizes == {picture[:2]}))


def frame_times_fine(path, mode):
    """Check the HALO2_PORT_GRAPHICS_TIMES file. Return (success, report text).

    Rows must run from frame 1 through at least FRAME_FILE_NUMBER. Each frame's times
    must add up to its total, allowing for rounding to whole microseconds.
    The second thread can work alongside the game, so the sum can exceed the total.
    A missing setting, an empty setting and "0" all turn the second thread off.
    Check drawing time, device waits and render passes against the selected backend.
    The cpu column measures the game thread's own processor time in microseconds."""
    try:
        lines = path.read_text().splitlines()
    except OSError:
        return False, "FAILS (no file)"
    header = lines[0].split("\t") if lines else []
    counted = ["waits", "draws", "triangles", "passes", "switches", "barriers", "copies", "cpu"]
    parts = header[2:-len(counted)]
    wanted = ["game", "push", "vertex", "draw", "record", "compared", "texture", "pipeline", "memory", "wait", "raster",
              "clear", "present", "check", "file", "pace", "second"]
    if header[:2] != ["frame", "us"] or parts != wanted or header[-len(counted):] != counted:
        return False, "FAILS (header %r)" % header
    rows = []
    for line in lines[1:]:
        cells = line.split("\t")
        if len(cells) != len(header) or not all(c.isdigit() for c in cells):
            return False, "FAILS (row %r)" % line
        rows.append([int(c) for c in cells])
    numbers = [row[0] for row in rows]
    if not rows or numbers != list(range(1, len(rows) + 1)) or len(rows) < FRAME_FILE_NUMBER:
        return False, "FAILS (frames %r)" % numbers[:10]
    column = {name: i for i, name in enumerate(header)}
    second = os.environ.get("HALO2_PORT_SECOND_THREAD") not in (None, "", "0")
    for row in rows:
        elapsed = sum(row[2:2 + len(parts)])
        more = elapsed - row[1]
        if more < -len(parts) - 1 or (more > len(parts) + 1 and not second):
            return False, "FAILS (frame %d: parts %d us, frame %d us)" % (row[0], elapsed, row[1])

    def total(name):
        return sum(row[column[name]] for row in rows)

    waits = total("waits")
    draws = total("draws")
    passes = total("passes")
    drawing = total("draw") + total("record") + total("raster") + total("vertex")
    if mode == "vulkan":
        fine = waits > 0 and total("wait") > 0 and (draws == 0 or passes > 0)
    else:
        fine = waits == 0 and total("wait") == 0 and passes == 0 and (draws == 0 or total("raster") > 0)
    fine = fine and (draws == 0 or drawing > 0)
    words = "%d rows, one per presented frame; parts add up to each frame's time; %d draws, %d waits for the host " \
        "device, %d render passes; %s" % (len(rows), draws, waits, passes, ", ".join(
            "%s %.1f ms" % (name, total(name) / 1000.0) for name in parts if total(name)))
    return fine, words if fine else "FAILS (%s)" % words


# What each mode changes, in words for the report. FrameTest.frame adds them to a run's own line. run_names uses them
# where runs are compared, with words of its own for the plain, checked and host blend runs on Vulkan.
# HOST_BLEND_DESCRIPTION is for the lines about the host blend run alone.
HOST_BLEND_DESCRIPTION = "the host device's blend (as on a host without ordered attachment reads)"
MODE_DESCRIPTIONS = {
    "headless-one-thread": "one drawing thread",
    TURNS_MODE: "a ring's part used up every few triangles",
    **{mode: "the window on" for mode in WINDOW_MODES},
    **{mode: setting[2] for mode, setting in SETTING_MODES.items()},
}


def run_names(modes):
    """The other runs a frame is compared with, in words."""
    others = {**MODE_DESCRIPTIONS, "vulkan": "plain", "vulkan-check": "both paths compared",
              "vulkan-host-blend": "the card's blend, compared"}
    names = []
    for path, called in (("vulkan", "the Vulkan backend's"), ("headless", "the headless device's")):
        words = [others[mode] for mode in modes if mode.startswith(path) and mode in others]
        if words:
            names.append("%s (%s)" % (called, "; ".join(words)))
    return " and ".join(names)


# ---------------------------------------------------------------------------
# one run of a frame test

# where the runs differ from a plain one, beside SETTING_MODES
EVERY_FRAME = {"HALO2_PORT_FRAME_FILE_SECONDS": "0"}
MODE_SETTINGS = {
    "headless-every": EVERY_FRAME,
    "vulkan-every": EVERY_FRAME,
    EVERY_CHECK_MODE: dict(EVERY_FRAME, HALO2_PORT_FRAME_FILE_QUEUE="check"),
    NOTES_MODE: dict(EVERY_FRAME, HALO2_PORT_FRAME_NOTES="1"),
    # ask for one drawing thread instead of four and check for the same bytes
    "headless-one-thread": {"HALO2_PORT_RASTER_THREADS": "1"},
    TURNS_MODE: {"HALO2_PORT_VULKAN_RING_PARTS": "1", "HALO2_PORT_VULKAN_RING_ROOM": str(TURNS_ROOM)},
    # the card's image and the headless device's memory side by side, compared at every presented frame
    "vulkan-check": {"HALO2_PORT_GRAPHICS_CHECK": "1"},
    # the same on a card whose shaders do not read the target in the order pixels are drawn: its own unit blends, a step or
    # a few apart where it did, which the checks allow
    "vulkan-host-blend": {"HALO2_PORT_GRAPHICS_CHECK": "1", "HALO2_PORT_VULKAN_HOST_BLEND": "1"},
    # the backend asked for and no card to be had: one backend-off message, and the headless device goes on
    "vulkan-refused": {"HALO2_PORT_VULKAN_DEVICE": "no such device"},
}
# the runs with no frame number: the newest frame, every frame the writer can take, or the notes alone
UNNUMBERED = ("headless-newest", NOTES_MODE) + EVERY_MODES


class Run:
    """one run of a frame test: what it is given, then (look) what it left"""

    def __init__(self, stem, mode, number=FRAME_FILE_NUMBER):
        """Choose the run's output files and put its settings in self.env. Old output files are removed.
        NUMBER selects the frame in numbered runs."""
        self.mode = mode
        name = "%s-%s" % (stem, mode)
        self.frame_file = OUT / (name + ".bmp")
        self.notes_file = OUT / (name + ".bmp.txt")
        # pixel_test logs drawn tests at their end and reads of their own results
        self.visibility_log = OUT / (name + "-visibility.txt")
        # where each frame's time went, a row a frame
        self.times_file = OUT / (name + "-times.tsv")
        for left in (self.frame_file, self.notes_file, self.visibility_log, self.times_file):
            left.unlink(missing_ok=True)
        env = dict(os.environ, HALO2_PORT_RASTER_THREADS="4")
        for unset in ("HALO2_PORT_FRAME_FILE", "HALO2_PORT_WINDOW_FRAME_FILE", "HALO2_PORT_GRAPHICS_TIMES"):
            env.pop(unset, None)
        if mode.startswith("vulkan"):
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
            env.setdefault("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        if mode in WINDOW_MODES:
            self.open_window(env, name, number)
        else:
            if mode not in UNNUMBERED:
                env["HALO2_PORT_FRAME_NUMBER"] = str(number)
            env["HALO2_PORT_FRAME_FILE"] = str(self.frame_file)
        if stem == "pixel_test":
            env["HALO2_PORT_VISIBILITY_LOG"] = str(self.visibility_log)
        if mode in ("headless", "vulkan") + WINDOW_MODES:
            env["HALO2_PORT_GRAPHICS_TIMES"] = str(self.times_file)
        env.update(MODE_SETTINGS.get(mode, {}))
        if mode in SETTING_MODES:
            env.update(("HALO2_PORT_" + setting, value) for setting, value in SETTING_MODES[mode][1].items())
        self.env = env

    def open_window(self, env, name, number):
        """Configure the run to capture the numbered frame handed to the window.
        The usual frame file would make the run wait for the card to read back that frame.
        The window's copy must match the size and checksum of the test's expected frame.
        Its file must match the headless file byte for byte.

        Delete and recreate the run's runtime folder. Use a video driver that shows nothing,
        remove access to the display and keep the gamepad code from reading devices."""
        prepare_frame_window(env, name, self.frame_file, number)
        assert WINDOW_DRIVER in ("dummy", "offscreen") and not any(display in env for display in (
            "DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET"))

    def look(self, result):
        """what the run printed and wrote"""
        self.result = result
        self.lines = result["output"].splitlines()
        self.whole = result["status"] == 0 and result["done"]
        self.backend = next((line[8:] for line in self.lines if line.startswith("backend ")), "?")
        self.on_card = self.backend.startswith("vulkan")
        self.picture = picture_rows(self.frame_file)
        try:
            self.notes = self.notes_file.read_text().splitlines()
        except OSError:
            self.notes = []
        # the frames by the test's own lines: {number: (width, height, checksum)}
        self.frames = parse_frame_lines(self.lines)
        # and by what the device held right before each was presented
        self.drawn = drawn_lines(result["output"])
        return self

    def said(self, start):
        """Return the lines that begin with start, with that prefix removed."""
        return [line[len(start):] for line in self.lines if line.startswith(start)]

    def numbers(self, start, count):
        """Return the first row after the prefix with exactly count signed integers, or None."""
        rows = [rest.split() for rest in self.said(start + " ")]
        return next(([int(word) for word in row] for row in rows
                     if len(row) == count and all(re.fullmatch(r"-?\d+", word) for word in row)), None)

    def note(self, start, count=None):
        """Read integers from the first matching note, or None if it is absent.
        With count, require that many unsigned fields in the last column.
        Other notes have their numbers in the second column and can include signs."""
        line = next((line for line in self.notes if line.startswith(start)), None)
        if line is None:
            return None
        fields = line.split("\t")[-1 if count is not None else 1].split(", ")
        if count is not None and (len(fields) != count or not all(word.isdigit() for word in fields)):
            return None
        return [int(word) for word in fields]

    def noted_frame(self):
        return (self.note("frame\t") or [0])[0]

    def checks(self, *kinds):
        return [check for kind in kinds for check in self.result["checks"].get(kind, [])]

    def frame_checks(self):
        """Return one list of frame checks in report order and the number that passed."""
        checks = self.checks("frame", "depth", "draw", "pixel")
        return checks, passed(checks)

    def left_over(self):
        """the names of the temporary files still there"""
        files = [pathlib.Path(str(name) + ".tmp") for name in (self.frame_file, self.notes_file)]
        return [path.name for path in files if path.exists()]

    def holds(self, number):
        """Whether the picture's size and checksum match the test's "frame" line for this number."""
        return check_picture_matches_requested_frame(number, self.picture, self.frames)


def passed(checks):
    return sum(1 for state, _ in checks if state == "PASS")


# ---------------------------------------------------------------------------
# a frame test in all of its runs

MODES = ("headless", "headless-one-thread", "vulkan", "vulkan-check", "vulkan-host-blend", "headless-newest", DRAWN_MODE,
         "vulkan-refused", TURNS_MODE) + WINDOW_MODES + EVERY_MODES + (NOTES_MODE,) + tuple(SETTING_MODES)


class FrameTest:
    """one of FRAME_TESTS in all of its runs, and the report on them"""

    def __init__(self, test, report, require_vulkan):
        self.test, self.stem = test, pathlib.Path(test).stem
        self.report, self.require_vulkan = report, require_vulkan
        self.failed = False
        self.runs = {}                      # those whose frame file is to be the plain run's: {mode: run}
        self.counts = {}                    # COUNTED's numbers: {first words: {mode: numbers}}
        self.only_drawn = []                # the frames the headless run knows only by their drawn line
        self.depth_words = {}               # the checksums of depth words each run prints
        self.window_off = {}                # the runs without the window's switch: whether it stayed off
        self.answers_left_out = 0
        self.visibility_late = {}           # the visibility tests that ended with a count still to come
        self.given = self.turned = None     # the presents that did not wait; the parts of rings used up

    def record_check(self, fine, line):
        """Append the result and remember whether any check has failed."""
        self.report.append(line)
        self.failed = self.failed or not fine

    # ---- the runs ----

    def run(self, mode):
        """Prepare the Run for this mode without starting it. Return None where this test has no such run."""
        if mode in EVERY_MODES + (NOTES_MODE,) and self.stem != "frame_test" or \
                mode == DRAWN_MODE and not self.only_drawn or \
                mode in SETTING_MODES and self.stem not in SETTING_MODES[mode][0]:
            return None
        return Run(self.stem, mode, self.only_drawn[0]) if mode == DRAWN_MODE else Run(self.stem, mode)

    def go(self, exe, log):
        """every run, FRAME_RUNS_AT_ONCE side by side (each writes files of its own name), looked at in the modes' order. The
        headless one goes first and alone, as what it drew decides whether DRAWN_MODE has a run"""
        first = self.run(MODES[0])
        self.look_at(first.look(run_built(exe, log, first.env, first.mode)))
        rest = [run for run in map(self.run, MODES[1:]) if run]
        with concurrent.futures.ThreadPoolExecutor(FRAME_RUNS_AT_ONCE) as pool:
            for run, result in zip(rest, pool.map(lambda run: run_built(exe, log, run.env, run.mode), rest)):
                self.look_at(run.look(result))
        self.compare()

    def look_at(self, run):
        """what one run must show by itself; those that leave the plain run's frame are kept for compare"""
        headless_or_using_vulkan = run.mode == "headless" or run.on_card
        if self.window(run) is False:
            checks, good = run.frame_checks()
            if not run.whole or not checks or good != len(checks):
                self.record_check(False, "  FAIL frame (%s): %d checks passed out of %d, exit %s" % (
                    run.mode, good, len(checks), run.result["status"]))
            return
        if run.mode in ("headless", "vulkan") and headless_or_using_vulkan:
            self.times(run)
        if run.mode in ("headless", "vulkan", "vulkan-check") and headless_or_using_vulkan:
            self.presents(run)
            self.waits(run)
        if self.stem == "pixel_test" and (run.mode in ("headless", WAITS_MODE) or
                                          run.mode in ("vulkan", "vulkan-check") and run.on_card):
            self.visibility(run)
        if run.mode == "vulkan-refused":
            self.refused(run)
            return
        if run.mode.startswith("vulkan") and not run.on_card:
            self.no_card(run)
            return
        self.depth_words[run.mode] = run.said("depth words ")
        if run.mode == NOTES_MODE:
            self.notes_alone(run)
        elif run.mode == "headless-newest":
            self.newest_file(run)
        elif run.mode == DRAWN_MODE:
            self.drawn_file(run)
        elif run.mode in EVERY_MODES:
            self.every_file(run)
        else:
            self.frame(run)

    def frame(self, run):
        """Check a run that saves frame FRAME_FILE_NUMBER. Every frame, depth, draw and pixel check
        must pass, and the file must match that frame's size and checksum.
        Keep the run and its COUNTED numbers for compare."""
        if run.mode in VERTEX_MODES or run.mode == "headless":
            self.vertex_stage(run)
        if run.mode == "headless":
            self.only_drawn = only_drawn(run.frames, run.drawn)
        if run.mode == TURNS_MODE:
            self.rings(run)
        checks, good = run.frame_checks()
        held = run.holds(FRAME_FILE_NUMBER)
        also = MODE_DESCRIPTIONS.get(run.mode)
        if run.mode in WINDOW_MODES:
            also += " (the library's %s driver)" % WINDOW_DRIVER
        elif run.mode == "vulkan-host-blend":
            also = HOST_BLEND_DESCRIPTION
        self.record_check(
            good == len(checks) and checks and held and run.whole,
            "frame (%s, %s): %d checks pass (%d of them the depth buffer's, %d the draws', %d the pixel stage's), %d "
            "fail; frame file: frame %d %s" % (
                self.test, run.backend + (", " + also if also else ""), good, passed(run.checks("depth")),
                passed(run.checks("draw")), passed(run.checks("pixel")), len(checks) - good, FRAME_FILE_NUMBER,
                "(%d x %d) matches the test's frame size and checksum%s" % (
                    *run.picture[:2], " (the frame the window got)" if run.mode in WINDOW_MODES else "")
                if held else "FAILS"))
        self.report.extend("  FAIL frame (%s): %s" % (run.mode, what) for state, what in checks if state != "PASS")
        if not run.whole:
            self.report.append("%s (%s): stopped early or failed (exit %s)" % (self.test, run.mode, run.result["status"]))
        if run.mode == FLOAT_DEPTH_MODE and "depth buffer: 32-bit float depth" not in run.result["output"]:
            self.record_check(False, "  FAIL %s, %s: not on the floating-point depth buffer" % (self.test, run.mode))
        self.runs[run.mode] = run
        for start, (stem, count, modes, _) in COUNTED.items():
            if self.stem == stem and (modes is None or run.mode in modes):
                self.counts.setdefault(start, {})[run.mode] = run.numbers(start, count)

    # ---- what a run must show by itself ----

    def window(self, run):
        """Check whether the window receives frames when enabled and stays idle when disabled.
        With the window off, the device must leave the library unloaded and skip the window calls.
        With it on, check the driver, the calls and how far the display trails the presented frames.
        Report the window check as skipped if the window fails to open and return False in that case."""
        # "window <state> <frames shown> <width> <height> <scale> <library loaded>" (test.h): 0 off, 1 open, 2 failed
        state = run.numbers("window", 6)
        # the calls of the window's answer from the draws, made and left out
        answers = run.numbers("window answers", 2)
        said = [line[8:] for line in run.lines if line.startswith("stderr: port window")]
        if run.mode not in WINDOW_MODES:
            # off: no frame shown, nothing said, the library not loaded, its answer never called
            self.window_off[run.mode] = state is not None and state[0] == state[1] == state[5] == 0 and not said and \
                answers is not None and answers[0] == 0
            self.answers_left_out += answers[1] if answers else 0
            return
        if state is not None and state[0] == 2:
            self.report.append("window (%s, %s): NOT RUN: no window here (%s)" % (
                self.test, run.mode, said[0] if said else "no note"))
            return False
        try:
            presented = max(len(run.times_file.read_text().splitlines()) - 1, 0)
        except OSError:
            presented = 0
        # allow a lag of one frame in the headless window run and two in the Vulkan window run.
        # The software path can queue a copy for the next present. Vulkan can copy with the present's commands.
        headless = run.mode == "headless-window"
        opened = [line for line in said if " x " in line and "video driver %s" % WINDOW_DRIVER in line]
        fine = state is not None and state[0] == 1 and presented > 0 and \
            presented - (1 if headless else 2) <= state[1] <= presented and state[5] == 1 and len(opened) == 1 and \
            answers is not None and answers[0] > 0 and answers[1] == 0
        lag = presented - state[1] if fine else 0
        behind = " (%d frame%s behind the present)" % (lag, "" if lag == 1 else "s") if lag else ""
        self.record_check(fine, "window (%s, %s): %s" % (
            self.test, "headless" if headless else run.backend,
            "shown %d of %d presented frames%s, the window %d x %d at the end, on the library's %s driver (no display); its "
            "answer called %d times from the draws" % (
                state[1], presented, behind, state[2], state[3],
                WINDOW_DRIVER, answers[0])
            if fine else "FAILS (state %r, %d presented, said %r, answers %r)" % (state, presented, said[:3], answers)))

    def times(self, run):
        """Check the timing of each frame. Check that the counts for each cause of a copy
        from the backend's image to memory add up to the total number of copies."""
        fine, what = frame_times_fine(run.times_file, run.mode)
        total, by = run.note("copies of the backend's image to the memory\t"), run.note("of them, by what asked: a lock,")
        summed = bool(total) and bool(by) and total[0] == sum(by)
        self.record_check(fine and summed, "frame times (%s, %s): %s; copies back to memory by what asked: %s" % (
            self.test, run.mode, what, "%s, adding up to %s" % (", ".join(map(str, by)), total[0]) if summed else
            "FAILS (%r, %r)" % (total, by)))

    def presents(self, run):
        """Check the note that counts the presents whose commands went to the card without a wait.
        The plain Vulkan run must have the note, but its count may be 0: a test that reads its frame back before each
        present leaves nothing to give, and the frame written to the file is read back with a wait. run_frame_tests
        therefore checks the sum over the frame tests. With the check every present waits, and the headless device
        gives none, so in those runs all three numbers of the note must be 0."""
        given = run.note("presents whose commands went to the host device without a wait")
        if run.mode == "vulkan":
            self.given = given[0] if given else None
        fine = bool(given) if run.mode == "vulkan" else given == [0, 0, 0]
        self.record_check(fine, "presents without a wait (%s, %s): %s" % (
            self.test, run.mode, "%d up to the frame file's frame %d, %d command buffers waited for before recording into "
            "them again" % (given[0], FRAME_FILE_NUMBER, given[1]) if fine else "FAILS (%r)" % given))

    def waits(self, run):
        """Check that the notes for FRAME_FILE_NUMBER record at least one call to port_raster_wait."""
        waits, number = run.note("waits for the software path's queued draws"), run.noted_frame()
        fine = bool(waits) and number == FRAME_FILE_NUMBER and waits[0] > 0
        self.record_check(fine, "software path's waits (%s, %s): %s" % (
            self.test, run.mode, "%d up to the frame file's frame %d" % (waits[0], FRAME_FILE_NUMBER) if fine else
            "FAILS (%r, frame %d)" % (waits, number)))

    def visibility(self, run):
        """Check the log for the four visibility tests in pixel_test_depth.h.
        The first two end in order 13, 23. The game calls read them in reverse order.
        Each read gives the test index, pixel count and number of outstanding queries.
        Expect 2,800 pixels for index 23 and 60,800 for index 13, with no queries outstanding.
        Each of those tests draws one quad of two triangles. The two clipped tests at index 0 each draw
        two quads and read back immediately, first without the alpha test and then with it.
        Each test's totals must survive until the read.
        A test can end before its count arrives. The software queue may still hold its draws,
        or the device may still have queries to read from the card."""
        try:
            rows = [line.split("\t") for line in run.visibility_log.read_text().splitlines()[1:]]
        except OSError:
            rows = []
        # Only reads must have a final count and no queries outstanding.
        expected = [("end", "13"), ("end", "23"), ("read", "23", "2800", "0"), ("read", "13", "60800", "0"),
                    ("end", "0"), ("read", "0", "1024", "0"), ("end", "0"), ("read", "0", "512", "0")]
        fine = len(rows) == len(expected) and all(len(row) == 10 for row in rows)
        if fine:
            events = [(r[0], r[2]) if r[0] == "end" else (r[0], r[2], r[4], r[6]) for r in rows]
            fine = events == expected and all(r[7:] == (["2", "4", "2"] if r[2] == "0" else ["1", "2", "1"])
                                              for r in rows)
        late = sum(r[0] == "end" and r[6] != "0" for r in rows) if fine else None
        self.visibility_late[run.mode] = late
        self.record_check(fine, "visibility log (%s, %s): %s" % (
            self.test, run.mode,
            "4 tests ended (%d with a count still to come), read as 2,800, 60,800, 1,024 and 512 pixels" % late
            if fine else "FAILS (%r)" % rows))

    def refused(self, run):
        checks, good = run.frame_checks()
        noted = len(run.said("stderr: graphics: Vulkan backend off"))
        fine = run.backend == "headless" and checks and good == len(checks) and noted == 1 and run.whole
        self.record_check(fine, "frame (%s, the switch on and no Vulkan device to be had): %s" % (
            self.test, "one note and the headless device goes on, %d checks pass" % good if fine else
            "FAILS (backend %s, %d of %d checks, %d notes)" % (run.backend, good, len(checks), noted)))

    def no_card(self, run):
        """Report a Vulkan run that does not identify its backend as Vulkan.
        The backend may fail to start even when the host has a card. An incomplete or failed run is a failure."""
        note = next((line[8:] for line in run.lines if line.startswith("stderr: graphics:")), "no note")
        if not run.whole:
            self.record_check(False, "frame (%s, %s): FAILS: stopped early or failed (exit %s; %s)" % (
                self.test, run.mode, run.result["status"], note))
            return
        self.record_check(
            not self.require_vulkan,
            "frame (%s): NOT RUN on the Vulkan backend: this host gave none (%s)" % (self.test, note))

    def notes_alone(self, run):
        """the notes alone, the last frame's, no picture"""
        number, written = run.noted_frame(), (run.note("frame files written\t") or [0])[0]
        alone, left, presented = any(line.startswith("frame pictures\tnone") for line in run.notes), run.left_over(), len(run.frames)
        fine = alone and not run.frame_file.exists() and number == written == presented and number > 1 and not left and run.whole
        self.record_check(fine, "frame notes alone (%s, headless): %s" % (
            self.test, "no picture written, the notes left are the last frame's (%d of %d presented, %d notes written, one a "
            "frame)" % (number, presented, written) if fine else
            "FAILS (frame %d of %d, written %d, picture %s, alone %s, left %r, exit %s)" % (
                number, presented, written, run.frame_file.exists(), alone, left, run.result["status"])))

    def vertex_stage(self, run):
        """Check how many vertices the run reused and how many it ran both ways.
        reuse counts the vertices that draws through indices took from the draw's own earlier run, those the check ran
        again and those that differed. plan counts the vertices run by both the decoded program and the words'
        interpreter (docs/words.md), and those that differed. The plain run compares none. The run by the words reuses
        none either. The check's run compares every reused vertex, and nothing may differ."""
        reuse = run.note("vertices of draws through indices taken from")
        plan = run.note("vertices run by the decoded program and by the words'")
        if run.mode == "headless":
            fine = reuse is not None and plan == [0, 0] and reuse[1:] == [0, 0]
            words = "%d vertices of draws through indices taken from the draw's own earlier run, up to the frame file's " \
                "frame %d" % (reuse[0], FRAME_FILE_NUMBER) if fine else ""
        elif run.mode == "headless-vertex-words":
            fine = reuse == [0, 0, 0] and plan == [0, 0]
            words = "the words' interpreter, every vertex run (none reused)"
        else:
            fine = reuse is not None and plan is not None and plan[0] > 0 and plan[1] == 0 and reuse[1] == reuse[0] and \
                reuse[2] == 0
            words = "%d vertices run both ways and compared bit for bit, %d different; %d reused vertices run again and " \
                "compared, %d different" % (*plan, *reuse[1:]) if fine else ""
        self.record_check(fine, "vertex stage (%s, %s): %s" % (self.test, run.mode, words if fine else "FAILS (%r, %r)" % (reuse, plan)))

    def newest_file(self, run):
        """Check that the file holds a frame the test presents.
        By default the presenting thread saves the first frame. Later captures are at least
        a second apart. Check the frame named in the notes first. If that fails, accept any matching
        presented frame because the writer can still be updating the notes at exit."""
        held, number, how = frame_file_known(run.frame_file, run.picture, run.frames, run.drawn)
        presented = max([0, *run.frames, *run.drawn])
        words = "matches the size and checksum of frame %d of %d presented (the frame its notes name), by %s" % (
            number, presented, how)
        if not held:
            # the writer puts the picture in place, then the notes; at exit it is given at most 5 s to finish
            # (port_frame_writer_finish), so on a very loaded host the notes can be an earlier frame's: then any
            # frame the test presented
            other = frame_file_presented(run.picture, run.frames, run.drawn)
            held = bool(other)
            words = ("matches the size and checksum of frame %d of %d presented, with notes for frame %d "
                     "(the writer still had the picture's notes at exit)" % (other[0], presented, number)
                     if other else how)
        self.record_check(held, "frame file without a number (%s, headless): %s" % (self.test, words))

    def drawn_file(self, run):
        """the first frame known only by its drawn line, written by number and put through the check above, as if the
        once-a-second write had landed on it"""
        held, number, how = frame_file_known(run.frame_file, run.picture, run.frames, run.drawn)
        fine = held and number == self.only_drawn[0] and how == "its drawn line" and run.whole
        self.record_check(fine, "frame file at a frame known only by its drawn line (%s, headless): %s" % (
            self.test, "frame %d, the first of the frames it knows only by their drawn line (%s), passes the check of the frame "
            "file without a number, by its drawn line and its notes' size" % (number, ", ".join(map(str, self.only_drawn)))
            if fine else "FAILS (frame %d of %r: %s, exit %s)" % (number, self.only_drawn, how, run.result["status"])))

    def every_file(self, run):
        """Check that the final picture matches the frame its notes name and no temporary file remains.
        The presenting thread writes the first frame. The final picture must show a later frame.
        On Vulkan the pixels can arrive at the same presentation as the notes or at a later one.
        Headless runs must queue at least one frame copy. EVERY_CHECK_MODE waits for the
        queued work and compares each queued copy with memory."""
        number, written, left = run.noted_frame(), (run.note("frame files written\t") or [0])[0], run.left_over()
        held = run.holds(number)
        fine = held and number >= 2 and written >= 2 and not left and run.whole
        # (the queue's steps: swizzled copies, frames, the copies compared and different, the frames compared and different)
        steps = run.note("copies of a swizzled target into rows made in the software", count=6)
        words = ", their pixels from the copies the presents' own commands made"
        if run.mode != "vulkan-every":
            checking = run.mode == EVERY_CHECK_MODE
            fine = fine and steps is not None and steps[1] >= 1 and steps[4] == (steps[1] if checking else 0) and \
                (steps[5] == 0 or not checking)
            words = ", %s of them copied in the software path's queue%s" % (
                steps[1] if steps else "?", " and each compared with the memory after a wait, none different" if checking else "")
        self.record_check(fine, "frame file off the frame's path (%s, %s): %s" % (
            self.test, run.backend, "the file left matches the size and checksum of frame %d of %d presented, "
            "with that frame's notes (%d files written, all but the first by the writer's thread%s)" % (
                number, len(run.frames), written, words) if fine else
            "FAILS (frame %d, held %s, written %d, left %r, exit %s, the queue's steps %r)" % (
                number, held, written, left, run.result["status"], steps)))
        # the writer's thread (the numbered runs write their frame on the presenting thread and start none) has the
        # runtime's signal stack (port_host_fault_stack)
        stacks = [line.split()[0] for line in run.said("thread stacks ")]
        self.record_check(stacks == ["1"], "fault stack (%s, %s): %s" % (
            self.test, run.backend, "the frame file's writer thread ran with the runtime's alternate signal stack"
            if stacks == ["1"] else "FAILS (%r)" % stacks))

    def rings(self, run):
        """how often a ring's part was used up, up to the frame file's frame (summed over the frame tests)"""
        used = run.note("times a ring's part was used up")
        self.turned = used[0] if used else -1
        self.record_check(used, "rings in parts (%s): %s" % (
            self.test, "a part used up %d times up to the frame file's frame %d, the commands going on without a wait each time" % (
                used[0], FRAME_FILE_NUMBER) if used else "FAILS (no count in the notes)"))

    # ---- what the runs must show together ----

    def compare(self):
        for start, (_, _, _, compare_counts) in COUNTED.items():
            if start in self.counts:
                compare_counts(self, self.counts[start])
        self.window_stayed_off()
        if len(self.runs) > 1:
            self.same_files()
        if "headless" in self.runs and "headless-one-thread" in self.runs:
            self.same_notes()
        self.same_depth_words()
        self.same_drawn_frames()

    def report_count_comparison(self, fine, title, words, counts):
        """Report the comparison of counts across runs. Call words() to describe a pass.
        On failure, show the raw counts instead."""
        self.record_check(fine, "%s (%s): %s" % (title, self.test, words() if fine else "FAILS (%r)" % (counts,)))

    def vertex_runs(self, counts, checking=VERTEX_MODES[1]):
        """a count of the vertex stage in the plain run, in the run by the programs' words and in a check's"""
        return counts.get("headless"), counts.get(VERTEX_MODES[0]), counts.get(checking)

    def four_at_once(self, counts):
        """the runs of four vertices, and their vertices. The plain run takes the vertices given one at a time in fours too
        (HALO2_PORT_VERTEX_HELD), which the check does not"""
        plain, words, checked = self.vertex_runs(counts)
        self.report_count_comparison(
            plain and words == [0, 0] and checked and plain[1] >= checked[1] > 0, "vertices four at once",
            lambda: "%d vertices in %d runs (%d with the vertex plan's check, which compared each with the words' "
            "interpreter); none with the words' interpreter" % (plain[1], plain[0], checked[1]), counts)

    def scalar_steps(self, counts):
        """the scalar steps on all four lanes at once, and lane by lane"""
        plain, words, checked = self.vertex_runs(counts)
        self.report_count_comparison(
            plain and plain[1] == 0 and words == [0, 0] and checked and plain[0] >= checked[0] > 0 and checked[1] == 0,
            "scalar steps on four lanes at once",
            lambda: "%d steps on all lanes at once, none lane by lane (%d with the vertex plan's check, which compared "
            "each vertex with the words' interpreter); none with the words' interpreter" % (plain[0], checked[0]), counts)

    def stream_plan(self, counts):
        """the stream draws whose reads were worked out once, the vertices the check read both ways, those different"""
        plain, words, checked = self.vertex_runs(counts)
        fours = self.counts["vertices four at once"].get(VERTEX_MODES[1])
        self.report_count_comparison(
            plain and plain[0] > 0 and plain[1:] == [0, 0] and words == [0, 0, 0] and checked and
            checked[0] == plain[0] and fours and checked[1] >= fours[1] and checked[2] == 0,
            "stream reads worked out once a draw",
            lambda: "%d draws; with the stream plan's check %d vertices read both ways, none different; none with the "
            "reads at every vertex" % (plain[0], checked[1]), counts)

    def stream_rows(self, counts):
        """the blocks whose attributes were read straight into the vertex stage's rows, the vertices the check read both
        ways, those different"""
        plain, words, checked = self.vertex_runs(counts, STREAM_ROWS_CHECK_MODE)
        fours = self.counts["vertices four at once"].get(VERTEX_MODES[1])
        self.report_count_comparison(
            plain and plain[0] > 0 and plain[1:] == [0, 0] and words == counts.get(VERTEX_MODES[1]) == [0, 0, 0] and
            fours and checked == [plain[0], fours[1], 0],
            "streams read into the vertex stage's rows",
            lambda: "%d blocks; with the check %d vertices also read at the vertex, none different; none with the words' "
            "interpreter or the vertex plan's check" % (plain[0], checked[1]), counts)

    def vertex_code(self, counts):
        """the blocks run by their program's own code; the programs written, found again, refused; the blocks the check ran by
        the loops too, those different"""
        plain, words, checked = self.vertex_runs(counts, CODE_CHECK_MODE)
        self.report_count_comparison(
            plain and plain[0] > 0 and plain[1] > 0 and plain[3:] == [0, 0, 0] and words == [0] * 6 and checked and
            checked[0] == plain[0] and checked[3:] == [0, plain[0], 0],
            "vertex programs as machine code",
            lambda: "%d blocks, %d programs written, none refused; with the check every block also run by the loops over "
            "the plan, none different; none with the words' interpreter" % (plain[0], plain[1]), counts)

    def queued_copies(self, counts):
        """The swizzled targets' copies into rows that went into the software path's queue, the frames copied there, and the
        check's copies compared and different. The device makes any remaining swizzled copies after a wait.
        WAITS_MODE queues neither kind of copy. On Vulkan the test checks only the swizzled copy count."""
        plain, one, waits, vulkan, checked, opened = (counts.get(mode) for mode in (
            "headless", "headless-one-thread", WAITS_MODE, "vulkan", SWIZZLED_CHECK_MODE, SWIZZLED_OPEN_MODE))
        # (the check compares each queued copy into rows and each queued copy back)
        self.report_count_comparison(
            plain and plain[0] > 0 and plain[2] == 0 and waits == [0, 0, 0, 0] and
            self.visibility_late.get("headless") is not None and self.visibility_late.get(WAITS_MODE) == 0 and
            (vulkan is None or vulkan[0] == 0) and
            checked and checked[0] == plain[0] and checked[0] <= checked[2] <= 2 * checked[0] and checked[3] == 0 and
            opened and opened[0] == plain[0],
            "steps in the software path's queue",
            lambda: "on the headless device %d copies of a swizzled target into rows queued (%s with one drawing thread) "
            "and %d of the 4 visibility tests ended with their count still to come; with every step after a wait "
            "none queued and each count ready when its test ended; on Vulkan no swizzled copy queued; with the copies' check %d "
            "copies into rows and back compared with the device's own, none different; with the copies back the device's "
            "own %d copies into rows queued" % (
                plain[0], one[0] if one else "?", self.visibility_late["headless"], checked[2], opened[0]),
            (counts, self.visibility_late))

    def resource_waits(self, counts):
        """Count waits by memory range, comparisons and differences.
        On the software path, rectangle locks can wait for the container's range and type 0 busy tests
        for the page containing the start address."""
        plain, waits, checked = (counts.get(mode) for mode in ("headless", WAITS_MODE, SWIZZLED_CHECK_MODE))
        self.report_count_comparison(
            plain and plain[0] > 0 and plain[1:] == [0, 0] and waits == [0, 0, 0] and checked == [plain[0], plain[0], 0],
            "waits for one resource's memory",
            lambda: "%d locks and busy tests of the headless run waited for their own memory's queued draws alone; none "
            "with the switch at 0; with the check each compared after a wait for every queued draw, none different" %
            plain[0], counts)

    def places(self, counts):
        """Check that Vulkan draws triangles by vertex index in the plain run.
        The first three counts give the draws that use indices, their triangles and the
        number handed back. The check compares indices with triangles written out.
        It counts comparisons and differences without drawing by index."""
        plain, checked = counts.get("vulkan"), counts.get(PLACES_CHECK_MODE)
        self.report_count_comparison(
            plain and checked and plain[1] >= plain[0] > 0 and plain[3] == 0 and checked[0] == 0 and checked[3] > 0 and
            checked[4] == 0, "draws by places",
            lambda: "on Vulkan %d draws of %d triangles made from their vertices' numbers, %d handed back; with the check "
            "%d draws compared with their triangles written out, none different" % (*plain[:3], checked[3]), counts)

    def texture_bytes(self, counts):
        """Checks that Vulkan creates and fills byte images only with the texture bytes setting on.
        The plain run must create float images, and neither run may fall back to float images after staging fails."""
        floats, made = counts.get("vulkan"), counts.get(BYTES_MODE)
        self.report_count_comparison(
            made and floats and made[2] >= made[0] > 0 and made[3] == 0 and floats[1] > 0 and
            floats[0] == floats[2] == floats[3] == 0, "textures' images of bytes",
            lambda: "with HALO2_PORT_VULKAN_TEXTURE_BYTES=1 %d images of bytes on Vulkan (%d of four floats: volumes and "
            "depth textures), filled %d times, none made again of four floats; plain none of bytes, %d of four floats" % (
                *made[:3], floats[1]), counts)

    def texture_fours(self, counts):
        """Check how many images Vulkan creates and fills with four source texels packed into each image texel.
        It must create and fill none when HALO2_PORT_VULKAN_TEXTURE_FOURS is 0 or when
        the shader reads the texture state from the uniform buffer."""
        made = counts.get("vulkan")
        self.report_count_comparison(
            made and made[1] >= made[0] > 0 and counts.get(FOURS_OFF_MODE) == counts.get(STATE_READ_MODE) == [0, 0],
            "textures' images of fours",
            lambda: "%d made on Vulkan, filled %d times; none with HALO2_PORT_VULKAN_TEXTURE_FOURS=0 or "
            "HALO2_PORT_VULKAN_FIXED_STATE=0" % tuple(made), counts)

    def first_lane(self, counts):
        """Whether the shaders read a triangle's numbers from the subgroup's first lane, and how many lanes it has (0 where
        they do not): on llvmpipe the plain run does, and more than one, else the read would gain nothing"""
        plain, own = counts.get("vulkan"), counts.get(LANES_MODE)
        named = self.runs["vulkan"].backend if "vulkan" in self.runs else ""
        self.report_count_comparison(
            own == [0, 0] and plain and (plain[0] == 1 or SOFTWARE_VULKAN_DEVICE not in named) and
            (plain[1] > 1 if plain[0] == 1 else plain[1] == 0),
            "the triangle's flat numbers from the first lane",
            lambda: "%s on Vulkan (%s); with HALO2_PORT_VULKAN_FIRST_LANE=0 from each lane" % (
                "read from the subgroup's first lane (%d lanes)" % plain[1] if plain[0] else "from each lane", named), counts)

    def busy_own(self, counts):
        """Check that a busy test marks the tested texture on Vulkan and lets the other
        texture skip its next comparison. The headless device reports no Vulkan textures marked.
        The first three counts are comparisons skipped, comparisons made and cached textures marked.
        The last three count busy tests of the texture's own memory, tests of type 0 and tests
        of other types."""
        plain, headless = counts.get("vulkan"), [mode for mode in counts if not mode.startswith("vulkan")]
        self.report_count_comparison(
            plain and plain[0] == 1 and plain[2] >= 1 and all(
                each and each[3:] == [1, 1, 0] and (mode not in headless or each[2] == 0) for mode, each in counts.items()),
            "a busy test on the tested texture's own memory",
            lambda: "on Vulkan the other texture's next compare left out and %d kept texture%s marked (%d compares); the "
            "headless device marks none (%d runs)" % (plain[2], "" if plain[2] == 1 else "s", plain[1], len(headless)),
            counts)

    def early_depth(self, counts):
        """the shapes with the early depth test: some on Vulkan, none with its switch at 0"""
        plain, checked, off = (counts.get(mode) or [-1] for mode in ("vulkan", "vulkan-check", EARLY_OFF_MODE))
        self.report_count_comparison(
            plain[0] > 0 and checked[0] > 0 and off == [0], "early depth test",
            lambda: "%d shapes test the depth early on Vulkan, %d with the check, %d with HALO2_PORT_VULKAN_DEPTH_READ=0" % (
                plain[0], checked[0], off[0]), counts)

    def window_stayed_off(self):
        on = [mode for mode, off in self.window_off.items() if not off]
        self.record_check(self.window_off and not on, "window (%s): %s" % (
            self.test, "FAILS off in %s" % ", ".join(on) if on or not self.window_off else
            "off in the %d runs without the switch: no frame shown, nothing said, the library not loaded, the window's answer "
            "left out at the draws (%d times)" % (len(self.window_off), self.answers_left_out)))

    def same_files(self):
        """Compare the available files for FRAME_FILE_NUMBER byte for byte with the plain headless file.
        The headless file must exist. frame() checks each run for a missing picture."""
        files = {mode: run.frame_file.read_bytes() for mode, run in self.runs.items() if run.frame_file.exists()}
        plain = files.get("headless")
        same = plain is not None and all(data == plain for data in files.values())
        self.record_check(same, "frame files (%s): the headless device's and %s are %s (%d bytes)" % (
            self.test, run_names([mode for mode in files if mode != "headless"]), "byte-identical" if same else "DIFFERENT",
            len(plain or b"")))

    def same_notes(self):
        """the frame's notes with four drawing threads and with one: the same but for the threads' own lines, the times, and
        what goes by the machine's load"""
        own = ("draws that lie in more than one band of rows", "time:",
               "frames in which the device's calls took longer than the vertical blanks")
        threaded, alone = ([line for line in self.runs[mode].notes if not line.startswith(own) and "the blanks held back" not in line]
                           for mode in ("headless", "headless-one-thread"))
        agree = threaded and threaded == alone
        self.record_check(agree, "frame notes (%s): with four drawing threads and with one, %s" % (
            self.test, "the same counts (%d lines)" % len(threaded) if agree else "DIFFERENT counts"))

    def same_depth_words(self):
        """Compare the light passes' depth checksums and the eye-plane test's color checksum across runs.
        Skip vulkan-refused and Vulkan runs that do not use Vulkan."""
        words = self.depth_words
        if self.stem != "pixel_test" and not any(words.values()):
            return
        first = words.get("headless")
        names = ("range", "behind", "offset", "slanted", "eye")
        complete = first and len(first) == len(names) and all(
            re.fullmatch(name + r" [0-9a-f]{8}", line) for name, line in zip(names, first))
        same = complete and all(each == first for each in words.values())
        self.record_check(same, "depth words (%s): %s in %s: %s" % (
            self.test, "the same" if same else "DIFFERENT", ", ".join(words), "; ".join(first) if same else
            "; ".join("%s: %s" % (mode, " ".join(each)) for mode, each in words.items())))

    def same_drawn_frames(self):
        """Report how the "drawn" checksums compare with the headless run.
        Require the settings, window and ring tests to match their own backend's plain run.
        Require the single drawing thread to match the plain headless run.
        Report differences for vulkan-check without failing this comparison.
        Report the host blend separately because its rounding can differ."""
        drawn = {mode: run.said("drawn ") for mode, run in self.runs.items()}
        expected = {"draw_test": (5,), "pixel_test": (5, 8, 9, 10, 11)}.get(self.stem)
        if not expected and not any(drawn.values()):
            return
        first = drawn.get("headless", [])
        several = len(first) > 1
        others = [mode for mode in drawn if mode in ("vulkan", "vulkan-check", TURNS_MODE) + WINDOW_MODES + tuple(SETTING_MODES)]
        same = first and all(drawn[mode] == first for mode in others)

        def apart(mode):
            """Return the test's pixel difference counts, or '?' if it printed none."""
            return "; ".join(self.runs[mode].said("apart ") if mode in self.runs else []) or "?"
        verb = ("equal" if several else "equals") if same else ("differ from" if several else "differs from")
        if expected:
            for mode, lines in drawn.items():
                if len(lines) != len(expected) or any(
                        not re.fullmatch(r"%d [0-9a-f]{8}" % number, line) for number, line in zip(expected, lines)):
                    self.record_check(False, "  FAIL %s (%s): expected drawn frames %s, got %s" % (
                        self.test, mode, expected, lines))
        self.record_check(first, "drawn frames (%s): the headless device's checksum%s %s %s: %s%s" % (
            self.test, "s" if several else "", verb, run_names(others) or "no other run's", "; ".join(first) or "none printed",
            "" if same else " (pixels apart, with the check: %s)" % apart("vulkan-check")))
        # a run whose setting changes only how a path works draws its own path's plain frames exactly
        plain = drawn.get("vulkan", first)
        strays = [mode for mode in others if mode != "vulkan-check" and
                  drawn[mode] != (plain if mode.startswith("vulkan") else first)]
        if strays:
            self.record_check(False, "drawn frames (%s): FAIL, not the plain run of their own path: %s" % (
                self.test, "; ".join("%s: %s" % (mode, ", ".join(drawn[mode]) or "none printed") for mode in strays)))
        if drawn.get("vulkan-host-blend"):
            # what the checks of the card's own blend allowed, in pixels
            equal = drawn["vulkan-host-blend"] == first
            self.report.append("drawn frames (%s), %s: %s" % (
                self.test, HOST_BLEND_DESCRIPTION, "the same checksums" if equal else "pixels apart, with the check: " + apart("vulkan-host-blend")))
        if "headless-one-thread" in drawn:
            one = drawn["headless-one-thread"]
            self.record_check(one == first, "drawn frames (%s): with one drawing thread the headless device's checksum%s %s" % (
                self.test, "s are" if several else " is", "the same" if one == first else
                "NOT the same: %s" % ("; ".join(one) or "none printed")))


# In report order, each output prefix selects the program, number of fields,
# modes to collect (None for all retained runs) and comparison to run.
VERTEX_RUNS = ("headless",) + VERTEX_MODES
QUEUE_RUNS = ("headless", "headless-one-thread", "vulkan", WAITS_MODE, SWIZZLED_CHECK_MODE, SWIZZLED_OPEN_MODE)
COUNTED = {
    "vertices four at once": ("draw_test", 2, VERTEX_RUNS, FrameTest.four_at_once),
    "scalar steps wide": ("draw_test", 2, VERTEX_RUNS, FrameTest.scalar_steps),
    "stream plan": ("draw_test", 3, VERTEX_RUNS, FrameTest.stream_plan),
    "stream rows": ("draw_test", 3, ("headless", STREAM_ROWS_CHECK_MODE) + VERTEX_MODES, FrameTest.stream_rows),
    "vertex code": ("draw_test", 6, ("headless", CODE_CHECK_MODE) + VERTEX_MODES, FrameTest.vertex_code),
    "queued copies": ("pixel_test", 4, QUEUE_RUNS, FrameTest.queued_copies),
    "resource waits": ("pixel_test", 3, QUEUE_RUNS, FrameTest.resource_waits),
    "places": ("pixel_test", 5, ("vulkan", PLACES_CHECK_MODE), FrameTest.places),
    "texture bytes": ("pixel_test", 4, ("vulkan", BYTES_MODE), FrameTest.texture_bytes),
    "texture fours": ("pixel_test", 2, ("vulkan", FOURS_OFF_MODE, STATE_READ_MODE), FrameTest.texture_fours),
    "first lane": ("pixel_test", 2, ("vulkan", LANES_MODE), FrameTest.first_lane),
    "busy own": ("pixel_test", 6, None, FrameTest.busy_own),
    "early depth shapes": ("pixel_test", 1, ("vulkan", "vulkan-check", EARLY_OFF_MODE), FrameTest.early_depth),
}


def run_frame_tests(objs, log, report, require_vulkan=False):
    """Build and run FRAME_TESTS. Return 0 if all required checks pass, 1 otherwise.
    With require_vulkan, a Vulkan run that cannot start the backend also fails, except for vulkan-refused."""
    tests = []
    for test in FRAME_TESTS:
        exe = build_test(test, objs, log)
        if exe is None:
            report.append("%s: did not build" % test)
            return 1
        tests.append(FrameTest(test, report, require_vulkan))
        tests[-1].go(exe, log)
    given = [test.given for test in tests if test.given is not None]
    turned = [test.turned for test in tests if test.turned is not None]
    fine = True
    if given:
        fine = sum(given) > 0
        report.append("presents without a wait (the frame tests on Vulkan): %d in all%s" % (sum(given), "" if fine else " FAILS"))
    if turned:
        used = min(turned) >= 0 and sum(turned) > 0
        fine = fine and used
        report.append("rings in parts (the frame tests on Vulkan, a part's room %d bytes): used up %d times in all%s" % (
            TURNS_ROOM, sum(count for count in turned if count > 0), "" if used else " FAILS"))
    return 0 if fine and not any(test.failed for test in tests) else 1
