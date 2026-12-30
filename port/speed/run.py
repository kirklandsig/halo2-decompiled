#!/usr/bin/env python3
"""port/speed/run.py: where a whole-game run of the port spends its time.

Plays the game through port/play/run.py, by one of its gamepad scripts, with a sampling profiler loaded from outside
(host/sampler.c), and writes a table under build/speed/NAME/: the frames a second at each screen, and the share of the
processor time in each stage and function, by thread. Or it plays a program kept from an earlier run (--image), or
writes other tables from a run already made (--analyze, --compare).

    python3 port/speed/run.py --script title --seconds 90 --name title-vk
    python3 port/speed/run.py --script campaign --seconds 300 --graphics software --name camp-sw
    python3 port/speed/run.py --image build/speed/camp-sw/image-run.elf --script campaign --name again
    python3 port/speed/run.py --analyze NAME                # the table again from a kept run
    python3 port/speed/run.py --script title --dry-run      # the command alone

The data folder (HALO2_PORT_DRIVE_D or --data) is only read, and the run's writable drives are deleted at its end.
Nothing here names a map file. Start at main: new_run plays the game and writes its table, analyze and compare write
tables from runs already made. The parts are in measure/, by subject. Python 3, standard library only; clang, nm and
addr2line from the host.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from measure import builds, drawing_log, folders, launch, run_files, scenes, side_by_side, source_lines  # noqa: E402
from measure.run_tables import write_tables  # noqa: E402
from measure.symbols import copy_program  # noqa: E402

FRAME_FILE = "frame.bmp"
# PLAY_FILES are the harness's files that are copied into the run's folder. LOG_END has the last part of what the program
# printed. WHOLE_LOG has all of its standard error, and is there only when that was too long for LOG_END.
PLAY_FILES = ("progress.tsv", "report.json", "report.txt")
WHOLE_LOG, LOG_END = "run-stderr.txt", "run.log"
POLL_SECONDS = 0.5              # between two looks at the device's notes
SCENE_TOP, LINES_TOP = 30, 40   # the smallest --top that the scene and the line tables use
# a press as the runtime says it: the second, the script's line, the button
PRESS = re.compile(r"^port runtime: gamepad script: ([\d.]+) s \(line (\d+)(?:,[^)]*)?\): (?:pad \d: )?(\S+) (?:down|tap)\b")


# ---- a run through the play harness

def harness_name(args):
    """The run's name for port/play/run.py, which keeps a run in build/play/NAME."""
    return "speed-" + args.name


def harness_tag(args):
    """The tag of the run's build, which link.py keeps in build/port/TAG."""
    return args.tag or harness_name(args)


def play_command(args, preload, samples):
    """The words of the command that has port/play/run.py build the port and play it. For the quiet card it asks for the
    Vulkan path. The card's library is among the settings (--env), where new_run puts it, but not in a --dry-run."""
    env = ["%s=%s" % setting for setting in launch.sampler(preload, samples, args.interval_us).items()]
    command = [sys.executable, folders.PLAY, "--name", harness_name(args), "--tag", harness_tag(args),
               "--seconds", "%g" % args.seconds, "--graphics", "software" if args.graphics == "software" else "vulkan",
               "--port-opt", args.port_opt, "--no-trace"]
    if args.no_data:
        command.append("--no-data")
    elif args.data:
        command += ["--data", args.data]
    link = ["--game-opt=" + args.game_opt] if args.game_opt != "0" else []
    if args.notes:
        env.append("HALO2_PORT_FRAME_FILE=" + os.path.join(os.path.dirname(samples), FRAME_FILE))
    for option, values in (("--script", [args.script] if args.script else []), ("--env", env + args.env),
                           ("--define", args.define)):
        for value in values:
            command += [option, value]
    return command + ["--link-arg=" + word for word in link + args.link_arg] + args.play_option


def play(args, folder, samples):
    """Builds the port and plays it; the harness's exit status."""
    built = os.path.join(folders.ROOT, "build", "port", harness_tag(args))
    played = os.path.join(folders.ROOT, "build", "play", harness_name(args))
    begun = time.time()
    with open(os.path.join(folder, "play.out"), "w") as log:
        status = subprocess.run(play_command(args, builds.build_sampler(folder), samples), cwd=folders.ROOT, stdout=log,
                                stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL).returncode
    folders.drop_pictures(folder)
    for name in PLAY_FILES:
        path = os.path.join(played, name)
        if os.path.exists(path):
            shutil.copyfile(path, os.path.join(folder, name))
    # (a tag's folder may have an earlier run's)
    whole = os.path.join(built, WHOLE_LOG)
    is_new = os.path.exists(whole) and os.path.getmtime(whole) >= begun
    drawing_log.keep_lines(whole if is_new else os.path.join(played, LOG_END), folder)
    # a copy of the program, so that --analyze still names its code after the tag is built again
    if folders.kept_program(built):
        copy_program(folders.kept_program(built), os.path.join(folder, folders.PROGRAM))
    return status


# ---- a run of a kept program

def note_counts(text):
    """(frame, draws, triangles) in the graphics device's notes of a frame: the draws are those from vertex streams,
    the game's own, and the triangles those the device was given. A count they lack is 0; None without a frame."""
    def count(name):
        found = re.search(r"^%s\t(\d+)" % name, text, re.M)
        return int(found.group(1)) if found else None
    frame = count("frame")
    return None if frame is None else (frame, count("draws from vertex streams") or 0, count("triangles") or 0)


def presses(folder, script):
    """The gamepad script's presses at the seconds the program made them (a line may wait for its screen and have none
    of its own), each with its line's comment."""
    comments = {step["line"]: step["note"].strip() for step in launch.play_harness().read_script(script)[0]} if script else {}
    return [{"what": found.group(3) + " down", "run second": float(found.group(1)),
             "note": comments.get(int(found.group(2)), "")}
            for found in map(PRESS.match, run_files.log_lines(os.path.join(folder, run_files.LOG))) if found]


def play_kept(args, folder, samples):
    """Runs a kept program by itself, without a build, with the settings port/link.py gives a run. Its frames are
    counted from the device's notes, which it writes at most once a second beside the frame's picture. Two programs run
    side by side this way see the same load. Leaves the files the harness would; the program's exit status."""
    program, picture = os.path.join(folder, folders.PROGRAM), os.path.join(folder, FRAME_FILE)
    notes = picture + ".txt"
    copy_program(args.image, program)
    folders.drop_drives(folder)
    for name in folders.DRIVES:
        os.makedirs(os.path.join(folder, name))
    script = launch.script_path(args.script)
    env = launch.environment(os.path.join(folder, "root"), script, None if args.no_data else args.data,
                             os.environ.get("HALO2_PORT_XBE"), args.graphics)
    env.update(launch.sampler(builds.build_sampler(folder), samples, args.interval_us), HALO2_PORT_FRAME_FILE=picture,
               HALO2_SPEED_EXE=folders.PROGRAM, **launch.settings(args.env))
    rows = [(0.0, 0, 0, 0)]
    with open(os.path.join(folder, run_files.LOG), "w") as log:
        begun = time.time()
        process = launch.start(program, folder, env, log)
        try:
            while process.poll() is None and time.time() - begun < args.seconds:
                time.sleep(POLL_SECONDS)
                if os.path.exists(notes):
                    with open(notes, errors="replace") as f:
                        counts = note_counts(f.read())
                    if counts and counts[0] != rows[-1][1]:
                        rows.append((time.time() - begun,) + counts)
        finally:
            launch.end(process)
            folders.drop_drives(folder)
            folders.drop_pictures(folder)
    run_files.write_progress(os.path.join(folder, "progress.tsv"), rows + [(time.time() - begun,) + rows[-1][1:]])
    folders.write(os.path.join(folder, "report.json"), json.dumps({
        "settings": {"script": folders.shown(script) if script else None, "graphics": args.graphics,
                     "seconds": args.seconds, "image": folders.shown(program)},
        "summary": {"gamepad": presses(folder, script)}}, indent=1))
    return process.returncode


def new_run(args):
    """Plays one run into build/speed/NAME, through the play harness or with --image a kept program, and writes its table.
    The files that an earlier run of that name left in the folder are deleted first, so --image must not name one of
    them. With --dry-run it prints the harness's command and does nothing else. Returns 0, and exits with a message when
    the run left no samples."""
    if not re.match(r"^[\w.-]+$", args.name):
        raise SystemExit("speed: a run's name is letters, digits, '.', '_' and '-'")
    folder = os.path.join(folders.OUT, args.name)
    samples = os.path.join(folder, run_files.SAMPLES)
    if args.census:
        args.env.append("HALO2_PORT_RASTER_CENSUS=" + os.path.join(folder, drawing_log.CENSUS_FILE))
    if args.dry_run:
        print("command: %s" % " ".join(play_command(args, builds.sampler_path(folder), samples)))
        return 0
    os.makedirs(folder, exist_ok=True)
    for name in os.listdir(folder):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            os.unlink(path)
    if args.graphics == "quiet":
        args.env += ["%s=%s" % setting for setting in launch.quiet_card(folder, os.environ).items()]
    status = (play_kept if args.image else play)(args, folder, samples)
    if not os.path.exists(samples):
        raise SystemExit("speed: no samples (the run's exit %s; its log is in %s)" % (status, folders.shown(folder)))
    print(write_tables(folder, folders.kept_program(folder), args.top, every=args.every))
    print("speed: the run ended with %s; table in %s" % (status, folders.shown(os.path.join(folder, "table.md"))))
    return 0


# ---- other tables from runs already made

def parse_span(text):
    found = re.match(r"^(\d+(?:\.\d*)?)-(\d+(?:\.\d*)?)$", text)
    if not found or float(found.group(1)) >= float(found.group(2)):
        raise SystemExit("speed: --span is START-END in seconds, START before END")
    return float(found.group(1)), float(found.group(2))


def kept_run(name):
    folder = os.path.join(folders.OUT, name)
    return run_files.KeptRun(folder, folders.kept_program(folder))


def scene_of(name, draws):
    scene = scenes.find_scene(kept_run(name), draws)
    if scene is None:
        raise SystemExit("speed: %s has no window of about %g draw calls a frame" % (name, draws))
    return scene


def compare(args, span):
    """Returns the text of --compare: the kept runs side by side, window by window. SPAN, when given, adds a table of that
    part of each run. With --scene the text compares that scene of each run instead, and SPAN is not used."""
    if args.scene is None:
        return side_by_side.compare_runs(args.compare, folders.OUT, span)
    named = [(name, scene_of(name, args.scene)) for name in args.compare]
    return "\n".join(side_by_side.compare_scenes(named, max(args.top, SCENE_TOP)))


def analyze(args, span):
    """--analyze: the text of the table asked for, which is also written into the run's folder."""
    folder = os.path.join(folders.OUT, args.analyze)
    if args.scene is not None:
        name = "scene-%g.md" % args.scene
        lines = scenes.scene_lines(args.analyze, scene_of(args.analyze, args.scene), max(args.top, SCENE_TOP))
    elif args.slowest:
        name = "slowest.md"
        lines = scenes.slowest_lines(args.analyze, scenes.slowest(kept_run(args.analyze), args.slowest, args.every))
    elif args.lines is not None:
        if not folders.kept_program(folder):
            raise SystemExit("speed: --lines needs the run's %s" % folders.PROGRAM)
        return source_lines.write_lines(kept_run(args.analyze), span, args.lines, max(args.top, LINES_TOP), args.thread)
    else:
        return write_tables(folder, folders.kept_program(folder), args.top, span, args.every) + "\n"
    folders.write(os.path.join(folder, name), "\n".join(lines))
    return "\n".join(lines)


def arguments(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    run = ap.add_argument_group("a run")
    run.add_argument("--name", default="run", help="the run's folder, build/speed/NAME (default: run)")
    run.add_argument("--script", default="title", help="port/play's gamepad script (title, campaign) or a path")
    run.add_argument("--seconds", type=float, default=120)
    run.add_argument("--graphics", choices=("vulkan", "software", "quiet"), default="vulkan",
                     help="the drawing path; quiet: the Vulkan path on a card that takes no time and draws nothing "
                     "(host/quiet_card.c), so what is left is the game's thread")
    run.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the game's data folder, only read")
    run.add_argument("--no-data", action="store_true")
    run.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    run.add_argument("--interval-us", type=int, default=launch.INTERVAL_US, help="microseconds of processor time a sample")
    run.add_argument("--notes", action="store_true", help="keep the graphics device's frame notes (counts: the "
                     "draws each path drew); the frame's picture is deleted")
    run.add_argument("--census", action="store_true", help="count every software draw under its shape: the draws, "
                     "triangles, pixels and processor time of each")
    run.add_argument("--image", help="run this kept program (image-run.elf) without a build, for comparisons side by side")
    run.add_argument("--dry-run", action="store_true", help="print the command alone")
    build = ap.add_argument_group("its build, by port/play/run.py")
    build.add_argument("--tag", help="link.py's tag (default: speed-NAME); runs at once need tags of their own")
    build.add_argument("--port-opt", default="3")
    build.add_argument("--game-opt", choices=("0", "1", "2", "3", "s"), default="2",
                       help="the game's own files at this level (2, a player's build; 0: not optimized, half as long again)")
    build.add_argument("--define", action="append", default=[])
    build.add_argument("--link-arg", action="append", default=[], help="another link.py option (repeatable)")
    build.add_argument("--play-option", action="append", default=[], metavar="WORD", help="a word for port/play/run.py as "
                       "it is (repeatable: --play-option=--drive walks the levels with its scripted player)")
    kept = ap.add_argument_group("tables")
    kept.add_argument("--analyze", metavar="NAME", help="write the table again from build/speed/NAME")
    kept.add_argument("--compare", metavar="NAME", nargs="+", help="kept runs side by side, window by window")
    kept.add_argument("--top", type=int, default=25, help="functions in the table")
    kept.add_argument("--every", type=float, help="seconds a row of the frames a second by time (30; 0: no such table)")
    kept.add_argument("--span", metavar="START-END", help="with --analyze: the processor time tables of that part "
                      "of the run alone (seconds), into table-START-END.md; with --compare: each run's "
                      "frames, frames a second and processor-seconds a frame over that part")
    kept.add_argument("--lines", metavar="FUNCTION", nargs="*", help="with --analyze: the samples by source line "
                      "(of these functions alone, when named; with --span, of that part of the run), into "
                      "lines.md or lines-START-END.md")
    kept.add_argument("--thread", help="with --analyze and --lines: one thread's samples alone (main, or a thread id), "
                      "with the thread's samples by owner")
    kept.add_argument("--scene", metavar="DRAWS", type=float, help="with --analyze: the frames of the "
                      "scene with about DRAWS draw calls a frame, wherever in the run they are: the main thread's "
                      "milliseconds a frame by owner and by function, into scene-DRAWS.md; with --compare: the runs' "
                      "scenes side by side")
    kept.add_argument("--slowest", metavar="N", type=int, help="with --analyze: the N windows of --every seconds (10 when it "
                      "is not given) whose frames took the most processor time, and the functions it went to")
    args = ap.parse_args(argv)
    if args.every is None:
        args.every = 10.0 if args.slowest else 30.0
    if args.slowest and (args.slowest < 0 or args.every <= 0):
        raise SystemExit("speed: --slowest is a number of windows, --every their seconds")
    return args


def main(argv=None):
    args = arguments(argv)
    span = parse_span(args.span) if args.span else None
    if args.compare or args.analyze:
        print((compare if args.compare else analyze)(args, span), end="")
        return 0
    return new_run(args)


if __name__ == "__main__":
    sys.exit(main())
