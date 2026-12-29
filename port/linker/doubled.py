"""Choose between game and port definitions and report reachable missing names for Linux and Windows.
Start with choose_definitions. It uses port/link/whole.py to choose definitions for the Linux link.
find_lacking checks which missing names prevent that build.
list_doubled_and_missing reports the results for both systems."""

import re
import shutil
import sys
from pathlib import Path

import object_files
import whole

from .commands import compiler_version
from .common import MISSING_FLAG, MISSING_STATUS, ROOT, plural
from .names import bare_name, demangle_all
from .objects import STRONG_TYPES, WEAK_TYPES
from .run_threads import THREAD_ENTRY
from .runtime_calls import defined_names

PLAIN_NAME_RE = re.compile(r"\?(\w+)@@")          # a Microsoft name that is in no class, up to its type


def whole_known(root=None):
    """Read doubled_known.tsv and missing_known.tsv, in that order. Each gives {name: (what the row says, why)}.
    A file that cannot be read gives an empty map. A row that is not well formed ends link.py with a message."""
    root = Path(root) if root is not None else ROOT
    got = []
    for path, sides in ((whole.DOUBLED_FILE, whole.SIDES), (whole.MISSING_FILE, (whole.REACHED, whole.NOT_REACHED))):
        try:
            got.append(whole.read_known((root / path).read_text(encoding="utf-8"), sides))
        except OSError:
            got.append({})
        except ValueError as e:
            sys.exit("port/link.py: %s: %s" % (path, e))
    return got


def known_as_spelled(known, names):
    """Return matching rows of doubled_known.tsv keyed by the other compiler's symbol names.
    The list uses the port compiler's names. The compilers spell virtual function tables and
    global types differently. Compare their demangled bare names after removing a leading
    'const ' and a trailing "::`vftable'"."""
    def plain(text):
        return re.sub(r"^const |::`vftable'$", "", bare_name(text))
    said = dict((plain(d), known[n]) for n, d in demangle_all(set(known)).items() if n in known)
    return dict((n, said[plain(d)]) for n, d in demangle_all(set(names)).items() if n in names and plain(d) in said)


def doubled_names(tables, built, port_built, leave=()):
    """Map each name defined by both sides to (game object, port object, port definition is weak).
    Prefer a strong definition on each side. Skip names in leave and GCC's __x86.get_pc_thunk helpers."""
    ours, got = {}, {}
    for r in port_built:
        for n, t, s in tables.get(r["object"], ()):
            if n.startswith("__x86.get_pc_thunk."):
                continue
            if t in STRONG_TYPES or t in WEAK_TYPES and n not in ours:
                ours[n] = r["object"], t in WEAK_TYPES
    for r in built:
        for n, t, s in tables.get(r["object"], ()):
            if n in ours and n not in leave and (t in STRONG_TYPES or t in WEAK_TYPES):
                if t in STRONG_TYPES or n not in got:
                    got[n] = (r["object"],) + ours[n]
    return got


def set_doubles_aside(rows, doubles, keys, paths, outdir, load, spell):
    """Return paths with copies of the objects whose discarded definitions become references to the chosen ones.
    Clear outdir before writing the copies there. The linker itself resolves weak placeholders."""
    if outdir.exists():
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True)

    def write(key, path, data):
        new = outdir / Path(path).name
        new.write_bytes(data)
        return new
    new = whole.set_aside([r for r in rows if not doubles[r.name][2]], dict(zip(keys, paths)),
                          lambda p: Path(p).read_bytes(), write, load, spell)
    return [new.get(k, p) for k, p in zip(keys, paths)]


def table_size(tables, key, name):
    """The bytes an object gives a name, or None."""
    return next((s for n, t, s in tables.get(key, ()) if n == name), None)


def write_doubled(path, rows, known, dem, file_of, image_sizes, sizes, windows):
    """Write doubled.tsv and return descriptions of any mismatches with the chosen definitions.
    Compare Linux symbol sizes in image_sizes with the chosen object sizes in sizes[name] (game, port).
    For Windows, check the source files in windows[name] against the chosen side. windows may be None."""
    wrong = []
    with open(path, "w") as f:
        f.write("name\tmangled\tkept\tthe game's file\tits size there\tthe port's file\tits size there\twhy\t"
                "size in the Linux program\tthe Windows programs have it from\tport/link/doubled_known.tsv\n")
        for r in rows:
            game, port = sizes[r.name]
            linux_size = image_sizes.get(r.name)
            chosen_size = game if r.kept == whole.GAME else port
            if linux_size is not None and chosen_size is not None and linux_size != chosen_size:
                wrong.append("the Linux program holds %s with %d bytes, and the %s's has %d" % (
                    bare_name(dem.get(r.name, r.name)), linux_size, r.kept, chosen_size))
            # Compare only the side, game or port. A name joined to a record comes from the record's file, which can be
            # another of the game's files.
            there = sorted(windows.get(r.name, ())) if windows is not None else []
            astray = [x for x in there if x.startswith("port/") != (r.kept == "port")]
            if astray:
                wrong.append("a Windows program has %s from %s, and the rule says the %s's" % (
                    bare_name(dem.get(r.name, r.name)), ", ".join(astray), r.kept))
            f.write("\t".join((dem.get(r.name, r.name), r.name, r.kept, file_of(r.game), str(game or ""), file_of(r.port),
                               str(port or ""), r.why, str(linux_size or ""), ", ".join(there),
                               "%s: %s" % known[r.name] if r.name in known else "no row yet")) + "\n")
    return wrong


def write_missing(path, programs, dem, file_of):
    """missing.tsv: every function and variable a program lacks. programs: [(which one, [whole.Lack])]."""
    with open(path, "w") as f:
        f.write("program\tname\tmangled\tthe program comes to it\tasked for by\tthrough (the nearest first)\taccepted\t"
                "why (port/link/missing_known.tsv)\n")
        for what, lacks in programs:
            for l in sorted(lacks, key=lambda l: (not l.reached, l.name)):
                f.write("\t".join((what, dem.get(l.name, l.name), l.name, "yes" if l.reached else "no",
                                   file_of(l.asked_by) if l.asked_by else "",
                                   " <- ".join(bare_name(dem.get(n, n)) for n in l.way),
                                   "" if not l.reached else "yes" if l.known else "NO", l.why)) + "\n")


def lack_said(lack, dem, file_of):
    """One missing name the program can come to, and how, in words."""
    way = [bare_name(dem.get(n, n)) for n in lack.way]
    return "%s (%s%s)" % (bare_name(dem.get(lack.name, lack.name)),
                          "from %s" % way[0] if way else "asked for by %s" % file_of(lack.asked_by),
                          ", by %s" % way[1] if len(way) > 1 else "")


def find_unfilled(link):
    """Find weak placeholders in port C files that may still be in use.
    For each unqualified identifier, compare the placeholder's mangled name with that of the last
    strong game definition found. Report a difference even if an earlier definition matches.
    If both definitions survive the link, the port still uses its placeholder.
    Return (port symbol, game symbol, port source file) tuples."""
    def plain_definitions(obj, kinds):
        """Yield each unqualified identifier and its Microsoft symbol for the requested definition kinds."""
        for name, kind, _ in link.tables[obj]:
            if kind in kinds:
                match = PLAIN_NAME_RE.match(name)
                if match:
                    yield match.group(1), name

    game = {}
    for row in link.built:
        game.update(plain_definitions(row["object"], STRONG_TYPES))
    unfilled = []
    for row in link.port_built:
        if row["file"].endswith(".c"):
            for identifier, name in plain_definitions(row["object"], WEAK_TYPES):
                if identifier in game and game[identifier] != name:
                    unfilled.append((name, game[identifier], row["file"]))
    return unfilled


def say_unfilled(link, unfilled):
    """Record possible unfilled port placeholders and warn about them in the summary.
    The link continues. Check whether the program uses an empty placeholder in place of
    the game's definition."""
    plain = demangle_all(set(name for pair in unfilled for name in pair[:2]))
    link.record["unfilled"] = [list(row) for row in unfilled]
    if unfilled:
        link.tell("unfilled", "THE PORT READS AN EMPTY PLACEHOLDER: %s" % "; ".join(
            "%s names %s, and the game has %s now: write %s there" % (file, plain.get(name, name), plain.get(there, there), there)
            for name, there, file in unfilled))


def lacks_line(what, lacks, dem, file_of, most=None, why="nobody has written"):
    """Return a line that counts the missing names one program (what) can come to and names them.
    most limits how many are named. None names them all. why is the end of the phrase after the count, such as
    "nobody has written"."""
    names = [lack_said(l, dem, file_of) for l in lacks[:most]]
    return "%s can come to %d function%s or variable%s %s: %s%s" % (
        what, len(lacks), plural(len(lacks)), plural(len(lacks)), why, "; ".join(names),
        "; and %d more" % (len(lacks) - len(names)) if len(lacks) > len(names) else "")


def lacks_known_lines(what, lacks, dem):
    """The lines for missing names the reachability check accepts or finds unreachable.
    A missing name a Windows port file references can still fail the build."""
    lines = []
    never = [l for l in lacks if not l.reached]
    if never:
        lines.append("%s lacks %d function%s or variable%s that it never comes to: %s" % (
            what, len(never), plural(len(never)), plural(len(never)), "; ".join(
                "%s%s" % (bare_name(dem.get(l.name, l.name)), " (%s)" % l.why if l.why else
                          " (not in port/link/missing_known.tsv yet)") for l in never[:12])))
    taken = [l for l in lacks if l.reached and l.known]
    if taken:
        lines.append("%s can come to %d that nobody has written, known and accepted (port/link/missing_known.tsv): %s" % (
            what, len(taken), "; ".join("%s (%s)" % (bare_name(dem.get(l.name, l.name)), l.why) for l in taken)))
    return lines


def doubled_lines(rows, dem, file_of, gone):
    """The summary's lines for the names the port and the game both define, with the definition chosen for each."""
    if not rows and not gone:
        return []
    lines = ["defined by the port and by the game's source: %d (doubled.tsv); the rule for both programs is in port/link/"
             "whole.py" % len(rows)]
    for r in rows:
        lines.append("  %s: the %s's (%s), not the %s's (%s); %s%s" % (
            bare_name(dem.get(r.name, r.name)), r.kept, file_of(r.port if r.kept == "port" else r.game),
            "game" if r.kept == "port" else "port", file_of(r.game if r.kept == "port" else r.port), r.why,
            "" if not r.state else ". NEW: read both and add a row to port/link/doubled_known.tsv" if r.state == "new" else
            ". CHANGED: %s" % r.state))
    for name in gone:
        lines.append("  %s: no longer defined twice: its row in port/link/doubled_known.tsv can go" % bare_name(
            dem.get(name, name)))
    return lines


def choose_definitions(link):
    """Choose one definition for each name shared by the game and port, apart from marked replacements and GCC's thunks.
    whole.choose checks which missing names a change to the game's definition makes reachable.
    A weak definition of the port's is a placeholder, which the linker resolves by itself. For every other pair, turn
    the losing definition into a reference in both the object copy and its table."""
    keys, tables, spell = link.keys(), link.tables, link.unlink
    link.program = whole.Program(((key, Path(path).read_bytes()) for key, path in zip(keys, link.paths)),
                                 lambda name: spell.get(name, name))
    link.doubles = doubled_names(tables, link.built, link.port_built, set(r[0] for r in link.replaced))
    link.doubled_known, link.missing_known = whole_known()
    if not link.microsoft:
        link.doubled_known = known_as_spelled(link.doubled_known, link.doubles)
    defined = defined_names(tables)
    nowhere = set(n for r in link.built for n, kind, _ in tables[r["object"]]
                  if kind == "U" and n not in defined and n not in link.host.runtime and n not in link.host.helper)
    # Start at main, the thread creation wrapper and strong port definitions that share a host runtime name.
    link.starts = ["main", THREAD_ENTRY] + sorted(set(
        n for r in link.port_built for n, kind, _ in tables[r["object"]] if kind in STRONG_TYPES and n in link.host.runtime))
    link.doubled_sizes = dict((n, (table_size(tables, game, n), table_size(tables, port, n)))
                              for n, (game, port, _) in link.doubles.items())
    link.choices = whole.choose(link.program, link.starts, link.doubles, nowhere, link.doubled_known)
    link.taken = dict((r.name, r.port if r.kept == whole.PORT else r.game) for r in link.choices)
    try:
        link.paths = set_doubles_aside(link.choices, link.doubles, keys, link.paths, link.out / "aside", object_files.Elf,
                                       lambda name: link.link_names.get(name, name))
    except ValueError as e:
        sys.exit("port/link.py: stopped before the link: a definition could not be set aside: %s" % e)
    for r in link.choices:
        if not link.doubles[r.name][2]:
            loser = r.port if r.kept == whole.GAME else r.game
            tables[loser] = [(n, "U", None) if n == r.name else (n, kind, size) for n, kind, size in tables[loser]]


def unaccepted_names(lacks):
    """Return the reachable missing names that the known list does not accept.
    Keep them in the order they appear in lacks."""
    return [lack for lack in lacks if lack.reached and not lack.known]


def find_lacking(link):
    """Record missing names in link.lacks and the reachable, unaccepted ones in link.lacking.
    These prevent a build only when all game files were requested, the objects use Microsoft names
    and --allow-missing is absent."""
    spell = link.unlink
    link.lacks = whole.lacking(link.program, link.starts, (link.host_missing or set()) - link.symbols.asked_weakly,
                               link.missing_known, link.taken, lambda name: spell.get(name, name))
    link.lacking = unaccepted_names(link.lacks)
    link.must_be_whole = link.microsoft and link.whole_game
    link.lack_refused = bool(link.lacking) and link.must_be_whole and not link.args.allow_missing


def list_doubled_and_missing(link):
    """doubled.tsv and missing.tsv, for the Linux program and the Windows ones, and the summary's lines on both."""
    unfilled = find_unfilled(link) if link.microsoft else []
    say_unfilled(link, unfilled)
    known = set(link.doubled_known) if link.must_be_whole else set()
    gone = sorted(known - set(link.doubles) - set(name for row in unfilled for name in row[:2]))
    link.doubled_wrong = []
    path = link.out / "doubled.tsv"
    if link.choices or gone:
        plain = demangle_all([r.name for r in link.choices] + gone)
        link.doubled_wrong = write_doubled(path, link.choices, link.doubled_known, plain, link.file_of,
                                           link.image_sizes, link.doubled_sizes, link.windows_holds)
        link.tell("doubled", *doubled_lines(link.choices, plain, link.file_of, gone))
        link.tell("doubled", *("  WRONG: " + words for words in link.doubled_wrong))
    else:
        path.unlink(missing_ok=True)
    programs = [("Linux", link.lacks)] + link.windows_lacks
    plain = demangle_all(set(n for _, lacks in programs for l in lacks for n in (l.name,) + l.way))
    write_missing(link.out / "missing.tsv", programs, plain, link.file_of)
    link.tell("doubled", *lacks_known_lines("the program", link.lacks, plain))
    say_not_whole(link, plain)
    link.record["doubled"] = [[r.name, r.kept, r.state] for r in link.choices]


def uncompiled_words(link):
    """Return words on the game files that do not compile, with the compiler and the first error of up to three files.
    Without these files a whole game lacks their functions. The words end in "So " because say_not_whole puts the
    missing names after them. Return "" if every file compiles or the link does not have to make a whole game."""
    files = [r for r in link.results if r["status"] != "built"]
    if not files or not link.must_be_whole:
        return ""
    return "%d game file%s not compile with %s: %s%s. So " % (
        len(files), plural(len(files), " does", "s do"), compiler_version(link.args.compiler),
        "; ".join("%s: %s" % (r.get("where") or r["file"], r["error"]) for r in files[:3]),
        " and %d more (codegen-fail.txt, obj/*.log)" % (len(files) - 3) if len(files) > 3 else "")


def say_not_whole(link, plain):
    """Collect reachable missing names that the known list does not accept.
    Set link.windows_lacking and record the names for Linux and Windows in link.record["lacking"].
    For a full game build, report any such names and say whether the link refuses the build."""
    link.windows_lacking = []
    for what, lacks in link.windows_lacks:
        found = unaccepted_names(lacks)
        if found:
            link.windows_lacking.append(("the %s program" % what, found))
    programs = ([("the Linux program", link.lacking)] if link.lacking else []) + link.windows_lacking
    link.record["lacking"] = [[what, [l.name for l in lacks]] for what, lacks in programs]
    if not programs or not link.whole_game:
        return
    refused = link.must_be_whole and not link.args.allow_missing
    uncompiled = uncompiled_words(link)
    link.tell("not whole", "%s: %s%s. %s" % (
        "failed" if refused else "NOT A WHOLE GAME", uncompiled,
        "; ".join(lacks_line(what, lacks, plain, link.file_of, None if link.must_be_whole else 12,
                             "that no object has" if uncompiled else "nobody has written") for what, lacks in programs),
        "No such program is made and link.py exits with %d: %s (%s goes on with a stand-in for each)" % (
            MISSING_STATUS, "port/README.md, \"On Linux\", says which compilers build the port" if uncompiled else
            "write the function, or if the game may lack it add a row to port/link/missing_known.tsv", MISSING_FLAG)
        if refused else "It ends when it comes to a function it lacks (missing.tsv)"))
