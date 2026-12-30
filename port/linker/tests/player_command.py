"""Check port/window/demo.py, the player's one command, without building the game.

check_player_levels covers the optimization that it asks the link for, by dry runs. check_player_command covers the folders
that it refuses and its first words of a line on the game's data. Such a line begins with "port link: game data: " and tells
the player what is wrong with their copy of the game's files.

port/link/link_test.py runs both. Case in case.py passes the arguments by the names of the parameters. link finds a name in
any module of port/linker, out is the test's folder and compiler is "clang" or "gcc". A check returns its number of
failures."""

import concurrent.futures
import os
import re
import shutil
import subprocess
import sys

import test_settings

from linker.common import load_file

from .case import ROOT, fresh, verdict


DEMO = "port/window/demo.py"          # the player's one command


def demo_refusals(demo, path, folder, env):
    """Check which folders demo.py takes after --data, and the reason it gives for each one it refuses.
    demo is the loaded module and path is its file. The caller must have made folder/data/maps.
    One of the folders it must take has its maps folder named in capitals. Return a list of what is wrong."""
    wrong = []
    for name in ("bare", "disc", "shut", "capitals/MAPS"):
        (folder / name).mkdir(parents=True)
    (folder / "disc" / "a.map").write_text("")
    (folder / "file").write_text("")
    (folder / "shut").chmod(0)
    must = "must name your disc image, or the folder that holds the game's maps folder"
    cases = [(None, must), ("", must), (folder / "data", None), (folder / "capitals", None),
             (folder / "nowhere", "there is no folder"), (folder / "file", "is not an image of a console's disc"),
             (folder / "bare", "there is no maps folder in"), (folder / "data" / "maps", "is the maps folder itself"),
             (folder / "disc", "is the maps folder itself"),
             ('"%s"' % (folder / "data"), "has a quotation mark or a space")]
    if os.getuid():
        cases.append((folder / "shut", "may not be opened"))
    for data, wanted in cases:
        said = demo.data_refused(None if data is None else str(data))
        if (said is None) != (wanted is None) or wanted and wanted not in said:
            wrong.append("demo.py on %s: %r" % (data, said))
    (folder / "shut").chmod(0o755)
    for data, status, wanted in ((folder / "capitals", 0, ""), (folder / "disc", 2, "is the maps folder itself")):
        q = subprocess.run([sys.executable, str(path), "--dry-run", "--driver", "dummy", "--data", str(data)],
                           capture_output=True, text=True, env=env)
        if q.returncode != status or wanted not in q.stderr:
            wrong.append("demo.py --data %s: exit %d, %r" % (data, q.returncode, q.stderr[-200:]))
    return wrong


def levels_asked(line):
    """The last --game-opt and --port-opt of a command line, each None where it has none."""
    found = [re.findall(r" %s[ =](\S+)" % option, line) for option in ("--game-opt", "--port-opt")]
    return tuple(levels[-1] if levels else None for levels in found)


def check_player_levels(out):
    """Check that demo.py asks the link for the optimized build, and for the plain one with --unoptimized.
    This holds for a run here and for the folder that --windows-folder makes for a Windows PC. A --game-opt or --port-opt
    given after -- counts instead. The dry runs must not make the folder.
    Each expected pair has the level of --game-opt and then that of --port-opt, None where the option is not given. 2 and 3
    are the levels of OPTIMIZED in demo.py."""
    folder, faults = fresh(out / "player-levels"), []
    (folder / "data" / "maps").mkdir(parents=True)
    starts = (["--data", str(folder / "data"), "--driver", "dummy", "--graphics", "software"],
              ["--windows-folder", str(folder / "made")])
    asked = [(start, words, levels) for start in starts
             for words, levels in (([], ("2", "3")), (["--unoptimized"], (None, None)), (["--", "--game-opt", "1"], ("1", "3")),
                                   (["--unoptimized", "--", "--port-opt=2"], (None, "2")))]

    def dry_run(case):
        start, words, _ = case
        return subprocess.run([sys.executable, "-B", DEMO, "--dry-run"] + start + words, capture_output=True, text=True,
                              env=test_settings.fresh(), cwd=str(ROOT), timeout=120)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        answers = list(pool.map(dry_run, asked))
    for (start, words, levels), q in zip(asked, answers):
        line = next((x for x in q.stdout.splitlines() if x.startswith("  command: ")), "")
        if q.returncode or not line or levels_asked(line) != levels or ("--windows " in line) != (start is starts[1]):
            faults.append("%s: exit %s, levels %s, not %s (%s)" % (" ".join(start[:1] + words), q.returncode, levels_asked(line),
                                                                  levels, q.stderr[-200:]))
    if (folder / "made").exists():
        faults.append("the dry run made the folder")
    shutil.rmtree(folder)
    return verdict("player levels", faults, "%s and its folder for a Windows PC ask for the optimized build, --unoptimized for the "
                   "plain one, an option after -- counts" % DEMO)


def check_player_command(link, out, compiler):
    """Check that demo.py, link.py and the program begin a line on the game's data with the same words, and that demo.py
    refuses a folder that is no copy of the data (demo_refusals).
    The words are DATA_LINE in port/window/demo_run.py, DATA_LINE_START in port/linker/streams.py and PREFIX in
    port/link/data_looks.h."""
    folder, demo = fresh(out / "player"), load_file(ROOT / DEMO, "port_link_test_demo")
    import demo_run     # (demo.py has put its own folder on the path)
    (folder / "data" / "maps").mkdir(parents=True)
    words, faults = link.DATA_LINE_START.decode("ascii"), []
    # Compare the complete prefix after the compiler joins its parts.
    program = folder / "prefix"
    source = '#include "port/link/data_looks.h"\nint main(void) { fputs(PREFIX, stdout); }\n'
    subprocess.run([compiler, "-x", "c", "-", "-o", program], cwd=ROOT, input=source, text=True, check=True)
    if demo_run.DATA_LINE != words or subprocess.check_output([program]) != link.DATA_LINE_START:
        faults.append("the words of a line on the game's data differ")
    faults += demo_refusals(demo, ROOT / DEMO, folder, test_settings.fresh())
    shutil.rmtree(folder, ignore_errors=True)
    return verdict("player", faults, "the three places that name a line on the game's data agree; demo.py refuses a folder that "
                   "is none, a file, shut, the maps folder itself or without one, each with its reason, and takes MAPS")
