"""port/winplay/player/stands.py: where the unit stands, and where it looks, while the level goes on by itself.

After a passed wait its script goes on, and the player stands where the wait passed: the game moves only what is in the parts
of the level the players can see. The way file may name a better place to stand at, or one to look at. A wait can also ask
the player to be out of a box, or for the end of a squad that nobody is in sight of."""

import math

from winplay.geometry import angles, bearing, flat, frame_to_world, off
from winplay.player.common import (
    LEVEL_FIGHT_AIM, LEVEL_FIGHT_RANGE, LEVEL_LIVING, LEVEL_SLEEP_UNTIL, WAY_AT, WAY_HIGH, WAY_JOIN)
from winplay.player.pushes import held, reads_for
from winplay.player.scripts_read import expr_calls

# a long stand looks round: after so many seconds the view turns so many degrees, every so many seconds. What the level moves
# may be waiting to be seen
LEVEL_STAND_LOOK, STAND_LOOK_EVERY, STAND_TURN = 75.0, 20.0, 40.0
STAND_TURN_READS = 12           # the most reads of one such turn
STAND_PUSHES = 6                # pushes at the most toward a stand place
STOOD_KEPT = 40                 # the stand places the report keeps
EDGE_STAND_FAR, EDGE_STAND_READS = 9.0, 8   # a stand place beside an edge is gone back to from so far, by so long a push
OUT_NEAR = 2.0                  # out of a box: no nearer its side than this
OUT_MOST = 900.0                # seconds stood out of one
# An enemy behind something kills with one stroke as the unit comes round the corner. So on a way to one, with one so near on
# this floor and out of sight, the unit stands with the view on it and lets it come, so long and so often for each
AMBUSH_NEAR, AMBUSH_HIGH, AMBUSH_FOR, AMBUSH_TIMES = 4.5, 1.5, 6.0, 2


class Stands:
    """The stands, the turns of the view in them, and who is waited for."""

    out_there = False           # whether the way out of a box was walked to its end

    def fresh(self):
        self.stand_place, self.stood_notes = None, []   # the way file's place walked to now; each one's note
        self.looked_at = 0.0                    # when the view was last turned to look round
        self.out_since = None                   # since when the unit has stood out of a box
        Stands.anew(self)

    def anew(self):
        """What is kept only until the level is set back."""
        self.ambush, self.ambushed = None, {}   # the hidden enemy that is let come; how often each was
        self.nobody_from, self.nobody_for = None, None  # since when a stand for the living has found nobody; its script

    # ---- a squad's end

    @staticmethod
    def for_the_living(threads, script=None):
        """Whether a script (the one numbered SCRIPT, or any) waits for a count of the living."""
        return any(LEVEL_SLEEP_UNTIL in chain and expr and expr_calls(expr) & set(LEVEL_LIVING)
                   for _, number, _, expr, _, chain in threads or [] if script is None or number == script)

    def stand_for_living(self, threads, second, r):
        """With no wait to go for, a stand for a script that waits for a squad's end; first for one seen at a volume the
        player has passed."""
        went, found = [v for _, v in self.passed], []
        for script in [t[1] for t in threads if self.for_the_living([t])]:
            seen = [v for w in self.waits if w["script"] == script for v in w["volumes"] if v in went]
            found.append((0 if seen else 1, script, seen[-1] if seen else None))
        if not found:
            return
        _, script, vol = min(found, key=lambda f: f[:2])
        if vol is not None and (script, vol) not in self.passed:
            self.passed.append((script, vol))
        self.stand_for, self.stand_doing = [script, second], None
        self._row(second, "no wait near to go for, and script %d%s waits for a squad's end: standing for it" % (
            script, "" if vol is None else ", at volume %d's wait before," % vol), r)

    def count_saved(self, threads, tests, second, r):
        """After a set back, or from a save, the waits passed before it are not known, and the way on after one begins only
        once it has passed. So a volume with a way on, whose box holds the unit and that no script waits for, is counted as
        passed by a script that waits for a squad's end; True when one is."""
        on = self.rules("onwards")
        u = r.get("unit centre") if r else None
        script = next((t[1] for t in threads or [] if self.for_the_living([t])), None)
        if self.passed or u is None or script is None:
            return False
        for vol in sorted(on):
            if vol in [v for _, v in tests or []] or not self.in_box(vol, u):
                continue
            self.passed.append((script, vol))
            self.stand_for, self.stand_doing = [script, second], None
            self._row(second, "in volume %d's box with no script waiting for it: the save had passed that wait; standing for "
                              "script %d, which waits for a squad's end" % (vol, script), r)
            return True
        return False

    def note_nobody(self, second, threads):
        """Since when a stand for the living has found nobody."""
        script = self.stand_for[0] if self.stand_for is not None else None
        if script is None or self.target is not None or not self.for_the_living(threads, script) or self.flight_waited():
            self.nobody_from, self.nobody_for = None, None
            return
        busy = any(one is not None for one in (self.fight, self.ambush, self.retreat, self.back_rest, self.fetch)) or \
            self.kept is not None and self.kept["volume"] is None or \
            None not in (self.hit_at, self.nobody_from) and self.hit_at > self.nobody_from or \
            any(self.enemy(o) and o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.others)
        if self.nobody_from is None or self.nobody_for != script or busy:
            self.nobody_from, self.nobody_for = second, script

    def nobody(self, second):
        """The seconds such a stand has found nobody; 0 in none."""
        return 0.0 if self.nobody_from is None else second - self.nobody_from

    # ---- the way file's places to stand at

    def begin_stand_place(self, vol, count, second):
        """The way file's stand place for the wait of volume VOL, which has just passed."""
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
        if r is not None and r.get("unit centre") is not None:
            note["left"] = round(flat(r["unit centre"], s["place"]), 2)
        self._row(second, "the way file's stand place after volume %d: %s%s" % (
            s["volume"], why, "" if note["left"] is None else " (%.2f from it)" % note["left"]), r)

    def stand_walk(self, view, pad, now, second, r):
        """One push toward the stand place; False when none was made: the unit is there, or cannot get there."""
        s, u = self.stand_place, r.get("unit centre")
        if s is None or u is None:
            return False
        goal, note = s["place"], s["note"]
        left = flat(u, goal)
        note["from"] = round(left, 2) if note["from"] is None else note["from"]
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
        """While nothing is asked for, or only waits that are too early: whether the unit stays at the stand place of the
        wait that passed last, where the way file says that there are edges beside it (its "edges" line); a push back to it
        when it is off it. Its height does not count on a floor that moves, nor in that wait's box, which may be a whole
        shaft: a lift's plate goes down with the unit, and fights on it carry the unit to its rim."""
        if not self.ways or self.ways_off or self.frame is None:
            return False
        u, edged = r["unit centre"], [v for v in self.ways["stands"] if v in self.ways["edges"]]
        # (a run from a save made there has seen no wait pass: the one in whose box the unit stands)
        vol = self.passed[-1][1] if self.passed else next((v for v in edged if self.in_box(v, u)), None)
        if vol not in edged or vol in self.ways["onwards"]:
            return False
        goal = frame_to_world(self.frame, self.ways["stands"][vol])
        left = flat(u, goal)
        if left > EDGE_STAND_FAR or abs(u[2] - goal[2]) > WAY_HIGH and not self.riding(u, second) and not self.in_box(vol, u):
            return False
        if left > WAY_AT:
            self.walk_to(view, pad, now, second, r, goal,
                         "the level: back to the stand place after volume %d, {left} away ({reads})" % vol,
                         most=EDGE_STAND_READS)
        elif not self.look_there(view, pad, now, second, r, [vol]):
            self.look_round(view, pad, now, second, r, self.hunt["since"] if self.hunt is not None else second)
        return True

    # ---- the view

    def turn_view(self, view, pad, now, second, r, point, doing, words):
        """One turn of a standing unit's view toward POINT, unless it is on it."""
        want = off(angles(r["direction"])[1], bearing(r["unit centre"], point))
        if abs(want) > LEVEL_FIGHT_AIM:
            reads = reads_for(abs(want), max(self.turn_rate, 0.5), STAND_TURN_READS)
            self.look_push(view, pad, now, second, r, want, reads, "the level: %s, a turn %s %d reads (%.0f degrees to %s)" % (
                doing, "left" if want > 0 else "right", reads, abs(want), words))

    def look_push(self, view, pad, now, second, r, want, reads, words):
        self.turns += 1
        x = (-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect
        self._push(view, pad, now, second, r, "turn", held("right", ["%.2f" % x, "0"], reads), words, reads=reads, want=want)

    def look_there(self, view, pad, now, second, r, vols):
        """The view kept on the place a "look" line names for one of the volumes VOLS, for some doors open only to a player
        who looks at them; False with no such line."""
        looks = self.rules("looks")
        vol = next((v for v in vols if v in looks), None)
        if vol is None:
            return False
        self.turn_view(view, pad, now, second, r, frame_to_world(self.frame, looks[vol]), "standing", "the place to look at")
        return True

    def look_round(self, view, pad, now, second, r, since=None):
        """A long stand's look round. SINCE: when it began, for one that is for no script."""
        since = self.stand_for[1] if since is None else since
        if second - since < LEVEL_STAND_LOOK or second - max(since, self.looked_at) < STAND_LOOK_EVERY:
            return
        self.looked_at = second
        if self.stands and self.stands[-1]["to"] is None:
            self.stands[-1]["looks"] = self.stands[-1].get("looks", 0) + 1
        reads = reads_for(STAND_TURN, max(self.turn_rate, 0.5), STAND_TURN_READS)
        self.look_push(view, pad, now, second, r, -STAND_TURN, reads,
                       "the level: standing, a look round (a turn right %d reads)" % reads)

    def ambush_step(self, view, pad, now, second, r):
        """On a way to an enemy, with one close by that cannot be seen: whether the unit stands and lets it come."""
        k = self.kept
        if k is None or k["volume"] is not None or r.get("unit centre") is None or self.vital is None or \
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
        """Out by the way file's way to its end, or by the box's nearest side; then the unit stands there."""
        if self.retreat_step(view, pad, now, second, r):
            return
        if self.kept is not None:
            note = self.kept["note"]
            if self.follow_way(view, pad, now, second, r):
                return
            self.out_there = note.get("ended") == "walked to its end"
        if inside:
            self.walk_to(view, pad, now, second, r, self.out_by_side(r["unit centre"], local),
                         "the level: out of volume %d ({reads}, {left} to its side)" % self.index, least=2)
            return
        extents = self.extents
        away = math.hypot(max(0.0, -local[0], local[0] - extents[0]), max(0.0, -local[1], local[1] - extents[1]))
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
        """A step past the nearest of the box's four sides."""
        x, y = (-at if at < size - at else size - at for at, size in zip(local[:2], self.extents))
        x, y = (x + math.copysign(0.6, x), 0.0) if abs(x) < abs(y) else (0.0, y + math.copysign(0.6, y))
        forward = self.box["volume forward"]
        n = math.hypot(forward[0], forward[1]) or 1.0
        return [u[0] + (x * forward[0] - y * forward[1]) / n, u[1] + (x * forward[1] + y * forward[0]) / n]
