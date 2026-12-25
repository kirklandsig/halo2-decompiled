#!/usr/bin/env python3
"""port/compat/kept_objects.py: objects kept from earlier compiles, for somebody who compiles the game many times a day.

    HALO2_PORT_KEPT_OBJECTS=FOLDER python3 port/link.py ...     # or same_code.py, or any test: they all ask here
    python3 port/compat/kept_objects.py --trim 4                # takes the oldest away until 4 GB are left

float_unit.py compiles every file of the game, in three runs of clang with its own work between them. With the setting it
looks here first. An object is known by all that it was made of: the words of the command, the compiler, and the text of
each file that the compile read, the headers of the system too. So a kept object is the one that the compile would make,
and several checkouts may share a folder. A command that names a file by its whole path is another one in each checkout.
FOLDER may be several, with the system's separator between them: all are looked through, new objects go into the first.

For each command and source there is a short list (.json) of what was read and which object came of it. A header's text
decides, not its time. A new header may take the place of one further back in the search, so the names in the searched
folders count as well. What a compile refuses is not kept. If the folder cannot be read or written, the
compile goes on without it."""

import hashlib
import json
import os
import re
import shutil
import sys
import time

MOST_WAYS = 24      # the versions of its headers that are remembered for one source
ENVIRONMENT = ("CCC_OVERRIDE_OPTIONS", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH")


def digest(*parts):
    return hashlib.sha256("\0".join(parts).encode("utf-8", "surrogateescape")).hexdigest()[:40]


def file_digest(path):
    with open(path, "rb") as file:
        return hashlib.sha256(file.read()).hexdigest()[:40]


def names_in(folder):
    return sorted(os.listdir(folder)) if os.path.isdir(folder) else []


def read_by(rule):
    """The files that clang's rule for make names (-MD)."""
    words = re.split(r"(?<!\\)\s+", rule.replace("\\\n", " ").split(": ", 1)[1].strip())
    return sorted({word.replace("\\ ", " ").replace("\\#", "#").replace("$$", "$") for word in words if word})


def write_whole(path, data):
    """Another compile may read the file at any moment: it is there whole or not at all."""
    import tempfile     # (not at the top: a find goes without it, and is over sooner)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    handle, made = tempfile.mkstemp(dir=os.path.dirname(path))
    with os.fdopen(handle, "wb") as file:
        file.write(data)
    os.replace(made, path)


class KeptObject:
    """The object of one command that compiles SOURCE, among those kept in FOLDER. MADE_BY: the files of the program that
    works between clang's runs, and how it works."""

    def __init__(self, folder, command, source, made_by):
        self.folders, self.target = folder.split(os.pathsep), command[command.index("-o") + 1]
        self.began = time.time()
        compiler = os.path.realpath(shutil.which(command[0]) or command[0])
        about = os.stat(compiler)
        place = command.index("-o") + 1
        words = command[:place] + command[place + 1:]
        searched = [word[2:] for word in words if word.startswith("-I")] + [os.path.dirname(source) or "."]
        self.name = digest(compiler, str(about.st_size), str(about.st_mtime_ns), *words, "environment",
                           *(os.environ.get(name, "") for name in ENVIRONMENT), "source", file_digest(source),
                           "made by", *(file_digest(word) if os.path.isfile(word) else word for word in made_by), "searched", *(name for path in searched for name in [path + "/"] + names_in(path)))

    def path(self, folder, name, suffix):
        return os.path.join(folder, name[:2], name + suffix)

    def ways(self, folder):
        """What was read and what came of it, the newest first."""
        try:
            with open(self.path(folder, self.name, ".json"), encoding="utf-8") as file:
                return json.load(file)
        except (OSError, ValueError):
            return []

    def find(self):
        """Whether the object was kept; it lies at its place then."""
        now = {}

        def as_read(path, text):
            if path not in now:
                now[path] = file_digest(path) if os.path.isfile(path) else None
            return now[path] == text
        for folder in self.folders:
            for way in self.ways(folder):
                if all(as_read(path, text) for path, text in way["read"]) and self.take(folder, way["object"]):
                    return True
        return False

    def take(self, folder, name):
        try:
            shutil.copyfile(self.path(folder, name, ".o"), self.target)
        except OSError:
            return False    # taken away since
        for used in (self.path(folder, name, ".o"), self.path(folder, self.name, ".json")):
            if os.access(used, os.W_OK):
                os.utime(used)      # trim() goes by it
        return True

    def keep(self, rule):
        """Keeps the object that the command has just made, with RULE, clang's list of the files that it read."""
        files = read_by(rule)
        if any(os.stat(path).st_mtime >= self.began - 1 for path in files):
            return      # one may have changed after clang had read it
        read = [[path, file_digest(path)] for path in files]
        name = digest(self.name, *(word for pair in read for word in pair))
        with open(self.target, "rb") as file:
            write_whole(self.path(self.folders[0], name, ".o"), file.read())
        ways = [{"read": read, "object": name}] + [way for way in self.ways(self.folders[0]) if way["object"] != name]
        write_whole(self.path(self.folders[0], self.name, ".json"), json.dumps(ways[:MOST_WAYS]).encode())


def trim(folder, most):
    """Takes the files away that were longest without use until MOST bytes are left. Returns what is left."""
    found = []
    for path, _, names in os.walk(folder):
        for name in names:
            about = os.stat(os.path.join(path, name))
            found.append((about.st_mtime, about.st_size, os.path.join(path, name)))
    left = sum(size for _, size, _ in found)
    for _, size, path in sorted(found):
        if left <= most:
            break
        os.unlink(path)
        left -= size
    return left


def main():
    import argparse
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--trim", type=float, metavar="GB", required=True, help="the room that the kept objects may take")
    args = ap.parse_args()
    folder = os.environ.get("HALO2_PORT_KEPT_OBJECTS", "").split(os.pathsep)[0]
    if not folder:
        ap.error("HALO2_PORT_KEPT_OBJECTS names no folder")
    print("%.2f GB of kept objects" % (trim(folder, args.trim * 1e9) / 1e9))


if __name__ == "__main__":
    sys.exit(main())
