"""Pytest checks for the permuter's --batch search.

A code key identifies a variant by its machine code and the targets of its
address fields. The worker tests use preset keys and scores. The compiler
tests run BatchSieve with a replacement for CL.Exe.
"""
import os
import random
import re

import pytest

import build
import reduced
from linkmap import LinkMap
from matching.permute import batch, scoring, search
from permute_samples import make_search
from standins import Marked


BATCH_SOURCE = '''// @flags /O2 /Gr
// @retail 0x1234
static inline long f(long a, long b)
{
	return a + b;
}

// @retail 0x2000
bool s_thing::update(long mode) const
{
	return mode == this->mode;
}
'''


def test_batch_copy_renames_a_function_and_keeps_its_body():
    m = Marked('src/x.cpp', 0x1234, 'f', 'long', ['long', 'long'])
    definition, copy = batch.batch_copy(BATCH_SOURCE, 0x1234, m, '\n\treturn b + a;\n', 3)
    assert definition == 'static long f__batch3(long a, long b)\n{\n\treturn b + a;\n}\n'
    assert (copy.name, copy.retail, copy.kind, copy.params) == ('f__batch3', 0, 'function', ['long', 'long'])


def test_batch_copy_defines_a_method_on_a_derived_struct():
    m = Marked('src/x.cpp', 0x2000, 's_thing::update', 'bool', ['long'], cls='s_thing', kind='method',
                     const=True)
    definition, copy = batch.batch_copy(BATCH_SOURCE, 0x2000, m, '\n\treturn this->mode == mode;\n', 0)
    assert definition.splitlines()[:2] == ['struct permute_batch_0 : s_thing { bool update(long mode) const; };',
                                           'bool permute_batch_0::update(long mode) const']
    assert (copy.name, copy.cls, copy.kind, copy.const) == ('permute_batch_0::update', 'permute_batch_0', 'method',
                                                            True)
    static, _ = batch.batch_copy(BATCH_SOURCE, 0x2000, m, '', 0, static=True)
    assert static.startswith('struct permute_batch_0 : s_thing { static bool update(long mode) const; };')


def test_batch_copy_refuses_a_constructor():
    m = Marked('src/x.cpp', 0x2000, 's_thing::s_thing', '', [], cls='s_thing', kind='constructor')
    with pytest.raises(ValueError):
        batch.batch_copy(BATCH_SOURCE, 0x2000, m, '', 0)


BATCH_MAP = '''  Preferred load address is 00400000

 0001:00000000 00001000H .text                   CODE

  Address         Publics by Value              Rva+Base     Lib:Object

 0001:00000000       @callee@4                  00401000 f   a.obj
 0001:00000010       @other@4                   00401010 f   a.obj
 0001:00000100       @f__batch0@8               00401100 f   x_batch.obj
 0001:00000110       @f__batch1@8               00401110 f   x_batch.obj
 0001:00000120       @f__batch2@8               00401120 f   x_batch.obj
 0001:00000130       @f__batch3@8               00401130 f   x_batch.obj
 0001:00000140       @end@0                     00401140 f   x_batch.obj

FIXUPS: 1101 10 10 10
'''


class BatchImage:
    """A Pe stand-in over the bytes of .text at 0x401000."""

    def __init__(self, data, fixups=()):
        self.data, self.fixups = bytes(data), set(fixups)

    def read(self, va, size):
        return self.data[va - 0x401000:va - 0x401000 + size]


def _copy(at, callee, tail=0x90):
    """Encode a relative x86 call at address at, followed by tail and a return.

    The displacement is relative to the end of the five-byte call.
    """
    return b'\xe8' + (callee - (at + 5)).to_bytes(4, 'little', signed=True) + bytes([tail, 0xc3])


def test_code_key_follows_the_code_not_where_it_was_linked():
    data = bytearray(b'\xcc' * 0x140)
    for at, callee, tail in ((0x401100, 0x401000, 0x90), (0x401110, 0x401000, 0x90), (0x401120, 0x401010, 0x90),
                             (0x401130, 0x401000, 0x40)):
        data[at - 0x401000:at - 0x401000 + 7] = _copy(at, callee, tail)
    img = reduced.Image(LinkMap(BATCH_MAP), BatchImage(data))
    keys = [batch.code_key(img, img.linkmap.find(f'f__batch{j}')[0]) for j in range(4)]
    # Moving the call changes its displacement but preserves its target.
    assert keys[0] == keys[1]
    # Copy 2 changes the target. Copy 3 changes the byte after the call.
    assert len({keys[0], keys[2], keys[3]}) == 3


class StubSieve:
    """Supply preset code keys for batches of up to k proposed bodies.

    None means the copy fails to compile. A missing body gets False, which
    tells the worker to score it individually.
    """

    def __init__(self, keys, k=4):
        self.keys_of, self.k, self.seconds, self.calls = keys, k, 0.0, []

    def keys(self, text, bodies):
        self.calls.append(list(bodies))
        return [self.keys_of.get(b, False) for b in bodies]


class CountingScorer:
    """Record which source texts the worker scores and return their preset scores."""
    root = '/nonexistent'

    def __init__(self, scores):
        self.scores, self.scored = scores, []

    def score_text(self, text):
        self.scored.append(text)
        return self.scores[text], 'fast'


def test_batch_worker_scores_only_new_code(monkeypatch):
    """D reuses C's score because their code keys match. E fails to compile.
    F has no key, so the worker scores it individually.
    """
    monkeypatch.setattr(os.path, 'exists', lambda path: True)
    s, confirmed = make_search({})
    proposals = iter([('C', 1), ('D', 2), ('E', 3), ('F', 4)])
    s.propose = lambda rng, tries: next(proposals, (None, None))
    sieve = StubSieve({'B': 'k0', 'C': 'k1', 'D': 'k1', 'E': None})
    scorer = CountingScorer({'<C>': 6, '<F>': 7})
    search._work_batch(s, scorer, sieve, random.Random(0), 100, None, audit=0)
    assert scorer.scored == ['<C>', '<F>']
    # The first batch includes the original body B so later copies can reuse its score.
    assert sieve.calls[0] == ['C', 'D', 'E', 'F', 'B']
    assert dict(s.scores) == {6: 2, 7: 1, scoring.WORST: 1}
    assert (s.sieve.new, s.sieve.repeats, s.sieve.failed, s.sieve.unkeyed) == (1, 1, 1, 1)
    assert confirmed == []


def test_batch_worker_repeat_of_a_rejected_code_is_not_confirmed_again(monkeypatch):
    monkeypatch.setattr(os.path, 'exists', lambda path: True)
    s, confirmed = make_search({'<C>': 9})
    proposals = iter([('C', 1), ('D', 2)])
    s.propose = lambda rng, tries: next(proposals, (None, None))
    search._work_batch(s, CountingScorer({'<C>': 3}), StubSieve({'B': 'k0', 'C': 'k1', 'D': 'k1'}),
                        random.Random(0), 100, None, audit=0)
    assert confirmed == ['<C>']  # D, the same code, takes C's score without a second full build


def test_batch_audit_counts_a_hidden_change(monkeypatch):
    """Audit every repeat. C and D share a key but score differently when built separately."""
    monkeypatch.setattr(os.path, 'exists', lambda path: True)
    lines = []
    s, _ = make_search({}, lines.append)
    proposals = iter([('C', 1), ('D', 2)])
    s.propose = lambda rng, tries: next(proposals, (None, None))
    search._work_batch(s, CountingScorer({'<C>': 6, '<D>': 7}), StubSieve({'B': 'k0', 'C': 'k1', 'D': 'k1'}),
                        random.Random(0), 100, None, audit=1)
    assert (s.sieve.audits, s.sieve.hidden) == (1, 1)
    assert any('try 2 has the code of try 1 (6) but scores 7' in line for line in lines)


def test_batch_worker_falls_back_when_the_original_has_no_key(monkeypatch):
    monkeypatch.setattr(os.path, 'exists', lambda path: True)
    lines = []
    s, _ = make_search({}, lines.append)
    proposals = iter([('C', 1)])
    s.propose = lambda rng, tries: next(proposals, (None, None))
    scorer = CountingScorer({'<C>': 6})
    search._work_batch(s, scorer, StubSieve({}), random.Random(0), 100, None)
    assert scorer.scored == ['<C>'] and any('one by one' in line for line in lines)


def test_batch_worker_stops_scoring_a_batch_at_a_match(monkeypatch):
    monkeypatch.setattr(os.path, 'exists', lambda path: True)
    s, _ = make_search({'<C>': 0})
    proposals = iter([('C', 1), ('D', 2)])
    s.propose = lambda rng, tries: next(proposals, (None, None))
    scorer = CountingScorer({'<C>': 0, '<D>': 3})
    search._work_batch(s, scorer, StubSieve({'B': 'k0', 'C': 'k1', 'D': 'k2'}), random.Random(0), 100, None)
    assert s.done and scorer.scored == ['<C>']


# Exercise BatchSieve.keys and _compile with a simulated compiler.

LINE = re.compile(r'^#line (\d+) "([^"]*)"$')


def _regions(source):
    """Split the source at #line directives. Return each region's file name,
    starting line number and text.
    """
    out = [('batch source', 1, [])]
    for line in source.split('\n'):
        m = LINE.match(line)
        if m:
            out.append((m.group(2), int(m.group(1)), []))
        else:
            out[-1][2].append(line)
    return [(name, first, '\n'.join(lines)) for name, first, lines in out]


def _line_of(source, needle, occurrence):
    """Return the file name and line number assigned by #line to a line containing needle.

    Count matching lines from zero.
    """
    seen = 0
    for name, first, text in _regions(source):
        for k, line in enumerate(text.split('\n')):
            if needle in line:
                if seen == occurrence:
                    return name, first + k
                seen += 1
    raise AssertionError(needle)


class FakeCompiler:
    """Stand in for build.run_tool when BatchSieve invokes CL.Exe.

    BROKEN reports an error in its own copy. UNCLOSED reports an error in
    each following #line region, including the end marker when present.
    OUTSIDE reports an error before the copies. With write=False, a successful
    compile leaves no new object file.
    """

    def __init__(self, folder, write=True):
        self.folder, self.write, self.sources, self.stale = folder, write, [], []

    def __call__(self, tool, args, cwd, xdk, **options):
        assert tool == 'CL.Exe'
        obj = next(a[3:] for a in args if a.startswith('/Fo'))
        self.stale.append(os.path.exists(obj))
        with open(os.path.join(self.folder, 'x_batch_source.cpp'), encoding='utf-8') as f:
            source = f.read()
        self.sources.append(source)
        errors, broken = [], False
        for name, first, text in _regions(source):
            if broken and name != 'batch source':
                errors.append(f'{name}({first}) : error C2601: local function definitions are illegal')
            if 'BROKEN' in text:
                errors.append(f'{name}({first + 2}) : error C2065: \'BROKEN\' : undeclared identifier')
            if 'UNCLOSED' in text:
                broken = True
            if 'OUTSIDE' in text and name == 'batch source':
                errors.append(f'{name}({first}) : error C2143: syntax error')
        if errors:
            raise SystemExit('CL.Exe failed:\n' + '\n'.join(errors))
        if self.write:
            with open(obj, 'wb') as f:
                f.write(b'object')
        return ''


@pytest.fixture
def batch_sieve(tmp_path, monkeypatch):
    """Return a BatchSieve, its fake compiler and the path to the temporary src/x.cpp."""
    root = tmp_path / 'root'
    (root / 'src').mkdir(parents=True)
    (root / 'config').mkdir()
    (root / 'src' / 'x.cpp').write_text(BATCH_SOURCE)
    (root / 'config' / 'files.json').write_text('{"default": ["/O2"]}')
    marked = Marked('src/x.cpp', 0x1234, 'f', 'long', ['long', 'long'])
    monkeypatch.setattr(build, 'marked_sources', lambda root=None: [marked])
    monkeypatch.setattr(build, 'tu_inputs', lambda root, headers=None: (set(), set(), set()))
    monkeypatch.setattr(build, 'object_file_ok', lambda path: os.path.exists(path))

    class Scorer:
        pass
    scorer = Scorer()
    scorer.root, scorer.va, scorer.marked, scorer.xdk = str(root), 0x1234, marked, str(tmp_path / 'xdk')
    scorer.image = str(root / 'build' / 'permute' / 'reduced.img')
    sieve = batch.BatchSieve(scorer, 8)
    compiler = FakeCompiler(sieve.folder)
    monkeypatch.setattr(build, 'run_tool', compiler)
    return sieve, compiler, str(root / 'src' / 'x.cpp')


def test_batch_copies_keep_the_function_lines(batch_sieve):
    """Check that #line gives each copy the original function's file name and line numbers."""
    sieve, compiler, path = batch_sieve
    same = '\n\treturn a + b + __LINE__;\n'
    keys = sieve.keys(BATCH_SOURCE, ['\n\treturn b + a;\n', same, same], link=False)
    assert keys == [True, True, True] and len(compiler.sources) == 1
    source = compiler.sources[0]
    # C reads a backslash in a #line name as an escape, so each one in a Windows path is doubled.
    path = path.replace('\\', '\\\\')
    assert f'#line 3 "{path}"\nstatic long f__batch0(long a, long b)\n{{\n\treturn b + a;\n}}\n' in source
    assert source.count(f'#line 3 "{path}"\n') == 3
    # The original return statement is on line 5 of BATCH_SOURCE.
    assert _line_of(source, '__LINE__', 0) == _line_of(source, '__LINE__', 1) == (path, 5)


def test_batch_copy_of_a_method_keeps_its_lines():
    m = Marked('src/x.cpp', 0x2000, 's_thing::update', 'bool', ['long'], cls='s_thing', kind='method',
                     const=True)
    definition, _ = batch.batch_copy(BATCH_SOURCE, 0x2000, m, '\n\treturn this->mode == mode;\n', 0,
                                       origin='C:\\src\\x.cpp')
    assert definition.splitlines()[:3] == ['#line 8 "C:\\\\src\\\\x.cpp"',
                                           'struct permute_batch_0 : s_thing { bool update(long mode) const; };',
                                           'bool permute_batch_0::update(long mode) const']  # line 9, as in the source


def test_batch_removes_the_last_object_before_it_compiles(batch_sieve):
    """Reject a successful compile that writes no object, even if the previous batch wrote one."""
    sieve, compiler, _ = batch_sieve
    assert sieve.keys(BATCH_SOURCE, ['\n\treturn b + a;\n'], link=False) == [True]
    obj = os.path.join(sieve.folder, 'x_batch.obj')
    assert os.path.exists(obj)
    compiler.write = False
    with pytest.raises(batch.BatchFailed, match='no whole batch object'):
        sieve.keys(BATCH_SOURCE, ['\n\treturn a - b;\n'], link=False)
    assert compiler.stale == [False, False] and not os.path.exists(obj)


def test_batch_fails_only_the_copies_that_do_not_compile(batch_sieve):
    """Copy 1 leaves a brace open: the compiler reports errors on copies 2 to 4 and none on copy 1; copy 3 has
    its own error. Splitting the batch finds 1 and 3, and 2 and 4 are keyed."""
    sieve, compiler, _ = batch_sieve
    ok = '\n\treturn b + a;\n'
    bodies = [ok, '\n\tif (a) { UNCLOSED;\n\treturn a;\n', ok, '\n\treturn BROKEN;\n', ok]
    assert sieve.keys(BATCH_SOURCE, bodies, link=False) == [True, None, True, None, True]
    assert sorted(sieve.errors) == [1, 3] and 'BROKEN' in sieve.errors[3]
    # The final compile restores the original #line file name for the surviving copies.
    last = compiler.sources[-1]
    assert batch.COPY_FILE not in last and 'f__batch1' not in last and 'f__batch3' not in last


def test_batch_errors_in_one_copy_only_need_no_split(batch_sieve):
    sieve, compiler, _ = batch_sieve
    ok = '\n\treturn b + a;\n'
    assert sieve.keys(BATCH_SOURCE, [ok, '\n\treturn BROKEN;\n', ok], link=False) == [True, None, True]
    # Compile together, retry with distinct #line names, then omit copy 1.
    assert len(compiler.sources) == 3
    assert f'{batch.COPY_FILE}1' in compiler.sources[1] and batch.END_FILE in compiler.sources[1]


def test_batch_errors_outside_the_copies_fail_the_batch(batch_sieve):
    sieve, _, _ = batch_sieve
    with pytest.raises(batch.BatchFailed, match='outside its copies'):
        sieve.keys(BATCH_SOURCE.replace('// @flags', '// OUTSIDE\n// @flags'), ['\n\treturn b;\n', '\n\treturn a;\n'],
                   link=False)


def test_batch_repeat_under_the_best_does_not_move_the_walk():
    """The original scores 5 on the reduced image and 4 on the full image.
    C improves the reduced score to 3 but scores 9 on the full image.
    D repeats C's code, so the search stays at the original.
    """
    s, confirmed = make_search({'<C>': 9})
    s.offer('C', 3, 'fast C', 1)
    assert confirmed == ['<C>'] and (s.walk, s.walk_score, s.best_fast) == ('B', 5, 5)
    s.offer('D', 3, 'the code of try 1', 2, random.Random(0), confirm=False)
    assert (s.walk, s.walk_score) == ('B', 5) and confirmed == ['<C>']
    # The greedy search accepts a repeat that ties its current score.
    s.offer('E', 5, 'the code of the original', 3, random.Random(0), confirm=False)
    assert (s.walk, s.walk_score) == ('E', 5)


def test_batch_worker_scores_one_by_one_when_the_function_cannot_be_copied(monkeypatch):
    monkeypatch.setattr(os.path, 'exists', lambda path: True)
    lines = []
    s, _ = make_search({}, lines.append)
    proposals = iter([('C', 1)])
    s.propose = lambda rng, tries: next(proposals, (None, None))

    class Refusing(StubSieve):
        def keys(self, text, bodies):
            raise ValueError('--batch cannot copy a constructor')
    scorer = CountingScorer({'<C>': 6})
    search._work_batch(s, scorer, Refusing({}), random.Random(0), 100, None)
    assert scorer.scored == ['<C>']
    assert any('cannot copy a constructor; scoring its variants one by one' in line for line in lines)
