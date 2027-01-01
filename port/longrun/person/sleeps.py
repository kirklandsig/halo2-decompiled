"""Simulate PC sleep and the loss and return of a sound card while the game runs."""

from person import screens
from rules.troubles import RATE, judge_card, judge_sleep

MAX_GAME_SECONDS_DURING_SLEEP = 8


class Sleeps:
    def sleeps(self, kept):
        """Simulate PC sleep in the menus, during a campaign start, in a level and in a split screen game."""
        yield from self.begin(kept)
        yield from self.wait(3)
        yield from self.sleep("main menu")
        yield from self.to_level(kept)
        yield from self.until(lambda: self.shows(screens.CAMPAIGN_LOADING), 20)
        yield from self.wait(2)
        yield from self.sleep("loading screen", loading=True)
        yield from self.in_level()
        yield from self.sleep("opening scene")
        yield from self.played()
        self.say("+0 stick left 0 1")
        yield from self.wait(1)
        yield from self.sleep("level")
        self.say("+0 release")
        yield from self.press("start-button", screens.PAUSE)
        yield from self.wait(1)
        yield from self.sleep("pause screen", stands=True)
        self.tap("b-button")
        yield from self.until(lambda: not self.shows(screens.PAUSE), 8)
        yield from self.wait(1)
        yield from self.quit_campaign()
        yield from self.to_lobby(2)
        yield from self.shared_begins()
        yield from self.wait(10)
        yield from self.sleep("shared game")
        self.note("END of the sleeps")
        yield from self.close_the_window()

    def report(self, words):
        """Record the same measurements in the event log and the case summary."""
        self.note(words)
        self.run.told.append(words)

    def sleep(self, place, stands=False, loading=False):
        """Check ticks across sleep and record them again eight seconds after waking.
        STANDS expects a paused level. LOADING skips the checks on the game's pace and state after waking."""
        state = self.game.state
        heard = self.game.sounds()[0]
        before = self.game.tick
        self.run.sleep(self)
        yield
        woke, tick = self.now, self.game.tick
        if tick is not None and before is not None and tick - before > RATE * MAX_GAME_SECONDS_DURING_SLEEP:
            self.fault("%s: %d ticks went by in the sleep" % (place, tick - before))
        yield from self.wait(8)
        words = "SLEPT at %s: ticks %s before, %s at the waking, %s after %.1f s; %s sounds before, %s after" % (
            place, before, tick, self.game.tick, self.now - woke, heard, self.game.sounds()[0])
        self.report(words)
        if not (stands or loading):
            for fault in judge_sleep(place, tick, self.game.tick, self.now - woke, state, self.game.state):
                self.fault(fault)
        elif stands and self.game.tick != tick:
            self.fault("%s: the level goes on behind it" % place)

    def card(self, kept):
        """The sound card gone in a level and back, once for each of the run's cards."""
        yield from self.begin(kept)
        yield from self.to_level(kept)
        yield from self.in_level()
        yield from self.played()
        for wait, speakers in self.run.cards:
            yield from self.card_gone(wait, speakers)
        yield from self.close_the_window()

    def ticks_a_second(self, seconds):
        """The game's pace over the next SECONDS."""
        tick, began = self.game.tick or 0, self.now
        yield from self.wait(seconds)
        return ((self.game.tick or 0) - tick) / (self.now - began)

    def card_gone(self, seconds, speakers):
        """Remove the card for SECONDS and restore it with the SPEAKERS layout.
        An empty string keeps the same layout. For the Linux program SPEAKERS is a channel map ("1,2,3,7,5,6").
        For the Windows program it is the number of channels and their hexadecimal mask ("6:3f")."""
        usual = yield from self.ticks_a_second(4)
        before = self.game.sounds()[0]
        self.run.ask("%d %s\n" % (seconds * 1000, speakers))
        ticks = yield from self.ticks_a_second(seconds)
        yield from self.wait(8)
        after = self.game.sounds()[0]
        count = speakers.split(":")[0] if ":" in speakers else len(speakers.split(","))
        words = \
          "CARD gone for %d s, back with %s: %.1f ticks a second meanwhile, %.1f before; %d sounds before, %d after" % (
              seconds, "%s speakers" % count if speakers else "the same speakers", ticks, usual, before, after)
        self.report(words)
        for fault in judge_card(ticks, before, after, self.run.lines()):
            self.fault(fault)
