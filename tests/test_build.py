import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import sys
import threading
import time

import pytest

import build
import game_build
from build import file_flags, stub_sources, scan, source_flags

SOURCE = '''#include "base_definitions.h"
#include "crc.h"

// @retail 0x163ba0
void crc32_add_bytes(
	unsigned long *crc_reference,
	void const *buffer,
	long buffer_size)
{
}

// @retail 0x163c00
PRIVATE void crc32_build_table(unsigned long *crc_table)
{
}

// @retail 0x259d0
real random_real_between(unsigned long *seed, char const *file, long line, real lower_bound, real upper_bound)
{
	return lower_bound;
}
'''


def test_scan_reads_markers_and_signatures():
    marked = scan(SOURCE, 'src/crc.cpp')
    assert [(m.retail, m.name, m.returns, m.params) for m in marked] == [
        (0x163ba0, 'crc32_add_bytes', 'void', ['unsigned long *', 'void const *', 'long']),
        (0x163c00, 'crc32_build_table', 'void', ['unsigned long *']),
        (0x259d0, 'random_real_between', 'real', ['unsigned long *', 'char const *', 'long', 'real', 'real']),
    ]


def tu(text=SOURCE, classes=()):
    return build.tu_source('/abs/src/crc.cpp', scan(text, 'src/crc.cpp'), 'crc', classes)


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
    text = build.tu_source('/abs/src/w.cpp', scan(MEMBERS, 'src/w.cpp'), 'w', {'widget'})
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
    assert build.polymorphic_classes([VIRTUALS]) == {'c_base', 'c_child'}


def test_tu_copy_constructs_classes_with_a_vtable():
    marked = scan('// @retail 0x1000\nvoid c_child::update()\n{\n}\n', 'src/c.cpp')
    text = build.tu_source('/abs/src/c.cpp', marked, 'c', {'c_child'}, {'c_base', 'c_child'})
    assert '((c_child *)standin_c_arguments)->c_child::update();' in text
    assert ('void standin_c_vtable_0(void) { ::new ((void *)standin_c_arguments) '
            'c_child(*(c_child *)(void *)(standin_c_arguments + 16)); }') in text
    assert '#include <new>' in text


def test_outside_callees_are_game_functions_called_from_library_code():
    rows = {0x10: {'owner': 'game', 'calls': '00000030'}, 0x20: {'owner': 'third:havok', 'calls': '00000010 00000040'},
            0x30: {'owner': 'game', 'calls': ''}, 0x40: {'owner': 'other:library', 'calls': ''}}
    assert build.outside_callees(rows) == {0x10}


def test_outside_callees_ignore_callers_decompiled_in_src():
    rows = {0x10: {'owner': 'game', 'calls': ''}, 0x20: {'owner': 'xdk:xonlines', 'calls': '00000010',
                                                          'source': 'src/widgets.cpp'}}
    assert build.outside_callees(rows) == set()


def test_tu_stores_addresses_of_functions_called_from_outside():
    text = ('// @retail 0x1000\nlong __stdcall find(long a)\n{\n}\n'
            '// @retail 0x1010\nbool c_list::has(long a, short *b) const\n{\n}\n'
            '// @retail 0x1020\nvoid c_list::clear()\n{\n}\n')
    text = build.tu_source('/abs/src/l.cpp', scan(text, 'src/l.cpp'), 'l', set(), set(), {0x1000, 0x1010})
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
    tu = build.tu_source('/abs/src/s.cpp', marked, 's', {'chunk'}, set(), set())
    assert 'void *volatile standin_s_outside_0 = (void *)&request;' in tu
    assert 'bool (c_list::*volatile standin_s_outside_1)(long) const = &c_list::has;' in tu
    assert 'standin_s_outside_2' not in tu
    # exactly the escape a function called from library code gets
    plain = scan(text.replace(' standard', ''), 'src/s.cpp')
    assert not any(m.standard for m in plain)
    assert tu == build.tu_source('/abs/src/s.cpp', plain, 's', {'chunk'}, set(), {0x218850, 0x1010})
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
    tu = build.tu_source('/abs/src/a.cpp', marked, 'a', {'s_description'}, set(), set())
    # no instantiation of the abstract class, an explicit call instead
    assert '::new ((void *)standin_a_arguments) c_base(' not in tu
    assert 'void standin_a_0(void) { ((c_base *)standin_a_arguments)->c_base::c_base(' in tu
    # other constructors keep their placement-new stand-in
    assert 'void standin_a_1(void) { ::new ((void *)standin_a_arguments) c_other(' in tu


def test_standard_marker_on_a_stdcall_method_names_the_convention_in_its_escape():
    text = ('// @retail 0x6fe90 standard\nbool __stdcall c_state::join(bool all, bool reserve)\n{\n}\n'
            '// @retail 0x1010 standard\nbool c_list::has(long a) const\n{\n}\n')
    marked = scan(text, 'src/s.cpp')
    assert [m.convention for m in marked] == ['__stdcall', '']
    tu = build.tu_source('/abs/src/s.cpp', marked, 's', set(), set(), set())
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
    assert build.standard_constructors(marked) == [marked[0]]
    text = build.standard_source(STANDARD_CONSTRUCTOR, marked, 'l', {'s_item'})
    lines = text.splitlines()
    # the source's includes, not its code: the constructor's body stays in the LTCG object
    assert lines[1:5] == ['#include <string.h>', '#include "lists.h"', '# include "more.h"', '#include <new>']
    assert 'c_base(flags)' not in text and 'c_other' not in text and 'plain' not in text
    assert ('void standard_l_0(void) { ::new ((void *)standin_l_standard_arguments) c_list('
            '*(word volatile *)(standin_l_standard_arguments + 0), '
            '**(s_item const * volatile *)(standin_l_standard_arguments + 16), '
            '*(bool volatile *)(standin_l_standard_arguments + 32)); }') in lines
    assert build.standard_object('l') == 'standard_l.obj'


def test_standard_marker_on_a_constructor_leaves_its_ltcg_object_alone():
    marked = scan(STANDARD_CONSTRUCTOR, 'src/l.cpp')
    plain = scan(STANDARD_CONSTRUCTOR.replace('0x2000 standard', '0x2000'), 'src/l.cpp')
    assert build.standard_constructors(plain) == []
    assert (build.tu_source('/abs/src/l.cpp', marked, 'l', {'s_item'}, set(), set())
            == build.tu_source('/abs/src/l.cpp', plain, 'l', {'s_item'}, set(), set()))


def test_standard_must_be_the_whole_trailing_word():
    assert scan('// @retail 0x1000 standardish\nvoid f()\n{\n}\n', 'src/f.cpp') == []
    assert scan('// @retail 0x1000 standard extra\nvoid f()\n{\n}\n', 'src/f.cpp') == []


def test_tu_reads_class_values_through_a_non_volatile_pointer():
    text = build.tu_source('/abs/src/w.cpp', scan(MEMBERS, 'src/w.cpp'), 'w', {'widget'})
    assert '*(widget *)(void *)(standin_w_arguments + 16)' in text      # by value
    assert '**(widget * volatile *)(standin_w_arguments + 32)' in text  # reference
    assert '*(enum mode volatile *)(standin_w_arguments + 48)' in text  # enums are scalars
    assert '*(int volatile *)(standin_w_arguments + 0)' in text


def test_class_names_come_from_declarations():
    found = build.class_names(['struct a { int x; };', 'typedef struct { int y; } b;', 'class c;', 'int d;',
                               'enum e { f };'])
    assert found == {'a', 'b', 'c'}


def test_build_reports_missing_sdk(tmp_path):
    with pytest.raises(SystemExit) as e:
        build.build(root=str(tmp_path), xdk=str(tmp_path / 'nowhere'))
    message = str(e.value)
    assert str(tmp_path / 'nowhere') in message and 'XDK_DIR' in message


def test_every_source_gets_ltcg_and_register_calls():
    assert source_flags(['/O1']) == ['/GL', '/Gr', '/O1']
    assert source_flags([])[:2] == ['/GL', '/Gr']


CONFIG = {'default': ['/O2', '/Gr'], 'files': {'old.cpp': ['/O1', '/Gr']}}


def test_flags_line_in_the_source_wins():
    text = '/* a file */\n// @flags /O1 /Gr\n#include "x.h"\n'
    assert file_flags(text, 'old.cpp', CONFIG) == ['/O1', '/Gr']
    assert file_flags('// @flags /O2 /Ob1 /Gr\n', 'new.cpp', CONFIG) == ['/O2', '/Ob1', '/Gr']


def test_flags_fall_back_to_files_json_then_default():
    assert file_flags('int x;\n', 'old.cpp', CONFIG) == ['/O1', '/Gr']
    assert file_flags('int x;\n', 'new.cpp', CONFIG) == ['/O2', '/Gr']
    assert file_flags('int x;\n', 'new.cpp', {'default': ['/O2']}) == ['/O2']


def test_flags_line_after_the_first_thirty_lines_is_ignored():
    text = '\n' * 30 + '// @flags /O1\n'
    assert file_flags(text, 'new.cpp', CONFIG) == ['/O2', '/Gr']


STUBS = '''#include "base_definitions.h"

// @stub 0x2f0a40
real hkVector4_length(real const *v)
{
	return 0;
}
'''


def test_scan_reads_stub_markers():
    (stub,) = scan(STUBS, 'src/stubs/havok.cpp')
    assert (stub.retail, stub.name, stub.returns, stub.params, stub.stub) == (
        0x2f0a40, 'hkVector4_length', 'real', ['real const *'], True)
    assert not scan(SOURCE, 'src/crc.cpp')[0].stub


def test_deleting_marker_names_the_compilers_deleting_destructor():
    text = ('// @retail 0x1a1c20 deleting\n// @retail 0x1a1c40\nc_page_heap::~c_page_heap()\n{\n}\n')
    deleting, destructor = scan(text, 'src/p.cpp')
    assert (deleting.retail, deleting.name, deleting.kind) == (0x1a1c20, "c_page_heap::`deleting destructor'", 'deleting')
    assert (destructor.retail, destructor.name, destructor.kind) == (0x1a1c40, 'c_page_heap::~c_page_heap', 'destructor')
    tu = build.tu_source('/abs/src/p.cpp', [deleting], 'p', {'c_page_heap'}, {'c_page_heap'})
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
    tu = build.tu_source('/abs/src/s.cpp', [destructor], 's', {'c_screen'}, set())
    assert 'void standin_s_0(void) { ((c_screen *)standin_s_arguments)->c_screen::~c_screen(); }' in tu


def test_vcall_marker_names_the_compilers_thunk_and_gets_no_standin():
    text = ('// @retail 0x234c5f vcall 0x5c\n'
            '// @retail 0x1010\nvoid f(long a)\n{\n}\n')
    thunk, f = scan(text, 'src/l.cpp')
    assert (thunk.retail, thunk.name, thunk.kind, thunk.params, thunk.stub) == (
        0x234c5f, "`vcall'{0x5c}", 'vcall', [], False)
    tu = build.tu_source('/abs/src/l.cpp', [thunk, f], 'l')
    # the source's own code emits the thunk; the other stand-ins keep their numbers
    assert 'standin_l_0' not in tu and 'void standin_l_1(void) { f(' in tu
    assert build.standin_names([thunk, f])[('src/l.cpp', 0x1010)] == 'standin_l_1'


def test_adjustor_marker_names_the_compilers_this_adjustor_thunk_and_gets_no_standin():
    text = ('// @retail 0x278b30 adjustor c_object 8' + chr(10) +
            '// @retail 0x1c58d0 adjustor c_havok_game_filter_view::havok_game_filter_destroy 0xc' + chr(10) +
            '// @retail 0x1010' + chr(10) + 'void f(long a)' + chr(10) + '{' + chr(10) + '}' + chr(10))
    deleting, method, f = scan(text, 'src/a.cpp')
    assert (deleting.retail, deleting.name, deleting.cls, deleting.kind, deleting.params, deleting.stub) == (
        0x278b30, "c_object::`deleting destructor'`adjustor{0x8}'", 'c_object', 'adjustor', [], False)
    assert (method.name, method.cls, method.kind) == (
        "c_havok_game_filter_view::havok_game_filter_destroy`adjustor{0xc}'", 'c_havok_game_filter_view', 'adjustor')
    tu = build.tu_source('/abs/src/a.cpp', [deleting, method, f], 'a', {'c_object'}, {'c_object'})
    # the class's vtable stand-in emits the thunk; the other stand-ins keep their numbers
    assert 'standin_a_0' not in tu and 'standin_a_1(' not in tu and 'void standin_a_2(void) { f(' in tu
    assert 'standin_a_vtable_0' in tu
    assert build.standin_names([deleting, method, f])[('src/a.cpp', 0x1010)] == 'standin_a_2'


def test_adjustor_marker_is_not_for_stubs():
    with pytest.raises(SystemExit, match='"adjustor" marks'):
        scan('// @stub 0x278b30 adjustor c_object 8' + chr(10), 'src/stubs/s.cpp')


def test_vcall_marker_is_not_for_stubs():
    with pytest.raises(SystemExit, match='"vcall" marks'):
        scan('// @stub 0x234c5f vcall 0x5c\n', 'src/stubs/s.cpp')


def test_no_vtable_standin_for_a_class_with_a_marked_constructor():
    text = ('// @retail 0x1000\nc_child::c_child()\n{\n}\n'
            '// @retail 0x1010\nvoid c_child::update()\n{\n}\n')
    marked = scan(text, 'src/c.cpp')
    assert build.vtable_classes(marked, {'c_child'}) == []


def test_vtable_standins_come_before_inlining_is_turned_off():
    marked = scan('// @retail 0x1000\nvoid c_child::update()\n{\n}\n', 'src/c.cpp')
    text = build.tu_source('/abs/src/c.cpp', marked, 'c', {'c_child'}, {'c_child'})
    assert text.index('standin_c_vtable_0') < text.index('#pragma auto_inline(off)') < text.index('standin_c_0(')


def test_stub_sources_reads_only_the_stubs_folder(tmp_path):
    (tmp_path / 'src' / 'stubs').mkdir(parents=True)
    (tmp_path / 'src' / 'stubs' / 'havok.cpp').write_text(STUBS)
    (tmp_path / 'src' / 'crc.cpp').write_text(SOURCE)
    assert [m.name for m in stub_sources(str(tmp_path))] == ['hkVector4_length']
    assert [m.name for m in build.marked_sources(str(tmp_path))][0] == 'crc32_add_bytes'
    assert all(not m.stub for m in build.marked_sources(str(tmp_path)))


def test_markers_are_read_again_when_a_source_changes(tmp_path):
    (tmp_path / 'src').mkdir()
    source = tmp_path / 'src' / 'crc.cpp'
    source.write_text(SOURCE)
    assert [m.retail for m in build.marked_sources(str(tmp_path))] == [0x163ba0, 0x163c00, 0x259d0]
    source.write_text(SOURCE.replace('0x163c00', '0x163c10'))
    stat = source.stat()
    os.utime(source, ns=(stat.st_atime_ns, stat.st_mtime_ns + 10 ** 9))  # a later write, whatever the clock's resolution
    assert [m.retail for m in build.marked_sources(str(tmp_path))] == [0x163ba0, 0x163c10, 0x259d0]


def test_source_objects_name_objects_as_the_build_does(tmp_path):
    (tmp_path / 'src' / 'stubs').mkdir(parents=True)
    (tmp_path / 'src' / 'crc.cpp').write_text(SOURCE)
    (tmp_path / 'src' / 'stubs' / 'havok.cpp').write_text(STUBS)
    assert build.source_objects(str(tmp_path)) == {'crc.obj': 'src/crc.cpp', 'standard_crc.obj': 'src/crc.cpp',
                                                   'stubs_havok.obj': 'src/stubs/havok.cpp'}


def test_entry_source_leaves_fltused_to_libcmt():
    text = build.entry_source(['void standin_a_0(void);'], ['	standin_a_0();'])
    assert 'fltused' not in text
    assert 'standin_a_0();' in text and 'int entry(void)' in text


def test_ballast_source_is_unreferenced_code_only():
    text = build.ballast_source(3)
    assert [line.split('(')[0] for line in text.splitlines() if line.startswith('void ')] == [
        'void ltcg_ballast_0', 'void ltcg_ballast_1', 'void ltcg_ballast_2']
    # nothing in it is kept in the image: its only global is static, and no
    # function calls another or takes an address
    assert 'static volatile long ltcg_ballast_v[64];' in text
    assert 'ltcg_ballast_0(' not in text.replace('void ltcg_ballast_0(', '')
    assert '&ltcg' not in text and 'pragma' not in text


@pytest.mark.skipif(build.sys.platform in ('win32', 'cygwin', 'msys'), reason='paths pass through unchanged on Windows')
def test_tool_arg_gives_wine_absolute_paths_as_drive_paths(tmp_path):
    path = str(tmp_path / 'crc.cpp')
    win = 'Z:' + path.replace('/', '\\')
    assert build.tool_arg(path) == win
    assert build.tool_arg('/Fo' + path) == '/Fo' + win
    assert build.tool_arg('/OUT:' + path) == '/OUT:' + win
    for switch in ('/c', '/O2', '/GL', '/I', '/MAPINFO:FIXUPS', 'libcmt.lib'):
        assert build.tool_arg(switch) == switch


@pytest.mark.parametrize('platform', ['win32', 'cygwin', 'msys'])
def test_tool_arg_leaves_arguments_alone_on_windows(monkeypatch, tmp_path, platform):
    monkeypatch.setattr(build.sys, 'platform', platform)
    path = str(tmp_path / 'crc.cpp')
    for arg in (path, '/Fo' + path, '/OUT:' + path, '/c', '/O2'):
        assert build.tool_arg(arg) == arg


@pytest.mark.parametrize('platform', ['darwin', 'linux', 'win32', 'cygwin', 'msys'])
@pytest.mark.parametrize('launcher', ['checker', 'whole-game'])
def test_sdk_launchers_pass_paths_and_environment(tmp_path, monkeypatch, platform, launcher):
    xdk = tmp_path / 'Xbox SDK'
    for folder in ('include', 'lib'):
        (xdk / folder).mkdir(parents=True)
    source = str(tmp_path / 'test source.cpp')
    output = '/tmp/test output.obj'
    args = ['/c', source, '/Fo' + output]
    calls = []

    def fake_once(command, cwd, env):
        calls.append((command, cwd, env))
        return 0, 'output\n', 'warning\n'

    monkeypatch.setattr(build.sys, 'platform', platform)
    monkeypatch.setenv('WINEDEBUG', '-all')
    monkeypatch.setattr(build, '_run_tool_once', fake_once)
    expected_cwd = str(tmp_path)
    if launcher == 'checker':
        assert build.run_tool('CL.Exe', args, expected_cwd, str(xdk)) == 'output\n'
    else:
        monkeypatch.setattr(game_build, 'ROOT', expected_cwd)
        assert game_build.tool('CL.Exe', args, str(xdk)) == (0, 'output\nwarning\n')

    def expected_path(path):
        path = str(path)
        if platform in ('darwin', 'linux'):
            return 'Z:' + path.replace('/', '\\')
        return path

    prefix = ['wine'] if platform == 'darwin' else []
    (command, cwd, env), = calls
    assert command == [*prefix, str(xdk / 'bin' / 'vc71' / 'CL.Exe'), '/nologo', '/c',
                       expected_path(source), '/Fo' + expected_path(output)]
    assert cwd == expected_cwd
    assert env['INCLUDE'] == expected_path(xdk / 'include')
    assert env['LIB'] == expected_path(xdk / 'lib')
    assert env['WINEDEBUG'] == '-all'


def test_standin_names_number_each_sources_markers_in_order():
    marked = [build.Marked('src/ui.cpp', 0x10, 'a', 'void', []), build.Marked('src/hud.cpp', 0x20, 'b', 'void', []),
              build.Marked('src/ui.cpp', 0x30, 'c', 'void', [])]
    assert build.standin_names(marked) == {('src/ui.cpp', 0x10): 'standin_ui_0', ('src/hud.cpp', 0x20): 'standin_hud_0',
                                           ('src/ui.cpp', 0x30): 'standin_ui_1'}


def fake_lib_tool(monkeypatch, members):
    """Stands in for the SDK's lib tool: /LIST prints the members, /EXTRACT
    writes the member's name to the /OUT file. Returns each run's first argument."""
    runs = []

    def run_tool(tool, args, cwd, xdk):
        runs.append(args[0])
        if args[0] == '/LIST':
            return ''.join(f'{m}\n' for m in members)
        with open(args[1][len('/OUT:'):], 'wb') as f:
            f.write(COFF + args[0][len('/EXTRACT:'):].encode())
        return ''
    monkeypatch.setattr(build, 'run_tool', run_tool)
    return runs


def test_d3d_objects_are_extracted_in_order_once_per_library(tmp_path, monkeypatch):
    assert len(build.D3D_OBJECTS) == len(set(build.D3D_OBJECTS)) == 25
    xdk = tmp_path / 'xdk'
    (xdk / 'lib').mkdir(parents=True)
    library = xdk / 'lib' / 'd3d8ltcg.lib'
    library.write_bytes(b'library')
    runs = fake_lib_tool(monkeypatch, [f'obj\\i386\\{stem}.obj' for stem in ['texture', *reversed(build.D3D_OBJECTS)]])
    paths = build.d3d_objects(str(tmp_path), str(xdk))
    assert paths == [str(tmp_path / 'build' / 'd3d8ltcg' / f'{stem}.obj') for stem in build.D3D_OBJECTS]
    assert Path(paths[0]).read_bytes() == COFF + b'obj\\i386\\d3ddev.obj' and len(runs) == 26
    assert build.d3d_objects(str(tmp_path), str(xdk)) == paths and len(runs) == 26  # kept
    Path(paths[-1]).write_bytes(COFF[:-1])
    assert build.d3d_objects(str(tmp_path), str(xdk)) == paths
    assert all(map(build.object_file_ok, paths)) and len(runs) == 52
    stat = library.stat()
    os.utime(library, ns=(stat.st_atime_ns, stat.st_mtime_ns + 10 ** 9))  # a new library
    build.d3d_objects(str(tmp_path), str(xdk))
    assert len(runs) == 78


def test_d3d_objects_need_the_library_and_every_member(tmp_path, monkeypatch):
    xdk = tmp_path / 'xdk'
    with pytest.raises(SystemExit, match='d3d8ltcg.lib not found'):
        build.d3d_objects(str(tmp_path), str(xdk))
    (xdk / 'lib').mkdir(parents=True)
    (xdk / 'lib' / 'd3d8ltcg.lib').write_bytes(b'library')
    fake_lib_tool(monkeypatch, [f'obj\\i386\\{stem}.obj' for stem in build.D3D_OBJECTS if stem != 'pusher'])
    with pytest.raises(SystemExit, match='no member named pusher.obj'):
        build.d3d_objects(str(tmp_path), str(xdk))


def test_run_tool_retries_once_after_a_timeout(tmp_path, monkeypatch):
    """A wedged Wine tool is killed after TOOL_TIMEOUT and tried once more,
    rather than stalling the whole build."""
    xdk = tmp_path / 'xdk'
    (xdk / 'bin' / 'vc71').mkdir(parents=True)
    calls = []

    def fake_once(command, cwd, env):
        calls.append(command)
        if len(calls) == 1:
            raise subprocess.TimeoutExpired(command, build.TOOL_TIMEOUT)
        return 0, 'ok', ''

    monkeypatch.setattr(build, '_run_tool_once', fake_once)
    assert build.run_tool('CL.Exe', [], str(tmp_path), str(xdk)) == 'ok'
    assert len(calls) == 2
    assert calls[0] == calls[1]


def test_run_tool_reports_a_failed_tool_without_retrying(tmp_path, monkeypatch):
    calls = []

    def fake_once(command, cwd, env):
        calls.append(command)
        return 2, 'link output\n', 'link error\n'

    monkeypatch.setattr(build, '_run_tool_once', fake_once)
    with pytest.raises(SystemExit) as error:
        build.run_tool('Link.Exe', [], str(tmp_path), str(tmp_path))
    assert str(error.value) == 'Link.Exe failed:\nlink output\nlink error\n'
    assert len(calls) == 1


def test_running_a_tool_kills_it_on_timeout(tmp_path, monkeypatch):
    """On POSIX kill the Wine process group; on Windows kill the native tool."""
    started = {}

    class Hung:
        pid = 4242

        def kill(self):
            killed.append(self.pid)

        def wait(self, timeout):
            if timeout == build.TOOL_TIMEOUT:
                raise subprocess.TimeoutExpired('CL.Exe', timeout)
            assert timeout == build.build_lock.STOP_TIMEOUT

    def fake_popen(command, **kwargs):
        started.update(kwargs)
        return Hung()

    killed = []
    monkeypatch.setattr(build.subprocess, 'Popen', fake_popen)
    if os.name == 'posix':
        monkeypatch.setattr(build.os, 'killpg', lambda pid, sig: killed.append((pid, sig)))
    with pytest.raises(subprocess.TimeoutExpired):
        build._run_tool_once(['CL.Exe'], str(tmp_path), {})
    assert started['start_new_session'] == (os.name == 'posix')
    if os.name == 'posix':
        assert killed == [(4242, signal.SIGKILL)]
    else:
        assert killed == [4242]


def test_build_refuses_a_source_named_like_a_d3d_member(tmp_path):
    (tmp_path / 'xdk' / 'bin' / 'vc71').mkdir(parents=True)
    (tmp_path / 'xdk' / 'bin' / 'vc71' / 'CL.Exe').write_bytes(b'')
    (tmp_path / 'src').mkdir()
    (tmp_path / 'src' / 'pusher.cpp').write_text('')
    with pytest.raises(SystemExit, match='src/pusher.cpp'):
        build.build(root=str(tmp_path), xdk=str(tmp_path / 'xdk'))


# ------------------------------------------- objects and parallel builds

# whole objects as the SDK writes them: an i386 COFF object (one section, no
# symbols, a bare string table) and an anonymous /GL object with 8 data bytes
COFF = struct.pack('<HHIIIHH', 0x14C, 1, 0, 60, 0, 0, 0) + bytes(40) + struct.pack('<I', 4)
ANON = struct.pack('<HHHHI16sI', 0, 0xFFFF, 1, 0x14C, 0, bytes(16), 8) + bytes(8)
SOURCES = ['a', 'b', 'c', 'd', 'e', 'f']


def test_whole_objects_pass_and_empty_cut_or_foreign_ones_do_not(tmp_path):
    cases = {'coff': (COFF, True), 'anon': (ANON, True), 'coff_cut': (COFF[:-1], False),
             'anon_cut': (ANON[:-1], False), 'header_only': (COFF[:20], False), 'empty': (b'', False),
             'text': (b'error C2143: syntax error : missing ;', False),
             'x64': (struct.pack('<H', 0x8664) + COFF[2:], False)}
    for name, (data, whole) in cases.items():
        (tmp_path / f'{name}.obj').write_bytes(data)
        assert build.object_file_ok(str(tmp_path / f'{name}.obj')) == whole, name
    assert not build.object_file_ok(str(tmp_path / 'missing.obj'))


def fake_tree(tmp_path, monkeypatch, sources=SOURCES):
    """A tree with plain sources, one stub, and no D3D members, for build() with FakeTools."""
    root = tmp_path / 'tree'
    (root / 'src' / 'stubs').mkdir(parents=True)
    for stem in sources:
        (root / 'src' / f'{stem}.cpp').write_text(f'int {stem};\n')
    (root / 'src' / 'stubs' / 's.cpp').write_text('int s;\n')
    (root / 'config').mkdir()
    (root / 'config' / 'files.json').write_text('{"default": ["/O2"], "files": {}}')
    xdk = tmp_path / 'xdk'
    (xdk / 'bin' / 'vc71').mkdir(parents=True)
    (xdk / 'bin' / 'vc71' / 'CL.Exe').write_bytes(b'')
    monkeypatch.setattr(build, 'd3d_objects', lambda root, xdk, **opts: [])
    return str(root), str(xdk)


class FakeTools:
    """Stands in for run_tool. CL.Exe writes what write(object name, attempt)
    returns to its /Fo path (None: nothing), after write has run (it may sleep
    or raise); Link.Exe records its arguments and the objects of its response
    file."""

    def __init__(self, monkeypatch, write=lambda name, attempt: COFF):
        self.write, self.compiled, self.finished, self.links = write, [], [], []
        self.lock = threading.Lock()
        monkeypatch.setattr(build, 'run_tool', self.run)

    def run(self, tool, args, cwd, xdk, **options):
        if tool == 'Link.Exe':
            with open(os.path.join(cwd, 'build', 'link_objects.rsp')) as f:
                self.links.append((args, f.read().splitlines()))
            return ''
        obj = next(a[len('/Fo'):] for a in args if a.startswith('/Fo'))
        name = os.path.basename(obj)
        with self.lock:
            self.compiled.append(name)
            attempt = self.compiled.count(name)
        data = self.write(name, attempt)
        if data is not None:
            with open(obj, 'wb') as f:
                f.write(data)
        with self.lock:
            self.finished.append(name)
        return ''


def linked_names(link):
    return [line.strip('"').replace('\\', '/').rsplit('/', 1)[-1] for line in link[1]]


def test_parallel_compiles_link_the_objects_in_the_order_of_a_sequential_build(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)

    def write(name, attempt):  # the earlier a source, the longer it takes: workers finish out of order
        stem = name[:-len('.obj')]
        time.sleep(0.04 * (len(SOURCES) - SOURCES.index(stem)) if stem in SOURCES else 0)
        return COFF

    tools = FakeTools(monkeypatch, write)
    build.build(root, xdk)
    sequential, compiled = tools.links[-1], sorted(tools.compiled)
    assert tools.finished == tools.compiled  # one at a time: in source order
    for jobs in (2, 4, 8):
        shutil.rmtree(os.path.join(root, 'build', 'obj'))
        tools.compiled.clear()
        tools.finished.clear()
        build.build(root, xdk, jobs=jobs)
        assert tools.finished != tools.compiled  # finished out of order ...
        assert sorted(tools.compiled) == compiled
        assert tools.links[-1] == sequential  # ... and linked in order all the same
    assert linked_names(sequential) == [*(f'{s}.obj' for s in SOURCES), 'stubs_s.obj', 'ltcg_ballast.obj', 'entry.obj']


def test_legacy_library_worker_counts_compile_sequentially(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    for jobs in (0, -1):
        build.build(root, xdk, jobs=jobs)
    assert tools.finished == tools.compiled and len(tools.links) == 2


@pytest.mark.parametrize('jobs', [1, 3])
def test_a_compile_that_exits_0_without_a_whole_object_is_run_once_more(tmp_path, monkeypatch, capsys, jobs):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    nothing_then_whole = {'c.obj': None, 'e.obj': COFF[:30]}
    tools = FakeTools(monkeypatch, lambda name, attempt: nothing_then_whole.get(name) if attempt == 1 and
                      name in nothing_then_whole else COFF)
    build.build(root, xdk, jobs=jobs)
    assert tools.compiled.count('c.obj') == tools.compiled.count('e.obj') == 2 and len(tools.links) == 1
    err = capsys.readouterr().err
    assert 'c.obj; compiling it once more' in err and 'e.obj; compiling it once more' in err


@pytest.mark.parametrize('jobs', [1, 3])
@pytest.mark.parametrize('output', [None, COFF[:30]])
def test_a_compile_that_never_writes_a_whole_object_stops_the_build_before_the_link(tmp_path, monkeypatch, jobs,
                                                                                    output):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch, lambda name, attempt: output if name == 'c.obj' else COFF)
    with pytest.raises(SystemExit, match='exited 0 without writing a whole .*c.obj'):
        build.build(root, xdk, jobs=jobs)
    assert tools.compiled.count('c.obj') == 2 and not tools.links
    assert not os.path.exists(os.path.join(root, 'build', 'obj', 'c.obj'))


@pytest.mark.parametrize('jobs', [1, 3])
def test_a_failed_compile_removes_the_old_object_and_its_partial_one(tmp_path, monkeypatch, jobs):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    build.build(root, xdk)
    obj = os.path.join(root, 'build', 'obj', 'c.obj')
    source = os.path.join(root, 'src', 'c.cpp')
    later = os.path.getmtime(obj) + 10
    os.utime(source, (later, later))  # an edit
    seen = {}

    def write(name, attempt):
        if name != 'c.obj':
            return COFF
        seen['old object at the compile'] = os.path.exists(obj)
        with open(obj, 'wb') as f:
            f.write(COFF[:30])  # what a failing compiler left
        raise SystemExit('CL.Exe failed:\nc.cpp(1) : error C2143: syntax error')

    tools.write = write
    with pytest.raises(SystemExit, match='C2143'):
        build.build(root, xdk, jobs=jobs)
    assert seen == {'old object at the compile': False}
    assert not os.path.exists(obj) and len(tools.links) == 1  # only the first build linked


def test_an_interrupted_parallel_build_starts_no_more_compiles(tmp_path, monkeypatch):
    sources = [f's{k:02}' for k in range(20)]
    root, xdk = fake_tree(tmp_path, monkeypatch, sources)

    def write(name, attempt):
        if name == 's00.obj':
            raise KeyboardInterrupt
        time.sleep(0.2)
        return COFF

    tools = FakeTools(monkeypatch, write)
    with pytest.raises(KeyboardInterrupt):
        build.build(root, xdk, jobs=2)
    assert len(tools.compiled) <= 4 and not tools.links
    obj_dir = os.path.join(root, 'build', 'obj')
    assert all(build.object_file_ok(os.path.join(obj_dir, n)) for n in os.listdir(obj_dir) if n.endswith('.obj'))


def test_an_object_cut_short_is_compiled_again(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    build.build(root, xdk)
    tools.compiled.clear()
    build.build(root, xdk)
    assert tools.compiled == []  # up to date
    with open(os.path.join(root, 'build', 'obj', 'b.obj'), 'wb') as f:
        f.write(COFF[:30])  # newer than its source, but not whole
    build.build(root, xdk)
    assert tools.compiled == ['b.obj']


def test_the_link_refuses_an_object_that_is_not_whole(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    member = tmp_path / 'pusher.obj'
    member.write_bytes(ANON[:-1])
    monkeypatch.setattr(build, 'd3d_objects', lambda root, xdk, **opts: [str(member)])
    tools = FakeTools(monkeypatch)
    with pytest.raises(SystemExit, match='not linking: 1 object'):
        build.build(root, xdk)
    assert tools.compiled and not tools.links


def test_cleanup_uses_canonical_object_with_relative_root_and_source_output_flags(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    monkeypatch.chdir(tmp_path)
    foreign = tmp_path / 'unrelated.obj'
    foreign.write_bytes(b'keep')
    (Path(root) / 'src/a.cpp').write_text('// @flags /O2 /Forelative.obj -Fo ' + str(foreign) + '\nint a;')
    tools = FakeTools(monkeypatch)
    def fail(name, attempt):
        if name == 'a.obj':
            raise SystemExit('original compiler error')
        return COFF
    tools.write = fail
    (tmp_path / 'relative.obj').write_bytes(b'caller')
    with pytest.raises(SystemExit, match='original compiler error'):
        build.build('tree', xdk)
    assert foreign.read_bytes() == b'keep'
    assert (tmp_path / 'relative.obj').read_bytes() == b'caller'
    assert not (Path(root) / 'build/obj/a.obj').exists()


def test_timeout_output_cannot_supply_a_later_empty_success(tmp_path, monkeypatch):
    obj = tmp_path / 'a.obj'
    launches = []
    def launch(*args, **opts):
        launches.append(obj.exists())
        if len(launches) == 1:
            obj.write_bytes(COFF)
            raise subprocess.TimeoutExpired('cl', 1)
        return 0, '', ''
    monkeypatch.setattr(build, '_run_tool_once', launch)
    with pytest.raises(SystemExit, match='two attempts'):
        build.compile_object(str(obj), [], str(tmp_path), str(tmp_path), None)
    assert launches == [False, False] and not obj.exists()


def test_cleanup_failure_preserves_compiler_error(tmp_path, monkeypatch):
    obj = tmp_path / 'a.obj'
    def fail(*args, **kwargs):
        obj.write_bytes(b'partial')
        raise SystemExit('primary diagnostic')
    remove = build._remove
    def locked(path):
        if obj.exists():
            raise PermissionError(path)
        remove(path)
    monkeypatch.setattr(build, 'run_tool', fail)
    monkeypatch.setattr(build, '_remove', locked)
    with pytest.raises(SystemExit, match='primary diagnostic'):
        build.compile_object(str(obj), [], str(tmp_path), str(tmp_path), None)


def test_impossible_object_bounds(tmp_path):
    obj = tmp_path / 'test.obj'
    for data in (ANON[:28] + bytes(4), COFF[:-4] + bytes(4), COFF[:8] + bytes(4) + COFF[12:],
                 COFF[:8] + struct.pack('<I', 0xffffffff) + COFF[12:]):
        obj.write_bytes(data)
        assert not build.object_file_ok(obj)


def test_later_worker_failure_does_not_refill_queue_behind_blocked_first(monkeypatch):
    release = threading.Event()
    seen = []
    original = build.ThreadPoolExecutor.shutdown
    def shutdown(pool, **options):
        release.set()  # the failure must be observed while the first job is still blocked
        return original(pool, **options)
    monkeypatch.setattr(build.ThreadPoolExecutor, 'shutdown', shutdown)
    def job(n):
        seen.append(n)
        if n == 0:
            assert release.wait(3)
        if n == 1:
            raise ValueError('later job')
    with pytest.raises(ValueError, match='later job'):
        build.parallel_compile([(i,) for i in range(20)], 2, job)
    assert sorted(seen) == [0, 1]


def test_interrupt_during_submission_joins_and_cancels(monkeypatch):
    events = []
    class Pool:
        def __init__(self, jobs):
            pass
        def submit(self, fn, *args):
            events.append('submit')
            if len(events) == 2:
                raise KeyboardInterrupt
            return object()
        def shutdown(self, **options):
            events.append(options)
    monkeypatch.setattr(build, 'ThreadPoolExecutor', Pool)
    with pytest.raises(KeyboardInterrupt):
        build.parallel_compile([(1,), (2,)], 2, lambda n: None)
    assert events == ['submit', 'submit', dict(wait=True, cancel_futures=True)]

def test_section_extent_and_short_read_are_refused(tmp_path, monkeypatch):
    obj = tmp_path / 'a.obj'
    data = bytearray(COFF)
    struct.pack_into('<II', data, 36, 40, 60)
    obj.write_bytes(data)
    assert not build.object_file_ok(obj)
    obj.write_bytes(COFF)
    with obj.open('rb', buffering=0) as reader:
        class TruncatedDuringRead:
            def read(self, count):
                return reader.read(count) if count != 4 else b''
            fileno = reader.fileno
            seek = reader.seek
        import contextlib
        monkeypatch.setattr(build, 'open', lambda *args: contextlib.nullcontext(TruncatedDuringRead()), raising=False)
        assert not build.object_file_ok(obj)


def test_abandoned_link_disables_reuse(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    build.build(root, xdk, reuse=True)
    image = Path(root) / 'build/halo2.exe'
    image.touch()
    image.with_suffix('.map').touch()
    build.build(root, xdk, reuse=True)
    assert len(tools.links) == 1
    Path(str(image) + '.building').touch()
    build.build(root, xdk, reuse=True)
    assert len(tools.links) == 2 and not Path(str(image) + '.building').exists()


@pytest.mark.parametrize('interrupted_tool', ['CL.Exe', 'Link.Exe'])
def test_immediate_restart_keeps_abandoned_writer_out_of_the_new_build(tmp_path, monkeypatch, interrupted_tool):
    """Kill the actual build parent while its supervised SDK stand-in holds old input."""
    import sys

    root, xdk = fake_tree(tmp_path, monkeypatch, sources=['a'])
    source = Path(root) / 'src/a.cpp'
    source.write_text('int first;')
    driver = tmp_path / 'driver.py'
    driver.write_text("""
import os, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import build
root, xdk, fake, run, delayed = sys.argv[2:]
build.d3d_objects = lambda *a, **kw: []
def command(tool, args, xdk):
    return [sys.executable, '-B', fake, root, run, delayed, tool, *args], os.environ.copy()
build.sdk_tool_command = command
(Path(root) / (run + '-started')).touch()
build.build(root, xdk, reuse=True)
""")
    fake = tmp_path / 'sdk.py'
    fake.write_text("""
import sys, time
from pathlib import Path
root, run, delayed, tool, *args = sys.argv[1:]
d = Path(root)
obj = d/'build/obj/a.obj'
if tool == 'CL.Exe':
    dest = Path(args[-1][3:])
    data = bytes.fromhex('COFF_HEX') + (d/'src/a.cpp').read_bytes()
else:
    dest = d/'build/halo2.exe'
    data = obj.read_bytes()
if tool == delayed and (tool == 'Link.Exe' or dest == obj):
    if run == 'old':
        (d/'ready').touch()
        deadline = time.monotonic() + 15
        while not (d/'release').exists():
            assert time.monotonic() < deadline
            time.sleep(.01)
    else:
        assert (d/'old-published').exists()
dest.write_bytes(data)
if tool == 'Link.Exe':
    dest.with_suffix('.map').write_text('map')
if run == 'old' and tool == delayed:
    (d/'old-published').touch()
""".replace("COFF_HEX", COFF.hex()))
    d = Path(root)
    def launch(run):
        return subprocess.Popen([sys.executable, '-B', str(driver), os.path.dirname(build.__file__), root,
                                 xdk, str(fake), run, interrupted_tool])
    def await_file(path):
        deadline = time.monotonic() + 10
        while not path.exists():
            assert time.monotonic() < deadline, path
            time.sleep(.01)

    old = launch('old')
    try:
        await_file(d/'ready')
        old.kill()
        assert old.wait(5) != 0
        # Probe the live supervisor's lease before releasing its SDK stand-in.
        locks = [d/'build/.writer.lock']
        if interrupted_tool == 'Link.Exe':
            locks.append(d/'build/halo2.exe.lock')
        for lock in locks:
            if os.name == 'nt':
                import _winapi
                # The CRT's open() maps sharing violations to EACCES and can
                # discard the Win32 error code. Probe the open handle directly.
                with pytest.raises(PermissionError) as error:
                    handle = _winapi.CreateFile(str(lock), 0x80000000, 7, 0, 3, 0x80, 0)
                    _winapi.CloseHandle(handle)
                assert error.value.winerror == 32  # ERROR_SHARING_VIOLATION
            else:
                import fcntl
                with lock.open('rb') as probe, pytest.raises(BlockingIOError):
                    fcntl.flock(probe, fcntl.LOCK_EX | fcntl.LOCK_NB)
        source.write_text('int second;')
        new = launch('new')
        try:
            await_file(d/'new-started')
        finally:
            (d/'release').touch()
        assert new.wait(20) == 0
    finally:
        (d/'release').touch()
        if old.poll() is None:
            old.kill()
            old.wait(5)
    assert (d/'build/halo2.exe').read_bytes().endswith(b'int second;')
    assert not list((d/'build').rglob('*.building'))


def test_compiler_keeps_its_output_after_trailing_environment_flags(tmp_path, monkeypatch):
    obj = str(tmp_path / 'build output.obj')
    original = '/O1 /Foforeign.obj'
    monkeypatch.setenv('_CL_', original)
    seen = []

    def launch(command, cwd, env):
        seen.append(env['_CL_'])
        Path(obj).write_bytes(COFF)
        return 0, '', ''

    monkeypatch.setattr(build, '_run_tool_once', launch)
    build.compile_object(obj, ['/c', 'a.cpp'], str(tmp_path), str(tmp_path), None)
    assert seen == [original + ' /Fo"' + build.tool_arg('/Fo' + obj)[3:] + '"']
    assert os.environ['_CL_'] == original


def test_build_returns_the_requested_relative_map_path(tmp_path, monkeypatch):
    root, xdk = fake_tree(tmp_path, monkeypatch)
    monkeypatch.chdir(tmp_path)
    FakeTools(monkeypatch)
    assert build.build('tree', xdk) == os.path.join('tree', 'build', 'halo2.map')


def test_parallel_compile_bounds_submitted_futures_until_they_are_collected(monkeypatch):
    outstanding = set()
    collected = []
    workers = 3

    class CountingPool(build.ThreadPoolExecutor):
        def submit(self, fn, *args):
            assert len(outstanding) < workers
            future = super().submit(fn, *args)
            outstanding.add(future)
            return future

    wait = build.wait

    def collect(futures, return_when):
        assert futures == outstanding
        done, active = wait(futures, return_when=return_when)
        collected.extend(f.result() for f in done)
        outstanding.difference_update(done)
        return done, active

    monkeypatch.setattr(build, 'ThreadPoolExecutor', CountingPool)
    monkeypatch.setattr(build, 'wait', collect)
    build.parallel_compile([(n,) for n in range(20)], workers, lambda n: n)
    assert sorted(collected) == list(range(20))
    assert not outstanding


def test_sdk_exit_while_descendant_still_has_both_output_handles(tmp_path):
    # A service keeps both handles until the parent has collected the SDK exit.
    release = tmp_path / 'release'
    service = ("import pathlib,sys,time; p=pathlib.Path(sys.argv[1]); "
               "end=time.monotonic()+8\nwhile not p.exists() and time.monotonic()<end: time.sleep(.02)")
    sdk = ("import subprocess,sys; subprocess.Popen([sys.executable,'-c',sys.argv[1],sys.argv[2]], "
           "stdout=sys.stdout, stderr=sys.stderr); print('tool output'); "
           "print('tool diagnostic',file=sys.stderr); sys.exit(7)")
    try:
        assert build.build_lock.run_once([sys.executable, '-c', sdk, service, str(release)], None, None, 4) == (
            7, 'tool output\n', 'tool diagnostic\n')
    finally:
        release.touch()


@pytest.mark.skipif(os.name != 'posix', reason='POSIX process groups')
@pytest.mark.parametrize('error', [PermissionError, ProcessLookupError])
def test_group_signal_race_preserves_diagnostic_and_reaps_tool(monkeypatch, error):
    def failed_signal(pid, sig):
        raise error()
    monkeypatch.setattr(os, 'killpg', failed_signal)
    with pytest.raises(subprocess.TimeoutExpired) as exc:
        build.build_lock.run_once([sys.executable, '-c', "import time; print('started',flush=True); time.sleep(.6)"],
                                  None, None, .3)
    assert exc.value.output == 'started\n'


@pytest.mark.parametrize('mode', ['success', 'error', 'timeout', 'missing'])
def test_sdk_capture_files_close_on_every_exit(tmp_path, monkeypatch, mode):
    captures = []
    temporary_file = build.build_lock.tempfile.TemporaryFile

    def capture(**kwargs):
        file = temporary_file(dir=tmp_path, **kwargs)
        captures.append(file)
        return file

    monkeypatch.setattr(build.build_lock.tempfile, 'TemporaryFile', capture)
    if mode == 'missing':
        with pytest.raises(FileNotFoundError):
            build.build_lock.run_once([str(tmp_path / 'no-such-tool')], None, None, 2)
    elif mode == 'timeout':
        with pytest.raises(subprocess.TimeoutExpired) as caught:
            build.build_lock.run_once([sys.executable, '-c', "import time; print('busy',flush=True); time.sleep(30)"],
                                      None, None, 1)
        assert caught.value.output == 'busy\n'
    else:
        code = 0 if mode == 'success' else 3
        assert build.build_lock.run_once([sys.executable, '-c', f'import sys;sys.exit({code})'], None, None, 5) == (
            code, '', '')
    assert len(captures) == 2 and all(file.closed for file in captures)
    assert list(tmp_path.iterdir()) == []


def test_supervisor_deadline_is_a_build_failure_without_retry(tmp_path, monkeypatch):
    # A supervisor which cannot confirm termination keeps the lease. The caller
    # must fail without starting another writer on the same object.
    import io

    calls = []
    class Stuck:
        stdout = io.StringIO()

        def communicate(self, timeout):
            calls.append(timeout)
            raise subprocess.TimeoutExpired('stuck', timeout)

    monkeypatch.setattr(subprocess, 'Popen', lambda *args, **kw: Stuck())
    with (tmp_path / 'lease').open('w+b') as lease, pytest.raises(RuntimeError, match='did not confirm exit'):
        build.run_tool('Link.Exe', [], str(tmp_path), str(tmp_path), lease=lease)
    assert calls == [build.TOOL_TIMEOUT + 2 * build.build_lock.STOP_TIMEOUT]


def test_waiting_writer_reports_contention_once(tmp_path):
    lock = str(tmp_path / 'writer.lock')
    script = ('import sys;sys.path.insert(0,sys.argv[1]);import build_lock;'
              'ctx=build_lock.writer(sys.argv[2]);ctx.__enter__();ctx.__exit__(None,None,None)')
    with build.build_lock.writer(lock):
        waiter = subprocess.Popen([sys.executable, '-B', '-c', script, os.path.dirname(build.__file__), lock],
                                  stderr=subprocess.PIPE, text=True)
        lines = []
        ready = threading.Event()
        def first_line():
            lines.append(waiter.stderr.readline())
            ready.set()
        reader = threading.Thread(target=first_line, daemon=True)
        reader.start()
        observed = ready.wait(5) and waiter.poll() is None
    try:
        assert observed
        reader.join(5)
        assert waiter.wait(5) == 0
        assert lines == [f'waiting for another build on {lock}\n'] and waiter.stderr.read() == ''
    finally:
        if waiter.poll() is None:
            waiter.kill()
            waiter.wait(5)
        waiter.stderr.close()


def test_permuter_scorers_build_through_the_guarded_sdk_path(tmp_path, monkeypatch):
    import permute
    root, xdk = fake_tree(tmp_path, monkeypatch, sources=['a', 'b'])
    tools = FakeTools(monkeypatch)
    # Use the real build path and writer leases with a synthetic SDK and a
    # caller-selected image outside the object root, as in a permuter run.
    scorer = permute.Scorer.__new__(permute.Scorer)
    scorer.root, scorer.xdk = root, xdk
    scorer.image = str(tmp_path / 'images' / 'permute.img')
    pair = str(tmp_path / 'images' / 'permute.map'), scorer.image
    def publish(tool, args, cwd, xdk, **kwargs):
        result = tools.run(tool, args, cwd, xdk, **kwargs)
        if tool == 'Link.Exe':
            for path in pair:
                Path(path).write_bytes(b'linked')
        return result
    monkeypatch.setattr(build, 'run_tool', publish)
    assert scorer.build() == pair
    assert scorer.build() == pair
    assert len(tools.links) == 1 and {'a.obj', 'b.obj'} <= set(tools.compiled)


@pytest.mark.skipif(os.name != 'posix', reason='POSIX advisory locks')
def test_unsupported_flock_refuses_the_build_before_sdk_launch(tmp_path, monkeypatch):
    import errno
    import fcntl
    root, xdk = fake_tree(tmp_path, monkeypatch)
    tools = FakeTools(monkeypatch)
    def unsupported(file, flags):
        raise OSError(errno.ENOTSUP, 'filesystem does not support flock')
    monkeypatch.setattr(fcntl, 'flock', unsupported)
    with pytest.raises(OSError) as caught:
        build.build(root, xdk)
    assert caught.value.errno == errno.ENOTSUP and not tools.compiled and not tools.links
