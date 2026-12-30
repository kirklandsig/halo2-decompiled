#!/usr/bin/env python3
"""port/speed/small_pc.py: does the game keep 30 frames a second on a PC with few processors?

    python3 port/speed/small_pc.py --image IMAGE --processors 4 --script campaign --seconds 300 --name four
    python3 port/speed/small_pc.py --image IMAGE.exe --processors 2 --graphics quiet --script campaign --name two
    python3 port/speed/small_pc.py --analyze four --window opening:100-150 --window steady:697
                                # a line for the seconds 100 to 150, and one for the frames of about 697 draws
    python3 port/speed/small_pc.py --analyze four --by 10
    python3 port/speed/small_pc.py --image IMAGE.exe --plain --processors 2 --graphics quiet --name bare --by 10

Runs a kept program of the whole game, Linux's or Windows's (by Wine, when its name ends in .exe), held to a number of
the host's processors, and has the graphics device write down every frame's time by parts
(HALO2_PORT_GRAPHICS_TIMES). The game shows a frame every 33.3 ms, two of the console's vertical blanks. A frame that
took longer than 41.7 ms came a blank or more *late*; for each part of the run the table says how many did, how long the
frame's work was (its time less the waits for the blank) and which of its parts were the longest. A frame of 33 to 40 ms
is not late: on a busy host a thread that slept until a blank wakes a few ms after it, and the next frame is as much
shorter.

Writing the times costs time itself, on Windows most, where each look at the clock is a call of the system (0.3 us and
more under Wine), several a draw. --plain asks the device for no times and counts the frames in the program's memory,
once a second: the table then has the frames a second and the processor time a frame alone.

The processors are the ones least at work when the run begins. They are all of one memory node (the processors nearest
to one part of the host's memory) if any node has enough of them. Other programs still get their
share of them, and the table says how much that was: a run that lost a third of its processors to others says nothing
about a PC of its own. Writes under build/speed/NAME/ and deletes the run's drives at its end.
"""
import argparse
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from measure import builds, folders, launch, processes, processors, scenes  # noqa: E402
from measure.frame_times import LOOKS, SETTINGS, TIMES, frame_table  # noqa: E402
from measure.run_files import LOG, SAMPLES  # noqa: E402
from measure.symbols import copy_program  # noqa: E402

LOOK_SECONDS = 1.0              # between two looks at the run
WINDOWS_GRACE = 60              # seconds a Windows program has to end itself after its time
WINDOWS_PROGRAM = "image-run.exe"
WINE_FOLDER = os.path.join(os.path.expanduser("~"), ".cache", "halo2-port-winplay", "prefix")   # port/winplay's own


def is_windows(program):
    return program.lower().endswith(".exe")


def wine_path(path):
    """A path as a Windows program spells it: Wine's drive Z: is the host's root."""
    return "Z:" + os.path.abspath(path).replace("/", "\\")


def environment(args, folder, windows, base=None):
    """The run's settings."""
    spelled = wine_path if windows else os.path.abspath
    env = launch.environment(args.root or os.path.join(folder, "root"), launch.script_path(args.script), args.data, args.xbe,
                             args.graphics, spelled=spelled, base=base)
    if args.root:
        env["HALO2_PORT_KEEP_COPIES"] = "1"     # Otherwise each start makes the copy of the menu's map invalid.
    if not args.plain:
        env["HALO2_PORT_GRAPHICS_TIMES"] = spelled(os.path.join(folder, TIMES))
    if windows:
        # WINEDLLOVERRIDES turns off Wine's first-run downloads (mscoree, mshtml) and its menu entries (winemenubuilder).
        # For the quiet card, vulkan-1=n takes the vulkan-1.dll beside the program instead of Wine's own.
        env.update({"WINEPREFIX": os.path.abspath(args.wine_prefix), "WINEDEBUG": "-all", "LC_ALL": "C",
                    "WINEDLLOVERRIDES": "mscoree,mshtml=;winemenubuilder.exe=d" +
                    (";vulkan-1=n" if args.graphics == "quiet" else ""),
                    "HALO2_PORT_WINDOWS_SECONDS": "%d" % args.seconds})
        if args.processors:
            # Wine reports all of the host's processors, even to a run that is held to a few. Give the drawing the
            # number that a PC with so few would report.
            env["HALO2_PORT_RASTER_THREADS"] = "%d" % args.processors
    env.update(launch.settings(args.env))
    return env


class Watch:
    """The looks at a run while it goes, one a second into looks.tsv: its frames, its processors, its memory. COUNTER:
    the address of the program's count of frames, where the device writes no times.
    The columns are the "seconds" into the run and the "frames" so far, then cumulative processor times in seconds:
    "ran" is the game's threads at work, "waited" the same threads ready without a processor, "busy" all programs on
    the held processors, "main" the game's main thread. "memory" and "addresses" are the MiB in memory and the MiB of
    address space. "load" is the host's."""

    COLUMNS = ("seconds", "frames", "ran", "waited", "busy", "main", "memory", "addresses", "load")

    def __init__(self, folder, program, held, counter):
        self.program, self.held, self.counter = program, held, counter
        self.times, self.read_to = os.path.join(folder, TIMES), 0
        self.frames = -1 if counter is None else 0      # (the times' first line is their heading)
        self.pid, self.threads = None, {}
        self.file = open(os.path.join(folder, LOOKS), "w")
        self.file.write("\t".join(self.COLUMNS) + "\n")

    def new_lines(self):
        """The number of whole lines the device has written since the last look."""
        if not os.path.exists(self.times):
            return 0
        with open(self.times, "rb") as f:
            f.seek(self.read_to)
            whole = f.read().rpartition(b"\n")
        self.read_to += len(whole[0]) + len(whole[1])
        return (whole[0] + whole[1]).count(b"\n")

    def look(self, started, seconds):
        """Writes one row of looks.tsv, SECONDS into the run. It writes none until the game's process is found.
        STARTED: the id of the process that launch.start gave, which may only have started the game, as Wine does."""
        self.pid = processes.game_process(started, self.program) or self.pid
        if self.counter is None:
            self.frames += self.new_lines()
        elif self.pid:
            self.frames = processes.number_at(self.pid, self.counter) or self.frames
        if not self.pid:
            return
        self.threads.update(processes.thread_times(self.pid))
        ran = sum(thread.ran for thread in self.threads.values())
        waited = sum(thread.waited for thread in self.threads.values())
        main_ran = self.threads[self.pid].ran if self.pid in self.threads else 0
        times = processors.processor_times()
        memory, addresses = processes.memory_of(self.pid) or (0, 0)
        self.file.write("%.3f\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.1f\t%.1f\t%s\n" % (
            seconds, max(0, self.frames), ran, waited, sum(times[c][0] for c in self.held if c in times),
            main_ran, memory, addresses, processors.load()))
        self.file.flush()

    def end(self, folder):
        """Closes looks.tsv, and writes what each thread took to threads.tsv."""
        self.file.close()
        rows = sorted(self.threads.items(), key=lambda item: -item[1].ran)
        folders.write(os.path.join(folder, "threads.tsv"), "thread\tname\tran\twaited\n" + "".join(
            "%d\t%s\t%.3f\t%.3f\n" % ((thread,) + times) for thread, times in rows))


def end(process, windows, pid):
    """Ends the run at its time, unless it has ended. A Windows program does so itself: nothing of Wine's is ever sent a
    signal."""
    if not windows:
        launch.end(process)
        return
    try:
        process.wait(WINDOWS_GRACE)
    except subprocess.TimeoutExpired:
        print("speed: the Windows program has not ended by itself; it is left (process %s)" % pid)


def play(args, folder):
    """One run; how it ended. Leaves times.tsv (the device's), looks.tsv and threads.tsv."""
    windows = is_windows(args.image)
    counter = processes.frame_counter(args.image, args.map) if args.plain else None
    allowed, locks = processors.allowed(), {}       # locks: the open files that keep the held processors for this run
    held = allowed
    if args.processors:
        held, locks = processors.hold_quietest(args.processors, LOOK_SECONDS)
    folders.fresh(folder, *folders.DRIVES)
    program = os.path.join(folder, WINDOWS_PROGRAM if windows else folders.PROGRAM)
    copy_program(args.image, program)
    env = environment(args, folder, windows)
    if args.graphics == "quiet" and windows:
        builds.build_quiet_card_windows(folder)
    elif args.graphics == "quiet":
        env.update(launch.quiet_card(folder, env))
    if args.sample and not windows:
        env.update(launch.sampler(builds.build_sampler(folder), os.path.join(folder, SAMPLES)),
                   HALO2_SPEED_EXE=os.path.basename(program))
    folders.write(os.path.join(folder, SETTINGS), "processors\t%s\nof\t%d\ngraphics\t%s\nprogram\t%s\nscript\t%s\n"
                  "settings\t%s\n" % (",".join(str(c) for c in held), len(allowed), args.graphics,
                                      "Windows" if windows else "Linux", os.path.basename(args.script or "none"),
                                      " ".join(args.env)))
    watch, begun = Watch(folder, program, held, counter), time.time()
    with open(os.path.join(folder, LOG), "w") as log:
        process = launch.start(program, folder, env, log, held, [args.wine] if windows else ())
        try:
            while process.poll() is None and time.time() - begun < args.seconds:
                time.sleep(LOOK_SECONDS)
                watch.look(process.pid, time.time() - begun)
        finally:
            stopped = process.poll() is None
            end(process, windows, watch.pid)
            folders.drop_drives(folder)
    watch.end(folder)
    if not args.keep_image:
        for path in (program, program + ".debug"):
            if os.path.exists(path):
                os.unlink(path)
    for lock in locks.values():
        lock.close()
    return "was ended at its time" if stopped else "ended by itself with %s" % process.returncode


def arguments(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--name", default="small", help="the run's folder, build/speed/NAME")
    ap.add_argument("--image", help="a kept program: image-run.elf, or a Windows one (.exe), which Wine runs")
    ap.add_argument("--processors", type=int, default=0, help="how many processors the game may use (0: all)")
    ap.add_argument("--graphics", choices=("software", "vulkan", "quiet"), default="software",
                    help="the drawing; quiet: the Vulkan path on a card that takes no time (run.py)")
    ap.add_argument("--script", default="campaign", help="port/play's gamepad script or a path")
    ap.add_argument("--seconds", type=float, default=300)
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"))
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"))
    ap.add_argument("--root", help="the folder for the game's drives, kept (default: one of the run's own, deleted)")
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    ap.add_argument("--wine", default="wine")
    ap.add_argument("--wine-prefix", default=os.environ.get("HALO2_PORT_WINPLAY_PREFIX") or WINE_FOLDER,
                    help="a Wine folder that is ready (port/winplay's own unless told otherwise)")
    ap.add_argument("--sample", action="store_true", help="Linux: the sampler too, for run.py --analyze")
    ap.add_argument("--keep-image", action="store_true", help="leave the program beside its times")
    ap.add_argument("--plain", action="store_true", help="no times from the device, which cost time themselves: the frames "
                    "are counted in the program's memory")
    ap.add_argument("--map", help="--plain with a Windows program: its link map (default: its name with .map)")
    ap.add_argument("--analyze", metavar="NAME", help="write the table of a run again")
    ap.add_argument("--window", action="append", default=[], type=scenes.parse_window, help="a line for these seconds of "
                    "the run, NAME:FROM-TO, or for the frames of a scene, NAME:DRAWS (repeatable)")
    ap.add_argument("--by", type=float, help="a line for every so many seconds")
    ap.add_argument("--quiet", dest="others_at_most", type=float, metavar="MOST", help="only the frames of the seconds in "
                    "which other programs had at most so many of the run's processors (such as 0.2; default: all frames)")
    args = ap.parse_args(argv)
    if not re.match(r"^[\w.-]+$", args.analyze or args.name):
        raise SystemExit("speed: a run's name is letters, digits, '.', '_' and '-'")
    if not args.analyze and not (args.image and os.path.isfile(args.image)):
        raise SystemExit("speed: --image names no program")
    if not args.analyze and is_windows(args.image) and not os.path.isdir(os.path.join(args.wine_prefix, "drive_c")):
        raise SystemExit("speed: %s is no Wine folder that is ready (--wine-prefix)" % args.wine_prefix)
    return args


def main(argv=None):
    args = arguments(argv)
    folder = os.path.join(folders.OUT, args.analyze or args.name)
    if not args.analyze:
        print("speed: the program %s" % play(args, folder))
    text = frame_table(folder, args.window, args.by, args.others_at_most)
    folders.write(os.path.join(folder, "frames.md"), text)
    print(text, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
