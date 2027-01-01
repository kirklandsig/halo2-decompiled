"""Play the second campaign level with a saved gamepad script and help from the driver.

The level has 7 trigger volumes, look, walk, place and device tests, a lift and the floor above.
Start with Level2.second_level, which handles each sample. Level2.level2 chooses what to do in the current phase.

The script times its steps in seconds and ticks. The driver can take over where timing or position varies.
With level2 enabled and lines held back, it can answer the look tests and walk into the device test's box
(volume 5), onto the lift (0) and back off it (3). It gives the script its held lines one part at a time."""
import math
import re

from driver import watches
from driver.geometry import SPEED, box, center, flat, inside
from driver.look import LET_GO
from driver.walk import WALK_STATE

VOLUMES = 7
START_UP = 76               # the number of the script that the level begins with
LOOK_UP, LOOK_DOWN, WALK_TEST, LIFT_WAIT = 61, 62, 69, 72     # scripts called by START_UP
WAIT_FUNCTION = 21          # a call to this function means the script is waiting
WAIT_LIMIT = 6000           # tick limit for the look tests and the walks and wait at the lift
FIRST_LOOK_TICKS, NEXT_LOOK_TICKS = 8, 12
LOOK_RETRY_TICKS = 60       # delay before answering the same look test again
STILL_DISTANCE = 0.05       # maximum horizontal movement between still samples
STILL_HEIGHT_CHANGE = 0.02  # maximum vertical movement on the lift
ABSOLUTE_TIME = re.compile(r"^\d+(\.\d+)?$")
# the ways into volumes 0 and 3, as places of the level's start frame, and the places to come at volume 5 by for a
# unit that something holds
WAYS = {0: [(0.32, -5.29), (0.26, -4.92), (0.63, -4.76), (0.68, -4.55), (0.90, -4.36), (1.42, -4.35), (2.17, -4.35),
            (2.89, -4.25), (2.88, -3.97), (2.87, -3.58), (2.99, -3.31), (3.56, -2.73), (4.47, -1.75)],
        3: [(4.4, -2.75), (2.5, -2.75), (0.9, -2.75)]}
CONTROL_ROUND = ((-0.45, -3.7), (-0.4, -4.75))


def step_ticks(text):
    """Return (second, ticks, plain) for the part of the script after its last absolute time.
    second is that time in seconds from the start of input. ticks is the sum of the following tick delays.
    plain is True if every following command uses a tick delay.
    Without an absolute time, return None, the sum of all tick delays and True."""
    second, ticks, plain = None, 0, True
    for line in text.split("\n"):
        when = line.split("#")[0].split()[:1]
        if not when:
            continue
        if ABSOLUTE_TIME.match(when[0]):
            second, ticks, plain = float(when[0]), 0, True
        elif re.match(r"^\+\d+t$", when[0]):
            ticks += int(when[0][1:-1])
        elif second is not None:
            plain = False
    return second, ticks, plain


def look_part(text):
    """Return (first_look_line, remaining_lines, first_look_second) for the script's look tests.
    The first right-stick command at an absolute time supplies the line number, starting at 1, and the time.
    The remaining lines start at the last command at an absolute time, with its time changed to +0.
    Return None if there is no such right-stick command or that last command is not a left-stick command.
    Ignore the driver's lines from the first `now mark` onward."""
    lines = text.split("\n")
    first_look = None
    for i, line in enumerate(lines):
        if line == "now mark":
            lines = lines[:i]
            break
        words = line.partition("#")[0].split()
        if not words or not ABSOLUTE_TIME.match(words[0]):
            continue
        last = i, words
        if first_look is None and words[1:3] == ["stick", "right"]:
            first_look = last
    if first_look is None:
        return None
    index, words = last
    if words[1:3] != ["stick", "left"]:
        return None
    first, look = first_look
    after = ["+0 " + " ".join(words[1:])]
    after.extend(line for line in lines[index + 1:] if line.strip())
    return first + 1, after, float(look[0])


def short_push_ticks(distance, most):
    """Return the ticks to walk 80% of the distance to the control or lift center.
    Round to the nearest tick, cap the result at most and allow at least 2 ticks."""
    return max(2, min(most, int(distance / SPEED * 0.8 + 0.5)))


class Level2:
    """The second level's play. What it keeps is in s["l2"]; its "phase" is "wait" (for the script's steps),
    "looks" (the look tests), "walk" (to the device test's box), "wait0" and "walk0" (the lift), "wait3" and
    "walk3" (off it again), "done". The other keys, by the phase that uses them:
    "wait": "secs", the second of the script's last step timed in seconds, or of the end of the look tests; "ticks", the
    ticks of the steps after it; "rest", the base position; "moved_at", first tick 0.3 or more away horizontally;
    "looked", True once the driver resumes the script after handling the look tests.
    "looks": "looks_from", the tick the driver took the tests over; "rest_lines", the script's lines for afterward;
    "looks", how many pushes were made; "look_in" and "look_at", the script and the tick of the last one.
    "walk": "walks", how many pushes were made; "round", the places of CONTROL_ROUND still to come by.
    "wait0" and "wait3": "until_line", the number of the script's last line as the held ones were given back; "still",
    the samples in a row in which the unit stood; "at72", the tick script 72 was first seen; "dropped", the tick the
    lines left over were dropped.
    "walk0" and "walk3": "center0", how many pushes were made toward volume 0's middle; "z0", the unit's height there;
    "seen3", True once it was in volume 3.
    "last" and "last0" are the latest places checked by script_has_run and count_still_samples. "walk0_from",
    "wait3_from" and "walk3_from" are the ticks from which give_back_late counts."""

    def second_level(self, seconds, tick, count, reads, pos, fw, scripts):
        """Start or advance level 2 on each sample with a readable position, facing and tick.
        If a level with more trigger volumes loads before play finishes, return all remaining lines
        to the gamepad script."""
        l2 = self.s.get("l2")
        if count == VOLUMES and None not in (pos, fw, tick):
            if l2 is None:
                self.begin_level2(seconds, tick, pos, fw)
            elif l2["phase"] != "done":
                self.level2(seconds, tick, reads, pos, fw, scripts)
            self.track_startup_script(seconds, tick, scripts, pos)
        elif l2 and l2.get("phase") != "done" and isinstance(count, int) and count > VOLUMES:
            self.give_back(tick or 0, "the second level is over", last=True)

    def record_start_frame(self, pos, fw):
        """Use the current position and facing as the origin and forward direction for this level's routes."""
        self.s["origin"], self.s["start_facing"] = pos, math.atan2(fw[1], fw[0])

    def begin_level2(self, seconds, tick, pos, fw):
        """Record the starting frame and decide whether the driver can take over the timed script."""
        s = self.s
        second, ticks, plain = step_ticks(self.script())
        s["l2"] = {"phase": "wait", "rest": pos, "secs": second, "ticks": ticks, "walks": 0}
        self.record_start_frame(pos, fw)
        self.log("%.1f s t%d: the second level (7 volumes); its start frame taken at world %.2f %.2f %.2f; the held "
                 "lines (%d) wait for the script's steps: %s ticks after its step at %s s%s" % (
                     (seconds, tick) + tuple(pos) + (len(self.held), ticks, second,
                                                     "" if plain else " (and later steps not in ticks)")))
        if not self.held:
            s["l2"]["phase"] = "done"
        elif second is None or not self.o["level2"]:
            self.give_back(tick, "no step in seconds" if second is None else "the option level2 is 0", last=True)

    def level2(self, seconds, tick, reads, pos, fw, scripts=None):
        """Handle one sample of the current phase.
        Answer a look test, wait for the script or walk to the device or lift.
        Give the script its next part if the required volume cannot be read."""
        l2 = self.s["l2"]
        if l2["phase"] == "looks" or l2["phase"] == "wait" and "moved_at" not in l2 and not l2.get("looked"):
            if self.look_tests(seconds, tick, scripts, pos, fw):
                return
        n = {"wait0": 0, "walk0": 0, "wait3": 3, "walk3": 3}.get(l2["phase"], 5)
        volume = box(reads, n)
        if l2["phase"] == "wait" and not self.script_has_run(seconds, tick, pos, fw):
            return
        if volume is None:
            self.give_back(tick, "volume %d unread" % n)
        elif n == 5:
            self.to_device(seconds, tick, volume, pos, fw)
        elif n == 0:
            self.onto_lift(seconds, tick, volume, pos, fw)
        else:
            self.off_lift(seconds, tick, volume, pos, fw)

    def look_tests(self, seconds, tick, scripts, pos, fw):
        """Answer the look tests as the level requests them.
        Return True if this method handles the sample, including the sample that resumes the gamepad script.
        Return False to let the caller continue.
        Drop the look commands before the first right-stick push at an absolute time. While the startup thread
        (script 76) waits in script 61, push the right stick fully up. In script 62, push it fully down.
        Repeat after 60 ticks if the same test still waits. Resume the rest of the gamepad script when
        the thread waits in script 69 for the walk test or when more than 6,000 ticks have passed."""
        l2, (_, running) = self.s["l2"], scripts or (None, None)
        if l2["phase"] == "wait":
            line, lines_after, second = look_part(self.script()) or (None, None, None)
            # (with the menus by their screens the driver's own lines, after the script's in the file, have been made
            # long before: there the push's second says whether it is still to come)
            if line is None or self.made_line is None or not running or \
                    self.made_line >= line and not (self.o["menus"] and seconds < second - 2.0):
                return False
            l2.update(phase="looks", rest_lines=lines_after, looks=0, looks_from=tick)
            self.send(["+0 drop"])
            self.log("%.1f s t%d: the script's look pushes (from its line %d) are dropped: the look tests are answered "
                     "as they come" % (
                seconds, tick, line))
        calls = [call for thread in running or () if thread.script == START_UP for call in watches.calls_of(thread)]
        at, inner = next(((i, n) for i, (kind, n) in enumerate(calls) if kind == "script"), (len(calls), None))
        waits = ("function", WAIT_FUNCTION) in calls[:at]
        late = tick - l2["looks_from"] > WAIT_LIMIT
        if inner == WALK_TEST and waits or late:
            _, ticks, _ = step_ticks("\n".join(l2["rest_lines"]))
            l2.update(phase="wait", looked=True, secs=seconds, rest=pos, ticks=ticks)
            # The facing may still be settling at the level's first sample.
            self.record_start_frame(pos, fw)
            self.log("%.1f s t%d: %s after %d look pushes: the script goes on" % (
                seconds, tick, f"no walk test in {WAIT_LIMIT:,} ticks" if late else "the walk test waits", l2["looks"]))
            self.send(l2["rest_lines"])
        elif inner in (LOOK_UP, LOOK_DOWN) and waits and (
                l2.get("look_in") != inner or tick >= l2.get("look_at", 0) + LOOK_RETRY_TICKS):
            l2.update(looks=l2["looks"] + 1, look_in=inner, look_at=tick)
            self.log("%.1f s t%d: look test in script %d: a full push %s" % (
                seconds, tick, inner, "up" if inner == LOOK_UP else "down"))
            ticks = FIRST_LOOK_TICKS if l2["looks"] == 1 else NEXT_LOOK_TICKS
            self.send(["+0 stick right 0 %d" % (1 if inner == LOOK_UP else -1), "+%dt stick right 0 0" % ticks])
        return True

    def script_has_run(self, seconds, tick, pos, fw):
        """Allow the script's tick delays plus 20 ticks from the first move of at least 0.3 horizontally.
        Return True once that time is up and the unit is still horizontally."""
        l2 = self.s["l2"]
        last, l2["last"] = l2.get("last"), pos
        if "moved_at" not in l2:
            if seconds < l2["secs"] - 30:
                # (the frame from the last sample over 30 seconds before the step, for the facing takes a while to settle)
                l2["rest"] = pos
                self.record_start_frame(pos, fw)
            elif flat(pos, l2["rest"]) >= 0.3:
                l2["moved_at"] = tick
                self.log("%.1f s t%d: the unit's first move from its rest (%.2f): the script's step at %s s" % (
                    seconds, tick, flat(pos, l2["rest"]), l2["secs"]))
            return False
        return tick >= l2["moved_at"] + l2["ticks"] + 20 and last is not None and flat(pos, last) <= STILL_DISTANCE

    def to_device(self, seconds, tick, volume, pos, fw):
        """The walk to within 0.25 of volume 5's middle, which lies across the console's face: a walk at it ends
        against the console, inside. One that something stopped short of the box goes back and round by the
        places of CONTROL_ROUND."""
        s, l2, c = self.s, self.s["l2"], center(volume)
        there, away = inside(pos, volume), flat(pos, c)
        if l2["phase"] == "wait":
            l2["phase"] = "walk"
            self.log("%.1f s t%d: the script's steps are made; volume 5 is %.2f from the unit at %s (inside: %s)" % (
                seconds, tick, away, self.where(pos), there))
        pend = s.get("pending")
        if pend:
            if self.wait_for_push(tick):
                return
            self.log_push_end(tick, pend["why"], pos, flat(pos, pend["from"]))
        if there and away <= 0.25:
            self.give_back(tick, "inside volume 5 at %s, %.2f from its middle, after %d walks" % (
                self.where(pos), away, l2["walks"]))
        elif l2["walks"] >= 24:
            self.give_back(tick, "%s volume 5 after %d walks (at %s, %.2f from its middle)" % (
                "inside" if there else "not inside", l2["walks"], self.where(pos), away))
        else:
            l2["walks"] += 1
            if pend and flat(pos, pend["from"]) < STILL_DISTANCE and not there:
                l2["round"] = [self.unframe(q) for q in CONTROL_ROUND]
            to = l2["round"].pop(0) if l2.get("round") else c
            self.push(pos, fw, to, short_push_ticks(flat(pos, to), 40), tick, "volume 5")

    def forget_walk(self):
        """Clear WALK_STATE so the unit can start a new walk to a volume.
        Keep the additional state that reset_walk clears in WALK_MORE."""
        for k in WALK_STATE:
            self.s.pop(k, None)

    def onto_lift(self, seconds, tick, volume, pos, fw):
        """Walk into volume 0, on the lift, once the lines given back are made. Go on to its middle: otherwise the lift's
        top leaves the unit short of volume 3. Try up to three pushes toward the middle. Give the next held lines
        back once the push is over and 30 ticks have passed since entry or the start of the last such push."""
        s, l2, c = self.s, self.s["l2"], center(volume)
        if l2["phase"] == "wait0":
            why = self.lines_are_made(tick, pos)
            if why:
                l2["phase"] = "walk0"
                self.forget_walk()
                s["moved_once"] = True
                self.log("%.1f s t%d: the lines given back are made (%s); volume 0 is %.2f from the unit at %s" % (
                    seconds, tick, why, flat(pos, c), self.where(pos)))
            return
        if not self.approach(0, volume, pos, fw, tick, seconds, WAYS):
            self.give_back_late("walk0_from", tick, pos, f"not inside volume 0 after {WAIT_LIMIT:,} ticks")
            return
        if self.wait_for_push(tick):
            return
        if flat(pos, c) > 0.35 and l2.get("center0", 0) < 3:
            l2["center0"] = l2.get("center0", 0) + 1
            self.push(pos, fw, c, short_push_ticks(flat(pos, c), 30), tick, "center")
            s["inside_since"] = tick
        elif tick - s["inside_since"] >= 30:
            self.forget_walk()
            l2["z0"] = pos[2]
            self.give_back(tick, "inside volume 0 at %s, %.2f from its middle" % (self.where(pos), flat(pos, c)))

    def count_still_samples(self, pos):
        """Count consecutive samples with little horizontal movement and return the previous position."""
        l2 = self.s["l2"]
        last, l2["last0"] = l2.get("last0"), pos
        l2["still"] = l2["still"] + 1 if last is not None and flat(pos, last) <= STILL_DISTANCE else 0
        return last

    def lines_are_made(self, tick, pos):
        """Return the reason the driver can leave the device test, or None to keep waiting.
        The unit must be still. The runtime's line count shows when the returned commands are complete.
        Without that count, accept five consecutive still samples if the last reading puts the thread in script 72.
        If script 72 is seen at least 20 ticks after its first reading here, drop any unfinished commands."""
        l2 = self.s["l2"]
        self.count_still_samples(pos)
        over = self.s.get("l2_script") == LIFT_WAIT
        made = self.made_line is not None and self.made_line >= l2["until_line"]
        if over and not l2.get("dropped"):
            l2["at72"] = l2.get("at72") or tick
            if tick - l2["at72"] >= 20 and not made:
                l2["dropped"] = tick
                self.send(LET_GO)
        if l2["still"] < 1:
            return None
        if l2.get("dropped"):
            return "script 72: the rest of them dropped"
        if made:
            return "the runtime made line %d of %d" % (self.made_line, l2["until_line"])
        if self.made_line is None and over and l2["still"] >= 5:
            return "script 72 and the unit still for five samples"
        return None

    def off_lift(self, seconds, tick, volume, pos, fw):
        """Wait until the lift is up: the unit 3.5 or more above where it stood in volume 0, and still. Then walk back
        off its top into volume 3, stand there for 40 ticks and give the next held lines back.
        The stand can end sooner. The level counts the unit after a few ticks, and a car then carries it away. The sign
        of that is a unit that was in the volume and is now at least 5.0 horizontally from its middle and still
        at least 3.5 above where it stood in volume 0. The box's floor is where the unit stands."""
        s, l2, away = self.s, self.s["l2"], flat(pos, center(volume))
        up = pos[2] - l2.get("z0", pos[2])
        if l2["phase"] == "wait3":
            last = self.count_still_samples(pos)
            # On the lift the unit can stand still while the floor is moving.
            if l2["still"] and abs(pos[2] - last[2]) > STILL_HEIGHT_CHANGE:
                l2["still"] = 0
            if up < 3.5 or l2["still"] < 2:
                self.give_back_late("wait3_from", tick, pos, f"no lift {WAIT_LIMIT:,} ticks after volume 0")
                return
            l2["phase"] = "walk3"
            self.forget_walk()
            self.log(
                "%.1f s t%d: the lift is up (%.2f above volume 0's stand); volume 3 is %.2f from the unit at %s" % (
                seconds, tick, up, away, self.where(pos)))
            return
        if l2.get("seen3") and up >= 3.5 and away >= 5.0:
            self.forget_walk()
            self.give_back(tick, "carried %.1f from volume 3: the ride has begun (at %s)" % (away, self.where(pos)))
            return
        l2["seen3"] = l2.get("seen3") or inside(pos, volume)
        if not self.approach(3, volume, pos, fw, tick, seconds, WAYS):
            self.give_back_late("walk3_from", tick, pos, f"not inside volume 3 after {WAIT_LIMIT:,} ticks")
        elif tick - s["inside_since"] >= 40:
            self.forget_walk()
            self.give_back(tick, "inside volume 3 at %s" % self.where(pos))

    def track_startup_script(self, seconds, tick, scripts, pos):
        """Keep the script that the start-up thread is in as s["l2_script"], and log its changes. lines_are_made reads it
        to know that the device test is over. Log the unit's place too, every 100 ticks. All this during the look tests
        and after the first hand-back. Script 70 is the device test, 72 the wait for the lift and 73 the level above."""
        s = self.s
        if s.get("l2", {}).get("phase") in (None, "wait", "walk"):
            return
        _, running = scripts or (None, None)
        for thread in running or ():
            if thread.script == START_UP:
                now = next((n for kind, n in watches.calls_of(thread) if kind == "script"), None)
                if s.get("l2_script", "?") != now:
                    s["l2_script"] = now
                    self.log("%.1f s t%d: the start-up thread in script %s at %s" % (
                        seconds, tick, now, self.where(pos)))
        if tick - s.get("l2_traced", -1000) >= 100:
            s["l2_traced"] = tick
            self.log("t%d at %s" % (tick, self.where(pos)))

    # ---- the held lines

    def next_part(self):
        """(the held lines to give back now, the hand-over that follows them or None). Both are taken off self.held."""
        end = next((i for i, line in enumerate(self.held) if line.strip().startswith("# drive: hand over")),
                   len(self.held))
        lines, after = self.held[:end], self.held[end].strip() if end < len(self.held) else None
        self.held = self.held[end + 1:]
        return lines, after

    def give_back(self, tick, why, last=False):
        """Send the next part of the held script and wait for the next recognized hand-over.
        Skip unrecognized hand-overs. With last=True, send all remaining parts and mark the driver done
        with this level."""
        lines, after = self.next_part()
        if lines:
            self.send(lines)
        l2, volume = self.s.setdefault("l2", {}), re.search(r"hand over volume (\d+)", after or "")
        self.log("t%d the held lines (%d) given back to the script: %s%s" % (
            tick, len(lines), why, "; the next hand-over: volume %s" % volume.group(1) if volume else ""))
        if volume and volume.group(1) in ("0", "3") and not last:
            l2.update(phase="wait" + volume.group(1), until_line=self.script().count("\n"), still=0, last0=None)
        elif after:
            self.give_back(tick, "a hand-over the driver does not know (%s)" % after, last)
        else:
            l2["phase"] = "done"

    def give_back_late(self, since_key, tick, pos, why):
        """Give the script back with the reason and position once the wait exceeds WAIT_LIMIT ticks.
        since_key names the entry in s["l2"] that holds the first tick of this wait."""
        if tick - self.s["l2"].setdefault(since_key, tick) > WAIT_LIMIT:
            self.give_back(tick, f"{why} (at {self.where(pos)})")
