"""Combine the route and combat tables for campaign levels 3 to 7.
Level 2 follows a gamepad script with help from level2.py. Levels 8 to 15 use later.py and plan routes during play.

Each goal has a unique name or number. Numeric goals add the level's offset to the trigger volume number,
so the driver can look up a goal without knowing its level."""
from driver.levels import later, level3, level4, level5, level6, level7

WITH_WAYS = (level3, level4, level5, level6, level7)
FIRST_LEVEL, GOALS_A_LEVEL = 3, 1000        # the first level with numeric goals, and how far apart two levels' goals are
BY_NUMBER = dict(enumerate(WITH_WAYS, start=FIRST_LEVEL))


def thousand(number):
    """Return the offset added to a level's volume numbers, starting at 0 for level 3 and 1000 for level 4."""
    return GOALS_A_LEVEL * (number - FIRST_LEVEL)


def level_of(offset):
    """Return the number of the level that has this offset (thousand)."""
    return offset // GOALS_A_LEVEL + FIRST_LEVEL


def volume_number(goal):
    """Return a numeric goal's trigger volume, without the level's offset."""
    return goal % GOALS_A_LEVEL


def joined(name):
    """The levels' dicts of that name as one."""
    return {goal: value for level in WITH_WAYS for goal, value in getattr(level, name, {}).items()}


def gathered(name):
    """The levels' tuples of that name one after the other."""
    return tuple(value for level in WITH_WAYS for value in getattr(level, name, ()))


WAYS, LEADS, DWELL = joined("WAYS"), joined("LEADS"), joined("DWELL")
DOORS, COVER, SHELTER, CROUCHED = joined("DOORS"), joined("COVER"), joined("SHELTER"), gathered("CROUCHED")
ARMS, ARMS_UNDER, RUN_DRY, NO_FLOOR = joined("ARMS"), joined("ARMS_UNDER"), gathered("RUN_DRY"), gathered("NO_FLOOR")
NEAR, HIGH, ONLY, ARMOURED, AMBUSH = (joined(name) for name in ("NEAR", "HIGH", "ONLY", "ARMOURED", "AMBUSH"))
DASH, RUSH, RUSH_DRY, NO_BACK = joined("DASH"), joined("RUSH"), gathered("RUSH_DRY"), gathered("NO_BACK")
NO_PASSING_SHOTS = gathered("NO_PASSING_SHOTS")
TURNED_BACK, EDGES, NO_PEN, FIGHT_FOR = gathered("TURNED_BACK"), gathered("EDGES"), gathered("NO_PEN"), \
        gathered("FIGHT_FOR")
NO_HOP, HURRY = gathered("NO_HOP"), gathered("HURRY")
FOR_BOTH = gathered("FOR_BOTH") + tuple(n for level in later.LEVELS.values() for n in level.get("both", ()))
