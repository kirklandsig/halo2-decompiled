"""Measure processor use and host load. Choose processors for a run and reserve them where possible."""
import glob
import os
import re
import time

from measure.folders import OUT

# Per-processor counters in /proc/stat, up to the last one that contributes to the total.
CPU_FIELDS = ("user", "nice", "system", "idle", "iowait", "irq", "softirq", "steal")
IDLE, IO_WAIT = CPU_FIELDS.index("idle"), CPU_FIELDS.index("iowait")


def allowed():
    """The processors this process may use."""
    return sorted(os.sched_getaffinity(0))


def memory_nodes():
    """The host's processors by the memory they are nearest to."""
    nodes = []
    for path in sorted(glob.glob("/sys/devices/system/node/node[0-9]*/cpulist")):
        node = []
        with open(path) as f:
            for part in f.read().strip().split(","):
                first, _, last = part.partition("-")
                if first:
                    node += range(int(first), int(last or first) + 1)
        nodes.append(node)
    return nodes


def processor_times(text=None):
    """Return each processor's busy and total seconds from the /proc/stat text.
    Sum the first eight counters, from user time through steal time. The later guest
    counters repeat time already included in user and nice time.
    Busy time excludes idle time and time waiting for I/O."""
    if text is None:
        with open("/proc/stat") as f:
            text = f.read()
    hz = float(os.sysconf("SC_CLK_TCK"))
    out = {}
    for number, counts in re.findall(r"^cpu(\d+)\s+(.*)$", text, re.M):
        ticks = [int(x) for x in counts.split()[:len(CPU_FIELDS)]]
        total = sum(ticks)
        out[int(number)] = ((total - ticks[IDLE] - ticks[IO_WAIT]) / hz, total / hz)
    return out


def load():
    """The host's load, as text."""
    with open("/proc/loadavg") as f:
        return f.read().split()[0]


def quietest(before, after, count, free, nodes=()):
    """Choose COUNT processors from FREE with the least total busy time between BEFORE and AFTER.
    Keep them on one memory node if any node has enough eligible processors."""
    def busy(c):
        return after.get(c, (0, 0))[0] - before.get(c, (0, 0))[0]

    def busy_order(c):
        return busy(c), c

    groups = [sorted((c for c in node if c in free), key=busy_order) for node in nodes]
    groups = [g for g in groups if len(g) >= count] or [sorted(free, key=busy_order)]
    if len(groups[0]) < count:
        raise ValueError("%d processors asked for, and only %d allowed" % (count, len(groups[0])))
    return sorted(min((g[:count] for g in groups), key=lambda g: sum(busy(c) for c in g)))


def hold(folder, count, free, choose):
    """Return (chosen processors, open lock files by processor). Keep the files open for the duration of the run.
    Pass CHOOSE the processors we can lock, or all of FREE if we can lock fewer than COUNT."""
    import fcntl    # Windows has none; imported here so that it can import the rest of the module

    os.makedirs(folder, exist_ok=True)
    held = {}
    for c in free:
        f = open(os.path.join(folder, str(c)), "w")
        try:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            held[c] = f
        except OSError:
            f.close()
    chosen = choose(sorted(held) if len(held) >= count else free)
    for c in [c for c in held if c not in chosen]:
        held.pop(c).close()
    return chosen, held


def hold_quietest(count, seconds):
    """Chooses the COUNT least busy eligible processors over the next SECONDS and returns them with any locks held.
    Keeps them on one memory node if possible. If fewer than COUNT can be locked, all allowed processors are eligible."""
    before = processor_times()
    time.sleep(seconds)
    after, nodes = processor_times(), memory_nodes()
    return hold(os.path.join(OUT, "processors"), count, allowed(),
                lambda free: quietest(before, after, count, free, nodes))


def own_processors(free, count, number, nodes=()):
    """Return the set of COUNT processors for run NUMBER, starting with run zero.
    Take disjoint sets from the end of each node's list, last node first.
    Use the whole FREE list if no node can hold one set."""
    groups = [[c for c in node if c in free] for node in nodes]
    if not groups or max(len(g) for g in groups) < count:
        groups = [list(free)]
    sets = []
    for group in reversed(groups):
        _, leftover = divmod(len(group), count)
        for end in range(len(group), leftover, -count):
            sets.append(group[end - count:end])
    if number >= len(sets):
        raise ValueError("%d runs of %d processors need more than the host has" % (number + 1, count))
    return set(sets[number])
