"""The parts of run.py, by subject."""
import os

PLAY = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))          # port/play
ROOT = os.path.dirname(os.path.dirname(PLAY))
PLAY_OUT = os.path.join(ROOT, "build", "play")
