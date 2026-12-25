#!/usr/bin/env python3
"""port/checks/run.py: the whole game built and played under the compiler's own
checkers, and what they find sorted against a list of what is known.

    python3 port/checks/run.py --address --undefined -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --address --build-only          # the program alone
    python3 port/checks/run.py --address --command -- python3 port/runtime/test.py
    python3 port/checks/run.py --sort LOG ...                  # sort reports that are there

Each checker is an option, and with none the program is the port's own, built
and run the same way. What follows "--" goes to port/play/run.py as it is (the
script, the seconds, the data, the player's executable).

--address    the address checker: a read or a write past the end of a block of
             the host's allocator, of a variable on the stack or of one of the
             port's own globals, a use after a free, a use of a function's
             variable after it returned; and the game's own pools, marked by
             hand (port/checks/checks.c), so a use of a record that is free is
             a finding too.
--undefined  the undefined-behaviour checker: UNDEFINED_DEFAULT below, or the
             list after "=" (--undefined=bounds,shift). One of its words is
             no check of the compiler's: "promises" has the macro in
             port/compat/msvc.h ask each promise of the game's own source
             (__assume), and promises.c report one that is broken.

How the program is made. port/link.py builds it, with nothing changed there:
the compiler's driver reads its own setting for added options, which link.py
counts among what an object is made of, so each of its compiler calls, the
link among them, gets the checkers' options, and the link gets the checkers'
library and the names of the pool functions to put checks.c's in front of.
The game's files get more by link.py's own option for that: the place of the checker's
map of the memory as the host's library has it (the game's files are built
for another system's name, whose place differs), no padding round the game's
globals (link.py joins and places them by their sizes), for the overflow
check sums that do not wrap silently, and the first optimisation level with
every function kept as a function of its own (CHECKED_GAME_FLAGS says why).

With --command what follows "--" is another command of the port's, such as
the test of one of its folders: each of its compiler calls gets the
checkers, and the reports of all its programs are sorted.

What a run leaves, in build/checks/NAME/: the checkers' own reports
(log.PID), findings.tsv with one row for each place, and summary.txt. The exit
status is 0 when every finding is in the list of known ones, 1 when one is
new, and port/play/run.py's own when that is not 0.

The list is port/checks/known.tsv: one line for each place that is known,
with what it is (the console does the same, harmless on a PC, the port's own
code, or open: the port answers differently and nothing is mended) and the
reason.
"""

import argparse
import bisect
import collections
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECKS = ROOT / "port" / "checks"
PLAY = ROOT / "port" / "play" / "run.py"
LINK = ROOT / "port" / "link.py"
OUT = ROOT / "build" / "checks"
KNOWN = CHECKS / "known.tsv"
POOLS_SOURCE = CHECKS / "checks.c"
THREAD_START = ("port/link/thread_start.c", "port/checks/host/thread_start.c")

# --undefined's words: clang's name for the check, and what it finds
UNDEFINED = collections.OrderedDict([
    ("shift", ("shift-exponent", "a shift by a negative count, or by the type's width or more")),
    ("overflow", ("signed-integer-overflow", "a signed sum, product or negation that does not fit its type")),
    ("divide", ("integer-divide-by-zero", "a whole number divided by zero")),
    ("null", ("null", "a use of a null pointer")),
    ("bounds", ("array-bounds", "an index past the end of an array whose size the compiler knows")),
    ("float", ("float-cast-overflow", "a float turned into a whole number that cannot hold it")),
    ("bool", ("bool", "a bool that holds neither 0 nor 1")),
    # the compiler has no check for this one: port/compat/msvc.h asks each promise, port/checks/promises.c reports it
    ("promises", (None, "a promise of the game's own source (__assume) that is not kept")),
    # the three that are not in the default set, each for its reason
    ("return", ("return", "a function that ends without a value: the checker ends the program there, as no code "
                          "follows that place")),
    ("alignment", ("alignment", "a value read at an address its type does not allow: every x86 reads it all the "
                                "same, so on the console and here alike")),
    ("shift-base", ("shift-base", "a negative number shifted left: the compiler makes the processor's own shift of "
                                  "it, as the console's did")),
])
UNDEFINED_DEFAULT = ("shift", "overflow", "divide", "null", "bounds", "float", "bool", "promises")
PROMISES_DEFINE = "PORT_CHECKS_PROMISES"

# The checker's smallest form, for a Windows program (states.py --checked --windows; undefined.c has its functions). It
# tells a finding's kind and address and nothing else, so a float without its value cannot be told from the many that
# fit 32 bits, and the promises are asked on Linux, where the same source is played.
MINIMAL = ("shift", "overflow", "divide", "null", "bounds", "bool")
MINIMAL_DEFINE = "PORT_CHECKS_MINIMAL"

# the place of the checker's map of the memory in the host's library, for
# the game's files (built for a system whose map lies elsewhere), and no
# padding round the game's own globals
ADDRESS_GAME_FLAGS = ["-mllvm", "-asan-mapping-offset=0x20000000", "-mllvm", "-asan-globals=0"]
# How a checked program's game files are built unless --game-opt says
# otherwise: at the first optimisation level, where the checks cost half of
# what they cost without one, and with no function put into its callers, so
# that a report names the function the place is in. (Unoptimised, the files
# with the vector code written in the processor's own instructions lose
# those functions under the address checker; at the first level without
# this flag one inline-only function is lost to a stand-in.)
CHECKED_GAME_OPT = "1"
CHECKED_GAME_FLAGS = ["-fno-inline"]
# one of two class tables would be kept wrong by the linker without it
ADDRESS_DRIVER_WORDS = ["-fno-sanitize-address-globals-dead-stripping"]
OVERRIDE_SETTING = "CCC_OVERRIDE_OPTIONS"
# --command. The checker makes frames larger, and not every test has the function that a frame of more than 4 KB calls;
# and the runtime brings functions of its own for three kinds of finding, whose reports would not be the checker's
COMMAND_WORDS = ["-mstack-probe-size=8000000", "-Wl,--allow-multiple-definition", "-Wno-unused-command-line-argument"]
COMMAND_LEAVES_OUT = ("float", "bool", "promises")
# (some tests have a program stopped by a signal, and look at what the port makes of it)
COMMAND_RUN = ":handle_segv=0:handle_sigbus=0:handle_sigfpe=0:handle_sigill=0"

# what a checked program starts with when the environment says nothing
# (checks.c has the same for a start by hand); a run adds the log's place
ADDRESS_RUN = "halt_on_error=0:detect_leaks=0:use_sigaltstack=0:detect_stack_use_after_return=1:" \
    "max_uar_stack_size_log=17:quarantine_size_mb=32:malloc_context_size=8:detect_odr_violation=0"
UNDEFINED_RUN = "halt_on_error=0:print_stacktrace=1"


def pool_names(source=POOLS_SOURCE):
    """The game's functions checks.c stands in front of, as it names them."""
    return re.findall(r'^#define NAME_[A-Z_]+ "([^"]+)"', Path(source).read_text(), re.M)


def link_name(name):
    """A name as port/link.py's copies of the objects have it for the linker."""
    return name.replace("@", "~")


def undefined_words(text):
    """--undefined's value as its words: None when it is not given, the default set for a bare option."""
    if text is None:
        return None
    words = [w for w in re.split(r"[,\s]+", text) if w] or list(UNDEFINED_DEFAULT)
    unknown = [w for w in words if w not in UNDEFINED]
    if unknown:
        raise ValueError("--undefined: %s is none of %s" % (", ".join(unknown), ", ".join(UNDEFINED)))
    return [w for w in UNDEFINED if w in words]


def minimal_words():
    """The compiler's words for the checker's smallest form, whose functions undefined.c has."""
    return ["-fsanitize=" + ",".join(UNDEFINED[kind][0] for kind in MINIMAL), "-fsanitize-minimal-runtime",
            "-fsanitize-recover=all", "-fno-sanitize-link-runtime"]


def settings(address=False, undefined=None, pools=True, game_opt=None):
    """What a build and a run with these checkers are given:
    {"override": the driver's setting or None, "link_args": port/link.py's,
     "run": {the checkers' own settings for the run}, "tag": the folder's
     ending}. With no checker all of it is empty, but for a --game-opt
     that was asked for."""
    checks = (["address"] if address else []) + [UNDEFINED[w][0] for w in undefined or () if UNDEFINED[w][0]]
    found = {"override": None, "link_args": ["--game-opt", game_opt] if game_opt else [], "run": {}, "tag": "plain"}
    if not checks and not undefined:
        return found
    words = ["-fsanitize=" + ",".join(checks), "-fsanitize-recover=all"] if checks else []
    link_args = ["--game-opt", game_opt or CHECKED_GAME_OPT] + ["--flag=" + f for f in CHECKED_GAME_FLAGS]
    if address:
        words += ADDRESS_DRIVER_WORDS
        if pools:
            words += ["-Wl,--wrap=" + link_name(n) for n in pool_names()]
            words.append("-Wno-unused-command-line-argument")
        link_args += ["--flag=" + f for f in ADDRESS_GAME_FLAGS]
        link_args += ["--source", "%s=%s" % THREAD_START]
        found["run"]["ASAN_OPTIONS"] = ADDRESS_RUN
    if undefined:
        if "overflow" in undefined:
            link_args.append("--flag=-fno-wrapv")
        if "promises" in undefined:
            link_args += ["--define", PROMISES_DEFINE]
        found["run"]["UBSAN_OPTIONS"] = UNDEFINED_RUN
    # "#" first: the driver does not say each word again at every call
    found["override"] = "# " + " ".join("+" + w for w in words) if words else None
    found["link_args"] = link_args
    found["tag"] = ("a" if address else "") + ("p" if address and pools else "") + \
        ("" if not undefined else "u" if tuple(undefined) == UNDEFINED_DEFAULT else "u-" + "-".join(undefined))
    return found


# ---------------------------------------------------------------- the reports

MINIMAL_LINE = re.compile(r"^(\w+) at 0x([0-9a-f]+)$")
MAP_LINE = re.compile(r"^\s*0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]+)\s.*?(\S+)$")
UB_LINE = re.compile(r"^(\S+?):(\d+):(\d+): runtime error: (.*)$")
ASAN_LINE = re.compile(r"^==\d+==ERROR: AddressSanitizer: (.+?)(?: on (?:unknown )?address (0x[0-9a-f]+).*| \(.*)?$")
FRAME_LINE = re.compile(r"^\s+#(\d+) 0x[0-9a-f]+ (?:in (\S.*?) )?\((.*?)\+0x([0-9a-f]+)\)")
ACCESS_LINE = re.compile(r"^(READ|WRITE) of size (\d+)")
# the checkers' own entries, which stand above the place that is meant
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
# files they are not sorted against the list: each run's are written to a
# table by function (alignment.tsv), which says of each function whether a
# processor that refuses a value at an odd address would stop in it
SAME_ON_X86 = ("alignment", "shift-base")
GAME_FOLDERS = ("src/", "include/")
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
    """A function's name without the linker's form: ?name~owner~~rest, as the
    link's copies carry Microsoft's names, gives owner::name; a C name stays."""
    if not name:
        return "?"
    name = name.replace("~", "@")
    if name.startswith("?"):
        parts = name[1:].split("@@")[0].split("@")
        parts = [p for p in parts if p]
        return "::".join(reversed(parts)) if parts else name
    m = re.match(r"^[_@]?([A-Za-z_][A-Za-z0-9_]*)@\d+$", name)      # _name@8, @name@8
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
    """A float outside a whole number's range where the console's two ways of
    converting and the port's one do not give the same: only past 32 bits."""
    m = re.match(r"(-?[0-9.einfa+-]+) is outside the range", message)
    if not m:
        return True
    try:
        value = float(m.group(1))
    except ValueError:
        return True
    return not (-2147483649.0 < value < 4294967296.0)


def findings(text):
    """The reports of one or more logs as findings: a list of dicts with
    checker, kind, where (file:line:column for the undefined-behaviour
    checker, else the first function of the program below the checker's own
    entries), function, detail, callers (the next functions up) and count."""
    found = collections.OrderedDict()
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        ub = UB_LINE.match(line)
        asan = None if ub else ASAN_LINE.match(line)
        if not ub and not asan:
            i += 1
            continue
        frames, access = [], ""
        j = i + 1
        while j < len(lines) and j < i + 400:
            f = FRAME_LINE.match(lines[j])
            if f:
                if not frames or int(f.group(1)) > frames[-1][0]:
                    frames.append((int(f.group(1)), plain_function(f.group(2)), f.group(3), f.group(4)))
                elif asan:
                    break                   # a second stack: where the memory was made or freed
            elif asan and ACCESS_LINE.match(lines[j]):
                access = lines[j].split(" at ")[0]
            elif frames and not lines[j].strip():
                break
            elif UB_LINE.match(lines[j]) or lines[j].startswith(("SUMMARY:", "==")) and frames:
                break
            j += 1
        names = [f[1] for f in frames]
        own = [n for n in names if not OWN_FRAMES.match(n)]
        function = own[0] if own else (names[0] if names else "?")
        if ub:
            kind, where = ub_kind(ub.group(4)), "%s:%s:%s" % (short_file(ub.group(1)), ub.group(2), ub.group(3))
            row = {"checker": "undefined", "kind": kind, "where": where, "file": short_file(ub.group(1)),
                   "function": function, "detail": ub.group(4)}
        else:
            kind = asan.group(1).strip()
            via = names[0] if names and names[0] != function else ""
            row = {"checker": "address", "kind": kind, "where": function, "file": "", "function": function,
                   "detail": (access + (" in " + via if via else "")).strip()}
        key = (row["checker"], row["kind"], row["where"] if ub else row["function"])
        odd = ALIGNMENT_LINE.match(row["detail"]) if row["kind"] == "alignment" else None
        if key in found:
            found[key]["count"] += 1
            if ub and row["detail"] not in found[key]["details"] and len(found[key]["details"]) < 4:
                found[key]["details"].append(row["detail"])
        else:
            row["count"] = 1
            row["details"] = [row["detail"]]
            row["callers"] = own[1:4] if own else names[1:4]
            row["acts"], row["types"] = collections.Counter(), collections.OrderedDict()
            found[key] = row
        if odd:
            # one place has several reports: an object's address formed, and a value read through it
            found[key]["acts"][odd.group(1)] += 1
            found[key]["types"].setdefault("%s (%s)" % (odd.group(3), odd.group(4)), odd.group(2))
        i = max(j, i + 1)
    return list(found.values())


def map_functions(path):
    """The functions of a Windows program by its map, in the order of their addresses: [(address, name, source file)]."""
    rows = []
    for line in open(path, errors="replace"):
        m = MAP_LINE.match(line)
        if m:
            source = m.group(3).rpartition(".")[0].replace("__", "/")
            if source.startswith("port/"):
                source += ".c" if (ROOT / (source + ".c")).exists() else ".cpp"
            else:
                source = "src/%s.cpp" % source
            rows.append((int(m.group(2), 16), plain_function(m.group(1)), source))
    return sorted(rows)


def minimal_findings(text, functions):
    """The lines of undefined.c as findings. A kind in a function is one finding, which names each of its places there."""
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
    place of its kind in its function of its file (the address checker
    names no file, so a row of its holds for the function)."""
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


# what a finding can be. "open" is a place where the port answers differently
# from the console and nothing was mended yet (the reason says what and why):
# it is known, so a run does not fail for it, and every summary names it.
CLASSES = ("console", "harmless", "port", "open")
CLASS_WORDS = {"console": "the console does the same", "harmless": "harmless on a PC",
               "port": "the port's own code, for its folder",
               "open": "the port answers differently from the console, not mended"}


def known_row(finding, known):
    for row in known:
        if row["checker"] == finding["checker"] and row["kind"] == finding["kind"] and \
                row["function"] == finding["function"] and \
                (finding["checker"] == "address" or row["file"] == finding["file"]):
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
    """(new, listed, by their values): the findings no row holds for, those a
    row holds for (each with its row), and those whose own numbers show them
    the same on the console; and the rows no finding came for. The findings
    of the table by function (tabled) are in none of them."""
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
    new, listed, same, unused = sort_findings(found, known)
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
    folder, says the summary; the number of new findings. A Windows
    program's reports need its map."""
    text, count = read_logs(logs)
    found = minimal_findings(text, map_functions(program_map)) if program_map else findings(text)
    known = read_known(known_path)
    lines, new = summary_lines(found, known, count)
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


# -------------------------------------------------------------------- the run

def play_command(args, found, folder, rest):
    """port/play/run.py's command for this run, and its environment."""
    tag = args.tag or "checks-" + found["tag"]
    name = args.name or tag
    cmd = [sys.executable, str(PLAY), "--tag", tag, "--name", name, "--jobs", str(args.jobs)]
    for a in found["link_args"]:
        cmd.append("--link-arg=" + a)
    log = str(folder / "log")
    for setting, value in sorted(found["run"].items()):
        cmd += ["--env", "%s=%s:log_path=%s" % (setting, value, log)]
    return cmd + list(rest), name


def command_environment(address, undefined, folder):
    """The environment that puts the checkers into every compiler call of a command, and their reports into the folder."""
    kinds = [w for w in undefined or () if w not in COMMAND_LEAVES_OUT]
    found = settings(address, kinds, pools=False)
    words = found["override"].split()[1:] + ["+" + w for w in (ADDRESS_GAME_FLAGS if address else []) + COMMAND_WORDS]
    env = dict(os.environ, **{OVERRIDE_SETTING: "# " + " ".join(words)})
    for setting, value in found["run"].items():
        env[setting] = "%s%s:log_path=%s" % (value, COMMAND_RUN, folder / "log")
    return env


def link_command(args, found):
    tag = args.tag or "checks-" + found["tag"]
    cmd = [sys.executable, str(LINK), "--compiler", "clang", "--tag", tag, "--jobs", str(args.jobs), "--reuse",
           "--port-opt", "3"] + found["link_args"]
    return cmd, tag


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog="What follows -- goes to port/play/run.py.")
    ap.add_argument("--address", action="store_true", help="the address checker, and the game's pools marked for it")
    ap.add_argument("--undefined", nargs="?", const="", default=None, metavar="LIST",
                    help="the undefined-behaviour checker: %s; or a list of %s" % (
                        ", ".join(UNDEFINED_DEFAULT), ", ".join(UNDEFINED)))
    ap.add_argument("--no-pools", action="store_true", help="with --address: the game's own pools stay unmarked")
    ap.add_argument("--game-opt", choices=["1", "2", "3", "s"], help="port/link.py's --game-opt (unset: %s with a checker, none without)" % CHECKED_GAME_OPT)
    ap.add_argument("--tag", help="port/link.py's folder under build/port (unset: checks- and the checkers' letters)")
    ap.add_argument("--name", help="the run's folder under build/checks and build/play (unset: the tag)")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (6)")
    ap.add_argument("--known", default=str(KNOWN), help="the list of known findings (port/checks/known.tsv)")
    ap.add_argument("--command", action="store_true", help="what follows -- is another command of the port's, such as a "
                    "folder's own test, and runs with the checkers in each of its compiler calls")
    ap.add_argument("--build-only", action="store_true", help="build the program with port/link.py and run nothing")
    ap.add_argument("--sort", nargs="+", metavar="LOG", help="sort the reports in these files and do nothing else")
    ap.add_argument("--dry-run", action="store_true", help="say the commands and the settings; build and run nothing")
    argv = list(sys.argv[1:] if argv is None else argv)
    rest = []
    if "--" in argv:
        rest = argv[argv.index("--") + 1:]
        argv = argv[:argv.index("--")]
    args = ap.parse_args(argv)
    if args.sort:
        return 1 if report(OUT / (args.name or "sorted"), args.sort, args.known) else 0
    try:
        undefined = undefined_words(args.undefined)
    except ValueError as e:
        ap.error(str(e))
    if args.command and not (rest and (args.address or undefined)):
        ap.error("--command needs a checker, and the command behind --")
    found = settings(args.address, undefined, not args.no_pools, args.game_opt)
    env = dict(os.environ)
    if found["override"]:
        env[OVERRIDE_SETTING] = found["override"]
    if args.command:
        folder, cmd = OUT / (args.name or "command"), rest
        env = command_environment(args.address, undefined, folder)
    elif args.build_only:
        cmd, name = link_command(args, found)
        folder = OUT / (args.name or name)
    else:
        folder = OUT / (args.name or args.tag or "checks-" + found["tag"])
        cmd, name = play_command(args, found, folder, rest)
    if args.dry_run:
        print("%s=%s" % (OVERRIDE_SETTING, env.get(OVERRIDE_SETTING, "(unset)")))
        print(" ".join(shlex.quote(c) for c in cmd))
        return 0
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("log.*"):
        old.unlink()
    status = subprocess.run(cmd, cwd=ROOT, env=env).returncode
    if args.build_only or not found["run"]:
        return status
    new = report(folder, sorted(folder.glob("log.*")), args.known)
    if args.command and status:
        # (it takes address space, and moves what a test may look for: a test's own answer counts without it only)
        print("checks: the command ended with status %d, which may be the checker's doing" % status)
        status = 0
    return status or (1 if new else 0)


if __name__ == "__main__":
    sys.exit(main())
