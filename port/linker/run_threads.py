"""Find where each Linux thread is running, who starts it and which fault signals it blocks.

Start with thread_snapshot for registers and stacks and thread_census for thread origins
and signal masks. The link checks tell whether the program intercepts thread creation.
The census combines the program's thread table, when available, with readings from /proc."""

import collections
import os
import re
import signal
import struct
import time

from .common import plural
from .objects import STRONG_TYPES, data_symbols, nm_definitions


# At the time limit the threads are read from /proc: what each waits in, and this much of its stack from the stack pointer up,
# since a waiting thread has the libraries' and the device's frames above the game's.
THREAD_STACK_BYTES = 16384
SNAPSHOT_TRIES = 25
WAITID_POLL_SECONDS = 0.0005
THREAD_STATE_POLL_SECONDS = 0.002
# The system calls of a 32-bit x86 program in which a thread waits: their numbers, their names, and what the thread does
WAIT_CALLS = (
    (3, "read", "reading"), (4, "write", "writing"), (29, "pause", "paused"),
    (7, "waitpid", "waiting for a child"), (114, "wait4", "waiting for a child"),
    (162, "nanosleep", "sleeping"), (267, "clock_nanosleep", "sleeping"), (407, "clock_nanosleep_time64", "sleeping"),
    (168, "poll", "polling"), (309, "ppoll", "polling"), (414, "ppoll_time64", "polling"),
    (142, "_newselect", "waiting on files"), (308, "pselect6", "waiting on files"),
    (413, "pselect6_time64", "waiting on files"), (256, "epoll_wait", "waiting on events"),
    (240, "futex", "waiting (a futex)"), (422, "futex_time64", "waiting (a futex)"))
WAIT_WORDS = {number: words for number, _, words in WAIT_CALLS}


def linux_thread_state(call, stopped):
    """Describe a thread by its system call. call is None for a thread that was running when it was read,
    and -1 for one that was stopped while it ran its own code. stopped gives the report's words for the second."""
    if call is None:
        return "running"
    if call == -1:
        return stopped
    return WAIT_WORDS.get(call, "in system call %d" % call)


def read_thread_ids(pid):
    """Read the process's thread IDs in directory order. Raises OSError when /proc cannot list them,
    which ends stand_still at once."""
    return (int(t) for t in os.listdir("/proc/%d/task" % pid))


def thread_ids(pid):
    """Return the process's thread IDs in order, or an empty list if /proc cannot supply them."""
    try:
        return sorted(read_thread_ids(pid))
    except (OSError, ValueError):
        return []


def thread_snapshot(pid, nbytes=THREAD_STACK_BYTES):
    """Read the child's threads from /proc. Each row holds
    (thread id, is main, system call number, stack pointer, instruction pointer, stack bytes).
    For a running thread the three numbers after is main are None and the stack is empty.
    nbytes is a byte count or a function of (is main, stack pointer) that returns one."""
    snaps = []
    tids = thread_ids(pid)
    if not tids:
        return snaps
    try:
        mem = os.open("/proc/%d/mem" % pid, os.O_RDONLY)
    except OSError:
        mem = None
    for tid in tids:
        try:
            with open("/proc/%d/task/%d/syscall" % (pid, tid)) as f:
                sc = f.read().split()
        except OSError:
            continue
        if len(sc) < 3 or sc[0] == "running":
            snaps.append((tid, tid == pid, None, None, None, b""))
            continue
        try:
            nr, sp, pc = int(sc[0]), int(sc[-2], 16), int(sc[-1], 16)
        except ValueError:
            continue
        data = b""
        if mem is not None:
            try:
                # one read, which ends early at the first page not mapped
                data = os.pread(mem, nbytes(tid == pid, sp) if callable(nbytes) else nbytes, sp)
            except (OSError, ValueError, OverflowError):
                pass
        snaps.append((tid, tid == pid, nr, sp, pc, data))
    if mem is not None:
        os.close(mem)
    return snaps


# The memory map identifies addresses outside the program. Keep the last successful read
# because /proc loses the map when the process exits. MAPS_INTERVAL is in seconds.
MAPS_INTERVAL = 0.5
MAPS_RE = re.compile(r"^([0-9a-f]+)-([0-9a-f]+) (\S{4}) ([0-9a-f]+) \S+ \d+\s*(.*)$")


def read_maps(pid):
    """[(first, end, permissions, file offset, path or '')] of a running process's mappings, or [] when /proc cannot be read."""
    got = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                m = MAPS_RE.match(line.rstrip("\n"))
                if m:
                    got.append((int(m.group(1), 16), int(m.group(2), 16), m.group(3), int(m.group(4), 16),
                                m.group(5).strip()))
    except (OSError, ValueError):
        return []
    return got


# port/link/thread_start.c tries to give each thread an alternate signal stack to report stack overflows.
# --wrap catches the port's calls to pthread_create. Exporting pthread_create catches calls from libraries.
# progress.tsv counts threads started and stacks supplied separately for each group.
THREAD_WRAP = "pthread_create"
THREAD_ENTRY, THREAD_REAL = "__wrap_" + THREAD_WRAP, "__real_" + THREAD_WRAP
THREAD_COUNTERS = ("port_link_threads_started", "port_link_threads_given")
THREAD_LABELS = ("threads the port's code started", "of them given the runtime's alternate stack")
THREAD_LIBRARY_COUNTERS = ("port_link_library_threads_started", "port_link_library_threads_given")
THREAD_LIBRARY_LABELS = ("threads the host's libraries started", "of those given the runtime's alternate stack")
THREAD_EXPORT_FLAG = "-Wl,--export-dynamic-symbol=" + THREAD_WRAP


def defines_symbol(tables, name):
    """Return whether any object has a strong definition of name."""
    return any(n == name and kind in STRONG_TYPES for symbols in tables.values() for n, kind, _ in symbols)


def thread_wrap_on(tables):
    """Whether an object of the link defines THREAD_ENTRY, so that THREAD_WRAP is wrapped. tables: {object: its symbols}."""
    return defines_symbol(tables, THREAD_ENTRY)


def thread_library_on(tables):
    """Whether an object of the link defines THREAD_WRAP itself, which the program then exports for the libraries' starts."""
    return defines_symbol(tables, THREAD_WRAP)


def image_exports(image, name):
    """Whether a program's dynamic symbol table defines a name.
    Check every kind of export afresh. dynamic_symbols caches function names by path across relinks."""
    for parts in nm_definitions(image, "-D"):
        if parts and parts[-1].split("@")[0] == name:
            return True
    return False


# port/link/thread_start.c records the kernel thread id and the flags below. port/link/start.cpp
# calls it for the main thread. THREAD_TABLE_TAKEN counts attempts even after the table fills.
# Threads started internally by the C library can bypass this table.
# The flags say who started the thread (THREAD_PORT, THREAD_LIBRARY) or that it is the main one (THREAD_MAIN).
# THREAD_GIVEN: it has an alternate signal stack, which may already be in place.
# THREAD_OPENED: it started with a fault signal blocked,
# and port/link/thread_start.c let the signal in before the thread's own work began.
THREAD_TABLE, THREAD_TABLE_TAKEN = "port_link_thread_rows", "port_link_thread_rows_taken"
THREAD_ROW_COUNT = struct.Struct("<I")
THREAD_ROW = struct.Struct("<iI")
THREAD_PORT, THREAD_LIBRARY, THREAD_MAIN, THREAD_GIVEN, THREAD_OPENED = 1, 2, 4, 8, 16

# Then a bit each, THREAD_BLOCKED << i, for the CENSUS_FAULT_SIGNALS unblocked at thread start.
# The main thread records none of these bits.
THREAD_BLOCKED = 32

# A blocked fault signal can end the process without a handler. A handler can also block its
# signal briefly. Read the mask again to distinguish a lasting block from a temporary one:
# at most CENSUS_MASK_READS times in all, CENSUS_MASK_GAP seconds apart.
CENSUS_MASK_READS, CENSUS_MASK_GAP = 5, 0.01
CENSUS_FAULT_SIGNALS = ((int(signal.SIGSEGV), "a bad address"), (int(signal.SIGBUS), "a bus error"),
                 (int(signal.SIGILL), "an illegal instruction"), (int(signal.SIGFPE), "an arithmetic fault"))


def thread_table(image):
    """Where a program's threads' table lies: {address, rows (how many it has room for), taken (its counter's address)}, or
    None."""
    got = {name: (address, size) for address, size, name in data_symbols(image)
           if name in (THREAD_TABLE, THREAD_TABLE_TAKEN)}
    if THREAD_TABLE not in got or THREAD_TABLE_TAKEN not in got:
        return None
    address, size = got[THREAD_TABLE]
    taken, _ = got[THREAD_TABLE_TAKEN]
    return {"address": address, "rows": size // THREAD_ROW.size, "taken": taken}


def read_thread_table(pid, table):
    """Return flags by thread ID and the attempted row count, or ({}, None) if the table is unavailable."""
    if not table:
        return {}, None
    try:
        with open("/proc/%d/mem" % pid, "rb") as mem:
            mem.seek(table["taken"])
            taken, = THREAD_ROW_COUNT.unpack(mem.read(THREAD_ROW_COUNT.size))
            n = min(taken, table["rows"])
            mem.seek(table["address"])
            data = mem.read(n * THREAD_ROW.size) if n else b""
    except (OSError, ValueError, OverflowError, struct.error):
        return {}, None
    rows = {}
    for i in range(len(data) // THREAD_ROW.size):
        tid, flags = THREAD_ROW.unpack_from(data, i * THREAD_ROW.size)
        if tid > 0:
            rows[tid] = flags
    return rows, taken


def read_blocked_signals(pid, tid):
    """Return the fault signals blocked by this thread, or None if its status cannot be read."""
    try:
        with open("/proc/%d/task/%d/status" % (pid, tid)) as f:
            status = f.read()
    except OSError:
        return None
    match = re.search(r"^SigBlk:\s*([0-9a-fA-F]+)", status, re.M)
    mask = int(match.group(1), 16) if match else 0
    return {n for n, _ in CENSUS_FAULT_SIGNALS if mask >> (n - 1) & 1}


def read_live_threads(pid, rows):
    """Collect the name, table flags and first signal mask for each thread with a readable name and status."""
    threads = {}
    for tid in thread_ids(pid):
        try:
            with open("/proc/%d/task/%d/comm" % (pid, tid)) as f:
                name = f.read().strip()
        except OSError:
            continue
        first = read_blocked_signals(pid, tid)
        if first is None:
            continue
        threads[tid] = {"name": name, "blocked": first, "seen": set(first), "flags": rows.get(tid)}
    return threads


def classify_thread_masks(pid, threads):
    """Recheck threads while any fault signal has stayed blocked through every successful reading."""
    for _ in range(CENSUS_MASK_READS - 1):
        again = [tid for tid, t in threads.items() if t["blocked"]]
        if not again:
            break
        time.sleep(CENSUS_MASK_GAP)
        for tid in again:
            got = read_blocked_signals(pid, tid)
            if got is not None:
                threads[tid]["blocked"] &= got
                threads[tid]["seen"] |= got
    for t in threads.values():
        intermittent = t.pop("seen") - t["blocked"]
        t["intermittently_blocked"] = [n for n, _ in CENSUS_FAULT_SIGNALS if n in intermittent]
        t["blocked"] = [n for n, _ in CENSUS_FAULT_SIGNALS if n in t["blocked"]]


def thread_census(pid, table=None):
    """Report who started each live thread when known and which fault signals it blocks.
    blocked lists signals blocked in every successful read, intermittently_blocked those blocked in only some.
    flags holds the thread's table bits or None. taken counts attempted rows or is None.
    read is the number of distinct positive thread IDs read from the table."""
    rows, taken = read_thread_table(pid, table)
    threads = read_live_threads(pid, rows)
    classify_thread_masks(pid, threads)
    return {"pid": pid, "threads": threads, "taken": taken, "read": len(rows)}


def startup_signals(flags):
    """Name the fault signals blocked when the thread started, in table order."""
    return ", ".join(name for i, (_, name) in enumerate(CENSUS_FAULT_SIGNALS) if flags & (THREAD_BLOCKED << i))


def missing_thread_rows(census):
    """Return true when fewer distinct thread IDs were read than rows attempted, as when the table fills."""
    taken = census.get("taken")
    return taken is not None and census.get("read", taken) < taken


def census_thread_words(census, tid):
    """One thread's words for run.txt: whose it is, its alternate stack, the fault signals it blocks."""
    t = (census or {}).get("threads", {}).get(tid)
    if t is None:
        return ""
    pid, flags = census["pid"], t["flags"]
    names = dict(CENSUS_FAULT_SIGNALS)
    blocked = "blocks %s" % ", ".join(names[n] for n in t["blocked"]) if t["blocked"] else \
        "lets the fault signals in"
    if t.get("intermittently_blocked"):
        blocked += " (%s blocked in a read of its mask but not in every one: a handler of it running then)" % \
            ", ".join(names[n] for n in t["intermittently_blocked"])
    if census.get("taken") is None:
        # no threads' table read: whose it is, and its stack, not known
        return "named %s; %s" % (t["name"] or "(none)", blocked)
    if flags is None:
        if tid == pid:
            whose = "the main thread, no row in the threads' table"
        elif missing_thread_rows(census):
            whose = "no row in the threads' table"
        else:
            whose = "started past the image's thread start (no row in the threads' table)"
        stack = "its alternate stack not known"
    else:
        whose = "the main thread" if flags & THREAD_MAIN else "a host library's" if flags & THREAD_LIBRARY \
            else "the port's code's"
        stack = "the runtime's alternate stack" if flags & THREAD_GIVEN else "no alternate stack"
    if flags is not None and flags & THREAD_OPENED:
        blocked += " (started blocking %s; its beginning let them in)" % startup_signals(flags)
    return "%s, named %s; %s; %s" % (whose, t["name"] or "(none)", stack, blocked)


def census_summary(census):
    """run.txt's line on the threads: whose they are, how many have the alternate stack, how many block a fault signal."""
    threads = census.get("threads") if census else None
    if not threads:
        return ""
    pid = census["pid"]
    if census.get("taken") is None:
        return "%d threads at the time limit, %d of them blocking a fault signal; no threads' table read (the " \
            "image has none, or it could not be read), so whose each is and which have the alternate stack are " \
            "not known" % (len(threads), sum(1 for t in threads.values() if t["blocked"]))
    groups = collections.defaultdict(list)
    for tid, thread in threads.items():
        flags = thread["flags"]
        if tid == pid:
            kind = "main"
        elif flags is None:
            kind = "unrecorded"
        else:
            kind = "library" if flags & THREAD_LIBRARY else "port"
        groups[kind].append(thread)
    words = {"main": "the main thread", "port": "of the port's code", "library": "of the host's libraries",
             "unrecorded": "started past the image's thread start (the C library's own, by its inner name)"}
    if missing_thread_rows(census):
        words["unrecorded"] = "with no row in the threads' table"
    parts = []
    for kind, label in words.items():
        group = groups[kind]
        if not group and kind != "unrecorded":
            continue
        given = sum(1 for t in group if t["flags"] is not None and t["flags"] & THREAD_GIVEN)
        blocked = sum(1 for t in group if t["blocked"])
        if kind == "unrecorded":
            parts.append("%d %s%s" % (len(group), label, ", %d of them blocking a fault signal" % blocked if group else ""))
        elif kind == "main":
            parts.append("%s %s%s" % (label, "with the runtime's alternate stack" if given else
                                     "with no alternate stack" if threads[pid]["flags"] is not None
                                     else "(no row in the threads' table)", ", blocking a fault signal"
                                     if blocked else ""))
        else:
            parts.append("%d %s, %d with the runtime's alternate stack%s" % (
                len(group), label, given, ", %d blocking a fault signal" % blocked if blocked else ""))
    opened = [t["flags"] for t in threads.values() if t["flags"] is not None and t["flags"] & THREAD_OPENED]
    shapes = collections.Counter(startup_signals(flags) for flags in opened)
    taken = census.get("taken")
    intermittently_blocked = sum(1 for t in threads.values() if t.get("intermittently_blocked"))
    return "%d threads at the time limit: %s; %d started with a fault signal blocked and let in at their " \
        "beginning%s;%s the threads' table: %d row%s attempted" % (
            len(threads), ", ".join(parts), len(opened), " (%s)" % "; ".join(
                "%d blocking %s" % (n, shape) for shape, n in shapes.most_common()) if opened else "",
            " %d with a fault signal blocked in some successful reads of its mask but not all " \
            "(a handler of it running then);" % intermittently_blocked if intermittently_blocked else "", taken, plural(taken))


# In /proc/<pid>/task/<tid>/stat the single state letter follows the final ") " of the thread name.
STATE_AFTER_NAME = 2
STOPPED_STATES = ("T", "t")  # Stopped by a signal or by a tracer.


def stand_still(pid, seconds=1.0):
    """Wait up to seconds for SIGSTOP to take effect. Try waitid for a child process.
    If waitid fails, check each thread's state in /proc."""
    until = time.monotonic() + seconds
    try:
        while os.waitid(os.P_PID, pid, os.WSTOPPED | os.WNOWAIT | os.WNOHANG) is None:
            if time.monotonic() > until:
                return
            time.sleep(WAITID_POLL_SECONDS)
        return
    except OSError:
        pass
    while time.monotonic() < until:
        try:
            states = []
            for tid in read_thread_ids(pid):
                with open("/proc/%d/task/%d/stat" % (pid, tid)) as f:
                    st = f.read()
                states.append(st[st.rindex(")") + STATE_AFTER_NAME])
        except (OSError, ValueError):
            return
        if states and all(state in STOPPED_STATES for state in states):
            return
        time.sleep(THREAD_STATE_POLL_SECONDS)


def stop_and_snapshot(pid, snap):
    """Stop the process briefly to fill gaps in snap, then resume it.
    Replace only rows where the first snapshot missed the registers and the second found them."""
    try:
        os.kill(pid, signal.SIGSTOP)
    except OSError:
        return snap
    try:
        stand_still(pid)
        again = {t[0]: t for t in thread_snapshot(pid) if t[2] is not None}
    finally:
        try:
            os.kill(pid, signal.SIGCONT)
        except OSError:
            pass
    return [again.get(t[0], t) if t[2] is None else t for t in snap]
