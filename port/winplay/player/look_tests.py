"""port/winplay/player/look_tests.py answers the level's four look tests for --answer-view and tries to walk.

Start with LookTests.answer_tests. ViewAnswer.poll in view.py calls note_counts before answer_tests
so each decision uses the latest counts. The level keeps separate counts for normal and inverted look.

A test that is still waiting can take a look in the wrong direction as a request to reverse the controls.
Each tap lasts only one to three reads. Once the view is well past the threshold, the player leaves
the stick centered and waits for the count to rise. After the four tests, the player tries to walk
and turns before trying again if the first attempt fails."""

from winplay.geometry import angles, distance, turn
from winplay.memory import short16
from winplay.player.common import PUSH_LOST
from winplay.player.pushes import SETTLE, Pushes, held, reads_for
from winplay.player.scripts_read import script_global_spec

# The counts are signed shorts. The watches, pass records and reports use this order.
NORMAL_GLOBAL, INVERTED_GLOBAL = 17, 18
LOOK_COUNTS = (script_global_spec(NORMAL_GLOBAL), script_global_spec(INVERTED_GLOBAL))
LOOK_COUNT_LABEL = f"globals {NORMAL_GLOBAL} and {INVERTED_GLOBAL}"
LOOK_ORDER = (1, -1, 1, -1)     # the four tests' view directions: up, down, up, down
LOOK_NORMAL_AT = 2              # normal if global 17 reaches this, otherwise inverted if 18 does
LOOK_DEFLECT = 0.75             # the look stick's deflection for a tap
LOOK_RATE, TURN_RATE = 10.0, 8.0    # degrees a read of a tap, and of a turn, until they are learned
PUSH_RATE_MIN = 0.5             # minimum degrees per read when computing a push length
LEARN_RATE_MIN = 1.0            # minimum learned degrees per read on either axis
LOOK_RATE_MAX, TURN_RATE_MAX = 40.0, 60.0   # maximum learned degrees per read for pitch and yaw
LOOK_PITCH_LIMIT = 80.0         # ignore pitch rates at or beyond this angle in degrees
LOOK_QUIET_DRIFT = 0.05         # camera movement in world units that breaks the quiet before a tap
TURN_MIN_DEGREES = 0.5          # smallest turn used to learn the rate and direction
TURN_READ_LIMIT = 12            # maximum reads for the turn between walk tries
LOOK_APPROACH, LOOK_TAP_MOST = 8.0, 3   # a tap of more than one read only while the view is short of this the asked way
LOOK_HOLD = 30.0                # the view this far the asked way: no tap, the count is waited for
LOOK_TAP_GAP = 0.5              # base delay in seconds, scaled by pace and longer with short_tap set
LOOK_STILL = 0.6                # camera movement of this much or more during a tap suggests a scene
LOOK_DRIFT_DEGREES = 1.0        # limit on either axis before a tap and on yaw during it
LOOK_TAP_MOVED = 1.0            # degrees a tap must tilt the view to count as moving it
# To learn whether the stick is inverted, require at least LOOK_WAY_MOVED degrees of tilt
# after at least two quiet camera readings. The window spans LOOK_TAP_QUIET seconds scaled by pace
# or two frame times, whichever is longer. A scene's camera can move too.
# Change the assumed direction after LOOK_WAY_TAPS qualifying taps in a row contradict it.
# Once a tap is judged to have passed a test the normal way, keep that direction during the tests.
LOOK_WAY_MOVED, LOOK_TAP_QUIET, LOOK_WAY_TAPS = 3.0, 1.0, 2
WALKED = 0.5                    # the camera's point moved this far in a try: the player walks
WALK_TRY_READS, WALK_TRY_TURN = 12, 90.0    # the reads of a try, and the degrees turned between two


def learn_turn_rate(previous, degrees, reads, maximum):
    """Give the previous and observed rates equal weight, then clamp the result in degrees per read."""
    rate = 0.5 * previous + 0.5 * abs(degrees) / reads
    return max(LEARN_RATE_MIN, min(maximum, rate))


class LookTests(Pushes):
    """The taps, and what the counts and the camera say of each.
    ViewAnswer uses self.push for one action at a time. The spiral takes it over after the first successful walk."""

    def fresh(self):
        self.look_rate, self.turn_rate, self.turn_sign = LOOK_RATE, TURN_RATE, 1.0
        self.passes = []            # the look tests passed and count resets: [{"run second", "way", "17", "18", "asked"}]
        self.begin_look_tests()

    def begin_look_tests(self):
        """Resets the counts seen, pending actions and direction checks for a new attempt.
        Keeps the learned rates, turn direction and record of earlier attempts."""
        self.seen_counts = None     # globals 17 and 18 as last read
        self.branch = None          # after the four: "normal", "inverted" or "other"
        self.push = None            # the tap, turn or walk try that is out
        self.need_turn = False      # a walk try fell short or lacked a reading, so a turn comes next
        self.holding = False        # whether the view is held for the count
        self.short_tap = False      # limit the next tap to one read and lengthen the pause
        self.against = 0            # clean taps in a row that moved it against the stick's way taken
        self.way_known = False      # a test passed the normal way

    def read_counts(self, samples):
        """Globals 17 and 18 as newest read: (second, 17, 18), or None."""
        normal_index, inverted_index = self.counts
        for second, values in reversed(samples):
            if values[normal_index] is not None and values[inverted_index] is not None:
                return second, short16(values[normal_index]), short16(values[inverted_index])
        return None

    def note_counts(self, samples):
        """Records each new look test pass and advances the number of answers.
        The first reading sets the starting counts. If a count falls, treat it as
        reset and count any passes since the reset. Record a reset by itself
        when the counts change without a new pass."""
        got = self.read_counts(samples)
        if got is None:
            return
        second, normal_count, inverted_count = got
        now = (normal_count, inverted_count)
        before, self.seen_counts = self.seen_counts, now
        if before is None or now == before:
            return
        # (a count that is lower was set back and counted again)
        normal_added, inverted_added = (new - old if new >= old else max(new, 0)
                                        for new, old in zip(now, before))
        told = {"run second": round(second, 1), str(NORMAL_GLOBAL): normal_count, str(INVERTED_GLOBAL): inverted_count}
        for way in ["normal"] * normal_added + ["inverted"] * inverted_added:
            self.passes.append(dict(told, way=way, asked="up" if self.asked_way() > 0 else "down"))
            self.answers += 1
        if not normal_added and not inverted_added:
            self.passes.append(dict(told, way="set back", asked=None))

    def asked_way(self):
        """The view direction the test that waits asks for: 1 up, -1 down."""
        return LOOK_ORDER[min(self.answers, len(LOOK_ORDER) - 1)]

    # ---- the pushes

    def answer_tests(self, pad, now, second, samples):
        """Advances the look tests and the walking attempts by one poll.
        Finish a pending push first. When the delay ends and a view is available,
        tap the look stick, try walking or turn after a failed walk."""
        if self.push is not None:
            self.tap_over(pad, now, second, samples)
            return
        if second < self.next_at:
            return
        r = self.newest(samples)
        if self.phase == "look":
            if self.answers < len(LOOK_ORDER):
                if r is not None:
                    self.tap_look(pad, now, second, samples, r)
                return
            self.take_branch(second)
        if r is None:
            return
        if self.need_turn:
            reads = reads_for(WALK_TRY_TURN, max(self.turn_rate, PUSH_RATE_MIN), TURN_READ_LIMIT)
            self.need_turn, x = False, self.turn_sign * LOOK_DEFLECT
            self.give_tap(pad, now, second, r, "turn", held("right", ["%.2f" % x, "0"], reads), reads, x,
                          "a turn right of %d reads between two walk tries" % reads)
        else:
            self.give_tap(pad, now, second, r, "try", held("left", ["0", "1"], WALK_TRY_READS), WALK_TRY_READS, 1,
                          "a walk tried (%d reads)" % WALK_TRY_READS)

    def give_tap(self, pad, now, second, r, kind, steps, reads, stick, note, **more):
        """One push, to be judged by tap_over()."""
        lines = self._step(pad, now, steps, note)
        self.push = {"kind": kind, "line": lines[-1] if lines else None, "notes": 1, "began": second, "ended": None,
                     "reads": reads, "before": r, "stick": stick, **more}

    def take_branch(self, second):
        """The four tests are passed: take the normal, inverted or other branch by the counts."""
        normal_count, inverted_count = self.seen_counts
        if normal_count >= LOOK_NORMAL_AT:
            self.branch = "normal"
        elif inverted_count >= LOOK_NORMAL_AT:
            self.branch = "inverted"
        else:
            self.branch = "other"
        if self.branch != "other":
            self.inverted = self.branch == "inverted"
        result = {"normal": "the normal path", "inverted": "the look set inverted",
                  "other": "neither at %d: the other branch (script 67)" % LOOK_NORMAL_AT}
        self.rows.append({"run second": round(second, 1), "phase": "look", "answered": self.branch != "other",
                          "what": "the four look tests passed (%s at %d and %d): %s" % (
                              LOOK_COUNT_LABEL, normal_count, inverted_count, result[self.branch])})
        self.phase = "try"

    def tap_look(self, pad, now, second, samples, r):
        """One tap of the look stick the way the test asks, or none when the view is there."""
        want = self.asked_way()
        pitch_toward_target, word = angles(r.direction)[0] * want, "up" if want > 0 else "down"
        if pitch_toward_target >= LOOK_HOLD:
            if not self.holding:
                self.holding = True
                self.rows.append({"run second": round(second, 1), "phase": "look", "answered": None,
                                  "what": "look test %d: the view %.0f degrees %s, held for the count" % (
                                      self.answers + 1, pitch_toward_target, word)})
            self.next_at = second + LOOK_TAP_GAP * self.pace
            return
        self.holding = False
        reads = 1 if pitch_toward_target >= LOOK_APPROACH or self.short_tap else \
            max(1, min(LOOK_TAP_MOST, int((LOOK_APPROACH - pitch_toward_target) / max(self.look_rate, PUSH_RATE_MIN))))
        y = want * (-1 if self.inverted else 1) * LOOK_DEFLECT
        self.give_tap(pad, now, second, r, "look", held("right", ["0", "%.2f" % y], reads), reads, y,
                      "look test %d: the view %s, a tap of %d reads" % (self.answers + 1, word, reads),
                      want=want, answers=self.answers, quiet=self.camera_quiet(samples, second))

    def camera_quiet(self, samples, second):
        """Whether the camera held still before SECOND, by two reads at least."""
        got = self.window(samples, second - max(LOOK_TAP_QUIET * self.pace, 2.0 * self.frame_time), second)
        return len(got) >= 2 and all(
            distance(got[0].point, read.point) < LOOK_QUIET_DRIFT and
            max(abs(a) for a in turn(got[0].direction, read.direction)) < LOOK_DRIFT_DEGREES for read in got)

    # ---- what a push did

    def tap_over(self, pad, now, second, samples):
        """Judge the push once its end can be seen, or without a fresh view after a timeout."""
        t = self.push
        settle = max(SETTLE, 2.0 * self.frame_time)
        if not self.push_ended(pad, now, second, settle):
            return
        settled = t["ended"] + settle
        after = self.newest(samples, settled)
        if after is None and second < settled + PUSH_LOST:
            return
        self.push = None
        row = {"run second": round(t["began"], 1), "phase": t["kind"], "stick": 1 if t["stick"] > 0 else -1, "answered": None}
        gap = {"look": self.judge_look, "turn": self.judge_turn, "try": self.judge_try}[t["kind"]](t, after, row)
        self.rows.append(row)
        self.next_at = second + gap * self.pace

    def judge_look(self, t, after, row):
        """Records whether the tap answered a look test and learns from the camera when available.
        Unless the test passed the normal way, the next tap is one read long and comes after a longer delay, even when
        the view moved. Returns the delay in seconds before tap_over scales it by the player's pace."""
        row["what"] = "look test %d: the view %s, %d reads" % (t["answers"] + 1, "up" if t["want"] > 0 else "down", t["reads"])
        row["answered"] = self.answers > t["answers"]
        if row["answered"]:
            row["way"] = ", ".join(p["way"] for p in self.passes[-(self.answers - t["answers"]):])
        normal_pass = row["answered"] and "normal" in row["way"]
        if after is not None:
            self.learn_look(t, after, row)
        if normal_pass:
            self.way_known = True
        else:
            self.short_tap = True
        return 2.0 * LOOK_TAP_GAP + self.frame_time if self.short_tap else LOOK_TAP_GAP

    def learn_look(self, t, after, row):
        """Which way the stick tilts the view, and by how much a read, from the camera before and AFTER the tap T."""
        change = angles(after.direction)[0] - angles(t["before"].direction)[0]
        moved, turned = distance(t["before"].point, after.point), abs(turn(t["before"].direction, after.direction)[1])
        row.update({"up-down change": round(change, 1), "moved": round(moved, 2), "turned": round(turned, 1)})
        if moved >= LOOK_STILL or abs(change) < LOOK_TAP_MOVED:
            self.short_tap = True
            return
        self.short_tap = False
        if abs(change) < LOOK_WAY_MOVED or turned >= LOOK_DRIFT_DEGREES or not t["quiet"]:
            return
        observed_inverted = (change > 0) != (t["stick"] > 0)
        if observed_inverted != self.inverted and not self.way_known:
            self.against += 1
            if self.against >= LOOK_WAY_TAPS:
                self.inverted, self.against = observed_inverted, 0
                row["way"] = "; ".join(([row["way"]] if row.get("way") else []) + [
                    "the stick's way %s" % ("inverted" if observed_inverted else "normal")])
        else:
            self.against = 0
        if observed_inverted == self.inverted and abs(angles(after.direction)[0]) < LOOK_PITCH_LIMIT:
            self.look_rate = learn_turn_rate(self.look_rate, change, t["reads"], LOOK_RATE_MAX)

    def judge_turn(self, t, after, row):
        """Records the turn between walk attempts and returns the delay in seconds before pace scaling.
        If the camera shows enough rotation, update the turn rate and reverse the stick
        direction for the next turn if this one went left."""
        row["what"] = "a turn right of %d reads between two walk tries" % t["reads"]
        if after is not None:
            got = turn(t["before"].direction, after.direction)[1]
            row["turned"] = round(got, 1)
            if abs(got) >= TURN_MIN_DEGREES:
                if got > 0:
                    self.turn_sign = -self.turn_sign
                self.turn_rate = learn_turn_rate(self.turn_rate, got, t["reads"], TURN_RATE_MAX)
        return LOOK_TAP_GAP

    def judge_try(self, t, after, row):
        """Records whether the player walked and returns the delay before the next action.
        A failed attempt calls for a turn. A successful one starts the walk phase immediately."""
        moved = distance(t["before"].point, after.point) if after is not None else 0.0
        walked = moved >= WALKED
        row.update({"what": "a walk tried (%d reads)" % t["reads"], "answered": walked, "moved": round(moved, 2)})
        if not walked:
            self.need_turn = True
            return LOOK_TAP_GAP
        self.phase, self.walked_at = "walk", round(t["began"], 1)
        return 0.0
