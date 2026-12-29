"""Find doors and other obstacles near the player and decide how to get past them.

Start with read_doors for the door states and things_on for loose objects. door_wait decides when
to stop at a shut door. leave_door and door_hunt handle a script that may be waiting for a door
behind the player to close.

The game checks every few ticks for a living unit allowed to open a door. The door takes about
a second to open and stays open while such a unit is in reach. Some doors do not open when a unit
approaches (DOOR_NOT_ITSELF). Others open from one side only. To let a door close, the player moves farther
into the trigger volume or hunts enemies near the door.

self.current_way, called K here, is the way the unit walks. walking.py lists its fields. turn_to_way is about
waits, not doors: it drops a wait chosen without a nearby way when another wait has one."""

import collections
import math
import struct

from winplay.geometry import box_parts, flat, frame_to_world, off_leg, volume_inside
from winplay.memory import UNIT_CENTER
from winplay.player.common import (
    DOOR_KEPT_MOST, LEVEL_FIGHT_LEAST, LEVEL_HUNT_AFTER, MACHINE_AT, OBJECT_MACHINE, OBJECT_VITALITY,
    PLAYER_UNIT_HANDLE, THING_LEAST, THING_MOST, THING_ROUND, WAY_AT, WAY_HIGH)
from winplay.player.riding import OBJECT_BIPED, OBJECT_VEHICLE, UNIT_DEAD_FLAG, unit_flag
from winplay.player.vitals import VITALITY, at_peace, peace_mask, read_team

OBJECT_THINGS = (OBJECT_VEHICLE, 6, 8, 11)   # loose obstacles on a way include vehicles, scenery, controls and crates
THING_SIZE = 0x40               # the bytes of one that are read
THING_HEIGHT_MARGIN = 0.5       # allow for the unit's height above and below its center
THING_MIN_DISTANCE = 0.05       # skip objects centered on the unit in the horizontal plane when looking ahead
STANDS_NEAR, STANDS_HIGH, STANDS_ACROSS = 1.8, 1.6, 0.8     # a unit in the way is at most so far from the player's (flat),
                                # so much higher or lower, and so far beside the walk
MACHINE_SIZE = 0x1d4            # the bytes of a machine that are read
MACHINE_DEFINITION = (("type", 0x11c, "<h"), ("radius", 0x118, "<f"), ("seconds", 0x120, "<f"))     # fields of its definition
MACHINE_DOOR = 0                # a door's type there
DOOR_NOT_ITSELF, DOOR_STAYS, DOOR_ONE_SIDE, DOOR_ONE_SIDE_PLAYER = 1, 2, 4, 8   # a door's flags: does not open by itself,
                                # stays open, shut to units on its front side, shut to a player's unit there
DOOR_EVERY = 0.5                # seconds between two reads of the doors
DOOR_NEAR = 6.0                 # those this near the unit are kept
DOOR_RADIUS_LEAST = 0.0001      # a kind of door with a smaller radius has none of its own
DOOR_ROWS, DOOR_NOTES = 60, 200     # the rows the report keeps of a door, and the doors
STAY_MOST = 300.0               # seconds a "stay" line keeps the unit back from a shut door
# a unit stands before a shut door on its way, so long at most and this near its middle; the door is one that lies this near
# the way, at its height
DOOR_WAIT, DOOR_BESIDE, DOOR_ACROSS, DOOR_HIGH = 25.0, 0.9, 0.8, 1.0
DOOR_MIN_LEG = 0.01             # shorter walks have no reliable direction for deciding which doors lie ahead
DOOR_WAIT_FRACTION = 0.7        # wait within this fraction of the opening radius, capped at DOOR_BESIDE
DOOR_MIN_RADIUS = 0.5           # lower bound on the radius for that calculation
DOOR_LEAVE_AFTER, DOOR_LEAVES = 4.0, 16     # seconds in a box before the pushes out of an open door's reach; how many
DOOR_LEAVE_GAIN = 0.1           # minimum progress toward a waypoint when leaving a door
DOOR_LEAVE_VAIN = 2             # so many pushes in a row without that progress: on to the next waypoint
DOOR_HUNT_AFTER = 20.0          # seconds in a box before a hunt can start if another unit holds a door open
DOOR_HUNT_MOST = 90.0           # seconds before the hunt stops seeking enemies or waiting for activity
                                # A retreat, a walk along a way or a sally can still take the turn.
DOOR_HUNT_STILL = 6.0           # seconds without a step or a wait for a plan before the hunt ends early
UNIT_FLAGS_END = UNIT_DEAD_FLAG[0] + 2  # read through the two-byte word containing the death flag

Thing = collections.namedtuple("Thing", "type index center radius")


def door_state(open_fraction, moving):
    """Classify a door by its motion, using the opening fraction only when stationary."""
    if moving < 0.0:
        return "shutting"
    if moving > 0.0:
        return "opening"
    if moving == 0.0:
        if open_fraction <= 0.0:
            return "shut"
        if open_fraction >= 1.0:
            return "open"
    return "part open"


class Doors:
    """The doors as read, and what the unit does about them."""

    door_hunted = None              # the hunt for one that holds a door open
    finish = frozenset()            # enemy door holders below the usual body strength limit that the unit can still fight

    def fresh(self):
        self.doors_at, self.doors_near = None, {}   # when the doors were last read, and those near then
        self.door_states, self.door_places = {}, {}     # every door's newest state and its middle, by its object's index
        self.script_only = {}                       # and whether it opens for nobody that comes near
        self.door_kinds, self.doors = {}, {}        # what its definition says; its note for the report
        self.leaves = {}                            # a wait: the way on into its box, out of an open door's reach
        Doors.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.shut_out = {}                          # a volume: the shut door that the way to it was left at
        self.turned = set()                         # (a wait dropped, the alternative that prompted it), each pair once
        self.door_kept = None                       # the shut door on the way: when it was first and last ahead

    # ---- what is read

    def door_kind(self, index, handle):
        """Return the definition handle, machine type, radius and automatic closing delay in seconds.
        Return None if the read fails. Reuse the definition for this object index until its handle changes."""
        kind = self.door_kinds.get(index)
        if kind is None or kind["handle"] != handle:
            at = self.watcher.record("!", handle)
            raw = [self.watcher.read_at(at + offset, struct.calcsize(form)) if at else None
                   for _, offset, form in MACHINE_DEFINITION]
            if None in raw:
                return None
            kind = self.door_kinds[index] = {"handle": handle}
            kind.update((name, struct.unpack(form, r)[0]) for (name, _, form), r in zip(MACHINE_DEFINITION, raw))
        return kind

    def read_doors(self, second):
        """The level's doors read again, when it is time."""
        w, u = self.program(), None if self.vital is None else self.vital.get("center")
        if None in (w, u) or self.doors_at is not None and second - self.doors_at < DOOR_EVERY:
            return
        self.doors_at, self.doors_near = second, {}
        for index, _, obj in w.objects((OBJECT_MACHINE,)):
            raw = w.read_at(obj, MACHINE_SIZE)
            kind = self.door_kind(index, struct.unpack_from("<i", raw, MACHINE_AT["definition"])[0]) if raw else None
            if kind is None or kind["type"] != MACHINE_DOOR:
                continue
            door, forward = self.door_from(index, kind, raw, u, second)
            self.door_states[index], self.door_places[index] = door["state"], door["center"]
            self.script_only[index] = bool(door["flags"] & DOOR_NOT_ITSELF)
            near = door["away"] <= DOOR_NEAR and abs(u[2] - door["center"][2]) <= DOOR_NEAR
            if near:
                self.doors_near[index] = door
            self.note_door(door, kind, forward, near, u, second)

    def door_from(self, index, kind, raw, u, second):
        """Returns what the rules ask of a door, as a dictionary, and the door's forward vector. RAW is the door's record.
        The radius within which it opens is that of its KIND, or the record's where the kind has none. "away" is how far
        its center is from the unit's place U on the ground. "front" uses the door's center and forward vector.
        The game can use a one-sided marker instead. "others" counts other units with body strength left whose
        centers are within the radius. (door_holders counts otherwise:
        what holds a door open may have no body strength.)"""
        center, forward = (struct.unpack_from("<3f", raw, MACHINE_AT[k]) for k in ("center", "forward"))
        radius = kind["radius"] if kind["radius"] >= DOOR_RADIUS_LEAST else struct.unpack_from("<f", raw, MACHINE_AT["radius"])[0]
        open_fraction, moving = struct.unpack_from("<2f", raw, MACHINE_AT["open"])
        state = door_state(open_fraction, moving)
        return {"index": index, "second": second, "center": list(center), "away": flat(u, center), "radius": radius,
                "open": open_fraction, "state": state, "flags": struct.unpack_from("<I", raw, MACHINE_AT["flags"])[0],
                "front": sum((a - b) * f for a, b, f in zip(u, center, forward)) > 0.0,
                "others": sum(1 for o in self.others if o["body"] > 0.0 and math.dist(o["at"], center) <= radius)}, forward

    def note_door(self, door, kind, forward, near, u, second):
        """The report's note of a door, with a row when one that is near has changed."""
        key = (door["index"], kind["handle"])
        if key not in self.doors:
            if len(self.doors) >= DOOR_NOTES:
                return
            self.doors[key] = {"object": door["index"], "place": self.frame_place(door["center"]),
                               "radius": round(door["radius"], 2), "flags": door["flags"], "faces": self.frame_turn(forward),
                               "seconds open": round(kind["seconds"], 1), "rows": []}
        rows = self.doors[key]["rows"]
        if near and len(rows) < DOOR_ROWS and (not rows or rows[-1][1] != door["state"]):
            rows.append([round(second, 1), door["state"], round(door["open"], 2), round(door["away"], 2),
                         "front" if door["front"] else "back", door["others"], self.frame_place(u)])

    def things_on(self, u, goal):
        """The loose objects on the leg from the unit at U to GOAL: [Thing], the nearest first."""
        w, got = self.program(), []
        if w is None:
            return got
        for index, kind, obj in w.objects(OBJECT_THINGS):
            raw = w.read_at(obj, THING_SIZE)
            if raw is None:
                continue
            center = list(struct.unpack_from("<3f", raw, MACHINE_AT["center"]))
            radius, = struct.unpack_from("<f", raw, MACHINE_AT["radius"])
            if THING_LEAST <= radius <= THING_MOST and abs(center[2] - u[2]) <= radius + THING_HEIGHT_MARGIN and \
                    off_leg(center, u, goal) <= radius + THING_ROUND and flat(center, u) > THING_MIN_DISTANCE:
                got.append(Thing(kind, index, center, radius))
        return sorted(got, key=lambda thing: flat(thing.center, u) - thing.radius)

    def stands_there(self, u, goal):
        """What stands between the unit at U and GOAL, in words: the units first, then the things."""
        got = ["%s %.2f away, %+.2f high, body %.2f, shield %.2f" % (
            ("a vehicle" if o["kind"] == OBJECT_VEHICLE else "one of its own" if o["peace"] else "an enemy") +
            (" that rides" if o.get("rides") else ""), o["distance"], o["height"], o["body"], o["shield"])
            for o in self.others if o["distance"] <= STANDS_NEAR and abs(o["height"]) <= STANDS_HIGH and
            off_leg(o["at"], u, goal) <= STANDS_ACROSS]
        return "; ".join(got[:3] + ["object %d of type %d" % (idx, kind) for kind, idx, _, _ in self.things_on(u, goal)[:3]])

    # ---- the shut doors on a way

    def is_shut(self, index):
        """Return True for a closed door or one moving shut at the last reading."""
        return self.door_states.get(index) in ("shut", "shutting")

    @staticmethod
    def lies_on(center, places):
        """Whether a door with its middle at CENTER lies across the way over PLACES."""
        return any(abs(center[2] - a[2]) <= DOOR_HIGH and off_leg(center, a, b) <= DOOR_ACROSS
                   for a, b in zip(places, places[1:]))

    def door_ahead(self, u, goal):
        """The nearest shut door across the straight walk from U to GOAL, or None."""
        dx, dy = goal[0] - u[0], goal[1] - u[1]
        n, got = math.hypot(dx, dy), []
        for d in self.doors_near.values():
            if n < DOOR_MIN_LEG or not self.is_shut(d["index"]) or abs(d["center"][2] - u[2]) > DOOR_HIGH:
                continue
            t = ((d["center"][0] - u[0]) * dx + (d["center"][1] - u[1]) * dy) / n
            if 0.0 < t <= n + DOOR_ACROSS and off_leg(d["center"], u, goal) <= DOOR_ACROSS:
                got.append((t, d["index"]))
        _, nearest = min(got) if got else (None, None)
        return None if nearest is None else self.doors_near[nearest]

    def door_opened(self, tests, second, r):
        """Return a wait from TESTS to try again, or None.
        Retry a volume whose route the unit left at a shut door that is now open or opening."""
        for vol, index in list(self.shut_out.items()):
            if self.door_states.get(index) not in ("open", "opening"):
                continue
            del self.shut_out[vol]
            wait = next(((script, v) for script, v in tests or [] if v == vol and (script, v) not in self.passed), None)
            if wait is not None:
                self.left.discard(wait)
                self._row(second, "the door (object %d) the way to volume %d was left at is %s: gone for again" % (
                    index, vol, self.door_states[index]), r)
                return wait
        return None

    def turn_to_way(self, tests, second, r):
        """Drop a wait chosen without a nearby way when another wait has a nearby way now.
        The other script may only have been asleep when the wait was chosen. Each ordered pair can prompt one drop."""
        if self.target is None or not self.trip.get("no way near") or self.state not in ("scene", "walk") or \
                self.retreat is not None or self.current_way is not None and "through" in self.current_way or \
                self.hold is not None and self.hold["to"] is None:
            return
        wait = next((w for w in self.waits_by_way(tests, second, r)
                     if w != self.target and (self.target, w) not in self.turned), None)
        if wait is None:
            return
        self.turned.add((self.target, wait))
        self.trip["dropped"] = round(second, 1)
        self._row(second, "script %d's wait for volume %d is dropped: script %d waits for volume %d, whose way is near the "
                          "unit" % (self.target + wait), r)
        self.end_way("another wait's way is near", second, r)
        self.end_search("another wait's way is near", second)
        self.drop_wait()

    def stay_step(self, view, pad, now, second, r):
        """Whether the unit stays back at the place of the way file's "stay" line, while a door further along the way is
        shut: a group may come out of it. It fights what comes, but goes after none."""
        k, u = self.current_way, r["unit center"]
        places = k["places"]
        rule = self.rules("stays").get(k["volume"])
        if rule is None or k.get("planned") or k.get("stayed"):
            return False
        if k.get("stay at") is None:
            place = frame_to_world(self.frame, rule)
            # (a way that goes past it twice, to a switch and back: the last time)
            k["stay at"] = min(range(len(places)), key=lambda j: (round(math.dist(places[j], place), 1), -j))
        at, since = k["stay at"], k.get("staying")
        if k["at"] <= at:
            return False
        shut = [i for i, center in self.door_places.items() if self.is_shut(i) and self.lies_on(center, places[at:])]
        if not shut or since is not None and second - since > STAY_MOST:
            if since is not None:
                k["note"]["stayed"][-1][1] = round(second, 1)
                self._row(second, "on from place %d of the way: %s" % (
                    at + 1, "no shut door lies across it" if not shut else "stood %g s" % STAY_MOST), r)
                self.end_hunt("the way goes on", second)
                k["stayed"] = bool(shut)
                k["staying"], k["at"], k["fails"], k["stuck"] = None, at + 1, 0, 0
            return False
        if since is None:
            k["staying"] = second
            k["note"].setdefault("stayed", []).append([round(second, 1), None])
            self._row(second, "a shut door (object %d) lies across the way: the unit stays at place %d of it" % (
                shut[0], at + 1), r)
        k["fails"] = k["stuck"] = 0
        if self.hunt is None:
            # (while a hunt is on, enemies farther off can begin a fight: Fight.one_near())
            self.begin_hunt(second, places[at])
        if flat(u, places[at]) > 2.0 * WAY_AT:
            k["at"] = at
            return False
        self.turn_view(view, pad, now, second, r, self.door_places[shut[0]], "staying back", "the shut door")
        return True

    def door_wait(self, u, goal, second, r):
        """Whether the unit is to stand on its way, beside a shut door across it. During the wait period, reset fails
        and stuck. Pushes still count toward the limit for the current place."""
        k, d = self.current_way, self.door_ahead(u, goal)
        k.pop("door wait", None)
        if d is None:
            return False
        waits = k.setdefault("doors", {})
        if d["index"] not in waits:
            waits[d["index"]] = second
            self._row(second, "a shut door (object %d) %.2f ahead on the way, the unit at its %s, %d others in its radius of "
                              "%.2f" % (d["index"], d["away"], "front" if d["front"] else "back", d["others"], d["radius"]), r)
            k["note"].setdefault("doors", []).append([d["index"], round(second, 1), None])
        since = waits[d["index"]]
        if second - since > DOOR_WAIT:
            return False
        k["fails"] = k["stuck"] = 0
        k["note"]["doors"][-1][2] = round(second - since, 1)
        kept = self.door_kept
        if kept is None or kept["index"] != d["index"] or second - kept["last"] > DOOR_KEPT_MOST:
            kept = {"index": d["index"], "from": second}
        self.door_kept = dict(kept, last=second, others=d["others"])
        if d["away"] > min(DOOR_BESIDE, DOOR_WAIT_FRACTION * max(d["radius"], DOOR_MIN_RADIUS)):
            return False
        k["door wait"] = True
        return True

    def script_only_doors(self, places, u):
        """Return the indices of shut doors ahead that do not open when a unit approaches.
        PLACES uses the way file's coordinates. Start at the point nearest U within WAY_HIGH of
        its height, or at the first point if none qualify. One way may start at the end of another."""
        world = [frame_to_world(self.frame, q) for q in places] if self.frame is not None else [list(q) for q in places]
        level = [k for k, q in enumerate(world) if abs(u[2] - q[2]) <= WAY_HIGH]
        world = world[min(level, key=lambda k: flat(u, world[k])) if level else 0:]
        return [i for i, center in self.door_places.items()
                if self.script_only.get(i) and self.is_shut(i) and self.lies_on(center, world)]

    def open_way(self, vol, second, r):
        """Swap the file's way to volume VOL for another when a shut door on it does not open by itself.
        Take the first of the file's "or" ways with no such door. Return True if the way was changed.
        A level may let one of two doors open by itself, by chance."""
        u, others = r["unit center"], self.rules("ors").get(vol)
        shut = self.script_only_doors(self.ways["ways"][vol], u) if others and self.ways["ways"].get(vol) else None
        free = next((k for k, way in enumerate(others) if not self.script_only_doors(way, u)), None) if shut else None
        if free is None:
            return False
        self.swap_way(vol, free)
        self._row(second, "a door on the way to volume %d (object %d) does not open by itself: another of the file's ways, "
                          "with none like it" % (vol, shut[0]), r)
        return True

    # ---- the doors held open

    def door_holders(self, door):
        """The units that may keep DOOR open, but for the player's: every one whose own sphere meets the door's and that
        is not marked dead. [{index, kind, body, peace, from door}], the nearest first."""
        w, got, mine = self.watcher, [], self.watch_value(PLAYER_UNIT_HANDLE)
        own_team = (self.vital or {}).get("team")
        # Door holders include units with no body strength, which read_others can skip.
        peace = peace_mask(self.watch_value, own_team)
        for index, kind, obj in w.objects():
            raw = w.read_at(obj, UNIT_FLAGS_END)
            if raw is None or mine is not None and index == mine & 0xffff:
                continue
            x, y, z, radius = struct.unpack_from("<4f", raw, UNIT_CENTER)
            away = math.dist((x, y, z), door["center"])
            if away > door["radius"] + max(0.0, radius) or unit_flag(raw, UNIT_DEAD_FLAG):
                continue
            other_team = read_team(w, obj)
            _, _, body, _ = VITALITY.unpack_from(raw, OBJECT_VITALITY)
            got.append({"index": index, "kind": kind, "body": body,
                        "from door": away, "peace": at_peace(own_team, other_team, peace)})
        return sorted(got, key=lambda o: o["from door"])

    def leave_door(self, view, pad, now, second, r):
        """Move farther into the trigger volume to let a door close while the script still waits.
        Return True if the unit takes a step or skips a place after two consecutive pushes
        each bring it less than 0.1 closer. Return False if this action leaves the turn to the caller."""
        u, went = r["unit center"], self.leaves.setdefault(self.target, {"pushes": 0, "by": None, "at": 0, "last": None})
        if self.inside_since is None or r["second"] - self.inside_since < DOOR_LEAVE_AFTER or went["pushes"] >= DOOR_LEAVES:
            return False
        doors = [x for x in self.doors_near.values() if x["open"] > 0.0]
        me = self.watcher.object_address(self.watch_value(PLAYER_UNIT_HANDLE) or 0) if doors else None
        raw = self.watcher.read_at(me + MACHINE_AT["radius"], 4) if me else None
        if raw is None:
            return False
        own_radius, = struct.unpack("<f", raw)

        def holds(p):
            return any(math.dist(p, x["center"]) <= x["radius"] + own_radius for x in doors)
        if not holds(u):
            return False
        if went["by"] is None:
            went["by"] = self.way_into_box(u, holds)
        while went["at"] < len(went["by"]) and flat(u, went["by"][went["at"]]) <= WAY_AT:
            went["at"], went["last"] = went["at"] + 1, None
        if went["at"] >= len(went["by"]):
            return False
        goal = went["by"][went["at"]]
        left, (last, vain) = flat(u, goal), went["last"] or (math.inf, 0)
        vain = vain + 1 if left > last - DOOR_LEAVE_GAIN else 0
        went["last"] = (left, vain)
        if vain >= DOOR_LEAVE_VAIN:
            went["at"], went["last"] = went["at"] + 1, None
            return True
        went["pushes"] += 1
        self.walk_to(view, pad, now, second, r, goal,
                     "the level: on into volume %d, {left}, out of the reach of the open door the unit holds ({reads})" %
                     self.index, least=2)
        return True

    def way_into_box(self, u, holds):
        """The last places of the way file's way, from the nearest on, to the first in the box where the unit HOLDS no door.
        The box's middle is tried last; [] if none will do."""
        places = [[q[0], q[1], u[2]] for q in self.way_places(self.index)] \
            if self.ways and not self.ways_off and self.frame is not None else []
        if places:
            places = places[min(range(len(places)), key=lambda k: flat(u, places[k])):]
        places.append([self.center[0], self.center[1], u[2]])
        parts = box_parts(self.box)
        end = next((k for k, p in enumerate(places) if volume_inside(p, *parts)[0] and not holds(p)), None)
        return places[:end + 1] if end is not None else []

    def door_hunt(self, view, pad, now, second, r):
        """Return True while a hunt by an open door takes the player's turn.
        The hunt starts if another unit holds a nearby door open during a long wait in the box.
        Once it starts, the hunt uses time and recent activity to decide when to stop.
        The player may leave the box for the hunt and returns to it afterward."""
        if self.door_hunted is not None and self.door_hunted["target"] != self.target:
            self.door_hunted, self.finish = None, set()
        if self.door_hunted is None and not self.begin_door_hunt(second, r):
            return False
        d = self.door_hunted
        if self.retreat_step(view, pad, now, second, r) or \
                self.current_way is not None and "through" not in self.current_way and \
                self.follow_way(view, pad, now, second, r) or \
                self.sally_step(view, pad, now, second, r) or \
                second - d["from"] < DOOR_HUNT_MOST and self.hunt is not None and self.hunt_step(view, pad, now, second, r):
            d["moved"] = second
            return True
        if second - d["moved"] < DOOR_HUNT_STILL and second - d["from"] < DOOR_HUNT_MOST:
            return True
        self.end_hunt("nobody left by the door", second)
        self.finish = set()
        self.door_hunted, self.inside_since = None, r["second"]     # (the next one only after as long a stand)
        self._row(second, "the hunt by the open door ends after %.0f s" % (second - d["from"]), r)
        return False

    def begin_door_hunt(self, second, r):
        """Whether the hunt begins after a long wait in the box, with somebody now holding a nearby door open. An enemy
        with next to nothing left of its body may only seem dead, and is fought all the same."""
        if not self.fight_on or self.inside_since is None or r["second"] - self.inside_since < DOOR_HUNT_AFTER:
            return False
        held = [(x, self.door_holders(x)) for x in self.doors_near.values() if x["open"] > 0.0]
        door, who = next(((x, who) for x, who in held if who), (None, None))
        if door is None:
            return False
        self.door_hunted = {"target": self.target, "from": second, "moved": second}
        foes = [o for o in who if not o["peace"] and o["kind"] == OBJECT_BIPED]
        self.finish = set(o["index"] for o in foes if o["body"] < LEVEL_FIGHT_LEAST)
        self.begin_hunt(second - LEVEL_HUNT_AFTER, r["unit center"])
        self._row(second, "%.0f s in volume %d's box and the wait goes on, a door (object %d) %.2f away held open by %s%s" % (
            r["second"] - self.inside_since, self.index, door["index"], door["away"], ", ".join(
                "object %d (kind %d, %s, %.2f of its body left, %.2f from the door)" % (
                    o["index"], o["kind"], "a friend" if o["peace"] else "an enemy", o["body"], o["from door"])
                for o in who[:4]), ": gone for" if foes else ""), r)
        return True
