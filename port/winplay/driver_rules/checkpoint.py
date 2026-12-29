"""port/winplay/driver_rules/checkpoint.py: what the unit does while the game waits to make a checkpoint.

A level's script asks for a checkpoint once, as a rule when the player comes into a room, and the game then has eight seconds
to make it: it looks three times a second, and three looks in a row have to find the player safe
(checkpoint_sequence.cpp). An enemy close by is in the way, one farther off that saw the player lately, and one farther
still that is after the player (ai.cpp). When the time is over the request is gone for good: a unit that walks on into
such a room, or fights at its door, gets none, and each of its lives begins before the room again.

So the unit stops for a pending request when it can spare the time and stop safely. If nobody is in the way at first,
it stands where it is. If someone gets in the way, it looks back along its trail for the place farthest from the
nearest enemy that it can reach in time. It keeps retreating even if the way clears. It goes on if waiting no longer
helps. After a retreat it goes forward again.
Some requests have no end. One of those is no reason to stand for longer, or to go back a second time: whoever is still in the
way by then has to be beaten.
On a car that carries it the places it came by are in the air behind the car: they are forgotten, and it stops for nothing.
"""

import collections
import math

from winplay.driver_rules import Rule, at_arm, goal_now, leave_fight, stand_still, step_at
from winplay.driver_rules.arms import forget_trail
from winplay.geometry import flat

# what is read of the game's request
STAGE = "g_checkpoint_sequence_globals"         # whether the game waits: one of WAITING if it does
WAITING = (1, 2)                                # 2: it waits for as long as it takes
SINCE = "g_checkpoint_sequence_globals+0x8"     # the tick the request was made at
HOLDS = "g_checkpoint_sequence_globals+0x10"    # the object that held it back at the game's last look, or NOBODY
NOBODY = 0xffffffff
REQUEST_READS = (STAGE, SINCE, HOLDS)
Request = collections.namedtuple("Request", "stage since holder", defaults=(None, None, None))     # as they are read

# the game's own times, in ticks of a thirtieth of a second
REQUEST_LASTS = 240             # a request's; the unit stops no longer for one without an end
COOLDOWN = 300                  # no checkpoint is made so soon after another
NEXT_LOOK = 12                  # the game has looked again after so many
THREE_LOOKS = 35                # and three times within so many

# who is in the way: an enemy as near as this,
NEAR_ANYHOW = 4.3               # whatever it does
NEAR_AND_SAW = 12.3             # if it saw the unit not long ago
SAW_TICKS = 95                  # (that is within so many ticks)
NEAR_AND_SEES = 15.3            # if it sees the unit now

# the stop, and the way back along the trail
STOP_STEPS = (None, "stand", "keep", "wait")    # it stops at these steps of a level's list, not on a ship or at a car,
BUSY = ("seat", "ride", "restored", "retreat")  # not while the driver's state has one of these,
SHIELD_LOW = 0.35               # and not with less of its shield than this: a depleted shield holds up the save
PENDING_GRACE = 5               # extra ticks for the pending move to finish before the next retreat step
BACK_SPEED = 0.06               # how far it walks back in a tick
TRAIL_BESIDE = 1.2              # places of the trail so near each other are beside each other
WORTH_FARTHER = 1.0             # a place back there is worth the way if it is so much farther from everybody
WAIT_AT_END = 40                # ticks with somebody in the way at the end of the way back until it goes on
NEXT_STOP = 300                 # ticks before the next stop after one that came to nothing
RETREAT_KEYS = ("retreat_path", "retreat_last")     # the driver's keys for the way it walks

# whether something carries the unit
HEIGHT_SAMPLE_LIMIT = 60        # compare heights only when the readings are fewer than this many ticks apart
CARRIED_RISE = 0.05             # it rises or falls by so much a tick: a lift, or a fall
CARRIED_SPEED = 0.085           # it comes on by so much a tick, faster than any unit walks,
CARRIED_OVER = 30               # over so many ticks: a car
CARRIED_TICKS = 30              # for so long after either it counts as carried
OFF_TRAIL = 1.5                 # so far over or under its trail's newest place, steeper than any stair: lifted, or fallen


def may_stop(driver, tick):
    """Whether the unit is at nothing that a stop or a step back would spoil, as a lift that carries it on."""
    s, (what, *_), vitality = driver.s, step_at(driver, goal_now(driver)) or (None,), driver.s.get("vitality")
    return not 0 <= tick - s.get("carried_at", -CARRIED_TICKS) < CARRIED_TICKS and what in STOP_STEPS and \
        not any(s.get(k) for k in BUSY) and (vitality is None or vitality.shield >= SHIELD_LOW)


def in_the_way(driver, pos, tick):
    """The enemies that hold a checkpoint back by the game's rule, as far as it can be told from what is read of them."""
    s, got = driver.s, []
    saw = s.setdefault("saw_unit_at", {})
    for a in s.get("actors") or ():
        if not driver.enemy(a.team):
            continue
        d, sees = math.dist(a.place, pos), driver.sees(a)
        if sees:
            saw[a.record] = tick
        lately = 0 <= tick - saw.get(a.record, -SAW_TICKS - 1) <= SAW_TICKS
        if d <= NEAR_ANYHOW or lately and d <= NEAR_AND_SAW or sees and d <= NEAR_AND_SEES:
            got.append(a)
    return got


def way_back(trail, pos, foes, most):
    """Return the retreat path in walking order from the unit toward the safest reachable place on the trail.
    The input trail lists the newest place last. Walk backward for at most MOST units of distance.
    Skip loops by taking the oldest nearby place at each step.
    Choose the place farthest from its nearest foe. Return [] if the gain is less than WORTH_FARTHER."""
    def clear(p):
        return min((math.dist(f, p) for f in foes), default=0.0)
    far, at, walked, best, path, i = clear(pos) + WORTH_FARTHER, pos, 0.0, 0, [], len(trail)
    while i > 0:
        i = next((k for k in range(i - 1) if math.dist(trail[k], at) <= TRAIL_BESIDE), i - 1)
        walked += math.dist(trail[i], at)
        if walked > most:
            break
        at = trail[i]
        path.append(at)
        clearance = clear(at)
        if clearance >= far:
            far, best = clearance, len(path)
    return path[:best]


class Checkpoint(Rule):
    """Stops the unit or leads it back to safety while the game waits to make a checkpoint.
    s["keeping"] tracks the stop, the last free tick or tick in retreat, the return path and whether retreat was tried.
    s["gave_up_at"] records when the unit gave up waiting. s["went_for"] records which request it went back for and when."""

    USES = ("enemy", "fight", "fight_end", "later_level", "later_sample", "log", "retreat_step", "sees", "send", "shield", "where")
    WATCHES = REQUEST_READS

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        self.s["request"] = Request(*(reads.get(w) for w in REQUEST_READS))
        if tick is not None and pos is not None:
            self.note_carried(tick, pos)
        return super().later_sample(seconds, tick, reads, scripts, pos, fw)

    def note_carried(self, tick, pos):
        """Record the tick when a change in height or speed suggests a lift, a fall or a car ride.
        Discard the trail during a fast ride and for CARRIED_TICKS after it. Outside a retreat, also discard it
        when the unit rises or falls too far from its last recorded place. The driver skips trail points too far
        above the unit but can still head toward a point on a lower floor."""
        s = self.s
        newest = (s.get("trail") or [pos])[-1]
        if not s.get("retreat") and abs(pos[2] - newest[2]) > max(OFF_TRAIL, flat(pos, newest)):
            forget_trail(self)
        (last, height), (since, mark) = s.get("height") or (tick, None), s.get("ride_mark") or (None, None)
        elapsed = tick - last
        if 0 < elapsed < HEIGHT_SAMPLE_LIMIT and abs(pos[2] - height) >= CARRIED_RISE * elapsed:
            s["carried_at"] = tick
        s["height"] = (tick, pos[2])
        long = tick - since if mark else -1
        if CARRIED_OVER <= long < 2 * CARRIED_OVER and flat(pos, mark) >= CARRIED_SPEED * long:
            s["carried_at"] = s["rode_at"] = tick
        if 0 <= tick - s.get("rode_at", -CARRIED_TICKS) < CARRIED_TICKS:
            forget_trail(self)                  # (until the unit has stepped off: the last place on a car is soon in the air)
        if not 0 <= long < CARRIED_OVER:
            s["ride_mark"] = (tick, pos)

    def request_left(self, tick):
        """The ticks left for the stop, or 0 if there is no request or too little time for three looks."""
        s = self.s
        stage, since, _ = s.get("request") or Request()
        if not s.get("later") or stage not in WAITING or not isinstance(since, int):
            return 0
        begun = since if stage == 1 else (s.get("keeping") or {"since": tick})["since"]     # (without an end: from the stop on)
        over = begun + REQUEST_LASTS
        first = max(tick, (s.get("checkpoint") or -COOLDOWN) + COOLDOWN)
        return max(0, over - tick) if since <= tick and over - first >= THREE_LOOKS else 0

    def end_keeping(self, tick, pos, first=False):
        """Ends the wait for a checkpoint and sets up the route forward again if the unit went back.
        If something else comes FIRST, the unit may stop again for the same request."""
        s = self.s
        k = s.pop("keeping")
        for n in RETREAT_KEYS:
            s.pop(n, None)
        if k["back"]:
            i = min(range(len(k["back"])), key=lambda n: math.dist(k["back"][n], pos))
            s["return"], s["return_from"] = k["back"][i + 1:], tick
        waits = (s.get("request") or Request()).stage in WAITING
        if waits and not first:
            s["gave_up_at"] = tick
        self.log("t%d the game %s, after %d ticks at %s" % (
            tick, "still waits, and something comes first" if first else "still waits: on" if waits else
            "has made its checkpoint, or waits no more", tick - k["since"], self.where(pos)))

    def keeps(self, seconds, tick, pos, fw):
        """Manage the wait for a checkpoint and any retreat to a safer place.
        Return True when waiting or retreating takes the unit's turn.
        Return False when the driver can act normally again."""
        s = self.s
        if (s.get("keeping") or {"since": tick})["since"] > tick:
            s.pop("keeping")                    # (the level was set back since)
        if s.get("gave_up_at", -NEXT_STOP) > tick:
            s.pop("gave_up_at")
        k, left = s.get("keeping"), self.request_left(tick)
        foes = in_the_way(self, pos, tick) if left else []
        if not left:
            if k:
                self.end_keeping(tick, pos)
            return False
        if 0 <= tick - s.get("gave_up_at", -NEXT_STOP) < NEXT_STOP:
            return False
        if not may_stop(self, tick) or at_arm(self, pos):
            if k:
                self.end_keeping(tick, pos, True)
            return False
        # (after a look, what the game itself has found counts too)
        held = foes or bool(k) and tick - k["since"] >= NEXT_LOOK and s["request"].holder not in (None, NOBODY)
        if k is None:
            k = s["keeping"] = {"since": tick, "free": tick, "back": [], "went": self.went_back(tick)}
            stand_still(self)
            for n in ("pending", *RETREAT_KEYS):        # (a retreat cut short leaves its path, which leads anywhere from here)
                s.pop(n, None)
            self.log("%.1f s t%d: the game waits to make a checkpoint, %d ticks more: %d in the way at %s" % (
                seconds, tick, left, len(foes), self.where(pos)))
        if held and not k["went"]:
            self.go_back(k, tick, pos, left)
        if not held or s.get("retreat_path"):
            k["free"] = tick
        elif tick - k["free"] >= (WAIT_AT_END if k["back"] else 0):
            self.end_keeping(tick, pos)         # (there is no better place, and a stand among them wins nothing)
            return False
        pend = s.get("pending")
        if not (pend and tick < pend["t0"] + pend["n"] + PENDING_GRACE) and s.get("retreat_path"):
            s.pop("pending", None)
            self.retreat_step(tick, pos, fw)
        return True

    def went_back(self, tick):
        """Whether the unit has gone back for this request already, in this life."""
        request, at = self.s.get("went_for") or (None, 0)
        return request == self.s["request"].since and at <= tick

    def go_back(self, k, tick, pos, left):
        """Choose the one way back for this request and put it into s["retreat_path"], which retreat_step() walks.
        It maximizes the distance to the nearest enemy, considering all enemies, including those outside the way.
        K is s["keeping"], LEFT the ticks left for the stop. K counts as gone back even if no better place is found."""
        s = self.s
        path = way_back(s.get("trail") or [], pos, [a.place for a in s.get("actors") or () if self.enemy(a.team)],
                        BACK_SPEED * max(0, left - THREE_LOOKS))
        k["went"] = True
        if path:
            s["retreat_path"], k["back"], s["went_for"] = list(path), path[::-1] + [pos], (s["request"].since, tick)
            self.log("t%d back out of their sight, to %s by %d places" % (tick, self.where(path[-1]), len(path)))

    def shield(self, seconds, tick, pos, fw):
        self.s["keeps_asked_at"] = tick
        return self.keeps(seconds, tick, pos, fw) or super().shield(seconds, tick, pos, fw)

    def fight(self, seconds, tick, pos, fw, *more, **named):
        # Check for a checkpoint stop if shield() has not checked this tick.
        # The driver skips shield() near the center of the target volume, where many requests occur.
        # If this check starts or continues a stop that takes the turn, end any fight and return True.
        # Otherwise return False if a stop is still in progress. Let the driver decide whether to fight if none is.
        s = self.s
        if s.get("keeps_asked_at") != tick and self.keeps(seconds, tick, pos, fw):
            leave_fight(self, tick, "the game waits to make a checkpoint")
            return True
        return False if s.get("keeping") else super().fight(seconds, tick, pos, fw, *more, **named)
