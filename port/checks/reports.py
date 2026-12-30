"""port/checks/reports.py: what the checkers said, read, sorted against the list of what is known, and written down.

A report is what a checker writes at one moment; a finding is a place, with the number of reports that named it. The list is
known.tsv: one line for each kind of finding that is known in a function, with what it is (the console does the same, harmless on a PC, the port's
own code, or open: the port answers differently and nothing is mended) and the reason. A finding that no row holds for is
new, with two exceptions. A float whose own value shows that the console does the same is no new one (by_value). A value at an
odd address, or a negative number shifted left, in the game's own files goes to a table by function, alignment.tsv (tabled,
table_by_function).

Begin with report, the last function: it does all of this, one step after the other."""

import bisect
import collections
import re
import sys
from pathlib import Path

from race_reports import race_findings, race_limits

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
KNOWN = ROOT / "port" / "checks" / "known.tsv"

MINIMAL_LINE = re.compile(r"^(\w+) at 0x([0-9a-f]+)$")
MAP_LINE = re.compile(r"^\s*0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]+)\s.*?(\S+)$")
UB_LINE = re.compile(r"^(\S+?):(\d+):(\d+): runtime error: (.*)$")
ASAN_LINE = re.compile(r"^==\d+==ERROR: AddressSanitizer: (.+?)(?: on (?:unknown )?address (0x[0-9a-f]+).*| \(.*)?$")
# a frame ends with the program and the place in it, or with the source file where the object names one
FRAME_LINE = re.compile(r"^\s+#(\d+) 0x[0-9a-f]+ (?:in (\S.*?) )?(?:\(.*?\+0x[0-9a-f]+\)|\S+$)")
ACCESS_LINE = re.compile(r"^(READ|WRITE) of size (\d+)")
# the functions that stand above the place that is meant: the checkers' own
# entries, the C library's calls for memory, strings and files, and the port's
# functions whose names begin with port_game_ or port_mem
OWN_FRAMES = re.compile(r"^(__asan_|__interceptor_|___interceptor_|__sanitizer_|__ubsan_|mem(cpy|set|move|cmp)$|"
                        r"str[a-z]+$|(f?read|f?write|pread|pwrite)$|port_game_|port_mem)")

UB_KINDS = (
    ("shift", re.compile(r"shift exponent")),
    ("shift-base", re.compile(r"left shift of ")),
    ("overflow", re.compile(r"signed integer overflow|negation of ")),
    ("divide", re.compile(r"division by zero")),
    ("bounds", re.compile(r"index -?\d+ out of bounds")),
    ("float", re.compile(r"is outside the range of representable values")),
    ("bool", re.compile(r"not a valid value for type '(?:const |volatile )*(?:_Bool|bool)'")),
    ("alignment", re.compile(r"misaligned address")),
    ("null", re.compile(r"null pointer")),
    ("return", re.compile(r"reached the end of a value-returning function")),
    ("promises", re.compile(r"the source's promise \(")),
)


# the two kinds that every x86 does as the console did. In the game's own
# files they need no row in the list and are never new: each run's are written
# to a table by function (alignment.tsv), which says of each function whether a
# processor that refuses a value at an odd address would stop in it
SAME_ON_X86 = ("alignment", "shift-base")
GAME_FOLDERS = ("src/", "include/")
MOST_REPORT_LINES = 400     # of one report, its first line among them: a stack without an end is not read further
ALIGNMENT_LINE = re.compile(r"^(load of|store to|reference binding to|member access within|member call on|"
                            r"constructor call on|downcast of|upcast of|cast to virtual base of|_Nonnull binding to|"
                            r"dynamic operation on) misaligned address (0x[0-9a-f]+) for type '(.*?)'"
                            r"(?: \(aka '.*?'\))?, which requires (\d+) byte alignment")
# what an alignment report's first words say is done at the odd address:
# "value" a value is read or written there; "callee" a member function is
# called on an object there, whose own reads of the object the checker does
# not look at again; "address" only an address is formed
ALIGNMENT_ACTS = {"load of": "value", "store to": "value", "member call on": "callee",
                  "constructor call on": "callee"}


def plain_function(name):
    """A function's name without the compiler's form: ?name@owner@@rest gives owner::name; a C name stays. The link
    puts one of its LINK_NAME_CHARS (port/linker/link_copies.py) for each @, "~" as a rule."""
    if not name:
        return "?"
    if name.startswith("?"):
        parts = re.sub("[.~#]", "@", name[1:]).split("@@")[0].split("@")
        parts = [p for p in parts if p]
        return "::".join(reversed(parts)) if parts else name
    m = re.match(r"^[_@~#]?([A-Za-z_][A-Za-z0-9_]*)[@~#]\d+$", name)      # _name@8, @name@8 (name.8 is the compiler's own)
    return m.group(1) if m else name.split("(")[0]


def short_file(path):
    """A source file from the tree's root."""
    path = path.replace("\\", "/")
    for part in ("/src/", "/include/", "/port/"):
        if part in path:
            return part[1:] + path.split(part, 1)[1]
    return path


def ub_kind(message):
    for kind, pattern in UB_KINDS:
        if pattern.search(message):
            return kind
    return "undefined"


def float_differs(message):
    """Whether the console and the port turn a report's float into different
    numbers. The console's two ways of converting and the port's one differ
    only past 32 bits. True as well when the report has no number that can be
    read."""
    m = re.match(r"(-?[0-9.einfa+-]+) is outside the range", message)
    if not m:
        return True
    try:
        value = float(m.group(1))
    except ValueError:
        return True
    return not (-2147483649.0 < value < 4294967296.0)


def stack_of(lines, start, address):
    """What follows a report's first line: the frames of its stack [(number, function)], the address
    checker's line on the access, and where the next report can begin. address: true for a report of the address checker.
    (That checker writes a second stack after the first: where the memory was made or freed.)"""
    frames, access, end = [], "", start
    while end < len(lines) and end < start + MOST_REPORT_LINES - 1:
        line, f = lines[end], FRAME_LINE.match(lines[end])
        if f:
            if not frames or int(f.group(1)) > frames[-1][0]:
                frames.append((int(f.group(1)), plain_function(f.group(2))))
            elif address:
                break
        elif address and ACCESS_LINE.match(line):
            access = line.split(" at ")[0]
        elif frames and not line.strip():
            break
        elif UB_LINE.match(line) or line.startswith(("SUMMARY:", "==")) and frames:
            break
        end += 1
    return frames, access, end


def undefined_row(report, function):
    """A report of the undefined-behaviour checker: the place is its file, line and column."""
    source = short_file(report.group(1))
    return {"checker": "undefined", "kind": ub_kind(report.group(4)), "file": source, "function": function,
            "where": "%s:%s:%s" % (source, report.group(2), report.group(3)), "detail": report.group(4)}


def address_row(report, function, names, access):
    """A report of the address checker: the place is a function, reached through one of the C library's or not."""
    via = " in " + names[0] if names and names[0] != function else ""
    return {"checker": "address", "kind": report.group(1).strip(), "file": "", "function": function, "where": function,
            "detail": (access + via).strip()}


def findings(text):
    """The reports of one or more logs as findings: a list of dicts, each with
    checker, kind, function, and file ("" for the address checker);
    where: file:line:column for the undefined-behavior checker, else the first function of the program below the checker's
    own entries;
    detail: the first report's words; details: a list of them, with up to three others that the undefined-behavior checker
    said of the same place;
    callers: the next functions up; count: the number of reports;
    acts and types, filled for alignment reports alone: how often each thing was done at the odd address, and each type
    with the alignment that it asks for and one address that came.
    minimal_findings and race_reports.py make findings with the same fields, but without detail."""
    found, lines, i = collections.OrderedDict(), text.splitlines(), 0
    while i < len(lines):
        undefined = UB_LINE.match(lines[i])
        address = None if undefined else ASAN_LINE.match(lines[i])
        i += 1
        if not undefined and not address:
            continue
        frames, access, i = stack_of(lines, i, address)
        names = [f[1] for f in frames]
        own = [n for n in names if not OWN_FRAMES.match(n)]
        function = (own or names or ["?"])[0]
        row = undefined_row(undefined, function) if undefined else address_row(address, function, names, access)
        first = found.setdefault((row["checker"], row["kind"], row["where"]), row)
        if first is row:
            row.update(count=0, details=[], callers=(own or names)[1:4], acts=collections.Counter(),
                       types=collections.OrderedDict())
        first["count"] += 1
        if first is row or undefined and row["detail"] not in first["details"] and len(first["details"]) < 4:
            first["details"].append(row["detail"])
        odd = ALIGNMENT_LINE.match(row["detail"]) if row["kind"] == "alignment" else None
        if odd:
            # one place has several reports: an object's address formed, and a value read through it
            first["acts"][odd.group(1)] += 1
            first["types"].setdefault("%s (%s)" % (odd.group(3), odd.group(4)), odd.group(2))
    return list(found.values())


def map_functions(path):
    """The functions of a Windows program by its map, in the order of their addresses: [(address, name, source file)]."""
    rows, game_files = [], source_tree.by_name()
    for line in open(path, errors="replace"):
        m = MAP_LINE.match(line)
        if m:
            source = m.group(3).rpartition(".")[0].replace("__", "/")
            if source.startswith("port/"):
                source += ".c" if (ROOT / (source + ".c")).exists() else ".cpp"
            else:
                source = game_files.get(source + ".cpp", source)
            rows.append((int(m.group(2), 16), plain_function(m.group(1)), source))
    return sorted(rows)


def minimal_findings(text, functions):
    """The lines of undefined.c as findings. It reports for the smallest form of the undefined-behavior checker, which a Windows
    program has: a kind and an address, nothing else. functions: what map_functions gives for that program. A kind in a
    function is one finding, which names each of its places there."""
    places = collections.OrderedDict()
    addresses = [row[0] for row in functions]
    for line in text.splitlines():
        m = MINIMAL_LINE.match(line)
        if m:
            at = int(m.group(2), 16)
            i = bisect.bisect_right(addresses, at) - 1
            start, function, source = functions[i] if i >= 0 else (0, "?", "?")
            places.setdefault((m.group(1), function, source), []).append("+0x%x" % (at - start))
    return [{"checker": "undefined", "kind": kind, "where": source, "file": source, "function": function,
             "details": ["at " + ", ".join(at)], "count": len(at), "callers": [],
             "acts": collections.Counter(), "types": {}} for (kind, function, source), at in places.items()]


def read_known(path=KNOWN):
    """The list of what is known: rows of checker, kind, file, function,
    class and reason, by tabs; "#" starts a comment. A row holds for every
    place of its kind in its function of its file (the two other checkers
    name no file, so a row of theirs holds for the function. A race's row
    names both functions, "one and other", and the file of either)."""
    rows = []
    for number, line in enumerate(Path(path).read_text().splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) != 6 or not all(c.strip() for c in cells):
            raise ValueError("%s:%d: a row is checker, kind, file, function, class and reason, by tabs" %
                             (path, number))
        if cells[4] not in CLASSES:
            raise ValueError("%s:%d: the class is one of %s" % (path, number, ", ".join(CLASSES)))
        rows.append(dict(zip(("checker", "kind", "file", "function", "class", "reason"), [c.strip() for c in cells]),
                         line=number))
    return rows


# What a finding can be. "console": the console does the same. "harmless": harmless on a PC. "port": the port's own code,
# for its folder to mend. "open": the port answers differently from the console and nothing was mended yet (the reason
# says what and why). It is known, so a run does not fail for it, and every summary names it.
CLASSES = ("console", "harmless", "port", "open")


def known_row(finding, known):
    for row in known:
        if row["checker"] == finding["checker"] and row["kind"] == finding["kind"] and \
                row["function"] == finding["function"] and \
                (finding["checker"] != "undefined" or row["file"] == finding["file"]):
            return row
    return None


def by_value(finding):
    """What a finding's own numbers say of it without a list: a float that
    fits 32 bits is turned into the same number by the console and the port;
    None when the numbers say nothing. A bool's value says nothing alone:
    the console tests the whole byte and copies it whole, the port's
    unoptimised build tests the lowest bit and keeps only that bit when it
    copies the bool, so 3 is true for both and still arrives as 1. Each
    such place has its row in the list, written from the code."""
    if finding["kind"] == "float" and not any(float_differs(d) for d in finding["details"]):
        return "the number fits 32 bits: the console's conversion and the port's give the same"
    return None


def tabled(finding):
    """Whether a finding goes to the table by function and not to the list:
    one of the kinds every x86 does as the console did, in a file of the
    game's own. The same kinds in the port's code are sorted as any other
    finding: that code is ours to mend."""
    return finding["kind"] in SAME_ON_X86 and finding.get("file", "").startswith(GAME_FOLDERS)


def sort_findings(found, known):
    """Sorts the findings against the list. Returns (new, listed, same, unused):
    the findings no row holds for, those a row holds for (each with its row),
    those whose own numbers show them the same on the console (each with the
    reason), and the rows no finding came for. A finding of the table by
    function (tabled) is in none of them, unless a row holds for it."""
    new, listed, same, used = [], [], [], set()
    for f in found:
        row = known_row(f, known)
        if row is not None:
            used.add(row["line"])
            listed.append((f, row))
            continue
        if tabled(f):
            continue
        why = by_value(f)
        if why:
            same.append((f, why))
        else:
            new.append(f)
    return new, listed, same, [r for r in known if r["line"] not in used]


def table_by_function(found):
    """The tabled findings by function: a list of dicts with kind, file,
    function, places, reports, value (places where a value is read or
    written at the odd address), callee (places where a member function is
    called on an object there and no value is read at the place itself),
    address (places where only an address is formed), types (the types and
    the alignment each asks for, with one address that came) and stops:
    "yes" when a processor that refuses a value at an odd address would stop
    in the function itself, "in the function called" when only its member
    calls would, "no" when it only forms addresses. A shift of a negative
    number stops no processor."""
    rows = collections.OrderedDict()
    for f in found:
        if not tabled(f):
            continue
        key = (f["kind"], f["file"], f["function"])
        row = rows.setdefault(key, {"kind": f["kind"], "file": f["file"], "function": f["function"], "places": 0,
                                    "reports": 0, "value": 0, "callee": 0, "address": 0,
                                    "types": collections.OrderedDict()})
        row["places"] += 1
        row["reports"] += f["count"]
        if f["kind"] != "alignment":
            continue
        does = set(ALIGNMENT_ACTS.get(a, "address") for a in f["acts"])
        row["value" if "value" in does else "callee" if "callee" in does else "address"] += 1
        for name, address in f["types"].items():
            row["types"].setdefault(name, address)
    for row in rows.values():
        row["stops"] = "no" if row["kind"] != "alignment" else "yes" if row["value"] else \
            "in the function called" if row["callee"] else "no"
    return sorted(rows.values(), key=lambda r: (r["kind"], r["file"], r["function"]))


def write_table(path, rows):
    with open(path, "w") as out:
        out.write("kind\tfile\tfunction\tplaces\treports\tvalue read or written\tmember function called\t"
                  "address only\tstops a processor that refuses odd addresses\ttypes (alignment asked for) and an "
                  "address that came\n")
        for r in rows:
            out.write("\t".join([r["kind"], r["file"], r["function"], str(r["places"]), str(r["reports"]),
                                 str(r["value"]), str(r["callee"]), str(r["address"]), r["stops"],
                                 "; ".join("%s at %s" % (t, a) for t, a in list(r["types"].items())[:6])]) + "\n")


def table_lines(rows):
    """The summary's lines for the table by function."""
    lines = []
    odd = [r for r in rows if r["kind"] == "alignment"]
    if odd:
        lines.append("  alignment, by function (alignment.tsv): %d places in %d functions of %d files; a value is read "
                     "or written at an odd address in %d functions (%d places), a member function is called on an "
                     "object at one in %d more (%d places), %d functions only form such an address" % (
                         sum(r["places"] for r in odd), len(odd), len(set(r["file"] for r in odd)),
                         sum(1 for r in odd if r["stops"] == "yes"), sum(r["value"] for r in odd),
                         sum(1 for r in odd if r["stops"] == "in the function called"),
                         sum(r["callee"] for r in odd if r["stops"] == "in the function called"),
                         sum(1 for r in odd if r["stops"] == "no")))
    shifts = [r for r in rows if r["kind"] == "shift-base"]
    if shifts:
        lines.append("  shift-base, by function (alignment.tsv): %d places in %d functions: a negative number shifted "
                     "left, the processor's own shift on the console and here" % (
                         sum(r["places"] for r in shifts), len(shifts)))
    return lines


def summary_lines(found, known, logs):
    """Returns the lines of the summary and the list of the new findings. logs: how many logs were read."""
    new, listed, same, _ = sort_findings(found, known)
    in_table = len(found) - len(new) - len(listed) - len(same)
    still_open = [(f, row) for f, row in listed if row["class"] == "open"]
    lines = ["checks: %d findings in %d reports of %d logs: %d new, %d in the list%s, %d the same on the console by "
             "their values%s" % (len(found), sum(f["count"] for f in found), logs, len(new), len(listed),
                                 " (%d of them open: the port answers differently)" % len(still_open)
                                 if still_open else "", len(same),
                                 ", %d in the table by function" % in_table if in_table else "")]
    kinds = collections.Counter((f["checker"], f["kind"]) for f in found)
    lines.append("  by kind: " + (", ".join("%s %d" % (k[1], n) for k, n in sorted(kinds.items())) or "none"))
    lines += table_lines(table_by_function(found))
    for f in new:
        lines.append("  NEW %s %s at %s in %s: %s%s" % (
            f["checker"], f["kind"], f["where"], f["function"], f["details"][0][:160],
            "; from " + " <- ".join(f["callers"]) if f["callers"] else ""))
    for f, row in still_open:
        lines.append("  OPEN %s %s at %s in %s: %s" % (f["checker"], f["kind"], f["where"], f["function"],
                                                      row["reason"][:200]))
    for f, row in listed:
        if row["class"] != "open":
            lines.append("  listed (%s) %s %s in %s: %s" % (row["class"], f["kind"], f["where"], f["function"],
                                                           row["reason"][:120]))
    for f, why in same:
        lines.append("  same %s at %s in %s: %s" % (f["kind"], f["where"], f["function"], why))
    return lines, new


def write_findings(path, found, known):
    new, listed, same, _ = sort_findings(found, known)
    state = {}
    for f in new:
        state[id(f)] = ("new", "")
    for f, row in listed:
        state[id(f)] = (row["class"], row["reason"])
    for f, why in same:
        state[id(f)] = ("same", why)
    for f in found:
        state.setdefault(id(f), ("table", "every x86 does it as the console did: alignment.tsv has it by function"))
    with open(path, "w") as out:
        out.write("state\tchecker\tkind\twhere\tfunction\treports\tdetail\tcallers\treason\n")
        for f in found:
            out.write("\t".join([state[id(f)][0], f["checker"], f["kind"], f["where"], f["function"], str(f["count"]),
                                 f["details"][0], " <- ".join(f["callers"]), state[id(f)][1]]) + "\n")


def read_logs(paths):
    text = []
    for p in paths:
        try:
            text.append(Path(p).read_text(errors="replace"))
        except OSError:
            pass
    return "\n".join(text), len(text)


def report(folder, logs, known_path=KNOWN, say=print, program_map=None):
    """Sorts the reports of logs, writes findings.tsv and summary.txt into
    folder and says the summary. Returns the number of new findings. Writes
    alignment.tsv too when the table by function has a row or an old table is
    there to replace. program_map: the linker's map, which the reports of
    undefined.c in a Windows program need. The race detector's need none: its
    log names the program."""
    text, count = read_logs(logs)
    found = minimal_findings(text, map_functions(program_map)) if program_map else findings(text)
    found += race_findings(text, plain_function)
    known = read_known(known_path)
    lines, new = summary_lines(found, known, count)
    lines += ["  the race detector: " + limit for limit in race_limits(text)]
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    write_findings(folder / "findings.tsv", found, known)
    table = table_by_function(found)
    if table or (folder / "alignment.tsv").exists():
        write_table(folder / "alignment.tsv", table)
    (folder / "summary.txt").write_text("\n".join(lines) + "\n")
    for line in lines:
        say(line)
    return len(new)
