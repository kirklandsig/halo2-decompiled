"""port/winplay/player/sight.py: which enemies the unit can see, and which it may fight.

read_sight() asks the planner which nearby enemies the level's surfaces hide from view.
in_sight() also counts very close enemies at a similar height and recent sightings.
An enemy that fails this check cannot prevent a retreat. The unit can still hunt it
when a script waits for a squad to die."""

import math

from winplay.geometry import angle_change, bearing, flat
from winplay.player.common import LEVEL_FIGHT_LEAST, PLAN_WAIT
from winplay.player.riding import OBJECT_BIPED

FIGHT_HIGH = 1.6                # maximum height difference for an enemy to count as being on the same floor
# Beyond that, the enemy must have been seen recently. The height difference must be at most
# FIGHT_SEEN and at most FIGHT_STEEP times the horizontal distance.
FIGHT_SEEN, FIGHT_STEEP = 5.0, 1.5
FIGHT_WIDE = 0.3                # assumed half width for allies and enemies seen with a shield
SIGHT_MIN_DISTANCE = 0.2        # minimum range for the line of fire and angular width calculations
FIGHT_LINE = 8.0                # a unit at peace within at least this many degrees of the line of fire counts as in it
RIDER_NEAR = 5.0                # enemy() ignores more distant riders
SIGHT_EVERY = 0.4               # seconds between two questions to the planner
SIGHT_FAR, SIGHT_MOST = 12.0, 8     # a question names enemies this near, and so many at most
SIGHT_HEAD = 0.25               # it asks for each enemy's middle and for a point this much over it
SIGHT_NEAR, SIGHT_LEVEL = 1.5, 0.6  # an enemy this near and no more than this higher or lower counts as seen
SIGHT_KEPT = 1.0                # an enemy seen in the last so many seconds still counts as seen
SIGHT_OLD = 5.0                 # seconds after which an answer no longer says that an enemy is hidden
SIGHT_QUESTIONS, SIGHT_SEEN, SIGHT_HIDDEN = range(3)   # order of the counts in the report


class Sight:
    """The enemies, and what the planner says of each one's being in sight."""

    def fresh(self):
        self.sight = {}                             # by an enemy's index: "sees", whether the last answer had it in
                                                    # sight; "at", when that was asked; "seen", when it last was
        self.sight_ask, self.sight_at = None, 0.0   # the question that is out; when the last was asked
        self.sight_counts = [0, 0, 0]               # questions asked, enemies seen, enemies hidden

    def enemy(self, o):
        """Whether O qualifies by type, team, strength, rider distance and time left alone."""
        return o["kind"] == OBJECT_BIPED and not o["peace"] and \
            (o["body"] >= LEVEL_FIGHT_LEAST or o["index"] in self.finish) and \
            not (o.get("rides") and o["distance"] > RIDER_NEAR) and \
            not self.let_be.get(o["index"], 0.0) > self.last_second

    def enemies(self):
        """The units the fight may take on, on the unit's floor or seen from it, the nearest first."""
        return [o for o in self.others if self.enemy(o) and (abs(o["height"]) <= FIGHT_HIGH or self.seen_off_floor(o))]

    def seen_recently(self, o):
        """Whether the planner saw O within SIGHT_KEPT seconds, even if a later check missed it."""
        got = self.sight.get(o["index"])
        return got is not None and self.last_second - got["seen"] <= SIGHT_KEPT

    def seen_off_floor(self, o):
        """Whether O, on another floor than the unit, is seen, and not so steeply that the view could not be brought to it."""
        return self.seen_recently(o) and abs(o["height"]) <= min(FIGHT_SEEN, FIGHT_STEEP * o["distance"])

    def in_sight(self, o):
        """Whether the enemy O counts as seen. One close by at nearly the same height always does.
        On board a moving object (deck.py) with a working planner, others must have been seen recently. Elsewhere a
        recent sighting or no current report of hiding is enough."""
        got = self.sight.get(o["index"])
        if o["distance"] <= SIGHT_NEAR and abs(o["height"]) <= SIGHT_LEVEL:
            return True
        if self.deck is not None and self.planner is not None and self.planner.problem is None:
            return self.seen_recently(o)
        return got is None or got["sees"] or self.last_second - got["at"] > SIGHT_OLD or self.seen_recently(o)

    def read_sight(self, second, r):
        """The planner's last answer taken, and the next question asked."""
        p = self.planner
        if p is None or not self.fight_on or r.get("point") is None:
            return
        if self.sight_ask is not None and not self.take_sight(p, second):
            return
        if self.sight_counts[SIGHT_QUESTIONS] and second - self.sight_at < SIGHT_EVERY:
            return
        near = [o for o in self.others if self.enemy(o) and abs(o["height"]) <= FIGHT_SEEN and
                o["distance"] <= SIGHT_FAR][:SIGHT_MOST]
        if not near:
            return
        at = [q for o in near for q in (list(o["at"]), o["at"][:2] + [o["at"][2] + SIGHT_HEAD])]
        number = p.ask(dict({"eye": list(r["point"]), "at": at}, **self.deck_surfaces_asked(r)))
        if number is not None:
            self.sight_ask = {"number": number, "who": [o["index"] for o in near], "at": second}
            self.sight_counts[SIGHT_QUESTIONS] += 1
            self.sight_at = second

    def take_sight(self, planner, second):
        """Read the pending sight report and return True if an answer arrives.
        A timeout clears the question but leaves the next one for a later poll."""
        ask = self.sight_ask
        got = planner.take(ask["number"])
        if got is None:
            if second - ask["at"] > PLAN_WAIT:
                self.sight_ask = None
            return False
        self.sight_ask = None
        sees = got.get("sees")
        if sees and len(sees) == 2 * len(ask["who"]):
            for k, index in enumerate(ask["who"]):
                seen, before = sees[2 * k] or sees[2 * k + 1], self.sight.get(index, {})
                self.sight[index] = {"sees": seen, "at": ask["at"], "seen": ask["at"] if seen else before.get("seen", -1e9)}
                self.sight_counts[SIGHT_SEEN if seen else SIGHT_HIDDEN] += 1
        return True

    def ally_between(self, p, o):
        """Whether a unit at peace stands in the line of fire from the point P, nearer than the enemy O."""
        away, line = max(flat(p, o["at"]), SIGHT_MIN_DISTANCE), bearing(p, o["at"])
        for a in self.others:
            d = max(flat(p, a["at"]), SIGHT_MIN_DISTANCE)
            wide = max(FIGHT_LINE, math.degrees(math.atan2(FIGHT_WIDE, d)))
            if a["peace"] and d < away and abs(angle_change(line, bearing(p, a["at"]))) <= wide:
                return True
        return False
