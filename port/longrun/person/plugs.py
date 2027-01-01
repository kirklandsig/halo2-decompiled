"""Test gamepads that disconnect, reconnect or first appear in menus, campaign levels and split screen games."""

from person import screens

# The gamepads beside the first one, by the ports they get while the keyboard is there: it has the second port, and the last
# gamepad to come finds none of its own.
SECOND, THIRD, LAST = 3, 4, 2


class Plugs:
    def gamepad_begins(self, kept):
        """Begin with a gamepad. Others come and go wherever the game can ask for one."""
        yield from self.comes_at_title(kept)
        yield from self.plugs_menus()
        yield from self.plugs_split()
        yield from self.last_shares()
        yield from self.to_menu()
        yield from self.plugs_level(kept)
        yield from self.close_the_window()

    def comes_at_title(self, kept):
        """Switch the gamepad on once the title is up. The keyboard has the first port then, but whoever presses first is
        player one."""
        yield from self.title()
        self.say("+0 plug")
        if not (yield from self.answered(lambda: sum(self.game.pads) == 2, 10)):
            self.fault("the game did not see the gamepad come")
        yield from self.wait(2)
        self.note("ARRIVED the first gamepad at the title: %s" % self.state_words())
        yield from self.begin(kept)
        if not self.game.slots[0]:
            self.fault("the gamepad is not player one, though it was the first to press")

    def keyboard_begins(self, kept):
        """Begin at the keyboard. A friend with a gamepad comes as player two and plays along on one screen."""
        self.at_keyboard = True
        yield from self.begin(kept)
        yield from self.strange_gamepad(2)
        self.at_keyboard = True
        yield from self.main_row(2, screens.SIGN_IN)
        self.at_keyboard = False
        yield from self.join(2, screens.SIGN_IN)
        self.at_keyboard = True
        yield from self.press("a-button", screens.LOBBY, seconds=25)
        yield from self.shared_begins()
        self.at_keyboard = False
        yield from self.wait(12)
        yield from self.walk(12, [2])
        yield from self.pull(2, "split screen game, beside the keyboard", True)
        yield from self.walk(12, [2])
        self.at_keyboard = True
        yield from self.end_shared()
        yield from self.close_the_window()

    def strange_gamepad(self, pad):
        """Check that a gamepad with no signed-in player cannot change the first player's main menu.
        Leave input set to the gamepad. The caller must set at_keyboard to True to use the keyboard again."""
        self.at_keyboard = False
        yield from self.arrives(pad, "the menus")
        before = self.game.seen()
        for button in ("dpad-down", "a-button", "start-button", "b-button"):
            self.tap(button, pad)
            yield from self.settle(3)
        if self.game.seen() != before:
            self.fault("the menu went from %s to %s by a gamepad with no player" % (before, self.game.seen()))

    def pull(self, pad, place, asks, held=6, pauses=False):
        """Unplug PAD and check whether a dialog appears as ASKS predicts.
        Wait another HELD seconds, check for a pause if requested, then reconnect and answer the dialog."""
        prefix = self.pad_prefix(pad)
        tick = self.game.tick
        self.say("+0 %sunplug" % prefix)
        came = yield from self.answered(lambda: pad in self.asked_for(), 10 if asks else held)
        yield from self.wait(held)
        self.note("PULLED pad %d %s: %s, ticks %s to %s" % (pad, place, self.state_words(), tick, self.game.tick))
        self.measure_at("pulled pad %d %s" % (pad, place))
        if came != asks:
            self.fault("the dialog %s" % ("did not come" if asks else "came unasked"))
        if pauses and asks:
            held_at = self.game.tick
            yield from self.wait(3)
            if self.game.tick != held_at:
                self.fault("the level goes on with its gamepad gone")
        self.say("+0 %splug" % prefix)
        if not (yield from self.answered(lambda: self.game.pads[pad - 1], 10)):
            self.fault("the game did not see gamepad %d come back" % pad)
        yield from self.wait(3)
        self.note("BACK pad %d %s: %s" % (pad, place, self.state_words()))
        if came:
            yield from self.answer(pad)
            self.note("ANSWERED pad %d %s: %s" % (pad, place, self.state_words()))

    def answer(self, pad):
        """Press A on the gamepad that a dialog asks for until the dialog goes or three presses fail."""
        for turn in range(3):
            self.tap("a-button", pad)
            if (yield from self.answered(lambda: pad not in self.asked_for(), 8)):
                break
            self.lost += 1
            self.note("LOST press %d of a-button on pad %d" % (turn + 1, pad))
        else:
            self.fault("the dialog stays after A")
        yield from self.wait(2)

    def replug_at_once(self, pad, place):
        """Unplug PAD and put it back four milliseconds later, to try to fit both events between two gamepad reads.
        Write down what the game says of its gamepads. If a dialog asks for one all the same, press A on PAD."""
        prefix = self.pad_prefix(pad)
        self.say("+0 %sunplug" % prefix, "+0.004 %splug" % prefix)
        yield from self.wait(4)
        self.note("QUICK pad %d %s: %s" % (pad, place, self.state_words()))
        if self.asked_for():
            self.tap("a-button", pad)
            yield from self.wait(4)

    def arrives(self, pad, place, button=None):
        """Send a plug command for PAD, even if it is already connected. Press BUTTON if given."""
        self.say("+0 pad %d plug" % pad)
        yield from self.wait(5)
        if button:
            self.tap(button, pad)
            yield from self.wait(4)
        self.note("ARRIVED pad %d in %s: %s" % (pad, place, self.state_words()))

    def plugs_menus(self):
        """Gamepads go and come in the main menu and the settings, and a second one that nobody has signed in on."""
        yield from self.rest(10, "main menu")
        yield from self.pull(1, "main menu", True)
        yield from self.replug_at_once(1, "main menu")
        yield from self.main_row(-1, screens.SETTINGS)
        yield from self.pull(1, "settings", True)
        yield from self.press("b-button", screens.MAIN)
        yield from self.arrives(SECOND, "the menus")
        yield from self.pull(SECOND, "main menu, nobody on it", False)

    def plugs_split(self):
        """A second player joins, and gamepads go and come at the sign-in, in the lobby and in a split screen game."""
        yield from self.main_row(2, screens.SIGN_IN)
        yield from self.join(SECOND, screens.SIGN_IN)
        yield from self.pull(SECOND, "sign-in", True)
        yield from self.press("a-button", screens.LOBBY, seconds=25)
        yield from self.pull(SECOND, "lobby", True)
        yield from self.pull(1, "lobby", True)
        yield from self.shared_begins()
        yield from self.wait(12)
        self.say("+0 stick left 0 1", "+0 pad %d stick left 0 1" % SECOND)
        yield from self.wait(2)
        yield from self.pull(SECOND, "split screen game", True)
        self.note("the sticks after it: %s %s" % (self.game.sticks(0), self.game.sticks(SECOND - 1)))
        yield from self.pull(1, "split screen game", True)
        yield from self.both_out()
        yield from self.arrives(THIRD, "the split screen game", "start-button")
        yield from self.pull(THIRD, "split screen game, nobody on it", False)
        yield from self.replug_at_once(SECOND, "split screen game")
        yield from self.walk(16, [1, SECOND])
        yield from self.end_shared()

    def last_shares(self):
        """Sign in one more gamepad. It has no port of its own and shares the keyboard's port.
        Unplug it and check that the keyboard can answer the reconnect dialog and sign its player out.
        Sign out the other players first so the first player can leave the lobby without signing out."""
        yield from self.leave_lobby(SECOND)
        self.say("+0 pad %d plug" % LAST)
        yield from self.wait(5)
        yield from self.join_new(LAST)
        self.note("SIGNED IN by the last gamepad: %s" % self.state_words())
        self.say("+0 pad %d unplug" % LAST)
        if not (yield from self.answered(lambda: LAST in self.asked_for(), 10)):
            self.fault("the game did not ask for the last gamepad")
        self.note("GONE the last gamepad: %s" % self.state_words())
        self.at_keyboard = True
        for press in (1, 2, 3):
            self.say("+0 press a-button 0.1")       # (as short as a person's)
            if (yield from self.answered(lambda: self.game.pads[LAST - 1] and not self.asked_for(), 5)):
                self.note("ANSWERED by the key's press %d: %s" % (press, self.state_words()))
                break
        else:
            self.fault("no key answers for the last gamepad: %s" % self.state_words())
        yield from self.wait(2)
        self.tap("b-button")
        if not (yield from self.answered(lambda: self.game.slots[LAST - 1] is None, 15)):
            self.fault("the keyboard's player does not leave the lobby by a key")
        self.at_keyboard = False

    def both_out(self):
        """Two gamepads out at once. One is back and answers: the game must go on asking for the other."""
        self.say("+0 unplug", "+0 pad %d unplug" % SECOND)
        yield from self.wait(6)
        self.note("BOTH OUT: %s" % self.state_words())
        self.measure_at("both out")
        self.say("+0 pad %d plug" % SECOND)
        yield from self.wait(4)
        self.tap("a-button", SECOND)
        yield from self.wait(4)
        self.note("ONE BACK, its A pressed: %s" % self.state_words())
        if 1 not in self.asked_for():
            self.fault("nobody is asked for the gamepad still out")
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

    def plugs_level(self, kept):
        """The gamepad goes and comes in a level: in its opening scene, in play and behind the pause screen."""
        yield from self.to_level(kept)
        yield from self.in_level()
        yield from self.wait(11)
        yield from self.pull(1, "opening scene", False)     # Scenes suppress the reconnect dialog.
        yield from self.played()
        yield from self.wait(10)
        yield from self.walk(12, [1])
        self.say("+0 stick left 0 1", "+0 down right-trigger")
        yield from self.wait(2)
        yield from self.pull(1, "level", True, pauses=True)
        yield from self.wait(2)
        self.note("the stick after it: %s" % (self.game.sticks(0),))
        self.measure_at("level after")
        yield from self.arrives(SECOND, "the level", "start-button")
        yield from self.pull(SECOND, "level, nobody on it", False)
        yield from self.pull_paused()
        yield from self.replug_at_once(1, "level")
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
            self.fault("the level stands still after the pause screen")
