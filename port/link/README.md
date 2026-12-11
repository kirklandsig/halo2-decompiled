<!-- port/link: notes, current numbers and the ranked platform work list for
     port/link.py, the port's first link. -->

# The port's first link

`port/link.py` compiles every game source file the probe accepts to an
object, links the objects into one 32-bit image with missing names allowed,
and lists what the image still lacks. Its lists rank the platform layer's
work (the order in which the console's libraries get native code) and show
the declaration questions the game source still has for a non-Microsoft
link. Nothing here is part of the console build, and nothing here changes
the game source.

## Running it

From any checkout, with Python 3 and the compilers (no Wine):

    python3 port/link.py --compiler clang                  # the port's compiler (clang, msvc-elf)
    python3 port/link.py --compiler clang --target linux   # clang with the host's layout
    python3 port/link.py                                   # GCC, the probe's own command
    python3 port/link.py --compiler clang --compare TAG    # what changed since an earlier run
    python3 port/link.py --tag one --files src/actors.cpp  # a few files while working

The compile command is the probe's (`port/probe.py`'s `command()`, with its
defaults: gnu++11 and the fastcall default for clang), with `-c -o` in place
of `-fsyntax-only`. Options: `--tag` (output folder under `build/port/`),
`--jobs` (default 8), `--files`, `--compiler gcc|clang`, `--target` (a
target port/probe.py names, or a triple), `--std` and `--cc` (passed to the
probe's command), `--host-headers`, `--port-flags` (adds `-fcheck-new
-fno-rtti -fno-exceptions` where the probe's command lacks them, as GCC's
does), `--define`, `--flag` (to measure a proposed flag), `--compare TAG`,
`--no-host-link`, `--no-types`, `--reuse`. Without port/probe.py it uses a
copy of the probe's GCC command.

What it writes under `build/port/<tag>/`:

| File | What it holds |
| --- | --- |
| `obj/` | one object and one log per file; `obj/port/` the port's own code |
| `undefined.tsv` | every name the image lacks: symbol, objects that reference it, group, where it is or is not defined |
| `platform-todo.tsv` | the platform names ranked by how many objects reference them, with the calling convention the game calls each with |
| `platform-by-header.tsv` | the same names by the port header that declares them |
| `duplicates.tsv` | names two or more objects define, with sizes and definition sites |
| `type-clashes.tsv` | globals (and, with Microsoft names, functions) whose objects disagree on the type |
| `type-clashes-text.tsv` | the same question from the source text of every file, compiled or not |
| `codegen-fail.txt` | files the probe accepts that do not compile to an object |
| `port-resolved.tsv` | names the game needs that the port's own code defines |
| `shadows.tsv` | names a game object defines that the host's runtime also defines |
| `image.elf`, `link.log` | the image, objects only |
| `image-host.elf`, `host-link.log`, `host-check.tsv` | the second link, with the host's start-up code and libraries, and where it disagrees with the groups |
| `compare.txt` | with `--compare`: files that now build or no longer build, names new and gone |
| `summary.txt`, `results.json` | what is printed, and every file's status |

Groups, decided only by where each name is or is not defined:
game-not-compiled (its definition is in a file that does not compile yet),
game-other-signature, game-not-emitted (defined in a built file whose object
does not define it: inline, `#if GAME_BUILD`, static), game-no-source,
platform (declared under port/platform or port/compat, a library function in
config/functions.csv, a member of a scope the game only declares locally, or
declared by no game file), runtime (the host's 32-bit C and C++ libraries
define it, by `nm -D`), compiler-helper (the compiler's support libraries or
the linker define it). The host link checks the grouping: every name grouped
runtime or compiler-helper must be resolved by it and every other name must
not; `host-check.tsv` lists any name where they disagree.

The port's own code joins both links: every `port/compat/*.c`,
`port/platform/*.c` and `*.cpp`, and `port/link/*.c` and `*.cpp` (tests
left out). C files are built for the host's ABI, as port/probe.py builds the
runtime; C++ files as a game file is.

## Current numbers (2026-12-11, 1,824 game files)

Main has only the compiler seeds (`port/compat/msvc.h` and `xmmintrin.h`, no
probe.py, no platform layer). The port's layers are on the lanes' branches
(lane 12's compiler layer and probe at b2ec2a107, lane 4's system, sound and
graphics headers at f55c6e4a2, lane 14's networking, online and voice
headers at e97943594); the "layers" rows link main's game source with them,
read-only.

| Tree, compiler | Objects | Undefined | not compiled | not emitted | no source | platform | runtime | helper | Duplicates |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| main, GCC (the probe's command) | 280 | 180 | 144 | 1 | 1 | 3 | 27 | 4 | 0 |
| main, clang linux | 886 | 1,860 | 1,773 | 22 | 2 | 7 | 53 | 3 | 1 |
| layers, clang msvc-elf (the port's compiler) | 1,816 | 732 | 263 | 67 | 3 | 337 | 59 | 3 | 0 |
| layers, clang linux | 1,812 | 766 | 291 | 67 | 3 | 334 | 67 | 4 | 2 |
| layers, GCC | 336 | 368 | 247 | 5 | 3 | 68 | 39 | 6 | 0 |
| layers plus the five header changes and one flag below, clang msvc-elf | 1,822 | 541 | 17 | 68 | 2 | 392 | 59 | 3 | 0 |

Every file the probe accepts compiles to an object (no code generation
failures in any row), every run links (the port's compiler: an 8.5 MB
image), and in every run the host link agrees with the groups. The port's
runtime (`port/compat/msvc_runtime.c`) defines 21 names the msvc-elf objects
need (`_chkstk`, `_control87`, `_vsnprintf`, the 16-bit wide calls, operator
new and delete).

**The eight files that do not compile with the port's compiler** hold 263
of the missing game names (137 in `unknown_01cf50.cpp`, 91 in
`unknown_059ad0.cpp`):

| File | First error | What it needs |
| --- | --- | --- |
| `unknown_01cf50.cpp:10023` | `MmFreeContiguousMemory` declared `__stdcall` by the game, without a convention by the platform layer | `WINAPI` on the platform declaration |
| `unknown_059ad0.cpp:3223` | the same for `XGetLanguage` | `WINAPI` on the platform declaration |
| `unknown_012280.cpp:42` | the same for `XMemAlloc` (and `XMemFree`, which the file defines) | `WINAPI` on both |
| `unknown_12b070.cpp:74` | the vertical blank callback type is a fast call by default; the game's callback is `__cdecl` | `__cdecl` in the callback type |
| `unknown_18f62b.cpp:36` | `C_ASSERT` is declared nowhere | the platform layer's compile-time check |
| `unknown_0b3d30.cpp:268` | `case 0x8007000e:` narrows to `HRESULT`, an error from C++11 on | `-Wno-c++11-narrowing` in the probe's clang flags |
| `unknown_12a1b0.cpp:2460` | an `inline` declaration after the function's definition | a game-source question |
| `unknown_2d7aa0.cpp:27` | a `FILE *` compared with 0 by `>` | a game-source question (port/README.md) |

The last row of the numbers table measures the first six fixes in a
scratch copy of the platform headers: 1,822 objects, and the missing game names
drop from 263 to 17.

## The platform layer's work, ranked

The platform names the msvc-elf link lacks, by how many objects reference
each (`platform-todo.tsv`; 337 names, 392 once the six fixes above
let six more files in). This is the order in which the native code pays
off. The system services among the first 30 (the rank is among all of
them; the graphics, sound and networking names in between are in the
generated `platform-todo.tsv`, not listed here):

| Rank | Name | Objects | Convention |
| --- | --- | --- | --- |
| 1 | GetTickCount | 58 | fast |
| 2 | SwitchToThread | 25 | fast |
| 3 | XGetLanguage | 19 | fast |
| 4 | GetLastError | 17 | fast |
| 6 | XPhysicalProtect | 14 | fast |
| 11 | VirtualAlloc | 9 | fast |
| 14 | SetFilePointer | 7 | fast |
| 15 | SetLastError | 7 | fast |
| 16 | VirtualFree | 7 | fast |
| 17 | CloseHandle | 6 | fast |
| 19 | ReadFile | 6 | fast |
| 20 | CompareFileTime | 5 | fast |
| 21 | CreateFileA | 5 | fast |
| 23 | GetSystemTimeAsFileTime | 5 | fast |

(One more name with 5 objects, `g_43f408`, is a game table whose file does
not compile yet; it is in the game-not-compiled group.) By the header that
declares them (`platform-by-header.tsv`):

| Header | Names | Objects that use any |
| --- | --- | --- |
| system_threads.h | 20 | 100 |
| graphics_device.h | 34 | 40 |
| system_memory.h | 6 | 26 |
| system_settings.h | 7 | 23 |
| xonline.h | 83 | 20 |
| system_files.h | 27 | 17 |
| xtl_net.h | 36 | 13 |
| sound_device.h | 55 | 8 |
| graphics_push.h | 5 | 6 |
| system_input.h | 11 | 1 |
| xhv.h | 21 | 1 |
| no port header: library functions the game declares itself (config/functions.csv) | 18 | 9 |
| no port header: other names the game declares itself, or none does | 14 | 9 |

The system services are fast calls in these objects because their
declarations name no convention (66 names); the sound, graphics,
networking, online and voice calls are standard calls (260).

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
  `unknown_137dd0.cpp:51`): two definitions once `unknown_12b070.cpp`
  compiles.
- `object_get(long)`: inline, returning `s_object *` (`src/unknown_29f5b0.cpp:83`)
  and `s_slot_object_view *` (`include/slot_handler.h:466`, 73 objects).
- `unit_try_and_get(long)`: inline, returning `s_object *`
  (`src/unknown_29f5b0.cpp:687`) and `s_unknown_225f80_unit *`
  (`src/unknown_225f80.cpp:90`).

The last two bodies agree today, so a Linux link that keeps one copy
works. The fastcall default settles the two calling-convention cases the
first link found (`function_24cdaf` and `function_1473b0`, declared once
without a convention and defined `__fastcall` or the reverse): with the
console build's default both forms are fast calls.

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
  default; the msvc-elf objects then link only with text relocations
  (`warning: creating DT_TEXTREL in a PIE`, the code patched at load time).
  With `-no-pie` they link cleanly. The host link uses it for every target.
- **`-fcheck-new`.** A new-expression tests the allocation for null before
  it constructs, as the console's code does; without it clang drops that
  test and the game's own (port/README.md). It is in the probe's clang
  flags; `--port-flags` adds it for GCC.
- **`-fno-rtti -fno-exceptions`.** The console build has neither, and the
  game uses neither. Without these two flags the msvc-elf target failed in
  clang's back end on 335 files (measured with the first port layers) (Microsoft's virtual tables with type information:
  "ELF COMDATs only support SelectionKind::Any and NoDeduplicate", and
  Microsoft's exception tables: "Undefined temporary symbol .L__ehtable");
  with both flags every file compiles. Both are in the probe's clang flags.
- **The fastcall default reaches the platform layer.** The port compiles
  every file as the console build does, with fastcall as the default
  convention, so a platform function declared without a convention of its
  own is a fast call, and its C name says so (`@GetTickCount@0`); one
  declared `WINAPI` is a standard call (`_Name@N`, N the bytes of its
  arguments). The
  native code must use the convention the game calls with
  (`platform-todo.tsv`'s convention column); C code built for the host's
  ABI has to declare it.
- **Microsoft names keep a global's type.** A Microsoft object name carries
  a global's type and a function's return type and convention; a Linux name
  carries neither. Two files that give one global two types are two symbols
  in the console build and in an msvc-elf link (so the port's compiler links
  them as the console does), and one clashing symbol in a Linux-named link
  (GCC, clang's linux target). `type-clashes.tsv` lists these cases.
- **64-bit division.** clang's code for Microsoft's targets calls
  Microsoft's 64-bit division helpers (`_alldiv`, `_aulldiv`), which no host
  library has; the port's runtime needs them.
- **No start-up yet.** The host's start-up code calls `main`, which the port
  has not written; the host link reports it and still writes the image.

## What the link needs next

In order of what each brings in (the port's compiler, the lanes' layers):

1. The six fixes for the eight files above (five platform-header changes, one
   probe flag): 263 missing game names down to 17.
2. Native code for the platform names, in `platform-todo.tsv`'s order:
   system services first (100 objects use `system_threads.h`), then
   graphics, memory and settings.
3. Out-of-line copies of 67 functions that are `inline` in their own file
   but called from others (`function_259d0` by 36 objects, `magnitude3d` 29,
   `function_0bfe60` 23, `function_259a0` 17, `function_120d50` 16,
   `c_class_1a2c81::get_controller_index` 16, `function_ba160` 15,
   `data_datum_iterator_next` 14): neither compiler emits an inline
   function its own file does not call.
4. `_alldiv` and `_aulldiv` in the port's runtime.
5. A start-up: an entry point and `main`, so the image can run.
6. The host's C library provides the 59 runtime names (`memset` 431
   objects, `memcpy` 259, `sqrt` 160, `cos` 82, `sin` 75); the C library
   notes in port/README.md (`qsort`'s order, the math functions' last bits)
   apply to them.
