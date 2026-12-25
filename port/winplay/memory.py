"""port/winplay/memory.py: values read from the going game's memory.

The Watcher finds the run's process that holds the image and reads it through /proc, which the system lets the process's
parent do; the program is never stopped. What it reads is named by a watch's spec: a global of the image's map, steps from
there, and the kind of the value, such as

    g_player_records->0x44->0x2c:unit

A step "->N" reads a pointer and adds N, "+N" adds N, and the four record steps go from a handle to its record in a table."""

import os
import re
import struct

from winplay.image import IMAGE_BASE, image_header, read_map, symbol_address

WATCH_SPEC_RE = re.compile(r"^(\w+)((?:(?:->|[+@#%!])(?:0x[0-9a-fA-F]+|\d+))*)(?::(\w+))?$")
WATCH_STEP_RE = re.compile(r"(->|[+@#%!])(0x[0-9a-fA-F]+|\d+)")
UNIT_HEADERS = "g_object_headers"
# a record step: (the table's global, whether that points to a pool, whose data is at +0x44, or is the table's own address, the
# record's size, where in the record the address the step goes to is held; None: it goes to the record itself)
WATCH_RECORDS = {"@": (UNIT_HEADERS, True, 12, 8), "#": (UNIT_HEADERS, True, 12, None),
                 "%": ("g_device_groups", True, 12, None), "!": ("g_tag_instances", False, 16, 8)}
# the kinds of value; "unit" is an object's handle, and its value that object's centre
WATCH_KINDS = {"u8": "<B", "u16": "<H", "u32": "<I", "i32": "<i", "u64": "<Q", "i16": "<h", "f32": "<f", "f32x2": "<2f",
               "f32x3": "<3f", "unit": "<i"}
WATCH_EVERY = 1.0               # seconds between two reads (--watch-every)
# names for groups of specs: the render camera's point and forward vector, the first player's unit, and the count of the
# game's sound calls, which port/link.py's Windows images keep
WATCH_ALIASES = {"camera": ("g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3"),
                 "player": ("g_player_records->0x44->0x2c:unit",), "sound-work": ("port_link_work_calls:u32",)}
# the globals read with no watch that asks for them: the record steps' tables, the look stick's settings and the objects the
# level's scripts name. A map that lacks one is no fault
NAMED_OBJECTS, NAMED_MOST = "g_object_indices_by_name", 0x280
OWN_NAMES = tuple(sorted(set(w[0] for w in WATCH_RECORDS.values()))) + (
    NAMED_OBJECTS, "g_globals_tag", "g_input_gamepad_globals", "g_player_control_globals")
# the object headers: a pool with its count, the highest index in use and its data at these places, 12 bytes an object with its
# identifier first, its type and the object's address; an object's centre
POOL_COUNT, POOL_HIGHEST, POOL_DATA = 0x20, 0x38, 0x44
HEADER_SIZE, HEADER_TYPE, HEADER_OBJECT, UNIT_CENTRE = 12, 3, 8, 0x30
OBJECT_UNIT_TYPES = (0, 1)      # a biped and a vehicle
OBJECT_MOST = 4096


def told_fault(e):
    """A fault of this folder's own that was caught, in words, with the line it came from."""
    at = e.__traceback__
    while at is not None and at.tb_next is not None:
        at = at.tb_next
    return "%s: %s%s" % (type(e).__name__, e, "" if at is None else " (%s, line %d)" % (
        at.tb_frame.f_code.co_name, at.tb_lineno))


def short16(value):
    """A script global's value as a watch reads it (32 bits): its low 16 bits, signed; None for no read."""
    return None if value is None else (int(value) + 0x8000 & 0xffff) - 0x8000


def watch_specs(specs):
    """(the specs, aliases expanded: [(spec, global, [(step, offset)], kind)], those not understood)"""
    got, bad = [], []
    for raw in specs:
        for spec in WATCH_ALIASES.get(raw.strip(), (raw.strip(),)):
            m = WATCH_SPEC_RE.match(spec)
            if not m or (m.group(3) or "u32") not in WATCH_KINDS:
                bad.append(raw)
                continue
            steps = [(k, int(v, 0)) for k, v in WATCH_STEP_RE.findall(m.group(2) or "")]
            got.append((spec, m.group(1), steps, m.group(3) or "u32"))
    return got, bad


def session_processes(session):
    """The processes of a session, its leader first. A run is started in a session of its own."""
    got = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                stat = f.read()
            if int(stat[stat.rindex(")") + 2:].split()[3]) == session:
                got.append(int(entry))
        except (OSError, ValueError, IndexError):
            continue
    return sorted(got, key=lambda p: (p != session, p))


def mapped_bases(pid, image):
    """Where a process has the image file's first page mapped, if it does: Wine may copy an image into memory instead."""
    real, bases = os.path.realpath(image), []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                parts = line.split(None, 5)
                if len(parts) == 6 and parts[5].strip() == real and int(parts[2], 16) == 0:
                    bases.append(int(parts[0].split("-")[0], 16))
    except (OSError, ValueError):
        pass
    return bases


class Watcher:
    """The run's process. SPECS are read every EVERY seconds into samples; all else is read when it is asked for."""

    def __init__(self, image, map_file, specs, every=WATCH_EVERY):
        self.image, self.every = image, every
        self.specs, self.bad = watch_specs(specs)
        rows = read_map(map_file)[0]
        wanted = set(name for _, name, _, _ in self.specs)
        wanted.update(WATCH_RECORDS[step][0] for _, _, steps, _ in self.specs for step, _ in steps if step in WATCH_RECORDS)
        wanted.update(UNIT_HEADERS for _, _, _, kind in self.specs if kind == "unit")
        self.addresses = dict((name, symbol_address(rows, name)) for name in sorted(wanted))
        for name in OWN_NAMES:
            at = symbol_address(rows, name)
            if at is not None:
                self.addresses[name] = at
        self.header_at, self.header = image_header(image)
        self.pid, self.base, self.mem, self.last = None, None, None, None
        self.samples = []       # (run second, [value or None])
        self.unread = 0         # reads before the image's process was found
        self.problem = None

    def missing(self):
        """The globals asked for that the image's map lacks."""
        return sorted(name for name, at in self.addresses.items() if at is None)

    # ---- the process

    def _find(self, session):
        """Whether one of the session's processes holds the image: its header is at the image's base."""
        if self.header is None:
            self.problem = "the image has no PE header to find its process by"
            return False
        for pid in session_processes(session):
            for base in mapped_bases(pid, self.image) + [IMAGE_BASE]:
                try:
                    mem = open("/proc/%d/mem" % pid, "rb", buffering=0)
                except OSError as e:
                    self.problem = "/proc/%d/mem cannot be opened (%s)" % (pid, e.strerror)
                    break
                if self._read(mem, base + self.header_at, len(self.header)) == self.header:
                    self.pid, self.base, self.mem, self.problem = pid, base, mem, None
                    return True
                mem.close()
        return False

    def find(self, session):
        """The image's process, or None."""
        if self.mem is None:
            self._find(session)
        return self.pid

    def poll(self, second, session):
        """Every spec read, when it is time."""
        if not self.specs or (self.last is not None and second - self.last < self.every):
            return
        self.last = second
        if self.mem is None and not self._find(session):
            self.unread += 1
            return
        # (the second as the table keeps it, so that --report-only sums the same reads up into the same spans)
        self.samples.append((round(second, 3), [self.value(s) for s in self.specs]))

    def close(self):
        if self.mem is not None:
            self.mem.close()
            self.mem = None

    def where(self):
        """Where the process and its globals were, for the report."""
        return {"pid found": self.pid is not None, "image base": None if self.base is None else "0x%x" % self.base,
                "addresses": dict((n, None if a is None else "0x%x" % a) for n, a in self.addresses.items())}

    # ---- the reads

    @staticmethod
    def _read(mem, address, size):
        try:
            mem.seek(address)
            got = mem.read(size)
            return got if len(got) == size else None
        except (OSError, ValueError, OverflowError):
            return None

    def read_at(self, address, size):
        """SIZE bytes of the process at ADDRESS, or None."""
        return self._read(self.mem, address, size) if self.mem is not None and address else None

    def pointer(self, address):
        """The address held at ADDRESS; 0 for none."""
        raw = self._read(self.mem, address, 4)
        return struct.unpack("<I", raw)[0] if raw else 0

    def chase(self, name, *offsets):
        """The address come to from the global NAME by reading a pointer and adding an offset, once for each of OFFSETS; None
        where a pointer is null."""
        address = self.addresses.get(name)
        if address is None or self.mem is None:
            return None
        address += self.base - IMAGE_BASE
        for offset in offsets:
            address = self.pointer(address)
            if not address:
                return None
            address += offset
        return address

    def record(self, step, handle):
        """Where a record step goes from a handle or an index (its low 16 bits), or None."""
        table, pool, size, held = WATCH_RECORDS[step]
        if handle is None or handle == -1:
            return None
        at = self.chase(table, *([POOL_DATA] if pool else []) + [size * (handle & 0xffff)])
        return at if at is None or held is None else self.pointer(at + held) or None

    def value(self, spec):
        """A watch's value now: a number or a list of numbers, or None."""
        _, name, steps, kind = spec
        address = self.chase(name)
        for step, offset in steps:
            if not address:
                return None
            if step == "->":
                address = self.pointer(address)
            elif step in WATCH_RECORDS:
                raw = self._read(self.mem, address, 4)
                address = self.record(step, struct.unpack("<i", raw)[0]) if raw else None
            address = address + offset if address else None
        form = WATCH_KINDS[kind]
        raw = self._read(self.mem, address, struct.calcsize(form)) if address else None
        if raw is None:
            return None
        got = struct.unpack(form, raw)
        if kind == "unit":
            return self.unit_centre(got[0])
        return got[0] if len(got) == 1 else list(got)

    # ---- the objects

    def object_address(self, handle):
        """The address of the object of a handle, or None."""
        return self.record("@", handle)

    def unit_centre(self, handle):
        """The centre of the object of a handle, or None."""
        obj = self.object_address(handle)
        raw = self._read(self.mem, obj + UNIT_CENTRE, 12) if obj else None
        return list(struct.unpack("<3f", raw)) if raw else None

    def object_type(self, handle):
        """The type of the object of a handle, or None."""
        header = self.record("#", handle)
        raw = self._read(self.mem, header + HEADER_TYPE, 1) if header else None
        return raw[0] if raw else None

    def named_object(self, name):
        """The address of the object that is number NAME among those the level's scripts name, or None."""
        at = self.chase(NAMED_OBJECTS, 4 * name) if 0 <= name < NAMED_MOST else None
        raw = self._read(self.mem, at, 4) if at else None
        return self.object_address(struct.unpack("<i", raw)[0]) if raw else None

    def objects(self, types=OBJECT_UNIT_TYPES, most=OBJECT_MOST):
        """The objects of these types that there are now: [(index, type, address)]."""
        pool = self.chase(UNIT_HEADERS, 0)
        head = self._read(self.mem, pool, POOL_DATA + 4) if pool else None
        if head is None:
            return []
        count, high, data = (struct.unpack_from(form, head, at)[0] for form, at in (
            ("<i", POOL_COUNT), ("<i", POOL_HIGHEST), ("<I", POOL_DATA)))
        n = max(0, min(count, high, most))
        rows = self._read(self.mem, data, HEADER_SIZE * n) if n and data else None
        got = []
        for i in range(n if rows else 0):
            ident, _, kind, _, obj = struct.unpack_from("<hBBII", rows, HEADER_SIZE * i)
            if ident and obj and kind in types:
                got.append((i, kind, obj))
        return got
