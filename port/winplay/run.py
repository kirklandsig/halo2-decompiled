#!/usr/bin/env python3
"""port/winplay/run.py: play the whole game's Windows image under Wine.

Builds the Windows image with port/link.py, or takes one that is there, and runs it under Wine with a scripted gamepad, no
window and no sound. What the run reached goes to build/winplay/NAME/report.txt: the frames and seconds, the gamepad's steps,
the files the game opened, and where it stopped. The harness can also play: it reads the going game's memory from outside and
steers the gamepad by it, through the first level and the later ones.

    python3 port/winplay/run.py --script campaign --seconds 420 --every 10 --name first
    python3 port/winplay/run.py --library both --script campaign --seconds 420 --every 10
    python3 port/winplay/run.py --no-data --seconds 20        # start-up and the frame loop only
    python3 port/winplay/run.py --script campaign --dry-run   # the commands and settings, no run
    python3 port/winplay/run.py --compare first other         # two runs' kept frames side by side
    python3 port/winplay/run.py --clean                       # delete every kept frame and scratch folder
    python3 port/winplay/run.py --delete-prefix               # delete the harness's Wine prefix

README.md says how it works and has every option. Everything a run writes goes under build/, which git ignores, and a report
names no map file: each is map A, map B and so on. Python 3, standard library only, run from anywhere."""

import os
import sys

PORT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if PORT not in sys.path:
    sys.path.append(PORT)       # (the modules beside this file are the package winplay)

from winplay import options  # noqa: E402
from winplay.drives import clean  # noqa: E402
from winplay.dry_run import dry_run_text  # noqa: E402
from winplay.paths import ROOT, load_play, refuse  # noqa: E402
from winplay.frame_compare import compare_text  # noqa: E402
from winplay.report import load_report, reached_line, report_again  # noqa: E402
from winplay.session import Run  # noqa: E402
from winplay.wine import delete_prefix  # noqa: E402
from winplay.image import LIBRARIES  # noqa: E402


def forget_prefix(prefix):
    done, what = delete_prefix(prefix)
    if not done:
        refuse("the prefix is kept: %s" % what)
    print("run.py: the Wine prefix is deleted (%.0f MB)" % what if what else "run.py: no Wine prefix to delete")


def compare(runs, out):
    """Two runs' kept frames side by side; a run is a name or its report.json."""
    names = [os.path.basename(os.path.dirname(os.path.abspath(n))) if os.path.isfile(n) else n for n in runs]
    if names[0] == names[1]:
        names = ["%s (first)" % names[0], "%s (second)" % names[1]]
    print(compare_text(load_report(runs[0], out), load_report(runs[1], out), *names, reached_line), end="")


def play_all(args):
    """A run, or a finished run's report, for each C library asked for; two are compared."""
    play = load_play(args.play)
    script, steps = options.check(args, play)
    libraries = LIBRARIES if args.library == "both" else (args.library,)
    reports = []
    for library in libraries:
        name = "%s-%s" % (args.name, library) if len(libraries) > 1 else args.name
        if args.report_only:
            reports.append((name, report_again(args, play, library, name, args.tag)))
            continue
        run = Run(args, play, library, name, script, steps)
        if args.dry_run:
            print(dry_run_text(run))
        else:
            reports.append((name, run.go()))
    if len(reports) == 2:
        (first, one), (second, other) = reports
        text = compare_text(one, other, first, second, reached_line)
        path = os.path.join(args.out, first, "compare.txt")
        with open(path, "w") as f:
            f.write(text)
        print("%srun.py: comparison in %s" % (text, os.path.relpath(path, ROOT)))


def main(argv=None):
    args = options.parser(__doc__.split("\n\n")[0]).parse_args(argv)
    if args.clean:
        print("run.py: %d frame folders and scratch folders deleted" % clean(args.out))
    elif args.delete_prefix:
        forget_prefix(args.prefix)
    elif args.compare:
        compare(args.compare, args.out)
    else:
        play_all(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())
