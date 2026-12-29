"""Replace map names in reports with map A, map B and so on. Runs share a key under build/play: a file with a line
for each map, which has its letter, a tab and its file name in lower case.
Each new name gets the next letter when a report first needs it."""
import os
import re
import time

from harness import PLAY_OUT

LETTERS_FILE = os.path.join(PLAY_OUT, "map-letters.tsv")
# the copies of the maps that the game makes on its cache drives: their name is the game's own
# (src/maps/cache_file_cleanup.cpp)
CACHE_RE = re.compile(r"^cache\d+\.map$", re.IGNORECASE)
# LETTERS_LOCK_WAIT limits the wait in seconds when the lock can be checked and is still fresh.
# After LETTERS_LOCK_STALE seconds, assume the owner has died and try to remove the lock.
# Retries after removal or an error checking or removing the lock skip the timeout check.
# A run holds the lock only while it checks the key and adds one entry.
LETTERS_LOCK_WAIT, LETTERS_LOCK_STALE = 60.0, 30.0


def letter_label(n):
    """The n-th label from 0: A to Z, then AA, AB and so on."""
    label = ""
    while n >= 0:
        label, n = chr(ord("A") + n % 26) + label, n // 26 - 1
    return label


def label_index(label):
    """letter_label's inverse; -1 for anything that is no label."""
    if not label or not all("A" <= c <= "Z" for c in label):
        return -1
    n = 0
    for c in label:
        n = n * 26 + ord(c) - ord("A") + 1
    return n - 1


class LettersLock:
    """Locks the shared map key while a run assigns a new letter.
    Only one run at a time can create the lock folder beside the key."""

    def __init__(self, path):
        self.path = path + ".lock"

    def __enter__(self):
        os.makedirs(os.path.dirname(self.path) or ".", exist_ok=True)
        start = time.time()
        while True:
            try:
                os.mkdir(self.path)
                return self
            except FileExistsError:
                try:
                    if time.time() - os.stat(self.path).st_mtime > LETTERS_LOCK_STALE:
                        os.rmdir(self.path)
                        continue
                except OSError:
                    continue                # Retry if checking or removing the lock fails.
                if time.time() - start > LETTERS_LOCK_WAIT:
                    raise SystemExit("run.py: the map letters' key is locked (%s): remove the folder if no other run "
                                     "is going" % self.path)
                time.sleep(0.02)

    def __exit__(self, *exc):
        try:
            os.rmdir(self.path)
        except OSError:
            pass
        return False


class MapLetters:
    """Gives each map name its letter, from a local copy of the shared key. For a name that the copy lacks, letter
    reads the file again under the lock in case another run added the name."""

    def __init__(self, path=LETTERS_FILE):
        self.path, self.key = path, {}
        self.last = -1                      # the highest letter the file gives to any valid line
        self.read()

    def read(self):
        """Merge the file into the key. Keep each name's first letter but reserve every letter on a valid line."""
        if not os.path.exists(self.path):
            return
        with open(self.path) as f:
            for line in f:
                label, _, name = line.rstrip("\n").partition("\t")
                if not name or "\t" in name:
                    continue
                index = label_index(label)
                if index >= 0:
                    self.key.setdefault(name, label)
                    self.last = max(self.last, index)

    def letter(self, name):
        """Return a label such as "map A". Ignore the directory and the case of the file name."""
        base = os.path.basename(name).lower()
        if base not in self.key:
            with LettersLock(self.path):
                self.read()
                if base not in self.key:
                    self.last += 1
                    self.key[base] = letter_label(self.last)
                    with open(self.path, "ab", buffering=0) as f:
                        f.write(("%s\t%s\n" % (self.key[base], base)).encode("utf-8"))
        return "map " + self.key[base]

    def path_of(self, path, drive="d"):
        """A drive's path with its map file named by letter. Only names on d:, the user's data, are changed."""
        if drive.rstrip(":").lower() == "d" and path.lower().endswith(".map"):
            return os.path.join(os.path.dirname(path), "[%s]" % self.letter(path))
        return path

    def text(self, text):
        """Replace map names in log text with labels such as [map A]. Leave cache names such as cache001.map alone."""
        return re.sub(r"[\w.-]+\.map\b", lambda m: m.group(0) if CACHE_RE.match(m.group(0)) else "[%s]" %
                      self.letter(m.group(0)), text, flags=re.IGNORECASE)
