"""Choose where the unit waits and where it looks while a level script continues.

A "stand" is the time the unit gives a script to go on, usually after that script's wait has passed (waits.py).

Start with stand_for_living() for a script that waits for a squad to die, even when no enemy is visible.
stand_walk() takes the unit to a place named in the way file. look_there() faces a point named there.
edge_stand() keeps the unit at such a place beside an edge.
ambush_step() pauses on a way with no target volume, for a nearby hidden enemy to come out.
act_out() handles scripts that require the unit to stay outside a trigger volume."""

import math

from winplay.geometry import angle_change, angles, bearing, flat, frame_to_world
from winplay.player.aim import AIM_MIN_DISTANCE
from winplay.player.common import (
    LEVEL_FIGHT_AIM, LEVEL_FIGHT_RANGE, LEVEL_LIVING, LEVEL_SLEEP_UNTIL, WAY_AT, WAY_HIGH, WAY_JOIN)
from winplay.player.look_tests import PUSH_RATE_MIN
from winplay.player.pushes import held, reads_for
from winplay.player.scripts_read import expr_calls
from winplay.player.volume import horizontal_box_distance

# Look around during a long stand to bring more of the level into view.
# Initial delay in seconds, interval in seconds and angle per turn in degrees.
LEVEL_STAND_LOOK, STAND_LOOK_EVERY, STAND_TURN = 75.0, 20.0, 40.0
STAND_TURN_READS = 12           # the most reads of one such turn
STAND_PUSHES = 6                # pushes at most toward a stand place
STOOD_KEPT = 40                 # the stand places the report keeps
EDGE_STAND_FAR, EDGE_STAND_READS = 9.0, 8   # maximum return distance and reads per push near an edge
OUT_NEAR = 2.0                  # maximum distance from the box to wait at unless the way out is complete
OUT_CLEARANCE = 0.6             # walk this far past the nearest side when leaving the box
OUT_MOST = 900.0                # maximum seconds to wait outside
# Let a nearby hidden enemy come into view before rounding a corner.
# Maximum distance, height difference, seconds per attempt and attempts per enemy.
AMBUSH_NEAR, AMBUSH_HIGH, AMBUSH_FOR, AMBUSH_TIMES = 4.5, 1.5, 6.0, 2


class Stands:
    """The stands, the turns of the view in them, and who is waited for."""

    out_there = False           # whether the way out of a box was walked to its end

    def fresh(self):
        self.stand_place, self.stood_notes = None, []   # the way file's place walked to now; each one's note
        self.looked_at = 0.0                    # when the view was last turned to look round
        self.out_since = None                   # since when the unit has stood out of a box
        Stands.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.ambush, self.ambushed = None, {}   # the hidden enemy that may come up; how often each was
        self.nobody_from, self.nobody_for = None, None  # since when a stand for the living has found nobody; its script

    # ---- a squad's end

    @staticmethod
    def for_the_living(threads, script=None):
        """Whether a script (the one numbered SCRIPT, or any) waits on a living count or average vitality."""
        return any(LEVEL_SLEEP_UNTIL in chain and expr and expr_calls(expr) & set(LEVEL_LIVING)
                   for _, number, _, expr, _, chain in threads or [] if script is None or number == script)

    def stand_for_living(self, threads, second, r):
        """Choose a script to stand for when no nearby wait gives the unit a destination.
        Consider scripts that wait on a living count or average vitality.
        Prefer one seen waiting at a volume the player has passed.
        Leave the stand unchanged if no script qualifies."""
        went, found = [v for _, v in self.passed], []
        for script in [t.script for t in threads if self.for_the_living([t])]:
            seen = [v for w in self.waits if w["script"] == script for v in w["volumes"] if v in went]
            found.append((0 if seen else 1, script, seen[-1] if seen else None))
        if not found:
            return
        _, script, vol = min(found, key=lambda f: f[:2])
        if vol is not None and (script, vol) not in self.passed:
            self.passed.append((script, vol))
        self.stand_for, self.stand_doing = (script, second), None
        self._row(second, "no wait near to go for, and script %d%s waits for a squad's end: standing for it" % (
            script, "" if vol is None else ", at volume %d's wait before," % vol), r)

    def credit_passed_wait(self, threads, tests, second, r):
        """Recover a missing pass after a reset or a load so an "onward" way can begin.
        If no pass is recorded, look for an "onward" volume that contains the unit and is absent from TESTS.
        Credit the pass to a script waiting on a living count or average vitality. Return True if a pass is recorded."""
        on = self.rules("onwards")
        u = r.get("unit center") if r else None
        script = next((t.script for t in threads or [] if self.for_the_living([t])), None)
        if self.passed or u is None or script is None:
            return False
        for vol in sorted(on):
            if vol in [v for _, v in tests or []] or not self.in_box(vol, u):
                continue
            self.passed.append((script, vol))
            self.stand_for, self.stand_doing = (script, second), None
            self._row(second, "in volume %d's box with no script waiting for it: the save had passed that wait; standing for "
                              "script %d, which waits for a squad's end" % (vol, script), r)
            return True
        return False

    def note_nobody(self, second, threads):
        """Track how long the unit has waited for a squad without contact or other activity.
        The hunt uses this timer to widen its search. A longer wait can trigger a checkpoint reload."""
        script, _ = self.stand_for or (None, None)
        if script is None or self.target is not None or not self.for_the_living(threads, script) or self.flight_waited():
            self.nobody_from, self.nobody_for = None, None
            return
        busy = any(one is not None for one in (self.fight, self.ambush, self.retreat, self.back_rest, self.fetch)) or \
            self.current_way is not None and self.current_way["volume"] is None or \
            None not in (self.hit_at, self.nobody_from) and self.hit_at > self.nobody_from or \
            any(self.enemy(o) and o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.others)
        if self.nobody_from is None or self.nobody_for != script or busy:
            self.nobody_from, self.nobody_for = second, script

    def nobody(self, second):
        """Return the seconds spent waiting for a squad without contact or other activity.
        Return zero when the timer is off."""
        return 0.0 if self.nobody_from is None else second - self.nobody_from

    # ---- the way file's places to stand at

    def begin_stand_place(self, vol, count, second):
        """Set the place stand_walk() goes to: the way file's stand place for volume VOL, whose wait has just passed.
        Set none if the file names no place or the start frame is unknown."""
        self.stand_place = None
        ways = self.ways_here(count)
        place = ways["stands"].get(vol) if ways else None
        if place is None or self.frame is None:
            return
        note = {"volume": vol, "run second": round(second, 1), "from": None, "pushes": 0, "ended": None, "left": None}
        if len(self.stood_notes) < STOOD_KEPT:
            self.stood_notes.append(note)
        self.stand_place = {"volume": vol, "place": frame_to_world(self.frame, place), "note": note}

    def end_stand_place(self, why, second, r):
        """The walk to a stand place is over."""
        s, self.stand_place = self.stand_place, None
        if s is None:
            return
        note = s["note"]
        note["ended"] = why
        if r is not None and r.get("unit center") is not None:
            note["left"] = round(flat(r["unit center"], s["place"]), 2)
        self._row(second, "the way file's stand place after volume %d: %s%s" % (
            s["volume"], why, "" if note["left"] is None else " (%.2f from it)" % note["left"]), r)

    def stand_walk(self, view, pad, now, second, r):
        """Return True if the unit starts a push toward the stand place.
        Return False if the place or the unit's position is unknown, the unit is there, or it cannot get there."""
        s, u = self.stand_place, r.get("unit center")
        if s is None or u is None:
            return False
        goal, note = s["place"], s["note"]
        left = flat(u, goal)
        if note["from"] is None:
            note["from"] = round(left, 2)
        why = None
        if left <= WAY_AT:
            why = "the unit stands there" if note["pushes"] else "the unit stands there already"
        elif abs(u[2] - goal[2]) > WAY_HIGH or left > WAY_JOIN:
            why = "out of reach (%.2f away, %.2f in height): the unit stands where it is" % (left, u[2] - goal[2])
        elif note["pushes"] >= STAND_PUSHES:
            why = "not there in %d pushes: the unit stands where it is" % note["pushes"]
        if why is not None:
            self.end_stand_place(why, second, r)
            return False
        note["pushes"] += 1
        self.walk_to(view, pad, now, second, r, goal,
                     "the level: to the way file's stand place after volume %d ({reads}, {left} to it)" % s["volume"])
        return True

    def edge_stand(self, view, pad, now, second, r):
        """Return True while keeping the unit at a stand place near an edge.
        Walk back if displaced, otherwise look around or face the specified point.
        Ignore height differences on a moving floor or inside the volume, which may span a lift shaft."""
        if not self.ways or self.ways_off or self.frame is None:
            return False
        u, edged = r["unit center"], [v for v in self.ways["stands"] if v in self.ways["edges"]]
        # (a run from a save made there has seen no wait pass: the one in whose box the unit stands)
        vol = self.last_passed() if self.passed else next((v for v in edged if self.in_box(v, u)), None)
        if vol not in edged or vol in self.ways["onwards"]:
            return False
        goal = frame_to_world(self.frame, self.ways["stands"][vol])
        left = flat(u, goal)
        if left > EDGE_STAND_FAR or \
                abs(u[2] - goal[2]) > WAY_HIGH and not self.riding(u, second) and not self.in_box(vol, u):
            return False
        if left > WAY_AT:
            self.walk_to(view, pad, now, second, r, goal,
                         "the level: back to the stand place after volume %d, {left} away ({reads})" % vol,
                         most=EDGE_STAND_READS)
        elif not self.look_there(view, pad, now, second, r, [vol]):
            self.look_round(view, pad, now, second, r, self.hunt["since"] if self.hunt is not None else second)
        return True

    # ---- the view

    def turn_reads(self, degrees):
        """Return for how many gamepad reads the stick is pushed for one turn of so many degrees, to either side. That is
        STAND_TURN_READS at most, so a wide turn takes more than one push."""
        return reads_for(abs(degrees), max(self.turn_rate, PUSH_RATE_MIN), STAND_TURN_READS)

    def turn_view(self, view, pad, now, second, r, point, doing, words):
        """Turn toward POINT and return True if the unit pushed the look stick."""
        want = angle_change(angles(r["direction"])[1], bearing(r["unit center"], point))
        if abs(want) > LEVEL_FIGHT_AIM:
            reads = self.turn_reads(want)
            self.look_push(view, pad, now, second, r, want, reads, "the level: %s, a turn %s %d reads (%.0f degrees to %s)" % (
                doing, "left" if want > 0 else "right", reads, abs(want), words))
            return True
        return False

    def turn_and_pitch(self, push, point, away, doing, words):
        """Turn toward POINT and return the pitch error in degrees, or None while turning."""
        if self.turn_view(*push, point, doing, words):
            return None
        reading = push[-1]
        rise = point[2] - reading["point"][2]
        return math.degrees(math.atan2(rise, max(away, AIM_MIN_DISTANCE))) - angles(reading["direction"])[0]

    def look_push(self, view, pad, now, second, r, want, reads, words):
        self.turns += 1
        x = (-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect
        self._push(view, pad, now, second, r, "turn", held("right", ["%.2f" % x, "0"], reads), words, reads=reads, want=want)

    def look_there(self, view, pad, now, second, r, vols):
        """Face the point named by the first matching "look" line in VOLS.
        Some doors open only when the player looks at them. Return True if a line matches,
        even if the unit already faces the point. Return False without a match or a starting frame."""
        looks = self.rules("looks")
        vol = next((v for v in vols if v in looks), None)
        if vol is None or self.frame is None:
            return False
        self.turn_view(view, pad, now, second, r, frame_to_world(self.frame, looks[vol]), "standing", "the place to look at")
        return True

    def look_round(self, view, pad, now, second, r, since=None):
        """Make one push toward a right turn of STAND_TURN degrees at intervals during a long stand.
        SINCE is the start of the delay. Without it, use the time kept in stand_for."""
        if since is None:
            _, since = self.stand_for
        if second - since < LEVEL_STAND_LOOK or second - max(since, self.looked_at) < STAND_LOOK_EVERY:
            return
        self.looked_at = second
        stand = self.open_stand()
        if stand is not None:
            stand["looks"] = stand.get("looks", 0) + 1
        reads = self.turn_reads(STAND_TURN)
        self.look_push(view, pad, now, second, r, -STAND_TURN, reads,
                       "the level: standing, a look round (a turn right %d reads)" % reads)

    def ambush_step(self, view, pad, now, second, r):
        """On a way with no target volume, pause for a nearby hidden enemy to appear.
        Return True while waiting or when abandoning the way after a timeout."""
        k = self.current_way
        if k is None or k["volume"] is not None or r.get("unit center") is None or self.vital is None or \
                not self.fight_on or self.unarmed() or self.retreat is not None or self.fight is not None:
            self.ambush = None
            return False
        near = [o for o in self.enemies() if o["distance"] <= AMBUSH_NEAR and abs(o["height"]) <= AMBUSH_HIGH]
        if any(self.in_sight(o) for o in near):
            self.ambush = None          # (the fight's turn)
            return False
        if self.ambush is None:
            near = [o for o in near if self.ambushed.get(o["index"], 0) < AMBUSH_TIMES]
            if not near:
                return False
            index = near[0]["index"]
            self.ambushed[index] = self.ambushed.get(index, 0) + 1
            self.ambush = {"index": index, "until": second + AMBUSH_FOR}
            self._row(second, "an enemy %.2f away behind something: the way to it waits, for it to come" %
                      near[0]["distance"], r)
        o = next((o for o in near if o["index"] == self.ambush["index"]), None)
        if o is not None and second <= self.ambush["until"]:
            self.turn_view(view, pad, now, second, r, o["at"], "standing", "the enemy behind something")
            return True
        self.ambush = None
        if o is not None:
            self.end_way("the enemy %.2f away did not come out in %g s" % (o["distance"], AMBUSH_FOR), second, r)
        return o is not None

    # ---- a wait that asks the player to be out of the volume

    def act_out(self, view, pad, now, second, r, inside, local):
        """Handle a wait that requires the unit outside the box. Follow the way out if available,
        leave by the nearest side if still inside, and approach the box if too far away.
        Once the way out is complete, the unit can wait farther away."""
        if self.retreat_step(view, pad, now, second, r):
            return
        if self.current_way is not None:
            note = self.current_way["note"]
            if self.follow_way(view, pad, now, second, r):
                return
            self.out_there = note.get("ended") == "walked to its end"
        if inside:
            self.walk_to(view, pad, now, second, r, self.out_by_side(r["unit center"], local),
                         "the level: out of volume %d ({reads}, {left} to its side)" % self.index, least=2)
            return
        away = horizontal_box_distance(local, self.extents)
        if not self.out_there and away > OUT_NEAR:
            self.state = "walk"
            self.act(view, pad, now, second, r)
            return
        if self.out_since is None:
            self.out_since = second
            self.end_search("near enough to a box the player is to be out of", second)
            self._row(second, "standing out of volume %d, %.2f from its side, until the wait passes" % (self.index, away), r)
        elif second - self.out_since >= OUT_MOST:
            self.left.add(self.target)
            self._row(second, "stood %.0f s out of volume %d and the wait goes on: left alone" % (
                second - self.out_since, self.index), r)
            self.drop_wait()
            return
        self.look_round(view, pad, now, second, r, self.out_since)

    def out_by_side(self, u, local):
        """Return the world point [x, y] that lies OUT_CLEARANCE past the nearest of the box's four sides.
        U is the unit's place in the world, LOCAL its place in the box's frame."""
        x, y = (-at if at < size - at else size - at for at, size in zip(local[:2], self.extents))
        x, y = (x + math.copysign(OUT_CLEARANCE, x), 0.0) if abs(x) < abs(y) else (0.0, y + math.copysign(OUT_CLEARANCE, y))
        forward = self.box["volume forward"]
        n = math.hypot(forward[0], forward[1]) or 1.0
        return [u[0] + (x * forward[0] - y * forward[1]) / n, u[1] + (x * forward[1] + y * forward[0]) / n]
