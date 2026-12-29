"""Request and follow planned ways to trigger volumes and enemies.

The planner answers asynchronously. An answer is thrown away when the unit has moved too far from where
it asked, because joining the first waypoint could then take it across an obstacle. This happens at most
PLAN_STALES times in a row. A new request includes places where earlier walks got stuck."""

from winplay.geometry import flat
from winplay.player.common import PLAN_HUNTS, PLAN_WAIT
from winplay.player.way_files import way_name

PLAN_MOVE_LIMIT = 1.0           # discard the answer if the unit moved farther than this horizontally from the start
PLAN_STALES = 3                 # maximum consecutive discards for the same wait or enemy
PLAN_TRIES = 4                  # request limit per wait
PLAN_GAINS = 2.0                # minimum gain toward the box's center for a partial way
PLAN_HUNT_SHORT = 4.5           # maximum remaining distance to an enemy for a partial way
PLAN_HUNT_LONG = 70.0           # initial length limit for a way to an enemy
PLAN_NOTES = 60                 # the plans the report keeps
HELD_TOLD = 40                  # the places that held the unit that a question names


class Plans:
    """The questions to the planner, and what comes of its answers."""

    def fresh(self):
        self.planner = None                         # what plans the ways (planner.WayPlanner), if anything does
        self.plan_via = None                        # the file route offered with the last question about a wait
        self.plan_stale, self.stales = {}, 0        # consecutive answers discarded per key because the unit moved, and total discards
        self.plans = []                             # each plan's note
        Plans.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.planned = None                         # the question not answered yet
        self.plan_tries = {}                        # the tries counted against a wait or an enemy, including those forfeited

    def stale(self, key, place, r):
        """Checks whether the unit has moved too far from PLACE to use the planner's answer for KEY.
        The tolerance is halved when the way file's "edges" rule applies. The answer counts as current
        while the unit is on board a moving object (deck.py) or after PLAN_STALES consecutive discards for this key."""
        u, n = r.get("unit center"), self.plan_stale.get(key, 0)
        if u is None or place is None or self.deck is not None or n >= PLAN_STALES or \
                flat(u, place) <= (PLAN_MOVE_LIMIT / 2.0 if self.by_edges() else PLAN_MOVE_LIMIT):
            self.plan_stale.pop(key, None)
            return False
        self.plan_stale[key] = n + 1
        self.stales += 1
        return True

    def ask_way(self, u, to, **more):
        """A way asked for from the unit at U to the place TO, giving preference to steps clear of known obstacles.
        The question's number, or None."""
        return self.planner.ask({
            **self.box_carriers_asked(u),
            "from": list(u), "to": list(to), "blocked": self.plan_held[-HELD_TOLD:],
            "avoid": self.edge_holes() + [list(t) for t in self.things.values()],
            **more,
        })

    def planned_way(self, way, second, volume=None, run=False, **more):
        """The planner's WAY [(x, y, z, how)] as one to walk, with its note."""
        note = self.keep_note(self.way_note(volume, len(way), second, joined=1, planned=True, **more))
        return {"volume": volume, "places": [q for *q, _ in way], "hows": [how for *_, how in way], "runs": [run] * len(way),
                "at": 0, "fails": 0, "backs": 0, "note": note, "planned": True}

    def ask_plan(self, key, request, second, r):
        """A way asked of the planner for KEY (a wait, or an enemy's index); False when none can be."""
        self.plan_tries[key] = self.plan_tries.get(key, 0) + 1
        number = self.planner.ask(dict(request, **{"from": list(r["unit center"]), "blocked": self.plan_held[-HELD_TOLD:]},
                                       **(self.deck_surfaces_asked(r) if self.deck is not None else {})))
        if number is None:
            return False
        note = {"volume": None if isinstance(key, int) else key[1], "enemy": key if isinstance(key, int) else None,
                "run second": round(second, 1), "try": self.plan_tries[key], "answered": None, "whole": None,
                "places": None, "length": None, "left": None, "seconds": None, "why": None}
        if len(self.plans) < PLAN_NOTES:
            self.plans.append(note)
        self.planned = {"id": number, "key": key, "asked": second, "note": note, "to": request.get("to"),
                        "from": list(r["unit center"])}
        return True

    def way_worth(self, answer, note, second, r):
        """The way of the planner's ANSWER, or None where it ends too short of its aim, or is too long a way to an enemy."""
        way, volume = answer.get("way"), note["volume"]
        if not way:
            return None
        short = PLAN_HUNT_SHORT if volume is None else flat(r["unit center"], self.center) - PLAN_GAINS
        if not answer.get("whole") and answer["left"] > short:
            return None
        if volume is None and answer["length"] > PLAN_HUNT_LONG * self.hunt_distance_factor(second):
            note["why"] = "%.0f long" % answer["length"]
            return None
        return way

    def plan_reply(self, number, asked, second):
        """Return the planner's answer, None while waiting, or a reason when the wait ends without an answer."""
        answer = self.planner.answer(number)
        if answer is not None:
            return answer
        if second - asked < PLAN_WAIT and self.planner.problem is None:
            return None
        return {"why": self.planner.problem or "no answer in %g s" % PLAN_WAIT}

    def take_plan(self, second, r):
        """Checks the planner's answer to the last request and adopts the way if usable.
        Returns True if a way was adopted, False if none was usable, or None to wait or retry.
        Discarding a stale answer refunds the attempt."""
        q = self.planned
        a = self.plan_reply(q["id"], q["asked"], second)
        if a is None:
            return None
        note = q["note"]
        self.planned = None
        if a.get("way") and self.stale(q["key"], q["from"], r):
            note["why"] = "the unit had left the place it was asked from"
            self.plan_tries[q["key"]] = max(0, self.plan_tries.get(q["key"], 1) - 1)
            return None
        note.update({"answered": round(second, 1), "whole": bool(a.get("whole")), "places": len(a.get("way") or []),
                     "length": a.get("length"), "left": a.get("left"), "seconds": a.get("seconds"), "why": a.get("why"),
                     "way": [self.frame_place(p) + [how] for *p, how in a.get("way") or []] if self.frame else None})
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
        """Start walking WAY. If answer A names a joining point in the file's way, append the places
        after that point and record where the planned part ends."""
        volume, onto = note["volume"], a.get("via")
        joins = onto is not None and volume is not None and self.plan_via is not None and onto < len(self.plan_via["places"])
        run = volume is not None and bool(self.ways) and volume in self.ways["runs"]
        self.current_way = self.planned_way(way, second, volume, run)
        if joins:
            note["onto the file's way at"] = onto + 1
            self.append_file_way(self.plan_via, onto + 1)
        ends = ", to place %d of the file's way and on by it" % (onto + 1) if joins else \
            "" if a.get("whole") else ", ending %.1f short of it" % a["left"]
        self._row(second, "a planned way to %s: %d places, %.1f long%s (%.1f s to plan)" % (
            way_name(volume), len(self.current_way["places"]), a["length"], ends, a.get("seconds") or 0.0), r)

    def plan_step(self, second, r):
        """Requests a way to the current wait or checks for the planner's answer.
        Returns True to end this step. A newly accepted way returns False so the caller can start
        walking it immediately, except for a detour."""
        if self.planner is None or self.current_way is not None or self.search is not None or not self.box:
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
        # If the box is unreachable, the planner can aim for the furthest reachable point on the file's way.
        via = self.way_places(self.index) if ways and self.frame is not None else []
        self.plan_via = self.file_way(ways, [self.index], via, 0) if via else None
        return self.ask_plan(self.target, {
            "box": dict((k, b["volume " + k]) for k in ("position", "forward", "up", "extents")),
            "avoid": self.avoided() + list(self.things.values()), "via": via}, second, r)
