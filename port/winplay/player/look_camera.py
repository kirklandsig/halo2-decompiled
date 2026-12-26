"""port/winplay/player/look_camera.py: the look tests answered by the camera alone (--look-by camera), and the walks after them.

The camera answer tries three directions for the player's look: down, then up, then down again. Each is answered by a
push of the look stick, one view direction at a time, and the next begins only once the camera shows the view gone that way:
a test still waiting when the next push comes the other way would take it as a wish for the other way round. Then the move
stick is tried, and once the camera's point moves the player walks a square spiral, for the next test wants it at a place
near by."""

from winplay.geometry import angles, distance, turn
from winplay.player.look_counts import LOOK_HELD, LOOK_STILL, WALKED

LOOK_ORDER = (-1, 1, -1)        # the camera answer's view directions: down, up, down
LOOK_PUSH, LOOK_SETTLE = 2.0, 1.5   # seconds a look push is held, and from its end until it is judged,
LOOK_QUIET = 3.0                # with the camera held still so long before it: a scene's camera moves.
LOOK_FRAMES = (2.5, 2.0, 2.0)   # each of the three lasts so many frames at least: a busy game reads the stick late
LOOK_GAP = 4.0                  # seconds between the end of a push's judging and the next push
LOOK_ANSWER = 30.0              # degrees of up-down change that are the view's answer; a scene's camera tilts less
LOOK_REACH = 20.0               # and the view ends this far up or down, the way asked; short of it, the same push again
LOOK_TURN = 5.0                 # nor does the view turn more than this
# A view already this far up or down after so many pushes with no clear answer is there: its test is met. One as far
# the other way, with no push yet that showed the stick's way, has the other way tried. Both only once a push has tilted
# the view, for a menu's camera is held steep and still
LOOK_THERE, LOOK_THERE_PUSHES = 60.0, 2
WALK_TRY = 4.0                  # seconds the move stick is pushed to see whether the player walks
WALK_LEGS = (4, 4, 8, 8, 12, 12, 16, 16, 20, 20, 24, 24)   # the seconds of the spiral's walks
WALK_TURN = 0.5                 # seconds of a full turn right after each walk


class LookByCamera:
    """Answers the look tests by watching the camera, then tries to walk and follows a square spiral.
    A turn has only "kind" and "ends". Other pushes also have "stick", "began", "settle" and "released"."""

    def fresh(self):
        self.begin_camera()

    def begin_camera(self):
        """From the first look test on, at the start and after a set back."""
        self.target = LOOK_ORDER[0]     # the view direction asked for now
        self.unclear_pushes = 0     # pushes in a row with no clear answer from the view
        self.extra = False          # whether this is the look push between two walk tries
        self.leg = 0                # the walks of the spiral so far

    def times(self):
        """The seconds of a look push, of its judging after it and of the stillness before it."""
        return [max(seconds * self.pace, frames * self.frame_time)
                for seconds, frames in zip((LOOK_PUSH, LOOK_SETTLE, LOOK_QUIET), LOOK_FRAMES)]

    def by_camera(self, pad, now, second, samples):
        """One look at the push that is out, or the next one begun."""
        p = self.push
        if p is None:
            if second >= self.next_at:
                self.begin_push(pad, now, second)
            return
        if second < p["ends"]:
            return
        if p["kind"] == "turn":
            self._step(pad, now, [("stick", ["right", "0", "0"])], "the turn's end")
            self.push, self.next_at = None, second
            return
        if p["kind"] == "walk":
            self.end_walk(pad, now, second, samples)
            return
        if not p["released"]:
            self._step(pad, now, [("stick", ["right" if p["kind"] == "look" else "left", "0", "0"])], "the push's end")
            p["released"] = True
        if second < p["ends"] + p["settle"]:
            return
        j = self.judge(samples, p["began"], p["ends"])
        row = {"run second": round(p["began"], 1), "phase": p["kind"], "stick": p["stick"],
               "up-down change": round(j["swing"], 1) if j else None, "moved": round(j["moved"], 2) if j else None,
               "turned": round(j["turned"], 1) if j else None, "quiet before": j["quiet"] if j else None}
        if p["kind"] == "look":
            self.judge_push(p, j, row, samples)
        else:
            self.judge_walk(p, j, row)
        self.rows.append(row)
        self.push, self.next_at = None, p["ends"] + p["settle"] + LOOK_GAP * self.pace

    def begin_push(self, pad, now, second):
        """A push of the look stick, a walk try, or a walk of the spiral."""
        kind, stick, (push, settle, _) = self.phase, 1, self.times()
        if kind == "look":
            stick = -self.target if self.inverted else self.target
            words, note = ["right", "0", "%d" % stick], "look test %d: the view %s" % (
                min(self.answers + 1, len(LOOK_ORDER)), "down" if self.target < 0 else "up")
        elif kind == "try":
            words, note, push = ["left", "0", "1"], "a walk tried", max(WALK_TRY * self.pace, push)
        else:
            words, note = ["left", "0", "1"], "walk %d of the spiral" % (self.leg + 1)
            push, settle = WALK_LEGS[self.leg % len(WALK_LEGS)] * self.pace, 0.0
        self._step(pad, now, [("stick", words)], note)
        self.push = {"kind": kind, "stick": stick, "began": second, "ends": second + push, "settle": settle, "released": False}

    def end_walk(self, pad, now, second, samples):
        """The end of a walk of the spiral, and the turn after it."""
        p = self.push
        self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "1", "0"])],
                   "a turn right after walk %d" % (self.leg + 1))
        got = self.window(samples, p["began"], second)
        self.rows.append({"run second": round(p["began"], 1), "phase": "walk", "what": "walk %d, %g s" % (
            self.leg + 1, p["ends"] - p["began"]), "answered": None, "up-down change": None,
            "moved": round(max(distance(got[0][1], q) for _, q, _ in got), 2) if got else None})
        self.leg += 1
        self.push = {"kind": "turn", "ends": second + max(WALK_TURN * self.pace, self.frame_time)}

    def judge(self, samples, began, ends):
        """What the camera did in a push, or None with too few reads: {swing: the widest up-down change from the read before
        it, moved: the point's farthest from there, turned: the widest turn, quiet: whether it was still before the push,
        held: whether the pitch holds steady at the end, pitch: the up-down angle there}."""
        _, settle, quiet = self.times()
        before, during = self.window(samples, began - quiet, began), self.window(samples, began, ends + settle)
        if not before or not during:
            return None
        (_, p0, d0), (_, p1, d1) = before[-1], before[0]
        pitches = [angles(d)[0] for _, _, d in during]
        return {"swing": max((x - angles(d0)[0] for x in pitches), key=abs),
                "moved": max(distance(p0, p) for _, p, _ in during),
                "turned": max(abs(turn(d0, d)[1]) for _, _, d in during),
                "quiet": all(distance(p1, p) < 0.05 and max(abs(a) for a in turn(d1, d)) < LOOK_HELD for _, p, d in before),
                "held": len(pitches) < 2 or abs(pitches[-1] - pitches[-2]) < LOOK_HELD, "pitch": pitches[-1]}

    def judge_push(self, p, j, row, samples):
        """Whether a look push answered its test, and which way the stick goes."""
        row["what"], row["way"] = "the view %s" % ("down" if self.target < 0 else "up"), None
        got = self.window(samples, p["began"], p["ends"] + p["settle"])
        if len(got) >= 2 and max(distance(got[0][1], q) for _, q, _ in got) < LOOK_STILL:
            pitches = [angles(d)[0] for _, _, d in got]
            if max(pitches) - min(pitches) >= LOOK_ANSWER:
                self.view_seen = True       # (even in a push that came too early to judge)
        answered = False
        if j and abs(j["swing"]) >= LOOK_ANSWER and j["moved"] < LOOK_STILL and j["turned"] < LOOK_TURN and j["quiet"] and \
                j["held"]:
            self.unclear_pushes, self.evidence = 0, True
            self.inverted = (j["swing"] > 0) != (p["stick"] > 0)
            row["way"] = "inverted" if self.inverted else "normal"
            if (j["swing"] > 0) == (self.target > 0):
                answered = j["pitch"] * self.target >= LOOK_REACH
                if not answered:
                    row["way"] += ", short of %g degrees: the same push again" % LOOK_REACH
        else:
            self.unclear_pushes += 1
            if j and self.view_seen and self.unclear_pushes >= LOOK_THERE_PUSHES and j["quiet"]:
                if j["pitch"] * self.target >= LOOK_THERE:
                    answered, row["way"] = True, "already there"
                elif not self.evidence and j["pitch"] * self.target <= -LOOK_THERE:
                    self.inverted, self.unclear_pushes = not self.inverted, 0
                    row["way"] = "held the other way: the stick's other way next"
        row["answered"] = answered
        if answered:
            self.unclear_pushes = 0
            self.answers += 1
            self.target = -self.target
            if self.answers == len(LOOK_ORDER) or self.answers > len(LOOK_ORDER) and self.extra:
                self.phase, self.extra = "try", False
        elif self.answers >= len(LOOK_ORDER):
            self.target, self.phase = -self.target, "try"

    def judge_walk(self, p, j, row):
        """Whether a walk try moved the player. If not, a look test may still wait: one look push comes before the next try."""
        walked = bool(j) and j["moved"] >= WALKED
        row.update({"what": "a walk tried", "answered": walked})
        if walked:
            self.phase, self.walked_at = "walk", round(p["began"], 1)
        else:
            self.phase, self.extra = "look", True
