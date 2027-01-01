"""Search the orders in which the game, the settings window and an editor use one file.

The game starts with the last uncommented value of each name. It keeps every
line the player wrote and adds a missing example only once. The window changes
just the requested setting in the latest copy, or reports failure and leaves
the old copy readable. After an interruption the next start sees a whole file.

Steps are a start (current or older table), an editor save, opening the window
and saving one choice. Another start can intervene. Try a full disk, a read-only
file or folder and an interruption at each change to the disk.

    python3 -B port/runtime/settings_order_test.py
"""
from collections import deque
from contextlib import chdir
import ctypes as c
import errno
from functools import cache
from itertools import chain
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

import power_cut
import settings
import settings_test

# Shortest order left for a decision. The check and rename are separate.
LEFT = {"last instant": ("start", "editor after final check", "rename")}
# Other limits                                Why they remain
# Open file on older Windows, rename, cut     The host can move the open file aside first, outside the settings code.
# Interrupt 100 writes in succession, start   No free temporary name remains. A live writer may own any one of them.
# Save, folder flush refused, update, cut     A system without durable renames can roll back both name changes.
# Window edit, disk full, save                The window reports failure but keeps unsaved controls in settings_window.c.
# Type the exact default example, save       An identical comment is indistinguishable from the game's own example.

path = Path("settings.txt")
mouse = "HALO2_PORT_WINDOW_MOUSE"
full = "HALO2_PORT_WINDOW_FULLSCREEN"
tables = {"start": settings.TABLE.read_text()}
tables["older"] = re.sub(r'^GROUP\("The log".*?(?=^GROUP_VARIABLES)', "", tables["start"], flags=re.M | re.S)
assert tables["older"] != tables["start"]
groups = {step: settings.table(table) for step, table in tables.items()}
first = {step: settings_test.file_text(rows).encode() for step, rows in groups.items()}

# An editor saves the last line without a terminator. Both programs must
# ignore the first mouse speed and keep the comments around the second.
edits = {"empty": b""}
formats = (("utf-8", b"", "\n"), ("utf-8", b"\xef\xbb\xbf", "\r\n"),
           ("utf-16-le", b"\xff\xfe", "\r"), ("utf-16-be", b"\xfe\xff", "\n"))
for codec, mark, end in formats:
    lines = [mouse + " = 1", full + " = 0", "# café 🎮", mouse + " = 2", "#" + mouse + " = 4",
             "# (the game's own mark, for a newer version: list 00000001)"]
    edits["edit " + codec + (" BOM" if mark else "")] = mark + end.join(lines).encode(codec)


@cache
def expected(before, step):
    """Use the table test's independent writer. Each fixture has one fullscreen line or is empty."""
    if step in edits:
        return edits[step]
    if step in tables and not before:
        return first[step]
    text = settings.text_of(before)
    if step == "save":
        if not text:
            return (full + " = 1\n").encode()
        after = re.sub("#?" + full + " = [01]", full + " = 1", text)
    else:
        if "list " not in text or all(name in text for name in settings_test.known_of_player(groups[step])):
            return before
        end = re.search(r"\r\n|\r|\n", text)[0]
        after = settings_test.added(text, groups[step], end)
    for codec, mark, _ in reversed(formats):
        if before.startswith(mark):
            return mark + after.encode(codec)


# Both translation units call the same disk stand-in. Keep the game's
# one-time load out of the loop and read each state with both C readers.
ADAPTER = r"""
#include "settings.c"
#include "windows/settings_change.h"
#define TEST __attribute__((visibility("default")))
static int (*host)(const char *, const char *, const char *, int, const void *, int);
static int result(int n) { if (n < 0) errno = -n; return n < 0 ? -1 : n; }
int __wrap_open(const char *path, int flags, ...) { return result(host("open", path, "", flags, NULL, 0)); }
ssize_t __wrap_write(int fd, const void *p, size_t n) { return result(host("write", "", "", fd, p, n)); }
int __wrap_fsync(int fd) { return result(host("flush", "", "", fd, NULL, 0)); }
int __wrap_rename(const char *a, const char *b) { return result(host("rename", a, b, 0, NULL, 0)); }
const char *port_settings_place(void) { return NULL; }
int port_home_path(char *folder, size_t size) { return -1; }
void port_make_folders(const char *folder) {}
TEST void setup(__typeof__(host) fn) { host = fn; strcpy(port_settings_path, "settings.txt"); }
TEST void start(void) { port_settings_start(); }
TEST int save(void)
{
    const struct port_setting_change change = {"HALO2_PORT_WINDOW_FULLSCREEN", "1"};
    return port_settings_change(port_settings_path, &change, 1);
}
TEST int reads(const char *name, const char *want)
{
    int e;
    const char *value;
    struct port_settings_file *file = port_settings_open(port_settings_path, &e);
    if (!file) return 0;
    port_settings_find(file, name, &value);
    int good = !strcmp(value, want);
    port_settings_close(file);
    size_t n;
    char *bytes = port_file_bytes(port_settings_path, &n, &e);
    if (!bytes) return 0;
    struct port_text text = {0};
    port_letters_read(bytes, n, &text);
    port_settings_take(text.data, text.length);
    unsetenv(name);
    port_settings_give();
    value = port_setting(name);
    good &= !strcmp(value ? value : "", want) && !port_complaint_count;
    while (port_file_values)
    {
        struct port_setting_value *old = port_file_values;
        port_file_values = old->next;
        free(old->value);
        free(old);
    }
    free(text.data);
    free(bytes);
    return good;
}
"""


def build(folder, step):
    for name in ("settings.c", "settings_rows.h"):
        shutil.copy(settings.TABLE.parent / name, folder)
    (folder / "settings_table.h").write_text(tables[step])
    lib = folder / (step + ".so")
    subprocess.run(["clang", "-std=c99", "-O1", "-shared", "-fPIC", "-fvisibility=hidden", "-ffunction-sections",
                    "-Wno-ignored-attributes", "-Wl,--gc-sections,-z,defs,--wrap=open,--wrap=write,--wrap=fsync,--wrap=rename",
                    "-I" + str(folder), "-Iport/runtime", "-Iport/platform", "port/runtime/windows/settings_change.c",
                    "-x", "c", "-", "-o", lib], input=ADAPTER, text=True, check=True)
    game = c.CDLL(str(lib))
    game.start.restype = game.setup.restype = None
    game.setup(host)
    return game


events = []
fault = rival = None


@c.CFUNCTYPE(c.c_int, c.c_char_p, c.c_char_p, c.c_char_p, c.c_int, c.c_void_p, c.c_int)
def host(call, name, to, fd, data, size):
    """Force a short first write, then let a rival finish before the second."""
    global rival
    offset = result = 0
    name, to = name.decode(), to.decode()
    try:
        if call == b"open":
            flags = fd
            if fault == "folder" and flags & os.O_CREAT:
                return -errno.EACCES
            fd = result = os.open(name, flags, 0o666)
            if not flags & (os.O_WRONLY | os.O_RDWR | os.O_DIRECTORY):
                return fd
            if flags & os.O_DIRECTORY:
                name = ""
            size = int(bool(flags & os.O_TRUNC))
        elif call == b"write":
            offset = os.lseek(fd, 0, os.SEEK_CUR)
            if not any(e.call == "write" for e in events):
                size = max(1, size // 2)
            elif fault == "full":
                return -errno.ENOSPC
            size = result = os.write(fd, c.string_at(data, size))
        elif call == b"flush":
            if fault == "flush":
                return -errno.EIO
        else:
            if fault == "rename":
                return -errno.ENOSPC
            if fault == "late":
                path.write_bytes(edits["edit utf-8"])
            os.rename(name, to)
    except OSError as error:
        return -error.errno
    name, to = os.path.basename(name), os.path.basename(to)
    events.append(power_cut.DiskCall(call.decode(), fd, offset, size, name, to, c.string_at(data, size) if data else b""))
    if rival and call == b"write":
        step, rival = rival, None
        run(step)
    return result


def run(step):
    if step in edits:
        path.write_bytes(edits[step])
    elif step == "save":
        return games["start"].save()
    else:
        games[step].start()
    return 0


def contents():
    return path.read_bytes() if path.exists() else None


def restore(files):
    for part in Path(".").glob("settings.txt*"):
        part.unlink()
    for name, data in files.items():
        if data is not None:
            Path(name).write_bytes(data)
    events.clear()


broken = {}
restarts = set()


def check(rule, good, order):
    if not good and (rule not in broken or len(order) < len(broken[rule])):
        broken[rule] = order


def power_losses(disk):
    outcomes = list(disk.disks("strict"))
    assert outcomes, "no disk states to check after power loss"
    return outcomes


def cuts(before, after, order):
    disk = power_cut.Disk()
    if before is not None:
        disk.take("open", -1, 0, 1, path.name, "", b"")
        disk.take("write", -1, 0, len(before), "", "", before)
        disk.take("flush", -1, 0, 0, "", "", b"")
        disk.sure_of[disk.root] = len(disk.name_changes)
    for number, event in enumerate(events.copy(), 1):
        disk.take(*event)
        live = {name: file.live for name, file in disk.entries[disk.root].items()}
        power = (("power", files) for files in power_losses(disk))
        for kind, left in chain([("kill", live)], power):
            trace = order + (f"{kind} after call {number} ({event.call})",)
            data = left.get(path.name)
            check(kind, data in (before, after), trace)
            key = frozenset(left.items())
            if key in restarts or data not in (before, after):
                continue
            restarts.add(key)
            restore(left)
            run("start")
            check("restart", contents() == expected(data, "start"), trace + ("start",))

    # Keep the same disk through the next update. Losing both renames
    # would also lose the choice that the window already reported saved.
    if order[-1] == "save" and after != before and expected(after, "start") != after:
        restore({path.name: after})
        run("start")
        for event in events:
            disk.take(*event)
            if event.call in ("write", "rename"):
                check("previous save", all(left.get(path.name) in (after, expected(after, "start"))
                                           for left in power_losses(disk)), order + ("start", "power after " + event.call))


def trial(before, step, order, problem=None, during=None):
    global fault, rival
    restore({path.name: before})
    fault, rival = problem, during
    if fault == "read-only":
        path.chmod(0o444)
    try:
        error = run(step)
    finally:
        fault = None
    after = contents()
    want = expected(before, step)
    if problem == "late":
        check("last instant", after == edits["edit utf-8"], order + ("editor after final check", "rename"))
    elif problem:
        check(problem + " on " + step, after == before and (step != "save" or error), order + (problem,))
    elif during:
        other = expected(before, during)
        if other == before:
            other = want
        # A single intervening change must survive the window's retry.
        if step == "save":
            other = expected(other, "save")
        order += ("during write: " + during,)
        check(during + " during " + step, not error and after == other, order)
    else:
        check(step, not error and after == want, order)
        cuts(before, want, order)
    if not problem:
        check("quiet start", log.tell() == 0, order)
    elif step == "save" and problem != "late":
        values, _ = settings.parse(before, str(path))
        check("saved value after failure", games["start"].reads(full.encode(), values.get(full, "").encode()),
              order + (problem, "reopen"))
    log.seek(0)
    log.truncate()
    return after


def search(limit):
    """Breadth first. Only the file and the ability to press Save affect the next step.
    Try cuts on game and window writes. Branch into failures and races when
    a step would change the file, except for editor saves."""

    todo = deque([(None, False, ())])
    seen = set()
    while todo:
        before, opened, order = todo.popleft()
        if (before, opened) in seen:
            continue
        seen.add((before, opened))
        if before is not None:
            restore({path.name: before})
            values, errors = settings.parse(before, str(path))
            for name in (mouse, full):
                check(name, not errors and games["start"].reads(name.encode(), values.get(name, "").encode()), order)
        if len(order) == limit:
            continue
        if before is not None and not opened:
            todo.append((before, True, order + ("open",)))
        for step in [*edits, *tables, *(["save"] if opened else [])]:
            trace = order + (step,)
            after = edits[step] if step in edits else trial(before, step, trace)
            if after == expected(before, step):
                todo.append((after, opened, trace))
            if step in edits or before == expected(before, step):
                continue
            for problem in ("full", "flush", "rename", "folder", "read-only"):
                if problem != "read-only" or before is not None:
                    trial(before, step, trace, problem)
            if before is None and step == "start":
                trial(before, step, trace, "late")
            for other in ["edit utf-8", "start", *(["save"] if opened and step != "save" else [])]:
                trial(before, step, trace, during=other)
    print(len(seen), "states through", limit, "steps,", len(restarts), "distinct restarts")
    for rule, steps in broken.items():
        print(rule, "->", " / ".join(steps))
    assert broken == LEFT, (broken, LEFT)


if __name__ == "__main__":
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as temp:
        games = {step: build(Path(temp).resolve(), step) for step in tables}
        with chdir(temp):
            Path("disk").mkdir()
            with chdir("disk"), tempfile.TemporaryFile(dir=".") as log, os.fdopen(os.dup(2), "wb") as saved:
                try:
                    os.dup2(log.fileno(), 2)
                    search(6)
                finally:
                    os.dup2(saved.fileno(), 2)
