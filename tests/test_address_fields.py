"""Pytest checks how address_fields infers a global's retail address
from references to it and labels globals that share a name.
"""
import address_fields
from linkmap import MapSymbol


def test_summarize_takes_the_base_matching_functions_imply():
    # Each reference gives the implied base, the function's retail address
    # and whether its bytes match. The four nonmatching references outvote
    # the matching ones if the two groups are counted together.
    refs = [(0x485600, 0x1000, True), (0x485600, 0x2000, True), (0x485604, 0x3000, True)]
    refs += [(0x8b004851, 0x4000, False)] * 4

    base, agree, matching, others = address_fields.summarize(refs)

    assert (base, agree) == (0x485600, 2)
    assert matching == [(0x485604, 0x3000, True)]
    assert len(others) == 4


def test_summarize_without_a_matching_function():
    assert address_fields.summarize([(1, 0x10, False), (1, 0x20, False), (2, 0x30, False)])[:2] == (1, 2)


def test_same_named_symbols_of_two_files_stay_apart():
    def symbol(name, va, obj):
        return MapSymbol(name, va, 3, True, obj)  # static symbol in section 3

    a = address_fields.symbol_keys([symbol('?g_state@@3HA', 0x1000, 'a.obj')])
    b = address_fields.symbol_keys([symbol('?g_state@@3HA', 0x2000, 'b.obj'), symbol('?other@@3HA', 0x2000, 'b.obj')])
    alone = address_fields.symbol_keys([symbol('_g_alone', 0x3000, 'a.obj')])

    assert list(address_fields.labels(a + b + alone).values()) == ['g_state (a.obj)', 'g_state (b.obj)', 'g_alone']


def test_labels_add_the_address_when_the_file_is_the_same():
    keys = [('g_state', 0x1000, 'a.obj'), ('g_state', 0x2000, 'a.obj')]

    assert list(address_fields.labels(keys).values()) == ['g_state (a.obj at 0x1000)', 'g_state (a.obj at 0x2000)']
