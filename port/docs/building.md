# Building it

To [build and play on Linux](../README.md#on-linux), start with the commands for Ubuntu 24.04.
Build the Linux and Windows programs on 64-bit x86 Linux. On a Windows PC, start with
[Ubuntu in WSL](../README.md#on-windows-from-the-source). To make the Windows ZIP on a Linux PC,
follow [Build for Windows on Linux](../README.md#build-for-windows-on-linux). The
[Android build](../android/README.md#build) starts with the same PC build.
For [the Mac](../macos/README.md) use a Mac with Apple Silicon.

## The tools

On Debian and Ubuntu, install the build tools below. `g++-multilib` supplies the 32-bit
C and C++ libraries even when you build with Clang. You need the game's files only to play.

    sudo dpkg --add-architecture i386 && sudo apt update
    sudo apt install python3 git clang lld llvm binutils g++-multilib

To play on Linux, add the 32-bit libraries below. Choose the driver and decoder for your PC first.

    sudo apt install libsdl2-2.0-0:i386 libegl1:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
    sudo apt install libavcodec60:i386

- **NVIDIA's own driver** needs `libnvidia-gl-NNN:i386` on Ubuntu (replace `NNN` with the installed
  driver number) or `nvidia-vulkan-icd:i386` on Debian in place of `mesa-vulkan-drivers:i386`.
- **Music and films** use `libavcodec60:i386` on Ubuntu 24.04. For another release, use
  [its decoder package](../sound/docs/music.md) on the last line.
- **Other Linux systems** have [their own packages for play](../link/docs/player_folder.md#what-the-folders-need).
- **For Windows** add `sudo apt install libwine:i386` to the build tools. The linker reads the names
  the DLLs export. You can skip the Linux play packages.

**The compiler.** Check `clang --version`. The tested versions are Clang and LLVM 18, GCC 13 and Python 3.12. Clang 21
builds the game too, but at two tested places it rounds a number otherwise than the console. For the exact game, or if
another Clang fails:

    sudo apt install clang-18 lld-18 llvm-18
    export PATH=/usr/lib/llvm-18/bin:$PATH

If you have no source yet, follow [On Linux](../README.md#on-linux) from `git clone` through
`cd halo2-decompiled`. From the repository's root run `python3 port/link.py --check-tools --game-opt 2`.
Add `--windows` to check the Windows tools and DLLs too. Look for
`every tool this link needs is installed` or [a list of what is missing](trouble.md#building-on-linux).

## What each command makes

| Command, from the root of the repository | What it makes |
| --- | --- |
| `python3 port/link.py --tag play --game-opt 2 --port-opt 3` | the Linux program alone, `build/port/play/image-run.elf`. [Check the result](../link/README.md#building-and-running-the-port) in `summary.txt` beside it |
| the same with `--windows` | also `image-msvcrt.exe` and `image-ucrtbase.exe` in `build/port/play/windows/`, one for each available C library. [Try either one by itself](../link/docs/player_folder.md#the-windows-program-without-a-folder) |
| `python3 port/window/demo.py --tag play --data "Halo 2.iso"` | builds or reuses the Linux program above and [opens a window](../window/docs/demo.md) |
| `python3 port/link/player_folder.py --linux DIR --windows OTHER` | a folder and an archive for a player, for one system or both ([more](../link/docs/player_folder.md)). Needs a Git clone |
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
| the source | depends on the network | about 80 MB plus Git history |
| the first build and start | about a minute to the window | about 130 MB |
| each later start | about 2 seconds to the window | none |
| the game's drives (its cache, saves and settings) | | 60 to 130 MB after the menus, allow about 2 GB in play |
| the folder for a player, for both systems | 2 to 3 minutes | about 200 MB for the build, plus 7 to 9 MB in each folder |

With `--jobs 4` on a Linux PC, the first Windows link took about 7 minutes.
The player folder took 9 MB and its ZIP took 4 MB without the film decoder.

Allow about 2.5 GB beside the tools and your disc image or folder. If you unpack the image, that takes another 4 to 5 GB.

Allow about 150 MB of memory per compiler. To compile two files at a time, add `--jobs 2`
to `link.py` or `-- --jobs 2` to the end of the `demo.py` command.
A source ZIP works for `link.py`. Use a Git clone for `player_folder.py`.
After `git pull` in a clone, run the build command again.
With `link.py` use the same tag and add `--reuse` to keep unchanged objects.

You can remove a build's own folder, such as `build/port/play`. Keep
`build/port/window-drives` if you play with `demo.py`. It holds [your saves](saves.md).
