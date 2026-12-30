"""Compile variants of one function together to avoid scoring repeated code.

With --fast --batch K, search.py calls BatchSieve.keys to identify copies
that can reuse a score. With --check-mutations, cli.py calls check_mutations
to count compile failures without linking.
"""
import dataclasses
import difflib
import hashlib
import json
import os
import random
import re
import shutil
import time
from dataclasses import dataclass

import build
import build_lock
from inventory import read_rows
from linkmap import LinkMap
from pe import Pe
from reduced import Image, fields_within, find_body, rel_target
from xbe import FUNCTIONS_CSV, ROOT, xdk_dir

from .context import function_context
from .mutations import MUTATIONS, mut_logical_if, mut_volatile_access
from .scoring import FastScorer, new_scratch, prepare_scratch
from .typed_mutations import TYPED_MUTATIONS, mutate

# Keep the names printed by --check-mutations stable for readers of its reports.
REPORT_NAMES = {mut_logical_if: 'mut_or_split', mut_volatile_access: 'mut_volatile_read'}
DEFAULT_CHECK_BATCH = 64
BATCH_ROUNDS = 8  # rounds of compiling the survivors, excluding diagnostic compiles
COPY_FILE = 'permute_batch_copy_'  # the #line name of a copy, when the copies are named apart
END_FILE = 'permute_batch_end'  # the #line name of what follows the last copy (end-of-file errors)
COPY_ERROR = re.compile(r'(%s(\d+)|%s)\((\d+)\)\s*:\s*((?:fatal )?error[^\n]*)' % (COPY_FILE, END_FILE))
ANY_ERROR = re.compile(r'\((\d+)\)\s*:\s*((?:fatal )?error[^\n]*)')
BATCH_AUDIT = 0.05  # the share of repeats that are scored anyway, to measure hidden changes
COPY_NAME = re.compile(r'__batch\d+|permute_batch_\d+')
COUNTER_NAME = re.compile(r'^(\$SG|\$L|\$T)\d+')  # names the compiler numbers per translation unit


class BatchFailed(Exception):
    """A batch that cannot be built or whose compile errors cannot be traced to individual copies."""


def _declarator(text, va):
    """Return (start, end) so text[start:end] contains the declarator
    after the @retail marker for va, excluding the opening brace."""
    start, _ = find_body(text, va)
    markers = [m for m in re.finditer(r'^[ \t]*//[ \t]*@retail[ \t]+(0x[0-9a-fA-F]+)\b[^\n]*\n', text, re.M)
               if int(m.group(1), 16) == va and m.end() <= start]
    return markers[-1].end(), start - 1


def _line_directive(line, name):
    return '#line %d "%s"\n' % (line, name.replace('\\', '\\\\').replace('"', '\\"'))


def batch_copy(text, va, marked, body, j, static=False, origin=None):
    """Return the definition and Marked record for copy j of the function marked va in text.

    Use body as the replacement body. Rename a free function to <name>__batch<j>.
    Define a method on a struct permute_batch_<j> derived from its class.
    The method cannot access private members of the base class. Set static
    for a static member.

    If build.tu_source stores the original's address in a global, the copy's
    Marked record requests the same treatment to preserve the calling convention.

    If supplied, origin names the file in a #line directive. This puts the
    declarator on its original line so __LINE__ starts at the same value.
    """
    s, e = _declarator(text, va)
    line = text.count('\n', 0, s) + 1
    # Keep newlines when removing inline so __LINE__ in the body stays aligned.
    declarator = re.sub(r'(?<![\w:])(?:inline|__inline|__forceinline)\s+', lambda m: '\n' * m.group(0).count('\n'),
                        text[s:e])
    member = marked.name.rpartition('::')[2]
    escape = marked.standard or marked.retail in build.outside_callees(read_rows(FUNCTIONS_CSV))
    if marked.kind == 'function':
        name = f'{member}__batch{j}'
        renamed, n = re.subn(r'(?<![\w:~])%s(\s*\()' % re.escape(member), name + r'\1', declarator, count=1)
        if not n:
            raise ValueError(f'cannot find {member} in its declarator')
        directive = _line_directive(line, origin) if origin is not None else ''
        return f'{directive}{renamed}{{{body}}}\n', dataclasses.replace(marked, name=name, retail=0, standard=escape)
    if marked.kind != 'method':
        raise ValueError(f'--batch cannot copy a {marked.kind}')
    cls = f'permute_batch_{j}'
    qualified = re.compile(r'(?<![\w:])(?:[A-Za-z_]\w*\s*::\s*)+%s(\s*\()' % re.escape(member))
    if not qualified.search(declarator):
        raise ValueError(f'cannot find {marked.name} in its declarator')
    declaration = ' '.join(qualified.sub(member + r'\1', declarator, count=1).split())
    defined = qualified.sub(f'{cls}::{member}' + r'\1', declarator, count=1)
    struct = f'struct {cls} : {marked.cls} {{ {"static " if static else ""}{declaration}; }};\n'
    if origin is not None:  # the struct takes the line before the declarator's
        struct = _line_directive(line - 1, origin) + struct
    return (f'{struct}{defined}{{{body}}}\n',
            dataclasses.replace(marked, name=f'{cls}::{member}', cls=cls, retail=0, standard=escape))


def _static_method(marked, context):
    """Return True if a static declaration matches the member name.
    Search the source and its headers without checking class scope."""
    member = marked.name.rpartition('::')[2]
    return bool(context and re.search(r'\bstatic\b[^;{}()]*\b%s\s*\(' % re.escape(member), context.text))


def code_key(img, symbol):
    """Return a key for comparing copies of symbol across linked images.

    Hash the code with address fields zeroed, together with each field's
    offset, kind and target. Use an offset for a target inside the copy,
    a symbol name and offset for an external target, and '?' for an
    unknown target. Strip copy numbers and compiler-generated counters.

    Equal keys suggest a repeat. The search audits a sample because
    copies with the same key can score differently when built alone."""
    linkmap, image = img.linkmap, img.image
    start, end = linkmap.extent(symbol)
    code, masked = img.code(symbol)
    data = bytearray(code)
    for offset in masked:
        if 0 <= offset < len(data):
            data[offset] = 0

    def label(va):
        if start <= va < end:
            return f'+{va - start:x}'
        target = linkmap.symbol_at(va)
        if target is None:
            return '?'
        name = COUNTER_NAME.sub(r'\1', COPY_NAME.sub('COPY', target.name))
        return f'{name}+{va - target.va:x}'

    fields = [(f - start, 'r', label(rel_target(image, f))) for f in fields_within(img.relative, start, end)]
    fields += [(f - start, 'a', label(int.from_bytes(image.read(f, 4), 'little')))
               for f in fields_within(img.absolute, start, end)]
    return hashlib.sha1(bytes(data) + repr(sorted(fields)).encode()).hexdigest()


class BatchSieve:
    """Build copies of one function in a FastScorer's scratch tree.

    The search proposes up to k variants per batch. Linking requires a
    previous reduced build because its response file lists the other
    objects to link. Compile-only checks need no previous link."""

    def __init__(self, scorer, k, context=None):
        self.scorer, self.k = scorer, k
        self.root = scorer.root
        self.xdk = os.path.abspath(scorer.xdk or xdk_dir())
        marked = scorer.marked
        if marked.kind not in ('function', 'method'):
            raise SystemExit(f'--batch cannot copy {marked.name}, a {marked.kind}; run without --batch')
        self.static = marked.kind == 'method' and _static_method(marked, context)
        self.stem = os.path.splitext(os.path.basename(marked.path))[0]
        self.own = [m for m in build.marked_sources(self.root) if m.path == marked.path]
        self.folder = os.path.join(self.root, 'build', 'batch')
        self.image = os.path.join(os.path.dirname(scorer.image), 'batch.img')
        self.inputs = None  # build.tu_inputs, read once
        self.errors = {}  # a copy that did not compile -> its first error
        self.seconds = 0.0

    def keys(self, text, bodies, link=True):
        """Build a copy in source text for each replacement body in bodies.
        Return one result per body, in input order.

        A successful copy gets its code key, or True if link is False.
        None means the copy failed to compile. self.errors keeps the first
        error per copy index across calls. Clear it between batches if you
        need diagnostics for the current batch.
        False means no key was available, for example because the linker
        omitted the copy or the retry limit was reached.

        Raise BatchFailed if the batch as a whole cannot be built."""
        started = time.time()
        os.makedirs(self.folder, exist_ok=True)
        if self.inputs is None:
            self.inputs = build.tu_inputs(self.root)
        alive = list(range(len(bodies)))
        keys = [None] * len(bodies)
        with build_lock.writer(os.path.join(self.root, 'build', '.writer.lock')) as lease:
            for _ in range(BATCH_ROUNDS):
                if not alive:
                    break
                source, copies = self._source(text, bodies, alive)
                output = self._compile(text, source, copies, lease)
                if output is None:
                    found = self._link(copies, lease) if link else dict.fromkeys(copies, True)
                    for j in alive:
                        keys[j] = found.get(j, False)
                    alive = []
                    break
                if len(alive) == 1:
                    bad = set(alive)
                    self.errors.setdefault(alive[0], _first_error(output))
                else:
                    bad = self._failing(text, bodies, alive, lease)
                if not bad:  # each half compiles alone: the rest go unkeyed (scored as without --batch)
                    break
                alive = [j for j in alive if j not in bad]
        for j in alive:
            keys[j] = False
        self.seconds += time.time() - started
        return keys

    def _source(self, text, bodies, alive, apart=False):
        """Append a copy to text for each body index in alive.
        Return the combined source and a map from copy index to Marked.

        Normally #line names the original file. For diagnostics, apart=True
        gives each copy a distinct filename and marks the end with END_FILE
        so compiler errors can be traced to individual copies."""
        out, copies = [text if text.endswith('\n') else text + '\n'], {}
        origin = os.path.abspath(os.path.join(self.root, self.scorer.marked.path))  # as build.tu_source names it
        for j in alive:
            definition, copies[j] = batch_copy(text, self.scorer.va, self.scorer.marked, bodies[j], j, self.static,
                                               f'{COPY_FILE}{j}' if apart else origin)
            out.append(definition)
        if apart:
            out.append(_line_directive(1, END_FILE))
        return ''.join(out), copies

    def _failing(self, text, bodies, group, lease, output=None):
        """Return the indices of failing copies and record their first errors.

        Reuse output if the group was compiled with distinct #line filenames.
        Otherwise compile it that way. An unclosed brace can cause errors in
        later copies or at end of file. When the errors implicate several
        copies or the end of the file, compile each half separately.

        Raise BatchFailed if renaming makes the errors disappear or a
        multi-copy group fails without an error in a copy or at EOF."""
        if output is None:
            source, copies = self._source(text, bodies, group, apart=True)
            output = self._compile(text, source, copies, lease)
            if output is None:
                raise BatchFailed('the batch compiles only with its copies named apart')
        named = {}
        for m in COPY_ERROR.finditer(output):
            named.setdefault(END_FILE if m.group(2) is None else int(m.group(2)), m.group(4).strip())
        if len(group) == 1:
            self.errors.setdefault(group[0], named.get(group[0]) or _first_error(output))
            return set(group)
        failing = [j for j in group if j in named]
        if not failing and END_FILE not in named:
            raise BatchFailed('the batch does not compile outside its copies')
        if len(failing) == 1 and END_FILE not in named:
            self.errors.setdefault(failing[0], named[failing[0]])
            return set(failing)
        bad = set()
        for part in (group[:len(group) // 2], group[len(group) // 2:]):
            source, copies = self._source(text, bodies, part, apart=True)
            out = self._compile(text, source, copies, lease)
            if out is not None:
                bad |= self._failing(text, bodies, part, lease, out)
        return bad

    def _compile(self, text, source, copies, lease):
        """Read flags from the original text and compile the combined source
        with stand-in callers for the copies. Return None on success or the
        compiler output on failure. A missing or incomplete object raises
        BatchFailed."""
        source_path = os.path.join(self.folder, f'{self.stem}_batch_source.cpp')
        tu_path = os.path.join(self.folder, f'{self.stem}_batch.cpp')
        with open(source_path, 'w', encoding='utf-8', newline='') as f:
            f.write(source)
        classes, polymorphic, outside = self.inputs
        name = os.path.basename(self.scorer.marked.path)
        with open(os.path.join(self.root, 'config', 'files.json'), encoding='utf-8') as f:
            flags = build.file_flags(text, name, json.load(f))
        marked = self.own + [copies[j] for j in sorted(copies)]
        tu = build.tu_source(os.path.abspath(source_path), marked, self.stem, classes, polymorphic, outside,
                             keep_results='/GL-' in flags)
        # /INCLUDE keeps this function and, through its calls, every copy's stand-in.
        first = len(self.own)
        calls = ' '.join(f'standin_{self.stem}_{first + n}();' for n in range(len(copies)))
        tu += f'extern "C" void __cdecl permute_batch_{self.stem}(void) {{ {calls} }}\n'
        with open(tu_path, 'w', encoding='utf-8', newline='') as f:
            f.write(tu)
        obj = os.path.join(self.folder, f'{self.stem}_batch.obj')
        # Remove the old object in case the compiler exits successfully without writing a new one.
        build.remove_if_present(obj)
        try:
            build.run_tool('CL.Exe', ['/c', *build.compile_flags(build.source_flags(flags)),
                                      *build.include_flags(self.root), tu_path,
                                      '/Fo' + obj], self.root, self.xdk, lease=lease, compiler_output=obj)
        except SystemExit as exc:
            build.remove_if_present(obj)
            return str(exc) or 'CL.Exe failed'
        if not build.object_file_ok(obj):
            raise BatchFailed('the compiler wrote no whole batch object')
        return None

    def _link(self, copies, lease):
        """Link the batch in place of the original object and return code keys by copy index."""
        out = os.path.join(self.root, 'build')
        with open(os.path.join(out, f'link_{build.REDUCED_NAME}.rsp'), encoding='utf-8') as f:
            lines = f.read().splitlines()
        target = f'"{build.tool_arg(os.path.join(out, "obj", self.stem + ".obj"))}"'
        if target not in lines:
            raise BatchFailed('the reduced image was not linked from the source\'s object')
        batch_obj = os.path.join(self.folder, f'{self.stem}_batch.obj')
        lines[lines.index(target)] = f'"{build.tool_arg(batch_obj)}"'
        lines.append(f'/INCLUDE:_permute_batch_{self.stem}')
        response = os.path.join(self.folder, 'link_batch.rsp')
        with open(response, 'w', encoding='utf-8') as f:
            f.write(''.join(line + '\n' for line in lines))
        os.makedirs(os.path.dirname(self.image), exist_ok=True)
        d3d = build.d3d_objects(self.root, self.xdk, lease=lease)
        try:
            # /OPT:NOICF: identical copies stay apart, each under its own name, where the linker would fold
            # them into one body and drop the others' names from the map
            build.run_tool('Link.Exe', build.link_arguments(self.image, response, d3d,
                                                            ['/FORCE:UNRESOLVED', '/OPT:NOICF']),
                           self.root, self.xdk, lease=lease)
        except SystemExit as exc:
            raise BatchFailed(f'the batch does not link: {str(exc)[-300:]}') from None
        img = Image(LinkMap.read(os.path.splitext(self.image)[0] + '.map'), Pe(self.image))
        found = {}
        for j, m in copies.items():
            symbols = img.linkmap.find(m.name)
            if symbols:
                found[j] = code_key(img, symbols[0])
        return found


def _first_error(output):
    """Return the first compiler error or the last 300 characters of output if none matches."""
    m = ANY_ERROR.search(output)
    return m.group(2).strip() if m else output[-300:]


@dataclass
class SieveStats:
    """Counts and build time for a --batch search.

    New and unkeyed variants get individual scores. Repeats reuse a
    previous score. Audits score a sample of repeats individually and
    count a hidden change when the score differs from the stored one.
    Failed copies do not compile."""
    new: int = 0
    repeats: int = 0
    failed: int = 0
    audits: int = 0
    hidden: int = 0
    unkeyed: int = 0
    batches: int = 0
    seconds: float = 0.0


def check_mutations(va, per=8, seed=0, k=DEFAULT_CHECK_BATCH, scratch=None, log=print):
    """Test each mutation on the function at va without linking.

    Draw up to per distinct variants for each mutation and compile them
    in groups of k. Each variant applies one mutation to the original body.

    Return (made, failed, example) keyed by mutation name for mutations
    that produced variants. Count each distinct variant in made and only
    confirmed compile failures in failed. Unknown results count in made alone.
    The example is None or the first failure's error and up to four changed
    lines from its diff.
    """
    owns_scratch = scratch is None
    scratch = scratch or new_scratch()
    try:
        root = os.path.join(scratch, 'check')
        os.makedirs(root, exist_ok=True)
        prepare_scratch(root)
        scorer = FastScorer(va, root, os.path.join(ROOT, 'build', 'permute', f'{va:08x}', 'check', 'reduced.img'))
        with open(os.path.join(ROOT, scorer.marked.path), encoding='utf-8', newline='') as f:
            original = f.read()
        start, end = find_body(original, va)
        body = original[start:end]
        context = function_context(original, start, root)
        sieve = BatchSieve(scorer, k, context)
        rng = random.Random(seed)
        drawn = []
        for mut in MUTATIONS + TYPED_MUTATIONS:
            found = set()
            # Allow eight attempts per requested variant for duplicates and inapplicable changes.
            for _ in range(per * 8):
                out = mutate(body, rng, 1, [mut], context)
                if out is not None and out != body:
                    found.add(out)
                if len(found) >= per:
                    break
            name = REPORT_NAMES.get(mut, mut.__name__)
            drawn += [(name, v) for v in sorted(found)]
        log(f'{len(drawn)} single-mutation variants of {va:#x}, compiled {k} at a time')
        results = {}
        for at in range(0, len(drawn), k):
            chunk = drawn[at:at + k]
            sieve.errors = {}
            keys = sieve.keys(original, [v for _, v in chunk], link=False)
            for j, ((name, variant), key) in enumerate(zip(chunk, keys)):
                made, failed, example = results.get(name, (0, 0, None))
                if key is None and example is None:
                    changed = [l.strip() for l in difflib.unified_diff(body.split('\n'), variant.split('\n'), n=0,
                                                                       lineterm='')
                               if l[:1] in '+-' and l[:3] not in ('+++', '---')]
                    example = (sieve.errors.get(j, ''), changed[:4])
                results[name] = (made + 1, failed + (key is None), example)
        return results
    finally:
        shutil.rmtree(os.path.join(ROOT, 'build', 'permute', f'{va:08x}'), ignore_errors=True)
        if owns_scratch:
            shutil.rmtree(scratch, ignore_errors=True)
