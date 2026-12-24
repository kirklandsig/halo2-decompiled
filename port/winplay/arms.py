"""port/winplay/arms.py: weapons that lie about on the later levels, for port/play's driver.

With its weapons dry the driver goes to where an enemy it beat has fallen. On
the later levels that is often no help: what fell there is as dry, or slid off,
or was no weapon at all, and the unit then goes into the next fight with blows
alone. add() has the driver look at what does lie there: every weapon in the
game's own list of objects that nobody carries, how far it is, and what is left
in it. The nearest one with rounds takes the place of the remembered falls, and
a fight that has to be fought with nothing waits while the unit fetches one that
is near enough. An enemy whose armour takes the blows is not gone up to
again: the unit steps back and fires at it, and with nothing in hand it runs on
past. Where a level holds the unit still, as on a ship, it fires farther than it
does elsewhere. driven.py calls add() for every copy of the driver it loads.

Python 3, standard library only.
"""

import math
import struct

WEAPON = 2                      # an object's kind in the list of objects
PARENT, PLACE, COUNTS, SPENT = 0x14, 0x64, 0x22a, 0x184     # who carries it, where it is, its rounds, the share of its charge spent
FEW = 24                        # with so many rounds or fewer in both weapons together the unit looks round
EVERY = 45                      # ticks between two looks
NEAR, UP, DOWN = 12.0, 1.5, 0.9     # so far off at the most, and so far up or down: from deeper there may be no way back up
STRAIGHT, KNOWN, FLAT = 1.5, 4.5, 0.5       # so near the driver walks straight to it; farther only where it knows the floor
LONG = 600                      # ticks on the way to one before it is given up
KEEP = 1.5                      # the weapon chosen stays the one until another is so much nearer
QUICK = 4.0                     # so near a weapon is fetched before the fight goes on
LEAST = 12                      # so many rounds, or hundredths of a charge, more than the unit has are worth the way
AGAIN = 1800                    # ticks before one that was gone to is gone to again
PAIR, HARM = 2, 0.3             # more than so many of a squad, or so much harm to one between two looks, and it is none of those
PASSED, RUN = 6.0, 500          # an armoured one so near is run past with nothing in hand, for so many ticks
APART = 4.5                     # the unit steps back from an armoured enemy that is nearer than this
STILL = ("hold", "aboard")      # the steps of a level's list that keep the unit where it is, or on what carries it
HELD_RANGE = 14.0               # so far off an enemy is fired at where the level holds the unit still: it cannot go to cover
PULLS = 10                      # so many pulls of the trigger that cost a weapon nothing, and it is taken for a blade
REACH = 1.0                     # a blow at one farther off than this may have missed
BLOWS, LITTLE, PAST = 5, 0.1, 1500      # so many blows that took no more than this, and its squad counts as armoured


def left_in(raw, charged):
    """The rounds in a weapon's record, or the hundredths of its charge, and whether that is known. A record with
    neither may be a full one that fires from a charge, or an empty one with a magazine: charged, by the number of the
    weapon's definition, says which where the unit has carried one or a used one has been seen."""
    spare, loaded = struct.unpack_from("<2h", raw, COUNTS)
    spent, = struct.unpack_from("<f", raw, SPENT)
    kind, = struct.unpack_from("<I", raw)
    if max(spare, loaded) > 0:
        return max(spare, 0) + max(loaded, 0), True
    if 0.0 < spent <= 1.0:
        charged[kind] = True
        return int(100 * (1.0 - spent) + 0.5), True
    return (100, True) if charged.get(kind) else (0, kind in charged)


def lying(driver, pool, charged, no_guns=(), size=2048):
    """The weapons nobody carries, as (handle, place, what is left in it, whether that is known), but for the kinds in no_guns."""
    heads = driver.memory(pool, 12 * size) if isinstance(pool, int) and pool else None
    got = []
    for i in range(size if heads else 0):
        salt, flags, sort, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
        raw = driver.memory(at, COUNTS + 4) if flags & 1 and sort == WEAPON and at else None
        if raw is None:
            continue
        kind, parent = (struct.unpack_from("<I", raw, o)[0] for o in (0, PARENT))
        if parent & 0xffff != 0xffff or kind in no_guns:
            continue
        place = struct.unpack_from("<3f", raw, PLACE)
        if all(math.isfinite(v) and abs(v) < 1e5 for v in place):
            got.append((salt << 16 | i, place) + left_in(raw, charged))
    return got


def no_gun(s, kind, handle, left, pulls):
    """Whether the weapon in hand is one that is not fired: PULLS pulls of the trigger with it cost it nothing (a blade). Its
    kind is remembered."""
    known, g = s.setdefault("no_guns", set()), s.get("gun")
    if g is None or (handle, left) != g[:2] or pulls < g[2]:
        s["gun"] = (handle, left, pulls)
    elif left and pulls - g[2] >= PULLS and kind is not None:
        known.add(kind)
    return kind in known


def choice(weapons, pos, went, tick, last=None, have=0):
    """The one to go to: on this floor and within NEAR, not gone to lately, known to be loaded before one that may be, and
    with more in it than the unit has left.
    The last one chosen stays it until another is nearer by KEEP, or the unit would turn from one to the other."""
    left = [w for w in weapons if math.dist(w[1][:2], pos[:2]) <= NEAR and -DOWN <= w[1][2] - pos[2] <= UP and
            not 0 <= tick - went.get(w[0], -AGAIN) < AGAIN and (w[2] >= have + LEAST or not w[3])]
    return min(left, key=lambda w: (not w[3], math.dist(w[1], pos) - (KEEP if w[0] == last else 0.0))) if left else None


def step_of(driver, goal):
    """What the level's list has the unit do at a goal: None at a volume, else the first word of the step it is at."""
    steps = driver.later_level()["waits"].get(goal) if not isinstance(goal, int) else None
    return steps[min(driver.s.get("later_step", {}).get(goal, (0,))[0], len(steps) - 1)][0] if steps else None


def straight(driver, pos, to):
    """Whether the driver may walk straight to a place: it is beside the unit, or the floor is known to go on as far."""
    far, safe = math.dist(to[:2], pos[:2]), getattr(driver, "later_safe", None)
    return abs(to[2] - pos[2]) <= FLAT and (far <= STRAIGHT or safe is not None and far <= KNOWN and bool(safe(pos, to, far)))


def add(driver, names):
    """The look round put into a driver's class; names: the module it is from. False where it has no such rule to help."""
    used = ("later_sample", "later_walk", "later_go", "take", "fight", "shield", "dry", "memory")
    if getattr(driver, "looks_for_arms", False) or not all(hasattr(driver, n) for n in used) or not all(
            n in names for n in ("POOL", "HELD", "magazine_specs", "charged")):
        return False
    own = dict((n, getattr(driver, n)) for n in ("later_sample", "later_walk", "take", "fight", "shield", "dry"))
    driver.looks_for_arms = True

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        s = self.s
        now, other = s.get("rounds") or (None, None)
        if s.get("later") and tick is not None and pos is not None and "play" in s and now is not None:
            slot = reads.get(names["HELD"])
            kind = reads.get(names["magazine_specs"](slot & 0xff)[0]) if isinstance(slot, int) and slot & 0xff < 4 else None
            s["blade"] = no_gun(s, kind, s.get("weapon"), now, s.get("pulls", 0))
            have = (0 if s["blade"] else now) + (other or 0)
        else:
            have = None
        if have is not None and not s.get("take") and have <= FEW and not 0 <= tick - s.get("looked_round", -EVERY) < EVERY:
            s["looked_round"] = tick
            for i in range(4):
                kind = reads.get(names["magazine_specs"](i)[0])
                if isinstance(kind, int) and names["charged"](reads, i) is not None:
                    s.setdefault("charged_kinds", {}).setdefault(kind, names["charged"](reads, i))
            found = lying(self, reads.get(names["POOL"]), s.setdefault("charged_kinds", {}), s["no_guns"])
            w = s["loose"] = choice(found, pos, s.setdefault("loose_went", {}), tick, (s.get("loose") or (None,))[0], have)
            s["fallen"] = [(w[1], tick)] if w and straight(self, pos, w[1]) else []
            if w and s.get("loose_said") != w[0]:
                s["loose_said"] = w[0]
                self.log("t%d %d rounds left, %d weapons lie about: one with %s, %.1f away at %s" % (
                    tick, have, len(found), w[2] if w[3] else "an unknown charge", math.dist(w[1], pos), self.where(w[1])))
        return own["later_sample"](self, seconds, tick, reads, scripts, pos, fw)

    def dry(self):
        # (the driver takes one it has just picked up for loaded until ten bursts did nothing, counted anew from every harm
        # that anything near comes to. What is left in it is read, so a spent one is spent)
        now, other = self.s.get("rounds") or (None, None)
        if not self.s.get("later") or now is None:
            return own["dry"](self)
        return (now == 0 or self.s.get("blade", False)) and not other

    def take(self, tick, pos, fw):
        before = self.s.get("take")
        got = own["take"](self, tick, pos, fw)
        w, now = self.s.get("loose"), self.s.get("take")
        if w and now and now is not before:
            self.s["loose_went"][w[0]], self.s["loose"] = tick, None
        return got

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        # (over a planned way to a weapon that is not in reach of a straight walk, but not while the level wants the unit to
        # stand still or to use something)
        s, w = self.s, self.s.get("loose")
        if w and step_of(self, goal) in (None, "wait", "stand") and self.dry():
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
        if s.get("later") and self.dry() and (
                t and t["t0"] <= tick <= t["t0"] + 300 and not t.get("via") or w and math.dist(w[1], pos) <= QUICK):
            return False                    # (blows alone win little: the weapon first)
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
        f, usual = s.get("fight") or {}, self.o
        before = f.get("blows", 0)
        if any(a[0] == f.get("target") and a[1] in hard for a in around or ()):
            # (its own blows are the worst it has: from farther off, and fired at)
            self.o = dict(usual, step_away=APART, melee=0.0)
        elif "goal" in s and step_of(self, self.goals[s["goal"]]) in STILL:
            # (and with nothing to fire only one at arm's length)
            far = 2.2 if self.dry() else max(HELD_RANGE, usual["fight_range"])
            self.o = dict(usual, fight_range=far, fight_near=min(far, usual["fight_near"]))
        try:
            return own["fight"](self, seconds, tick, pos, fw, *more, **named)
        finally:
            self.o, s["actors"], f = usual, around, s.get("fight") or {}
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

    def shield(self, seconds, tick, pos, fw):
        s = self.s
        if s.get("later") and "goal" in s and step_of(self, self.goals[s["goal"]]) in STILL:
            # (on a ship the places it has walked are over the water by now: it was lost going back to one)
            for k in ("retreat", "return", "trail", "trail_full"):
                s.pop(k, None)
            return False
        return own["shield"](self, seconds, tick, pos, fw)
    driver.later_sample, driver.later_walk, driver.take = later_sample, later_walk, take
    driver.fight, driver.shield, driver.dry = fight, shield, dry
    return True
