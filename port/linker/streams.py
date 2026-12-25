"""A run's two output streams, read line by line as they come."""

import re
import sys
import threading
import time


class StreamLines(threading.Thread):
    """Reads one of a run's streams line by line as it comes: its bytes, and (seconds, line) of each that the pattern keep
    matches. each, set before the start, is called with every line."""

    each = None

    def __init__(self, stream, t0, keep=None):
        threading.Thread.__init__(self, daemon=True)
        self.stream, self.t0, self.keep = stream, t0, keep
        self.chunks, self.stamps = [], []

    def run(self):
        for line in iter(self.stream.readline, b""):
            self.chunks.append(line)
            if self.each is not None:
                self.each(line)
            if self.keep is not None:
                text = line.decode("latin-1").rstrip("\n")
                if self.keep.match(text):
                    self.stamps.append((time.monotonic() - self.t0, text))
        self.stream.close()

    def text(self):
        return b"".join(self.chunks)


def stream_readers(proc, t0):
    """The started readers of a run's standard output and error."""
    streams = (StreamLines(proc.stdout, t0), StreamLines(proc.stderr, t0, STAMPED_LINE_RE))
    streams[1].each = say_data_line
    for s in streams:
        s.start()
    return streams


DATA_LINE_START = b"port link: game data: "

# the lines of a run's standard error that run.txt gives with the second of the run they came in (the presses: what the game
# was given and when)
STAMPED_LINE_RE = re.compile(r"^port (?:link: pad|runtime: gamepad script): ")


def say_data_line(line):
    """Prints a line of the program's on the game's data as it comes (port/link/data_folder.c): a player with a file missing
    would else look at a black picture until the run's end."""
    if not line.startswith(DATA_LINE_START):
        return
    text = line.decode("utf-8", "replace").rstrip("\r\n")
    try:
        print(text)
    except UnicodeEncodeError:
        # a terminal without the letters of a folder's name
        print(text.encode("ascii", "backslashreplace").decode("ascii"))
    sys.stdout.flush()


class FileLines(object):
    """Calls each with every whole line that a file got since the last call, as a Windows run's errors come."""

    def __init__(self, path, each):
        self.path, self.each = path, each
        self.place, self.rest = 0, b""

    def __call__(self):
        try:
            with open(self.path, "rb") as f:
                f.seek(self.place)
                new = f.read()
        except OSError:
            return
        self.place += len(new)
        lines = (self.rest + new).split(b"\n")
        self.rest = lines.pop()
        for line in lines:
            self.each(line)
