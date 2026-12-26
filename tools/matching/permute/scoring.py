"""Prepare scratch trees under build/permute and score a variant against retail.

search.run scores each variant with Scorer. search.run_fast uses FastScorer
for reduced builds and Scorer to confirm improvements with a full build.
Pass score_text the complete source file. Lower scores are better.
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

WORST = 10 ** 6  # failure score for a variant that cannot be built or compared
DEFAULT_TRIES = 200
# Compilers per scratch build, separate from --jobs search workers. The default caps parallelism at 16.
BUILD_JOBS = max(1, int(os.environ.get('HALO2_BUILD_JOBS') or min(16, os.cpu_count() or 1)))


class Scorer:
    """Score the function at retail address va in a root populated by prepare_scratch.
    xdk selects the SDK directory. image overrides the output path for the full build."""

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
        """Build the scratch tree and return (linker map path, image path)."""
        if self.image is None:
            return (build.build(self.root, self.xdk, jobs=BUILD_JOBS, reuse=True),
                    os.path.join(self.root, 'build', build.EXE_NAME))
        return build.build(self.root, self.xdk, image=self.image, jobs=BUILD_JOBS, reuse=True), self.image

    def score_text(self, text):
        """Overwrite the scratch source file with text, build it and return (score, diagnostic)."""
        with open(self.path, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        try:
            return self.score_image(*self.build())
        except (SystemExit, StopIteration, ValueError, OSError, KeyError):
            return WORST, 'build failed'

    def score_image(self, map_path, exe_path):
        """Return (score, diagnostic) for the target in a linked image.
        A match from check_function scores zero. The diagnostic describes the
        match, the first reported difference or the failure that gave WORST.
        The checker's separate pass over address targets does not run here."""
        try:
            linkmap = LinkMap.read(map_path)
            image = Pe(exe_path)
            marked = build.marked_sources(self.root)
            stubs = build.stub_sources(self.root)
            standin_calls = check.StandinCalls(linkmap, image, marked)
            identity = check.Identity(linkmap, self.rows, marked + stubs, standin_calls)
            m = next(m for m in marked if m.retail == self.va)
            symbol = check.resolve(linkmap, m, standin_calls)
            # The linker can fold identical functions together or omit an unreferenced function.
            # Reject this variant and let the search continue.
            if symbol is None:
                return WORST, 'not in the image'
            start, end = linkmap.extent(symbol)
            theirs = self.retail.read(self.va, int(self.row['size']))
            absolute, relative = sorted(image.fixups), sorted(linkmap.rel_fixups)
            # A four-byte fixup can start three bytes before the function and still overlap it.
            window = (start - 3, end)
            status, first, lines, length = check.check_function(
                image.read(start, end - start), start, theirs, self.va,
                fields_within(absolute, *window), fields_within(relative, *window), self.retail.base, self.hi, identity)
        except (SystemExit, StopIteration, ValueError, OSError, KeyError):
            return WORST, 'build failed'
        if first is None:
            return 0, 'MATCH'
        # Count differing listing lines and add one point per four whole bytes of length difference.
        # A difference with no flagged line scores 1, so only a match scores 0.
        wrong = [l for l in lines if l.startswith('  !!')]
        score = max(len(wrong), 1)
        if len(wrong) > 0 and length != len(theirs):
            score += abs(length - len(theirs)) // 4
        return score, wrong[0].strip() if wrong else f'difference at +{first:#x}'


class FastScorer(Scorer):
    """Score a reduced image with the same comparison as Scorer.
    reduced_units selects the target's source and follows its callees up to
    depth levels (None follows all levels). The build recompiles stale units.
    image gives the output path. include names symbols the linker must keep
    to bring in their library objects (see reduced.library_symbols)."""

    def __init__(self, va, root, image, xdk=None, depth=None, include=()):
        super().__init__(va, root, xdk, image)
        self.units = reduced_units(va, self.rows, build.marked_sources(root) + build.stub_sources(root), depth)
        self.include = include

    def build(self):
        return build.build(self.root, self.xdk, units=self.units, image=self.image, include=self.include,
                           jobs=BUILD_JOBS, reuse=True), self.image


def prepare_scratch(scratch):
    """Populate an empty scratch directory with sources, headers, configuration
    and reusable build caches. Leave reports and linked images in the working tree."""
    for d in ('src', 'include', 'config', *(os.path.join('build', b) for b in ('obj', 'gen', build.D3D_FOLDER))):
        s = os.path.join(ROOT, d)
        if os.path.isdir(s):
            shutil.copytree(s, os.path.join(scratch, d), copy_function=shutil.copy2)
    # Generated stand-ins include their source by absolute path. Point them at
    # the scratch copies so build.write_if_changed can reuse the generated files.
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
    # Drop objects older than their own source. A stale stub can otherwise
    # define the same symbol as a newly decompiled function.
    # Give the remaining objects the current timestamp to avoid rebuilding
    # everything for a newer header. This assumes the cached objects already
    # reflect the copied headers and build configuration.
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
    """Return the source path for build/obj/<stem>.obj under root, or None if it has no corresponding .cpp file."""
    if stem.startswith('stubs_'):
        path = os.path.join(root, 'src', 'stubs', stem[len('stubs_'):] + '.cpp')
    elif stem.startswith('standard_'):
        path = os.path.join(root, 'src', stem[len('standard_'):] + '.cpp')
    else:
        path = os.path.join(root, 'src', stem + '.cpp')
    return path if os.path.exists(path) else None


def new_scratch():
    """Create an empty directory under build/permute and return its path.
    The caller removes it after the search. Sandboxed agents may lack write
    access to the system temporary directory."""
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
