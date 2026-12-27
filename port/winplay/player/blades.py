"""port/winplay/player/blades.py: the things a way file's "cut" lines name are struck down with a blade.

They stand in no volume and shoot at nobody, and only a blade does anything to them. The kinds of blade are learnt from the
weapons that lie where the "blade" lines say. The unit takes one up, walks to the nearest of the things and strikes at it
until it is gone."""

import math
import struct

from winplay.geometry import angles, bearing, flat, frame_to_world, off
from winplay.memory import UNIT_CENTRE
from winplay.player.arms import rounds_of
from winplay.player.common import (
    CUT_BLADE, LEVEL_ARMS_AT, LEVEL_ARMS_HOLD, LEVEL_SEARCH_READS, OBJECT_WEAPON_TYPES, USE_PITCH)
from winplay.player.pushes import reads_for
from winplay.player.vitals import read_vitality
from winplay.player.weapons import blade_kinds, lies_free, weapon_kind

CUT_FAR, CUT_HIGH = 30.0, 9.0       # one further away than this, flat or in height, is not gone for yet
CUT_AT, CUT_NEARER = 1.0, 0.4       # struck from this near, flat, and from nearer after strokes that took nothing
CUT_SHORT, CUT_LYING = 3.5, 1.0     # a planned way may end this far from a thing, which can hang over a gap, and from a blade
CUT_LEAST = 5                       # the charge (as rounds) under which another blade is taken
CUT_EVERY = 0.9                     # seconds between two strokes
CUT_STROKES = 12                    # Move closer after this many attempts without a drop in health.
                                    # At three times this count, stop before sending the next strike.
CUT_PLANS, CUT_PUSHES = 4, 14       # ways asked for, and straight pushes, to one place
CUT_PICKUP_PUSHES = 3               # cost of one pickup attempt against CUT_PUSHES
CUT_TILTS = 6                       # the tilts before a stroke at most
CUT_REST = 20.0                     # seconds a thing is left alone


class Blades:
    """The thing struck at, and the walk to it or to a blade."""

    def fresh(self):
        self.cuts = []                              # the note of each thing struck at
        self.cut_kinds = set()                      # the kinds of weapon that are blades
        Blades.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.cut = None                             # the one struck at now
        self.cut_rests = {}                         # until when a thing is left alone

    # ---- what is read

    def thing_health(self, thing):
        """What is left of the object the level names THING; 0.0 when it is gone."""
        obj = self.watcher.named_object(thing)
        vitality = read_vitality(self.watcher, obj) if obj else None
        return vitality[2] if vitality is not None else 0.0

    def cuts_left(self, u):
        """Return nearby targets still eligible for a blade strike, nearest first.
        Each cut rule pairs a target with a marker. Read health from the target and
        world position from the marker. Each result has "volume", "object", "place",
        "health" and "away". The last field is the horizontal distance from U to the marker."""
        rules, w = self.rules("cuts"), self.watcher
        if not rules:
            return []
        passed, got = [v for _, v in self.passed], []
        for vol, rule in rules.items():
            if vol in passed or not self.globals_hold(rule["tests"]):
                continue
            for thing, mark in rule["things"]:
                at = w.named_object(mark)
                health, place = self.thing_health(thing), w.read_at(at + UNIT_CENTRE, 12) if at else None
                if place is None or not health > 0.0:
                    continue
                place = list(struct.unpack("<3f", place))
                away = flat(u, place)
                if away <= CUT_FAR and abs(place[2] - u[2]) <= CUT_HIGH:
                    got.append({"volume": vol, "object": thing, "place": place, "health": health, "away": away})
        return sorted(got, key=lambda c: c["away"])

    def lying_blades(self, vol, u):
        """The blades that lie about: [(distance, index, place)], the nearest first; their kinds are learnt from those that
        lie where volume VOL's "blade" line says."""
        w, seen = self.watcher, []
        for index, _, obj in w.objects(OBJECT_WEAPON_TYPES):
            raw = w.read_at(obj + UNIT_CENTRE, 12)
            if raw is not None and lies_free(w, obj):
                seen.append((weapon_kind(w, obj), index, list(struct.unpack("<3f", raw))))
        places = [frame_to_world(self.frame, q) for q in self.ways["blades"][vol]] if self.frame is not None else []
        self.cut_kinds |= blade_kinds(seen, places)
        return sorted((flat(u, q), index, q) for kind, index, q in seen
                      if kind in self.cut_kinds and abs(q[2] - u[2]) <= CUT_HIGH)

    # ---- one step

    def cut_step(self, view, pad, now, second, r):
        """Take one step toward destroying an object named by a "cut" line.
        Return True if this task takes the step, including a retreat or a wait.
        Return False if there is no eligible target or another task can take the step."""
        u, push = r["unit centre"], (view, pad, now, second, r)
        if self.arms is None or self.seat_now() is not None or self.riding(u, second):
            return False
        left = self.cuts_left(u)
        if self.cut is not None and not any(q["object"] == self.cut["object"] for q in left):
            self.end_cut(second, r)
        left = [q for q in left if self.cut_rests.get(q["object"], second) <= second]
        if not left:
            return False
        if self.retreat_step(*push):
            return True
        at = next((q for q in left if self.cut is not None and q["object"] == self.cut["object"]), left[0])
        if self.cut is None or self.cut["object"] != at["object"]:
            self.begin_cut(at, second, r)
        lying = self.lying_blades(at["volume"], u)
        mine = [x for x in self.held_arms() if x.get("kind") in self.cut_kinds and rounds_of(x) >= CUT_LEAST]
        if not mine:
            return self.fetch_blade(*push, at, lying)
        if self.in_hand() not in mine and self.may_change(second):
            self.change_weapon(*push, "the level: the other weapon in hand, a blade")
            return True
        return self.strike_down(*push, at)

    def begin_cut(self, at, second, r):
        """The thing AT is to be struck down."""
        note = {"volume": at["volume"], "object": at["object"], "run second": round(second, 1), "strokes": 0, "blades": 0,
                "health": round(at["health"], 3), "gone": None}
        self.cuts.append(note)
        #   object, health, note        the thing, what was left of it at the last blow that told, and its note in the report
        #   vain, tilts, last           the blows in a row that took nothing, the looks up or down for one, and when the last was
        #   goes                        route requests and pushes by blade index, or by "thing" for the target
        #   asked, asked at, to, walk   the question for a way, since when, where that leads, and the way as it is walked
        self.cut = {"object": at["object"], "note": note, "health": at["health"], "vain": 0, "tilts": 0, "last": None,
                    "goes": {}, "walk": None, "asked": None}
        self.end_hunt("something is to be struck down", second)
        self._row(second, "object %d is to be struck down, %.1f away at %s (health %.2f)" % (
            at["object"], at["away"], " ".join("%.1f" % x for x in self.frame_place(at["place"])), at["health"]), r)

    def end_cut(self, second, r):
        """Ends the attempt to strike down the object and records the outcome.
        The object no longer appears among the nearby targets the player can read."""
        c, self.cut = self.cut, None
        health = self.thing_health(c["object"])
        if health > 0.0:
            self._row(second, "object %d is out of reach, and whole (health %.2f)" % (c["object"], health), r)
        else:
            c["note"]["gone"] = round(second, 1)
            self._row(second, "object %d is struck down, with %d strokes" % (c["object"], c["note"]["strokes"]), r)
        if self.kept is not None and self.kept is c["walk"]:
            self.kept = None

    def let_thing_be(self, index, why, second, r):
        """Leave object INDEX alone for CUT_REST seconds and record why.
        Return False so another task can take this step."""
        self.cut_rests[index] = second + CUT_REST
        self._row(second, why % index + " let be for %g s" % CUT_REST, r)
        return False

    def fetch_blade(self, view, pad, now, second, r, at, lying):
        """Approach a loose blade and try to pick it up. Return False if no blade is left to try.
        When carrying more than one weapon, try to give up the one with the fewest rounds."""
        c, push = self.cut, (view, pad, now, second, r)
        lying = [q for q in lying if c["goes"].get(q[1], {}).get("pushes", 0) < CUT_PUSHES]
        if not lying:
            return self.let_thing_be(at["object"], "no blade lies near: object %d is", second, r)
        _, index, place = lying[0]
        if self.cut_walk(*push, index, place, LEVEL_ARMS_AT, "a blade"):
            return True
        # Only switch with a spare weapon. The swap message names the blade instead of counting rounds.
        held, hand = self.held_arms(), self.in_hand()
        if len(held) > 1 and hand is not None and hand is not self.least_held() and self.may_change(second):
            self.change_weapon(*push, "the level: the other weapon in hand, to give it up for a blade")
            return True
        c["goes"].setdefault(index, {"plans": 0, "pushes": 0})["pushes"] += CUT_PICKUP_PUSHES
        c["note"]["blades"] += 1
        self.take_up(*push, "the level: a blade taken up (the action button, %d reads)" % LEVEL_ARMS_HOLD)
        return True

    def strike_down(self, view, pad, now, second, r, at):
        """Approach the target, aim at it and strike it with the blade.
        Return True while walking, aiming, waiting between strokes or striking.
        Return False when repeated attempts do no damage and the player leaves the target alone."""
        c, place, push = self.cut, at["place"], (view, pad, now, second, r)
        if c["health"] > at["health"] + 1e-4:
            c["health"], c["vain"] = at["health"], 0
        if self.cut_walk(*push, "thing", place, CUT_AT if c["vain"] < CUT_STROKES else CUT_NEARER, "object %d" % at["object"]):
            return True
        if c["last"] is not None and second - c["last"] < CUT_EVERY:
            return True
        tilt = self.turn_and_pitch(push, place, at["away"], "before what is struck down", "it")
        if tilt is None:
            return True
        if abs(tilt) > USE_PITCH and c["tilts"] < CUT_TILTS:
            c["tilts"] += 1
            self.tilt(*push, tilt)
            return True
        c["last"], c["tilts"], c["vain"] = second, 0, c["vain"] + 1
        c["note"]["strokes"] += 1
        self.gained(second)
        if c["vain"] >= 3 * CUT_STROKES:
            c["vain"] = 0
            return self.let_thing_be(at["object"], "%d strokes took nothing from object %%d:" % (3 * CUT_STROKES), second, r)
        self._push(*push, "fire", [("press", ["right-trigger", "3t"])],
                   "the level: a stroke at object %d, %.2f away (health %.2f)" % (at["object"], at["away"], at["health"]))
        return True

    def cut_walk(self, view, pad, now, second, r, key, place, near, words):
        """Approach PLACE along a planned route and walk the last steps straight.
        KEY identifies the target or a blade. Return True while walking or waiting for a route.
        Return False when the unit is within NEAR horizontally and CUT_HIGH vertically,
        when a route ends without another step, when the planner declines a request
        or when the unit has used all its straight pushes."""
        u, c, push = r["unit centre"], self.cut, (view, pad, now, second, r)
        go = c["goes"].setdefault(key, {"plans": 0, "pushes": 0})
        away, short = flat(u, place), CUT_SHORT if key == "thing" else CUT_LYING
        walks = c["walk"] is not None and self.kept is c["walk"]
        if away <= near and abs(u[2] - place[2]) <= CUT_HIGH:
            if walks:
                self.kept = None
            c["walk"] = None
            return False
        if walks:
            if math.dist(c["to"], place) <= CUT_BLADE and self.follow_way(*push):
                return True
            self.kept = c["walk"] = None
        if c["asked"] is not None:
            a = self.plan_reply(c["asked"], c["asked at"], second)
            if a is None:
                return True
            c["asked"], way = None, a.get("way")
            if way and (a.get("whole") or (a.get("left") or 0.0) <= short):
                self.kept = c["walk"] = self.planned_way(way, second, aim=words)
                c["to"] = list(place)
                self._row(second, "a planned way to %s: %d places, %.1f long" % (words, len(way), a.get("length") or 0.0), r)
                return self.follow_way(*push)
        if away > short and go["plans"] < CUT_PLANS and self.planner is not None:
            go["plans"] += 1
            self.kept = None
            c["asked"], c["asked at"] = self.ask_way(u, place, near=short), second
            return c["asked"] is not None
        if go["pushes"] >= CUT_PUSHES:
            return False
        go["pushes"] += 1
        reads = reads_for(away - near + 0.1, self.pace(), LEVEL_SEARCH_READS)
        self.walk_by(*push, off(angles(r["direction"])[1], bearing(u, place)), reads,
                     "the level: straight to %s, %.2f away (%d reads)" % (words, away, reads))
        return True
