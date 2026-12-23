# Native port

This folder is the start of the native PC port: the game's decompiled source,
built by another compiler than the console's, with the console's libraries
replaced by native code. It needs no emulator, console firmware or BIOS. See
"Native port" in [docs/RECOMPILING.md](../docs/RECOMPILING.md) for where it
fits in the project.

The console's libraries are replaced as follows: the host's own graphics
library for graphics, a native audio backend for the sound device, the host
system for files, threads, timers and input, and stand-ins for Xbox Live and
voice chat at first.

So far there is a syntax-and-types probe over every game source file (which
can also read the platform lanes' headers from their branches before they are
merged; the port's compiler reads all 1,830 files, see "Current
numbers"), an
object-code survey of the files that pass it, the port's C
runtime with a test that runs (its own stable sort and an allocator that
knows its blocks among it), short tests of the host differences the port
leaves as they are, and `link.py`, which links the game's objects with the
port's own code into one image on the Linux host and runs it (see
[link/README.md](link/README.md)). The whole game also links as a Windows
program with the port's code that builds for Windows (the compiler layer,
the runtime with a gamepad backend on the host's own gamepads, and, over
the runtime's host layer with their source unchanged, the sound device,
the library and the graphics device), with no name missing, and runs
under Wine, presenting the same frames as on Linux (main since lane 4's
graphics files for Windows landed, 2026-12-14; before, two of them were
measured from scratch copies). The runtime's tests pass as Windows
programs under Wine (see "Linking").

## Layout

| Path | What it is |
| --- | --- |
| `compat/` | The compiler layer: what another compiler needs to read the source the way Microsoft's compiler does, and the C library as the game sees it. |
| `compat/msvc.h` | Included before every game file: Microsoft's keywords and `__declspec` forms for GCC, GCC's way through a goto past an initialisation, `wchar_t` as `unsigned short` for clang, one defined, reported meaning for `__assume(0)` with every compiler (see "`__assume(0)`: places the game says it never reaches"), and the functions clang must not optimise because they wait for another thread on plain memory ("Waits on plain memory"). |
| `compat/xmmintrin.h`, `compat/mmintrin.h` | The SSE and MMX vector types with the element members the game reads, and the intrinsics it calls. |
| `compat/string.h`, `wchar.h`, `stdlib.h`, `stdio.h`, `math.h`, `time.h`, `float.h`, `ctype.h`, `wctype.h`, `new`, `new.h`, `algorithm` | The C library headers the game includes, written for the port (see below): each declares only the names the game uses, every function `__cdecl`. `port_crt.h` holds what they share. |
| `compat/msvc_runtime.c` | The port's C runtime: the Microsoft C library names the game calls, the 16-bit wide text calls, the three standard calls whose host behaviour differs from Microsoft's for the game (`rand`, `memcpy`, `fopen`), the port's own stable `qsort`, what clang's code for Microsoft's ABI calls by itself (its `operator delete` refuses an address `operator new` did not hand out), the report of an `__assume(0)` the game reaches, and the reports of clang's type checks in a build that has them. Most of it is for an ELF host; a Windows build takes the print, the allocation functions, `_purecall`, `fopen`, `qsort`, the `__assume(0)` report and the type checks' reports (see "Linking"). |
| `compat/msvc_runtime_test.cpp` | A test of that runtime, built as a game file is (`probe.py --runtime`), on the host or as a Windows program (`--target msvc`, run under Wine with `--wine`); it also checks that the game's test of a `FILE *` before it closes it is an unsigned comparison. In a second mode it releases an object in a pool with `delete`, which the runtime must refuse; in a third it reaches an `__assume(0)` with `HALO2_PORT_ASSUME_STOP` set, where the runtime must stop it. In a fourth, built with clang's type checks, it reads bools that hold 2 and 3 and calls functions through another type, and each must be reported once. |
| `compat/host_differences_test.c` | Short tests of what the host's C library does where it could differ from the console's: its own `qsort` with equal elements (which the game no longer meets), the math functions' last bits, the game's 53-bit x87 precision (`probe.py --host-differences`; see "The sort" and "Host differences"). |
| `platform/` | The platform layer: the console's libraries, replaced, declared the way the game uses them: system services, Xbox Live, voice, networking, sound and graphics. Written by the platform lanes. |
| `runtime/`, `graphics/`, `sound/`, `library/`, `online/` | Native code behind the platform layer: system services, the graphics device, the sound device, the other library calls (movies, compression, the network heap), and networking, Xbox Live and voice; each folder's README says what it does. |
| `link.py`, `link/` | The port's link: every file the probe accepts compiled to an object, linked with the port's own code into one image on the Linux host, and run (`link/README.md`). |
| `play/` | The run harness and gamepad scripts that play the port from start-up through the menus toward the first campaign level, from outside the image (`play/README.md`). |
| `window/` | The port's window: each presented frame shown on the host's display, and the keyboard and mouse as a gamepad (`window/README.md`). |
| `speed/` | The frame-time harness: a whole-game run through `play/` with a sampling profiler loaded into the run's image from outside, and a table of the frames a second at each screen and where the processor time goes, by thread, stage and function (`speed/README.md`). Nothing in it is linked into the port: its sampler sits one folder down (`speed/host/`), where `link.py`, which takes every C file one level under `port/`, does not look. Lane 2's; its switches are in "Switches" below. |
| `longrun/` | What a session of hours or days wears out: the list of the port's counters that come round, a test that starts the graphics device's just below their edge, and a program that plays the whole game for an evening (`longrun/README.md`). Lane 8's; nothing in it is linked into the port. |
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
| `-fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-strict-return -fno-finite-loops` | What clang's optimiser takes for impossible, the game does and Microsoft's compiler lets it: it reads a value by another type than it was written with (everywhere), lets a signed sum wrap, tests `this` and a reference's address for null (`unknown_1dacb0.cpp:654`, `unknown_1e55d0.cpp:1271`), and reaches the end of a function that returns a value (15 functions in 8 files end in `default: __assume(0);`). Without the flags an optimised build drops such a test or read, and a function's end without a return is a trap at -O0 and runs into the next function's code above it. The last one is C++11's rule that every loop ends, by which clang may drop a loop that waits; C++98 has no such rule. Since 2026-12-15; the runtime test has a check for each of the first four and passes at -O0, -O1 and -O2, and stops at every level without them. Each flag changes the code of an -O2 build: 481, 351, 355, 126 and 15 of the 1,828 objects. |
| `-fmax-type-align=4` | An SSE vector read through a pointer is read with an instruction that takes any address. The game builds some vectors in stack buffers that only the console's frames put on a 16-byte boundary, and an aligned read faults there ("Aligned SSE moves at addresses that are not aligned", below). A type whose declaration states its alignment keeps the aligned instructions, so `__m128` (`compat/xmmintrin.h`) does not state it: it has it from the vector inside. At -O2, 827 aligned reads and writes through a pointer are left of 4,885. Since 2026-12-15, with a check in the runtime test. |
| `-Wno-error=address-of-temporary` | Microsoft's compiler lets the game take the address of a temporary (2 files). |
| `-Wno-c++11-narrowing` | The game switches on an `HRESULT` with cases written as unsigned constants (`case 0x8007000e:`, `unknown_0b3d30.cpp`). C++98, the console compiler's language, converts them to the switch's type; clang's C++11 rejects that as narrowing unless told not to. |
| link with `-no-pie` (msvc-elf) | Code for Microsoft's targets is not position-independent. |
| `-DGAME_BUILD=1` (the probe's default with clang; `--no-game-build` leaves it out) | The port builds the whole game, as `tools/game_build.py` does: drafts that do not match yet are in, the checker's stand-ins for them out, and the few globals and class members whose form differs between the two builds (`globals.cpp`, `unknown_081f80.cpp`, `unknown_30e4b0.cpp`, `include/game_results_object.h`) as the whole game has them. The same files compile either way; the objects then define the drafts other files call, and the AI start-up finds the behaviour handler data it needs (`actor_behavior.cpp`, port/link's run). `port/link.py` takes its command from the probe, so it gets the define too. |

**The port's own C code** (the runtime, the compiler layer's
`msvc_runtime.c`, the other folders' C files) is host code, built with its
folder's command for the host's own ABI (`i686-linux-gnu`, or
`i686-pc-windows-msvc` for Windows), not with this table's flags. Those
targets pick a processor with no SSE, so a command that names no SSE
computes on the x87 while the game's own code computes in the SSE unit.
Since round 285 the runtime's commands (`runtime/test.py`'s `RUNTIME_CC`
and `WINDOWS_CC`) and the compiler layer's (`probe.py`'s `HOST_FP_FLAGS`,
in `--runtime`, the Windows start-up and `windows_runtime_command`) name
`-msse2 -mfpmath=sse`, as `port/link.py` does for every port C file on
Linux since lane 7's round 328 (measured there: the sound mixer's voice
path 12 to 18% faster, the same 16-bit output). On Linux such code also
needs `-mstackrealign`: the game's code keeps the stack 4-byte aligned, as
Microsoft's ABI does, and the SSE code keeps some locals at 16 bytes with
aligned moves (the compiler layer's runtime has 11 such moves; without the
realignment the msvc-elf runtime test faults in the float print). The
runtime's own command has had it from the start; the compiler layer's
gained it with the SSE flags.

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
nothing). The float math functions the game calls by name (`sinf`, `cosf`,
`tanf`, `expf`, `logf`, `powf`, `fmodf`, `sqrtf`, and `floorf` and `fabsf`
declared beside them) are defined in `math.h` itself, in double and rounded
to float, as the C++ float forms of the double functions are: 32-bit
Windows C libraries do not export them, and the host's own float functions
are other algorithms whose results differ from the double function's in up
to one call in 57 (see "Host differences"), so a Linux and a Windows build
compute the same only this way. `time.h` links `time` to the Windows C
library's 32-bit `_time32` on a Windows target, where today's library has
no `time` of its own.

**16-bit text.** The game's wide text is 16 bits a character; an ELF host's
C library uses 32. On an ELF host `wchar.h` gives each wide call the game
makes (`wcslen`, `wcsncpy`, `wcsncat`, `wcscmp`, `wcsncmp`, `wcschr`,
`towlower`, `iswspace`, `iswalnum`) the assembler name `port_<name>`, so the
game reaches the port's 16-bit versions and never the host's. A Windows C
library is already 16-bit and keeps the plain names. `iswalnum` counts
western Europe's accented letters too (0xC0 to 0x17F without the times and
divide signs), as both Windows C libraries do (lane 15's round 250).

**The runtime** (`compat/msvc_runtime.c`, built for the host's own 32-bit
ABI):

- the Microsoft names the game calls: `_control87` and `_clearfp` (the x87
  control word, translated from Microsoft's encoding; the game masks every
  exception and sets 53-bit precision), `_vsnprintf` and `_vsnwprintf`
  (Microsoft's bound and result: no terminating zero when the text fills the
  buffer, -1 when it does not fit; `%s`/`%S`/`%hs`/`%ls` by Microsoft's
  rules for each kind of text; `I64` sizes; three-digit exponents; `%p` as
  eight hex digits; integers by the C standard's rules, formatted by the
  runtime itself, so it needs no print function from the host's library),
  `_strnicmp` and `_wcsicmp`;
- the 16-bit wide calls above (the C locale's rules);
- the three standard calls whose host behaviour differs from Microsoft's
  in a way the game relies on, under `port_` names: `rand` and `memcpy` on
  an ELF host (`PORT_MICROSOFT` in `port_crt.h`), `fopen` on every host
  (`PORT_RUNTIME`; see "The host's C library" below);
- `qsort`, the port's own stable sort on every host (`port_qsort`, also by
  `PORT_RUNTIME`; see "The sort");
- what clang's code for Microsoft's ABI calls by itself: `_chkstk` (the
  stack probe of a frame over 4 KB, keeping the register arguments), the
  four 64-bit division helpers (below), `_purecall`, and `operator
  new`/`delete` and their array forms under Microsoft's names (null on
  failure, as on the console; `operator delete` refuses an address that
  `operator new` did not hand out, below).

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
`_aulldiv` (at -O0 and -O1); no game file calls a remainder helper today
(all 1,827 compiled), nor do the stubs in `src/stubs/`. The runtime test
calls all four.

Since round 296 each helper reads its two arguments one at a time into
volatile locals before it divides (lanes 7 and 4's request). The game's
code keeps its stack 4-byte aligned and calls a helper with the arguments
wherever that leaves them; the helpers are host code built with
`-mstackrealign`, which realigns their frame but not the arguments, and
clang (at -O1 and above, with SSE2) took the two 8-byte arguments, 16 bytes
together, for 16-byte aligned and passed them on to its own division
helper with one aligned move. That move faulted at every call from a stack
off a 16-byte boundary, and the runtime's SSE fix-up made it: `_aulldiv`
was the last such place in lane 7's runs, once a frame in the game's
unoptimised build and 134 times in a 260-s level run of the optimised one.
Read one by one, the arguments are loaded four bytes at a time with clang
and GCC at -O0 to -O3, with or without SSE (checked on the objects: no
aligned load of an argument left). GCC never made the move. The runtime
test calls each helper from a stack 4 bytes past a 16-byte boundary, with
no fix-up in its program: with round 295's helpers the clang tests ended
there by SIGSEGV; now they pass (111, 117 and 122 checks with GCC, clang
for Linux and clang with Microsoft's layout).

**The allocation functions and the game's pools.** The game keeps most of
its objects in pools of its own, and an object in a pool has to be released
to its pool. When a class in the game's source lacks the release its retail
class has, its deleting destructor reaches the global `operator delete`
with an address inside a pool. The host's `free` then takes it for a heap
block: it may stop with a message of its own, or damage the heap and let
the program fail much later (a data run of the link met this in the
physics library's objects; the game side is being fixed there). So the
runtime's `operator delete` knows its own blocks:

- `operator new` (and its array form) takes each block from `malloc` and
  notes its address in a table until `operator delete` takes it back. The
  blocks are `malloc`'s own, at `malloc`'s addresses, so sizes and
  alignments are what they were.
- `operator delete` (and its array form) of an address the table does not
  hold writes one line to the standard error stream and stops the program
  (`abort`), at the cause:
  `port runtime: operator delete of 0x0805A0C8, called from 0x0804A7E1:
  operator new did not return this address, or it was released before (an
  object in a pool must be released to its pool). Stopping.` The second
  address is the return address of the call, in the game's code, which
  `port/link.py`'s map names. A block released twice is refused the
  second time the same way. A null pointer is released without a word, as
  always.
- The table is an open-addressing hash table, at most half full, guarded by
  a spin lock (the game allocates from several threads). Measured on this
  host: about 30 ns more for each allocation or release than `malloc` and
  `free` alone (3.2 million of them on one thread), and no wrong answer
  with 8 threads making and releasing blocks at once (3.2 million
  operations, up to 24,000 blocks held). A block the table cannot note is
  not handed out: `operator new` returns null.
- `port_operator_new_owns(address)` answers the same question without
  releasing anything, for the runtime's test and for port code that wants
  to ask first. It is not a game name.
- GCC's build (round 282) defines none of the four Microsoft names. The
  game's objects name the host's own forms of `new` and `delete` there,
  which the host's C++ library gives, so the table above is clang's
  alone. Port code that releases a block the game allocated uses the
  game's own function in a Linux-named link (GCC's, or clang's linux
  target's): `port/library/pages.c` names the host's `operator delete`
  there (Codex lane B's round 641, with the port pull request), and
  port/link.py bridges any Microsoft name the port's code calls to the
  game's function and has a Microsoft-named definition no game object
  names step aside, clang's four among them (`link/README.md`, "Linux
  names (the bridge)"; lane 7's rounds 323 and 324). Rounds 278 to
  281 gave GCC the four names as the host library's pair; with the
  bridge they were a second way to the same functions, and lane 7 asked
  for none. Measured on the port pull request's tree, linked by GCC
  (`link.py --compiler gcc --run 20`) with the old form and without it:
  the same 248 names left undefined, the same 51 names and 7 globals
  bridged, and the same end of the run; without it, 4 fewer renamed
  names and no definition to step aside.

The runtime test checks the table (a block is known from `new` to `delete`
and no other address is: not one inside a block, not a pool's, not the
stack's; 5,000 blocks released in another order), and in a second mode
releases an object in a pool with `delete`: the program must stop with
the message, naming the object's address (`probe.py --runtime`, on the
host and as a Windows program under Wine). The game's own `calloc` and
`free` (one file, `unknown_2cb5b0.cpp`) go to the C library as before.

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

The msvc-elf objects of the game's files take 49 names from the host's C
library (the object survey's "host C library" group, with the `port_`
names below; the float math functions are not among them, see above;
`fwrite` and `fflush` joined when `unknown_2d7aa0.cpp` began to compile).
Each was checked against Microsoft's published behaviour
for the uses the game makes of it (its calls in `src/` and `include/`), and
the console's own library code was not read. Three differ in a way the game
relies on; the runtime gives the game Microsoft's behaviour for them under
`port_` names (an assembler label on the declaration, so host code keeps
the host's own functions): `rand` and `memcpy` on an ELF host, `fopen` on
every host. A fourth, `qsort`, has a result the C standard leaves to the
library; the runtime answers it too, on every host:

| Name (files) | What the game relies on | The host's | The port |
| --- | --- | --- | --- |
| `rand` (4) | Microsoft's documented range, 0 to 32767 (`RAND_MAX`), the seed kept per thread, and an unseeded state that of seed 1; the generator is the one widely published for Microsoft's library (the 32-bit state times 214013 plus 2531011, the result its bits 16 to 30), so the sequence starts 41, 18467, 6334. The game never calls `srand`; it mixes the value with the tick count and the time into seeds of its own (`transport_random.cpp`, `unknown_058dd0.cpp`, `unknown_146240.cpp`, `unknown_18e960.cpp`). | another generator, values to 2^31 - 1 | `port_rand`, with a thread-local state |
| `memcpy` (116) | Two copies, which differ only for overlapping blocks. Microsoft's compiler expands a memcpy of a constant size inline (with `/Oi`, which `/O2` includes, or `#pragma intrinsic(memcpy)`) as a forward copy, dwords first and then the bytes left over: `function_2cb30` (`unknown_03f2b0.cpp:702`) clears an array by copying its cleared first entry one entry up over the rest, which only a forward copy carries through. A memcpy of a size known only at run time calls the library's (the call graph: functions in `/O2` files call it for such sizes only), and the virtual keyboard shifts the text after its movable cursor up and down one character with it (`unknown_23760b.cpp:979` and `:1024`), so the console's library copies overlapping blocks as `memmove` does. | overlap undefined; the host's corrupts a 7-byte copy two bytes up (the runtime test) | `string.h`: a constant size takes `port_memcpy_forward` (inline: dwords, then bytes, in increasing address order), any other size `port_memcpy` (`memmove`) |
| `fopen` (3) | The console's drive paths (`d:\launch.txt`, `game_loop.cpp:515`; the binary file reader and writer, `unknown_2d7880.cpp` and `unknown_2d7aa0.cpp`, take names from their callers) | cannot open them | `port_fopen` maps the name through the platform runtime's `port_host_path` when that is linked (a weak reference: the system services lane's `port/runtime/paths.c`, 0 on success), and opens it as given otherwise |
| `qsort` (11) | Nothing a library promises: the order of elements that compare equal, which a player sees in the lobby's lists and the HUD's messages (13 calls; see "The sort") | each library's own order: this host's keeps their first order, the Windows library tried does not | `port_qsort`, the port's own stable sort, on every host |

Copies the compiler makes by itself (an aggregate assigned) still call the
host's `memcpy`; they never overlap. The forward copy follows the compiler's
`/Oi` rule; in `/O1` files without it a constant size calls the library
too, which differs only for a copy of a constant size that overlaps upward,
and a scan of the game's calls (copies whose source and destination share a
base) finds none there. A Windows build keeps the plain names of `rand` and
`memcpy` (`PORT_MICROSOFT` is empty there): its `rand` is Microsoft's, and
the forward copy is in the header for every host. Its `fopen` is the
runtime's, as on an ELF host (`PORT_RUNTIME` names it `port_fopen`
on every target, with the target's own prefix for C names: an underscore
on 32-bit Windows): a Windows C library opens no console path either, its
`d:` being another drive. Its `qsort` is the runtime's as well, for the
one order on every host. The runtime test built as a Windows program
showed both (see "Linking"): with Wine's `msvcrt.dll` standing in, the
library's `rand` gives Microsoft's sequence and its `memcpy` moves
overlapping blocks as `memmove` does (the console's behaviour), and the
library's own `fopen` failed to open the test's `d:\` path until the
game's call went to `port_fopen`. Microsoft's own DLLs could not be run
here; a build on Windows should run the test there.

Of the other 45, these 29 behave the same for the game's uses:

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
  game's way). `fgets`, `fscanf`, `fread`, `fwrite`, `fflush`, `fseek`,
  `ftell` and `fclose` need nothing else: the binary file writer
  (`unknown_2d7aa0.cpp`) counts the bytes `fwrite` took, tests `fseek` for 0
  and returns `ftell`'s position, which mean the same in both libraries.
- **16-bit text**: none of these names takes wide text. The three print calls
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
  them in reverse order at exit, and the console game never exits. The
  port's start-up keeps it so on the host: it ends a run without running
  the game's destructors (see "Linking", the end of a run).
- **`memset`, `memmove`, `memcmp`, `strlen`, `strcpy`, `strcmp`,
  `strncmp`, `strchr`, `strrchr`, `strstr`, `strpbrk`, `strspn`**: the
  standard's rules in both. Where the game keeps a compare's result it
  tests only its sign (`unknown_0805e0.cpp:199`, `unknown_1502e0.cpp:388`,
  `cseries_memory.cpp`), never the value.

The other 16 are the math functions. `ceil`, `floor`, `fmod` and `sqrt`
agree (their results are exact or correctly rounded in any conforming
library, and so are the float forms `math.h` builds on them). One
difference is left recorded (see "Host differences"): the last bits of the
other 12 math functions (`acos`, `asin`, `atan`, `atan2`, `cos`, `exp`,
`exp2`, `log`, `log10`, `pow`, `sin`, `tan`).

## Linking

Every link puts the objects first, the game's and the port's own, and the
libraries after them, with the port's own code as objects, not archives.
`port/link.py` does so: it builds the C and C++ files of every folder of
`port/` (this runtime in `port/compat`, `port/runtime`, `port/graphics`,
`port/sound`, `port/library`, `port/online` and `port/link`'s start-up; a
new folder joins without a change to it), leaving out the tests (`*_test.*`
and their helpers), and puts their objects beside the game's. A Windows
link must keep that order (below).

`port/link.py --run` then runs the image (`link/README.md` has the
details). A run can be read and driven while it goes (lane 7's options,
2026-12-13):

- `--sample SECONDS`: every SECONDS the run is stopped for a moment and
  read, to show where the time goes: each thread's place and its call
  chain (checked against the image's code), the game's script threads and
  its game time, and with `--frame` the frame file's picture. It writes
  `samples.tsv` and `scripts.tsv`, and in `run.txt` the functions the
  main thread spent its samples in, the game time's steps back and the
  pictures seen again.
- `--watch NAME[+OFFSET|->OFFSET...][:SIZE]` (with `--sample`,
  repeatable): at each sample, also the value of a game global by its
  name in the game's source, 1 to 8 bytes (default 4); `+OFFSET` moves
  the address and `->OFFSET` reads the pointer there and moves from it,
  so a chain such as `NAME->0x44->0x2c` follows the game's pointers.
  `watch.tsv` has a row each time a value changes.
- `--press BUTTON@SECONDS[/HOLD]` (repeatable, or a comma list): a
  gamepad plugged in at the start presses one of the game's buttons
  (`start-button`, `a-button`, `dpad-down`, ...) at SECONDS for HOLD
  seconds (default 0.5). It is the runtime's own scripted gamepad when
  the runtime has one (`HALO2_PORT_GAMEPAD_SCRIPT`, a script file in the
  run's folder, timed from the game's input start-up;
  [runtime/README.md](runtime/README.md), "A scripted gamepad"), else
  `link/pad.c` (timed from the run's start). The host's own gamepads are
  not searched for (`HALO2_PORT_GAMEPADS=0`) unless the environment says
  otherwise, and `run.txt` lists each press with the second it came in.
- `--pad-script FILE`: the runtime's scripted gamepad replays FILE (its
  own format, `runtime/gamepad_script.c`) in place of `--press`.
- `--stand-in NAME` (lane 7's round 309, 2026-12-14): a measurement's
  answer for a game global that nothing in the game's source sets yet, so
  a run passes a known stop without a changed game file. The stand-ins on
  offer are the blocks of `link/stand_ins.cpp`, built as a game file (one
  macro per name, `PORT_LINK_STAND_IN_<NAME>`, defined for that file alone
  in the ELF and the Windows builds; with none asked it compiles to an
  empty object, and a name the file does not offer is refused). Stop 8,
  the physics solver's scratch block, is `--stand-in g_484b38`: the
  global is declared as the game declares it, so the object name is the
  game's own on every compiler and target, and a static constructor
  points it at a zero-filled record of the stand-in's own before the
  game's main function runs, saying so on the standard output (`run.txt`
  lists those lines). The game's objects are the same with or without
  it. A stand-in is not retail's value: what sets the global is still the
  game source's question (`link/README.md`, "Stand-ins a run asks for").
  Stop 9, the physics library's start-up values, is no longer a scratch
  change: port/library's loader reads them from the player's own
  executable (`HALO2_PORT_XBE`; `library/README.md`, "Physics
  start-up").

**What `link.py` ends with.** Its lists are written in every case but 1 and 2;
where two of these meet, the first in this order counts: 130, 3, 4, 6.

| Status | Meaning | Lets the link go on |
| --- | --- | --- |
| 0 | every step asked for was made (what a run or a Windows run did is in `run.txt` and `windows/run.txt`) | |
| 1, 2 | an option that does not go with the others, a tool that is not installed or no file that matches; nothing was built | |
| 130 | Ctrl+C | |
| 3 | a port file does not compile and was left out of a link (`port-left-out.tsv`) | `--allow-left-out` |
| 4 | a Windows image lacks a name that a port file refers to (`windows/undefined.tsv`) | `--allow-missing` |
| 6 | a name that lies inside another file's record has to be made a place in that record and cannot be (`inside.tsv` says why; lane 7's round 350) | `--allow-apart`: those names keep memory of their own |

`--no-join` (round 350 too) leaves every such name with memory of its own, as
links did before, and is for a comparison: the game then reads zeros where
one file writes the record and another reads the name (the head-up display).
The game's own program has other statuses: 5 at a time limit, 3 after a
crash on Windows, 99 where the runtime stops it, 2 for a second copy on
the same drives and for a fixed place in memory that no start could get
(`runtime/README.md`, "When a drive fails" and "The fixed places").

Four things about a run that touch this layer:

- **The files a run opens.** With `--trace-files` the run goes under
  strace, and `files.tsv` lists every file it opened by name in a console
  drive's folder, by drive, in the order of the first open: its opens,
  failed opens and opens for writing, its size, and whether it is a file
  or a folder (nothing a file holds is recorded). That shows what the
  game's `fopen` and the platform's file calls asked the host for, and
  that nothing is opened for writing on `d:`.
- **The end of a run.** The console never runs the game's exit-time
  destructors: its game ends by rebooting. On a host the C library runs
  every function registered with `atexit` when the process exits, and
  clang's code registers the destructor of every static object of the
  game there while the static constructors run (29 in 22 files; one of
  them, the network observer's, faulted after a system link join). So the
  port's `main` (`link/start.cpp`), before it calls the game's main
  function, registers an exit-time function of its own that ends the
  process at once with the exit status. Exit-time functions run in the
  reverse order of their registration, so the port's own, registered
  later (the sound device's output, the push buffer recorder), still run,
  and the game's destructors, registered before `main`, never do. The run
  ends with the status the game or the port gave.
- **Memory with a new user (stop 13).** Lane 7's round 309 traced stop 13
  to the Vulkan backend writing a render surface's image back over memory
  the texture cache had already handed on (`link/README.md`). The game
  says when memory changes hands: it calls the platform's page-protection
  call right after
  each lend and taking back of the cache, a render surface made in lent
  memory, a map's block, the game state's and the movie player's memory.
  Since 2026-12-14 (lane 12's round 269) host code can hear of it: it
  gives the runtime a call with `port_host_physical_protect_call`
  (`runtime/host_memory.h`), and the runtime's page-protection call makes that
  call, after each change it made, with the pages (the game's addresses,
  whole pages) and the game's `PAGE_` word. The graphics backend's side,
  dropping its images over the range without copying them back, is lane
  4's (lane 7's candidate fix did the same through a weak name in a
  scratch root). The call is registered rather than named weakly so that
  no link counts an undefined name: `link.py`'s groups count a weak name
  left undefined as a platform name to implement.
- **Aligned SSE moves at addresses that are not aligned (stop 10).** The
  console's compiler happens to put some of the game's stack buffers on a
  16-byte boundary, and the game reads the objects it builds there with
  moves that need one; the port's compiler owes a char array no
  alignment, so such a move faults (the online lane's stop 10,
  `online/README.md`: `function_3009e0`'s shape buffer, read with
  `movaps` on the vehicles' ray tests in a multiplayer game). Since
  2026-12-15 (lane 12's round 271) the runtime makes such a move
  unaligned and lets the thread go on, in every program that links it,
  `link.py`'s run image and the Windows link among them
  (`runtime/sse_fixup.c`; on Linux from a SIGSEGV handler that passes
  every other fault to the one before it, `link.py`'s report; on Windows
  as the first vectored exception handler). Each place is reported once
  on the standard error with its callers; `HALO2_PORT_SSE_FIXUP=0` turns
  it off. Host code that sets its own SIGSEGV action after start-up calls
  `port_sse_fixup_install` (`runtime/host_faults.h`) after it. Only
  moves are made: at -O0 the game's code reads through a pointer only
  with moves (counted, `runtime/README.md`). At -O2 clang folds the read
  into the arithmetic (`mulps 0x20(%eax),%xmm1`), which the fix-up does not
  take: both optimised campaign runs of 2026-12-15 that got past the first
  levels stopped at one, in the physics code. Since that day
  `-fmax-type-align=4` ("The compiler") has such reads take any address,
  so the fix-up is left with the types that state an alignment. The game
  source's answer (the buffer aligned) is still its owner's to take.

A Windows link must keep the order of objects and libraries:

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
  must not differ.

**A Windows link of the whole game** (2026-12-13, with LLVM's `lld-link`,
which follows Microsoft's linker's rules; `probe.py --compiler clang
--target msvc --windows-link --keep-units <link tag>` repeats it, and
`--windows-run SECONDS` runs the result under Wine). Microsoft's own
library files are not on this host, so each DLL's import library is made
(`llvm-dlltool`) from the export list of the 32-bit DLL in the host's Wine
installation; only the export tables are read. The C library is
`msvcrt.dll`, the older system library, or `ucrtbase.dll`, today's, one at
a time; `kernel32.dll`, `ntdll.dll` and `ws2_32.dll` are beside it, with
the 46 names the game's objects share with them decorated as a Windows
SDK's import library has them (`_Sleep@4`), so the system libraries do
offer each of them. The objects:

- all 1,827 game files compiled by the probe's msvc target at -O0 (COFF),
  with `port/link.py`'s generated units (`build/port/<tag>/keep/*.cpp`, the
  out-of-line copies of the 63 inline functions other files call) compiled
  for the msvc target in place of their 46 files' objects;
- the port's own code built for Windows: the compiler layer's runtime
  (the host's C headers standing in for Windows's), the runtime's
  Windows files (`runtime/test.py`'s list: everything but the Linux
  event-device backend, over `runtime/host_windows.c`), the port's C++
  files as game objects (`link/start.cpp`, the online folder's) and every
  other port C file: first with nothing but the compiler's own headers
  (`library/checksum.c`, `library/movie.c`, `online/online_host.c`), and
  a file that includes a C or POSIX header once more with
  `runtime/windows` first on the include path (below; 30 files build
  that way, their source unchanged); these come first on the link line;
- the port's own Windows start-up (since 2026-12-13; before, the probe
  generated one): `runtime/windows/start.c`, the image's entry point in
  place of the static part of Microsoft's C library, with the part for
  the C library DLL the image is linked against (`start_msvcrt.c` or
  `start_ucrtbase.c`). It has the DLL make the arguments, runs the C++
  initializers, calls `link/start.cpp`'s `main` and gives it the `on_exit`
  that glibc has and the Windows C libraries lack, with the status `exit`
  was called with. Since round 267 (2026-12-13) it also sets a handler
  for the console's events: Ctrl+C, Ctrl+Break and the closing of the
  console end the program through `exit`, so the exit-time functions run
  (the stop of the gamepads' motors among them), where Windows's default
  ends it at once; a second Ctrl+C ends it at once all the same
  ([runtime/README.md](runtime/README.md), "The program's start on
  Windows").

It links with `msvcrt.dll` and with `ucrtbase.dll` with **no name missing
and no duplicate definition** since lane 4's graphics files for Windows
landed on main (2026-12-14: the graphics memory file on the runtime's
twin views and the hardware backend with the Windows structure sizes;
lane 12's round 269 Start, `--keep-units`): 53 port files built for
Windows, 33 of them the other folders' host files over the runtime's
host layer (14 of the graphics device's, 15 of the sound device's, 3 of
the library's, the link folder's scripted gamepad), and only the Linux
event-device backend without a Windows build (the Windows gamepad
backend is its twin). Without the keep units the image lacks only the 63
game inline functions they give. Before, it lacked **31 names (152
before 2026-12-13), every one a name the two graphics files without a
Windows build defined on Linux**: 14 the graphics memory file's, 17 the
hardware backend's. No game name was ever missing, nothing the runtime or
the compiler layer gives, and nothing of the sound device's or the
library's. The map shows each of the 46
namesakes defined by the port's own object (41 by the runtime's, 5 by the
online lane's offline file) and none imported. With `ucrtbase.dll` the
same 31 are missing: the five C calls the game makes by name that this
DLL does not export come from the start-up's part for that DLL (the table
below), and the probe names
any C library call an image takes from `ntdll.dll`'s export list instead
of its C library's (none).

One name is defined twice, by design: the library folder lays out one
class's method table itself, and the game file with that class emits a
table too. The Linux link takes the library's strong definition over the
game file's weak one; a Windows link stops on the pair, so the probe
links once more with the first definition kept (the port's objects come
first) and checks on the map that the kept one is the port's. Any other
pair of definitions stays an error. A real Windows build needs the same
rule: the library's object ahead of the game's and the linker told to
keep the first, or the game file's table left out.

**The other folders' host code on Windows.** The graphics and sound
devices and the library are written against C and POSIX names, as the
runtime is. `runtime/windows` holds one small header for each C or POSIX
header those files include (`stdio.h`, `stdlib.h`, `string.h`, `math.h`,
`errno.h`, `time.h`, `pthread.h`, `unistd.h`, `fcntl.h`, `dlfcn.h`,
`malloc.h`, `fenv.h`, `sys/stat.h`, `sys/types.h`); each leads to
`runtime/host_windows.h`, whose calls `runtime/host_windows.c` defines
over the Windows C library DLL and Windows calls whose names the game
does not use. With that folder first on the include path a file compiles
for `i686-pc-windows-msvc` as it is. `runtime/windows/host_layer_test.c`
checks the calls added for those files (70 checks of 38 calls, with
`asinf`, `log10f`, `fputc` and `stdout` since round 276, which the online
folder's voice files and its test's host part call): the same
source passes on Linux against the host's own library and as a Windows
program under Wine. A file that loads a host library at run time calls
`dlopen`, `dlsym` and `dlclose` from `<dlfcn.h>` as on Linux; on Windows
they are the host layer's, over the system's loader calls, so the file
needs only the library's Windows file name and, for its calls, the
standard calling convention ([runtime/README.md](runtime/README.md),
"The host layer for the port's other folders").

What each host file needs to build for Windows, beyond the C library's
memory and string calls (2026-12-13; "given" means the host layer has it
and the file builds and links):

| File | What it needs | State |
| --- | --- | --- |
| `graphics/graphics_device.c` | a mutex and a condition variable with static initializers, a thread that is started and later joined, the steady clock and a sleep until a given time on it | given |
| `graphics/graphics_raster.c` | drawing threads (started, detached, woken through conditions), a mutex taken without waiting, the number of processors, the floating-point environment saved and put back, a number read from text, the float math below | given |
| `graphics/graphics_pixel.c`, `graphics/graphics_program.c` | the float forms of the math calls (floor, absolute value, square root, power, base-2 exponent and logarithm, round to nearest integer) and infinity: the Windows C library DLL for 32-bit x86 exports none of them | given (inline over the double calls; the base-2 exponent from the natural one, because that DLL has none) |
| `graphics/graphics_record.c` | a text file written through a stream, renamed when done, the time of day, a call at exit | given |
| `graphics/graphics_target.c` | stream files, rename over a file already there (the frame file is written under a temporary name and renamed over the last one, as POSIX allows), remove, the steady clock | given (the host layer's `rename` replaces since 2026-12-13; the C library's refused, so the Windows run wrote the frame file once and then noted that it could not) |
| `graphics/graphics_draw.c`, `graphics_push.c`, `graphics_resources.c`, `graphics_shader.c`, `graphics_state.c` | nothing more | given |
| `graphics/graphics_memory.c` | one block of memory seen at two fixed addresses (on Linux an in-memory file mapped twice), and the program started again with address randomisation off when a library already sits at one of them; its set-up function is called with the program's arguments, which only the Linux C library passes | **given, and main's file uses it since 2026-12-14** (2026-12-13): the runtime's `port_host_map_twin` and `port_host_unmap_twin` (`runtime/host_memory.h`; Linux and Windows forms, both tested) map the block at both addresses and tell an address in use (until round 309 the Linux restart was the file's own; since then the runtime gives every program its fixed places before anything else runs, on both hosts, `runtime/README.md`, "The fixed places") from other failures. Windows places a view only at a multiple of 64 KB, so there the block starts at the boundary below the first address (0x83140000, 0x5000 bytes lower) and both views land on such boundaries; the runtime's reservation of the game's physical memory, which ends at 0x83145000 inside that 64 KB unit, is made in two parts there, and the block takes the last one over (the game's last 0x5000 bytes are then the block's first; without the split the view is refused, error 487, measured under Wine). A Windows program fixes its load address at link time and needs no restart; there a start-up function gets no arguments. Measured with a scratch copy of the file switched to the two calls: it builds for Windows, and the game runs past the device's frame buffer set-up |
| the hardware backend's file in `graphics/` | the host's graphics library loaded at run time and its calls found by name, a call at exit, a mutex taken without waiting | **on main since 2026-12-14** (lane 4's round 341 and 342 files; until then:) those are given (`dlopen`, `dlsym`, `atexit`, `pthread_mutex_trylock`), but main's file checks six of that library's structure sizes against the Linux layout only. Microsoft's layout aligns a 64-bit field to 8 bytes where the 32-bit Linux layout aligns it to 4, so the structures with 64-bit fields are larger, as that library's Windows build expects. Lane 4's round 340 file has the Windows sizes, the standard calling convention and the library's Windows file name; measured in a scratch tree (2026-12-13), it builds over the host layer unchanged, links, and under Wine loads the library and switches the backend on ("The whole game under Wine", below) |
| `sound/common.c` | a mutex one thread may take twice, with a static initializer; the steady clock | given |
| `sound/filter.c`, `environment.c`, `modulation.c`, `reverb.c`, `routing.c`, `mixer.c` | the double math calls (sine, cosine, tangent, arc sine, power, exponent, square root, absolute value), minimum and maximum, the base-2 exponent, round to nearest integer, the test for a finite value | given |
| `sound/mixer.c` | a call at exit | given |
| `sound/effects.c` | a copy between overlapping blocks | given |
| `sound/decoder.c`, `sound/output.c` | structure members named `read`, `write` and `close`: the host layer's POSIX file calls must be functions, not macros, or the members' uses are rewritten | given (they are inline functions now) |
| `sound/output.c` | a file opened by path, a write at a given offset that leaves the file's position alone, text to the standard error | given (the write at an offset is a seek, a write and a seek back under a lock) |
| the sound-server output file in `sound/` | the sound server's client library loaded at run time, its calls found by name, the library closed again | given, so it builds; on Windows there is no such library to load, and the file then opens no output. Sound through a Windows sound service needs a backend file of its own |
| `sound/buffer.c`, `device.c`, `samples.c`, `stream.c` | nothing more | given |
| `library/pages.c` | a mutex with a static initializer; its method table is the name defined twice (above) | given |
| `library/blocks.c`, `checksum.c`, `encode.c`, `movie.c` | nothing more | given |
| `link/pad.c` | a thread that is started and detached, the steady clock, a short sleep, a sort | given |

The build is measured; the behaviour on Windows is measured only as far
as the run below goes (the graphics device's creation) and by the host
layer's own test. The sound device and the library have not run in a
Windows program yet.

| Name (objects) | Where a Windows build gets it |
| --- | --- |
| `_chkstk` (88), `_alldiv` (1), `_aulldiv` (1), `_fltused` (886) | The static part of Microsoft's C library, which every Windows link takes by default (the runtime builds its own for an ELF host only). In the test `ntdll.dll`'s import library stood in; without it these four are unresolved. The Windows run below calls `ntdll.dll`'s `_chkstk`, `_alldiv`, `_aulldiv`, `_allrem` and `_aullrem` and gets the right results. |
| `atexit` (22), `printf` (1), `fscanf` (1), `sprintf` (1), `vsprintf` (1) | `ucrtbase.dll` exports none of them (`msvcrt.dll` has all five): today's C library defines the print and scan calls inline in its headers, and `atexit` in its static part. A build against it needs Microsoft's out-of-line print and scan library (`legacy_stdio_definitions.lib`) for the four print and scan calls the game makes by name, and should check with `/VERBOSE` that the member it takes for them defines nothing the runtime defines (below). The port's links with `ucrtbase.dll` (since 2026-12-13) take them from the start-up's part for that DLL, `runtime/windows/start_ucrtbase.c`, linked into that image only, each over the call the DLL exports for it (`_crt_atexit`, `__stdio_common_vfprintf`, `__stdio_common_vfscanf`, `__stdio_common_vsprintf`), with the DLL's set-up of the program's arguments, which Microsoft's start-up asks for. Before, `sprintf` and `vsprintf` were not even counted missing: the link took them from `ntdll.dll`'s export list (its small C library of its own), and so it did the host layer's `_vscprintf` (no longer used), whose call crashed under Wine. A build against `msvcrt.dll` needs none of this. |
| `sinf`, `cosf`, `tanf`, `expf`, `logf`, `fmodf`, `sqrtf`, `powf` (21 objects) | Neither DLL exports them for 32-bit x86 (`ucrtbase.dll` has `powf`): now defined in `compat/math.h` (above). |
| `time` (10) | `ucrtbase.dll` has only `_time32` and `_time64`: `compat/time.h` now links `time` to `_time32` on a Windows target. |
| `__tls_index`, `__tls_array` (2 objects, since lane 2's round 248) | The static part of Microsoft's C library defines them, with the image's thread-local directory, for code with a `__thread` variable. Since round 293 the port's start-up defines them (`runtime/windows/start.c`: `_tls_used`, `_tls_start`, `_tls_end`, `_tls_index`, and `_tls_array` as the number 0x2c), so a port file may use `__thread` on Windows; with the two graphics files that do (a queued draw's fog colour, a drawing thread's first band) the whole game's Windows link, the kept units in place, went from 2 names missing to none with each DLL, and its 60 s run under Wine needs no stand-in (2 before). |
| nothing from the runtime (since 2026-12-12) | It used to need `stderr` in the host header's form (a Windows header makes it a call) and `__tls_index` and `__tls_array` for the thread-local `rand` state (the C library's thread-local support, in its static part). Now the part a Windows build takes calls only plain C functions: `_purecall` writes its message with `_write` to handle 2, and `rand`, `memcpy` and the wide calls, which a Windows build takes from its C library, are built for an ELF host only. Every C library's headers for 32-bit x86 declare those functions alike, so the host's headers compile it as Windows's would. The runtime's integers do not use the host's `snprintf`, which neither DLL exports (Microsoft's older library spells it `_snprintf`). |

The names the link used to lack apart from those (2026-12-12, before the
port's own Windows code joined it: 456 with `msvcrt.dll`) were the 325
console library calls the runtime and the online lane now give it, 120
C++ names (57 the port's own code defines, 63 game inline functions the
keep units now give) and the platform layer's own names and globals.

**The whole game under Wine** (2026-12-13; since 2026-12-14 main's own
files run it with no stand-in and nothing missing, "Current numbers").
(`--windows-run 30`, the `msvcrt.dll` image
again with a stand-in for each of the 31 missing names: a function writes
its name and its caller and ends the program, a global is 64 KB of zeros.)
The program runs its start-up, the game's static constructors and the
game's main function through its first steps on the runtime's Windows
code, makes its first graphics call, the graphics device's creation
(until 2026-12-13 it stopped there), and stops inside it, in
`graphics/graphics_device.c`'s frame buffer set-up, at the first call into
the graphics memory file. No drive folder is made before it. With a
scratch copy of that file on the runtime's twin calls (`--windows-source`,
2026-12-13) the run goes on to the hardware backend's first call in the
device's creation, and with the backend's calls (17 since 2026-12-13)
standing in as "no backend" the whole game runs on the headless device for the run's 60 s,
its drives written as on Linux and its frame 1,000 the Linux build's,
byte for byte ("Current numbers"; so does the `ucrtbase.dll` image). With
the game's data on `d:` and a scripted gamepad (2026-12-13, 150 s, the
`msvcrt.dll` image with the same two scratch copies, against `link.py
--run 150` on Linux with the same script) it runs as the Linux build does:
every scripted step arrives, the drives hold the same files after the run
(`n:` 6, `u:` 2, `z:` 12, `t:` none), `d:` is only read, and the last
frame is alike (640 x 480, 38,581 pixels not black and 2,117 colours
against Linux's 38,618 and 2,113; the frames are taken at different
moments, so not byte for byte). The next
steps on Windows are lane 4's:
the memory file switched to the two calls, and the hardware backend's
Windows structure sizes.

The same with lane 4's round 340 graphics files, which have those sizes
and are not on main yet (2026-12-13; a scratch tree with that lane's
`graphics/` folder as committed, and the memory file's scratch copy):
14 of the graphics folder's files build over the host layer unchanged,
the hardware backend among them, and the image links with one name
missing, a game inline function whose keep unit the scratch tree could
not use (none of the port's; the probe uses such units since
2026-12-14). Run under Wine with
`HALO2_PORT_GRAPHICS=vulkan`, the backend loads the host's graphics
loader through the host layer's `dlopen` and `dlsym` (`vulkan-1.dll`,
Wine's, which leads to the Linux host's own loader), says "Vulkan backend
on" with the host's software device, and the game runs its 60 s; frame
1,000 is byte for byte the frame of the headless run, of main's files
and of the Linux build. So nothing more is needed from the host layer
for the backend; once lane 4's files and the memory file's switch are
on main, the Windows link should lack nothing.

**Ctrl+C in the whole game under Wine** (`--windows-run 60
--windows-interrupt 10`, 2026-12-13). The run gets a terminal of its own
as its standard input, which makes Wine give the program a console, and
Ctrl+C is typed at it 10 s after the start-up has called `main`, while
the game is in its frame loop. The start-up's handler says so on the
standard error, an exit-time function registered after `main` began runs
(the probe adds one that says so to the run's image, registered as the
port's own are: after `link/start.cpp`'s end of a run, so before it in
the order of the way out), and the program ends at once with the
handler's status, with either C library DLL. Without the handler the
program would end with the same status and neither line.

**What a Windows build of the port needs** (2026-12-13; `probe.py
--windows-link` does all of this in `windows_link()`, and lane 7's
`port/link.py --windows`, below, follows it):

- the game's objects with the probe's command for the msvc target (COFF),
  and `port/link.py`'s keep units compiled the same way in place of their
  files' objects;
- the compiler layer's runtime (`probe.windows_runtime_command()`), the
  runtime's Windows files (`runtime/test.py`'s `WINDOWS_RUNTIME`, built
  with its `WINDOWS_CC`), the port's other C files with
  `-Iport/runtime/windows` first when they include a C or POSIX header,
  and the port's C++ files as game objects;
- the start-up: `runtime/windows/start.c` and the part for the C library
  DLL, `start_msvcrt.c` or `start_ucrtbase.c` (`runtime/test.py`'s
  `WINDOWS_START`, `WINDOWS_START_LIBRARY` and `WINDOWS_ENTRY`);
- import libraries: the C library DLL's (`probe.windows_import_libraries()`)
  and the system DLLs' with every standard call the objects define or
  import named with its argument bytes (`probe.windows_decorated_libraries()`:
  `kernel32`, `ntdll`, `ws2_32`, `winmm`), or a Windows SDK's own on
  Windows;
- the link: `lld-link` with the probe's `WINDOWS_LINK_FLAGS` (since
  2026-12-14 a list a Windows mode can read: `/NOLOGO /MACHINE:X86
  /SUBSYSTEM:CONSOLE /NODEFAULTLIB /SAFESEH:NO /LARGEADDRESSAWARE
  /STACK:8388608 /DEMANGLE:NO`; the comment beside it says why each) and
  `/ENTRY:port_windows_start` (`WINDOWS_ENTRY`), the port's objects
  first, then the game's, then the start-up's two, then the C library's
  import library and the system's; the one pair of definitions above
  (the library's method table) kept first;
- a run: under Wine with the host's address randomisation off (as the
  probe's; since round 309 the program also runs with it on, as on a real
  PC), its time limit given by `HALO2_PORT_WINDOWS_SECONDS` (the
  program ends itself with status 5), a crash reported on the standard
  error as `port windows: crash: ...` (status 3), and Ctrl+C ending it
  through `exit` with status 0xC000013A, the handler's line on the
  standard error (a Linux host sees 58, that status's lowest byte).

`link/start.cpp` builds and runs as it is: its `main` (the plain symbol
`main`) is taken through the start-up's alternate name, and `on_exit` and
`_exit` are there. A link with Microsoft's own start-up instead would
look for `_main`, the C name of `main` on Windows. Lane 7's round 308
(2026-12-14) gives `main` its label by object format in `link/start.cpp`:
the plain `main` in an ELF object, `_main` in a COFF one; the start-up
takes either.

**`port/link.py --windows`** (lane 7's, round 308, 2026-12-14): after the
Linux link, the same game and port files linked as a Windows program by
the recipe above, read from the probe and from `runtime/test.py` rather
than copied (the probe's tools, DLL folder, import libraries, compiler
layer and port C commands, the runtime's Windows files and command, the
start-up's files and entry point; the linker's flags from the probe's
`WINDOWS_LINK_FLAGS` once lane 7 reads them there). Its options:
`--windows-library NAME` (msvcrt, ucrtbase; repeatable; default each one
the DLL folder has), `--windows-dlls DIR` (the 32-bit DLLs whose export
lists make the import libraries; default a Wine installation's),
`--windows-source PORTFILE=FILE` (a scratch form of a port file built in
its place, as the probe's option), and `--windows-run [SECONDS]` (the
image linked once more with a stand-in for each missing name and run
under Wine for that long, default 30; the program ends itself, and
`windows/run.txt` says where it stopped). `port/link/README.md` has the
details.

**A Windows run, as far as this host allows** (2026-12-12; `probe.py
--compiler clang --target msvc --runtime --wine` repeats it). The runtime
test, built as a Windows program, runs under Wine:

- The program: the test compiled as a game file for the msvc target
  (COFF, -O1), the runtime compiled for `i686-pc-windows-msvc`, and the
  port's Windows start-up (`runtime/windows/start.c` and the C library
  DLL's part; a start-up the probe generated until 2026-12-13) in place
  of the static part of Microsoft's C library (which this host does not
  have). `lld-link` links them with import libraries made from the export
  lists of Wine's `msvcrt.dll` (or `ucrtbase.dll`), `ntdll.dll`,
  `kernel32.dll` and `winmm.dll`, as the link above does.
- With `msvcrt.dll` it links and passes all 119 checks under Wine (the
  sort's ten and the allocation table's five among them), and the test's
  second mode ends as it must: the runtime refuses the object in a pool
  with its message and the program stops with status 3. The
  print checks pass too: 20,000 of 20,000 random float prints agree with
  the model of Microsoft's rules and 20,000 of 20,000 random integer
  prints with the host's `snprintf`, printed by the runtime in a Windows
  program. So on Windows the game gets the runtime's print, allocation,
  sort and case-blind compares (the link map takes them from the runtime's
  object, and with the runtime's `_vsnprintf` renamed away, Wine's own
  is used and three of the float checks fail), the C library's
  `rand` (Microsoft's sequence), `memcpy` (overlapping blocks moved as
  `memmove` does), 16-bit wide calls, text-mode files (CR LF read as LF)
  and 32-bit `time`, and `ntdll.dll`'s 64-bit division helpers and stack
  probe.
- It found one difference, now answered: the game's `fopen` of a console
  path (`d:\...`) went straight to the C library, which cannot open it.
  `fopen` now goes to the runtime's `port_fopen` on every host
  (`PORT_RUNTIME` in `compat/port_crt.h`); before, 86 of the 88 checks
  of that day passed.
- With `ucrtbase.dll` it links since 2026-12-13, with the start-up's
  part for that DLL giving the calls it lacks (the table above), and
  passes the same checks.
- Since lane 15's round 250 the test makes 127 checks with GCC, 133 with
  clang for Linux, 139 in the port's own build and 137 as a Windows program.
- What this does not show: Wine's DLLs are Wine's own code, written to
  behave as Microsoft's, not Microsoft's; a build on Windows should run
  the same test there. The system services now build for Windows too
  (the whole game's link above); the graphics and sound devices do not
  yet.

What a library member that also defines one of the runtime's names does,
measured with scratch objects and archives (`lld-link`; Microsoft's linker
documents the same rule, and its library layouts could not be checked
here):

| Layout | Result |
| --- | --- |
| runtime object first, a library member with only `_vsnprintf` | the member is never loaded; the runtime's is used |
| runtime object first, a member loaded for `printf` that also defines `_vsnprintf` (plainly, or as an inline function kept out of line) | duplicate definition error |
| the same with `/FORCE:MULTIPLE` | a warning; the first definition, the runtime's, is used |
| the library before the runtime object on the command line | duplicate definition error (the member was loaded before the runtime's definition was seen) |
| the runtime as a library after the C library | the C library's `_vsnprintf` is used, silently |
| the runtime as a library before the C library | the runtime's is used |

So the rule above holds: the runtime goes in as objects (or as a library
ahead of the C library), the C library last, and a duplicate definition
error means a library member that must not be taken.

## Running the probe

From any checkout, with GCC and clang:

    python port/probe.py                                  # GCC, the probe's own command
    python port/probe.py --strip-asm                      # GCC, Microsoft asm blocks removed first
    python port/probe.py --compiler clang                 # clang, the port's flags (msvc target)
    python port/probe.py --compiler clang --target msvc-elf --objects
    python port/probe.py --compiler clang --target msvc-elf --runtime
    python port/probe.py --compiler clang --host-differences
    python port/probe.py --compiler clang --target msvc --windows-link    # needs lld-link and Windows DLLs
    python port/probe.py --compiler clang --target msvc --windows-link --keep-units <link tag> --windows-run 30
    python port/probe.py --compiler clang --target msvc --windows-link --keep-units <link tag> --windows-run 60 \
        --windows-source port/graphics/graphics_memory.c=<scratch copy>        # another lane's file, measured
    python port/probe.py --compiler clang --target msvc --runtime --wine  # the runtime test as a Windows program
    python port/probe.py --narrow-params --compiler clang --target msvc-elf   # parameters that carry more than their type
    python port/probe.py --waits --compiler clang --target msvc-elf           # loops that wait on plain memory
    HALO2_PORT_TYPE_CHECKS=1 python port/link.py --compiler clang --run 60    # the whole game with clang's type checks
    python port/probe.py --call-types <the run's log> --image <its program>   # that run's reports, named and reduced
    HALO2_PORT_TYPE_CHECKS=1,stack python port/link.py --compiler clang --game-opt 2 --run 60   # optimised, every check
    python port/probe.py --call-types <log>,<log> --image <their program> --list   # two copies' logs, every call place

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
platform layer's own `port_` names, the C++ names that no object defines
(those of a file that does not compile, the platform layer's and the
libraries' C++ names, and inline functions that no object keeps a copy of),
and any console library function that files call under two calling
conventions, which no single file shows), `--opt 0|1|2` (with `--objects` or
`--runtime`, the optimisation level; default 1, and `port/link.py` builds
the game at 0), `--runtime` (build and run the runtime test in this mode;
where the test's `operator delete` is the runtime's, on clang's msvc
targets, run it once more in its second mode, which releases an object in
a pool with `delete`, and check that the runtime refuses it with its
message and stops the program; with clang the test is built a second time
with clang's type checks and must report each of its places once; then the float print check against the
model and an integer print check against the host's `snprintf`; with the
msvc target, which makes COFF objects, it builds the test as a Windows
program, see "Linking"),
`--print-cases N` (each print check's random cases,
default 20,000; 0 skips them), `--wine` (with `--runtime --target msvc`:
run the Windows programs under Wine, only in a prefix that exists and
needs no update, so that Wine never starts `wineboot` for it; the probe
never stops a Wine process), `--host-differences` (build
`compat/host_differences_test.c` as host code with GCC or clang and run
it; see "The sort" and "Host differences"), `--windows-link` (clang, msvc target: compile
every file to COFF objects, at -O0 unless `--opt` is given, and link the
whole game with the port's code that builds for Windows with `lld-link`,
once with each Windows C library, every image entered through the
port's Windows start-up, `runtime/windows/start.c` with the C library
DLL's part; a port C file that includes a C or POSIX header is built
over `runtime/windows`, and the summary counts those files by folder;
see "Linking"), `--keep-units TAG`
(with `--windows-link`: `port/link.py`'s units for the inline functions
other files call, from `build/port/<TAG>/keep`, or a folder's path; a unit
made in another tree, which includes its game file by that tree's path,
is compiled with that tree's root mapped away as this worktree's is, so
its file-name strings are the game object's and it is used: since
2026-12-14, after lane 4 found such units left out), `--windows-run SECONDS`
(with `--windows-link`: run the `msvcrt.dll` image under Wine with a
stand-in for every missing name; the program ends itself after SECONDS;
a crash is reported with the function it happened in, or, when it is in
a system DLL, the image's functions whose addresses are on the stack, and
for an access violation the address read or written; with
`--windows-run-library ucrtbase` the `ucrtbase.dll` image runs instead;
with `HALO2_PORT_FRAME_FILE` set, and `HALO2_PORT_FRAME_NUMBER` if one
frame is wanted, the graphics device writes that frame and the summary
gives its size, its pixels that are not black and its colours),
`--windows-interrupt SECONDS` (with `--windows-run`: the run has a
terminal of its own as its standard input, and Ctrl+C is typed at it
SECONDS after the start-up has called `main`; the summary says whether
the start-up's console handler said so, whether an exit-time function
registered after `main` began ran, and the status),
`--windows-source PORTFILE=FILE` (with `--windows-link`, repeatable: build
FILE in place of the port's PORTFILE, the port file's folder still on the
include path, to measure a scratch Windows form of another lane's file
without changing it), `--windows-dlls DIR` (the folder of 32-bit Windows DLLs whose
export lists make the import libraries; default: a Wine installation's
`i386-windows` folder), `--narrow-params` (no probe: list the places where
a parameter carries more than its type says, in `narrow-params.txt`: a
`bool`, `char` or `short` parameter read through its address as a 4-byte
value, a 4-byte one read as a narrow value, and, with `--compiler clang`,
each cast between function types in which a parameter or the result is
narrow on one side only), `--call-types LOG` with `--image IMAGE` (the
reports in the log of a run built with `HALO2_PORT_TYPE_CHECKS`, or in
several logs of one program joined by commas, the functions named from
the program: the calls reduced to those that hand over something else
than the function takes, with `--list` every place of a call, then the
bools, the places where `__assume(0)` was reached and the stack check's
report with its function named); for both see "Parameters that
carry more than their type"; `--waits` (with `--compiler clang`, needs
LLVM's `opt`: the loops that only another thread can end and that read
plain memory, in `waits.txt`; exit 1 for one that `msvc.h` does not list;
see "Waits on plain memory"). With `HALO2_PORT_TYPE_CHECKS` set in the
environment (`1`, or a list of `bool`, `call`, `float` and `stack`) the clang
command, and so `port/link.py`'s, has clang's checks of a bool's value and
of a call's type (both with `1`) and of a write past a function's
variables (`stack`). With the msvc target `--objects` makes COFF objects
and reads their C names without COFF's extra leading underscore.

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

## Current numbers (2026-12-23, 1,830 files)

With `port/platform` as merged (system services, sound, graphics, Xbox
Live, voice and networking):

| Compiler | Game source files that compile |
| --- | --- |
| GCC 13, the probe's command | 336 (341 before a merge from main gave five more files a header with Microsoft asm blocks, which GCC cannot parse) |
| GCC 13, Microsoft asm blocks removed first (`--strip-asm`) | 1,821 |
| clang 18, `i686-pc-windows-msvc`, the port's flags | 1,830: every file, all to COFF object code |
| clang 18, `i686-pc-windows-msvc-elf`, the port's flags | 1,830: every file, all to object code |
| clang 18, `i686-linux-gnu` (the host's layout) | 1,826 |

**`min` and `max` (round 277).** Since a change on main of 2026-12-15 (a
matching round's), `src/unknown_01cf50.cpp` calls `min(a, b)` in the glyph
cache's character copy (line 8934). The console's headers give every game
file the two-argument `min` and `max` macros; the host's headers have none,
so `compat/msvc.h` gives them in the same form (each argument evaluated
again in the result), from main's commit of the same day. With it every
mode is back to round 275's numbers (above); round 276 measured one file
fewer in each clang mode and in `--strip-asm`, and the whole game's image
then lacked the 134 names that file defines.

(Main's `src/view_limits.cpp`, new on 2026-12-14, is the 1,827th; it
compiles in every mode. Main's `src/unknown_3724b0.cpp`, new on
2026-12-15, is the 1,828th; it compiles in every mode but GCC's own,
where an `__asm` block stops it. Main's `src/unknown_05b080.cpp`, new on
2026-12-22, is the 1,829th, and `src/unknown_192e60.cpp`, of the same day,
the 1,830th; both compile in every mode. The failing files are the same as
before them.)

The platform layer declares the member form of the graphics call that
`src/unknown_01cf50.cpp` (the file with the game's main function) uses
since a change on main of 2026-12-12, so from then until the `min` call of
2026-12-15 (above) that file compiled in every mode, with nothing added in
a scratch tree, and `port/link.py`'s image had the game's main function.

The clang rows are with the whole game's build (`GAME_BUILD=1`, the
default). The compiler layer needs nothing but the port's ordinary flags,
with no answer for a single file (see "The two files clang used to
reject"). GCC has its own failures: the asm blocks (1,488 files fail on
them first), the explicit constructor calls, `wchar_t`, `ui64` and the
member-pointer size (see the next section), and clang's linux target the
member-pointer size (4 files).

The object survey (msvc-elf, -O1 and -O0) finds every name clang's code
calls by itself in the runtime (`_chkstk`, `_alldiv`, `_aulldiv`,
`_purecall`, Microsoft's `operator new` and `delete`), 28 runtime names
in all (with `port_assume_reached` since 2026-12-15), 46 names from the host's C library at -O1 (45 at -O0, where clang
does not turn `pow(2, x)` into `exp2`), 331 console library calls, and no
console library function called under two conventions. Its last group,
C++ names that no game object defines, has 119 names at -O0 and 156 at
-O1 (2026-12-15, 1,828 files): those that the port's own code defines (in
`port/online`, `port/library` and `port/graphics`; see "Linking") and game
inline functions that no object keeps a copy of (more at -O1, where clang
expands more calls; `port/link.py` keeps them through generated units). The COFF survey
(msvc, -O0) finds the same less what a Windows build takes from
Microsoft's library: `_chkstk`, `_alldiv`, `_aulldiv` and `_fltused` as
compiler support.

The runtime test passes all its checks in every build: 111 with GCC, 117
with clang for the linux target (the six more, of what clang takes for
impossible or for aligned, since 2026-12-15), and 122 with clang for msvc-elf
with the fastcall default (game-style objects in Microsoft's layout, linked with
the host's C library), where the test's `operator new` and `delete` are
the runtime's and five checks of the allocation table join. Three of them
in each of these builds, since round 296, call the division helpers from a
stack 4 bytes past a 16-byte boundary (an ELF host's; "The 64-bit helpers"). Ten of the
checks are the sort's (see "The sort"); among the others, that the game's
test of a `FILE *` before it closes it is an unsigned comparison. In its
second mode (msvc-elf) the runtime refuses the object in a pool with its
message and the program stops. A second build of the test has clang's
three checks ("The type checks"): the runtime must report each place it
reaches and stop at the write past a variable. All 20,000 random float prints agree with
the model and all 20,000 random integer prints with the host's `snprintf`
in each build. Built as a Windows program and run under Wine with
`msvcrt.dll`, it passes all 119 checks, the second mode ends with the
message and status 3, and both print checks pass (20,000 of 20,000 each),
with either C library DLL (with `ucrtbase.dll` since 2026-12-13, over the
start-up's part for that DLL, which gives the five calls it lacks;
"Linking").

The system services' own test (`runtime/test.py`) passes every check of
the 76 calls the runtime exports. Built as a Windows program
(`runtime/test.py --windows --wine`), the runtime gives the game its own
version of each of the 46 console library calls whose name a Windows
system library also exports (41 in `kernel32.dll`, 5 in `ws2_32.dll`, the
last from the online lane's offline file): the link map shows each defined
by the port's own object and none imported,
and the test's 102 checks of them pass under Wine (see "On Windows: the
runtime's own names" in [runtime/README.md](runtime/README.md)). Thirteen
test programs run as Windows programs: eleven of the runtime's Linux tests
(all but the three that feed the Linux event-device backend), the test of
the Windows gamepad backend (eleven runs: against a stand-in for the
system's gamepad library, switched off, with no library, under a script,
with the system's own library, two that end the program by a crash
and by the start-up's time limit with a gamepad's motors running,
since 2026-12-16 two that end it by a console event with the motors
running, Ctrl+C typed twice and the console's closing, where the
start-up's console handler must stop the motors itself, and, since
round 287, two that end it by a stack overflow, of the main thread and
of a game thread, where the crash filter's own thread must stop them
and each thread first checks the room the start-up keeps at its stack's
bottom: `runtime/README.md`, "A stack overflow") and
the host layer's test. With the start-up's own four programs (its
"overflow" run since round 287), 17 Windows programs make 707 checks in
120 runs on 2026-12-16, every one passing with each DLL (705 before
round 290's check of `port_host_fault_stack` in the fix-up's two runs;
686 in 114
before the stack overflow runs; 672 in 112 before the two console-event
runs). Until round 287 a stack overflow under Wine ended a program with
no report at all (Wine's own guard page left the crash filter no room).
On Linux the same held until round 290: the kernel cannot put a signal's
frame on a stack that is used up, so it ended the process by SIGSEGV
with no handler run; now the main thread, each thread the runtime
starts and each host thread that calls `port_host_fault_stack` have an
alternate signal stack, and the runtime's fault handler writes the
overflow's line there before the fault goes on (`runtime/README.md`, "A
stack overflow on Linux"). With lane 7's round 333 on main too (port pull
request #2186), the run image's own report then goes on whole: a Linux
run of the whole game with its main thread's stack limited to 32 KB
ended with status 99, the runtime's line first, then the report's signal
and register lines and its 64 stack words (2026-12-17, round 292).
Round 293 (2026-12-18): the Windows start-up writes every thread's
place after a crash line, as at its time limit (lane 7's round 334
request), defines what a thread-local variable needs in a Windows image
(lane 2's round 248 graphics files use two: the whole game's Windows
link named `__tls_index` and `__tls_array` as missing until then), and
writes the threads' places whenever a request file appears
(`HALO2_PORT_WINDOWS_PLACES_FILE`); the 17 Windows programs now make 719
checks in 144 runs, every one passing with each DLL (714 in 120 at the
round's start), 120 of the runs the start-up's own
(`runtime/README.md`, "The threads at a crash", "Thread-local
variables", "The threads on request").
Round 294 (2026-12-19): the scripted gamepad's level count. Lane 3's
round 400 and lane 13's rounds 251 and 252 said it still missed most
level starts; their trees did not have round 292's rule yet. Two runs of
the whole game with lane 3's own script (2,150 s each, one built from
round 292's files and one from round 294's) counted the same five
levels, none missed: the menus, the first two campaign levels, the next
level at its opening and, 214.8 s later, the same level's play, where
the game restores the state saved at the level's start and the tick
count goes back to 1. Round 292's rule counts that restore only because
the save was made at tick 1; since round 294 a level also begins when
the tick count goes back into a level's first 30 ticks, whatever the
look's timing, and a count that goes back further (a later save
restored) is written to the log as not a new level
(`runtime/README.md`, "A level begun again from its start"). The
script's test has 89 checks (83 before), so the 17 Windows programs now
make 725 checks in 144 runs, every one passing with each DLL. One of
those runs had failed once in the round, by a cause of round 293's: the
start-up test's second thread (the thread-local checks) ended as `main`
exited, and under Wine such a process can lose its exit status (21 of
2,520 runs of that mode on a busy host); the thread now waits for the
program's end (0 of 2,400).
Round 295 (2026-12-19): the Windows host layer answers how many
processors are at work and how much processor time any thread has used
(lane 2's round 251 request, for its draws' threads; until then its
followed draws had no clock on Windows), a thread made detached while it
runs keeps its handle until it ends, the Windows start-up writes one line
per thread as it starts and ends when `HALO2_PORT_WINDOWS_NEW_THREADS`
is `1` (lane 6's round 341 request), and a followed script's `drop` line
drops the steps of the lines before it that wait (lane 3's round 401
request). The host layer's test has 97 checks (84 before), the
script's 96 (89) and the start-up's 31 modes (30), so the 17 Windows
programs make 745 checks in 148 runs, every one passing with each DLL
(`runtime/README.md`, "The processors, and a thread's processor time",
"The threads as they start", "Dropping the steps that still wait").
Round 296 (2026-12-20): the compiler layer's four 64-bit division helpers
read their arguments one at a time (lanes 7 and 4's request: `_aulldiv`
was the last place the SSE fix-up made moves for the port's own code; "The
64-bit helpers"), the fix-up's count line says "at 1 place" for one (lane
7's), the saved-game search hands the saves out by their folders' names,
so one drive lists its profiles in the same order on every host (lane 14's
question; `runtime/README.md`, "Saved games"), and the host layer test's
sleeping thread waits until its clock has been read (the Start of the
round failed that check at a load of 83). The compiler layer's runtime
test has 111, 117 and 122 checks (108, 114 and 119); the console test two
more and the fix-up's test three more in each of its two Windows runs, so
the 17 Windows programs make 753 checks in 148 runs, every one passing
with each DLL.
Round 297 (2026-12-21): the runtime gives the port's host code memory
that instructions written at run time can run in, on Linux and on Windows
alike (`port_host_code_memory` and its free, `runtime/host_memory.h`;
lane 4's round 368 request: the graphics folder's written code for a
draw's colour steps and a vertex program's steps asked Linux for such
memory itself, so only the Linux image ran it). The memory test writes
its own functions into a block and runs them, on one thread while another
writes more (14 checks on Linux, 13 as a Windows program), so the runtime
has 16 plain C calls for host code on Linux, each passing its tests, and
the 17 Windows programs make 766 checks in 148 runs, every one passing
with each DLL (`runtime/README.md`, "Memory for instructions written at
run time").
Round 298 (2026-12-21): a file's last write time is the host's own to
100 ns in the Windows build as in the Linux one (`stat` and `fstat` in
`runtime/host_windows.c`; lane 7's round 340 request: the Windows build
gave whole seconds, so one file had two times and the game copied its
fonts again each time a kept folder went from one build to the other),
and a crash inside instructions written at run time names their block
(`port_host_code_memory_name`; `runtime/README.md`, "Memory for
instructions written at run time"). The files test has three checks more
and the host layer's two, both on files whose times test.py sets; the
memory test five, and a second Windows run that crashes in written code.
So the runtime has 17 plain C calls for host code on Linux, each passing
its tests, and the 17 Windows programs make 778 checks in 149 runs, every
one passing with each DLL.
Round 299 (2026-12-22): the runtime's Windows calls read against what
Windows documents, and what Wine lets pass put right: folders named with
letters of any alphabet, paths past 260 characters, names Windows keeps
for devices, files deleted or replaced while open, files another program
holds for a moment, read-only files, waits that end early, the 1 ms timer
under a hidden window, and a line that says so where the system has no
memory for the game above 2 GB (`runtime/README.md`, "What a Windows PC
does and Wine does not show"). Every image has a manifest now (UTF-8, long
paths, its caller's rights). The host layer's test runs a second time over
stand-ins as strict as Windows's documents, so the 18 Windows programs
make 1,021 checks in 156 runs, every one passing with each DLL. What is
left for a real PC is under "What only a Windows PC can show", below.
Round 300 (2026-12-22): lane 8's round 349 (a file or thread stays open
until the calls on it end) and round 299's Windows calls tested together,
and the new calls tried with several threads on one name, with calls that
fail half way and with full tables. Put right: a file takes the name of
one that is open on every file system; a file deleted and still open
somewhere counts as gone; an open that finds no room leaves the disk as it
was, in both builds; two threads cannot both delete one file, nor make one
save twice; no half of a save stays; a sleep never ends early
(`runtime/README.md`, "What a Windows PC does and Wine does not show",
"Handles" and "Saved games"). With lane 8's second reading (its round
350) the 19 Windows programs make 1,189 checks in 157 runs, every one
passing with each DLL.
Round 301 (2026-12-22): the same reading for the rest of the port's
Windows code: the sound output, the sockets, the headset, the window and
the window library (the physics library's start needed nothing). Put
right: a sound device that goes, hangs or is not there yet is looked for
again; a socket's notices no longer end a send; two copies cannot share
one port; the player's own network is chosen among several; the window
follows displays of different scales and one that is unplugged, and
takes keys, mice and wheels as real ones send them; the end of the
session ends the game in order. Each is in its folder's README, with
stand-ins that do what a PC does beside the test. The runtime itself is
as round 300 left it.
Round 302 (2026-12-22): on Windows the game goes on while its window is
held by its title bar or a border, or has its system menu open. Until then
it stood still that long, sound and network too, and a hold of half a
minute broke a system link game apart. The window has a thread of its own
there (`HALO2_PORT_WINDOW_THREAD=0` turns it off; `window/README.md`, "Held
by its title bar"), and no key or button stays held after a hold, with
either way. The Linux window needed no change. The two Linux sound outputs
look again for a card or a sound server that goes while the game runs, as
the Windows one has since round 301, in place of silence to the end
(`sound/README.md`). The runtime is as round 300 left it.
Round 303 (2026-12-22): on Windows a flood of a socket's notices (anyone
on the network can send what causes them) no longer holds up a game's read
or ends its send, and a socket whose way the host code has no place to keep
is refused, so no read waits that must not (`online/README.md`; the
socket's own test under Wine makes 61 checks, 51 before). `probe.py` reads
the names of the game's objects 200 at a time (0.13 s for the Windows
link's 457, 9.2 s before; the same names). The runtime is as round 300
left it.
Round 304 (2026-12-22): lane 8's second readings of the runtime and of the
sound device (its rounds 350 and 351), taken in with this lane's own work
on the same files. A sound host that goes is looked for in one way, the
sound queue's, whatever the output. Two copies of the game on one drives
folder no longer make one save twice (`runtime/README.md`, "Saved games").
A sound host that takes longer to open than the five seconds the game
waits is heard once it has opened, in place of silence to the end, and the
waits for a host leave out the time the machine slept (`sound/README.md`,
"A host that fails or does not answer"). The 19 Windows programs make
1,199 checks in 157 runs, every one passing with each DLL.
Round 305 (2026-12-22): a program a player starts first on a Windows PC,
`check-pc.exe`, looks at what the port needs there and leaves one short
text file to send; `runtime/pc_check.py` makes it, and "What only a Windows
PC can show" has what it looks at and what is left for a person. On Linux
a start with no sound card and no sound server waits for one, as the
Windows output does (`sound/README.md`, "A host that fails or does not
answer"). The window's check that the mouse is let go at the close tells
Wine's own cut of the pointer's room from a pointer still held
(`window/README.md`, "The pointer's room under Wine").
The Windows image with `msvcrt.dll` links again: the pixel stage's first
`powf` of a constant 2 had become a call of `exp2`, which that library
lacks. The 19 Windows programs make 1,201 checks in 157 runs, every one
passing with each DLL.
Round 306 (2026-12-22): lane 1's mends of the window (its round 273) and
this lane's thread for the Windows window (round 302) in one tree
(`window/README.md`). The way from unpacking the folder to the first menu,
read as a first-time player would: the game's program, started by itself,
says that `play.cmd` starts it, and to unpack a ZIP file first
(`runtime/README.md`, "Started by itself"), and `check-pc.exe` finds six
more things that stop a player and says how to go on. The Windows programs
make 1,201 checks in 193 runs.
Round 307 (2026-12-22): `check-pc.exe` starts the game's own program three
times for its look at the folder of the game's files (lane 7's round 349),
reads what the last game wrote, and looks at Ctrl+C, a hidden window, the
protected folders, the microphone's switches, the firewall's rule, tunnels,
keyboards and gamepads' motors, so the list for a person is two items
shorter and names five more that a PC may not need ("What only a Windows
PC can show"). `port/window/test.py --wine` drops folders with every sign
the command interpreter reads in their names onto `play.cmd`. The Windows
programs make 1,203 checks in 193 runs, two more for long names on another
PC's share. In the branch of pull request 30 beside it: lane 1's round 273
(fourteen faults of the window), lane 2's 258 (the software drawing's
steady scene in 19% less processor time), lane 3's 408 (the campaign's
third level finished and the fourth walked by script), lane 4's 372
(textures and visibility reads on Vulkan), lane 6's 348 (the Windows image
finishes the third level too) and lane 7's 349 (the look at the data folder
before the game).
Round 308 (2026-12-22): what the start does when something goes wrong in the
middle, tried on Linux and under Wine: a disk that fills while the maps are
copied, a folder that may not be written to, the player's files gone while
the game runs, two copies on one folder, the clock set back. No broken file
stays, but the game's own words name the wrong cause, so the runtime now says
the true one, and a second copy on the same drives ends with status 2
(`runtime/README.md`, "When a drive fails"). Waits with a limit no longer
grow when the clock is set back. What `link.py` ends with has a table
("Linking"). The Windows programs, 20 now, make 1,255 checks in 199 runs,
every one passing with each DLL.
Round 310 (2026-12-22): lane 1's review of the runtime for a player on an
unknown PC (its round 276), each fault mended with a check that fails
without the mend. A save under way when the window closes is finished
first; a library or a function that never comes back no longer keeps a game
without a window running; the log's last line has a crash's reason in words,
`play.cmd` shows it and keeps the log of the game before; the game speaks
Windows's own language; words selected in the text window no longer stop the
game; the runtime imports no call that Windows Vista or 7 lacks
(`runtime/README.md`, "The program's end"). On Linux the memory the game asks
for lies below 0x80000000, as the console's does (lane 7's remedy), so it
loads animations ahead of their use for the first time ("Memory the game asks
for without an address"). Microsoft's documents were read for each call of
round 309's new start, and three weak spots they showed are mended ("The
fixed places"). The Windows programs, 22 now,
make 1,528 checks in 284 runs, every one passing with each C library.
Round 311 (2026-12-22): the same review for an ordinary Linux PC, on made-up
ones. A game started from a file manager had nowhere to say anything: its
lines now have a log, and what the player must know comes in a message
window, a crash among it, named in words with the library it was in. Closed
standard streams no longer put the port's lines into the game's files, and a
reader of the lines that ends first no longer ends the game. `check-pc.sh`
says what a Linux PC lacks and the command that installs it, `play.sh` is
the game's start file there (`runtime/README.md`, "On a Linux desktop"). A
script for the scripted gamepad can time its lines from the moment they are
read (`now`), and X and Y are where their letters are on PlayStation and
Nintendo pads. The new family makes 79 checks on Linux; the Windows programs
make 1,538 in 284 runs, every one passing with each C library.
Round 312 (2026-12-22): a test that was run with a player's own folder set
wrote three small files there, so no test takes the user's folders from the
environment any more, and each looks before its first line at whether every
drive it would write to is its own ("Building and testing" in
`runtime/README.md`). The game's log has a limit to its length on both
systems (`HALO2_PORT_LOG_MB`), `check-pc.sh` looks for the music's decoder
too and names its package on each release lane 1 looked up, and the window
has lane 1's six mends of round 278 (`window/README.md`, "A player's first
hour"). The
Windows programs, 23 now, make 1,609 checks in 289 runs, every one
passing with each C library.
Round 313 (2026-12-22): a quick tap is not lost in a slow frame any more,
whether on a gamepad, the keyboard or the mouse: it is kept until the game has
read it once ("A quick tap between two reads" in `runtime/README.md`, with
lane 1's three patches of rounds 279 and 280). The keyboard can play beside the
first gamepad (`HALO2_PORT_WINDOW_PLAYER=first`, lane 8's round 353). On Linux
a double click on the program itself starts `play.sh`, and the program starts
where the C library is 2.34 or newer, so on Ubuntu 22.04 and Debian 12 too
("Older Linux systems"); it asked for 2.38. The Windows programs, still 23,
make 1,639 checks in 290 runs, every one passing with each C library.
Round 314 (2026-12-23): two taps of one button between two reads of the game's
are two presses now, on gamepad, keyboard and mouse, with a read between them
that has the button up; a held button is down at every read as before ("A quick
tap between two reads" in the runtime's README has the rule and how the console
would have answered). On Windows a crash's line waits for a cut of the log that
is under way, two seconds at most. And a first start on Windows was gone through
from the unpacked folder to the first level's opening scene, under Wine: a game
whose window cannot open says why and ends (it ran on unseen), a line the player
must see comes in a message window there too, and `check-pc.exe` counts a missing
executable of the game among what did not pass, since every level stops
without it. The Windows programs, still 23, make 1,676 checks in 293 runs, every one
passing with each C library.
Round 315 (2026-12-23): what a player meets going out of a running game and in
again ("Going out and in again" in the runtime's README). A profile whose
making was cut off by force no longer keeps its name for good; `play.sh` says
when the copy of the game is not where it was, and mends its entry in the
desktop's menu after the folder was moved; a double click on the program works
with one of the port's settings in the session too; the mouse moved alone no
longer takes the place of a gamepad that was pulled out. The start-up's rare
signal 11 at an exit within an exit is gone (14 of 3,200 runs before, 0 of
2,600 now). `runtime/windows/run_program.py` starts a Windows program for a set
time and sees to it that it has ended. The Windows programs, still 23, make
1,690 checks in 303 runs, every one passing with each C library.
Earlier counts, of the thirteen alone: under Wine their 595 checks
passed (582 before the
host layer's `asinf`, `log10f`, `fputc` and `stdout`, round 276; 580 before the
game's shape of the fix-up was read through both kinds of type,
2026-12-15; 522 before the
fix-up of aligned SSE moves and its test, 2026-12-15, which also runs a
second time to end in the start-up's crash report; 518 before the four
of the memory call for host code, 2026-12-14), against
`msvcrt.dll` and against `ucrtbase.dll` (`--windows-library ucrtbase`),
and the Windows start-up's own test, four more programs in 68 runs, runs
as it must ("Linking"; 28 of the runs are round 267's: one thread ending
the program, and Ctrl+C typed at the program's console, a second Ctrl+C,
Ctrl+Break and the console's closing; 8 are round 268's: the trace of the
start-up's calls, under Wine's trace of calls into its DLLs, and the
status as the system's command shell reads it), and so
every check of each of the 76 calls the
runtime exports, with the console's settings and saved games, input and
the scripted gamepad among them, and of the plain C calls the runtime
gives the port's other host code (all but the Linux event-device
backend's), the graphics memory's twin views, the call that hears of
memory with a new user and, since round 297, the memory that written
instructions run in among them (`runtime/host_memory.h`), and the
fix-up of aligned SSE moves (`runtime/host_faults.h`). On Linux
the event-device backend sends the game's rumble to a device that takes
it since 2026-12-14, tested against a stand-in device, the game's own
input layer's request included (`runtime/README.md`, "Gamepads"), and
reads pads whose driver does not follow the kernel's layout through a
line in SDL's game controller mapping format, so a pad's line from the
library's community database works as it is (`HALO2_PORT_GAMEPAD_MAP`,
`HALO2_PORT_GAMEPAD_MAP_FILE`, and the library's own variables, its
device lists included; `runtime/README.md`, "Maps for pads with another
layout"; 42 checks against stand-in devices, 2026-12-14).

The whole game's Windows link (see "Linking"; lane 12's round 271 End,
2026-12-15), with the port's code that builds for Windows (54 files, 53
before the runtime's fix-up of aligned SSE moves; 33
of them the other folders' host files over the runtime's host layer, the
whole graphics device among them since lane 4's Windows forms of its last
two files landed) and `port/link.py`'s keep units, leaves **no name
unresolved** with either C library DLL (31 before, every one a name of
those two graphics files; 152 before 2026-12-13); the 46 namesakes come
from the port's objects, none imported. Under Wine the whole game runs on
the headless device for the run's 60 s on main's own files, writing its
drives as on Linux, and its frame 1,000 (with no game data on `d:`, the
game's own message about the disc, in its font) is byte for byte the
frame the scratch copies of round 268 gave, and so the Linux build's,
with either C library DLL (SHA-1 a35f3271e97c...). With Ctrl+C typed at
the run's console 10 s after `main` began (`--windows-interrupt 10`), the
start-up's handler ends the game through `exit` at once, with either
DLL. Lane 7's `port/link.py --windows` gives the same on this tree (both
images, nothing missing, a 30 s run still going at its end). In about 1
run in 20 of 2026-12-13 the game crashed early at one place, the loading
overlay (`function_13d80`) writing into the back buffer through the
write-combined view: the second view could not be mapped. Wine's trace
shows why: Wine's own host side (its Linux libraries and mappings) shares
the program's 32-bit space, and with the host's address randomisation
on, a mapping of it sat in 0xf3140000-0xf4000000 at that moment (gone two
seconds later). With randomisation off, 0 runs of 40 failed (16 of 312
with it on); so the probe starts Wine for the whole game's run with it
off. Since round 309 the program answers this itself: it holds the port's
three fixed places before anything else runs, starts again where one is
taken, and ends with status 2 and the name of what sits there when no start
helps (`runtime/README.md`, "The fixed places", with what is known of a
real Windows and what is not).

`port/link.py`, with this compiler layer, builds 1,827 game objects, its
host link leaves no name undefined, and its run is still going at the
time limit. The graphics device (lane 4's, [graphics/README.md](graphics/README.md))
weighs colours and texture coordinates through 1/w, runs the stencil
test, cube maps and the dot-product modes, draws into the game's own
render targets, and shares a large draw between threads
(`HALO2_PORT_RASTER_THREADS`). The software stage's own switches (lane
2's) are `HALO2_PORT_PIXEL_PLAN` (unset or `1` compiles each draw's pixel
program once; `0` runs the interpreter alone; `check` runs both and
compares them bit for bit), `HALO2_PORT_PIXEL_SPAN=0` (one pixel at a
time through the compiled program instead of four), and
`HALO2_PORT_RASTER_CENSUS=FILE` (the draws counted by shape, with their
pixels and time), and a draw is shared between threads only when its
triangles' box is large (`HALO2_PORT_RASTER_SHARED`, in pixels; 16,384
unless set), in up to four bands a thread that the threads take in turn
(`HALO2_PORT_RASTER_BANDS`, at most 64); the "Switches" table below
lists them with every other. port/speed measures a run's frames and
processor time; with `HALO2_PORT_XBE` set it reaches the campaign's
first level ([speed/README.md](speed/README.md)). `port/speed/run.py
--analyse NAME --lines` gives a kept run's samples by source line (lane
2's round 241), and `port/speed/run.py --analyse NAME --lines --thread
main` the main thread's alone, by owner (the game's code, each port
lane's files, the host's libraries), by function and by line (round
242). `port/speed/run.py --compare A B --span START-END`
puts kept runs side by side over one part of them: the frames, the
frames a second and the work a frame (the main thread's busy time and
every other thread's processor time, the measure that does not move
with the host's load), summed over the graphics device's two-second
windows inside that part (round 243).
`HALO2_PORT_PIXEL_CODE` (round 243) runs the
software pixel stage's combiners as machine code written once a draw:
`0` turns it off, `check` runs every span both ways and compares them
bit for bit. `HALO2_PORT_PIXEL_SPAN_LODS` (round 244) works out a
span's levels of detail four pixels at once
(`0`: a pixel at a time). `HALO2_PORT_RASTER_QUEUE`
(lane 2's draw queue, round 242) has the software
path's draws drawn behind the device's thread while the game goes on;
it is off unless asked. The graphics device's
Vulkan backend
(`HALO2_PORT_GRAPHICS=vulkan`) draws every pixel-stage draw itself: the
textures as host images with their samplers, the constants in a uniform
buffer slot per draw, the blend and the depth and stencil tests as
pipeline state, and render targets read from their own images. With the
game's data on `d:` and a scripted gamepad (`HALO2_PORT_GAMEPAD_SCRIPT`,
see [runtime/README.md](runtime/README.md)), a run presses its way from
the title screen through the menus into the first level's loading. Its
first physics step needs two things more: `port/link.py --stand-in
g_484b38` (stop 8: `function_31c100` writes through `g_484b38`, which
the game source never sets; `link/README.md`, "Where the run stops", and
`online/README.md` list it) and the physics library's start-up values
(stop 9), which port/library's loader reads from the player's own
executable (`HALO2_PORT_XBE`, or the one at the root of the game's drive;
[library/README.md](library/README.md), "Physics start-up"). With both,
the level plays, on the software device and on the Vulkan backend: lane
2's round 240 measured its steady scene on each with port/speed. A
script's steps can wait for a level's start and count its ticks (`level3
mark`, then `+525t`; [runtime/README.md](runtime/README.md), "A scripted
gamepad"); the script counts the main menu as its first level, so the
campaign's first level is its `level2` and the second its `level3`, and
a level with an opening scene counts twice (the level after those two is
`level4` at its opening and `level5` at its play, round 294). In a
run through port/play (round 284: the player's executable read in place,
`--stand-in g_484b38`, Vulkan, a load near 180) the campaign's first
level began at 238 s, the second at 448 s after the first's 5,732 ticks,
and that level's tick 526 (a step asked for 525) came at 590 s. The
screens are from the graphics device's frame file
(`HALO2_PORT_FRAME_FILE`); `link/README.md` has the link's own numbers.

## Switches

Every environment variable the port's code reads, by folder; each
folder's README says more. None changes the game's source: they choose
the host's way of doing a thing, turn on a measurement or a check, or
name a file or a folder. Unset is the default. Every switch here is on
main (2026-12-16: the port pull requests #2163 and #2166 brought the
ones lanes had on their branches, and #2174 lane 2's rounds 242 to 245,
lane 4's 357 to 359, lane 11's 259 and this lane's 283 to 287; 2026-12-17:
#2186 lane 4's rounds 360 and 361 and this lane's 290; 2026-12-18: #2201
lane 2's rounds 246 to 248 and lane 4's 362 and 363, and #2204 lane 2's
round 250, lane 4's 364 and this lane's 293; 2026-12-20: #2216 lane 2's
rounds 251 and 252, lane 4's 365 and 366 and this lane's 294 and 295;
2026-12-21: #2225 lane 2's rounds 253 and 254, lane 4's 367 and 368 and
this lane's 296, and #2237 lane 2's round 255 and lane 4's 369;
2026-12-22: #2247 lane 2's rounds 256 and 257 and lane 4's 370 and 371), but
for the rows that name lane 4's round 372, lane 7's 349 or this lane's
rounds 302, 305 and 307, whose port pull requests were not merged when they were
written; the test programs' own (`HALO2_PORT_TEST_*`) are left out. The list is checked
against the code: every `HALO2_PORT_` name a C or Python file under
`port/` reads has a row (the window's by its one row, the tests' drive
letters by the drives' row). One switch is retired:
`HALO2_PORT_VULKAN_NO_BORDER` (lane 4, round 339) went with the custom
border colour extension in round 342 (`graphics/README.md`), and no code
reads it.

| Switch | Folder | What it does |
| --- | --- | --- |
| `HALO2_PORT_TYPE_CHECKS` | `probe.py`, `link.py` (build) | `1` (`bool` and `call`), or a list of `bool`, `call`, `float`, `stack`: build the game with clang's checks of what the two compilers do differently ("The type checks") |
| `HALO2_PORT_ASSUME_STOP` | `compat/` | `1`: stop at the first `__assume(0)` the game reaches (default: report each place once and go on) |
| `HALO2_PORT_SSE_FIXUP` | `runtime/` | `0`: no fix-up of aligned SSE moves at unaligned addresses (default on) |
| `HALO2_PORT_FAULT_STACK` | `runtime/` (Linux; round 290) | `0`: no alternate signal stack for a thread (default: the main thread, the game's threads, the gamepad threads and each host thread that asks have one, so a stack overflow there is reported before the fault goes on) |
| `HALO2_PORT_ROOT` | `runtime/` | the folder that holds the console's drives (default the user's data folder) |
| `HALO2_PORT_LOG` | `runtime/` (round 311; Windows since round 314) | `0`: no `log.txt` for a game started on Linux where nobody reads its lines, and no message windows on either system (default on) |
| `HALO2_PORT_WINDOW_NEEDED` | `runtime/` (round 314) | `1`: a game whose window cannot be opened says why and ends with status 4; `0`: it goes on without one (default `1` where nobody reads its lines, else `0`; `play.sh` sets `1`) |
| `HALO2_PORT_LOG_MB` | `runtime/` (round 312) | how long the game's log may get, 1 to 2000 MB (default 8; `0`: no limit). Past it the lines in the middle are left out and one line says how many KB (`runtime/README.md`, "The log's length") |
| `HALO2_PORT_DRIVE_D` (and any `HALO2_PORT_DRIVE_X`) | `runtime/`, `library/` | the host folder a drive letter maps to: `d:` is the game's data, read only |
| `HALO2_PORT_XBE` | `library/` | the executable the physics library's start-up values are read from (default `default.xbe` in `d:`) |
| `HALO2_PORT_DATA_CHECK` | `link/` (lane 7, round 349), `runtime/` (round 308) | set to anything: the program looks at the folder of the game's files (`d:`), writes a line for each thing wrong with it and ends before the game begins, with status 1 when there was one; `play.cmd` and `check-pc.exe` use it. Before that it looks at the folders the game writes in and says what is wrong with them, which leaves the status alone |
| `HALO2_PORT_LANGUAGE`, `HALO2_PORT_VIDEO_STANDARD`, `HALO2_PORT_VIDEO_FLAGS`, `HALO2_PORT_GAME_REGION`, `HALO2_PORT_LAUNCH_DATA`, `HALO2_PORT_AUTO_LOGON` | `runtime/` | the console's settings the game reads (`runtime/README.md`, "Settings") |
| `HALO2_PORT_GAMEPADS` | `runtime/` | `0`: no host gamepads searched for (Linux event devices, the Windows gamepad library) |
| `HALO2_PORT_INPUT_DIR` | `runtime/` | the folder searched for event devices on Linux (default the system's) |
| `HALO2_PORT_GAMEPAD_MAP`, `HALO2_PORT_GAMEPAD_MAP_FILE` | `runtime/` | mapping lines for pads of another layout, in SDL's game controller format |
| `HALO2_PORT_GAMEPAD_SWAP_XY` | `runtime/` | `1`: X and Y swapped, `0`: never; unset: swapped for PlayStation and Nintendo pads, whose Linux drivers name the face buttons by position |
| `HALO2_PORT_GAMEPAD_LIBRARY` | `runtime/` | on Windows, another library with the system gamepad library's calls |
| `HALO2_PORT_GAMEPAD_SCRIPT` | `runtime/` | a file of timed presses for a gamepad in the first port, and with `pad N` in the other three: times in seconds, in the game's reads or its ticks, from the start, the line before or the moment the line is read (`now`), or at a level's start; exact taps |
| `HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW` | `runtime/` | `1`: lines added to that file while the game runs become steps (since round 295 a `drop` line drops the steps of the lines before it not made yet, so a program beside the run can take the pad over) |
| `HALO2_PORT_WINDOWS_SECONDS` | `runtime/` (Windows start-up) | a time limit: the program ends itself with status 5 |
| `HALO2_PORT_WINDOWS_STACK_WORDS` | `runtime/` (Windows start-up; round 284) | the stack words each thread's line gives at that time limit and, since round 293, at a crash, from its stack pointer up (default 256, at most 4,096; `0`: the pointers alone) |
| `HALO2_PORT_WINDOWS_PLACES_FILE` | `runtime/` (Windows start-up; round 293) | a file's path: whenever that file is there, the start-up writes every thread's place on the standard error (the time limit's lines, under `the threads at request N`) and removes the file, so a run's samples can ask where its threads are (`runtime/README.md`, "The threads on request") |
| `HALO2_PORT_WINDOWS_NEW_THREADS` | `runtime/` (Windows start-up; round 295) | `1`: a line on the standard error for each thread of the program as it begins (its id, the main thread marked, and its stack's range) and as it ends, so a host's record of a fault tells the program's threads from a host library's (`runtime/README.md`, "The threads as they start") |
| `HALO2_PORT_START_AGAIN` | `runtime/` (round 312) | not for a player to set: a start of the program that finds one of its fixed places of memory taken leaves it for the next start it makes by itself (how many starts there were, and what sat in the way), which takes it out of its environment (`runtime/README.md`) |
| `HALO2_PORT_GRAPHICS` | `graphics/` | `vulkan`: draw with the host's graphics card (default the software device) |
| `HALO2_PORT_GRAPHICS_CHECK` | `graphics/` | the Vulkan backend and the software device side by side, every frame compared |
| `HALO2_PORT_GRAPHICS_TIMES` | `graphics/` | a file with a row of the backend's times per presented frame |
| `HALO2_PORT_RASTER_THREADS` | `graphics/` | how many threads share a large draw in the software stage (1: none); for the queued draws up to 32, all at work (lane 2, round 251) |
| `HALO2_PORT_RASTER_HALF` | `graphics/` (lane 2, rounds 261 to 263) | unset: every pixel; `1`: a draw with a depth test on a large target works out every second row and writes it to two (29% less work a frame in map C's steady scene); `2`: every second column of those too (40% less). Menus' panels, text and the display over the scene stay whole. For a host with few processors: `1` for four to six, `2` for four slow or busy ones |
| `HALO2_PORT_RASTER_COUNTS` | `graphics/` (lane 2, round 263) | two of the notes' counts of triangles: unset, with a frame file; `1`: always; `0`: never |
| `HALO2_PORT_RASTER_LATE` | `graphics/` (lane 2, round 263) | `0`: a triangle is set up before its first pixel is known to be seen (for a comparison) |
| `HALO2_PORT_PIXEL_EVEN` | `graphics/` (lane 2, round 262) | `0`: the passes that step a texel a pixel are read the general way, for a comparison (no pixel changes) |
| `HALO2_PORT_PIXEL_ALIKE` | `graphics/` (lane 2, round 262) | `0`: a texture of one colour is read like any other, for a comparison (no pixel changes) |
| `HALO2_PORT_PIXEL_PLAN` | `graphics/` (lane 2) | unset or `1`: each draw's pixel program compiled once; `0`: the interpreter alone; `check`: both, compared bit for bit |
| `HALO2_PORT_PIXEL_SPAN` | `graphics/` (lane 2) | unset or `1`: the compiled program shades four pixels of a row at once; `0`: one at a time |
| `HALO2_PORT_PIXEL_CODE` | `graphics/` (lane 2, round 243) | unset or `1`: a draw's combiners run as machine code, written once for the draw; `0`: never (the C combiners for every span); `check`: each span run both ways from the same registers and compared bit for bit, with a count every 500 draws |
| `HALO2_PORT_PIXEL_SPAN_LODS` | `graphics/` (lane 2, round 244) | unset or `1`: a span's levels of detail worked out four pixels at once where a triangle needs them at each pixel, its textures read once the span's last pixel has come (a span with a value that is not a number is done again a pixel at a time); `0`: each pixel's level as it comes, a pixel at a time |
| `HALO2_PORT_RASTER_CENSUS` | `graphics/` (lane 2) | a file the software stage rewrites every two seconds: its draws counted by shape, with their pixels and time (a measurement only) |
| `HALO2_PORT_RASTER_SHARED` | `graphics/` (lane 2) | the pixels of a draw's triangles' box below which the drawing thread draws it alone (default 16,384; a measurement switch, no pixel changes) |
| `HALO2_PORT_RASTER_BANDS` | `graphics/` (lane 2) | the bands a shared draw may have, taken by the threads in turn (default four a thread, at most 64; no pixel changes) |
| `HALO2_PORT_RASTER_QUEUE` | `graphics/` (lane 2, rounds 242 and 247) | unset or `1`: the software path's draws queued behind the device's thread, drawn in order while the game's main thread goes on, until the device's next wait (no pixel changes); `notes`: the same with a line of counts every 4,096 waits; `check`: the same with each queued draw's texture bytes compared when it is drawn; `0`: every draw drawn at once. On unless `0` since round 247 (off unless set before) |
| `HALO2_PORT_RASTER_PIPE` | `graphics/` (lane 2, round 248) | unset or `1`: the queued draws go to the bands, each band drawing its part of every draw in the draws' order, so several draws are drawn at once (a draw waits for an earlier one it reads from, or writes laid out another way; no pixel changes); `0`: round 247's one queue thread, a draw at a time; `check`: as `1`, with each draw's texture stages' bytes hashed when the bands get it and again when it is done, and the waits counted by what the draw met (with the queue's notes). With fewer than two drawing threads the queue's thread draws each draw itself |
| `HALO2_PORT_RASTER_PIPE_TAKE` | `graphics/` (lane 2, round 248) | a measurement: the draws a thread draws from a band before it lets the band go and looks at the next (default, unset or `0`: every draw waiting there) |
| `HALO2_PORT_RASTER_PIPE_SPIN` | `graphics/` (lane 2, round 248) | a measurement: how many times a thread with nothing to draw looks again before it sleeps (default 4,000; `0`: none) |
| `HALO2_PORT_RASTER_FOLLOW` | `graphics/` (lane 2, round 251) | unset or `1`: as many drawing threads are started as the host has processors (32 at most), 16 always at work and the others only while the threads at work get a processor nearly whenever they are ready to run; `0`: round 250's threads (16 at most, all at work); `shake`: a test, the count changed at every hand-over; no pixel changes. A build whose host headers have no clock for a thread's processor time has `0`'s threads; a Windows build has that clock since lane 12's round 295 |
| `HALO2_PORT_RASTER_FLIGHT` | `graphics/` (lane 2, round 251) | a measurement: the queued draws in flight at once, 8 to 128 (default 64; no pixel changes) |
| `HALO2_PORT_RASTER_CULL` | `graphics/` (lane 2, round 252) | unset or `1`: a triangle the cull would drop, which no cut before the cull can touch, is left out as a draw's triangles are put together; `0`: the cull alone drops; `check`: both, the triangles compared (no pixel changes) |
| `HALO2_PORT_RASTER_STREAM` | `graphics/` (lane 2, round 252) | unset or `1`: a queued draw's triangles copied into the queue with streaming stores; `0`: a plain copy (no pixel changes) |
| `HALO2_PORT_RASTER_AHEAD` | `graphics/` (lane 2, round 250) | unset or `1`: a queued draw set up by whichever drawing thread has no band to draw; `0`: by the queue's thread alone (no pixel changes) |
| `HALO2_PORT_RASTER_CLEAR` | `graphics/` (lane 2, round 250) | unset or `1`: the device's clear, the present's copy for the window and the wait for one memory taken in the queue's order (the device's calls of lane 4's round 364); `0`: none of them queued, the device waits and works on the memory itself |
| `HALO2_PORT_RASTER_BAND` | `graphics/` (lane 2, round 246) | unset or `1`: the band walk's cheaper forms (a shared draw's triangles' corners worked out once, by the drawing thread, for every band; the depth and stencil compares in line; a row's columns trimmed at both ends to those the edges keep); `0`: the forms before; `check`: the new forms compared with the old at every triangle and pixel, the counts on the error output (not in one run with `HALO2_PORT_PIXEL_WIDE=check`: this check sends every band the old way, and that one then has no band to compare and does not say so) |
| `HALO2_PORT_RASTER_ROWS` | `graphics/` (lane 2, round 253) | unset or `1`: two draws writing the same memory in rows from the same start with the same pitch go on without waiting for each other whatever their sizes and formats; `0`: only when all are the same (no pixel changes) |
| `HALO2_PORT_RASTER_TESTED` | `graphics/` (lane 2, round 253) | unset or `1`: a depth buffer a draw only tests (depth writes and the stencil off) counts as read for the queue's order; `0`: as written (no pixel changes) |
| `HALO2_PORT_PIXEL_BYTES` | `graphics/` (lane 2, round 253) | unset or `1`: an 8888 texture's texels converted four parts at once; `0`: a part at a time (no pixel changes) |
| `HALO2_PORT_PIXEL_DECODE` | `graphics/` (lane 2, round 253) | unset or `1`: a compressed level decoded a block at a time for the drawing backend; `0`: a texel at a time (no pixel changes) |
| `HALO2_PORT_RASTER_PASSES` | `graphics/` (lane 2, rounds 254 and 255) | unset, `1` or `flat`: a full-screen pass that reads the target the draw before it wrote goes to the bands at once, each band waiting for the rows it reads; `w`, or a number above 16 (then also the most triangles such a draw may have): also a draw whose triangles are weighed through 1/w, from its corners' rows (a measurement: it spares waits and brought no frames); `0`: every such draw waits for the whole draw before it (no pixel changes) |
| `HALO2_PORT_SWIZZLED_QUEUE` | `graphics/` (lane 4, round 369) | unset or `1`: on the software path the copy of a swizzled target into rows, and the copy back, wait in the queue in the draws' order; `0`: the device's own, after a wait each; `check`: both, compared; `open`: the copy back alone the device's own (a test's way to that path) |
| `HALO2_PORT_RESOURCE_WAITS` | `graphics/` (lane 4, round 370) | unset or `1`: a lock and a vertex block's busy test wait for the queued draws that use that memory; `0`: for every queued draw, as before; `check`: both, one after the other, and the memory compared |
| `HALO2_PORT_OUTSIDE` | `graphics/` (lane 4, round 370) | unset or `1`: a triangle whose corners all lie outside one side of the draw's rectangle is left out, and a draw of such triangles alone is not made; `0`: every triangle drawn, as before (no pixel changes) |
| `HALO2_PORT_PLACES` | `graphics/` (lane 4, round 373) | unset or `1`: a draw no cut touches goes to the Vulkan backend as its vertices and its triangles' places among them; `0`: written out as triangles, as before; `check`: both, compared byte by byte |
| `HALO2_PORT_SHAPES` | `graphics/` (lane 4, round 373) | a file's name: the shapes a run draws with are kept there, and the next run makes them on a thread of its own while the game starts; `0`: no list; unset: `shapes.bin` in the port's own folder (`HALO2_PORT_ROOT`) where that folder is there already. The file is read whole, up to 512 shapes |
| `HALO2_PORT_SHAPES_WAIT` | `graphics/` (lane 4, round 373) | `1`: the first draw waits for the whole list, for tests |
| `HALO2_PORT_VULKAN_TEXTURE_ROOM` | `graphics/` (lane 4, round 374) | how many textures the Vulkan backend keeps as images of its own, 8 to 1,024 (unset: 1,024; before that round 256); past them, or past 768 MB of images, the one used longest ago goes and is made again at its next draw |
| `HALO2_PORT_RASTER_VISIBILITY` | `graphics/` (lane 2, round 254) | unset or `1`: a visibility test's draw is queued and its count given later, once the device asks for that; `0`: drawn at once; `check`: also drawn at once and the counts compared (no pixel changes) |
| `HALO2_PORT_RASTER_KEEP` | `graphics/` (lane 2, round 254) | unset or `1`: only the parts of a pixel state its draw reads are copied into the queue; `0`: all of it; `check`: the parts left out filled with a pattern (no pixel changes) |
| `HALO2_PORT_PIXEL_LEVELS` | `graphics/` (lane 2, round 254) | unset or `1`: a texture's levels worked out once for each format word; `0`: for every stage of every draw; `check`: both, compared (no pixel changes) |
| `HALO2_PORT_PIXEL_FLAT` | `graphics/` (lane 2, round 246) | unset or `1`: a draw whose texture stages are all flat textures takes the stages' loop's flat form; `0`: the loop (`HALO2_PORT_PIXEL_PLAN=check` compares either with the interpreter) |
| `HALO2_PORT_PIXEL_LEVEL_SLOTS` | `graphics/` (lane 2, round 246) | unset or `1`: a stage's odd levels keep their compressed blocks' palettes and alpha values in four slots of their own, so the two levels a pixel weighs do not put out each other's blocks (the values read are the same); `0`: every level in the same four, as before |
| `HALO2_PORT_PIXEL_WRAP` | `graphics/` (lane 2, round 245) | unset or `1`: the bilinear texture readers bring a coordinate the wrap mode takes back into a level whose size is a power of two there before they choose how to read the four texels; `0`: as before |
| `HALO2_PORT_PIXEL_KEPT` | `graphics/` (lane 2, round 259) | unset or `1`: texture levels that draws keep reading are kept worked out, at most 128 MB of them; `0`: every draw reads the memory; `check`: each draw's first use of a level compares it with the memory, and the stale ones are counted (no pixel changes) |
| `HALO2_PORT_PIXEL_WIDE` | `graphics/` (lane 2, round 256) | unset or `1`: a span's pixels go side by side from the row's columns to the stored words, eight at once on a processor with AVX2 and FMA, else four; `4`: four on any processor; `0`: the steps before it; `check`: every band drawn both ways and compared, and each kept program of the combiners written again and compared, the counts on the error output; `check4`: the same with four (no pixel changes). Not in one run with `HALO2_PORT_RASTER_BAND=check`, under which every band goes the old way |
| `HALO2_PORT_RASTER_DELAY` | `graphics/` (lane 2, round 256) | for tests: every band of a queued draw waits this many microseconds before it is drawn, so a reader that does not wait for its draws is seen; unset or `0`: none (no pixel changes) |
| `HALO2_PORT_RASTER_SETUP` | `graphics/` (lane 2, round 245) | unset or `1`: the triangle setup's cheaper forms (four numbers at once, exact; a triangle whose numbers are not all numbers worked again one at a time), and a triangle's levels take the logarithm only where a stage's rule reads it; `0`: the forms before; `check`: both, compared bit for bit, the counts on the error output |
| `HALO2_PORT_VERTEX_PLAN` | `graphics/` (lane 4) | unset: each vertex program instruction decoded once; `0`: the words' interpreter; `check`: both, compared bit for bit |
| `HALO2_PORT_VERTEX_REUSE` | `graphics/` (lane 4) | `0`: every index of an indexed draw runs its vertex again (default: once a draw) |
| `HALO2_PORT_STREAM_PLAN` | `graphics/` (lane 4, round 358) | unset or `1`: a draw from the vertex streams works out once where each attribute lies in its vertex 0, with its stream's vertex size, type and count, and each vertex then reads only its attributes; `0`: all of it worked out again at every vertex, as before; `check`: both at every vertex, the registers compared bit for bit and the differences counted |
| `HALO2_PORT_VERTEX_FOUR` | `graphics/` (lane 4, round 357) | `0`: one vertex at a time (default: a draw from the vertex streams runs four vertices at once, one a lane of the host's four-wide registers, each the same steps as a vertex alone, when its program writes no constant and every operation is one the four-wide run knows) |
| `HALO2_PORT_VERTEX_WIDE` | `graphics/` (lane 4, round 358) | `0`: the four-vertex run's scalar operations (the move, the reciprocal, the clamped reciprocal, the reciprocal square root) done lane by lane, as in round 357 (default: on all four lanes at once, with the same bits) |
| `HALO2_PORT_VERTEX_BLOCK` | `graphics/` (lane 4, round 365) | unset: blocks of 16 vertices; a number: that many a block, rounded down to a multiple of four from 4 to 16; `0`: one group of four, as before |
| `HALO2_PORT_VERTEX_ROWS` | `graphics/` (lane 4, round 366) | unset or `1`: the vertex stage's blocks run in rows; `0`: round 365's runner |
| `HALO2_PORT_STREAM_ROWS` | `graphics/` (lane 4, round 368) | unset or `1`: a block of vertices drawn from the streams has its attributes read four vertices at a time straight into the vertex stage's rows, only those the program reads; `0`: a vertex at a time, as before; `check`: both, compared |
| `HALO2_PORT_VERTEX_CODE` | `graphics/` (lane 4, rounds 368 and 370) | unset or `1`: each vertex program written once as the host's own instructions for its plan in rows, in the runtime's memory for such code, on both images (the Windows image ran the loops until round 370, which ran the whole game there with both: 5,701,504 blocks the same; `runtime/README.md`, "Memory for instructions written at run time"); `0`: the loops over the plan, as before; `check`: both, compared |
| `HALO2_PORT_VERTEX_INDEXED` | `graphics/` (lane 4, round 369) | unset or `1`: in a vertex program's code a constant read through the address register is the host's own instructions too; `0`: a call out of the code for it, as in round 368 |
| `HALO2_PORT_VULKAN_DEPTH_COLOUR` | `graphics/` (lane 4) | `0`: the depth buffer read as a colour texture goes through memory (default: made on the host device) |
| `HALO2_PORT_VULKAN_TEXTURE_COMPARE` | `graphics/` (lane 4) | `0`: a texture's bytes hashed at every draw (default: compared with a copy) |
| `HALO2_PORT_VULKAN_TEXTURE_HINT` | `graphics/` (lane 4, round 364) | unset or `1`: a hint of 512 slots, by the texture's address, in front of the texture table's search (the search is made where the hint names nothing or another texture); `0`: the search alone, as before; `check`: the search made too wherever the hint names an entry, the two answers compared and a difference counted and told |
| `HALO2_PORT_VULKAN_TEXTURE_EPOCH` | `graphics/` (lane 4, round 357) | unset or `1`: a texture's bytes compared with its kept copy once in each of the memory's epochs (the epoch moves on wherever the game or the device may change the memory; a draw in the epoch of the texture's last compare or filling takes its image as it is); `0`: compared at every draw, as before; `check`: compared at every draw, with the compares the epoch would leave out counted, and those of them that found a change |
| `HALO2_PORT_VULKAN_WHOLE_BITS` | `graphics/` (lane 4, round 359) | unset or `1`: the pixel stage shaders take a float to a whole number from the float's bits, in whole-number steps, as the processor converts it (exact for every float; 0x80000000 out of range); `0`: the host device's own conversion, as before |
| `HALO2_PORT_VULKAN_FLAT_LODS` | `graphics/` (lane 4, round 359) | unset or `0`: a triangle's levels of detail worked out on every stage, as before; `1`: on the stages that stay flat alone (those worked out at each pixel take the record's mark with no logarithm); `check`: both, compared bit for bit, a difference counted and told on the error output; check both ways and compare before changing it |
| `HALO2_PORT_VULKAN_FIRST_LANE` | `graphics/` (lane 4, round 360) | unset (anything but `0`): on llvmpipe the pixel stage's shaders read a triangle's flat numbers from their subgroup's first lane (the instance at Vulkan 1.1); `0`: each lane its own, as before |
| `HALO2_PORT_VULKAN_TEXTURE_BYTES` | `graphics/` (lane 4, round 360) | `1`: a texture whose every channel is a whole number over its divisor is made as an image of bytes, the shaders dividing as the software path does (the same texel values); unset (anything but `1`): four floats for every texture, as before (the default, for speed) |
| `HALO2_PORT_VULKAN_BUSY_OWN` | `graphics/` (lane 4, round 362) | unset or `1`: a busy test of a texture or a surface marks that resource's own memory alone as changed (whole pages), and any other header's moves the whole memory's epoch; `2`: a header with no size (the geometry cache's vertex words) also marks its first page alone; `0`: every busy test moves the whole epoch, as before round 362 |
| `HALO2_PORT_VULKAN_PRESENT_EPOCH` | `graphics/` (lane 4, rounds 362 and 363) | unset (anything but `1`): a present leaves the memory's epoch where it is, so a texture drawn in several frames is compared again only after one of the other waits (the default since round 363); `1`: a present moves the epoch, as from round 357 |
| `HALO2_PORT_VULKAN_SETS_KEPT` | `graphics/` (lane 4, round 365) | unset or `1`: each uniform slot's descriptor set kept and written again; `0`: a set made at every draw and the pools reset, as before |
| `HALO2_PORT_VULKAN_STATE_KEPT` | `graphics/` (lane 4, round 365) | unset or `1`: a draw records only the state commands that change what its command buffer holds; `0`: every one at every draw, as before |
| `HALO2_PORT_VULKAN_RECORD_PLANES` | `graphics/` (lane 4, round 367) | unset or `1`: the new record of texture planes (the planes made for the stages a shader reads them on alone, the draw's stages worked out once a draw); `0`: the old; `check`: both, compared |
| `HALO2_PORT_VULKAN_RECORD_WIDE` | `graphics/` (lane 4, round 368) | unset or `1`: a triangle weighed through 1/w has its three corners and its record written in one pass from the processor's SSE registers; `0`: one number at a time, as before; `check`: both, compared |
| `HALO2_PORT_VULKAN_MERGE` | `graphics/` (lane 4, round 371) | unset or `1`: draws next to each other with the same state go to the host device as one; `0`: each draw its own command, as before (no pixel changes) |
| `HALO2_PORT_VULKAN_FIXED_STATE` | `graphics/` (lane 4, round 372) | unset or `1`: what a draw settles of its texture reads (the filters, the address modes, the kind of image) is written into its shader as constants; `0`: read from the uniform buffer at every pixel, as before (no pixel changes) |
| `HALO2_PORT_VULKAN_TEXTURE_FOURS` | `graphics/` (lane 4, round 372) | unset or `1`: a texture whose channels are whole numbers over their divisors is kept as an image of fours (each texel with its three neighbours), so a filtered read takes one fetch; `0`: four floats a texel and four fetches, as before (no pixel changes). It counts only while `HALO2_PORT_VULKAN_FIXED_STATE` is on |
| `HALO2_PORT_VULKAN_AGAIN` | `graphics/` (lane 4, round 376) | unset or `1`: a graphics card that is lost while the game runs is opened again; `0`: the processor draws from the first loss to the end |
| `HALO2_PORT_LEVEL_SHAPES` | `graphics/` (lane 4, round 377) | the seconds a new level's shapes may take behind the loading screen; unset: 4; `0`: none (no pixel changes) |
| `HALO2_PORT_LEVEL_SHAPES_MOST` | `graphics/` (lane 4, round 377) | how many of them; unset: all, up to 1,024, on a graphics card, and 120 where the processor draws (128 before round 378) |
| `HALO2_PORT_OWN_SHAPES` | `graphics/` (lane 4, round 378) | which shapes of the game's own passes (menus, films, the glow, the fog, the sun, the scopes) are made ahead: `0`: none; `1`: those met on most maps; `2`: all; unset: `2` on a graphics card, `1` where the processor draws (no pixel changes) |
| `HALO2_PORT_VULKAN_PIPELINES` | `graphics/` (lane 4, round 377) | how many pipelines are kept before those unused for 20 s are given back; unset: 1,024 on a graphics card and 160 where the processor draws; after a comma another number of seconds; `0`: none is given back |
| `HALO2_PORT_VULKAN_WIDE_INTEGERS` | `graphics/` (lane 4) | `0`: the host device's 64-bit shader integers left off |
| `HALO2_PORT_VULKAN_CLEAR_SOME` | `graphics/` (lane 4) | `0`: a clear of some of a pixel's channels (the back buffer's alpha alone) goes through the memory, as before (default: drawn on the host device's image) |
| `HALO2_PORT_VULKAN_SHADOW_RAW` | `graphics/` (lane 4) | `0`: a shadow map's raw depths for the texel reader go through the memory, as before (default: made on the host device) |
| `HALO2_PORT_VULKAN_DEPTH_CARRY` | `graphics/` (lane 4) | `0`: a depth image under another target is copied back through the memory, as before (default: its words made on the host device and carried) |
| `HALO2_PORT_VULKAN_DEPTH_READ` | `graphics/` (lane 4, round 355) | `0`: no early depth test on Vulkan (the depth attachment's read in order is not asked of the host device, and no shape takes the early test) |
| `HALO2_PORT_FRAME_NOTES` | `graphics/` (lane 4) | `1`: the frame file's notes without the picture |
| `HALO2_PORT_VULKAN_DEVICE` | `graphics/` | the host device to use, by name |
| `HALO2_PORT_VULKAN_HOST_BLEND`, `HALO2_PORT_VULKAN_HOST_WEIGHING` | `graphics/` | set to anything: the blend, and the weighing of colours and coordinates, left to the host device as before round 342 (default: the pixel stage's shaders do both) |
| `HALO2_PORT_VULKAN_IMAGE_COPIES`, `HALO2_PORT_VULKAN_PRESENT_WAIT`, `HALO2_PORT_VULKAN_RING_PARTS`, `HALO2_PORT_VULKAN_RING_ROOM` | `graphics/` | the backend's ways before rounds 350 and 351, and the rings' parts and size (for its tests) |
| `HALO2_PORT_DRAW_FRAMES` | `graphics/` (lane 4, round 371) | unset or `1`: every frame is drawn; `N`: one frame in N (an even N is taken as N + 1); `10s`: one every ten seconds, any number of seconds so. The game itself runs on through the frames left out, so a long run nobody watches gets further |
| `HALO2_PORT_VISIBILITY_WAIT` | `graphics/` (lane 4, round 371) | unset: a read of a visibility test waits for the host device only in a run with every frame drawn; `0`: never; `1`: always, for a drawn frame's test |
| `HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER`, `HALO2_PORT_FRAME_FILE_SECONDS` | `graphics/` | a presented frame written to a picture file with its notes: which frame, how often (`0` seconds: every frame the writer is free for) |
| `HALO2_PORT_FRAME_FILE_QUEUE` | `graphics/` (lane 4, round 369) | unset or `1`: on the software path the frame file's frame is copied in the queue and handed to the writer at the next present; `0`: taken from the memory after a wait for every queued draw, as before; `check`: the queued copy compared with the memory after a wait |
| `HALO2_PORT_FRAME_FILE_THREAD` | `graphics/` | `0`: every frame file written on the presenting thread (default: a writer thread of its own; the first and a numbered frame are written on the presenting thread either way) |
| `HALO2_PORT_WINDOW_FRAME_FILE` | `graphics/` | the frame handed to the window, written to a file (the window's test) |
| `HALO2_PORT_PUSH_RECORD`, `HALO2_PORT_VISIBILITY_LOG` | `graphics/` | files of the push buffer's words and of the visibility tests (measurements) |
| `HALO2_PORT_SOUND_OUTPUT`, `HALO2_PORT_SOUND_ALSA_DEVICE`, `HALO2_PORT_SOUND_QUEUE_MS` | `sound/` | the host's sound output (`pulse`, `alsa`, Windows's), its device, and the queue's length |
| `HALO2_PORT_SOUND_CHANNELS` | `sound/` (lane 11) | `6`: six speakers; `2`: the stereo pair; unset or `auto`: a host output asks its host how many speakers it has (a wave file takes the pair); anything else gives the pair and is said once |
| `HALO2_PORT_SOUND_PULSE_LIBRARY`, `HALO2_PORT_SOUND_ALSA_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY` | `sound/` | another library with the same calls in the host's place (the tests' stand-ins; the last for the question to Windows of how many speakers it has) |
| `HALO2_PORT_SOUND_MUSIC_LIBRARY` | `sound/` (lane 1, round 277) | another file with the calls of the host's music decoder (the tests' stand-in); unset: the 32-bit libavcodec on Linux, the system's own decoder file on Windows. Without a decoder the music is silent, and one line in the log says so |
| `HALO2_PORT_SOUND_WAV` | `sound/` | the game's sound written to a wave file |
| `HALO2_PORT_SOUND_TICK_MS` | `sound/` | how often the device's own thread renders while a host output plays (default 10 ms, 1 to 1,000; `0`: only at the game's calls, as before) |
| `HALO2_PORT_SOUND_FOLLOW` | `sound/` (lane 11, round 259) | `0`: the host output does not follow the sound device's own clock (default: where the host's queue level moves by more than a quarter of the lead, single frames are left out or repeated until it is back) |
| `HALO2_PORT_WINDOW` and the `HALO2_PORT_WINDOW_*` switches | `window/` | the window on the host's display, the keyboard and mouse as a gamepad, and their settings (`window/README.md`) |
| `PORT_PC_CHECK_GRAPHICS`, `PORT_PC_CHECK_NETWORK`, `PORT_PC_CHECK_SECONDS`, `PORT_PC_CHECK_REGISTRY`, `PORT_PC_CHECK_PC` | `runtime/` (rounds 305 and 307) | the test of the Windows PC check only: another graphics loader; `none`, `refused`, `two` or `tunnel` for the network; every part's time; a file read in place of Windows's settings; words for other things of a PC (a covered window, another keyboard). A text file made with one of them says so. `PORT_PC_CHECK_CARD` and `PORT_PC_CHECK_MARK` are read by the test's stand-ins alone |
| `HALO2_PORT_LINK_PAD` | `link/` | the link's own scripted pad (`--press`) |
| `HALO2_PORT_WINPLAY_PREFIX` | `winplay/` (lane 6) | the folder of the Windows run harness's own Wine prefix (default: one in the user's cache folder; the harness refuses a folder inside the checkout) |

## What each compiler does with Microsoft's rules

The game's source relies on these, and Microsoft's compiler accepts them.
For GCC the compiler layer reaches three of them (the jumps, placement
array new, and `ui64` from C++11). For clang one flag reaches one more:
the case values (`-Wno-c++11-narrowing`). The others need a compiler that
has the rule, or a change to the game source, which the port does not
make. With the port's flags clang with Microsoft's layout has every rule
in the table.

| Rule (files) | GCC 13 | clang 18 linux | clang 18 msvc |
| --- | --- | --- | --- |
| `__asm { }` and `__asm op` statements (149 source files and 10 headers) | cannot parse them | parses them (`-fasm-blocks`) | parses them |
| fastcall as the default calling convention (`/Gr`, every file) | no option | `-fdefault-calling-conv=fastcall` | the same, and the convention is part of each C++ name, so a mismatch fails to link |
| a `goto` past an initialised variable (about 20 files fail on it first) | error, even with `-fpermissive` (it covers only a variable with a destructor); `msvc.h` makes every `goto label;` a computed `goto *&&label;`, which GCC does not check and compiles as the plain jump | accepted (`-fms-compatibility`) | accepted |
| a pointer to a member function of a single-inheritance class (five classes hold one: `c_screen_delegate` and `c_list_item_handler` in `include/screen_widgets.h`, `c_session_choice_handler` in `include/session_lobby_screen.h`, and the button handlers of `start_prompt_screen.cpp` and `unknown_2c8f36.cpp`; every screen has the first, every list the second) | 8 bytes, so each of those classes is 28 bytes, not 24, and every screen and list grows; 4 files fail (with `--strip-asm`): `session_lobby_screen.cpp` and `unknown_250155.cpp` at `include/session_lobby_screen.h:98` (the lobby screen is 0x1480 bytes, not 0x1474: its screen delegate and its two choice handlers), `window_manager_events.cpp:46` (the dialog screen's `dialog_id` at 0x614, not 0x610: the screen delegate), `xbox_live_message_send_screen.cpp` at `include/xbox_live_message_send_screen.h:105` (its list at 0x618, not 0x614: the screen delegate; its next check, `opener`, also needs the list's item handler). No option or attribute changes the representation. A held change to the game source (round 291, below) gives the first three classes a one-word form; with it the four compile | 8 bytes, the same 4 files fail; clang refuses Microsoft's C++ ABI on a Linux target (`-fc++-abi=microsoft`); the held change: all four compile | 4 bytes, as on the console (Microsoft's layout; the game marks `c_class_1473c9` `__single_inheritance`); the held change leaves every object byte for byte the same |
| `dword` bitfields followed by a 1- or 2-byte field (`dword flag0 : 1; ... byte x;`; 6 structures, and one union's alignment) | the field shares the bitfields' word: `s_controller_settings`' `invert`, `look_mode` and `sensitivity` at 1 to 3, not 4 to 6, `unknown_190001.cpp`'s player profile `name` at 6, not 8, a seat view's `camera` at 93, not 96, a player slot's `unknown004` at 1, not 4; no size check catches it | the same; `-mms-bitfields` gives Microsoft's rule (all seven the same) | Microsoft's rule: the field starts after the bitfields' whole `dword` |
| a base class's last bytes of padding (`c_session_state`: 14 bytes of fields in 16) | the Itanium C++ ABI puts a derived class's first small field there: the session states' `flag10` and the fields after it at 0xe, not 0x10, so `s_session_states` (the global at 0x527330) is 4 bytes shorter from its in-game state on; the game's own views of the states (`include/unknown_058ee0.h`) keep the console's offsets, so a state's methods and those views would disagree. No option changes it; a second held change (round 291) names the two bytes for compilers without `_MSC_VER` | the same | Microsoft's rule: a derived class starts after its base's whole size |
| a class with 16-byte members whose first field follows its table pointer (`c_havok_body_motion_state`, `motion_2db880`) | the first field (a placeholder array) at 4, not 16; every named field at the same offset, the size the same | the same | the table pointer takes 16 bytes |
| `wchar_t` as `unsigned short` | distinct type; 1 file fails, the rest pass by `-fpermissive` (a `wchar_t` macro for `unsigned short` costs 2 files: `L""` text stays GCC's own type) | the same type with `-fno-wchar` | the same |
| `__assume(0)` in a switch's default that the game does reach (171 in 94 files) | undefined behaviour with the compiler's own; `msvc.h` gives it one meaning (next section) | the same | the same |
| a `bool` parameter that carries a 4-byte value: read back as `*(long *)&p`, or handed on to another call (the slot handlers' choosers, 13 functions in 12 files, the type `t_slot_choose`, and the command script's chooser in `actor_behavior_x87.cpp`; "Parameters that carry more than their type") | the address is a copy of the one byte; the other three are whatever lies beside it, and a call hands on the byte alone | the same | the same (stop 15: a write through the result) |
| an explicit constructor call, `p->T::T()` (3 files) | error | accepted | accepted |
| the `ui64` literal suffix (1 file) | error in C++98 (part of the number's token, so no macro reaches it); from C++11 `msvc.h` gives a literal operator for it | accepted | accepted |
| a `__stdcall` destructor declared in its class and defined outside (1 file, `unknown_215541.cpp`) | accepted | accepted | error in C++98, accepted from C++11 (Microsoft's ABI makes it `__thiscall`, in every file alike) |
| a case value that does not fit the switch's type (`case 0x8007000e:` on an `HRESULT`, 1 file) | accepted in C++98 (an error from C++11) | accepted with `-Wno-c++11-narrowing` (the port's flags) | the same |
| placement array new, `new (address) T[count]` (1 file) | needs the standard placement form, which `compat/new` declares | accepted (Microsoft mode falls back to the single-object form; `compat/new` now gives the array form) | the same |

### The host's layout, class by class (2026-12-17, round 291)

The four files that fail on the host's layout are the only place a size
check catches it, so round 291 compared every class: clang's record
layouts of every game file on `i686-linux-gnu` and on
`i686-pc-windows-msvc-elf` (the probe's flags, every complete class and
structure each file has), each class's size, alignment and the offsets of
its own fields, file by file. 8,714 classes and structures in 1,828 files;
in five files clang's dump of every class stops at one of the game's
templates (`include/unknown_044e90.h`), so theirs (496) come from the dump
at code generation.

| The host's layout | Classes whose size or alignment differs | Fields at another offset |
| --- | --- | --- |
| the game source as it is | 157 | 309 |
| with `-mms-bitfields` | 156 | 297 |
| with the first held change (three member-function holders) | 7 | 39 |
| with both held changes | 1 (the union's alignment) | 14 (the bitfields' and the two placeholders) |
| with both and `-mms-bitfields` | 0 | 2 (the two placeholders, last row of the table above) |

The held changes are for the game source's owner; the port does not make
them. The first is the smallest that makes the four files compile: a
template for compilers without `_MSC_VER` that keeps a member-function
pointer in one word (the function; the adjustment of `this` is 0 for every
method the game keeps, and a nonzero one stops the program), with an
`operator->*` for GCC, which does not convert the holder by itself there,
and the three holders' fields declared through it. The second covers the
other two holders and names `c_session_state`'s last two bytes. With
`_MSC_VER` defined (the console's compiler and clang on Microsoft's
targets) the files read the same apart from one `typedef` for the screen
delegate's method, every class keeps its layout and every msvc-elf object
is byte for byte the same at -O1 and -O0. The holder was tested apart (its
block of the header, the delegates' three forms, a virtual method, a method
cast from a derived class, a copy, an assignment, and a method that needs
an adjustment) under GCC and clang at -O0 and -O2.

The port keeps Microsoft's layout (clang `msvc` and `msvc-elf`), which needs
none of this. A build on the host's layout would need both held changes and
`-mms-bitfields`; GCC `--strip-asm` then compiles 1,823 files and clang
linux 1,828.

## `__assume(0)`: places the game says it never reaches

The game's source has `__assume(0)` in 171 places (94 files), nearly all a
switch's `default`. It promises Microsoft's compiler that no value gets
there, and the compiler then leaves out the test for "none of the cases",
so on the console a value outside them runs one of the cases. A matched
function's bytes show which; the source does not say.

The game does reach such a place. Since main's batch 645 (2026-12-14) the
light view code (`function_0497a0`, `src/unknown_0497a0.cpp`) writes its two
switches on the view mode as `case 1`, `case 2` and `default:
__assume(0)`, for the match ("retail's `dec`/`je` dispatch", its notes say:
a test for 1 alone). When the first level gives way to the second, the
campaign run draws light views whose mode is 0. A test for 1 alone runs
case 2 for them, as the source's older `default` did (read first from the
source and its notes; the coordinator has since checked retail's dispatch,
and the game build runs case 2 for them again since main's batch 650). With clang's own
`__assume`, unoptimised code goes on with the statement after it, which in
the second switch is case 1: a read through a null pointer (at address
0x28) stopped every campaign run there, 8 of 8 on 2026-12-15, with
either input tried, with or without the runtime's fix-up of aligned SSE moves and with
main's own `port/`.

So `msvc.h` gives `__assume(0)` one meaning, the same with every compiler
and at every optimisation level: it calls the port's runtime
(`port_assume_reached` in `msvc_runtime.c`), which reports the place once
on the standard error, for example

    port runtime: __assume(0) reached at src/unknown_0497a0.cpp:1456 (function_0497a0): the game's source says this place is never reached; the console's code runs one of the cases here, this build goes on with the next statement

and the program goes on with the next statement; where the place is the end
of a function that returns a value (15 of them), the function returns with
some value (`-fno-strict-return`, "The compiler"). Going on is what clang did
unoptimised; optimised, its own `__assume(0)` let it drop the path (the
runtime test's two switches show both). `HALO2_PORT_ASSUME_STOP=1` ends the
program at the first such place instead, so `port/link.py`'s report gives
its call chain. Any other `__assume` (20 in 16 files, a pointer that is not
null or a range) only helps Microsoft's optimiser: here it does nothing and
does not evaluate its argument.

The report does not make the game do what the console does there: only the
game source can say which case that is, for the port's compiler, where the
console's compiler already chose. Each report line is a question for the
file's owner. The port's game source rule stands: no file is changed here.

The places the campaign runs have reported (2026-12-15: all 15 levels, one
after the other with each played for 40 s of game time or more, and five of
them started directly and played for up to ten minutes; each place is
reported once a run). With both answered, the same runs report none:

| Place | Since | What the console runs | The game source's answer |
| --- | --- | --- | --- |
| `src/unknown_0497a0.cpp:1414` and `:1456` (`function_0497a0`, the light views' mode) | main's batch 645 | case 2 for mode 0 (retail's dispatch tests for 1 alone, at 0x49a60 and 0x49cbc: checked by the coordinator) | on main since batch 650 (`default:` on `case 2` in the game build) |
| `src/unknown_48ee0.cpp:46` (`function_48ee0`, a projected source's kind at `+0x8e`, the same field) | its match (2026-12-11) | case 2 for kind 0 (the file's older notes: retail tests the kind with `movsx`/`dec`, and the offset is read under kind 1 alone) | held (the same form); until then the offset and the distance are not set for kind 0 |

## Parameters that carry more than their type

On the console a parameter takes a 4-byte stack slot whatever its type,
and Microsoft's compiler uses that slot for it: `&p` is the caller's slot,
and handing `p` on to another call pushes the slot whole. So a `bool`
parameter can carry a pointer through code that only hands it on, and
`*(long *)&p` reads all of it back. clang and GCC keep a copy of a `bool`
or `short` parameter of its own size: `&p` is the copy, the bytes after it
are whatever lies there, and a call hands on the narrow value alone.

The game does this in its actors' slot handlers. `function_1a7cc0`
(`src/unknown_1a58b0.cpp`) calls a kind 1 handler's chooser as
`choose(actor_index, level, &data)`, the address of its own slot data;
`t_slot_choose` (`include/slot_handler.h`) and the 13 choosers type that
argument `bool active`. They hand it on to `function_1a79e0`, and from
there `*(long *)&active` gives it to the handlers as their argument, which
write through it. In the port the argument is one byte of the address and
three stale bytes, and a run stops with a write to an address that is no
data: stop 15, on 2026-12-15, in two campaign levels of five started
directly, in `function_1b9640` (`src/unknown_1b8c80.cpp`, handler 0x4d,
the address 0x0808321c, inside the image's code) and in `function_1af0a0`
(`src/unknown_1aeb60.cpp`).

The command script's chooser does the same by another road: it has the
argument whole (`long active`) and hands a child's evaluate callback
`*(bool *)&active` (`src/actor_behavior_x87.cpp:63`). The console's compiler
pushes the 4-byte slot there, so the child gets the address; the port gives
it one byte of it. The evaluate callbacks of five kinds of slot (0xf, 0x2b,
0x2c, 0x59 and 0x7f) take a pointer in that place and write through it.
No run has stopped there yet.

The answer is the game source's: in the game build the argument needs its
4 bytes (`long`); the matching build may keep `bool`, which is what gives
retail's code. A held change does that (`SLOT_CHOOSE_DATA` in
`include/slot_handler.h`, the choosers, and the command script's call; 15
files); with it both levels run on. No compiler option changes how a
parameter is kept, and the compiler layer cannot reach a parameter's type.
Main took the choosers' part on 2026-12-15 (`t_slot_choice_argument`, a
`long` in the game build, in `include/slot_handler.h` and 13 files); what
is still held (round 280, rebased on it) is the command script's call
(`src/actor_behavior_x87.cpp:63`, the handler's `evaluate_argument` with
the whole argument in the game build) and the joint behaviours' slot
callback type (`src/unknown_26e370.cpp:74`, still `bool active` while
its function, `function_26e8a0`, takes the new type).

Three checks look for other such places:

- `probe.py --narrow-params` reads the game's text: a `bool`, `char` or
  `short` parameter read through its address as 4 bytes (on 2026-12-15 five
  places in four files: the three of stop 15, and `src/unknown_07f720.cpp:63`
  and `src/unknown_218ac0.cpp:192`, which use only the low two bytes they
  read), and a 4-byte one read through its address as
  a narrow value (four places: the command script's chooser, and
  `src/ai.cpp:1557`, `src/unknown_020560.cpp:3068` and
  `src/unknown_189010.cpp:717`, which do no harm: they take the value's low
  byte, as the console does).
- With `--compiler clang` it also lists the casts between function types in
  which a parameter or the result is narrow on one side only, from clang's
  own warning: 38 of 596 casts. They are the slot handlers' tables above;
  the script functions' formatters, which take a script value's low byte or
  two; and callbacks whose result is `long` on one side and `bool` on the
  other, which return 0 or 1 alone (each read, 2026-12-15). A table read
  through two structures, or a union, needs no cast, so this check cannot
  see it.
- The third runs the game: clang's check of each call through a pointer
  (next section).

## The type checks: a build that reports what the two compilers do differently

With `HALO2_PORT_TYPE_CHECKS=1` in the environment the probe's clang command
has the first two of clang's own checks below, and `port/link.py`, which
takes its command from the probe, builds the whole game with them. Their
reports come from the port's runtime (`compat/msvc_runtime.c`), each place
once, and the program goes on as it does without them. The other two are
asked for by name (`HALO2_PORT_TYPE_CHECKS=float`, or `1,float,stack`), and
the last ends the program:

- `bool`: a bool that holds neither 0 nor 1 where it is read from memory.
  Microsoft's compiler tests the whole byte, clang the lowest bit, so an
  even value that is not 0 is true on the console and false in the port.
  `port runtime: bool read at FILE:LINE holds 0x02: true on the console,
  false here`.
- `call`: a function called through a pointer of another type than its own,
  whatever road the pointer took. `port runtime: call at FILE:LINE of
  0xADDRESS through TYPE`. Most are two names for one structure and do no
  harm: `probe.py --call-types LOG --image IMAGE` names the functions from
  the program and keeps the calls with another number of parameters, another
  convention, or a parameter or result narrow on one side only.
- `float` (lane 15's round 250): a float that does not fit a 32-bit integer
  where it is turned into one, at the places where the console's way (on the
  x87 unit) and the port's give two different integers.
- `stack`: a write past a function's own variables, found when the function
  returns. On the console a 6-byte structure has 8 bytes of stack to
  itself, and a callee that fills 8 does no harm; here the last 2 lie in
  whatever comes next, in an optimised build often the return address.
  `port runtime: a write past the variables of the function at 0xADDRESS`
  (an address inside the function); what was overwritten is not known, so
  the program stops there.

A bool parameter is not checked where the function takes it (clang keeps its
lowest bit there without a check); the second check covers the calls that
would hand it something else.

The image has to be the program of that run: with another one the addresses
get wrong names.

The bools (2026-12-15: four campaign runs by level, two of them over all 15
levels, with 40 to 80 s of game time in each; one level for 15 minutes; two
multiplayer games over the local network, host and client) are four
places, and three of them go wrong in the port:

| Place | Holds | What it is |
| --- | --- | --- |
| `src/damage.cpp:3993` | 0x22, 0x0a | a byte with the damage's kind in its low six bits and two flags, copied through a `bool` field: the console copies the byte, the port stores 0 or 1, so a damage report loses its kind |
| `src/unknown_124f90.cpp:468` | 0x02, 0x03 | `has_pitch_ranges`, a count: a sound with an even count has no pitch range in the port and is passed over |
| `src/unit_object_type.cpp:4038` | 0x14 | the kind of a melee hit, the same byte on its way into the damage (the function that fills it says so: "the header types this byte as a bool, but retail stores the seat group byte unchanged"); the network event of such a hit reads it the same way (`src/unknown_0b8ca0.cpp:1028`, not reached in these runs) |
| `src/unknown_18c250.cpp:556` | 0xff | `active` of a slot that was filled with ones when the slots were cleared: true in both, no harm |

The answer to the first three is the game source's again (the whole byte
copied, or a `byte` in the field's place, in the game build); a held change
has it in four files. With it in, a run through twelve levels reports the
harmless place alone.

The calls, over the same campaign with the choosers' held change in: 185 to
222 pairs of place and function a run, 17 to 28 of them with a width that
differs and the others two names for one type. None does harm:

- 8 pairs: a comparison or a lookup that returns `long` called as `bool`
  (`src/array_sort.cpp`, `src/fixed_hash_table.cpp:114`,
  `src/unknown_13d170.cpp:2108`); each returns 0 or 1 alone.
- 7 to 18 pairs: evaluate callbacks that take `bool active`, called with
  the 4-byte argument (`src/unknown_1a58b0.cpp:395` and the command
  script's chooser); none of the callbacks of that type reads it.
- 2 pairs: callbacks that take a `long` and are handed a `short`
  (`widget_null_callback` and `function_c3340`); neither reads it.

The two multiplayer games add none (102 and 108 pairs, 5 with a width that
differs, all of the first kind). A report of a pointer called as a `bool`,
or of another number of parameters, is the one to look at; no run has one.

The stack check found its first place in its first run, the game at -O2,
which without the check stopped with a jump to an address whose low half
was zero: `function_16eff0` (`src/unknown_03d380.cpp:450`) hands a 6-byte
structure to `function_11bed0`, which writes the 8 bytes of an
`s_location`, and the last two fell on the return address. LLVM's own
analysis of the stack over the whole game's intermediate code in one module
(`opt -passes=print-stack-safety`, after the loops are rotated; about five
minutes) names one more for certain: `function_cfec0`
(`src/unit_object_type.cpp:2264`) hands an array of two floats to
`function_1e3370`, which writes three. A held change gives both their room;
main gave the first its room on 2026-12-15 (the local is an `s_location`
now), and the second's is still held (round 280).
The analysis cannot follow 5,329 of the 19,635 variables it looks at (an
address kept in memory, or handed to code it does not have); for those
there is the check in the running game.

### The optimised game (2026-12-15)

`port/link.py --flag=-O2` builds the whole game optimised. With the game's
data and the scripted gamepad, each level finished after 1,200 ticks:

| Build | Result |
| --- | --- |
| this tree before the fixes of this section | hangs when the first level's textures are given back ("Waits on plain memory"), two runs of two |
| that fixed | stops after about 800 frames, in another place in each of two runs (code reached by a bad return, a null read); with the stack check, at `function_16eff0`'s write past its variable (above), at the same time |
| that answered too (held change) | stops after 8 and 12 levels, at an aligned SSE read of a vector in a stack buffer (`vector_2da6e0::rotate`, `function_2ee8b0`) |
| that answered too (`-fmax-type-align=4`) | all 15 levels and on, 2,000 s, no stop, no report; again with the stack check (1,800 ticks a level): the same |

Every run of the list had the other held changes of this section and
"Parameters that carry more than their type" in. The flags of "The
compiler" were in each; two pairs of runs without the five optimiser flags
stopped the same way as the runs with them, so the runs do not show what
each of those flags is worth in play (the runtime test and the objects
they change do).

### The optimised game with every check (2026-12-15, round 275)

`port/link.py --game-opt 2` (port/link/README.md, "An optimised game
build") builds the game's files at -O2 with the flags that keep the
console compiler's habits. Built so with `HALO2_PORT_TYPE_CHECKS=1,stack`,
all three checks, and with the held changes of this section and of
"Parameters that carry more than their type" in a scratch copy of the
source:

| Run | What it played | Result |
| --- | --- | --- |
| campaign, each level finished after 1,800 ticks, 2,700 s | all 15 levels, then the main menu for about 800 s with the gamepad still pressing | no stop |
| campaign, 3,600 ticks a level, 3,400 s | 11 levels and into the 12th | no stop |
| system link game (`port/online/system_link_game_test.py`), host and client | every multiplayer map once, each as two games of 60 to 100 s, the seven game types and the actions in turn | 12 of 12 pass, every check of each copy |

Every report is from the game's source; none names a port file.

- The stack check and `__assume(0)`: none.
- Bools: one place, `src/unknown_18c250.cpp:556` (0xff, true in both; the
  harmless one in the table above).
- Calls through a pointer of another type: 89 places, 230 and 257 pairs in
  the two campaign runs, 147 over the multiplayer games. At 80 places the
  types differ in names only (another structure's name, `void *` for a
  pointer, a `float` handed over as its bits in a `long`, a convention on a
  function without parameters), and both compilers make the same call. The
  9 others hand over another width, in the three kinds above, and none does
  harm:
  - 5 places call a function that returns `long` as one that returns
    `bool` (`src/array_sort.cpp:234`, `:286` and `:291`,
    `src/fixed_hash_table.cpp:114`, `src/unknown_13d170.cpp:2155`). Each
    function returns 0 or 1 alone.
  - 2 places hand a `long` to callbacks that take `bool active`
    (`src/unknown_1a58b0.cpp:395`, `src/actor_behavior_x87.cpp:66`). None of
    the 24 callbacks reached reads it.
  - 2 places hand a `short` to callbacks that take a `long`
    (`src/unknown_0d4830.cpp:415`, `src/unknown_163cd0.cpp:27`). One callback
    is empty, and the other does not read that parameter.
- The multiplayer copies end normally, and their SSE fix-up made no move
  unaligned (round 274's unoptimised games: 14 places).

`probe.py --call-types LOG,LOG --image IMAGE --list` gives these lists for
the runs of one program (the two campaign runs' images, linked from the
same objects, have the same symbols).

### More machines and voice (2026-12-15, round 276)

The same build (-O2, `HALO2_PORT_TYPE_CHECKS=1,stack`, the held changes in
a scratch copy, and `min` in that copy's `platform/xtl.h` as lane 4's
round 349 gives it; "Current numbers", above), with lane 14's system link
game test for three and four machines (`--clients 2` and `--clients 3`)
and with the scripted headset (`--voice`). Every run is two games on one
map, the main-menu copy beside them; maps are named by the same letters
as in round 275's report.

| Runs | Machines | Result |
| --- | --- | --- |
| maps A, E, G, K: game types 4, 6, 0, 5; actions 3, 3, 1, 4; 60 to 100 s a game | 3 | 4 of 4 pass, every check of every copy |
| maps B, F, H: game types 0, 2, 3; actions 4, 3, 1; 60 to 130 s a game | 4 | 3 of 3 pass |
| map L, game type 5, actions 3, 110 s a game | 4 | pass |
| map L, the same, 70 s a game, 19 runs | 4 | 6 pass; 6 fail the seat check only; 7 lose the host: below |
| voice on maps D, J, C (1, 2 and 3 clients; 62, 85, 110 s a game) | 2, 3, 4 | 3 of 3 pass |

**Voice.** In the lobby each copy heard every other member's 199 frames
of 199, none missing, late or changed (20 talker pairs over the three
runs), and the host's voice mail recorded and played its 74 frames whole.
In the map every turn with the talker inside the game's reach was heard
and taken as talking (52 of 52) and every turn with it outside was silent
(64 of 64).

**Reports.** The type checks report the same 55 places of a call through a
pointer of another type as round 275's games with one client, and no new
one (`src/unknown_13d170.cpp`'s place moved from line 2155 to 2169 with
main's change of that file), the same bool place (`src/unknown_18c250.cpp:556`),
no stack-check or `__assume(0)` report and no signal. Every copy keeps 30
ticks a second of game time.

**Map L at 70 s.** Two things fail there, and neither names a port file
(19 runs of the same game, one after another):

- 6 runs fail only the seat check, on one to three clients: a player
  whose copy held its X button beside a vehicle in every try got no
  seat. The host puts every player that has no seat beside the map's
  vehicles in turn, and four players often stand at the same vehicle in
  one try; the clients and the host agree on every seat to the sample. At
  110 s a game every player gets a seat. This is the test's schedule with
  four players on that map (lane 14's to answer).
- 7 runs lose the host in the second game, 0.2 to 0.4 s after the test's
  first seat try (game time 720); its game time stops at 731 to 733, its
  world drops to step 1 with no views, about 9 s later the clients close
  their connections and one of them becomes the session's host, and the
  later checks of that game fail. Scratch prints (measurement only, in a
  copy, added over the runs) show the order on the host: the key's
  release in each of the four drops after it was printed, the reason in
  five, and the leave in the one run that had that print. The game's own
  session leaves (`c_class_58d20::leave`, `src/unknown_059ad0.cpp`, from its
  state 9 or 10, the two that close at once), `network_session_close`
  gives back the session's key (`network_session_release_key`,
  `XNetUnregisterKey` of its last use), the port's native networking
  then forgets the three secure associations made under that key, and on
  the next update `network_observer_channel_check_connect` finds each channel not
  connected (`XNetGetConnectStatus`) and closes it with reason 13. So the
  closes follow the game's own decision to leave; what makes the host's
  session leave there is round 277's finding (next section): the game's
  own betrayal boot, of the host's machine.

None of the other 10 runs, the 12 of round 275 or the map L run at 110 s
shows either.

### Map L: the host's drop and the seat check (2026-12-15, round 277)

The same build and test as round 276 (map L, game type 5, actions 3, 70 s
a game, three clients), with scratch prints (measurement only, in copies
of the tree) of the session's state changes, of `leave`, `close`, the
boots and the state 9 and 10 entries, each with its caller named from the
image, and later of every player record at a boot.

**The host's drop is the game's betrayal boot, of the host's own
machine.** In every drop the host's order was the same:
`game_engine_boot_player` (0x162d00) calls
`network_session_host_boot_member` (0x5ade0) with the host's own member,
which takes that as being booted itself: `network_session_disconnect`
(0x616b0, state 10, reason 1); on the next update the life cycle
(`c_session_state::function_06dfa0`, 0x6dfa0) calls `leave(false)`
(0x5a400), which from state 10 calls `network_session_close` (0x5a520);
round 276's chain (the key's release, the associations, the reason 13
closes) follows from there. In two runs the same path booted a client's
member instead, and that client's session left. The boot is the game's
answer to a betrayal: a player killed by a teammate (all four players
are on one team in these games) who presses the action button (X, action
flag 2) while dead and inside the boot's time after the death asks to
boot the betrayer's machine (`function_14d3a0`, `function_162c50`; a client's
copy sends the request to the host, `function_a9400`, and the host's
event handler 0xa5850 calls `game_engine_boot_player`, which finds the
betrayer's member by its machine address). When the betrayer is the
host's own player, that member is the host. Every function on the path is
matched to retail's bytes (`config/functions.csv`), so this is what the
console does with the same input. The test gives that input: its on-foot
part of the cycle (shots and a grenade) kills teammates, and its first
seat try (game time 720) holds X on every copy whose player has no seat,
dead or not.

| Runs (round 277) | Schedule | Runs | Pass | Seat check only | Host booted | Client booted |
| --- | --- | --- | --- | --- | --- | --- |
| first set, two or three at once | the test's own | 6 | 2 | 2 | 1 | 1 |
| the same | spread (below) | 6 | 1 | 2 | 3 | 0 |
| second set, two or three at once | the test's own | 26 | 11 | 11 | 3 | 1 |
| the same | free vehicles, no X while dead (below) | 6 | 0 | 6 | 0 | 0 |

All nine boots came in the second game, right after its first seat try:
the two printed with the player records were at game time 731 and 732,
11 and 12 ticks (0.37 and 0.40 s) after the try at 720, where round 276
timed the drop at 0.2 to 0.4 s. The records show both ways round. In one
run two clients' players were dead with the host's player as their
betrayer, and their copies' requests made the host boot its own machine
(the call came from the request's handler, 0xa5850). In another the
host's own player was dead with a client's player as its betrayer, and
the host's own input loop (`function_14d3a0`) booted that client's
machine. The boots came in bunches (5 in the first set's 12 runs, none
in the second set's first 20 with the test's own schedule, 4 in its last
6), so whether a betrayal and a dead victim's press fall together
depends on the fight's course and the load; the six runs with no X while
dead had no boot, which agrees but is no proof by itself. Each copy runs
in its own folder (its preferences with it), deleted after each run, so
nothing carries from one run to the next.

**The seat check measures the schedule.** A spread schedule (scratch, in
a copy of the test: at each try player i goes to vehicle (i + t) mod 5,
t the try's place in its window, so no two seatless players stand at one
vehicle) did not help: of its three runs without a boot, two failed the
check. A second scratch schedule (only vehicles no player rides, within 3
of their first places, one player to a vehicle, and no X while dead)
failed it in 6 of 6. Nearly every missing player was put beside vehicles
several times and lived on (the host's lines: placements, then the next
frame's players). With the test's own schedule, 17 of the 18 misses in
runs without a boot were clients' players, and the lines show why:

- two of the five vehicles start raised (near z 5.1) and do not move when
  ridden (one rider went 0.03 across in 166 samples); a placement beside
  them was followed by another try 229 times in 269 (85 %), against 197
  in 523 (38 %) beside the three low ones, so their seats are seldom
  reached from the places the schedule uses;
- in the second window the low vehicles are mostly ridden by the players
  seated in the first one or were driven off (to the shore, z below
  -2.5, where a player put beside one dies; the host's own player once),
  which leaves a seatless player the raised two; the second scratch
  schedule, which kept to free vehicles near their first places, used
  them almost only (206 of its 254 placements) and so failed every run.

So the check fails on where the schedule puts the players and which
vehicles are left to them; none of the misses points at the port's
networking or the game source. A check that measures the game would put
each seatless living player beside a free low vehicle near its first
place (or beside a raised one from the side its seat is entered), one
player to a vehicle; press X only while its own copy's player is alive
and beside that vehicle (which also stops the betrayal boot); and count a
miss only for a try that met all of these. These are lane 14's to take
or leave (its test).

### Map L: no X while dead, and why the first game has no boot (2026-12-16, round 278)

Lane 14's test does not yet hold back X while its copy's player is dead,
so this round put that one change in scratch copies of the test (every
other part of its schedule as it is) and ran it beside the test's own
schedule: the same build as round 277 (-O2, every type check, round 274's
four held patches), map L, game type 5, actions 3, 70 s a game, three
clients, three runs at once, with scratch prints (measurement only, in
the roots' copies) of the dead player's branch of the input loop
(`function_14d3a0`), of each betrayer the host records
(`function_162bf0`) and of each boot.

| Runs (round 278) | Runs | Pass | Seat check only | Host booted | Client booted | Boot presses |
| --- | --- | --- | --- | --- | --- | --- |
| the test's own schedule | 10 | 1 | 5 | 3 | 1 | 19 |
| no X while the copy's player is dead | 22 | 8 | 14 | 0 | 0 | 0 |

**No X while dead ends the drop.** In the 22 runs the boot window opened
16 times on a dead victim's copy (all in the second game) and no copy
pressed X in it, so there was no boot and no check failed but the seat
check. With the test's own schedule 4 of 10 runs lost a machine the way
round 277 found. The seat check fails more often without X while dead (a
dead player at a try is not seated), which is the schedule's matter
(round 277, above).

**Why the first game has no boot: the window never opens there.** Over
the 32 runs the host recorded 46 team kills in the first game and 52 in
the second. The boot window (`function_162c50`) opens on the victim's own
copy only when the victim has no unit and the betrayer's record is
active (its byte at +0xc4, four bytes after its team), not local there,
and without flag 2. In the 8 runs with the betrayer's record printed,
13 victims of the first game had the betrayer recorded and no unit, and
the betrayer's byte at +0xc4 was 0 on every one of their copies for as
long as they were dead; in the second game it was 1 for 5 of 14, and
those 5 and no others opened the window. Of all 32 runs, no window opened
in a first game (0 of 46 kills) and 23 opened in a second (of 52). What
sets that byte, and why only in the second game, round 279 traced (the
next section): a console's third team kill.

**The console's boot count is not the reason.** The gate after the window
(`function_2259f0`) allows a boot while the console's decaying count
(`global_preferences_globals`, raised by `function_2259a0` at each boot
press) is at most the network configuration's limit, 2; the count goes
down by one an hour (3,600,000 ms). Every copy runs with fresh
preferences, so the count was 0 at the start of each game in every copy;
the presses raised it to 1, 2 and 3, and from 3 the gate stayed shut (45
printed states with the window open and the gate shut). So each copy can
ask for at most three boots, all of them in the second game here.

### Map L: what opens the boot window (2026-12-16, round 279)

Round 278 found that the boot window opens on a victim's copy only when
the betrayer's player record has its byte at +0xc4 set, and that the
byte was never set in a first game. The game's source says what sets it:
it is the betrayer's own console that marks its player after a third
team kill, and the mark reaches every copy through the session.

1. **A team kill is counted on the betrayer's own console.** On the host,
   `function_1ea770` (`src/unknown_1e9700.cpp`) calls `function_225880`
   for a friendly kill whose killer is local there; on a client,
   `function_1e9ad0` does the same for each betrayal the host's
   statistics packet adds to a local player (column 5; column 8 calls
   `function_225910`).
2. **The console's decaying level** (`src/unknown_225700.cpp`, kept in
   the console's preferences): `function_225880` adds 1; at 2.9999 or
   more (the network configuration's threshold, `src/unknown_0662e0.cpp`)
   it sets the player slot's flag at +0x46c and sends the slot's profile
   record again (`function_18fe9e`, `src/unknown_190001.cpp`), whose byte
   +0x80 is that flag. So the third team kill sets it. `function_225910`
   adds 0.5 and truncates, which leaves a whole level as it was.
   `function_225730`, from the game loop, takes 1 off every 600,000 ms
   (10 minutes) and clears the flag below the threshold.
3. **The session** (`network_session_interface_update_session`,
   `src/unknown_054fe0.cpp`): the host copies each player's requested
   byte +0x80 into the properties it holds.
4. **The game**: the host's simulation watcher (`function_83610`,
   `src/unknown_083a40.cpp`) sees a player's configuration differ and
   sends a configuration update; each copy applies it
   (`function_854c0`, then `function_14be90`, `src/unknown_14b560.cpp`),
   which writes the configuration at +0x44 of the player record: its
   byte +0x80 is the record's +0xc4. A game that starts takes the
   configurations the session holds then.
5. `function_162c50` opens the window on the victim's copy while that
   byte is set.

**Why the first game has none: no console reached three team kills in
it.** Round 278's 32 runs, read again: of the 98 team kills the host
recorded, the window opened for every one whose betrayer's console had
made its third team kill (in the run, both games counted) by then, or
made it while the victim was still dead (5, each at the same game time
as the third), and for no
other: 98 of 98 as the rule says. The most any console made in a first
game was 2 (46 first-game kills, 0 windows); in the second game 23 of 52
opened. Each copy runs with fresh preferences, so every console's level
is 0 when a run starts, and a 70 s game seldom has three team kills by one
player. The port runs this as the game's source has it; nothing here is
the port's.

**Six more runs with a print at each step** (round 279: map L, four
consoles, 70 s games, no X while dead; the prints were in a scratch copy
of the source, not in the tree). The consoles counted 17 team kills
between them. Three consoles reached level 3, and those three alone set
the flag. Each time, the host's session copied the byte. Every copy
changed that player's record byte +0xc4 from 0 to 1 during the game, in
the code that applies a configuration update (`function_854c0`). Six
windows opened, every one naming one of those three players. One of the
three made all three of its team kills in a first game, and the windows
opened in that game. So the first game has nothing of its own: it
seldom has three team kills by one player. Once set, the byte stays for
the run: the next game started with it already set on every copy. One
run passed; the other five failed only the seat check (a copy's own
player takes a seat with the X button; six times in five runs), which
round 278 found fails more often without X while dead.

### Map L: lane 14's test with no X while dead (2026-12-16, round 280)

Lane 14's round 248 made its system link game test hold back X while
its copy's player is dead (then on its branch; main has it since pull
request #2163, 2026-12-16, and round 283 below ran main's).
This round ran that test as it is there (its seven files in
`port/online/` over this round's tree, nothing else of its branch) with
the same build as rounds 277 to 279 (-O2, every type check, round 274's
patches that main has not taken), map L, game type 5, actions 3, 70 s a
game, three clients, one run at a time, with round 278's scratch prints
in the root's copy of the source only.

| Runs (round 280) | Runs | Pass | Seat check only | Team kills (1st / 2nd game) | Boot windows | X while dead | Boot presses | Boots |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| lane 14's test, no X while dead | 12 | 10 | 2 | 13 / 16 | 2 | 0 | 0 | 0 |

**No boot in 12 runs.** The boot window opened twice, each on a victim's
copy in a second game, naming a console that had just made its third
team kill of the run: round 279's rule, 2 windows of 2, and no console
made a third without a window. No copy pressed X while its player was
dead, so neither window led to a boot press, and no machine dropped.
The most team kills one console made in a run was 3 in 2 runs, 2 in 5
and 1 in 5. The two failing runs failed only the seat check (a copy's own
player takes a seat with its gamepad; the host's copy once, a client's
once), against 14 of 22 in round 278's scratch copies.

### Map L: main's test (2026-12-16, round 283)

Main took lane 14's test with pull request #2163: no X while the copy's
player is dead, and round 250's count of the betrayal boot's requests and
windows on each copy (a request fails the test). This round ran main's
test as it is in the tree, with the build of rounds 277 to 280 (-O2,
every type check, round 274's patches that main has not taken), map L,
game type 5, actions 3, 70 s a game, three clients, one run at a time,
and no scratch prints (the test counts the boot's requests itself).

The first three tries failed on every copy at the map's first ticks (a
fourth I stopped): a read through a null pointer in `function_31c100`,
the first physics step's stop (stop 8 above: `g_484b38` not set).
Rounds 272 to 280's roots took a scratch copy of that file that sets the
global from round 272's root, which round 282's clean-up deleted.
`link.py --stand-in g_484b38` points the global at a zero-filled record
of its own (`link/stand_ins.cpp`), and with it every run went on.

| Runs (round 283) | Runs | Pass | Failing checks | Boot windows (runs) | Boot requests | Boots |
| --- | --- | --- | --- | --- | --- | --- |
| main's test, `--stand-in g_484b38` | 10 | 10 | 0 | 6 (2) | 0 | 0 |

**Ten of ten passed**, every check on every copy: 54 on each client's
copy (53 on one client's in one run, where one check did not apply), 49
on the host's and 3 on the menu's. The seat check failed in none, where
round 280's failed in 2 runs of 12. The boot window opened 6 times, in 2
runs, 3 at once in each: in the run's first game, on three copies within
two ticks of each other (game time 640 to 642), and not on the fourth.
Round 280 saw the window only in second games. No copy pressed X while
its player was dead, so no window led to a request (0 on every copy) and
no machine dropped.

## Waits on plain memory

`cache_copy_buffer_reclaim` (`src/unknown_213d20.cpp`) waits for another
thread: `while (g_55b4f0.buffer)`, and in it `if (g_55b4f0.done)`. The
console's code reads both on every turn. Nothing in the loop changes `done`
and it is not `volatile`, so clang's optimiser reads it once, ahead of the
loop: every optimised build of the game hung there when the first level's
textures were given back (two runs of two at -O2, 2026-12-15); an
unoptimised one reads it again and goes on.

`msvc.h` declares such a function ahead of the game's own declaration with
`PORT_WAITS`, the attribute that keeps clang from optimising it, and the
definition takes it over; the game's source stays as it is.
`probe.py --waits` looks for the others: it has clang write each file's
intermediate code before its optimiser runs and lists each loop that calls
nothing that may write memory, whose end depends on memory it only reads,
none of it volatile. Over the 1,828 files there are two: this one, and
`function_68e20` (`src/unknown_067e10.cpp:1815`), where the console's loop
would not end either (an empty last view leaves the count as it is). The
check exits 1 for one that neither `msvc.h` nor its own short list has, so
a new one shows when it comes in.

**`--waits` and lane 7's `link.py --loops` stay two tools.** They look at
the same kind of loop from the two ends of a build, and neither can do the
other's part, so there is no third tool that joins them:

| | `probe.py --waits` | `link.py --loops` (`port/link/loops.py`) |
| --- | --- | --- |
| What it reads | the source: clang's intermediate code of each game file, before the optimiser runs | the link's objects: the machine code a build's compiler made |
| What it answers | which loops the source writes as waits on plain memory, whatever any optimiser later does with them | what one build did with each loop: a wait that still reads its memory (`wait`), or one whose read was folded or that was written endless (`endless`) |
| What it needs | clang and LLVM's `opt`; one file at a time, no link | a link (`--loops`, or any `--game-opt` build); the build's own options decide the rows |
| What it is for | keeping `msvc.h`'s `PORT_WAITS` list whole: it exits 1 for a wait the list lacks | seeing a hang without a run, and with `--compare` the waits a new compiler option made endless |
| What it leaves out | loops with a call that may write memory, a volatile or atomic access, or a store their reads could see (locals are in registers and small functions expanded first) | loops with a call, over 40 instructions or with indirect jumps |

So a new wait in the game's source shows first in `--waits` (any build,
before a link), and an optimiser that folds a read shows in `--loops`
(only in the build that has it). Lane 7 keeps `--loops` and `loops.py` in
`port/link/`; this file keeps `--waits` in `probe.py`.

## The two files clang used to reject

Until 2026-12-12 two game files used a form that Microsoft's compiler
accepts and the C++ standard does not, and clang stopped on each in every
mode. For one round the port answered both from the compile side; then the
game's own lines changed (the maintainer's change, approved by the user;
the console build's full check lost no function), and the answers came
out again (2026-12-12, after the probe
showed that no file needed them any more). Today no file needs more than
the flags in "The compiler", and nothing in `compat/` is there for one file.

| File and line | The form | The game's line now | The port's answer while it was needed |
| --- | --- | --- | --- |
| `src/unknown_2d7aa0.cpp:27` and `:59` | a `FILE *` compared with 0 by `>` (`if (file > 0 && owns_file)`): an error in C++ for clang and GCC alike, which no warning setting reaches | `if ((unsigned long)file > 0 && owns_file)`, which every compiler reads, GCC included | `-Xclang -fdebugger-support`, a clang front-end option that accepts a pointer compared with an integer |
| `src/unknown_12a1b0.cpp:2483`-`2485` (`:2473`-`2475` before) | three functions declared `inline` after their non-inline definitions, so that Microsoft's compiler expands one of them where retail does: an error for clang that no option turns off | the three lines are left out for clang (`#ifndef __clang__`) | `compat/late_inline.h`, which declared the three `inline` before the file's first line |

What the change made, measured with the probe (msvc-elf, -O0 and -O1):
with the answers left out every file still compiled, and every object but
one was byte for byte the same with and without them. The one,
`unknown_12a1b0.o`, now keeps the three functions as ordinary definitions
(with the header they were inline: weak copies at -O0, and at -O1 one of
them was left out). No other game file names them. `unknown_2d7aa0.o` is
the same either way, and the game's cast gives the unsigned comparison
that the option gave the pointer: at -O1 the object is byte for byte the
one the old line made with the option, and at -O0 only the comparison's
form differs (the field loaded into a register, then `cmp` and `jbe`,
where it was `cmp` with memory and `jbe`). GCC now reads `unknown_2d7aa0.cpp` too
(with the asm blocks stripped). The runtime test checks the game's form
in every build (`probe.py --runtime`): a pointer in the upper half of the
address space, where a 32-bit program's memory can be, must still count
as set, or the writer would leave its file open.

If a game file ever has one of the two forms again, the probe shows it as
"Microsoft language rule"; the answers above are where to start, and the
console build stays the judge of what the game's source may contain.

## What is left outside the platform layer

- Nothing in the compiler layer stops the port's compiler: clang with
  Microsoft's layout reads every game file (see "Current numbers"). GCC's
  own failures (the table above) stay; it is a measuring compiler.
- `src/unknown_215720.cpp` calls `memset` and includes only `<xtl.h>`: the
  platform layer's `xtl.h` includes `<string.h>` for it (as do
  `src/files.cpp` and `src/unknown_07a8a0.cpp`).
- The two host differences the port leaves as they are (the math
  functions' last bits and the x87 precision): "Host differences". The
  third, the order of equal elements in a sort, is answered: "The sort".
- A Windows build: the compiler layer and the runtime are ready for it
  (every file compiles to COFF objects, and the compiler layer's runtime
  test and thirteen of the runtime's test programs run as Windows programs).
  Every runtime file but the Linux event-device backend builds for
  Windows from the same source as on Linux, with a small host layer
  (`runtime/host_windows.c`) under it, and the 46 console library calls
  whose name a Windows system library also exports (41 in
  `kernel32.dll`, 5 in `ws2_32.dll`) come from the port's own objects and
  never from the system library (see "On Windows: the runtime's own names"
  in [runtime/README.md](runtime/README.md)). The runtime has a gamepad
  backend on the host's own gamepads there (the system's gamepad library,
  loaded at run time), and its host layer carries the sound device's, the
  library's and the graphics device's host files unchanged. Since lane 4's
  graphics files for Windows landed (2026-12-14) the whole game links with
  nothing missing and runs under Wine on main's own files, presenting the
  same frames as the Linux build (see "Linking"), and lane 7's
  `port/link.py --windows` links and runs it as the probe's
  `--windows-link` does (the start-up is the runtime's own since
  2026-12-13; a run with the game's data on `d:` behaves as the Linux
  build's). What it still lacks: a sound output through a Windows sound
  service, a run with a real gamepad (this host has
  none; the backend is tested against a stand-in library and against
  Wine's own with no gamepad), and a run on Windows with Microsoft's own
  DLLs rather than Wine's. That run should check what Wine cannot show:
  what Microsoft's DLLs and Windows do with the start-up's requests (the
  arguments made only when asked, `ucrtbase.dll`'s `abort` with the
  setting, a sleep under the 1 ms timer period; under Wine the start-up's
  calls are traced and must be the list in `runtime/test.py`, and
  `ucrtbase.dll` holds the abort setting, since 2026-12-14), and
  Windows's own delivery of Ctrl+C, Ctrl+Break and the console's closing
  to the start-up's handler (under Wine a terminal that goes away ends
  the program by the host's hang-up signal, with no console event:
  measured 2026-12-14) ([runtime/README.md](runtime/README.md) lists
  each).

## The tests

Each folder has its own. None opens a window on the display, and none needs
the game's files. They can run at the same time, but for the ones that run
under Wine with a window or with the game's network ports (the window's with
`--wine`, the PC check's), which want no other Wine program beside them.

| Command (from the checkout's root) | What it tests |
| --- | --- |
| `python3 port/probe.py` | which game files the port's compilers read ("Running the probe") |
| `python3 port/runtime/test.py` | the system services on Linux; with `--windows --wine` as Windows programs |
| `python3 port/runtime/linux/test.py` | the check of a Linux PC and the start file there, in each shell the host has |
| `python3 port/runtime/pc_check.py --test` | the check program for a real Windows PC, under Wine, with faults put in |
| `python3 port/platform/test.py` | the sizes and places of the platform layer's records, in each form the builds read the headers in (the compiler checks them, nothing is run: a second or two; lane 14's round 271) |
| `python3 port/graphics/test.py` | the graphics device, on the software path and on Vulkan |
| `python3 port/sound/test.py` | the sound device and the host's outputs |
| `python3 port/library/test.py`, `python3 port/link/library_windows_test.py` | the other library calls, on Linux and as Windows programs |
| `python3 port/online/build_test.py` | networking, the online service's stand-in and voice; `--native`, `--windows --wine` |
| `python3 port/window/test.py` | the window; with `--wine` the Windows window too |
| `python3 port/link/link_test.py` | the link |
| `python3 port/play/test.py`, `port/winplay/test.py`, `port/menus/test.py`, `port/speed/test.py` | the run harnesses' own scripts |
| `python3 port/longrun/test.py`, `port/longrun/evening_test.py` | the graphics device's counters across the end of their 32 bits, one to three minutes; the program that plays an evening, some seconds |

`python3 port/menus/run.py` is not among them: it plays the menus on your own
copy of the game's files. Since lane 14's round 271 its status 1 means that a
path did not go as its script is written. Its tables under `build/menus/` are
one file a path; `summary.txt` there is only made from them, a line for each
path whose table is in the folder, so go by the path's own table.

## What only a Windows PC can show

The Windows build has run only under Wine. Rounds 299 to 304 listed 23
things that need a real PC. Round 305 sorted them: a program looks at what
a program can see, and the rest is a list for a person, a line for each.
Round 306 added two to the second list, 24 and 25. Round 307 went through
all 25 again and gave the program what else it can see: items 8 and 15 are
its own now, and it names those of 9, 16, 17, 21 and 22 that have nothing
to show on the PC it runs on. Round 308 made 23 shorter, since a second copy
on the same folder now ends with a word, and added 26. Round 309 gave the
program the runtime's own hold on the fixed memory (item 1), and added 27.
Round 310 changed 7 and 20 and added 28 and 29. What the new start asks of
Windows, call by call, with what no document says, is in `runtime/README.md`,
"The fixed places".

    python3 port/runtime/pc_check.py FOLDER

puts `check-pc.exe` and `by-hand.txt` into a folder, best the one that
`port/window/demo.py --windows-folder` made, beside `play.cmd`. On the PC
the player starts `check-pc.exe` with a double click, or drags the folder
that holds the game's maps folder onto it. It takes about half a
minute, says in plain words what passed and what did not, and leaves the same words
in `pc-check.txt` beside itself: the one file to send. That file holds no
user's or computer's name, no address, no folder and nothing out of the
game's files (`port/runtime/windows/pc_check.c` says how that is kept).
Beside `play.cmd` its last words on the screen say how to go on: the
folder to drag onto `play.cmd`, and the keys for the title and the first
screens. Started again after a game, it also says how that game went.
`pc_check.py --test` builds the program for both C libraries and runs it
under Wine with faults put in.

### What the check looks at by itself

| Item | What it looks at |
| --- | --- |
| 1. The game's fixed memory, and its start | A 64-bit Windows, and ten starts in which 0x80060000 to 0x84000000 and 0xf3140000 to 0xf4000000 are the game's, had as the game has them: where something sits there first the program starts again by itself (round 309). It says in how many of the ten that was needed, how often at most, and by what; and what sits there when no start helped. The game's own program is started three times for its look at the folder of the game's files (`HALO2_PORT_DATA_CHECK`), which ends before the game begins: whether Windows, a scanner or the PC's owner lets it start, whether it is whole, and how long it takes |
| The last game | By the lines of `log.txt` and `window.txt`: whether it began, opened its window, met a fault, was drawn by the processor or a card, lost the sound device, since round 308 whether a disk ran full, a folder could not be written to or a disk went away, and since round 309 whether it had to start again for its fixed memory, or never got it. No word of theirs is given |
| 2. A folder with other letters | A folder with a space and the letters of three languages in its name, made and listed again. Before Windows 10 version 1903 only the letters of the system's own code page work, and it says so |
| 3. A protected folder | The drives' folder can be written to. Under `Program Files` it cannot, nor in the user's own folders while Windows's protection against ransomware is on; the text says where to put the game, or what to allow |
| 4. A memory stick | The kind of drive and file system, how finely it keeps a file's time, the room left, a file replaced and deleted while it is open, that no second name (`port~`, eight digits, `.old`) stays, and that earlier games left no half-written file in `drives` |
| 5. Virus scanners | 200 small files written, renamed and deleted, and the slowest of them (one held for up to 71 ms at a time is tried again, one held longer fails the call); the game's program there, whole, and not marked as downloaded. Run from Windows's temporary folder, as from inside a ZIP file, the check says to unpack the whole file first |
| 6. Keeping time | 200 waits of a millisecond, as they are and in a program whose window nobody sees (Windows 11 may make those longer); a battery, and its saver |
| 8. Ctrl+C | Pressed in a text window of the check's own, it ends a program with the port's handler, which first puts its things away |
| 9. A gamepad | How many the system's library finds, whether each takes a request to its motors (of no strength), and a low battery |
| 10. A synced folder | Files of the maps folder that are on the net until they are opened; whether each file can be opened. No byte of them is read. The check also says when a disc image or another file was given, when the maps folder is one folder further in, when it has no map file, an empty one or no fonts, and when the game's own folder is a synced one (its saves and copies would all be sent to the net) |
| 11, 12. The sound device | Whether one opens, whether another program has it to itself, and whether half a second of silence plays at the right pace |
| 13. The microphone | Whether Windows's privacy settings let programs use one. It is counted, never opened |
| 14. A packet nobody takes, and the firewall | Packets to a copy that has gone do not disturb the socket. This and item 15 stay inside the PC, so the firewall does not ask. Whether the firewall has a rule for the game's program, and which way it goes |
| 15. Two copies on one PC | A second socket on a port is refused, and the game's seven ports are free |
| 16. A virtual machine or a tunnel | Whether the network the game would use is of a home network's kind, how many the PC is on at once, and whether the way out is a tunnel |
| 17, 21. The displays | Their number, sizes and scales, and whether this is a remote desktop |
| 22. Other keyboards | Whether a layout has signs behind the right alt key, or writes in a window of its own |
| 23. Two copies on one drives folder | Two processes take turns at the lock; one ended in the middle lets the other go on; no `port~saves.lock` stays |
| The graphics card | Whether a 32-bit program gets a graphics card to draw with, or only the processor |

### What a person looks at

The numbers are the same. Each line says what to do, then what should
happen. The last line of `pc-check.txt` names the items that have nothing
to show on that PC, such as the one on two displays where only one is.

- **1. The game itself.** Start the game twice with play.cmd. Its window opens with a picture each time.
- **2. A folder with other letters.** Put the game's folder under one with a space and letters outside English in its name, play, save and start again. The profile and the save are there.
- **4. A memory stick.** Play from a stick (FAT32 or exFAT) and start a second time. The second start is quicker than the first. Then run check-pc.exe from the stick: it finds no half-written file.
- **5. The download check.** Start play.cmd after bringing the folder to the PC by a download. If Windows asks, "More info" and "Run anyway" start the game, and nothing asks at the next start.
- **6. The window covered.** Cover the game's window with another one for a minute while it plays (Windows 11 above all). The sound goes on evenly, and the game has not slowed down.
- **7. A click in the text window.** Click into the text window behind the game, so that words there are selected. The game goes on, and what it says there comes once a key is pressed in that window. (Until round 310 the game could stand still.)
- **9. A real gamepad.** Play with it, let it rumble, and end the game while it does, once by closing the window and once with Ctrl+C; also pull it out and put it back. Every button does what it should, the motors stop each time, and the pad works again.
- **10. A synced folder.** Give the game its files from a synced folder. It plays, with waits the first time a file is needed and none the second time.
- **11. The headset pulled out.** While the game plays, pull the headset out and put it back, switch a wireless one off and on, change the default device in Windows's sound settings, and once start the game with no device at all. The sound comes back within about two seconds on the new device, without a restart. The music plays from the title screen on, and after the PC slept in the middle of a spoken line the line goes on where it was.
- **12. A device another program has.** Play music with a program that takes the sound device for itself, then start the game and end the music. The game is silent at first and then sounds.
- **13. The microphone switched off.** Switch the microphone off for programs in Windows's privacy settings during a network game, then on again. The game goes on, and the others hear you again.
- **14. The firewall and a copy that goes.** At the first system link game allow it on private networks; then end one of three copies in the middle of a game, once by its window and once by its network cable. The others see each other's games, their game goes on, and they can join a new one without a restart.
- **16. A virtual machine or a tunnel.** If the check says that the PC is on more than one network, start a system link game. A console or a PC on your own network finds it.
- **17. Two displays.** With two, drag the window from one to the other, then unplug the second while the game is in full screen there, and leave full screen. The window keeps its size to the eye and stays sharp, and it is on the display that is left.
- **18. The title bar held.** Hold the title bar with the mouse, drag a border, and leave the window's menu open, half a minute each, in a level, while one loads and in a system link game. The picture, the sound and the other players go on, and no key or button stays held. (If not, HALO2_PORT_WINDOW_THREAD=0 brings back the old way, in which the game stops until the button is up.)
- **19. The screen locked, the PC asleep.** Lock and unlock the screen, then put the PC to sleep and wake it. The picture and the sound go on, the pointer is the window's again, and no key or button stays held.
- **20. The PC shut down.** Shut the PC down while the game runs, once right after a save. Windows does not ask about a program that does not answer, and the last save is whole.
- **21. A remote desktop.** If you play through one, or in a virtual machine that shares the mouse: the mouse turns the view, as far as the pointer can go in the window.
- **22. Other keyboards.** If the check names this item, press the right alt key of the German or French layout, or type with the Japanese, Chinese or Korean one. The left stick is not pressed, and no window for entering text opens over the game.
- **23. Two copies on one folder.** While the game runs, start play.cmd of the same folder once more. The second one says that the game runs already and does not start, and the first goes on.
- **24. A maximised window.** Maximise the game's window, press F11 for full screen and F11 again, then click the button that makes the window smaller. It comes back from full screen maximised, the smaller window has the size and place it had before, and the mouse still turns the view.
- **25. The way to the first menu.** Give the ZIP file to someone who has not seen the game's port, with nothing else said, and watch: unpacking, check-pc.exe, play.cmd, the title (Escape), a new profile and its name, the main menu. They get there with the folder's own words alone. Write down each place where they stopped or asked.
- **26. The disk pulled out.** Put your copy of the game on a USB stick, start the game with it, pull the stick out at the main menu, then start a new campaign. The game says that it has problems reading the disc and goes back to its menu, and the text window behind it says the true reason: the folder is no longer there. Put the stick back and start the game again: the campaign starts.
- **27. A program that draws over games.** If you use one (an overlay with the frame rate, a chat window over the game, a screen recorder), start the game five times with it running. The window opens each time. If it does not, the text window names what sits in the game's memory: write that name down.
- **28. The end in the middle of a save.** Let the game save, and close its window at that moment; then the same with the text window's own close button. At the next start the save is there each time, and the game had gone within a few seconds.
- **29. The game's language.** If Windows speaks French, German, Spanish, Italian, Japanese, Korean, Chinese or Portuguese to you, start the game. It speaks the same one, as far as your copy has it.

## The sort

The game sorts with the C library's `qsort` (13 calls in 11 files). The
port gives it one sort on every host: `port_qsort` in the runtime, which
`compat/stdlib.h` names for the game's `qsort` by an assembler label, as
`stdio.h` does for `fopen` (made 2026-12-12; the proposal recorded here
before was taken). No game line changes, and host code keeps the host's
own `qsort`.

**Why.** The C standard leaves the order of elements that compare equal to
the library, and the libraries differ. This host's `qsort` (glibc 2.39)
keeps equal elements in their first order (10,000 of 10,000 random
arrays). Wine's `msvcrt.dll`, a Windows C library, run the same way, keeps
it in 455 of the 10,000, and sorts the lobby case below as 1 4 3 7 5 6 2 0
where this host gives 1 3 4 7 0 2 5 6 (Wine's library is Wine's own code,
not Microsoft's, whose order is not known here either). Either can change
with a library version. So a Linux and a Windows build of the port, or two
builds with different library versions, would show a team's players in
different orders. Several of the game's sorts have equal elements, and a
player sees the order of some:

| Call | Equal elements | What their order decides | A player could notice |
| --- | --- | --- | --- |
| `session_lobby_screen.cpp:353` (team only) | players on one team | the order of a team's players in the lobby | yes: names within a team listed in another order |
| `unknown_250155.cpp:1788`, `:1792`, `:1796` (team and value, team, value) | players on one team with one value | the order of the matchmaking lobby's player list | yes, as above |
| `unknown_234c64.cpp:1129` (depth within 0.001, then layer, then type) | screens at one depth, layer and type; the tolerance also makes the order not transitive | the order screens are drawn in | only if two such screens overlap |
| `unknown_24c7c1.cpp:694` (HUD messages, 4 a player: active, time, sequence) | an active and an inactive message are ordered by time, the other way round only by `active`: not a consistent order | which messages come before the first inactive one, where drawing stops | possibly: a message shown or not |
| `unknown_096ed0.cpp:543` (network priority, up to 2,000 entries) | entries of equal priority | which entries fill a packet's bit budget first (the first 256) | no direct sign; which objects update first when bandwidth is short |
| `unknown_26b230.cpp:2116` (AI prop candidates; never 0, 1 for equal) | equal priority | which props a group of AI considers (the first 50) | no: AI choices, not told from normal variety |
| `unknown_264330.cpp:1865` (AI tracking; never 0, -1 for equal) | equal priority | which 8 props an actor tracks when it has more | no, as above |
| `unknown_272b70.cpp:2187` (vehicle load: busy, distance) | equal distances (rare for floats) | which actor takes a seat first | no |
| `unknown_19c1d0.cpp:921` (a level field) | levels with equal values | the order of a level list | only if two levels share the value in the map data |
| `unknown_1a58b0.cpp:1999` (score, ..., identifier) | none: the identifier decides last | | no |
| `unknown_138180.cpp:245` (controller index) | none: the indices are distinct | | no |

**The order.** The port's sort is stable: elements that compare equal
keep the order they had in the array. For the lobby and the matchmaking
lobby, a team's players stay in the order the list had before sorting.
The compare function is always called with the element that was earlier
in the array first, so the two compare functions that never return 0
decide the order of equal elements themselves, the same way on every
host: the one that answers -1 keeps their order, the one that answers 1
reverses it. For the HUD messages and the screens, whose compare
functions are not consistent orders, the result is fixed by the algorithm
and is the same on every host.

**The original console's order for equal entries is not reproduced.**
Matching it would need the console library's sort, which is not read:
libraries are replaced, never decompiled. If the console's sort is not
stable (few libraries' are), the console lists equal entries in another
order than the port does: players within a team in the lobby lists, HUD
messages of equal rank, and the other cases in the table. Nothing else
differs: entries that compare unequal are ordered alike by any sort. If
the console's order is ever wanted, it can be observed instead of read:
the lobby's order of eight players on two teams, as a console shows it,
tells whether its sort keeps equal elements in order for that case.

**How.** A merge sort (`compat/msvc_runtime.c`): runs of up to 8 elements
are sorted by insertion, and two sorted halves are merged by copying the
left half aside and taking the left element at each step unless the
compare function says the right one comes first. The room for half the
array is on the stack up to 2 KB (the lobby's and the HUD's few elements
always fit), from `malloc` above that (the network priority list, up to
2,000 entries), and if `malloc` fails the insertion sort does the whole
array, which needs no room and is stable too. A compare function that is
not a consistent order cannot make it lose or repeat an element or write
outside the array: every step swaps two neighbours or copies each element
of two halves once, and every loop is bounded by the counts. A host's
library need not promise that (the C standard leaves such a compare
undefined).

**Measured.** The runtime test (`probe.py --runtime`) sorts through the
game's own declaration, in every build: GCC, clang for the linux target
and for msvc-elf, and as a Windows program under Wine. Its checks:

- the lobby case (players 0 to 7 in join order on teams 1 0 1 0 0 1 1 0,
  sorted by team) gives 1 3 4 7 0 2 5 6;
- 10,000 random arrays with 4 keys (9,000 of 2 to 39 elements, 1,000 of
  up to 2,000): all sorted, equal elements in their first order in all,
  every element there once, and nothing written outside the array (guard
  zones before and after it);
- the compare that answers -1 for equal elements keeps their first order
  in 10,000 of 10,000 arrays, and the one that answers 1 reverses it
  exactly in 10,000 of 10,000;
- a compare that answers -1, 0 or 1 at random: every element is still
  there once and nothing outside the array is written, in 10,000 of
  10,000;
- no elements, or one: the compare function is not called;
- 40-byte elements, 100 to 600 of them (the merge's room from the heap):
  whole elements move, in a stable order; and 3-byte elements.

In the game's objects only the name changes: of the 1,824 objects that
compile today, the 11 that call `qsort` differ from before and now call
`port_qsort`; the other 1,813 are byte for byte the same (msvc-elf at -O0
and -O1; the COFF objects but for their time stamps).

`probe.py --host-differences` still measures the host's own `qsort`
(`compat/host_differences_test.c`), as the record of why the port has its
own: on this host, the lobby case 1 3 4 7 0 2 5 6 (a plain quicksort
gives 3 4 7 1 6 0 2 5), equal elements kept in their first order in
10,000 of 10,000 arrays, 0 arrays changed with the -1 compare and 9,688
with the 1 compare. Wine's `msvcrt.dll` (a scratch Windows program,
2026-12-12): 455 of 10,000 kept, and 9,670 and 7,503 changed.

## Host differences

Two host behaviours differ from the console's, or could, and are left as
the host's C library has them; `probe.py --host-differences` runs a short
test of each (`compat/host_differences_test.c`; the numbers below are this
host's, glibc 2.39 on 32-bit x86, the same with GCC and clang). The
console's library code is not read for either: libraries are replaced,
never decompiled. No player could notice them (floats are kept, and a
float result changes in none of the measured cases). Revisit them only if
a network game between a Linux and a Windows build turns out to need
matching doubles. (A third, the order `qsort` leaves equal elements in,
is no longer the host's: see "The sort".)

**The math functions' last bits.** Against the host's long double
function rounded to double (11 more bits), 200,000 random arguments each:
`sin`, `cos`, `tan`, `asin`, `exp` and `pow` give another double for 0.01%
to 0.6% of arguments, by 1 unit in the last place; `acos`, `atan`,
`atan2`, `exp2`, `log` and `log10` for none. Rounded to float, as the game
keeps nearly every result, none of the 2,400,000 differs. A player could
not notice: the console's results are not known to more than that either
(its compiler expands these calls for the x87 unit), and a float result
changes only in the rare case of a double next to a float's rounding
boundary. Where it might show is between two machines that must compute
the same, a network game between a Linux and a Windows build (whose C
libraries differ), if the game's simulation relies on that. The float
functions the game calls by name are the double functions rounded
(`math.h`, above): the host's own `sinf`, `cosf` and `tanf` differ from
that in 1.2% to 1.8% of arguments, `expf`, `logf` and `powf` in under 0.07%.

**The x87 precision effect.** The game sets the x87 unit to 53-bit
precision (`_control87`), and the host's 32-bit math library computes on
that unit, so under the game's setting `exp` and `pow` return another
double for 93% and 84% of arguments (by up to 44 and 22 units in the last
place, arguments to 80 and powers to 8 of bases to 100), `asin` and `acos`
for 17% and 7.5% (1 unit), `exp2` for 51 of 200,000; `sin`, `cos`, `tan`,
`atan`, `atan2`, `log`, `log10` and the float functions do not change.
Rounded to float, no result changes. A player could not notice. A wrapper
that sets 64-bit precision around those five calls would give back the
host's own accuracy in double if a later caller needs it. A Windows build
differs again: its C library's own code, not the host's, decides how it
reacts to the precision setting.

`exp2` is not the game's own call: from -O1 on clang turns `pow(2.0, x)`
into `exp2(x)` (`unknown_050690.cpp:602`, `unknown_192b90.cpp:63`; at -O0
the objects call `pow`), and on this host the two give the same double for
all of 200,000 random arguments from -64 to 64, under either precision
(round 257's measurement). Since lane 15's round 250 the runtime has an
`exp2` for a Windows program too, whose `msvcrt.dll` has none.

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
  (its `qsort`, math functions and print) is not read from retail. Where
  the host's library behaves differently, the difference is recorded
  here, or answered by the port's own code with what it does not
  reproduce said plainly (the sort's order for equal entries).
- The compiler layer follows the same rule: it declares only names the game
  uses. Platform headers should name 16-bit text `wchar_t` (or the game's own
  types) and give every function a calling convention of its own (the
  game's default is `__fastcall`): where the game declares a function
  itself, the convention it gives it, since Microsoft's targets put the
  convention into the C name and two conventions make two names. Test them
  with `--compiler clang` as well as GCC, together (`--platform-from`).
