# Where the work stands

Every function of the game and the physics library matches.
[PROGRESS.md](PROGRESS.md) records that work. This page tracks how easy
the code is to read, [what you can play](#the-port) on each system and
[where to help](#pick-a-file).

## At a glance

| | Done | Measured by |
| --- | --- | --- |
| The game's functions | 11,326 of 11,326 | the original compiler gives the same bytes |
| The physics library | 1,436 of 1,436 | the same |
| The console's library code, by [@andrewnakas](https://github.com/andrewnakas) in [halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs) | 5,687 of 5,687 | the same, checked there |
| Source files with full marks from the first reader | 3,374 of 3,751 (90%) | [reading them](#how-a-file-is-marked) |
| Source files with full marks from both readers | 1,332 of 3,751 (36%) | the same |
| Source files that are [finished](#when-a-file-is-finished): two different readers, every reason that holds mended | 3,751 of 3,762 (99.7%) | the same, and each reason checked against the code |
| Port files with full marks from the first reader, before the corrections | 517 of 1,730 (30%) | the same |
| Port files that are [finished](#when-a-file-is-finished) | 2,125 of 2,129 (99.8%) | the same |
| The port | the campaign, split screen and system link are playable | [testers](#the-port) |

## What the percentage means, and what it does not

The percentages for full marks count files in which the reader
**would not change a single thing**. One unclear name can cost a file
full marks. The percentage of [finished files](#when-a-file-is-finished)
counts files whose review and corrections are complete.

- **It does not say how much of the port works.** The port plays the game from
  its first level to its end; [the table below](#the-port) has the systems.
- **A file can be clear without full marks.** A 4 means clear, with one
  obstacle. No file in the table below scored less than 3. The table shows
  the first reader's marks. The obstacles behind the marks below 5 are mended
  by now, and nobody gave new marks after that.

| Mark | The game's source | The port |
| --- | ---: | ---: |
| 5, nothing to change | 3,374 (90%) | 517 (30%) |
| 4, one obstacle | 31 (1%) | 760 (44%) |
| 3, some work to understand | 346 (9%) | 453 (26%) |
| 2 or 1 | 0 | 0 |
| **Average** | **4.81 of 5** | **4.04 of 5** |


## How a file is marked

A reader who has never seen the project reads the file from its first line to
its last, as somebody who wants to understand and change it, and gives a mark:

| Mark | Meaning |
| --- | --- |
| 5 | the subject was clear at once; I would change nothing |
| 4 | clear, with one obstacle that cost me a moment |
| 3 | I understood it, but had to work for it |
| 2 | I understood parts only |
| 1 | I did not understand it |

A mark below 5 needs a reason that somebody can act on: the line, what stands
there and what should stand there. The next batch works on those reasons.

The readers are AI models, not people, and each starts without any memory of
the work: the first is OpenAI's, the second Google's or Anthropic's. A file that
is changed later can lose its mark, so a number here can also go down. Some
files of the port came after the first reading and are not in the table.

**Eleven files of the source stand apart.** Four hold stand-ins for library
functions, and seven belong to the start of the physics solver. Only Anthropic's
models have read them, and three of the seven stay word for word as they are, on
purpose. These eleven count toward the 3,762 source files, but the tables
of marks cover the other 3,751.

**Ninety-two files of the port had readers of one maker only.** They deal with
the player's own executable or check the others, and only Anthropic's models
have read them, three times and each time without any memory of the time
before. The remarks on the four files that are not finished, two for the Mac and
two for ARM, wait for Scarlet-Noble, who looks after that part.

### When a file is finished

A file is finished when two different readers have read it in full, somebody
has checked each proposed change against the code and all the changes that
proved necessary have been made. Neither reader has to give it a 5.

A fresh reader checks a sample of finished files. If the code bears out a
new objection, the file opens again.

## The game's source

[At a glance](#at-a-glance) gives the current counts. Both readers have gone
through all 3,751 files. A change can cost a file its marks until it is read
again. Every change must preserve each function's bytes.

## The port

The port's code gets [the same marks](#how-a-file-is-marked) as the
game's source. The table below shows what you can play on each system.

| | Windows | Linux | Android | Mac |
| --- | --- | --- | --- | --- |
| Download | [test build](../README.md#play-it) | build it from source | [test build](../README.md#play-it) | [Scarlet-Noble's builds](https://github.com/Scarlet-Noble/halo2-decompiled/releases) |
| The campaign | played to its end by testers | the port's own test driver plays its levels | played to its end by a tester, at full speed on fast phones | early: the first levels played by hand |
| Split screen | up to 4 | up to 4 | up to 4, with gamepads | early |
| System link | up to 16 | up to 16, Windows and Linux mixed | new: over Wi-Fi, off at the start, untried between real phones | new: tried with two copies on one Mac |
| Map packs you own | yes | yes | yes | early |
| Films and music | yes | needs decoders | yes | early |

Android's **Settings** include [Wide picture](../port/android/docs/playing.md#the-wide-picture)
and [Controller buttons](../port/android/docs/playing.md#the-controllers-buttons).

Work still in progress:

- fewer short stops on slow phones
- mending differences found against the console's sound, network and graphics libraries in an emulator
- what testers write in
  [the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316)

[port/README.md](../port/README.md#what-is-not-done) lists what is not done,
and [how the port differs from the original](../port/README.md#how-it-differs-from-the-original-and-why)
says which settings change the game and why each is off until you ask.

## Pick a file

[tracker/open_files.tsv](tracker/open_files.tsv) lists the files that scored
below 5 on the first reading, and most rows say what stopped the reader.
The finished files among them have been corrected since then, and nobody has
marked them again. So read a file as it stands and look for what still stops you.
[How to help](../README.md#how-to-help) says how to go on, for the source, the
port and everything else.
