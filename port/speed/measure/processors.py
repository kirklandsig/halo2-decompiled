"""Which of the host's processors a run is held to."""
import fcntl
import glob
import os
import re
import time

from measure.folders import OUT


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
    """{processor: (seconds at work, seconds of all)}, from /proc/stat's TEXT."""
    if text is None:
        with open("/proc/stat") as f:
            text = f.read()
    hz = float(os.sysconf("SC_CLK_TCK"))
    out = {}
    for number, counts in re.findall(r"^cpu(\d+)\s+(.*)$", text, re.M):
        ticks = [int(x) for x in counts.split()[:8]]
        out[int(number)] = ((sum(ticks) - ticks[3] - ticks[4]) / hz, sum(ticks) / hz)        # (3 and 4 are idle)
    return out


def load():
    """The host's load, as text."""
    with open("/proc/loadavg") as f:
        return f.read().split()[0]


def quietest(before, after, count, free, nodes=()):
    """The COUNT processors of FREE least at work between two looks, all of one memory of NODES where one has as many;
    the memory whose choice is the quietest is taken."""
    def busy(c):
        return after.get(c, (0, 0))[0] - before.get(c, (0, 0))[0]
    groups = [sorted((c for c in node if c in free), key=lambda c: (busy(c), c)) for node in nodes]
    groups = [g for g in groups if len(g) >= count] or [sorted(free, key=lambda c: (busy(c), c))]
    if len(groups[0]) < count:
        raise ValueError("%d processors asked for, and only %d allowed" % (count, len(groups[0])))
    return sorted(min((g[:count] for g in groups), key=lambda g: sum(busy(c) for c in g)))


def hold(folder, count, free, choose):
    """(CHOOSE's processors for COUNT of FREE, the open files that keep them from the next run): two runs that begin in
    the same second would find the same ones quiet. Where the others leave too few, all of FREE are to choose from."""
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
    """hold's answer for the COUNT processors least at work over the next SECONDS."""
    before = processor_times()
    time.sleep(seconds)
    after, nodes = processor_times(), memory_nodes()
    return hold(os.path.join(OUT, "processors"), count, allowed(), lambda free: quietest(before, after, count, free, nodes))


def own_processors(free, count, number, nodes=()):
    """The processors of run NUMBER of several at once: COUNT of FREE, the last ones first, each run's its own and
    beside one memory of NODES where they fit."""
    groups = [[c for c in node if c in free] for node in nodes]
    if not groups or max(len(g) for g in groups) < count:
        groups = [list(free)]
    sets = [g[len(g) - count * (k + 1):len(g) - count * k] for g in reversed(groups) for k in range(len(g) // count)]
    if number >= len(sets):
        raise ValueError("%d runs of %d processors need more than the host has" % (number + 1, count))
    return set(sets[number])
