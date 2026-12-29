"""Check which inputs keys.py exercises, how it judges their effects and how it reads the window's log.
The tests use made-up readings of the game."""

import re
from types import SimpleNamespace
from unittest import mock

import keys
from person import body, screens
from person.keyboard import AtTheKeyboard
from rules import keys as rules
from rules import presses
from tests.checks import ROOT, check
from tests.made_up import MadeUpRun, Opening


class Read:
    """A made-up reading for the key press tests. The player stands still on the ground by default.
    Keyword arguments override individual fields."""

    def __init__(self, **more):
        self.tick, self.screen, self.row, self.scores, self.actions = 0, None, None, 0, 0
        self.across, self.up, self.grenade_kind, self.zoom = 90.0, 0.0, 0, -1
        self.place, self.speed, self.light = (0.0, 0.0, 0.0), 0.0, False
        # right and left are the places in weapons of what the hands hold, -1 for an empty hand. rounds has for each
        # weapon (reserve rounds, loaded rounds, share of a charge spent).
        self.right, self.left, self.weapons = 0, -1, (7, 8, -1, -1)
        self.grenades, self.rounds, self.target = (2, 2), [(60, 30, 0), (90, 12, 0), None, None], -1
        self.offer, self.seat, self.rides, self.sits, self.ride_place = 0, 0, -1, -1, None
        self.gun_works, self.watched, self.roof, self.switched = False, -1, -1.0, b"off"
        self.__dict__.update(more)

    loaded = body.Reading.loaded


BOTH = dict(left=1)                     # a weapon in the left hand too
CHARGED = dict(BOTH, rounds=[None, (0, 0, 0.1)])
FREE = dict(offer=body.FREE_SEAT, target=5)
ON_ITS_BACK = dict(offer=body.TURN_OVER, target=5, watched=5, roof=-0.9)
OTHER_OFFER = 1
# Each row gives a name, a rule and the readings before, during and after a successful press.
# A rule returns None for success or a message explaining the failure.
# The last tuple gives alternative final readings the rule must reject with a default reading during the press.
RULES = (
    ("W", rules.goes(1, 0), {}, {}, dict(place=(0, 1, 0)), ({}, dict(place=(0, -1, 0)), dict(place=(1, .2, 0)))),
    ("A", rules.goes(0, 1), {}, {}, dict(place=(-1, 0, 0)), (dict(place=(1, 0, 0)),)),
    ("the mouse to the left", rules.looks(1, 0), dict(across=179.0), {}, dict(across=-175.0),
     (dict(across=170.0), dict(across=179.0))),
    ("the mouse down", rules.looks(0, -1), {}, {}, dict(up=-4.0), (dict(up=4.0), {})),
    ("crouch", rules.acts(body.CROUCH, "crouch"), {}, dict(actions=body.CROUCH), {}, ()),
    ("jump", rules.jumps, {}, dict(actions=body.JUMP, place=(0, 0, 1.0)), {}, ()),
    ("fire", rules.loads("right", False), {}, {}, dict(rounds=[(60, 27, 0), (90, 12, 0)]), ({}, dict(right=-1))),
    ("load", rules.loads("right", True), dict(rounds=[(60, 27, 0)]), {}, dict(rounds=[(57, 30, 0)]), (dict(rounds=[(60, 27, 0)]),)),
    ("fire the left hand's", rules.loads("left", False), BOTH, {}, dict(BOTH, rounds=[(60, 30, 0), (90, 9, 0)]), (BOTH, {})),
    ("fire one with a charge", rules.loads("left", False), CHARGED, {}, dict(BOTH, rounds=[None, (0, 0, 0.3)]), (CHARGED,)),
    ("the other weapon", rules.changes, {}, {}, dict(right=1), ({}, dict(right=-1))),
    ("zoom", rules.zooms, {}, {}, dict(zoom=0), ({},)),
    ("the other kind", rules.other_kind, {}, {}, dict(grenade_kind=1), ({}, dict(grenade_kind=-1))),
    ("throw", rules.throws, {}, {}, dict(grenades=(1, 2)), ({}, dict(grenades=(2, 1)))),
    ("the light", rules.lights, {}, {}, dict(light=True), ({},)),
    ("the scores", rules.scores, {}, dict(scores=8), {}, (dict(scores=8),)),
    ("pause", rules.opens(*presses.PAUSED), {}, {}, dict(screen=screens.PAUSE), ({}, dict(screen=screens.CHOICE))),
    ("back", rules.shuts, dict(screen=screens.PAUSE), {}, {}, (dict(screen=screens.PAUSE),)),
    ("down", rules.row(1), dict(row=0), {}, dict(row=1), (dict(row=0), {})),
    ("up, round the list's end", rules.row(-1), dict(row=0), {}, dict(row=4), (dict(row=1),)),
    ("a second weapon", rules.takes_left, {}, {}, BOTH, ({},)),
    ("the second put down", rules.puts_down, BOTH, {}, {}, (BOTH,)),
    ("the weapon on the ground", rules.swaps, dict(target=9), {}, dict(weapons=(9, 8, -1, -1)),
     ({}, dict(right=1, weapons=(8, 7, -1, -1)), dict(weapons=(7, 9, -1, -1)), dict(right=-1, weapons=(7, 8, -1, 9)))),
    ("into a vehicle", rules.gets_in, FREE, {}, dict(rides=5, sits=0), ({}, dict(rides=6, sits=0))),
    ("the seat beside the driver", rules.gets_in, dict(FREE, seat=1), {}, dict(rides=5, sits=1), (dict(rides=5, sits=0),)),
    ("a vehicle's gun", rules.shoots, dict(rides=6), dict(gun_works=True), dict(rides=6), ()),
    ("a vehicle on its back", rules.sets_upright, ON_ITS_BACK, {}, dict(roof=1.0), (dict(roof=-0.9), dict(roof=0.3))),
    ("a switch", rules.switches, dict(offer=body.USE, target=5, watched=5, switched=b"off"), dict(switched=b"off"), dict(switched=b"on"),
     (dict(switched=b"off"),)),
    ("a way in it", rules.drives, dict(rides=5, ride_place=(1, 1, 0)), {}, dict(rides=5, ride_place=(1, 3, 0)),
     (dict(rides=5, ride_place=(1, 1.1, 0)), {})),
    ("out of it", rules.gets_out, dict(rides=5), {}, {}, (dict(rides=5),)))
# These cases must fail if the reading during the press shows no effect.
MEANWHILE = ("crouch", "jump", "the scores", "a vehicle's gun")


def every_key():
    """Check coverage of the default map and the custom bindings used in play."""
    pressed, mapped = presses.pressed(), keys.default_map()
    bad = check(pressed == mapped, "every key and button of the default map is pressed in a game", sorted(pressed ^ mapped))

    # Enter is used in menus. The binding for g deliberately misspells lefttrigger.
    own = set(re.findall(r":\s*(\w+)", presses.OWN_FILE.decode("utf-8-sig"))) - {"enter", "g"}
    return bad + check(own <= {inputs for inputs, _, _ in presses.OWN}, "every key of the player's own file is pressed in a game",
                       sorted(own))


def key_rules():
    bad = 0
    for name, rule, before, seen, after, others in RULES:
        wrong = rule(Read(**before), [Read(**seen)], Read(**after))
        accepted_bad_readings = [other for other in others if not rule(Read(**before), [Read()], Read(**other))]
        accepted_missing_effect = name in MEANWHILE and not rule(Read(**before), [Read()], Read(**after))
        bad += check(not wrong and not accepted_bad_readings and not accepted_missing_effect,
                     "a key's rule: %s" % name, (wrong, accepted_bad_readings, accepted_missing_effect))
    full = Read(speed=0.1)
    return bad + check(not rules.slower(full, [Read(speed=.05)], full, .1) and rules.slower(full, [Read(speed=.1)], full, .1) and
                       rules.slower(full, [Read()], full, .1), "a key's rule: slower than at full speed")


def reject_unrelated_effects():
    """Reject effects that precede the press or require a target the player cannot reach."""
    seated, taken, stands = Read(rides=5, sits=0), Read(weapons=(9, 8, -1, -1)), Read()
    bad = check(all(rules.gets_in(Read(**dict(FREE, **before)), [], seated) for before in (dict(offer=OTHER_OFFER), dict(rides=5)))
                and rules.gets_out(stands, [], stands),
                "a key's rule: no seat in reach, or one that was sat in before, is no work of the press")
    out_of_reach = ((rules.sets_upright, body.FREE_SEAT, 5), (rules.sets_upright, body.TURN_OVER, 6),
                    (rules.switches, OTHER_OFFER, 5), (rules.switches, body.USE, 6))
    worked = Read(roof=1.0, switched=b"on")
    bad += check(rules.shoots(Read(rides=6, gun_works=True), [Read(gun_works=True)], stands) and
                 all(rule(Read(offer=offer, target=target, watched=5), [], worked) for rule, offer, target in out_of_reach),
                 "a key's rule: a gun at work before the press, or a vehicle or a switch out of reach, is no work of the press")
    return bad + check(rules.swaps(stands, [], taken) and rules.swaps(Read(target=9, weapons=(9, 8, -1, -1)), [], taken),
                       "a key's rule: no weapon in reach, or one that was taken before the press, is no work of the press")


def made(folder):
    """Check button-to-key translation and when the window's log confirms a command.
    A press needs the key-up entry. A wheel command needs only the matching line number."""
    source = (ROOT / "port" / "window" / "window_script.c").read_text()
    form = re.search(r'"port window: (key script: %\.2f s \(line %d, read %lu\): %s%s%s)\\n"', source).group(1).replace("%lu", "%d")

    def said(*words):
        return ["port window: " + form % words]
    run, lines, seen = MadeUpRun(folder), [], []
    player = AtTheKeyboard(Opening(), run)
    run.lines = lambda: lines
    player.say("+0 press a-button 0.3", "+1 tap w")
    told = (run.folder / "keys.txt").read_text()
    player.lines_said = 7
    for lines in ([], said(1.0, 6, 9, "w", " up", ""),
                  said(1.0, 7, 9, "w", " down", ""), said(1.5, 7, 10, "w", " up", "")):
        seen.append((player.made("+0 press w 0.5"), player.made("+0 wheel up")))
    return check(told == "+0 press enter 0.3\n+1 tap w\n" and
                 seen == [(False, False), (False, False), (False, True), (True, True)],
                 "keys.py's player: a gamepad's button by its key, and a press that is made", (told, seen))


def by_the_pad(folder):
    """Check that a button counts as read even when the game sees it on another port.
    This lets pads.py delay the release so a slow frame does not lose the press."""
    game, run, asked = Opening(), MadeUpRun(folder), []
    game.held = lambda port, button: port == 2
    run.pads = SimpleNamespace(was_read=None, do=lambda *lines: asked.append((lines, run.pads.was_read(1, "a-button"))))
    next(AtTheKeyboard(game, run).watched((), presses.BY_PAD[0][1]))
    return check(asked == [(tuple(presses.BY_PAD[0][1]), True)], "keys.py's player: a gamepad's press waits for the game's read", asked)


def watched_at_once(folder):
    """What the key does in the first second and a half after it is up again is seen too, as the top of a jump is."""
    player = AtTheKeyboard(Opening(), MadeUpRun(folder))
    player.now, player.say, player.made = 0, mock.Mock(), lambda line: True
    top, seen = 0.7, None               # the jump's height, and the readings once the watching is over
    with mock.patch("person.keyboard.Reading", lambda game: Read(there=True, place=(0, 0, top if 0.5 < player.now < 1 else 0))):
        steps = player.watched(["+0 press space 0.4"], ())
        while seen is None:
            try:
                next(steps)
                player.now, player.game.tick = player.now + 0.1, player.game.tick + 3
            except StopIteration as end:
                seen = end.value
    return check(max(reading.place[2] for reading in seen) == top, "keys.py's player: a jump's top right after the key is up",
                 len(seen))


def key_presses(folder):
    return every_key() + key_rules() + reject_unrelated_effects() + made(folder) + by_the_pad(folder) + watched_at_once(folder)
