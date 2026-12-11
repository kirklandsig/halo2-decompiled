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
    python3 port/link.py --compiler clang --run 60 --run-through --fake-objects
                                                                  # run past missing functions, list them in order
    python3 port/link.py --compiler clang --no-game-build         # the checker's build, to compare
    python3 port/link.py --compiler clang --target linux          # clang with the host's layout
    python3 port/link.py                                          # GCC, the probe's own command
    python3 port/link.py --compiler clang --compare TAG           # what changed since an earlier run
    python3 port/link.py --tag one --files src/actors.cpp         # a few files while working
    python3 port/link/link_test.py                                # link.py's own test (also --compiler gcc, --target linux)

The compile command is the probe's (`port/probe.py`'s `command()`, with its
defaults: gnu++11, the fastcall default and the whole game's build,
`GAME_BUILD=1`, for clang), with `-c -o` in place of `-fsyntax-only`. Options: `--tag` (output folder under `build/port/`),
`--jobs` (default 8), `--files`, `--compiler gcc|clang`, `--target` (a
target port/probe.py names, or a triple), `--std` and `--cc` (passed to the
probe's command), `--host-headers`, `--port-flags` (adds `-fcheck-new
-fno-rtti -fno-exceptions` where the probe's command lacks them, as GCC's
does), `--game-build` (defines `GAME_BUILD=1` with GCC too; clang's command
has it already), `--no-game-build` (clang: leaves it out, as the checker's
build does), `--define` (reaches the port's C files as well as every C++
file, so a switch such as port/online's native one is on in all of its
files), `--flag` (to measure a proposed flag, C++ files only), `--compare
TAG`, `--no-keep-inline`, `--online-native` (port/online's native families
too; the same as `--define PORT_ONLINE_NATIVE`), `--run [SECONDS]`,
`--run-through`, `--fake-objects`, `--port-root DIR` (below),
`--no-global-stand-ins`, `--no-rename` (to measure what the renamed link
fixes), `--no-host-link`, `--no-types`, `--reuse`. Without port/probe.py it
uses a copy of the probe's GCC command.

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
| `globals.tsv`, `globals/` | the missing globals: each one's size, how it was sized (and in which file, when the first file that uses it leaves its type incomplete), and the declaration a game file using it sees; the units that measured them |
| `fake-objects.tsv` | with `--fake-objects`: the creating calls and where their pointer-to-pointer arguments are |
| `run/`, `run/root/` | with `--run`: the run's folder, and the folder its console drives map to (each drive a folder named by its letter) |
| `run.log`, `run.txt`, `run-order.tsv` | with `--run`: the run's output, where it stopped (and the code addresses on its stack), what it left in each drive, and (`--run-through`) the missing functions in the order the game first calls them |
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

The port's own code joins every link: every `*.c` and `*.cpp` file of
every folder of `port/` (the compiler layer, the platform layer, the
runtimes and devices, `port/runtime` and `port/graphics` today,
`port/online` and `port/link`), so a new folder joins without a change to
link.py. Tests are left out: `*_test.*` and their helpers `*_test_*.*`
(port/online's `online_native_test_host.c`). C files are built for the
host's ABI with the compiler and flags their folder names (a `RUNTIME_CC`
list in one of the folder's Python files, as port/runtime, port/graphics
and port/online have), or else clang (GCC with `--compiler gcc`) and the
runtime's flags; C++ files as a game file is. `--define` reaches both;
`--online-native` adds port/online's `PORT_ONLINE_NATIVE` to that folder's
files, as its README says, so its native families replace their offline
answers (round 298's link.py gave `--define` to the C++ files only, and
the native switch then left 21 of port/online's own host calls missing).

Every object goes to the linkers as an object, the port's runtimes too,
never as an archive: GNU ld takes an archive member only for a name still
undefined when it reaches the archive, and never for a weak reference, and
the compiler layer's file opening reaches the platform runtime's path
mapping by a weak reference (port/README.md, "Linking"). The host link adds
`-pthread`: the runtimes start threads (the gamepad search, the graphics
device's vertical blank); on this host's C library it changes nothing.

## Start-up and the run

`port/link/start.cpp` is the port's `main`. The host's start-up code runs
the game's static constructors and then `main`, which calls the game's own
start, `function_12190` (the console build's main), and returns 0.

`--run` links a third image, `image-run.elf`: the host link plus
`stand-ins.s`, generated assembly with one stand-in for each missing
function and each missing global, and runs it in `run/`.

The run's console drives (the platform runtime's paths: `HALO2_PORT_ROOT`)
are `run/root/`, made fresh for each run, unless `--port-root DIR` names
another folder: the start-up makes its cache partitions, saved-game
buffers and preferences there (about 1.5 GB nominal, sparse files that take
a few kilobytes), which used to go to the user's data folder. A drive the
user points elsewhere (`HALO2_PORT_DRIVE_D` and the like) is passed through.
`run.txt` ends with what the run left in each drive; `d:` empty means the
game found none of its own files, which the port does not supply (below).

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
  `char[sizeof(name)]` (access checks off, for a class's static member).
  When the type is incomplete in that file, the next file is tried, up to
  four: the files whose objects use the global, then built files that
  declare it, then built files that name it (`globals/<file>.<n>.cpp`). An
  array declared without a bound gives only its element's size; its
  stand-in covers the highest constant offset the objects add to it (read
  from their relocations) and at least 4 KB, as does a global no file
  measures (on main: none with clang, 3 with GCC, each used by one file
  only, whose type it leaves incomplete; `globals/<file>.log` keeps each
  attempt's errors). `globals.tsv` lists each one with its size, how it
  was sized and the declaration (file and line).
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

### Where the run stops (the port's compiler)

On main (the layers as merged: lane 12 at 74639df52, lane 4 at 8292a5ea3,
lane 14 at cb24a7e5e), and in a preview that adds lane 4's headless
graphics device (port/graphics, lane 4's f78e0912a) and lane 14's newer
port/online (7e6ba5c8b), read-only over main's game source:

| Build | Missing functions the run goes through | Where it ends |
| --- | --- | --- |
| main, `--run` | 0 | the graphics device's creation (`function_12490`, `src/unknown_01cf50.cpp`) |
| main, `--run-through --fake-objects` | 11 (9 platform) | a null pointer in `voice_xhv_get_runtime_parameters` (`src/network_voice.cpp:127`): the sound effects are not set up, because `looping_sound_controllers_initialize` (in `src/unknown_12a1b0.cpp`, which does not compile) has a stand-in that returns false, so `function_1253d0` never starts the sound driver |
| main, the same with `--no-game-build` | 9 (8 platform) | a null pointer in `function_1a6ea0` (`src/unknown_1a58b0.cpp:325`): the AI start-up reads a behaviour handler's children, which `g_47e548` has only under `#if GAME_BUILD` (`src/actor_behavior.cpp:179`) |
| preview, `--run` | 0 | `looping_sound_controllers_initialize` (not compiled): the whole graphics start-up runs on the device, and the first missing function is no longer a platform call |
| preview, `--run-through --fake-objects` | 4 (2 platform) | the same voice fault as on main |
| preview, and the two files that do not compile changed in a scratch copy | 33 (32 platform: 28 sound calls, the video library's memory hooks, two library functions, a library class's constructor; and the page allocator, which has no source) | still going at the time limit, in the frame loop (below) |

**The frame loop on the headless device.** In the last row the game runs
its frame loop: in 60 s it presents about 4.2 million frames, each cleared
and none with anything drawn (about 70,000 a second: it does not wait for
the vertical blank in this state). It is looking for its own files and
finds none: the run's `d:` drive is empty, and the game asks again and
again for its main menu, shared and single-player shared maps and its font
table (`d:\maps\...`). Stopped at the limit it was in the map name and
image code (`src/unknown_213760.cpp`, `src/unknown_213d20.cpp`) or in the
texture cache's call to the platform runtime's memory protection
(`function_12d520`). The port does not ship the game's files; to go further
a run needs them on its `d:` drive (`HALO2_PORT_DRIVE_D`, a folder holding
the user's own copy of the disc's files), and then the sound device.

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
in 47 files, and none is left. With `--no-game-build` three names stay
missing as not emitted: two drafts other files call and one global, all
inside `#if GAME_BUILD`. No compiler flag does what the units do
(`-femit-all-decls` still misses 16, measured in round 297).

On clang's linux target three inline constructors stay missing: the Linux
ABI names a constructor twice (complete and base object), and clang emits
an inline one's complete-object name as an alias it drops when nothing in
the file uses it. The port's compiler (one name per constructor) does not
meet this.

## Current numbers (2026-12-11, 1,824 game files)

Main has every port lane's layer (lane 12's compiler layer and probe,
lane 4's system services, sound and graphics headers and runtime, lane
14's networking, online and voice headers and port/online). The "preview"
rows add lane 4's headless graphics device and lane 14's newer port/online
from their branches, read-only.

| Tree, compiler | Objects | Undefined | not compiled | not emitted | no source | platform | runtime | helper | Duplicates | The run (`--run`) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| main, clang msvc-elf (the port's compiler) | 1,822 | 307 | 17 | 0 | 2 | 162 | 120 | 6 | 0 | stops at the graphics device's creation |
| the same with `--no-game-build` | 1,822 | 310 | 17 | 3 | 2 | 162 | 120 | 6 | 0 | (see the run table) |
| main, clang linux | 1,818 | 423 | 45 | 3 | 2 | 238 | 129 | 6 | 3 | stops at an inline constructor, from a static constructor |
| main, GCC (the probe's command) | 337 | 413 | 247 | 0 | 3 | 50 | 105 | 8 | 0 | stops at `function_12190` (not compiled) |
| preview, clang msvc-elf | 1,822 | 222 | 17 | 0 | 2 | 71 | 126 | 6 | 0 | stops at `looping_sound_controllers_initialize` (not compiled) |
| the same with `--online-native` | 1,822 | 238 | 17 | 0 | 2 | 71 | 142 | 6 | 0 | |
| preview, the two files changed in a scratch copy | 1,824 | 205 | 0 | 0 | 2 | 71 | 126 | 6 | 0 | (see the run table) |
| preview, clang linux | 1,818 | 424 | 45 | 3 | 2 | 227 | 135 | 6 | 3 | stops at an inline constructor |
| preview, GCC | 337 | 419 | 247 | 0 | 3 | 50 | 111 | 8 | 0 | stops at `function_12190` (not compiled) |

Every file the probe accepts compiles to an object (no code generation
failures in any row), every run links (the port's compiler: a 9.0 MB run
image), and in every run the host link agrees with the groups. The port's
own code defines 254 names main's msvc-elf objects need (lane 14's
port/online 148, lane 4's runtime and lane 12's C runtime the rest), and
345 in the preview, where lane 4's graphics device adds 91.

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
14's port/online define every one the game's objects call. With lane 4's
graphics device (the preview) no graphics name is missing either. The
names left are ranked by how many objects reference each in the generated
`platform-todo.tsv`; the run's `run-order.tsv` gives the order in which the
start-up reaches them. By header (`platform-by-header.tsv`):

| Header | Names on main | Objects | Names in the preview | Objects |
| --- | --- | --- | --- | --- |
| graphics_device.h | 48 | 41 | 0 | 0 |
| graphics_push.h | 17 | 8 | 0 | 0 |
| graphics_setup.h | 15 | 1 | 0 | 0 |
| sound_device.h | 55 | 8 | 55 | 8 |
| no port header: library functions the game declares itself (config/functions.csv) | 14 | 6 | 14 | 6 |
| no port header: other names the game declares itself, or none does | 13 | 7 | 2 | 2 |

The two left in the last row in the preview are the video library's memory
hooks and one sound library counter the game declares itself.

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
  `src/unknown_01cf50.cpp:1961`) and `short` (`src/unknown_12b070.cpp:143`,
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
   the sound start-up runs, and with lane 4's graphics device the run
   reaches the frame loop after 33 missing functions.
2. The game's own files on the run's `d:` drive: without its maps and font
   table the frame loop presents empty frames and asks for them again.
3. The sound device in `run-order.tsv`'s order (creating it, its caps and
   listener, the effects image, streams, buffers and their settings), then
   the video library's memory hooks, the two library functions the
   decompression code calls, and a library class's constructor.
4. Lane 4's graphics device merged (it takes the platform names from 162
   to 71).
5. The declaration questions (needed by any Linux-named link).
