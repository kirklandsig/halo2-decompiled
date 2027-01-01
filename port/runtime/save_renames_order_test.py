"""Search profile renames and deletes on 64-bit Linux.

    python3 -B port/runtime/save_renames_order_test.py

A and B each rename or delete a profile. C stays untouched. After every step
one whole profile and one whole campaign of each player are on the disk,
unless the player asked to delete them. The searches go in order of length
and run side by side.

held new file, new file not flushed: A renames a profile, alone or with a rename of
B's begun. Another program holds A's new main file, or the disk fails its flushes,
for a part of one step or up to its end.
interruptions: B follows A. Interrupt one game step or next-day restart at
any disk call, or fill the disk and free it between steps.
two at once, lost marks: the steps of both players mix in every order, with a
full disk and a marker that fails for a lost disk. With refused marks it fails
for another reason, and with held files another program holds the files of an
original for as long as it likes.

M make, L set length, C copy campaign (skip if its open fails), D delete
old, X delete failed attempt, W write and sign, F close, ? list, + full,
- free, R restart the next day, I check an immediate restart. @N loses
the disk before host call N. @-N brings the folders back first.

With two at once, T and H fail the marker with the indicated errno. T yields
before the retry. S writes and closes. P also refuses the cleanup truncation.
O cannot even open the new file, which another program holds. K holds the files
of an original or lets them go. N makes a save while the disk does not answer
one look for a marker. E deletes an original at its player's wish. After a
failed write Q deletes the original and X the broken new save. With held files
the disk is full during P alone. Whenever the disk has room and no file is
held, the list shows an original after a failed write, and none beside its
whole new save unless its delete could mean two of them.
"""
from collections import deque
from concurrent.futures import ProcessPoolExecutor
import ctypes as c
import errno
from itertools import combinations, product
from pathlib import Path
import subprocess
import tempfile

DEPTH = 24
NEVER = 2**31 - 1  # the number of a host call that does not come
HELD_DEPTH = 13  # Held files multiply the states. The other searches end before DEPTH, with every state seen.
# Shortest orders left for a decision. A change to one must fail this test.
LEFT = {
    "recent folder": "AM I",  # A sync program may still be bringing a new folder's files for a day.
    "recent name": "AM I ?@40 ?",  # A failed directory read can make a fresh empty folder look occupied to the list.
    "failed write": "AM AL AD AW@37 AF ?",  # The broken new save stays listed beside the old. The game may still write to it.
    "unsigned folder": "AM AL + AD AW R",  # No marker fits, so startup cannot identify the torn write as ours to remove.
    "unsigned profile": "AM AL + AD AW R ?",  # The list offers an unmarked damaged profile for the player to inspect.
}


def compile_test(folder):
    """Load a private copy of the runtime with the disk calls replaced."""
    image = folder / "search.so"
    subprocess.run(["clang", "-O2", "-Iport/runtime", "-Iport/platform",
                    "-Wno-ignored-attributes", "-x", "c", "-shared", "-fPIC", "-ffunction-sections",
                    "-Wl,--gc-sections,-z,defs", "-fvisibility=hidden", "port/runtime/save_renames_test_search.h",
                    "-o", image], check=True)
    return str(image.resolve())


def show(order):
    """Use the same notation as the table of outstanding cases."""
    return " ".join(("AB"[i] if action in "MNLCDXWFTHSPOQKE" else "") + action +
                    (f"@{errno.errorcode[at]}" if action in "TH" else f"@{at}" if at else "") for action, i, at in order)


def advance(jobs, i, action, result):
    """Uppercase gives the next step, with E for closing after a write error.
    At rest expect the original (o), new (n), or deleted (d) save. A failed
    write (f) awaits recovery (u). A kill before close (r) can keep either
    whole version.
    """
    if action in "RI":
        restart = dict.fromkeys("LCDWX", "o")
        restart.update(F="r", E="u", f="u")
        return "".join(restart.get(j, j) for j in jobs)
    if action not in "MLCDXWF":
        return jobs
    if action == "D" and jobs[i] == "M" and result < 1:
        # The marker cannot fit, or the other player's new save still waits.
        return jobs[:i] + "o" + jobs[i+1:]
    stage = {"M": "L" if result else "X", "L": "C" if result else "X",
             "C": "D" if result else "X", "D": "d" if jobs[i] == "M" else "W",
             "W": "F" if result else "E", "X": "o", "F": "n" if result else "f"}[action]
    return jobs[:i] + stage + jobs[i+1:]


def no_room(order, i):
    """Was the disk full both at the rename marker and at the final write?"""
    full = refused = False
    for action, who, _ in order:
        if action in "+-":
            full = action == "+"
        elif i == who and action == "D":
            refused = full
        elif i == who and action == "W":
            return refused and full
    return False


def violations(jobs, action, result, lost, folders, at, order):
    """The list has bits 0..2 for A, B, C and 3..4 for their replacements.
    Bits 5..7 flag incomplete or unexpected entries. A raw disk check
    applies even during a rename, when neither name need be usable.
    """
    if lost & 4:
        yield "other player"
    if action == "D" and result < 0 and not at:
        yield "delete refused for no reason"
    for i, stage in enumerate(jobs):
        if stage != "d" and lost & (1 << i):
            yield "lost profile or campaign"
    if action in "RI" and not at and folders != 4 - jobs.count("d"):
        extra = folders - (4 - jobs.count("d"))
        unsigned = sum(stage == "u" and no_room(order, i) for i, stage in enumerate(jobs))
        if 0 < extra <= unsigned:
            yield "unsigned folder"
        elif action == "I" and result and 0 <= extra - result <= unsigned:
            yield "recent folder"
        else:
            yield "leftover"
    if action == "?" and not at:
        if not result & 4 or result & 128:
            yield "other player listed"
        for i, stage in enumerate(jobs):
            mask = (result >> i) & (1 | 8 | 32)
            if stage in "Mo" and mask != 1:
                if stage == "o" and mask == 33 and any(a == "I" for a, _, _ in order):
                    yield "recent name"
                else:
                    yield "original"
            if stage == "n" and mask != 8:
                yield "renamed"
            if stage == "f" and mask != 1:
                yield "failed write" if mask == 33 else "failed rollback"
            if stage == "u" and mask != 1:
                yield "unsigned profile" if mask == 33 and no_room(order, i) else "failed restart"
            if stage == "d" and mask:
                yield "delete"
            if stage == "r" and mask not in (1, 8):
                yield f"recovery {mask}"


# A quick return leaves no trace of the error on disk. Include the errno
# itself in the choice of step, before merging identical outcomes.
ERRORS = (errno.EIO, errno.ENOENT, errno.ENODEV, errno.ENXIO, errno.ESTALE, errno.ETIMEDOUT, errno.EHOSTDOWN,
          errno.EHOSTUNREACH, errno.ENETDOWN, errno.ENETUNREACH, errno.ENOTCONN, errno.ECONNABORTED, errno.ECONNRESET)
REFUSED = (errno.EACCES, errno.ENOSPC, errno.EDQUOT)


class Failures(dict):
    """The first order that breaks each rule, and how many checks were made."""
    checks = 0

    def check(self, rule, good, order):
        self.checks += 1
        if not good and rule not in self:
            self[rule] = order


def single_faults(game):
    """One fault at each place of one create, delete or close, with every error code."""
    found = Failures()
    for root in range(3):
        for error in (0, errno.EIO, errno.ENOSPC):
            found.check("invalid root", not game.bad_root(root, error), (root, error))
    for error in REFUSED:
        found.check("failed delete marker", game.refused(error), "AD " + errno.errorcode[error])
        found.check("delete to make room", game.empty_file_fails(error), "AM, its empty file " + errno.errorcode[error] + ", BD")
    for at in range(1, game.other_disk(0) + 1):
        found.check("save on another disk", game.other_disk(at), f"AM@-{at}")
    for error in ERRORS:
        name = errno.errorcode[error]
        for away in (False, True):
            end = "away" if away else "back"
            for mark, step in enumerate(("second search", "marker", "root")):
                found.check(step, game.retry(mark, error, away), f"AM AL AD {name} {end}")
            found.check("retry beside another rename", game.twice(error, away), f"AM AL AT@{name} BM BL AD {end}")
    for error in ERRORS + REFUSED:
        name = errno.errorcode[error]
        for restart, end in enumerate(("AF", "R")):
            for upper in (0, 1):
                for at in range(1, game.finish(restart, 0, 0, upper) + 1):
                    found.check("campaign at " + end, game.finish(restart, error, at, upper),
                                f"AM AL AD AW {end} {name}@{at} uppercase={upper}")
        for extra in range(3):
            for at in range(1, game.inspect(0, 0, 0) + 1):
                found.check("premature delete", game.inspect(error, at, extra),
                            f"AM AL AD {name}@{at} then {extra} missing")
            for at in range(1, game.give_up(0, 0, 0) + 1):
                found.check("new save given up", game.give_up(error, at, extra),
                            f"AM AL AX {name}@{at} then {extra} missing")
    return found, f"{found.checks} single faults, {len(ERRORS + REFUSED)} error codes"


def new_file(game, errors):
    """One rename of A's while another program holds the new main file, or while the disk fails its flushes with one of
    ERRORS, from any host call of one step up to any other one or for good."""
    found = Failures()
    # The disk fills up at the last write. For the length that is the worst case, and the only one played.
    for action, full, beside in [("L", 1, 0), ("L", 1, 1), *product("WF", (0, 1), (0, 1))]:
        calls = range(1, game.held_write(ord(action), 0, 0, NEVER, 0, full, beside) + 2)
        holds = [(start, end, NEVER) for start, end in [*combinations(calls, 2), *product(calls, [NEVER])]]
        if action == "F" and not any(errors):  # The other program comes back after a while.
            holds += [(start, start + held, start + held + gap) for start, held, gap in
                      product(calls, range(1, 21), range(5, 30, 5))]
        for error, hold in product(errors, holds):
            found.check("new file not flushed" if error else "new file held",
                        game.held_write(ord(action), *hold, error, full, beside),
                        f"{'BM BL BC ' * beside}AM AL AC AD AW AF, " +
                        (f"no flush, {errno.errorcode[error]}," if error else "held") +
                        f" at A{action} from call {hold[0]} to {hold[1]}" +
                        (f" and from {hold[2]}" if hold[2] != NEVER else "") + ", full" * full)
    return found, f"{found.checks} ways to " + ("fail the new file's flushes" if any(errors) else "hold the new file")


def choices(jobs, full, used, trouble):
    """The steps that can come next, each with its player. Both start alike, so A goes first.
    TROUBLE is T, H or K. USED counts these steps: one failed mark, or one to hold files and one to let them go.
    A look for a marker fails only beside held files, since a marker outlives its new save nowhere else.
    """
    steps = [("R", 0), ("?", 0)]
    if trouble != "K":
        steps += [("-" if full else "+", 0), ("I", 0)]
    for i, job in enumerate(jobs):
        if i and jobs == "MM":
            continue
        moves = {"M": "MEN" if trouble == "K" and used else "ME", "L": "LX", "C": "CDX", "D": "DX",
                 "S": "SPO" if trouble == "K" else "SP" if full else "S", "X": "X",
                 "f": "X" if full else "XQ"}.get(job.replace("s", "S"), "")
        if "D" in moves and not used and trouble != "K":
            moves += trouble
        steps.extend((move, i) for move in moves)
    if trouble == "K" and used < 2:
        steps.extend(("K", i) for i in range(1 if used else 2))
    return steps


def next_stage(jobs, i, action, result):
    """The stages after a step: made (L), with its length (C) and its campaign (D), its original deleted (S), given up (X),
    whole (n), failed (f) or at an end (-). With s the delete could name no new save, as the other player's waits too or
    the delete of another original got there first: that original may stay for good.
    """
    deleted = "s" if jobs[1-i] in "CDXSs-" else "S"
    stage = {"M": "L", "N": "L", "L": "C", "C": "D", "X": "-", "T": "D", "D": deleted, "H": deleted, "E": "-", "Q": "-",
             "P": "f", "O": "f", "S": "f" if not result else "n" if jobs[i] == "S" else "-"}[action]
    if action in "MNLC" and not result:
        stage = "X"
    return jobs[:i] + stage + jobs[i+1:]


def wrong_list(jobs, result):
    """Does the list lack a save that it has to show, or show an original beside its whole new save?"""
    shown = [(result >> i) & (1 | 8) for i in range(2)]
    return any(mask != {"n": 8, "f": 1}.get(stage, mask) for stage, mask in zip(jobs, shown))


def two_at_once(game, trouble):
    """Mix the steps of both players in every order, with one kind of TROUBLE (choices)."""
    found = Failures()
    depth = HELD_DEPTH if trouble == "K" else DEPTH
    key = c.create_string_buffer(8192)
    steps = (c.c_short * (3 * DEPTH))()
    out = (c.c_int * 5)()
    seen = set()
    pending = deque([((), "MM", False, 0)])
    edges = 0
    while pending:
        order, jobs, full, used = pending.popleft()
        for n, (action, who, error) in enumerate(order):
            steps[3*n:3*n+3] = ord(action), who, error
        game.prepare(steps, len(order))
        offset = len(order) * 3
        for action, i in choices(jobs, full, used, trouble):
            for error in ERRORS if action == "T" else REFUSED if action == "H" else (0,):
                steps[offset:offset+3] = ord(action), i, error
                size = game.advance(steps, len(order), out, key)
                edges += 1
                result, _, lost, _, wrong = out
                if action in "THKN" and result < 0:
                    continue  # There was no marker to fail or to look at, or nothing to hold.
                after = order + ((action, i, error),)
                broken = [rule for rule, good in (
                    ("wrong player", not wrong),
                    ("lost retry", action != "T" or result),
                    ("failed step on a free disk", result or full or trouble == "K" or action not in "MLCS"),
                    ("delete refused for no reason", action not in "DEQ" or result >= 0),
                    ("wrong list", action != "?" or full or (trouble == "K" and used == 1) or not wrong_list(jobs, result)),
                    ("lost profile or campaign", not lost)) if not good]
                for rule in broken:
                    found.check(rule, False, show(after))
                if lost:
                    continue
                following = jobs
                if action in "RI":
                    following = "--"
                elif action not in "?+-K":
                    following = next_stage(jobs, i, action, result)
                space = (full or action == "+") and action != "-"
                state = following, space, used + (bool(error) or action == "K"), key[:size]
                if len(after) < depth and state not in seen:
                    seen.add(state)
                    pending.append((after, *state[:3]))
    return found, (f"{len(seen)} states, {edges} steps through two renames at once with " +
                   {"T": "lost marks", "H": "refused marks", "K": "held files"}[trouble] + f", depth {len(order) + 1}")


def interruptions(game):
    """Breadth first, with one representative per reachable state."""
    disk_size = game.setup()
    key = c.create_string_buffer(8192)
    out = (c.c_int * 5)()
    steps = (c.c_short * (3 * DEPTH))()
    found, seen, restarts = Failures(), set(), {}
    pending = deque([((), "MM", False, False, None)])
    edges = 0
    while pending:
        order, jobs, full, used, disk = pending.popleft()
        i = 0 if jobs[0].isupper() else 1
        job = jobs[i]
        actions = {"M": "MD", "C": "CD", "E": "F"}.get(job, job if job.isupper() else "")
        actions += "?RI" + ("-" if full else "" if used else "+")
        # The array holds triples of action, player and signed call number.
        for n, (action, who, at) in enumerate(order):
            steps[3*n:3*n+3] = ord(action), who, at
        game.prepare(steps, len(order))
        offset = len(order) * 3
        for action in actions:
            steps[offset:offset+2] = ord(action), i
            # After a kill only the disk matters. Reuse identical restarts
            # across prefixes, still checking each player's expectations.
            cache = (disk, full, used, action)
            if action in "RI" and cache in restarts:
                outcomes = restarts[cache]
            else:
                outcomes = {}
                faults = [0]
                for at in faults:
                    steps[offset+2] = at
                    size = game.advance(steps, len(order), out, key)
                    result, calls, lost, folders, _ = out
                    edges += 1
                    # A clean run gives the exact number of places to pull the disk.
                    if not at and not used and action != "I":
                        faults.extend(n for j in range(1, calls + 1) for n in (j, -j))
                    outcomes.setdefault((result, lost, folders, key[:size], bool(at)), at)
                if action in "RI":
                    restarts[cache] = outcomes
            for (result, lost, folders, memory, _), at in outcomes.items():
                after = order + ((action, i, at),)
                next_jobs = advance(jobs, i, action, result)
                for rule in violations(next_jobs, action, result, lost, folders, at, order):
                    found.check(rule, False, show(after))
                space = (full or action == "+") and action != "-"
                state = next_jobs, space, used or bool(at) or space, memory
                if len(after) < DEPTH and state not in seen:
                    seen.add(state)
                    pending.append((after, *state[:3], memory[:disk_size]))
    return found, f"{len(seen)} states, {edges} steps with interruptions at disk calls, depth {len(order) + 1}"


SEARCHES = {
    "single faults": (single_faults, {}),
    "held new file": (lambda game: new_file(game, (0,)), {}),
    "new file not flushed": (lambda game: new_file(game, (errno.EIO, errno.ENOSPC)), {}),
    "lost marks": (lambda game: two_at_once(game, "T"), {}),
    "refused marks": (lambda game: two_at_once(game, "H"), {}),
    "held files": (lambda game: two_at_once(game, "K"), {}),
    "interruptions": (interruptions, LEFT),
}


def search(name, image):
    """Run one of the searches in a process of its own, with its own copy of the runtime."""
    game = c.CDLL(image)
    game.setup()
    found, text = SEARCHES[name][0](game)
    return dict(found), text


if __name__ == "__main__":
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as tmp, ProcessPoolExecutor(len(SEARCHES)) as processes:
        image = compile_test(Path(tmp))
        good = True
        for name, result in [(name, processes.submit(search, name, image)) for name in SEARCHES]:
            found, text = result.result()
            print(text, *(f"  {rule}: {order}" for rule, order in found.items()), sep="\n", flush=True)
            good &= found == SEARCHES[name][1]
        assert good, "an order above is new, or one of LEFT is missing"
