"""Fight aboard a moving object that carries a trigger volume, following the way file's "deck" lines.

Start with Deck.deck_step(). It decides when the deck controls the player.
Deck.deck_move() chooses what the player does on board.

Its crew comes up to whoever stands at the right place, one at a time, so the unit goes to the "post" and fights from there.
When nobody has come for a while it calls those below with a grenade or a shot down the slope ("call", "foot"), and goes down
to them at last, or to the volume a script waits for ("down"). Hurt below it goes up the slope again; hurt at the post it
goes up to the "roof", or behind a wall ("hide") where one of the crew stands by the way there. All places are in the
object's own frame, which moves. "off" leads from the roof back to the post. "face" is the place the view rests on while
the unit waits."""

import math

from winplay.geometry import angle_change, angles, bearing, flat, from_node, off_line, to_node, volume_inside
from winplay.player.aim import aim_offsets
from winplay.player.common import (
    LEVEL_FIGHT_LEAST, LEVEL_SEARCH_READS, LEVEL_SHIELD_FULL, LEVEL_SHIELD_LOW)
from winplay.player.pushes import reads_for
from winplay.player.riding import OBJECT_BIPED

CARRIERS_NEAR = 40.0            # an object that carries a volume's box counts for a planned way from this near, flat
DECK_EVERY, DECK_NEAR = 0.2, 24.0   # seconds between two reads of where the object is; its surfaces are asked about this near
DECK_STILL, DECK_SETTLED = 0.08, 0.3    # on board once the unit's height there changes by no more than that for so long
DECK_STALE = 4.0                # seconds after a set back in which no place read is taken to be on board
DECK_OFF = 1.5                  # seconds out of the box until it is off board again
DECK_AT, DECK_HIGH = 0.45, 0.9  # a place of the lines is come to: this near, flat and in height
DECK_RATE = 0.22                # the least a read of a push there is taken to move the unit, to avoid running past its place
DECK_MIN_GAIN = 0.1             # beat the best distance by more than this to clear the blocked count
DECK_HELD, DECK_LEFT = 3, 7     # pushes that gained nothing: a jump goes with the next ones; the place is passed over
# Join a line at the point with the smallest horizontal distance plus twice the height difference.
# Consider points at most DECK_CLIMB above the unit, or all points if none qualify.
# Advance to the next eligible point only when the unit is within DECK_BESIDE of the
# connecting leg and closer to that next point than the full horizontal length of the leg.
DECK_CLIMB, DECK_BESIDE = 0.75, 0.6
DECK_DOWN = 6                   # reads at least of a push to a place further down than DECK_HIGH: over the edge, with no jump
DECK_BACK = 1.1                 # further from the post than this the unit goes back to it
# These three dimensions fit the object in ways/level-05.txt, the only way file with deck lines.
# Heights are in the object's frame. The slope runs along its center line.
# A deck with different floors or a wider slope needs its own measurements.
DECK_LOW = 3.0                  # below this height the unit is under the post's floor
DECK_HEAD = 2.2                 # crew below this height cannot block the way to the roof
SLOPE_HALF_WIDTH = 0.7
ROOF_HEIGHT_MARGIN = 0.3        # how far below the roof exit the unit can still take that route
POST_FLOOR_DROP = 0.1           # farther below the post floor, return up the slope from either side
CREW_BOX_MARGIN = 0.4           # extra room on each side of the deck box when counting enemies
CREW_BELOW_POST = 0.3           # count crew this far below the post floor when choosing a side
CREW_OFF_CENTER = 0.8           # minimum distance from the center line to count toward either side
DECK_HIT = 2.0                  # hurt: the shield low, and hit in the last so many seconds
DECK_QUIET = 9.0                # seconds with no fight at the post before those below are called up, or gone down to
DECK_ARMS, DECK_ARMS_POST = 1.5, 1.5    # and before the unit goes on to a weapon it has chosen, or looks for one at the post
DECK_CALLS = 3                  # calls that brought nobody
DECK_THROWS, DECK_THROW_EVERY, DECK_THROWN = 2, 3.0, 1.0    # a call's grenades, the seconds between two, and after the last
DECK_AIM = 5.0                  # degrees off: the view is on a line's place
DECK_BURSTS = 8                 # a weapon seen loaded with at most this many rounds is taken for one whose shots burst
DECK_LOADED = 0.7               # between two fights a weapon with less than this part of its most loaded is loaded
DECK_BELOW = 20.0               # seconds to stand for a script's wait on the way down before going back up
DECK_HUNT_TIME = 3.0 * DECK_BELOW  # seconds after descent to plan hunts on any floor while crew remain on board
                                    # Skip these hunts if a script waits for the volume when the descent ends.
DECK_UP = 8.0                   # seconds allowed to return to the post with a low shield
DECK_ROOF_AGAIN, DECK_ROOF_REST = 20.0, 5.0     # seconds before another way to the roof, and to rest up there after arrival or a hit
# A hurt unit within DECK_HIDE of the hide line's last place goes behind the wall instead of up to the roof if one of the
# crew is within DECK_PAST of the way to the roof and at least as high as DECK_HEAD.
DECK_PAST, DECK_HIDE = 2.5, 2.2
DECK_OVER = 40.0                # seconds quiet before the walk resumes if no crew remain and no script waits
                                # for the deck's volume
DECK_NOTES = 40                 # the times on board that the report keeps
NEVER = -1e9


def advance_waypoint(walk):
    """Move to the next point on the deck line and start measuring progress anew."""
    walk["at"] += 1
    walk["held"], walk["best"] = 0, None


class Deck:
    """The object, and what the unit does on board of it.
    A part of level.LevelAnswer. What self has that this file does not set comes from the rest of that class."""

    def fresh(self):
        self.carrier, self.carrier_at = None, None  # the object as it stands now, and when it was read
        self.deck, self.decks = None, []            # the unit on board of it; each time's note
        self.deck_height = None                     # the unit's height in the object's frame, until it stands: (second, height)

    # ---- what is read

    def read_carrier(self, second):
        """The object of the way file's deck lines as it stands now: its address, its definitions' and the matrix of the node
        that carries its volume. On board, keep the last reading when a read fails."""
        decks = self.rules("decks")
        if not decks or (self.carrier_at is not None and second - self.carrier_at < DECK_EVERY):
            return
        self.carrier_at, was, self.carrier = second, self.carrier, None
        for vol in sorted(decks):
            box = self.read_box(vol)
            if self.ways.get("level") in (None, box.get("volume count")) and box.get("carrier") is not None:
                self.carrier = dict(box["carrier"], volume=vol, by=box["carried by"], lines=decks[vol], box=box)
                break
        if self.carrier is None and self.deck is not None:
            self.carrier = was                  # (one read that failed)

    def deck_surfaces_asked(self, r):
        """Include the deck's surfaces in the planner's "on" entry when the unit is near it in three dimensions."""
        c, u = self.carrier, r.get("unit center")
        if c is None or u is None or math.dist(u, c["matrix"][10:13]) > DECK_NEAR:
            return {}
        return {"on": [c["object"], c["definitions"]]}

    def box_carriers_asked(self, u):
        """Returns the planner's "on" entry for objects near the unit at U seen carrying a waited volume's box.
        The floor there may be theirs. Only horizontal distance counts. Returns an empty dictionary if there are none."""
        got = []
        for vol in sorted(self.carried):
            c = self.read_box(vol).get("carrier")
            if c is not None and flat(u, c["matrix"][10:13]) <= CARRIERS_NEAR and [c["object"], c["definitions"]] not in got:
                got.append([c["object"], c["definitions"]])
        return {"on": got} if got else {}

    def bursting(self, weapon):
        """Whether a held weapon is taken for one whose shots burst: few rounds loaded at most, counting charge too."""
        return self.few_loaded(weapon, DECK_BURSTS)

    def crew(self):
        """The enemies on board: their places in the object's frame."""
        c, got = self.carrier, []
        low, high = c["lines"]["box"][:3], c["lines"]["box"][3:]
        for o in self.others:
            if o["kind"] == OBJECT_BIPED and not o["peace"] and o["body"] >= LEVEL_FIGHT_LEAST:
                at = to_node(c["matrix"], o["at"])
                if all(low[k] - CREW_BOX_MARGIN <= at[k] <= high[k] + CREW_BOX_MARGIN for k in range(3)):
                    got.append(at)
        return got

    # ---- on board and off again

    def deck_step(self, view, pad, now, second, r, waits):
        """Decide whether the deck controls the player for this step.
        Return True while the unit settles on landing or the deck handles the step.
        Allow a brief absence from the deck before ending the visit.
        Return False when ordinary play can continue, even if the unit is still on board."""
        u, c = r.get("unit center"), self.carrier
        at = to_node(c["matrix"], u) if c is not None and u is not None else None
        inside = at is not None and self.vital is not None and all(
            c["lines"]["box"][k] <= at[k] <= c["lines"]["box"][k + 3] for k in range(3))
        if self.deck is None:
            if not inside or self.back_at is not None and second - self.back_at < DECK_STALE:
                self.deck_height = None
                return False
            if not self.stands_there_now(second, at[2]):
                return True
            self.begin_deck(second, r, at)
        d = self.deck
        if not inside:
            if second - d["on at"] < DECK_OFF:
                return not d["released"]
            self._row(second, "off board again%s" % (
                "" if at is None else ", at %.2f %.2f %.2f of its frame" % tuple(at)), r)
            self.end_deck("off it", second)
            return False
        d["on at"] = second
        self.gained(second)
        if waits is not None:
            d["waits"] = any(vol == c["volume"] for _, vol in waits)
        return not d["released"] and self.deck_move(view, pad, now, second, r, at)

    def stands_there_now(self, second, height):
        """Whether the unit, at HEIGHT in the object's frame, has come down and stands."""
        since, last = self.deck_height or (None, None)
        if since is None or abs(last - height) > DECK_STILL:
            self.deck_height = (second, height)
            return False
        return second - since >= DECK_SETTLED

    def begin_deck(self, second, r, at):
        """The unit is on board: the way, search, retreat and errands for weapons are over."""
        c, crew = self.carrier, len(self.crew())
        note = dict({"run second": round(second, 1), "place": [round(x, 2) for x in at], "crew": crew}, **dict.fromkeys(
            ("posts", "calls", "throws", "downs", "ups", "roofs", "hides", "passed over"), 0), to=None, ended=None)
        if len(self.decks) < DECK_NOTES:
            self.decks.append(note)
        #   since, on at                when it came on board, and when it was last seen there
        #   phase                       "post" walks to the post, "watch" waits there and "call" draws the crew up.
        #                               "down" goes to the lower floor. "roof" and "hide" seek cover.
        #                               "on the roof" rests at either kind of cover.
        #   walk                        the walk along a deck line, None at its end
        #   post at, fought, roofed     when it was last at its post, in a fight, and entering or leaving either cover
        #   calls, called               the calls in a row that brought nobody, and when the last one was
        #   up, foot at, for wait       when it was sent up again for its shield, when the descent ends, and
        #                               whether a script waits for the volume when the descent ends
        #   waits, released, side       whether a script waits for the volume, whether ordinary play has control again,
        #                               and which side the unit takes toward the roof (1: as written, -1: mirrored)
        #   throws, threw               the number of grenades or shots in this call and the time of the last one
        self.deck = {"since": second, "on at": second, "phase": "post", "note": note, "walk": None, "calls": 0,
                     "post at": NEVER, "fought": NEVER, "called": None, "released": False, "waits": True, "up": None,
                     "roofed": NEVER, "foot at": None}
        if self.current_way is not None:
            self.end_way("on board", second, r)
        self.end_search("on board", second)
        self.planned, self.retreat, self.sally, self.fetch, self.arm = None, None, None, None, None
        self._row(second, "on board of object %d, at %.2f %.2f %.2f of its frame, %d of its crew there" % (
            (c["by"],) + tuple(at) + (crew,)), r)

    def end_deck(self, why, second):
        """No longer on board."""
        d, self.deck, self.deck_height = self.deck, None, None
        if d is not None:
            d["note"]["to"], d["note"]["ended"] = round(second, 1), why

    # ---- one move there

    def deck_move(self, view, pad, now, second, r, at):
        """One move of the unit AT a place on board; False once this lets go of it."""
        d, hand, push = self.deck, self.in_hand(), (view, pad, now, second, r)
        if hand is not None and self.bursting(hand) and self.may_change(second) and any(
                x is not hand and not self.bursting(x) and not self.empty(x) for x in self.arms["held"]):
            self.change_weapon(*push, "the level: on board, the other weapon (the one in hand bursts)", quick=True)
            return True
        if self.deck_hurt(*push, at):
            return True
        if self.fight_step(*push):
            d["fought"] = second
            if d["walk"] is not None:
                d["walk"]["held"], d["walk"]["best"] = 0, None
            return True
        if self.trigger_may_be_on or self.left_on:
            self.let_go(view, pad, now, "the fight on board is over")
        if d["called"] is not None and d["fought"] > d["called"]:
            d["calls"], d["called"] = 0, None   # (that call brought somebody)
        if self.load_step(*push, DECK_LOADED):
            return True
        if d["phase"] == "on the roof":
            if not self.whole() or second - max(self.last_hit(), d["roofed"]) < DECK_ROOF_REST:
                self.deck_face(*push, "face")
                return True
            d.update(phase="post", walk=None, roofed=second)
        if d["phase"] in ("post", "watch") and self.arm is not None and \
                second - max(d["fought"], self.last_hit()) >= DECK_ARMS and self.arm_step(*push):
            d.update(phase="post", walk=None)   # (one gone for is taken, or let be, before the unit turns back)
            return True
        if d["phase"] == "post":
            if self.deck_walk(*push, "post", at):
                return True
            d.update(phase="watch", **{"post at": second})
            d["note"]["posts"] += 1
        if d["phase"] == "call":
            return self.deck_call(*push, at)
        if d["phase"] == "down":
            return self.deck_down(*push, at)
        return self.deck_watch(*push, at)

    def last_hit(self):
        return self.hit_at if self.hit_at is not None else NEVER

    def whole(self):
        """Whether the unit's shield is full, or it has none."""
        return self.vital["shield"] >= LEVEL_SHIELD_FULL or self.vital["max shield"] <= 0.0

    def deck_hurt(self, view, pad, now, second, r, at):
        """Move a recently hit unit with a low shield toward cover.
        Return True when a retreat takes this step. Otherwise let ordinary deck actions continue.
        Below DECK_LOW, climb to the post without fighting because the crew below
        cannot see the upper floor. At or above DECK_LOW, seek the roof or shelter behind the wall
        if a roof route exists and the DECK_ROOF_AGAIN delay has passed."""
        d, v, lines = self.deck, self.vital, self.carrier["lines"]
        hurt = 0.0 < v["max shield"] and v["shield"] < LEVEL_SHIELD_LOW and second - self.last_hit() <= DECK_HIT
        if hurt and d["up"] is None and at[2] < DECK_LOW:
            self.end_fight("up the slope again", second, r)
            self._row(second, "on board: the shield is %.2f below: up the slope again" % v["shield"], r)
            d["note"]["ups"] += 1
            d.update(up=second, phase="post", walk=None, **{"foot at": None})
        if d["up"] is not None:
            if second - d["up"] < DECK_UP and self.deck_walk(view, pad, now, second, r, "post", at):
                return True
            d.update(up=None, phase="watch", **{"post at": second})
        if hurt and d["phase"] not in ("roof", "hide", "on the roof") and lines.get("roof") and at[2] >= DECK_LOW and \
                second - d["roofed"] >= DECK_ROOF_AGAIN:
            self.leave_post(second, r, at)
        if d["phase"] in ("roof", "hide"):
            if self.deck_walk(view, pad, now, second, r, d["phase"], at):
                return True
            d.update(phase="on the roof", roofed=second)
        return False

    def leave_post(self, second, r, at):
        """Go to the roof on the side with fewer crew near or above the post floor.
        Exclude crew near the center line. In a tie, favor the unit's side.
        Hide instead if the hide route ends within DECK_HIDE of the unit and a crew member at least
        DECK_HEAD high stands within DECK_PAST of the roof route. Both distances are horizontal."""
        d, lines, crew = self.deck, self.carrier["lines"], self.crew()
        near = [q for q in crew if q[2] >= DECK_LOW - CREW_BELOW_POST and abs(q[1]) >= CREW_OFF_CENTER]
        left = sum(1 for q in near if q[1] > 0.0)
        d.update(walk=None, side=1 if 2 * left < len(near) or 2 * left == len(near) and at[1] >= 0.0 else -1)
        hide = lines.get("hide") and flat(at, self.deck_places("hide", at)[-1]) <= DECK_HIDE and any(
            q[2] >= DECK_HEAD and off_line(q, [at] + self.deck_places("roof", at)) <= DECK_PAST for q in crew)
        d["phase"] = "hide" if hide else "roof"
        self.end_fight("out of sight" if hide else "to the roof", second, r)
        d["note"]["hides" if hide else "roofs"] += 1
        self._row(second, "on board: the shield is %.2f, %s" % (
            self.vital["shield"], "the way to the roof leads past one of the crew: behind the wall" if hide else
            "up to the roof"), r)

    def deck_watch(self, view, pad, now, second, r, at):
        """At the post, with nobody there: a weapon that lies near, the call down the slope, or down it. False once nothing
        is left to do on board."""
        d, c, push, crew = self.deck, self.carrier, (view, pad, now, second, r), self.crew()
        post = c["lines"]["post"][-1]
        if flat(at, post) > DECK_BACK or abs(at[2] - post[2]) > DECK_HIGH:
            d.update(phase="post", walk=None)
            return True
        quiet = second - max(d["since"], d["post at"], d["fought"], self.last_hit())
        if quiet >= DECK_ARMS_POST and self.arm_step(*push):
            d["post at"] = second               # (those who came up leave theirs)
            return True
        if quiet < DECK_QUIET:
            self.deck_face(*push, "face")
            return True
        below = sum(1 for q in crew if q[2] < DECK_LOW)
        if below and d["calls"] < DECK_CALLS and c["lines"].get("call") and c["lines"].get("foot"):
            self._row(second, "on board: quiet for %.0f s, %d of its crew below: the call down the slope (%d before)" % (
                quiet, below, d["calls"]), r)
            d.update(phase="call", walk=None, throws=None)
            return True
        if d["waits"] or crew:
            self._row(second, "on board: quiet for %.0f s, %d of its crew left: down to volume %d" % (
                quiet, len(crew), c["volume"]), r)
            d.update(phase="down", walk=None, **{"foot at": None})
            return True
        if quiet >= DECK_OVER:
            d["released"] = True
            self._row(second, "on board: nobody is left there and no script waits for volume %d: the walk's turn" % c["volume"], r)
            return False
        self.deck_face(*push, "face")
        return True

    def deck_call(self, view, pad, now, second, r, at):
        """The call down the slope: a grenade or two, or a shot."""
        d, push = self.deck, (view, pad, now, second, r)
        if d["throws"] is None:
            if self.deck_walk(*push, "call", at):
                return True
            d["throws"], d["threw"] = 0, NEVER
        if d["throws"] < (1 if not self.grenades or d["calls"] else DECK_THROWS):
            if second - d["threw"] < DECK_THROW_EVERY or self.deck_aim(*push, "foot"):
                return True
            d["throws"], d["threw"] = d["throws"] + 1, second
            d["note"]["throws"] += 1
            button, what = ("left-trigger", "a grenade") if self.grenades else ("right-trigger", "a shot")
            self._push(*push, "call", [("press", [button, "4t"])], "the level: on board, %s down the slope" % what, notes=2,
                       quick=True)
        elif second - d["threw"] >= DECK_THROWN:
            d.update(phase="post", walk=None, called=second, calls=d["calls"] + 1)
            d["note"]["calls"] += 1
        return True

    def deck_down(self, view, pad, now, second, r, at):
        """Down the slope, into the volume a script waits for, or to those of the crew that are left there."""
        d, push = self.deck, (view, pad, now, second, r)
        if self.current_way is not None and self.follow_way(*push):
            return True
        if d["foot at"] is None:
            # (no further than into the volume: it begins on the slope, between its walls)
            if not (d["waits"] and self.in_box_of_deck(r["unit center"])) and self.deck_walk(*push, "down", at):
                return True
            d.update(walk=None, **{"for wait": d["waits"], "foot at": second})
            d["note"]["downs"] += 1
        stood = second - d["foot at"]
        if d["waits"] and stood < DECK_BELOW:
            self.deck_face(*push, "foot")
            return True
        if self.crew() and not d["for wait"] and stood < DECK_HUNT_TIME and self.plan_hunt(second, r) or \
                self.current_way is not None:
            return True
        d.update(phase="post", walk=None, calls=0, called=None, **{"foot at": None})
        return True

    def in_box_of_deck(self, u):
        """Whether the unit at U is in the volume the object carries."""
        return volume_inside(u, *(self.carrier["box"]["volume " + k] for k in ("position", "forward", "up", "extents")))[0]

    # ---- the walks and the looks

    def deck_places(self, name, at):
        """Return the route for deck line NAME from the unit's position AT in deck coordinates.
        Mirror the roof and hide routes to the chosen side. To reach the post, come off
        the roof, reverse the route down the slope, or approach from the unit's side.
        All three approaches end at the same post."""
        lines, side = self.carrier["lines"], 1.0 if at[1] * self.carrier["lines"]["post"][0][1] >= 0.0 else -1.0
        if name in ("roof", "hide"):
            return [[x, y * self.deck.get("side", 1), z] for x, y, z in lines[name]]
        if name != "post":
            return [list(q) for q in lines[name]]
        down, end = [list(q) for q in lines["down"]], [list(lines["post"][-1])]
        if lines.get("off") and at[2] >= lines["off"][0][2] - ROOF_HEIGHT_MARGIN:
            return [list(q) for q in lines["off"]] + end            # (off the roof's front)
        on_slope = at[0] < down[1][0] and abs(at[1]) <= SLOPE_HALF_WIDTH
        if on_slope or at[2] < DECK_LOW - POST_FLOOR_DROP:
            return down[::-1] + end                                 # (up the slope again)
        return [[x, y * side, z] for x, y, z in lines["post"][:-1]] + end

    def join_line(self, name, at):
        """Return a new walk along deck line NAME with its starting point chosen from AT.
        Favor nearby points that the unit can climb to. Skip to the next point if the unit
        is already alongside the leg and closer to its end than the length of the leg."""
        places = self.deck_places(name, at)
        low = [j for j in range(len(places)) if places[j][2] - at[2] <= DECK_CLIMB] or range(len(places))
        k = min(low, key=lambda j: flat(at, places[j]) + 2.0 * abs(at[2] - places[j][2]))
        if k + 1 in low and flat(at, places[k + 1]) < flat(places[k], places[k + 1]) and \
                off_line(at, places[k:k + 2]) <= DECK_BESIDE:
            k += 1
        return {"name": name, "places": places, "at": k, "held": 0, "best": None}

    def deck_walk(self, view, pad, now, second, r, name, at):
        """One push along the deck line NAME; False at its end."""
        d, u = self.deck, r["unit center"]
        if d["walk"] is None or d["walk"]["name"] != name:
            d["walk"] = self.join_line(name, at)
        w = d["walk"]
        places = w["places"]
        while w["at"] < len(places) and flat(at, places[w["at"]]) <= DECK_AT and abs(at[2] - places[w["at"]][2]) <= DECK_HIGH:
            advance_waypoint(w)
        if w["at"] < len(places):
            left = flat(at, places[w["at"]])
            if w["best"] is None or left < w["best"] - DECK_MIN_GAIN:
                w["best"], w["held"] = left, 0
            else:
                w["held"] += 1
            if w["held"] >= DECK_LEFT:
                self._row(second, "on board: place %d of the way to the %s not come to, %.2f from it: on past it" % (
                    w["at"] + 1, name, left), r)
                d["note"]["passed over"] += 1
                advance_waypoint(w)
        if w["at"] >= len(places):
            d["walk"] = None
            return False
        goal, jump = from_node(self.carrier["matrix"], places[w["at"]]), w["held"] >= DECK_HELD
        left = flat(u, goal)
        reads = reads_for(left, max(self.pace(), DECK_RATE), LEVEL_SEARCH_READS)
        if at[2] - places[w["at"]][2] > DECK_HIGH:
            reads, jump = max(reads, DECK_DOWN), False
        self.walk_by(view, pad, now, second, r, angle_change(angles(r["direction"])[1], bearing(u, goal)), reads,
                     "the level: on board, to the %s, place %d of %d (%d reads%s, %.2f to it)" % (
                         name, w["at"] + 1, len(places), reads, " with a jump" if jump else "", left),
                     jump=0 if jump else None, off_way=True)
        return True

    def deck_face(self, view, pad, now, second, r, name):
        """Turn the view to the first place of the deck line NAME, and keep it there.
        Without such a line, turn it to the end of the "down" line."""
        place = (self.carrier["lines"].get(name) or self.carrier["lines"]["down"][-1:])[0]
        self.deck_aim(view, pad, now, second, r, name, 2.0 * DECK_AIM, place)

    def deck_aim(self, view, pad, now, second, r, name, most=DECK_AIM, place=None):
        """One push of the look stick toward the deck line NAME's place. False within MOST degrees on both axes.
        Without the look rule or view angles, turn only, by the usual fight tolerance."""
        point = from_node(self.carrier["matrix"], place or self.carrier["lines"][name][0])
        rule, own = self.look_rule(second), self.look_now()
        if rule is None or own is None:
            before = self.push
            self.turn_view(view, pad, now, second, r, point, "on board", "the %s" % name)
            return self.push is not before
        pitch, yaw = own
        side, up = aim_offsets(r["point"], point, yaw, pitch)
        if max(abs(side), abs(up)) <= most:
            return False
        v, push_seconds = rule.push(side, up, self.least_push(view))
        self.turns += 1
        self._push(view, pad, now, second, r, "aim", [
            ("stick", ["right"] + ["%.3f" % x for x in self.look_stick(view, v)]),
            ("stick", ["right", "0", "0"], "+%.3f" % push_seconds)],
            "the level: on board, the view to the %s (%.0f and %.0f degrees)" % (name, side, up), quick=True)
        return True
