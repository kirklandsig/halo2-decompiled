"""port/winplay/player/hunts.py: the enemies a script waits for are walked to.

A script that waits for a squad's end goes on only when somebody beats it. The level's own allies may; when they have not
after a while, the unit walks to the nearest enemy, straight, or by a planned way where walls or floors lie between."""

from winplay.geometry import angles, bearing, box_parts, flat, off, volume_inside
from winplay.player.common import (
    LEVEL_FIGHT_CLOSE, LEVEL_FIGHT_LEAST, LEVEL_HUNT_AFTER, LEVEL_HUNT_MOVED, LEVEL_SEARCH_READS, PLAN_HUNTS, STAND_FAR,
    STAND_FARTHER)
from winplay.player.pushes import reads_for

HUNT_FAR = 15.0                 # an enemy this near is walked to straight,
LEVEL_HUNT_LEASH = 9.0          # but no further than this from where the stand began
HUNT_BLOCKED = 6                # after so many blocked pushes in a row it is let be,
HUNT_NEARER, HUNT_STALE = 0.3, 8    # or after so many that came no nearer it than before
HUNT_LET = 40.0                 # for so long, and twice as long each time after, up to eight times
HUNT_ASIDE = 80.0               # degrees a blocked push is turned to go round something
PLAN_HUNT_AGAIN = 60.0          # seconds until one that the planned ways did not come to is gone for again
PLAN_HUNT_FAR = 45.0            # an enemy no farther is gone for by a planned way


class Hunts:
    """The enemy walked to in a stand."""

    def fresh(self):
        self.hunt, self.hunts = None, []    # the hunt that is on; each one's note
        Hunts.anew(self)

    def anew(self):
        """What is kept only until the level is set back."""
        self.hunt_left = {}                 # an enemy's index: until when it is let be
        self.hunt_times = {}                # and how often it was
        self.plan_hunted = {}               # when a way to each was last asked for

    def begin_hunt(self, since, at):
        """From SINCE on enemies may be walked to; AT: where the stand is."""
        self.hunt = {"since": since, "at": list(at), "index": None, "blocked": 0, "was": None, "note": None}

    def end_hunt(self, why, second):
        h, self.hunt = self.hunt, None
        if h is not None and h["note"] is not None:
            h["note"]["to"], h["note"]["ended"] = round(second, 1), why

    def flight_waited(self):
        """Whether a wait that is still too early leads to a flight: the unit stays by the vehicles meanwhile."""
        flies = self.rules("flies")
        return any(n["to"] is None and vol in flies and vol not in self.flown for (_, vol), n in self.early.items()) or \
            self.flight_next(flies)

    def flight_next(self, flies):
        """Whether the goal after the last one passed is a flight that the way file calls too early yet, though no script
        asks for it: the level's own story goes on meanwhile. After a set back, or from a save, with no wait seen to pass,
        the last goal is the one in whose box the unit stands."""
        if not flies or not self.goals() or self.unit_at is None:
            return False
        goals, afters = self.goals(), self.ways["afters"]
        for rank, group in enumerate(goals[1:]):
            for vol in group:
                rule = afters.get(vol) if vol in flies and vol not in self.flown else None
                if rule is None or self.globals_read(rule["tests"])[0]:
                    continue
                before = [v for v in goals[rank] if not isinstance(v, str)]
                if self.passed[-1][1] in before if self.passed else any(self.in_box(v, self.unit_at) for v in before):
                    return True
        return False

    def in_box(self, vol, u):
        """Whether the point U is in volume VOL's box."""
        parts = box_parts(self.read_box(vol))
        return parts is not None and volume_inside(u, *parts)[0]

    def hunt_step(self, view, pad, now, second, r):
        """One push toward an enemy the script waits for; False when the unit stands."""
        h, u = self.hunt, r.get("unit centre")
        if self.flight_waited() or h is None or not self.fight_on or self.vital is None or u is None or \
                second - h["since"] < LEVEL_HUNT_AFTER:
            return False
        foes = [o for o in self.enemies() if (LEVEL_FIGHT_CLOSE < o["distance"] or not self.in_sight(o)) and
                o["distance"] <= HUNT_FAR and self.hunt_left.get(o["index"], 0.0) <= second]
        if any(o["distance"] <= LEVEL_FIGHT_CLOSE and self.in_sight(o) for o in self.enemies()):
            return False
        if self.planned is not None or not foes:
            return self.plan_hunt(second, r)
        if not any(self.in_sight(o) for o in foes) and self.plan_hunt(second, r):
            return True
        o = next((o for o in foes if o["index"] == h["index"]), foes[0])
        self.note_hunt(h, o, second, r)
        if self.hunt_vain(h, o, u):
            times = self.hunt_times[o["index"]] = self.hunt_times.get(o["index"], 0) + 1
            self.hunt_left[o["index"]] = second + HUNT_LET * 2 ** min(times - 1, 3)
            h["note"]["let be"] += 1
            h["index"], h["blocked"], h["was"] = None, 0, None
            return False
        reads = reads_for(o["distance"] - LEVEL_FIGHT_CLOSE + 0.3, self.pace(), LEVEL_SEARCH_READS, 3)
        want = off(angles(r["direction"])[1], bearing(u, o["at"]))
        # (blocked: every other push jumps, those between go to one side and the other)
        aside = h["blocked"] >= 2 and h["blocked"] % 2 == 0
        jump = h["blocked"] % 2 == 1 and self.blind_jump(u, o["at"])
        if aside:
            want += HUNT_ASIDE if h["blocked"] % 4 == 0 else -HUNT_ASIDE
        h["was"] = list(u)
        h["note"]["pushes"] += 1
        self.walk_by(view, pad, now, second, r, want, reads,
                     "the level: to an enemy the script waits for (%d reads%s, %.2f away)" % (
                         reads, ", to the side" if aside else ", with a jump" if jump else "", o["distance"]),
                     jump=1 if jump else None)
        return True

    def note_hunt(self, h, o, second, r):
        """What the push before did, of the hunt H for the enemy O."""
        if o["index"] != h["index"]:
            h["index"], h["blocked"], h["was"], h["best"], h["stale"] = o["index"], 0, None, o["distance"], 0
        elif o["distance"] <= h["best"] - HUNT_NEARER:
            h["best"], h["stale"] = o["distance"], 0
        else:
            h["stale"] += 1
        if h["note"] is None:
            h["note"] = {"run second": round(second, 1), "place": self.frame_place(r["unit centre"]), "pushes": 0,
                         "blocked": 0, "let be": 0, "to": None, "ended": None}
            self.hunts.append(h["note"])
            self._row(second, "the script waits for a squad's end: to the nearest enemy, %.2f away" % o["distance"], r)
        if h["was"] is not None:
            h["blocked"] = h["blocked"] + 1 if flat(h["was"], r["unit centre"]) < LEVEL_HUNT_MOVED else 0
            h["note"]["blocked"] += 1 if h["blocked"] else 0

    @staticmethod
    def hunt_vain(h, o, u):
        """Whether the enemy O is to be let be: the pushes at it gain nothing, or lead too far from the stand."""
        ahead = [u[k] + (o["at"][k] - u[k]) / o["distance"] for k in (0, 1)]
        return h["blocked"] >= HUNT_BLOCKED or h["stale"] >= HUNT_STALE or \
            flat(ahead, h["at"]) > max(LEVEL_HUNT_LEASH, flat(u, h["at"]))

    def plan_hunt(self, second, r):
        """A planned way to the nearest enemy left, on any floor; True while one is asked for or waited for. One that
        PLAN_HUNTS ways did not come to is asked for again after a while: it, or the unit, stands elsewhere by then."""
        if self.planner is None or self.kept is not None:
            return False
        if self.planned is not None and isinstance(self.planned["key"], int):
            return self.take_plan(second, r) is None
        far = PLAN_HUNT_FAR * (STAND_FARTHER if self.nobody(second) >= STAND_FAR else 1.0)
        for o in self.others:
            i = o["index"]
            if o["kind"] == 0 and not o["peace"] and o["body"] >= LEVEL_FIGHT_LEAST and o["distance"] <= far and \
                    (LEVEL_FIGHT_CLOSE < o["distance"] or not self.in_sight(o)) and (
                        self.plan_tries.get(i, 0) < PLAN_HUNTS or
                        second - self.plan_hunted.get(i, second) >= PLAN_HUNT_AGAIN):
                self.plan_hunted[i] = second
                return self.ask_plan(i, {"to": list(o["at"]), "near": True,
                                         "avoid": self.edge_holes() + list(self.things.values())}, second, r)
        return False
