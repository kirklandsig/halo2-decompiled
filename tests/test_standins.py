"""Test how tools/standins.py reads source markers and generates C++ callers.

Start at test_scan_reads_markers_and_signatures for parsing and
test_tu_includes_the_source_then_turns_inlining_off for generated translation
units. See test_standard_marker_on_a_constructor_gets_a_caller_built_without_ltcg
for constructor callers built without link-time code generation.

Run pytest tests/test_standins.py. The tests inspect the generated source
without compiling it.
"""
import pytest

import standins
from source_samples import SOURCE, STUBS
from standins import scan


def test_scan_reads_markers_and_signatures():
    marked = scan(SOURCE, 'src/base/crc.cpp')
    assert [(m.retail, m.name, m.returns, m.params) for m in marked] == [
        (0x163ba0, 'crc32_add_bytes', 'void', ['unsigned long *', 'void const *', 'long']),
        (0x163c00, 'crc32_build_table', 'void', ['unsigned long *']),
        (0x259d0, 'random_real_between', 'real', ['unsigned long *', 'char const *', 'long', 'real', 'real']),
    ]


def tu():
    """Return the translation unit generated for the sample source."""
    return standins.tu_source('/abs/src/crc.cpp', scan(SOURCE, 'src/base/crc.cpp'), 'crc')


def test_tu_includes_the_source_then_turns_inlining_off():
    text = tu()
    assert text.index('#include "/abs/src/crc.cpp"') < text.index('#pragma auto_inline(off)')
    assert text.index('#pragma auto_inline(off)') < text.index('#pragma inline_depth(0)')
    assert text.index('#pragma inline_depth(0)') < text.index('standin_crc_0')


def test_tu_calls_directly_with_volatile_arguments_and_no_prototypes():
    text = tu()
    assert 'void crc32_add_bytes(unsigned long *, void const *, long);' not in text
    assert 'crc32_add_bytes(*(unsigned long * volatile *)(standin_crc_arguments + 0), ' in text
    assert 'static real volatile standin_crc_result_2;' in text
    assert 'standin_crc_result_2 = random_real_between(' in text
    assert '&crc32_add_bytes' not in text  # never through a pointer


MEMBERS = '''
// @retail 0x1000
void __stdcall callback(int x, widget w, widget &r, enum mode m)
{
}

// @retail 0x1010
static inline long *__fastcall find(char c) { return 0; }

// @retail 0x1020
long widget::size(int n) const
{
}

// @retail 0x1030
widget::widget(int a)
{
}

// @retail 0x1040
widget::~widget()
{
}

// @retail 0x1050
void ns::widget::go()
{
}
'''


def test_scan_strips_conventions_and_reads_members():
    callback, find, size, ctor, dtor, go = scan(MEMBERS, 'src/w.cpp')
    assert (callback.returns, callback.kind) == ('void', 'function')
    assert callback.params == ['int', 'widget', 'widget &', 'enum mode']
    assert (find.returns, find.kind) == ('long *', 'function')
    assert (size.name, size.cls, size.kind, size.returns) == ('widget::size', 'widget', 'method', 'long')
    assert (ctor.cls, ctor.kind, ctor.returns) == ('widget', 'constructor', '')
    assert (dtor.cls, dtor.kind, dtor.returns) == ('widget', 'destructor', '')
    assert (go.cls, go.kind) == ('ns::widget', 'method')


def test_tu_member_constructor_and_destructor_standins():
    text = standins.tu_source('/abs/src/w.cpp', scan(MEMBERS, 'src/w.cpp'), 'w', {'widget'})
    assert ('standin_w_result_2 = ((widget *)standin_w_arguments)->widget::size('
            '*(int volatile *)(standin_w_arguments + 0));') in text
    assert '::new ((void *)standin_w_arguments) widget(*(int volatile *)(standin_w_arguments + 0));' in text
    assert '((widget *)standin_w_arguments)->widget::~widget();' in text
    assert '((ns::widget *)standin_w_arguments)->ns::widget::go();' in text
    assert 'vtable' not in text
    assert 'static long volatile standin_w_result_2;' in text
    assert '#include <new>' in text
    assert 'standin_w_result_3' not in text and 'standin_w_result_4' not in text


VIRTUALS = '''
class c_base { public: virtual void update(); };
class c_child : public c_base { public: void update(); long x; };
class c_abstract { public: virtual void draw() const = 0; };
struct s_plain { long x; };
'''


def test_polymorphic_classes_inherit_virtual_and_skip_abstract():
    assert standins.polymorphic_classes([standins.class_bodies(VIRTUALS)]) == {'c_base', 'c_child'}


def test_tu_copy_constructs_classes_with_a_vtable():
    marked = scan('// @retail 0x1000\nvoid c_child::update()\n{\n}\n', 'src/c.cpp')
    text = standins.tu_source('/abs/src/c.cpp', marked, 'c', {'c_child'}, {'c_base', 'c_child'})
    assert '((c_child *)standin_c_arguments)->c_child::update();' in text
    assert ('void standin_c_vtable_0(void) { ::new ((void *)standin_c_arguments) '
            'c_child(*(c_child *)(void *)(standin_c_arguments + 16)); }') in text
    assert '#include <new>' in text


def test_outside_callees_are_game_functions_called_from_library_code():
    rows = {0x10: {'owner': 'game', 'calls': '00000030'}, 0x20: {'owner': 'third:physics_library', 'calls': '00000010 00000040'},
            0x30: {'owner': 'game', 'calls': ''}, 0x40: {'owner': 'other:library', 'calls': ''}}
    assert standins.outside_callees(rows) == {0x10}


def test_outside_callees_ignore_callers_decompiled_in_src():
    rows = {0x10: {'owner': 'game', 'calls': ''}, 0x20: {'owner': 'xdk:xonlines', 'calls': '00000010',
                                                          'source': 'src/widgets.cpp'}}
    assert standins.outside_callees(rows) == set()


def test_tu_stores_addresses_of_functions_called_from_outside():
    text = ('// @retail 0x1000\nlong __stdcall find(long a)\n{\n}\n'
            '// @retail 0x1010\nbool c_list::has(long a, short *b) const\n{\n}\n'
            '// @retail 0x1020\nvoid c_list::clear()\n{\n}\n')
    text = standins.tu_source('/abs/src/l.cpp', scan(text, 'src/l.cpp'), 'l', set(), set(), {0x1000, 0x1010})
    assert 'void *volatile standin_l_outside_0 = (void *)&find;' in text
    assert 'bool (c_list::*volatile standin_l_outside_1)(long, short *) const = &c_list::has;' in text
    assert 'standin_l_outside_2' not in text


def test_standard_marker_gives_the_outside_callers_address_escape():
    text = ('// @retail 0x218850 standard\ndword __stdcall request(long owner, chunk *c, dword flags)\n{\n}\n'
            '// @retail 0x1010   standard  \nbool c_list::has(long a) const\n{\n}\n'
            '// @retail 0x1020\nlong plain(long a)\n{\n}\n')
    marked = scan(text, 'src/s.cpp')
    assert [(m.retail, m.name, m.standard) for m in marked] == [
        (0x218850, 'request', True), (0x1010, 'c_list::has', True), (0x1020, 'plain', False)]
    assert marked[0].params == ['long', 'chunk *', 'dword']
    tu = standins.tu_source('/abs/src/s.cpp', marked, 's', {'chunk'}, set(), set())
    assert 'void *volatile standin_s_outside_0 = (void *)&request;' in tu
    assert 'bool (c_list::*volatile standin_s_outside_1)(long) const = &c_list::has;' in tu
    assert 'standin_s_outside_2' not in tu
    # A standard marker and a call from library code must produce the same
    # global pointer to the function.
    plain = scan(text.replace(' standard', ''), 'src/s.cpp')
    assert not any(m.standard for m in plain)
    assert tu == standins.tu_source('/abs/src/s.cpp', plain, 's', {'chunk'}, set(), {0x218850, 0x1010})
    assert tu.count('standin_s_outside_0') == 1


@pytest.mark.parametrize('text', [
    '// @retail 0x1000 standard\nc_list::~c_list()\n{\n}\n',
    '// @stub 0x1000 standard\nvoid __stdcall hk(long a)\n{\n}\n',
])
def test_standard_marker_is_only_for_decompiled_functions_and_methods(text):
    with pytest.raises(SystemExit, match='"standard" marks'):
        scan(text, 'src/x.cpp')


def test_abstract_marker_calls_the_constructor_on_the_buffer():
    text = ('// @retail 0x31bbd0 abstract\nc_base::c_base(s_description const *description)\n{\n}\n'
            '// @retail 0x2010\nc_other::c_other(long a)\n{\n}\n')
    marked = scan(text, 'src/a.cpp')
    assert [(m.retail, m.kind, m.abstract) for m in marked] == [
        (0x31bbd0, 'constructor', True), (0x2010, 'constructor', False)]
    tu = standins.tu_source('/abs/src/a.cpp', marked, 'a', {'s_description'}, set(), set())
    # MSVC accepts an explicit constructor call on the buffer even though
    # placement new cannot instantiate an abstract class.
    assert '::new ((void *)standin_a_arguments) c_base(' not in tu
    assert 'void standin_a_0(void) { ((c_base *)standin_a_arguments)->c_base::c_base(' in tu
    # other constructors keep their placement-new stand-in
    assert 'void standin_a_1(void) { ::new ((void *)standin_a_arguments) c_other(' in tu


def test_standard_marker_on_a_stdcall_method_names_the_convention_in_its_escape():
    text = ('// @retail 0x6fe90 standard\nbool __stdcall c_state::join(bool all, bool reserve)\n{\n}\n'
            '// @retail 0x1010 standard\nbool c_list::has(long a) const\n{\n}\n')
    marked = scan(text, 'src/s.cpp')
    assert [m.convention for m in marked] == ['__stdcall', '']
    tu = standins.tu_source('/abs/src/s.cpp', marked, 's', set(), set(), set())
    assert 'bool (__stdcall c_state::*volatile standin_s_outside_0)(bool, bool) = &c_state::join;' in tu
    assert 'bool (c_list::*volatile standin_s_outside_1)(long) const = &c_list::has;' in tu


@pytest.mark.parametrize('text', [
    '// @retail 0x1000 abstract\nc_list::~c_list()\n{\n}\n',
    '// @retail 0x1000 abstract\nvoid __stdcall plain(long a)\n{\n}\n',
    '// @stub 0x1000 abstract\nc_list::c_list(long a)\n{\n}\n',
])
def test_abstract_marker_is_only_for_decompiled_constructors(text):
    with pytest.raises(SystemExit, match='"abstract" marks'):
        scan(text, 'src/x.cpp')


STANDARD_CONSTRUCTOR = ('#include <string.h>\n#include "lists.h"\n  # include "more.h"\n'
                        '// @retail 0x2000 standard\nc_list::c_list(word flags, s_item const &item, bool alternate) :\n'
                        '\tc_base(flags)\n{\n}\n'
                        '// @retail 0x2010\nc_other::c_other(long a)\n{\n}\n'
                        '// @retail 0x2020 standard\nvoid __stdcall plain(long a)\n{\n}\n')


def test_standard_marker_on_a_constructor_gets_a_caller_built_without_ltcg():
    marked = scan(STANDARD_CONSTRUCTOR, 'src/l.cpp')
    assert [(m.retail, m.kind, m.standard) for m in marked] == [
        (0x2000, 'constructor', True), (0x2010, 'constructor', False), (0x2020, 'function', True)]
    assert standins.standard_constructors(marked) == [marked[0]]
    text = standins.standard_source(STANDARD_CONSTRUCTOR, marked, 'l', {'s_item'})
    lines = text.splitlines()
    # C++ cannot take a constructor's address. A separate caller compiled
    # without link-time code generation (LTCG) preserves its calling convention.
    # The headers supply the declaration. The body stays in the LTCG object.
    assert lines[1:5] == ['#include <string.h>', '#include "lists.h"', '# include "more.h"', '#include <new>']
    assert 'c_base(flags)' not in text and 'c_other' not in text and 'plain' not in text
    assert ('void standard_l_0(void) { ::new ((void *)standin_l_standard_arguments) c_list('
            '*(word volatile *)(standin_l_standard_arguments + 0), '
            '**(s_item const * volatile *)(standin_l_standard_arguments + 16), '
            '*(bool volatile *)(standin_l_standard_arguments + 32)); }') in lines
    assert standins.standard_object('l') == 'standard_l.obj'


def test_standard_marker_on_a_constructor_leaves_its_ltcg_object_alone():
    marked = scan(STANDARD_CONSTRUCTOR, 'src/l.cpp')
    plain = scan(STANDARD_CONSTRUCTOR.replace('0x2000 standard', '0x2000'), 'src/l.cpp')
    assert standins.standard_constructors(plain) == []
    assert (standins.tu_source('/abs/src/l.cpp', marked, 'l', {'s_item'}, set(), set())
            == standins.tu_source('/abs/src/l.cpp', plain, 'l', {'s_item'}, set(), set()))


def test_standard_must_be_the_whole_trailing_word():
    assert scan('// @retail 0x1000 standardish\nvoid f()\n{\n}\n', 'src/f.cpp') == []
    assert scan('// @retail 0x1000 standard extra\nvoid f()\n{\n}\n', 'src/f.cpp') == []


def test_tu_reads_class_values_through_a_non_volatile_pointer():
    text = standins.tu_source('/abs/src/w.cpp', scan(MEMBERS, 'src/w.cpp'), 'w', {'widget'})
    assert '*(widget *)(void *)(standin_w_arguments + 16)' in text      # by value
    assert '**(widget * volatile *)(standin_w_arguments + 32)' in text  # reference
    assert '*(enum mode volatile *)(standin_w_arguments + 48)' in text  # enums are scalars
    assert '*(int volatile *)(standin_w_arguments + 0)' in text


def test_class_names_come_from_declarations():
    found = set().union(*map(standins.class_names, [
        'struct a { int x; };', 'typedef struct { int y; } b;',
        'class c;', 'int d;', 'enum e { f };']))
    assert found == {'a', 'b', 'c'}


def test_scan_reads_stub_markers():
    (stub,) = scan(STUBS, 'src/stubs/physlib.cpp')
    assert (stub.retail, stub.name, stub.returns, stub.params, stub.stub) == (
        0x2f0a40, 'physlib_vector4_length', 'real', ['real const *'], True)
    assert not scan(SOURCE, 'src/base/crc.cpp')[0].stub


def test_deleting_marker_names_the_compilers_deleting_destructor():
    text = ('// @retail 0x1a1c20 deleting\n// @retail 0x1a1c40\nc_page_heap::~c_page_heap()\n{\n}\n')
    deleting, destructor = scan(text, 'src/p.cpp')
    assert (deleting.retail, deleting.name, deleting.kind) == (0x1a1c20, "c_page_heap::`deleting destructor'", 'deleting')
    assert (destructor.retail, destructor.name, destructor.kind) == (0x1a1c40, 'c_page_heap::~c_page_heap', 'destructor')
    tu = standins.tu_source('/abs/src/p.cpp', [deleting], 'p', {'c_page_heap'}, {'c_page_heap'})
    assert 'void standin_p_0(void) { delete (c_page_heap *)standin_p_arguments; }' in tu
    with pytest.raises(SystemExit):
        scan('// @retail 0x1000 deleting\nvoid f()\n{\n}\n', 'src/f.cpp')


def test_variadic_functions_get_their_fixed_parameters_only():
    (printf_like,) = scan('// @retail 0x13fb50\nlong __cdecl print(char *buffer, char const *format, ...)\n{\n}\n',
                          'src/p.cpp')
    assert printf_like.params == ['char *', 'char const *']


def test_deleting_marker_with_a_class_needs_no_function():
    (deleting,) = scan('// @retail 0x1a1c20 deleting c_page_heap\n', 'src/p.cpp')
    assert (deleting.name, deleting.cls, deleting.kind, deleting.params) == (
        "c_page_heap::`deleting destructor'", 'c_page_heap', 'deleting', [])


def test_destructor_marker_with_a_class_marks_its_implicit_destructor():
    (destructor,) = scan('// @retail 0x1473d0 destructor c_screen\n', 'src/s.cpp')
    assert (destructor.name, destructor.cls, destructor.kind, destructor.params) == (
        'c_screen::~c_screen', 'c_screen', 'destructor', [])
    tu = standins.tu_source('/abs/src/s.cpp', [destructor], 's', {'c_screen'}, set())
    assert 'void standin_s_0(void) { ((c_screen *)standin_s_arguments)->c_screen::~c_screen(); }' in tu


def test_vcall_marker_names_the_compilers_thunk_and_gets_no_standin():
    text = ('// @retail 0x234c5f vcall 0x5c\n'
            '// @retail 0x1010\nvoid f(long a)\n{\n}\n')
    thunk, f = scan(text, 'src/l.cpp')
    assert (thunk.retail, thunk.name, thunk.kind, thunk.params, thunk.stub) == (
        0x234c5f, "`vcall'{0x5c}", 'vcall', [], False)
    tu = standins.tu_source('/abs/src/l.cpp', [thunk, f], 'l')
    # The compiler emits the vcall thunk from the source. Its marker
    # reserves index 0, so the first generated caller has index 1.
    assert 'standin_l_0' not in tu and 'void standin_l_1(void) { f(' in tu
    assert standins.standin_names([thunk, f])[('src/l.cpp', 0x1010)] == 'standin_l_1'


def test_adjustor_marker_names_the_compilers_this_adjustor_thunk_and_gets_no_standin():
    text = ('// @retail 0x278b30 adjustor c_object 8\n'
            '// @retail 0x1c58d0 adjustor c_physlib_game_filter_view::physlib_game_filter_destroy 0xc\n'
            '// @retail 0x1010\nvoid f(long a)\n{\n}\n')
    deleting, method, f = scan(text, 'src/a.cpp')
    assert (deleting.retail, deleting.name, deleting.cls, deleting.kind, deleting.params, deleting.stub) == (
        0x278b30, "c_object::`deleting destructor'`adjustor{0x8}'", 'c_object', 'adjustor', [], False)
    assert (method.name, method.cls, method.kind) == (
        "c_physlib_game_filter_view::physlib_game_filter_destroy`adjustor{0xc}'", 'c_physlib_game_filter_view', 'adjustor')
    tu = standins.tu_source('/abs/src/a.cpp', [deleting, method, f], 'a', {'c_object'}, {'c_object'})
    # Both adjustor markers reserve indices. Only c_object is in the
    # supplied set of polymorphic classes, so it gets a vtable stand-in.
    assert 'standin_a_0' not in tu and 'standin_a_1(' not in tu and 'void standin_a_2(void) { f(' in tu
    assert 'standin_a_vtable_0' in tu
    assert standins.standin_names([deleting, method, f])[('src/a.cpp', 0x1010)] == 'standin_a_2'


def test_adjustor_marker_is_not_for_stubs():
    with pytest.raises(SystemExit, match='"adjustor" marks'):
        scan('// @stub 0x278b30 adjustor c_object 8\n', 'src/stubs/s.cpp')


def test_vcall_marker_is_not_for_stubs():
    with pytest.raises(SystemExit, match='"vcall" marks'):
        scan('// @stub 0x234c5f vcall 0x5c\n', 'src/stubs/s.cpp')


def test_no_vtable_standin_for_a_class_with_a_marked_constructor():
    text = ('// @retail 0x1000\nc_child::c_child()\n{\n}\n'
            '// @retail 0x1010\nvoid c_child::update()\n{\n}\n')
    marked = scan(text, 'src/c.cpp')
    assert standins.vtable_classes(marked, {'c_child'}) == []


def test_vtable_standins_come_before_inlining_is_turned_off():
    marked = scan('// @retail 0x1000\nvoid c_child::update()\n{\n}\n', 'src/c.cpp')
    text = standins.tu_source('/abs/src/c.cpp', marked, 'c', {'c_child'}, {'c_child'})
    assert text.index('standin_c_vtable_0') < text.index('#pragma auto_inline(off)') < text.index('standin_c_0(')


def test_standin_names_number_each_sources_markers_in_order():
    marked = [standins.Marked('src/ui.cpp', 0x10, 'a', 'void', []), standins.Marked('src/menus_and_screens/hud/hud.cpp', 0x20, 'b', 'void', []),
              standins.Marked('src/ui.cpp', 0x30, 'c', 'void', [])]
    assert standins.standin_names(marked) == {('src/ui.cpp', 0x10): 'standin_ui_0', ('src/menus_and_screens/hud/hud.cpp', 0x20): 'standin_hud_0',
                                           ('src/ui.cpp', 0x30): 'standin_ui_1'}
