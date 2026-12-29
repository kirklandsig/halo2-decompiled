"""port/checks/states_compare.py: what two plays of states.py have to say of each other. The lines that
host/states.cpp writes after every tick are held against each other, and so are two whole states, whose words are named by
the table, the record and the place in it. It plays nothing.
"""

import collections
import struct


# --------------------------------------------------------- the lines of a run

def read_states(path):
    """A run's lines: (the columns' names, {tick: the line's words}). The tick is the first column: the game's own tick, and
    100,000 more for each beginning after the first (a level, or a return to a checkpoint). A line cut short by the run's
    end is left out."""
    lines = [line.rstrip("\n").split("\t") for line in open(path)]
    if not lines or lines[0][0] != "tick":
        raise ValueError("%s has no line of names" % path)
    return lines[0], {int(w[0]): w for w in lines[1:] if len(w) == len(lines[0])}


def part(a, b):
    """Where two runs part: (the ticks both have, {column: (the first tick that differs, how many do)})."""
    names, first = a
    if b[0] != names:
        raise ValueError("the two runs have not the same tables")
    second = b[1]
    ticks = sorted(set(first) & set(second))
    found = collections.OrderedDict()
    for i, name in enumerate(names[1:], 1):
        differ = [t for t in ticks if first[t][i] != second[t][i]]
        if differ:
            found[name] = (differ[0], len(differ))
    return ticks, found


BEGINNING = 100000          # the first column: a level's beginnings, or its returns to a checkpoint, and the tick


def by_level(a, b):
    """For each level that both runs played: (its map's number, the ticks both have, and for the random seed and for the
    objects' places the first of them that differs, counted from the level's start, and how many do, or None)."""
    names, first = a
    second = b[1]
    if not {"map", "seed", "places"} <= set(names):
        return []
    at = {name: names.index(name) for name in ("map", "seed", "places")}
    found = collections.OrderedDict()
    for t in sorted(set(first) & set(second)):
        row = found.setdefault(first[t][at["map"]], [0, None, None])
        for i, name in enumerate(("seed", "places"), 1):
            if first[t][at[name]] != second[t][at[name]]:
                row[i] = (row[i][0], row[i][1] + 1) if row[i] else (row[0] + 1, 1)
        row[0] += 1
    return [(level,) + tuple(row) for level, row in found.items()]


# the tables of what is only seen and heard: every picture and every sound writes them, so no two runs agree in them, and
# a pair that does by chance would lay a difference at the compiler's door
SEEN = {"lights", "decals", "decal_vertex_cache", "cached_object_render_states", "particles", "particle_system",
        "particle_emitter", "particle_location", "effect", "effect_location", "contrail", "contrail_point",
        "cloth", "cluster_light_reference", "light_cluster_reference", "object_looping_sounds", "vocalization_records"}


def compare(a, b, again=None):
    """Compares the runs a and b of two builds. again is a second run of a's build: what differs between those two is not
    the compiler's doing. Returns (the summary's lines, {column: the first tick that differs}). The second value has only
    the columns that differ between the builds alone, without those of SEEN. It is {"tick": 0} when a and b have no tick in
    common."""
    ticks, found = part(a, b)
    if not ticks:
        return ["states: the two runs have no tick in common"], {"tick": 0}
    noise = dict(part(a, again)[1] if again else {})
    seen = {name: found.pop(name) for name in SEEN & set(found)}
    seen.update({name: noise.pop(name) for name in SEEN & set(noise)})
    own = collections.OrderedDict((n, t[0]) for n, t in sorted(found.items(), key=lambda x: x[1]) if n not in noise)
    lines = ["states: %d ticks in both builds' runs, %d columns: %d the same all through, %d of what is only seen and heard "
             "differ, %d others differ between runs of one build too, %d differ between the builds alone" % (
                 len(ticks), len(a[0]) - 1, len(a[0]) - 1 - len(set(found) | set(noise) | set(seen)), len(seen), len(noise),
                 len(own))]
    for name in own:
        lines.append("  BUILDS %s: from tick %d, in %d ticks" % ((name,) + found[name]))
    for name, (tick, count) in sorted(noise.items(), key=lambda x: x[1]):
        lines.append("  runs   %s: from tick %d, in %d ticks" % (name, tick, count))
    if seen:
        lines.append("  seen   " + ", ".join(sorted(seen)))
    own_runs = {row[0]: row[2:] for row in by_level(a, again)} if again else {}
    for level, count, seed, places in by_level(a, b):
        words = ["%s from its tick %d, in %d ticks" % ((what,) + where)
                 for what, where in (("the random seed", seed), ("the objects' places", places)) if where]
        lines.append("  level %s: %d ticks in both builds' runs: %s%s" % (
            level, count, "; ".join(words) or "the same random seed and objects' places",
            " (one build's two runs part there too)" if any(own_runs.get(level, ())) else ""))
    return lines, own


# ------------------------------------------------- the fields of a whole state

# A table's head is s_record_pool (include/base/data_array.h). It is HEAD bytes long, and the records follow it. It has the name at
# 0, the number of records at 0x20, the size of a record at 0x24, MARK at MARK_AT and the address of the records at 0x44.
MARK = 0x64407440           # in the head of every table (include/base/data_array.h), at MARK_AT
MARK_AT = 0x2c
HEAD = 0x4c
OBJECT_MOST = 0x4000        # no object is longer
OBJECT_LAST = 0x1000        # and how much of the last one in the heap is looked at

Table = collections.namedtuple("Table", "name head records size begin")
Object = collections.namedtuple("Object", "at record kind")


def word(state, at):
    return struct.unpack_from("<I", state, at)[0]


def tables_of(state):
    """The tables of a whole state, by the mark in their heads: (the address the state had in memory, [Table])."""
    heads = [at - MARK_AT for at in range(MARK_AT, len(state) - 3, 4)
             if word(state, at) == MARK and at - MARK_AT + HEAD <= len(state)]
    # a table's records follow its head, so each table names the same address
    votes = collections.Counter(word(state, head + 0x44) - (head + HEAD) for head in heads)
    base = votes.most_common(1)[0][0] if votes else 0
    found = []
    for head in heads:
        name = state[head:head + 0x20].split(b"\0")[0].decode("latin1")
        table = Table(name, head, word(state, head + 0x20), word(state, head + 0x24), word(state, head + 0x44) - base)
        if 0 <= table.begin <= table.begin + table.records * table.size <= len(state):
            found.append(table)
    return base, found


def objects_of(state, base, table):
    """The objects that the records of their table lead to, in the order in which they lie in their heap: [Object].
    A record is s_object_header_datum (include/objects/object_datum.h): 0 in its first two bytes when it is free, the object's kind
    at 3 and the object's address at 8."""
    found = []
    for record in range(table.records):
        entry = table.begin + record * table.size
        at = word(state, entry + 8) - base
        if struct.unpack_from("<H", state, entry)[0] and 0 <= at < len(state):
            found.append(Object(at, record, state[entry + 3]))
    return sorted(found)


def owners(state, tables, objects):
    """{a word's number in the state: (the name of what it belongs to, the record's number, the place in the record)}"""
    owner = {}
    for table in tables:
        for at in range(table.head, table.head + HEAD, 4):
            owner[at // 4] = (table.name + "'s head", 0, at - table.head)
        for at in range(table.begin, table.begin + table.records * table.size, 4):
            owner[at // 4] = (table.name, (at - table.begin) // table.size, (at - table.begin) % table.size)
    for this, following in zip(objects, objects[1:] + [None]):
        end = min(following.at if following else this.at + OBJECT_LAST, this.at + OBJECT_MOST, len(state))
        for at in range(this.at, end - 3, 4):
            owner.setdefault(at // 4, ("an object of type %d" % this.kind, this.record, at - this.at))
    return owner


def play_first(place):
    """The order of a place (its table's name, where in a record): the play's tables, what lies in no table, what is only
    seen and heard."""
    table = place[0].removesuffix("'s head").replace(" ", "_")
    return 2 if table in SEEN else 1 if place[0] == "in no table" else 0


def fields(a, b, again=None, most=60):
    """The lines that name the fields in which two whole states of one tick differ, but for those in which the first
    build's second run differs from its first. The numbers in them are the port's own runs' values."""
    states = (a, b, a if again is None else again)
    count = min(len(state) for state in states) // 4
    a, b, _ = states = [state[:count * 4] for state in states]
    one, two, three = (struct.unpack("<%dI" % count, state) for state in states)
    base, tables = tables_of(a)
    objects, lines = [], []
    for table in tables:
        if table.name == "object":
            objects = objects_of(a, base, table)
            if objects != objects_of(b, base, table):
                lines.append("  the objects themselves are not the same ones, or do not lie at the same places")
    owner, places = owners(a, tables, objects), collections.OrderedDict()
    for w in range(count):
        if one[w] != two[w] and one[w] == three[w]:
            name, record, at = owner.get(w, ("in no table", 0, w * 4))
            places.setdefault((name, at), []).append((w, record))
    by_chance = "" if again is None else "; %d more differ between runs of one build" % sum(x != y for x, y in zip(one, three))
    lines.insert(0, "fields: %d of the state's %d words differ, at %d kinds of place%s" % (
        sum(len(found) for found in places.values()), count, len(places), by_chance))
    for (name, at), found in sorted(places.items(), key=lambda item: play_first(item[0]))[:most]:
        w, record = found[0]
        lines.append("  %s +0x%x, %d times, first in record %d: %08x and %08x (as floats %.7g and %.7g)" % (
            name, at, len(found), record, one[w], two[w],
            *(struct.unpack("<f", struct.pack("<I", value))[0] for value in (one[w], two[w]))))
    if len(places) > most:
        lines.append("  and %d more kinds of place" % (len(places) - most))
    return lines
