"""The person at the gamepads, who knows the game's screens. Its steps are generators: every yield is one look at the game."""

from person.games import Games
from person.hands import Hands
from person.menus import Menus
from person.notes import Notes


class Player(Games, Menus, Hands, Notes):
    def __init__(self, game, pad_file, folder, gamepads=None):
        Notes.__init__(self, game, folder)
        Hands.__init__(self, pad_file, gamepads)
        self.known = set()          # the gamepads whose player has a profile by now
        self.expect = {}            # {gamepad: the settings its player saved}
        self.left_at = None         # (map, tick) of the campaign as it was left last
