# Halo 2 Decompilation

**Halo 2 for the original Xbox, completely decompiled:** the retail game of
2004, recreated as readable C and C++ source, every function of which compiles
to exactly the bytes on the disc. A native port built from that source runs the
game on Windows PCs, Macs, Linux and Android.

**To read the game's source, start at [docs/README.md](docs/README.md).** To see how it fits together, follow
[one frame from the controls to the picture](src/main/README.md). To follow a moment of play, [pick a
question](src/README.md#you-want-to-know-how-), such as how a grenade sticks or who gets the kill when two players shoot.
Or follow [a shot and a scripted line](port/sound/README.md#how-it-works) from the game to the speakers.

| | |
| --- | --- |
| **Is it finished?** | The decompilation is, since 24 December 2026: all 11,326 of the game's own functions match byte for byte, and all 1,436 of the physics library. The console's own library code in the program matches too, in [a project of its own](https://github.com/andrewnakas/halo2-xbox-libs) |
| **Is it the first?** | As far as we know, it is the first complete decompilation of the retail Xbox game. [#2330](https://github.com/kirklandsig/halo2-decompiled/pull/2330) brought in the last function on 24 December 2026 at 01:50 UTC, by GitHub's own clock |
| **Which version?** | The retail disc release for the original Xbox (2004), without title updates |
| **Can I play it?** | Yes, as [test builds](#play-it) for Windows, Mac and Android, and on Linux from source |
| **What is built on it?** | Other people's ports and tools: [projects that build on it](#projects-that-build-on-it) |
| **Is the game included?** | No. You bring your own copy of the disc |
| **License** | [GPL-3.0-or-later](#license) |

This is a software preservation project, made by analysing the retail
executable. Every recreated function is checked against that executable: built
with the period-correct compiler, it must produce exactly the same bytes.
For addresses the linker fills in, the checker [compares the targets
separately](docs/DECOMPILING.md#what-a-match-means) when it can identify them.

The last and hardest stretch was carried by
[@andrewnakas](https://github.com/andrewnakas):
[How it was finished](#how-it-was-finished) tells that story.
[Status](#status) has the numbers, and [The community](#the-community) names
everyone who did it.

## What this repository is for

- **It keeps the original.** The source here stays what the retail disc holds:
  no new features, no changed behaviour, no later title updates. What still
  changes is how readable it is, and each such change has to leave every byte
  as it was.
- **It proves the original by running it.** The [native port](port/README.md)
  builds the game from this source for Windows, Linux, the Mac and Android, and
  puts native code in the place of the console's libraries (the Xbox SDK's, the
  movie player and so on, which are [a project of their own](https://github.com/andrewnakas/halo2-xbox-libs)). See [what works on each system](docs/TRACKER.md#the-port) for
  campaign, split screen, system link and films. [Five groups of settings](port/README.md#how-it-differs-from-the-original-and-why)
  change the game itself. All five are off by default.
- **It is for you to build on.** Better graphics, new platforms, mods, online
  play, tools, research: all of that belongs in projects of your own. Fork the
  repository, take what you need under the [license](#license), and tell us
  what you made. [Some projects](#projects-that-build-on-it) have started already.
  There are pages for [a mod in a fork](docs/MODDING.md), for [using the source
  in your own project](docs/USING_THE_SOURCE.md), for [reading a
  save](docs/notes/saving_and_checkpoints.md#reading-a-save), for [the Android
  app's touch buttons](port/android/README.md#changing-the-touch-buttons), for [changing the
  picture](port/graphics/README.md#how-a-frame-is-drawn) and for [bringing the
  game to another system](port/README.md#another-system).

The project is non-commercial and is not affiliated with or endorsed by
Microsoft, Bungie or 343 Industries. It holds none of the game's data and none
of its original source files. **Read [LEGAL.md](LEGAL.md)** for the project's
scope, what it does not contain, and its rules for contributions, and
[PROVENANCE.md](PROVENANCE.md) for where its information comes from.

## Port it anywhere

**Take this code to any console, phone or computer. You don't need to ask us.**
The [license](#license) lets everybody use, change, port and share it. In return
it asks you to:

- keep the copyright and license notices
- share the source of what you pass on, under the same license

The game's own files are not ours to give, so leave them out. Players bring their
own copy.

Does your platform need its maker's development kit?
[A permission of its own](#additional-permission-for-other-development-kits) is
there so that you may share such a build, too. Tell us about your port if you
like, and we name it in the list below.

## Projects that build on it

This project was meant to be a foundation: to build on, to look things up in, or
simply to learn from. It is good to see how many people do already.

**These are not our works.** Each belongs to its authors, who deserve the credit
for it and decide what it becomes. We don't make, test or answer for them, with
one exception: the H700 port is by this project's maintainer. Each needs your
own copy of the game. What stands here is what they said themselves on
29 December 2026.

| Project | What it is | What it uses from here |
| --- | --- | --- |
| [Chupathingy](https://github.com/ChupathingyCE/chupathingyce) by [ChupathingyCE](https://github.com/ChupathingyCE) | Halo: Combat Evolved for computers, phones and consoles, with online games. Halo 2 is in it as a beta | many of its rules for Halo 2 were written from this source |
| [OpenH2](https://github.com/OpenCommunityEdition/OpenH2) by [OpenCommunityEdition](https://github.com/OpenCommunityEdition) | A native Halo 2 for Windows, Linux and Android, on OpenCE's own decompilation | the work on the physics library, and the port |
| [Halo: Dreamcast Evolved](https://github.com/JiltedValkyrie/dc-halo) by [JiltedValkyrie](https://github.com/JiltedValkyrie) | Halo: Combat Evolved on the Sega Dreamcast, with arenas and vehicles from Halo 2. **Halo 2 itself is announced as the next port** | the source and the tools, to work out how its parts from Halo 2 behave |
| [Halo 2 Enhanced for the Mac](https://github.com/Scarlet-Noble/halo2-enhanced) by [Scarlet-Noble](https://github.com/Scarlet-Noble) | More than the console could do, on Macs with Apple Silicon: up to 2160 lines, 60 pictures a second or more. For the original game on a Mac there are [Scarlet-Noble's other builds](https://github.com/Scarlet-Noble/halo2-decompiled/releases) | the whole source and port |
| [Halo 2 Classic](https://github.com/Fortune090/Halo-2-Classic) by [Fortune090](https://github.com/Fortune090) | The game as a native Windows program with settings of its own, also in version 1.5 | the source, since November |
| [Halo 2 in 64 bits](https://github.com/summers-aaron/halo-2) by [summers-aaron](https://github.com/summers-aaron) | A native 64-bit version for Linux. Its branch was taken down on 31 December 2026; this row gets the link again when it is back. If you like, it draws in 4K, smooths the motion between the game's pictures and takes the mouse directly | the whole source and port |
| [Halo 2 on the Quest 3](https://github.com/andrewnakas/quest-3-halo-2) by [andrewnakas](https://github.com/andrewnakas) | The game in virtual reality: a picture for each eye, and you aim with your hands. An experiment, without a download so far | the whole source |
| [h2nx](https://github.com/dukeflywalker/h2nx) by [dukeflywalker](https://github.com/dukeflywalker) | Halo 2 on a Nintendo Switch: a program translates the game's machine code | an understanding of the game's code. None of it is in there |
| [Halo 2 on H700 handhelds](https://github.com/kirklandsig/halo-2-anbernic-h700) by [kirklandsig](https://github.com/kirklandsig) | The game on an Anbernic handheld with a very small graphics chip. In testing, without a download so far | the whole source |
| [halo2-match-bench](https://github.com/andrewnakas/halo2-match-bench) by [andrewnakas](https://github.com/andrewnakas) | A test for AI models: can they write source that gives exactly the original's bytes? | the functions that were hardest to match |

**Do you make something with it, or did it help you?** We would love to name it
here. Open an [issue](https://github.com/kirklandsig/halo2-decompiled/issues) or
write in the [Discussions](https://github.com/kirklandsig/halo2-decompiled/discussions).
If you are on the list and would rather not be, or something is wrong, tell us
the same way.

## How it was finished

For two weeks in December this project nearly stood still. On 21 December, 82
of the game's functions were open, the ones that had resisted everybody. They
were only 0.7% of the functions, but 6.7% of the code. 47 hours later there
were none.

**That was [@andrewnakas](https://github.com/andrewnakas).** They matched 69 of
those 82 functions, and the last one of all, 0x206090, was finished from their
code. Before that they had matched 90 of the last 91 functions of the physics
library. In all about 330 matches are theirs, among them most of the hardest in
the game.

<p>
<a href="docs/POSTMORTEM.md"><img src="docs/postmortem/last-82.svg" width="640" alt="Step chart: 82 open functions to none in 47 hours, with 19 and 10 functions in the two largest landings"></a>
</p>

What made the difference was a new method, and that was theirs too. Write the
function anew from the retail listing instead of patching the old near miss.
Prove first that the code says the right thing. Then work out what the compiler
will do with it, instead of trying one variant after another. They wrote it all
down as they went and shared it, and the maintainers' lanes took it up.

**Read their [post-mortem](docs/POSTMORTEM.md)**: how the last functions fell,
why they were hard, and what went wrong on the way. The technique is in
[docs/MATCHING_WITH_LANES.md](docs/MATCHING_WITH_LANES.md) and
[docs/C2_ORDER_RULES.md](docs/C2_ORDER_RULES.md), for every decompilation that
comes after this one.

They have also made a public benchmark of these functions,
[halo2-match-bench](https://github.com/andrewnakas/halo2-match-bench). It asks
how well an AI model can match the hardest ones, with this repository's check as
the judge, and it holds no game code.

## Play it

Bring your own Halo 2 for the original Xbox: no download has any of the game's
files in it. These are test builds, so expect faults.

| System | Download | How far it is |
| --- | --- | --- |
| Windows | the newest Windows build on the [releases page](https://github.com/kirklandsig/halo2-decompiled/releases). To build it yourself: [Ubuntu in WSL](port/README.md#on-windows-from-the-source) | The most tested. Two testers have played the campaign from its first level to its end. On testers' own PCs it runs at a steady 30 pictures a second, as many as the console draws, and split screen and system link between two PCs work |
| Mac with Apple Silicon | [Scarlet-Noble's releases](https://github.com/Scarlet-Noble/halo2-decompiled/releases) | Early. Scarlet-Noble made the [Mac port](port/macos/README.md) and publishes its builds, for macOS 15 or later. The first levels have been played by hand, with sound and a gamepad, and a script has started every level. System link works between two copies on one Mac |
| Android | the newest Android build on the [releases page](https://github.com/kirklandsig/halo2-decompiled/releases) | Plays well. A tester has finished the campaign on an inexpensive phone (moto g13). A Pixel 11 Pro and a Retroid Pocket 6 hold the console's 30 pictures a second; the moto g13 comes close to it with two [settings for slow phones](port/android/docs/playing.md#what-to-try-on-a-slow-phone). Touch buttons that you can move and resize, gamepads, or aiming by tilting the phone. [System link over Wi-Fi](port/android/docs/playing.md#system-link-in-your-wi-fi) is the newest part: turn it on in the settings and tell us how it went, no two phones have tried it yet |
| Linux | build it yourself on a 64-bit x86 PC: [On Linux](port/README.md#on-linux) has the commands | What the port is developed on |

Each release page says what the build needs and how to start it, and
[Playing](port/docs/playing.md) has the first start and the keys. On Windows,
Linux and Android the game plays straight from the image of your disc, or from
a folder with its files (the Mac app copies the files out of an image once); for the
films such a folder needs the disc's `bink` beside `maps`. The Windows, Mac
and Android downloads have the decoder in them. **Tell us how it went** in
[the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316).

These are the port's first frames: the game's own menus, drawn on Linux through
Vulkan (on a software device, off-screen).

<p>
<a href="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-main-menu.png"><img src="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-main-menu.png" width="400" alt="The game's main menu, drawn by the native port"></a>
<a href="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-campaign-options.png"><img src="https://github.com/kirklandsig/halo2-decompiled/releases/download/port-screenshots-2026-12-15/port-campaign-options.png" width="400" alt="The campaign options menu, drawn by the native port"></a>
</p>

<sub>The pictures are files of the <a href="https://github.com/kirklandsig/halo2-decompiled/releases/tag/port-screenshots-2026-12-15">port screenshots release</a>
(four screens), not part of the repository.</sub>

**This was done by a community.** Many people built it in the open: contributors
who claimed a range and sent pull requests, people who analysed, tested and
reported, and maintainers who reviewed, merged and kept the build honest. Many
of them, the maintainer included, worked alongside AI coding agents such as
Claude, Codex and Gemini, and every change had to pass the same byte-for-byte
check and review. **Thank you, all of you.** Everyone who has helped is credited
in [The community](#the-community).

There is still work for everybody who likes the game: playing the test build,
the port, and source that reads better. **New here? See
[How to help](#how-to-help)**, then [docs/START_HERE.md](docs/START_HERE.md)
and [CONTRIBUTING.md](CONTRIBUTING.md).

## Questions and answers

**Is this the source code that Bungie wrote?** No. It is new source, written by
analysing the retail executable, and none of the original source is in it. Names
say what the code does. Early on, some names had come from material that this
project does not allow; they were found and replaced, and
[PROVENANCE.md](PROVENANCE.md) says where the information comes from.

**How is it different from other Halo 2 projects?** It covers the retail game,
as it was sold, down to the last function, and the result links and runs. That
executable was optimized as one program, so how a function compiles can depend
on the functions around it. Versions made before the game's release are other
programs, with other code. A *static recompilation* translates the machine code
automatically and gives no readable source.

**Is there a native Halo 2 PC port?** Yes, this one: [Play it](#play-it) has
the downloads. It needs no emulator. Campaign, split screen, system link and
films work, on Windows with the graphics card's own Vulkan driver.

**Can I play it online?** System link works between PCs on one network
([how](port/online/docs/playing_together.md)). The console's online service was
shut down in 2010, and the port doesn't replace it.

**May I use this for a mod or a port of my own?** Yes, that is what it is for,
under the terms of the [license](#license). [Make a mod in a fork](docs/MODDING.md) shows how to find a
rule of the game, change it, test it and keep up with this project.

## What this repository does not contain

[Status](#status) explains why the console libraries live in a separate repository
and what the native port uses in their place.

- Halo 2 game assets: maps, textures, models, audio or cinematics.
- The game executable (XBE) or a disc image.
- Microsoft Xbox SDK/XDK files: the compiler, libraries or headers.
- Anything from the physics library's SDK: headers, documentation, samples or
  source. The library's code here is recreated from the retail executable and
  named by what it does.
- Original or leaked Halo 2 source code.
- Leaked symbols, PDBs or linker maps. Names that came from such sources
  through a third-party dataset have been removed from the inventory, and
  names in the source that matched such sources have been renamed; see
  [PROVENANCE.md](PROVENANCE.md).
- Confidential or internal Microsoft, Bungie or 343 Industries material.

## Requirements

You can [build and check a fork](port/README.md#first-steps-for-work) on Linux
without game files or the Xbox SDK. To play or compare bytes with the original,
supply the files from your own copy of Halo 2 that you are legally entitled to use.

The project does not distribute the Microsoft Xbox SDK/XDK or any proprietary
Microsoft development tools. Contributors are responsible for ensuring that
any development tools they use are obtained and used lawfully. The
maintainers cannot provide, link to, or assist with obtaining proprietary
SDK/XDK materials. Byte-for-byte checking currently depends on the original
compiler, and no open-source toolchain can reproduce its output yet.
Analysis, documentation and review do not need it.

## Status

The decompilation is finished: every function of the game and of the physics
library matches byte for byte. The checker reports:

```
matched 11326 of 11326 game functions (2786206 of 2786206 bytes, 100.00%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
matched 12797 of 17654 functions in scope (3081202 of 3904218 bytes, 78.92%)
```

**The percentages measure bytes.** The [checker](tools/check.py) counts the game first,
then the physics library. The third line includes both and other libraries.
Of 18,525 entries in the [inventory](config/functions.csv), the [scope rule](tools/inventory.py)
keeps 17,654, excluding 586 exception-handling stubs and 285 Bink functions.
Here 35 other library functions match and 4,857 (823,016 bytes) remain unmatched.

The separate **[halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs)**
project by [@andrewnakas](https://github.com/andrewnakas) reports 5,687 library
functions matched byte for byte (929,424 bytes), including Bink.
The native port supplies replacements for the console libraries.

Every function is checked again before anything lands, so a match stays a match.
[docs/PROGRESS.md](docs/PROGRESS.md) is the record of how it went.

### What is still in work

Matching is done. What goes on is making it all easy to read, and the port:

| | Where it stands |
| --- | --- |
| The game's source, easy to read | Review and corrections are complete for 3,751 of 3,762 files. The [marks table](docs/TRACKER.md#how-a-file-is-marked) covers 3,751 files. Of those, 3,374 (90%) earned full marks from the first reader. The average was 4.81 out of 5. |
| The port's code, easy to read | Review and corrections are complete for 2,182 of 2,211 files: two strict readers went through each, and every remark that holds is mended. Four of the others wait for the contributor who looks after that part, and 25 are new files, nearly all of them tests, that have yet to be read. The [tracker](docs/TRACKER.md#how-a-file-is-marked) also has the marks from before the corrections. |
| The port, playable | The campaign has been played to its end on Windows and on Android. Split screen and map packs work on Windows, Linux, Android and the Mac. System link works on Windows and Linux, and between two copies on one Mac. On Android it is in too, off at the start, and waits for its first two real phones. [What works where](docs/TRACKER.md#the-port) |

**Full marks is a high bar:** a strict reader who has never seen the project
would not change a single thing in the file. The percentage says how many files
are there. It does not say how much of the port works, and a file without full
marks is mostly clear already, with one place that made the reader stop. A file
is finished when two such readers have gone through it and every remark that
holds is mended ([the rule](docs/TRACKER.md#when-a-file-is-finished)).

**[docs/TRACKER.md](docs/TRACKER.md) follows this from batch to batch,** and
[How to help](#how-to-help) has what is left to do.

## Recompiling for the original Xbox

For Windows, Linux, Android or Mac, see [Building the native port](port/docs/building.md).

With the Xbox SDK, `python tools/game_build.py` lists unresolved symbols.
Add `--stubs` to link the game. Add `--data` as well to compare starting
values with the retail XBE. Reachability is measured separately.

| Measured | Objects that compile | Links with the stub files | Symbols unresolved without the stubs | Functions with source not reachable yet | Named globals not at retail's starting value yet |
| --- | --- | --- | --- | --- | --- |
| 2026-12-02 | all 1883 | yes | 36 | 2357 | 186 of 1560 |
| 2026-12-04 | all 1884 | yes | 25 | 994 | 147 of 2499 |
| 2026-12-06 | all 1885 | yes | 17 | 104 | 85 of 2534 |
| 2026-12-07, after #1951 and #1953 | all 1886 | yes | 17 | 50 | 11 of 2573 |
| 2026-12-13, after batch 612 (#2071) and #2072 (r1474) | all 1888 | yes | 17 | 11 | 14 of 2740 |
| 2026-12-15, after batch 645 (#2117, r1509) | all 1890 | yes | 17 | 8 | 11 of 2740 |
| 2026-12-21, after batches 686 and 687 (#2218, #2219), #2199, #2220 and #2221 (r1577) | all 1890 | yes | 17 | 8 | 15 of 2739 |
| 2026-12-23, after batches 688 to 696 and 698 to 702, the contributors' pull requests up to #2296 and the port merges up to #2295 (r1625) | all 1892 | yes | 17 | 5 | 8 of 2723 |
| 2026-12-24, with every function matched, after the pull requests up to #2330 (r1645) | all 1895 | yes | 18 | 5 | 8 of 2725 |
| 2026-12-25, after the pull requests up to #2381 | all 1838 | yes | 18 | 5 | 8 of 2794 |
| 2026-12-26, after the pull requests up to #2488 and the mend of two calls into the port | all 1877 | yes | 18 | 5 (counted on 2026-12-25) | 8 of 2769 |
| 2026-12-27, after the pull requests up to #2499 | all 1929 | yes | 18 | 5 (counted on 2026-12-25) | 8 of 2767 |
| 2026-12-29, after the pull requests up to #2546 and the mend of a stand-in and a starting value | all 1929 | yes | 19 | 5 (counted on 2026-12-25) | 8 of 2762 |
| 2026-12-30, after the pull requests up to #2576 | all 1929 | yes | 19 | 5 (counted on 2026-12-25) | 8 of 2767 |
| 2027-01-02, after the pull requests up to #2612 | all 1929 | yes | 19 | 5 (counted on 2026-12-25) | 8 of 2767 |

The goal is 0 in the last three columns, apart from library code: the 19 symbols
still unresolved are all library code, which the console build takes from the
SDK and the native port replaces. Seven of the 8 globals are the physics
library's license data, left out on purpose.
[docs/RECOMPILING.md](docs/RECOMPILING.md) has the details, every measurement,
[what is needed now](docs/RECOMPILING.md#what-is-needed-now) and the plan of the
native port.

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

1. **A first match (done).** Rebuild retail functions with the XDK 5849
   compiler in LTCG mode, and find out whether their bytes can be matched.
   They can: custom calling conventions, deleted arguments and inlining
   decisions all reproduce. The test sources are in
   [tools/matching/first_match/](tools/matching/first_match/README.md).
2. **Project set-up (done).** The function inventory, the build with each
   source file's flags, the checker and the ready queue.
3. **Decompilation (done).** All 11,326 of the game's functions match, from
   the leaf functions up. What worked best on this build, such as fixing a
   callee's calling convention so its callers match, and the pitfalls (aligned
   locals, link order), is collected in
   [docs/DECOMPILING.md](docs/DECOMPILING.md).
4. **Readability (nearly done).** Functions, types, variables and source
   files have names from what the code does, and most functions a line that
   says it. [docs/READING_THE_SOURCE.md](docs/READING_THE_SOURCE.md) is the
   way in. [Guides and notes by subject](docs/README.md) link game behaviour
   to the source. [docs/RENAMES.tsv](docs/RENAMES.tsv) has the old names. The
   fields of the game's records have names, too, where the code shows what they
   hold. Two strict readers have gone through nearly every file, and what they found
   is mended; [the tracker](docs/TRACKER.md#at-a-glance) has the numbers. None of
   this changes a byte of the build.
5. **The physics library (done).** It was decompiled the same way, and all
   1,436 of its functions match. It was a prebuilt library compiled without
   LTCG, so it matched with plain per-file flags; see
   [docs/DECOMPILING.md](docs/DECOMPILING.md#the-physics-library).
6. **Whole-game build (nearly done).** The matched source, linked on its own,
   makes the complete game: every call, table and starting value comes from
   this repository. [docs/RECOMPILING.md](docs/RECOMPILING.md) tracks the
   last gaps.
7. **Native port (playable, being tested).** The game and physics library code
   from stages 3 and 5, with the console's libraries replaced by the native
   code in [port/](port/README.md). It runs on Linux and on Windows, with
   graphics through Vulkan or the processor, sound, music, films, gamepads,
   saves, split screen and system link. Testers play it on their own PCs
   ([#2316](https://github.com/kirklandsig/halo2-decompiled/issues/2316)), and
   what they find is mended here. The [Android app](port/android/README.md) has
   carried a tester through the whole campaign. On Macs with Apple Silicon the
   port is by [Scarlet-Noble](https://github.com/Scarlet-Noble), and early.

## Build and check

For a contribution, start with [which checks to run](CONTRIBUTING.md#working), [one port
test](port/README.md#which-port-test-to-run-first) or [a test for a function of the
game](tests/README.md#test-a-game-function-without-game-files).
The steps here set up the comparison with the original Xbox executable.

1. [Set up Python](CONTRIBUTING.md#working) and run
   `python -m pip install -r requirements-dev.txt`. If your system calls it
   `python3`, use that throughout.
2. Point the tools at your local files. The retail XBE from your own copy
   goes at `orig/default.xbe` (or set `RETAIL_XBE`), and the
   [XDK 5849](#the-target) `xbox` folder at `sdk/xbox` (or set `XDK_DIR` to that folder).
   See [Requirements](#requirements). Both folders are git-ignored and must
   never be committed.

   To read the XBE out of a disc image of your own copy, run

   ```
   python tools/xiso_extract.py "Halo 2.iso" orig default.xbe
   ```

   Check the printed SHA-256 against [The target](#the-target).

3. Set up your platform for the checker.

   - **Windows (Git Bash).** Run `export MSYS_NO_PATHCONV=1` to stop Git Bash
     rewriting the `/`-style arguments (such as `/O2`) that the compiler takes.
   - **Linux.** Put `wine` with 32-bit support on `PATH`. Run `wine --version`.
     Check the names in `bin/vc71` under the SDK's `xbox` folder. On a case-sensitive
     disk they must read `CL.Exe`, `Lib.Exe` and `Link.Exe`.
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
   `config/functions.csv`. It exits 1 even on clean `main`. Library function
   `0x2cb510` differs. Check all three `matched` counts against [Status](#status)
   and look for the final `address targets in` line.

   A clean build can compile several sources at once with
   `python tools/check.py --jobs 4`. To check selected addresses against the
   same full image, use e.g. `python tools/check.py --jobs 4 0x1a8080`.
   Use the hex address in the `// @retail` comment above the [function definition](src/ai/behaviors/actor_behavior.cpp).
   Read `MATCH`, `DIFF` or `MISSING` beside that address because the three
   `matched` totals include functions you did not recheck.
   Ordinary checks compile one source at a time by default. The link still
   runs once, in the same order. Extra workers help when several sources
   need compiling. Reduce the count if memory is tight.
   After an interrupted build, rerun the check in the same checkout. It
   waits for outstanding SDK writers and rebuilds unfinished outputs.
   Use a local filesystem for the checkout and build outputs. Recovery
   relies on OS file locks that survive the process that started the build.
   Use separate checkouts for simultaneous checking or permutation runs.
   Plain checks update `config/functions.csv` and `build/report.json` even
   when you select addresses. [`--fast`](docs/DECOMPILING.md#the-fast-check)
   replaces `build/report-fast.json` and leaves the inventory and main report alone.
6. To check an edit, follow [Working](CONTRIBUTING.md#working) from the first full check
   through the comparison of the two reports.

| Tool | Use |
| --- | --- |
| [xiso_extract.py](tools/xiso_extract.py) | List files on an Xbox disc image or extract the executable. |
| [disasm.py](tools/disasm.py) | Read the original instructions for one function. |
| [check.py](tools/check.py) | Build and compare marked functions with the original. |
| [game_build.py](tools/game_build.py) | [Link the whole game](#recompiling-for-the-original-xbox). |

See [all tools and example commands](tools/README.md) for the inventory, matching tools
and checks on the linked game, or [how to run the Python tests](tests/README.md).

## How to help

**Yes, there is still plenty to do,** for people who write code and for people
who don't.

| | Where we are | What is left |
| --- | --- | --- |
| Matching | done: every function of the game and of the physics library, and the library code [in its own project](https://github.com/andrewnakas/halo2-xbox-libs) | nothing |
| Readable source | 3,751 of 3,762 files [are finished](docs/TRACKER.md#when-a-file-is-finished) | fresh eyes: whatever still stops you. [The first reader's list](docs/tracker/open_files.tsv) shows where to look first |
| Readable port | 2,182 of 2,211 files [are finished](docs/TRACKER.md#when-a-file-is-finished) | the same, and new code as it comes in |
| The port itself | playable on four systems | system link on Android between real phones, and on two Macs; slow phones; untried hardware; a comparison with a real console |
| The whole-game build | links and is measured | [5 functions and one starting value](docs/RECOMPILING.md#what-is-needed-now) |

**Pick what fits you:**

| You have | You can |
| --- | --- |
| a PC, phone or Mac, and your copy of the game | [play a test build](#play-it) and tell [the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) how it ran, or [open a report](https://github.com/kirklandsig/halo2-decompiled/issues/new?template=port-test.yml). Unusual gamepads, headsets, Linux graphics cards and slow phones help most |
| an original Xbox and the game | compare it with the port side by side, in picture and sound. Testers have done it for single places, and each time it settled a question. Nobody has done it for a whole level yet |
| ten minutes and curiosity | open any file and read it. If something stops you, open an issue with the file and the line. That is a real contribution |
| some C, C++, Python or Java | make a file clearer: the source, or [the port](port/README.md#how-to-help) and its tests |
| experience with networks, graphics or phones | take a part of the port: [what is not done](port/README.md#what-is-not-done) |
| an interest in how the console itself worked | make its network, sound or graphics library readable in [halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs/issues): ten packages, each with what is left |
| an AI coding agent | [docs/START_HERE.md](docs/START_HERE.md) has a prompt that is ready to use |

To look into a tester's report, [find the function to check first](port/README.md#from-a-testers-report-to-the-code)
and try a small test. That needs none of the game's files.

**To make a file clearer:**

1. Open any file that you are curious about, or pick one from [the list of files that stopped
   the first reader](docs/tracker/open_files.tsv). Those remarks are worked in by now, so look
   for what still stops you.
2. [Make a branch in your fork](CONTRIBUTING.md#say-what-you-are-working-on). Open a draft pull
   request that names the file as soon as you have pushed your first change, so that nobody else
   takes it. Our automated lanes leave it alone then.
3. The game's compiled bytes must stay the same. See [what to run for comments
   or code](CONTRIBUTING.md#working) and [how to rename a function](docs/DECOMPILING.md#naming-and-readability).
4. For the port, keep the same behavior and follow [First steps for work](port/README.md#first-steps-for-work).

Every change is read and checked before it lands, and everyone who helps is
named in [The community](#the-community).

**New features belong in a project of your own.** Forks are welcome: this
repository stays the original game.

Details are in [CONTRIBUTING.md](CONTRIBUTING.md), including the
[contribution provenance policy](CONTRIBUTING.md#contribution-provenance).
Questions are welcome as issues or in the
[Discussions](https://github.com/kirklandsig/halo2-decompiled/discussions).

## The community

Thank you to everyone who took part. This is their work as much as anyone's. The
table counts merged pull requests on 2026-12-30; the list below it says what
each person did. Issues, analysis, reports, testing and unmerged work count too,
and are listed after it.

| Contributor | Merged pull requests | Work |
| --- | ---: | --- |
| [@andrewnakas](https://github.com/andrewnakas) | 382 | the hardest functions of the game and the physics library, the compiler's rules, tools |
| [@coldspear](https://github.com/coldspear) | 243 | matches across the game, tooling, analysis, the whole-game build |
| [@NiceLikeTryce](https://github.com/NiceLikeTryce) | 51 | the whole-game build's tables and links, rendering, tests |
| [@BirchWoodGod](https://github.com/BirchWoodGod) | 46 | matched ranges all over the game, network analysis |
| [@Banshee64](https://github.com/Banshee64) | 36 | the first recovered systems, from input to vehicles |
| [@ccgman123](https://github.com/ccgman123) | 36 | matches, careful near-miss notes, permuter and search tools |
| [@marioag0412](https://github.com/marioag0412) | 33 | matches and score cuts across the game, render-state analysis |
| [Scarlet-Noble](https://github.com/Scarlet-Noble) | 32 | the port for Macs, the whole-game build's classes and globals, tools |
| [@Roasted-Codes](https://github.com/Roasted-Codes) | 31 | the physics library, sign-in and session code, the whole-game build |
| [@ultragi-st](https://github.com/ultragi-st) | 27 | matches and big score cuts across the game, the tests on Windows |
| [@alosec](https://github.com/alosec) | 16 | behaviour fixes checked against retail, a macOS port |
| [@averycpawelek](https://github.com/averycpawelek) | 16 | the physics library, unit code |
| [@BrassMonkey71](https://github.com/BrassMonkey71) | 16 | unit, biped and AI code |
| [DigitalEpidemic](https://github.com/DigitalEpidemic) | 7 | matches, macOS support, faster checks |
| [allnewmike](https://github.com/allnewmike) | 5 | the window for the port's settings, the picture on Intel's graphics |
| [@RWayne93](https://github.com/RWayne93) | 3 | online messages, the creature death timer |
| [@kierzo89](https://github.com/kierzo89) | 2 | differential tests |
| [@mjshfrvstj-sys](https://github.com/mjshfrvstj-sys) | 2 | continuous integration, disc-image tests |
| [@mrv777](https://github.com/mrv777) | 1 | game-object analysis |

**The last hard functions.** [How it was finished](#how-it-was-finished) tells
of the last 82. In the middle of December it was still 117, and 73 of those
matches are
[@andrewnakas](https://github.com/andrewnakas)'s: more than everyone else's and
all the project's automated lanes' together. That includes the very last one,
0x206090, the contact physics of a vehicle's wheels, which landed on 2026-12-24
(#2330) with their code; the maintainers' lanes added its last operand orders.
0xb7430 fell to [DigitalEpidemic](https://github.com/DigitalEpidemic), 0x252554
to [@Roasted-Codes](https://github.com/Roasted-Codes), 0x1995a0 to
[slickwarren](https://github.com/slickwarren), and the other 41 to the
maintainers' lanes.

- [@andrewnakas](https://github.com/andrewnakas): about 330 matches, more than
  90 of them in the physics library, among them most of the hardest functions
  in the game.
  - **The console's libraries.** 5,687 functions matched in [halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs).
  - **The parts of the physics library that nobody sees.** With every function
    matched, the code that cleans up when a constructor fails still differed in
    71 of them. #2502 made 70 match, and the source simpler.
  - **The last hard functions.** Most were written again from the retail
    listing instead of patching the old near miss: 0x22cf0 (417 differences
    before), 0x1fe620 (373), 0x262ba0 (338), 0x127400 (336), 0x1f5c0 (296),
    0x17dd80 (296), 0x2922b0 (219), 0x294380 (164) and 0x19c7e0 (65); then
    nineteen in one landing on 2026-12-22, among them 0x74aa0 (633), 0x1eb8a0
    (567), 0xcd7b0 (476), 0x298370 (442), 0xda110 (420), 0xe01d0 (408),
    0x71730 (317) and 0x18ae80 (302); and the rest in the days up to
    2026-12-24, among them 0x1fc7e0 (1338), 0x1f6090 (1320, a biped actor's
    step along its path), 0xf3010 (942, the forces that drive a hovering
    vehicle), 0x7e210 (791), 0x10b850 (748), 0xf6d10 (534), 0x21a250 (495),
    0x184440 (471), 0xc1d90 (290), 0x4ac30 (245), 0x156090 (245, opening a
    film) and 0x1822f0 (238). Earlier ones include 0x10cf80, 0x2234e0,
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
  - **Tools and guides.** New permuter mutations and `tools/matching/permute.py --batch`,
    `tools/matching/retail_inlines.py`, `tools/matching/steer_lint.py`, and a guide to matching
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
  mutations, `masked.py`, the near-miss report, claim-aware `tools/matching/ready.py`, the
  ByteMatch report (then decomp.dev) and the hardening of the disc and XBE
  readers); analysis documents for the object core, weapons, surface lighting,
  the physics library, the Xbox Live logon and more; and, for the whole-game
  build, the UI lists' and widgets' classes brought to retail's, the object and
  item type definitions at retail's full size, the behaviour slot handlers'
  start-up masks, the physics library's service registrations and more.
- [@BirchWoodGod](https://github.com/BirchWoodGod): about 90 matches all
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
  matches in the physics library, and more than 200 of its functions in
  all: its collision-pair dispatch and collision agents, constraint
  serialization, motion steps, and the library's file streams and string
  helpers. Then session, sign-in, sound, particle and decal functions in the
  game, up to 0x252554 (#2209), and class tables of the whole-game build
  brought to retail's (#1758, #1785, #1790, #1792, #1794, #1844, #1966).
- [@ccgman123](https://github.com/ccgman123): matches in the game and the
  physics library (0x9d1c0, 0x1f3230, 0xd6790, 0xf0f90, 0x29f400, 0x26f060,
  0x755d0, 0x1de6d0, 0x2de0a0, 0x61ef0, 0x869a0, 0x1733e0 and more); score cuts
  and careful notes on what still differs in dozens of near misses; better,
  faster and more reliable permuter searches; tools that sweep a file's build
  flags and probe a function's frame; and the tools that keep disabled drafts
  out of the ready and open-work lists.
- [@marioag0412](https://github.com/marioag0412): matches across the game,
  starting with 0x1e3480 (an object's actor index) and taking in the global
  preferences, network voice, online tasks and AI code, big score cuts in
  render and tag-function code, notes on what still differs in a dozen near
  misses, and two reports the project acted on: the licence change of a
  project referenced here (#821) and the render-state section tails (#683).
- [@averycpawelek](https://github.com/averycpawelek): matches in the unit
  code and nearby (0xc7100, 0xe5840, 0xe2d80 and more) and near misses
  brought closer, then much of the physics library (about 150 matches there): its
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
  0x1ec690 and 0x2284c0. Later the Python tests on Windows (#2537), the
  comparison tests with the source's names of today (#2541), and the first trial
  of the port's update file on a real Windows PC (#2516, #2538).
- [@kierzo89](https://github.com/kierzo89): repairs to the retail
  differential tests, and recorded checks of the team-balancing code.
- [slickwarren](https://github.com/slickwarren): the match of 0x1995a0, one of
  the last hard functions, reached by also rebuilding the two library functions
  it calls (0x2cb510 and 0x2cbbf0), after notes on what still differed in it.
- [Scarlet-Noble](https://github.com/Scarlet-Noble): the whole port to Macs
  with Apple Silicon, from the compiler passes that give the game's four-byte
  addresses a place there to an app that a player double-clicks (#2357, #2358,
  #2375). Before that, notes on what still differs in 0x185be0, and for the whole-game build retail's virtual tables
  for the game engine event (#1983), `c_match_listing` (#1986) and the juggernaut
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
- [allnewmike](https://github.com/allnewmike): the window for the port's
  settings on Windows, `halo2-settings.exe` (#2572, #2578), its pages of keys
  (#2584), and its buttons that look for updates and start the game (#2588). They also found black blocks in the picture on an Intel Arc chip
  (#2536), with a video and a log, wrote the way that later layers of a surface
  are drawn on Intel's cards (#2569), and try switches with us to find the rest
  of the cause.

People who took part without a merged pull request of their own:

- [sudodan](https://github.com/sudodan): got the game to start and play on an
  iPhone 16 Pro Max, and shared a video of it (#792).
- [Urshak84](https://github.com/Urshak84): pointed out a mistake in this
  README's wording (#1144), fixed in #1145.
- [Fortune090](https://github.com/Fortune090): took on a range of the physics
  library's functions (#1115).
- [applesauceman](https://github.com/applesauceman): offered an early pull
  request (#49).
- [ConeLordDaytona](https://github.com/ConeLordDaytona): the first to play the
  Windows test build on a PC with a graphics card of its own, and heard that
  every sound played too slow and too low (#2316), fixed in #2320.
- [ClickedJD](https://github.com/ClickedJD): the first to play split screen and
  system link between two Windows PCs with the test build. They confirmed the
  sound fix and reported a second copy of every sound indoors (#2316); the mend
  is #2328, in the test build of 2026-12-24.
- [RealNameBrand](https://github.com/RealNameBrand): reported black stripes in
  dark places on a Radeon card, with the logs and tries that led to the cause
  (#2316); the mend is #2329, in the same build.
- [Tuko-Mas](https://github.com/Tuko-Mas): played with several copies in one
  System Link game, and with the Latin American Spanish voices, and asked for
  four gamepads on each PC (#2316), which the build after theirs has.
- [iSupersniper](https://github.com/iSupersniper): reported a virus scanner's
  false alarm (#2340) and looked at the next build with it.
- [RickyDub30](https://github.com/RickyDub30): the first to run the game on an
  Android phone and tell us how it went (#2385), and, as far as we know, the
  first to finish the campaign on one. Found that the camera turned slowly on a
  diagonal push of the stick, a bright line on the floor and what active
  camouflage cost.
- [TannTheMann96](https://github.com/TannTheMann96): found that the game could
  not start on a Retroid Pocket 6 (#2387), then confirmed the mend (#2391) with
  the first report of the console's speed on Android. Their clip of an Elite's
  shield led to a fault in our shaders (#2387, #2401).
- [kgrao18](https://github.com/kgrao18): ran the Mac app on an M1, and their
  log led to two faults in it (#2458), both mended in the build after.
- [dongdongdingding64-creator](https://github.com/dongdongdingding64-creator):
  asked for aiming by tilting the phone (#2497), which is in since Android build 15.
- [volatlaxolotl](https://github.com/volatlaxolotl): measured the Android app on
  a Galaxy A14 and asked for the wide picture and for buttons that can be
  changed (#2509). Both are in, and so are buttons that leave the game's counters
  of ammunition and grenades free.
- [rockman6554](https://github.com/rockman6554): found the phones on which the
  Android app cannot start yet (#2512), with the list of memory that shows why.
- [michaelmouton](https://github.com/michaelmouton): the first two levels on a
  laptop chip (Iris Xe), and a clear list of wishes for Windows (#2519).
- [firenova1283](https://github.com/firenova1283): found that an empty battle
  rifle reloads late while one goes on pulling the trigger (#2524). Their two
  videos helped to show that the port does this just as the original does.
- [denisirnazarov290-ai](https://github.com/denisirnazarov290-ai): sent the
  report from which we learned that phones with a small graphics chip and a new
  driver were given the slow way of drawing (#2526). They get the fast one now.
  They also asked for a faster camera by touch, which is a setting since build 19.
- [geminisaipro2000-alt](https://github.com/geminisaipro2000-alt): had no touch
  buttons at all on a POCO F6 (#2529). Their report led us to two faults that
  could hide them.
- [OpenRift412](https://github.com/OpenRift412): the tester with the most reports.
  They asked for keys of one's own choice (#2372), for aiming with the mouse
  (#2360, #2560) with a speed of its own while zoomed in (#2574), for an easier
  start (#2369), an update from within the folder (#2516) and a program for the
  settings (#2558). All of these are in. They compared the water of two
  multiplayer maps with a real console (#2581, #2582), reported that the game hung for
  some seconds after a skipped film (#2579), and found that map packs hid a map of the disc
  (#2587).
- [zgamesgen-svg](https://github.com/zgamesgen-svg): asked for a sharper picture on
  Android (#2568). They play on a Red Magic 11 Pro, where the console's 30 pictures a
  second are "more than fine".
- [hilderzelada77-cloud](https://github.com/hilderzelada77-cloud): asked for a
  choice of language on Android (#2556), which the app has now.
- [JeffEkisde](https://github.com/JeffEkisde): told us that no system link
  game could be made on Android (#2571), which led to the switch for it in build 26.
- [zay448345045](https://github.com/zay448345045): said how much the
  console's library code would help those who bring the game to other systems (#2496).
  It is matched in a project of its own today.
- [polyzitas](https://github.com/polyzitas): asked for touch buttons that a player
  can move and resize (#2548). The app has a page for that now.

If you took part and are not named here, or your entry leaves something out,
open an issue and it will be put right.

[@kirklandsig](https://github.com/kirklandsig) maintains the project: runs the
build, and reviews and merges every pull request. Much of the maintainer's own
decompilation ran in automated lanes driven by **Claude** (Anthropic), **Codex** (OpenAI) and **Gemini** (Google): AI coding
agents that write and tune the source under the same checks as everyone
else, with each batch reviewed before it lands. The same
lanes build the native port now. Many contributors use the same tools. The
techniques in [docs/DECOMPILING.md](docs/DECOMPILING.md) were worked out by all
of them, people and agents alike, and the commit history credits each change to
its author.

Want to be on this list? See [How to help](#how-to-help).

## Related projects

- [halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs) by
  [andrewnakas](https://github.com/andrewnakas): the library code in the retail
  program, decompiled to the same standard: all 5,687 functions match. The work
  goes on to make it as readable as the game's source, and help is welcome: each
  library has an [issue](https://github.com/andrewnakas/halo2-xbox-libs/issues) that says
  what is left.
- [halo2-recomp](https://github.com/dalves408/halo2-recomp) by
  [dalves408](https://github.com/dalves408): a static recompilation of the
  Xbox game (with title update 1.5) to native programs for Windows, Linux and
  Android. It translates the game's machine code automatically instead of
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

### Additional permission for other development kits

A port to another platform, such as the Xbox 360, can need the libraries of that
platform's own kit. As a second additional permission under section 7 of the GPL:

If you modify this program, or any covered work, by linking or combining it
with the libraries of a platform's software development kit (or modified
versions of those libraries), containing parts covered by the terms of their
licenses, the licensors who grant this permission give you additional
permission to convey the resulting work.

A platform is any game console, phone, computer or operating system. Its
software development kit is the one that its maker provides for writing programs
for it.

This permission covers only those libraries. The project's own code stays
under the GPL. It gives you no rights in anybody's development kit.

These licensors grant it:

- [kirklandsig](https://github.com/kirklandsig), for all of their own work here
- everybody whose contribution is merged after 31 December 2026
  ([CONTRIBUTING.md](CONTRIBUTING.md#licence))
- the contributors who agree to it in
  [#2591](https://github.com/kirklandsig/halo2-decompiled/issues/2591), for all
  of their contributions. So far:
  - [ultragi-st](https://github.com/ultragi-st)
  - [andrewnakas](https://github.com/andrewnakas)

What was merged before the change to the GPL on 27 October 2026 is CC0 and needs
no permission. The contributions of everybody else have the permission for the Xbox Development Kit
alone, until their authors agree.
