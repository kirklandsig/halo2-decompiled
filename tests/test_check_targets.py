"""Test how the checker resolves symbols and compares address fields with retail.

Run pytest tests/test_check_targets.py from the repository root. The maps and
code are synthetic. By default, Targets reads config/globals.csv.
"""
import pytest

from check import check_function
from check_targets import (Identity, StandinCalls, Targets, extract, function_targets, index_scale,
                           literal_size, resolve, settle_statuses, settle_targets, targets_summary)
from image_samples import HI, LO, JUMP_TABLE_FIELDS, _jump_table_function
from linkmap import LinkMap
from standins import Marked


MAP = """ Preferred load address is 00400000
 0001:00000000 00000100H .text                   CODE
 0001:00000000       ?f@@YIXH@Z                 00401000 f   a.obj
 0001:00000040       ?f@@YIXM@Z                 00401040 f   a.obj
 0001:00000080       ?g@@YIXXZ                  00401080 f   a.obj
"""


def marked(name):
    return Marked('src/a.cpp', 0x1000, name, 'void', [])


def test_resolve_symbol():
    assert resolve(LinkMap(MAP), marked('g')).va == 0x401080


def test_resolve_vcall_thunk_by_its_vtable_offset():
    # MSVC encodes the vtable offset 0x5c as FM@ in the thunk's name.
    linkmap = LinkMap(MAP + ' 0001:000000c0       ??_9@$BFM@AE               004010c0 f i a.obj\n')
    assert resolve(linkmap, Marked('src/a.cpp', 0x234c5f, "`vcall'{0x5c}", '', [], kind='vcall')).va == 0x4010c0


def test_resolve_symbol_ambiguous():
    with pytest.raises(SystemExit) as e:
        resolve(LinkMap(MAP), marked('f'))
    assert '?f@@YIXH@Z' in str(e.value) and '?f@@YIXM@Z' in str(e.value)


def test_resolve_symbol_missing_is_none():
    # folded into an identical function or dropped: reported as todo, not fatal
    assert resolve(LinkMap(MAP), marked('h')) is None


def test_extract_strips_fill_after_retail_length():
    assert extract(bytes.fromhex('c3cccccc'), bytes.fromhex('c3')) == bytes.fromhex('c3')


def test_extract_keeps_real_cc_bytes():
    # In eb cc the first cc is the displacement of a short jump. The rest is fill.
    assert extract(bytes.fromhex('ebcccccc'), bytes.fromhex('ebcc')) == bytes.fromhex('ebcc')


IDENT_MAP = """ Preferred load address is 00400000
 0001:00000000 00000300H .text                   CODE
 0001:00000000       ?caller@@YAXXZ             00401000 f   a.obj
 0001:00000100       ?crc32_add_bytes@@YIXPAK@Z 00401100 f   a.obj
 0001:00000200       _strncmp                   00401200 f   libcmt:strncmp.obj
"""
CALL_START = 0x401000
CALLEE = Marked('src/a.cpp', 0x2100, 'crc32_add_bytes', 'void', ['unsigned long *'])


def call_to(base, target):
    """Return the bytes of a call to target followed by a return.
    The displacement is relative to the end of the five-byte call at base.
    """
    return bytes.fromhex('e8') + ((target - (base + 5)) & 0xFFFFFFFF).to_bytes(4, 'little') + bytes.fromhex('c3')


def run_call(retail_target, markers=(CALLEE,), rows=None, our_target=0x401100):
    """Compare calls to our_target and retail_target using the supplied markers
    and retail function rows. Return check_function's result. A wrong target
    gives a first difference of 1, the offset of the call's displacement.
    """
    identity = Identity(LinkMap(IDENT_MAP), rows or {}, list(markers))
    return check_function(call_to(CALL_START, our_target), CALL_START, call_to(0x1000, retail_target), 0x1000,
                          set(), {CALL_START + 1}, LO, HI, identity)


def test_call_to_a_marked_callee_matches_when_retail_targets_its_address():
    assert run_call(0x2100)[:2] == ('matched', None)


def test_call_to_a_marked_callee_with_the_wrong_address_differs_at_the_call_field():
    assert run_call(0x2200)[1] == 1


def test_call_to_a_marked_retail_function_must_reach_its_symbol():
    # retail calls 0x2100, which src/ claims; ours calls something else
    assert run_call(0x2100, our_target=0x401200)[1] == 1


def test_call_to_a_library_function_matches_by_plain_name():
    rows = {0x2200: {'name': '_strncmp'}}
    assert run_call(0x2200, markers=(), rows=rows, our_target=0x401200)[:2] == ('matched', None)


def test_call_to_a_library_function_with_another_name_differs():
    rows = {0x2200: {'name': '_strcmp'}}
    assert run_call(0x2200, markers=(), rows=rows, our_target=0x401200)[1] == 1


def test_call_to_an_aliased_library_function_matches():
    # The checker strips leading underscores and treats chkstk and alloca_probe as aliases.
    alias_map = IDENT_MAP.replace('_strncmp                  ', '__chkstk                  ')
    identity = Identity(LinkMap(alias_map), {0x2200: {'name': '__alloca_probe'}}, [])
    result = check_function(call_to(CALL_START, 0x401200), CALL_START, call_to(0x1000, 0x2200), 0x1000,
                            set(), {CALL_START + 1}, LO, HI, identity)
    assert result[:2] == ('matched', None)


def test_call_to_memmove_matches_retail_memcpy():
    # libcmt's memcpy.obj and memmove.obj hold the same code; retail's copy is named _memcpy
    alias_map = IDENT_MAP.replace('_strncmp                  ', '_memmove                  ')
    identity = Identity(LinkMap(alias_map), {0x2200: {'name': '_memcpy'}}, [])
    result = check_function(call_to(CALL_START, 0x401200), CALL_START, call_to(0x1000, 0x2200), 0x1000,
                            set(), {CALL_START + 1}, LO, HI, identity)
    assert result[:2] == ('matched', None)


@pytest.mark.parametrize('twin_first', [False, True])
def test_call_to_a_folded_function_matches_through_any_of_its_names(twin_first):
    # the linker folded two identical functions into one body; the map lists both at its address
    twin = ' 0001:00000100       ?twin@@YIXPAK@Z            00401100 f   b.obj\n'
    lines = IDENT_MAP.splitlines(keepends=True)
    lines.insert(3 if twin_first else 4, twin)
    markers = [CALLEE, Marked('src/b.cpp', 0x2300, 'twin', 'void', ['unsigned long *'])]
    identity = Identity(LinkMap(''.join(lines)), {}, markers)

    def result(retail_target):
        return check_function(call_to(CALL_START, 0x401100), CALL_START, call_to(0x1000, retail_target), 0x1000,
                              set(), {CALL_START + 1}, LO, HI, identity)[:2]
    assert result(0x2100) == ('matched', None)
    assert result(0x2300) == ('matched', None)
    assert result(0x2200)[1] == 1


def test_call_between_unnamed_functions_is_accepted():
    assert run_call(0x2200, markers=(), rows={0x2200: {'name': ''}}, our_target=0x401200)[:2] == ('matched', None)



CTOR_MAP = """ Preferred load address is 00400000
 0001:00000000 00000300H .text                   CODE
 0001:00000000       ?caller@@YAXXZ             00401000 f   a.obj
 0001:00000100       ??0c_foo@@QAE@XZ           00401100 f   a.obj
 0001:00000200       ??0c_foo@@QAE@ABV0@@Z      00401200 f i b.obj
"""
FOO = Marked('src/a.cpp', 0x2100, 'c_foo::c_foo', '', [], cls='c_foo', kind='constructor')


def test_constructor_marker_ignores_the_implicit_copy_constructor():
    # another source's stand-in emits c_foo's implicit copy constructor, with the same plain name
    assert resolve(LinkMap(CTOR_MAP), FOO).va == 0x401100


def test_copy_constructor_marker_stays_ambiguous():
    copy = Marked('src/a.cpp', 0x2100, 'c_foo::c_foo', '', ['const c_foo &'], cls='c_foo', kind='constructor')
    with pytest.raises(SystemExit) as e:
        resolve(LinkMap(CTOR_MAP), copy)
    assert 'ambiguous' in str(e.value)


OVERLOAD_MAP = """ Preferred load address is 00400000
 0001:00000000 00000300H .text                   CODE
 0001:00000000       ??0c_foo@@QAE@G@Z          00401000 f   a.obj
 0001:00000100       ??0c_foo@@QAE@J@Z          00401100 f   a.obj
 0001:00000200       ??0c_foo@@QAE@PAX@Z        00401200 f   a.obj
"""


@pytest.mark.parametrize('param, va', [('word', 0x401000), ('unsigned short', 0x401000), ('long', 0x401100)])
def test_overloaded_constructors_are_told_apart_by_scalar_parameters(param, va):
    marked = Marked('src/a.cpp', 0x2100, 'c_foo::c_foo', '', [param], cls='c_foo', kind='constructor')
    assert resolve(LinkMap(OVERLOAD_MAP), marked).va == va


def test_overloaded_constructor_with_a_pointer_parameter_stays_ambiguous():
    marked = Marked('src/a.cpp', 0x2100, 'c_foo::c_foo', '', ['void *'], cls='c_foo', kind='constructor')
    with pytest.raises(SystemExit) as e:
        resolve(LinkMap(OVERLOAD_MAP), marked)
    assert 'ambiguous' in str(e.value)


def test_call_to_a_marked_constructor_ignores_its_implicit_copy_constructor():
    identity = Identity(LinkMap(CTOR_MAP), {}, [FOO])

    def result(our_target):
        return check_function(call_to(CALL_START, our_target), CALL_START, call_to(0x1000, 0x2100), 0x1000,
                              set(), {CALL_START + 1}, LO, HI, identity)[:2]
    assert result(0x401100) == ('matched', None)
    assert result(0x401200)[1] == 1  # the copy constructor is not the marked one


VECTOR_CONSTRUCTOR = '??_H@YGXPAXIHP6EPAX0@Z@Z'
HELPER_MAP = IDENT_MAP.replace('_strncmp                  ', VECTOR_CONSTRUCTOR)
ITERATOR = Marked('src/b.cpp', 0x2200, 'vector_constructor_iterator', 'void', [])


def call_helper(marker=ITERATOR):
    """Ours calls the compiler's ??_H; retail calls 0x2200, which src/ claims with marker."""
    identity = Identity(LinkMap(HELPER_MAP), {0x2200: {'name': ''}}, [marker])
    return check_function(call_to(CALL_START, 0x401200), CALL_START, call_to(0x1000, 0x2200), 0x1000,
                          set(), {CALL_START + 1}, LO, HI, identity)


def test_call_to_the_compilers_helper_matches_the_marker_with_its_plain_name():
    # src/ marks retail's ??_H as vector_constructor_iterator; the compiler still emits and calls its own ??_H
    assert call_helper()[:2] == ('matched', None)


def test_call_to_a_claimed_function_differs_unless_it_is_the_same_compiler_helper():
    rows = {0x2200: {'name': '_strncmp'}}
    assert run_call(0x2200, markers=(ITERATOR,), rows=rows, our_target=0x401200)[1] == 1
    other = Marked('src/b.cpp', 0x2200, 'vector_destructor_iterator', 'void', [])
    assert call_helper(other)[1] == 1  # a different helper

# Overloads with pointer parameters: find_marked's rules leave them ambiguous,
# and each marker's stand-in calls its own overload.
STANDIN_MAP = """ Preferred load address is 00400000
 0001:00000000 00000300H .text                   CODE
 0001:00000100       ??0c_text@@QAE@PBD@Z       00401100 f   ui.obj
 0001:00000140       ??0c_text@@QAE@PB_W@Z      00401140 f   ui.obj
 0001:00000200       ?standin_ui_0@@YIXXZ       00401200 f   ui.obj
 0001:00000220       ?standin_ui_1@@YIXXZ       00401220 f   ui.obj
 0001:00000240       ?standin_ui_2@@YIXXZ       00401240 f   ui.obj
"""
WIDE = Marked('src/ui.cpp', 0x2bac52, 'c_text::c_text', '', ['const wchar_t *'], cls='c_text', kind='constructor')
NARROW = Marked('src/ui.cpp', 0x2bac6a, 'c_text::c_text', '', ['const char *'], cls='c_text', kind='constructor')
CALLER = Marked('src/ui.cpp', 0x2baeb1, 'make_texts', 'void', [])


class FakeImage:
    """Read code by its starting address and pad short or missing bodies with 0xcc."""

    def __init__(self, code):
        self.code = code

    def read(self, va, size):
        return self.code.get(va, b'').ljust(size, b'\xcc')[:size]


def standin_calls():
    """Return the calls that distinguish the two constructors. Stand-in 0
    calls the wide overload and stand-in 1 calls the narrow one, in marker order.
    """
    image = FakeImage({0x401200: call_to(0x401200, 0x401140), 0x401220: call_to(0x401220, 0x401100)})
    return StandinCalls(LinkMap(STANDIN_MAP), image, [WIDE, NARROW, CALLER])


def test_overloads_are_told_apart_by_what_their_stand_ins_call():
    linkmap, calls = LinkMap(STANDIN_MAP), standin_calls()
    assert resolve(linkmap, WIDE, calls).name == '??0c_text@@QAE@PB_W@Z'
    assert resolve(linkmap, NARROW, calls).name == '??0c_text@@QAE@PBD@Z'


def test_pointer_overloads_without_stand_in_calls_stay_ambiguous():
    with pytest.raises(SystemExit) as e:
        resolve(LinkMap(STANDIN_MAP), WIDE)
    assert 'ambiguous' in str(e.value)


def test_calls_to_overloads_reach_the_marked_one():
    # retail's caller calls the wide constructor (0x2bac52); ours must call that overload, not the narrow one
    identity = Identity(LinkMap(STANDIN_MAP), {}, [WIDE, NARROW], standin_calls())

    def result(our_target):
        return check_function(call_to(CALL_START, our_target), CALL_START, call_to(0x1000, 0x2bac52), 0x1000,
                              set(), {CALL_START + 1}, LO, HI, identity)[:2]
    assert result(0x401140) == ('matched', None)
    assert result(0x401100)[1] == 1


# Where address fields lead (Targets): a marked function, a global named for
# its retail address, literal-pool constants, and symbols nothing ties to retail.
TARGET_MAP = """ Preferred load address is 00400000
 0001:00000000 00000300H .text                   CODE
 0002:00000000 00000100H .data                   DATA
 0001:00000000       ?caller@@YAXXZ             00401000 f   a.obj
 0001:00000100       ?crc32_add_bytes@@YIXPAK@Z 00401100 f   a.obj
 0001:00000200       ?helper@@YIXXZ             00401200 f   a.obj
 0001:00000280       _strncmp                   00401280 f   libcmt:strncmp.obj
 0002:00000000       ?g_4e0300@@3PAJA           00402000     a.obj
 0002:00000010       ??_C@_03KLMEOHFB@abc?$AA@  00402010     a.obj
 0002:00000018       __real@3f800000            00402018     a.obj
 0002:00000020       ??_7c_foo@@6B@             00402020     a.obj
 0002:00000028       ?g_counter@@3JA            00402028     a.obj
 0002:00000030       __imp__KeTickCount         00402030     xboxkrnl:xboxkrnl.exe
 0002:00000034       ___lookuptable             00402034     libcmt:output.obj
"""
FLOAT_ONE = (0x3f800000).to_bytes(4, 'little')


class Memory:
    """Serve reads that fit in one supplied chunk. Raise ValueError otherwise."""

    def __init__(self, chunks):
        self.chunks = chunks

    def read(self, va, size):
        for start, data in self.chunks.items():
            if start <= va and va + size <= start + len(data):
                return data[va - start:va - start + size]
        raise ValueError(f'{va:#x} is in no section')


# "abc" is followed by 4 bytes of data the map does not name
OUR_DATA = Memory({0x402010: b'abc\0' + bytes(4) + FLOAT_ONE})
RETAIL_DATA = Memory({0x450000: b'abc\0' b'abd\0' + FLOAT_ONE})


def targets(text=TARGET_MAP, rows=None):
    """Build a target checker from linker map text, retail function rows and the two data samples.

    absolute(mine, value) compares our address with retail's. It returns the
    verdict, category, symbol label, expected retail address and any offset
    that settle_targets must check against other fields.
    """
    return Targets(Identity(LinkMap(text), rows or {}, [CALLEE]), OUR_DATA, RETAIL_DATA)


@pytest.mark.parametrize('mine, value, result', [
    (0x401100, 0x2100, ('verified', None, 'crc32_add_bytes', 0x2100)),
    (0x401104, 0x2104, ('verified', None, 'crc32_add_bytes+0x4', 0x2104)),
    (0x401100, 0x2200, ('differs', None, 'crc32_add_bytes', 0x2100)),
])
def test_a_marked_functions_address_must_be_its_markers(mine, value, result):
    # push offset crc32_add_bytes, as a callback
    assert targets().absolute(mine, value)[:4] == result


@pytest.mark.parametrize('decorated', ['?g_4e0300@@3PAJA', '_g_4e0300', '?g_4e0300@?1??caller@@YAXXZ@4PAJA'])
def test_a_global_named_for_its_retail_address_must_be_at_it(decorated):
    # a C++ global, a C one, a function's static; the field reads 4 bytes into it
    found = targets(TARGET_MAP.replace('?g_4e0300@@3PAJA', decorated)).absolute
    assert found(0x402004, 0x4e0304)[:2] == ('verified', None)
    assert found(0x402004, 0x4e0308)[0] == 'differs' and found(0x402004, 0x4e0308)[3] == 0x4e0304
    # its size is unknown, so settle_targets decides the offset
    assert found(0x402004, 0x4e0308)[4] == (decorated, 4)


def test_a_listed_global_must_be_at_its_address():
    named = TARGET_MAP.replace('?g_4e0300@@3PAJA', '?g_players@@3PAJA')
    found = Targets(Identity(LinkMap(named), {}, [CALLEE]), OUR_DATA, RETAIL_DATA, {'g_players': 0x4e0300}).absolute
    assert found(0x402004, 0x4e0304)[:2] == ('verified', None)
    assert found(0x402004, 0x4e0308)[0] == 'differs' and found(0x402004, 0x4e0308)[3] == 0x4e0304


def test_a_global_named_otherwise_is_unverified():
    assert targets(TARGET_MAP.replace('?g_4e0300@@3PAJA', '?g_4e0300x@@3PAJA')).absolute(
        0x402004, 0x4e0304)[:2] == ('unverified', 'named global')


@pytest.mark.parametrize('mine, value, verdict', [
    (0x402010, 0x450000, 'verified'),   # "abc" where retail holds "abc"
    (0x402011, 0x450001, 'verified'),   # "abc" + 1
    (0x402010, 0x450004, 'differs'),    # retail holds "abd" there
    (0x402010, 0x900000, 'differs'),    # in no section of retail
    (0x402018, 0x450008, 'verified'),   # 1.0f
    (0x402018, 0x450004, 'differs'),
])
def test_a_literal_constant_must_hold_the_same_bytes_in_retail(mine, value, verdict):
    assert targets().absolute(mine, value)[0] == verdict


@pytest.mark.parametrize('decorated, size', [
    ('??_C@_08INJJKPHM@XBOX?51?40?$AA@', 9), ('??_C@_0ED@CEHICPLJ@?5?5?5Type?3@', 0x43),
    ('??_C@_1M@BHHLEAOO@?$AA?$CF?$AAs?$AA?$AA@', 12), ('__real@3f800000', 4), ('__real@3ff0000000000000', 8),
    ('?g_counter@@3JA', None), ('??_7c_foo@@6B@', None),
])
def test_literal_sizes_come_from_their_names(decorated, size):
    assert literal_size(decorated) == size


@pytest.mark.parametrize('text, rows, mine, same', [
    (TARGET_MAP, {0x2100: {'size': '16'}}, 0x401110, 0x2110),                             # past a marked function
    (TARGET_MAP.replace('?g_4e0300@@3PAJA', '?g_4e0300@@3JA'), None, 0x402004, 0x4e0304),  # past a long
    (TARGET_MAP.replace('?g_4e0300@@3PAJA', '?g_4e0300@?1??caller@@YAXXZ@4_NA'), None, 0x402001, 0x4e0301),  # a bool
    (TARGET_MAP, None, 0x402014, None),                                                    # past "abc"
])
def test_an_offset_past_a_symbols_known_size_is_unverified_unless_retail_agrees(text, rows, mine, same):
    # The map extends a symbol to the next name, even across unrelated data.
    # Beyond the known size, matching offsets still verify the field.
    # A different offset alone cannot establish a mismatch.
    found = targets(text, rows).absolute
    assert found(mine, 0x450010)[:2] == ('unverified', "past a symbol's end")
    if same is not None:
        assert found(mine, same)[0] == 'verified'


def test_a_field_past_a_symbol_before_or_ahead_of_one_after_is_verified_by_it():
    # a loop's end pointer: g_4e0300's end is where "abc" starts in our image, and retail's field holds its end too
    found = targets().absolute
    assert found(0x402010, 0x4e0310)[:4] == ('verified', None, 'g_4e0300+0x10', 0x4e0310)
    assert found(0x402019, 0x4e0319)[0] == 'verified'  # a member of the element past the end, beyond "abc"
    # The field points one four-byte element before g_4e0340 in both images.
    found = targets(TARGET_MAP.replace('??_C@_03KLMEOHFB@abc?$AA@', '?g_4e0340@@3PAJA')).absolute
    assert found(0x40200c, 0x4e033c)[:3] == ('verified', None, 'g_4e0340-0x4')
    # The map gives g_4e0300 a 16-byte extent. At offset 0x28 the field is
    # more than one whole extent past the end, outside the nearby-symbol rule.
    found = targets(TARGET_MAP.replace('?g_counter@@3JA', '?g_4e0360@@3PAJA')).absolute
    assert found(0x402028, 0x4e0328)[0] == 'differs'
    # a symbol no rule ties to retail stays unverified
    assert found(0x402024, 0x4e0324)[:2] == ('unverified', 'vtable')


def test_the_base_of_an_array_whose_index_does_not_start_at_zero_is_verified_by_the_array():
    # array[index - 8], 4 bytes each: the field lies 32 bytes ahead of the array, inside another global in our image
    found = targets(TARGET_MAP.replace('?g_counter@@3JA', '?g_4e0360@@3PAJA')).absolute
    assert found(0x402008, 0x4e0340)[0] == 'differs'                    # not an indexed read
    assert found(0x402008, 0x4e0340, 4)[:4] == ('verified', None, 'g_4e0360-0x20', 0x4e0340)
    assert found(0x402008, 0x4e0344, 4)[0] == 'differs'                 # another distance in retail
    assert found(0x402006, 0x4e033e, 4)[0] == 'differs'                 # not whole elements


@pytest.mark.parametrize('code, scale', [
    ('8b3c8544000000', 4),    # mov edi, [eax*4 + field]
    ('0fb70c4544000000', 2),  # movzx ecx, word ptr [eax*2 + field]
    ('8b3d44000000', 0),      # mov edi, [field]
    ('8b842444000000', 0),    # mov eax, [esp + field]
])
def test_index_scale_reads_the_operand_before_the_field(code, scale):
    code = bytes.fromhex(code)
    assert index_scale(code, len(code) - 4) == scale


@pytest.mark.parametrize('mine, category', [
    (0x402020, 'vtable'), (0x402028, 'named global'), (0x402030, 'import'), (0x402034, 'library data'),
    (0x401280, 'library code'), (0x401200, 'unmarked function'), (0x400000, 'no symbol'),
])
def test_other_targets_are_unverified_by_category(mine, category):
    assert targets().absolute(mine, 0x450000)[:2] == ('unverified', category)


def caller(base, address, string, helper, callee):
    """Return code at base that loads [address], pushes string, calls helper
    and callee, then returns. The absolute fields start at offsets 1 and 6.
    The call displacements start at 11 and 16 and span four bytes each.
    """
    def rel(at, target):
        return ((target - (base + at + 4)) & 0xFFFFFFFF).to_bytes(4, 'little')
    return (b'\xa1' + address.to_bytes(4, 'little') + b'\x68' + string.to_bytes(4, 'little')
            + b'\xe8' + rel(11, helper) + b'\xe8' + rel(16, callee) + b'\xc3')


def test_targets_count_each_field_that_leaves_the_function():
    # retail reads 4 bytes into g_4e0300 where ours reads its start; the call to the unmarked helper reaches
    # an unnamed retail function, which Identity lets pass unverified
    ours = caller(0x401000, 0x402000, 0x402010, 0x401200, 0x401100)
    theirs = caller(0x1000, 0x4e0304, 0x450000, 0x3000, 0x2100)
    absolute, relative = {0x401001, 0x401006}, {0x40100b, 0x401010}
    entry = dict(targets=function_targets(ours, 0x401000, theirs, 0x1000, absolute, relative, targets()))
    settle_targets([entry])
    assert entry['targets'] == dict(verified=2, differs=1, unverified=1, categories={'call': 1},
                                    differing=[dict(offset=1, ours='g_4e0300', expected='0x4e0300', retail='0x4e0304')])
    # check_function masks the relocated global address. settle_statuses
    # counts the differing target when it assigns the final status.
    identity = Identity(LinkMap(TARGET_MAP), {}, [CALLEE])
    assert check_function(ours, 0x401000, theirs, 0x1000, absolute, relative, LO, HI, identity)[:2] == (
        'matched', None)


def checked_caller(address, retail_address):
    """Return the part of check_one's report entry needed by settle_statuses.
    Our caller loads from address and retail's loads from retail_address.
    """
    ours = caller(0x401000, address, 0x402010, 0x401200, 0x401100)
    theirs = caller(0x1000, retail_address, 0x450000, 0x3000, 0x2100)
    absolute, relative = {0x401001, 0x401006}, {0x40100b, 0x401010}
    identity = Identity(LinkMap(TARGET_MAP), {}, [CALLEE])
    status, first, _, length = check_function(ours, 0x401000, theirs, 0x1000, absolute, relative, LO, HI, identity)
    return dict(name='caller', status=status, size=len(theirs), ours=length, first_difference=first,
                targets=function_targets(ours, 0x401000, theirs, 0x1000, absolute, relative, targets()))


def test_a_function_whose_bytes_match_but_whose_field_differs_does_not_match(capsys):
    # retail reads 4 bytes into g_4e0300 where ours reads its start: one differing field, so near
    report = {'00001000': checked_caller(0x402000, 0x4e0304)}
    assert report['00001000']['status'] == 'matched'
    assert settle_statuses(report) == [report['00001000']]
    assert report['00001000']['status'] == 'near' and report['00001000']['first_difference'] == 1
    assert capsys.readouterr().out.splitlines() == [
        'DIFF   00001000 caller at +0x1 (21 bytes, retail 21), score 1',
        "  !! address field at +0x1: ours leads to g_4e0300 (0x4e0300 in retail), retail's to 0x4e0304"]


@pytest.mark.parametrize('differing, status', [(1, 'near'), (2, 'near'), (3, 'todo')])
def test_each_differing_field_counts_as_a_differing_instruction(differing, status):
    fields = [(k, 0x4e0310, 'differs', None, 'g_4e0300', 0x4e0300, None) for k in (1, 6, 11)[:differing]]
    report = {'00001000': dict(name='f', status='matched', size=16, ours=16, first_difference=None,
                               targets=fields + [(16, 0x3000, 'unverified', 'call', 'helper', None, None)])}
    settle_statuses(report)
    assert report['00001000']['status'] == status and report['00001000']['first_difference'] == 1


def test_unverified_fields_do_not_count_against_a_match(capsys):
    # Both callers have an unverified helper call. The second also reads at
    # offset 4 in g_4e0300 where retail reads at 16. No verified field reaches
    # offset 4, so settling changes this difference to an unverified aggregate
    # offset. Only the second caller has to wait for its MATCH line.
    report = {'00001000': checked_caller(0x402000, 0x4e0300), '00002000': checked_caller(0x402004, 0x4e0310),
              '00003000': dict(name='missing', status='todo', size=4, ours=0, first_difference=0)}
    assert settle_statuses(report) == []
    assert [e['status'] for e in report.values()] == ['matched', 'matched', 'todo']
    assert report['00001000']['targets']['categories'] == {'call': 1}
    assert report['00002000']['targets']['categories'] == {'call': 1, 'aggregate offset': 1}
    assert capsys.readouterr().out == 'MATCH  00002000 caller\n'


def test_function_targets_leave_out_jump_table_entries():
    ours, theirs = _jump_table_function(0x401000, (7, 8, 9)), _jump_table_function(0x1000, (7, 8, 9))
    assert function_targets(ours, 0x401000, theirs, 0x1000, JUMP_TABLE_FIELDS, set(), None) == []


def test_an_offset_into_a_global_of_unknown_size_differs_only_where_a_verified_field_reaches():
    # one function verifies 8 bytes into g_4e0300, so 4 bytes in lies inside it; 12 bytes in may lie past its
    # end, in data the map does not name
    found = targets().absolute
    entries = [dict(targets=[(1, 0x4e0308, *found(0x402008, 0x4e0308))]),
               dict(targets=[(1, 0x4e0310, *found(0x402004, 0x4e0310)), (6, 0x4e0300, *found(0x40200c, 0x4e0300))]),
               dict(status='todo')]
    settle_targets(entries)
    assert entries[0]['targets']['verified'] == 1
    assert entries[1]['targets'] == dict(verified=0, differs=1, unverified=1, categories={'aggregate offset': 1},
                                         differing=[dict(offset=1, ours='g_4e0300+0x4', expected='0x4e0304',
                                                         retail='0x4e0310')])


@pytest.mark.parametrize('retail_target, rows, verdict', [
    (0x2100, {}, 'verified'), (0x2200, {}, 'differs'), (0x2200, {0x2200: {'name': ''}}, 'differs'),
])
def test_call_verdicts_to_a_marked_function(retail_target, rows, verdict):
    assert Identity(LinkMap(IDENT_MAP), rows, [CALLEE]).verdict(0x401100, retail_target) == verdict


def test_call_between_unnamed_functions_is_unverified():
    identity = Identity(LinkMap(IDENT_MAP), {0x2200: {'name': ''}}, [])
    assert identity.verdict(0x401200, 0x2200) == 'unverified' and identity.ok(0x401200, 0x2200)
    assert Identity(LinkMap(IDENT_MAP), {0x2200: {'name': '_strncmp'}}, []).verdict(0x401200, 0x2200) == 'verified'


def test_targets_summary_totals_the_functions_whose_bytes_match():
    def entry(status, verified, differs, categories):
        return dict(status=status, targets=dict(verified=verified, differs=differs,
                                                unverified=sum(categories.values()), categories=categories))
    demoted = entry('near', 2, 1, {'call': 1})
    entries = [demoted, entry('matched', 1, 0, {'vtable': 2, 'call': 1}), entry('near', 9, 9, {'call': 9}),
               dict(status='todo')]
    assert targets_summary(entries, [demoted]) == (
        'address targets in 2 functions whose bytes match: 3 verified, 1 differ, 4 unverified (2 vtable, 2 call); '
        '1 demoted from matched for a differing field')
    assert targets_summary(entries[1:], []).endswith('; 0 demoted from matched for a differing field')
