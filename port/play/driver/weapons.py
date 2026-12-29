"""Track the unit's weapons and ammunition and fetch another weapon when needed.

Start with Weapons.weapon_in_hand for what the unit carries at each sample.
Weapons.take starts or continues a trip to a weapon on the ground or one the level keeps at a known place."""
import math
import struct

from driver import levels, watches
from driver.both_hands import TAKE_LEFT
from driver.geometry import flat
from driver.levels import level7
from driver.walk import push_ticks
from driver.watches import number

OTHER_WEAPON = "press y-button 4t"          # the button that changes the weapon in hand
LOAD = "press x-button 4t"  # and the one that loads the weapon in hand
LOAD_UNDER, LOAD_AGAIN = 0.5, 150           # done under this share of a full magazine; ticks to the next try
# when the action button, which loads too, was last held at a control or over a blade, and the ticks it is let be after
ACTIONS, ACTION_FOR = ("pressed6", "pressed7", "grab7"), 45
BLADE_FOR = 2               # a blade stays in hand beside a gun with so few rounds
# rounds in both weapons at which the unit goes to those the level keeps, where the goal says no more
ARMS_UNDER = 200
TAKE_UNDER = 60             # and in one, the other dry, at which it goes to one that lies about
WORTH = 12                  # so much has to be left in one that is gone to
LOOK_EVERY = 45             # ticks between two looks at what lies about
FETCH_AGAIN = 1800          # ticks after which one that was gone to may be gone to again
ARMS_AGAIN = 3000           # ticks after which a weapon the level keeps may be gone to again
WALLED_AGAIN = 300          # and after a trip that ended at a wall
TAKE_FOR, KEPT_FOR = 500, 900               # ticks a trip to a weapon that lies about and to a kept one may take
# An energy weapon that has overheated does not fire until it is nearly cold, for some 75 ticks. So the trigger is let go
# at the first share of that heat, for the shots that still come, and pulled again at the second. COLD is the least such
# share, for a weapon that a shot or two overheat
HOT, COOL, COLD = 0.7, 0.3, 0.05
# On level 5 the driver checks for an explosive weapon initially and after a successful pickup.
# It marks the weapon in hand if it reads no charge type and counts 1 to BURSTS_WITH rounds in both hands together.
# It blasts whoever stands near. The code says it bursts. s["bursting"] is its handle, or -1 for none.
BURSTS_WITH = 8
# A weapon still firing after release loses rounds for consecutive samples in this interval after the last command.
MAX_DROP_PER_SAMPLE = 20
MIN_TRIGGER_AGE, MAX_TRIGGER_AGE = 60, 2000     # ticks, upper bound excluded
FIRING_SAMPLES = 4
# pushes toward a weapon's spot, on a rack or on the floor, before the button is held there; and toward each spot beside it
# that is tried after that
WALKS_MOST, WALKS_AGAIN = 6, 2

# The goals around volume 17 allow longer walks to weapons as ammunition runs low.
RACK_GOALS = (17, 41, 40)
PLENTY_OF_ROUNDS, LOW_ON_ROUNDS = 120, 60
SHORT_RACK_WALK, MEDIUM_RACK_WALK, LONG_RACK_WALK = 3.5, 9.0, 99.0


def choose_rack_walk_limit(rounds):
    """Return the longest walk to a rack allowed by the total rounds in both weapons."""
    if rounds > PLENTY_OF_ROUNDS:
        return SHORT_RACK_WALK
    if rounds > LOW_ON_ROUNDS:
        return MEDIUM_RACK_WALK
    return LONG_RACK_WALK


class Weapons:
    """What the unit carries and what it goes for.

    s["take"] is the trip to a weapon: "t0" its first tick, "place" the weapon's place, "walks" the push count
    toward the current spot,
    which starts at WALKS_MOST - WALKS_AGAIN on a retry, "tries" the times the button was held for nothing,
    "held" the tick it was last held, None
    before that and after a try for nothing, and "weapon" the weapon in the hand then. The rest is there where it applies.
    "via" and "back" are the places of the way there and back, for a weapon that the level keeps.
    "had" is the rounds as the trip began: 20 more end it. "spare" says that the second weapon is given up, so it
    comes into the hand first. "changed" is the tick the driver requests the switch.
    "bursts" says that the one given up has explosive rounds.
    "left" says that the weapon is for the left hand."""

    # ---- what is in the hand

    def weapon_in_hand(self, tick, reads):
        """Read what the unit carries at this sample into s, and act on it. Keeps the rounds left in s["rounds"] as (in
        both hands, the most in another weapon), what the weapon in the right hand is in s["in_hand"], which ones are
        blades, which one bursts, and the grenades. May change the weapon or pull the trigger, and looks for weapons
        that lie about."""
        s, before = self.s, self.s.get("rounds")
        makes = self.makes_carried(reads)
        s["blades"] = [weapon for weapon, make in makes.items() if make and not make.fires]
        s["rounds"], s["weapon"] = self.rounds_now(reads, (s["blades"] or (None,))[0]), watches.weapon_held(reads)
        s["in_hand"] = makes.get(s["weapon"])
        if s["rounds"][0] and s.get("fresh") == s["weapon"]:
            s.pop("fresh")                  # (its rounds can be read: from now on 0 means none)
        self.left_hand(tick, reads, makes)
        self.mind_the_heat(reads, makes)
        if s["weapon"] is not None and s["weapon"] != s.get("weapon_said"):
            slot = reads[watches.HELD] & 0xff
            spent = number(reads.get(watches.weapon_specs(slot).spent))
            s["weapon_said"], s["energy"] = s["weapon"], bool(watches.charged(reads, slot))
            self.log("t%d another weapon in hand: rounds %s and %s, %s%s, of its charge spent %s" % (
                (tick,) + s["rounds"] + (
                "a blade" if s["weapon"] in s["blades"] else "it fires from a charge" if s["energy"] else
                "it has a magazine", ", a shot a pull, every %d ticks" % self.pull_ticks()[0] if self.single() else "",
                "-" if spent is None else "%.2f" % spent)))
        self.blade_by_need(tick)
        held = reads.get(watches.GRENADES)
        s["grenades"] = tuple(b if b < 128 else 0
                              for b in struct.pack("<H", held & 0xffff)) if isinstance(held, int) else None
        now, _ = s["rounds"]
        if self.level == 5 and "bursting" not in s and now is not None and not s.get("energy"):
            s["bursting"] = s["weapon"] if 0 < now <= BURSTS_WITH else -1
        if before and None not in before + s["rounds"] and any(abs(a - b) > 20 for a, b in zip(before, s["rounds"])):
            self.log("t%d the rounds read %d and %d (%d and %d the sample before)" % ((tick,) + s["rounds"] + before))
        self.fires_on(tick, before)
        self.look_for_weapons(tick, reads)

    def mind_the_heat(self, reads, makes):
        """Note in s["cooling"] whether the trigger is let be until the weapon in either hand has cooled. A weapon is hot at
        HOT, or sooner if one more shot would overheat it. The threshold never falls below COLD."""
        cooling = False
        for hand in (watches.RIGHT, watches.LEFT):
            weapon = watches.weapon_held(reads, hand)
            make = makes.get(weapon)
            hot = max(COLD, min(HOT, 1.0 - make.shot_heat)) if make else HOT
            cooling |= self.heat_of(reads, weapon, make) >= (min(COOL, hot) if self.s.get("cooling") else hot)
        self.s["cooling"] = cooling

    def fires_on(self, tick, before):
        """Pulls the trigger once to stop a weapon that keeps firing after the trigger is released.
        Detects it by a steady drop in rounds over successive samples some time after the last trigger command."""
        s, (now, _), (then, _) = self.s, self.s.get("rounds") or (None, None), before or (None, None)
        less = then - now if None not in (then, now) else 0
        age = tick - s.get("trigger_line_at", tick)
        if s.get("trigger") or not 0 < less <= MAX_DROP_PER_SAMPLE or not MIN_TRIGGER_AGE <= age < MAX_TRIGGER_AGE:
            s["fires_on"] = 0
            return
        s["fires_on"] = s.get("fires_on", 0) + 1
        if s["fires_on"] >= FIRING_SAMPLES:
            s["fires_on"] = 0
            self.log("t%d the weapon fires on by itself, %d ticks after the trigger's last line, %d rounds left: one "
                     "pull to end it" % (tick, age, now))
            self.send(["+0 press right-trigger 3t"])

    def makes_carried(self, reads):
        """Map carried weapon handles to their Make, or None if make_of cannot read it.
        Skip weapons without a valid handle or a readable kind. Return an empty dict without the definition table."""
        table, got = reads.get(watches.DEFINITIONS), {}
        for i in range(4) if isinstance(table, int) else ():
            handle, kind = reads.get(watches.weapon_specs(i).handle), reads.get(watches.magazine_specs(i)[0])
            if isinstance(handle, int) and handle & 0xffff != 0xffff and isinstance(kind, int):
                got[handle] = self.make_of(kind, table)
        return got

    def blade_in_hand(self):
        """Whether a blade is in the hand. In a fight its trigger is let be: that blow is a leap, over any edge.
        On level 7 the driver also uses the trigger to cut the core's parts."""
        return self.s.get("weapon") in (self.s.get("blades") or ())

    def other_is_better(self):
        """Whether the other weapon has rounds, and beside a blade in the hand more than BLADE_FOR."""
        _, other = self.s.get("rounds") or (None, None)
        return (other or 0) > (BLADE_FOR if self.blade_in_hand() else 0)

    def blade_by_need(self, tick):
        """Switch away from a blade when the other weapon has more than BLADE_FOR rounds.
        Switch back when dry() says the weapons are empty, except on the later levels, where port/winplay's rules
        see to the weapons. Skip both switches during a pickup, while seated, for 60 ticks after the last
        blade check in strike() or for 150 ticks after the switch request recorded in s["swapped"]."""
        s = self.s
        change = self.other_is_better() if self.blade_in_hand() else s["blades"] and self.dry() and not s.get("later")
        if change and not s.get("take") and not s.get("seat") and \
                not 0 <= tick - s.get("cutting", -1000) < 60 and not 0 <= tick - s.get("swapped", -1000) < 150:
            self.change_weapon(tick)

    def change_weapon(self, tick):
        """The other weapon into the hand. It shows some 60 ticks later: pressed again before that, the change is
        undone."""
        self.s["swapped"] = tick
        self.send(["+0 " + OTHER_WEAPON])

    def load_in_a_lull(self, tick, reads, pos):
        """Loads the weapon in hand while no enemy is near or fought and the magazine is less than half full.
        The game can reload by itself when the magazine holds too few rounds for a shot, even in the middle
        of a fight. Skip the driver's reload on later levels and while the same button is held for something else."""
        s, held = self.s, reads.get(watches.HELD)
        slot = held >> watches.RIGHT & 0xff if isinstance(held, int) else None
        if slot not in range(4) or s.get("later") or any(k in s for k in ("rush", "board", "unseat")) or \
                s.get("take") or s.get("seat") or (s.get("fight") or {}).get("on") or \
                0 <= tick - s.get("hit_at", -10000) < 60 or \
                any(0 <= tick - s.get(k, -1000) < ACTION_FOR for k in ACTIONS):
            return
        both, most = reads.get(watches.weapon_specs(slot).rounds), reads.get(watches.magazine_specs(slot)[2])
        if not isinstance(both, int) or not isinstance(most, int):
            return
        left, loaded = both & 0xffff, both >> 16 & 0xffff
        if left and loaded < LOAD_UNDER * (most & 0xffff) and self.alone(pos) and \
                not 0 <= tick - s.get("swapped", -1000) < 60 and not 0 <= tick - s.get("loads_at", -1000) < LOAD_AGAIN:
            s["loads_at"] = tick
            self.log("t%d nobody near: the weapon in hand is loaded, with %d in it and %d left" % (tick, loaded, left))
            self.send(["+0 " + LOAD])

    def total_rounds(self):
        """Count the rounds in both weapons, treating unread counts as zero."""
        return sum(n or 0 for n in self.s.get("rounds") or ())

    def dry(self):
        """Whether the weapon in hand reads empty and no rounds are known in the other. One just taken may still fire, so
        that one is not dry for 10 full bursts of fire (count_burst in shooting.py), counted again from each that does
        harm."""
        s = self.s
        now, other = s.get("rounds") or (None, None)
        if s.get("fresh") is not None and s["fresh"] == s.get("weapon") and s.get("fresh_bursts", 0) < 10:
            return False
        return now == 0 and not other

    def short(self):
        """Return True when the combined round count is low enough to seek a weapon kept by the level.
        A goal can raise the default threshold. On levels 6 and 7, a nonzero threshold for the goal
        replaces the default, even when it is lower."""
        now, other = self.s.get("rounds") or (None, None)
        under = levels.ARMS_UNDER.get(self.goal, 0)
        # (there that number alone, for weapons that hold a charge of 100)
        if not (self.level in (6, 7) and under):
            under = max(ARMS_UNDER, under)
        return now is not None and now + (other or 0) <= under

    # ---- another one

    def spare(self, tick):
        """Whether the unit, unhurt, may change its second weapon: the first is low and the second dry, or, on board of
        the fifth level's platform, it is the one that bursts, which is not fired there. Not with a weapon in each hand:
        the button would put the left one down first."""
        s, (now, other) = self.s, self.s.get("rounds") or (None, None)
        low = bool(now) and other == 0 and now <= TAKE_UNDER
        return not s.get("left") and self.calm(tick) and (low or now is not None and self.blasts())

    def holds_blast(self):
        """Whether the weapon in hand is the one whose rounds burst, and has some left."""
        s, (now, _) = self.s, self.s.get("rounds") or (None, None)
        return bool(now) and s.get("bursting") is not None and s["bursting"] == s.get("weapon")

    def blasts(self):
        """Whether the weapon that bursts is the second one, on board of the platform."""
        s = self.s
        return s.get("on_deck") is not None and s.get("bursting") not in (None, -1, s.get("weapon"))

    def look_for_weapons(self, tick, reads):
        """Record weapons worth taking as (place, tick of this search).
        The driver checks their distance from the unit when it chooses a trip.
        Fill s["weapons_lying"] when the unit needs a replacement. Fill s["beside"] with weapons
        that fit the left hand on either kind of search. begin_take_left checks that the hand is free
        before starting a trip. On later levels, port/winplay handles the search."""
        s = self.s
        wants = self.dry() or self.spare(tick)
        if s.get("later") or s.get("take") or not (wants or self.wants_left(tick)) or \
                0 <= tick - s.get("looked_at", -LOOK_EVERY) < LOOK_EVERY:
            return
        s["looked_at"] = tick
        been = s["weapons_tried"] = [(q, t) for q, t in s.get("weapons_tried", ()) if 0 <= tick - t < FETCH_AGAIN]
        near = [(place, make) for place, left, make in self.weapons_lying(reads)
                if left >= WORTH and all(flat(place, q) > 0.5 for q, _ in been)]
        s["weapons_lying"] = [(place, tick) for place, _ in near] if wants else []
        s["beside"] = [(place, tick) for place, make in near if self.fits_left(make)]

    def arms(self, tick, pos, only_ask=False):
        """Return the shortest eligible route to a known weapon in ARMS, or None if none qualifies.
        The unit must be in the route's box. A long walk back through rooms requires low ammunition.
        Skip a weapon after two fruitless trips unless both weapons are dry.
        Normally record the trip and return world coordinates from the nearest waypoint onward.
        With only_ask, return the whole route in the start's frame without recording a trip."""
        s = self.s
        known = levels.ARMS.get(self.goal, ()) if "goal" in s and "origin" in s else ()
        went = s["arms"] = {k: at for k, at in s.get("arms", {}).items() if tick - ARMS_AGAIN <= at <= tick}
        if not known:
            return None
        at = self.frame(pos)
        vain = {} if self.dry() else s.get("arms_vain", {})
        routes = []
        for way, (x0, x1, y0, y1) in known:
            if way[-1] in went or vain.get(way[-1], 0) >= 2:
                continue
            if not (x0 <= at[0] <= x1 and y0 <= at[1] <= y1):
                continue
            nearest = min(range(len(way)), key=lambda i: flat(way[i], at))
            if abs(way[nearest][2] - at[2]) <= 0.5:
                # Count the walk around walls from the nearest waypoint.
                rest = way[nearest:]
                length = flat(rest[0], at) + sum(flat(a, b) for a, b in zip(rest, rest[1:]))
                routes.append((length, way, rest))
        if not routes:
            return None
        length, way, rest = min(routes, key=lambda route: route[0])
        have = self.total_rounds()
        if self.goal in RACK_GOALS and length > choose_rack_walk_limit(have):
            return None
        if only_ask:
            return way
        went[way[-1]], s["arms_last"] = tick, way[-1]
        s["arms_back"] = self.back_from(way)
        return [self.world(q) for q in rest]

    def back_from(self, way):
        """Return the way back from a weapon in world coordinates.
        Start at the waypoint before the weapon. Walk backward until a waypoint matches the goal's main
        route or an alternative approach. Include that waypoint. A match requires a horizontal distance
        under 1 and a height difference under 0.6. If nothing matches, return the whole way back."""
        goal, back = self.goal, []
        ways = [levels.WAYS.get(goal, ())] + [lead for lead, _ in levels.LEADS.get(goal, ())]
        for q in way[-2::-1]:
            back.append(self.world(q))
            if any(flat(q, w) < 1.0 and len(w) > 2 and abs(w[2] - q[2]) < 0.6 for line in ways for w in line):
                break
        return back

    def take(self, tick, pos, fw):
        """Going for a weapon, kept in s["take"]: low on rounds, both dry, the second one bursts on board of the
        platform, or the left hand is free for one more. True while the unit is at it."""
        s, t = self.s, self.s.get("take")
        if t and (t["t0"] > tick or tick - t["t0"] > (KEPT_FOR if t.get("via") is not None else TAKE_FOR)):
            if t.get("via") is not None and not t["tries"] and t["held"] is None:
                # (never come to, a fight between: it may be gone to again)
                s.get("arms", {}).pop(s.get("arms_last"), None)
            if t["t0"] <= tick:             # (else the level was set back)
                self.in_vain(t)
            del s["take"]
            t = None
        if t:
            # (the known way is taken up again after it, at the place then nearest)
            for k in ("known_point", "known_line", "known_over", "known_fails"):
                s.pop(k, None)
            has = self.total_rounds()
            if t["held"] is None and "had" in t and has >= t["had"] + 20:
                # (one of a kind that the unit carries gives its rounds as the unit walks over it:
                # that is all there is to take)
                self.log("t%d %d rounds taken at %s" % (tick, has - t["had"], self.where(pos)))
                self.end_take(t, pos, tick)
                self.send(["+0 stick left 0 0"])
                return False
        else:
            t = self.begin_take(tick, pos)
        return bool(t) and self.go_and_take(t, tick, pos, fw)

    def begin_take(self, tick, pos):
        """Start a trip to a known weapon, a weapon within 7 on this floor or a second weapon for the left hand.
        Return the trip or None if no suitable weapon is needed or available.
        If pickups are disabled or the goal is in NO_PASSING_SHOTS, return None immediately.
        Those routes run beside an edge, where the unit also avoids firing in passing.
        Otherwise the unit may switch away from an empty weapon even if it starts no trip."""
        s, calm = self.s, self.calm(tick)
        now, other = s.get("rounds") or (None, None)
        if not self.o["take"] or self.goal in levels.NO_PASSING_SHOTS:
            return None
        if now == 0 and self.other_is_better() and calm and tick - s.get("swapped", -1000) >= 60:
            # (a dry weapon in hand and the shield up after a quiet spell: the other one, before the next fight begins)
            self.change_weapon(tick)
        # (with a weapon in each hand only once both are empty: the button for the second one would put the left one down)
        goes_dry = self.dry() and (self.goal in levels.RUN_DRY or tick - s.get("hit_at", -10000) > 60)
        if self.short() and (goes_dry or calm and not s.get("left")):
            way = self.arms(tick, pos)
            if way:
                self.log("t%d %d rounds left: to the weapons kept at %s, %.1f away" % (
                    tick, now + (other or 0), self.where(way[-1]), flat(way[-1], pos)))
                return self.new_take(tick, way[-1], via=way[:-1], back=s.pop("arms_back", ()), spare=now > (other or 0),
                                     had=now + (other or 0))
        if s.get("return") and s.get("retreat_cover"):
            return None                     # (first out of its cover by the way it came in: the cover's wall is between)
        # (while an enemy is near, which can be one that the unit has just run past, it keeps the rounds it has; not so on
        # the fifth level's platform, where some always are)
        spare = self.spare(tick) and (s.get("on_deck") is not None or self.alone(pos))
        bursts = self.blasts()
        near = [(place, seen) for place, seen in s.get("weapons_lying", []) if seen <= tick and
                self.can_fetch(place, pos)] if spare or self.dry() else ()
        if not near:
            return self.begin_take_left(tick, pos)
        place, seen = min(near, key=lambda item: flat(item[0], pos))
        s["weapons_lying"].remove((place, seen))
        s.setdefault("weapons_tried", []).append((place, tick))
        if s.get("on_deck") is not None:
            s["fronts_due"] = s.get("fronts", 0) + 1           # (and back to the stand after it)
        self.log("t%d %s dry: to one that lies at %s, %.1f away" % (
            tick, "the second weapon bursts, as good as" if bursts else "the second weapon is"
            if spare else "both weapons are",
            self.where(place), flat(place, pos)))
        return self.new_take(tick, place, spare=spare, bursts=bursts)

    def new_take(self, tick, place, **more):
        self.send(["+0 stick left 0 0"])
        self.s.pop("pending", None)
        self.s["take"] = dict({"t0": tick, "place": place, "walks": 0, "tries": 0, "held": None}, **more)
        return self.s["take"]

    def can_fetch(self, place, pos):
        """Return True if the weapon is nearby, on this floor and safe to walk to.
        Avoid open edges and places where trying to take a weapon put the unit into a seat by mistake."""
        x, y, z = place
        x0, x1, y0, y1, low = level7.GANGWAY
        return flat(place, pos) <= 7.0 and abs(z - pos[2]) <= 0.5 and \
                all(math.dist(place, q) > 2.0 for q in self.s.get("seat_bad", ())) and \
            (self.level > 3 or "origin" not in self.s or all(flat(self.frame(place), q) > r
                                                             for *q, r in levels.NO_FLOOR)) and \
            not (self.level == 7 and x0 <= x <= x1 and y0 <= y <= y1 and z >= low) and self.floor_to(place, pos)

    def floor_to(self, place, pos):
        """Whether the straight walk to a place has floor all along, where has_floor knows of edges."""
        steps = max(1, math.ceil(flat(place, pos) / 0.3))
        return all(self.has_floor([a + (b - a) * k / steps for a, b in zip(pos, place)]) for k in range(1, steps + 1))

    def go_and_take(self, t, tick, pos, fw):
        """Walk to the weapon and try to pick it up. Return True while the trip continues."""
        if self.pending_push(tick):
            return True
        self.s.pop("pending", None)
        if tick < t.get("changed", -1000) + 40 or t["held"] is not None and tick < t["held"] + 40:
            return True
        if t["held"] is not None and self.last_try_ends_it(t, tick, pos):
            return False
        if self.walled_off(t, tick, pos):
            return False
        self.reach_for(t, tick, pos, fw)
        return True

    def walled_off(self, t, tick, pos):
        """Return True if a wall ends the trip to a weapon.
        Two pushes in a row with little movement indicate a wall. With no intermediate waypoint left,
        ignore this check within 1.5 of the weapon. If an intermediate waypoint remains, skip one
        and try again once. Otherwise end the trip. The walk to the goal can find a way around the wall.
        The unit can try a kept weapon again after more than WALLED_AGAIN ticks."""
        s, via = self.s, t.get("via")
        if not via and flat(pos, t["place"]) <= 1.5:
            return False
        t["stuck"] = t.get("stuck", 0) + 1 if "from" in t and flat(pos, t["from"]) < 0.2 else 0
        t["from"] = pos
        if t["stuck"] < 2:
            return False
        if via and not t.get("skipped"):
            t["skipped"], t["stuck"] = via.pop(0), 0
            return False
        self.log("t%d a wall before the weapon at %s, %.1f away: left there" % (
            tick, self.where(t["place"]), flat(t["place"], pos)))
        if via is not None:
            s.setdefault("arms", {})[s.get("arms_last")] = tick - ARMS_AGAIN + WALLED_AGAIN
        self.in_vain(t)
        s.pop("take")
        return True

    def last_try_ends_it(self, t, tick, pos):
        """Judge the try whose button has been let go. Return True if it ends the trip: a weapon was taken, or it was
        the last try. There are three, each at a spot of its own, but only one for the left hand."""
        s, (now, _) = self.s, self.s.get("rounds") or (None, None)
        rounds = now or 0
        taken = s.get("left") if t.get("left") else s.get("weapon") != t["weapon"] or rounds
        if taken:
            self.log("t%d a weapon taken at %s, rounds %s" % (tick, self.where(pos), now))
            s["fresh"], s["fresh_bursts"] = s.get("weapon"), 0
            if t.get("bursts"):
                s["bursting"] = -1
            if self.level == 5 and 0 < rounds <= BURSTS_WITH and not s.get("energy"):
                s["bursting"] = s.get("weapon")
            self.end_take(t, pos, tick)
            return True
        t["held"], t["tries"], t["walks"] = None, t["tries"] + 1, WALKS_MOST - WALKS_AGAIN
        if t["tries"] < (1 if t.get("left") else 3):
            return False
        self.log("t%d no weapon taken at %s" % (tick, self.where(pos)))
        self.in_vain(t)
        self.end_take(t, pos, tick)
        return True

    def reach_for(self, t, tick, pos, fw):
        """Walk on to the next spot of the trip, or hold the button there: X for 30 ticks, or Y for 25 for the left hand,
        which switches weapons if it picks up nothing."""
        via = t.get("via")
        while via and (flat(pos, via[0]) <= 0.45 or t["walks"] >= 5):
            via.pop(0)
            t["walks"] = 0
        aside = ((0.0, 0.0), (0.7, 0.4), (-0.7, -0.4))[t["tries"]]
        spot = via[0] if via else (t["place"][0] + aside[0], t["place"][1] + aside[1])
        distance = flat(pos, spot)
        if via or distance > 0.4 and t["walks"] < WALKS_MOST:
            t["walks"] += 1
            self.push(pos, fw, spot, push_ticks(distance, least=4, most=40), tick, "away")
        elif t.pop("spare", False):
            # (the button changes the weapon in hand for the one on the floor: the second one into the hand first)
            self.send(["+0 " + OTHER_WEAPON])
            t["changed"] = tick
        else:
            self.send(["+0 " + TAKE_LEFT if t.get("left") else "+0 press x-button 30t"])
            t["held"], t["weapon"] = tick, self.s.get("weapon")

    def in_vain(self, t):
        """Count a failed trip to a weapon kept by the level, using its destination as the key.
        Ignore trips to weapons found on the ground."""
        if t.get("via") is not None:
            vain, last = self.s.setdefault("arms_vain", {}), self.s.get("arms_last")
            vain[last] = vain.get(last, 0) + 1

    def end_take(self, t, pos, tick):
        """Clear the pickup trip and schedule the walk back if the trip has a return route.
        Start at the nearest waypoint on the route back from the level's weapon supply."""
        self.s.pop("take", None)
        back = list(t.get("back") or ())
        if back:
            k = min(range(len(back)), key=lambda i: flat(back[i], pos))
            self.s["return"], self.s["return_from"] = [tuple(q) for q in back[k:]], tick
