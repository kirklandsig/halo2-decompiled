#!/usr/bin/env python3
"""port/compat/same_code.py: whether the game's source still makes the same program for the port as an earlier commit's.

    python3 port/compat/same_code.py COMMIT
    python3 port/compat/same_code.py COMMIT --files src/weapons.cpp
    python3 port/compat/same_code.py COMMIT --this-port --name g_old=g_new

For work that is meant to change no behaviour: new names, a macro written out, a `volatile` or an assembly block taken
out. The console's checker shows that such work kept the console's code, but it never sees what the source has under
GAME_BUILD, and another compiler may take a line differently that made no difference to the console's.

It builds every game file twice with the port's compiler and the player's flags, from COMMIT and from this checkout,
each with its own port/compat and port/platform, and compares each function's machine code and what it refers to. Names
are carried over by docs/RENAMES.tsv and by both sides' config/globals.csv, and a name that neither has is known by its
code. The names of types in a signature are left out, texts are compared by their letters, and the line numbers that
__assume(0) reports count as equal. A file is left out when nothing but comments changed in it and in the headers that
it reaches: its code cannot be other code. --all takes those too. It needs git and clang, and about two minutes for
every file; its files are in build/port/same-code/.

A small program of its own comes first: two renamed ones must come out the same, and four changed ones must not. The exit
status is 0 when nothing differs, 1 when something does: read each function named, since other code need not be other
behaviour.

--this-port builds COMMIT's source with this checkout's port/ too, so that only the game's source is compared, where the
port's own headers have changed as well. --name carries over a name that the two lists do not have."""

import argparse
import collections
import concurrent.futures
import csv
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "same-code"
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
# included after compat/msvc.h: what __assume(0) and the game's random numbers say of their place
NO_PLACES = '#undef __LINE__\n#define __LINE__ 0\n#undef __FILE__\n#define __FILE__ ""\n#define __FUNCTION__ ""\n'


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Names:
    """Old names to new ones, inside the compiler's decorated names too."""

    def __init__(self, rows, variables, variables_before=()):
        self.new = {old: new for kind, old, new in rows if kind == "identifier"}
        self.files = {Path(old).name: Path(new).name for kind, old, new in rows if kind == "file"}
        named = dict(variables)
        for address, name in named.items():
            self.new["g_" + address] = self.new["g_" + address.lstrip("0")] = name
        # (a variable that had a name before is known by its address: the list of names has it by no other)
        self.new.update({name: named[address] for address, name in variables_before if named.get(address, name) != name})

    def word(self, word):
        for _ in range(4):  # a name may have been changed more than once
            if self.new.get(word, word) == word:
                break
            word = self.new[word]
        return word

    def decorated(self, name):
        def one(match):
            word = match[0]
            # the letters in front of a type's name (PAU, _NPBV, a table of functions' _7) run into it
            for i in range(min(len(word), 12)):
                if self.word(word[i:]) != word[i:]:
                    return word[:i] + self.word(word[i:])
            return word
        if name.startswith("_GLOBAL__sub_I_"):
            return name[:15] + self.files.get(name[15:], name[15:])
        member = re.match(r"\?(\w+)@(\w+)@@", name)
        if member:  # the list has a class's function as CLASS::FUNCTION, by the class's old name or its new one
            listed = {self.word("%s::%s" % (type_name, member[1])).rpartition("::")[2]
                      for type_name in (member[2], self.word(member[2]))} - {member[1]}
            name = "?" + (listed.pop() if listed else member[1]) + name[member.end(1):]
        # a function's or a variable's own name has no such letters: "press_key" is not "press_" and the name "key"
        end = name.find("@@") if re.match(r"\?\w", name) else 0
        return WORD.sub(lambda match: self.word(match[0]), name[:end]) + WORD.sub(one, name[end:])


def plain(name):
    """A decorated name without the names of the types in its signature."""
    end = name.find("@@") if name.startswith("?") else -1
    return name if end < 0 else name[:end + 2] + re.sub(r"([UVT]|W4)\w+@@", r"\1*@@", name[end + 2:])


def functions(path, rename):
    """{name: what it is made of} for each function and table of an ELF object: its bytes, and each place that refers to
    something with the name of that thing."""
    data = path.read_bytes()
    table, = struct.unpack_from("<I", data, 32)
    count, = struct.unpack_from("<H", data, 48)
    sections = [struct.unpack_from("<IIIIIIIIII", data, table + 40 * i) for i in range(count)]
    symbol_table = next((s for s in sections if s[1] == 2), None)
    if not symbol_table:
        return {}

    def text(at):
        return data[at:data.index(b"\0", at)].decode("latin1")

    def content(section, offset, size):
        return b"" if sections[section][1] == 8 else data[sections[section][4] + offset:sections[section][4] + offset + size]

    strings, symbols, refers = sections[symbol_table[6]][4], [], collections.defaultdict(list)
    for i in range(symbol_table[5] // 16):
        name, value, size, info, _, section = struct.unpack_from("<IIIBBH", data, symbol_table[4] + 16 * i)
        symbols.append((text(strings + name), value, size, info & 15, section))
    for s in sections:
        if s[1] == 9:  # places to be filled in, for section s[7]
            for i in range(s[5] // 8):
                offset, info = struct.unpack_from("<II", data, s[4] + 8 * i)
                refers[s[7]].append((offset, info & 255, info >> 8))
    out = {}
    for name, start, size, kind, section in symbols:
        if kind not in (1, 2) or not size or not 0 < section < 0xff00 or name.startswith("??_C@"):
            continue
        code, places = bytearray(content(section, start, size)), []
        for offset, how, index in sorted(refers[section]):
            at = offset - start
            if not 0 <= at < size:
                continue
            target, value, length, target_kind, target_section = symbols[index]
            added, = struct.unpack_from("<i", code, at) if at + 4 <= len(code) else (0,)
            if target.startswith("??_C@") and 0 < target_section < 0xff00:
                target = content(target_section, value, length)
            elif target_kind == 3:  # a constant with no name, by what it holds; a jump by where it goes
                code[at:at + 4] = bytes(4)
                executable = sections[target_section][2] & 4
                target = added - start if executable else content(target_section, added, 16)
                added = 0
            else:
                target = plain(rename(target))
            places.append((at, how, target, added))
        out[plain(rename(name))] = bytes(code), size, tuple(places)
    return out


def objects(tree, probe, sources, folder, jobs, defines=()):
    """Each source of TREE as an object of the player's build, in FOLDER; stops when one does not compile."""
    folder.mkdir(parents=True)
    places = Path("build/port/places.h")    # (under the same name in each tree: kept_objects.py goes by the command's words)
    (tree / places).parent.mkdir(parents=True, exist_ok=True)
    (tree / places).write_text(NO_PLACES)
    args = load("probe", ROOT / "port" / "probe.py").settings()   # (an earlier commit's own may have none)
    flags = load("link", ROOT / "port" / "link.py").GAME_OPT_FLAGS["clang"]

    def one(source):
        command = [c for c in probe.command(args, source, folder) if c != "-fsyntax-only"]
        made = folder / (re.sub(r"\W", "_", source) + ".o")
        done = subprocess.run(command[:-1] + ["-include", str(places), "-O2"] + flags + list(defines) +
                              ["-Wno-builtin-macro-redefined", "-c", "-o", str(made), source],
                              cwd=tree, capture_output=True, text=True, errors="replace")
        return made if not done.returncode else sys.exit("%s in %s does not compile:\n%s" % (source, tree, done.stderr[-1500:]))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        return list(pool.map(one, sources))


def without_comments(text):
    """A source's TEXT with each comment as a space, no empty line and no indentation."""
    text = re.sub(rb'//[^\n]*|/\*.*?\*/|("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')', lambda found: found[1] or b" ",
                  text, flags=re.S)
    return b"\n".join(line.strip() for line in text.splitlines() if line.strip())


def texts(tree):
    """{path: text} of the files that a game file's code can come from: the game's and the port's headers and sources."""
    return {str(p.relative_to(tree)): without_comments(p.read_bytes())
            for folder in ("src", "include", "port/compat", "port/platform")
            for p in (tree / folder).rglob("*") if p.suffix in (".h", ".cpp", ".c", ".inl")}


def how_built(tree):
    """What every file's compile depends on: the port's headers for the game, its rules for floats and the options."""
    port = tree / "port"
    kinds = ("probe.py", "link.py", "compat/*.h", "compat/float_*", "platform/*.h")
    return {str(p.relative_to(port)): p.read_bytes() for kind in kinds for p in port.glob(kind)}


def changed_files(tree, sources):
    """Those of the checkout's SOURCES that may make other code than in TREE: a changed one, and one that reaches a
    changed header, comments aside. A header counts by its name alone, wherever it lies: rather a file too many than
    one too few."""
    if how_built(tree) != how_built(ROOT):
        return sources
    old, new = texts(tree), texts(ROOT)
    changed = {Path(p).name for p in set(old) | set(new) if old.get(p) != new.get(p)}
    includes = collections.defaultdict(set)     # {a header's name: the names of the files that include it}
    for path, text in [*old.items(), *new.items()]:
        for header in re.findall(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)', text, re.M):
            includes[Path(header.decode()).name].add(Path(path).name)
    left = list(changed)
    while left:
        come = includes[left.pop()] - changed
        changed |= come
        left += come
    return [f for f in sources if Path(f).name in changed]


def by_code(side, single):
    """SIDE's functions with each name of SINGLE, those that the other side lacks, replaced by the code it stands for."""
    def replaced(name, stands_for):
        return frozenset((code, size, tuple((at, how, stands_for.get(target, target), added)
                                            for at, how, target, added in places)) for code, size, places in side[name])
    unnamed = dict.fromkeys(single, "a name that the other side lacks")
    codes = {name: replaced(name, unnamed) for name in single}
    return {name: codes[name] if name in single else replaced(name, codes) for name in side}


def compare(old, new, names):
    """Two lists of objects as (how many names are in both, those of them that differ, those in one only, how many have
    the same code under a new name that the lists of renames lack, as a class's members do)."""
    before, after = collections.defaultdict(set), collections.defaultdict(set)
    where = {}
    for made, side, rename in [(o, before, names.decorated) for o in old] + [(o, after, lambda n: n) for o in new]:
        for name, what in functions(made, rename).items():
            side[name].add(what)
            where[name] = made.stem
    both, gone, come = set(before) & set(after), set(before) - set(after), set(after) - set(before)
    before, after = by_code(before, gone), by_code(after, come)
    differ = [n for n in both if before[n] != after[n]]
    had, have = (collections.Counter(side[n] for n in single) for side, single in ((before, gone), (after, come)))
    renamed, single = had & have, []
    for side, names_there in ((before, gone), (after, come)):
        left = collections.Counter(renamed)
        for name in sorted(names_there):
            if left[side[name]]:
                left[side[name]] -= 1
            else:
                single.append(name)
    return len(both), *(sorted((where[n], n) for n in found) for found in (differ, single)), sum(renamed.values())


SMALL = """
long g_%(variable)s, g_another;
struct s_%(type)s { long a, b; long %(member)s(); };
long s_%(type)s::%(member)s() { return a - b; }
long read_points(void) { return g_another; }
long %(function)s(s_%(type)s const *it) { __assume(it != 0); return it->a * %(number)s + g_%(used)s; }
char const *%(function)s_name(void) { return "%(text)s"; }
"""


def check_itself(probe, jobs):
    first = dict(variable="points", type="1a2b3c", member="v1", function="function_1a2b3c", number="3", used="points", text="a name")
    renamed = dict(first, variable="score", type="player", member="lead", function="player_score", used="score")
    names = Names([("identifier", "function_1a2b3c", "player_score"), ("identifier", "function_1a2b3c_name", "player_score_name"),
                   ("identifier", "s_1a2b3c", "s_player"), ("identifier", "s_1a2b3c::v1", "s_player::lead"),
                   ("identifier", "points", "marks")],
                  [("00401000", "g_score")], [("00401000", "g_points")])
    unlisted = dict(renamed, function="player_points")
    # (each with how many functions differ, and how many are in one of the two only)
    cases = [("new names alone", renamed, 0, 0), ("another number", dict(renamed, number="5"), 1, 0),
             ("another variable", dict(renamed, used="another"), 1, 0), ("another text", dict(renamed, text="a nome"), 1, 0),
             ("a name on no list", unlisted, 0, 0), ("such a name and another number", dict(unlisted, number="5"), 0, 2)]
    folder, right = OUT / "itself", True
    made = {}
    for i, words in enumerate([first] + [case[1] for case in cases]):
        source = folder / str(i) / "small.cpp"
        source.parent.mkdir(parents=True)
        source.write_text("\n" * i + SMALL % words)
        made[i] = objects(ROOT, probe, [str(source)], folder / ("made%d" % i), jobs)
    for i, (what, _, other, alone) in enumerate(cases, 1):
        both, differ, single, named_anew = compare(made[0], made[i], names)
        good = both + named_anew + alone // 2 >= 6 and (len(differ), len(single)) == (other, alone)
        right &= good
        print("%s: %s: %d differ, %d in one only, %d the same" %
              ("ok" if good else "FAIL", what, len(differ), len(single), both + named_anew - len(differ)))
    return right


def variables(text):
    """[(address, name)] of a config/globals.csv."""
    return [(row["address"], row["name"]) for row in csv.DictReader(text.splitlines())]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("commit", help="the commit to compare with")
    ap.add_argument("--files", nargs="+", help="only these files of this checkout (default: every game file)")
    ap.add_argument("--all", action="store_true", help="also the files that cannot have changed")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (default 6)")
    ap.add_argument("--this-port", action="store_true", help="build COMMIT's source with this checkout's port/ too")
    ap.add_argument("--name", action="append", default=[], metavar="OLD=NEW", help="a name that changed and that neither "
                    "docs/RENAMES.tsv nor config/globals.csv has")
    args = ap.parse_args()
    sys.dont_write_bytecode = True
    os.chdir(ROOT)
    shutil.rmtree(OUT, ignore_errors=True)
    probe = load("probe", ROOT / "port" / "probe.py")
    if not check_itself(probe, args.jobs):
        return 1
    tree = OUT / "before"
    tree.mkdir()
    archive = subprocess.run(["git", "archive", args.commit, "src", "include"] + ([] if args.this_port else ["port"]),
                             capture_output=True)
    if archive.returncode:
        sys.exit(archive.stderr.decode(errors="replace"))
    subprocess.run(["tar", "x", "-C", str(tree)], input=archive.stdout, check=True)
    if args.this_port:
        (tree / "port").symlink_to(ROOT / "port")
    # (only what COMMIT's own list lacks: a name that was given up and taken again later would be carried on twice)
    listed = subprocess.run(["git", "show", args.commit + ":docs/RENAMES.tsv"], capture_output=True, encoding="utf-8").stdout
    listed = set(listed.splitlines())
    lines = Path("docs/RENAMES.tsv").read_text(encoding="utf-8").splitlines()[1:]
    rows = [line.split("\t")[:3] for line in lines if line not in listed]
    before = subprocess.run(["git", "show", args.commit + ":config/globals.csv"], capture_output=True, text=True).stdout
    names = Names(rows, variables(Path("config/globals.csv").read_text(encoding="utf-8")), variables(before))
    for given in args.name:
        old, _, new = given.partition("=")
        if not old or not new:
            ap.error("--name takes OLD=NEW, not %s" % given)
        names.new[old] = new
    now = sorted(args.files or map(str, Path("src").glob("*.cpp")))
    was = sorted(str(p.relative_to(tree)) for p in (tree / "src").glob("*.cpp"))
    if not args.files and not args.all:
        every, now = now, changed_files(tree, now)
        same = set(every) - set(now)
        was = [f for f in was if f not in same]
        print("%d of %d files compared; in the others nothing changed but comments" % (len(now), len(every)))
    if args.files:
        back = {}
        for kind, old, new in rows:
            back.setdefault(new, old)
        was = sorted({f if (tree / f).exists() else back.get(f, f) for f in now})
    old_probe = load("old_probe", tree / "port" / "probe.py")
    both, differ, single, named_anew = compare(objects(tree, old_probe, was, OUT / "old", args.jobs),
                                               objects(ROOT, probe, now, OUT / "new", args.jobs), names)
    for file, name in differ:
        print("differs: %s: %s" % (file.replace("src_", "", 1).replace("_cpp", ".cpp"), name))
    for file, name in single:
        print("in one only: %s: %s" % (file.replace("src_", "", 1).replace("_cpp", ".cpp"), name))
    print("same code: %d functions and tables in both, %d differ, %d in one only; %d more have a new name and the same code" %
          (both, len(differ), len(single), named_anew))
    return 1 if differ or single else 0


if __name__ == "__main__":
    sys.exit(main())
