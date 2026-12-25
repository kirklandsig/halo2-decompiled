"""What the driver knows of each level of the campaign: a file for each from the second to the seventh, which it plays
by ways written down there, and one for the eighth to the fifteenth, whose ways it plans while the game runs.

A goal has one name in the whole campaign (a volume's number and its level's thousand, or a word), so the tables that a
level has by its goals are joined here, and the driver looks a goal up without asking for the level."""
from driver.levels import later, level3, level4, level5, level6, level7

WITH_WAYS = (level3, level4, level5, level6, level7)
BY_NUMBER = {3: level3, 4: level4, 5: level5, 6: level6, 7: level7}


def thousand(number):
    """What a level's goals that are volumes have before the volume's own number."""
    return 1000 * (number - 3)


def joined(name):
    """The levels' dicts of that name as one."""
    return {goal: value for level in WITH_WAYS for goal, value in getattr(level, name, {}).items()}


def gathered(name):
    """The levels' tuples of that name one after the other."""
    return tuple(value for level in WITH_WAYS for value in getattr(level, name, ()))


WAYS, LEADS, DWELL = joined("WAYS"), joined("LEADS"), joined("DWELL")
DOORS, COVER, SHELTER = joined("DOORS"), joined("COVER"), joined("SHELTER")
ARMS, ARMS_UNDER, RUN_DRY, NO_FLOOR = joined("ARMS"), joined("ARMS_UNDER"), gathered("RUN_DRY"), gathered("NO_FLOOR")
NEAR, HIGH, ONLY, ARMOURED, AMBUSH = (joined(name) for name in ("NEAR", "HIGH", "ONLY", "ARMOURED", "AMBUSH"))
DASH, RUSH, RUSH_DRY, NO_BACK, NO_SHOTS = joined("DASH"), joined("RUSH"), gathered("RUSH_DRY"), gathered("NO_BACK"), \
        gathered("NO_SHOTS")
TURNED_BACK, EDGES, NO_PEN, FIGHT_FOR = gathered("TURNED_BACK"), gathered("EDGES"), gathered("NO_PEN"), \
        gathered("FIGHT_FOR")
NO_HOP = gathered("NO_HOP")
FOR_BOTH = gathered("FOR_BOTH") + tuple(n for level in later.LEVELS.values() for n in level.get("both", ()))
