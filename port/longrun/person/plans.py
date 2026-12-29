"""What an evening is made of: each plan of docs/evening.md, "An evening, played by a program"."""

from person import screens
from person.hands import GaveUp
from person.player import Player
from person.plugs import Plugs
from person.reading import CAMPAIGN


class Plans(Plugs, Player):
    """The player of evening.py, who follows one plan for a whole session.
    A plan always plays its first round. It begins no further round after LENGTH seconds.
    A round can include several games. At the end of the session the player closes the window."""

    def __init__(self, length, game, run):
        super().__init__(game, run)
        self.length = length

    def steps(self, plan, kept):
        """Play PLAN from the title to the window's close. KEPT gets what the next start on the same drives must find."""
        yield from self.part("start", self.begin(kept))
        yield from {"evening": lambda: self.evening(kept), "maps": lambda: self.maps(kept),
                    "four": lambda: self.party(4), "two": lambda: self.party(2),
                    "row4": lambda: self.party(4, minutes=1, games=10),
                    "row2": lambda: self.party(2, minutes=1, games=10),
                    "level4": lambda: self.levels_together(kept, 4), "level2": lambda: self.levels_together(kept, 2)}[plan]()
        yield from self.to_menu()
        kept.settings = (self.words_of(self.game.slots[0]),)
        self.keep_place(kept)
        yield from self.close_the_window()

    def another_round(self):
        """Return whether a plan goes on. It does until its time is over, and always plays one round."""
        return not self.lap or self.now < self.length

    def part(self, name, steps):
        """Run STEPS and try to return to the main menu before the next part.
        A part that gives up is a fault, and the evening goes on with the next one."""
        began, lost = self.now, self.lost
        self.note("BEGIN " + name)
        try:
            yield from steps
            self.note("DONE %s in %.0f s, %d presses lost" % (name, self.now - began, self.lost - lost))
        except GaveUp as e:
            self.measure_at("gave up " + name)
            self.fault("gave up %s: %s" % (name, e))
        try:
            yield from self.to_menu()
        except GaveUp:
            pass

    def evening(self, kept):
        """Rest, change settings, play split screen, play the campaign, leave it and go on with it, round after round.
        In each group of four laps, move the look speed down the list twice and up twice.
        Start a new campaign in the first session of the group's first lap.
        In all other campaign sessions, resume where the player left off or start anew if there is no save."""
        while self.another_round():
            self.lap += 1
            lap = self.lap
            yield from self.part("rest", self.rest(25, "main menu"))
            yield from self.part("settings", self.settings(1 if lap % 4 in (1, 2) else -1, invert=True, shake=True))
            yield from self.part("split screen", self.split_screen(lap, 60))
            self.check_settings("after the split screen game")
            yield from self.part("campaign", self.campaign(kept, lap % 4 == 1, 90))
            self.check_settings("after the campaign")
            yield from self.part("rest", self.rest(25, "main menu again"))
            yield from self.part("campaign continued", self.campaign(kept, False, 60))
        yield from self.part("rest", self.rest(25, "main menu at the end"))
        self.note("END %d laps, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    def split_screen(self, lap, seconds):
        """Play two games with player one. Switch the other player, map and game type between them."""
        first, second = (2, 3) if lap % 2 else (3, 2)
        yield from self.to_lobby(first)
        self.measure_at("lobby")
        yield from self.shared_game([1, first], seconds, "split screen one")
        self.measure_at("lobby after")
        yield from self.leave_lobby(first)
        yield from self.join(second, screens.LOBBY) if second in self.known else self.join_new(second)
        yield from self.pick(0, screens.MAPS, 1)
        yield from self.pick(1, screens.TYPES, 1 if lap % 2 else -1)
        yield from self.shared_game([1, second], seconds, "split screen two")
        yield from self.leave_lobby(second)
        yield from self.press("b-button", screens.SIGN_IN, seconds=25)
        yield from self.press("b-button", screens.MAIN, seconds=25)

    def campaign(self, kept, new, seconds):
        """Resume the campaign, or begin one if NEW, play it for SECONDS, save and leave."""
        yield from self.to_level(kept, new)
        yield from self.in_level()
        yield from self.played()
        yield from self.wait(8)
        self.check_settings("in the campaign")
        self.measure_at("campaign start" if new else "campaign continued")
        yield from self.walk(seconds, [1])
        self.measure_at("campaign end")
        yield from self.leave_level(kept)

    def next_day(self, kept):
        """Check that a start on an evening's drives finds the player, the settings and the campaign as they were left."""
        yield from self.begin(kept)
        yield from self.wait(3)
        self.measure_at("main menu, started again")
        yield from self.campaign(kept, False, 16)
        self.note("END")
        yield from self.close_the_window()

    def maps(self, kept):
        """Begin a new campaign, play it for some seconds and leave it. Then play each split screen map in turn.
        Measure memory back in the lobby after each game."""
        yield from self.part("campaign", self.campaign(kept, True, 8))
        yield from self.to_lobby(2)
        while self.another_round():
            self.lap += 1
            yield from self.shared_game([1, 2], 12, "map %d" % self.lap)
            self.measure_at("lobby after")
            yield from self.pick(0, screens.MAPS, 1)
        self.note("END %d games" % self.lap)

    def party(self, players, minutes=6, games=None):
        """Play split screen games with PLAYERS gamepads and aim for MINUTES minutes of play per game.
        Check the time between 50-second walks, so the last walk can run past the target.
        Normally change maps after each game. Unplug one gamepad at most once, when the session
        is past halfway and the current game has more than 90 seconds left.
        If GAMES is given, play up to that many games on one map with all gamepads connected."""
        pads = list(range(1, players + 1))
        yield from self.to_lobby(*pads[1:])
        skip_pull = games is not None
        while self.lap != games and self.another_round():
            self.lap += 1
            self.measure_at("lobby")
            skip_pull = yield from self.party_game(pads, 60 * minutes, skip_pull)
            for pad in pads:
                if self.game.slots[pad - 1] is None:
                    self.fault("player %d is gone from the lobby after the game" % pad)
            if games is None:
                yield from self.pick(0, screens.MAPS, 1)
        self.measure_at("lobby")
        self.note("END %d games, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    def party_game(self, pads, seconds, skip_pull):
        """Play one game. Skip the unplug test if disabled or already done.
        Return whether subsequent games should skip it."""
        place = "%d players" % len(pads)
        yield from self.record_shared_start(pads, place)
        pulled = yield from self.play_together(pads, seconds, place, None if skip_pull else self.length / 2.0)
        yield from self.end_shared()
        return skip_pull or pulled

    def play_together(self, pads, seconds, place, pull_at):
        """Walk with all PADS in the current game. Check the SECONDS target and game state between 50-second walks.
        If PULL_AT is set and has passed with more than 90 seconds left, try once to unplug a gamepad.
        First wait up to 120 seconds for any scene to end.
        Keep it out for 30 seconds after the wait for the dialog, plus three seconds to check a campaign pause.
        Return whether the player attempted to unplug a gamepad."""
        state, end, pulled = self.game.state, self.now + seconds, False
        while self.now < end and self.game.state == state:
            yield from self.walk(50, pads)
            self.check_settings("in the game of %d" % len(pads))
            self.measure_at(place + " going")
            if pull_at is not None and not pulled and self.now > pull_at and end - self.now > 90:
                pulled = True
                yield from self.until(lambda: not self.game.scene, 120)     # (in a scene the game asks for no gamepad)
                yield from self.pull(pads[-2], "game of %d" % len(pads), True, held=30, pauses=state == CAMPAIGN)
                self.measure_at(place + " after the pull")
                self.note("the sticks after it: %s" % [self.game.sticks(pad - 1) for pad in pads])
        self.measure_at(place + " end")
        return pulled

    def levels_together(self, kept, players, minutes=6):
        """Begin and leave the first player's own campaign. Then, round after round, PLAYERS gamepads play a campaign
        level on one screen and quit it. They aim for MINUTES minutes of play.
        The game saves no cooperative checkpoint to the profile.
        The first player's own campaign must go on as it was left."""
        pads, place = list(range(1, players + 1)), "level of %d" % players
        yield from self.part("campaign", self.campaign(kept, True, 8))
        while self.another_round():
            self.lap += 1
            yield from self.part(place, self.level_together(kept, pads, 60 * minutes, place))
            self.progress.pending_resume = None         # (no cooperative checkpoint to resume from the profile)
            yield from self.part("campaign continued", self.campaign(kept, False, 8))
        self.note("END %d levels, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    def level_together(self, kept, pads, seconds, place):
        """One level with all PADS, from the main menu to the main menu."""
        yield from self.to_level_together(kept, *pads[1:])
        yield from self.in_level()
        yield from self.played()
        self.measure_at(place + " start")
        yield from self.play_together(pads, seconds, place, self.now + seconds / 2.0)
        yield from self.quit_campaign(screens.TITLE)
        yield from self.begin(kept)
