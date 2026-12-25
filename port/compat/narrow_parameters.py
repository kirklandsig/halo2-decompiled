#!/usr/bin/env python3
"""port/compat/narrow_parameters.py: where the game's source puts more into a parameter than its type holds.

    python3 port/compat/narrow_parameters.py            # the source's text alone
    python3 port/compat/narrow_parameters.py --casts    # and every cast between function types, by clang; a minute
    python3 port/compat/narrow_parameters.py --files src/FILE.cpp

On the console a parameter has 4 bytes on the stack whatever its type, and Microsoft's compiler uses that place for it:
a bool's address, or a call that hands the bool on, has all four bytes the caller pushed. clang and GCC keep a copy of
the one byte, and what lies beside it is anybody's (port/README.md, "Parameters that carry more than their type").

This lists the bool, char and short parameters that are read through their address as 4 bytes, and the other way round.
A function is read where the line of its opening brace holds nothing else. --casts adds the casts after which a call
hands over fewer bytes than the function reads, or more. The exit status is 1 when a file does not compile."""

import argparse
import concurrent.futures
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

WIDTHS = {"bool": 1, "char": 1, "signed char": 1, "unsigned char": 1, "byte": 1,
          "short": 2, "unsigned short": 2, "word": 2, "wchar_t": 2}
NARROW = "|".join(re.escape(name) for name in sorted(WIDTHS, key=len, reverse=True))
QUALIFIERS = r"(?:(?:const|volatile)\s+)*"
NARROW_PARAMETER = re.compile(r"^(?:const\s+)?(%s)\s+(\w+)$" % NARROW)
WIDE_PARAMETER = re.compile(r"^(?:const\s+)?((?:unsigned\s+)?(?:long|int)|dword|[\w ]+?\s*(?:const\s*)?\*+)"
                            r"\s*(?:const\s+)?(\w+)$")
# *(TYPE *)&name, where name is not the start of something longer
READ_AS = r"\*\s*\(\s*" + QUALIFIERS + r"(?:%s)\s*(?:(?:const|volatile)\s*)*\*\s*\)\s*&\s*(\w+)\b(?!\s*(?:\[|\.|->))"
READ_AS_WIDE = re.compile(READ_AS % r"(?:unsigned\s+)?(?:long|int)|dword|real|float|\w+\s*\*")
READ_AS_NARROW = re.compile(READ_AS % NARROW)
SIGNATURE = re.compile(r"([~\w:]+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*(?:const\s*)?$")
CAST = re.compile(r"^(\S+?):(\d+):\d+: warning: cast from '([^']*)'(?: \(aka '([^']*)'\))? to '([^']*)'"
                  r"(?: \(aka '([^']*)'\))? converts to incompatible function type", re.M)


def functions_of(lines):
    """(the line of its opening brace, the signature, the line of its closing brace) of each function."""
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


def reads_of(path):
    """The parameters read in another width in a file: (narrow ones read as 4 bytes, 4-byte ones read narrow), each
    (the file, the line, the function, the type, the parameter, the text)."""
    lines = (ROOT / path).read_text(errors="replace").split("\n")
    as_wide, as_narrow = [], []
    for begin, signature, end in functions_of(lines):
        m = SIGNATURE.search(signature)
        if not m:
            continue
        parameters = [text.strip() for text in m.group(2).split(",")]
        narrow = {p.group(2): p.group(1) for p in map(NARROW_PARAMETER.match, parameters) if p}
        wide = {p.group(2): p.group(1).strip() for p in map(WIDE_PARAMETER.match, parameters) if p}
        for number in range(begin + 1, end):
            code = lines[number].split("//")[0]
            for pattern, of_width, found in ((READ_AS_WIDE, narrow, as_wide), (READ_AS_NARROW, wide, as_narrow)):
                found += [(path, number + 1, m.group(1), of_width[name], name, lines[number].strip())
                          for name in pattern.findall(code) if name in of_width]
    return as_wide, as_narrow


def split_parameters(text):
    """a list of parameters at its commas, but for those inside brackets"""
    parameters, depth, begin = [], 0, 0
    for i, c in enumerate(text):
        depth += (c in "(<") - (c in ")>")
        if c == "," and not depth:
            parameters.append(text[begin:i].strip())
            begin = i + 1
    last = text[begin:].strip()
    return parameters + ([last] if last and last != "void" else [])


def function_type(text):
    """(the result, [the parameters]) of a pointer to a function as clang prints its type, such as
    "short (*)(long, bool) __attribute__((stdcall))", or None."""
    text = re.sub(r"\s*__attribute__\(\(\w+\)\)\s*$", "", text)
    m = re.match(r"^(.*?)\s*\((?:\w+::)?\*(?:const)?\)\((.*)\)\s*(?:const)?$", text)
    return (m.group(1).strip(), split_parameters(m.group(2))) if m else None


def width(kind):
    """the bytes of a type that is passed in a place of 4: 1 or 2, or all; 0 for void"""
    kind = re.sub(r"\b(?:const|volatile)\b", "", kind).strip()
    return 0 if kind == "void" else WIDTHS.get(kind, 4)


def width_differences(old, new):
    """What two function types have in another width, or None where they take another number of parameters: such a
    pointer is only kept as another type and cast back before the call."""
    if len(old[1]) != len(new[1]):
        return None
    differences = ["parameter %d %s as %s" % (i, a, b) for i, (a, b) in enumerate(zip(old[1], new[1]), 1)
                   if width(a) != width(b)]
    # (a result nobody reads does no harm)
    if width(new[0]) and width(old[0]) != width(new[0]):
        differences.append("result %s as %s" % (old[0], new[0]))
    return differences


def casts_of(probe, args, path):
    """clang's own warnings of casts between function types: (whether the file compiles, the casts)"""
    command = [word for word in probe.command(args, path, ROOT / "build" / "port") if word != "-w"]
    done = subprocess.run(command[:-1] + ["-Wno-everything", "-Wcast-function-type-strict", command[-1]], cwd=ROOT,
                          capture_output=True, text=True, errors="replace")
    return not done.returncode, CAST.findall(done.stderr)


def report_reads(files):
    reads = [reads_of(path) for path in files]
    for side, title in enumerate(("narrow parameters read through their address as 4 bytes",
                                  "4-byte parameters read through their address as a narrow value")):
        found = [read for one in reads for read in one[side]]
        yield "%s: %d in %d of %d files" % (title, len(found), len({read[0] for read in found}), len(files))
        for read in found:
            yield "  %s:%d %s, %s %s: %.120s" % read


def report_casts(files, jobs):
    """the lines, and how many files do not compile"""
    sys.path.insert(0, str(ROOT / "port"))
    import probe
    args = probe.settings(compiler="clang")
    probe.ensure_shims()
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        results = list(pool.map(lambda path: casts_of(probe, args, path), files))
    casts = sorted({(where, int(line), was_full or was, now_full or now)
                    for _, found in results for where, line, was, was_full, now, now_full in found})
    rows, other_number, unread = [], 0, 0
    for where, line, was, now in casts:
        types = function_type(was), function_type(now)
        differences = width_differences(*types) if all(types) else ()
        unread += not all(types)
        other_number += differences is None
        if differences:
            rows.append("  %s:%d %s" % (where, line, "; ".join(differences)))
    failed = sum(not compiles for compiles, _ in results)
    return ["casts between function types: %d (%d to or from a type with another number of parameters, %d not read); a "
            "parameter or the result narrow on one side only: %d" % (len(casts), other_number, unread, len(rows)), *rows] + \
        ["%d of %d files do not compile: their casts are not listed" % (failed, len(files))] * bool(failed), failed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--casts", action="store_true", help="the casts between function types too")
    ap.add_argument("--files", nargs="+", metavar="FILE", help="only these (default: src/*.cpp)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (default: 8)")
    args = ap.parse_args()
    files = args.files or sorted(str(path.relative_to(ROOT)) for path in (ROOT / "src").glob("*.cpp"))
    print("\n".join(report_reads(files)))
    lines, failed = report_casts(files, args.jobs) if args.casts else ([], 0)
    print("\n".join(lines), end="\n" if lines else "")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
