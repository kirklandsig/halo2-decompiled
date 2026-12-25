#!/usr/bin/env python3
"""port/speed/run.py: where a whole-game run of the port spends its time.

Runs the game through the play harness (port/play/run.py, its title or
campaign gamepad script, the Vulkan backend or the software pixel stage)
with a sampling profiler loaded into the run's image from outside
(port/speed/host/sampler.c, built here as a 32-bit shared object and
given to the run through LD_PRELOAD; this machine's perf needs root), then
writes a table under build/speed/NAME/: the frames a second at each
screen (the time between two gamepad presses, named by the press's
comment), and the share of the processor time in each stage and function,
by thread.

    python3 port/speed/run.py --script title --seconds 90 --name title-vk
    python3 port/speed/run.py --script campaign --seconds 300 --graphics software --name camp-sw
    python3 port/speed/run.py --analyse NAME        # the tables again from a kept run
    python3 port/speed/run.py --script title --dry-run

The data folder (HALO2_PORT_DRIVE_D or --data) is only read, as port/play
reads it; port/play deletes the run's scratch drives. Nothing here names a
map file. Python 3, standard library only; clang, nm and addr2line from
the host.
"""

import argparse
import bisect
import collections
import json
import os
import re
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SAMPLER_SOURCE = os.path.join(HERE, "host", "sampler.c")
QUIET_SOURCE = os.path.join(HERE, "host", "quiet_card.c")
PLAY = os.path.join(ROOT, "port", "play", "run.py")
OUT = os.path.join(ROOT, "build", "speed")

MAGIC = 0x31505053
HEADER_WORDS = 16
SAMPLE = struct.Struct("<4I")

# the sampler is built for the 32-bit host; a 64-bit stand-in with no code
# sits in the 64-bit library folder, so LD_PRELOAD with the loader's $LIB
# token loads the sampler in the 32-bit run image and nothing in the 64-bit
# programs a run starts (Python, the compilers)
LIB_32 = os.path.join("lib", "i386-linux-gnu")
LIB_64 = os.path.join("lib", "x86_64-linux-gnu")
SAMPLER_CC = ["clang", "--target=i686-linux-gnu", "-shared", "-fPIC", "-O2", "-std=c99", "-Wall", "-Wextra"]
EMPTY_CC = ["clang", "-shared", "-fPIC", "-x", "c"]
QUIET_CC = ["clang", "--target=i686-linux-gnu", "-shared", "-fPIC", "-O2", "-std=gnu99", "-Wall", "-Wextra",
            "-I" + os.path.join(ROOT, "port", "platform")]
# the same for the Windows program: every function a standard-call one unless it says otherwise, and the calls it
# makes, by the library they come from
QUIET_WINDOWS_CC = ["clang", "--target=i686-pc-windows-msvc", "-mrtd", "-ffreestanding", "-O2", "-std=gnu99", "-Wall",
                    "-Wextra", "-c"]
QUIET_WINDOWS_CALLS = {
    "kernel32": ["VirtualAlloc@16", "VirtualFree@12"],
    "msvcrt": ["_snprintf", "calloc", "fclose", "fopen", "fprintf", "free", "getenv", "memcpy", "memset", "strcmp",
               "strcpy", "strtoul"]}

# the stages, by the source file a function of the run's image comes from
# (addr2line on the image's debug lines) or the shared library the code
# address is in. The software drawing's three have a line for each file
DRAWING_STAGES = [
    ("software pixel stage", "pixel.c plan.c plan.h combiners.c kept.c texels.c lod.h lanes.h halves.h neon.h"),
    ("software raster stage", "triangles.c planes.c raster.c stages.h"),
    ("software drawing's queue", "queue.c queue.h bands.c meets.c threads.c census.c"),
]
FILE_STAGES = [("port/graphics/graphics_" + name, "%s (graphics_%s)" % (stage, name))
               for stage, names in DRAWING_STAGES for name in names.split()] + [
    # (each a part of the file that takes it in)
    ("port/graphics/graphics_pixel_lanes.h", "software pixel stage (graphics_plan.c)"),
    ("port/graphics/graphics_raster_lanes.h", "software raster stage (graphics_raster.c)"),
    ("port/graphics/graphics_shader_", "shader words (graphics_shader_*.c)"),
    ("port/graphics/graphics_program.c", "vertex stage (graphics_program.c)"),
    ("port/graphics/graphics_vulkan.c", "Vulkan backend (graphics_vulkan.c)"),
    ("port/graphics/", "graphics device, other files"),
    ("port/sound/", "sound (port/sound)"),
    ("port/runtime/", "runtime (port/runtime)"),
    ("port/library/", "library (port/library)"),
    ("port/online/", "online (port/online)"),
    ("port/link/", "link's files (port/link)"),
    ("port/", "port, other folders"),
    ("src/", "game code (src)"),
    ("include/", "game code (include)"),
]
LIBRARY_STAGES = [
    (re.compile(r"libvulkan_lvp|lvp_icd|libgallium"), "host Vulkan device (llvmpipe)"),
    (re.compile(r"libLLVM"), "host device's shader compiler (LLVM)"),
    (re.compile(r"libvulkan\.so"), "Vulkan loader"),
    (re.compile(r"libm[.-]"), "host maths library"),
    (re.compile(r"libc[.-]|libpthread|ld-linux"), "host C library"),
    (re.compile(r"libstdc\+\+|libgcc"), "host C++ library"),
    (re.compile(r"sampler\.so"), "the sampler itself"),
]
JIT = "host device's compiled shaders (anonymous code)"
SYSTEM = "system calls (the host's kernel entry)"
# the software pixel stage's own machine code (graphics_combiners.c
# writes each draw's combiners into one mapping it names so), apart from
# the host device's compiled shaders, the other anonymous code
CODE_MAP = "[anon:port pixel code]"
CODE = "software pixel stage's machine code (graphics_combiners.c's programs)"
# and the vertex stage's (graphics_program.c's), named the same way
VERTEX_MAP = "[anon:port vertex code]"
VERTEX = "vertex stage's machine code (graphics_program.c's programs)"


# ---------------------------------------------------------------- the sampler

def build_sampler(out_dir, cc=None, empty_cc=None):
    """Build the sampler (32-bit) and the empty 64-bit stand-in under
    OUT_DIR/lib/...; returns the LD_PRELOAD value (with $LIB)."""
    lib32 = os.path.join(out_dir, LIB_32)
    lib64 = os.path.join(out_dir, LIB_64)
    os.makedirs(lib32, exist_ok=True)
    os.makedirs(lib64, exist_ok=True)
    so32 = os.path.join(lib32, "sampler.so")
    so64 = os.path.join(lib64, "sampler.so")
    p = subprocess.run((cc or SAMPLER_CC) + ["-o", so32, SAMPLER_SOURCE, "-lpthread", "-ldl", "-lrt"],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    if p.returncode != 0:
        raise SystemExit("speed: the sampler did not build:\n" + p.stdout)
    p = subprocess.run((empty_cc or EMPTY_CC) + ["-o", so64, "-"], input="/* empty */\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    if p.returncode != 0:
        raise SystemExit("speed: the 64-bit stand-in did not build:\n" + p.stdout)
    return os.path.join(os.path.abspath(out_dir), "$LIB", "sampler.so")


def llvm_tool(name):
    """One of LLVM's tools by its plain name, or as Debian names it, with the
    release behind it."""
    for n in (name, name + "-18", name + "-19", name + "-20"):
        if shutil.which(n):
            return n
    return name


def build_quiet_card(out_dir, windows=False):
    """Build host/quiet_card.c, a graphics card that takes no time and
    draws nothing, as OUT_DIR/quiet/libvulkan.so.1 (the name the Vulkan
    path loads); returns its folder, the first of the run's library path.
    For the Windows program: OUT_DIR/vulkan-1.dll, to stand beside the
    program, where the system looks first; returns OUT_DIR."""
    folder = os.path.abspath(out_dir) if windows else os.path.join(os.path.abspath(out_dir), "quiet")
    os.makedirs(folder, exist_ok=True)
    commands = [QUIET_CC + ["-o", os.path.join(folder, "libvulkan.so.1"), QUIET_SOURCE]]
    if windows:
        work = os.path.join(folder, "quiet")
        os.makedirs(work, exist_ok=True)
        commands = []
        for library, names in sorted(QUIET_WINDOWS_CALLS.items()):
            with open(os.path.join(work, library + ".def"), "w") as f:
                f.write("LIBRARY %s.dll\nEXPORTS\n%s\n" % (library, "\n".join(names)))
            commands.append([llvm_tool("llvm-dlltool"), "-m", "i386", "-k", "-d", os.path.join(work, library + ".def"),
                             "-l", os.path.join(work, library + ".lib")])
        commands += [QUIET_WINDOWS_CC + ["-o", os.path.join(work, "card.obj"), QUIET_SOURCE],
                     [llvm_tool("lld-link"), "/NOLOGO", "/MACHINE:X86", "/DLL", "/ENTRY:DllMain@12", "/NODEFAULTLIB", "/SAFESEH:NO",
                      "/OUT:" + os.path.join(folder, "vulkan-1.dll"), "/IMPLIB:" + os.path.join(work, "card.lib"),
                      os.path.join(work, "card.obj")] +
                     [os.path.join(work, library + ".lib") for library in sorted(QUIET_WINDOWS_CALLS)]]
    for command in commands:
        if "lld-link" in command[0]:
            # each of its calls under its plain name, as a loader's are (the object has _NAME@BYTES)
            names = subprocess.run([llvm_tool("llvm-nm"), "--defined-only", os.path.join(work, "card.obj")], stdout=subprocess.PIPE,
                                   universal_newlines=True).stdout
            command = command + ["/EXPORT:%s=%s" % (m.group(1), m.group(0))
                                 for m in re.finditer(r"_(vk\w+)@\d+", names)]
        p = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        if p.returncode != 0:
            raise SystemExit("speed: the quiet card did not build:\n" + p.stdout)
    return folder


def read_samples(path):
    """The sampler's file: (header dict, list of (ms, thread, address))."""
    with open(path, "rb") as f:
        head = f.read(HEADER_WORDS * 4)
        if len(head) < HEADER_WORDS * 4:
            raise ValueError("short header")
        words = struct.unpack("<%dI" % HEADER_WORDS, head)
        if words[0] != MAGIC:
            raise ValueError("not a sampler file")
        body = f.read()
    body = body[:len(body) - len(body) % SAMPLE.size]
    samples = [(ms, thread, address) for ms, thread, address, _ in SAMPLE.iter_unpack(body)
               if thread or address]
    header = {"interval_us": words[1], "taken": words[2], "dropped": words[3], "ring": words[4],
              "pid": words[5], "start": words[6] + words[7] / 1000.0}
    return header, samples


def read_maps(path):
    """The executable lines of the run's /proc map: [(start, end, offset, path)]."""
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, errors="replace") as f:
        for line in f:
            parts = line.split(None, 5)
            if len(parts) < 5 or "x" not in parts[1]:
                continue
            start, end = (int(x, 16) for x in parts[0].split("-"))
            rows.append((start, end, int(parts[2], 16), parts[5].strip() if len(parts) > 5 else ""))
    rows.sort()
    return rows


def read_threads(path):
    """The sampler's thread rows: {thread: {"name", "rows"}}, each row
    (milliseconds, processor ticks (user + system), milliseconds waited for
    a processor or None: the sixth column, -1 where the host keeps no
    count and missing where the sampler wrote none)."""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, errors="replace") as f:
        next(f, None)
        for line in f:
            parts = line.rstrip("\n").split("\t")
            if len(parts) < 5:
                continue
            try:
                ms, tid, user, system = int(parts[0]), int(parts[1]), int(parts[2]), int(parts[3])
            except ValueError:
                continue
            waited = None
            if len(parts) > 5:
                try:
                    waited = int(parts[5])
                except ValueError:
                    waited = None
                if waited is not None and waited < 0:
                    waited = None
            t = out.setdefault(tid, {"name": parts[4], "rows": []})
            t["name"] = parts[4]
            t["rows"].append((ms, user + system, waited))
    return out


# ---------------------------------------------------------------- names

def elf_type(path):
    try:
        with open(path, "rb") as f:
            head = f.read(18)
    except OSError:
        return None
    if head[:4] != b"\x7fELF":
        return None
    return struct.unpack_from("<H", head, 16)[0]


def with_lines(path):
    """The file that has a program's source lines: the one the link puts
    beside it (NAME.debug), as the program itself keeps only its functions'
    names; or the program."""
    return path + ".debug" if os.path.exists(path + ".debug") else path


def keep_program(source, image):
    """A program copied to IMAGE, with the file of its source lines."""
    if os.path.abspath(source) != os.path.abspath(image):
        shutil.copyfile(source, image)
        if os.path.exists(source + ".debug"):
            shutil.copyfile(source + ".debug", image + ".debug")
    os.chmod(image, 0o755)


class Symbols:
    """A file's functions by address (nm), named and placed in a source file
    (addr2line) on demand."""

    def __init__(self, path, dynamic=False):
        self.path = path
        self.addresses, self.names, self.ends = [], [], []
        args = ["nm", "-n", "-S", "--defined-only"] + (["-D"] if dynamic else []) + [path]
        p = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
        for line in p.stdout.splitlines():
            parts = line.split()
            size = 0
            if len(parts) >= 4 and re.match(r"^[0-9a-f]+$", parts[1]):
                size = int(parts.pop(1), 16)
            if len(parts) >= 3 and parts[1] in "tTwWiI":
                try:
                    a = int(parts[0], 16)
                except ValueError:
                    continue
                self.addresses.append(a)
                self.names.append(parts[2])
                self.ends.append(a + size if dynamic and size else None)
        self.files = {}

    def function(self, address):
        """The function an address lies in, (its start, its name). A library
        names only what others may call: an address past the end of the
        function before it is said to have no name there (the C library's
        copies and fills are such), not given that one's."""
        i = bisect.bisect_right(self.addresses, address) - 1
        if i < 0:
            return None, None
        if self.ends[i] is not None and address >= self.ends[i]:
            return self.addresses[i], "(no name in %s)" % os.path.basename(self.path)
        return self.addresses[i], self.names[i]

    def place(self, starts):
        """addr2line's source file for each function start."""
        todo = [a for a in starts if a not in self.files]
        if not todo:
            return
        p = subprocess.run(["addr2line", "-e", with_lines(self.path)], input="".join("0x%x\n" % a for a in todo),
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
        lines = p.stdout.splitlines()
        for a, line in zip(todo, lines):
            self.files[a] = line.rsplit(":", 1)[0]
        for a in todo:
            self.files.setdefault(a, "??")


def demangle(names):
    mangled = sorted(set(n for n in names if n.startswith("_Z")))
    out = dict((n, n) for n in names)
    if mangled:
        try:
            p = subprocess.run(["c++filt"], input="\n".join(mangled) + "\n", stdout=subprocess.PIPE,
                               stderr=subprocess.DEVNULL, universal_newlines=True)
            for n, d in zip(mangled, p.stdout.splitlines()):
                out[n] = d
        except OSError:
            pass
    return out


def stage_of_file(source):
    """The stage of a source file (addr2line's path): the port's folders
    anywhere in the path (a scratch copy of the tree keeps them), the game's
    src/ and include/ only in this tree or as a relative path."""
    s = source.replace("\\", "/")
    if s.startswith(ROOT + "/"):
        s = s[len(ROOT) + 1:]
    for key, stage in FILE_STAGES:
        if s.startswith(key) or (key.startswith("port/") and "/" + key in s):
            return stage
    return None


def stage_of_library(path):
    base = os.path.basename(path)
    for pattern, stage in LIBRARY_STAGES:
        if pattern.search(base):
            return stage
    return "host library %s" % base if base else JIT


class Namer:
    """Names a code address: (stage, function, file) from the run's map, the
    image's symbols and debug lines, and the shared libraries' symbols."""

    def __init__(self, maps, image=None):
        if image:
            # the run's image by its copy beside the samples (the tag's own
            # may have been built again since)
            maps = [(a, b, o, image if os.path.basename(p) == os.path.basename(image) else p)
                    for a, b, o, p in maps]
        self.maps = maps
        self.starts = [m[0] for m in maps]
        self.image = os.path.realpath(image) if image else None
        self.symbols = {}
        self.bases = {}
        for start, end, offset, path in maps:
            if path and path not in self.bases:
                self.bases[path] = start - offset
        self.cache = {}

    def _symbols(self, path):
        if path not in self.symbols:
            dynamic = not (self.image and os.path.realpath(path) == self.image)
            s = Symbols(path) if not dynamic else Symbols(path, dynamic=False)
            if dynamic and not s.addresses:
                s = Symbols(path, dynamic=True)
            self.symbols[path] = s
        return self.symbols[path]

    def mapping(self, address):
        i = bisect.bisect_right(self.starts, address) - 1
        if i >= 0 and address < self.maps[i][1]:
            return self.maps[i]
        return None

    def name_all(self, addresses):
        """{address: (stage, function, file)} for every address given."""
        by_file = collections.defaultdict(list)
        out = {}
        for a in set(addresses):
            m = self.mapping(a)
            if m is None:
                if self.image and not self.maps:
                    by_file[self.image].append((a, a))
                else:
                    out[a] = ("unknown code", "?", "")
                continue
            path = m[3]
            if path == "[vdso]":
                out[a] = (SYSTEM, path, "")
                continue
            if path == CODE_MAP:
                out[a] = (CODE, "the combiners' machine code", "")
                continue
            if path == VERTEX_MAP:
                out[a] = (VERTEX, "the vertex programs' machine code", "")
                continue
            if not path or path.startswith("["):
                out[a] = (JIT, path or "(anonymous)", "")
                continue
            if elf_type(path) == 2:      # an executable: absolute addresses
                by_file[path].append((a, a))
            else:
                by_file[path].append((a, a - self.bases.get(path, m[0] - m[2])))
        for path, pairs in by_file.items():
            syms = self._symbols(path)
            is_image = self.image and os.path.realpath(path) == self.image
            found = {}
            for a, local in pairs:
                start, name = syms.function(local)
                found[a] = (start, name)
            if is_image:
                syms.place(set(s for s, n in found.values() if s is not None))
            for a, (start, name) in found.items():
                if name is None:
                    out[a] = (stage_of_library(path) if not is_image else "image, no symbol", "?", "")
                    continue
                if is_image:
                    source = syms.files.get(start, "??")
                    stage = stage_of_file(source) or ("image, no source line" if source.startswith("??")
                                                      else "image, other source")
                    rel = source.replace(ROOT + os.sep, "")
                    out[a] = (stage, name, rel)
                else:
                    out[a] = (stage_of_library(path), name, os.path.basename(path))
        return out


# ---------------------------------------------------------------- the run's own files

def read_tsv(path):
    if not os.path.exists(path):
        return []
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    if not lines:
        return []
    head = lines[0].split("\t")
    return [dict(zip(head, line.split("\t"))) for line in lines[1:] if line]


def frames_at(progress):
    """[(seconds, frames, draws, triangles)] from link.py's progress.tsv rows
    (the triangles from an image run's rows, else 0)."""
    out = []
    for r in progress:
        try:
            s = float(r.get("seconds", ""))
        except ValueError:
            continue
        fk = next((k for k in r if k.startswith("frames")), None)
        dk = next((k for k in r if k.startswith("draw")), None)
        tk = next((k for k in r if k.startswith("triangles")), None)
        try:
            out.append((s, int(r[fk] or 0) if fk else 0, int(r[dk] or 0) if dk else 0,
                        int(r[tk] or 0) if tk else 0))
        except ValueError:
            continue
    out.sort()
    return out


def value_at(series, second, column):
    """A column of the progress series at SECOND (the last row at or before it)."""
    if not series:
        return 0
    i = bisect.bisect_right([r[0] for r in series], second) - 1
    return series[max(i, 0)][column] if i >= 0 else 0


# a press as the runtime's gamepad script says it: the second, the line, the button
PAD_MADE_RE = re.compile(r"^port runtime: gamepad script: ([\d.]+) s \(line (\d+)(?:,[^)]*)?\): (?:pad \d: )?(\S+) (?:down|tap)\b")


def screens(pad, end, skip=0.0):
    """The run's windows between gamepad presses: [(label, start, end)].
    A window ends at a press and is named by the press's comment (the
    screen the press is meant for); the window after the last press runs
    to the end."""
    out = []
    previous = skip
    presses = [p for p in pad if p.get("run second") is not None and
               re.search(r"(^|\s)(down|press|tap)(\s|$)", p.get("what", ""))]
    presses.sort(key=lambda p: p["run second"])
    for i, p in enumerate(presses):
        t = float(p["run second"])
        if t > previous:
            label = (p.get("note") or p.get("what") or "press %d" % (i + 1)).split(":")[0].strip()
            out.append(("%s (to press %d)" % (label, i + 1), previous, t))
            previous = t
    if end > previous:
        out.append(("after the last press" if presses else "the whole run", previous, end))
    return out


# ---------------------------------------------------------------- the tables

def share(n, total):
    return "%.1f%%" % (100.0 * n / total) if total else "-"


def run_log(run_dir):
    """the lines a run's program printed"""
    for name in ("run.out", "run.txt"):
        path = os.path.join(run_dir, name)
        if os.path.exists(path):
            with open(path, errors="replace") as f:
                yield from f


# a check of the drawing (a setting's value "check"): its name, then what it counted so far or, where something differs, what
CHECK_LINE = re.compile(r"(?:graphics: )?((?:raster|pixel|triangle|hidden)\b[a-z ]*check): (?:at the end, )?(.*)")


def read_checks(run_dir):
    """The drawing's checks in a run's log: {check: [its last counts, how many differences it described, the first]}."""
    checks = {}
    for line in run_log(run_dir):
        m = CHECK_LINE.search(line)
        if not m:
            continue
        check = checks.setdefault(m.group(1), ["none yet", 0, ""])
        if m.group(2)[:1].isdigit():
            check[0] = m.group(2)
        else:
            check[1] += 1
            check[2] = check[2] or m.group(2)
    return checks


def check_lines(checks):
    """The checks' section of the table."""
    if not checks:
        return []
    return ["## The drawing's checks", "",
            "What each check counted last. Nothing may differ.", "",
            "| Check | Its last counts | Differences described |", "| --- | --- | --- |"] + [
                "| %s | %s | %s |" % (name, counts, "%d, the first: %s" % (told, first) if told else "0")
                for name, (counts, told, first) in sorted(checks.items())] + [""]


# the queue's notes (HALO2_PORT_RASTER_QUEUE=notes or check): a line for each subject, each count behind its name
NOTE_LINE = re.compile(r"raster notes, ([^:]+): (.*)")
NOTE_COUNT = re.compile(r"([^,]+?) (\d+)(?:, |$)")
NOTE_CLOCK = ("waits of the device's thread", "ms since the queue began")


def read_notes(run_dir):
    """The queue's notes in a run's log, printed now and then: a {subject: {count: number}} for each time."""
    times = []
    for line in run_log(run_dir):
        m = NOTE_LINE.search(line)
        if m:
            if not times or m.group(1) in times[-1]:
                times.append({})
            times[-1][m.group(1)] = {name: int(number) for name, number in NOTE_COUNT.findall(m.group(2))}
    return times


def note_shares(counts):
    """What the notes' times say in shares: where the device's thread and the drawing threads had to wait."""
    waits, threads = counts.get(NOTE_CLOCK[0], {}), counts.get("threads", {})
    lines, whole = [], waits.get(NOTE_CLOCK[1])
    if whole:
        lines.append("The device's thread waited, drawing meanwhile, for %s." % ", for ".join(
            "%s %.1f%% of the time" % (name[len("ms waited for "):], 100.0 * ms / whole)
            for name, ms in waits.items() if name.startswith("ms waited for ")))
    if threads.get("ms awake"):
        lines.append("The drawing threads had no processor %.1f%% of the time they were awake." % (
            100.0 * threads["ms awake without a processor"] / threads["ms awake"]))
    return lines


def note_lines(times, span=None):
    """The notes' section of the table: the last time's counts, or with SPAN (seconds) what was added to each between the
    first and the last time in it. The clock is the queue's, which begins with the run's first draws."""
    if not times:
        return []
    said, last = "at the run's last notes", times[-1]
    counts = last
    if span:
        inside = [t for t in times if span[0] * 1000.0 <= t.get(NOTE_CLOCK[0], {}).get(NOTE_CLOCK[1], -1) <= span[1] * 1000.0]
        if len(inside) < 2:
            return []
        first, last = inside[0], inside[-1]
        counts = {subject: {name: number - first.get(subject, {}).get(name, 0) for name, number in of.items()}
                  for subject, of in last.items()}
        said = "added between %.1f and %.1f s after the queue began" % tuple(
            t[NOTE_CLOCK[0]][NOTE_CLOCK[1]] / 1000.0 for t in (first, last))
    lines = ["## The queue's notes", "", "| Subject | Count | The number %s |" % said, "| --- | --- | --- |"]
    for subject, of in counts.items():
        lines += ["| %s | %s | %d |" % (subject, name, number) for name, number in of.items()]
    return lines + [""] + note_shares(counts) + [""]


def scene_summary(run_dir, image, draws, tolerance=0.02, every=2.0):
    """The frames of one scene, told by their draw calls and not
    by the clock (a run beside other runs reaches a scene later than a run
    alone, so a span of seconds does not name the same frames in both).
    The run is cut into windows of EVERY seconds; those whose draw calls a
    frame lie within TOLERANCE (a share) of DRAWS are the scene's. Over
    them: the frames, the seconds, the main thread's samples by function
    and by owner, and the other sampled threads' samples; so the main
    thread's processor time a frame, which does not move with the host's
    load, compares between runs. Returns a dict, or None for a run with
    no such window."""
    header, samples = read_samples(os.path.join(run_dir, "samples.bin"))
    maps = read_maps(os.path.join(run_dir, "samples.bin.maps"))
    progress = frames_at(read_tsv(os.path.join(run_dir, "progress.tsv")))
    interval = header["interval_us"] / 1e6
    main_tid = header["pid"]
    end = max([r[0] for r in progress] + [0.0])
    picked = []
    frames = seconds = triangles = 0.0
    for _, a, b in slices(end, every):
        if b - a < every:
            continue
        f = value_at(progress, b, 1) - value_at(progress, a, 1)
        d = value_at(progress, b, 2) - value_at(progress, a, 2)
        if f <= 0 or abs(d / float(f) - draws) > tolerance * draws:
            continue
        picked.append((a, b))
        frames += f
        seconds += b - a
        triangles += value_at(progress, b, 3) - value_at(progress, a, 3)
    if not picked or not frames:
        return None
    starts = [a for a, _ in picked]
    kept, others = [], 0
    for ms, tid, address in samples:
        sec = ms / 1000.0
        i = bisect.bisect_right(starts, sec) - 1
        if i < 0 or sec >= picked[i][1]:
            continue
        if tid == main_tid:
            kept.append(address)
        else:
            others += 1
    namer = Namer(maps, image)
    names = namer.name_all(kept)
    by_function = collections.Counter((names[a][1], names[a][0]) for a in kept)
    by_owner = collections.Counter(owner_of(names[a][0]) for a in kept)
    pretty = demangle(set(n for n, _ in by_function))
    ms = 1000.0 * interval / frames
    return {"draws": draws, "windows": len(picked), "first": picked[0][0], "last": picked[-1][1],
            "frames": int(frames), "seconds": seconds, "fps": frames / seconds,
            "triangles a frame": triangles / frames,
            "main ms a frame": len(kept) * ms, "others processor-seconds a frame": others * interval / frames,
            "owners": sorted(((o, n * ms) for o, n in by_owner.items()), key=lambda x: -x[1]),
            "functions": sorted(((pretty.get(n, n)[:90], stage, c * ms) for (n, stage), c in by_function.items()),
                                key=lambda x: -x[2])}


def scene_lines(name, scene, top=30):
    """The table of scene_summary's dict for one run."""
    lines = ["# port/speed: %s, the scene of about %g draw calls a frame" % (name, scene["draws"]), "",
             "%d windows of the run between %g and %g s: %d frames in %g s, %.2f frames a second, %.0f triangles a "
             "frame. The main thread's processor time: %.2f ms a frame; the other sampled threads': %.3f "
             "processor-seconds a frame." % (
                 scene["windows"], scene["first"], scene["last"], scene["frames"], scene["seconds"], scene["fps"],
                 scene["triangles a frame"], scene["main ms a frame"], scene["others processor-seconds a frame"]), "",
             "## The main thread by owner", "", "| Owner | Milliseconds a frame |", "| --- | --- |"]
    for owner, ms in scene["owners"]:
        lines.append("| %s | %.2f |" % (owner, ms))
    lines += ["", "## The main thread's functions (the %d largest)" % top, "",
              "| Function | Stage | Milliseconds a frame |", "| --- | --- | --- |"]
    for function, stage, ms in scene["functions"][:top]:
        lines.append("| `%s` | %s | %.3f |" % (function, stage, ms))
    lines.append("")
    return lines


def scene_compare(named, top=30):
    """Runs' scenes side by side, [(name, scene_summary's dict)]:
    the frames, the frames a second, the main thread's milliseconds a
    frame and the other threads' processor-seconds a frame of each, then
    the main thread's owners and its functions (the TOP largest in any
    run), a column a run."""
    names = [n for n, _ in named]
    lines = ["| | %s |" % " | ".join(names), "| --- |%s" % (" --- |" * len(names))]
    for label, key, form in (("Frames", "frames", "%d"), ("Frames a second", "fps", "%.2f"),
                             ("Triangles a frame", "triangles a frame", "%.0f"),
                             ("Main thread, ms a frame", "main ms a frame", "%.2f"),
                             ("Other threads, processor-seconds a frame", "others processor-seconds a frame",
                              "%.3f")):
        lines.append("| %s | %s |" % (label, " | ".join(form % s[key] for _, s in named)))
    lines += ["", "| Main thread by owner, ms a frame | %s |" % " | ".join(names),
              "| --- |%s" % (" --- |" * len(names))]
    owners = []
    for _, s in named:
        for o, _ in s["owners"]:
            if o not in owners:
                owners.append(o)
    for o in owners:
        lines.append("| %s | %s |" % (o, " | ".join("%.2f" % dict(s["owners"]).get(o, 0.0) for _, s in named)))
    most = {}
    for _, s in named:
        for function, stage, ms in s["functions"]:
            most[(function, stage)] = max(most.get((function, stage), 0.0), ms)
    lines += ["", "| Main thread's function, ms a frame | Stage | %s |" % " | ".join(names),
              "| --- | --- |%s" % (" --- |" * len(names))]
    for (function, stage), _ in sorted(most.items(), key=lambda x: -x[1])[:top]:
        cells = []
        for _, s in named:
            cells.append("%.3f" % sum(ms for f, st, ms in s["functions"] if f == function and st == stage))
        lines.append("| `%s` | %s | %s |" % (function, stage, " | ".join(cells)))
    lines.append("")
    return lines


def threads_busy(threads, a, b, hz=100):
    """Each thread's processor time from A to B seconds over the
    seconds it covers (the sampler's thread rows, every two seconds: from
    the thread's first row in that part to its last), the busiest first:
    [(thread, name, busy share, waiting share)], the waiting share the time
    the thread waited, ready to run, for a processor over the same seconds
    (None where the rows have no such count). A thread with fewer than two
    rows in the part is left out."""
    out = []
    for tid, t in threads.items():
        rows = [r for r in t["rows"] if a * 1000 <= r[0] <= b * 1000]
        if len(rows) < 2 or rows[-1][0] <= rows[0][0]:
            continue
        secs = (rows[-1][0] - rows[0][0]) / 1000.0
        first, last = (rows[0][2] if len(rows[0]) > 2 else None), (rows[-1][2] if len(rows[-1]) > 2 else None)
        waiting = (last - first) / 1000.0 / secs if first is not None and last is not None else None
        out.append((tid, t["name"], (rows[-1][1] - rows[0][1]) / float(hz) / secs, waiting))
    out.sort(key=lambda r: (-r[2], r[0]))
    return out


def busy_rows(busy, main_tid, working=0.01):
    """The busy shares grouped as the processor time tables group
    the threads (the main thread, the port's other threads by name, the
    host device's threads): [(group, threads at work, threads, processors
    in all, least, mean, most, mean waiting share)], each share of the
    threads at work (busy above WORKING) alone (the waiting share None
    where one of them has no count), the groups by processors."""
    groups = collections.OrderedDict()
    for tid, name, b, waiting in busy:
        if tid == main_tid:
            g = "main thread"
        elif name.startswith("llvmpipe") or name.startswith("lp:") or "lvp" in name:
            g = "host device threads (llvmpipe)"
        else:
            g = "thread %s" % name
        groups.setdefault(g, []).append((b, waiting))
    out = []
    for g, pairs in groups.items():
        at_work = [x for x, _ in pairs if x > working]
        waits = [w for x, w in pairs if x > working]
        total = sum(at_work)
        waiting = sum(waits) / len(waits) if waits and None not in waits else None
        out.append((g, len(at_work), len(pairs), total, min(at_work) if at_work else 0.0,
                    total / len(at_work) if at_work else 0.0, max(at_work) if at_work else 0.0, waiting))
    out.sort(key=lambda r: (-r[3], r[0]))
    return out


def span_summary(d, span):
    """A kept run's frames, seconds and processor-seconds over a
    part of the run (span: START, END in seconds), from its slices (the
    frames a second by time) that lie wholly inside it: the main thread's
    busy share and the other sampled threads' processors (the host
    device's among them), each times the slice's seconds."""
    frames = seconds = cpu = 0.0
    for s in d.get("slices") or []:
        if s["from"] >= span[0] and s["to"] <= span[1] and s["to"] > s["from"]:
            dt = s["to"] - s["from"]
            frames += s["frames"]
            seconds += dt
            cpu += (s["main busy"] + s["others"]) * dt
    return {"frames": int(frames), "seconds": seconds, "fps": frames / seconds if seconds else 0.0,
            "processor": cpu, "a frame": cpu / frames if frames else 0.0}


CENSUS_FIELDS = ("processor ms", "share", "draws", "triangles", "rectangle", "shaded", "written", "depth out",
                 "stencil out", "alpha out", "through 1/w", "level of detail a pixel", "ns a shaded pixel", "shape")


def read_census(run_dir):
    """The draws' census a run wrote (--census: HALO2_PORT_RASTER_CENSUS,
    graphics_census.c: one line for each shape of draw, the costliest
    first, rewritten every two seconds), as a list of dicts, or None when
    the run has none."""
    path = os.path.join(run_dir, "census.tsv")
    if not os.path.exists(path):
        return None
    rows = []
    with open(path, errors="replace") as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            parts = line.rstrip("\n").split("\t")
            if len(parts) != len(CENSUS_FIELDS):
                continue
            row = {}
            try:
                for key, value in zip(CENSUS_FIELDS, parts):
                    if key == "shape":
                        row[key] = value
                    elif key == "share":
                        row[key] = float(value.rstrip("%"))
                    elif key in ("processor ms", "ns a shaded pixel"):
                        row[key] = float(value)
                    else:
                        row[key] = int(value)
            except ValueError:
                continue
            rows.append(row)
    return rows


def census_groups(rows):
    """The census by the pixel program's combiner stages and by whether the
    shape's triangles were weighed through 1/w: processor ms, draws,
    triangles and pixels shaded, the costliest first."""
    groups = {}
    for r in rows:
        m = re.search(r"\bstages (\d+)", r["shape"])
        key = ("%s stages" % m.group(1) if m else "no pixel program",
               "through 1/w" if r["through 1/w"] else "flat")
        g = groups.setdefault(key, {"processor ms": 0.0, "draws": 0, "triangles": 0, "shaded": 0})
        for k in ("processor ms", "draws", "triangles", "shaded"):
            g[k] += r[k]
    return sorted(groups.items(), key=lambda item: -item[1]["processor ms"])


def census_lines(rows, top=12):
    """The census as the table's section."""
    total = sum(r["processor ms"] for r in rows)
    shaded = sum(r["shaded"] for r in rows)
    lines = ["## Draws by shape (--census)", "",
             "Every draw that went through the queue, counted under its shape (the target, the write mask, the "
             "pixel program's stages, each texture stage's mode, texel kind, filters and layout, the blend, the "
             "tests); processor time of all its drawing threads: %d shapes, %.1f processor-seconds, %d draws, "
             "%d pixels shaded (%.0f ns a shaded pixel)." % (
                 len(rows), total / 1000.0, sum(r["draws"] for r in rows), shaded,
                 total * 1e6 / shaded if shaded else 0.0), "",
             "| Processor-seconds | Share | Draws | Triangles | Pixels shaded | Written | Kept out by depth, stencil, "
             "alpha | ns a shaded pixel | Shape |",
             "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for r in rows[:top]:
        lines.append("| %.2f | %s | %d | %d | %d | %d | %d, %d, %d | %.0f | %s |" % (
            r["processor ms"] / 1000.0, share(r["processor ms"], total), r["draws"], r["triangles"], r["shaded"],
            r["written"], r["depth out"], r["stencil out"], r["alpha out"], r["ns a shaded pixel"], r["shape"]))
    lines += ["", "By the pixel program's combiner stages, and whether the triangles were weighed through 1/w:", "",
              "| Stages | Weighed | Processor-seconds | Share | Draws | Triangles | Pixels shaded | "
              "ns a shaded pixel |",
              "| --- | --- | --- | --- | --- | --- | --- | --- |"]
    for (stages, kind), g in census_groups(rows):
        lines.append("| %s | %s | %.2f | %s | %d | %d | %d | %.0f |" % (
            stages, kind, g["processor ms"] / 1000.0, share(g["processor ms"], total), g["draws"], g["triangles"],
            g["shaded"], g["processor ms"] * 1e6 / g["shaded"] if g["shaded"] else 0.0))
    lines.append("")
    return lines


def slices(end, every):
    """The run cut into windows of EVERY seconds, [(label, start,
    end)], the last one shorter; none when EVERY is 0."""
    out = []
    a = 0.0
    while every > 0 and a < end:
        b = min(a + every, end)
        out.append(("%.0f-%.0f s" % (a, b), a, b))
        a = b
    return out


def slowest(run_dir, image=None, count=10, every=10.0, top=5):
    """The COUNT slowest places of a kept run: the run is cut into windows
    of EVERY seconds, and those whose frames took the most processor time
    (of all sampled threads, which does not go by how many processors the
    host had free) are listed, the dearest first, with what each spent it
    on: the TOP functions, in milliseconds a frame. A window with fewer
    than three frames is left out (a load, a film). Returns [{"from", "to",
    "frames", "fps", "work", "main", "draws", "triangles", "functions"}]."""
    header, samples = read_samples(os.path.join(run_dir, "samples.bin"))
    maps = read_maps(os.path.join(run_dir, "samples.bin.maps"))
    progress = frames_at(read_tsv(os.path.join(run_dir, "progress.tsv")))
    ms = header["interval_us"] / 1000.0
    samples = sorted(samples)
    keys = [s[0] for s in samples]
    rows = []
    for _, a, b in slices(max([r[0] for r in progress] + [0.0]), every):
        frames, draws, triangles = (value_at(progress, b, k) - value_at(progress, a, k) for k in (1, 2, 3))
        if frames < 3 or b - a < every:
            continue
        part = samples[bisect.bisect_left(keys, a * 1000):bisect.bisect_left(keys, b * 1000)]
        rows.append({"from": a, "to": b, "frames": frames, "fps": frames / (b - a), "work": len(part) * ms / frames,
                     "main": sum(1 for s in part if s[1] == header["pid"]) * ms / frames,
                     "draws": draws / float(frames), "triangles": triangles / float(frames), "part": part})
    rows.sort(key=lambda r: (-r["work"], r["from"]))
    rows = rows[:count]
    names = Namer(maps, image).name_all(set(s[2] for r in rows for s in r["part"]))
    pretty = demangle(set(v[1] for v in names.values()))
    for r in rows:
        functions = collections.Counter(names[s[2]][1] for s in r.pop("part"))
        r["functions"] = [(pretty.get(n, n)[:60], c * ms / r["frames"]) for n, c in functions.most_common(top)]
    return rows


def slowest_lines(name, rows):
    """The table of slowest's rows."""
    lines = ["# port/speed: %s, its slowest places" % name, "",
             "| Seconds | Work a frame, ms | Main thread, ms | Frames a second | Draws a frame | Triangles a frame | "
             "Its largest functions, ms a frame |", "| --- | --- | --- | --- | --- | --- | --- |"]
    for r in rows:
        lines.append("| %g-%g | %.1f | %.1f | %.1f | %.0f | %.0f | %s |" % (
            r["from"], r["to"], r["work"], r["main"], r["fps"], r["draws"], r["triangles"],
            ", ".join("%s %.1f" % f for f in r["functions"])))
    return lines + [""]


# who owns each stage (the port's folders, the game's own code,
# the host's)
OWNERS = [
    ("software pixel stage", "port, the drawing (the raster and the pixel stage)"),
    ("software raster stage", "port, the drawing (the raster and the pixel stage)"),
    ("software drawing's queue", "port, the drawing (the raster and the pixel stage)"),
    ("vertex stage", "port, the graphics device (port/graphics, other files)"),
    ("Vulkan backend", "port, the graphics device (port/graphics, other files)"),
    ("shader words", "port, the graphics device (port/graphics, other files)"),
    ("graphics device", "port, the graphics device (port/graphics, other files)"),
    ("sound", "port, sound (port/sound)"),
    ("runtime", "port, the runtime (port/runtime)"),
    ("library", "port, the library (port/library)"),
    ("online", "port, online (port/online)"),
    ("link's files", "port, the link's files (port/link)"),
    ("port, other", "port, other folders"),
    ("game code", "the game (src/, include/)"),
    ("image, no source line", "the game (src/, include/)"),
    ("host Vulkan device", "host: the Vulkan device (llvmpipe)"),
    ("host device's shader compiler", "host: the Vulkan device (llvmpipe)"),
    (JIT.split(" (")[0], "host: the Vulkan device (llvmpipe)"),
    ("Vulkan loader", "host: the Vulkan device (llvmpipe)"),
    ("host maths library", "host: the C and maths libraries"),
    ("host C", "host: the C and maths libraries"),
    (SYSTEM.split(" (")[0], "host: the kernel (system calls)"),
]


def owner_of(stage):
    for prefix, owner in OWNERS:
        if stage.startswith(prefix):
            return owner
    return "other (%s)" % stage


def thread_of(header, which):
    """The thread id --thread names (main: the process's own)."""
    if which is None:
        return None
    if which == "main":
        return header["pid"]
    return int(which)


def line_table(run_dir, image, span=None, functions=(), top=40, thread=None):
    """The samples in the run image's own code by source line
    (addr2line on each sampled address: the line the compiler gave that
    instruction, an inlined helper's own line where it kept one), in SPAN
    (start, end seconds) when given, of the named FUNCTIONS alone when any
    are given. Written to RUN_DIR/lines.md (lines-START-END.md with a
    span); returns the text. Shares are of every sample in the span, so
    they add up with the function table's. Of one THREAD's
    samples alone when given ("main" or a thread id; lines-main.md), with
    the thread's samples by owner (the game's code, each port folder's
    files, the host) and by function over all its code, the host's
    libraries included."""
    header, samples = read_samples(os.path.join(run_dir, "samples.bin"))
    maps = read_maps(os.path.join(run_dir, "samples.bin.maps"))
    base = os.path.basename(image)
    ranges = [(start, end) for start, end, _, path in maps if os.path.basename(path) == base]
    syms = Symbols(image)
    wanted = set(functions)
    counts = collections.Counter()
    total = 0
    tid = thread_of(header, thread)
    kept = []
    for ms, t, address in samples:
        if span and not (span[0] <= ms / 1000.0 < span[1]):
            continue
        if tid is not None and t != tid:
            continue
        total += 1
        kept.append(address)
        if ranges and not any(start <= address < end for start, end in ranges):
            continue
        _, name = syms.function(address)
        if name is None or (wanted and name not in wanted):
            continue
        counts[(name, address)] += 1
    addresses = sorted(set(a for _, a in counts))
    places = {}
    if addresses:
        p = subprocess.run(["addr2line", "-e", with_lines(image)], input="".join("0x%x\n" % a for a in addresses),
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
        for a, line in zip(addresses, p.stdout.splitlines()):
            path, _, number = line.partition(" ")[0].rpartition(":")
            places[a] = "%s:%s" % (os.path.basename(path) or "??", number or "?")
    by_line, by_function = collections.Counter(), collections.Counter()
    for (name, a), n in counts.items():
        by_line[(name, places.get(a, "??:?"))] += n
        by_function[name] += n
    pretty = demangle(set(by_function))
    title = ("lines" if not span else "lines-%g-%g" % span) + ("" if thread is None else "-%s" % thread)
    lines = ["# port/speed: %s, samples by source line" % os.path.basename(os.path.abspath(run_dir)), "",
             "Samples%s%s: %d; in the image's code%s: %d. A line of `?` is code the compiler gave no line." % (
                 " from %g to %g s" % span if span else "",
                 "" if thread is None else " of the %s thread" % thread, total,
                 " (the functions named)" if wanted else "", sum(counts.values())), ""]
    if tid is not None and total:
        # the thread's samples by owner and by function, every
        # code address named (the host's libraries too)
        namer = Namer(maps, image)
        names = namer.name_all(kept)
        owners = collections.Counter(owner_of(names[a][0]) for a in kept)
        every = collections.Counter((names[a][1], names[a][0]) for a in kept)
        pretty_all = demangle(set(n for n, _ in every))
        lines += ["## The thread's samples by owner", "", "| Owner | Samples | Share |", "| --- | --- | --- |"]
        for owner, n in owners.most_common():
            lines.append("| %s | %d | %s |" % (owner, n, share(n, total)))
        lines += ["", "## The thread's functions, all code (the %d largest)" % top, "",
                  "| Function | Stage | Owner | Samples | Share |", "| --- | --- | --- | --- | --- |"]
        for (name, stage), n in every.most_common(top):
            lines.append("| `%s` | %s | %s | %d | %s |" % (pretty_all.get(name, name)[:90], stage, owner_of(stage), n,
                                                       share(n, total)))
        lines.append("")
    lines += ["## Functions", "", "| Function | Samples | Share of all |", "| --- | --- | --- |"]
    for name, n in by_function.most_common(top):
        lines.append("| `%s` | %d | %s |" % (pretty.get(name, name)[:90], n, share(n, total)))
    lines += ["", "## Lines (the %d largest)" % top, "", "| Function | Line | Samples | Share of all |",
              "| --- | --- | --- | --- |"]
    for (name, place), n in by_line.most_common(top):
        lines.append("| `%s` | %s | %d | %s |" % (pretty.get(name, name)[:90], place, n, share(n, total)))
    text = "\n".join(lines) + "\n"
    with open(os.path.join(run_dir, title + ".md"), "w") as f:
        f.write(text)
    return text


def analyse(run_dir, image=None, top=25, out_name="table", span=None, every=30.0):
    """Read a run's samples, threads, map and progress (in RUN_DIR) and write
    RUN_DIR/table.md and RUN_DIR/speed.json. Returns the table's text.
    EVERY seconds a row of a table of frames a second by time
    (0: none); SPAN (start, end) in seconds: the processor time tables
    (threads, stages, functions) of that part of the run alone, written to
    RUN_DIR/table-START-END.md, with no speed.json."""
    header, samples = read_samples(os.path.join(run_dir, "samples.bin"))
    maps = read_maps(os.path.join(run_dir, "samples.bin.maps"))
    threads = read_threads(os.path.join(run_dir, "samples.bin.threads"))
    progress = frames_at(read_tsv(os.path.join(run_dir, "progress.tsv")))
    report = {}
    if os.path.exists(os.path.join(run_dir, "report.json")):
        with open(os.path.join(run_dir, "report.json")) as f:
            report = json.load(f)
    settings = report.get("settings", {})
    pad = report.get("summary", {}).get("gamepad", [])
    namer = Namer(maps, image)
    names = namer.name_all(a for _, _, a in samples)
    pretty = demangle(set(v[1] for v in names.values()))
    main_tid = header["pid"]
    tnames = dict((tid, t["name"]) for tid, t in threads.items())

    def group(tid):
        n = tnames.get(tid, "?")
        if tid == main_tid:
            return "main thread"
        if n.startswith("llvmpipe") or n.startswith("lp:") or "lvp" in n:
            return "host device threads (llvmpipe)"
        return "thread %s" % n

    interval = header["interval_us"] / 1e6
    end = max([s[0] for s in progress] + [ms / 1000.0 for ms, _, _ in samples] + [0.0])
    windows = screens(pad, end)
    lines = []
    lines.append("# port/speed: %s" % os.path.basename(run_dir.rstrip("/")))
    lines.append("")
    lines.append("Settings: script %s, %s, %s s; samples every %d us of the process's processor time: %d taken "
                 "(%d dropped), %.1f processor-seconds." % (
                     settings.get("script"), settings.get("graphics"), settings.get("seconds"),
                     header["interval_us"], header["taken"], header["dropped"], len(samples) * interval))
    lines.append("")
    # frames a second at each screen
    lines.append("## Frames a second at each screen")
    lines.append("")
    heading = ("| %s | Run seconds | Frames | Frames a second | Draw calls a frame | Triangles a frame | "
               "Main thread busy | Other sampled threads | Host device threads (processors) | "
               "Main thread's largest stage |")
    lines.append(heading % "Window")
    lines.append("| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |")
    hz = os.sysconf("SC_CLK_TCK") if hasattr(os, "sysconf") else 100

    def device_busy(a, b):
        """The host device's threads' processor time over a window, from the
        threads file (they block the sampler's signal)."""
        total = 0.0
        for tid, t in threads.items():
            if not t["name"].startswith("llvmpipe"):
                continue
            rows = t["rows"]
            def at(sec):
                v = 0
                for row in rows:
                    if row[0] / 1000.0 <= sec:
                        v = row[1]
                return v
            total += (at(b) - at(a)) / float(hz)
        return total / (b - a) if b > a else 0.0
    by_ms = sorted(samples)
    keys = [s[0] for s in by_ms]

    def window_rows(cuts):
        rows, text = [], []
        for label, a, b in cuts:
            f = value_at(progress, b, 1) - value_at(progress, a, 1)
            d = value_at(progress, b, 2) - value_at(progress, a, 2)
            t = value_at(progress, b, 3) - value_at(progress, a, 3)
            lo, hi = bisect.bisect_left(keys, a * 1000), bisect.bisect_left(keys, b * 1000)
            part = by_ms[lo:hi]
            main = [s for s in part if s[1] == main_tid]
            stages = collections.Counter(names[s[2]][0] for s in main)
            biggest = stages.most_common(1)
            length = b - a
            row = {"window": label, "from": a, "to": b, "frames": f, "fps": f / length if length else 0,
                   "draws per frame": d / f if f else 0, "triangles per frame": t / f if f else 0,
                   "main busy": len(main) * interval / length if length else 0,
                   "others": (len(part) - len(main)) * interval / length if length else 0,
                   "device": device_busy(a, b),
                   "main stages": dict((k, v * interval) for k, v in stages.items())}
            rows.append(row)
            text.append("| %s | %.0f-%.0f | %d | %.2f | %.0f | %.0f | %.0f%% | %.2f | %.2f | %s |" % (
                label, a, b, f, row["fps"], row["draws per frame"], row["triangles per frame"],
                100 * row["main busy"], row["others"], row["device"],
                "%s %s" % (biggest[0][0], share(biggest[0][1], len(main))) if biggest else "-"))
        return rows, text
    per_window, text = window_rows(windows)
    lines += text
    lines.append("")
    per_slice, text = window_rows(slices(end, every))
    if per_slice:
        lines.append("## Frames a second by time (every %g s)" % every)
        lines.append("")
        lines.append(heading % "Seconds")
        lines.append("| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |")
        lines += text
        lines.append("")
    if span:
        a, b = span
        samples = [x for x in samples if a * 1000 <= x[0] < b * 1000]
        out_name = "%s-%g-%g" % (out_name, a, b)
        lines.append("The tables below are of %g to %g s of the run alone (%d samples)." % (a, b, len(samples)))
        lines.append("")
    # stages, by thread group
    total = len(samples)
    groups = collections.Counter(group(t) for _, t, _ in samples)
    lines.append("## Processor time by thread")
    lines.append("")
    lines.append("| Threads | Samples | Share | Processor-seconds |")
    lines.append("| --- | --- | --- | --- |")
    for g, n in groups.most_common():
        lines.append("| %s | %d | %s | %.1f |" % (g, n, share(n, total), n * interval))
    lines.append("")
    stage_rows = collections.Counter((group(t), names[a][0]) for _, t, a in samples)
    lines.append("## Processor time by stage")
    lines.append("")
    lines.append("| Threads | Stage | Samples | Share of the threads' | Share of all |")
    lines.append("| --- | --- | --- | --- | --- |")
    for (g, st), n in sorted(stage_rows.items(), key=lambda kv: (-groups[kv[0][0]], -kv[1])):
        if n * 1000 < total:      # under 0.1% of everything
            continue
        lines.append("| %s | %s | %d | %s | %s |" % (g, st, n, share(n, groups[g]), share(n, total)))
    lines.append("")
    funcs = collections.Counter((group(t), names[a][1], names[a][0]) for _, t, a in samples)
    lines.append("## Functions (the %d largest)" % top)
    lines.append("")
    lines.append("| Threads | Function | Stage | Samples | Share of the threads' | Share of all |")
    lines.append("| --- | --- | --- | --- | --- | --- |")
    for (g, fn, st), n in funcs.most_common(top):
        lines.append("| %s | `%s` | %s | %d | %s | %s |" % (g, pretty.get(fn, fn)[:90], st, n, share(n, groups[g]),
                                                         share(n, total)))
    lines.append("")
    # the threads' own processor time (the sampler's thread rows)
    if threads:
        lines.append("## Threads' processor time (the host's counts)")
        lines.append("")
        lines.append("| Thread | Name | Processor-seconds |")
        lines.append("| --- | --- | --- |")
        rows = sorted(((t["rows"][-1][1] / hz, tid, t["name"]) for tid, t in threads.items() if t["rows"]),
                      reverse=True)
        for secs, tid, name in rows[:12]:
            lines.append("| %s | %s | %.1f |" % ("main" if tid == main_tid else tid, name, secs))
        lines.append("")
        # how busy each thread was (over the span, or the whole
        # run): drawing threads all well below a processor each, with
        # nothing left to wait for, point at a host with no processors to
        # spare; one at a full processor, at a stage none can share
        a, b = span if span else (0.0, end)
        grouped = busy_rows(threads_busy(threads, a, b, hz), main_tid)
        if grouped:
            lines.append("## Threads busy, %g to %g s" % (a, b))
            lines.append("")
            lines.append("Each thread's processor time over the time it covers (the host's counts); the threads at "
                         "work are those busy above 1%. Waiting: the mean share of that time a thread at work was "
                         "ready to run but had no processor (the host's scheduler counts; - where the run has "
                         "none).")
            lines.append("")
            lines.append("| Threads | At work (of all) | Processors in all | Least busy | Mean | Most busy | Waiting |")
            lines.append("| --- | --- | --- | --- | --- | --- | --- |")
            for g, n, of, total, least, mean, most, waiting in grouped:
                lines.append("| %s | %d (%d) | %.2f | %.0f%% | %.0f%% | %.0f%% | %s |" % (
                    g, n, of, total, 100 * least, 100 * mean, 100 * most,
                    "-" if waiting is None else "%.0f%%" % (100 * waiting)))
            lines.append("")
    notes = os.path.join(run_dir, "frame.bmp.txt")
    if os.path.exists(notes):
        lines.append("## The graphics device's notes at the last frame written (counts)")
        lines.append("")
        with open(notes, errors="replace") as f:
            for line in f:
                if re.search(r"software path|drawing backend|backend's pixel stage|draws|frame", line):
                    lines.append("    " + line.rstrip("\n")[:160])
        lines.append("")
    lines += check_lines(read_checks(run_dir))
    lines += note_lines(read_notes(run_dir), span)
    census = read_census(run_dir)
    if census:
        lines += census_lines(census)
    text = "\n".join(lines)
    with open(os.path.join(run_dir, out_name + ".md"), "w") as f:
        f.write(text)
    if span:
        return text
    data = {"settings": settings, "header": header, "windows": per_window, "slices": per_slice,
            "groups": dict(groups), "stages": [[g, s, n] for (g, s), n in stage_rows.items()],
            "functions": [[g, fn, st, n] for (g, fn, st), n in funcs.most_common(200)],
            "checks": read_checks(run_dir), "census": census}
    with open(os.path.join(run_dir, "speed.json"), "w") as f:
        json.dump(data, f, indent=1, sort_keys=True)
    return text


# ---------------------------------------------------------------- the run

def compare(names, out=OUT, part=None):
    """Kept runs side by side (each run's speed.json): for each window, the
    frames, the frames a second and the processor-seconds a frame (every
    sampled thread's, the host device's own counted among them), then for
    each run the host device's compiled shaders' processor-seconds a frame
    over the whole run. Runs made side by side (--image) see the same
    load, so their processor time a frame compares where frames a second
    move with the host's load."""
    runs = []
    for name in names:
        path = os.path.join(out, name, "speed.json")
        if not os.path.exists(path):
            raise SystemExit("speed: no %s (a run still going, or never analysed)" % os.path.relpath(path, ROOT))
        with open(path) as f:
            runs.append((name, json.load(f)))
    lines = ["| Window | Run | Frames | Frames a second | Processor-seconds a frame | of them the host device's |",
             "| --- | --- | --- | --- | --- | --- |"]
    labels = []
    for _, d in runs:
        for w in d["windows"]:
            if w["window"] not in labels:
                labels.append(w["window"])
    for label in labels:
        for name, d in runs:
            for w in d["windows"]:
                if w["window"] != label:
                    continue
                span = w["to"] - w["from"]
                frames = w["frames"]
                every = (w["main busy"] + w["others"]) * span / frames if frames else 0.0
                device = w["device"] * span / frames if frames else 0.0
                lines.append("| %s | %s | %d | %.2f | %.2f | %.2f |" % (label, name, frames, w["fps"], every, device))
    lines.append("")
    for name, d in runs:
        interval = d["header"].get("interval_us", 2000) / 1e6
        frames = sum(w["frames"] for w in d["windows"])
        shaders = sum(f[3] for f in d["functions"] if f[2] == JIT)
        lines.append("%s: the host device's compiled shaders %.3f processor-seconds a frame (%d samples, %d frames)" % (
            name, shaders * interval / frames if frames else 0.0, shaders, frames))
    if part:
        # one part of each run (the first level's steady scene)
        lines.append("")
        lines.append("%g to %g s (the slices wholly inside it):" % part)
        lines.append("")
        lines.append("| Run | Frames | Frames a second | Processor-seconds | Processor-seconds a frame |")
        lines.append("| --- | --- | --- | --- | --- |")
        for name, d in runs:
            t = span_summary(d, part)
            lines.append("| %s | %d | %.2f | %.1f | %.3f |" % (name, t["frames"], t["fps"], t["processor"], t["a frame"]))
    return "\n".join(lines) + "\n"


def play_command(args, preload, samples):
    # (the quiet card is the Vulkan path with a card of our own: main has
    # put its folder among the settings)
    graphics = "vulkan" if args.graphics == "quiet" else args.graphics
    cmd = [sys.executable, args.play, "--name", "speed-" + args.name, "--tag", args.tag or "speed-" + args.name,
           "--seconds", "%g" % args.seconds, "--graphics", graphics, "--port-opt", args.port_opt,
           "--no-trace", "--env", "LD_PRELOAD=" + preload, "--env", "HALO2_SPEED_SAMPLES=" + samples,
           "--env", "HALO2_SPEED_INTERVAL_US=%d" % args.interval_us]
    if args.script:
        cmd += ["--script", args.script]
    if args.no_data:
        cmd.append("--no-data")
    elif args.data:
        cmd += ["--data", args.data]
    for s in args.stand_in:
        cmd += ["--stand-in", s]
    for e in args.env:
        cmd += ["--env", e]
    # the game's own files optimised, as a player's build has them
    if args.game_opt != "0":
        cmd += ["--link-arg=--game-opt=" + args.game_opt]
    for a in args.link_arg:
        cmd += ["--link-arg=" + a]
    for d in args.define:
        cmd += ["--define", d]
    cmd += args.play_option
    if args.notes:
        # the device's frame notes (counts); the picture beside them is
        # deleted after the run
        cmd += ["--env", "HALO2_PORT_FRAME_FILE=" + os.path.join(os.path.dirname(samples), "frame.bmp")]
    return cmd


def load_play():
    """port/play/run.py as a module (its script reader), or None."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("port_play_run", PLAY)
    if spec is None or not os.path.exists(PLAY):
        return None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


FRAME_NOTE_RE = re.compile(r"^frame\t(\d+)", re.M)
# the notes' running counts read beside the frame number (an
# image run's draw calls are the draws from vertex streams, the game's own
# draws; its triangles the device's count of the triangles it was given)
STREAM_DRAWS_RE = re.compile(r"^draws from vertex streams\t(\d+)", re.M)
TRIANGLES_RE = re.compile(r"^triangles\t(\d+)", re.M)


def note_counts(text):
    """(frame, stream draws, triangles) from a frame notes file's text; None
    without a frame line; a count the notes lack is 0."""
    m = FRAME_NOTE_RE.search(text)
    if not m:
        return None
    d = STREAM_DRAWS_RE.search(text)
    t = TRIANGLES_RE.search(text)
    return (int(m.group(1)), int(d.group(1)) if d else 0, int(t.group(1)) if t else 0)


def run_image_direct(args, run_dir, preload, samples):
    """--image: run a kept run image (a copy run.py made beside an earlier
    run's samples) with the settings port/link.py gives a run: the scratch
    root for the writable drives, d: on the data, the gamepad script, the
    backend; the frames counted from the graphics device's frame notes
    (written at most once a second), polled while the run goes, since the
    progress counts link.py reads from the running image are link.py's.
    Two images run side by side this way see the same load on the host:
    a before-and-after comparison of one change. Writes progress.tsv and
    report.json as port/play would, then deletes the scratch root and the
    frame's picture."""
    import signal
    import time
    play = load_play()
    script = play.find_script(args.script) if (play and args.script) else None
    steps = play.read_script(script)[0] if script else []
    root = os.path.join(run_dir, "root")
    rdir = os.path.join(run_dir, "run")
    for d in (root, rdir):
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
    frame_file = os.path.join(run_dir, "frame.bmp")
    env = dict(os.environ)
    for name in list(env):
        if name.startswith("HALO2_PORT_DRIVE_"):
            del env[name]
    env.update({"HALO2_PORT_ROOT": root, "HALO2_PORT_FRAME_FILE": frame_file, "LD_PRELOAD": preload,
                "HALO2_SPEED_SAMPLES": samples, "HALO2_SPEED_INTERVAL_US": "%d" % args.interval_us,
                "HALO2_SPEED_EXE": os.path.basename(args.image)})
    env.setdefault("HALO2_PORT_GAMEPADS", "0")
    if args.data and not args.no_data:
        env["HALO2_PORT_DRIVE_D"] = args.data
    if script:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = script
    if args.graphics in ("vulkan", "quiet"):
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    else:
        env.pop("HALO2_PORT_GRAPHICS", None)
    for e in args.env:
        name, _, value = e.partition("=")
        env[name] = value
    rows = [(0.0, 0, 0, 0)]
    with open(os.path.join(run_dir, "run.out"), "w") as log:
        t0 = time.time()
        proc = subprocess.Popen([os.path.abspath(args.image)], cwd=rdir, env=env, stdout=log,
                                stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            while proc.poll() is None and time.time() - t0 < args.seconds:
                time.sleep(0.5)
                try:
                    with open(frame_file + ".txt", errors="replace") as f:
                        counts = note_counts(f.read())
                    if counts and counts[0] != rows[-1][1]:
                        rows.append((time.time() - t0,) + counts)
                except OSError:
                    pass
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(20)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()
    end = time.time() - t0
    rows.append((end,) + rows[-1][1:])
    with open(os.path.join(run_dir, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\tdraw calls\ttriangles\n")
        for sec, frames, draws, triangles in rows:
            f.write("%.2f\t%d\t%d\t%d\n" % (sec, frames, draws, triangles))
    # the presses at the seconds the program made them (a script's line may wait for its screen and have none of its own)
    notes = dict((st["line"], st["note"].strip()) for st in steps)
    with open(os.path.join(run_dir, "run.out"), errors="replace") as f:
        pad = [{"what": m.group(3) + " down", "run second": float(m.group(1)), "note": notes.get(int(m.group(2)), "")}
               for m in map(PAD_MADE_RE.match, f) if m]
    with open(os.path.join(run_dir, "report.json"), "w") as f:
        json.dump({"settings": {"script": os.path.relpath(script, ROOT) if script else None,
                                "graphics": args.graphics, "seconds": args.seconds,
                                "image": os.path.relpath(os.path.abspath(args.image), ROOT)},
                   "summary": {"gamepad": pad}}, f, indent=1)
    # the run's writable drives (the game's cache copies among them) and
    # the frame's picture go now
    shutil.rmtree(root, ignore_errors=True)
    shutil.rmtree(rdir, ignore_errors=True)
    for name in os.listdir(run_dir):
        if name.endswith(".bmp") or name.endswith(".png"):
            os.unlink(os.path.join(run_dir, name))
    return proc.returncode


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--name", default="run", help="the run's folder, build/speed/NAME (default: run)")
    ap.add_argument("--tag", help="link.py's tag (default: speed-NAME); runs at once need tags of their own")
    ap.add_argument("--script", default="title", help="port/play's gamepad script (title, campaign) or a path")
    ap.add_argument("--seconds", type=float, default=120)
    ap.add_argument("--graphics", choices=("vulkan", "software", "quiet"), default="vulkan",
                    help="the drawing path; quiet: the Vulkan path on a card that takes no time and draws nothing "
                    "(host/quiet_card.c), so what is left is the game's thread")
    ap.add_argument("--port-opt", default="3")
    ap.add_argument("--game-opt", choices=("0", "1", "2", "3", "s"), default="2",
                    help="the game's own files at this level (2, a player's build; 0: not optimised, half as long again)")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"))
    ap.add_argument("--no-data", action="store_true")
    ap.add_argument("--stand-in", action="append", default=[])
    ap.add_argument("--define", action="append", default=[])
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    ap.add_argument("--link-arg", action="append", default=[], help="another link.py option (repeatable)")
    ap.add_argument("--interval-us", type=int, default=2000, help="microseconds of processor time a sample")
    ap.add_argument("--top", type=int, default=25, help="functions in the table")
    ap.add_argument("--notes", action="store_true", help="keep the graphics device's frame notes (counts: the "
                    "draws each path drew); the frame's picture is deleted")
    ap.add_argument("--census", action="store_true", help="count every software draw under its shape "
                    "(HALO2_PORT_RASTER_CENSUS: the draws, triangles, pixels and processor time of each), into the "
                    "table")
    ap.add_argument("--image", help="run this kept run image directly (no build; frames from the device's "
                    "notes), for side-by-side comparisons")
    ap.add_argument("--analyse", metavar="NAME", help="write the tables again from build/speed/NAME")
    ap.add_argument("--every", type=float, help="seconds a row of the frames a second by time (30; 0: no such table)")
    ap.add_argument("--span", metavar="START-END", help="with --analyse: the processor time tables of that part "
                    "of the run alone (seconds), into table-START-END.md; with --compare: each run's "
                    "frames, frames a second and processor-seconds a frame over that part")
    ap.add_argument("--lines", metavar="FUNCTION", nargs="*", help="with --analyse: the samples by source line "
                    "(of these functions alone, when named; with --span, of that part of the run), into "
                    "lines.md or lines-START-END.md")
    ap.add_argument("--thread", help="with --analyse and --lines: one thread's samples alone (main, or a thread id), "
                    "with the thread's samples by owner")
    ap.add_argument("--compare", metavar="NAME", nargs="+", help="kept runs side by side, window by window")
    ap.add_argument("--scene", metavar="DRAWS", type=float, help="with --analyse: the frames of the "
                    "scene with about DRAWS draw calls a frame, wherever in the run they are: the main thread's "
                    "milliseconds a frame by owner and by function, into scene-DRAWS.md; with --compare: the runs' "
                    "scenes side by side")
    ap.add_argument("--slowest", metavar="N", type=int, help="with --analyse: the N windows of --every seconds (10 when it "
                    "is not given) whose frames took the most processor time, and the functions it went to")
    ap.add_argument("--play-option", action="append", default=[], metavar="WORD", help="a word for port/play/run.py as it "
                    "is (repeatable: --play-option=--drive walks the levels with its scripted player)")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--play", default=PLAY, help=argparse.SUPPRESS)
    ap.add_argument("--out", default=OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=os.path.join(ROOT, "build", "port"), help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if args.every is None:
        args.every = 10.0 if args.slowest else 30.0
    if args.slowest and (args.slowest < 0 or args.every <= 0):
        raise SystemExit("speed: --slowest is a number of windows, --every their seconds")

    span = None
    if args.span:
        m = re.match(r"^(\d+(?:\.\d*)?)-(\d+(?:\.\d*)?)$", args.span)
        if not m or float(m.group(1)) >= float(m.group(2)):
            raise SystemExit("speed: --span is START-END in seconds, START before END")
        span = (float(m.group(1)), float(m.group(2)))
    if args.compare and args.scene is not None:
        named = []
        for name in args.compare:
            run_dir = os.path.join(args.out, name)
            image = os.path.join(run_dir, "image-run.elf")
            scene = scene_summary(run_dir, image if os.path.exists(image) else None, args.scene)
            if scene is None:
                raise SystemExit("speed: %s has no window of about %g draw calls a frame" % (name, args.scene))
            named.append((name, scene))
        print("\n".join(scene_compare(named, max(args.top, 30))), end="")
        return 0
    if args.compare:
        print(compare(args.compare, args.out, span), end="")
        return 0
    if args.analyse:
        run_dir = os.path.join(args.out, args.analyse)
        image = os.path.join(run_dir, "image-run.elf")
        if args.scene is not None:
            scene = scene_summary(run_dir, image if os.path.exists(image) else None, args.scene)
            if scene is None:
                raise SystemExit("speed: no window of about %g draw calls a frame" % args.scene)
            text = "\n".join(scene_lines(args.analyse, scene, max(args.top, 30)))
            with open(os.path.join(run_dir, "scene-%g.md" % args.scene), "w") as f:
                f.write(text)
            print(text, end="")
            return 0
        if args.slowest:
            rows = slowest(run_dir, image if os.path.exists(image) else None, args.slowest, args.every)
            text = "\n".join(slowest_lines(args.analyse, rows))
            with open(os.path.join(run_dir, "slowest.md"), "w") as f:
                f.write(text)
            print(text, end="")
            return 0
        if args.lines is not None:
            if not os.path.exists(image):
                raise SystemExit("speed: --lines needs the run's image-run.elf")
            print(line_table(run_dir, image, span, args.lines, max(args.top, 40), args.thread), end="")
            return 0
        print(analyse(run_dir, image if os.path.exists(image) else None, args.top, span=span, every=args.every))
        return 0
    if not re.match(r"^[\w.-]+$", args.name):
        raise SystemExit("speed: a run's name is letters, digits, '.', '_' and '-'")
    run_dir = os.path.join(args.out, args.name)
    samples = os.path.join(run_dir, "samples.bin")
    tag = args.tag or "speed-" + args.name
    if args.census:
        args.env.append("HALO2_PORT_RASTER_CENSUS=" + os.path.abspath(os.path.join(run_dir, "census.tsv")))
    if args.dry_run:
        print("command: %s" % " ".join(play_command(args, os.path.join(run_dir, "$LIB", "sampler.so"), samples)))
        return 0
    os.makedirs(run_dir, exist_ok=True)
    for name in os.listdir(run_dir):
        p = os.path.join(run_dir, name)
        if os.path.isfile(p):
            os.unlink(p)
    preload = build_sampler(run_dir)
    if args.graphics == "quiet":
        args.env.append("LD_LIBRARY_PATH=" + os.pathsep.join(
            [build_quiet_card(run_dir)] + [p for p in (os.environ.get("LD_LIBRARY_PATH"),) if p]))
    if args.image:
        image = os.path.join(run_dir, "image-run.elf")
        keep_program(args.image, image)
        args.image = image
        status = run_image_direct(args, run_dir, preload, samples)
        text = analyse(run_dir, image, args.top, every=args.every)
        print(text)
        print("speed: the image ended %s; table in %s" % (
            status, os.path.relpath(os.path.join(run_dir, "table.md"), ROOT)))
        return 0
    cmd = play_command(args, preload, samples)
    with open(os.path.join(run_dir, "play.out"), "w") as log:
        p = subprocess.run(cmd, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    for name in os.listdir(run_dir):
        if name.endswith(".bmp") or name.endswith(".png"):
            # a frame of the user's data: never kept
            os.unlink(os.path.join(run_dir, name))
    play_dir = os.path.join(ROOT, "build", "play", "speed-" + args.name)
    for name in ("progress.tsv", "report.json", "report.txt", "run.txt"):
        src = os.path.join(play_dir, name)
        if os.path.exists(src):
            shutil.copyfile(src, os.path.join(run_dir, name))
    image = os.path.join(args.port_out, tag, "image-run.elf")
    if os.path.exists(image):
        # a copy, so --analyse still names the code after the tag is built again
        keep_program(image, os.path.join(run_dir, "image-run.elf"))
        image = os.path.join(run_dir, "image-run.elf")
    if not os.path.exists(samples):
        raise SystemExit("speed: no samples (port/play's exit %d; see %s)" % (
            p.returncode, os.path.relpath(os.path.join(run_dir, "play.out"), ROOT)))
    text = analyse(run_dir, image if os.path.exists(image) else None, args.top, every=args.every)
    print(text)
    print("speed: table in %s" % os.path.relpath(os.path.join(run_dir, "table.md"), ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
