"""port/winplay/player/guide.py: the player follows the first level's guide (--answer-follow).

Once its control is used, the level sends the guide on and waits. The player walks after the guide until near, turns the
view onto it and follows again once it moves farther away."""

import math

from winplay.geometry import angles, bearing, distance, flat, off
from winplay.player.common import DEVICE_PRESS_READS, FOLLOW_STEP_READS, FOLLOW_SWEEP, FOLLOW_UNDER
from winplay.player.device import DeviceAnswer
from winplay.player.pushes import held, reads_for

FOLLOW_OBJECT = 168             # the guide's object index in the first level
FOLLOW_NEAR = 1.5               # near enough: the player stops and faces the guide
FOLLOW_FAR = 2.0                # once near, the player walks again only when the guide is this far
FOLLOW_AIM = 20.0               # degrees: a walk only once the view points this near the guide
FOLLOW_FACE = 15.0              # degrees of turn, when near, before the view is turned onto it
FOLLOW_PITCH = 20.0             # degrees up or down from the guide's place, when near
FOLLOW_WALK_READS = 8           # the most reads of a walk push
FOLLOW_GONE = 0.05              # the guide read at the world's origin (0, 0, 0 within this) is not read
FOLLOW_PRESS_EVERY = 10.0       # --follow-press: seconds between two presses while near and facing it
MOVES_KEPT, PRESSES_KEPT = 200, 400     # the guide's places and the presses kept; the report takes the first 60 places
FOLLOW_ROW_KEYS = ("run second", "what", "turned", "up-down change", "moved", "to the guide", "guide moved",
                   "guide")


def follow_specs(obj=FOLLOW_OBJECT):
    """The watches the follow answer reads, by role: the followed object's place (+0x64 of its object, as the player's) and
    its header's type."""
    header = 12 * obj
    return {"guide": "g_object_headers->0x44->0x%x->0x64:f32x3" % (header + 8),
            "guide type": "g_object_headers->0x44->0x%x:u8" % (header + 3)}


class FollowAnswer(DeviceAnswer):
    """Driven by ViewAnswer after its DeviceAnswer is done, with that one's pushes. COLS: follow_specs()'s columns and the
    camera's."""

    name = "follow"

    def __init__(self, cols, obj=FOLLOW_OBJECT, near=FOLLOW_NEAR, press=False, buttons=("x-button",),
                 every=FOLLOW_PRESS_EVERY):
        DeviceAnswer.__init__(self, cols)
        self.init_args = (cols, obj, near, press, buttons, every)
        self.obj, self.near_at = obj, near
        self.press, self.pressed_at = press, None  # --follow-press: a button while near and facing it,
        self.buttons, self.every = tuple(buttons), every    # the buttons of --follow-buttons in turn, every EVERY s
        self.pressed = []           # [(run second, button)] (the first 400)
        self.state = "waiting"      # waiting, follow, near
        self.began = None           # run second the follow began (the device test answered)
        self.walks, self.turns, self.steps_aside = 0, 0, 0
        self.guide_first, self.guide_last, self.guide_path = None, None, 0.0
        self.guide_moves = []       # [(run second, place)] each time the guide had moved 0.5 or more
        self.nearest, self.farthest = None, None
        self.near_since, self.near_seconds, self.times_near = None, 0.0, 0
        self.player_first, self.player_path = None, 0.0
        self.player_last = None
        self.sweep = 0              # steps aside since the last walk that moved
        self.tracked_at = None      # the newest read taken into the paths above

    def read(self, samples, after=None):
        """(a guide at the world's origin is not there yet)"""
        r = self.newest_read(samples, after, ("guide",))
        return r if r is None or distance(r["guide"], (0.0, 0.0, 0.0)) >= FOLLOW_GONE else None

    def _row(self, second, what, r, **extra):
        row = {"run second": round(second, 1), "phase": self.name, "what": what}
        if r:
            row["to the guide"] = round(flat(r["point"], r["guide"]), 2)
            row["guide"] = "%.2f %.2f %.2f" % tuple(r["guide"])
        row.update(extra)
        self.rows.append(row)
        return row

    def track(self, r, second):
        g, p = r["guide"], r["point"]
        if self.guide_first is None:
            self.guide_first = list(g)
            self.guide_moves.append((round(second, 1), list(g)))
        if self.guide_last is not None:
            self.guide_path += distance(self.guide_last, g)
        if distance(self.guide_moves[-1][1], g) >= 0.5 and len(self.guide_moves) < MOVES_KEPT:
            self.guide_moves.append((round(second, 1), list(g)))
        self.guide_last = list(g)
        if self.player_first is None:
            self.player_first = list(p)
        if self.player_last is not None:
            self.player_path += flat(self.player_last, p)
        self.player_last = list(p)
        d = flat(p, g)
        self.nearest = d if self.nearest is None else min(self.nearest, d)
        self.farthest = d if self.farthest is None else max(self.farthest, d)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        if self.began is None:
            self.began, self.state = second, "follow"
        r = self.read(samples)
        if r and r["second"] != self.tracked_at:
            self.tracked_at = r["second"]
            self.track(r, second)
        if self.push:
            judged = self.judge_push(view, pad, now, second, samples, r)
            if judged is None:
                return
            push, seen = judged
            if push["kind"] == "walk":
                self.rows[-1]["guide moved"] = round(distance(push["before"]["guide"], seen["guide"]), 2)
        if r is not None:
            self.act(view, pad, now, second, r)

    def act(self, view, pad, now, second, r):
        p, g = r["point"], r["guide"]
        away = flat(p, g)
        want = off(angles(r["direction"])[1], bearing(p, g))
        if away <= self.near_at + (FOLLOW_FAR - FOLLOW_NEAR if self.state == "near" else 0.0):
            self.stay_near(view, pad, now, second, r, away, want)
            return
        if self.state == "near":
            self.near_seconds += second - self.near_since
            self.near_since = None
            self._row(second, "the guide %.2f away: after it" % away, r)
        self.state = "follow"
        if self.blocked >= 2:
            self.sweep += 1
            self.steps_aside += 1
            self.step_aside(view, pad, now, second, r, FOLLOW_SWEEP[(self.sweep - 1) % len(FOLLOW_SWEEP)], FOLLOW_STEP_READS)
        elif abs(want) > FOLLOW_AIM:
            self.turns += 1
            self._turn(view, pad, now, second, r, want, "toward the guide")
        else:
            self.walks += 1
            reads = reads_for(away - 0.8 * self.near_at, max(self.walk_rate, 0.01), FOLLOW_WALK_READS)
            self._push(view, pad, now, second, r, "walk", held("left", ["0", "1"], reads),
                       "the follow: forward %d reads, %.2f to the guide" % (reads, away), reads=reads)

    def stay_near(self, view, pad, now, second, r, away, want):
        """Near the guide: the view kept on it, and a button pressed now and then (--follow-press)."""
        p, g = r["point"], r["guide"]
        if self.state != "near":
            self.state, self.near_since, self.times_near, self.blocked = "near", second, self.times_near + 1, 0
            self._row(second, "near the guide", r)
        if away >= FOLLOW_UNDER:
            if abs(want) > FOLLOW_FACE:
                self.turns += 1
                self._turn(view, pad, now, second, r, want, "onto the guide")
                return
            tilt = math.degrees(math.atan2(g[2] - p[2], max(away, 0.01))) - angles(r["direction"])[0]
            if abs(tilt) > FOLLOW_PITCH:
                self.tilt(view, pad, now, second, r, tilt)
                return
        if self.press and (self.pressed_at is None or second - self.pressed_at >= self.every):
            button = self.buttons[self.presses % len(self.buttons)]
            self.pressed_at = second
            self.presses += 1
            if len(self.pressed) < PRESSES_KEPT:
                self.pressed.append((round(second, 1), button))
            self._push(view, pad, now, second, r, "press", [("press", [button, "%dr" % DEVICE_PRESS_READS])],
                       "the follow: %s (%.2f from it)" % ("the action button" if button == "x-button" else "the " + button,
                                                          away), notes=2)

    def judge(self, view, p, r, second):
        DeviceAnswer.judge(self, view, p, r, second)
        if p["kind"] == "walk" and self.blocked == 0:
            self.sweep = 0

    def summary(self):
        near = self.near_seconds + (0.0 if self.near_since is None else max(0.0, self.last_second - self.near_since))
        return {"object": self.obj, "state at the end": self.state,
                "began at run second": None if self.began is None else round(self.began, 1),
                "walks": self.walks, "turns": self.turns, "steps aside": self.steps_aside,
                "presses": self.presses if self.press else None,
                "buttons": list(self.buttons) if self.press else None, "pressed": self.pressed,
                "row count": len(self.rows), "times near": self.times_near, "seconds near": round(near, 1),
                "nearest": None if self.nearest is None else round(self.nearest, 2),
                "farthest": None if self.farthest is None else round(self.farthest, 2),
                "guide read": self.guide_first is not None,
                "guide path": round(self.guide_path, 2), "guide moves": self.guide_moves[:60],
                "guide from start": None if self.guide_first is None else
                round(distance(self.guide_first, self.guide_last), 2),
                "player path": round(self.player_path, 2),
                "player from start": None if self.player_first is None else
                round(flat(self.player_first, self.player_last), 2),
                "degrees per read": round(self.turn_rate, 2), "walk per read": round(self.walk_rate, 3),
                "problem": self.problem}
