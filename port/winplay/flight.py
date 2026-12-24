"""port/winplay/flight.py: the last level's flight, its last gap and its last fight, for port/play's driver.

port/play/later.py plans its ways over floors, and past volume 45 the last
level has none: volumes 80 and 67 lie over the water, and the next floor is a
landing in volume 64. add() gives the driver one goal for that stretch, in
place of the volumes that nobody can walk to: get into a flying vehicle that
nobody sits in, fly it along WAY, and get out over the landing. driven.py calls
it for every copy of the driver it loads. A driver without those goals, as one
that has a flight of its own, is left as it is.

More on that level's last stretch: a wait before the hall's far door, which
stays shut until the hall's guards are beaten; the ways out of the spaces under
the hall's walkway; a running jump from the ledge behind the door onto the
round floor; and the last fight there, whose opponent can be hurt only while
the level's scripts count a window down (keep()).

The places are the level's own, found by a search through the air over its
collision mesh with 2 kept clear on every side. Python 3, standard library only.
"""

import math

LEVEL, GOAL = 81, "air15"
BEFORE, PAST = 12045, (12080, 12067, 12068, 12043)      # the goal it follows, and those it takes the place of
OVER = (80, 67)                 # the volumes the level's scripts wait for on the way: told to the log
LANDED = 64                     # and the one the landing is in
WAY = ((163.0, -14.0, 22.0), (155.0, 6.0, 22.0), (117.0, 51.0, 22.0), (44.0, 125.0, 27.0), (26.0, 143.5, 26.5),
       (19.6, 149.4, 24.4))
# the hall before that: its guards, two squads, come once the unit is some way in, its far door opens once they are beaten,
# and they do not come after a unit that has got past them: so in, and to them, until none has been left for CLEAR ticks
DOOR, GUARDS, SQUADS, CLEAR, DOOR_STEPS = 12055, "guards15", (91, 92), 240, (
    ("stand", (1.6, 171.0, 23.6), ("runs", 347), ("inside", 55)), ("wait", ("inside", 55), ("structure", 3)))
# under the hall's walkway and its ramp are spaces 1.0 high, open at a few places only: a fight can push the unit in, and the planner
# knows no ceilings. Each: the box of it (x, y, and its height at the most), the places to the opening, and where to jump up to
CRAWLS = (((-6.5, -2.5, 171.5, 177.7, 23.45), ((-4.4, 174.5), (-4.85, 175.4), (-4.85, 176.2)), (-3.3, 176.2)),
          ((-6.5, -2.5, 177.7, 181.0, 23.45), ((-4.95, 179.0), (-4.85, 177.5), (-4.85, 176.4)), (-3.3, 176.4)),
          ((0.4, 7.0, 162.0, 170.0, 22.1), ((3.4, 164.6), (3.05, 166.1)), (3.75, 164.9)))
# from the last hall's ledge onto its round floor, 3.6 off and 1.5 lower, and the fight there, on its lower side, where its
# one stands: the run-up begins at LEDGE[0], the jump comes at x LEDGE[1] and goes for LEDGE[2], from a little sooner or later
# after each that fell short
HALL, HALL_STEPS = "last15", (("wait", ("below", 21.6, (-29.0, 198.0), 11.3)), ("stand", (-26.0, 197.0, 21.0), ("global", 20)))
# (the ledge ends at -14.5; a run is at PACE a tick from its sixth on)
LEDGE, SOONER, PACE = ((-11.4, 196.9, 22.7), -14.25, (-20.5, 197.0, 21.0)), (0.0, 0.1, -0.08, 0.2), 0.0755
# The last opponent of the level can be hurt only in short windows, which the level's scripts count down in one global number;
# another global is set from the moment the window's harm is enough until the next one. Between them it strikes the unit
# down in one or two blows: the unit then keeps away along the outer ring of the round floor.
CHIEF, WINDOW, ENOUGH, OVER_G = 102, 3, 15, 20
MIDDLE, RING, INNER = (-29.0, 198.0), 10.1, 8.3   # the round floor's middle, how far out the unit walks, and where the ring begins
# degrees round the floor at which the ring is open to its inner part, and for how many to either side; a wall as high as
# the unit's eyes stands between them, from and to so far out; and what else stops a shot: the pillars inside and the blocks
# on the ring, so many degrees past an opening, from and to so far out, and half as wide as that
OPENINGS, OPEN, WALL, PILLARS, BLOCKS = (31.0, 121.0, 211.0, 301.0), 11.0, (7.7, 8.7), (14.0, 3.6, 7.6, 1.1), (9.0, 9.0, 10.5, 0.6)
JUMPED = (3.0, 13.0)            # so many degrees before a block's middle the unit jumps, for it is 0.7 high
SAVED = -4.5                    # the save's ledge begins here; a fight's steps to the side lead off it
STILL = 300                     # ticks the last opponent stands in one place before the unit draws it out
SHOT = 14.0                     # it is fired at from so far in a window
TOUCH, SOON = 4.5, 32           # and nearer than this it walks on in a window too; the script that runs just before a window
CLOSE, TURN = 9.0, 25.0         # nearer than this it walks on, by so many degrees round the floor at a time
FLYERS, KINDS = (0,), 6         # the level's kinds of vehicle that fly, by its own numbers, and how many kinds it has
# where the seat is taken from: so far from a mark this far before the vehicle's middle, by degrees round from its nose
REACH, MARK, SIDES = 0.9, -0.34, (140.0, -140.0, 110.0, -110.0, 180.0)
AHEAD = 9.0                     # the view is held on the place of the way this far on
SAG = 0.012                     # and lower than that by so much of what it has been over it, for each tick
TURNED = 70.0                   # degrees off its way at which the vehicle turns before it flies on
STOOD, BACK = 60, 45            # ticks it stands before it flies back, and for how long
DOWN = 1.6                      # so far over the landing's place at the most the unit gets out


def nearest(pos, way=WAY):
    """The place of the way to fly to first from pos: never one of the last two, which lie over the landing's rim."""
    return min(range(len(way) - 2), key=lambda k: math.dist(pos, way[k]))


def on(way, i, pos):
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


def spots(place, head, back=REACH):
    """Where to stand for the seat of a vehicle at place that points along head (radians), one after the other."""
    mark = (place[0] + MARK * math.cos(head), place[1] + MARK * math.sin(head))
    return mark, [(mark[0] + back * math.cos(head + math.radians(a)), mark[1] + back * math.sin(head + math.radians(a)))
                  for a in SIDES]


def wanted(driver):
    """Whether the driver's present goal is the flight."""
    s = driver.s
    return s.get("later") == LEVEL and "play" in s and driver.goals[s["goal"]] == GOAL


def mount(self, seconds, tick, reads, pos, fw):
    """On foot: to the nearest flying vehicle that nobody sits in, and into it; until there is one, to the enemies near."""
    s = self.s
    m = s.get("mount")
    if not m or m["t"] > tick:
        m = s["mount"] = {"t": tick, "handle": None, "tries": 0, "said": -1000, "pushed": 0}
    m["t"] = tick
    if tick - m["said"] >= 300:
        m["said"] = tick
        self.log("t%d vehicles: %s" % (tick, "; ".join("kind %d at %s, %d in it, %.2f a tick" % (
            v[1], self.where(v[2]), v[5], v[4]) for v in sorted(self.vehicles(reads, True), key=lambda v: math.dist(v[2], pos))[:12]) or "none"))
    b = self.box_of(reads, LANDED)
    if b is not None and self.inside_of(pos, b) and pos[2] > WAY[-1][2] - 2.0:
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
        return
    pend = s.get("mounting")
    if pend and m["t"] < pend:
        return                                  # (the last push or press is let end)
    mark, around = spots(v[2], v[6])
    around.sort(key=lambda p: self.flat(pos, p)) if not m["tries"] else None
    spot = around[m["tries"] % len(around)]
    d = self.flat(pos, spot)
    if d > 0.3 and m["pushed"] < 5:
        m["pushed"] += 1
        ticks = max(4, min(30, int(d / 0.066) + 2))
        self.push(pos, fw, spot, ticks, tick, "later")
        s.pop("pending", None)
        s["later_moves"], s["mounting"] = True, tick + ticks + 3
        return
    if self.look_to((mark[0], mark[1], v[2][2] + 0.3), pos, fw, tick, 20.0) and m["pushed"] < 12:
        m["pushed"] += 1
        return
    m.update(tries=m["tries"] + 1, pushed=0)
    s["mounting"] = tick + 50
    self.log("t%d the action button beside it, from %s, %.1f from its middle" % (tick, self.where(pos), self.flat(pos, v[2])))
    self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press x-button 35t"])


def fly(self, tick, reads, pos):
    """In the seat: along WAY with the stick ahead and the view on the way, and out of it over the landing."""
    s, seat = self.s, self.s["seat"]
    seconds, r = self.now, s.get("air")
    if not r or r["tick"] > tick or r["handle"] != seat["handle"]:
        for k in ("mount", "mounting", "later_way", "retreat", "take", "rush", "return", "restored", "trail", "trail_full"):
            s.pop(k, None)                      # (what it walked before is no way back from the landing)
        self.fight_end(tick, "in a vehicle")
        self.reset_walk()
        r = s["air"] = {"t0": tick, "tick": tick, "handle": seat["handle"], "i": nearest(pos), "last": pos, "slow": 0,
                        "back": -1, "out": -1000, "said": -1000, "sag": 0.0, "over": set()}
        self.log("%.1f s t%d: in the flying vehicle at %s, to place %d of the flight first" % (
            seconds, tick, self.where(pos), r["i"] + 1))
    ticks, moved = tick - r["tick"], math.dist(pos, r["last"])
    if not ticks:
        return
    r["tick"], r["last"], r["i"] = tick, pos, on(WAY, r["i"], pos)
    for n in OVER + (LANDED,):
        b = self.box_of(reads, n)
        if n not in r["over"] and b is not None and self.inside_of(pos, b):
            r["over"].add(n)
            self.log("%.1f s t%d: in volume %d at %s, in the air" % (seconds, tick, n, self.where(pos)))
    last = len(WAY) - 1
    end, far = WAY[last], math.dist(pos, WAY[r["i"]])
    if r["i"] == last and self.flat(pos, end) < 2.2 and pos[2] < end[2] + DOWN:
        if tick - r["out"] >= 60:
            r["out"] = tick
            self.log("%.1f s t%d: over the landing at %s: out of the vehicle" % (seconds, tick, self.where(pos)))
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press x-button 35t"])
        return
    if r["i"] >= last - 1:
        to = WAY[r["i"]]
    else:
        # (the line itself is followed, not only its places; and lower or higher by what it has been off it for a while)
        to = self.along(WAY, r["i"], pos, AHEAD)
        r["sag"] = max(-6.0, min(12.0, r["sag"] + SAG * ticks * (pos[2] - self.along(WAY, r["i"], pos, 0.0)[2])))
        to = (to[0], to[1], to[2] - r["sag"])
    yaw, pitch = s.get("view") or self.view(s["fw_seen"])
    err = (math.degrees(math.atan2(to[1] - pos[1], to[0] - pos[0])) - yaw + 180.0) % 360.0 - 180.0
    up = math.degrees(math.atan2(to[2] - pos[2], max(self.flat(to, pos), 0.5))) - pitch
    ahead = 0.0 if abs(err) > TURNED else 1.0 if r["i"] < last - 1 or far > 20.0 else 0.6 if far > 8.0 else 0.4
    r["slow"] = r["slow"] + ticks if moved < 0.02 * ticks and ahead else 0
    if r["slow"] >= STOOD:
        r["slow"], r["back"] = 0, tick + BACK
        self.log("t%d it stands at %s, %+.0f and %+.0f degrees to turn: back" % (tick, self.where(pos), err, up))
    pace = self.running_pace()
    lines = [(0, "stick left 0 %.2f" % (-1.0 if r["back"] > tick else ahead)), (50, "stick left 0 0")]
    ex, ey = (max(-60.0, min(60.0, e)) for e in (err, up))
    if self.look is not None and max(abs(ex), abs(ey)) >= 1.5:
        v, long = self.look.push(ex if abs(ex) >= 1.0 else 0.0, ey if abs(ey) >= 2.0 else 0.0, max(4, ticks) / pace, self.look_held)
        x, y = self.look.stick(-v[0], v[1])
        lines += [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
    else:
        lines.append((0, "stick right 0 0"))
    self.send_timed(lines, pace, {})
    if tick - r["said"] >= 60:
        r["said"] = tick
        self.log("t%d flying at %s: %.2f a tick, to place %d of %d, %.1f off, the view %+.0f and %+.0f degrees off" % (
            tick, self.where(pos), moved / ticks, r["i"] + 1, len(WAY), far, err, up))


def leap(self, seconds, tick, reads, pos, fw):
    """From the ledge over to the round floor: to the run-up's place, the view on the far side, and the run with the jump at
    the edge, the legs drawn up in the air."""
    s, (start, edge, to) = self.s, LEDGE
    if s.get("leaping", 0) > tick and s["leaping"] - tick < 200:
        return                                  # (the last one is let end)
    if self.flat(pos, start) > 1.2:
        self.later_go(seconds, tick, reads, pos, fw, HALL, {"point": start, "near": 0.8})
        return
    if self.flat(pos, start) > 0.3:
        self.push(pos, fw, start, max(4, int(self.flat(pos, start) / 0.046)), tick, "later", pace=0.7)
        s.pop("pending", None)
        return
    if self.look_at(to, pos, fw, tick, 6.0):
        return
    n = s["leaps"] = s.get("leaps", 0) + 1
    size = self.flat(pos, to)
    dx, dy = (to[0] - pos[0]) / size, (to[1] - pos[1]) / size
    long = math.hypot(fw[0], fw[1]) or 1.0
    fx, fy = fw[0] / long, fw[1] / long
    run = max(4, int((pos[0] - edge - SOONER[(n - 1) % len(SOONER)]) / (PACE * -dx)) + 5)
    self.log("%.1f s t%d: over the gap from %s, the jump after %d ticks (try %d)" % (seconds, tick, self.where(pos), run, n))
    self.send(["+0 drop", "+0 stick right 0 0", "+0 stick left %.3f %.3f" % (dx * fy - dy * fx, dx * fx + dy * fy),
               "+%dt press a-button 4t" % run, "+10t press left-thumb 44t", "+56t stick left 0 0"])
    s["leaping"], s["leap_path"] = tick + run + 75, [(tick, pos)]
    # (the driver lets a jump end that stands here: a fight begun in the air took the stick 0.6 before the far edge)
    s["pending"] = {"t0": tick, "n": run + 70, "from": pos, "target": to, "why": "later", "careful": True, "jump": True}


def climb(self, tick, pos, fw):
    """Out of the space under the hall's walkway: to its opening place by place, and a jump up. False where the unit is not in it."""
    s = self.s
    if 0 < s.get("climb_until", 0) - tick < 200:
        return True                             # (the jump is let end)
    for (x0, x1, y0, y1, top), places, to in CRAWLS:
        if x0 <= pos[0] <= x1 and y0 <= pos[1] <= y1 and pos[2] < top:
            break
    else:
        s.pop("climbing", None)
        return False
    c = s.get("climbing")
    if not c or c[0] != places:
        k = min(range(len(places)), key=lambda k: self.flat(pos, places[k]))
        c = s["climbing"] = [places, k]
        self.log("t%d under the walkway at %s: to its opening" % (tick, self.where(pos)))
    if self.flat(pos, places[c[1]]) > 0.3:
        at = places[c[1]]
        self.push(pos, fw, at + (pos[2],), max(4, min(12, int(self.flat(pos, at) / 0.046))), tick, "later", pace=0.7)
        s.pop("pending", None)
    elif c[1] + 1 < len(places):
        c[1] += 1
    else:
        self.push(pos, fw, to + (pos[2],), 36, tick, "later", jump="crouched")
        s["climb_until"] = tick + 55
    s["later_moves"] = True
    return True


def ring_place(angle, out=RING):
    """The place of the outer ring at angle (degrees)."""
    a = math.radians(angle)
    return (MIDDLE[0] + out * math.cos(a), MIDDLE[1] + out * math.sin(a), 21.0)


def round_to(pos, foe, away=True, way=0.0):
    """The next place of the ring for a unit at pos, away from foe or toward it, the way round (1 or -1), and whether to
    jump. One that goes away keeps the way it went, but where the foe stands ahead: with the foe on its own radius it would turn at
    every look and stay where it is."""
    mine, its = (math.degrees(math.atan2(p[1] - MIDDLE[1], p[0] - MIDDLE[0])) for p in (pos, foe))
    off = (its - mine + 180.0) % 360.0 - 180.0
    side = 1.0 if off >= 0.0 else -1.0
    if away:
        side = way if way and not 12.0 < off * way < 150.0 else -side
    for a in OPENINGS:
        ahead = ((a + BLOCKS[0] - mine) * side + 180.0) % 360.0 - 180.0         # (degrees to the block on that way)
        if JUMPED[0] < ahead < JUMPED[1]:
            return ring_place(a + BLOCKS[0] + side * JUMPED[1]), side, True
        if ahead >= JUMPED[1] and ahead - TURN < JUMPED[1]:
            return ring_place(a + BLOCKS[0] - side * (JUMPED[1] - 1.5)), side, False
    # (at the wall's foot it is out from it first: along it a unit stood where it was)
    return ring_place(mine + side * (TURN if math.hypot(pos[0] - MIDDLE[0], pos[1] - MIDDLE[1]) > WALL[1] + 0.4 else 5.0)), side, False


def clear(pos, foe):
    """Whether a shot from pos reaches foe: over no wall between the ring and the inner floor, and past the pillars."""
    n = max(1, int(math.dist(pos[:2], foe[:2]) / 0.2))
    for k in range(n + 1):
        x, y = (p + (q - p) * k / n - m for p, q, m in zip(pos, foe, MIDDLE))
        far, at = math.hypot(x, y), math.degrees(math.atan2(y, x))
        off = min(((at - a + 180.0) % 360.0 - 180.0 for a in OPENINGS), key=abs)
        if WALL[0] < far < WALL[1] and abs(off) > OPEN:
            return False
        for past, first, last, half in (PILLARS, BLOCKS):
            for a in OPENINGS:
                c, s = math.cos(math.radians(a + past)), math.sin(math.radians(a + past))
                if first < x * c + y * s < last and abs(y * c - x * s) < half:
                    return False
    return True


def post(pos, foe):
    """Where to wait for a window: the nearest opening of the ring that is not near foe."""
    posts = [ring_place(a) for a in OPENINGS]
    good = [p for p in posts if math.dist(p[:2], foe[:2]) >= CLOSE] or posts
    return min(good, key=lambda p: math.dist(p[:2], pos[:2]))


def on_floor(s, goals, pos):
    """Whether the unit is on the round floor in the level's last fight, or over it in a jump."""
    return s.get("later") == LEVEL and "goal" in s and goals[s["goal"]] == HALL and pos is not None and \
        pos[2] < 24.0 and math.hypot(pos[0] - MIDDLE[0], pos[1] - MIDDLE[1]) < 11.8


def on_ledge(s, goals, pos):
    """Whether the unit stands where the save before the last fight sets it down: on a ledge, within reach of the guards."""
    return s.get("later") == LEVEL and "goal" in s and goals[s["goal"]] == DOOR and pos is not None and pos[0] < SAVED


def window(s):
    """Whether the last opponent can be hurt now."""
    now = s.get("ex") or {}
    return bool(now.get("g%d" % WINDOW)) and not now.get("g%d" % ENOUGH)


def keep(self, seconds, tick, reads, pos, fw):
    """On the round floor: away from the last opponent, or toward it in its window. False where it is not there."""
    s = self.s
    foes = [a for a in s.get("actors") or () if a[1] == CHIEF]
    if not foes or (s.get("ex") or {}).get("g%d" % OVER_G):
        return False
    foe, is_open = min((a[3] for a in foes), key=lambda p: math.dist(p, pos)), window(s)
    d = self.flat(foe, pos)
    if is_open != s.get("window"):
        s["window"] = is_open
        self.log("%.1f s t%d: the last opponent, %.1f away, can %s, at %s" % (
            seconds, tick, d, "be hurt" if is_open else "not be hurt: the unit keeps away", self.where(pos)))
    if not 0 <= tick - s.get("kept", -1000) < 60:
        s["kept"] = tick
        self.log("t%d on the round floor at %s, the last opponent %.1f away at %s" % (tick, self.where(pos), d, self.where(foe)))
    if math.hypot(pos[0] - MIDDLE[0], pos[1] - MIDDLE[1]) < INNER:
        # (back out by the opening it came in by)
        mine = math.degrees(math.atan2(pos[1] - MIDDLE[1], pos[0] - MIDDLE[0]))
        out = min(OPENINGS, key=lambda a: abs((a - mine + 180.0) % 360.0 - 180.0))
        self.later_go(seconds, tick, reads, pos, fw, ("ring", out), {"point": ring_place(out), "near": 0.8})
        return True
    if s.get("later_way"):
        self.later_stop()
        s.pop("later_way", None)
    soon = (s.get("later_threads") or {}).get(SOON) and not is_open
    if TOUCH + (1.0 if soon else 0.0) < d < CLOSE and (is_open or soon) and clear(pos, foe):
        self.look_at(foe, pos, fw, tick, 6.0)
        s["ring_at"] = None                     # (it stands because it looks, and is not held)
        return True
    over = False
    if d < CLOSE and not is_open or d < TOUCH:
        to, s["round"], over = round_to(pos, foe, True, s.get("round", 0.0) if s.get("later_moves") else 0.0)
    else:
        # (far from it, or a wall between them: to an opening, along the ring. Where it has stood still for a while, out of
        # the friends' sight as well, nothing goes on: nearer to it, until it comes)
        still = s.get("stood")
        if not still or still[0] > tick or math.dist(still[1], foe) > 1.0:
            still = s["stood"] = (tick, foe)
        to = foe if tick - still[0] > STILL else post(pos, foe)
        if self.flat(pos, to) < 0.6:
            self.look_at(foe, pos, fw, tick, 10.0)
            s["ring_at"] = None
            return True
        turn, _, over = round_to(pos, to, False)
        if over or self.flat(pos, to) > 5.0:
            to = turn                           # (a block may stand between even when it is near)
    # (crates lie on the ring, which the level's mesh does not show: a unit pushed at one for 250 ticks, until it was dead.
    # Over it, and where that does nothing the other way round)
    was = s.get("ring_at")
    if not was or not 0 <= tick - was[0] < 90 or self.flat(pos, was[1]) > 0.3:
        was = s["ring_at"] = (tick, pos, 0)
    elif tick - was[0] >= 18 and not over:
        s["ring_at"] = (tick, pos, was[2] + 1)
        self.log("t%d held at %s on the ring: %s" % (tick, self.where(pos), "a jump" if was[2] < 2 else "the other way round"))
        if was[2] < 2:
            over, to = True, round_to(pos, to, False)[0]
        else:
            s["ring_at"], s["turned"] = None, (tick + 90, -(s.get("round") or 1.0))
    if 0 < (s.get("turned") or (0, 0.0))[0] - tick <= 90:
        # (past the opponent if need be: here it is dead as well)
        s["round"] = s["turned"][1]
        ahead = ring_place(math.degrees(math.atan2(pos[1] - MIDDLE[1], pos[0] - MIDDLE[0])) + s["round"] * 60.0)
        to, _, over = round_to(pos, ahead, False)
    # (what the last push still has to come, its stop above all, is dropped: with it a jump went straight up, and a run was slow)
    self.send(["+0 drop"])
    if over:
        self.push(pos, fw, to, 40, tick, "later", jump=True)
        s["later_moves"], s["leaping"] = True, tick + 42
        return True
    self.push(pos, fw, to, max(10, min(24, int(self.flat(pos, to) / 0.066))), tick, "later")
    s.pop("pending", None)
    s["later_moves"] = True
    return True


def beaten(s, tick):
    """Whether the hall's guards have come and none of them has been left for CLEAR ticks."""
    if (s.get("later_step", {}).get(GUARDS) or (0,))[0] < 1:
        s.pop("guards", None)                   # (they have yet to come)
        return False
    if any(a[1] in SQUADS for a in s.get("actors") or ()) or not 0 <= tick - s.get("guards", -1 << 30) < 1 << 20:
        s["guards"] = tick
    return tick - s["guards"] >= CLEAR


def add(driver, later):
    """The flight's goal and steps to a loaded driver: its class, and the module of the later levels it stands on. False
    where that has no such stretch."""
    level = getattr(later, "LEVELS", {}).get(LEVEL)
    if not level or GOAL in level["goals"] or BEFORE not in level["goals"] or any(g not in level["goals"] for g in PAST):
        return False
    goals = [g for g in level["goals"] if g not in PAST]
    goals.insert(goals.index(BEFORE) + 1, GOAL)
    level["goals"], level["waits"][GOAL] = tuple(goals), (("wait", ("ticks", 1)),)
    if DOOR in goals:
        goals.insert(goals.index(DOOR), GUARDS)
        level["goals"], level["waits"][GUARDS] = tuple(goals), DOOR_STEPS
    if HALL in level["waits"] and len(level["waits"][HALL]) == 1:
        level["waits"][HALL] = HALL_STEPS
    later.ALL_GOALS = tuple(g for lv in later.LEVELS.values() for g in lv["goals"])
    own = dict((name, getattr(driver, name)) for name in ("rides", "by_road", "unwanted", "later_walk", "fight", "shield",
                                                          "restored", "hidden"))
    # (not every driver looks at the floor round the unit; here it only serves to write a jump's way down)
    own["later_ground"] = getattr(driver, "later_ground", lambda self, tick, reads, pos: None)

    def fight(self, seconds, tick, pos, fw, stand=False):
        self.s["at_floor"] = pos if on_floor(self.s, self.goals, pos) else None
        if on_floor(self.s, self.goals, pos) and not window(self.s) and any(a[1] == CHIEF for a in self.s.get("actors") or ()):
            self.fight_end(tick, "nothing hurts it now")
            return False
        if on_ledge(self.s, self.goals, pos):
            self.fight_end(tick, "no place for one")
            return False
        near = min([self.flat(a[3], pos) for a in self.s.get("actors") or () if a[1] == CHIEF] or [0.0])
        if on_floor(self.s, self.goals, pos) and window(self.s) and near < TOUCH:
            self.fight_end(tick, "it is too near")
            return False
        if on_floor(self.s, self.goals, pos) and window(self.s):
            # (fired at from as far as the floor is wide, without a rest, and whatever it stood before)
            self.s.pop("spent", None)
            if self.s.get("fight"):
                self.s["fight"]["rest_until"] = 0
            # (nor is a shot held back for a friend in its line: they stand all round it, and a window went by without one)
            usual, self.o, around = self.o, dict(self.o, fight_range=SHOT, fight_near=SHOT), self.s.get("actors") or ()
            self.s["actors"] = [a for a in around if a[1] == CHIEF]
            try:
                return own["fight"](self, seconds, tick, pos, fw, stand)
            finally:
                self.o, self.s["actors"] = usual, around
        return own["fight"](self, seconds, tick, pos, fw, stand)

    def hidden(self, a, d, tick):
        if a[1] == CHIEF and self.s.get("at_floor") is not None and window(self.s):
            return not clear(self.s["at_floor"], a[3])  # (it looks at others mostly: its own sight says nothing of a wall)
        return own["hidden"](self, a, d, tick)

    def shield(self, seconds, tick, pos, fw):
        if on_floor(self.s, self.goals, pos) or on_ledge(self.s, self.goals, pos):
            self.s.pop("retreat", None)
            return False
        return own["shield"](self, seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        if self.s.get("restored") and on_ledge(self.s, self.goals, pos):
            self.s.pop("restored")
        return own["restored"](self, seconds, tick, pos)

    def rides(self, every=False):
        return dict.fromkeys(range(KINDS) if every else FLYERS, 1.4) if wanted(self) else own["rides"](self, every)

    def by_road(self, pos):
        return True if wanted(self) else own["by_road"](self, pos)

    def unwanted(self, tick, reads, pos):
        if wanted(self) and self.s.get("seat") and self.s["seat"]["seat"] == 0:
            kind = next((v[1] for v in self.vehicles(reads, True) if v[0] == self.s["seat"]["handle"]), None)
            if kind in FLYERS:
                fly(self, tick, reads, pos)
                return True
        return own["unwanted"](self, tick, reads, pos)

    def later_ground(self, tick, reads, pos):
        path, until = self.s.get("leap_path"), self.s.get("leaping", 0)
        if path is not None and pos is not None and path[-1][0] < tick <= until:
            path.append((tick, pos))
        elif path is not None and (tick > until or tick < path[0][0]):
            self.log("the jump's way: %s" % "; ".join("t%d %s" % (t, self.where(p)) for t, p in path))
            self.s.pop("leap_path")
        own["later_ground"](self, tick, reads, pos)

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        if goal == GOAL:
            if self.s.pop("air", None):
                self.log("%.1f s t%d: out of the vehicle at %s" % (seconds, tick, self.where(pos)))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
            mount(self, seconds, tick, reads, pos, fw)
            return
        if goal in (GUARDS, DOOR) and climb(self, tick, pos, fw):
            return
        if goal == GUARDS and beaten(self.s, tick):
            self.s.pop("guards")
            self.later_stop()
            self.passed(seconds, tick, pos, "none of the hall's guards is left")
            return
        if goal == HALL and pos[2] > 22.0 and pos[0] > LEDGE[1] - 0.5:
            self.s.setdefault("later_step", {}).pop(HALL, None)
            if self.s.get("leaping", 0) <= tick:
                self.s.pop("pending", None)
            leap(self, seconds, tick, reads, pos, fw)
            return
        if goal == HALL and on_floor(self.s, self.goals, pos) and (
                0 < self.s.get("leaping", 0) - tick < 200 or keep(self, seconds, tick, reads, pos, fw)):
            return
        own["later_walk"](self, seconds, tick, reads, pos, fw, goal)
    driver.fight, driver.shield, driver.restored, driver.hidden = fight, shield, restored, hidden
    driver.rides, driver.by_road, driver.unwanted = rides, by_road, unwanted
    driver.later_walk, driver.later_ground = later_walk, later_ground
    return True
