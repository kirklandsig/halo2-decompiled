# port/macos: the game on a Mac with Apple Silicon

Early work. Nothing here starts the game.

macOS keeps the low 4 GB closed to 64-bit ARM programs, and the game's addresses have 4 bytes. The arm64-32 build
(`port/compat/not_x86`) can therefore take a pass that adds a base, a multiple of 4 GB, wherever memory is reached:

    HALO2_PORT_ARM64_BIAS=build/port/macos/guest_bias.dylib python3 port/probe.py --compiler clang --target arm64-32 --objects

Without that variable the build is as before. `sh port/macos/test/run.sh` builds the pass and a small image, loads it
at the base and runs ten checks. It needs Homebrew's `llvm@22` and `lld@22`, and no game data.

| File | What it is |
| --- | --- |
| `pass/guest_bias.cpp`, `pass/guest_bias.h` | the LLVM pass, and the base (a folder down, so that the PC link does not take them as its own) |
| `memory.s` | the image's `memcpy`, `memmove`, `memset` and `memcmp` |
| `test/` | the small image, its loader and the script that runs them |

## Gamepads

`host/gamepad_mac.c` reads gamepads through SDL's GameController calls (`brew install sdl2-compat`; a DualSense over USB
is the pad it was run with, without a window), with rumble and plugging in during play (plugging in was tried with a
virtual pad only, and nothing with the window). Buttons go by place:
cross is A, circle B, square X, triangle Y, the right bumper black, the left bumper white, Options start, Create back.
`HALO2_PORT_GAMEPADS=0` turns it off, `HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y, `HALO2_PORT_GAMEPAD_LOG=1` prints
what is pressed. `play.sh` gives the keyboard and the first gamepad to one player. `sh port/macos/test/gamepad.sh` tests
the mapping with SDL's virtual joystick. The mapping is the one of alosec's fork (below, `port/src/main.cpp` at
`16ffe1d`); no code is copied from it.

## Where it comes from

Written for this repository. The method (a base added by an LLVM pass) is the one alosec's Mac port showed to work
([alosec/halo2-decompiled](https://github.com/alosec/halo2-decompiled), branch `macos-native-port` at `16ffe1d`,
GPL-3.0), and two choices follow its pass: the base `1 << 40` and address space 272. No code is copied from it. That
fork says its own pass was adapted from `bnunu/halo-ce-universal` (CC0) at commit `fd205407`; that commit could not
be found on GitHub.
