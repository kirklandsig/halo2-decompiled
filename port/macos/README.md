# port/macos: the game on a Mac with Apple Silicon

Early work. `play.sh FOLDER` and the application (below) start the game.

macOS keeps the low 4 GB closed to 64-bit ARM programs, and the game's addresses have 4 bytes. The arm64-32 build
(`port/compat/not_x86`) can therefore take a pass that adds a base, a multiple of 4 GB, wherever memory is reached:

    HALO2_PORT_ARM64_BIAS=build/port/macos/guest_bias.dylib python3 port/probe.py --compiler clang --target arm64-32 --objects

Without that variable the build is as before. `sh port/macos/test/run.sh` builds the pass and a small image, loads it
at the base and runs ten checks. It needs Homebrew's `llvm@22` and `lld@22`, and no game data.

| File | What it is |
| --- | --- |
| `pass/guest_bias.cpp`, `pass/guest_bias.h` | the LLVM pass, and the base (a folder down, so that the PC link does not take them as its own) |
| `memory.s` | the image's `memcpy`, `memmove`, `memset` and `memcmp` |
| `test/` | the small image, its loader and the script that runs them; the gamepads' test (below); and `on_linux_test.py`, which tests the plain C of `app/` and `host/` on Linux |

## Gamepads

`host/gamepad_mac.c` reads gamepads through SDL's GameController calls (`brew install sdl2-compat`; a DualSense over USB
is the pad it was run with, without a window), with rumble and plugging in during play (plugging in was tried with a
virtual pad only, and nothing with the window). Buttons go by place:
cross is A, circle B, square X, triangle Y, the right bumper black, the left bumper white, Options start, Create back.
`HALO2_PORT_GAMEPADS=0` turns it off, `HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y, `HALO2_PORT_GAMEPAD_LOG=1` prints
what is pressed. `play.sh` gives the keyboard and the first gamepad to one player. `sh port/macos/test/gamepad.sh` tests
the mapping with SDL's virtual joystick. The mapping is the one of alosec's fork (below, `port/src/main.cpp` at
`16ffe1d`); no code is copied from it.

## Vertex programs

The Xbox's vertex programs run on the processor. On Apple Silicon each one is written once as ARM64 instructions
(`../graphics/vertex_code_arm64.h`), which give the same values bit for bit as the loops in `graphics_program_rows.c`; a block of
vertices that meets a NaN is run again by the loops. `HALO2_PORT_VERTEX_CODE=0` runs the loops, `=check` runs both and
compares them. The code's pages are written and then made runnable, never both at once; a signature with the hardened
runtime (none is used) would need `MAP_JIT` there instead.

## Where it comes from

Written for this repository. The method (a base added by an LLVM pass) is the one alosec's Mac port showed to work
([alosec/halo2-decompiled](https://github.com/alosec/halo2-decompiled), branch `macos-native-port` at `16ffe1d`,
GPL-3.0), and two choices follow its pass: the base `1 << 40` and address space 272. No code is copied from it. That
fork says its own pass was adapted from `bnunu/halo-ce-universal` (CC0) at commit `fd205407`; that commit could not
be found on GitHub.

## The application: "Halo 2 Port.app"

From the repository's folder, after `brew install llvm@22 lld@22 sdl2-compat molten-vk ffmpeg`, with `llvm@22` and
`lld@22` first on `PATH` (as `run.sh` sets it):

    sh port/macos/test/run.sh           # once: the window's pass
    sh port/macos/link_pc.sh            # once: the lists the image is linked by
    python3 port/macos/link_game.py     # the image
    python3 port/macos/build_host.py    # the loader (alone after a change in host/)
    python3 port/macos/bundle.py        # build/port/macos/Halo 2 Port.app

`bundle.py` does not start the game. The application needs the macOS version of the build's own tools and libraries
or later (`bundle.py` prints it).

It needs Homebrew's `sdl2-compat`, `molten-vk` and `ffmpeg` to be built, not to run: their libraries are copied in.
The first start also takes your own disc image (ISO): `app/xiso.c` copies the game out of it once, into
`~/Library/Application Support/Halo 2 Port/game` (about 4 GB).

The first start asks for the folder with your own copy of the game (`maps` and `default.xbe` in it; `bink` beside
them for the films) and remembers it. A window, Vulkan and sound are on; the keyboard and the first gamepad are one
player's.

| What | Where, or how |
| --- | --- |
| saves, the chosen folder, settings, logs | `~/Library/Application Support/Halo 2 Port` (`saves`, `game-folder`, `options.txt`, `logs/halo2.log`) |
| choose the folder again | delete `game-folder`, or `open -a "Halo 2 Port" --args --choose-folder` |
| full screen | Option+Return, or F11 (Fn+F11, where macOS does not take F11 itself); from the start in `options.txt` |
| window size | `HALO2_PORT_WINDOW_SCALE` in `options.txt` (the application takes `auto`) |

The Mac build neither writes nor reads the port's `settings.txt` yet (`port/runtime/memory.c`, which loads it, is
not built): use `options.txt`.

The build's own settings, beside those of [port/README.md](../README.md#settings), are for work on it:

| Setting | What it does |
| --- | --- |
| `HALO2_PORT_MACOS_HEAP` | `0`: the older heap, which grows slower as the game runs. Unset: free lists by size, neighbours joined (`host/window.c`) |
| `HALO2_PORT_MACOS_LIBRARIES` | the folder with FFmpeg's libraries (the application's own; else Homebrew's) |
| `HALO2_PORT_MACOS_VULKAN` | another MoltenVK library than Homebrew's |
| `HALO2_PORT_MACOS_INLINE_SUMS` | `0`: the shaders' sums and products stay calls in MoltenVK's Metal source; unset, they are inlined (`host/metal_source.c`) |
| `HALO2_PORT_MACOS_INLINE_WIDE` | `0`: the shaders' long whole-number products stay calls; unset: inlined with the sums |
| `HALO2_PORT_SOUND_COREAUDIO_LIBRARY` | one library with Apple's audio calls in place of the system's two, for the tests |

**What may be shared.** The source in this repository may, under its licence (GPL-3.0; see `LEGAL.md`). The build uses
no game files, and `dmg.sh VERSION` makes a disk image for testers from the application (strip and sign included). The
copied libraries have licences of their own (Homebrew's FFmpeg is a GPL build), so their source goes with a release.
Never send the game's files or your saves' game data to anyone. The application is signed ad hoc and not notarised.
