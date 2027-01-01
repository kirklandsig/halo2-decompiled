"""port/winplay/faults.py: where a run stopped, from its exit status and what the start-up wrote.

With a time limit the port's Windows start-up (port/runtime/windows/start.c) says when it calls the game's main and when
time runs out. It reports a crash with the exception and addresses. Places names them by the image's map, and ImageCode
checks the possible callers against the image's own code."""

import bisect
import os
import re
import shutil
import struct
import subprocess
import time

from winplay.image import IMAGE_BASE, pe_signature_offset, read_map
from winplay.paths import source_tree

STARTED_TEXT = "port windows: start-up done; calling main"
TIME_STATUS, CRASH_STATUS = 5, 3    # the exit statuses of the time limit and of a crash
TIME_RE = re.compile(r"port windows: still running after (\d+) s")
CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]+) at 0x([0-9a-f]+) \(image base "
                      r"0x([0-9a-f]+)\)(?:; (reading|writing|running) 0x([0-9a-f]+))?(?:; stack: ([0-9a-fx ]+))?")
# a stand-in of the link's own (an image built with stand-ins)
MISSING_RE = re.compile(r"port link: missing ([\w-]+): (.*) \[(.*)\]\nport link: called from "
                        r"0x([0-9a-f]{8}) \(image base 0x([0-9a-f]{8})\)")
STOP_WORDS = ("port windows: crash: exception ", "port link: missing ")     # how the two begin
EXCEPTIONS = {"c0000005": "an access violation", "c000001d": "an illegal instruction",
              "c0000094": "an integer division by zero", "c00000fd": "a stack overflow",
              "c0000096": "a privileged instruction", "80000003": "a breakpoint",
              "c000008e": "a floating-point division by zero", "c0000090": "a floating-point fault",
              "c000013a": "the console's interrupt"}
IMAGE_MOST = 0x4000000          # exclusive limit on offsets treated as part of the image in a crash line
FUNCTION_MOST = 0x100000        # exclusive limit on offsets attributed to the preceding map symbol
# Byte offsets from the PE signature and from the optional header, respectively.
PE_SECTION_COUNT, PE_OPTIONAL_SIZE, PE_OPTIONAL_HEADER = 6, 20, 24
PE_IMAGE_BASE, PE_IMAGE_SIZE = 28, 56
# A section's virtual size, address, file size and file offset are four consecutive 32-bit fields.
SECTION_SIZE, SECTION_VIRTUAL_SIZE, SECTION_FLAGS = 40, 8, 36
CODE_FLAGS = 0x20000020         # a section of the image that holds code
DIRECT_CALL, DIRECT_CALL_BYTES = 0xe8, 5
# For x86 opcode FF, bits 3 to 5 of the ModR/M byte select the operation.
INDIRECT_OPCODE, MODRM_OPERATION_MASK, INDIRECT_CALL = 0xff, 0x38, 2 << 3
CALL_LENGTHS = (2, 3, 4, 6, 7)  # the bytes of an indirect call
CALL_BYTES_MAX = max(DIRECT_CALL_BYTES, *CALL_LENGTHS)


class ErrorReader:
    """The run's standard error file, read as it grows: its lines [(time, text)], and when the call to main was seen."""

    def __init__(self, path):
        self.path, self.position, self.partial = path, 0, b""
        self.started, self.lines = None, []

    def poll(self):
        try:
            with open(self.path, "rb") as f:
                f.seek(self.position)
                data = f.read()
        except OSError:
            return
        self.position += len(data)
        now, parts = time.time(), (self.partial + data).split(b"\n")
        self.partial = parts.pop()
        for raw in parts:
            text = raw.decode("utf-8", "replace").rstrip("\r")
            if self.started is None and STARTED_TEXT in text:
                self.started = now
            self.lines.append((now, text))


def stop_lines(texts):
    """Those lines of a program that say that it crashed or stopped at a missing function."""
    return [text for text in texts if any(words in text for words in STOP_WORDS)]


def plain_names(names, tool="llvm-undname"):
    """Map decorated names to readable names. Use the compiler tool for C++ names when available.
    For C names starting with a single underscore, drop it and any suffix beginning with @."""
    got = dict((n, n[1:].split("@")[0]) for n in names if n.startswith("_") and not n.startswith("__"))
    decorated = [n for n in names if n.startswith("?")]
    exe = next(filter(None, map(shutil.which, [tool] + ["%s-%d" % (tool, v) for v in range(22, 13, -1)])), None)
    if not decorated or not exe:
        return got
    try:
        out = subprocess.run([exe] + decorated, capture_output=True, text=True, timeout=120).stdout
    except (OSError, subprocess.SubprocessError):
        return got
    lines = [line.strip() for line in out.splitlines() if line.strip()]
    for name, reading in zip(lines, lines[1:]):         # (each name, then its reading on the next line)
        if name in decorated and not reading.startswith("error"):
            got[name] = re.sub(r"\b(public|private|protected): |\b__(cdecl|fastcall|stdcall|thiscall) |\bvirtual |\bstatic ", "",
                               reading)
    return got


def source_of(owner, game_files):
    """The game source file an object of the map is named for, or the object's own name. game_files: {name: path}"""
    base = os.path.basename(owner.replace("\\", "/")).split(":")[-1]
    stem = re.sub(r"\.(obj|o)$", "", base)
    return game_files.get(stem + ".cpp", base)


class Places:
    """Name image addresses by the preceding map symbol, offset and source file or object name."""

    def __init__(self, map_file):
        self.rows, self.owner = read_map(map_file)
        self.keys = [a for a, _ in self.rows]
        self.plain, self.game_files = {}, source_tree.by_name()

    def raw(self, address):
        """(the decorated name, the offset from it), or None."""
        i = bisect.bisect_right(self.keys, address) - 1
        if i < 0 or address - self.keys[i] >= FUNCTION_MOST:
            return None
        return self.rows[i][1], address - self.keys[i]

    def learn(self, addresses):
        """Look up readable names for these addresses in one batch and save them for where()."""
        names = set(r[0] for r in map(self.raw, addresses) if r)
        self.plain.update(plain_names(sorted(names - set(self.plain))))

    def where(self, address):
        found = self.raw(address)
        if not found:
            return {"text": "0x%08x (outside the image's names)" % address}
        name, offset = found
        source, shown = source_of(self.owner.get(name, ""), self.game_files), self.plain.get(name, name)
        return {"text": "%s+0x%x (%s)" % (shown, offset, source), "function": shown, "offset": "0x%x" % offset, "source": source}


class ImageCode:
    """The image file's own bytes by address."""

    def __init__(self, image):
        self.sections, self.data, self.base = [], b"", IMAGE_BASE   # (RVA, readable bytes, file offset, memory size, code?)
        try:
            with open(image, "rb") as f:
                data = f.read()
            pe = pe_signature_offset(data)
            if pe is None:
                return
            count, = struct.unpack_from("<H", data, pe + PE_SECTION_COUNT)
            optional_size, = struct.unpack_from("<H", data, pe + PE_OPTIONAL_SIZE)
            optional = pe + PE_OPTIONAL_HEADER
            self.base, = struct.unpack_from("<I", data, optional + PE_IMAGE_BASE)
            for i in range(count):
                section = optional + optional_size + SECTION_SIZE * i
                size, start, filed, at = struct.unpack_from("<IIII", data, section + SECTION_VIRTUAL_SIZE)
                flags, = struct.unpack_from("<I", data, section + SECTION_FLAGS)
                self.sections.append((start, min(size or filed, filed), at, max(size, filed), bool(flags & CODE_FLAGS)))
            self.data = data
        except (OSError, struct.error):
            self.sections = []

    def before(self, address, count=CALL_BYTES_MAX):
        """The code before ADDRESS."""
        at = address - self.base
        for start, size, place, _, code in self.sections:
            if code and start + count <= at <= start + size:
                return self.data[place + at - start - count:place + at - start]
        return b""

    def after_call(self, address):
        """Return True if the bytes before ADDRESS could end in a call instruction.
        The test checks opcode patterns without decoding the whole instruction.
        Return False for a noncode section or when no pattern matches. Return None if there are too few code bytes."""
        at = address - self.base
        if any(start <= at < start + memory and not code for start, _, _, memory, code in self.sections):
            return False
        code = self.before(address)
        if len(code) < CALL_BYTES_MAX:
            return None
        if code[-DIRECT_CALL_BYTES] == DIRECT_CALL:
            return True
        return any(code[-n] == INDIRECT_OPCODE and (code[1 - n] & MODRM_OPERATION_MASK) == INDIRECT_CALL
                   for n in CALL_LENGTHS)


def caller_address(return_address):
    """Return the call's last byte address so a return at a function boundary still names the caller."""
    return return_address - 1


def crash_stop(crash, places, code):
    """Return the crash details, fault location and possible callers from the line matched by CRASH.
    Keep a possible return address unless the image's code rules it out."""
    exception, at, image_base, access, touched, stack = crash.groups()
    base = int(image_base, 16)
    offset = int(at, 16) - base
    words = (int(word, 16) for word in (stack or "").split())
    own = [word - base + IMAGE_BASE for word in words if 0 <= word - base < IMAGE_MOST]
    callers = [caller_address(a) for a in own if code is None or code.after_call(a) is not False]
    in_image = 0 <= offset < IMAGE_MOST
    places.learn(([offset + IMAGE_BASE] if in_image else []) + callers)
    return {"kind": "crash", "exception": "0x" + exception, "what": EXCEPTIONS.get(exception, "exception 0x" + exception),
            "at": places.where(offset + IMAGE_BASE) if in_image else
            {"text": "0x%s, outside the image (a system library's code)" % at},
            "access": "%s 0x%s" % (access, touched) if access else "",
            "stack": [places.where(a) for a in callers], "stack words": len(own),
            "not after a call": len(own) - len(callers)}


def find_stop(status, outs, errs, places, seconds, harness_stop=None, code=None, record=None):
    """Return the reason the run stopped and its exit status.
    Check for a crash, a missing function, a stop requested by the harness and the time limit, in that order.
    Otherwise report the exit itself. HARNESS_STOP gives the harness's reason for stopping the run.
    Include the host's fault record from fault_record.py if RECORD is supplied."""
    both = outs + "\n" + errs
    stop = {"status": status, "started": STARTED_TEXT in both}
    crash, missing = CRASH_RE.search(both), MISSING_RE.search(both)
    if crash:
        stop.update(crash_stop(crash, places, code))
    elif missing:
        group, name, _, called_from, base = missing.groups()
        caller = caller_address(int(called_from, 16) - int(base, 16) + IMAGE_BASE)
        places.learn([caller])
        stop.update({"kind": "missing", "missing": name, "group": group, "called from": places.where(caller)})
    elif harness_stop:
        stop.update({"kind": "stopped by the harness", "why": harness_stop})
    elif status == TIME_STATUS or TIME_RE.search(both):
        stop.update({"kind": "time limit", "seconds": seconds})
    else:
        stop["kind"] = "exit"
        if isinstance(status, int) and status < 0:
            stop["by signal"] = -status         # (a signal that ended the process without a crash line)
    if record:
        stop["host record"] = record
    return stop
