"""Keep a game file's private copy of a function when another game file defines it for everyone.

A header can declare a shared function that one file also defines with `static`. The console compiler
keeps that copy private. clang can expose it as a weak definition. Linux linkers then discard it in
favor of the strong definition, and the Windows linker rejects the pair.

Make the weak copy local so calls from its own file reach it. Other files use the strong definition."""

from pathlib import Path

import inside

from .common import plural
from .names import bare_name, demangle_all
from .windows_objects import windows_coff_name


def keep_own_copies(link):
    """Find weak game functions that also have a strong game definition.
    Schedule each weak copy for localization and give it a distinct name so the linker keeps it.
    Record the original name for reports."""
    full = dict((name, r["object"]) for r in link.built for name, kind, _ in link.tables[r["object"]] if kind == "T")
    found = [(r["object"], name) for r in link.built for name, kind, _ in link.tables[r["object"]]
             if kind == "W" and name in full]
    for obj, name in found:
        own = "%s.%s" % (link.link_names.get(name, name), Path(obj).stem)
        link.renames.own[obj][name] = own
        link.renames.local[obj] = set(link.renames.local.get(obj, ())) | {name}
        link.unlink[own] = name
    if found:
        plain = demangle_all(sorted(set(name for _, name in found)))
        link.tell("own copies", "a file's own copy of another file's function: %d, kept to its file as the console's compiler "
                  "keeps it: %s" % (len(found), "; ".join("%s (%s; every other file has %s's)" % (
                      bare_name(plain.get(name, name)), link.file_of(obj), link.file_of(full[name])) for obj, name in found)))


def keep_windows_copies(program, games, keys, paths, folder):
    """Make private functions local in both the Windows objects and the whole.Program used to follow calls.
    games contains the game object keys. keys and paths share the same order.
    Write changed objects to folder and return (paths, summary). The summary is empty if nothing changes."""
    objects, changed = dict(zip(keys, paths)), {}
    for name in sorted(program.weak):
        if not any(key in games for key, _ in program.strong.get(name, ())):
            continue
        for key in [key for key, _ in program.weak[name] if key in games]:
            obj = changed.get(key) or inside.Coff(Path(objects[key]).read_bytes())
            if obj.is_function(windows_coff_name(name)):
                obj.make_own(windows_coff_name(name))
                program.make_own(key, name)
                changed[key] = obj
    if not changed:
        return paths, ""
    folder.mkdir(parents=True, exist_ok=True)
    for key, obj in changed.items():
        objects[key] = folder / Path(objects[key]).name
        objects[key].write_bytes(obj.bytes())
    return [objects[key] for key in keys], "a file's own copy of another file's function kept to its file in %d object%s, as in " \
        "the Linux program" % (len(changed), plural(len(changed)))
