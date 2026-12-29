"""Move the unit back to let its shield recharge, then resume the walk.

Start with retreat_step(). The unit follows its own track back or takes a "cover" route from the
way file to a place out of sight. It waits there for its shield to fill. It avoids retreating near
the center of the target volume or from a nearby enemy in sight who would only follow.

end_retreat() rejoins the current route. If the unit takes cover while waiting without a route,
sally_step() can lead it back out."""

import math

from winplay.geometry import angle_change, angles, bearing, flat, frame_to_world, world_to_frame
from winplay.player.common import (
    LEVEL_FIGHT_AIM, LEVEL_FIGHT_RANGE, LEVEL_HUNT_AFTER, LEVEL_HUNT_MOVED, LEVEL_RETREAT_MOST, LEVEL_SEARCH_READS,
    LEVEL_SHIELD_FULL, LEVEL_SHIELD_LOW, LEVEL_THROW_FAR, LEVEL_TRACK_GAP, LEVEL_VITALS_EVERY)
from winplay.player.way_walk import places_at_height, rejoin_way, way_marks

TRACK_LOOP = 0.7                # two places of the track this near are one: what lies between is a loop, and is left out
LEVEL_RETREAT_MIN = 4.0         # without a cover line it goes back so far at least,
RETREAT_WAY = 8.0               # and with a shorter track so far by the way's own places
RETREAT_BODY = 0.2              # at the stand, this much body loss since the leg began prompts a search farther back
                                # if more track remains
LEVEL_RETREAT_FILL = 9.0        # a shield that has not risen for this long also prompts a search farther back
SHIELD_RISE = 0.005             # a larger increase between readings restarts the wait for the shield
RETREAT_NEAR = 2.5              # no retreat this near the middle of the box gone for
RETREAT_AT = 0.5                # a place of it is reached this near
RETREATS_KEPT = 80              # those the report keeps
COVER_AT = 0.8                  # this near the last place of a cover the unit skips the earlier places
COVER_HIGH = 1.5                # a cover with no heights of its own holds a unit this far from its first place's
RETREAT_PUSHES = 2              # so many more pushes than its distance takes, or that brought it no nearer: a place is passed over
SALLY_AT = 0.5                  # a place of the way out again is reached this near
FRESH = 2.5 * LEVEL_VITALS_EVERY    # a read of the unit no older than this says how its shield is


class Retreat:
    """The way back, and the stand at its end."""

    def fresh(self):
        self.retreat_on = True              # (the checks also play without the rule)
        self.retreat, self.retreats = None, []  # the one that is on; each one's note
        self.no_back = None                 # when one last found no place to go back to
        self.retreat_quiet = None           # no new one before this run second
        Retreat.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.sally = None                   # the way out again from a place out of sight

    def cover_near(self, u):
        """The way file's cover line whose box holds the unit at U, or None."""
        if self.frame is None:
            return None
        covers = self.rules("covers")
        if not covers:
            return None
        q = world_to_frame(self.frame, u)
        for c in covers:
            x0, x1, y0, y1, *heights = c["box"]
            z = c["places"][0][2]
            low, high = heights or (z - COVER_HIGH, z + COVER_HIGH)
            if x0 <= q[0] <= x1 and y0 <= q[1] <= y1 and low <= q[2] <= high:
                return c
        return None

    def retreat_wanted(self, second, u):
        """Whether the unit is to go back now: its shield is low by a fresh read, and no rule below keeps it here.
        A unit on a run goes on, unless it is in the box of a cover line or the walk allows it the one retreat before
        the run ("gives way")."""
        v = self.vital
        if self.running() and self.cover_near(u) is None and not self.current_way.get("gives way") or v is None or \
                v["max shield"] <= 0.0 or v["shield"] >= LEVEL_SHIELD_LOW or second - v["second"] > FRESH:
            return False
        if self.center is not None and flat(u, self.center) <= RETREAT_NEAR:
            if self.target is None:
                self.no_back = second
            return False
        return (self.retreat_quiet is None or second >= self.retreat_quiet) and not (self.fight_on and any(
            o["distance"] <= self.close_most(u) and self.in_sight(o) for o in self.enemies()))

    def retreat_step(self, view, pad, now, second, r):
        """Whether a retreat has the unit, which it then moves or lets stand."""
        u = r.get("unit center")
        if not self.retreat_on or u is None:
            return False
        if self.retreat is None:
            if not self.retreat_wanted(second, u):
                return False
            if not self.begin_retreat(second, r, len(self.track) - 1):
                self.no_back = second
                return False
        rt, v = self.retreat, self.vital
        if rt["stand"] is not None:
            return self.stand_back(second, r)
        if v is not None and v["shield"] >= LEVEL_SHIELD_FULL and rt["note"]["pushes"] and second - v["second"] <= FRESH and \
                not any(o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.enemies()):
            self.end_retreat("the shield is full again (%.2f), on the way back" % v["shield"], second, r, full=True)
            return False
        places = rt["places"]
        while rt["at"] < len(places) and flat(u, places[rt["at"]]) <= RETREAT_AT:
            rt["walked"].append(places[rt["at"]])
            rt["at"], rt["tries"] = rt["at"] + 1, 0
        if rt["at"] < len(places) and rt["tries"] >= self.pushes_most(rt, flat(u, places[rt["at"]])):
            rt["at"], rt["tries"] = rt["at"] + 1, 0
            rt["note"]["passed over"] += 1
        if rt["at"] >= len(places):
            rt["stand"] = second
            rt["note"]["stood at"] = self.frame_place(u)
            self._row(second, "the retreat: back %.1f along the track; standing until the shield is full" %
                      rt["note"]["back"], r)
            return True
        rt["tries"] += 1
        rt["note"]["pushes"] += 1
        self.walk_to(view, pad, now, second, r, places[rt["at"]],
                     "the level: the retreat, place %d of %d back along the track ({reads}, {left} to it)" % (
                         rt["at"] + 1, len(places)), least=2, off_way=True, hold=self.fire_back(r))
        return True

    def pushes_most(self, walk, left):
        """Return the push limit for the current waypoint on the retreat or the walk back out.
        Use the initial distance LEFT to set the limit. After RETREAT_PUSHES consecutive pushes
        with too little progress, return the number already made so the caller skips this waypoint."""
        if walk["tries"] == 0:
            walk["most"], walk["held"], walk["left"] = RETREAT_PUSHES + int(left / (LEVEL_SEARCH_READS * self.pace())), 0, left
        elif walk["tries"] != walk.get("told"):
            walk["held"], walk["left"] = walk["held"] + 1 if left > walk["left"] - LEVEL_HUNT_MOVED else 0, left
        walk["told"] = walk["tries"]
        return walk["tries"] if walk["held"] >= RETREAT_PUSHES else walk["most"]

    def sally_step(self, view, pad, now, second, r):
        """One push of the way out from a place out of sight, in a stand; False once it is walked."""
        s, u = self.sally, r.get("unit center")
        if s is None or u is None:
            return False
        while s["at"] < len(s["places"]) and (
                s["tries"] >= self.pushes_most(s, flat(u, s["places"][s["at"]])) or
                flat(u, s["places"][s["at"]]) <= SALLY_AT):
            s["at"], s["tries"] = s["at"] + 1, 0
        if s["at"] >= len(s["places"]):
            self.sally = None
            if self.hunt is not None:
                self.hunt["since"] = min(self.hunt["since"], second - LEVEL_HUNT_AFTER)
            return False
        s["tries"] += 1
        self.walk_to(view, pad, now, second, r, s["places"][s["at"]],
                     "the level: out from the place out of sight, place %d of %d ({reads}, {left} to it)" % (
                         s["at"] + 1, len(s["places"])), least=2, off_way=True)
        return True

    def fire_back(self, r):
        """Whether the trigger is held on the way: the view stays on the enemies, so one it is on is fired at."""
        hand, yaw = self.in_hand(), angles(r["direction"])[1]
        return self.fight_on and hand is not None and hand["loaded"] > 0 and not self.pulls(hand) and any(
            o["distance"] <= LEVEL_THROW_FAR and abs(angle_change(yaw, bearing(r["point"], o["at"]))) <= LEVEL_FIGHT_AIM and
            not self.ally_between(r["point"], o) for o in self.enemies())

    def stand_back(self, second, r):
        """The stand at the end of the way back: whether it goes on, here or further back."""
        rt, v = self.retreat, self.vital
        stood = second - rt["stand"]
        if v is None:
            why = "stood %.0f s (the shield -)" % stood if stood >= LEVEL_RETREAT_MOST else None
        else:
            if "shown" in rt and v["shield"] > rt["shown"] + SHIELD_RISE:
                rt["rose"] = second
            rt["shown"], why = v["shield"], None
            if v["shield"] >= LEVEL_SHIELD_FULL:
                self.end_retreat("the shield is full again (%.2f)" % v["shield"], second, r, full=True)
                return False
            if stood >= LEVEL_RETREAT_MOST:
                why = "stood %.0f s (the shield %.2f)" % (stood, v["shield"])
            elif v["body"] <= rt["body"] - RETREAT_BODY and rt["from"] > 0:
                self._row(second, "the body fell to %.2f while standing: further back" % v["body"], r)
                why = self.further_back(second, r, rt["from"] - 1)
            elif second - max(rt["stand"], rt.get("rose", rt["stand"])) >= LEVEL_RETREAT_FILL:
                self._row(second, "the shield has not risen for %.0f s while standing (%.2f): further back" % (
                    LEVEL_RETREAT_FILL, v["shield"]), r)
                why = self.further_back(second, r, rt["from"] - 1 if rt["cover"] is None else len(self.track) - 1)
        if why is not None:
            self.end_retreat(why, second, r)
        return why is None

    def further_back(self, second, r, last):
        """The retreat goes on along the track from its place LAST; why not, where there is no such place."""
        note = self.retreat["note"]
        note["further"] = note.get("further", 0) + 1
        return None if self.begin_retreat(second, r, last, note) else "no place further back"

    def track_back(self, last):
        """The numbers of the track's places from LAST back, without its loops."""
        k = last
        while k >= 0:
            p = self.track[k]["at"]
            k = next((j for j in range(k) if flat(self.track[j]["at"], p) <= TRACK_LOOP and
                      abs(self.track[j]["at"][2] - p[2]) <= TRACK_LOOP), k)
            yield k
            k -= 1

    def way_back(self, u):
        """Return (places, length) for a retreat along the current route. Start at the nearest earlier waypoint
        and work back until the path reaches RETREAT_WAY or runs out of waypoints."""
        path, length, before, k = [], 0.0, u, self.current_way
        been = k["places"][:k["at"]] if k is not None else []
        near = min(range(len(been)), key=lambda j: math.dist(been[j], u)) if been else -1
        for q in reversed(been[:near + 1]):
            if length >= RETREAT_WAY:
                break
            length, before = length + flat(before, q), q
            path.append(q)
        return path, length

    def back_path(self, u, last, cover):
        """Where a retreat from the track's place LAST would lead: (places, length, track index or zero), or None
        with no cover and nothing LEVEL_RETREAT_MIN or more back. COVER: the way file's cover line, or None."""
        if cover is not None:
            path = [frame_to_world(self.frame, q) for q in cover["places"]]
            path = path[-1:] if flat(u, path[-1]) <= COVER_AT else path
            return path, sum(flat(p, q) for p, q in zip([u] + path, path)), 0
        path, length, before = [], 0.0, u
        for k in self.track_back(min(last, len(self.track) - 1)):
            place = self.track[k]["at"]
            length, before = length + flat(before, place), place
            path.append(place)
            if length >= LEVEL_RETREAT_MIN and self.track[k]["full"]:
                return path, length, k
        if not path or length < LEVEL_RETREAT_MIN:
            path, length = self.way_back(u)         # (the track begins again after a wide gap or a fall)
        return (path, length, 0) if path and length >= LEVEL_RETREAT_MIN else None

    def begin_retreat(self, second, r, last, note=None):
        """Start a retreat or extend one farther back. Return False if there is nowhere to go.
        A new retreat uses a nearby cover route if available. Otherwise the search starts at
        track index LAST. Pass the existing NOTE to extend a retreat without trying cover again."""
        u, v = r["unit center"], self.vital or {}
        cover = self.cover_near(u) if note is None else None
        got = self.back_path(u, last, cover)
        if got is None:
            return False
        path, length, end = got
        if note is None:
            note = {"run second": round(second, 1), "shield": v.get("shield"), "body": v.get("body"),
                    "place": self.frame_place(u), "others within": v.get("others within"),
                    "nearest": (v.get("nearest") or [None])[0], "back": 0.0, "places": 0, "pushes": 0,
                    "passed over": 0, "stood at": None, "ended": None, "to": None,
                    "answering": None if self.target is None else list(self.target)}
            if len(self.retreats) < RETREATS_KEPT:
                self.retreats.append(note)
        note["back"] = round(note["back"] + length, 1)
        note["places"] += len(path)
        if cover is not None:
            note["cover"] = cover["volume"]
        #   places, at, tries           the places back, the index of the one gone to, and the pushes toward it
        #   from                        the ending track index, or zero for cover or a route along the kept way
        #   walked                      the places it has gone by, for the way forward again
        #   stand, body                 since when it stands at the end, and the body left as it began
        #   shown, rose                 the shield at the last read of the stand, and when it last rose
        #   cover, note                 the volume of the cover line it goes by, None along the track; its note in the report
        #   most, held, left, told      kept by pushes_most() for the place gone to: the pushes allowed, those in a row that
        #                               gained too little, and the distance left and the pushes made at its last look
        self.retreat = {"places": path, "at": 0, "tries": 0, "stand": None, "from": end, "body": v.get("body", 1.0),
                        "note": note, "walked": self.retreat["walked"] if self.retreat is not None else [],
                        "cover": None if cover is None else cover["volume"]}
        self.sally = None
        self._row(second, "the shield is %.2f (body %.2f): the retreat goes back %.1f %s (%d places)%s" % (
            v.get("shield") or 0.0, v.get("body") or 0.0, length, "along the track" if cover is None else
            "to the place out of sight", len(path),
            "" if not v.get("nearest") else "; the nearest unit of another team %.1f away" % v["nearest"][0][0]), r)
        return True

    def end_retreat_note(self, why, second):
        """The retreat that is on is over; it is returned."""
        rt, self.retreat = self.retreat, None
        if rt is not None:
            rt["note"]["ended"], rt["note"]["to"] = why, round(second, 1)
        return rt

    def end_retreat(self, why, second, r, *, full=False):
        """The retreat is over, and the walk goes on. One that did not bring the shield back is not begun again at once."""
        rt = self.end_retreat_note(why, second)
        if rt is None:
            return
        self._row(second, "the retreat ends: %s; the walk goes on" % why, r)
        self.retreat_quiet = None if full else second + LEVEL_RETREAT_MOST
        self.blocked, self.no_gain = 0, 0
        self.goal_best, self.goal_best_at = None, second
        k = self.current_way
        if k is None:
            if rt["cover"] is not None and self.target is None and len(rt["places"]) > 1:
                self.sally = {"places": [list(q) for q in reversed(rt["places"][:-1])], "at": 0, "tries": 0}
        elif len(rt["walked"]) > 1 and (
                k["at"] >= len(k["places"]) or flat(rt["walked"][0], k["places"][k["at"]]) <= LEVEL_TRACK_GAP):
            self.forward_again(k, [list(q) for q in reversed(rt["walked"][:-1])])
        elif r is not None and r.get("unit center") is not None:
            self.join_nearest(k, r["unit center"])

    @staticmethod
    def forward_again(k, places):
        """Retrace the retreat before continuing along K. The nearest waypoint may be behind a wall.
        Keep the walked part of K and insert ordinary walking steps at its current index.
        A weapon fetch instead rebuilds the remaining route with the return trip starting at index zero."""
        at = k["at"]
        for name, new in (("places", places), ("runs", [False] * len(places)), ("hows", ["walk"] * len(places))):
            if k.get(name) is not None:
                k[name] = k[name][:at] + new + k[name][at:]
        k.update(way_marks(k, at, at + len(places), keep_before=True))
        # Clear the interrupted walk's push and landing checks before starting the way back.
        for name in ("chain", "leapt", "lit", "tried at"):
            k.pop(name, None)
        k["fails"], k["backs"] = 0, 0
        k["note"]["places"] = len(k["places"])
        k["note"]["again after a retreat"] = k["note"].get("again after a retreat", 0) + len(places)

    @staticmethod
    def join_nearest(k, u):
        """Rejoin route K at the point nearest U in horizontal distance among points within WAY_HIGH in height.
        Leave the route unchanged if no such point is within WAY_JOIN."""
        # Do not use nearby_places() here. A place that cannot be read has the distance NaN. When it comes first, it stays
        # the nearest and the route is left as it is. nearby_places() would drop it and join another place.
        rejoin_way(k, places_at_height(u, k["places"]))
