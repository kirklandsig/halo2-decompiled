"""Choose and fetch weapons on later levels and adjust how the unit fights with the ammunition it has.

Start with Arms.later_sample for the search, take for a direct pickup and later_walk for a planned route.
rounds_now corrects the ammunition readings. fight decides when a pickup takes priority and how far to fire.

When ammunition runs low, sooner if it is all in one weapon, the driver checks the distance and ammunition of every
weapon nobody carries. It goes to a nearby weapon with more ammunition than the unit has left. An empty unit can put
off a fight to fetch one close by. Where a level holds the unit still, as on a ship, it fires farther than elsewhere."""

import collections
import math
import struct

from winplay.driver_rules import Rule, goal_now, no_way_back, step_at

# An object of the game
WEAPON_KIND = 2                 # a weapon's kind in the list of objects
HANDLE_INDEX_MASK = 0xffff      # the low half of an object handle
NO_PARENT_INDEX = 0xffff        # the object lies free
PARENT_AT = 0x14                # who carries it
PLACE_AT = 0x64                 # where it is
ROUNDS_AT = 0x22a               # a weapon's rounds, the last of its record that is read

# Few rounds, counted in both weapons together
ROUNDS_LOOK = 24                # with so many or fewer the unit looks round for a weapon,
LOOK_EVERY = 45                 # every so many ticks,
ROUNDS_FETCH = 12               # and with so many it fetches one while it has the peace for it, though it could still fire,
FEW_RANGE = 4.5                 # and fires only at an enemy as near as this

# Which weapon is fetched
FETCH_NEAR = 12.0               # one no farther off than this,
FETCH_UP, FETCH_DOWN = 1.5, 0.9     # and no more above or below: from deeper there may be no way back up
WORTH_MORE = 12                 # with so many rounds, or hundredths of a charge, more than the unit has left
KEEP_CHOICE = 1.5               # the one chosen stays it until another is so much nearer
GO_AGAIN = 1800                 # ticks before one that was gone to is gone to again
VAIN_MOST = 4                   # with no ammunition, choose no new weapon while this many choices remain on record

# The way to it
STRAIGHT_NEAR = 1.5             # so near the driver walks straight to it,
STRAIGHT_KNOWN = 4.5            # and so near if it knows the floor between,
STRAIGHT_LEVEL = 0.5            # where the two places differ by no more than this in height; else by a planned way
WAY_TICKS = 600                 # ticks on the way before it is given up
NO_NEARER = 90                  # so many ticks on a straight walk without coming nearer by
NEARER_BY = 0.25                # this: it lies behind a rim, and is given up,
AT_WEAPON = 1.0                 # but not from so near, where the unit reaches for it
ON_DECK = 0.8                   # one so near the line that a car's middle goes along lies on its deck
FIRST_NEAR = 4.0                # one so near is fetched before the fight goes on,
FIRST_TICKS = 150               # ticks a pickup marked "few" takes priority over a fight
                                # double this for a direct pickup when the unit has nothing to fire

# Where the level keeps the unit
STILL_STEPS = ("hold", "aboard")    # these steps of a level's list keep it where it is, or on what carries it,
FIRM_FLOOR = ("hall9",)         # but at this goal it waits for a lift on a floor that does not move, and may go for a weapon;
UNSEEN = ("last12",)            # and at this one the place it is to keep to is out of everybody's sight: the same
WALK_STEPS = (None, "wait", "stand")    # at these it may walk to something
BODY_APART = 0.7                # an enemy's body so far from the place the game notes for it: something carries it along
HELD_RANGE = 14.0               # kept still it cannot go to cover, and fires at an enemy as far off as this;
STRIKE_RANGE = 2.2              # with nothing to fire it strikes at one so near

Weapon = collections.namedtuple("Weapon", "handle place left")     # one that lies about. left: its rounds, or hundredths of its charge


# ---- what lies about

def loose(driver, reads, sort, size):
    """The objects of the kind SORT that nobody carries: [(handle, place, the first SIZE bytes of its record)]."""
    got = []
    for handle, listed, kind, at in driver.pool(reads):
        raw = driver.memory(at, size) if listed and kind == sort and at else None
        if raw is not None and struct.unpack_from("<I", raw, PARENT_AT)[0] & HANDLE_INDEX_MASK == NO_PARENT_INDEX:
            place = struct.unpack_from("<3f", raw, PLACE_AT)
            if all(math.isfinite(v) and abs(v) < 1e5 for v in place):
                got.append((handle, place, raw))
    return got


def lying(driver, reads):
    """Return a list of loose weapons as Weapon records. Skip blades and weapons whose definitions cannot be read."""
    table = reads.get(driver.parts.watches.DEFINITIONS)
    if not isinstance(table, int):
        return []
    weapons = loose(driver, reads, WEAPON_KIND, ROUNDS_AT + struct.calcsize("<2h"))
    got = [Weapon(handle, place, driver.left_in(raw, table)) for handle, place, raw in weapons]
    return [w for w in got if w.left is not None]


# ---- which one to go to

def lately(went, handle, tick):
    """Whether the object HANDLE was gone to or given up less than GO_AGAIN ticks ago. WENT maps a handle to that tick."""
    return 0 <= tick - went.get(handle, -GO_AGAIN) < GO_AGAIN


def drop_later(went, tick):
    """Drop what was gone to at a later tick: the level was set back since, and it lies there again."""
    for handle in [handle for handle, at in went.items() if at > tick]:
        del went[handle]


def beside(place, pos):
    """Whether a place is on the unit's floor and near."""
    return math.dist(place[:2], pos[:2]) <= FETCH_NEAR and -FETCH_DOWN <= place[2] - pos[2] <= FETCH_UP


def choice(weapons, pos, went, tick, last=None, have=0):
    """The one to go to, with more in it than the unit has left. The last one chosen stays it until another is nearer by
    KEEP_CHOICE, or the unit would turn from one to the other."""
    left = [w for w in weapons if beside(w.place, pos) and not lately(went, w.handle, tick) and w.left >= have + WORTH_MORE]
    return min(left, key=lambda w: math.dist(w.place, pos) - (KEEP_CHOICE if w.handle == last else 0.0), default=None)


def on_deck(driver, place, pos):
    """Whether a place lies on the deck of the car that carries the unit: near the line along the car's middle, and level
    with the unit. False on a ship, as nobody knows where its floor ends."""
    axis, line = driver.middle_line() or (0, math.inf)
    return abs(place[axis] - line) <= ON_DECK and abs(place[2] - pos[2]) <= STRAIGHT_LEVEL


def straight(driver, pos, to):
    """Whether the driver may walk straight to a place: it is beside the unit, or the floor is known to go on as far. On what
    carries the unit only the deck counts."""
    if held_still(driver):
        return on_deck(driver, to, pos)
    far = math.dist(to[:2], pos[:2])
    return abs(to[2] - pos[2]) <= STRAIGHT_LEVEL and (
        far <= STRAIGHT_NEAR or far <= STRAIGHT_KNOWN and bool(driver.later_safe(pos, to, far)))


def few(driver):
    """Whether a few rounds are left in both weapons together, but some."""
    now, other = driver.s.get("rounds") or (None, None)
    return bool(driver.s.get("later")) and now is not None and 0 < now + (other or 0) <= ROUNDS_FETCH


def scant(driver, tick, pos):
    """Return True if the unit has a few rounds left and should fetch the weapon it found.
    It can go when its shield is up and it has taken no recent hit. It can also go if the weapon is close
    enough to reach by a straight walk before the next blow. A checkpoint with almost no rounds costs every life after it."""
    found = driver.s.get("loose")
    return few(driver) and bool(found) and (
        math.dist(found.place, pos) <= FIRST_NEAR and straight(driver, pos, found.place) or driver.calm(tick))


def one_only(driver, tick, pos):
    """Whether the unit has rounds in one weapon only, and those are low, and it has the peace to fetch another one. The
    second is empty, or it has none, as at the start of the twelfth level."""
    now, other = driver.s.get("rounds") or (None, None)
    return bool(driver.s.get("later")) and not other and 0 < (now or 0) <= driver.parts.weapons.TAKE_UNDER and \
        driver.calm(tick) and driver.alone(pos)


def runs_low(driver, tick, pos):
    """Whether the few rounds that the unit has left are reason enough to fetch another weapon now."""
    return scant(driver, tick, pos) or one_only(driver, tick, pos)


def better_in_hand(driver):
    """Whether the weapon in hand has more left than the second one."""
    now, other = driver.s.get("rounds") or (None, None)
    return other is not None and (now or 0) > other


# ---- where the unit is, and who is there

def step_of(driver, goal):
    """The first word of the step, "stand" for a "hold" on a FIRM_FLOOR or a "keep" to a place UNSEEN, None at a volume."""
    what, *_ = step_at(driver, goal) or (None,)
    return "stand" if what == "hold" and goal in FIRM_FLOOR or what == "keep" and goal in UNSEEN else what


def forget_trail(driver):
    """Discard old positions and the shield readings that go with them when the unit is carried away."""
    for key in ("trail", "trail_healed"):
        driver.s.pop(key, None)


def held_still(driver):
    """Whether the level keeps the unit where it is."""
    return bool(driver.s.get("later")) and step_of(driver, goal_now(driver)) in STILL_STEPS


def carried(driver, reads):
    """The driver's list of actors with the places of their bodies. The game notes a place for each only now and then, and
    on a car that climbs that lies far behind."""
    got = []
    for a in driver.s.get("actors") or ():
        at = driver.middle_of_actor(reads, a)
        got.append(a._replace(place=tuple(at)) if math.dist(at, a.place) > BODY_APART else a)
    return got


def since_when(s, key, handle, tick):
    """Return the tick since when the unit has been on its way to the object HANDLE, and keep it in s[KEY].
    The count restarts at TICK for another object or when game time goes back before the start of the trip."""
    last, since = s.get(key) or (None, tick)
    if last != handle or since > tick:
        since = tick
    s[key] = (handle, since)
    return since


def no_nearer(walk, far, tick):
    """Whether a straight walk has come no nearer for NO_NEARER ticks. WALK keeps how near it came, and when."""
    least, since = walk.get("least") or (None, None)
    if least is None or far <= least - NEARER_BY or since > tick:
        walk["least"] = (far, tick)
        return False
    return tick - since > NO_NEARER


class Arms(Rule):
    """Finds a weapon for the driver, takes the unit to it and fits its fights to the ammunition that is left.
    The unit is dry when the weapon in hand reads empty and no rounds are known in the other."""

    USES = ("alone", "calm", "dry", "enemy", "fight", "later_go", "later_level", "later_safe", "later_sample", "later_walk",
            "left_in", "log", "make_of", "memory", "middle_line", "middle_of_actor", "pool", "push", "restored",
            "rounds_now", "send", "shield", "take", "trigger", "where")
    NEEDS = ("set_backs.STAND_MORE", "watches.DEFINITIONS", "watches.magazine_specs", "watches.weapon_specs",
             "weapons.TAKE_UNDER")

    # ---- the looks

    def looks_again(self, key, tick):
        """Whether it is time for another look round. If so, count this tick as the look."""
        if 0 <= tick - self.s.get(key, -LOOK_EVERY) < LOOK_EVERY:
            return False
        self.s[key] = tick
        return True

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        s = self.s
        if held_still(self):
            s["actors"] = carried(self, reads)
            self.follow_on_deck(reads)
        if s.get("later") and tick is not None and pos is not None and "play" in s:
            drop_later(s.setdefault("loose_went", {}), tick)
            now, other = s.get("rounds") or (None, None)
            have = (now or 0) + (other or 0)
            if now is not None and not s.get("take") and (have <= ROUNDS_LOOK or one_only(self, tick, pos)) and \
                    self.looks_again("looked_round", tick):
                self.look_for_arms(tick, reads, pos, have)
        return super().later_sample(seconds, tick, reads, scripts, pos, fw)

    def follow_on_deck(self, reads):
        """What lies on a car comes on with it: the places, as they are now, of the weapon chosen and of the one gone to."""
        s, w, t = self.s, self.s.get("loose"), self.s.get("take")
        if not w and not t:
            return
        places = {handle: place for handle, place, _ in loose(self, reads, WEAPON_KIND, PLACE_AT + struct.calcsize("<3f"))}
        if w and w.handle in places:
            s["loose"] = w._replace(place=places[w.handle])
        if t and t.get("handle") in places:
            t["place"] = places[t["handle"]]

    def look_for_arms(self, tick, reads, pos, have):
        """Choose a nearby weapon worth fetching and record whether the unit can walk straight to it.
        Favor the previous choice by KEEP_CHOICE. A search with ammunition resets the choice record.
        With no ammunition left, skip a new weapon if the record already holds VAIN_MOST different weapons.
        Each choice expires GO_AGAIN ticks after the unit first records it."""
        s, found = self.s, lying(self, reads)
        if held_still(self):
            found = [w for w in found if on_deck(self, w.place, pos)]
        tried = s["loose_tried"] = {} if have else dict(
            (h, t) for h, t in s.get("loose_tried", {}).items() if 0 <= tick - t < GO_AGAIN)
        last = s.get("loose")
        w = choice(found, pos, s["loose_went"], tick, last.handle if last else None, have)
        if w and w.handle not in tried and len(tried) >= VAIN_MOST:
            w = None
        elif w:
            tried.setdefault(w.handle, tick)
        s["loose"] = w
        s["weapons_lying"] = [(w.place, tick)] if w and straight(self, pos, w.place) else []
        if w and s.get("loose_said") != w.handle:
            s["loose_said"] = w.handle
            self.log("t%d %d rounds left, %d weapons lie about: one with %d, %.1f away at %s" % (
                tick, have, len(found), w.left, math.dist(w.place, pos), self.where(w.place)))

    # ---- the weapon in hand

    def rounds_now(self, reads, blade=None):
        # Give the driver corrected readings so it can count the ammunition left.
        # A weapon that fires from a charge has no rounds. A blade has neither usable rounds nor a usable charge.
        watches, nothing = self.parts.watches, {}
        table = reads.get(watches.DEFINITIONS)
        for i in range(4):
            _, both, spent = watches.weapon_specs(i)
            definition, *_ = watches.magazine_specs(i)
            kind = reads.get(definition)
            make = self.make_of(kind, table) if isinstance(kind, int) and isinstance(table, int) else None
            if make and not make.fires:
                nothing.update({both: 0, spent: 1.0})
            elif make and make.charged:
                nothing[both] = 0
        return super().rounds_now(collections.ChainMap(nothing, reads) if nothing else reads, blade)

    def trigger(self, f, tick, fire):
        if self.dry():
            self.s["trigger"] = False
            return [(0, "up right-trigger")]
        return super().trigger(f, tick, fire)

    def dry(self):
        # On later levels, return True if the weapon in hand reads empty and the other has no known rounds.
        # Use the driver's rule on earlier levels or if the reading for the weapon in hand is missing.
        # The driver treats a newly picked up weapon as loaded until ten bursts do no damage.
        now, other = self.s.get("rounds") or (None, None)
        if not self.s.get("later") or now is None:
            return super().dry()
        return now == 0 and not other

    # ---- the way to one

    def take(self, tick, pos, fw):
        s = self.s
        before, w = s.get("take"), s.get("loose")
        if w and not before and straight(self, pos, w.place) and (
                runs_low(self, tick, pos) or self.dry() and held_still(self)):
            # (the button changes the weapon in hand for the one that lies there: the poorer one into the hand first)
            first, second = s["rounds"]
            s["take"] = {"t0": tick, "place": w.place, "walks": 0, "tries": 0, "held": None, "had": first + (second or 0),
                         "spare": better_in_hand(self), "few": few(self)}
            s.pop("pending", None)
            self.send(["+0 stick left 0 0"])
            self.log("t%d %d rounds left: first to the weapon at %s" % (tick, first + (second or 0), self.where(w.place)))
        if before and before.get("changed"):
            # (The poorer weapon was changed into the hand for the exchange. A fight on the way can change back to the good
            # one, and the button would then give that away: "spare" asks for the change once more. What is read of the hand
            # lags behind a change, so "poorer_seen" first notes that the poorer one was seen there.)
            if not better_in_hand(self):
                before["poorer_seen"] = True
            elif before.pop("poorer_seen", False) and before.get("held") is None:
                before["spare"] = True
        got, now = super().take(tick, pos, fw), s.get("take")
        if now and now is not before and w:
            s["loose_went"][w.handle], s["loose"], now["handle"] = tick, None, w.handle
        if s.get("later") and now and now.get("held") is None and not now.get("via"):
            far = math.dist(now["place"][:2], pos[:2])
            if no_nearer(now, far, tick) and far > AT_WEAPON:
                self.log("t%d no nearer than %.1f to the weapon at %s: it stays there" % (tick, far, self.where(now["place"])))
                s.pop("take")
                self.send(["+0 stick left 0 0"])
                return False
        return got

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        # Plan a route to the chosen weapon if the unit cannot walk straight to it. take handles direct pickups.
        # Keep the usual walk when the level requires the unit to stand still, use something or board a car
        # within reach. boarding.py records the start of a boarding attempt in car_since.
        # The key ("foe", handle) makes the driver treat the way as one to an enemy. Every third time such a way
        # proves shut, the driver notes the handle in later_left, and the weapon is given up here.
        s, step = self.s, step_of(self, goal)
        w = s.get("loose")
        if w and (step in WALK_STEPS or step == "board" and not s.get("car_since")) and \
                (self.dry() or runs_low(self, tick, pos)):
            if tick - since_when(s, "loose_way", w.handle, tick) > WAY_TICKS or \
                    tick - s.get("later_left", {}).get(w.handle, -GO_AGAIN) < WAY_TICKS:
                s["loose_went"][w.handle], s["loose"] = tick, None
            elif not s["weapons_lying"]:
                self.later_go(seconds, tick, reads, pos, fw, ("foe", w.handle), {"point": tuple(w.place), "near": 0.8})
                return
        super().later_walk(seconds, tick, reads, pos, fw, goal)

    # ---- the fight

    def fetches_first(self, tick, pos):
        """Whether a weapon is fetched before the fight goes on: blows alone win little."""
        s = self.s
        w, t = s.get("loose"), s.get("take")
        quick = bool(w) and math.dist(w.place, pos) <= FIRST_NEAR
        if s.get("later") and self.dry() and (quick or t and t["t0"] <= tick <= t["t0"] + 2 * FIRST_TICKS and not t.get("via")):
            return True
        return bool(t and t.get("few") and t["t0"] <= tick <= t["t0"] + FIRST_TICKS) or not t and quick and scant(self, tick, pos)

    def fight(self, seconds, tick, pos, fw, *more, **named):
        if self.fetches_first(tick, pos):
            return False
        usual = self.o
        if self.s.get("later") and not self.s.get("at_armor"):      # (armoured.py has the numbers for those)
            if held_still(self):
                far = STRIKE_RANGE if self.dry() else max(HELD_RANGE, usual["fight_range"])
                self.o = dict(usual, fight_range=far, fight_near=min(far, usual["fight_near"]))
            elif few(self):
                self.o = dict(usual, fight_range=min(FEW_RANGE, usual["fight_range"]), charge=1)     # (up to it for a blow)
        try:
            return super().fight(seconds, tick, pos, fw, *more, **named)
        finally:
            self.o = usual

    def shield(self, seconds, tick, pos, fw):
        if held_still(self):
            # On a ship the places the unit has walked are behind it.
            forget_trail(self)
            return no_way_back(self)
        return super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # With few rounds left, skip the minimum wait at a checkpoint.
        # From the second restore of a save on, the usual minimum is STAND_MORE ticks.
        # The driver can still wait for the shield and turn toward the attacker.
        # What lies near is taken away meanwhile.
        table = self.parts.set_backs
        usual = table.STAND_MORE
        if few(self):
            table.STAND_MORE = 0
        try:
            return super().restored(seconds, tick, pos)
        finally:
            table.STAND_MORE = usual
