"""The player's hands: a press, the wait for the screen it is meant for, and the way through a list.

A method that waits is a generator, so call it with "yield from". Each bare yield hands control back to the loop that runs the
steps (Run.play in starts/linux.py). That loop looks at the game again before the next step. The look also sets self.now, the
seconds since the start (Notes.look)."""

from person import screens
from person.reading import CAMPAIGN, MENU, SHARED
from rules.troubles import RATE


class GaveUp(Exception):
    """A step could not finish. The caller decides whether to retry, return to the menu or stop the plan."""


class Hands:
    def __init__(self, pad_file, gamepads=None):
        """PAD_FILE: the gamepad script that the runtime follows; GAMEPADS: pads.py's devices in its place."""
        self.pad_file, self.gamepads = pad_file, gamepads
        self.presses = self.lost = 0
        if gamepads:
            gamepads.was_read = self.was_read

    def was_read(self, pad, button):
        """Whether the game has BUTTON down on any port. Beside the keyboard a gamepad's port is not its number."""
        return any(self.game.held(port, button) for port in (1, 2, 3, 4))

    def say(self, *lines):
        """Give the gamepad script LINES to make, and write them down."""
        if self.gamepads:
            self.gamepads.do(*lines)
        else:
            with open(self.pad_file, "a") as f:
                f.write("".join(line + "\n" for line in lines))
        self.note("does " + ", ".join(lines))

    @staticmethod
    def pad_prefix(pad):
        """Select a gamepad in a script line. The first gamepad is the default."""
        return "pad %d " % pad if pad > 1 else ""

    def tap(self, button, pad=1):
        self.presses += 1
        self.say("+0 %stap %s" % (self.pad_prefix(pad), button))

    def wait(self, seconds):
        """Let SECONDS of the run go by."""
        end = self.now + seconds
        while self.now < end:
            yield

    def tick_wait_over(self, start, advance):
        """Return whether a wait for ADVANCE ticks from tick START is over.
        It is over when they have passed, when the game is paused or when its tick is below START."""
        return self.game.paused or not start <= (self.game.tick or 0) < start + advance

    def settle(self, seconds=1.5):
        """Wait SECONDS by the clock and as many of the game's own time, for up to 15 seconds more.
        A screen takes no press as it comes in, and a slow machine gives the game few ticks in a second of the clock.
        When the game is paused, its time stands still and the clock alone counts."""
        tick = self.game.tick or 0
        yield from self.wait(seconds)
        yield from self.until(lambda: self.tick_wait_over(tick, RATE * seconds), 15)

    def until(self, true, seconds):
        """Wait until TRUE() holds, or for SECONDS. Return whether it holds."""
        end = self.now + seconds
        while not true():
            if self.now >= end:
                return False
            yield
        return True

    def answered(self, true, seconds):
        """Wait for TRUE after a press and return whether it holds at the end.
        A slow machine can take longer than SECONDS to draw one picture. If the first wait times out,
        allow up to one more minute for TRUE or for two seconds of game time since the press.
        A pause or a tick below the starting tick also ends the extra wait."""
        tick = self.game.tick or 0
        if not (yield from self.until(true, seconds)):
            yield from self.until(lambda: true() or self.tick_wait_over(tick, 2 * RATE), 60)
        return true()

    def asked_for(self):
        """The gamepads that the game's dialogs ask for."""
        return [pad for pad in map(screens.pad_asked_for, self.game.dialogs.values()) if pad]

    def shows(self, *ids):
        return any(number in ids for number in self.game.screens.values())

    def focus(self):
        """The row of the list in front that has the focus, or None."""
        return self.game.rows.get(self.game.top()[0])

    def press(self, button, ids, pad=1, seconds=12, tries=3, gone=None):
        """Try the button up to tries times until a screen in ids appears and the screen named by gone disappears.
        Each attempt waits up to seconds at first. On timeout, answered allows up to one more minute.
        The extra wait ends on success, a pause, a tick below the starting tick or two seconds of game time since the press.
        Count a timed-out press as lost only if the display is unchanged. Raise GaveUp if no attempt succeeds."""
        ids = ids if isinstance(ids, tuple) else (ids,)
        for turn in range(tries):
            before = self.game.seen()
            self.tap(button, pad)
            if (yield from self.answered(lambda: self.shows(*ids) and not self.shows(gone), seconds)):
                yield from self.settle()
                return
            if self.game.seen() == before:
                self.lost += 1
                self.note("LOST press %d of %s on pad %d" % (turn + 1, button, pad))
        raise GaveUp("screen %s did not come after %s" % ("/".join("0x%x" % i for i in ids), button))

    def start_profile_save(self):
        """Back out to the profile editor, then press B again to start saving without waiting for completion."""
        yield from self.press("b-button", screens.EDIT)
        self.tap("b-button")

    def row(self, target, pad=1, most=14):
        """Move to target with pad, using the frontmost list on each attempt. Check again after 0.8 seconds
        because a slow frame can turn one tap into two moves. Raise GaveUp after most attempts."""
        for _ in range(most):
            where = self.game.top()[0]
            row = self.game.rows.get(where)
            if row == target:
                yield from self.wait(0.8)
                if self.game.rows.get(where) == target:
                    return
                continue
            if row is None:
                yield from self.wait(1)
                continue
            self.tap("dpad-down" if row < target else "dpad-up", pad)
            yield from self.answered(lambda: self.game.rows.get(where) != row, 4)
        raise GaveUp("row %d never had the focus" % target)

    def onto(self, target):
        """Try to focus target, but continue even if row() gives up."""
        try:
            yield from self.row(target, most=8)
        except GaveUp:
            pass
        yield from self.wait(1)

    def choose(self, target, ids, **more):
        yield from self.row(target)
        yield from self.press("a-button", ids, **more)

    def main_row(self, target, ids, **more):
        """A on the main menu's row: 0 the campaign, 2 split screen, -1 the last one (the settings)."""
        yield from self.row(0)
        if target < 0:
            self.tap("dpad-up")
            yield from self.answered(lambda: self.focus() != 0, 5)
        else:
            yield from self.row(target)
        yield from self.press("a-button", ids, **more)

    def sideways(self, button):
        """A step between the lobby's two buttons, which no reading shows."""
        self.tap(button)
        yield from self.settle()

    def to_menu(self):
        """Back to the main menu from wherever it is, as a player would find the way."""
        end = self.now + 240
        while self.now < end:
            number = self.game.top()[1]
            if number == screens.MAIN and self.game.state == MENU:
                yield from self.wait(2)
                return
            if self.game.state in (CAMPAIGN, SHARED):
                yield from self.out_of_game()
            elif number in (screens.TITLE, screens.KEYBOARD):
                self.tap("start-button")
            elif number in (screens.PROFILES, screens.OK):
                self.tap("a-button")
            elif number is not None:
                yield from self.back()
            yield from self.wait(4)
        self.note("STUCK on the way to the main menu")
        raise GaveUp("no way back to the main menu")

    def out_of_game(self):
        """The next press on the way out of a game: an answer to its dialog, the row in PAUSE_LEAVE_ROW,
        the end of a scene."""
        g, asked = self.game, self.asked_for()
        pause = screens.PAUSE if g.state == CAMPAIGN else screens.SHARED_PAUSE
        if asked:
            self.tap("a-button", asked[0])
        elif g.top()[1] in screens.DIALOGS:
            yield from self.onto(0)
            self.tap("a-button")
        elif self.shows(pause):
            yield from self.onto(screens.PAUSE_LEAVE_ROW[pause])
            self.tap("a-button")
        elif g.scene and g.state == CAMPAIGN:
            self.say("+0 press a-button 1")
        else:
            self.tap("start-button")

    def back(self):
        """Back out of the front screen with B: the players beside the first, then the first, until the screen changes."""
        before = self.game.top()
        for pad in (4, 3, 2, 1):
            if pad == 1 or self.game.slots[pad - 1] is not None:
                self.tap("b-button", pad)
                yield from self.wait(3)
                if self.game.top() != before:
                    break
