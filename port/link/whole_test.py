#!/usr/bin/env python3
"""port/link/whole_test.py: tests port/link/whole.py, which finds the missing functions a program can come to and chooses
between the game's and the port's definition of a name. It also tests what port/link.py makes of the answers: no program
lacks a function the game can come to, and where the port and the game both define a name, both systems' programs hold the
same definition. Two checks are of other files: own copies of port/linker/own_copies.py, renamed of port/linker/leftovers.py.

Start at main. Each check below has a function of its name, such as check_reach. check_link calls check_renamed.
Every source file here is made up by the test. The checks:

- reach: which of the functions nobody has written a program comes to, for Linux and for Windows objects, plain and
  optimized: by a call, through a function of the file's own, a table of functions, a class's virtual functions, a
  static object's constructor, an inline function two files have; and not what only an uncalled function names;
- choose: the rule for a name both sides define, case by case. The game's definition is kept, unless the program comes
  through it to one more name that nobody has written: then the port's is. A row "port" in doubled_known.tsv keeps the
  port's whatever the game's does, and a placeholder of the port's always gives way. A choice that the other system's link
  has made stands;
- aside: a program linked from the objects the rule leaves, with the port's files first and with the game's first:
  it runs the body the rule names (Linux), or its map names that body's file (Windows);
- own copies: a function one file defines for every file and two others have a copy of for themselves: each calls its own;
- known: the two lists of known names, doubled_known.tsv and missing_known.tsv, are readable, each row is about the source
  as it is, and is found for a link with Linux names;
- link: port/link.py itself on a made-up game of two files, for both systems: a whole one, one with a hole (a call of a
  function that nobody has written), the hole accepted, and the link told to go on; the network, which is in a program
  unless it is left out; and what the last line must name: a game that asks Linux for one function and Windows for another,
  or makes two calls the other way round, a variable of the port's that the game has under another type, and a Windows
  program that could not be made;
- renamed: after a file of the game got another name and one of the port's became two, a link leaves nothing of the old ones
  in its folder, and the ARM link, given the folder of before, says that it has to be linked again. At the end, a link
  without host libraries leaves no program of the full link before it.

    python3 port/link/whole_test.py              # all, about a minute
    python3 port/link/whole_test.py --quick      # without link and renamed, seconds

Products go under build/port/whole-test/. Exit status 0 when every check passes, else 1.
"""
import argparse
import collections
import concurrent.futures
import csv
import itertools
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "whole-test"
sys.path.append(str(ROOT / "port"))
import linker  # noqa: E402,F401  (puts port/link/ and tools/ in reach)
import object_files  # noqa: E402
import source_tree  # noqa: E402
import whole  # noqa: E402
from linker import link_copies  # noqa: E402
from linker.commands import ONLINE_NATIVE_DEFINE, base_command, load_probe  # noqa: E402
from linker.common import DIFFER_STATUS, MISSING_STATUS, WINDOWS_STATUS, from_root  # noqa: E402
from linker.doubled import doubled_names, known_as_spelled, set_doubles_aside, whole_known  # noqa: E402
from linker.names import bare_name, demangle_all  # noqa: E402
from linker.options import read_options  # noqa: E402
from linker.own_copies import keep_own_copies, keep_windows_copies  # noqa: E402
from linker.tests.case import fresh, small_link  # noqa: E402
from linker.windows_objects import windows_coff_name, windows_elf_name, windows_map  # noqa: E402


probe = load_probe()
failures = 0


def check(what, right, *more):
    global failures
    print("%s %s%s" % ("ok  " if right else "FAIL", what, "" if right else ": " + " ".join(str(m) for m in more)[:1200]))
    failures += not right


def command(target):
    """the command for a game file's object: "msvc-elf" for Linux, "msvc" for Windows"""
    ns = argparse.Namespace(compiler="clang", target=target, host_headers=False, game_build=False)
    return [c for c in base_command(ns, probe)[0] if c != "-fsyntax-only"]


def compiled(folder, texts, target, level):
    """{name: the object} of made-up files"""
    got = {}
    for name, text in texts.items():
        src = folder / (name + ".cpp")
        src.write_text(text)
        got[name] = folder / ("%s.%s%s.o" % (name, target, level))
        q = subprocess.run(command(target) + [level, "-c", "-o", str(got[name]), str(src)], cwd=str(ROOT),
                           capture_output=True, text=True)
        if q.returncode:
            raise SystemExit("whole_test.py: %s does not compile: %s" % (src, q.stderr[-1500:]))
    return got


def program_of(objects, target):
    """whole.Program over the target's objects by their names, with each name as the ELF objects spell it"""
    return whole.Program([(name, path.read_bytes()) for name, path in objects.items()],
                         windows_elf_name if target == "msvc" else str)


def main_name(target):
    """the C name main as the target's objects have it"""
    return "main" if target == "msvc-elf" else "_main"


def linked_for_linux(program, paths, *more):
    """Link objects into a Linux program, with more of the linker's options. Return what the linker's run gave."""
    return subprocess.run(["clang++", "--target=i686-linux-gnu", "-no-pie", "-fuse-ld=bfd", "-o", str(program)] +
                          [str(path) for path in paths] + list(more), capture_output=True, text=True)


def linked_for_windows(program, paths, *more):
    """Link objects into a Windows program and append .map to its name for the map file.
    more: further options. Return what the linker's run gave."""
    return subprocess.run([probe.windows_tools()["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:main",
                           "/NODEFAULTLIB", "/SAFESEH:NO", *more, "/MAP:%s.map" % program, "/OUT:%s" % program] +
                          [str(path) for path in paths], capture_output=True, text=True)


# ---- reach ----

# Two made-up files, REACH_HEAD in front of each. No name that begins with unwritten_ has a definition. The program comes
# to 11 of them, and the rest of the name tells the way. It does not come to the 3 with "uncalled" in the name.

REACH_HEAD = """
#define FAR __attribute__((noinline))
long unwritten_direct(long); long unwritten_own(long); long unwritten_tail(long); long unwritten_table(long);
long unwritten_virtual(long); long unwritten_start(long); long unwritten_inline(long); long unwritten_case(long);
long unwritten_pointer(long); long unwritten_other_file(long); extern long unwritten_variable;
long unwritten_uncalled(long); long unwritten_uncalled_table(long); long unwritten_uncalled_own(long);
struct s_row { long kind; long (*handler)(long); };
inline FAR long shared(long v) { return unwritten_inline(v) + 1; }
long other_file(long); long written_in_other_file(long);
"""
REACH = {"first": REACH_HEAD + """
extern "C" int __cdecl main(int, char **) __asm__("@MAIN@");
static FAR long own(long v) { return unwritten_own(v) + 1; }
static FAR long tail_end(long v) { return unwritten_tail(v); }
static FAR long tail(long v) { return tail_end(v * 3); }
static long pointed(long v) { return unwritten_pointer(v) + 2; }
extern const s_row rows[] = {{1, written_in_other_file}, {2, unwritten_table}};
struct c_thing { long at; virtual long made(long v); virtual long answer(long v); };
long c_thing::made(long v) { return v; }
long c_thing::answer(long v) { return unwritten_virtual(v) + at; }
struct c_starter { long at; c_starter() { at = unwritten_start(3); } } starter;
static FAR long cases(long v)
{
    switch (v) { case 1: return 5; case 2: return 7; case 3: return unwritten_case(v); case 4: return 11; case 5: return 13;
                 case 6: return 17; case 7: return 19; default: return 1; }
}
long uncalled(long v) { return unwritten_uncalled(v); }
long (*volatile kept)(long);
int __cdecl main(int count, char **)
{
    c_thing *volatile thing = new c_thing;
    kept = pointed;
    return unwritten_direct(count) + own(count) + tail(count) + rows[count].handler(count) + thing->answer(count) +
        cases(count) + shared(count) + other_file(count) + unwritten_variable + kept(count);
}
""", "second": REACH_HEAD + """
long written_in_other_file(long v) { return v * 2; }
long other_file(long v) { return unwritten_other_file(v) + shared(v); }
long uncalled_there(long v) { return unwritten_uncalled(v) + shared(v); }
static FAR long uncalled_own(long v) { return unwritten_uncalled_own(v) + 1; }
extern const s_row uncalled_rows[] = {{1, unwritten_uncalled_table}, {2, uncalled_own}};
long uncalled_too(long v) { return uncalled_rows[v].handler(v) + uncalled_own(v); }
"""}


def check_reach():
    folder = OUT / "reach"
    folder.mkdir(parents=True, exist_ok=True)
    for target, level in itertools.product(("msvc-elf", "msvc"), ("-O0", "-O2")):
        texts = {n: t.replace("@MAIN@", main_name(target)) for n, t in REACH.items()}
        program = program_of(compiled(folder, texts, target, level), target)
        open_, came = program.walk(["main"])
        names = {n: bare_name(d) for n, d in demangle_all(set(program.named)).items()}
        lacks = {names[n] for n in program.named if names[n].startswith("unwritten") and program.definition(n) is None}
        got = {names[n] for n in open_ if names.get(n, "").startswith("unwritten")}
        want = {n for n in lacks if "uncalled" not in n}
        what = "%s, %s" % ("Linux" if target == "msvc-elf" else "Windows", "optimized" if level == "-O2" else "plain")
        check("reach (%s): the %d functions and variables the program comes to, and not the 3 it does not" % (what, len(want)),
              got == want and len(want) == 11 and len(lacks) == 14, "wrongly", sorted(got - want), "missed", sorted(want - got),
              "of", sorted(lacks))
        one = next(n for n in open_ if names.get(n) == "unwritten_own")
        way = [bare_name(d) for n in program.way(came, open_[one]) for d in demangle_all([n]).values()]
        check("reach (%s): the way there is told" % what, [w.lstrip("_") for w in way[:2]] == ["own", "main"], way)


# ---- the rule ----

def compiled_with_doubles(texts, folder, target, level="-O0"):
    """Compile made-up files and find the names that the port and the game both define.
    Return ({name: the object}, the whole.Program of them, what its doubles() gives). A file whose name begins with "port"
    is the port's, every other one the game's."""
    objects = compiled(folder, texts, target, level)
    program = program_of(objects, target)
    port = {n for n in objects if n.startswith("port")}
    return objects, program, program.doubles(set(objects) - port, port)


GAME_HEAD = "long unwritten(long); long unwritten_too(long); long packer(long); long reader(long);\n"
CASES = [
    # (what, the game's file, the port's, the known list's word, {name: whose})
    ("the game's own, when it is whole", "long packer(long v) { return v + 1; }", "long packer(long v) { return v * 7; }", None,
     {"packer": "game"}),
    ("the port's, where the game's comes to a function nobody has written", "long packer(long v) { return unwritten(v); }",
     "long packer(long v) { return v * 7; }", None, {"packer": "port"}),
    ("the port's, where the game's comes to it by way of another", "static __attribute__((noinline)) long deep(long v) { return unwritten(v) + 1; }\n"
     "long packer(long v) { return deep(v) + 1; }", "long packer(long v) { return v * 7; }", None, {"packer": "port"}),
    ("each name by itself", "long packer(long v) { return unwritten(v); } long reader(long v) { return v + 2; }",
     "long packer(long v) { return v * 7; } long reader(long v) { return v * 9; }", None, {"packer": "port", "reader": "game"}),
    ("one that leads to another both have", "long reader(long v) { return unwritten(v); } long packer(long v) { return reader(v) + 1; }",
     "long packer(long v) { return v * 7; } long reader(long v) { return v * 9; }", None, {"packer": "game", "reader": "port"}),
    ("the game's, where the program comes to the hole in any case", "long packer(long v) { return unwritten(v); } long also(long v) { return unwritten(v); }",
     "long packer(long v) { return v * 7; }", None, {"packer": "game"}),
    ("a placeholder of the port's never", "long packer(long v) { return unwritten(v); }",
     "__attribute__((weak)) long packer(long v) { return 0; }", None, {"packer": "game"}),
    ("the port's on purpose", "long packer(long v) { return v + 1; }", "long packer(long v) { return v * 7; }", whole.ALWAYS_PORT,
     {"packer": "port"}),
    ("the list's word is held to the rule", "long packer(long v) { return v + 1; }", "long packer(long v) { return v * 7; }",
     whole.RULED_PORT, {"packer": "game"}),
]


def main_text(names, more=""):
    calls = " + ".join("%s(count)" % n for n in names)
    return GAME_HEAD + "long also(long);\nextern \"C\" int __cdecl main(int, char **) __asm__(\"@MAIN@\");\n" + \
        "int __cdecl main(int count, char **) { return %s; }\n" % (calls + more)


# {the known list's word in a case: the state that whole.choose gives the row}. Only RULED_PORT is held to what the rule
# gives, and its case makes the rule disagree.
CASE_STATES = {None: "new", whole.ALWAYS_PORT: "", whole.RULED_PORT: 'doubled_known.tsv says "%s"' % whole.RULED_PORT}


def check_choose():
    folder = OUT / "choose"
    folder.mkdir(parents=True, exist_ok=True)
    for (n, (what, game, port, word, want)), target in itertools.product(enumerate(CASES), ("msvc-elf", "msvc")):
        here = folder / str(n)
        here.mkdir(exist_ok=True)
        texts = {"game": GAME_HEAD + game, "port": GAME_HEAD + port,
                 "start": main_text(sorted(want), " + also(count)" if "also" in game else "").replace("@MAIN@", main_name(target))}
        _, program, doubles = compiled_with_doubles(texts, here, target)
        plain = {k: bare_name(d) for k, d in demangle_all(set(program.named) | set(doubles)).items()}
        known = {k: (word, "a reason") for k in doubles} if word else {}
        missing = {k for k, d in plain.items() if d.startswith("unwritten")}
        rows = whole.choose(program, ["main"], doubles, missing, known)
        check("choose (%s): %s" % ("Linux" if target == "msvc-elf" else "Windows", what),
              {plain[r.name]: r.kept for r in rows} == want and {r.state for r in rows} == {CASE_STATES[word]}, rows)
        # the other system's answer stands, whatever this one's objects would give
        if n == 0:
            settled = {r.name: r._replace(kept=whole.PORT, why="settled") for r in rows}
            again = whole.choose(program, ["main"], doubles, missing, known, settled)
            check("choose (%s): what the other link has settled stands" % target, [r.kept for r in again] == [whole.PORT], again)


def check_aside():
    folder = fresh(OUT / "aside")
    tools = probe.windows_tools()
    texts = {"port": GAME_HEAD + "extern long turned; long packer(long v) { long i, sum = turned; for (i = 0; i < v; i++) sum += 7; return sum; }",
             "start": GAME_HEAD + "long turned; extern \"C\" int __cdecl main(int, char **) __asm__(\"@MAIN@\");\n"
             "int __cdecl main(int count, char **) { return (int)packer(count * 6); }\n"}
    # main calls packer(6) and returns the answer: the game's whole body gives 6 + 1, the port's adds 7 six times
    for case, body, want in (("whole", "return v + 1", 7), ("open", "return unwritten(v)", 42)):
        for target in ("msvc-elf", "msvc"):
            if target == "msvc" and not tools:
                print("ok   aside (Windows): skipped, no lld-link and its tools")
                continue
            here = folder / (case + target)
            here.mkdir(parents=True)
            named = dict(texts, start=texts["start"].replace("@MAIN@", main_name(target)),
                         # the game's file calls the function itself too: that call must reach the one that is kept
                         game=GAME_HEAD + "long packer(long v) { %s; }\nlong reader(long v) { return packer(v); }" % body)
            objects, program, doubles = compiled_with_doubles(named, here, target)
            missing = {n for n in program.named if "unwritten" in n}
            rows = whole.choose(program, ["main"], doubles, missing, {})
            spell = (lambda n: n) if target == "msvc-elf" else windows_coff_name
            state, kept = ("the game's is whole", "game") if case == "whole" else ("the game's has a hole", "port")
            for order in (("port", "game", "start"), ("game", "port", "start")):
                paths = set_doubles_aside(rows, doubles, list(order), [objects[o] for o in order], here / "-".join(order),
                                          object_files.Elf if target == "msvc-elf" else object_files.Coff, spell)
                program_file = here / ("-".join(order) + (".elf" if target == "msvc-elf" else ".exe"))
                if target == "msvc-elf":
                    q = linked_for_linux(program_file, paths, "-Wl,--unresolved-symbols=ignore-all")
                    status = subprocess.run([str(program_file)], timeout=30).returncode if q.returncode == 0 else q.stderr
                    check("aside (Linux): %s, with the %s's file first, the program runs the %s's body" % (state, order[0], kept),
                          status == want, status)
                else:
                    q = linked_for_windows(program_file, paths, "/FORCE:UNRESOLVED")
                    owner = windows_map(Path(str(program_file) + ".map"))[1]
                    home = {v for k, v in owner.items() if "packer" in k}
                    check("aside (Windows): %s, with the %s's file first, the program holds the %s's body" % (state, order[0], kept),
                          q.returncode == 0 and "duplicate" not in q.stdout + q.stderr and
                          [h.split(".")[0] for h in home] == [kept], home, q.stdout + q.stderr)


# three files with one function: the first defines it for every file, the other two have a copy each of their own
OWN_COPIES = {"first": "long counted(long v) { return v + 1; }\n", "main": """
long counted(long v); long second(long v); long third(long v);
extern "C" int __cdecl main(int, char **) __asm__("@MAIN@");
int __cdecl main(int count, char **) { return (int)(counted(count) + 10 * second(count) + 50 * third(count)); }
"""}
OWN_COPIES.update((name, """
long counted(long v);
static inline long counted(long v) { return v + %d; }
long %s(long v) { return counted(v); }
""" % (more, name)) for name, more in (("second", 2), ("third", 3)))


def check_own_copies(system):
    """A file's own copy of another file's function (port/linker/own_copies.py): the program is linked, and every file calls its
    own. system: "Linux" or "Windows"; the Windows program is not run, so its map tells."""
    folder = fresh(OUT / ("own-copies-" + system))
    target = "msvc-elf" if system == "Linux" else "msvc"
    objects = compiled(folder, dict(OWN_COPIES, main=OWN_COPIES["main"].replace("@MAIN@", main_name(target))), target, "-O0")
    file = folder / "program"
    if system == "Linux":
        link = small_link(folder, built=[(from_root(path), name + ".cpp") for name, path in objects.items()], args=read_options(
            ["--compiler", "clang", "--jobs", "1"]))
        link_copies.read_objects(link)
        link_copies.name_for_the_linkers(link)
        keep_own_copies(link)
        link_copies.copy_objects(link)
        q = linked_for_linux(file, link.paths)
        got = subprocess.run([str(file)], timeout=30).returncode if q.returncode == 0 else q.stderr
        check("own copies (Linux): each file calls its own, and the lists have the two as their files' own",
              got == 2 + 10 * 3 + 50 * 4 and [kind for key in link.keys() for name, kind, _ in link.tables[key]
                                              if "counted@" in name and kind != "U"] == ["T", "t", "t"], got, link.tables)
        return
    program = program_of(objects, target)
    paths, words = keep_windows_copies(program, set(objects), list(objects), list(objects.values()), folder / "own")
    q = linked_for_windows(file, paths)
    homes = sorted(line.split()[-1].split(".")[0] for line in Path("%s.map" % file).read_text().splitlines()
                   if "?counted@" in line) if q.returncode == 0 else q.stdout + q.stderr
    check("own copies (Windows): the program has all three, and no other file sees the two", homes == ["first", "second", "third"] and
          "in 2 objects" in words and [key for key, _ in program.strong["?counted@@YIJJ@Z"] + program.weak["?counted@@YIJJ@Z"]] == ["first"],
          homes, words)


def has_body(text, name):
    """whether a source text has a function's body: its name, its parameters in brackets, then a brace"""
    at = text.find(name + "(")
    while at >= 0:
        end, depth = at + len(name), 0
        while end < len(text):
            depth += {"(": 1, ")": -1}.get(text[end], 0)
            end += 1
            if not depth:
                break
        if text[end:].lstrip().startswith("{"):
            return True
        at = text.find(name + "(", end)
    return False


def check_known():
    doubled, missing = whole_known()
    texts = {p: p.read_text(errors="replace") for d in ("src", "port") for p in (ROOT / d).rglob("*.c*") if p.suffix in (".c", ".cpp")}
    dem = demangle_all(set(doubled) | set(missing))
    for name in doubled:
        ident = bare_name(dem.get(name, name)).split("::")[0].replace("const ", "")
        there = [any(ident in t for p, t in texts.items() if p.is_relative_to(ROOT / d)) for d in ("src", "port")]
        check("known: %s is in the game's source and in the port's" % ident, all(there), there)
    check("known: a body is told from a declaration", has_body("long f(long (*a)(int));\nlong f(long (*a)(int))\n{", "f") and
          not has_body("long f(long);\nlong g(void) { return f(1); }", "f"))
    for name in missing:
        ident = bare_name(dem.get(name, name))
        # (src/stubs has empty bodies for the matching build, which no link of the port takes)
        written = [path for path in source_tree.sources() if has_body(texts[ROOT / path], ident)]
        check("known: %s is written nowhere" % ident, not written, written)
    linux = {"_ZTV24c_network_page_allocator": "??_7c_network_page_allocator@@6B@", "g_render_globals_definition": "?g_render_globals_definition@@3PAEA",
             "_Z24session_lobby_leave_bothb": "?session_lobby_leave_both@@YIX_N@Z", "_Z15function_199e2fb": None}
    got = known_as_spelled(doubled, linux)
    check("known: a row is found under a Linux name too", got == {k: doubled[v] for k, v in linux.items() if v}, got)
    tables = {"game.o": [("both", "T", 9), ("weak", "T", 9), ("__x86.get_pc_thunk.bx", "T", 4), ("its own", "T", 1), ("asked", "U", None)],
              "port.o": [("both", "T", 5), ("weak", "W", 5), ("__x86.get_pc_thunk.bx", "T", 4), ("asked", "T", 1)]}
    got = doubled_names(tables, [{"object": "game.o"}], [{"object": "port.o"}])
    check("known: the names both define, without the compiler's own helpers", got == {
        "both": ("game.o", "port.o", False), "weak": ("game.o", "port.o", True)}, got)
    for text, sides in (("a\tport", whole.SIDES), ("a\tgame\t ", whole.SIDES), ("a\tmaybe\twhy", (whole.REACHED,))):
        try:
            whole.read_known(text, sides)
            check("known: a row with a part missing is refused", False, text)
        except ValueError:
            check("known: a row with a part missing is refused (%r)" % text, True)


# ---- port/link.py itself ----

MADE_GAME = """
long made_unwritten(long value);
long made_unwritten_too(long value);
typedef void *(__stdcall *made_allocate)(void *, long, long);
typedef void (__stdcall *made_free)(void *, void *);
typedef unsigned char byte;
/* the game's own block writer, whose worker nobody has written */
long __stdcall zlib_pack_buffer(byte *destination, long *size, byte const *source, long source_size, long level,
    made_allocate allocate, made_free release, void *opaque)
{
    return made_unwritten(*size);
}
long made_uncalled(long value) { return made_unwritten_too(value); }
extern "C" double __cdecl floor(double);
extern "C" double __cdecl ceil(double);
extern "C" unsigned int __cdecl wcslen(unsigned short const *);
double made_number;
long made_first(long value) { return value + 1; }
long made_second(long value) { return value * 2; }
byte made_room[64];
/* what the port's start asks the game for */
long g_415440; char *g_415444, *g_415448, *g_415460, *g_4154d8, *g_46fbf0; unsigned long g_445470;
/* and its sound while the game waits for the driver (port/sound/waits_game.cpp) */
struct s_current_game *g_current_game;
void sound_system_update_while_waiting(void) {}
bool cutscene_is_playing(void) { return false; }
/* and the counts of its wait for the display (port/graphics/blank_wait.cpp) */
struct s_vertical_blank_count { long low, high; } g_main_time_last_frame_target_vblank;
struct s_vertical_blank_counts { s_vertical_blank_count current, previous; } g_vertical_blank_counts;
struct s_frame_timing { short frame_interval, requested_interval; bool frame_due; } g_frame_timing;
__int64 g_main_time_wait_begin_vblank_count, g_main_time_wait_end_vblank_count;
/* and for a player who aims with the mouse itself (port/window/mouse_look.cpp) */
struct s_record_pool *g_player_records, *g_object_headers;
struct s_tag_header_globals *g_globals_tag;
struct s_player_control_globals_view *g_player_control_globals;
struct s_game_time_globals *g_game_time_globals;
byte g_input_gamepad_globals[0x1bc];
float unit_zoom_level_scale(long, short) { return 1.0f; }
long __stdcall unit_find_usable_weapon(long, long *) { return -1; }
bool input_is_using_flight_controls(long) { return false; }
bool __stdcall window_manager_is_input_captured(long) { return false; }
/* and whether a phone's Fire may fire two weapons (the same file) */
bool __fastcall unit_is_dual_wielding(long) { return false; }
short __fastcall weapon_get_special_kind(long) { return 0; }
bool __fastcall player_slot_is_guest(long) { return false; }
bool __fastcall game_is_distributed_client() { return false; }
void player_control_update_action_flags(struct s_player_input_sample_view *, struct s_player_menu_buttons const *) {}
/* and for the check of a level's data (port/runtime/level_parts.cpp) */
struct s_cache_file_globals { long made; } cache_file_globals;
void program_run()
{
    long size = sizeof(made_room);
    zlib_pack_buffer(made_room, &size, made_room, 4, 0, 0, 0, 0);
    @MORE@
}
"""


def made_tree(name):
    """Make a tree with the port as it is here, a functions.csv without rows and a doubled_known.tsv of one row.
    Return its folder. link_made_game writes the game's two files into its src/."""
    tree = OUT / ("tree-" + name)
    tree.mkdir(parents=True, exist_ok=True)
    for folder in ("port", "include", "tools"):
        if (tree / folder).exists():
            shutil.rmtree(tree / folder)
        shutil.copytree(ROOT / folder, tree / folder, ignore=shutil.ignore_patterns("__pycache__"))
    for folder in ("src", "config", "build/port"):
        (tree / folder).mkdir(parents=True, exist_ok=True)
    (tree / "config" / "functions.csv").write_text((ROOT / "config" / "functions.csv").read_text().split("\n", 1)[0] + "\n")
    if (ROOT / "build" / "port" / "shim").is_dir() and not (tree / "build" / "port" / "shim").exists():
        shutil.copytree(ROOT / "build" / "port" / "shim", tree / "build" / "port" / "shim")
    (tree / "port" / "link" / "doubled_known.tsv").write_text(
        "?zlib_pack_buffer@@YGJPAEPAJPBEJJP6GPAXPAXJJ@ZP6GX33@Z3@Z\tport until the game's is whole\tmade up\n")
    return tree


# A case of port/link.py on the made-up game. status: the exit status it must give, 0 for success or one of the statuses
# that port/linker/common.py explains. end: how the last line begins and, after "...", what else is in it. game: the lines
# that go into program_run of MADE_GAME. more: the text of the second game file, src/more.cpp. known: the text of
# missing_known.tsv. flags: further options.
Made = collections.namedtuple("Made", "name status end game more known flags", defaults=("", "", "", ()))

HOLE = "size += made_unwritten(size);"
HOLE_ROW = "?made_unwritten@@YIJJ@Z\t%s\tmade up\n"
# what a compiler does by itself where one system's C library has a function that the other's lacks
ANOTHER_FUNCTION = """
#ifdef __ELF__
    made_number = floor(made_number);
#else
    made_number = ceil(made_number);
#endif
"""
# and where it works out the arguments of one call from the other end
ANOTHER_ORDER = """
#ifdef __ELF__
    size += made_first(size), size += made_second(size);
#else
    size += made_second(size), size += made_first(size);
#endif
"""
WHOLE_CASE = Made("a whole game", 0, "time: ")
# LINK_CASES are always tried, WINDOWS_CASES only where the Windows tools and DLLs are there. Made has the fields.
LINK_CASES = (
    Made("a game with a hole", MISSING_STATUS, "failed: ...made_unwritten (from program_run", HOLE),
    Made("a hole that is accepted, and no network", 0, "time: ", HOLE, known=HOLE_ROW % "reached", flags=("--no-online-native",)),
    Made("a hole, and the link told to go on", 0, "NOT A WHOLE GAME: ...made_unwritten (from program_run", HOLE,
         flags=("--allow-missing",)),
    Made("a hole accepted only as long as nothing comes to it", MISSING_STATUS, "failed: ...made_unwritten (from program_run",
         HOLE, known=HOLE_ROW % "not reached"),
    Made("a game file that does not compile", MISSING_STATUS,
         "failed: 1 game file does not compile with ...src/more.cpp:2: unknown type name 'nonsense'. "
         "So the Linux program can come to 1 function or variable that no object has: made_more (from program_run",
         "extern long made_more(long value);\n    size += made_more(size);",
         "long made_more(long value) { return value; }\nnonsense made_broken;"),
    Made("a function of the PC's own that no file of the port answers", 0, "THE GAME CALLS THE PC'S OWN wcslen (src/made.cpp), ",
         "size += wcslen((unsigned short const *)made_room);"),
    Made("a variable the port reads, with another type", 0,
         "THE PORT READS AN EMPTY PLACEHOLDER: port/graphics/graphics_level.c names ...?g_scenario@@3PAUs_made_scenario@@A",
         more="struct s_made_scenario *g_scenario;"))
WINDOWS_CASES = (
    Made("a game that asks each system for another function", DIFFER_STATUS,
         "NOT THE SAME GAME ON BOTH SYSTEMS: ...program_run (src/made.cpp) asks for floor on Linux and ceil on Windows", ANOTHER_FUNCTION),
    Made("a game that makes two calls the other way round on one system", DIFFER_STATUS,
         "NOT THE SAME GAME ON BOTH SYSTEMS: ...program_run (src/made.cpp) calls made_first on Linux where it calls made_second on Windows",
         ANOTHER_ORDER),
    Made("a file's own copy of another file's function", 0, "time: ", more="long made_first(long value);\n"
         "static inline long made_first(long value) { return value + 3; }\nlong made_more(long value) { return made_first(value); }"),
    Made("a function that two files define, for Windows alone", WINDOWS_STATUS, "failed: no Windows program: ..."
         "made_second is defined by src/made.cpp and by src/more.cpp",
         more="#ifndef __ELF__\nlong made_second(long value) { return value; }\n#endif"))


def check_link(jobs):
    """port/link.py on a made-up game, case by case. The first case builds the port's files, and the others begin with a copy of
    its tree, a few at once."""
    windows = bool(probe.windows_tools() and probe.windows_dll_dir(argparse.Namespace(windows_dlls=None)))
    tree = made_tree("small")
    check_case(tree, WHOLE_CASE, windows, *link_made_game(tree, WHOLE_CASE, windows, jobs))
    check_whole_case(tree, windows)
    check_renamed(tree, windows, jobs)

    # Share the compile limit among the copies. With zero the linker uses every processor.
    copies = min(3, max(1, jobs))

    def link_copy(numbered):
        number, case = numbered
        copy = OUT / ("tree-%d" % number)
        shutil.rmtree(copy, ignore_errors=True)
        shutil.copytree(tree, copy)
        return copy, case, windows, *link_made_game(copy, case, windows, jobs // copies)
    with concurrent.futures.ThreadPoolExecutor(copies) as pool:
        for made in pool.map(link_copy, enumerate(LINK_CASES + (WINDOWS_CASES if windows else ()))):
            check_case(*made)
            shutil.rmtree(made[0])


def link_made_game(tree, case, windows, jobs):
    """Write a case's game and its missing_known.tsv into a tree and link it there.
    Return (link.py's status, its output, its errors)."""
    (tree / "src" / "made.cpp").write_text(MADE_GAME.replace("@MORE@", case.game))
    (tree / "src" / "more.cpp").write_text(case.more + "\n")
    (tree / "port" / "link" / "missing_known.tsv").write_text(case.known)
    for path in made_programs(tree, True):
        if path.parent.is_dir():
            path.write_bytes(b"an earlier one")         # one an earlier link left must not stay when this one fails
    return link_tree(tree, windows, jobs, case.flags)


def link_tree(tree, windows, jobs, flags=()):
    q = subprocess.run([sys.executable, "-B", "port/link.py", "--tag", "small", "--compiler", "clang", "--reuse", "--jobs", str(jobs)] +
                       ["--windows", "--windows-library", "msvcrt"] * windows + list(flags), cwd=str(tree), capture_output=True, text=True)
    return q.returncode, q.stdout, q.stderr


def made_programs(tree, windows):
    folder = tree / "build" / "port" / "small"
    return [folder / "image-run.elf"] + [folder / "windows" / "image-msvcrt.exe"] * windows


def check_case(tree, case, windows, status, output, errors):
    """Check what a case's link gave: its status, its last line, which programs are there, and whether the network is in
    them. status, output and errors are what link_made_game returned."""
    begins, _, holds = case.end.partition("...")
    last = (output.strip().splitlines() or [""])[-1]
    # a file of a few bytes is the one link_made_game put there, not a program
    made = [path.exists() and path.stat().st_size > 1000 for path in made_programs(tree, windows)]
    left = [path for path, there in zip(made_programs(tree, windows), made) if path.exists() and not there]
    all_made = "the programs", [True] * len(made)
    words, want = {0: all_made, DIFFER_STATUS: all_made, MISSING_STATUS: ("no program", [False] * len(made)),
                   WINDOWS_STATUS: ("the Linux program alone", [True, False])}[case.status]
    check("link: %s: status %d, %s%s" % (case.name, case.status, words, "" if windows else " (Linux alone: no lld-link or no DLLs)"),
          status == case.status and made == want and not left, status, made, left, last, errors[-500:])
    check("link: %s: the last line says it" % case.name, last.startswith(begins) and holds in last and
          "made_unwritten_too" not in last, last)
    without = "--no-online-native" in case.flags
    commands = [(tree / "build/port/small" / folder / "port" / "port__online__online_native.cmd").read_text()
                for folder in ["obj"] + ["windows"] * windows]
    check("link: %s: the network is %s" % (case.name, "left out" if without else "in the program"),
          all((ONLINE_NATIVE_DEFINE in text) != without for text in commands), commands)


def rows_of(path):
    """the rows of one of the link's .tsv lists, each as {a column's name: the text}"""
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def check_whole_case(tree, windows):
    """What the lists of the whole game's link say, and the line of its log that port/online's tests read."""
    folder = tree / "build" / "port" / "small"
    words = (folder / "run-link.log").read_text().splitlines()[1].split()
    check("link: the program's own link is the second line of its log, for port/online's tests",
          words[words.index("-o") + 1] == "build/port/small/image-run.elf" and any(w.startswith("@") for w in words), words)
    summary = (folder / "summary.txt").read_text()
    check("link: both programs ask the system for the same, in the same order", not windows or
          "all ask the system for the same; all make their calls in the same order" in summary, summary[-1500:])
    rows = rows_of(folder / "doubled.tsv")
    check("link: the block writer is the port's in both programs", [
        (r["kept"], r["the Windows programs have it from"]) for r in rows if "zlib_pack_buffer" in r["mangled"]] ==
          [("port", "port/library/encode.c" if windows else "")] and "WRONG" not in summary, rows)
    lacks = {(r["program"], r["mangled"], r["the program comes to it"]) for r in rows_of(folder / "missing.tsv")}
    check("link: what the game never comes to is listed and fails nothing", lacks == {
        (system, name, "no") for system in ["Linux"] + ["Windows"] * windows
        for name in ("?made_unwritten@@YIJJ@Z", "?made_unwritten_too@@YIJJ@Z")}, lacks)


INLINE_CASE = Made("a function written inline in another file", 0, "time: ", "extern long made_inline(long value);\n    size += made_inline(size);",
                   "inline long made_inline(long value) { return value + 3; }")


def check_renamed(whole_tree, windows, jobs):
    """Check that a link after a rename leaves nothing of the old names (port/linker/leftovers.py).
    more.cpp becomes later.cpp. made.cpp calls its inline function, so the link generates a unit for it, a source file
    that makes the compiler emit the function (port/linker/inline_units.py). The port's made_one.c becomes
    made_first.c and made_second.c."""
    tree = OUT / "tree-renamed"
    shutil.rmtree(tree, ignore_errors=True)
    shutil.copytree(whole_tree, tree)
    port_file, folder = tree / "port" / "link" / "made_one.c", tree / "build" / "port" / "small"
    port_file.write_text("int made_one(void);\nint made_one(void) { return 1; }\n")
    check_case(tree, INLINE_CASE, windows, *link_made_game(tree, INLINE_CASE, windows, jobs))
    names = lambda: set(path.relative_to(folder).as_posix() for path in folder.rglob("*") if "more." in path.name or "made_one." in path.name)
    before = names()
    check("renamed: the first link has their objects, and a unit", {"obj/more.o", "keep/more.cpp", "obj/port/port__link__made_one.o"} <=
          before and (not windows or {"windows/obj/more.obj", "windows/keep/more.obj"} <= before), before)
    (tree / "src" / "more.cpp").rename(tree / "src" / "later.cpp")
    port_file.rename(port_file.with_name("made_first.c"))
    port_file.with_name("made_second.c").write_text("int made_two(void);\nint made_two(void) { return 2; }\n")
    for name in ("signatures.tsv", "run.txt"):
        (folder / name).write_text("of an earlier program\n")
    arm = subprocess.run([sys.executable, "-B", "port/compat/not_x86/link_arm.py", "--pc", "small"], cwd=str(tree), capture_output=True, text=True)
    check("renamed: the ARM link says that the PC's has to be made again, and why", arm.returncode == 1 and all(words in arm.stderr for words in (
        "link small again first", "not in the tree any more: more, port/link/made_one", "not in that link: later, port/link/made_first, port/link/made_second")),
          arm.returncode, arm.stdout[-500:], arm.stderr[-500:])
    status, output, errors = link_tree(tree, windows, jobs)
    check("renamed: the next link is whole, and nothing of the old names is left", status == 0 and not names() and
          (folder / "keep" / "later.cpp").is_file(), status, names(), output[-500:], errors[-500:])
    check("renamed: a list that the next link is not asked for, and the report of a run it does not make, are gone",
          not (folder / "signatures.tsv").exists() and not (folder / "run.txt").exists() and (folder / "undefined.tsv").is_file())
    check_no_host_link(tree, jobs)
    shutil.rmtree(tree)


def check_no_host_link(tree, jobs):
    """A second link without host libraries must check the plain image and leave no old program to run."""
    folder = tree / "build" / "port" / "small"
    status, output, errors = link_tree(tree, False, jobs, ["--no-host-link"])
    left = [name for name in ("image-host.elf", "image-run.elf", "image-run.elf.debug") if (folder / name).exists()]
    check("link without host libraries after a full link", status == 0 and not left and "data alignment (image.elf)" in output,
          status, left, output[-500:], errors[-500:])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--quick", action="store_true", help="leave out the links of a made-up game")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (default: 6)")
    args = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    probe.ensure_shims()
    check_reach()
    check_choose()
    check_aside()
    check_own_copies("Linux")
    if probe.windows_tools():
        check_own_copies("Windows")
    check_known()
    if not args.quick:
        check_link(args.jobs)
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
