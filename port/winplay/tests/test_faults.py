"""port/winplay/tests/test_faults.py checks how the harness traces file opens and reports why a run stops.
Start with files_trace for Wine's file log, FaultStage for the host's fault records and fault_stop_text for
the report. test.py runs these checks."""

import io
import json
import os
import shutil
import signal
import struct
import subprocess
import time
from unittest.mock import Mock

from winplay import elf, fault_places, fault_record, faults, files_opened, report
from winplay.tests.support import Skip, capture, check, scratch_folder
from winplay.tests.stage import Stage


def opened(thread, path, how="GENERIC_READ  creation 3"):
    """A line of Wine's file channel: THREAD asks for the file with the Windows name PATH."""
    return '%04x:trace:file:OpenFile L"%s" %s attributes 0x80' % (thread, path.replace("\\", "\\\\"), how)


def answered(thread, handle):
    """And the answer to it, a handle, all bits set where there is none."""
    return "%04x:trace:file:OpenFile returning %08X" % (thread, handle & 0xffffffff)


def make_file_drives(folder):
    """Create a linked C drive and a maps folder with an uppercase file, then return the data and prefix paths."""
    data, prefix = os.path.join(folder, "data"), os.path.join(folder, "prefix")
    os.makedirs(os.path.join(prefix, "drive_c"))
    os.makedirs(os.path.join(prefix, "dosdevices"))
    os.symlink("../drive_c", os.path.join(prefix, "dosdevices", "c:"))
    os.makedirs(os.path.join(data, "maps"))
    open(os.path.join(data, "maps", "CAPITALS-1"), "wb").close()
    return data, prefix


@check
def files_trace():
    """Check files_opened.traced_files(), the reader of Wine's file log, on made-up lines.
    It lists each file by drive and path. Z: is the host's root, and another drive goes by the prefix's link.
    It pairs an open with its answer when another thread's lines stand between them. It counts failed opens and opens
    for writing. The system's own files are only counted.
    The log names the system's open call where these lines say OpenFile. The reader takes any name."""
    write = "GENERIC_READ GENERIC_WRITE  creation 4"
    with scratch_folder() as d:
        data, prefix = make_file_drives(d)
        root = os.path.join(d, "root")
        os.makedirs(os.path.join(root, "z"))
        os.makedirs(os.path.join(prefix, "drive_c", "windows"))
        open(os.path.join(data, "maps", "example_level.map"), "wb").close()
        open(os.path.join(root, "z", "cache000.map"), "wb").close()

        def z(path):
            return "Z:" + path.replace("/", "\\")
        level, cache, missing = z(data + "/maps/example_level.map"), z(root + "/z/cache000.map"), z(root + "/z/missing.bin")
        lines = [
            opened(0x24, level), opened(0x30, cache, write), "0024:trace:file:OtherCall handle=0x1234", answered(0x24, 0x58),
            answered(0x30, 0x5c), "port runtime: a line of the game's own between them",
            opened(0x24, missing), "0024:warn:file:OpenFile Unable to create file L\"%s\" (status c0000034)" % missing.replace(
                "\\", "\\\\"), answered(0x24, -1),
            # the same file in other letters, since Windows names are not held to their case; one that the host holds in capitals
            opened(0x24, z(data + "/MAPS/EXAMPLE_LEVEL.MAP")), answered(0x24, 0x60),
            opened(0x24, z(data + "/maps/capitals-1")), answered(0x24, 0x70),
            opened(0x24, "C:\\windows\\system.ini"), answered(0x24, 0x64), opened(0x24, "\\\\.\\pipe\\example"), answered(0x24, 0x68),
            opened(0x24, cache), answered(0x24, 0x6c)]
        drives = dict((chr(ord("a") + i), os.path.join(root, chr(ord("a") + i))) for i in range(26))
        drives["d"] = data
        rows, other = files_opened.traced_files(lines, drives, prefix)
    got = {(r["drive"], r["path"].lower()): (r["opens"], r["failed"], r["writes"], r["kind"]) for r in rows}
    assert got[("d", "maps/example_level.map")] == (2, 0, 0, "file") and got[("z", "cache000.map")][::2] == (2, 1), got
    assert got[("d", "maps/capitals-1")] == (1, 0, 0, "file"), got
    gone = next(r for r in rows if r["path"] == "missing.bin")
    assert (gone["failed"], gone["first failure"], gone["kind"]) == (1, "no such file", "missing"), gone
    assert other == 2 and rows[0]["path"] == "maps/example_level.map", (other, rows[0])
    return "4 paths in 2 drives, 2 others"


@check
def files_host_paths():
    """Where a file of the program's lies on the host: by the prefix's link for its drive, none for what is no file; and in
    whatever letters the host holds its name, for Windows names are not held to their case."""
    with scratch_folder() as d:
        data, prefix = make_file_drives(d)
        assert files_opened.any_case(data, "MAPS/Capitals-1") == os.path.join(data, "maps", "CAPITALS-1")
        assert files_opened.any_case(data, "maps/none") is None and files_opened.any_case(data, ".") == data
        assert files_opened.host_path("C:\\\\windows\\\\system.ini", prefix) == os.path.join(
            os.path.realpath(prefix), "drive_c", "windows", "system.ini")
        assert files_opened.host_path("\\\\\\\\.\\\\pipe\\\\example", prefix) is None
    return "a drive by its link, a name in other letters, and a pipe"


@check
def traced_run():
    """A run with the file trace: Wine's file channel is asked for, the table is kept with map files by letter, and the
    channel's lines are taken out of the kept standard error."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--data", stage.data, "--trace-files", "--name", "traced"),
                                   stage.env("traced"))
        assert status == 0, err + out
        assert stage.seen_runs()[-1]["env"]["WINEDEBUG"] == "-all,+file"
        report, text = stage.report("traced"), stage.text("traced")
        paths = [(f["drive"], f["path"]) for f in report["files"]]
        assert paths == [("d", "maps/[map A]"), ("z", "cache000.map")], paths
        assert "d:\\maps\\[map A]: opened 1 time" in text and "z:\\cache000.map: opened 1 time, 1 for writing" in text
        assert "example_level" not in text + json.dumps(report)
        with open(os.path.join(stage.out, "traced", "files.tsv")) as f:
            assert "example_level" not in f.read()
        with open(os.path.join(stage.out, "traced", "stderr.txt")) as f:
            kept = f.read()
        assert "trace:file" not in kept and "port windows: start-up done" in kept, kept
        assert report["summary"]["output"]["Wine channel lines left out of stderr.txt"] == 4
        # channels asked for by name stay in the kept output
        status, out, err = capture(stage.argv("--data", stage.data, "--wine-debug=-all,+file", "--name", "raw"),
                                   stage.env("traced"))
        assert status == 0, err
        with open(os.path.join(stage.out, "raw", "stderr.txt")) as f:
            assert "trace:file:OpenFile" in f.read()
        assert stage.report("raw")["files"] is None
    return "2 files by game path"


# For the 32-bit ELF files written below: the sizes in bytes of three headers, then type numbers and a symbol's layout.
ELF_HEADER, PROGRAM_HEADER, SECTION_HEADER = 52, 32, 40
ELF_X86, SHARED_LIBRARY = 3, 3
ELF_SYMBOL = struct.Struct("<IIIBBH")
GLOBAL_FUNCTION = 0x12
DYNAMIC_SYMBOL_TABLE, STRING_TABLE = 11, 3

# The 32-bit host stores a thread ID and 17 registers in each status note.
THREAD_ID_AT, REGISTERS_AT, REGISTER_COUNT = 24, 72, 17
STATUS_BYTES, SIGNAL_BYTES, PAGE_BYTES = 144, 128, 4096


def elf_header(kind, programs, sections_at=0, sections=0):
    """Build a 32-bit x86 ELF header with the program table immediately after it."""
    return b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack(
        "<HHIIIIIHHHHHH", kind, ELF_X86, 1, 0, ELF_HEADER, sections_at, 0, ELF_HEADER, PROGRAM_HEADER, programs,
        SECTION_HEADER if sections else 0, sections, 0)


@check
def extended_program_count():
    """Check that EXTENDED_COUNT as a header's number of segments makes the reader take the number from the first section.
    It does so even when the file has only one section."""
    header = elf_header(elf.CORE, elf.EXTENDED_COUNT, ELF_HEADER + 2 * PROGRAM_HEADER, 1)
    part = struct.pack("<8I", elf.NOTES, 0, 0, 0, 0, 0, 0, 4)
    section = struct.pack("<10I", 0, 0, 0, 0, 0, 0, 0, 2, 0, 0)
    assert len(elf.ElfFile(io.BytesIO(header + part * 2 + section)).parts()) == 2


def pack_note(name, kind, desc):
    """One note of an ELF file: its three numbers, the NAME with its final zero, and DESC, each filled up to a multiple of
    four bytes."""
    name += b"\0"
    return elf.NOTE_HEADER.pack(len(name), len(desc), kind) + b"".join(
        part + b"\0" * (-len(part) % 4) for part in (name, bytes(desc)))


@check
def mixed_segments():
    """Read both note segments in order and skip the loaded bytes between them, even if they look like a note."""
    head = elf_header(elf.CORE, 3)
    start = len(head) + 3 * PROGRAM_HEADER
    notes = [pack_note(b"X", 7, value) for value in (b"a", b"b", b"c")]
    size = len(notes[0])
    table = b"".join(struct.pack("<8I", kind, start + i * size, 0, 0, size, size, 0, 4)
                     for i, kind in enumerate((elf.NOTES, elf.LOADED, elf.NOTES)))
    file = elf.ElfFile(io.BytesIO(head + table + b"".join(notes)))
    file.read = Mock(wraps=file.read)
    assert list(file.notes()) == [(b"X", 7, b"a"), (b"X", 7, b"c")]
    assert (start + size, size) not in [call.args for call in file.read.call_args_list]


def fault_file(path, threads, signal_code, address, ranges, files, call_page=0xf7f00000):
    """A made-up record of a fault as a 32-bit host writes it: THREADS as (instruction, stack pointer) or (instruction, stack
    pointer, {register: value}), each with a thread id of its own (the first thread's the highest: the newest thread faults),
    RANGES as (start, end, flags, bytes kept), FILES as (start, end, offset, name).
    A range's flags add up 4 for read, 2 for write and 1 for run. A SIGNAL_CODE above 0 is a fault of the thread's own,
    and 0 is a signal that a process sent."""
    def note(kind, desc):
        return pack_note(b"CORE", kind, desc)
    notes = b""
    for n, t in enumerate(threads):
        ip, sp = t[0], t[1]
        named = dict(cs=0x23, ss=0x2b, ds=0x2b, es=0x2b, fs=0x3b + 8 * n, gs=0x63)
        named.update(t[2] if len(t) > 2 else {})
        named.update(eip=ip, esp=sp)
        regs = [named.get(name, 0) for name in fault_record.REGS_32]
        thread_id = 5000 + (len(threads) if n == 0 else n)
        status = bytearray(STATUS_BYTES)
        struct.pack_into("<iiiHH", status, 0, signal.SIGSEGV, 0, 0, signal.SIGSEGV, 0)
        struct.pack_into("<i", status, THREAD_ID_AT, thread_id)
        struct.pack_into("<%dI" % REGISTER_COUNT, status, REGISTERS_AT, *regs)
        notes += note(fault_record.NOTE_STATUS, status)
        if n == 0:
            info = bytearray(SIGNAL_BYTES)
            struct.pack_into("<iiiI", info, 0, signal.SIGSEGV, 0, signal_code, address)
            notes += note(fault_record.NOTE_SIGNAL, info)
            notes += note(fault_record.NOTE_TABLE, struct.pack("<4I", fault_record.TABLE_CALL_PAGE, call_page, 0, 0))
            names = b"".join(name.encode() + b"\0" for _, _, _, name in files)
            notes += note(fault_record.NOTE_FILES, struct.pack("<II", len(files), PAGE_BYTES) + b"".join(
                struct.pack("<III", start, end, offset // PAGE_BYTES) for start, end, offset, _ in files) + names)
    count = 1 + len(ranges)
    at = ELF_HEADER + PROGRAM_HEADER * count
    table = struct.pack("<8I", elf.NOTES, at, 0, 0, len(notes), 0, 0, 4)
    body_at = at + len(notes)
    body = b""
    for start, end, flags, kept in ranges:
        table += struct.pack("<8I", elf.LOADED, body_at + len(body), start, 0, kept, end - start, flags, PAGE_BYTES)
        body += b"\0" * kept
    head = elf_header(elf.CORE, count)
    with open(path, "wb") as f:
        f.write(head + table + notes + body)


def host_library(path, functions, base=0x1000, code_at=0x400):
    """A made-up 32-bit host library with no code in it: one loaded part (the file from CODE_AT on, at address BASE) and a
    table of the names it gives other files, FUNCTIONS as (name, address, bytes)."""
    text = b"\0" + b"".join(name.encode() + b"\0" for name, _, _ in functions)
    table, at = bytes(ELF_SYMBOL.size), 1
    for name, address, size in functions:
        table += ELF_SYMBOL.pack(at, address, size, GLOBAL_FUNCTION, 0, 1)
        at += len(name) + 1
    sections_at = ELF_HEADER + PROGRAM_HEADER
    table_at = sections_at + 3 * SECTION_HEADER
    text_at = table_at + len(table)
    assert text_at + len(text) <= code_at
    head = elf_header(SHARED_LIBRARY, 1, sections_at, 3)
    part = struct.pack("<8I", elf.LOADED, code_at, base, base, 0x2000, 0x2000, 5, PAGE_BYTES)
    sections = bytes(SECTION_HEADER)
    sections += struct.pack("<10I", 0, DYNAMIC_SYMBOL_TABLE, 2, 0, table_at, len(table), 2, 1, 4, ELF_SYMBOL.size)
    sections += struct.pack("<10I", 0, STRING_TABLE, 2, 0, text_at, len(text), 0, 0, 1, 0)
    body = head + part + sections + table + text
    with open(path, "wb") as f:
        f.write(body + b"\0" * (code_at + 0x2000 - len(body)))


class FaultMap:
    """A stand-in for the image's map: a place is named by the address of its page."""

    def __init__(self):
        self.learnt = []

    def learn(self, addresses):
        self.learnt += list(addresses)

    def where(self, address):
        return {"text": "function_at_0x%x" % (address & ~(PAGE_BYTES - 1))}


# Keep the simulated header layout independent of the reader in faults.py.
PE_AT, PE_POINTER_AT = 0x80, 0x3c
MACHINE_AT, OPTIONAL_HEADER_AT = PE_AT + 4, PE_AT + 24
IMAGE_SIZE_AT = OPTIONAL_HEADER_AT + 56


def windows_header(size):
    """Build a blank Windows program header with the DOS and PE signatures in place."""
    head = bytearray(size)
    head[:2] = b"MZ"
    struct.pack_into("<I", head, PE_POINTER_AT, PE_AT)
    head[PE_AT:MACHINE_AT] = b"PE\0\0"
    return head


class FaultStage:
    """A folder with an image, a data file's name, and what most records here have: the image, code made at run time, the
    data file mapped, a thread's stack, a host library and the host's own pages."""

    def __init__(self):
        self.folder = scratch_folder()
        d = self.dir = self.folder.name
        self.image, self.core = os.path.join(d, "image.exe"), os.path.join(d, "core")
        with open(self.image, "wb") as f:
            head = windows_header(0x400)
            struct.pack_into("<I", head, IMAGE_SIZE_AT, 0x300000)
            f.write(head)
        self.data = os.path.join(d, "data")
        os.makedirs(os.path.join(self.data, "maps"))
        level = os.path.join(self.data, "maps", "example_level.map")
        self.ranges = [(0x400000, 0x401000, 4, 0), (0x401000, 0x700000, 5, 0),      # the image
                       (0x20000000, 0x20010000, 7, 0),                              # code made at run time
                       (0x30000000, 0x30100000, 4, 0),                              # a data file, mapped
                       (0x7f000000, 0x7f100000, 6, 0),                              # a thread's stack
                       (0xf0000000, 0xf0200000, 5, 0),                              # a host library
                       (0xf7efc000, 0xf7f00000, 4, 0x4000), (0xf7f00000, 0xf7f02000, 5, 0x2000)]    # the host's own pages
        self.files = [(0x400000, 0x401000, 0, self.image), (0x401000, 0x700000, 0x1000, self.image),
                      (0x30000000, 0x30100000, 0, level), (0xf0000000, 0xf0200000, 0, "/usr/lib/made-up/libhostdraw.so.1")]

    def __enter__(self):
        return self

    def __exit__(self, *what):
        self.folder.cleanup()

    def words(self, threads, code, address, ranges=None, files=None, places=None, base=None, seen=None):
        """What is said of a record with these threads: (the words, their lines as one text)."""
        fault_file(self.core, threads, code, address, ranges or self.ranges, files or self.files)
        got = fault_record.fault_words(fault_record.read_fault_file(self.core), self.image, places or FaultMap(), base,
                                       (self.data,), names=seen or None)
        return got, "\n".join(got["lines"])

    def made_library(self):
        """A host library with a table of names: (its path, the record's files with it in the other one's place)."""
        made = os.path.join(self.dir, "libmadeup.so.3")
        host_library(made, (("made_up_first", 0x1100, 0x40), ("made_up_key_read", 0x1200, 0x30), ("made_up_last", 0x1300, 0)))
        return made, self.files[:3] + [(0xf0000000, 0xf0001000, 0, made), (0xf0001000, 0xf0003000, 0x1000, made)]


# three threads, the faulting one in the made library with no selector in its gs register
IN_LIBRARY = [(0xf000061a, 0x7f0ff000, dict(gs=0, eax=0x10, ebx=0xf0001000, esi=0x523456, edi=0x7f0ff040, ebp=0x41424344,
                                            ecx=0xf0000650)), (0x402000, 0x7f080000), (0x20000100, 0x7f090000)]


@check
def fault_in_host_library():
    """Check how the report identifies the thread whose fault ends the process and locates three addresses.
    The instruction is in a host library. The thread runs out of stack space. Its stack pointer
    and the address at fault both lie just below the stack, outside any mapped range.
    The record gives counts and locations and keeps none of the process's memory.
    The host's own pages count separately."""
    with FaultStage() as s:
        got, text = s.words([(0xf0012345, 0x7effffe0), (0x402000, 0x7f080000), (0x20000100, 0x7f090000), (0xf0000010, 0x7f0a0000)],
                            1, 0x7effffdc)
        record = fault_record.read_fault_file(s.core)
        assert record["signal"] == signal.SIGSEGV and record["code"] == 1 and record["address"] == 0x7effffdc and \
            len(record["threads"]) == 4 and len(record["ranges"]) == 8 and len(record["files"]) == 4 and \
            record["memory kept"] == 0 and record["host pages kept"] == 0x6000, record
        assert "4 threads, 8 mapped ranges, 3 mapped files; none of the process's memory in it, 24576 bytes of the " \
            "host's own pages): signal 11 (a bad memory access), code 1" in text, text
        assert "the faulting thread's instruction 0xf0012345: in the file libhostdraw.so.1, 0x12345 above where its " \
            "first mapped range begins" in text, text
        assert "the address at fault 0x7effffdc: in no mapped range (0x4eefffdc above the end of the range under " \
            "it, 0x24 under the start of the range above it)" in text, text
        assert "its stack pointer 0x7effffe0: in no mapped range" in text, text
        assert "the other 3 threads' instructions: 1 in memory no file backs, 1 in the file libhostdraw.so.1, " \
            "1 in the image" in text, text
        assert "made-up/" not in text and "example_level" not in text and s.dir not in text, text
        assert "the faulting thread is number 4 of the process's 4 threads by the host's thread ids" in text and \
            "its segment registers: cs 0x23, ss 0x2b, ds 0x2b, es 0x2b, fs 0x3b, gs 0x63" in text and \
            "the other 3 threads' gs: 0x63 in 3" in text and "the other 3 threads' fs: 0x43 in 1, 0x4b in 1, 0x53 " \
            "in 1" in text and "the faulting thread's" not in text.split("its segment registers")[1], text
        assert got["thread"] == [4, 4] and got["segments"]["gs"] == "0x63" and "odd segments" not in got


@check
def fault_registers():
    """Checks how the fault report names the faulting instruction and describes the thread's registers. It uses the host
    library's own names and flags a difference in fs or gs when all the other threads agree. Of the general register
    values it keeps only addresses in the process and small numbers."""
    with FaultStage() as s:
        made, files = s.made_library()
        names = fault_places.HostNames()
        assert names.name(made, 0x500) == "made_up_first+0x0 by the names it gives other files" and \
            names.name(made, 0x4ff) is None and names.name(made, 0x10) is None and \
            names.name(s.image, 0x500) is None and names.name(os.path.join(s.dir, "none"), 0) is None
        got, text = s.words(IN_LIBRARY, 128, 0, files=files)
        places = fault_places.FaultPlaces(fault_record.read_fault_file(s.core), s.image, FaultMap())
        places.file_at = Mock(wraps=places.file_at)
        assert "made_up_key_read+0x1a" in places.where(0xf000061a)
        places.file_at.assert_called_once_with(0xf000061a)
        places.file_at.reset_mock()
        assert "made_up_last+0x900" in fault_record.register_words({"ebx": 0xf0001000}, places)[0]
        places.file_at.assert_called_once_with(0xf0001000)
        assert "the faulting thread's instruction 0xf000061a: in the file libmadeup.so.3, 0x61a above where its " \
            "first mapped range begins: made_up_key_read+0x1a by the names it gives other files" in text, text
        assert "its segment registers: cs 0x23, ss 0x2b, ds 0x2b, es 0x2b, fs 0x3b, gs 0x0" in text and \
            "the other 2 threads' gs: 0x63 in 2" in text and "the faulting thread's gs is 0x0 where every other " \
            "thread's is 0x63 (no selector at all: any read through it is a protection fault)" in text, text
        assert got["odd segments"] and got["thread"] == [3, 3], got
        general = [line for line in got["lines"] if line.startswith("its general registers")][0]
        assert "eax 0x10;" in general and "ebx 0xf0001000 (in the file libmadeup.so.3, 0x1000 above where its " \
            "first mapped range begins: made_up_last+0x900 by" in general and \
            "ecx 0xf0000650 (in the file libmadeup.so.3, 0x650 above where its first mapped range begins: 0x20 past " \
            "the end of made_up_key_read, the nearest function under it" in general and \
            "esi 0x523456 (in the image, function_at_0x523000)" in general and \
            "edi 0x7f0ff040 (in memory no file backs" in general and \
            "ebp no address of the process (not kept)" in general and "41424344" not in text, general


@check
def fault_thread():
    """Check how the report identifies the faulting thread from names and blocked signals read while the process runs.
    A thread that blocks the signal Wine uses to stop its threads appears to come from a host library.
    A bad memory access on that thread with no selector in gs indicates a second fault.
    A thread that leaves the signal open looks like one Wine creates."""
    with FaultStage() as s:
        _, files = s.made_library()
        got, text = s.words(IN_LIBRARY, 128, 0, files=files)
        assert "the host's name of that thread" not in text and "second fault" not in text and \
            "thread name" not in got, text
        assert s.words(IN_LIBRARY, 128, 0, files=files, seen={}) == (got, text)
        blocks = 0xffffffff3ffbfaff     # every signal but 9, 11, 19, 31 and 32, as the driver's threads do
        seen = {5003: ("pool-0", blocks), 5001: ("image.exe", 0), 5002: ("pool-1", blocks)}
        got, text = s.words(IN_LIBRARY, 128, 0, files=files, seen=seen)
        assert "the host's name of that thread: pool-0; it blocks the signal Wine stops its own threads with: a " \
            "thread a host library made for itself, as 2 of the 3 threads are" in text and \
            "so this is the record of a second fault: a first fault came on a thread Wine did not make" in text and \
            got["thread name"] == "pool-0" and got["thread host-made"] is True and got["second fault"] is True, text
        seen[5003] = ("image.exe", 0)
        got, text = s.words(IN_LIBRARY, 128, 0, files=files, seen=seen)
        assert "the host's name of that thread: image.exe; it leaves Wine's own signals open, as a thread Wine " \
            "made does" in text and "second fault" not in text and got["thread host-made"] is False, text
        _, text = s.words(IN_LIBRARY, 128, 0, files=files, seen={7: ("other", 0)})
        assert "the host's name of that thread" not in text


@check
def fault_hidden_files():
    """A library under a hidden folder is neither named nor read."""
    with FaultStage() as s:
        made, _ = s.made_library()
        hidden = os.path.join(s.data, "libmadeup.so.3")
        shutil.copy(made, hidden)
        _, text = s.words([(0xf000061a, 0x7f0ff000)], 1, 8, files=s.files[:3] + [(0xf0000000, 0xf0003000, 0, hidden)])
        assert "made_up" not in text and "libmadeup" not in text, text


@check
def fault_in_image():
    """A fault in the image's own code, reading a mapped data file: the place by the map, the file not named."""
    with FaultStage() as s:
        places = FaultMap()
        _, text = s.words([(0x523456, 0x7f0ff000)], 2, 0x30000040, places=places)
        assert "the faulting thread's instruction 0x523456: in the image, function_at_0x523000" in text and \
            places.learnt == [0x523456], (text, places.learnt)
        assert "the address at fault 0x30000040: in a file of the run's own folders or the user's data (not named)" \
            ", 0x40 above" in text and "example_level" not in text, text
        assert "its stack pointer 0x7f0ff000: in memory no file backs (a range of 0x100000 bytes, rw-, 0xff000 into " \
            "it)" in text and "other" not in text, text
        # (an image Wine copied into memory at another base: no file names it)
        _, text = s.words([(0x10123456, 0x7f0ff000)], 1, 0, [(0x10000000, 0x10300000, 7, 0)] + s.ranges[2:], s.files[2:], base=0x10000000)
        assert "0x10123456: in the image, function_at_0x523000" in text and \
            "the address at fault 0x0: in no mapped range (0x10000000 under the start of the range above it)" in text, text
        # (a signal a process sent has no address at fault)
        _, text = s.words([(0x402000, 0x7f0ff000)], 0, 0x3e8)
        assert "the signal was sent by a process" in text and "address at fault" not in text, text


@check
def fault_record_deleted():
    """Checks that the harness reads the fault record in a run's folder and deletes it. It skips files that are not
    records and deletes a record containing some of the process's memory without reading that memory."""
    with FaultStage() as s:
        with open(os.path.join(s.dir, "core.txt"), "w") as f:
            f.write("not a record\n")
        assert fault_record.read_fault_file(os.path.join(s.dir, "core.txt")) is None and fault_record.read_fault_file(s.image) is None
        run_dir = os.path.join(s.dir, "run")
        work = os.path.join(run_dir, "work")
        os.makedirs(work)
        fr = fault_record.FaultRecord(run_dir)
        fr.folder = work
        fault_file(os.path.join(work, "core"), [(0xf0012345, 0x7f0ff000)], 1, 8, s.ranges, s.files)
        got = fr.take_report(s.image, FaultMap(), None, (s.data,))
        assert got and got["threads"] == 1 and got["address"] == "0x8" and os.listdir(work) == [], \
            (got, os.listdir(work))
        fault_file(os.path.join(work, "core.77"), [(0xf0012345, 0x7f0ff000)], 1, 8,
                   s.ranges[:2] + [(0x20000000, 0x20010000, 7, 0x3000)] + s.ranges[3:], s.files)
        fr.problem = None
        got = fr.take_report(s.image, FaultMap(), None, (s.data,))
        assert got is None and os.listdir(work) == [] and "12288 bytes of the process's memory: deleted unread" in \
            fr.problem, (got, fr.problem)


def real_fault(folder, inside):
    """Start a host process in FOLDER and send it SIGSEGV if the harness allows a fault record for the run in INSIDE.
    Return the FaultRecord and the process ID. Its problem field explains any refusal by poll.
    Raise Skip if the host cannot write a record in the process's folder here."""
    keeper = fault_record.FaultRecord(inside)
    if keeper.problem is not None:
        raise Skip("the host writes no record into a process's folder here")
    child = subprocess.Popen(["sleep", "30"], cwd=folder)
    try:
        time.sleep(0.2)
        keeper.poll(child.pid, time.time())
        if keeper.problem is None:
            with open("/proc/%d/coredump_filter" % child.pid) as f:
                assert int(f.read().strip(), 16) == 0
            child.send_signal(signal.SIGSEGV)
            assert child.wait() == -signal.SIGSEGV
    finally:
        if child.poll() is None:
            child.kill()
            child.wait()
    return keeper, child.pid


@check
def fault_record_real():
    """Check that the harness allows a real host process to leave a fault record only inside the run's folder.
    The harness reads the record and deletes it."""
    with FaultStage() as s:
        work = os.path.join(s.dir, "run", "work")
        os.makedirs(work)
        outside, _ = real_fault(s.dir, os.path.dirname(work))
        assert outside.pid is None and "outside the run's folder" in outside.problem and not os.path.exists(s.core), outside.problem
        keeper, pid = real_fault(work, os.path.dirname(work))
        if keeper.problem is not None:
            raise Skip("no real record here (%s)" % keeper.problem)
        assert keeper.where() == {"on": True, "problem": None} and keeper.folder == os.path.realpath(work)
        got = keeper.take_report(s.image, FaultMap(), None, (s.data,))
        assert got and got["signal"] == signal.SIGSEGV and got["threads"] == 1 and got["memory kept"] == 0 and \
            os.listdir(work) == [], (got, os.listdir(work))
        # (its thread's name and blocked signals were read while it ran)
        assert keeper.names.get(pid) == ("sleep", 0) and got.get("thread name") == "sleep" and \
            got.get("thread host-made") is False, (keeper.names, got.get("thread name"))
        assert "none of the process's memory in it" in got["lines"][0] and \
            "the signal was sent by a process" in got["lines"][1], got["lines"]
        return "%d mapped ranges, %d bytes of the host's own pages" % (got["ranges"], got["host pages kept"])


@check
def fault_stop_text():
    """The stop's wording: with no record asked for, with none written, and with one."""
    stop = faults.find_stop(-signal.SIGSEGV, "", "port windows: the game's main begins\n", FaultMap(), 100.0)
    assert stop["kind"] == "exit" and stop["by signal"] == signal.SIGSEGV, stop
    lines = report.stop_text(stop)
    assert "the host ended the program by signal 11 (a bad memory access), exit status -11; no crash line came " \
        "from the start-up" in lines[0] and lines[1] == \
        "  no record of the fault from the host: --fault-record was not given", lines
    lines = report.stop_text(dict(stop, **{"fault record": {"on": True, "problem": None}}))
    assert lines[1] == "  no record of the fault from the host: the host wrote none into the process's folder"
    with FaultStage() as s:
        rec, _ = s.words([(0xf0012345, 0x7effffe0)], 1, 0x7effffdc)
    stop = faults.find_stop(-signal.SIGSEGV, "", "", FaultMap(), 100.0, None, None, rec)
    lines = report.stop_text(stop)
    assert len(lines) == 8 and lines[1].startswith("  the host's record of the fault (1 threads") and \
        lines[3].startswith("  the faulting thread's instruction 0xf0012345") and \
        lines[5].startswith("  the faulting thread is number 1 of the process's 1 threads") and \
        lines[6].startswith("  its segment registers: cs 0x23") and \
        lines[7].startswith("  its general registers, by where each points: eax 0x0;"), lines
    assert "by signal" not in faults.find_stop(3, "", "", FaultMap(), 100.0), "an exit status of the program's own"


@check
def fault_option():
    """--fault-record is kept in the settings."""
    with Stage() as stage:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--fault-record"), stage.env())
        assert status == 0 and '"fault_record": true' in o and "fault record: on" in o, err + o
        status, o, err = capture(stage.argv("--dry-run", "--no-data"), stage.env())
        assert status == 0 and '"fault_record": false' in o and "fault record: on" not in o, err + o
