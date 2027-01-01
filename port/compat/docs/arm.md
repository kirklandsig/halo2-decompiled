# Another processor: ARM

For ARM the compiler reads modified copies of the game's x86 source.
For another processor, reuse the x86 assembly replacements in [source.py](../not_x86/source.py)
and [x86_in_c.h](../x86_in_c.h), and the vector operations for C in [emmintrin.h](../not_x86/emmintrin.h).
[probe.py](../../probe.py) has no RISC-V target. Add a compiler target and adapt the
[ARM link steps](../not_x86/link_arm.py). Check how the new target passes arguments and results.
A 64-bit build must preserve the game's [four-byte pointers](../not_x86/docs/arm64.md).
[same_answers.py](../not_x86/same_answers.py) shows how to compare results with the PC build.

## 64-bit ARM Linux

Use the [cross tools](../not_x86/README.md#what-it-needs) on x86 Linux. Choose the `arm64` packages.
Run these from the repository root without game files. The tests that run ARM code here use QEMU.

    python3 port/probe.py --compiler clang --target arm64-32 --objects --tag arm-check --files src/base/array_sort.cpp
    python3 port/compat/not_x86/arm64_test.py
    python3 port/runtime/arm_test.py --arm64 clock_threads memory files gamepad
    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag work
    python3 port/compat/not_x86/link_arm.py --arm64 --pc work
    python3 port/compat/not_x86/family_test.py graphics sound window link

1. The [probe](compiler.md#running-the-probe) should say `1 of 1 files compile`.
2. Check that calls between game code and host C pass at `-O0` and `-O2`.
3. Check that each [runtime family](../../runtime/README.md#another-host) passes.
4. The PC link gives the ARM link its object order and names. It runs no game code.
5. The ARM link should compile all game files and report `0 names missing`. If names are missing, check that the last PC link under `work` used `--game-opt 2`.
6. Look for `passes` and `build/port/arm64/tests/link-start.bmp`, the disc error screen.
   The window tests here cover ticks and closing. Try [the display](../../graphics/README.md#without-vulkan) on the device.

Run `readelf -hld build/port/arm64/game-arm.elf` to check for little-endian ELF64, AArch64,
the program interpreter and the libraries the handheld needs at launch. Check the host imports
with `nm -D -u build/port/arm64/game-arm.elf`. Libraries opened at run time need separate checks.

See [the full tests and empty drive run](../not_x86/docs/arm64.md#build-and-run-on-linux),
[the loader for 16 KB pages](../not_x86/docs/arm64.md#a-position-independent-start-on-64-bit-linux)
and [the separate 32-bit steps](../not_x86/README.md#the-order).

## Compiler targets

| `python3 port/probe.py --compiler clang --target` | What it is for |
| --- | --- |
| `arm` | 32-bit ARM with Microsoft's layout (`thumbv7-pc-windows-msvc`). Every size check of the game holds there. With `--objects` it makes objects for Linux on ARM, in two steps: clang's intermediate form for this target, then code for `armv7a-linux-gnueabihf`, since clang has no Microsoft layout in ELF objects for ARM |
| `arm-linux` | the host's own layout on ARM. The same files fail as on `linux` |
| `arm64-32` | 64-bit ARM code with 4-byte pointers. The first step uses the same layout as `arm`. With `--objects`, [arm64.py](../not_x86/arm64.py) turns the result into 64-bit objects. See [how game code and native C call each other](../not_x86/docs/arm64.md#how-the-two-kinds-of-code-call-each-other). On a [Mac](../../macos/README.md), `HALO2_PORT_ARM64_BIAS` names the compiler pass that adds a base address to memory accesses. No base is added when it is unset |
| `arm64` | for counting only: with pointers of 8 bytes the game's structures no longer have the sizes that its map files and its own code need |

**The game's assembly.** `not_x86/source.py` recognizes each x86 assembly block by its instructions.
It replaces most blocks with calls to C++ functions in `compat/x86_in_c.h` and the rest with
statements in `source.py` itself. For ARM targets the probe
passes clang `-ivfsoverlay` so that it reads the changed copies. `--as-written` skips this step.

`source.py` holds three lists: `CALLS`, `VOLATILE` and `KINDS`. An unknown block stops the build with its
file and line. Add its replacement to `CALLS`. Remove a line from `CALLS` if no block matches
it any more, or the build stops too. The build also stops
if a pattern in `VOLATILE` or `KINDS` no longer matches exactly once. `VOLATILE` covers access to shared
memory. `KINDS` corrects [calls that pass arguments or results differently on ARM](../not_x86/docs/finding_faults.md).
Update the pattern if the source has changed.

The replacements for `fistp` and `cvttss2si` give `0x80000000` when the result
does not fit a signed 32-bit integer. `x86_in_c_test.py` compares the replacements
with the x86 instructions. Its `ELSEWHERE` list explains the exceptions. `--arm`
also runs the replacements on 32-bit ARM.

To try the replacements in a PC build, run these commands from the repository's root:

    python3 port/compat/not_x86/source.py build/port/copies --list
    python3 port/link.py --tag copies-pc --flag=-DPORT_X86_IN_C --flag=-ivfsoverlay --flag=build/port/copies/overlay.yaml

The first lists the replacements and writes the copies and `overlay.yaml`. The second
builds `build/port/copies-pc/image-run.elf` from those copies.

**The console's roundings.** An optimized ARM build [rounds its floats where the console
did](float_rounding.md), as a PC's does. `not_x86/console_floats.py` applies the rules between the
two steps that make an object, and `float_unit_test.py --arm` checks them on both kinds of ARM.

**The vector calls.** Game files use `compat/xmmintrin.h`. For the port's own
C files on ARM, [link_arm.py](../not_x86/link_arm.py) adds `port/compat/not_x86` to the include path
and includes [x86_names.h](../not_x86/x86_names.h) for pause and floating-point control.
Its `xmmintrin.h` includes `emmintrin.h` for SSE and SSE2 calls.

**Casts of floats to integers.** C++ leaves the result undefined when the whole
number is out of range. For example, converting `-1.0` to an unsigned 32-bit
integer gives `0xffffffff` on x86 and 0 on ARM. For a signed 32-bit overflow,
x86 gives `0x80000000`. Before generating ARM code, `pc_casts` in `probe.py`
rewrites these conversions in clang's intermediate form to give the x86 results.

**Shifts of a 32-bit number.** C++ leaves the result undefined for counts below 0
or above 31. x86 uses the lowest five bits of the count. A shift by 32 leaves
the number unchanged, and a shift by -1 is a shift by 31. `pc_shifts` in
`probe.py` masks variable counts to five bits before generating ARM code.
The game's flag tests can see such counts in invalid records.

**The names.** A `__stdcall` C function is `_Name@N` on 32-bit x86, where `N`
counts argument bytes. On ARM it is `Name`. In a C++ name the letter for the
calling convention is always `A` on ARM. `symbol_names.h` gives the port's
functions the spelling the game's objects expect.

**Build flags for 32-bit ARM Linux.** The first step gives the game's records
Microsoft's layout. The second makes Linux objects. The port's own C files use
`-ffp-contract=off`, `-mfpu=vfpv3` and `-fsigned-char`. For the 64-bit build,
see [the separate steps](../not_x86/docs/arm64.md).

| Flag | Without it |
| --- | --- |
| `-fmax-type-align=1` | a float read from an address that is not a multiple of 4 can stop the program. The game keeps the state of animated objects at such addresses. On 32-bit ARM a load of one word can read them, but a load of a float or of several words cannot |
| `-ffp-contract=off` | a product and a sum can be joined into one rounding |
| `-mfpu=vfpv3`, in the second step | very small numbers become zero, and a vector load that requires 16-byte alignment can stop the program: the vector unit of 32-bit ARM is made so. The first step marks each function with a processor that has the unit, and `probe.py` takes the marks out |
| `-fno-pic` and `-mno-global-merge`, in the second step | a variable that the port's link step (`port/link/inside.py`) joins into another file's record exists twice: the file that defines it still writes its own copy, by a local name or as part of a merged block, while other files read the record. When this happens to the screen's rectangle, the menus draw nothing |
| `-mllvm -enable-load-in-loop-pre=false`, in the second step | in an optimized game a loop that waits for another thread's plain flag reads it once and never ends. A PC's build has the flag from `port/link.py`; for ARM the optimizer runs in this step |
| `-fms-volatile` | another thread can see a volatile flag before the data that was written ahead of it |
| `-D__ELF__=1`, in the first step | the headers take the game for a Windows program: its random numbers and its 16-bit text then go to the host's C library, whose characters have 32 bits |
| `-fsigned-char`, for the port's own C files | a `char` below zero is a large number |

**Alignment.** The game's files need `-fmax-type-align=1`. No misaligned access
is known in the port's own C files. `port/checks/run.py --undefined=alignment`
finds them in a game that is played ([more](../../checks/docs/odd_addresses.md)).
The port's vector loads that require an aligned address require it on x86 too.

**Memory that threads share.** An x86 shows other processors one thread's writes in
their order. On ARM the game relies on locks, ordered atomic operations and, with `-fms-volatile`,
volatile accesses to keep the order. The game's tasks announce their end through a volatile
flag, and the port's own threads use locks and atomics. `not_x86/source.py` also
changes the following accesses in its copies of the game's source.

| Place | What can go wrong on ARM | The answer |
| --- | --- | --- |
| the flag that says the game clock is active | the script thread sees the flag before the tick rate and scale are ready | `VOLATILE` makes the write to `globals->active` volatile |
| the file thread's completion flags for a map, geometry, animations and textures | the flag is seen before the size or the bytes it announces | `VOLATILE` makes the members volatile |
| the music decoder's packet status | the decoder writes into a packet that the sound's thread is still reading | `VOLATILE` makes the read of the status volatile |

Settings that each thread reads for itself and counts used only in reports need no change.
[Window tests](../../window/test.py) run the race detector and [sound tests](../../sound/test_threads.py) use a stand-in output.
The order of memory accesses with a real display and sound output on ARM still needs checking.
