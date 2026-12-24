"""port/runtime/power_cut.py: what a power cut can leave of a save. No test here takes a PC's power away: saves_test.cpp (mode
"record") writes down what the runtime tells the disk while a save is made, changed, renamed and deleted, and this file works out
every disk that a cut can leave after each of those calls. saves_test.py starts the program on each of them.

What a disk may do with a call that no flush followed:

- a file's bytes: none of them there, its new length with zeros in it, the first half, or all;
- names (a file or a folder made, renamed, deleted): the last ones missing. Two kinds of disk are played:
  "journal": all names are kept in the order they were made, and any flush keeps every one before it. So do the usual file
  systems of Linux and of Windows;
  "strict": each folder keeps its own names in order, and only a flush of that folder makes them certain. A flush of a file
  says nothing of its name: more is not promised for the call on Linux.
"""

import itertools
import os
import re

KINDS = ("journal", "strict")


class File:
    def __init__(self, folder=False):
        self.folder, self.live, self.safe = folder, b"", b""


def read(record):
    """the record's calls: (call, file, first, second, path, second path, bytes)"""
    data, at, calls = record.read_bytes(), 0, []
    while at < len(data):
        end = data.index(b"\n", at)
        call, file, first, second, path, to = data[at:end].decode().split("|")
        at = end + 1
        taken = int(second) if call == "write" else 0
        calls.append((call, int(file), int(first), int(second), path, to, data[at:at + taken]))
        at += taken
    return calls


def left(file):
    """what can be there of a file's bytes"""
    live, safe = file.live, file.safe
    if live == safe:
        return [live]
    half = len(live) // 2
    return list(dict.fromkeys([safe, safe[:len(live)] + bytes(max(0, len(live) - len(safe))), live[:half] + bytes(len(live) - half), live]))


class Disk:
    """the calls so far. names: every change of a name, as (folder, name, the file it stands for now or None)"""

    def __init__(self):
        self.root = File(True)
        self.entries = {self.root: {}}      # as the program sees them
        self.names, self.open, self.sure, self.sure_of = [], {}, 0, {}
        self.told = {"campaign": (0, 0), "profile": (0, 0)}

    def find(self, path):
        at = self.root
        for part in [part for part in path.split("/") if part]:
            at = self.entries[at][part]
        return at

    def place(self, path):
        folder, _, name = path.rpartition("/")
        return self.find(folder), name

    def name(self, changes):
        """changes that a disk makes at once: all of them or none"""
        self.names.append(changes)
        for folder, name, file in changes:
            if file is None:
                self.entries[folder].pop(name, None)
            else:
                self.entries[folder][name] = file

    def take(self, call, number, first, second, path, to, data):
        if call in self.told:
            self.told[call] = (first, second)
        elif call == "open":
            folder, name = self.place(path) if path else (None, "")
            if folder and name not in self.entries[folder]:
                self.name([(folder, name, File())])
            self.open[number] = self.find(path)
            if second:
                self.open[number].live = b""
        elif call == "write":
            file = self.open[number]
            file.live = file.live[:first].ljust(first, b"\0") + data + file.live[first + second:]
        elif call in ("length", "room"):
            file = self.open[number]
            file.live = (file.live[:first] if call == "length" else file.live).ljust(first, b"\0")
        elif call == "flush":
            file = self.open[number]
            file.safe, self.sure = file.live, len(self.names)
            if file.folder:
                self.sure_of[file] = len(self.names)
        elif call == "close":
            del self.open[number]
        elif call == "rename":
            (folder, name), (other, new) = self.place(path), self.place(to)
            self.name([(folder, name, None), (other, new, self.entries[folder][name])])
        elif call == "mkdir":
            file = File(True)
            self.entries[file] = {}
            self.name([(*self.place(path), file)])
        elif call in ("unlink", "rmdir"):
            self.name([(*self.place(path), None)])
        else:
            raise ValueError(call)

    def tables(self, kind):
        """the names a cut can leave: how many of the changes, or of each folder's"""
        if kind == "journal":
            for count in range(self.sure, len(self.names) + 1):
                yield self.names[:count]
            return
        folders = {}
        for at, changes in enumerate(self.names):
            folders.setdefault(changes[0][0], []).append(at)
        choices = []
        for folder, places in folders.items():
            sure = sum(at < self.sure_of.get(folder, 0) for at in places)
            choices.append([places[:count] for count in range(sure, len(places) + 1)])
        for choice in itertools.product(*choices):
            yield [self.names[at] for at in sorted(itertools.chain(*choice))]

    def disks(self, kind):
        """each disk a cut can leave now, as {path: bytes, or None for a folder}"""
        for changes in self.tables(kind):
            entries = {}
            for folder, name, file in itertools.chain(*changes):
                if file is None:
                    entries.setdefault(folder, {}).pop(name, None)
                else:
                    entries.setdefault(folder, {})[name] = file
            files, folders = [], [("", self.root)]
            for path, folder in folders:
                for name, file in entries.get(folder, {}).items():
                    (folders if file.folder else files).append((path + "/" + name if path else name, file))
            for which in range(4):
                disk = {path: None for path, _ in folders[1:]}
                for path, file in files:
                    choice = left(file)
                    disk[path] = choice[min(which, len(choice) - 1)]
                yield disk


def cuts(record, kind):
    """every different disk with what the game had been told by then: [(disk, the call it came after, [told])]"""
    disk, seen = Disk(), {}
    for number, call in enumerate(read(record)):
        disk.take(*call)
        for made in disk.disks(kind):
            key = tuple(sorted((path, data is None, data or b"") for path, data in made.items()))
            told = seen.setdefault(hash(key), (made, "%d, %s %s" % (number + 1, call[0], call[5] or call[4]), []))[2]
            if disk.told not in told:
                told.append(dict(disk.told))
    return list(seen.values())


def make(disk, folder, age):
    """such a disk in an empty folder; all of it as old as AGE says, since what was made a moment ago may be another program's"""
    folder.mkdir(parents=True)
    for path, data in sorted(disk.items()):
        if data is None:
            (folder / path).mkdir()
    for path, data in disk.items():
        if data is not None:
            (folder / path).write_bytes(data)
    for path in disk:
        os.utime(folder / path, (age, age))


def faults(output, tolds):
    """what is wrong with the saves a start on a disk found (its lines, saves_test.cpp's "after"), by all the game could have been
    told before that cut"""
    found = {what: (state, int(number)) for what, state, number in re.findall(r"^FOUND (\w+) (\w+) (\d+)$", output, re.M)}
    wrong = set()
    if not re.search(r"^SAVES [01]$", output, re.M):
        wrong.add("".join(re.findall(r"^SAVES .*$", output, re.M)) or "no list of the saves")
    if not re.search(r"^NEXT whole, 1 saves, 0 files left$", output, re.M):
        wrong.add("".join(re.findall(r"^NEXT .*$", output, re.M)) or "no next save")
    for told in tolds:
        for what, (begun, done) in told.items():
            state, number = found.get(what, ("none", 0))
            if state == "broken" or (state == "none" and done):
                wrong.add("the %s is %s" % (what, "lost" if state == "none" else state))
            elif state == "whole" and not done <= number <= begun:
                wrong.add("the %s is number %d, and %d was done" % (what, number, done))
    return sorted(wrong)
