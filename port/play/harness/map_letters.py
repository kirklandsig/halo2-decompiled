"""Map files named by letter: map A, map B and so on, in the order runs first opened them. The key, name to letter,
stays under build/play."""
import os
import re
import time

from harness import PLAY_OUT

LETTERS_FILE = os.path.join(PLAY_OUT, "map-letters.tsv")
# the copies of the maps that the game's start-up makes on its cache drives: their name is the game's own
# (src/cache_file_cleanup.cpp)
CACHE_RE = re.compile(r"^cache\d+\.map$", re.IGNORECASE)
# how long a run waits for the key's lock, and the age at which a lock is taken to be left by a run that was killed: it
# is held for one short write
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
    """Two runs started together letter the same maps at the same moment: a new letter is given under this lock, a
    folder beside the key, which os.mkdir makes for one process only."""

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
                    continue                # (let go of meanwhile)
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
    """The key as it is in its file, which runs side by side share. A name not in it yet is looked for there again under
    the lock, and gets the letter after the last one in use."""

    def __init__(self, path=LETTERS_FILE):
        self.path, self.key = path, {}
        self.last = -1                      # the highest letter the file gives, to any line
        self.read()

    def read(self):
        """The key's file as it is now. A name given twice keeps its first letter, and no later map gets either."""
        if not os.path.exists(self.path):
            return
        with open(self.path) as f:
            for line in f:
                label, _, name = line.rstrip("\n").partition("\t")
                if name and "\t" not in name and label_index(label) >= 0:
                    self.key.setdefault(name, label)
                    self.last = max(self.last, label_index(label))

    def letter(self, name):
        """A map file's words, "map A"."""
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
        """A drive's path with its map file named by letter. Only d:, the user's data, holds the game's maps."""
        if drive.rstrip(":").lower() == "d" and path.lower().endswith(".map"):
            return os.path.join(os.path.dirname(path), "[%s]" % self.letter(path))
        return path

    def text(self, text):
        """Free text with every map file's name in it replaced, but for the game's own cache copies'."""
        return re.sub(r"[\w.-]+\.map\b", lambda m: m.group(0) if CACHE_RE.match(m.group(0)) else "[%s]" %
                      self.letter(m.group(0)), text, flags=re.IGNORECASE)
