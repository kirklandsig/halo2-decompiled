"""Which scripts play one game together, and where each copy's steps lie on the clock that they share."""
from runner.scripts import expected_screen, script_settings

# a level begins about so many seconds after the A on a lobby's start entry
LEVEL_START_AFTER = 12.0


def game_groups(paths):
    """The scripts among PATHS that play together, a list for each group: those whose --online-loopback names the same
    bases, the n-th script of each base in one group (two pairs on one pair of tags run one after the other). A script
    with no base is a group of its own."""
    groups, seen = {}, {}
    for path in paths:
        bases = script_settings(path)[0].get("--online-loopback", [""])[-1].split(",")
        key = (path,)
        if bases != [""]:
            nth = seen[bases[0]] = seen.get(bases[0], 0) + 1
            key = (nth,) + tuple(sorted(bases))
        groups.setdefault(key, []).append(path)
    return list(groups.values())


def is_press_on(step, screen):
    return step["action"] in ("press", "tap") and expected_screen(step["note"]) == screen


def starts_game(step):
    return is_press_on(step, 0xe) and step["words"][0] == "a-button" and "on the start entry" in step["note"]


def group_clocks(scripts):
    """Each copy's steps on one clock, which begins with the first game's level. SCRIPTS is a list of {"steps",
    "offsets"} (read_steps, level_offsets), one a copy. A step before a script's level mark has the run's second less
    that level's; one after it counts from that copy's own level, which is a later one when the copy joined after the
    group's first A on a start entry. Gives (its level's second, {line: second}) for each script."""
    before = [s["time"] for x in scripts for s in x["steps"]
              if starts_game(s) and s["line"] not in x["offsets"] and s["time"] is not None]
    if not before:
        return [(0.0, {}) for _ in scripts]
    zero = min(before) + LEVEL_START_AFTER
    starts = sorted(x["offsets"][s["line"]] + LEVEL_START_AFTER for x in scripts for s in x["steps"]
                    if starts_game(s) and s["line"] in x["offsets"])
    clocks, ends = [None for _ in scripts], []      # ENDS: where a copy leaves a game's statistics
    joined = [max((s["time"] - zero for s in x["steps"] if s["line"] not in x["offsets"] and s["time"] is not None
                   and is_press_on(s, 0xd) and "joins" in s["note"]), default=None) for x in scripts]
    late = [at is not None and at > -LEVEL_START_AFTER for at in joined]
    # (first the copies that are in from the first game on, by whose ends the later ones' levels are known)
    for i in sorted(range(len(scripts)), key=lambda i: late[i]):
        steps, offsets, level = scripts[i]["steps"], scripts[i]["offsets"], 0.0
        if late[i]:
            # (it comes into the game that goes on, or after one that is over into the next)
            later = [second for second in starts if second > joined[i]]
            level = later[0] if later and any(end <= joined[i] for end in ends) else joined[i] + LEVEL_START_AFTER
        clock = {s["line"]: level + offsets[s["line"]] if s["line"] in offsets else s["time"] - zero for s in steps
                 if s["line"] in offsets or s["time"] is not None}
        clocks[i] = level, clock
        ends += [clock[s["line"]] for s in steps if s["line"] in clock and is_press_on(s, 0x10)]
    return clocks
