# Native port

This folder is the start of the native PC port: the game's decompiled source,
built by another compiler than the console's, with the console's libraries
replaced by native code. It needs no emulator, console firmware or BIOS. See
"Native port" in [docs/RECOMPILING.md](../docs/RECOMPILING.md) for where it
fits in the project.

The console's libraries are replaced as follows: Vulkan for graphics, a native
audio backend for the sound device, the host system for files, threads,
timers and input, and stand-ins for Xbox Live and voice chat at first.

The first step, and the only one so far, is a syntax-and-types probe: every
game source file is compiled with `-fsyntax-only` against this folder's
headers. Nothing here is built or linked yet.

## Layout

| Path | What it is |
| --- | --- |
| `compat/` | The compiler layer: what another compiler needs to read the source the way Microsoft's compiler does. Microsoft's keywords and `__declspec` forms (`msvc.h`, included before every file), the SSE and MMX vector types with the element members the game reads (`xmmintrin.h`, `mmintrin.h`), and the Microsoft C library names the game reaches through the standard headers (`float.h`, `stdio.h`, `string.h`, `wchar.h`, `new.h`), each of which includes the host's header first. |
| `platform/` | The platform layer: the console's libraries, replaced. System services (`xtl.h`), Xbox Live (`xonline.h`), voice (`xhv.h`), networking, sound and later graphics. Written by the platform lanes. |
| `probe.py` | The probe. |

## Running the probe

From any checkout, with GCC (and clang for `--compiler clang`):

    python port/probe.py                       # GCC, every src/*.cpp
    python port/probe.py --strip-asm           # GCC, Microsoft asm blocks removed first
    python port/probe.py --compiler clang      # clang, Microsoft's layout (msvc target)
    python port/probe.py --compiler clang --target linux

Options: `--tag` (log folder under `build/port/`, default `probe`), `--jobs`
(files compiled at once, default 8), `--files` (files or globs, default
`src/*.cpp`), `--compiler gcc|clang`, `--target msvc|msvc-elf|linux` (clang
only), `--strip-asm` (GCC: preprocess, drop Microsoft-style `__asm`
statements, then compile; this shows what else a file needs, since GCC cannot
read those blocks), `--compare TAG` (list files that passed in an earlier run
and fail now), `--list` (every failing file with its first error), `--compat
DIR` (try a changed copy of the compiler layer).

It writes one log per file to `build/port/<tag>/`, plus `results.json` and
`summary.txt`, and prints the files that compile and the failing files grouped
by the kind of their first error: platform layer, C library, SSE, keyword,
inline assembly, jump past an initialisation, Microsoft language rule, layout
and other. Headers that no platform lane has written yet (`xtl.h`,
`xonline.h`, `xhv.h`) get empty stand-ins in `build/port/shim/`, last on the
include path, so a real one in `platform/` wins as soon as it exists.

The GCC command for one file is:

    g++ -m32 -msse -msse2 -std=gnu++98 -fsyntax-only -fms-extensions -fshort-wchar \
        -malign-double -fpermissive -w -fmax-errors=50 -include port/compat/msvc.h \
        -Iport/compat -Iport/platform -Iinclude -Ibuild/port/shim <file>

The clang command adds, for every target, `-fms-extensions -fms-compatibility
-fasm-blocks -Xclang -fno-wchar -Wno-error=address-of-temporary`; for the msvc
targets, `--target=i686-pc-windows-msvc[-elf] -fms-compatibility-version=13.10`
with the host's C and C++ library headers searched after clang's own; for
linux, `--target=i686-linux-gnu -fshort-wchar -malign-double`.

## Current numbers (2026-12-10, 1,824 files, platform layer not written yet)

| Compiler | Files that compile |
| --- | --- |
| GCC 13, the source as it is | 285 |
| GCC 13, Microsoft asm blocks removed first (`--strip-asm`) | 1,540 |
| clang 18, `i686-pc-windows-msvc` (Microsoft's layout) | 1,562 |
| clang 18, `i686-pc-windows-msvc-elf` (the same, ELF objects) | 1,562 |
| clang 18, `i686-linux-gnu` (the host's layout) | 1,562 |

In every mode about 255 of the remaining files fail first on the platform
layer, which is the platform lanes' work.

## What each compiler does with Microsoft's rules

The game's source relies on these, and Microsoft's compiler accepts them. The
compiler layer cannot change any of them without changing the game source.

| Rule (files) | GCC 13 | clang 18 linux | clang 18 msvc |
| --- | --- | --- | --- |
| `__asm { }` and `__asm op` statements (149 source files and 10 headers; the float-to-integer helper in one header is the first error of 1,442 files) | cannot parse them | parses them (`-fasm-blocks`) | parses them |
| a `goto` past an initialised variable (23 files; 19 fail on this alone) | error; `-fpermissive` covers only a variable with a destructor | accepted (`-Wmicrosoft-goto`) | accepted |
| a pointer to a member function of a single-inheritance class (the screen delegate, so the lobby and dialog screens' size checks) | 8 bytes, 2 files fail | 8 bytes, 2 files fail | 4 bytes, as on the console |
| `wchar_t` as `unsigned short` (one function declared both ways, 16-bit text passed to the wide string calls) | distinct type; 1 file fails, the rest pass by `-fpermissive` | the same type with `-fno-wchar` | the same |
| an explicit constructor call, `p->T::T()` (3 files) | error | accepted | accepted |
| the `ui64` literal suffix (1 file) | error | accepted | accepted |
| a `FILE *` compared with `0` by `>` (1 file, `unknown_2d7aa0.cpp`) | error | error | error |
| a `__stdcall` constructor or destructor declared in its class and defined outside (1 file, `unknown_215541.cpp`) | accepted | accepted | error: "previously declared without calling convention" |

Recommendation: **clang**, with Microsoft's layout. It reads the game's
assembly blocks, its jumps and its other Microsoft forms as they are, and on
the msvc targets it lays out every class as the console build does, so the
game's own size and offset checks hold. `i686-pc-windows-msvc` suits a
Windows build; `i686-pc-windows-msvc-elf` gives the same layout in ELF
objects for a Linux build (the game uses no exceptions or run-time type
information, so it needs little of a C++ runtime). GCC would need the 149
source files and 10 headers with assembly rewritten, which the rules below
do not allow.

## Rules

- **The game source never changes for the port.** Everything the port needs
  lives here; `src/` and `include/` stay byte-matched to retail.
- **The platform layer declares only what the game uses**, worked out from
  the game's own calls: every name is one the game's source uses, and every
  signature, field and constant comes from how the game uses it or from
  retail's bytes.
- **Nothing from the console SDK's headers or documentation**, copied,
  paraphrased or recalled.
- The compiler layer follows the same rule: it declares only names the game
  uses.
