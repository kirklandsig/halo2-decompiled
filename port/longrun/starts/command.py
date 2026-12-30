"""The command line of the scripts that start the game themselves (evening.py, trouble.py and keys.py): their options, what a start
needs, and the cases, some at a time."""

import argparse
import concurrent.futures
import ctypes
import os
import pathlib
import shutil

from person import reading
from rules.troubles import crashes, judge_close
from starts import stand_ins
from starts.linux import Run
from starts.wine import UnderWine, own_prefix, windows_symbols

OUT = pathlib.Path(__file__).resolve().parents[3] / "build" / "port" / "longrun" / "starts"
PR_SET_CHILD_SUBREAPER = 36             # sys/prctl.h


def arguments(doc, cases, add_options):
    """Read the command line of one of these scripts and return its options.
    All of them share the options below. ADD_OPTIONS is a function that gets the parser and adds the script's own, or None.
    The script ends with a message if something that a start needs is missing. args.windows tells whether the image is a
    Windows program. With --list nothing is checked and args.windows is not set."""
    parser = argparse.ArgumentParser(description=doc.split("\n\n")[0])
    parser.add_argument("--list", action="store_true", help="the cases and their places; run nothing")
    parser.add_argument("--image", type=pathlib.Path, help="the linked game (image-run.elf of a port/link.py tag, or its "
                        "windows/image-ucrtbase.exe, which runs under Wine)")
    parser.add_argument("--wine-prefix", type=pathlib.Path, help="the Windows program: a Wine folder that has been started before (its "
                        "registry is copied for each case and its drive C: linked; nothing is written to it but there)")
    parser.add_argument("--data", help="the folder that holds the maps folder")
    parser.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE", ""), help="the player's executable, read in place")
    parser.add_argument("--out", type=pathlib.Path, default=OUT)
    parser.add_argument("--only", nargs="+", metavar="NAME", choices=cases, help="these cases alone")
    parser.add_argument("--jobs", type=int, default=2, help="copies of the game at a time (default 2)")
    parser.add_argument("--graphics", choices=("vulkan", "software"), default="vulkan", help="what draws: the Vulkan driver (default), "
                        "or the port's own drawing, with which no driver takes memory")
    parser.add_argument("--pictures", action="store_true", help="keep pictures of some places (the player's data: look, then delete)")
    parser.add_argument("--keep", action="store_true", help="keep the runs' drives")
    if add_options:
        add_options(parser)
    args = parser.parse_args()
    if args.list:
        return args
    if not args.image or not args.image.exists() or not args.data or not os.path.isdir(os.path.join(args.data, "maps")):
        parser.error("needs --image and --data, the folder with the player's own maps folder")
    args.image, args.out = args.image.resolve(), args.out.resolve()
    args.windows = args.image.suffix == ".exe"
    if args.windows:
        if not args.wine_prefix or not (args.wine_prefix / "system.reg").exists():
            parser.error("the Windows program needs --wine-prefix, a Wine folder that has been started before")
        args.wine_prefix = args.wine_prefix.resolve()
    return args


def prepare(args, names):
    """Build the stand-ins, and read the addresses of the game's records NAMES from the image into args.symbols.
    The stand-ins are libraries that take the place of a sound card, a clock and gamepads (stand_ins.py)."""
    args.out.mkdir(parents=True, exist_ok=True)
    stand_ins.build(args.out)
    if args.windows:
        stand_ins.build_windows(args.out)
        args.symbols = windows_symbols(args.image, names)
        # (what Wine leaves without a parent comes to this process, which may then read it)
        ctypes.CDLL(None).prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0)
    else:
        args.symbols = reading.symbols(args.image, names)


def main(doc, cases, case, names, places=None, add_options=None, usual=None):
    """Run a script's cases, some at a time, and return its exit status: 1 if one of them has a fault. CASE(args, name) makes the Case
    of a name. NAMES: the game's records that its player reads. PLACES: {name: its places}, for --list. ADD_OPTIONS: as arguments
    takes it. USUAL: the cases to run when --only names none, if not all."""
    args = arguments(doc, cases, add_options)
    if args.list:
        for name in cases:
            print("%-16s %s" % (name, ", ".join((places or {}).get(name, ()))))
        return 0
    prepare(args, tuple(dict.fromkeys(names)))
    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        faults = list(pool.map(lambda name: case(args, name).run(), args.only or usual or cases))
    print("%d cases, %d faults" % (len(faults), sum(faults)))
    return 1 if sum(faults) else 0


class Case:
    """The starts of one case, one after another on the same drives.
    A subclass supplies play(). It makes each start with start() and hands it to tell_all()."""

    def __init__(self, args, name):
        self.args, self.name, self.top = args, name, args.out / name
        self.drives, self.faults = self.top / "drives", 0

    def run(self):
        """Play all the starts of the case and return how many faults it has.
        The drives that an earlier run left are deleted first, and the case's own at the end unless --keep is given."""
        self.empty()
        if self.args.windows:
            own_prefix(self.args.wine_prefix, self.top / "prefix")
        self.play()
        if not self.args.keep:
            self.empty()
        return self.faults

    def run_class(self):
        """The class whose object starts the game once: Run or UnderWine."""
        return UnderWine if self.args.windows else Run

    def start(self, person, steps, seconds, folder="run"):
        """Start the game once, play it to its end and return the run, a Run or an UnderWine.
        PERSON, STEPS and SECONDS are as Run takes them. FOLDER: where it writes, in the case's own folder.
        The run gets left_after, the seconds from the window's close to the end, and ended_with, the status (Run.go)."""
        run = self.run_class()(self.args, self.name, person, steps, self.top / folder.replace(" ", "-"), self.drives, seconds)
        run.left_after, run.ended_with = run.go()
        return run

    @staticmethod
    def judge_end(run, place):
        """Add to run.faults what was wrong with the end of a start whose window was to be closed at PLACE.
        At a place of LEVEL (rules/places.py) the program must leave the campaign level before it ends. At any other, and
        with "", it must end without leaving one.
        A window that was never closed is a fault too. So are the crashes that the program's lines tell of."""
        if run.closed_at:
            run.faults += judge_close(place, run.left_after, run.ended_with, run.lines(), run.usual_end)
        else:
            run.faults += ["it did not come to the close"] + crashes(run.lines())

    def tell(self, line):
        print("%s: %s" % (self.name, line), flush=True)

    def tell_all(self, run, before=""):
        """Print what a start has to say and its faults, each line with BEFORE, and count the faults for run()."""
        for line in run.told + ["FAULT " + fault for fault in run.faults]:
            self.tell(before + line)
        self.faults += len(run.faults)

    def empty(self):
        """The drives deleted, also where the case closed a folder of theirs."""
        for path in self.drives.rglob("*") if self.drives.is_dir() else ():
            if path.is_dir() and not path.is_symlink():
                os.chmod(path, 0o755)
        shutil.rmtree(self.drives, ignore_errors=True)
