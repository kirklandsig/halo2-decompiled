"""The driver's options (run.py's --drive-opt NAME=VALUE), and the file of ways that one of them names."""
from driver import levels
from driver.levels import later
from driver.menus import MENU_DIFFICULTIES, MENU_WAYS

DEFAULTS = {
    # ---- where the run begins
    # the way through the menus, each press made once its screen is up: one of MENU_WAYS, optionally followed
    # by a colon and a difficulty
    "menus": "",
    "players": 2,           # how many go by "shared" or "shared-kept", each on a gamepad of its own: 2, 3 or 4
    "resume": -1,           # goal to start at from a save or the level list (-1 for the usual start)
    "skip": 1,              # press A to skip closing scenes through level seven, level six's opening scenes,
                            # level seven's core and flight scenes and, with menus, the first scenes (0: watched)
    # With held script lines and a timed start the driver can answer the look tests and walk to the control,
    # the lift and volume 3. With 0 it sends all the held lines as the second level begins.
    "level2": 1,
    # ---- saves
    # try to pause, quit, save the last checkpoint and go on from it once per goal, at that goal or soon after
    "save_at": "",
    "save_by": 0.0,         # try to save during play from this second of the run on (0 disables it)
    # ---- the way
    "hints": 1,             # follow known routes (0 tries a straight walk before a grid search)
    "ways": "",             # a file of ways that replaces the known ways for the volumes it names (read_ways)
    "cell": 1.0,            # width of a search grid cell in world units
    "avoid": ((20.7, -13.9, 2.5),),         # (x, y, radius) from the start. Avoid these cells unless they are goals.
    "jump": 43,             # allow a jump retry on a blocked grid step from this goal on (0 disables it)
    "face": 46,             # from this goal on the walk may turn the view toward the next step
    "ride": 1,              # drive the vehicles on the way (0: skip the road's boarding rules)
    "take": 1,              # allow trips for weapons when low on rounds or with a free left hand
    # ---- the fight; port/winplay's rule for the weapons sets those of distance and count by the weapon in hand
    "fight": 1,             # 0 skips fights but still allows shots in passing
    "fight_range": 9.0,     # usual range to consider enemies for a fight after a recent hit
    "fight_near": 4.0,      # usual range to start a fight even without a hit
    "step_away": 2.2,       # may step back from one this close or closer
    "melee": 1.5,           # a blow at one this near
    "charge": 4,            # full bursts without much damage before the unit may close for a blow
                            # Empty weapons can bypass the count. Zero disables the charge.
    "dry": 4,               # full bursts without damage before the unit may pass a target (0 skips this test)
}


def read_ways(path):
    """Read a route file in the format of port/winplay's ways/level-way.txt. Return (ways, avoid).
    Each `way N` line gives x y z triples relative to the start of play. Keep only (x, y) and append
    the points to ways[N] in file order. Each `avoid N x y radius` line adds (x, y, radius) to one
    list for all volumes. Ignore its N and all other kinds of lines."""
    ways, avoid = {}, []
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            words = raw.split("#")[0].split()
            if not words or words[0] not in ("way", "avoid"):
                continue
            try:
                volume, *numbers = int(words[1]), *(float(x) for x in words[2:])
            except (ValueError, IndexError):
                raise ValueError("%s line %d: not a way or an avoid line" % (path, number))
            if words[0] == "avoid":
                if len(numbers) != 3:
                    raise ValueError("%s line %d: an avoid line is: avoid N x y radius" % (path, number))
                avoid.append(tuple(numbers))
            elif not numbers or len(numbers) % 3:
                raise ValueError("%s line %d: a way's places are x y z in threes" % (path, number))
            else:
                ways.setdefault(volume, []).extend(zip(numbers[::3], numbers[1::3]))
    return ways, avoid


def read_goal(value):
    """A goal by its name or its number."""
    named = value in later.ALL_GOALS or any(value in level.GOALS for level in levels.WITH_WAYS)
    return value if named else int(value)


def read_option(name, value):
    """One option's value from its word; ValueError for a bad value, OSError for an unreadable file of ways."""
    if name == "save_at":
        return ",".join(str(read_goal(x.strip())) for x in value.split(",") if x.strip())
    if name == "menus":
        way, _, difficulty = value.partition(":")
        if value and (way not in MENU_WAYS or difficulty not in ("",) + MENU_DIFFICULTIES):
            raise ValueError("menus takes %s, and a difficulty after a colon" % ", ".join(MENU_WAYS))
        return value
    if name == "players" and value not in ("2", "3", "4"):
        raise ValueError("players takes 2, 3 or 4")
    if name == "ways":
        if value:
            read_ways(value)                # (a file that cannot be read is refused before the run)
        return value
    if name == "avoid":
        places = tuple(tuple(float(x) for x in part.split(",")) for part in value.split("/") if part)
        if any(len(place) != 3 for place in places):
            raise ValueError("avoid takes x,y,radius places split by /")
        return places
    if name == "resume":
        return read_goal(value)
    return type(DEFAULTS[name])(value)


def parse_opts(words):
    """--drive-opt NAME=VALUE words over DEFAULTS."""
    opts = dict(DEFAULTS)
    for word in words or ():
        name, equals, value = word.partition("=")
        if not equals or name not in DEFAULTS:
            raise ValueError("not a driver option: %r (options: %s)" % (word, ", ".join(sorted(DEFAULTS))))
        opts[name] = read_option(name, value)
    return opts
