"""What the player writes down of a session: docs/evening.md, "An evening, played by a program", has the files."""

import os
import shutil
import time

from person import addresses


def utc():
    return time.strftime("%H:%M:%S", time.gmtime())


def load():
    """The machine's load over the last minute."""
    with open("/proc/loadavg") as f:
        return f.read().split()[0]


class Notes:
    """The notes on GAME, in FOLDER. FRAME: the file into which the game writes its newest frame, or None."""

    def __init__(self, game, folder, frame):
        self.game, self.folder, self.frame = game, folder, frame
        os.makedirs(os.path.join(folder, "pictures"), exist_ok=True)
        self.events = self.table("events", "second", "utc", "what", "map", "tick", "state", "screens")
        self.stops = self.table(
            "stops", "second", "utc", "lap", "place", "map", "tick", "ticks a second",
            "buffers heard", "looping", "streams", "held", "buffers", "total streams",
            "own memory KB", "files", "threads", "mappings", "processor s", "load",
            "settings", "picture", "addresses MB", "largest free piece MB")
        self.rooms = self.table("room", "second", "utc", "addresses MB", "largest free piece MB", "pieces", "load")
        self.holds = self.table("holds", "second", "what holds the addresses", "size of a piece", "pieces", "MB")
        self.room_at = self.holds_at = float("-inf")
        self.now, self.lap, self.pictures = 0.0, 0, 0
        # said: the last snapshot written down. history: (second, tick, map) of each look in the last 12 seconds.
        self.said, self.history = None, []

    def table(self, name, *columns):
        """A new table in the run's folder, begun with its head line."""
        file = open(os.path.join(self.folder, name + ".tsv"), "w")
        file.write("\t".join(columns) + "\n")
        return file

    def note(self, what):
        """A line of events.tsv: WHAT happened, and where the game stands."""
        g = self.game
        self.events.write("%.1f\t%s\t%s\t%s\t%s\t%s\t%s\n" % (
            self.now, utc(), what, g.map or "-", g.tick, g.state, g.seen()))
        self.events.flush()

    def fault(self, what):
        """Write down that the game did not do what it should."""
        self.note("FAULT " + what)

    def measure_room(self):
        """Record address use every ten seconds. Break it down by kind every two minutes,
        or every 30 seconds when the largest free block is below 200 MB."""
        mappings = addresses.pieces(getattr(getattr(self.game, "memory", None), "pid", -1))
        if not mappings:
            return
        taken, free = addresses.room(mappings)
        self.room_at = self.now
        self.rooms.write("%.0f\t%s\t%d\t%d\t%d\t%s\n" % (self.now, utc(), taken, free, len(mappings), load()))
        self.rooms.flush()
        if self.now - self.holds_at >= (30 if free < 200 else 120):
            self.holds_at = self.now
            for (kind, size), (count, total) in sorted(addresses.kinds(mappings).items(), key=lambda k: -k[1][1]):
                self.holds.write("%.0f\t%s\t%s\t%d\t%.1f\n" % (self.now, kind, size, count, total / 2.0 ** 20))
            self.holds.flush()

    def look(self, now):
        """One look at the game; what has changed since the last one is written down."""
        self.now = now
        if now - self.room_at >= 10:
            self.measure_room()
        self.game.look()
        self.history = [h for h in self.history if h[0] > now - 12] + [(now, self.game.tick or 0, self.game.map)]

        snapshot = (self.game.seen(), self.game.state, self.game.map, self.game.paused, tuple(self.game.pads),
                    tuple(self.game.asked), tuple(self.game.slots))
        if snapshot != self.said:
            old, self.said = self.said, snapshot
            # note() already writes the first three fields in their own columns.
            more = [] if old is None else ["%s %s" % (name, new) for name, new, was in zip(
                ("paused", "pads", "asked back", "settings"), snapshot[3:], old[3:]) if new != was]
            self.note("see" + (": " + ", ".join(more) if more else ""))

    def rate(self):
        """Return ticks per second on the current map over the last 12 seconds.
        Return "-" for less than three seconds of samples or fewer ticks at the end than at the start."""
        run = [(second, tick) for second, tick, where in self.history if where == self.game.map]
        if len(run) < 2:
            return "-"
        start, first_tick = run[0]
        end, last_tick = run[-1]
        seconds = end - start
        if seconds < 3 or last_tick < first_tick:
            return "-"
        return "%.1f" % ((last_tick - first_tick) / seconds)

    def picture(self, place):
        """The game's newest frame kept as a picture of PLACE, when the run writes one: its name without .bmp, or "-"."""
        if not self.frame or not os.path.exists(self.frame):
            return "-"
        self.pictures += 1
        name = "%03d-%s" % (self.pictures, place.replace(" ", "-"))
        try:
            shutil.copyfile(self.frame, os.path.join(self.folder, "pictures", name + ".bmp"))
        except OSError:
            return "-"
        return name

    @staticmethod
    def words_of(slot):
        """Format look speed, inversion and vibration settings, or a dash for a signed-out player."""
        return "/".join(str(v) for v in slot) if slot else "-"

    def measure_at(self, place):
        """Record the measurements for PLACE in stops.tsv on each lap. Keep a copy of the frame if available."""
        g, pid = self.game, self.game.memory.pid
        settings = " ".join(self.words_of(slot) for slot in g.slots)
        words = ["%.0f" % self.now, utc(), self.lap, place, g.map or "-", g.tick, self.rate(),
                 *g.sounds(), *addresses.process(pid), load(),
                 settings, self.picture(place), *addresses.room(addresses.pieces(pid))]
        self.stops.write("\t".join(map(str, words)) + "\n")
        self.stops.flush()

    def state_words(self):
        """What the game says of its gamepads."""
        g = self.game
        return "pads %s asked %s paused %s dialogs %s" % (
            "".join("01"[p] for p in g.pads), "".join(str(a) for a in g.asked),
            g.paused, ["0x%x" % d for d in g.dialogs.values() if d is not None])
