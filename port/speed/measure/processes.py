"""A running game read from outside: its process, its threads' times, its memory, and the count of its frames there."""
import collections
import glob
import os
import re
import shutil
import subprocess
import tempfile

from measure import symbols
from measure.folders import OUT, ROOT, write

NAME_MOST = 15                  # characters of a process's name that the host keeps
DEVICE = "port_graphics"        # the graphics device's structure in the program (graphics_core.h)
ThreadTimes = collections.namedtuple("ThreadTimes", "name ran waited")      # seconds at work, and ready without a processor
SWAPS_C = """#include <stddef.h>
#include "graphics.h"
char const swaps_at[offsetof(__typeof__(port_graphics), swaps) + 1] = { 0 };
"""


def read_file(path, mode="r"):
    """Return the file's contents, or None if the operating system reports an error opening or reading it."""
    try:
        with open(path, mode, errors=None if "b" in mode else "replace") as f:
            return f.read()
    except OSError:
        return None


def children(pid):
    """A process and all it started, by the host's own lists."""
    out, todo = [], [pid]
    while todo:
        process = todo.pop()
        out.append(process)
        for path in glob.glob("/proc/%d/task/*/children" % process):
            todo += [int(x) for x in (read_file(path) or "").split()]
    return out


def thread_times(pid):
    """{thread: its ThreadTimes}; empty when the process is gone."""
    out = {}
    for path in glob.glob("/proc/%d/task/*/schedstat" % pid):
        times, name = (read_file(path) or "").split(), read_file(os.path.join(os.path.dirname(path), "comm"))
        if len(times) >= 2 and name is not None:
            out[int(path.split("/")[-2])] = ThreadTimes(name.strip(), int(times[0]) / 1e9, int(times[1]) / 1e9)
    return out


def processor_seconds(pid, main=False):
    """The processor time so far of a process's surviving threads, or of its main one alone."""
    return sum(times.ran for thread, times in thread_times(pid).items() if thread == pid or not main)


def game_process(pid, program):
    """The game's process among those with the program's name, either PID itself, one of its descendants or one
    with the program's path in its command. The process that only started the game keeps the name too, so of
    several it is the one with the most processor time. None while there is none."""
    name, path, own = os.path.basename(program)[:NAME_MOST], os.path.abspath(program), children(pid)

    def commanded(process):
        command = read_file("/proc/%d/cmdline" % process, "rb") or b""
        return path in command.decode(errors="replace").replace("\\", "/")
    found = [p for p in set(own + [int(d) for d in os.listdir("/proc") if d.isdigit()])
             if (read_file("/proc/%d/comm" % p) or "").strip() == name and (p in own or commanded(p))]
    return max(found, key=lambda p: (processor_seconds(p), p)) if found else None


def memory_of(pid):
    """(MiB in memory, MiB of addresses) of a process, or None when it is gone."""
    pages = (read_file("/proc/%d/statm" % pid) or "").split()
    if len(pages) < 2:
        return None
    page = os.sysconf("SC_PAGESIZE") / 1048576.0
    return int(pages[1]) * page, int(pages[0]) * page


def swaps_offset():
    """Return the byte offset of the frame counter in the graphics device's structure.
    The compiler uses the port's header to make swaps_at one byte longer than that offset.
    Read the array size with nm and subtract one."""
    os.makedirs(OUT, exist_ok=True)
    folder = tempfile.mkdtemp(prefix="offset-", dir=OUT)
    source, built = os.path.join(folder, "at.c"), os.path.join(folder, "at.o")
    try:
        write(source, SWAPS_C)
        subprocess.run(["clang", "--target=i686-linux-gnu", "-std=c99", "-w", "-msse2", "-Iport/platform", "-Iport/graphics",
                        "-c", "-o", built, source], cwd=ROOT, check=True)
        text = subprocess.run(["nm", "-S", built], stdout=subprocess.PIPE, check=True, universal_newlines=True).stdout
        return int(re.search(r"^\S+ (\S+) \S swaps_at$", text, re.M).group(1), 16) - 1
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def frame_counter(program, map_file=None):
    """The address of the count of frames in a program: from its symbols, or a Windows one's from the map the link
    writes (its name with .map unless MAP_FILE is given)."""
    if not program.lower().endswith(".exe"):
        return symbols.addresses_of(program, {DEVICE})[DEVICE] + swaps_offset()
    map_file = map_file or os.path.splitext(program)[0] + ".map"
    found = re.search(r"^\s*[0-9a-f]+:[0-9a-f]+\s+_%s\s+([0-9a-f]{8,16})\b" % DEVICE, read_file(map_file) or "", re.M | re.I)
    if not found:
        raise SystemExit("speed: --plain needs the program's link map (%s, or --map)" % map_file)
    return int(found.group(1), 16) + swaps_offset()


def number_at(pid, address):
    """The 32-bit number at ADDRESS of a process this one started; None when it cannot be read (not there yet, or
    gone)."""
    try:
        with open("/proc/%d/mem" % pid, "rb", 0) as f:
            f.seek(address)
            got = f.read(4)
    except (OSError, ValueError, OverflowError):
        return None
    return int.from_bytes(got, "little") if len(got) == 4 else None
