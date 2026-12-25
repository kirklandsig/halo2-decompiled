"""The threads of a running program, read from /proc: where each is, and whose it is."""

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


def thread_snapshot(pid, nbytes=THREAD_STACK_BYTES):
    """[(thread id, whether it is the main one, system call or None while it runs, stack pointer, place, the stack's bytes
    from the stack pointer up)] of a running child process, from /proc. nbytes: how many bytes, a number or a function of
    (is the main thread, stack pointer)."""
    snaps = []
    try:
        tids = sorted((int(t) for t in os.listdir("/proc/%d/task" % pid)))
    except (OSError, ValueError):
        return snaps
    try:
        mem = os.open("/proc/%d/mem" % pid, os.O_RDONLY)
    except OSError:
        mem = None
    for tid in tids:
        try:
            sc = open("/proc/%d/task/%d/syscall" % (pid, tid)).read().split()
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


# The run's memory map names what holds an address outside the program. A run that ends by itself is gone before it can be
# read, so it is read while the run goes, and the last one counts.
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


# Every thread gets an alternate signal stack, on which a stack overflow can still be reported. With port/link/thread_start.c
# in the link, the port's own thread starts are wrapped (--wrap), and the C library's name for them is defined and exported
# too, so that a library's thread start comes the same way: the dynamic loader takes the program's definition first. The file
# counts the threads and those given a stack (progress.tsv).
THREAD_WRAP = "pthread_create"
THREAD_ENTRY, THREAD_REAL = "__wrap_" + THREAD_WRAP, "__real_" + THREAD_WRAP
THREAD_COUNTERS = ("port_link_threads_started", "port_link_threads_given")
THREAD_LABELS = ("threads the port's code started", "of them given the runtime's alternate stack")
THREAD_LIBRARY_COUNTERS = ("port_link_library_threads_started", "port_link_library_threads_given")
THREAD_LIBRARY_LABELS = ("threads the host's libraries started", "of those given the runtime's alternate stack")
THREAD_EXPORT_FLAG = "-Wl,--export-dynamic-symbol=" + THREAD_WRAP


def thread_wrap_on(tables):
    """Whether an object of the link defines THREAD_ENTRY, so that THREAD_WRAP is wrapped. tables: {object: its symbols}."""
    return any(n == THREAD_ENTRY and t in STRONG_TYPES for syms in tables.values() for n, t, size in syms)


def thread_library_on(tables):
    """Whether an object of the link defines THREAD_WRAP itself, which the program then exports for the libraries' starts."""
    return any(n == THREAD_WRAP and t in STRONG_TYPES for syms in tables.values() for n, t, size in syms)


def image_exports(image, name):
    """Whether a program's dynamic symbol table defines a name."""
    p = subprocess.run([find_tool("nm") or "nm", "-D", "--defined-only", str(image)], capture_output=True,
                       text=True, errors="replace")
    return any(l.split()[-1].split("@")[0] == name for l in p.stdout.splitlines() if l.split())


# The threads' table: port/link/thread_start.c writes a row for each thread it starts, and port/link/start.cpp one for the
# main thread: the kernel's id, then the bits below. THREAD_TABLE_TAKEN counts the rows, those past the table's end too. A
# thread without a row was started inside the C library, by its inner name.
THREAD_TABLE, THREAD_TABLE_TAKEN = "port_link_thread_rows", "port_link_thread_rows_taken"
THREAD_ROW = struct.Struct("<iI")
THREAD_PORT, THREAD_LIBRARY, THREAD_MAIN, THREAD_GIVEN, THREAD_OPENED = 1, 2, 4, 8, 16

# then a bit each, THREAD_BLOCKED << i, for the CENSUS_FAULT_SIGNALS a thread was started with blocked
THREAD_BLOCKED = 32

# A thread that blocks a fault signal is ended by the system with no handler run. Inside a handler of that signal it is
# blocked for a moment too, so a mask that shows one is read this often, so many seconds apart, and counts when every read
# shows it.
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
    """Whose each thread of a running program is, and what it blocks: {pid, threads, taken, read}. threads is {thread id:
    {name, blocked, passing, what}}: the fault signals it blocks in every read of its mask, those in some reads only, and
    its row's bits (None without a row). taken is the rows the program wrote, None where the table cannot be read; read,
    the rows read."""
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
    threads = {}
    try:
        tids = sorted(int(t) for t in os.listdir("/proc/%d/task" % pid))
    except (OSError, ValueError):
        tids = []
    def faults_blocked(tid):
        try:
            status = open("/proc/%d/task/%d/status" % (pid, tid)).read()
        except OSError:
            return None
        m = re.search(r"^SigBlk:\s*([0-9a-fA-F]+)", status, re.M)
        mask = int(m.group(1), 16) if m else 0
        return set(n for n, _ in CENSUS_FAULT_SIGNALS if mask >> (n - 1) & 1)

    for tid in tids:
        try:
            name = open("/proc/%d/task/%d/comm" % (pid, tid)).read().strip()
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
        blocked += " (started blocking %s; its beginning let them in)" % ", ".join(
            w for i, (n, w) in enumerate(CENSUS_FAULT_SIGNALS) if what & THREAD_BLOCKED << i)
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
    shapes = collections.Counter(", ".join(w for i, (n, w) in enumerate(CENSUS_FAULT_SIGNALS)
                                           if what & THREAD_BLOCKED << i) for what in opened)
    taken = census.get("taken")
    passing = sum(1 for t in threads.values() if t.get("passing"))
    return "%d threads at the time limit: %s; %d started with a fault signal blocked and let in at their " \
        "beginning%s;%s the threads' table: %d rows written" % (
            len(threads), ", ".join(parts), len(opened), " (%s)" % "; ".join(
                "%d blocking %s" % (n, shape) for shape, n in shapes.most_common()) if opened else "",
            " %d with a fault signal blocked in some of %d reads of its mask but not all (a handler of it " \
            "running then);" % (passing, CENSUS_MASK_READS) if passing else "", taken)


def stand_still(pid, seconds=1.0):
    """Waits until every thread of a process that was sent SIGSTOP has stopped, seconds at most. The system tells a process's
    parent; of another's process each thread's state is read."""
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
    """thread_snapshot's rows with those of running threads read again while the process is stopped, which gives their place
    and stack pointer (with -1 for the system call)."""
    try:
        os.kill(pid, signal.SIGSTOP)
    except OSError:
        return snap
    try:
        stand_still(pid)
        again = dict((t[0], t) for t in thread_snapshot(pid))
    finally:
        try:
            os.kill(pid, signal.SIGCONT)
        except OSError:
            pass
    return [again.get(t[0], t) if t[2] is None and again.get(t[0], (0, 0, None))[2] is not None else t
            for t in snap]
