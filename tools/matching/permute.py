"""Search for source changes that bring a marked function closer to retail.

Run python tools/matching/permute.py VA [options] with the hexadecimal
address from its @retail marker. The search prints a diff when it improves
the full-build score. Only --write and --write-only-match can update the
source. See docs/DECOMPILING.md.
"""
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from matching.permute.cli import main


if __name__ == '__main__':
    main()
