"""port/play/second.py: the second player of a campaign for two on one copy, beside drive.py's first one.

It walks after the first player on the second gamepad, over the places that one has walked, comes right up to it where it
stands, and does nothing else: it never shoots, takes or turns. So a run shows what the game does with a player who is
only there: where a door or a lift waits for both, where the level's scripts bring one along, and how one that has
fallen comes back beside the other. drive.py calls look() at each sample and puts the lines it gives into the run's script.
"""

import math
import struct

INDEX = "unit2=g_player_records->0x44->0x248"       # the second player's unit (a player's record is 0x21c bytes)
OBJECT = "g_object_headers->0x44->8+[unit2&0xffff]*12->"
PLACE, FACING = OBJECT + "0x64:float3", OBJECT + "0x18c:float3"
READS = [INDEX, PLACE, FACING]

NEAR, STEP, REACHED = 2.5, 0.6, 0.7     # so near the first player it stands; the trail's places; so near one of them counts as there
LEVEL = 0.5                             # and no more over or under it: a ramp can turn back over its own foot
PUT = 6.0                               # a player that far from where the last look saw it was put there
CLOSE, WAITS = 0.9, 60                  # so near one that has stood for so many ticks: some doors and lifts wait until both are in a volume
HELD, HOP = 45, 60                      # ticks with no way made before a jump, and from one jump to the next
ASIDE, TURN = 120, 24                   # ticks with none before a step aside, and the ticks of the first one
SIDES = 6                               # so many of them, and the trail's next places are taken


def triple(v):
    """A place or a direction read whole (link.py gives its twelve bytes), or None."""
    if isinstance(v, (bytes, bytearray)) and len(v) == 12:
        v = struct.unpack("<3f", v)
    return tuple(map(float, v)) if isinstance(v, (tuple, list)) and len(v) == 3 and all(map(math.isfinite, v)) else None


class Second:
    def __init__(self, send, log):
        self.send, self.log = send, log
        self.trail, self.last, self.first, self.own, self.stick = [], None, None, None, (0.0, 0.0)
        self.toward, self.moved, self.sides, self.held_on, self.aside, self.hopped = None, (0.0, 0), 0, None, (0, 0.0), -1000
        self.stands = None              # where the first player stands, and since which tick
        self.gone, self.falls, self.puts, self.far, self.told = None, 0, 0, 0.0, None

    def push(self, x, y, more=()):
        """The stick, sent only when it changes: what the game holds stays until then."""
        if (x, y) != self.stick or more:
            self.stick = x, y
            self.send(["+0 pad 2 stick left %.2f %.2f" % (x, y)] + list(more))

    def look(self, seconds, tick, reads, first, plays=True, close=True):
        """One look: the first player's place (None: it has no unit), whether anybody plays (no scene, no menu), and whether it may
        come right up to a first one that stands (not in the way of one that feels for its way step by step)."""
        unit, at, faces = reads.get(INDEX), triple(reads.get(PLACE)), triple(reads.get(FACING))
        if tick is None or not isinstance(unit, int):
            return
        back = self.told is not None and tick < self.told - 50
        if back:
            # (the level begins anew or was set back: the trail lies ahead of the players now, and whoever had fallen has a unit again)
            self.trail, self.last, self.first, self.own, self.gone, self.toward, self.aside, self.hopped = [], None, None, None, None, None, (0, 0.0), -1000
        self.told = tick
        if unit & 0xffffffff == 0xffffffff or at is None:
            if self.own is not None:
                self.gone, self.own, self.toward = tick, None, None
                self.falls += 1
                self.log("%.1f s t%d: the second player has no unit (%d so far)" % (seconds, tick, self.falls))
            self.push(0.0, 0.0)
            return
        if self.own is None:
            self.log("%.1f s t%d: the second player has a unit%s%s" % (
                seconds, tick, ", the level begun or set back" if back else "" if self.gone is None else ", %d ticks after it had none" % (tick - self.gone),
                "" if first is None else ", %.1f from the first" % math.dist(at, first)))
        elif math.dist(at, self.own) > PUT:
            self.puts += 1
            self.log("%.1f s t%d: the second player was put %.0f away%s" % (
                seconds, tick, math.dist(at, self.own), "" if first is None else ", %.1f from the first" % math.dist(at, first)))
            self.trail = [] if first is not None and math.dist(at, first) < PUT else self.trail
        self.own = at
        if first is None:
            self.push(0.0, 0.0)
            return
        if self.first is not None and math.dist(first, self.first) > PUT:
            self.trail, self.last = [], None    # (nobody walked between the two places)
        self.first = first
        if self.stands is None or tick < self.stands[1] or math.dist(first, self.stands[0]) > 1.0:
            self.stands = first, tick
        if self.last is None or math.dist(first, self.last) >= STEP:
            self.trail.append(first)
            self.last = first
        away = math.dist(at, first)
        self.far = max(self.far, away)
        came = [i for i, p in enumerate(self.trail) if math.dist(at[:2], p[:2]) < REACHED and abs(at[2] - p[2]) < LEVEL]
        if came:
            del self.trail[:came[-1] + 1]       # (come to is done with, however the unit is pushed about)
        if not plays or faces is None or away < (CLOSE if close and tick - self.stands[1] > WAITS else NEAR):
            self.toward = None
            self.push(0.0, 0.0)
            return
        ahead = self.trail[0] if self.trail else first
        dx, dy = ahead[0] - at[0], ahead[1] - at[1]
        n, m = math.hypot(dx, dy), math.hypot(faces[0], faces[1])
        if n < 1e-3 or m < 1e-3:
            self.push(0.0, 0.0)
            return
        fx, fy = faces[0] / m, faces[1] / m
        # (forward is along the view, right a quarter turn to its right; a tenth is fine enough, and spares the script a line a look)
        x, y = round((dx * fy - dy * fx) / n, 1) + 0.0, round((dx * fx + dy * fy) / n, 1) + 0.0
        # (held: no nearer to that place for so long, whatever it did meanwhile; the steps aside are counted until it has come to the place it was held before)
        if ahead != self.toward or n < self.moved[0] - 0.3:
            self.toward, self.moved = ahead, (n, tick)
        if self.held_on != ahead:
            self.sides = 0
        held, more = tick - self.moved[1], []
        if held > (2 * TURN if self.sides else ASIDE) and tick >= self.aside[0] + 2 * TURN:
            here = next((i for i, p in enumerate(self.trail) if abs(p[2] - at[2]) < LEVEL), None) if self.sides >= 2 and abs(ahead[2] - at[2]) > 1.0 else None
            if here:
                # (fallen off beside a ramp, say, onto the floor it leads to: on where the trail comes to this height)
                del self.trail[:here]
            elif self.sides >= SIDES and len(self.trail) > 1:
                self.log("%.1f s t%d: the second player is held at (%.2f %.2f %.2f) before (%.2f %.2f %.2f): on to the trail's next places" % (
                    (seconds, tick) + at + tuple(ahead)))
                del self.trail[:min(3, len(self.trail) - 1)]
            else:
                # (to one side, on, to the other side for longer, on)
                self.held_on, self.sides = ahead, self.sides + 1
                self.aside = tick + TURN * ((self.sides + 1) // 2), 1.0 if self.sides % 2 else -1.0
        if tick < self.aside[0]:
            x, y = round(y * self.aside[1], 1) + 0.0, round(-x * self.aside[1], 1) + 0.0
        elif held > HELD and tick - self.hopped > HOP:
            self.hopped, more = tick, ["+0 pad 2 tap a-button"]
        self.push(x, y, more)

    def words(self):
        """For the log's status line."""
        return "the second player: %s, %d falls, put %d times, %.0f away at the most" % (
            "no unit" if self.own is None else "at (%.2f %.2f %.2f)" % self.own, self.falls, self.puts, self.far)
