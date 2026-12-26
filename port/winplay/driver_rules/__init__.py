"""port/winplay/driver_rules: what port/play's driver does more than its own rules when it plays the Windows image.

Each module has a class, a Rule, whose methods stand before the driver's own and hand on to them by super(). with_rules()
makes a class of the driver's with those that fit it.

They are for the driver's later levels. s is the driver's own state there: "goal" the number of the goal it is at,
"later_step" how far it has come in that goal's list of steps, "actors" the units it reads, [(number, squad, team, place,
sight, strength)], and "rounds" what is left in the weapon in hand and in the other one."""

import functools
import math

ARM = 1.6                       # an enemy so near is struck at before the way goes on


class Rule:
    """What every rule says of itself. One whose USES or NEEDS the driver lacks, as in another version of it, is left out."""

    USES = ()               # the driver's methods it stands before or calls
    NEEDS = ()              # what it goes by of the driver's modules, such as "watches.POOL"
    WATCHES = ()            # the places of the game's memory it has read besides the driver's own
    parts = None            # the package of those modules (port/play/driver), as the copy of the driver that plays has them

    @classmethod
    def begin(cls, parts):
        """Changes the driver's tables where the rule has to; False where it has no use there after all."""
        return True


def has_part(parts, name):
    """Whether the driver's package has what NAME says."""
    nothing = object()
    return functools.reduce(lambda at, word: getattr(at, word, nothing), name.split("."), parts) is not nothing


def with_rules(driver, parts, rules):
    """The class DRIVER with those of RULES that fit it before it, the last of them first of all.
    PARTS is its package, whose tables the rules may change."""
    for rule in rules:
        if not issubclass(driver, rule) and all(hasattr(driver, n) for n in rule.USES) and \
                all(has_part(parts, n) for n in rule.NEEDS) and rule.begin(parts):
            driver = type(driver.__name__, (rule, driver), {"parts": parts})
    return driver


def step_at(driver, goal):
    """The step of a goal's list that the driver is at, or None: a goal that is a volume has no list."""
    level = None if goal is None or isinstance(goal, int) else driver.later_level()
    steps = level["waits"].get(goal) if level else None
    return steps[min(driver.s.get("later_step", {}).get(goal, (0,))[0], len(steps) - 1)] if steps else None


def goal_now(driver):
    """The goal the driver is at, or None before it plays."""
    return driver.goals[driver.s["goal"]] if "goal" in driver.s else None


def stand_still(driver, *more):
    """What waits in the script dropped, both sticks let go, and then the lines MORE."""
    driver.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", *more])


def at_arm(driver, pos, but=()):
    """Whether an enemy stands at arm's length, but for those of the squads BUT."""
    return any(driver.enemy(a[2]) and a[1] not in but and math.dist(a[3], pos) <= ARM for a in driver.s.get("actors") or ())


def leave_fight(driver, tick, why):
    """The driver's fight ended, if there is one, for the unit has something else to do: False, as its fight() says that."""
    if (driver.s.get("fight") or {}).get("on"):
        driver.fight_end(tick, why)
    return False


def no_way_back(driver):
    """The driver's way back for its shield dropped, and that forward again: False, as its shield() says that."""
    for k in ("retreat", "return"):
        driver.s.pop(k, None)
    return False
