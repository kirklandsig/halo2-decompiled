"""Choose the sources and library objects for a reduced checker image.

Start with reduced_units() and pinning_units() for the callees and callers
that check.py --fast and the permuter keep to preserve calling conventions.
library_symbols() selects library objects. named_bodies() and named_units()
find dependencies by name in C++ function bodies.

Image and FullBuild pair a linked image with its symbol map. The source
scanners skip_comment_or_literal(), match_brace() and find_body() locate
C++ bodies without counting braces in comments or literals.
"""
import bisect
import os
import re

import build
import source_tree
from linkmap import LinkMap, plain_name
from pe import Pe


def skip_comment_or_literal(text, i):
    """Return the index past a comment or quoted literal at i, or i if neither starts there."""
    if text.startswith('//', i):
        j = text.find('\n', i)
        return len(text) if j < 0 else j
    if text.startswith('/*', i):
        j = text.find('*/', i + 2)
        return len(text) if j < 0 else j + 2
    if text[i] in '"\'':
        q, j = text[i], i + 1
        while j < len(text) and text[j] != q:
            j += 2 if text[j] == '\\' else 1
        return j + 1
    return i


def match_brace(text, open_index):
    """The index of the '}' matching the '{' at open_index."""
    depth, i = 0, open_index
    while i < len(text):
        j = skip_comment_or_literal(text, i)
        if j != i:
            i = j
            continue
        if text[i] == '{':
            depth += 1
        elif text[i] == '}':
            depth -= 1
            if depth == 0:
                return i
        i += 1
    raise ValueError('unbalanced braces')


def find_body(text, va):
    """(start, end) such that text[start:end] is the body of the function marked
    "// @retail <va>" (or "// @retail <va> standard"): the text between its braces."""
    for m in re.finditer(r'^[ \t]*//[ \t]*@retail[ \t]+(0x[0-9a-fA-F]+)(?:[ \t]+standard)?[ \t]*\r?$', text, re.M):
        if int(m.group(1), 16) != va:
            continue
        i = m.end()
        while i < len(text):
            j = skip_comment_or_literal(text, i)
            if j != i:
                i = j
            elif text[i] == '{':
                return i + 1, match_brace(text, i)
            else:
                i += 1
    raise ValueError(f'no function marked @retail {va:#x}')


def reduced_units(va, rows, markers, depth=None):
    """Return the source paths to pass to build(units=...) when scoring va.
    Start with va's source and follow the calls column of config/functions.csv.
    Depth 0 keeps just the target, 1 adds its direct callees and None follows
    every reachable marked callee. Include @stub sources but stop there.
    Unmarked addresses contribute no source path.

    Link-time code generation (LTCG) can change how a function calls a callee
    when that callee's own callees change. Stubs compile without LTCG."""
    where = {m.retail: m.path for m in markers}
    decompiled = {m.retail for m in markers if not m.stub}
    seen, frontier, level = {va}, [va], 0
    while frontier and (depth is None or level < depth):
        level += 1
        found = [int(t, 16) for f in frontier if f in decompiled for t in rows.get(f, {}).get('calls', '').split()]
        frontier = [c for c in dict.fromkeys(found) if c not in seen]
        seen.update(frontier)
    return {where[f] for f in seen if f in where}


LTCG_LIBRARIES = {name[:-len('.lib')] for name in build.LIBRARIES if name.endswith('ltcg.lib')}  # built with /GL
LIBRARY_MEMBERS = {f'{stem}.obj' for stem in build.D3D_OBJECTS}  # library members the build links as objects


def library_object(name):
    """Whether a map's object (its Lib:Object column) is library code: taken
    from a library ('library:object.obj'), or one of the library members the
    build links as objects (build.D3D_OBJECTS), which the map names alone."""
    return ':' in name or name in LIBRARY_MEMBERS


def library_symbols(linkmap):
    """One public symbol of each object an image (given its LinkMap) took from
    a library built without LTCG. A reduced image that takes the same objects
    (/INCLUDE) keeps the standard conventions their calls force on the
    functions they call, such as the compiler's vector iterators."""
    found = {}
    for s in linkmap.symbols:
        library, colon, _ = s.object.partition(':')
        if colon and not s.static and library not in LTCG_LIBRARIES:
            found.setdefault(s.object, s.name)
    return sorted(found.values())


def rel_target(image, field):
    """Return the 32-bit target address of a relative call or jump.
    field is the address of its signed four-byte displacement, measured
    from the first byte after that displacement."""
    return (field + 4 + int.from_bytes(image.read(field, 4), 'little', signed=True)) & 0xFFFFFFFF


def fields_within(fields, start, end):
    """The part of sorted fields in [start, end)."""
    return fields[bisect.bisect_left(fields, start):bisect.bisect_left(fields, end)]


def overlapping_fields(image, start, end):
    """Return absolute and relative fixups overlapping [start, end).

    A four-byte field can start up to three bytes before start and still
    overlap the function.
    """
    return (fields_within(image.absolute, start - 3, end),
            fields_within(image.relative, start - 3, end))


def callees(linkmap, image, relative, symbol):
    """Return (distinct target symbols, unresolved field count) for symbol.
    relative holds the sorted addresses of call and jump displacements in
    image. Exclude targets in symbol itself. Count each displacement whose
    target linkmap cannot resolve."""
    found, unresolved = {}, 0
    for field in fields_within(relative, *linkmap.extent(symbol)):
        target = linkmap.symbol_at(rel_target(image, field))
        if target is None:
            unresolved += 1
        elif target.va != symbol.va:
            found[target.va] = target
    return list(found.values()), unresolved


def pinning_units(linkmap, image, symbols, sources):
    """Find sources that keep the standard calling convention for symbols
    and their direct callees in the full build.

    An absolute relocation can expose a function's address, as for a callback.
    A direct call from a stub also constrains the convention because stubs
    compile without LTCG. Return the source paths for both kinds of reference.
    sources maps linker object names to paths (build.source_objects)."""
    relative = sorted(linkmap.rel_fixups)
    pinned = {s.va for s in symbols}
    for symbol in symbols:
        pinned.update(c.va for c in callees(linkmap, image, relative, symbol)[0])
    objects = set()
    for field in image.fixups:
        if int.from_bytes(image.read(field, 4), 'little') in pinned and linkmap.symbol_at(field):
            objects.add(linkmap.symbol_at(field).object)
    for field in relative:
        caller = linkmap.symbol_at(field)
        if (caller is not None and sources.get(caller.object, '').startswith('src/stubs/')
                and rel_target(image, field) in pinned):
            objects.add(caller.object)
    return {sources[o] for o in objects if o in sources}


class Image:
    """A linked image: its LinkMap, its Pe, and its absolute (base
    relocations) and relative address fields, sorted."""

    def __init__(self, linkmap, image):
        self.linkmap, self.image = linkmap, image
        self.absolute, self.relative = sorted(image.fixups), sorted(linkmap.rel_fixups)

    @classmethod
    def read(cls, map_path, image_path):
        """Read the map and image under the same lock so they come from one
        link. Stop if the linker left its incomplete-build marker."""
        with build.build_lock.writer(str(image_path) + '.lock'):
            if os.path.exists(str(image_path) + '.building'):
                raise SystemExit('link incomplete; run the checker again')
            return cls(LinkMap.read(map_path), Pe(image_path))

    def callees(self, symbol):
        """Return the other symbols reached by calls or jumps from symbol
        and the number of unresolved relative fields."""
        return callees(self.linkmap, self.image, self.relative, symbol)

    def unresolved_globals(self, symbol):
        """Count absolute fields in symbol whose values fall below the first
        section. An unresolved global reads as the image base, below that section."""
        lowest = min(section.va for section in self.image.sections)
        return sum(int.from_bytes(self.image.read(field, 4), 'little') < lowest
                   for field in fields_within(self.absolute, *self.linkmap.extent(symbol)))

    def code(self, symbol):
        """Return (code without trailing 0xCC fill, byte offsets to mask).
        Offsets are relative to the symbol's start. A four-byte address field
        can overlap the code even if it starts up to three bytes earlier."""
        start, end = self.linkmap.extent(symbol)
        masked = {field - start + i for fields in overlapping_fields(self, start, end)
                  for field in fields for i in range(4)}
        return self.image.read(start, end - start).rstrip(b'\xcc'), masked


class FullBuild(Image):
    """The tree's last full build (build/halo2.map and build/halo2.exe).
    built is the executable's modification time. obj_dir holds the object
    files shared with reduced builds."""

    def __init__(self, linkmap, image, built, obj_dir):
        super().__init__(linkmap, image)
        self.built, self.obj_dir = built, obj_dir
        self.by_name = {(s.name, s.object): s for s in linkmap.symbols}

    @classmethod
    def load(cls, root):
        """The tree's last full build, or None when it has none."""
        out = os.path.join(root, 'build')
        map_path, image_path = os.path.join(out, build.MAP_NAME), os.path.join(out, build.EXE_NAME)
        if not os.path.isdir(out):
            return None
        with build.build_lock.writer(image_path + '.lock'):
            if os.path.exists(image_path + '.building') or not (os.path.exists(map_path) and os.path.exists(image_path)):
                return None
            return cls(LinkMap.read(map_path), Pe(image_path), os.path.getmtime(image_path), os.path.join(out, 'obj'))

    def counterpart(self, symbol):
        """The full image's symbol with symbol's name and object, or None."""
        return self.by_name.get((symbol.name, symbol.object))

    def unchanged(self, symbol):
        """Estimate whether a reduced build reused the full build's object
        for symbol. Assume library objects are unchanged. Other objects must
        exist in obj_dir and be older than the full executable."""
        obj = os.path.join(self.obj_dir, symbol.object)
        return library_object(symbol.object) or (os.path.exists(obj) and os.path.getmtime(obj) < self.built)


CALLED = re.compile(r'([A-Za-z_]\w*)\s*\(')
NAME = re.compile(r'[A-Za-z_]\w*')
SPECIAL = ('??0', '??1', '??_G', '??_E')  # constructors and destructors, which a declaration calls unnamed
DATA = re.compile(r'^\?[^@?]+@(?:[^@]+@)*@[23]')  # a global variable or a static member


DEFINITION = re.compile(r'^[^\n;{}()#]*?\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*(?:const\s*)?\{', re.M)
STATEMENTS = {'if', 'while', 'for', 'switch', 'catch', 'return', 'sizeof', 'do', 'else'}


def defined_bodies(text):
    """Map each unqualified function name to a list of body texts, including
    unmarked definitions. Overloads and methods with the same name share a list."""
    found = {}
    for m in DEFINITION.finditer(text):
        if m.group(1) in STATEMENTS:
            continue
        try:
            close = match_brace(text, m.end() - 1)
        except ValueError:
            continue
        found.setdefault(m.group(1), []).append(text[m.end():close])
    return found


def named_bodies(targets, markers, rows, root):
    """Collect body texts for named_units. Start with the targets and their
    direct retail callees marked @retail. From each body, follow calls by
    name recursively within its source file.

    A callee or inline helper can name a function in another source file
    that LTCG needs when building the target."""
    where = {m.retail: m for m in markers if not m.stub}
    chosen = {m.retail: m for m in targets}
    for m in targets:
        for call in rows.get(m.retail, {}).get('calls', '').split():
            callee = where.get(int(call, 16))
            if callee is not None:
                chosen.setdefault(callee.retail, callee)
    texts, defined, out = {}, {}, []
    for m in chosen.values():
        if m.path not in texts:
            texts[m.path] = build._read(build.in_tree(root, m.path))
            defined[m.path] = defined_bodies(texts[m.path])
        try:
            start, end = find_body(texts[m.path], m.retail)
        except ValueError:
            continue
        todo, seen = [texts[m.path][start:end]], set()
        while todo:
            body = todo.pop()
            out.append(body)
            for name in set(CALLED.findall(body)) - seen:
                if name in defined[m.path]:
                    seen.add(name)
                    todo.extend(defined[m.path][name])
    return out


def named_units(bodies, linkmap, sources):
    """Return source paths for public symbols named in bodies. Look up
    symbols in the full build's linkmap and map objects to paths with
    sources (build.source_objects).

    The retail calls column misses functions that retail inlined. Including
    their definitions lets LTCG inline them in the reduced build too. Seeing
    a global's definition can also change the code LTCG emits.

    A call matches every public function with that unqualified name, including
    methods. Any identifier can name a global or the class of a constructor
    or destructor. Skip stubs, static symbols and compiler-generated literals."""
    functions, others = {}, {}
    for s in linkmap.symbols:
        source = sources.get(s.object, '')
        if s.static or not source_tree.is_source(source):
            continue
        scope, _, last = plain_name(s.name).rpartition('::')
        if s.function:
            functions.setdefault(last, set()).add(source)
            if s.name.startswith(SPECIAL):
                others.setdefault(scope.rpartition('::')[2], set()).add(source)
        elif DATA.match(s.name):
            others.setdefault(last, set()).add(source)
    found = set()
    for body in bodies:
        for name in CALLED.findall(body):
            found |= functions.get(name, set())
        for name in set(NAME.findall(body)):
            found |= others.get(name, set())
    return found
