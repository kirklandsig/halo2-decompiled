"""port/winplay/arms.py: weapons that lie about on the later levels, for port/play's driver.

With its weapons dry the driver goes to where an enemy it beat has fallen. On
the later levels that is often no help: what fell there is as dry, or slid off,
or was no weapon at all, and the unit then goes into the next fight with blows
alone. add() has the driver look at what does lie there: every weapon in the
game's own list of objects that nobody carries, how far it is, and what is left
in it. The nearest one with rounds takes the place of the remembered falls, and
a fight that has to be fought with nothing waits while the unit fetches one that
is near enough. An enemy whose armour takes the blows is not gone up to
again: the unit steps back, fires and throws its grenades at it, and with nothing
in hand it runs on past. Where a level holds the unit still, as on a ship, it
fires farther than it does elsewhere. What kind of weapon one is (a blade, one
that fires from a charge, one that fires once for each pull of the trigger) is
read from the game's own definition of it, on every level.
driven.py calls add() for every copy of the driver it loads.

Python 3, standard library only.
"""

import collections
import math
import struct

WEAPON, GRENADE = 2, 3          # an object's kind in the list of objects
PARENT, PLACE, COUNTS, SPENT = 0x14, 0x64, 0x22a, 0x184     # who carries it, where it is, its rounds, the share of its charge spent
TABLE = "g_tag_instances"       # the watch that says where the table of the game's definitions is, 16 bytes each, their data at +8
LISTS, MOST, TRIGGER = 0x2c0, 0xa, 6    # a weapon definition's magazines, triggers and barrels (count and place of each); the most
ONCE = (1, 2, 4, 5)             # rounds loaded of a magazine; and what a pull of a trigger does: one shot for each, with these
BARREL, RECOVERS = 0xec, 0x20   # a barrel's record, and in it the seconds before it fires again
PULL_LEAST, PULL_UP = 6, 3      # ticks from pull to pull of the trigger at the least, and those it is up between two
FEW = 24                        # with so many rounds or fewer in both weapons together the unit looks round
SCANT = 12                      # and with so many it fetches one while it has the peace for it, though it could still fire
NIGH = 4.5                      # and fires only this near: from 7 away each of them took a fiftieth of an enemy's strength
EVERY = 45                      # ticks between two looks
NEAR, UP, DOWN = 12.0, 1.5, 0.9     # so far off at the most, and so far up or down: from deeper there may be no way back up
STRAIGHT, KNOWN, FLAT = 1.5, 4.5, 0.5       # so near the driver walks straight to it; farther only where it knows the floor
LONG = 600                      # ticks on the way to one before it is given up
EARLY, FALLEN = (52, 132), 7.0  # the third and the fourth level (their counts of volumes): there the driver goes to where an enemy fell, so
                                # near, by a rule of its own, and is only told which places have something to fire
KEEP = 1.5                      # the weapon chosen stays the one until another is so much nearer
QUICK, FETCH = 4.0, 150         # so near a weapon is fetched before the fight goes on, and so many ticks at the most it waits
LEAST = 12                      # so many rounds, or hundredths of a charge, more than the unit has are worth the way
STUCK, NEARER = 90, 0.25        # so many ticks on a straight walk to one that came no nearer by this, and it is behind a rim: given up
AGAIN = 1800                    # ticks before one that was gone to is gone to again
VAIN = 4                        # so many in that time that left the unit with nothing all the same, and it goes on without
PAIR, HARM = 2, 0.3             # more than so many of a squad, or so much harm to one between two looks, and it is none of those
PASSED, RUN = 6.0, 500          # an armoured one so near is run past with nothing in hand, for so many ticks
APART = 4.5                     # the unit steps back from an armoured enemy that is nearer than this
FIRM = ("hall9",)                # here it only waits for a lift, on a floor that does not move: it may go to cover, or for a weapon
STILL = ("hold", "aboard")      # the steps of a level's list that keep the unit where it is, or on what carries it
BEHIND = 0.7                    # an enemy's body so far from the place the game notes for it: it is carried along
HELD_RANGE = 14.0               # so far off an enemy is fired at where the level holds the unit still: it cannot go to cover
REACH = 1.0                     # a blow at one farther off than this may have missed
THROW, THROWN = (3.0, 8.0), 60  # so far off an armoured one gets a grenade, and so many ticks between two
AGAINST, BOMB_NEAR, BESIDE = 25.0, 9.0, 2.5     # with one so near grenades are fetched; from so far before the fight, with nobody so near
BLOWS, LITTLE, PAST = 5, 0.1, 1500      # so many blows that took no more than this, and its squad counts as armoured


def made(driver, reads, kind):
    """What the game's definition of a weapon says, by the definition's number: {"gun": whether it fires at all, "charged":
    whether from a charge, "once": whether one shot for each pull, "pull": the ticks from one to the next}. A blade has no
    trigger there. None where it is not read."""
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
    """The driver's own count of the rounds the unit has, without the numbers that mean nothing: a weapon that fires from
    a charge read 42 of them for as long as the unit had it, whatever it fired; and a blade's charge is no rounds."""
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


def grenades(driver, pool, size=2048):
    """The grenades that lie about, as (handle, place)."""
    heads = driver.memory(pool, 12 * size) if isinstance(pool, int) and pool else None
    got = []
    for i in range(size if heads else 0):
        salt, flags, sort, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
        raw = driver.memory(at, PLACE + 12) if flags & 1 and sort == GRENADE and at else None
        if raw is not None and struct.unpack_from("<I", raw, PARENT)[0] & 0xffff == 0xffff:
            place = struct.unpack_from("<3f", raw, PLACE)
            if all(math.isfinite(v) and abs(v) < 1e5 for v in place):
                got.append((salt << 16 | i, place))
    return got


def lying(driver, pool, make, size=2048):
    """The weapons nobody carries, as (handle, place, what is left in it), but for blades; make: made() for a kind."""
    heads = driver.memory(pool, 12 * size) if isinstance(pool, int) and pool else None
    got = []
    for i in range(size if heads else 0):
        salt, flags, sort, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
        raw = driver.memory(at, COUNTS + 4) if flags & 1 and sort == WEAPON and at else None
        if raw is None or struct.unpack_from("<I", raw, PARENT)[0] & 0xffff != 0xffff:
            continue
        kind, place = make(struct.unpack_from("<I", raw)[0]), struct.unpack_from("<3f", raw, PLACE)
        if kind and kind["gun"] and all(math.isfinite(v) and abs(v) < 1e5 for v in place):
            got.append((salt << 16 | i, place, left_in(raw, kind)))
    return got


def choice(weapons, pos, went, tick, last=None, have=0):
    """The one to go to: on this floor and within NEAR, not gone to lately, and with more in it than the unit has left.
    The last one chosen stays it until another is nearer by KEEP, or the unit would turn from one to the other."""
    left = [w for w in weapons if math.dist(w[1][:2], pos[:2]) <= NEAR and -DOWN <= w[1][2] - pos[2] <= UP and
            not 0 <= tick - went.get(w[0], -AGAIN) < AGAIN and w[2] >= have + LEAST]
    return min(left, key=lambda w: math.dist(w[1], pos) - (KEEP if w[0] == last else 0.0)) if left else None


def step_of(driver, goal):
    """What the level's list has the unit do at a goal: None at a volume, else the first word of the step it is at."""
    steps = driver.later_level()["waits"].get(goal) if not isinstance(goal, int) else None
    step = steps[min(driver.s.get("later_step", {}).get(goal, (0,))[0], len(steps) - 1)][0] if steps else None
    return "stand" if step == "hold" and goal in FIRM else step


def carried(driver, reads):
    """The driver's list of enemies with the places of their bodies. The game notes a place for each now and then; on a
    car that climbs six a second that lay two behind, and a unit fired 300 rounds under one enemy's feet."""
    got = []
    for a in driver.s.get("actors") or ():
        at = driver.middle_of_actor(reads, a)
        got.append(tuple(a[:3]) + (tuple(at),) + tuple(a[4:]) if math.dist(at, a[3]) > BEHIND else a)
    return got


def straight(driver, pos, to):
    """Whether the driver may walk straight to a place: it is beside the unit, or the floor is known to go on as far."""
    far, safe = math.dist(to[:2], pos[:2]), getattr(driver, "later_safe", None)
    return abs(to[2] - pos[2]) <= FLAT and (far <= STRAIGHT or safe is not None and far <= KNOWN and bool(safe(pos, to, far)))


def few(driver):
    """Whether a few rounds are left in both weapons together, but some."""
    now, other = driver.s.get("rounds") or (None, None)
    return bool(driver.s.get("later")) and now is not None and 0 < now + (other or 0) <= SCANT


def scant(driver, tick, pos):
    """Whether the unit, with a few rounds left, should fetch the weapon it found: with nobody at it, or where one lies so near that
    it is had before the next blow falls. (One checkpoint was made with 7 and 4 in hand, full weapons where the next enemies stood,
    and each life after it fought beside those with its 11 rounds and was lost with nothing.)"""
    s = driver.s
    if not few(driver) or not s.get("loose"):
        return False
    return math.dist(s["loose"][1], pos) <= QUICK and straight(driver, pos, s["loose"][1]) or driver.calm(tick)


def add(driver, names):
    """The look round put into a driver's class; names: the module it is from. False where it has no such rule to help."""
    used = ("later_sample", "later_walk", "later_go", "take", "fight", "shield", "dry", "memory", "enemy", "actors", "single", "trigger", "calm")
    if getattr(driver, "looks_for_arms", False) or not all(hasattr(driver, n) for n in used) or not all(
            n in names for n in ("POOL", "HELD", "VOLUMES", "magazine_specs", "weapon_specs", "charged", "rounds", "PULL", "PULL_ON")):
        return False
    own = dict((n, getattr(driver, n)) for n in ("later_sample", "later_walk", "take", "fight", "shield", "dry", "actors", "single", "trigger"))
    driver.looks_for_arms = True
    kinds = {}                              # (the definitions of the level that is played, by their numbers)
    names["rounds"] = counted(names, kinds)

    def make(self, reads, kind):
        """made(), each kind of a level read once."""
        if kinds.get("level") != reads.get(names["VOLUMES"]):
            kinds.clear()
            kinds["level"] = reads.get(names["VOLUMES"])
        if kinds.get(kind) is None:
            kinds[kind] = made(self, reads, kind)
        return kinds[kind]

    def actors(self, seconds, tick, reads, pos, fw):
        carried_now = [reads.get(names["magazine_specs"](i)[0]) for i in range(4)]
        makes = [make(self, reads, kind) if isinstance(kind, int) else None for kind in carried_now]
        slot = reads.get(names["HELD"])
        s = self.s
        s["make"] = makes[slot & 0xff] if isinstance(slot, int) and slot & 0xff < 4 else None
        got = own["actors"](self, seconds, tick, reads, pos, fw)
        if not s.get("later") and reads.get(names["VOLUMES"]) in EARLY and not any(s.get("rounds") or (1,)) and not s.get("take") and \
                not 0 <= tick - s.get("looked_round", -EVERY) < EVERY:
            # (a pair fought 2,200 ticks with nothing in hand, for what lay where its enemies fell was as dry)
            s["looked_round"], went = tick, s.setdefault("loose_went", {})
            s["loose_near"] = [w for w in lying(self, reads.get(names["POOL"]), lambda kind: make(self, reads, kind)) if w[2] >= LEAST and
                               math.dist(w[1][:2], pos[:2]) <= FALLEN and abs(w[1][2] - pos[2]) <= FLAT and not 0 <= tick - went.get(w[0], -AGAIN) < AGAIN]
            s["fallen"] = [(w[1], tick) for w in s["loose_near"]]
        return got

    def single(self):
        # (the driver tells it by the rounds that go in two long holds of the trigger, for each weapon it picks up anew: a unit
        # fired one shot in 45 ticks with one that has 18 in its magazine and fires each time the trigger is pulled, and with
        # another, whose shot grows while the trigger is held, it spent 15 hundredths of the charge on each, and mostly missed)
        kind = self.s.get("make")
        return kind["once"] if kind else own["single"](self)

    def trigger(self, f, tick, fire):
        # (with nothing in either weapon the trigger is let be: a unit pulled it 60 times at one it stood beside)
        if self.dry():
            self.s["trigger"] = False
            return [(0, "up right-trigger")]
        # (held down until the weapon can fire again, then let go: a pull that comes too early waits, one let go is lost)
        kind, usual = self.s.get("make"), (names["PULL"], names["PULL_ON"])
        if kind and kind["once"]:
            names["PULL"], names["PULL_ON"] = kind["pull"], kind["pull"] - PULL_UP
        try:
            return own["trigger"](self, f, tick, fire)
        finally:
            names["PULL"], names["PULL_ON"] = usual

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        s = self.s
        if s.get("later") and "goal" in s and hasattr(self, "middle_of_actor") and step_of(self, self.goals[s["goal"]]) in STILL:
            s["actors"] = carried(self, reads)
        now, other = s.get("rounds") or (None, None)
        have = now + (other or 0) if s.get("later") and tick is not None and pos is not None and "play" in s and now is not None else None
        if have is not None and not s.get("take") and have <= FEW and not 0 <= tick - s.get("looked_round", -EVERY) < EVERY:
            s["looked_round"] = tick
            found = lying(self, reads.get(names["POOL"]), lambda kind: make(self, reads, kind))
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
        if s.get("later") and tick is not None and pos is not None and "play" in s:
            stock(self, tick, reads, pos)
        return own["later_sample"](self, seconds, tick, reads, scripts, pos, fw)

    def stock(self, tick, reads, pos):
        """With an armoured enemy about and hardly a grenade left: the nearest one that lies there (the unit takes it up as
        it walks over it)."""
        s = self.s
        hard, have = s.get("armoured") or (), s.get("grenades")
        if have is None or sum(have) > 1 or not any(a[1] in hard and math.dist(a[3], pos) <= AGAINST for a in s.get("actors") or ()):
            s["bomb"] = None
        elif not 0 <= tick - s.get("bombs_looked", -EVERY) < EVERY:
            s["bombs_looked"] = tick
            went = s.setdefault("bombs_went", {})
            near = [g for g in grenades(self, reads.get(names["POOL"])) if math.dist(g[1][:2], pos[:2]) <= NEAR and
                    -DOWN <= g[1][2] - pos[2] <= UP and not 0 <= tick - went.get(g[0], -AGAIN) < AGAIN]
            was, s["bomb"] = s.get("bomb"), min(near, key=lambda g: math.dist(g[1], pos)) if near else None
            if s["bomb"] and (not was or was[0] != s["bomb"][0]):
                self.log("t%d %d grenades in hand, %d lie near: one %.1f away at %s" % (
                    tick, sum(have), len(near), math.dist(s["bomb"][1], pos), self.where(s["bomb"][1])))

    def dry(self):
        # (the driver takes one it has just picked up for loaded until ten bursts did nothing, counted anew from every harm
        # that anything near comes to. What is left in it is read, so a spent one is spent)
        now, other = self.s.get("rounds") or (None, None)
        if not self.s.get("later") or now is None:
            return own["dry"](self)
        return now == 0 and not other

    def take(self, tick, pos, fw):
        before, w = self.s.get("take"), self.s.get("loose")
        if w and not before and scant(self, tick, pos) and straight(self, pos, w[1]):
            first, second = self.s["rounds"]
            # (the button changes the weapon in hand for the one that lies there: the poorer one into the hand first)
            self.s["take"] = {"t0": tick, "place": w[1], "walks": 0, "tries": 0, "held": None, "had": first + (second or 0),
                              "spare": second is not None and first > second, "few": True}
            self.s.pop("pending", None)
            self.send(["+0 stick left 0 0"])
            self.log("t%d %d rounds left: first to the weapon at %s" % (tick, first + (second or 0), self.where(w[1])))
        got = own["take"](self, tick, pos, fw)
        now = self.s.get("take")
        if w and now and now is not before:
            self.s["loose_went"][w[0]], self.s["loose"] = tick, None
        elif now and now is not before and not self.s.get("later"):
            self.s.setdefault("loose_went", {}).update((x[0], tick) for x in self.s.get("loose_near") or () if x[1] == now["place"])
        if self.s.get("later") and now and now.get("held") is None and not now.get("via"):
            far, least = math.dist(now["place"][:2], pos[:2]), now.get("least")
            if least is None or far <= least[0] - NEARER or least[1] > tick:
                now["least"] = (far, tick)
            elif far > REACH and tick - least[1] > STUCK:
                self.log("t%d no nearer than %.1f to the weapon at %s: it stays there" % (tick, far, self.where(now["place"])))
                self.s.pop("take")
                self.send(["+0 stick left 0 0"])
                return False
        return got

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        # (over a planned way to a weapon that is not in reach of a straight walk, but not while the level wants the unit to
        # stand still, to use something or, boarding.py's car_since, to board what is in reach)
        s, w, step, g = self.s, self.s.get("loose"), step_of(self, goal), self.s.get("bomb")
        if g and step in (None, "wait", "stand"):
            since = s.get("bomb_way")
            if not since or since[0] != g[0] or since[1] > tick:
                since = s["bomb_way"] = (g[0], tick)
            if math.dist(g[1][:2], pos[:2]) < 0.4 or tick - since[1] > LONG:
                s["bombs_went"][g[0]], s["bomb"] = tick, None       # (come to, or out of reach)
            elif straight(self, pos, g[1]):
                self.push(pos, fw, g[1], 8, tick, "later")
                s.pop("pending", None)
                s["later_moves"] = True
                return
            else:
                self.later_go(seconds, tick, reads, pos, fw, ("foe", g[0]), {"point": tuple(g[1]), "near": 0.3})
                return
        if w and (step in (None, "wait", "stand") or step == "board" and not s.get("car_since")) and (self.dry() or scant(self, tick, pos)):
            since = s.get("loose_way")
            if not since or since[0] != w[0] or since[1] > tick:
                since = s["loose_way"] = (w[0], tick)
            if tick - since[1] > LONG or tick - s.get("later_left", {}).get(w[0], -AGAIN) < LONG:
                s["loose_went"][w[0]], s["loose"] = tick, None
            elif not s["fallen"]:
                self.later_go(seconds, tick, reads, pos, fw, ("foe", w[0]), {"point": tuple(w[1]), "near": 0.8})
                return
        own["later_walk"](self, seconds, tick, reads, pos, fw, goal)

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s = self.s
        w, t = s.get("loose"), s.get("take")
        if s.get("later") and s.get("bomb") and math.dist(s["bomb"][1], pos) <= BOMB_NEAR and not any(
                self.enemy(a[2]) and math.dist(a[3], pos) <= BESIDE for a in s.get("actors") or ()):
            return False                    # (shots win nothing against an armoured one: the grenade first)
        if s.get("later") and self.dry() and (
                t and t["t0"] <= tick <= t["t0"] + 300 and not t.get("via") or w and math.dist(w[1], pos) <= QUICK):
            return False                    # (blows alone win little: the weapon first)
        if t and t.get("few") and t["t0"] <= tick <= t["t0"] + FETCH or not t and w and math.dist(w[1], pos) <= QUICK and \
                scant(self, tick, pos):
            return False                    # (nor do a few rounds)
        if not s.get("later"):
            return own["fight"](self, seconds, tick, pos, fw, *more, **named)
        let, around = s.setdefault("unhurt", {}), s.get("actors")
        for k in [k for k, v in let.items() if not 0 <= tick - v["t"] < PAST]:
            del let[k]                      # (long ago, or the level was set back since)
        # (a squad found armoured stays so for the level, set backs and all; the driver's own table of those it does not go up to,
        # and fights only where they are near, is kept by goal)
        hard, goal = s.setdefault("armoured", set()), self.goals[s["goal"]] if "goal" in s else None
        known, own_marks = names.get("ARMOURED"), s.setdefault("armoured_at", set())
        # (but not one of which more than a pair is there, nor one that has come to harm: blows had only missed it)
        was = s.get("hard_left", {})
        s["hard_left"] = dict((a[0], a[5]) for a in around or () if a[1] in hard and len(a) > 5 and a[5] is not None)
        for squad in [q for q in hard if sum(a[1] == q for a in around or ()) > PAIR or any(
                a[1] == q and was.get(a[0], 0.0) - s["hard_left"].get(a[0], 9.0) >= HARM for a in around or ())]:
            hard.discard(squad)
            for g in [g for g, q in own_marks if q == squad and known is not None]:
                known[g] = tuple(q for q in known.get(g, ()) if q != squad)
                own_marks.discard((g, squad))
            self.log("t%d squad %s is not armoured after all" % (tick, squad))
        for squad in sorted(hard - set(known.get(goal, ()))) if known is not None else ():
            known[goal] = tuple(known.get(goal, ())) + (squad,)
            own_marks.add((goal, squad))
        if self.dry():
            s["actors"] = [a for a in around or () if a[1] not in hard and let.get(a[0], {}).get("n", 0) < BLOWS]
            if any(a[1] in hard and math.dist(a[3], pos) <= PASSED for a in around or ()) and isinstance(goal, int) and \
                    hasattr(self, "run_for") and not 0 <= tick - s.get("ran_past", -RUN) < RUN + 300:
                s["ran_past"] = tick
                s["actors"] = around
                self.run_for(seconds, tick, pos, "nothing in hand, and one beside it that blows do not hurt", RUN)
                return False
        f, usual, table = s.get("fight") or {}, self.o, None
        before = f.get("blows", 0)
        near = min((a for a in around or () if self.enemy(a[2])), key=lambda a: math.dist(a[3], pos), default=None)
        if near and near[1] in hard and not self.dry():
            # (its own blows are the worst it has: from farther off, and fired at. The driver's table would have it fired at
            # only where it is at arm's length: a unit stood by a pair for a minute with a full weapon. And it is not let
            # be because some shots took nothing)
            self.o = dict(usual, step_away=APART, melee=0.0, charge=0, dry=0)
            if known is not None:
                table, known[goal] = known.get(goal, ()), tuple(q for q in known.get(goal, ()) if q not in hard)
        elif "goal" in s and step_of(self, self.goals[s["goal"]]) in STILL:
            # (and with nothing to fire only one at arm's length)
            far = 2.2 if self.dry() else max(HELD_RANGE, usual["fight_range"])
            self.o = dict(usual, fight_range=far, fight_near=min(far, usual["fight_near"]))
        elif few(self):
            self.o = dict(usual, fight_range=min(NIGH, usual["fight_range"]), charge=1)     # (no round from afar, and up to it for a blow)
        try:
            return own["fight"](self, seconds, tick, pos, fw, *more, **named)
        finally:
            self.o, s["actors"], f = usual, around, s.get("fight") or {}
            if table is not None:
                known[goal] = table
            a = next((a for a in around or () if a[0] == f.get("target")), None)
            if a and f.get("blows", 0) > before and len(a) > 5 and a[5] is not None and math.dist(a[3], pos) <= REACH:
                v = let.get(a[0])
                if not v or a[5] < v["left"] - LITTLE:
                    v = let[a[0]] = {"n": 0, "left": a[5]}
                v["n"], v["t"] = v["n"] + 1, tick
                if v["n"] == BLOWS and sum(b[1] == a[1] for b in around) <= PAIR:
                    self.log("t%d %d blows took nothing from actor %d (squad %s): not gone up to, and let be with nothing in "
                             "hand" % (tick, BLOWS, a[0], a[1]))
                    hard.add(a[1])

    def throw(self, f, tick, pos, d, a):
        # (the driver keeps them for two enemies together or one with more strength than these have; not beside a friend)
        s = self.s
        if a[1] not in s.get("armoured", ()):
            return own["throw"](self, f, tick, pos, d, a)
        if not THROW[0] <= d <= THROW[1] or not any(s.get("grenades") or ()) or 0 <= tick - s.get("threw", -THROWN) < THROWN or any(
                not self.enemy(b[2]) and math.dist(b[3], pos) > 0.5 and math.dist(b[3], a[3]) <= 2.0 for b in s.get("actors") or ()):
            return None
        s["threw"] = tick
        self.log("t%d a grenade at an armoured one, %.1f away, %s left of it" % (tick, d, a[5] if len(a) > 5 else "-"))
        return "press left-trigger 4t"

    def shield(self, seconds, tick, pos, fw):
        s = self.s
        if s.get("later") and "goal" in s and step_of(self, self.goals[s["goal"]]) in STILL:
            # (on a ship the places it has walked are over the water by now: it was lost going back to one)
            for k in ("retreat", "return", "trail", "trail_full"):
                s.pop(k, None)
            return False
        return own["shield"](self, seconds, tick, pos, fw)
    def restored(self, seconds, tick, pos):
        # (the driver stands 300 ticks at a checkpoint it is set back to for the second time. In 95 of them a level took two
        # guards away who had full weapons, 19 off, and the unit went on with 11 rounds: with so few it stands for its shield only)
        usual = self.o
        if few(self):
            self.o = dict(usual, restore_stand=0)
        try:
            return own["restored"](self, seconds, tick, pos)
        finally:
            self.o = usual
    if hasattr(driver, "restored"):
        own["restored"], driver.restored = driver.restored, restored
    driver.later_sample, driver.later_walk, driver.take = later_sample, later_walk, take
    driver.fight, driver.shield, driver.dry, driver.actors, driver.single = fight, shield, dry, actors, single
    driver.trigger = trigger
    if hasattr(driver, "throw"):
        own["throw"], driver.throw = driver.throw, throw
    return True
