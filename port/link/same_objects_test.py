#!/usr/bin/env python3
"""port/link/same_objects_test.py: whether a change leaves every game object as it was.

The game's source is held to the console's program function by function, and the port may change it only under GAME_BUILD.
A line under that switch is meant to be nothing in the matching build, and a header of the port's or a comment to be
nothing in either. This test holds such a change to its word without the console's compiler: it compiles every game file
that reads a changed text twice, from the tree without the change and from the tree with it, by the port's compiler and
each tree's own command (port/probe.py), and compares the two objects: the code and the data of each function and
variable, what each of their addresses leads to, and the order they stand in.

    matching build    without GAME_BUILD, as the checker reads the source. Every object must be the same.
    game build        with it, as port/link.py builds the game. What differs is listed, for a change may be meant to
                      change the game; with --game-too it must be the same as well.

    python3 port/link/same_objects_test.py                   # the tree as it lies, against its last commit
    python3 port/link/same_objects_test.py --from COMMIT     # against another commit
    python3 port/link/same_objects_test.py --from FOLDER     # against another copy of the tree
    python3 port/link/same_objects_test.py --from COMMIT --to COMMIT      # two commits, the change in the second
    python3 port/link/same_objects_test.py --planted         # the check of the test alone, seconds

Before it looks at the tree it is tried on a made-up game with one change of each kind: the harmless ones must pass, and
each of the others must be found and named.

A file reads a changed text when one of the files it includes, directly or not, is another one; the rest have the same
object without a compile. The number of a line is left out of the comparison (__LINE__ is 0 in both), so lines may move.
The console's compiler has the last word, both ways. "The same" here is a good sign and no proof. And a difference here is
one there too when the change is of the kind above, a line meant for one build or a comment; but a text written another
way (a volatile taken out, assembly put into C++, a helper renamed or split) is often other code for this compiler and the
same bytes for that one, and then this test names functions that still match. tools/check.py says which.

Nothing in the tree is changed. Products go under build/port/same-objects-test/ and are deleted at the end, but for the
objects of the files that differ. Exit status 0 when all is well, 1 when an object is another one or a file no longer
compiles, 2 when there is nothing to compare with.
"""
import argparse
import collections
import concurrent.futures
import hashlib
import importlib.util
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tarfile
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "same-objects-test"
# what a game file's compile reads of the tree, and the file that has its command
READ, COMMAND = ("src", "include", "port/compat", "port/platform"), "port/probe.py"
MATCHING, GAME = "matching build", "game build"
# each function and variable in a section of its own, so that one that grows does not move the distances in the next, and no
# number of a line
COMPARED = ["-O0", "-ffunction-sections", "-fdata-sections", "-D__LINE__=0"]
INCLUDE_RE = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)[">]', re.M)
SHOWN = 12


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


link = load(ROOT / "port" / "link.py", "port_link_same_objects")


# ---- a tree, and the files of it that a compile reads ----

class Tree:
    """One side of the comparison: a folder with the game's source, and the command its own port/probe.py gives."""

    def __init__(self, root, probe_root=None):
        self.root = Path(root)
        probe = load(Path(probe_root or root) / COMMAND, "port_probe_of_%s" % hashlib.sha1(str(root).encode()).hexdigest()[:8])
        self.commands = {}
        for build in (MATCHING, GAME):
            args = argparse.Namespace(compiler="clang", target="msvc-elf", std=None, cc=None, host_headers=False, game_build=False,
                                      no_game_build=build == MATCHING)
            self.commands[build] = [c for c in link.base_command(args, probe)[0] if c != "-fsyntax-only"] + COMPARED
        command = self.commands[GAME]
        self.folders = [c[2:] for c in command if c.startswith("-I")]
        self.forced = [command[i + 1] for i, c in enumerate(command) if c == "-include"]
        shims = self.root / "build" / "port" / "shim"
        shims.mkdir(parents=True, exist_ok=True)
        for name in getattr(probe, "SHIM_HEADERS", link.FALLBACK_SHIM_HEADERS):
            if not (shims / name).exists():
                (shims / name).write_text("")
        self.files = sorted("src/" + p.name for p in (self.root / "src").glob("*.cpp"))
        self.read, self.whole = {}, {}

    def text(self, name):
        """(the digest of a file's text, the files it includes), or None where there is no such file"""
        if name not in self.read:
            try:
                data = (self.root / name).read_bytes()
            except OSError:
                self.read[name] = None
                return None
            found = []
            for m in INCLUDE_RE.finditer(data):
                wanted = m.group(1).decode("utf-8", "replace")
                for folder in [os.path.dirname(name)] + self.folders:
                    path = os.path.normpath(os.path.join(folder, wanted))
                    if (self.root / path).is_file():
                        found.append(path)
                        break
            self.read[name] = hashlib.sha1(data).hexdigest(), found
        return self.read[name]

    def reads(self, name):
        """{every file of the tree the compile of a file may read: its text's digest}, whatever stands in front of the line
        that includes it"""
        got, open_ = {}, [name] + self.forced
        while open_:
            here = open_.pop()
            if here not in got:
                read = self.text(here)
                got[here] = read and read[0]
                open_ += read[1] if read else []
        return got


def commit_tree(name, folder):
    """The files a compile reads as a commit has them, in a folder; the commit's own name, or None where git has none."""
    asked = subprocess.run(["git", "rev-parse", "--verify", "--quiet", name + "^{commit}"], cwd=str(ROOT), capture_output=True, text=True)
    if asked.returncode:
        return None
    packed = subprocess.run(["git", "archive", "--format=tar", asked.stdout.strip()] + list(READ) + [COMMAND], cwd=str(ROOT),
                            capture_output=True)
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
    """[(a part's name, what it is)] of a 32-bit ELF object, in the object's order: a function or a variable with its code or
    its start values, each address in it given as what it leads to. A constant and a string stand where they are used."""
    table, = struct.unpack_from("<I", data, 32)
    count, names = struct.unpack_from("<HH", data, 48)
    heads = [struct.unpack_from("<10I", data, table + 40 * i) for i in range(count)]

    def text(at):
        return data[at:data.index(b"\0", at)].decode("utf-8", "replace")

    def body(head):
        return data[head[4]:head[4] + head[5]] if head[1] != 8 else b""
    symtab = next(h for h in heads if h[1] == 2)
    symbols = [(text(heads[symtab[6]][4] + name), value, size, info, section)
               for name, value, size, info, _, section in struct.iter_unpack("<IIIBBH", body(symtab))]
    titles = [text(heads[names][4] + h[0]) for h in heads]
    held, fields, loose = collections.defaultdict(list), collections.defaultdict(list), []
    for name, value, size, info, section in symbols:
        if info & 15 in (3, 4) or not name:
            continue
        if 0 < section < count:
            held[section].append((value, name, size, info))
        elif section:                                            # memory without a section of its own, or a plain number
            loose.append((name, (section, value, size, info)))

    def leads_to(symbol, added):
        name, value, _, info, section = symbols[symbol]
        if info & 15 != 3 and name:
            return name, added
        head, at = heads[section], value + added
        if head[2] & 0x20:                                       # strings the linker may join
            return "a string", text(head[4] + at) if at < head[5] else at
        if head[2] & 0x10:                                       # constants the linker may join
            return "a constant", bytes(body(head)[at:at + max(head[9], 1)])
        first = min((n for v, n, _, _ in held[section] if v == 0), default=titles[section])
        return first, at
    for head in heads:
        if head[1] == 9 and heads[head[7]][2] & 2:
            raw = body(heads[head[7]])
            for at, info in struct.iter_unpack("<II", body(head)):
                added, = struct.unpack_from("<i", raw, at)
                fields[head[7]].append((at, info & 255, leads_to(info >> 8, added)))
    got = []
    for i, head in enumerate(heads):
        if not head[2] & 2 or head[2] & 0x30 or titles[i].startswith(".llvm") or not head[5] and not held[i]:
            continue
        code = bytearray(body(head))
        for at, _, _ in fields[i]:
            code[at:at + 4] = bytes(4)
        mine = sorted(held[i])
        got.append((mine[0][1] if mine else titles[i],
                    (head[1], head[2], head[8], head[5], bytes(code), tuple(sorted(fields[i], key=repr)), tuple(mine))))
    return got + sorted(loose)


def differences(before, after):
    """[(how, a part's name)] of two objects' parts: "another", "new", "gone", or one ("order", "") for the same parts in
    another order"""
    old, new = collections.defaultdict(list), collections.defaultdict(list)
    for side, all_ in ((old, before), (new, after)):
        for name, what in all_:
            side[name].append(what)
    got = [("another" if name in old and name in new else "gone" if name in old else "new", name)
           for name in dict.fromkeys([n for n, _ in after] + [n for n, _ in before]) if old.get(name) != new.get(name)]
    return got or ([("order", "")] if [n for n, _ in before] != [n for n, _ in after] else [])


# ---- the comparison ----

Found = collections.namedtuple("Found", "changed only differ broken")


def compile_one(tree, build, name, objects):
    """(the object's parts, None), or (None, the compiler's first error)"""
    path = objects / (re.sub(r"\W", "_", name) + ".o")
    q = subprocess.run(tree.commands[build] + ["-c", "-o", str(path), name], cwd=str(tree.root), env=link.ENV, capture_output=True,
                       text=True, errors="replace")
    if q.returncode:
        path.unlink(missing_ok=True)
        return None, next((line for line in q.stderr.splitlines() if "error:" in line), "clang++ ended with %d" % q.returncode)
    return parts(path.read_bytes()), None


def compare(without, with_, builds, out, jobs):
    """{build: Found}: changed, the files that read a changed text; only, those one tree alone has; differ, {file:
    differences}; broken, {file: the first error} of those the change keeps from compiling (or lets compile)."""
    both = [f for f in with_.files if f in set(without.files)]
    only = sorted(set(with_.files) ^ set(without.files))
    other_text = [f for f in both if without.reads(f) != with_.reads(f)]
    got = {}
    for build in builds:
        changed = both if without.commands[build] != with_.commands[build] else other_text
        folders = [out / build.split()[0] / side for side in ("without", "with")]
        for folder in folders:
            folder.mkdir(parents=True, exist_ok=True)
        with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
            made = [[pool.submit(compile_one, tree, build, f, folder) for tree, folder in zip((without, with_), folders)] for f in changed]
            differ, broken = {}, {}
            for name, (old, new) in zip(changed, made):
                (before, error_before), (after, error_after) = old.result(), new.result()
                if (error_before is None) != (error_after is None):
                    broken[name] = "no longer compiles: %s" % error_after if error_after else "compiles now, and did not: %s" % error_before
                elif before is not None and differences(before, after):
                    differ[name] = differences(before, after)
                if name not in differ:
                    for folder in folders:
                        (folder / (re.sub(r"\W", "_", name) + ".o")).unlink(missing_ok=True)
        got[build] = Found(changed, only, differ, broken)
    return got


WORDS = {"another": "is another one", "new": "is new", "gone": "is gone"}


def told(build, found):
    """the lines about one build"""
    lines = ["%s: %d files read a changed text; %s" % (build, len(found.changed), "every object is the same"
             if not (found.differ or found.broken or found.only) else "%d objects are not the same" % len(found.differ))]
    lines += ["  %s is in one of the two trees only" % name for name in found.only]
    lines += ["  %s %s" % item for item in sorted(found.broken.items())]
    shown = link.demangle_all(sorted({name for rows in found.differ.values() for _, name in rows if name.startswith("?")}))
    for name, rows in sorted(found.differ.items()):
        # a function's own table (a switch's) goes with the function
        rows = [(how, part) for how, part in rows if not (part.startswith(".") and part.split(".", 2)[-1] in {p for _, p in rows})]
        if rows[0][0] == "order":
            lines.append("  %s: the same functions and variables, in another order" % name)
            continue
        for how, part in rows[:SHOWN]:
            lines.append("  %s: %s %s" % (name, shown.get(part, part), WORDS[how]))
        if len(rows) > SHOWN:
            lines.append("  %s: and %d more" % (name, len(rows) - SHOWN))
    return lines


def right(build, found, game_too):
    return not (found.broken or found.only or found.differ and (build == MATCHING or game_too))


# ---- the test of the test: a made-up game, and one change of each kind ----

HEADER = "struct made_up { float a, b; };\nextern int made_up_count;\nint made_up_other(int value);\n"
SOURCE = """#include "made_up.h"
int made_up_count = 3;
static const char *const made_up_words[] = {"one", "two"};
// a comment
static float made_up_part(float a, float b) { return a - b; }
float made_up_sum(made_up *it, float c) { return (it->a - it->b) * c + made_up_part(c, 2.5f); }
const char *made_up_word(int which) { return made_up_words[which & 1]; }
int made_up_line(void) { return made_up_other(__LINE__); }
"""
OTHER = '#include "made_up.h"\nint made_up_other(int value) { return value + made_up_count; }\n'
ALONE = "int made_up_alone(void) { return 7; }\n"
PLAIN = {"include/made_up.h": HEADER, "src/a.cpp": SOURCE, "src/b.cpp": OTHER, "src/c.cpp": ALONE}


def edit(name, old, new):
    text = PLAIN[name]
    assert text.count(old) == 1, (name, old)
    return {name: text.replace(old, new)}


SAME, A, B = {}, "src/a.cpp", "src/b.cpp"
# (what is changed; the files; what must differ in the matching build, {file: {(how, a part)}}, and in the game build; how many
# files read a changed text)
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
    ("a call of another function", edit(A, "return made_up_other(", "return made_up_count + sizeof("),
     {A: {("another", "made_up_line")}}, {A: {("another", "made_up_line")}}, 1),
    ("a function more", {B: OTHER + "int made_up_more(void) { return 1; }\n"}, {B: {("new", "made_up_more")}}, {B: {("new", "made_up_more")}}, 1),
    ("a function less", edit(A, SOURCE.splitlines(True)[6], ""), None, None, 1),
    ("two functions in the other order", {A: SOURCE.replace(SOURCE.splitlines(True)[6], "") + SOURCE.splitlines(True)[6]},
     {A: {("order", "")}}, {A: {("order", "")}}, 1),
    ("a member more in a header's structure", edit("include/made_up.h", "float a, b;", "float first, a, b;"),
     {A: {("another", "made_up_sum")}}, {A: {("another", "made_up_sum")}}, 2),
    ("a variable declared with another type", {"include/made_up.h": HEADER.replace("extern int", "extern long"),
                                               A: SOURCE.replace("int made_up_count", "long made_up_count")}, None, None, 2),
    ("a file that does not compile", edit(B, "return value", "return valu"), "broken", "broken", 1),
    ("a file more", {"src/d.cpp": ALONE.replace("alone", "fourth")}, "only", "only", 0),
]


def plain_name(name):
    """a decorated name's own word"""
    return name.lstrip("?").split("@")[0]


def planted(out, jobs):
    """How many of the made-up changes are not told rightly."""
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
            good = len(got.changed) == readers and (
                bool(got.broken) and not passes if want == "broken" else bool(got.only) and not passes if want == "only" else
                bool(differ) and not passes if want is None else differ == want and passes == (not want))
            if not good:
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
            good = right(build, got, args.game_too)
            failed += not good
            lines = told(build, got)
            if not good and build == MATCHING and got.differ:
                lines.append("  a change that only writes the code another way may match all the same: tools/check.py on these files says")
            print("%s %s" % ("ok  " if good else "FAIL", lines[0]))
            print("\n".join(lines[1:]) + "\n" * bool(lines[1:]), end="")
        if not any(got.differ for got in found.values()):
            shutil.rmtree(kept, ignore_errors=True)
        return 1 if failed else 0
    finally:
        shutil.rmtree(out, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
