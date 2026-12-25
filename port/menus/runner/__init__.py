"""The parts of run.py, by subject."""
import os
import sys

MENUS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))         # port/menus
ROOT = os.path.dirname(os.path.dirname(MENUS))
SCRIPTS = os.path.join(MENUS, "scripts")
MENUS_OUT = os.path.join(ROOT, "build", "menus")
GAME_SOURCE = os.path.join(ROOT, "src")
# the programs that start the game: port/play's for Linux, port/winplay's for Windows
PLAY_RUN, PLAY_OUT = os.path.join(ROOT, "port", "play", "run.py"), os.path.join(ROOT, "build", "play")
WINPLAY_RUN, WINPLAY_OUT = os.path.join(ROOT, "port", "winplay", "run.py"), os.path.join(ROOT, "build", "winplay")
PORT_OUT = os.path.join(ROOT, "build", "port")
# port/link.py's options for the game as a player gets it, optimised (port/link/player_folder.py): an unoptimised game
# hides what the optimiser makes of its source, and is slower
PLAYERS_GAME = ("--game-opt=2", "--no-loops")
if os.path.join(ROOT, "port") not in sys.path:
    sys.path.append(os.path.join(ROOT, "port"))         # (for the packages of other folders: winplay and linker)
