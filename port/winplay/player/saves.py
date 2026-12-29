"""Save and resume through the menus.

The game saves its latest checkpoint. If that checkpoint is too old, defer a --save-at request
to a later volume. A stuck unit uses the same menus to return to its checkpoint without keeping a copy."""

import os

from winplay.player.common import GAME_TICKS_PER_SECOND, LEVEL_BACK_SAME, VOLUME_COUNT_SPEC
from winplay.player.pushes import release_sticks

SAVE_ASK = "save-now"           # a file of this name in the run's folder asks for a save at once
SAVE_CHECKPOINT = "g_game_state_globals+0x2518:u32"      # the game time of the newest checkpoint
SAVE_AGE = 900                  # ticks: a newer one is worth a save
# The pause menu, four entries down to "save and quit", then up to the yes of its question.
SAVE_QUIT = (("+1", "start-button"), ("+4", "dpad-down"), ("+2", "dpad-down"), ("+2", "dpad-down"),
             ("+2", "dpad-down"), ("+3", "a-button"), ("+5", "dpad-up"), ("+3", "a-button"))
SAVE_AGAIN = (("+40", "a-button"), ("+25", "a-button"))     # the main menu's first entry, then the saved game
SAVE_BACK = (("+0", "b-button"), ("+2", "b-button"), ("+2", "b-button"))    # out of a pause that did not quit
SAVE_GONE = 3                   # reads in a row without the level's volumes: it is left
SAVE_LEAVE, SAVE_TRIES = 120.0, 2   # seconds the quit may take (a scene opens no pause), and how often it is tried
SAVE_COPY = 12.0                # seconds to wait before copying the profile, unless the level returns sooner
SAVE_LOAD, SAVE_LOADS = 240.0, 3    # seconds between menu attempts, and maximum attempts
SAVE_SETTLE = 3.0               # seconds to wait after the loaded game's clock starts advancing
SAVES_KEPT = 40                 # the saves the report keeps


class Saves:
    """The saves made, and the ways back by them."""

    def fresh(self):
        self.save_at = set()                        # the volumes a save is made before (--save-at)
        self.save_dues = []                         # those whose save still waits for a new checkpoint
        self.save_ask = None                        # the file that asks for one at once
        self.keep_saves = None                      # copies the profile: called with the volume, or None
        self.saving, self.saves = None, []          # the save that is being made; each one's note

    def begin_resumed(self, second):
        """Begin the level answer in a run from a kept save (--saves-from).
        The player's start is never seen in such a run, so the way file's start line alone gives the frame of its places."""
        self.frame_over = self.resumed = True
        self.ways_off = None                        # (view.py may have turned the ways off for this level: ask again)
        self._row(second, "a run from a kept save: the level answer begins, the player's start frame the way file's", None)

    def save_asked(self):
        """Whether a file asks for a save now; it is taken away."""
        if self.save_ask is None or not os.path.exists(self.save_ask):
            return False
        os.unlink(self.save_ask)
        return True

    def save_due(self, vol):
        """Whether a save requested for VOL or an earlier volume is due now.
        Keeps requests pending if the checkpoint is known to be older than SAVE_AGE ticks.
        Clears all pending requests when it returns True."""
        if vol in self.save_at and vol not in self.save_dues and not any(s["volume"] == vol for s in self.saves):
            self.save_dues.append(vol)
        if not self.save_dues:
            return False
        checkpoint, game_time = self.watch_value(SAVE_CHECKPOINT), self.scripts.game_time()
        if isinstance(checkpoint, int) and isinstance(game_time, int) and game_time - checkpoint > SAVE_AGE:
            if self.save_dues[-1] == vol:
                self._row(self.last_second, "the save before volume %d waits: the game's newest checkpoint is %d s old" % (
                    vol, (game_time - checkpoint) // GAME_TICKS_PER_SECOND), None)
            return False
        self.save_dues = []
        return True

    def begin_save(self, view, pad, now, second, vol, r, back=None):
        """Send the save-and-quit presses and leave the remaining steps to save_step().
        BACK gives the reason for returning to a checkpoint without keeping a separate copy."""
        note = {"volume": vol, "run second": round(second, 1), "game time": self.time_high, "left at": None,
                "kept as": None, "files": None, "level at": None, "to": None, "went on at": None, "why": None}
        if back is not None:
            note["back"] = back
            self.stuck_tries += 1
        if len(self.saves) < SAVES_KEPT:
            self.saves.append(note)
        self.end_hunt("the game is saved", second)
        self.let_go(view, pad, now, "the game is saved")
        #   phase, at, tries            "quit", "menu" or "load", since when, and how often its presses were made
        #   out                         the reads in a row without the level
        #   last, runs                  the game time that a later reading must exceed, and the run second when
        #                               a reading first exceeds it
        #   count, note                 the level's trigger volumes, by which it is known; the note in the report
        self.saving = {"phase": "quit", "at": second, "out": 0, "tries": 1, "note": note, "last": None,
                       "count": self.watch_value(VOLUME_COUNT_SPEC)}
        self._row(second, "back to the level's checkpoint: %s" % back if back is not None else
                  "the game saved and quit%s" % (
                      " (asked for)" if vol is None else " before volume %d's wait is gone for" % vol), r)
        self.save_presses(view, pad, now, SAVE_QUIT, "the game saved and quit", True)

    @staticmethod
    def save_presses(view, pad, now, taps, note, still=False):
        """The TAPS [(when, button)]; STILL: the sticks let go first."""
        steps = release_sticks() if still else []
        view._step(pad, now, steps + [("tap", [button], when) for when, button in taps], "the level: " + note)

    def save_step(self, view, pad, now, second):
        """Advance through quit, menu and load. Return True while this poll belongs to the save sequence.
        Recognize the returning level by its trigger volume count. Keep waiting after the last menu attempt."""
        s = self.saving
        if s is None:
            return False
        note, count = s["note"], self.watch_value(VOLUME_COUNT_SPEC)
        here = count is not None and count == s["count"]
        if s["phase"] == "quit":
            return self.save_quit(view, pad, now, second, here)
        if note["kept as"] is None and self.keep_saves is not None and "back" not in note and \
                (here or second - (note["left at"] or second) >= SAVE_COPY):
            note["kept as"], note["files"] = self.keep_saves(note["volume"])
        game_time = self.scripts.game_time()
        if s["phase"] == "menu":
            if here:
                s.update(phase="load", last=game_time)
                note["level at"] = round(second, 1)
            elif second - s["at"] > SAVE_LOAD and s["tries"] < SAVE_LOADS:
                s.update(at=second, tries=s["tries"] + 1)
                self.save_presses(view, pad, now, [("+0", "a-button"), *SAVE_AGAIN[1:]], "back to the saved game, again")
            return True
        self.save_loaded(view, pad, now, second, game_time)
        return True

    def save_quit(self, view, pad, now, second, here):
        """Wait for the level to disappear, then send the menu presses to reload the save.
        HERE says whether the level is still visible in the readings. Retry a timed-out quit.
        Return False only when the last attempt fails and play can continue."""
        s = self.saving
        s["out"] = 0 if here else s["out"] + 1
        if s["out"] >= SAVE_GONE:
            s.update(phase="menu", at=second, tries=1)
            s["note"]["left at"] = round(second, 1)
            self._row(second, "the level is left: the menus back to its save", None)
            self.save_presses(view, pad, now, SAVE_AGAIN, "back to the saved game")
        elif second - s["at"] > SAVE_LEAVE:
            self.save_presses(view, pad, now, SAVE_BACK, "the pause closed")
            if s["tries"] >= SAVE_TRIES:
                s["note"]["why"] = "the level was not left in %g s, %d times" % (SAVE_LEAVE, s["tries"])
                self.saving = None
                self._row(second, "no save: %s; the answer goes on" % s["note"]["why"], None)
                return False
            s.update(at=second, tries=s["tries"] + 1)
            self.save_presses(view, pad, now, SAVE_QUIT, "the game saved and quit, again")
        return True

    def save_loaded(self, view, pad, now, second, game_time):
        """Let the player go on SAVE_SETTLE run seconds after the loaded game's clock first advances.
    The current game time must still exceed the baseline."""
        s = self.saving
        if game_time is None:
            return
        if s["last"] is None or game_time <= s["last"]:
            s["last"] = game_time
            return
        if second - s.setdefault("runs", second) < SAVE_SETTLE:
            return
        s["note"]["to"], s["note"]["went on at"], self.saving = game_time, round(second, 1), None
        if self.stuck_to is not None and abs(game_time - self.stuck_to) > LEVEL_BACK_SAME:
            self.stuck_tries = min(self.stuck_tries, 1)     # (another checkpoint than the last time)
        self.stuck_to = game_time
        self.set_back(view, pad, now, second, game_time, "saved and gone on from the save")
        self.time_high = game_time
