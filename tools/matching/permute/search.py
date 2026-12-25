"""Search for lower scores with greedy or annealing workers.

run and run_fast return the best full-build result and clean up scratch files.
"""
import bisect
import os
import random
import shutil
import threading
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass

import build
import check
from linkmap import LinkMap
from pe import Pe
from reduced import find_body, library_symbols, pinning_units, reduced_units
from xbe import ROOT

from .batch import BATCH_AUDIT, BatchFailed, BatchSieve, SieveStats
from .context import function_context
from .mutations import MUTATIONS
from .scoring import DEFAULT_TRIES, FastScorer, Scorer, WORST, new_scratch, prepare_scratch
from .typed_mutations import TYPED_MUTATIONS, mutate


@dataclass
class Result:
    baseline: int
    best: int
    text: str
    original: str
    tries: int
    seconds: float
    note: str = ''
    # --fast: baseline and best are still full-build scores; these are the reduced image's
    fast_baseline: int = None
    fast_best: int = None
    confirmations: int = 0
    # --anneal: why the search ended, worse variants the walk took, restarts,
    # and how many variants scored each reduced-image score
    end: str = ''
    uphill: int = 0
    restarts: int = 0
    scores: dict = None
    # --batch: what the batch sieve did (SieveStats)
    sieve: object = None


def run(va, tries=DEFAULT_TRIES, seed=0, time_limit=None, scratch=None, log=print):
    rng = random.Random(seed)
    own = scratch is None
    scratch = scratch or new_scratch()
    try:
        prepare_scratch(scratch)
        scorer = Scorer(va, scratch)
        with open(os.path.join(ROOT, scorer.marked.path), encoding='utf-8', newline='') as f:
            original = f.read()
        start, end = find_body(original, va)
        prefix, body, suffix = original[:start], original[start:end], original[end:]
        t0 = time.time()
        best_score, note = scorer.score_text(original)
        baseline, best_body = best_score, body
        log(f'baseline: {best_score} differing instructions ({note})')
        seen = {body: best_score}
        done = 0
        while done < tries and best_score > 0 and (time_limit is None or time.time() - t0 < time_limit):
            candidate = None
            for _ in range(50):
                candidate = mutate(best_body, rng)
                if candidate is not None and candidate not in seen:
                    break
                candidate = None
            if candidate is None:
                log('no new mutations available')
                break
            done += 1
            score, note = scorer.score_text(prefix + candidate + suffix)
            seen[candidate] = score
            if score <= best_score:
                if score < best_score:
                    log(f'try {done}: {score} ({note})')
                best_score, best_body = score, candidate
        seconds = time.time() - t0
        return Result(baseline, best_score, prefix + best_body + suffix, original, done, seconds, note)
    finally:
        if own:
            shutil.rmtree(scratch, ignore_errors=True)


class Greedy:
    """The default walk: a variant becomes the position when its reduced-image
    score is no worse than the position's, and the search ends when the
    position has no new variants."""
    stall = None  # tries without a new best before a restart: never
    rounds = 1  # rounds of 50 attempts at a new variant before the search gives up

    def count(self, rng):
        return None  # mutate's own: one or two mutations

    def accepts(self, delta, progress, rng):
        return delta <= 0


class Anneal:
    """--anneal: simulated annealing on the reduced image's scores. A variant
    that scores delta worse than the position still becomes the position with
    probability p ** (delta / typical): typical is the median of the worse
    deltas seen so far (a failed build aside, which is never taken), and p
    falls from start to end as the run goes on (progress, 0 to 1). So a
    typical worse variant is taken one time in ten at first and one in two
    hundred at the end, whatever the scale of a function's scores: a near
    miss's neighbours score 3 to 20 worse, where a fixed temperature takes
    none or all. After stall tries without a new best the walk restarts,
    from the best and from the original in turn; so it does when the position
    has no new variants, with one more mutation each round, and the search
    ends only when rounds of that find nothing new. A proposal applies one
    mutation, or sometimes two to four."""

    def __init__(self, start=0.1, end=0.005, stall=30, rounds=4, more=0.35):
        self.start, self.end, self.stall, self.rounds, self.more = start, end, stall, rounds, more
        self.deltas = []  # the worse deltas seen, sorted

    def probability(self, delta, progress):
        p = self.start * (self.end / self.start) ** min(max(progress, 0.0), 1.0)
        typical = self.deltas[len(self.deltas) // 2] if self.deltas else 1
        return p ** (delta / typical)

    def count(self, rng):
        n = 1
        while n < 4 and rng.random() < self.more:
            n += 1
        return n

    def accepts(self, delta, progress, rng):
        if delta <= 0:
            return True
        if delta >= WORST // 2:  # a failed build
            return False
        bisect.insort(self.deltas, delta)
        return rng.random() < self.probability(delta, progress)


class FastSearch:
    """The state of a --fast search, shared by its workers. The search walks on
    scores from the reduced image: strategy (Greedy, the default, or Anneal)
    says whether a variant becomes the walk's position. A variant that scores
    better than the best's reduced-image score is first confirmed: confirm (a
    full build) scores it, and it becomes the best, and the position, only
    when that score beats the best's full score. The best is the only variant
    ever written, so every written variant's score comes from a full build:
    baseline, the original's full score, to start with. Variants come from
    mutate with mutations and context; seen holds every variant proposed, so
    none is scored twice. progress (0 to 1) is how far the run has gone."""

    def __init__(self, prefix, body, suffix, confirm, baseline, log=print, strategy=None, mutations=None,
                 context=None, fast_baseline=None):
        self.prefix, self.original, self.suffix = prefix, body, suffix
        self.confirm, self.log = confirm, log
        self.strategy = strategy or Greedy()
        self.mutations, self.context = mutations, context
        self.progress = lambda: 0.0
        self.lock = threading.Lock()  # guards the state below
        self.confirming = threading.Lock()  # one full build at a time
        self.walk, self.walk_score = body, fast_baseline  # the position and its reduced-image score
        self.fast_baseline = fast_baseline
        self.best, self.best_score = body, baseline  # the best and its full-build score
        self.best_fast = fast_baseline  # the best's reduced-image score
        self.baseline = baseline
        self.seen = {body}
        self.tries = 0
        self.confirmations = 0
        self.stalled = 0  # tries since the last new best or restart
        self.scores = Counter()  # how many variants scored each reduced-image score
        self.uphill = 0  # worse variants the walk took
        self.restarts = 0
        self.end = ''  # why the search ended, when it ended on its own
        self.done = False
        self.codes = {}  # --batch: a code key -> (reduced-image score, note, try) of the first variant with that code
        self.sieve = SieveStats()

    def text(self, body):
        return self.prefix + body + self.suffix

    def start(self, score, note):
        """Records the original's reduced-image score (the caller may already
        have scored it, so each worker does not)."""
        with self.lock:
            if self.fast_baseline is None:
                self.fast_baseline = self.walk_score = self.best_fast = score
                self.log(f'baseline: {score} differing instructions on the reduced image ({note})')
                if score != self.baseline:
                    self.log(f'warning: the reduced image scores the original {score}, the full image '
                             f'{self.baseline}; reduced-image scores may not follow full ones for this function')
            elif score != self.fast_baseline:
                self.log(f'warning: a worker scored the original {score}, not {self.fast_baseline}')

    def restart(self, why):
        """Moves the walk back to the best or, every other time, the original."""
        self.restarts += 1
        to_best = self.restarts % 2 == 1
        self.walk, self.walk_score = (self.best, self.best_fast) if to_best else (self.original, self.fast_baseline)
        self.stalled = 0
        self.log(f'restart {self.restarts} from the {"best" if to_best else "original"} ({why})')

    def propose(self, rng, tries):
        """(a new variant of the position, its try number), or (None, None) when
        the search is over or no new variant turns up."""
        with self.lock:
            if self.done or self.tries >= tries:
                if not self.done:
                    self.end = 'tries'
                return None, None
            if self.strategy.stall is not None and self.stalled >= self.strategy.stall:
                self.restart(f'no new best in {self.stalled} tries')
            for round_ in range(self.strategy.rounds):
                if round_:
                    self.restart('no new variants of the position')
                for _ in range(50):
                    count = self.strategy.count(rng)
                    candidate = mutate(self.walk, rng, count and count + round_, self.mutations, self.context)
                    if candidate is not None and candidate not in self.seen:
                        self.seen.add(candidate)
                        self.tries += 1
                        return candidate, self.tries
            self.log('no new mutations available')
            self.done, self.end = True, 'no new mutations'
            return None, None

    def offer(self, candidate, score, note, n, rng=None, confirm=True):
        """Takes a variant's reduced-image score: confirms it if it beats the
        best's, else lets the strategy say whether the walk moves to it.
        confirm False (a --batch repeat, whose code was already offered) never
        confirms: the strategy alone says whether the walk moves to it, unless
        it scores under the best's reduced-image score: its code's first
        variant was then confirmed, and the full image rejected it (the best's
        reduced-image score only falls), so it is skipped, as that variant
        was; the walk never sits on a code the full image did not take."""
        with self.lock:
            self.stalled += 1
            self.scores[score] += 1
            if not confirm and score < self.best_fast:
                return
            if score >= self.best_fast or not confirm:
                delta = score - self.walk_score
                if self.strategy.accepts(delta, self.progress(), rng):
                    self.uphill += delta > 0
                    self.walk, self.walk_score = candidate, score
                return
        with self.confirming:
            with self.lock:
                if self.done or score >= self.best_fast:  # another worker moved on meanwhile
                    return
            full, full_note = self.confirm(self.text(candidate))
            with self.lock:
                self.confirmations += 1
                better = full < self.best_score
                self.log(f'try {n}: {score} on the reduced image ({note}), {full} in the full image ({full_note}): '
                         + ('new best' if better else 'rejected'))
                if better:
                    self.best, self.best_score, self.best_fast = candidate, full, score
                    self.walk, self.walk_score = candidate, score
                    self.stalled = 0
                    if full == 0:
                        self.done, self.end = True, 'match'

    def remember(self, key, score, note, n):
        """--batch: try n, the first variant with the code key, scored score."""
        with self.lock:
            self.sieve.new += 1
            self.codes.setdefault(key, (score, note, n))

    def known(self, key):
        """--batch: (score, note, try) of the first variant with the code key, or None."""
        with self.lock:
            return self.codes.get(key)

    def audited(self, n, score, known):
        """--batch: try n, whose code is known's, scored score anyway."""
        with self.lock:
            self.sieve.audits += 1
            if score != known[0]:
                self.sieve.hidden += 1
                self.log(f'batch audit: try {n} has the code of try {known[2]} ({known[0]}) but scores {score} on '
                         'the reduced image: a hidden change')

    def sieve_count(self, what):
        """--batch: counts one more variant in SieveStats field what."""
        with self.lock:
            setattr(self.sieve, what, getattr(self.sieve, what) + 1)


def _work(search, scorer, rng, tries, deadline):
    """One worker of a --fast search."""
    if search.fast_baseline is None:
        search.start(*scorer.score_text(search.text(search.original)))
    while deadline is None or time.time() < deadline:
        candidate, n = search.propose(rng, tries)
        if candidate is None:
            break
        score, note = scorer.score_text(search.text(candidate))
        search.offer(candidate, score, note, n, rng)


def _score_batch(search, scorer, batch, keys, deadline, rng, audit):
    for (candidate, n), key in zip(batch, keys):
        if search.done or (deadline is not None and time.time() >= deadline):
            break  # a match, or the time is up: the rest of the batch is not scored
        if key is None:
            search.sieve_count('failed')
            search.offer(candidate, WORST, 'its copy does not compile', n, rng)
            continue
        known = search.known(key) if key else None
        if known is not None and rng.random() >= audit:
            search.sieve_count('repeats')
            search.offer(candidate, known[0], f'the code of try {known[2]}: {known[1]}', n, rng, confirm=False)
            continue
        score, note = scorer.score_text(search.text(candidate))
        if known is not None:
            search.audited(n, score, known)
        elif key:
            search.remember(key, score, note, n)
        else:
            search.sieve_count('unkeyed')
        search.offer(candidate, score, note, n, rng)


def _work_batch(search, scorer, sieve, rng, tries, deadline, audit=BATCH_AUDIT):
    """One worker of a --fast --batch search: proposes sieve.k variants at a
    time, keys them in one batch, gives each repeat the score of the code's
    first variant, and scores the rest on the reduced image (scorer)."""
    if search.fast_baseline is None or not os.path.exists(
            os.path.join(scorer.root, 'build', f'link_{build.REDUCED_NAME}.rsp')):
        # the batch links with the objects of this scorer's reduced image, so it must have linked one
        score, note = scorer.score_text(search.text(search.original))
        if search.fast_baseline is None:
            search.start(score, note)
    original_keyed = False
    while deadline is None or time.time() < deadline:
        batch = []
        while len(batch) < sieve.k:
            candidate, n = search.propose(rng, tries)
            if candidate is None:
                break
            batch.append((candidate, n))
        if not batch:
            break
        bodies = [c for c, _ in batch] + ([] if original_keyed else [search.original])
        try:
            keys = sieve.keys(search.text(search.original), bodies)
        except (BatchFailed, ValueError) as exc:  # ValueError: batch_copy cannot copy the function
            search.log(f'batch: {exc}; scoring its variants one by one')
            keys = [False] * len(bodies)
        if not original_keyed:
            original_keyed = True
            key = keys.pop()
            if not key:
                search.log('batch: the batch image holds no code for the original\'s copy; scoring every variant '
                           'one by one')
                for candidate, n in batch:
                    search.offer(candidate, *scorer.score_text(search.text(candidate)), n, rng)
                return _work(search, scorer, rng, tries, deadline)
            with search.lock:
                search.codes.setdefault(key, (search.fast_baseline, 'the original', 0))
        _score_batch(search, scorer, batch, keys, deadline, rng, audit)
        with search.lock:
            search.sieve.batches, search.sieve.seconds = (search.sieve.batches + 1,
                                                          search.sieve.seconds + sieve.seconds)
            sieve.seconds = 0.0


def _fast_baseline_check(va, fast_baseline, baseline, allow_mismatch=False, log=print):
    """--fast may only search when its reduced image scores the original the
    same as the full image; otherwise it would optimise the wrong score.
    allow_mismatch searches anyway, for a draft too far from retail for a plain
    full search; every improvement is still confirmed by a full build."""
    if fast_baseline != baseline:
        if not allow_mismatch:
            raise SystemExit(
                f'the reduced image scores the original {fast_baseline} differing instructions, the full image '
                f'{baseline}: --fast cannot search this function. Run without --fast: python tools/matching/permute.py {va:#x}')
        log(f'warning: the reduced image scores the original {fast_baseline}, the full image {baseline}; '
            'searching the reduced score anyway (--allow-mismatch), each improvement confirmed by a full build')


def context_units(context, rows, marked, depth=None):
    """The sources a reduced image adds for each context function: its own
    units (reduced_units), so a search can reproduce a function that only
    builds as retail does beside its callers or siblings."""
    units = set()
    for va in context:
        units |= reduced_units(va, rows, marked, depth)
    return units


def _prepare_scorers(va, scratch, images, jobs, depth, context):
    names = ['full', *(f'fast{k}' for k in range(jobs))]
    roots = [os.path.join(scratch, name) for name in names]
    for root in roots:
        os.makedirs(root, exist_ok=True)
        prepare_scratch(root)
    full = Scorer(va, roots[0], image=os.path.join(images, 'full', 'halo2.img'))
    scorers = [FastScorer(va, root, os.path.join(images, name, 'reduced.img'), depth=depth)
               for name, root in zip(names[1:], roots[1:])]
    if context:
        marked = build.marked_sources(full.root) + build.stub_sources(full.root)
        extra = context_units(context, full.rows, marked, depth)
        for scorer in scorers:
            scorer.units |= extra
    return full, scorers


def _baselines(va, full, scorers, original, allow_mismatch, log):
    t0 = time.time()
    baseline, note = full.score_text(original)
    log(f'baseline: {baseline} differing instructions in the full image ({note}; {time.time() - t0:.0f}s)')
    map_path = os.path.splitext(full.image)[0] + '.map'
    if baseline < WORST and os.path.exists(map_path):
        linkmap, image = LinkMap.read(map_path), Pe(full.image)
        symbol = check.resolve(linkmap, full.marked,
                               check.StandinCalls(linkmap, image, build.marked_sources(full.root)))
        include = library_symbols(linkmap)
        pinning = pinning_units(linkmap, image, [symbol], build.source_objects(full.root))
        for scorer in scorers:
            scorer.include = include
            scorer.units |= pinning
    fast_baseline, fast_note = scorers[0].score_text(original)
    _fast_baseline_check(va, fast_baseline, baseline, allow_mismatch, log)
    log(f'baseline: {fast_baseline} differing instructions on the reduced image ({fast_note})')
    log(f'reduced image: {len(scorers[0].units)} sources: ' + ', '.join(sorted(scorers[0].units)))
    return baseline, fast_baseline


def run_fast(va, tries=None, seed=0, time_limit=None, scratch=None, log=print, jobs=1, depth=None, anneal=False,
             context=(), allow_mismatch=False, batch=None, audit=BATCH_AUDIT):
    """Score in parallel on reduced images, confirming improvements on the full one.

    Each worker gets its own scratch root and seed. Time limits start after
    both baseline builds, so the initial compile never consumes a search.
    """
    if tries is None:
        tries = DEFAULT_TRIES if time_limit is None else float('inf')
    own = scratch is None
    scratch = scratch or new_scratch()
    images = os.path.join(ROOT, 'build', 'permute', f'{va:08x}')
    try:
        full, scorers = _prepare_scorers(va, scratch, images, jobs, depth, context)
        with open(os.path.join(ROOT, full.marked.path), encoding='utf-8', newline='') as f:
            original = f.read()
        start, end = find_body(original, va)
        baseline, fast_baseline = _baselines(va, full, scorers, original, allow_mismatch, log)
        walk = dict(strategy=Anneal(), mutations=MUTATIONS + TYPED_MUTATIONS,
                    context=function_context(original, start, full.root)) if anneal else {}
        search = FastSearch(original[:start], original[start:end], original[end:], full.score_text, baseline, log,
                            fast_baseline=fast_baseline, **walk)
        t0 = time.time()
        deadline = None if time_limit is None else t0 + time_limit
        if time_limit is not None:
            search.progress = lambda: (time.time() - t0) / time_limit
        elif tries != float('inf'):
            search.progress = lambda: search.tries / tries
        if batch:
            typed = function_context(original, start, full.root) if full.marked.kind == 'method' else None
            sieves = [BatchSieve(s, batch, typed) for s in scorers]
            work_items = [(_work_batch, (search, s, sieve, random.Random(seed + k), tries, deadline, audit))
                          for k, (s, sieve) in enumerate(zip(scorers, sieves))]
        else:
            work_items = [(_work, (search, s, random.Random(seed + k), tries, deadline)) for k, s in enumerate(scorers)]
        with ThreadPoolExecutor(jobs) as pool:
            work = [pool.submit(f, *a) for f, a in work_items]
            try:
                for w in work:
                    w.result()  # a worker's exception, or Ctrl-C, stops the others after their current try
            finally:
                search.done = True
        return Result(search.baseline, search.best_score, search.text(search.best), original, search.tries,
                      time.time() - t0, fast_baseline=search.fast_baseline, fast_best=search.best_fast,
                      confirmations=search.confirmations, end=search.end or 'time limit', uphill=search.uphill,
                      restarts=search.restarts, scores=dict(search.scores), sieve=search.sieve if batch else None)
    finally:
        shutil.rmtree(images, ignore_errors=True)
        if own:
            shutil.rmtree(scratch, ignore_errors=True)
