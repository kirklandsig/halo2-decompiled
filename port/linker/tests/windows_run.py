"""Test how the linker handles missing and duplicate definitions and runs Windows programs.

Start with check_windows_tables for definitions across two C libraries and the
stand-ins a run needs. For a run, start with check_windows_drives for the files
it keeps, check_windows_log for its output and check_windows_sample for values
read from memory. check_windows_requests tests thread locations during a run.
check_windows_places and check_windows_places_at_crash test the reports at the
time limit and at a crash.
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path
from unittest.mock import patch

from linker.windows_objects import COFF_I386, PE_HEADER_OFFSET, PE_SIGNATURE

from .case import failed, fresh, options_with, refusals_missed, rel, small_link, verdict


# windrives: the stand-in for the Wine command: "wine IMAGE", with the run's settings in its environment. It says how many
# files the drives held, adds a line to a file on each drive HALO2_PORT_TEST_DRIVES names, writes a dummy frame and
# its .txt file, and announces the call to main
WINDRIVES_WINE = """#!%s -I
import os, sys
root = os.environ["HALO2_PORT_ROOT"]
if not root.startswith("Z:/") or not os.path.isfile(sys.argv[1]):
    sys.exit(90)
root = root[2:]
drives = [d for d in os.listdir(root) if len(d) == 1]
print("test: root " + root)
print("test: locale " + os.environ.get("LC_ALL", ""))
print("test: %%d files before" %% sum(len(n) for d in drives for t, s, n in os.walk(os.path.join(root, d))))
for d in os.environ["HALO2_PORT_TEST_DRIVES"]:
    os.makedirs(os.path.join(root, d), exist_ok=True)
    with open(os.path.join(root, d, "made.txt"), "a") as f:
        f.write("a run\\n")
frame = os.environ["HALO2_PORT_FRAME_FILE"]
for name in (frame, frame + ".txt"):
    with open(name[2:], "w") as f:
        f.write("x")
sys.stderr.write("port windows: start-up done; calling main\\n")
"""


class DriveRuns:
    """Runs of the Windows program with a stand-in for the Wine command (WINDRIVES_WINE), its program and map made up.
    run clears the windows folder first and gives what each left: its line and rows, the folder and locale the program
    was given (root, locale), how many files the drives held before it, all files under the root after it with their
    line counts (left), and the frame files (frames)."""

    SETTINGS = ("HALO2_PORT_TEST_DRIVES", "HALO2_PORT_DRIVE_N", "HALO2_PORT_DRIVE_U", "HALO2_PORT_DRIVE_Z")

    def __init__(self, link, probe, folder):
        self.link, self.probe, self.folder, self.out = link, probe, folder, folder / "windows"
        self.wine = folder / "wine"
        self.wine.write_text(WINDRIVES_WINE % sys.executable)
        self.wine.chmod(0o755)

    def run(self, drives, port_root=None, keep=False):
        shutil.rmtree(self.out, ignore_errors=True)
        self.out.mkdir()
        caller = dict((name, os.environ.pop(name)) for name in self.SETTINGS if name in os.environ)
        os.environ["HALO2_PORT_TEST_DRIVES"] = drives
        try:
            line = self.link.run_windows_program(self.windows_link(port_root, keep))[0]
        finally:
            del os.environ["HALO2_PORT_TEST_DRIVES"]
            os.environ.update(caller)
        rows = [row.split("\t") for row in (self.out / "run.txt").read_text().splitlines()]
        log = (self.out / "run.log").read_bytes().decode("utf-8", "backslashreplace")
        said = lambda form: (re.findall(form, log, re.M) or [None])[0]
        root = Path(port_root) if port_root else self.out / "run" / "root"
        return argparse.Namespace(
            line=line, rows=dict((row[0], row[2:4]) for row in rows), root=said(r"^test: root (.*)$"),
            locale=said(r"^test: locale (.*)$"), before=int(said(r"^test: (\d+) files before$")),
            left=dict((str(p.relative_to(root)), len(p.read_text().splitlines())) for p in sorted(root.rglob("*")) if p.is_file())
            if root.exists() else None, frames=sorted(p.name for p in (self.out / "run").glob("frame.bmp*")))

    def windows_link(self, port_root, keep):
        """Return a substitute for WindowsLink that lets run_windows_program test the drive folders.
        The linker writes a dummy executable and an empty map. The compiler reports success
        without running, and WINDRIVES_WINE takes the place of Wine."""
        options = options_with(self.link, windows_run=5.0, frame=0, port_root=str(port_root) if port_root else None, keep_run_files=keep)
        done = subprocess.CompletedProcess([], 0, "", "")

        def linked(library, image, flags=(), more=()):
            image.write_bytes(b"MZ")
            image.with_suffix(".map").write_text("")
            return done
        return argparse.Namespace(
            args=options, out=self.out, link=small_link(self.folder, args=options), libraries=["msvcrt"], plain={}, rows=[],
            runtime=argparse.Namespace(no_randomization=None), run_linker=linked,
            files=argparse.Namespace(run=lambda command: done),
            probe=argparse.Namespace(wine_ready=lambda: (str(self.wine), None), WINDOWS_PORT_CC=self.probe.WINDOWS_PORT_CC,
                                     WINDOWS_HOST_HEADERS=self.probe.WINDOWS_HOST_HEADERS))


def check_windows_drives(link, probe, out):
    """The Windows run's console drives: in a folder of the run's own, gone after it; in --port-root's, where
    --keep-run-files leaves what a run made for the next one, and without it the old drives keep the run's writes."""
    folder, faults = fresh(out / "windrives"), []
    runs, kept, letters = DriveRuns(link, probe, folder), folder / "kept", folder / "\u043f\u0430\u043f\u043a\u0430 \u0438\u0433\u0440\u044b"
    new, first = runs.run("nz"), runs.run("nz", kept, True)
    kept.mkdir(exist_ok=True)
    (kept / "note.txt").write_text("not a drive\n")
    second, third, other = runs.run("nz", kept, True), runs.run("nuz", kept), runs.run("n", letters, True)
    size, own, there = "1 file, 0.0 MB nominal", rel(runs.out / "run" / "root"), rel(kept)
    both, gone = "n: %s, z: %s" % (size, size), "deleted after reading: the drive folder%s and the frame file"
    for what, run, names, want in (
            ("a fresh run", new, ("root", "before", "left", "frames"), [str(runs.out / "run" / "root"), 0, None, []]),
            ("the first kept run", first, ("root", "before", "left", "frames"),
             [str(kept), 0, {"n/made.txt": 1, "z/made.txt": 1}, ["frame.bmp", "frame.bmp.txt"]]),
            ("the second kept run", second, ("root", "before", "left"),
             [str(kept), 2, {"n/made.txt": 2, "note.txt": 1, "z/made.txt": 2}]),
            ("a run on the kept folder without --keep-run-files", third, ("before", "left", "frames"),
             [2, {"n/made.txt": 3, "note.txt": 1, "z/made.txt": 3}, []]),
            ("a run in a folder named in Cyrillic", other, ("root", "locale", "before", "left"),
             [str(letters), "C.UTF-8", 0, {"n/made.txt": 1}])):
        got = [getattr(run, name) for name in names]
        if got != want:
            faults.append("%s: %r, expected %r" % (what, got, want))
    for what, run, drives, deleted in (
            ("a fresh run", new, [both, own], [gone % "s n:, z:", own]), ("the first kept run", first, [both, there], None),
            ("the second kept run", second, [both, there], None),
            ("a run without --keep-run-files", third, None, [gone % " u:", there]),
            ("a run in a folder named in Cyrillic", other, ["n: " + size, rel(letters)], None)):
        if drives and run.rows.get("drives") != drives or run.rows.get("deleted") != deleted:
            faults.append("%s: the rows %s" % (what, run.rows))
        if "the drives after the run (%s): " % (drives or deleted)[1] not in run.line or \
                ("deleted after reading" in run.line) != bool(deleted):
            faults.append("%s: the line %r" % (what, run.line))
    shutil.rmtree(folder)
    return verdict("windows drives", faults, "a run's drives in a folder of its own, gone after it; with --port-root and "
                   "--keep-run-files the second run found the first's %d files, the program given the folder as a Z: path; "
                   "without --keep-run-files the drives there before the run kept with its writes, a loose file left; a folder "
                   "named in Cyrillic found by its name, in a UTF-8 locale" % second.before)


def check_port_root_refused(out):
    """--port-root with a file's name, or with none, is refused by link.py itself before anything is made."""
    file = out / "port-root-file.txt"
    file.write_text("a file\n")
    run = ["--compiler", "clang", "--windows", "--windows-run", "5", "--port-root"]
    faults = refusals_missed("link-test-root", ((run + [str(file)], "is not a folder"), (run + [""], "no folder named")))
    file.unlink()
    return verdict("port root", faults, "a file's name, and none, are refused before anything is made")


def check_windows_run_alone_refused(out):
    """--windows-run without --windows, which makes the program to run, is refused before anything is made."""
    said = "--windows-run goes with --windows"
    # (with --check-tools a link.py that takes the options ends at once and makes no program)
    faults = refusals_missed("link-test-run-alone", ((["--check-tools", "--windows-run", "5"], said),
                                                     (["--check-tools", "--run", "5", "--windows-run"], said)))
    return verdict("windows run alone", faults, "refused before anything is made, also beside a Linux run")


# winsample: the made-up image's places (offsets from its first byte) and its map; the stand-in process writes a pointer to a
# record and one to a game time record, then counts a global three times and the game time with it
WINSAMPLE_SIZE = 0x2000
WINSAMPLE_PLACES = {"value": 0x1000, "pointer": 0x1010, "times": 0x1020, "record": 0x1100, "clock": 0x1200}

WINSAMPLE_CHILD = r"""
import ctypes, mmap, os, struct, sys, time
# the image file mapped from its first byte below 4 GB, as a 32-bit
# process has it (its pointers are 4 bytes): private, at the first free
# place of a few tried (mmap's MAP_FIXED_NOREPLACE)
MAP_FIXED_NOREPLACE = 0x100000  # Linux refuses to replace an existing mapping at the requested address
libc = ctypes.CDLL(None, use_errno=True)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]
fd = os.open(sys.argv[1], os.O_RDONLY)
size = os.fstat(fd).st_size
base = None
for hint in range(0x30000000, 0x70000000, 0x01000000):
    got = libc.mmap(hint, size, mmap.PROT_READ | mmap.PROT_WRITE, mmap.MAP_PRIVATE | MAP_FIXED_NOREPLACE, fd, 0)
    if got == hint:
        base = got
        break
if base is None:
    sys.exit("no place below 4 GB")
m = (ctypes.c_char * size).from_address(base)
struct.pack_into("<I", m, %(record)d + 8, 0xabcd)
struct.pack_into("<I", m, %(pointer)d, base + %(record)d)
struct.pack_into("<I", m, %(times)d, base + %(clock)d)
struct.pack_into("<i", m, %(clock)d + %(offset)d, 40)
time.sleep(0.6)
for i in range(3):
    struct.pack_into("<I", m, %(value)d, i + 1)
    struct.pack_into("<i", m, %(clock)d + %(offset)d, 41 + i)
    time.sleep(0.3)
time.sleep(0.4)
"""


def winsample_map(base, code=None):
    """A made-up lld-link map of the winsample image: a code section with two functions (one a C name; or code's [(offset,
    name, object)]), a data section with the globals the stand-in process writes (Microsoft names, and one C name) and the
    script threads' other globals at zero."""
    owners = dict((n, o) for a, n, o in code or ())
    rows = ([(1, a, n) for a, n, o in code] if code else
            [(1, 0x10, "?port_test_function@@YAXXZ"), (1, 0x80, "_port_test_c_function")]) + [
            (3, WINSAMPLE_PLACES["value"], "?g_4e0001@@3IA"), (3, WINSAMPLE_PLACES["pointer"], "_port_test_pointer"),
            (3, WINSAMPLE_PLACES["times"], "?g_game_time_globals@@3PAUs_game_time_globals@@A"),
            (3, 0x1030, "?g_hs_threads@@3PAUs_record_pool@@A"), (3, 0x1034, "?g_hs_expression_nodes@@3PAUs_record_pool@@A"),
            (3, 0x1038, "?g_hs_functions_table@@3PAXA")]
    lines = [" image-run", "", " Preferred load address is %016x" % base, "",
             " Start         Length     Name                   Class",
             " 0001:00000000 00000100H .text                   CODE",
             " 0003:00000000 00002000H .data                   DATA", "",
             "  Address         Publics by Value              Rva+Base               Lib:Object", ""]
    for section, offset, name in rows:
        lines.append(" %04x:%08x       %-40s %016x     %s" % (section, offset, name, base + offset,
                                                             owners.get(name, "made-up.obj")))
    return "\n".join(lines) + "\n"


# winsample's threads' places on request: a made-up Windows image whose one code section holds the file's first 0x200 bytes,
# with five functions that call one another by displacement, each call's return address 8 bytes into its function: main calls
# a game function, that one another, that one a port function (shown without a frame pointer), which
# calls a second port function, where the main thread is; and a sixth that calls main (a stale return address's call)
WINREQUEST_CODE = [(0x40, "_port_test_wait", "port__test.obj"), (0x50, "_port_test_present", "port__test.obj"),
                   (0x60, "?port_test_frame@@YAXXZ", "unknown_test.obj"),
                   (0x70, "?port_test_loop@@YAXXZ", "unknown_test.obj"), (0x80, "_main", "port__link__start.obj"),
                   (0x90, "_port_test_other", "port__test.obj")]

WINREQUEST_CALLS = [(0x50, 0x40), (0x60, 0x50), (0x70, 0x60), (0x80, 0x70), (0x90, 0x80)]


def winrequest_image():
    """The made-up image's bytes: the two signatures and the section table pe_reader reads (the header at 0x100, one section
    of code from the file's first byte), and at each of WINREQUEST_CALLS' functions three bytes, then a call by displacement
    to the function it names."""
    data = bytearray(WINSAMPLE_SIZE)
    data[0:2] = b"MZ"
    pe = 0x100
    struct.pack_into("<I", data, PE_HEADER_OFFSET, pe)
    coff = struct.pack("<HH16x", COFF_I386, 1)   # one section, no optional header
    code_size = 0x200
    readable_executable_code = 0x60000020
    section = struct.pack("<8sIIII12xI", b".text", code_size, 0, code_size, 0, readable_executable_code)
    header = PE_SIGNATURE + coff + section
    data[pe:pe + len(header)] = header
    for at, target in WINREQUEST_CALLS:
        data[at + 3] = 0xe8
        struct.pack_into("<i", data, at + 4, target - (at + 8))
    return bytes(data)


def winrequest_lines(number, base, sp=0x0032f000):
    """Return the thread list that Windows startup writes for a request, with the test image loaded at base.
    The main thread is in port_test_wait. Its callers, in order, are port_test_present, port_test_frame,
    port_test_loop and main. A second thread is outside the image and has one stack word.

    The main stack starts with one word, then a saved frame pointer beside the return address into port_test_present.
    The next return address is stale. Its call goes to main. The reader must skip it to find the return address
    into port_test_frame. That function's frame holds the next frame pointer and the return address into port_test_loop.
    The frame for port_test_loop leads back to main. Changing sp moves the stack addresses in the chain with it."""
    words = [0x11111111, sp + 0x20, base + 0x58, 0, base + 0x98, base + 0x68, 0, 0,
             sp + 0x30, base + 0x78, 0, 0, sp + 0x40, base + 0x88, 0, 0, 0, 0]
    return [
        "port windows: the threads at request %d: 2 (the requests' own thread left out), each held still in turn; "
        "up to 64 stack words each, from the stack pointer up" % number,
        "port windows: thread 0x00000024 (the main thread) at 0x%08x (image base 0x%08x); stack pointer 0x%08x, "
        "top 0x00340000; stack words: %s" % (base + 0x44, base, sp, " ".join("0x%08x" % w for w in words)),
        "port windows: thread 0x00000030 at 0x7bc3a0b1 (image base 0x%08x); stack pointer 0x0062fe00, top "
        "0x00640000; stack words: 0x00000001" % base,
        "port windows: the threads' places end (lines written: 2)"]


class WinRequestAnswers(threading.Thread):
    """A stand-in for the Windows start-up's requests thread: whenever the request's file is there, it writes a list
    (winrequest_lines) to the errors file and removes the request's file, as the start-up does; the image's place is the
    stand-in process's (windows_image_process), looked for until found. skip: the requests (counted from 1) it leaves
    unanswered, the file left where it is."""

    def __init__(self, link, request_file, errs_file, image_file, marker, skip=()):
        threading.Thread.__init__(self, daemon=True)
        self.link, self.request, self.errs, self.image, self.marker = link, request_file, errs_file, image_file, marker
        self.skip, self.seen, self.written, self.done, self.base = set(skip), 0, 0, threading.Event(), None
        self.skipping_request = False

    def run(self):
        while not self.done.wait(0.01):
            if not self.request.exists():
                self.skipping_request = False
                continue
            if self.skipping_request:
                continue
            if self.base is None:
                found = self.link.windows_image_process(self.image, self.marker)
                if not found:
                    continue
                self.base = found[1]
            self.seen += 1
            if self.seen in self.skip:
                # Count this request only once, even if the sampler leaves the file in place for several polls.
                self.skipping_request = True
                continue
            self.written += 1
            with open(self.errs, "a") as f:
                f.write("a line of the game's\n" + "\n".join(winrequest_lines(self.written, self.base)) + "\n")
            try:
                self.request.unlink()
            except OSError:
                pass

    def stop(self):
        self.done.set()
        self.join(5)


def check_windows_tables(link, out):
    """Check missing names and duplicate definitions across two C libraries, including which stand-ins a run needs."""
    folder = fresh(out / "windows-tables")
    # Supply the linker results directly so this check needs no Windows tools or DLLs.
    windows = link.WindowsLink.__new__(link.WindowsLink)
    windows.out = folder
    windows.images = [
        link.Image("second", None, {"_data": ["b"], "_other": ["c"]}, {"_b": (["b", "c"], "c")}, ""),
        link.Image("first", None, {"_data": ["a"], "_call": ["a"], "__imp__skip": ["a"]},
                   {"_b": (["a", "b"], "a"), "_a": (["b", "c"], "")}, "")]
    windows.group_of = lambda name: ("platform", name)
    windows.group_missing()
    windows.list_duplicates()
    duplicates = (folder / "duplicates.tsv").read_text().splitlines()[1:]
    faults = []
    if duplicates != ["_a\t_a\tb, c\t\tfirst", "_b\t_b\ta, b\ta\tfirst", "_b\t_b\tb, c\tc\tsecond"]:
        faults.append("duplicates.tsv: %s" % duplicates)
    data = [(r.name, r.where, r.objects, libraries) for r, libraries in windows.rows if r.mangled == "_data"]
    if data != [("data", "data", ["a", "b"], ["second", "first"])]:
        faults.append("missing data: %s" % data)
    windows.link = small_link(folder, tables={"a": [("data", "D", 20), ("call", "T", 0)]})
    # Without a Linux definition, the linker checks the Microsoft name and whether the readable name contains "(".
    for mangled, plain in (("?value@@3HA", "int value"), ("?f@@YAXXZ", "void f()"), ("?unknown", "unknown")):
        windows.rows.append((link.Missing("platform", plain, mangled, [], "", "", ""), ["first"]))
    got = link.missing_kinds(windows, "first")
    want = ([("_call", "call", "platform"), ("?f@@YAXXZ", "void f()", "platform")],
            [("_data", 20), ("?value@@3HA", link.WINDOWS_GLOBAL_DEFAULT_SIZE), ("?unknown", link.WINDOWS_GLOBAL_DEFAULT_SIZE)])
    if got != want:
        faults.append("stand-ins: %s" % (got,))
    windows.link.tables["a"].append(("other", "D", 1))
    if link.missing_kinds(windows, "second")[1] != [("_data", 20), ("_other", link.WINDOWS_GLOBAL_MIN_SIZE)]:
        faults.append("wrong allocation for a one-byte global")
    return verdict("windows tables", faults, "duplicates ordered by name and library, missing functions and globals separated")


def check_windows_log(link):
    """windows/run.log: each stream's last characters under plain headings, by which a harness reads the run folder's whole
    streams; and the words for the streams it cut, each with its length and its whole file, none for those that fit."""
    keep, lines, faults = link.RUN_LOG_KEEP, ["frame %06d \xe9\n" % i for i in range(link.RUN_LOG_KEEP // 10)], []
    long = "".join(lines)
    plain, desk = link.windows_run_log("short\n", long), link.windows_run_log("short\n", long, long)
    want = "--- standard output\nshort\n\n--- standard error\n%s\n" % long[-keep:]
    if plain != want or desk != want + "\n--- Wine's own standard error\n%s\n" % long[-keep:]:
        faults.append("the text: %r ... %r" % (plain[:80], desk[-80:]))
    whole = "(%d characters, %d lines; the whole of it in windows/run/" % (len(long), len(lines))
    for streams, names in ((("short\n", long), ["stderr"]), ((long, "short\n", long), ["stdout", "wine-stderr"]),
                           (("short\n", "short\n"), []), (("short\n", "", "short\n"), []), (("x" * keep,) * 3, [])):
        said = link.windows_log_cut(*streams)
        if names and not said.startswith("run.log keeps the last %d characters of each "
                                         "stream" % keep) or bool(said) != bool(names) or \
                re.findall(re.escape(whole) + r"([\w-]+)\.txt\)", said) != names:
            faults.append("the words for %s cut: %r" % (names or "nothing", said))
    return verdict("windows log", faults, "each stream's last %d characters under plain headings (a desktop start's Wine stream "
                   "after them), and the streams it cuts named with their whole files" % keep)


def check_windows_crash_line(link):
    """The start-up's crash line, with which a stack overflow ends too, is read as a crash, and its note about the overflow's own
    thread is not taken for it; the two exceptions the start-up treats on their own are named in words."""
    line = "port windows: crash: exception 0xc00000fd at 0x00412345 (image base 0x00400000); stack: 0x00401234 0x00402345"
    crash = link.WINDOWS_CRASH_RE.search("port windows: crash: the stack overflow's own thread did not end the program in time; "
                                         "the thread that overflowed ends it\n" + line + "\n")
    faults = [] if crash and crash.groups() == ("c00000fd", "00412345", "00400000", None, None, "0x00401234 0x00402345") and \
        link.windows_end_kind(None, crash, False, False, 3, False) == "fault" else ["the line reads %s" % (crash and crash.groups(),)]
    for how in ("reading", "writing", "running"):
        crash = link.WINDOWS_CRASH_RE.search(line.replace("; stack", "; %s 0x00000000; stack" % how))
        if not crash or crash.group(4, 5, 6) != (how, "00000000", "0x00401234 0x00402345"):
            faults.append("%s: the line reads %s" % (how, crash and crash.groups()))
    for code, words in (("c00000fd", "a stack overflow"), ("C0000005", "an access violation"), ("c0000094", ""), ("zz", "")):
        if link.windows_exception_words(code) != words:
            faults.append("%s is %r" % (code, link.windows_exception_words(code)))
    return verdict("windows crash", faults, "the crash line read, a stack overflow and an access violation named")


class SampledProcess:
    """A host process that stands in for the Windows run's (WINSAMPLE_CHILD), its made-up program and map, and a WindowsSampler
    that reads it while it runs."""

    def __init__(self, link, folder, image=b"MZ" + bytes(WINSAMPLE_SIZE - 2), code=None):
        self.link, self.image, self.map = link, folder / "image-run.exe", folder / "image-run.map"
        self.image.write_bytes(image)
        self.map.write_text(winsample_map(link.WINDOWS_BASE, code))
        self.root = "Z:" + str(folder / "run" / "root")
        self.marker = "HALO2_PORT_ROOT=" + self.root

    def sampled(self, sampler, during_run=None):
        """Run the child under the sampler and return the sampler after the child exits.
        If supplied, during_run receives the child process immediately after it starts."""
        reader = self.link.WindowsProgressReader(self.image, self.marker, [], time.monotonic(), sampler)
        script = WINSAMPLE_CHILD % dict(WINSAMPLE_PLACES, offset=self.link.GAME_TIME_OFFSET)
        reader.start()
        try:
            with subprocess.Popen([sys.executable, "-I", "-c", script, str(self.image)],
                                  env=dict(os.environ, HALO2_PORT_ROOT=self.root)) as child:
                if during_run:
                    during_run(child)
            reader.join(5)
        finally:
            reader.stop()
        return sampler


def check_windows_globals(link, out):
    """The map's names for the samples: a global by its plain name, no code's; and a function by an address in it."""
    folder = fresh(out / "windows-globals")
    file = folder / "image-run.map"
    file.write_text(winsample_map(link.WINDOWS_BASE) +
                    " 0003:00000004 _port_test_pointer 00400004 second.obj\n"
                    " 0003:00000008 _bad_address garbage bad.obj\n"
                    " bad:location _bad_section 0040000c bad.obj\n")
    reads, read_symbols = [], link.windows_map_symbols

    def counted(path):
        reads.append(path)
        return read_symbols(path)

    with link.replaced(windows_map_symbols=counted):
        sampler = link.WindowsSampler(file, 0.2)
    names = sampler.watch_addrs
    want = dict((name, link.WINDOWS_BASE + at) for name, at in (
        ("g_4e0001", WINSAMPLE_PLACES["value"]), ("port_test_pointer", WINSAMPLE_PLACES["pointer"]),
        ("g_game_time_globals", WINSAMPLE_PLACES["times"]), ("g_hs_threads", 0x1030), ("g_hs_expression_nodes", 0x1034),
        ("g_hs_functions_table", 0x1038)))
    faults = []
    if reads != [file]:
        faults.append("sampler read the map %d times" % len(reads))
    rows, owners = link.windows_map(file)
    if owners.get("_port_test_pointer") != "made-up.obj" or (link.WINDOWS_BASE + 4, "_port_test_pointer") not in rows or \
            "bad.obj" in owners.values():
        faults.append("duplicate or malformed symbols: %s" % owners)
    start, name, _ = sampler.code.function(link.WINDOWS_BASE + 0x18) or (0, "none", None)
    shutil.rmtree(folder)
    if names != want or start != link.WINDOWS_BASE + 0x10 or "port_test_function" not in name:
        faults.append("%s (want %s); the function at +0x18 %s" % (names, want, name))
    return verdict("windows globals", faults,
                   "%d data names from a made-up map, its code names left out, a function by address (%s)" % (len(names), name))


def check_windows_picture(link, out):
    """Check the bitmap checksum and pixel counts, including missing and incomplete frames."""
    folder = fresh(out / "windows-picture")
    frame = folder / "frame.bmp"
    sampler = link.WindowsSampler(folder / "empty.map", 0.2, frame)
    # A black pixel followed by two of the same color.
    pixels = bytes(4) + b"\x01\x02\x03\0" * 2
    # The file header gives the pixel offset. The 40-byte information header describes one row of 32-bit pixels.
    info = struct.pack("<IiiHHIIiiII", 40, 3, 1, 1, 32, 0, len(pixels), 0, 0, 0, 0)
    header = struct.Struct("<2sIHHI")
    offset = header.size + len(info)
    bitmap = header.pack(b"BM", offset + len(pixels), 0, 0, offset) + info + pixels
    for i, content in enumerate((None, b"bad", bitmap[:-1], bitmap)):
        if content is not None:
            frame.write_bytes(content)
        sampler.take(lambda address, size: None, i)
    got = [sample[3] for sample in sampler.samples]
    faults = [] if got == [None, None, None, ("366145be", 2, 2)] else ["pictures: %s" % got]
    # A complete frame on a second read cannot supply the missing pixels for the first read's checksum.
    with patch.object(Path, "read_bytes", side_effect=[bitmap[:-1], bitmap]) as read:
        picture = sampler.picture()
        if picture is not None or read.call_count != 1:
            faults.append("incomplete frame: %s from %d reads" % (picture, read.call_count))
    return verdict("windows picture", faults, "only a complete bitmap gives a checksum and pixel counts")


def check_windows_sample(link, out):
    """The Windows run's samples, from a stand-in for its process: a global that counts, a field through its pointer, the game's
    time; a name the program lacks is named and not read; and the lists written of them."""
    folder = fresh(out / "winsample")
    process = SampledProcess(link, folder)
    sampler = process.sampled(link.WindowsSampler(process.map, 0.2, None, [
        "g_4e0001", "deep=port_test_pointer->8", "g_game_time_globals->%d" % link.GAME_TIME_OFFSET, "g_4e0999"]))
    values, times = [v for _, v in sampler.watched], [scripts[0] for _, _, scripts, _ in sampler.samples if scripts]
    note, rows = link.write_samples(folder, sampler, lambda a: "0x%x" % a, lambda f: True)
    head, watched = (folder / "samples.tsv").read_text().splitlines()[0], (folder / "watch.tsv").read_text()
    faults = []
    if not values or values[-1] != [3, 0xabcd, 43] or [v[0] for v in values] != sorted(v[0] for v in values) or \
            len(sampler.watches) != 3 or not sampler.delta or times[:1] + times[-1:] != [40, 43]:
        faults.append("watched %s, game times %s, the program moved by %#x" % (values[-3:], times, sampler.delta))
    if sampler.watch_bad != ["g_4e0999"] or "not in the image" not in sampler.watch_why.get("g_4e0999", ""):
        faults.append("not read %s" % sampler.watch_why)
    if head != "seconds\tgame time\tpicture" or not {"game time", "watched"} <= set(r[1] for r in rows) or "0xabcd" not in watched or \
            "g_4e0001 changed 3 times" not in note or "no thread's place" not in note:
        faults.append("the lists: %s; %s; %s" % (head, [r[1] for r in rows], note))
    shutil.rmtree(folder)
    return verdict("windows sample", faults, "a stand-in for the run's process, its program moved by %#x, sampled %d times while "
                   "it ran: a global counted to 3, a field through its pointer, the game time 40 to 43, a missing name not "
                   "read" % (
                       sampler.delta, len(sampler.samples)))


# who the main thread is called from in winrequest_image's code: the functions, and how each was found
REQUEST_CALLERS = [("port_test_present", "frame"), ("port_test_frame", "call"), ("port_test_loop", "frame"), ("main", "frame")]


def request_rows_right(link, sampler, rows):
    """Whether an answered request's rows are the made-up ones: the main thread in the program's code with its chain of callers,
    and a thread outside the program."""
    main, other = [r for r in rows if r[1]], [r for r in rows if not r[1]]
    if len(main) != 1 or len(other) != 1:
        return False
    number, _, doing, _, at, chain, *_ = main[0]
    place = sampler.code.function(at)
    callers = [((sampler.code.function(address - 1) or (0, "?"))[1], how) for address, how in chain]
    return number == 0x24 and doing == link.WINDOWS_IN_IMAGE and place and "port_test_wait" in place[1] and \
        place[2] == "port__test.obj" and len(callers) == 4 and \
        all(want in name and how == found for (want, found), (name, how) in zip(REQUEST_CALLERS, callers)) and \
        other[0][2] == link.WINDOWS_OUTSIDE and not other[0][5] and other[0][4] == 0x7bc3a0b1


def request_log(folder):
    """Start the error log with the line that announces the call to main."""
    errors = folder / "stderr.txt"
    errors.write_text("port windows: start-up done; calling main\n")
    return errors


def check_windows_requests(link, out):
    """Check that each answered request gives the main thread's caller chain and a thread outside the program.
    The sampler follows the port function's saved frame pointer. It finds the intervening game function
    by its call instruction and skips a stale return address.
    winrequest_image supplies real call instructions in a made-up program. A stand-in for the thread
    that answers requests skips the second request so the test also checks samples without thread locations."""
    folder = fresh(out / "windows-requests")
    process = SampledProcess(link, folder, winrequest_image(), WINREQUEST_CODE)
    errors, request = request_log(folder), folder / "places-request"
    requests = link.WindowsPlaceRequests(request, errors, 0.3)
    answers = WinRequestAnswers(link, request, errors, process.image, process.marker, skip=(2,))
    answers.start()
    sampler = process.sampled(link.WindowsSampler(process.map, 0.2, None, [], None, requests))
    answers.stop()
    answered, count = [rows for _, rows, _, _ in sampler.samples if rows], len(sampler.samples)
    faults = []
    if not answered or len(answered) == count or requests.answered != len(answered) or requests.asked < len(answered) + 1 or \
            requests.off or request.exists() or not all(request_rows_right(link, sampler, rows) for rows in answered):
        faults.append("%d of %d samples with threads, %s; the stand-in saw %d and wrote %d; the first %s" % (
            len(answered), count, requests.words(), answers.seen, answers.written, answered[:1]))
    else:
        faults += request_list_faults(link, folder, sampler, len(answered), count - len(answered), requests.words())
        faults += request_text_faults(link, errors.read_text(), answers.written)
    shutil.rmtree(folder)
    return verdict("windows requests", faults, "%s (the second left unanswered on purpose): each answered sample has the main "
                   "thread in the program's code, called from %s, and a thread outside the program" % (
                       requests.words(), " <- ".join(name for name, _ in REQUEST_CALLERS)))


def request_list_faults(link, folder, sampler, answered, unanswered, words):
    """What is wrong with samples.tsv, a row a thread or unanswered sample, and with the report's rows and words."""
    note, rows = link.write_samples(folder, sampler, sampler.where, lambda fn: (fn[2] or "").startswith("unknown_"))
    text, kinds = (folder / "samples.tsv").read_text(), dict((r[1], r[2]) for r in rows)
    lines = text.splitlines()
    main = [line for line in lines if "\t0x00000024 (main)\t" in line]
    inner = kinds.get("innermost game function", "")
    right = lines[0].startswith("seconds\tthread\tdoing\tat\tcalls") and len(main) == answered and \
        "\t%s\t_port_test_wait+0x4 (port__test.obj)\t_port_test_present+0x7 (port__test.obj) <- " % link.WINDOWS_IN_IMAGE in main[0] and \
        len([line for line in lines if "\tno thread's place (" in line]) == unanswered and "port_test_other" not in text and \
        "0x7bc3a0b1" in text and "the threads' places by the start-up on request" in note and words in note and \
        "the main thread was in the image's code in %d of %d" % (answered, answered) in note and \
        "port_test_frame" in inner and "port_test_loop" not in inner and "100%" in kinds.get("main thread", "")
    return [] if right else ["samples.tsv %r ...; %s; rows %s" % (text[:400], note, kinds)]


def request_text_faults(link, text, written):
    """What is wrong with the report's text without the lists, a line in each one's place."""
    lists, rest = link.windows_request_lists(text, lambda l: "(request %d, %d lines)" % (l["number"], l["lines"]))
    right = [l["number"] for l in lists] == list(range(1, written + 1)) and \
        all((l["said"], l["ended"], len(l["places"]), l["words"]) == (2, 2, 2, 64) for l in lists) and \
        "port windows: thread " not in rest and rest.count("a line of the game's\n") == written and \
        rest.count("(request 1, 2 lines)\n") == 1 and rest.startswith("port windows: start-up done")
    return [] if right else ["the lists read back %s; the rest %r" % ([(l["number"], l["said"], l["ended"]) for l in lists], rest[:300])]


def check_windows_requests_unanswered(link, out):
    """Requests that nothing answers: none is made after the third, the request's file is taken away, and the samples keep the
    form without threads, with the reason in the report."""
    folder, tries = fresh(out / "windows-requests-none"), link.WINDOWS_REQUEST_TRIES
    errors, map_file = request_log(folder), folder / "image-run.map"
    map_file.write_text(winsample_map(link.WINDOWS_BASE, WINREQUEST_CODE))
    requests, faults = link.WindowsPlaceRequests(folder / "request", errors, 0.05), []
    got = [requests.ask() for _ in range(tries + 2)]
    if any(g is not None for g in got) or requests.asked != tries or requests.answered or requests.late or requests.file.exists() or \
            "answered none of the first %d" % tries not in requests.off or requests.begin():
        faults.append("%s, %s" % (got, requests.words()))
    sampler = link.WindowsSampler(map_file, 0.2, None, [], None, requests)
    sampler.take(lambda place, size: None, 0.0)
    sampler.poll(None, True)
    note, _ = link.write_samples(folder, sampler, sampler.where, lambda fn: True)
    head = (folder / "samples.tsv").read_text().splitlines()[0]
    if sampler.has_threads or head != "seconds\tgame time\tpicture" or "no thread's place is read" not in note or "no more were made" not in note:
        faults.append("the samples: %r, %s" % (head, note))
    shutil.rmtree(folder)
    return verdict("windows requests unanswered", faults, "none after the first %d, the file taken away each time" % tries)


def check_windows_requests_late(link, out):
    """Answers that come late: the start-up does answer, so the requests go on after the third with a longer wait
    after each unanswered request, up to the longest. An answer in time is read."""
    folder = fresh(out / "windows-requests-late")
    errors = request_log(folder)

    def answer(number):
        with open(errors, "a") as f:
            f.write("\n".join(winrequest_lines(number, WINPLACES_BASE)) + "\n")
    requests = link.WindowsPlaceRequests(folder / "request", errors, 0.02)
    if requests.words() != "0 requests, 0 answered":
        return failed("windows requests late: " + requests.words())
    early = [requests.ask()]
    if requests.words() != "1 request, 0 answered":
        return failed("windows requests late: " + requests.words())
    answer(1)
    early += [requests.ask() for _ in range(link.WINDOWS_REQUEST_TRIES)]
    grown, goes_on = requests.wait, requests.begin()
    answer(2)
    requests.file.unlink(missing_ok=True)
    got = requests.answer()
    requests.wait = link.WINDOWS_REQUEST_LONGEST * 0.9
    requests.begin()
    requests.answer(True)
    right = not any(early) and goes_on and not requests.off and got and got["number"] == 2 and \
        (requests.answered, requests.late) == (1, 1) and abs(grown - 0.02 * 2 ** len(early)) <= 1e-6 and \
        requests.wait == link.WINDOWS_REQUEST_LONGEST and "1 answer late and left out (the wait grown from 0.02 s to" in requests.words()
    shutil.rmtree(folder)
    return verdict("windows requests late", [] if right else ["%s, going on %s, then %s; "
                                                              "%s" % (early, goes_on, got, requests.words())],
                   "an answer that comes late keeps the requests going, each wait twice the last")


# the Windows start-up's lines at its time limit (the form of port/runtime/test.py's WINDOWS_THREAD_LINE): the threads of
# winrequest_lines and one that could not be opened, and the main thread's own line before them
WINPLACES_BASE = 0x10000000

WINPLACES_LINES = [
    "port windows: still running after 60 s; the program ends itself through exit",
    "port windows: the main thread at 0x10000044 (image base 0x10000000); stack: 0x10000058 0x10000098 0x10000068",
    "port windows: the threads at the time limit: 3 (the time limit's own two left out), each held still in turn; "
    "up to 256 stack words each, from the stack pointer up",
    *winrequest_lines(1, WINPLACES_BASE)[1:3],
    "port windows: thread 0x00000031 could not be opened (it may have ended)",
    "port windows: the threads' places end (lines written: 3)"]


class PlacesReader:
    """The start-up's lines read with the made-up program of winrequest_image."""

    def __init__(self, link, folder):
        file, program = folder / "windows-places.map", folder / "windows-places.exe"
        file.write_text(winsample_map(link.WINDOWS_BASE, WINREQUEST_CODE))
        program.write_bytes(winrequest_image())
        self.link, self.code = link, link.WindowsCode(link.windows_map(file)[0], 0, program)
        file.unlink()
        program.unlink()

    def read(self, *lines):
        """(windows/run.txt's rows on the threads, the summary's words)"""
        return self.link.windows_thread_places("\n".join(lines) + "\n", self.code)

    def count(self, *lines):
        return [r[2] for r in self.read(*lines)[0] if r[1] == "count"]


def check_windows_places(link, probe, out):
    """The threads' places the Windows start-up writes at its time limit: a row a thread, with where it was in the program as the
    linker placed it, its callers (the return address of a call that was over left out), and its stack; and the summary's
    words. Each made-up thread line has the start-up's form (port/runtime/test.py's WINDOWS_THREAD_LINE)."""
    rows, note = PlacesReader(link, out).read(*WINPLACES_LINES)
    faults = []
    for (_, thread, at, callers, stack), (want, *forms) in zip(rows, (
            ("0x00000024 (main)", r"at _port_test_wait\+0x4",
             r"_port_test_present\+0x7 <- void __cdecl port_test_frame\(void\)\+0x7 <- void __cdecl port_test_loop\(void\)\+0x7 <- _main\+0x7",
             r"stack pointer 0x0032f000, top 0x00340000; 18 stack words, 4 callers among them"),
            ("0x00000030", r"at 0x7bc3a0b1 \(outside the image\)", r"", r".*1 stack words, 0 callers.*"),
            ("0x00000031", r"could not be opened \(it may have ended\)", r".*", r".*"))):
        if thread != want or not all(re.fullmatch(form, cell) for form, cell in zip(forms, (at, callers, stack))):
            faults.append("the row of %s: %s" % (want, (thread, at, callers, stack)))
    if len(rows) != 3 or "3 threads, up to 256 stack words each; the main thread at " not in note or "port_test_frame" not in note:
        faults.append("%d rows, the note %r" % (len(rows), note))
    form = probe.load_runtime_test().WINDOWS_THREAD_LINE
    faults += ["not in the start-up's form: " + line for line in WINPLACES_LINES
               if line.startswith("port windows: thread ") and not form.match(line)]
    if PlacesReader(link, out).read("port windows: still running after 60 s") != ([], ""):
        faults.append("rows where no place is written")
    return verdict("windows places", faults, "the main thread with its 4 callers and no other, a thread outside the program, one that "
                   "ended")


def check_windows_places_counted(link, out):
    """A list that is not whole says so: a row on the count where the line after the threads is missing, or the number before
    them is another; and one where the places were not done in time."""
    places, faults = PlacesReader(link, out), []
    for what, lines, want in (
            ("whole", WINPLACES_LINES, []),
            ("with no line after them", WINPLACES_LINES[:-1], ["3 said before them, 3 lines (3 in their form), nothing said "
                                                               "after them"]),
            ("with 4 said before 3 lines", [WINPLACES_LINES[2].replace("limit: 3 ", "limit: 4 ")] + WINPLACES_LINES[3:],
             ["4 said before them, 3 lines (3 in their form), 3 said after them"])):
        if places.count(*lines) != want:
            faults.append("%s: %s" % (what, places.count(*lines)))
    late = "the threads' places were not done in 10 s; the process ends at once"
    rows, note = places.read(*WINPLACES_LINES[:3], "port windows: " + late)
    if ("thread", "not read", late, "", "") not in rows or "not done in 10 s" not in note:
        faults.append("places not done: %s, %r" % (rows, note))
    return verdict("windows places counted", faults, "a missing end, another number and places not done in time each have a row")


def check_windows_places_at_crash(link, out):
    """Check that the first thread row shows the thread that crashed as the exception left it.
    If the main thread crashes, the summary identifies it once. If another thread crashes,
    the summary gives its location first and the main thread's location second."""
    places, faults = PlacesReader(link, out), []
    at_crash = lambda line: line.replace("the threads at the time limit:", "the threads at the crash:")
    limit, (first, *others) = places.read(*WINPLACES_LINES)[0], WINPLACES_LINES[3:6]
    left = "the thread that crashed, as the exception left it; "
    rows, note = places.read(*(at_crash(line) for line in WINPLACES_LINES))
    if rows != [limit[0][:4] + (left + limit[0][4],)] + limit[1:] or "; the main thread at" in note or not note.startswith(
            "the threads' places at the crash (windows/run.txt): 3 threads, up to 256 stack words each; the thread that crashed "
            "(the main thread) at "):
        faults.append("on the main thread: %s, %r" % (rows, note))
    rows, note = places.read(at_crash(WINPLACES_LINES[2]), others[0], first, others[1], WINPLACES_LINES[6])
    if [r[1] for r in rows[:2]] != ["0x00000030", "0x00000024 (main)"] or len(rows) != 3 or \
            [r[4].startswith(left) for r in rows[:2]] != [True, False] or \
            "the thread that crashed (0x00000030) at 0x7bc3a0b1 (outside the image); the main thread at " not in note:
        faults.append("on another thread: %s, %r" % (rows, note))
    return verdict("windows places at a crash", faults, "the thread that crashed is first and named, the main thread or another")


def check_windows_places_after_requests(link, out):
    """Lists written on request, for the samples, before the time limit's: the time limit's rows and words are as without them,
    and the lists can be taken out of the text."""
    places = PlacesReader(link, out)
    begun, rest = WINPLACES_LINES[:1], WINPLACES_LINES[1:]
    asked = begun + winrequest_lines(1, WINPLACES_BASE) + ["a line of the game's"] + winrequest_lines(2, WINPLACES_BASE)[:-1] + rest
    lists, text = link.windows_request_lists("\n".join(asked) + "\n")
    got = [(l["number"], l["said"], l["lines"], len(l["places"]), l["ended"]) for l in lists]
    rows = places.read(*asked)
    right = rows == places.read(*WINPLACES_LINES) and got == [(1, 2, 2, 2, 2), (2, 2, 2, 2, None)] and \
        text == "\n".join(begun + ["a line of the game's"] + rest) + "\n"
    faults = [] if right else ["%s; the lists %s" % (rows, got)]
    # A damaged thread line counts toward the total but supplies no location.
    damaged = winrequest_lines(3, WINPLACES_BASE)
    damaged[1] = "port windows: thread incomplete"
    lists, text = link.windows_request_lists("\n".join(damaged))
    if len(lists) != 1 or lists[0]["lines"] != 2 or len(lists[0]["places"]) != 1 or text:
        faults.append("damaged thread line: %s, %r" % (lists, text))
    return verdict("windows places after requests", faults,
                   "two lists written on request before them are left out of the rows")


def desktop_status_faults(link, out):
    """Leave the status file missing for one poll, then supply an exit status larger than one byte."""
    args = options_with(link, windows_run=5, windows_desktop="800x600")
    run = link.WindowsRun(argparse.Namespace(args=args, out=out))
    folder = fresh(run.folder)
    run.reader, run.program, run.began = None, out / "image.exe", time.monotonic()
    run.out_file, run.err_file = folder / "stdout.txt", folder / "stderr.txt"
    waits = []

    def write_status(seconds):
        waits.append(seconds)
        (folder / "status.txt").write_text("status 257")

    with link.replaced(windows_wait=lambda *args: (0, None)), patch("time.sleep", write_status):
        run.run_on_desktop("wine", {}, None, None)
    if waits != [0.5, 0] or run.whole_status != 257 or run.status != 1:
        return ["desktop status: %s, %s, %s" % (waits, run.whole_status, run.status)]
    return []


def check_windows_report(link, out):
    """Check which message and rows each ending produces, then the order of data, log and thread summaries."""
    args = options_with(link, windows_run=5, windows_desktop="800x600")
    run = link.WindowsRun(argparse.Namespace(args=args, out=out))
    run.code = link.WindowsCode([])
    run.took = 6.0
    faults = desktop_status_faults(link, fresh(out / "desktop-status"))
    crash = "port windows: crash: exception 0xc00000fd at 0x00412345 (image base 0x00400000)"
    missing = "port link: missing platform: test [_test]\nport link: called from 0x00400010 (image base 0x00400000)"
    for text, first, kind, words in (
            (crash, "crash", "fault", "crashed (exception 0xc00000fd, a stack overflow) at 0x00412345, outside the image"),
            (missing + "\n" + crash, "missing", "missing function",
             "stopped at the first missing function: test (platform), called from 0x0040000f, outside the image")):
        run.rows, run.both = [], text
        run.say_end()
        if [row[0] for row in run.rows] != [first, "status", "ended"] or run.rows[-1][1:3] != (kind, words):
            faults.append("%s: %s" % (kind, run.rows))
    # A longer stack belongs to the crash only if the printed instruction pointers match exactly.
    for pc, count in (("10000044", 18), ("010000044", 1)):
        run.both = ("port windows: crash: exception 0xc0000005 at 0x%s (image base 0x10000000); "
                    "writing 0x00000000; stack: 0x10000058\n%s" % (pc, WINPLACES_LINES[3]))
        with patch.object(run.code, "callers_by_frames", return_value=[]) as callers:
            run.say_end()
        if len(callers.call_args.args[0]) != count or not run.said.endswith("writing 0x00000000"):
            faults.append("crash stack for %s: %s" % (pc, run.rows))
    for status, stopped, desktop, kind, words in (
            (0, None, None, "exit", "ended with exit 0"),
            (5, None, None, "time limit", "still going after 5 s (the start-up ended it)"),
            (7, 0, None, "interrupt", "interrupted (Ctrl+C) after 0 s: the program ended with exit 7"),
            (None, 2, "desk", "interrupt", "interrupted (Ctrl+C) after 2 s: the program had not ended %d s later "
             "(it got the interrupt too; nothing was stopped)" % link.WINDOWS_INTERRUPT_WAIT),
            (None, None, "desk", "no status", "no status after 6 s: the batch on the desktop did not end "
             "(Wine's own standard error is in run.log); nothing was stopped")):
        run.rows, run.both = [], ""
        run.status, run.stopped_at, run.desktop = status, stopped, desktop
        run.say_end()
        if run.rows[:2] != [("status", str(status), words, "6.0 s", "the start-up did not finish"),
                           ("ended", kind, words, "", "")]:
            faults.append("%s: %s" % (kind, run.rows))
    run.rows = []
    run.both = run.errors = "port link: game data: ready\n" + "\n".join(WINPLACES_LINES)
    run.say_streams("cut")
    if [row[0] for row in run.rows] != ["data", "log", "thread", "thread", "thread"] or \
            run.notes[:2] != ["the game's data: ready", "cut"] or len(run.notes) != 3 or "3 threads" not in run.notes[2]:
        faults.append("stream order: %s, %s" % (run.rows, run.notes))
    run.rows, run.notes, run.both, run.errors = [], [], "", ""
    run.say_streams("")
    if run.rows or run.notes:
        faults.append("empty streams: %s, %s" % (run.rows, run.notes))
    return verdict("windows report", faults, "end messages and stream summaries in order")


def check_windows_pending(link, out):
    """A delayed answer fills the requesting sample even if another sample has arrived."""
    folder = fresh(out / "windows-pending")
    errors = request_log(folder)
    requests = link.WindowsPlaceRequests(folder / "request", errors)
    sampler = link.WindowsSampler(folder / "empty.map", 1, requests=requests)
    sampler.take(lambda address, size: None, 1)
    sampler.take(lambda address, size: None, 2)
    errors.write_text("\n".join(winrequest_lines(1, link.WINDOWS_BASE)) + "\n")
    requests.file.unlink()
    sampler.poll()
    counts = [len(sample[1]) for sample in sampler.samples]
    return verdict("windows pending", [] if counts == [2, 0] else [str(counts)], "only the requesting sample gets threads")
