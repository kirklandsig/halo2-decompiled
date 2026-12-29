"""The player in the menus: a profile, its settings, the sign-in, the lobby."""

from person import screens
from person.hands import GaveUp


class Menus:
    def rest(self, seconds, place):
        """Do nothing for SECONDS, then measure at PLACE."""
        yield from self.wait(seconds)
        self.measure_at(place)

    def title(self):
        """Wait for the title screen to accept input. It can ignore a press at tick 158 and accepts one by 215."""
        if not (yield from self.until(lambda: self.shows(screens.TITLE), 180)):
            raise GaveUp("no title screen")
        yield from self.until(lambda: self.game.tick >= 230, 90)

    def to_main_menu(self):
        """Press from the title to the main menu as the first player. Return whether a new profile had to be made."""
        yield from self.title()
        yield from self.press("start-button", (screens.PROFILES, screens.MAIN))
        yield from self.press("a-button", (screens.KEYBOARD, screens.ACCOUNT, screens.MAIN))
        new = self.shows(screens.KEYBOARD)
        if new:
            yield from self.press("start-button", (screens.ACCOUNT, screens.MAIN), seconds=25, gone=screens.KEYBOARD)
        if self.shows(screens.ACCOUNT):
            yield from self.press("a-button", screens.MAIN, seconds=25)
        if not (yield from self.until(lambda: self.game.slots[0] is not None, 10)):
            self.fault("the one who pressed first is not player one")
        self.known.add(1)
        return new

    def to_controller(self):
        """From the main menu to the first player's page of the controller's settings."""
        yield from self.main_row(-1, screens.SETTINGS)
        yield from self.choose(0, screens.PROFILE_LIST)
        yield from self.press("a-button", screens.PROFILE_ACTIONS)
        yield from self.choose(0, screens.EDIT)
        yield from self.choose(0, screens.CONTROLLER)

    def take(self):
        """Accept the focused setting and return to the controller menu."""
        self.tap("a-button")
        if not (yield from self.until(lambda: self.shows(screens.CONTROLLER), 5)):
            yield from self.press("b-button", screens.CONTROLLER)

    def settings(self, look=1, invert=False, shake=False):
        """Change player one's settings. Tap down for positive LOOK, up for negative, or skip it for zero.
        INVERT and SHAKE request a toggle of the corresponding setting."""
        before = self.game.slots[0]
        yield from self.to_controller()
        for wanted, item, page in ((look, 2, screens.LOOK_SPEED),
                                   (invert, 3, screens.LOOK_INVERT),
                                   (shake, 5, screens.VIBRATION)):
            if not wanted:
                continue
            yield from self.choose(item, page)
            if page == screens.LOOK_SPEED:
                step = look
            else:
                step = 1 if self.focus() in (0, None) else -1
            self.tap("dpad-down" if step > 0 else "dpad-up")
            yield from self.wait(2)
            if page == screens.LOOK_SPEED:
                self.measure_at("look speed page")
            yield from self.take()
            yield from self.wait(1.5)

        # Leaving the profile editor saves the settings.
        yield from self.press("b-button", screens.EDIT, seconds=20)
        yield from self.press("b-button", (screens.PROFILE_LIST, screens.PROFILE_ACTIONS), seconds=20)
        if self.shows(screens.PROFILE_ACTIONS):
            yield from self.press("b-button", screens.PROFILE_LIST)
        yield from self.press("b-button", screens.SETTINGS, seconds=20)
        yield from self.press("b-button", screens.MAIN, seconds=20)
        after = self.game.slots[0]
        self.note("SETTINGS of player 1 were %s, are %s" % (before, after))
        if after == before:
            self.fault("the settings did not change")
        self.expect[1] = after

    def check_settings(self, where):
        """The settings a player saved must still be the ones in use."""
        for pad, wanted in self.expect.items():
            if self.game.slots[pad - 1] is not None and self.game.slots[pad - 1] != wanted:
                self.fault("player %d's settings forgotten %s: %s, were %s" % (
                    pad, where, self.game.slots[pad - 1], wanted))

    def join(self, pad, back):
        """A gamepad's player signs in on the sign-in screen or in the lobby (BACK, the screen it comes back to)."""
        if not self.game.pads[pad - 1]:
            self.say("+0 pad %d plug" % pad)
            if not (yield from self.answered(lambda: self.game.pads[pad - 1], 10)):
                raise GaveUp("the game never saw gamepad %d come" % pad)
            yield from self.wait(2)
        yield from self.press("a-button", screens.PROFILES, pad)
        # On the sign-in screen the first row of the list makes a new profile. The lobby offers none.
        if pad not in self.known and back == screens.SIGN_IN:
            yield from self.row(0, pad)
        # BACK is visible behind the profile list. Wait for the list to close or the keyboard to open.
        for _ in range(3):
            self.tap("a-button", pad)
            if (yield from self.answered(lambda: self.shows(screens.KEYBOARD) or not self.shows(screens.PROFILES), 12)):
                break
        yield from self.settle()
        if self.shows(screens.KEYBOARD):
            yield from self.press("start-button", (screens.EDIT, back), pad, seconds=25, gone=screens.KEYBOARD)
            if self.shows(screens.EDIT):
                yield from self.press("b-button", back, pad)
        self.known.add(pad)
        if not (yield from self.until(lambda: self.game.slots[pad - 1] is not None, 5)):
            self.fault("gamepad %d's player is not signed in" % pad)
        self.expect.setdefault(pad, self.game.slots[pad - 1])

    def join_new(self, pad):
        """A player with no profile yet makes one on the sign-in screen: the lobby offers none."""
        yield from self.press("b-button", screens.SIGN_IN, seconds=25)
        yield from self.join(pad, screens.SIGN_IN)
        yield from self.press("a-button", screens.LOBBY, seconds=25)
        yield from self.wait(3)

    def to_lobby(self, *pads):
        """From the main menu to the lobby, with the players of the gamepads PADS beside the first."""
        yield from self.main_row(2, screens.SIGN_IN)
        yield from self.sign_in(*pads)

    def sign_in(self, *pads):
        """From the sign-in screen to the lobby, with the players of the gamepads PADS beside the first."""
        yield from self.wait(2)
        for pad in pads:
            yield from self.join(pad, screens.SIGN_IN)
        yield from self.press("a-button", screens.LOBBY, seconds=25)
        yield from self.wait(4)

    def to_difficulty(self, row=0):
        """From the campaign's menu, by its row for a new campaign, to the difficulties."""
        yield from self.choose(row, (screens.LEVELS, screens.DIFFICULTY))
        if self.shows(screens.LEVELS):
            yield from self.press("a-button", screens.DIFFICULTY)

    def leave_lobby(self, pad):
        """A player beside others leaves the lobby: its B signs it out."""
        yield from self.wait(1)
        self.tap("b-button", pad)
        if not (yield from self.answered(lambda: self.game.slots[pad - 1] is None, 15)):
            raise GaveUp("player %d did not leave the lobby" % pad)
        yield from self.until(lambda: self.shows(screens.LOBBY), 15)
        yield from self.wait(2)

    def open_lobby_list(self, row, page):
        """Open a list of the lobby's settings, the maps (ROW 0) or the game types (ROW 1), and leave it open."""
        yield from self.sideways("dpad-right")
        yield from self.press("a-button", screens.SQUAD)
        yield from self.choose(row, page)

    def pick(self, row, page, step):
        """Choose another map (ROW 0) or game type (ROW 1) in its list, STEP rows below the one chosen now, or above it for a
        negative STEP, and go back to the lobby. With 0 the same one is chosen again."""
        yield from self.open_lobby_list(row, page)
        old = self.focus()
        for _ in range(abs(step)):
            where = self.focus()
            for _ in range(3):          # (a tap can go unread on a slow machine)
                self.tap("dpad-down" if step > 0 else "dpad-up")
                if (yield from self.answered(lambda: self.focus() != where, 4)):
                    break
            yield from self.wait(1)
        self.note("PICK row %s, was on %s" % (self.focus(), old))
        # (the lobby is there behind the list all the while: the list must be gone)
        yield from self.press("a-button", (screens.LOBBY, screens.VARIANTS), seconds=20, gone=page)
        yield from self.wait(2)             # (the lobby is in front for a moment before a type's variants come)
        if self.shows(screens.VARIANTS):
            yield from self.press("a-button", screens.LOBBY, seconds=20)
        yield from self.wait(2)
        yield from self.sideways("dpad-left")
