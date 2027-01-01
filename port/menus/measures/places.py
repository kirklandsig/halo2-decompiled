"""Check which vehicles and weapon stations appear at the map's places and how long they take to respawn.
Start with watch_map_places, which makes the reading for {variant places NAME}, and judge_map_places, which judges it.
read_places, rules_address and read_tag_numbers read the map's places and rules for the other measurements too."""
import collections
import struct

from measures.layout import (
    ENGINE, MAP_GLOBALS, OBJECTS, RULES_DATA, RULES_OBJECTS, RULES_TAG, SCENARIO, TICKS)
from measures.level_things import level_census, object_address
from measures.variant import FIELDS, VARIANT_AT, VARIANT_SIZE
from runner.facts import GAME_OPTIONS, VARIANT_ENGINE
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA

# the map's places for what comes back in a game (the scenario's, 0x90 bytes each), the engine's state of each
# (s_netgame_entry_state: the object, the seconds until the next, the seconds it was left alone) and the multiplayer
# globals' vehicles and weapon stations (c_engine_equipment::choose)
PLACES, PLACE_SIZE, STATES_AT, STATE_SIZE = 0x120, 0x90, 0x7dc, 8
PLACE_SECONDS, PLACE_KIND, PLACE_GROUP = 0xe, 0x14, 0x58
# Vehicle respawn and the first of seven consecutive choices by placement kind.
RESPAWN_AT, CHOICES_AT = FIELDS[0x4b][1], FIELDS[0x4c][1]
RULES_OBJECT_COUNT = 12
# A tag reference holds a four-byte group followed by a handle whose low 16 bits are the tag number.
REFERENCE_FORMAT = struct.Struct("<4xH2x")
COLLECTION_ENTRY = struct.Struct("<8xH6x")  # low 16 bits of the tag handle in a collection entry
PLACES_MOST = 100                                       # the engine's places
COLLECTIONS = b"cmti", b"chev"                          # the tags that name several things: of items, of vehicles
# one place: its number and kind, the SECONDS the map gives until the next thing, the tags of the things it NAMES, the
# tag of what STANDS there or None, and the seconds still to WAIT
MapPlace = collections.namedtuple("MapPlace", "index kind seconds names stands wait")
# The saved table omits the list of tags the map names.
SavedPlace = collections.namedtuple("SavedPlace", "index kind seconds stands wait")
# Allow PLACES_SLOW real seconds if the countdown fits PLACES_WATCH game seconds with slack.
PLACES_WATCH, PLACES_SLOW = 150.0, 220.0
# The host spreads placement checks over each second (game_engine_update_map_items).
# Wait for this many level ticks before reading unless PLACES_SLOW real seconds pass first.
PLACES_FILLED = 2 * TICKS
# how far from its time a wait may run out: the count is in whole seconds
CAME_SLACK = 3.0
COUNTDOWN_TOLERANCE_SECONDS = 2
# Placement kinds 1 to 5 are for vehicles, 6 and 7 for weapon stations. Settings 0x4c to 0x52 choose for them in turn.
# CHOICES maps each placement kind and setting value to an index in the multiplayer rules' object list.
# NOTHING leaves the place empty. ANY allows any numbered choice for that kind.
# A setting value missing from the table keeps the map's choice.
NOTHING, ANY = "nothing", "any"
_LIGHT, _HEAVY = {1: 0, 2: 0, 3: 1, 4: 6, 5: 5, 6: ANY, 7: NOTHING}, {1: 2, 2: 3, 3: ANY, 4: NOTHING}
_STATION = {1: 7, 2: 9, 3: 8, 4: 10, 5: ANY, 6: NOTHING}
CHOICES = {1: _LIGHT, 2: _LIGHT, 3: _HEAVY, 4: {1: 4, 2: 4, 3: ANY, 4: NOTHING}, 5: _HEAVY, 6: _STATION, 7: _STATION}


def rules_address(probe):
    """Follow the map's rules tag to its multiplayer data, or return None if unavailable."""
    world = read_word(probe.mem, probe.at(MAP_GLOBALS))
    rules = probe.tag(read_word(probe.mem, world + RULES_TAG)) if world else None
    return read_word(probe.mem, rules and rules + RULES_DATA)


def read_tag_numbers(mem, at, count):
    """Read the tag numbers in a block of COUNT references, or an empty list if the read fails."""
    raw = read_block(mem, at, count * REFERENCE_FORMAT.size)
    return [tag for (tag,) in REFERENCE_FORMAT.iter_unpack(raw or b"")]


def respawn_seconds(seconds, respawn):
    """Returns the seconds until a vehicle or weapon respawns under setting RESPAWN, or -1 for no respawn.
    SECONDS is the map's delay. Vehicles use setting 0x4b and weapons use 0x57 (game_engine_update_map_items)."""
    return {1: -1, 2: seconds >> 1, 3: seconds << 1}.get(respawn, seconds)


def wait_right(asks, seen, tick):
    """Check the longest countdown SEEN against the requested delay ASKS in seconds.
    The game subtracts one second as it starts a positive countdown. Accept that value or allow
    COUNTDOWN_TOLERANCE_SECONDS either way on the time left at TICK for a countdown begun with the level.
    For a negative ASKS, require a negative reading."""
    if asks < 0:
        return seen < 0
    return seen == asks - 1 or abs(asks - 1 - (tick or 0) // TICKS - seen) <= COUNTDOWN_TOLERANCE_SECONDS


def came_right(asks, tick):
    """Whether a wait of ASKS seconds that began with the level can have run out at TICK, give or take CAME_SLACK.
    A negative ASKS means that nothing comes back, so no TICK is right."""
    return asks >= 0 and abs(tick / TICKS - asks) <= CAME_SLACK


def read_saved_places(rows):
    """Return the ROWS of map_places as SavedPlace records again, after a table kept in JSON made plain lists of them."""
    return [SavedPlace(*row) for row in rows]


def judge_choices(places, objects, choices):
    """Return a verdict on the objects found at each kind of place in PLACES.
    The choices argument gives the variant's settings in order, starting with kind 1.
    The CHOICES table translates each setting into a choice from the rules' list OBJECTS,
    any listed choice for that kind, or an empty place.
    If the setting leaves the choice to the map, report how many places are empty without checking the objects."""
    out = []
    for kind in sorted(CHOICES):
        those = [p for p in places if p.kind == kind]
        value = choices[kind - 1]
        asked = CHOICES[kind].get(value)
        if not those:
            continue
        if asked is None:
            allowed, choice = None, "the map's own"
        elif asked == NOTHING:
            allowed, choice = [None], "nothing"
        elif asked == ANY:
            allowed = [objects[n] for n in CHOICES[kind].values() if n not in (ANY, NOTHING)]
            choice = "one of several"
        else:
            allowed, choice = [objects[asked]], "number %d of the rules' list" % asked
        wrong = sum(allowed is not None and p.stands not in allowed for p in those)
        empty = sum(p.stands is None for p in those)
        out.append(("places %d" % kind,
                    "setting 0x%x at %d: %s at %d places" % (0x4b + kind, value, choice, len(those)),
                    "%d empty, %s" % (empty, "as asked" if not wrong else "%d not as asked" % wrong), not wrong))
    return out


def judge_respawns(got, seconds):
    """Return the verdict on the respawn times, none where no countdown was seen. SECONDS gives each place's own time.
    Check the longest countdowns and the ticks when objects appear or empty countdowns restart."""
    waits = [(respawn_seconds(seconds[place], got["respawn"]), wait) for place, wait in got["waits"]]
    ended = {what: [(respawn_seconds(seconds[place], got["respawn"]), tick) for place, tick in got.get(what, [])]
             for what in ("came", "again")}

    def after(what, words):
        ticks = sorted(tick for _, tick in ended[what])
        return ("; %d %s, after %s s" % (len(ticks), words, ", ".join("%.1f" % (t / TICKS) for t in ticks)) if ticks
                else "")
    if not waits:
        return []
    asked = ", ".join("%s at %d" % ("never" if s < 0 else "%d s" % s, sum(w == s for w, _ in waits))
                      for s in sorted(set(w for w, _ in waits)))
    longest = ", ".join(map(str, sorted(set(w for _, w in waits))))
    others = "; %d places of other game types" % len(got["others"]) if got.get("others") else ""
    right = all(wait_right(a, b, got["tick"]) for a, b in waits) and all(
        came_right(a, t) for those in ended.values() for a, t in those)
    return [("respawn", "setting 0x4b at %d: %s" % (got["respawn"], asked),
             "the longest waits seen: " + longest + after("came", "came") +
             after("again", "ran out with nothing to place and began again") + others, right)]


def judge_map_places(got):
    """Return verdicts on vehicle and weapon station choices and their respawn times.
    Skip places marked for other game types when checking choices."""
    objects = got["objects"]
    if not got["places"] or len(objects) != RULES_OBJECT_COUNT:
        return [("vehicles", "a map with places for them", "none", False)]
    places, others = read_saved_places(got["places"]), got.get("others", [])
    return (judge_choices([p for p in places if p.index not in others], objects, got["choices"]) +
            judge_respawns(got, {p.index: p.seconds for p in places}))


def named_things(probe, group, tag):
    """Return the tag numbers of the things a place can hold, or an empty list if it names none or a read fails.
    GROUP is the kind of the place's own TAG. A kind in COLLECTIONS names several things. Any other is the thing itself."""
    if tag == -1:
        return []
    if group not in COLLECTIONS:
        return [tag & 0xffff]
    at = probe.tag(tag)
    count, data = read_word(probe.mem, at), read_word(probe.mem, at and at + 4)
    raw = read_block(probe.mem, data, count * COLLECTION_ENTRY.size) if count and count < 64 else None
    return [tag for (tag,) in COLLECTION_ENTRY.iter_unpack(raw or b"")]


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
        # A zero delay inherits the collection's delay, then defaults to 30 seconds (game_engine_get_item_spawn_time).
        if not seconds and tag != -1 and group in COLLECTIONS:
            at = probe.tag(tag)
            seconds, = struct.unpack("<h", read_block(probe.mem, at and at + 8, 2) or bytes(2))
        there, wait = struct.unpack_from("<ih", states, i * STATE_SIZE)
        at = object_address(probe.mem, objects, there)
        stands = read_word(probe.mem, at) if at else None
        out.append(MapPlace(i, kind, seconds or 30, named_things(probe, group, tag),
                            None if stands is None else stands & 0xffff, wait))
    return out


def map_places(probe):
    """The map's places for vehicles and weapon stations, as the table keeps them."""
    return [SavedPlace(p.index, p.kind, p.seconds, p.stands, p.wait) for p in read_places(probe, CHOICES)]


def watch_map_places(probe):
    """Record the initial placements and the longest countdown at each empty place.
    Record the first tick when an object appears (came) or the countdown restarts without one (again).
    On a map reset, game_engine_restart_map_items sets each host countdown to 1. Only active placements count down,
    so a place that stays at 1 goes in others. A countdown that rises has restarted only if an earlier wait was above 1:
    the first rise from the 1 of a reset is its start."""
    slow = probe.seconds(PLACES_SLOW, lambda: None)     # (a level that never gets so far is read as it is)
    yield lambda: slow() or probe.tick is not None and probe.tick >= PLACES_FILLED
    options = read_word(probe.mem, probe.at(GAME_OPTIONS))
    raw = read_block(probe.mem, options and options + VARIANT_AT, VARIANT_SIZE)
    data = rules_address(probe)
    listed = read_word(probe.mem, data and data + RULES_OBJECTS)
    objects = read_tag_numbers(probe.mem, listed, RULES_OBJECT_COUNT)
    places = map_places(probe)
    got = {"name": probe.name, "tick": probe.tick, "what": "places", "level": level_census(probe), "places": places,
           "bytes": raw[VARIANT_ENGINE:].hex() if raw else "", "respawn": raw[RESPAWN_AT] if raw else 0,
           "choices": list(raw[CHOICES_AT:CHOICES_AT + len(CHOICES)]) if raw else [],
           "objects": objects}
    waits = {p.index: {p.wait} for p in places if p.stands is None}
    last = {p.index: p.wait for p in places}
    came, again = {}, {}

    def see():
        for place in map_places(probe):
            if place.index in waits:
                waited = waits[place.index]
                waited.add(place.wait if place.stands is None else 0)
                if place.stands is not None:
                    came.setdefault(place.index, probe.tick)
                elif place.wait > last[place.index] >= 0 and max(waited - {place.wait}) > 1 and place.index not in came:
                    again.setdefault(place.index, probe.tick)
                last[place.index] = place.wait
    if waits:
        delays = (respawn_seconds(p.seconds, got["respawn"]) for p in places if p.index in waits)
        longest = max(max(delays) * 1.1 + 5, 20.0)
        # For longer countdowns, sample for up to PLACES_WATCH real seconds and judge the remaining time.
        if longest <= PLACES_WATCH:
            whole, limit = probe.ticks(longest * TICKS), PLACES_SLOW
        else:
            whole, limit = (lambda: False), PLACES_WATCH
        over = probe.seconds(limit, see)
        yield lambda: over() or whole() or len(came) + len(again) == len(waits)
    got["came"] = sorted([k, v] for k, v in came.items() if v is not None)
    got["again"] = sorted([k, v] for k, v in again.items() if v is not None)
    got["waits"] = sorted([k, max(v)] for k, v in waits.items() if v != {1})
    got["others"] = sorted(k for k, v in waits.items() if v == {1})
    probe.results.append(got)
