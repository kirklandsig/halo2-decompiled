"""port/online/menu_copies.py manages a copy of the game during a menu run.

Start with Copy. It keeps the process, its output and the observations
for one copy. DesktopCopy starts a Windows copy on its own Wine desktop.

The drive helpers read saves and profiles. CacheSlots tracks the maps
on the drives. snapshot saves pictures, FrameTimes measures frame times,
and Watch records changes in the globals named by --watch."""
import glob
import os
import pathlib
import re
import struct
import subprocess
import sys
import time
import zlib
from contextlib import contextmanager

from menu_screens import ALL_DATA_KINDS, MIN_POINTER, WRITABLE_DATA_KINDS, Names, image_symbols, mapped_base, \
    read_gamertag, read_wide_text

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LINK = os.path.join(ROOT, "port", "link.py")
# how often the program of a copy on a desktop of its own is looked for, and how
# long its status is waited for once the command that started it has ended
DESKTOP_FIND_EVERY, DESKTOP_STATUS_WAIT = 0.5, 15.0
STDERR_BLOCK_SIZE = 65536
WINDOWS_END_LINE = "end"            # menu_pad.c: the copy ends itself


# ---------------------------------------------------------------- the process

class DesktopCopy:
    """Start a Windows copy on its own Wine desktop and expose pid and poll().

    link is the port/link.py module. It builds the launch command and finds
    the game process by its unique HALO2_PORT_ROOT in env. The batch file,
    output and exit status go in folder."""

    def __init__(self, link, wine, image, folder, size, name, env, preexec_fn=None):
        self.link, self.image, self.folder = link, image, folder
        self.marker = "HALO2_PORT_ROOT=" + env["HALO2_PORT_ROOT"]
        self.found, self.searched, self.ended, self.status = None, 0.0, None, None
        os.makedirs(folder)
        self.stdout, self.stderr = [os.path.join(folder, n) for n in ("stdout.txt", "stderr.txt")]
        for path in (self.stdout, self.stderr):
            open(path, "w").close()         # (followed from the start; the batch file writes into them)
        cmd, batch, text = link.windows_desktop_start(wine, image, pathlib.Path(folder), size, name)
        with open(batch, "w", newline="") as f:
            f.write(text)
        env = dict((k, v) for k, v in env.items() if k not in link.WINDOWS_DESKTOP_UNSET)
        with open(os.path.join(folder, "wine.txt"), "wb") as out:
            self.starter = subprocess.Popen(cmd, cwd=folder, stdout=out, stderr=subprocess.STDOUT,
                                            stdin=subprocess.DEVNULL, env=env, preexec_fn=preexec_fn)

    @property
    def pid(self):
        """The program's process, or the command's while there is none."""
        if self.found is None and self.status is None and time.time() - self.searched >= DESKTOP_FIND_EVERY:
            self.searched = time.time()
            process = self.link.windows_image_process(self.image, self.marker)
            self.found = process and process[0]
        return self.found or self.starter.pid

    def poll(self):
        """Return the low byte of the game's exit status, or None while waiting.
        If the batch file still gives no status DESKTOP_STATUS_WAIT seconds
        after the launcher exits, use the launcher's exit code or 1 if zero."""
        if self.status is None:
            try:
                with open(os.path.join(self.folder, "status.txt"), errors="replace") as f:
                    whole = self.link.windows_desktop_status(f.read())
            except OSError:
                whole = None
            if whole is not None:
                self.status = whole & 0xff
                self.starter.poll()
            elif self.starter.poll() is not None:
                self.ended = self.ended or time.time()
                if time.time() - self.ended >= DESKTOP_STATUS_WAIT:
                    self.status = self.starter.returncode or 1
        return self.status


class Copy:
    def __init__(self, name, script, folder):
        self.name = name
        self.script = script
        self.folder = folder
        self.lines = []           # (seconds, line) of the standard error
        self.proc = None
        self.lead_log = []        # (seconds, whether the copy leads its session), each change (Session)
        self.session_details_log = []  # (seconds, the session's machines, players, type and map), each change (Session)
        self.guests = 0           # --guests: the gamepads beside the first
        self.made_guests = 0      # --make-guests
        self.fighter = None       # menu_fight.py's Fighter, with a "fight" step in the plan
        self.snapshots_kept = 0
        self.frame_seen = None
        self.status = None
        self.signalled = False
        self.planner = None
        self.screen_log = []      # (seconds, screens) each time they changed
        self.windows = None       # --windows: (the image, its preferred load address)
        self.base = None          # where the Windows image is mapped in the copy's process
        self.asked_end = False    # --windows: the pad's "end" line has been written
        self.named_saves = None  # the count of named save folders at the start (named_saves)
        self.profiles_start = None  # each saved profile's name and remembered account (profile_accounts)
        self.state_log = []       # (seconds, the session's owner state) each time it changed (Session)
        self.results_log = []     # (seconds, results text) when the screen opens or the results change
        self.results_shown = False

    def memory(self):
        """Return (PID, offset to add to symbol addresses), or None until
        the Windows image is mapped. The offset is zero on POSIX."""
        if self.windows is None:
            return self.proc.pid, 0
        if self.base is None:
            self.base = mapped_base(self.proc.pid, self.windows[0])
        return None if self.base is None else (self.proc.pid, self.moved())

    def moved(self):
        """How far the copy's image lies from the names' addresses (0 for a
        POSIX copy, and for a Windows copy whose image was never found)."""
        return self.base - self.windows[1] if self.windows is not None and self.base is not None else 0

    def record_stderr(self, out, t, line):
        """Record one decoded line with the same elapsed time in memory and on disk."""
        self.lines.append((t, line))
        out.write("%8.2f %s\n" % (t, line))

    def reader(self, stream, start):
        with open(os.path.join(self.folder, "stderr.txt"), "w") as out:
            for raw in iter(stream.readline, b""):
                line = raw.decode("utf-8", "replace").rstrip("\n")
                self.record_stderr(out, time.time() - start, line)
                out.flush()

    def record_windows_stderr(self, out, t, raw):
        """Decode one Windows log line and record it at the batch's read time."""
        self.record_stderr(out, t, raw.decode("utf-8", "replace").rstrip("\r"))

    def follower(self, path, start):
        """Record a Windows copy's standard error from the file at PATH until
        the copy has ended and the file has no more. Each whole line is
        recorded as it comes, with the second it was read. A last line
        without an end is recorded too."""
        pending = b""
        with open(os.path.join(self.folder, "stderr.txt"), "w") as out, open(path, "rb") as stream:
            while True:
                data = stream.read(STDERR_BLOCK_SIZE)
                if not data:
                    if self.proc.poll() is not None:
                        data = stream.read(STDERR_BLOCK_SIZE)     # what came between the read and the end
                        if not data:
                            break
                    else:
                        time.sleep(0.1)
                        continue
                pending += data
                whole, newline, pending = pending.rpartition(b"\n")
                if not newline:
                    continue
                t = time.time() - start
                for raw in whole.split(b"\n"):
                    self.record_windows_stderr(out, t, raw)
                out.flush()
            if pending:
                self.record_windows_stderr(out, time.time() - start, pending)

    def ask_end(self):
        """Ask a Windows copy to end itself: write the pad's "end" line, once.
        Return True, or False for a copy without a pad file, which runs to
        its limit."""
        if not self.planner:
            return False
        if not self.asked_end:
            self.asked_end = True
            with open(self.planner.pad_file, "a") as f:
                f.write(WINDOWS_END_LINE + "\n")
        return True


# ---------------------------------------------------------------- its drives

SAVE_NAME_FILE = "savename.port"    # port/runtime: each save is a folder of the drive, its display name in this file

# the game's profile file in a save folder: it begins with the
# profile's settings, the name at +0x8 and the account it remembers at
# +0x48 (player_slot_remember_gamertag writes it: the gamertag when a sign-in ends
# connected, an empty name when the profile is signed in with no account)
PROFILE_FILE = "profile"
PROFILE_FILE_NAME = 0x8           # 32 wide characters
PROFILE_FILE_ACCOUNT = 0x48
PROFILE_HEADER_SIZE = PROFILE_FILE_ACCOUNT + 16  # through the last byte of the account name


def profile_accounts(root):
    """Each saved profile of the copy's u: drive, as the game's own files
    hold it: [(name, the account it remembers or "")], in folder order."""
    out = []
    for path in sorted(glob.glob(os.path.join(root, "u", "*", PROFILE_FILE))):
        try:
            with open(path, "rb") as f:
                data = f.read(PROFILE_HEADER_SIZE)
        except OSError:
            continue
        if len(data) < PROFILE_HEADER_SIZE:
            continue
        name = read_wide_text(data, PROFILE_FILE_NAME, 32)
        account = read_gamertag(data, PROFILE_FILE_ACCOUNT)
        out.append((name, account))
    return out


def describe_accounts(profiles):
    return ", ".join("%s%s" % (n, " (remembers %s)" % a if a else "") for n, a in profiles) or "none"


def named_saves(root):
    """Count save folders with a display name file on the copy's u:
    drive. These can hold game variants as well as profiles."""
    return len(glob.glob(os.path.join(root, "u", "*", SAVE_NAME_FILE)))


# The (drive, slot) of each file of the game's map cache. The header of a
# finished file holds the path of the map it was copied from.
# A map path in the header means the copy is complete. cache_copy_advance
# clears the header before copying (state 7) and writes it last (state 14).
# The path occupies 256 bytes at +0x20 in the 0x800-byte header.
#
# cache_file_path_from_slot (0x214cc0) names each file cache%03d.map.
# cache_file_choose_slot (0x214b80) assigns slots 0 and 1 on z: to the
# shared maps, 2 on n: to the main menu, 3 to multiplayer and 4 and 5
# to the campaign (src/maps/cache_file_slots.cpp).
CACHE_SLOTS = [("z", 0), ("z", 1), ("n", 2), ("n", 3), ("n", 4), ("n", 5)]
CACHE_HEADER_PATH = 0x20


class CacheSlots:
    def __init__(self):
        self.last = {}            # (copy, slot) -> the map its header names ("" for none)
        self.log = {}             # copy -> [(seconds, slot, map)]

    @staticmethod
    def read(root, drive, slot):
        try:
            with open(os.path.join(root, drive, "cache%03d.map" % slot), "rb") as f:
                f.seek(CACHE_HEADER_PATH)
                data = f.read(0x100)
        except OSError:
            return ""
        return data.split(b"\0")[0].decode("latin-1")

    def look(self, copy, t):
        root = os.path.join(copy.folder, "root")
        for drive, slot in CACHE_SLOTS:
            name = self.read(root, drive, slot)
            if self.last.get((copy.name, slot), "") != name:
                self.last[(copy.name, slot)] = name
                self.log.setdefault(copy.name, []).append((t, slot, name))
                with open(os.path.join(copy.folder, "cache.txt"), "a") as f:
                    f.write("%8.1f slot %d: %s\n" % (t, slot, name or "(none)"))

    def holds(self, copy, slots):
        return all(self.last.get((copy.name, s)) for s in slots)


# ---------------------------------------------------------------- its pictures

BMP_MIN_HEADER_BYTES = 54
# Byte offsets of the fields in the BMP header.
BMP_PIXEL_OFFSET_FIELD = 10
BMP_DIMENSIONS_OFFSET = 18
BMP_BITS_PER_PIXEL_OFFSET = 28


def png_of_bmp(data):
    """Convert a 32-bit BMP frame to PNG bytes, or return None for an
    unsupported or incomplete frame. Rows run bottom up for positive
    heights and top down for negative heights. Ignore the fourth byte
    of each blue, green, red pixel."""
    if len(data) < BMP_MIN_HEADER_BYTES or data[:2] != b"BM":
        return None
    offset, = struct.unpack_from("<I", data, BMP_PIXEL_OFFSET_FIELD)
    width, height = struct.unpack_from("<ii", data, BMP_DIMENSIONS_OFFSET)
    bits, = struct.unpack_from("<H", data, BMP_BITS_PER_PIXEL_OFFSET)
    if bits != 32 or width <= 0 or height == 0:
        return None
    rows = []
    for y in range(abs(height)):
        source = abs(height) - 1 - y if height > 0 else y
        line = data[offset + source * width * 4: offset + (source + 1) * width * 4]
        if len(line) < width * 4:
            return None
        rgb = bytearray(width * 3)
        rgb[0::3] = line[2::4]
        rgb[1::3] = line[1::4]
        rgb[2::3] = line[0::4]
        rows.append(b"\0" + bytes(rgb))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xffffffff)

    bit_depth, color_type, deflate, adaptive_filter, no_interlace = 8, 2, 0, 0, 0
    header = struct.pack(">IIBBBBB", width, abs(height), bit_depth, color_type, deflate, adaptive_filter, no_interlace)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + \
        chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b"")


def snapshot(copy, start):
    path = os.path.join(copy.folder, "frame.bmp")
    try:
        st = os.stat(path)
    except OSError:
        return
    key = (st.st_mtime_ns, st.st_size)
    if key == copy.frame_seen:
        return
    copy.frame_seen = key
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        return
    png = png_of_bmp(data)
    if png is None:
        return
    copy.snapshots_kept += 1
    name = "%04d-%06.1fs.png" % (copy.snapshots_kept, time.time() - start)
    with open(os.path.join(copy.folder, "frames", name), "wb") as f:
        f.write(png)


# ---------------------------------------------------------------- its frames, and what --watch names

# The copy's frame times are estimated from menu_pad_reads. With
# PORT_ONLINE_MENU_PAD set and HALO2_PORT_GAMEPADS=0, menu_pad.c counts
# reads of the first gamepad, usually one per frame. Checks for which
# gamepad takes first place also count. The runner reads the count with
# the screens once a second. The summary gives the seconds a frame over the
# whole run, each minute and each join (from the request to tap Down and A
# to the end of the join).
READS_SYMBOL = "menu_pad_reads"


@contextmanager
def read_copy_memory(pid):
    """Open the copy once and give the caller a read(address, size) function for this sample."""
    with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
        def read(address, size):
            mem.seek(address)
            return mem.read(size)

        yield read


def format_frame_time(seconds):
    """Show seconds per frame to two places, or a dash for a missing or zero interval."""
    return "%.2f" % seconds if seconds else "-"


class FrameTimes:
    def __init__(self, image, samples=None):
        self.address = None
        for address, kind, name in image_symbols(image)[0]:
            if kind in WRITABLE_DATA_KINDS and name == READS_SYMBOL:
                self.address = address
        # copy -> [(seconds, reads)]. Readers for different images can share
        # this dict so a join report includes frame counts from every copy.
        self.samples = samples if samples is not None else {}

    def look(self, copy, t):
        where = copy.memory()
        if self.address is None or where is None:
            return
        pid, moved = where
        try:
            with read_copy_memory(pid) as read:
                data = read(self.address + moved, 4)
        except OSError:
            return
        if len(data) == 4:
            self.samples.setdefault(copy.name, []).append((t, struct.unpack("<I", data)[0]))

    def between(self, name, t0, t1):
        """(frames, seconds a frame) from t0 to t1, from the first and last
        samples inside; (0, None) when there are none or no frame came."""
        inside = [(t, n) for t, n in self.samples.get(name, []) if t0 <= t <= t1]
        if len(inside) < 2 or inside[-1][1] <= inside[0][1]:
            return 0, None
        frames = inside[-1][1] - inside[0][1]
        return frames, (inside[-1][0] - inside[0][0]) / frames

    def lines(self, name, joins=()):
        samples = [(t, n) for t, n in self.samples.get(name, []) if n > 0]
        if self.address is None:
            return ["  frame times: the image has no %s" % READS_SYMBOL]
        if len(samples) < 2:
            return ["  frame times: no frame counted"]
        t0, t1 = samples[0][0], samples[-1][0]
        frames, each = self.between(name, t0, t1)
        out = ["  frame times (the game's reads of its gamepad, one a frame): %d frames from %.0f to %.0f s, "
               "%s s a frame" % (frames, t0, t1, format_frame_time(each))]
        minutes = []
        m = t0
        while m < t1:
            _, each = self.between(name, m, min(m + 60, t1))
            minutes.append(format_frame_time(each))
            m += 60
        out.append("    each minute from %.0f s: %s" % (t0, " ".join(minutes)))
        for start, end, result, others in joins:
            frames, each = self.between(name, start, end)
            text = "    join from %.1f to %.1f s (%s): %d frames here, %s s a frame" % (
                start, end, result, frames, format_frame_time(each))
            for other in others:
                frames, each = self.between(other, start, end)
                text += "; %s %d frames, %s s a frame" % (other, frames, format_frame_time(each))
            out.append(text)
        return out


def read_watched(read, address, through, size):
    """Read a watched value, following the pointer first for ->OFFSET, or return empty bytes for null."""
    if through is not None:
        pointer, = struct.unpack("<I", read(address, 4))
        if pointer < MIN_POINTER:
            return b""
        address = pointer + through
    return read(address, size)


class Watch:
    """Log changes in each copy's watched globals to <copy>/watch.txt as the screens are read.
    --watch NAME[+OFFSET][->OFFSET2]:SIZE reads SIZE bytes at NAME+OFFSET or follows the pointer there
    and adds OFFSET2. Pointers below 0x10000 count as null.
    Compare all the bytes but print only complete four-byte words in hexadecimal.
    A bad specification or an unknown name stops the runner."""

    def __init__(self, image, specs):
        data = {}
        for address, kind, name in image_symbols(image)[0]:
            if kind in ALL_DATA_KINDS:
                data.setdefault(Names.plain(name), address)
        self.items = []
        for spec in specs:
            m = re.match(r"^(\w+)(?:\+(0x[0-9a-fA-F]+|\d+))?(?:->(0x[0-9a-fA-F]+|\d+))?:(0x[0-9a-fA-F]+|\d+)$", spec)
            if not m or m.group(1) not in data:
                sys.exit("menu_run: --watch %s: NAME[+OFFSET][->OFFSET2]:SIZE with a data symbol of the image" % spec)
            offset = int(m.group(2), 0) if m.group(2) else 0
            through = int(m.group(3), 0) if m.group(3) else None
            self.items.append((spec, data[m.group(1)] + offset, through, int(m.group(4), 0)))
        self.last = {}

    def look(self, copy, t):
        where = copy.memory()
        if where is None:
            return
        pid, moved = where
        try:
            with read_copy_memory(pid) as read:
                for spec, address, through, size in self.items:
                    data = read_watched(read, address + moved, through, size)
                    if self.last.get((copy.name, spec)) == data:
                        continue
                    self.last[(copy.name, spec)] = data
                    words = " ".join("%08x" % w for (w,) in struct.iter_unpack("<I", data[:len(data) // 4 * 4])) \
                        if data else "(null)"
                    with open(os.path.join(copy.folder, "watch.txt"), "a") as f:
                        f.write("%8.1f %s %s\n" % (t, spec, words))
        except OSError:
            pass
