# The compiler

The Windows and Linux PC builds use **clang with Microsoft's C++ layout** for the game's files.
The targets are `i686-pc-windows-msvc` for Windows and `i686-pc-windows-msvc-elf` for Linux.
The latter keeps the same layout in ELF objects. For other processors see [ARM](arm.md).

`port/probe.py` supplies the compiler command used by `port/link.py`. Optimized PC game files with Microsoft's layout
normally go through [the float rounding step](float_rounding.md). The table explains the main flags.

| Flag | Why |
| --- | --- |
| the target, `-fms-compatibility-version=13.10` | a pointer to a member function takes 4 bytes, and every class has the size the game's own checks ask for |
| `-fms-extensions -fms-compatibility -fasm-blocks` | Microsoft's keywords, its looser rules and its `__asm` blocks, read as they are |
| `-Xclang -fno-wchar` | `wchar_t` is `unsigned short`, 16 bits; `compat/msvc.h` names it |
| `-Xclang -fdefault-calling-conv=fastcall`, `-msse2` | the console build compiles each file with fastcall as the default (`/Gr`). Some functions name the convention in one file and not in another, so the port has to have the same default. clang has it only with SSE2 on |
| `-std=gnu++11` | clang reads a `__stdcall` destructor defined outside its class (`saved_game_progress.cpp`) from C++11 on |
| `-fno-exceptions -fno-rtti` | the game uses neither |
| `-fcheck-new` | a new object is made only if there was memory for it, as in the console's code |
| `-fno-builtin-exp2` | keeps `pow(2.0, x)` as a call to `pow` on both systems. Otherwise clang can replace it with `exp2` on Linux |
| `-fno-builtin-wcslen` | stops clang from replacing a loop that finds the end of a 16-bit string with a call to the Linux library's `wcslen`, which reads 32 bits at a time |
| `-fno-strict-aliasing -fno-strict-overflow -fno-delete-null-pointer-checks -fno-strict-return -fno-finite-loops` | the game reads a value as another type, lets a sum wrap, tests `this` for null, reaches the end of a function without returning a value and has loops that can run forever |
| `-fmax-type-align=4` | a vector read through a pointer may be aligned to only 4 bytes. Some lie in stack buffers that happened to be aligned to 16 bytes on the console |
| `-Wno-error=address-of-temporary`, `-Wno-c++11-narrowing` | two forms Microsoft's compiler takes |
| `-no-pie` at the Linux link | the program uses fixed addresses |
| `-DGAME_BUILD=1` | the whole game, as `tools/game_build.py` builds it, and not the checker's single functions |

`link.py` adds [further flags when optimizing](../../link/docs/program.md#an-optimized-game-build).
In particular, `-mllvm -enable-load-in-loop-pre=false` keeps a loop waiting for another thread
from reading its flag just once.

The port's own C files are code of the host, built for `i686-linux-gnu` or `i686-pc-windows-msvc`
with `-msse2 -mfpmath=sse`. On Linux they also need `-mstackrealign`: the game keeps its stack
aligned to 4 bytes, the host's code expects 16.

## Running the probe

From the repository's root, choose one command below. The probe checks syntax unless you give
`--objects`. It neither links nor runs the game. GCC is the default. For the port's Linux build
choose `msvc-elf`. The target named `linux` tries the host's own layout for comparison.

    python3 port/probe.py                                   # GCC
    python3 port/probe.py --strip-asm                       # GCC, the __asm blocks taken out first
    python3 port/probe.py --compiler clang                  # the port's compiler, for Windows
    python3 port/probe.py --compiler clang --target linux   # the host's own layout
    python3 port/probe.py --compiler clang --target arm     # 32-bit ARM ("Another processor")
    python3 port/probe.py --compiler clang --target arm64-32 --objects --tag probe-arm64
    python3 port/probe.py --compiler clang --target msvc-elf --objects  # the port's compiler, for Linux, to objects

The probe prints how many files compile and groups the failures by their first error. Look in
`build/port/probe/` for `summary.txt`, `results.json` and a log for each file. Use `--tag TAG`
to keep a run in `build/port/TAG/` before making another comparison. Use a fresh tag when
changing targets or compiling only some files. The list of undefined names includes every
object left in that tag's `obj/` folder. `--help` lists every option.

| Option | What it does |
| --- | --- |
| `--tag TAG`, `--jobs N`, `--files FILE ...` | name the output folder, compile N files at once (default 8), or select files by path or pattern from the repository's root |
| `--compare TAG` | count files that now pass or fail differently from that run, and list the ones that now fail |
| `--list` | every failing file with its first error |
| `--objects`, `--opt 0\|1\|2` | write objects to `obj/` at the chosen optimization level (default 1). With `llvm-nm` or `nm` installed and at least one object, the probe groups undefined names in `undefined.txt` and flags functions found only in `src/stubs/` in the summary. `--objects` cannot be combined with `--strip-asm` |
| `--compat DIR`, `--platform DIR` | another compiler layer, another platform layer, to try a changed copy |

### Current numbers

The probe counts the game's files. Its first line gives the number that compile and the total for
your checkout. For a build with clang and Microsoft's layout, every file should compile.
To check both PC targets all the way to objects and keep both reports, run:

    python3 port/probe.py --compiler clang --objects --tag probe-windows
    python3 port/probe.py --compiler clang --target msvc-elf --objects --tag probe-linux

With the host's layout, expect size checks to fail. GCC also rejects Microsoft's assembly
and some explicit constructor calls. On [ARM](arm.md), use `--as-written` to see which files
need the assembly replacements. For [64-bit ARM Linux](arm.md#64-bit-arm-linux) use
`arm64-32`. The `arm64` target measures which records break with eight-byte pointers.

## What each compiler does with Microsoft's rules

The port needs Microsoft's assembly syntax, fastcall by default and 4-byte pointers to member
functions. GCC lacks these three, so the probe uses it for comparison. Even with Microsoft's
layout, clang needs a source change for some narrow parameters.

| Rule | GCC 13 | clang 18, the host's layout |
| --- | --- | --- |
| Microsoft's `__asm` on one line or in braces | cannot read it | reads it |
| fastcall as the default | has no option; `compat/msvc.h` leaves out `__fastcall` and keeps explicit `__cdecl` and `__stdcall` | has it |
| a pointer to a member function takes 4 bytes | 8 bytes, so classes that hold one grow and their size checks fail | the same |
| a class with virtual functions has its first member at the class's own alignment (`c_physlib_body_motion_state`: at 16) | at offset 4, immediately after the pointer to the virtual function table. Most files that fail a check of a size or an offset read that class | the same |
| `goto` past a variable with a first value | an error no option turns off. `compat/msvc.h` writes each `goto label;` as `goto *&&label;`, which is not checked and compiles to the same jump | taken |
| a byte after `dword` bit fields starts a new `dword` | it shares theirs; `-mms-bitfields` gives Microsoft's rule | the same |
| the padding at a base class's end stays empty (the session states) | the next class's first field goes there; no option changes it | the same |
| `wchar_t` is `unsigned short` | a type of its own, as large with `-fshort-wchar` | `-fshort-wchar` and `-fno-wchar` |
| a parameter read through its address as a wider type | [check the parameter's width](source_checks.md#parameters-that-carry-more-than-their-type) | clang can keep only the declared bytes, even with Microsoft's layout. See [the source changes](source_checks.md#parameters-that-carry-more-than-their-type) |
| explicit constructor call `p->T::T()` | rejected | accepted |
| placement array new `new (place) T[n]` | needs the array form of `operator new` supplied by `compat/new` | accepts the single-object form as a fallback |
