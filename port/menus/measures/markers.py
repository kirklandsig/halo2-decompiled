"""Whether the game draws its marker over a flag, a bomb or a ball, read off the end of its stack."""
import struct
import time

from measures.carrying import taken_by_team
from measures.game import (
    ARMED, ASSAULT, CTF, FLAG_AWAY, NEUTRAL, ODDBALL, read_game_and_player, settings_of, slot_state)
from measures.layout import TICKS
from runner.memory import read_block

# the setting that says where a type's things are marked, how high over the thing the marker stands
# (ctf_build_objective_marker, marker_build_for_item)
MARKS = {CTF: 0x3a, ASSAULT: 0x43, ODDBALL: 0x2f}
BALL_ALWAYS, BALL_UNCARRIED = 0, 1
FLAG_DROPPED, FLAG_ALWAYS, FLAG_WHEN_AWAY = 0, 1, 2
BOMB_ALWAYS, BOMB_DROPPED, BOMB_WHEN_ARMED = 0, 1, 2
MARK_NEVER = 3  # Flags and bombs only.
MARK_HEIGHT = {CTF: 0.8, ASSAULT: 0.1, ODDBALL: 0.1}
# how much of a stack's end is read; how large a piece of memory with threads' records may be
STACK_READ, RECORDS_MOST = 0x8000, 0x200000
# how many looks a second of the game must have had, for the game runs on while a busy PC keeps the runner waiting; and
# how many real seconds the runner goes on for them
LOOKS_LEAST, LOOKS_WAIT = 4, 60
# the function that has a game's type draw its marks for one player of the screen (draw_player_hud's only caller), and
# more bytes than it is long
DRAWS_FOR, DRAWS_MOST = "game_engine_render_hud_for_player", 0x40


def marker_due(engine, value, side, state, carrier, own):
    """Whether draw_player_hud should show the objective marker to team OWN under setting VALUE.
    SIDE is the owning team, neutral slot or ball number. STATE holds its flags and CARRIER is the carrier's team or None.
    A team is never shown a marker over what one of its own players carries. Otherwise VALUE means:
    a ball: 0 always, 1 while nobody carries it, else never;
    team OWN's own flag: 0 while it lies away from home, 1 always, 2 while it is away from home, 3 never;
    another team's bomb: 0 always, 1 while it lies away from home, 2 while it is armed, 3 never;
    a neutral flag or bomb that nobody carries: never with 3, else always;
    a neutral one that another team carries: a flag with 1 or 2, a bomb with 0, or with 2 while it is armed.
    Another team's flag and team OWN's own bomb are marked whatever VALUE is."""
    if engine == ODDBALL:
        return value == BALL_ALWAYS and carrier != own or value == BALL_UNCARRIED and carrier is None
    if carrier == own:
        return False                # (a teammate's marker can show the carried item instead)
    if side == NEUTRAL:
        if carrier is None:
            return value != MARK_NEVER
        away = True  # A carried neutral flag counts as away even without FLAG_AWAY.
    else:
        if taken_by_team(engine, side, own):
            return True                 # The opposing team's flag or the viewer's own team's bomb.
        away = bool(state & FLAG_AWAY)
    dropped = away and carrier is None
    if engine == CTF:
        return value == FLAG_ALWAYS or value == FLAG_DROPPED and dropped or value == FLAG_WHEN_AWAY and away
    return (value == BOMB_ALWAYS or value == BOMB_DROPPED and dropped
            or value == BOMB_WHEN_ARMED and bool(state & ARMED))


def stack_ends(lines, look):
    """Return sorted stack tops from /proc/PID/maps LINES and the memory reader LOOK(address, size).
    Linux labels the main stack [stack]. For Windows threads, look for a record at a page boundary
    with the stack top at +4, a lower stack address at +8 and the record's own address at +0x18.
    Search only writable mappings of up to RECORDS_MOST bytes that have no name (a sixth word in the line)."""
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
    """Return the running game's stack top addresses in order. Save them for the rest of this run."""
    if "stacks" not in probe.kept:
        with open("/proc/%s/maps" % probe.mem.name.split("/")[2]) as f:
            probe.kept["stacks"] = stack_ends(f, lambda at, size: read_block(probe.mem, at, size))
    return probe.kept["stacks"]


def drawn_for(raw, at, code):
    """Estimate the local user index for the marker at offset AT in RAW, or return None.
    Treat the first word from CODE through CODE + DRAWS_MOST - 1 as a return address in DRAWS_FOR.
    Take the next word as the user argument."""
    words = struct.unpack_from("<%dI" % ((len(raw) - at) // 4), raw, at)
    return next((user for back, user in zip(words, words[1:]) if code <= back < code + DRAWS_MOST), None)


def find_records(probe, user, records, seconds):
    """Scan the game's stacks for markers drawn for local USER for up to SECONDS of real time.
    Each entry in RECORDS pairs a prefix pattern with an exact byte string that follows it.
    None in the prefix matches any byte. Return ({record index: address of the exact byte string},
    scan count). Markers exist briefly, and local players reuse the same stack space.
    Once a match identifies the drawing thread, later scans check only its stack."""
    found, count, end = {}, 0, time.time() + seconds
    while time.time() < end and len(found) < len(records):
        count += 1
        for top in probe.kept.get("marked in") or stacks(probe):
            raw = read_block(probe.mem, top - STACK_READ, STACK_READ) or b""
            for n, (first, record) in enumerate(records):
                at = raw.find(record)
                before = raw[max(0, at - len(first)):max(0, at)]
                if (len(before) == len(first) and all(want in (None, byte) for want, byte in zip(first, before))
                        and drawn_for(raw, at, probe.at(DRAWS_FOR)) == user):
                    found[n] = top - STACK_READ + at
                    probe.kept["marked in"] = [top]
    return found, count


def watch_markers(probe, seconds):
    """Check the player's objective markers against the variant for SECONDS of game time.
    Keep sampling longer if needed to reach a total of SECONDS times LOOKS_LEAST looks,
    up to LOOKS_WAIT real seconds from the start for the extra looks.
    Each object must keep the same side and expected visibility throughout the readings.
    A visible marker must appear in more than one sample. A missing marker counts as evidence
    only once this run has found the drawing thread."""
    seen, looks, reads, asks, start, late = {}, 0, 0, {}, probe.tick, probe.now + LOOKS_WAIT
    while probe.tick < start + seconds * TICKS or looks < seconds * LOOKS_LEAST and probe.now < late:
        got, me = read_game_and_player(probe)
        if me is None:
            break
        values, engine = settings_of(got)
        player = got["players"][me]
        own, things = player["team"], []
        for thing, side, who in got["objectives"]:
            carrier = got["players"][who]["team"] if who in got["players"] else None
            due = marker_due(engine, values[MARKS[engine]], side,
                             slot_state(probe, side)[0] if engine != ODDBALL else 0, carrier, own)
            asks.setdefault(thing, set()).add((side, due))
            things.append(thing)
        # Match s_hud_marker through its position. None skips an unknown byte or a coordinate byte.
        # The packed suffix holds base height, maximum lift, screen height offset and object index.
        first = [1, 0, None, None, 1, 0, 0, 0] + [None] * 12
        records = [(first, struct.pack("<3fi", MARK_HEIGHT[engine], 0.1, 0.0, thing)) for thing in things]
        found, count = find_records(probe, player["local"], records, 0.25) if records else ({}, 0)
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
