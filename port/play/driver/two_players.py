"""What the driver does for a second player of a campaign for two: where it waits for that one, and what it tells it
so that it goes along."""
import math
import struct

from driver import levels, second_player, watches
from driver.geometry import box, inside

# ticks both have to be in a volume whose script waits for both: a script may take as long to look twice
BOTH_FOR = 45
BOTH_MOST = 1800            # and the ticks the second one is waited for at the most: the script may be over


class TwoPlayers:
    """The first player's part in it; the second one's own is second_player.py's."""

    def beside_me(self):
        """The second player. It lives beside what a level's beginning clears."""
        if getattr(self, "other", None) is None:
            self.other = second_player.Second(self.send, self.log)
        return self.other

    def lead_other(self, seconds, tick, reads, pos):
        """The second player's own look at the run, with what the first one does."""
        s = self.s
        if not self.o["menus"].startswith("shared") or reads.get(watches.GAME_STATE) != watches.CAMPAIGN_STATE:
            return
        waits = self.goal in levels.FOR_BOTH
        feels_for_its_way = s.get("search") or 0 <= (tick or 0) - s.get("needs_room", -1000) < 60
        other = self.beside_me()
        other.look(seconds, tick, reads, pos, plays=not self.scene_plays(reads), close=not feels_for_its_way or
                   bool(s.get("both_now")) or waits, into=s.get("both_now"), car=s.get("other_car") or s["seat"] and
                   dict(s["seat"], seats=self.seats_for_players(reads)), turn=self.turn_other, flight=self.flight(tick))
        if s["last_log"] == seconds:
            self.log("%.1f s: %s" % (seconds, other.words()))

    def seats_for_players(self, reads):
        """How many seats of its own a player may take in the vehicle the unit sits in, or None where they are not read.
        (A gun on it is a thing of its own, with one more.)"""
        n, at = (reads.get(w) for w in watches.RIDE_ROOM[1:])
        raw = self.memory(at & 0xffffffff, watches.SEAT_SIZE * n) if isinstance(n, int) and isinstance(at, int) and \
                0 < n <= 64 else None
        return None if raw is None else sum(not struct.unpack_from("<I", raw,
                                                                   watches.SEAT_SIZE * i)[0] & watches.SEAT_CLOSED
                                            for i in range(n))

    def turn_other(self, side, up):
        """A push of the second gamepad's look stick by the game's own rule, as (its line, its ticks): so many
        degrees to the side and up."""
        if self.look is None:
            return "+0 pad 2 stick right 0 0", 1
        stick, ticks = self.stick_for(side, up)
        return "+0 pad 2 stick right %.3f %.3f" % stick, ticks

    def flight(self, tick):
        """For the second player: "on" while the first one flies, "over" for some time after it has got out, None
        otherwise. (The seventh level's scene puts both into their vehicles in one tick.)"""
        since = self.s.get("in_flight")
        if self.level == 7 and self.s.get("seat") and self.goal in ("scene7", "fly7"):
            return "on"
        if since is None or tick is None or not 0 <= tick - since < 3000:
            return None
        return "on" if self.s.get("seat") else "over"

    def both(self, seconds, tick, reads, pos):
        """Whether the first one stands in a volume in which a script waits for both: until the second has been in it as
        well for BOTH_FOR ticks, once a volume."""
        s, other = self.s, getattr(self, "other", None)
        s["both_now"] = None
        if other is None or not self.o["menus"].startswith("shared") or other.sits is not None:
            return False
        thousand = levels.thousand(self.level)
        for goal in levels.FOR_BOTH:
            if goal // 1000 * 1000 != thousand:
                continue
            b, seen = box(reads, goal - thousand), s.setdefault("both_seen", {})
            w = seen.get(goal)
            if b is None or not inside(pos, b) or w and w["over"] and w["since"] <= tick:
                continue
            if not w or w["since"] > tick:
                w = seen[goal] = {"since": tick, "in": None, "over": False}
                self.log("%.1f s t%d: in volume %d, where a script waits for both: the second player is %s" % (
                    seconds, tick, goal - thousand, "without a unit" if other.own is None else "%.1f away" %
                    math.dist(other.own, pos)))
            if other.own is None or not inside(other.own, b):
                w["in"] = None
            elif w["in"] is None or w["in"] > tick:
                w["in"] = tick
            w["over"] = w["in"] is not None and tick - w["in"] >= BOTH_FOR or tick - w["since"] >= BOTH_MOST
            if not w["over"]:
                s["both_now"] = b
                return True
            self.log("%.1f s t%d: volume %d, %s after %d ticks" % (
                seconds, tick, goal - thousand, "both in it" if w["in"] is not None else "not waited in any longer",
                tick - w["since"]))
        return False
