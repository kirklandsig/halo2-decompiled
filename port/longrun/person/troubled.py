"""The player of trouble.py: everything that can happen to a game in a player's PC, one trouble in each file."""

from person.blocked_saves import BlockedSaves
from person.careful import Careful
from person.closer import Closer
from person.scenes import Scenes
from person.sleeps import Sleeps


class Troubled(Closer, Scenes, Sleeps, BlockedSaves, Careful):
    pass
