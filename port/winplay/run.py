#!/usr/bin/env python3
"""port/winplay/run.py: play the whole game's Windows image under Wine.

Build or reuse a Windows image. By default Wine runs it without a window or sound. The gamepad can follow a script
or respond to values the harness reads from the running game's memory.

By default, build/winplay/NAME/report.txt records elapsed time, gamepad steps and where the run stopped,
with frames and file opens when requested. port/link.py builds the image.

    python3 port/winplay/run.py --script campaign --seconds 420 --every 10 --name first
    python3 port/winplay/run.py --library both --script campaign --seconds 420 --every 10
    python3 port/winplay/run.py --no-data --seconds 20        # leave the game data off drive d
    python3 port/winplay/run.py --script campaign --dry-run   # the commands and settings, no run
    python3 port/winplay/run.py --compare first other         # compare frame numbers and pictures in two reports
    python3 port/winplay/run.py --clean                       # delete kept frames, scratch folders and kept saves
    python3 port/winplay/run.py --delete-prefix               # delete the harness's Wine prefix

Use --out to choose the output directory. Reports identify maps by letter rather than file name.
Run from any directory with Python 3 and its standard library."""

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
    """Prints how far two runs got and compares their kept frames by number and picture.
    Each run can be a name under OUT, a run directory or a report.json."""
    names = [os.path.basename(os.path.dirname(os.path.abspath(n))) if os.path.isfile(n) else n for n in runs]
    if names[0] == names[1]:
        names = ["%s (first)" % names[0], "%s (second)" % names[1]]
    print(compare_text(load_report(runs[0], out), load_report(runs[1], out), *names, reached_line), end="")


def play_all(args):
    """Run the game or rebuild a finished report for each requested C library. Compare two reports when available.
    A dry run only prints the commands and settings. --report-only takes precedence over --dry-run."""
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
        print("run.py: %d folders of kept frames, kept saves and scratch files deleted" % clean(args.out))
    elif args.delete_prefix:
        forget_prefix(args.prefix)
    elif args.compare:
        compare(args.compare, args.out)
    else:
        play_all(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())
