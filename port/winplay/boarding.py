"""port/winplay/boarding.py: the fight that is won by boarding, for port/play's driver.

The ninth level ends with an opponent that floats round the hall on a car of
its own, and guards come without an end as long as it is there. By the level's
script the fight is won when a player sits on the car and the opponent has no
strength left but what it cannot lose: the script looks every 30 ticks, for 150
after it has seen the player there. Then the player is thrown off, and a new
opponent comes, whole again. So it is won in one ride or not at all.
The driver boards the car well enough, but it struck every 40 ticks and every
other time with a grenade, and between two rides it fought every guard in reach
until its weapons were dry. add() puts the car first: as long as it is low and
near the unit goes to it, through its guards and with a falling shield, and
strikes only at one at arm's length. On the car it strikes as fast as the game
takes it. While the car is away the driver fights as it does elsewhere, and with
nothing in hand it fetches a weapon that lies about (arms.py).
On the way there the unit first beats everybody near it, below the ramp and
again before the volume from which on the guards do not end: the level makes a
checkpoint there once nobody is left. The rest of the way it runs, and fights
only what holds it up and a pair with blades that no run gets past.
A few places of the eleventh to the thirteenth level are here too, for the same
two rules serve there: PAST is where the unit runs and fights only what holds it
up, AWAIT where it lets a group come before it takes the step that brings the next.

Python 3, standard library only.
"""

import math

LEVEL = 112                     # the ninth level: its count of trigger volumes
GOAL = "board9"                 # the driver's name for the ninth level's last fight
BEFORE, FOOT = 6080, "foot9"    # the ramp up to it has rails: from beside its foot the driver's way led against their end
FOOT_AT = (-9.0, 128.4, 18.4)
CLEAR = (FOOT, 6082,            # before these the unit beats everybody near first: behind the second one they do not end,
         9075, 9018, 9047,      # and before these of the twelfth level each step brings more of them
         10027)                 # and the thirteenth's hall asks for its one checkpoint as the unit comes in
AWAIT = {9075: (377.3, -172.2, -9.9), 9018: (384.5, -172.9, -9.9), 9047: (393.5, -172.0, -8.7)}     # those of the twelfth are
AWAIT_MOST = 1800               # waited for here, a step back: a unit that went after them met the next ones with the first. Of 18
                                # lives 14 took the first step so; of 12 that waited twice as long, and for a whole shield, one did
CLEAR_NEAR, CLEAR_HIGH = 14.0, 4.0
CLEAR_FOR, CLEAR_MOST = 90, 5400    # nobody for so many ticks is enough, and so many without that too
ENDLESS = 280                   # the script that sends them from then on: once it runs there is nothing to wait for
PAST = (8042, 8045, "back11", 10033, 11055, 6089)   # to the last of these, the hall, past them all; to those of the eleventh level
                                # through the fire of guns that are out of the unit's reach, there and back; and through the
BELOW = {10033: 40.0}           # thirteenth's yard, which lies below this height, where every unit that stayed to fight was lost. The
                                # fourteenth's last room is over once a player is through it, whoever is left there
STEP = "board"                  # and the word of its step in the driver's lists
FAR, UP, DOWN = 9.0, 2.4, 2.0   # so far off, and so far above or below the unit, the car is in reach
ARM = 1.6                       # a guard so near is struck at before the way goes on
BLADES, BLADES_NEAR = 149, 5.5  # but this squad, a pair with blades before the hall, is fought where one of it is so near
HELD = 40                       # on the way to the hall only by a unit that has come no farther for so many ticks
GIVE_UP = 400                   # ticks the car may be in reach and not be boarded before the guards count again
PAUSE = 200                     # and so many until it is tried again
BLOW = 14                       # ticks between two presses for a blow on the car


def step_now(driver):
    """The step of the level's list the driver is at, if it is the last fight's boarding; else None."""
    s = driver.s
    level = driver.later_level() if s.get("later") and "goal" in s else None
    goal = driver.goals[s["goal"]] if level else None
    steps = level["waits"].get(goal) if goal == GOAL else None
    if not steps:
        return None
    step = steps[min(s.get("later_step", {}).get(goal, (0,))[0], len(steps) - 1)]
    return step if step[0] == STEP else None


def chief(driver, pos):
    """The opponent on the car: (where the middle of it is, its body and shield or None), or None."""
    step, reads = step_now(driver), driver.s.get("reads_now")
    if step is None or reads is None or pos is None:
        return None
    got = [(driver.middle_of_actor(reads, a), a[5] if len(a) > 5 else None)
           for a in driver.s.get("actors") or () if a[1] in step[1]]
    return min(got, key=lambda c: math.dist(c[0], pos)) if got else None


def in_reach(pos, place):
    """Whether a car at a place can be walked up to and boarded from here."""
    return math.dist(place[:2], pos[:2]) <= FAR and -DOWN <= place[2] - pos[2] <= UP


def cleared(driver, tick, pos, goal):
    """Whether nobody has been left near the unit for a while, or it has been at this goal for too long."""
    s = driver.s
    c = s.get("clearing")
    if not c or c["goal"] != goal or c["last"] > tick:
        c = s["clearing"] = {"goal": goal, "since": tick, "last": tick}
    if any(driver.enemy(a[2]) and math.dist(a[3][:2], pos[:2]) <= CLEAR_NEAR and abs(a[3][2] - pos[2]) <= CLEAR_HIGH
           for a in s.get("actors") or ()):
        c["last"] = tick
    return tick - c["last"] >= CLEAR_FOR or tick - c["since"] >= (AWAIT_MOST if goal in AWAIT else CLEAR_MOST) or \
        goal == CLEAR[1] and bool((s.get("later_threads") or {}).get(ENDLESS))


def blades(driver, pos):
    """Whether a pair with blades waits near the unit before the hall. No run gets past them: they are as fast as it is, and
    two blows of theirs are its end. They are fought by the driver's own rules, ways back and all; the level makes a
    checkpoint once they are beaten."""
    s = driver.s
    return driver.goals[s["goal"]] == PAST[-1] and not driver.dry() and any(
        a[1] == BLADES and math.dist(a[3], pos) <= BLADES_NEAR for a in s.get("actors") or ())


def past(driver, pos):
    """Whether the unit is on a stretch that it runs."""
    s = driver.s
    goal = driver.goals[s["goal"]] if s.get("later") and "goal" in s else None
    return goal in PAST and pos[2] < BELOW.get(goal, math.inf)


def held(driver, tick):
    """Whether a guard at arm's length is struck at: not on the way to the hall, as long as the unit gets on."""
    s = driver.s
    if driver.goals[s["goal"]] not in PAST:
        return True
    way = s.get("later_way") or {}
    return bool(way.get("best")) and tick - way["best"][2] >= HELD


def tell(driver, tick, pos, one):
    """The opponent's strength to the log, as it changes."""
    s, left = driver.s, one[1]
    was = s.get("chief_said")
    if left is not None and (was is None or was[0] > tick or tick - was[0] >= 15 and abs(left - was[1]) >= 0.05 or tick - was[0] >= 300):
        s["chief_said"] = (tick, left)
        driver.log("t%d the one on the car: %.2f of body and shield, %.1f away and %+.1f high%s" % (
            tick, left, math.dist(one[0][:2], pos[:2]), one[0][2] - pos[2], ", the unit on it" if s.get("seat") else ""))


def now(driver, tick, pos):
    """Whether the unit goes on and does nothing else at this tick: it is on the way to the hall, or the car is in reach,
    and has not been for so long without a boarding that something holds the unit."""
    s, one = driver.s, chief(driver, pos)
    if past(driver, pos):
        return not blades(driver, pos)
    if s.get("seat") or one is None or not in_reach(pos, one[0]):
        s.pop("car_since", None)
        return False
    since = s.get("car_since")
    if since is None or since > tick or tick - since > GIVE_UP + PAUSE:
        since = s["car_since"] = tick
    return tick - since <= GIVE_UP


def add(driver, names=None):
    """The rule put into a driver's class; names: the module it is from, whose list of levels then has the volumes on the
    way to the hall count as soon as the unit is in them. False where it has it already, or knows no such step."""
    used = ("later_sample", "later_level", "later_board", "fight", "fight_end", "shield", "restored", "take", "enemy",
            "middle_of_actor", "dry", "later_walk", "later_hunt", "later_go", "later_stop", "passed")
    if getattr(driver, "boards_first", False) or not all(hasattr(driver, n) for n in used):
        return False
    own = dict((n, getattr(driver, n)) for n in ("later_sample", "later_walk", "later_board", "fight", "shield", "restored", "take"))
    driver.boards_first = True
    level = getattr((names or {}).get("later"), "LEVELS", {}).get(LEVEL)
    if level is not None and FOOT not in level["goals"] and BEFORE in level["goals"]:
        i = level["goals"].index(BEFORE) + 1
        level["goals"] = tuple(level["goals"][:i]) + (FOOT,) + tuple(level["goals"][i:])
        level["waits"][FOOT] = (("fall", FOOT_AT + (1.5,), ("near", FOOT_AT, 0.5), ("ticks", 600)),)
        names["later"].ALL_GOALS = tuple(g for lv in names["later"].LEVELS.values() for g in lv["goals"])

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        self.s["reads_now"] = reads
        one = chief(self, pos) if tick is not None else None
        if one:
            tell(self, tick, pos, one)
        return own["later_sample"](self, seconds, tick, reads, scripts, pos, fw)

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        at = AWAIT.get(goal)
        # (a unit that a checkpoint has put far beyond the place does not go back there)
        if goal in CLEAR and not (at and math.dist(at, pos) > CLEAR_NEAR) and not cleared(self, tick, pos, goal):
            if at and math.dist(at, pos) > 1.0:
                self.later_go(seconds, tick, reads, pos, fw, ("await", goal), {"point": at})
            elif at or not self.later_hunt(seconds, tick, reads, pos, fw, CLEAR_NEAR):
                self.later_stop()
            return
        if goal == FOOT and pos[2] > FOOT_AT[2] + 1.0:
            self.later_stop()                   # (up the ramp after the last of them)
            self.passed(seconds, tick, pos, "it is up already")
            return
        own["later_walk"](self, seconds, tick, reads, pos, fw, goal)

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        s = self.s
        if step_now(self) is None or not s.get("seat"):
            return own["later_board"](self, seconds, tick, reads, pos, fw, squads)
        on = s.get("later_on")
        if not on or on > tick:
            s["later_on"] = tick
            self.log("%.1f s t%d: on the car, seat %d, at %s" % (seconds, tick, s["seat"]["seat"], self.where(pos)))
        if not 0 <= tick - s.get("blow_at", -1000) < BLOW:
            s["blow_at"] = tick
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press b-button 4t"])

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s, step = self.s, step_now(self)
        if step and s.get("seat"):
            # (nothing but the blows, whoever fires at it: it has five seconds)
            if (s.get("fight") or {}).get("on"):
                self.fight_end(tick, "on the car")
            return False
        beside = any(self.enemy(a[2]) and math.dist(a[3], pos) <= ARM for a in s.get("actors") or () if not step or a[1] not in step[1])
        if now(self, tick, pos) and not (beside and held(self, tick)):
            if (s.get("fight") or {}).get("on"):
                self.fight_end(tick, "the way goes on")
            return False
        return own["fight"](self, seconds, tick, pos, fw, *more, **named)

    def shield(self, seconds, tick, pos, fw):
        # (the way back leads through the same guards, and the car is gone when the unit comes again)
        if now(self, tick, pos) or step_now(self) and self.s.get("seat"):
            for k in ("retreat", "return"):
                self.s.pop(k, None)
            return False
        return own["shield"](self, seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # (after a set back before the hall it stands until its shield is full, as anywhere)
        if step_now(self) and now(self, tick, pos):
            self.s.pop("restored", None)
            return False
        return own["restored"](self, seconds, tick, pos)

    def take(self, tick, pos, fw):
        return False if now(self, tick, pos) else own["take"](self, tick, pos, fw)
    driver.later_sample, driver.later_walk, driver.later_board = later_sample, later_walk, later_board
    driver.fight, driver.shield = fight, shield
    driver.restored, driver.take = restored, take
    return True
