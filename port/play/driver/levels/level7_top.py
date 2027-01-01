"""Guide the unit across the swinging floor at the top of the seventh level's core lift.

Start with Top.cut7 for the three blade cuts that release the hanging machine.
Top.down7 takes the unit back to the lift and down. Top.swung converts positions between
the still floor and the moving floor. Top.tower_footing checks steps on narrow floors
in levels 6 and 7."""
import heapq
import math
import struct

from driver import watches
from driver.geometry import axes_of, flat, level_box
from driver.levels import level6, level7
from driver.look import LET_GO
from driver.objects import PLACE
from driver.watches import VITALITY_OFFSET

SCRIPT_NUMBER = 0xac        # signed short in the object record
DAMAGE_FLAGS, INVULNERABLE = 0x10a, 1 << 7

CORE_LIFT_DEVICE, LIFT_UP = 372, 0.94   # device reading at which the unit can leave the lift
TOP_MIN_HEIGHT, TOP_MAX_HEIGHT = 91.0, 95.0
CREW_WAIT_TICKS, LANDING_FIRE_TICKS = 900, 600
TIMER_RESET_TICKS = 3000    # after this long the same wait or fight can start again

# The floor at that lift's top, 92.1 high in the middle and 93.65 on the ring round it, with three necks between the
# two. The great machine over it hangs by three parts, script objects 378 to 380, which only a blade cuts, each at its
# mark, objects 93, 92 and 91. Three blades lie there. The floor itself is one object, 392 until the third cut and 393,
# let down by 2.5, from then on; it swings by a point far over it
PARTS, BLADES = {378: 93, 379: 92, 380: 91}, ((10.47, 2.66, 93.65), (-4.58, -6.70, 92.1), (-8.36, 5.46, 93.65))
# STRIKE is the range for hitting an enemy. ARM is the horizontal reach from a cutting position to a part's mark.
# Use the melee button against enemies. The trigger makes the unit leap at them and can carry it ten units
# across the floor and over the edge.
STRIKE, ARM = 1.0, 1.05
TOP_FLOOR, HANGS_BY = (392, 393), (0.0, 0.0, 114.8)
TOP_OBJECTS = tuple(PARTS) + tuple(PARTS.values()) + TOP_FLOOR
# (ways over it: from the plate to each side, and from side to side)
WEST_SIDE = ((-1.5, 3.1, 92.1), (-1.1, 4.7, 92.1), (-1.1, 5.9, 92.1), (-1.3, 7.3, 92.1), (-3.7, 7.5, 92.1),
             (-5.1, 6.9, 92.52), (-6.3, 6.9, 93.35), (-7.9, 6.7, 93.65), (-10.5, 5.3, 93.65), (-9.9, 2.7, 93.65),
             (-8.5, 0.9, 92.47), (-8.3, -0.7, 92.1), (-6.5, -3.3, 92.1), (-5.7, -4.7, 92.1), (-4.6, -6.7, 92.1),
             (-3.5, -7.9, 92.51), (-3.1, -8.9, 93.25), (-2.9, -9.9, 93.65), (-1.5, -12.5, 93.65))
TOP_MIDDLE, TOP_SOUTH = (0.1, 0.5, 92.1), (0.0, -14.0, 93.65)
# Where the unit cuts each part from: beside its mark and a little farther out. As a part is cut its mark jumps 0.9
# toward the middle and throws the unit straight away from there, and nothing slows it for a second: from inside the
# ring it would slide over the middle and off the floor, but outward there is a wall behind the ring
STANDS = {378: ((0.9, -15.4, 93.65), (-0.9, -15.4, 93.65)), 379: ((-13.8, 6.9, 93.65),), 380: ((13.8, 6.9, 93.65),)}
WEB = [[TOP_MIDDLE] + [(side * x, y, z) for x, y, z in WEST_SIDE] + [TOP_SOUTH] for side in (1, -1)]
WEB += [[TOP_MIDDLE, (side * 1.3, -2.1, 92.1), (side * 3.9, -3.3, 92.1), (side * 5.7, -4.7, 92.1)]
        for side in (1, -1)]
WEB += [[(side * 10.5, 5.3, 93.65), (side * 12.2, 6.1, 93.65), STANDS[part][0]]
        for side, part in ((1, 380), (-1, 379))]
WEB += [[(1.5, -12.5, 93.65), STANDS[378][0]], [(-1.5, -12.5, 93.65), STANDS[378][1]],
        [(-1.3, 7.3, 92.1), (1.3, 7.3, 92.1)]]
# (where it has room for the unit: from y 11.1 south every 0.6, the stretches of x that have floor for 0.4 round
# them, on both sides of x 0)
TOP_FIRST_Y, TOP_ROW_SPACING = 11.1, 0.6
TOP_ROWS = (
    ((2.8, 3.2),),
    ((0, 4.6), (6.4, 12.6)),
    ((0.8, 2.2), (3.8, 5.2), (7, 7.8), (10.4, 13)),
    ((1, 2), (4, 5), (7.2, 7.6), (10.6, 13.4)),
    ((1, 2), (4, 5), (7.2, 7.6), (10.6, 13.8)),
    ((0.6, 2.4), (3.6, 5.4), (6.8, 8), (10.2, 14)),
    ((0, 4.6), (6.4, 14.4)),
    ((0, 1.2), (7, 14.8)),
    ((0, 1), (7.4, 15.2)),
    ((0, 1), (7.8, 15.4)),
    ((8.2, 15.2),),
    ((1, 1.4), (8.4, 11.8), (13.6, 15.2)),
    ((1, 1.8), (8.8, 11.4), (13.8, 15)),
    ((1, 2), (9.2, 11.2), (13.6, 14.6)),
    ((0, 2.4), (9.4, 11), (13.4, 14.2)),
    ((0, 2.8), (9.4, 11.6), (12.8, 14)),
    ((0, 3.2), (11.8, 13.6)),
    ((0, 3.4), (12, 13.2)),
    ((0, 3.8), (8.2, 8.6), (9.4, 9.8), (12, 12.8)),
    ((0, 4.2), (7.8, 10.4)),
    ((0, 3), (3.8, 4.6), (7.6, 8.8), (9.8, 11.2)),
    ((0, 2.4), (7.2, 8.2), (10.6, 11.6)),
    ((0, 2.2), (5.2, 5.8), (6.8, 8.2), (10.6, 11.6)),
    ((0, 2.6), (5, 8.6), (10.2, 11.2)),
    ((0, 3.6), (4.6, 10.8)),
    ((4.6, 6.8), (8.8, 10.4)),
    ((5.2, 6.6), (9, 10.2)),
    ((5, 6.8), (9, 9.8)),
    ((4.8, 7.6), (8.4, 9.4)),
    ((4.4, 5.6), (7.2, 9)),
    ((4, 5.2), (7.6, 8.8)),
    ((3.8, 5.2), (7.6, 8.4)),
    ((4.4, 5.8), (7, 8.2)),
    ((4.2, 4.6), (5.2, 7.6)),
    ((2.8, 3.2), (5.8, 6.4), (7, 7.4)),
    ((0, 3.6),),
    ((0, 3.8),),
    ((0, 3), (4, 6.2)),
    ((0, 2.4), (4.6, 6)),
    ((0, 2.2), (4.6, 5.6)),
    ((0, 2), (4.4, 5.2)),
    ((0, 2.2), (4, 5)),
    ((0, 4.6),),
    ((0, 4.2),),
    ((0, 3.8),),
    ((0, 3.2),),
)


def top_floor(x, y):
    """Whether the seventh level's top floor has room for the unit at a place of it (TOP_ROWS)."""
    k = round((TOP_FIRST_Y - y) / TOP_ROW_SPACING)
    return 0 <= k < len(TOP_ROWS) and any(x0 <= abs(x) <= x1 for x0, x1 in TOP_ROWS[k])


class Top:
    """The work on that floor. It swings with each part cut, as far as 3.7 to the side and 10 degrees over, so its
    places are looked up where they are by now (swung)."""

    def on_top_floor(self, seconds, tick, reads, pos, fw, goal):
        """Run cut7 and return True when the unit reaches the top floor with cut7 as its goal.
        The floor has no cover and enemies come within arm's reach. Skip the usual wait after
        a setback, retreat and gunfight while this method handles the sample."""
        if goal != "cut7" or pos[2] < TOP_MIN_HEIGHT:
            return False
        self.cut7(seconds, tick, reads, pos, fw)
        return True

    def brink(self, pos):
        """Whether the unit is on that floor or on the landing under the core, where a jump at what blocks a step would
        carry it over the edge."""
        return self.level == 7 and (TOP_MIN_HEIGHT < self.swung(pos, True)[2] < TOP_MAX_HEIGHT or
                                    11.0 < pos[2] < 15.8 and abs(pos[0]) < 15.0 and -13.0 < pos[1] < 16.5)

    def tower_footing(self, to):
        """Whether a place of the world has floor for a step's end, on the narrow places of the sixth and the seventh
        level. True anywhere else."""
        x, y, z = self.frame(to)
        z += level6.START[2]
        at = self.swung((x, y, z), True)
        if self.level == 7 and TOP_MIN_HEIGHT < at[2] < TOP_MAX_HEIGHT:
            return top_floor(*at[:2])
        if self.brink((x, y, z)):
            return level7.under_core(x, y)
        for (x0, x1, y0, y1, low), (a0, a1, b0, b1) in level7.NARROW if self.level == 7 else level6.NARROW:
            if x0 <= x <= x1 and y0 <= y <= y1 and z >= low:
                return a0 <= x <= a1 and b0 <= y <= b1
        return True

    def script_addresses(self, reads, names):
        """Find object addresses by script number, including parts attached to the hanging machine."""
        addresses = {}
        for handle, _, _, address in self.pool(reads):
            # Attached objects can be inactive. A zero salt (the handle's upper half) marks a free slot.
            if handle >> 16 == 0 or not address:
                continue
            raw = self.memory(address + SCRIPT_NUMBER, 2)
            if raw:
                number, = struct.unpack("<h", raw)
                if number in names:
                    addresses[number] = address
        return addresses

    def named(self, tick, reads, names):
        """Return each requested script object's world position, remaining body and protection from damage.
        The result maps script numbers to place, body and proof. Scripts set or clear the invulnerability bit.
        With a readable pool pointer, rescan after 60 ticks, a clock reset or a change of names.
        Recheck each cached script number on every such call.
        The first node gives the world position even for attached objects. Use the floor's second node
        for its movement in swung."""
        cache = self.s.setdefault("named", {})
        if not isinstance(reads.get(watches.POOL), int):
            return {}
        if not 0 <= tick - cache.get("tick", tick + 1) < 60 or cache.get("of") != names:
            cache.update(tick=tick, of=names, at=self.script_addresses(reads, names))
        got = {}
        for n, address in cache["at"].items():
            raw = self.memory(address, watches.OBJECT_PREFIX_SIZE)
            if not raw or struct.unpack_from("<h", raw, SCRIPT_NUMBER)[0] != n:
                continue
            nodes = watches.node_address(address, raw)
            body = self.memory(nodes, watches.NODE_SIZE)
            place = axes_of(body).place if body else struct.unpack_from("<3f", raw, PLACE)
            vitality = watches.Vitality(*struct.unpack_from("<4f", raw, VITALITY_OFFSET))
            got[n] = {"place": place, "body": vitality.body, "proof": bool(raw[DAMAGE_FLAGS] & INVULNERABLE)}
            if n in TOP_FLOOR and not (n == TOP_FLOOR[1] and TOP_FLOOR[0] in cache["at"]):
                node = self.memory(nodes + watches.NODE_SIZE, watches.NODE_SIZE)
                if node:
                    self.s["hung7"] = axes_of(node)
        return got

    def swung(self, p, still=False):
        """Convert a point on the still floor to its current world position.
        With still=True, convert a world position back to the still floor.
        The still floor's points are world positions. Rotate their offsets from HANGS_BY about the current pivot.
        Return the original coordinates if the floor's axes are unavailable."""
        if "hung7" not in self.s:
            return tuple(p)
        axes = self.s["hung7"]
        if still:
            d = [a - b for a, b in zip(p, axes.place)]
            return tuple(HANGS_BY[i] + sum(a * b for a, b in zip(axes[i], d)) for i in range(3))
        d = [a - b for a, b in zip(p, HANGS_BY)]
        return tuple(axes.place[i] + sum(d[k] * axes[k][i] for k in range(3)) for i in range(3))

    def web(self, pos, to):
        """Return the shortest route along WEB between the points nearest pos and to.
        Both inputs and the route use the still floor's coordinates. When choosing each endpoint,
        count each unit of height difference as three units of horizontal distance."""
        links = {}
        for line in WEB:
            for a, b in zip(line, line[1:]):
                links.setdefault(a, set()).add(b)
                links.setdefault(b, set()).add(a)
        near = lambda p: min(links, key=lambda q: flat(q, p) + 3.0 * abs(q[2] - p[2]))
        start, goal = near(pos), near(to)
        heap, before, cost = [(0.0, start)], {}, {start: 0.0}
        while heap:
            so_far, a = heapq.heappop(heap)
            if a == goal:
                break
            for b in links[a]:
                distance = so_far + math.dist(a, b)
                if distance < cost.get(b, 1e9):
                    cost[b], before[b] = distance, a
                    heapq.heappush(heap, (distance, b))
        way = [goal]
        while way[-1] != start:
            way.append(before[way[-1]])
        return way[::-1]

    def walk_web(self, name, place, near, seconds, tick, pos, fw):
        """Walk toward place in world coordinates. Return True within near units horizontally.
        Keep the route in the still floor's coordinates and move its points with the swinging floor."""
        w, here = self.s.get("web"), self.swung(pos, True)
        if w is None or w["name"] != name or not 0 <= tick - w["t0"] < 1500 or \
                min(flat(here, p) for p in w["way"]) > 3.5:
            self.reset_walk()
            w = self.s["web"] = {"name": name, "t0": tick, "way": self.web(here, self.swung(place, True))}
            self.log("t%d by %d places of the top floor to %s at %s, from %s" % (
                tick, len(w["way"]), name, self.where(place), self.where(pos)))
        if flat(pos, place) <= near:
            return True
        # (without heights: a ramp that has tilted would be taken for a floor under the way)
        x, y, z = place
        box = level_box((x - 0.7 * near, y - 0.7 * near, min(z, pos[2]) - 3.0), (1.4 * near, 1.4 * near, 8.0))
        self.approach("web", box, pos, fw, tick, seconds, {"web": [self.swung(p)[:2] for p in w["way"]]})
        return False

    def cut7(self, seconds, tick, reads, pos, fw):
        """Cut the three parts one at a time with a blade at each part's mark.
        Wait until the core's lift, device 372, has brought the unit up.
        Wait too if the part is invulnerable or if global 36 is set while global 30 is clear or unread.
        Global 3 signals that all three cuts are complete."""
        s = self.s
        if self.script_global(3):
            self.passed(seconds, tick, pos, "the three parts are cut (global 3)")
            return
        if pos[2] < TOP_MIN_HEIGHT or (self.device(CORE_LIFT_DEVICE) or 0.0) < LIFT_UP:
            self.rest(fw, tick)
            return
        found = self.named(tick, reads, TOP_OBJECTS)
        self.tell_parts(tick, pos, found)
        left = dict((n, found.get(mark, found[n])["place"]) for n, mark in PARTS.items() if n in found and
                    found[n]["body"] > 0.0)
        has, in_hand = self.blade_carried_and_in_hand()
        if not has:
            self.take_blade(seconds, tick, pos, fw)
            return
        if self.strike(tick, pos, fw, in_hand):
            return
        if not left:
            self.rest(fw, tick)
            return
        if len(left) == len(PARTS) and self.awaits_crew("the middle", TOP_MIDDLE, seconds, tick, pos, fw):
            return
        n = self.part_to_cut(pos, left)
        if not self.walk_web("part %d" % n, self.swung(s["stand7"]), 0.5, seconds, tick, pos, fw):
            return
        # (the machine swings, and nothing harms its parts)
        if found[n]["proof"] or self.script_global(36) and not self.script_global(30):
            self.rest(fw, tick)
        elif not in_hand:
            self.swap(tick)
        elif flat(left[n], pos) > ARM:
            self.push(pos, fw, left[n], 6, tick, "away", pace=0.5)
        elif not self.look_to(left[n], pos, fw, tick, 10.0) and not 0 <= tick - s.get("cut_at", -1000) < 40:
            self.cut(tick, pos, n, left[n], found[n]["body"])

    def part_to_cut(self, pos, left):
        """The number of the part to cut, of those in LEFT, which has each one's place. It is the part being cut, or once
        that is gone the one with the shortest way to it over the crossings (web). Of the places from which the new part can
        be cut, the one nearest to the unit in horizontal distance is noted."""
        s = self.s
        if s.get("part7") not in left:
            ways = dict((n, self.web(self.swung(pos, True), self.swung(at, True))) for n, at in left.items())
            n = s["part7"] = min(ways, key=lambda n: sum(math.dist(a, b) for a, b in zip(ways[n], ways[n][1:])))
            s["stand7"] = min(STANDS[n], key=lambda p: flat(self.swung(p), pos))
            s.pop("web", None)
        return s["part7"]

    def cut(self, tick, pos, n, at, body):
        """A blow with the blade at part n, by the trigger and by the blow's button in turn."""
        s, cuts = self.s, self.s.get("cuts", 0)
        s["cut_at"], s["cuts"] = tick, cuts + 1
        action, button = ("trigger", "right-trigger") if cuts % 2 == 0 else ("button", "b-button")
        self.log("t%d a blow at part %d with the %s, %.1f off and %.1f up, its body %.3f" % (
            tick, n, action, flat(at, pos), at[2] - pos[2], body))
        self.send(["+0 press %s 6t" % button])

    def awaits_crew(self, name, place, seconds, tick, pos, fw):
        """While nearby enemies remain, move to a wide place and wait before the first cut or after the last.
        They could push the unit off a narrow crossing. Return True during the walk and the wait,
        for up to 900 ticks per attempt. The same wait can restart after 3,000 ticks."""
        s = self.s
        where, since = s.get("crew7") or (None, tick)
        if where != name or not 0 <= tick - since < TIMER_RESET_TICKS:
            since = tick
        s["crew7"] = name, since
        if tick - since >= CREW_WAIT_TICKS or not self.foes(pos, 30.0, 2.0):
            return False
        if self.walk_web(name, self.swung(place), 1.0, seconds, tick, pos, fw):
            self.rest(fw, tick)
        return True

    def tell_parts(self, tick, pos, found):
        """Log each part and mark on its first reading. Log it again when it moves more than 1.0
        or its body changes by more than 0.001 since the last logged reading."""
        told = self.s.setdefault("parts7", {})
        for n in sorted(set(found) - set(TOP_FLOOR)):
            (was_at, was_body), now = told.get(n) or (None, None), found[n]
            if was_at is None or abs(was_body - now["body"]) > 0.001 or math.dist(was_at, now["place"]) > 1.0:
                told[n] = (now["place"], now["body"])
                self.log("t%d object %d at %s, body %.3f, %.1f from the unit" % (
                    tick, n, self.where(now["place"]), now["body"], math.dist(now["place"], pos)))

    def blade_carried_and_in_hand(self):
        """Whether the unit carries a blade, and whether that is the weapon in its hand."""
        return bool(self.s.get("blades")), self.blade_in_hand()

    def swap(self, tick):
        """The other weapon into the hand, once the last change is over."""
        if tick - self.s.get("swapped", -1000) >= 60:
            self.change_weapon(tick)

    def strike(self, tick, pos, fw, ready):
        """With a blade the unit turns to the nearest enemy within STRIKE that stands on its own level and strikes.
        If the blade is put away, try to switch to it at least 60 ticks after the last change.
        True while there is an enemy to strike."""
        s, near = self.s, self.foes(pos, STRIKE, 0.6)
        s["cutting"] = tick
        if not near:
            s.pop("strike7", None)
            return False
        a = min(near, key=lambda a: math.dist(a.place, pos))
        if "strike7" not in s:
            s["strike7"] = tick
            self.reset_walk()
            self.send(LET_GO)
        if ready:
            self.pull_at(a, "a blow with the blade", tick, pos, fw)
        else:
            self.swap(tick)
        return True

    def pull_at(self, a, what, tick, pos, fw):
        """Turn the view to an enemy, then shoot at it if what is "shots", or strike it with the blow's button.
        Any other text in what means a blow. The log tells what as it is. Press at most once every 30 ticks.
        For a blow the view may be less exact the nearer the enemy is. A pull for shots is a long one for a gun
        that fires on."""
        s = self.s
        target_angle = math.degrees(math.atan2(0.35, flat(a.place, pos)))
        most = 14.0 if what == "shots" else min(max(14.0, target_angle), 40.0)
        if self.look_to((a.place[0], a.place[1], a.place[2] + 0.45), pos, fw, tick, most) or \
                0 <= tick - s.get("struck7", -1000) < 30:
            return
        s["struck7"], s["strikes"] = tick, s.get("strikes", 0) + 1
        self.log("t%d %s (%d) at actor %d, %.1f away, its body and shield %s; the unit's shield %.2f" % (
            tick, what, s["strikes"], a.record, math.dist(a.place, pos), "%.2f" % a.left if a.left is not None else "-",
            self.shield_now()))
        self.send(["+0 press right-trigger %dt" % (6 if self.single() else 24) if what == "shots" else
                   "+0 press b-button 4t"])

    def clears_landing(self, tick, pos, fw):
        """Stop and shoot nearby enemies on the landing under the core before they push the unit off.
        Target only enemies at about the same height that can see the unit.
        Return True while holding position to fire, for up to 600 ticks.
        Return False if the unit holds a blade or the total rounds in both hands are zero or unread."""
        s = self.s
        there = [a for a in self.foes(pos, 4.0, 0.6) if self.sees(a)]
        rounds, _ = s.get("rounds") or (0, 0)
        if not there or self.blade_in_hand() or not rounds:
            return False
        if not 0 <= tick - s.get("landing7", tick + 1) < TIMER_RESET_TICKS:
            s["landing7"] = tick
            self.reset_walk()
            self.send(LET_GO)
        if tick - s["landing7"] >= LANDING_FIRE_TICKS:
            return False
        self.pull_at(min(there, key=lambda a: math.dist(a.place, pos)), "shots", tick, pos, fw)
        return True

    def take_blade(self, seconds, tick, pos, fw):
        """Walk to the nearest available blade and hold the action button over it.
        Keep trying that blade at least 60 ticks apart. Four presses with gaps under 200 ticks
        rule it out for 1500 ticks. If that rules out every blade, allow all of them again."""
        s = self.s
        gone = s.setdefault("blades_gone", {})
        there = [b for b in BLADES if not 0 <= tick - gone.get(b, -10000) < 1500] or list(BLADES)
        blade = s.get("blade7")
        if blade not in there:
            blade = s["blade7"] = min(there, key=lambda b: flat(self.swung(b), pos))
            s.pop("web", None)
        since = tick - s.get("grab7", -1000)
        if not self.walk_web("a blade", self.swung(blade), 0.5, seconds, tick, pos, fw) or 0 <= since < 60:
            return
        s["grab7"], s["grabs"] = tick, s.get("grabs", 0) + 1 if 0 <= since < 200 else 1
        self.log("t%d the action button over a blade at %s (%d)" % (tick, self.where(pos), s["grabs"]))
        self.send(["+0 stick left 0 0", "+0 press x-button 40t"])
        if s["grabs"] >= 4:
            gone[blade], s["grabs"] = tick, 0

    def down7(self, seconds, tick, reads, pos, fw):
        """Return to the center plate and use its control to ride the lift down.
        With a blade, strike nearby enemies first because they can push the unit off narrow crossings.
        The control works once the lift hangs from the falling part and device 393 reads 1.
        The driver logs that reading and keeps trying the control without waiting for it to reach 1."""
        s, (x, y, z) = self.s, level7.CORE_LIFT
        if pos[2] < 50.0:
            self.passed(seconds, tick, pos, "down from the top floor")
            return
        self.named(tick, reads, TOP_OBJECTS)
        if self.swung(pos, True)[2] < 91.5:
            self.rest(fw, tick)             # (on its way down)
            return
        has, in_hand = self.blade_carried_and_in_hand()
        if has and (self.strike(tick, pos, fw, in_hand) or "stand7" in s and
                    self.awaits_crew("the last stand", s["stand7"], seconds, tick, pos, fw)):
            return
        plate, since = (x, y, self.swung((x, y, TOP_MIDDLE[2]))[2]), tick - s.get("pressed7", -1000)
        if flat(pos, plate) > 0.6 and not (flat(pos, plate) < 1.2 and 0 <= since < 240):
            self.walk_web("the plate", plate, 0.5, seconds, tick, pos, fw)
        elif not self.look_to(level7.CORE_LIFT_CONTROL[:2] + (pos[2] + level7.CORE_LIFT_CONTROL[2] - z,), pos, fw, tick,
                              8.0) and not 0 <= since < 120:
            self.press_core_control(tick,
                                    "the lift down: the action button at its control%%s, from %s; device 393 at %s" % (
                self.where(pos), self.device(393)), 0 <= since < 240)
