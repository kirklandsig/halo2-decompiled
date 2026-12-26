"""Measure variant settings during editing and play, and check which changes the game keeps."""
from measures.level_things import level_census
from measures.places import judge_map_places, watch_map_places
from measures.variant import FIELDS, SHARED, VARIANT_AT, VARIANT_SIZE, values_of
from runner.facts import EDITED_VARIANT, GAME_OPTIONS, VARIANT_ENGINE
from runner.memory import read_block, read_word
from runner.screens import MANAGER


def judge_variant(got, results):
    """Check a saved variant against its starting settings, or a running variant against the saved or written values.
    RESULTS supplies the other readings for the same variant."""
    if got["what"] == "places":
        return judge_map_places(got)
    if got["what"] == "puts":
        return [("game variant", "setting 0x%x at %d, put there by the runner" % (setting, value),
                 "%d, where the menus had %d" % (after, before), after == value)
                for setting, value, before, after in got.get("puts", [])]
    now = values_of(got["bytes"])
    if got["what"] == "begins":
        return []
    matches = [r for r in results if r.get("variant") == got["variant"] and
               r.get("what") in {"kept": ("begins",), "plays": ("kept", "puts")}[got["what"]]]
    before = values_of(matches[-1]["bytes"]) if matches else None if got["what"] == "kept" else got.get("before")
    if before is None:
        return [("game variant", "a reading before", "none", False)]
    before = dict((int(k), v) for k, v in before.items())
    if got["what"] == "kept":
        same = [k for k in now if before.get(k) == now[k]]
        asked = "each of its %d settings another value" % len(now)
        if set(SHARED) <= set(same):        # (a path plays the shared pages on one type only)
            same = [k for k in same if k not in SHARED]
            asked = "each of its %d settings but the shared pages' %d another value" % (len(now), len(SHARED))
        return [("game variant", asked, "every one has" if not same else
                 "the same as before: " + " ".join("0x%x" % k for k in same), not same)]
    other = [k for k in sorted(set(now) | set(before)) if before.get(k) != now.get(k)]
    return [("game variant", "the %d settings as they were kept" % len(before), "every one" if not other else
             ", ".join("0x%x %s, not %s" % (k, now.get(k), before.get(k)) for k in other), not other)]


def variant_measurement(probe):
    """Record the edited or running variant without pressing buttons. A puts step writes and reads back
    each hexadecimal setting-value pair. A places step watches the map instead."""
    _, what, name = probe.name.split()[:3]
    yield lambda: True
    if what == "places":
        yield from watch_map_places(probe)
        return
    if what == "plays":
        options = read_word(probe.mem, probe.at(GAME_OPTIONS))
        at = options and options + VARIANT_AT
    else:
        at = probe.at(MANAGER)
        at = at and at + EDITED_VARIANT
    puts = []
    for pair in probe.name.split()[2:] if what == "puts" else []:
        setting, value = (int(x, 16) for x in pair.split("-"))
        kind, offset = FIELDS[setting][:2]
        field, size = at and at + offset, {"byte": 1, "word": 2, "long": 4, "bit": 4}[kind]
        before = after = int.from_bytes(read_block(probe.mem, field, size) or b"", "little")
        if len(FIELDS[setting]) > 2:            # A third field gives the bit number in a shared 32-bit value.
            bit = 1 << FIELDS[setting][2]
            probe.put(field, (before | bit if value else before & ~bit).to_bytes(size, "little"))
            after = int.from_bytes(read_block(probe.mem, field, size) or b"", "little")
            before, after = bool(before & bit), bool(after & bit)
        else:
            probe.put(field, value.to_bytes(size, "little"))
            after = int.from_bytes(read_block(probe.mem, field, size) or b"", "little")
        puts.append([setting, value, int(before), int(after)])
    raw = read_block(probe.mem, at, VARIANT_SIZE)
    census = level_census(probe) if what == "plays" else None
    if raw:
        probe.results.append({"level": census, "name": probe.name, "tick": probe.tick, "what": what, "variant": name,
                             "bytes": raw[VARIANT_ENGINE:].hex()})
        if puts:
            probe.results[-1]["puts"] = puts
