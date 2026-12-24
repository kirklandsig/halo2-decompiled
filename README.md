# Halo 2 Decompilation (work in progress)

Halo 2 Decompilation is an independent preservation and reverse-engineering
project. It studies the retail executable of **Halo 2 for the original Xbox**
and recreates its program logic in human-readable C and C++ through
independent analysis. Each recreated function is checked against the retail
executable: built with the period-correct compiler, it must produce exactly
the same bytes. That check is what makes the recreated code verifiable. A
longer-term research goal is to study how the game's code could run on other
platforms, using game data that each user supplies from their own copy.

Alongside the game's own code, the project also decompiles **Havok**, the
physics library linked into the game, because Halo 2's vehicles, ragdolls and
projectiles have to behave exactly as they do on the Xbox. The executable's
other libraries (the Xbox SDK's, Bink video and so on) are not decompiled; a
port would replace them.

The project is non-commercial and is not affiliated with or endorsed by
Microsoft, Bungie or 343 Industries. **Read [LEGAL.md](LEGAL.md)** for the
project's scope, what it does not contain, and its rules for contributions,
and [PROVENANCE.md](PROVENANCE.md) for where its information comes from.

**The decompilation is nearly finished.** All but a handful of the game's own
functions match, and all of Havok's do; [Status](#status) has the numbers.

**The recreated code runs, and you can try it.** The project's native port
builds the game from this repository's source for a PC and runs it on the game
data from the player's own copy. There is an early
[test build for Windows](https://github.com/kirklandsig/halo2-decompiled/issues/2316):
bring your own Halo 2 for the original Xbox, play, and tell us there how it went.
The first tester with a graphics card of their own played the campaign at a
steady 30 pictures a second, as many as the console draws. It is a test build:
expect faults. [Recompiling](#recompiling) has the progress, and
[port/README.md](port/README.md) says how to build and start it yourself.

These are the port's first frames: the game's own menus, drawn on Linux through
Vulkan (on a software device, off-screen).

<p>
<a href="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-main-menu.png"><img src="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-main-menu.png" width="400" alt="The game's main menu, drawn by the native port"></a>
<a href="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-campaign-options.png"><img src="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-campaign-options.png" width="400" alt="The campaign options menu, drawn by the native port"></a>
</p>

<sub>The pictures are files of the <a href="https://github.com/kirklandsig/halo2-decompiled/releases/tag/port-screenshots-2026-12-15">port screenshots release</a>
(four screens), not part of the repository.</sub>

**This is a community-driven decompilation.** It is built in the open by many
people: contributors who claim a range and send pull requests, and maintainers
who review, merge and keep the build honest. Many of the people working on it,
the maintainer included, work alongside AI coding agents such as Claude and
Codex, and every change still has to pass the same byte-for-byte check and
review. Everyone who has helped is credited in
[The community](#the-community).

**Contributors are welcome.** No prior decompilation experience is needed,
only patience and some C. **New here? Start with
[docs/START_HERE.md](docs/START_HERE.md):** the setup checklist, how to claim
a range, and a prompt you can paste into an AI coding agent. Then see
[How to help](#how-to-help) and [CONTRIBUTING.md](CONTRIBUTING.md).

## What this repository does not contain

- Halo 2 game assets: maps, textures, models, audio or cinematics.
- The game executable (XBE) or a disc image.
- Microsoft Xbox SDK/XDK files: the compiler, libraries or headers.
- Havok SDK material: headers, documentation, samples or source. The
  Havok code here is recreated from the retail executable and named by what it
  does.
- Original or leaked Halo 2 source code.
- Leaked symbols, PDBs or linker maps. Names that came from such sources
  through a third-party dataset have been removed from the inventory, and
  names in the source that matched such sources have been renamed; see
  [PROVENANCE.md](PROVENANCE.md).
- Confidential or internal Microsoft, Bungie or 343 Industries material.

## Requirements

To build or check anything, you must supply any original game files you need
from a copy of Halo 2 that you are legally entitled to use. The project does
not provide game files.

The project does not distribute the Microsoft Xbox SDK/XDK or any proprietary
Microsoft development tools. Contributors are responsible for ensuring that
any development tools they use are obtained and used lawfully. The
maintainers cannot provide, link to, or assist with obtaining proprietary
SDK/XDK materials. Byte-for-byte checking currently depends on the original
compiler, and no open-source toolchain can reproduce its output yet.
Analysis, documentation and review do not need it.

## Status

Decompilation is under way, and 11326 retail functions now match byte for
byte. The checker reports:

```
matched 11326 of 11326 game functions (2786206 of 2786206 bytes, 100.00%)
matched 1436 of 1436 Havok functions (290362 of 290362 bytes, 100.00%)
matched 12797 of 17654 functions in scope (3081202 of 3904218 bytes, 78.92%)
```

Matched code so far includes:
- the script engine's built-in functions;
- AI, actor behaviours and actor slot handlers;
- object damage, shields and vitality;
- network sessions, message codecs and the bitstream;
- UI screens and widgets, and the game engines;
- sound sources, looping sounds and Bink movie playback;
- the game's data arrays, object lists and hash tables;
- geometry, quaternion and matrix maths;
- input, file paths, localized strings, random numbers and game state;
- all of the Havok physics library's functions, from collision agents and
  constraints to ragdolls and file streams.

Every function is checked automatically on every build, so a match stays a
match. Refer to [docs/PROGRESS.md](docs/PROGRESS.md), which is updated as work
lands.

The whole-game build is tracked too. On 2026-12-23, at batch r1625, every
object compiles and the game links with the stub files; 5 functions with
source are not reachable yet, and 8 of 2723 named globals are not at retail's
starting value yet. Seven of them are the physics library's license data, left
out on purpose. The eighth is a constant of 2 pi: retail's image leaves it at
zero and its startup code sets it, while the game build's image already holds
the value. The table is under
[Recompiling](#recompiling).

## Recompiling

Matching every function is half of the finish line. The other half is a game
that builds from this source alone, linked with the SDK's libraries for the
console or with native replacements for a PC port. `tools/game_build.py`
compiles every file and links the game. Its progress, measured on `main`:

| Measured | Objects that compile | Links with the stub files | Symbols unresolved without the stubs | Functions with source not reachable yet | Named globals not at retail's starting value yet |
| --- | --- | --- | --- | --- | --- |
| 2026-12-02 | all 1883 | yes | 36 | 2357 | 186 of 1560 |
| 2026-12-04 | all 1884 | yes | 25 | 994 | 147 of 2499 |
| 2026-12-06 | all 1885 | yes | 17 | 104 | 85 of 2534 |
| 2026-12-07, after #1936 | all 1886 | yes | 17 | 102 | 12 of 2563 |
| 2026-12-07, after #1941 | all 1886 | yes | 17 | 94 | 12 of 2558 |
| 2026-12-07, after #1942 | all 1886 | yes | 17 | 79 | 12 of 2573 |
| 2026-12-07, after #1943 and #1945 | all 1886 | yes | 17 | 62 | 12 of 2573 |
| 2026-12-07, after #1947 | all 1886 | yes | 17 | 59 | 11 of 2573 |
| 2026-12-07, after #1949 | all 1886 | yes | 17 | 55 | 11 of 2573 |
| 2026-12-07, after #1951 and #1953 | all 1886 | yes | 17 | 50 | 11 of 2573 |
| 2026-12-08, after #1956 | all 1887 | yes | 17 | 46 | 11 of 2704 |
| 2026-12-08, after #1963 | all 1887 | yes | 17 | 46 | 11 of 2740 |
| 2026-12-08, after #1966 | all 1887 | yes | 17 | 38 | 11 of 2740 |
| 2026-12-08, after batch 562 (#1969) | all 1887 | yes | 17 | 38 | 11 of 2756 |
| 2026-12-08, after batch 567 (#1974) | all 1887 | yes | 17 | 35 | 11 of 2756 |
| 2026-12-08, after batch 568 (#1976) | all 1887 | yes | 17 | 35 | 11 of 2770 |
| 2026-12-08, after #1983 | all 1887 | yes | 17 | 35 | 11 of 2770 |
| 2026-12-09, after #1986 and #1988 | all 1887 | yes | 17 | 35 | 11 of 2778 |
| 2026-12-09, after #1981 and #1990 | all 1887 | yes | 17 | 32 | 11 of 2783 |
| 2026-12-09, after #1992 | all 1887 | yes | 17 | 31 | 10 of 2783 |
| 2026-12-09, after #1979 and #1985 | all 1887 | yes | 17 | 31 | 10 of 2783 |
| 2026-12-10, after batch 579 (#2006) | all 1887 | yes | 17 | 31 | 10 of 2783 |
| 2026-12-10, after batch 580 (#2008) | all 1887 | yes | 17 | 31 | 10 of 2774 |
| 2026-12-11, after batch 581 (#2011) | all 1887 | yes | 17 | 17 | 10 of 2752 |
| 2026-12-11, after #2014 and #2018 (batch r1434) | all 1887 | yes | 17 | 17 | 10 of 2752 |
| 2026-12-11, after #2020, #2022 and #2024 (batch r1439) | all 1887 | yes | 17 | 17 | 10 of 2732 |
| 2026-12-11, after #2025, #2026, #2028 and #2029 (batch r1443) | all 1887 | yes | 17 | 17 | 10 of 2732 |
| 2026-12-12, after batch 587 (#2036, r1446) | all 1887 | yes | 17 | 17 | 10 of 2741 |
| 2026-12-12, after batch 602 (#2057, r1464) | all 1888 | yes | 17 | 11 | 14 of 2740 |
| 2026-12-13, after batch 612 (#2071) and #2072 (r1474) | all 1888 | yes | 17 | 11 | 14 of 2740 |
| 2026-12-13, after batch 622 (#2085, r1485) | all 1889 | yes | 17 | 8 | 14 of 2738 |
| 2026-12-13, after batch 623 (#2086, r1486) | all 1889 | yes | 17 | 8 | 14 of 2738 |
| 2026-12-14, after batch 631 (#2095, r1494) | all 1889 | yes | 17 | 8 | 14 of 2738 |
| 2026-12-14, after batches 637 and 638 (#2105, #2106, r1501) | all 1890 | yes | 17 | 8 | 10 of 2739 |
| 2026-12-15, after batch 645 (#2117, r1509) | all 1890 | yes | 17 | 8 | 11 of 2740 |
| 2026-12-16, after batch 665 (#2150, r1538) and #2151 | all 1890 | yes | 17 | 8 | 10 of 2734 |
| 2026-12-17, after batch 673 (#2175), #2173 and #2174 (r1548) | all 1890 | yes | 17 | 8 | 15 of 2742 |
| 2026-12-18, after batch 678 (#2191), #2190, #2193, #2194 and #2197 (r1560) | all 1890 | yes | 17 | 8 | 15 of 2740 |
| 2026-12-19, after batches 679 and 680 (#2200, #2203), #2202, #2205 and the port merges #2201 and #2204 (r1565) | all 1890 | yes | 17 | 8 | 15 of 2740 |
| 2026-12-20, after batches 681 to 685 (#2208, #2212 to #2215), #2207, #2209 and the port merge #2216 (r1572) | all 1890 | yes | 17 | 8 | 15 of 2740 |
| 2026-12-21, after batches 686 and 687 (#2218, #2219), #2199, #2220 and #2221 (r1577) | all 1890 | yes | 17 | 8 | 15 of 2739 |
| 2026-12-23, after batches 688 to 696 and 698 to 702, the contributors' pull requests up to #2296 and the port merges up to #2295 (r1625) | all 1892 | yes | 17 | 5 | 8 of 2723 |

The goal is 0 in the last three columns, apart from library code: the 17
symbols still unresolved are all library code, which the console build takes
from the SDK and the native port replaces. A global counts as not at retail's
value when its starting bytes differ from retail's or it is zero where
retail's is not; 90 more match except for a pointer that is not verified
yet, and a check by content finds every one of their own pointers right
since #1985. Since 2026-12-07 the comparison stops at the end of each
global's declared type and leaves out 13 references to other objects' fields;
the earlier rows did neither. `tools/game_build.py` prints 20 for the
2026-12-17 row and 15 for the 2026-12-16 row: five more globals are each
followed by an object the link map does not name, so the check reads past
their end into it. Their own bytes match retail's. For the same reason it
counts one pointer wrong on 2026-12-17, in the 8 bytes after the physics
solver's registration record that batch 672 (#2171) links; the record's own
pointers are right (see
[The globals](docs/RECOMPILING.md#the-globals)). [docs/RECOMPILING.md](docs/RECOMPILING.md) has
the details, [what is needed now](docs/RECOMPILING.md#what-is-needed-now) and
the plan for a native port.

## The target

The retail disc build of Halo 2, as found on the retail disc:

| | |
| --- | --- |
| `default.xbe` SHA-256 | `03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d` |
| Internal name | `halo2ship.exe` |
| Linked | 2004-09-28 |
| Xbox SDK | XDK 5849 (libraries 1.0.5849) |
| Compiler | Visual C++ 7.1 from XDK 5849 (`cl` 13.10.3077), `/GL /Gr` with `/O2` or `/O1` per file, linked with `/LTCG` |

## The approach

The aim is a **matching** decompilation: C source that the original compiler
turns back into the same bytes as the retail XBE. Matching gives every
function an automatic pass or fail, and that check is what made the Halo CE
decompilation dependable.

Halo 2's retail build is harder than Halo CE's. It was compiled with
**link-time code generation (LTCG)**: the compiler generates code for the
whole program at once, when it is linked. So functions are inlined across
source files, and internal functions get custom calling conventions. 42.5%
of the functions called in the retail XBE take arguments in `eax`, `ebx`,
`esi` or `edi`, which MSVC's standard conventions never do. Under LTCG, a
function's bytes depend on its callers and callees, not only on its own
source. We know of no earlier project that has matched such a build.

So the work runs in stages:

1. **Feasibility spike (done).** Rebuild retail functions with the XDK 5849
   compiler in LTCG mode, and find out whether their bytes can be matched.
   They can: custom calling conventions, deleted arguments and inlining
   decisions all reproduce. The test sources are in `spike/`.
2. **Project set-up (done).** The function inventory, the build with each
   source file's flags, the checker and the ready queue.
3. **Decompilation (in progress)**, from the leaf functions up. What has
   worked best on this build, such as fixing a callee's calling convention so
   its callers match, and the pitfalls (aligned locals, link order), is
   collected in [docs/DECOMPILING.md](docs/DECOMPILING.md).
4. **Readability (in progress, alongside 3).** Once a group of functions
   matches, it gets names from what the code does, structs for the data it
   reads, and a source file named after its subsystem, without changing a byte
   of the build.
5. **Havok (done).** The physics library was decompiled the same way, and
   all 1436 of its functions match. It was a prebuilt library compiled
   without LTCG, so it matched with plain per-file flags; see
   [docs/DECOMPILING.md](docs/DECOMPILING.md#havok).
6. **Whole-game build (in progress, alongside 3).** The matched source,
   linked on its own, makes the complete game: every call, table and
   starting value comes from this repository.
   [docs/RECOMPILING.md](docs/RECOMPILING.md) tracks the gaps.
7. **Native port (started).** The game and Havok code from stages 3 and 5,
   with the Xbox SDK, Bink and the other libraries replaced. Its layers are
   in [port/](port/README.md): with them clang compiles all 1,825 game
   files, and the objects link into one image that lacks no platform or game
   name. The image starts, runs the whole graphics and sound start-up on
   headless devices, and runs its frame loop at 60 frames a second. With the
   game's own data files, which are not in this repository and come from the
   user's own copy, it reaches the title screen and waits for START: the
   logo, its text in the game's own font and the 3D scene behind them, drawn
   headless (the pixel stage still runs in software). Since #2072 a
   scripted gamepad presses the buttons: the run goes through the profile
   choice, the main menu and the campaign difficulty into the first
   level's load (86% at 478 s), where the next two stops are in the game
   source
   ([docs/RECOMPILING.md](docs/RECOMPILING.md#the-port-folder-2026-12-12)).

## Build and check

1. Install the Python dependencies: `pip install -r requirements-dev.txt`.
2. Point the tools at your local files. The retail XBE from your own copy
   goes at `orig/default.xbe` (or set `RETAIL_XBE`), and the development
   toolchain's `xbox` folder at `sdk/xbox` (or set `XDK_DIR` to its absolute
   path). See [Requirements](#requirements). Both folders are git-ignored
   and must never be committed.

   To read the XBE out of a disc image of your own copy, run

   ```
   python tools/xiso_extract.py "Halo 2.iso" orig default.xbe
   ```

3. Set up your platform for the checker.

   - **Windows (Git Bash).** Run `export MSYS_NO_PATHCONV=1` to stop Git Bash
     rewriting the `/`-style arguments (such as `/O2`) that the compiler takes.
   - **Linux.** The checker runs under Wine.
   - **macOS (Apple Silicon).** The checker was tested on macOS 27.0.1 with
     the Intel build of [Wine Devel 11.23](https://github.com/Gcenx/macOS_Wine_builds/releases/tag/11.23).
     This build requires Rosetta and runs the 32-bit XDK tools. Put `wine` on
     `PATH` in the shell you use for the build. If the Wine Devel app is in
     `/Applications`, run these commands.

     ```
     export PATH="/Applications/Wine Devel.app/Contents/Resources/wine/bin:$PATH"
     wine --version
     ```
4. The inventory, `config/functions.csv`, is already committed, so you don't
   need to regenerate it. Its `name` column holds only library functions'
   names, from their signatures in the SDK libraries; its `object` column is
   empty. See [PROVENANCE.md](PROVENANCE.md).
5. Run `python tools/check.py`. It builds the whole game as one LTCG image,
   compares every decompiled function with the retail bytes, and writes each
   function's status (`matched`, `near` or `todo`) back to
   `config/functions.csv`. It exits 1 while any function differs.
   A clean build can compile several sources at once with
   `python tools/check.py --jobs 4`. To check selected addresses against the
   same full image, use e.g. `python tools/check.py --jobs 4 0x1a8080`.
   Ordinary checks compile one source at a time by default. The link still
   runs once, in the same order. Extra workers help when several sources
   need compiling. Reduce the count if memory is tight.
   After an interrupted build, rerun the check in the same checkout. It
   waits for outstanding SDK writers and rebuilds unfinished outputs.
   Use a local filesystem for the checkout and build outputs. Recovery
   relies on OS file locks that survive the process that started the build.
   Use separate checkouts for simultaneous checking or permutation runs:
   each check updates the checkout's reports and function inventory.
6. Pick work with `python tools/ready.py`, following
   [docs/DECOMPILING.md](docs/DECOMPILING.md). `--claims` takes a saved copy
   of the [Active claims](https://github.com/kirklandsig/halo2-decompiled/issues/9)
   table so the list skips ranges someone already has.

| Tool | Use |
| --- | --- |
| `tools/xiso_extract.py` | Lists or extracts the files of an Xbox disc image. |
| `tools/xbe.py` | Summarises an XBE: sections, linked libraries, certificate. |
| `tools/ltcg_probe.py` | Counts the functions that take arguments in registers (the LTCG evidence above). Needs capstone. |
| `tools/inventory.py` | Finds every function in the XBE and writes `config/functions.csv`, naming library functions by their signatures. |
| `tools/functions.py` | Function discovery that the inventory uses. |
| `tools/libsig.py` | Recognises library code by byte signature from the SDK's `.lib` files. |
| `tools/build.py` | Builds the whole game as one LTCG image, with each source file's flags. |
| `tools/check.py` | Compares our functions with retail and records progress. Needs the SDK and capstone. |
| `tools/game_build.py` | Compiles every source and links them as one program, the way the game itself is built, and reports what a whole-game build still lacks: sources that fail to compile and symbols nothing defines. `--stubs` also links `src/stubs/`. Needs the SDK. |
| `tools/ready.py` | Lists the functions that are ready to decompile next. `--claims` drops addresses from a saved copy of the Active claims table; `--owner third:havok` lists Havok functions instead of the game's. |
| `tools/open_work.py` | Lists work a contributor can claim (source files with functions left, and functions ready to write) outside every person's claim, with the claim line to use. Takes a saved copy of issue #9. |
| `tools/permute.py` | Searches variants of a source function for ones that turn a near-miss into a match. |
| `tools/near.py` | Counts the near-misses in the csv by source file (functions, bytes). No XBE. `--list` prints each function. |
| `tools/retail_inlines.py` | Ranks the functions whose bodies retail may have expanded inline inside a target, from the retail bytes. Needs the retail XBE and capstone. |
| `tools/steer_lint.py` | A first pass over a change to decompiled functions: finds the text patterns listed in docs/MATCHING_WITH_LANES.md in each hunk and classes each function as content (fine in a score gain of 8 or more), control: check the listing, match only (kept only with a byte match) or banned. Text only; other forms still need the reviewer. |
| `tools/masked.py` | Lists what `check.py` cannot see because it masks address fields: float constants one step away from the source's literals, strings, and script function definitions that differ from retail. Needs the retail XBE and capstone. |
| `tools/disasm.py` | Disassembles retail code. |
| `tools/match.py` | The spike's one-file matcher, kept for reference. Replaced by `check.py`. |

## How to help

**Play the test build.** With nearly every function matched, what helps most now
is people who try the port on their own PC. Take the newest build from
[the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316)
and say there how it ran, or
[open a report](https://github.com/kirklandsig/halo2-decompiled/issues/new?template=port-test.yml).

**Work on the port.** [port/README.md](port/README.md) and the README of each
folder under `port/` say what works and what is missing.

**Decompile.** Few functions are still open.
[docs/START_HERE.md](docs/START_HERE.md) walks through these steps and has a
ready-made prompt for AI coding agents.
1. Get set up as in [Build and check](#build-and-check), with your own
   lawfully owned copy of Halo 2 (see [Requirements](#requirements)).
2. Pick a source file or an address range that no other person holds (the
   pinned [Active claims](https://github.com/kirklandsig/halo2-decompiled/issues/9)
   issue lists claims; the maintainers' automated lanes make way for
   contributors), and open a draft pull request saying what you are taking.
   `python tools/open_work.py` lists what is open. Each person holds at most
   two claims at a time.
3. Decompile, run `python tools/check.py`, and push as functions match.
   [docs/DECOMPILING.md](docs/DECOMPILING.md) explains the conventions and
   the compiler's quirks.

Havok is finished: all 1436 of its functions match. The game functions
still open are mostly the harder ones; read a function's source notes first,
since they record what earlier attempts measured.

The whole-game build is open work too: retail's tables, starting values and
shared objects, claimed the same way.
[docs/RECOMPILING.md](docs/RECOMPILING.md#what-is-needed-now) lists what it
still needs.

Not ready to write code? Analysis helps too: several contributors have
mapped a function or a subsystem in a `docs/` note that the next person then
decompiled.

Details are in [CONTRIBUTING.md](CONTRIBUTING.md), including the
[contribution provenance policy](CONTRIBUTING.md#contribution-provenance).
Questions are welcome as issues.

## The community

Thank you to everyone who has taken part in this project so far. The table
counts merged pull requests on 2026-12-23; the list below it says what each
person did. Issues, analysis, reports and unmerged work count too, and are
listed after it.

| Contributor | Merged pull requests | Work |
| --- | ---: | --- |
| [@andrewnakas](https://github.com/andrewnakas) | 359 | the hardest functions of the game and Havok, the compiler's rules, tools |
| [@coldspear](https://github.com/coldspear) | 243 | matches across the game, tooling, analysis, the whole-game build |
| [@NiceLikeTryce](https://github.com/NiceLikeTryce) | 51 | the whole-game build's tables and links, rendering, tests |
| [@BirchWoodGod](https://github.com/BirchWoodGod) | 46 | matched ranges all over the game, network analysis |
| [@Banshee64](https://github.com/Banshee64) | 36 | the first recovered systems, from input to vehicles |
| [@ccgman123](https://github.com/ccgman123) | 36 | matches, careful near-miss notes, permuter and search tools |
| [@marioag0412](https://github.com/marioag0412) | 33 | matches and score cuts across the game, render-state analysis |
| [@Roasted-Codes](https://github.com/Roasted-Codes) | 31 | Havok, sign-in and session code, the whole-game build |
| [@alosec](https://github.com/alosec) | 16 | behaviour fixes checked against retail, a macOS port |
| [@averycpawelek](https://github.com/averycpawelek) | 16 | Havok, unit code |
| [@BrassMonkey71](https://github.com/BrassMonkey71) | 16 | unit, biped and AI code |
| [@ultragi-st](https://github.com/ultragi-st) | 16 | matches and big score cuts across the game |
| [Scarlet-Noble](https://github.com/Scarlet-Noble) | 15 | the whole-game build's classes and globals, tools |
| [DigitalEpidemic](https://github.com/DigitalEpidemic) | 7 | matches, macOS support, faster checks |
| [@RWayne93](https://github.com/RWayne93) | 3 | online messages, the creature death timer |
| [@kierzo89](https://github.com/kierzo89) | 2 | differential tests |
| [@mjshfrvstj-sys](https://github.com/mjshfrvstj-sys) | 2 | continuous integration, disc-image tests |
| [@mrv777](https://github.com/mrv777) | 1 | game-object analysis |

**The last hard functions.** In the middle of December 117 of the game's
functions were still open, the ones that had resisted everybody. Of the 68
matched since then, [@andrewnakas](https://github.com/andrewnakas) matched 38,
more than everyone else and all the project's automated lanes together. Their
entry is the first one below.

- [@andrewnakas](https://github.com/andrewnakas): about 290 matches, more than
  90 of them in Havok, among them many of the hardest functions in the game.
  - **The last hard functions.** Most were written again from the retail
    listing instead of patching the old near miss: 0x22cf0 (417 differences
    before), 0x1fe620 (373), 0x262ba0 (338), 0x127400 (336), 0x1f5c0 (296),
    0x17dd80 (296), 0x2922b0 (219), 0x294380 (164) and 0x19c7e0 (65); then
    nineteen in one landing on 2026-12-22, among them 0x74aa0 (633), 0x1eb8a0
    (567), 0xcd7b0 (476), 0x298370 (442), 0xda110 (420), 0xe01d0 (408),
    0x71730 (317) and 0x18ae80 (302); and fourteen more by 2026-12-23, among
    them 0x1fc7e0 (1338), 0x7e210 (791), 0x10b850 (748), 0x184440 (471),
    0xc1d90 (290) and 0x4ac30 (245). Earlier ones include 0x10cf80, 0x2234e0,
    0x10c880, 0x508d0, 0x195ed0, 0x1ea5b0, 0x4c690, 0xca0b0, 0x21a100 and
    0x1e34e0. The maintainers' lanes have taken up the approach: 0x38450 (822),
    0x37260 (486), 0x195a40 (265) and 0x36b50 (249) are their first matches
    with it.
  - **Matches that stay.** 0x22850 and 0x2d140 used to come and go with
    unrelated changes elsewhere in the program; both now match wherever they
    are placed.
  - **How the compiler decides.** Measured rules of its operand order,
    register ties and stack frame slots (`docs/C2_ORDER_RULES.md`), and the
    finding that retail was built with a lower inlining limit than ours
    (#2255), which explains many workarounds in the source.
  - **Tools and guides.** New permuter mutations and `permute.py --batch`,
    `tools/retail_inlines.py`, `tools/steer_lint.py`, and a guide to matching
    near misses with an agent and parallel lanes
    (`docs/MATCHING_WITH_LANES.md`).
  - **Everything around it.** The inventory fixes that took library data
    tables and section tails out of the function list; dozens of fixes checked
    against retail in the render state, sound, AI and camera code; disabled
    drafts brought to compile and behave as retail (0x2b5d0, 0x1fbac0); big
    score cuts such as 0x404b0 (103 to 2) and 0x1f6090; the first body of
    0x195a40; and notes that save the next person the same trials.
- [@Banshee64](https://github.com/Banshee64), the first contributor, whose
  code is in more than 600 of the functions that match today: input,
  team allegiances, Bink playback, looping sounds, damage, projectiles, unit
  actions, vehicles, path search, cloth, recorded animations and devices, and
  then the match-tuning of all of it.
- [@coldspear](https://github.com/coldspear): about 120 matches across the
  game, and code in more than 400 functions that match today, among them
  object damage and its owner, online tasks and the upload connection, and big
  score cuts in dozens of near misses; much of the tooling (the permuter's
  mutations, `masked.py`, the near-miss report, claim-aware `ready.py`, the
  ByteMatch report (then decomp.dev) and the hardening of the disc and XBE
  readers); analysis documents for the object core, weapons, surface lighting,
  Havok, the Xbox Live logon and more; and, for the whole-game build, the UI
  lists' and widgets' classes brought to retail's, the object and item type
  definitions at retail's full size, the behaviour slot handlers' start-up
  masks, the Havok service registrations and more.
- [@BirchWoodGod](https://github.com/BirchWoodGod): more than 80 matches all
  over the game, from units and bipeds to network voice, team balancing, map
  paths, animation channels and lights, analysis of the network channel and
  session search code, and the published analysis credited below.
- [@BrassMonkey71](https://github.com/BrassMonkey71): more than fifteen
  matched functions in the unit and biped code, AI and elsewhere, among them
  0xe5670, 0xe5240, 0xd4db0, 0x1dfb90, 0x1f7c70, 0x1c8700, 0x685f0, 0x4b220
  and 0xf1320.
- [@mjshfrvstj-sys](https://github.com/mjshfrvstj-sys): the CI that runs the
  Python tests on every pull request, and disc-image tests.
- [@mrv777](https://github.com/mrv777): an analysis of the capture the flag and
  assault objects.
- [@RWayne93](https://github.com/RWayne93): online messages, a documented
  near miss, and the match of 0x119280, the creature death timer.
- [@Roasted-Codes](https://github.com/Roasted-Codes): the first contributor
  matches in Havok, the physics library, and more than 200 of its functions in
  all: its collision-pair dispatch and collision agents, constraint
  serialization, motion steps, and the library's file streams and string
  helpers. Then session, sign-in, sound, particle and decal functions in the
  game, up to 0x252554 (#2209), and class tables of the whole-game build
  brought to retail's (#1758, #1785, #1790, #1792, #1794, #1844, #1966).
- [@ccgman123](https://github.com/ccgman123): matches in the game and Havok
  (0x9d1c0, 0x1f3230, 0xd6790, 0xf0f90, 0x29f400, 0x26f060, 0x755d0, 0x1de6d0,
  0x2de0a0, 0x61ef0, 0x869a0, 0x1733e0 and more); score cuts and careful notes
  on what still differs in dozens of near misses; better, faster and more
  reliable permuter searches; tools that sweep a file's build flags and probe
  a function's frame; and the tools that keep disabled drafts out of the ready
  and open-work lists.
- [@marioag0412](https://github.com/marioag0412): matches across the game,
  starting with 0x1e3480 (an object's actor index) and taking in the global
  preferences, network voice, online tasks and AI code, big score cuts in
  render and tag-function code, notes on what still differs in a dozen near
  misses, and two reports the project acted on: the licence change of a
  project referenced here (#821) and the render-state section tails (#683).
- [@averycpawelek](https://github.com/averycpawelek): matches in the unit
  code and nearby (0xc7100, 0xe5840, 0xe2d80 and more) and near misses
  brought closer, then much of Havok (about 150 matches there): its
  constraint helpers, ragdoll and hinge descriptions, service lifecycle and
  stream helpers, and shared physics helpers.
- [@alosec](https://github.com/alosec): behaviour fixes checked against
  retail: the camera's pull-in rays, the closest-point collector and the
  collectors of swapped tree queries, projectile material effects, stuck
  projectiles, dead units' players, recent damage fading and attached light
  volumes; and retail names for the script enum tables, the Live error strings
  and the current map global. Also a native macOS port for Apple Silicon in
  their own fork (#792), whose automatic playtests finished all thirteen
  campaign levels in November and led back to fixes here.
- [@NiceLikeTryce](https://github.com/NiceLikeTryce): much of the whole-game
  build: the complete 911-entry script function table, which alone made 894
  functions reachable; dozens of retail data, callback, handler and class
  tables and start-up values; and link gaps closed. Also matches such as the
  bitmap rendering pass (0x2548f0), retail behaviour restored in the
  rendering, sound and session code, big score cuts in 0x508d0, and tests for
  the tools.
- [@ultragi-st](https://github.com/ultragi-st): eleven matches across the game
  (0xa9f70, 0x274e70, 0x2e540, 0x1eb00, 0x40890, 0x2902b0, 0xd9110, 0x127010,
  0x8d9f0 and 0x289e0) and big score cuts in near misses such as 0x1fc7e0,
  0x1ec690 and 0x2284c0.
- [@kierzo89](https://github.com/kierzo89): repairs to the retail
  differential tests, and recorded checks of the team-balancing code.
- [slickwarren](https://github.com/slickwarren): notes on what still differs
  in 0x1995a0.
- [Scarlet-Noble](https://github.com/Scarlet-Noble): notes on what still
  differs in 0x185be0, and for the whole-game build retail's virtual tables
  for the game engine event (#1983), `c_helper_b` (#1986) and the juggernaut
  engine (#1985), and the actor behaviour handler objects at retail's
  addresses (#1988); the postgame results object as one object in both
  builds (#2018); and in the game build the render-state cache's 20 entries
  in its one array (#2020) and the window manager's nine words as its fields
  (#2024); and retail's store and load order in three matched functions,
  0x40e90 (#2025), 0x33980 (#2026) and 0x1c810 (#2029), so that more of the
  globals they use sit where retail's do; and tools that list where a shared
  object's address fields disagree with retail, keeping same-named symbols
  apart (`tools/address_fields.py`, #2114 and #2115). More recently, the
  order in which 0x1d5120 sets up a call, as retail has it (#2221), and notes
  on the spellings tried in 0x22c0d0 (#2220).
- [DigitalEpidemic](https://github.com/DigitalEpidemic): the matches of
  0xa5a60 (#1995), the last unmatched function in its file, and 0x2bcd0
  (#2063, with 0x25dc0 moved unchanged into its own file built with `/Ob1`,
  as retail's out-of-line calls to it show), macOS
  support (through Wine) in both Xbox SDK build launchers (#1979), notes
  recording the trials on 0x8c5f0 (#1998), 0xb7430 built as retail with its
  file's `/Ob1` flag and entry order (#2109), `check.py --compare-reports`,
  which compares two saved full-check reports by retail address (#2145), and
  safe parallel compilation in `check.py`, which makes every full check faster
  (#2199).

People who took part without a merged pull request of their own:

- [sudodan](https://github.com/sudodan): got the game to start and play on an
  iPhone 16 Pro Max, and shared a video of it (#792).
- [Urshak84](https://github.com/Urshak84): pointed out a mistake in this
  README's wording (#1144), fixed in #1145.
- [Fortune090](https://github.com/Fortune090): took on a range of Havok
  functions (#1115).
- [applesauceman](https://github.com/applesauceman): offered an early pull
  request (#49).
- [ConeLordDaytona](https://github.com/ConeLordDaytona): the first to play the
  Windows test build on a PC with a graphics card of its own, and heard that every
  sound played too slow and too low (#2316), fixed in #2320.

If you took part and are not named here, or your entry leaves something out,
open an issue and it will be put right.

[@kirklandsig](https://github.com/kirklandsig) maintains the project: runs the
build, reviews and merges every pull request, and keeps the
[Active claims](https://github.com/kirklandsig/halo2-decompiled/issues/9)
table. Much of the maintainer's own decompilation runs in automated lanes
driven by **Claude** (Anthropic), **Codex** (OpenAI) and **Gemini** (Google):
AI coding agents that
write and tune the source under the same checks and provenance rules as
everyone else, with each batch reviewed before it lands. Many contributors use
the same tools. The techniques in [docs/DECOMPILING.md](docs/DECOMPILING.md)
were worked out by all of them, people and agents alike, and the commit
history credits each change to its author.

Want to be on this list? See [How to help](#how-to-help).

## Related projects

- [halo2-recomp](https://github.com/dalves408/halo2-recomp) by
  [dalves408](https://github.com/dalves408): a static recompilation of the
  Xbox game (with title update 1.5) to native Windows x64, with a Direct3D 11
  renderer. It translates the game's machine code automatically instead of
  recreating its source as this project does. You bring your own disc.

## Credits

- [halo-symbol-atlas](https://github.com/tinkerer-red/halo-symbol-atlas)
  (CC BY 4.0): the `name` and `object` columns of `config/functions.csv` once
  came from this dataset. Because its names for this build derive from linker
  maps of unreleased builds, that data has been removed. See
  [PROVENANCE.md](PROVENANCE.md).
- [punpckhdq/halo](https://github.com/punpckhdq/halo),
  [bnunu/halo-1](https://github.com/bnunu/halo-1) and
  [halo-ce-universal](https://github.com/cybersecurity/halo-ce-universal):
  the Halo CE decompilation and port that this project follows. punpckhdq/halo
  is AGPL-3.0 since 2026-10-17 (CC0 before); its AGPL revisions are read for
  understanding only, never copied from (see [PROVENANCE.md](PROVENANCE.md)).
- [BirchWoodGod/halo2-decomp](https://github.com/BirchWoodGod/halo2-decomp):
  a functional recovery of the same XBE. Its published analysis gave us
  leads: the subsystem lifecycle table, the data-array layout and some
  register conventions. We verified each one against the retail code
  ourselves; none of its code or text is used here.
- [Project Cartographer](https://github.com/pnill/cartographer) and
  [H2Codez](https://github.com/Project-Cartographer/H2Codez) (GPL-3.0): their
  documented Halo 2 Vista tag definitions gave us tag layouts and field names,
  which come from the publicly released Halo 2 Vista Editing Kit. We verify
  each layout against the retail Xbox code and write our own declarations;
  none of their code or text is copied.

This project is not affiliated with, endorsed by or sponsored by Microsoft,
Bungie, 343 Industries or Activision. Halo, Halo 2 and Xbox are trademarks of
Microsoft; other names and marks belong to their respective owners. See
[LEGAL.md](LEGAL.md).

## License

Copyright (C) 2026 the halo2-decompiled contributors. The git history and
[The community](#the-community) list them.

The contributors' own work in this repository is licensed under the GNU
General Public License, version 3 or (at your option) any later version
(GPL-3.0-or-later). Refer to [LICENSE](LICENSE). Forks and other works based
on it that are distributed must stay under the GPL, with their source
available, and must keep the copyright and license notices.

Versions published before this change were released under CC0 1.0, and
copies of those versions stay under CC0. The GPL applies from the commit that
introduced this notice, on 2026-10-27, onward.

- The GPL applies only to material the contributors have the right to
  license.
- It grants no rights in Halo 2, or in any intellectual property of
  Microsoft, Bungie, 343 Industries, Activision or anyone else, and the
  earlier CC0 release did not place any of it into the public domain.
  Halo 2's game content and trademarks remain the property of their owners.
- The `name` and `object` columns of `config/functions.csv` once came from
  [halo-symbol-atlas](https://github.com/tinkerer-red/halo-symbol-atlas) under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and were not
  covered by the repository's own license. That data has been removed (see
  [PROVENANCE.md](PROVENANCE.md)).

Details are in [LEGAL.md](LEGAL.md#licence-scope).

### Additional permission for the Xbox Development Kit

The matching build links the libraries of the Microsoft Xbox Development Kit.
As an additional permission under section 7 of the GPL:

If you modify this program, or any covered work, by linking or combining it
with the libraries of the Microsoft Xbox Development Kit (or modified versions
of those libraries), containing parts covered by the terms of their licenses,
the licensors of this program grant you additional permission to convey the
resulting work.

This permission covers only those libraries. The project's own code stays
under the GPL.
