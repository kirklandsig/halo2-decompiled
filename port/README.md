# The native port

This folder makes Halo 2 a program of your own PC. It builds the game's decompiled source with a compiler of today and
puts native code in the place of the console's libraries. It needs no emulator, no console firmware and no BIOS. To play
you need your own copy of the game.

**It is the original game as it was.** The port shows and plays what the console did: the console's picture, enlarged to
your window, 30 pictures a second, the console's rules and menus. Others are welcome to build on it and to add what it
leaves out, under the terms of the [LICENSE](../LICENSE).

| You want to | Go to |
| --- | --- |
| play | [Run it](#run-it), then [the keys and the first start](docs/playing.md) |
| know why something fails | [When something fails](docs/trouble.md) |
| change the code | [First steps for work](#first-steps-for-work) |
| understand how it works | [How the pieces fit together](#how-the-pieces-fit-together) |

## What works today

| | |
| --- | --- |
| The menus | all of them, with profiles, settings, game types and lobbies |
| The campaign | fifteen levels with scenes and saves, alone or in split screen for two. Two testers have played it from the first level to its end |
| Split screen | up to four players on one PC, a gamepad each, or the keyboard for one of them |
| System link | up to 16 players on PCs of one network, Linux and Windows mixed ([how](online/docs/playing_together.md)) |
| Map packs you own | the game's own feature for downloaded maps ([how](docs/map_packs.md)) |
| Sound, music, films | stereo or six speakers. Music and films need a decoder that your system has or can install |
| Linux and Windows | both programs are built on Linux from the same source |
| [Mac](macos/README.md) | Apple Silicon, built on a Mac. Early, no network play yet |
| [Android](android/README.md) | 64-bit ARM, touch or gamepads. Early, no network play |
| The online service | not there: nobody signs in, no matchmaking, no friends |

People play it on Windows 10 and 11 with cards of two makers, at a steady 30 pictures a second. The port's own tests run
on one Linux PC where the processor draws, with the Windows program under Wine. Nobody has told of a Linux PC with a
graphics card yet. [The testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316) is the place to say
how it went on yours.

## Run it

**Your copy of the game**, in one of two forms: the image of the disc, one file; or a folder with the disc's `maps`
folder, `default.xbe` beside it and, for the films, `bink`. The port only reads it. Its own copies of the maps and your
saves take about 2 GB more, the files out of an image another 4 to 5 GB.

### A ready build

[Play it](../README.md#play-it) in the project's README lists the downloads for Windows, Android and the Mac.

1. **Windows:** unpack the whole ZIP file, open `READ ME FIRST.txt`, then double-click `halo2-port.exe`. It needs a
   64-bit Windows and the graphics card's current driver.
2. **Android:** install the APK and follow [the app's guide](android/docs/playing.md).
3. **Mac:** see [macos/README.md](macos/README.md).

At the first start the game asks for the disc image or for `default.xbe`, and remembers it.

### On Linux

Build it yourself, on a 64-bit Debian, Ubuntu or the like:

    sudo dpkg --add-architecture i386 && sudo apt update
    sudo apt install python3 git clang lld llvm binutils g++-multilib
    sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386 libavcodec60:i386
    git clone https://github.com/kirklandsig/halo2-decompiled.git
    cd halo2-decompiled
    python3 tools/xiso_extract.py "Halo 2.iso" copy          # only if you have an image of the disc
    python3 port/window/demo.py --data copy

The last command builds the game, some minutes the first time, and starts it in a window. Press Escape at the title.
[Building it](docs/building.md) has the tested compilers, the packages of other releases and of NVIDIA's driver, and the
builds for [Android](android/docs/building.md) and the [Mac](macos/README.md#the-application-halo-2-portapp).

### On Windows, from the source

The Windows program is built on Linux. This makes a folder and a ZIP file of it:

    sudo apt install libwine:i386
    python3 port/link/player_folder.py --windows ~/halo2-windows

`--linux ~/halo2` makes the same for Linux: a folder that starts with a double click and needs no source.
[A folder for a player](link/docs/player_folder.md) has the rest.

## How the pieces fit together

The game's source does not change for the port. It calls the console's libraries by their names, and each folder here
answers one family of those calls.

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
    link.py, link/                       put all of this into one program for Linux or Windows

- **A picture:** the game sets states and draws; `graphics/` turns each draw into triangles and gives them to the card
  by Vulkan, or draws them on the processor, with the same result. The finished frame goes to `window/`, which enlarges
  it.
- **A sound:** the game says what plays, how loud and where; `sound/` mixes it into 48,000 frames a second for two or
  six speakers and queues them for the sound card.
- **A press:** a real gamepad is read by `runtime/`. The keyboard and the mouse stand for one, so every control works.

| Folder | What it is |
| --- | --- |
| [compat/](compat/README.md) | the compiler layer: Microsoft's keywords, the C library's names, the console's rounding, the ARM builds |
| [platform/](platform/README.md) | the headers in the place of the console's libraries |
| [runtime/](runtime/README.md) | files, saves, threads, clock, memory, gamepads, the log, the program's start, the PC checks |
| [graphics/](graphics/README.md) | the graphics device, on the card by Vulkan or on the processor |
| [sound/](sound/README.md) | the sound device, its mixer, the music, the PC's sound outputs |
| [window/](window/README.md) | the window, keyboard and mouse, and `demo.py`, the one command that builds and plays |
| [online/](online/README.md) | the network, the headset, and the answers of an online service that is not there |
| [library/](library/README.md) | the other library calls: films, packed blocks, the network's memory, the physics' start-up values |
| [`link.py`, link/](link/README.md) | builds the game and the port into one program, runs it, and lists what it lacks |
| `probe.py` | compiles each game file with each compiler and groups what fails ([the compiler](compat/docs/compiler.md#running-the-probe)) |
| [android/](android/README.md), [macos/](macos/README.md) | the app for phones; the game on Apple Silicon |
| [play/](play/README.md), [winplay/](winplay/README.md) | programs that play the campaign by themselves, on Linux and under Wine |
| [menus/](menus/README.md) | a program that goes every way through the menus |
| [speed/](speed/README.md) | where the time of a frame goes |
| [longrun/](longrun/README.md) | what wears out in days of play, and what a player or a PC may do to the game |
| [checks/](checks/README.md) | the game under the compiler's run-time checkers, and two builds compared tick by tick |

`link.py` takes every C and C++ file that lies directly in one of these folders into the program, but for the tests
(`*_test.*` and their helpers). What must stay out lies one folder further down.

## Where to look for what

Each folder's README is short and lists its pages by subject. These concern the whole port:

| Page | What it has |
| --- | --- |
| [Playing](docs/playing.md) | the first start, the keys, how to quit, the internet |
| [Building it](docs/building.md) | tools, compilers, packages, every way to build |
| [Settings](docs/settings.md) | every setting, its values and its default |
| [Where the saves are](docs/saves.md) | the folders, what to copy, older versions |
| [Map packs](docs/map_packs.md) | how to add your own, and what the log says of them |
| [When something fails](docs/trouble.md) | what you see and what it is, exit statuses, virus scanners |
| [The tests](docs/tests.md) | every test command |
| [What only a Windows PC can show](docs/windows_by_hand.md) | what `check-pc.exe` looks at, and [what a person looks at](docs/windows_by_hand.md#what-a-person-looks-at) |
| [The compiler](compat/docs/compiler.md) | which compiler, each flag and why, what other compilers do |
| [The C library](compat/docs/c_library.md) | [the host's C library](compat/docs/c_library.md#the-hosts-c-library), [host differences](compat/docs/c_library.md#host-differences), the clock |
| [Linking](link/docs/program.md) | how the program is put together |

## First steps for work

Do the steps under [On Linux](#on-linux) up to `cd halo2-decompiled`; a build alone needs neither the `:i386` packages
nor the game's files. Then, from the repository's root:

    python3 port/link.py --check-tools
    python3 port/link.py --tag work --game-opt 2 --port-opt 3 --reuse --reach --loops

The first prints `every tool this link needs is installed`. The second builds `build/port/work/image-run.elf` and writes
`summary.txt` beside it. After an edit:

1. Run the second command again. It compiles what changed. Look for new names in the lists of its summary.
2. Run the test of the folder you changed, such as `python3 port/sound/test.py`. [The tests](docs/tests.md) has every
   command. None opens a window on your display, and none needs the game's files.
3. For a change that should leave the game's own code alone, run `python3 port/link/same_objects_test.py` before you
   commit ([what it shows](link/docs/checks.md#a-change-that-must-change-nothing)).
4. To see it, play the same build: `python3 port/window/demo.py --tag work --data copy`.

Only the [console checker](../README.md#build-and-check) can say that a change of `src/` still gives the console's
bytes.

## How it differs from the original, and why

| What | Why |
| --- | --- |
| The picture is enlarged, 4:3 with black bars at the sides | a PC's display is no television. [How it is shown](window/docs/picture.md) can be set, what is drawn cannot |
| Keyboard and mouse play | a PC has them. They stand for a gamepad, so the game itself does not know them |
| A picture may stand still for a moment the first time something is drawn | the graphics driver makes its shaders then. The port makes [most of them ahead](graphics/docs/shapes.md) and keeps them |
| A save is whole or not made at all | a PC can lose its power or fill its disk in the middle of one ([how](runtime/docs/saves.md)) |
| Closing the window in a campaign level saves it first | on the console nobody closes a window ([how](window/docs/closing.md)) |
| Places where the source says "never reached" are reported, not run | the console runs one of the cases there; where it matters the source has the console's answer ([more](compat/docs/source_checks.md)) |
| Four settings change the game itself, each off until you ask | the wide picture, which the console had among its own settings; full detail in split screen; aiming with the mouse itself; and, as an experiment, a campaign for three or four on one screen |

Numbers come out as on the console: the build [rounds a float where the console did](compat/docs/float_rounding.md).

## Settings

None is needed to play. What a PC may have to be told is in one text file, `settings.txt`, in [the folder of the
saves](docs/saves.md): the game writes it at its first start, with every line switched off. Everything else that can be
set, for tests and for finding faults, is a variable of the environment. [Settings](docs/settings.md) lists all of them.

## What is not done

- **The online service** answers as if there were no way to it. Nothing replaces it.
- **Hardware** still to try: most gamepads, headsets, a PC that sleeps, Linux graphics cards.
- **Nobody has compared the port with a console** side by side, in picture or in sound. The folders' READMEs name the
  choices that such a comparison could settle ([the picture's](graphics/docs/console_photos.md)).
- **No Linux program for a system without 32-bit x86 libraries.** The Linux and Windows programs are 32-bit ones.

## How to help

Play it, try what stands under [What a person looks at](docs/windows_by_hand.md#what-a-person-looks-at), and tell
[the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316). For code,
[CONTRIBUTING.md](../CONTRIBUTING.md) says how a change is sent, and these rules hold in `port/`:

- **Keep the matching build intact.** Change `src/` or `include/` only where the game would not run or would give a
  different result, and guard the change with `#if GAME_BUILD`.
- **The platform layer declares only what the game uses.** Each name, field and number comes from the game's own calls
  or from the console program's bytes, and nothing from the console SDK's headers or documents.
- **Libraries are replaced, not decompiled.** Where the port's own differs, a page here says so.
- **The port shows and plays what the console did.** What makes the picture finer, the frame rate higher or the game
  another one does not go in. A setting for the player is for what a PC needs and the console did not have.
- **A setting is one line of `runtime/settings_table.h`** ([how to add one](docs/settings.md#adding-one)).
- **Your copy of the game is only read.** No file of it, and nothing out of one, goes into the repository, a log or a
  report. Map files go by letters in what is written here.
