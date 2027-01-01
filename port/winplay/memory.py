"""Read values from the running game without stopping it. told_fault() describes exceptions caught during a run.

Watcher finds the process that holds the image and reads its memory through /proc.
A watch spec names a global in the symbol map, a sequence of address steps and a value type. For example,

    g_player_records->0x44->0x2c:unit

"->N" follows a pointer and adds N. "+N" adds N directly.
The other steps read a handle, find the corresponding record and add N to the resulting address.
"@N" selects object data, "#N" an object header, "%N" a device group and "!N" tag data."""

import os
import re
import struct

from winplay.image import IMAGE_BASE, image_header, read_map, symbol_address

WATCH_OPERATOR = r"->|[+@#%!]"
WATCH_OFFSET = r"0x[0-9a-fA-F]+|\d+"
WATCH_SPEC_RE = re.compile(rf"^(\w+)((?:(?:{WATCH_OPERATOR})(?:{WATCH_OFFSET}))*)(?::(\w+))?$")
WATCH_STEP_RE = re.compile(rf"({WATCH_OPERATOR})({WATCH_OFFSET})")
OBJECT_HEADERS = "g_object_headers"
HEADER_FORMAT = "<hBBII"
HEADER_SIZE = struct.calcsize(HEADER_FORMAT)
HEADER_TYPE, HEADER_DATA = 3, 8  # offsets of the object type and data pointer
UNIT_CENTER = 0x30
DEVICE_GROUP_SIZE = 12
TAG_ENTRY_SIZE, TAG_DEFINITION = 16, 8  # bytes per tag and offset of its definition pointer
# Each entry gives (global, uses pool, record size, pointer offset).
# For a pool, follow its data pointer at POOL_DATA to find the table.
# A pointer offset of None selects the record itself. Otherwise follow the pointer at that offset.
TAG_RECORD = ("g_tag_instances", False, TAG_ENTRY_SIZE, TAG_DEFINITION)
WATCH_RECORDS = {"@": (OBJECT_HEADERS, True, HEADER_SIZE, HEADER_DATA),
                 "#": (OBJECT_HEADERS, True, HEADER_SIZE, None),
                 "%": ("g_device_groups", True, DEVICE_GROUP_SIZE, None),
                 "!": TAG_RECORD}
# the kinds of value; "unit" is an object's handle, and its value that object's center
WATCH_KINDS = {"u8": "<B", "u16": "<H", "u32": "<I", "i32": "<i", "u64": "<Q", "i16": "<h", "f32": "<f", "f32x2": "<2f",
               "f32x3": "<3f", "f32x4": "<4f", "unit": "<i"}
WATCH_EVERY = 1.0               # seconds between two reads (--watch-every)
# names for groups of specs: the render camera's point and forward vector, the first player's unit, and the count of the
# game's sound work calls, when port/link.py can add the counter to the Windows image
WATCH_ALIASES = {"camera": ("g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3"),
                 "player": ("g_player_records->0x44->0x2c:unit",), "sound-work": ("port_link_work_calls:u32",)}
# the globals read with no watch that asks for them: the record steps' tables, the look stick's settings and the objects the
# level's scripts name. A map that lacks one is no fault
NAMED_OBJECTS, NAMED_MOST = "g_object_indices_by_name", 0x280
OWN_NAMES = tuple(sorted(set(w[0] for w in WATCH_RECORDS.values()))) + (
    NAMED_OBJECTS, "g_globals_tag", "g_input_gamepad_globals", "g_player_control_globals")
# Offsets in s_record_pool (include/base/data_array.h). No slot at or above the high-water index is in use.
POOL_MAXIMUM, POOL_HIGH_WATER, POOL_DATA = 0x20, 0x38, 0x44
OBJECT_UNIT_TYPES = (0, 1)      # a biped and a vehicle
OBJECT_MOST = 4096


def record_offset(layout, handle):
    """Use the low 16 bits of HANDLE to locate the record or its data pointer within the table."""
    _, _, size, pointer = layout
    return size * (handle & 0xffff) + (pointer or 0)


def told_fault(e):
    """Describe the caught Python exception E: its type, its message, and the function and line that raised it."""
    at = e.__traceback__
    while at is not None and at.tb_next is not None:
        at = at.tb_next
    return "%s: %s%s" % (type(e).__name__, e, "" if at is None else " (%s, line %d)" % (
        at.tb_frame.f_code.co_name, at.tb_lineno))


def short16(value):
    """A script global's value as a watch reads it (32 bits): its low 16 bits, signed; None for no read."""
    return None if value is None else (int(value) + 0x8000 & 0xffff) - 0x8000


def watch_specs(specs):
    """Expand aliases and return (parsed specs, rejected inputs).
    Each parsed spec is (text, global, [(step, offset)], kind). The default kind is u32."""
    got, bad = [], []
    for raw in specs:
        text = raw.strip()
        for spec in WATCH_ALIASES.get(text, (text,)):
            match = WATCH_SPEC_RE.match(spec)
            if not match:
                bad.append(raw)
                continue
            name, path, kind = match.groups(default="u32")
            if kind not in WATCH_KINDS:
                bad.append(raw)
                continue
            steps = [(operator, int(offset, 16 if offset.startswith("0x") else 10))
                     for operator, offset in WATCH_STEP_RE.findall(path)]
            got.append((spec, name, steps, kind))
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
            # The process name can contain spaces and closing parentheses.
            _state, _parent, _group, session_id = stat[stat.rindex(")") + 2:].split()[:4]
            if int(session_id) == session:
                got.append(int(entry))
        except (OSError, ValueError):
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


def read_exact(mem, address, size):
    """Read SIZE bytes at ADDRESS from open process memory, or return None for a failed or short read."""
    try:
        mem.seek(address)
        got = mem.read(size)
        return got if len(got) == size else None
    except (OSError, ValueError, OverflowError):
        return None


class Watcher:
    """Read the game's memory on demand and sample SPECS at intervals of EVERY seconds."""

    def __init__(self, image, map_file, specs, every=WATCH_EVERY):
        self.image, self.every = image, every
        self.specs, self.bad = watch_specs(specs)
        rows = read_map(map_file)[0]
        wanted = set(name for _, name, _, _ in self.specs)
        wanted.update(WATCH_RECORDS[step][0] for _, _, steps, _ in self.specs for step, _ in steps if step in WATCH_RECORDS)
        wanted.update(OBJECT_HEADERS for _, _, _, kind in self.specs if kind == "unit")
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
        """Find the session's process that holds the image, with its PE header at the expected offset from the base.
        Return True and set pid, base and mem for the reads, or return False."""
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
        """Read every spec into samples once EVERY seconds have passed since the last time.
        While the image's process is not found, count the read in unread instead."""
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
        """Report whether the process was found, its loaded image base and the globals' map addresses."""
        return {"pid found": self.pid is not None, "image base": None if self.base is None else "0x%x" % self.base,
                "addresses": dict((n, None if a is None else "0x%x" % a) for n, a in self.addresses.items())}

    # ---- the reads

    _read = staticmethod(read_exact)  # Tests can supply a reader for simulated objects.

    def read_at(self, address, size):
        """SIZE bytes of the process at ADDRESS, or None."""
        return self._read(self.mem, address, size) if self.mem is not None and address else None

    def pointer(self, address):
        """The address held at ADDRESS; 0 for none."""
        raw = self._read(self.mem, address, 4)
        return struct.unpack("<I", raw)[0] if raw else 0

    def chase(self, name, *offsets):
        """Return the address reached by following a chain of pointers from global NAME.
        Add each offset after following its pointer. Return None if the global is missing, the game's memory
        is unavailable or a pointer is null or unreadable."""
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
        layout = WATCH_RECORDS[step]
        table, pool, _, pointer = layout
        if handle is None or handle == -1:
            return None
        offset = record_offset(layout, handle)
        at = self.chase(table, POOL_DATA, offset) if pool else self.chase(table, offset)
        return at if at is None or pointer is None else self.pointer(at) or None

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
            return self.unit_center(got[0])
        return got[0] if len(got) == 1 else list(got)

    # ---- the objects

    def object_address(self, handle):
        """Return the address of the object in the handle's slot, or None.
        The low 16 bits select the slot. The high 16 bits are its salt, which distinguishes uses of
        the same slot. This lookup ignores the salt, so an old handle can give a different object."""
        return self.record("@", handle)

    def unit_center(self, handle):
        """The center of the object of a handle, or None."""
        obj = self.object_address(handle)
        raw = self._read(self.mem, obj + UNIT_CENTER, 12) if obj else None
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
        """Return (index, type, address) for matching objects in the first MOST slots, or [] on a failed read."""
        pool = self.chase(OBJECT_HEADERS, 0)
        head = self._read(self.mem, pool, POOL_DATA + 4) if pool else None
        if head is None:
            return []
        capacity, high_water, data = (struct.unpack_from(form, head, at)[0] for form, at in (
            ("<i", POOL_MAXIMUM), ("<i", POOL_HIGH_WATER), ("<I", POOL_DATA)))
        n = max(0, min(capacity, high_water, most))
        rows = self._read(self.mem, data, HEADER_SIZE * n) if n and data else None
        got = []
        for i in range(n if rows else 0):
            ident, _, kind, _, obj = struct.unpack_from(HEADER_FORMAT, rows, HEADER_SIZE * i)
            if ident and obj and kind in types:
                got.append((i, kind, obj))
        return got
