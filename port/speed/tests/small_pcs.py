"""Tests of small_pc.py and the parts of measure/ that it uses: how they choose processors, find the game, count the
frames in its memory, set up a run and report its results."""
import argparse
import os
import shutil
import subprocess
import time

import small_pc
from measure import folders, frame_times, processes, processors, scenes
from tests.common import check, close, compiled, have, scratch

LINUX_PID_LIMIT = 2 ** 22       # Largest possible pid_max on 64-bit Linux.


def choice_of_processors():
    text = "cpu  9 9 9 9\ncpu0 80 10 100 700 100 0 0 10 40 5\ncpu1 0 0 0 1000 0 0 0 0\nintr 5\n"
    hz, times = float(os.sysconf("SC_CLK_TCK")), processors.processor_times(text)
    check("small_pc.py: a processor's time at work and in all",
          times == {0: (200 / hz, 1000 / hz), 1: (0.0, 1000 / hz)}, times)
    before = {c: (0.0, 0.0) for c in range(8)}
    after = {c: (work, 2.0) for c, work in enumerate((0.0, 1.5, 0.1, 2.0, 0.3, 0.2, 0.4, 0.1))}
    nodes = [[0, 1, 2, 3], [4, 5, 6, 7]]
    # Use one memory node when it has enough eligible processors. Five require both nodes.
    chosen = [processors.quietest(before, after, count, free, nodes) for count, free in (
        (2, range(8)), (3, range(8)), (2, [1, 3, 4, 6]), (5, range(8)))]
    check("small_pc.py: the quietest processors, all beside one memory",
          chosen == [[0, 2], [4, 5, 7], [4, 6], [0, 2, 4, 5, 7]], chosen)
    try:
        processors.quietest(before, after, 3, [0, 1], nodes)
        refused = False
    except ValueError:
        refused = True
    check("small_pc.py: more processors than there are is an error", refused)


def processors_of_their_own():
    folder, taken, held = scratch("processors"), [], []

    def begin():
        chosen, files = processors.hold(folder, 2, [0, 1, 2, 3], lambda free: free[:2])
        taken.append(chosen)
        held.append(files)

    # Two runs lock all four processors. The third must choose from the full list without a lock.
    for _ in range(3):
        begin()
    nothing_left = not held[2]
    for files in held:
        for f in files.values():
            f.close()
    begin()
    for f in held[3].values():
        f.close()
    check("small_pc.py: two runs begun together get processors of their own, and an ended run's are free again",
          taken == [[0, 1], [2, 3], [0, 1], [0, 1]] and nothing_left, taken)


def finding_the_game():
    """Find a game outside the launcher's process tree by its command line.
    Of two matching processes, select the one with more accumulated CPU time."""
    folder, absent_launcher = scratch("process"), LINUX_PID_LIMIT + 1
    program = os.path.join(folder, "game.exe")
    shutil.copy(shutil.which("sleep"), program)
    going = [subprocess.Popen([program, "20"])]
    try:
        found = None
        for _ in range(100):
            found = processes.game_process(absent_launcher, program)
            if found:
                break
            time.sleep(0.05)
        check("small_pc.py: the game's process, started some other way", found == going[0].pid and
              processes.game_process(absent_launcher, program + "x") is None, "%s, not %s" % (found, going[0].pid))

        busy = compiled("busy", "int main(void) { for (;;) __builtin_ia32_pause(); }\n",
                        "-O1") if have("clang") else None
        if busy:
            os.unlink(program)
            shutil.copy(busy, program)
            going.append(subprocess.Popen([program]))
            time.sleep(0.5)
            found = processes.game_process(going[0].pid, program)
            check("small_pc.py: of two processes with the game's name, the one that works", found == going[1].pid,
                  "%s, not %s" % (found, going[1].pid))
    finally:
        for p in going:
            p.kill()
            p.wait()


def observation_row(**values):
    """Return one observation as text in the column order of a live run."""
    return "\t".join("%g" % values[name] for name in small_pc.Watch.COLUMNS)


def write_looks(folder, rows):
    """Write the observation rows with the same column names as a live run."""
    header = "\t".join(small_pc.Watch.COLUMNS)
    folders.write(os.path.join(folder, frame_times.LOOKS), "\n".join([header] + rows) + "\n")


def frames_in_memory():
    """--plain: the frames counted in the program's memory, and the table that a run without times has."""
    folder = scratch("plain")
    looks = [observation_row(seconds=t, frames=30 * t, ran=0.6 * t, waited=0, busy=1.5 * t, main=0.3 * t,
                             memory=100, addresses=200, load=7) for t in range(1, 21)]
    write_looks(folder, looks)
    text = frame_times.frame_table(folder, [scenes.parse_window("the end:15-20")], 10)
    try:
        frame_times.frame_table(folder, [scenes.parse_window("a scene:=700")])
        refused = False
    except SystemExit:
        refused = True
    check("small_pc.py: a run without times: the frames a second and the processor time a frame from its looks, no scene by "
          "its draws", "| the end | 15 to 20 | 30.0 | 10.0 ms | 20.0 ms | 0.6, 0.9 | 7 |" in text and
          "| 10 s | 10 to 20 | 30.0 | 10.0 ms |" in text and refused, text)

    # Give every possible counter offset a distinct value so the read identifies its position in port_graphics.
    # Nothing is mapped at address 16, so a read there gives None, as does a read after the program has ended.
    program = compiled("count", "#include <unistd.h>\nunsigned port_graphics[1024]; int main(void) { int i; for (i = 0; "
                       "i < 1024; i++) port_graphics[i] = 5000 + i; usleep(9000000); return 0; }\n", "-O1", "-no-pie")
    if not program:
        return
    place = processes.swaps_offset()
    folders.write(os.path.join(folder, "game.map"), (
        " Address         Publics by Value              Rva+Base               Lib:Object\n"
        " 0003:000bc3f8       _port_graphics_on             0000000000a5b3f8     a.obj\n"
        " 0003:000bc3fc       _port_graphics             0000000000a5b3fc     port__graphics__graphics_device.obj\n"))
    counter, going = processes.frame_counter(program), subprocess.Popen([program])
    try:
        time.sleep(0.5)
        read = [processes.number_at(going.pid, counter), processes.number_at(going.pid, 16)]
    finally:
        going.kill()
        going.wait()
    read.append(processes.number_at(going.pid, counter))
    check("small_pc.py: the frames counted in the memory of a program, its place by its symbols or a Windows one's link map",
          read == [5000 + place // 4, None, None] and
          processes.frame_counter(os.path.join(folder, "game.exe")) == 0xa5b3fc + place, (read, place))


def settings_of_a_run():
    def environment(windows=False, **changed):
        args = argparse.Namespace(**dict({"root": None, "data": "/d/data", "xbe": "/d/x", "script": "title",
                                          "graphics": "quiet", "seconds": 60, "env": ["A=b=c"],
                                          "wine_prefix": "/w/prefix", "processors": 4, "plain": False}, **changed))
        return small_pc.environment(args, "/r/one", windows, {"DISPLAY": ":0", "HALO2_PORT_RASTER_HALF": "1", "HOME": "/h"})
    linux, windows, plain, kept = environment(), environment(True), environment(plain=True), environment(root="/r/kept")
    check("small_pc.py: --plain asks the device for no times",
          "HALO2_PORT_GRAPHICS_TIMES" in linux and "HALO2_PORT_GRAPHICS_TIMES" not in plain)
    check("small_pc.py: a run's settings: no display, none of the caller's own, the Vulkan path for the quiet card",
          not {"DISPLAY", "HALO2_PORT_RASTER_HALF", "WINEPREFIX", "HALO2_PORT_RASTER_THREADS"} & set(linux) and
          (linux["HALO2_PORT_GRAPHICS"], linux["HALO2_PORT_GRAPHICS_TIMES"], linux["A"]) ==
          ("vulkan", "/r/one/times.tsv", "b=c"), sorted(linux.items()))
    check("small_pc.py: the Windows program's: paths on drive Z:, its Wine folder, the card's library its own, a time of its own",
          "DISPLAY" not in windows and "vulkan-1=n" in windows["WINEDLLOVERRIDES"] and
          [windows[name] for name in ("HALO2_PORT_DRIVE_D", "WINEPREFIX", "HALO2_PORT_WINDOWS_SECONDS",
                                      "HALO2_PORT_RASTER_THREADS")] == ["Z:\\d\\data", "/w/prefix", "60", "4"],
          sorted(windows.items()))
    check("small_pc.py: a run on a kept folder asks to keep its map copies, and no other does",
          (kept["HALO2_PORT_ROOT"], kept.get("HALO2_PORT_KEEP_COPIES")) == ("/r/kept", "1") and
          "HALO2_PORT_KEEP_COPIES" not in linux, sorted(kept.items()))


def frames_by_their_times():
    """Checks how frame_times.py places frames in time and summarizes them by scene and time interval.
    The frame rate drops, other programs briefly use a processor, and the last timing row is incomplete."""
    folder = scratch("times")
    busy_from, busy_seconds = 5, 2      # when other programs work, in seconds on the looks' own clock
    looks_begin = 3                     # and when that clock starts in the run
    steady_fps = 30
    frames = [(33333, 13333, 700)] * 300 + [(50000, 0, 100)] * 40
    folders.write(os.path.join(folder, frame_times.TIMES),
                  "frame\tus\tgame\traster\tpace\twaits\tdraws\ttriangles\n" + "".join(
        "%d\t%d\t2000\t%d\t%d\t0\t%d\t9\n" % (n, us, us - pace - 2000, pace, draws)
        for n, (us, pace, draws) in enumerate(frames, 1)) + "341\t50")
    looks = []
    for t in range(13):
        done = min(t * steady_fps if t <= 10 else 300 + (t - 10) * 20, len(frames))
        other_work = max(0, min(t - busy_from, busy_seconds))
        looks.append(observation_row(seconds=t + looks_begin, frames=done, ran=2 * t, waited=0,
                                     busy=2 * t + other_work, main=t, memory=100, addresses=400, load=43 + t))
    write_looks(folder, looks)
    parts, rows = frame_times.read_times(os.path.join(folder, frame_times.TIMES))
    frame_times.set_times(rows, [])
    first_end = rows[0]["at"] if rows else None
    looks = frame_times.read_looks(os.path.join(folder, frame_times.LOOKS))
    frame_times.set_times(rows, looks)
    check("small_pc.py: the times' file: its parts, every whole line, each frame's second of the run",
          parts == ["game", "raster", "pace"] and len(rows) == 340 and close(first_end, 0.033333) and
          close(rows[299]["at"], 13, 0.05) and
          close(rows[-1]["at"], 15, 0.05), "%s %d %s" % (parts, len(rows), [r["at"] for r in (rows[0], rows[299], rows[-1])]))

    def of(text):
        window = scenes.parse_window(text)
        return frame_times.summary(window.name, parts, frame_times.of_window(rows, window), looks)
    steady, slow = of("steady:=700"), of("slow:13.02-16")
    check("small_pc.py: a steady scene: 30 frames a second, none late, its work without the wait for the blank",
          (steady["frames"], steady["late"]) == (300, 0) and
          close(steady["fps"], 30, 0.01) and close(steady["work"], 20, 0.01) and
          [part for _, part in steady["parts"]] == ["raster", "game"] and
          close(steady[frame_times.PROCESSOR_USAGE]["ours"], 2, 0.01), steady)
    check("small_pc.py: a slow one: 20 a second, all late, its longest part first",
          close(slow["fps"], 20, 0.01) and slow["late"] == 1.0 and slow["parts"][0] == (48.0, "raster"), slow)
    expected_quiet = len(frames) - busy_seconds * steady_fps
    busy_begins = looks_begin + busy_from
    quiet = frame_times.quiet_frames(rows, looks, 0.2)
    either = 0.05       # seconds: a frame so near to where the busy time begins or ends may count as quiet or not
    check("small_pc.py: only the frames of seconds in which other programs left the processors alone",
          abs(len(quiet) - expected_quiet) <= 2 and
          not [r for r in quiet if busy_begins + either < r["at"] < busy_begins + busy_seconds - either], len(quiet))
    text = frame_times.frame_table(folder, [scenes.parse_window("slow:13.02-16")], by=5)
    check("small_pc.py: the table: a line for every five seconds and one for the window",
          len([row for row in text.splitlines() if row.startswith("| ")]) == 2 + 3 + 1 and "| slow | 13 to 15 |" in text, text)


def invalid_windows_rejected():
    refused = []
    for text in ("slow", "slow:9-3", ":1-2", "a:=x"):
        try:
            scenes.parse_window(text)
        except argparse.ArgumentTypeError:
            refused.append(text)
    check("small_pc.py: a window that is none is an error", len(refused) == 4, refused)
