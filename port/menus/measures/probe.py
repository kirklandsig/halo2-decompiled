"""The measurements of a run: which one a step's comment asks for, and what it reads of the game and waits for."""
import collections
import re
import struct

from measures.campaign import CAMPAIGN_STEPS
from measures.gamepad import profile_measurement
from measures.games_seen import GamesSeen
from measures.layout import (
    CONTROL, CONTROL_ANGLES, CONTROL_FIRST, CONTROL_LEVELS, CONTROL_SIZE, CONTROL_UNIT, GAMEPAD_PREFERENCES,
    MAPPED, MAPPED_SIZE)
from measures.profile import ACTION_COUNT, angle_between
from measures.steps import DEEDS, LOOKS, step_measurement
from measures.variant_steps import variant_measurement
from runner.facts import TAGS, TAG_DATA, TAG_SIZE
from runner.gamepads import PADS
from runner.memory import read_block, read_word
from runner.session import PLAYER_SLOTS, SLOT_FLAGS, SLOT_SESSION_USER, SLOT_SIGNED_IN, SLOT_SIZE

# the campaign's words: "opens" takes a number of levels and "plays" a difficulty, the others stand alone
CAMPAIGN_NUMBERS = {"opens": r" \d+", "plays": " [0-3]"}
# what a step's comment can ask for: {probe NAME}, a player's gamepad and profile, or one of the others by its words
PROBE_RE = re.compile(r"\{(?:probe ([a-z0-9-]+)|(%s))\}" % "|".join((
    r"variant (?:begins|kept|plays|places|puts) [a-z0-9-]+(?: [0-9a-f]+-[0-9a-f]+)*",
    r"game (?:%s) [a-z0-9-]+" % "|".join(LOOKS), r"game (?:%s) \d+" % "|".join(DEEDS),
    r"campaign (?:%s)" % "|".join(word + CAMPAIGN_NUMBERS.get(word, "") for word in CAMPAIGN_STEPS),
    r"page [1-6]", r"session \d+(?: host| guest)?", r"film (?:comes|(?:ends|stays) [a-z0-9-]+)", r"program stops")))
# those that are read with no level running, too
TICKLESS = ("variant ", "page ", "game ends", "game places", "game near over", "session ", "film ")
ControlState = collections.namedtuple("ControlState", "unit yaw pitch ahead side can_level")
STILL_VIEW, STILL_WALK = 0.5, 0.05                      # degrees between two looks, and a part of the stick's way


def probe_name(note):
    """Return the measurement name, "program stops", or None if the comment requests neither.
    The step driver handles "program stops" without starting a measurement."""
    m = PROBE_RE.search(note or "")
    return m.group(1) or m.group(2) if m else None


class Probe:
    """Run one measurement at a time for the step driver.
    For a measurement the driver calls done(NAME, PAD). It starts the measurement if idle and returns True
    only when NAME has finished. While the probe is active, the runner calls look() to test the wait and
    advance the measurement. leave(NAME) clears completion or abandons an unfinished measurement of that
    name, so a later step can run it again.

    A measurement is a generator. Each value it yields is a wait: a function without arguments that returns a true value
    once the measurement can go on. ticks, seconds, until and until_seconds make such waits.

    ADD adds one line to the end of the script the game follows, ADDRESS gives a global's place by its name, SESSION the
    session's in the memory given, and PUT writes bytes at an address. PAGE gives the results' page on top. MEMBERS gives
    the machine and player counts and whether this copy hosts and leads the session (runner.session.read_members).
    FRONT gives the screen on top and its row in focus, and CLOCK the level's tick at the moment it is asked.
    SHARED is what the copies of one game tell each other."""

    def __init__(self, add, address, session, pad=0, put=None, page=None, members=None, shared=None, front=None,
                 clock=None):
        self.front, self.clock = front, clock or (lambda: self.tick)
        self.add, self.address, self.session, self.pad, self.put = add, address, session, pad, put
        self.members, self.shared = members, {} if shared is None else shared
        self.page, self.seen, self.kept = page, GamesSeen(address, clock), {}
        self.name = self.steps = self.wait = None
        self.addresses, self.results, self.finished = {}, [], set()
        self.mem = self.tick = None
        self.now = 0.0
        self.others = None      # while a measurement plays: {another player's gamepad: its control as last read}
        self.stirred, self.watched_pads = set(), set()    # What the other players did and which pads we watched.

    @property
    def active(self):
        return self.steps is not None

    def done(self, name, pad=0):
        if name in self.finished:
            return True
        if self.steps is None:
            self.name, self.wait, self.pad = name, None, pad
            if name.startswith("variant "):
                self.steps = variant_measurement(self)
            elif " " in name:
                self.steps = step_measurement(self, name)
            else:
                self.steps = profile_measurement(self)
        return False

    def leave(self, name):
        """Forget that NAME has finished, so that a later step that asks for the same is measured anew. Give the
        measurement up if it is not over by now. The driver calls this before sending any command for the step."""
        self.finished.discard(name)
        if self.steps is not None and self.name == name:
            self.steps = self.wait = self.others = None

    def look(self, mem, tick, now):
        """One look: goes on with the measurement when what it waits for came."""
        self.mem, self.tick, self.now = mem, tick, now
        if self.others is not None:
            self.watch_others()
        if self.steps is None or (tick is None and not self.name.startswith(TICKLESS)) or (
                self.wait is not None and not self.wait()):
            return      # (between two levels there is no tick, but TICKLESS measurements can go on)
        try:
            self.wait = next(self.steps)
        except StopIteration:
            self.finished.add(self.name)
            self.steps = self.wait = None

    def said(self, verdicts, **more):
        """Records a measurement's verdicts, [(what, what was asked, what the game showed, whether that is right)]."""
        self.results.append(dict(more, name=self.name, tick=self.tick, pad=self.pad + 1,
                                 said=[list(v) for v in verdicts]))

    def at(self, name):
        if name not in self.addresses:
            self.addresses[name] = self.address(name)
        return self.addresses[name]

    def control_record(self, pad=None):
        """Read the control entry for the user signed in on PAD, or None if unavailable."""
        pad = self.pad if pad is None else pad
        slots = self.at(PLAYER_SLOTS)
        if not slots or not 0 <= pad < PADS:
            return None
        slot = read_block(self.mem, slots + pad * SLOT_SIZE, SLOT_SESSION_USER + 4)
        if not slot or not slot[SLOT_FLAGS] & SLOT_SIGNED_IN:
            return None
        user, = struct.unpack_from("<i", slot, SLOT_SESSION_USER)
        if not 0 <= user < PADS:
            return None
        base = read_word(self.mem, self.at(CONTROL))
        return read_block(self.mem, base and base + CONTROL_FIRST + user * CONTROL_SIZE, CONTROL_SIZE)

    def control(self, pad=None):
        """Return the controls of the user signed in on the measured gamepad or on PAD.
        The result is (unit, yaw, pitch, forward movement, sideways movement, whether the view
        can level itself). Yaw and pitch are in radians. Return None without a user or if the read fails."""
        raw = self.control_record(pad)
        if raw is None:
            return None
        unit, = struct.unpack_from("<i", raw, CONTROL_UNIT)
        yaw, pitch, ahead, side = struct.unpack_from("<ffff", raw, CONTROL_ANGLES)
        return ControlState(unit, yaw, pitch, ahead, side, bool(raw[CONTROL_LEVELS]))

    def mapped(self, pad=None):
        return read_block(self.mem,
                          self.at(GAMEPAD_PREFERENCES) + MAPPED + (self.pad if pad is None else pad) * MAPPED_SIZE,
                          MAPPED_SIZE)

    def watch_others(self):
        """What the other players at this screen did while this gamepad alone was played: a view that turned, a walk, or
        a button, in self.stirred. (A view is held to the one before only while its unit is the same: a player who comes
        back into the game looks where the game puts them.)"""
        for pad in range(PADS):
            now = pad != self.pad and self.control(pad)
            if not now or now.unit == -1:
                self.others.pop(pad, None)
                continue
            self.watched_pads.add(pad)
            before = self.others.get(pad)
            if before and before.unit == now.unit:
                turned = abs(angle_between(before.yaw, now.yaw)) > STILL_VIEW
                tilted = abs(angle_between(before.pitch, now.pitch)) > STILL_VIEW
                if turned or tilted and not now.can_level:
                    self.stirred.add("%d's view" % (pad + 1))
            if abs(now.ahead) > STILL_WALK or abs(now.side) > STILL_WALK:
                self.stirred.add("%d's walk" % (pad + 1))
            raw = self.mapped(pad)
            if raw and any(raw[:ACTION_COUNT]):
                self.stirred.add("%d's buttons" % (pad + 1))
            self.others[pad] = now

    def ticks(self, count, each=None):
        """A wait of COUNT game ticks, over early if the tick falls below the starting tick.
        With no starting tick, finish at the first available tick. EACH runs at every check of the wait."""
        start = self.tick

        def over():
            if each:
                each()
            return self.tick is not None and (start is None or self.tick < start or self.tick - start >= count)
        return over

    def seconds(self, count, each):
        """Return a function that runs EACH at every check and returns True after COUNT real seconds.
        The player's view turns according to real time."""
        start = self.now

        def over():
            each()
            return self.now - start >= count
        return over

    def until(self, come, most):
        """A wait for COME, for no more than MOST ticks."""
        late = self.ticks(most)
        return lambda: come() or late()

    def until_seconds(self, come, seconds):
        """Wait until COME succeeds or the first look past the deadline in real seconds."""
        deadline = self.now + seconds
        return lambda: come() or self.now > deadline

    def pitch(self):
        """How far up the view looks, in degrees."""
        control = self.control()
        return angle_between(0.0, control.pitch) if control else 0.0

    def pad_line(self, text, pad=None):
        pad = self.pad if pad is None else pad
        self.add("+0 %s%s\n" % ("pad %d " % (pad + 1) if pad else "", text))

    def tag(self, index):
        """Return the address of the data of the tag INDEX, or None if a read fails."""
        tags = read_word(self.mem, self.at(TAGS))
        return read_word(self.mem, tags + (index & 0xffff) * TAG_SIZE + TAG_DATA) if tags and index is not None else None
