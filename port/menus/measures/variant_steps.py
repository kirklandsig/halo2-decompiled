"""Measure variant settings during editing and play, and check which changes the game keeps.
Start with variant_measurement, which makes the reading for {variant WHAT NAME}, and judge_variant, which judges it.
WHAT is begins, kept, plays, places or puts. For puts, NAME is the first setting-value pair.
See docs/measuring.md ("A player's settings")."""
from measures.level_things import level_census
from measures.places import judge_map_places, watch_map_places
from measures.variant import FIELDS, SHARED, VARIANT_AT, VARIANT_SIZE, values_of
from runner.facts import EDITED_VARIANT, GAME_OPTIONS, VARIANT_ENGINE
from runner.memory import read_block, read_word
from runner.screens import MANAGER


def previous_settings(got, results):
    """Return the settings to compare with GOT, or None if no matching settings are available.
    Take the last matching reading in RESULTS for the same variant. Match "kept" with "begins"
    and other readings with "kept" or "puts". Only "plays" can fall back to a saved run."""
    sources = ("begins",) if got["what"] == "kept" else ("kept", "puts")
    matches = [r for r in results if r.get("what") in sources and r.get("variant") == got["variant"]]
    if matches:
        return values_of(matches[-1]["bytes"])
    if got["what"] == "plays" and got.get("before") is not None:
        # JSON keys from a previous run are strings.
        return {int(k): v for k, v in got["before"].items()}
    return None


def compare_played_variant(now, before):
    """Check the running variant against the saved settings, including any missing or extra settings."""
    other = [k for k in sorted(set(now) | set(before)) if before.get(k) != now.get(k)]
    return [("game variant", "the %d settings as they were kept" % len(before), "every one" if not other else
             ", ".join("0x%x %s, not %s" % (k, now.get(k), before.get(k)) for k in other), not other)]


def judge_variant(got, results):
    """Return the checks for one variant measurement.
    Check map placements for places and each setting written by the runner for puts.
    A begins reading supplies the starting values and has no checks of its own.
    Compare the edited variant before the save press with its starting settings.
    Compare a running variant with the last matching kept or puts reading, falling back to saved settings.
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
    before = previous_settings(got, results)
    if before is None:
        return [("game variant", "a reading before", "none", False)]
    if got["what"] == "kept":
        same = [k for k in now if before.get(k) == now[k]]
        asked = "each of its %d settings another value" % len(now)
        if set(SHARED) <= set(same):        # (a path plays the shared pages on one type only)
            same = [k for k in same if k not in SHARED]
            asked = "each of its %d settings but the shared pages' %d another value" % (len(now), len(SHARED))
        return [("game variant", asked, "every one has" if not same else
                 "the same as before: " + " ".join("0x%x" % k for k in same), not same)]
    return compare_played_variant(now, before)


def put_setting(probe, at, setting, value):
    """Write one variant setting and return its values before and after the write."""
    kind, offset = FIELDS[setting][:2]
    field = at and at + offset
    size = {"byte": 1, "word": 2, "long": 4, "bit": 4}[kind]

    before = read_word(probe.mem, field, size) or 0
    if kind == "bit":
        bit = 1 << FIELDS[setting][2]
        written = before | bit if value else before & ~bit
    else:
        written = value
    probe.put(field, written.to_bytes(size, "little"))
    after = read_word(probe.mem, field, size) or 0
    if kind == "bit":
        return int(bool(before & bit)), int(bool(after & bit))
    return before, after


def variant_measurement(probe):
    """Record the edited or running variant without pressing buttons. A puts step writes and reads back
    each hexadecimal setting-value pair. A places step also watches the map."""
    words = probe.name.split()
    _, what, variant_key = words[:3]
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
    if what == "puts":
        # The first pair doubles as the key for the reading.
        for pair in words[2:]:
            setting, value = (int(x, 16) for x in pair.split("-"))
            before, after = put_setting(probe, at, setting, value)
            puts.append([setting, value, before, after])
    raw = read_block(probe.mem, at, VARIANT_SIZE)
    census = level_census(probe) if what == "plays" else None
    if raw:
        probe.results.append({"level": census, "name": probe.name, "tick": probe.tick, "what": what,
                              "variant": variant_key, "bytes": raw[VARIANT_ENGINE:].hex()})
        if puts:
            probe.results[-1]["puts"] = puts
