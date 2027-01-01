"""Where the player closes the window or simulates a Windows sign-out in rules/places.py's cases."""

from person import screens
from person.reading import CAMPAIGN
from rules.places import CLOSES, LEVEL


class Closer:
    def close_at(self, place, kept):
        """Go to PLACE and close the window there. KEPT gets where the campaign must go on."""
        yield from self.to(place, kept)
        if place in LEVEL:
            kept.place = self.place_of()
            kept.unsaved = None if self.saved else kept.place
        self.note("CLOSE at %s: %s" % (place, self.game.seen()))
        yield from self.close_the_window()

    def signed_out_at(self, place, kept):
        """Play a level and simulate a Windows sign-out there or at the main menu after saving and leaving.
        Signing out in the level loses all play since the last save on leaving.
        In that case, kept.place still gives the same expected resume point."""
        yield from self.from_title_to_level(kept)
        if place == "main menu":
            yield from self.leave_level(kept)
        self.note("SIGNS OUT at %s: %s" % (place, self.game.seen()))
        self.run.sign_out()
        yield from self.wait(90)

    def to(self, place, kept):
        """The way to PLACE from the program's start."""
        if place in ("title", "players", "name"):
            return (yield from self.before_the_menu(place))
        yield from self.begin(kept)
        yield from self.wait(2)
        if place == "settings":
            yield from self.main_row(-1, screens.SETTINGS)
        elif place in ("controller", "saving"):
            yield from self.settings_changed(place == "saving", kept)
        elif place in ("sign-in", "lobby", "maps") or place in CLOSES["closes-shared"]:
            yield from self.to_shared(place, kept)
        elif place in ("campaign menu", "difficulty"):
            yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
            if place == "difficulty":
                yield from self.to_difficulty()
        elif place == "loading":
            yield from self.to_level(kept)
            yield from self.until(lambda: self.shows(screens.CAMPAIGN_LOADING), 20)
            yield from self.wait(2)
            if self.game.state == CAMPAIGN:
                self.note("the level is there already")
        elif place == "campaign of two":
            yield from self.campaign_of_two(kept)
        elif place == "own scene":
            yield from self.own_scene(2)
        elif place == "past own scene":
            yield from self.past_own_scene(kept, 5)
        elif place in LEVEL:
            yield from self.to_level(kept)
            yield from self.in_the_level(place, kept)
        yield from self.wait(2)

    def before_the_menu(self, place):
        """The title, the list of players, or a new player's name with one letter typed."""
        yield from self.title()
        if place != "title":
            yield from self.press("start-button", (screens.PROFILES, screens.MAIN))
        if place == "name":
            yield from self.press("a-button", screens.KEYBOARD)
            self.tap("dpad-right")
            yield from self.wait(1)
            self.tap("a-button")
        yield from self.wait(2)

    def settings_changed(self, start_saving, kept):
        """Change the look speed. If start_saving is true, also press B to start saving the profile.
        The next run may find either the old settings or the new ones."""
        yield from self.to_controller()
        old = self.words_of(self.game.slots[0])
        kept.settings = old, (yield from self.new_look_speed())         # (either is whole)
        if start_saving:
            yield from self.start_profile_save()

    def to_shared(self, place, kept):
        """The sign-in, the lobby and a split screen game of two."""
        if place == "sign-in":
            return (yield from self.main_row(2, screens.SIGN_IN))
        if kept.second:
            self.known.add(2)
        yield from self.to_lobby(2)
        kept.second = True
        if place == "maps":
            # Leave the list open for the close request. pick() would confirm a map and return to the lobby.
            yield from self.open_lobby_list(0, screens.MAPS)
        elif place == "shared loading":
            self.tap("a-button")
            yield from self.wait(3)
        elif place != "lobby":
            yield from self.shared_begins()
            yield from self.wait(10)
            if place == "shared pause":
                yield from self.press("start-button", screens.SHARED_PAUSE)
            elif place == "statistics":
                yield from self.to_statistics()

    def campaign_of_two(self, kept):
        """Two play on one screen. A cooperative checkpoint must not replace the first player's saved campaign."""
        if kept.second:
            self.known.add(2)
        yield from self.to_level_together(kept, 2)
        kept.second = True
        yield from self.in_level()
        yield from self.played()
        yield from self.walk(12, [1, 2], fire=False)

    def in_the_level(self, place, kept):
        """A level begun or gone on with, played up to PLACE."""
        yield from self.in_level()
        # A save made during the simulated scene can restore its flags on every restart.
        if kept.scene and self.game.scene:
            self.note("the scene goes on where the level was left")
            kept.scene = "seen"
            yield from self.scene(False)
        elif kept.scene is True:
            self.fault("the scene the level was left in is over")
        if place == "scene":
            return
        yield from self.played()                        # (no pause screen in a scene that plays, either)
        yield from self.walk(12, [1], fire=False)
        if place == "scene in the level":
            yield from self.scene(True)
            kept.scene = not self.saved                 # (with no save yet the level keeps this very place)
        elif place in ("pause", "question"):
            yield from self.press("start-button", screens.PAUSE)
            if place == "question":
                yield from self.onto(screens.PAUSE_LEAVE_ROW[screens.PAUSE])
                yield from self.press("a-button", screens.CHOICE)
