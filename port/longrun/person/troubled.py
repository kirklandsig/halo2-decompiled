"""Combine the player actions for trouble.py's window, gamepad, cutscene, sleep, sound and save tests."""

from person.blocked_saves import BlockedSaves
from person.careful import Careful
from person.closer import Closer
from person.plugs import Plugs
from person.scenes import Scenes
from person.sleeps import Sleeps


class Troubled(Closer, Scenes, Sleeps, BlockedSaves, Plugs, Careful):
    pass
