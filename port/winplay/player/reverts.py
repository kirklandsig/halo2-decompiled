"""port/winplay/player/reverts.py: a set back of the first level played (--answer-revert).

The game time falls when the level goes back to its checkpoint, and so it does when another level is loaded: the level's
count of trigger volumes tells the two apart. After a set back every answer begins again from the first look test."""

from winplay.player.common import REVERT_BACK, VOLUME_COUNT_SPEC

REVERT_SPECS = ("g_game_time_globals->0x8:i32", VOLUME_COUNT_SPEC)
REVERT_MOST = 8                 # the set backs answered in a run


class Reverts:
    """What the game time and the count of volumes say."""

    revert_cols = None              # where the two are in a read; None: no set back is looked for

    def fresh(self):
        self.reverts = []           # each one's note
        self.revert_off = None      # why they are no longer looked for, or None
        self.revert_pending = None  # a fall of the game time not judged yet: [run second, the time before, the lowest since]
        self.time_high = None       # the highest game time read since the tests began, or since the last set back
        self.level_count = None     # the level's count of volumes when a look test first passed

    def note_revert(self, pad, now, second, samples):
        """Whether the newest read shows a set back; the answers have begun again then."""
        if self.revert_cols is None or self.revert_off or not samples:
            return False
        if self.volume is not None and self.volume.state == "another level":
            self.revert_off = "the volume answer saw another level at run second %.0f" % second
            return False
        at, v = samples[-1]
        t, count = (v[col] for col in self.revert_cols)
        if t is None:
            return False
        if self.answers > 0 and self.level_count is None:
            self.level_count = count
        if self.revert_pending is None:
            if self.time_high is None or t >= self.time_high:
                self.time_high = t
            elif t <= self.time_high - REVERT_BACK:
                if self.answers == 0 or self.level_count is None:
                    self.time_high = t          # (a level's start, or a scene's end)
                else:
                    self.revert_pending = [at, self.time_high, t]
            return False
        # it is judged once the game time runs on from its lowest: a level's load holds it
        began, high, low = self.revert_pending
        if t < low:
            self.revert_pending[2] = t
        if t <= low or count is None:
            return False
        self.revert_pending, self.time_high = None, t
        if t >= high:
            return False                        # (a read out of turn: no step back after all)
        if count != self.level_count:
            self.revert_off = "the game time went back at run second %.0f with %d trigger volumes (the tests' level has %d): " \
                              "another level" % (began, count, self.level_count)
            return False
        if len(self.reverts) >= REVERT_MOST:
            self.revert_off = "%d reverts answered" % REVERT_MOST
            return False
        self.begin_again(pad, now, second, began, high, low)
        self.time_high, self.level_count = t, None
        return True

    def begin_again(self, pad, now, second, began, high, low):
        """Every answer begins again; the game's look and turn rates, learnt, are kept."""
        self.reverts.append({"run second": round(began, 1), "game time from": high, "game time to": low,
                             "judged at": round(second, 1), "volume count": self.level_count, "phase": self.phase,
                             "look answers": self.answers, "device": self.device.state if self.device else None,
                             "volume": self.volume.state if self.volume else None})
        self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                   "a revert: the sticks let go, the look tests again")
        self.rows.append({"run second": round(began, 1), "phase": "revert", "answered": None,
                          "what": "the game time went back from tick %d to %d in the tests' level (%d trigger volumes), in the "
                                  "%s phase: a revert; the look tests again" % (high, low, self.level_count, self.phase)})
        self.begin_tests("look", second)
        self.begin_camera()
        self.begin_counts(second)
        for after in (self.device, self.follow, self.volume):
            if after is not None:
                after.restart(second)
