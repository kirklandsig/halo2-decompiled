"""port/winplay/driver_rules: what port/play's driver does more than its own rules on the campaign's later levels.

Each module has a class, a Rule, whose methods stand before the driver's own and hand on to them by super(). with_rules()
makes a class of the driver's with those that fit it.

s is the driver's own state: "goal" the index in driver.goals of the goal it is at (goal_now() gives the goal itself, a number
or a name), "later_step" how far it has come in that goal's list of steps, "actors" the units it reads, each an Actor of
driver/enemies.py, and "rounds" the total ammunition in both hands and the largest count in any other weapon.
driver/state.py lists the driver's own keys, and KEYS those that the rules add."""

import functools
import math

ARM = 1.6                       # an enemy this near counts as being within arm's reach

# For each key the rules add to s, give the module that writes it and the value it holds.
# Times are in game ticks unless stated otherwise, as in driver/state.py.
# port/play/tests/driver_state.py compares this list with the code.
KEYS = {
    # ---- armored enemies
    "armored": ("armoured", "the squads found armored, for the level"),
    "armored_at": ("armoured", "{(goal, squad)}: what was put into the driver's own table of them for that"),
    "hard_left": ("armoured", "{an enemy's record: what was left of it at the last look}, of those squads"),
    "unhurt": ("armoured", "{an enemy's record: {n, left, t}}: the blows in a row that took nothing from it"),
    "at_armor": ("armoured", "True while the driver's fight is with one, by the rule's own numbers"),
    "ran_past": ("armoured", "the tick the last run past one began"),
    "bomb": ("armoured", "the Grenade to go to, None for none"),
    "bomb_walk": ("armoured", "{to, last, least}: the straight walk to it, and how near that came"),
    "bomb_way": ("armoured", "(its handle, the tick the way to it began)"),
    "bombs_went": ("armoured", "{a grenade's handle: the tick it was come to or given up}"),
    "bombs_looked": ("armoured", "the tick grenades were last looked for"),
    # ---- weapons that lie about
    "loose": ("arms, stretches", "the Weapon to go to, None for none"),
    "loose_way": ("arms", "(its handle, the tick the way to it began)"),
    "loose_went": ("arms", "{a weapon's handle: the tick it was gone to or given up}"),
    "loose_tried": ("arms", "{a weapon's handle: the first tick it was chosen in the current record}. A search with ammunition "
                            "starts a new record. A search without it keeps recent choices."),
    "loose_said": ("arms", "the weapon that the log was last told of"),
    "looked_round": ("arms", "the tick weapons were last looked for"),
    # ---- the car of the ninth level's last fight
    "reads_now": ("boarding", "what the last look read"),
    "car_since": ("boarding", "the tick since when the car is in reach, not there while it is not"),
    "chief_said": ("boarding", "(tick, body and shield) of the one on it, as last told"),
    # ---- the game's request for a checkpoint
    "request": ("checkpoint", "the Request as last read"),
    "keeping": ("checkpoint", "{since, free, back, went}: the stop for it, the last tick with nobody in the way or on the "
                              "way back, the places forward again, and whether it has gone back"),
    "gave_up_at": ("checkpoint", "the tick the unit went on though the game still waited"),
    "went_for": ("checkpoint", "(the request's tick, the tick) of the last way back for one"),
    "keeps_asked_at": ("checkpoint", "the tick the rule was last asked by shield(), so that fight() does not ask again"),
    "saw_unit_at": ("checkpoint", "{an enemy's record: the tick it last saw the unit}"),
    "carried_at": ("checkpoint", "the tick something last carried the unit"),
    "rode_at": ("checkpoint", "the tick something last carried it along faster than it walks"),
    "height": ("checkpoint", "(tick, height) of the unit at the last look"),
    "ride_mark": ("checkpoint", "(tick, place) that its way since then is measured from"),
    # ---- the runs through a level
    "clearing": ("stretches", "{goal, since, last, beyond}: the wait before a goal until nobody is near"),
    # ---- the fifteenth level's last fight
    "climbing": ("last_fight", "{places, at}: the way out from under the walkway, and the place gone to now"),
    "climb_until": ("last_fight", "the tick its jump ends"),
    "leap_until": ("last_fight", "the tick a jump over a block ends"),
    "way_round": ("last_fight", "the way round the ring, 1 or -1"),
    "other_way": ("last_fight", "(tick, way): until then it goes that way round, past what held it"),
    "ring_at": ("last_fight", "(tick, place, jumps): where it stands on the ring since then, None while it stands to look"),
    "at_floor": ("last_fight", "the unit's place on the round floor, None off it"),
    "chief_still_since": ("last_fight", "(tick, position) when the last opponent began standing still"),
    "window_open": ("last_fight", "whether the opponent could be hurt, as last told"),
    "floor_told_at": ("last_fight", "the tick the log was last told of both places"),
}


class Rule:
    """What every rule says of itself. One whose USES or NEEDS the driver lacks, as in another version of it, is left out."""

    USES = ()               # the driver's methods it stands before or calls
    NEEDS = ()              # what it goes by of the driver's modules, such as "watches.POOL"
    WATCHES = ()            # the places of the game's memory it has read besides the driver's own
    parts = None            # the package of those modules (port/play/driver), as the copy of the driver that plays has them

    @classmethod
    def begin(cls, parts):
        """Prepare the driver's tables if needed and return True to include the rule.
        Return False if the rule does not apply to this driver."""
        return True


def has_part(parts, name):
    """Whether the driver's package has what NAME says."""
    nothing = object()
    return functools.reduce(lambda at, word: getattr(at, word, nothing), name.split("."), parts) is not nothing


def with_rules(driver, parts, rules):
    """Return the driver class with the rules it supports.
    Skip rules already present, rules with missing requirements and rules whose begin() returns False.
    The last rule added gets the first call. Each super() continues through the rules toward the original driver.
    PARTS is the driver's package. The rules may change its tables."""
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
    """Drop pending steps for this pad except releases of past presses. Center both sticks and send MORE."""
    driver.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", *more])


def at_arm(driver, pos, but=()):
    """Whether an enemy stands at arm's length, but for those of the squads BUT."""
    return any(driver.enemy(a.team) and a.squad not in but and math.dist(a.place, pos) <= ARM for a in driver.s.get("actors") or ())


def leave_fight(driver, tick, why):
    """End any active fight because the unit has something else to do.
    Return False from fight() so the driver can continue with another action."""
    if (driver.s.get("fight") or {}).get("on"):
        driver.fight_end(tick, why)
    return False


def no_way_back(driver):
    """Cancel the retreat to recover the shield and the return trip.
    Return False from shield() so the driver can continue with another action."""
    for k in ("retreat", "return"):
        driver.s.pop(k, None)
    return False
