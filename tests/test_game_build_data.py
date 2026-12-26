"""Test the comparison of linked globals and pointer targets with retail.

Run pytest tests/test_game_build_data.py. The tests supply synthetic
images and linker maps and check the report produced by GameData.
"""
import csv
import struct

from game_build_data import GameData, PointerResult, compare_global
from linkmap import LinkMap
from pe import Pe
from xbe import Section


def test_global_bytes_and_unaligned_pointer():
    # A pointer at offset 1 occupies the four middle bytes. Its verdict
    # affects the result separately from the count of unequal bytes.
    ours, theirs = b'xAAAAy', b'xBBBBy'
    assert compare_global(ours, ours, {}) == ('same', 0)
    assert compare_global(ours, theirs, {}) == ('differs', 4)
    assert compare_global(bytes(6), theirs, {}) == ('zero', 6)
    assert compare_global(ours, theirs, {1: PointerResult('name', 'right')}) == ('same', 0)
    assert compare_global(ours, theirs, {1: PointerResult('name', 'wrong')}) == ('differs', 0)
    assert compare_global(ours, theirs, {1: PointerResult('string', 'right')}) == ('pointer unverified', 0)
    assert compare_global(ours, theirs[:-1] + b'z', {1: PointerResult('string', 'right')}) == ('differs', 1)


def image(base, data, fixups=()):
    """Make a one-section Pe from raw bytes. Fixups are virtual addresses."""
    result = Pe.__new__(Pe)
    result.data = data
    result.sections = [Section('', base, len(data), 0, len(data), 0)]
    result.fixups = set(fixups)
    return result


def test_pointer_uses_the_named_offset_or_the_whole_literal():
    symbols = LinkMap('''
 0001:00000000 00000020H .data DATA
 0001:00000000 ?g_10000@@3PADA 00400000 a.obj
 0001:00000010 ??_C@_15test@ 00400010 a.obj
 0001:00000018 ?g_10004@@3HA 00400018 a.obj
''')
    literal = 'ab\0'.encode('utf-16le')
    ours = image(0x400000, bytes(16) + literal + bytes(10))
    retail = image(0x10000, bytes(8) + literal + 'xb\0'.encode('utf-16le'))
    data = GameData(ours, symbols, retail, set(), [], {})
    assert data.pointer(0x400002, 0x10002) == ('name', 'right')
    assert data.pointer(0x400002, 0x10003) == ('name', 'wrong')
    # The next known retail global starts at 0x10004, so offset 5 is outside g_10000.
    assert data.pointer(0x400005, 0x10005) == ('unknown', 'unverified')
    # Both retail literals contain 'b' at offset 2. Only the first matches in full.
    assert data.pointer(0x400012, 0x1000a) == ('string', 'right')
    assert data.pointer(0x400012, 0x10010) == ('string', 'wrong')
    assert data.pointer(0x400010, 0x10013) == ('unknown', 'unverified')


def test_vtable_checks_folded_slot_targets_and_keeps_unplaced_slots_unverified():
    # The linker folds two retail functions into one address, 0x400010.
    # Either retail address is valid in a slot that points there.
    symbols = LinkMap('''
 0001:00000000 00000020H .data DATA
 0001:00000000 ??_7holder@@6B@ 00400000 a.obj
 0001:00000010 ?function_10100@@YAXXZ 00400010 f a.obj
 0001:00000010 ?function_10110@@YAXXZ 00400010 f a.obj
''')
    ours = image(0x400000, bytearray(struct.pack('<II', 0x400010, 0x400010)) + bytes(24),
                 [0x400000, 0x400004])
    retail = image(0x10000, struct.pack('<IIII', 0x10100, 0x10110, 0x10100, 0))
    data = GameData(ours, symbols, retail, {0x10100, 0x10110}, [], {})
    assert data.pointer(0x400000, 0x10000) == ('vtable followed by function', 'right')
    assert data.pointer(0x400004, 0x10008) == ('vtable', 'right')
    assert data.pointer(0x400000, 0x10008) == ('vtable', 'wrong')
    struct.pack_into('<I', ours.data, 4, 0x400018)
    assert data.pointer(0x400000, 0x10000) == ('vtable', 'unverified')


def test_report_measures_extra_copies_and_counts_each_retail_address_once(tmp_path):
    # The two objects define separate copies of the same byte.
    # The third symbol is a C++ reference, so the report skips its storage.
    symbols = LinkMap('''
 0001:00000000 00000010H .data DATA
 0001:00000000 ?g_10000@@3EA 00400000 a.obj
 0001:00000004 ?g_10000@@3EA 00400004 b.obj
 0001:00000008 ?g_10008@@3AAEA 00400008 b.obj
''')
    data = GameData(image(0x400000, b'abcd' + bytes(12)), symbols,
                    image(0x10000, b'a' + bytes(15)), set(), [], {})
    path = tmp_path / 'data.tsv'
    summary = data.write_report(path)
    assert '1 globals, same=1 (1 B)' in summary
    assert 'skipped=1, extra copies=1' in summary
    with path.open() as f:
        rows = list(csv.DictReader(f, delimiter='\t'))
    assert [(r['starting value'], r['extra copy']) for r in rows] == [
        ('same', '0'), ('zero', '1'), ('reference', '0')]


def test_report_finds_a_named_global_by_the_table(tmp_path):
    symbols = LinkMap('''
 0001:00000000 00000010H .data DATA
 0001:00000000 ?g_player_count@@3JA 00400000 a.obj
 0001:00000004 ?g_not_in_the_table@@3JA 00400004 a.obj
''')
    data = GameData(image(0x400000, b'abcd' + bytes(12)), symbols,
                    image(0x10000, b'abce' + bytes(12)), set(), [],
                    {'g_player_count': 0x10000})
    assert data.addresses == {'?g_player_count@@3JA': 0x10000}
    assert '1 globals, same=0 (0 B), differs=1 (4 B)' in data.write_report(tmp_path / 'data.tsv')
