"""port/winplay/player/look_counts.py: the look tests answered by the level's own counts (--look-by counts).

The level counts each look test that is passed in one of two script globals: the answers that fit the normal look, and those
that fit the inverted one. A test that waits takes the view going the wrong way as a wish for the other way round, so the
look stick is only tapped, one to three reads at a time, and once the view is well past a test's threshold it is held until
the count goes up. Then the move stick is tried, with a turn between two tries that did not move the player."""

from winplay.geometry import angles, distance, turn
from winplay.memory import short16
from winplay.player.common import DEVICE_LOST
from winplay.player.pushes import SETTLE, held, reads_for

# script globals 17 (normal) and 18 (inverted): global N is in slot 0x41d + N of their pool, eight bytes a slot, its value (a
# short) at +4
LOOK_COUNTS = ("g_hs_global_values->0x44->0x2174:i32", "g_hs_global_values->0x44->0x217c:i32")
LOOK_ORDER_COUNTED = (1, -1, 1, -1)     # the four tests' view directions: up, down, up, down
LOOK_NORMAL_AT = 2              # global 17 at this or more after the four: the normal path (18 so: inverted)
LOOK_DEFLECT = 0.75             # the look stick's deflection for a tap
LOOK_RATE, TURN_RATE = 10.0, 8.0    # degrees a read of a tap, and of a turn, until they are learnt
LOOK_APPROACH, LOOK_TAP_MOST = 8.0, 3   # a tap of more than one read only while the view is short of this the asked way
LOOK_HOLD = 30.0                # the view this far the asked way: no tap, the count is waited for
LOOK_TAP_GAP = 0.5              # seconds between a tap's judging and the next
LOOK_STILL, LOOK_HELD = 0.6, 1.0    # the player's own view: its point moves less than this as it tilts (a scene's camera
                                # flies), and it holds still when nothing turns it, within so many degrees
LOOK_TAP_MOVED = 1.0            # degrees a tap must tilt the view to count as moving it
# and to show which way the stick goes: so many, the camera still for so many seconds before, in so many taps in a row, for a
# scene's camera moves too. Once a test has passed the normal way that is known
LOOK_WAY_MOVED, LOOK_TAP_QUIET, LOOK_WAY_TAPS = 3.0, 1.0, 2
WALKED = 0.5                    # the camera's point moved this far in a try: the player walks
WALK_TRY_READS, WALK_TRY_TURN = 12, 90.0    # the reads of a try, and the degrees turned between two
SKIP_EVERY = 5.0                # --skip-scenes: seconds between two presses of the A button


class LookByCounts:
    """The taps, and what the counts and the camera say of each."""

    skip = False                    # --skip-scenes: the A button now and then until the view answers

    def fresh(self):
        self.look_rate, self.turn_rate, self.turn_sign = LOOK_RATE, TURN_RATE, 1.0
        self.passes = []            # the look tests passed and count resets: [{"run second", "way", "17", "18", "asked"}]
        self.skips = 0
        self.begin_counts(0.0)

    def begin_counts(self, second):
        """From the first look test on, at the start and after a set back."""
        self.seen_counts = None     # globals 17 and 18 as last read
        self.branch = None          # after the four: "normal", "inverted" or "other"
        self.tap = None             # the tap, turn or walk try that is out
        self.need_turn = False      # a walk try moved nothing: a turn comes next
        self.holding = False        # whether the view is held for the count
        self.unanswered_taps = 0       # taps in a row with no clear answer, twice for one that moved nothing
        self.against = 0            # clean taps in a row that moved it against the stick's way taken
        self.way_known = False      # a test passed the normal way
        self.skip_next, self.control_seen = second, False   # the next skip; whether a tap has moved the player's own view

    def read_counts(self, samples):
        """Globals 17 and 18 as newest read: (second, 17, 18), or None."""
        a, b = self.counts
        for second, v in reversed(samples):
            if v[a] is not None and v[b] is not None:
                return second, short16(v[a]), short16(v[b])
        return None

    def note_counts(self, samples):
        """What the counts have gone up by since the last read is so many tests passed."""
        got = self.read_counts(samples)
        if got is None:
            return
        second, now = got[0], got[1:]
        before, self.seen_counts = self.seen_counts, now
        if before is None or now == before:
            return
        # (a count that is lower was set back and counted again)
        rose = [new - old if new >= old else max(new, 0) for new, old in zip(now, before)]
        told = {"run second": round(second, 1), "17": now[0], "18": now[1]}
        for way in ["normal"] * rose[0] + ["inverted"] * rose[1]:
            self.passes.append(dict(told, way=way, asked="up" if self.asked_way() > 0 else "down"))
            self.answers += 1
        if not any(rose):
            self.passes.append(dict(told, way="set back", asked=None))

    def asked_way(self):
        """The view direction the test that waits asks for: 1 up, -1 down."""
        return LOOK_ORDER_COUNTED[min(self.answers, len(LOOK_ORDER_COUNTED) - 1)]

    # ---- the pushes

    def by_counts(self, pad, now, second, samples):
        """One look at the tests, or at the walk tries after them."""
        if self.skip and self.phase == "look" and not self.control_seen and not self.passes and second >= self.skip_next:
            self._step(pad, now, [("press", ["a-button", "1r"])], "a scene's skip: the A button for a read")
            self.skips += 1
            self.skip_next = second + SKIP_EVERY * self.pace
        if self.tap is not None:
            self.tap_over(pad, now, second, samples)
            return
        if second < self.next_at:
            return
        r = self.newest(samples)
        if self.phase == "look":
            if self.answers < len(LOOK_ORDER_COUNTED):
                if r is not None:
                    self.tap_look(pad, now, second, samples, r)
                return
            self.take_branch(second)
        if r is None:
            return
        if self.need_turn:
            reads = reads_for(WALK_TRY_TURN, max(self.turn_rate, 0.5), 12)
            self.need_turn, x = False, self.turn_sign * LOOK_DEFLECT
            self.give_tap(pad, now, second, r, "turn", held("right", ["%.2f" % x, "0"], reads), reads, x,
                          "a turn right of %d reads between two walk tries" % reads)
        else:
            self.give_tap(pad, now, second, r, "try", held("left", ["0", "1"], WALK_TRY_READS), WALK_TRY_READS, 1,
                          "a walk tried (%d reads)" % WALK_TRY_READS)

    def give_tap(self, pad, now, second, r, kind, steps, reads, stick, note, **more):
        """One push, to be judged by tap_over()."""
        lines = self._step(pad, now, steps, note)
        self.tap = dict({"kind": kind, "line": lines[-1] if lines else None, "began": second, "ended": None, "reads": reads,
                         "before": r, "stick": stick}, **more)

    def take_branch(self, second):
        """The four tests are passed: take the normal, inverted or other branch by the counts."""
        g17, g18 = self.seen_counts
        self.branch = "normal" if g17 >= LOOK_NORMAL_AT else "inverted" if g18 >= LOOK_NORMAL_AT else "other"
        if self.branch != "other":
            self.inverted = self.branch == "inverted"
        self.rows.append({"run second": round(second, 1), "phase": "look", "answered": self.branch != "other",
                          "what": "the four look tests passed (globals 17 and 18 at %d and %d): %s" % (g17, g18, {
                              "normal": "the normal path", "inverted": "the look set inverted",
                              "other": "neither at %d: the other branch (script 67)" % LOOK_NORMAL_AT}[self.branch])})
        self.phase = "try"

    def tap_look(self, pad, now, second, samples, r):
        """One tap of the look stick the way the test asks, or none when the view is there."""
        want = self.asked_way()
        there, word = angles(r[2])[0] * want, "up" if want > 0 else "down"
        if there >= LOOK_HOLD:
            if not self.holding:
                self.holding = True
                self.rows.append({"run second": round(second, 1), "phase": "look", "answered": None,
                                  "what": "look test %d: the view %.0f degrees %s, held for the count" % (
                                      self.answers + 1, there, word)})
            self.next_at = second + LOOK_TAP_GAP * self.pace
            return
        self.holding = False
        reads = 1 if there >= LOOK_APPROACH or self.unanswered_taps else \
            max(1, min(LOOK_TAP_MOST, int((LOOK_APPROACH - there) / max(self.look_rate, 0.5))))
        y = want * (-1 if self.inverted else 1) * LOOK_DEFLECT
        self.give_tap(pad, now, second, r, "look", held("right", ["0", "%.2f" % y], reads), reads, y,
                      "look test %d: the view %s, a tap of %d reads" % (self.answers + 1, word, reads),
                      want=want, answers=self.answers, quiet=self.camera_quiet(samples, second))

    def camera_quiet(self, samples, second):
        """Whether the camera held still before SECOND, by two reads at least."""
        got = self.window(samples, second - max(LOOK_TAP_QUIET * self.pace, 2.0 * self.frame_time), second)
        return len(got) >= 2 and all(distance(got[0][1], p) < 0.05 and max(abs(a) for a in turn(got[0][2], d)) < LOOK_HELD
                                     for _, p, d in got)

    # ---- what a push did

    def tap_over(self, pad, now, second, samples):
        """Judge the push once its end can be seen, or without a fresh view after a timeout."""
        t = self.tap
        if t["ended"] is None:
            made = pad.made_lines.get(t["line"])
            if made and made[1] >= 1:
                t["ended"] = second - max(0.0, now - made[0])
            elif second - t["began"] > DEVICE_LOST:
                t["ended"] = second
            else:
                return
        settled = t["ended"] + max(SETTLE, 2.0 * self.frame_time)
        after = self.newest(samples, settled) if second >= settled else None
        if after is None and second < settled + DEVICE_LOST:
            return
        self.tap = None
        row = {"run second": round(t["began"], 1), "phase": t["kind"], "stick": 1 if t["stick"] > 0 else -1, "answered": None}
        gap = {"look": self.judge_look, "turn": self.judge_turn, "try": self.judge_try}[t["kind"]](t, after, row)
        self.rows.append(row)
        self.next_at = second + gap * self.pace

    def judge_look(self, t, after, row):
        """What a tap of the look stick did; the seconds until the next."""
        row["what"] = "look test %d: the view %s, %d reads" % (t["answers"] + 1, "up" if t["want"] > 0 else "down", t["reads"])
        row["answered"] = self.answers > t["answers"]
        if row["answered"]:
            row["way"] = ", ".join(p["way"] for p in self.passes[-(self.answers - t["answers"]):])
        if after is not None:
            self.learn_look(t, after, row)
        if row["answered"] and "normal" in row["way"]:
            self.way_known = True
        else:
            self.unanswered_taps += 1
        return 2.0 * LOOK_TAP_GAP + self.frame_time if self.unanswered_taps else LOOK_TAP_GAP

    def learn_look(self, t, after, row):
        """Which way the stick tilts the view, and by how much a read, from the camera before and AFTER the tap T."""
        change = angles(after[2])[0] - angles(t["before"][2])[0]
        moved, turned = distance(t["before"][1], after[1]), abs(turn(t["before"][2], after[2])[1])
        row.update({"up-down change": round(change, 1), "moved": round(moved, 2), "turned": round(turned, 1)})
        if moved >= LOOK_STILL or abs(change) < LOOK_TAP_MOVED:
            self.unanswered_taps += 1
            return
        self.view_seen, self.unanswered_taps = True, 0
        if abs(change) < LOOK_WAY_MOVED or turned >= LOOK_HELD or not t["quiet"]:
            return
        way = (change > 0) != (t["stick"] > 0)
        if way != self.inverted and not self.way_known:
            self.against += 1
            if self.against >= LOOK_WAY_TAPS:
                self.inverted, self.against = way, 0
                row["way"] = "; ".join(([row["way"]] if row.get("way") else []) + [
                    "the stick's way %s" % ("inverted" if way else "normal")])
        else:
            self.against = 0
        if way == self.inverted:
            self.evidence = self.control_seen = True
            if abs(angles(after[2])[0]) < 80.0:
                self.look_rate = max(1.0, min(40.0, 0.5 * self.look_rate + 0.5 * abs(change) / t["reads"]))

    def judge_turn(self, t, after, row):
        """What a turn between two walk tries did."""
        row["what"] = "a turn right of %d reads between two walk tries" % t["reads"]
        if after is not None:
            got = turn(t["before"][2], after[2])[1]
            row["turned"] = round(got, 1)
            if abs(got) >= 0.5:
                if got > 0:
                    self.turn_sign = -self.turn_sign
                self.turn_rate = max(1.0, min(60.0, 0.5 * self.turn_rate + 0.5 * abs(got) / t["reads"]))
        return LOOK_TAP_GAP

    def judge_try(self, t, after, row):
        """Whether the player walked."""
        moved = distance(t["before"][1], after[1]) if after is not None else 0.0
        walked = moved >= WALKED
        row.update({"what": "a walk tried (%d reads)" % t["reads"], "answered": walked, "moved": round(moved, 2)})
        if not walked:
            self.need_turn = True
            return LOOK_TAP_GAP
        self.phase, self.walked_at, self.push = "walk", round(t["began"], 1), None
        return 0.0
