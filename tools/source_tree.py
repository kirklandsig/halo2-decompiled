"""Find the game's files: the sources under src/ and the headers under include/.

Both are divided into folders by subject. No two files share a name, so a file
is asked for by its name alone, whatever folder it is in. Every path here
starts at the tree's root and has forward slashes. src/stubs/ holds stand-ins
for code outside the game and is left out. The checker builds them, as does
game_build.py with --stubs.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STUBS = 'src/stubs'


def _walk(top, root):
    """Yield top and each folder under it with the names in it, in the order of the folders' paths."""
    for path, below, names in os.walk(os.path.join(root, top)):
        folder = os.path.relpath(path, root).replace(os.sep, '/')
        below[:] = sorted(name for name in below if f'{folder}/{name}' != STUBS)
        yield folder, names


def _files(tops, ending, root):
    """Sort by name alone, so that moving a file to another folder leaves the order as it is."""
    found = [f'{folder}/{name}' for top in tops for folder, names in _walk(top, root)
             for name in names if name.endswith(ending)]
    return sorted(found, key=os.path.basename)


def sources(root=ROOT):
    """Every .cpp file of the game, sorted by name."""
    return _files(['src'], '.cpp', root)


def headers(root=ROOT):
    """Every header of the game, sorted by name."""
    return _files(['include', 'src'], '.h', root)


def by_name(root=ROOT):
    """Map the name of each source and header to its path."""
    return {os.path.basename(path): path for path in sources(root) + headers(root)}


def path_of(name, root=ROOT):
    """Return the path of the source or header with this name."""
    path = by_name(root).get(name)
    if path is None:
        raise FileNotFoundError(f'no file under src/ or include/ is named {name}')
    return path


def include_folders(root=ROOT):
    """The folders where a compiler looks for the files that others include by name."""
    return [folder for top in ('include', 'src') for folder, _ in _walk(top, root)]


def is_source(path):
    """Whether a path from the tree's root starts with src/ but not src/stubs/."""
    return path.startswith('src/') and not path.startswith(STUBS + '/')
