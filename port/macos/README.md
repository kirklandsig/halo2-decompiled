# port/macos: the game on a Mac with Apple Silicon

Early work: levels can be played, with sound and gamepads. System link is new: it has run between two copies on one Mac
only ([Network play](#network-play)). To play a build that is ready, see [Play it](../../README.md#play-it).
This page is for building the game on a Mac yourself, and for work on this
folder.

## The application: "Halo 2 Port.app"

You need a Mac with Apple Silicon, [Homebrew](https://brew.sh) and a clone of the repository. From the repository's
folder:

    brew install llvm@22 lld@22 sdl2-compat molten-vk ffmpeg
    export PATH="$(brew --prefix llvm@22)/bin:$(brew --prefix lld@22)/bin:$PATH"
    sh port/macos/test/run.sh           # once: the compiler pass (below), and its test
    sh port/macos/link_pc.sh            # once: the lists by which the image is linked
    python3 port/macos/link_game.py     # the game, build/port/macos/game.elf
    python3 port/macos/build_host.py    # the loader (alone after a change in host/)
    python3 port/macos/bundle.py        # build/port/macos/Halo 2 Port.app

None of these needs the game's files, and none starts the game. The application needs the macOS version of the tools and
libraries it was built with, or a later one; `bundle.py` prints which. It has Homebrew's libraries in it, so a Mac that
only plays needs no Homebrew.

**The first start** asks for your own copy of the game, a disc image (ISO) or a folder with `maps` and `default.xbe` in
it, and `bink` beside them for the films, and remembers it. The files of an image are copied once, about 4 GB. The
window, Vulkan and the sound are on, and the keyboard and the first gamepad are one player's.

| What | Where, or how |
| --- | --- |
| saves, the chosen folder, settings, logs | `~/Library/Application Support/Halo 2 Port` (`saves`, `game-folder`, `options.txt`, `logs/halo2.log`) |
| choose the folder again | delete `game-folder`, or `open -a "Halo 2 Port" --args --choose-folder` |
| full screen | Option+Return, or F11 (Fn+F11, where macOS does not take F11 itself); from the start in `options.txt` |
| window size | `HALO2_PORT_WINDOW_SCALE` in `options.txt` (the application takes `auto`) |

`options.txt` has a setting on each line, `NAME=VALUE`. The Mac build does not know the port's `settings.txt` yet
(`port/runtime/memory.c`, which loads it, is not built). The settings that only the Mac has are in
[Settings](../docs/settings.md#variables-that-one-folder-alone-reads) with all others; most begin with
`HALO2_PORT_MACOS_`.

**Without the application:** after `link_game.py` and `build_host.py`, `sh port/macos/play.sh FOLDER` starts the game
from a terminal, with `FOLDER` the one that has `maps` and `default.xbe` in it. Its saves go to
`build/port/macos/saves`.

## How it works

macOS keeps the low 4 GB closed to 64-bit ARM programs, and the game's addresses have 4 bytes. The arm64-32 build
([port/compat/not_x86](../compat/not_x86/README.md)) can therefore take a pass that adds a base, a multiple of 4 GB,
wherever memory is reached:

    HALO2_PORT_ARM64_BIAS=build/port/macos/guest_bias.dylib python3 port/probe.py --compiler clang --target arm64-32 --objects

The 4 GB from that base on are the *window* of which this folder's files speak. The game, linked as one ELF *image*, is
put there by the *loader*, a Mac program that also has the port's C files in it. Without the variable the build is as
before. `sh port/macos/test/run.sh` builds the pass and a small image, loads it at the base and runs ten checks.

| File | What it is |
| --- | --- |
| `pass/` | the two LLVM passes, for the game (`guest_bias.cpp`) and for the port's C files (`host_bias.cpp`), with the base and the variables that both sides share; a folder down, so that the PC link does not take them as its own |
| `memory.s`, `guest/` | the image's `memcpy`, `memmove`, `memset` and `memcmp`; its text functions |
| `link_pc.sh`, `link_game.py`, `include/` | the lists of a PC link; the image; a header for the first of them |
| `build_host.py`, `loader/`, `host/` | the loader, with the Mac's memory, gamepads, language and stand-ins for what is not built |
| `graphics/`, `sound/` | what the drawing and the sound need on a Mac, and their tests there |
| `app/`, `bundle.py`, `dmg.sh` | the application: its launcher and the reader of a disc image; the bundle; a disk image of it |
| `run.sh`, `play.sh` | the image and the loader built and started, for work on them; the game with your files |
| `test/` | the small image, its loader and the script that runs them; the gamepads' test ([below](#gamepads)); and `on_linux_test.py`, which tests the plain C of `app/` and `host/` on Linux |

## Network play

System link is the port's own ([port/online](../online/README.md)), the same files as on Linux but for the few lines
that ask macOS about its network cards. There is no headset and no voice. The
settings in [Playing together](../online/docs/playing_together.md) go for the Mac too, but for the headset's, which do
nothing here; in the application they go into `options.txt`. `PORT_ONLINE_ADDRESS=off` turns the network off.

At the first search for games or the first new game, macOS asks whether "Halo 2 Port" may reach devices on the local
network. Without it nobody is found; it can be turned on later in System Settings, Privacy & Security, Local Network.
The application is signed ad hoc, so a newer build may be asked about again.

Two copies on one Mac need their own saves folders. With these settings nothing leaves the Mac, as long as
`PORT_ONLINE_BROADCAST` is not set: the places it names are called first:

    HALO2_PORT_ROOT=ONE PORT_ONLINE_ADDRESS=127.0.0.1 PORT_ONLINE_PORT_BASE=51500 PORT_ONLINE_LINK_BASES=51600 ...
    HALO2_PORT_ROOT=TWO PORT_ONLINE_ADDRESS=127.0.0.1 PORT_ONLINE_PORT_BASE=51600 PORT_ONLINE_LINK_BASES=51500 ...

## Gamepads

`host/gamepad_mac.c` reads gamepads through SDL's GameController calls, with rumble and plugging in during play. A
DualSense over USB is the only real pad it was run with; plugging in was tried with a made-up one. Buttons go by place:
cross is A, circle B, square X, triangle Y, the right bumper black, the left bumper white, Options start, Create back.
`HALO2_PORT_GAMEPADS=0` turns it off, `HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y, `HALO2_PORT_GAMEPAD_LOG=1` prints
what is pressed. `play.sh` gives the keyboard and the first gamepad to one player. `sh port/macos/test/gamepad.sh` tests
the mapping with SDL's virtual joystick. The mapping is the one of alosec's fork (below, `port/src/main.cpp` at
`16ffe1d`); no code is copied from it.

## Vertex programs

The Xbox's vertex programs run on the processor. On Apple Silicon each one is written once as ARM64 instructions
(`../graphics/vertex_code_arm64.h`), which give the same values bit for bit as the loops in `graphics_program_rows.c`; a
block of vertices that meets a NaN is run again by the loops. `HALO2_PORT_VERTEX_CODE=0` runs the loops, `=check` runs
both and compares them. The code's pages are written and then made runnable, never both at once; a signature with the
hardened runtime (none is used) would need `MAP_JIT` there instead.

## Where it comes from

Written for this repository. The method (a base added by an LLVM pass) is the one alosec's Mac port showed to work
([alosec/halo2-decompiled](https://github.com/alosec/halo2-decompiled), branch `macos-native-port` at `16ffe1d`,
GPL-3.0), and two choices follow its pass: the base `1 << 40` and address space 272. No code is copied from it. That
fork says its own pass was adapted from `bnunu/halo-ce-universal` (CC0) at commit `fd205407`; that commit could not
be found on GitHub.

## What may be shared

The source in this repository may, under its licence (GPL-3.0; see `LEGAL.md`). The build uses no game files, and
`dmg.sh VERSION` makes a disk image for testers from the application (strip and sign included). It refuses one that
was built inside your home folder, because that folder's name ends up in the programs: build in a folder outside of
it. The copied libraries have licences of their own (Homebrew's FFmpeg is a GPL build), so
their source goes with a release. Never send the game's files or your saves' game data to anyone. The application is
signed ad hoc and not notarised.
