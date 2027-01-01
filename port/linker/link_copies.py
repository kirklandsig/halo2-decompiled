"""Copies of the objects for the Linux link, with '@' replaced where possible and a few definitions and calls changed.
port/link.py calls read_objects, then name_for_the_linkers, then copy_objects. The steps between them fill in Renames.
assembled makes an object from assembly text that the link writes itself."""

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
    """Symbol changes planned before copying the objects, in addition to replacing '@' in Microsoft names.

    data maps Microsoft data names to Linux names in every object (linux_names.py).

    Three maps give {object: {name: new name}}.
    calls    Redirect the game's C library calls to the port's definitions (runtime_calls.py).
    counted  Redirect the sound work call to its counter. Reports keep the original name.
    own      Give each file's private copy of a function a distinct name (own_copies.py).

    Two maps give {object: names}.
    weak     Weaken game definitions that the port replaces (replacements.py).
    local    Hide private copies and superseded Microsoft definitions from other objects
             (own_copies.py and linux_names.py)."""

    def __init__(self):
        self.data = {}
        self.calls, self.counted = collections.defaultdict(dict), collections.defaultdict(dict)
        self.weak, self.local, self.own = collections.defaultdict(set), {}, collections.defaultdict(dict)

    def renames_by_object(self):
        """{object: {name: new name}} of calls, counted and own together."""
        kinds = self.calls, self.counted, self.own
        return dict((obj, dict(pair for kind in kinds for pair in kind.get(obj, {}).items()))
                    for obj in set().union(*kinds))


LINK_NAME_CHARS = ".~#"


def link_name_map(tables):
    """Return the forward and reverse maps for names containing '@', which linkers read as a version mark.
    Replace '@' with the first character in LINK_NAME_CHARS absent from all names. Return two empty maps
    if none is available."""
    names = set(n for syms in tables.values() for n, t, s in syms)
    ch = next((c for c in LINK_NAME_CHARS if not any(c in n for n in names)), None)
    if ch is None:
        return {}, {}
    fwd = dict((n, n.replace("@", ch)) for n in names if "@" in n)
    return fwd, dict((v, k) for k, v in fwd.items())


class Copy(collections.namedtuple("Copy", "source path record renames weak local made_by")):
    """Plan for copying one object with objcopy. A path of None means the linker can use the source object.
    renames holds the symbol map as text. weak and local list the definitions to change.
    With --reuse, the record file must match made_by for an existing copy to be kept."""

    def kept(self):
        """Whether the copy exists and its record matches the source path, time and symbol changes."""
        try:
            return self.path.exists() and self.record.read_text() == self.made_by
        except OSError:
            return False

    def make(self, tool):
        """Make the copy with objcopy. Return True if the command succeeds and the copy exists.
        Only then write the record for reuse."""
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
    """Return (paths, summary) in input order, using copies in outdir where symbols change.
    keys pairs each object in objs with its symbol table. mapping applies to all objects.
    own_maps[key] overrides it for one object. weaken[key] and aside[key] list definitions
    to make weak and local respectively.

    With reuse, keep matching copies and delete other files in outdir. Otherwise clear outdir.
    If objcopy fails, use the original object."""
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
    """Return the summary line on what rename_objects did.
    A name of own_maps that is also in aside is a file's private copy, so it does not count as a called name."""
    count = lambda sets: sum(len(names) for names in sets.values())
    calls = len(set(name for key, names in own_maps.items() for name in names if name not in aside.get(key, ())))
    return "%d names with '@' renamed%s%s%s in %d objects (link-objects/)%s%s" % (
        len(mapping), ", %d definitions a port object replaces made weak" % count(weaken) if count(weaken) else "",
        ", %d definitions made their file's own" % count(aside) if count(aside) else "",
        ", %d called names renamed in the game's objects (the C runtime's, runtime-calls.tsv, and the sound work's, "
        "to count it)" % calls if calls else "", copied,
        ", %d of them kept from an earlier build (--reuse)" % kept if kept else "",
        "; %d objects objcopy could not copy, linked as they are" % failed if failed else "")


def delete_others(outdir, copies):
    """Deletes every file in outdir except these copies, {number: file name}, and their .cmd and .map files."""
    ours = set(copies.values()) | set("%05d.%s" % (k, end) for k in copies for end in ("cmd", "map"))
    for file in outdir.iterdir():
        if file.is_file() and file.name not in ours:
            file.unlink()


def read_objects(link):
    """Read every object's symbols. Stop if two port files both define the same name strongly."""
    link.paths = [ROOT / key for key in link.keys()]
    link.tables = dict(zip(link.keys(), symbols_of(link.paths, link.args.jobs)))
    clash = one_name_in_two([(r["file"], link.tables[r["object"]]) for r in link.port_built])
    if clash:
        sys.exit("port/link.py: stopped before the link: %s" % clash)


def name_for_the_linkers(link):
    """Build the linker's name map and its inverse for reports.
    Keep Linux data names in reports too, so remove their Microsoft names from the inverse map."""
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


# The report uses "V" for every definition made weak here, including functions.
REPORT_WEAK_DEFINITION = "V"


def copy_objects(link):
    """Make the object copies and update the symbol tables used for reports.
    Reports keep the original names for private copies, counted calls and names containing '@' except renamed data."""
    renames, tables, keys, before = link.renames, link.tables, link.keys(), link.paths
    own_maps = renames.renames_by_object()
    if not (link.link_names or renames.weak or own_maps or renames.local):
        return
    link.paths, note = rename_objects(before, keys, tables, link.link_names, link.out / "link-objects", link.args.jobs,
                                      renames.weak, own_maps, renames.local, link.args.reuse)
    say("link names: %s" % note)
    copied = set(key for key, old, new in zip(keys, before, link.paths) if old != new)

    def update_symbols(key, transform_symbol):
        tables[key] = [transform_symbol(name, kind, size) for name, kind, size in tables[key]]

    for key in copied & set(renames.local):
        aside = renames.local[key]
        update_symbols(key, lambda n, t, s: (n, OWN_TYPES.get(t, t.lower())
                                             if n in aside and t in STRONG_TYPES | WEAK_TYPES else t, s))

    # If copying failed, the game definition stays strong. Withdraw the replacement from the report.
    for key in [key for key in renames.weak if key not in copied]:
        del renames.weak[key]
        for row in link.replaced:
            if row[3] == link.file_of(key) and row[5].startswith("replaced"):
                row[5] = "not replaced: objcopy could not copy the game file's object"
    for key, names in renames.weak.items():
        update_symbols(key, lambda n, t, s: (n, REPORT_WEAK_DEFINITION if n in names and t in STRONG_TYPES else t, s))
    for key in tables if renames.data else ():
        update_symbols(key, lambda n, t, s: (renames.data.get(n, n), t, s))
    for key, calls in renames.calls.items():
        update_symbols(key, lambda n, t, s: (calls.get(n, n), t, s))
