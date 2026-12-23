"""port/runtime/saves_test.py: starts saves_test.cpp, the test of a save on the disk (files.c, "a save's files"), again and again: a
program that ends at a host call of a save, or at any moment, and the next one that looks at what it left. test.py builds the
program for each host and calls checks(); `test.py --kills N` says how many ends at any moment there are.
"""

import concurrent.futures
import re
import shutil
import subprocess

# the linker's --wrap for the runtime's calls of the host (saves_test.cpp puts its own in their place)
LINUX_WRAPS = ("write", "fsync", "rename", "unlink", "open64", "close", "ftruncate64")
WINDOWS_WRAPS = ("_write", "_commit", "port_host_rename", "port_host_unlink", "port_host_open", "_close", "port_host_ftruncate")
KILLS = 12              # ends at any moment where nobody says how many
SERIES = 3              # those in rows beside each other
MOST_CALLS = 60         # a save makes about twenty calls of the host; more is a loop
HOSTS = {"plain": "at each host call of a save",
         "first": "at each host call of a campaign's first save",
         "refused": "at each host call of a save whose name another program holds",
         "server": "at each host call of a save in a server's folder that replaces no file",
         "full": "at each host call of a save with no room for a second file"}
LOOK = re.compile(r"^LOOK (\w+) (\d+), begun (\d+), done (\d+): (\w+)$", re.M)


def said(tally, kinds=("campaign", "profile")):
    return ", ".join("%s: %d whole%s" % (what, tally.get(what, []).count("whole"), "".join(
        ", %d %s" % (tally[what].count(state), words) for state, words in
        (("NONE", "not there"), ("LOST", "lost"), ("OLDER", "older than the last one done"), ("STRANGE", "never begun")) if state in tally.get(what, [])))
        for what in kinds)


def whole(tally):
    return all(tally.get(what) and set(tally[what]) == {"whole"} for what in ("campaign", "profile"))


class Part:
    """One part of the test, with a folder of its own, so that the parts can run beside each other."""

    def __init__(self, name, command, env, folder, prefix, mark):
        self.command, self.env, self.root = command, env, folder / ("saves_" + name)
        self.prefix, self.found, self.outputs, self.tally = prefix, [], [], {}
        shutil.rmtree(self.root, ignore_errors=True)
        self.root.mkdir(parents=True)
        mark(self.root)

    def begin(self, settings, name="lines.txt"):
        with open(self.root / name, "wb") as out:
            return subprocess.Popen(self.command, env=dict(self.env, HALO2_PORT_ROOT=self.prefix + str(self.root), **settings),
                                    stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)

    def end(self, program, name="lines.txt"):
        try:
            code = program.wait(120)
        except subprocess.TimeoutExpired:
            program.kill()
            program.wait()
            code = "timeout"
        output = (self.root / name).read_text(errors="replace").replace("\r", "")
        self.outputs.append(output)
        return output, code

    def start(self, mode, host="plain", step=0):
        """one start of the program; what it finds of the saves the one before left is counted"""
        output, code = self.end(self.begin({"HALO2_PORT_TEST_MODE": mode, "HALO2_PORT_TEST_HOST": host,
                                            "HALO2_PORT_TEST_STEP": str(step)}))
        for what, _, _, _, state in LOOK.findall(output):
            self.tally.setdefault(what, []).append(state)
        return output, code

    def note(self, good, call, what):
        self.found.append(("PASS" if good else "FAIL", call, what))


def steps(part, mode="steps"):
    output, code = part.start(mode)
    part.found += re.findall(r"^(PASS|FAIL) (\S+) (.*)$", output, re.M)
    if "\ndone ok" not in "\n" + output and not any(state == "FAIL" for state, _, _ in part.found):
        part.note(False, "CloseHandle", "the checks of mode %s end with status %s" % (mode, code))


def cut(host):
    def run(part):
        last, tries = None, 0
        while not last and tries < MOST_CALLS:
            tries += 1
            last = re.search(r"^CALLS (\d+)$", part.start("cut", host, tries)[0], re.M)
        part.start("cut")                   # what the last one left
        calls, tally = int(last.group(1)) if last else 0, part.tally
        good = calls >= 8 and tries == calls + 1
        if host == "full":
            # written in place: an end there costs the save, and the next one has to work
            part.note(good and tally.get("campaign", [""])[-1] == "whole" and set(tally.get("profile", [])) == {"whole"}, "WriteFile",
                      "ended %s (%d): the next save works (%s)" % (HOSTS[host], calls, said(tally)))
        elif host == "first":
            part.note(good and set(tally.get("campaign", [])) == {"NONE", "whole"} and set(tally.get("profile", [])) == {"whole"},
                      "WriteFile", "ended %s (%d): it is whole or not there (%s)" % (HOSTS[host], calls, said(tally)))
        else:
            part.note(good and whole(tally), "WriteFile", "ended %s (%d): the save before or the new one is there (%s)" % (
                HOSTS[host], calls, said(tally)))
    return run


def kill(seeds):
    def run(part):
        for seed in seeds:
            part.start("kill", step=seed)
        part.start("cut")
        part.kills = len(seeds)
    return run


def pair(part):
    part.start("cut")
    programs = [(part.begin({"HALO2_PORT_TEST_MODE": "pair"}, name), name) for name in ("one.txt", "two.txt")]
    made = [re.search(r"^PAIR (\d+) made, (\d+) failed$", part.end(*program)[0], re.M) for program in programs]
    states = LOOK.findall(part.start("cut")[0])
    part.note(all(made) and all(int(m.group(1)) > 0 and int(m.group(2)) == 0 for m in made) and len(states) == 2 and
              all(int(number) >= 1000 for _, number, _, _, _ in states), "CreateFileA",
              "two programs that save at once in one folder: every save works and the last one is whole (%s; found %s)" % (
                  ", ".join("%s made, %s failed" % m.groups() if m else "no line" for m in made),
                  ", ".join("%s %s" % state[:2] for state in states) or "none"))


def checks(command, env, folder, mark, prefix="", kills=None):
    """The checks, each (state, call, what), and the program's lines. mark: puts test.py's mark into a folder made here; prefix: goes
    before a folder's name for the program (Wine's drive)."""
    kills = KILLS if kills is None else kills
    parts = [("steps", steps), ("broken", lambda part: steps(part, "broken"))] + [(host, cut(host)) for host in HOSTS] + [("pair", pair)]
    parts += [("kill%d" % i, kill(range(i + 1, kills + 1, SERIES))) for i in range(min(kills, SERIES))]
    made = [Part(name, command, env, folder, prefix, mark) for name, _ in parts]
    try:
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            list(pool.map(lambda one: one[1][1](one[0]), zip(made, parts)))
    finally:
        for part in made:
            shutil.rmtree(part.root, ignore_errors=True)
    found, tally = [check for part in made for check in part.found], {}
    series = [part for part in made if hasattr(part, "kills")]
    for part in series:
        for what, states in part.tally.items():
            tally.setdefault(what, []).extend(states)
    if series:
        good = whole(tally) and len(tally["campaign"]) == kills
        found.append(("PASS" if good else "FAIL", "WriteFile", "ended %d times at any moment of one save after another: the save "
                      "before or the new one is there (%s)" % (kills, said(tally))))
    return found, "".join(output for part in made for output in part.outputs)
