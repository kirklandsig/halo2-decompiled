"""port/menus/saves.py checks which saves survive a run or an interruption.

Start with saves_in to see how one folder is judged. Then read verdict to
see which saves must survive an action. steps_table uses snapshots from
the disk log. watched_table uses changes that watch sees while the game runs.

The port keeps each of the player's saves (a profile, a variant of a game) in
a folder of its own on the saves' drive: a file with the save's name, which
makes the folder a save, and the game's file. This script checks for a
signature at the end of the file over all preceding bytes. The game checks
the signature after the expected data and ignores any bytes after it.

  saves.py judge FOLDER...       the saves in each folder (a script's kept
                                 saves, build/menus/saves/NAME)
  saves.py library [FILE]        builds disk_test_library.c for a run of the
                                 Linux program (build/menus/disk.so) and says
                                 how to use it
  saves.py steps KEEP LOG        show what survives a stop before each logged
                                 disk operation. With --start PROGRAM, run
                                 PROGRAM on a copy of each snapshot first.
                                 A program that lists saves through the port
                                 lets the runtime recover interrupted saves.
  saves.py watch FOLDER PID      poll FOLDER for changes until PID ends.
                                 Use the Linux PID of the Windows program
                                 under Wine, where the disk library cannot run.
  saves.py many FROM TO COUNT    make COUNT numbered copies in TO of the first
                                 whole save in FROM
  saves.py harm FROM TO KIND     copy FROM to TO and damage the save in the
                                 last folder by name (see HARMS). The twin
                                 operation makes an intact copy instead.

It never prints a save's name. The same name always gets the same letter
within a run. The judge command returns 1 if any save folder lacks a name
or has no signed file. A signed campaign file can mask a damaged or missing
profile. The steps and watch commands return 1 if stopping the game at
any observed step or state would lose a save.
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from collections import namedtuple

if __package__:
    from .runner.processes import STATE, process_fields
else:
    from runner.processes import STATE, process_fields

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
LIBRARY = os.path.join(HERE, "disk_test_library.c")
BUILT = os.path.join(ROOT, "build", "menus", "disk.so")
NAME_FILE = "savename.port"
# The runtime writes a save's file beside the old one (port/runtime/docs/saves.md,
# "Saved games"). This script ignores NAME.port-new-NUMBER and takes NAME.port-whole
# before NAME. The runtime can recover a signed numbered file and keep a newer signed NAME.
COPIES = re.compile(r"\.new$|\.port-new(-[0-9a-f]+)?$", re.I)
WHOLE = ".port-whole"
# During a rename, savename.old-N holds the old name until the save in folder N is whole.
# N is zero for a deletion.
OLD_NAME = re.compile(r"savename\.old-([0-9a-f]{8})$", re.I)
# the runtime's signature (port/runtime/save_signatures.c), SIGNATURE_SIZE bytes long: SHA-1 over its own prefix,
# a byte that is 0 for a save the player may take along, and the file's bytes
SIGNATURE_PREFIX = b"port save signature\0\0"
SIGNATURE_SIZE = 20
# steps with no more than this between them belong to one action of the player
# (presses come further apart, and the game asks for its steps one after the
# other)
ACTION_MS = 1000
HARMS = {"cut": "its file ends in the middle", "empty": "its file has no bytes", "zero": "its file is all zeros",
         "bit": "one bit of its file is changed", "gone": "it has no file", "unnamed": "it has no name",
         "twin": "a whole copy of it stands beside it, in the next free folder"}


def signature(contents):
    """Compute the runtime's signature over the save bytes preceding it."""
    return hashlib.sha1(SIGNATURE_PREFIX + contents).digest()


def signed(data):
    """True when DATA, a save's file, ends in the signature of the rest."""
    return len(data) > SIGNATURE_SIZE and signature(data[:-SIGNATURE_SIZE]) == data[-SIGNATURE_SIZE:]


def sign(data):
    """DATA with the signature it needs in place of its own."""
    contents = data[:-SIGNATURE_SIZE]
    return contents + signature(contents)


def read(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return None


def drive_of(folder):
    """The folder that holds the saves: FOLDER's u, or FOLDER itself."""
    inner = os.path.join(folder, "u")
    return inner if os.path.isdir(inner) else folder


def files_of(at):
    """List the save's data files in AT, ignoring temporary copies.
    List each NAME.port-whole first and omit the NAME it replaces."""
    names = [n for n in sorted(os.listdir(at)) if not n.startswith("savename.") and not COPIES.search(n)]
    waiting = [n for n in names if n.endswith(WHOLE)]
    return waiting + [n for n in names if n not in waiting and n + WHOLE not in waiting]


def saves_in(folder):
    """Map each save folder to (state, name hash, contents hash).
    The state is "whole", "damaged", "no file" or "no name". A missing name
    or the absence of a signed file leaves the corresponding hash as None.

    Count a name set aside during a rename until the replacement is whole.
    The runtime restores that name on startup if the rename is incomplete.
    A name set aside for deletion never counts."""
    drive, found, away = drive_of(folder), {}, {}
    for entry in sorted(os.listdir(drive)):
        at = os.path.join(drive, entry)
        if not os.path.isdir(at):
            continue
        name = read(os.path.join(at, NAME_FILE))
        if not name:
            for n in os.listdir(at):
                other = OLD_NAME.match(n)
                if other and int(other.group(1), 16):
                    name, away[entry] = read(os.path.join(at, n)), other.group(1).upper()
        files = [read(os.path.join(at, n)) for n in files_of(at)]
        good = [d for d in files if d and signed(d)]
        if not name:
            state = "no name"
        elif not files:
            state = "no file"
        else:
            state = "whole" if good else "damaged"
        found[entry] = (state, hashlib.sha1(name).hexdigest()[:12] if name else None,
                        hashlib.sha1(good[0]).hexdigest()[:12] if good else None)
    for entry, other in away.items():
        if found.get(other, ("",))[0] == "whole" and found[entry][0] != "no name":
            found[entry] = ("no name", None, found[entry][2])
    return found


class Letters(object):
    """A letter for each name, in the order they are met."""

    def __init__(self):
        self.known = {}

    def __call__(self, name):
        if name is None:
            return "?"
        n = self.known.setdefault(name, len(self.known))
        return chr(65 + n % 26) + (str(n // 26 + 1) if n >= 26 else "")


def judged(found, letter):
    """One line for the saves FOUND in a folder."""
    if len(found) > 12:
        states = [s for s, _, _ in found.values()]
        return "%d saves: %s" % (len(found), ", ".join("%d %s" % (states.count(s), s) for s in sorted(set(states))))
    return ", ".join("%s %s" % (letter(n), s) for s, n, _ in found.values()) or "no save"


def whole(found):
    """Return the set of (name hash, contents hash) pairs for whole saves, regardless of folder."""
    return set((n, c) for s, n, c in found.values() if s == "whole")


def actions(records, time_ms):
    """Group consecutive records into player actions, splitting at gaps longer than ACTION_MS."""
    groups, previous = [], None
    for record in records:
        now = time_ms(record)
        if previous is None or now - previous > ACTION_MS:
            groups.append([])
        groups[-1].append(record)
        previous = now
    return groups


def verdict(before, now, after):
    """Describe any loss if the game stops at NOW, or return an empty string.
    Saves common to BEFORE and AFTER must survive throughout the action.
    During a replacement, at least one old or new save must survive too."""
    lost = len((before & after) - now)
    if lost:
        return "%d other save%s lost" % (lost, "" if lost == 1 else "s")
    old, new = before - after, after - before
    if old and new and not (now & (old | new)):
        return "neither the old nor the new one"
    return ""


DiskStep = namedtuple("DiskStep", "number operation place size answer time_ms")


def read_log(path):
    """Return the steps in the disk library's log at PATH, a tuple for each line: (step number, operation, path within
    the folder, size, "0" or the error's words, time in milliseconds)."""
    steps = []
    with open(path) as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            steps.append(DiskStep(int(p[0]), p[1], p[2], int(p[3]), p[4], int(p[5])))
    return steps


def saves_after_start(folder, program):
    """The saves in FOLDER once PROGRAM has finished on a copy of them."""
    with tempfile.TemporaryDirectory() as d:
        drive = os.path.join(d, "u")
        shutil.copytree(drive_of(folder), drive)
        subprocess.run([program],
                       env=dict(os.environ, HALO2_PORT_DRIVE_U=drive, HALO2_PORT_ROOT=os.path.join(d, "root")),
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, timeout=60)
        return saves_in(drive)


def part_touched(place):
    """Identify the part of a save touched at FOLDER/FILE or u/FOLDER/FILE.
    The u/ prefix appears when the disk library's root is the parent of the saves drive.
    A folder operation omits the final /FILE."""
    if place.endswith(NAME_FILE):
        return "the name"
    if place.startswith("u/"):
        place = place[2:]
    return "the file" if "/" in place else "the folder"


def steps_table(keep, log, end=None, start=None):
    """Return the report lines and the number of steps where a stop would lose a save.
    KEEP holds a snapshot before each step in LOG. The next action's first
    snapshot shows how the previous action ended. For the last action use
    END, or the snapshot before the last step if END is absent.
    If given, run START on a copy of each snapshot before judging it."""
    steps, letter, lines, lost = read_log(log), Letters(), [], 0
    look = (lambda folder: saves_after_start(folder, start)) if start else saves_in
    states = {step.number: look(os.path.join(keep, "%04d" % step.number)) for step in steps}
    if end:
        last = saves_in(end)
    else:
        last = states[steps[-1].number] if steps else {}
    groups = actions(steps, lambda step: step.time_ms)
    for i, group in enumerate(groups):
        before = states[group[0].number]
        after = states[groups[i + 1][0].number] if i + 1 < len(groups) else last
        whole_before, whole_after = whole(before), whole(after)
        kinds = (len(whole_after - whole_before), len(whole_before - whole_after))
        lines.append("action %d: %s; %d steps in %d ms; before: %s; after: %s" % (
            i + 1, {(1, 0): "a save made", (0, 1): "a save deleted", (1, 1): "a save changed or renamed",
                    (0, 0): "no whole save changed"}.get(kinds, "%d made, %d gone" % kinds),
            len(group), group[-1].time_ms - group[0].time_ms, judged(before, letter), judged(after, letter)))
        for number, what, place, size, answer, _ in group:
            now = states[number]
            said = verdict(whole_before, whole(now), whole_after)
            lost += bool(said)
            part = part_touched(place)
            lines.append("  before step %-4d %-13s %-10s %6s %-24s %s%s" % (
                number, what, part, size or "", "" if answer == "0" else "(%s)" % answer, judged(now, letter),
                "   LOST: " + said if said else ""))
    lines.append("%d steps in %d actions; a program ended before %d of them would lose a save" % (
        len(steps), len(groups), lost))
    return lines, lost


def watch(folder, going, look=None, pause=0.0002):
    """Watches the saves in FOLDER and checks GOING() after every 256 samples to decide whether to continue.
    Returns the first state and each change as (monotonic milliseconds, state).
    Samples LOOK() every PAUSE seconds, using saves_in(FOLDER) by default."""
    look = look or (lambda: saves_in(folder))
    seen, turn = [], 0
    while True:
        try:
            now = look()
        except OSError:         # (a folder that went as it was read: the next look tells)
            now = None
        if now is not None and (not seen or seen[-1][1] != now):
            seen.append((int(time.monotonic() * 1000), now))
        turn += 1
        if turn % 256 == 0 and not going():
            return seen
        time.sleep(pause)


def watched_table(seen):
    """watch()'s states in words, and how many of them have lost a save."""
    letter, lines, lost = Letters(), [], 0
    groups = actions(seen, lambda sample: sample[0])
    before = {}
    for i, group in enumerate(groups):
        after = group[-1][1]
        whole_before, whole_after = whole(before), whole(after)
        lines.append("action %d: %d states in %d ms; before: %s; after: %s" % (
            i + 1, len(group), group[-1][0] - group[0][0], judged(before, letter), judged(after, letter)))
        for n, (ms, now) in enumerate(group):
            said = verdict(whole_before, whole(now), whole_after)
            lost += bool(said)
            until = group[n + 1][0] - ms if n + 1 < len(group) else 0
            lines.append("  %-24s %s%s" % ("for %d ms" % until if until else "", judged(now, letter),
                                           "   LOST: " + said if said else ""))
        before = after
    lines.append("%d states in %d actions; a program ended in %d of them would lose a save" %
                 (len(seen), len(groups), lost))
    return lines, lost


def running(pid):
    """Return True while PID has a readable process record and is not a zombie (Z) awaiting its parent.
    The save watch keeps polling in the dead state (X), where the runner's alive() returns False."""
    fields = process_fields(pid)
    return fields is not None and fields[STATE] != "Z"


def split_name(text):
    """A guess at the two parts of a save's name on the drive: the kind's
    words and the name the player sees, split at the first punctuation or space."""
    at = next((i for i, c in enumerate(text) if not c.isalnum()), 0)
    while at < len(text) and not text[at].isalnum():
        at += 1
    return text[:at], text[at:]


def many(source, target, count):
    """TARGET with COUNT copies of SOURCE's first whole save, named by number."""
    found = [e for e, s in saves_in(source).items() if s[0] == "whole"]
    if not found:
        raise SystemExit("menus/saves.py: no whole save to copy")
    first = os.path.join(drive_of(source), found[0])
    kind, shown = split_name(read(os.path.join(first, NAME_FILE)).decode("utf-16le").rstrip("\0"))
    files = dict((n, read(os.path.join(first, n))) for n in os.listdir(first) if n != NAME_FILE)
    for i in range(1, count + 1):
        own = "M%05d" % i
        at = os.path.join(target, "u", "%08X" % i)
        os.makedirs(at)
        with open(os.path.join(at, NAME_FILE), "wb") as f:
            f.write((kind + own).encode("utf-16le"))
        for n, data in files.items():
            # If a signed file also contains the display name, replace its first occurrence and sign it again.
            place = data.find(shown.encode("utf-16le"))
            if place >= 0 and signed(data):
                room = max(len(shown), len(own)) * 2
                data = sign(data[:place] + own.encode("utf-16le").ljust(room, b"\0") + data[place + room:])
            with open(os.path.join(at, n), "wb") as f:
                f.write(data)
    os.makedirs(os.path.join(target, "t"), exist_ok=True)


def free_folder(drive):
    """Return the name for one more save folder in DRIVE: the first free number after the highest one there.
    Use 8 hex digits in capitals, as the runtime does. The runtime starts its search at 00000001.
    After FFFFFFFF this function goes on at 00000001. Names in small letters count as taken, since Windows
    takes both for one."""
    taken = set(n.upper() for n in os.listdir(drive))
    number = max([int(n, 16) for n in taken if re.match(r"[0-9A-F]{8}$", n)] or [0])
    while True:
        number = number % 0xffffffff + 1
        if "%08X" % number not in taken:
            return "%08X" % number


def harm(source, target, kind):
    """Copy SOURCE to TARGET and do what KIND says (HARMS) to the save whose folder sorts last by name.
    Except for "unnamed" and "twin", this affects every file beside savename.port."""
    shutil.copytree(source, target)
    last_folder = max(saves_in(target))
    at = os.path.join(drive_of(target), last_folder)
    if kind == "twin":
        shutil.copytree(at, os.path.join(drive_of(target), free_folder(drive_of(target))))
        return
    if kind == "unnamed":
        os.unlink(os.path.join(at, NAME_FILE))
        return
    for n in os.listdir(at):
        if n == NAME_FILE:
            continue
        path = os.path.join(at, n)
        if kind == "gone":
            os.unlink(path)
            continue
        data = read(path)
        half = len(data) // 2
        if kind == "cut":
            damaged = data[:half]
        elif kind == "empty":
            damaged = b""
        elif kind == "zero":
            damaged = bytes(len(data))
        elif kind == "bit":
            damaged = data[:half] + bytes([data[half] ^ 1]) + data[half + 1:]
        else:
            raise KeyError(kind)
        with open(path, "wb") as f:
            f.write(damaged)


def build(out):
    """Build the disk library at OUT. Return None for a successful build with empty stderr,
    otherwise the compiler's stderr or "no compiler"."""
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    for compiler in ("clang", "gcc"):
        if shutil.which(compiler):
            r = subprocess.run([compiler, "-m32", "-O1", "-Wall", "-Wextra", "-shared", "-fPIC", "-o", out, LIBRARY,
                                "-ldl", "-lpthread"],
                               capture_output=True, text=True)
            return r.stderr if r.returncode or r.stderr else None
    return "no compiler"


def judge_command(args):
    letter, bad = Letters(), 0
    for folder in args.folders:
        found = saves_in(folder)
        bad += sum(s != "whole" for s, _, _ in found.values())
        print("%s: %s" % (os.path.basename(os.path.normpath(folder)), judged(found, letter)))
    return 1 if bad else 0


def library_command(args):
    problem = build(args.file)
    if problem:
        print("menus/saves.py: the disk library: %s" % problem)
        return 1
    print("--play-arg=--env=LD_PRELOAD=%s --play-arg=--env=HALO2_MENUS_DISK=SAVES/u "
          "--play-arg=--env=HALO2_MENUS_DISK_LOG=FILE --play-arg=--env=HALO2_MENUS_DISK_KEEP=FOLDER" % args.file)
    return 0


def steps_command(args):
    lines, lost = steps_table(args.keep, args.log, args.end, args.start and os.path.abspath(args.start))
    for line in lines:
        if not args.short or not line.startswith("  ") or "LOST" in line:
            print(line)
    return 1 if lost else 0


def watch_command(args):
    lines, lost = watched_table(watch(args.folder, lambda: running(args.pid)))
    print("\n".join(lines))
    return 1 if lost else 0


def is_free(target):
    """Whether nothing is at TARGET yet, and a word if something is."""
    if os.path.exists(target):
        print("menus/saves.py: %s is there already" % target)
        return False
    return True


def many_command(args):
    if not is_free(args.target):
        return 1
    many(args.source, args.target, args.count)
    return 0


def harm_command(args):
    if not is_free(args.target):
        return 1
    harm(args.source, args.target, args.kind)
    return 0


def there(folder):
    """An argument that names a FOLDER, which has to be there."""
    if not os.path.isdir(folder):
        raise argparse.ArgumentTypeError("there is no folder %s" % folder)
    return folder


def parser():
    """The command line: each command's words, and the function that runs it (args.run)."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="what", required=True)

    def command(name, run, text):
        p = sub.add_parser(name, help=text)
        p.set_defaults(run=run)
        return p
    p = command("judge", judge_command, "the saves in each folder")
    p.add_argument("folders", nargs="+", type=there)
    p = command("library", library_command, "builds the disk library")
    p.add_argument("file", nargs="?", default=BUILT)
    p = command("steps", steps_command, "every step of a run, and what a program ended there leaves")
    p.add_argument("keep", type=there)
    p.add_argument("log")
    p.add_argument("--end", help="the saves after the run")
    p.add_argument("--start", help="a program that begins on each state before it is judged")
    p.add_argument("--short", action="store_true", help="only the actions and the steps that lose a save")
    p = command("watch", watch_command, "the states of the saves while a process runs")
    p.add_argument("folder")
    p.add_argument("pid", type=int)
    p = command("many", many_command, "a folder with COUNT saves")
    p.add_argument("source", type=there)
    p.add_argument("target")
    p.add_argument("count", type=int)
    p = command("harm", harm_command, "a copy with the save in the last folder by name damaged")
    p.add_argument("source", type=there)
    p.add_argument("target")
    p.add_argument("kind", choices=sorted(HARMS))
    return ap


def main(argv=None):
    args = parser().parse_args(argv)
    return args.run(args)


if __name__ == "__main__":
    sys.exit(main())
