"""Which scripts play one game together, and where each copy's steps lie on the clock that they share."""
from runner.screens import GAMES_LIST, POSTGAME_RESULTS, SESSION_LOBBY
from runner.scripts import expected_screen, script_settings

# a level begins about so many seconds after the A on a lobby's start entry
LEVEL_START_AFTER = 12.0


def game_groups(paths):
    """Group the scripts in PATHS that play together. Return one list per group.
    Each script lists its own network port base first in --online-loopback, then the other copies' bases.
    Count scripts separately for each first base. Group scripts with the same count and the same set of bases.
    This lets two pairs of scripts reuse the same pair of tags in successive games.
    A script with no base forms its own group."""
    groups, seen = {}, {}
    for path in paths:
        # Group by spelling. An empty value stands alone here, but bases_of must reject it as a port number.
        loopback = script_settings(path)[0].get("--online-loopback", [""])[-1]
        key = (path,)
        if loopback:
            bases = loopback.split(",")
            nth = seen[bases[0]] = seen.get(bases[0], 0) + 1
            key = (nth,) + tuple(sorted(bases))
        groups.setdefault(key, []).append(path)
    return list(groups.values())


def is_press_on(step, screen):
    return step["action"] in ("press", "tap") and expected_screen(step["note"]) == screen


def starts_game(step):
    """Return True for a press of A on the lobby's start entry."""
    return (is_press_on(step, SESSION_LOBBY) and step["words"][0] == "a-button"
            and "on the start entry" in step["note"])


def last_join(script, group_start):
    """Return the last join time on the group clock before this copy's level mark, or None."""
    return max((step["time"] - group_start for step in script["steps"]
                if step["line"] not in script["offsets"] and step["time"] is not None
                and is_press_on(step, GAMES_LIST) and "joins" in step["note"]), default=None)


def group_clocks(scripts):
    """Return (level start, {line: second}) for each copy on a clock starting at the group's first level.
    If no copy has a timed lobby start press outside its level offsets, return (0.0, {}) for each copy.
    Each script supplies steps from read_steps and offsets from level_offsets. Before the level mark,
    subtract the group's start from script time. After the mark, count from this copy's own level start,
    which can be later if it joined after the first press of A on the lobby's start entry."""
    before = [s["time"] for x in scripts for s in x["steps"]
              if starts_game(s) and s["line"] not in x["offsets"] and s["time"] is not None]
    if not before:
        return [(0.0, {}) for _ in scripts]
    group_start = min(before) + LEVEL_START_AFTER
    starts = sorted(x["offsets"][s["line"]] + LEVEL_START_AFTER for x in scripts for s in x["steps"]
                    if starts_game(s) and s["line"] in x["offsets"])
    clocks, ends = [None for _ in scripts], []      # ENDS holds timed statistics presses from copies processed so far
    joined = [last_join(script, group_start) for script in scripts]
    late = [at is not None and at > -LEVEL_START_AFTER for at in joined]
    # (On this clock the first A on the start entry is at -LEVEL_START_AFTER, so a copy that joins after it is late. The
    # copies that are in from the first game on come first: by their ends the later ones' levels are known.)
    for i in sorted(range(len(scripts)), key=lambda i: late[i]):
        steps, offsets, level = scripts[i]["steps"], scripts[i]["offsets"], 0.0
        if late[i]:
            # A late copy joins the game in progress unless the results show it must wait for the next game.
            level = joined[i] + LEVEL_START_AFTER
            if any(end <= joined[i] for end in ends):
                level = next((second for second in starts if second > joined[i]), level)
        clock = {}
        for step in steps:
            line = step["line"]
            if line in offsets:
                clock[line] = level + offsets[line]
            elif step["time"] is not None:
                clock[line] = step["time"] - group_start
        clocks[i] = level, clock
        ends += [clock[s["line"]] for s in steps if s["line"] in clock and is_press_on(s, POSTGAME_RESULTS)]
    return clocks
