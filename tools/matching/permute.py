"""Run a source search with python tools/matching/permute.py VA [options].

Print the best diff and write it only when requested. See docs/DECOMPILING.md.
"""
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from matching.permute.cli import main


if __name__ == '__main__':
    main()
