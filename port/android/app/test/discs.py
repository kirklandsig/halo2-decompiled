"""Write the made-up disc images for DiscTest.java into a folder: discs.py FOLDER.

port/test_discs.py makes them. Beside each image that the app has to refuse lies a text file with words that the
sentence for the player must have, the same as on a PC (port/link/first_start_test.py)."""

import os
from pathlib import Path
import sys

sys.dont_write_bytecode = True
sys.path.append(str(Path(__file__).resolve().parents[3]))
import test_discs  # noqa: E402  (port/test_discs.py)

folder = Path(sys.argv[1])
folder.mkdir()
files = test_discs.game_files()
test_discs.make_folder(folder / "files", test_discs.taken(files))
test_discs.make_image(folder / "whole.iso", files, test_discs.WHOLE_DISC)
test_discs.make_image(folder / "filmless.iso", {name: data for name, data in files.items() if "bink" not in name})


def refused(name, words, data=b"", held=None, cut=None):
    """Write NAME.iso, which the game cannot play from, and NAME.txt with the words that the app must say about it.

    The file has the bytes of data. With held or cut it is a disc image instead: of the files in held, or else of the
    whole made-up game. cut is the length in bytes that is left of it."""
    path = folder / (name + ".iso")
    if held is None and cut is None:
        path.write_bytes(data)
    else:
        test_discs.make_image(path, held or files)
    if cut:
        os.truncate(path, cut)
    (folder / (name + ".txt")).write_text(words)


refused("cut", "cut.iso cannot be used: it is cut short", cut=200 * test_discs.SECTOR)
refused("empty", "empty.iso is empty. Copy it again")
refused("packed", "packed.iso is a packed file. Unpack it first", b"PK\3\4" + bytes(90000))
refused("small", "small.iso is a disc image that was made smaller", b"CISO" + bytes(90000))
# The mark in sector 16 is the one of the disc's film part.
refused("films", "reads only the small film part", bytes(16 * test_discs.SECTOR) + b"\1CD001\1" + bytes(90000))
refused("words", "words.iso is no image of an Xbox disc.", b"words " * 9000)
refused("build", "another build of the game (01.02.03.4567)",
        held=dict(files, **{"maps/mainmenu.map": test_discs.made_map(3000, 2, build=b"01.02.03.4567")}))
refused("other", "it is not the disc of Halo 2 for the Xbox: maps/mainmenu.map is not in it",
        held={"default.xbe": b"XBEH", "maps/a.map": files["maps/a.map"]})
