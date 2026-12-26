"""Plan routes over a level's floors from the player's map file. Read the map without changing it.
The saved grids record floor heights and solid layers."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(PORT, "online"))       # menu_fight.py, which reads a structure's collision mesh
GRIDS = os.path.join(os.path.dirname(PORT), "build", "play", "grids")
