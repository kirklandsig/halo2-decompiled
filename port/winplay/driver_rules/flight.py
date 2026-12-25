"""port/winplay/driver_rules/flight.py: the last level's flight.

The driver plans its ways over floors, and past volume 45 the last level has none: volumes 80 and 67 lie over the water, and
the next floor is a landing in volume 64. One goal takes the place of the volumes that nobody can walk to: get into a flying
vehicle that nobody sits in, fly it along WAY, and get out over the landing. A driver without those volumes, as one that has
a flight of its own, is left as it is.

The places are the level's own, found by a search through the air over its collision mesh with 2 kept clear on every side."""

import math

from winplay.driver_rules import insert_goals, stand_still

LEVEL, GOAL = 81, "air15"
BEFORE, PAST = 12045, (12080, 12067, 12068, 12043)      # the goal it follows, and those it takes the place of
OVER = (80, 67)                 # the volumes the level's scripts wait for on the way: told to the log
LANDED = 64                     # and the one the landing is in
WAY = ((163.0, -14.0, 22.0), (155.0, 6.0, 22.0), (117.0, 51.0, 22.0), (44.0, 125.0, 27.0), (26.0, 143.5, 26.5),
       (19.6, 149.4, 24.4))
FLYERS, KINDS = (0,), 6         # the level's kinds of vehicle that fly, by its own numbers, and how many kinds it has
# where the seat is taken from: so far from a mark this far before the vehicle's middle, by degrees round from its nose
REACH, MARK, SIDES = 0.9, -0.34, (140.0, -140.0, 110.0, -110.0, 180.0)
AHEAD = 9.0                     # the view is held on the place of the way this far on,
SAG = 0.012                     # and lower than that by so much of what it has been over it, for each tick
TURNED = 70.0                   # degrees off its way at which the vehicle turns before it flies on
STOOD, BACK = 60, 45            # ticks it stands before it flies back, and for how long
DOWN = 1.6                      # so far over the landing's place at the most the unit gets out
ACTION = "+0 press x-button 35t"    # into the seat, and out of it
# what the driver keeps of a walk, dropped in the seat: what it walked before is no way back from the landing
WALK_STATE = ("mount", "mounting", "later_way", "retreat", "take", "rush", "return", "restored", "trail", "trail_full")


def nearest(pos, way=WAY):
    """The place of the way to fly to first from pos: never one of the last two, which lie over the landing's rim."""
    return min(range(len(way) - 2), key=lambda k: math.dist(pos, way[k]))


def next_place(way, i, pos):
    """The number of the place to fly to next, from place i on: past those that are near or already behind."""
    last = len(way) - 1
    while i < last:
        a, b = way[max(0, i - 1)], way[i]
        near = math.dist(pos, b) < (6.0 if i < last - 1 else 3.5)
        behind = i > 0 and sum((p - q) * (e - q) for p, q, e in zip(pos, a, b)) >= math.dist(a, b) ** 2
        if not near and not behind:
            break
        i += 1
    return i


def spots(place, head):
    """Where to stand for the seat of a vehicle at place that points along head (radians): the mark, and the places round it."""
    mark = (place[0] + MARK * math.cos(head), place[1] + MARK * math.sin(head))
    return mark, [(mark[0] + REACH * math.cos(head + math.radians(a)), mark[1] + REACH * math.sin(head + math.radians(a)))
                  for a in SIDES]


class Flight:
    """The way to a flying vehicle, and the flight."""

    USES = ("along", "box_of", "by_road", "fight_end", "flat", "inside_of", "later_go", "later_hunt", "later_stop", "later_walk", "log",
            "look_to", "passed", "push", "reset_walk", "rides", "running_pace", "send", "send_timed", "unwanted", "vehicles", "view",
            "where")
    NEEDS = ("later",)

    @classmethod
    def begin(cls, names):
        """The flight's goal put into the driver's list of the last level."""
        later = names["later"]
        level = getattr(later, "LEVELS", {}).get(LEVEL)
        if level and GOAL not in level["goals"]:
            goals = [g for g in level["goals"] if g not in PAST]
            if BEFORE not in goals or len(goals) + len(PAST) != len(level["goals"]):
                return False
            goals.insert(goals.index(BEFORE) + 1, GOAL)
            level["waits"][GOAL] = (("wait", ("ticks", 1)),)
            insert_goals(later, LEVEL, goals)
        return bool(level)

    def flies(self):
        """Whether the driver's present goal is the flight."""
        s = self.s
        return s.get("later") == LEVEL and "play" in s and self.goals[s["goal"]] == GOAL

    def rides(self, every=False):
        return dict.fromkeys(range(KINDS) if every else FLYERS, 1.4) if self.flies() else super().rides(every)

    def by_road(self, pos):
        return self.flies() or super().by_road(pos)

    def unwanted(self, tick, reads, pos):
        seat = self.s.get("seat")
        if self.flies() and seat and seat["seat"] == 0 and \
                next((v[1] for v in self.vehicles(reads, True) if v[0] == seat["handle"]), None) in FLYERS:
            self.fly_way(tick, reads, pos)
            return True
        return super().unwanted(tick, reads, pos)

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        if goal != GOAL:
            super().later_walk(seconds, tick, reads, pos, fw, goal)
            return
        if self.s.pop("air", None):
            self.log("%.1f s t%d: out of the vehicle at %s" % (seconds, tick, self.where(pos)))
            stand_still(self)
        self.mount(seconds, tick, reads, pos, fw)

    # ---- on foot

    def mount(self, seconds, tick, reads, pos, fw):
        """To the nearest flying vehicle that nobody sits in, and into it; until there is one, to the enemies near."""
        s = self.s
        m = s.get("mount")
        if not m or m["t"] > tick:
            m = s["mount"] = {"t": tick, "handle": None, "tries": 0, "said": -1000, "pushed": 0}
        m["t"] = tick
        if tick - m["said"] >= 300:
            m["said"] = tick
            near = sorted(self.vehicles(reads, True), key=lambda v: math.dist(v[2], pos))[:12]
            self.log("t%d vehicles: %s" % (tick, "; ".join("kind %d at %s, %d in it, %.2f a tick" % (
                v[1], self.where(v[2]), v[5], v[4]) for v in near) or "none"))
        box = self.box_of(reads, LANDED)
        if box is not None and self.inside_of(pos, box) and pos[2] > WAY[-1][2] - 2.0:
            self.later_stop()
            self.passed(seconds, tick, pos, "on the landing in volume %d" % LANDED)
            return
        free = [v for v in self.vehicles(reads) if v[1] in FLYERS and v[4] < 0.05 and v[3] > 0.5]
        if not free:
            if not self.later_hunt(seconds, tick, reads, pos, fw, 40.0):
                self.later_stop()
            return
        v = min(free, key=lambda v: math.dist(v[2], pos) + 3.0 * abs(v[2][2] - pos[2]))
        if v[0] != m["handle"]:
            m.update(handle=v[0], tries=0, pushed=0)
            s.pop("later_way", None)
            self.log("%.1f s t%d: a flying vehicle of kind %d that nobody sits in, at %s, %.0f away" % (
                seconds, tick, v[1], self.where(v[2]), math.dist(v[2], pos)))
        if self.flat(pos, v[2]) > 3.5:
            self.later_go(seconds, tick, reads, pos, fw, ("flyer", v[0]), {"point": tuple(v[2]), "near": 2.4})
        elif not tick < s.get("mounting", 0):       # (the last push or press is let end)
            self.take_seat(m, v, tick, pos, fw)

    def take_seat(self, m, v, tick, pos, fw):
        """Beside the vehicle v: to a place the seat is taken from, the view on it, and the action button; then the next place."""
        s = self.s
        mark, around = spots(v[2], v[6])
        if not m["tries"]:
            around.sort(key=lambda p: self.flat(pos, p))
        spot = around[m["tries"] % len(around)]
        d = self.flat(pos, spot)
        if d > 0.3 and m["pushed"] < 5:
            m["pushed"] += 1
            ticks = max(4, min(30, int(d / 0.066) + 2))
            self.push(pos, fw, spot, ticks, tick, "later")
            s.pop("pending", None)
            s["later_moves"], s["mounting"] = True, tick + ticks + 3
        elif self.look_to((mark[0], mark[1], v[2][2] + 0.3), pos, fw, tick, 20.0) and m["pushed"] < 12:
            m["pushed"] += 1
        else:
            m.update(tries=m["tries"] + 1, pushed=0)
            s["mounting"] = tick + 50
            self.log("t%d the action button beside it, from %s, %.1f from its middle" % (
                tick, self.where(pos), self.flat(pos, v[2])))
            stand_still(self, ACTION)

    # ---- in the seat

    def fly_way(self, tick, reads, pos):
        """Along WAY with the stick ahead and the view on the way, and out of the vehicle over the landing."""
        s, handle = self.s, self.s["seat"]["handle"]
        r = s.get("air")
        if not r or r["tick"] > tick or r["handle"] != handle:
            r = self.take_off(tick, pos, handle)
        ticks, moved = tick - r["tick"], math.dist(pos, r["last"])
        if not ticks:
            return
        r["tick"], r["last"], r["i"] = tick, pos, next_place(WAY, r["i"], pos)
        for n in OVER + (LANDED,):
            box = self.box_of(reads, n)
            if n not in r["over"] and box is not None and self.inside_of(pos, box):
                r["over"].add(n)
                self.log("%.1f s t%d: in volume %d at %s, in the air" % (self.now, tick, n, self.where(pos)))
        end = WAY[-1]
        if r["i"] == len(WAY) - 1 and self.flat(pos, end) < 2.2 and pos[2] < end[2] + DOWN:
            if tick - r["out"] >= 60:
                r["out"] = tick
                self.log("%.1f s t%d: over the landing at %s: out of the vehicle" % (self.now, tick, self.where(pos)))
                stand_still(self, ACTION)
            return
        self.steer_on(r, tick, pos, ticks, moved)

    def take_off(self, tick, pos, handle):
        """What the flight keeps, from the first tick in the seat."""
        for k in WALK_STATE:
            self.s.pop(k, None)
        self.fight_end(tick, "in a vehicle")
        self.reset_walk()
        r = self.s["air"] = {"tick": tick, "handle": handle, "i": nearest(pos), "last": pos, "slow": 0, "back": -1,
                             "out": -1000, "said": -1000, "sag": 0.0, "over": set()}
        self.log("%.1f s t%d: in the flying vehicle at %s, to place %d of the flight first" % (
            self.now, tick, self.where(pos), r["i"] + 1))
        return r

    def steer_on(self, r, tick, pos, ticks, moved):
        """Both sticks for the next ticks, by the vehicle's place and what it MOVED in the last TICKS."""
        rim = r["i"] >= len(WAY) - 2            # (the last two places are flown to straight, and slower)
        far = math.dist(pos, WAY[r["i"]])
        to = WAY[r["i"]]
        if not rim:
            # (the line itself is followed, not only its places; and lower or higher by what it has been off it for a while)
            to = self.along(WAY, r["i"], pos, AHEAD)
            r["sag"] = max(-6.0, min(12.0, r["sag"] + SAG * ticks * (pos[2] - self.along(WAY, r["i"], pos, 0.0)[2])))
            to = (to[0], to[1], to[2] - r["sag"])
        yaw, pitch = self.s.get("view") or self.view(self.s["fw_seen"])
        err = (math.degrees(math.atan2(to[1] - pos[1], to[0] - pos[0])) - yaw + 180.0) % 360.0 - 180.0
        up = math.degrees(math.atan2(to[2] - pos[2], max(self.flat(to, pos), 0.5))) - pitch
        ahead = 0.0 if abs(err) > TURNED else 1.0 if not rim or far > 20.0 else 0.6 if far > 8.0 else 0.4
        r["slow"] = r["slow"] + ticks if moved < 0.02 * ticks and ahead else 0
        if r["slow"] >= STOOD:
            r["slow"], r["back"] = 0, tick + BACK
            self.log("t%d it stands at %s, %+.0f and %+.0f degrees to turn: back" % (tick, self.where(pos), err, up))
        pace = self.running_pace()
        lines = [(0, "stick left 0 %.2f" % (-1.0 if r["back"] > tick else ahead)), (50, "stick left 0 0")]
        ex, ey = (max(-60.0, min(60.0, e)) for e in (err, up))
        if self.look is not None and max(abs(ex), abs(ey)) >= 1.5:
            v, long = self.look.push(ex if abs(ex) >= 1.0 else 0.0, ey if abs(ey) >= 2.0 else 0.0, max(4, ticks) / pace, self.look_held)
            lines += [(0, "stick right %.3f %.3f" % self.look.stick(-v[0], v[1])), (long * pace, "stick right 0 0")]
        else:
            lines.append((0, "stick right 0 0"))
        self.send_timed(lines, pace, {})
        if tick - r["said"] >= 60:
            r["said"] = tick
            self.log("t%d flying at %s: %.2f a tick, to place %d of %d, %.1f off, the view %+.0f and %+.0f degrees off" % (
                tick, self.where(pos), moved / ticks, r["i"] + 1, len(WAY), far, err, up))
