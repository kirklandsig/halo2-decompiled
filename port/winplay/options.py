"""port/winplay/options.py: run.py's options, what they are when a run asks for nothing else, and which of them go together.

parser() makes them, in groups; check() puts a run's options right (whole paths, lists taken apart, the way files read, what
the answers read joined to the watched values) or refuses them with the reason.

An answer is a part of the player (player/) that does what a level asks for: the look tests, the control, the way into the
trigger volume, and one answer for every later level."""

import argparse
import os
import re

from winplay.drives import SAVES_DRIVES, saves_folder
from winplay.follow_pad import FOLLOW_SETTING, SCRIPT_SOURCE, follow_known
from winplay.paths import HIDDEN, LINK, OUT, PLAY_LETTERS, PLAY_RUN, PORT_OUT, ROOT, refuse, wine_path
from winplay.image import DEFAULT_GRAPHICS, DEFAULT_PORT_OPT, DEFAULT_TAG, LIBRARIES
from winplay.wine import LOADER_SETTING, PREFIX_SETTING, default_prefix, prefix_problem
from winplay.pad_scripts import DIFFICULTIES, THEN_GAP, difficulty_lines, find_then, timed_script
from winplay.memory import WATCH_ALIASES, WATCH_EVERY, WATCH_KINDS, watch_specs
from winplay.script_threads import SCRIPTS_EVERY
from winplay.player.common import LEVEL_CELL
from winplay.player.way_files import read_ways
from winplay.player.look_tests import LOOK_COUNTS
from winplay.player.reverts import REVERT_SPECS
from winplay.player.device import device_specs
from winplay.player.volume import volume_specs, volume_specs_all
from winplay.player.structures import structure_specs
from winplay.player.searching import LEVEL_FINE_CELL
from winplay.player.saves import SAVE_ASK
from winplay.title_times import TITLE_MARGIN

WATCH_SYNTAX = "NAME[+OFFSET|->OFFSET|@OFFSET|#OFFSET|%OFFSET|!OFFSET...][:KIND]"
NAME_RE = re.compile(r"^[\w.-]+$")
SECONDS_BOUND = 1_000_000       # exclusive upper bound for script delay, hold, --then-at and --scripts
                                # Also applies to --watch-every when there are watch specs.
ANSWER_WATCH_EVERY = 0.5        # seconds between two reads for the answers, unless --watch-every differs from its default
ANSWER_FRAME_EVERY = 60.0       # and between two kept frames, when none is asked for
PLAN_SOURCE = os.path.join(ROOT, "port", "online", "menu_fight.py")


def image_options(ap):
    """The Windows image: which one, and how the link makes it."""
    ap = ap.add_argument_group("the image")
    ap.add_argument("--tag", default=DEFAULT_TAG, help="the link's tag, build/port/TAG (default: %(default)s)")
    ap.add_argument("--library", choices=LIBRARIES + ("both",), default=LIBRARIES[0],
                    help="the C library whose image runs (default: %(default)s); both: one run each, and their frames compared")
    ap.add_argument("--image", help="run this image, with its map beside it, and build nothing")
    ap.add_argument("--rebuild", action="store_true", help="build the image even when one with these settings is there")
    ap.add_argument("--port-opt", default=DEFAULT_PORT_OPT, help="link.py's option of that name (default: %(default)s)")
    ap.add_argument("--define", action="append", default=[], help="link.py's option of that name (repeatable)")
    ap.add_argument("--link-arg", action="append", default=[], help="any other option of link.py (repeatable)")
    ap.add_argument("--allow-left-out", action="store_true",
                    help="have the image made without the port files that do not compile for Windows: for a scratch run only")
    ap.add_argument("--allow-missing", action="store_true",
                    help="have the image made although it lacks names, where it faults: for a scratch run only")
    ap.add_argument("--jobs", type=int, default=12, help="compilers at once (default: %(default)s)")


def run_options(ap):
    """One run of the program: its time, the player's own files, its settings, Wine."""
    ap = ap.add_argument_group("the run")
    ap.add_argument("--name", default="play", help="the run's folder, build/winplay/NAME (default: %(default)s)")
    ap.add_argument("--seconds", type=float, default=120, help="the program's time limit (default: %(default)s)")
    ap.add_argument("--grace", type=float, default=180,
                    help="seconds after it until a program that is still there is stopped (default: %(default)s)")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"),
                    help="the folder that holds the player's maps folder; only read (default: $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--no-data", action="store_true", help="run without the game's data")
    ap.add_argument("--xbe", default=os.environ.get(LOADER_SETTING), metavar="FILE",
                    help="the player's own executable; only read, and never named in a report (default: $%s)" % LOADER_SETTING)
    ap.add_argument("--xbe-beside", action="store_true",
                    help="do not name the executable to the program: it has to find it beside the data by itself")
    ap.add_argument("--graphics", choices=("vulkan", "software"), default=DEFAULT_GRAPHICS,
                    help="the renderer (default: %(default)s)")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE", help="a setting for the program (repeatable)")
    ap.add_argument("--prefix", default=default_prefix(),
                    help="the harness's own Wine prefix, a folder outside the checkout (default: $%s, or "
                         "halo2-port-winplay/prefix in the user's cache folder)" % PREFIX_SETTING)
    ap.add_argument("--wine", help="the wine command (default: the one on the path)")
    ap.add_argument("--wine-debug", default="-all", metavar="CHANNELS", help="Wine's debug channels (default: %(default)s)")


def pad_options(ap):
    """Who plays the gamepad, and the scripts with its presses."""
    ap = ap.add_argument_group("the gamepad")
    ap.add_argument("--script", help="a gamepad script of port/play/scripts by its name, or a path")
    ap.add_argument("--script-delay", default="auto", metavar="SECONDS|auto",
                    help="every step so much later, for a press before its screen is lost; auto (the default): by the title "
                         "screen's times measured on this machine, and a run whose first press came too early begins again")
    ap.add_argument("--title-margin", type=float, default=TITLE_MARGIN, metavar="SECONDS",
                    help="with auto: the first press begins so long after the latest of those times (default: %(default)g)")
    ap.add_argument("--script-hold", type=float, default=0.0, metavar="SECONDS",
                    help="minimum hold for first-script presses with no pad number and a numeric or omitted hold. "
                         "The game reads the gamepad once a frame, and a busy machine draws a menu frame every few seconds")
    ap.add_argument("--difficulty", choices=DIFFICULTIES,
                    help="the campaign's difficulty: the taps for it are added to the run's copy of the script")
    ap.add_argument("--then", metavar="SCRIPT",
                    help="a second script after the first, by its name in port/winplay/scripts or a path, such as walk")
    ap.add_argument("--then-at", type=float, metavar="SECONDS",
                    help="the first script's second at which it begins (default: %g s after its last step)" % THEN_GAP)
    ap.add_argument("--then-repeat", action="store_true", help="the second script again and again, to the time limit")
    ap.add_argument("--pad", choices=("script", "follow"), default="script",
                    help="script (the default): the program reads the run's script; follow: it goes on reading, and the harness "
                         "adds lines to it")


def first_level_options(ap):
    """The answers to the first two levels' tests, from what is read of the going game."""
    ap = ap.add_argument_group("the first two levels")
    ap.add_argument("--answer-view", action="store_true",
                    help="the look tests, and then a walk in a widening square (with --pad follow)")
    ap.add_argument("--answer-revert", action="store_true", help="the look tests again after the level was set back to them")
    ap.add_argument("--answer-device", action="store_true",
                    help="the tutorial's control: to its front, the view onto it, the action button (with --pad follow)")
    ap.add_argument("--answer-volume", action="store_true",
                    help="then back by the player's own path into the trigger volume that the level waits for, "
                         "and after the lift that follows into the nearest one on the new floor")


def level_options(ap):
    """The player of every later level: its ways, its fights and its saves."""
    ap = ap.add_argument_group("the levels after them")
    ap.add_argument("--answer-level", action="store_true",
                    help="play every level after the second by what its scripts wait for (with --answer-volume and --scripts)")
    ap.add_argument("--level-way", metavar="FILE", action="append", default=[],
                    help="a way file: the ways to walk, and what else is known of one level; once for each level. "
                         "docs/way_files.md has its lines, and port/winplay/ways the files")
    ap.add_argument("--plan-ways", nargs="?", const=PLAN_SOURCE, metavar="FILE",
                    help="where the file has no way, one planned over the level's mesh (plan.py, with the classes of "
                         "port/online/menu_fight.py or of FILE)")
    ap.add_argument("--level-cell", type=float, default=LEVEL_CELL, metavar="SIZE",
                    help="where nothing else leads, a search over cells of this size (default: %(default)g; 0: none)")
    ap.add_argument("--level-fine", type=float, default=LEVEL_FINE_CELL, metavar="SIZE",
                    help="the finer search near a box on another floor (default: %(default)g; 0: none)")
    ap.add_argument("--save-at", default="", metavar="VOLUMES",
                    help="the game's own save and quit, and back, before these volumes are gone for (a comma list); a file %s "
                         "in the run's folder asks for one at once" % SAVE_ASK)
    ap.add_argument("--keep-saves", metavar="NAME", help="a copy of each such save, build/winplay/saves/NAME-VOLUME")
    ap.add_argument("--saves-from", metavar="NAME-VOLUME", help="begin from such a copy")


def kept_options(ap):
    """What is read of the going program, and what is kept of a run."""
    ap = ap.add_argument_group("what is kept of a run")
    ap.add_argument("--frames", default="", help="frame numbers to keep, a comma list; for each the first frame at or after it")
    ap.add_argument("--exact-frame", action="store_true", help="with one number: have the program write that frame alone")
    ap.add_argument("--every", type=float, metavar="SECONDS", help="keep the newest frame every so many seconds")
    ap.add_argument("--at", default="", metavar="SECONDS", help="run seconds at which to keep it, a comma list")
    ap.add_argument("--png", action="store_true", help="a PNG copy beside each kept frame")
    ap.add_argument("--watch", action="append", default=[], metavar="|".join([WATCH_SYNTAX, *sorted(WATCH_ALIASES)]),
                    help="read a value of the going game into watch.tsv (repeatable; kinds: %s; u32 when none is given)" %
                         ", ".join(sorted(WATCH_KINDS)))
    ap.add_argument("--watch-every", type=float, default=WATCH_EVERY, metavar="SECONDS",
                    help="seconds between two reads (default: %(default)g)")
    ap.add_argument("--scripts", type=float, nargs="?", const=SCRIPTS_EVERY, default=0.0, metavar="SECONDS",
                    help="read the level's script threads every so many seconds (%g when no number is given)" % SCRIPTS_EVERY)
    ap.add_argument("--script-bodies", action="store_true", help="and every script's body, once a level (script-bodies.txt)")
    ap.add_argument("--script-places", action="store_true",
                    help="and at each read every thread's place in the program, a row of samples.tsv")
    ap.add_argument("--trace-files", dest="trace", action="store_true",
                    help="list every file the game opened, by Wine's file channel (slower)")
    ap.add_argument("--new-threads", action="store_true", help="a line for each thread of the program as it begins and ends")
    ap.add_argument("--fault-record", action="store_true",
                    help="let the host record an end by a signal: registers and mapped files, none of the program's memory; read "
                         "into the report and deleted")


def other_options(ap):
    """What the command does with no run."""
    ap = ap.add_argument_group("instead of a run")
    ap.add_argument("--dry-run", action="store_true", help="print the commands and settings")
    ap.add_argument("--report-only", action="store_true", help="write a finished run's report again")
    ap.add_argument("--compare", nargs=2, metavar=("RUN", "OTHER"),
                    help="two runs' kept frames side by side: names under build/winplay, or paths of a report.json")
    ap.add_argument("--clean", action="store_true", help="delete every kept frame, save and scratch folder")
    ap.add_argument("--delete-prefix", action="store_true", help="delete the harness's own Wine prefix")


def test_options(ap):
    """Add options hidden from --help. They set the pace of the answers and override the paths
    to programs, source files and output folders. The checks use them to supply substitutes."""
    ap.add_argument("--answer-pace", type=float, default=1.0, help=argparse.SUPPRESS)
    ap.add_argument("--script-source", default=SCRIPT_SOURCE, help=argparse.SUPPRESS)
    ap.add_argument("--link", default=LINK, help=argparse.SUPPRESS)
    ap.add_argument("--out", default=OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=PORT_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--letters", default=PLAY_LETTERS, help=argparse.SUPPRESS)
    ap.add_argument("--play", default=PLAY_RUN, help=argparse.SUPPRESS)


def parser(description):
    """The command's options, in the groups its --help shows."""
    ap = argparse.ArgumentParser(description=description)
    for add in (run_options, image_options, pad_options, first_level_options, level_options, kept_options, other_options,
                test_options):
        add(ap)
    return ap


def numbers(text, kind=int):
    """A comma list of numbers."""
    return [kind(x) for x in text.split(",") if x.strip()]


def executable_paths(path):
    """Return both Wine spellings and the host path to hide in reports, longest first."""
    windows = wine_path(path)
    return [windows, windows.replace("/", "\\"), path]


def check_files(args):
    """Check the Wine prefix and the requested files. Make the data, executable and image paths absolute.
    A dry run still checks the maps folder but skips the executable and image existence checks.
    Keep the executable's path in HIDDEN so reports can hide it."""
    problem = prefix_problem(args.prefix)
    if problem:
        refuse(problem)
    if args.no_data:
        args.data = None
    if args.data:
        args.data = os.path.abspath(args.data)
        if not os.path.isdir(os.path.join(args.data, "maps")):
            refuse("%s has no maps folder" % args.data)
    if args.xbe:
        args.xbe = os.path.abspath(args.xbe)
        if not args.dry_run and not os.path.isfile(args.xbe):
            refuse("--xbe names no file")
        HIDDEN[:] = executable_paths(args.xbe)
    if args.xbe_beside and not (args.xbe and args.data):
        refuse("--xbe-beside needs the data and --xbe (the file to put beside it)")
    if args.image:
        args.image = os.path.abspath(args.image)
        if not args.dry_run and not os.path.isfile(args.image):
            refuse("no image at %s" % args.image)


def check_numbers(args):
    """The run's times and names, and the lists of numbers taken apart."""
    try:
        args.frames, args.at = numbers(args.frames), numbers(args.at, float)
    except ValueError:
        refuse("--frames and --at take comma lists of numbers")
    if args.exact_frame and len(args.frames) != 1:
        refuse("--exact-frame takes one frame number")
    if args.script_delay != "auto":
        try:
            args.script_delay = float(args.script_delay)
        except ValueError:
            args.script_delay = -1.0
        if not 0 <= args.script_delay < SECONDS_BOUND:
            refuse("--script-delay is auto, or 0 or more seconds")
    if not 0 <= args.script_hold < SECONDS_BOUND:
        refuse("--script-hold is 0 or more seconds")
    if args.seconds < 1:
        refuse("the time limit is a second or more (the program ends itself at it)")
    if not NAME_RE.match(args.name) or not NAME_RE.match(args.tag):
        refuse("a run's name and a tag are letters, digits, '.', '_' and '-'")
    for kept in (args.keep_saves, args.saves_from):
        if kept is not None and not NAME_RE.match(kept):
            refuse("--keep-saves and --saves-from take a name of letters, digits, '.', '_' and '-'")
    try:
        args.save_at = numbers(args.save_at)
    except ValueError:
        refuse("--save-at is a comma list of trigger volumes")


def line_problems(problems):
    return "; ".join("line %d: %s" % p for p in problems)


def check_scripts(args, play):
    """The gamepad scripts: (the first one's path or None, its steps); the second one's path and steps go to args."""
    if args.saves_from:
        if not args.level_way:
            refuse("--saves-from needs --answer-level with --level-way (the way file's level and start line tell the "
                   "level answer where it is)")
        if not args.dry_run and not args.report_only and not any(
                os.path.isdir(os.path.join(saves_folder(args.out, args.saves_from), d)) for d in SAVES_DRIVES):
            refuse("--saves-from %s: no such kept saves (--keep-saves makes them)" % args.saves_from)
        args.script = args.script or "resume"       # (port/play's: the menus to a kept save)
    script, steps, problems = timed_script(play, play.find_script(args.script))
    if problems:
        refuse("%s: %s" % (os.path.relpath(script, ROOT), line_problems(problems)))
    if args.difficulty:
        if not script:
            refuse("--difficulty needs a --script (its press on the difficulty screen)")
        with open(script) as f:
            try:
                difficulty_lines(f.read().split("\n"), args.difficulty)
            except ValueError as e:
                refuse("--difficulty: %s" % e)
    args.then_steps = []
    if args.then:
        args.then = find_then(args.then)
        args.then_steps, problems = play.read_script(args.then)
        if problems or not args.then_steps:
            refuse("%s: %s" % (os.path.relpath(args.then, ROOT), line_problems(problems) or "no steps"))
        if args.then_at is not None and not 0 <= args.then_at < SECONDS_BOUND:
            refuse("--then-at is 0 or more seconds")
    elif args.then_at is not None or args.then_repeat:
        refuse("--then-at and --then-repeat need --then")
    if args.pad == "follow" and not follow_known(args.script_source):
        refuse("--pad follow: port/runtime's script reader does not follow its file (%s is not in %s)" % (
            FOLLOW_SETTING, os.path.relpath(args.script_source, ROOT)))
    return script, steps


def needs(args):
    """Check option dependencies and answer ranges in the order errors are reported."""
    for wanted, there, words in (
            (args.answer_device, args.answer_view, "--answer-device needs --answer-view (the device test comes after the "
             "look tests and the walk)"),
            (args.answer_volume, args.answer_device, "--answer-volume needs --answer-device (the walk begins once "
             "the device test is answered)"),
            (args.answer_level, args.answer_view, "--answer-level needs --answer-view, --answer-device and --answer-volume"),
            (args.level_way, args.answer_level, "--level-way needs --answer-level"),
            (args.plan_ways, args.answer_level, "--plan-ways needs --answer-level"),
            (args.save_at or args.keep_saves, args.answer_level, "--save-at and --keep-saves need --answer-level"),
            (args.answer_revert, args.answer_view, "--answer-revert needs --answer-view (it begins the view answer's look "
             "tests again)"),
            (args.script_bodies, args.scripts, "--script-bodies needs --scripts")):
        if wanted and not there:
            refuse(words)

    # Check ranges and gamepad options before the final --answer-level requirements.
    check_ranges(args)
    if args.answer_view and args.pad != "follow":
        refuse("--answer-view needs --pad follow (the harness chooses the presses as the run goes)")
    if args.answer_view and args.then:
        refuse("--answer-view takes the second script's place: no --then with it")
    if args.answer_level and not (args.answer_volume and args.scripts):
        refuse("--answer-level needs --answer-volume (it takes over once that answer has seen another level) and --scripts "
               "(it reads the level's waits from the script threads)")


def check_ranges(args):
    """Refuse --level-cell, --level-fine or --scripts when its number is out of range."""
    for good, words in (
            (args.level_cell == 0 or 0.25 <= args.level_cell <= 8,
             "--level-cell is 0 (no search) or a cell's width from 0.25 to 8"),
            (args.level_fine == 0 or 0.2 <= args.level_fine <= 2,
             "--level-fine is 0 (no finer search) or a cell's width from 0.2 to 2"),
            (not args.scripts or 0.2 <= args.scripts < SECONDS_BOUND, "--scripts is 0.2 seconds or more")):
        if not good:
            refuse(words)


def frames_requested(settings):
    """Return True if the run requested frames by number, interval or time."""
    return bool(settings.get("frames") or settings.get("every") or settings.get("at"))


def add_answer_watches(args):
    """Add the answers' watches and set their default sampling intervals."""
    if not args.answer_view:
        return
    args.watch = args.watch.copy()
    for spec in answers_watch(args):
        if spec not in args.watch:
            args.watch.append(spec)
    if args.watch_every == WATCH_EVERY:
        args.watch_every = ANSWER_WATCH_EVERY
    if not frames_requested(vars(args)):
        args.every = ANSWER_FRAME_EVERY         # (the frames' notes give the answers the game's pace)


def answers_watch(args):
    """What the answers read, as watch specs."""
    specs = ["camera", *LOOK_COUNTS]
    if args.answer_device:
        specs += device_specs().values()
    if args.answer_volume:
        specs += volume_specs().values()
        specs += [spec for one in volume_specs_all().values() for spec in one.values()]
    if args.answer_revert:
        specs += REVERT_SPECS
    if args.answer_level:
        specs += list(WATCH_ALIASES["player"]) + structure_specs()
    return specs


def check_ways(args):
    """The way files read (args.ways), and the planner's source."""
    args.ways = None
    if args.level_way:
        try:
            args.ways = [read_ways(w) for w in args.level_way]
        except OSError as e:
            refuse("--level-way: the way file cannot be read (%s)" % e.strerror)
        except ValueError as e:
            refuse("--level-way: %s" % e)
        levels = [w["level"] for w in args.ways]
        if len(levels) > 1 and (None in levels or len(set(levels)) < len(levels)):
            refuse("--level-way: of more than one way file each needs a level line, no two the same")
        if args.saves_from and (args.ways[0]["level"] is None or args.ways[0]["start"] is None):
            refuse("--saves-from: the way file has no level or no start line")
    if args.plan_ways:
        args.plan_ways = os.path.abspath(args.plan_ways)
        if not os.path.isfile(args.plan_ways):
            refuse("--plan-ways: no file %s (it holds the Mesh and Ways classes)" % os.path.relpath(args.plan_ways, ROOT))


def check_watch(args):
    if not args.watch:
        return
    bad = watch_specs(args.watch)[1]
    if bad:
        refuse("--watch %s: a spec is %s (KIND: %s) or one of: %s" % (
            ", ".join(bad), WATCH_SYNTAX, ", ".join(sorted(WATCH_KINDS)), ", ".join(sorted(WATCH_ALIASES))))
    if not 0.1 <= args.watch_every < SECONDS_BOUND:
        refuse("--watch-every is 0.1 seconds or more")


def check(args, play):
    """Put the options in ARGS right for a run, or refuse them with the reason. Return the first script's (path or None, steps).
    PLAY is port/play/run.py as a module (paths.load_play)."""
    check_files(args)
    check_numbers(args)
    script = check_scripts(args, play)
    needs(args)
    add_answer_watches(args)
    check_ways(args)
    check_watch(args)
    return script
