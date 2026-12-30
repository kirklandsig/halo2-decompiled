"""Find game sources under src/ and headers under both include/ and src/.

Sources and headers have unique file names across folders. Their paths
are relative to the tree root and use forward slashes. Skip src/stubs/
when listing game files. The checker builds those stand-ins separately,
as does game_build.py with --stubs.

ROOT, FUNCTIONS_CSV, retail_xbe_path() and xdk_dir() give the workspace,
inventory, retail image and SDK paths used by the tools.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STUBS = 'src/stubs'
FUNCTIONS_CSV = os.path.join(ROOT, 'config', 'functions.csv')


def retail_xbe_path():
    return os.environ.get('RETAIL_XBE', os.path.join(ROOT, 'orig', 'default.xbe'))


def xdk_dir():
    return os.path.abspath(os.environ.get('XDK_DIR') or os.path.join(ROOT, 'sdk', 'xbox'))


def _walk(top, root):
    """Yield top and each folder under it with the names in it, in the order of the folders' paths."""
    for path, below, names in os.walk(os.path.join(root, top)):
        folder = os.path.relpath(path, root).replace(os.sep, '/')
        below[:] = sorted(name for name in below if f'{folder}/{name}' != STUBS)
        yield folder, names


def _files(tops, ending, root):
    """Return relative paths of files under tops with suffix ending, excluding src/stubs/.

    Sort by file name alone so moving a file between folders preserves the order.
    """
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
