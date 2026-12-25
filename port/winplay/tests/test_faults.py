"""port/winplay/tests/test_faults.py: why a run stopped: the program's account of a crash, the host's record of a signal, and
the files a run asked for."""

import json
import os
import shutil
import signal
import struct
import subprocess
import time

from winplay import fault_places, fault_record, faults, files_opened, report
from winplay.tests.support import capture, check, scratch
from winplay.tests.stage import Stage


@check
def files_trace():
    """The file trace's reader on lines of Wine's file channel (the channel names the system's open call where these lines
    say OpenFile; the reader takes any name): opens by drive (Z: the host's root, another drive by the prefix's link), an
    open and its answer with another thread's lines between, failed opens and opens for writing; the system's own files only
    counted."""
    d = scratch()
    try:
        root, data, prefix = os.path.join(d, "root"), os.path.join(d, "data"), os.path.join(d, "prefix")
        os.makedirs(os.path.join(root, "z"))
        os.makedirs(os.path.join(data, "maps"))
        os.makedirs(os.path.join(prefix, "dosdevices"))
        os.makedirs(os.path.join(prefix, "drive_c", "windows"))
        os.symlink("../drive_c", os.path.join(prefix, "dosdevices", "c:"))
        for path in (os.path.join(data, "maps", "example_level.map"), os.path.join(root, "z", "cache000.map"),
                     os.path.join(data, "maps", "CAPITALS-1")):
            open(path, "wb").close()

        def name(path):
            return 'L"Z:%s"' % path.replace("/", "\\\\")
        lines = [
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(data + "/maps/example_level.map"),
            "0030:trace:file:OpenFile %s GENERIC_READ GENERIC_WRITE  creation 4 attributes 0x80"
            % name(root + "/z/cache000.map"),
            "0024:trace:file:OtherCall handle=0x1234",
            "0024:trace:file:OpenFile returning 00000058",
            "0030:trace:file:OpenFile returning 0000005C",
            'port runtime: a line of the game\'s own between them',
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(root + "/z/missing.bin"),
            "0024:warn:file:OpenFile Unable to create file %s (status c0000034)" % name(root + "/z/missing.bin"),
            "0024:trace:file:OpenFile returning FFFFFFFF",
            # the same file in other letters: Windows names are not held to their case
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(data + "/MAPS/EXAMPLE_LEVEL.MAP"),
            "0024:trace:file:OpenFile returning 00000060",
            # a file the host holds in capital letters, asked for in small ones
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(data + "/maps/capitals-1"),
            "0024:trace:file:OpenFile returning 00000070",
            '0024:trace:file:OpenFile L"C:\\\\windows\\\\system.ini" GENERIC_READ  creation 3 attributes 0x80',
            "0024:trace:file:OpenFile returning 00000064",
            '0024:trace:file:OpenFile L"\\\\\\\\.\\\\pipe\\\\example" GENERIC_READ  creation 3 attributes 0x0',
            "0024:trace:file:OpenFile returning 00000068",
            "0024:trace:file:OpenFile %s GENERIC_READ  creation 3 attributes 0x80"
            % name(root + "/z/cache000.map"),
            "0024:trace:file:OpenFile returning 0000006C",
        ]
        drives = dict((chr(ord("a") + i), os.path.join(root, chr(ord("a") + i))) for i in range(26))
        drives["d"] = data
        rows, other = files_opened.traced_files(lines, drives, prefix)
        got = dict(((r["drive"], r["path"].lower()), r) for r in rows)
        level = got[("d", "maps/example_level.map")]
        assert level["opens"] == 2 and level["failed"] == 0 and level["writes"] == 0 and level["kind"] == "file", level
        cache = got[("z", "cache000.map")]
        assert cache["opens"] == 2 and cache["writes"] == 1, cache
        capitals = got[("d", "maps/capitals-1")]
        assert capitals["opens"] == 1 and capitals["failed"] == 0 and capitals["kind"] == "file", capitals
        assert files_opened.any_case(data, "MAPS/Capitals-1") == os.path.join(data, "maps", "CAPITALS-1")
        assert files_opened.any_case(data, "maps/none") is None and files_opened.any_case(data, ".") == data
        gone = got[("z", "missing.bin")]
        assert gone["failed"] == 1 and gone["first failure"] == "no such file" and gone["kind"] == "missing", gone
        assert other == 2 and rows[0]["path"] == "maps/example_level.map", (other, rows[0])
        assert files_opened.host_path("C:\\\\windows\\\\system.ini", prefix) == os.path.join(
            os.path.realpath(prefix), "drive_c", "windows", "system.ini")
        assert files_opened.host_path("\\\\\\\\.\\\\pipe\\\\example", prefix) is None
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "4 paths in 2 drives, 2 others"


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


def fault_file(path, threads, signal_code, address, ranges, files, call_page=0xf7f00000):
    """A made-up record of a fault as a 32-bit host writes it: THREADS as (instruction, stack pointer) or (instruction, stack
    pointer, {register: value}), each with a thread id of its own (the first thread's the highest: the newest thread faults),
    RANGES as (start, end, flags, bytes kept), FILES as (start, end, offset, name)."""
    def note(kind, desc):
        return struct.pack("<III", 5, len(desc), kind) + b"CORE\0\0\0\0" + desc + b"\0" * (-len(desc) % 4)
    notes = b""
    for n, t in enumerate(threads):
        ip, sp = t[0], t[1]
        named = dict(cs=0x23, ss=0x2b, ds=0x2b, es=0x2b, fs=0x3b + 8 * n, gs=0x63)
        named.update(t[2] if len(t) > 2 else {})
        regs = [named.get(name, 0) for name in fault_record.REGS_32]
        regs[12], regs[15] = ip, sp
        thread_id = 5000 + (len(threads) if n == 0 else n)
        notes += note(1, struct.pack("<iiiHH", 11, 0, 0, 11, 0) + b"\0" * 8 + struct.pack("<i", thread_id) +
                      b"\0" * 44 + struct.pack("<17I", *regs) + b"\0" * 4)
        if n == 0:
            notes += note(0x53494749, struct.pack("<iiiI", 11, 0, signal_code, address) + b"\0" * 112)
            notes += note(6, struct.pack("<4I", 33, call_page, 0, 0))
            names = b"".join(name.encode() + b"\0" for _, _, _, name in files)
            notes += note(0x46494c45, struct.pack("<II", len(files), 4096) + b"".join(
                struct.pack("<III", start, end, offset // 4096) for start, end, offset, _ in files) + names)
    count = 1 + len(ranges)
    at = 52 + 32 * count
    table = struct.pack("<8I", 4, at, 0, 0, len(notes), 0, 0, 4)
    body_at = at + len(notes)
    body = b""
    for start, end, flags, kept in ranges:
        table += struct.pack("<8I", 1, body_at + len(body), start, 0, kept, end - start, flags, 4096)
        body += b"\0" * kept
    head = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 4, 3, 1, 0, 52, 0, 0, 52, 32, count,
                                                              0, 0, 0)
    with open(path, "wb") as f:
        f.write(head + table + notes + body)


def host_library(path, functions, base=0x1000, code_at=0x400):
    """A made-up 32-bit host library with no code in it: one loaded part (the file from CODE_AT on, at address BASE) and a
    table of the names it gives other files, FUNCTIONS as (name, address, bytes)."""
    text = b"\0" + b"".join(name.encode() + b"\0" for name, _, _ in functions)
    table, at = b"\0" * 16, 1
    for name, address, size in functions:
        table += struct.pack("<IIIBBH", at, address, size, 0x12, 0, 1)
        at += len(name) + 1
    parts_at, sections_at = 52, 52 + 32
    table_at = sections_at + 3 * 40
    text_at = table_at + len(table)
    assert text_at + len(text) <= code_at
    head = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 3, 3, 1, 0, parts_at, sections_at, 0,
                                                              52, 32, 1, 40, 3, 0)
    part = struct.pack("<8I", 1, code_at, base, base, 0x2000, 0x2000, 5, 0x1000)
    sections = b"\0" * 40 + struct.pack("<10I", 0, 11, 2, 0, table_at, len(table), 2, 1, 4, 16) + \
        struct.pack("<10I", 0, 3, 2, 0, text_at, len(text), 0, 0, 1, 0)
    body = head + part + sections + table + text
    with open(path, "wb") as f:
        f.write(body + b"\0" * (code_at + 0x2000 - len(body)))


class FaultMap:
    """A stand-in for the image's map: a place is its address."""

    def __init__(self):
        self.learnt = []

    def learn(self, addresses):
        self.learnt += list(addresses)

    def where(self, address):
        return {"text": "function_at_0x%x" % (address & ~0xfff)}


@check
def fault_records():
    """--fault-record: the host's record of a fault that ends the process by a signal is read as counts and places and holds
    none of the process's memory: where the faulting thread's instruction, the address at fault and the stack pointer lie (a
    place of the image, a mapped file by its own name, memory no file backs, no mapped range), a file of the data or of the
    run's folders never named; a record with some of the process's memory in it deleted unread; the record let on only for a
    process whose folder is inside the run's; and the stop's wording. A place in a host library is named by the library's own
    table of names (a made-up library file here), the faulting thread's place among the threads by their ids, its segment
    registers beside the other threads' (one that no other thread has is said), and where each general register points, a
    register that is no address and no small number not kept."""
    d = scratch()
    child = None
    try:
        image = os.path.join(d, "image.exe")
        with open(image, "wb") as f:
            head = bytearray(0x400)
            head[:2] = b"MZ"
            struct.pack_into("<I", head, 0x3c, 0x80)
            head[0x80:0x84] = b"PE\0\0"
            struct.pack_into("<I", head, 0x80 + 24 + 56, 0x300000)      # the image's extent once loaded
            f.write(bytes(head))
        data = os.path.join(d, "data")
        os.makedirs(os.path.join(data, "maps"))
        level = os.path.join(data, "maps", "example_level.map")
        library = "/usr/lib/made-up/libhostdraw.so.1"
        ranges = [(0x400000, 0x401000, 4, 0), (0x401000, 0x700000, 5, 0),           # the image
                  (0x20000000, 0x20010000, 7, 0),                                   # code made at run time
                  (0x30000000, 0x30100000, 4, 0),                                   # a data file, mapped
                  (0x7f000000, 0x7f100000, 6, 0),                                   # a thread's stack
                  (0xf0000000, 0xf0200000, 5, 0),                                   # a host library
                  (0xf7efc000, 0xf7f00000, 4, 0x4000), (0xf7f00000, 0xf7f02000, 5, 0x2000)]  # the host's own pages
        files = [(0x400000, 0x401000, 0, image), (0x401000, 0x700000, 0x1000, image),
                 (0x30000000, 0x30100000, 0, level), (0xf0000000, 0xf0200000, 0, library)]
        core = os.path.join(d, "core")
        # 1. a fault in a host library's code on a thread whose stack ran out
        fault_file(core, [(0xf0012345, 0x7effffe0), (0x402000, 0x7f080000), (0x20000100, 0x7f090000),
                          (0xf0000010, 0x7f0a0000)], 1, 0x7effffdc, ranges, files)
        record = fault_record.read_fault_file(core)
        assert record["signal"] == 11 and record["code"] == 1 and record["address"] == 0x7effffdc and \
            len(record["threads"]) == 4 and len(record["ranges"]) == 8 and len(record["files"]) == 4 and \
            record["memory kept"] == 0 and record["host pages kept"] == 0x6000, record
        places = FaultMap()
        got = fault_record.fault_words(record, image, places, None, (data,))
        text = "\n".join(got["lines"])
        assert "4 threads, 8 mapped ranges, 3 mapped files; none of the process's memory in it, 24576 bytes of the " \
            "host's own pages): signal 11 (a bad memory access), code 1" in text, text
        assert "the faulting thread's instruction 0xf0012345: in the file libhostdraw.so.1, 0x12345 above where its " \
            "first mapped range begins" in text, text
        assert "the address at fault 0x7effffdc: in no mapped range (0x4eefffdc above the end of the range under " \
            "it, 0x24 under the start of the range above it)" in text, text
        assert "its stack pointer 0x7effffe0: in no mapped range" in text, text
        assert "the other 3 threads' instructions: 1 in memory no file backs, 1 in the file libhostdraw.so.1, " \
            "1 in the image" in text, text
        assert "made-up/" not in text and "example_level" not in text and d not in text, text
        assert "the faulting thread is number 4 of the process's 4 threads by the host's thread ids" in text and \
            "its segment registers: cs 0x23, ss 0x2b, ds 0x2b, es 0x2b, fs 0x3b, gs 0x63" in text and \
            "the other 3 threads' gs: 0x63 in 3" in text and "the other 3 threads' fs: 0x43 in 1, 0x4b in 1, 0x53 " \
            "in 1" in text and "the faulting thread's" not in text.split("its segment registers")[1], text
        assert got["thread"] == [4, 4] and got["segments"]["gs"] == "0x63" and "odd segments" not in got
        # 1b. the same fault on a thread whose gs register holds no selector, in a function of a host library that has a
        # table of names; its registers point into the library, the image, a stack and nowhere
        made = os.path.join(d, "libmadeup.so.3")
        host_library(made, (("made_up_first", 0x1100, 0x40), ("made_up_key_read", 0x1200, 0x30),
                            ("made_up_last", 0x1300, 0)))
        files_b = files[:3] + [(0xf0000000, 0xf0001000, 0, made), (0xf0001000, 0xf0003000, 0x1000, made)]
        fault_file(core, [(0xf000061a, 0x7f0ff000, dict(gs=0, eax=0x10, ebx=0xf0001000, esi=0x523456,
                                                         edi=0x7f0ff040, ebp=0x41424344, ecx=0xf0000650)),
                          (0x402000, 0x7f080000), (0x20000100, 0x7f090000)], 128, 0, ranges, files_b)
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,))
        text = "\n".join(got["lines"])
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
        # whose thread it was: with the threads' names and blocked signals as read while the process ran, a faulting thread
        # that blocks Wine's own signal is one a host library made, and its fault with the segment registers gone is a second
        # fault; a thread that leaves that signal open is one Wine made
        assert "the host's name of that thread" not in text and "second fault" not in text and \
            "thread name" not in got, text
        blocks = 0xffffffff3ffbfaff     # every signal but 9, 11, 19, 31 and 32, as the driver's threads do
        seen = {5003: ("pool-0", blocks), 5001: ("image.exe", 0), 5002: ("pool-1", blocks)}
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,), seen)
        text = "\n".join(got["lines"])
        assert "the host's name of that thread: pool-0; it blocks the signal Wine stops its own threads with: a " \
            "thread a host library made for itself, as 2 of the 3 threads are" in text and \
            "so this is the record of a second fault: a first fault came on a thread Wine did not make" in text and \
            got["thread name"] == "pool-0" and got["thread host-made"] is True and got["second fault"] is True, text
        seen[5003] = ("image.exe", 0)
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,), seen)
        text = "\n".join(got["lines"])
        assert "the host's name of that thread: image.exe; it leaves Wine's own signals open, as a thread Wine " \
            "made does" in text and "second fault" not in text and got["thread host-made"] is False, text
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,), {7: ("other", 0)})
        assert "the host's name of that thread" not in "\n".join(got["lines"])
        names = fault_places.HostNames()
        assert names.name(made, 0x500) == "made_up_first+0x0 by the names it gives other files" and \
            names.name(made, 0x4ff) is None and names.name(made, 0x10) is None and \
            names.name(image, 0x500) is None and names.name(os.path.join(d, "none"), 0) is None
        # a library under a hidden folder is neither named nor read
        hidden = os.path.join(data, "libmadeup.so.3")
        shutil.copy(made, hidden)
        fault_file(core, [(0xf000061a, 0x7f0ff000)], 1, 8, ranges, files[:3] + [(0xf0000000, 0xf0003000, 0, hidden)])
        text = "\n".join(fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,))["lines"])
        assert "made_up" not in text and "libmadeup" not in text, text
        os.remove(hidden)
        # 2. a fault in the image's own code, reading a mapped data file: the place by the map, the file not named
        fault_file(core, [(0x523456, 0x7f0ff000)], 2, 0x30000040, ranges, files)
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, places, None, (data,))
        text = "\n".join(got["lines"])
        assert "the faulting thread's instruction 0x523456: in the image, function_at_0x523000" in text and \
            places.learnt == [0x523456], (text, places.learnt)
        assert "the address at fault 0x30000040: in a file of the run's own folders or the user's data (not named)" \
            ", 0x40 above" in text and "example_level" not in text, text
        assert "its stack pointer 0x7f0ff000: in memory no file backs (a range of 0x100000 bytes, rw-, 0xff000 into " \
            "it)" in text and "other" not in text, text
        # an image Wine copied into memory at another base: no file names it
        fault_file(core, [(0x10123456, 0x7f0ff000)], 1, 0, [(0x10000000, 0x10300000, 7, 0)] + ranges[2:], files[2:])
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), 0x10000000, (data,))
        assert "0x10123456: in the image, function_at_0x523000" in "\n".join(got["lines"]) and \
            "the address at fault 0x0: in no mapped range (0x10000000 under the start of the range above it)" in \
            "\n".join(got["lines"]), got["lines"]
        # a signal a process sent has no address at fault
        fault_file(core, [(0x402000, 0x7f0ff000)], 0, 0x3e8, ranges, files)
        got = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,))
        assert "the signal was sent by a process" in "\n".join(got["lines"]) and "address at fault" not in \
            "\n".join(got["lines"]), got["lines"]
        # not a record: a text file, and a program that is no record
        with open(os.path.join(d, "core.txt"), "w") as f:
            f.write("not a record\n")
        assert fault_record.read_fault_file(os.path.join(d, "core.txt")) is None and fault_record.read_fault_file(image) is None
        # 3. the record in a run's folder: read, then deleted; one with some of the process's memory in it deleted unread
        run_dir = os.path.join(d, "run")
        work = os.path.join(run_dir, "work")
        os.makedirs(work)
        fr = fault_record.FaultRecord(run_dir)
        fr.folder = work
        fault_file(os.path.join(work, "core"), [(0xf0012345, 0x7f0ff000)], 1, 8, ranges, files)
        got = fr.read(image, FaultMap(), None, (data,))
        assert got and got["threads"] == 1 and got["address"] == "0x8" and os.listdir(work) == [], \
            (got, os.listdir(work))
        fault_file(os.path.join(work, "core.77"), [(0xf0012345, 0x7f0ff000)], 1, 8,
                   ranges[:2] + [(0x20000000, 0x20010000, 7, 0x3000)] + ranges[3:], files)
        fr.problem = None
        got = fr.read(image, FaultMap(), None, (data,))
        assert got is None and os.listdir(work) == [] and "12288 bytes of the process's memory: deleted unread" in \
            fr.problem, (got, fr.problem)
        # 4. a real process of the host's: the record let on only when its folder is inside the run's
        fr = fault_record.FaultRecord(run_dir)
        host_note = "the host writes no record into a process's folder here"
        if fr.problem is None:
            outside = subprocess.Popen(["sleep", "30"], cwd=d)
            child = outside
            time.sleep(0.2)
            fr.poll(outside.pid, time.time())
            assert fr.pid is None and "outside the run's folder" in fr.problem, fr.problem
            outside.kill()
            outside.wait()
            assert not [n for n in os.listdir(d) if n.startswith("core") and n not in ("core", "core.txt")]
            fr = fault_record.FaultRecord(run_dir)
            child = subprocess.Popen(["sleep", "30"], cwd=work)
            time.sleep(0.2)
            fr.poll(child.pid, time.time())
            if fr.problem is None:
                assert fr.where() == {"on": True, "problem": None} and fr.folder == os.path.realpath(work)
                with open("/proc/%d/coredump_filter" % child.pid) as f:
                    assert int(f.read().strip(), 16) == 0
                child.send_signal(signal.SIGSEGV)
                assert child.wait() == -signal.SIGSEGV
                got = fr.read(image, FaultMap(), None, (data,))
                assert got and got["signal"] == 11 and got["threads"] == 1 and got["memory kept"] == 0 and \
                    os.listdir(work) == [], (got, os.listdir(work))
                # its thread's name and blocked signals were read while it ran
                assert fr.names.get(child.pid) == ("sleep", 0) and got.get("thread name") == "sleep" and \
                    got.get("thread host-made") is False, (fr.names, got.get("thread name"))
                assert "none of the process's memory in it" in got["lines"][0] and \
                    "the signal was sent by a process" in got["lines"][1], got["lines"]
                host_note = "a real process's record read (%d mapped ranges, %d bytes of the host's own pages) " \
                    "and deleted" % (got["ranges"], got["host pages kept"])
            else:
                host_note = "no real record here (%s)" % fr.problem
                child.kill()
                child.wait()
            child = None
        # 5. the stop's wording, and the option
        stop = faults.find_stop(-11, "", "port windows: the game's main begins\n", FaultMap(), 100.0)
        assert stop["kind"] == "exit" and stop["by signal"] == 11, stop
        lines = report.stop_text(stop)
        assert "the host ended the program by signal 11 (a bad memory access), exit status -11; no crash line came " \
            "from the start-up" in lines[0] and lines[1] == \
            "  no record of the fault from the host: --fault-record was not given", lines
        lines = report.stop_text(dict(stop, **{"fault record": {"on": True, "problem": None}}))
        assert lines[1] == "  no record of the fault from the host: the host wrote none into the process's folder"
        fault_file(core, [(0xf0012345, 0x7effffe0)], 1, 0x7effffdc, ranges, files)
        rec = fault_record.fault_words(fault_record.read_fault_file(core), image, FaultMap(), None, (data,))
        stop = faults.find_stop(-11, "", "", FaultMap(), 100.0, None, None, rec)
        lines = report.stop_text(stop)
        assert len(lines) == 8 and lines[1].startswith("  the host's record of the fault (1 threads") and \
            lines[3].startswith("  the faulting thread's instruction 0xf0012345") and \
            lines[5].startswith("  the faulting thread is number 1 of the process's 1 threads") and \
            lines[6].startswith("  its segment registers: cs 0x23") and \
            lines[7].startswith("  its general registers, by where each points: eax 0x0;"), lines
        assert "by signal" not in faults.find_stop(3, "", "", FaultMap(), 100.0), "an exit status of the program's own"
        with Stage() as stage:
            status, o, err = capture(stage.argv("--dry-run", "--no-data", "--fault-record"), stage.env())
            assert status == 0 and '"fault_record": true' in o and "fault record: on" in o, err + o
            status, o, err = capture(stage.argv("--dry-run", "--no-data"), stage.env())
            assert status == 0 and '"fault_record": false' in o and "fault record: on" not in o, err + o
        return "6 made-up records, one in a made-up host library with a table of names; %s" % host_note
    finally:
        if child is not None and child.poll() is None:
            child.kill()
            child.wait()
        shutil.rmtree(d, ignore_errors=True)
