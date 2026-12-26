# Another processor: ARM

The game compiles and links for 32-bit ARM Linux with its source as it was written.
[not_x86/README.md](../not_x86/README.md) has the build, the first runs in an emulator, what
they need and what comes next. Here is what makes it possible.

| `port/probe.py --compiler clang --target` | What it is for |
| --- | --- |
| `arm` | 32-bit ARM with Microsoft's layout (`thumbv7-pc-windows-msvc`). Every size check of the game holds there. With `--objects` it makes objects for Linux on ARM, in two steps: clang's intermediate form for this target, then code for `armv7a-linux-gnueabihf`, since clang has no Microsoft layout in ELF objects for ARM |
| `arm-linux` | the host's own layout on ARM. The same files fail as on `linux` |
| `arm64-32` | 64-bit ARM code whose pointers have 4 bytes, for phones that run no 32-bit program. The first step is `arm`'s; the second, which `--objects` adds, is `not_x86/arm64.py`'s. How such code and ordinary 64-bit C call each other is in [not_x86/README.md](../not_x86/README.md). On a Mac `HALO2_PORT_ARM64_BIAS` names a compiler pass that adds a base wherever memory is reached ([../macos](../../macos/README.md)); unset, nothing is added |
| `arm64` | for counting only: with pointers of 8 bytes the game's structures no longer have the sizes that its map files and its own code need |

**The game's assembly.** Its source has x86 instructions at 131 places in 86 files. `x86_in_c.h` has a C body for each
kind of block, and `not_x86/source.py` puts the call of the body in the block's place, which it knows by its
instructions and not by any name, in a copy that the compiler reads instead of the source's file (clang's
`-ivfsoverlay`); the probe does this by itself for its ARM targets. The repository's source does not change. A block
that the program has no call for stops the build with the file and the line, so a new one is never missed. The same
holds for the passages that `source.py` corrects by a pattern (its lists `VOLATILE` and `KINDS`): when a change of the
source gives one another form, the ARM build stops, names it, and the pattern has to follow. `--as-written` leaves the
copies out and shows what the source alone does: 1,486 of the 1,872 files compile, the others stop at a block.

The bodies round as the console does, and an answer out of range is the PC's
(0x80000000), not ARM's nearest number. `x86_in_c_test.py` runs each block beside the
very call that stands for it, and with `--arm` the calls on ARM too. `-DPORT_X86_IN_C`
with the same copies makes a PC build with the C bodies, to compare a whole game.

**The vector calls.** `xmmintrin.h` has the game's written out for ARM, and
`not_x86/emmintrin.h` those of the port's own C files: put that folder first on the
include path of a build for another processor, and on no other's.

**Casts of floats to integers.** A number out of the integer's range has no answer in
C++. A PC and the console wrap around (-1 as an unsigned number is 0xffffffff) or give
0x80000000; ARM gives the nearest integer that fits (0). Between the two steps
`probe.py` (`pc_casts`) puts the PC's answer in the place of each such cast in clang's
intermediate form.

**Shifts by 32 and more**, or by a negative number, have none either. An x86 takes the
count's lowest five bits; 32-bit ARM takes eight, and 64-bit ARM's vector unit shifts the
other way for a negative count. `pc_shifts` has every count cut to five bits in the same
place. The game's tests of flags do meet such counts when a record holds nonsense.

**The names.** The game's objects call `_Name@N` on an x86 and `Name` on ARM, and a
C++ name has an `A` there in the place of the letter for its calling convention. The
port's functions take both spellings from `symbol_names.h`, so an ARM link finds every
one that the game asks for.

**The rules of the build** that keep the rest as it is on a PC, for the game's files.
The port's own C files take the second, the third and the last:

| Flag | Without it |
| --- | --- |
| `-fmax-type-align=1` | the program stops where a float is read at an address that is no multiple of 4. The state of every animated object is kept at such addresses, and nearly 500 lines of the game's source read or write it. ARM's loads of one word take any address; its loads of floats and of several words do not |
| `-ffp-contract=off` | a product and a sum are joined into one rounding |
| `-mfpu=vfpv3`, in the second step | very small numbers become zero, and a vector that does not lie on 16 bytes stops the program: the vector unit of 32-bit ARM is made so. The first step marks each function with a processor that has the unit, and `probe.py` takes the marks out |
| `-fno-pic` and `-mno-global-merge`, in the second step | a variable that the link joins into another file's record exists twice: the file that defines it goes on writing its own copy, by a local name or as a part of one block, and the others read the record. The screen's rectangle is such a variable: the menus draw nothing |
| `-mllvm -enable-load-in-loop-pre=false`, in the second step | in an optimised game a loop that waits for another thread's plain flag reads it once and never ends. A PC's build has the flag from `port/link.py`; for ARM the optimiser runs in this step |
| `-fms-volatile` | another thread sees two volatile writes in the wrong order |
| `-D__ELF__=1`, in the first step | the headers take the game for a Windows program: its random numbers and its 16-bit text then go to the host's C library, whose characters have 32 bits |
| `-fsigned-char`, for the port's own C files | a `char` below zero is a large number |

**Reads at odd addresses in the port's own files: none is known.** The alignment
checker (`port/checks/run.py --undefined=alignment`) reported none in 3,000 frames of
the first level's opening on Vulkan, a split-screen game and the main menu with the
software picture. What it reports lies in the game's files, and the first flag above is
the answer to that. The vector loads of the port that ask for an aligned address ask
for it on an x86 too.

**Memory that threads share.** An x86 shows other processors one thread's writes in
their order. ARM does so only where a lock, an atomic access or (with `-fms-volatile`)
a volatile one stands between. The game's tasks announce their end through a volatile
flag, and the port's own threads use locks and atomics. A run with every access of every
thread written down leaves these:

| Place | What can go wrong on ARM | The answer |
| --- | --- | --- |
| the file thread's completion flags for a map, geometry, animations and textures, and a music decoder's `m_packet_status` | the flag is seen before the size or the bytes it announces | `not_x86/source.py` makes the member volatile in its copies (its list `VOLATILE`) |

Settings that each thread reads for itself and counts that only a report prints need
nothing. The threads of the window and of a real sound output have not been watched for
this: they do not run without a display and a sound card.
