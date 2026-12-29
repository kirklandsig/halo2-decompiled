#!/usr/bin/env python3
"""port/compat/narrow_parameters.py: lists where the game's source reads a parameter at another width than its type's.

    python3 port/compat/narrow_parameters.py            # the source's text alone
    python3 port/compat/narrow_parameters.py --casts    # also check clang's warnings about function pointer casts
    python3 port/compat/narrow_parameters.py --files src/FILE.cpp

On the console a narrow parameter occupies a four-byte stack slot. Microsoft's compiler
uses that slot when code takes the parameter's address. Clang and GCC can copy just
the declared bytes, so a wider read can pick up unrelated data.

The search goes through the text of the source: for narrow parameters read as four bytes through their address, and for
four-byte parameters read as narrower types. It finds a function by its braces, each alone in the first column.

--casts also compares the widths of parameters and results in the casts between function types that clang warns about,
two narrow ones such as char and short too. Casts between types with different numbers of parameters are only counted.

These are lists to look through, so what is found does not change the exit status. It is 1 if a file fails to compile,
since casts may then be missing."""

import argparse
import concurrent.futures
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402

# The bytes of the narrow types. All others count as four, but void as none (width).
WIDTHS = {"bool": 1, "char": 1, "signed char": 1, "unsigned char": 1, "byte": 1,
          "short": 2, "unsigned short": 2, "word": 2, "wchar_t": 2}
NARROW = "|".join(re.escape(name) for name in sorted(WIDTHS, key=len, reverse=True))
QUALIFIERS = r"(?:(?:const|volatile)\s+)*"
# A parameter as it is declared: its type and its name
NARROW_PARAMETER = re.compile(r"^(?:const\s+)?(%s)\s+(\w+)$" % NARROW)
WIDE_PARAMETER = re.compile(r"^(?:const\s+)?((?:unsigned\s+)?(?:long|int)|dword|[\w ]+?\s*(?:const\s*)?\*+)"
                            r"\s*(?:const\s+)?(\w+)$")
# *(TYPE *)&name, where name is not the start of something longer
READ_AS = r"\*\s*\(\s*" + QUALIFIERS + r"(?:%s)\s*(?:(?:const|volatile)\s*)*\*\s*\)\s*&\s*(\w+)\b(?!\s*(?:\[|\.|->))"
READ_AS_WIDE = re.compile(READ_AS % r"(?:unsigned\s+)?(?:long|int)|dword|real|float|\w+\s*\*")
READ_AS_NARROW = re.compile(READ_AS % NARROW)
# Match the function name and parameters at the end of the declaration that functions_of joins into one line.
# The parameters can contain parentheses of their own.
SIGNATURE = re.compile(r"([~\w:]+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*(?:const\s*)?$")
# clang's warning of a cast: the file, the line, the old type and the new one, each with the type behind its name if it has one
CAST = re.compile(r"^(\S+?):(\d+):\d+: warning: cast from '([^']*)'(?: \(aka '([^']*)'\))? to '([^']*)'"
                  r"(?: \(aka '([^']*)'\))? converts to incompatible function type", re.M)


def functions_of(lines):
    """Yield (opening line, head, closing line) for each block between braces that stand alone in the first column.
    The lines are given by their indices from 0. head has the lines right before the block, joined by spaces: a function's
    name and parameters, if the block is one. For a block without an end the closing line is len(lines)."""
    end = 0
    for begin, line in enumerate(lines):
        if begin < end or line.rstrip() != "{":
            continue
        first = begin
        while first > 0 and lines[first - 1].strip() and not lines[first - 1].rstrip().endswith((";", "}")) and \
                not lines[first - 1].lstrip().startswith(("//", "/*", "*", "#")):
            first -= 1
        end = next((i for i in range(begin + 1, len(lines)) if lines[i].rstrip() == "}"), len(lines))
        yield begin, " ".join(part.strip() for part in lines[first:begin]), end


def split_parameters(text):
    """Split at commas outside parentheses and angle brackets. Treat an empty list or void as no parameters."""
    parameters, depth, begin = [], 0, 0
    for i, c in enumerate(text):
        depth += (c in "(<") - (c in ")>")
        if c == "," and not depth:
            parameters.append(text[begin:i].strip())
            begin = i + 1
    last = text[begin:].strip()
    return parameters + ([last] if last and last != "void" else [])


def reads_of(path):
    """Return the reads at another width in a file, as two lists: narrow parameters read as 4 bytes, and 4-byte ones read
    narrow. A read is (the file, the line, the function, the parameter's type, its name, the text of the line)."""
    lines = (ROOT / path).read_text(errors="replace").split("\n")
    as_wide, as_narrow = [], []
    for begin, signature, end in functions_of(lines):
        m = SIGNATURE.search(signature)
        if not m:
            continue
        parameters = split_parameters(m.group(2))
        narrow = {p.group(2): p.group(1) for p in map(NARROW_PARAMETER.match, parameters) if p}
        wide = {p.group(2): p.group(1).strip() for p in map(WIDE_PARAMETER.match, parameters) if p}
        for number in range(begin + 1, end):
            code = lines[number].split("//")[0]
            for pattern, of_width, found in ((READ_AS_WIDE, narrow, as_wide), (READ_AS_NARROW, wide, as_narrow)):
                found += [(path, number + 1, m.group(1), of_width[name], name, lines[number].strip())
                          for name in pattern.findall(code) if name in of_width]
    return as_wide, as_narrow


def function_type(text):
    """Return (the result, [the parameters]) of a pointer to a function as clang prints its type, such as
    "short (*)(long, bool) __attribute__((stdcall))", or None if the text is no such type."""
    text = re.sub(r"\s*__attribute__\(\(\w+\)\)\s*$", "", text)
    m = re.match(r"^(.*?)\s*\((?:\w+::)?\*(?:const)?\)\((.*)\)\s*(?:const)?$", text)
    return (m.group(1).strip(), split_parameters(m.group(2))) if m else None


def width(kind):
    """Return the width in bytes for this comparison. Count void as zero and unlisted types as four."""
    kind = re.sub(r"\b(?:const|volatile)\b", "", kind).strip()
    return 0 if kind == "void" else WIDTHS.get(kind, 4)


def width_differences(old, new):
    """Compare the original function type with the type used to call it.
    Ignore the result if the caller expects void.
    Return descriptions of width differences, an empty list for a match,
    or None if the parameter counts differ."""
    if len(old[1]) != len(new[1]):
        return None
    differences = ["parameter %d %s as %s" % (i, a, b) for i, (a, b) in enumerate(zip(old[1], new[1]), 1)
                   if width(a) != width(b)]
    # A caller expecting void discards the result.
    if width(new[0]) and width(old[0]) != width(new[0]):
        differences.append("result %s as %s" % (old[0], new[0]))
    return differences


def casts_of(probe, args, path):
    """Return (whether a file compiles, clang's warnings of casts between function types in it as CAST finds them).
    probe is the module port/probe.py, and args are the compiler options from its settings()."""
    command = [word for word in probe.command(args, path, ROOT / "build" / "port") if word != "-w"]
    done = subprocess.run(command[:-1] + ["-Wno-everything", "-Wcast-function-type-strict", command[-1]], cwd=ROOT,
                          capture_output=True, text=True, errors="replace")
    return not done.returncode, CAST.findall(done.stderr)


def report_reads(files):
    """Yield the lines of the report on parameters read at another width."""
    reads = [reads_of(path) for path in files]
    for side, title in enumerate(("narrow parameters read through their address as 4 bytes",
                                  "4-byte parameters read through their address as a narrow value")):
        found = [read for one in reads for read in one[side]]
        yield "%s: %d in %d of %d files" % (title, len(found), len({read[0] for read in found}), len(files))
        for read in found:
            yield "  %s:%d %s, %s %s: %.120s" % read


def report_casts(files, jobs):
    """Return the lines of the report on casts between function types, and the number of files that fail to compile.
    The report lists the casts with a difference in width, and counts those with different numbers of parameters or with a
    type that function_type cannot read. clang may warn of some casts before an error, and these are listed too."""
    sys.path.insert(0, str(ROOT / "port"))
    import probe
    args = probe.settings(compiler="clang")
    probe.ensure_shims()
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        results = list(pool.map(lambda path: casts_of(probe, args, path), files))
    casts = sorted({(where, int(line), was_full or was, now_full or now)
                    for _, found in results for where, line, was, was_full, now, now_full in found})
    rows, different_counts, unparsed_casts = [], 0, 0
    for where, line, was, now in casts:
        types = function_type(was), function_type(now)
        if not all(types):
            unparsed_casts += 1
            continue
        differences = width_differences(*types)
        if differences is None:
            different_counts += 1
        elif differences:
            rows.append("  %s:%d %s" % (where, line, "; ".join(differences)))
    failed = sum(not compiles for compiles, _ in results)
    summary = ("casts between function types: %d (%d to or from a type with another number of parameters, %d not read); a "
               "parameter or the result has another width: %d" %
               (len(casts), different_counts, unparsed_casts, len(rows)))
    if failed:
        rows.append("%d of %d files do not compile: some of their casts may be missing here" % (failed, len(files)))
    return [summary, *rows], failed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--casts", action="store_true", help="the casts between function types too")
    ap.add_argument("--files", nargs="+", metavar="FILE", help="only these (default: every game file)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (default: 8)")
    args = ap.parse_args()
    files = args.files or source_tree.sources()
    print("\n".join(report_reads(files)))
    lines, failed = report_casts(files, args.jobs) if args.casts else ([], 0)
    print("\n".join(lines), end="\n" if lines else "")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
