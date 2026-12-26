# The compiler

The port is built by **clang with Microsoft's object layout**: `i686-pc-windows-msvc` for Windows,
`i686-pc-windows-msvc-elf` (the same layout in ELF objects) for Linux. `probe.py` holds the
command shared with `link.py`, including `compat/float_unit.py` for optimised game files.

| Flag | Why |
| --- | --- |
| the target, `-fms-compatibility-version=13.10` | a pointer to a member function takes 4 bytes, and every class has the size the game's own checks ask for |
| `-fms-extensions -fms-compatibility -fasm-blocks` | Microsoft's keywords, its looser rules and its `__asm` blocks, read as they are |
| `-Xclang -fno-wchar` | `wchar_t` is `unsigned short`, 16 bits; `compat/msvc.h` names it |
| `-Xclang -fdefault-calling-conv=fastcall`, `-msse2` | the console build compiles each file with fastcall as the default (`/Gr`). Some functions name the convention in one file and not in another, so the port has to have the same default. clang has it only with SSE2 on |
| `-std=gnu++11` | clang reads a `__stdcall` destructor defined outside its class (`saved_game_progress.cpp`) from C++11 on |
| `-fno-exceptions -fno-rtti` | the game uses neither |
| `-fcheck-new` | a new object is made only if there was memory for it, as in the console's code |
| `-fno-builtin-exp2` | clang writes `pow(2.0, x)` as a call of `exp2` where it takes the target's C library to have one: for the Linux objects it does, for the Windows objects it does not. With the flag both programs call `pow`, and nothing else in an object changes |
| `-fno-builtin-wcslen` | clang 21 makes a call of `wcslen` out of a loop that looks for the end of a text. The game's characters have 2 bytes and those of Linux's function 4, so it would find another end. Clang 18 writes no such call |
| `-fno-strict-aliasing -fno-strict-overflow -fno-delete-null-pointer-checks -fno-strict-return -fno-finite-loops` | things clang takes for impossible and the game does: a value read as another type, a sum that wraps, a test of `this` for null, a function that ends with no value |
| `-fmax-type-align=4` | a vector read through a pointer may lie anywhere. The game builds some in stack buffers that only the console's frames happened to align |
| `-Wno-error=address-of-temporary`, `-Wno-c++11-narrowing` | two forms Microsoft's compiler takes |
| `-no-pie` at the link | code for Microsoft's targets has fixed addresses |
| `-DGAME_BUILD=1` | the whole game, as `tools/game_build.py` builds it, and not the checker's single functions |

The port's own C files are code of the host, built for `i686-linux-gnu` or `i686-pc-windows-msvc`
with `-msse2 -mfpmath=sse`. On Linux they also need `-mstackrealign`: the game keeps its stack
aligned to 4 bytes, the host's code expects 16.

## Running the probe

    python3 port/probe.py                                   # GCC
    python3 port/probe.py --strip-asm                       # GCC, the __asm blocks taken out first
    python3 port/probe.py --compiler clang                  # the port's compiler, for Windows
    python3 port/probe.py --compiler clang --target linux   # the host's own layout
    python3 port/probe.py --compiler clang --target arm     # 32-bit ARM ("Another processor")
    python3 port/probe.py --compiler clang --target msvc-elf --objects  # the port's compiler, for Linux, to objects

It needs GCC and clang, builds no program and takes under a minute on a free PC. It prints how many files compile,
and the others by the kind of their first error. Each file has a log in `build/port/TAG/`, which begins with the
compiler's whole command. `--help` has every option; these are the usual ones:

| Option | What it does |
| --- | --- |
| `--tag TAG`, `--jobs N`, `--files FILE ...` | the log folder, files at once (8), only these files |
| `--compare TAG` | which files pass or fail otherwise than in that earlier run |
| `--list` | every failing file with its first error |
| `--objects`, `--opt 0\|1\|2` | makes objects, and lists each outside name they need, by who has it; and names a function that only a stub in `src/stubs/` has, where the program would stop |
| `--compat DIR`, `--platform DIR` | another compiler layer, another platform layer, to try a changed copy |

### Current numbers

Of the 1,872 game files:

| Compiler | Files that compile | What stops the others |
| --- | --- | --- |
| clang 18, Microsoft's layout, for Windows and for Linux | 1,872, all to objects | |
| clang 18, the host's layout | 1,853 | size checks in nineteen files: a pointer to a member function takes 8 bytes |
| GCC 13, `__asm` blocks taken out | 1,850 | the same nineteen; three explicit constructor calls |
| GCC 13 | 312 | `__asm` blocks |
| clang 18, 32-bit ARM | 1,872 | with C calls in the place of the `__asm` blocks ([Another processor: ARM](arm.md)); 1,486 without (`--as-written`) |
| clang 18, 64-bit ARM with addresses of 4 bytes | 1,872 | `--target arm64-32`, the same C calls |

## What each compiler does with Microsoft's rules

The game's source relies on these. clang with Microsoft's layout and the flags above has them all. GCC cannot
be the port's compiler for want of the first three; it stays as a second reader: what both take is plain C++.

| Rule | GCC 13 | clang 18, the host's layout |
| --- | --- | --- |
| `__asm { }` (63 source files and 11 headers) | cannot read it | reads it |
| fastcall as the default | has no option; `compat/msvc.h` leaves the word out, so that all functions are alike | has it |
| a pointer to a member function in 4 bytes (five classes hold one; every screen has the first) | 8 bytes, so those classes grow and nineteen files' size checks fail | the same |
| `goto` past a variable with a first value (about 20 files) | an error no option turns off. `compat/msvc.h` writes each `goto label;` as `goto *&&label;`, which is not checked and compiles to the same jump | taken |
| a byte after `dword` bit fields starts a new `dword` (6 structures) | it shares theirs, and no size check sees it; `-mms-bitfields` gives Microsoft's rule | the same |
| the padding at a base class's end stays empty (the session states) | the next class's first field goes there; no option changes it | the same |
| `wchar_t` is `unsigned short` | a type of its own, as large with `-fshort-wchar` | `-fno-wchar` |
| a parameter that carries more than its type | see below | see below; clang with Microsoft's layout has this one too |
| `p->T::T()`; the `ui64` ending; `new (place) T[n]` | an error; an error before C++11; `compat/new` gives it | taken |
