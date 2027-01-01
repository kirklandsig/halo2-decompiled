"""The player on foot, by the keys and the mouse: straight to a place, or by the map's floors."""

import math

import menu_fight
from person.body import Reading
from rules.troubles import RATE

FLOORS = ("g_loaded_level_section", "g_structure_collision_bsp")        # what port/online/menu_fight.py reads a map's floors from
MAX_PLACES_TO_SEARCH = 400000
MAX_ROUTE_ATTEMPTS = 4
BODY_WAIT_SECONDS = 30
WALK_TIMEOUT_FACTOR = 6         # Real seconds allowed per second of game time.
MIN_PROGRESS = 0.3
STUCK_GAME_SECONDS = 4
SIDESTEP_SECONDS_PER_ATTEMPT = 0.6
STEERING_TOLERANCE_DEGREES = 4
FORWARD_TOLERANCE_DEGREES = 30
STEERING_INTERVAL_SECONDS = 0.35
# Mouse speeds in pixels per second.
MAX_MOUSE_SPEED = 2000
BASE_MOUSE_SPEED = 60
MOUSE_SPEED_PER_DEGREE = 15


def turn(off):
    """Return mouse speed in pixels per second to reduce an angular error of OFF degrees.
    Positive OFF calls for a leftward or upward turn, hence a negative mouse speed."""
    speed = BASE_MOUSE_SPEED + MOUSE_SPEED_PER_DEGREE * abs(off)
    return -math.copysign(min(MAX_MOUSE_SPEED, speed), off)


def off_to(place, at):
    """How many degrees to the left of the player's view a place lies."""
    return (math.degrees(math.atan2(place[1] - at.place[1], place[0] - at.place[0])) - at.across + 180) % 360 - 180


class Walking:
    """Steers the player on foot with the keyboard and mouse, directly or along a route over the map's floors."""
    def go_to(self, place, near=0.7, seconds=60, slowly=False, until=lambda: False):
        """Walk toward PLACE on the same floor. Check the game time limit of SECONDS between steps.
        Jump and sidestep if stuck. Stop within NEAR or when UNTIL() is true.
        Return whether the player has a body and finishes within NEAR + 0.5 horizontally."""
        def clock():
            return (self.game.tick or 0) / RATE

        # Limit both game time and real time so a stalled game cannot keep the walk going.
        game_deadline = clock() + seconds
        real_deadline = self.now + WALK_TIMEOUT_FACTOR * seconds
        best, since, walking, stuck = math.inf, clock(), False, 0
        if slowly:
            self.say("+0 down lshift")
        while clock() < game_deadline and self.now < real_deadline:
            at = Reading(self.game)
            if not at.there:
                break
            far = math.dist(place[:2], at.place[:2])
            if far < near or until():
                break
            if far < best - MIN_PROGRESS:
                best, since = far, clock()
            elif clock() > since + STUCK_GAME_SECONDS:
                stuck += 1
                aside = SIDESTEP_SECONDS_PER_ATTEMPT * stuck
                self.say("+0 tap space", "+0 press %s %.1f" % ("ad"[stuck % 2], aside))
                yield from self.wait(aside)
                best, since = math.inf, clock()
            off = off_to(place, at)
            self.say("+0 mouse %d 0" % (0 if abs(off) < STEERING_TOLERANCE_DEGREES else turn(off)))
            if (abs(off) < FORWARD_TOLERANCE_DEGREES) != walking:
                walking = not walking
                self.say("+0 %s w" % ("down" if walking else "up"))
            yield from self.wait(STEERING_INTERVAL_SECONDS)
        self.say("+0 mouse 0 0", "+0 up w", *(["+0 up lshift"] if slowly else []))
        yield from self.wait(1)
        at = Reading(self.game)
        return at.there and math.dist(place[:2], at.place[:2]) < near + 0.5

    def face(self, place, seconds=6, level=True, near=10):
        """Turn toward PLACE until the error is below NEAR degrees or SECONDS elapse.
        With LEVEL false, aim vertically as well."""
        end = self.now + seconds
        while self.now < end:
            at = Reading(self.game)
            if not at.there:
                break
            off, up = off_to(place, at), 0
            if not level:
                climb = place[2] - at.place[2] - menu_fight.EYE
                up = math.degrees(math.atan2(climb, math.dist(place[:2], at.place[:2]))) - at.up
            if max(abs(off), abs(up)) < near:
                break
            self.say("+0 mouse %d %d" % (turn(off) if abs(off) >= near else 0, turn(up) if abs(up) >= near else 0))
            yield from self.wait(STEERING_INTERVAL_SECONDS)
        self.say("+0 mouse 0 0")

    def by_the_floors(self, place, until=lambda: False):
        """Walks to PLACE along a route over the map's floors, retrying from the player's position even after death.
        Caches the floors for this case's one map.
        Returns True on completing the route or satisfying UNTIL()."""
        if self.ways is None:
            m = self.game.memory
            self.ways = menu_fight.Ways(menu_fight.Mesh(menu_fight.Memory(
                m.pid, m.slide, {name: m.addresses[name] for name in FLOORS})))
        for _ in range(MAX_ROUTE_ATTEMPTS):
            if not (yield from self.until(lambda: Reading(self.game).there, BODY_WAIT_SECONDS)):
                break
            start = self.ways.place(Reading(self.game).place)
            way = self.ways.way(start, self.ways.place(place), MAX_PLACES_TO_SEARCH)
            if way is None:
                break
            self.note("a way of %d steps" % len(way))
            if (yield from self.along(way, until)):
                return True
        return False

    def along(self, way, until):
        """Follow WAY, combining consecutive walking steps where the floor allows a straight path.
        WAY is the list that menu_fight.Ways.way() gives: (place, how it is reached) for each step.
        How is "walk", "drop" or "jump", and None for the start.
        Return True at the end of the route or when UNTIL() is true."""
        here = 0
        while here < len(way) - 1:
            there = here + 1
            while there + 1 < len(way) and way[there + 1][1] == way[there][1] == "walk" and \
                    self.ways.straight(way[here][0], way[there + 1][0]):
                there += 1
            on = yield from self.go_to(self.ways.point(way[there][0]), near=0.35, seconds=15, until=until)
            if until():
                return True
            if not on:
                return False
            here = there
        return True
