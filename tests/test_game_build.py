from game_build import unresolved

LINK = '''unknown_0d0690.obj : error LNK2001: unresolved external symbol "void __fastcall function_13450(void)" (?function_13450@@YIXXZ)
unknown_12a1b0.obj : error LNK2001: unresolved external symbol "void __fastcall function_13450(void)" (?function_13450@@YIXXZ)
game_main.obj : error LNK2019: unresolved external symbol _external_routine@8 referenced in function "void __fastcall function_12190(void)" (?function_12190@@YIXXZ)
game.exe : fatal error LNK1120: 2 unresolved externals
'''


def test_unresolved_reads_quoted_and_plain_symbols():
    assert unresolved(LINK) == {
        '?function_13450@@YIXXZ': 'void __fastcall function_13450(void)',
        '_external_routine@8': '_external_routine@8',
    }


def test_unresolved_is_empty_for_a_clean_link():
    assert unresolved('') == {}
