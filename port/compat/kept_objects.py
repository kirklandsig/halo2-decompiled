#!/usr/bin/env python3
"""Cache object files across builds of the game.

    HALO2_PORT_KEPT_OBJECTS=FOLDER python3 port/link.py ...
    HALO2_PORT_KEPT_OBJECTS=FOLDER python3 port/compat/kept_objects.py --trim 4

float_unit.py checks the cache before compiling an object with the port's rounding rules.
Several checkouts can share a cache. Absolute paths in a command can prevent a match across checkouts.

The cache key includes the compiler, command, environment, source and rounding rules.
It also includes directory entries because a new header can take precedence over an existing one.
Each key has a JSON list of objects and the files each compile read, including system headers.
A lookup compares file contents. Failed compiles add nothing to the cache.

Separate cache folders with the system's path separator. Lookups search them in order.
New objects go into the first folder. --trim 4 removes the least recently modified files
from that folder until at most 4 GB remain. A cache error need not stop compilation."""

import hashlib
import json
import os
import re
import shutil
import sys
import time

INPUT_MTIME_MARGIN_SECONDS = 1
MAX_ENTRIES_PER_KEY = 24  # Each entry records one object and its input files.
ENVIRONMENT = ("CCC_OVERRIDE_OPTIONS", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH")


def digest_bytes(data):
    """Return the first 40 hexadecimal digits of the SHA-256 digest used in cache names."""
    return hashlib.sha256(data).hexdigest()[:40]


def digest(*parts):
    return digest_bytes("\0".join(parts).encode("utf-8", "surrogateescape"))


def file_digest(path):
    with open(path, "rb") as file:
        return digest_bytes(file.read())


def names_in(folder):
    return sorted(os.listdir(folder)) if os.path.isdir(folder) else []


def read_by(rule):
    """Return the sorted paths of the files that a make rule lists as inputs. clang writes the rule with -MD."""
    words = re.split(r"(?<!\\)\s+", rule.replace("\\\n", " ").split(": ", 1)[1].strip())
    return sorted({word.replace("\\ ", " ").replace("\\#", "#").replace("$$", "$") for word in words if word})


def write_whole(path, data):
    """Write the data to a temporary file and replace the destination atomically.
    Another compile may read the destination at any moment. It must never see a partial file."""
    import tempfile     # (not at the top: a find goes without it, and is over sooner)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    handle, made = tempfile.mkstemp(dir=os.path.dirname(path))
    with os.fdopen(handle, "wb") as file:
        file.write(data)
    os.replace(made, path)


class KeptObject:
    """Look up or store the object produced by command for source.
    made_by lists the rounding scripts, their data files and the selected rounding mode."""

    def __init__(self, folder, command, source, made_by):
        place = command.index("-o") + 1
        self.folders, self.target = folder.split(os.pathsep), command[place]
        self.began = time.time()
        compiler = os.path.realpath(shutil.which(command[0]) or command[0])
        about = os.stat(compiler)
        words = command[:place] + command[place + 1:]
        searched = [word[2:] for word in words if word.startswith("-I")] + [os.path.dirname(source) or "."]
        self.name = digest(compiler, str(about.st_size), str(about.st_mtime_ns), *words, "environment",
                           *(os.environ.get(name, "") for name in ENVIRONMENT), "source", file_digest(source),
                           "made by", *(file_digest(word) if os.path.isfile(word) else word for word in made_by),
                           "searched", *(name for path in searched for name in [path + "/"] + names_in(path)))

    def path(self, folder, name, suffix):
        return os.path.join(folder, name[:2], name + suffix)

    def entries(self, folder):
        """Return the entries stored in the folder under this key, the newest first.
        Each entry has the files that a compile read, with their digests, and the name of its object.
        Return an empty list if there are none or the list cannot be read."""
        try:
            with open(self.path(folder, self.name, ".json"), encoding="utf-8") as file:
                return json.load(file)
        except (OSError, ValueError):
            return []

    def find(self):
        """Return True if a matching object was copied to the command's output path."""
        now = {}

        def as_read(path, expected_digest):
            if path not in now:
                now[path] = file_digest(path) if os.path.isfile(path) else None
            return now[path] == expected_digest
        for folder in self.folders:
            for entry in self.entries(folder):
                matches = all(as_read(path, expected_digest) for path, expected_digest in entry["read"])
                if matches and self.take(folder, entry["object"]):
                    return True
        return False

    def take(self, folder, name):
        try:
            shutil.copyfile(self.path(folder, name, ".o"), self.target)
        except OSError:
            return False    # The object may be missing or the destination unwritable.
        for used in (self.path(folder, name, ".o"), self.path(folder, self.name, ".json")):
            if os.access(used, os.W_OK):
                os.utime(used)      # trim() goes by it
        return True

    def keep(self, rule):
        """Cache the new object and record the path and digest of each input in clang's make rule.
        Skip the object if an input is recent enough to have changed after clang read it."""
        files = read_by(rule)
        if any(os.stat(path).st_mtime >= self.began - INPUT_MTIME_MARGIN_SECONDS for path in files):
            return      # one may have changed after clang had read it
        read = [[path, file_digest(path)] for path in files]
        name = digest(self.name, *(word for pair in read for word in pair))
        with open(self.target, "rb") as file:
            write_whole(self.path(self.folders[0], name, ".o"), file.read())
        entries = [{"read": read, "object": name}]
        entries.extend(entry for entry in self.entries(self.folders[0]) if entry["object"] != name)
        write_whole(self.path(self.folders[0], self.name, ".json"), json.dumps(entries[:MAX_ENTRIES_PER_KEY]).encode())


def trim(folder, max_bytes):
    """Delete files in order of modification time, oldest first, until at most max_bytes bytes remain.
    Return the remaining size in bytes."""
    found = []
    for path, _, names in os.walk(folder):
        for name in names:
            about = os.stat(os.path.join(path, name))
            found.append((about.st_mtime, about.st_size, os.path.join(path, name)))
    left = sum(size for _, size, _ in found)
    for _, size, path in sorted(found):
        if left <= max_bytes:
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
