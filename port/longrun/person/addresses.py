"""What a process holds: its memory, files and threads, and where the addresses of a 32-bit program go."""

import os

# Index from the first field after the process name's closing parenthesis in /proc/PID/stat.
STAT_USER_TICKS, STAT_SYSTEM_TICKS = 11, 12
CPU_TICKS_PER_SECOND = 100        # Assumed for the Linux hosts running these tests.
SIZES = ((64 << 10, "to 64 KB"), (1 << 20, "to 1 MB"), (4 << 20, "to 4 MB"), (32 << 20, "to 32 MB"), (1 << 32, "more"))


def process(pid):
    """Return [anonymous resident memory plus swap in KB, open descriptors, threads, mappings, CPU seconds].
    Return five "-" entries if the process cannot be read."""
    try:
        status = {}
        with open("/proc/%d/status" % pid) as f:
            for line in f:
                key, _, value = line.partition(":")
                status[key] = (value.split() or ["0"])[0]
        with open("/proc/%d/stat" % pid) as f:
            stat = f.read().rsplit(")", 1)[1].split()
        with open("/proc/%d/maps" % pid) as f:
            maps = sum(1 for _ in f)
        ticks = int(stat[STAT_USER_TICKS]) + int(stat[STAT_SYSTEM_TICKS])
        return [int(status["RssAnon"]) + int(status.get("VmSwap", 0)),
                len(os.listdir("/proc/%d/fd" % pid)), int(status["Threads"]),
                maps, ticks // CPU_TICKS_PER_SECOND]
    except (OSError, KeyError, IndexError, ValueError):
        return ["-"] * 5


def pieces(pid):
    """A 32-bit program's addresses as it holds them now: [(start, end, access, file or "")], in order, below 4 GB."""
    mappings = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                part = line.split(None, 5)
                start, end = (int(x, 16) for x in part[0].split("-"))
                if start < 2 ** 32:
                    mappings.append((start, end, part[1], part[5].strip() if len(part) > 5 else ""))
    except (OSError, ValueError):
        pass
    return mappings


def room(mappings):
    """(MB of addresses taken, MB of the largest free piece) of pieces()."""
    end = hole = taken = 0
    for start, stop, _, _ in mappings:
        hole, end, taken = max(hole, start - end), max(end, stop), taken + stop - start
    return taken >> 20, max(hole, 2 ** 32 - end) >> 20


def kinds(mappings):
    """Group mappings by kind and size range. Return {(kind, size range): (count, total bytes)}.
    File names help determine the kind but do not appear in the result."""
    out = {}
    for start, stop, access, name in mappings:
        if name.startswith("["):
            kind = "the first heap" if name == "[heap]" else "the stack and the system's own"
        elif name:
            if ".so" in name or name.endswith((".dll", ".exe", ".elf", ".drv", ".sys")):
                kind = "libraries and programs"
            elif name.startswith(("/dev/shm", "/memfd:", "/SYSV")):
                kind = "shared memory"
            else:
                kind = "other files"
        elif "x" in access:
            kind = "code made at run time"
        elif access.startswith("---"):
            kind = "held, not used"
        else:
            kind = "memory"
        size = next(word for most, word in SIZES if stop - start <= most)
        count, total = out.get((kind, size), (0, 0))
        out[kind, size] = count + 1, total + stop - start
    return out
