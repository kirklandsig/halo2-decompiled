# Building it

Linux, Windows and [Android](../android/README.md#build) programs are built on 64-bit Linux, the
[Mac's](../macos/README.md) on a Mac with Apple Silicon.

## The tools

On Debian and Ubuntu:

    sudo dpkg --add-architecture i386 && sudo apt update
    sudo apt install python3 git clang lld llvm binutils g++-multilib
    sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
    sudo apt install libavcodec60:i386

- **For a build alone** the first two lines suffice. To play, install the 32-bit libraries too.
- **For NVIDIA** use your driver's 32-bit package in the place of `mesa-vulkan-drivers:i386`.
- **The last line** adds music and films on Ubuntu 24.04. See
  [the packages of other releases](../sound/docs/music.md).
- **For the Windows program** add `sudo apt install libwine:i386`, for its lists of library names.

**The compiler.** Check `clang --version`. The tested versions are Clang and LLVM 18, GCC 13 and Python 3.12. Clang 21
builds the game too, but at two tested places it rounds a number otherwise than the console. For the exact game, or if
another Clang fails:

    sudo apt install clang-18 lld-18 llvm-18
    export PATH=/usr/lib/llvm-18/bin:$PATH

`python3 port/link.py --check-tools` names what is missing and builds nothing.

## What each command makes

| Command, from the root of the repository | What it makes |
| --- | --- |
| `python3 port/window/demo.py --data copy` | the game, and starts it in a window ([its options](../window/docs/demo.md)) |
| `python3 port/link/player_folder.py --linux DIR --windows OTHER` | a folder and an archive for a player, for one system or both ([more](../link/docs/player_folder.md)). Needs a Git clone |
| `python3 port/link.py --tag play --game-opt 2 --port-opt 3` | the Linux program alone, `build/port/play/image-run.elf` |
| the same with `--windows` | the Windows programs too, one for each of Windows's two C libraries |
| `python3 port/android/build_app.py OUT` | the Android app ([the steps before it](../android/README.md#build)) |

A disc image has to be unpacked for `demo.py`: `python3 tools/xiso_extract.py "Halo 2.iso" copy`. Each file prints with
its SHA-256. Give `--data`, or `HALO2_PORT_DRIVE_D`, the folder that contains `maps`. A player's folder takes the image
itself.

To start a linked program by hand:

    HALO2_PORT_DRIVE_D=/path/to/copy HALO2_PORT_WINDOW=1 HALO2_PORT_GRAPHICS=vulkan \
        HALO2_PORT_SOUND_OUTPUT=auto build/port/play/image-run.elf

## Time and room

| Step | Time on a 32-thread machine | Disk space |
| --- | --- | --- |
| the source | seconds, by the network | about 50 MB plus Git history |
| the first start: the build, then the game | about a minute to the window | about 110 MB |
| each later start | about 2 seconds to the window | none |
| the game's drives (its cache, saves and settings) | | 60 to 130 MB after the menus, allow about 2 GB in play |
| the folder for a player, for both systems | 2 to 3 minutes | 70 MB, and 7 to 9 MB in each folder |

Allow about 2.5 GB beside the tools and the disc files, and another 4 to 5 GB for the files of an extracted image.

`--jobs N` compiles N files at once; allow about 150 MB for each. A source ZIP works for a local build. `git pull`
updates a clone, and the next start builds what changed. Remove a build whenever you like, but keep [your
saves](saves.md).
