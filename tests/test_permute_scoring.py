"""Check permuter scoring failures, build options and scratch-tree preparation.

Run with pytest tests/test_permute_scoring.py. The tests substitute a fake
build and use temporary directories, so they need no Xbox SDK or retail image.
"""
import os

import build
import check
from linkmap import LinkMap
from matching.permute import scoring


def test_missing_symbol_is_a_failed_variant_not_a_crash(monkeypatch, tmp_path):
    """When check.resolve finds no symbol, score the variant WORST so the search can continue."""
    scorer = scoring.Scorer.__new__(scoring.Scorer)
    scorer.va = 0x1000
    scorer.root = str(tmp_path)
    scorer.xdk = None
    scorer.image = None
    scorer.path = str(tmp_path / 'f.cpp')
    scorer.row = {'size': '4'}
    scorer.rows = {}
    (tmp_path / 'f.cpp').write_text('original')

    monkeypatch.setattr(build, 'build', lambda *a, **k: 'map')
    monkeypatch.setattr(LinkMap, 'read', staticmethod(lambda path: object()))
    monkeypatch.setattr(scoring, 'Pe', lambda path: object())
    monkeypatch.setattr(build, 'marked_sources', lambda root: [type('M', (), {'retail': 0x1000})()])
    monkeypatch.setattr(build, 'stub_sources', lambda root: [])
    monkeypatch.setattr(check, 'StandinCalls', lambda *a, **k: object())
    monkeypatch.setattr(check, 'Identity', lambda *a, **k: object())
    monkeypatch.setattr(check, 'resolve', lambda *a, **k: None)

    assert scorer.score_text('variant') == (scoring.WORST, 'not in the image')
    assert (tmp_path / 'f.cpp').read_text() == 'variant'


def test_scorer_builds_in_parallel_and_reuses(monkeypatch, tmp_path):
    """Both scorers request the configured number of compile jobs and reuse of an unchanged linked image."""
    calls = []

    def fake_build(*args, **kwargs):
        calls.append(kwargs)
        return 'map'

    monkeypatch.setattr(build, 'build', fake_build)
    scorer = scoring.Scorer.__new__(scoring.Scorer)
    scorer.root, scorer.xdk, scorer.image = str(tmp_path), None, None
    assert scorer.build() == ('map', os.path.join(str(tmp_path), 'build', build.EXE_NAME))
    assert calls[-1]['jobs'] == scoring.BUILD_JOBS and calls[-1]['reuse'] is True
    fast = scoring.FastScorer.__new__(scoring.FastScorer)
    fast.root, fast.xdk, fast.image, fast.units, fast.include = str(tmp_path), None, 'image', {'src/a.cpp'}, ()
    assert fast.build() == ('map', 'image')
    assert calls[-1]['jobs'] == scoring.BUILD_JOBS and calls[-1]['reuse'] is True
    assert calls[-1]['units'] == {'src/a.cpp'} and calls[-1]['include'] == ()


def test_prepare_scratch_makes_copied_objects_current(monkeypatch, tmp_path):
    """Stamp copied objects newer than the headers to avoid recompiling the whole scratch tree."""
    root = tmp_path / 'repo'
    for d in ('src', 'include', 'config', 'build/obj'):
        (root / d).mkdir(parents=True, exist_ok=True)
    obj = root / 'build' / 'obj' / 'a.obj'
    obj.write_bytes(b'')
    os.utime(obj, (1000, 1000))
    header = root / 'include' / 'a.h'
    header.write_text('')
    os.utime(header, (2000, 2000))  # newer than the object
    monkeypatch.setattr(scoring, 'ROOT', str(root))
    scratch = tmp_path / 'scratch'
    scratch.mkdir()
    scoring.prepare_scratch(str(scratch))
    assert (scratch / 'build' / 'obj' / 'a.obj').stat().st_mtime > (scratch / 'include' / 'a.h').stat().st_mtime


def test_prepare_scratch_drops_an_object_its_source_outdates(monkeypatch, tmp_path):
    """Discard an object if its source is newer, but keep an up-to-date object.

    Reusing a stale stub can give the linker two definitions of the same symbol.
    """
    root = tmp_path / 'repo'
    for d in ('src/stubs', 'include', 'config', 'build/obj'):
        (root / d).mkdir(parents=True, exist_ok=True)
    stale = root / 'build' / 'obj' / 'stubs_a.obj'
    stale.write_bytes(b'')
    os.utime(stale, (1000, 1000))
    (root / 'src' / 'stubs' / 'a.cpp').write_text('')
    os.utime(root / 'src' / 'stubs' / 'a.cpp', (2000, 2000))
    fresh = root / 'build' / 'obj' / 'b.obj'
    fresh.write_bytes(b'')
    os.utime(fresh, (3000, 3000))
    (root / 'src' / 'b.cpp').write_text('')
    os.utime(root / 'src' / 'b.cpp', (2000, 2000))
    monkeypatch.setattr(scoring, 'ROOT', str(root))
    scratch = tmp_path / 'scratch'
    scratch.mkdir()
    scoring.prepare_scratch(str(scratch))
    assert not (scratch / 'build' / 'obj' / 'stubs_a.obj').exists()
    assert (scratch / 'build' / 'obj' / 'b.obj').exists()


def test_prepare_scratch_repoints_generated_units(monkeypatch, tmp_path):
    """A copied stand-in unit must name the scratch tree's source, or the build
    rewrites that unit and recompiles its object."""
    root = tmp_path / 'repo'
    for d in ('src', 'include', 'config', 'build/obj', 'build/gen'):
        (root / d).mkdir(parents=True, exist_ok=True)
    (root / 'src' / 'a.cpp').write_text('')
    (root / 'build' / 'gen' / 'a_tu.cpp').write_text(f'#include "{root / "src" / "a.cpp"}"\n')
    monkeypatch.setattr(scoring, 'ROOT', str(root))
    scratch = tmp_path / 'scratch'
    scratch.mkdir()
    scoring.prepare_scratch(str(scratch))
    text = (scratch / 'build' / 'gen' / 'a_tu.cpp').read_text()
    assert str(scratch / 'src' / 'a.cpp') in text
    assert str(root / 'src' / 'a.cpp') not in text

