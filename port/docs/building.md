# Building it

Build the Linux and Windows programs on a 64-bit x86 Linux PC. The
[Android build](../android/README.md#build) starts with the same PC build.
For [the Mac](../macos/README.md) use a Mac with Apple Silicon.

## The tools

On Debian and Ubuntu, choose the lines you need below. The last line is for Ubuntu 24.04.

    sudo dpkg --add-architecture i386 && sudo apt update
    sudo apt install python3 git clang lld llvm binutils g++-multilib
    sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
    sudo apt install libavcodec60:i386

- **To build the Linux program** the first two lines suffice. To play on Linux, install the
  32-bit libraries too. You need the game's files only to play.
- **For NVIDIA** use your driver's 32-bit package in the place of `mesa-vulkan-drivers:i386`.
- **The last line** adds music and films on Ubuntu 24.04. See
  [the packages of other releases](../sound/docs/music.md).
- **For the Windows program** add `sudo apt install libwine:i386`, for its lists of library names.

**The compiler.** Check `clang --version`. The tested versions are Clang and LLVM 18, GCC 13 and Python 3.12. Clang 21
builds the game too, but at two tested places it rounds a number otherwise than the console. For the exact game, or if
another Clang fails:

    sudo apt install clang-18 lld-18 llvm-18
    export PATH=/usr/lib/llvm-18/bin:$PATH

If you have no source yet, follow [On Linux](../README.md#on-linux) from `git clone` through
`cd halo2-decompiled`. From the repository's root run `python3 port/link.py --check-tools --game-opt 2`.
Add `--windows` to check the Windows tools and DLLs too. It builds nothing. Look for
`every tool this link needs is installed` or a list of what is missing.

## What each command makes

| Command, from the root of the repository | What it makes |
| --- | --- |
| `python3 port/window/demo.py --data "Halo 2.iso"` | the game, and starts it in a window ([its options](../window/docs/demo.md)) |
| `python3 port/link/player_folder.py --linux DIR --windows OTHER` | a folder and an archive for a player, for one system or both ([more](../link/docs/player_folder.md)). Needs a Git clone |
| `python3 port/link.py --tag play --game-opt 2 --port-opt 3` | the Linux program alone, `build/port/play/image-run.elf` |
| the same with `--windows` | also `image-msvcrt.exe` and `image-ucrtbase.exe` in `build/port/play/windows/`, one for each C library |
| `python3 port/android/build_app.py OUT` | packages the library built in [the Android steps](../android/README.md#build) as `OUT/halo2.apk`. Choose `OUT` outside the repository |

Replace `"Halo 2.iso"` with the path of [your disc image or game folder](playing.md#your-copy-of-the-game).
The game can play straight from the image. To unpack it instead,
run `python3 tools/xiso_extract.py "Halo 2.iso" copy`. It prints each file's path
and SHA-256. You can then give `--data copy` to `demo.py`.

To start the Linux program made with `--tag play` by hand, give `HALO2_PORT_DRIVE_D`
the same image or folder. The game should open in a window. This command uses the
[usual Linux saves folder](saves.md). To use the saves from `demo.py`, add
`HALO2_PORT_ROOT="$PWD/build/port/window-drives"` before the command.

    HALO2_PORT_DRIVE_D="/path/to/Halo 2.iso" HALO2_PORT_WINDOW=1 HALO2_PORT_GRAPHICS=vulkan \
        HALO2_PORT_SOUND_OUTPUT=auto build/port/play/image-run.elf

## Time and room

| Step | Time on a 32-thread machine | Disk space |
| --- | --- | --- |
| the source | seconds, by the network | about 50 MB plus Git history |
| the first start: the build, then the game | about a minute to the window | about 110 MB |
| each later start | about 2 seconds to the window | none |
| the game's drives (its cache, saves and settings) | | 60 to 130 MB after the menus, allow about 2 GB in play |
| the folder for a player, for both systems | 2 to 3 minutes | 70 MB, and 7 to 9 MB in each folder |

Allow about 2.5 GB beside the tools and your disc image or folder. If you unpack the image, that takes another 4 to 5 GB.

`--jobs N` compiles N files at once. Allow about 150 MB for each. A source ZIP works for
a local build. After `git pull` in a clone, run the build command again. With `link.py`
use the same tag and add `--reuse` to keep unchanged objects.

You can remove a build's own folder, such as `build/port/play`. Keep
`build/port/window-drives` if you play with `demo.py`. It holds [your saves](saves.md).
