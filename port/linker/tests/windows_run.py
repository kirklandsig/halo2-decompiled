"""A Windows program's run: its drives, its samples and its threads' places."""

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

from .case import ROOT, failed, fresh, options_with, passed, small_link


# windrives: the stand-in for the Wine command: "wine IMAGE", with the run's settings in its environment. It says how many
# files the drives held, adds a line to a file on each drive HALO2_PORT_TEST_DRIVES names, writes the frame file and its
# counts, and ends as a program that ran does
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


def check_windows_drives(link, probe, out):
    """The Windows run's console drives: run_windows_program with the stand-in for the Wine command above, its image and map
    made up."""
    wdir = fresh(out / "windrives")
    wine = wdir / "wine"
    wine.write_text(WINDRIVES_WINE % sys.executable)
    wine.chmod(0o755)
    win, kept = wdir / "windows", wdir / "kept"
    names = ("HALO2_PORT_TEST_DRIVES", "HALO2_PORT_DRIVE_N", "HALO2_PORT_DRIVE_U", "HALO2_PORT_DRIVE_Z")
    saved = dict((n, os.environ.pop(n)) for n in names if n in os.environ)

    def made_link(library, image, flags=(), more=()):
        image.write_bytes(b"MZ")
        image.with_suffix(".map").write_text("")
        return subprocess.CompletedProcess([], 0, "", "")

    def one(drives, port_root=None, keep=False):
        if win.exists():
            shutil.rmtree(win)
        win.mkdir()
        os.environ["HALO2_PORT_TEST_DRIVES"] = drives
        options = options_with(link, windows_run=5.0, frame=0, port_root=str(port_root) if port_root else None,
                               keep_run_files=keep)
        line = link.run_windows_program(argparse.Namespace(
            args=options, out=win, link=small_link(wdir, args=options), libraries=["msvcrt"], plain={}, rows=[],
            runtime=argparse.Namespace(no_randomisation=None), run_linker=made_link,
            files=argparse.Namespace(run=lambda command: subprocess.CompletedProcess([], 0, "", "")),
            probe=argparse.Namespace(wine_ready=lambda: (str(wine), None), WINDOWS_PORT_CC=probe.WINDOWS_PORT_CC,
                                     WINDOWS_HOST_HEADERS=probe.WINDOWS_HOST_HEADERS)))[0]
        rows = dict((r.split("\t")[0], r.split("\t")[2:4]) for r in (win / "run.txt").read_text().splitlines())
        log = (win / "run.log").read_bytes().decode("utf-8", "backslashreplace")
        said = re.findall(r"^test: (?:root (.*)|(\d+) files before)$", log, re.M)
        root = Path(port_root) if port_root else win / "run" / "root"
        return {"line": line, "rows": rows, "root": said[0][0] if said else None,
                "locale": re.findall(r"^test: locale (.*)$", log, re.M),
                "before": int(said[1][1]) if len(said) > 1 else None,
                "left": dict((str(p.relative_to(root)), len(p.read_text().splitlines()))
                             for p in sorted(root.rglob("*")) if p.is_file()) if root.exists() else None,
                "frames": sorted(p.name for p in (win / "run").glob("frame.bmp*"))}

    try:
        new = one("nz")
        first = one("nz", kept, True)
        kept.mkdir(exist_ok=True)
        (kept / "note.txt").write_text("not a drive\n")
        second = one("nz", kept, True)
        third = one("nuz", kept)
        # a folder named outside ASCII
        letters = wdir / "\u043f\u0430\u043f\u043a\u0430 \u0438\u0433\u0440\u044b"
        fourth = one("n", letters, True)
    finally:
        for n in names:
            os.environ.pop(n, None)
        os.environ.update(saved)
    own, there = os.path.relpath(win / "run" / "root", ROOT), os.path.relpath(kept, ROOT)
    bad = []

    def hold(what, got, want):
        if got != want:
            bad.append("%s: %r, expected %r" % (what, got, want))
    size = "1 file, 0.0 MB nominal"
    hold("a fresh run", [new[k] for k in ("root", "before", "left", "frames")],
         [str(win / "run" / "root"), 0, None, []])
    hold("its rows", [new["rows"].get("drives"), new["rows"].get("deleted")],
         [["n: %s, z: %s" % (size, size), own],
          ["deleted after reading: the drive folders n:, z: and the frame file", own]])
    hold("the first kept run", [first[k] for k in ("root", "before", "left", "frames")],
         [str(kept), 0, {"n/made.txt": 1, "z/made.txt": 1}, ["frame.bmp", "frame.bmp.txt"]])
    hold("its rows", [first["rows"].get("drives"), first["rows"].get("deleted")],
         [["n: %s, z: %s" % (size, size), there], None])
    hold("the second kept run", [second[k] for k in ("root", "before", "left")],
         [str(kept), 2, {"n/made.txt": 2, "note.txt": 1, "z/made.txt": 2}])
    hold("its drives row", second["rows"].get("drives"), ["n: %s, z: %s" % (size, size), there])
    hold("a run on the kept folder without --keep-run-files", [third[k] for k in ("before", "left", "frames")],
         [2, {"n/made.txt": 3, "note.txt": 1, "z/made.txt": 3}, []])
    hold("its deleted row", third["rows"].get("deleted"),
         ["deleted after reading: the drive folder u: and the frame file", there])
    hold("a run in a folder named in Cyrillic", [fourth[k] for k in ("root", "locale", "before", "left")],
         [str(letters), ["C.UTF-8"], 0, {"n/made.txt": 1}])
    hold("its drives row", fourth["rows"].get("drives"), ["n: " + size, os.path.relpath(letters, ROOT)])
    for what, got in (("new", new), ("first", first), ("second", second), ("third", third)):
        if "the drives after the run (%s): " % (own if what == "new" else there) not in got["line"] or \
                ("deleted after reading" in got["line"]) != (what in ("new", "third")):
            bad.append("the %s run's line: %r" % (what, got["line"]))
    # link.py itself: a --port-root that names a file, or nothing
    tag = ROOT / "build" / "port" / "link-test-root"
    if tag.exists():
        shutil.rmtree(tag)
    for value, words in ((str(kept / "note.txt"), "is not a folder"), ("", "no folder named")):
        q = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--compiler", "clang", "--tag", tag.name,
                            "--windows", "--windows-run", "5", "--port-root", value], capture_output=True, text=True,
                           cwd=str(ROOT), timeout=120)
        if q.returncode != 1 or words not in q.stderr or "Traceback" in q.stderr or tag.exists():
            bad.append("--port-root %r: exit %s, %r, its folder %s" % (
                value, q.returncode, q.stderr[-200:], "made" if tag.exists() else "not made"))
    if bad:
        return failed("windrives: " + "; ".join(bad))
    shutil.rmtree(wdir, ignore_errors=True)
    return passed("windrives: a Windows run's drives in a folder of its own, gone after it (%s); with --port-root and "
                  "--keep-run-files the second run found the first's %d files, the program given the folder as a Z: path; "
                  "without --keep-run-files %s, the drives there before the run kept with its writes, a loose file left; "
                  "a folder named in Cyrillic found by its name, in a UTF-8 locale; "
                  "--port-root with a file's name, or with none, refused before anything is made" % (
                      new["rows"]["deleted"][0], second["before"], third["rows"]["deleted"][0]))


# winsample: the made-up image's places (offsets from its first byte) and its map; the stand-in process writes a pointer to a
# record and one to a game time record, then counts a global three times and the game time with it
WINSAMPLE_PLACES = {"value": 0x1000, "pointer": 0x1010, "times": 0x1020, "record": 0x1100, "clock": 0x1200}

WINSAMPLE_CHILD = r"""
import ctypes, os, struct, sys, time
# the image file mapped from its first byte below 4 GB, as a 32-bit
# process has it (its pointers are 4 bytes): private, at the first free
# place of a few tried (mmap's MAP_FIXED_NOREPLACE)
libc = ctypes.CDLL(None, use_errno=True)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]
fd = os.open(sys.argv[1], os.O_RDONLY)
size = os.fstat(fd).st_size
base = None
for hint in range(0x30000000, 0x70000000, 0x01000000):
    got = libc.mmap(hint, size, 3, 0x02 | 0x100000, fd, 0)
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
# a game function, that one another, that one a port function (built with optimisation: no frame pointer of its own), which
# calls a second port function, where the main thread is; and a sixth that calls main (a stale return address's call)
WINREQUEST_CODE = [(0x40, "_port_test_wait", "port__test.obj"), (0x50, "_port_test_present", "port__test.obj"),
                   (0x60, "?port_test_frame@@YAXXZ", "unknown_test.obj"),
                   (0x70, "?port_test_loop@@YAXXZ", "unknown_test.obj"), (0x80, "_main", "port__link__start.obj"),
                   (0x90, "_port_test_other", "port__test.obj")]

WINREQUEST_CALLS = [(0x50, 0x40), (0x60, 0x50), (0x70, 0x60), (0x80, 0x70), (0x90, 0x80)]


def winrequest_image(size=0x2000):
    """The made-up image's bytes: the two signatures and the section table pe_reader reads (the header at 0x100, one section
    of code from the file's first byte), and at each of WINREQUEST_CALLS' functions three bytes, then a call by displacement
    to the function it names."""
    data = bytearray(size)
    data[0:2] = b"MZ"
    struct.pack_into("<I", data, 0x3c, 0x100)
    data[0x100:0x104] = b"PE\0\0"
    struct.pack_into("<HH", data, 0x104, 0x14c, 1)          # the machine, one section
    struct.pack_into("<H", data, 0x114, 0)                  # no optional header
    data[0x118:0x120] = b".text\0\0\0"
    struct.pack_into("<IIII", data, 0x120, 0x200, 0, 0x200, 0)
    struct.pack_into("<I", data, 0x13c, 0x60000020)         # code, executed, read
    for at, target in WINREQUEST_CALLS:
        data[at + 3] = 0xe8
        struct.pack_into("<i", data, at + 4, target - (at + 8))
    return bytes(data)


def winrequest_lines(number, base, sp=0x0032f000):
    """A request's list as the Windows start-up writes it, for the made-up image at base: the main thread in port_test_wait,
    whose stack holds, from the stack pointer up: a word, the frame pointer the port function saved beside its return address
    into port_test_present, a stale return address (its call goes to main), the return address into the game's
    port_test_frame, that function's frame (the next frame's address and the return address into port_test_loop), and
    port_test_loop's (into main); and a thread outside the image with one word. The stack pointer's value moves the chain's
    addresses with it."""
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
        self.left = False

    def run(self):
        while not self.done.wait(0.01):
            if not self.request.exists():
                self.left = False
                continue
            if self.left:
                continue
            if self.base is None:
                found = self.link.windows_image_process(self.image, self.marker)
                if not found:
                    continue
                self.base = found[1]
            self.seen += 1
            if self.seen in self.skip:
                self.left = True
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


def check_windows_sample(link, out):
    """The Windows run's samples and run.log, with no Windows program run: windows_run_log, windows_globals, WindowsCode, and
    WindowsSampler through WindowsProgressReader on a host process that stands in for the run's Wine process, then
    write_samples."""
    wdir = fresh(out / "winsample")
    said = []
    # windows/run.log: each stream's last characters under plain headings, the separators a harness reads the run folder's
    # whole streams by, and nothing written beside it (the run folder keeps them whole)
    lines = ["frame %06d \xe9\n" % i for i in range(link.RUN_LOG_KEEP // 10)]
    long_err = "".join(lines)
    keep = link.RUN_LOG_KEEP
    plain = link.windows_run_log("short\n", long_err)
    desk = link.windows_run_log("short\n", long_err, long_err)
    want = "--- standard output\nshort\n\n--- standard error\n%s\n" % long_err[-keep:]
    if plain != want or desk != want + "\n--- Wine's own standard error\n%s\n" % long_err[-keep:] or \
            lines[0] in plain or "the whole of it" in desk or \
            any((wdir / n).exists() for n in ("run-stdout.txt", "run-stderr.txt", "run-wine-stderr.txt")):
        return failed("winsample: windows/run.log's text: %r ... %r" % (plain[:80], desk[-80:]))
    said.append("windows/run.log keeps each stream's last %d characters under plain headings (a desktop start's "
                "Wine stream after them), nothing written beside it" % keep)
    # the words for the streams it cut (windows_log_cut): each one longer than it keeps, with its length and its whole file
    # named; none for streams that fit
    cut = link.windows_log_cut("short\n", long_err)
    cut_desk = link.windows_log_cut(long_err, "short\n", long_err)
    fits = (link.windows_log_cut("short\n", "short\n"), link.windows_log_cut("short\n", "", "short\n"),
            link.windows_log_cut("x" * keep, "x" * keep, "x" * keep))
    whole = "(%d characters, %d lines; the whole of it in windows/run/" % (len(long_err), len(lines))
    if not cut.startswith("run.log keeps the last %d characters of each stream" % keep) or \
            cut.count(whole) != 1 or "windows/run/stderr.txt)" not in cut or "standard output" in cut or \
            cut_desk.count(whole) != 2 or "windows/run/stdout.txt)" not in cut_desk or \
            "windows/run/wine-stderr.txt)" not in cut_desk or "program's standard error" in cut_desk or \
            fits != ("", "", ""):
        return failed("winsample: the words for the streams run.log cut: %r; %r; streams that fit: %r" % (
            cut, cut_desk, fits))
    said.append("the streams it cuts named with their whole files (%s)" % cut[cut.index("so only"):])
    # the start-up's crash line (a stack overflow now ends with it and status 3): read as a crash, the two exceptions its
    # filter treats on their own named in words, and its note about the overflow's own thread not taken for the line
    line = ("port windows: crash: exception 0xc00000fd at 0x00412345 (image base 0x00400000); stack: "
            "0x00401234 0x00402345")
    c = link.WINDOWS_CRASH_RE.search("port windows: crash: the stack overflow's own thread did not end the "
                                     "program in time; the thread that overflowed ends it\n" + line + "\n")
    got = (c.groups() if c else None, link.windows_exception_words("c00000fd"),
           link.windows_exception_words("C0000005"), link.windows_exception_words("c0000094"),
           link.windows_exception_words("zz"), link.windows_end_kind(None, c, False, False, 3, False))
    want = (("c00000fd", "00412345", "00400000", None, None, "0x00401234 0x00402345"), "a stack overflow",
            "an access violation", "", "", "fault")
    if got != want:
        return failed("winsample: the start-up's crash line: %r (expected %r)" % (got, want))
    said.append("the start-up's crash line read as a crash, a stack overflow and an access violation named")
    # the map's names: data names by their plain names, code names left out
    image_file, map_file = wdir / "image-run.exe", wdir / "image-run.map"
    image_file.write_bytes(b"MZ" + bytes(0x2000 - 2))
    map_file.write_text(winsample_map(link.WINDOWS_BASE))
    names = link.windows_globals(map_file)
    want = dict((n, link.WINDOWS_BASE + o) for n, o in (
        ("g_4e0001", WINSAMPLE_PLACES["value"]), ("port_test_pointer", WINSAMPLE_PLACES["pointer"]),
        ("g_game_time_globals", WINSAMPLE_PLACES["times"]), ("g_hs_threads", 0x1030), ("g_hs_expression_nodes", 0x1034), ("g_hs_functions_table", 0x1038)))
    code = link.WindowsCode(link.windows_map(map_file)[0])
    fn = code.function(link.WINDOWS_BASE + 0x18)
    if names != want or not fn or fn[0] != link.WINDOWS_BASE + 0x10 or "port_test_function" not in fn[1]:
        return failed("winsample: the map's names %s (want %s); the function at +0x18 %s" % (names, want, fn))
    said.append("%d data names from a made-up map, its 2 code names left out, a function by address (%s)" % (
        len(names), fn[1]))
    # the samples, from a host process standing in for the run's Wine process
    specs = ["g_4e0001", "deep=port_test_pointer->8", "g_game_time_globals->%d" % link.GAME_TIME_OFFSET, "g_4e0999"]
    sampler = link.WindowsSampler(map_file, 0.2, None, specs)
    marker = "HALO2_PORT_ROOT=Z:" + str(wdir / "run" / "root")
    t0 = time.monotonic()
    reader = link.WindowsProgressReader(image_file, marker, [], t0, sampler)
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINSAMPLE_CHILD % dict(
        WINSAMPLE_PLACES, offset=link.GAME_TIME_OFFSET), str(image_file)],
        env=dict(os.environ, HALO2_PORT_ROOT=marker.split("=", 1)[1]))
    child.wait()
    reader.join(5)
    reader.stop()
    values = [v for s, v in sampler.watched]
    times = [sc[0] for s, rows, sc, pic in sampler.samples if sc]
    snote, slines = link.write_samples(wdir, sampler, lambda a: "0x%x" % a, lambda f: True)
    kinds = [r[1] for r in slines]
    head = (wdir / "samples.tsv").read_text().splitlines()[0] if (wdir / "samples.tsv").exists() else ""
    wtsv = (wdir / "watch.tsv").read_text() if (wdir / "watch.tsv").exists() else ""
    if not values or values[-1] != [3, 0xabcd, 43] or len(sampler.watches) != 3 or \
            [v[0] for v in values] != sorted(v[0] for v in values) or not sampler.delta or \
            sampler.watch_bad != ["g_4e0999"] or "not in the image" not in sampler.watch_why.get("g_4e0999", "") or \
            not times or times[0] != 40 or times[-1] != 43 or head != "seconds\tgame time\tpicture" or \
            "game time" not in kinds or "watched" not in kinds or "0xabcd" not in wtsv or \
            "g_4e0001 changed 3 times" not in snote or "no thread's place" not in snote:
        return failed("winsample: watched %s, game times %s, image moved by %#x, not read %s; %s; rows %s; %s" % (
            values[-3:], times, sampler.delta, sampler.watch_bad, snote, kinds, reader.problem))
    said.append("a stand-in for the run's process (its image moved by %#x) sampled %d times while it ran: "
                "a global counted to 3, a field through its pointer, the game time 40 to 43, a missing name "
                "not read; samples.tsv, watch.tsv and %d samples rows" % (sampler.delta, len(sampler.samples),
                                                                        len(slines)))
    # the threads' places on request
    bad = winsample_requests(link, wdir, said)
    if bad:
        return failed("winsample: the threads' places on request: %s" % bad)
    shutil.rmtree(wdir, ignore_errors=True)
    return passed("winsample: " + "; ".join(said))


def winsample_requests(link, wdir, said):
    """check_windows_sample's part for the threads' places a Windows run's samples ask its start-up for, with no Windows
    program run: a made-up image with real calls in its code (winrequest_image) mapped by the stand-in process, and a stand-in
    for the start-up's requests thread (WinRequestAnswers) that leaves the second request unanswered. Each answered sample has
    the main thread in the image's code with its call chain (the port function's saved frame pointer starts the chain; the
    game function between it and the next link is found by its call, the stale return address there left out) and a thread
    outside the image; the unanswered one has a row with no thread; write_samples writes a row a thread, the main thread's
    functions by share and the requests' counts. Then requests no start-up answers: none is made after the third, and the
    request's file is taken away each time. Appends its words to said; returns what is wrong, or ''."""
    rdir = wdir / "requests"
    rdir.mkdir()
    image_file, map_file = rdir / "image-run.exe", rdir / "image-run.map"
    image_file.write_bytes(winrequest_image())
    map_file.write_text(winsample_map(link.WINDOWS_BASE, WINREQUEST_CODE))
    errs_file, request_file = rdir / "stderr.txt", rdir / "places-request"
    errs_file.write_text("port windows: start-up done; calling main\n")
    requests = link.WindowsPlaceRequests(request_file, errs_file, 0.3)
    sampler = link.WindowsSampler(map_file, 0.2, None, [], None, requests)
    marker = "HALO2_PORT_ROOT=Z:" + str(rdir / "run" / "root")
    answers = WinRequestAnswers(link, request_file, errs_file, image_file, marker, skip=(2,))
    reader = link.WindowsProgressReader(image_file, marker, [], time.monotonic(), sampler)
    answers.start()
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINSAMPLE_CHILD % dict(
        WINSAMPLE_PLACES, offset=link.GAME_TIME_OFFSET), str(image_file)],
        env=dict(os.environ, HALO2_PORT_ROOT=marker.split("=", 1)[1]))
    child.wait()
    reader.join(5)
    reader.stop()
    answers.stop()
    with_rows = [s_ for s_ in sampler.samples if s_[1]]
    without = [s_ for s_ in sampler.samples if not s_[1]]
    want = ["port_test_present", "port_test_frame", "port_test_loop", "main"]
    wrong = []
    for seconds, rows, scripts, picture in with_rows:
        main_r = [r for r in rows if r[1]]
        other = [r for r in rows if not r[1]]
        chain = main_r[0][5] if main_r else []
        names = [(sampler.code.function(a - 1) or (0, "?"))[1] for a, how in chain]
        at = sampler.code.function(main_r[0][4]) if main_r else None
        if len(rows) != 2 or not main_r or main_r[0][0] != 0x24 or main_r[0][2] != link.WINDOWS_IN_IMAGE or \
                not at or "port_test_wait" not in at[1] or at[2] != "port__test.obj" or \
                len(names) != 4 or any(w not in n for w, n in zip(want, names)) or \
                [how for a, how in chain] != ["frame", "call", "frame", "frame"] or \
                other[0][2] != link.WINDOWS_OUTSIDE or other[0][5] or other[0][4] != 0x7bc3a0b1:
            wrong.append("%.2f s: %s" % (seconds, [(r[0], r[2], [(sampler.code.function(a - 1) or (0, hex(a)))[1]
                                                                   for a, how in r[5]]) for r in rows]))
    if not with_rows or wrong or not without or requests.answered != len(with_rows) or \
            requests.asked < requests.answered + 1 or requests.off or request_file.exists() or \
            not sampler.delta or not sampler.threads:
        return "%d samples with threads, %d without, %s; the start-up's stand-in saw %d and wrote %d; %s" % (
            len(with_rows), len(without), requests.words(), answers.seen, answers.written, wrong[:2])
    snote, slines = link.write_samples(rdir, sampler, sampler.where, lambda fn: (fn[2] or "").startswith("unknown_"))
    text = (rdir / "samples.tsv").read_text()
    lines = text.splitlines()
    main_lines = [l for l in lines if "\t0x00000024 (main)\t" in l]
    kinds = dict((r[1], r[2]) for r in slines)
    if not lines[0].startswith("seconds\tthread\tdoing\tat\tcalls") or len(main_lines) != len(with_rows) or \
            "\t%s\t_port_test_wait+0x4 (port__test.obj)\t_port_test_present+0x7 (port__test.obj) <- " % (
                link.WINDOWS_IN_IMAGE) not in main_lines[0] or "port_test_other" in text or \
            len([l for l in lines if "\tno thread's place (" in l]) != len(without) or \
            "0x7bc3a0b1" not in text or "the threads' places by the start-up on request" not in snote or \
            requests.words() not in snote or \
            "the main thread was in the image's code in %d of %d" % (len(with_rows), len(with_rows)) not in snote or \
            "port_test_frame" not in kinds.get("innermost game function", "") or \
            "port_test_loop" in kinds.get("innermost game function", "") or "100%" not in kinds.get("main thread", ""):
        return "samples.tsv %r ...; %s; rows %s" % (text[:400], snote, kinds)
    # the report's text without the lists, a line in each one's place
    whole = errs_file.read_text()
    lists, rest = link.windows_request_lists(whole, lambda l: "(request %d, %d lines)" % (l["number"], l["lines"]))
    if [l["number"] for l in lists] != list(range(1, len(lists) + 1)) or len(lists) != answers.written or \
            any(l["said"] != 2 or l["ended"] != 2 or len(l["places"]) != 2 or l["words"] != 64 for l in lists) or \
            "port windows: thread " in rest or rest.count("a line of the game's\n") != len(lists) or \
            rest.count("(request 1, 2 lines)\n") != 1 or not rest.startswith("port windows: start-up done"):
        return "the lists read back %s; the rest %r" % ([(l["number"], l["said"], l["ended"]) for l in lists], rest[:300])
    # requests nothing answers: none after the third, the file taken away
    alone_errs = rdir / "alone-stderr.txt"
    alone_errs.write_text("port windows: start-up done; calling main\n")
    alone = link.WindowsPlaceRequests(rdir / "alone-request", alone_errs, 0.05)
    got = [alone.ask() for _ in range(link.WINDOWS_REQUEST_TRIES + 2)]
    if any(g is not None for g in got) or alone.asked != link.WINDOWS_REQUEST_TRIES or alone.answered or \
            "answered none of the first %d" % link.WINDOWS_REQUEST_TRIES not in alone.off or \
            alone.file.exists() or alone.begin() or alone.late:
        return "requests nothing answers: %s, %s" % (got, alone.words())
    # answers that come late: the start-up answers, so the requests go on after the third with a longer wait each time, and
    # one answered in time is read
    slow_errs = rdir / "slow-stderr.txt"
    slow_errs.write_text("port windows: start-up done; calling main\n")
    slow = link.WindowsPlaceRequests(rdir / "slow-request", slow_errs, 0.02)
    first = [slow.ask()]
    with open(slow_errs, "a") as f:
        f.write("\n".join(winrequest_lines(1, WINPLACES_BASE)) + "\n")
    first += [slow.ask() for _ in range(link.WINDOWS_REQUEST_TRIES)]
    grown, on = slow.wait, slow.begin()
    with open(slow_errs, "a") as f:
        f.write("\n".join(winrequest_lines(2, WINPLACES_BASE)) + "\n")
    if slow.file.exists():
        slow.file.unlink()
    got = slow.answer()
    longest = link.WINDOWS_REQUEST_LONGEST
    slow.wait = longest * 0.9
    slow.begin()
    slow.answer(True)
    if any(first) or not on or slow.off or not got or got["number"] != 2 or slow.answered != 1 or slow.late != 1 or \
            abs(grown - 0.02 * 2 ** len(first)) > 1e-6 or slow.wait != longest or \
            "1 answer late and left out (the wait grown from 0.02 s to" not in slow.words():
        return "answers that come late: %s, going on %s, then %s; %s" % (first, on, got, slow.words())
    quiet = link.WindowsSampler(map_file, 0.2, None, [], None, alone)
    quiet.take(lambda addr, n: None, 0.0)
    quiet.poll(None, True)
    qnote, _ = link.write_samples(rdir / "quiet" if (rdir / "quiet").mkdir() is None else rdir, quiet,
                                  quiet.where, lambda fn: True)
    qhead = (rdir / "quiet" / "samples.tsv").read_text().splitlines()[0]
    if quiet.threads or qhead != "seconds\tgame time\tpicture" or "no thread's place is read" not in qnote or \
            "no more were made" not in qnote:
        return "a sampler whose requests nothing answers: %r, %s" % (qhead, qnote)
    said.append("the threads' places on request, from a stand-in for the start-up's requests thread and a made-up "
                "image with real calls: %s (the second left unanswered on purpose): each answered sample has the "
                "main thread in the image's code, called from %s (the game function between a port function's "
                "saved frame pointer and the next frame found by its call, a stale return address left out), and "
                "a thread outside the image; samples.tsv a row a thread; requests nothing answers stop after %d, "
                "the file taken away, and the samples keep the old form; an answer that comes late keeps them "
                "going, each wait twice the last" % (
                    requests.words(), " <- ".join(want), link.WINDOWS_REQUEST_TRIES))
    return ""


# winplaces: the Windows start-up's lines at its time limit (the form of port/runtime/test.py's WINDOWS_THREAD_LINE), with the
# image at 0x10000000: the main thread in port_test_function with two return addresses among its words (one a data address,
# one Wine's), a thread outside the image whose one word follows no call, one that could not be opened; and the main thread's
# own line before them
WINPLACES_BASE = 0x10000000

WINPLACES_LINES = [
    "port windows: still running after 60 s; the program ends itself through exit",
    "port windows: the main thread at 0x10000015 (image base 0x10000000); stack: 0x10000085 0x10000018",
    "port windows: the threads at the time limit: 3 (the time limit's own two left out), each held still in turn; "
    "up to 256 stack words each, from the stack pointer up",
    "port windows: thread 0x00000024 (the main thread) at 0x10000015 (image base 0x10000000); stack pointer "
    "0x0032fe00, top 0x00340000; stack words: 0x00000001 0x10000085 0x10001010 0x7bc30000 0x10000018",
    "port windows: thread 0x00000030 at 0x7bc3a0b1 (image base 0x10000000); stack pointer 0x0062fe00, top "
    "0x00640000; stack words: 0x10000090",
    "port windows: thread 0x00000031 could not be opened (it may have ended)",
    "port windows: the threads' places end (lines written: 3)"]


def check_windows_places(link, probe, out):
    """The threads' places the Windows start-up writes at its time limit,
    read with no Windows program
    run, by the made-up map of the winsample image (code at 0x10 and 0x80)
    and made-up image bytes where only the words at +0x18 and +0x85 follow a
    call: a row a thread (its id, main marked; where it was, rebased from
    0x10000000; the image's return addresses on its stack, the data word
    and the word that follows no call left out; its stack pointer, top and
    words), the summary's words; the same lines written at a crash
    ("the threads at the crash", the note saying so); a count row when
    the line after them is missing; and a row for places not done in time. Each made-up line
    matches port/runtime/test.py's WINDOWS_THREAD_LINE."""
    wdir = fresh(out / "winplaces")
    map_file = wdir / "image-run.map"
    map_file.write_text(winsample_map(link.WINDOWS_BASE))
    rows = link.windows_map(map_file)[0]
    keys = [a for a, n in rows]

    def code(rva, n):
        return b"\0\0\xe8\0\0\0\0" if n == 7 and rva + 7 in (0x18, 0x85) else b"\0" * n
    text = "\n".join(WINPLACES_LINES) + "\n"
    dem = {}
    got, note = link.windows_thread_places(text, rows, keys, dem, code)
    main_r = [r for r in got if r[1] == "0x00000024 (main)"]
    other = [r for r in got if r[1] == "0x00000030"]
    gone = [r for r in got if r[1] == "0x00000031"]
    bad = []
    if len(got) != 3 or not main_r or not other or not gone:
        bad.append("rows %s" % (got,))
    else:
        m = main_r[0]
        if not re.match(r"^at .*port_test_function.*\+0x5$", m[2]) or \
                not re.match(r"^.*port_test_c_function.*\+0x4 <- .*port_test_function.*\+0x7$", m[3]) or \
                m[4] != "stack pointer 0x0032fe00, top 0x00340000; 5 stack words, 2 of them the image's return " \
                        "addresses":
            bad.append("the main thread's row %s" % (m,))
        if other[0][2] != "at 0x7bc3a0b1 (outside the image)" or other[0][3] != "" or \
                "1 stack words, 0 of them" not in other[0][4]:
            bad.append("the other thread's row %s" % (other[0],))
        if gone[0][2] != "could not be opened (it may have ended)":
            bad.append("the thread that ended %s" % (gone[0],))
    if "3 threads, up to 256 stack words each; the main thread at " not in note or \
            "port_test_c_function" not in note:
        bad.append("the note %r" % note)
    # the line after them missing, or a count before them that is not the lines': a count row; places not done in time
    short, snote = link.windows_thread_places("\n".join(WINPLACES_LINES[:-1]) + "\n", rows, keys, dem, code)
    if [r for r in short if r[1] == "count"] != [("thread", "count", "3 said before them, 3 lines (3 in their form), "
                                                  "nothing said after them", "", "")]:
        bad.append("with no line after them %s" % ([r for r in short if r[1] == "count"],))
    four = "\n".join([WINPLACES_LINES[2].replace("limit: 3 ", "limit: 4 ")] + WINPLACES_LINES[3:]) + "\n"
    if [r for r in link.windows_thread_places(four, rows, keys, dem, code)[0] if r[1] == "count"] != \
            [("thread", "count", "4 said before them, 3 lines (3 in their form), 3 said after them", "", "")]:
        bad.append("with 4 said before 3 lines: no count row")
    late, lnote = link.windows_thread_places(
        "\n".join(WINPLACES_LINES[:3]) + "\nport windows: the threads' places were not done in 10 s; the process "
        "ends at once\n", rows, keys, dem, code)
    if ("thread", "not read", "the threads' places were not done in 10 s; the process ends at once", "", "") \
            not in late or "not done in 10 s" not in lnote:
        bad.append("places not done %s, %r" % (late, lnote))
    # the same places written at a crash: the same rows, the note says when
    crash, cnote = link.windows_thread_places(text.replace("the threads at the time limit:", "the threads at the crash:"),
                                              rows, keys, dem, code)
    # the first line is the thread that crashed, as the exception left it; here the main thread
    first = "the thread that crashed, as the exception left it; "
    if len(crash) != len(got) or crash[1:] != got[1:] or crash[0][:4] != main_r[0][:4] or \
            crash[0][4] != first + main_r[0][4] or \
            not cnote.startswith("the threads' places at the crash (windows/run.txt): 3 threads, up to 256 stack "
                                 "words each; the thread that crashed (the main thread) at ") or \
            "; the main thread at" in cnote:
        bad.append("the places at a crash %s, %r" % (crash, cnote))
    # a crash on another thread: that thread first, then the main thread
    swapped = "\n".join([WINPLACES_LINES[2].replace("the time limit:", "the crash:"), WINPLACES_LINES[4],
                         WINPLACES_LINES[3], WINPLACES_LINES[5], WINPLACES_LINES[6]]) + "\n"
    other_c, onote = link.windows_thread_places(swapped, rows, keys, dem, code)
    if len(other_c) != 3 or other_c[0][1] != "0x00000030" or not other_c[0][4].startswith(first) or \
            other_c[1][1] != "0x00000024 (main)" or other_c[1][4].startswith(first) or \
            "the thread that crashed (0x00000030) at 0x7bc3a0b1 (outside the image); the main thread at " \
            not in onote:
        bad.append("a crash on another thread %s, %r" % (other_c, onote))
    # lists written on request before the time limit's (a sample's): the time limit's rows and note as without them, the lists
    # counted
    asked = "\n".join(WINPLACES_LINES[:1] + winrequest_lines(1, WINPLACES_BASE) + ["a line of the game's"] +
                      winrequest_lines(2, WINPLACES_BASE)[:-1] + WINPLACES_LINES[1:]) + "\n"
    lists, rest = link.windows_request_lists(asked)
    with_lists = link.windows_thread_places(asked, rows, keys, dem, code)
    if with_lists != (got, note) or [(l["number"], l["said"], l["lines"], len(l["places"]), l["ended"])
                                     for l in lists] != [(1, 2, 2, 2, 2), (2, 2, 2, 2, None)] or \
            rest != "\n".join(WINPLACES_LINES[:1] + ["a line of the game's"] + WINPLACES_LINES[1:]) + "\n":
        bad.append("with lists written on request: %s, %r; the lists %s" % (
            with_lists[0], with_lists[1][:120], [(l["number"], l["lines"], l["ended"]) for l in lists]))
    nothing = link.windows_thread_places("port windows: still running after 60 s\n", rows, keys, dem, code)
    if nothing != ([], ""):
        bad.append("no places %s" % (nothing,))
    form = probe.load_runtime_test().WINDOWS_THREAD_LINE
    unmatched = [l for l in WINPLACES_LINES if l.startswith("port windows: thread ") and not form.match(l)]
    if unmatched:
        bad.append("lines not in the start-up's form: %s" % unmatched)
    if bad:
        return failed("winplaces: %s" % "; ".join(bad))
    return passed("winplaces: the threads' places at the time limit, by a made-up map with the image moved: the main "
          "thread with 2 return addresses of 5 words, a thread outside the image, one that ended; the same "
          "written at a crash, the thread that crashed first and named (the main thread, or another before "
          "it); two lists written on request before them left out of the rows; a count row and places not done; the made-up "
          "lines in port/runtime/test.py's own form")
