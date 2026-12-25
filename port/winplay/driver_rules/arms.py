"""port/winplay/driver_rules/arms.py: the weapons that lie about on the later levels, and how each kind is fired.

With its weapons dry the driver goes to where an enemy it beat has fallen, and what fell there is often as dry. Here it looks
at every weapon in the game's own list of objects that nobody carries, how far it is and what is left in it; the nearest one
with rounds takes the place of the remembered falls, and a fight that would be fought with nothing waits while the unit
fetches one that is near enough. What kind of weapon one is (a blade, one that fires from a charge, one that fires once for
each pull) is read from the game's own definition of it.

An enemy whose armour takes the blows is not gone up to again: the unit steps back, fires and throws its grenades at it, and
with nothing in hand it runs on past. Where a level holds the unit still, as on a ship, it fires farther than elsewhere."""

import collections
import math
import struct

from winplay.driver_rules import goal_now, step_at

WEAPON, GRENADE = 2, 3          # an object's kind in the list of objects, of which so many are read
LIST_MOST = 2048
PARENT, PLACE, COUNTS, SPENT = 0x14, 0x64, 0x22a, 0x184     # who carries it, where it is, its rounds, the share of its charge spent
TABLE = "g_tag_instances"       # the watch that says where the table of the game's definitions is
# a weapon definition's magazines, triggers and barrels (count and place of each); the most rounds loaded of a magazine; what a
# pull of a trigger does, which is one shot for ONCE; a barrel's record, and in it the seconds before it fires again
LISTS, MOST, TRIGGER, ONCE, BARREL, RECOVERS = 0x2c0, 0xa, 6, (1, 2, 4, 5), 0xec, 0x20
PULL_LEAST, PULL_UP = 6, 3      # ticks from pull to pull of the trigger at the least, and those it is up between two
FEW = 24                        # with so many rounds or fewer in both weapons together the unit looks round,
SCANT = 12                      # and with so many it fetches one while it has the peace for it, though it could still fire,
NIGH = 4.5                      # and fires only at an enemy this near
EVERY = 45                      # ticks between two looks
NEAR, UP, DOWN = 12.0, 1.5, 0.9     # so far off at the most, and so far up or down: from deeper there may be no way back up
STRAIGHT, KNOWN, FLAT = 1.5, 4.5, 0.5       # so near the driver walks straight to it; farther only where it knows the floor
LONG = 600                      # ticks on the way to one before it is given up
# the third and the fourth level, by their counts of volumes: there the driver goes to where an enemy fell so near by a rule of its
# own, and is only told which places have something to fire
EARLY, FALLEN = (52, 132), 7.0
KEEP = 1.5                      # the weapon chosen stays the one until another is so much nearer
QUICK, FETCH = 4.0, 150         # so near a weapon is fetched before the fight goes on, and so many ticks at the most it waits
LEAST = 12                      # so many rounds, or hundredths of a charge, more than the unit has are worth the way
STUCK, NEARER = 90, 0.25        # so many ticks on a straight walk that came no nearer by this: it is behind a rim, and given up
AGAIN = 1800                    # ticks before one that was gone to is gone to again
VAIN = 4                        # so many in that time that left the unit with nothing all the same, and it goes on without
PAIR, HARM = 2, 0.3             # more than so many of a squad, or so much harm to one between two looks, and it is not armoured
PASSED, RUN, RESTS = 6.0, 500, 300  # an armoured one so near is run past with nothing in hand, so many ticks; so many till the next
APART = 4.5                     # the unit steps back from an armoured enemy that is nearer than this
FIRM = ("hall9",)               # here it only waits for a lift, on a floor that does not move: it may go for a weapon
STILL = ("hold", "aboard")      # the steps of a level's list that keep the unit where it is, or on what carries it
WALKS = (None, "wait", "stand")     # those in which it may walk to something
BEHIND = 0.7                    # an enemy's body so far from the place the game notes for it: it is carried along
HELD_RANGE = 14.0               # so far off an enemy is fired at where the level holds the unit still: it cannot go to cover;
ARM = 2.2                       # with nothing to fire only one so near is struck at
REACH = 1.0                     # a blow at one farther off than this may have missed
THROW, THROWN = (3.0, 8.0), 60  # so far off an armoured one gets a grenade, and so many ticks between two
AGAINST, BOMB_NEAR, BESIDE = 25.0, 9.0, 2.5     # with one so near grenades are fetched; from so far before the fight, with nobody so near
BLOWS, LITTLE, PAST = 5, 0.1, 1500      # so many blows that took no more than this, and its squad counts as armoured


# ---- what is read of a weapon

def made(driver, reads, kind):
    """What the game's definition of a weapon says: {"gun": whether it fires at all, "charged": whether from a charge,
    "once": whether one shot for each pull, "pull": the ticks from one to the next}, or None where it is not read. A blade
    has no trigger there."""
    table = reads.get(TABLE)
    entry = driver.memory(table + 16 * (kind & 0xffff) + 8, 4) if isinstance(table, int) and isinstance(kind, int) else None
    at, = struct.unpack("<I", entry) if entry else (0,)
    lists = driver.memory(at + LISTS, 24) if at else None
    if lists is None:
        return None
    magazines, first, triggers, trigger, barrels, table = struct.unpack("<iIiIiI", lists)
    most = driver.memory(first + MOST, 2) if magazines > 0 else None
    pull = driver.memory(trigger + TRIGGER, 4) if triggers > 0 else None
    does, barrel = struct.unpack("<2h", pull) if pull else (0, -1)
    rest = driver.memory(table + BARREL * barrel + RECOVERS, 4) if 0 <= barrel < barrels else None
    ticks = 30.0 * struct.unpack("<f", rest)[0] if rest else 0.0
    return {"gun": triggers > 0 and barrels > 0, "charged": not most or most == b"\0\0", "once": does in ONCE and barrel >= 0,
            "pull": max(PULL_LEAST, math.ceil(min(ticks, 60.0)) + 2)}


def left_in(raw, make):
    """The rounds in a weapon's record, or the hundredths of its charge. One that fires from a charge has the counts of
    rounds too, and they can hold a number that means nothing."""
    spare, loaded = struct.unpack_from("<2h", raw, COUNTS)
    spent, = struct.unpack_from("<f", raw, SPENT)
    return int(100 * (1.0 - min(max(spent, 0.0), 1.0)) + 0.5) if make["charged"] else max(spare, 0) + max(loaded, 0)


def counted(names, kinds):
    """The driver's own count of the rounds the unit has, without the numbers that mean nothing: those of a weapon that fires
    from a charge, and a blade's charge."""
    own = names["rounds"]

    def rounds(reads, *more):
        less = {}
        for i in range(4):
            _, both, spent = names["weapon_specs"](i)
            make = kinds.get(reads.get(names["magazine_specs"](i)[0]))
            if make and not make["gun"]:
                less.update({both: 0, spent: 1.0})
            elif names["charged"](reads, i):
                less[both] = 0
        return own(collections.ChainMap(less, reads) if less else reads, *more)
    return rounds


def loose(driver, pool, sort, size):
    """The objects of the kind SORT that nobody carries: [(handle, place, the first SIZE bytes of its record)]."""
    heads, got = driver.memory(pool, 12 * LIST_MOST) if isinstance(pool, int) and pool else None, []
    for i in range(LIST_MOST if heads else 0):
        salt, flags, kind, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
        raw = driver.memory(at, size) if flags & 1 and kind == sort and at else None
        if raw is not None and struct.unpack_from("<I", raw, PARENT)[0] & 0xffff == 0xffff:
            place = struct.unpack_from("<3f", raw, PLACE)
            if all(math.isfinite(v) and abs(v) < 1e5 for v in place):
                got.append((salt << 16 | i, place, raw))
    return got


def lying(driver, pool, make):
    """The weapons that lie about, but for blades: [(handle, place, what is left in it)]. MAKE: made() for a kind."""
    got = []
    for handle, place, raw in loose(driver, pool, WEAPON, COUNTS + 4):
        kind = make(struct.unpack_from("<I", raw)[0])
        if kind and kind["gun"]:
            got.append((handle, place, left_in(raw, kind)))
    return got


# ---- which one to go to

def lately(went, handle, tick):
    """Whether one was gone to a short while ago."""
    return 0 <= tick - went.get(handle, -AGAIN) < AGAIN


def beside(place, pos):
    """Whether a place is on the unit's floor and near."""
    return math.dist(place[:2], pos[:2]) <= NEAR and -DOWN <= place[2] - pos[2] <= UP


def choice(weapons, pos, went, tick, last=None, have=0):
    """The one to go to, with more in it than the unit has left. The last one chosen stays it until another is nearer by
    KEEP, or the unit would turn from one to the other."""
    left = [w for w in weapons if beside(w[1], pos) and not lately(went, w[0], tick) and w[2] >= have + LEAST]
    return min(left, key=lambda w: math.dist(w[1], pos) - (KEEP if w[0] == last else 0.0), default=None)


def straight(driver, pos, to):
    """Whether the driver may walk straight to a place: it is beside the unit, or the floor is known to go on as far."""
    far = math.dist(to[:2], pos[:2])
    return abs(to[2] - pos[2]) <= FLAT and (far <= STRAIGHT or far <= KNOWN and bool(driver.later_safe(pos, to, far)))


def few(driver):
    """Whether a few rounds are left in both weapons together, but some."""
    now, other = driver.s.get("rounds") or (None, None)
    return bool(driver.s.get("later")) and now is not None and 0 < now + (other or 0) <= SCANT


def scant(driver, tick, pos):
    """Whether the unit, with a few rounds left, should fetch the weapon it found: with nobody at it, or where one lies so
    near that it is had before the next blow falls. A checkpoint made with next to no rounds costs every life after it."""
    found = driver.s.get("loose")
    return few(driver) and bool(found) and (
        math.dist(found[1], pos) <= QUICK and straight(driver, pos, found[1]) or driver.calm(tick))


# ---- where the unit is, and who is there

def step_of(driver, goal):
    """The first word of the step the unit is at, None at a volume."""
    step = step_at(driver, goal)
    return "stand" if step and step[0] == "hold" and goal in FIRM else step[0] if step else None


def held_still(driver):
    """Whether the level keeps the unit where it is."""
    return bool(driver.s.get("later")) and step_of(driver, goal_now(driver)) in STILL


def carried(driver, reads):
    """The driver's list of enemies with the places of their bodies. The game notes a place for each only now and then, and
    on a car that climbs that lies far behind."""
    got = []
    for a in driver.s.get("actors") or ():
        at = driver.middle_of_actor(reads, a)
        got.append(tuple(a[:3]) + (tuple(at),) + tuple(a[4:]) if math.dist(at, a[3]) > BEHIND else a)
    return got


def since_when(s, key, handle, tick):
    """The tick from which the unit has been on its way to one."""
    since = s.get(key)
    if not since or since[0] != handle or since[1] > tick:
        since = s[key] = (handle, tick)
    return since[1]


class Arms:
    """The driver's look round, its trigger, and its fights with armoured enemies."""

    USES = ("actors", "calm", "dry", "enemy", "fight", "later_go", "later_level", "later_safe", "later_sample", "later_walk", "log",
            "memory", "middle_of_actor", "pull_ticks", "push", "restored", "run_for", "send", "shield", "single", "take", "throw",
            "trigger", "where")
    NEEDS = ("ARMOURED", "HELD", "POOL", "VOLUMES", "charged", "magazine_specs", "rounds", "weapon_specs")

    @classmethod
    def begin(cls, names):
        """The driver's count of rounds goes by the weapons' kinds from here on."""
        if "weapon_kinds" not in names:
            names["weapon_kinds"] = {}          # (the definitions of the level that is played, by their numbers)
            names["rounds"] = counted(names, names["weapon_kinds"])
        return True

    # ---- the looks

    def weapon_kind(self, reads, kind):
        """made(), each kind of a level read once."""
        kinds, level = self.module_names["weapon_kinds"], reads.get(self.module_names["VOLUMES"])
        if kinds.get("level") != level:
            kinds.clear()
            kinds["level"] = level
        if kinds.get(kind) is None:
            kinds[kind] = made(self, reads, kind)
        return kinds[kind]

    def weapons_about(self, reads):
        return lying(self, reads.get(self.module_names["POOL"]), lambda kind: self.weapon_kind(reads, kind))

    def looks_again(self, key, tick):
        """Whether it is time for another look round."""
        if 0 <= tick - self.s.get(key, -EVERY) < EVERY:
            return False
        self.s[key] = tick
        return True

    def actors(self, seconds, tick, reads, pos, fw):
        s, names = self.s, self.module_names
        kinds = [reads.get(names["magazine_specs"](i)[0]) for i in range(4)]
        kinds, slot = [self.weapon_kind(reads, k) if isinstance(k, int) else None for k in kinds], reads.get(names["HELD"])
        s["make"] = kinds[slot & 0xff] if isinstance(slot, int) and slot & 0xff < 4 else None
        got = super().actors(seconds, tick, reads, pos, fw)
        if not s.get("later") and reads.get(names["VOLUMES"]) in EARLY and not any(s.get("rounds") or (1,)) and \
                not s.get("take") and self.looks_again("looked_round", tick):
            went = s.setdefault("loose_went", {})
            s["loose_near"] = [w for w in self.weapons_about(reads) if w[2] >= LEAST and not lately(went, w[0], tick) and
                               math.dist(w[1][:2], pos[:2]) <= FALLEN and abs(w[1][2] - pos[2]) <= FLAT]
            s["fallen"] = [(w[1], tick) for w in s["loose_near"]]
        return got

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        s = self.s
        if held_still(self):
            s["actors"] = carried(self, reads)
        if s.get("later") and tick is not None and pos is not None and "play" in s:
            now, other = s.get("rounds") or (None, None)
            if now is not None and not s.get("take") and now + (other or 0) <= FEW and self.looks_again("looked_round", tick):
                self.look_for_arms(tick, reads, pos, now + (other or 0))
            self.look_for_grenades(tick, reads, pos)
        return super().later_sample(seconds, tick, reads, scripts, pos, fw)

    def look_for_arms(self, tick, reads, pos, have):
        """The nearest weapon worth the way becomes the one to go to."""
        s, found = self.s, self.weapons_about(reads)
        tried = s["loose_tried"] = {} if have else dict(
            (h, t) for h, t in s.get("loose_tried", {}).items() if 0 <= tick - t < AGAIN)
        w = choice(found, pos, s.setdefault("loose_went", {}), tick, (s.get("loose") or (None,))[0], have)
        if w and w[0] not in tried and len(tried) >= VAIN:
            w = None
        elif w:
            tried.setdefault(w[0], tick)
        s["loose"] = w
        s["fallen"] = [(w[1], tick)] if w and straight(self, pos, w[1]) else []
        if w and s.get("loose_said") != w[0]:
            s["loose_said"] = w[0]
            self.log("t%d %d rounds left, %d weapons lie about: one with %d, %.1f away at %s" % (
                tick, have, len(found), w[2], math.dist(w[1], pos), self.where(w[1])))

    def look_for_grenades(self, tick, reads, pos):
        """With an armoured enemy about and hardly a grenade left: the nearest one that lies there. The unit takes it up as
        it walks over it."""
        s = self.s
        hard, have = s.get("armoured") or (), s.get("grenades")
        if have is None or sum(have) > 1 or not any(
                a[1] in hard and math.dist(a[3], pos) <= AGAINST for a in s.get("actors") or ()):
            s["bomb"] = None
        elif self.looks_again("bombs_looked", tick):
            went, was = s.setdefault("bombs_went", {}), s.get("bomb")
            near = [g[:2] for g in loose(self, reads.get(self.module_names["POOL"]), GRENADE, PLACE + 12)
                    if beside(g[1], pos) and not lately(went, g[0], tick)]
            g = s["bomb"] = min(near, key=lambda g: math.dist(g[1], pos), default=None)
            if g and (not was or was[0] != g[0]):
                self.log("t%d %d grenades in hand, %d lie near: one %.1f away at %s" % (
                    tick, sum(have), len(near), math.dist(g[1], pos), self.where(g[1])))

    # ---- the weapon in hand

    def single(self):
        # (the driver tells it by the rounds that go in two long holds of the trigger, for each weapon it picks up anew)
        kind = self.s.get("make")
        return kind["once"] if kind else super().single()

    def pull_ticks(self):
        # (held down until the weapon can fire again, then let go: a pull that comes too early waits, one let go is lost)
        kind = self.s.get("make")
        return (kind["pull"], kind["pull"] - PULL_UP) if kind and kind["once"] else super().pull_ticks()

    def trigger(self, f, tick, fire):
        if self.dry():
            self.s["trigger"] = False
            return [(0, "up right-trigger")]
        return super().trigger(f, tick, fire)

    def dry(self):
        # (the driver takes one it has just picked up for loaded until ten bursts did nothing; what is left in it is read)
        now, other = self.s.get("rounds") or (None, None)
        if not self.s.get("later") or now is None:
            return super().dry()
        return now == 0 and not other

    # ---- the way to one

    def take(self, tick, pos, fw):
        s = self.s
        before, w = s.get("take"), s.get("loose")
        if w and not before and scant(self, tick, pos) and straight(self, pos, w[1]):
            # (the button changes the weapon in hand for the one that lies there: the poorer one into the hand first)
            first, second = s["rounds"]
            s["take"] = {"t0": tick, "place": w[1], "walks": 0, "tries": 0, "held": None, "had": first + (second or 0),
                         "spare": second is not None and first > second, "few": True}
            s.pop("pending", None)
            self.send(["+0 stick left 0 0"])
            self.log("t%d %d rounds left: first to the weapon at %s" % (tick, first + (second or 0), self.where(w[1])))
        got, now = super().take(tick, pos, fw), s.get("take")
        if now and now is not before:
            if w:
                s["loose_went"][w[0]], s["loose"] = tick, None
            elif not s.get("later"):
                s.setdefault("loose_went", {}).update(
                    (x[0], tick) for x in s.get("loose_near") or () if x[1] == now["place"])
        if s.get("later") and now and now.get("held") is None and not now.get("via"):
            far, least = math.dist(now["place"][:2], pos[:2]), now.get("least")
            if least is None or far <= least[0] - NEARER or least[1] > tick:
                now["least"] = (far, tick)
            elif far > REACH and tick - least[1] > STUCK:
                self.log("t%d no nearer than %.1f to the weapon at %s: it stays there" % (tick, far, self.where(now["place"])))
                s.pop("take")
                self.send(["+0 stick left 0 0"])
                return False
        return got

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        # (over a planned way to one that is not in reach of a straight walk, but not while the level wants the unit to stand
        # still, to use something or to board what is in reach: boarding.py's car_since)
        s, step = self.s, step_of(self, goal)
        g, w = s.get("bomb"), s.get("loose")
        if g and step in WALKS:
            if math.dist(g[1][:2], pos[:2]) < 0.4 or tick - since_when(s, "bomb_way", g[0], tick) > LONG:
                s["bombs_went"][g[0]], s["bomb"] = tick, None       # (come to, or out of reach)
            elif straight(self, pos, g[1]):
                self.push(pos, fw, g[1], 8, tick, "later")
                s.pop("pending", None)
                s["later_moves"] = True
                return
            else:
                self.later_go(seconds, tick, reads, pos, fw, ("foe", g[0]), {"point": tuple(g[1]), "near": 0.3})
                return
        if w and (step in WALKS or step == "board" and not s.get("car_since")) and (self.dry() or scant(self, tick, pos)):
            if tick - since_when(s, "loose_way", w[0], tick) > LONG or tick - s.get("later_left", {}).get(w[0], -AGAIN) < LONG:
                s["loose_went"][w[0]], s["loose"] = tick, None
            elif not s["fallen"]:
                self.later_go(seconds, tick, reads, pos, fw, ("foe", w[0]), {"point": tuple(w[1]), "near": 0.8})
                return
        super().later_walk(seconds, tick, reads, pos, fw, goal)

    # ---- the fight

    def fetches_first(self, tick, pos):
        """Whether a grenade or a weapon is fetched before the fight goes on: blows alone win little, and shots nothing
        against an armoured one."""
        s = self.s
        w, t, bomb = s.get("loose"), s.get("take"), s.get("bomb")
        quick = bool(w) and math.dist(w[1], pos) <= QUICK
        if s.get("later") and bomb and math.dist(bomb[1], pos) <= BOMB_NEAR and not any(
                self.enemy(a[2]) and math.dist(a[3], pos) <= BESIDE for a in s.get("actors") or ()):
            return True
        if s.get("later") and self.dry() and (quick or t and t["t0"] <= tick <= t["t0"] + 2 * FETCH and not t.get("via")):
            return True
        return bool(t and t.get("few") and t["t0"] <= tick <= t["t0"] + FETCH) or not t and quick and scant(self, tick, pos)

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s, around = self.s, self.s.get("actors")
        if self.fetches_first(tick, pos):
            return False
        if not s.get("later"):
            return super().fight(seconds, tick, pos, fw, *more, **named)
        unhurt = s.setdefault("unhurt", {})
        for k in [k for k, v in unhurt.items() if not 0 <= tick - v["t"] < PAST]:
            del unhurt[k]                       # (long ago, or the level was set back since)
        hard, goal, known = s.setdefault("armoured", set()), goal_now(self), self.module_names["ARMOURED"]
        self.note_armoured(tick, goal, around or ())
        if self.dry():
            s["actors"] = [a for a in around or () if a[1] not in hard and unhurt.get(a[0], {}).get("n", 0) < BLOWS]
            if any(a[1] in hard and math.dist(a[3], pos) <= PASSED for a in around or ()) and isinstance(goal, int) and \
                    not 0 <= tick - s.get("ran_past", -RUN) < RUN + RESTS:
                s["ran_past"], s["actors"] = tick, around
                self.run_for(seconds, tick, pos, "nothing in hand, and one beside it that blows do not hurt", RUN)
                return False
        usual, before, table = self.o, (s.get("fight") or {}).get("blows", 0), None
        near = min((a for a in around or () if self.enemy(a[2])), key=lambda a: math.dist(a[3], pos), default=None)
        if near and near[1] in hard and not self.dry():
            # (from farther off, and fired at, which the driver's own table would have it do only at arm's length)
            self.o = dict(usual, step_away=APART, melee=0.0, charge=0, dry=0)
            table, known[goal] = known.get(goal, ()), tuple(q for q in known.get(goal, ()) if q not in hard)
        elif held_still(self):
            far = ARM if self.dry() else max(HELD_RANGE, usual["fight_range"])
            self.o = dict(usual, fight_range=far, fight_near=min(far, usual["fight_near"]))
        elif few(self):
            self.o = dict(usual, fight_range=min(NIGH, usual["fight_range"]), charge=1)     # (up to it for a blow)
        try:
            return super().fight(seconds, tick, pos, fw, *more, **named)
        finally:
            self.o, s["actors"] = usual, around
            if table is not None:
                known[goal] = table
            self.note_blow(tick, pos, before)

    def note_armoured(self, tick, goal, around):
        """The squads found armoured stay so for the level, and are put into the driver's own table of those it does not go
        up to, which it keeps by goal. One of which more than a pair is there, or that has come to harm, is not armoured
        after all: blows had only missed it."""
        s, known = self.s, self.module_names["ARMOURED"]
        hard, marks, was = s["armoured"], s.setdefault("armoured_at", set()), s.get("hard_left", {})
        left = s["hard_left"] = dict((a[0], a[5]) for a in around if a[1] in hard and len(a) > 5 and a[5] is not None)
        for squad in [q for q in hard if sum(a[1] == q for a in around) > PAIR or any(
                a[1] == q and was.get(a[0], 0.0) - left.get(a[0], 9.0) >= HARM for a in around)]:
            hard.discard(squad)
            for g in [g for g, q in marks if q == squad]:
                known[g] = tuple(q for q in known.get(g, ()) if q != squad)
                marks.discard((g, squad))
            self.log("t%d squad %s is not armoured after all" % (tick, squad))
        for squad in sorted(hard - set(known.get(goal, ()))):
            known[goal] = tuple(known.get(goal, ())) + (squad,)
            marks.add((goal, squad))

    def note_blow(self, tick, pos, before):
        """What a blow just made took from the one it was for."""
        s, f = self.s, self.s.get("fight") or {}
        around, unhurt = s.get("actors") or (), s["unhurt"]
        a = next((a for a in around if a[0] == f.get("target")), None)
        if not a or f.get("blows", 0) <= before or len(a) < 6 or a[5] is None or math.dist(a[3], pos) > REACH:
            return
        v = unhurt.get(a[0])
        if not v or a[5] < v["left"] - LITTLE:
            v = unhurt[a[0]] = {"n": 0, "left": a[5]}
        v["n"], v["t"] = v["n"] + 1, tick
        if v["n"] == BLOWS and sum(b[1] == a[1] for b in around) <= PAIR:
            self.log("t%d %d blows took nothing from actor %d (squad %s): not gone up to, and let be with nothing in hand" % (
                tick, BLOWS, a[0], a[1]))
            s["armoured"].add(a[1])

    def throw(self, f, tick, pos, d, a):
        # (the driver keeps them for two enemies together or one with more strength than these have; not beside a friend)
        s = self.s
        if a[1] not in s.get("armoured", ()):
            return super().throw(f, tick, pos, d, a)
        if not THROW[0] <= d <= THROW[1] or not any(s.get("grenades") or ()) or 0 <= tick - s.get("threw", -THROWN) < THROWN or \
                any(not self.enemy(b[2]) and math.dist(b[3], pos) > 0.5 and math.dist(b[3], a[3]) <= 2.0
                    for b in s.get("actors") or ()):
            return None
        s["threw"] = tick
        self.log("t%d a grenade at an armoured one, %.1f away, %s left of it" % (tick, d, a[5] if len(a) > 5 else "-"))
        return "press left-trigger 4t"

    def shield(self, seconds, tick, pos, fw):
        if held_still(self):
            for k in ("retreat", "return", "trail", "trail_full"):  # (on a ship the places it has walked are behind it)
                self.s.pop(k, None)
            return False
        return super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # (the driver stands long at a checkpoint it is set back to for the second time; with so few rounds only for its shield,
        # for what lies near is taken away meanwhile)
        usual = self.o
        if few(self):
            self.o = dict(usual, restore_stand=0)
        try:
            return super().restored(seconds, tick, pos)
        finally:
            self.o = usual
