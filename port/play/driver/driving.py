"""Drive along the road, steer around obstacles and fire at enemies.
Start at ride, which handles one sample at the wheel. way_on chooses the heading.
On level four the vehicle turns with the view. On level five gun_target may choose
an enemy beside or behind it, and drive_and_aim turns the view there while the vehicle follows the road.
wheel controls forward and reverse motion. tips and gets_out decide when to release the stick or leave the vehicle."""
import math

from driver.boarding import ON_FOOT, WALKED, nearest_road_point, nearest_segment, point_on_segment
from driver.geometry import bearing, box, flat, half_turn, heading, inside, off_line, road_ahead
from driver.levels import level4, level5, volume_number
from driver.look import LET_GO, move_stick

# Release the stick when the vehicle starts to tip. Watch the vertical component of its upward axis.
# Below 0.8, watch for a fall below TIP, a reading below TIP_LOST or a fall that reaches TIP_LOST
# within six ticks at the current rate. About half the vehicles below TIP_LOST hit the ground
# some 10 ticks later. Release the stick for at most TIP_LONG ticks because a slope can keep the axis low.
TIP, TIP_LOST, TIP_LONG = 0.7, 0.4, 45
# Below STANDS world units per tick the vehicle counts as stationary.
# After STANDS_FOR ticks at that speed with the stick pushed, the driver treats it as stuck.
STANDS, STANDS_FOR = 0.02, 45
ROADS = {4: level4.ROAD, 5: level5.ROAD}    # the levels whose road a vehicle is driven along
BACK_TICKS = (30, 40, 50, 60)  # Reverse for 40 ticks on the first hold, cycling through these durations.
HELD_MOST = 7               # so often held in one place it is left
SIGHT, SHOT = 25.0, 22.0    # how near an enemy the view goes up or down to, and how near one is fired at
MAX_STEER = 60.0           # degrees of yaw or pitch to correct in one sample before scaling by the gain
SHOT_EVERY = 40             # ticks from shot to shot of the fifth level's vehicle, whose gun fires once a pull
SHOT_NEAR = 5.5             # and no nearer than this: the burst reaches back to the unit
SHOT_LEAD = 6               # ticks ahead to predict the target's position
MAX_LEAD_SAMPLE_TICKS = 30  # two looks at a target farther apart than this do not tell where it goes
MAX_TARGET_HEIGHT_DIFFERENCE = 4.0
# The fifth level's vehicle stops for a group ahead of it: so many that see the unit, within GROUP_REACH and GROUP_ASIDE
# degrees of its way. It backs off from one nearer than GROUP_NEAR, and stands so many ticks at the most
GROUP, GROUP_REACH, GROUP_ASIDE, GROUP_NEAR, GROUP_FOR = 3, 16.0, 60.0, 10.0, 900
# How far beside its target a gun may point as it is fired: in degrees, or as a distance at the target if that is more.
# First for a gun that keeps firing, then for the fifth level's vehicle.
AIMED, AIMED_SHOT = (6.0, 0.8), (2.5, 0.35)


def round_bumps(at, aim, bumps, clear=2.2):
    """Return a point to steer toward from at, or aim itself if the path is clear.
    A bump marks a place where the vehicle got stuck or another vehicle stands.
    Its side is 1 for left or -1 for right. Its optional clear value overrides the default clearance.
    Steer around the first bump within that distance of the path.
    Keep steering alongside a wide bump until the vehicle passes it."""
    long = flat(at, aim)
    if long < 0.1:
        return aim
    ux, uy, first = (aim[0] - at[0]) / long, (aim[1] - at[1]) / long, None
    for b in bumps:
        dx, dy = b["at"][0] - at[0], b["at"][1] - at[1]
        ahead, left, far = dx * ux + dy * uy, dy * ux - dx * uy, b.get("clear", clear)
        if (0.4 if far <= 2.5 else -0.6 * far) < ahead < long + max(1.0, far - 2.0) and abs(left) < far and \
                (first is None or ahead < first[0]):
            first = ahead, b, far
    if first is None:
        return aim
    ahead, b, far = first
    on = max(0.0, 0.8 * far - max(0.0, ahead)) if far > 2.5 else 0.0
    if "clear" in b and ahead > 0.4:        # (allow extra clearance on the straight line there, up to 40 percent)
        far *= min(1.4, math.hypot(ahead, far) / ahead)
    return b["at"][0] - uy * b["side"] * far + ux * on, b["at"][1] + ux * b["side"] * far + uy * on, aim[2]


class Driving:
    """The unit in a driver's seat, in s["ride"]: "i" the end of the stretch of road it is on, "went" the way
    driven, "slow" the ticks it has stood while the stick pushes it, "idle" the stationary ticks that trigger a push
    in a sharp turn, "over" those on its side, "held" how often something held it, "back" the tick until which
    it goes backward, "bumps" what held it. In the fourth level the move stick only goes ahead or back: the vehicle
    turns the way the view does. The fifth level's goes where the stick points, counted from the view
    (vehicle_update_direct_steering in vehicles.cpp), so its gun can point elsewhere. "aimed" is the enemy it
    last pointed at, as (record, tick, place)."""

    def ride(self, seconds, tick, reads, pos):
        """One sample at the wheel, on a level with a road. True while the unit drives."""
        s, seat = self.s, self.s.get("seat")
        if not seat or seat["seat"] != 0 or self.level not in ROADS:
            self.ride_over(seconds, tick, pos)
            return False
        r = self.ride_so_far(seconds, tick, pos, seat)
        self.ride_goals(seconds, tick, reads, pos)
        if self.waits_for_riders(tick, pos, r, seat):
            return True
        ticks, moved = tick - r["tick"], flat(pos, r["last"])
        if not ticks:
            return True                     # (the game stands: the last lines let go by themselves)
        r.update(went=r["went"] + moved, last=pos, tick=tick)
        road, at = ROADS[self.level], self.frame(pos)
        off, along = self.on_the_road(r, at, road)
        if along >= 1.0 and r["i"] >= len(road) - 1:
            self.leaves_at_the_end(tick, pos, r)
            return True
        speed = math.hypot(*seat["speed"][:2])
        want = self.way_on(tick, reads, r, at, road, along, speed)
        turn = half_turn(want - bearing((0.0, 0.0), seat["forward"]))
        view = s.get("view") or self.view(s["facing"])
        self.learn_gain(r, view[0])
        stick = self.before_group(tick, pos, r, want)
        if stick is None:
            stick = self.wheel(tick, reads, pos, r, seat, road, at, turn, off, along, ticks, moved)
        if self.tips(r, tick, seat["up"][2], stick, speed):
            stick, r["slow"] = 0.0, 0
        stick = self.gets_out(tick, pos, r, seat, at, stick, ticks, moved)
        if stick is None:
            return True
        err, fire = self.drive_and_aim(tick, pos, r, stick, want, view, ticks)
        if tick - r.get("said", -1000) >= 100:
            r["said"] = tick
            self.log("t%d driving at %s: %.2f a tick, %.1f off the road, the view %+.0f and the vehicle %+.0f degrees "
                     "off, gain %.2f, point %d of %d%s" % (
                tick, self.where(pos), moved / ticks, off, err, turn, r["gain"], r["i"], len(road), ", firing"
                if fire else ""))
        return True

    def waits_for_riders(self, tick, pos, r, seat):
        """Whether the vehicle stands for the other players, who have 1,500 ticks to get in too or give it up."""
        if r["went"] or not 0 <= tick - r["t0"] < 1500 or not any(o.comes(seat["handle"], pos) for o in self.followers):
            return False
        r["tick"], r["last"] = tick, pos
        return True

    def leaves_at_the_end(self, tick, pos, r):
        """Get out at the road's end. Ask again once more than 60 ticks have gone by."""
        if tick - r.get("left", -1000) > 60:
            r["left"] = tick
            self.log("t%d the road's end at %s" % (tick, self.where(pos)))
            self.press_seat_action()

    def drive_and_aim(self, tick, pos, r, stick, want, view, ticks):
        """Send the steering, aiming and trigger commands for one sample. want is the driving direction in degrees.
        Return the horizontal aiming error in degrees and whether the aim and range allow a shot.
        On level five, gun_lines also checks the trigger and the time since the last shot."""
        (yaw, pitch), foe = view, self.gun_target(tick, r, pos)
        err = half_turn((bearing(pos, foe.place) if foe else want) - yaw)
        up, fire = self.gun(pos, yaw, pitch, foe)
        yaw_push, pitch_push = (max(-MAX_STEER, min(MAX_STEER, e)) for e in (err, up))
        r["push"] = yaw, yaw_push
        aside = math.radians(half_turn(want - yaw)) if self.level == 5 else 0.0
        lines = [(0, "stick left %.3f %.3f" % move_stick(-stick * math.sin(aside), stick * math.cos(aside))),
                 (50, "stick left 0 0")]
        lines += self.steer_view(yaw_push * r["gain"], pitch_push * r["gain"], ticks, 3.0)
        lines += self.gun_lines(tick, r, fire)
        self.send_timed(lines, self.running_pace(), {})
        return err, fire

    def ride_so_far(self, seconds, tick, pos, seat):
        """The state of the ride, begun again in another vehicle and after a set back into this one."""
        s, r = self.s, self.s.get("ride")
        if r and r["tick"] <= tick and r["handle"] == seat["handle"]:
            return r
        self.forget(ON_FOOT)
        self.fight_end(tick, "in a vehicle")
        self.reset_walk()
        s["ride"] = {"t0": tick, "tick": tick, "handle": seat["handle"], "i": None, "went": 0.0, "last": pos, "slow": 0,
                     "idle": 0, "held": 0, "gain": 1.0, "back": -1, "over": 0, "bumps": r["bumps"] if r else []}
        s.setdefault("ridden", set()).add(seat["handle"])
        self.log("%.1f s t%d: in the vehicle, seat %d, at %s" % (seconds, tick, seat["seat"], self.where(pos)))
        return s["ride"]

    def ride_over(self, seconds, tick, pos):
        """Out of the seat, if the unit was in one: on foot from here, and at a run in the last tunnel,
        where there is no way back."""
        r = self.s.pop("ride", None)
        if not r:
            return
        self.send(LET_GO)
        self.reset_walk()
        self.forget(WALKED)
        self.log("%.1f s t%d: out of the vehicle at %s after %d ticks and %.0f of road" % (
            seconds, tick, self.where(pos), tick - r["t0"], r["went"]))
        if self.goal == 1065 and self.frame(pos)[1] > level4.LAST_RUN:
            self.run_for(seconds, tick, pos, "on foot before the last volume", 900)

    def ride_goals(self, seconds, tick, reads, pos):
        """Of the next twelve goals, every one up to the last whose volume the vehicle is in counts as passed:
        some are a short walk from the road, and no script needs them."""
        s = self.s
        for k in range(min(len(self.goals), s["goal"] + 12) - 1, s["goal"] - 1, -1):
            goal = self.goals[k]
            b = box(reads, volume_number(goal)) if isinstance(goal, int) else None
            if b is not None and inside(pos, b):
                while s["goal"] <= k:
                    self.passed(seconds, tick, pos, "driven into volume %d" % goal if s["goal"] == k else "driven past")
                return

    # ---- the way

    @staticmethod
    def on_the_road(r, at, road):
        """Find the vehicle's road segment and store the index of its second endpoint in r["i"].
        Return the horizontal distance to the segment and the fraction traveled along it.
        The fraction can exceed 1 when the vehicle passes the endpoint."""
        if r["i"] is None:
            r["i"] = max(1, nearest_road_point(road, at))
        # Account for height here so the vehicle follows the right stretch where the road crosses itself.
        line, r["i"] = min(((off_line(road[k - 1], road[k], at), k)
                            for k in range(max(1, r["i"] - 1), min(len(road), r["i"] + 4))),
                           key=lambda found: found[0].beside + max(0.0, abs(found[0].height - at[2]) - 1.5))
        return line.beside, line.along

    def way_on(self, tick, reads, r, at, road, along, speed):
        """The way to drive, in degrees round: to a place on the road farther ahead at higher speed, round
        what stands before it."""
        if tick - r.get("looked", -1000) >= 10:
            r["looked"], r["others"] = tick, self.others(reads, r, at, road)
        ahead = road_ahead(road, r["i"], along, max(3.5, min(9.0, 3.0 + 10.0 * speed)))
        return bearing(at, round_bumps(at, ahead, r["bumps"] + r["others"])) + math.degrees(self.s["start_facing"])

    def others(self, reads, r, at, road):
        """The other vehicles near, as round_bumps takes them, each with the side that the road passes it by. What is no
        vehicle is not seen here: the roads are planned round it."""
        got = []
        for v in self.vehicles(reads, True):
            q = self.frame(v.place)
            if v.handle == r["handle"] or flat(q, at) > 16.0 or abs(q[2] - at[2]) > 4.0:
                continue
            clear = 1.1 + 0.55 * self.rides(True)[v.kind]               # (no wider, or it is a pillar that is hit)
            ends = range(max(1, r["i"] - 1), min(len(road), r["i"] + 5))
            a, b, line = nearest_segment(road, q, ends)
            if v.speed < 0.05 and line.beside >= clear - 0.2:
                continue                    # (it stands beside the road)
            # (how far left of it the road is)
            left = ((b[0] - a[0]) * (a[1] - q[1]) - (b[1] - a[1]) * (a[0] - q[0])) / max(1e-6, flat(a, b))
            sides, met = r.setdefault("sides", {}), r.setdefault("met", set())
            if v.handle not in sides or abs(left) > 1.0:
                sides[v.handle] = 1 if left >= 0.0 else -1
            if v.handle not in met:
                met.add(v.handle)
                self.log("t%d another vehicle, kind %d, %.1f away at %s, %.1f off the road" % (
                    r["tick"], v.kind, flat(q, at), self.where(v.place), abs(left)))
            got.append({"at": q, "side": sides[v.handle], "clear": clear})
        return got

    @staticmethod
    def learn_gain(r, yaw):
        """Adjusts r["gain"] for the seat's own look speed by comparing the last turn asked for with the turn
        the push made. The gain scales both axes of the next turn."""
        last_yaw, asked = r.get("push") or (yaw, 0.0)
        if abs(asked) <= 6.0:
            return
        did = half_turn(yaw - last_yaw)
        if did * asked > 0.0:
            r["gain"] = min(3.0, max(0.4, 0.8 * r["gain"] + 0.2 * r["gain"] * asked / did))

    # ---- the stick

    def wheel(self, tick, reads, pos, r, seat, road, at, turn, off, along, ticks, moved):
        """The move stick, 1 ahead to -1 back, with turn degrees to go to the way: less in a sharp turn, none in a
        sharper one while it rolls, and back for a while where something holds it."""
        stands = moved < STANDS * ticks
        stick = 1.0 if abs(turn) < 50.0 else 0.6 if abs(turn) < 100.0 else 0.0
        # (one on wheels does not turn while it stands)
        if stick:
            r["idle"] = 0
        elif r["idle"] < STANDS_FOR:
            r["idle"] = r["idle"] + ticks if stands else 0
        if r["idle"] >= STANDS_FOR:
            stick = 0.6
        if r["back"] > tick:
            stick = -1.0
        else:
            gone = sum(flat(road[k - 1], road[k])
                       for k in range(1, r["i"])) + min(1.0, along) * flat(road[r["i"] - 1], road[r["i"]])
            r["slow"] = r["slow"] + ticks if stands and stick else 0
            if r["slow"] >= STANDS_FOR:
                r.update(slow=0, held=r["held"] + 1, held_at=max(r.get("held_at", 0.0), gone))
                r["back"], stick = tick + BACK_TICKS[r["held"] % len(BACK_TICKS)], -1.0
                self.bump(r, at, heading((0.0, 0.0), seat["forward"]) - self.s["start_facing"], road)
                self.log("t%d the vehicle stands at %s, %.1f off the road, %+.0f degrees to turn: back (%d); round "
                         "it: %s" % (
                    tick, self.where(pos), off, turn, r["held"], self.standing_by(reads, pos, r["handle"])))
            elif r["held"] and gone > r["held_at"] + 10.0:
                r["held"] = 0               # (well past it on the road)
        if stick > level4.SLOW_STICK and any(math.hypot(at[0] - x, at[1] - y) <= far for x, y, far in level4.SLOW):
            stick, self.s["tips_at"] = level4.SLOW_STICK, tick
        return stick

    def before_group(self, tick, pos, r, want):
        """The move stick of the fifth level's vehicle before a group that stands on its way (want, in degrees round): back
        from it, or still where the gun's burst reaches the group and not the unit. None to drive on. In the middle of a
        group the gun cannot fire at enemies closer than SHOT_NEAR, and on normal the shield is gone within 300 ticks."""
        if self.level != 5:
            return None
        group = [flat(a.place, pos) for a in self.foes(pos, GROUP_REACH, MAX_TARGET_HEIGHT_DIFFERENCE)
                 if self.sees(a) and abs(half_turn(bearing(pos, a.place) - want)) <= GROUP_ASIDE]
        if len(group) < GROUP:
            return None
        since, place = r.get("group") or (tick, None)
        if place is None or flat(place, pos) > GROUP_REACH:
            r["group"] = since, place = tick, pos
            self.log("t%d %d that see the unit ahead, the first %.1f away, at %s: the vehicle keeps off and fires" % (
                tick, len(group), min(group), self.where(pos)))
        if tick - since > GROUP_FOR:
            return None
        r["slow"] = r["idle"] = 0           # (nothing holds it)
        return -1.0 if min(group) < GROUP_NEAR else 0.0

    @staticmethod
    def bump(r, at, way, road):
        """What holds the vehicle, 1.0 before its middle, kept with the side to pass it by: the road's at first,
        changing sides every other time from the third on."""
        q = at[0] + math.cos(way), at[1] + math.sin(way)
        old = next((b for b in r["bumps"] if math.dist(b["at"], q) < 2.0), None)
        if old:
            old["n"] += 1
            if old["n"] % 2:
                old["side"] = -old["side"]
            return
        ends = range(max(1, r["i"] - 1), min(len(road), r["i"] + 2))
        a, b, line = nearest_segment(road, q, ends)
        nearest = point_on_segment(a, b, line.along)
        to = nearest[0] - q[0], nearest[1] - q[1]
        r["bumps"].append({"at": q, "n": 1, "side": 1 if to[1] * math.cos(way) - to[0] * math.sin(way) >= 0.0 else -1})

    def tips(self, r, tick, up, stick, speed):
        """Return True while the driver should release the stick because the vehicle is tipping.
        up is the vertical component of the vehicle's upward axis. A fresh fall below TIP_LOST can start another tip.
        If the stick points forward and horizontal speed is below 1.5 when the tip starts, schedule 30 ticks
        in reverse when up reaches at least TIP_LOST + 0.05 and rises by more than 0.004 per tick,
        or when the release time runs out.
        If up reaches 0.8 first, clear the tip without scheduling reverse."""
        was, r["up"] = r.get("up"), (tick, up)
        if up < 0.9:
            self.s["tips_at"] = tick
        if up >= 0.8:
            r.pop("tip", None)
            return False
        fall = (was[1] - up) / (tick - was[0]) if was and was[0] < tick else 0.0
        tip = r.get("tip")
        if tip and tip["over"] and up < TIP_LOST and fall > 0.004:
            tip = None                      # (held again before it stood, and falling again)
        if tip is None:
            if not (up < TIP and (fall > 0.004 or up < TIP_LOST) or up - 6.0 * fall < TIP_LOST):
                return False
            tip = r["tip"] = {"t0": tick, "stick": stick, "slow": speed < 1.5, "low": up, "over": False}
            r["tips"] = r.get("tips", 0) + 1
            self.log("t%d the vehicle tips: its up at %.2f, %.3f less a tick, speed %.1f: the stick let go (%d)" % (
                tick, up, fall, speed, r["tips"]))
        tip["low"] = min(tip["low"], up)
        if not tip["over"] and (tick - tip["t0"] >= TIP_LONG or up >= TIP_LOST + 0.05 and fall < -0.004):
            tip["over"] = True
            if tip["slow"]:
                r["back"] = tick + 30 if tip["stick"] > 0.0 else -1
            self.log("t%d the vehicle's up at %.2f again, %.2f the least, after %d ticks: the stick %s" % (
                tick, up, tip["low"], tick - tip["t0"], "back" if r.get("back", -1) > tick else "ahead"))
        return not tip["over"]

    def gets_out(self, tick, pos, r, seat, at, stick, ticks, moved):
        """Return the move stick setting, or None while the unit gets out of the vehicle.
        Leave a vehicle that gets stuck too often or stays on its side. The unit can turn a tipped
        vehicle upright and get back in. Leave before the gap at the last tunnel's end because
        no vehicle fits through it. Reverse first if the vehicle could roll into the gap and block it."""
        gap = self.goal == 1065 and at[1] > level4.LAST_GAP
        if gap and 0 <= tick - r.get("gap_at", -1000) < 75:
            return None
        if gap and moved > 0.05 * ticks and at[1] < level4.LAST_GAP + 6.0:
            gap, stick = False, -1.0        # (first to a stand: it would roll into the gap, and be in the way)
        stuck = r["held"] >= HELD_MOST
        r["over"] = r["over"] + ticks if gap or stuck or seat["up"][2] < 0.2 else 0
        if not (gap or stuck or r["over"] >= 60):
            return stick
        self.log("t%d out of the vehicle at %s: %s" % (
            tick, self.where(pos), "the rest is walked" if gap else "held too long" if stuck else "on its side"))
        if gap:
            r["gap_at"] = tick
        if gap or stuck:
            self.s.setdefault("board_bad", {})[r["handle"]] = tick
        self.press_seat_action()
        r.update(held=0, over=0)
        return None

    # ---- the gun

    def gun_target(self, tick, r, pos):
        """The enemy that the fifth level's vehicle turns its gun to as it drives on, or None. It is the nearest that sees
        the unit, in range and not far above or below it, for those that the vehicle has passed go on shooting at the unit
        from beside and behind. Its place is the one it will have in SHOT_LEAD ticks, by the way it went since the last
        look, or the one it has now if that look was too long ago or at another enemy. In other levels the gun turns with
        the vehicle and has no target of its own."""
        if self.level != 5:
            r["aimed"] = None
            return None
        near = [a for a in self.foes(pos, SHOT, MAX_TARGET_HEIGHT_DIFFERENCE)
                if self.sees(a) and flat(a.place, pos) >= SHOT_NEAR]
        foe = min(near, key=lambda a: flat(a.place, pos), default=None)
        record, then, was = r.get("aimed") or (None, tick, None)
        r["aimed"] = foe and (foe.record, tick, foe.place)
        if foe is None or foe.record != record or not 0 < tick - then <= MAX_LEAD_SAMPLE_TICKS:
            return foe
        lead_fraction = SHOT_LEAD / (tick - then)       # (of the way that it went between the two looks)
        return foe._replace(place=tuple(b + lead_fraction * (b - a) for a, b in zip(was, foe.place)))

    def gun(self, pos, yaw, pitch, foe=None):
        """Return how many degrees to turn the view up, less than 0 for down, and whether to fire. The view goes to the
        height of foe, or without one to that of the nearest enemy within SIGHT, if it is at most 25 degrees to the side.
        Else it goes to 4 degrees under level, along the road. Fire at an enemy in range once the view is within AIMED
        or AIMED_SHOT of it sideways."""
        foe = foe or min(self.foes(pos, SIGHT), key=lambda a: math.dist(a.place, pos), default=None)
        if foe is None:
            return -4.0 - pitch, False
        far, aside = flat(foe.place, pos), abs(half_turn(bearing(pos, foe.place) - yaw))
        up = math.degrees(math.atan2(foe.place[2] - pos[2] - 0.2, max(0.5, far))) if aside <= 25.0 else -4.0
        near, (max_yaw_error, max_side_error) = (SHOT_NEAR, AIMED_SHOT) if self.level == 5 else (0.0, AIMED)
        allowed = max(max_yaw_error, math.degrees(math.atan2(max_side_error, max(0.5, far))))
        return up - pitch, aside <= allowed and near <= far <= SHOT

    def gun_lines(self, tick, r, fire):
        """The trigger held while the gun is to fire, told again at each sample, or its lines would let it go; pulled
        once every SHOT_EVERY ticks in the fifth level."""
        held = bool(self.s.get("trigger"))
        if self.level == 5:
            fire = fire and not held and not 0 <= tick - r.get("shot", -1000) < SHOT_EVERY
            if fire:
                r["shot"] = tick
        if not fire and not held:
            return []
        self.s["trigger"] = fire
        return [(0, "down right-trigger" if fire else "up right-trigger")]
