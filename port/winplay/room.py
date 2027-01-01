"""port/winplay/room.py: track the run's use of the 32-bit address space.

A large allocation needs a contiguous free range. Record both the mapped space and the largest free range."""

ROOM_EVERY, ROOM_TOP = 60.0, 1 << 32    # minimum seconds between attempts; the end of the addresses


def read_room(pid):
    """(the MB of addresses a process holds, the MB of the largest free piece), or None when that cannot be read."""
    end = hole = taken = 0
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                start, stop = (int(x, 16) for x in line.split(None, 1)[0].split("-"))
                if start >= ROOM_TOP:
                    break
                stop = min(stop, ROOM_TOP)
                hole, end, taken = max(hole, start - end), max(end, stop), taken + stop - start
    except (OSError, ValueError):
        return None
    return (taken >> 20, max(hole, ROOM_TOP - end) >> 20) if end else None


class RoomLog:
    """The reads of a run, kept in the table at PATH."""

    def __init__(self, path, read=read_room):
        self.path, self.read, self.at, self.rows = path, read, None, []

    def poll(self, pid, second):
        if pid is None or (self.at is not None and second - self.at < ROOM_EVERY):
            return
        self.at, got = second, self.read(pid)
        if got is None:
            return
        self.rows.append([round(second, 1)] + list(got))
        with open(self.path, "a") as f:
            if len(self.rows) == 1:
                f.write("second\taddresses MB\tlargest free piece MB\n")
            f.write("%.1f\t%d\t%d\n" % tuple(self.rows[-1]))

    def summary(self):
        """Return {"reads": the number of samples, "lowest": the row whose largest free piece was the smallest, "last": the
        newest row}, or None without samples. A row is [run second, MB held, MB of the largest free piece]."""
        if not self.rows:
            return None
        return {"reads": len(self.rows), "lowest": min(self.rows, key=lambda q: q[2]), "last": self.rows[-1]}
