"""Aim at one enemy and control the trigger using the game's look stick rule (look.py).

Start with Aim.track_step(). On each tracking step it replaces the pending commands
and aims both axes toward the enemy's predicted position.
The prediction stops at MAX_LEAD_SECONDS and covers less time at close range.
It subtracts the turn still due from the previous push and holds or taps the trigger.

Aim.still_turning() uses the timing of earlier commands to estimate the delay before a push
takes effect. It uses the observed turn to learn how much aim assistance slows the view
near the enemy. If the player cannot read the rule's settings, fight.py aims one push at a time."""

import math

from winplay.geometry import angle_change, angles, bearing, distance, flat
from winplay.player.common import (
    GAME_TICKS_PER_SECOND, LEVEL_FIGHT_SHIELD, LEVEL_PULL_EVERY, LEVEL_PULL_TICKS, LEVEL_THROW_FAR, LOOK_LEAST,
    LOOK_LEAST_FRAMES)
from winplay.player.look import LOOK_HELD, LOOK_VIEW, read_look
from winplay.player.pushes import toward

# Indices in the aim counts of the current fight and in tracks, those of all levels that this player plays.
AIM_READS, AIM_ON_TARGET_READS, AIM_FIRING_READS = range(3)
MAX_YAW_RADIANS, MAX_PITCH_RADIANS = 10.0, 1.6  # reject readings at or beyond these limits
MAX_HELD_SECONDS = 5.0
LAG_SAMPLE_WEIGHT = 0.1
SLOWDOWN_SAMPLE_WEIGHT = 0.15
MAX_LAG_SECONDS = 0.5
MIN_FRAME_SECONDS, MAX_FRAME_SECONDS = 1.0 / GAME_TICKS_PER_SECOND, 0.4  # bounds for predicting turns and target motion
LOOK_LAG = 0.12                 # seconds from the aim's steps to the runtime's making of them, until that is learned
AIM_MIN_DISTANCE = 0.3          # minimum horizontal distance used to calculate pitch
MAX_LEAD_SECONDS = 0.5          # how far ahead to predict the enemy's position
FULL_LEAD_DISTANCE = 1.5        # reduce the prediction time proportionally at closer range
MIN_LEARN_TURN = 1.5            # minimum predicted turn in degrees for measuring aim assistance
MIN_TURN_FACTOR, MAX_TURN_FACTOR = 0.3, 1.1
LOOK_HISTORY_SECONDS = 3.0      # ignore any turn still due from an older push
LOOK_RULE_KEPT = 20.0           # seconds the settings read stand for
LOOK_CONE = 8.0                 # degrees on each axis in which the harness assumes aim assistance slows the view
LOOK_WIDE, LOOK_HIGH, LOOK_OVER = 0.25, 0.3, 1.5    # on the enemy: so far beside or above its middle, and degrees more
LOOK_SOON = 0.3                 # a push that ends within this many seconds may start firing at its end
LOOK_LET_GO = 1.5               # after this long, release a held trigger for one read if firing is due immediately
                                # Releasing the trigger can fire a charged shot.
LOOK_TOLD = 1.0                 # seconds between two rows of the report about it
PULL_QUICK = 8                  # one pull in so many ticks for a weapon that fires at each
PULLS_AHEAD = 3                 # pulls considered, including any already under way
ENEMY_FAST = 8.0                # omit a step if any velocity component reaches this magnitude
# Consider a grenade only when AIMED is false. Require enough shield on the target or another foe within THROW_CROWD.
# Stay at least THROW_NEAR away, THROW_DECK on board, with no unit at peace within THROW_ALLY of the target.
# Allow at most THROWS a fight, at least THROW_EVERY seconds apart and within LEVEL_THROW_FAR.
THROWS, THROW_EVERY = 3, 5.0
THROW_NEAR, THROW_DECK, THROW_CROWD, THROW_ALLY = 2.8, 4.5, 2.0, 3.0


def aim_offsets(eye, target, yaw, pitch):
    """Return the degrees left and up from the view to the target, limiting pitch changes at close range."""
    away = max(flat(eye, target), AIM_MIN_DISTANCE)
    return angle_change(yaw, bearing(eye, target)), math.degrees(math.atan2(target[2] - eye[2], away)) - pitch


class Aim:
    """The aim by the look rule, and the trigger that goes with it.
    A part of level.LevelAnswer. What self has that this file does not set comes from the rest of that class."""

    def fresh(self):
        self.rule, self.rule_at = None, None        # the rule, and when it was read
        self.tracked = False                        # whether steps of the aim may still wait in the script
        self.look_lag = LOOK_LAG                    # seconds from the aim's steps to their making, learned
        self.tracks, self.tracked_for = [0, 0, 0], 0.0     # its samples, those on the enemy, those that call for fire; the seconds
        # what may need letting go after a push: the trigger, the move stick
        self.trigger_may_be_on, self.left_on = False, False
        self.threw_at = None                        # when a grenade was last thrown

    def untrack(self):
        """The steps that end the aim: its waiting lines dropped, the trigger up and the look stick let go."""
        if not self.tracked:
            return []
        self.tracked, self.trigger_may_be_on = False, False
        return [("drop", []), ("up", ["right-trigger"]), ("stick", ["right", "0", "0"])]

    def let_go(self, view, pad, now, why):
        """The trigger and the move stick a fight's last push left on are let go."""
        steps = self.untrack() + ([("up", ["right-trigger"])] if self.trigger_may_be_on else []) + (
            [("stick", ["left", "0", "0"])] if self.left_on else [])
        self.trigger_may_be_on, self.left_on = False, False
        if steps:
            view._step(pad, now, steps, "the level: %s, the trigger and the stick let go" % why)

    def look_rule(self, second):
        """The game's look rule by its last settings read, or None, kept for LOOK_RULE_KEPT seconds."""
        if self.rule_at is None or second - self.rule_at >= LOOK_RULE_KEPT:
            self.rule_at, self.rule = second, read_look(self.watch_value)
        return self.rule

    def least_push(self, view):
        """The seconds a push of the look stick lasts at the least, at the pace the game's frames come now."""
        return max(LOOK_LEAST, LOOK_LEAST_FRAMES * view.frame_time)

    def look_now(self):
        """Return pitch and yaw in degrees from the control record, or None for missing or invalid angles.
        The record stores yaw first and uses radians."""
        v = self.watch_value(LOOK_VIEW)
        if not isinstance(v, (list, tuple)) or len(v) != 2 or not (
                abs(v[0]) < MAX_YAW_RADIANS and abs(v[1]) < MAX_PITCH_RADIANS):
            return None
        return math.degrees(v[1]), angle_change(0.0, math.degrees(v[0]))

    def look_held(self):
        """How long each axis has been held past its threshold."""
        held = self.watch_value(LOOK_HELD)
        if not held:
            return [0.0, 0.0]
        return [0.0 if math.isnan(h) else min(MAX_HELD_SECONDS, max(0.0, h)) for h in held]

    def look_stick(self, view, v):
        """Where the look stick goes for the deflections V to the left and up."""
        a, b = self.rule.stick(*v)
        return -a * self.turn_sign, b * (-1 if view.inverted else 1) * self.pitch_sign

    def may_throw(self, o, foes, note, second, aimed):
        """Return True if the player may throw a grenade at enemy O among FOES.
        AIMED rules out a grenade. It means the look rule is available, the player is
        not known to be unarmed and the weapon in hand is not known to be empty."""
        return not aimed and (THROW_NEAR if self.deck is None else THROW_DECK) <= o["distance"] <= LEVEL_THROW_FAR and \
            note.get("throws", 0) < THROWS and self.grenades != 0 and \
            (self.threw_at is None or second - self.threw_at >= THROW_EVERY) and (
                o["shield"] >= LEVEL_FIGHT_SHIELD or any(
                    b is not o and distance(b["at"], o["at"]) <= THROW_CROWD for b in foes)) and \
            not any(b["peace"] and distance(b["at"], o["at"]) <= THROW_ALLY for b in self.others)

    # ---- one read's aim

    def track_step(self, view, pad, now, second, reading, shot):
        """Replace the pending aim and trigger commands for the shot (fight.py).
        Predict where the enemy moves during the push and subtract the turn still due
        from the previous push. Schedule fire if the aim and weapon allow it.
        NOW is the host time of this push. SECOND is the run time in seconds.
        Return True because this step handles the fight for this reading."""
        fight, enemy, eye, rule = self.fight, shot.enemy, reading["point"], self.rule
        (pitch, yaw), seen = angles(reading["direction"]), now - max(0.0, second - reading["second"])
        own = self.look_now()
        if own is not None:                     # the reading may already use the unit's yaw
            (pitch, yaw), seen = own, now

        frame = min(MAX_FRAME_SECONDS, max(view.frame_time, MIN_FRAME_SECONDS))
        held = self.look_held()
        speed, slow = self.enemy_speed(enemy), fight.setdefault("slow", [rule.speed_at_target, rule.speed_at_target])
        last = fight.get("aim")
        if last is not None and (now - last["at"] > LOOK_HISTORY_SECONDS or not self.tracked):
            last = None
        remaining_turn = [0.0, 0.0]
        if last is not None:
            remaining_turn = self.still_turning(last, pad, now, seen, (yaw, pitch), frame, held)
        least = push_seconds = self.least_push(view)
        for _ in range(2):                      # (how long the push is depends on where the enemy will be as it ends)
            ahead = min(MAX_LEAD_SECONDS, self.look_lag + frame + push_seconds) * min(1.0, shot.away / FULL_LEAD_DISTANCE)
            target = [a + ahead * v for a, v in zip(enemy["at"], speed)]
            x, y = aim_offsets(eye, target, yaw, pitch)
            requested_turn = angle_change(0.0, x - remaining_turn[0]), y - remaining_turn[1]
            # Adjust up to LOOK_CONE degrees of each turn for aim assistance.
            adjusted = [math.copysign(max(0.0, abs(e) - LOOK_CONE) + min(abs(e), LOOK_CONE) / slow[k], e)
                        for k, e in enumerate(requested_turn)]
            v, push_seconds = rule.push(*adjusted, least, held)
        side, up = aim_offsets(eye, enemy["at"], yaw, pitch)
        on = abs(side) <= math.degrees(math.atan2(LOOK_WIDE, shot.away)) + LOOK_OVER and \
            abs(up) <= math.degrees(math.atan2(LOOK_HIGH, shot.away)) + LOOK_OVER
        # Request fire on target or after a short turn unless out of rounds, unarmed, striking or too hot.
        begin = push_seconds if push_seconds <= max(LOOK_SOON, least) else None
        if on:
            begin = 0.0
        firing = shot.may_have_rounds and not (shot.unarmed or shot.reach) and begin is not None and not self.hot()
        if firing and fight["fired"] is None:
            self.note_burst(shot, second, 0.0, sure=on)
        lines = self.look_lines(view, shot, v, push_seconds) + self.trigger_lines(shot, now, begin if firing else None)
        steps, at = [("drop", [])], 0.0
        for when, _, action, words in sorted(lines, key=lambda q: q[:2]):
            steps.append((action, words) if when <= at else (action, words, "+%.3f" % (when - at)))
            at = max(at, when)
        made = view._step(pad, now, steps, "the level: the fight, the view on an enemy")
        self.tracked = self.trigger_may_be_on = True
        fight["aim"] = {
            "at": now, "v": v, "push_seconds": push_seconds, "view": (yaw, pitch),
            "remaining_turn": remaining_turn, "held": held,
            "near": max(abs(e) for e in requested_turn) <= LOOK_CONE,
            "lines": tuple(n for n, (action, words, *_) in zip(made, steps) if action == "stick" and words[0] == "right")}
        if last is not None:
            self.tracked_for += min(1.0, now - last["at"])
        self.note_aim(second, reading, shot, (side, up), on, firing)
        return True

    def enemy_speed(self, o):
        """Return the estimated x, y and z velocities of enemy O.
        Start at zero when the target changes. Keep the previous estimate if the
        readings are over a second apart or any component reaches ENEMY_FAST in magnitude."""
        f, at = self.fight, self.vital_at
        (index, seen, place), speed = f.get("seen at") or (None, None, None), f.get("speed", (0.0, 0.0, 0.0))
        if index != o["index"]:
            speed, f["seen at"] = (0.0, 0.0, 0.0), (o["index"], at, o["at"])
        elif at > seen:
            step = [(a - b) / (at - seen) for a, b in zip(o["at"], place)]
            if at - seen <= 1.0 and max(abs(x) for x in step) < ENEMY_FAST:
                speed = tuple(0.5 * a + 0.5 * b for a, b in zip(speed, step))
            f["seen at"] = (o["index"], at, o["at"])
        f["speed"] = speed
        return speed

    def still_turning(self, last, pad, now, seen, view, frame, held):
        """Return the yaw and pitch changes in degrees still due from the previous push, in that order.
        Count the turn after the view reading at SEEN until the push ends or the next push takes effect,
        whichever comes first. Use command times to update the delay estimate. Use the observed turn
        near the enemy to estimate how much aim assistance slows each axis."""
        made, slow, remaining_turn = pad.made_lines, self.fight["slow"], [0.0, 0.0]
        begun, ended = (made.get(n) for n in last["lines"])
        if begun is not None and not last.get("lag counted"):
            last["lag counted"] = True
            lag = min(MAX_LAG_SECONDS, max(0.0, begun.at - last["at"]))
            self.look_lag = (1.0 - LAG_SAMPLE_WEIGHT) * self.look_lag + LAG_SAMPLE_WEIGHT * lag
        begins = (begun.at if begun is not None else last["at"] + self.look_lag) + frame
        ends = ended.at + frame if ended is not None else begins + last["push_seconds"]
        left = min(ends, now + self.look_lag + frame) - max(begins, seen)
        ran = min(seen, ends) - begins
        (yaw_then, pitch_then), (yaw, pitch) = last["view"], view
        for k, went in enumerate((angle_change(yaw_then, yaw), pitch - pitch_then)):
            v = last["v"][k]
            if not v:
                continue
            way = math.copysign(1.0, v)
            if ran > 0.0 and last["near"]:
                due = self.rule.turn(k, abs(v), ran, last["held"][k])
                if due >= MIN_LEARN_TURN:
                    measured = went - last["remaining_turn"][k]
                    estimate = (1.0 - SLOWDOWN_SAMPLE_WEIGHT) * slow[k] + SLOWDOWN_SAMPLE_WEIGHT * way * measured / due
                    slow[k] = min(MAX_TURN_FACTOR, max(MIN_TURN_FACTOR, estimate))
            if left > 0.0:
                remaining_turn[k] = way * self.rule.turn(k, abs(v), left, held[k]) * (slow[k] if last["near"] else 1.0)
        return remaining_turn

    def look_lines(self, view, s, v, push_seconds):
        """The sticks' lines of one read: [(seconds from now, order, action, words)]."""
        lines = [(0.0, 2, "stick", ["right"] + ["%.3f" % x for x in self.look_stick(view, v)]),
                 (push_seconds, 3, "stick", ["right", "0", "0"])]
        if s.keep:
            lines.append((0.0, 1, "stick", ["left"] + toward(s.want + 180.0)))
        elif self.left_on:
            lines.append((0.0, 1, "stick", ["left", "0", "0"]))
        self.left_on = s.keep
        return lines

    def trigger_lines(self, s, now, begin):
        """The trigger's lines of one read. BEGIN gives the delay for a new pull or hold, None for letting go.
        Keep the previous pull timing if the saved time is at most three intervals past or one ahead."""
        f, down, up = self.fight, ("down", ["right-trigger", "1"]), ("up", ["right-trigger"])
        if begin is None:
            f.pop("tap", None)
            f.pop("held from", None)
            return [(0.0, 0) + up]
        if not s.pulls:
            if begin == 0.0 and now - f.get("held from", now) >= LOOK_LET_GO:
                del f["held from"]
                return [(0.0, 0) + up]
            f.setdefault("held from", now + begin)
            return [(begin, 0) + down]
        # A drop cancels the pending steps, so rebuild the pull sequence.
        every, pulled = (PULL_QUICK if f.get("quick") else LEVEL_PULL_EVERY) / GAME_TICKS_PER_SECOND, \
            LEVEL_PULL_TICKS / GAME_TICKS_PER_SECOND
        tap = f.get("tap")
        if tap is None or not -3.0 * every <= tap - now <= every:
            tap = now + begin
        while tap + every <= now:
            tap += every
        f["tap"], lines = tap, []
        for at in (tap + k * every - now for k in range(PULLS_AHEAD)):
            if at + pulled > 0.0:
                lines += [(max(0.0, at), 0) + down, (at + pulled, 0) + up]
        if not any(q[0] <= 0.0 and q[2] == "down" for q in lines):
            lines.append((0.0, -1) + up)
        return lines

    def note_aim(self, second, reading, shot, off_it, on, firing):
        """Counts this read for the fight and for all that is played: whether the view was on the enemy, and whether the
        trigger was to be pulled. Now and then a row of the report says at how many of the fight's reads it was on it."""
        f, o = self.fight, shot.enemy
        fight_counts = f["note"].setdefault("aim", [0, 0, 0])
        for counts in (fight_counts, self.tracks):
            counts[AIM_READS] += 1
            if on:
                counts[AIM_ON_TARGET_READS] += 1
            if firing:
                counts[AIM_FIRING_READS] += 1
        if second - f.get("aim logged", -1e9) >= LOOK_TOLD:
            f["aim logged"] = second
            reads, on_it = fight_counts[AIM_READS], fight_counts[AIM_ON_TARGET_READS]
            self._row(second, "the fight, the view kept on an enemy %.2f away (body %.2f, shield %.2f; %.1f and %.1f degrees "
                              "off; on it at %d of %d reads)%s" % (
                                  (o["distance"], o["body"], o["shield"]) + off_it + (on_it, reads) + (
                                      ", backing away" if shot.keep else "",)), reading)
