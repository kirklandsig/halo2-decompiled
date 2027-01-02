# port/compat/not_x86: the game on ARM

For building the game for an ARM processor. Its source has x86 instructions between the C++ lines, and this folder lets
another processor's compiler take it without a change in the repository's source. There are two kinds of ARM program:

- [32-bit ARM Linux](#how-far-it-comes) in an emulator.
- [64-bit ARM with four-byte addresses](docs/arm64.md#where-the-two-meet) for Linux,
  [Android](../../android/README.md#build) and [the Mac](../../macos/README.md#how-it-works).

**How it works.** The compiler reads copies of the source files, in which each assembly block is a call of a C body. The
objects keep Microsoft's layout, so the records have the console's sizes. [Another processor: ARM](../docs/arm.md)
says why each part is as it is.

## The files

| File | What it is for |
| --- | --- |
| `source.py` | Prepares copies for ARM. It replaces inline assembly with C calls, marks shared values volatile and corrects declarations that rely on the x86 calling convention. `source.py OUT --list` prints each change. |
| `emmintrin.h`, `xmmintrin.h` | the vector calls that the port's own C files make, in plain C. On the include path of a build for another processor only |
| `x86_names.h` | clang's names of single x86 instructions that the port's C files use, put in front of each of them |
| `link_arm.py` | the whole game for either kind of ARM, out of a PC link's folder: the folder `build/port/TAG` that `port/link.py --tag TAG` leaves, which has the order and the names of the objects |
| `made_of.py`, `made_of_test.py` | the list of the files that a link was made of. The tests of a link and the builder of the app refuse one if such a file has changed |
| `same_answers.py`, `same_answers.c` | thousands of the game's own functions called with the same made-up values on a PC and on each kind of ARM, and the answers compared bit for bit |
| `same_levels.py` | the levels of the campaign, or a game of each type for four on one screen, played on a PC and on ARM by the same made-up presses, and the game's state compared after every tick |
| `console_floats.py` | rounds the game's floats [where the console does](../docs/float_rounding.md), between the steps that make an ARM object |
| `arm64.py` | the step that makes 64-bit objects with 4-byte addresses of clang's intermediate form |
| `arm64_test.py`, `arm64_test.c`, `arm64_test.h`, `arm64_test_game.cpp` | a small program of both kinds of 64-bit code, and what they hand each other |
| `low_memory.c` | the stacks, the heap and the start of a 64-bit program whose game code has 4-byte addresses |
| `loader.c` | a 64-bit program that carries the game inside itself and puts it where there is room |
| `app.h`, `app.c`, `app_*.h`, `app_*.c`, `app_*_test.c`, `app_test_library.h` | the game as a library that a running app loads, and its tests ([A library loaded by a running app](docs/app_library.md)) |
| `family_test.py` | headless tests of the 64-bit link's objects, with the game's layout on the calling side |
| `film_in_app.py` | makes the film with sound that the app's library plays in its tests, and listens for it |
| `game_c.h`, `host_test.c`, `counts_test.c` | the game-side C declaration, Linux calls made only by tests, and the graphics tests' four-byte copies of host counters |
| `source_test.py`, `same_answers_test.py` | the tests of `source.py` and of `same_answers.py` |
| `qos_test.cpp`, `qos_test_host.c`, `gamepad_test_host.c` | the network probes on a made-up socket and clock; for the runtime's gamepad test, event files that pass for devices |

## What it needs

On an x86 PC with Linux: clang and lld 18 with the LLVM tools (`llvm-objcopy`,
`llvm-nm`), what `port/link.py` needs for a PC link, and from Debian's or Ubuntu's
packages `qemu-user`, `libc6-dev-armhf-cross` and `libstdc++-13-dev-armhf-cross` (for 64
bits the same two with `arm64` in the place of `armhf`). An ARM program is started with

    qemu-arm -L /usr/arm-linux-gnueabihf PROGRAM

A program that starts itself again (the port does so where a fixed place in memory is
taken) cannot do that there: the system would have to know the emulator for ARM
programs (`qemu-user-binfmt`).

## The order

Each step uses only what the one before has shown to work. The first six need no
game data.

| | Step | What it shows | First look when it fails |
| --- | --- | --- | --- |
| 1 | `python3 port/compat/x86_in_c_test.py --arm` | [assembly replacements and vector calls](../README.md#the-tests) at two optimization levels, by a sum of all answers | each sum names one body or call. A difference in a NaN alone can be its sign on ARM |
| 2 | `python3 port/compat/float_unit_test.py --arm` | that a float is rounded where the console rounds it: small functions on both kinds of ARM, held against checksums of what the console's code makes of them | the pattern's name, then what `console_floats.py` makes of its text |
| 3 | `python3 port/probe.py --compiler clang --target arm --objects` | that every file of the game compiles and keeps Microsoft's sizes | the first error of the file, by kind |
| 4 | `python3 port/compat/not_x86/same_answers.py --kinds arm` | that the game's own functions answer as on a PC, each by itself ([more](docs/same_answers.md)) | `--show NAME TRIAL` for a function in the list `differ-arm.tsv` |
| 5 | `python3 port/runtime/arm_test.py` | that a game object and the port's C code agree on how to call each other: numbers, 64-bit numbers, structures, text, threads, files | a family at a time, beginning with `clock_threads` and `files` |
| 6 | `python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG`, then `python3 port/compat/not_x86/link_arm.py --pc TAG` | Look for `0 names missing`. The 32-bit ARM link leaves out `work-call.o`, the PC counter for sound work calls. | `build/port/arm/link.log`: a name with an x86 convention's letters or `@N` belongs to a port file that does not take its names from `symbol_names.h` |
| 7 | the program with the settings of a PC run (`HALO2_PORT_DRIVE_D`, `HALO2_PORT_XBE`, `HALO2_PORT_ROOT`, a gamepad script) | the start: the fixed memory, the static constructors, the first files | [the crash report](docs/finding_faults.md) (`runtime/arm_faults.c`) |
| 8 | the same as far as the main menu, then the first level | the threads, the drawing, the sound | the picture files (`HALO2_PORT_FRAME_FILE`) beside a PC run's |
| 9 | `python3 port/compat/not_x86/same_levels.py --data DIR --xbe FILE`, with `DIR` and `FILE` as in [port/play](../../play/README.md#running-it). `--split-screen` for the other games | that a level goes as on a PC, tick by tick | the table that parts first, in the summary; [Two builds compared](../../checks/docs/two_builds.md) says how to go on from there |

## How far it comes

This is the 32-bit program in the emulator; [64-bit ARM](docs/arm64.md#how-far-the-linux-programs-come) has the other.
It starts, draws its title, takes a new profile through the name keyboard, shows the main menu with the PC's picture,
plays the opening of the campaign's first level to its end, and goes on into the room where the player is asked to look
up. Nobody has played it from there. It plays no films, for want of an ARM libavcodec.

The emulator is slow: the first level begins some minutes after the start. Draw a picture only every 10 to 20 seconds
(`HALO2_PORT_DRAW_FRAMES=20s`) and leave 35 seconds between two presses in the menus. With every frame drawn no press
meets its screen.

The state of a level is the PC's. `same_levels.py` compares a run on a PC and one on 64-bit ARM tick by tick. The random
seed, the objects and their places are equal in every one:

- through the first 400 ticks of all 15 levels of the campaign, with a player who walks, turns and shoots;
- in a game of each of the seven types for four players on one screen, each on another map, 7,560 ticks in all;
- in the campaign's second level from its start to its end and on into the fights of the third, in the twelfth level for
  33,200 ticks, in the fourth for 32,200, in the seventh and the eighth for 10,500 each and in the sixth for 8,800; on 32-bit
  ARM in the tenth for 19,100. Here the presses were kept from plays on a PC and given to the ARM program again. That took a
  changed copy of the recorder (`port/checks/host/states.cpp`), which the repository does not have.

These differ:

- lights, effects, particles, trails and sounds, as they do between two runs of one PC program;
- a few bytes in the records of actors and of the places they fire from, for the same reason: a place on a path has two
  bytes after its first number that the game never sets or reads. A vehicle has such a word too (`ground_bsp_key`): the
  game sets and reads it only where the vehicle stands on an object. It shows in the sum of the objects;
- antennas and the surfaces of liquids. Only a drawn picture moves them, and the emulator draws fewer;
- the last digits of a number near zero, for a single tick now and then: how fast a unit turns its look
  (`look_angular_velocity`), at 7e-9. It is made with an arc cosine, which the PC's program takes from the processor's own
  instructions and ARM's from its C library.

**The clock can take an ARM run another way.** A script that waits for a line of speech goes on once the sound device has
played it (`sound_impulse_slot_release_on_completion` in the game's source), and the device goes by the clock. The emulator
often runs fewer than 30 ticks a second, so the line ends some ticks early. A busy PC makes that worse: of four runs into
the second level on one, two parted, at ticks 548 and 610. The scripts' threads (`hs_thread` in the summary) part first and
the objects some ticks later. Run it again on a quiet PC before looking for a fault: what ARM's arithmetic does wrong comes
at the same tick each time.

## What is surprising here

- **A call through a pointer of another type** can go wrong on ARM where it does not on a PC: floats and whole numbers
  go in different registers ([how such a fault shows](docs/finding_faults.md)).
- **The emulator says nothing about the order in which threads see memory**, and nothing about speed.
- **A test of a link builds its own part from the tree.** Beside an older library the two parts have the same record laid
  out in two ways, and the program crashes at address zero as it starts. So `link_arm.py` writes `made-of.tsv` beside
  each program, and the tests ask for a new link when a file in it has changed.
- **A C++ function that returns a float returns a `double`** in ARM objects, unrounded as on the
  console, so C code that calls one [declares a
  `double`](docs/arm64.md#how-the-two-kinds-of-code-call-each-other).

## Not done

- A network game between an ARM device and a PC. In the emulator the 64-bit program has played whole games with a PC's on one
  computer, as host and as guest, and both ended with the same scores. [The test](../../online/docs/tests.md#the-full-house-test)
  has no setting for an ARM copy; its program was linked by hand.
- A real 32-bit ARM processor. On 32-bit ARM the vertex programs run as plain loops, and the software path draws four
  pixels at once, not eight.
- The second view of the graphics memory lies at 0xf3145000. A 32-bit kernel gives a program nothing above about
  0xbf000000, so there it has to be somewhere else. Under a 64-bit kernel and in the emulator the place is free.
- `arm_test.py memory` tries two checks that fail in the emulator, which gives memory just freed to somebody else.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Finding a fault on ARM](docs/finding_faults.md) | a crash report read, a fault without a crash, what to compare with a PC |
| [The game's functions beside a PC](docs/same_answers.md) | functions called one by one, and why some differ |
| [64-bit ARM](docs/arm64.md) | how the two kinds of code call each other, what lies below 4 GB, build and run |
| [A library for a running app](docs/app_library.md) | memory and calls shared by all apps. See [Android's extra calls](../../android/docs/app_calls.md#the-apps-calls) |
