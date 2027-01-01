"""port/runtime/saves_test.py: checks what survives an interrupted save.

Run saves_test.cpp until a chosen host call or a random moment. Start it again to check what it finds.
Also start it on the disks that power_cut.py works out for a power cut.

test.py builds the program and calls checks(). Use `--kills N` for N random interruptions and
`--every-cut` to try every simulated journal disk under Wine too.
"""

import concurrent.futures
import functools
import os
import re
import shutil
import subprocess
import time

import power_cut

# the linker's --wrap or /WRAP for the runtime's calls of the host (saves_test.cpp puts its own in their place)
LINUX_WRAPS = ("write", "fsync", "rename", "renameat2", "unlink", "open64", "close", "ftruncate64", "fallocate64", "mkdir", "rmdir",
               "statvfs64", "opendir", "readdir64", "port_host_folder_identity", "__stat64_time64", "__lstat64_time64",
               "stat64", "lstat64")     # (the last two on 64-bit ARM)
WINDOWS_WRAPS = ("_write", "_commit", "port_host_rename", "port_host_move_folder",
                 "port_host_unlink", "port_host_open", "_close",
                 "port_host_ftruncate", "port_host_mkdir", "port_host_rmdir", "port_host_statvfs",
                 "port_host_opendir", "port_host_readdir", "port_host_stat", "port_host_lstat",
                 "port_host_folder_identity")

RUN_SECONDS = 120
KILLS = 12              # default number of random interruptions
SERIES = 3              # divide the seeds among this many parallel runs
FEWEST_CALLS = 8        # reject a save that stops before enough host calls were seen
MOST_CALLS = 60         # limit for a save, which normally takes about 20 host calls
MOST_RENAME_CALLS = 120 # limit for a rename, which normally takes about 60
FEWEST_DISKS = 51       # distinct disks before sampling under Wine
ROWS = 3                # divide the rename call numbers among this many parallel runs
STATE_ROWS = 3          # and the states of the mode unread (saves_test_unread.h)
ARRIVALS = 9            # and the mode arrival: three saves that come, by three names of a file until it is whole
# What the system does during a save in the mode cut: the values of HALO2_PORT_TEST_HOST (saves_test.cpp),
# each with the words that follow "ended" in its check.
HOSTS = {"plain": "at each host call of a save",
         "first": "at each host call of a campaign's first save",
         "power": "with the PC's power at each host call of a save, what was not flushed lost",
         "first power": "with the PC's power at each host call of a campaign's first save",
         "power names": "with the PC's power at each host call of a save, the names not flushed lost too",
         "copied": "at each host call of a save in a folder that Windows named as a copy",
         "refused": "at each host call of a save whose name another program holds",
         "server": "at each host call of a save in a server's folder that replaces no file",
         "full": "at each host call of a save on a full disk",
         "no room": "at each host call of a save with no room for a second file, nor any kept for it"}
CUTS = {"plain": "a save made, changed, renamed and deleted",
        "refused": "the same while another program holds the save's name",
        "held": "the same while another program holds the new file too"}
NAMES_ENDED = {"plain": "the program ended at", "power": "the PC's power gone at",
               "power names": "the PC's power gone, the names not flushed lost too, at", "filled": "the disk full from"}
LISTED = re.compile(r"^LISTED (\d+) of (\d+) folders, with (\d+) of the player's own files$", re.M)
LOOK = re.compile(r"^LOOK (\w+) (\d+), begun (\d+), done (\d+): (\w+)$", re.M)


def combined_tally(parts):
    """Collect the save states for each kind of file in the order of the parts."""
    tally = {}
    for part in parts:
        for what, states in part.tally.items():
            tally.setdefault(what, []).extend(states)
    return tally


def said(tally, kinds=("campaign", "profile")):
    """Return a tally in words for a check's line: for each kind of file how many were whole,
    and how many were in each other state that occurs."""
    return ", ".join(
        "%s: %d whole%s" % (
            what, tally.get(what, []).count("whole"),
            "".join(
                ", %d %s" % (tally[what].count(state), words)
                for state, words in (("NONE", "not there"), ("LOST", "lost"),
                                     ("OLDER", "older than the last one done"), ("STRANGE", "never begun"))
                if state in tally.get(what, [])))
        for what in kinds)


def whole(tally):
    return all(tally.get(what) and set(tally[what]) == {"whole"} for what in ("campaign", "profile"))


class Part:
    """One part of the test, with a folder of its own, so that the parts can run beside each other.
    Remove any previous contents of that folder."""

    def __init__(self, name, command, env, folder, prefix, mark):
        self.command, self.env, self.root = command, env, folder / ("saves_" + name.replace(" ", "-"))
        self.prefix, self.mark, self.found, self.outputs, self.tally = prefix, mark, [], [], {}
        shutil.rmtree(self.root, ignore_errors=True)
        self.root.mkdir(parents=True)
        mark(self.root)

    def begin(self, settings, name="lines.txt"):
        with open(self.root / name, "wb") as out:
            return subprocess.Popen(self.command, env={**self.env, "HALO2_PORT_ROOT": self.prefix + str(self.root), **settings},
                                    stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)

    def end(self, program, name="lines.txt", timeout=RUN_SECONDS):
        try:
            code = program.wait(timeout)
        except subprocess.TimeoutExpired:
            program.kill()
            program.wait()
            code = "timeout"
        output = (self.root / name).read_text(errors="replace").replace("\r", "")
        self.outputs.append(output)
        return output, code

    def start(self, mode, host="plain", step=0, **settings):
        """Run the program once in this mode and wait for its end. Add to the tally the states that it reports
        of the saves the run before left. Return its output and its exit status, which is "timeout" if it had
        to be stopped."""
        program = self.begin({"HALO2_PORT_TEST_MODE": mode, "HALO2_PORT_TEST_HOST": host,
                              "HALO2_PORT_TEST_STEP": str(step), **settings})
        # The full sequence of saves in one process can take over two minutes on emulated ARM.
        output, code = self.end(program, timeout=600 if mode == "steps" else RUN_SECONDS)
        for what, _, _, _, state in LOOK.findall(output):
            self.tally.setdefault(what, []).append(state)
        return output, code

    def note(self, good, call, what):
        self.found.append(("PASS" if good else "FAIL", call, what))


# what the log has to say in a mode, where something stays as it is for now: it cannot be read or changed, or its files
# are still coming
SAID = {
    "names": ("cannot be changed now: another program holds it", "The name of a third save cannot be read now",
              "the name of the save in the folder 00000001 - Twin cannot be read now. It could be the same one",
              "It is not in the game's list until it can"),
    "arrival": ("has the name of another and nothing in its own file yet, so it is not in the game's list",),
    "taken": ("was taken away while the game used it",),
    "unread": ("has a file that may be newer than the one the game reads", "may have a delete or a new name to finish",
               "is not in the game's list, since its name cannot be read now", "has a file that cannot be read or changed now")}
# the longest path of a folder of saves in which the game can still open a campaign (1023 is PORT_PATH_SIZE in
# save_files.h less the closing zero)
LONGEST_ROOT = 1023 - len("/00000001/auxilary.bin")


def steps(part, mode="steps", step=0, **settings):
    """Run any mode in which the program makes its own checks, and take over its PASS and FAIL lines.
    Also check that the log says what it has to in this mode (SAID) and that the program got to its end."""
    output, code = part.start(mode, step=step, **settings)
    part.found += re.findall(r"^(PASS|FAIL) (\S+) (.*)$", output, re.M)
    if mode in SAID and not step:       # (the first of several parts has them all)
        silent = [words for words in SAID[mode] if words not in output]
        part.note(not silent, "XFindFirstSaveGame", "the log says what stays as it is, mode %s%s" % (
            mode, "; it lacks: " + "; ".join(silent) if silent else ""))
    if "\ndone ok" not in "\n" + output and not any(state == "FAIL" for state, _, _ in part.found):
        part.note(False, "CloseHandle", "the checks of mode %s end with status %s" % (mode, code))


def long_path(part):
    """Run the mode long path with the saves in nested folders, whose path is as long as it can be (LONGEST_ROOT).
    Each folder's name has 200 letters, and the last one has what is left. A single character is never left
    over, since it would hold the slash and no name. The player's own folder beside the saves makes the path of anything in
    it longer than Windows or the runtime takes."""
    folder = part.prefix + str(part.root)
    while len(folder) < LONGEST_ROOT:
        rest = LONGEST_ROOT - len(folder)
        folder += "/" + "d" * (200 if rest > 202 else rest - 1)
    os.makedirs(folder[len(part.prefix):] + "/" + "a folder of the player's own, with quite a long name " * 2)
    steps(part, "long path", HALO2_PORT_DRIVE_U=folder)


def cut(host):
    """Return a function that ends the program at the first host call of a save, then at the second and so on,
    until a run prints its call count or the test reaches MOST_CALLS attempts.
    The first run makes the initial saves.
    Each later run first reports what the one before left.
    host says what the system does during the save (HOSTS)."""
    def run(part):
        last, tries, ends = None, 0, []
        while not last and tries < MOST_CALLS:
            tries += 1
            output = part.start("cut", host, tries)[0]
            last = re.search(r"^CALLS (\d+)$", output, re.M)
            ends.append(output)
        if host == "no room":
            # Two more runs. The first ends in the write into the save itself, chosen by its name, since a busy PC
            # can shift the call numbers. The second is not ended and shows that the next save works.
            ends += [part.start("cut", each)[0] for each in ("in the save", host)]
        part.start("cut")                   # what the last one left
        calls, tally = int(last.group(1)) if last else 0, part.tally
        # A slow machine's run may take a call twice that the next one does not.
        good = calls >= FEWEST_CALLS and tries > calls
        if host == "no room":
            # With no spare room, close writes the save in place in one go. Only a cut during that write
            # can spoil a whole save. A spoiled save stays spoiled until a write finishes.
            # The first run has nothing to report. Each entry in found describes what the matching run
            # in ends leaves for the next run to read.
            found = tally.get("campaign", [])
            in_place = sum("CUT in the save itself" in end for end in ends)
            wrong = [end.strip().split("\n")[-1] for end, before, after in zip(ends, ["whole"] + found, found)
                     if after != "whole" and "CUT in the save itself" not in end
                     and (before == "whole" or "WROTE the save itself" in end)]
            part.note(good and found[-1:] == ["whole"] and in_place >= 1 and not wrong and
                      set(tally.get("profile", [])) == {"whole"}, "WriteFile",
                      "ended %s (%d; in the write itself: %d): only such an end costs one, and the next works (%s)%s" % (
                          HOSTS[host], calls, in_place, said(tally), "; lost by: " + ", ".join(wrong) if wrong else ""))
        elif host.startswith("first"):
            part.note(good and set(tally.get("campaign", [])) == {"NONE", "whole"} and set(tally.get("profile", [])) == {"whole"},
                      "WriteFile", "ended %s (%d): it is whole or not there (%s)" % (HOSTS[host], calls, said(tally)))
        else:
            part.note(good and whole(tally), "WriteFile", "ended %s (%d): the save before or the new one is there (%s)" % (
                HOSTS[host], calls, said(tally)))
    return run


def new_name(host, row):
    """Returns a function that records what each restart finds after an interrupted rename.
    At every ROWS-th watched host call starting at row + 1, the test ends the program ("plain", and "copied" for a
    save in a folder that Windows named as a copy), simulates a power cut ("power") or simulates a full disk ("filled")."""
    def run(part):
        part.start("rename", "end")         # the save itself
        step, part.calls, part.listed = row + 1, None, []
        while part.calls is None and step < MOST_RENAME_CALLS:
            output, _ = part.start("rename", host, step)
            part.listed += LISTED.findall(output)
            last = re.search(r"^CALLS (\d+), \w+$", output, re.M)
            if last:
                calls = int(last.group(1))
                if calls < step:
                    part.calls = calls
            step += ROWS
        # Age the folders past the one-day wait before startup removes unfinished saves.
        for folder in (part.root / "u").iterdir():
            if folder.is_dir():
                os.utime(folder, (time.time() - 2 * 86400,) * 2)
        part.listed += LISTED.findall(part.start("rename", "end")[0])
        part.renames = host
    return run


def names_ended(host):
    """Return a function that tests interruptions while startup gives two saves different names.
    At each host call, end the program ("plain"), cut the power ("power" or "power names")
    or fill the disk from that call on ("filled"). With a full disk, both saves may still
    share a name. The next start must find both saves with distinct names. Each name must
    agree with the one inside its file."""
    def run(part):
        calls, step, found = None, 0, []
        while calls is None and step < MOST_CALLS:
            step += 1
            output = part.start("names ended", host, step)[0]
            last = re.search(r"^CALLS (\d+)$", output, re.M)
            calls = int(last.group(1)) if last and int(last.group(1)) < step else None
            found += re.findall(r"^NAMES (\w+)$", output, re.M)
        found += re.findall(r"^NAMES (\w+)$", part.start("names ended")[0], re.M)
        looks = step * (2 if host == "filled" else 1)
        part.note(bool(calls) and calls >= 8 and len(found) == looks and set(found) == {"apart"}, "XFindFirstSaveGame",
                  "two saves of one name, %s each host call of the start that tells them apart (%s): both are there, each with "
                  "its own name in both places (%d of %d)" % (
                      NAMES_ENDED[host], calls, found.count("apart"), looks))
    return run


def new_name_checks(made):
    for host, words in (("plain", "a save given a new name, the program ended at each host call of it"),
                        ("copied", "a save in a folder that Windows named as a copy given a new name, ended in the same way"),
                        ("power", "a save given a new name, the PC's power gone at each host call of it"),
                        ("filled", "a save given a new name, the disk full from each host call of it on")):
        rows = [part for part in made if getattr(part, "renames", None) == host]
        tally = combined_tally(rows)
        good = bool(rows) and whole(tally) and all(part.calls for part in rows)
        good = good and all(listed == kept == "1" for part in rows for listed, _, kept in part.listed) and all(
            part.listed[-1] == ("1", "1", "1") for part in rows)
        yield ("PASS" if good else "FAIL", "XDeleteSaveGame",
               "%s (%s): one save is there, the old or the new, with the player's own file, and nothing else is left "
               "(%s%s)" % (words, max([part.calls or 0 for part in rows] or [0]), said(tally),
                           "" if good else "; listed, of folders, own files: %s" % [part.listed for part in rows]))


def kill(seeds):
    def run(part):
        for seed in seeds:
            part.start("kill", step=seed)
        part.start("cut")
        part.kills = len(seeds)
    return run


def pair(part):
    """Run two programs that save side by side in one folder. Each save must work, and the files left at the end
    must be whole and made by one of the two. Those have the numbers from 1000 on (pair_mode in saves_test.cpp)."""
    part.start("cut")
    programs = [(part.begin({"HALO2_PORT_TEST_MODE": "pair"}, name), name) for name in ("one.txt", "two.txt")]
    made = [re.search(r"^PAIR (\d+) made, (\d+) failed$", part.end(*program)[0], re.M) for program in programs]
    states = LOOK.findall(part.start("cut")[0])
    part.note(all(made) and all(int(m.group(1)) > 0 and int(m.group(2)) == 0 for m in made) and len(states) == 2 and
              all(int(number) >= 1000 for _, number, _, _, _ in states), "CreateFileA",
              "two programs that save at once in one folder: every save works and the last one is whole (%s; found %s)" % (
                  ", ".join("%s made, %s failed" % m.groups() if m else "no line" for m in made),
                  ", ".join("%s %s" % state[:2] for state in states) or "none"))


def power(host, kind, one_in=1, first=0):
    """Return a function that records a save on host and simulates power cuts on disk kind.
    The function starts the program on every one_in-th resulting disk,
    starting at index first. The next save that the program makes there has
    the number 77, which no save of the record has.
    """
    def run(part):
        record = part.root / "record.bin"
        part.end(part.begin({"HALO2_PORT_TEST_MODE": "record", "HALO2_PORT_TEST_HOST": host,
                             "HALO2_PORT_TEST_RECORD": part.prefix + str(record)}))
        disks = power_cut.cuts(record, kind) if "done ok" in part.outputs[-1] else []
        tried, faults = disks[first::one_in], []
        for number, (disk, after, told) in enumerate(tried):
            root = part.root / str(number)
            power_cut.make(disk, root / "u", time.time() - 2 * 86400)
            part.mark(root)
            output, _ = part.end(part.begin({"HALO2_PORT_TEST_MODE": "after", "HALO2_PORT_TEST_STEP": "77",
                                             "HALO2_PORT_ROOT": part.prefix + str(root)}))
            faults += ["%s (cut after call %s)" % (fault, after) for fault in power_cut.faults(output, told)]
            shutil.rmtree(root, ignore_errors=True)
        part.note(len(disks) >= FEWEST_DISKS and not faults, "WriteFile",
                  "%s, the power cut after each call, on a %s disk: of %d disks %s has the "
                  "save before or the new one, and none that was done is missing%s" % (
                      CUTS[host], kind, len(disks),
                      "each" if one_in == 1 else "each of %d" % len(tried),
                      "; WRONG: " + ", ".join(sorted(set(faults))[:6]) if faults else ""))
    return run


def checks(command, env, folder, mark, prefix="", kills=None, every_cut=False):
    """Run the save tests in parallel and return the checks and the combined program output.
    Each check is a tuple (state, call, what). The output is one string in test order.
    mark puts test.py's mark in each new test root. prefix adds Wine's drive to the
    folder names passed to the program."""
    kills = KILLS if kills is None else kills
    parts = [("steps", steps), ("broken", lambda part: steps(part, "broken")), ("scanner", lambda part: steps(part, "scanner")),
             ("names", lambda part: steps(part, "names")), ("taken", lambda part: steps(part, "taken")),
             ("long path", long_path), ("pair", pair)]
    parts += [("arrival%d" % one, functools.partial(steps, mode="arrival", step=one)) for one in range(ARRIVALS)]
    parts += [("unread%d" % row, functools.partial(steps, mode="unread", step=row)) for row in range(STATE_ROWS)]
    # (Windows has no flush of a folder's names)
    parts += [(host, cut(host)) for host in HOSTS if host != "power names" or not prefix]
    parts += [("names ended " + host, names_ended(host)) for host in NAMES_ENDED if host != "power names" or not prefix]
    parts += [("%s%d" % (host, row), new_name(host, row)) for host in ("plain", "copied", "power", "filled") for row in range(ROWS)]
    # Only Linux can flush a folder, as the strict disk requires.
    # Starts under Wine are slow. Unless --every-cut is set, try every fourth disk there.
    # Each host starts at a different offset.
    parts += [("power %s %s" % (host, kind), power(host, kind, *((4, i) if prefix and not every_cut else ())))
              for i, host in enumerate(CUTS) for kind in power_cut.KINDS if kind == "journal" or not prefix]
    parts += [("kill%d" % i, kill(range(i + 1, kills + 1, SERIES))) for i in range(min(kills, SERIES))]
    made = [Part(name, command, env, folder, prefix, mark) for name, _ in parts]
    try:
        with concurrent.futures.ThreadPoolExecutor(4 if prefix else 6) as pool:
            list(pool.map(lambda part, check: check(part), made, (check for _, check in parts)))
    finally:
        for part in made:
            shutil.rmtree(part.root, ignore_errors=True)
    found = [check for part in made for check in part.found]
    series = [part for part in made if hasattr(part, "kills")]
    found += new_name_checks(made)
    if series:
        tally = combined_tally(series)
        good = whole(tally) and len(tally["campaign"]) == kills
        found.append(("PASS" if good else "FAIL", "WriteFile", "ended %d times at any moment of one save after another: the save "
                      "before or the new one is there (%s)" % (kills, said(tally))))
    return found, "".join(output for part in made for output in part.outputs)
