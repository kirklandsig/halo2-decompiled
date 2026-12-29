"""Test how the player uses a way file's deck lines to fight aboard a ship.

Start with deck_fight for a full run. Start with level_on_board for tests of individual rules.
A slope connects the upper deck to the lower deck, where the trigger volume is.
The only crew member starts below, out of sight from the upper deck.

LINES and ROOF hold the deck lines. The first comment of player/deck.py explains their words.
"face" is the place the unit looks at while it waits."""

import struct

from winplay import carriers, geometry, image, level_report, memory
from winplay.player import deck, level, volume
from winplay.player.common import VOLUME_NONE
from winplay.tests.support import check
from winplay.tests.test_goals import way_text
from winplay.tests.worlds import EYE_ABOVE_CENTRE, last_rows, level_report_text
from winplay.tests.level_worlds import with_planner
from winplay.tests.fight_worlds import FightWatcher, FightWorld, fire_world_run

# where the tables, the object and its definition lie in the stand-in's memory
NAMES_POINTER, TAGS_POINTER, SCENARIO_POINTER = 0x800000, 0x800004, 0x800008
NAMES, TAGS, SCENARIO, VOLUMES, MODEL, NODES, SHIP, DEFINITION = (0x900000 + 0x10000 * k for k in range(8))
SHIP_NAME_INDEX, SHIP_INDEX = 102, 7
SHIP_MATRIX_OFFSET, SHIP_NODE_NAME = 0x200, 0x1234
# The object's frame: scale, forward, left, up and position. Its front is toward the start, its middle 10 from it.
# In this frame a unit's centre is at height 3.31 on the upper deck and at 1.55 on the lower deck.
# 3.31 here is 1.0 in the world, the height of the unit's centre at the start.
MATRIX = (1.0, 0.0, -1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 10.0, -2.31)
UPRIGHT = (1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0)


class DeckWatcher(FightWatcher):
    """FightWatcher with the object, its box and the tables it is read by."""
    base = image.IMAGE_BASE

    def __init__(self, world):
        FightWatcher.__init__(self, world)
        self.addresses = {memory.NAMED_OBJECTS: NAMES_POINTER, "g_tag_instances": TAGS_POINTER, "g_scenario": SCENARIO_POINTER}

    def object_address(self, handle):
        return SHIP if handle & 0xffff == SHIP_INDEX else FightWatcher.object_address(self, handle)

    def read_at(self, address, size):
        if address < NAMES_POINTER:
            return FightWatcher.read_at(self, address, size)
        known = {NAMES_POINTER: ("<I", NAMES), TAGS_POINTER: ("<I", TAGS), SCENARIO_POINTER: ("<I", SCENARIO),
                 SCENARIO + carriers.VOLUMES: ("<I", VOLUMES),
                 VOLUMES + carriers.VOLUME_SIZE * 9 + carriers.VOLUME_NODE: ("<i", SHIP_NODE_NAME),
                 NAMES + 4 * SHIP_NAME_INDEX: ("<i", 0x120000 | SHIP_INDEX), SHIP: ("<I", 0xe1230005),
                 SHIP + carriers.CARRIER_MATRICES: ("<h", SHIP_MATRIX_OFFSET),
                 SHIP + SHIP_MATRIX_OFFSET: ("<13f",) + MATRIX,
                 TAGS + memory.TAG_ENTRY_SIZE * 5 + memory.TAG_DEFINITION: ("<I", DEFINITION),
                 DEFINITION + carriers.CARRIER_MODEL: ("<i", 0x770006),
                 TAGS + memory.TAG_ENTRY_SIZE * 6 + memory.TAG_DEFINITION: ("<I", MODEL),
                 MODEL + carriers.NODE_COUNT: ("<i", 1), MODEL + carriers.NODES: ("<I", NODES),
                 NODES: ("<i", SHIP_NODE_NAME)}
        raw = struct.pack(*known[address]) if address in known else None
        return raw if raw is not None and len(raw) == size else None


@check
def carried_volume_table():
    """The carrier and the volume watches must use the same scenario table and record stride."""
    for index in (0, 1, 9):
        spec = volume.volume_specs(index)["volume object"]
        parsed, bad = memory.watch_specs([spec])
        assert not bad and parsed[0][2] == [("->", carriers.VOLUMES), ("->", index * carriers.VOLUME_SIZE + 4)]


@check
def carried_box_axes():
    """A scaled node moves the box and turns its axes without changing their lengths."""
    class ScaledDeck(DeckWatcher):
        def read_at(self, address, size):
            if address == SHIP + SHIP_MATRIX_OFFSET:
                return struct.pack("<13f", 2, *MATRIX[1:10], 0, 10, -2)
            return super().read_at(address, size)

    box = {"volume object": SHIP_NAME_INDEX, "volume position": [1, 2, 3], "volume forward": [1, 0, 0], "volume up": [0, 0, 1]}
    placed = carriers.carried_box(ScaledDeck(None), 9, box)
    assert placed["volume position"] == [4, 8, 4] and box["volume position"] == [1, 2, 3]
    assert placed["volume forward"] == [0, -1, 0] and placed["volume up"] == [0, 0, 1]
    assert geometry.turn([1, 0, 0], [-1, 0, 0]) == (0, -180)
    assert geometry.turn([-1, 1, 0], [-1, -1, 0]) == (0, 90)


class DeckWorld(FightWorld):
    """FightWorld on board. The one of the crew stands on the lower floor beside the slope's foot; a trigger pulled near the slope's head
    brings it up, 3 s later, to stand in the slope's head."""
    called, min_deck_x = None, 9.0
    hurt, below = None, None

    def frame(self, point=None):
        return geometry.to_node(MATRIX, point or self.unit())

    def play(self, now, steps):
        x, y, z = self.frame()
        if self.called is None and -1.2 <= x <= 0.6 and z > 3.0 and any(
                s[1] == "press" and s[2][0].endswith("trigger") for s in steps):
            self.called = self.t
        return FightWorld.play(self, now, steps)

    def read(self):
        FightWorld.read(self)
        x, y, _ = self.frame()
        if self.t > self.scene_end and -6.0 <= x <= 7.0:
            floor = 3.31 if abs(y) > 0.7 or x > -0.6 else max(1.55, 3.31 - (-0.6 - x) * 0.52)
            self.eye[2] = geometry.from_node(MATRIX, [x, y, floor])[2] + EYE_ABOVE_CENTRE
            self.min_deck_x = min(self.min_deck_x, x)
        up = self.called is not None and self.t - self.called >= 3.0
        self.foe = geometry.from_node(MATRIX, [0.0, 0.0, 3.31] if up else [-5.2, 1.6, 1.55])
        if self.hurt is not None and 3.6 <= self.frame()[0] <= 4.4 and self.t >= self.hurt:
            self.shield, self.hurt, self.quiet = 0.2, None, 0.0
        if self.below == "slope" and self.t > self.scene_end and x <= -1.6:
            self.shield, self.below, self.quiet = 0.2, self.t, 0.0

    def inside_box(self, k):
        if k != 9:
            return FightWorld.inside_box(self, k)
        x, y, z = self.frame()
        return -4.91 <= x <= -2.93 and abs(y) <= 1.7 and 1.18 <= z <= 3.02


class Eyes:
    """Report a clear line of sight only between points on the same deck.
    Points above height 3 in the ship's frame are on the upper deck. All others are on the lower deck.
    Every route request returns no route."""
    problem = None

    def __init__(self):
        self.answers, self.named = {}, 0

    def ask(self, request):
        n = len(self.answers) + 1
        if "eye" in request:
            self.named += 1 if request.get("on") == [SHIP, TAGS] else 0
            high = lambda q: geometry.to_node(MATRIX, q)[2] > 3.0
            self.answers[n] = {"id": n, "sees": [high(request["eye"]) == high(q) for q in request["at"]]}
        else:
            self.answers[n] = {"id": n, "way": None, "whole": False, "why": "no way", "seconds": 0.1}
        return n

    def answer(self, number):
        return self.answers.get(number)

    take = answer


LINES = "level 30\ngoals 9 12\ndeck 9  -6 -2.9 0.95  7 2.9 5.65\ndeck 9 post  0.8 1.6 3.31  3.4 1.5 3.31\n" \
    "deck 9 post 3.7 0.6 3.31  4 0 3.31\ndeck 9 down  4 0 3.31  2 0 3.31  -0.6 0 3.31  -2.6 0 2.39  -3.3 0 1.9  -4 0 1.55\n" \
    "deck 9 call  4 0 3.31  2 0 3.31  -0.5 0 3.31\ndeck 9 foot  -4.3 0 1.3\ndeck 9 face  -1.2 0 3.55\n"
ROOF = "deck 9 roof  3.4 1.5 3.31  0.8 1.6 3.31  -0.5 1.6 3.31\n"
BOXES = {9: ((0.0, 0.0, 0.0), 0.0, (1.98, 3.41, 1.84), SHIP_NAME_INDEX),
         12: ((-6.0, -6.0, 0.8), 30.0, (1.2, 0.8, 2.0), VOLUME_NONE)}


def read_lines(text):
    """Parse the deck lines and disable rereading once the temporary file is gone."""
    return dict(way_text(text, "way.txt"), path=None)


def go(ways, limit, hurt=None, below=None):
    """A run on board: (the world, the level answer, the planner). HURT: when the unit is hurt at its post; BELOW: "slope" for
    one that is hurt on the slope."""
    eyes = Eyes()

    class World(DeckWorld):
        def __init__(self, *a, **k):
            DeckWorld.__init__(self, *a, **k)
            self.hurt, self.below = hurt, below
            self.boxes[9] = ([-4.91, -1.74, 1.18], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [1.98, 3.41, 1.84], SHIP_NAME_INDEX)
    w, lv = with_planner(eyes, lambda: fire_world_run(
        watcher=DeckWatcher, kind=World, foe_until=1e9, fight=True, foe=(0.0, 3.0, 1.0),
        boxes=BOXES, ways=ways, shield=0.02, foe_shield=0.2, limit=limit))
    return w, lv, eyes


@check
def deck_lines():
    """The deck lines are read, and one with an unknown word or a number too few is refused."""
    ways = read_lines(LINES + ROOF)
    assert ways["file"] == "way.txt" and ways["path"] is None
    assert set(ways["decks"][9]) == {"box", "post", "down", "call", "foot", "face", "roof"}
    for bad in ("deck 9 aft 1 2 3\n", "deck 9 post 1 2 3\n", "deck 9 1 2 3 4 5\n"):
        try:
            read_lines("level 30\n" + bad)
        except ValueError:
            continue
        raise AssertionError("taken: " + bad)


@check
def deck_fight():
    """Check the player's route and fight from boarding the ship to leaving it.
    The player goes to the post first and holds fire while the crew member is out of sight below.
    A shot down the slope draws the crew member up into view. The player kills the crew member,
    goes down until the wait for the volume passes, then comes back up and continues the walk."""
    w, lv, eyes = go(read_lines(LINES), 480.0)
    rows, d = [r["what"] for r in lv.rows], lv.summary()["on board"]
    assert [p[0] for p in w.passed] == [9, 12] and w.foe_gone is not None and w.called is not None and eyes.named > 20, (
        w.passed, w.foe_gone, w.called, d, rows[-25:])
    order = [next((k for k, q in enumerate(rows) if t in q), -1) for t in (
        "on board of object 7", "the call down the slope", "a fight begins", "down to volume 9", "the walk's turn")]
    assert -1 not in order and order == sorted(order) and d[0]["posts"] >= 3 and d[0]["calls"] == d[0]["throws"] == 1 and \
        d[0]["downs"] == 1 and w.deaths == 0 and -3.9 < w.min_deck_x < -2.93, (order, d, w.min_deck_x, rows)
    first = [r["run second"] for r in lv.rows if "a burst" in r["what"] or "the view kept on" in r["what"]]
    assert first and min(first) > w.called and not lv.retreats, (first[:3], w.called)
    text = level_report_text(lv.summary(), lv.rows)
    assert "On board of an object" in text, text
    record = dict(d[0], posts=1, calls=2, throws=3, downs=4, ups=5, roofs=6, hides=7, to=None, **{"passed over": 8})
    line = level_report.errands_text(dict(lv.summary(), **{"on board": [record]}))[0]
    assert line.endswith("1 times at the post, 2 calls down the slope (3 grenades or shots), 4 times down, "
                         "5 up again hurt, 6 to the roof, 7 behind the wall, 8 places passed over; still there at the end.")
    return "at the post, called up after %.0f s, gone at %.0f; down and up again; on to 12 at %.0f s" % (
        w.called - d[0]["run second"], w.foe_gone, w.passed[1][1])


@check
def deck_no_lines():
    """Without the lines the unit goes straight down to the one below."""
    w, lv, _ = go(dict(read_lines(LINES), decks={}), 120.0)
    assert w.called is None and w.min_deck_x < -2.0 and not lv.summary()["on board"], (w.called, w.min_deck_x)


@check
def deck_hurt_above():
    """Hurt on the upper floor it goes to the roof until it is whole."""
    w, lv, _ = go(read_lines(LINES + ROOF), 220.0, hurt=55.0)
    d = lv.summary()["on board"]
    assert w.hurt is None and d[0]["roofs"] == 1 and d[0]["posts"] >= 2 and w.deaths == 0, (w.hurt, d)


@check
def deck_hurt_on_slope():
    """Hurt on the slope it goes up again to the post, and down once more when it is whole."""
    w, lv, _ = go(read_lines(LINES), 480.0, below="slope")
    d = lv.summary()["on board"]
    assert isinstance(w.below, float) and d[0]["ups"] == 1 and [q[0] for q in w.passed] == [9, 12] and w.deaths == 0, (
        w.below, d, w.passed, last_rows(lv, 25))


def level_on_board():
    """The level answer of a run that has come on board, for the rules one by one."""
    _, lv, _ = go(read_lines(LINES), 60.0)
    return lv


@check
def deck_sight_and_throws():
    """Check how fighting on board changes sight, weapon choice and grenade use.
    The unit needs confirmation that it can see an enemy unless the enemy is within arm's reach.
    It identifies weapons whose shots burst by how few rounds they hold.
    It avoids throwing a grenade at a nearby enemy."""
    lv = level_on_board()
    lv.deck, lv.sight, lv.last_second = {"released": False}, {}, 10.0
    assert not lv.in_sight({"index": 5, "distance": 3.0, "height": 0.0}) and lv.in_sight({"index": 5, "distance": 1.0, "height": 0.0})
    lv.deck = None
    assert lv.in_sight({"index": 5, "distance": 3.0, "height": 0.0})
    # Check which weapons the player identifies as firing shots that burst.
    # On board the player switches away from such a weapon if the other has ammunition and its shots do not burst.
    lv.with_rounds, lv.most_loaded = {1, 2}, {1: 8, 2: 36}
    assert lv.bursting({"index": 1}) and not lv.bursting({"index": 2}) and not lv.bursting({"index": 3})
    lv.grenades, lv.threw_at, foe = 2, None, {"index": 5, "distance": 3.5, "shield": 1.0, "at": [0.0, 0.0, 0.0]}
    got = []
    for deck_places in (None, {}):
        lv.deck, lv.others = deck_places, []
        got.append(lv.may_throw(foe, [foe], {}, 10.0, False))
    assert got == [True, False], got


@check
def deck_step_down():
    """Check the push toward a place 0.5 ahead when earlier pushes gained nothing.
    For a place under an edge the push is long enough to step off it, with no jump however often it was tried.
    For a place on the unit's own floor the push is short, with a jump after three that gained nothing."""
    lv = level_on_board()
    pushed = []
    lv._push = lambda *a, **k: pushed.append((len(a[6]), k["reads"]))
    lv.carrier = {"matrix": UPRIGHT, "lines": {}}
    for low in (True, False):
        at = [2.8, 0.0, 5.24 if low else 3.31]
        lv.deck = {"walk": {"name": "post", "places": [[3.3, 0.0, 3.31]], "at": 0, "held": 4, "best": 0.5}, "note": {}}
        assert lv.deck_walk(None, None, 0.0, 10.0, {"unit centre": at, "direction": [1.0, 0.0, 0.0]}, "post", at)
    assert pushed[0][0] == 2 and pushed[0][1] >= deck.DECK_DOWN > pushed[1][1] and pushed[1][0] == 3, pushed


def stubbed():
    """level_on_board() at the ship's own frame, whose walks and errands are only written down: (the answer, the list)."""
    lv, said = level_on_board(), []
    lv.centre = None                            # (no volume is gone for)
    lv.carrier = {"matrix": UPRIGHT, "volume": 9, "by": SHIP_INDEX, "lines": {
        "box": [-9.0] * 3 + [9.0] * 3, "post": [[2.0, 0.0, 3.31], [4.0, 0.0, 3.31]]}}
    lv.crew, lv.in_hand, lv.fight_step, lv.load_step = lambda: [], lambda: None, lambda *a: False, lambda *a: False

    def record_errand(name):
        """Record the selected errand and tell the player it has started."""
        said.append(name)
        return True

    lv.arm_step = lambda *args: record_errand("weapon")
    lv.deck_walk = lambda view, pad, now, second, r, name, at: record_errand(name)
    return lv, said


def aboard(lv, phase):
    """On board for ten seconds, with a fight in the second one."""
    lv.begin_deck(0.0, {"unit centre": [1.0, 0.0, 3.31]}, [1.0, 0.0, 3.31])
    lv.deck.update({"phase": phase, "on at": 9.9, "post at": 5.0, "fought": 2.0})


def step_on_deck(lv, x):
    """One step of the deck's rules at ten seconds, for a unit at X that faces along the upper deck. True: they have seen to
    this step, or the unit is just coming to rest. False: the play goes on as anywhere else."""
    reading = {"unit centre": [x, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}
    return lv.deck_step(None, None, 0.0, 10.0, reading, None)


@check
def deck_errands():
    """Check when the unit fetches a weapon instead of returning to its post.
    It returns to the post when it gives up on the weapon or takes a hit.
    After a checkpoint restore, the last position can still be from before the restore.
    The deck rules issue no movement commands and stay inactive until DECK_STALE seconds pass."""
    lv, said = stubbed()
    for arm, hit in ((None, None), ({"index": 12}, None), ({"index": 12}, 9.5)):
        aboard(lv, "post")
        lv.arm, lv.hit_at, lv.last_second = arm, hit, 10.0
        assert step_on_deck(lv, 1.0)
    assert said == ["post", "weapon", "post"], said
    lv.deck, lv.deck_height, told = None, (8.0, 3.31), len(said)
    for back, on in ((10.0 - 0.5 * deck.DECK_STALE, False), (10.0 - 2.0 * deck.DECK_STALE, True)):
        lv.back_at, lv.deck_height = back, (8.0, 3.31)
        assert step_on_deck(lv, 1.0) == on and (lv.deck is not None) == on, (back, on, lv.deck)
    assert len(said) == told + 1, said


@check
def deck_hide():
    """Hurt it goes up to the roof, but behind the wall when that way leads past one of the crew and the wall is near."""
    lv, said = stubbed()
    lv.carrier["lines"].update(roof=[[2.0, 1.5, 3.31], [-4.0, 1.4, 3.91]], hide=[[3.6, 0.8, 3.31], [2.5, 0.7, 3.31]],
                               down=[[4.0, 0.0, 3.31], [-0.6, 0.0, 3.31], [-4.0, 0.0, 1.55]])
    lv.arm, lv.fight, lv.vital, got = None, None, dict(lv.vital, shield=0.2, **{"max shield": 70.0}), []
    for x, foe in ((4.0, [-1.3, -0.6, 3.4]), (4.0, [-1.3, -0.6, 1.6]), (4.0, [-1.3, -1.8, 3.4]), (0.0, [-1.3, -0.6, 3.4])):
        lv.crew, lv.hit_at = (lambda: [foe]), 9.5
        aboard(lv, "watch")
        step_on_deck(lv, x)
        got.append((lv.deck["phase"], said[-1], lv.deck["note"]["hides"]))
    assert got == [("hide", "hide", 1), ("roof", "roof", 0), ("roof", "roof", 0), ("roof", "roof", 0)], got


@check
def deck_joined():
    """A line is joined where the unit can come up to it: not at a place far over it, nor past one with a wall between."""
    lv, _ = stubbed()
    aboard(lv, "watch")
    del lv.deck_walk                            # (the answer's own again)
    lv.carrier["lines"].update(roof=[[3.4, 1.5, 3.31], [0.8, 1.6, 3.31], [-3.8, 1.4, 3.91], [-3.6, 0.0, 4.07], [-2.4, 0.0, 4.65]])
    lv._push, got = lambda *a, **k: None, []
    for at in ([-1.3, 0.0, 3.3], [-1.7, 1.3, 3.5], [3.5, 1.0, 3.31], [-3.0, 0.1, 4.4]):
        lv.deck.update(walk=None, side=1)
        assert level.LevelAnswer.deck_walk(lv, None, None, 0.0, 10.0, {"unit centre": at, "direction": [1.0, 0.0, 0.0]}, "roof", at)
        got.append(lv.deck["walk"]["at"] + 1)
    assert got == [2, 3, 1, 5], got
