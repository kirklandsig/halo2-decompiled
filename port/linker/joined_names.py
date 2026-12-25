"""Globals that lie inside another object's record, joined to it (port/link/inside.py has the rules)."""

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
import past

from .common import APART_FLAG, APART_STATUS, ROOT, find_tool, from_root, plural, run, say
from .missing_globals import data_offsets
from .names import demangle_all
from .objects import data_symbols
from .reuse import WRITTEN, made_of, source_files

INSIDE_COLUMNS = ("verdict", "name", "mangled", "bytes", "record", "at", "record's bytes", "why", "defined in",
                  "record defined in", "in the known list")

FIELDS_KEPT_FILE = "places.json"             # in inside_fields' folder: its answers, for --reuse


def inside_fields(files, compile_cmd, outdir, jobs, reuse=False):
    """Where the records begin that the game's source names without an address but defines names with one as fields of
    ("#define g_48574c (g_frame_storage.fog_mode.value)"): ({the record's name in the objects: its retail address}, a line for
    each name defined at another place than its address says, the files that define such names, those of them the compiler
    could not read). Each file is asked with a small one that includes it, in outdir; a header that does not stand by itself
    is read through the first source file that names it. reuse: the last answers are taken while what they came from is the
    same."""
    kept = outdir / FIELDS_KEPT_FILE
    asks = [list(compile_cmd), hashlib.sha256(Path(inside.__file__).read_bytes()).hexdigest(), list(files),
            [made_of(f) for f in files]]
    if reuse:
        try:
            told = json.loads(kept.read_text())
            if told["asks"] == asks and None not in asks[3]:
                bases, faults = inside.bases_of([tuple(p) for p in told["places"]])
                return bases, faults, told["asked"], told["unread"]
        except (OSError, ValueError, KeyError, TypeError):
            pass                                 # none yet, or not whole: they are asked again
    if outdir.exists():
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True)
    texts = dict((f, (ROOT / f).read_text(errors="replace")) for f in files)
    asked = [f for f in files if inside.field_names(texts[f])]

    def ask(f):
        names, refused, through = inside.field_names(texts[f]), [], f
        made = outdir / (re.sub(r"\W", "_", f) + ".cpp")
        obj = made.with_suffix(".o")
        while True:
            made.write_text(inside.field_text(str(ROOT / through), names, refused))
            p = run(list(compile_cmd) + ["-c", "-o", from_root(obj), from_root(made)])
            if p.returncode == 0:
                break
            more = [n for n in inside.field_errors(p.stderr) if refused.count(n) < 2]
            if not more:
                here = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"(?:[^"\n]*/)?%s"' % re.escape(Path(f).name), re.M)
                through = next((s for s in files if s.endswith(".cpp") and here.search(texts[s])), None) \
                    if through == f and f.endswith(".h") else None
                if through is None:
                    return f, None
                refused = []                    # (refused for what the header lacked)
            refused += more
        try:
            got = inside.field_places(inside.Elf(obj.read_bytes()), names)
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
    kept.write_text(json.dumps({"asks": asks, "places": places, "asked": asked, "unread": unread}))
    WRITTEN[str(kept)] = set(f for one in files for f, digest in source_files(one) or ())
    bases, faults = inside.bases_of(places)
    return bases, faults, asked, unread


def inside_plan(tables, index, whole, known=True, bases=None):
    """The names that lie inside another object: (port/link/inside.py's rows, the known list's rows no pair answers any more).
    whole: every game file is in the link, so a listed pair it lacks is gone from the source; known: whether the known list is
    asked, or another as read_known gives it; bases: inside_fields' addresses."""
    objs = {}

    def load(key):
        if key not in objs:
            try:
                objs[key] = inside.Elf((ROOT / key).read_bytes())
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
    return [r for r in rows if r.verdict == "cannot be joined"]


def write_inside(path, rows, obj_src):
    """inside.tsv: the joined names first, the constants last."""
    order = ("cannot be joined", "joined", "apart", "constant")
    with open(path, "w") as f:
        f.write("\t".join(INSIDE_COLUMNS) + "\n")
        for r in sorted(rows, key=lambda r: (order.index(r.verdict), r.record, r.at)):
            f.write("\t".join((r.verdict, r.ident, r.name, str(r.size), r.record, "0x%x" % r.at, str(r.record_size),
                               r.why, ", ".join(obj_src.get(h, h) for h in r.homes) or "no file of this link",
                               obj_src.get(r.record_home, r.record_home or ""), r.state)) + "\n")


def inside_lines(rows, gone):
    """The summary's lines: the names joined, by record; the objects that are no record; the constants; then a line for each
    pair the known list lacks or the rule would now decide otherwise, and each that cannot be joined."""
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
    """(the lines for the places the objects name outside their variables, those places): port/link/past.py over the link's
    objects as they were compiled, and past.tsv when it finds one."""
    files = dict((str(ROOT / r["object"]), r["file"]) for r in built)
    # the port's C files are always optimised (their folders' commands)
    places, total, unread = past.outside(files, jobs, [o for o, f in files.items() if f.endswith(".c")])
    if path.exists():
        path.unlink()
    lines = ["places past a variable's end: %s of the %d places the objects name in a variable%s" % (
        "%d (past.tsv)" % len(places) if places else "none", total,
        "; %d objects not read" % len(unread) if unread else "")]
    if places:
        dem = demangle_all(set(p.name for p in places))
        with open(path, "w") as f:
            f.write("variable\tmangled\tbytes\tplace\tfile\tsection\n")
            for p in places:
                f.write("%s\t%s\t%d\t%d\t%s\t%s\n" % (dem.get(p.name, p.name), p.name, p.size, p.at,
                                                     files[str(p.object)], p.section))
        for p in places[:12]:
            lines.append("  PAST A VARIABLE: %s names %s (%d bytes) at %+d (%s)" % (
                files[str(p.object)], dem.get(p.name, p.name), p.size, p.at, p.section))
    return lines, places


def inside_join(rows, keys, paths, outdir, spell, load=None):
    """The joined rows' objects written anew in outdir: paths with the new ones in their places. keys: the objects' names in
    rows, beside paths."""
    if outdir.exists():
        shutil.rmtree(outdir)
    if not inside.to_join(rows):
        return list(paths)
    outdir.mkdir(parents=True)

    def write(key, path, data):
        new = outdir / Path(path).name
        new.write_bytes(data)
        return new
    new = inside.join(rows, dict(zip(keys, paths)), lambda p: Path(p).read_bytes(), write, load or inside.Elf, spell)
    return [new.get(k, p) for k, p in zip(keys, paths)]


def list_past(link):
    """past.tsv: the places the objects name outside their variables. An optimised build names such places for a loop's sake,
    so it is not asked."""
    path = link.out / "past.tsv"
    path.unlink(missing_ok=True)
    if link.args.game_opt:
        return
    lines, link.past = past_places(link.everything, path, link.args.jobs)
    link.tell("past", *lines)
    say(*lines)


def join_names(link):
    """Makes a place in its record of each global whose retail address lies inside another object that the game uses as one
    record: one file writes the record, another reads a part of it under a name of its own."""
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
    """Each joined name at its place in its record in the program; then the summary's lines, and the last one where a name is
    not."""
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
    link.record.update(joined=[[r.ident, r.record, r.at] for r in joined], joined_new=[r.ident for r in link.joined if r.state],
                       apart_fails=join_refused(link))
    if join_refused(link):
        count = len(inside_failing(link.joined)) + len(link.not_joined)
        link.tell("apart", "failed: %d name%s inside a record not joined to it (the lines above; inside.tsv); link.py exits with "
                  "%d (%s lets a link go on)" % (count, plural(count), APART_STATUS, APART_FLAG))
