"""Check the effects of keyboard, mouse and gamepad input in keys.py.
Each rule takes readings BEFORE and AFTER a press and a list of readings SEEN in between.
It returns a description of the fault or None. slower() also takes the measured full speed."""

import math

from person.body import FREE_SEAT, JUMP, TURN_OVER, USE

MIN_MOVE_DISTANCE = 0.15
SLOW_SPEED_FRACTION = 0.8
MIN_LOOK_DEGREES = 0.3
MIN_JUMP_HEIGHT = 0.4
MIN_DRIVE_DISTANCE = 0.3
UPRIGHT_THRESHOLD = 0.8
MAX_STILL_DISTANCE = 0.1


def ways(before, after):
    """How far the player has gone, ahead and to the left as the view was."""
    x, y, a = after.place[0] - before.place[0], after.place[1] - before.place[1], math.radians(before.across)
    return x * math.cos(a) + y * math.sin(a), y * math.cos(a) - x * math.sin(a)


def turned(before, after):
    """Return the turn in degrees (left, up), wrapping the horizontal change into [-180, 180)."""
    return (after.across - before.across + 180) % 360 - 180, after.up - before.up


def goes(ahead, left):
    def rule(before, seen, after):
        forward, sideways = ways(before, after)
        far = forward * ahead + sideways * left
        # Check that the player moves farther in the requested direction than across it.
        # Set one of ahead and left to 1 or -1 and the other to zero.
        return None if far > MIN_MOVE_DISTANCE and far > abs(forward * left) + abs(sideways * ahead) else \
            "went %.2f ahead and %.2f to the left" % (forward, sideways)
    return rule


def slower(before, seen, after, full):
    top = max((r.speed for r in seen), default=0)
    return None if 0 < top < SLOW_SPEED_FRACTION * full else "goes at %.3f where the full speed is %.3f" % (top, full)


def looks(left, up):
    def rule(before, seen, after):
        horizontal, vertical = turned(before, after)
        return None if horizontal * left + vertical * up > MIN_LOOK_DEGREES else \
            "the view went %.1f to the left and %.1f up" % (horizontal, vertical)
    return rule


def acts(bit, name):
    return lambda before, seen, after: None if any(r.actions & bit for r in seen + [after]) else \
        "the game was not asked to %s" % name


def jumps(before, seen, after):
    top = max(r.place[2] for r in seen + [after]) - before.place[2]
    asked = acts(JUMP, "jump")(before, seen, after) or "but was asked to jump"
    return None if top > MIN_JUMP_HEIGHT else "came only %.2f off the ground (%s)" % (top, asked)


def loads(hand, more):
    """Check that the weapon in HAND gains ammunition or charge if MORE is true, and loses it otherwise."""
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
    return None if after.grenade_kind != before.grenade_kind and after.grenade_kind >= 0 else \
        "the same kind of grenade stays chosen"


def throws(before, seen, after):
    kind = before.grenade_kind
    return None if 0 <= kind < 2 and after.grenades[kind] == before.grenades[kind] - 1 else \
        "the grenades were %s and are %s" % (before.grenades, after.grenades)


def lights(before, seen, after):
    """Checks whether the player's light changes state at any reading during or after the press.
    With the global light switch off, the light goes out after four seconds."""
    return None if any(r.light != before.light for r in seen + [after]) else \
        "the light stays %s" % ("on" if before.light else "off")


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
    """Expect one STEP. A larger change in row number allows for wrapping around the list."""
    def rule(before, seen, after):
        if before.row is not None and after.row is not None:
            change = after.row - before.row
            if change != 0 and (change == step or abs(change) > 1):
                return None
        return "the row was %s and is %s" % (before.row, after.row)
    return rule


def takes_left(before, seen, after):
    return None if before.left < 0 <= after.left else "no weapon came into the left hand"


def puts_down(before, seen, after):
    return None if after.left < 0 <= before.left else "the left hand's weapon stays"


def swaps(before, seen, after):
    """The weapon that the game had as the thing in reach is in the hand, and was not there before."""
    if before.target == -1 or before.target in before.weapons:
        return "no weapon was in reach as the press began"
    taken = after.right >= 0 and after.weapons[after.right] == before.target
    return None if taken else "the weapon on the ground did not come into the hand"


def gets_in(before, seen, after):
    """The player sits on the very seat that the game had in reach."""
    if before.rides != -1 or before.offer != FREE_SEAT:
        return "no seat was in reach as the press began"
    if after.rides == -1:
        return "the player stands beside the vehicle"
    return None if (after.rides, after.sits) == (before.target, before.seat) else "the player sits elsewhere"


def drives(before, seen, after):
    if None in (before.ride_place, after.ride_place):
        return "the player sits in nothing"
    far = math.dist(before.ride_place, after.ride_place)
    return None if far > MIN_DRIVE_DISTANCE else "the vehicle went %.2f" % far


def shoots(before, seen, after):
    if before.gun_works:
        return "the vehicle's gun was at work before the press"
    return None if any(r.gun_works for r in seen) else "the vehicle's gun did nothing"


def sets_upright(before, seen, after):
    if before.offer != TURN_OVER or before.target != before.watched:
        return "the vehicle on its back was not in reach as the press began"
    up = max(r.roof for r in seen + [after])
    return None if up > UPRIGHT_THRESHOLD else \
        "the vehicle still lies on its back" if up < 0 else "the vehicle came only half way round"


def switches(before, seen, after):
    if before.offer != USE or before.target != before.watched:
        return "the switch was not in reach as the press began"
    return None if any(r.switched != before.switched for r in seen + [after]) else "the switch stays as it was"


def gets_out(before, seen, after):
    if before.rides == -1:
        return "the player sat in nothing"
    return None if after.rides == -1 else "the player stays in the vehicle"


def stands(before, seen, after):
    far = math.hypot(*ways(before, after))
    return None if far < MAX_STILL_DISTANCE else "went %.2f, though the key is no button's now" % far
