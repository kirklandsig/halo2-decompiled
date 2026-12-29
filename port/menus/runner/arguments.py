"""run.py's options, and what goes with what."""
import argparse
import os
import re

from runner import GAME_SOURCE, MENUS_OUT, PLAY_RUN, PORT_OUT, WINPLAY_OUT, WINPLAY_RUN
from runner.pictures_drawn import DRAW_FRAMES_MOST, draw_frames_env
from runner.ready import READY_LEAST, READY_MOST
from runner.script_copies import PACE_LEAST
from runner.scripts import PREFERENCES

TAG_RE = re.compile(r"^[A-Za-z0-9_.-]+$")


def parser(summary):
    ap = argparse.ArgumentParser(description=summary)
    ap.add_argument("scripts", nargs="*", help="script names in port/menus/scripts (default: every one)")
    ap.add_argument("--seconds", type=float, help="each run's time limit when its script gives none (300)")
    ap.add_argument("--tag", help="link.py's tag when the script gives none (menus)")
    ap.add_argument("--every", type=float, help="keep the newest frame every SECONDS (3)")
    ap.add_argument("--data", help="the disc's image or the folder that has maps (default: port/play/run.py's, "
                                   "$HALO2_PORT_DRIVE_D)")
    ap.add_argument("--look", action="store_true", help="keep each run's frames with PNG copies to look at")
    ap.add_argument("--play-arg", action="append", default=[], help="any other port/play/run.py option")
    ap.add_argument("--no-guard", action="store_true", help="no guard (it stops a run when a campaign screen opens)")
    ap.add_argument("--pace", type=float, help="play copies of the scripts (under build/menus/scripts/) with every "
                    "wait times FACTOR (%g to 1), for a game that keeps its own pace: with --draw-frames (README)"
                    % PACE_LEAST)
    ap.add_argument("--ready", type=float, metavar="SECONDS", help="Wait up to SECONDS (%g to %g) for the screen and "
                    "row named in each press's comment. Pause the clock shared by all copies of the game during the "
                    "wait. Send the press as a tap. End the run after the group's last step. Use this on a busy "
                    "machine where presses come too early (README)." % (READY_LEAST, READY_MOST))
    ap.add_argument("--draw-frames", metavar="N|SECONDSs", help="have the graphics device draw one frame in N, or one "
                    "every so many seconds (1s): the game plays every frame, and a loaded machine keeps its pace")
    ap.add_argument("--times", action="store_true", help="count the frames from each press to its finished screen, and "
                    "say what they and their processor time went on (needs --ready)")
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
    ap.add_argument("--relink", action="store_true", help="with --windows: link the image again, from the files as "
                    "they are now, and end (a Linux run always does; a Windows run takes the image that is there)")
    ap.add_argument("--film-decoder", metavar="FOLDER", help="with --windows: copy the films' decoder "
                    "from FOLDER (port/library/film_decoder_build.sh makes one) to the program if it is not there; the "
                    "program shows no films unless it finds one beside itself or in the Windows system folder")
    ap.add_argument("--tags", metavar="TAG[,TAG...]", help="the link tag of each script in the order given, in place "
                    "of its own (port/menus/suite.py's places)")
    ap.add_argument("--caches", metavar="NAME[,NAME...]", help="the kept cache of each script in the order given, in "
                    "place of its own; a script that keeps none has none")
    ap.add_argument("--pictures", metavar="FOLDER", help="keep one picture for each press, of the screen it found or of the "
                    "level (0x0), in FOLDER, as PATH-LINE-SCREEN.bmp (delete them by hand; port/menus/pictures.py "
                    "compares two folders)")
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
    args.plays = not (args.dry_run or args.table_only)          # whether to play the paths (--check and --clean end before that)
    return args


def problem(args):
    """What does not go together in ARGS, in words, or None."""
    if args.windows and args.ready is None and args.plays and not (args.check or args.clean):
        return "--windows needs --ready SECONDS: the runner makes the steps itself, by the game's own screens"
    if args.pictures and args.ready is None:
        return "--pictures needs --ready SECONDS: each press waits for its screen's picture"
    if args.times and (args.ready is None or args.draw_frames):
        return "--times needs --ready SECONDS and every frame drawn (no --draw-frames)"
    if args.windows and args.play_arg:
        return "--windows takes no --play-arg (it is port/play's)"
    if args.film_decoder and not args.windows:
        return "--film-decoder goes with --windows: on Linux the program finds the films' decoder by itself"
    if args.draw_frames is not None and draw_frames_env(args.draw_frames) is None:
        return ("--draw-frames takes one frame in N (1 to 1000) or a number of seconds with an s after it "
                "(up to %gs)" % DRAW_FRAMES_MOST)
    if args.ready is not None and not READY_LEAST <= args.ready <= READY_MOST:
        return "--ready takes %g to %g seconds" % (READY_LEAST, READY_MOST)
    if args.pace is not None and not PACE_LEAST <= args.pace <= 1:
        return "--pace takes %g to 1" % PACE_LEAST
    return None


def listed(words):
    """The words of an option that takes several with commas between them."""
    return [word for word in (words or "").split(",") if word]
