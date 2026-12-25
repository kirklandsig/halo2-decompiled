"""Copies of the objects as the linkers take them: names without '@', and a few definitions and calls changed."""

import collections
import json
import shutil
import sys
from pathlib import Path

from .common import ROOT, find_tool, from_root, run, say
from .compiler_errors import first_error
from .compiles import kept_or_built
from .objects import OWN_TYPES, STRONG_TYPES, WEAK_TYPES, symbols_of
from .port_files import one_name_in_two


class Renames:
    """What the copies change beside the '@' of Microsoft's names, which both linkers read as a version mark (GNU ld would make
    one symbol of every class's f). The steps before the copy fill it in:

    data    {Microsoft name: the Linux name the game asks for}, everywhere (linux_names.py)
    calls   {object: {name: another definition's}}: the game's C library calls (runtime_calls.py)
    counted {object: {name: the counting entry's}}: the game's sound work call; the lists keep the game's own name
    weak    {object: names}: a game file's definitions that a port object takes the place of (replacements.py)
    local   {object: names}: definitions only their own file sees: a file's own copy of another file's function
            (own_copies.py), and Microsoft-named ones that step aside for the Linux name's (linux_names.py)
    own     {object: {name: another}}: the names of those copies, each another than the function's"""

    def __init__(self):
        self.data = {}
        self.calls, self.counted = collections.defaultdict(dict), collections.defaultdict(dict)
        self.weak, self.local, self.own = collections.defaultdict(set), {}, collections.defaultdict(dict)

    def of_one_object(self):
        """{object: {name: new name}} of calls, counted and own together."""
        kinds = self.calls, self.counted, self.own
        return dict((obj, dict(pair for kind in kinds for pair in kind.get(obj, {}).items())) for obj in set().union(*kinds))


LINK_NAME_CHARS = ".~#"


def link_name_map(tables):
    """({name: link name}, {link name: name}) for every name with '@' in the objects' symbol tables: '@' replaced by the first
    of LINK_NAME_CHARS that no name uses ({} when every one is used)."""
    names = set(n for syms in tables.values() for n, t, s in syms)
    ch = next((c for c in LINK_NAME_CHARS if not any(c in n for n in names)), None)
    if ch is None:
        return {}, {}
    fwd = dict((n, n.replace("@", ch)) for n in names if "@" in n)
    return fwd, dict((v, k) for k, v in fwd.items())


class Copy(collections.namedtuple("Copy", "source path record renames weak local made_by")):
    """The copy of one object that the linkers take: the object; the copy's path, None where nothing in it changes; its record,
    a file whose text (made_by) tells --reuse what the copy was made of; the renames for objcopy; and the names made weak and
    those made local."""

    def kept(self):
        """Whether an earlier link's copy is of the same object with the same names."""
        try:
            return self.path.exists() and self.record.read_text() == self.made_by
        except OSError:
            return False

    def make(self, tool):
        """Has objcopy make it; returns whether it is there."""
        self.record.unlink(missing_ok=True)
        self.path.unlink(missing_ok=True)
        words = ["--weaken-symbol=" + name for name in self.weak] + ["--localize-symbol=" + name for name in self.local]
        if self.renames:
            renames = self.record.with_suffix(".map")
            renames.write_text(self.renames)
            words.insert(0, "--redefine-syms=" + from_root(renames))
        p = run([tool] + words + [from_root(self.source), from_root(self.path)])
        if p.returncode or not self.path.exists():
            return False
        self.record.write_text(self.made_by)
        return True


def plan_copy(number, source, change, weak, local, outdir):
    """The Copy of an object whose names change as {name: new name} says. GNU's objcopy renames before it weakens and LLVM's
    after, so such a name is given in both forms, and the one that is not found is ignored."""
    both = lambda chosen: sorted(set(form for name in chosen for form in (name, change.get(name, name))))
    weak, local = both(weak), both(local)
    renames = "".join("%s %s\n" % (name, change[name]) for name in sorted(change))
    changes = change or weak or local
    made_by = json.dumps([str(source), Path(source).stat().st_mtime_ns, renames, weak, local]) if changes else ""
    return Copy(source, outdir / ("%05d_%s" % (number, Path(source).name)) if changes else None, outdir / ("%05d.cmd" % number),
                renames, weak, local, made_by)


def rename_objects(objs, keys, tables, mapping, outdir, jobs, weaken=None, own_maps=None, aside=None, reuse=False):
    """Copies of the objects (objs, each with its key in tables) in outdir, with their symbols renamed by mapping and, in one
    object only, by own_maps ({key: {name: new name}}); the definitions weaken names made weak and those aside names made
    local ({key: names}): ([paths], note). An object that objcopy cannot copy is linked as it is. reuse: a copy an earlier link
    made of the same object with the same names is kept."""
    tool = find_tool("objcopy") or "objcopy"
    weaken, own_maps, aside, kept = weaken or {}, own_maps or {}, aside or {}, []
    if outdir.exists() and not reuse:
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True, exist_ok=True)

    def plan(number, source, key):
        names = set(name for name, _, _ in tables.get(key, ()))
        change = dict((name, mapping[name]) for name in names if name in mapping)
        change.update((name, new) for name, new in own_maps.get(key, {}).items() if name in names)
        return plan_copy(number, source, change, weaken.get(key, ()), aside.get(key, ()), outdir)

    def keep(copy):
        if copy.path is None:
            return copy.source
        if reuse and copy.kept():
            kept.append(copy)
            return copy.path
        return None

    plans = [plan(number, source, key) for number, (source, key) in enumerate(zip(objs, keys))]
    paths = list(kept_or_built(plans, keep, lambda copy: copy.path if copy.make(tool) else copy.source, jobs))
    copied = dict((number, copy.path.name) for number, (copy, path) in enumerate(zip(plans, paths)) if path == copy.path)
    if reuse:
        delete_others(outdir, copied)
    failed = sum(1 for copy in plans if copy.path is not None) - len(copied)
    return paths, copies_note(mapping, weaken, own_maps, aside, len(copied), len(kept), failed)


def copies_note(mapping, weaken, own_maps, aside, copied, kept, failed):
    """What rename_objects did, in a line."""
    count = lambda sets: sum(len(names) for names in sets.values())
    calls = len(set(name for key, names in own_maps.items() for name in names if name not in aside.get(key, ())))
    return "%d names with '@' renamed%s%s%s in %d objects (link-objects/)%s%s" % (
        len(mapping), ", %d definitions a port object replaces made weak" % count(weaken) if count(weaken) else "",
        ", %d definitions made their file's own" % count(aside) if count(aside) else "",
        ", %d C runtime names renamed in the game's objects (runtime-calls.tsv)" % calls if calls else "", copied,
        ", %d of them kept from an earlier build (--reuse)" % kept if kept else "",
        "; %d objects objcopy could not copy, linked as they are" % failed if failed else "")


def delete_others(outdir, copies):
    """Deletes what an earlier link of other objects left beside these copies, {number: file name}, and their records."""
    ours = set(copies.values()) | set("%05d.%s" % (k, end) for k in copies for end in ("cmd", "map"))
    for file in outdir.iterdir():
        if file.is_file() and file.name not in ours:
            file.unlink()


def read_objects(link):
    """Reads every object's symbols. Two port files that define one name stop the link: the linker would keep the first."""
    link.paths = [ROOT / key for key in link.keys()]
    link.tables = dict(zip(link.keys(), symbols_of(link.paths, link.args.jobs)))
    clash = one_name_in_two([(r["file"], link.tables[r["object"]]) for r in link.port_built])
    if clash:
        sys.exit("port/link.py: stopped before the link: %s" % clash)


def name_for_the_linkers(link):
    """The names as the copies will have them. A datum the port defines under its Microsoft name takes the Linux name the game
    asks for."""
    link.link_names, link.unlink = link_name_map(link.tables)
    for microsoft, linux in link.renames.data.items():
        link.unlink.pop(link.link_names.get(microsoft, microsoft), None)
        link.link_names[microsoft] = linux


def assemble_command(link, source):
    return (["gcc", "-m32"] if link.args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + \
        ["-c", "-o", from_root(source.with_suffix(".o")), from_root(source)]


def assembled(link, source, text):
    """The object of an assembly text the link made, or None with the assembler's first error said."""
    source.parent.mkdir(parents=True, exist_ok=True)
    source.write_text(text)
    path = source.with_suffix(".o")
    path.unlink(missing_ok=True)
    p = run(assemble_command(link, source))
    if p.returncode == 0 and path.exists():
        return path
    say("%s does not assemble: %s" % (from_root(source), first_error(p.stderr)[2]))
    return None


def copy_objects(link):
    """Makes the copies the linkers take, and writes the changes into the tables the lists are made from."""
    renames, tables, keys, before = link.renames, link.tables, link.keys(), link.paths
    own_maps = renames.of_one_object()
    if not (link.link_names or renames.weak or own_maps or renames.local):
        return
    link.paths, note = rename_objects(before, keys, tables, link.link_names, link.out / "link-objects", link.args.jobs,
                                      renames.weak, own_maps, renames.local, link.args.reuse)
    say("link names: %s" % note)
    copied = set(key for key, old, new in zip(keys, before, link.paths) if old != new)

    def change(key, how):
        tables[key] = [how(name, kind, size) for name, kind, size in tables[key]]

    for key in copied & set(renames.local):
        aside = renames.local[key]
        change(key, lambda n, t, s: (n, OWN_TYPES.get(t, t.lower()) if n in aside and t in STRONG_TYPES | WEAK_TYPES else t, s))
    for key in [key for key in renames.weak if key not in copied]:
        del renames.weak[key]           # such an object keeps its definition, the first the linker meets
        for row in link.replaced:
            if row[3] == link.file_of(key) and row[5].startswith("replaced"):
                row[5] = "not replaced: objcopy could not copy the game file's object"
    for key, names in renames.weak.items():
        change(key, lambda n, t, s: (n, "V" if n in names and t in STRONG_TYPES else t, s))
    for key in tables if renames.data else ():
        change(key, lambda n, t, s: (renames.data.get(n, n), t, s))
    for key, calls in renames.calls.items():
        change(key, lambda n, t, s: (calls.get(n, n), t, s))
