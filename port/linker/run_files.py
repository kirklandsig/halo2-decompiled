"""Prepare the run's console drives and report the files, log and picture it leaves.
Start with run_root for the drives and traced_files for file open attempts.
write_run_log saves the output streams. frame_numbers reads the picture.
remove_run_files cleans up new drive folders and any extra files the caller supplies."""

import collections
import os
import re
import shutil
import string
import struct
from dataclasses import dataclass
from pathlib import Path

from .common import ROOT, from_root, plural


# the system calls --trace-files records: the ones that open a file by name
TRACE_CALLS = ("open", "openat", "openat2", "creat")
TRACE_STRING_BYTES = 4096  # Maximum string length strace prints with -s.
TRACE_RE = re.compile(r'^\d+\s+openat2?\((?:AT_FDCWD|-?\d+), "(?P<path>(?:[^"\\]|\\.)*)"'
                      r'(?:, (?:\{flags=)?(?P<flags>[A-Z_|0-9]+))?.*?\)\s+=\s+(?P<result>-?\d+)(?: (?P<error>E[A-Z]+))?')
TRACE_UNFINISHED_RE = re.compile(r'^(\d+)\s+(.*) <unfinished \.\.\.>$')
TRACE_RESUMED_RE = re.compile(r'^(\d+)\s+<\.\.\. \w+ resumed>(.*)$')


def mapped_drive(letter):
    """Return the folder set for this drive, or None if the setting is absent."""
    return os.environ.get("HALO2_PORT_DRIVE_" + letter.upper())


def drive_folders(drives_root):
    """{letter: folder} of the run's console drives: what HALO2_PORT_DRIVE_<LETTER> names, else <root>/<letter>."""
    got = {}
    root = os.path.realpath(str(drives_root))
    for letter in string.ascii_lowercase:
        named = mapped_drive(letter)
        got[letter] = os.path.realpath(named) if named else os.path.join(root, letter)
    return got


@dataclass
class FileUse:
    """How often a path was asked for, how often in vain or to write, and the first refusal."""
    opens: int = 0
    failed: int = 0
    writes: int = 0
    first_error: str = ""


def traced_files(trace, drives_root):
    """Summarize the file open attempts that TRACE_RE recognizes by console drive path.
    The pattern requires a directory argument before the path, so ordinary open and creat calls do not count.
    Return (rows, count), where count is the number of distinct other host paths. Order rows by the first
    completed call and include paths that never opened successfully.
    The columns are drive, relative path, attempts, failures, write attempts, first error, current size and kind.
    kind is "file", "folder" or "missing". A missing path has the size -1."""
    # When drive folders overlap, the longest matching path identifies the drive.
    folders = drive_folders(drives_root)
    longest_first = sorted(folders.items(), key=lambda item: -len(item[1]))
    uses, other = collections.defaultdict(FileUse), set()
    cwd = (Path(trace).parent / "run").resolve()     # run_program starts the child beside the trace, in run/
    pending = {}
    try:
        with open(trace, errors="replace") as calls:
            lines = calls.read().splitlines()
    except OSError:
        return [], 0
    for line in lines:
        # strace can split a call across two lines with other threads' calls in between. Match the halves by ID.
        u = TRACE_UNFINISHED_RE.match(line)
        if u:
            pending[u.group(1)] = u.group(1) + " " + u.group(2)
            continue
        r = TRACE_RESUMED_RE.match(line)
        if r and r.group(1) in pending:
            line = pending.pop(r.group(1)) + r.group(2)
        m = TRACE_RE.match(line)
        if not m:
            continue
        path = m["path"]
        if "\\" in path:
            path = path.encode("latin-1", "replace").decode("unicode_escape", "replace")
        full = os.path.normpath(os.path.join(cwd, path))
        flags = m["flags"] or ""
        failed = int(m["result"]) < 0
        drive = next((d for d, f in longest_first if full == f or full.startswith(f + os.sep)), None)
        if drive is None:
            other.add(full)
            continue
        rel = os.path.relpath(full, folders[drive])
        use = uses[drive, rel]
        use.opens += 1
        if failed:
            use.failed += 1
            use.first_error = use.first_error or (m["error"] or "")
        if any(f in flags for f in ("O_WRONLY", "O_RDWR", "O_CREAT")):
            use.writes += 1
    got = []
    for (drive, rel), use in uses.items():
        host = os.path.join(folders[drive], rel)
        try:
            size = os.stat(host).st_size
            kind = "folder" if os.path.isdir(host) else "file"
        except OSError:
            size, kind = -1, "missing"
        got.append((drive, rel, use.opens, use.failed, use.writes, use.first_error, size, kind))
    return got, len(other)


@dataclass
class DriveTotals:
    """Count each traced path once per category, even if it was opened several times."""
    opened_files: int = 0
    opened_bytes: int = 0
    failed_paths: int = 0
    write_paths: int = 0
    folders: int = 0


def format_inventory_size(size):
    """Format a drive's byte count in decimal MB or GB, even for small drives."""
    if size < 1e9:
        return "%.1f MB" % (size / 1e6)
    return "%.2f GB" % (size / 1e9)


def format_trace_size(size):
    """Show small totals in KB in the file trace and use the drive inventory units for larger totals."""
    if size < 1e6:
        return "%.1f KB" % (size / 1e3)
    return format_inventory_size(size)


def files_summary(rows):
    """Summarize traced paths by drive for run.txt. Omit byte totals for drives set by HALO2_PORT_DRIVE_<LETTER>.
    The individual sizes still appear in files.tsv."""
    by_drive = collections.defaultdict(DriveTotals)
    for drive, rel, opens, failed, writes, why, size, kind in rows:
        totals = by_drive[drive]
        if failed < opens and kind == "folder":
            totals.folders += 1
        elif failed < opens:
            totals.opened_files += 1
            totals.opened_bytes += max(size, 0)
        if failed:
            totals.failed_paths += 1
        if writes:
            totals.write_paths += 1
    parts = []
    for drive, totals in by_drive.items():
        words = "%s: %d file%s opened" % (drive, totals.opened_files, plural(totals.opened_files))
        if not mapped_drive(drive):
            words += " (%s)" % format_trace_size(totals.opened_bytes)
        if totals.folders:
            words += ", %d folder%s listed" % (totals.folders, plural(totals.folders))
        if totals.failed_paths:
            words += ", %d not found or refused" % totals.failed_paths
        if totals.write_paths:
            words += ", %d for writing" % totals.write_paths
        parts.append(words)
    return ", ".join(parts)


def drive_directories(drives_root):
    """List the one-character directory names under the run root in order, or none if the scan fails."""
    try:
        with os.scandir(drives_root) as entries:
            return sorted(e.name for e in entries if e.is_dir() and len(e.name) == 1)
    except OSError:
        return []


def drive_summary(drives_root):
    """Summarize the files and bytes in each one-character directory under the run root.
    If an environment variable maps that drive elsewhere, list the variable instead of the totals.
    A drive with no directory under the run root does not appear."""
    parts = []
    for letter in drive_directories(drives_root):
        if mapped_drive(letter):
            parts.append("%s: HALO2_PORT_DRIVE_%s" % (letter, letter.upper()))
            continue
        count = size = 0
        for top, dirs, names in os.walk(os.path.join(drives_root, letter)):
            for n in names:
                try:
                    size += os.lstat(os.path.join(top, n)).st_size
                except OSError:
                    pass
                count += 1
        if not count:
            parts.append("%s: empty" % letter)
            continue
        parts.append("%s: %d file%s, %s nominal" % (letter, count, plural(count), format_inventory_size(size)))
    return ", ".join(parts)


def fresh_folder(folder):
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir()


RunRoot = collections.namedtuple("RunRoot", "root before shown")


def run_root(port_root, run_folder):
    """(the folder the console's drives lie in, the names it held before the run, how the report names it): --port-root's or a
    new one in the run's folder. One outside the tree is named by the option alone."""
    root = Path(port_root).resolve() if port_root else run_folder / "root"
    root.mkdir(parents=True, exist_ok=True)
    shown = from_root(root) if str(root).startswith(str(ROOT) + os.sep) else "--port-root"
    return RunRoot(root, set(os.listdir(root)), shown)


def run_made_folders(drives_root, before):
    """Return new one-character folders under the run root, excluding drives mapped by the environment."""
    return [letter for letter in drive_directories(drives_root) if letter not in before and not mapped_drive(letter)]


def companion_file(frame_file):
    """The file the drawing layer writes its counts to, beside its picture."""
    return Path(str(frame_file) + ".txt")


RUN_LOG_KEEP = 20000              # maximum bytes of each stream run.log keeps (the last ones)


def log_tail(text):
    """Returns the end of the stream that run.log keeps, at most RUN_LOG_KEEP bytes represented one byte per character.
    Skips up to three UTF-8 continuation bytes at the cut, the most a character has, to avoid starting inside one."""
    if len(text) <= RUN_LOG_KEEP:
        return text
    at = len(text) - RUN_LOG_KEEP
    while at < len(text) - RUN_LOG_KEEP + 3 and "\x80" <= text[at] <= "\xbf":
        at += 1
    return text[at:]


def write_log(path, head, rest):
    """Writes a run's log: head, link.py's own words, in UTF-8, then the run's streams with the bytes it wrote."""
    Path(path).write_bytes(head.encode("utf-8", "surrogateescape") + rest.encode("latin-1", "backslashreplace"))


def write_run_log(out, head, outs, errs):
    """Writes run.log: head, a line on what ran and how it ended, then the end of each stream. A stream longer than
    RUN_LOG_KEEP is also written whole, as run-stdout.txt or run-stderr.txt. Returns a note for the summary that names
    those files, or an empty string."""
    parts, note = keep_streams(out, (("standard output", "run-stdout.txt", outs),
                                     ("standard error", "run-stderr.txt", errs)))
    write_log(out / "run.log", head + "\n", "\n".join("# %s\n%s" % part for part in parts))
    return note


def keep_streams(out, streams):
    """Prepares the streams for run.log and saves long ones in full beside it. Removes an earlier copy when a stream fits.
    Takes (label, filename, text) triples and returns (log sections, summary note).
    Each section pairs a heading with the text kept in run.log. Other programs use the heading to find the full file."""
    whole, parts = [], []
    for label, name, text in streams:
        path = out / name
        if len(text) > RUN_LOG_KEEP:
            path.write_text(text, encoding="latin-1")
            whole.append("%s (%d lines)" % (name, text.count("\n")))
            tail = log_tail(text)
            parts.append(("%s (its last %d characters; the whole of it in %s)" % (label, len(tail), name),
                          tail))
        else:
            if path.exists():
                path.unlink()
            parts.append((label, text))
    return parts, ("the whole of a stream longer than run.log keeps: " + ", ".join(whole)) if whole else ""


def remove_run_files(drives_root, before, extra=()):
    """Try to remove new, unmapped drive folders and the extra files the caller supplies.
    The drives can hold about 1.5 GB of caches, plus saves and preferences. The extra files are the
    picture and its counts. Ignore removal errors. The returned message lists every drive
    selected for removal and mentions the picture if at least one extra file was removed.
    Return an empty string if there is nothing to report."""
    gone = []
    for letter in run_made_folders(drives_root, before):
        shutil.rmtree(os.path.join(drives_root, letter), ignore_errors=True)
        gone.append(letter + ":")
    files = 0
    for p in extra:
        try:
            os.unlink(p)
            files += 1
        except OSError:
            pass
    if not gone and not files:
        return ""
    return "deleted after reading: %s%s" % (
        "the drive folder%s %s" % (plural(len(gone)), ", ".join(gone)) if gone else "",
        "%sthe frame file" % (" and " if gone else "") if files else "")


BMP_HEADER_BYTES = 54
# Byte offsets in the bitmap file, measured from its BM signature.
BMP_PIXEL_OFFSET = 10
BMP_WIDTH_OFFSET = 18
BMP_HEIGHT_OFFSET = 22
BMP_BITS_OFFSET = 28


def frame_numbers(path):
    """(width, height, pixels not black, distinct colors) of the drawing layer's picture, a 32-bit bitmap; None without one."""
    try:
        data = Path(path).read_bytes()
    except OSError:
        return None
    return bitmap_numbers(data)


def bitmap_numbers(data):
    """Read the dimensions and pixel counts from the same bytes a sampler checksums."""
    if len(data) < BMP_HEADER_BYTES or data[:2] != b"BM":
        return None
    off = struct.unpack_from("<I", data, BMP_PIXEL_OFFSET)[0]
    width = struct.unpack_from("<i", data, BMP_WIDTH_OFFSET)[0]
    height = abs(struct.unpack_from("<i", data, BMP_HEIGHT_OFFSET)[0])
    bits = struct.unpack_from("<H", data, BMP_BITS_OFFSET)[0]
    if bits != 32 or width <= 0 or height == 0 or len(data) < off + width * height * 4:
        return None
    px = struct.unpack_from("<%dI" % (width * height), data, off)
    colors = set(p & 0xffffff for p in px)
    lit = sum(1 for p in px if p & 0xffffff)
    return width, height, lit, len(colors)
