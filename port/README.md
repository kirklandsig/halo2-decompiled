# The native port

Here is how to play, build or change Halo 2 on Windows, Linux, Android or the Mac.
The port compiles the game's decompiled source and replaces the console's libraries with native code.
It needs no emulator, console firmware or BIOS. To play you need your own copy of the game.

**It is the original game as it was:** the console's rules and menus, its picture enlarged to your window and
30 pictures a second in play. [What is not done](#what-is-not-done) names what is still missing. Others are welcome to
build on it and to add what it leaves out, under the terms of the [LICENSE](../LICENSE).

| You want to | Go to |
| --- | --- |
| play | [Run it](#run-it), then [the keys and the first start](docs/playing.md) |
| find or back up profiles and saves | [Where the saves are](docs/saves.md) |
| build from source | [On Windows](#on-windows-from-the-source), [on Linux](#on-linux), [for Windows on Linux](#build-for-windows-on-linux) or [all builds](docs/building.md) |
| bring the port to another system | [What the system must provide](#another-system), including ARM Linux without Vulkan |
| build for another processor | [What carries over from ARM](compat/docs/arm.md) and [the compiler targets](compat/docs/arm.md#compiler-targets) |
| know why something fails | [When something fails](docs/trouble.md) |
| investigate a tester's report | [Find the code and try a small test without game files](#from-a-testers-report-to-the-code) |
| trace a picture drawn incorrectly | [Compare Vulkan and software frames](graphics/docs/measuring.md#pictures-and-measurements-of-a-run) or check [how the window fits the frame](window/docs/picture.md) |
| change the code | [First steps for work](#first-steps-for-work) |
| understand how it works | [How the pieces fit together](#how-the-pieces-fit-together) |
| use it for another game | [For another game of the same console](docs/another_game.md): it needs that game's source |

## What works today

| | |
| --- | --- |
| The menus | all of them, with profiles, settings, game types and lobbies |
| The campaign | fifteen levels with scenes and saves, alone or in split screen for two ([three or four as an experiment](docs/playing.md#several-people-on-one-screen)). Two testers finished it on Windows and one on Android |
| Split screen | up to four players on one PC, a gamepad each, or the keyboard for one of them. A shared campaign keeps [progress between levels](docs/saves.md), but no checkpoint within a level |
| System link | up to 16 players on PCs of one network, Linux and Windows mixed ([how](online/docs/playing_together.md)) |
| Map packs you own | the game's own feature for downloaded maps ([how](docs/map_packs.md)) |
| Sound, music, films | stereo or six speakers. [Music](sound/docs/music.md) and films need decoders. The Windows and Android downloads include the film decoder |
| Linux and Windows | both programs are built on Linux from the same source |
| [Mac](macos/README.md) | Early. Apple Silicon. The first levels were played by hand, and a script started every level. System Link ran between two copies on one Mac |
| [Android](android/README.md) | 64-bit ARM, touch or gamepads and optional tilt aiming. A Pixel 11 Pro and a Retroid Pocket 6 hold 30 pictures a second. A tester finished the campaign on a moto g13, which comes close to 30 with [two settings](android/docs/playing.md#what-to-try-on-a-slow-phone). [System Link over Wi-Fi](android/docs/playing.md#system-link-in-your-wi-fi) starts off and is untried on two real phones |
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
- **Mac** needs Apple Silicon and macOS 15 or later. Read `READ ME FIRST.txt` and drag `Halo 2 Port` to Applications.
  When the app asks, choose your disc image or game folder. See [macos/README.md](macos/README.md).

### On Linux

These commands are for Ubuntu 24.04 on a 64-bit x86 PC. The game runs as a 32-bit program.
For other releases or NVIDIA's driver, check [the packages](docs/building.md#the-tools) first.
Allow [about 2.5 GB](docs/building.md#time-and-room) besides the tools and your copy of the game.

Install the build tools.

    sudo dpkg --add-architecture i386 && sudo apt update
    sudo apt install python3 git clang lld llvm binutils g++-multilib

Get the source. If you already have it, open a terminal in the folder that contains `port` and skip these two lines.

    git clone https://github.com/kirklandsig/halo2-decompiled.git
    cd halo2-decompiled

For Windows, [continue at `sudo apt install libwine:i386`](#build-for-windows-on-linux).
For Linux, check the tools from the root of the repository.

    python3 port/link.py --check-tools --game-opt 2

Look for `every tool this link needs is installed`. If anything is missing, see
[Linux build errors](docs/trouble.md#building-on-linux).

**To build without starting the game**, run the command below. You need no game files yet.
To build and play in one step, skip to the 32-bit libraries.

    python3 port/link.py --tag play --game-opt 2 --port-opt 3

Look for `image-run.elf linked` in `build/port/play/summary.txt` and exit status 0.
The [link report](link/README.md#building-and-running-the-port) can list missing names even on success.

**To play**, install the 32-bit libraries once. The second line adds music and films.

    sudo apt install libsdl2-2.0-0:i386 libegl1:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
    sudo apt install libavcodec60:i386

Start the game from a desktop terminal in the root of the repository.

    python3 port/window/demo.py --tag play --data "/path/to/Halo 2.iso"

Replace `"/path/to/Halo 2.iso"` with the path to your disc image or the folder containing `default.xbe` and `maps`.
Keep the quotes if the path has spaces. You can leave [your copy](docs/playing.md#your-copy-of-the-game)
where it is. For example, if you have `/games/Halo 2/maps`, use `--data "/games/Halo 2"`.

Use the same command each time. It builds what it needs and opens a window. The first build can take a few minutes.
Press Escape at the title and [create a profile](docs/playing.md#the-title-screen). You should reach the main menu.
If the window never opens, [check the message in the terminal](docs/trouble.md#building-on-linux).

### On Windows from the source

The build tools run on Linux. The finished 32-bit program runs on Windows itself.
On a 64-bit x86 Windows PC you can try Ubuntu in Windows Subsystem for Linux (WSL 2).
These steps have been checked on Linux. The WSL build still needs a trial on Windows.

**PowerShell as administrator.** On Windows 11 or Windows 10 version 21H2 or later, install
[Ubuntu 24.04 in WSL](https://ubuntu.com/wsl/docs/latest/howto/install-ubuntu-wsl2/).

    wsl --install -d Ubuntu-24.04

Restart if asked. If Ubuntu is missing after the restart, repeat the install command in PowerShell.
Open **Ubuntu 24.04** from Start and choose a Linux username and password.
Run `cd ~` to put the source in your Linux home folder. Use this Ubuntu window for the build.
Install Git, Python and the compiler with `apt` even if you have them in Windows.

### Build for Windows on Linux

Follow [On Linux](#on-linux) through `cd halo2-decompiled`, then come back here.
Use a Git clone. You can substitute your fork's URL. Skip the Linux play packages.
Install the 32-bit Windows libraries for the linker and check the tools.

    sudo apt install libwine:i386
    python3 port/link.py --check-tools --windows --game-opt 2

Look for `every tool this link needs is installed`. For `MISSING`, see
[build errors](docs/trouble.md#building-on-linux). Build from the folder that contains `port`.

    python3 port/link/player_folder.py --windows ~/halo2-windows --jobs 4

Wait for `is ready`. [The first build](docs/building.md#time-and-room) can take several minutes.
If you see `no folder was made`, [check the report](docs/trouble.md#building-on-linux).
The program is `~/halo2-windows/halo2-port.exe`.
The same folder is in `~/halo2-windows.zip`. This build leaves out the film decoder.
Use `--linux ~/halo2` in place of `--windows ~/halo2-windows` for a Linux folder and `~/halo2.tar.gz`.
[A folder for a player](link/docs/player_folder.md) has the rest.

**Try one line.** In WSL, run `explorer.exe .` to [open the source folder](https://learn.microsoft.com/en-us/windows/wsl/filesystems).
In [port/runtime/launch_windows.c](runtime/launch_windows.c), change `its window opens in a moment`
to `this is my build`. Save, check `git diff` in Ubuntu and repeat the `player_folder.py` command.
It reuses unchanged objects. Look for `port/runtime/launch_windows.c` in the new folder's `built-from.txt`.

**Back in Windows.** In WSL, run `(cd ~ && explorer.exe .)` to see the ZIP file.
Copy it to Windows and extract the whole archive into a fresh folder. Keep `halo2-windows`
beside your game folder or disc image. Leave [your copy of the game](docs/playing.md#your-copy-of-the-game) intact.
If a file is [held or missing](docs/trouble.md#when-a-virus-scanner-takes-the-program-away), leave the scanner on.

Open the folder that contains `halo2-port.exe`. Double-click `check-pc.exe` and read `pc-check.txt`.
For [the first start](docs/playing.md#the-first-start), try `play.cmd` to keep the text window open
and see your change. You can also open a Command Prompt in that folder and give it a quoted path.

    play.cmd "D:\Games\Halo 2.iso"

Use your own path. To change another line, reopen Ubuntu, run `cd ~/halo2-decompiled` and
repeat the build. [Running update.cmd](docs/playing.md#a-newer-version-on-windows) would replace your program with a release.

## How the pieces fit together

The port builds the game's code in `src/` and `include/`, leaving out the stand-ins in `src/stubs/`.
[Reading the source](../docs/READING_THE_SOURCE.md#why-the-code-looks-the-way-it-does) explains how to
recognize code that differs between the port and the console. The game still calls the console's libraries
by their names. Here is how the PC builds answer those calls.

    src/, include/                       the game, as it was written for the console
        |   compat/                      lets today's compiler read it and gives the console's numbers
        |   platform/                    supplies the console headers the game includes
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

## From a tester's report to the code

Start with the build, system, settings and steps in the report. What changes the result?
For a crash, [find the function in the same build](link/docs/running.md#reading-a-players-report).
For a difference in play, check [known faults of the original](../docs/notes/original_faults.md).

Open the linked file and search for the function by name. The last column suggests
[tests to write without game files](docs/tests.md#testing-a-report-without-game-files).
Each checks one possible cause. Ask the tester to try the same scene after the fix.

| What the tester saw or heard | Where to look first | What to try |
| --- | --- | --- |
| A sound plays twice in split screen | Count calls to [`sound_play_request`](../src/sound/sound_play_requests.cpp) for one event. Check `adds_nonspatial_output` too. For a delayed echo, try [one click in a room](sound/echo_test.c). | Put two listeners within earshot of one world sound. Swap their distances. [`sound_source_find_listener`](../src/sound/sound_playback.cpp) should pick the nearer one each time. |
| A door opens late after a [checkpoint](../src/saves/README.md#how-a-revert-works) | Check `delay_ticks` in [`device_advance_tick`](../src/objects/devices.cpp). If the target itself changes late, [`machine_tick`](../src/objects/machine_object_type.cpp) checks [automatic doors](../src/objects/README.md#how-does-a-door-open) every fourth tick. | Copy a powered door and its group halfway through the opening delay. Restore the copy and compare the first tick of motion with uninterrupted play. |
| The arrows skip a menu row | If the direction pad works, check [`port_window_map_read`](window/window_map.c). Otherwise follow [`c_ui_item_list::on_event`](../src/menus_and_screens/ui_list_navigation.cpp) to [`list_move_selection`](../src/menus_and_screens/list_widget_navigation.cpp). | Show two rows of a three-record list. Send two Down events from the first record. `get_focused_datum` should give the third record. |
| The whole picture sits one row too low | Check [`port_window_fit`](window/window_draw.c) if the [frame before resizing](graphics/docs/measuring.md#pictures-and-measurements-of-a-run) looks right. | In [`check_player_sizes`](window/window_test_size.h), fit a 640 × 480 frame at 16:9 in 1280 × 723. Expect one black row above and two below. |
| The left stick drifts | Compare the [pad reading](runtime/docs/gamepads.md) with what [`input_thumbstick_dead_zone`](../src/players/input_gamepads.cpp) returns for each axis. | Use the [stand-in pad](runtime/gamepad_range_test.cpp). At the game's input, 9000 should give zero and 9001 a positive value. Check the negative side and return to center too. |
| German text ends early | Check [`string_table_get_string`](../src/menus_and_screens/text/localized_string_tables.cpp) before [`text_layout_lines`](../src/menus_and_screens/text/text_layout.cpp). | Give a loaded table 254 copies of A followed by ü. The [256 slots](../include/menus_and_screens/text/localized_string_tables.h) should hold all 255 letters and a terminator. If the copy is complete, count visible letters at two line widths. |
| An ally stands still after a cutscene | [`cutscene_end`](../src/scripts/cutscene_begin_end.cpp) restores AI speech. Check whether [`command_script_apply_controls`](../src/ai/squads/command_scripts.cpp) still orders the actor to stop. | Give [one actor](compat/console_results/one_actor.h) a script in `_script_state_thread_ready` with movement forbidden, no move in progress and `follow_target_index` set to `NONE`. Repeat from a fresh state with no script. Only the first should set `should_stop_moving`. |
| Play slows down after an hour | Look for [`pictures a second`](graphics/docs/slow_frames.md) in the log. [`port_steady_frame`](graphics/graphics_slow.c) reports which work or wait took time. | In [`test_log_low_rate`](graphics/host/slow_test.c), feed 33 ms frames followed by 45 ms frames at the hour mark. At 60 Hz expect a rate report of 22.2 pictures a second. |

## Another system

For a 64-bit ARM Linux handheld with OpenGL ES 3.2 and no Vulkan, start with the
[ARM Linux build and tests](compat/docs/arm.md#64-bit-arm-linux).
Try [software drawing](graphics/README.md#without-vulkan) first. The [Linux play command](#on-linux) builds for x86.

Keep the game's view of the console in [platform/](platform/README.md).
The host is the system running the port. Work down this list in your fork.

| Step | What to keep or supply |
| --- | --- |
| Compile | Keep the game's little-endian records and [arithmetic](compat/README.md). Check [layouts](platform/README.md#who-reads-them) and then [calls on ARM64](compat/docs/arm.md#64-bit-arm-linux). |
| Start without devices | Supply [memory, threads, clocks and files](runtime/README.md#another-host). Run the runtime tests, then draw the disc error screen on an empty drive. |
| Show the frame | Linux uses SDL 2. For another display implement [`port_window_backend`](window/window_backend.h). See how [window.c](window/window.c) selects it and how [Android](android/host/window.c) supplies it. Check [how the renderer gets a surface](android/host/surface.c) too. |
| Read a controller | [input.c](runtime/input.c) starts [evdev](runtime/gamepad_evdev.c) on Linux. For other devices use [host_input.h](runtime/host_input.h) to claim a port, send button and stick changes and take rumble requests. |
| Play sound | Try `HALO2_PORT_SOUND_OUTPUT=auto` for PulseAudio or ALSA on Linux. For another output supply [`sound_host`](sound/host_output.h) and register it in [output.c](sound/output.c). Keep the [mixer](sound/README.md#how-it-works). |
| Connect players | For system link, supply sockets, network interfaces and random bytes through [online_host_system.h](online/online_host_system.h). See [the offline answers](online/docs/how_it_works.md#how-the-stand-ins-answer-offline) and [voice](online/voice_sound.h). |
| Start and stop the game | Choose where settings, saves and reports go. Compare the [Linux start files](link/docs/player_folder.md), the [Android app's calls](android/docs/app_calls.md#the-calls-in-their-order) for loading, pause and stop, and the [Mac loader and bundle](macos/README.md#how-it-works). |

Keep files for one system in a subfolder, as in [Android](android/README.md#the-files).
Write host code in C. On ARM64 the link builds C++ and the four C files in `GAME_C`
with [the game's four-byte pointers](compat/not_x86/docs/arm64.md#where-the-two-meet).
For ARM, [link_arm.py](compat/not_x86/link_arm.py) sets compiler and linker options in
`choose_commands`. Select replacements and omit originals in `choose_own_files`.
Add any extra objects to `order_objects` too. It starts from the PC link's list.
The ARM64 link enables `PORT_ONLINE_NATIVE` in `compile_one`. For an offline build
on a system without sockets, leave that definition out in your fork.

For a trial with one replacement, add `--source port/window/window_library.c=FILE` to the ARM
link command. Replace `FILE` with the path of your C file. The other
[`window_library` files](window/README.md#the-files) still build.

## Where to look for what

| Page | What it has |
| --- | --- |
| [Playing](docs/playing.md) | the first start, the keys, how to quit, the internet |
| [Building it](docs/building.md) | tools, compilers, packages, every way to build |
| [Settings](docs/settings.md) | every setting, its values and its default |
| [Where the saves are](docs/saves.md) | the folders, what to copy, older versions |
| [Map packs](docs/map_packs.md) | how to add your own, and what the log says of them |
| [When something fails](docs/trouble.md) | what you see and what it is, exit statuses, virus scanners |
| [The tests](docs/tests.md) | the main commands for each folder and [which test to run first](#which-port-test-to-run-first) |
| `python3 port/small_tests.py` | runs small tests outside those suites from the repository root on Linux. Add `runtime` to select paths containing that word. Give the build and run command in a C or C++ test's opening comment. Python tests need a command in the docstring only if they take arguments |
| [For another game of the same console](docs/another_game.md) | what it needs, and which files know this game |
| [What only a Windows PC can show](docs/windows_by_hand.md) | what `check-pc.exe` looks at, and [what a person looks at](docs/windows_by_hand.md#what-a-person-looks-at) |
| [The compiler](compat/docs/compiler.md) | which compiler, each flag and why, what other compilers do |
| [The C library](compat/docs/c_library.md) | [the host's C library](compat/docs/c_library.md#the-hosts-c-library), [host differences](compat/docs/c_library.md#host-differences), the clock |
| [Linking](link/docs/program.md) | how the program is put together |

## First steps for work

For a new host start with [Another system](#another-system).
For game code or comments alone, see [Working](../CONTRIBUTING.md#working).
For a [Windows build](#on-windows-from-the-source), include `libwine:i386`.
For the Linux build below, follow [On Linux](#on-linux) through `cd halo2-decompiled`.
You can skip the play packages and the game's files. Run these commands from the repository root.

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
   Each folder's README says what its tests need. Run [pytest](../CONTRIBUTING.md#working) too.
   GitHub runs pytest on pull requests to `main`. It leaves the build and folder tests to you.
3. Before you commit, run `python3 port/link/same_objects_test.py` to compare the game's compiled files with
   the last commit. Add `--game-too` if both builds should stay unchanged. Look for `ok` or `FAIL` for
   [each build](link/docs/checks.md#a-change-that-must-change-nothing).
4. To play the same build, install the `:i386` libraries as in [On Linux](#on-linux). Run
   `python3 port/window/demo.py --tag work --data "copy"`, replacing `copy` with the path of your disc image or game folder.
   The game should open in a window.

Only the [console checker](../README.md#build-and-check) can say that a change of `src/` still gives the console's
bytes.

### Which port test to run first

Try the same case before and after a change. Run these from the repository root on x86-64 Linux.
They need no game files. For the full checks, return to [First steps for work](#first-steps-for-work).

| Change | First command | What to look for |
| --- | --- | --- |
| A software blend | `python3 port/speed/test.py -k one_color` | Look for `0 fail`. [Reusing a triangle's uniform color](speed/host/one_color_test.c) must give the same colors and depths as shading every pixel. Both paths can share a mistake. |
| A setting | `python3 port/runtime/settings_test.py` | `all in order` covers names, tables and the Python and shell readers. Run `python3 port/runtime/test.py --family settings_file` for the C reader and writer. [Test the effect separately](runtime/docs/tests.md#testing-a-setting). |
| A key binding | `python3 port/window/test.py --only input,map,changes` | These [modes](window/README.md#tests) need 32-bit SDL 2. Look for `0 failing` and check for skips. They try simulated input and custom bindings. Use `--only made-up-map` for the map reader or `--only keys` for scripts. Try the key on a [real keyboard](window/docs/by_hand.md) too. |

For blend rules and Vulkan, run `python3 port/graphics/test.py --require-vulkan` with a 32-bit Vulkan driver.
The [pixel test](graphics/pixel_test_text.h) checks known colors. The [full suite](graphics/README.md#the-tests)
also compares the two ways of drawing. It has no option to run just blends.
Look for exit status 0 and check `build/port/graphics/summary.txt` for `NOT RUN`.
A software Vulkan driver cannot test your card.

On one Linux PC the settings script took four to six seconds. The C settings test took about
15 seconds to build and the window test about 20 seconds, before either ran. The ten forms of
the blend check took about a minute in a serial 64-bit trial. The usual 32-bit run starts several at once.
Put `time` before a command to measure the whole run on your PC.

## How it differs from the original, and why

| What | Why |
| --- | --- |
| The picture keeps its shape as the window changes size | by default the picture is 4:3, with black bars where the window has room left over. [How it is shown](window/docs/picture.md) and [the wide picture](window/docs/picture.md#the-wide-picture) can be set |
| Keyboard and mouse play | a PC has them. They stand for a gamepad, so the game itself does not know them |
| A picture may stand still for a moment the first time something is drawn | the graphics driver makes its shaders then. The port makes [most of them ahead](graphics/docs/shapes.md) and keeps them |
| The port normally writes a new save before replacing the old one | a loss of power can interrupt a write. [On a full disk](runtime/docs/saves.md) the port may have to overwrite the old save and an interruption can damage it |
| Closing the window once in a solo campaign level saves the last checkpoint first | on the console nobody closes a window ([how](window/docs/closing.md)) |
| The port reports a place marked `__assume(0)` the first time the game reaches it | by default execution continues at the next statement. Where the game needs the case the console ran, the source gives it explicitly ([more](compat/docs/source_checks.md)) |
| Five things you can change in the game, each off until you ask | the wide picture as on the console, [drawing detail](docs/settings.md#the-players-settings) (full detail in split screen or simpler models for one player), aiming with the mouse itself, [aiming by tilting a phone](android/docs/playing.md#aim-by-tilting-the-phone) and, as an experiment, a campaign for three or four on one screen |

Optimized builds, for a PC and for ARM, have an extra step to [round floats as on the
console](compat/docs/float_rounding.md).

[Faults of the original game](../docs/notes/original_faults.md) lists what the game itself does wrong, and which of
that the port mends.

## Settings

You need no settings to play. On Linux and Windows the first start writes `settings.txt` in [the folder of the
saves](docs/saves.md). On Windows, open `halo2-settings.exe` beside the game. To edit the file by hand, remove
`#` before a name and change the value after `=`. Save and restart. Nonempty environment values normally take precedence.
The file wins for names in `HALO2_PORT_FILE_FIRST` and for `HALO2_PORT_DRIVE_D=ask`. [Settings](docs/settings.md)
also lists the environment variables for tests and finding faults.

## What is not done

- **The online service** answers as if there were no way to it. Nothing replaces it.
- **Hardware** still to try: most gamepads, headsets, a PC that sleeps, Linux graphics cards.
- **Nobody has compared a whole level side by side with a console.** Testers compared individual places and replayed
  sound, network and graphics calls with the original libraries in an emulator. [What remains to check](graphics/docs/console_photos.md).
- **The Linux PC build needs 32-bit x86 libraries.** The Windows program is also 32-bit. There are separate
  [ARM Linux builds](compat/not_x86/docs/arm64.md) for development and tests.

## How to help

Play it and report what you saw in
[the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316), or
[trace a report to the code](#from-a-testers-report-to-the-code). On Windows, try the
[checks that need a person](docs/windows_by_hand.md#what-a-person-looks-at). For a port of another game see
[For another game of the same console](docs/another_game.md). For code,
[CONTRIBUTING.md](../CONTRIBUTING.md) says how a change is sent, and these rules hold in `port/`:

- **Keep the matching build intact.** Change `src/` or `include/` only where the game would not run, where a player would
  notice the difference, or where a processor cannot run the original's form. A last digit is no reason, except in what
  moves bodies, vehicles and players.
- **One line in the game's source for each such place.** It uses a name of `include/base/port_differences.h` or
  `float_rounding.h`, which is nothing at all, or the plain expression, in the matching build. Longer code of the
  port's goes into a header of its own under `include/`, inside `#if GAME_BUILD`.
- **The platform layer declares only what the game uses.** Take each name, field and number solely from the game's
  own calls or from the console program's bytes.
- **Libraries are replaced, not decompiled.** Where the port's own differs, a page here says so.
- **The port shows and plays what the console did.** What makes the picture finer, the frame rate higher or the game
  another one does not go in. A setting for the player is for what a PC needs and the console did not have. The five
  [above](#how-it-differs-from-the-original-and-why) are the exceptions.
- **Adding a setting to `settings.txt`.** Follow [the runtime example](runtime/README.md#adding-a-player-setting)
  and [the Android steps](android/README.md#adding-a-setting).
- **Your copy of the game is only read.** No file of it, and nothing out of one, goes into the repository, a log or a
  report. Map files go by letters in what is written here.
