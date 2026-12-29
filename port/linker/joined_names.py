"""Join globals to the records that contain them in the console game, using port/link/inside.py.
Start with join_names. check_joined verifies the offsets in the linked image.
For references outside a variable's bounds, start with list_past, which uses port/link/past.py."""

import collections
import concurrent.futures
import glob
import hashlib
import json
import re
import shutil
import struct
from pathlib import Path

import inside
import object_files
import past

from .common import APART_FLAG, APART_STATUS, ROOT, find_tool, from_root, plural, run, say, write_table
from .missing_globals import data_offsets
from .names import demangle_all
from .objects import data_symbols
from .reuse import WRITTEN, made_of, source_files

INSIDE_COLUMNS = ("verdict", "name", "mangled", "bytes", "record", "at", "record's bytes", "why", "defined in",
                  "record defined in", "in the known list")

FIELDS_KEPT_FILE = "places.json"             # in inside_fields' folder: its answers, for --reuse


def inside_fields(files, compile_cmd, outdir, jobs, reuse=False):
    """Infer a record's console address from its fields. For example, if g_48574c names a field of
    g_frame_storage, subtract the field's offset from 0x48574c to find the record's base.
    Return (base addresses by record symbol, conflicting address reports, files examined, unread files).
    Clear outdir before compiling small units to find the offsets. Retry a header through the first .cpp file that includes it.
    With reuse, keep previous results while the inputs match. New results are saved in FIELDS_KEPT_FILE.
    reuse.WRITTEN notes the files they come from, so that changed_meanwhile deletes them if one changes during the link."""
    kept = outdir / FIELDS_KEPT_FILE
    scanner = hashlib.sha256(Path(inside.__file__).read_bytes()).hexdigest()
    files = list(files)
    fingerprints = [made_of(file) for file in files]
    cache_inputs = [list(compile_cmd), scanner, files, fingerprints]
    if reuse:
        try:
            saved = json.loads(kept.read_text())
            if saved["asks"] == cache_inputs and None not in fingerprints:
                bases, faults = inside.bases_of([tuple(p) for p in saved["places"]])
                return bases, faults, saved["asked"], saved["unread"]
        except (OSError, ValueError, KeyError, TypeError):
            pass                                 # none yet, or not whole: they are asked again
    if outdir.exists():
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True)
    texts = dict((f, (ROOT / f).read_text(errors="replace")) for f in files)
    fields = {}
    for file, text in texts.items():
        names = inside.field_names(text)
        if names:
            fields[file] = names
    # Keep the input order and any repeated paths in the report and reuse record.
    asked = [file for file in files if file in fields]

    def ask(f):
        names, refused, through = fields[f], [], f
        made = outdir / (re.sub(r"\W", "_", f) + ".cpp")
        obj = made.with_suffix(".o")
        while True:
            made.write_text(inside.field_text(str(ROOT / through), names, refused))
            p = run(list(compile_cmd) + ["-c", "-o", from_root(obj), from_root(made)])
            if p.returncode == 0:
                break
            # field_text first tries &name, then name itself for a pointer, then omits the field.
            more = [n for n in inside.field_errors(p.stderr) if refused.count(n) < 2]
            if not more:
                here = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"(?:[^"\n]*/)?%s"' % re.escape(Path(f).name), re.M)
                through = next((s for s in files if s.endswith(".cpp") and here.search(texts[s])), None) \
                    if through == f and f.endswith(".h") else None
                if through is None:
                    return f, None
                refused = []                    # Retry all fields with the including file's declarations available.
            refused += more
        try:
            got = inside.field_places(object_files.Elf(obj.read_bytes()), names)
        except (OSError, ValueError, IndexError, struct.error):
            return f, None
        return f, [(f,) + place for place in got]
    places, unread = [], []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as pool:
        for f, got in pool.map(ask, asked):
            if got is None:
                unread.append(f)
            else:
                places += got
    kept.write_text(json.dumps({"asks": cache_inputs, "places": places, "asked": asked, "unread": unread}))
    WRITTEN[str(kept)] = set(f for one in files for f, digest in source_files(one) or ())
    bases, faults = inside.bases_of(places)
    return bases, faults, asked, unread


def inside_plan(tables, index, whole, known=True, bases=None):
    """Returns a verdict for each pair of a global and an object it starts inside, and a list of absent known pairs.
    Reports absent pairs only when whole is true, meaning the link requested every game file.
    known selects the usual list (True), no list (False) or a supplied dict. bases comes from inside_fields."""
    objs = {}

    def load(key):
        if key not in objs:
            try:
                objs[key] = object_files.Elf((ROOT / key).read_bytes())
            except (OSError, ValueError, IndexError, struct.error):
                objs[key] = None
        return objs[key]

    def aligned(key, name):
        """What in an object's code needs a table's alignment, in words."""
        try:
            q = run([find_tool("objdump") or "objdump", "-dr", "--no-show-raw-insn", key])
            wrong = q.stderr.strip()[-120:] if q.returncode else ""
        except OSError as e:
            wrong = str(e)
        return "its file's code cannot be read (objdump: %s) and may need its alignment (16)" % wrong if wrong else \
            inside.aligned_use(q.stdout, name)
    path = ROOT / inside.KNOWN_FILE
    listed = known if isinstance(known, dict) else inside.read_known(path.read_text()) if known and path.exists() \
        else None
    rows = inside.plan(tables, load, lambda keys, names: data_offsets([ROOT / k for k in keys], names),
                       lambda ident: any("[" in d[2] for d in index.var_decls.get(ident, ())), listed, bases, aligned)
    return rows, inside.gone(rows, listed) if listed and whole else []


def inside_failing(rows):
    """The rows that have to be joined and cannot be."""
    return [r for r in rows if r.verdict == inside.CANNOT]


def write_inside(path, rows, obj_src):
    """Write inside.tsv with failed joins first, followed by joined names, separate names and constants."""
    order = (inside.CANNOT, inside.JOINED, inside.APART, inside.CONSTANT)
    ordered = sorted(rows, key=lambda r: (order.index(r.verdict), r.record, r.at))
    write_table(path, INSIDE_COLUMNS, (
        (r.verdict, r.ident, r.name, r.size, r.record, "0x%x" % r.at, r.record_size, r.why,
         ", ".join(obj_src.get(h, h) for h in r.homes) or "no file of this link",
         obj_src.get(r.record_home, r.record_home or ""), r.state) for r in ordered))


def inside_lines(rows, gone):
    """The summary's lines: the names joined, by record; the objects left apart; the constants; then a line for each
    new pair, disagreements with the known list grouped by record and verdict, and each pair that cannot be joined."""
    joined = collections.OrderedDict()
    for r in inside.to_join(rows):
        joined.setdefault(r.record, []).append("%s +0x%x" % (r.ident, r.at))
    apart = collections.Counter(r.record for r in rows if r.verdict == inside.APART)
    constants = [r for r in rows if r.verdict == inside.CONSTANT]
    differ = [r for r in constants if "DIFFER" in r.why]
    new = [r for r in rows if r.state == "new"]
    lines = ["names inside another object (inside.tsv): %d joined to %d records (%s); left apart: %d names in %d "
             "objects that are declared too long or are no one record (%s); %d constants, %s; held to %s: %d new, %d "
             "gone%s" % (
                 sum(len(v) for v in joined.values()), len(joined),
                 "; ".join("%s: %s" % (k, ", ".join(v)) for k, v in joined.items()) or "none",
                 sum(apart.values()), len(apart),
                 ", ".join("%s %d" % kv for kv in sorted(apart.items())) or "none", len(constants),
                 "the start values the same wherever both hold one" if not differ else
                 "START VALUES THAT DIFFER: %s" % ", ".join("%s in %s" % (r.ident, r.record) for r in differ[:8]),
                 inside.KNOWN_FILE, len(new), len(gone),
                 " (%s: delete the row)" % ", ".join("%s in %s" % (n, r) if n != "*" else r for r, n in gone)
                 if gone else "")]
    lines += ["  new: %s at %s+0x%x: %s (%s)" % (r.ident, r.record, r.at, r.verdict, r.why) for r in new]
    said = collections.OrderedDict()
    for r in rows:
        if r.state.startswith("listed"):
            said.setdefault((r.record, r.state), []).append("%s +0x%x" % (r.ident, r.at))
    lines += ["  %s: %s: %s" % (record, state, ", ".join(names[:4]) + (
        " and %d more" % (len(names) - 4) if len(names) > 4 else "")) for (record, state), names in said.items()]
    lines += ["  CANNOT BE JOINED: %s at %s+0x%x: %s" % (r.ident, r.record, r.at, r.why) for r in inside_failing(rows)]
    return lines


def past_places(built, path, jobs):
    """Check the original compiled objects for references outside their variables with port/link/past.py.
    Write past.tsv if any are found. Return (summary lines, out-of-bounds references)."""
    path.unlink(missing_ok=True)
    files = dict((str(ROOT / r["object"]), r["file"]) for r in built)
    # Treat C objects as optimised. past.outside checks their initial values and skips references in their code.
    places, total, unread = past.outside(files, jobs, [o for o, f in files.items() if f.endswith(".c")])
    lines = ["places past a variable's end: %s of the %d places the objects name in a variable%s" % (
        "%d (past.tsv)" % len(places) if places else "none", total,
        "; %d objects not read" % len(unread) if unread else "")]
    if places:
        dem = demangle_all(set(p.name for p in places))
        write_table(path, ("variable", "mangled", "bytes", "place", "file", "section"), (
            (dem.get(p.name, p.name), p.name, p.size, p.at, files[str(p.object)], p.section) for p in places))
        for p in places[:12]:
            lines.append("  PAST A VARIABLE: %s names %s (%d bytes) at %+d (%s)" % (
                files[str(p.object)], dem.get(p.name, p.name), p.size, p.at, p.section))
    return lines, places


def inside_join(rows, keys, paths, outdir, spell, load=None):
    """Join globals to their records in copies of the object files and return the updated paths in input order.
    Delete outdir even if nothing needs joining. Each key identifies its path in the join plan.
    spell maps a symbol to its name in the copy. load reads an object's bytes. It is inside.Elf by default and
    inside.Coff for Windows. Raise ValueError if a planned join cannot be applied."""
    if outdir.exists():
        shutil.rmtree(outdir)
    if not inside.to_join(rows):
        return list(paths)
    outdir.mkdir(parents=True)

    def write(key, path, data):
        new = outdir / Path(path).name
        new.write_bytes(data)
        return new
    new = inside.join(rows, dict(zip(keys, paths)), lambda p: Path(p).read_bytes(), write, load or object_files.Elf, spell)
    return [new.get(k, p) for k, p in zip(keys, paths)]


def list_past(link):
    """Report references outside variables in past.tsv and remove any previous report.
    Skip the check when the game is compiled with optimization. The compiler can use
    addresses outside a variable to control a loop."""
    path = link.out / "past.tsv"
    if link.args.game_opt:
        path.unlink(missing_ok=True)
        return
    lines, link.past = past_places(link.everything, path, link.args.jobs)
    link.tell("past", *lines)
    say(*lines)


def join_names(link):
    """Make a global share storage with the field it names in a larger record.
    This lets one file write the record and another read the same bytes through the global."""
    path = link.out / "inside.tsv"
    if link.args.no_join:
        path.unlink(missing_ok=True)
        link.tell("joined", "names inside another object: each left with memory of its own (--no-join)")
        return
    files = sorted(from_root(h) for h in glob.glob(str(ROOT / "include" / "**" / "*.h"), recursive=True)) + \
        sorted(r["file"] for r in link.built if r["file"].startswith("src/"))
    bases, elsewhere, asked, unread = inside_fields(files, list(link.compile_cmd) + ["-O0"], link.out / "fields", link.args.jobs,
                                                    link.args.reuse)
    link.joined, link.gone = inside_plan(link.tables, link.index, link.whole_game, True, bases)
    say("records named without an address: %d have one by the names defined as their fields (%d files read%s); %d names defined "
        "elsewhere than their address says" % (
            len(bases), len(asked) - len(unread), ", %d the compiler refuses: %s" % (
                len(unread), ", ".join(unread[:3]) + (", ..." if len(unread) > 3 else "")) if unread else "", len(elsewhere)),
        *("  DEFINED ELSEWHERE: " + line for line in elsewhere))
    try:
        link.paths = inside_join(link.joined, link.keys(), link.paths, link.out / "inside",
                                 lambda name: link.link_names.get(name, name))
        inside.joined_tables(link.joined, link.tables)
    except ValueError as e:
        link.not_joined.append("not joined: %s" % e)
    write_inside(path, link.joined, link.source_of)
    say(*inside_lines(link.joined, link.gone))


def join_refused(link):
    """Whether a name that has to be joined is not, and nothing lets the link go on."""
    return bool(inside_failing(link.joined) or link.not_joined) and not link.args.allow_apart


def check_joined(link, image):
    """Check each joined symbol's offset in the linked image. Summarise the joins and record any failures."""
    if link.args.no_join:
        return
    link.tell("joined", *inside_lines(link.joined, link.gone))
    joined = inside.to_join(link.joined)
    if image is not None and joined and not link.not_joined:
        off = inside.misplaced(link.joined, dict((link.unlink.get(n, n), at) for at, _, n in data_symbols(image)))
        link.tell("joined", "  in %s: %d of %d joined names at their place in the record" % (
            image.name, len(joined) - len(off), len(joined)))
        link.not_joined.extend("%s is not at %s+0x%x in %s (%s)" % (name, record, at, image.name, where)
                               for name, record, at, where in off)
    link.tell("joined", *("  WRONG: " + words for words in link.not_joined))
    link.record.update(joined=[[r.ident, r.record, r.at] for r in joined],
                       joined_to_review=[r.ident for r in link.joined if r.state], apart_fails=join_refused(link))
    if join_refused(link):
        count = len(inside_failing(link.joined)) + len(link.not_joined)
        link.tell("apart", "failed: %d name%s inside a record not joined to it (the lines above; inside.tsv); link.py exits with "
                  "%d (%s lets a link go on)" % (count, plural(count), APART_STATUS, APART_FLAG))
