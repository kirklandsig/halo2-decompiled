"""What an evening is made of: each plan of docs/evening.md, "An evening, played by a program"."""

import os

from person import screens
from person.hands import GaveUp
from person.reading import SHARED


class Plans:
    """The plans that evening.py's player follows to play games and check what survives a restart."""
    def rest(self, seconds, place):
        yield from self.wait(seconds)
        self.stop(place)

    def part(self, name, steps):
        """Run STEPS, log any GaveUp from them and try to return to the main menu before the next part."""
        began, lost = self.now, self.lost
        self.note("BEGIN " + name)
        try:
            yield from steps
            self.note("DONE %s in %.0f s, %d presses lost" % (name, self.now - began, self.lost - lost))
        except GaveUp as e:
            self.stop("gave up " + name)
            self.note("GAVE UP %s: %s" % (name, e))
        try:
            yield from self.to_menu()
        except GaveUp:
            pass

    def evening(self):
        yield from self.part("start", self.start())
        while self.now < self.length:
            self.lap += 1
            lap = self.lap
            yield from self.part("rest", self.rest(25, "main menu"))
            yield from self.part("settings", self.settings(1 if lap % 4 in (1, 2) else -1, True, True))
            yield from self.part("split screen", self.split_screen(lap, 60))
            self.check_settings("after the split screen game")
            yield from self.part("campaign", self.campaign(lap % 4 == 1, 90))
            self.check_settings("after the campaign")
            yield from self.part("rest", self.rest(25, "main menu again"))
            yield from self.part("campaign continued", self.campaign(False, 60))
        yield from self.part("rest", self.rest(25, "main menu at the end"))
        self.note("END %d laps, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    def split_screen(self, lap, seconds):
        """Play two rounds with player one. Switch the other player, map and game type between rounds."""
        first, second = (2, 3) if lap % 2 else (3, 2)
        yield from self.to_lobby(first)
        self.stop("lobby")
        yield from self.shared_game([1, first], seconds, "split screen one")
        self.stop("lobby after")
        yield from self.leave_lobby(first)
        yield from self.join(second, screens.LOBBY) if second in self.known else self.join_new(second)
        yield from self.pick(0, screens.MAPS, 1)
        yield from self.pick(1, screens.TYPES, 1 if lap % 2 else -1)
        yield from self.shared_game([1, second], seconds, "split screen two")
        yield from self.leave_lobby(second)
        yield from self.press("b-button", screens.SIGN_IN, seconds=25)
        yield from self.press("b-button", screens.MAIN, seconds=25)

    def again(self, before):
        """Check that a restart finds the saved player, settings and campaign map.
        BEFORE is the previous evening's output folder, which contains kept.tsv."""
        with open(os.path.join(before, "kept.tsv")) as f:
            settings, key, tick = f.read().split("\n")[0].split("\t")
        yield from self.title()
        yield from self.press("start-button", (screens.PROFILES, screens.MAIN))
        yield from self.wait(2)
        self.stop("the saved players")
        self.tap("a-button")
        yield from self.until(lambda: self.shows(screens.KEYBOARD) or not self.shows(screens.PROFILES), 20)
        if self.shows(screens.KEYBOARD):
            self.note("FAULT the list of players begins with a new one: is the saved one lost?")
            yield from self.press("start-button", (screens.MAIN,), seconds=25)
        yield from self.until(lambda: self.shows(screens.MAIN), 20)
        yield from self.wait(3)
        self.stop("main menu, started again")
        now = self.words_of(self.game.slots[0])
        self.note("AGAIN settings %s, left as %s" % (now, settings))
        if now != settings:
            self.note("FAULT the settings are not the ones saved")
        yield from self.campaign_again(key, tick)
        self.note("END")

    def campaign_again(self, key, tick):
        """Resume the campaign, check its map against KEY and log the starting tick alongside TICK."""
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        self.stop("campaign menu, started again")
        yield from self.row(0)
        self.tap("a-button")
        yield from self.campaign_begins()
        self.note("AGAIN the campaign from tick %s, left at %s; the same map: %s" % (
            self.game.tick, tick, "not known" if key == "-" else self.game.map_key == key))
        if key not in ("-", self.game.map_key):
            self.note("FAULT the campaign did not go on where it was left")
        yield from self.wait(8)
        self.stop("campaign, started again")
        yield from self.walk(16, [1])
        yield from self.quit_campaign()

    def maps(self):
        """Leave the campaign, then play each split screen map in turn.
        Measure memory back in the lobby after each game."""
        yield from self.part("start", self.start())
        yield from self.part("campaign", self.campaign(True, 8))
        yield from self.to_lobby(2)
        while self.now < self.length:
            self.lap += 1
            yield from self.shared_game([1, 2], 12, "map %d" % self.lap)
            self.stop("lobby after")
            yield from self.pick(0, screens.MAPS, 1)
        self.note("END %d games" % self.lap)

    def party(self, players, minutes=6, games=None):
        """Play split screen games of MINUTES minutes with PLAYERS gamepads.
        Normally change maps each game and unplug one gamepad once in the second half of the session.
        If GAMES is given, play up to that many games on one map with all gamepads connected."""
        yield from self.part("start", self.start())
        pads = list(range(1, players + 1))
        yield from self.to_lobby(*pads[1:])
        skip_pull = games is not None
        while self.now < self.length and self.lap != games:
            self.lap += 1
            self.stop("lobby")
            skip_pull = yield from self.party_game(pads, 60 * minutes, skip_pull)
            for pad in pads:
                if self.game.slots[pad - 1] is None:
                    self.note("FAULT player %d is gone from the lobby after the game" % pad)
            if games is None:
                yield from self.pick(0, screens.MAPS, 1)
        self.stop("lobby")
        self.note("END %d games, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    def party_game(self, pads, seconds, skip_pull):
        """Play one game. Skip the unplug test if disabled or already done.
        Return whether subsequent games should skip it."""
        place = "%d players" % len(pads)
        yield from self.shared_begins()
        self.note("GAME with players %s on map %s" % (pads, self.game.map))
        yield from self.wait(12)
        self.stop(place + " start")
        end = self.now + seconds
        while self.now < end and self.game.state == SHARED:
            yield from self.walk(50, pads)
            self.check_settings("in the split screen game")
            self.stop(place + " going")
            if not skip_pull and self.now > self.length / 2.0 and end - self.now > 90:
                skip_pull = True
                yield from self.pull(pads[-2], "game of %d" % len(pads), True, held=30)
                self.stop(place + " after the pull")
                self.note("the sticks after it: %s" % [self.game.sticks(pad - 1) for pad in pads])
        self.stop(place + " end")
        yield from self.end_shared()
        return skip_pull
