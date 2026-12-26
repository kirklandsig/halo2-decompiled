"""Test how the checker chooses files for a reduced build.

Run pytest tests/test_reduced.py. Sample C++ bodies, call graphs and linker
maps supply the dependencies that check.py --fast and the permuter need.
"""
import pytest

import build
import reduced
from linkmap import LinkMap
from permute_samples import GRAPH_ROWS, MARKERS, SOURCE, body, marker
from standins import Marked


def test_d3d_members_linked_as_objects_count_as_library_code():
    """The map normally lists library members as 'library:object.obj'.
    The build extracts some D3D members and links them by filename alone."""
    assert reduced.library_object('libcmt:memcpy.obj') and reduced.library_object('pusher.obj')
    assert not reduced.library_object('b.obj')


NAMED_MAP = '''  Address         Publics by Value              Rva+Base     Lib:Object

 0001:00000000       ?helper@@YI_NPAUs_x@@@Z    00401000 f   b.obj
 0001:00000010       ??0s_item@@QAE@XZ          00401010 f   c.obj
 0001:00000020       ?update@c_thing@@QAEXXZ    00401020 f   d.obj
 0001:00000030       ?stub_call@@YGXXZ          00401030 f   stubs_s.obj
 0001:00000040       _memcpy                    00401040 f   libcmt:memcpy.obj
 0002:00000000       ?g_counter@@3JA            00402000     e.obj
 0002:00000010       ?g_unused@@3JA             00402010     f.obj
 0002:00000020       __real@40800000            00402020     h.obj

 Static symbols

 0001:00000050       ?local_helper@@YIXXZ       00401050 f   g.obj
'''
SOURCES = {'b.obj': 'src/b.cpp', 'c.obj': 'src/c.cpp', 'd.obj': 'src/d.cpp', 'stubs_s.obj': 'src/stubs/s.cpp',
           'e.obj': 'src/e.cpp', 'f.obj': 'src/f.cpp', 'g.obj': 'src/g.cpp', 'h.obj': 'src/h.cpp'}


def test_named_units_take_the_sources_of_what_a_body_uses_by_name():
    """Include the helper, method, implicit constructor and global used below.
    Skip stubs, library code, static functions and unused names. The type
    name real also matches the plain name of __real@40800000, a compiler
    constant that must not pull in h.obj."""
    body = '''
    s_item item;
    real (&corners)[4] = g_corners;
    if (helper(&x) && local_helper())
        thing->update();
    stub_call();
    memcpy(a, b, 4);
    g_counter++;
'''
    assert reduced.named_units([body], LinkMap(NAMED_MAP), SOURCES) == {
        'src/b.cpp', 'src/c.cpp', 'src/d.cpp', 'src/e.cpp'}


def test_named_bodies_follow_marked_callees_and_same_source_helpers(tmp_path):
    """A marked callee or a local helper can name a dependency absent from
    the target's body. Follow the retail call to f2000 and the chain from
    helper to deep_helper. Skip the uncalled function unused."""
    (tmp_path / 'src').mkdir()
    (tmp_path / 'src' / 'a.cpp').write_text('''
static inline void helper(long x)
{
    deep_helper(x);
}

static inline void deep_helper(long x)
{
    from_elsewhere(x);
}

static void unused(void)
{
    never_named();
}

// @retail 0x1000
void f1000(void)
{
    if (ready())
        helper(1);
}
''')
    (tmp_path / 'src' / 'b.cpp').write_text('''
// @retail 0x2000
void f2000(void)
{
    callee_inlines_this();
}
''')
    markers = [Marked('src/a.cpp', 0x1000, 'f1000', 'void', []),
               Marked('src/b.cpp', 0x2000, 'f2000', 'void', [])]
    rows = {0x1000: {'calls': '00002000'}, 0x2000: {'calls': ''}}
    names = set()
    for body in reduced.named_bodies(markers[:1], markers, rows, str(tmp_path)):
        names |= set(reduced.CALLED.findall(body))
    assert {'helper', 'deep_helper', 'from_elsewhere', 'callee_inlines_this'} <= names
    assert 'never_named' not in names


def test_fields_and_variables_named_like_functions_do_not_count():
    body = 'long helper = thing->update + item.s_other;'
    assert reduced.named_units([body], LinkMap(NAMED_MAP), SOURCES) == set()


def test_image_and_map_are_both_read_under_the_image_lease(tmp_path, monkeypatch):
    from contextlib import contextmanager
    image = str(tmp_path / 'custom.img')
    path = str(tmp_path / 'custom.map')
    held, reads = [], []

    @contextmanager
    def lease(name):
        assert name == image + '.lock'
        held.append(name)
        try:
            yield
        finally:
            held.pop()

    def read(name):
        assert held
        reads.append(name)
        return None

    monkeypatch.setattr(build.build_lock, 'writer', lease)
    monkeypatch.setattr(reduced.LinkMap, 'read', read)
    monkeypatch.setattr(reduced, 'Pe', read)
    monkeypatch.setattr(reduced.Image, '__init__', lambda *args: None)
    reduced.Image.read(path, image)
    assert reads == [path, image] and not held


def test_find_body_braces():
    b = body()
    assert b.startswith('\n\tlong x = a + b;') and b.endswith('~3;\n')
    assert 'g(void)' not in b


def test_find_body_after_a_standard_marker():
    text = SOURCE.replace('// @retail 0x1234', '// @retail 0x1234 standard')
    start, end = reduced.find_body(text, 0x1234)
    assert text[start:end] == body()


def test_find_body_missing():
    with pytest.raises(ValueError):
        reduced.find_body(SOURCE, 0x99)


def test_reduced_units_follow_retail_callees_to_the_given_depth():
    assert reduced.reduced_units(0x100, GRAPH_ROWS, MARKERS, depth=0) == {'src/a.cpp'}
    assert reduced.reduced_units(0x100, GRAPH_ROWS, MARKERS, depth=1) == {'src/a.cpp', 'src/b.cpp', 'src/stubs/s.cpp'}
    assert reduced.reduced_units(0x100, GRAPH_ROWS, MARKERS, depth=2) == {'src/a.cpp', 'src/b.cpp', 'src/stubs/s.cpp',
                                                                    'src/c.cpp'}
    assert reduced.reduced_units(0x100, GRAPH_ROWS, MARKERS) == {'src/a.cpp', 'src/b.cpp', 'src/stubs/s.cpp',
                                                           'src/c.cpp', 'src/d.cpp'}


def test_reduced_units_stop_at_stubs_and_leave_out_callers():
    """In permute_samples, the stub calls e.cpp and f.cpp calls the target."""
    units = reduced.reduced_units(0x100, GRAPH_ROWS, MARKERS)
    assert 'src/e.cpp' not in units and 'src/f.cpp' not in units


def test_reduced_units_survive_call_cycles():
    rows = {0x100: {'calls': '00000200'}, 0x200: {'calls': '00000100'}}
    markers = [marker(0x100, 'src/a.cpp'), marker(0x200, 'src/b.cpp')]
    assert reduced.reduced_units(0x100, rows, markers) == {'src/a.cpp', 'src/b.cpp'}


MAP = '''  Address         Publics by Value              Rva+Base     Lib:Object

 0000:00000000       ___safe_se_handler_table   00000000     <absolute>
 0001:00000000       ?sqrt@@YAMM@Z              00401000 f i ai.obj
 0001:00000010       ??1CLocalTalker@XHVNamespace@@QAE@XZ 00401010 f   xvoice:localtalker.obj
 0001:00000020       ?Talk@CLocalTalker@XHVNamespace@@QAEXXZ 00401020 f   xvoice:localtalker.obj
 0001:00000030       __fpclear                  00401030 f   libcmt:fpinit.obj
 0001:00000040       _D3DDevice_Clear@24        00401040 f   d3d8ltcg:device.obj

 Static symbols

 0001:00000050       _helper                    00401050 f   libcmt:other.obj
'''


def test_library_symbols_take_one_public_symbol_per_non_ltcg_library_object():
    assert reduced.library_symbols(LinkMap(MAP)) == ['??1CLocalTalker@XHVNamespace@@QAE@XZ', '__fpclear']


PINNING_MAP = '''  Preferred load address is 00400000

 0001:00000000 00001000H .text                   CODE
 0002:00000000 00000100H .data                   DATA

  Address         Publics by Value              Rva+Base     Lib:Object

 0001:00000000       @target@4                  00401000 f   a.obj
 0001:00000020       @callee@4                  00401020 f   b.obj
 0001:00000040       @other@4                   00401040 f   c.obj
 0001:00000060       @stub_caller@4             00401060 f   stubs_s.obj
 0001:00000080       @ltcg_caller@4             00401080 f   d.obj
 0002:00000000       ?table@@3PAXA              00402000     e.obj

FIXUPS: 1005 60 20
'''


class Image:
    """A Pe stand-in with absolute fixup addresses and one 32-bit value per address."""

    def __init__(self, fixups, dwords):
        self.fixups, self.dwords = fixups, dwords

    def read(self, va, size):
        return self.dwords[va].to_bytes(4, 'little', signed=self.dwords[va] < 0)


def test_pinning_units_take_address_takers_and_stub_callers():
    """Address references and stub calls constrain the calling convention.
    e.obj takes target's address and c.obj takes its callee's address.
    Both the stub and d.obj call target. Only the stub is built without
    link-time code generation, so only its call pins the convention."""
    linkmap = LinkMap(PINNING_MAP)
    # FIXUPS gives the first relative field's offset and two hex deltas.
    # Each call displacement is relative to the end of its four-byte field.
    image = Image({0x402000, 0x401045}, {
        0x401005: 0x401020 - 0x401009, 0x401065: 0x401000 - 0x401069, 0x401085: 0x401000 - 0x401089,
        0x402000: 0x401000, 0x401045: 0x401020})
    sources = {'a.obj': 'src/a.cpp', 'b.obj': 'src/b.cpp', 'c.obj': 'src/c.cpp', 'd.obj': 'src/d.cpp',
               'e.obj': 'src/e.cpp', 'stubs_s.obj': 'src/stubs/s.cpp'}
    target = linkmap.find('target')[0]
    assert reduced.pinning_units(linkmap, image, [target], sources) == {'src/c.cpp', 'src/e.cpp', 'src/stubs/s.cpp'}
