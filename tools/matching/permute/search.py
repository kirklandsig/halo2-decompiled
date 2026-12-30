"""Search for a function body whose compiled code comes closer to retail.

python tools/matching/permute.py VA calls run through cli.main, or run_fast
with --fast. VA is the function's retail address. Lower scores are better.
Both searches return a Result and remove scratch trees they create.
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

SCORE_NOTE = '0 means a match before the separate check of address targets.'


@dataclass
class Result:
    """The original and best full-build scores (baseline and best) and the
    complete source files that produced them (original and text).
    tries counts distinct bodies proposed, excluding the original.
    """
    baseline: int
    best: int
    text: str
    original: str
    tries: int
    seconds: float
    # --fast: baseline and best are still full-build scores; these are the reduced image's
    fast_baseline: int = None
    fast_best: int = None
    confirmations: int = 0
    # --fast collects these statistics. The CLI prints them with --anneal.
    # scores maps each reduced-image score to the number of variants that received it.
    end: str = ''
    uphill: int = 0
    restarts: int = 0
    scores: dict = None
    # --batch: what the batch sieve did (SieveStats)
    sieve: object = None


def run(va, tries=DEFAULT_TRIES, seed=0, time_limit=None, scratch=None, log=print):
    """Score every variant of the function at va with a full build.
    Keep ties so the next mutation can start from a different body.
    The time limit in seconds includes the baseline build.
    """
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
        log(f'baseline score {best_score} ({note}). {SCORE_NOTE}')
        seen = {body}
        done = 0
        while (done < tries and best_score > 0
               and (time_limit is None or time.time() - t0 < time_limit)):
            candidate = None
            # Allow 50 attempts to find an unseen body. Only scoring it costs a try.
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
            seen.add(candidate)
            if score <= best_score:
                if score < best_score:
                    log(f'try {done}: {score} ({note})')
                best_score, best_body = score, candidate
        seconds = time.time() - t0
        return Result(baseline, best_score, prefix + best_body + suffix, original, done, seconds)
    finally:
        if own:
            shutil.rmtree(scratch, ignore_errors=True)


class Greedy:
    """Accept a move if it leaves the reduced-image score unchanged or lowers it."""
    stall = None  # Never restart after a run of unsuccessful tries.
    rounds = 1  # Give up after one round of attempts to find an unseen body.

    def count(self, rng):
        return None  # mutate's own: one or two mutations

    def accepts(self, delta, progress, rng):
        return delta <= 0


class Anneal:
    """--anneal lets the walk accept worse reduced-image scores to escape a local minimum.

    delta is the candidate's score minus the current score. Reject deltas
    at or above WORST // 2 without recording them. Accept any other positive
    delta with probability p ** (delta / typical). typical is the upper median
    of the positive deltas recorded so far, including this one. This scales
    the probability to the size of score changes for the function.
    As progress goes from 0 to 1, p falls exponentially from start to end.
    By default a typical increase has a 1 in 10 chance at the start and
    a 1 in 200 chance at the end.

    Before proposing a body, restart if at least stall scores have arrived
    since the last new best or restart. Alternate between the best and the
    original. Also restart between unsuccessful rounds of proposals.
    Stop when all rounds fail to produce an unseen body.

    Start with one mutation. Each additional mutation has probability more,
    up to four in the first round. Each retry round adds one to that count.
    """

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
        # A failed build scores WORST. Subtracting the current score makes
        # its delta smaller, so use half of WORST as the failure threshold.
        if delta >= WORST // 2:
            return False
        bisect.insort(self.deltas, delta)
        return rng.random() < self.probability(delta, progress)


class FastSearch:
    """Search state shared by all --fast workers.

    walk is the body to mutate next. best is the body with the lowest
    confirmed full-build score. Both start at the original body.
    walk_score and best_fast are their respective reduced-image scores.

    A candidate that beats best_fast needs a full build unless its score
    comes from the batch cache. Skip such cached improvements. confirm takes
    the complete source file and returns its full score and a note. Only a
    lower full score replaces best and moves the walk to it. At or above
    best_fast, the strategy decides whether to move the walk.

    mutate draws from mutations and uses context for type information.
    seen prevents workers from proposing the same body twice. progress()
    gives the fraction of the time or try budget spent.
    """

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
        self.stalled = 0  # scores offered since the last new best or restart
        self.scores = Counter()  # how many variants scored each reduced-image score
        self.uphill = 0  # worse variants the walk took
        self.restarts = 0
        self.end = ''  # why the search ended, when it ended on its own
        self.done = False
        self.codes = {}  # --batch: a code key -> the first (reduced-image score, note, try) recorded for that key
        self.sieve = SieveStats()

    def text(self, body):
        return self.prefix + body + self.suffix

    def start(self, score, note):
        """Set the reduced-image baseline on the first call. Warn if it
        differs from the full baseline or another worker gets a different score."""
        with self.lock:
            if self.fast_baseline is None:
                self.fast_baseline = self.walk_score = self.best_fast = score
                self.log(f'baseline score {score} on the reduced image ({note}). {SCORE_NOTE}')
                if score != self.baseline:
                    self.log(f'warning: the reduced image scores the original {score}, the full image '
                             f'{self.baseline}; reduced-image scores may not follow full ones for this function')
            elif score != self.fast_baseline:
                self.log(f'warning: a worker scored the original {score}, not {self.fast_baseline}')

    def restart(self, why):
        """Restart the walk, alternating between the best body and the original."""
        self.restarts += 1
        to_best = self.restarts % 2 == 1
        self.walk, self.walk_score = (self.best, self.best_fast) if to_best else (self.original, self.fast_baseline)
        self.stalled = 0
        self.log(f'restart {self.restarts} from the {"best" if to_best else "original"} ({why})')

    def propose(self, rng, tries):
        """Return an unseen body and its try number, or (None, None) to stop.
        tries is the limit shared by all workers. Each round allows 50
        attempts to find an unseen body before a restart or the end of the search.
        """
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
                    # Greedy leaves count at None for mutate to choose.
                    # Anneal adds one mutation per retry round.
                    candidate = mutate(self.walk, rng, count and count + round_,
                                       self.mutations, self.context)
                    if candidate is not None and candidate not in self.seen:
                        self.seen.add(candidate)
                        self.tries += 1
                        return candidate, self.tries
            self.log('no new mutations available')
            self.done, self.end = True, 'no new mutations'
            return None, None

    def offer(self, candidate, score, note, try_number, rng=None, confirm=True):
        """Record a candidate's reduced-image score and decide whether to move.

        With confirm=True, a score below best_fast needs a full build.
        With confirm=False, the score comes from a batch repeat. Skip the
        repeat if it beats best_fast so a cached score alone cannot move
        the walk past the confirmed best.

        In either case the strategy decides moves at or above best_fast.
        """
        with self.lock:
            self.stalled += 1
            self.scores[score] += 1
            if not confirm and score < self.best_fast:
                return
            if score >= self.best_fast:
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
                self.log(f'try {try_number}: {score} on the reduced image ({note}), '
                         f'{full} in the full image ({full_note}): '
                         + ('new best' if better else 'rejected'))
                if better:
                    self.best, self.best_score, self.best_fast = candidate, full, score
                    self.walk, self.walk_score = candidate, score
                    self.stalled = 0
                    if full == 0:
                        self.done, self.end = True, 'match'

    def remember(self, key, score, note, try_number):
        """Cache the first reduced-image result recorded for this code key."""
        with self.lock:
            self.sieve.new += 1
            self.codes.setdefault(key, (score, note, try_number))

    def known(self, key):
        """Return the first (score, note, try) cached for this batch code key, or None."""
        with self.lock:
            return self.codes.get(key)

    def audited(self, try_number, score, known):
        """Count a repeat scored independently and report any difference
        from the cached result returned by known()."""
        with self.lock:
            self.sieve.audits += 1
            if score != known[0]:
                self.sieve.hidden += 1
                self.log(f'batch audit: try {try_number} has the code of try {known[2]} '
                         f'({known[0]}) but scores {score} on '
                         'the reduced image: a hidden change')

    def sieve_count(self, what):
        """Count one more variant in the named field of SieveStats."""
        with self.lock:
            setattr(self.sieve, what, getattr(self.sieve, what) + 1)


def _work(search, scorer, rng, tries, deadline):
    """Score proposals one at a time on this worker's reduced image.
    Stop when the shared search ends or the deadline passes.
    """
    if search.fast_baseline is None:
        search.start(*scorer.score_text(search.text(search.original)))
    while deadline is None or time.time() < deadline:
        candidate, try_number = search.propose(rng, tries)
        if candidate is None:
            break
        score, note = scorer.score_text(search.text(candidate))
        search.offer(candidate, score, note, try_number, rng)


def _score_batch(search, scorer, batch, keys, deadline, rng, audit):
    """Pair each (body, try number) with its code key from BatchSieve.keys.
    None means the copy failed to compile. False means it needs an individual
    build. Reuse cached scores except for the fraction audit of repeats
    selected for an independent build.
    """
    for (candidate, try_number), key in zip(batch, keys):
        if search.done or (deadline is not None and time.time() >= deadline):
            break
        if key is None:
            search.sieve_count('failed')
            search.offer(candidate, WORST, 'its copy does not compile', try_number, rng)
            continue
        known = search.known(key) if key else None
        if known is not None and rng.random() >= audit:
            search.sieve_count('repeats')
            search.offer(candidate, known[0], f'the code of try {known[2]}: {known[1]}',
                         try_number, rng, confirm=False)
            continue
        score, note = scorer.score_text(search.text(candidate))
        if known is not None:
            search.audited(try_number, score, known)
        elif key:
            search.remember(key, score, note, try_number)
        else:
            search.sieve_count('unkeyed')
        search.offer(candidate, score, note, try_number, rng)


def _work_batch(search, scorer, sieve, rng, tries, deadline, audit=BATCH_AUDIT):
    """Build up to sieve.k proposals together to identify repeated code.
    Include the original in the first batch to seed the score cache.
    If it yields no key, score proposals individually for the rest of this worker's run.
    """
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
            candidate, try_number = search.propose(rng, tries)
            if candidate is None:
                break
            batch.append((candidate, try_number))
        if not batch:
            break
        # Put the original last so keys.pop() leaves one key per proposal.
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
                for candidate, try_number in batch:
                    search.offer(candidate, *scorer.score_text(search.text(candidate)),
                                 try_number, rng)
                return _work(search, scorer, rng, tries, deadline)
            with search.lock:
                # Try numbers start at 1. Reserve 0 for the original.
                search.codes.setdefault(key, (search.fast_baseline, 'the original', 0))
        _score_batch(search, scorer, batch, keys, deadline, rng, audit)
        with search.lock:
            search.sieve.batches, search.sieve.seconds = (search.sieve.batches + 1,
                                                          search.sieve.seconds + sieve.seconds)
            sieve.seconds = 0.0


def _fast_baseline_check(va, fast_baseline, baseline, allow_mismatch=False, log=print):
    """Stop if the two images score the original differently.
    With allow_mismatch, warn and continue. A full build must still confirm
    any improvement before it becomes the best.
    """
    if fast_baseline != baseline:
        if not allow_mismatch:
            raise SystemExit(
                f'--fast stopped because the baseline scores differ. The reduced image scored {fast_baseline} '
                f'and the full image scored {baseline}. Run without --fast using python3 tools/matching/permute.py {va:#x}')
        log(f'warning: the reduced image scores the original {fast_baseline}, the full image {baseline}; '
            'searching the reduced score anyway (--allow-mismatch), each improvement confirmed by a full build')


def context_units(context, rows, marked, depth=None):
    """Return the union of the source paths needed by the addresses in context.
    Follow each function's callees to depth levels, or all levels if depth
    is None. Include stub sources but stop at stubs and unmarked addresses.
    This lets the target build alongside its callers or siblings.
    """
    units = set()
    for va in context:
        units |= reduced_units(va, rows, marked, depth)
    return units


def _prepare_scorers(va, scratch, images, jobs, depth, context):
    """Return one shared full scorer and a separate reduced scorer for each worker.

    Each scorer has its own tree under scratch and writes its image under
    images. Add the sources for the --context addresses to every reduced build.
    """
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
    """Return the original's full and reduced scores after checking agreement.

    Use the full link map to include library objects and sources that
    constrain the calling conventions of the target and its direct callees.
    Configure every reduced scorer, then measure the baseline with the first.
    """
    t0 = time.time()
    baseline, note = full.score_text(original)
    log(f'baseline score {baseline} in the full image ({note}, {time.time() - t0:.0f}s). {SCORE_NOTE}')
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
    log(f'baseline score {fast_baseline} on the reduced image ({fast_note})')
    log(f'reduced image: {len(scorers[0].units)} sources: ' + ', '.join(sorted(scorers[0].units)))
    return baseline, fast_baseline


def run_fast(va, tries=None, seed=0, time_limit=None, scratch=None, log=print, jobs=1, depth=None, anneal=False,
             context=(), allow_mismatch=False, batch=None, audit=BATCH_AUDIT):
    """Score in parallel on reduced images, confirming improvements on the full one.

    Each worker gets its own scratch root and seed. Workers share the try
    limit. The time limit in seconds starts after both baseline builds.
    With a time limit and no try limit, workers can make as many proposals
    as time permits. Return the best confirmed result.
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
        # The mutation context describes C++ types. The --context addresses
        # above determine which extra sources the reduced images build.
        anneal_options = dict(strategy=Anneal(), mutations=MUTATIONS + TYPED_MUTATIONS,
                              context=function_context(original, start, full.root)) if anneal else {}
        search = FastSearch(original[:start], original[start:end], original[end:], full.score_text, baseline, log,
                            fast_baseline=fast_baseline, **anneal_options)
        t0 = time.time()
        deadline = None if time_limit is None else t0 + time_limit
        if time_limit is not None:
            search.progress = lambda: (time.time() - t0) / time_limit
        elif tries != float('inf'):
            search.progress = lambda: search.tries / tries
        if batch:
            typed = search.context
            if typed is None and full.marked.kind == 'method':
                typed = function_context(original, start, full.root)
            sieves = [BatchSieve(s, batch, typed) for s in scorers]
            work_items = [(_work_batch, (search, s, sieve, random.Random(seed + k), tries, deadline, audit))
                          for k, (s, sieve) in enumerate(zip(scorers, sieves))]
        else:
            work_items = [(_work, (search, s, random.Random(seed + k), tries, deadline)) for k, s in enumerate(scorers)]
        with ThreadPoolExecutor(jobs) as pool:
            work = [pool.submit(f, *a) for f, a in work_items]
            try:
                for w in work:
                    w.result()  # Re-raise this worker's exception in the main thread.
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
