"""Find where each Linux thread is running, who starts it and which fault signals it blocks.

Start with thread_snapshot for registers and stacks and thread_census for thread origins
and signal masks. The link checks tell whether the program intercepts thread creation.
The census combines the program's thread table, when available, with readings from /proc."""

import collections
import os
import re
import signal
import struct
import subprocess
import time

from .common import find_tool
from .objects import STRONG_TYPES


# At the time limit the threads are read from /proc: what each waits in, and this much of its stack from the stack pointer up,
# since a waiting thread has the libraries' and the device's frames above the game's.
THREAD_STACK_BYTES = 16384
SNAPSHOT_TRIES = 25
# what a thread in one of these 32-bit system calls does, in words
WAIT_WORDS = {240: "waiting (a futex)", 422: "waiting (a futex)", 267: "sleeping", 407: "sleeping",
              162: "sleeping", 168: "polling", 414: "polling", 309: "polling", 142: "waiting on files",
              308: "waiting on files", 413: "waiting on files", 3: "reading", 4: "writing",
              7: "waiting for a child", 114: "waiting for a child", 256: "waiting on events",
              29: "paused"}


def thread_ids(pid):
    """Return the process's thread IDs in order, or an empty list if /proc cannot supply them."""
    try:
        return sorted(int(t) for t in os.listdir("/proc/%d/task" % pid))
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
# because /proc loses the map when the process exits.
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
    """Whether a program's dynamic symbol table defines a name."""
    p = subprocess.run([find_tool("nm") or "nm", "-D", "--defined-only", str(image)], capture_output=True,
                       text=True, errors="replace")
    return any(l.split()[-1].split("@")[0] == name for l in p.stdout.splitlines() if l.split())


# port/link/thread_start.c records the kernel thread id and the flags below. port/link/start.cpp
# calls it for the main thread. THREAD_TABLE_TAKEN counts attempts even after the table fills.
# Threads started internally by the C library can bypass this table.
THREAD_TABLE, THREAD_TABLE_TAKEN = "port_link_thread_rows", "port_link_thread_rows_taken"
THREAD_ROW = struct.Struct("<iI")
THREAD_PORT, THREAD_LIBRARY, THREAD_MAIN, THREAD_GIVEN, THREAD_OPENED = 1, 2, 4, 8, 16

# then a bit each, THREAD_BLOCKED << i, for the CENSUS_FAULT_SIGNALS a thread was started with blocked
THREAD_BLOCKED = 32

# A blocked fault signal can end the process without a handler. A handler can also block its
# signal briefly. Read the mask again to distinguish a lasting block from a temporary one.
CENSUS_MASK_READS, CENSUS_MASK_GAP = 5, 0.01
CENSUS_FAULT_SIGNALS = ((int(signal.SIGSEGV), "a bad address"), (int(signal.SIGBUS), "a bus error"),
                 (int(signal.SIGILL), "an illegal instruction"), (int(signal.SIGFPE), "an arithmetic fault"))


def thread_table(image):
    """Where a program's threads' table lies: {address, rows (how many it has room for), taken (its counter's address)}, or
    None."""
    p = subprocess.run([find_tool("nm") or "nm", "-S", str(image)], capture_output=True, text=True,
                       errors="replace")
    got = {}
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3] in (THREAD_TABLE, THREAD_TABLE_TAKEN):
            got[parts[3]] = (int(parts[0], 16), int(parts[1], 16))
    if THREAD_TABLE not in got or THREAD_TABLE_TAKEN not in got:
        return None
    return {"address": got[THREAD_TABLE][0], "rows": got[THREAD_TABLE][1] // THREAD_ROW.size,
            "taken": got[THREAD_TABLE_TAKEN][0]}


def thread_census(pid, table=None):
    """Reports who started each live thread when known and which fault signals it blocks.
    In threads, blocked lists signals blocked in every successful read, passing those blocked in only some.
    what holds the thread's table flags or None. taken is the table counter or None.
    read is the number of distinct positive thread IDs read from the table."""
    rows, taken = {}, None
    if table:
        try:
            with open("/proc/%d/mem" % pid, "rb") as mem:
                mem.seek(table["taken"])
                taken = struct.unpack("<I", mem.read(4))[0]
                n = min(taken, table["rows"])
                mem.seek(table["address"])
                data = mem.read(n * THREAD_ROW.size) if n else b""
            for i in range(len(data) // THREAD_ROW.size):
                tid, what = THREAD_ROW.unpack_from(data, i * THREAD_ROW.size)
                if tid > 0:
                    rows[tid] = what
        except (OSError, ValueError, OverflowError, struct.error):
            taken, rows = None, {}

    def faults_blocked(tid):
        try:
            with open("/proc/%d/task/%d/status" % (pid, tid)) as f:
                status = f.read()
        except OSError:
            return None
        m = re.search(r"^SigBlk:\s*([0-9a-fA-F]+)", status, re.M)
        mask = int(m.group(1), 16) if m else 0
        return set(n for n, _ in CENSUS_FAULT_SIGNALS if mask >> (n - 1) & 1)

    threads = {}
    for tid in thread_ids(pid):
        try:
            with open("/proc/%d/task/%d/comm" % (pid, tid)) as f:
                name = f.read().strip()
        except OSError:
            continue
        first = faults_blocked(tid)
        if first is None:
            continue
        threads[tid] = {"name": name, "blocked": first, "seen": set(first), "what": rows.get(tid)}
    for _ in range(CENSUS_MASK_READS - 1):
        again = [tid for tid, t in threads.items() if t["blocked"]]
        if not again:
            break
        time.sleep(CENSUS_MASK_GAP)
        for tid in again:
            got = faults_blocked(tid)
            if got is not None:
                threads[tid]["blocked"] &= got
                threads[tid]["seen"] |= got
    for t in threads.values():
        seen = t.pop("seen")
        t["passing"] = [n for n, _ in CENSUS_FAULT_SIGNALS if n in seen and n not in t["blocked"]]
        t["blocked"] = [n for n, _ in CENSUS_FAULT_SIGNALS if n in t["blocked"]]
    return {"pid": pid, "threads": threads, "taken": taken, "read": len(rows)}


def startup_signals(what):
    """Name the fault signals blocked when the thread started, in table order."""
    return ", ".join(name for i, (_, name) in enumerate(CENSUS_FAULT_SIGNALS) if what & (THREAD_BLOCKED << i))


def census_thread_words(census, tid):
    """One thread's words for run.txt: whose it is, its alternate stack, the fault signals it blocks."""
    t = (census or {}).get("threads", {}).get(tid)
    if t is None:
        return ""
    pid, what = census["pid"], t["what"]
    names = dict(CENSUS_FAULT_SIGNALS)
    blocked = "blocks %s" % ", ".join(names[n] for n in t["blocked"]) if t["blocked"] else \
        "lets the fault signals in"
    if t.get("passing"):
        blocked += " (%s blocked in a read of its mask but not in every one: a handler of it running then)" % \
            ", ".join(names[n] for n in t["passing"])
    if census.get("taken") is None:
        # no threads' table read: whose it is, and its stack, not known
        return "named %s; %s" % (t["name"] or "(none)", blocked)
    if what is None:
        whose = "the main thread, no row in the threads' table" if tid == pid else \
            "started past the image's thread start (no row in the threads' table)"
        stack = "its alternate stack not known"
    else:
        whose = "the main thread" if what & THREAD_MAIN else "a host library's" if what & THREAD_LIBRARY \
            else "the port's code's"
        stack = "the runtime's alternate stack" if what & THREAD_GIVEN else "no alternate stack"
    if what is not None and what & THREAD_OPENED:
        blocked += " (started blocking %s; its beginning let them in)" % startup_signals(what)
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
    kinds = collections.OrderedDict((k, [0, 0, 0]) for k in ("main", "port", "library", "past"))
    for tid, t in threads.items():
        what = t["what"]
        k = "main" if tid == pid else "past" if what is None else "library" if what & THREAD_LIBRARY else "port"
        kinds[k][0] += 1
        kinds[k][1] += bool(what is not None and what & THREAD_GIVEN)
        kinds[k][2] += bool(t["blocked"])
    words = {"main": "the main thread", "port": "of the port's code", "library": "of the host's libraries",
             "past": "started past the image's thread start (the C library's own, by its inner name)"}
    parts = []
    for k, (n, given, blocked) in kinds.items():
        if not n and k != "past":
            continue
        if k == "past":
            parts.append("%d %s%s" % (n, words[k], ", %d of them blocking a fault signal" % blocked if n else ""))
        elif k == "main":
            parts.append("%s %s%s" % (words[k], "with the runtime's alternate stack" if given else
                                     "with no alternate stack" if threads[pid]["what"] is not None
                                     else "(no row in the threads' table)", ", blocking a fault signal"
                                     if blocked else ""))
        else:
            parts.append("%d %s, %d with the runtime's alternate stack%s" % (
                n, words[k], given, ", %d blocking a fault signal" % blocked if blocked else ""))
    opened = [t["what"] for t in threads.values() if t["what"] is not None and t["what"] & THREAD_OPENED]
    shapes = collections.Counter(startup_signals(what) for what in opened)
    taken = census.get("taken")
    passing = sum(1 for t in threads.values() if t.get("passing"))
    return "%d threads at the time limit: %s; %d started with a fault signal blocked and let in at their " \
        "beginning%s;%s the threads' table: %d rows written" % (
            len(threads), ", ".join(parts), len(opened), " (%s)" % "; ".join(
                "%d blocking %s" % (n, shape) for shape, n in shapes.most_common()) if opened else "",
            " %d with a fault signal blocked in some of %d reads of its mask but not all (a handler of it " \
            "running then);" % (passing, CENSUS_MASK_READS) if passing else "", taken)


def stand_still(pid, seconds=1.0):
    """Wait up to seconds for SIGSTOP to take effect. Try waitid for a child process.
    If waitid fails, check each thread's state in /proc."""
    until = time.monotonic() + seconds
    try:
        while os.waitid(os.P_PID, pid, os.WSTOPPED | os.WNOWAIT | os.WNOHANG) is None:
            if time.monotonic() > until:
                return
            time.sleep(0.0005)
        return
    except OSError:
        pass
    while time.monotonic() < until:
        try:
            states = []
            for t in os.listdir("/proc/%d/task" % pid):
                with open("/proc/%d/task/%s/stat" % (pid, t)) as f:
                    st = f.read()
                states.append(st[st.rindex(")") + 2])
        except (OSError, ValueError):
            return
        if states and all(c in "Tt" for c in states):
            return
        time.sleep(0.002)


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
