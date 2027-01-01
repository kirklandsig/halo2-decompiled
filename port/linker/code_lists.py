"""List waits and endless loops (--loops) and accesses outside a variable's bounds (--reach).
Start with list_loops for loops.tsv and list_reach for reach.tsv.
compare_loops compares loops with an earlier build. reach_against_known compares accesses
with the list in port/link/reach_known.tsv."""

import collections
import csv
import json
import re
import sys

import inside

from .common import ROOT, from_root, run
from .names import bare_name, demangle_all, name_parts
from .objects import data_symbols


LOOPS_KEPT_FILE = "loops-kept.json"          # port/link/loops.py --kept: each object's rows by its bytes


def tool_failure(result):
    """Give the last 300 characters of the diagnostic, or the exit status for a silent tool."""
    return result.stderr.strip()[-300:] or "exit %d" % result.returncode


def loop_rows(objects, out, jobs, reuse=False):
    """Finds waits and endless loops in the objects with port/link/loops.py. Returns (rows, None) or (None, reason).
    Each row holds (kind, source, function, address, instruction count, listing).
    With reuse, unchanged objects keep their previous results if the loop reader still matches."""
    by_path = dict((obj, src) for src, obj in objects)
    (out / "loops.rsp").write_text("".join(o + "\n" for _, o in objects))
    if not reuse:
        (out / LOOPS_KEPT_FILE).unlink(missing_ok=True)
    p = run([sys.executable, "port/link/loops.py", "--jobs", str(jobs), "--kept",
             from_root(out / LOOPS_KEPT_FILE), "--list", from_root(out / "loops.rsp")])
    (out / "loops.rsp").unlink()
    if p.returncode:
        return None, tool_failure(p)
    rows = []
    for line in p.stdout.splitlines()[1:]:
        kind, obj, function, at, n, text = line.split("\t", 5)
        rows.append((kind, by_path.get(obj, obj), function, at, n, text))
    return sorted(rows), None


def reach_commands(built, compile_cmd, port_built):
    """Return (source, command) pairs for the game and port, omitting -c, -o, the object and the source.
    Game files share compile_cmd. Use the --source replacement with its recorded command.
    Skip port entries with neither a command nor a usable compile log."""
    out = [(r["file"], list(compile_cmd)) for r in built]
    for r in port_built:
        if r.get("command"):
            out.append((r.get("built_from") or r["file"], list(r["command"])))
            continue
        log = ROOT / (r["object"][:-2] + ".log")
        line = log.read_text(errors="replace").split("\n", 1)[0] if log.exists() else ""
        if " -c -o " in line and line.endswith(" " + r["file"]):
            out.append((r["file"], line.split(" -c -o ", 1)[0].split()))
    return out


NAMES_FOUND_FILE = "names-found.txt"         # reach.py --names writes it, agreement.list_signatures reads it


ReachRow = collections.namedtuple("ReachRow", "kind access file function variable size reached at calls")


def reach_rows(commands, out, jobs):
    """Finds reads and writes outside a variable's bounds with port/link/reach.py.
    Returns (rows, diagnostics) or (None, reason). Rows can be incomplete when some files fail.
    The --names file lists disagreements between files for agreement.list_signatures."""
    listed = out / "reach.cmds"
    listed.write_text("".join(json.dumps([s, c]) + "\n" for s, c in commands))
    (out / NAMES_FOUND_FILE).unlink(missing_ok=True)
    p = run([sys.executable, "port/link/reach.py", "--jobs", str(jobs), "--names",
             from_root(out / NAMES_FOUND_FILE), from_root(listed)])
    listed.unlink()
    lines = p.stdout.splitlines()
    if not lines or not lines[0].startswith("kind\t"):
        return None, tool_failure(p)
    rows = []
    for line in lines[1:]:
        kind, access, file, function, variable, size, reached, at, calls, *_ = line.split("\t")
        rows.append(ReachRow(kind, access, file, function, variable, int(size), int(reached), at, calls))
    return rows, "; ".join(p.stderr.strip().splitlines())


def game_address(name):
    """Return (plain name, address in the console's image) for a global's name in an object, or None.
    In a name with a word before the number the number may be no address. Such a name gives None unless
    config/globals.csv lists it (inside.py, address_said)."""
    m = re.match(r"\?(g_\w+)@@", name)
    said = inside.address_said(m.group(1)) if m else None
    return (m.group(1), said[1]) if said and not said[0] else None


def after_global(dsyms, name, size, reached):
    """Compare the globals in the accessed range with their offsets in the console game.
    A negative reached counts back from the start. Otherwise the range runs from size up to reached.
    Return (match, description). A match requires at least one neighbor and the original offset for each.
    dsyms contains (address, size, object symbol) tuples from the linked image."""
    here = [a for a, _, n in dsyms if n == name]
    own = game_address(name)
    if not here:
        return False, "not in the image"
    start, end = (reached, 0) if reached < 0 else (size, reached)
    same, seen = True, []
    for a, n_size, n in dsyms:
        off = a - here[0]
        if n == name or off >= end or off + max(n_size, 1) <= start:
            continue
        m = game_address(n)
        kept = bool(m and own and m[1] - own[1] == off)
        same = same and kept
        seen.append("%s at %+d%s" % (name_parts(n, n)[0] if not m else m[0], off,
                                     "" if kept else " (not its place in the game)"))
    if not seen:
        return False, "nothing of the program's"
    return same, "; ".join(seen[:6]) + ("; %d more" % (len(seen) - 6) if len(seen) > 6 else "")


def reach_demangled(rows):
    """reach_rows' rows with the functions', the globals' and the calls' names demangled."""
    mangled = re.compile(r"\?[^\s()]+")
    dem = demangle_all({name for row in rows for name in (row.function, row.variable, *mangled.findall(row.calls))})
    return [row._replace(function=dem.get(row.function, row.function), variable=dem.get(row.variable, row.variable),
                         calls=mangled.sub(lambda m: dem.get(m.group(), m.group()), row.calls)) for row in rows]


# What --reach has found before, each with why it is or is not a fault (port/link/docs/checks.md, "Variables shorter
# than their use"). reach.tsv is marked by it, and port/link/link_test.py checks the game's files alone for variables
# it lacks or ones reached farther. Either fails the test.
REACH_KNOWN_FILE = "port/link/reach_known.tsv"


def reach_key(kind, file, function, variable):
    """How the known list names a row's variable: (kind, file, function, variable); a global without its function."""
    if kind == "global":
        return (kind, file, "-", bare_name(variable))
    return (kind, file, bare_name(function), variable)


def read_known_rows(path):
    """Read tab-separated rows after the heading, ignoring comments and blank lines. Return None for an absent list."""
    path = ROOT / path
    if not path.exists():
        return None
    lines = [line for line in path.read_text().splitlines() if line.strip() and not line.startswith("#")]
    return [line.split("\t") for line in lines[1:]]


def read_reach_known(path=None):
    """REACH_KNOWN_FILE: {reach_key: (size, reached, why)}, or None when the tree has no list."""
    rows = read_known_rows(path or REACH_KNOWN_FILE)
    if rows is None:
        return None
    known = {}
    for c in rows:
        known[tuple(c[:4])] = (int(c[4]), int(c[5]), c[6] if len(c) > 6 else "")
    return known


def reach_against_known(drows, known, files=None):
    """Compare demangled rows with the known list. Return one explanation per row and a map of changes by key.
    A key can be new, farther, resized or gone. Farther takes precedence over resized.
    Only report a key as gone if its file is among those checked, when files is given."""
    words, state = [], {}
    rank = {"farther": 2, "resized": 1}
    seen = set()
    for r in drows:
        key = reach_key(r.kind, r.file, r.function, r.variable)
        seen.add(key)
        if key not in known:
            words.append("new: not in " + REACH_KNOWN_FILE)
            state[key] = "new"
            continue
        size, reached, why = known[key]
        if (r.reached >= 0 and r.reached > max(reached, size)) or (r.reached < 0 and r.reached < min(reached, 0)):
            word, what = "farther than listed (%d of %d there)" % (reached, size), "farther"
        elif r.size != size:
            word, what = "listed with size %d (%s)" % (size, why), "resized"
        else:
            word, what = "listed (%s)" % why, None
        words.append(word)
        if what and rank[what] > rank.get(state.get(key), 0):
            state[key] = what
    for key in known:
        if key not in seen and (files is None or key[1] in files):
            state[key] = "gone"
    return words, state


def reach_known_note(state, known):
    """One line on a reach list held to the known list (reach_against_known's states)."""
    by = collections.defaultdict(list)
    for key, what in sorted(state.items()):
        by[what].append(key[3] + ("" if key[2] == "-" else " in " + key[2]))
    return "held to %s (%d variables): %d new%s, %d reached farther%s, %d gone%s, %d resized" % (
        REACH_KNOWN_FILE, len(known), len(by["new"]), " (" + ", ".join(by["new"]) + ")" if by["new"] else "",
        len(by["farther"]), " (" + ", ".join(by["farther"]) + ")" if by["farther"] else "",
        len(by["gone"]), " (" + ", ".join(by["gone"]) + ")" if by["gone"] else "", len(by["resized"]))


def list_reach(link):
    """reach.tsv (--reach): the variables code reads or writes outside the bounds of, each held to the known list."""
    if link.args.compiler != "clang":
        link.tell("loops", "variables reached past their end: not looked for (it reads clang's text form)")
        return
    rows, note = reach_rows(reach_commands(link.built, link.compile_cmd, link.port_built), link.out, link.args.jobs)
    if rows is None:
        link.tell("loops", "variables reached past their end: not looked for (%s)" % note)
        return
    plain, known, image = reach_demangled(rows), read_reach_known(), link.out / "image.elf"
    files = set(r["file"] for r in link.built) | set(r.get("built_from") or r["file"] for r in link.port_built)
    words, state = reach_against_known(plain, known, files) if known is not None else ([""] * len(rows), {})
    symbols = [(at, size, link.unlink.get(name, name)) for at, size, name in data_symbols(image)] if image.exists() else []
    unconfirmed, seen, listed = 0, collections.Counter(), []
    for raw, row, word in zip(rows, plain, words):
        same, after = after_global(symbols, raw.variable, raw.size, raw.reached) if raw.kind == "global" else (True, "")
        unconfirmed += not same
        seen[(raw.kind == "global", raw.access)] += 1
        listed.append(row + (("as in the game: " if same and after else "") + after, word))
    link.write_list("reach.tsv", ReachRow._fields + ("after it in the image", "in the known list"), listed)
    link.tell("loops", "variables reached past their end through their address: locals and by-value parameters %d written, %d "
              "read; globals %d written, %d read, %d of these %d not shown to have the game's variables after them (reach.tsv; "
              "%s); %s" % (
                  seen[(False, "write")], seen[(False, "read")], seen[(True, "write")], seen[(True, "read")], unconfirmed,
                  seen[(True, "write")] + seen[(True, "read")], note, reach_known_note(state, known) if known is not None else
                  "no known list (%s) in this tree" % REACH_KNOWN_FILE))


def list_loops(link):
    """List possible waits and endless loops in the game's objects in loops.tsv.
    Run with --loops or with --game-opt unless --no-loops is set. Return the rows, or None."""
    if not link.args.loops and (not link.args.game_opt or link.args.no_loops):
        return None
    rows, why_not = loop_rows([(r["file"], r["object"]) for r in link.built], link.out, link.args.jobs, link.args.reuse)
    if rows is None:
        link.tell("loops", "loops: not listed (%s)" % why_not)
        return None
    plain, kinds = demangle_all(set(r[2] for r in rows)), collections.Counter(r[0] for r in rows)
    link.write_list("loops.tsv", ("kind", "file", "function", "mangled", "at", "instructions", "listing"), (
        (kind, source, plain.get(name, name), name, at, n, text) for kind, source, name, at, n, text in rows))
    link.tell("loops", "loops with no call that end only by another thread's write: %d; that nothing ends: %d (loops.tsv)" % (
        kinds["wait"], kinds["endless"]))
    return rows


def compare_loops(old_file, rows):
    """Compare the rows of list_loops with an earlier run's loops.tsv, old_file.
    Return one summary line and its details, by file and function. Report functions with waits but no endless loops
    that now have endless loops, and functions with endless loops that now have no listed loops.
    Return (None, []) if old_file cannot be read."""
    try:
        with open(old_file) as stream:
            old_rows = list(csv.reader(stream, delimiter="\t", quoting=csv.QUOTE_NONE))[1:]
    except OSError:
        return None, []

    def kinds_of(rows, file_column, symbol_column):
        """Group loop kinds by file and mangled name."""
        out = collections.defaultdict(set)
        for row in rows:
            out[(row[file_column], row[symbol_column])].add(row[0])
        return out

    # loops.tsv: kind, file, function, name, ...; rows: kind, file, name, ...
    was, now = kinds_of(old_rows, 1, 3), kinds_of(rows, 1, 2)
    folded = sorted(k for k in now if "endless" in now[k] and "endless" not in was.get(k, ()) and "wait" in was.get(k, ()))
    dropped = sorted(k for k in was if "endless" in was[k] and k not in now)
    dem = demangle_all(set(n for _, n in folded + dropped))
    line = "against the earlier run: functions whose wait is now endless (its read folded): %d; whose endless loop " \
        "is gone: %d" % (len(folded), len(dropped))
    return line, ["%s\t%s\t%s" % (what, f, dem.get(n, n)) for what, ks in
                  (("wait now endless", folded), ("endless loop gone", dropped)) for f, n in ks]
