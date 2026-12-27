"""The ways to each place of rules/places.py, and the window closed there."""

from person import screens
from person.reading import CAMPAIGN
from rules.places import CLOSES, LEVEL


class Closer:
    def close_at(self, place, kept):
        yield from self.to(place, kept)
        if place in LEVEL:
            kept.place = self.place_of()
        self.note("CLOSE at %s: %s" % (place, self.game.seen()))
        yield from self.close_the_window()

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
            yield from self.press("b-button", screens.EDIT)
            self.tap("b-button")                                        # (this one writes the profile)

    def to_shared(self, place, kept):
        """The sign-in, the lobby and a split screen game of two."""
        if place == "sign-in":
            return (yield from self.main_row(2, screens.SIGN_IN))
        if kept.second:
            self.known.add(2)
        yield from self.to_lobby(2)
        kept.second = True
        if place == "maps":
            yield from self.sideways("dpad-right")
            yield from self.press("a-button", screens.SQUAD)
            yield from self.choose(0, screens.MAPS)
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
        """A level that two play on one screen. The game never saves one, so the first player's own campaign must stay as it is."""
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        # A saved campaign adds a resume row above the two-player option.
        yield from self.choose(2 if kept.place else 1, screens.SIGN_IN)
        if kept.second:
            self.known.add(2)
        yield from self.sign_in(2)
        kept.second = True
        self.tap("a-button")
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
