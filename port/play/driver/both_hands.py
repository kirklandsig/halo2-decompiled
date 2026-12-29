"""A weapon in each hand: when the unit takes a second one beside the first, and the left hand's trigger.

The game lets go of the left weapon at a blow, and with one in that hand the left trigger fires it and throws no
grenade (player_control_gamepad_input.cpp). So the driver strikes with both hands full only once they are empty."""
from driver import watches
from driver.geometry import flat

# held down, the button takes the weapon on the floor into the left hand; a short press puts that one down again
TAKE_LEFT = "press y-button 25t"
NEAR = 3.0                  # so far the unit goes for a second one
MAX_WEAPON_AGE_TICKS = 60   # how long a sighting on the ground is good for


class BothHands:
    """What is in the left hand is in s["left"], a Make (objects.py) or None. s["beside"] lists the weapons that lie
    about and fit there, as (place, tick of the look)."""

    def left_hand(self, tick, reads, makes):
        """Record what the left hand holds. Log when it gains a weapon or becomes empty."""
        s, before = self.s, self.s.get("left")
        s["left"] = makes.get(watches.weapon_held(reads, watches.LEFT))
        if bool(s["left"]) != bool(before):
            self.log("t%d %s" % (tick, "a weapon in the left hand too" if s["left"] else
                                 "the left hand is empty again"))

    def fits_left(self, make):
        """Whether a weapon of this make can be held beside the one in the right hand, and answers the same pull of
        the trigger."""
        right = self.s.get("in_hand")
        return bool(right and make and right.pairs and make.pairs and right.pull == make.pull)

    def wants_left(self, tick):
        """Whether the unit, unhurt and with rounds in a weapon that leaves the left hand free, may look for a second
        one. Not on the fifth level's platform, where it needs its grenades."""
        s = self.s
        right = s.get("in_hand")
        return bool(right and right.pairs and not s.get("left") and (s.get("rounds") or (0,))[0] and self.calm(tick)
                    and s.get("on_deck") is None and self.goal not in ("platform5", "aboard5"))

    def begin_take_left(self, tick, pos):
        """A short trip to a weapon for the left hand, or None. None while an enemy is near: it can be one that the unit
        has just run past."""
        s = self.s
        if not self.wants_left(tick) or not self.alone(pos):
            return None
        near = [place for place, seen in s.get("beside", ()) if 0 <= tick - seen <= MAX_WEAPON_AGE_TICKS
                and flat(place, pos) <= NEAR and self.can_fetch(place, pos)]
        if not near:
            return None
        place = min(near, key=lambda p: flat(p, pos))
        s["beside"] = []
        s.setdefault("weapons_tried", []).append((place, tick))
        self.log("t%d a second weapon at %s, %.1f away: into the left hand" % (
            tick, self.where(place), flat(place, pos)))
        return self.new_take(tick, place, left=True)

    def with_both_triggers(self, lines):
        """Return the right trigger commands and copy them to the left trigger while both hands hold weapons.
        When the left hand loses its weapon, release its trigger once if it was in use.
        Sending new commands cancels any pending release."""
        if not self.s.get("left"):
            return lines + [(0, "up left-trigger")] * self.s.pop("left_trigger", False)
        self.s["left_trigger"] = True
        return lines + [(at, line.replace("right-trigger", "left-trigger")) for at, line in lines]
