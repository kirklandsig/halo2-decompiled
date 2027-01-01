"""Report duplicate definitions, names the port supplies to the game, and definitions that shadow host libraries.
Check whether globals retain their alignment in the linked program."""

import collections

import inside

from .common import ROOT
from .names import demangle_all, name_parts
from .objects import alignment_check


def defined_at(link, name, obj):
    """The place of an object's definition of a name, by the source's text."""
    source, index = link.file_of(obj), link.index
    qualified = name_parts(link.plain.get(name, name), name)[0]
    defs = index.defs.get(qualified, [])
    d = next((d for d in defs if d.file == source), None) or next(
        (d for d in defs if d.file.endswith(".h")), None)
    if not d:
        return source
    detail = d.type_or_qualified_name
    return "%s:%d%s" % (d.file, d.line, " (%s)" % detail if detail else "")


Double = collections.namedtuple("Double", "name kind definitions same_size")
STRONG, SIZES, OVERRIDDEN = "strong", "weak data, sizes differ", "weak data a strong definition overrides"


def definition_sizes(definitions):
    """Collect distinct sizes, including None when a definition has no known size."""
    return {size for _, size in definitions}


def find_duplicates(link):
    """Return Double rows for multiple strong definitions and for data with conflicting sizes.
    Distinguish weak definitions that disagree with each other from those overridden by a strong definition
    of a different size. In the latter case the strong definition comes first in the row.
    Treat weak names whose readable form ends in ")" as functions unless nm identifies a data object."""
    symbols, plain, found = link.symbols, link.plain, []
    for name, definitions in symbols.strong.items():
        if len(definitions) > 1:
            found.append(Double(name, STRONG, definitions, len(definition_sizes(definitions)) == 1))
    for name, definitions in symbols.weak.items():
        if name not in symbols.weak_data and plain.get(name, name).endswith(")"):
            continue
        strong = symbols.strong.get(name, [])
        if not strong and len(definition_sizes(definitions)) > 1:
            found.append(Double(name, SIZES, definitions, False))
        elif len(strong) == 1 and name not in symbols.code and any(size != strong[0][1] for _, size in definitions):
            found.append(Double(name, OVERRIDDEN, strong + definitions, False))
    return sorted(found, key=lambda d: (d.kind != STRONG, -len(d.definitions), plain.get(d.name, d.name)))


def list_duplicates(link):
    """duplicates.tsv, with what the program keeps of each."""
    found, sizes = find_duplicates(link), link.image_sizes

    def keeps(d):
        if d.name not in sizes:
            return ""
        words, (obj, size) = "%d bytes" % sizes[d.name], d.definitions[0]
        if d.kind == OVERRIDDEN:
            words += ": the strong definition (%s)" % link.file_of(obj) if sizes[d.name] == size else ": NOT the strong definition"
        return words

    link.write_list("duplicates.tsv", ("symbol", "mangled", "kind", "definitions", "sizes agree", "sizes",
                                       "defined at", "image keeps"), (
        (link.plain.get(d.name, d.name), d.name, d.kind, len(d.definitions), "yes" if d.same_size else "no",
         ", ".join(str(s) for s in sorted(definition_sizes(d.definitions), key=lambda size: (size is None, size))),
         "; ".join(sorted(set(defined_at(link, d.name, obj) for obj, _ in d.definitions))), keeps(d)) for d in found))
    strong, over = [d for d in found if d.kind == STRONG], [d for d in found if d.kind == OVERRIDDEN]
    link.tell("duplicates", "duplicate definitions: %d strong (%d with sizes that differ), %d weak data with sizes that differ, "
              "%d weak data a strong definition of another size overrides%s" % (
                  len(strong), sum(1 for d in strong if not d.same_size), sum(1 for d in found if d.kind == SIZES), len(over),
                  " (the image keeps the strong one: %d of %d; duplicates.tsv)" % (
                      sum(1 for d in over if sizes.get(d.name) == d.definitions[0][1]), len(over)) if over else ""))


def list_port_definitions(link):
    """Write port-resolved.tsv and shadows.tsv.
    port-resolved.tsv lists the names the game needs that only the port defines. shadows.tsv lists the strong
    definitions whose name the host runtime defines too. An exported definition can take precedence even for
    calls from the library itself."""
    symbols, port = link.symbols, link.port_objects
    resolved = sorted(name for name, objects in symbols.asked_by.items()
                      if name in symbols.defined_in and symbols.defined_in[name] <= port and objects - port)
    link.write_list("port-resolved.tsv", ("symbol", "mangled", "defined by", "game objects"), (
        (link.plain.get(n, n), n, ", ".join(sorted(link.file_of(o) for o in symbols.defined_in[n])),
         len(symbols.asked_by[n] - port)) for n in resolved))
    shadows = sorted(name for name in symbols.strong if name in link.host.runtime)
    game = set(n for n in shadows if symbols.defined_in[n] - port)
    link.write_list("shadows.tsv", ("symbol", "mangled", "host library", "defined by", "kind"), (
        (link.plain.get(n, n), n, link.host.runtime[n], ", ".join(sorted(link.file_of(o) for o in symbols.defined_in[n])[:4]),
         "game" if n in game else "port") for n in shadows))
    link.tell("shadows", "definitions that take a host runtime name: %d by game objects, %d by the port's own code (shadows.tsv)" %
              (len(game), len(shadows) - len(game)))
    link.record.update(port_resolved=len(resolved), shadows=shadows)


def check_alignment(link, image):
    """Write alignment.tsv for globals that require at least 16-byte alignment or lose their alignment.
    Omit alignment failures for joined names because their records determine their addresses."""
    if image is None:
        return
    rows, checked, objects = alignment_check(image, [(ROOT / r["object"], r["file"]) for r in link.everything], link.unlink)
    joined = {r.name for r in link.joined if r.verdict == inside.JOINED}
    rows = [r for r in rows if r[5] or r[0] not in joined]
    plain = demangle_all(sorted(set(r[0] for r in rows)))
    link.write_list("alignment.tsv", ("symbol", "mangled", "defined in", "section", "alignment in its object", "image address",
                                      "address mod 16", "kept"), (
        (plain.get(name, name), name, source, section, align, "not in the image" if at is None else "0x%08x" % at,
         "" if at is None else at % 16, "yes" if kept else "NO")
        for name, source, section, align, at, kept in sorted(rows, key=lambda r: (r[5], r[1], r[0]))))
    broken = [plain.get(r[0], r[0]) for r in rows if not r[5]]
    link.tell("alignment", "data alignment (%s): %d globals of %d objects checked; %d at 16 bytes or more; %d not at their "
              "object's alignment%s (alignment.tsv)" % (
                  image.name, checked, objects, sum(1 for r in rows if r[3] >= 16), len(broken),
                  ": " + ", ".join(broken[:5]) if broken else ""))
