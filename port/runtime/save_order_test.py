"""Search writes and save interruptions on 64-bit Linux. Run python3 -B port/runtime/save_order_test.py.

A and B each open, blank the header, write the body, restore the header,
sign and close. D deletes. A opens first by symmetry. H holds A's numbered
file until restart. A kill keeps live bytes, a power cut can lose them.
"""
from collections import deque
from contextlib import chdir
import ctypes as c
import errno
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import power_cut

# Shortest failures. A missing or changed example fails the test.
LEFT = {
    "full": "AAAAAA write",        # A cut can split the one overwrite when a second file won't fit.
    "overlap": "ADB open",         # A still owns the side name, so B can expose an empty campaign.
    "scanner": "AAAAAHABBBBBB",    # A held replacement can win a timestamp tie after the second save.
}
# Limits outside the search                       Why they remain
# No reservation call, seek past EOF, write       The host may allow a hole, and writing zeros would change the fallback.
# OPEN_ALWAYS checks a missing name, a rival      The success code can be stale. An atomic answer would need both
# creates it, then the open succeeds              ordinary opens and side-file recovery to report creation.
folder = Path("u/00000009")
target = "auxilary.bin"
campaign = folder / target
path = bytes(campaign)
number = folder.name.encode()
events, broken, checked = [], {}, {}
reservations, reserve_errors = [], deque()
old, a, b = [data + hashlib.sha1(b"port save signature\0\0" + data).digest()
             for data in (b"1" * 32, b"2" * 32, b"3" * 32)]


@c.CFUNCTYPE(c.c_int, c.c_char_p, c.c_char_p, c.c_char_p, c.c_int, c.c_void_p, c.c_int)
def host(call, name, to, fd, data, size):
    """Simulate reservations and record disk changes for power_cut. Return negative errno on failure."""
    global failure, full
    offset = result = 0
    try:
        if held and name.endswith(b"/profile") and call == b"open":
            return -errno.EACCES
        if held and b".port-" in name and os.path.exists(name):
            return -errno.EPERM
        if call == b"reserve":
            reservations.append((name, size))
            return -reserve_errors.popleft() if reserve_errors else 0
        if call == b"open":
            flags = fd
            side = b".port-new-" in name and flags & os.O_CREAT and os.path.exists(path)
            if full and (side or name.endswith(b"settings.txt") and flags & os.O_WRONLY):
                return -full
            fd = result = os.open(name, flags, 0o666)
            if not flags & (os.O_WRONLY | os.O_RDWR | os.O_DIRECTORY):
                return fd
            size = int(bool(flags & os.O_TRUNC))
        elif call == b"write":
            offset = os.lseek(fd, 0, os.SEEK_CUR)
            size = result = os.write(fd, c.string_at(data, size))
        elif call == b"flush":
            if failure:
                error = failure
                if error == errno.ENODEV:
                    failure = 0
                return -error
        elif call == b"rename":
            os.rename(name, to)
        else:
            os.unlink(name)
            if name == b"u/port~saves.room":
                full = 0
    except OSError as e:
        return -e.errno
    # Model just the campaign's folder, with its own flush order.
    name = "" if name == bytes(folder) else os.path.basename(name.decode())
    events.append(power_cut.DiskCall(call.decode(), fd, offset, size, name, os.path.basename(to.decode()),
                                     c.string_at(data, size) if data else b""))
    return result


def restore(files):
    global full, held, failure
    full = held = failure = 0
    game.reset(host)
    for p in folder.glob(target + "*"):
        p.unlink()
    for name, data in files.items():
        (folder / name).write_bytes(data)
        os.utime(folder / name, (1, 1))  # a file system with coarse timestamps
    events.clear()
    reservations.clear()
    reserve_errors.clear()


def step(i, at):
    data = (a, b)[i]
    if at == 0:
        return game.begin(i, path)
    if at == 5:
        return game.finish(i)
    offset, part = [(0, bytes(8)), (8, data[8:32]), (0, data[:8]), (32, data[32:])][at - 1]
    return game.piece(i, offset, part, len(part))


def check(rule, good, order):
    if not good and (rule not in broken or len(order.split()[0]) < len(broken[rule].split()[0])):
        broken[rule] = order


def cuts(disk, order, allowed, rule):
    for left in disk.disks("strict"):
        key = frozenset(left.items())
        if key not in checked:
            restore(left)
            assert game.listed(number) == 1, order
            checked[key] = campaign.read_bytes() if campaign.exists() else None
            assert all(step(0, i) for i in range(6)) and campaign.read_bytes() == a, order
        if rule == "full":
            # Only a torn write can be lost. Both complete versions must still work.
            file = disk.find(target)
            if left[target] in (file.safe, file.live):
                assert checked[key] in allowed, order
        check(rule, checked[key] in allowed, order)


def replay(order, space):
    global full, held
    restore({target: old})
    full = space
    disk = power_cut.Disk()
    disk.take("open", -1, 0, 0, target, "", b"")
    disk.find(target).safe = disk.find(target).live = old
    disk.sure_of[disk.root] = 1
    last, active, counts, want = old, [], [0, 0], {old}
    overlap = "B" in order and order.partition("B")[0].count("A") < 6
    rule = "overlap" if overlap else "scanner" if "H" in order else "save"
    for n, who in enumerate(order):
        before = want
        if who == "D":
            assert game.erase(path), order
            active.clear()
            last = None
        elif who == "H":
            held = True
        else:
            i = "AB".index(who)
            if not counts[i]:
                active.append(i)
            assert step(i, counts[i]), order
            counts[i] += 1
            # A successful close supersedes earlier writers. A delete cancels all open ones.
            if counts[i] == 6 and i in active:
                last = (a, b)[i]
                active = active[active.index(i) + 1:]
        want = {last} | {(a, b)[i] for i in active if counts[i] == 5}
        for event in events.copy():
            disk.take(*event)
            if n + 1 == len(order):
                current = disk.entries[disk.root].get(target)
                overwrite = space and not overlap and event.call == "write" and disk.open[event.file] is current
                assert not overwrite or (event.data in (a, b) and not event.first), order
                cuts(disk, order + " " + event.call, before | want, "full" if overwrite else rule)
        events.clear()
    live = {name: file.live for name, file in disk.entries[disk.root].items()}
    cuts(disk, order, want, "delete" if order.endswith("D") else rule)
    if order == "AAAAA":  # killed after the signature, then power lost during recovery
        restore(live)
        assert game.listed(number) == 1 and campaign.read_bytes() == (old if space else a), order
        for event in events.copy():
            disk.take(*event)
            cuts(disk, order + " kill / list / " + event.call, want, "recovery")
    return tuple(counts), "D" in order, tuple(active), last, frozenset(live.items()), overlap


def search(space):
    pending, seen = deque([""]), set()
    while pending:
        order = pending.popleft()
        state = replay(order, space)
        if state in seen:
            continue
        seen.add(state)
        for i, who in enumerate("AB"):
            if state[0][i] < 6 and (not i or "A" in order):
                pending.append(order + who)
        if "D" not in order:
            pending.append(order + "D")
    print("full" if space else "normal", len(seen), "states,", len(checked), "distinct restarts so far")


def try_writes(order, refuse=False, lost=False):
    """Replay offsets and resizes. On the second pass refuse the last gap.
    The host still accepts ordinary writes, as on a disk with room for just the tail.
    Also try losing the disk on the first flush to check the copy kept in memory.
    """
    global failure
    restore({})
    assert game.begin(0, path)
    data = b""
    gap = False
    for index, step in enumerate(order):
        reservations.clear()
        if isinstance(step, str):
            length = 3 if step == "size" else 0
            assert game.resize(length), order
            data = data[:length].ljust(length, b"\0")
            gap = False
            continue
        gap = step > len(data)
        if refuse and index == len(order) - 1:
            reserve_errors.append(errno.ENOSPC)
            assert not game.piece(0, step, b"x", 1), (order, "gap accepted on full disk")
            assert reservations == [(b"keep", step + 1)] and game.last_error() == 112, order
            assert not game.written() and game.position() == step, order
            assert game.finish(0) and not campaign.exists(), order
            return
        assert game.piece(0, step, b"x", 1), order
        if not gap:
            assert not reservations, (order, reservations)
        data = data[:step].ljust(step, b"\0") + b"x" + data[step + 1:]
    if lost:
        failure = errno.ENODEV
    assert game.finish(0) and not failure and campaign.is_file() and campaign.read_bytes() == data, (order, lost)
    return data, gap


def search_writes():
    """Each step sets its own position, so only the bytes matter at the next step."""
    pending, seen = deque([()]), set()
    while pending:
        order = pending.popleft()
        data, gap = try_writes(order)
        try_writes(order, lost=True)
        if gap:
            try_writes(order, refuse=True)
        if data not in seen and len(order) < 6:
            seen.add(data)
            pending.extend(order + (step,) for step in (0, 1, 3, 4, "size", "clear"))
    print(len(seen), "file states through six steps")


def campaign_room():
    offset, tail = 0x3f6000, bytes(0x8000)
    end = offset + len(tail)
    for error in (errno.ENOSPC, errno.EDQUOT, errno.EIO):
        for before in ({}, {target: old}):
            restore(before)
            assert game.begin(0, path)
            reserve_errors.append(error)
            assert not game.piece(0, offset, tail, len(tail)) and not game.written()
            assert game.last_error() == (112 if error != errno.EIO else 0x20000000 | error)
            assert game.position() == offset and game.finish(0)
            assert (campaign.read_bytes() if campaign.exists() else None) == before.get(target)
            assert (folder / "profile").read_bytes() == old
    for error in (0, errno.EOPNOTSUPP, errno.ENOSYS):
        restore({})
        assert game.begin(0, path) and game.last_error() == 0
        assert game.piece(0, offset, b"", 0) and not reservations
        reserve_errors.extend([errno.EINTR, error])
        assert game.piece(0, offset, tail, len(tail)) and reservations == [(b"keep", end)] * 2
        assert game.finish(0) and campaign.read_bytes() == bytes(end)
        assert game.begin(0, path) and game.last_error() == 183 and game.finish(0)

    restore({})
    assert game.begin(0, path)
    reserve_errors.append(errno.ENOSPC)
    assert not game.resize(end) and game.last_error() == 112 and reservations == [(b"set", end)]
    assert game.finish(0) and not campaign.exists()

    # A first refusal gives the campaign the space kept for it.
    room = Path("u/port~saves.room")
    restore({})
    room.touch()
    assert game.begin(0, path)
    reserve_errors.append(errno.ENOSPC)
    assert game.piece(0, offset, tail, len(tail)) and reservations == [(b"keep", end)] * 2 and not room.exists()
    assert game.finish(0) and campaign.read_bytes() == bytes(end)
    room.unlink(missing_ok=True)

    for name, size in ((b"n/savegame0.bin", 0x40b000), (b"z/cache000.map", 0x5000000)):
        restore({})
        os.mkdir(name[:1])
        assert game.begin(0, name) and game.resize(size)
        assert reservations == ([(b"set", size)] if name.startswith(b"n/") else [])
        reservations.clear()
        assert game.piece(0, size - 1, b"x", 1) and game.finish(0) and not reservations


def faults():
    global full, held, failure
    for space in (0, errno.ENOSPC):
        for count in range(1, 6):
            restore({target: old})
            full = space
            assert all(step(0, i) for i in range(count))
            assert not game.piece(0, -1, b"x", 1)
            game.finish(0)
            check("seek", campaign.read_bytes() == old, "A" * count + " seek / close")
    # A waiting replacement survives a restart. A partial edit keeps the rest of it.
    restore({target: old, target + ".port-whole": a})
    assert game.listed(number) == 1 and campaign.read_bytes() == a
    assert game.begin(0, path) and game.piece(0, 1, b"x", 1) and game.finish(0)
    assert campaign.read_bytes() == a[:1] + b"x" + a[2:]

    # An older waiting file must not replace today's save during a list or a partial edit.
    restore({target: old, target + ".port-whole": b})
    os.utime(campaign, (2, 2))
    assert game.listed(number) == 1 and campaign.read_bytes() == old
    assert game.begin(0, path) and game.piece(0, 1, b"x", 1) and game.finish(0)
    assert campaign.read_bytes() == old[:1] + b"x" + old[2:]
    assert not (folder / (target + ".port-whole")).exists()

    # The reserve must buy a second file before we risk writing in place.
    restore({target: old})
    room = Path("u/port~saves.room")
    room.touch()
    full = errno.ENOSPC
    assert game.begin(0, path) and not room.exists()
    assert next(folder.glob(target + ".port-new-*")).read_bytes() == old
    assert game.finish(0)
    room.unlink(missing_ok=True)
    for i in range(7):
        replay("AAAAAHA" + "B" * i, 0)
    for suffix in (".port-whole", ".port-new-"):
        restore({target: old})
        assert all(step(0, i) for i in range(5))
        held = True
        game.finish(0)
        if suffix == ".port-whole":
            next(folder.glob("*.port-new-*")).rename(folder / (target + suffix))
        check("held " + suffix, not game.erase(path) and campaign.exists(), "hold " + suffix + " / delete")
    restore({target: old, target + ".port-new-00000001": a})
    failure = errno.EIO
    check("flush", game.listed(number) == 1 and campaign.read_bytes() == old, "list / failed flush")
    failure = 0
    assert game.listed(number) == 1 and campaign.read_bytes() == a, "list / failed flush / retry"
    Path("v").symlink_to("u")  # The warning belongs to the drive the game used.
    for error in (errno.ENOSPC, errno.EDQUOT):
        restore({target: old})
        full = failure = error
        check("folder", game.erase(b"v" + path[1:]) and game.warning() == ord("v"), "delete / " + errno.errorcode[error])
        settings = Path("u/settings.txt")
        settings.write_bytes(b"# (the game's own mark, for a newer version: list 00000001)\n")
        with tempfile.TemporaryFile(dir=".") as log, os.fdopen(os.dup(2), "wb") as saved:
            try:
                os.dup2(log.fileno(), 2)
                game.settings()
            finally:
                os.dup2(saved.fileno(), 2)
            log.seek(0)
            check("settings", os.strerror(error).encode() in log.read(), "add / " + errno.errorcode[error])


if __name__ == "__main__":
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as temp:
        lib = Path(temp).resolve() / "save.so"
        subprocess.run(["clang", "-O1", "-std=c99", "-Wno-ignored-attributes", "-Iport/platform",
                        "-fvisibility=hidden", "-fPIC", "-shared", "-ffunction-sections", "-Wl,--gc-sections,-z,defs",
                        "port/runtime/linux/saves_test_calls.c", "-o", lib], check=True)
        game = c.CDLL(str(lib))
        game.reset.restype = game.settings.restype = None
        with chdir(temp):
            folder.mkdir(parents=True)
            (folder / "savename.port").write_bytes(b"P\0")
            (folder / "profile").write_bytes(b"")
            restore({})
            check("empty", not game.listed(number), "empty profile / restart")
            held = True  # A known zero length rules out data even if the file cannot be opened.
            assert game.listed(number) == 0
            held = False
            unfinished = folder / "playlist.port-new-00000009"
            unfinished.write_bytes(b"partial")
            assert game.listed(number) == 0
            unfinished.unlink()
            (folder / "profile").write_bytes(old)
            search_writes()
            campaign_room()
            search(0)
            search(errno.ENOSPC)
            faults()
            print("Shortest failures", broken)
            assert broken == LEFT, (broken, LEFT)
