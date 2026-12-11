# Native port

This folder is the start of the native PC port: the game's decompiled source,
built by another compiler than the console's, with the console's libraries
replaced by native code. It needs no emulator, console firmware or BIOS. See
"Native port" in [docs/RECOMPILING.md](../docs/RECOMPILING.md) for where it
fits in the project.

The console's libraries are replaced as follows: Vulkan for graphics, a native
audio backend for the sound device, the host system for files, threads,
timers and input, and stand-ins for Xbox Live and voice chat at first.

So far there is a syntax-and-types probe over every game source file, an
object-code survey of the files that pass it, and the port's C runtime with a
test that runs. Nothing is linked into a game yet.

## Layout

| Path | What it is |
| --- | --- |
| `compat/` | The compiler layer: what another compiler needs to read the source the way Microsoft's compiler does, and the C library as the game sees it. |
| `compat/msvc.h` | Included before every game file: Microsoft's keywords and `__declspec` forms for GCC, and `wchar_t` as `unsigned short` for clang. |
| `compat/xmmintrin.h`, `compat/mmintrin.h` | The SSE and MMX vector types with the element members the game reads, and the intrinsics it calls. |
| `compat/string.h`, `wchar.h`, `stdlib.h`, `stdio.h`, `math.h`, `time.h`, `float.h`, `ctype.h`, `wctype.h`, `new`, `new.h`, `algorithm` | The C library headers the game includes, written for the port (see below): each declares only the names the game uses, every function `__cdecl`. `port_crt.h` holds what they share. |
| `compat/msvc_runtime.c` | The port's C runtime for an ELF host: the Microsoft C library names the game calls, the 16-bit wide text calls, and what clang's code for Microsoft's ABI calls by itself. |
| `compat/msvc_runtime_test.cpp` | A test of that runtime, built as a game file is (`probe.py --runtime`). |
| `platform/` | The platform layer: the console's libraries, replaced. System services (`xtl.h`), Xbox Live (`xonline.h`), voice (`xhv.h`), networking, sound and later graphics. Written by the platform lanes. |
| `probe.py` | The probe. |

## The compiler

The port's compiler is **clang with Microsoft's object layout**:
`i686-pc-windows-msvc` for a Windows build, `i686-pc-windows-msvc-elf` (the
same layout in ELF objects) for a Linux build. The flags, and why:

| Flag | Why |
| --- | --- |
| `--target=i686-pc-windows-msvc[-elf] -fms-compatibility-version=13.10` | Microsoft's layout: a pointer to a member function of a single-inheritance class is 4 bytes, so the game's own size and offset checks hold. |
| `-fms-extensions -fms-compatibility -fasm-blocks` | Microsoft's keywords, its relaxed rules (a jump past an initialised variable, an explicit constructor call, the `ui64` suffix) and its `__asm` blocks, all read as they are. |
| `-Xclang -fno-wchar` | `wchar_t` is `unsigned short`, as the console's compiler has it; `msvc.h` names it. |
| `-Xclang -fdefault-calling-conv=fastcall` with `-msse2` | The console build compiles every game file with `/Gr` (`tools/build.py`, `source_flags`): a function that names no calling convention is `__fastcall`. The port must do the same, or a function defined without a convention and declared `__fastcall` elsewhere (97 uses in 84 files), and the asm that calls such functions with register arguments, would disagree. clang applies the default only with SSE2 on. |
| `-std=gnu++11` | clang reads a `__stdcall` destructor defined outside its class (`unknown_215541.cpp`) only from C++11 on. A scan of every file with `-Wc++11-compat` finds nothing in the game whose meaning changes from C++98 (only narrowing in brace lists, a warning under Microsoft's rules, and string literals to `char *`). |
| `-fno-exceptions -fno-rtti` | The game has no `throw`, `try`, `typeid` or `dynamic_cast`, and the console build has no `/GR`. |
| `-fcheck-new` | A new-expression tests the allocation for null before it constructs, as the console's code does; without it clang drops that test and the game's own. |
| `-Wno-error=address-of-temporary` | Microsoft's compiler lets the game take the address of a temporary (2 files). |
| link with `-no-pie` (msvc-elf) | Code for Microsoft's targets is not position-independent. |

GCC cannot be the port's compiler: it cannot parse Microsoft's `__asm`
blocks (149 source files and 10 headers have them; the float-to-integer
helper in one header is the first error of 1,442 files), it has no option
for a fastcall default, and it rejects the jumps, constructor calls, `ui64`
suffix and 16-bit `wchar_t` the game relies on; its member-function pointers
are 8 bytes.

## The C library

**The port's own C library headers.** With the fastcall default, every
function in the host's C library headers (which name no calling convention)
would be called as `__fastcall` too: `memset` would get its arguments in
registers. Several game files also declare a C function themselves with
`__cdecl` (`memset`) or pass `__cdecl` compare functions (`qsort`), which
then clash with the host's declarations (9 files fail that way). So
`port/compat` has its own headers for every C library header the game
includes, as the console's C library does: each declares only the names the
game uses (74 functions, found from the game's calls), every function
`__cdecl`, with the C++ standard's float and long double forms of the math
functions (`sqrt` of a float is a float). The host's C library still
provides the code: they are its own functions, called the way it expects.
No host header is read (the probe's `--host-headers` adds them, and changes
nothing).

**16-bit text.** The game's wide text is 16 bits a character; an ELF host's
C library uses 32. On an ELF host `wchar.h` gives each wide call the game
makes (`wcslen`, `wcsncpy`, `wcsncat`, `wcscmp`, `wcsncmp`, `wcschr`,
`towlower`, `iswspace`, `iswalnum`) the assembler name `port_<name>`, so the
game reaches the port's 16-bit versions and never the host's. A Windows C
library is already 16-bit and keeps the plain names.

**The runtime** (`compat/msvc_runtime.c`, built for the host's own 32-bit
ABI):

- the Microsoft names the game calls: `_control87` and `_clearfp` (the x87
  control word, translated from Microsoft's encoding; the game masks every
  exception and sets 53-bit precision), `_vsnprintf` and `_vsnwprintf`
  (Microsoft's bound and result: no terminating zero when the text fills the
  buffer, -1 when it does not fit; `%s`/`%S`/`%hs`/`%ls` by Microsoft's
  rules for each kind of text; `I64` sizes; three-digit exponents; `%p` as
  eight hex digits), `_strnicmp` and `_wcsicmp`;
- the 16-bit wide calls above (the C locale's rules);
- what clang's code for Microsoft's ABI calls by itself: `_chkstk` (the
  stack probe of a frame over 4 KB, keeping the register arguments),
  `_purecall`, and `operator new`/`delete` and their array forms under
  Microsoft's names (null on failure, as on the console).

Not reproduced yet: Microsoft's spelling of infinity and NaN in printed
numbers, and its rounding of a value exactly halfway between two printed
digits (`%.1f` of 1.25: the host prints 1.2). The paths the game opens
are the console's drive paths; mapping them is the platform layer's work.

## Running the probe

From any checkout, with GCC and clang:

    python port/probe.py                                  # GCC, the probe's own command
    python port/probe.py --strip-asm                      # GCC, Microsoft asm blocks removed first
    python port/probe.py --compiler clang                 # clang, the port's flags (msvc target)
    python port/probe.py --compiler clang --target msvc-elf --objects
    python port/probe.py --compiler clang --target msvc-elf --runtime

Options: `--tag` (log folder under `build/port/`, default `probe`), `--jobs`
(files compiled at once, default 8), `--files` (files or globs, default
`src/*.cpp`), `--compiler gcc|clang`, `--target msvc|msvc-elf|linux` (clang
only), `--std` (default gnu++98 for GCC, gnu++11 for clang), `--cc
cdecl|fastcall` (default fastcall for clang; GCC has no fastcall default),
`--strip-asm` (GCC: preprocess, drop Microsoft-style `__asm` statements, then
compile; shows what else a file needs), `--host-headers` (clang msvc
targets: search the host's headers after port/compat), `--compare TAG` (files
that passed in an earlier run and fail now, and the reverse), `--list` (every
failing file with its first error), `--compat DIR` (try a changed copy of
the compiler layer), `--objects` (compile to object code and list the
external names the objects need, in `undefined.txt`: the port's runtime, the
host's C library, compiler support, and the console's libraries or game
files that do not compile yet), `--runtime` (build and run the runtime test
in this mode; the msvc target makes COFF objects, so use msvc-elf here).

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

The clang command is the flags in the table above with `-fsyntax-only`, the
same include path, and for the linux target `-fshort-wchar -malign-double`.

## Current numbers (2026-12-10, 1,824 files, platform layer not written yet)

| Compiler | Files that compile |
| --- | --- |
| GCC 13, the probe's command | 285 |
| GCC 13, Microsoft asm blocks removed first (`--strip-asm`) | 1,540 |
| clang 18, `i686-pc-windows-msvc`, the port's flags | 1,563 |
| clang 18, `i686-pc-windows-msvc-elf`, the port's flags | 1,563, and all 1,563 compile to object code |
| clang 18, `i686-linux-gnu` (the host's layout) | 1,562 |
| clang 18, `i686-pc-windows-msvc` in C++98 with no fastcall default | 1,562 |

In every mode 255 to 259 of the remaining files fail first on the platform
layer, which is the platform lanes' work. The runtime test passes all 50
checks built with GCC, with clang for the linux target, and with clang for
msvc-elf with the fastcall default (game-style objects in Microsoft's
layout, linked with the host's C library).

## What each compiler does with Microsoft's rules

The game's source relies on these, and Microsoft's compiler accepts them. The
compiler layer cannot change any of them without changing the game source.

| Rule (files) | GCC 13 | clang 18 linux | clang 18 msvc |
| --- | --- | --- | --- |
| `__asm { }` and `__asm op` statements (149 source files and 10 headers) | cannot parse them | parses them (`-fasm-blocks`) | parses them |
| fastcall as the default calling convention (`/Gr`, every file) | no option | `-fdefault-calling-conv=fastcall` | the same, and the convention is part of each C++ name, so a mismatch fails to link |
| a `goto` past an initialised variable (23 files; 19 fail on this alone) | error; `-fpermissive` covers only a variable with a destructor | accepted | accepted |
| a pointer to a member function of a single-inheritance class (the screen delegate, so the lobby and dialog screens' size checks) | 8 bytes, 2 files fail | 8 bytes, 2 files fail | 4 bytes, as on the console |
| `wchar_t` as `unsigned short` | distinct type; 1 file fails, the rest pass by `-fpermissive` | the same type with `-fno-wchar` | the same |
| an explicit constructor call, `p->T::T()` (3 files) | error | accepted | accepted |
| the `ui64` literal suffix (1 file) | error | accepted | accepted |
| a `__stdcall` destructor declared in its class and defined outside (1 file, `unknown_215541.cpp`) | accepted | accepted | error in C++98, accepted from C++11 (Microsoft's ABI makes it `__thiscall`, in every file alike) |
| a `FILE *` compared with `0` by `>` (1 file, `unknown_2d7aa0.cpp`) | error | error | error |

## What is left outside the platform layer

- `src/unknown_2d7aa0.cpp:27` and `:59`, `if (file > 0 && owns_file)` with
  `FILE *file`: an ordered comparison of a pointer with zero is an error in
  C++ for every compiler and mode, and no header can change it (the operands
  are a pointer and a literal; no operator can be declared for them). Only a
  game source change can (`file != 0`, which a matching lane would have to
  check against retail), and the game source does not change for the port.
- `src/unknown_215720.cpp` calls `memset` and includes only `<xtl.h>`: the
  platform layer's `xtl.h` has to include `<string.h>` (as do
  `src/files.cpp` and `src/unknown_07a8a0.cpp`, which fail on platform
  names first).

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
  uses. Platform headers should name 16-bit text `wchar_t` (or the game's own
  types), give every function a calling convention of its own (the game's
  default is `__fastcall`), and be tested with `--compiler clang` as well as
  GCC.
