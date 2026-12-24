# port/macos: the game on a Mac with Apple Silicon

Early work. Nothing here starts the game yet.

macOS keeps the low 4 GB closed to 64-bit ARM programs, and the game's addresses have 4 bytes. The arm64-32 build
(`port/compat/not_x86`) can therefore take a pass that adds a base, a multiple of 4 GB, wherever memory is reached:

    HALO2_PORT_ARM64_BIAS=build/port/macos/guest_bias.dylib python3 port/probe.py --compiler clang --target arm64-32 --objects

Without that variable the build is as before.

| File | What it is |
| --- | --- |
| `pass/guest_bias.cpp`, `pass/guest_bias.h` (a folder down, so that the PC link does not take them as its own) | the LLVM pass, and the base |
| `memory.s` | the image's `memcpy`, `memmove`, `memset` and `memcmp` |
| `test/run.sh` | builds the pass and a small image, loads it at the base and runs ten checks. Needs `llvm@22`, `lld@22`; no game data |

## Not done

- The whole game is compiled, not linked. `link_arm.py` starts from a PC link, which is made on Linux.
- A loader for the game's image: `test/loader.c` handles the test only.
- The host's C code takes a game address as it is. On a Mac it has to add the base, at each place or at the border.
- Window, graphics, sound, input, files and threads.

The method (a base added by an LLVM pass) is the one alosec's Mac port showed to work, and two choices follow its
pass: the base `1 << 40` and address space 272. The code here was written for main's build. The fork credits its
own pass to `bnunu/halo-ce-universal` (CC0).
