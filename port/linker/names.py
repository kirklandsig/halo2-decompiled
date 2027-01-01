"""A symbol's name taken apart: Microsoft's form, Linux's, and the plain one a person writes.

Start with demangle_all for the readable declarations and name_parts for the names in them."""

import functools
import re
import subprocess

from .common import environment, find_tool


def parameter_start(text):
    """Find the opening parenthesis of the final parameter list, or None if it has no match."""
    if not text.endswith(")"):
        return None
    depth = 0
    for i in range(len(text) - 1, -1, -1):
        if text[i] == ")":
            depth += 1
        elif text[i] == "(":
            depth -= 1
            if depth == 0:
                return i
    return None


def bare_name(text):
    """Extract a qualified name from a demangled declaration.
    For a conversion operator, the result can be just the type name.
    For example, 'void __fastcall unit_begin_wandering(long)' gives 'unit_begin_wandering'.
    Return the original text if no name can be identified."""
    t = text.strip()
    for tail in (" const", " volatile"):
        while t.endswith(tail):
            t = t[:-len(tail)].rstrip()
    i = parameter_start(t)
    if i is not None:
        t = t[:i].rstrip()
        if t.endswith(")"):             # For a function pointer, look inside the group before the parameters.
            t = t[t.rfind("(") + 1:-1]
    m = re.search(r"((?:[A-Za-z_]\w*(?:<[^<>]*>)?::)*~?[A-Za-z_][\w.]*)$", t)
    return m.group(1) if m else text


def demangle_all(names):
    """Return {mangled: demangled}, by c++filt, and by llvm-undname for Microsoft names when it is installed.
    A name that cannot be read maps to itself."""
    out = {}
    names = list(names)
    if not names:
        return out
    gnu = [n for n in names if not n.startswith("?")]
    ms = [n for n in names if n.startswith("?")]
    if gnu:
        p = subprocess.run(["c++filt"], input="\n".join(gnu) + "\n", capture_output=True,
                           text=True, env=environment())
        res = p.stdout.split("\n")
        for n, d in zip(gnu, res):
            out[n] = d or n
    if ms:
        tool = find_tool("llvm-undname")
        if tool:
            p = subprocess.run([tool], input="\n".join(ms) + "\n", capture_output=True,
                               text=True, env=environment(), errors="replace")
            lines = p.stdout.split("\n")
            i = 0
            while i + 1 < len(lines):      # each name: itself, its demangled form, a blank line
                if lines[i] in out or not lines[i].startswith("?"):
                    i += 1
                    continue
                out[lines[i]] = lines[i + 1] or lines[i]
                i += 3
    for n in names:
        out.setdefault(n, n)
    return out


SPECIAL_RE = re.compile(r"^(vtable for|typeinfo for|typeinfo name for|VTT for|construction vtable for|"
                        r"guard variable for|non-virtual thunk to|virtual thunk to|"
                        r"covariant return thunk to|reference temporary #\d+ for) (.*)$")


def nonstatic_member(head):
    """Whether a Microsoft function declaration is a nonstatic class member's.
    It is if it has an access specifier and no static."""
    return bool(re.match(r"\s*(public|private|protected):", head)) and not re.search(r"\bstatic\b", head)


def split_const(text):
    """Return the text without a trailing const, the opening parenthesis index or None, and the qualifier."""
    qualifier = " const" if text.endswith(" const") else ""
    if qualifier:
        text = text[:-len(qualifier)]
    return text, parameter_start(text), qualifier


def strip_params(d):
    """'a::b(int, c*) const' -> 'a::b'; data names pass through."""
    d, i, _ = split_const(d.strip())
    if i is None:
        return d
    base = d[:i]
    # A template function's demangled name can start with its return type.
    if " " in base and "operator" not in base:
        base = base.rsplit(" ", 1)[-1]
    return base


# A Microsoft data name: ?name@class@space@@ and a digit from 0 to 3. The group holds the name and its scopes,
# innermost first.
MS_DATA_RE = re.compile(r"^\?([A-Za-z_]\w*(?:@[A-Za-z_]\w*)*)@@[0-3]")


def qualified_parts(qualified, *, is_class=False):
    """Return the qualified name, its last identifier and the class name for a class symbol."""
    return qualified, qualified.split("::")[-1], qualified if is_class else None


@functools.lru_cache(maxsize=None)
def ms_name_parts(d):
    """Return name_parts' three values for a Microsoft name as llvm-undname writes it.
    A virtual table or type information gives its class. For a pointer to a function, the name is the one
    after the '*'. An operator keeps its whole spelling, spaces included."""
    m = re.search(r"([\w:<>]+)::`(?:vftable|vbtable|RTTI[^']*)'", d)
    if m:
        return qualified_parts(m.group(1), is_class=True)
    m = re.match(r"^[^(]*\(\s*__\w+\s*\*\s*([\w:]+)\s*\)\s*\(", d)
    op = re.search(r"[\w:]*\boperator\b", d)
    if m:
        q = m.group(1)
    elif op:
        base = strip_params(d) if d.rstrip().endswith((")", ") const")) else d
        i = base.find(op.group(0))
        q = base[i:].strip() if i >= 0 else op.group(0)
        return qualified_parts(q)
    else:
        q = strip_params(d)
        words = q.split()
        if words:
            q = words[-1]
    q = re.sub(r"<.*>", "", q).lstrip("*&")
    return qualified_parts(q)


CC_RE = re.compile(r"\b__(?:cdecl|stdcall|fastcall|thiscall|vectorcall)\b\s*")


@functools.lru_cache(maxsize=None)
def linux_key(d):
    """Convert a demangled Microsoft function name to a key comparable with a Linux signature.
    Keep the qualified name, parameters and trailing const. Drop calling conventions from parameters.
    For ordinary names, strip template arguments from the last word before the parameter list.
    Spaces in template arguments can cut off part of the name.
    Return None if the parameter list cannot be identified."""
    d = re.sub(r"^(?:\[thunk\]:)?\s*(?:public|private|protected): ", "", d)
    d = re.sub(r"\b(?:virtual|static) ", "", d)
    d, i, tail = split_const(d)
    if i is None:
        return None
    op = re.search(r"[\w:]*\boperator\b.*$", d[:i])
    q = op.group(0).strip() if op else ms_name_parts(d)[0]
    return q + CC_RE.sub("", d[i:]) + tail


ADDR_NAME_RE = re.compile(r"_([0-9a-f]{5,8})$")          # a name with its retail address at its end
C_DECORATED_RE = re.compile(r"^[_@]([A-Za-z_]\w*)@(\d+)$")


def decorated_c_name(name):
    """Return the C identifier, calling convention and argument byte count as written, or None."""
    match = C_DECORATED_RE.match(name)
    if match:
        return match.group(1), "__fastcall" if name.startswith("@") else "__stdcall", match.group(2)
    return None


def c_name(name):
    """A C name without the Microsoft target's decoration: _name@N for a standard call, @name@N for a fast call (a plain C
    call has none)."""
    decorated = decorated_c_name(name)
    return decorated[0] if decorated else name


def c_convention(name):
    """Return the calling convention recorded in a Microsoft C name, or __cdecl for a plain C name.
    A Microsoft C++ name beginning with '?' gives an empty string. Use this only for Microsoft names."""
    decorated = decorated_c_name(name)
    if decorated:
        return decorated[1]
    return "__cdecl" if not name.startswith("?") else ""


@functools.lru_cache(maxsize=None)
def name_parts(demangled, mangled=None):
    """Return (qualified name, unqualified identifier, class name or None).
    Virtual tables and type information identify a class. Supply the original mangled name
    to recognize Microsoft symbols and recover the scopes of data names."""
    if mangled is not None and mangled.startswith("?"):
        m = MS_DATA_RE.match(mangled)
        if m:
            # a global's Microsoft name spells its scopes innermost first: ?name@class@space@@3... is space::class::name
            q = "::".join(reversed(m.group(1).split("@")))
            return qualified_parts(q)
        return ms_name_parts(demangled)
    m = SPECIAL_RE.match(demangled)
    if m:
        what, rest = m.group(1), m.group(2)
        if what.startswith(("vtable", "typeinfo", "VTT", "construction")):
            return qualified_parts(rest.strip(), is_class=True)
        demangled = rest
    q = strip_params(demangled)
    q = re.sub(r"<.*>", "", q) if "operator<" not in q else q
    return qualified_parts(q)


def split_signature(d):
    """Split a demangled signature into (text before the parameter list, parameters, trailing qualifier).
    Omit the outer parentheses. The qualifier is ' const' or ''. Return None if no matching list is found."""
    d, i, tail = split_const(d.strip())
    if i is None:
        return None
    return d[:i].rstrip(), d[i + 1:-1], tail


# The parts of a mangled Linux name that hold digits. Only the group is the length of the identifier after it.
MANGLED_PART_RE = re.compile(r"S[0-9A-Z]*_|T\d*_|L[a-z]n?\d+E|A\d+_|C[123]|D[012]|(\d+)|.", re.S)


def in_identifier(name, at):
    """Whether the letter at this place of a mangled Linux name belongs to an identifier, which follows its length."""
    begin = end = len("_Z")
    while end <= at:
        begin, part = end, MANGLED_PART_RE.match(name, end)
        end = part.end() + int(part[1] or 0)
    return begin < at


def other_variant(name):
    """Swap the Linux constructor or destructor markers (complete-object C1 and D1, base-object C2 and D2),
    or return None. The bridge checks for virtual bases before using the other variant."""
    if not name.startswith("_ZN"):
        return None
    for a, b in (("C1E", "C2E"), ("C2E", "C1E"), ("D1E", "D2E"), ("D2E", "D1E")):
        k = name.rfind(a)
        while k > 0 and in_identifier(name, k):
            k = name.rfind(a, 0, k)
        if k > 0:
            return name[:k] + b + name[k + 3:]
    return None
