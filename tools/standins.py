"""Parse @retail and @stub markers and generate C++ callers for the checker.

tools/build.py uses scan() to read markers from C++ source files. For each
source with @retail markers, tu_source() generates a translation unit that
includes the source and adds callers to keep the marked functions in the
linked image. The checker uses standin_names() to identify overloads.
"""
import os
import re
from dataclasses import dataclass

# A marker can name a compiler-generated symbol directly. Otherwise the
# following definition supplies the signature. "standard" preserves the
# calling convention under link-time code generation (LTCG). "abstract"
# calls the constructor directly on the buffer without creating an instance.
MARKER = re.compile(
    r'^\s*//\s*@(?P<tag>retail|stub)\s+(?P<address>0x[0-9a-fA-F]+)'
    r'(?:\s+(?P<deleting>deleting)(?:\s+(?P<deleting_class>[A-Za-z_][\w:]*))?'
    r'|\s+destructor\s+(?P<destructor>[A-Za-z_][\w:]*)'
    r'|\s+(?P<standard>standard)'
    r'|\s+vcall\s+(?P<vcall>0x[0-9a-fA-F]+)'
    r'|\s+adjustor\s+(?P<adjustor>[A-Za-z_][\w:]*)\s+(?P<offset>0x[0-9a-fA-F]+|\d+)'
    r'|\s+(?P<abstract>abstract))?\s*$'
)
DELETING = "`deleting destructor'"  # the compiler's deleting destructor (??_G or ??_E), as linkmap names it


# Both generated buffers have 16 slots. Each argument starts 16 bytes
# after the previous one, regardless of its C++ type.
ARGUMENT_STRIDE = 16


@dataclass
class Marked:
    """One source marker, its retail virtual address and its C++ signature.

    name is the plain name used by linkmap. params holds the fixed parameter
    types in declaration order, without parameter names or default values.
    """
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
    """Split a parameter list at commas outside parentheses, brackets and template arguments."""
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
    """Extract the type from a parameter declaration, dropping any default
    value. Treat a named one-dimensional array as a pointer if its bound
    is empty or consists of decimal digits."""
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


def _read_signature(lines, i, path, marker):
    """Build a Marked from the marker at lines[i] and the following function
    definition. Report invalid signatures and marker combinations with path
    and a one-based line number."""
    header = ''
    for later in lines[i + 1:]:
        header += ' ' + later.split('//')[0]
        if '{' in later:
            break
    # Strip block comments before matching the function name. The first
    # '{' ends the header even inside a comment, leaving an unmatched '/*'.
    header = re.sub(r'/\*.*?\*/', ' ', header.split('{')[0])
    if '/*' in header or '*/' in header:
        raise SystemExit(f'{path}:{i + 2}: a block comment after @{marker["tag"]} {marker["address"]} runs into the '
                         f'function; put the note above the marker as // lines')
    header = ' '.join(header.split())
    signature = HEADER.match(header)
    inner = signature and _balanced(header, signature.end() - 1)
    if inner is None:
        raise SystemExit(f'{path}:{i + 2}: cannot read the function after @{marker["tag"]} {marker["address"]}')
    params = [_param_type(p) for p in _split_params(inner) if p != '...']  # a stand-in passes no variadic arguments
    if params == ['void']:
        params = []
    name = signature.group(2)
    cls, kind = _kind(name)
    returns = ' '.join(QUALIFIERS.sub(' ', signature.group(1)).split())
    if kind in ('constructor', 'destructor'):
        returns = ''
    if marker["deleting"]:  # "deleting": the deleting destructor the compiler builds around this destructor
        if kind != 'destructor':
            raise SystemExit(f'{path}:{i + 1}: "deleting" marks a destructor, not {name}')
        name, kind = f'{cls}::{DELETING}', 'deleting'
    standard = bool(marker["standard"])
    if standard and (marker["tag"] == 'stub' or kind not in ('function', 'method', 'constructor')):
        raise SystemExit(f'{path}:{i + 1}: "standard" marks a decompiled function, method or constructor, '
                         f'not {name}')
    abstract = bool(marker["abstract"])
    if abstract and (marker["tag"] == 'stub' or kind != 'constructor'):
        raise SystemExit(f'{path}:{i + 1}: "abstract" marks a decompiled constructor, not {name}')
    trailer = header[signature.end() + len(inner) + 1:]
    convention = CONVENTION.search(signature.group(1))
    return Marked(path, int(marker["address"], 16), name,
                  returns or ('int' if kind == 'function' else ''),
                  params, marker["tag"] == 'stub', cls, kind,
                  bool(re.match(r'\s*const\b', trailer)),
                  standard, abstract, convention.group(1) if convention else '')


def scan(text, path):
    """Return the @retail and @stub markers in source order as a list of
    Marked objects. text is the source itself. path identifies it in the
    results and in error messages."""
    lines = text.splitlines()
    found = []
    for i, line in enumerate(lines):
        marker = MARKER.match(line)
        if not marker:
            continue
        address = int(marker["address"], 16)
        stub = marker["tag"] == 'stub'
        if marker["deleting_class"]:
            cls = marker["deleting_class"]
            found.append(Marked(path, address, f'{cls}::{DELETING}', '', [],
                                stub, cls, 'deleting'))
            continue
        if marker["destructor"]:
            cls = marker["destructor"]
            found.append(Marked(path, address, f'{cls}::~{cls.rpartition("::")[2]}', '', [],
                                stub, cls, 'destructor'))
            continue
        if marker["vcall"]:
            if stub:
                raise SystemExit(f'{path}:{i + 1}: "vcall" marks a thunk the build emits, not a stub')
            found.append(Marked(path, address, vcall_name(int(marker["vcall"], 16)), '', [],
                                kind='vcall'))
            continue
        if marker["adjustor"]:
            if stub:
                raise SystemExit(f'{path}:{i + 1}: "adjustor" marks a thunk the build emits, not a stub')
            # A class alone names its deleting destructor. Class::member
            # names a specific method. The base offset accepts decimal or hex.
            cls, _, member = marker["adjustor"].rpartition('::')
            if not cls:
                cls, member = member, DELETING
            found.append(Marked(path, address, adjustor_name(cls, member, int(marker["offset"], 0)), '', [],
                                False, cls, 'adjustor'))
            continue
        found.append(_read_signature(lines, i, path, marker))
    return found


def vcall_name(offset):
    """The plain name (as linkmap names it) of the compiler's thunk that calls
    through the vtable slot at offset."""
    return f"`vcall'{{{offset:#x}}}"


def adjustor_name(cls, member, offset):
    """The plain name (as linkmap names it) of the compiler's this-adjustor
    thunk for cls's member reached through a base at offset."""
    return f"{cls}::{member}`adjustor{{{offset:#x}}}'"


def class_names(text):
    """Class, struct and union names declared in one source file."""
    return set(CLASS_DECLARATION.findall(text)) | set(CLASS_TYPEDEF.findall(text))


def class_bodies(text):
    """Return (name, declares_virtual, base_names, declares_pure_virtual)
    for each class or struct definition the scanner recognizes in text.
    Both flags describe the body alone. Inheritance is handled separately."""
    out = []
    for m in CLASS_BODY.finditer(text):
        body = _balanced(text, m.end() - 1, '{', '}') or ''
        bases = [part.split()[-1] for part in (m.group(2) or '').split(',') if part.split()]
        out.append((m.group(1), bool(re.search(r'\bvirtual\b', body)), bases, bool(PURE_VIRTUAL.search(body))))
    return out


def polymorphic_classes(bodies):
    """Combine the class_bodies() results from all sources and headers.
    Return names of classes with declared or inherited virtual members,
    excluding those whose own bodies declare a pure virtual member."""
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
    """Return the classes that need a copy-construction stand-in, in order
    of first appearance in this source's markers. A marked constructor
    already emits the vtable. Copy-construction would introduce an implicit
    constructor with the same plain name."""
    constructed = {m.cls for m in marked if m.kind == 'constructor'}
    out = []
    for m in marked:
        if (m.cls and m.cls.rpartition('::')[2] in polymorphic and m.cls not in out
                and m.cls not in constructed):
            out.append(m.cls)
    return out


def _is_class(kind, classes):
    """Does the type spelling start with a class, struct or union keyword
    or contain a name from the set of known class types?"""
    words = re.findall(r'[A-Za-z_]\w*', kind)
    return bool(words) and (words[0] in ('struct', 'class', 'union') or any(w in classes for w in words))


def _argument(kind, offset, prefix, classes):
    """An expression reading one parameter of type `kind` from the argument buffer.
    offset is in bytes. Scalars and pointers use volatile loads to prevent
    constant folding. A reference loads a pointer and dereferences it.
    For a class passed by value, the cast removes volatile so the ordinary
    copy constructor can accept the source object."""
    place = f'standin_{prefix}_arguments + {offset}'
    if kind.endswith('&'):
        return f'**({kind[:-1].strip()} * volatile *)({place})'
    if '*' not in kind and _is_class(kind, classes):
        return f'*({kind} *)(void *)({place})'
    return f'*({kind} volatile *)({place})'


def outside_callees(rows):
    """Return the retail addresses of game functions called by library or
    third-party code, using the rows from inventory.read_rows().

    Ignore exception-handling stubs and any caller with a source path.
    A library signature alone can misidentify game code. For example,
    0x22ec84 has the same bytes as CTcpSocket::HasConnectedChild."""
    out = set()
    for r in rows.values():
        if r['owner'] not in ('game', 'eh') and not r.get('source'):
            out.update(t for t in (int(c, 16) for c in r['calls'].split())
                       if rows.get(t, {}).get('owner') == 'game')
    return out


def address_escape(m, name):
    """Return a C++ declaration for a volatile global called name that holds
    the address of function or method m. Taking its address preserves its
    calling convention under LTCG. Other marker kinds return None."""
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


def caller_name(stem, index):
    return f'standin_{stem}_{index}'


def vtable_caller_name(stem, index):
    return f'standin_{stem}_vtable_{index}'


def callers(marked):
    """Yield (index, marker) for each marker that needs a caller. Thunks
    occupy an index in the source but get no caller of their own."""
    for index, marker in enumerate(marked):
        if marker.kind not in ('vcall', 'adjustor'):
            yield index, marker


def _emit_caller(out, m, k, prefix, buffer, classes, keep_results):
    """Append the C++ caller for marker m at source index k to out.
    prefix identifies the source and buffer names its argument storage.
    keep_results also saves class results for builds without /GL."""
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
    out.append(f'void {caller_name(prefix, k)}(void) {{ {call}; }}')


def tu_source(source_abs, marked, prefix, classes=(), polymorphic=(), outside=(), keep_results=False):
    """Return C++ source that includes source_abs and adds stand-ins for
    marked. prefix is the original source file's stem. build.tu_inputs() supplies
    classes, polymorphic and outside.

    Emit the copy constructors selected by vtable_classes() before turning
    off inlining. This lets the compiler inline implicit and deleting
    destructors as in retail.

    For functions and methods marked "standard" or listed in outside, store
    their addresses in globals to preserve their calling conventions.
    The checker ignores this data. The remaining callers use arguments
    from a volatile buffer and keep the calls out of line. keep_results
    preserves calls that return class values when compiling without /GL."""
    buffer = f'standin_{prefix}_arguments'
    vtables = vtable_classes(marked, polymorphic)
    out = [f'/* generated by tools/build.py: {os.path.basename(source_abs)} with its stand-in callers */',
           f'#include "{source_abs}"']
    if vtables or any(m.kind == 'constructor' for m in marked):
        out.append('#include <new>')
    out.append(f'static __declspec(align(16)) unsigned char volatile {buffer}[{ARGUMENT_STRIDE * 16}];')
    for j, cls in enumerate(vtables):
        copied = f'*({cls} *)(void *)({buffer} + {ARGUMENT_STRIDE})'
        out.append(f'void {vtable_caller_name(prefix, j)}(void) {{ ::new ((void *){buffer}) {cls}({copied}); }}')
    out += ['#pragma auto_inline(off)', '#pragma inline_depth(0)']
    for k, m in enumerate(marked):
        escape = (m.retail in outside or m.standard) and not m.stub and address_escape(
            m, f'standin_{prefix}_outside_{k}')
        if escape:
            out.append(escape)
    for k, m in callers(marked):
        _emit_caller(out, m, k, prefix, buffer, classes, keep_results)
    return '\n'.join(out) + '\n'


def standard_constructors(marked):
    """The constructors among a source's markers whose marker says "standard"."""
    return [m for m in marked if m.kind == 'constructor' and m.standard]


def standard_source(source_text, marked, prefix, classes=()):
    """Generate a separate C++ caller for each constructor marked "standard".

    C++ cannot take a constructor's address. The build compiles these
    callers without LTCG so the constructors keep the standard thiscall
    convention when called from outside the LTCG object.

    Copy the #include lines from source_text so the callers can see the
    class declarations. Each class must be declared in an included header.
    The constructor bodies stay in the original source's LTCG object.

    Each caller constructs an object in a volatile buffer. Nothing calls
    these functions, but the linker keeps them because the compiler does
    not package them as separate COMDATs."""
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
    """The name of the object build() builds from standard_source for <stem>.cpp."""
    return f'standard_{stem}.obj'


def standin_names(marked):
    """Map (path, retail address) to the caller name for each marker from
    build.marked_sources(). Number markers from zero within each source.
    Thunks receive names here even though callers() skips them."""
    names, counts = {}, {}
    for m in marked:
        k = counts[m.path] = counts.get(m.path, -1) + 1
        stem = os.path.splitext(os.path.basename(m.path))[0]
        names[(m.path, m.retail)] = caller_name(stem, k)
    return names
