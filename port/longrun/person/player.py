"""Combine the player's controls, menu navigation, gameplay and logs.
Each yield waits for the next reading of the game."""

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
        self.left_at = None         # (map letter, tick) sampled just before asking to save and quit
