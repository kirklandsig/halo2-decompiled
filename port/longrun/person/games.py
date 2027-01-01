"""The player in a game: how it walks, how it begins, plays and leaves a split screen game, and how it quits a campaign level.
The way into a level is in player.py (to_level, in_level and played)."""

from pads import FULL_STICK
from person import screens
from person.hands import GaveUp
from person.reading import CAMPAIGN, MENU, SHARED, player_window

STICK_TOLERANCE = 6000       # Maximum error per axis, exclusive.
MIN_STICK_TICKS = 10         # Below this the game may not have read the sticks yet.


class Games:
    def walk(self, seconds, pads, fire=True):
        """Move both sticks on each gamepad in pads and check the left stick where the pad is present and readable.
        With fire=False the players still jump but do not shoot."""
        end, turn = self.now + seconds, 0
        moves = [(0, 1, 0, 0), (0, 1, .6, 0), (.7, .7, -.4, .1), (0, -1, 0, 0), (-1, 0, .8, -.1), (0, 1, 0, .1)]
        actions = (None, "right-trigger 1" if fire else None, "a-button 0.4")
        while self.now < end and self.game.state != MENU:
            action = actions[turn % len(actions)]
            # Delays are relative to the previous line. Set all sticks at once, then delay only the first press.
            sticks, presses, expected = [], [], []
            for pad in pads:
                left_x, left_y, right_x, right_y = moves[(turn + pad) % len(moves)]
                expected.append((pad, left_x, left_y))
                prefix = self.pad_prefix(pad)
                sticks += ["+0 %sstick left %s %s" % (prefix, left_x, left_y),
                           "+0 %sstick right %s %s" % (prefix, right_x, right_y)]
                if action:
                    delay = 1 if not presses else 0
                    presses.append("+%d %spress %s" % (delay, prefix, action))
            self.say(*(sticks + presses))
            yield from self.wait(1)
            tick = self.game.tick
            yield from self.wait(2)
            for pad, left_x, left_y in expected:
                got = self.game.sticks(pad - 1)
                if self.game.pads[pad - 1] and got and not (
                        abs(got[0] - left_x * FULL_STICK) < STICK_TOLERANCE and
                        abs(got[1] - left_y * FULL_STICK) < STICK_TOLERANCE):
                    if (self.game.tick or 0) - (tick or 0) < MIN_STICK_TICKS:
                        self.note("STILL: hardly a game tick for 2 seconds, so the sticks are not read either")
                    else:
                        self.fault("gamepad %d's stick reads %s where it is at %s %s" % (pad, got[:2], left_x, left_y))
            yield from self.wait(1)
            turn += 1
        self.say(*["+0 %srelease" % self.pad_prefix(pad) for pad in pads])
        yield from self.wait(1)

    def shared_begins(self):
        """Start a split screen game and wait until it passes tick 90.
        Map setup takes the first few ticks, which can last much longer on a busy machine."""
        if self.focus() is not None:
            yield from self.row(0)
        self.tap("a-button")
        if not (yield from self.until(lambda: self.game.state == SHARED and (self.game.tick or 0) > 90, 300)):
            raise GaveUp("the split screen game did not start")

    def record_shared_start(self, pads, place):
        """Start a split screen game, log its players and map, then take the first measurements."""
        yield from self.shared_begins()
        self.note("GAME with players %s on map %s" % (pads, self.game.map))
        yield from self.wait(12)
        self.measure_at(place + " start")

    def shared_game(self, pads, seconds, place):
        """The lobby's start, SECONDS of walking, the game's end by the first player and the way back to the lobby."""
        if not (yield from self.until(lambda: self.shows(screens.LOBBY), 10)):
            raise GaveUp("not in the lobby")
        yield from self.record_shared_start(pads, place)
        yield from self.walk(seconds, pads)
        self.check_settings("in the split screen game")
        self.measure_at(place + " end")
        for pad in pads[1:]:
            yield from self.own_pause(pad, place if pad == pads[-1] else None)
        yield from self.end_shared()

    def own_pause(self, pad, measured):
        """A player's own pause screen in a split screen game, opened and left; MEASURED: the place it is written down as."""
        window = player_window(pad)
        self.tap("start-button", pad)
        if (yield from self.answered(lambda: self.game.screens.get(window) == screens.SHARED_PAUSE, 8)):
            yield from self.wait(1.5)
            if measured:
                self.measure_at("%s pause of player %d" % (measured, pad))
            self.tap("b-button", pad)
            yield from self.until(lambda: window not in self.game.screens, 8)
        elif self.game.state == SHARED:
            self.fault("player %d's start opened no pause screen" % pad)

    def leave_by_pause(self, pause, seconds):
        """Try to choose the row in PAUSE_LEAVE_ROW.
        If the question appears within eight seconds, try to answer yes and wait up to SECONDS for the game to end."""
        state = self.game.state
        yield from self.onto(screens.PAUSE_LEAVE_ROW[pause])
        self.tap("a-button")
        if (yield from self.until(lambda: self.shows(screens.CHOICE), 8)):
            yield from self.wait(1)
            yield from self.onto(0)
            self.tap("a-button")
            yield from self.until(lambda: self.game.state != state, seconds)

    def to_statistics(self):
        """Have the first player end the split screen game. Wait for the statistics screen or the lobby."""
        for _ in range(4):
            if self.game.state != SHARED:
                break
            self.tap("start-button")
            if (yield from self.until(lambda: self.shows(screens.SHARED_PAUSE), 8)):
                yield from self.wait(1.5)
                yield from self.leave_by_pause(screens.SHARED_PAUSE, 25)
        if not (yield from self.until(lambda: self.shows(screens.STATISTICS, screens.LOBBY), 60)):
            raise GaveUp("no statistics after the game")

    def end_shared(self):
        """End the game and return to the lobby. The statistics screen may be skipped."""
        yield from self.to_statistics()
        yield from self.wait(6)
        self.measure_at("statistics")
        for _ in range(4):
            if self.shows(screens.LOBBY):
                break
            self.tap("b-button")
            if (yield from self.until(lambda: self.shows(screens.LOBBY), 12)):
                break
        else:
            raise GaveUp("no lobby after the statistics")
        yield from self.wait(5)

    def quit_campaign(self, way_out=screens.MAIN):
        """Quit from the pause screen, behind which the level must stand still. Wait for WAY_OUT, normally the main
        menu for one player or the title for several. Only solo play saves the campaign to the profile."""
        for _ in range(5):
            if self.game.state != CAMPAIGN:
                break
            if not self.shows(screens.PAUSE):
                self.tap("start-button")
                if not (yield from self.until(lambda: self.shows(screens.PAUSE), 8)):
                    continue
            yield from self.wait(2)
            self.measure_at("campaign pause")
            held = self.game.tick
            yield from self.wait(3)
            if self.game.tick != held:
                self.fault("the game goes on behind the pause screen")
            yield from self.leave_by_pause(screens.PAUSE, 40)
        if not (yield from self.until(lambda: self.shows(way_out), 60)):
            raise GaveUp("screen 0x%x did not come after the campaign" % way_out)
        yield from self.wait(4)
