"""Saved games: a save made on the way and gone on from, and the way back to the last checkpoint."""
import os

from driver import levels, watches
from driver.level_changes import ready_after_load
from driver.look import LET_GO

# Button presses, each with the seconds since the one before it.
# QUIT_LINES takes the pause screen's last item, then the dialog's first choice (it opens on its second, cancel).
# AGAIN_LINES goes from the main menu to the campaign's saved game (its first entry when there is one,
# settings_and_options_screens.cpp). BACK_LINES takes the pause screen's second item, back to the last checkpoint,
# which asks nothing (pause_game.cpp).
QUIT_LINES = ("+1 tap start-button", "+4 tap dpad-down", "+2 tap dpad-down", "+2 tap dpad-down",
              "+2 tap dpad-down", "+3 tap a-button", "+5 tap dpad-up", "+3 tap a-button")
AGAIN_LINES = ("+40 tap a-button", "+25 tap a-button")
BACK_LINES = ("+1 tap start-button", "+4 tap dpad-down", "+3 tap a-button")
MIN_PLAY_VOLUMES = 41  # Minimum trigger volume count for level_loaded to report a loaded level.
SAVE_GOALS = "2"            # the goals before which run.py --keep-saves asks for a save (the save_at option)
# A save by goal waits if the game's last known checkpoint is more than SAVE_AGE ticks old. One put off for
# that may still be made at this goal or one of the next SAVE_LATE goals
SAVE_AGE, SAVE_LATE = 600, 2
# A unit counts as shut in after so many ticks before one volume within a square of so much
PEN, PEN_TICKS = 14.0, 4500


def level_loaded(volume_count):
    """Return True when the trigger volume count indicates a loaded level, as in Driver.sample."""
    return isinstance(volume_count, int) and volume_count >= MIN_PLAY_VOLUMES


class Saves:
    """The pause screen's quit and its way back."""

    def save_asked_for(self, seconds, tick, pos, goal):
        """Starts a save requested by save-now or due at the second named by save_by. True when begun.
        The file waits for a recent checkpoint unless it says "at once", with tick zero as the default checkpoint.
        It waits through the scene that puts the unit into a flying vehicle, where the pause does not open.
        The driver removes the file before starting the requested save."""
        s = self.s
        ask = os.path.join(self.folder, "save-now") if self.folder and goal != "scene7" else None
        if ask and os.path.exists(ask):
            with open(ask) as f:
                at_once = f.read().strip() == "at once"
            if at_once or 0 <= tick - (s.get("checkpoint") or 0) <= SAVE_AGE:
                os.remove(ask)
                self.save(seconds, tick, pos)
                return True
        if self.o["save_by"] and seconds >= max(self.o["save_by"], s.get("save_wait", 0)) and \
                not s.get("saved_by") and s.get("save_fails", 0) < 3:
            s["saved_by"] = True
            self.save(seconds, tick, pos)
            return True
        return False

    def save_by_goal(self, seconds, tick, reads, pos, goal):
        """Start a save requested by save_at and return True when it begins.
        Wait at least 60 ticks after the way to the goal opens. If the last known checkpoint is too old,
        keep trying at this goal and up to SAVE_LATE goals beyond it."""
        s, (due, due_index) = self.s, self.s.get("save_due") or (None, None)
        if due is not None and not due_index <= s["goal"] <= due_index + SAVE_LATE:
            due = s["save_due"] = None
        if not (due is not None or str(goal) in self.o["save_at"].split(",")) or goal in s.setdefault("saved_for", []) or \
                self.hold(goal, tick):
            return False
        before, since = s.get("save_from") or (None, tick)
        if before != goal or tick < since:
            since = tick
        s["save_from"] = (goal, since)
        last, waited = reads.get(watches.CHECKPOINT), tick - since >= 60
        fresh = not isinstance(last, int) or not 0 < last <= tick or tick - last <= SAVE_AGE
        if waited and fresh:
            s["saved_for"] += [goal] + ([due] if due is not None else [])
            s["save_due"] = None
            self.save(seconds, tick, pos)
            return True
        if waited and due is None:
            s["save_due"] = (goal, s["goal"])
            self.log("t%d: no save before goal %s yet: the game's last checkpoint is of tick %d" % (tick, goal, last))
        return False

    def save(self, seconds, tick, pos):
        """Quit through the pause screen. In a solo campaign only, the game tries to restore the selected checkpoint
        and saves the resulting state to the profile (src/main/main_quit_and_bsp_switch.cpp).
        The presses are timed in seconds: a paused game makes no ticks."""
        s = self.s
        s["saved"] = tick
        s["saving"] = {"phase": "quit", "at": seconds, "out": 0, "tries": 1}
        self.reset_walk()
        self.log("%.1f s t%d: saving and quitting before goal %s at %s" % (seconds, tick, self.goal, self.where(pos)))
        self.send(LET_GO + QUIT_LINES)

    def saving(self, seconds, tick, prev, volume_count, pos):
        """Follow a save that has begun, by its phase. Return True while the walk must wait.
        "quit" lasts until three samples in a row show no level, "menu" until the level is loaded again and "load"
        until its ticks go on. If the quit has not left the level after 90 seconds, the walk goes on. The menus' presses
        are made again after 240 seconds, twice at most."""
        s, v = self.s, self.s["saving"]
        there = level_loaded(volume_count)
        if v["phase"] == "quit":
            v["out"] = 0 if there else v["out"] + 1
            if v["out"] >= 3:
                v.update(phase="menu", at=seconds)
                self.log("%.1f s: the level is left; the menus back to its save" % seconds)
                self.send(AGAIN_LINES)
            elif seconds - v["at"] > 90:
                s.pop("saving")             # (a scene, say, in which the pause does not open)
                s.pop("saved_by", None)
                s["save_wait"], s["save_fails"] = seconds + 60, s.get("save_fails", 0) + 1
                self.log("%.1f s: the level was not left in 90 s: the pause closed and the walk goes on" % seconds)
                self.send(["+0 tap b-button", "+2 tap b-button", "+2 tap b-button"])
                return False
            return True
        if v["phase"] == "menu" and not there:
            if seconds - v["at"] > 240 and v["tries"] < 3:
                v.update(at=seconds, tries=v["tries"] + 1)
                self.log("%.1f s: no level after 240 s: the menus' presses again" % seconds)
                self.send(["+0 tap a-button", "+25 tap a-button"])
            return True
        if v["phase"] == "menu":
            v.update(phase="load", at=seconds)
            self.log("%.1f s: the level is loaded again (tick %s)" % (seconds, tick))
        if not ready_after_load(pos, prev, tick):
            return True
        s.pop("saving")
        self.log("%.1f s: the save goes on (tick %d, left at %d) at %s" % (seconds, tick, s["saved"], self.where(pos)))
        return False

    def shut_in(self, seconds, tick, pos, goal):
        """Request a checkpoint restore if the unit is trapped. Return True when the request is sent.
        On levels four through seven, the unit counts as trapped if it stays within a square of side PEN
        for PEN_TICKS at one volume goal. The checkpoint must predate that stay.
        Clear the record while hold_said marks a door wait and at NO_PEN goals, where a long stay is expected.
        During a fight, keep measuring the stay but wait until the fight ends to request a restore.
        Request at most two restores per goal."""
        s, pen = self.s, self.s.get("pen")
        if not 4 <= self.level <= 7 or not isinstance(goal, int) or goal in levels.NO_PEN or s.get("hold_said"):
            s.pop("pen", None)
            return False
        if not pen or pen["goal"] != goal or pen["t0"] > tick:
            pen = s["pen"] = {"goal": goal, "t0": tick, "box": [pos[0], pos[0], pos[1], pos[1]]}
        x0, x1, y0, y1 = pen["box"]
        pen["box"] = x0, x1, y0, y1 = min(x0, pos[0]), max(x1, pos[0]), min(y0, pos[1]), max(y1, pos[1])
        if max(x1 - x0, y1 - y0) > PEN:
            pen.update(t0=tick, box=(pos[0], pos[0], pos[1], pos[1]))
        last, gone = s.get("checkpoint"), s.setdefault("sent_back", {})
        if tick - pen["t0"] < PEN_TICKS or (s.get("fight") or {}).get("on") or gone.get(goal, 0) >= 2 or \
                not isinstance(last, int) or not 0 < last < pen["t0"]:
            return False
        gone[goal] = gone.get(goal, 0) + 1
        s.pop("pen")
        s.pop("pending", None)
        self.log("%.1f s t%d: %d ticks before volume %s within %.0f, at %s: back to the checkpoint of tick %d by the "
                 "pause screen (%d)" % (
            seconds, tick, PEN_TICKS, goal, PEN, self.where(pos), last, gone[goal]))
        self.back_to_checkpoint(seconds)
        return True

    def back_to_checkpoint(self, seconds):
        """Request a return to the last checkpoint through the pause screen's second item.
        Send the menu presses before blocking further commands until the restore or timeout."""
        self.s["trigger"] = False
        self.send(LET_GO + BACK_LINES)
        self.s["going_back"] = seconds
