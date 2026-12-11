<!-- port/link: how to run port/link.py (the port's link and run check),
     its current numbers, and the work it ranks. -->

# The port's link

`port/link.py` compiles every game source file the probe accepts to an
object, adds the port's own code, links one 32-bit image with missing names
allowed, and lists what the image still lacks. With `--run` it also links a
runnable image, starts it on the host and reports the first missing
function the game calls, or, with `--run-through`, every missing function
in the order the game first calls them. Its lists rank the platform layer's
work and show the declaration questions the game source still has for a
non-Microsoft link. Nothing here is part of the console build, and nothing
here changes the game source.

## Running it

From any checkout, with Python 3 and the compilers (no Wine):

    python3 port/link.py --compiler clang --run 20                # the port's compiler (clang, msvc-elf); run the image
    python3 port/link.py --compiler clang --run 60 --run-through --fake-objects --game-build
                                                                  # run past missing functions, list them in order
    python3 port/link.py --compiler clang --target linux          # clang with the host's layout
    python3 port/link.py                                          # GCC, the probe's own command
    python3 port/link.py --compiler clang --compare TAG           # what changed since an earlier run
    python3 port/link.py --tag one --files src/actors.cpp         # a few files while working
    python3 port/link/link_test.py                                # link.py's own test (also --compiler gcc, --target linux)

The compile command is the probe's (`port/probe.py`'s `command()`, with its
defaults: gnu++11 and the fastcall default for clang), with `-c -o` in place
of `-fsyntax-only`. Options: `--tag` (output folder under `build/port/`),
`--jobs` (default 8), `--files`, `--compiler gcc|clang`, `--target` (a
target port/probe.py names, or a triple), `--std` and `--cc` (passed to the
probe's command), `--host-headers`, `--port-flags` (adds `-fcheck-new
-fno-rtti -fno-exceptions` where the probe's command lacks them, as GCC's
does), `--game-build` (defines `GAME_BUILD=1`, as the whole-game build does),
`--define`, `--flag` (to measure a proposed flag), `--compare TAG`,
`--no-keep-inline`, `--online-native` (port/online's native families too),
`--run [SECONDS]`, `--run-through`, `--fake-objects`, `--no-global-stand-ins`,
`--no-rename` (to measure what the renamed link fixes), `--no-host-link`,
`--no-types`, `--reuse`. Without port/probe.py it uses a copy of the
probe's GCC command.

What it writes under `build/port/<tag>/`:

| File | What it holds |
| --- | --- |
| `obj/` | one object and one log per file; `obj/port/` the port's own code |
| `keep/`, `keep.tsv` | the generated units that keep inline-only functions, and which function each kept, in which form (below) |
| `link-objects/` | Microsoft-named links: the objects as linked, their names' `@` replaced (below) |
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
| `stand-ins.s`, `image-run.elf`, `run-link.log` | the third link (the second plus a stand-in for every missing function and global) |
| `globals.tsv`, `globals/` | the missing globals: each one's size, how it was sized, and the declaration a game file using it sees; the units that measured them |
| `fake-objects.tsv` | with `--fake-objects`: the creating calls and where their pointer-to-pointer arguments are |
| `run.log`, `run.txt`, `run-order.tsv` | with `--run`: the run's output, where it stopped (and the code addresses on its stack), and (`--run-through`) the missing functions in the order the game first calls them |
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
`port/platform/*.c` and `*.cpp`, `port/runtime/*.c` and `*.cpp`,
`port/online/*.c` and `*.cpp`, and `port/link/*.c` and `*.cpp`. Tests are
left out: `*_test.*` and their helpers `*_test_*.*` (port/online's
`online_native_test_host.c`). C files are built for the host's ABI with the
compiler and flags their folder names (a `RUNTIME_CC` list in one of the
folder's Python files, as port/runtime and port/online have), or else clang
(GCC with `--compiler gcc`) and the runtime's flags; C++ files as a game
file is. `--online-native` adds port/online's `PORT_ONLINE_NATIVE` to that
folder's files, as its README says, so its native families replace their
offline answers.

## Start-up and the run

`port/link/start.cpp` is the port's `main`. The host's start-up code runs
the game's static constructors and then `main`, which calls the game's own
start, `function_12190` (the console build's main), and returns 0.

`--run` links a third image, `image-run.elf`: the host link plus
`stand-ins.s`, generated assembly with one stand-in for each missing
function and each missing global.

- A function's stand-in prints the function's name and its caller and exits
  with 99. With `--run-through`, one whose name gives its argument bytes
  (Microsoft's standard and fast call names, C++ functions by their
  Microsoft name; every Linux name when the compiler defines the
  conventions away) reports its first call, pops its arguments as the
  callee would and returns zero (0.0 for a float result), so the run goes
  on; `run-order.tsv` lists the missing functions in the order the game
  first calls them.
- With `--fake-objects` such a stand-in also stores, through each argument
  its declaration gives as a pointer to a writable pointer (`T **`, the way
  a creating call hands back its object), the address of a fresh
  zero-filled 4 KB block. The declaration is the one the game is compiled
  with (a port header's first, then the game's own; typedefs followed), and
  each argument's place comes from the convention (stack, `ECX`, `EDX`).
  Without it the graphics device's creation leaves the device pointer null
  and the game's start-up gives up at once.
- A missing global gets a zero-filled stand-in (16-byte aligned), so the run
  reads zero where it used to fault at address 0. Its size is the
  compiler's: a unit includes a game file that uses the global and declares
  `char[sizeof(name)]` (access checks off, for a class's static member). An
  array declared without a bound gives only its element's size; its
  stand-in covers the highest constant offset the objects add to it (read
  from their relocations) and at least 4 KB, as does a global whose type
  is incomplete in the file that uses it (10 on main with clang's linux
  target, 1 with GCC, none with the lanes' layers; `globals/<file>.log`
  keeps each attempt's errors). `globals.tsv` lists each one
  with its size, how it was sized and the declaration (file and line).
  Virtual tables and type information are left at 0 (a zeroed table would
  only move the fault). `--no-global-stand-ins` leaves every global at 0.
- A fault handler, installed before the static constructors run, reports
  the signal, the faulting function, the address it touched and the code
  addresses among the stack's top 24 words (the calls that led there, and
  some stale ones), and exits with 99. At the time limit the run gets
  SIGTERM, which the handler reports the same way (passed on to the main
  thread when another thread catches it), so `run.txt` says where a run
  that does not end was.

When the compiler keeps Microsoft's conventions (clang reads the keywords;
lane 12's GCC layer maps them to GCC's attributes), a Linux name, which
records no convention, does not tell a stand-in how to return, so with GCC
and clang's linux target every stand-in stops the run. link.py asks the
preprocessor whether the conventions are defined away (main's seed header
does).

`link_test.py` builds small objects with Microsoft-named calls of each
convention, links them with link.py's stand-ins and checks: the stop, the
fault report, the run-through (each call reported once, in order, with the
stack pointer unchanged across the calls), the stand-in objects (in a
register and on the stack), the global stand-ins and their sizes, two
classes' member functions of one name defined in two objects (the renamed
link), and the time-limit report. It builds at -O0: with optimisation the
compiler may defer a caller's argument pops, so the stack check would not
show a stand-in's mistake. `--no-rename` shows the names check failing.

### Where the run stops (the port's compiler, the lanes' layers below)

| Build | Missing functions the run goes through | Where it ends |
| --- | --- | --- |
| default, `--run` | 0 | the graphics device's creation (`function_12490`, `src/unknown_01cf50.cpp`) |
| `--run-through --fake-objects` | 9 (8 platform) | a null pointer in `function_1a6ea0` (`src/unknown_1a58b0.cpp:325`): the AI start-up reads a kind 1 behaviour handler's children, which `g_47e548` has only under `#if GAME_BUILD` (`src/actor_behavior.cpp:179`) |
| the same with `--game-build` | 11 (9 platform) | a null pointer in `voice_xhv_get_runtime_parameters` (`src/network_voice.cpp:127`): the sound effects are not set up, because `looping_sound_controllers_initialize` (in `src/unknown_12a1b0.cpp`, which does not compile) has a stand-in that returns false, so `function_1253d0` never starts the sound driver |
| the same, and the two files that do not compile changed in a scratch copy | 54 (53 platform) | still going at the time limit, in a loop that draws frames: stopped at 5, 12, 25 and 45 s it was in the frame's set-up and clear (`src/unknown_01cf50.cpp`), the texture cache (lane 4's `XPhysicalProtect`), the controllers and the map load request, and it calls no missing function it has not called before |

Before the renamed link (`--no-rename`) the run went to the wrong function
after the second missing call: the game's graphics device release went to
port/online's voice engine release, and the run faulted outside the image's
code (below).

## Microsoft names and the linkers

A Microsoft name such as `?v3@c_main_menu_screen@@UAEXXZ` carries `@`, and
both linkers read `name@rest` as a symbol version of `name`. GNU ld makes
the names of every class's function `v3` (with no parameters) one symbol
`?v3`: two definitions clash (908 "multiple definition" errors in the
port's link, every class's numbered virtual slots `v0` to `v19`,
`get_load_proc`, `update`, `cast_ray` and others), and with
`--allow-multiple-definition` the first definition silently takes every
call. ld.lld cannot leave such a name unresolved at all. So link.py links a
Microsoft-named image from copies of the objects (`link-objects/`, made with
`objcopy --redefine-syms`) whose names have `@` replaced by a character no
name uses (`~` today), puts the same names in its stand-ins, and turns
every name it reads back from the link back into the real one. The game's
objects and every list keep the real names.

## Inline-only functions

A function that is inline (`inline`, `__inline`, `__forceinline`) in its own
file and called from other files gets no out-of-line copy: no compiler
emits an inline function its own file does not call.

link.py keeps them without changing the game source. For each built file
that defines one, it compiles a generated unit, `keep/<file>.cpp`, that
includes the game file and then uses each function: it takes the
function's address (a plain name), or passes it to a typed template (an
overloaded name), or, for `__forceinline` functions, constructors and
virtual members, which clang does not emit out of line from an address,
calls it with placeholder arguments after `#define __forceinline inline`.
The unit's object replaces the file's own when it defines every name the
file's object did; `keep.tsv` says which form kept each function.
`--no-keep-inline` leaves the units out. On the port's compiler 64 are kept
in 47 files; the 5 left are drafts inside `#if GAME_BUILD` that other files
call (`--game-build` compiles them). No compiler flag does what the units
do (`-femit-all-decls` still misses 16, measured in round 297).

On clang's linux target three inline constructors stay missing: the Linux
ABI names a constructor twice (complete and base object), and clang emits
an inline one's complete-object name as an alias it drops when nothing in
the file uses it. The port's compiler (one name per constructor) does not
meet this.

## Current numbers (2026-12-11, 1,824 game files)

Main has only the compiler seeds (`port/compat/msvc.h` and `xmmintrin.h`, no
probe.py, no platform layer). The port's layers are on the lanes' branches:
lane 12's compiler layer and probe at 7c4d7a7da, lane 4's system, sound and
graphics headers and runtime at 8292a5ea3, lane 14's networking, online and
voice headers and port/online at b91f49cce. The "layers" rows link main's
game source with them, read-only.

| Tree, compiler | Objects | Undefined | not compiled | not emitted | no source | platform | runtime | helper | Duplicates | The run (`--run`) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| main, GCC (the probe's command) | 280 | 180 | 145 | 0 | 1 | 3 | 27 | 4 | 0 | stops at `function_12190` (not compiled) |
| main, clang linux | 886 | 1,846 | 1,777 | 4 | 2 | 7 | 53 | 3 | 1 | stops at `player_slots_construct` (not compiled), from a static constructor |
| layers, clang msvc-elf (the port's compiler) | 1,822 | 310 | 17 | 5 | 2 | 162 | 120 | 4 | 0 | stops at the graphics device's creation |
| the same with `--game-build` | 1,822 | 305 | 17 | 0 | 2 | 162 | 120 | 4 | 0 | (see the run table) |
| the same without port/online | 1,822 | 458 | 17 | 5 | 2 | 310 | 120 | 4 | 0 | |
| layers, clang linux | 1,818 | 425 | 45 | 8 | 2 | 237 | 129 | 4 | 3 | stops at an inline constructor |
| layers, GCC | 337 | 412 | 247 | 0 | 3 | 50 | 105 | 7 | 0 | stops at `function_12190` (not compiled) |

Every file the probe accepts compiles to an object (no code generation
failures in any row), every run links (the port's compiler: a 9.0 MB run
image), and in every run the host link agrees with the groups. The port's
own code defines 253 names the msvc-elf objects need: lane 14's
port/online 148 (with `--online-native`, 22 of them natively), lane 4's
runtime and lane 12's C runtime the rest.

**The two files that do not compile with the port's compiler** hold all 17
of its missing game names, among them `looping_sound_controllers_initialize`,
which the sound start-up needs (the run table):

| File | First error | What it needs |
| --- | --- | --- |
| `unknown_12a1b0.cpp:2466` (16 names) | an `inline` declaration after the function's definition (three such lines, 2466 to 2468) | a game-source question |
| `unknown_2d7aa0.cpp:27` (1 name) | a `FILE *` compared with 0 by `>` (again at line 59) | a game-source question (port/README.md) |

## The platform layer's work

No name the system-service, networking, online or voice headers declare is
missing from the port compiler's link any more: lane 4's runtime and lane
14's port/online define every one the game's objects call. The 162 left are
graphics and sound names and 27 no port header declares (library functions
the game declares itself, members of scopes it declares only locally).
They are ranked by how many objects reference each in the generated
`platform-todo.tsv`; the run's `run-order.tsv` gives the order in which the
start-up reaches them. By header (`platform-by-header.tsv`):

| Header | Names | Objects that use any |
| --- | --- | --- |
| graphics_device.h | 48 | 41 |
| graphics_push.h | 17 | 8 |
| sound_device.h | 55 | 8 |
| graphics_setup.h | 15 | 1 |
| no port header: library functions the game declares itself (config/functions.csv) | 14 | 6 |
| no port header: other names the game declares itself, or none does | 13 | 7 |

## Declaration questions for the game source

A Microsoft name carries the type, so the port's compiler links these as
the console does; a Linux-named link (GCC, clang's linux target) gets one
symbol for each:

- `g_45dbc0`: `extern const real g_45dbc0 = 1.f;` (`src/unknown_141590.cpp:322`,
  declared so at `src/unknown_12efb0.cpp:78`) and `PRIVATE real const volatile
  g_45dbc0 = 1.0f;` (`src/unknown_1887d0.cpp:128`): two definitions.
- `g_468778`: `vector2f *` (`src/unknown_1b0cd0.cpp:72`, declared at
  `src/unknown_0de080.cpp:45`) and `point2f *` (`src/vehicles.cpp:519`,
  declared in six more files): two definitions.
- `g_485ac0`: `word` (`src/unknown_0167a0.cpp:310`, declared at
  `src/unknown_01cf50.cpp:1958`) and `short` (`src/unknown_12b070.cpp:143`,
  declared in three more files): two definitions.
- `object_get(long)`: inline, returning `s_object *` (`src/unknown_29f5b0.cpp:83`)
  and `s_slot_object_view *` (`include/slot_handler.h:466`, 73 objects).
- `unit_try_and_get(long)`: inline, returning `s_object *`
  (`src/unknown_29f5b0.cpp:687`) and `s_unknown_225f80_unit *`
  (`src/unknown_225f80.cpp:90`).

The last two bodies agree today, so a Linux link that keeps one copy
works.

## Toolchain notes

- **GNU ld for Microsoft names, renamed.** See "Microsoft names and the
  linkers" above.
- **`-no-pie`.** Code for Microsoft's targets is not position-independent.
  The host's compiler drivers link a position-independent executable by
  default; the msvc-elf objects then link only with text relocations. With
  `-no-pie` they link cleanly. The host link uses it for every target.
- **`-fcheck-new`.** A new-expression tests the allocation for null before
  it constructs, as the console's code does; without it clang drops that
  test and the game's own (port/README.md). It is in the probe's clang
  flags; `--port-flags` adds it for GCC.
- **`-fno-rtti -fno-exceptions`.** The console build has neither, and the
  game uses neither. Without them the msvc-elf target fails in clang's back
  end; both are in the probe's clang flags.
- **The fastcall default reaches the platform layer.** The port compiles
  every file as the console build does, with fastcall as the default
  convention, so a platform function declared without a convention of its
  own is a fast call (`@Name@N`); one declared `WINAPI` is a standard call
  (`_Name@N`, N the bytes of its arguments). The native code must use the
  convention the game calls with (`platform-todo.tsv`'s convention column).
- **Microsoft names keep a global's type.** Two files that give one global
  two types are two symbols in the console build and in an msvc-elf link,
  and one clashing symbol in a Linux-named link (`type-clashes.tsv`).
- **Compiler helpers.** clang's code for Microsoft's targets calls
  Microsoft's helpers for 64-bit division and for large stack frames, which
  no host library has; the port's C runtime defines them.
- **The port's definitions come first.** Every link puts the objects
  (game and port) before the libraries, so a name the port's runtime
  defines is taken from it, not from a library. `shadows.tsv` lists every
  name the port's code or a game object defines that the host's runtime
  also defines (none on this host).

## What the link needs next

In order of what each brings in (the port's compiler, the lanes' layers):

1. Answers to the two files above: with them (measured on a scratch copy)
   the sound start-up runs and the run goes through 54 missing functions
   before it reaches a loop that draws frames.
2. `GAME_BUILD=1` as the port's default (`--game-build`): the AI start-up
   needs the behaviour handler data inside `#if GAME_BUILD`, and the five
   drafts other files call are then emitted.
3. Native graphics and sound in `run-order.tsv`'s order (the device, its
   palette and push buffer, then DirectSound and its buffers, then the
   frame set-up), then the rest of `platform-todo.tsv`.
4. The declaration questions (needed by any Linux-named link).
