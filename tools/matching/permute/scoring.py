"""Prepare scratch trees under build/permute and score a variant against retail.

Scorer builds the full image and FastScorer builds a reduced one.
"""
import os
import secrets
import shutil

import build
import check
from inventory import read_rows
from linkmap import LinkMap
from pe import Pe
from reduced import fields_within, reduced_units
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path

WORST = 10 ** 6
DEFAULT_TRIES = 200
BUILD_JOBS = max(1, int(os.environ.get('HALO2_BUILD_JOBS') or min(16, os.cpu_count() or 1)))


class Scorer:
    """Builds a scratch root and scores variants of one function's source file.
    image, if given, is where the build links the image (see build.build)."""

    def __init__(self, va, root, xdk=None, image=None):
        self.va, self.root, self.xdk, self.image = va, root, xdk, image
        retail_path = retail_xbe_path()
        if not os.path.exists(retail_path):
            raise SystemExit(f'retail XBE not found at {retail_path}')
        self.retail = Xbe(retail_path)
        self.rows = read_rows(FUNCTIONS_CSV)
        self.row = self.rows.get(va)
        if self.row is None:
            raise SystemExit(f'{va:#x} is not a function start in config/functions.csv')
        self.hi = max(s.va + s.vsize for s in self.retail.sections)
        marked = [m for m in build.marked_sources(root) if m.retail == va]
        if not marked:
            raise SystemExit(f'no @retail {va:#x} marker in src/')
        self.marked = marked[0]
        self.path = os.path.join(root, self.marked.path)

    def build(self):
        """Builds the scratch root: (map path, image path)."""
        if self.image is None:
            return (build.build(self.root, self.xdk, jobs=BUILD_JOBS, reuse=True),
                    os.path.join(self.root, 'build', build.EXE_NAME))
        return build.build(self.root, self.xdk, image=self.image, jobs=BUILD_JOBS, reuse=True), self.image

    def score_text(self, text):
        """Writes text as the source file and returns (score, first-difference text)."""
        with open(self.path, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        try:
            return self.score_image(*self.build())
        except (SystemExit, StopIteration, ValueError, OSError, KeyError):
            return WORST, 'build failed'

    def score_image(self, map_path, exe_path):
        """(score, first-difference text) of the function in a built image."""
        try:
            linkmap = LinkMap.read(map_path)
            image = Pe(exe_path)
            marked = build.marked_sources(self.root)
            stubs = build.stub_sources(self.root)
            standin_calls = check.StandinCalls(linkmap, image, marked)
            identity = check.Identity(linkmap, self.rows, marked + stubs, standin_calls)
            m = next(m for m in marked if m.retail == self.va)
            symbol = check.resolve(linkmap, m, standin_calls)
            # resolve returns None when the linker folded this variant into an
            # identical function, or nothing references it. That is a failed
            # candidate, not a crash: aborting here would throw away the search.
            if symbol is None:
                return WORST, 'not in the image'
            start, end = linkmap.extent(symbol)
            theirs = self.retail.read(self.va, int(self.row['size']))
            absolute, relative = sorted(image.fixups), sorted(linkmap.rel_fixups)
            window = (start - 3, end)
            status, first, lines, length = check.check_function(
                image.read(start, end - start), start, theirs, self.va,
                fields_within(absolute, *window), fields_within(relative, *window), self.retail.base, self.hi, identity)
        except (SystemExit, StopIteration, ValueError, OSError, KeyError):
            return WORST, 'build failed'
        if first is None:
            return 0, 'MATCH'
        wrong = [l for l in lines if l.startswith('  !!')]
        score = max(len(wrong), 1)
        if len(wrong) > 0 and length != len(theirs):
            score += abs(length - len(theirs)) // 4
        return score, wrong[0].strip() if wrong else f'difference at +{first:#x}'


class FastScorer(Scorer):
    """A Scorer that builds a reduced image (see reduced_units): only the
    target's source is recompiled, and the link leaves out most of the program.
    The image is linked to image; include lists symbols the link takes in (see
    library_symbols). Scores come from the same comparison as the full
    image's."""

    def __init__(self, va, root, image, xdk=None, depth=None, include=()):
        super().__init__(va, root, xdk, image)
        self.units = reduced_units(va, self.rows, build.marked_sources(root) + build.stub_sources(root), depth)
        self.include = include

    def build(self):
        return build.build(self.root, self.xdk, units=self.units, image=self.image, include=self.include,
                           jobs=BUILD_JOBS, reuse=True), self.image


def prepare_scratch(scratch):
    # only the build caches: a working tree's build/ also holds reports and images
    for d in ('src', 'include', 'config', *(os.path.join('build', b) for b in ('obj', 'gen', build.D3D_FOLDER))):
        s = os.path.join(ROOT, d)
        if os.path.isdir(s):
            shutil.copytree(s, os.path.join(scratch, d), copy_function=shutil.copy2)
    # A generated stand-in unit names its source by absolute path, so the copies
    # still name the working tree's source. Repoint them at this root's copy, or
    # the build regenerates every unit and recompiles all ~1800 objects before
    # the search's first try.
    gen_dir = os.path.join(scratch, 'build', 'gen')
    for name in (os.listdir(gen_dir) if os.path.isdir(gen_dir) else ()):
        if not name.endswith('.cpp'):
            continue
        path = os.path.join(gen_dir, name)
        with open(path, encoding='utf-8') as f:
            text = f.read()
        fixed = text.replace(ROOT + os.sep, scratch + os.sep)
        if fixed != text:
            with open(path, 'w', encoding='utf-8', newline='') as f:
                f.write(fixed)
    # The working tree's headers can be newer than its objects (a fresh checkout
    # or a header edit since the last build). The copies are exact, so the
    # objects are still valid; stamp them newer than everything copied, or every
    # scratch build recompiles every source. Only the function's edited source
    # (and anything genuinely changed in this scratch) should be stale. An
    # object whose source is newer than it was stale in the working tree
    # already (an edit not yet built there): drop the copy so the scratch
    # builds it, or a stale stub object would define a symbol its edited source
    # now defines too.
    obj_dir = os.path.join(scratch, 'build', 'obj')
    for dirpath, _, names in os.walk(obj_dir):
        for name in names:
            if not name.endswith('.obj'):
                continue
            path = os.path.join(dirpath, name)
            source = _object_source(name[:-len('.obj')], scratch)
            if source and os.path.getmtime(source) > os.path.getmtime(path):
                os.remove(path)
            else:
                os.utime(path, None)


def _object_source(stem, root):
    """The source whose change makes build/obj/<stem>.obj stale, or None when
    no source of that name exists (a generated object, or a source renamed
    since the last build)."""
    if stem.startswith('stubs_'):
        path = os.path.join(root, 'src', 'stubs', stem[len('stubs_'):] + '.cpp')
    elif stem.startswith('standard_'):
        path = os.path.join(root, 'src', stem[len('standard_'):] + '.cpp')
    else:
        path = os.path.join(root, 'src', stem + '.cpp')
    return path if os.path.exists(path) else None


def new_scratch():
    # inside the working tree, not the system temp folder, which sandboxed
    # agents may not be allowed to write
    parent = os.path.join(ROOT, 'build', 'permute')
    os.makedirs(parent, exist_ok=True)
    # not tempfile.mkdtemp: on Windows its folder gets an owner-only ACL, which
    # a sandboxed agent's restricted token can't write into
    while True:
        path = os.path.join(parent, 'scratch_' + secrets.token_hex(4))
        try:
            os.mkdir(path)
            return path
        except FileExistsError:
            pass
