"""run.py's options, and what goes with what."""
import argparse
import os
import re

from runner import GAME_SOURCE, MENUS_OUT, PLAY_RUN, PORT_OUT, WINPLAY_OUT, WINPLAY_RUN
from runner.pictures_drawn import DRAW_FRAMES_MOST, draw_frames_env
from runner.ready import READY_LEAST, READY_MOST
from runner.script_copies import PACE_LEAST
from runner.scripts import PREFERENCES

SLACK_MOST = 600
TAG_RE = re.compile(r"^[A-Za-z0-9_.-]+$")


def parser(summary):
    ap = argparse.ArgumentParser(description=summary)
    ap.add_argument("scripts", nargs="*", help="script names in port/menus/scripts (default: every one)")
    ap.add_argument("--seconds", type=float, help="each run's time limit when its script gives none (300)")
    ap.add_argument("--tag", help="link.py's tag when the script gives none (menus)")
    ap.add_argument("--every", type=float, help="keep the newest frame every SECONDS (3)")
    ap.add_argument("--data", help="the data folder (default: port/play/run.py's, $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--look", action="store_true", help="keep each run's frames with PNG copies to look at")
    ap.add_argument("--every-frame", action="store_true", help="have the graphics device write every frame on its "
                    "presenting thread and read each one's numbers while the run goes (pixels lit, the 3D "
                    "backdrop by frame number; no picture kept)")
    ap.add_argument("--play-arg", action="append", default=[], help="any other port/play/run.py option")
    ap.add_argument("--no-guard", action="store_true", help="no guard (it stops a run when a campaign screen opens)")
    ap.add_argument("--slack", type=float, help="play copies of the game-start scripts (under build/menus/scripts/) "
                    "that wait SECONDS more after each game's start and for its end, in every script of a group "
                    "alike: for a machine so loaded that either takes a minute or more (README)")
    ap.add_argument("--pace", type=float, help="play copies of the scripts (under build/menus/scripts/) with every "
                    "wait times FACTOR (%g to 1), for a game that keeps its own pace: with --draw-frames (README)"
                    % PACE_LEAST)
    ap.add_argument("--ready", type=float, metavar="SECONDS", help="make each step from here, a press once the screen "
                    "and row its comment names are up (waiting up to SECONDS, %g to %g) and as a tap, the copies of a "
                    "game on one clock that stands still meanwhile, and end the run after the last step: for a "
                    "machine so loaded that presses come too early (README)" % (READY_LEAST, READY_MOST))
    ap.add_argument("--draw-frames", metavar="N|SECONDSs", help="have the graphics device draw one frame in N, or one "
                    "every so many seconds (1s): the game plays every frame, and a loaded machine keeps its pace")
    ap.add_argument("--times", action="store_true", help="count the frames from each press to its finished screen, and "
                    "say what they and their processor time went on (needs --ready)")
    ap.add_argument("--spread", help="with --parallel: share the scripts that give no link tag of their own "
                    "among these tags (comma-separated, e.g. menus,menus-b), one thread each")
    ap.add_argument("--parallel", action="store_true", help="play the scripts of each link tag in a thread of "
                    "their own (two tags: two runs at once)")
    ap.add_argument("--preferences", choices=PREFERENCES, help="what a run that keeps a cache (--cache) does "
                    "with the game's kept preferences file when its script does not say: 'reset' (deleted before "
                    "the run, port/play's --forget-preferences: the lobby opens on the game's defaults and the maps "
                    "are copied again; the default), 'frozen' (port/play's --freeze-preferences: every run begins "
                    "from the file an earlier run left and the map copies stay) or 'kept' (left as it is)")
    ap.add_argument("--windows", action="store_true", help="play the paths on the port's Windows program under Wine, "
                    "through port/winplay, in place of the Linux one (needs --ready; its tables go to "
                    "build/menus/windows)")
    ap.add_argument("--relink", action="store_true", help="with --windows: link the images these paths need again, "
                    "from the files as they are now, and end (a Linux run always does; a Windows run takes the "
                    "image that is there)")
    ap.add_argument("--tags", metavar="TAG[,TAG...]", help="the link tag of each script in the order given, in place "
                    "of its own (port/menus/suite.py's places)")
    ap.add_argument("--caches", metavar="NAME[,NAME...]", help="the kept cache of each script in the order given, in "
                    "place of its own; a script that keeps none has none")
    ap.add_argument("--pictures", metavar="FOLDER", help="keep one picture of each screen a path's presses found, in "
                    "FOLDER, as PATH-LINE-SCREEN.bmp (delete them by hand; port/menus/pictures.py compares two "
                    "folders)")
    ap.add_argument("--check", action="store_true", help="check the scripts' format only")
    ap.add_argument("--dry-run", action="store_true", help="print each run's command; no run")
    ap.add_argument("--table-only", action="store_true", help="write the tables again from the last runs")
    ap.add_argument("--clean", action="store_true", help="delete the menu runs' frames and scratch roots")
    # for the checks: stand-ins for the programs that play, and other folders
    ap.add_argument("--play", default=PLAY_RUN, help=argparse.SUPPRESS)
    ap.add_argument("--winplay", default=WINPLAY_RUN, help=argparse.SUPPRESS)
    ap.add_argument("--out", help=argparse.SUPPRESS)
    ap.add_argument("--menus-out", help=argparse.SUPPRESS)
    ap.add_argument("--winplay-out", default=WINPLAY_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=PORT_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--src", default=GAME_SOURCE, help=argparse.SUPPRESS)
    return ap


def parse(summary, argv):
    args = parser(summary).parse_args(argv)
    args.menus_out = args.menus_out or (os.path.join(MENUS_OUT, "windows") if args.windows else MENUS_OUT)
    args.plays = not (args.dry_run or args.table_only)          # whether any game is started
    return args


def problem(args):
    """What does not go together in ARGS, in words, or None."""
    if args.windows and args.ready is None and args.plays and not (args.check or args.clean):
        return "--windows needs --ready SECONDS: the runner makes the steps itself, by the game's own screens"
    if args.pictures and args.ready is None:
        return "--pictures needs --ready SECONDS: each press waits for its screen's picture"
    if args.times and (args.ready is None or args.draw_frames):
        return "--times needs --ready SECONDS and every frame drawn (no --draw-frames)"
    if args.windows and (args.every_frame or args.play_arg):
        return "--windows takes no --every-frame or --play-arg (they are port/play's)"
    if args.slack is not None and not 0 < args.slack <= SLACK_MOST:
        return "--slack takes more than 0 and up to %d seconds" % SLACK_MOST
    if args.draw_frames is not None and draw_frames_env(args.draw_frames) is None:
        return ("--draw-frames takes one frame in N (1 to 1000) or a number of seconds with an s after it "
                "(up to %gs)" % DRAW_FRAMES_MOST)
    if args.ready is not None and not READY_LEAST <= args.ready <= READY_MOST:
        return "--ready takes %g to %g seconds" % (READY_LEAST, READY_MOST)
    if args.pace is not None and not PACE_LEAST <= args.pace <= 1:
        return "--pace takes %g to 1" % PACE_LEAST
    if args.spread and not args.parallel:
        return "--spread needs --parallel"
    if any(not TAG_RE.match(tag) for tag in listed(args.spread)):
        return "--spread takes link tags (letters, digits, '-', '_', '.')"
    return None


def listed(words):
    """The words of an option that takes several with commas between them."""
    return [word for word in (words or "").split(",") if word]
