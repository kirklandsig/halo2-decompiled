"""Walk the player back into a trigger volume in the first level and continue after the lift (--answer-volume).

A trigger volume is a box. Its three extents run from its position along its forward, left and up vectors.
The game tests whether the center of the player's unit is inside.

Start with VolumeAnswer.poll(). After the player uses the control, the level wants the player back in volume 0.
A change in a script global signals the next wait. The player retraces its own path to the point nearest
the center of the box, then walks to the center and stands there.

If a lift carries the player out through the top, poll() waits for the height to settle.
When other volumes are watched, next_volume() looks for the nearest one on that floor to visit next."""

import math

from winplay.carriers import VOLUMES, VOLUME_SIZE
from winplay.geometry import angles, bearing, box_centre, box_parts, flat, off, volume_inside, volume_local
from winplay.memory import UNIT_CENTRE, short16
from winplay.watched import WATCH_IDLE
from winplay.player.common import (
    ASIDE_READS, ASIDE_SIDES, BESIDE, VOLUME_COUNT_SPEC, VOLUME_NONE, VOLUME_PLAYER, VOLUME_SETTLED)
from winplay.player.device import DeviceAnswer, object_watch
from winplay.player.scripts_read import script_global_spec

VOLUME_INDEX = 0                # the trigger volume
VOLUME_GLOBAL = 43              # the script global whose change begins the walk; -1: at once
VOLUME_WAIT_MOST = 600.0        # seconds after the device test at most before the walk begins all the same
VOLUME_SPACING = 0.5            # the way's points: the player's own path, a point every this far (flat)
VOLUME_CENTRE_TOLERANCE = 0.05  # omit the box centre if the last waypoint is this close horizontally
VOLUME_JUMP = 1.5               # two reads this far apart are no walk: the path begins again after them
VOLUME_AT = 0.3                 # within this of a way point (flat): on to the next
VOLUME_CROSS = 0.4              # a later way point this near the player: the way's loop between is left out
VOLUME_ASIDE_AFTER = 2          # consecutive blocked walks before stepping aside
VOLUME_AIM = 15.0               # degrees: turn before walking if farther off, unless already close to the way point
VOLUME_WALK_READS = 8           # the most reads of a walk push
VOLUME_PROGRESS = 0.1           # a larger gain toward the waypoint restarts the stall timer
VOLUME_STALL = 60.0             # seconds without progress before advancing or retrying the last waypoint
VOLUME_LIFT_CHANGE = 0.05       # minimum height change that restarts the wait for the lift to stop
VOLUME_LIFT_STILL = 10.0        # carried up out of the box's top: the height still this long is the lift's end
VOLUME_MOST = 16                # the volumes watched (the second level has 7)
VOLUME_FLOOR = 1.0              # a box the unit's centre is no more than this below or above
GLOBALS_KEPT = 60               # the changes of the script global the report keeps
VOLUME_ROW_KEYS = ("run second", "what", "turned", "moved", "to the way point", "to the centre", "way point",
                   "inside")


def volume_specs(index=VOLUME_INDEX, player=VOLUME_PLAYER, global_index=VOLUME_GLOBAL):
    """The watches the volume answer reads, by role: the scenario's trigger volume count and the volume's object name,
    forward, up, position and extents (s_scenario_trigger_volume), the player's unit's centre, and the script global that begins the
    walk when GLOBAL_INDEX is nonnegative."""
    volumes = f"g_scenario->0x{VOLUMES:x}"
    at = VOLUME_SIZE * index
    specs = {"volume count": VOLUME_COUNT_SPEC,
             "volume object": f"{volumes}->0x{at + 4:x}:u16",
             "volume forward": f"{volumes}->0x{at + 0xc:x}:f32x3",
             "volume up": f"{volumes}->0x{at + 0x18:x}:f32x3",
             "volume position": f"{volumes}->0x{at + 0x24:x}:f32x3",
             "volume extents": f"{volumes}->0x{at + 0x30:x}:f32x3",
             "unit centre": f"{object_watch(player)}->0x{UNIT_CENTRE:x}:f32x3"}
    if global_index >= 0:
        specs["hint global"] = script_global_spec(global_index)
    return specs


def volume_specs_all(most=VOLUME_MOST):
    """The watches for the walk after the lift: each of the first MOST volumes' object name, forward, up, position and extents,
    by index and role."""
    got = {}
    for k in range(most):
        one = volume_specs(k, VOLUME_PLAYER, -1)
        got[k] = dict((role, one[role]) for role in ("volume object", "volume forward", "volume up",
                                                     "volume position", "volume extents"))
    return got


def horizontal_box_distance(local, extents):
    """Return the distance to the box's footprint in local coordinates, zero within it."""
    x, y = local[:2]
    return math.hypot(max(0.0, -x, x - extents[0]), max(0.0, -y, y - extents[1]))


class VolumeAnswer(DeviceAnswer):
    """Walk the player into trigger volume INDEX, and after a lift into the others on that floor.
    ViewAnswer polls it once the device answer is done. It pushes the sticks by DeviceAnswer's methods.
    COLS: volume_specs()'s columns and the camera's."""

    name = "volume"

    def __init__(self, cols, index=VOLUME_INDEX, global_index=VOLUME_GLOBAL, wait_most=VOLUME_WAIT_MOST,
                 others=None):
        DeviceAnswer.__init__(self, cols)
        self.init_args = (cols, index, global_index, wait_most, others)
        self.index, self.global_index, self.wait_most = index, global_index, wait_most
        self.volumes_watched = others     # {volume index: {role: column}} of every watched volume
        self.live_to = None         # each row's reader while the run goes (level-live.tsv)
        self.state = "waiting"      # waiting, walk, inside, lifted, carried, on an object, no such volume,
                                    # another level
        # the lift: the run second it took the unit out of the box, the unit's height above the box's floor as last noted,
        # the run second of that note, and the greatest height
        self.lifted_at, self.lift_height, self.lift_still, self.lift_top = None, None, None, None
        self.sought = [index]       # the volumes gone for, in turn
        self.hops = []              # the walks after the lift: [{index, distance, began, inside at}]
        self.first_polled_at = None  # run second the device test was answered (the volume answer first polled)
        self.base, self.global_now = None, None     # the global's value then, and now
        self.began, self.began_why = None, None     # run second the walk began, and why
        self.way, self.at = [], 0   # the way points (flat, with the camera's height) and the one walked to
        self.path_points, self.path_from = 0, None  # the player's path as read: its points, from run second
        self.loops_cut = 0          # loops of the way left out
        self.centre, self.extents, self.facts = None, None, {}
        self.inside_at, self.inside_seconds, self.inside_since, self.times_inside = None, 0.0, None, 0
        self.last_local = None      # the unit's centre in the volume's frame, newest
        self.walks, self.turns, self.steps_aside, self.stalls = 0, 0, 0, 0
        self.sweep = 0              # the steps aside since a walk last moved the player: they pick from ASIDE_SIDES
        self.goal_best, self.goal_best_at = None, None  # the nearest it came to the way point gone to, and when
        self.global_changes = []    # [(run second, value)] the first value and its changes (60 entries in all)
        self.count_first = None     # the level's volume count as first read: another count is another level
        self.level_changed_at = None
        self.last_push_end = None   # run second the newest judged push ended
        self.carried_at, self.carry_most = None, None   # out of the box with no push of ours: when, how far

    def read(self, samples, after=None):
        return self.newest_read(samples, after, ("volume forward", "volume up", "volume position", "volume extents",
                                                 "unit centre"))

    def _row(self, second, what, r, **extra):
        row = {"run second": round(second, 1), "phase": self.name, "what": what}
        if r and self.centre is not None:
            row["to the centre"] = round(flat(r["point"], self.centre), 2)
            if self.way and self.at < len(self.way):
                row["to the way point"] = round(flat(r["point"], self.way[self.at]), 2)
                row["way point"] = "%d of %d" % (self.at + 1, len(self.way))
            if self.last_local is not None:
                row["inside"] = "yes" if self.state == "inside" else "no"
        row.update(extra)
        self.rows.append(row)
        if self.live_to is not None:
            self.live_to(row)
        return row

    def path(self, view, samples):
        """The player's own path: the reads since the walk test, a point every VOLUME_SPACING, begun again after a jump."""
        if self.keeper is not None:
            self.keeper.update(samples)
        # Retrace all samples in time order. Even without a keeper, skip idle and missing views.
        since = view.walked_at
        points, last = [], None
        for k, (second, v) in enumerate(samples):
            p, d = v[self.cols["point"]], v[self.cols["direction"]]
            if since is not None and second < since or p is None or d is None or [p, d] == list(WATCH_IDLE) or \
                    not self.own_view(k):
                continue
            if last is not None and flat(last, p) >= VOLUME_JUMP:
                points = []
            last = p
            if not points or flat(points[-1], p) >= VOLUME_SPACING:
                points.append(list(p))
                if self.path_from is None or len(points) == 1:
                    self.path_from = second
        return points

    def begin(self, view, second, samples, r, why):
        """The way: the player's path back to its point nearest the box's centre, then the centre."""
        points = self.path(view, samples)
        self.path_points = len(points)
        way = []
        if points:
            j = min(range(len(points)), key=lambda i: (flat(points[i], self.centre), -i))
            way = [list(q) for q in reversed(points[j:])]
        if not way or flat(way[-1], self.centre) > VOLUME_CENTRE_TOLERANCE:
            way.append([self.centre[0], self.centre[1], r["point"][2]])
        self.way, self.at = way, 0
        self.began, self.began_why, self.state = round(second, 1), why, "walk"
        self.goal_best, self.goal_best_at = None, second
        self._row(second, "the walk begins (%s): %d way points, %.2f along them" % (
            why, len(way), sum(flat(a, b) for a, b in zip([r["point"]] + way, way))), r)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        if self.first_polled_at is None:
            self.first_polled_at = second
        r = self.read(samples)
        if r is None:
            return
        self.note_global(r)
        if self.state in ("on an object", "no such volume", "another level") or self.other_level(second, r) or \
                self.centre is None and not self.find_volume(second, r):
            return
        self.note_place(second, r)
        if self.push:
            self.judge_push(view, pad, now, second, samples, r)
            return
        if self.state in ("inside", "carried") or self.state == "lifted" and (
                self.volumes_watched is None or r["second"] - self.lift_still < VOLUME_LIFT_STILL or not self.next_volume(second, r)):
            return
        if self.state == "waiting":
            why = self.walk_due(second)
            if why is None:
                return
            self.begin(view, second, samples, r, why)
        self.act(view, pad, now, second, r)

    def note_global(self, r):
        """Keep the first and the newest value of the script global whose change begins the walk.
        Its changes are kept for the report."""
        if r.get("hint global") is None:
            return
        value = short16(r["hint global"])
        self.base = value if self.base is None else self.base
        if (not self.global_changes or self.global_changes[-1][1] != value) and len(self.global_changes) < GLOBALS_KEPT:
            self.global_changes.append((round(r["second"], 1), value))
        self.global_now = value

    def other_level(self, second, r):
        """Whether another level has begun, as its count of volumes tells: this answer's volumes are gone with the first."""
        count = r.get("volume count")
        self.count_first = count if self.count_first is None else self.count_first
        if count is None or count == self.count_first:
            return False
        self.state, self.level_changed_at = "another level", round(r["second"], 1)
        self._row(second, "the level's volume count went from %d to %d: another level, the answer stops" % (
            self.count_first, count), None)
        return True

    def find_volume(self, second, r):
        """Take the volume's box from the reading R and return True.
        Return False, with the reason in self.problem, for a volume that is not there or moves with an object."""
        count, thing = r.get("volume count"), r.get("volume object")
        if count is not None and not 0 <= self.index < count:
            self.state = "no such volume"
            self.problem = "trigger volume %d is not one of the level's %d" % (self.index, count)
        elif thing is not None and thing != VOLUME_NONE:
            self.state = "on an object"
            self.problem = "trigger volume %d is placed on an object (its object name %d), not answered" % (
                self.index, thing)
        if self.problem is not None:
            self._row(second, self.problem, None)
            return False
        self.centre, self.extents = box_centre(r), list(r["volume extents"])
        self.facts = {"count": count, "extents": [round(e, 2) for e in self.extents],
                      "centre to the player": round(flat(r["point"], self.centre), 2)}
        if r.get("flag") is not None:
            self.facts["centre to the flag"] = round(flat(r["flag"], self.centre), 2)
        return True

    def finish_stay(self, r):
        """Add the completed stay to the time inside the trigger volume."""
        if self.inside_since is not None:
            self.inside_seconds += r["second"] - self.inside_since
            self.inside_since = None

    def note_place(self, second, r):
        """Where the unit is, against the box; how it came out of it, if it did."""
        inside, local = volume_inside(r["unit centre"], *box_parts(r))
        self.last_local = local
        if inside and self.state != "inside":
            self.came_in(second, r, local)
        elif not inside and self.state == "inside":
            self.finish_stay(r)
            self.came_out(second, r, local)
        if self.state == "carried":
            self.carry_most = max(self.carry_most, flat(r["unit centre"], self.centre))
        elif self.state == "lifted" and abs(local[2] - self.lift_height) >= VOLUME_LIFT_CHANGE:
            self.lift_height, self.lift_still = local[2], r["second"]
            self.lift_top = max(self.lift_top, local[2])

    def came_in(self, second, r, local):
        self.times_inside += 1
        self.inside_since = r["second"]
        if self.inside_at is None:
            self.inside_at = round(r["second"], 1)
        if self.hops and self.hops[-1]["inside at"] is None and self.hops[-1]["index"] == self.index:
            self.hops[-1]["inside at"] = round(r["second"], 1)
        was, self.state = self.state, "inside"
        self._row(second, "inside volume %d (the unit's centre at %s of %s in its frame)%s" % (
            self.index, " ".join("%.2f" % x for x in local), " ".join("%.2f" % e for e in self.extents),
            " before the walk" if was == "waiting" else ""), r)
        if was == "waiting" and self.began is None:
            self.began, self.began_why = round(second, 1), "inside already"

    def came_out(self, second, r, local):
        """Out of the box: lifted out of its top or carried out by the level, and then the player stands; or else walked."""
        walked = self.began is not None and self.began_why != "inside already"
        settled = None if self.last_push_end is None else r["second"] - self.last_push_end
        if 0.0 < local[0] < self.extents[0] and 0.0 < local[1] < self.extents[1] and local[2] >= self.extents[2]:
            self.state, self.lifted_at = "lifted", round(r["second"], 1)
            self.lift_height, self.lift_still, self.lift_top = local[2], r["second"], local[2]
            self._row(second, "carried up out of volume %d (%.2f above its floor): standing" % (self.index, local[2]), r)
        elif walked and self.push is None and (settled is None or settled >= VOLUME_SETTLED):
            self.state, self.carried_at = "carried", round(r["second"], 1)
            self.carry_most = flat(r["unit centre"], self.centre)
            self._row(second, "carried out of volume %d (the unit's centre at %s in its frame), %s: standing" % (
                self.index, " ".join("%.2f" % x for x in local),
                "no push of ours" if settled is None else "%.0f s after our last push ended" % settled), r)
        else:
            self.state = "walk" if walked else "waiting"
            self._row(second, "out of volume %d again" % self.index, r)
            if walked:
                self.at = max(0, min(self.at, len(self.way) - 1))

    def walk_due(self, second):
        """Why the walk begins now, or None."""
        if self.global_index < 0:
            return "at once"
        if self.base is not None and self.global_now != self.base:
            return "global %d changed from %d to %d" % (self.global_index, self.base, self.global_now)
        if second - self.first_polled_at >= self.wait_most:
            return "%.0f s after the device test, global %d unchanged" % (
                second - self.first_polled_at, self.global_index)
        return None

    def next_volume(self, second, r):
        """The nearest other volume on the floor the lift has stopped at, gone for; False when there is none,
        and the player stands."""
        unit, count, near = r["unit centre"], r.get("volume count"), []
        for k, cols in sorted(self.volumes_watched.items()):
            box = dict((role, r["values"][c]) for role, c in cols.items())
            parts = box_parts(box)
            if k in self.sought or count is not None and k >= count or parts is None or \
                    box.get("volume object") not in (None, VOLUME_NONE):
                continue
            local = volume_local(unit, *parts[:3])
            if -VOLUME_FLOOR <= local[2] <= parts.extents[2] + VOLUME_FLOOR:
                near.append((horizontal_box_distance(local, parts.extents), k, box))
        if not near:
            self.volumes_watched = None
            self._row(second, "the lift stopped %.2f above volume %d's floor; no other volume on this floor" % (
                self.lift_height, self.index), r)
            return False
        away, k, box = min(near, key=lambda n: n[:2])
        self._row(second, "the lift stopped %.2f above volume %d's floor: on to volume %d, %.2f away" % (
            self.lift_height, self.index, k, away), r)
        self.index = k
        self.sought.append(k)
        self.cols.update(self.volumes_watched[k])
        self.centre, self.extents = box_centre(box), list(box["volume extents"])
        self.walk_straight(second, r)
        self.state = "walk"
        self.hops.append({"index": k, "distance": round(away, 2), "began": round(second, 1), "inside at": None,
                          "extents": [round(x, 2) for x in self.extents]})
        return True

    def walk_straight(self, second, r):
        """The box's middle is the way's only point."""
        self.way, self.at = [[self.centre[0], self.centre[1], r["point"][2]]], 0
        self.goal_best, self.goal_best_at, self.blocked = None, second, 0

    def next_point(self, second, at):
        self.at, self.goal_best, self.goal_best_at = at, None, second

    def act(self, view, pad, now, second, r):
        """Choose the next waypoint and push toward it.
        After a stall, reset the progress timer and advance if another waypoint remains. Send no push on that poll."""
        p = r["point"]
        for k in range(len(self.way) - 1, self.at, -1):
            if flat(p, self.way[k]) <= VOLUME_CROSS:        # (the way comes by here again: the loop between is left out)
                self.loops_cut += k > self.at + 1
                self.next_point(second, k)
                break
        while self.at < len(self.way) - 1 and flat(p, self.way[self.at]) <= VOLUME_AT:
            self.next_point(second, self.at + 1)
        goal = self.way[self.at] if self.way else self.centre
        left = flat(p, goal)
        if self.goal_best is None or left < self.goal_best - VOLUME_PROGRESS:
            self.goal_best, self.goal_best_at = left, second
        elif second - self.goal_best_at > VOLUME_STALL:
            self.stalls += 1
            self._row(second, "no nearer way point %d in %g s: on to the next" % (self.at + 1, VOLUME_STALL), r)
            next_at = self.at + 1 if self.at + 1 < len(self.way) else self.at
            self.next_point(second, next_at)
            self.blocked = 0
            return
        want = off(angles(r["direction"])[1], bearing(p, goal))
        if self.blocked >= VOLUME_ASIDE_AFTER:
            self.sweep += 1
            self.steps_aside += 1
            self.step_aside(view, pad, now, second, r, ASIDE_SIDES[(self.sweep - 1) % len(ASIDE_SIDES)], ASIDE_READS)
        elif abs(want) > VOLUME_AIM and left >= BESIDE:
            self.turns += 1
            self._turn(view, pad, now, second, r, want, "toward way point %d" % (self.at + 1))
        else:
            self.walks += 1
            self.forward(view, pad, now, second, r, left, VOLUME_WALK_READS, "to way point %d of %d" % (
                self.at + 1, len(self.way)))

    def judge(self, view, p, r, second):
        DeviceAnswer.judge(self, view, p, r, second)
        self.last_push_end = p["ended"]
        if p["kind"] == "walk" and self.blocked == 0:
            self.sweep = 0

    def time_inside(self):
        """Return the seconds inside the trigger volume for the report, including an unfinished stay."""
        elapsed = self.inside_seconds
        if self.inside_since is not None:
            elapsed += max(0.0, self.last_second - self.inside_since)
        return round(elapsed, 1)

    def summary(self):
        return {"index": self.index, "state at the end": self.state, "global": self.global_index,
                "global first": self.base, "global changes": self.global_changes,
                "device answered at run second": None if self.first_polled_at is None
                else round(self.first_polled_at, 1),
                "began at run second": self.began, "began why": self.began_why,
                "way points": len(self.way), "path points": self.path_points, "loops cut": self.loops_cut,
                "walks": self.walks, "turns": self.turns, "steps aside": self.steps_aside, "stalls": self.stalls,
                "row count": len(self.rows), "inside at run second": self.inside_at, "times inside": self.times_inside,
                "seconds inside": self.time_inside(), "volume": self.facts,
                "lifted at run second": self.lifted_at, "another level at run second": self.level_changed_at,
                "lift top": None if self.lift_top is None else round(self.lift_top, 2),
                "carried at run second": self.carried_at,
                "carried most": None if self.carry_most is None else round(self.carry_most, 2),
                "hops": self.hops,
                "degrees per read": round(self.turn_rate, 2), "walk per read": round(self.walk_rate, 3),
                "problem": self.problem}
