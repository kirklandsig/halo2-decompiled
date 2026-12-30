"""port/checks/states_windows.py: the Windows program that states.py plays under Wine. The Windows linker cannot put a
function in front of a C++ one, so the program is linked once more from the objects of port/link.py's link, in which the
game's own functions get another name and those of host/states.cpp theirs.
"""

import collections
import os
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
for beside in (ROOT / "port", ROOT / "port" / "checks"):
    if str(beside) not in sys.path:
        sys.path.append(str(beside))
import run as checks  # noqa: E402
from linker.run_endings import TIME_STATUS  # noqa: E402
from winplay import wine  # noqa: E402
from winplay.paths import wine_path  # noqa: E402

LIBRARY = "ucrtbase"        # the C library DLL of today's Windows
START = "port/link/start.cpp"
OBJECTS_PER_CALL = 300      # of llvm-nm: the game has almost two thousand, and a command line has room for so many bytes only


# --------------------------------------------------------------- the program

def llvm(name):
    """One of LLVM's tools, of the same version as clang where there are several."""
    path = subprocess.run(["clang++", "-print-prog-name=" + name], capture_output=True, text=True).stdout.strip()
    found = shutil.which(path) or shutil.which(name)
    if not found:
        raise ValueError("--windows needs %s" % name)
    return found


def run_tool(cmd, **options):
    """Runs a command from the repository's root and returns what it wrote. Raises ValueError with that when it fails."""
    done = subprocess.run([str(w) for w in cmd], capture_output=True, text=True, cwd=ROOT, **options)
    if done.returncode:
        raise ValueError("%s ends with %d: %s" % (Path(str(cmd[0])).name, done.returncode, (done.stdout + done.stderr)[-800:]))
    return done.stdout


def in_front(objects, before, folder, names):
    """Puts our functions in front of the game's, as --wrap does for a Linux link: every call of a game's function in names
    from another object reaches the one that the object before has as __wrap_NAME, which knows the game's as __real_NAME.
    Returns {object: its changed copy in folder}. The object file that the parameter before names is changed in place. Raises
    ValueError for a name that no object has."""
    where = collections.defaultdict(list)
    for i in range(0, len(objects), OBJECTS_PER_CALL):
        some = objects[i:i + OBJECTS_PER_CALL]
        for line in run_tool([llvm("llvm-nm"), "-A", "--defined-only"] + some).splitlines():
            m = re.match(r"(.*?): ?\S+ [Tt] (\S+)$", line)
            if m and m.group(2) in names:
                where[m.group(1)].append(m.group(2))
    lacking = set(names) - {n for found in where.values() for n in found}
    if lacking:
        raise ValueError("no object of the Windows program has " + ", ".join(sorted(lacking)))
    swap = {}
    for obj, found in where.items():
        swap[obj] = str(folder / Path(obj).name)
        run_tool([llvm("llvm-objcopy")] + ["--redefine-sym=%s=__real_%s" % (n, n) for n in found] + [obj, swap[obj]])
    run_tool([llvm("llvm-objcopy")] + ["--redefine-sym=__wrap_%s=%s" % (n, n) for n in names] + [before])
    return swap


def program(tag, source, names, options, env=None, link_words=()):
    """Has port/link.py link the Windows program, links it once more with our source in it, and returns the new program's
    path; its map lies beside it. The file source takes the place of the port's start-up, and its functions stand in front of
    the game's functions in names. The second link uses the first one's objects and the commands in its log. options are
    port/link.py's own; link_words go to the linker of the second link besides."""
    folder = ROOT / "build" / "port" / tag / "windows"
    run_tool([sys.executable, ROOT / "port" / "link.py", "--compiler", "clang", "--tag", tag, "--reuse", "--port-opt", "3",
              *options, "--windows", "--windows-library", LIBRARY], env=env)
    out, image = folder / "states", folder / ("image-%s.exe" % LIBRARY)
    out.mkdir(exist_ok=True)
    # the start-up's compile once more, by its command in the log, with our source and into our object
    commands = [line[2:] for line in (folder / "link.log").read_text().splitlines() if line.startswith("$ ")]
    compiled = shlex.split(next(c for c in commands if " -c %s " % START in c))
    ours, at = str(out / "states.obj"), compiled.index("-o") + 1
    theirs, compiled[at], compiled[compiled.index(START)] = compiled[at], ours, source
    run_tool(compiled, env=env)
    # the link's list of objects, with ours in the place of the start-up's and the changed copies of the game's
    objects = [line.strip().strip('"') for line in open(image.with_suffix(".rsp")) if line.strip()]
    swap = dict(in_front(objects, ours, out, names), **{theirs: ours})
    (out / "image.rsp").write_text("".join('"%s"\n' % swap.get(o, o) for o in objects))
    # the link once more, by its command in the log, with that list and with a map and a program of its own
    changed = {"/MAP:": out / "image.map", "/OUT:": out / "image.exe", "@": out / "image.rsp"}
    linked = shlex.split(next(c for c in commands if "/OUT:%s" % image in c))
    run_tool([next((k + str(v) for k, v in changed.items() if w.startswith(k)), w) for w in linked] + list(link_words))
    return out / "image.exe"


# ------------------------------------------------------------------- the play

def settings(script, seconds, drives, data=None, xbe=None):
    """What the program is told of its folders, its script and its end, each path as it sees it."""
    got = {"HALO2_PORT_ROOT": drives / "root", "HALO2_PORT_DRIVE_Z": drives / "z", "HALO2_PORT_DRIVE_N": drives / "n",
           "HALO2_PORT_GAMEPAD_SCRIPT": script, "HALO2_PORT_DRIVE_D": data, "HALO2_PORT_XBE": xbe}
    return dict({name: wine_path(path) for name, path in got.items() if path}, HALO2_PORT_GAMEPADS="0",
                HALO2_PORT_WINDOWS_SECONDS=str(seconds), PORT_ONLINE_ADDRESS="off")


def environment(prefix, told, environ=os.environ):
    """What the program finds in its environment: Wine's settings and those of told. Of the settings of the port in environ
    only the number of drawing threads reaches it. A program with the race detector gets run.py's numbers (drawing_threads)."""
    env = dict(wine.wine_environment(prefix), **told)
    if checks.RACES_SETTING in told:
        return dict(env, **checks.drawing_threads(environ))
    return dict(env, **{name: environ[name] for name in checks.DRAWING_THREADS if environ.get(name)})


def play(image, folder, told, log):
    """The program under Wine, with no display and in port/winplay's own prefix, told these settings; its exit status.
    (port/winplay's runner goes by seconds, and these scripts by the screens.) The program ends itself, after the last
    level or at its time limit: nothing of Wine's is ever stopped from here. folder holds its drives and goes at the end."""
    prefix = wine.default_prefix()
    problem = wine.prefix_problem(prefix) or wine.ensure_prefix("wine", prefix, str(folder.parent / "prefix.log"))
    if problem:
        raise ValueError("--windows: " + problem)
    shutil.rmtree(folder, ignore_errors=True)
    for drive in ("root", "z", "n"):
        (folder / drive).mkdir(parents=True)
    try:
        return subprocess.run(["wine", str(image)], cwd=folder, env=environment(prefix, told), stdin=subprocess.DEVNULL,
                              stdout=log, stderr=subprocess.STDOUT, preexec_fn=wine.no_randomisation).returncode
    finally:
        shutil.rmtree(folder, ignore_errors=True)       # copies of the player's maps, and saves


def how_it_ended(status, came, asked, ends_itself):
    """What the status of play says of the program, in the form of run.py's function of this name. came: how many seconds it
    ran, asked: how many it had."""
    if status == TIME_STATUS:
        return checks.how_far(asked, asked), None
    at_its_end = ends_itself and status == 0
    return checks.how_far(came, asked), None if at_its_end else "the program ended with status %d" % status
