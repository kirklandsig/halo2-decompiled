"""port/winplay/player/plans.py: the ways asked of the planner (planner.py), for the wait gone for and for an enemy.

An answer comes some seconds after its question. It is walked as a way of the file is, and asked for again when it fails,
with the places the unit was held at. It is no use to a unit that has left the place it was asked from: that one would cut
across to the way's first place, over whatever lies between."""

from winplay.geometry import flat, frame_to_world
from winplay.player.common import PLAN_HUNTS, PLAN_WAIT, STAND_FAR, STAND_FARTHER
from winplay.player.way_files import way_name

PLAN_LEFT, PLAN_STALES = 1.0, 3     # how far a unit may have gone from there; an answer is dropped so often in a row at most
PLAN_TRIES = 4                  # the ways asked for to one wait's box
PLAN_GAINS = 2.0                # a way that ends short is walked when its end is this much nearer
PLAN_HUNT_SHORT = 4.5           # a way to an enemy may end this far from it, in the fight's reach,
PLAN_HUNT_LONG = 70.0           # and is no longer than this
PLAN_NOTES = 60                 # the plans the report keeps
HELD_TOLD = 40                  # the places that held the unit that a question names


class Plans:
    """The questions to the planner, and what comes of its answers."""

    def fresh(self):
        self.planner = None                         # what plans the ways (planner.WayPlanner), if anything does
        self.plan_via = []                          # the places of the file's way sent with the last question
        self.plan_stale, self.stales = {}, 0        # the questions whose answer came too late; how many in all
        self.plans = []                             # each plan's note
        Plans.anew(self)

    def anew(self):
        """What is kept only until the level is set back."""
        self.planned = None                         # the question not answered yet
        self.plan_tries = {}                        # how often a wait's way, or an enemy's, was asked for

    def stale(self, key, place, r):
        """Whether the unit has left the PLACE its question KEY was asked from. On board of an object, which moves, never."""
        u, n = r.get("unit centre"), self.plan_stale.get(key, 0)
        if u is None or place is None or self.deck is not None or n >= PLAN_STALES or \
                flat(u, place) <= (PLAN_LEFT / 2.0 if self.by_edges() else PLAN_LEFT):
            self.plan_stale.pop(key, None)
            return False
        self.plan_stale[key] = n + 1
        self.stales += 1
        return True

    def ask_way(self, u, to, **more):
        """A way asked for from the unit at U to the place TO, clear of all that is known to stand about; the question's
        number, or None."""
        return self.planner.ask(dict(self.carriers_asked(u), **dict({
            "from": list(u), "to": list(to), "blocked": self.plan_held[-HELD_TOLD:],
            "avoid": self.edge_holes() + [list(t) for t in self.things.values()]}, **more)))

    def planned_way(self, way, second, volume=None, run=False, **more):
        """The planner's WAY [(x, y, z, how)] as one to walk, with its note."""
        note = self.keep_note(self.way_note(volume, len(way), second, joined=1, planned=True, **more))
        return {"volume": volume, "places": [list(q[:3]) for q in way], "hows": [q[3] for q in way], "runs": [run] * len(way),
                "at": 0, "fails": 0, "backs": 0, "note": note, "planned": True}

    def ask_plan(self, key, request, second, r):
        """A way asked of the planner for KEY (a wait, or an enemy's index); False when none can be."""
        self.plan_tries[key] = self.plan_tries.get(key, 0) + 1
        number = self.planner.ask(dict(request, **{"from": list(r["unit centre"]), "blocked": self.plan_held[-HELD_TOLD:]},
                                       **(self.carrier_asked(r) if self.deck is not None else {})))
        if number is None:
            return False
        note = {"volume": None if isinstance(key, int) else key[1], "enemy": key if isinstance(key, int) else None,
                "run second": round(second, 1), "try": self.plan_tries[key], "answered": None, "whole": None,
                "places": None, "length": None, "left": None, "seconds": None, "why": None}
        if len(self.plans) < PLAN_NOTES:
            self.plans.append(note)
        self.planned = {"id": number, "key": key, "asked": second, "note": note, "to": request.get("to"),
                        "from": list(r["unit centre"])}
        return True

    def way_worth(self, answer, note, second, r):
        """The way of the planner's ANSWER, or None where it ends too short of its aim, or is too long a way to an enemy."""
        way, volume = answer.get("way"), note["volume"]
        if not way:
            return None
        short = PLAN_HUNT_SHORT if volume is None else flat(r["unit centre"], self.centre) - PLAN_GAINS
        if not answer.get("whole") and answer["left"] > short:
            return None
        farther = STAND_FARTHER if self.nobody(second) >= STAND_FAR else 1.0
        if volume is None and answer["length"] > PLAN_HUNT_LONG * farther:
            note["why"] = "%.0f long" % answer["length"]
            return None
        return way

    def take_plan(self, second, r):
        """The planner's answer to the question asked last: True when it is the way walked now, False when there is none, and
        None while it is waited for."""
        q = self.planned
        a, note = self.planner.answer(q["id"]), q["note"]
        if a is None:
            if second - q["asked"] < PLAN_WAIT and self.planner.problem is None:
                return None
            a = {"why": self.planner.problem or "no answer in %g s" % PLAN_WAIT}
        self.planned = None
        if a.get("way") and self.stale(q["key"], q["from"], r):
            note["why"] = "the unit had left the place it was asked from"
            self.plan_tries[q["key"]] = max(0, self.plan_tries.get(q["key"], 1) - 1)
            return None
        note.update({"answered": round(second, 1), "whole": bool(a.get("whole")), "places": len(a.get("way") or []),
                     "length": a.get("length"), "left": a.get("left"), "seconds": a.get("seconds"), "why": a.get("why"),
                     "way": [self.frame_place(p[:3]) + [p[3]] for p in a.get("way") or []] if self.frame else None})
        way = self.way_worth(a, note, second, r)
        if way is None:
            self.plan_tries[q["key"]] = max(PLAN_TRIES, PLAN_HUNTS)
            place = self.frame_place(q["to"]) if q["to"] is not None and self.frame is not None else None
            self._row(second, "no planned way to %s%s: %s" % (
                way_name(note["volume"]), "" if place is None else " at %.1f %.1f %.1f" % tuple(place),
                note["why"] or "there already"), r)
            return False
        self.walk_plan(way, a, note, second, r)
        return True

    def walk_plan(self, way, a, note, second, r):
        """The WAY of the planner's answer A becomes the one walked. One that leads to a place of the file's way goes on by
        that from there."""
        volume, onto, planned = note["volume"], a.get("via"), len(way)
        joins = onto is not None and volume is not None and onto < len(self.plan_via)
        if joins:
            note["onto the file's way at"] = onto + 1
            way = way + [list(q) + ["walk"] for q in self.plan_via[onto + 1:]]
        run = volume is not None and bool(self.ways) and volume in self.ways["runs"]
        self.kept = self.planned_way(way, second, volume, run)
        if joins:
            self.kept["file from"] = planned
        ends = ", to place %d of the file's way and on by it" % (onto + 1) if joins else \
            "" if a.get("whole") else ", ending %.1f short of it" % a["left"]
        self._row(second, "a planned way to %s: %d places, %.1f long%s (%.1f s to plan)" % (
            way_name(volume), len(way), a["length"], ends, a.get("seconds") or 0.0), r)

    def plan_step(self, second, r):
        """For the wait gone for, with no way walked: whether a planned way is asked for or waited for."""
        if self.planner is None or self.kept is not None or self.search is not None or not self.box:
            return False
        if self.detour is not None and self.detour_step(second, r):
            return True
        if self.planned is not None and self.planned["key"] == self.target:
            return self.take_plan(second, r) is None
        self.planned = None
        if self.plan_tries.get(self.target, 0) >= PLAN_TRIES:
            return False
        b = self.box
        ways = self.ways_here(b.get("volume count"))
        # (where no way leads all the way to the box: one to the furthest place of the file's own way that can be come to)
        self.plan_via = [frame_to_world(self.frame, q) for q in ways["ways"].get(self.index) or ()] \
            if ways and self.frame is not None else []
        return self.ask_plan(self.target, {
            "box": dict((k, b["volume " + k]) for k in ("position", "forward", "up", "extents")),
            "avoid": self.avoided() + list(self.things.values()), "via": self.plan_via}, second, r)
