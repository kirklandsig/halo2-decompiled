# Android on 64-bit ARM

This page is for building and testing **Halo 2 (native port)** on Linux. The app runs on Android 11 or later
on 64-bit ARM. It needs a Vulkan driver and your own copy of the game. The APK contains no game data.

**To play**, see [the player's guide](docs/playing.md).

## How it works

The game, a 32-bit program, is built as 64-bit ARM code whose addresses have 4 bytes
([how](../compat/not_x86/docs/arm64.md)), and linked with the port into one library, `libgame.so`. The game runs
in a separate process of the app. Seven [calls](docs/app_calls.md) start, pause, resume, close and stop the game, read its
status and fetch the last lines of its log. Android adds five more for the window, gamepads, rumble, films and
turns of the phone.
The library finds room below 4 GB for the game's memory.

The app reads the player's disc image in place or copies the game's files. It gives Vulkan a surface to draw on,
draws the touch controls over the picture and reads the gamepads and, if the player asks, the gyroscope.
It pauses the game when the app goes to the background and keeps a report of the last run that the player can share.

## Build

Follow [Building the app](docs/building.md) to make `libgame.so` and sign and install `halo2.apk` from x86-64 Linux.
The default build uses a test key and leaves out [music and films](docs/building.md#music-and-films).
Keep the same shell open for the checks below.

## The files

| Files | What they are |
| --- | --- |
| `build_app.py` | packages, signs and checks the APK |
| `app/AndroidManifest.xml`, `app/res/` | the app's three activities and what it asks of the phone; its pages, texts and icon |
| `app/java/Main.java`, `Copy.java`, `Documents.java`, `GameFiles.java` | the first page: choosing and copying the player's files |
| `app/java/ImageChoice.java`, `DiscImage.java` | the disc image that the player chose: the right to read it, and what is on it |
| `app/java/Play.java`, `Bridge.java`, `app/bridge.c` | surface, lifetime and calls into the library. [Play.java](app/java/Play.java) gives [Bridge.java](app/java/Bridge.java) the [save root](../docs/saves.md) |
| `app/heap_loan.c`, `low_map.c` and their headers | the game's fixed addresses on loan from the Java heap, and what the report says of the memory below 4 GB ([how](docs/java_heap.md)) |
| `app/java/Overlay.java`, `Touch.java`, `Pad.java`, `Pads.java` | the touch controls, [the hints where to drag](docs/app_calls.md#whether-the-player-can-look-around) and the gamepads |
| A finger presses a button | [`Overlay.onTouchEvent`](app/java/Overlay.java) calls [`Touch.down`](app/java/Touch.java). `Touch.snapshot` sets the button with [`Pad.key`](app/java/Pad.java). `Overlay.send` hands the first player's state to `Bridge.pad`. [bridge.c](app/bridge.c) calls [`port_pad`](../compat/not_x86/app.c) to store it. [`update_pad`](host/pads.c) reads it for the game. |
| `app/java/TouchLayout.java`, `TouchPicture.java` | where each touch control lies and how large it is, also after the player's changes; how it is drawn |
| `app/java/ArrangePage.java`, `ArrangeView.java` | the page on which the player moves and resizes the touch buttons |
| `app/res/values/styles.xml` | the theme of the game's window, black where no picture is |
| `app/java/Slots.java`, `Pushes.java`, `PadList.java` | which player each gamepad plays for, from its first use on, and the report's line on them |
| `app/java/ButtonChoice.java`, `ConsoleButton.java`, `ButtonsPage.java` | which button of a controller stands for which of the console's, and the page where the player chooses |
| `app/java/Tilt.java`, `host/tilt.c`, `tilt.h` | aiming by tilting the phone: the gyroscope, and the turn on its way into the game ([how](docs/app_calls.md#the-phones-turn)) |
| `app/java/SettingsPage.java`, `PictureChoice.java`, `LanguageChoice.java`, `ShadingChoice.java`, `SecondCoreChoice.java`, `ControllerChoice.java`, `TouchChoice.java`, `TiltChoice.java` | the app's settings, and how the game or the touch controls get them |
| `app/java/Sound.java` | audio focus, headphones pulled out |
| `app/java/Report.java`, `LastRun.java` | the report of the last run |
| `app/driver.c`, `host/requirements.h` | the check of the phone's graphics driver |
| `host/window.c`, `surface.c`, `screen.c`, `pads.c` | the port's window, picture and gamepads on Android |
| `host/pictures.h` | the count of the pictures for the report, a part of `graphics/graphics_time.c` |
| [`../sound/android/aaudio.c`](../sound/android/aaudio.c) | the sound output on Android |
| [`../compat/not_x86/`](../compat/not_x86/README.md), `app*.c` and `app*.h` | the library `libgame.so` as the app sees it: the calls, the loading below 4 GB, pause and stop |
| `link.py` | checks library dependencies against Android API 30 and writes the game's import table for `link_arm.py` |
| `test.py`, `build_app_test.py`, `app/test/`, `host/*_test.c` | the checks |

Some files that every system uses hold a few lines for Android alone. This lists them:

    grep -rlE "__ANDROID__|PORT_ANDROID" port --include=*.c --include=*.h

## What is surprising here

- **The game borrows unused addresses from the Java heap.** On many phones the heap covers addresses the game
  needs below 4 GB. Two parts of it [may lend](docs/java_heap.md). The launcher copies files and shares reports in a
  separate process, so that the heap beside the game stays small. If the heap's main space has lent the addresses and
  still grows close to them, the app ends the game.
- **Pause waits for the end of a frame.** `Play.java` makes the call on a separate thread. The game finishes
  drawing and waits for saves and for sound writes to finish. The graphics driver and saves get three seconds
  together from the frame boundary: Android calls an app dead whose main thread stands for about five.
- **A limit marked `MISSING` in the report need not stop the game.** The renderer checks the formats and
  sizes it actually uses.

## Checks without a phone

From the repository's root, with Python 3, clang and a JDK installed and `JAVA_HOME` set to the JDK and exported,
run the following command. It tests the Java heap loan, runs the Java tests and the bridge against a stand-in game,
and checks the app's manifest and the color of the game's window. Look for `PASS` lines.

    sh port/android/app/test/run.sh

With `ANDROID_HOME` exported and `platforms/android-35/android.jar` installed,
the same command also checks that:

- A pause releases the controls. The buttons and triggers work as the player chose.
- A gamepad that Android lists but nobody uses takes neither a player's place nor the touch controls.
  Using a gamepad hides the touch buttons and a finger brings them back.
- The hints where to drag appear only when the player can look around.
- A button moved with a made-up finger appears in the same place in play as on the page for arranging buttons.
- Aiming by tilting works with made-up gyroscope events.

When platform 35 includes
`data/api-versions.xml`, it also uses Build Tools 35.0.1 and asks the Java
compiler to resolve the app's methods and constants. It checks them against
the manifest minimum and direct SDK version guards, including constants
that disappear from compiled code. Then it checks what the page Settings
saves and gives to the game, and uses the page Controller buttons with
made-up taps, keys and triggers.

After the Android build, keep `NDK` set and use the same PC build in `build/port/link`.
The comparisons need `qemu-aarch64`, `taskset`, the AArch64 Linux headers and libraries
under `/usr/aarch64-linux-gnu` and those of GCC 13 under
`/usr/lib/gcc-cross/aarch64-linux-gnu/13`. Run these commands in order. The last test
uses the pictures saved by `family_test.py`. Look for `passes` beside each test in `family_test.py`.
Both tests and `build_app.py` refuse a library if a file it was made of has changed since.
They name up to three changed files and give the command to link again.

    arm=port/compat/not_x86
    python3 "$arm/link_arm.py" --arm64 --pc link
    python3 "$arm/link_arm.py" --arm64 --app --keep-game arm64
    python3 "$arm/family_test.py" --app
    python3 port/android/test.py "$NDK"

The last command runs the device stand-ins under AArch64 Linux and checks
the twelve exports of `libgame.so`. It starts the Linux `libgame.so` in addresses on loan from a stand-in for the Java heap,
which keeps dropping its free pages.
It links a static test with Android's C
library (Bionic), the game, its import table and the loader. Under
`qemu-aarch64` it starts with an empty drive and tests a restart with only
the game and save folders set. For each page size, 4 KB and 16 KB, it
compares the disc error picture byte for byte with the Linux library's.
It also plays a made-up film with sound and looks for its two tones in the wave file
(`PASS the film's own tones arrive on both sides`).
Look for `PASS same BMP sha256` twice. Logs and pictures are in
`build/port/arm64-android/tests`.

To test just the device stand-ins and the surface, run `python3 port/android/test.py "$NDK" --devices`.
This needs the NDK and the ARM64 test tools above. You can skip the game builds and `family_test.py`.
The surface test compares
the swapchain with the CPU filters, also with the wide picture and with
both pictures stretched, on screens of 20:9, 16:9 and 4:3. It needs `vulkaninfo`, llvmpipe's
headless surface and the 64-bit host development package (`libvulkan-dev`
on Debian and Ubuntu). It uses Khronos validation when available and
reports a skip without the driver or `vulkaninfo`.

The tests cover surface ownership and fitting, a driver that does not
answer as the app pauses or gives up its surface, sound loss and reopening,
the places of the touch controls (none over another, and none over the game's
counters in any picture), a layout that the player has changed, on its own screen and on others, their
size when the phone states its dots per inch wrongly, simultaneous fingers, drags at 30 and 60 reads per second,
a tap during a film, four pad slots, rumble and each setting for tilting.
They check saved reports, black and delayed frames and whether a fresh driver gets the programs
saved early in a run, at a pause and on exit. A phone is still needed
for touch feel, the gyroscope, the system linker, runtime address layout, page permissions,
graphics driver and display, film sync, sound routing, real controllers,
backgrounding and sustained level play.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Playing on a phone](docs/playing.md) | the controls, the settings, the report; [Play from a disc image](docs/playing.md#play-from-a-disc-image), [Put the files on the phone](docs/playing.md#put-the-files-on-the-phone), [Add map packs](docs/playing.md#add-map-packs), [Play](docs/playing.md#play), [The wide picture](docs/playing.md#the-wide-picture), [Stretch over the whole screen](docs/playing.md#stretch-over-the-whole-screen), [How the game draws](docs/playing.md#how-the-game-draws), [The controller's buttons](docs/playing.md#the-controllers-buttons), [The controller in the game's pictures](docs/playing.md#the-controller-in-the-games-pictures), [Arrange the touch buttons](docs/playing.md#arrange-the-touch-buttons), [Look around by touch](docs/playing.md#look-around-by-touch), [Aim by tilting the phone](docs/playing.md#aim-by-tilting-the-phone), [Share a report](docs/playing.md#share-a-report) |
| [Building the app](docs/building.md) | [Build and install the app](docs/building.md#build-and-install-the-app), [Music and films](docs/building.md#music-and-films) |
| [The Java heap](docs/java_heap.md) | which parts of Android's Java runtime may lend the game its addresses, and what guards a run |
| [The app's calls](docs/app_calls.md) | what the bridge has to keep to, call by call; the limits the report compares; [Driver checks](docs/app_calls.md#driver-checks) |

The values the app gives to the port's settings are in [Settings](../docs/settings.md#more-on-some-of-them).
