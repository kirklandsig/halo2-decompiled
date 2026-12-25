"""port/winplay/player/switches.py: the switches the way file names: those a wait is for ("use"), and those beside a way that
have to be used before it leads on ("press").

The unit steps up to one, turns to it, holds the action button and stands for what comes of it."""

import math
import struct

from winplay.geometry import angles, flat, frame_to_world
from winplay.player.common import (
    LEVEL_SEARCH_READS, MACHINE_AT, OBJECT_MACHINE, USE_AT, USE_HOLD, USE_PITCH, USE_WAIT)
from winplay.player.pushes import held, reads_for

USE_NEAR, USE_RISE = 1.6, 1.0   # a switch is used from no further, flat and in height
USE_TRIES, USE_REST = 4, 60.0   # so many presses for each one in reach, then the wait's other steps for so long
# a "press" line's switch was used when something it may set going, a switch or a machine that is no door, so near it has
# moved by so much of its whole way; after so many presses without that the way goes on all the same
OBJECT_SWITCH = 8
PRESS_ROUND, PRESS_MOVED, PRESS_MOST = 14.0, 0.01, 6
PRESS_BACK = 1.0                # a unit this far from the way's place beside the switch goes back to it
OTHER_WAYS = 12                 # so often in a life the way to a volume is changed for another at a shut door


class Switches:
    """The switches used, and the file's other ways where a door stays shut."""

    def fresh(self):
        self.switched = []              # each one's note
        Switches.anew(self)

    def anew(self):
        """What is kept only until the level is set back."""
        self.pressed = set()            # the "press" lines' switches used since the last set back
        self.other_ways = {}            # a volume: how often its way was changed for another

    def use_step(self, view, pad, now, second, r):
        """One step at the switches of the wait gone for; False when there is none in reach, or nothing to do."""
        u = r["unit centre"]
        near = [q for q in (frame_to_world(self.frame, p) for p in self.rules("uses").get(self.index, ()))
                if flat(u, q) <= USE_NEAR and abs(u[2] - q[2]) <= USE_RISE]
        return bool(near) and self.work_switch(view, pad, now, second, r, near, self.hop.setdefault(
            "uses", {"presses": 0, "nearer": 0, "last": None}))

    def work_switch(self, view, pad, now, second, r, near, note):
        """One step at the switches NEAR (their places), counted in NOTE. False once each has had its presses, for USE_REST
        seconds."""
        if note["last"] is not None and second - note["last"] < USE_WAIT:
            return True
        if note["presses"] >= USE_TRIES * len(near):
            if second - note["last"] < USE_REST:
                return False
            note["presses"] = note["nearer"] = 0
        at = near[note["presses"] // USE_TRIES]
        away, turned = flat(r["unit centre"], at), self.turns
        self.turn_view(view, pad, now, second, r, at, "at a switch", "the switch")
        if self.turns != turned:
            return True
        tilt = math.degrees(math.atan2(at[2] - r["point"][2], max(away, 0.3))) - angles(r["direction"])[0]
        if abs(tilt) > USE_PITCH:
            self.tilt(view, pad, now, second, r, tilt)
        elif away > USE_AT and note["nearer"] < USE_TRIES:
            note["nearer"] += 1
            reads = reads_for(away - USE_AT + 0.1, max(self.walk_rate, 0.01), LEVEL_SEARCH_READS)
            self._push(view, pad, now, second, r, "walk", held("left", ["0", "1"], reads),
                       "the level: up to a switch %.2f away (%d reads)" % (away, reads), reads=reads)
        else:
            note["presses"] += 1
            note["last"] = round(second, 1)
            self._push(view, pad, now, second, r, "switch", [("press", ["x-button", "%dr" % USE_HOLD])],
                       "the level: the switch used, %.2f away (the action button, %d reads)" % (away, USE_HOLD), notes=2)
        return True

    def moved_by(self, at):
        """The level's switches and machines, but for its doors, near the place AT: {object index: how far it is on its way,
        0 to 1}."""
        w, got = self.watcher, {}
        if w is None or getattr(w, "mem", None) is None or not hasattr(w, "objects"):
            return got
        for index, kind, obj in w.objects((OBJECT_MACHINE, OBJECT_SWITCH)):
            raw = w.read_at(obj, MACHINE_AT["open"] + 4)
            if raw is None or index in self.door_places and kind == OBJECT_MACHINE:
                continue
            centre, (on,) = struct.unpack_from("<3f", raw, MACHINE_AT["centre"]), struct.unpack_from("<f", raw, MACHINE_AT["open"])
            if math.dist(centre, at) <= PRESS_ROUND and on == on and abs(on) < 1e3:
                got[index] = on
        return got

    def press_step(self, view, pad, now, second, r):
        """One step at a switch beside the way walked; False when there is nothing to do at one."""
        k, u = self.kept, r["unit centre"]
        for j, at in sorted((k.get("presses") or {}).items()):
            if at in self.pressed or j >= k["at"]:
                continue
            if flat(u, at) > USE_NEAR or abs(u[2] - at[2]) > USE_RISE:
                # (a fight or a weapon took the unit from it, or the way was joined past it)
                if j != k.get("press back"):
                    k["press back"], k["at"], k["fails"] = j, j, 0
                    self._row(second, "back to place %d of the way, for the switch beside it" % (j + 1), r)
                    return False
                if flat(u, k["places"][j]) > PRESS_BACK:
                    k["at"] = min(k["at"], j)
                    return False
            note, on = self.press_note(k, at, second), self.moved_by(at)
            note.setdefault("was", on)
            moved = [i for i, share in on.items() if i in note["was"] and abs(share - note["was"][i]) > PRESS_MOVED]
            if note["presses"] and moved or note["presses"] >= PRESS_MOST:
                note["moved"] = moved[:4]
                self.pressed.add(at)
                k["fails"] = k["stuck"] = k["tries"] = 0
                self._row(second, "the switch beside the way was used %d time%s: %s" % (
                    note["presses"], "" if note["presses"] == 1 else "s", "; ".join("object %d went from %.2f to %.2f" % (
                        i, note["was"][i], on[i]) for i in moved[:4]) or "nothing near it has moved, the way goes on"), r)
                continue
            if self.work_switch(view, pad, now, second, r, [at], note):
                return True
            note["presses"] = PRESS_MOST
        return False

    def press_note(self, k, at, second):
        """The note of the switch at AT beside the way K."""
        note = k.get("press note")
        if note is None or note["at"] != at:
            note = k["press note"] = {"at": at, "presses": 0, "nearer": 0, "last": None, "from": round(second, 1), "moved": None}
            self.switched.append({"volume": k["volume"], "place": self.frame_place(at), "run second": note["from"],
                                 "note": note})
        return note

    def other_way(self, vol, shut, second, r):
        """At the door SHUT, which stays so, the next of the file's "or" ways to volume VOL is begun; False with none."""
        others = self.rules("ors").get(vol)
        if not others or self.other_ways.get(vol, 0) >= OTHER_WAYS:
            return False
        self.other_ways[vol] = self.other_ways.get(vol, 0) + 1
        self.shut_out.pop(vol, None)
        self.end_way("a door on it (object %d) stays shut, and the file has another way" % shut["index"], second, r)
        others.append(self.ways["ways"][vol])
        self.ways["ways"][vol] = others.pop(0)
        self.begin_way(vol, (self.box or {}).get("volume count"), second, r)
        return self.kept is not None
