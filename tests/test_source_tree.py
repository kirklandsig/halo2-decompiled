"""Test how tools/source_tree.py and tools/build.py find and order sources and headers.

The first three tests use temporary trees to check lookup, link order
and compiler include paths. The rest check src/ and include/ for unique
file names and quoted includes without folder names. They also check
config/source_order.txt and the README tables and links that list the
game's files and folders.
"""
import os
import posixpath
import re

import pytest

import build
import source_tree
from xbe import ROOT

QUOTED_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
FILE_LINK = re.compile(r'\]\(([\w./]+\.(?:cpp|h))\)')


def write(root, *paths):
    for path in paths:
        file = root / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text('')


def test_a_file_is_found_by_its_name_in_any_folder(tmp_path):
    write(tmp_path, 'src/zlib.cpp', 'src/ai/actors/actor.cpp', 'src/stubs/bink.cpp', 'include/ai/actor.h', 'include/base.h')
    root = str(tmp_path)
    assert source_tree.path_of('actor.cpp', root) == 'src/ai/actors/actor.cpp'
    assert source_tree.path_of('actor.h', root) == 'include/ai/actor.h'
    assert source_tree.headers(root) == ['include/ai/actor.h', 'include/base.h']
    for name in ('bink.cpp', 'nowhere.h'):
        with pytest.raises(FileNotFoundError, match=name):
            source_tree.path_of(name, root)


def test_the_folders_leave_the_order_of_the_files_alone(tmp_path):
    names = ['a.cpp', 'a_b.cpp', 'b.cpp', 'c.cpp']
    write(tmp_path / 'flat', *(f'src/{name}' for name in names))
    write(tmp_path / 'divided', 'src/z/a.cpp', 'src/a_b.cpp', 'src/a/b/b.cpp', 'src/a/c.cpp')
    for tree in ('flat', 'divided'):
        root = tmp_path / tree
        assert [os.path.basename(path) for path in source_tree.sources(str(root))] == names
        (root / 'config').mkdir()
        (root / 'config' / 'source_order.txt').write_text('# the order\nc.cpp\na_b.cpp\n')
        assert [os.path.basename(path) for path in build.source_paths(str(root))] == ['c.cpp', 'a_b.cpp', 'a.cpp', 'b.cpp']


def test_the_compiler_looks_into_every_folder(tmp_path):
    write(tmp_path, 'include/base.h', 'include/ui/hud/meter.h', 'include/ai/actor.h', 'src/ai/actor.cpp', 'src/stubs/bink.cpp')
    folders = source_tree.include_folders(str(tmp_path))
    assert folders == ['include', 'include/ai', 'include/ui', 'include/ui/hud', 'src', 'src/ai']
    assert build.include_flags(str(tmp_path)) == [
        word for folder in folders for word in ('/I', os.path.join(str(tmp_path), *folder.split('/')))]


def test_no_two_files_share_a_name():
    # Actor.cpp and actor.cpp share a name on Windows and produce the same object name.
    paths = {}
    for top in ('src', 'include'):
        for folder, _, names in os.walk(os.path.join(ROOT, top)):
            for name in names:
                if name.endswith(('.cpp', '.h')):
                    paths.setdefault(name.lower(), []).append(os.path.relpath(os.path.join(folder, name), ROOT))
    assert [same for same in paths.values() if len(same) > 1] == []


def test_an_include_gives_the_name_alone():
    wrong = []
    for path in source_tree.sources() + source_tree.headers():
        with open(os.path.join(ROOT, path), encoding='utf-8') as f:
            wrong += [f'{path}: {name}' for name in QUOTED_INCLUDE.findall(f.read()) if '/' in name]
    assert wrong == []


def test_the_source_order_lists_each_file_once():
    with open(os.path.join(ROOT, 'config', 'source_order.txt'), encoding='utf-8') as f:
        listed = [line.strip() for line in f if line.strip() and not line.startswith('#')]
    assert len(listed) == len(set(listed))
    assert set(listed) <= set(source_tree.by_name())


def folders_and_files():
    """Group source and header paths by their corresponding src/ folder.

    For example, files in src/ai and include/ai share the key src/ai.
    """
    found = {}
    for path in source_tree.sources() + source_tree.headers():
        found.setdefault('src/' + posixpath.dirname(path).partition('/')[2], []).append(path)
    return {folder.rstrip('/'): files for folder, files in found.items()}


def test_a_folders_readme_lists_each_of_its_files_once():
    """Check that each source folder's README.md lists its .cpp and .h files exactly once.

    Each table row links its files in the first cell, as in src/ai/README.md.
    """
    wrong = []
    for folder, files in folders_and_files().items():
        readme = os.path.join(ROOT, folder, 'README.md')
        with open(readme, encoding='utf-8') as f:
            targets = [target for line in f if line.startswith('|') for target in FILE_LINK.findall(line.split('|')[1])]
        listed = [posixpath.normpath(posixpath.join(folder, target)) for target in targets]
        wrong += [f'{folder}: {name}' for name in sorted(set(files) ^ set(listed))]
        wrong += [f'{folder}: {name} twice' for name in sorted(set(listed)) if listed.count(name) > 1]
    assert wrong == []


def test_the_map_of_the_folders_names_each_of_them():
    maps = ''
    for page in ('src/README.md', 'src/physics_library/README.md'):
        with open(os.path.join(ROOT, page), encoding='utf-8') as f:
            maps += f.read().replace('](', f']({posixpath.dirname(page)}/')
    assert [folder for folder in folders_and_files() if f']({folder}/README.md' not in maps] == []
