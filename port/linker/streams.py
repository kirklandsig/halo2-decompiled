"""A run's two output streams, read line by line as they come."""

import re
import sys
import threading
import time


class StreamLines(threading.Thread):
    """Read one stream in a thread. chunks holds every line as bytes. stamps holds (seconds since t0, decoded line)
    for lines matching keep. The attribute on_line is None or a function that is called with every line as bytes. Set it before
    the thread starts, or it may miss lines."""

    on_line = None

    def __init__(self, stream, t0, keep=None):
        threading.Thread.__init__(self, daemon=True)
        self.stream, self.t0, self.keep = stream, t0, keep
        self.chunks, self.stamps = [], []

    def run(self):
        for line in iter(self.stream.readline, b""):
            self.chunks.append(line)
            if self.on_line is not None:
                self.on_line(line)
            if self.keep is not None:
                text = line.decode("latin-1").rstrip("\n")
                if self.keep.match(text):
                    self.stamps.append((time.monotonic() - self.t0, text))
        self.stream.close()

    def joined_bytes(self):
        return b"".join(self.chunks)


def stream_readers(proc, t0):
    """The started readers of a run's standard output and error."""
    streams = (StreamLines(proc.stdout, t0), StreamLines(proc.stderr, t0, STAMPED_LINE_RE))
    streams[1].on_line = say_data_line
    for s in streams:
        s.start()
    return streams


DATA_LINE_START = b"port link: game data: "

# Record when pad and gamepad script messages arrive on standard error.
STAMPED_LINE_RE = re.compile(r"^port (?:link: pad|runtime: gamepad script): ")


def say_data_line(line):
    """Print game data messages immediately so a player with a missing file knows why the screen is black."""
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
    """Read the new bytes of a Windows run's error file whenever the object is called. The function given as on_line is called
    with every complete line, without its newline. A partial line is saved for the next call."""

    def __init__(self, path, on_line):
        self.path, self.on_line = path, on_line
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
            self.on_line(line)
