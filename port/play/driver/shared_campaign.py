"""What the driver does for the other players of a campaign on one copy, one to three beside the first: where it waits
for them, and what it tells them so that they go along."""
import math
import struct

from driver import levels, watches
from driver.geometry import box, inside
from driver.other_player import OtherPlayer

# ticks all have to be in a volume whose script waits for both players (the levels are made for two): a script may take
# as long to look twice
BOTH_FOR = 45
BOTH_MOST = 1800             # and the ticks the others are waited for at the most: the script may be over


class SharedCampaign:
    """The first player's part in it; the others' own is other_player.py's."""

    followers = ()             # the players after the first, once beside_me has made them

    def beside_me(self):
        """The players after the first. They live beside what a level's beginning clears."""
        if not self.followers:
            self.followers = [OtherPlayer(self.send, self.log, pad) for pad in range(2, self.o["players"] + 1)]
        return self.followers

    @property
    def second(self):
        """The second player, or None: the one for whom the levels park a flying vehicle beside the first one's."""
        return self.followers[0] if self.followers else None

    def lead_others(self, seconds, tick, reads, pos):
        """The other players' own looks at the run, with what the first one does."""
        s = self.s
        if not self.o["menus"].startswith("shared") or reads.get(watches.GAME_STATE) != watches.CAMPAIGN_STATE:
            return
        waits = self.goal in levels.FOR_BOTH
        feels_for_its_way = s.get("search") or 0 <= (tick or 0) - s.get("needs_room", -1000) < 60
        seat = s["seat"] and dict(s["seat"], seats=self.seats_for_players(reads))
        for other in self.beside_me():
            car = s.get("other_car") if other is self.second else None
            other.look(seconds, tick, reads, pos, plays=not self.scene_plays(reads),
                       close=not feels_for_its_way or bool(s.get("both_now")) or waits, into=s.get("both_now"),
                       car=car or seat, turn=self.stick_of_other, flight=self.flight(tick))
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

    def stick_of_other(self, side, up):
        """Another player's look stick by the game's own rule, for so many degrees to the side and up: (the stick, its
        ticks)."""
        return ((0.0, 0.0), 1) if self.look is None else self.stick_for(side, up)

    def flight(self, tick):
        """For the others: "on" while the first one flies, "over" for some time after it has got out, None
        otherwise. (The seventh level's scene puts two players into their vehicles in one tick.)"""
        since = self.s.get("in_flight")
        if self.level == 7 and self.s.get("seat") and self.goal in ("scene7", "fly7"):
            return "on"
        if since is None or tick is None or not 0 <= tick - since < 3000:
            return None
        return "on" if self.s.get("seat") else "over"

    def both(self, seconds, tick, reads, pos):
        """Whether the first one stands in a volume in which a script waits for both players: until the others have
        been in it as well for BOTH_FOR ticks, once a volume."""
        s, others = self.s, self.followers
        s["both_now"] = None
        if not others or not self.o["menus"].startswith("shared") or any(other.sits is not None for other in others):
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
                self.log("%.1f s t%d: in volume %d, where a script waits for both: %s" % (
                    seconds, tick, goal - thousand, ", ".join("the %s player is %s" % (
                        other.name, "without a unit" if other.own is None else "%.1f away" % math.dist(other.own, pos))
                                                              for other in others)))
            if any(other.own is None or not inside(other.own, b) for other in others):
                w["in"] = None
            elif w["in"] is None or w["in"] > tick:
                w["in"] = tick
            w["over"] = w["in"] is not None and tick - w["in"] >= BOTH_FOR or tick - w["since"] >= BOTH_MOST
            if not w["over"]:
                s["both_now"] = b
                return True
            self.log("%.1f s t%d: volume %d, %s after %d ticks" % (
                seconds, tick, goal - thousand, "all in it" if w["in"] is not None else "not waited in any longer",
                tick - w["since"]))
        return False
