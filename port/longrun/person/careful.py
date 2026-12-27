"""Check that the player's profile, settings and campaign survive a restart on the same drives.
For keyboard tests, translate menu commands from gamepad buttons to keys."""

import struct

from person import screens
from person.hands import GaveUp
from person.player import Player
from person.reading import CAMPAIGN, SLOT_SETTINGS, SLOTS
from rules import progress

# the levels a profile has come to (include/player_profile_storage.h: a number for each difficulty), and the last ones there are
PROFILE_LEVELS, LAST_LEVELS = SLOT_SETTINGS + 0xec, (805, 801, 705, 701)
LOOK_SPEED_DIRECTION_CHANGE_ROW = 5


class Kept:
    """What the starts of one case hand on to the next, on the same drives."""

    def __init__(self):
        self.player = self.second = False       # whether the first player's profile is made, and a second one's
        self.settings = ()                      # the first player's settings, as words_of writes them: any of these is right
        self.place = None                       # expected resume point (map key, tick)
        self.scene = None                       # True if the scene must resume, "seen" once it has
        self.before, self.newer = {}, None      # file checksums before interruption and the pending resume point


# Translate the gamepad buttons in the menu scripts to keys.
MENU_KEYS = {"a-button": "enter", "b-button": "backspace", "start-button": "escape",
             "dpad-up": "up", "dpad-down": "down", "dpad-left": "left", "dpad-right": "right"}


class Careful(Player):
    """A player that checks the profile, settings and campaign progress across starts of the game."""
    at_keyboard = False             # whether the player uses the window's keyboard and no gamepad

    def __init__(self, game, run):
        super().__init__(game, str(run.folder / "pad.txt"), str(run.folder), run.pads)
        self.run = run
        self.lines_said = 0                             # the lines of the window's key script so far
        self.progress = progress.Progress(lambda what: self.note("RULES " + what))
        self.saved = self.saved_at = self.level = None  # (the last: the campaign's map, as Game.map_key has it)

    def look(self, now):
        super().look(now)
        if getattr(self.game, "memory", None):
            self.saved, self.saved_at = progress.last_save(self.game.memory)
            self.progress.look(now, self.game.state, self.game.map, self.game.tick, self.saved, self.saved_at)
        if self.game.state == CAMPAIGN:
            self.level = self.game.map_key

    def say(self, *lines):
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
        """Request a window close and give the program up to 90 seconds to exit."""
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

    def to_level(self, kept):
        """The campaign begun, or gone on with when an earlier start left it."""
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        if kept.place:
            where, tick = kept.place
            # Kept stores a map key across runs. Progress compares the letters assigned in this run.
            self.progress.pending_resume = self.game.letter_for(where), tick, True
            yield from self.row(0)
        else:
            yield from self.to_difficulty()
        self.tap("a-button")

    def chosen_level(self, row):
        """The level on ROW of the campaign's list, on the easiest difficulty. The profile is given every level for that."""
        self.game.memory.poke(self.game.memory.at(SLOTS) + PROFILE_LEVELS, struct.pack("<4i", *LAST_LEVELS))
        yield from self.main_row(0, screens.CAMPAIGN_OPTIONS)
        yield from self.choose(0, screens.LEVELS, seconds=20)
        yield from self.wait(1)
        yield from self.row(row)
        yield from self.press("a-button", screens.DIFFICULTY, seconds=20)
        yield from self.row(0)
        self.tap("a-button")

    def wait_for_campaign_tick(self):
        """Return whether the campaign reaches a nonzero tick within seven minutes."""
        return (yield from self.until(lambda: self.game.state == CAMPAIGN and self.game.tick, 420))

    def in_level(self):
        """Wait for a campaign tick and allow four more seconds for the level to start. A scene may still be playing."""
        if not (yield from self.wait_for_campaign_tick()):
            raise GaveUp("the campaign did not start")
        yield from self.wait(4)

    def played(self, seconds=600):
        """Skip scenes with A and wait for more than 40 ticks of play.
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

    def place_of(self):
        """Where the level goes on if it is left now: its last save, or the very place with no save yet."""
        return self.game.map_key, self.saved_at if self.saved else self.game.tick
