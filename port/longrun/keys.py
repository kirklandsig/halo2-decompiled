#!/usr/bin/env python3
"""port/longrun/keys.py: every key and button of the window's default map, pressed in a real game, and what the game did with it.

    python3 port/longrun/keys.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only NAME ...] [--out FOLDER]
    python3 port/longrun/keys.py --image build/port/TAG/windows/image-ucrtbase.exe --wine-prefix FOLDER --data FOLDER --xbe FILE
    python3 port/longrun/keys.py --list

port/window/README.md ("The controls") says what each key does in the game's own layout. Here the made-up player of trouble.py has no
gamepad: the window's scripted keyboard and mouse are all it plays with, through the menus too. In a game it presses one key after
another and reads the player's own records in the game's memory before, during and after: the place, the view, the rounds in both hands,
the grenades, the zoom, the light. Each press has a rule below for what must have come of it; evening_test.py tries the rules on
made-up readings, and that no key of the default map is left out.

    keys-campaign   a campaign level that begins with two weapons and four grenades (the profile is given the levels for that)
    keys-shared     a split screen game of one player: the list of scores, and a weapon off the ground into each hand
    keys-ride       the same on a map with vehicles: into a driver's seat, a way ahead, and out
"""

import importlib.util
import math
import pathlib
import re
import struct
import sys

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import evening                                                                                              # noqa: E402
import trouble                                                                                              # noqa: E402
from trouble import GaveUp                                                                                  # noqa: E402

CASES = ("keys-campaign", "keys-shared", "keys-ride")
# the keys the player goes through the menus with, by the names evening.py has for the gamepad's buttons
MENU_KEYS = {"a-button": "enter", "b-button": "backspace", "start-button": "escape", "dpad-up": "up", "dpad-down": "down",
             "dpad-left": "left", "dpad-right": "right"}
LEVEL = 3                       # the row of the campaign's list with a level that begins with two weapons

# ---- where the game keeps it (the records that 0x186ab0 reads and writes, and a weapon's as 0x100f00 reads it)
CONTROL, CONTROL_FIRST = "g_player_control_globals", 0x14               # the players' controls: the unit, the actions asked for, the view, ...
OBJECTS, POOL_COUNT, POOL_DATA = "g_object_headers", 0x38, 0x44  # every object: 12 bytes each, the kind at +3, the object's address at +8
PARENT, PLACE, SPEED, FLAGS, HELD, WEAPONS, GRENADES = 0x14, 0x64, 0x88, 0x134, 0x212, 0x218, 0x23e
PUT_DOWN_BY = 0x14c             # a weapon's: the body that let it go last
OFFER, TARGET = 0x6c, 0x70      # in a player's controls: what E held would do and with which thing, by the game's own search
FREE_SEAT = 5                   # (what it would do: get into a seat that nobody sits in)
VEHICLE, VEHICLE_TYPE, DRIVEN = 1, 0x1f0, (0, 1, 4)     # the kind of a vehicle; its type, in its definition; the types that go over land
RIDE_MAP = 2                    # rows on in the lobby's list of maps, to one with vehicles near the start
WEAPON, ROUNDS, SPENT = 2, 0x22a, 0x184                 # the kind of a weapon; its rounds: carried, then loaded; the part of the
                                                        # charge that is gone in one that has no rounds (0 in one that has)
SCORES = "g_game_engine_local_state"                                     # how far the list of scores is open, a byte a player
CROUCH, JUMP, STRIKE, LIGHT = 1 << 0, 1 << 1, 1 << 4, 1 << 29       # (three of the actions, and the unit's own flag for its light)
DEFINITIONS, KIND_FLAGS, EITHER_HAND = "g_tag_instances", 0x12c, 1 << 22   # the kinds' own records, 16 bytes each, the address at +8; the
                                                        # flags of a weapon's, and the one of a kind for either hand (0xcd7b0)
trouble.NAMES = tuple(dict.fromkeys(trouble.NAMES + (CONTROL, OBJECTS, SCORES, DEFINITIONS)))


class Reading:
    """The first player's records at one moment; none of it where the player has no body."""

    def __init__(self, game):
        m = game.memory
        self.tick, self.screen, self.row = game.tick, game.top()[1], game.rows.get(game.top()[0])
        self.scores = (m.bytes(m.at(SCORES), 1) or b"\0")[0]
        base, self.objects = m.word(m.at(CONTROL)), m.pointed(OBJECTS, POOL_DATA)
        control = m.bytes(base + CONTROL_FIRST, 0x94) if base else None
        self.unit = struct.unpack_from("<i", control, 0)[0] if control else -1
        self.address = thing(m, self.objects, self.unit)
        raw = m.bytes(self.address, 0x250) if self.address else None
        self.there = bool(raw)
        if not raw:
            return
        self.actions, = struct.unpack_from("<I", control, 4)
        self.offer, self.seat = struct.unpack_from("<2h", control, OFFER)       # (the second is a seat's number where a seat is offered)
        self.target, = struct.unpack_from("<i", control, TARGET)
        self.rides, = struct.unpack_from("<i", raw, PARENT)
        ride = m.bytes(thing(m, self.objects, self.rides), 0x80) if self.rides != -1 else None
        self.ride_place = struct.unpack_from("<3f", ride, PLACE) if ride else None
        self.across, self.up = (math.degrees(a) for a in struct.unpack_from("<2f", control, 0x10))
        self.kind, self.zoom = struct.unpack_from("<2h", control, 0x2c)
        self.place = struct.unpack_from("<3f", raw, PLACE)
        self.speed = math.hypot(*struct.unpack_from("<2f", raw, SPEED))
        self.light = bool(struct.unpack_from("<I", raw, FLAGS)[0] & LIGHT)
        self.right, self.left = struct.unpack_from("<2b", raw, HELD)
        self.weapons = struct.unpack_from("<4i", raw, WEAPONS)
        self.grenades = tuple(raw[GRENADES:GRENADES + 2])
        self.rounds = [rounds(m, thing(m, self.objects, w)) for w in self.weapons]

    def loaded(self, hand):
        """The rounds in the weapon of a hand, or what is left of its charge; none with an empty hand."""
        slot = self.right if hand == "right" else self.left
        return round(self.rounds[slot][1] - self.rounds[slot][2], 3) if slot >= 0 and self.rounds[slot] else None


def thing(memory, table, handle):
    """An object's address by its handle, or None."""
    return memory.word(table + (handle & 0xffff) * 12 + 8) if table and handle not in (None, -1) else None


def rounds(memory, address):
    raw = memory.bytes(address + ROUNDS, 4) if address else None
    return struct.unpack("<2h", raw) + (memory.word(address + SPENT, "<f") or 0.0,) if raw else None


# ---- the rules: BEFORE a press, SEEN while it goes on, AFTER it; each gives what is wrong, or None
def ways(before, after):
    """How far the player has gone, ahead and to the left as the view was."""
    x, y, a = after.place[0] - before.place[0], after.place[1] - before.place[1], math.radians(before.across)
    return x * math.cos(a) + y * math.sin(a), y * math.cos(a) - x * math.sin(a)


def turned(before, after):
    return (after.across - before.across + 180) % 360 - 180, after.up - before.up


def goes(ahead, left):
    def rule(before, seen, after):
        a, l = ways(before, after)
        far = a * ahead + l * left
        return None if far > 0.15 and far > abs(a * left) + abs(l * ahead) else "went %.2f ahead and %.2f to the left" % (a, l)
    return rule


def slower(before, seen, after, full):
    top = max([r.speed for r in seen] + [0])
    return None if 0 < top < 0.8 * full else "goes at %.3f where the full speed is %.3f" % (top, full)


def looks(left, up):
    def rule(before, seen, after):
        l, u = turned(before, after)
        return None if l * left + u * up > 0.3 else "the view went %.1f to the left and %.1f up" % (l, u)
    return rule


def acts(bit, name):
    return lambda before, seen, after: None if any(r.actions & bit for r in seen + [after]) else "the game was not asked to %s" % name


def jumps(before, seen, after):
    top = max(r.place[2] for r in seen + [after]) - before.place[2]
    return None if top > 0.4 else "came only %.2f off the ground (%s)" % (top, acts(JUMP, "jump")(before, seen, after) or "but was asked to jump")


def loads(hand, more):
    """The rounds in a hand's weapon, more or fewer than before."""
    def rule(before, seen, after):
        was, now = before.loaded(hand), after.loaded(hand)
        good = None not in (was, now) and (now > was if more else now < was)
        return None if good else "the %s hand had %s rounds loaded and has %s" % (hand, was, now)
    return rule


def changes(before, seen, after):
    return None if after.right != before.right and after.right >= 0 else "the same weapon stays in the hand"


def zooms(before, seen, after):
    return None if after.zoom != before.zoom else "the zoom stays as it was"


def other_kind(before, seen, after):
    return None if after.kind != before.kind and after.kind >= 0 else "the same kind of grenade stays chosen"


def throws(before, seen, after):
    kind = before.kind
    return None if 0 <= kind < 2 and after.grenades[kind] == before.grenades[kind] - 1 else \
        "the grenades were %s and are %s" % (before.grenades, after.grenades)


def lights(before, seen, after):
    return None if after.light != before.light else "the light stays %s" % ("on" if before.light else "off")


def scores(before, seen, after):
    if not any(r.scores for r in seen):
        return "the list of scores did not open"
    return "the list of scores stays open" if after.scores else None


def opens(*screens):
    return lambda before, seen, after: None if after.screen in screens else "screen %s is there" % (
        "none" if after.screen is None else "0x%x" % after.screen)


def shuts(before, seen, after):
    return None if after.screen is None else "screen 0x%x stays" % after.screen


def row(step):
    return lambda before, seen, after: None if None not in (before.row, after.row) and after.row != before.row and \
        (after.row - before.row == step or abs(after.row - before.row) > 1) else "the row was %s and is %s" % (before.row, after.row)


def takes_left(before, seen, after):
    return None if before.left < 0 <= after.left else "no weapon came into the left hand"


def puts_down(before, seen, after):
    return None if after.left < 0 <= before.left else "the left hand's weapon stays"


def swaps(before, seen, after):
    """The weapon that the game had as the thing in reach is in the hand, and was not there before."""
    if before.target == -1 or before.target in before.weapons:
        return "no weapon was in reach as the press began"
    return None if after.right >= 0 and after.weapons[after.right] == before.target else "the weapon on the ground did not come into the hand"


def gets_in(before, seen, after):
    if before.rides != -1 or before.offer != FREE_SEAT or before.seat:
        return "no driver's seat was in reach as the press began"
    return None if after.rides == before.target else "the player stands beside the vehicle" if after.rides == -1 else "the player sits elsewhere"


def drives(before, seen, after):
    if None in (before.ride_place, after.ride_place):
        return "the player sits in nothing"
    far = math.dist(before.ride_place, after.ride_place)
    return None if far > 0.3 else "the vehicle went %.2f" % far


def gets_out(before, seen, after):
    if before.rides == -1:
        return "the player sat in nothing"
    return None if after.rides == -1 else "the player stays in the vehicle"


def turn(off):
    """The mouse's speed, in pixels a second to the right, for a turn of OFF degrees to the left in the next third of a second."""
    return -math.copysign(min(2000, 60 + 15 * abs(off)), off)


PAUSED = (evening.PAUSE, evening.SHARED_PAUSE)
FULL = "w"                      # the press that gives the full speed the slow ones are held against
# what is pressed: the inputs of the map (with what is held beside them), the lines for the key script, the rule. A held key is down
# long enough for a slow machine's picture; the way back undoes a turn
MOVES = (
    ("w", ["+0 press w 1.5"], goes(1, 0)), ("s", ["+0 press s 1.5"], goes(-1, 0)),
    ("a", ["+0 press a 1.5"], goes(0, 1)), ("d", ["+0 press d 1.5"], goes(0, -1)),
    ("lshift w", ["+0 down lshift", "+0.2 press w 1.5", "+1.7 up lshift"], slower),
    ("mousex", ["+0 mouse -300 0", "+1.5 mouse 0 0"], looks(1, 0)), ("mousex", ["+0 mouse 300 0", "+1.5 mouse 0 0"], looks(-1, 0)),
    ("mousey", ["+0 mouse 0 -300", "+1.5 mouse 0 0"], looks(0, 1)), ("mousey", ["+0 mouse 0 300", "+1.5 mouse 0 0"], looks(0, -1)),
    ("j", ["+0 press j 0.5"], looks(1, 0)), ("l", ["+0 press l 0.5"], looks(-1, 0)),
    ("i", ["+0 press i 0.4"], looks(0, 1)), ("k", ["+0 press k 0.4"], looks(0, -1)),
    ("space", ["+0 press space 0.4"], jumps),
    ("s", ["+0 press s 0.8"], None),                    # (room for the next way ahead; what is behind him now depends on the turns)
    ("lctrl", ["+0 press lctrl 1.5"], acts(CROUCH, "crouch")),
    ("c w", ["+0 down c", "+0.8 press w 1.5", "+1.7 up c"], slower))
ARMS = (
    ("mouseleft", ["+0 press mouseleft 0.6"], loads("right", False)), ("r", ["+0 press r 0.3"], loads("right", True)),
    ("mouseleft", ["+0 press mouseleft 0.6"], loads("right", False)), ("e", ["+0 press e 0.3"], loads("right", True)),
    ("z", ["+0 press z 0.3"], zooms), ("z", ["+0 press z 0.3"], zooms),
    ("mousemiddle", ["+0 press mousemiddle 0.3"], zooms), ("mousemiddle", ["+0 press mousemiddle 0.3"], zooms),
    ("q", ["+0 press q 1"], acts(STRIKE, "strike")), ("mouseright", ["+0 press mouseright 0.3"], throws))
TWO_CARRIED = (
    ("1", ["+0 press 1 0.3"], changes), ("wheelup", ["+0 wheel up"], changes), ("wheeldown", ["+0 wheel down"], changes),
    ("1", ["+0 press 1 0.3"], changes))
KINDS = (
    ("g", ["+0 press g 0.3"], other_kind), ("mouseright", ["+0 press mouseright 0.3"], throws), ("g", ["+0 press g 0.3"], other_kind),
    ("mouseright", ["+0 press mouseright 0.3"], throws))
LAMP = (("f", ["+0 press f 0.3"], lights), ("f", ["+0 press f 0.3"], lights))
PAUSES = (
    ("escape", ["+0 press escape 0.3"], opens(*PAUSED)), ("down", ["+0 tap down"], row(1)), ("up", ["+0 tap up"], row(-1)),
    ("backspace", ["+0 press backspace 0.3"], shuts))
GOES_ON = (("escape", ["+0 press escape 0.3"], opens(*PAUSED)), ("enter", ["+0 press enter 0.3"], shuts))   # (the campaign's first row)
LIST = (("tab", ["+0 press tab 3"], scores),)
TAKES = (("1", ["+0 press 1 1.2"], takes_left),)
TWO_HANDS = (
    ("mouseleft", ["+0 press mouseleft 0.8"], loads("right", False)), ("mouseright", ["+0 press mouseright 0.8"], loads("left", False)),
    ("1", ["+0 press 1 0.2"], puts_down))
# (R and E are one button to the game, which counts it as held from about a fifth of a second on: a longer R at a weapon takes it)
SWAPS = (("r", ["+0 tap r"], None), ("e", ["+0 press e 1.2"], swaps))
RIDES = (("e", ["+0 press e 1.2"], gets_in), ("w", ["+0 press w 2.5"], drives), ("e", ["+0 press e 0.3"], gets_out))
# (a direction held for a quarter of a second counts again in every menu; the lobby has two buttons in a ring, so that a second step
# leads back to the first: a tap is one step on a slow machine too)
LOBBY = (
    ("right", ["+0 tap right"], None), ("enter", ["+0 press enter 0.2"], opens(evening.SQUAD)),
    ("backspace", ["+0 press backspace 0.2"], opens(evening.LOBBY)), ("left", ["+0 tap left"], None))
EVERY = (MOVES, ARMS, TWO_CARRIED, KINDS, LAMP, PAUSES, GOES_ON, LIST, TAKES, TWO_HANDS, SWAPS, RIDES, LOBBY)


def pressed():
    """Every input of the map that is pressed somewhere above."""
    return {word for part in EVERY for inputs, _, _ in part for word in inputs.split()}


class AtTheKeyboard(trouble.Careful):
    """trouble.py's player with a keyboard and a mouse in the place of a gamepad."""

    def __init__(self, game, run):
        super().__init__(game, run)
        self.full, self.lines_said = 0.0, 0

    def say(self, *lines):
        with open(self.run.folder / "keys.txt", "a") as f:
            for line in lines:
                for button, name in MENU_KEYS.items():
                    line = line.replace(button, name)
                f.write(line + "\n")
        self.lines_said += len(lines)
        self.note("does " + ", ".join(lines))

    def made(self, last):
        """Whether the window has made every line of the script (it writes each step; a key that is pressed has two)."""
        mark = re.compile(r"key script: .*\(line %d,.*%s$" % (self.lines_said, " up" if " press " in last else ""))
        return any(mark.search(line) for line in self.run.lines()[-40:])

    def do(self, inputs, lines, rule):
        """One press, what the game did meanwhile, and the rule's word on it."""
        before, seen = Reading(self.game), []
        if not before.there:
            raise GaveUp("the player has no body as %s is pressed" % inputs)
        self.say(*lines)
        self.presses += 1
        while_down = self.now + 40
        while self.now < while_down and not self.made(lines[-1]):
            yield
            seen.append(Reading(self.game))
        # (then until the game has gone on: a throw, a weapon that is loaded, and a fall take a second or two of its time)
        tick, end = self.game.tick or 0, self.now + 40
        yield from self.wait(1.5)
        while self.now < end and not self.game.paused and (self.game.tick or 0) < tick + 75:
            yield
            seen.append(Reading(self.game))
        after = Reading(self.game)
        if not after.there:
            raise GaveUp("the player has no body after %s" % inputs)
        seen = [r for r in seen if r.there]
        if inputs == FULL:
            self.full = max([r.speed for r in seen] + [0])
        wrong = rule and (rule(before, seen, after, self.full) if rule is slower else rule(before, seen, after))
        self.run.tried.append((inputs, wrong))
        self.note("KEY %s: %s" % (inputs, wrong or "right"))
        if wrong:
            self.fault("%s: %s" % (inputs, wrong))

    def one_by_one(self, presses):
        for inputs, lines, rule in presses:
            yield from self.do(inputs, lines, rule)

    def both_kinds(self):
        """Two grenades of each kind put into the player's hand: one kind alone has nothing to change to."""
        self.poke(Reading(self.game).address + GRENADES, b"\2\2")
        yield from self.wait(1)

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
            off = (math.degrees(math.atan2(place[1] - at.place[1], place[0] - at.place[0])) - at.across + 180) % 360 - 180
            self.say("+0 mouse %d 0" % (0 if abs(off) < 4 else turn(off)))
            if (abs(off) < 30) != walking:
                walking = not walking
                self.say("+0 %s w" % ("down" if walking else "up"))
            yield from self.wait(0.35)
        self.say("+0 mouse 0 0", "+0 up w", *(["+0 up lshift"] if slowly else []))
        yield from self.wait(1)
        at = Reading(self.game)
        return at.there and math.dist(place[:2], at.place[:2]) < near + 0.5

    def face(self, place, seconds=6):
        """Turns with the mouse until the player looks towards a place."""
        end = self.now + seconds
        while self.now < end:
            at = Reading(self.game)
            if not at.there:
                break
            off = (math.degrees(math.atan2(place[1] - at.place[1], place[0] - at.place[0])) - at.across + 180) % 360 - 180
            if abs(off) < 10:
                break
            self.say("+0 mouse %d 0" % turn(off))
            yield from self.wait(0.35)
        self.say("+0 mouse 0 0")

    def lying(self, flag=0, carried=False):
        """The weapons that lie about, of another kind than the one in the hand (CARRIED: than any the player has, as of one on the
        back the game takes the rounds alone) and with FLAG among their kind's, the nearest first: [(how far, handle, place)]. The
        one the player has just put down is none: the game does not give it back to him (player_interaction_consider_weapon,
        src/player_interaction.cpp)."""
        m, at = self.game.memory, Reading(self.game)
        mine = {m.word(thing(m, at.objects, w)) for i, w in enumerate(at.weapons)                 # (an object begins with its kind)
                if w != -1 and (carried or i == at.right)}

        def other(address, raw):
            definition = m.word(m.word(m.at(DEFINITIONS)) + 16 * struct.unpack_from("<H", raw, 0)[0] + 8)
            return struct.unpack_from("<I", raw, 0)[0] not in mine and m.word(address + PUT_DOWN_BY, "<i") != at.unit and \
                (m.word(definition + KIND_FLAGS) or 0) & flag == flag
        return self.about(WEAPON, other)

    def about(self, wanted, rule=lambda address, raw: True, floor=2.5):
        """The things of a kind, not more than FLOOR higher or lower, that nothing carries and RULE takes, the nearest first:
        [(how far, handle, place)]."""
        m, at, got = self.game.memory, Reading(self.game), []
        for i in range(max(0, min(m.pointed(OBJECTS, POOL_COUNT, "<i") or 0, 2048))):
            head = m.bytes(at.objects + 12 * i, 12)
            salt, _, kind, _, address = struct.unpack("<HBBII", head) if head else (0,) * 5
            raw = m.bytes(address, 0x80) if salt and kind == wanted and address else None
            if raw and struct.unpack_from("<i", raw, PARENT)[0] == -1 and rule(address, raw):
                place = struct.unpack_from("<3f", raw, PLACE)
                if abs(place[2] - at.place[2]) < floor:
                    got.append((math.dist(place, at.place), salt << 16 | i, place))
        return sorted(got)

    def second_weapon(self):
        """A weapon off the ground into the left hand, one of a kind that can be held so."""
        tried = set()
        while len(tried) < 8:
            near = [w for w in self.lying(EITHER_HAND) if w[1] not in tried]
            if not near:
                break
            tried.add(near[0][1])
            if not (yield from self.go_to(near[0][2], seconds=25)):
                continue
            self.say(*TAKES[0][1])
            yield from self.wait(3.5)
            if Reading(self.game).left >= 0:
                self.run.tried.append((TAKES[0][0], None))
                return True
        self.fault("no weapon near by came into the left hand (%d tried)" % len(tried))
        return False

    def swap_at_one(self):
        """E held at a weapon on the ground, the first one that the game itself has as the thing in reach."""
        tried = set()
        while len(tried) < 6:
            near = [w for w in self.lying(carried=True) if w[1] not in tried]
            if not near:
                break
            _, handle, place = near[0]
            tried.add(handle)
            if not (yield from self.go_to(place, seconds=25)):
                continue
            yield from self.wait(1)
            place = next((w[2] for w in self.lying(carried=True) if w[1] == handle), place)     # (one can roll on)
            yield from self.go_to(place, 0.3, 15, slowly=True)
            if (yield from self.until(lambda: Reading(self.game).there and Reading(self.game).target & 0xffffffff == handle, 5)):
                yield from self.one_by_one(SWAPS)
                return
            self.note("the weapon walked to is not what the game has in reach")
        self.fault("no weapon near by came into reach (%d tried): e held at one was not tried" % len(tried))

    def ride(self):
        """Into the driver's seat of a vehicle near by, a way ahead in it, and out. The game offers a seat on its own side of the
        vehicle alone, and to a player who looks that way, so he goes round it until it is the driver's. (A gun on a vehicle is a
        thing of its own, whose gunner sits on a first seat too.)"""
        def driven(address, raw):
            m = self.game.memory
            definition = m.word(m.word(m.at(DEFINITIONS)) + 16 * struct.unpack_from("<H", raw, 0)[0] + 8)
            return m.word(definition + VEHICLE_TYPE, "<h") in DRIVEN

        def offered():
            at = Reading(self.game)
            return at.there and at.offer == FREE_SEAT and not at.seat and at.target & 0xffffffff in [handle for _, handle, _ in near]
        near = self.about(VEHICLE, driven, 6)[:4]
        for _, _, place in near:
            for side in range(8):
                x, y = 1.2 * math.cos(side * math.pi / 4), 1.2 * math.sin(side * math.pi / 4)
                there = yield from self.go_to((place[0] + x, place[1] + y, place[2]), 0.4, 25 if not side else 6, until=offered)
                if not offered():
                    yield from self.face(place)
                if (yield from self.until(offered, 1)):
                    yield from self.one_by_one(RIDES)
                    return
                if not there and not side:
                    break               # (something stands before this one)
        self.fault("no vehicle near by offered its driver's seat (%d tried): e held at one was not tried" % len(near))

    # ---- the cases
    def keys_campaign(self):
        yield from self.begin({})
        yield from self.wait(1)
        self.poke(self.game.memory.at(evening.SLOTS) + trouble.PROFILE_LEVELS, struct.pack("<4i", *trouble.LAST_LEVELS))
        yield from self.main_row(0, evening.CAMPAIGN_MENU)
        yield from self.choose(0, evening.LEVELS, seconds=20)
        yield from self.wait(1)
        yield from self.row(LEVEL)
        yield from self.press("a-button", evening.DIFFICULTY, seconds=20)
        yield from self.row(0)
        self.tap("a-button")
        yield from self.in_level()
        yield from self.played()
        yield from self.wait(3)
        for presses in (MOVES, ARMS, TWO_CARRIED):
            yield from self.one_by_one(presses)
        yield from self.both_kinds()
        for presses in (KINDS, LAMP, PAUSES, GOES_ON):
            yield from self.one_by_one(presses)
        self.run.close()
        yield from self.wait(90)

    def to_lobby(self):
        yield from self.begin({})
        yield from self.main_row(2, evening.SIGN_IN)
        yield from self.wait(2)
        yield from self.press("a-button", evening.LOBBY, seconds=25)
        yield from self.wait(4)

    def shared_begins(self):
        self.tap("a-button")
        # (three seconds of the game's own: a map is still being set up in its first ticks)
        if not (yield from self.until(lambda: self.game.state == evening.SHARED and (self.game.tick or 0) > 90, 300)):
            raise GaveUp("the split screen game did not start")
        yield from self.wait(2)

    def keys_ride(self):
        yield from self.to_lobby()
        yield from self.pick(0, evening.MAPS, RIDE_MAP)
        yield from self.shared_begins()
        yield from self.ride()
        self.run.close()
        yield from self.wait(90)

    def keys_shared(self):
        yield from self.to_lobby()
        for inputs, lines, rule in LOBBY:           # (no body in the menus: the screens alone say it)
            self.say(*lines)
            yield from self.until(lambda: rule is None or rule(None, None, Shown(self.game)) is None, 12)
            yield from self.wait(1.5)
            wrong = rule and rule(None, None, Shown(self.game))
            self.run.tried.append((inputs, wrong))
            if wrong:
                self.fault("%s in the lobby: %s" % (inputs, wrong))
        if self.game.rows.get(self.game.top()[0]) is not None:
            yield from self.row(0)
        yield from self.shared_begins()
        yield from self.one_by_one(LIST)
        if (yield from self.second_weapon()):
            yield from self.one_by_one(TWO_HANDS)
            yield from self.swap_at_one()
        yield from self.one_by_one(PAUSES)
        self.run.close()
        yield from self.wait(90)


class Shown:
    """The screen in front alone."""

    def __init__(self, game):
        self.screen, self.row = game.top()[1], game.rows.get(game.top()[0])


def at_keys(kind):
    """trouble.py's start of the game, on Linux or under Wine, with no gamepad."""
    class Start(kind):
        person = AtTheKeyboard

        def environment(self):
            env = super().environment()
            for name in ("HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"):
                env.pop(name, None)
            env["HALO2_PORT_GAMEPADS"] = "0"
            return env
    return Start


def one(args, case):
    """A case: (faults, what is to be told)."""
    top = args.out / case
    if args.windows:
        trouble.own_prefix(args.wine_prefix, top / "prefix")
    trouble.empty(top / "drives")
    run = at_keys(trouble.UnderWine if args.windows else trouble.Run)(
        args, case, case, top / "run", top / "drives", getattr(AtTheKeyboard, case.replace("-", "_")), {}, 2700)
    run.tried = []
    seconds, status = run.go()
    run.faults += trouble.judge_close("level" if case == "keys-campaign" else "", seconds, status, run.lines(), run.usual_end) \
        if run.closed_at else ["it did not come to its end"] + trouble.crashes(run.lines())
    told = ["%d presses of %d keys and buttons, %d of them wrong" % (
        len(run.tried), len({word for inputs, _ in run.tried for word in inputs.split()}), sum(1 for _, wrong in run.tried if wrong))]
    for line in told + ["FAULT " + fault for fault in run.faults]:
        print("%s: %s" % (case, line), flush=True)
    if not args.keep:
        trouble.empty(top / "drives")
    return run.faults, told


def default_map():
    """The inputs of the window's default map, by port/window/demo.py's table (port/window/test.py holds that against window.c)."""
    spec = importlib.util.spec_from_file_location("port_window_demo", HERE.parent / "window" / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    return {pair.split(":")[1] for _, pairs, _, _ in demo.CONTROLS for pair in pairs}


if __name__ == "__main__":
    sys.exit(trouble.main(CASES, one, __doc__, {}))
