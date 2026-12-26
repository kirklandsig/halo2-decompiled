# Android on 64-bit ARM

**Halo 2 (native port)** as an app for Android 11 or later. It needs a compatible graphics driver and your own copy of
the game: the package contains the program and no game data. The app and its automated checks are built and run on
Linux.

**To play**, see [the player's guide](docs/playing.md).

## How it works

The game, a 32-bit program, is built as 64-bit ARM code whose addresses have 4 bytes
([how](../compat/not_x86/docs/arm64.md)), and linked with the port into one library, `libgame.so`. The app loads that
library in a process of its own and steers it by [six calls](docs/app_calls.md): start, pause, resume, stop, status, the
last lines. The library finds room below 4 GB for the game's memory by itself.

Around it the app does what a phone needs: it copies the player's files, draws the touch controls over the picture,
reads gamepads, hands over the surface that Vulkan draws on, pauses when the app goes to the background, and keeps a
report of the last run that a player can share.

## Build

From the repository's root on Linux, with the paths of your SDK and JDK:

    export ANDROID_HOME=/path/to/sdk JAVA_HOME=/path/to/jdk-21
    export NDK="$ANDROID_HOME/ndk/27.3.13750724" out="$HOME/halo2-android"
    python3 port/link.py --game-opt 2 --port-opt 3 --reuse                     # the PC link: the objects' order and names
    python3 port/compat/not_x86/link_arm.py --arm64 --app --android "$NDK"     # libgame.so
    python3 port/android/build_app.py "$out"                                   # halo2.apk
    "$ANDROID_HOME/platform-tools/adb" install -r "$out/halo2.apk"

[Building the app](docs/building.md) has the prerequisites, the decoder for music and films, signing and debugging.

## The files

| Files | What they are |
| --- | --- |
| `build_app.py` | packages, signs and checks the APK |
| `app/java/Main.java`, `Copy.java`, `Documents.java`, `GameFiles.java` | the first page: choosing and copying the player's files |
| `app/java/Play.java`, `Bridge.java`, `app/bridge.c` | the game's process: its surface, its life, the calls into the library |
| `app/java/Overlay.java`, `Touch.java`, `Pad.java`, `Pads.java`, `Slots.java` | the touch controls and the gamepads |
| `app/java/Sound.java` | audio focus, headphones pulled out |
| `app/java/Report.java`, `LastRun.java` | the report of the last run |
| `app/driver.c`, `host/requirements.h` | the check of the phone's graphics driver |
| `host/window.c`, `surface.c`, `screen.c`, `pads.c` | the port's window, picture and gamepads on Android |
| `link.py` | the link against Android's C library, used by `link_arm.py` |
| `test.py`, `app/test/`, `host/*_test.c` | the checks |

## What is surprising here

- **The game borrows memory from the Java runtime.** Android keeps a range below 4 GB for large Java objects, and on
  many phones it covers the game's fixed addresses. So files and reports are handled in another process.
- **Pause has to be waited for.** It ends at a frame's boundary, with the sound written and up to three seconds for a
  save.
- **The renderer asks for its own limits,** so one that the report calls missing need not stop it.

## Checks without a phone

With `JAVA_HOME` exported, run the plain Java tests, the bridge against a
stand-in game and the renderer checks against a simulated driver.

    sh port/android/app/test/run.sh

With `ANDROID_HOME` exported, the same suite tests pausing with controllers.
When platform 35 includes `data/api-versions.xml`, it also asks the Java
compiler to resolve the app's methods and constants. It checks them against
the manifest minimum and direct SDK version guards, including constants
that disappear from compiled code.

After the Android build, make the Linux comparisons with the same PC link.

    arm=port/compat/not_x86
    python3 "$arm/link_arm.py" --arm64 --pc link
    python3 "$arm/link_arm.py" --arm64 --app --keep-game arm64
    python3 "$arm/family_test.py" --app
    python3 port/android/test.py "$NDK"

The last command runs the device stand-ins under AArch64 Linux and
links a static test with Bionic, the real embedded game, its generated
import table and the outer loader. It starts on an empty drive under
`qemu-aarch64` with 4 KB and 16 KB pages, compares both disc pictures
byte for byte with the Linux library, then tests a restart with only the
folders. Logs and pictures are in `build/port/arm64-android/tests`.
Use `--devices` to run the stand-ins alone. The surface test compares
the swapchain with the CPU filters. It needs `vulkaninfo`, llvmpipe's
headless surface and the 64-bit host development package (`libvulkan-dev`
on Debian and Ubuntu). It uses Khronos validation when available and
reports a skip without the driver or `vulkaninfo`.

The tests cover surface ownership and fitting, sound loss and reopening,
touch layout, simultaneous fingers, drags at 30 and 60 reads per second,
a tap during a film, four pad slots and rumble. They check saved reports,
black and delayed frames and whether a fresh driver gets the programs
saved during preparation, at pause and on exit. A phone is still needed
for touch feel, the system linker, runtime address layout, page permissions,
graphics driver and display, film sync, sound routing, real controllers,
backgrounding and sustained level play.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Playing on a phone](docs/playing.md) | the files on the phone, map packs, the controls, the report; [Put the files on the phone](docs/playing.md#put-the-files-on-the-phone), [Add map packs](docs/playing.md#add-map-packs), [Play](docs/playing.md#play) |
| [Building the app](docs/building.md) | [Build and install the app](docs/building.md#build-and-install-the-app), [Music and films](docs/building.md#music-and-films) |
| [The app's calls](docs/app_calls.md) | what the bridge has to keep to, call by call; the limits the report compares; [Driver checks](docs/app_calls.md#driver-checks) |

The values the app gives to the port's settings are in [Settings](../docs/settings.md#more-on-some-of-them).
