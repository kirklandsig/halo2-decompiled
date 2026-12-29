"""Stand-in levels with an enemy, for the checks of how the level answer (player/level.py) takes fire and fights back.

Start with fire_world_run(). Each world simulates play. Its watcher supplies the values the level answer
reads from the game. FireWorld models incoming fire. FightWorld adds return fire. Its subclasses model
weapon climb, a squad wait, the game's look controls and weapons with limited ammunition.

For tests that call the level answer directly, start with quiet_answer() or beside_enemy()."""

import math
import struct
import types

from winplay import geometry, memory
from winplay.player import arms, common, device, look, scripts_read, structures, weapons
from winplay.player.riding import OBJECT_BIPED, OBJECT_VEHICLE
from winplay.tests.worlds import DEFAULT_BOXES, DeviceWorld, script_call
from winplay.tests.level_worlds import BackWorld, LevelWatcher, answer_of, play, waiting_thread


FAR = (30.0, 30.0, 1.0)         # an enemy there takes no part


class FireWorld(BackWorld):
    """BackWorld with a unit of another team at FOE until FOE_UNTIL:
     while the player's unit stands within REACH of it (flat) after the
    opening scene, its shield falls SHIELD a second and, once that is gone,
    its body BODY a second; out of reach for 3 s the shield comes back at
    0.2 a second (the body does not). A body at 0 is a death: the level is
    set back (BackWorld's set back) with the unit whole again. A vehicle
    of the player's team keeps 2 beside the unit (UnitWatcher adds it)."""

    def __init__(self, start, boxes, waits, foe=(-0.5, 7.2, 1.0), reach=3.6, foe_until=150.0, shield=0.4, body=0.2,
                 **world):
        BackWorld.__init__(self, start, boxes, waits, **world)
        self.foe, self.reach, self.foe_until, self.rates = list(foe), reach, foe_until, (shield, body)
        self.body, self.shield, self.quiet, self.deaths, self.lowest = 1.0, 1.0, 0.0, 0, 1.0

    def read(self):
        BackWorld.read(self)
        dt = DeviceWorld.FRAME
        if self.t >= self.scene_end and self.t < self.foe_until and geometry.flat(self.unit(), self.foe) <= self.reach:
            self.quiet = 0.0
            if self.shield > 0.0:
                self.shield = max(0.0, self.shield - self.rates[0] * dt)
            else:
                self.body = max(0.0, self.body - self.rates[1] * dt)
        else:
            self.quiet += dt
            if self.quiet >= 3.0:
                self.shield = min(1.0, self.shield + 0.2 * dt)
        self.lowest = min(self.lowest, self.body)
        if self.body <= 0.0:
            self.deaths += 1
            self.back_at, self.body, self.shield = self.t, 1.0, 1.0


class UnitWatcher(LevelWatcher):
    """LevelWatcher with the object headers of a FireWorld: the player's unit (index 1, team 1), the unit of another team
    (index 2, team 2, while it lives) and a vehicle of the player's team (index 3), each object's center, vitality and team
    at the offsets player/vitals.py reads."""

    def value(self, spec):
        if spec[0] == common.PLAYER_UNIT_HANDLE:
            return 0x00050001
        return LevelWatcher.value(self, spec)

    OBJECT_STRIDE = 0x10000     # each object has its own block, with block zero unused

    def object_address(self, handle):
        return self.OBJECT_STRIDE * ((handle & 0xffff) + 1)

    def split_address(self, address):
        """Return the object index and field offset for an address from object_address()."""
        block, offset = divmod(address, self.OBJECT_STRIDE)
        return block - 1, offset

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        w = self.world
        units = [(1, OBJECT_BIPED)]
        if w.t < w.foe_until:
            units.append((2, OBJECT_BIPED))
        units.append((3, OBJECT_VEHICLE))
        return [(index, kind, self.object_address(index)) for index, kind in units]

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        u = w.unit()
        center, vit, team = {1: (u, (1.0, 1.0, w.body, w.shield), 1),
                             2: (w.foe, (1.0, 1.0, 1.0, 1.0), 2),
                             3: ([u[0] + 2.0, u[1], u[2]], (1.0, 0.0, 1.0, 0.0), 1)}[idx]
        if at == memory.UNIT_CENTER:
            return struct.pack("<3f", *center)
        if at == common.OBJECT_VITALITY:
            return struct.pack("<4f", *vit)
        if at == common.OBJECT_TEAM:
            return struct.pack("<h", team)
        return None


def fire_world_run(retreat=True, limit=300.0, fight=False, watcher=None, kind=None, ways=None, boxes=None, read_every=0.5,
                   **world):
    """Run the view, device, volume and level answers together. Return the world and the level answer.
    By default, FireWorld waits for volumes 9 and 12. An enemy stands near the middle of the route
    between them. Read the watches on the first frame and then at least READ_EVERY seconds apart."""
    boxes = boxes or {9: DEFAULT_BOXES[9],
                      12: ((-6.0, 6.0, 0.8), 30.0, (1.2, 0.8, 2.0), common.VOLUME_NONE)}
    w = (kind or FireWorld)([0.0, 0.0, 1.6], boxes, (9, 12), scene_end=20.0, **world)
    lv = answer_of(w, watcher or UnitWatcher, ways=ways)
    lv.retreat_on, lv.fight_on = retreat, fight
    play(w, lv, limit, read_every)
    return w, lv


def button_presses(steps):
    """Yield the script line and button for each press, in order."""
    for line, action, words, *_ in steps:
        if action == "press":
            yield line, words[0]


class FightWorld(FireWorld):
    """FireWorld whose unit of another team can be shot: each read of the right trigger held with the view within 7 degrees
    of it (more when it is near: 0.3 at its distance), flat and up, takes HIT from its shield and then its body; with none
    left it is gone. WALL: nothing reaches it. PEACE: the player's team's 16 bits of the table of teams at peace. ALLY: the
    unit of the player's own team stands 1 from the player's toward the enemy, on the flat."""

    def __init__(self, start, boxes, waits, hit=0.06, wall=False, peace=2, ally=False, foe_shield=1.0, **world):
        FireWorld.__init__(self, start, boxes, waits, **world)
        self.hit, self.wall, self.peace, self.ally = hit, wall, peace, ally
        self.foe_vital, self.fire_lines, self.fired, self.hits, self.foe_gone = [1.0, foe_shield], set(), 0, 0, None

    def play(self, now, steps):
        self.fire_lines.update(line for line, button in button_presses(steps) if button == "right-trigger")
        return FireWorld.play(self, now, steps)

    def firing(self):
        return "right-trigger" in self.downs or self.pressed in self.fire_lines

    def damage_foe(self, amount):
        """Damage the shield or, if it was already empty, the body. Record when the body reaches zero."""
        body, shield = self.foe_vital
        if shield > 0.0:
            self.foe_vital[1] = max(0.0, shield - amount)
        else:
            self.foe_vital[0] = max(0.0, body - amount)
            if self.foe_vital[0] <= 0.0 < body:
                self.foe_until = self.foe_gone = self.t

    def ally_at(self):
        u, f = self.unit(), self.foe
        n = max(geometry.flat(u, f), 0.01)
        return [u[0] + (f[0] - u[0]) / n, u[1] + (f[1] - u[1]) / n, u[2]]

    def aim_off(self):
        """Return the yaw and pitch errors in degrees and the horizontal range used for pitch and hit tolerance."""
        away = max(geometry.flat(self.eye, self.foe), 0.2)
        side = geometry.angle_change(self.yaw, geometry.bearing(self.eye, self.foe))
        tilt = math.degrees(math.atan2(self.foe[2] - self.eye[2], away))
        return side, tilt - self.pitch, away

    def read(self):
        FireWorld.read(self)
        if not self.firing() or self.t >= self.foe_until:
            return
        self.fired += 1
        if self.wall:
            return
        side, up, away = self.aim_off()
        near = max(7.0, math.degrees(math.atan2(0.3, away)))
        if abs(side) > near or abs(up) > near:
            return
        self.hits += 1
        self.damage_foe(self.hit)


class FightWatcher(UnitWatcher):
    """UnitWatcher with a FightWorld's table of teams at peace, the vitality of its unit of another team, and its ally's
    place."""

    def value(self, spec):
        if spec[0] == common.TEAMS_AT_PEACE % (common.TEAMS_AT_PEACE_AT + 2):
            return self.world.peace
        return UnitWatcher.value(self, spec)

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        if idx == 2 and at == common.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 1.0, *w.foe_vital)
        if idx == 3 and at == memory.UNIT_CENTER and w.ally:
            return struct.pack("<3f", *w.ally_at())
        return UnitWatcher.read_at(self, address, size)


class ClimbWorld(FightWorld):
    """FightWorld whose weapon lifts the view by CLIMB degrees each read its trigger is held, and whose look stick turns it
    by the square of its way past the dead zone."""

    def __init__(self, *args, climb=1.2, **world):
        FightWorld.__init__(self, *args, **world)
        self.climb = climb

    def look_part(self, v):
        dead, whole = common.STICK_DEAD, device.DEVICE_DEFLECT
        return 0.0 if abs(v) <= dead else math.copysign(((abs(v) - dead) / (whole - dead)) ** 2 * whole, v)

    def read(self):
        FightWorld.read(self)
        if self.firing():
            self.pitch = min(85.0, self.pitch + self.climb)


class SquadWorld(FightWorld):
    """FightWorld whose script, once volume 9's wait has passed, waits until none of a squad lives (function 326's count at
    0, function 13): the unit of another team is that squad; then for volume 12."""

    def living_wait(self):
        return self.waits == [12] and self.foe_gone is None

    def read(self):
        if self.living_wait():
            keep, self.waits = self.waits, []
            FightWorld.read(self)
            self.waits = keep
        else:
            FightWorld.read(self)

    def threads(self):
        if self.living_wait():
            living = script_call(common.LEVEL_LIVING[0], ("value", scripts_read.LEVEL_BOOLEAN, 0x25))
            none_left = script_call(structures.LEVEL_EQUAL, living, ("value", scripts_read.LEVEL_BOOLEAN, 0))
            return [waiting_thread(0x00280000, 40, none_left)]
        return FightWorld.threads(self)


class RuleWorld(ClimbWorld):
    """Simulate aiming at an enemy that walks in a circle.
    The look stick follows the game's rule in look.py with test settings. The view turns more slowly
    near the enemy. A shot hits if both aim errors fit within the angle that 0.25 world units spans
    at the enemy's distance, plus half a degree.
    With LATE set, the camera direction updates only every LATE seconds, when a picture is drawn.
    With RECORD true, the control record also gives the current view direction."""

    # The look stick's settings, as port/play/driver/look.py reads them. CURVE: the points of the response curve.
    # SIDE: the threshold past which a turn speeds up, then the seconds that takes and the factor it reaches, to the side.
    # UP: the same seconds and factor for up and down. SPEED: degrees a second to the side and up.
    # AID: its first number is the share of the speed that is lost near an enemy. Look ignores the second.
    CURVE = [0.0, 0.1, 0.25, 0.5, 1.0]
    SIDE = [0.8, 0.5, 2.0]
    UP = [0.5, 1.5]
    SPEED = [120.0, 60.0]
    AID = [0.4, 0.0]

    def __init__(self, *args, circle=0.8, pace=1.2, late=0.0, record=True, **world):
        ClimbWorld.__init__(self, *args, **world)
        self.late, self.record, self.picture = late, record, None
        self.rule = look.game_look.Look(self.CURVE, self.SIDE[0], (tuple(self.SIDE[1:]), tuple(self.UP)), tuple(self.SPEED))
        self.circle, self.pace, self.middle = circle, pace, list(self.foe)
        self.look_held, self.first_hit_at = [0.0, 0.0], None

    def play(self, now, steps):
        """Cancel pending steps on drop and convert positive delays in seconds to whole gamepad reads."""
        got = []
        for line, action, words, *note_and_time in steps:
            if action == "drop":
                self.queue, self.wait = [], 0
                got.append(line)
                continue
            when = note_and_time[1] if len(note_and_time) > 1 else None
            if when and when[-1] not in "rt" and float(when) > 0.0:
                note_and_time[1] = "+%dr" % max(1, int(round(float(when) / self.FRAME)))
            step = (line, action, words, *note_and_time)
            got += ClimbWorld.play(self, now, [step])
        return got

    def look_part(self, v):
        return 0.0

    def values(self):
        got = list(ClimbWorld.values(self))
        if self.late:
            if self.picture is None or self.t - self.picture[0] >= self.late - 1e-6:
                self.picture = (self.t, got[1])
            got[1] = self.picture[1]
        return got

    def apply_look(self):
        """Turn the view by the look stick, slowing both axes near the enemy."""
        dead = look.game_look.DEAD
        part = [max(0.0, abs(v) - dead) / (1.0 - dead) for v in self.sticks["right"]]
        big, small = max(part), min(part)
        diagonal_scale = (1.0 + (small / big) ** 2) ** 0.5 if big > 0.0 else 1.0
        stick_scale = diagonal_scale * diagonal_scale if small > 0.1 * diagonal_scale else diagonal_scale
        side, up, _ = self.aim_off()
        slow = 1.0 - self.AID[0] if max(abs(side), abs(up)) <= 8.0 else 1.0
        turned = []
        for k, v in enumerate(part):
            v = min(1.0, v * stick_scale)
            turned.append(math.copysign(self.rule.turn(k, v, self.FRAME, self.look_held[k]) * slow if v > 0.0 else 0.0,
                                        self.sticks["right"][k]))
            self.look_held[k] = self.look_held[k] + self.FRAME if v >= self.rule.threshold else 0.0
        self.yaw = geometry.angle_change(0.0, self.yaw - turned[0])
        self.pitch = max(-85.0, min(85.0, self.pitch + turned[1]))

    def read(self):
        a = self.pace / self.circle * self.t if self.circle else 0.0
        self.foe[0] = self.middle[0] + self.circle * math.cos(a)
        self.foe[1] = self.middle[1] + self.circle * math.sin(a)
        self.wall = True                     # Only the narrower aim test below can score a hit.
        ClimbWorld.read(self)
        self.apply_look()
        if self.firing() and self.t < self.foe_until:
            side, up, away = self.aim_off()
            if max(abs(side), abs(up)) <= math.degrees(math.atan2(0.25, away)) + 0.5:
                self.hits += 1
                self.first_hit_at = self.first_hit_at or self.t
                self.damage_foe(self.hit)


class RuleWatcher(FightWatcher):
    """FightWatcher with a RuleWorld's look settings."""

    def value(self, spec):
        w, name = self.world, spec[0]
        rule, curve = look.game_look, w.CURVE + [9.9] * 3       # (what lies past the curve's end is anything)
        got = {rule.COUNT: len(w.CURVE), rule.RAMPS[0]: w.SIDE, rule.RAMPS[1]: w.UP, rule.SPEED: w.SPEED, rule.HELP: w.AID,
               rule.HELD: w.look_held, rule.VIEW: [math.radians(w.yaw), math.radians(w.pitch)] if w.record else None}
        got.update((rule.CURVE[k], curve[4 * k:4 * k + 4]) for k in range(2))
        got = {look.our_spec(place): value for place, value in got.items()}
        return got[name] if name in got else FightWatcher.value(self, spec)


LOOSE_WEAPON_INDEX = 12
LOOSE_WEAPON_FLAGS = 4     # before adding ITEM_KEPT for a weapon held by another unit


class ArmsWorld(FightWorld):
    """FightWorld whose unit holds two weapons with ROUNDS ([loaded, spare] each): the trigger takes one a read and tells on
    nobody without one; the Y button changes the weapon in hand; the B button strikes the unit of another team within 1.2 of
    the unit on the flat and 40 degrees of the view's yaw. A blow does 0.7 damage unless TELLS is false.
    The X button held 8 reads takes the weapon LYING ([place, [loaded, spare]]) within 0.6 on the flat
    in place of the one in hand."""

    def __init__(self, start, boxes, waits, rounds=((3, 0), (200, 0)), lying=None, fills=0, tells=True, kept=False, **world):
        FightWorld.__init__(self, start, boxes, waits, **world)
        self.kept = kept                    # (KEPT: whether the one that lies is in another unit's keeping)
        self.fills, self.filled, self.tells = fills, 0, tells        # (TELLS: whether a blow takes anything)
        self.held_weapons = [[10, list(rounds[0])], [11, list(rounds[1])]]
        self.slot, self.lying, self.buttons = 0, lying, {}
        self.melee_hits, self.x_held_reads, self.dry = 0, 0, False

    def firing(self):
        return not self.dry and FightWorld.firing(self)

    def rounds_for(self, index):
        """Return the loaded and spare rounds of a held or loose weapon, or None if it is absent."""
        for held, rounds in self.held_weapons:
            if held == index:
                return rounds
        if index == LOOSE_WEAPON_INDEX and self.lying:
            return self.lying[1]
        return None

    def play(self, now, steps):
        self.buttons.update(button_presses(steps))
        return FightWorld.play(self, now, steps)

    def read(self):
        rounds = self.held_weapons[self.slot][1]
        self.dry = sum(rounds) <= 0
        was = self.pressed
        FightWorld.read(self)
        button = self.buttons.get(self.pressed)
        first = button is not None and self.pressed != was
        if self.firing():
            rounds[0 if rounds[0] else 1] -= 1
        elif button == "y-button" and first:
            self.slot = 1 - self.slot
        elif button == "b-button" and first:
            away = geometry.flat(self.unit(), self.foe)
            if self.t < self.foe_until and away <= 1.2 and \
                    abs(geometry.angle_change(self.yaw, geometry.bearing(self.eye, self.foe))) <= 40.0:
                self.melee_hits += 1
                self.damage_foe(0.7 if self.tells else 0.0)
        self.x_held_reads = self.x_held_reads + 1 if button == "x-button" else 0
        if self.x_held_reads == 1 and self.fills:
            # a tap of it loads the weapon in hand: up to FILLS rounds
            rounds = self.held_weapons[self.slot][1]
            more = min(self.fills - rounds[0], rounds[1])
            rounds[0], rounds[1], self.filled = rounds[0] + more, rounds[1] - more, self.filled + (1 if more else 0)
        if self.x_held_reads == 8 and self.lying and geometry.flat(self.unit(), self.lying[0]) <= 0.6:
            self.held_weapons[self.slot], self.lying = [LOOSE_WEAPON_INDEX, list(self.lying[1])], None


class ArmsWatcher(FightWatcher):
    """FightWatcher with an ArmsWorld's weapons: the slot in hand and the handles in the unit, each weapon's rounds, and the
    one that lies nearby (index 12), free or kept, among the objects of the weapons' type."""

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        if tuple(types) == common.OBJECT_WEAPON_TYPES:
            if not self.world.lying:
                return []
            weapon_type, = common.OBJECT_WEAPON_TYPES
            return [(LOOSE_WEAPON_INDEX, weapon_type, self.object_address(LOOSE_WEAPON_INDEX))]
        return FightWatcher.objects(self, types, most)

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        if idx == 1 and at == arms.UNIT_WEAPON_SLOT:
            return struct.pack("<2b", w.slot, -1)
        if idx == 1 and at == arms.UNIT_WEAPONS:
            return struct.pack("<4i", *([0x70000 + x[0] for x in w.held_weapons] + [-1, -1]))
        rounds = w.rounds_for(idx)
        if rounds is not None:
            if at == arms.WEAPON_ROUNDS:
                loaded, spare = rounds
                return struct.pack("<2h", spare, loaded)
            if at == 0:
                return struct.pack("<i", -1)            # (its kind: no definition to be read)
        if idx == LOOSE_WEAPON_INDEX and w.lying:
            if at == memory.UNIT_CENTER:
                return struct.pack("<3f", *w.lying[0])
            if at == weapons.ITEM_FLAGS:
                return struct.pack("<I", LOOSE_WEAPON_FLAGS | (weapons.ITEM_KEPT if w.kept else 0))
            return struct.pack("<i", -1)
        return FightWatcher.read_at(self, address, size)


# ---- a level answer of no run, asked by hand

VIEW = types.SimpleNamespace(inverted=False, frame_time=0.05)


def at_east(x, y=0.0):
    """The unit's read at (X, Y), looking east."""
    return {"unit center": [x, y, 1.0], "point": [0.0, 0.0, 1.6], "direction": [1.0, 0.0, 0.0], "second": 10.0}


def fight_answer():
    """Build a level answer for direct calls in a fight at volume 9, without recording rows."""
    w = FightWorld([0.0, 0.0, 1.6], {9: DEFAULT_BOXES[9]}, (9,))
    lv = answer_of(w, FightWatcher)
    lv._row = lambda *args: None
    return lv


def quiet_answer():
    """Return a level answer for tests that call it directly without running the world.
    It records no rows and ignores calls to _push. Methods that call view._step directly still send commands."""
    lv = fight_answer()
    lv._push = lambda *args, **kw: None
    return lv


def track_east(count, start=0.0):
    """COUNT places one unit apart on the way east from START, the first with the shield full."""
    return [{"at": [x + start, 0.0, 1.0], "full": x == 0, "second": 1.0} for x in range(count)]


def enemy_to_east(away, shield, body):
    """Build the reading for enemy 4 standing AWAY units east of the player on the same floor."""
    return {"distance": away, "kind": OBJECT_BIPED, "index": 4, "team": 0, "peace": False,
            "height": 0.0, "at": [away, 0.0, 1.0], "body": body, "shield": shield}


def beside_enemy(away, shield=0.0):
    """A quiet_answer() with one enemy AWAY to the east and volume 27 in its list of hops."""
    lv = quiet_answer()
    lv.last_second, lv.hops = 10.0, [{"index": 27}]
    lv.vital = {"second": 10.0, "body": 1.0, "shield": 1.0, "max shield": 1.0, "place": None}
    lv.others = [enemy_to_east(away, shield, body=1.0)]
    return lv
