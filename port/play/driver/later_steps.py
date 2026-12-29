"""Carry out the steps on foot during waits in the later levels. These include using controls, entering
holes, jumping, holding position and chasing the remaining enemies.
Start with LaterPlay.one_step in later_play.py to see which action runs. Here, step_to starts a move
and later_stop cancels it."""
import collections
import math

from driver.geometry import SPEED, flat, heading
from driver.look import LET_GO
from driver.planned_walk import ARRIVED
from driver.watches import middle_specs, triple

# ANSWERS: a control answers from so near at most, some that are larger from farther, and most from their front only
# (control_is_usable_from_direction). REACH: from farther than this the unit first goes nearer along a planned way
ANSWERS, REACH = 0.95, 1.35
SIDES = 45.0                # degrees from one side of a control to the next that is tried
# a way to one of these sides may be so much longer than the straight line: most sides lie in a wall, where no way leads
SIDE_WAY = 50.0
NO_ANSWER = 24              # failed presses before requesting a checkpoint restore, up to SENT_BACK times per goal
SLOW = 0.7                  # how far the stick is pushed for a step that must end at its place
SLOW_SPEED = 0.046          # how far the unit goes in a tick of such a step
HUNT_FOR, LEFT_FOR = 900, 1500              # ticks one enemy is gone to, and those it is then left alone
HUNT_DROP = 1.5             # the usual limit on one drop on the way to it: a ledge below is easily missed
# ticks the others are waited for at a hole's edge: what let the first one down may shut again
WAITS_FOR_OTHER = 300
# an enemy gone to: its record, since when, and where it was as it was chosen
Hunted = collections.namedtuple("Hunted", "record since place")


class LaterSteps:
    """What one sample of a step does."""

    def step_to(self, pos, fw, to, ticks, tick, **how):
        """Push toward a place until the push ends or a later sample cancels it.
        Cancel the previous push first. Its scheduled release would stop the new push."""
        self.later_stop()
        self.push(pos, fw, to, ticks, tick, "later", **how)
        self.s.pop("pending", None)
        self.s["later_moves"] = True

    def later_stop(self):
        """The sticks let go and pending steps dropped, if a step or a way has moved them."""
        if self.s.pop("later_moves", None):
            self.send(LET_GO)

    # ---- a control

    def use_control(self, seconds, tick, reads, pos, fw, key, about, front, on_plate):
        """Approach a control and hold the action button in front of it.
        about gives either a position or a list of script object numbers. For a list of numbers,
        choose the nearest control. With on_plate, the unit uses the control from a lift platform
        it stands on."""
        s, place = self.s, self.nearest_control(seconds, tick, reads, pos, key.goal,
                                                about) if isinstance(about[0], int) else about
        if place is None:
            return
        u = self.use_so_far(tick, key)
        if not -0.6 < place[2] - pos[2] < 1.4:
            # (from another floor up to it first, by whichever side: its middle is up to 0.6 over its own floor)
            self.later_go(seconds, tick, reads, pos, fw, key.goal,
                          {"point": (place[0], place[1], place[2] - 0.4), "near": 0.9})
            return
        side = self.side_of_control(pos, place, front, u["side"], on_plate)
        if side and on_plate and 0.12 < flat(pos, side) < 1.6 and abs(pos[2] - place[2]) < 0.6:
            # (the floors do not have the plate: straight there)
            self.step_to(pos, fw, side, max(3, min(12, int(flat(pos, side) / SPEED))), tick, pace=SLOW)
        elif side and flat(pos, side) > ARRIVED + 0.2 and flat(pos, place) > 0.3:
            self.later_go(seconds, tick, reads, pos, fw, key.goal,
                          {"point": side, "near": 0.15, "most_cost": flat(pos, place) + SIDE_WAY})
        elif flat(pos, place) > REACH:
            self.later_go(seconds, tick, reads, pos, fw, key.goal, {"point": place, "near": 0.75})
        elif not self.step_before(tick, pos, fw, place, u) and not self.look_to(place, pos, fw, tick, 5.0) and \
                not 0 <= tick - s.get("used_at", -1000) < 60:
            if u["all"] >= NO_ANSWER and \
                    self.sent_back(seconds, tick, pos, key.goal, "%d presses for nothing" % u["all"]):
                s.pop("later_use")
                return
            s["used_at"] = tick
            u["presses"] += 1
            u["all"] += 1
            self.log("t%d %s: the action button before the control, from %s" % (tick, key.goal, self.where(pos)))
            self.send(LET_GO + ("+0 press x-button 30t",))

    def nearest_control(self, seconds, tick, reads, pos, goal, numbers):
        """The place of the nearest of these controls, script objects that may move, or None.
        A change of place may discard the planned way."""
        s, places = self.s, [triple(reads.get(middle_specs(n).middle)) for n in numbers]
        place = min((p for p in places if p), key=lambda p: math.dist(p, pos), default=None)
        if place and math.dist(place, s.get("control_at", (0.0, 0.0, 0.0))) > 0.5:
            s["control_at"] = place
            s.pop("later_way", None)
            self.log("%.1f s t%d: %s, the nearest control at %s" % (seconds, tick, goal, self.where(place)))
        return place

    def use_so_far(self, tick, key):
        """What has been tried at the control: "presses" from the "side" now, "all" of them. On to the next side after
        three presses for nothing, or once the way to this one is shut."""
        s, u, blocks = self.s, self.s.get("later_use"), self.s.get("later_blocks", {}).get(key.goal, 0)
        if not u or u["key"] != key or u["t"] > tick + 2:
            u = s["later_use"] = {"key": key, "side": 0, "presses": 0, "all": 0, "closer": 0, "blocks": blocks}
        u["t"] = tick
        if u["presses"] >= 3 or blocks > u["blocks"]:
            u.update(side=u["side"] + 1, presses=0, blocks=blocks)
            s.pop("later_way", None)
        return u

    @staticmethod
    def side_of_control(pos, place, front, side, on_plate):
        """Return where to stand to use the control. use_so_far advances side after three unsuccessful
        presses or a blocked route. With a known front, scale its offset by 1.0, 0.8 and 1.25 in turn.
        On a lift, always use 0.8 for a known front.
        Without a known front, return None at first to try the current approach. Then try directions
        SIDES degrees apart. In each cycle of 16 positions, use a distance of 0.8 for positions
        1 through 8 and 16, and 1.25 for positions 9 through 15."""
        if front:
            far = 0.8 if on_plate else (1.0, 0.8, 1.25)[side % 3]
            return place[0] + far * front[0], place[1] + far * front[1], pos[2]
        if not side:
            return None
        way, far = math.radians(SIDES * (side - 1)), 0.8 if side % 16 < 9 else 1.25
        return place[0] + far * math.cos(way), place[1] + far * math.sin(way), pos[2]

    def step_before(self, tick, pos, fw, place, u):
        """A step back from a control nearly stood upon, over which the view passes, or up to one just out of reach.
        True while one is made."""
        s, d, since = self.s, flat(pos, place), tick - self.s.get("stepped_at", -1000)
        if d < 0.4 and not 0 <= since <= 40:
            s["stepped_at"] = tick
            away = [(pos[k] - place[k]) / d if d > 0.05 else -fw[k] for k in (0, 1)]
            self.step_to(pos, fw, (pos[0] + away[0], pos[1] + away[1], pos[2]), 6, tick)
            return True
        if 0 <= since < 20:
            return True
        if d > ANSWERS and u["closer"] < 6:
            u["closer"], s["stepped_at"] = u["closer"] + 1, tick
            self.step_to(pos, fw, place, max(3, int((d - 0.75) / 0.05)), tick, pace=SLOW)
            return True
        return False

    # ---- down, and across

    def fall_in(self, seconds, tick, reads, pos, fw, key, place):
        """To the edge of a hole, and in. The floor ends some way before its middle: a slow walk
        from there, over the edge."""
        wide = place[3] if len(place) > 3 else 3.0
        if flat(pos, place) > wide + 0.4 or abs(pos[2] - place[2]) > 1.5:
            self.later_go(seconds, tick, reads, pos, fw, key.goal, {"point": place[:3], "near": wide})
        elif self.waits_at_edge(tick, pos, key):
            self.later_stop()
        else:
            self.over_the_edge(tick, pos, fw, key, place)

    def over_the_edge(self, tick, pos, fw, key, place):
        """Walk straight toward the hole. After 60 ticks without progress, step aside and try again.
        Alternate sides and make each pair of steps longer: 24 ticks each for the first two, 48 for the next two and
        so on, with 40 ticks straight ahead after each. If sidestepping fails, try jumping over a rim or wreck that
        the floor map misses. Start straight ahead again after progress or a break of 60 ticks."""
        s, d, fall = self.s, flat(pos, place), self.s.get("later_fall")
        if not fall or fall["key"] != key or d < fall["best"] - 0.2 or not 0 <= tick - fall["seen"] < 60:
            fall = s["later_fall"] = {"key": key, "best": d, "tick": tick, "hops": 0}
        fall["seen"] = tick
        since, turn = tick - fall["tick"] - 60, 0
        while since >= 24 * (turn // 2 + 1) + 40:
            since, turn = since - 24 * (turn // 2 + 1) - 40, turn + 1
        aside = 24 * (turn // 2 + 1)
        if since >= aside and fall["hops"] < turn and (d < 2.5 or tick - fall["tick"] > 300):
            fall["hops"], s["later_hop"] = turn, tick
            self.step_to(pos, fw, place, 20, tick, jump="crouched")
            return
        if 0 <= tick - s.get("later_hop", -1000) < 30:
            return
        if 0 <= since < aside:
            ux, uy = (place[0] - pos[0]) / max(d, 0.01), (place[1] - pos[1]) / max(d, 0.01)
            side = -2.0 if turn % 2 else 2.0
            place = (pos[0] - uy * side + ux, pos[1] + ux * side + uy, pos[2])
        self.step_to(pos, fw, place, 12, tick, pace=SLOW)

    def waits_at_edge(self, tick, pos, key):
        """Return True while the unit should wait at the hole for another player in a shared campaign.
        Wait up to WAITS_FOR_OTHER ticks for a player still approaching the edge. Ignore players too far
        away to join the group, already close enough or already down."""
        places = [other.own for other in self.followers if other.own is not None]
        coming = any(3.0 < math.dist(at, pos) < 25.0 and at[2] >= pos[2] - 1.5 for at in places)
        if not coming or not self.o["menus"].startswith("shared"):
            return False
        where, since = self.s.get("later_edge") or (None, tick)
        if where != key or since > tick:
            since = tick
        self.s["later_edge"] = (key, since)
        return tick - since < WAITS_FOR_OTHER

    def leap(self, tick, pos, fw, place, front):
        """Walk to front and jump toward place. Crouch in the air and try again if the jump falls short.
        Jump from the current position if the unit stands more than 0.8 above front and horizontally closer to place."""
        s = self.s
        s["later_moves"] = True
        if 0 <= tick - s.get("leapt_at", -1000) <= 70:
            return
        on = pos[2] > front[2] + 0.8 and flat(pos, place) < flat(front, place)
        if not on and flat(pos, front) > 0.45:
            self.step_to(pos, fw, front, max(4, min(12, int(flat(pos, front) / SLOW_SPEED))), tick, pace=SLOW)
        else:
            s["leapt_at"] = tick
            self.step_to(pos, fw, place, max(14, int(flat(pos, place) / SPEED) + 4), tick, jump="crouched")

    # ---- stands

    def stand_near(self, seconds, tick, reads, pos, fw, key, place):
        """Go to a place and stand there, or go from there after enemies within 25 of the unit. Such a hunt may stay off
        the place for up to 900 ticks. Then the unit goes back to it first."""
        s, (stood_at, last) = self.s, self.s.get("later_stand") or (None, tick)
        off = flat(pos, place) > 1.0 or abs(pos[2] - place[2]) > 2.0
        if (not off or stood_at == key and 0 <= tick - last < 900) and \
                self.later_hunt(seconds, tick, reads, pos, fw, 25.0):
            if not off:
                s["later_stand"] = key, tick
        else:
            self.keep_to(seconds, tick, reads, pos, fw, key.goal, place)

    def keep_to(self, seconds, tick, reads, pos, fw, goal, place):
        """To a place and no farther: whoever comes is fought from there, and nobody gone after."""
        if flat(pos, place) > 1.0 or abs(pos[2] - place[2]) > 2.0:
            self.later_go(seconds, tick, reads, pos, fw, goal, {"point": place, "near": 0.75})
        else:
            self.later_stop()

    def hold_still(self, tick, pos, fw):
        """A stand on something that moves; on a car a step back to its middle line after a push by those who ride
        along."""
        s, back = self.s, self.back_to_middle(pos) if self.middle_line() else pos
        if flat(pos, back) <= 0.5:
            self.later_stop()
        elif not 0 <= tick - s.get("middle_at", -1000) < 14:
            s["middle_at"] = tick
            self.step_to(pos, fw, back, max(3, min(12, int(flat(pos, back) / 0.05))), tick, pace=0.6)

    def keep_aboard(self, tick, reads, pos, fw, ship, far):
        """Walk around the ship's sunken ring to put the tower between the unit and nearby enemies.
        Take short turns around the tower to avoid walking through it. Without enemies, keep the
        current direction from the tower and move to distance far from its center."""
        at = triple(reads.get(middle_specs(ship).middle))
        if not at:
            return
        here, foes = heading(at, pos), [a.place for a in self.foes(pos, 25.0)]
        want = heading([sum(p[k] for p in foes) / len(foes) for k in (0, 1)], at) if foes else here
        way = here + max(-0.7, min(0.7, (want - here + math.pi) % (2 * math.pi) - math.pi))
        to = at[0] + far * math.cos(way), at[1] + far * math.sin(way), pos[2]
        if flat(pos, to) > 0.6:
            self.step_to(pos, fw, to, 8, tick)
        else:
            self.later_stop()

    # ---- whoever is left

    def later_hunt(self, seconds, tick, reads, pos, fw, reach=60.0):
        """Approach an enemy along a planned route or turn to face it at close range.
        Favor nearby enemies on the same floor. If bursts from a distance do no harm and the fight
        ignores the enemy, move within step_away so the fight can target it again.
        Return True if there is an enemy to pursue, False otherwise."""
        s = self.s
        foe = self.hunted(tick, pos, reach)
        if foe is None:
            return False
        far = math.dist(foe.place, pos)
        if self.left_alone(foe) and far <= self.o["step_away"]:
            s["left_alone"].pop(foe.record)
        if far > 5.0 or self.left_alone(foe) or not self.look_at(foe.place, pos, fw, tick, 12.0):
            self.later_go(seconds, tick, reads, pos, fw, ("foe", foe.record),
                          {"point": s["later_foe"].place, "near": 1.2, "most_drop": HUNT_DROP})
        return True

    def hunted(self, tick, pos, reach):
        """Return the enemy to pursue, or None if no eligible enemy is in reach. One in a vehicle is not eligible.
        Keep its record number, starting tick and chosen position in s["later_foe"] as a Hunted.
        Choose again if the enemy moves more than six units from that position or leaves the search.
        After HUNT_FOR ticks of pursuit, leave the enemy alone for LEFT_FOR ticks."""
        s, left, h = self.s, self.s.setdefault("later_left", {}), self.s.get("later_foe")
        foes = [a for a in self.foes(pos, reach) if not a.rides and
                not 0 <= tick - left.get(a.record, -10000) < LEFT_FOR]
        a = next((a for a in foes if h and a.record == h.record), None)
        if a is not None and 0 <= tick - h.since < HUNT_FOR and math.dist(a.place, h.place) <= 6.0:
            return a
        if a is not None and tick - h.since >= HUNT_FOR:
            left[a.record], h = tick, None
            s["later_foe"] = None
            foes.remove(a)
        if not foes:
            return None
        a = min(foes, key=lambda foe: math.dist(foe.place, pos) + 3.0 * abs(foe.place[2] - pos[2]))
        s["later_foe"] = Hunted(a.record, h.since if h and a.record == h.record else tick, a.place)
        s.pop("later_way", None)
        return a
