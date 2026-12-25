"""A game file's own copy of a function that another game file defines for every file.

A header may declare a function for every file, and one file still write a copy of it with `static` before it. The console's
compiler kept such a copy to its file. clang lets the other files see it, as it does with every inline function, and then Linux's
linkers drop the copy for the full definition, while Windows' linker stops at the two. So in the objects' copies that the
linkers take, it is its file's own again: that file's calls come to it, and every other file's to the full definition."""

from pathlib import Path

import inside

from .common import plural
from .names import bare_name, demangle_all
from .windows_objects import windows_coff_name


def keep_own_copies(link):
    """Finds the copies among the Linux objects, and has the linkers' copies of those objects changed. Each gets a name of its
    own besides: a linker keeps one of all the inline functions of a name."""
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
    """The same for a Windows program: (paths, with a changed object in folder for each that has such a copy; the summary's
    words, "" without one). program: the whole.Program of the objects, which is changed alike; games: the keys of the game's."""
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
