"""Combine the player's controls, menu navigation, gameplay and logs, and check that its profile, settings and campaign
survive a restart on the same drives. Each yield waits for the next reading of the game.
For keyboard tests, translate menu commands from gamepad buttons to keys."""

import struct

from person import screens
from person.games import Games
from person.hands import GaveUp, Hands
from person.menus import Menus
from person.notes import Notes
from person.reading import CAMPAIGN, SLOT_SETTINGS, SLOTS
from rules import progress

# the levels a profile has come to (player_profile_storage.h: a number for each difficulty), and the last ones there are
PROFILE_LEVELS, LAST_LEVELS = SLOT_SETTINGS + 0xec, (805, 801, 705, 701)
LOOK_SPEED_DIRECTION_CHANGE_ROW = 5


class Kept:
    """What the starts of one case hand on to the next, on the same drives."""

    def __init__(self):
        self.player = self.second = False       # whether the first player's profile is made, and a second one's
        self.settings = ()                      # the first player's settings, as words_of writes them: any of these is right
        self.place = None                       # expected resume point (map key, tick)
        self.unsaved = None                     # the particular place carried over without a checkpoint
        self.scene = None                       # True if the scene must resume, "seen" once it has
        self.before, self.newer = {}, None      # file checksums before interruption and the pending resume point


MENU_KEYS = {"a-button": "enter", "b-button": "backspace", "start-button": "escape",
             "dpad-up": "up", "dpad-down": "down", "dpad-left": "left", "dpad-right": "right"}


class Player(Games, Menus, Hands, Notes):
    """The player of one start of the game, RUN (starts/)."""
    at_keyboard = False             # When true, say() sends keys to the window. A gamepad can still send input separately.

    def __init__(self, game, run):
        Notes.__init__(self, game, str(run.folder), run.frame)
        Hands.__init__(self, str(run.folder / "pad.txt"), run.pads)
        self.run = run
        self.known = set()                              # the gamepads whose player has a profile by now
        self.expect = {}                                # {gamepad: the settings its player saved}
        self.lines_said = 0                             # the lines of the window's key script so far
        self.progress = progress.Progress(lambda what: self.note("RULES " + what))
        self.saved = self.saved_at = self.level = None  # (the last: the campaign's map, as Game.map_key has it)

    def look(self, now):
        """One look at the game, which is held against the campaign's rules too."""
        super().look(now)
        if getattr(self.game, "memory", None):
            self.saved, self.saved_at = progress.last_save(self.game.memory)
            self.progress.look(now, self.game.state, self.game.map, self.game.tick, self.saved, self.saved_at)
        if self.game.state == CAMPAIGN:
            self.level = self.game.map_key

    def say(self, *lines):
        """Lines for the gamepad's script; at the keyboard, the same presses as keys for the window's script."""
        if not self.at_keyboard:
            return super().say(*lines)
        with open(self.run.folder / "keys.txt", "a") as f:
            for line in lines:
                for button, name in MENU_KEYS.items():
                    line = line.replace(button, name)
                f.write(line + "\n")
        self.lines_said += len(lines)
        self.note("does " + ", ".join(lines))

    def fault(self, what):
        self.run.faults.append(what)
        super().fault(what)

    def close_the_window(self):
        """Request a window close. Run.over stops the steps after 80 seconds or sooner if the run ends or times out."""
        self.run.close()
        yield from self.wait(90)

    def begin(self, kept):
        """From the title to the main menu, with the player and the settings that an earlier start left."""
        if (yield from self.to_main_menu()) and kept.player:
            self.fault("the player's profile is gone")
        kept.player = True
        now = self.words_of(self.game.slots[0])
        if kept.settings and now not in kept.settings:
            self.fault("the settings are %s, left as %s" % (now, " or ".join(kept.settings)))
        kept.settings = (now,)

    def new_look_speed(self):
        """Move look speed by one row and return to the controller page.
        The slot still shows the saved settings, so calculate the new settings in words_of format.
        Return None if the old speed is unreadable."""
        look, *rest = self.words_of(self.game.slots[0]).split("/")
        yield from self.choose(2, screens.LOOK_SPEED)
        down = (self.focus() or 0) < LOOK_SPEED_DIRECTION_CHANGE_ROW
        self.tap("dpad-down" if down else "dpad-up")
        yield from self.wait(1.5)
        yield from self.take()
        yield from self.wait(1)
        return "/".join([str(int(look) + (1 if down else -1))] + rest) if look.isdigit() else None

    def to_level(self, kept, new=False):
        """Resume the campaign where it was left. Begin one if there is none to resume, or if NEW asks for it."""
        self.keep_place(kept)
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        if kept.place and not new:
            where, tick = kept.place
            # Kept stores a map key across runs. Progress compares the letters assigned in this run.
            saved = kept.place is not kept.unsaved
            self.progress.pending_resume = self.game.letter_for(where), tick, saved
            yield from self.row(0)
        else:
            self.progress.pending_resume = None
            yield from self.to_difficulty(1 if kept.place else 0)       # (the row to resume comes first if there is one)
        self.tap("a-button")

    def to_level_together(self, kept, *pads):
        """Begin a campaign level that the players of the gamepads PADS play beside the first, on one screen."""
        self.keep_place(kept)
        self.progress.pending_resume = None
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        yield from self.choose(2 if kept.place else 1, screens.SIGN_IN)     # (the row to resume comes first if there is one)
        yield from self.sign_in(*pads)
        self.tap("a-button")

    def chosen_level(self, row):
        """Begin the level on ROW of the campaign's list, on the easiest difficulty. The profile is given every level for that."""
        self.game.memory.poke(self.game.memory.at(SLOTS) + PROFILE_LEVELS, struct.pack("<4i", *LAST_LEVELS))
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        yield from self.choose(0, screens.LEVELS, seconds=20)
        yield from self.wait(1)
        yield from self.row(row)
        yield from self.press("a-button", screens.DIFFICULTY, seconds=20)
        yield from self.row(0)
        self.tap("a-button")

    def wait_for_campaign_tick(self, seconds=420):
        """Return whether the campaign reaches a nonzero tick in time. The tick is 0 until a saved level is read back."""
        return (yield from self.until(lambda: self.game.state == CAMPAIGN and self.game.tick, seconds))

    def in_level(self):
        """Wait for a campaign tick and allow four more seconds for the level to start. A scene may still be playing.
        Press A again after 20 seconds without a campaign tick if the difficulty screen is still there."""
        if not (yield from self.wait_for_campaign_tick(20)) and self.shows(screens.DIFFICULTY):
            self.tap("a-button")
        if not (yield from self.wait_for_campaign_tick(400)):
            raise GaveUp("the campaign did not start")
        yield from self.wait(4)

    def played(self, seconds=600):
        """Skip scenes with A and wait for the clock to advance more than 40 ticks with no scene at the last check.
        The count can include ticks from a scene that ends between checks.
        A resumed scene can end before the next level loads. The clock stalls during that gap."""
        end, began = self.now + seconds, None
        while self.now < end and self.game.state == CAMPAIGN:
            tick = self.game.tick or 0
            if self.game.scene:
                self.say("+0 press a-button 1")
            yield from self.wait(6)
            now = self.game.tick or 0
            if self.game.scene or now < tick:
                began = None
                continue
            began = tick if began is None else began        # (a slow machine needs several turns for these ticks)
            if now > began + 40:
                return
        raise GaveUp("no level to play came")

    def leave_level(self, kept):
        """Save and quit, and note in KEPT where the campaign must go on."""
        yield from self.quit_campaign()
        self.keep_place(kept)

    def keep_place(self, kept):
        """If Progress still expects a resume, keep the last campaign map key and the expected tick in KEPT."""
        if self.progress.pending_resume:
            kept.place = self.level, self.progress.pending_resume[1]
            kept.unsaved = None if self.progress.pending_resume[2] else kept.place

    def place_of(self):
        """Where the level goes on if it is left now: its last save, or the very place with no save yet."""
        return self.game.map_key, self.saved_at if self.saved else self.game.tick
