"""port/winplay/player/switches.py: operate switches and try alternate routes from the way file.

A "use" line names a switch for the current volume wait. A "press" line names one to operate along the way.
The unit faces the switch, steps closer if necessary, holds the action button and waits for a response.

If a door stays shut, other_way() tries the next route an "or" line supplies for the same volume."""

import math
import struct

from winplay.geometry import flat, frame_to_world
from winplay.player.common import (
    DEVICE_TYPE, LEVEL_SEARCH_READS, MACHINE_AT, OBJECT_MACHINE, USE_AT, USE_HOLD, USE_PITCH, USE_WAIT)
from winplay.player.pushes import held, reads_for
from winplay.player.riding import VECTOR3
from winplay.player.steering import WALK_RATE_MIN

USE_NEAR, USE_RISE = 1.6, 1.0   # horizontal and vertical reach of a switch
USE_MARGIN = 0.1                # aim this far inside USE_AT when stepping closer
USE_TRIES, USE_REST = 4, 60.0   # presses per switch, and steps nearer in a round; seconds from the last press to a new round
# For a "press" line, look within PRESS_ROUND for a switch or a machine other than a door.
# A change greater than PRESS_MOVED in its position counts as a response.
PRESS_ROUND, PRESS_MOVED = 14.0, 0.01
TRAVEL_FRACTION = struct.Struct("<f")
TRAVEL_LIMIT = 1e3              # reject travel fractions of this magnitude or greater as invalid readings
PRESS_MOVES_KEPT = 4            # first objects whose movement the report and log describe
PRESS_BACK = 1.0                # on a repeated miss, go back if farther than this from the waypoint
OTHER_WAYS = 12                 # so often in a life the way to a volume is changed for another at a shut door


class Switches:
    """The switches used, and the file's other ways where a door stays shut."""

    def fresh(self):
        self.switched = []              # each one's note
        Switches.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.pressed = set()            # the "press" lines' switches used since the last set back
        self.other_ways = {}            # a volume: how often its way was changed for another

    def use_step(self, view, pad, now, second, r):
        """One step at the switches of the wait gone for; False when there is none in reach, or nothing to do."""
        u = r["unit centre"]
        near = [q for q in (frame_to_world(self.frame, p) for p in self.rules("uses").get(self.index, ()))
                if flat(u, q) <= USE_NEAR and abs(u[2] - q[2]) <= USE_RISE]
        return bool(near) and self.work_switch(view, pad, now, second, r, near, self.trip.setdefault(
            "uses", {"presses": 0, "nearer": 0, "last": None}))

    def work_switch(self, view, pad, now, second, r, near, note):
        """Try the switch positions in NEAR in order, recording attempts in NOTE.
        Return True while acting or waiting for a response. Return False during the rest before another round."""
        if note["last"] is not None and second - note["last"] < USE_WAIT:
            return True
        if note["presses"] >= USE_TRIES * len(near):
            if second - note["last"] < USE_REST:
                return False
            note["presses"] = note["nearer"] = 0
        at = near[note["presses"] // USE_TRIES]
        away = flat(r["unit centre"], at)
        tilt = self.turn_and_pitch((view, pad, now, second, r), at, away, "at a switch", "the switch")
        if tilt is None:
            return True
        if abs(tilt) > USE_PITCH:
            self.tilt(view, pad, now, second, r, tilt)
        elif away > USE_AT and note["nearer"] < USE_TRIES:
            note["nearer"] += 1
            reads = reads_for(away - USE_AT + USE_MARGIN, max(self.walk_rate, WALK_RATE_MIN), LEVEL_SEARCH_READS)
            self._push(view, pad, now, second, r, "walk", held("left", ["0", "1"], reads),
                       "the level: up to a switch %.2f away (%d reads)" % (away, reads), reads=reads)
        else:
            note["presses"] += 1
            note["last"] = round(second, 1)
            self._push(view, pad, now, second, r, "switch", [("press", ["x-button", "%dr" % USE_HOLD])],
                       "the level: the switch used, %.2f away (the action button, %d reads)" % (away, USE_HOLD), notes=2)
        return True

    def travel_near(self, at):
        """Return each nearby switch or machine's current travel fraction by object index. Exclude known doors."""
        w, got = self.program(), {}
        if w is None:
            return got
        for index, kind, obj in w.objects((OBJECT_MACHINE, DEVICE_TYPE)):
            raw = w.read_at(obj, MACHINE_AT["open"] + TRAVEL_FRACTION.size)
            if raw is None or index in self.door_places and kind == OBJECT_MACHINE:
                continue
            centre = VECTOR3.unpack_from(raw, MACHINE_AT["centre"])
            travel, = TRAVEL_FRACTION.unpack_from(raw, MACHINE_AT["open"])
            if math.dist(centre, at) <= PRESS_ROUND and abs(travel) < TRAVEL_LIMIT:
                got[index] = travel
        return got

    def press_step(self, view, pad, now, second, r):
        """Tries to operate unpressed switches beside places earlier than the current place on the way.
        Returns True while working a switch and False to resume walking, possibly back to a missed switch."""
        k, u = self.current_way, r["unit centre"]
        for j, at in sorted((k.get("presses") or {}).items()):
            if at in self.pressed or j >= k["at"]:
                continue
            # This asks whether the switch is out of reach, the reverse of the test in use_step(). An unreadable distance
            # (NaN) fails either test, so here the unit works the switch and does not walk back.
            if flat(u, at) > USE_NEAR or abs(u[2] - at[2]) > USE_RISE:
                # (a fight or a weapon took the unit from it, or the way was joined past it)
                if j != k.get("press back"):
                    k["press back"], k["at"], k["fails"] = j, j, 0
                    self._row(second, "back to place %d of the way, for the switch beside it" % (j + 1), r)
                    return False
                if flat(u, k["places"][j]) > PRESS_BACK:
                    k["at"] = j
                    return False
            note = self.press_note(k, at, second)
            travel = self.travel_near(at)
            before = note.setdefault("was", travel)
            moved = [i for i, share in travel.items() if i in before and abs(share - before[i]) > PRESS_MOVED]
            if note["presses"] and moved or note["over"]:
                note["moved"] = moved[:PRESS_MOVES_KEPT]
                self.pressed.add(at)
                k["fails"] = k["stuck"] = k["tries"] = 0
                self._row(second, "the switch beside the way was used %d time%s: %s" % (
                    note["presses"], "" if note["presses"] == 1 else "s", "; ".join("object %d went from %.2f to %.2f" % (
                        i, before[i], travel[i]) for i in note["moved"]) or
                    "nothing near it has moved, the way goes on"), r)
                continue
            if self.work_switch(view, pad, now, second, r, [at], note):
                return True
            # A roadside switch gets one round of attempts. The next check completes it.
            note["over"] = True
        return False

    def press_note(self, k, at, second):
        """The note of the switch at AT beside the way K."""
        note = k.get("press note")
        if note is None or note["at"] != at:
            note = k["press note"] = {
                "at": at, "presses": 0, "nearer": 0, "last": None, "from": round(second, 1), "moved": None, "over": False}
            self.switched.append({"volume": k["volume"], "place": self.frame_place(at), "run second": note["from"],
                                 "note": note})
        return note

    def other_way(self, vol, shut, second, r):
        """Try the next "or" way to VOL when door SHUT stays closed. The old way ends even if joining fails.
        Return True if the unit joins another way."""
        others = self.rules("ors").get(vol)
        if not others or self.other_ways.get(vol, 0) >= OTHER_WAYS:
            return False
        self.other_ways[vol] = self.other_ways.get(vol, 0) + 1
        self.shut_out.pop(vol, None)
        self.end_way("a door on it (object %d) stays shut, and the file has another way" % shut["index"], second, r)
        self.swap_way(vol, 0)
        self.begin_way(vol, (self.box or {}).get("volume count"), second, r)
        return self.current_way is not None
