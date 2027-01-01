"""The player's copy of the game, a folder or the image of the disc: which files it has and where each begins. Only read.

files_one_folder_deep finds them for the harness (are there maps, are there films) and for the planner, which reads a level's
map file in place."""
import collections
import glob
import os
import sys

sys.path.append(os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
import xiso_extract  # noqa: E402

# the file on the PC that holds it, the byte at which it begins there, and its length
Place = collections.namedtuple("Place", "path start size")


def files_one_folder_deep(copy):
    """{name below the copy's top, such as "maps/x": its Place} for files one folder deep.
    The folder search skips names starting with a dot. ValueError for an unrecognized disc image."""
    if not os.path.isfile(copy):
        found = glob.glob(os.path.join(glob.escape(copy), "*", "*"))
        return {os.path.relpath(path, copy): Place(path, 0, os.path.getsize(path)) for path in found if os.path.isfile(path)}
    try:
        with open(copy, "rb") as f:
            begin = xiso_extract.find_partition(f)[0]
        entries = xiso_extract.list_entries(copy)
    except (SystemExit, EOFError) as fault:
        raise ValueError("no image of the game's disc that can be read: %s" % fault)
    return {name: Place(copy, begin + sector * xiso_extract.SECTOR, size) for name, size, sector in entries
            if name.count("/") == 1 and not name.endswith("/")}


def has_maps(copy):
    """Return True for a game folder with a directory named maps, or a disc image with a file directly inside maps.
    The directory name on the PC must be maps. In an image any letter case works.
    Return False for a file that is not a disc image or cannot be read."""
    if not os.path.isfile(copy):
        return os.path.isdir(os.path.join(copy, "maps"))
    try:
        return any(name.lower().startswith("maps/") for name in files_one_folder_deep(copy))
    except (OSError, ValueError):
        return False
