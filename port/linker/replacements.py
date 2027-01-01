"""Find the functions and globals the port replaces and check which definitions the linked program keeps.

Start with mark_replaced before the link and list_replaced afterwards."""

import collections

from .agreement import ObjectBodies
from .common import ROOT
from .objects import (
    STRONG_TYPES, UNDEF_TYPES, data_at, data_symbols, image_reader, image_word_reader, is_elf, source_by_object, text_symbols
)


REPLACES_PREFIX = "port_link_replaces_"
REPLACED_STATUS = "replaced"
UNCHECKED_BYTES = ("", "not checked: the image does not hold its bytes")

# Read a row before or after the image check adds the last two columns.
# The list itself stays mutable so copy_objects can withdraw a replacement.
Replacement = collections.namedtuple("Replacement", "name port_file port_size game_file game_size status location verdict",
                                     defaults=("", ""))


# A port file can take the place of a global or function that a game file defines. It defines the same name and marks
# it with PORT_LINK_REPLACES. If the copy succeeds, the game definition becomes weak in that copy
# so the linker can resolve references to the port's definition.
# port/link/member_tables.cpp needs this for two allocators of the game. Each points to a hand-built table of virtual
# functions that expects Microsoft's calling convention, but a Linux member call passes the object on the stack. The
# file defines both pointers again, with tables that forward the calls correctly.

def port_replacements(tables, built, port_built):
    """Finds the definitions the port marks as replacements and the game definitions to make weak.
    Returns (rows, weaken). Each row gives the name, port file and size, game file and size, and replacement status.
    weaken maps each game object file to the names to make weak in its copy."""
    port_objs = source_by_object(port_built)
    game_objs = source_by_object(built)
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
            status = REPLACED_STATUS + ("" if s == own[name] else " (the sizes differ)")
            rows.append([name, port_objs[obj], str(own[name]), game_objs[g], str(s), status])
    return rows, weaken


def matches_code(held, body, linker_places):
    """Compare the image and object bytes after clearing the four-byte words the linker fills in."""
    image_code, object_code = bytearray(held), bytearray(body)
    for place in linker_places:
        image_code[place:place + 4] = object_code[place:place + 4] = bytes(4)
    return image_code == object_code


def replaced_in_image(image, rows, tables, port_built, unlink):
    """Checks which replacements the linked program keeps and returns the count.
    Adds location and verdict columns to each row, leaving both blank for names not marked as replaced.
    When the port's object supplies a function body of known size, compare its bytes with the program's
    and ignore the words the linker fills in. Otherwise treat the first word as a table pointer and
    check whether it points into a symbol defined by the port's object file.
    unlink maps a name the linker was given to the original name, where the two differ."""
    port_of = dict((r["file"], r["object"]) for r in port_built)
    dsyms = data_symbols(image)
    addr_of = {}
    for address, size, name in dsyms:
        addr_of.setdefault(unlink.get(name, name), address)
    read = image_reader(image)
    word = image_word_reader(read)
    functions, objects = None, {}
    kept = 0
    for row in rows:
        replacement = Replacement(*row)
        if not replacement.status.startswith(REPLACED_STATUS):
            row += ["", ""]
            continue
        key = port_of.get(replacement.port_file, "")
        if key and key not in objects:
            path = ROOT / key
            objects[key] = ObjectBodies(path.read_bytes(), key) if path.exists() and is_elf(path) else None
        code = objects[key].code(replacement.name) if objects.get(key) else None
        if code is not None:
            body, linker_places = code
            if functions is None:
                functions = dict((unlink.get(name, name), at) for at, name in reversed(text_symbols(image)))
            at = functions.get(replacement.name)
            held = read(at, len(body)) if at is not None else None
            if held is None:
                row += UNCHECKED_BYTES
                continue
            where = "code at 0x%08x" % at
            matches = matches_code(held, body, linker_places)
        else:
            address = addr_of.get(replacement.name)
            first_word = word(address) if address is not None else None
            if first_word is None:
                row += UNCHECKED_BYTES
                continue
            target, off = data_at(dsyms, first_word)
            where = "%s%s" % (target, "+%d" % off if off else "") if target else "0x%08x" % first_word
            matches = any(name == target and kind not in UNDEF_TYPES for name, kind, _ in tables.get(key, ()))
        kept += matches
        row += [where, "the port's (%s)" % replacement.port_file if matches else "NOT the port's"]
    return kept


def mark_replaced(link):
    """Schedule strong game definitions for weakening where the port supplies a marked replacement."""
    link.replaced, weaken = port_replacements(link.tables, link.built, link.port_built)
    link.renames.weak.update(weaken)


def list_replaced(link, image):
    """Write replaced.tsv for all marked names, including failed replacements. Remove the file if none are marked."""
    path, rows, link.record["replaced"] = link.out / "replaced.tsv", link.replaced, []
    if not rows:
        path.unlink(missing_ok=True)
        return
    kept = replaced_in_image(image, rows, link.tables, link.port_built, link.unlink) if image is not None else 0
    rows = [Replacement(*row) for row in rows]
    link.write_list("replaced.tsv", (
        "name", "replaced by (the port file that defines it)", "its size there", "the game file whose definition steps aside",
        "its size there", "status", "the image's copy points at (a function: where its code is)", "the image keeps"), rows)
    done, other = [], []
    for row in rows:
        if row.status.startswith(REPLACED_STATUS):
            done.append(row)
        else:
            other.append("%s (%s)" % (row.name, row.status))
    link.tell("replaced", "replaced game objects and functions: %d (%s), each game file's own definition made weak in the link's "
              "copy of its object; the image (%s) keeps the port's for %d of %d%s (replaced.tsv)" % (
                  len(done), ", ".join("%s by %s" % (r.name, r.port_file) for r in done) or "none",
                  image.name if image is not None else "none", kept, len(done),
                  "; %d marked but not replaced: %s" % (len(other), "; ".join(other)) if other else ""))
    link.record["replaced"] = [r.name for r in done]
