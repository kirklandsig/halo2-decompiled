"""Whether the game draws its marker over a flag, a bomb or a ball, read off the end of its stack."""
import struct
import time

from measures.game import (
    ARMED, ASSAULT, CTF, FLAG_AWAY, NEUTRAL, ODDBALL, player_at, read_game, settings_of, slot_state)
from measures.layout import TICKS
from runner.memory import read_block

# the setting that says where a type's things are marked, how high over the thing the marker stands
# (ctf_build_objective_marker, marker_list_build_for_item)
MARKS, MARK_HEIGHT = {1: 0x3a, 9: 0x43, 3: 0x2f}, {1: 0.8, 9: 0.1, 3: 0.1}
# how much of a stack's end is read; how large a piece of memory with threads' records may be
STACK_READ, RECORDS_MOST = 0x8000, 0x200000
# the function that has a game's type draw its marks for one player of the screen (draw_player_hud's only caller), and
# more bytes than it is long
DRAWS_FOR, DRAWS_MOST = "game_engine_render_hud_for_player", 0x40


def marker_due(engine, value, side, state, carrier, own):
    """Whether a player of side OWN has a marker over a thing of SIDE (c_game_engine_markers' and
    c_ball_possession_engine's draw_player_hud), with the type's setting at VALUE: STATE has the thing's bits, CARRIER
    the side of who carries it, or None."""
    away = bool(state & FLAG_AWAY)
    if engine == ODDBALL:
        return value == 0 and carrier != own or value == 1 and carrier is None
    if carrier == own:
        return False                # (the carrier's own marker shows it then)
    if side == NEUTRAL:
        if carrier is None:
            return value != 3
        return value in (1, 2) if engine == CTF else value == 0 or value == 2 and bool(state & ARMED)
    if (side == own) == (engine == ASSAULT):
        return True                 # (what a player's own side is to take)
    if engine == CTF:
        return value == 1 or value == 0 and away and carrier is None or value == 2 and away
    return value == 0 or value == 1 and away and carrier is None or value == 2 and bool(state & ARMED)


def stack_ends(lines, look):
    """Where a game's stacks end, from the LINES of its memory's list and LOOK(address, size): on Linux the program's
    own, which the system names; in the Windows program that of every thread, by the thread's own record (at the start
    of a page: +4 where its stack ends, +8 how far it is used, +0x18 the record's own place)."""
    out = set()
    for line in lines:
        words = line.split()
        begins, ends = (int(x, 16) for x in words[0].split("-"))
        if ends > 1 << 32:
            continue
        if words[-1] == "[stack]":
            out.add(ends)
        if words[1][:2] != "rw" or len(words) > 5 or ends - begins > RECORDS_MOST:
            continue
        raw = look(begins, ends - begins) or b""
        for at in range(0, len(raw) - 0x1c, 0x1000):
            top, used, itself = struct.unpack_from("<4x2I12xI", raw, at)
            if itself == begins + at and used < top and not top & 0xfff:
                out.add(top)
    return sorted(out)


def stacks(probe):
    """The same for the game that is running, looked for once a run."""
    if "stacks" not in probe.kept:
        with open("/proc/%s/maps" % probe.mem.name.split("/")[2]) as f:
            probe.kept["stacks"] = stack_ends(f, lambda at, size: read_block(probe.mem, at, size))
    return probe.kept["stacks"]


def drawn_for(raw, at, code):
    """The gamepad of the player for whom the record at AT of the stack's end RAW was made, or None: what the function
    at CODE (DRAWS_FOR) gave the call that made it, which lies next to the place that call returns to."""
    words = struct.unpack_from("<%dI" % ((len(raw) - at) // 4), raw, at)
    return next((player for back, player in zip(words, words[1:]) if code <= back < code + DRAWS_MOST), None)


def find_records(probe, records, seconds):
    """Reads the ends of the game's stacks over and over for so many real SECONDS: ({the number of a record made for
    the probe's player: where it stood}, the readings). A record is there only while its marker is drawn, a small part
    of each picture's time, and the players of one screen have theirs in the same place, one after another. One thread
    draws them all: once the run has found a marker, only that thread's stack is read, which is many times quicker."""
    found, count, end = {}, 0, time.time() + seconds
    while time.time() < end and len(found) < len(records):
        count += 1
        for top in probe.kept.get("marked in") or stacks(probe):
            raw = read_block(probe.mem, top - STACK_READ, STACK_READ) or b""
            for n, (first, record) in enumerate(records):
                at = raw.find(record)
                before = raw[max(0, at - len(first)):max(0, at)]
                if (len(before) == len(first) and all(want in (None, byte) for want, byte in zip(first, before))
                        and drawn_for(raw, at, probe.at(DRAWS_FOR)) == probe.pad):
                    found[n] = top - STACK_READ + at
                    probe.kept["marked in"] = [top]
    return found, count


def watch_markers(probe, seconds):
    """For so many SECONDS: over which flags, bombs and balls the game draws a marker for the step's player. It
    builds the marker's record on its stack just before it draws it, once a picture, and the runner reads the stack as
    fast as it can: none is there where none is drawn. That proves nothing before the run has found its first marker."""
    me = player_at(probe)
    seen, looks, reads, asks, start = {}, 0, 0, {}, probe.tick
    while probe.tick < start + seconds * TICKS:
        got = read_game(probe.mem, probe.at)
        if not got or me not in got["players"]:
            break
        values, engine = settings_of(got)
        own, things = got["players"][me]["team"], []
        for thing, side, who in got["loose"]:
            carrier = got["players"][who]["team"] if who in got["players"] else None
            due = marker_due(engine, values[MARKS[engine]], side,
                             slot_state(probe, side)[0] if engine != ODDBALL else 0, carrier, own)
            asks.setdefault(thing, set()).add((side, due))
            things.append(thing)
        # (b0 and b1, the label's number, the place, then these four)
        first = [1, 0, None, None, 1, 0, 0, 0] + [None] * 12
        found, count = (find_records(
            probe, [(first, struct.pack("<3fi", MARK_HEIGHT[engine], 0.1, 0.0, thing)) for thing in things], 0.25)
                        if things else ({}, 0))
        for n in found:
            seen[things[n]] = seen.get(things[n], 0) + 1
        looks, reads = looks + 1, reads + count
        yield probe.ticks(2)
    known = "marked in" in probe.kept
    out = [("the things", "in the level", "%d in %d looks" % (len(asks), looks), bool(asks) and looks > 5)]
    for thing, those in sorted(asks.items(), key=lambda row: sorted(row[1])):
        side, due = min(those)
        count = seen.get(thing, 0)
        out.append(("the marker", "setting 0x%x at %d, %s: %s" % (
            MARKS[engine], values[MARKS[engine]], "the ball" if engine == ODDBALL else "nobody's" if side == NEUTRAL
                                                  else "its own side's" if side == own else "side %d's" % side,
            "shown" if due else "none"), "found in %d of %d looks, %d readings%s" % (
                count, looks, reads, "" if known or due else ", and none was found in this run before"),
                    len(those) == 1 and (count > 1 if due else known and not count)))
    probe.said(out)
