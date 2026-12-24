"""Builds every source in src/ into one LTCG image, build/halo2.exe, with its
map build/halo2.map, so tools/check.py can compare its functions with retail.

Each source is compiled with its own flags (a "// @flags" line in the source,
else config/files.json). A source with functions marked "// @retail 0x..." is
compiled as build/gen/<stem>_tu.cpp: the source itself, then a stand-in caller
for each marked function, with inlining off. The stand-ins share the source's
translation unit, so its own types and declarations are in scope. A stand-in
keeps its function in the image and out of line, as retail's own callers do.
Methods are called by qualified name, so a virtual one is called directly; a
class with a vtable is also copy-constructed once, which emits its vtable, so
its virtual functions' addresses escape as they do in retail. A function that
retail calls from library code (built without LTCG, so it needs the standard
convention) has its address stored in a generated global, which keeps that
convention here too; so does one marked "// @retail 0x... standard". Sources
in src/stubs/ are compiled without /GL, so they keep the standard calling
conventions retail uses for code outside the project. A generated ballast
object, which the linker discards, keeps inlining decisions stable as the
program grows (see INLINE_THRESHOLD). The members of the SDK's d3d8ltcg.lib
that retail holds are linked as objects, in retail's order, before the
libraries (see D3D_OBJECTS); d3d_objects extracts them into build/d3d8ltcg.

build(units=...) builds a reduced image instead, build/reduced.img with its
map build/reduced.map: only the listed sources (with their stand-ins), the
ballast and the libraries, linked with /FORCE:UNRESOLVED so that what the
left-out sources define does not stop the link. tools/permute.py --fast scores
variants on it, and tools/check.py --fast checks functions on it (see
tools/reduced.py); nothing else may use it. It is never named .exe: it does
not run, and antivirus software flags such images. build(image=...) links to
the given path instead.

    python tools/build.py
"""
import contextlib
import json
import os
import pickle
import re
import struct
import subprocess
import sys
import time
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from dataclasses import dataclass

import build_lock
from inventory import read_rows
from xbe import ROOT, xdk_dir

# "deleting" marks the deleting destructor the compiler builds around the
# destructor below it, or, followed by a class name, around that class's
# implicit destructor (a marker with no function under it); "destructor"
# followed by a class name marks that class's implicit destructor itself;
# "standard" gives the function below the address escape of a function called
# from library code, so it keeps the standard convention (a last resort, see
# docs/DECOMPILING.md; a constructor, whose address C++ cannot take, gets a
# caller built without LTCG instead, see standard_source); "vcall" followed by a vtable offset marks the thunk the
# compiler emits for a pointer to a virtual member function, which calls
# through that vtable slot (a marker with no function under it, and no
# stand-in: the code that takes the pointer emits the thunk); "adjustor"
# followed by a name and an offset marks the this-adjustor thunk the compiler
# emits for a virtual member reached through a base at that offset: a class
# name alone means its deleting destructor, class::member that member (a
# marker with no function under it, and no stand-in of its own: the class's
# vtable, which the vtable stand-in emits, brings the thunk in); "abstract"
# marks the constructor of an abstract class, which a placement-new stand-in
# cannot instantiate: its stand-in calls the constructor on the buffer instead
MARKER = re.compile(r'^\s*//\s*@(retail|stub)\s+(0x[0-9a-fA-F]+)'
                    r'(?:\s+(deleting)(?:\s+([A-Za-z_][\w:]*))?|\s+destructor\s+([A-Za-z_][\w:]*)|\s+(standard)'
                    r'|\s+vcall\s+(0x[0-9a-fA-F]+)|\s+adjustor\s+([A-Za-z_][\w:]*)\s+(0x[0-9a-fA-F]+|\d+)'
                    r'|\s+(abstract))?\s*$')
DELETING = "`deleting destructor'"  # the compiler's deleting destructor (??_G or ??_E), as linkmap names it
FLAGS = re.compile(r'^\s*//\s*@flags\s+(.+?)\s*$')
FLAGS_LINES = 30
SIZE_FLAGS = ['/O1', '/Ob0', '/Gr']
ARGUMENT_STRIDE = 16
LIBRARIES = ['libcmt.lib', 'libcpmt.lib', 'xapilib.lib', 'xboxkrnl.lib', 'dsound.lib', 'xonlines.lib',
             'xvoice.lib', 'xnet.lib', 'd3d8ltcg.lib', 'xgraphicsltcg.lib', 'd3dx8.lib']
# The members of the SDK's d3d8ltcg.lib that retail holds, in retail's layout
# order: each of retail's Direct3D functions was matched to the same function
# in our image, whose map names the member it comes from, and the members are
# listed by the retail addresses of their functions. build() links them as
# objects, in this order, after the program's objects and before the libraries
# (the library's other members still come from the library). Link-time code
# generation gives the functions of a call cycle their conventions by the
# order in which it reaches them; with these members left in the library it
# reaches the push-buffer cycle (SetFence, MakeRequestedSpace, BlockOnTime)
# differently from retail's link, and gives BlockOnTime, not
# MakeRequestedSpace, its argument in a register. Linked this way the split
# is retail's (a full check gained 10 functions and lost none). Leaving any of
# several members to the library undoes it, so keep the list whole.
D3D_LIBRARY = 'd3d8ltcg.lib'
D3D_OBJECTS = ['d3ddev', 'state', 'vshader', 'd3dbase', 'present', 'clear', 'pshader', 'pusher', 'drawprim',
               'resource', 'surface', 'dxgcreate', 'floatmath', 'math', 'pixeljar', 'mpcore', 'mpintr', 'mpdac',
               'mpmode', 'lazy', 'shadersnapshot', 'mphal', 'pushres', 'debug', 'combiner']
# Two functions of d3d8ltcg.lib whose addresses the build holds in generated globals, as it does for a function whose
# marker says "standard". Retail's link knew no alignment for them: neither realigns its stack, both take every argument
# on the stack (`ret 4`, `ret 0x18`) from callers that are all LTCG code, and 0x289e0 enters 0x14ac0, which calls both,
# at both stack parities (its own call at +0x11c, and through 0x14b60, its call at +0xed). With every caller known, the
# link instead assumes an 8-byte aligned entry and pads 0x14ac0, 0x14b60 and their callers.
LIBRARY_OUTSIDE = [
    ('D3DDevice_SetViewport', 'void const *'),
    ('D3DDevice_Clear', 'unsigned long, void const *, unsigned long, unsigned long, float, unsigned long'),
]
D3D_FOLDER = 'd3d8ltcg'  # build/d3d8ltcg: the D3D_OBJECTS, extracted from the SDK (never committed)
EXE_NAME = 'halo2.exe'
MAP_NAME = 'halo2.map'
REDUCED_NAME = 'reduced'  # build(units=...): build/reduced.img, build/reduced.map, build/gen/entry_reduced.cpp
# The compiler's link-time inliner behaves differently as the program grows:
# adding about 30 KB of LTCG code anywhere changed inlining decisions across
# the image. The ballast object (unreferenced functions the linker discards)
# keeps the program size well past that point, and is compiled with the
# compiler's /d2inlT inlining-threshold option at the value the matched code
# was found at, so adding code no longer moves the result. See
# docs/DECOMPILING.md.
INLINE_THRESHOLD = 81
# The functions whose stand-ins `entry` calls first, in this order (the others follow in source-file order).
# LTCG's code generator walks the call graph depth-first from `entry`; the first function of a call cycle the walk
# reaches is compiled last of the cycle and keeps the declared convention, and the others may get custom ones.
# Retail's walk did not start at a generated `entry`, so where the source-file order enters a cycle at a function
# retail compiled with a custom convention, the cycle's entry is listed here. A cycle's entry goes after the
# entries of the cycles it reaches, so that calling it first does not move theirs.
#   0xdbc80: the cycle around 0xd6800 (130 functions); with 0xb8540 decompiled the file order enters it at 0xb8540
#     (ai.cpp), and 0x1ed340 or 0xe18d0, custom in retail, becomes the target of the closing call.
#   0xbab40, 0xcbf60: the entries the file order already gives the cycles 0xdbc80 reaches.
#   0x1fbac0: the cycle 0x1fb7e0 -> 0x1fbac0 -> 0x1fbff0 -> 0x1fc160 -> 0x25d020 -> 0x25b620 -> 0x1fb7e0. Entered at 0x1fb7e0,
#     0x1fb7e0 takes /Gr's default convention where retail's is custom, and its callers follow. With 0x1fbac0 live, the
#     cycles around 0x20d0c0 and 0x25d020 join this one (about 33 functions), so their own entries below are passed over;
#     they stay listed for the trees where those cycles are separate.
#   0x1d1260: needed once 0xb7430 is live. Its edge 0xb7430 -> 0x1c4a80 -> 0x1d3fc0 makes the walk from 0xdbc80 close a
#     cycle at 0x1d0c20, custom in retail, which then takes the default convention; it, 0x1d1b60, 0xe1c40 and 0x115b10
#     lose their match. Listed before 0xdbc80, the cycle closes at 0x1d1260, which keeps the default convention as in
#     retail.
ENTRY_FIRST = [0x1fbac0, 0xbab40, 0xcbf60, 0x20d0c0, 0x25d020, 0x1d1260, 0xdbc80]
BALLAST_FUNCTIONS = 9000  # comfortably past the size where inlining changed
TOOL_TIMEOUT = max(1, int(os.environ.get('HALO2_TOOL_TIMEOUT') or 600))
# ^ seconds one cl/link/lib run may take before it is killed and retried once;
#   Wine occasionally wedges a tool at 0% CPU, and one wedge must not stall a build


@dataclass
class Marked:
    path: str
    retail: int
    name: str
    returns: str
    params: list
    stub: bool = False
    cls: str = ''
    kind: str = 'function'  # 'function', 'method', 'constructor', 'destructor', 'deleting', 'vcall' or 'adjustor'
    const: bool = False  # a const method
    standard: bool = False  # "standard": its address escapes (a constructor: a caller outside LTCG calls it)
    abstract: bool = False  # "abstract": a constructor of an abstract class, which its stand-in cannot instantiate
    convention: str = ''  # an explicit calling convention in the header (a method's address escape must name it)


def _split_params(text):
    parts, depth, current = [], 0, ''
    for ch in text:
        if ch in '(<[':
            depth += 1
        elif ch in ')>]':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(current)
            current = ''
        else:
            current += ch
    if current.strip():
        parts.append(current)
    return [p.strip() for p in parts]


def _param_type(param):
    """'unsigned long *crc_reference' -> 'unsigned long *'."""
    param = param.split('=')[0].strip()
    m = re.match(r'^(.*?)([A-Za-z_]\w*)\s*(\[\s*\d*\s*\])?$', param)
    if m and m.group(1).strip() and not m.group(1).strip().endswith(('struct', 'union', 'enum')):
        kind = m.group(1).strip()
        return kind + ' *' if m.group(3) else kind
    return param


QUALIFIERS = re.compile(r'\b(?:__stdcall|__cdecl|__fastcall|__thiscall|__clrcall|__inline|__forceinline|'
                        r'inline|PRIVATE|static|extern|virtual)\b')
CONVENTION = re.compile(r'\b(__stdcall|__cdecl|__fastcall|__thiscall)\b')
HEADER = re.compile(r'^(.*?)\s*((?:[A-Za-z_]\w*::)*~?[A-Za-z_]\w*)\s*\(')
CLASS_DECLARATION = re.compile(r'\b(?:struct|class|union)\s+([A-Za-z_]\w*)')
CLASS_TYPEDEF = re.compile(r'\btypedef\s+(?:struct|class|union)\b[^;{]*(?:\{.*?\})?\s*([A-Za-z_]\w*)\s*;', re.S)
CLASS_BODY = re.compile(r'\b(?:struct|class)\s+([A-Za-z_]\w*)\s*(?::\s*([^{;]*))?\{')
PURE_VIRTUAL = re.compile(r'\)\s*(?:const\s*)?=\s*0\s*;')


def _balanced(text, start, opening='(', closing=')'):
    """The text inside the brackets that open at text[start], or None."""
    depth = 0
    for i in range(start, len(text)):
        depth += text[i] == opening
        depth -= text[i] == closing
        if not depth:
            return text[start + 1:i]
    return None


def _kind(name):
    """(class, kind) of a possibly qualified function name."""
    cls, _, last = name.rpartition('::')
    if not cls:
        return '', 'function'
    if last.startswith('~'):
        return cls, 'destructor'
    return (cls, 'constructor') if last == cls.rpartition('::')[2] else (cls, 'method')


def scan(text, path):
    lines = text.splitlines()
    found = []
    for i, line in enumerate(lines):
        m = MARKER.match(line)
        if not m:
            continue
        if m.group(4):
            found.append(Marked(path, int(m.group(2), 16), f'{m.group(4)}::{DELETING}', '', [],
                                m.group(1) == 'stub', m.group(4), 'deleting'))
            continue
        if m.group(5):
            cls = m.group(5)
            found.append(Marked(path, int(m.group(2), 16), f'{cls}::~{cls.rpartition("::")[2]}', '', [],
                                m.group(1) == 'stub', cls, 'destructor'))
            continue
        if m.group(7):
            if m.group(1) == 'stub':
                raise SystemExit(f'{path}:{i + 1}: "vcall" marks a thunk the build emits, not a stub')
            found.append(Marked(path, int(m.group(2), 16), vcall_name(int(m.group(7), 16)), '', [],
                                kind='vcall'))
            continue
        if m.group(8):
            if m.group(1) == 'stub':
                raise SystemExit(f'{path}:{i + 1}: "adjustor" marks a thunk the build emits, not a stub')
            cls, _, member = m.group(8).rpartition('::')
            if not cls:
                cls, member = member, DELETING
            found.append(Marked(path, int(m.group(2), 16), adjustor_name(cls, member, int(m.group(9), 0)), '', [],
                                False, cls, 'adjustor'))
            continue
        header = ''
        for later in lines[i + 1:]:
            header += ' ' + later.split('//')[0]
            if '{' in later:
                break
        # a block comment between the marker and the function is not part of its header (its words would be
        # read as the function's name and parameters); one left open, or holding a '{', stops the build here
        header = re.sub(r'/\*.*?\*/', ' ', header.split('{')[0])
        if '/*' in header or '*/' in header:
            raise SystemExit(f'{path}:{i + 2}: a block comment after @{m.group(1)} {m.group(2)} runs into the '
                             f'function; put the note above the marker as // lines')
        header = ' '.join(header.split())
        h = HEADER.match(header)
        inner = h and _balanced(header, h.end() - 1)
        if inner is None:
            raise SystemExit(f'{path}:{i + 2}: cannot read the function after @{m.group(1)} {m.group(2)}')
        params = [_param_type(p) for p in _split_params(inner) if p != '...']  # a stand-in passes no variadic arguments
        if params == ['void']:
            params = []
        name = h.group(2)
        cls, kind = _kind(name)
        returns = ' '.join(QUALIFIERS.sub(' ', h.group(1)).split())
        if kind in ('constructor', 'destructor'):
            returns = ''
        if m.group(3):  # "deleting": the deleting destructor the compiler builds around this destructor
            if kind != 'destructor':
                raise SystemExit(f'{path}:{i + 1}: "deleting" marks a destructor, not {name}')
            name, kind = f'{cls}::{DELETING}', 'deleting'
        standard = bool(m.group(6))
        if standard and (m.group(1) == 'stub' or kind not in ('function', 'method', 'constructor')):
            raise SystemExit(f'{path}:{i + 1}: "standard" marks a decompiled function, method or constructor, '
                             f'not {name}')
        abstract = bool(m.group(10))
        if abstract and (m.group(1) == 'stub' or kind != 'constructor'):
            raise SystemExit(f'{path}:{i + 1}: "abstract" marks a decompiled constructor, not {name}')
        trailer = header[h.end() + len(inner) + 1:]
        convention = CONVENTION.search(h.group(1))
        found.append(Marked(path, int(m.group(2), 16), name, returns or ('int' if kind == 'function' else ''),
                            params, m.group(1) == 'stub', cls, kind, bool(re.match(r'\s*const\b', trailer)),
                            standard, abstract, convention.group(1) if convention else ''))
    return found


def vcall_name(offset):
    """The plain name (as linkmap names it) of the compiler's thunk that calls
    through the vtable slot at offset."""
    return f"`vcall'{{{offset:#x}}}"


def adjustor_name(cls, member, offset):
    """The plain name (as linkmap names it) of the compiler's this-adjustor
    thunk for cls's member reached through a base at offset."""
    return f"{cls}::{member}`adjustor{{{offset:#x}}}'"


def _declared(text):
    return set(CLASS_DECLARATION.findall(text)) | set(CLASS_TYPEDEF.findall(text))


def class_names(texts):
    """Names declared as struct, class or union in the given sources."""
    return set().union(*map(_declared, texts))


def _class_bodies(text):
    """(name, has a virtual member, bases, has a pure virtual member) of each class defined in text."""
    out = []
    for m in CLASS_BODY.finditer(text):
        body = _balanced(text, m.end() - 1, '{', '}') or ''
        bases = [part.split()[-1] for part in (m.group(2) or '').split(',') if part.split()]
        out.append((m.group(1), bool(re.search(r'\bvirtual\b', body)), bases, bool(PURE_VIRTUAL.search(body))))
    return out


def polymorphic_classes(texts):
    """Classes with a vtable (a virtual member of their own or of a base) that
    can be instantiated (no pure virtual member of their own)."""
    return _polymorphic(map(_class_bodies, texts))


def _polymorphic(bodies):
    """polymorphic_classes, from each text's _class_bodies."""
    found = {}
    for found_in_text in bodies:
        for name, own, bases, pure in found_in_text:
            found[name] = (own, bases, pure)
    virtual = {name for name, (own, _, _) in found.items() if own}
    grew = True
    while grew:
        inherited = {name for name, (_, bases, _) in found.items() if virtual.intersection(bases)}
        grew = not inherited <= virtual
        virtual |= inherited
    return {name for name in virtual if not found[name][2]}


def vtable_classes(marked, polymorphic):
    """The classes, in order, whose vtables a source's stand-ins emit. A class
    with a marked constructor needs none: that constructor's stand-in emits the
    vtable, and copy-constructing would add a second, implicit constructor with
    the same plain name."""
    constructed = {m.cls for m in marked if m.kind == 'constructor'}
    out = []
    for m in marked:
        if (m.cls and m.cls.rpartition('::')[2] in polymorphic and m.cls not in out
                and m.cls not in constructed):
            out.append(m.cls)
    return out


def _is_class(kind, classes):
    words = re.findall(r'[A-Za-z_]\w*', kind)
    return bool(words) and (words[0] in ('struct', 'class', 'union') or any(w in classes for w in words))


def _argument(kind, offset, prefix, classes):
    """An expression reading one parameter of type `kind` from the argument buffer.
    Scalars and pointers are read through a volatile pointer, so the optimizer
    cannot fold them. A class or struct passed by value cannot be copied from
    volatile storage (no volatile copy constructor), so it is read through a
    plain pointer: the buffer itself stays volatile-declared, and the value
    still comes from memory the optimizer knows nothing about."""
    place = f'standin_{prefix}_arguments + {offset}'
    if kind.endswith('&'):
        return f'**({kind[:-1].strip()} * volatile *)({place})'
    if '*' not in kind and _is_class(kind, classes):
        return f'*({kind} *)(void *)({place})'
    return f'*({kind} volatile *)({place})'


def outside_callees(rows):
    """Game functions that retail calls from library or third-party code. A
    caller decompiled in src/ is game code whatever its owner says (the
    inventory can mistake a small game function for a library one, as with
    0x22ec84), and src/ builds it with LTCG, so it does not count."""
    out = set()
    for r in rows.values():
        if r['owner'] not in ('game', 'eh') and not r.get('source'):
            out.update(t for t in (int(c, 16) for c in r['calls'].split())
                       if rows.get(t, {}).get('owner') == 'game')
    return out


def _escape(m, name):
    """A global that holds a marked function's address, or None when it has none."""
    if m.kind == 'function':
        return f'void *volatile {name} = (void *)&{m.name};'
    if m.kind == 'method':
        member = m.name.rpartition('::')[2]
        const = ' const' if m.const else ''
        # a method declared __stdcall (or another explicit convention) needs it in the pointer's type too
        convention = f'{m.convention} ' if m.convention else ''
        return (f'{m.returns} ({convention}{m.cls}::*volatile {name})({", ".join(m.params)}){const} = '
                f'&{m.cls}::{member};')
    return None


def tu_source(source_abs, marked, prefix, classes=(), polymorphic=(), outside=(), keep_results=False):
    """The translation unit that holds a source and its stand-ins: the source
    itself; one function per class with a vtable that copy-constructs it,
    which emits the vtable (before the pragmas below, so the compiler-made
    members it brings in, such as implicit and deleting destructors, are
    inlined as in retail); with inlining off, a global holding the address of
    each marked function retail calls from outside LTCG or whose marker says
    "standard" (data, which the checker never compares); and one function per
    marked function that calls it with values read from a volatile buffer, so
    the call stays out of line."""
    buffer = f'standin_{prefix}_arguments'
    vtables = vtable_classes(marked, polymorphic)
    out = [f'/* generated by tools/build.py: {os.path.basename(source_abs)} with its stand-in callers */',
           f'#include "{source_abs}"']
    if vtables or any(m.kind == 'constructor' for m in marked):
        out.append('#include <new>')
    out.append(f'static __declspec(align(16)) unsigned char volatile {buffer}[{ARGUMENT_STRIDE * 16}];')
    for j, cls in enumerate(vtables):
        copied = f'*({cls} *)(void *)({buffer} + {ARGUMENT_STRIDE})'
        out.append(f'void standin_{prefix}_vtable_{j}(void) {{ ::new ((void *){buffer}) {cls}({copied}); }}')
    out += ['#pragma auto_inline(off)', '#pragma inline_depth(0)']
    for k, m in enumerate(marked):
        escape = (m.retail in outside or m.standard) and not m.stub and _escape(m, f'standin_{prefix}_outside_{k}')
        if escape:
            out.append(escape)
    for k, m in enumerate(marked):
        if m.kind in ('vcall', 'adjustor'):
            continue  # the source's own code, or the class's vtable, emits the thunk
        args = ', '.join(_argument(p, ARGUMENT_STRIDE * n, prefix, classes) for n, p in enumerate(m.params))
        member = m.name.rpartition('::')[2]
        if m.kind == 'constructor' and m.abstract:
            # an abstract class cannot be instantiated; call the constructor
            # on the buffer directly instead (MSVC accepts the explicit call)
            member = m.cls.rpartition('::')[2]
            call = f'(({m.cls} *){buffer})->{m.cls}::{member}({args})'
        elif m.kind == 'constructor':
            call = f'::new ((void *){buffer}) {m.cls}({args})'
        elif m.kind == 'destructor':
            call = f'(({m.cls} *){buffer})->{m.cls}::{member}()'
        elif m.kind == 'deleting':
            call = f'delete ({m.cls} *){buffer}'
        elif m.kind == 'method':
            call = f'(({m.cls} *){buffer})->{m.cls}::{member}({args})'
        else:
            call = f'{m.name}({args})'
        stored = (m.kind in ('function', 'method') and m.returns != 'void'
                  and ('*' in m.returns or not _is_class(m.returns, classes)))
        if stored:
            out.append(f'static {m.returns} volatile standin_{prefix}_result_{k};')
            call = f'standin_{prefix}_result_{k} = {call}'
        elif keep_results and m.kind in ('function', 'method') and m.returns != 'void':
            # without /GL the compiler drops a call to a side-effect-free function
            # whose class result is unused, so store the result in the buffer
            call = f'*({m.returns} *)(unsigned char *){buffer} = {call}'
        out.append(f'void standin_{prefix}_{k}(void) {{ {call}; }}')
    return '\n'.join(out) + '\n'


def standard_constructors(marked):
    """The constructors among a source's markers whose marker says "standard"."""
    return [m for m in marked if m.kind == 'constructor' and m.standard]


def standard_source(source_text, marked, prefix, classes=()):
    """The source of the object that keeps the standard (thiscall) convention
    of each constructor marked "standard" (standard_constructors): C++ cannot
    take a constructor's address, so instead a caller built without LTCG, as
    the stubs are, calls it, and link-time code generation keeps the standard
    convention of a function that code outside it calls. The object holds that
    caller alone: the source's #include lines (the class must be declared in a
    header the source includes; the constructor's body stays in the source's
    own LTCG object) and one function per constructor that constructs into a
    volatile buffer. Nothing calls those functions; the linker keeps them, as
    it keeps the stubs, since they are not packaged as COMDATs."""
    buffer = f'standin_{prefix}_standard_arguments'
    out = ['/* generated by tools/build.py: callers built without LTCG that keep the standard convention of the '
           'constructors marked "standard" */']
    out += [line.strip() for line in source_text.splitlines() if re.match(r'\s*#\s*include\b', line)]
    out += ['#include <new>',
            f'static __declspec(align(16)) unsigned char volatile {buffer}[{ARGUMENT_STRIDE * 16}];']
    for k, m in enumerate(standard_constructors(marked)):
        args = ', '.join(_argument(p, ARGUMENT_STRIDE * n, f'{prefix}_standard', classes)
                         for n, p in enumerate(m.params))
        out.append(f'void standard_{prefix}_{k}(void) {{ ::new ((void *){buffer}) {m.cls}({args}); }}')
    return '\n'.join(out) + '\n'


def standard_object(stem):
    """The name of the object build() builds from standard_source for src/<stem>.cpp."""
    return f'standard_{stem}.obj'


PATH_SWITCHES = ('/Fo', '/Fe', '/Fd', '/Fa', '/OUT:', '/MAP:')


def wine_path(path):
    """An absolute host path as Wine's Z: drive sees it."""
    return 'Z:' + path.replace('/', '\\')


def tool_arg(arg):
    """Under Wine, cl and link read a leading '/' as a switch, so absolute host
    paths, alone or after a switch such as /Fo, go over as Z: drive paths. On
    Windows, including MSYS2's and Cygwin's Python, arguments pass unchanged."""
    if sys.platform in ('win32', 'cygwin', 'msys'):
        return arg
    if os.path.dirname(arg) not in ('', '/') and os.path.isdir(os.path.dirname(arg)):
        return wine_path(arg)
    for switch in PATH_SWITCHES:
        if arg.startswith(switch + '/'):
            return switch + wine_path(arg[len(switch):])
    return arg


def sdk_tool_command(tool, args, xdk):
    """Builds the command and environment for a tool in the Xbox SDK."""
    include, lib = (tool_arg(os.path.join(xdk, d)) for d in ('include', 'lib'))
    env = dict(os.environ, INCLUDE=include, LIB=lib)
    command = [os.path.join(xdk, 'bin', 'vc71', tool), '/nologo', *(tool_arg(a) for a in args)]
    if sys.platform == 'darwin':
        command.insert(0, 'wine')
    return command, env


def _run_tool_once(command, cwd, env):
    return build_lock.run_once(command, cwd, env, TOOL_TIMEOUT)


def run_tool(tool, args, cwd, xdk, *, lease=None, input_lease=None, retry_timeout=True, compiler_output=None):
    """Generic SDK tools retain their one timeout retry. Compiles manage their own attempts."""
    command, env = sdk_tool_command(tool, args, xdk)
    if compiler_output is not None and env.get('_CL_'):
        # VC processes _CL_ after argv. Preserve its flags and finish with our /Fo.
        env['_CL_'] += ' /Fo"' + tool_arg('/Fo' + compiler_output)[3:] + '"'
    for attempt in (1, 2):
        try:
            if lease is None:
                returncode, stdout, stderr = _run_tool_once(command, cwd, env)
            else:
                returncode, stdout, stderr = build_lock.supervised(command, cwd, env, lease, TOOL_TIMEOUT, input_lease)
            break
        except subprocess.TimeoutExpired as exc:
            if exc.output or exc.stderr:
                print((exc.output or '') + (exc.stderr or ''), file=sys.stderr, end='')
            if not retry_timeout:
                raise
            if attempt == 2:
                raise SystemExit(f'{tool} timed out after {TOOL_TIMEOUT}s; set HALO2_TOOL_TIMEOUT to change it')
            print(f'{tool} timed out after {TOOL_TIMEOUT}s; retrying once', file=sys.stderr)
    if returncode:
        raise SystemExit(f'{tool} failed:\n{stdout}{stderr}')
    return stdout


def object_file_ok(path):
    """Whether path holds a whole object of the kind the SDK's compiler and lib
    tool write: an i386 COFF object, or the anonymous object /GL gives (LTCG).
    It is judged by its headers, whose recorded end (the COFF string table's,
    or the anonymous object's data size) must lie within the file, so an empty
    or cut-short file is refused. File times play no part."""
    try:
        with open(path, 'rb') as f:
            head, size = f.read(32), os.fstat(f.fileno()).st_size
            if len(head) < 20:
                return False
            signature, machine = struct.unpack_from('<I2xH', head)
            if signature == 0xFFFF0000:  # anonymous object: Sig1 0, Sig2 0xffff, Version, Machine, ..., SizeOfData
                return (len(head) == 32 and machine == 0x14C and struct.unpack_from('<H', head, 4)[0] == 1
                        and 0 < struct.unpack_from('<I', head, 28)[0] <= size - 32)
            machine, sections, _, symbols_at, symbols, optional = struct.unpack_from('<HHIIIH', head)
            strings_at = symbols_at + 18 * symbols
            if machine != 0x14C or not sections or optional or 20 + 40 * sections > symbols_at or strings_at + 4 > size:
                return False
            table_end = 20 + 40 * sections
            f.seek(20)
            for _ in range(sections):
                section = f.read(40)
                if len(section) != 40:
                    return False
                length, raw, reloc, line, nrel, nline, flags = struct.unpack_from('<IIIIHHI', section, 16)
                # Uninitialized data has a logical size and no bytes on disk.
                if raw == 0 and flags & 0x80:
                    length = 0
                for start, count in ((raw, length), (reloc, 10 * nrel), (line, 6 * nline)):
                    if count and (start < table_end or start + count > symbols_at):
                        return False
            f.seek(strings_at)
            length = f.read(4)
            return len(length) == 4 and 4 <= struct.unpack('<I', length)[0] <= os.fstat(f.fileno()).st_size - strings_at
    except OSError:
        return False


def _remove(path):
    with contextlib.suppress(FileNotFoundError):
        os.remove(path)


def compile_flags(flags):
    """Drop output overrides in source/config flags. The build supplies the destination."""
    result = []
    it = iter(flags)
    for flag in it:
        if flag.startswith(('/Fo', '-Fo')):
            if len(flag) == 3:
                next(it, None)
        else:
            result.append(flag)
    return result


def compile_object(obj, args, cwd, xdk, lease):
    # obj is constructed by the build, never inferred from source flags.
    args = [*args, '/Fo' + obj]
    open(obj + '.building', 'a').close()
    try:
        for attempt in (1, 2):
            _remove(obj)
            try:
                run_tool('CL.Exe', args, cwd, xdk, lease=lease, retry_timeout=False, compiler_output=obj)
            except subprocess.TimeoutExpired:
                reason = f'timed out after {TOOL_TIMEOUT}s compiling {obj}'
            else:
                if object_file_ok(obj):
                    return
                reason = f'exited 0 without writing a whole {obj}'
            if attempt == 1:
                print(f'CL.Exe {reason}; compiling it once more', file=sys.stderr)
        raise SystemExit(f'CL.Exe {reason} (two attempts)')
    except BaseException:
        try:
            _remove(obj)
        except OSError as exc:
            print(f'Could not remove incomplete {obj}: {exc}', file=sys.stderr)
        raise


def parallel_compile(pending, jobs, compile_one):
    # At most jobs outstanding. Observe all completed failures before refilling.
    requests = iter(pending)
    pool = ThreadPoolExecutor(jobs)
    try:
        active = set()
        while True:
            for _ in range(jobs - len(active)):
                request = next(requests, None)
                if request is None:
                    break
                active.add(pool.submit(compile_one, *request))
            if not active:
                return
            done, active = wait(active, return_when=FIRST_COMPLETED)
            for future in done:
                future.result()
    finally:
        pool.shutdown(wait=True, cancel_futures=True)


def d3d_objects(root, xdk, **tool_options):
    """The paths of the D3D_OBJECTS, in order, in build/d3d8ltcg. They are
    extracted from the SDK's d3d8ltcg.lib with its lib tool, and extracted
    again only when the library changes (its size and time, which a stamp
    file in the folder records)."""
    library = os.path.join(xdk, 'lib', D3D_LIBRARY)
    if not os.path.isfile(library):
        raise SystemExit(f'{library} not found: the build links {len(D3D_OBJECTS)} of its members as objects '
                         '(D3D_OBJECTS in tools/build.py). Set XDK_DIR to the xbox folder of Xbox SDK 5849.')
    folder = os.path.join(root, 'build', D3D_FOLDER)
    paths = [os.path.join(folder, f'{stem}.obj') for stem in D3D_OBJECTS]
    stat = os.stat(library)
    key, stamp = f'{D3D_LIBRARY} {stat.st_size} {stat.st_mtime_ns}\n', os.path.join(folder, 'extracted.txt')
    if os.path.exists(stamp) and all(map(object_file_ok, paths)):
        with open(stamp, encoding='utf-8') as f:
            if f.read() == key:
                return paths
    os.makedirs(folder, exist_ok=True)
    members = {}  # a member's file name: its paths in the library
    for line in filter(None, map(str.strip, run_tool('Lib.Exe', ['/LIST', library], folder, xdk, **tool_options).splitlines())):
        members.setdefault(re.split(r'[\\/]', line)[-1].lower(), []).append(line)
    for stem, path in zip(D3D_OBJECTS, paths):
        found = members.get(f'{stem}.obj', [])
        if len(found) != 1:
            raise SystemExit(f'{library} has {"more than one member" if found else "no member"} named {stem}.obj, '
                             'which the build links as an object (D3D_OBJECTS in tools/build.py). Set XDK_DIR to '
                             'the xbox folder of Xbox SDK 5849.')
        _remove(path + '.tmp')
        run_tool('Lib.Exe', [f'/EXTRACT:{found[0]}', f'/OUT:{path}.tmp', library], folder, xdk, **tool_options)
        os.replace(path + '.tmp', path)
    with open(stamp, 'w', encoding='utf-8') as f:
        f.write(key)
    return paths


def _stale(target, sources, newest_header):
    if not os.path.exists(target):
        return True
    t = os.path.getmtime(target)
    return newest_header > t or any(os.path.getmtime(s) > t for s in sources)


def _needs_compile(obj, sources, newest_header):
    """_stale, or the object is not whole (see object_file_ok)."""
    return os.path.exists(obj + '.building') or _stale(obj, sources, newest_header) or not object_file_ok(obj)


def source_flags(flags):
    """What every source in src/ is compiled with, whatever files.json says:
    LTCG, and the register calling convention retail's code uses."""
    return ['/GL', '/Gr', *flags]


def file_flags(text, name, config):
    """A source's own flags: its "// @flags ..." line among the first 30 lines,
    else its entry in config/files.json, else the default."""
    for line in text.splitlines()[:FLAGS_LINES]:
        m = FLAGS.match(line)
        if m:
            return m.group(1).split()
    return config.get('files', {}).get(name, config['default'])


def _source_names(root):
    """The sources in the order the build takes them: config/source_order.txt's (which says why), then the files it does
    not list, by name."""
    src = os.path.join(root, 'src')
    if not os.path.isdir(src):
        return []
    listed = os.path.join(root, 'config', 'source_order.txt')
    place = {}
    if os.path.exists(listed):
        lines = _read(listed, 'source order', lambda text: [n.strip() for n in text.splitlines()])
        place = {n: i for i, n in enumerate(n for n in lines if n and not n.startswith('#'))}
    return sorted((n for n in os.listdir(src) if n.endswith('.cpp')), key=lambda n: (place.get(n, len(place)), n))


# path -> ((modification time, size), text or None until read, {what: derived
# from the text}): a file is read and parsed again only when it changes (_stale
# trusts the same times), so repeated builds in one process (tools/permute.py)
# parse only the source that changed
_FILES = {}
_derived = False  # whether this process derived anything (save_parse_cache)


def _read(path, what=None, derive=None):
    """The file's text, or derive(text) cached under what."""
    stat = os.stat(path)
    key = (stat.st_mtime_ns, stat.st_size)
    entry = _FILES.get(path)
    if entry is None or entry[0] != key:
        entry = _FILES[path] = (key, None, {})
    if what is not None and what in entry[2]:
        return entry[2][what]
    if entry[1] is None:
        with open(path, encoding='utf-8') as f:
            entry = _FILES[path] = (key, f.read(), entry[2])
    if what is None:
        return entry[1]
    global _derived
    _derived = True
    entry[2][what] = derive(entry[1])
    return entry[2][what]


def _parse_version():
    """This module's own time and size: a parse cache is only as good as the code that wrote it."""
    stat = os.stat(__file__)
    return stat.st_mtime_ns, stat.st_size


def load_parse_cache(path):
    """Takes in what an earlier process derived from the sources and headers
    (save_parse_cache), for each file unchanged since. tools/check.py --fast
    runs a process per check, and parsing every source costs it a second."""
    try:
        with open(path, 'rb') as f:
            version, files = pickle.load(f)
    except Exception:  # missing, or written by another version of Python
        return
    if version == _parse_version():
        for name, (key, derived) in files.items():
            _FILES.setdefault(name, (key, None, derived))


def save_parse_cache(path):
    """Saves what this process derived from the files it read (see
    load_parse_cache), unless it derived nothing new."""
    if not _derived and os.path.exists(path):
        return
    files = {name: (key, derived) for name, (key, _, derived) in _FILES.items() if derived}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + '.tmp', 'wb') as f:
        pickle.dump((_parse_version(), files), f)
    os.replace(path + '.tmp', path)


def marked_sources(root=ROOT):
    """Every function marked "// @retail 0x..." in src/*.cpp, in file order.
    Stubs ("// @stub 0x...") are not among them: they are not checked and get no stand-in."""
    marked = []
    for name in _source_names(root):
        found = _read(os.path.join(root, 'src', name), 'scan', lambda text: scan(text, f'src/{name}'))
        marked += [m for m in found if not m.stub]
    return marked


def stub_sources(root=ROOT):
    """Every function marked "// @stub 0x..." in src/stubs/*.cpp, in file order."""
    folder = os.path.join(root, 'src', 'stubs')
    marked = []
    if os.path.isdir(folder):
        for name in sorted(n for n in os.listdir(folder) if n.endswith('.cpp')):
            found = _read(os.path.join(folder, name), 'scan', lambda text: scan(text, f'src/stubs/{name}'))
            marked += [m for m in found if m.stub]
    return marked


def source_objects(root=ROOT):
    """{an object's name, as build() names it and the linker map shows it: its
    source ('src/<name>.cpp' or 'src/stubs/<name>.cpp')}."""
    out = {f'{os.path.splitext(n)[0]}.obj': f'src/{n}' for n in _source_names(root)}
    out.update({standard_object(os.path.splitext(n)[0]): f'src/{n}' for n in _source_names(root)})
    folder = os.path.join(root, 'src', 'stubs')
    if os.path.isdir(folder):
        out.update({f'stubs_{os.path.splitext(n)[0]}.obj': f'src/stubs/{n}' for n in os.listdir(folder)
                    if n.endswith('.cpp')})
    return out


def standin_names(marked):
    """{(path, retail address): the name of its stand-in} for markers listed as
    marked_sources() lists them: the k-th marker of src/<stem>.cpp has
    standin_<stem>_<k>."""
    names, counts = {}, {}
    for m in marked:
        k = counts[m.path] = counts.get(m.path, -1) + 1
        names[(m.path, m.retail)] = f'standin_{os.path.splitext(os.path.basename(m.path))[0]}_{k}'
    return names


def library_outside(functions=LIBRARY_OUTSIDE):
    """The globals that hold the addresses of the library functions in LIBRARY_OUTSIDE."""
    out = []
    for k, (name, params) in enumerate(functions):
        out += [f'extern "C" void __stdcall {name}({params});',
                f'void *volatile standin_library_outside_{k} = (void *)&{name};']
    return out


def entry_source(decls, calls):
    # no _fltused here: float code pulls __fltused from libcmt (fpinit.obj), and a second one clashes
    return ('/* generated by tools/build.py: the image entry point */\n' + '\n'.join(decls) +
            '\nextern "C" int entry(void)\n{\n' + '\n'.join(calls) + '\n\treturn 0;\n}\n')


def ballast_source(functions=BALLAST_FUNCTIONS):
    """Unreferenced functions that only add to the program size the inliner sees
    (see INLINE_THRESHOLD). Nothing calls them, so the image never holds them."""
    out = ['/* generated by tools/build.py: LTCG ballast, discarded by the linker */',
           'static volatile long ltcg_ballast_v[64];',
           '#define B1(k) ltcg_ballast_v[(k) & 63] = ltcg_ballast_v[((k) * 7) & 63] * ((k) + 3) + a;',
           '#define B4(k) B1(k) B1((k) + 1) B1((k) + 2) B1((k) + 3)',
           '#define B32(k) B4(k) B4((k) + 4) B4((k) + 8) B4((k) + 12) B4((k) + 16) B4((k) + 20) B4((k) + 24) '
           'B4((k) + 28)']
    out += [f'void ltcg_ballast_{k}(long a) {{ B32({k}) }}' for k in range(functions)]
    return '\n'.join(out) + '\n'


def tu_inputs(root, headers=None):
    """What tu_source needs besides a source's own markers, read from the
    whole tree at root: the class names its sources and headers declare, the
    classes with a vtable, and the functions retail calls from outside LTCG
    (outside_callees). headers, if given, lists the headers to read."""
    src = os.path.join(root, 'src')
    if headers is None:
        headers = [os.path.join(d, n) for base in ('include', 'src') for d, _, ns in os.walk(os.path.join(root, base))
                   for n in ns if n.endswith('.h')]
    parsed = [os.path.join(src, name) for name in _source_names(root)] + headers
    classes = set().union(*(_read(path, 'declared', _declared) for path in parsed))
    polymorphic = _polymorphic(_read(path, 'class bodies', _class_bodies) for path in parsed)
    outside = outside_callees(read_rows(os.path.join(root, 'config', 'functions.csv')))
    return classes, polymorphic, outside


def link_arguments(exe, response, d3d, force=()):
    """The linker's arguments for an image at exe (its map next to it) of the
    objects listed in the response file response: the D3D members d3d after
    them, then the libraries. force is ['/FORCE:UNRESOLVED'] for a reduced
    image. tools/permute.py --batch links its batch images with these too."""
    map_path = os.path.splitext(exe)[0] + '.map'
    return ['/LTCG', '/NODEFAULTLIB', '/ENTRY:entry', '/SUBSYSTEM:CONSOLE', '/MAP:' + map_path, '/MAPINFO:FIXUPS',
            '/FIXED:NO', *force, f'/OUT:{exe}', '@' + tool_arg(response), *d3d, *LIBRARIES]


def build(root=ROOT, xdk=None, units=None, image=None, include=(), jobs=1, reuse=False, timings=None):
    """Builds the image and returns its map's path. units, if given, is the set
    of sources ('src/<name>.cpp', 'src/stubs/<name>.cpp') of a reduced image
    (see the module docstring). image, if given, is the path to link the image
    to, instead of build/halo2.exe or build/reduced.img; its map goes next to
    it. include lists symbols the link must take in (/INCLUDE), with the
    library objects that define them. jobs compiles that many stale sources
    at once; the link takes the objects in the same order whatever it is.
    reuse keeps the image of the last link when nothing it was
    linked from has changed since (its objects, their times, the link's
    arguments; <image>.inputs records them). timings, a dict if
    given, gets the seconds spent compiling ('compile', of 'compiled' sources)
    and linking ('link', None when the last image was kept)."""
    image = image or os.path.join(root, 'build', EXE_NAME if units is None else REDUCED_NAME + '.img')
    root = os.path.abspath(root)
    xdk = os.path.abspath(xdk or xdk_dir())
    if not os.path.exists(os.path.join(xdk, 'bin', 'vc71', 'CL.Exe')):
        raise SystemExit(f'Xbox SDK 5849 not found at {xdk}. Put its xbox folder at sdk/xbox, '
                         'or set XDK_DIR to it.')
    out = os.path.join(root, 'build')
    os.makedirs(out, exist_ok=True)
    with build_lock.writer(os.path.join(out, '.writer.lock')) as lease:
        _build(root, xdk, units, os.path.abspath(image), include, jobs, reuse, timings, lease)
    return os.path.splitext(image)[0] + '.map'


def _build(root, xdk, units, exe, include, jobs, reuse, timings, lease):
    # the map names an object by its file name alone, so a source must not share one with a D3D member
    clash = sorted(n for n in _source_names(root) if os.path.splitext(n)[0].lower() in D3D_OBJECTS)
    if clash:
        raise SystemExit(f'src/{clash[0]} builds an object with the name of a {D3D_LIBRARY} member that the build '
                         'links as an object (D3D_OBJECTS in tools/build.py); rename the source.')
    d3d = d3d_objects(root, xdk, lease=lease)
    src, out = os.path.join(root, 'src'), os.path.join(root, 'build')
    obj_dir, gen = os.path.join(out, 'obj'), os.path.join(out, 'gen')
    os.makedirs(obj_dir, exist_ok=True)
    os.makedirs(gen, exist_ok=True)
    with open(os.path.join(root, 'config', 'files.json'), encoding='utf-8') as f:
        config = json.load(f)
    headers = [os.path.join(d, n) for base in ('include', 'src') for d, _, ns in os.walk(os.path.join(root, base))
               for n in ns if n.endswith('.h')]
    newest_header = max((os.path.getmtime(h) for h in headers), default=0)
    includes = ['/I', os.path.join(root, 'include'), '/I', src]
    timings = {} if timings is None else timings
    timings.update(compile=0.0, compiled=0, link=None)
    pending = []

    def compile_one(obj, args):
        compile_object(obj, args, root, xdk, lease)

    def compile_pending():
        started = time.perf_counter()
        if jobs > 1:
            parallel_compile(pending, jobs, compile_one)
        else:
            for obj, args in pending:
                compile_one(obj, args)
        # Only the live parent acknowledges a successful batch, after joining workers.
        for obj, _ in pending:
            _remove(obj + '.building')
        timings['compile'] += time.perf_counter() - started
        timings['compiled'] += len(pending)
        pending.clear()

    def compile_(obj, args):
        """Compiles now, or with jobs above 1 with the others, at once, before the link."""
        pending.append((obj, args))
        if jobs == 1:
            compile_pending()

    marked_by_path = {}
    for m in marked_sources(root):
        marked_by_path.setdefault(m.path, []).append(m)

    classes, polymorphic, outside = tu_inputs(root, headers)

    objects, entry_calls, entry_decls, standard = [], [], [], []
    for name in _source_names(root):
        if units is not None and f'src/{name}' not in units:
            continue
        path = os.path.join(src, name)
        stem = os.path.splitext(name)[0]
        text = _read(path)
        flags = file_flags(text, name, config)
        obj = os.path.join(obj_dir, stem + '.obj')
        marked = marked_by_path.get(f'src/{name}')
        compiled, depends = path, [path, os.path.join(root, 'config', 'files.json')]
        if marked:
            compiled = os.path.join(gen, f'{stem}_tu.cpp')
            source = tu_source(os.path.abspath(path), marked, stem, classes, polymorphic, outside,
                               keep_results='/GL-' in flags)
            if not os.path.exists(compiled) or open(compiled, encoding='utf-8').read() != source:
                with open(compiled, 'w', encoding='utf-8') as f:
                    f.write(source)
            depends.append(compiled)
            standins = [f'standin_{stem}_{k}' for k, m in enumerate(marked) if m.kind not in ('vcall', 'adjustor')]
            standins += [f'standin_{stem}_vtable_{j}' for j in range(len(vtable_classes(marked, polymorphic)))]
            first = {f'standin_{stem}_{k}': ENTRY_FIRST.index(m.retail) for k, m in enumerate(marked)
                     if m.retail in ENTRY_FIRST and m.kind not in ('vcall', 'adjustor')}
            for standin in standins:
                entry_decls.append((first.get(standin, len(ENTRY_FIRST)), f'void {standin}(void);'))
                entry_calls.append((first.get(standin, len(ENTRY_FIRST)), f'\t{standin}();'))
            if standard_constructors(marked):
                standard.append((stem, standard_source(text, marked, stem, classes)))
        if _needs_compile(obj, depends, newest_header):
            compile_(obj, ['/c', *compile_flags(source_flags(flags)), *includes, compiled])
        objects.append(obj)

    folder = os.path.join(src, 'stubs')
    if os.path.isdir(folder):
        for name in sorted(n for n in os.listdir(folder) if n.endswith('.cpp')):
            if units is not None and f'src/stubs/{name}' not in units:
                continue
            path = os.path.join(folder, name)
            obj = os.path.join(obj_dir, f'stubs_{os.path.splitext(name)[0]}.obj')
            if _needs_compile(obj, [path], newest_header):
                # /O2 without /Gy (VC7.1 has no /Gy-): the stubs are not packaged as COMDATs, so the linker never folds identical bodies
                compile_(obj, ['/c', '/Og', '/Oi', '/Ot', '/Oy', '/Ob2', '/Gs', '/GF', '/Gr', *includes, path])
            objects.append(obj)

    # after the stubs: like them, built without LTCG (see standard_source)
    for stem, text in standard:
        generated, obj = os.path.join(gen, f'{stem}_standard.cpp'), os.path.join(obj_dir, standard_object(stem))
        if not os.path.exists(generated) or open(generated, encoding='utf-8').read() != text:
            with open(generated, 'w', encoding='utf-8') as f:
                f.write(text)
        if _needs_compile(obj, [generated], newest_header):
            compile_(obj, ['/c', '/Og', '/Oi', '/Ot', '/Oy', '/Ob2', '/Gs', '/GF', '/Gr', *includes, generated])
        objects.append(obj)

    ballast = os.path.join(gen, 'ltcg_ballast.cpp')
    ballast_text = ballast_source()
    ballast_obj = os.path.join(obj_dir, 'ltcg_ballast.obj')
    if not os.path.exists(ballast) or open(ballast, encoding='utf-8').read() != ballast_text:
        with open(ballast, 'w', encoding='utf-8') as f:
            f.write(ballast_text)
    if _needs_compile(ballast_obj, [ballast], 0):
        compile_(ballast_obj, ['/c', '/GL', '/O2', '/Gr', f'/d2inlT{INLINE_THRESHOLD}', ballast])
    objects.append(ballast_obj)

    entry_name = 'entry' if units is None else f'entry_{REDUCED_NAME}'
    entry = os.path.join(gen, entry_name + '.cpp')
    entry_decls = [d for _, d in sorted(entry_decls, key=lambda d: d[0])]  # stable: source-file order otherwise
    entry_calls = [c for _, c in sorted(entry_calls, key=lambda c: c[0])]
    entry_text = entry_source([*entry_decls, *library_outside()], entry_calls)
    entry_obj = os.path.join(obj_dir, entry_name + '.obj')
    if not os.path.exists(entry) or open(entry, encoding='utf-8').read() != entry_text:
        with open(entry, 'w', encoding='utf-8') as f:
            f.write(entry_text)
    if _needs_compile(entry_obj, [entry], newest_header):
        compile_(entry_obj, ['/c', '/GL', *SIZE_FLAGS, entry])
    objects.append(entry_obj)
    compile_pending()
    incomplete = [path for path in [*objects, *d3d] if not object_file_ok(path)]
    if incomplete:
        raise SystemExit(f'not linking: {len(incomplete)} object(s) missing or not whole, such as {incomplete[0]}; '
                         'build again to regenerate it')

    if units is None:
        response, force = os.path.join(out, 'link_objects.rsp'), []
    else:
        response, force = os.path.join(out, f'link_{REDUCED_NAME}.rsp'), ['/FORCE:UNRESOLVED']
    map_path = os.path.splitext(exe)[0] + '.map'
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    # the objects go in a response file: listed on the command line, their paths
    # outgrow Windows' 32K command-line limit
    with open(response, 'w', encoding='utf-8') as f:
        f.write(''.join(f'"{tool_arg(obj)}"\n' for obj in objects))
        f.write(''.join(f'/INCLUDE:{symbol}\n' for symbol in include))
    # the D3D members go after the program's objects and before the libraries (see D3D_OBJECTS)
    link = link_arguments(exe, response, d3d, force)
    with build_lock.writer(exe + '.lock') as image_lease:
        if reuse:
            stamp = exe + '.inputs'
            linked = objects + d3d
            inputs = ''.join(f'{line}\n' for line in [*link, *include, *(
                f'{obj} {stat.st_mtime_ns} {stat.st_size}' for obj, stat in zip(linked, map(os.stat, linked)))])
            if not os.path.exists(exe + '.building') and all(map(os.path.exists, (exe, map_path, stamp))):
                with open(stamp, encoding='utf-8') as f:
                    if f.read() == inputs:
                        return
        open(exe + '.building', 'a').close()
        _remove(exe + '.inputs')
        started = time.perf_counter()
        run_tool('Link.Exe', link, root, xdk, lease=image_lease, input_lease=lease)
        timings['link'] = time.perf_counter() - started
        if reuse:
            with open(stamp, 'w', encoding='utf-8') as f:
                f.write(inputs)
        _remove(exe + '.building')


if __name__ == '__main__':
    print(build())
