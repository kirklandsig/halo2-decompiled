"""Test how retail_inlines ranks functions the compiler may have inlined.

Run pytest tests/test_retail_inlines.py. Capstone decodes sample x86
instructions. The ranking tests supply feature counts directly.
"""
from collections import Counter

import pytest

capstone = pytest.importorskip('capstone')

from matching import retail_inlines  # noqa: E402


def features(code, va=0x1000):
    """Count features in 32-bit x86 bytes starting at virtual address va."""
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    return retail_inlines.features(md, bytes(code), va)


def test_features_name_fields_globals_constants_and_calls():
    code = [0x8B, 0x41, 0x10,  # mov eax, [ecx + 0x10]
            0xA1, 0x78, 0x56, 0x34, 0x12,  # mov eax, [0x12345678]
            0x8B, 0x44, 0x81, 0x20,  # mov eax, [ecx + eax * 4 + 0x20]
            0x8B, 0x44, 0x24, 0x08,  # mov eax, [esp + 8]: the stack, left out
            0x83, 0xF8, 0x05,  # cmp eax, 5
            0x83, 0xC4, 0x10,  # add esp, 0x10: the stack, left out
            0x6A, 0x07,  # push 7
            0x6A, 0x01,  # push 1: the scanner skips pushed constants below 3
            0xE8, 0x00, 0x01, 0x00, 0x00,  # call 0x111f (the next instruction, + 0x100)
            0xC3]
    assert features(code) == Counter({'field 0x10': 1, 'global 0x12345678': 1, 'field 0x20': 1, 'constant 0x5': 1,
                                      'constant 0x7': 1, 'call 0x111f': 1})


def rows(**calls):
    """Build four inventory rows. Each keyword maps a hex address to its calls column."""
    out = {}
    for va in (0x1000, 0x2000, 0x3000, 0x4000):
        out[va] = {'owner': 'game', 'size': '64', 'calls': calls.get(hex(va), ''), 'source': '', 'status': 'matched'}
    return out


def test_rank_puts_the_function_whose_features_the_target_holds_first():
    found = {
        0x1000: Counter({'field 0x10': 1, 'field 0x14': 1, 'global 0x5000': 1, 'constant 0x77': 1, 'field 0x40': 1}),
        0x2000: Counter({'field 0x10': 1, 'field 0x14': 1, 'global 0x5000': 1, 'constant 0x77': 1}),  # all in 0x1000
        0x3000: Counter({'field 0x10': 1, 'field 0x88': 1, 'global 0x6000': 1, 'constant 0x99': 1}),  # one of four
        0x4000: Counter({'field 0xc0': 1, 'field 0xc4': 1, 'global 0x7000': 1, 'constant 0x55': 1}),  # none
    }
    # With 80 extra functions, even a feature shared by three stays below
    # the 5% cutoff. Each filler has too few features to rank.
    found.update({0x10000 + k: Counter({f'filler {k}': 1}) for k in range(80)})
    table = rows()
    table.update({0x10000 + k: {'owner': 'game', 'size': '64', 'calls': ''} for k in range(80)})
    # Each result holds score, coverage, total weight, address, hits and misses.
    ranked = retail_inlines.rank(0x1000, table, found)
    assert [r[3] for r in ranked[:3]] == [0x2000, 0x3000, 0x4000]
    assert ranked[0][1] == pytest.approx(1.0) and ranked[2][1] == 0
    assert ranked[1][5] == ['constant 0x99', 'field 0x88', 'global 0x6000']


def test_rank_leaves_out_what_the_target_calls():
    found = {0x1000: Counter({'field 0x10': 1, 'field 0x14': 1, 'global 0x5000': 1, 'constant 0x77': 1}),
             0x2000: Counter({'field 0x10': 1, 'field 0x14': 1, 'global 0x5000': 1, 'constant 0x77': 1})}
    found.update({0x10000 + k: Counter({f'filler {k}': 1}) for k in range(80)})
    table = rows(**{'0x1000': '00002000'})
    table.update({0x10000 + k: {'owner': 'game', 'size': '64', 'calls': ''} for k in range(80)})
    assert all(r[3] != 0x2000 for r in retail_inlines.rank(0x1000, table, found))
