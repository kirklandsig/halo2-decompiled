"""Ways over a level's floors, planned from the player's own map file. The file is only read; where its floors are is
all that is kept of it."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(PORT, "online"))       # menu_fight.py, which reads a structure's collision mesh
GRIDS = os.path.join(os.path.dirname(PORT), "build", "play", "grids")
