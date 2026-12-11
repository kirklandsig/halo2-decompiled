# Native port

This folder is the start of the native PC port: the game's decompiled source,
built by another compiler than the console's, with the console's libraries
replaced by native code. It needs no emulator, console firmware or BIOS. See
"Native port" in [docs/RECOMPILING.md](../docs/RECOMPILING.md) for where it
fits in the project.

The console's libraries are replaced as follows: Vulkan for graphics, a native
audio backend for the sound device, the host system for files, threads,
timers and input, and stand-ins for Xbox Live and voice chat at first.

So far there is a syntax-and-types probe over every game source file, which
can also read the platform lanes' headers from their branches before they are
merged (an integration probe), an object-code survey of the files that pass
it, and the port's C runtime with a test that runs. Nothing is linked into a
game yet.

## Layout

| Path | What it is |
| --- | --- |
| `compat/` | The compiler layer: what another compiler needs to read the source the way Microsoft's compiler does, and the C library as the game sees it. |
| `compat/msvc.h` | Included before every game file: Microsoft's keywords and `__declspec` forms for GCC, GCC's way through a goto past an initialisation, and `wchar_t` as `unsigned short` for clang. |
| `compat/xmmintrin.h`, `compat/mmintrin.h` | The SSE and MMX vector types with the element members the game reads, and the intrinsics it calls. |
| `compat/string.h`, `wchar.h`, `stdlib.h`, `stdio.h`, `math.h`, `time.h`, `float.h`, `ctype.h`, `wctype.h`, `new`, `new.h`, `algorithm` | The C library headers the game includes, written for the port (see below): each declares only the names the game uses, every function `__cdecl`. `port_crt.h` holds what they share. |
| `compat/msvc_runtime.c` | The port's C runtime for an ELF host: the Microsoft C library names the game calls, the 16-bit wide text calls, the three standard calls whose host behaviour differs from Microsoft's for the game (`rand`, `memcpy`, `fopen`), and what clang's code for Microsoft's ABI calls by itself. |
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
| `-Wno-c++11-narrowing` | The game switches on an `HRESULT` with cases written as unsigned constants (`case 0x8007000e:`, `unknown_0b3d30.cpp`). C++98, the console compiler's language, converts them to the switch's type; clang's C++11 rejects that as narrowing unless told not to. |
| link with `-no-pie` (msvc-elf) | Code for Microsoft's targets is not position-independent. |
| `-DGAME_BUILD=1` (the probe's default with clang; `--no-game-build` leaves it out) | The port builds the whole game, as `tools/game_build.py` does: drafts that do not match yet are in, the checker's stand-ins for them out, and the few globals and class members whose form differs between the two builds (`globals.cpp`, `unknown_081f80.cpp`, `unknown_30e4b0.cpp`, `include/game_results_object.h`) as the whole game has them. The same files compile either way; the objects then define the drafts other files call, and the AI start-up finds the behaviour handler data it needs (`actor_behavior.cpp`, port/link's run). `port/link.py` takes its command from the probe, so it gets the define too. |

GCC cannot be the port's compiler: it cannot parse Microsoft's `__asm`
blocks (149 source files and 10 headers have them; the float-to-integer
helper in one header is the first error of 1,442 files), it has no option
for a fastcall default, it rejects the explicit constructor calls, the
`ui64` suffix (before C++11) and the 16-bit `wchar_t` the game relies on,
and its member-function pointers are 8 bytes. `msvc.h` carries it through
the jumps past an initialisation (below), which is what the GCC probe
needs; it is a measuring compiler, not the port's.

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
- the three standard calls whose host behaviour differs from Microsoft's
  in a way the game relies on, under `port_` names on an ELF host
  (`PORT_MICROSOFT` in `port_crt.h`): `rand`, `memcpy` and `fopen` (see
  "The host's C library" below);
- what clang's code for Microsoft's ABI calls by itself: `_chkstk` (the
  stack probe of a frame over 4 KB, keeping the register arguments), the
  four 64-bit division helpers (below), `_purecall`, and `operator
  new`/`delete` and their array forms under Microsoft's names (null on
  failure, as on the console).

**The 64-bit helpers.** On a 32-bit target clang's code for Microsoft's ABI
divides a 64-bit integer by calling a helper under Microsoft's name:
`_alldiv` and `_aulldiv` (signed and unsigned quotient), `_allrem` and
`_aullrem` (signed and unsigned remainder). Each is a standard call: the
dividend and then the divisor on the stack, 8 bytes each, taken off by the
helper (`ret 16`), the result in EDX:EAX; the quotient is rounded toward
zero and the remainder has the dividend's sign. Everything else clang does
inline at -O0, -O1 and -O2 alike (measured with clang 18, with and without
SSE and the fastcall default): multiplication, the shifts, conversions to
and from float and double, a quotient and remainder of the same operands
(one division, then a multiply and subtract), a division or remainder by a
power of two, and an unsigned one by some small constants (3 and 10 are
inline, 1000 is not; a signed one by 3 or 10 calls the helper). So
Microsoft's other helpers, which its own compiler calls for those operations
and which the console image's library holds (the function list names
`__allmul`, `__allshl`, `__allshr`, `__aullshr` and `__aulldvrm` beside the
four), are never needed and not defined. The runtime defines all four for an
ELF host (a Windows build takes them from Microsoft's library); a zero
divisor stops the program with the host's divide error. Of the game's
objects, `unknown_223b60.cpp` calls `_alldiv` and `unknown_0805e0.cpp`
`_aulldiv` (at -O0 and -O1); no game file calls a remainder helper today,
nor do the stubs in `src/stubs/` or the two files clang cannot read yet
(answered in a scratch copy). The runtime test calls all four.

**Printed floats, Microsoft's way.** `%e`, `%f` and `%g` follow
Microsoft's C library of the console's compiler generation (before its 2015
rewrite; its behaviour is publicly described, nothing here comes from the
console's SDK), not the host's:

- It takes the value's first 17 significant digits, rounded half up from
  the exact value, then rounds that digit string half up again to the
  precision, with zeros past the 17th digit. So `%.1f` of 1.25 is 1.3 and
  `%.0f` of 2.5 is 3 (a C99 library prints 1.2 and 2), `%.2f` of 0.995
  (0.99499999999999999555 exactly, 0.99500000000000000 in 17 digits) is
  1.00, and `%.20f` of 0.1 is 0.10000000000000001000.
- Infinity and NaN get a digit string of their own, with one digit before
  the point, which the same rounding treats like digits: `1#INF`,
  `1#IND` (the indefinite NaN: negative, no payload, what an invalid
  operation produces), `1#QNAN`, `1#SNAN`. `%f` of infinity is 1.#INF00,
  `%e` 1.#INF00e+000, `%g` 1.#INF; a short precision rounds the letters:
  `%.2f` is 1.#J, the game's `%5.3f` 1.#IO, `%.1f` 1.$.
- Exponents have at least three digits; `%g` drops trailing zeros unless
  `#` is given; zero padding goes after the sign, for infinity and NaN too.

The game prints floats with `%5.3f` (network relevance), `%.2f` and `%.3f`
(physics memory report), `%f` (a script value as text) and, in 16-bit text,
`%.1f` (bandwidth in the user interface). The conversion uses the exact
value; the console's works in extended precision and may differ in the
17th digit for values of very large or small magnitude. The runtime test
checks these forms, and `probe.py --runtime` then prints 20,000 random
values in 24 formats through the runtime and compares each with a model of
these rules written apart from the C code (exact decimal arithmetic in
Python); the rules come from Microsoft's published behaviour, and the
console's own library is not read (libraries are replaced, never
decompiled). Microsoft's C library of today prints by its 2015 rules
(exact digits, `inf` and `nan`), so a Windows build needs this print too
if it is to print as the console does.

## The host's C library

The msvc-elf objects of the files that compile with the platform lanes'
headers take 55 names from the host's C library (the object survey's "host
C library" group). Each was checked against Microsoft's published behaviour
for the uses the game makes of it (its calls in `src/` and `include/`), and
the console's own library code was not read. Three differ in a way the game
relies on; the runtime gives the game Microsoft's behaviour for them, on an
ELF host under `port_` names (an assembler label on the declaration, so
host code keeps the host's own functions):

| Name (files) | What the game relies on | The host's | The port |
| --- | --- | --- | --- |
| `rand` (4) | Microsoft's documented range, 0 to 32767 (`RAND_MAX`), the seed kept per thread, and an unseeded state that of seed 1; the generator is the one widely published for Microsoft's library (the 32-bit state times 214013 plus 2531011, the result its bits 16 to 30), so the sequence starts 41, 18467, 6334. The game never calls `srand`; it mixes the value with the tick count and the time into seeds of its own (`transport_random.cpp`, `unknown_058dd0.cpp`, `unknown_146240.cpp`, `unknown_18e960.cpp`). | another generator, values to 2^31 - 1 | `port_rand`, with a thread-local state |
| `memcpy` (116) | Two copies, which differ only for overlapping blocks. Microsoft's compiler expands a memcpy of a constant size inline (with `/Oi`, which `/O2` includes, or `#pragma intrinsic(memcpy)`) as a forward copy, dwords first and then the bytes left over: `function_2cb30` (`unknown_03f2b0.cpp:701`) clears an array by copying its cleared first entry one entry up over the rest, which only a forward copy carries through. A memcpy of a size known only at run time calls the library's (the call graph: functions in `/O2` files call it for such sizes only), and the virtual keyboard shifts the text after its movable cursor up and down one character with it (`unknown_23760b.cpp:976` and `:1021`), so the console's library copies overlapping blocks as `memmove` does. | overlap undefined; the host's corrupts a 7-byte copy two bytes up (the runtime test) | `string.h`: a constant size takes `port_memcpy_forward` (inline: dwords, then bytes, in increasing address order), any other size `port_memcpy` (`memmove`) |
| `fopen` (2) | The console's drive paths (`d:\launch.txt`, `game_loop.cpp:515`; the binary file reader and writer, `unknown_2d7880.cpp` and `unknown_2d7aa0.cpp`, take names from their callers) | cannot open them | `port_fopen` maps the name through the platform runtime's `port_host_path` when that is linked (a weak reference: the system services lane's `port/runtime/paths.c`, 0 on success), and opens it as given otherwise |

Copies the compiler makes by itself (an aggregate assigned) still call the
host's `memcpy`; they never overlap. The forward copy follows the compiler's
`/Oi` rule; in `/O1` files without it a constant size calls the library
too, which differs only for a copy of a constant size that overlaps upward,
and a scan of the game's calls (copies whose source and destination share a
base) finds none there. A Windows build keeps the plain names
(`PORT_MICROSOFT` is empty there): its `rand` is Microsoft's, the forward
copy is in the header for every host, and whether its library `memcpy`
handles overlap, and how its `fopen` reaches the console's paths, is for
that build to check.

Of the other 52, these 27 behave the same for the game's uses:

- **`strncpy`** (39 files): Microsoft documents the standard's rules
  (zeros after a short source up to the count, no zero when the source
  fills it), as the host's library has them; a runtime check calls it
  through the game's declaration.
- **`time`** (10 files): seconds since 1970 in a 32-bit `time_t`, as on the
  console (the host's 32-bit `time` symbol); the game takes seeds and
  differences of seconds from it. Both run out in 2038.
- **Locale**: the game calls no locale function (no `setlocale`,
  `localtime`, `strftime`), so the host's library stays in the C locale,
  as the console's always is; `atoi`, `fscanf`'s `%s` and the compares
  follow its rules in both. The case-blind compares and the wide character
  tests are the port's own.
- **Text and binary modes**: two files open binary files (`"rb"`, `"wb"`),
  which neither library translates. The one text-mode file, the launch
  file (`"r"`), Microsoft's library reads with CR LF turned into LF and
  stops at a Ctrl-Z, the host's keeps the CR; but the game reads it with
  `fscanf(file, "%*s\n%*s\n")`, whose `\n` skips any white space, CR too,
  and an `fgets` line that it cuts at its first CR, LF or tab itself, so
  the name it reads is the same (a runtime check reads a CR LF file the
  game's way). `fgets`, `fscanf`, `fread`, `fseek`, `ftell` and `fclose`
  need nothing else.
- **16-bit text**: none of the 55 takes wide text. The three print calls
  (`printf` with `%s`, `sprintf` with `%02x%c`, `vsprintf` through
  `format_2d8cc0`, whose one caller passes `0x%x`) print no float and no
  wide text, so the host prints them the same; the game's other prints go
  through `_vsnprintf` and `_vsnwprintf`, the port's.
- **`atoi`** (1 file, a length in a received text header,
  `unknown_0b66c0.cpp:281`): the same for every number that fits an `int`.
- **`calloc`, `free`** (1 file each): the same; the host's blocks are
  aligned to 16 bytes, more than the game needs.
- **`atexit`** (22 files): clang's code registers global objects'
  destructors with it, as Microsoft's compiler does; both libraries run
  them in reverse order at exit, and the console game never exits.
- **`memset`, `memmove`, `memcmp`, `strlen`, `strcpy`, `strcmp`,
  `strncmp`, `strchr`, `strrchr`, `strstr`, `strpbrk`, `strspn`**: the
  standard's rules in both. Where the game keeps a compare's result it
  tests only its sign (`unknown_0805e0.cpp:199`, `unknown_1502e0.cpp:388`,
  `cseries_memory.cpp`), never the value.

The other 25 are `qsort` and the math functions. Of the math functions,
`ceil`, `floor`, `fmod`, `fmodf`, `sqrt` and `sqrtf` agree (their results
are exact or correctly rounded in any conforming library). Two differences
are left recorded (see "What is left"): `qsort`'s order for equal elements,
and the last bits of the other 18 math functions (`acos`, `asin`, `atan`,
`atan2`, `cos`, `cosf`, `exp`, `exp2`, `expf`, `log`, `log10`, `logf`,
`pow`, `powf`, `sin`, `sinf`, `tan`, `tanf`).

## Linking

Every link puts the objects first, the game's and the port's own (this
runtime, the platform runtime, port/online), and the libraries after them,
with the port's runtimes as objects, not archives. `port/link.py` does so,
and a Windows link must keep that order:

- **On a Linux host** GNU ld takes an archive member only for a name still
  undefined when it reaches the archive, and never for a weak reference:
  the runtime's `port_fopen` reaches the platform's `port_host_path` only
  when `paths.c` is linked as an object. Every name the runtime defines is
  then taken from it, never from a library; none of them is in this host's
  C library today (port/link's `shadows.tsv` is empty), and the order keeps
  it so on a host whose library has one.
- **On Windows** Microsoft's C library has its own definitions of names the
  runtime defines for the game, and three behave differently from the
  console's: `_vsnprintf` and `_vsnwprintf` print floats by the library's
  2015 rules ("Printed floats, Microsoft's way" above), and `operator new`
  (and its array form) throws `std::bad_alloc` on failure where the
  console's returns null, which the game tests for (`-fcheck-new`).
  Microsoft's linker takes every object it is given and searches the
  libraries only for names still undefined, so the runtime's definitions win
  when the runtime goes in as objects; as a library it must come before the
  C library. The link map (`/MAP`; `/VERBOSE` says where each name came
  from) should show these names from the runtime. A C library member that is
  pulled in for another name and also defines one of them gives a duplicate
  definition error, not a silent choice. The runtime builds `_chkstk` (ELF
  assembler directives) and the 64-bit helpers for an ELF host only; on
  Windows they come from Microsoft's library, as can the case-blind
  compares. Its `_control87` is documented to set the SSE unit as well as
  the x87 unit on x86, where the runtime's sets only the x87 unit and leaves
  the SSE unit to the game's own `_mm_setcsr`; take the runtime's if the two
  must not differ. Checked only as far as this host allows: the runtime
  compiles to a COFF object for `i686-pc-windows-msvc` (the host's C headers
  standing in for Windows's) and defines there the names the game's COFF
  objects call (`__vsnprintf`, `??2@YAPAXI@Z`, ...); no Windows link has
  been tried.

## Running the probe

From any checkout, with GCC and clang:

    python port/probe.py                                  # GCC, the probe's own command
    python port/probe.py --strip-asm                      # GCC, Microsoft asm blocks removed first
    python port/probe.py --compiler clang                 # clang, the port's flags (msvc target)
    python port/probe.py --compiler clang --target msvc-elf --objects
    python port/probe.py --compiler clang --target msvc-elf --runtime

With the platform lanes' headers before they are merged (each branch's
`port/platform` is read with `git show` into `build/port/<tag>/platform`;
nothing is checked out, and `port/platform` is not touched):

    python port/probe.py --compiler clang --platform-from <branch> [<branch> ...]
    python port/probe.py --compiler clang --target msvc-elf --platform-from <branch> ... --objects

Options: `--tag` (log folder under `build/port/`, default `probe`), `--jobs`
(files compiled at once, default 8), `--files` (files or globs, default
`src/*.cpp`), `--compiler gcc|clang`, `--target msvc|msvc-elf|linux` (clang
only), `--std` (default gnu++98 for GCC, gnu++11 for clang), `--cc
cdecl|fastcall` (default fastcall for clang; GCC has no fastcall default),
`--game-build` (define `GAME_BUILD=1` with GCC too; clang, the port's
compiler, defines it by default, as the whole game's build does),
`--no-game-build` (clang: leave it out, as the checker's build does),
`--strip-asm` (GCC: preprocess, drop Microsoft-style `__asm` statements,
then compile; shows what else a file needs), `--host-headers` (clang msvc
targets: search the host's headers after port/compat), `--compare TAG`
(files that passed in an earlier run and fail now, and the reverse),
`--list` (every failing file with its first error), `--compat DIR` (try a
changed copy of the compiler layer), `--platform DIR` (try a changed copy of
the platform layer), `--platform-from REF ...` (the platform layer as these
branches or commits have it, a later one's header replacing an earlier one's
of the same name), `--objects` (compile to object code, at `--opt`, and list
the external names the objects need, in `undefined.txt`: the port's runtime,
the host's C library, compiler support, the console's libraries, the
platform layer's own `port_` names and game files that do not compile yet,
and any console library function that files call under two calling
conventions, which no single file shows), `--opt 0|1|2` (with `--objects` or
`--runtime`, the optimisation level; default 1, and `port/link.py` builds
the game at 0), `--runtime` (build and run the runtime test in this mode,
then the float print check; the msvc target makes COFF objects, so use
msvc-elf here), `--print-cases N` (the print check's random cases, default
20,000; 0 skips it).

It writes one log per file to `build/port/<tag>/`, plus `results.json` and
`summary.txt`, and prints the files that compile and the failing files grouped
by the kind of their first error: platform layer, C library, SSE, keyword,
inline assembly, jump past an initialisation, Microsoft language rule, layout
and other. "Platform layer" covers a name the platform layer does not
declare, an error inside a platform header, and a game declaration or call
that disagrees with a platform header's declaration (the compiler's note
points into the platform folder: a calling convention, a parameter type).
Headers that no platform lane has written yet (`xtl.h`,
`xonline.h`, `xhv.h`) get empty stand-ins in `build/port/shim/`, last on the
include path, so a real one in `platform/` wins as soon as it exists.

The GCC command for one file is:

    g++ -m32 -msse -msse2 -std=gnu++98 -fsyntax-only -fms-extensions -fshort-wchar \
        -malign-double -fpermissive -w -fmax-errors=50 -include port/compat/msvc.h \
        -Iport/compat -Iport/platform -Iinclude -Ibuild/port/shim <file>

The clang command is the flags in the table above with `-fsyntax-only`, the
same include path, and for the linux target `-fshort-wchar -malign-double`.
`port/link.py` takes its compile command from the probe (`command()`), so
it follows these defaults; a script that passes its own settings turns the
whole game's build off with `no_game_build`.

## Current numbers (2026-12-11, 1,824 files)

With the empty stand-ins (`port/platform` is not merged here yet), and with
the two platform lanes' headers read from their branches (`--platform-from`:
system services, sound and graphics from one, Xbox Live, voice and
networking from the other; integration):

| Compiler | Stand-ins | Platform lanes' headers |
| --- | --- | --- |
| GCC 13, the probe's command | 286 | 337 |
| GCC 13, Microsoft asm blocks removed first (`--strip-asm`) | 1,559 | 1,814 |
| clang 18, `i686-pc-windows-msvc`, the port's flags | 1,563 | **1,822** |
| clang 18, `i686-pc-windows-msvc-elf`, the port's flags | 1,563 | **1,822**, all to object code |
| clang 18, `i686-linux-gnu` (the host's layout) | 1,562 | 1,818 |

The clang rows are with the whole game's build (`GAME_BUILD=1`, the
default); without it exactly the same files compile in every mode. With the
stand-ins, 256 to 259 of the remaining files fail first on the platform
layer in every mode. With the platform lanes' headers, clang's 2 are the two
game-source questions below (`unknown_2d7aa0.cpp`, `unknown_12a1b0.cpp`);
nothing fails on the platform layer. GCC adds its own: the asm blocks, the
explicit constructor calls, `wchar_t`, `ui64` and the member-pointer size
(see the next section), and clang's linux target the member-pointer size.

The object survey of the integration (msvc-elf, at -O1 and at -O0) finds
every name clang's code calls by itself in the runtime (`_chkstk`,
`_alldiv`, `_aulldiv`, `_purecall`, Microsoft's `operator new` and
`delete`), and no console library function called under two conventions. The
whole game's build defines four more drafts and one more global than the
checker's (the drafts `function_195a40`, `function_1fbac0`, `function_2b5d0`
and `function_b7430` that other files call, and `g_444ae0`), and calls one
more system service, `XMemFreeDefault` (the game's own `XMemFree` is then an
ordinary function; the platform runtime defines it). The runtime test passes
all 85 checks, and all 20,000 random float prints agree with the model,
built with GCC, with clang for the linux target, and with clang for msvc-elf
with the fastcall default (game-style objects in Microsoft's layout, linked
with the host's C library).

## What each compiler does with Microsoft's rules

The game's source relies on these, and Microsoft's compiler accepts them.
For GCC the compiler layer reaches three of them (the jumps, placement
array new, and `ui64` from C++11), and for clang one flag reaches the case
values; the others need a compiler that has the rule, or a change to the
game source, which the port does not make. Two (a pointer compared with
zero by `>`, a function declared `inline` after its definition) no
compiler here accepts.

| Rule (files) | GCC 13 | clang 18 linux | clang 18 msvc |
| --- | --- | --- | --- |
| `__asm { }` and `__asm op` statements (149 source files and 10 headers) | cannot parse them | parses them (`-fasm-blocks`) | parses them |
| fastcall as the default calling convention (`/Gr`, every file) | no option | `-fdefault-calling-conv=fastcall` | the same, and the convention is part of each C++ name, so a mismatch fails to link |
| a `goto` past an initialised variable (about 20 files fail on it first) | error, even with `-fpermissive` (it covers only a variable with a destructor); `msvc.h` makes every `goto label;` a computed `goto *&&label;`, which GCC does not check and compiles as the plain jump | accepted (`-fms-compatibility`) | accepted |
| a pointer to a member function of a single-inheritance class (`c_screen_delegate::method` and `list_item_method` in `include/screen_widgets.h`, `session_choice_method` in `include/session_lobby_screen.h`; the screen classes hold them, so the lobby, dialog and message-send screens' size and offset checks) | 8 bytes, 2 files fail, 4 with the platform layer in place (`session_lobby_screen.cpp` and `unknown_250155.cpp` at `include/session_lobby_screen.h:98`, `window_manager_events.cpp:43`, `xbox_live_message_send_screen.cpp` at `include/xbox_live_message_send_screen.h:105`: `c_screen_with_menu` is 1,560 bytes, not 1,556); no option or attribute changes GCC's representation, and the members' types are the game's own declarations | 8 bytes, the same files fail | 4 bytes, as on the console (Microsoft's layout; the game marks `c_class_1473c9` `__single_inheritance`) |
| `wchar_t` as `unsigned short` | distinct type; 1 file fails, the rest pass by `-fpermissive` (a `wchar_t` macro for `unsigned short` costs 2 files: `L""` text stays GCC's own type) | the same type with `-fno-wchar` | the same |
| an explicit constructor call, `p->T::T()` (3 files) | error | accepted | accepted |
| the `ui64` literal suffix (1 file) | error in C++98 (part of the number's token, so no macro reaches it); from C++11 `msvc.h` gives a literal operator for it | accepted | accepted |
| a `__stdcall` destructor declared in its class and defined outside (1 file, `unknown_215541.cpp`) | accepted | accepted | error in C++98, accepted from C++11 (Microsoft's ABI makes it `__thiscall`, in every file alike) |
| a `FILE *` compared with `0` by `>` (1 file, `unknown_2d7aa0.cpp`) | error | error | error |
| a function declared `inline` after its non-inline definition (1 file, `unknown_12a1b0.cpp:2466`-`2468`) | accepted | error, no option reaches it | error, no option reaches it |
| a case value that does not fit the switch's type (`case 0x8007000e:` on an `HRESULT`, 1 file) | accepted in C++98 (an error from C++11) | accepted with `-Wno-c++11-narrowing` (the port's flags) | the same |
| placement array new, `new (address) T[count]` (1 file) | needs the standard placement form, which `compat/new` declares | accepted (Microsoft mode falls back to the single-object form; `compat/new` now gives the array form) | the same |

## What is left outside the platform layer

- `src/unknown_2d7aa0.cpp:27` and `:59`, `if (file > 0 && owns_file)` with
  `FILE *file`: an ordered comparison of a pointer with zero is an error in
  C++ for every compiler and mode, and no header can change it (the operands
  are a pointer and a literal; no operator can be declared for them). Only a
  game source change can (`file != 0`, which a matching lane would have to
  check against retail), and the game source does not change for the port.
- `src/unknown_12a1b0.cpp:2466`-`2468` declares three functions `inline`
  (`looping_sound_get_permutations`, `looping_sound_set_permutations`,
  `looping_sound_get_previous_permutation`) after their non-inline
  definitions at lines 1449, 1465 and 1478, so that Microsoft's compiler
  expands one of them where retail does. clang rejects that in every mode
  (tested: `-std=gnu++98`, `-fms-compatibility-version=19.40`, `inline`
  as `__inline`); GCC accepts it. Only defining `inline` away for that one
  file gets it through, which would turn every header `inline` function
  in it into an ordinary definition, so it is not done. A game-source
  question, like the one above, for the maintainer; the file shows only
  once the platform layer is in place.
- `src/unknown_215720.cpp` calls `memset` and includes only `<xtl.h>`: the
  platform layer's `xtl.h` includes `<string.h>` for it (as do
  `src/files.cpp` and `src/unknown_07a8a0.cpp`); with the empty stand-in
  it fails.
- **The order `qsort` leaves equal elements in.** The game sorts with 13
  `qsort` calls, and some compare functions return 0 for different
  elements (the lobby's and matchmaking's team compares, for players on one
  team). Microsoft's `qsort` and the host's (glibc's is a merge sort) leave
  such elements in different orders, so the port's lobby and team lists can
  differ from the console's where players tie. The port's libraries are
  replaced, never decompiled: the console's `qsort` is not read from
  retail, so this stays a recorded difference.
- **The math functions' last bits.** The game's math calls come from the
  host's C library; for the 18 functions whose results are not exact (see
  "The host's C library") they may differ from the console's in the last
  bits of a double. The console's code for them is its compiler's and its
  library's and is not read (the project's function list names no library
  `sin`, `cos`, `tan`, `atan`, `exp`, `log` or `pow` in the console image,
  only `fmod`'s helper, `floor` and `ceil`, so the console's compiler
  expands or redirects those calls). One host effect was measured
  (200,000 random arguments for each function): the game sets the
  x87 unit to 53-bit precision (`_control87`), and the host's 32-bit math
  library computes on that unit, so under the game's setting its `exp` and
  `pow` return another double for about 70% of arguments (by up to 6 and
  42 units in the last place), `acos` and `asin` for 8% and 21% (1 to 2
  units) and `exp2` for 42 of them; `sin`, `cos`, `tan`, `atan`, `atan2`,
  `log`, `log10` and the float functions do not change. Rounded to float,
  as the game keeps nearly all of them, no result of the 18 changes.
  Recorded, not changed: a wrapper that sets 64-bit precision around those
  five calls would give back the host's own accuracy in double. `exp2` is
  not the game's own call: from -O1 on clang turns `pow(2.0, x)` into
  `exp2(x)` (`unknown_050690.cpp:595`, `unknown_192b90.cpp:63`; at -O0 the
  objects call `pow`), and on this host the two give the same double for all
  of 200,000 random arguments from -64 to 64, under either precision.

## Rules

- **The game source never changes for the port.** Everything the port needs
  lives here; `src/` and `include/` stay byte-matched to retail.
- **The platform layer declares only what the game uses**, worked out from
  the game's own calls: every name is one the game's source uses, and every
  signature, field and constant comes from how the game uses it or from
  retail's bytes.
- **Nothing from the console SDK's headers or documentation**, copied,
  paraphrased or recalled.
- **Libraries are replaced, never decompiled.** The console's C library
  (its `qsort`, math functions and print) is not read from retail; where
  the host's library behaves differently, the difference is recorded
  here.
- The compiler layer follows the same rule: it declares only names the game
  uses. Platform headers should name 16-bit text `wchar_t` (or the game's own
  types) and give every function a calling convention of its own (the
  game's default is `__fastcall`): where the game declares a function
  itself, the convention it gives it, since Microsoft's targets put the
  convention into the C name and two conventions make two names. Test them
  with `--compiler clang` as well as GCC, together (`--platform-from`).
