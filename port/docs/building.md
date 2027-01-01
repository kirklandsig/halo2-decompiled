# Building it

Build [on Linux](../README.md#on-linux) or in [Ubuntu in WSL](../README.md#on-windows-from-the-source).
For a Windows ZIP follow [Build for Windows on Linux](../README.md#build-for-windows-on-linux).
The [Android build](../android/README.md#build) starts with the same PC build.
On a Mac follow [the application build](../macos/README.md#the-application-halo-2-portapp).

## The tools

On Debian and Ubuntu use [the Linux install commands](../README.md#on-linux).
`g++-multilib` supplies the 32-bit C and C++ libraries even with Clang.
Choose the driver and decoder for your PC before installing the play packages.

- **NVIDIA's own driver** needs `libnvidia-gl-NNN:i386` on Ubuntu (replace `NNN` with the installed
  driver number) or `nvidia-vulkan-icd:i386` on Debian in place of `mesa-vulkan-drivers:i386`.
- **Music and films** need [the decoder for your release](../sound/docs/music.md#decoding-the-music) in place of `libavcodec60:i386`.
- **Other Linux systems** have [their own packages for play](../link/docs/player_folder.md#what-the-folders-need).
- **For Windows** skip the Linux play packages. [Install the DLLs](../README.md#build-for-windows-on-linux) for their exported names.

**The compiler.** Check `clang --version`. The tested versions are Clang and LLVM 18, GCC 13 and Python 3.12. Clang 21
builds the game too, but at two tested places it rounds a number otherwise than the console. For the exact game, or if
another Clang fails:

    sudo apt install clang-18 lld-18 llvm-18
    export PATH=/usr/lib/llvm-18/bin:$PATH

Follow [On Linux](../README.md#on-linux) from `git clone` through the tool check.
For missing tools see [build errors](trouble.md#building-on-linux).

## What each command makes

| Command | What it makes |
| --- | --- |
| [`link.py` on Linux](../README.md#on-linux) | the Linux program alone, `build/port/play/image-run.elf` with `--tag play` |
| [`link.py --windows`](../link/README.md#building-and-running-the-port) | Windows programs as well |
| [`window/demo.py`](../window/docs/demo.md#one-command-the-game-in-a-window) | builds or reuses the Linux program and opens a window |
| [`link/player_folder.py`](../link/docs/player_folder.md#a-folder-for-a-player-on-windows-and-on-linux) | a folder and archive for one system or both |
| [`android/build_app.py`](../android/docs/building.md#build-and-install-the-app) | an APK for the phone |

To unpack [your image](playing.md#your-copy-of-the-game), run
`python3 tools/xiso_extract.py "Halo 2.iso" copy`. It prints each file's path
and SHA-256. You can then give `--data copy` to `demo.py`.

To start the Linux program made with `--tag play` by hand, give `HALO2_PORT_DRIVE_D`
the same image or folder. The game should open in a window. By default this command uses the
[usual Linux saves folder](saves.md). To use the saves from `demo.py`, add
`HALO2_PORT_ROOT="$PWD/build/port/window-drives"` before the command.

    HALO2_PORT_DRIVE_D="/path/to/Halo 2.iso" HALO2_PORT_WINDOW=1 HALO2_PORT_GRAPHICS=vulkan \
        HALO2_PORT_SOUND_OUTPUT=auto build/port/play/image-run.elf

## Time and room

| Step | Time on a 32-thread machine | Disk space |
| --- | --- | --- |
| the source | depends on the network | about 80 MB plus Git history |
| the first build and start | about a minute to the window | about 130 MB |
| each later start with the same build | about 2 seconds to the window | room for the run's logs |
| the game's drives (its cache, saves and settings) | | 60 to 130 MB after the menus, allow about 2 GB in play |
| the folder for a player, for both systems | 2 to 3 minutes | about 200 MB for the build, plus 7 to 9 MB in each folder |

With `--jobs 4` on a Linux PC, the first Windows link took about 7 minutes.
Allow about 2.5 GB beside the tools and your copy of the game. For a second copy,
see [how much room the image's files need](settings.md#the-players-settings).

Allow about 150 MB of memory per compiler. To compile two files at a time, add `--jobs 2`
to `link.py` or `-- --jobs 2` to the end of the `demo.py` command.
A source ZIP works for `link.py`. Use a Git clone for `player_folder.py`.
After `git pull` in a clone, run the build command again.
With `link.py` use the same tag and add `--reuse` to keep unchanged objects.

You can remove a build's folder, such as `build/port/play`. Keep [the saves from `demo.py`](saves.md#where-the-saves-are).
