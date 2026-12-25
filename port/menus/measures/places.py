"""The places a map has for vehicles and weapons: what stands at each, against what the variant asks for there."""
import collections
import struct

from measures.layout import (
    ENGINE, HEADER_SIZE, MAP_GLOBALS, OBJECTS, RULES_DATA, RULES_OBJECTS, RULES_TAG, SCENARIO, TICKS)
from measures.level_things import level_census
from measures.variant import VARIANT_AT, VARIANT_SIZE
from runner.facts import GAME_OPTIONS, VARIANT_ENGINE
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA

# the map's places for what comes back in a game (the scenario's, 0x90 bytes each), the engine's state of each
# (s_netgame_entry_state: the object, the seconds until the next, the seconds it was left alone) and the multiplayer
# globals' vehicles and weapon stations (c_engine_equipment::choose)
PLACES, PLACE_SIZE, STATES_AT, STATE_SIZE = 0x120, 0x90, 0x7dc, 8
PLACE_SECONDS, PLACE_KIND, PLACE_GROUP = 0xe, 0x14, 0x58
RESPAWN_AT, CHOICES_AT = 0xcc, 0xcd                     # in the variant: setting 0x4b, and 0x4c and on by kind of place
PLACES_MOST = 100                                       # the engine's places
COLLECTIONS = b"cmti", b"chev"                          # the tags that name several things: of items, of vehicles
# one place: its number and kind, the SECONDS the map gives until the next thing, the tags of the things it NAMES, the
# tag of what STANDS there or None, and the seconds still to WAIT
MapPlace = collections.namedtuple("MapPlace", "index kind seconds names stands wait")
# the longest watch of them in seconds; and as long as a watch for waits no longer than that may take, on a machine
# where the game runs slower than the clock (a measurement has PROBE_MOST)
PLACES_WATCH, PLACES_SLOW = 150.0, 220.0
# how far from its time a wait may run out: the count is in whole seconds
CAME_SLACK = 3.0
# what each value of a kind's setting puts there, by its place in that list:
# a number, NOTHING, or ANY of those before it; a value not named leaves the map's own
NOTHING, ANY = "nothing", "any"
_LIGHT, _HEAVY = {1: 0, 2: 0, 3: 1, 4: 6, 5: 5, 6: ANY, 7: NOTHING}, {1: 2, 2: 3, 3: ANY, 4: NOTHING}
_STATION = {1: 7, 2: 9, 3: 8, 4: 10, 5: ANY, 6: NOTHING}
CHOICES = {1: _LIGHT, 2: _LIGHT, 3: _HEAVY, 4: {1: 4, 2: 4, 3: ANY, 4: NOTHING}, 5: _HEAVY, 6: _STATION, 7: _STATION}


def respawn_seconds(seconds, respawn):
    """The seconds until the next vehicle, of a place whose map gives it
    SECONDS, with setting 0x4b at RESPAWN (game_engine_update_map_items); -1 is never."""
    return {1: -1, 2: seconds >> 1, 3: seconds << 1}.get(respawn, seconds)


def wait_right(asks, seen, tick):
    """Whether SEEN, the longest wait of an empty place, is what a wait of ASKS
    seconds shows (game_engine_update_map_items takes the first second off as it sets it):
    a whole one that began in the watch, or what is left at the game's TICK of
    the one the level began with."""
    if asks < 0:
        return seen < 0
    return seen == asks - 1 or abs(asks - 1 - (tick or 0) // TICKS - seen) <= 2


def came_right(asks, tick):
    """Whether a wait that ran out at the level's TICK was one of ASKS seconds, which the level began with."""
    return asks >= 0 and abs(tick / TICKS - asks) <= CAME_SLACK


def judge_map_places(got):
    """What stands at each of the map's places against the settings."""
    out, objects = [], got["objects"]
    if not got["places"] or len(objects) != 12:
        return [("vehicles", "a map with places for them", "none", False)]
    others = got.get("others", [])
    for kind in sorted(CHOICES):
        those = [p for p in got["places"] if p[1] == kind and p[0] not in others]
        value = got["choices"][kind - 1]
        asked = CHOICES[kind].get(value)
        if not those:
            continue
        may = {None: None, NOTHING: [None], ANY: [objects[n] for n in CHOICES[kind].values() if n not in (ANY, NOTHING)]
               }.get(asked, [objects[asked]] if asked not in (None, NOTHING, ANY) else None)
        other = [p for p in those if may is not None and p[3] not in may]
        out.append(("places %d" % kind, "setting 0x%x at %d: %s at %d places" % (
            0x4b + kind, value, "the map's own" if may is None else "nothing" if asked == NOTHING else "one of several"
                                if asked == ANY else "number %d of the rules' list" % asked,
            len(those)), "%d empty, %s" % (sum(p[3] is None for p in those),
                                           "as asked" if not other else "%d not as asked" % len(other)),
                    not other))
    seconds = dict((p[0], p[2]) for p in got["places"])
    waits = [(respawn_seconds(seconds[place], got["respawn"]), wait) for place, wait in got["waits"]]
    ended = {what: [(respawn_seconds(seconds[place], got["respawn"]), tick) for place, tick in got.get(what, [])]
             for what in ("came", "again")}

    def after(what, words):
        ticks = sorted(tick for _, tick in ended[what])
        return ("; %d %s, after %s s" % (len(ticks), words, ", ".join("%.1f" % (t / TICKS) for t in ticks)) if ticks
                else "")
    if waits:
        out.append(("respawn", "setting 0x4b at %d: %s" % (got["respawn"], ", ".join(
            "%s at %d" % ("never" if s < 0 else "%d s" % s, sum(w == s for w, _ in waits))
            for s in sorted(set(w for w, _ in waits)))), "the longest waits seen: %s" % ", ".join(
                map(str, sorted(set(w for _, w in waits)))) + after("came", "came") + after(
                    "again", "ran out with nothing to place and began again") + (
                    "; %d places of other game types" % len(others) if others else ""),
                    all(wait_right(a, b, got["tick"]) for a, b in waits) and all(
                        came_right(a, t) for those in ended.values() for a, t in those)))
    return out


def named_things(probe, group, tag):
    """The tags of what a place's own TAG of the kind GROUP names: the thing itself, or a collection's things."""
    if tag == -1:
        return []
    if group not in COLLECTIONS:
        return [tag & 0xffff]
    at = probe.tag(tag)
    count, data = read_word(probe.mem, at), read_word(probe.mem, at and at + 4)
    raw = read_block(probe.mem, data, count * 0x10) if count and count < 64 else None
    return [struct.unpack_from("<i", raw, i * 0x10 + 8)[0] & 0xffff for i in range(count)] if raw else []


def read_places(probe, kinds):
    """The map's places whose kind is one of KINDS, a MapPlace each."""
    scenario, engine = read_word(probe.mem, probe.at(SCENARIO)), read_word(probe.mem, probe.at(ENGINE))
    count = min(read_word(probe.mem, scenario and scenario + PLACES) or 0, PLACES_MOST)
    data = read_word(probe.mem, scenario and scenario + PLACES + 4)
    raw = read_block(probe.mem, data, count * PLACE_SIZE) if count else None
    states = read_block(probe.mem, engine and engine + STATES_AT, count * STATE_SIZE) if count else None
    pool = read_word(probe.mem, probe.at(OBJECTS))
    objects = read_word(probe.mem, pool and pool + POOL_DATA)
    out = []
    for i in range(count if raw and states and objects else 0):
        kind, = struct.unpack_from("<b", raw, i * PLACE_SIZE + PLACE_KIND)
        if kind not in kinds:
            continue
        seconds, = struct.unpack_from("<h", raw, i * PLACE_SIZE + PLACE_SECONDS)
        group, tag = struct.unpack_from("<4si", raw, i * PLACE_SIZE + PLACE_GROUP)
        if not seconds and tag != -1 and group in COLLECTIONS:
            at = probe.tag(tag)
            seconds, = struct.unpack("<h", read_block(probe.mem, at and at + 8, 2) or bytes(2))
        there, wait = struct.unpack_from("<ih", states, i * STATE_SIZE)
        at = there != -1 and read_word(probe.mem, objects + (there & 0xffff) * HEADER_SIZE + 8)
        stands = read_word(probe.mem, at) if at else None
        out.append(MapPlace(i, kind, seconds or 30, named_things(probe, group, tag),
                            None if stands is None else stands & 0xffff, wait))
    return out


def map_places(probe):
    """The map's places for vehicles and weapon stations, as the table keeps them: [place, kind, seconds, the tag of
    what stands there or None, the seconds until the next]."""
    return [[p.index, p.kind, p.seconds, p.stands, p.wait] for p in read_places(probe, CHOICES)]


def watch_map_places(probe):
    """The places as they are, and for each empty one the longest wait
    seen and the level's tick at which it ran out: something stands there
    then, or, where neither the map nor the variant names a thing for the
    place, the game places nothing and begins the wait again
    (game_engine_create_map_item). The watch lasts as long as the longest wait can be,
    or until every wait has run out. The game begins each place's wait at 1
    (game_engine_restart_map_items) and counts it down only for the places its game type
    uses, so one that stays at 1 is not the game's."""
    options = read_word(probe.mem, probe.at(GAME_OPTIONS))
    raw = read_block(probe.mem, options and options + VARIANT_AT, VARIANT_SIZE)
    rules = read_word(probe.mem, probe.at(MAP_GLOBALS))
    rules = probe.tag(read_word(probe.mem, rules + RULES_TAG)) if rules else None
    data = read_word(probe.mem, rules and rules + RULES_DATA)
    listed = read_block(probe.mem, read_word(probe.mem, data and data + RULES_OBJECTS), 12 * 8)
    first = map_places(probe)
    got = {"name": probe.name, "tick": probe.tick, "what": "places", "level": level_census(probe), "places": first,
           "bytes": raw[VARIANT_ENGINE:].hex() if raw else "", "respawn": raw[RESPAWN_AT] if raw else 0,
           "choices": list(raw[CHOICES_AT:CHOICES_AT + 7]) if raw else [],
           "objects": [struct.unpack_from("<i", listed, i * 8 + 4)[0] & 0xffff for i in range(12)] if listed else []}
    waits, came, again = dict((p[0], {p[4]}) for p in first if p[3] is None), {}, {}
    last = dict((p[0], p[4]) for p in first)

    def see():
        for place, _, _, stands, wait in map_places(probe):
            if place in waits:
                waits[place].add(wait if stands is None else 0)
                if stands is not None:
                    came.setdefault(place, probe.tick)
                elif wait > last[place] >= 0 and max(waits[place] - {wait}) > 1 and place not in came:
                    again.setdefault(place, probe.tick)
                last[place] = wait
    if waits:
        longest = max(max(respawn_seconds(p[2], got["respawn"]) for p in first if p[0] in waits) * 1.1 + 5, 20.0)
        # the waits go by the game's ticks; one too long to be seen whole is judged by what is left of it
        whole = probe.ticks(longest * TICKS) if longest <= PLACES_WATCH else lambda: False
        over = probe.seconds(PLACES_SLOW if longest <= PLACES_WATCH else PLACES_WATCH, see)
        yield lambda: over() or whole() or len(came) + len(again) == len(waits)
    got["came"] = sorted([k, v] for k, v in came.items() if v is not None)
    got["again"] = sorted([k, v] for k, v in again.items() if v is not None)
    got["waits"] = sorted([k, max(v)] for k, v in waits.items() if v != {1})
    got["others"] = sorted(k for k, v in waits.items() if v == {1})
    probe.results.append(got)
