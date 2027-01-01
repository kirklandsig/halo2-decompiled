"""Coordinate two to four players in a split-screen campaign. The first player guides the others,
waits at shared triggers and helps them find vehicles."""
import math
import struct

from driver import levels, watches
from driver.geometry import box, inside
from driver.levels import level7
from driver.other_player import OtherPlayer

# ticks all have to be in a volume whose script waits for both players (the levels are made for two): a script may take
# as long to look twice
BOTH_FOR = 45
BOTH_MOST = 1800             # and the ticks the others are waited for at most: the script may be over
FLIGHT_SIGNAL_TICKS = 3000   # how long followers still check for a landing after the last flight sample
VEHICLE_WAIT = 1500          # and the ticks the wingman has to get into a flying vehicle of its own


class SharedCampaign:
    """The first player's part in it; the others' own is other_player.py's."""

    followers = ()             # the players after the first, once make_followers has made them

    def make_followers(self):
        """Create the followers on first use and keep them across level changes."""
        if not self.followers:
            self.followers = [OtherPlayer(self.send, self.log, pad) for pad in range(2, self.o["players"] + 1)]
        return self.followers

    @property
    def wingman(self):
        """The player who flies the vehicle that the levels park beside the first one's, or None. The second one: the
        levels' scripts ask after the first two players' units alone."""
        return self.followers[0] if self.followers else None

    def lead_others(self, seconds, tick, reads, pos):
        """Update each follower with the leader's position, room to approach, shared trigger and vehicle."""
        s = self.s
        if not self.o["menus"].startswith("shared") or reads.get(watches.GAME_STATE) != watches.CAMPAIGN_STATE:
            return
        waits = self.goal in levels.FOR_BOTH
        needs_room = s.get("search") or s.get("board") or 0 <= (tick or 0) - s.get("needs_room", -1000) < 60
        seat = s["seat"] and dict(s["seat"], seats=self.seats_for_players(reads))
        others = self.make_followers()
        if self.level == 6:
            s["other_car"] = self.vehicle_for_wingman(tick, reads)
        for other in others:
            car = s.get("other_car") if other is self.wingman else None
            other.look(seconds, tick, reads, pos, plays=not self.scene_plays(reads),
                       close=not needs_room or bool(s.get("both_now")) or waits, into=s.get("both_now"),
                       car=car or seat, turn=self.stick_of_other, flight=self.flight(tick))
            if s["last_log"] == seconds:
                self.log("%.1f s: %s" % (seconds, other.words()))

    def goes_to_fly(self):
        """Whether the first player is at the boarding goal and the sixth level's flight may begin."""
        return self.level == 6 and self.goal == "board6" and self.ride_allowed(None)

    def vehicle_for_wingman(self, tick, reads):
        """Return the wingman's vehicle for level six, or None. The followers must already exist.
        Keep the previous choice if available, otherwise choose the nearest eligible vehicle.
        Once the wingman pilots it, omit the approach details."""
        wingman = self.wingman
        if tick is None or wingman.own is None or self.goal not in ("board6", "fly6"):
            return None
        if wingman.sits is not None:
            return {"handle": wingman.sits.vehicle, "own": True} if wingman.sits.number == 0 else None
        if not self.s["seat"] and not self.goes_to_fly():
            return None                     # (between two flights the first one is on foot, and so is the wingman)
        excluded_handles = [(self.s.get("board") or {}).get("handle")] + wingman.refused
        free = [v for v in self.vehicles(reads) if v.handle not in excluded_handles and not self.friends_take(v)]
        if not free:
            return None
        was = self.s.get("other_car") or {}
        v = min(free, key=lambda v: (v.handle != was.get("handle"), math.dist(v.place, wingman.own)))
        since = min(was.get("since", tick), tick) if was.get("handle") == v.handle else tick
        return {"handle": v.handle, "place": v.place, "forward": (math.cos(v.heading), math.sin(v.heading), 0.0),
                "own": True, "since": since}

    def wingman_still_boards(self, waited):
        """Return True if the leader should keep waiting for the wingman to board its own vehicle.
        The wingman must have a unit, be on foot and still accept the assigned vehicle.
        The leader waits at most VEHICLE_WAIT ticks."""
        wingman, car = self.wingman, self.s.get("other_car")
        return bool(car) and wingman is not None and wingman.own is not None and wingman.sits is None and \
            car["handle"] not in wingman.refused and waited < VEHICLE_WAIT

    def seats_for_players(self, reads):
        """Count seats in the leader's vehicle, including occupied seats but skipping boarding seats
        and those flagged to exclude players. Return None unless the list is readable and has 1 to 64 seats."""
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
        """Tell the followers whether the leader is still flying or has landed.
        For FLIGHT_SIGNAL_TICKS after the last flight sample, return "on" while seated and "over" on foot.
        Return None outside that interval or when the leader is about to board on level six.
        On level seven, return "on" as soon as the leader is seated at a flight goal.
        The scene puts two players into their vehicles in one tick."""
        since = self.s.get("in_flight")
        if self.level == 7 and self.s.get("seat") and self.goal in level7.IN_FLIGHT:
            return "on"
        if since is None or tick is None or not 0 <= tick - since < FLIGHT_SIGNAL_TICKS or self.goes_to_fly():
            return None
        return "on" if self.s.get("seat") else "over"

    def waits_in_shared_volume(self, seconds, tick, reads, pos):
        """Return True while the leader waits in a shared trigger volume. Skip the wait if any follower is seated.
        Wait for all followers to stay inside for BOTH_FOR ticks, or until BOTH_MOST ticks have elapsed.
        Leaving the volume does not reset the leader's timers. Record completed waits by goal."""
        s, others = self.s, self.followers
        s["both_now"] = None
        if not others or not self.o["menus"].startswith("shared") or any(other.sits is not None for other in others):
            return False
        for goal in levels.FOR_BOTH:
            volume = levels.volume_number(goal)
            if goal - volume != levels.thousand(self.level):
                continue
            b, seen = box(reads, volume), s.setdefault("both_waits", {})
            wait = seen.get(goal)
            if b is None or not inside(pos, b) or wait and wait["over"] and wait["since"] <= tick:
                continue
            if not wait or wait["since"] > tick:
                wait = seen[goal] = {"since": tick, "in": None, "over": False}
                self.log("%.1f s t%d: in volume %d, where a script waits for both: %s" % (
                    seconds, tick, volume, ", ".join("the %s player is %s" % (
                        other.name, "without a unit" if other.own is None else "%.1f away" % math.dist(other.own, pos))
                                                     for other in others)))
            all_in_since = wait["in"]
            if any(other.own is None or not inside(other.own, b) for other in others):
                all_in_since = None
            elif all_in_since is None or all_in_since > tick:
                all_in_since = tick
            wait["in"] = all_in_since
            wait["over"] = (all_in_since is not None and tick - all_in_since >= BOTH_FOR
                            or tick - wait["since"] >= BOTH_MOST)
            if not wait["over"]:
                s["both_now"] = b
                return True
            self.log("%.1f s t%d: volume %d, %s after %d ticks" % (
                seconds, tick, volume, "all in it" if all_in_since is not None else "not waited in any longer",
                tick - wait["since"]))
        return False
