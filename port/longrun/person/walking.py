"""The player on foot, by the keys and the mouse: straight to a place, or by the map's floors."""

import math

import menu_fight
from person.body import Reading

FLOORS = ("g_loaded_level_section", "g_structure_collision_bsp")        # what menu_fight.py reads a map's floors from


def turn(off):
    """The mouse's speed, in pixels a second to the right, for a turn of OFF degrees to the left in the next third of a second."""
    return -math.copysign(min(2000, 60 + 15 * abs(off)), off)


def off_to(place, at):
    """How many degrees to the left of the player's view a place lies."""
    return (math.degrees(math.atan2(place[1] - at.place[1], place[0] - at.place[0])) - at.across + 180) % 360 - 180


class Walking:
    def go_to(self, place, near=0.7, seconds=60, slowly=False, until=lambda: False):
        """Walks to a place on the same floor with W and the mouse. Where something is in the way it jumps and steps aside, to one
        side and the other, each time further. SECONDS are the game's: a slow machine gives few of them in one of its own. It ends
        early once UNTIL is so."""
        def clock():
            return (self.game.tick or 0) / 30
        end, last, best, since, walking, stuck = clock() + seconds, self.now + 6 * seconds, 1e9, clock(), False, 0
        if slowly:
            self.say("+0 down lshift")
        while clock() < end and self.now < last:
            at = Reading(self.game)
            if not at.there or math.dist(place[:2], at.place[:2]) < near or until():
                break
            far = math.dist(place[:2], at.place[:2])
            if far < best - 0.3:
                best, since = far, clock()
            elif clock() > since + 4:
                stuck += 1
                aside = 0.6 * stuck
                self.say("+0 tap space", "+0 press %s %.1f" % ("ad"[stuck % 2], aside))
                yield from self.wait(aside)
                best, since = 1e9, clock()
            off = off_to(place, at)
            self.say("+0 mouse %d 0" % (0 if abs(off) < 4 else turn(off)))
            if (abs(off) < 30) != walking:
                walking = not walking
                self.say("+0 %s w" % ("down" if walking else "up"))
            yield from self.wait(0.35)
        self.say("+0 mouse 0 0", "+0 up w", *(["+0 up lshift"] if slowly else []))
        yield from self.wait(1)
        at = Reading(self.game)
        return at.there and math.dist(place[:2], at.place[:2]) < near + 0.5

    def face(self, place, seconds=6, level=True, near=10):
        """Turns with the mouse until the player looks towards a place; not LEVEL, up or down to it as well."""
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
            yield from self.wait(0.35)
        self.say("+0 mouse 0 0")

    def by_the_floors(self, place, until=lambda: False):
        """Walks to a place anywhere on the map, by the way that menu_fight.py finds over its floors (read once, a case has one map).
        It ends early once UNTIL is so. A player who has died sets out again from where the next body stands."""
        if self.ways is None:
            m = self.game.memory
            self.ways = menu_fight.Ways(menu_fight.Mesh(menu_fight.Memory(m.pid, m.slide, {name: m.addresses[name] for name in FLOORS})))
        for _ in range(4):
            if not (yield from self.until(lambda: Reading(self.game).there, 30)):
                break
            way = self.ways.way(self.ways.place(Reading(self.game).place), self.ways.place(place), 400000)
            if way is None:
                break
            self.note("a way of %d steps" % len(way))
            if (yield from self.along(way, until)):
                return True
        return False

    def along(self, way, until):
        """Walks a way of menu_fight.py's, straight over as many of its steps at a time as can be; whether it came to its end, or UNTIL
        is so."""
        here = 0
        while here < len(way) - 1:
            there = here + 1
            while there + 1 < len(way) and way[there + 1][1] == way[there][1] == "walk" and \
                    self.ways.straight(way[here][0], way[there + 1][0]):
                there += 1
            on = yield from self.go_to(self.ways.point(way[there][0]), 0.35, 15, until=until)
            if until():
                return True
            if not on:
                return False
            here = there
        return True
