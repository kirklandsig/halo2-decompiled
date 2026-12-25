#!/usr/bin/env python3
"""port/link/whole_test.py: checks of port/link/whole.py, and of what port/link.py makes of its answers: no program lacks a
function the game can come to, and of a name the port and the game both define both systems' programs hold the same one.

Every source file here is made up by the test. The checks:

- reach: which of the functions nobody has written a program comes to, for Linux and for Windows objects, plain and
  optimised: by a call, through a function of the file's own, a table of functions, a class's virtual functions, a
  static object's constructor, an inline function two files have; and not what only an uncalled function names;
- choose: the rule for a name both sides define, case by case;
- aside: a program linked from the objects the rule leaves, with the port's files first and with the game's first:
  it runs the body the rule names (Linux), or its map names that body's file (Windows);
- known: the two lists of known names are readable, each row is about the source as it is, and is found for a link with
  Linux names;
- link: port/link.py itself on a made-up game of one file, for both systems: a whole one, one with a hole, the hole
  accepted, and the link told to go on; the network, which is in a program unless it is left out; and a game that asks
  Linux for one function and Windows for another, or makes two calls the other way round, which the last line must name.

    python3 port/link/whole_test.py              # all, about a minute
    python3 port/link/whole_test.py --quick      # without the last one, seconds

Products go under build/port/whole-test/. Exit status 0 when every check passes, else 1.
"""
import argparse
import concurrent.futures
import itertools
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "whole-test"
sys.path.append(str(ROOT / "port"))
import linker  # noqa: E402,F401  (puts port/link/ in reach)
import inside  # noqa: E402
import whole  # noqa: E402
from linker.commands import ONLINE_NATIVE_DEFINE, base_command, load_probe  # noqa: E402
from linker.doubled import doubled_names, known_as_spelled, set_doubles_aside, whole_known  # noqa: E402
from linker.names import bare_name, demangle_all  # noqa: E402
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
        q = subprocess.run(command(target) + [level, "-c", "-o", str(got[name]), str(src)], cwd=str(ROOT), capture_output=True, text=True)
        if q.returncode:
            raise SystemExit("whole_test.py: %s does not compile: %s" % (src, q.stderr[-1500:]))
    return got


def program_of(objects):
    """whole.Program over objects by their names, with each name as the ELF objects spell it"""
    return whole.Program([(name, path.read_bytes()) for name, path in objects.items()],
                         windows_elf_name if str(next(iter(objects.values()))).endswith((".msvc-O0.o", ".msvc-O2.o")) else str)


# ---- reach ----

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
extern "C" int __cdecl main(int, char **) __asm__("main");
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
        # the C name main as each kind of object has it
        texts = {n: t.replace('__asm__("main")', '__asm__("%s")' % ("main" if target == "msvc-elf" else "_main")) for n, t in REACH.items()}
        program = program_of(compiled(folder, texts, target, level))
        open_, came = program.walk(["main"])
        names = {n: bare_name(d) for n, d in demangle_all(set(program.named)).items()}
        lacks = {names[n] for n in program.named if names[n].startswith("unwritten") and program.definition(n) is None}
        got = {names[n] for n in open_ if names.get(n, "").startswith("unwritten")}
        want = {n for n in lacks if "uncalled" not in n}
        what = "%s, %s" % ("Linux" if target == "msvc-elf" else "Windows", "optimised" if level == "-O2" else "plain")
        check("reach (%s): the %d functions and variables the program comes to, and not the 3 it does not" % (what, len(want)),
              got == want and len(want) == 11 and len(lacks) == 14, "wrongly", sorted(got - want), "missed", sorted(want - got),
              "of", sorted(lacks))
        one = next(n for n in open_ if names.get(n) == "unwritten_own")
        way = [bare_name(d) for n in program.way(came, open_[one]) for d in demangle_all([n]).values()]
        check("reach (%s): the way there is told" % what, [w.lstrip("_") for w in way[:2]] == ["own", "main"], way)


# ---- the rule ----

def rule(texts, folder, target, level="-O0"):
    objects = compiled(folder, texts, target, level)
    program = program_of(objects)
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


def check_choose():
    folder = OUT / "choose"
    folder.mkdir(parents=True, exist_ok=True)
    for (n, (what, game, port, word, want)), target in itertools.product(enumerate(CASES), ("msvc-elf", "msvc")):
        here = folder / str(n)
        here.mkdir(exist_ok=True)
        texts = {"game": GAME_HEAD + game, "port": GAME_HEAD + port,
                 "start": main_text(sorted(want), " + also(count)" if "also" in game else "").replace(
                     "@MAIN@", "main" if target == "msvc-elf" else "_main")}
        objects, program, doubles = rule(texts, here, target)
        plain = {k: bare_name(d) for k, d in demangle_all(set(program.named) | set(doubles)).items()}
        known = {k: (word, "a reason") for k in doubles} if word else {}
        missing = {k for k, d in plain.items() if d.startswith("unwritten")}
        rows = whole.choose(program, ["main"], doubles, missing, known)
        states = {r.state for r in rows}
        check("choose (%s): %s" % ("Linux" if target == "msvc-elf" else "Windows", what),
              {plain[r.name]: r.kept for r in rows} == want and
              (states == {"new"} if word is None else states == {""} if word == whole.ALWAYS_PORT else "says" in min(states)),
              rows)
        # the other system's answer stands, whatever this one's objects would give
        if n == 0:
            settled = {r.name: r._replace(kept=whole.PORT, why="settled") for r in rows}
            again = whole.choose(program, ["main"], doubles, missing, known, settled)
            check("choose (%s): what the other link has settled stands" % target, [r.kept for r in again] == [whole.PORT], again)


def check_aside():
    folder = OUT / "aside"
    if folder.exists():
        shutil.rmtree(folder)
    tools = probe.windows_tools()
    texts = {"port": GAME_HEAD + "extern long turned; long packer(long v) { long i, sum = turned; for (i = 0; i < v; i++) sum += 7; return sum; }",
             "start": GAME_HEAD + "long turned; extern \"C\" int __cdecl main(int, char **) __asm__(\"@MAIN@\");\n"
             "int __cdecl main(int count, char **) { return (int)packer(count * 6); }\n"}
    for case, body, want in (("whole", "return v + 1", 7), ("open", "return unwritten(v)", 42)):
        for target in ("msvc-elf", "msvc"):
            if target == "msvc" and not tools:
                print("ok   aside (Windows): skipped, no lld-link and its tools")
                continue
            here = folder / (case + target)
            here.mkdir(parents=True)
            named = dict(texts, start=texts["start"].replace("@MAIN@", "main" if target == "msvc-elf" else "_main"),
                         # the game's file calls the function itself too: that call must reach the one that is kept
                         game=GAME_HEAD + "long packer(long v) { %s; }\nlong reader(long v) { return packer(v); }" % body)
            objects, program, doubles = rule(named, here, target)
            missing = {n for n in program.named if "unwritten" in n}
            rows = whole.choose(program, ["main"], doubles, missing, {})
            spell = (lambda n: n) if target == "msvc-elf" else windows_coff_name
            for order in (("port", "game", "start"), ("game", "port", "start")):
                paths = set_doubles_aside(rows, doubles, list(order), [objects[o] for o in order], here / "-".join(order),
                                               inside.Elf if target == "msvc-elf" else inside.Coff, spell)
                program_file = here / ("-".join(order) + (".elf" if target == "msvc-elf" else ".exe"))
                if target == "msvc-elf":
                    q = subprocess.run(["clang++", "--target=i686-linux-gnu", "-no-pie", "-fuse-ld=bfd", "-o", str(program_file)] +
                                       [str(p) for p in paths] + ["-Wl,--unresolved-symbols=ignore-all"], capture_output=True, text=True)
                    status = subprocess.run([str(program_file)], timeout=30).returncode if q.returncode == 0 else q.stderr
                    check("aside (Linux): %s, with the %s's file first, the program runs the %s's body" % (
                        "the game's is whole" if case == "whole" else "the game's has a hole", order[0], "game" if case == "whole" else "port"),
                        status == want, status)
                else:
                    q = subprocess.run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:main", "/NODEFAULTLIB",
                                        "/SAFESEH:NO", "/FORCE:UNRESOLVED", "/MAP:" + str(program_file) + ".map",
                                        "/OUT:" + str(program_file)] + [str(p) for p in paths], capture_output=True, text=True)
                    owner = windows_map(Path(str(program_file) + ".map"))[1]
                    home = {v for k, v in owner.items() if "packer" in k}
                    check("aside (Windows): %s, with the %s's file first, the program holds the %s's body" % (
                        "the game's is whole" if case == "whole" else "the game's has a hole", order[0], "game" if case == "whole" else "port"),
                        q.returncode == 0 and "duplicate" not in q.stdout + q.stderr and
                        [h.split(".")[0] for h in home] == ["game" if case == "whole" else "port"], home, q.stdout + q.stderr)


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
        written = [p.name for p, t in texts.items() if p.parent == ROOT / "src" and has_body(t, ident)]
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
double made_number;
long made_first(long value) { return value + 1; }
long made_second(long value) { return value * 2; }
byte made_room[64];
/* what the port's start asks the game for */
long g_415440; char *g_415444, *g_415448, *g_415460, *g_4154d8, *g_46fbf0; unsigned long g_445470;
/* and its sound while the game waits for the driver (port/sound/waits_game.cpp) */
struct s_game_options *g_current_game_options;
void sound_system_update_while_waiting(void) {}
bool cutscene_is_playing(void) { return false; }
/* and for a player who aims with the mouse itself (port/window/mouse_look.cpp) */
struct s_record_pool *g_player_records, *g_object_headers;
struct s_tag_header_globals *g_globals_tag;
struct s_player_control_globals_view *g_player_control_globals;
struct s_game_time_globals *g_game_time_globals;
byte g_input_gamepad_globals[0x1bc];
float unit_zoom_level_scale(long, short) { return 1.0f; }
bool input_is_using_flight_controls(long) { return false; }
void player_control_update_action_flags(struct s_player_input_sample_view *, struct s_player_menu_buttons const *) {}
void program_run()
{
    long size = sizeof(made_room);
    zlib_pack_buffer(made_room, &size, made_room, 4, 0, 0, 0, 0);
    @MORE@
}
"""


def made_tree(name):
    """a tree of its own with the port as it is here and a game of one file"""
    tree = OUT / ("tree-" + name)
    tree.mkdir(parents=True, exist_ok=True)
    for folder in ("port", "include"):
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


def check_link(jobs):
    tree = made_tree("small")
    windows = bool(probe.windows_tools() and probe.windows_dll_dir(argparse.Namespace(windows_dlls=None)))
    row = "?made_unwritten@@YIJJ@Z\treached\tmade up\n"
    hole = "size += made_unwritten(size);"
    # what a compiler does by itself where one system's C library has a function that the other's lacks
    apart = "\n#ifdef __ELF__\n    made_number = floor(made_number);\n#else\n    made_number = ceil(made_number);\n#endif\n"
    # and where it works out the arguments of one call from the other end
    order = "\n#ifdef __ELF__\n    size += made_first(size), size += made_second(size);\n#else\n    size += made_second(size), size += made_first(size);\n#endif\n"
    for case, more, known, flags, want in (
            ("a whole game", "", "", [], 0), ("a game with a hole", hole, "", [], 4),
            ("a hole that is accepted, and no network", hole, row, ["--no-online-native"], 0), ("a hole, and the link told to go on", hole, "", ["--allow-missing"], 0),
            ("a hole accepted only as long as nothing comes to it", hole, row.replace("reached", "not reached"), [], 4),
            *([("a game that asks each system for another function", apart, "", [], 0),
               ("a game that makes two calls the other way round on one system", order, "", [], 0)] if windows else [])):
        (tree / "src" / "made.cpp").write_text(MADE_GAME.replace("@MORE@", more))
        (tree / "port" / "link" / "missing_known.tsv").write_text(known)
        for path in (tree / "build/port/small/image-run.elf", tree / "build/port/small/windows/image-msvcrt.exe"):
            # one an earlier link left must not stay when this one fails
            if path.parent.is_dir():
                path.write_bytes(b"an earlier one")
        q = subprocess.run([sys.executable, "-B", "port/link.py", "--tag", "small", "--compiler", "clang", "--reuse", "--jobs", str(jobs)] +
                           (["--windows", "--windows-library", "msvcrt"] if windows else []) + flags, cwd=str(tree), capture_output=True, text=True)
        last = (q.stdout.strip().splitlines() or [""])[-1]
        made = [p.stat().st_size > 1000 if p.exists() else None for p in (
            [tree / "build/port/small/image-run.elf"] + ([tree / "build/port/small/windows/image-msvcrt.exe"] if windows else []))]
        named = "made_unwritten (from program_run" in last and "made_unwritten_too" not in last
        right = q.returncode == want and made == [True if not want else None] * len(made) and (
            last.startswith("failed: ") and named if want else
            last.startswith("NOT A WHOLE GAME: ") and named and (last.count("made_unwritten (") == 1 + windows) if "--allow-missing" in flags else
            last.startswith("NOT THE SAME GAME ON BOTH SYSTEMS: ") and "program_run (src/made.cpp) asks for floor on Linux and ceil on Windows" in last
            if more == apart else
            last.startswith("NOT THE SAME GAME ON BOTH SYSTEMS: ") and
            "program_run (src/made.cpp) calls made_first on Linux where it calls made_second on Windows" in last if more == order else
            last.startswith("time: ") and ("all ask the system for the same; all make their calls in the same order" in q.stdout or not windows))
        check("link: %s: status %d, %s%s" % (case, want, "the last line names the function, no program" if want else
                                             "programs, and the last line names the function" if more in (apart, order) else "a program", "" if windows else " (Linux alone: no lld-link or no DLLs)"),
              right, q.returncode, made, last, q.stderr[-500:])
        commands = [(tree / "build/port/small" / folder / "port" / "port__online__online_native.cmd").read_text()
                    for folder in ["obj"] + ["windows"] * windows]
        check("link: %s: the network is %s" % (case, "left out" if "--no-online-native" in flags else "in the program"),
              all((ONLINE_NATIVE_DEFINE in text) == ("--no-online-native" not in flags) for text in commands), commands)
        if case == "a whole game":
            words = (tree / "build/port/small/run-link.log").read_text().splitlines()[1].split()
            check("link: the program's own link is the second line of its log, for port/online's tests",
                  words[words.index("-o") + 1] == "build/port/small/image-run.elf" and any(w.startswith("@") for w in words), words)
            rows = [r.split("\t") for r in (tree / "build/port/small/doubled.tsv").read_text().splitlines()[1:]]
            check("link: the block writer is the port's in both programs", [(r[2], r[9]) for r in rows if "zlib_pack_buffer" in r[1]] ==
                  [("port", "port/library/encode.c" if windows else "")] and "WRONG" not in q.stdout, rows)
            lacks = {(r.split("\t")[0], r.split("\t")[2], r.split("\t")[3]) for r in
                     (tree / "build/port/small/missing.tsv").read_text().splitlines()[1:]}
            check("link: what the game never comes to is listed and fails nothing", lacks == {
                (system, name, "no") for system in ["Linux"] + ["Windows"] * windows
                for name in ("?made_unwritten@@YIJJ@Z", "?made_unwritten_too@@YIJJ@Z")}, lacks)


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
    check_known()
    if not args.quick:
        check_link(args.jobs)
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
