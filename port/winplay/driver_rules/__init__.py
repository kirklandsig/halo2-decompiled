"""port/winplay/driver_rules: what port/play's driver does more than its own rules when it plays the Windows image.

Each module has a class whose methods stand before the driver's own and hand on to them by super(). with_rules() makes a
class of the driver's with those that fit it. A rule says by USES and NEEDS which methods of the driver and which names of
its module it goes by; one that finds them missing, as in another version of the driver, is left out.

They are for the driver's later levels. s is the driver's own state there: "goal" the number of the goal it is at,
"later_step" how far it has come in that goal's list of steps, "actors" the units it reads, [(number, squad, team, place,
sight, strength)], and "rounds" what is left in the weapon in hand and in the other one."""


def with_rules(driver, names, rules):
    """The class DRIVER with those of RULES that fit it before it, the last of them first of all. NAMES: what its module has."""
    for rule in rules:
        if not issubclass(driver, rule) and all(hasattr(driver, n) for n in rule.USES) and \
                all(n in names for n in rule.NEEDS) and rule.begin(names):
            driver = type(driver.__name__, (rule, driver), {"module_names": names})
    return driver


def insert_goals(later, level, goals):
    """The GOALS of a level in the driver's table of the later levels, whose list of all goals follows."""
    later.LEVELS[level]["goals"] = tuple(goals)
    later.ALL_GOALS = tuple(g for one in later.LEVELS.values() for g in one["goals"])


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
