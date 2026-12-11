<!-- port/link: how to run port/link.py (the port's link and run check),
     its current numbers, and the work it ranks. -->

# The port's link

`port/link.py` compiles every game source file the probe accepts to an
object, adds the port's own code, links one 32-bit image with missing names
allowed, and lists what the image still lacks. With `--run` it also links a
runnable image, starts it on the host and reports the first missing
function the game calls. Its lists rank the platform layer's work and show
the declaration questions the game source still has for a non-Microsoft
link. Nothing here is part of the console build, and nothing here changes
the game source.

## Running it

From any checkout, with Python 3 and the compilers (no Wine):

    python3 port/link.py --compiler clang --run 20                # the port's compiler (clang, msvc-elf); run the image
    python3 port/link.py --compiler clang --run 20 --run-through  # run past missing functions, list them in order
    python3 port/link.py --compiler clang --target linux          # clang with the host's layout
    python3 port/link.py                                          # GCC, the probe's own command
    python3 port/link.py --compiler clang --compare TAG           # what changed since an earlier run
    python3 port/link.py --tag one --files src/actors.cpp         # a few files while working
    python3 port/link/link_test.py                                # link.py's own test (also --compiler gcc)

The compile command is the probe's (`port/probe.py`'s `command()`, with its
defaults: gnu++11 and the fastcall default for clang), with `-c -o` in place
of `-fsyntax-only`. Options: `--tag` (output folder under `build/port/`),
`--jobs` (default 8), `--files`, `--compiler gcc|clang`, `--target` (a
target port/probe.py names, or a triple), `--std` and `--cc` (passed to the
probe's command), `--host-headers`, `--port-flags` (adds `-fcheck-new
-fno-rtti -fno-exceptions` where the probe's command lacks them, as GCC's
does), `--game-build` (defines `GAME_BUILD=1`, as the whole-game build does),
`--define`, `--flag` (to measure a proposed flag), `--compare TAG`,
`--no-keep-inline`, `--run [SECONDS]`, `--run-through`, `--no-host-link`,
`--no-types`, `--reuse`. Without port/probe.py it uses a copy of the
probe's GCC command.

What it writes under `build/port/<tag>/`:

| File | What it holds |
| --- | --- |
| `obj/` | one object and one log per file; `obj/port/` the port's own code |
| `keep/`, `keep.tsv` | the generated units that keep inline-only functions, and which function each kept, in which form (below) |
| `undefined.tsv` | every name the image lacks: symbol, objects that reference it, group, where it is or is not defined |
| `platform-todo.tsv` | the platform names ranked by how many objects reference them, with the calling convention the game calls each with |
| `platform-by-header.tsv` | the same names by the port header that declares them |
| `duplicates.tsv` | names two or more objects define, with sizes and definition sites |
| `type-clashes.tsv` | globals (and, with Microsoft names, functions) whose objects disagree on the type |
| `type-clashes-text.tsv` | the same question from the source text of every file, compiled or not |
| `codegen-fail.txt` | files the probe accepts that do not compile to an object |
| `port-resolved.tsv` | names the game needs that the port's own code defines |
| `shadows.tsv` | names a game object or the port's code defines that the host's runtime also defines |
| `image.elf`, `link.log` | the image, objects only |
| `image-host.elf`, `host-link.log`, `host-check.tsv` | the second link, with the host's start-up code and libraries, and where it disagrees with the groups |
| `stand-ins.s`, `image-run.elf`, `run-link.log` | the third link (the second plus a stand-in for every missing function) |
| `run.log`, `run.txt`, `run-order.tsv` | with `--run`: the run's output, where it stopped, and (`--run-through`) the missing functions in the order the game first calls them |
| `compare.txt` | with `--compare`: files that now build or no longer build, names new and gone |
| `summary.txt`, `results.json` | what is printed, and every file's status |

Groups, decided only by where each name is or is not defined:
game-not-compiled (its definition is in a file that does not compile yet),
game-other-signature, game-not-emitted (defined in a built file whose object
does not define it: `#if GAME_BUILD`, static in its file, or inline where no
generated unit could keep it), game-no-source, platform (declared under
port/platform or port/compat, a library function in config/functions.csv, a
member of a scope the game only declares locally, or declared by no game
file), runtime (the host's 32-bit C and C++ libraries define it, by `nm
-D`), compiler-helper (the compiler's support libraries or the linker
define it). The host link checks the grouping: every name grouped runtime
or compiler-helper must be resolved by it and every other name must not;
`host-check.tsv` lists any name where they disagree.

The port's own code joins every link: every `port/compat/*.c`,
`port/platform/*.c` and `*.cpp`, `port/runtime/*.c`, and `port/link/*.c`
and `*.cpp` (tests left out). C files are built for the host's ABI with the
compiler and flags their folder names (a `RUNTIME_CC` list in one of the
folder's Python files, as port/runtime has), or else clang (GCC with
`--compiler gcc`) and the runtime's flags; C++ files as a game file is.

## Start-up and the run

`port/link/start.cpp` is the port's `main`. The host's start-up code runs
the game's static constructors and then `main`, which calls the game's own
start, `function_12190` (the console build's main), and returns 0.

`--run` links a third image, `image-run.elf`: the host link plus
`stand-ins.s`, generated assembly with one stand-in for each missing
function. A stand-in prints the function's name and its caller and exits
with 99. Missing globals are left at address 0; a fault handler, installed
before the static constructors run, reports the signal, the function and
the address it touched, and exits with 99. `run.txt` says where the run
stopped, by group and source file. With `--run-through` a stand-in whose
name gives its argument bytes (Microsoft's standard and fast call names,
member functions by their Microsoft name) reports its first call, pops its
arguments as the callee would and returns zero (0.0 for a float result), so
the run goes on; `run-order.tsv` lists the missing functions in the order
the game first calls them. A stand-in whose name does not give its
argument bytes (Linux names) still stops the run.

Where the run stops today (the port's compiler, the lanes' layers below):
the start-up's system calls all reach lane 4's runtime, and the first
missing function is the graphics device's creation, called from
`function_12490` (`src/unknown_01cf50.cpp`). With `--run-through` the run
goes through it and one more graphics set-up call (both in that file), and
the game's start returns: exit 0. With main's seeds only, the GCC run stops
at `function_12190` (its file does not compile with them) and clang's linux
run faults in a static constructor in `src/globals.cpp` that reads a
missing global.

`link_test.py` builds small objects with Microsoft-named calls of each
convention, links them with link.py's stand-ins and checks the stop, the
fault report and the run-through (each call reported once, in order, with
the stack pointer unchanged across the calls). It builds at -O0: with
optimisation the compiler may defer a caller's argument pops, so the stack
check would not show a stand-in's mistake.

## Inline-only functions

A function that is inline (`inline`, `__inline`, `__forceinline`) in its own
file and called from other files gets no out-of-line copy: no compiler
emits an inline function its own file does not call. The port's compiler
had 67 such names missing at the start of round 297.

link.py keeps them without changing the game source. For each built file
that defines one, it compiles a generated unit, `keep/<file>.cpp`, that
includes the game file and then uses each function: it takes the
function's address (a plain name), or passes it to a typed template (an
overloaded name), or, for `__forceinline` functions, constructors and
virtual members, which clang does not emit out of line from an address
(Microsoft's address of a virtual member is a call thunk), calls it with
placeholder arguments after `#define __forceinline inline`. The unit's
object replaces the file's own when it defines every name the file's
object did; `keep.tsv` says which form kept each function.
`-fmacro-prefix-map` (and clang's `-fno-file-reproducible`) keep the
included file's `__FILE__` spelled as the file's own compile spells it.
`--no-keep-inline` leaves the units out.

| The port's compiler, the lanes' layers | not emitted | image |
| --- | --- | --- |
| no units (`--no-keep-inline`) | 68 | 8.9 MB |
| units (the default): 63 kept in 47 files | 5 | 8.9 MB |
| units and `--game-build` | 0 | 8.9 MB |
| `--flag -femit-all-decls` instead (measured in round 297) | 16 | 14.2 MB (68 MB of objects) |

The five left by default are drafts inside `#if GAME_BUILD` that other files
call; `--game-build` compiles them. No compiler flag does what the units
do: `-femit-all-decls` emits every inline function of every file
(header ones too), still not `__forceinline` ones, and its extra copies
call two more platform names.

On clang's linux target three inline constructors stay missing: the Linux
ABI's compilers name a constructor twice (complete and base object), and
clang emits an inline one's complete-object name as an alias it drops when
nothing in the file uses it. The Microsoft names have one name per
constructor, so the port's compiler does not meet this.

## Current numbers (2026-12-11, 1,824 game files)

Main has only the compiler seeds (`port/compat/msvc.h` and `xmmintrin.h`, no
probe.py, no platform layer). The port's layers are on the lanes' branches
(lane 12's compiler layer and probe at eb502074b, lane 4's system, sound and
graphics headers and runtime at 38b9a20bd, lane 14's networking, online and
voice headers at 76f1724e3); the "layers" rows link main's game source with
them, read-only.

| Tree, compiler | Objects | Undefined | not compiled | not emitted | no source | platform | runtime | helper | Duplicates | The run |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| main, GCC (the probe's command) | 280 | 180 | 145 | 0 | 1 | 3 | 27 | 4 | 0 | stops at `function_12190` |
| main, clang linux | 886 | 1,846 | 1,777 | 4 | 2 | 7 | 53 | 3 | 1 | faults in a static constructor |
| layers, clang msvc-elf (the port's compiler) | 1,822 | 455 | 17 | 5 | 2 | 310 | 117 | 4 | 0 | stops at the first graphics call |
| the same with `--game-build` | 1,822 | 450 | 17 | 0 | 2 | 310 | 117 | 4 | 0 | through it: exit 0 |
| layers, clang linux | 1,818 | 570 | 45 | 8 | 2 | 385 | 126 | 4 | 3 | stops at an inline constructor |
| layers, GCC | 337 | 427 | 247 | 0 | 3 | 69 | 101 | 7 | 0 | stops at `function_12190` |

Every file the probe accepts compiles to an object (no code generation
failures in any row), every run links (the port's compiler: an 8.9 MB
image), and in every run the host link agrees with the groups. The port's
own code (lane 12's C runtime and lane 4's runtime) defines 102 names the
msvc-elf objects need; 64 of the runtime names are needed only by that
code. The runtime is written for the port's compiler: its names are
Microsoft's, so in the GCC and clang linux links it builds but resolves
few names.

**The two files that do not compile with the port's compiler** hold all 17
of its missing game names:

| File | First error | What it needs |
| --- | --- | --- |
| `unknown_12a1b0.cpp:2460` (16 names) | an `inline` declaration after the function's definition | a game-source question |
| `unknown_2d7aa0.cpp:27` (1 name) | a `FILE *` compared with 0 by `>` | a game-source question (port/README.md) |

## The platform layer's work

No name the port's system-service headers declare (threads, memory,
settings, files, input, times) is missing from the port compiler's link any
more: lane 4's runtime defines every one the game's objects call. The 310
platform names left are the graphics, sound, networking, online and voice
headers' names and 29 names no port header declares (library functions the
game declares itself, members of scopes it declares only locally); 301 of
them are standard calls. They are ranked by how many objects reference
each in the generated `platform-todo.tsv`, and the run's `run-order.tsv`
gives the order in which the start-up reaches them. By the header that
declares them (`platform-by-header.tsv`):

| Header | Names | Objects that use any |
| --- | --- | --- |
| graphics_device.h | 48 | 41 |
| xonline.h | 89 | 21 |
| xtl_net.h | 36 | 14 |
| graphics_push.h | 17 | 8 |
| sound_device.h | 55 | 8 |
| graphics_setup.h | 15 | 1 |
| xhv.h | 21 | 1 |
| no port header: library functions the game declares itself (config/functions.csv) | 14 | 6 |
| no port header: other names the game declares itself, or none does | 15 | 8 |

## Declaration questions for the game source

A Microsoft name carries the type, so the port's compiler links these as
the console does; a Linux-named link (GCC, clang's linux target) gets one
symbol for each:

- `g_45dbc0`: `extern const real g_45dbc0 = 1.f;` (`src/unknown_141590.cpp:322`,
  declared so at `src/unknown_12efb0.cpp:78`) and `PRIVATE real const volatile
  g_45dbc0 = 1.0f;` (`src/unknown_1887d0.cpp:128`): two definitions.
- `g_468778`: `vector2f *` (`src/unknown_1b0cd0.cpp:72`, declared at
  `src/unknown_0de080.cpp:45`) and `point2f *` (`src/vehicles.cpp:519`,
  declared at `src/unknown_1a83e0.cpp:8`, `unknown_1a9b50.cpp:427`,
  `unknown_1f6090.cpp:157`, `unknown_256bd0.cpp:36`, `unknown_257d00.cpp:1339`,
  `unknown_298c30.cpp:1532`): two definitions.
- `g_485ac0`: `word` (`src/unknown_0167a0.cpp:310`, declared at
  `src/unknown_01cf50.cpp:1958`) and `short` (`src/unknown_12b070.cpp:143`,
  declared at `src/unknown_075870.cpp:737`, `unknown_075fc0.cpp:8`,
  `unknown_137dd0.cpp:51`): two definitions.
- `object_get(long)`: inline, returning `s_object *` (`src/unknown_29f5b0.cpp:83`)
  and `s_slot_object_view *` (`include/slot_handler.h:466`, 73 objects).
- `unit_try_and_get(long)`: inline, returning `s_object *`
  (`src/unknown_29f5b0.cpp:687`) and `s_unknown_225f80_unit *`
  (`src/unknown_225f80.cpp:90`).

The last two bodies agree today, so a Linux link that keeps one copy
works.

## Toolchain notes

- **GNU ld for Microsoft names.** ld.lld reads the `@@` in a Microsoft name
  (`?f@@YAXH@Z`) as a symbol version. It cannot leave such a name unresolved
  even with `--unresolved-symbols=ignore-all`, and it merges overloads:
  `f(int)` and `f(float)` both become `?f`, and both calls go to one
  address, with no error. GNU ld keeps the whole names. link.py links
  Microsoft-named objects (the msvc-elf target) with GNU ld (`ld.bfd`, or
  `-fuse-ld=bfd` through clang).
- **`-no-pie`.** Code for Microsoft's targets is not position-independent.
  The host's compiler drivers link a position-independent executable by
  default; the msvc-elf objects then link only with text relocations (the
  code patched at load time). With `-no-pie` they link cleanly. The host
  link uses it for every target.
- **`-fcheck-new`.** A new-expression tests the allocation for null before
  it constructs, as the console's code does; without it clang drops that
  test and the game's own (port/README.md). It is in the probe's clang
  flags; `--port-flags` adds it for GCC.
- **`-fno-rtti -fno-exceptions`.** The console build has neither, and the
  game uses neither. Without them the msvc-elf target fails in clang's back
  end (Microsoft's type information and exception tables have no ELF
  form); both are in the probe's clang flags.
- **The fastcall default reaches the platform layer.** The port compiles
  every file as the console build does, with fastcall as the default
  convention, so a platform function declared without a convention of its
  own is a fast call, and its name says so (`@Name@N`); one declared
  `WINAPI` is a standard call (`_Name@N`, N the bytes of its arguments).
  The native code must use the convention the game calls with
  (`platform-todo.tsv`'s convention column).
- **Microsoft names keep a global's type.** A Microsoft object name carries
  a global's type and a function's return type and convention; a Linux name
  carries neither. Two files that give one global two types are two symbols
  in the console build and in an msvc-elf link, and one clashing symbol in a
  Linux-named link. `type-clashes.tsv` lists these cases.
- **Compiler helpers.** clang's code for Microsoft's targets calls
  Microsoft's helpers for 64-bit division and for large stack frames, which
  no host library has; the port's C runtime defines them.
- **The port's definitions come first.** Every link puts the objects
  (game and port) before the libraries, so a name the port's runtime
  defines is taken from it, not from a library: the runtime's print
  functions (`_vsnprintf`, `_vsnwprintf`) carry Microsoft's float print,
  and a Windows link must take them from the runtime too. `shadows.tsv`
  lists every name the port's code or a game object defines that the
  host's runtime also defines (none on this host).

## What the link needs next

In order of what each brings in (the port's compiler, the lanes' layers):

1. Native code for the graphics device, in the order the run reaches the
   calls (`run-order.tsv`), so the run gets past the start-up; then the
   rest of `platform-todo.tsv` in its order (graphics first: 41 objects use
   `graphics_device.h`).
2. Answers to the two files above (17 missing game names) and to the
   declaration questions (needed by any Linux-named link).
3. `GAME_BUILD=1` as the port's default (`--game-build`): the five drafts
   other files call are then emitted, and no inline-only name is missing.
4. The host's C library provides the remaining runtime names (`memset`,
   `memcpy`, `sqrt`, `cos`, `sin` are the most used); the C library notes
   in port/README.md (`qsort`'s order, the math functions' last bits) apply
   to them.
