"""Check campaign saves, restarts and changes of level against samples from the running game.
See docs/campaign.md, "A campaign, held against the game's own rules"."""

from person.reading import CAMPAIGN

STORE = "g_game_state_globals"       # Begins with s_game_state_globals (include/saves/game_state_memory.h).
STORE_SAVED, STORE_TIME = 0x2, 0x2518

# Allow up to twice the game's 30 ticks per second between samples, plus a fixed margin.
ALLOWED_TICKS_PER_SECOND = 60
TICK_MARGIN = 15
EXTRA_TICKS_WITHOUT_CHECKPOINT = 90


def last_save(memory):
    """Read the checkpoint selection flag and the last save tick from the game's memory.
    The flag can be set even if the checkpoint write fails."""
    store = memory.at(STORE)
    return (memory.word(store + STORE_SAVED, "<B"), memory.word(store + STORE_TIME, "<i")) if store else (None, None)


class Look:
    """One sample of the game's state and campaign progress.
    SECONDS measures elapsed run time, WHERE identifies the map and TICK is game time.
    SAVED indicates a selected checkpoint and AT is the last save's game tick."""

    def __init__(self, seconds, state, where, tick, saved, at):
        self.seconds, self.state, self.where, self.tick, self.saved, self.at = seconds, state, where, tick, saved, at


class Progress:
    """Compare successive samples passed to look(). Log campaign events and mark violations with FAULT."""

    def __init__(self, note):
        self.note, self.last, self.counts, self.faults = note, None, {}, 0
        self.pending_resume = None     # Expected on resume (map, tick to resume at, whether a save existed).
        self.pending_setback = None    # Pending tick decrease (report, fault, map, tick before the decrease).

    def tell(self, what, words, fault=None):
        """Count that WHAT happened and write it down, with the FAULT if it was one."""
        self.counts[what] = self.counts.get(what, 0) + 1
        self.note("%s: %s%s" % (what, words, "; FAULT " + fault if fault else ""))
        self.faults += bool(fault)

    def look(self, seconds, state, where, tick, saved, at):
        """Hold a look at the game against the one before, and tell what happened to the campaign between them."""
        if state is None or tick is None or at is None:
            return
        was, now = self.last, Look(seconds, state, where, tick, saved, at)
        self.last = now
        if was is None:
            return
        previous_level_tick = self.resolve_pending_setback(was, now)
        if state != CAMPAIGN:
            if was.state == CAMPAIGN and self.pending_resume is None:
                self.leaves(was)
        elif self.pending_resume is not None:
            if tick:                        # (0 until a saved level is read back)
                self.comes_back(was, now)
        elif was.state != CAMPAIGN:
            self.tell("BEGAN", "map %s at tick %s" % (where, tick))
        elif where != was.where:
            self.tell("NEW LEVEL", "map %s at tick %s, the one before was left at %s" % (where, tick, previous_level_tick))
        else:
            self.goes_on(was, now)

    @staticmethod
    def most_ticks_between(was, now):
        """The ticks that can have passed since the last look, at the most."""
        return (now.seconds - was.seconds) * ALLOWED_TICKS_PER_SECOND + TICK_MARGIN

    def resolve_pending_setback(self, was, now):
        """Resolve a tick decrease from the previous sample. At a level boundary the tick can reset
        one sample before the map changes. In that case return the tick before the reset.
        Otherwise report the setback, if any, and return the previous sample's tick."""
        if not self.pending_setback:
            return was.tick
        words, wrong, there, left_at = self.pending_setback
        self.pending_setback = None
        if now.state == CAMPAIGN and now.where != there:
            return left_at
        self.tell("SET BACK", words, wrong)
        return was.tick

    def leaves(self, was):
        """Record the tick we expect game_state_save_to_profile to keep: the last save's tick if one exists,
        otherwise the current tick."""
        self.pending_resume = was.where, was.at if was.saved else was.tick, bool(was.saved)
        self.tell("LEFT", "map %s at tick %s, its last save at %s" % (
            was.where, was.tick, was.at if was.saved else "none yet"))

    def comes_back(self, was, now):
        """Compare the first nonzero tick on return with the expected resume tick.
        A resume is pending, so another map is a fault. With a zero expected tick the level begins."""
        place, kept, had_checkpoint = self.pending_resume
        self.pending_resume = None
        if now.where != place or not kept:
            self.tell("BEGAN", "map %s at tick %s" % (now.where, now.tick),
                      None if now.where == place else "the profile had map %s at tick %s" % (place, kept))
            return
        latest = kept + self.most_ticks_between(was, now)
        if not had_checkpoint:
            latest += EXTRA_TICKS_WITHOUT_CHECKPOINT
        self.tell("WENT ON", "map %s at tick %s, the profile had %s" % (now.where, now.tick, kept),
                  None if kept <= now.tick <= latest else "the game went on at %s" % now.tick)

    def goes_on(self, was, now):
        """Check two samples of the same level for a restart, a return to a save or a new save."""
        earliest_save = was.tick            # the first tick that a save made since the last look can be of
        if now.tick < was.tick:
            if not now.saved:               # (a level read anew has no save: g_game_state_globals's has_selected_save)
                self.tell("BEGUN AGAIN", "map %s from tick %s to %s, with no save" % (now.where, was.tick, now.tick))
                return
            latest = was.at + self.most_ticks_between(was, now)
            wrong = None if was.at <= now.tick <= latest else "the save is of tick %s" % was.at
            self.pending_setback = "map %s from tick %s to %s, the save at %s: %d ticks lost" % (
                now.where, was.tick, now.tick, was.at, was.tick - now.tick), wrong, now.where, was.tick
            earliest_save = min(was.at, now.tick)
        if now.at != was.at or (now.saved and not was.saved):
            # A game that went back to its last save since the last look can have made a new one from that save's time on. One
            # tick less is let pass.
            wrong = None if earliest_save - 1 <= now.at <= now.tick else \
                "it can be of tick %s to %s" % (earliest_save - 1, now.tick)
            self.tell("SAVED", "map %s, the save's time %s, now at tick %s" % (now.where, now.at, now.tick), wrong)
