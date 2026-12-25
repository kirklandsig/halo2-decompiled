"""How busy a run's threads were, by the host's own counts (the sampler's thread rows, every two seconds)."""
import os

DEVICE_THREADS = "host device threads (llvmpipe)"
AT_WORK = 0.01                  # a thread busier than this share of the time is at work
TICKS = os.sysconf("SC_CLK_TCK") if hasattr(os, "sysconf") else 100


def is_device_thread(name):
    return name.startswith("llvmpipe")


def group_of(thread, name, main_thread):
    """The group the tables count a thread in: the main one, the host device's together, the others by name."""
    if thread == main_thread:
        return "main thread"
    return DEVICE_THREADS if is_device_thread(name) else "thread %s" % name


def device_processors(threads, a, b):
    """The processors the host device's threads had from A to B seconds. They block the sampler's signal, so only
    these counts tell of them."""
    def at(rows, second):
        before = [ticks for ms, ticks, _ in rows if ms / 1000.0 <= second]
        return before[-1] if before else 0
    ticks = [at(t["rows"], b) - at(t["rows"], a) for t in threads.values() if is_device_thread(t["name"])]
    return sum(n / float(TICKS) for n in ticks) / (b - a) if b > a else 0.0


def threads_busy(threads, a, b, ticks=TICKS):
    """[(thread, name, busy, waiting)] of A to B seconds, the busiest first: the shares of the time from the thread's
    first row in that part to its last in which it ran, and in which it was ready to run but had no processor (None
    where the rows have no such count). A thread with fewer than two rows there is left out."""
    out = []
    for thread, t in threads.items():
        rows = [r for r in t["rows"] if a * 1000 <= r[0] <= b * 1000]
        if len(rows) < 2 or rows[-1][0] <= rows[0][0]:
            continue
        (first_ms, first_ticks, first_wait), (last_ms, last_ticks, last_wait) = rows[0], rows[-1]
        seconds = (last_ms - first_ms) / 1000.0
        waiting = None if first_wait is None or last_wait is None else (last_wait - first_wait) / 1000.0 / seconds
        out.append((thread, t["name"], (last_ticks - first_ticks) / float(ticks) / seconds, waiting))
    return sorted(out, key=lambda r: (-r[2], r[0]))


def busy_groups(busy, main_thread):
    """threads_busy's rows by group: [(group, threads at work, threads, processors in all, least, mean, most, mean
    waiting share)], most processors first. The shares are of the threads at work alone; the waiting one is None where
    one of them has no count."""
    groups = {}
    for thread, name, share, waiting in busy:
        groups.setdefault(group_of(thread, name, main_thread), []).append((share, waiting))
    out = []
    for group, pairs in groups.items():
        at_work = [(share, waiting) for share, waiting in pairs if share > AT_WORK]
        shares, waits = [s for s, _ in at_work] or [0.0], [w for _, w in at_work]
        out.append((group, len(at_work), len(pairs), sum(shares), min(shares), sum(shares) / len(shares), max(shares),
                    sum(waits) / len(waits) if waits and None not in waits else None))
    return sorted(out, key=lambda r: (-r[3], r[0]))
