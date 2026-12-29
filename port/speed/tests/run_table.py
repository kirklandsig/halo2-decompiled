"""Test the play harness command, the speed tables and the reader for the drawing log.
Start with main_table for a made-up run and drawing_checks for the log.
The log tests also check the queue's counts and the cost of draws by shape."""
import json
import os
import re

import run
from measure import drawing_log, folders, run_files, stages, threads
from measure.run_tables import write_tables
from tests import programs
from tests.common import MAIN, check, close, made_run, read, scratch
from tests.sampled import sample_sites

OTHER = MAIN + 1                # a made-up run's second thread


def speed_json(folder):
    with open(os.path.join(folder, "speed.json")) as f:
        return json.load(f)


def harness_command():
    def command(*words):
        args = run.arguments(["--name", "x", "--seconds", "60", "--data", "/data", *words])
        return " ".join(run.play_command(args, "/s/$LIB/sampler.so", "/r/samples.bin"))
    said = command("--graphics", "software", "--env", "A=1", "--notes", "--play-option=--drive",
                   "--play-option=--difficulty=easy")
    check("port/play's command: no file trace, the sampler, the script and settings", all(words in said for words in (
        "--no-trace", "LD_PRELOAD=/s/$LIB/sampler.so", "HALO2_SPEED_SAMPLES=/r/samples.bin", "--script title",
        "--graphics software", "--data /data", "--env A=1", "HALO2_PORT_FRAME_FILE=/r/frame.bmp")), said)
    check("port/play's command: its own words as they are given", said.endswith("--drive --difficulty=easy"), said)
    quiet = command("--graphics", "quiet", "--game-opt", "0")
    check("port/play's command: the game's files optimised as a player's build, or not; the quiet card a Vulkan run",
          "--link-arg=--game-opt=2" in said and "--game-opt" not in quiet and "--graphics vulkan" in quiet, quiet)


def main_table():
    sites = sample_sites()
    if not sites:
        return
    program, _, three, one, mapping = sites
    # 0 to 10 s: 100 samples of the main thread; 10 to 30: 50 of it and 50 of another; the host's device beside them
    samples = [(i * 100, MAIN, three) for i in range(100)]
    samples += [(10000 + i * 400, thread, one) for thread in (MAIN, OTHER) for i in range(50)]
    frames = [(s, s * 10 if s <= 10 else 100 + (s - 10)) for s in range(31)]
    folder = made_run(
        "main-table", samples, maps=mapping,
        threads="milliseconds\tthread\tuser ticks\tsystem ticks\tname\n"
        "0\t1000\t0\t0\tgame\n0\t1002\t0\t0\tllvmpipe-0\n30000\t1000\t300\t0\tgame\n30000\t1002\t1500\t0\tllvmpipe-0\n",
        # (as port/link.py writes it)
        progress="seconds\tframes presented\tclears\timmediate primitives\tdraw calls\tmixer frame\n" +
        "".join("%d.00\t%d\t0\t0\t%d\t0\n" % (s, n, 3 * n) for s, n in frames),
        report={"settings": {"script": "title.txt", "graphics": "software", "seconds": 30}, "summary": {"gamepad": [
            {"what": "a script: 2 lines"}, {"what": "start-button down", "run second": 10.0, "note": "title screen: start"},
            {"what": "start-button up", "run second": 13.0, "note": "title screen: start"}]}})
    text = write_tables(folder, program, top=5)
    windows = speed_json(folder)["windows"]
    check("windows: one a press, releases left out", len(windows) == 2 and windows[0]["window"].startswith("title screen") and
          windows[1]["window"] == "after the last press", [w["window"] for w in windows])
    title, after = windows
    check("frames a second in each window", close(title["fps"], 10) and close(after["fps"], 1), (title["fps"], after["fps"]))
    check("draw calls a frame", close(title["draws per frame"], 3))
    check("the main thread's busy share (samples of 2 ms)", close(title["main busy"], 0.02) and close(after["main busy"], 0.005),
          (title["main busy"], after["main busy"]))
    check("the host device's threads from their processor time", close(title["device"] * 10 + after["device"] * 20, 15),
          (title["device"], after["device"]))
    check("the table names the functions", "speed_test_three" in text and "speed_test_one" in text)
    check("the table has its sections", all(heading in text for heading in (
        "## Frames a second at each screen", "## Processor time by thread", "## Processor time by stage", "## Functions")))
    check("the threads busy table: the whole run, each group's processors and shares", all(row in text for row in (
        "## Threads busy, 0 to 30 s", "| main thread | 1 (1) | 0.10 | 10% | 10% | 10% | - |",
        "| host device threads (llvmpipe) | 1 (1) | 0.50 | 50% | 50% | 50% | - |")), text.partition("## Threads busy")[2][:400])


def stages_and_owners():
    drawing = programs.DRAWING_FILES + programs.DRAWING_LANES
    check("stages by source file", all(stages.stage_of_file("/x/port/graphics/" + name).startswith("software ")
                                       for name in drawing) and
          stages.stage_of_file("port/graphics/graphics_vulkan.c") == "Vulkan backend (graphics_vulkan.c)" and
          stages.stage_of_file("src/foo.cpp") == "game code (src)" and stages.stage_of_file("/usr/include/stdio.h") is None)
    check("stages by library", (stages.stage_of_library("/usr/lib/i386-linux-gnu/libvulkan_lvp.so"),
                                stages.stage_of_library("/lib/i386-linux-gnu/libm.so.6")) ==
          ("host Vulkan device (llvmpipe)", "host maths library"))
    owners = {stage: stages.owner_of(stage) for stage in (
        "game code (src)", "image, no source line", "software raster stage (graphics_raster.c)",
        "vertex stage (graphics_program.c)", "host maths library", "something new")}
    check("owners: the game's code, each port folder's files, the host", [owner.partition(",")[0] for owner in owners.values()] ==
          ["the game (src/", "the game (src/", "port", "port", "host: the C and maths libraries", "other (something new)"], owners)


def by_time():
    """The frames a second by time, a kept program's counts from the device's notes, and --span."""
    cuts = run_files.slices(65, 30)
    check("slices: every 30 s, the last one shorter; none for 0",
          cuts == [("0-30 s", 0.0, 30), ("30-60 s", 30.0, 60), ("60-65 s", 60.0, 65)] and run_files.slices(65, 0) == [], cuts)
    notes = "backend\theadless\nframe\t12\nsize\t640 x 480\ntriangles\t500\ndraws from vertex streams\t40\n" \
            "triangles the cull mode dropped\t9\n"
    check("the notes' counts: the frame, the stream draws, the triangles (not the other triangle lines)",
          run.note_counts(notes) == (12, 40, 500) and run.note_counts("frame\t3\n") == (3, 0, 0) and
          run.note_counts("size\t1 x 1\n") is None, run.note_counts(notes))
    # 0 to 20 s: 100 samples of the main thread; 20 to 40: 100 of another, at half the frames
    frames = [(s, s * 2 if s <= 20 else 40 + (s - 20)) for s in range(41)]
    # a thread that no sample met, with 2 processor-seconds by second 20 and 10 by second 40
    counted = "".join("%d\t%d\t%d\t0\tcounted\n" % (ms, OTHER + 1, seconds * threads.TICKS_PER_SECOND)
                      for ms, seconds in ((0, 0), (20000, 2), (40000, 10)))
    folder = made_run("by-time", [(i * 200, MAIN, 0x10) for i in range(100)] + [(20000 + i * 200, OTHER, 0x20) for i in range(100)],
                      threads="milliseconds\tthread\tuser ticks\tsystem ticks\tname\n" + counted,
                      progress=[(s, n, n * 5, n * 100) for s, n in frames],
                      report={"settings": {"script": "campaign.txt", "graphics": "vulkan", "seconds": 40},
                              "summary": {"gamepad": []}})
    check("the frames' file: the triangles of a kept program's run",
          run_files.read_progress(os.path.join(folder, "progress.tsv"))[2] == (2.0, 4, 20, 400))
    text = write_tables(folder, top=5, every=10)
    kept = speed_json(folder)
    slices = kept["slices"]
    check("frames a second by time: a row every 10 s, the triangles and draws a frame",
          "## Frames a second by time" in text and [s["fps"] for s in slices] == [2, 2, 1, 1] and
          slices[0]["triangles per frame"] == 100 and slices[2]["draws per frame"] == 5, slices)
    check("the whole run's window has its triangles a frame", kept["windows"][0]["triangles per frame"] == 100)
    part = write_tables(folder, top=5, every=10, span=(20, 40))
    threads_table = part.partition("## Processor time by thread")[2]
    check("--span: the tables of that part alone, into their own file, speed.json kept",
          "of 20 to 40 s of the run alone (100 samples)" in part and "| thread ? | 100 |" in threads_table and
          "| main thread |" not in threads_table and os.path.exists(os.path.join(folder, "table-20-40.md")) and
          speed_json(folder) == kept, threads_table[:200])
    whole = part.partition("## Threads' processor time in the whole run (the host's counts)")[2]
    check("--span: what is of the whole run all the same says so",
          "| counted | 10.0 |" in whole.partition("\n## ")[0] and
          "The host's count for each thread, the drawing's checks and the draws by shape are of the whole run." in part, part)


def threads_busy():
    """Each thread's busy share from the sampler's thread rows, over a part of the run, and by group.
    A row is (milliseconds of the run, processor ticks so far, milliseconds waited for a processor so far or None)."""
    def made(*records):
        return {thread: {"name": name, "rows": readings} for thread, name, *readings in records}

    ticks_per_second = 100
    name = folders.PROGRAM
    some = made((1000, name, (0, 0, None), (2000, 100, None), (4000, 200, None)),       # the main thread, 50%
                (1001, name, (0, 0, None), (2000, 40, None), (4000, 80, None)),         # 20%
                (1002, name, (0, 0, None), (2000, 60, None), (4000, 140, None)),        # 35%, 40% in its second half
                (1003, name, (0, 0, None), (4000, 0, None)),                            # idle
                (1004, "llvmpipe-0", (0, 0, None), (2000, 200, None), (4000, 400, None)),       # a full processor
                (1005, name, (4000, 0, None)))                                          # one row: left out
    busy = threads.threads_busy(some, 0, 4, ticks_per_second=ticks_per_second)
    shares = [(thread, round(share, 3)) for thread, _, share, _ in busy]
    check("threads busy: each thread's share, the busiest first, one-row threads left out",
          shares == [(1004, 1.0), (1000, 0.5), (1002, 0.35), (1001, 0.2), (1003, 0.0)], shares)
    second_half = threads.threads_busy(some, 2, 4, ticks_per_second=ticks_per_second)
    late = {thread: round(share, 3) for thread, _, share, _ in second_half}
    check("threads busy: a part of the run alone", late.get(1002) == 0.4 and late.get(1000) == 0.5, late)
    groups = threads.busy_groups(busy, 1000)
    rounded = [row[:3] + tuple(round(x, 6) for x in row[3:7]) for row in groups]
    check("threads busy: grouped (main, the port's threads by name, the host device's), idle ones apart", rounded == [
        (threads.DEVICE_THREADS, 1, 1, 1.0, 1.0, 1.0, 1.0), ("thread " + name, 2, 3, 0.55, 0.2, 0.275, 0.35),
        ("main thread", 1, 1, 0.5, 0.5, 0.5, 0.5)], rounded)
    waited = made((2000, name, (0, 0, 0), (2000, 100, 1000), (4000, 200, 2000)),        # the main thread, waits half the time
                  (2001, name, (0, 0, 100), (2000, 60, 600), (4000, 120, 1300)),        # 30%
                  (2002, name, (0, 0, 0), (2000, 20, 200), (4000, 40, 300)),            # 7.5%
                  (2003, name, (0, 0, 0), (4000, 0, 0)))                                # idle
    busy = threads.threads_busy(waited, 0, 4, ticks_per_second=ticks_per_second)
    waits = {thread: round(waiting, 4) for thread, _, _, waiting in busy}
    check("threads busy: each thread's wait for a processor over the seconds covered",
          waits == {2000: 0.5, 2001: 0.3, 2002: 0.075, 2003: 0.0}, waits)
    means = {row[0]: row[7] for row in threads.busy_groups(busy, 2000)}
    check("threads busy: each group's mean wait over its threads at work",
          close(means["main thread"], 0.5) and close(means["thread " + name], 0.1875), means)
    means = {row[0]: row[7] for row in groups}
    check("threads busy: no wait where a thread at work has no count (a sampler without the count)",
          means["thread " + name] is None and means["main thread"] is None, means)


def drawing_checks():
    """Checks how the log reader reports the drawing's checks and whether it recognizes the check messages
    found in the drawing's files."""
    folder = made_run("checks", log=(
        "graphics: raster wide check: 65536 bands drawn both ways, 0 different, 1000 pixels written\n"
        "graphics: raster wide check: band 3 of 64, 2 triangles, differs in colour\n"
        "graphics: raster wide check: at the end, 70000 bands drawn both ways, 1 different, 5000000000 pixels written\n"
        "raster pipe check: draw 7, stage 1: the bytes it reads changed while it was drawn\n"
        "other output\n"))
    found = drawing_log.read_checks(folder)
    check("the checks: the last counts, and the differences described", found == {
        "raster wide check": ["70000 bands drawn both ways, 1 different, 5000000000 pixels written", 1,
                              "band 3 of 64, 2 triangles, differs in colour"],
        "raster pipe check": ["none yet", 1, "draw 7, stage 1: the bytes it reads changed while it was drawn"]}, found)
    lines = "\n".join(drawing_log.check_lines(found))
    check("the checks: a row for each", "\n| raster wide check | 70000 bands" in lines and "| 1, the first: draw 7" in lines, lines)
    check("the checks: none in a run without them",
          drawing_log.check_lines(drawing_log.read_checks(made_run("no-checks", log="x\n"))) == [])
    printed = [text for name in programs.DRAWING_FILES + programs.DRAWING_LANES
               for text in re.findall(r'fprintf\(stderr, "(?!raster notes)([^"]* check: [^"]*)',
                                      read(os.path.join(programs.GRAPHICS, name)))]
    strange = [text for text in printed if not drawing_log.CHECK_LINE.search(text)]
    check("the checks: every line the drawing prints about one is read", len(printed) > 10 and not strange, strange)


def kept_log():
    """What a run through the play harness keeps of its log: the checks' and the notes' lines."""
    folder = scratch("kept-log")
    source = os.path.join(folder, "run.log")
    folders.write(source, "# standard error\nport link: stack 0x00000001 0x00000002\n"
                  "graphics: raster wide check: at the end, 70000 bands drawn both ways, 0 different\n"
                  "raster notes, threads: at work 4\nport link: frame 0x00000003\n")
    drawing_log.keep_lines(source, folder)
    kept = read(os.path.join(folder, run_files.LOG))
    check("the log of a run through port/play: the checks and the notes are kept, and no line of a stop",
          list(drawing_log.read_checks(folder)) == ["raster wide check"] and
          drawing_log.read_notes(folder) == [{"threads": {"at work": 4}}] and kept.count("\n") == 2, kept)


def queue_notes():
    """The queue's notes in a run's log: made-up ones, for the table over a run and over a part of it, and those the queue
    itself prints, so that its words and the reader cannot drift apart."""
    def notes(clock, every, place, at_work, awake, without):
        return ("raster notes, waits of the device's thread: ms since the queue began %d, ms waited for every draw %d, "
                "ms waited for a free place %d\nraster notes, threads: at work %d, ms awake %d, "
                "ms awake without a processor %d\n" % (clock, every, place, at_work, awake, without))
    snapshots = drawing_log.read_notes(made_run("notes", log=notes(10000, 100, 200, 16, 1000, 10) + "other output\n" + notes(
        50000, 1100, 4200, 24, 200000, 9000) + notes(90000, 2100, 8200, 30, 500000, 20000)))
    check("the notes: each time's counts, in order", len(snapshots) == 3 and snapshots[1]["threads"] == {
        "at work": 24, "ms awake": 200000, "ms awake without a processor": 9000}, snapshots)
    whole, part = ("\n".join(drawing_log.note_lines(snapshots, span)) for span in (None, (40.0, 100.0)))
    check("the notes: over a run, its last counts and the shares they come to",
          "| threads | at work | 30 |" in whole and "for a free place 9.1% of the time" in whole and
          "The drawing threads had no processor 4.0% of the time they were awake." in whole, whole)
    check("the notes: over a part of it, what was added",
          "| waits of the device's thread | ms waited for every draw | 1000 |" in part and
          "between 50.0 and 90.0 s" in part and "for a free place 10.0% of the time" in part, part)
    check("the notes: none in a run without them",
          drawing_log.note_lines(drawing_log.read_notes(made_run("no-notes", log="x\n"))) == [])
    runs = programs.host_test("the queue's notes", "waiting_bands_test.c", [
        (2, ("notes", {"HALO2_PORT_RASTER_THREADS": "3", "HALO2_PORT_RASTER_QUEUE": "notes"}))])
    said = runs[0].text if runs else ""
    snapshots = drawing_log.read_notes(made_run("own-notes", log=said))
    counts = [name for subject in snapshots[-1].values() for name in subject] if snapshots else []
    printed = [number for line in said.splitlines() if line.startswith("raster notes, ")
               for number in re.findall(r"\d+(?=, |$)", line)]
    check("the notes: every count that the queue prints is read", len(printed) > 40 and len(counts) == len(printed) and
          snapshots[-1]["queue"]["draws queued"] > 400 and snapshots[-1]["threads"]["started"] == 3,
          "%d printed, %d read: %s" % (len(printed), len(counts), counts))
    waits = snapshots[-1][drawing_log.WAITS] if snapshots else {}
    check("the notes: of the waits of a kind, no more found draws than there were",
          waits and waits["of them with draws in the queue"] <= waits["for every draw"] and
          waits["of them for queued draws on it"] <= waits["for some memory alone"], waits)


def census():
    """The census, which counts the draws by their shape: two shapes and a line cut short.
    drawing_log.CENSUS_FIELDS names the columns."""
    folder = made_run("census")
    folders.write(os.path.join(folder, drawing_log.CENSUS_FILE), (
        "# draws' census: header\n"
        "300.0\t75.00%\t2\t4\t614400\t600000\t590000\t0\t0\t10000\t0\t0\t500\t"
        "target 640x480 mask ffffffff program 1 stages 8 t0 mode 1 kind 1 filter 022 layout 02\n"
        "100.0\t25.00%\t10\t200\t3072000\t100000\t90000\t5000\t0\t0\t200\t100\t1000\t"
        "target 640x480 mask ffffffff program 1 stages 4 t0 mode 3 kind 13 filter 222 layout 14 depth 2 "
        "function 515 write 1\n"
        "50.0\t1.00%\t1\n"))
    rows = drawing_log.read_census(folder)
    check("the census: each shape's counts, a line cut short left out",
          len(rows) == 2 and rows[0]["processor ms"] == 300.0 and rows[0]["shaded"] == 600000 and
          rows[1]["through 1/w"] == 200 and rows[1]["depth out"] == 5000 and rows[1]["shape"].endswith("write 1"), rows)
    groups = drawing_log.census_groups(rows)
    check("the census by stages and weighing, the costliest first", [key for key, _ in groups] ==
          [("8 stages", "flat"), ("4 stages", "through 1/w")] and groups[0][1]["shaded"] == 600000, groups)
    text = "\n".join(drawing_log.census_lines(rows))
    check("the census's table section (totals, ns a shaded pixel)", all(words in text for words in (
        "## Draws by shape", "2 shapes, 0.4 processor-seconds, 12 draws, 700000 pixels shaded (571 ns",
        "| 8 stages | flat | 0.30 | 75.0% |")), text[:300])
    check("the census: none in a run without it", drawing_log.read_census(made_run("no-census")) is None)
