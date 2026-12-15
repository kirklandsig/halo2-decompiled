import address_fields


def test_summarize_takes_the_base_matching_functions_imply():
    refs = [(0x485600, 0x1000, True), (0x485600, 0x2000, True), (0x485604, 0x3000, True)]
    refs += [(0x8b004851, 0x4000, False)] * 4

    base, agree, matching, others = address_fields.summarize(refs)

    assert (base, agree) == (0x485600, 2)
    assert matching == [(0x485604, 0x3000, True)]
    assert len(others) == 4


def test_summarize_without_a_matching_function():
    assert address_fields.summarize([(1, 0x10, False), (1, 0x20, False), (2, 0x30, False)])[:2] == (1, 2)
