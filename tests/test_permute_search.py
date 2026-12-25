import random

import pytest

import reduced
from matching.permute import mutations, scoring, search, typed_mutations
from permute_samples import GRAPH_ROWS, MARKERS, SOURCE, make_search, sample_context


@pytest.mark.sdk
@pytest.mark.retail
def test_permute_runs_on_game_state_malloc_aligned(retail_xbe, xdk_dir):
    result = search.run(0x123d80, tries=3, seed=1, log=lambda *_: None)
    # once the function matches (baseline 0) there is nothing to try
    assert result.tries >= 1 or result.baseline == 0
    assert 0 <= result.best <= result.baseline


def test_fast_rejects_a_reduced_baseline_that_disagrees():
    """A reduced image that scores the original differently would make --fast
    search the wrong score; the tool stops and names the plain search."""
    with pytest.raises(SystemExit, match='without --fast'):
        search._fast_baseline_check(0x1234, 5, 2)
    search._fast_baseline_check(0x1234, 2, 2)  # agrees: no exit


def test_fast_can_search_a_mismatched_baseline_when_asked(capsys):
    """--allow-mismatch searches the reduced score anyway (a draft too far from
    retail for a full search), warning that only full builds confirm gains."""
    search._fast_baseline_check(0x1234, 5, 2, allow_mismatch=True)
    assert '--allow-mismatch' in capsys.readouterr().out


def test_context_units_add_each_context_functions_units():
    """--context widens the reduced image with the units of other functions, so
    one that only builds as retail beside its siblings can be searched."""
    assert search.context_units([], GRAPH_ROWS, MARKERS) == set()
    assert search.context_units([0x200], GRAPH_ROWS, MARKERS) == reduced.reduced_units(0x200, GRAPH_ROWS, MARKERS)
    assert search.context_units([0x200, 0x800], GRAPH_ROWS, MARKERS, depth=1) == (
        reduced.reduced_units(0x200, GRAPH_ROWS, MARKERS, depth=1)
        | reduced.reduced_units(0x800, GRAPH_ROWS, MARKERS, depth=1))


def test_fast_improvement_is_confirmed_by_a_full_build():
    lines = []
    s, confirmed = make_search({'<C>': 2}, lines.append)
    s.offer('C', 3, 'fast C', 1)
    assert confirmed == ['<C>']
    assert (s.baseline, s.best, s.best_score, s.walk, s.walk_score) == (4, 'C', 2, 'C', 3)
    assert s.confirmations == 1
    assert any('3 on the reduced image' in l and '2 in the full image' in l and 'new best' in l for l in lines)


def test_fast_improvement_the_full_build_rejects_moves_nothing():
    lines = []
    s, confirmed = make_search({'<C>': 4}, lines.append)
    s.offer('C', 3, 'fast C', 1)
    assert (s.best, s.best_score, s.walk, s.walk_score) == ('B', 4, 'B', 5)
    assert any('3 on the reduced image' in l and '4 in the full image' in l and 'rejected' in l for l in lines)


def test_fast_search_warns_when_the_baselines_disagree():
    lines = []
    make_search({}, lines.append)  # full baseline 4, reduced 5
    assert any(l.startswith('warning: the reduced image scores the original 5, the full image 4') for l in lines)


def test_fast_plateau_moves_the_walk_without_a_full_build():
    s, confirmed = make_search({})
    s.offer('C', 5, 'same', 1)
    s.offer('D', 6, 'worse', 2)
    assert (s.walk, s.walk_score, s.best, s.best_score, confirmed) == ('C', 5, 'B', 4, [])


def test_fast_search_stops_at_a_full_match():
    s, confirmed = make_search({'<C>': 3, '<D>': 0})
    s.offer('C', 3, '', 1)
    s.offer('D', 1, '', 2)
    assert confirmed == ['<C>', '<D>']
    assert (s.best, s.best_score, s.done) == ('D', 0, True)
    assert s.propose(random.Random(0), 100) == (None, None)


def test_fast_search_best_always_has_a_full_build_score():
    """A fast scorer that claims every variant improves: each is confirmed,
    and the best is always a variant whose full score is the lowest seen."""
    class Fast:
        n = 100

        def score_text(self, text):
            Fast.n -= 1
            return Fast.n, 'fast'

    rng = random.Random(5)
    full = {}

    def confirm(text):
        full.setdefault(text, rng.randrange(1, 20))  # never 0, which ends the search
        return full[text], 'full'

    start, end = reduced.find_body(SOURCE, 0x1234)
    s = search.FastSearch(SOURCE[:start], SOURCE[start:end], SOURCE[end:], confirm, confirm(SOURCE)[0],
                           lambda *_: None)
    search._work(s, Fast(), random.Random(3), 8, None)
    assert s.tries == 8 and s.confirmations == 8
    assert s.best_score == min(full.values()) and full[s.text(s.best)] == s.best_score
    assert s.text(s.best) in full


class Draws:
    """A stand-in rng whose random() returns the given values in turn."""

    def __init__(self, *values):
        self.values = list(values)

    def random(self):
        return self.values.pop(0)


def test_anneal_accepts_worse_with_falling_probability():
    a = search.Anneal(start=0.1, end=0.005)
    assert a.accepts(0, 0.0, None) and a.accepts(-2, 1.0, None)  # never draws for no worse
    assert not a.accepts(scoring.WORST - 2, 0.0, Draws(0.0)) and a.deltas == []  # a failed build: never, not counted
    # the first worse variant is the typical one: 0.1 at the start
    assert a.accepts(6, 0.0, Draws(0.09)) and not a.accepts(6, 0.0, Draws(0.11))
    assert a.deltas == [6, 6]
    # a variant half as bad as the typical one: 0.1 ** 0.5 = 0.32; twice as bad: 0.01
    assert a.accepts(3, 0.0, Draws(0.3)) and not a.accepts(12, 0.0, Draws(0.02))
    assert a.deltas == [3, 6, 6, 12]
    # at the end of the run a typical one: 0.005
    assert abs(a.probability(6, 1.0) - 0.005) < 1e-12 and abs(a.probability(6, 0.5) - 0.1 * 0.05 ** 0.5) < 1e-12
    assert not search.Greedy().accepts(1, 0.0, Draws(0.0))


def test_anneal_probability_does_not_depend_on_the_score_scale():
    small, large = search.Anneal(), search.Anneal()
    for d in (1, 2, 3):
        small.accepts(d, 0.0, Draws(1.0))
        large.accepts(10 * d, 0.0, Draws(1.0))
    assert abs(small.probability(2, 0.3) - large.probability(20, 0.3)) < 1e-12


def anneal_search(full, strategy=None, log=None):
    """A FastSearch over body 'B' (full score 4, reduced 5) with Anneal; confirm scores with full (a dict)."""
    confirmed = []

    def confirm(text):
        confirmed.append(text)
        return full[text], 'full'

    s = search.FastSearch('<', 'B', '>', confirm, 4, log or (lambda *_: None), strategy or search.Anneal())
    s.start(5, 'fast baseline')
    return s, confirmed


def test_anneal_walk_takes_a_worse_variant_without_a_full_build():
    s, confirmed = anneal_search({})
    s.offer('C', 6, 'worse', 1, Draws(0.0))
    assert (s.walk, s.walk_score, s.uphill, s.best, s.best_fast, confirmed) == ('C', 6, 1, 'B', 5, [])
    s.offer('D', 7, 'worse', 2, Draws(0.99))
    assert (s.walk, s.walk_score, s.uphill) == ('C', 6, 1)


def test_anneal_confirms_only_what_beats_the_best_not_the_walk():
    """From a worse position, a variant better than the position but not than
    the best moves the walk; only one that beats the best costs a full build."""
    s, confirmed = anneal_search({'<E>': 3})
    s.offer('C', 7, 'worse', 1, Draws(0.0))
    s.offer('D', 6, 'better than the walk', 2, Draws())
    assert (s.walk, s.walk_score, confirmed) == ('D', 6, [])
    s.offer('E', 4, 'better than the best', 3, Draws())
    assert confirmed == ['<E>']
    assert (s.best, s.best_score, s.best_fast, s.walk, s.walk_score, s.stalled) == ('E', 3, 4, 'E', 4, 0)


def test_anneal_restarts_from_the_best_then_the_original_when_it_stalls():
    lines = []
    body = '\n\tx = a + b;\n\ty = c * d;\n'
    better, worse = '\n\tx = b + a;\n\ty = c * d;\n', '\n\tx = a + b;\n\ty = d * c;\n'
    s = search.FastSearch('<', body, '>', lambda t: (2, 'full'), 4, lines.append, search.Anneal(stall=2),
                           mutations.MUTATIONS)
    s.start(5, 'fast')
    s.offer(better, 4, 'better', 1, Draws())  # confirmed: the new best
    s.offer(worse, 6, 'worse', 2, Draws(0.0))
    assert s.walk == worse and s.stalled == 1
    s.offer('\n\tx = a + b;\n\ty = c;\n', 9, 'worse', 3, Draws(0.0))
    s.propose(random.Random(0), 100)
    assert s.restarts == 1 and any('restart 1 from the best' in l for l in lines)
    s.stalled = 2
    s.propose(random.Random(0), 100)
    assert s.restarts == 2 and any('restart 2 from the original' in l for l in lines)
    assert (s.walk, s.walk_score) == (body, 5)


def test_anneal_restarts_when_the_position_runs_dry_then_ends():
    """When no new variant turns up, the walk restarts with more mutations at
    a time, and the search ends only after its rounds of that."""
    lines = []
    s = search.FastSearch('<', '\n\tx = a + b;\n', '>', lambda t: (9, 'full'), 9, lines.append, search.Anneal(),
                           [mutations.mut_swap_operands])
    s.start(9, 'fast')
    rng = random.Random(4)
    proposals = []
    while True:
        c, n = s.propose(rng, 1000)
        if c is None:
            break
        proposals.append(c)
        s.offer(c, 9, '', n, rng)
    assert proposals == ['\n\tx = b + a;\n']
    assert s.end == 'no new mutations' and s.restarts == search.Anneal().rounds - 1
    assert lines[-1] == 'no new mutations available'


def test_anneal_stub_search_keeps_the_best_confirmed():
    """With a random reduced score and a random full score, the best is always
    the confirmed variant with the lowest full score, and the walk wanders."""
    rng = random.Random(9)
    full = {}

    def confirm(text):
        full.setdefault(text, rng.randrange(1, 30))
        return full[text], 'full'

    class Fast:
        def score_text(self, text):
            return rng.randrange(1, 12), 'fast'

    start, end = reduced.find_body(SOURCE, 0x1234)
    s = search.FastSearch(SOURCE[:start], SOURCE[start:end], SOURCE[end:], confirm, 40, lambda *_: None,
                           search.Anneal(), mutations.MUTATIONS + typed_mutations.TYPED_MUTATIONS, sample_context())
    proposals, propose = [], s.propose
    s.propose = lambda *a: proposals.append(propose(*a)[0]) or (proposals[-1], len(proposals))
    search._work(s, Fast(), random.Random(3), 60, None)
    assert s.tries == 60 and s.uphill > 0
    assert len(set(proposals[:60])) == 60 and SOURCE[start:end] not in proposals  # no variant scored twice
    assert s.best_score == min([40, *full.values()])
    assert s.best == SOURCE[start:end] or full[s.text(s.best)] == s.best_score
