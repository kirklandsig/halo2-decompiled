# Where the work stands

Every function of the game matches since 24 December 2026, and
[PROGRESS.md](PROGRESS.md) is the log of how that went. This page follows what
came after it: making the source and the port easy to read, and making the
port play well. Each batch of work that changes a number updates it here.

## At a glance

| | Done | Measured by |
| --- | --- | --- |
| The game's functions | 11,326 of 11,326 | the original compiler gives the same bytes |
| Havok, the physics library | 1,436 of 1,436 | the same |
| The console's library code, by [@andrewnakas](https://github.com/andrewnakas) in [halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs) | 5,687 of 5,687 | the same, checked there |
| Source files with full marks from the first reader | 3,374 of 3,751 (90%) | [reading them](#how-a-file-is-marked) |
| Source files with full marks from both readers | 1,332 of 3,751 (36%) | the same |
| Source files that are [finished](#when-a-file-is-finished): two different readers, every reason that holds mended | 3,751 of 3,762 (99.7%) | the same, and each reason checked against the code |
| Port files with full marks from the first reader | 517 of 1,730 (30%) | the same |
| The port | the campaign, split screen and system link are playable | [testers](#the-port) |

## What the percentage means, and what it does not

It is the share of files in which a strict reader, who had never seen the
project, **would not change a single thing**. One name that made the reader
stop for a moment is enough to miss it.

- **It does not say how much of the port works.** The port plays the game from
  its first level to its end; [the table below](#the-port) has the systems.
- **It does not say that the other files cannot be read.** A 4 means clear, with
  one obstacle, and no file has less than a 3. In the source the obstacles behind
  these marks are mended by now; the marks were given before that.

| Mark | The game's source | The port |
| --- | ---: | ---: |
| 5, nothing to change | 3,374 (90%) | 517 (30%) |
| 4, one obstacle | 31 (1%) | 760 (44%) |
| 3, some work to understand | 346 (9%) | 453 (26%) |
| 2 or 1 | 0 | 0 |
| **Average** | **4.81 of 5** | **4.04 of 5** |

We set the bar there on purpose. This is meant to be the lasting record of the
game, so "good enough" is not the goal: no remark that holds stays open, in any
file ([when a file is finished](#when-a-file-is-finished)).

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
files of the port are not in the counts yet.

**Eleven files of the source stand apart.** Four hold stand-ins for library
functions, and seven belong to the start of the physics solver. Only Anthropic's
models have read them, and three of the seven stay word for word as they are, on
purpose. Until 29 December 2026 this page did not count 28 files, mostly small
headers that had just come from splitting larger ones.

### When a file is finished

**Two different readers have gone through it from the first line to the last,
every reason they gave has been checked against the code, and every reason that
holds has been mended.**

Until 28 December 2026 the rule was a 5 from both, so a file was read anew until
it got one. That had no end: a strict reader nearly always finds one more thing
to say, and in the last two rounds only about one open file in six reached its
5. So the marks are still counted and shown here, but a file no longer waits for
one. To see that the new rule keeps what it promises, a fresh reader looks at a
sample of the finished files, and a reason that holds there opens the file
again.

**The first sample, 28 December 2026:** one finished file in twenty, 134 in all,
drawn by lot, went to a reader who had not seen them.

| Mark | Files |
| --- | ---: |
| 5, nothing to change | 42 (31%) |
| 4, one obstacle | 84 (63%) |
| 3, some work to understand | 8 (6%) |
| 2 or 1 | 0 |

Most reasons were a sentence that could say a little more. But about one file in
twenty still had something that made the reader work. So all finished files got
one more reading. It made 3,288 proposals, a second reader held each one against
the code, and the 1,509 that it confirmed are in since 29 December 2026. That
reading was the last one: the source is as clear as we know how to make it.

## The game's source

| Date (UTC) | Files | 5 from the first reader | 5 from both |
| --- | ---: | ---: | ---: |
| 2026-12-26, 23:00 | 3,721 | 1,616 (43%) | 1,085 (29%) |
| 2026-12-27, 08:00 | 3,721 | 2,489 (67%) | 1,082 (29%) |
| 2026-12-27, 11:30 | 3,744 | 2,910 (78%) | 1,070 (29%) |
| 2026-12-27, 15:30 | 3,744 | 3,132 (84%) | 1,070 (29%) |
| 2026-12-27, 17:30 | 3,744 | 3,241 (87%) | 1,070 (29%) |
| 2026-12-27, 20:33 | 3,744 | 3,324 (89%) | 1,069 (29%) |
| 2026-12-27, 22:08 | 3,744 | 3,391 (91%) | 1,068 (29%) |
| 2026-12-28, 15:43 | 3,744 | 3,389 (91%) | 1,067 (28%) |
| 2026-12-28, 20:41 | 3,737 | 3,382 (91%) | 1,524 (41%) |
| 2026-12-29, 07:05 | 3,729 | 3,374 (90%) | 1,651 (44%) |
| 2026-12-29, 09:23 | 3,751 | 3,374 (90%) | 1,333 (36%) |

The second reader starts when the first one is through, so its number follows
later. A file that is changed loses its marks until somebody reads it again. The
last corrections touched over a thousand files, and so the number for both fell
on 29 December. Every change on the way has to leave each function's bytes as they are.

## The port

The port's own code is marked by the same rule. It began later:

| Date (UTC) | Files | 5 from the first reader | Average mark |
| --- | ---: | ---: | ---: |
| 2026-12-27, 01:00 | 1,647 | 243 (15%) | 3.73 |
| 2026-12-27, 12:30 | 1,720 | 342 (20%) | 3.87 |
| 2026-12-27, 17:30 | 1,738 | 522 (30%) | 4.04 |
| 2026-12-29, 11:18 | 1,730 | 517 (30%) | 4.04 |

What a player gets on each system:

| | Windows | Linux | Android | Mac |
| --- | --- | --- | --- | --- |
| Download | [test build](../README.md#play-it) | build it from source | [test build](../README.md#play-it) | [Scarlet-Noble's builds](https://github.com/Scarlet-Noble/halo2-decompiled/releases) |
| The campaign | played to its end by testers | the port's own test driver plays its levels | played to its end by a tester | early: levels can be played |
| Split screen | up to 4 | up to 4 | up to 4, with gamepads | early |
| System link | up to 16 | up to 16, Windows and Linux mixed | not yet | new: tried with two copies on one Mac |
| Map packs you own | yes | yes | yes | early |
| Films and music | yes | needs decoders | yes | early |

In work now:

- a switch for the wide picture and a page for the controller's buttons in the
  Android app
- fewer short stops on slow phones
- what testers write in
  [the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316)

[port/README.md](../port/README.md#what-is-not-done) lists what is not done,
and [how the port differs from the original](../port/README.md#how-it-differs-from-the-original-and-why)
says which settings change the game and why each is off until you ask.

## Pick a file

[tracker/open_files.tsv](tracker/open_files.tsv) lists every file that is not
finished, with its mark and what stopped the reader: a name, a comment, a
number without a meaning, one thing written twice, a function that does too
much. Take any of them.
[How to help](../README.md#how-to-help) says how to go on, for the source, the
port and everything else.
