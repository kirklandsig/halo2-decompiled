"""Compare the game files that build and missing names with an earlier link selected by --compare TAG.
Compare waits and endless loops when both lists are available. Write the results to compare.txt."""

import csv
import json

from .code_lists import compare_loops
from .common import ROOT, from_root
from .undefined import GROUPS, NAMED_BY_PORT


# Column positions in undefined.tsv, including reports with extra trailing columns.
UNDEFINED_GROUP, UNDEFINED_MANGLED, UNDEFINED_NAMED_BY = 0, 2, 7


def earlier_link(folder):
    """(the files it built, {missing name: (group, whether the game's objects ask for it)})"""
    with open(folder / "undefined.tsv") as f:
        rows = list(csv.reader(f, delimiter="\t"))[1:]
    files = json.loads((folder / "results.json").read_text())["files"]
    return set(r["file"] for r in files if r["status"] == "built"), dict(
        (row[UNDEFINED_MANGLED], (row[UNDEFINED_GROUP], row[UNDEFINED_NAMED_BY] != NAMED_BY_PORT)) for row in rows)


def compare(link, loops):
    """Compare built files, undefined names and loops with the link named by --compare.
    loops contains the raw rows from list_loops, or None. Write the details to compare.txt."""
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
        before, after = (set(n for n, (g, _) in names.items() if g == group) for names in (old, now))
        if before or after:
            lines.append("  %-22s %5d -> %5d (%d new, %d gone)" % (
                group, len(before), len(after), len(after - before), len(before - after)))

    before, after = (set(n for n, (_, game) in names.items() if game) for names in (old, now))
    lines.append("  %-22s %5d -> %5d (%d new: %s; %d gone: %s)" % (
        "named by game objects", len(before), len(after),
        len(after - before), ", ".join(sorted(after - before)[:12]) or "-",
        len(before - after), ", ".join(sorted(before - after)[:12]) or "-"))
    said, details = compare_loops(folder / "loops.tsv", loops) if loops is not None else (None, [])
    summary = "  " + said if said else ""
    if said and details:
        summary += " (%s)" % "; ".join(row.split("\t")[2] for row in details[:6])
    link.tell("compare", *lines, summary)
    names = [(title, ["%s\t%s\t%s" % ((now.get(n) or old[n])[0], link.plain.get(n, n), n) for n in sorted(which)])
             for title, which in (("new undefined names", set(now) - set(old)),
                                  ("undefined names now resolved", set(old) - set(now)))]
    sections = [(said, details)] if said else []
    sections += [("files that now build", more), ("files that no longer build", fewer)]
    sections += names
    with open(link.out / "compare.txt", "w") as f:
        f.write("\n".join(lines) + "\n")
        for title, rows in sections:
            f.write("\n# %s\n" % title + "".join(row + "\n" for row in rows))
