"""Simulate how the game's menus respond to the driver's button presses. This file contains no checks.
Start with Screens for one player, SlowScreens for delayed menu frames and SharedScreens for
players with separate gamepads."""
import struct

from driver import watches
from driver.menus import DIFFICULTIES, KEYBOARD, LEVEL_LIST, LOBBY, MAIN_MENU, NEW_PROFILE, PROFILES, SETTINGS, \
    SIGN_IN, TITLE
from driver.pace import TICKS_PER_SECOND
from tests.common import load_drive

FIFTH_SCREEN, FIFTH_FOCUS = watches.MENU_READS[8:10]  # screen and focus of the fifth watched window
TYPE_WORD, PARENT_WORD, ROW_WORD = 1, 4, 28
LIST_ROW, BUTTON, TAB_BAR = 2, 3, 5
ROW_HIGH_BITS = 7 << 16     # the driver must read only the low half of the row word
FIRST_MENU_TICK = 300       # start past MENU_TITLE (215), the first tick the driver can press Start
QUESTION = 0x7              # a dialog on the way
A, B, START = "a-button", "b-button", "start-button"


def widget(words):
    """Pack a widget's first 29 words from a dictionary of word indices to values. Unspecified words are zero."""
    return struct.pack("<29I", *[words.get(i, 0) for i in range(29)])


class Screens:
    """Simulate menus for one player. Each screen is (screen number, opening row, target row, row count, button).
    Rows start at zero. A target of None accepts any row. way is the driver's menus option, such as "saved" or
    "new:easy". Record early presses and incorrect choices in wrong."""

    TAB_ADDRESS, ROW_ADDRESS = 0x1000, 0x2000
    TRANSITION = 9.0            # seconds from the right press until the next screen is up

    def __init__(self, way, screens):
        drive = load_drive()
        self.sent, self.logs, self.wrong, self.screens, self.at = [], [], [], screens, 0
        self.d = drive.Driver(self.take, lambda: "", self.logs.append, opts=drive.parse_opts(["menus=" + way]))
        self.d.memory = self.memory
        # up is the second from which the screen in front takes presses, 5.0 for the first screen.
        self.row, self.up, self.sec = screens[0][1], 5.0, 0.0

    def take(self, lines):
        for l in lines:
            if " tap " in l:
                self.press(l)

    def press(self, l):
        button, (screen, _, want, rows, press) = l.split()[-1], self.screens[self.at]
        self.sent.append((screen, button))
        if self.sec < self.up:
            self.wrong.append((self.sec, l))
        elif button.startswith("dpad-"):
            self.row = (self.row + (1 if button == "dpad-down" else -1)) % rows
        elif button != press or want is not None and self.row != want:
            self.wrong.append((self.sec, l, self.row))
        else:
            self.at, self.up = self.at + 1, self.sec + self.TRANSITION
            if self.at < len(self.screens):
                self.row = self.screens[self.at][1]

    def memory(self, address, size):
        """The focused widget is a tab bar whose parent is the list's item, which has the row."""
        if address == self.TAB_ADDRESS:
            return widget({TYPE_WORD: TAB_BAR, PARENT_WORD: self.ROW_ADDRESS})
        return widget({TYPE_WORD: LIST_ROW, ROW_WORD: ROW_HIGH_BITS + self.row})

    def done(self):
        return self.d.s.get("menus_done")

    def play(self, seconds):
        while self.sec < seconds and not self.done():
            self.sec += 0.25
            over = self.at >= len(self.screens)
            reads = {watches.GAME_STATE: watches.CAMPAIGN_STATE if over and self.sec > self.up else watches.MENU_STATE}
            if not over and self.sec >= self.up:
                reads[FIFTH_SCREEN], reads[FIFTH_FOCUS] = self.screens[self.at][0], self.TAB_ADDRESS
            self.d.sample(self.sec, int(TICKS_PER_SECOND * self.sec), reads)
        return self

    def presses(self, screen):
        return [button for s, button in self.sent if s == screen]


class SlowScreens(Screens):
    """Simulate slow menus with frame seconds between frames. Each frame acknowledges at most one tap.
    A row change shows on the next frame. A new screen waits for the transition."""

    TICKS_PER_FRAME = 12        # simulated game ticks per frame, however many seconds the frame takes

    def __init__(self, way, screens, frame):
        Screens.__init__(self, way, screens)
        self.lines, self.queue, self.frame, self.next, self.tick = 0, [], frame, frame, 0
        self.shown, self.most = None, 0             # (what the last frame shows; the most presses that waited at once)
        self.d.send_lines, self.d.made_line = self.queued, 0

    def queued(self, lines):
        for l in lines:
            self.lines += 1
            self.queue.append((self.lines, l))
        self.most = max(self.most, sum(" tap " in l for _, l in self.queue))
        return self.lines

    def one_frame(self):
        """Save the screen and row before processing queued lines through the first tap."""
        over = self.at >= len(self.screens)
        self.shown = None if self.next < self.up else (over, None if over else self.screens[self.at][0], self.row)
        while self.queue:
            self.d.made_line, l = self.queue.pop(0)
            if " tap " in l:
                now, self.sec = self.sec, self.next
                if not over:
                    self.press(l)
                self.sec = now
                break
        self.next, self.tick = self.next + self.frame, self.tick + self.TICKS_PER_FRAME

    def play(self, seconds):
        while self.sec < seconds and not self.done():
            self.sec += 1.0
            while self.next <= self.sec:
                self.one_frame()
            over, screen, row = self.shown or (False, None, None)
            reads = {watches.GAME_STATE: watches.CAMPAIGN_STATE if over else watches.MENU_STATE}
            # Let the driver read the row shown in the last frame, even if a tap has moved the focus.
            live_row = self.row
            if screen is not None:
                reads[FIFTH_SCREEN], reads[FIFTH_FOCUS], self.row = screen, self.TAB_ADDRESS, row
            self.d.sample(self.sec, FIRST_MENU_TICK + self.tick, reads)
            self.row = live_row
        return self


class SharedScreens:
    """Simulate campaign menus for players with separate gamepads. lose lists the presses to ignore, counting from 1.
    frame is the minimum delay in seconds before a tap takes effect. Taps take effect on the first quarter-second
    step after submission that meets the delay. made enables reports of the last line processed.
    asks adds a dialog after the first player names a new profile. more supplies extra driver options.
    way is the driver's menus option. With "kept" in it the players' profiles exist already."""

    TRANSITION = 0.4            # seconds until the next screen takes presses
    CAMPAIGN_DELAY = 11.0       # seconds from pressing A in the lobby to the start of play
    ROW_BASE, BUTTON_BASE = 0x1000, 0x2000
    ROWS = {MAIN_MENU: 6, LEVEL_LIST: 13}       # (every other list has four)

    def __init__(self, way, lose=(), frame=0.0, made=False, asks=False, more=()):
        drive = load_drive()
        self.kept, self.logs, self.wrong, self.sent = "kept" in way, [], [], []
        self.d = drive.Driver(self.take, lambda: "", self.logs.append, opts=drive.parse_opts(["menus=" + way, *more]))
        self.d.memory = self.memory
        self.lose, self.frame, self.made, self.asks = lose, frame, made, asks
        self.waits, self.lines, self.made_to = [], 0, 0
        self.screen, self.row, self.who, self.sec, self.up = TITLE, None, 1, 0.0, 0.0
        # waits holds (earliest due time, line number, line) for each tap. who is the gamepad whose presses
        # the screen's list takes.
        self.players, self.campaign, self.starts_at = set(), False, None
        self.level_row, self.difficulty_row = 0, 1

    def take(self, lines):
        for l in lines:
            self.lines += 1
            if " tap " in l:
                self.waits.append((self.sec + self.frame, self.lines, l))
        return self.lines

    def press(self, l):
        pad, button = int(l.split()[2]) if " pad " in l else 1, l.split()[-1]
        self.sent.append((self.screen, pad, button))
        if len(self.sent) in self.lose:
            return
        if self.sec < self.up:
            self.wrong.append((l, "too early", self.screen))
        elif not self.moves_focus(pad, button):
            to = self.to_the_lobby(pad, button) or self.in_the_lobby(pad, button)
            if to is None:
                self.wrong.append((l, "row %s" % self.row, self.screen))
            elif to:
                self.screen, self.row, self.who = (*to, None, None)[:3]
                self.who, self.up = self.who or 1, self.sec + self.TRANSITION

    def moves_focus(self, pad, button):
        """Move the focus up or down a list or between the lobby's two entries, side by side. Return True if it moves."""
        if self.screen == LOBBY:
            if pad != 1 or button not in ("dpad-left", "dpad-right"):
                return False
            self.row = 1 - self.row
            return True
        if self.row is None or pad != self.who or button not in ("dpad-up", "dpad-down"):
            return False
        self.row = (self.row + (1 if button == "dpad-down" else -1)) % self.ROWS.get(self.screen, 4)
        return True

    def to_the_lobby(self, pad, button):
        """Return the next screen with an optional row and gamepad number, or None for an unhandled press.
        An omitted row means no list focus. The default gamepad is 1."""
        s, turn = self.screen, pad == self.who
        if (s, button) == (TITLE, START):
            return PROFILES, 0
        if (s, button, self.row) == (PROFILES, A, 0) and turn:
            return KEYBOARD, None, pad
        if (s, button, self.row) == (PROFILES, A, 1) and turn and self.kept:
            self.players.add(pad)
            return (MAIN_MENU, 0) if pad == 1 else (SIGN_IN,)
        if (s, button) == (KEYBOARD, START) and turn:
            self.players.add(pad)
            return (NEW_PROFILE, 0, pad) if pad > 1 else (QUESTION if self.asks else MAIN_MENU, 0)
        if (s, button, pad) == (QUESTION, A, 1):
            return MAIN_MENU, 0
        if (s, button, self.row) == (MAIN_MENU, A, 2) or (s, button) == (NEW_PROFILE, B) and turn and pad > 1:
            return (SIGN_IN,)
        if (s, button) == (SIGN_IN, A) and pad not in self.players:
            return PROFILES, 0, pad
        if (s, button, pad) == (SIGN_IN, A, 1) and len(self.players) == self.d.o["players"]:
            return LOBBY, 0
        return None

    def in_the_lobby(self, pad, button):
        """Return (screen, row) for a menu change, () for a delayed game start, or None for an unhandled press."""
        s, row = self.screen, self.row
        if button != A:
            return None
        if s == LOBBY and pad == 1 and row == 1:
            return SETTINGS, 0
        if s == LOBBY and pad == 1 and self.campaign and self.starts_at is None:
            self.starts_at = self.sec + self.CAMPAIGN_DELAY
            return ()
        if s == SETTINGS and row == 3 and not self.campaign:
            self.campaign = True
            return LOBBY, 1
        if s == SETTINGS and row in (0, 1) and self.campaign:
            return ((LEVEL_LIST, 2), (DIFFICULTIES, 1))[row]
        if s == LEVEL_LIST:
            self.level_row = row
            return LOBBY, 1
        if s == DIFFICULTIES:
            self.difficulty_row = row
            return LOBBY, 1
        return None

    def memory(self, address, size):
        """Return the widget bytes the driver reads at this address.
        A list item stores its row number, which is the address minus ROW_BASE.
        The two lobby entries are buttons and carry no row number."""
        if address >= self.BUTTON_BASE:
            return widget({TYPE_WORD: BUTTON})
        return widget({TYPE_WORD: LIST_ROW, ROW_WORD: address - self.ROW_BASE})

    def play(self, most=400.0):
        while self.sec < most and not self.d.s.get("menus_done"):
            self.sec += 0.25
            due = [w for w in self.waits if w[0] <= self.sec]
            self.waits = [w for w in self.waits if w[0] > self.sec]
            for _, self.made_to, l in due:
                self.press(l)
            if self.made:
                self.d.made_line = self.made_to
            playing = self.starts_at is not None and self.sec >= self.starts_at
            base = self.BUTTON_BASE if self.screen == LOBBY else self.ROW_BASE
            focus = 0 if self.row is None else base + self.row
            reads = {watches.GAME_STATE: watches.CAMPAIGN_STATE if playing else watches.MENU_STATE}
            if not playing:
                reads.update({FIFTH_SCREEN: self.screen, FIFTH_FOCUS: focus})
            self.d.press_menus(self.sec, FIRST_MENU_TICK + int(self.sec * TICKS_PER_SECOND), reads)
        return self

    def through(self):
        """Whether the campaign has begun with no press out of place."""
        return bool(self.d.s.get("menus_done")) and not self.wrong
