"""Paths and build options shared by the menu script runner and its checks."""
import os
import sys

MENUS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))         # port/menus
ROOT = os.path.dirname(os.path.dirname(MENUS))
SCRIPTS = os.path.join(MENUS, "scripts")
MENUS_OUT = os.path.join(ROOT, "build", "menus")
# the programs that start the game: port/play's for Linux, port/winplay's for Windows
PLAY_RUN, PLAY_OUT = os.path.join(ROOT, "port", "play", "run.py"), os.path.join(ROOT, "build", "play")
WINPLAY_RUN, WINPLAY_OUT = os.path.join(ROOT, "port", "winplay", "run.py"), os.path.join(ROOT, "build", "winplay")
PORT_OUT = os.path.join(ROOT, "build", "port")
# Match the player's build (port/link/player_folder.py) so the runs exercise the optimised game code.
PLAYERS_GAME = ("--game-opt=2", "--no-loops")
for folder in (os.path.join(ROOT, "port"), os.path.join(ROOT, "tools")):
    if folder not in sys.path:
        sys.path.append(folder)         # (for the packages of other folders, winplay and linker, and for source_tree)


def run_name(name):
    """The name of a menu path's run and its output folder in either harness."""
    return "menus-" + name
