"""The player in keys.py. Send keyboard, mouse and optional gamepad input and check the game's response."""

import math
import re

from person.body import GRENADES, Reading
from person.hands import GaveUp
from person.player import Player
from person.reading import front_selection
from person.things import Things
from person.vehicles import Vehicles
from person.walking import Walking
from rules.keys import slower, turned
from rules.presses import AIM_DEGREES_PER_PIXEL, BY_PAD, FULL, HELD_E, OWN
from rules.troubles import RATE

AIM_TOLERANCE_DEGREES = 0.7
HOLD_TICKS = 21                 # 0.7 seconds of the game's time, longer than the fifth of a second that parts a hold from a tap
LAST_LINES = 40                 # of the program's log: more than it writes between two readings


class AtTheKeyboard(Vehicles, Things, Walking, Player):
    """The player in keys.py that tests the keyboard and mouse, alone or with a gamepad."""
    at_keyboard = True

    def __init__(self, game, run):
        super().__init__(game, run)
        self.full = 0.0             # the full speed on foot, which the slow ones are held against
        self.ways = None            # the ways over the map's floors, once they are read
        self.tried = []             # (the inputs of a press, what was wrong with it or None), each in turn

    def made(self, last):
        """Return whether the window has reported LAST, the last line given to its key script: for a press, that the key is up
        again."""
        mark = re.compile(r"key script: .*\(line %d,.*%s$" % (self.lines_said, " up" if " press " in last else ""))
        return any(mark.search(line) for line in self.run.lines()[-LAST_LINES:])

    def do(self, inputs, lines, rule, by_pad=()):
        """Run the key script LINES and optional gamepad script BY_PAD together.
        Apply RULE to the readings before the input, the samples collected by watched and the final reading.
        For a held E, sampling starts after the release command. Record the result under INPUTS."""
        before = Reading(self.game)
        if not before.there:
            raise GaveUp("the player has no body as %s is pressed" % inputs)
        seen = yield from self.watched(lines, by_pad)
        after = Reading(self.game)
        if not after.there:
            raise GaveUp("the player has no body after %s" % inputs)
        if inputs == FULL:
            self.full = max([r.speed for r in seen] + [0])
        wrong = None
        if rule is slower:
            wrong = rule(before, seen, after, self.full)
        elif rule:
            wrong = rule(before, seen, after)
        self.judged(inputs, wrong)
        self.note("KEY %s: %s" % (inputs, wrong or "right"))

    def watched(self, lines, by_pad):
        """Send the input and return the readings in which the player has a body.
        Keep sampling after the press to catch actions that take time to finish."""
        seen, shown = [], front_selection(self.game)
        if lines == HELD_E:
            yield from self.hold("e")
        elif lines:
            self.say(*lines)
        self.presses += 1
        key_deadline, pad_wait_until = self.now + 90, self.now
        if by_pad:
            self.run.pads.do(*by_pad)
            pad_wait_until += sum(float(line.split()[0]) for line in by_pad) + 1
        while self.now < pad_wait_until or (self.now < key_deadline and lines and not self.made(lines[-1])):
            yield
            seen.append(Reading(self.game))
        # (a throw, a weapon that is loaded, and a fall take a second or two of the game's time; a jump's top may come at once)
        tick, least, most = self.game.tick or 0, self.now + 1.5, self.now + 40
        while self.now < least or (self.now < most and not self.game.paused and (self.game.tick or 0) < tick + 2.5 * RATE):
            yield
            seen.append(Reading(self.game))
        # Ticks stop during a pause. Wait for a change of screen or focused row instead.
        if self.game.paused and (yield from self.until(lambda: front_selection(self.game) != shown, 12)):
            yield from self.wait(1)
        return [r for r in seen if r.there]

    def judged(self, inputs, wrong):
        """Record the input and its result. Report a fault if WRONG describes a failure."""
        self.tried.append((inputs, wrong))
        if wrong:
            self.fault("%s: %s" % (inputs, wrong))

    def hold(self, key):
        """Hold KEY for HOLD_TICKS of the game, or for 30 seconds of a game that hardly moves. By the PC's clock a hold could begin
        and end between two of the game's looks at the keyboard, which makes it a tap."""
        self.say("+0 down " + key)
        tick = self.game.tick or 0
        yield from self.until(lambda: (self.game.tick or 0) >= tick + HOLD_TICKS, 30)
        self.say("+0 up " + key)

    def one_by_one(self, presses):
        for inputs, lines, rule in presses:
            yield from self.do(inputs, lines, rule)

    def steadily(self, rule, seconds=0.5, within=5):
        """Return True if RULE holds at every reading for SECONDS of game time.
        The interval must start within WITHIN game seconds. Give up after 60 real seconds."""
        start_before = (self.game.tick or 0) + RATE * within
        since = None
        last = self.now + 60
        while self.now < last:
            tick = self.game.tick or 0
            if since is None and tick >= start_before:
                return False
            if not rule(Reading(self.game)):
                since = None
            else:
                if since is None:
                    since = tick
                if tick >= since + RATE * seconds:
                    return True
            yield
        return False

    def both_kinds(self):
        """Two grenades of each kind put into the player's hand: one kind alone has nothing to change to."""
        self.game.memory.poke(Reading(self.game).address + GRENADES, b"\2\2")
        yield from self.wait(1)

    def aims(self, across, down):
        """Check direct mouse aiming. ACROSS and DOWN are speeds in pixels per second.
        Use the window's timestamps to calculate how far the view should turn."""
        def steps():
            return re.findall(r"key script: ([\d.]+) s \(line (\d+), read \d+\): the mouse at",
                              "\n".join(self.run.lines()))

        def last_mouse_step_logged():
            matches = steps()
            return bool(matches) and int(matches[-1][1]) == self.lines_said

        before = Reading(self.game)
        self.say("+0 mouse %d %d" % (across, down), "+1.5 mouse 0 0")
        if not (yield from self.until(last_mouse_step_logged, 40)):
            raise GaveUp("the mouse's steps were not made")
        yield from self.wait(2)
        (began, _), (ended, _) = steps()[-2:]
        way = (float(ended) - float(began)) * AIM_DEGREES_PER_PIXEL
        left, up = turned(before, Reading(self.game))
        wrong = None if math.dist((left, up), (-across * way, -down * way)) < AIM_TOLERANCE_DEGREES else \
            "the view turned %.2f to the left and %.2f up, and the mouse's way is %.2f and %.2f" % (
                left, up, -across * way, -down * way)
        self.judged("mousex" if across else "mousey", wrong)
        self.note("KEY the mouse %d %d: %s, %.2f to the left and %.2f up" % (
            across, down, "WRONG" if wrong else "right", left, up))

    def pad_pulled(self):
        """Unplug the gamepad, dismiss its dialog with Enter and test the keyboard alone.
        Reconnect the gamepad and test both devices again."""
        self.run.pads.do("+0 unplug")
        if not (yield from self.until(lambda: 1 in self.asked_for(), 20)):
            self.fault("the game did not ask for the gamepad: " + self.state_words())
        yield from self.wait(3)
        self.say("+0 press enter 0.4")
        if not (yield from self.until(lambda: 1 not in self.asked_for(), 15)):
            self.fault("Enter did not answer the game: " + self.state_words())
        yield from self.wait(3)
        yield from self.both_kinds()
        yield from self.one_by_one([press for press in OWN if press[0] in ("f", "k", "up")])
        self.run.pads.do("+0 plug")
        yield from self.wait(6)
        for name, lines, rule in BY_PAD:
            if name in ("left trigger", "white", "a"):
                yield from self.do(name, (), rule, lines)
        yield from self.one_by_one([press for press in OWN if press[0] == "s"])
