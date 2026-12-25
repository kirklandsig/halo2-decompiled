"""The seventh level at the top of its core's lift: the three parts by which the great machine
hangs are cut with a blade."""
import heapq
import math
import struct

from driver import watches
from driver.geometry import flat
from driver.levels import level6, level7

# The floor at that lift's top, 92.1 high in the middle and 93.65 on the ring round it, with three necks between the
# two. The great machine over it hangs by three parts, script objects 378 to 380, which only a blade cuts, each at its
# mark, objects 93, 92 and 91. Three blades lie there. The floor itself is one object, 392 until the third cut and 393,
# let down by 2.5, from then on; it swings by a point far over it
PARTS, BLADES = {378: 93, 379: 92, 380: 91}, ((10.47, 2.66, 93.65), (-4.58, -6.70, 92.1), (-8.36, 5.46, 93.65))
STRIKE = 2.2                                # how near an enemy gets a blow with the blade
TOP_FLOOR, HANGS_BY = (392, 393), (0.0, 0.0, 114.8)
TOP_OBJECTS = tuple(PARTS) + tuple(PARTS.values()) + TOP_FLOOR
# (ways over it: from the plate to each side, and from side to side)
WEST_SIDE = ((-1.5, 3.1, 92.1), (-1.1, 4.7, 92.1), (-1.1, 5.9, 92.1), (-1.3, 7.3, 92.1), (-3.7, 7.5, 92.1),
             (-5.1, 6.9, 92.52),
          (-6.3, 6.9, 93.35), (-7.9, 6.7, 93.65), (-10.5, 5.3, 93.65), (-9.9, 2.7, 93.65), (-8.5, 0.9, 92.47),
             (-8.3, -0.7, 92.1),
          (-6.5, -3.3, 92.1), (-5.7, -4.7, 92.1), (-4.6, -6.7, 92.1), (-3.5, -7.9, 92.51), (-3.1, -8.9, 93.25),
             (-2.9, -9.9, 93.65),
          (-1.5, -12.5, 93.65))
TOP_MIDDLE, TOP_SOUTH = (0.1, 0.5, 92.1), (0.0, -14.0, 93.65)
WEB = [[TOP_MIDDLE] + [(side * x, y, z) for x, y, z in WEST_SIDE] + [TOP_SOUTH] for side in (1, -1)] + \
       [[TOP_MIDDLE, (side * 1.3, -2.1, 92.1), (side * 3.9, -3.3, 92.1), (side * 5.7, -4.7, 92.1)]
        for side in (1, -1)] + \
       [[(side * 10.5, 5.3, 93.65), (side * 12.3, 7.1, 93.65)]
        for side in (1, -1)] + [[(-1.3, 7.3, 92.1), (1.3, 7.3, 92.1)]]
# (where it has room for the unit: from y 11.1 south every 0.6, the stretches of x that have floor for 0.4 round
# them, on both sides of x 0)
TOP_ROWS = (((2.8, 3.2),), ((0, 4.6), (6.4, 12.6)), ((0.8, 2.2), (3.8, 5.2), (7, 7.8), (10.4, 13)),
            ((1, 2), (4, 5), (7.2, 7.6),
             (10.6, 13.4)), ((1, 2), (4, 5), (7.2, 7.6), (10.6, 13.8)),
            ((0.6, 2.4), (3.6, 5.4), (6.8, 8), (10.2, 14)), ((0, 4.6),
             (6.4, 14.4)), ((0, 1.2), (7, 14.8)), ((0, 1), (7.4, 15.2)), ((0, 1), (7.8, 15.4)), ((8.2, 15.2),),
            ((1, 1.4), (8.4,
             11.8), (13.6, 15.2)), ((1, 1.8), (8.8, 11.4), (13.8, 15)), ((1, 2), (9.2, 11.2), (13.6, 14.6)),
            ((0, 2.4), (9.4, 11),
             (13.4, 14.2)), ((0, 2.8), (9.4, 11.6), (12.8, 14)), ((0, 3.2), (11.8, 13.6)), ((0, 3.4), (12, 13.2)),
            ((0, 3.8), (8.2,
             8.6), (9.4, 9.8), (12, 12.8)), ((0, 4.2), (7.8, 10.4)), ((0, 3), (3.8, 4.6), (7.6, 8.8), (9.8, 11.2)),
            ((0, 2.4), (7.2,
             8.2), (10.6, 11.6)), ((0, 2.2), (5.2, 5.8), (6.8, 8.2), (10.6, 11.6)),
            ((0, 2.6), (5, 8.6), (10.2, 11.2)), ((0, 3.6),
             (4.6, 10.8)), ((4.6, 6.8), (8.8, 10.4)), ((5.2, 6.6), (9, 10.2)), ((5, 6.8), (9, 9.8)),
            ((4.8, 7.6), (8.4, 9.4)), ((4.4, 5.6), (7.2, 9)), ((4, 5.2), (7.6, 8.8)), ((3.8, 5.2), (7.6, 8.4)),
            ((4.4, 5.8), (7, 8.2)), ((4.2, 4.6), (5.2,
             7.6)), ((2.8, 3.2), (5.8, 6.4), (7, 7.4)), ((0, 3.6),), ((0, 3.8),), ((0, 3), (4, 6.2)),
            ((0, 2.4), (4.6, 6)), ((0,
             2.2), (4.6, 5.6)), ((0, 2), (4.4, 5.2)), ((0, 2.2), (4, 5)), ((0, 4.6),), ((0, 4.2),),
            ((0, 3.8),), ((0, 3.2),))


def top_floor(x, y):
    """Whether the seventh level's top floor has room for the unit at a place of it (TOP_ROWS7)."""
    k = int(round((11.1 - y) / 0.6))
    return 0 <= k < len(TOP_ROWS) and any(x0 <= abs(x) <= x1 for x0, x1 in TOP_ROWS[k])


class Top:
    """The work on that floor. It swings with each part cut, as far as 3.7 to the side and 10 degrees over, so its
    places are looked up where they are by now (swung)."""

    def on_top_floor(self, seconds, tick, reads, pos, fw, goal):
        """The floor has no cover, and those on it come to arm's length: neither a stand after a set back nor a way back
        nor the gun's fight there. True while the unit is on it at its work."""
        if goal != "cut7" or pos[2] < 91.0:
            return False
        self.cut7(seconds, tick, reads, pos, fw)
        return True

    def brink(self, pos):
        """Whether the unit is on that floor or on the landing under the core, where a jump at what blocks a step would
        carry it over the edge."""
        return self.level == 7 and (91.0 < self.swung(pos, True)[2] < 95.0 or
                                    11.0 < pos[2] < 15.8 and abs(pos[0]) < 15.0 and -13.0 < pos[1] < 16.5)

    def tower_footing(self, to):
        """Whether a place of the world has floor for a step's end, on the narrow places of the sixth and the seventh
        level. True anywhere else."""
        x, y, z = self.frame(to)
        z += level6.START[2]
        at = self.swung((x, y, z), True)
        if self.level == 7 and 91.0 < at[2] < 95.0:
            return top_floor(*at[:2])
        if self.brink((x, y, z)):
            return level7.under_core(x, y)
        for (x0, x1, y0, y1, low), (a0, a1, b0, b1) in level7.NARROW if self.level == 7 else level6.NARROW:
            if x0 <= x <= x1 and y0 <= y <= y1 and z >= low:
                return a0 <= x <= a1 and b0 <= y <= b1
        return True

    def named(self, tick, reads, names):
        """The level's own objects of those script object numbers, {number: {place, body, proof}}: the place of an
        object's first node, which is in the world whatever it hangs on, what is left of its body, and whether nothing
        harms it now (bit 7 of its flags at +0x10a, which scripts set and clear). The pool is gone through every 60
        ticks, and what was found is read at each call."""
        k, pool, got = self.s.setdefault("named", {}), reads.get(watches.POOL), {}
        if not isinstance(pool, int):
            return got
        if not 0 <= tick - k.get("tick", tick + 1) < 60 or k.get("of") != names:
            heads, at = self.memory(pool, 12 * watches.POOL_SIZE), {}
            for i in range(watches.POOL_SIZE if heads else 0):
                salt, _, _, _, a = struct.unpack_from("<HBBII", heads, 12 * i)       # (a hung object's flag 1 is clear)
                raw = self.memory(a + 0xac, 2) if salt and a else None
                if raw and struct.unpack("<h", raw)[0] in names:
                    at[struct.unpack("<h", raw)[0]] = a
            k.update(tick=tick, of=names, at=at)
        for n, a in k["at"].items():
            raw = self.memory(a, 0x118)
            if not raw or struct.unpack_from("<h", raw, 0xac)[0] != n:
                continue
            nodes = a + struct.unpack_from("<h", raw, 0x116)[0]
            body = self.memory(nodes, 0x34)
            place = struct.unpack_from("<3f", body, 0x28) if body else struct.unpack_from("<3f", raw, 0x64)
            got[n] = {"place": place, "body": struct.unpack_from("<4f", raw, 0xe4)[2], "proof": bool(raw[0x10a] & 0x80)}
            if n in TOP_FLOOR and not (n == TOP_FLOOR[1] and TOP_FLOOR[0] in k["at"]):
                # (the floor's second node, the one that moves)
                node = self.memory(nodes + 0x34, 0x34)
                if node:
                    m = struct.unpack("<13f", node)
                    self.s["hung7"] = (m[1:4], m[4:7], m[7:10]), m[10:]
        return got

    def swung(self, p, still=False):
        """A place of the still floor, where it is now; with still, a place in the world as it was on the still
        floor."""
        if "hung7" not in self.s:
            return tuple(p)
        axes, now = self.s["hung7"]
        if still:
            d = [a - b for a, b in zip(p, now)]
            return tuple(HANGS_BY[i] + sum(a * b for a, b in zip(axes[i], d)) for i in range(3))
        d = [a - b for a, b in zip(p, HANGS_BY)]
        return tuple(now[i] + sum(d[k] * axes[k][i] for k in range(3)) for i in range(3))

    def web(self, pos, to):
        """The shortest way over the floor's lines (WEB) from the place of theirs nearest pos to the one nearest to."""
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
                if so_far + math.dist(a, b) < cost.get(b, 1e9):
                    cost[b], before[b] = so_far + math.dist(a, b), a
                    heapq.heappush(heap, (cost[b], b))
        way = [goal]
        while way[-1] != start:
            way.append(before[way[-1]])
        return way[::-1]

    def walk_web(self, name, place, near, seconds, tick, pos, fw):
        """The walk over the floor to within near of a place. True once it is there."""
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
        box = (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x - 0.7 * near, y - 0.7 * near,
                                                                  min(z, pos[2]) - 3.0), (1.4 * near, 1.4 * near, 8.0)
        self.approach("web", box, pos, fw, tick, seconds, {"web": [self.swung(p)[:2] for p in w["way"]]})
        return False

    def cut7(self, seconds, tick, reads, pos, fw):
        """The three parts, one after the other, each cut with a blade at its mark, while the script lets them be harmed
        (global 30, or none cut yet)."""
        s = self.s
        if self.script_global(3):
            self.passed(seconds, tick, pos, "the three parts are cut (global 3)")
            return
        if pos[2] < 91.0 or (self.device(372) or 0.0) < 0.94:
            self.rest(fw, tick)
            return
        found = self.named(tick, reads, TOP_OBJECTS)
        self.tell_parts(tick, pos, found)
        left = dict((n, found.get(mark, found[n])["place"]) for n, mark in PARTS.items() if n in found and
                    found[n]["body"] > 0.0)
        has, in_hand = self.has_blade(reads)
        if not has:
            self.take_blade(seconds, tick, pos, fw)
            return
        if self.strike(tick, pos, fw, in_hand):
            return
        if not left:
            self.rest(fw, tick)
            return
        n = s.get("part7")
        if n not in left:
            ways = dict((n, self.web(self.swung(pos, True), self.swung(at, True))) for n, at in left.items())
            n = s["part7"] = min(ways, key=lambda n: sum(math.dist(a, b) for a, b in zip(ways[n], ways[n][1:])))
            s.pop("web", None)
        if not self.walk_web("part %d" % n, left[n], 1.3, seconds, tick, pos, fw):
            return
        s["cutting"] = tick
        # (the machine swings, and nothing harms its parts)
        if found[n]["proof"] or self.script_global(36) and not self.script_global(30):
            self.rest(fw, tick)
        elif not in_hand:
            self.blade_in_hand(tick)
        elif not self.look_to(left[n], pos, fw, tick, 10.0) and not 0 <= tick - s.get("cut_at", -1000) < 40:
            s["cut_at"], cuts = tick, s.get("cuts", 0)
            s["cuts"] = cuts + 1
            self.log("t%d a blow at part %d with the %s, %.1f off and %.1f up, its body %.3f" % (
                tick, n, "trigger" if cuts % 2 == 0 else "button", flat(left[n], pos), left[n][2] - pos[2],
                found[n]["body"]))
            self.send(["+0 press %s 6t" % ("right-trigger" if cuts % 2 == 0 else "b-button")])

    def tell_parts(self, tick, pos, found):
        """The parts and their marks, to the log when one moves or is harmed."""
        told = self.s.setdefault("parts7", {})
        for n in sorted(set(found) - set(TOP_FLOOR)):
            was, now = told.get(n), found[n]
            if was is None or abs(was[1] - now["body"]) > 0.001 or math.dist(was[0], now["place"]) > 1.0:
                told[n] = (now["place"], now["body"])
                self.log("t%d object %d at %s, body %.3f, %.1f from the unit" % (
                    tick, n, self.where(now["place"]), now["body"], math.dist(now["place"], pos)))

    @staticmethod
    def has_blade(reads):
        """Whether the unit carries a blade, and whether that is the weapon in its hand."""
        blade, held = reads.get(watches.BLADE_TYPE), reads.get(watches.HELD)
        slots = [i for i in range(4) if isinstance(blade, int) and reads.get(watches.magazine_specs(i)[0]) == blade]
        return bool(slots), isinstance(held, int) and held & 0xff in slots

    def blade_in_hand(self, tick):
        if tick - self.s.get("swapped", -1000) >= 60:
            self.change_weapon(tick)

    def strike(self, tick, pos, fw, ready):
        """With a blade the unit turns to the nearest enemy within STRIKE that stands on its own level and strikes.
        None that flies, nor one on another level: the blow carries the unit to its mark, over whatever is between.
        True while there is one."""
        s, near = self.s, self.foes(pos, STRIKE, 0.6)
        if not near:
            s.pop("strike7", None)
            return False
        a = min(near, key=lambda a: math.dist(a[3], pos))
        s["cutting"] = tick                 # (the blade stays in hand)
        if "strike7" not in s:
            s["strike7"] = tick
            self.reset_walk()
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
        if not ready:
            self.blade_in_hand(tick)
        elif not self.look_to((a[3][0], a[3][1], a[3][2] + 0.45), pos, fw, tick, 14.0) and \
                not 0 <= tick - s.get("struck7", -1000) < 30:
            s["struck7"], s["strikes"] = tick, s.get("strikes", 0) + 1
            self.log("t%d a blow with the blade (%d) at actor %d, %.1f away, its body and shield %s; the unit's "
                     "shield %.2f" % (
                tick, s["strikes"], a[0], math.dist(a[3], pos), "%.2f" % a[5] if a[5] is not None else "-",
                (s.get("vit_now") or (0.0,) * 4)[3]))
            self.send(["+0 press right-trigger 6t"])
        return True

    def take_blade(self, seconds, tick, pos, fw):
        """To the nearest of the blades that lie there, and the action button held over it; to
        another after four presses."""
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
        """Back to the plate in the middle and down again by its control, which works once the lift hangs on the falling
        part (device 393 at 1). Who stands beside the unit is struck first: one pushes it off the narrow places."""
        s, (x, y, z) = self.s, level7.CORE_LIFT
        if pos[2] < 50.0:
            self.passed(seconds, tick, pos, "down from the top floor")
            return
        self.named(tick, reads, TOP_OBJECTS)
        if self.swung(pos, True)[2] < 91.5:
            self.rest(fw, tick)             # (on its way down)
            return
        has, in_hand = self.has_blade(reads)
        if has and self.strike(tick, pos, fw, in_hand):
            return
        plate, since = (x, y, self.swung((x, y, TOP_MIDDLE[2]))[2]), tick - s.get("pressed7", -1000)
        if flat(pos, plate) > 0.6 and not (flat(pos, plate) < 1.2 and 0 <= since < 240):
            self.walk_web("the plate", plate, 0.5, seconds, tick, pos, fw)
        elif not self.look_to(level7.CORE_LIFT_CONTROL[:2] + (pos[2] + level7.CORE_LIFT_CONTROL[2] - z,), pos, fw, tick,
                              8.0) and not 0 <= since < 120:
            self.press_core_control(tick,
                                    "the lift down: the action button at its control%%s, from %s; device 393 at %s" % (
                self.where(pos), self.device(393)), 0 <= since < 240)
