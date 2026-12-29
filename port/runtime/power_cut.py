"""Model a power cut after each disk operation recorded by saves_test.cpp
while it creates, updates, renames and deletes a save. saves_test.py starts
the program on the resulting disk images to check recovery.

For unflushed data, try the last flushed contents, those contents resized
to the new length, the first half of the new contents followed by zeros,
and the complete new contents.

Two models determine which changes to file and folder names survive.
In "journal", changes survive in order and any flush preserves all earlier
changes. In "strict", each folder has its own order and flush. A rename
counts as a change to the source folder.
"""

from collections import defaultdict, namedtuple
import itertools
import os
import re

KINDS = ("journal", "strict")
DiskCall = namedtuple("DiskCall", "call file first second path to data")


# A file or a folder of the disk. live: the bytes as the program sees them.
# safe: the bytes at the last flush.
class File:
    def __init__(self, folder=False):
        self.folder, self.live, self.safe = folder, b"", b""


def read(record):
    """Read the records from saves_test_watch.h. Each line gives the call,
    file number, two arguments and two paths. A write also has raw bytes
    immediately after the newline. Return one tuple per call, including the bytes."""
    data, at, calls = record.read_bytes(), 0, []
    while at < len(data):
        end = data.index(b"\n", at)
        call, file, first, second, path, to = data[at:end].decode().split("|")
        at = end + 1
        taken = int(second) if call == "write" else 0
        calls.append(DiskCall(call, int(file), int(first), int(second), path, to, data[at:at + taken]))
        at += taken
    return calls


def left(file):
    """Return the different contents a file can have after a cut, four at most."""
    live, safe = file.live, file.safe
    if live == safe:
        return [live]
    half = len(live) // 2
    return list(dict.fromkeys([safe,
                               safe[:len(live)].ljust(len(live), b"\0"),
                               live[:half].ljust(len(live), b"\0"),
                               live]))


def apply_changes(entries, changes):
    """Apply folder entries in order, removing a name when its file is None."""
    for folder, name, file in changes:
        if file is None:
            entries[folder].pop(name, None)
        else:
            entries[folder][name] = file


class Disk:
    """Replay calls against the live directory entries. name_changes records
    groups of changes that survive together, including both halves of a
    rename. sure counts the groups covered by the last flush. sure_of records
    the same position at each folder's last flush."""

    def __init__(self):
        self.root = File(True)
        self.entries = {self.root: {}}      # as the program sees them
        self.name_changes, self.open, self.sure, self.sure_of = [], {}, 0, {}
        self.told = {"campaign": (0, 0), "profile": (0, 0)}

    def find(self, path):
        at = self.root
        for part in [part for part in path.split("/") if part]:
            at = self.entries[at][part]
        return at

    def place(self, path):
        folder, _, name = path.rpartition("/")
        return self.find(folder), name

    def record_name_changes(self, changes):
        """Apply and record a group of changes that survive together or disappear together."""
        self.name_changes.append(changes)
        apply_changes(self.entries, changes)

    def take(self, call, number, first, second, path, to, data):
        """Apply one record. For a campaign or profile, first is the number
        of the last save begun. Second is the number of the last save
        reported complete. Before deletion, only second becomes zero.
        The file may then be missing, but it must be whole if it survives.
        For a write, first and second are the offset and byte count.
        For an open, second is 1 when the call empties the file. An empty
        path is the root folder itself. For length, first is the new size.
        For room, the file has at least first bytes after the call."""
        if call in self.told:
            self.told[call] = (first, second)
        elif call == "open":
            folder, name = self.place(path) if path else (None, "")
            if folder and name not in self.entries[folder]:
                self.record_name_changes([(folder, name, File())])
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
            file.safe = file.live
            self.sure = len(self.name_changes)
            if file.folder:
                self.sure_of[file] = self.sure
        elif call == "close":
            del self.open[number]
        elif call == "rename":
            (folder, name), (other, new) = self.place(path), self.place(to)
            self.record_name_changes([(folder, name, None), (other, new, self.entries[folder][name])])
        elif call == "mkdir":
            file = File(True)
            self.entries[file] = {}
            self.record_name_changes([(*self.place(path), file)])
        elif call in ("unlink", "rmdir"):
            self.record_name_changes([(*self.place(path), None)])
        else:
            raise ValueError(call)

    def surviving_changes(self, kind):
        """Yield the groups of name changes that survive a cut, in replay order.
        Try each possible stopping point after the last flush, independently
        for each folder in the strict model."""
        if kind == "journal":
            for count in range(self.sure, len(self.name_changes) + 1):
                yield self.name_changes[:count]
            return
        folders = {}
        for at, changes in enumerate(self.name_changes):
            folders.setdefault(changes[0][0], []).append(at)
        choices = []
        for folder, places in folders.items():
            sure = sum(at < self.sure_of.get(folder, 0) for at in places)
            choices.append([places[:count] for count in range(sure, len(places) + 1)])
        for choice in itertools.product(*choices):
            yield [self.name_changes[at] for at in sorted(itertools.chain(*choice))]

    def disks(self, kind):
        """the disks tried for a cut now, as {path: bytes, or None for a folder}"""
        for changes in self.surviving_changes(kind):
            # The replay can first encounter a folder through a removal.
            entries = defaultdict(dict)
            apply_changes(entries, itertools.chain.from_iterable(changes))
            files, folders = [], [("", self.root)]
            for path, folder in folders:
                for name, file in entries.get(folder, {}).items():
                    (folders if file.folder else files).append((path + "/" + name if path else name, file))
            choices = [(path, left(file)) for path, file in files]
            # Use the same choice number for every file. left gives four
            # distinct outcomes at most. Files with fewer repeat their last one.
            for which in range(4):
                disk = {path: None for path, _ in folders[1:]}
                for path, choice in choices:
                    disk[path] = choice[min(which, len(choice) - 1)]
                yield disk


def cuts(record, kind):
    """Return each distinct disk, the first call that can leave it, and all
    the save progress reports consistent with that disk."""
    disk, seen = Disk(), {}
    for number, event in enumerate(read(record), 1):
        disk.take(*event)
        label = "%d, %s %s" % (number, event.call, event.to or event.path)
        for made in disk.disks(kind):
            key = frozenset(made.items())
            _, _, told = seen.setdefault(key, (made, label, []))
            if disk.told not in told:
                told.append(dict(disk.told))
    return list(seen.values())


def make(disk, folder, age):
    """Create the disk image in folder. Set each entry's timestamps to age
    so recovery treats it as old enough to examine."""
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
    """Check the output of saves_test.cpp in "after" mode against every
    progress report for this disk. Return the distinct failures in
    alphabetical order.

    SAVES has the number of saves the game lists. FOUND says of the campaign
    and of the profile whether it is none, whole or broken, and its number.
    There is no such line when no save is there. NEXT says whether a save
    made after the cut is whole, how many saves are listed then and how many
    entries match *.port-* in the open save's folder."""
    found = {what: (state, int(number))
             for what, state, number in re.findall(r"^FOUND (\w+) (\w+) (\d+)$", output, re.M)}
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
