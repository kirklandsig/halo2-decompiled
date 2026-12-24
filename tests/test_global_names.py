import glob
import os
import re

import address_fields
from global_names import ADDRESSED_GLOBAL, global_address, read_globals, write_globals
from xbe import ROOT


def test_a_table_is_read_back_as_written(tmp_path):
    path = tmp_path / 'globals.csv'
    write_globals({'g_players': 0x4e8c38, 'g_clock': 0x46e6b8}, path)

    assert path.read_text() == 'address,name\n0046e6b8,g_clock\n004e8c38,g_players\n'
    assert read_globals(path) == {'g_players': 0x4e8c38, 'g_clock': 0x46e6b8}


def test_an_address_comes_from_the_table_or_from_the_name():
    table = {'g_players': 0x4e8c38}

    assert global_address('g_players', table) == 0x4e8c38
    assert global_address('g_46e6b8', table) == 0x46e6b8
    assert global_address('g_clock', table) is None


def test_the_table_names_variables_of_the_source_one_row_each():
    lines = open(os.path.join(ROOT, 'config', 'globals.csv'), encoding='utf-8').read().splitlines()
    rows = [line.split(',') for line in lines[1:]]
    words = set()
    for path in glob.glob(os.path.join(ROOT, 'src', '**', '*.cpp'), recursive=True) + \
            glob.glob(os.path.join(ROOT, 'include', '**', '*.h'), recursive=True):
        words.update(re.findall(r'\w+', open(path, encoding='utf-8', errors='replace').read()))

    assert lines[0] == 'address,name'
    assert [r[0] for r in rows] == sorted({r[0] for r in rows})  # in order, no address twice
    assert len({r[1] for r in rows}) == len(rows)
    assert not [name for _, name in rows if name not in words or ADDRESSED_GLOBAL.fullmatch(name)]


def test_an_address_is_found_where_matching_functions_agree():
    refs = {('g_clock', 0x9000, 'a.obj'): [(0x46e6b8, 1, True), (0x46e6b8, 2, True), (0x1, 3, False)],
            ('g_two', 0x9100, 'a.obj'): [(0x46e6c0, 1, True), (0x46e6c4, 2, True)],
            ('g_twin', 0x9200, 'a.obj'): [(0x46e700, 1, True)], ('g_twin', 0x9300, 'b.obj'): [(0x46e710, 1, True)],
            ('g_known', 0x9400, 'a.obj'): [(0x46e720, 1, True)], ('g_46e730', 0x9500, 'a.obj'): [(0x46e730, 1, True)]}

    assert address_fields.found_addresses(refs, {'g_known': 0x46e720}) == [('g_clock', 0x46e6b8)]
