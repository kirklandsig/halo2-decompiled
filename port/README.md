# The native port

Here is how to play, build or change Halo 2 on Windows, Linux, Android or the Mac.
The port compiles the game's decompiled source and replaces the console's libraries with native code.
It needs no emulator, console firmware or BIOS. To play you need your own copy of the game.

**It is the original game as it was.** The port shows and plays what the console did: the console's picture, enlarged to
your window, 30 pictures a second in play, the console's rules and menus. Others are welcome to build on it and to add
what it leaves out, under the terms of the [LICENSE](../LICENSE).

| You want to | Go to |
| --- | --- |
| play | [Run it](#run-it), then [the keys and the first start](docs/playing.md) |
| find or back up profiles and saves | [Where the saves are](docs/saves.md) |
| build from source | [Build for Windows on Linux](#build-for-windows-on-linux) or see [all builds](docs/building.md) |
| build for another processor | [What carries over from ARM](compat/docs/arm.md) and [the compiler targets](probe.py) |
| know why something fails | [When something fails](docs/trouble.md) |
| trace a picture drawn incorrectly | [Compare Vulkan and software frames](graphics/docs/measuring.md#pictures-and-measurements-of-a-run) |
| change the code | [First steps for work](#first-steps-for-work) |
| understand how it works | [How the pieces fit together](#how-the-pieces-fit-together) |
| use it for another game | [For another game of the same console](docs/another_game.md): it needs that game's source |

## What works today

| | |
| --- | --- |
| The menus | all of them, with profiles, settings, game types and lobbies |
| The campaign | fifteen levels with scenes and saves, alone or in split screen for two. Two testers have played it from the first level to its end |
| Split screen | up to four players on one PC, a gamepad each, or the keyboard for one of them. A shared campaign keeps [progress between levels](docs/saves.md), but no checkpoint within a level |
| System link | up to 16 players on PCs of one network, Linux and Windows mixed ([how](online/docs/playing_together.md)) |
| Map packs you own | the game's own feature for downloaded maps ([how](docs/map_packs.md)) |
| Sound, music, films | stereo or six speakers. [Music](sound/docs/music.md) and films need decoders. The Windows and Android downloads include the film decoder |
| Linux and Windows | both programs are built on Linux from the same source |
| [Mac](macos/README.md) | Apple Silicon, built on a Mac. Early; system link tried on one Mac only |
| [Android](android/README.md) | 64-bit ARM, touch or gamepads, and aiming by tilting the phone if you like. Early, no network play |
| The online service | not there: nobody signs in, no matchmaking, no friends |

People play it on Windows 10 and 11 with cards of two makers, at a steady 30 pictures a second. The port's own tests run
on one Linux PC where the processor draws, with the Windows program under Wine. Nobody has told of a Linux PC with a
graphics card yet. [The testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) is the place to say
how it went on yours.

## Run it

You need **your own copy of the game**: the image of your disc, or a folder with `default.xbe`, the whole `maps`
folder including `fonts`, and optionally `bink` for the films. On Windows, Linux and Android you can play straight
from the image if you leave it in place. You can also copy the files out of it once, which takes 4 to 5 GB.
The Mac app always makes that copy.

The port only reads your copy. Allow about 2 GB for working copies of the maps and your saves.

### A ready build

[Play it](../README.md#play-it) in the project's README lists the downloads for Windows, Android and the Mac.

- **Windows** needs 64-bit Windows and the graphics card's current driver. Unpack the whole ZIP file, open
  `READ ME FIRST.txt` and run `check-pc.exe`. Read `pc-check.txt` for anything your PC lacks.
  Then double-click `halo2-port.exe` and follow [the first start](docs/playing.md#the-first-start).
- **Android** needs 64-bit ARM, Android 11 or later and a Vulkan driver. Install the APK and follow [the app's
  guide](android/docs/playing.md).
- **Mac** needs Apple Silicon. Open `READ ME FIRST.txt` on the disk image and drag `Halo 2 Port` to Applications.
  When the app asks, choose your disc image or game folder. See [macos/README.md](macos/README.md).

### On Linux

These commands are for 64-bit Ubuntu 24.04 on x86. For another release or an NVIDIA card, check
[the packages](docs/building.md#the-tools) before installing them.

    sudo dpkg --add-architecture i386 && sudo apt update
    sudo apt install python3 git clang lld llvm binutils g++-multilib
    sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386 libavcodec60:i386
    git clone https://github.com/kirklandsig/halo2-decompiled.git
    cd halo2-decompiled
    python3 port/window/demo.py --data "/path/to/Halo 2.iso"

Replace `"/path/to/Halo 2.iso"` with the path to your disc image or the folder containing `default.xbe` and `maps`.
Keep the quotes if the path has spaces.

The last command builds the game and starts it in a window. The first build can take a few minutes.
Press Escape at the title, then follow [the steps to create a profile](docs/playing.md#the-first-start).
[Building it](docs/building.md) has the tested compilers, the packages of other releases and of NVIDIA's driver, and the
builds for [Android](android/docs/building.md) and the [Mac](macos/README.md#the-application-halo-2-portapp).

<a id="on-windows-from-the-source"></a>
### Build for Windows on Linux

Follow [On Linux](#on-linux) through `cd halo2-decompiled`, leaving out the line that installs
the `:i386` libraries. You need a Git clone. Then make the Windows folder and ZIP file:

    sudo apt install libwine:i386
    python3 port/link/player_folder.py --windows ~/halo2-windows

The result is `~/halo2-windows` and `~/halo2-windows.zip`. This build leaves out the film decoder.
Use `--linux ~/halo2` in place of `--windows ~/halo2-windows` for a Linux folder and `~/halo2.tar.gz`.
[A folder for a player](link/docs/player_folder.md) has the rest.

## How the pieces fit together

The port builds the game's code in `src/` and `include/`, leaving out the stand-ins in `src/stubs/`.
[Reading the source](../docs/READING_THE_SOURCE.md#why-the-code-looks-the-way-it-does) explains how to
recognize code that differs between the port and the console. The game still calls the console's libraries
by their names. Here is how the PC builds answer those calls.

    src/, include/                       the game, as it was written for the console
        |   compat/                      lets today's compiler read it and gives the console's numbers
        |   platform/                    declares every call that the game makes to the console
        v
    the game's calls
        |-- files, saves, time, threads, memory, gamepads --> runtime/ --> Linux or Windows
        |-- drawing --> graphics/ --> the graphics card, or the processor --> window/ --> the display
        |-- sound ----> sound/ -----> its mixer --> the PC's sound output
        |-- network, voice --> online/ --> the other PCs
        '-- films, packed data --> library/

    keyboard and mouse --> window/ --> runtime/, as a gamepad --> the game
    link.py, linker/                     build the program for Linux or Windows
    link/                                start the game and find the player's copy

- **A picture:** the game sets states and draws; `graphics/` turns each draw into triangles and gives them to the card
  by Vulkan, or draws them on the processor, with the same result but for a few cards
  ([which](graphics/docs/vulkan.md)) and for some phones ([why](graphics/docs/shaders.md#which-way-is-taken)). The finished
  frame goes to `window/`, which enlarges it.
- **A sound:** the game says what plays, how loud and where; `sound/` mixes it into 48,000 frames a second for two or
  six speakers and queues them for the sound card.
- **A press:** a real gamepad is read by `runtime/`. The keyboard and the mouse stand for one, so every control works.

| Folder | What it is |
| --- | --- |
| [compat/](compat/README.md) | the compiler layer: Microsoft's keywords, the C library's names, the console's rounding, the ARM builds |
| [platform/](platform/README.md) | the headers in the place of the console's libraries |
| [runtime/](runtime/README.md) | files, saves, threads, clock, memory, gamepads, `settings.txt` and its table, the log, the program's start, the PC checks |
| [graphics/](graphics/README.md) | the graphics device, on the card by Vulkan or on the processor |
| [sound/](sound/README.md) | the sound device, its mixer, the music, the PC's sound outputs |
| [window/](window/README.md) | the window, keyboard and mouse, and `demo.py`, the one command that builds and plays |
| [online/](online/README.md) | the network, the headset, and the answers of an online service that is not there |
| [library/](library/README.md) | the other library calls: films, packed blocks, the network's memory, the physics' start-up values |
| [`link.py`, link/](link/README.md) | build and run the program, make a player folder and [find and check the player's game files](link/README.md#how-it-works). The [build steps](link/docs/program.md#how-the-link-program-is-laid-out) are in `linker/` |
| `probe.py` | checks each game file with the compiler you choose and groups the errors ([running the probe](compat/docs/compiler.md#running-the-probe)) |
| `test_*.py` | what the tests of several folders share: made-up discs, small programs, a Wine folder, and folders away from the player's own ([the tests](docs/tests.md)) |
| [android/](android/README.md), [macos/](macos/README.md) | the app for phones; the game on Apple Silicon |
| [play/](play/README.md), [winplay/](winplay/README.md) | programs that play the campaign by themselves, on Linux and under Wine |
| [menus/](menus/README.md) | a program that goes every way through the menus |
| [speed/](speed/README.md) | where the time of a frame goes |
| [longrun/](longrun/README.md) | what wears out in days of play, and what a player or a PC may do to the game |
| [checks/](checks/README.md) | the game under the compiler's run-time checkers, and two builds compared tick by tick |

`link.py` takes `port/*/*.c` and `port/*/*.cpp`, except `*_test.*` and `*_test_*.*`. Put other files that must
stay out of the program one folder deeper.

## Where to look for what

| Page | What it has |
| --- | --- |
| [Playing](docs/playing.md) | the first start, the keys, how to quit, the internet |
| [Building it](docs/building.md) | tools, compilers, packages, every way to build |
| [Settings](docs/settings.md) | every setting, its values and its default |
| [Where the saves are](docs/saves.md) | the folders, what to copy, older versions |
| [Map packs](docs/map_packs.md) | how to add your own, and what the log says of them |
| [When something fails](docs/trouble.md) | what you see and what it is, exit statuses, virus scanners |
| [The tests](docs/tests.md) | the main test commands for each folder |
| `python3 port/small_tests.py` | the small tests outside those suites, from the repository's root on Linux. Put a new test's build and run command in its first comment |
| [For another game of the same console](docs/another_game.md) | what it needs, and which files know this game |
| [What only a Windows PC can show](docs/windows_by_hand.md) | what `check-pc.exe` looks at, and [what a person looks at](docs/windows_by_hand.md#what-a-person-looks-at) |
| [The compiler](compat/docs/compiler.md) | which compiler, each flag and why, what other compilers do |
| [The C library](compat/docs/c_library.md) | [the host's C library](compat/docs/c_library.md#the-hosts-c-library), [host differences](compat/docs/c_library.md#host-differences), the clock |
| [Linking](link/docs/program.md) | how the program is put together |

## First steps for work

For game code or comments alone, see [Working](../CONTRIBUTING.md#working).
For port code, follow [On Linux](#on-linux) through `cd halo2-decompiled`. A build alone needs neither the `:i386`
packages nor the game's files. Run these commands from the repository root.

    python3 port/link.py --check-tools --game-opt 2 --reach
    python3 port/link.py --tag work --game-opt 2 --port-opt 3 --reuse --reach --loops

The first lists missing tools or prints `every tool this link needs is installed`. The second builds
`build/port/work/image-run.elf` and writes `summary.txt` beside it. `--tag work` names the build folder.
`--reach` lists reads and writes outside variables in `reach.tsv`. `--loops` lists waits for another thread
and loops that cannot end in `loops.tsv`. Both files are beside `summary.txt`.

After a port code change, follow these steps.

1. Run the second command again. It compiles what changed. Check `summary.txt` for new findings and variables
   reached farther than before. Look in `loops.tsv` for the functions behind the loop counts.
2. Run [the tests](docs/tests.md) for the folder you changed. For example, run `python3 port/sound/test.py`
   for sound, where the `Total` line should say `0 failed` and any skipped part says `not run`.
   Each folder's README says what its tests need.
3. Before you commit, run `python3 port/link/same_objects_test.py` to compare the game's compiled files with
   the last commit. Add `--game-too` if both builds should stay unchanged. Look for `ok` or `FAIL` for
   [each build](link/docs/checks.md#a-change-that-must-change-nothing).
4. To play the same build, install the `:i386` libraries as in [On Linux](#on-linux). Run
   `python3 port/window/demo.py --tag work --data "copy"`, replacing `copy` with the path of your disc image or game folder.
   The game should open in a window.

Only the [console checker](../README.md#build-and-check) can say that a change of `src/` still gives the console's
bytes.

## How it differs from the original, and why

| What | Why |
| --- | --- |
| The picture keeps its shape as the window changes size | by default the picture is 4:3, with black bars where the window has room left over. [How it is shown](window/docs/picture.md) and [the wide picture](window/docs/picture.md#the-wide-picture) can be set |
| Keyboard and mouse play | a PC has them. They stand for a gamepad, so the game itself does not know them |
| A picture may stand still for a moment the first time something is drawn | the graphics driver makes its shaders then. The port makes [most of them ahead](graphics/docs/shapes.md) and keeps them |
| The port normally writes a new save before replacing the old one | a loss of power can interrupt a write. [On a full disk](runtime/docs/saves.md) the port may have to overwrite the old save and an interruption can damage it |
| Closing the window once in a solo campaign level saves the last checkpoint first | on the console nobody closes a window ([how](window/docs/closing.md)) |
| The port reports a place marked `__assume(0)` the first time the game reaches it | by default execution continues at the next statement. Where the game needs the case the console ran, the source gives it explicitly ([more](compat/docs/source_checks.md)) |
| Five settings change the game itself, each off until you ask | the wide picture, which the console had among its own settings; full detail in split screen; aiming with the mouse itself; [aiming by tilting a phone](android/docs/playing.md#aim-by-tilting-the-phone); and, as an experiment, a campaign for three or four on one screen |

Optimized builds, for a PC and for ARM, have an extra step to [round floats as on the
console](compat/docs/float_rounding.md).

[Faults of the original game](../docs/notes/original_faults.md) lists what the game itself does wrong, and which of
that the port mends.

## Settings

You need no settings to play. On Linux and Windows the first start writes `settings.txt` in [the folder of the
saves](docs/saves.md). To change a setting, remove the `#` before its name, change the value after `=`, save the
file and restart the game. A nonempty value you set in the environment normally takes precedence.
The file wins for names in `HALO2_PORT_FILE_FIRST` and for `HALO2_PORT_DRIVE_D=ask`. [Settings](docs/settings.md)
also lists the environment variables for tests and finding faults.

## What is not done

- **The online service** answers as if there were no way to it. Nothing replaces it.
- **Hardware** still to try: most gamepads, headsets, a PC that sleeps, Linux graphics cards.
- **Nobody has compared the port with a console** side by side, in picture or in sound. The folders' READMEs name the
  choices that such a comparison could settle ([the picture's](graphics/docs/console_photos.md)).
- **The Linux PC build needs 32-bit x86 libraries.** The Windows program is also 32-bit. There are separate
  [ARM Linux builds](compat/not_x86/docs/arm64.md) for development and tests.

## How to help

Play it and report what you saw in
[the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316). On Windows, try the
[checks that need a person](docs/windows_by_hand.md#what-a-person-looks-at). For a port of another game see
[For another game of the same console](docs/another_game.md). For code,
[CONTRIBUTING.md](../CONTRIBUTING.md) says how a change is sent, and these rules hold in `port/`:

- **Keep the matching build intact.** Change `src/` or `include/` only where the game would not run, where a player would
  notice the difference, or where a processor cannot run the original's form. A last digit is no reason, except in what
  moves bodies, vehicles and players.
- **One line in the game's source for each such place.** It uses a name of `include/base/port_differences.h` or
  `float_rounding.h`, which is nothing at all, or the plain expression, in the matching build. Longer code of the
  port's goes into a header of its own under `include/`, inside `#if GAME_BUILD`.
- **The platform layer declares only what the game uses.** Each name, field and number comes from the game's own calls
  or from the console program's bytes, and nothing from the console SDK's headers or documents.
- **Libraries are replaced, not decompiled.** Where the port's own differs, a page here says so.
- **The port shows and plays what the console did.** What makes the picture finer, the frame rate higher or the game
  another one does not go in. A setting for the player is for what a PC needs and the console did not have. The five
  [above](#how-it-differs-from-the-original-and-why) are the exceptions.
- **Adding a setting to `settings.txt`.** Put a `SETTING` under `GROUP` in [settings_table.h](runtime/settings_table.h)
  and add its name to `PLAYERS` in [settings_test.py](runtime/settings_test.py). Read it with
  [`port_setting`](runtime/host_settings.h) in C. Set the same default in the reader and the table.
  See [how to update the settings guide](docs/settings.md#adding-one).
- **Your copy of the game is only read.** No file of it, and nothing out of one, goes into the repository, a log or a
  report. Map files go by letters in what is written here.
