"""port/winplay/fault_record.py: report a fatal signal from the host's core file (--fault-record).

A fatal signal can leave no crash line for faults.py. FaultRecord enables core files after verifying that the
memory filter is zero and the process's working directory is inside the run's folder. It checks the directory
again during the run.

Start with FaultRecord: poll() works during the run, take_report() after it. take_report() reads recent core*
files in the process's folder and deletes the ones read as core files. It checks the start of each stored
segment and rejects records with bytes it cannot attribute to host pages. fault_words describes the rest."""

import collections
import os
import resource
import struct
import time

from winplay.elf import CORE, LOADED, ElfFile
from winplay.fault_places import FaultPlaces

MappedRange = collections.namedtuple("MappedRange", "start end flags")
MappedFile = collections.namedtuple("MappedFile", "start end offset name")

FAULT_PATTERN = "/proc/sys/kernel/core_pattern"
FAULT_SIGNALS = {4: "an instruction that is none", 6: "the process's own abort", 7: "a bus fault",
                 8: "an arithmetic fault", 9: "a kill from outside", 11: "a bad memory access",
                 15: "an end asked for from outside"}
OWN_FAULTS, BAD_MEMORY = (4, 7, 8, 11), 11      # the signals a fault of the thread's own raises
# The kinds of a core file's notes: a thread's registers, the startup table, the signal, the mapped files.
NOTE_STATUS, NOTE_TABLE, NOTE_SIGNAL, NOTE_FILES = 1, 6, 0x53494749, 0x46494c45
SIGNAL_MIN_BYTES = 24
SIGNAL_ADDRESS_32, SIGNAL_ADDRESS_64 = 12, 16  # byte offsets in the signal note
FILE_HEADER_WORDS = 2           # mapping count and page size
FILE_MAPPING_WORDS = 3          # start and end addresses, then the file offset in pages
SEGMENT_VALUES_SHOWN = 4
# The host can keep some of its own pages. Use entry TABLE_CALL_PAGE in the process's startup table
# to find the page used for system calls. Without that address, count no ranges as host pages.
# Count ranges that start at that address or up to 65536 bytes below it. For a 64-bit process,
# also count a range that starts at the old system call page, HOST_OLD_PAGE.
TABLE_CALL_PAGE, HOST_PAGE_WINDOW_BYTES, HOST_OLD_PAGE = 33, 0x10000, 0xffffffffff600000
# Register names follow the host's order in each thread's status note.
# MACHINES maps a machine number to (register offset, thread ID offset, format, names, IP register, SP register).
REGS_32 = "ebx ecx edx esi edi ebp eax ds es fs gs orig_eax eip cs eflags esp ss".split()
REGS_64 = ("r15 r14 r13 r12 rbp rbx r11 r10 r9 r8 rax rcx rdx rsi rdi orig_rax rip cs eflags rsp ss fs_base gs_base ds es fs "
           "gs").split()
MACHINES = {3: (72, 24, "<17I", REGS_32, "eip", "esp"), 62: (112, 32, "<27Q", REGS_64, "rip", "rsp")}
SEGMENTS = ("cs", "ss", "ds", "es", "fs", "gs")
GENERAL = ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp",
           "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15")
SMALL = 0x10000                 # a register under this is told as a number; one that points nowhere is not kept: it may be data
WINE_SIGNAL = 1 << 9            # blocking this signal suggests a thread made outside Wine
FOLDER_EVERY = 1.0              # seconds between checks of the process's working directory
NAMES_EVERY, NAMES_MOST = 10.0, 4096    # seconds between two reads of the threads' names, and how many are kept


# ---- the record's file

def read_fault_file(path):
    """Read the signal, code and registers in note order. The report takes the first thread as the faulting one.
    The raw address field is meaningful only for signals and codes that report a fault address.
    The result also lists mapped ranges (start, end, flags) and mapped files (start, end, byte offset, name).
    "host pages kept" counts bytes attributed to the host by address. "memory kept" counts the rest.
    Return None if the file cannot be read as a core file."""
    try:
        with open(path, "rb") as f:
            elf = ElfFile(f)
            if elf.kind != CORE:
                return None
            loaded = [p for p in elf.parts() if p[0] == LOADED]
            kept = [(address, filed) for _, _, _, address, filed, _ in loaded if filed]
            got = {"threads": [], "files": [], "signal": None, "code": None, "address": None, "host pages kept": 0,
                   "ranges": sorted(MappedRange(address, address + memory, flags) for _, flags, _, address, _, memory in loaded)}
            for name, what, data in elf.notes():
                if name != b"CORE":
                    continue
                if what == NOTE_STATUS:
                    got["threads"] += thread_note(elf.machine, data)
                elif what == NOTE_SIGNAL and len(data) >= SIGNAL_MIN_BYTES:
                    got["signal"], _, got["code"] = struct.unpack_from("<iii", data, 0)
                    offset = SIGNAL_ADDRESS_64 if elf.wide else SIGNAL_ADDRESS_32
                    got["address"], = struct.unpack_from(elf.word, data, offset)
                elif what == NOTE_TABLE:
                    page = call_page(elf, data)
                    got["host pages kept"] = sum(n for start, n in kept if page is not None and (
                        page - HOST_PAGE_WINDOW_BYTES <= start <= page or elf.wide and start == HOST_OLD_PAGE))
                elif what == NOTE_FILES:
                    got["files"] += file_note(elf, data)
            got["memory kept"] = sum(n for _, n in kept) - got["host pages kept"]
            return got
    except (OSError, ValueError, struct.error):
        return None


def thread_note(machine, data):
    """Return a one-item list with the thread's id, ip, sp and regs, or [] for an unknown machine or short note."""
    at, id_at, form, names, ip, sp = MACHINES.get(machine) or (0, 0, "", (), None, None)
    if not names or len(data) < at + struct.calcsize(form):
        return []
    regs = dict(zip(names, struct.unpack_from(form, data, at)))
    return [{"id": struct.unpack_from("<i", data, id_at)[0], "ip": regs[ip], "sp": regs[sp], "regs": regs}]


def call_page(elf, data):
    """Where the host's call page is, by the process's start-up table, or None."""
    for at in range(0, len(data) - 2 * elf.word_bytes + 1, 2 * elf.word_bytes):
        key, value = (struct.unpack_from(elf.word, data, at + k * elf.word_bytes)[0] for k in (0, 1))
        if key in (0, TABLE_CALL_PAGE):
            return value if key else None
    return None


def file_note(elf, data):
    """The mapped files, each a MappedFile."""
    header = FILE_HEADER_WORDS * elf.word_bytes
    stride = FILE_MAPPING_WORDS * elf.word_bytes
    if len(data) < header:
        return []
    count, page_size = (struct.unpack_from(elf.word, data, at)[0] for at in range(0, header, elf.word_bytes))
    names = data[header + count * stride:].split(b"\0")
    got = []
    for k in range(min(count, len(names), (len(data) - header) // stride)):
        at = header + k * stride
        start, end, pages = (struct.unpack_from(elf.word, data, at + j * elf.word_bytes)[0]
                             for j in range(FILE_MAPPING_WORDS))
        got.append(MappedFile(start, end, pages * page_size, names[k].decode("utf-8", "replace")))
    return got


# ---- its words

def fault_words(record, image, places, base=None, hide=(), names=None):
    """Return a dictionary of fault counts and report lines that describe where the faulting thread stopped.
    The caller must first reject records that contain process memory.
    NAMES maps each thread ID to (host thread name, blocked signals) as read during the run."""
    at, threads, signal = FaultPlaces(record, image, places, base, hide), record["threads"], record["signal"]
    own = (record["code"] or 0) > 0             # Treat a positive code as a signal raised by the host.
    out = {"signal": signal, "code": record["code"], "threads": len(threads), "ranges": len(record["ranges"]),
           "files": len(set(file.name for file in record["files"])), "memory kept": record["memory kept"],
           "host pages kept": record["host pages kept"], "image base": "0x%x" % at.base}
    lines = out["lines"] = [
        "the host's record of the fault (%d threads, %d mapped ranges, %d mapped files; none of the process's memory in it, %d "
        "bytes of the host's own pages): signal %s%s, code %s" % (
            len(threads), len(record["ranges"]), out["files"], record["host pages kept"], signal,
            " (%s)" % FAULT_SIGNALS[signal] if signal in FAULT_SIGNALS else "", record["code"])]
    if record["address"] is not None and signal in OWN_FAULTS and own:
        out["address"] = "0x%x" % record["address"]
        lines.append("the address at fault 0x%x: %s" % (record["address"], at.where(record["address"])))
    elif signal is not None and not own:
        lines.append("the signal was sent by a process, not raised by a fault of the thread's own")
    if threads:
        first = threads[0]
        out["instruction"], out["stack pointer"] = "0x%x" % first["ip"], "0x%x" % first["sp"]
        lines.append("the faulting thread's instruction 0x%x: %s" % (first["ip"], at.where(first["ip"])))
        lines.append("its stack pointer 0x%x: %s" % (first["sp"], at.where(first["sp"])))
        whose_thread(out, threads, names or {})
        segment_words(out, threads, signal)
        lines += register_words(first["regs"], at)
        tally = collections.Counter(at.words(t["ip"]) for t in threads[1:])
        if tally:
            lines.append("the other %d threads' instructions: %s" % (len(threads) - 1, ", ".join(
                "%d in %s" % (n, key) for key, n in sorted(tally.items(), key=lambda kv: (-kv[1], kv[0])))))
    return out


def whose_thread(out, threads, names):
    """Report the faulting thread's rank by thread ID and infer whether a host library made it.
    Without an entry in NAMES, report only the rank if available. A host library thread,
    such as a worker of the software graphics driver, may block the signal Wine uses to stop its own threads.
    Treat the thread as one made by a host library only if its signal mask shows that it blocks this signal."""
    ids, own = sorted(t["id"] for t in threads if t["id"]), threads[0]["id"]
    if own in ids and len(ids) == len(threads):
        out["thread"] = [ids.index(own) + 1, len(ids)]
        out["lines"].append("the faulting thread is number %d of the process's %d threads by the host's thread ids (the lowest is "
                            "the first made)" % tuple(out["thread"]))
    if own not in names:
        return
    name, blocked = names[own]
    out["thread name"], out["thread host-made"] = name, blocked is not None and bool(blocked & WINE_SIGNAL)
    of_threads = [names.get(t["id"], (None, 0)) for t in threads]
    such = sum(1 for _, signals in of_threads if (signals or 0) & WINE_SIGNAL)
    out["lines"].append("the host's name of that thread: %s; %s" % (
        name, "its signal mask is unknown" if blocked is None else
        "it blocks the signal Wine stops its own threads with: a thread a host library made for itself, as %d of the %d "
        "threads are" % (such, len(threads)) if out["thread host-made"] else
        "it leaves Wine's own signals open, as a thread Wine made does"))


def segment_words(out, threads, signal):
    """Report the faulting thread's segment registers and compare FS and GS with those of the other threads.
    Suspect a second fault if a thread classified as host-made has a memory fault and its FS or GS differs
    from the one value all other threads share for that register.
    One possible cause is a fault in Wine's handler when the thread lacks the block used to load
    its segment registers."""
    regs, lines, odd = threads[0]["regs"], out["lines"], []
    out["segments"] = dict((n, "0x%x" % regs[n]) for n in SEGMENTS)
    lines.append("its segment registers: %s" % ", ".join("%s 0x%x" % (n, regs[n]) for n in SEGMENTS))
    for n in ("fs", "gs"):
        others = collections.Counter(t["regs"][n] for t in threads[1:])
        if not others:
            continue
        top = sorted(others.items(), key=lambda kv: (-kv[1], kv[0]))
        lines.append("the other %d threads' %s: %s%s" % (
            len(threads) - 1, n, ", ".join("0x%x in %d" % kv for kv in top[:SEGMENT_VALUES_SHOWN]),
            "" if len(top) <= SEGMENT_VALUES_SHOWN else " and %d more values" % (len(top) - SEGMENT_VALUES_SHOWN)))
        if regs[n] not in others and len(top) == 1:
            (value, _), = top
            odd.append("%s is 0x%x where every other thread's is 0x%x%s" % (
                n, regs[n], value,
                " (no selector at all: any read through it is a protection fault)" if regs[n] == 0 else ""))
    if not odd:
        return
    out["odd segments"] = odd
    lines.append("the faulting thread's %s" % "; its ".join(odd))
    if out.get("thread host-made") and signal == BAD_MEMORY:
        out["second fault"] = True
        lines.append("so this is the record of a second fault: a first fault came on a thread Wine did not make, Wine's handler "
                     "took it there, loaded the segment registers from a thread block that thread does not have, and faulted at "
                     "its first read through them; the first fault's own place (the host library's code on this thread, or what "
                     "it read) is not in the record")


def register_words(regs, at):
    """Return a list with one report line for the general registers, or an empty list if none are present.
    Show values below SMALL as numbers and describe where mapped addresses point.
    Withhold other values because they may contain process data."""
    words = []
    for n in GENERAL:
        v = regs.get(n)
        if v is None:
            continue
        if v < SMALL:
            words.append("%s 0x%x" % (n, v))
            continue
        mapped = at.mapped_where(v)
        if mapped is None:
            words.append("%s no address of the process (not kept)" % n)
        else:
            words.append("%s 0x%x (%s)" % (n, v, mapped))
    return ["its general registers, by where each points: %s" % "; ".join(words)] if words else []


# ---- the run's record

class FaultRecord:
    """Manage core files for one run. Call poll() during the run to enable recording once the process is known.
    Call take_report() after the run to read the record and remove the core file."""

    def __init__(self, run_dir):
        self.inside = os.path.realpath(run_dir)
        self.pid, self.folder, self.problem = None, None, None     # the process, its own folder, why there is no record
        self.began, self.checked = time.time(), None
        self.names, self.named = {}, None       # each thread's host name and the signals it blocks; when they were read
        try:
            with open(FAULT_PATTERN) as f:
                pattern = f.read().strip()
        except OSError:
            pattern = ""
        if not pattern or pattern.startswith("|") or "/" in pattern:
            self.problem = "the host does not write its fault records into the process's own folder"

    def own_folder(self, pid):
        """The process's own folder if it is inside the run's, None if outside, False if the folder cannot be read."""
        try:
            folder = os.path.realpath(os.readlink("/proc/%d/cwd" % pid))
        except OSError:
            return False
        return folder if folder == self.inside or folder.startswith(self.inside + os.sep) else None

    @staticmethod
    def set_limit(pid, on):
        """Set the process's core file limit to its hard limit if ON, or zero otherwise.
        Return False if the hard limit prevents enabling core files."""
        _, hard = resource.prlimit(pid, resource.RLIMIT_CORE)
        if on and hard == 0:
            return False
        resource.prlimit(pid, resource.RLIMIT_CORE, (hard if on else 0, hard))
        return True

    def begin(self, pid, now):
        """Set the memory filter to zero, verify it and the working directory, then enable core files for PID.
        Return an error message on failure, or None on success or if the working directory cannot be read."""
        try:
            with open("/proc/%d/coredump_filter" % pid, "w") as f:
                f.write("0")
            with open("/proc/%d/coredump_filter" % pid) as f:
                left = int(f.read().strip(), 16)
        except (OSError, ValueError):
            return "the host's filter of the process's memory could not be set"
        if left != 0:
            return "the host's filter of the process's memory did not stay at 0"
        folder = self.own_folder(pid)
        if not folder:
            return "the process's own folder is outside the run's folder" if folder is None else None
        try:
            if not self.set_limit(pid, True):
                return "the host allows the process no fault record"
        except (OSError, ValueError):
            return "the process's limit on a fault record could not be raised"
        self.pid, self.folder, self.checked = pid, folder, now
        return None

    def poll(self, pid, now):
        """Tries to enable core files once the image's process is known and checks its working directory during the run.
        Tries to turn off core files if the directory leaves the run's folder.
        Periodically records thread names and the signals the threads block, keeping at most NAMES_MOST entries."""
        if self.problem or pid is None:
            return
        if self.pid is None:
            self.problem = self.begin(pid, now)
        elif now - self.checked >= FOLDER_EVERY:
            self.checked = now
            folder = self.own_folder(pid)
            if folder is None:
                try:
                    self.set_limit(pid, False)
                except (OSError, ValueError):
                    pass
                self.problem = "the process's own folder left the run's folder: the record was taken off again"
            if folder is not False:
                self.folder = folder
        if self.pid is not None and (self.named is None or now - self.named >= NAMES_EVERY):
            self.named = now
            self.read_names(pid)

    def read_names(self, pid):
        """Each thread's name and the signals it blocks. A thread that has ended keeps its entry."""
        try:
            threads = os.listdir("/proc/%d/task" % pid)
        except OSError:
            return
        for thread in threads:
            try:
                with open("/proc/%d/task/%s/comm" % (pid, thread)) as f:
                    name = f.read().strip()[:32]
                with open("/proc/%d/task/%s/status" % (pid, thread)) as f:
                    blocked = next((int(line.split(":", 1)[1], 16) for line in f if line.startswith("SigBlk:")), None)
            except (OSError, ValueError):
                continue
            if len(self.names) < NAMES_MOST or int(thread) in self.names:
                self.names[int(thread)] = (name, blocked)

    def take_report(self, image, places, base=None, hide=()):
        """Returns the fault report from the last accepted core file in name order, or None.
        Read recent files named core* in the process's folder, regardless of PID. Delete those parsed as core files.
        Reject records with stored segments whose start addresses do not qualify as host pages."""
        if not self.folder or not os.path.isdir(self.folder):
            return None
        found = None
        for name in sorted(os.listdir(self.folder)):
            path = os.path.join(self.folder, name)
            if not name.startswith("core") or not os.path.isfile(path) or os.path.getmtime(path) < self.began - 1:
                continue
            record = read_fault_file(path)
            if record is None:
                continue
            size = os.path.getsize(path)
            os.remove(path)
            if record["memory kept"]:
                self.problem = "the host's record held %d bytes of the process's memory: deleted unread" % record["memory kept"]
                continue
            found = fault_words(record, image, places, base, hide, self.names)
            found["file bytes"] = size
        return found

    def where(self):
        return {"on": self.pid is not None and self.folder is not None, "problem": self.problem}
