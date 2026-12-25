"""The game objects a port object takes the place of (port/link/member_tables.cpp)."""

import collections

from .agreement import ObjectBodies
from .common import ROOT
from .objects import (
    STRONG_TYPES, UNDEF_TYPES, data_at, data_symbols, image_reader, image_word_reader, is_elf, text_symbols
)


REPLACES_PREFIX = "port_link_replaces_"


# The game's source builds a few objects' tables of virtual functions by hand, of functions with Microsoft's standard call.
# A link with Linux names makes the PC's own member call, which passes the object otherwise, so it cannot call through them.
# port/link/member_tables.cpp gives each such object a twin of the same name whose entries take the PC's call and pass it on,
# and marks the name; the game file's definition is made weak in the link's copy of its object, and every reference reaches
# the twin.

def port_replacements(tables, built, port_built):
    """The names a port object marks as its own (a constant named REPLACES_PREFIX + name beside its definition of name): (rows,
    weaken). rows are [name, the port file, its size there, the game file whose definition steps aside, its size there,
    status]; weaken is {game object: names to make weak in its copy}."""
    port_objs = dict((r["object"], r["file"]) for r in port_built)
    game_objs = dict((r["object"], r["file"]) for r in built)
    marks = []
    for obj in sorted(port_objs):
        syms = tables.get(obj, ())
        own = dict((n, s) for n, t, s in syms if t in STRONG_TYPES)
        for n, t, s in syms:
            if n.startswith(REPLACES_PREFIX) and t not in UNDEF_TYPES:
                marks.append((n[len(REPLACES_PREFIX):], obj, own))
    rows, weaken = [], collections.defaultdict(set)
    if not marks:
        return rows, weaken
    wanted = set(m[0] for m in marks)
    game_defs = collections.defaultdict(list)
    for g in sorted(game_objs):
        for n, t, s in tables.get(g, ()):
            if n in wanted and t in STRONG_TYPES:
                game_defs[n].append((g, s))
    for name, obj, own in sorted(marks):
        if name not in own:
            rows.append([name, port_objs[obj], "", "", "", "not replaced: the port file marks the name but "
                         "does not define it"])
            continue
        if not game_defs.get(name):
            rows.append([name, port_objs[obj], str(own[name]), "", "", "no built game file defines it: the "
                         "port's definition is the only one"])
            continue
        for g, s in game_defs[name]:
            weaken[g].add(name)
            rows.append([name, port_objs[obj], str(own[name]), game_objs[g], str(s),
                         "replaced" if s == own[name] else "replaced (the sizes differ)"])
    return rows, weaken


def replaced_in_image(image, rows, tables, port_built, unlink):
    """What the program holds for each replaced name, written into the row's last two columns; returns how many of them are the
    port's. A function's code is held to the port object's, without the addresses the linker fills in; of an object, which is
    a pointer to a table, the name its first word points at is one the port's object defines."""
    port_of = dict((r["file"], r["object"]) for r in port_built)
    dsyms = data_symbols(image)
    addr_of = {}
    for a, size, name in dsyms:
        addr_of.setdefault(unlink.get(name, name), a)
    word, read, functions, objects = image_word_reader(image), image_reader(image), None, {}
    kept = 0
    for r in rows:
        if not r[5].startswith("replaced"):
            r += ["", ""]
            continue
        key = port_of.get(r[1], "")
        if key and key not in objects:
            path = ROOT / key
            objects[key] = ObjectBodies(path.read_bytes(), key) if path.exists() and is_elf(path) else None
        code = objects[key].code(r[0]) if objects.get(key) else None
        if code is not None:
            if functions is None:
                functions = dict((unlink.get(name, name), at) for at, name in reversed(text_symbols(image)))
            at = functions.get(r[0])
            held = read(at, len(code[0])) if at is not None else None
            if held is None:
                r += ["", "not checked: the image does not hold its bytes"]
                continue
            bare = [bytearray(b) for b in (held, code[0])]
            for b in bare:
                for place in code[1]:
                    b[place:place + 4] = bytes(4)
            if bare[0] == bare[1]:
                kept += 1
            r += ["code at 0x%08x" % at, "the port's (%s)" % r[1] if bare[0] == bare[1] else "NOT the port's"]
            continue
        a = addr_of.get(r[0])
        v = word(a) if a is not None else None
        if v is None:
            r += ["", "not checked: the image does not hold its bytes"]
            continue
        tname, off = data_at(dsyms, v)
        own = set(n for n, t, s in tables.get(port_of.get(r[1], ""), ()) if t not in UNDEF_TYPES)
        where = "%s%s" % (tname, "+%d" % off if off else "") if tname else "0x%08x" % v
        if tname in own:
            kept += 1
            r += [where, "the port's (%s)" % r[1]]
        else:
            r += [where, "NOT the port's"]
    return kept


def mark_replaced(link):
    """Finds the names a port object takes the place of, and has their other definitions made weak."""
    link.replaced, weaken = port_replacements(link.tables, link.built, link.port_built)
    link.renames.weak.update(weaken)


def list_replaced(link, image):
    """replaced.tsv: what the program holds for each replaced name; none in a link that replaces nothing."""
    path, rows, link.record["replaced"] = link.out / "replaced.tsv", link.replaced, []
    if not rows:
        path.unlink(missing_ok=True)
        return
    kept = replaced_in_image(image, rows, link.tables, link.port_built, link.unlink) if image is not None else 0
    link.list("replaced.tsv", (
        "name", "replaced by (the port file that defines it)", "its size there", "the game file whose definition steps aside",
        "its size there", "status", "the image's copy points at (a function: where its code is)", "the image keeps"),
        (r + [""] * (8 - len(r)) for r in rows))
    done = [r for r in rows if r[5].startswith("replaced")]
    other = ["%s (%s)" % (r[0], r[5]) for r in rows if r not in done]
    link.tell("replaced", "replaced game objects and functions: %d (%s), each game file's own definition made weak in the link's "
              "copy of its object; the image (%s) keeps the port's for %d of %d%s (replaced.tsv)" % (
                  len(done), ", ".join("%s by %s" % (r[0], r[1]) for r in done) or "none",
                  image.name if image is not None else "none", kept, len(done),
                  "; %d marked but not replaced: %s" % (len(other), "; ".join(other)) if other else ""))
    link.record["replaced"] = [r[0] for r in done]
