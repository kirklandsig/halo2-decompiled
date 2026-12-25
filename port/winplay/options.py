"""port/winplay/options.py: run.py's options, what they are when a run asks for nothing else, and which of them go together.

parser() makes them, in groups; check() puts a run's options right (whole paths, lists taken apart, the way files read, what
the answers read joined to the watched values) or refuses them with the reason."""

import argparse
import os
import re

from winplay.drives import SAVES_DRIVES, saves_folder
from winplay.follow_pad import FOLLOW_SETTING, SCRIPT_SOURCE, follow_known
from winplay.paths import HIDDEN, LINK, OUT, PLAY_LETTERS, PLAY_RUN, PORT_OUT, RESUME_SCRIPT, ROOT, refuse, wine_path
from winplay.image import DEFAULT_GRAPHICS, DEFAULT_PORT_OPT, DEFAULT_TAG, LIBRARIES
from winplay.wine import LOADER_SETTING, PREFIX_SETTING, default_prefix, prefix_problem
from winplay.pad_scripts import DIFFICULTIES, THEN_GAP, difficulty_lines, find_then, timed_script
from winplay.memory import WATCH_ALIASES, WATCH_EVERY, WATCH_KINDS, watch_specs
from winplay.script_threads import SCRIPTS_EVERY
from winplay.player.common import DEVICE_FLAG, LEVEL_CELL, LEVEL_VOLUME_TESTS, VOLUME_PLAYER
from winplay.player.way_files import read_ways
from winplay.player.look_counts import LOOK_COUNTS, SKIP_EVERY
from winplay.player.reverts import REVERT_SPECS
from winplay.player.device import DEVICE_GROUP, DEVICE_NEAR, DEVICE_OBJECT, device_specs
from winplay.player.guide import FOLLOW_NEAR, FOLLOW_OBJECT, FOLLOW_PRESS_EVERY, follow_specs
from winplay.player.volume import VOLUME_GLOBAL, VOLUME_INDEX, VOLUME_WAIT_MOST, volume_specs, volume_specs_all
from winplay.player.structures import structure_specs
from winplay.player.searching import LEVEL_FINE_CELL
from winplay.player.saves import SAVE_ASK
from winplay.title_times import TITLE_MARGIN

NAME_RE = re.compile(r"^[\w.-]+$")
ANSWER_WATCH_EVERY = 0.5        # seconds between two reads for the answers, unless --watch-every says
ANSWER_FRAME_EVERY = 60.0       # and between two kept frames, when none is asked for
# the buttons --follow-buttons may name, by port/runtime's script names; the start and back buttons open menus
FOLLOW_BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
                  "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right", "left-thumb", "right-thumb")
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
    ap.add_argument("--stand-in", action="append", default=[], help="link.py's option of that name (repeatable)")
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
                    help="every press held at least so long: the game reads the gamepad once a frame, and a busy machine draws "
                         "a menu frame every few seconds")
    ap.add_argument("--difficulty", choices=DIFFICULTIES,
                    help="the campaign's difficulty: the taps for it are added to the run's copy of the script")
    ap.add_argument("--then", metavar="SCRIPT",
                    help="a second script after the first, by its name in port/winplay/scripts or a path, such as walk")
    ap.add_argument("--then-at", type=float, metavar="SECONDS",
                    help="the first script's second at which it begins (default: %g s after its last step)" % THEN_GAP)
    ap.add_argument("--then-repeat", action="store_true", help="the second script again and again, to the time limit")
    ap.add_argument("--pad", choices=("script", "follow", "live"), default="script",
                    help="script (the default): the program reads the run's script; follow: it goes on reading, and the harness "
                         "adds lines to it; live: the harness itself, through a stand-in gamepad library")
    ap.add_argument("--pad-library", metavar="FILE",
                    help="with --pad live: this library, not one built from port/runtime's source")


def first_level_options(ap):
    """The answers to the first two levels' tests, from what is read of the going game."""
    ap = ap.add_argument_group("the first two levels")
    ap.add_argument("--answer-view", action="store_true",
                    help="the look tests, and then a walk in a widening square (with --pad follow or live)")
    ap.add_argument("--look-by", choices=("counts", "camera"), default=None,
                    help="what judges a look test: the level's own counts (the default with --pad follow), or the camera")
    ap.add_argument("--skip-scenes", action="store_true",
                    help="tap the A button every %g s until the player's own view is there" % SKIP_EVERY)
    ap.add_argument("--answer-revert", action="store_true", help="the look tests again after the level was set back to them")
    ap.add_argument("--answer-device", action="store_true",
                    help="the tutorial's control: to its front, the view onto it, the action button (with --pad follow)")
    ap.add_argument("--device-object", type=int, default=DEVICE_OBJECT, metavar="INDEX",
                    help="the control's object (default: %(default)s)")
    ap.add_argument("--device-group", type=int, default=DEVICE_GROUP, metavar="INDEX",
                    help="the device group the test waits for (default: %(default)s)")
    ap.add_argument("--device-flag", type=int, default=DEVICE_FLAG, metavar="INDEX",
                    help="the cutscene flag the place test measures from (default: %(default)s)")
    ap.add_argument("--device-near", type=float, default=DEVICE_NEAR, metavar="DISTANCE",
                    help="so near that flag the walk hands over to this answer (default: %(default)g)")
    ap.add_argument("--answer-follow", action="store_true", help="then after the level's guide, wherever it goes")
    ap.add_argument("--follow-object", type=int, default=FOLLOW_OBJECT, metavar="INDEX",
                    help="the guide's object (default: %(default)s)")
    ap.add_argument("--follow-near", type=float, default=FOLLOW_NEAR, metavar="DISTANCE",
                    help="near enough to the guide (default: %(default)g)")
    ap.add_argument("--follow-press", action="store_true", help="press a button now and then while near the guide")
    ap.add_argument("--follow-buttons", default="x-button", metavar="NAMES",
                    help="which ones, in turn, as a comma list (default: %%(default)s; any of %s)" % ", ".join(FOLLOW_BUTTONS))
    ap.add_argument("--follow-press-every", type=float, default=FOLLOW_PRESS_EVERY, metavar="SECONDS",
                    help="seconds between two (default: %(default)g)")
    ap.add_argument("--answer-volume", type=int, nargs="?", const=VOLUME_INDEX, default=None, metavar="INDEX",
                    help="then back by the player's own path into this trigger volume (%d when no number is given)" % VOLUME_INDEX)
    ap.add_argument("--volume-player", type=int, default=VOLUME_PLAYER, metavar="INDEX",
                    help="the object of the player's unit (default: %(default)s)")
    ap.add_argument("--volume-global", type=int, default=VOLUME_GLOBAL, metavar="INDEX",
                    help="the script global whose change begins that walk (default: %(default)s; -1: at once)")
    ap.add_argument("--volume-wait", type=float, default=VOLUME_WAIT_MOST, metavar="SECONDS",
                    help="it begins after so long at most, changed or not (default: %(default)g)")
    ap.add_argument("--volume-next", action="store_true",
                    help="after the lift that follows, into the nearest volume on the new floor")


def level_options(ap):
    """The player of every later level: its ways, its fights and its saves."""
    ap = ap.add_argument_group("the levels after them")
    ap.add_argument("--answer-level", action="store_true",
                    help="play every level after the second by what its scripts wait for (with --answer-volume and --scripts)")
    ap.add_argument("--level-way", metavar="FILE", action="append", default=[],
                    help="a way file: the ways to walk, and what else is known of one level; once for each level. The README "
                         "has its lines, and port/winplay/ways the files")
    ap.add_argument("--plan-ways", nargs="?", const=PLAN_SOURCE, metavar="FILE",
                    help="where the file has no way, one planned over the level's mesh (plan.py, with the classes of "
                         "port/online/menu_fight.py or of FILE)")
    ap.add_argument("--level-cell", type=float, default=LEVEL_CELL, metavar="SIZE",
                    help="where nothing else leads, a search over cells of this size (default: %(default)g; 0: none)")
    ap.add_argument("--level-fine", type=float, default=LEVEL_FINE_CELL, metavar="SIZE",
                    help="the finer search near a box on another floor (default: %(default)g; 0: none)")
    ap.add_argument("--level-tests", default=",".join(str(t) for t in LEVEL_VOLUME_TESTS), metavar="INDEXES",
                    help="the script functions that test a volume (default: %(default)s)")
    ap.add_argument("--no-fight", action="store_true", help="only walk, and go back for the shield")
    ap.add_argument("--no-retreat", action="store_true", help="do not go back when the shield runs low")
    ap.add_argument("--no-go-back", action="store_true",
                    help="leave a unit that is stuck where it is, and do not go back to the level's checkpoint for it")
    ap.add_argument("--camera-walk", action="store_true", help="steer the walk by the camera, not by the look's own record")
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
    ap.add_argument("--watch", action="append", default=[], metavar="NAME[+OFFSET|->OFFSET...][:KIND]|camera",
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
    """What only the checks set: stand-ins for the programs and folders the harness uses."""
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


def check_files(args):
    """The player's files and the image named are there; their paths are made whole."""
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
        HIDDEN[:] = [wine_path(args.xbe), wine_path(args.xbe).replace("/", "\\"), args.xbe]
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
        if not 0 <= args.script_delay < 1e6:
            refuse("--script-delay is auto, or 0 or more seconds")
    if not 0 <= args.script_hold < 1e6:
        refuse("--script-hold is 0 or more seconds")
    if args.seconds < 1:
        refuse("the time limit is a second or more (the program ends itself at it)")
    if not NAME_RE.match(args.name) or not NAME_RE.match(args.tag):
        refuse("a run's name and a tag are letters, digits, '.', '_' and '-'")
    for kept in (args.keep_saves, args.saves_from):
        if kept is not None and not NAME_RE.match(kept):
            refuse("--keep-saves and --saves-from take a name of letters, digits, '.', '_' and '-'")
    try:
        args.level_tests = tuple(int(t, 0) for t in args.level_tests.split(",") if t.strip())
        if not args.level_tests or not all(0 <= t < 0x1000 for t in args.level_tests):
            raise ValueError
    except ValueError:
        refuse("--level-tests is a comma list of script function indexes (0 to 4095)")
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
        args.script = args.script or RESUME_SCRIPT
    script = timed_script(play, play.find_script(args.script))
    steps, problems = play.read_script(script) if script else ([], [])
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
        if args.then_at is not None and not 0 <= args.then_at < 1e6:
            refuse("--then-at is 0 or more seconds")
    elif args.then_at is not None or args.then_repeat:
        refuse("--then-at and --then-repeat need --then")
    if args.pad == "follow" and not follow_known(args.script_source):
        refuse("--pad follow: port/runtime's script reader does not follow its file (%s is not in %s); --pad live plays "
               "the pad through the stand-in library instead" % (FOLLOW_SETTING, os.path.relpath(args.script_source, ROOT)))
    if args.pad_library and args.pad != "live":
        refuse("--pad-library needs --pad live")
    return script, steps


def needs(args):
    """The options that ask for another one, each with the reason."""
    for wanted, there, words in (
            (args.answer_device, args.answer_view, "--answer-device needs --answer-view (the device test comes after the "
             "look tests and the walk)"),
            (args.skip_scenes, args.answer_view, "--skip-scenes needs --answer-view (its presses stop once a look tap moves "
             "the view)"),
            (args.follow_press, args.answer_follow, "--follow-press needs --answer-follow"),
            (args.answer_follow, args.answer_device, "--answer-follow needs --answer-device (the follow begins once the "
             "device test is answered)"),
            (args.answer_volume is not None, args.answer_device, "--answer-volume needs --answer-device (the walk begins "
             "once the device test is answered)"),
            (args.volume_next, args.answer_volume is not None, "--volume-next needs --answer-volume"),
            (args.answer_level, args.answer_view, "--answer-level needs --answer-view, --answer-device and --answer-volume"),
            (args.level_way, args.answer_level, "--level-way needs --answer-level"),
            (args.plan_ways, args.answer_level, "--plan-ways needs --answer-level"),
            (args.save_at or args.keep_saves, args.answer_level, "--save-at and --keep-saves need --answer-level"),
            (args.answer_revert, args.answer_view, "--answer-revert needs --answer-view (it begins the view answer's look "
             "tests again)"),
            (args.script_bodies, args.scripts, "--script-bodies needs --scripts")):
        if wanted and not there:
            refuse(words)


def check_ranges(args):
    """The numbers of the answers' options."""
    args.follow_buttons = [b.strip() for b in args.follow_buttons.split(",") if b.strip()]
    bad = [b for b in args.follow_buttons if b not in FOLLOW_BUTTONS]
    if bad or not args.follow_buttons:
        refuse("--follow-buttons names buttons of: %s (not %s)" % (", ".join(FOLLOW_BUTTONS), ", ".join(bad) or "none"))
    index = lambda n: 0 <= n < 0x10000
    volume = args.answer_volume is not None
    for good, words in (
            (2.0 <= args.follow_press_every <= 600.0, "--follow-press-every is 2 to 600 seconds"),
            (not volume or index(args.answer_volume) and index(args.volume_player),
             "--answer-volume and --volume-player are indices from 0"),
            (not volume or -1 <= args.volume_global < 0x1000, "--volume-global is a script global's index from 0, or -1"),
            (not volume or 0.0 <= args.volume_wait <= 7200.0, "--volume-wait is 0 to 7200 seconds"),
            (not args.answer_device or index(args.device_object) and index(args.device_group) and index(args.device_flag),
             "--device-object, --device-group and --device-flag are indices from 0"),
            (not args.answer_device or 0.5 <= args.device_near <= 50.0, "--device-near is a distance from 0.5 to 50"),
            (not args.answer_follow or index(args.follow_object), "--follow-object is an index from 0"),
            (not args.answer_follow or 0.5 <= args.follow_near <= 20.0, "--follow-near is a distance from 0.5 to 20"),
            (args.level_cell == 0 or 0.25 <= args.level_cell <= 8,
             "--level-cell is 0 (no search) or a cell's width from 0.25 to 8"),
            (args.level_fine == 0 or 0.2 <= args.level_fine <= 2,
             "--level-fine is 0 (no finer search) or a cell's width from 0.2 to 2"),
            (not args.scripts or 0.2 <= args.scripts < 1e6, "--scripts is 0.2 seconds or more")):
        if not good:
            refuse(words)


def check_answers(args):
    """The answers fit together and with the gamepad; what they read joins the watched values."""
    if args.answer_volume is not None and args.answer_follow:
        refuse("--answer-volume and --answer-follow both take over after the device test: name one")
    if not args.answer_view:
        return
    if args.pad not in ("follow", "live"):
        refuse("--answer-view needs --pad follow or --pad live (the harness chooses the presses as the run goes)")
    if args.then:
        refuse("--answer-view takes the second script's place: no --then with it")
    args.look_by = args.look_by or ("counts" if args.pad == "follow" else "camera")
    if args.look_by == "counts" and args.pad != "follow":
        refuse("--look-by counts needs --pad follow (its taps are timed in the game's reads); --look-by camera with --pad "
               "live")
    if args.skip_scenes and args.look_by != "counts":
        refuse("--skip-scenes needs --look-by counts (its presses stop once a tap moves the view)")
    if args.answer_device and args.pad != "follow":
        refuse("--answer-device needs --pad follow (its pushes are timed in the game's reads, which the runtime's script "
               "reader counts)")
    if args.answer_revert and args.look_by != "counts":
        refuse("--answer-revert needs --look-by counts (the look tests are known passed by the level's counts)")
    if args.answer_level and (args.answer_volume is None or not args.scripts):
        refuse("--answer-level needs --answer-volume (it takes over once that answer has seen another level) and --scripts "
               "(it reads the level's waits from the script threads)")
    for spec in answers_watch(args):
        if spec not in args.watch:
            args.watch = args.watch + [spec]
    if args.watch_every == WATCH_EVERY:
        args.watch_every = ANSWER_WATCH_EVERY
    if not (args.frames or args.every or args.at):
        args.every = ANSWER_FRAME_EVERY         # (the frames' notes give the answers the game's pace)


def answers_watch(args):
    """What the answers read, as watch specs."""
    specs = ["camera"]
    if args.look_by == "counts":
        specs += LOOK_COUNTS
    if args.answer_device:
        specs += device_specs(args.device_object, args.device_group, args.device_flag).values()
    if args.answer_follow:
        specs += follow_specs(args.follow_object).values()
    if args.answer_volume is not None:
        specs += volume_specs(args.answer_volume, args.volume_player, args.volume_global).values()
        if args.volume_next:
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
        refuse("--watch %s: a spec is NAME[+OFFSET|->OFFSET|@OFFSET|#OFFSET|%%OFFSET|!OFFSET...][:KIND] (KIND: %s) or one "
               "of: %s" % (", ".join(bad), ", ".join(sorted(WATCH_KINDS)), ", ".join(sorted(WATCH_ALIASES))))
    if not 0.1 <= args.watch_every < 1e6:
        refuse("--watch-every is 0.1 seconds or more")


def check(args, play):
    """The options put right for a run, or refused with the reason; the first script's (path or None, steps)."""
    check_files(args)
    check_numbers(args)
    script = check_scripts(args, play)
    needs(args)
    check_ranges(args)
    check_answers(args)
    check_ways(args)
    check_watch(args)
    return script
