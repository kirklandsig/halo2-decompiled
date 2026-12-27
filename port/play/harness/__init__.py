"""Define the play directory, repository root and output directory shared by run.py and its harness modules."""
import os

PLAY = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))          # port/play
ROOT = os.path.dirname(os.path.dirname(PLAY))
PLAY_OUT = os.path.join(ROOT, "build", "play")
