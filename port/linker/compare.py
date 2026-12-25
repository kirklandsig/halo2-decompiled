"""--compare TAG: what became of an earlier link's files and missing names (compare.txt)."""

import csv
import json

from .code_lists import compare_loops
from .common import ROOT, from_root
from .undefined import GROUPS, NAMED_BY_PORT


def earlier_link(folder):
    """(the files it built, {missing name: (group, whether the game's objects ask for it)})"""
    with open(folder / "undefined.tsv") as f:
        rows = [row for row in csv.reader(f, delimiter="\t")][1:]
    files = json.loads((folder / "results.json").read_text())["files"]
    return set(r["file"] for r in files if r["status"] == "built"), dict((r[2], (r[0], r[7] != NAMED_BY_PORT)) for r in rows)


def compare(link, loops):
    """Holds this link to the one --compare names; loops: loops.tsv's rows, or None."""
    if not link.args.compare:
        return
    folder = ROOT / "build" / "port" / link.args.compare
    try:
        old_files, old = earlier_link(folder)
    except (OSError, ValueError, LookupError) as e:
        link.tell("compare", "compare: no earlier link in %s (%s)" % (from_root(folder), e))
        return
    files = set(r["file"] for r in link.built)
    now = dict((r.mangled, (r.group, r.named_by != NAMED_BY_PORT)) for r in link.rows)
    more, fewer = sorted(files - old_files), sorted(old_files - files)
    lines = ["compare with %s: objects %d -> %d (%d now build, %d no longer build); undefined %d -> %d" % (
        link.args.compare, len(old_files), len(files), len(more), len(fewer), len(old), len(now))]
    for group in GROUPS:
        a, b = (set(n for n, (g, _) in names.items() if g == group) for names in (old, now))
        if a or b:
            lines.append("  %-22s %5d -> %5d (%d new, %d gone)" % (group, len(a), len(b), len(b - a), len(a - b)))
    a, b = (set(n for n, (_, game) in names.items() if game) for names in (old, now))
    lines.append("  %-22s %5d -> %5d (%d new: %s; %d gone: %s)" % (
        "named by game objects", len(a), len(b), len(b - a), ", ".join(sorted(b - a)[:12]) or "-", len(a - b),
        ", ".join(sorted(a - b)[:12]) or "-"))
    said, details = compare_loops(folder / "loops.tsv", loops) if loops is not None else (None, [])
    link.tell("compare", *lines, "  %s%s" % (said, " (%s)" % "; ".join(d.split("\t")[2] for d in details[:6]) if details else "")
              if said else "")
    names = [(title, ["%s\t%s\t%s" % ((now.get(n) or old[n])[0], link.plain.get(n, n), n) for n in sorted(which)])
             for title, which in (("new undefined names", set(now) - set(old)), ("undefined names now resolved", set(old) - set(now)))]
    with open(link.out / "compare.txt", "w") as f:
        f.write("\n".join(lines) + "\n")
        for title, rows in [(said, details)] * bool(said) + [("files that now build", more), ("files that no longer build", fewer)] + names:
            f.write("\n# %s\n" % title + "".join(row + "\n" for row in rows))
