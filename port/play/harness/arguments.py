"""run.py's options, and what is wrong with a set of them."""
import argparse
import os
import re

import game_copy
from harness import PLAY_OUT, ROOT
from harness.folders import SAVES_DRIVES, saves_folder
from harness.launch import LINK, XBE_SETTING
from harness.script_copy import DIFFICULTIES


def parser(about):
    """Return an ArgumentParser for run.py with options grouped by subject.
    Use about as the program description."""
    ap = argparse.ArgumentParser(description=about)
    data = os.environ.get("HALO2_PORT_DRIVE_D")

    run = ap.add_argument_group("the run")
    run.add_argument("--name", default="play", help="the run's folder, build/play/NAME (default: play)")
    run.add_argument("--tag", help="link.py's tag, build/port/TAG (default: play-NAME); runs at the same time need "
                     "tags of their own")
    run.add_argument("--script", help="a gamepad script of port/play/scripts (its name) or a path")
    run.add_argument("--seconds", type=float, default=120, help="the run's time limit (default 120); 0: none, the run "
                     "goes until run.py is stopped (Ctrl-C or SIGTERM)")
    run.add_argument("--data", default=data, help="the image of the user's disc, or the folder that holds the maps folder, "
                     "the run's d: (default: $HALO2_PORT_DRIVE_D); only read")
    run.add_argument("--no-data", action="store_true", help="run without the game's data")
    run.add_argument("--xbe", default=os.environ.get(XBE_SETTING), metavar="FILE",
                     help="the player's own executable, for port/library's loader of the physics library's start-up "
                     "values (default: %s from the environment); never named in a report" % XBE_SETTING)
    run.add_argument("--graphics", choices=("vulkan", "software"), default="vulkan")
    run.add_argument("--keep-display", action="store_true", help="leave DISPLAY and WAYLAND_DISPLAY in the run's "
                     "environment (else nothing of the run can open a window)")
    run.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    run.add_argument("--online-loopback", metavar="BASE[,OTHER...]",
                     help="port/online on the loopback address, this copy's port base first and then the other copies' "
                     "(two copies on one machine: one run.py each, the bases swapped)")

    play = ap.add_argument_group("the driver")
    play.add_argument("--drive", action="store_true", help="port/play/drive.py beside the run: it plays on from a copy "
                      "of the script")
    play.add_argument("--drive-opt", action="append", default=[], metavar="NAME=VALUE",
                      help="a driver option (README; repeatable)")
    play.add_argument("--menus", choices=("screens", "timed"), default="screens",
                      help="with --drive and a script that begins at the title: the menus' presses made as each screen "
                      "comes up (the default), or at the script's own seconds")
    play.add_argument("--difficulty", choices=DIFFICULTIES, help="the campaign's difficulty, chosen on its screen in a "
                      "copy of the script")

    kept = ap.add_argument_group("what is kept from run to run")
    kept.add_argument("--cache", metavar="NAME", help="keep the game's cache drives, its copies of the maps, in "
                      "build/play/cache/NAME; runs at the same time need names of their own")
    kept.add_argument("--forget-preferences", action="store_true", help="with --cache: begin with the game's default "
                      "preferences; it copies its maps again then")
    kept.add_argument("--freeze-preferences", action="store_true",
                      help="with --cache: begin every run from the same preferences, those that the kept cache has "
                      "when this is first given; the map copies stay (save them after a run that started a game)")
    kept.add_argument("--keep-saves", metavar="NAME", help="when the run ends, copy its saved games to "
                      "build/play/saves/NAME")
    kept.add_argument("--saves-from", metavar="NAME", help="begin with a copy of the saved games kept as NAME. With "
                      "--cache this implies --forget-preferences unless you give --freeze-preferences")

    frames = ap.add_argument_group("frames")
    frames.add_argument("--frames", default="", help="frame numbers to keep, a comma list (each: the first frame file "
                        "written at or after it)")
    frames.add_argument("--exact-frame", action="store_true", help="with one frame in --frames: have the device write "
                        "that frame alone")
    frames.add_argument("--every", type=float, help="keep the newest frame every SECONDS of the run")
    frames.add_argument("--at", default="", help="run seconds at which to keep the newest frame, a comma list")
    frames.add_argument("--png", action="store_true", help="a PNG copy beside each kept frame, to look at")

    measures = ap.add_argument_group("measures")
    measures.add_argument("--sample", type=float, help="link.py's --sample; the report then gives the time per frame "
                          "by game call")
    measures.add_argument("--profile-from", type=float, help="the run second that starts from (default: 10 s after the "
                          "gamepad's last step)")
    measures.add_argument("--profile-to", type=float, help="and the one it ends at (default: the last sample)")
    measures.add_argument("--watch", action="append", default=[], help="link.py's --watch (repeatable)")
    measures.add_argument("--no-trace", dest="trace", action="store_false", help="no file trace (it slows the run)")

    link = ap.add_argument_group("link.py")
    link.add_argument("--port-opt", default="3", help="link.py's --port-opt (default 3)")
    link.add_argument("--define", action="append", default=[], help="link.py's --define (repeatable)")
    link.add_argument("--link-arg", action="append", default=[], help="any other link.py option (repeatable)")
    link.add_argument("--jobs", type=int, default=12)
    link.add_argument("--link", default=LINK, help=argparse.SUPPRESS)
    link.add_argument("--port-out", default=os.path.join(ROOT, "build", "port"), help=argparse.SUPPRESS)

    other = ap.add_argument_group("instead of a run")
    other.add_argument("--dry-run", action="store_true", help="print the command and settings; no build, no run")
    other.add_argument("--report-only", action="store_true", help="write the report again from the last run")
    other.add_argument("--clean", action="store_true", help="delete kept saves, floor grids, unused caches and "
                       "finished runs' frames and scratch roots, then stop")
    other.add_argument("--out", default=PLAY_OUT, help=argparse.SUPPRESS)
    return ap


def check(args):
    """Makes the options' words into values, and stops with what is wrong with them."""
    def refuse(wrong, words):
        if wrong:
            raise SystemExit("run.py: " + words)
    if args.no_data:
        args.data = None
    refuse(args.data and not game_copy.has_maps(args.data), "%s is no image of the game's disc and no folder with a maps "
           "folder in it" % args.data)
    try:
        args.frames = [int(x) for x in args.frames.split(",") if x.strip()]
        args.at = [float(x) for x in args.at.split(",") if x.strip()]
    except ValueError:
        refuse(True, "--frames and --at take comma lists of numbers")
    refuse(args.exact_frame and len(args.frames) != 1, "--exact-frame takes one frame number")
    refuse(args.seconds < 0, "--seconds takes 0 (no limit) or more")
    refuse(not re.match(r"^[\w.-]+$", args.name), "a run's name is letters, digits, '.', '_' and '-'")
    for name, what in ((args.cache, "a cache's name"), (args.keep_saves, "a name of kept saves"),
                       (args.saves_from, "a name of kept saves")):
        refuse(name is not None and not re.match(r"^[\w-]+$", name), "%s is letters, digits, '_' and '-'" % what)
    runs = not args.dry_run and not args.report_only
    refuse(runs and args.saves_from and not any(os.path.isdir(os.path.join(saves_folder(args, args.saves_from), l))
                                                for l in SAVES_DRIVES),
           "--saves-from %s: no such kept saves (--keep-saves makes them)" % args.saves_from)
    refuse(any(e.partition("=")[0] == XBE_SETTING for e in args.env), "name the player's executable with --xbe, not "
           "--env (the report would name it)")
    args.xbe = os.path.abspath(args.xbe) if args.xbe else None
    refuse(runs and args.xbe and not os.path.isfile(args.xbe), "--xbe names no file")
    for name in ("forget", "freeze"):
        refuse(getattr(args, name + "_preferences") and not args.cache, "--%s-preferences goes with --cache (a run "
               "without one has a fresh z:)" % name)
    refuse(args.freeze_preferences and args.forget_preferences, "--freeze-preferences and --forget-preferences: one or "
           "the other")
    if args.saves_from and args.cache and not args.freeze_preferences:
        # (a kept cache's preferences may name the profile that the list of profiles then begins at)
        args.forget_preferences = True
    refuse(args.drive and any(a.partition("=")[0] == "--sample-module" for a in args.link_arg),
           "--drive is link.py's --sample-module already: only one can be given")
    refuse(args.drive_opt and not args.drive, "--drive-opt goes with --drive")
    refuse(args.difficulty and not args.script, "--difficulty needs a --script (its press on the difficulty screen)")
    refuse(args.drive and not args.script, "--drive needs a --script (the driver adds to a copy of it)")
