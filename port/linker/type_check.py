"""Do the files agree on each global's type, and on each function's calling convention and result? The port's compiler says so
itself, as the console's did: the names it gives carry both (type-clashes.tsv). A Linux name carries neither."""

import collections
import re

from .names import MS_DATA_RE, linux_key, ms_name_parts
from .objects import STRONG_TYPES, UNDEF_TYPES, WEAK_TYPES

Use = collections.namedtuple("Use", "type size site what source")       # one object's use of a name, as its file has it


def outer_bound_free(text):
    """A type with its outermost array bound removed: a difference only there is one symbol on the console too."""
    return re.sub(r"\[(\d*)\]((?:\[\d*\])*)$", r"[]\2", text, count=1)


def global_type(plain, name):
    """The type in a global's demangled Microsoft name."""
    text = plain[:plain.rfind(name)].strip() if name in plain else plain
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
    sizes = set(use.size for use in uses if use.what == "definition" and use.size is not None)
    return "size" if len(sizes) > 1 else None


def function_clashes(link):
    """[(a function's name and parameters, what differs, [Use])] of those that two files name with another calling convention
    or result."""
    named = collections.defaultdict(lambda: collections.defaultdict(dict))
    for obj, symbols in link.tables.items():
        for mangled, kind, size in symbols:
            plain = link.plain.get(mangled, "`")
            if not mangled.startswith("?") or MS_DATA_RE.match(mangled) or "`" in plain:
                continue
            what = "inline definition" if kind in WEAK_TYPES else "definition" if kind in STRONG_TYPES else \
                "declaration" if kind in UNDEF_TYPES else None
            if what and linux_key(plain):
                named[linux_key(plain)][plain][link.file_of(obj)] = what
    clashes = []
    for key, forms in sorted(named.items()):
        if len(forms) > 1:
            uses = [Use(plain, None, function_site(link.index, re.sub(r"\(.*$", "", key), source, what), what, source)
                    for plain, sources in sorted(forms.items()) for source, what in sorted(sources.items())]
            same = len(set(re.sub(r"__\w+call ", "", plain) for plain in forms)) == 1
            clashes.append((key, "function: " + ("convention" if same else "return type or convention"), uses))
    return clashes


def function_site(index, name, source, what):
    """The place in a file of its definition or declaration of a function, or of a header's inline definition."""
    ident = name.split("::")[-1]
    line = next((d.line for d in index.defs.get(name, []) + index.defs.get(ident, []) if d.file == source and d.kind == "function"),
                0) or next((l for file, l, _ in index.decls.get(ident, ()) if file == source), 0)
    if not line and what != "declaration":
        for d in index.defs.get(name, []):
            if d.file.endswith(".h"):
                return "%s:%d" % (d.file, d.line)
    return "%s:%d" % (source, line)


def list_type_clashes(link):
    """type-clashes.tsv, one row a type and place."""
    path = link.out / "type-clashes.tsv"
    if not link.microsoft:
        path.unlink(missing_ok=True)
        link.tell("types", "type check: not made (a Linux name carries no type; the port's compiler's link has it)")
        return
    used = globals_used(link)
    clashes = [(name, global_clash(uses), uses) for name, uses in sorted(used.items()) if global_clash(uses)]
    clashes += function_clashes(link)
    rows = []
    for name, what, uses in clashes:
        places = collections.OrderedDict()
        for use in uses:
            places.setdefault((use.type, use.what, use.site), set()).add(use.source)
        rows += [(name, what, *place, ", ".join(sorted(sources)[:4]) + (" (+%d)" % (len(sources) - 4) if len(sources) > 4 else ""))
                 for place, sources in places.items()]
    link.list(path.name, ("symbol", "kind", "type", "defines", "site", "objects"), rows)
    kinds = collections.Counter(what for _, what, _ in clashes)
    link.tell("types", "type check: %d globals named in the objects; %d globals and functions the objects disagree on (%s)" % (
        len(used), len(clashes), ", ".join("%s %d" % kv for kv in kinds.items()) or "none"))
