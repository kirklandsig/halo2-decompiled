"""The player in keys.py. Send keyboard, mouse and optional gamepad input and check the game's response."""

import math
import re

from person.body import GRENADES, Reading
from person.careful import Careful
from person.hands import GaveUp
from person.things import Things
from person.vehicles import Vehicles
from person.walking import Walking
from rules.keys import slower, turned
from rules.presses import AIM, BY_PAD, FULL, HELD_E, OWN

# Translate the gamepad buttons in the menu scripts to keys.
MENU_KEYS = {"a-button": "enter", "b-button": "backspace", "start-button": "escape",
             "dpad-up": "up", "dpad-down": "down", "dpad-left": "left", "dpad-right": "right"}


class AtTheKeyboard(Vehicles, Things, Walking, Careful):
    """The player in keys.py that tests the keyboard and mouse, alone or with a gamepad."""
    def __init__(self, game, run):
        super().__init__(game, run)
        self.full = 0.0             # the full speed on foot, which the slow ones are held against
        self.lines_said = 0         # the lines of the key script so far
        self.ways = None            # the ways over the map's floors, once they are read
        self.tried = []             # (the inputs of a press, what was wrong with it or None), each in turn

    def say(self, *lines):
        with open(self.run.folder / "keys.txt", "a") as f:
            for line in lines:
                for button, name in MENU_KEYS.items():
                    line = line.replace(button, name)
                f.write(line + "\n")
        self.lines_said += len(lines)
        self.note("does " + ", ".join(lines))

    def made(self, last):
        """Whether the window reports the last script line. For a press, wait for the key-up report."""
        mark = re.compile(r"key script: .*\(line %d,.*%s$" % (self.lines_said, " up" if " press " in last else ""))
        return any(mark.search(line) for line in self.run.lines()[-40:])

    def do(self, inputs, lines, rule, by_pad=()):
        """Run the key script LINES and optional gamepad script BY_PAD together.
        Apply RULE to the readings before, during and after the press. Record the result under INPUTS."""
        before = Reading(self.game)
        if not before.there:
            raise GaveUp("the player has no body as %s is pressed" % inputs)
        seen = yield from self.watched(lines, by_pad)
        after = Reading(self.game)
        if not after.there:
            raise GaveUp("the player has no body after %s" % inputs)
        if inputs == FULL:
            self.full = max([r.speed for r in seen] + [0])
        wrong = rule and (rule(before, seen, after, self.full) if rule is slower else rule(before, seen, after))
        self.judged(inputs, wrong)
        self.note("KEY %s: %s" % (inputs, wrong or "right"))

    def watched(self, lines, by_pad):
        """Send the input and return the readings in which the player has a body.
        Keep sampling after the press to catch actions that take time to finish."""
        seen, shown = [], (self.game.top(), self.focus())
        if lines == HELD_E:
            yield from self.hold("e")
        elif lines:
            self.say(*lines)
        self.presses += 1
        key_deadline, pad_wait_until = self.now + 40, self.now
        if by_pad:
            self.run.pads.read = self.game.held     # (a button is let go only once the game has read it)
            self.run.pads.do(*by_pad)
            pad_wait_until += sum(float(line.split()[0]) for line in by_pad) + 1
        while self.now < pad_wait_until or (self.now < key_deadline and lines and not self.made(lines[-1])):
            yield
            seen.append(Reading(self.game))
        # (a throw, a weapon that is loaded, and a fall take a second or two of the game's time)
        tick, end = self.game.tick or 0, self.now + 40
        yield from self.wait(1.5)
        while self.now < end and not self.game.paused and (self.game.tick or 0) < tick + 75:
            yield
            seen.append(Reading(self.game))
        # Ticks stop during a pause. Wait for a change of screen or focused row instead.
        if self.game.paused and (yield from self.until(lambda: (self.game.top(), self.focus()) != shown, 12)):
            yield from self.wait(1)
        return [r for r in seen if r.there]

    def judged(self, inputs, wrong):
        """A press counted, and what was wrong with it."""
        self.tried.append((inputs, wrong))
        if wrong:
            self.fault("%s: %s" % (inputs, wrong))

    def hold(self, key):
        """Hold the key for 21 game ticks (0.7 seconds), with a 30-second timeout.
        A press that begins and ends between keyboard reads counts as a tap."""
        self.say("+0 down " + key)
        tick = self.game.tick or 0
        yield from self.until(lambda: (self.game.tick or 0) >= tick + 21, 30)
        self.say("+0 up " + key)

    def one_by_one(self, presses):
        for inputs, lines, rule in presses:
            yield from self.do(inputs, lines, rule)

    def steadily(self, rule, seconds=0.5, within=5):
        """Return True if RULE holds at every reading for SECONDS of game time.
        The interval must start within WITHIN game seconds. Give up after 60 real seconds."""
        began = since = self.game.tick or 0
        last = self.now + 60
        while self.now < last and since < began + 30 * within:
            tick = self.game.tick or 0
            if not rule(Reading(self.game)):
                since = tick
            elif tick >= since + 30 * seconds:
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
        before = Reading(self.game)
        self.say("+0 mouse %d %d" % (across, down), "+1.5 mouse 0 0")
        if not (yield from self.until(lambda: steps() and int(steps()[-1][1]) == self.lines_said, 40)):
            raise GaveUp("the mouse's steps were not made")
        yield from self.wait(2)
        (began, _), (ended, _) = steps()[-2:]
        way = (float(ended) - float(began)) * AIM
        left, up = turned(before, Reading(self.game))
        wrong = None if math.dist((left, up), (-across * way, -down * way)) < 0.7 else \
            "the view turned %.2f to the left and %.2f up, and the mouse's way is %.2f and %.2f" % (
                left, up, -across * way, -down * way)
        self.judged("mousex" if across else "mousey", wrong)
        self.note("KEY the mouse %d %d: %s, %.2f to the left and %.2f up" % (
            across, down, wrong and "WRONG" or "right", left, up))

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
        for name, lines, rule in BY_PAD[:3]:
            yield from self.do(name, (), rule, lines)
        yield from self.one_by_one([press for press in OWN if press[0] == "s"])
