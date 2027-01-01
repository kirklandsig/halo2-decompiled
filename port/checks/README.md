# port/checks: the game under the compiler's own checkers

This folder builds the game with run-time checkers and plays it under them, to find faults in the game's code that a PC
shows and the console hid. Two are clang's own, and the third has its calls from clang and the rest from this folder:

- the **address checker** (clang's AddressSanitizer): a read or a write past the end of a block of memory, of a variable
  on the stack or of one
  of the port's globals; a use of memory after it was freed; a use of a function's variable after it returned; and,
  with this folder's marks, a use of a record of the game's own pools after it was given back, an access past an entry
  of its page caches or past a block of its heaps, and one of a level's data that is not loaded;
- the **undefined-behavior checker** (clang's UndefinedBehaviorSanitizer): a shift by the type's width or more, a signed
  sum that does not fit, an integer division
  by zero, a use of a null pointer, an index past the end of an array, a float too large for the whole number it is
  turned into, a bool that holds neither 0 nor 1; and, by name, a value at an address its type does not allow. With it
  go the promises of the game's own source (`__assume`), which no compiler checks;
- the **race detector** (the calls of clang's ThreadSanitizer, with `races.c` in the place of its library): two
  threads reaching the same bytes in no order, with at least one write and at least one access the detector treats as
  plain. The console had one processor, on which two threads were seldom in each other's way; a PC runs both at once.

From the repository's root:

    python3 port/checks/run.py --address --undefined -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --threads -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --address --undefined --build-only       # the program alone
    python3 port/checks/run.py --sort LOG...                            # sort reports that are there
    python3 port/checks/states.py --data DIR                            # two builds of the game, compared tick by tick
    python3 port/checks/menus.py --part menus --data DIR                # the menus' paths under the checkers

What follows `--` goes to `port/play/run.py` as it is. A failed play returns its own status. Otherwise a new finding or
[an incomplete run](docs/how_it_works.md#two-threads-at-once) gives 1 and a clean run gives 0. With no checker asked
for, the program is the port's own.

## How it works

`port/link.py` builds the game unchanged. `run.py` hands the checkers' options to every compiler call through a setting
of the compiler's own driver. The address checker knows the host's blocks by itself; most of what the game makes lives
in memory it cuts up itself, so [this folder marks that by hand](docs/how_it_works.md#the-games-own-memory): the linker
puts a function in front of each game function that hands such memory out or takes it back.

`known.tsv` lists the places that are known, each with its reason: `console` (the console does the same), `harmless`,
`port` (the port's own code) or `open`.
[Some findings need no row](docs/how_it_works.md#what-a-run-leaves-and-the-list). A new finding fails the command.

## The files

| File | What it is for |
| --- | --- |
| `run.py` | the command: builds the game with the checkers, plays it and has the reports sorted |
| `reports.py`, `known.tsv` | reads the checkers' reports and sorts them against the list of what is known |
| `menus.py`, `menus_runner.py` | the menus' paths under the checkers; what puts the checkers into the game of each path |
| `states.py`, `states_compare.py`, `states_windows.py` | the same play on two builds, or once on a checked one; the comparison; the Windows program |
| `checks.c`, `marks.h`; `pools.c`, `page_caches.c`, `heaps.c`, `level_data.c` | how the address checker starts; the marks on the game's own memory, a file for each kind |
| `races.c`, `races_linux.h`, `races_windows.h`; `race_reports.py`, `races_left_out.txt` | the race detector, and what it has of each system; the reader of its reports, and the files it does not look at |
| `promises.c`, `undefined.c` | the reports of broken promises, and of the checker in a Windows program |
| `host/` | what is linked into some of these games only: the state writer (`states.cpp`), its gamepads and menu presses, the thread start; and a clock for the programs of a test (`command_clock.c`) |
| `test.py`, `*_test.py`, `*_test*.c*`, `pools_test_level.h`, `testing.py` | the tests, a file for each subject, and what they share |

## The options

| Setting | What it does |
| --- | --- |
| `--address` | the address checker, and the game's own pools, page caches, heaps and level data marked for it |
| `--undefined[=LIST]` | the undefined-behavior checker: `shift`, `overflow`, `divide`, `null`, `bounds`, `float`, `bool`, `promises`, or the list given. Three more by name only: `alignment` and `shift-base` (a value at an odd address, a negative number shifted left: in the game's files these go to [a table by function](docs/odd_addresses.md) and need no row in the list) and `return` (a function that ends without a value: the checker stops the program there) |
| `--threads` | [the race detector](docs/how_it_works.md#two-threads-at-once), by itself: it has not been made to work beside another checker |
| `--no-pools` | with `--address`: leaves out the marks on the game's own memory. The thread start is still replaced |
| `--game-opt L` | the game files' optimization level (1 with a checker: [why](docs/how_it_works.md#how-the-checked-game-is-made)) |
| `--tag T`, `--name N`, `--jobs J` | the build's folder under `build/port`, the run's under `build/checks` and `build/play`, files compiled at once (6). Two runs at once need a tag each |
| `--known FILE` | another list than `known.tsv` |
| `--command` | what follows `--` is another command of the port's, such as the test of a folder: see [The port's own tests](#the-ports-own-tests) |
| `--build-only`, `--sort LOG...`, `--dry-run` | build without playing, sort existing reports, or show commands and settings. `--sort` skips unreadable logs and writes reports even with `--dry-run`. With `--command`, a dry run can compile helpers |

A checked game also reads variables that begin with `HALO2_PORT_CHECKS_` ([Settings](../docs/settings.md)).

## The port's own tests

What a gamepad or another copy of the game sends can be cut short or make no sense, but in a played game it is all in
order. The tests of `runtime/`, `online/` and the other folders send the rest. With `--command` such a test runs as it
is, with the checkers in each of its compiler calls, and the reports of all its programs are sorted as a game's are:

    python3 port/checks/run.py --address --undefined --command -- python3 port/runtime/test.py
    python3 port/checks/run.py --threads --command -- python3 port/runtime/test.py

A new finding gives 1. A failed test with no new finding gives 3. With `--threads` and no logs, the test's failure
status stands, or a success becomes 1. The test's own answer counts without the checkers only: the address
checker takes half a gigabyte of a 32-bit program's addresses, which a test may count, and changes the instructions that
a test may look for. Three kinds are left out: `float` and `bool`, for which `port/compat/msvc_runtime.c` has functions
of its own, and the `promises`. The graphics tests run out of addresses with the address checker.
The undefined-behavior checker found nothing there. The Windows parts link only with the race detector.
A test builds in a folder of its own name, so one that runs under two checkers at
once needs a checkout for each. One that builds the whole game, as `online/system_link_test.py` does, needs the words of
the checked game's build too, each after its own `--link-arg=`, from `--game-opt` on in what
`run.py --address --undefined=shift,overflow,divide,null,bounds --build-only --dry-run` says. The race detector does
without.

`port/compat/two_forms_test.py` and the three tests of limits beside it (`network_limits_test.py`,
`file_limits_test.py`, `level_limits_test.py`) have findings on purpose, in the forms without the port's part. The logs
in `build/checks/NAME/` name the program of each report. For the tests of limits its name ends in `00` for such a form
and in `10` for the port's.

`port/link/start_test.py` has one that is no fault, "Joining already joined thread": it tests the file with which the
port starts a thread past the address checker. A checked game has `host/thread_start.c` in that file's place.

In `port/window/test.py` the runs on a made-up window library end at once with status -11 and no report. The test
has the linker put its own `dlsym` in front of every call, and the address checker, which asks for it before the program
has begun, gets that one too. Nothing of those runs is looked at. Under the race detector they run. The test's two
programs for the compiler's own race detector do not build beside a checker.

## Tests

    python3 port/checks/test.py
    python3 port/checks/test.py --windows

No game data needed. `--windows` adds a race detector test under Wine in the prefix that `port/winplay` keeps.
The names checked or replaced here and the fields that `host/states.cpp` reads must occur in the game's source.

## What is surprising here

- **A bool that holds neither 0 nor 1 is read in two ways.** The console tests the whole byte, clang may test its lowest
  bit. Such a byte is declared as a byte in the game build.
- **A value at an odd address in the game's files** goes into a table. Some instructions need alignment
  [even on x86](docs/odd_addresses.md).
- **The address checker and a Vulkan driver that draws on the processor** can use up a 32-bit program's addresses
  between them. The report is `out of memory`; `--graphics software` after the `--` does without that driver.

## Where the rest is

| Page | What it has |
| --- | --- |
| [How the checked game works](docs/how_it_works.md) | [How the checked game is made](docs/how_it_works.md#how-the-checked-game-is-made), [The game's own memory](docs/how_it_works.md#the-games-own-memory), [Two threads at once](docs/how_it_works.md#two-threads-at-once), [What a run leaves, and the list](docs/how_it_works.md#what-a-run-leaves-and-the-list), [The Windows program checked](docs/how_it_works.md#the-windows-program-checked), [The menus](docs/how_it_works.md#the-menus) |
| [Two builds compared](docs/two_builds.md) | `states.py`: two optimization levels, or Linux and Windows, tick by tick |
| [Values at odd addresses](docs/odd_addresses.md) | which functions read them, and which of them would stop an ARM processor |
| [What has been played under the checkers, and what they cost](docs/played.md) | [What it costs](docs/played.md#what-it-costs) |

## Not done, or never tried

- Not marked: one tag of a level's data from the next (the tags lie side by side, and what ends one is not in the
  table), and the heap a packed state is unpacked with. A read past a global of the game's is not found either.
- A heap's block that the heap moved to close its gaps, or that a pass over the whole state went through, is open to
  the end of its last 16 bytes.
- The voices' two heaps had a block in no run, so their marks, the menus' under other names, are untried in play: the
  port's voice engine has memory of its own (`port/online/voice_engine.cpp`), and the menus' one needs the online
  service.
- The values at odd addresses are counted and sorted, and the source is not changed for them. The builds for ARM have a
  flag for them, `-fmax-type-align=1` ([the flags](../compat/docs/arm.md#compiler-targets)).
- By default clang 18's address checker stops at the 26th distinct instruction with a recoverable access error.
  Mend what it found and run again.
- The Windows program under the address checker. Under the undefined-behavior checker, campaign and games
  by the tick, films and [menu paths](docs/played.md#what-has-been-played-under-the-checkers-and-what-they-cost)
  found nothing that Linux had not found.
- The race detector is for an x86, and ARM's looser order of writes shows only in what it finds here. The Windows
  program's start-up is left out of it, and so is its sound on a real device: Wine has none in these runs.
- The menus draw 5 to 8 frames a second in a run: a script for these runs makes each move a tap.
- Never played: the parts of the levels between the stretches in [the list of what was played](docs/played.md), but for
  the trigger volumes that `states.py --tour` came to.
- On a loaded machine one check of the online part's test, that a client has the players where the host has them, fails
  in some checked runs and passes in the next. The checkers found nothing in either.
