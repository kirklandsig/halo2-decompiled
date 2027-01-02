#!/usr/bin/env python3
"""port/compat/same_code.py: whether the game's source still makes the same program for the port as an earlier commit's.

    python3 port/compat/same_code.py COMMIT
    python3 port/compat/same_code.py COMMIT --files src/weapons/weapons.cpp
    python3 port/compat/same_code.py COMMIT --this-port --name g_old=g_new

For work that is meant to change no behavior: new names, a macro written out, a `volatile` or an assembly block taken
out. The console's checker shows that such work kept the console's code, but it never sees what the source has under
GAME_BUILD, and another compiler may take a line differently that made no difference to the console's.

It builds the selected game files with the port's compiler and the player's flags, from COMMIT and from this checkout,
each with its own port/compat and port/platform, and compares each function's machine code and what it refers to. Names
are carried over by docs/RENAMES.tsv and by both sides' config/globals.csv, and a name that neither has is known by its
code. The comparison leaves out simple type names in a signature. Nested type names can remain.
Texts are compared by their letters, and the line numbers that __assume(0) reports count as equal.
By default it checks the build files listed in how_built byte for byte.
These include the headers directly under port/compat and port/platform. Any difference there selects every game file.
Otherwise it ignores comments, blank lines and indentation when looking for changed sources and headers.
It selects changed sources and sources that include a changed header directly or through other headers.
--all selects every game file unless --files limits the selection.
The script needs git, tar and clang, and about two minutes for the full set of files.
It clears build/port/same-code/ before putting its files there.

A small program of its own comes first: two renamed ones must come out the same, and nine changed ones must not. The exit
status is 0 when nothing differs, 1 when something does: read each function named, since other code need not be other
behavior.

--this-port builds COMMIT's source with this checkout's port/ too, so that only the game's source is compared, where the
port's own headers have changed as well. If a file of COMMIT uses a library name that port/platform no longer has, it does
not compile and the comparison stops: name the other files with --files.
--name carries over a name that the two lists do not have.

Start with main for the choice of files and the two builds. Follow compare to see how it matches names
and finds differences. See made_of for the bytes and references that count in a comparison."""

import argparse
import bisect
import collections
import concurrent.futures
import csv
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from game_tests import load

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
OUT = ROOT / "build" / "port" / "same-code"
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
MAX_RENAME_STEPS = 4
MAX_PREFIX_LENGTH = 11
CONSTRUCTOR_PREFIX = "_GLOBAL__sub_I_"
# Included after compat/msvc.h. __assume(0) and the game's random number calls pass on their file, line or function.
# Here these are empty or 0, so a line that has only moved is no difference.
NO_PLACES = '#undef __LINE__\n#define __LINE__ 0\n#undef __FILE__\n#define __FILE__ ""\n#define __FUNCTION__ ""\n'


class Names:
    """Old names to new ones, inside the compiler's decorated names too."""

    def __init__(self, rows, variables, variables_before=()):
        self.new = {old: new for kind, old, new in rows if kind == "identifier"}
        self.files = {old: new for kind, old, new in rows if kind == "file"}
        named = dict(variables)
        for address, name in named.items():
            self.new["g_" + address] = self.new["g_" + address.lstrip("0")] = name
        # Carry over each variable that had another name before. Its address, in both lists, joins the old name to the new.
        self.new.update({name: named[address] for address, name in variables_before if named.get(address, name) != name})

    def word(self, word):
        """Follow successive renames up to the step limit, even if the list contains a cycle."""
        for _ in range(MAX_RENAME_STEPS):
            renamed = self.new.get(word, word)
            if renamed == word:
                break
            word = renamed
        return word

    def decorated(self, name):
        def one(match):
            word = match[0]
            # the letters in front of a type's name (PAU, _NPBV, a table of functions' _7) run into it
            for i in range(min(len(word), MAX_PREFIX_LENGTH + 1)):
                renamed = self.word(word[i:])
                if renamed != word[i:]:
                    return word[:i] + renamed
            return word
        if name.startswith(CONSTRUCTOR_PREFIX):
            file = name[len(CONSTRUCTOR_PREFIX):]
            return CONSTRUCTOR_PREFIX + self.files.get(file, file)
        member = re.match(r"\?(\w+)@(\w+)@@", name)
        if member:  # the list has a class's function as CLASS::FUNCTION, by the class's old name or its new one
            listed = {self.word("%s::%s" % (type_name, member[1])).rpartition("::")[2]
                      for type_name in (member[2], self.word(member[2]))} - {member[1]}
            name = "?" + (listed.pop() if listed else member[1]) + name[member.end(1):]
        # a function's or a variable's own name has no such letters: "press_key" is not "press_" and the name "key"
        end = name.find("@@") if re.match(r"\?\w", name) else 0
        return WORD.sub(lambda match: self.word(match[0]), name[:end]) + WORD.sub(one, name[end:])


def plain(name):
    """A decorated name without simple type names in its signature. Nested type names can remain."""
    end = name.find("@@") if name.startswith("?") else -1
    return name if end < 0 else name[:end + 2] + re.sub(r"([UVT]|W4)\w+@@", r"\1*@@", name[end + 2:])


# Little-endian ELF32 records in the port's x86 objects and programs.
ElfHeader = collections.namedtuple("ElfHeader", (
    "ident kind machine version entry program_offset section_offset flags size "
    "program_size program_count section_size section_count section_names"))
Section = collections.namedtuple("Section", "name kind flags address offset size link info alignment entry_size")
Symbol = collections.namedtuple("Symbol", "name start size kind section")
Relocation = collections.namedtuple("Relocation", "offset kind symbol")
SYMBOL = struct.Struct("<IIIBBH")
RELOCATION = struct.Struct("<II")
ADDEND = struct.Struct("<i")  # a signed offset stored where the linker will write an address
SHT_SYMTAB, SHT_NOBITS, SHT_REL = 2, 8, 9
SHF_EXECINSTR = 4
SHN_LORESERVE = 0xff00  # first reserved section index
STT_OBJECT, STT_FUNC, STT_SECTION = 1, 2, 3
SYMBOL_TYPE_MASK = 0xf
RELOCATION_TYPE_BITS = 8
PC_RELATIVE = 2  # R_386_PC32, how a call refers to a function


def elf_sections(data):
    """Read the section headers and the index of the section holding their names."""
    header = ElfHeader(*struct.unpack_from("<16sHH5I6H", data))
    sections = [Section(*struct.unpack_from("<10I", data, header.section_offset + i * header.section_size))
                for i in range(header.section_count)]
    return sections, header.section_names


class Elf:
    """An object file with its sections, symbols and relocations (places the linker fills in)."""

    def __init__(self, path):
        self.data = path.read_bytes()
        self.sections, _ = elf_sections(self.data)
        self.symbols = []
        self.refers = collections.defaultdict(list)
        for section in self.sections:
            if section.kind == SHT_SYMTAB:
                names = self.sections[section.link].offset
                for name, start, size, info, _, index in self.read_records(section, SYMBOL):
                    self.symbols.append(Symbol(self.text(names + name), start, size, info & SYMBOL_TYPE_MASK, index))
            elif section.kind == SHT_REL:
                # info in the section header identifies the section to patch.
                # In each relocation the low byte of info gives the kind, the rest the symbol index.
                for offset, info in self.read_records(section, RELOCATION):
                    kind = info & ((1 << RELOCATION_TYPE_BITS) - 1)
                    self.refers[section.info].append(Relocation(offset, kind, info >> RELOCATION_TYPE_BITS))
        self.with_code = {i for i, section in enumerate(self.sections) if section.flags & SHF_EXECINSTR}
        self.starts = collections.defaultdict(list)
        for symbol in sorted(self.symbols, key=lambda symbol: symbol.start):
            if symbol.kind == STT_FUNC:
                self.starts[symbol.section].append((symbol.start, symbol.name))
        # Constants of 4, 8, 16 or 32 bytes share a section with the others of their length, its entry_size. Every other
        # variable or table has a section of its own (see objects) with an entry_size of 0.
        self.variable = {symbol.section: symbol.name for symbol in self.symbols
                         if symbol.kind == STT_OBJECT and symbol.size and 0 < symbol.section < len(self.sections) and
                         not self.sections[symbol.section].entry_size}
        self.entries = {i: {r.offset for r in self.refers[i]} for i in range(len(self.sections)) if i not in self.with_code}
        self.tables = collections.defaultdict(set)  # where code refers to a place with no name
        for i in self.with_code:
            for reference in self.refers[i]:
                symbol = self.symbols[reference.symbol]
                if symbol.kind == STT_SECTION:
                    offset, = ADDEND.unpack(self.content(i, reference.offset, ADDEND.size))
                    self.tables[symbol.section].add(offset)

    def read_records(self, section, layout):
        """Yield each complete record in a symbol or relocation section."""
        for i in range(section.size // layout.size):
            yield layout.unpack_from(self.data, section.offset + i * layout.size)

    def text(self, at):
        return self.data[at:self.data.index(b"\0", at)].decode("latin1")

    def content(self, section, offset, size):
        header = self.sections[section]
        at = header.offset + offset
        return b"" if header.kind == SHT_NOBITS else self.data[at:at + size]

    def function_at(self, section, at):
        """(the function that this place in the code lies in, how far from its start)"""
        starts = self.starts[section]
        start, name = starts[bisect.bisect_right([start for start, _ in starts], at) - 1]
        return name, at - start

    def unnamed(self, section, at, start):
        """What lies at a place with no name: a constant's bytes, a whole table and how far from its start the place is,
        or the places a switch's table goes to, each counted from the start of its function, which may lie elsewhere in
        the other object."""
        if at not in self.entries[section]:
            if self.sections[section].entry_size:
                return self.content(section, at, self.sections[section].entry_size)
            return self.content(section, 0, self.sections[section].size), at
        end = at + ADDEND.size
        while end in self.entries[section] and end not in self.tables[section]:
            end += ADDEND.size
        return tuple(place - start for place, in ADDEND.iter_unpack(self.content(section, at, end - at)))


def made_of(elf, start, size, section, rename):
    """Return the bytes, size and references used to compare an ELF function or data object.
    For a reference to a section, clear the offset in the bytes and record what it points to.
    This lets the target move within the section without changing the comparison.
    Each reference records its position, relocation type, target and offset from the target."""
    code, places = bytearray(elf.content(section, start, size)), []
    for offset, how, index in sorted(elf.refers[section]):
        at = offset - start
        if not 0 <= at < size:
            continue
        target, value, length, kind, target_section = elf.symbols[index]
        added = ADDEND.unpack_from(code, at)[0] if at + ADDEND.size <= len(code) else 0
        if target.startswith("??_C@") and 0 < target_section < SHN_LORESERVE:
            target = elf.content(target_section, value, length)
        elif kind == STT_SECTION:
            # Compare the target instead of its position within the section.
            code[at:at + ADDEND.size] = bytes(ADDEND.size)
            if target_section in elf.with_code:
                if how == PC_RELATIVE:  # a call counts from its own end
                    added += ADDEND.size
                target, added = elf.function_at(target_section, added)
                target = plain(rename(target))
            elif target_section in elf.variable:  # a static variable or table, by its name and the place in it
                target = plain(rename(elf.variable[target_section]))
            else:
                target, added = elf.unnamed(target_section, added, start), 0
        else:
            target = plain(rename(target))
        places.append((at, how, target, added))
    return bytes(code), size, tuple(places)


def functions(path, rename):
    """{name: what it is made of} for each function and data object with a size, except string literals: its bytes,
    size and references, with strings and unnamed constants given by their contents."""
    elf = Elf(path)
    return {plain(rename(name)): made_of(elf, start, size, section, rename)
            for name, start, size, kind, section in elf.symbols
            if kind in (STT_OBJECT, STT_FUNC) and size and 0 < section < SHN_LORESERVE and not name.startswith("??_C@")}


def objects(probe, settings, sources, folder, jobs, flags):
    """Compile sources in settings.tree with that tree's probe and the checkout's build options.
    Return the object paths in source order. Stop if a source fails to compile."""
    tree = settings.tree
    folder.mkdir(parents=True)
    places = Path("build/port/places.h")    # (under the same name in each tree: kept_objects.py goes by the command's words)
    (tree / places).parent.mkdir(parents=True, exist_ok=True)
    (tree / places).write_text(NO_PLACES)

    def one(source):
        command = [c for c in probe.command(settings, source, folder) if c != "-fsyntax-only"]
        made = folder / (Path(source).stem + ".o")
        done = subprocess.run(command[:-1] + ["-include", str(places), "-O2"] + flags +
                              ["-Wno-builtin-macro-redefined", "-fdata-sections", "-c", "-o", str(made), source],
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
    """{file: text} of the files that a game file's code can come from: the game's by their names, whatever folders they
    are in, and the port's by their paths."""
    files = dict(source_tree.by_name(tree), **{
        str(p.relative_to(tree)): p for folder in ("port/compat", "port/platform")
        for p in (tree / folder).rglob("*") if p.suffix in (".h", ".cpp", ".c", ".inl")})
    return {name: without_comments((tree / path).read_bytes()) for name, path in files.items()}


def how_built(tree):
    """What every file's compile depends on: the port's headers for the game, its rules for floats and the options."""
    port = tree / "port"
    kinds = ("probe.py", "link.py", "compat/float_*.*", "compat/sum_orders.txt", "compat/float_rules/*.py")
    files = [p for kind in kinds for p in port.glob(kind)]
    # The C++ library headers (such as <new>) have no extension.
    for folder in ("compat", "platform"):
        files.extend(p for p in (port / folder).glob("*") if p.suffix in ("", ".h") and p.is_file())
    return {str(p.relative_to(port)): p.read_bytes() for p in files}


def changed_files(tree, sources):
    """All the checkout's SOURCES if how_built differs. Otherwise take changed files and those that reach a changed
    header, ignoring comments, blank lines and indentation. A header counts by its name alone, wherever it lies:
    rather a file too many than one too few."""
    if how_built(tree) != how_built(ROOT):
        return sources
    old, new = texts(tree), texts(ROOT)
    changed = {Path(p).name for p in set(old) | set(new) if old.get(p) != new.get(p)}
    includes = collections.defaultdict(set)     # {a header's name: the names of the files that include it}
    for path, text in [*old.items(), *new.items()]:
        for header in re.findall(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)', text, re.M):
            includes[Path(header.decode()).name].add(Path(path).name)
    pending = list(changed)
    while pending:
        newly_affected_files = includes[pending.pop()] - changed
        changed |= newly_affected_files
        pending.extend(newly_affected_files)
    return [f for f in sources if Path(f).name in changed]


def by_code(side, single):
    """Return a new map from names to contents so the two builds can be compared across renames.
    SINGLE contains the names found only in this build. Within their contents, replace every reference
    to a name in SINGLE with the same placeholder. In the contents of shared names, replace each reference
    to a name in SINGLE with that target's bytes, size and references from the first step."""
    def replaced(name, stands_for):
        return frozenset((code, size, tuple((at, how, stands_for.get(target, target), added)
                                            for at, how, target, added in places)) for code, size, places in side[name])
    unnamed = dict.fromkeys(single, "a name that the other side lacks")
    codes = {name: replaced(name, unnamed) for name in single}
    return {name: codes[name] if name in single else replaced(name, codes) for name in side}


def compare(old, new, names):
    """Compare functions and data in two sets of object files after applying the known renames.
    Return four results in order:
    - the number of names found on both sides,
    - the (file, name) pairs for shared names whose contents differ,
    - the (file, name) pairs left on only one side after matching identical contents,
    - the number of additional renames found by matching contents, as can happen with class members."""
    before, after = collections.defaultdict(set), collections.defaultdict(set)
    where = {}
    for files, side, rename in ((old, before, names.decorated), (new, after, lambda n: n)):
        for made in files:
            for name, what in functions(made, rename).items():
                side[name].add(what)
                where[name] = made.stem
    both = before.keys() & after.keys()
    only_before = before.keys() - after.keys()
    only_after = after.keys() - before.keys()
    before, after = by_code(before, only_before), by_code(after, only_after)
    differ = [n for n in both if before[n] != after[n]]
    sides = ((before, only_before), (after, only_after))
    had, have = (collections.Counter(side[n] for n in single) for side, single in sides)
    renamed, single = had & have, []
    for side, names_there in sides:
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
long read_points(void) { return g_another%(more)s; }
void change_points(long kind)
{
	switch (kind)
	{
	case 0: g_another = 5; break;
	case 1: case %(late)s: g_another += 7; break;
	case 2: case %(last)s: g_another *= 11; break;
	case 3: g_another ^= 13; break;
	case 4: g_another |= 17; break;
	}
}
long %(function)s(s_%(type)s const *it) { __assume(it != 0); return it->a * %(number)s + g_%(used)s; }
char const *%(function)s_name(void) { return "%(text)s"; }
static long halve(long points) { return points / 2; }
long (*g_steps[])(long) = {halve};
static long g_won, g_lost;
void count_points(void) { %(counted)s++; }
long points_counted(void) { g_won += 2; return g_won - g_lost++; }
%(before)s
long points_of_kind(long kind)
{
	switch (kind)
	{
	case 11: return 5;
	case 12: return 25;
	case 13: return 10;
	case 14: return 50;
	case 15: return 15;
	case 16: return %(sixth)s;
	}
	return 0;
}
"""
SMALL_PARTS = 9 + 5     # the functions and the variables of SMALL, each of which has to be compared
ANOTHER_TABLE = """
long lives_of_kind(long kind)
{
	switch (kind) { case 1: return 7; case 2: return 1; case 3: return 9; case 4: return 3; case 5: return 8; }
	return 2;
}
"""


def check_itself(probe, settings, jobs, flags):
    """Compile SMALL and changed forms of it, and compare each form with the first. Print a line for each case.
    Return True if every comparison finds as many differences as its case expects.
    A part that has changed under an unlisted name is alone on both sides, so alone // 2 counts it once."""
    first = dict(variable="points", type="1a2b3c", member="v1", function="function_1a2b3c", number="3", used="points", text="a name",
                 more="", late="5", last="6", counted="g_won", sixth="30", before="")
    renamed = dict(first, variable="score", type="player", member="lead", function="player_score", used="score")
    names = Names([("identifier", "function_1a2b3c", "player_score"), ("identifier", "function_1a2b3c_name", "player_score_name"),
                   ("identifier", "s_1a2b3c", "s_player"), ("identifier", "s_1a2b3c::v1", "s_player::lead"),
                   ("identifier", "points", "marks")],
                  [("00401000", "g_score")], [("00401000", "g_points")])
    unlisted = dict(renamed, function="player_points")
    # (each with how many functions differ, and how many are in one of the two only)
    cases = [("new names alone", renamed, 0, 0), ("another number", dict(renamed, number="5"), 1, 0),
             ("another variable", dict(renamed, used="another"), 1, 0), ("another text", dict(renamed, text="a nome"), 1, 0),
             ("a longer function before a switch and a static function in a table", dict(renamed, more=" * g_another + g_score"), 1, 0),
             ("two cases of a switch changed about", dict(renamed, late="6", last="5"), 1, 0),
             ("another static variable", dict(renamed, counted="g_lost"), 1, 0),
             ("the last number of a table", dict(renamed, sixth="35"), 1, 0),
             ("a new function with a table in front of another", dict(renamed, before=ANOTHER_TABLE), 0, 1),
             ("a name on no list", unlisted, 0, 0), ("such a name and another number", dict(unlisted, number="5"), 0, 2)]
    folder, right = OUT / "itself", True
    made = {}
    for i, words in enumerate([first] + [case[1] for case in cases]):
        source = folder / str(i) / "small.cpp"
        source.parent.mkdir(parents=True)
        source.write_text("\n" * i + SMALL % words)
        made[i] = objects(probe, settings, [str(source)], folder / ("made%d" % i), jobs, flags)
    for i, (what, _, other, alone) in enumerate(cases, 1):
        both, differ, single, named_anew = compare(made[0], made[i], names)
        good = both + named_anew + alone // 2 >= SMALL_PARTS and (len(differ), len(single)) == (other, alone)
        right &= good
        print("%s: %s: %d differ, %d in one only, %d the same" %
              ("ok" if good else "FAIL", what, len(differ), len(single), both + named_anew - len(differ)))
    return right


def variables(text):
    """[(address, name)] of a config/globals.csv."""
    return [(row["address"], row["name"]) for row in csv.DictReader(text.splitlines())]


def in_commit(commit, path):
    """The text of a file in a commit; nothing where it has none."""
    return subprocess.run(["git", "show", "%s:%s" % (commit, path)], capture_output=True, encoding="utf-8").stdout


def unpack(commit, tree, this_port):
    """COMMIT's source in the folder TREE, with its own port/ or this checkout's."""
    tree.mkdir()
    archive = subprocess.run(["git", "archive", commit, "src", "include"] + ([] if this_port else ["port"]),
                             capture_output=True)
    if archive.returncode:
        sys.exit(archive.stderr.decode(errors="replace"))
    subprocess.run(["tar", "x", "-C", str(tree)], input=archive.stdout, check=True)
    if this_port:
        (tree / "port").symlink_to(ROOT / "port")


def renames(text):
    """The rows (what, old, new) of a docs/RENAMES.tsv, a file by its name alone."""
    rows = [line.split("\t")[:3] for line in text.splitlines()[1:]]
    return [(kind, *((Path(old).name, Path(new).name) if kind == "file" else (old, new))) for kind, old, new in rows]


def renamed_since(commit):
    """The rows that docs/RENAMES.tsv has and COMMIT's list lacks. (With the others a name that was given up and taken
    again later would be carried on twice.)"""
    listed = set(renames(in_commit(commit, "docs/RENAMES.tsv")))
    return [row for row in renames(Path("docs/RENAMES.tsv").read_text(encoding="utf-8")) if row not in listed]


def before_renaming(files, rows, tree):
    """Return the names that FILES have in TREE, sorted. For files missing from TREE, look back one rename."""
    there, back = source_tree.by_name(tree), {}
    for _, old, new in rows:
        back.setdefault(new, old)
    names = {Path(file).name for file in files}
    return sorted(there[was] for was in {name if name in there else back.get(name) for name in names} if was in there)


def report(both, differ, single, named_anew):
    """Print the comparison and return True if no differences or unmatched names remain.
    A new name with the same code counts as a match."""
    for words, found in (("differs", differ), ("in one only", single)):
        for file, name in found:
            print("%s: %s.cpp: %s" % (words, file, name))
    print("same code: %d functions and tables in both, %d differ, %d in one only; %d more have a new name and the same code" %
          (both, len(differ), len(single), named_anew))
    return not (differ or single)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("commit", help="the commit to compare with")
    ap.add_argument("--files", nargs="+", help="only these files of this checkout (default: every game file that may have changed)")
    ap.add_argument("--all", action="store_true", help="also the files that cannot have changed")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (default 6)")
    ap.add_argument("--this-port", action="store_true", help="build COMMIT's source with this checkout's port/ too")
    ap.add_argument("--name", action="append", default=[], metavar="OLD=NEW", help="a name that changed and that neither "
                    "docs/RENAMES.tsv nor config/globals.csv has")
    args = ap.parse_args()
    given = [name.partition("=")[::2] for name in args.name]
    if not all(old and new for old, new in given):
        ap.error("--name takes OLD=NEW")
    sys.dont_write_bytecode = True
    os.chdir(ROOT)
    shutil.rmtree(OUT, ignore_errors=True)
    probe, tree = load("probe", ROOT / "port" / "probe.py"), OUT / "before"
    settings = probe.settings(tree=ROOT)
    flags = load("link", ROOT / "port" / "link.py").GAME_OPT_FLAGS["clang"]
    if not check_itself(probe, settings, args.jobs, flags):
        return 1
    unpack(args.commit, tree, args.this_port)
    rows = renamed_since(args.commit)
    names = Names(rows, variables(Path("config/globals.csv").read_text(encoding="utf-8")),
                  variables(in_commit(args.commit, "config/globals.csv")))
    names.new.update(given)
    now = sorted(args.files) if args.files else source_tree.sources()
    if args.files:
        was = before_renaming(now, rows, tree)
    else:
        was = source_tree.sources(tree)
        if not args.all:
            every, now = now, changed_files(tree, now)
            same = {Path(f).name for f in set(every) - set(now)}
            was = [f for f in was if Path(f).name not in same]
            print("%d of %d files compared; in the others nothing changed but comments" % (len(now), len(every)))
    # Older probes can supply the command even if they lack settings().
    old_probe = load("old_probe", tree / "port" / "probe.py")
    old = objects(old_probe, probe.settings(tree=tree), was, OUT / "old", args.jobs, flags)
    new = objects(probe, settings, now, OUT / "new", args.jobs, flags)
    return 0 if report(*compare(old, new, names)) else 1


if __name__ == "__main__":
    sys.exit(main())
