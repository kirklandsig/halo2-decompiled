"""port/winplay/player/progress.py: whether the player gets on, and when it is to go back to the level's checkpoint.

A unit can end where no way leads on: on the floor below a way it fell from, or behind something no plan knows of. The game's
own save and quit goes back to its newest checkpoint, so that is done once the unit has not got on for a while."""

from winplay.geometry import flat
from winplay.player.common import DOOR_KEPT, DOOR_KEPT_MOST, STAND_NOBODY, STUCK_DROP
from winplay.player.way_files import way_name

STUCK_DROPPED = 12.0            # minimum seconds after a fall before considering a checkpoint reload
STUCK_AFTER = 240.0             # seconds without getting on
STUCK_BACKS = 3                 # so often in a row it is gone back to one checkpoint
STUCK_STEP = 1.5                # minimum horizontal or vertical distance from each recorded place
STUCK_PLACES = 60               # so many new places count; further along a way counts besides


class Progress:
    """When the player last got on, and why it is taken to be stuck."""

    def fresh(self):
        self.stuck_on = True                    # (the checks also play without the rule)
        self.gain_mark = None                   # the waits passed and what the script did then
        self.gain_places = []                   # the places it stood in since
        self.gain_along = {}                    # the fewest places left on each way since, by its volume
        self.stuck_tries, self.stuck_to = 0, None   # recovery attempts and the game time of the last loaded save
        Progress.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.gain_at = None                     # when the unit last got on
        self.dropped = None                     # the fall off a way: {"second", "height", "volume", "passed"}

    def playing(self):
        """Return True after a trip begins, while standing for a script, after a recorded pass or on a resumed level.
        The record of earlier walks carries over to later levels.
        During the opening scene before play begins, nearby units may have no team yet."""
        return bool(self.hops or self.passed) or self.resumed or self.stand_for is not None

    def busy(self, second, threads):
        """Whether the unit is held up by something with an end of its own: a fight, a fetch, a hold, a door kept shut."""
        door = self.door_kept
        return any(one is not None for one in (self.fight, self.fetch, self.ambush, self.back_rest, self.retreat)) or \
            self.hold is not None and self.hold["to"] is None or self.search is not None and self.planner is None or \
            any(note["to"] is None for note in self.early.values()) or \
            door is not None and second - door["last"] <= DOOR_KEPT and second - door["from"] <= DOOR_KEPT_MOST and \
            bool(door["others"] or self.for_the_living(threads))

    def gained(self, second):
        """The unit got on by something note_gain() does not see: a stroke, a ride."""
        self.gain_at = second

    def note_gain(self, r, second, threads):
        """Update the time of the unit's last progress.
        A change in the counts of passed waits, distinct volumes passed, levels or resets starts a new record of places.
        A change in the tracked script's activity does too.
        While the unit is busy, restart the timer without clearing that record. Otherwise count a new place
        or fewer places left on a route to the same volume as progress."""
        u = r.get("unit center")
        script, _ = self.stand_for or self.target or (None, None)
        doing = repr(sorted((t.function, repr(t.expression)) for t in threads or [] if script is not None and t.script == script))
        mark = (len(self.passed), len(self.went), len(self.levels), len(self.backs), doing)
        if self.gain_at is None or mark != self.gain_mark:
            self.gain_mark, self.gain_places, self.gain_along = mark, [list(u)] if u else [], {}
            self.gain_at = second
            return
        if self.busy(second, threads):
            self.gain_at = second
            return
        # Count the fewest places left for each volume. Routes to the same volume share that count.
        way = self.current_way
        left = len(way["places"]) - way["at"] if way is not None else None
        if left is not None and left < self.gain_along.get(way["volume"], left + 1):
            self.gain_along[way["volume"]] = left
            self.gain_at = second
        elif u and len(self.gain_places) < STUCK_PLACES and all(
                flat(u, q) >= STUCK_STEP or abs(u[2] - q[2]) >= STUCK_STEP for q in self.gain_places):
            self.gain_places.append(list(u))
            self.gain_at = second

    def stuck(self, r, second):
        """Why the level's own checkpoint is to be gone back to, or None."""
        if not self.stuck_on or self.saving is not None or self.gain_at is None or self.stuck_tries >= STUCK_BACKS or \
                self.trip is None and self.stand_for is None:
            return None
        drop = self.dropped
        if drop is not None and len(self.passed) != drop["passed"]:
            drop = self.dropped = None          # (a wait has passed since: the drop led on)
        if drop is not None and self.current_way is None and self.planned is None and \
                second - drop["second"] >= STUCK_DROPPED:
            below = drop["height"] - r["unit center"][2]
            if below > STUCK_DROP:
                return "it dropped %.1f off the way to %s and no way leads up again" % (below, way_name(drop["volume"]))
            self.dropped = None
        seconds_without_contact = self.nobody(second)
        if seconds_without_contact >= STAND_NOBODY:
            return "nobody was found for %.0f s, and script %d waits for a squad's end" % (
                seconds_without_contact, self.nobody_for)
        if self.trip is not None and second - self.gain_at >= STUCK_AFTER and (self.target or self.stand_for):
            return "it did not get on for %.0f s" % (second - self.gain_at)
        return None
