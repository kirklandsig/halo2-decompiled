#!/usr/bin/env python3
"""port/link/same_objects_test.py checks whether a change leaves every game object as it was.

Start at compare to see which files it compiles and how it compares the two trees.
parts selects what to compare in each object. planted checks the test itself.

The port may change the game's source only under GAME_BUILD. Such a change should leave the matching build
untouched. A change to a comment or a port header may be meant to leave both builds untouched.

This test compiles each affected game file before and after the change, using the port's compiler and each
tree's own command from port/probe.py. It compares the code and initial data, the targets of references,
and the order of functions and variables in the two objects.

    matching build    GAME_BUILD is undefined. Every object must match.
    game build        GAME_BUILD is defined. Object differences fail only with --game-too.
                      A file present or compiling in just one tree always fails.

    python3 port/link/same_objects_test.py                   # the tree as it lies, against its last commit
    python3 port/link/same_objects_test.py --from COMMIT     # against another commit
    python3 port/link/same_objects_test.py --from FOLDER     # against another copy of the tree
    python3 port/link/same_objects_test.py --from COMMIT --to COMMIT      # two commits, the change in the second
    python3 port/link/same_objects_test.py --planted         # the check of the test alone, seconds

The test first checks itself against a small game with known changes.

The test recompiles a file when its text or a header it finds changes. For both builds it takes the
include paths and forced headers from each tree's game build command. It follows nested #include
directives with names in quotes or angle brackets, even inside conditional blocks. It does not expand
macros in include names. A change to the compile command affects every file in that build.
Both commands set __LINE__ to 0 so that lines can move.

Only the console's compiler can settle whether a function matches. Even a rewrite that produces identical
bytes on the console can produce different code here. Use tools/check.py to check those functions.

The test clears build/port/same-objects-test/differ/ before each comparison, keeps differing objects there
and removes its temporary files.
Exit status is 0 on success, 1 on a failed check and 2 if the compiler or a tree is unavailable.
"""
import argparse
import collections
import concurrent.futures
import hashlib
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "port"))
from linker.commands import base_command  # noqa: E402
from linker.common import environment, load_file, plural  # noqa: E402
from linker.names import demangle_all  # noqa: E402
import whole  # noqa: E402
import source_tree  # noqa: E402  (tools/source_tree.py, which linker puts in reach)
OUT = ROOT / "build" / "port" / "same-objects-test"
# Git's * matches across directories. Conditional includes can reach headers
# outside the include path, such as the Mac header read by game_address.h.
READ, COMMAND = ("src", "include", "port/compat", "port/platform", "port/*.h"), "port/probe.py"
MATCHING, GAME = "matching build", "game build"
# Give each function and variable its own section so that growth in one cannot shift offsets in another.
# Ignore changes to line numbers, and to the path that a file tells of itself.
COMPARE_FLAGS = ["-O0", "-ffunction-sections", "-fdata-sections", "-D__LINE__=0", '-D__FILE__=""']
INCLUDE_RE = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)[">]', re.M)
SHOWN = 12


# ---- a tree, and the files of it that a compile reads ----

class Tree:
    """One side of the comparison: a folder with the game's source, and the command its own port/probe.py gives.
    Create missing shim headers in the folder."""

    def __init__(self, root, probe_root=None):
        self.root = Path(root)
        probe = load_file(Path(probe_root or root) / COMMAND, "port_probe_of_%s" % hashlib.sha1(str(root).encode()).hexdigest()[:8])
        self.commands = {}
        for build in (MATCHING, GAME):
            # At -O0 the rounding script passes the command straight to clang.
            # Omit it so its absolute path cannot make identical trees look different.
            args = argparse.Namespace(compiler="clang", target="msvc-elf", host_headers=False, game_build=False,
                                      no_game_build=build == MATCHING, plain_floats=True, tree=self.root)
            self.commands[build] = [c for c in base_command(args, probe)[0] if c != "-fsyntax-only"] + COMPARE_FLAGS
        command = self.commands[GAME]
        self.folders = [c[2:] for c in command if c.startswith("-I")]
        self.forced = [command[i + 1] for i, c in enumerate(command) if c == "-include"]
        shims = self.root / "build" / "port" / "shim"
        shims.mkdir(parents=True, exist_ok=True)
        for name in probe.SHIM_HEADERS:
            if not (shims / name).exists():
                (shims / name).write_text("")
        self.files = {os.path.basename(path): path for path in source_tree.sources(self.root)}
        self.cache = {}

    def digest_and_includes(self, name):
        """Return the digest of the file's text and the list of files it includes.
        Return None if the file cannot be read."""
        if name not in self.cache:
            try:
                data = (self.root / name).read_bytes()
            except OSError:
                self.cache[name] = None
                return None
            found = []
            for m in INCLUDE_RE.finditer(data):
                wanted = m.group(1).decode("utf-8", "replace")
                for folder in [os.path.dirname(name)] + self.folders:
                    path = os.path.normpath(os.path.join(folder, wanted))
                    if (self.root / path).is_file():
                        found.append(path)
                        break
            self.cache[name] = hashlib.sha1(data).hexdigest(), found
        return self.cache[name]

    def reads(self, path):
        """Return the source file and its forced and nested includes as sorted (name, digest) pairs.
        Follow includes even inside conditional blocks. An unreadable file has an empty digest."""
        digests, pending = {}, [path] + self.forced
        while pending:
            here = pending.pop()
            if here in digests:
                continue
            digest, includes = self.digest_and_includes(here) or ("", ())
            digests[here] = digest
            pending.extend(includes)
        return sorted((os.path.basename(path), digest) for path, digest in digests.items())


def commit_tree(name, folder):
    """Extract the commit's compile inputs and probe.py into folder.
    Return the commit ID, or None if git cannot resolve or archive it."""
    asked = subprocess.run(["git", "rev-parse", "--verify", "--quiet", name + "^{commit}"],
                           cwd=str(ROOT), capture_output=True, text=True)
    if asked.returncode:
        return None
    packed = subprocess.run(["git", "archive", "--format=tar", asked.stdout.strip()] + list(READ) + [COMMAND],
                            cwd=str(ROOT), capture_output=True)
    if packed.returncode:
        return None
    with tarfile.open(fileobj=io.BytesIO(packed.stdout)) as tar:
        for member in tar:
            if member.isfile():
                path = folder / member.name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(tar.extractfile(member).read())
    return asked.stdout.strip()


# ---- an object ----

def parts(data):
    """Return (name, contents) pairs for one 32-bit ELF object. Two objects agree if their lists are equal.
    Keep sections in object order and append defined symbols without sections in sorted order.
    Compare REL references to named symbols by name and offset. For a reference to a section or an unnamed
    symbol, use the contents of the target string or mergeable constant when available.
    Skip the string and mergeable sections themselves."""
    elf = whole.Elf(data)
    symbols_in = collections.defaultdict(list)
    references_in = collections.defaultdict(list)
    loose = []
    for name, symbol in elf.named_symbols():
        if symbol.type in (whole.ELF_SECTION, whole.ELF_FILE) or not name:
            continue
        if 0 < symbol.section < elf.count:
            symbols_in[symbol.section].append((symbol.value, name, symbol.size, symbol.info))
        elif symbol.section:                                     # memory without a section of its own, or a plain number
            loose.append((name, (symbol.section, symbol.value, symbol.size, symbol.info)))

    def leads_to(index, added):
        """Identify a target by name or contents, falling back to section and offset."""
        symbol, name = elf.symbols[index], elf.names[index]
        if symbol.type != whole.ELF_SECTION and name:
            return name, added
        section, at = elf.sections[symbol.section], symbol.value + added
        if section.flags & whole.ELF_STRINGS:
            return "a string", whole.elf_string(data, section, at).decode("utf-8", "replace") if at < section.length else at
        if section.flags & whole.ELF_MERGE:
            return "a constant", bytes(elf.body(section)[at:at + max(section.entry, 1)])
        first = min((n for v, n, _, _ in symbols_in[symbol.section] if v == 0), default=elf.titles[symbol.section])
        return first, at

    for table in elf.sections:
        if table.kind == whole.ELF_REFERENCES and elf.has(table.of):
            for at, index, kind, added in elf.references(table):
                references_in[table.of].append((at, kind, leads_to(index, added)))

    # Compare section bytes and references separately, treating each reference as four bytes.
    got = []
    for i, section in enumerate(elf.sections):
        if not elf.has(i) or section.flags & (whole.ELF_MERGE | whole.ELF_STRINGS):
            continue
        if elf.titles[i].startswith(".llvm") or not section.length and not symbols_in[i]:
            continue
        code = bytearray(elf.body(section))
        for at, _, _ in references_in[i]:
            code[at:at + 4] = bytes(4)
        symbols = sorted(symbols_in[i])
        got.append((symbols[0][1] if symbols else elf.titles[i],
                    (section.kind, section.flags, section.alignment, section.length,
                     bytes(code), tuple(sorted(references_in[i], key=repr)), tuple(symbols))))
    return got + sorted(loose)


def differences(before, after):
    """Return a list of (change, name) pairs for the two objects.
    "another" means the name occurs in both objects with different contents.
    "new" and "gone" mean the name occurs only after or only before the change.
    Return [("order", "")] if only the order changes, or an empty list if the objects agree."""
    old, new = collections.defaultdict(list), collections.defaultdict(list)
    for side, all_ in ((old, before), (new, after)):
        for name, what in all_:
            side[name].append(what)
    before_names = [name for name, _ in before]
    after_names = [name for name, _ in after]
    changes = []
    for name in dict.fromkeys(after_names + before_names):
        if old.get(name) == new.get(name):
            continue
        if name not in old:
            change = "new"
        elif name not in new:
            change = "gone"
        else:
            change = "another"
        changes.append((change, name))
    if not changes and before_names != after_names:
        return [("order", "")]
    return changes


# ---- the comparison ----

Found = collections.namedtuple("Found", "changed only differ broken")


def object_path(folder, name):
    """Return the path of a source file's object in one side of the comparison."""
    return folder / (Path(name).stem + ".o")


def compile_one(tree, build, name, objects):
    """(the object's parts, None), or (None, the first error line or a message with the exit status)"""
    path = object_path(objects, name)
    q = subprocess.run(tree.commands[build] + ["-c", "-o", str(path), name], cwd=str(tree.root), env=environment(), capture_output=True,
                       text=True, errors="replace")
    if q.returncode:
        path.unlink(missing_ok=True)
        return None, next((line for line in q.stderr.splitlines() if "error:" in line), "clang++ ended with %d" % q.returncode)
    return parts(path.read_bytes()), None


def compare(without, with_, builds, out, jobs):
    """Compile affected files in both trees and compare their objects for each build.
    without is the tree without the change and with_ is the tree with it.
    Objects that differ stay in out. The others are deleted.
    A file is the same in both trees by its name, whatever folder it is in.
    Each Found record lists files recompiled (changed) and files in just one tree (only).
    differ maps files to object differences. broken gives the failure for files compiling in just one tree.
    A file that fails to compile in both trees appears in neither differ nor broken."""
    both = [(without.files[name], path) for name, path in with_.files.items() if name in without.files]
    only = sorted(path for one, other in ((without, with_), (with_, without)) for name, path in one.files.items()
                  if name not in other.files)
    files_with_changed_inputs = [(was, now) for was, now in both if without.reads(was) != with_.reads(now)]
    got = {}
    for build in builds:
        changed = both if without.commands[build] != with_.commands[build] else files_with_changed_inputs
        folders = [out / build.split()[0] / side for side in ("without", "with")]
        for folder in folders:
            folder.mkdir(parents=True, exist_ok=True)
        with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
            made = [[pool.submit(compile_one, tree, build, path, folder)
                     for tree, path, folder in zip((without, with_), paths, folders)] for paths in changed]
            differ, broken = {}, {}
            for (_, name), (old, new) in zip(changed, made):
                (before, error_before), (after, error_after) = old.result(), new.result()
                if (error_before is None) != (error_after is None):
                    broken[name] = "no longer compiles: %s" % error_after if error_after else "compiles now, and did not: %s" % error_before
                elif before is not None:
                    changes = differences(before, after)
                    if changes:
                        differ[name] = changes
                if name not in differ:
                    for folder in folders:
                        object_path(folder, name).unlink(missing_ok=True)
        got[build] = Found(changed, only, differ, broken)
    return got


WORDS = {"another": "is another one", "new": "is new", "gone": "is gone"}


def build_report_lines(build, found):
    """Return the summary and differences for one build."""
    count, different = len(found.changed), len(found.differ)
    summary = ["%d file%s recompiled" % (count, plural(count))]
    if different:
        summary.append("%d %s" % (different, plural(different, "object differs", "objects differ")))
    if found.only or found.broken:
        unmatched = len(found.only) + len(found.broken)
        summary.append("%d file%s could not be compared" % (unmatched, plural(unmatched)))
    elif not different:
        summary.append("every object is the same")
    lines = ["%s: %s" % (build, ", ".join(summary))]
    lines += ["  %s is in one of the two trees only" % name for name in found.only]
    lines += ["  %s %s" % item for item in sorted(found.broken.items())]
    shown = demangle_all(sorted({name for rows in found.differ.values() for _, name in rows if name.startswith("?")}))
    for name, rows in sorted(found.differ.items()):
        # a function's own table (a switch's) goes with the function
        changed_parts = {part for _, part in rows}
        rows = [(how, part) for how, part in rows if not (part.startswith(".") and part.split(".", 2)[-1] in changed_parts)]
        if rows[0][0] == "order":
            lines.append("  %s: the same functions and variables, in another order" % name)
            continue
        for how, part in rows[:SHOWN]:
            lines.append("  %s: %s %s" % (name, shown.get(part, part), WORDS[how]))
        if len(rows) > SHOWN:
            lines.append("  %s: and %d more" % (name, len(rows) - SHOWN))
    return lines


def right(build, found, game_too):
    """Return whether this build passes, allowing game object differences unless --game-too was given."""
    return not (found.broken or found.only or found.differ and (build == MATCHING or game_too))


def report_build(build, found, game_too):
    """Print the result and details for one build and return whether it passed."""
    good = right(build, found, game_too)
    lines = build_report_lines(build, found)
    if not good and build == MATCHING and found.differ:
        lines.append("  a change that only writes the code another way may match all the same: tools/check.py on these files says")
    print("%s %s" % ("ok  " if good else "FAIL", lines[0]))
    for line in lines[1:]:
        print(line)
    return good


# ---- the test of the test: a made-up game, and one change of each kind ----

HEADER = "struct made_up { float a, b; };\nextern int made_up_count;\nint made_up_other(int value);\n"
WORD_FUNCTION = "const char *made_up_word(int which) { return made_up_words[which & 1]; }\n"
SOURCE = """#include "made_up.h"
int made_up_count = 3;
static const char *const made_up_words[] = {"one", "two"};
// a comment
static float made_up_part(float a, float b) { return a - b; }
float made_up_sum(made_up *it, float c) { return (it->a - it->b) * c + made_up_part(c, 2.5f); }
""" + WORD_FUNCTION + "int made_up_line(void) { return made_up_other(__LINE__); }\n"
OTHER = '#include "made_up.h"\nint made_up_other(int value) { return value + made_up_count; }\n'
ALONE = "int made_up_alone(void) { return 7; }\n"
PLAIN = {"include/made_up.h": HEADER, "src/a.cpp": SOURCE, "src/b.cpp": OTHER, "src/c.cpp": ALONE}


def edit(name, old, new):
    text = PLAIN[name]
    assert text.count(old) == 1, (name, old)
    return {name: text.replace(old, new)}


SAME, A, B = {}, "src/a.cpp", "src/b.cpp"
# Each case gives a description, replacement files, expected results for the matching and game builds,
# and the number of files to recompile. An expected result maps files to sets of (change, part) pairs.
# SAME expects no differences. None accepts any object difference. "broken" and "only" test file status.
PLANTS = [
    ("nothing", {}, SAME, SAME, 0),
    ("a comment, and two lines more in front of the code", edit(A, "// a comment", "// another\n// and\n// more"), SAME, SAME, 1),
    ("a local name", edit(A, "(float a, float b) { return a - b; }", "(float x, float y) { return x - y; }"), SAME, SAME, 1),
    ("a comment in a header that two of the three files read", {"include/made_up.h": "/* more */\n" + HEADER}, SAME, SAME, 2),
    ("a line under the game build's switch", edit(A, "{ return a - b; }", "{\n#if GAME_BUILD\n\treturn b - a;\n#else\n\treturn a - b;\n#endif\n}"),
     SAME, {A: {("another", "made_up_part")}}, 1),
    ("brackets that a mark of the game build's took along", edit(A, "(it->a - it->b) * c", "it->a - it->b * c"),
     {A: {("another", "made_up_sum")}}, {A: {("another", "made_up_sum")}}, 1),
    ("a number in the code", edit(A, "2.5f", "2.25f"), {A: {("another", "made_up_sum")}}, {A: {("another", "made_up_sum")}}, 1),
    ("a variable's start value", edit(A, "count = 3", "count = 4"), {A: {("another", "made_up_count")}}, {A: {("another", "made_up_count")}}, 1),
    ("a letter of a string", edit(A, '"two"', '"twO"'), {A: {("another", "made_up_words")}}, {A: {("another", "made_up_words")}}, 1),
    # Replace the call with a read of made_up_count plus the size of the argument.
    ("a call of another function", edit(A, "return made_up_other(", "return made_up_count + sizeof("),
     {A: {("another", "made_up_line")}}, {A: {("another", "made_up_line")}}, 1),
    ("a function more", {B: OTHER + "int made_up_more(void) { return 1; }\n"}, {B: {("new", "made_up_more")}}, {B: {("new", "made_up_more")}}, 1),
    ("a function less", edit(A, WORD_FUNCTION, ""), None, None, 1),
    ("two functions in the other order", {A: SOURCE.replace(WORD_FUNCTION, "") + WORD_FUNCTION},
     {A: {("order", "")}}, {A: {("order", "")}}, 1),
    ("a member more in a header's structure", edit("include/made_up.h", "float a, b;", "float first, a, b;"),
     {A: {("another", "made_up_sum")}}, {A: {("another", "made_up_sum")}}, 2),
    ("a variable declared with another type", {"include/made_up.h": HEADER.replace("extern int", "extern long"),
                                               A: SOURCE.replace("int made_up_count", "long made_up_count")}, None, None, 2),
    ("a file that does not compile", edit(B, "return value", "return valu"), "broken", "broken", 1),
    ("a file more", {"src/d.cpp": ALONE.replace("alone", "fourth")}, "only", "only", 0),
]


def plain_name(name):
    """Return the name before the first @, without any leading question marks."""
    return name.lstrip("?").split("@")[0]


def planted(out, jobs):
    """Check that compare reports the expected effects of known changes to a made-up game.
    Return the number of failed checks, counting each change separately in each build."""
    wrong = 0

    def tree(folder, files):
        shutil.rmtree(folder, ignore_errors=True)
        for name, text in dict(PLAIN, **files).items():
            (folder / name).parent.mkdir(parents=True, exist_ok=True)
            (folder / name).write_text(text)
        (folder / "port").symlink_to(ROOT / "port")
        return Tree(folder, ROOT)
    without = tree(out / "without", {})
    for number, (what, files, matching, game, readers) in enumerate(PLANTS):
        found = compare(without, tree(out / ("with%d" % number), files), (MATCHING, GAME), out / ("objects%d" % number), jobs)
        for build, want in ((MATCHING, matching), (GAME, game)):
            got = found[build]
            differ = {f: {(how, plain_name(n)) for how, n in rows} for f, rows in got.differ.items()}
            passes = right(build, got, True)
            if want == "broken":
                good = bool(got.broken) and not passes
            elif want == "only":
                good = bool(got.only) and not passes
            elif want is None:
                good = bool(differ) and not passes
            else:
                good = differ == want and passes == (not want)
            if len(got.changed) != readers or not good:
                wrong += 1
                print("FAIL planted: %s, %s: %d files read it, differ %s, broken %s, only %s" % (
                    what, build, len(got.changed), differ, got.broken, got.only))
    print("%s planted: %d changes of a made-up game in two builds; %d told wrongly" % ("FAIL" if wrong else "ok  ", len(PLANTS), wrong))
    return wrong


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--from", dest="base", default="HEAD", metavar="COMMIT|FOLDER", help="the tree without the change (the last commit)")
    ap.add_argument("--to", dest="changed", default=str(ROOT), metavar="COMMIT|FOLDER", help="the tree with the change (this one, as it lies)")
    ap.add_argument("--game-too", action="store_true", help="the game build's objects must be the same as well")
    ap.add_argument("--jobs", type=int, default=8, help="compiles at once (8; 0: one for each processor)")
    ap.add_argument("--planted", action="store_true", help="only the test of this test")
    args = ap.parse_args()
    jobs = args.jobs if args.jobs > 0 else os.cpu_count() or 1
    if not shutil.which("clang++"):
        print("same_objects_test.py: clang++ is not installed")
        return 2
    out = OUT / str(os.getpid())
    try:
        failed = planted(out / "planted", jobs)
        if args.planted:
            return 1 if failed else 0
        sides = []
        for option, asked in (("--from", args.base), ("--to", args.changed)):
            folder, name = Path(asked).resolve(), "the tree as it lies" if asked == str(ROOT) else "the tree in %s" % asked
            if not (folder / "src").is_dir():
                folder = out / option[2:]
                commit = commit_tree(asked, folder)
                if commit is None:
                    print("same_objects_test.py: %s %s is neither a folder with the game's src nor a commit git knows here" % (option, asked))
                    return 2
                name = "commit %s" % commit[:9]
            sides.append((Tree(folder), name))
        (without, old), (with_, new) = sides
        kept = OUT / "differ"
        shutil.rmtree(kept, ignore_errors=True)
        found = compare(without, with_, (MATCHING, GAME), kept, jobs)
        print("%s against %s, %d game files" % (new, old, len(with_.files)))
        for build, got in found.items():
            if not report_build(build, got, args.game_too):
                failed += 1
        if not any(got.differ for got in found.values()):
            shutil.rmtree(kept, ignore_errors=True)
        return 1 if failed else 0
    finally:
        shutil.rmtree(out, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
