"""Test gamepads that disconnect, reconnect or first appear in menus, campaign levels and split screen games."""

from person import screens
from person.hands import GaveUp


class Plugs:
    def plugs(self):
        yield from self.part("start", self.start())
        yield from self.part("plugs in the menus", self.plugs_menus())
        yield from self.part("plugs in split screen", self.plugs_split())
        yield from self.part("plugs in a level", self.plugs_level())
        self.note("END %d presses, %d lost" % (self.presses, self.lost))

    def pull(self, pad, place, asks, held=6, pauses=False):
        """Unplug PAD and check whether a dialog appears as ASKS predicts.
        Wait another HELD seconds, check for a pause if requested, then reconnect and answer the dialog."""
        word = "pad %d " % pad if pad > 1 else ""
        tick = self.game.tick
        self.say("+0 %sunplug" % word)
        came = yield from self.until(lambda: pad in self.asked_for(), 10 if asks else held)
        yield from self.wait(held)
        self.note("PULLED pad %d %s: %s, ticks %s to %s" % (pad, place, self.state_words(), tick, self.game.tick))
        self.stop("pulled pad %d %s" % (pad, place))
        if came != asks:
            self.note("FAULT the dialog %s" % ("did not come" if asks else "came unasked"))
        if pauses and asks:
            held_at = self.game.tick
            yield from self.wait(3)
            if self.game.tick != held_at:
                self.note("FAULT the level goes on with its gamepad gone")
        self.say("+0 %splug" % word)
        if not (yield from self.until(lambda: self.game.pads[pad - 1], 10)):
            self.note("FAULT the game did not see gamepad %d come back" % pad)
        yield from self.wait(3)
        self.note("BACK pad %d %s: %s" % (pad, place, self.state_words()))
        if came:
            yield from self.answer(pad)
            self.note("ANSWERED pad %d %s: %s" % (pad, place, self.state_words()))

    def answer(self, pad):
        """A on the gamepad that a dialog asked for, until the dialog goes."""
        for turn in range(3):
            self.tap("a-button", pad)
            if (yield from self.until(lambda: pad not in self.asked_for(), 8)):
                break
            self.lost += 1
            self.note("LOST press %d of a-button on pad %d" % (turn + 1, pad))
        else:
            self.note("FAULT the dialog stays after A")
        yield from self.wait(2)

    def quick(self, pad, place):
        """Reconnect after four milliseconds to try to fit both events between gamepad reads."""
        word = "pad %d " % pad if pad > 1 else ""
        self.say("+0 %sunplug" % word, "+0.004 %splug" % word)
        yield from self.wait(4)
        self.note("QUICK pad %d %s: %s" % (pad, place, self.state_words()))
        if self.asked_for():
            self.tap("a-button", pad)
            yield from self.wait(4)

    def arrives(self, pad, place, button=None):
        """A gamepad that nobody has signed in on comes, and presses BUTTON."""
        self.say("+0 pad %d plug" % pad)
        yield from self.wait(5)
        if button:
            self.tap(button, pad)
            yield from self.wait(4)
        self.note("ARRIVED pad %d in %s: %s" % (pad, place, self.state_words()))

    def plugs_menus(self):
        yield from self.rest(10, "main menu")
        yield from self.pull(1, "main menu", True)
        yield from self.quick(1, "main menu")
        yield from self.main_row(-1, screens.SETTINGS)
        yield from self.pull(1, "settings", True)
        yield from self.press("b-button", screens.MAIN)
        yield from self.arrives(2, "the menus")
        yield from self.pull(2, "main menu, nobody on it", False)

    def plugs_split(self):
        yield from self.main_row(2, screens.SIGN_IN)
        yield from self.join(2, screens.SIGN_IN)
        yield from self.pull(2, "sign-in", True)
        yield from self.press("a-button", screens.LOBBY, seconds=25)
        yield from self.pull(2, "lobby", True)
        yield from self.pull(1, "lobby", True)
        yield from self.shared_begins()
        yield from self.wait(12)
        self.say("+0 stick left 0 1", "+0 pad 2 stick left 0 1")
        yield from self.wait(2)
        yield from self.pull(2, "split screen game", True)
        self.note("the sticks after it: %s %s" % (self.game.sticks(0), self.game.sticks(1)))
        yield from self.pull(1, "split screen game", True)
        yield from self.both_out()
        yield from self.arrives(3, "the split screen game", "start-button")
        yield from self.pull(3, "split screen game, nobody on it", False)
        yield from self.quick(2, "split screen game")
        yield from self.walk(16, [1, 2])
        yield from self.end_shared()

    def both_out(self):
        """Two gamepads out at once. One is back and answers: the game must go on asking for the other."""
        self.say("+0 unplug", "+0 pad 2 unplug")
        yield from self.wait(6)
        self.note("BOTH OUT: %s" % self.state_words())
        self.stop("both out")
        self.say("+0 pad 2 plug")
        yield from self.wait(4)
        self.tap("a-button", 2)
        yield from self.wait(4)
        self.note("ONE BACK, its A pressed: %s" % self.state_words())
        if 1 not in self.asked_for():
            self.note("FAULT nobody is asked for the gamepad still out")
        self.say("+0 plug")
        yield from self.wait(4)
        self.note("BOTH BACK: %s" % self.state_words())
        for _ in range(4):
            asked = self.asked_for()
            if not asked:
                break
            self.tap("a-button", asked[0])
            yield from self.wait(4)
            self.note("answered pad %d: %s" % (asked[0], self.state_words()))

    def plugs_level(self):
        yield from self.main_row(0, screens.CAMPAIGN_MENU)
        yield from self.to_difficulty()
        self.tap("a-button")
        yield from self.campaign_begins()
        yield from self.wait(15)
        yield from self.pull(1, "opening scene", False)     # Scenes suppress the reconnect dialog.
        yield from self.skip_scene()
        yield from self.wait(10)
        yield from self.walk(12, [1])
        self.say("+0 stick left 0 1", "+0 down right-trigger")
        yield from self.wait(2)
        yield from self.pull(1, "level", True, pauses=True)
        yield from self.wait(2)
        self.note("the stick after it: %s" % (self.game.sticks(0),))
        self.stop("level after")
        yield from self.arrives(2, "the level", "start-button")
        yield from self.pull(2, "level, nobody on it", False)
        yield from self.pull_paused()
        yield from self.quick(1, "level")
        yield from self.walk(12, [1])
        yield from self.quit_campaign()

    def pull_paused(self):
        """The first gamepad out behind the pause screen; the level must go on once that is left."""
        self.tap("start-button")
        yield from self.until(lambda: self.shows(screens.PAUSE), 8)
        yield from self.wait(2)
        yield from self.pull(1, "pause screen", True)
        self.note("the pause screen after it: %s" % self.state_words())
        if self.shows(screens.PAUSE):
            self.tap("b-button")
            yield from self.wait(4)
        tick = self.game.tick
        yield from self.wait(4)
        self.note("the level goes on: ticks %s to %s" % (tick, self.game.tick))
        if self.game.tick == tick:
            self.note("FAULT the level stands still after the pause screen")

    def late(self):
        """The keyboard's player is at the main menu when the first gamepad comes: which player is it?"""
        if not (yield from self.until(lambda: self.shows(screens.MAIN), 120)):
            raise GaveUp("the key script did not reach the main menu")
        yield from self.wait(4)
        self.note("BEFORE the gamepad: %s" % self.state_words())
        self.say("+0 plug")
        yield from self.wait(6)
        self.note("ARRIVED the first gamepad: %s" % self.state_words())
        for button in ("dpad-down", "a-button", "start-button", "b-button"):
            before = self.game.seen()
            self.tap(button)
            yield from self.wait(5)
            self.note("the gamepad's %s: %s to %s" % (button, before, self.game.seen()))
        self.stop("late gamepad")
        for pad in (2, 3, 4):
            yield from self.arrives(pad, "the menus")
        self.say("+0 unplug")           # (a place for the fourth, which found none beside the keyboard)
        yield from self.wait(6)
        self.note("GONE the first gamepad: %s" % self.state_words())
        self.note("END")
