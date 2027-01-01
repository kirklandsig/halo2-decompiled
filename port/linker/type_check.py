"""Report disagreements between object files in type-clashes.tsv.
Decorated Microsoft C++ names encode global types, function return types and calling conventions.
The check runs only for links that use those names."""

import collections
import re

from .names import MS_DATA_RE, linux_key, ms_name_parts, parameter_start
from .objects import STRONG_TYPES, UNDEF_TYPES, WEAK_TYPES

# One object's use of a global or a function. type is a global's type or a function's whole demangled declaration.
# size is the size of a global's definition where nm gives one, else None.
# role is "definition", "inline definition" or "declaration".
# site estimates the declaration or definition's file and line. Line 0 means no location was found.
# source is the object's recorded source name. With --source, it keeps the original file name.
Use = collections.namedtuple("Use", "type size site role source")


def outer_bound_free(text):
    """Replace the outer bound with [] so global_clash can report bound differences separately from type differences."""
    return re.sub(r"\[(\d*)\]((?:\[\d*\])*)$", r"[]\2", text, count=1)


def global_type(plain, name):
    """The type in a global's demangled Microsoft name."""
    # A function pointer's name precedes its parameters, which are part of the type.
    at = plain.rfind(name, 0, parameter_start(plain))
    text = (plain[:at] + plain[at + len(name):]).strip() if at >= 0 else plain
    return re.sub(r"^(?:public|private|protected): (?:static )?", "", re.sub(r"\s+(?=[*&])", "", text))


def globals_used(link):
    """{a global's plain name: [Use]}"""
    used = collections.defaultdict(list)
    for obj, symbols in link.tables.items():
        source = link.file_of(obj)
        for mangled, kind, size in symbols:
            if not MS_DATA_RE.match(mangled) or not (kind in STRONG_TYPES or kind in WEAK_TYPES or kind in UNDEF_TYPES):
                continue
            plain = link.plain.get(mangled, mangled)
            name, defines = ms_name_parts(plain)[0], kind not in UNDEF_TYPES
            file, line = link.index.visible_decl(name.split("::")[-1], source, defines)
            used[name].append(Use(global_type(plain, name), size if defines else None, "%s:%d" % (file, line),
                                  "definition" if defines else "declaration", source))
    return used


def global_clash(uses):
    """What the uses of one global differ in: 'type', 'array bound', 'size' or None."""
    if len(set(outer_bound_free(use.type) for use in uses)) > 1:
        return "type"
    if len(set(use.type for use in uses if not use.type.endswith("[]"))) > 1:
        return "array bound"
    sizes = set(use.size for use in uses if use.role == "definition" and use.size is not None)
    return "size" if len(sizes) > 1 else None


def function_clashes(link):
    """Finds functions with different Microsoft signatures for the same Linux key.
    Groups them by the name, parameters and method const qualifier that Linux keeps.
    Returns (Linux key, reported difference, list of uses) for each clash."""
    named = collections.defaultdict(lambda: collections.defaultdict(dict))
    for obj, symbols in link.tables.items():
        for mangled, kind, size in symbols:
            plain = link.plain.get(mangled)
            if not mangled.startswith("?") or MS_DATA_RE.match(mangled) or plain is None or "`" in plain:
                continue
            role = "inline definition" if kind in WEAK_TYPES else "definition" if kind in STRONG_TYPES else \
                "declaration" if kind in UNDEF_TYPES else None
            key = linux_key(plain) if role else None
            if key:
                named[key][plain][link.file_of(obj)] = role
    clashes = []
    for key, forms in sorted(named.items()):
        if len(forms) > 1:
            name = key.partition("(")[0]
            uses = [Use(plain, None, function_site(link.index, name, source, role), role, source)
                    for plain, sources in sorted(forms.items()) for source, role in sorted(sources.items())]
            convention_only = len(set(re.sub(r"__\w+call ", "", plain) for plain in forms)) == 1
            clashes.append((key, "function: " + ("convention" if convention_only else "return type or convention"), uses))
    return clashes


def function_site(index, name, source, role):
    """Estimate the function's location from its name. In the source file, try a definition
    by qualified name, then a definition or declaration by short name. A short name can
    match another symbol. For a definition, also try headers. Line 0 means no location was found."""
    ident = name.split("::")[-1]
    names = (name,) if name == ident else (name, ident)
    line = next((d.line for key in names for d in index.defs.get(key, ())
                 if d.file == source and d.kind == "function"), 0)
    if not line:
        line = next((line for file, line, _ in index.decls.get(ident, ()) if file == source), 0)
    if not line and role != "declaration":
        for d in index.defs.get(name, []):
            if d.file.endswith(".h"):
                return "%s:%d" % (d.file, d.line)
    return "%s:%d" % (source, line)


def list_type_clashes(link):
    """type-clashes.tsv, one row per type, role and site in a clash. Without Microsoft names, delete the old list."""
    path = link.out / "type-clashes.tsv"
    if not link.microsoft:
        path.unlink(missing_ok=True)
        link.tell("types", "type check: not made (a Linux name carries no type; the port's compiler's link has it)")
        return
    used = globals_used(link)
    clashes = []
    for name, uses in sorted(used.items()):
        difference = global_clash(uses)
        if difference:
            clashes.append((name, difference, uses))
    clashes += function_clashes(link)
    rows = []
    for name, difference, uses in clashes:
        places = collections.OrderedDict()
        for use in uses:
            places.setdefault((use.type, use.role, use.site), set()).add(use.source)
        rows += [(name, difference, *place,
                  ", ".join(sorted(sources)[:4]) + (" (+%d)" % (len(sources) - 4) if len(sources) > 4 else ""))
                 for place, sources in places.items()]
    link.write_list(path.name, ("symbol", "kind", "type", "defines", "site", "source files"), rows)
    kinds = collections.Counter(difference for _, difference, _ in clashes)
    link.tell("types", "type check: %d globals named in the objects; %d globals and functions the objects disagree on (%s)" % (
        len(used), len(clashes), ", ".join("%s %d" % kv for kv in kinds.items()) or "none"))
