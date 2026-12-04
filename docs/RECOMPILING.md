# Recompiling

This page says what "finished" means for the decompilation, how close a
whole-game build from this repository is today, and where the native port fits.

## The finish line

The project is finished when two things are true:

1. **Every function matches.** Every game and Havok function compiles to
   retail's bytes. `tools/check.py` measures this, and the count in the
   README's Status section is that number.
2. **The game builds from its own source.** The matched source, linked on its
   own, makes a complete program: every call, table and starting value comes
   from this repository.

The checker tests one function at a time and fills everything around it with
stand-ins, so the first number can reach 100% while the second still has gaps.
This page tracks the second.

Libraries are not decompiled: the C runtime, Direct3D, DirectSound, Xbox Live,
Bink and the rest of the SDK. A console build links the SDK's own libraries,
and the native port replaces them (see [Native port](#native-port)).

## Latest whole-game build (2026-12-04)

`python tools/game_build.py` on `main` at `482003341`, with the same counts as
the first test below:

| Step | 2026-12-02 | 2026-12-04 |
| --- | --- | --- |
| Compile | all 1883 objects compile | all 1884 objects compile |
| Link with the stub files | links | links |
| Symbols left unresolved without the stub files | 36 | 25 |
| Game functions with source that the build cannot reach | 2357 | 994 |
| Named globals that are zero where retail sets a value | 124 of 1560 | 18 of 2499 |

The 25 unresolved symbols:

| Count | What |
| --- | --- |
| 8 | game functions whose source is not in the build yet: `0x195a40`, `0x1fbac0`, `0x1fc7e0`, `0x289e0`, `0x2902b0`, `0x2b5d0`, `0xb7430`, `0xb8540` |
| 11 | the Bink video library |
| 5 | other library code |
| 1 | a data constant that only the stub files define (`g_444ae0`) |

The 994 unreachable functions:

| Functions | Why |
| --- | --- |
| 541 | only retail's read-only tables hold their address (1451 on 2026-12-02) |
| 384 | called only by other unreachable functions (811) |
| 46 | inlined into every caller |
| 16 | no caller found yet |
| 7 | referenced from initialised data |

Most of the drop came from building retail's virtual and dispatch tables.

Of the 2499 named `g_` globals in the game image, 2213 hold retail's starting
value, 139 match except for a pointer value that is not verified yet, 129
differ, and 18 are zero where retail's value is not. More globals are counted
than on 2026-12-02 because more of the game is reachable.

### Drafts in the game image (batch r1250)

Since #1802, `tools/game_build.py` defines `GAME_BUILD=1` and the checker does
not. Six drafts that were behind `#if 0` (`0x2b5d0`, `0x1fbac0`, `0x289e0`,
`0xb8540`, `0x2902b0` and `0xb7430`) are now behind `#if GAME_BUILD`, and their
stubs in `src/stubs/` are behind `#if !GAME_BUILD`. So the game image links
the drafts' code, and the match count is unchanged. The drafts are not matched,
so from r1250 the game build's missing and unreachable counts say which symbols
the image has, not that the code behind them matches retail. The tables above
are from before the switch; the next measurement replaces them.

## First whole-game link test (2026-12-02)

The test ran on `main` at `225dcec33`. It compiled every source file with the
checker's flags and linked the result against the SDK's startup code and the
same SDK libraries the checker uses, with no stand-ins and no unresolved-symbol
override. The game's entry point is the matched `0x12190`.

| Step | Result |
| --- | --- |
| Compile | all 1883 objects compile |
| Link, with the inline-helper fix below and the checker's stub files | links |
| Symbols left unresolved without the stub files | 36 |
| Game functions with source that the build cannot reach | 2357 |
| Named globals that are zero where retail sets a value | 124 |

### Inline helpers

Some helpers are written `inline` in one source file and called from another.
The checker's stand-ins give each one a standalone copy, so every function
still checks, but a plain build has nothing to link against (49 references).
The test made each file keep a copy by taking the helper's address there.
`tools/game_build.py` does the same: when the first link reports such helpers,
it compiles their sources again with each helper's address taken and links a
second time.

### The 36 unresolved symbols

| Count | What |
| --- | --- |
| 12 | game functions with no source yet: `0x13450`, `0x195a40`, `0x1f6090`, `0x1fbac0`, `0x1fc7e0`, `0x289e0`, `0x2902b0`, `0x2b5d0`, `0x3bd00`, `0x6d4c0`, `0xb7430`, `0xb8540` |
| 2 | second names for bodies that already match |
| 11 | the Bink video library |
| 5 | other library code (one looks like zlib's inflate) |
| 3 | SDK functions that our source calls by a retail-address name instead of the SDK's own name |
| 3 | data constants that only the stub files define |

### The 2357 unreachable functions

A linked program keeps only the code its entry point can reach. These
functions have source, but nothing in the build points at them:

| Functions | Why |
| --- | --- |
| 1451 | only retail's read-only tables (virtual tables and constant dispatch tables) hold their address, and our source does not build those tables yet |
| 811 | called only by other unreachable functions |
| 55 | inlined into every caller (no standalone copy needed) |
| 30 | no caller found yet |
| 10 | referenced from initialised data |

Building the tables is the biggest single step. It brings back the 1451, and
most of the 811 with them.

### The 124 zero globals

Of the 1560 named `g_` globals in the game image:

- 1282 hold retail's starting value;
- 92 match except for a pointer value that is not verified yet;
- 124 are zero where retail's value is not (29.7 KB in all);
- 62 differ.

## Next steps

1. A game-build mode in the tools. `python tools/game_build.py` builds the
   whole game with the inline-helper fix and reports compile failures and
   unresolved symbols (`--stubs` also links `src/stubs/`). Still to add: the
   reachability and starting-value numbers next to the match count.
2. Build the retail tables (virtual tables and dispatch tables) to close the
   reachability gap.
3. Check each global's starting value so the zero placeholders get filled.
4. Close the link gap: the 12 unwritten functions, the 2 second names, the
   3 SDK calls by their real names, and the 3 constants moved out of the stubs.
5. Libraries: Bink needs its own SDK or a stand-in that plays no movies; the
   5 other library functions need identifying.

## Native port

The console build is a correctness check: it shows that the source is the
whole game. The goal is a native PC build of the same source, with the Xbox
libraries replaced, so no emulator, console firmware or BIOS is needed.

The game and Havok call about 432 SDK functions directly:

| Library | Functions |
| --- | --- |
| Direct3D 8 | 91 |
| Xbox Live | 84 |
| system services (files, threads, input, memory) | 68 |
| C runtime | 55 |
| DirectSound | 53 |
| voice chat | 22 |
| networking | 21 |
| Bink video | 10 |
| others | the rest |

The port replaces these with native code: Vulkan for graphics, a native audio
backend for DirectSound, and the host system for files, threads and input,
with Xbox Live and voice stubbed at first. The port will live in a `port/`
folder in this repository. It does not change the decompiled game source,
which stays byte-matched to retail.
