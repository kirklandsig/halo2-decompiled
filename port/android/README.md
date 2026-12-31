# Android on 64-bit ARM

This page is for building and testing **Halo 2 (native port)** on Linux. The app runs on Android 11 or later
on 64-bit ARM. It needs a Vulkan driver and your own copy of the game. The APK contains no game data.

**To play**, see [the player's guide](docs/playing.md).
**To change the app**, start with [the touch buttons](#changing-the-touch-buttons) or
[a setting](#adding-a-setting). You can [test both](#checks-without-a-phone) before building the game.

## How it works

The game, a 32-bit program, is built as 64-bit ARM code whose addresses have 4 bytes
([how](../compat/not_x86/docs/arm64.md)), and linked with the port into one library, `libgame.so`. The game runs
in a separate process of the app. Seven [calls](docs/app_calls.md) start, pause, resume, close and stop the game, read its
status and fetch the last lines of its log. Android adds six for the window and its timings, gamepads, rumble, films and
turns of the phone.
The library finds room below 4 GB for the game's memory.

The app reads the player's disc image in place or copies the game's files. It gives Vulkan a surface to draw on,
draws the touch controls over the picture and reads the gamepads and, if the player asks, the gyroscope.
[System Link](docs/playing.md#system-link-in-your-wi-fi) starts off. Only with the switch on does the game
use local Wi-Fi or a hotspot. The app sends no reports by itself.
It pauses the game when the app goes to the background and keeps a report of the last run that the player can share.

## Build

Follow [Building the app](docs/building.md) to make `libgame.so` and sign and install `halo2.apk` from x86-64 Linux.
The default build uses a test key and leaves out [music and films](docs/building.md#music-and-films).
To keep the release on your phone, [give your build its own package](docs/building.md#beside-the-release).

## The files

| Selected files | What they are |
| --- | --- |
| `build_app.py` | packages, signs and checks the APK |
| `app/AndroidManifest.xml`, `app/res/` | the app's three activities and what it asks of the phone; its pages, texts and icon |
| `app/java/Main.java`, `Copy.java`, `Documents.java`, `GameFiles.java` | the first page: choosing and copying the player's files |
| `app/java/ImageChoice.java`, `DiscImage.java` | the disc image that the player chose: the right to read it, and what is on it |
| `app/java/Play.java`, `Bridge.java`, `app/bridge.c` | surface, lifetime and calls into the library. [Play.java](app/java/Play.java) gives [Bridge.java](app/java/Bridge.java) the [save root](../docs/saves.md) |
| `app/heap_loan.c`, `low_map.c` and their headers | the game's fixed addresses on loan from the Java heap, and what the report says of the memory below 4 GB ([how](docs/java_heap.md)) |
| `app/java/Overlay.java`, `Touch.java`, `Pad.java`, `Pads.java` | the touch controls, [the hints where to drag](docs/app_calls.md#whether-the-player-can-look-around) and the gamepads |
| A finger presses a button | [`Overlay.onTouchEvent`](app/java/Overlay.java) calls [`Touch.down`](app/java/Touch.java). `Touch.snapshot` sets the button with [`Pad.key`](app/java/Pad.java). `Overlay.send` hands the first player's state to `Bridge.pad`. [bridge.c](app/bridge.c) calls [`port_pad`](../compat/not_x86/app.c) to store it. [`update_pad`](host/pads.c) reads it for the game. |
| `app/java/TouchLayout.java`, `TouchPicture.java` | [the starting layout](#changing-the-touch-buttons), the player's changes and how the controls are drawn |
| `app/java/ArrangePage.java`, `ArrangeView.java` | the page on which the player moves and resizes the touch buttons |
| `app/res/values/styles.xml` | the theme of the game's window, black where no picture is |
| `app/java/Slots.java`, `Pushes.java`, `PadList.java` | which player each gamepad plays for, from its first use on, and the report's line on them |
| `app/java/ButtonChoice.java`, `ConsoleButton.java`, `ButtonsPage.java` | which button of a controller stands for which of the console's, and the page where the player chooses |
| `app/java/Tilt.java`, `host/tilt.c`, `tilt.h` | aiming by tilting the phone: the gyroscope, and the turn on its way into the game ([how](docs/app_calls.md#the-phones-turn)) |
| `app/java/SettingsPage.java`, `app/java/*Choice.java` | [how to add a setting](#adding-a-setting) and how the game or the controls get it |
| [SystemLink.java](app/java/SystemLink.java) | the Wi-Fi multicast lock and the hint when there is no Wi-Fi. [How the game finds other players](docs/app_calls.md#system-link) |
| `app/java/Sound.java` | audio focus, headphones pulled out |
| `app/java/Report.java`, `LastRun.java` | the report of the last run |
| `app/driver.c`, `host/requirements.h` | the check of the phone's graphics driver |
| `host/window.c`, `surface.c`, `screen.c`, `pads.c` | the port's window, picture and gamepads on Android |
| `host/pictures.h` | the count of the pictures for the report, a part of `graphics/graphics_time.c` |
| [`../sound/android/aaudio.c`](../sound/android/aaudio.c) | the sound output on Android |
| [`../compat/not_x86/`](../compat/not_x86/README.md), `app*.c` and `app*.h` | the library `libgame.so` as the app sees it: the calls, the loading below 4 GB, pause and stop |
| `link.py` | checks library dependencies against Android API 30 and writes the game's import table for `link_arm.py` |
| `test.py`, `build_app_test.py`, `app/test/`, `host/*_test.c`, `host/direct_test.py` | the checks |

Some files that every system uses hold a few lines for Android alone. This lists them:

    grep -rlE "__ANDROID__|PORT_ANDROID" port --include='*.c' --include='*.h'

## Changing the touch buttons

For your own phone, [arrange the buttons](docs/playing.md#arrange-the-touch-buttons) in Settings.
For a different starting layout in a fork, start at `USUAL` in [TouchLayout.java](app/java/TouchLayout.java).
The entries follow the numbers in [Touch.java](app/java/Touch.java). **LT Grenade** is `GRENADE` (14).
`NEXT` (12) changes the type. In `{-21, -32, 6}` the center is 21 units from the right and 32 from
the bottom. The touch radius is 6. To double the whole button, including the label and ring, leave
the 6 in place and double `spot.unit` for `GRENADE` in `arrange` before it computes `spot.radius`.

That would overlap Zoom and Fire. Move the centers in `USUAL` first. Near the stick, check
`Touch.placeCircle` too. Saved percentages apply to the new size. At 200% for one button and 130%
for all, a radius of 12 needs 62.4 units across. Limit the diameter to the space below the counters,
which can be just 52 units high.

Run [the app tests](#checks-without-a-phone). [TouchTest](app/test/TouchTest.java) checks spacing,
the middle of the picture and the counters. [TouchLayoutTest](app/test/TouchLayoutTest.java) checks
resizing and reset. Its own `USUAL` gives centers and radii **in pixels** on `PHONE`. Check the new
positions before updating those numbers. In [ArrangeTest](app/test/overlay/ArrangeTest.java), check
where the simulated drags land. A moved neighbor can block one.

## Adding a setting

Add the row in [settings.xml](app/res/layout/settings.xml) and its label in
[strings.xml](app/res/values/strings.xml). Explain it in [Playing on a phone](docs/playing.md#settings).

### A touch control

For example, a checkbox to hide the flashlight can share **Hide button** in Arrange.
In [SettingsPage.java](app/java/SettingsPage.java), start at `showTouch`. Read `layout().hidden(Touch.LIGHT)`.
On **OK**, read the latest layout, call `toggle(Touch.LIGHT)` only if the box differs and save
`arrangement()` under `TOUCH_LAYOUT`. This keeps other edits and uses the existing `OFF` list.

Follow `crouch` through `touchLayout()` and `keep(TouchLayout)` to share a pending choice with Arrange.
Have **Done** save edits made there and update the box. A change made only in Settings waits for **OK**.
The layout already goes to `touchForPlay()` and `forReport()`. It needs no game setting.

In [SettingsPageTest](app/test/SettingsPageTest.java), follow `tapToCrouch()` and call your test from
`main`. Hide, reopen and show the button. Check the layout for play, the report and that `forGame`
stays the same. On a phone try **Done** followed by **Cancel** in Settings.

### A setting the game reads

The phone keeps `settings.txt` private. After [adding a player setting](../runtime/README.md#adding-a-player-setting),
give it a control on the app's **Settings** page. Follow [Wide picture](docs/playing.md#the-wide-picture).

1. In [SettingsPage.java](app/java/SettingsPage.java), follow `WIDE_PICTURE`. Give the preference its own
   key. Read it with a default of `false`. In `show()`, see how `showPicture` sets the checkbox and
   returns a call to `keep` that runs only on **OK**.
2. Follow [PictureChoice.java](app/java/PictureChoice.java). Connect `words()` to `forReport()` and
   `settings()` to `forGame()`. The latter sends alternating names and values. Until the player saves
   the page, it omits the picture settings. After that, `HALO2_PORT_WIDESCREEN` goes as `1` or `0`,
   overriding the file. Add any new choice class to `choices` in [run.sh](app/test/run.sh).

[Main](app/java/Main.java) sends the pairs to [Play](app/java/Play.java).
[Bridge.start](app/java/Bridge.java) adds three pairs including the System Link switch. [bridge.c](app/bridge.c) accepts **32 pairs total**
and passes them to [`port_start`](docs/app_calls.md#the-files-the-game-gets). Count the language and the
extra pair for a disc image too. Too many pairs prevent the game from starting.

In [SettingsPageTest.java](app/test/SettingsPageTest.java), check the pairs and report before saving,
after reopening and after turning the choice off. Call the test from `main`.
For the bridge, add the choice to `playersSettings()` in [Test.java](app/test/Test.java) and the expected pair
in the same order in [game.c](app/test/game.c). Run [both checks](#checks-without-a-phone).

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

Keep `app/` in the source tree. Its tests also read files in `port/graphics` and `port/runtime`.
Run these from the repository root. The first checks the package builder with Python 3 alone.
The second needs Python 3, clang and [JDK 21](docs/building.md#the-library) with `JAVA_HOME` exported.
It checks the manifest, window color, heap loan, saved reports and bridge with a stand-in game.
It checks the Wi-Fi lock and the Android host's socket calls on Linux. The radio, interfaces, sockets
and clock are stand-ins. Look for `PASS no sockets` and `PASS a long loss drops the link`.
It also tests saved layouts on other screens, simultaneous fingers and drags at 30 and 60 reads per second.
Look for `PASS 8 screen sizes` and `PASS all controls together`.

    python3 -B port/android/build_app_test.py
    sh port/android/app/test/run.sh

With `ANDROID_HOME` exported and `platforms/android-35/android.jar` installed, `run.sh` also checks the following.

- A pause releases the controls. The buttons and triggers work as the player chose.
- A gamepad that Android lists but nobody uses takes neither a player's place nor the touch controls.
  Using a gamepad hides the touch buttons and a finger brings them back.
- The hints where to drag appear only when the player can look around.
- Buttons stay large enough even when the phone reports the wrong screen density.
- A button moved with a made-up finger appears in the same place in play as in Arrange.
  Look for `PASS a button follows the finger`.
- Aiming by tilting works with made-up gyroscope events.

**For the Settings page test**, use [JDK 21 and platform 35](docs/building.md#the-library)
with `android.jar`, `data/api-versions.xml` and Build Tools 35.0.1. Without the XML file the script
reports the page tests as `Not run`. Look for `PASS Settings and Arrange share Tap to crouch`,
`PASS tilting, wide and stretched picture` (saved choices)
and `PASS JNI UTF-8, settings` (the bridge). It also tests Controller buttons with simulated taps,
keys and triggers and checks Java calls and constants against the minimum Android version and version guards.

### Library and device tests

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
the thirteen exports of `libgame.so`. It starts the Linux `libgame.so` in addresses on loan from a stand-in for the Java heap,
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

For the device stand-ins and both window tests, run `python3 port/android/test.py "$NDK" --devices`.
This needs the NDK and ARM64 test tools above. Skip the game builds and `family_test.py`.
The surface test compares the swapchain with the CPU filters for normal, wide and stretched pictures
on 20:9, 16:9 and 4:3 screens. Install the 64-bit Vulkan headers (`libvulkan-dev` on Debian and Ubuntu).
Both window tests skip without `vulkaninfo` and a headless llvmpipe surface. The surface test uses
Khronos validation when available. With that layer installed, `host/direct_test.py` also compares direct
display with uploads, once with validation and once with ThreadSanitizer.

The device tests cover surface ownership and fitting, a driver that does not
answer as the app pauses or gives up its surface, sound loss and reopening,
four pad slots, rumble, a tap during a film and tilting. They check black and delayed frames
and whether a fresh driver gets the programs saved early in a run, at a pause and on exit. A phone is still needed
for touch feel, the gyroscope, the system linker, runtime address layout, page permissions,
graphics driver and display, film sync, sound routing, real controllers,
backgrounding and sustained level play.

### A System Link match in two Android emulators

Use [Android Emulator 36.5 or later](https://developer.android.com/studio/run/emulator-networking-interconnect)
with its shared virtual Wi-Fi. On an ARM64 host prepare two different ARM64 virtual phones named
`LinkA` and `LinkB`, each with Android 15, Vulkan and room for your copy of the game and its working maps.
Use one APK from [the Android build](docs/building.md#build-and-install-the-app) for both.
Set `APK` to its path and `ISO` to your disc image. Run in a shell with `ANDROID_HOME` set.

    emulator="$ANDROID_HOME/emulator/emulator"
    adb="$ANDROID_HOME/platform-tools/adb"
    "$emulator" -avd LinkA -port 5554 -no-snapshot &
    "$emulator" -avd LinkB -port 5556 -no-snapshot &
    for device in emulator-5554 emulator-5556
    do
        "$adb" -s "$device" wait-for-device
        until [ "$("$adb" -s "$device" shell getprop sys.boot_completed | tr -d '\r')" = 1 ]
        do
            sleep 2
        done
        "$adb" -s "$device" shell ip -4 addr show wlan0
        "$adb" -s "$device" install -r "$APK"
        "$adb" -s "$device" push "$ISO" /sdcard/Download/game.iso
        "$adb" -s "$device" shell am start -n io.github.kirklandsig.halo2port/.Main
    done

Check for two different IPv4 addresses with the same broadcast address. In each window choose
**Choose disc image**, then **Download** and **game.iso**. Follow [Two phones](docs/playing.md#system-link-in-your-wi-fi).
Create the game on LinkA and join on LinkB. Start the countdown, move both players and compare scores at the end.
Swap hosts and repeat. Each window runs its own copy of the APK's `libgame.so`.

During a match try Home for two seconds on LinkB and come back. Try a longer absence too.
To drop Wi-Fi, then restore it, run the following. After a long loss try joining again.

    "$adb" -s emulator-5556 shell svc wifi disable
    sleep 15
    "$adb" -s emulator-5556 shell svc wifi enable

A virtual network cannot establish whether a phone's radio passes discovery broadcasts, how its hotspot
is named or whether it separates players. Try two phones on a router and then on each other's hotspots,
with mobile data still on. Check discovery on Android 11 through 16, a new address after reconnecting,
a call or a locked screen during play, and a second game after **End game**. Try a PC as well and record
both builds. A mixed match has yet to be tried.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Playing on a phone](docs/playing.md) | [Play from a disc image](docs/playing.md#play-from-a-disc-image), [Put the files on the phone](docs/playing.md#put-the-files-on-the-phone), [Add map packs](docs/playing.md#add-map-packs), [Play](docs/playing.md#play), [Share a report](docs/playing.md#share-a-report) |
| [Settings](docs/playing.md#settings) | [System Link in your Wi-Fi](docs/playing.md#system-link-in-your-wi-fi), [The wide picture](docs/playing.md#the-wide-picture), [Stretch over the whole screen](docs/playing.md#stretch-over-the-whole-screen), [The game's language](docs/playing.md#the-games-language), [How the game draws](docs/playing.md#how-the-game-draws), [What to try on a slow phone](docs/playing.md#what-to-try-on-a-slow-phone), [Simpler models](docs/playing.md#simpler-models), [A second processor core and fast cores](docs/playing.md#a-second-processor-core-for-the-drawing), [Finishing triangles on the graphics chip](docs/playing.md#finishing-triangles-on-the-graphics-chip), [Showing the picture on the graphics chip](docs/playing.md#showing-the-picture-on-the-graphics-chip) |
| Controls | [The controller's buttons](docs/playing.md#the-controllers-buttons), [The controller in the game's pictures](docs/playing.md#the-controller-in-the-games-pictures), [Arrange the touch buttons and set Tap to hold](docs/playing.md#arrange-the-touch-buttons), [Tap to crouch](docs/playing.md#tap-to-crouch), [Double tap](docs/playing.md#double-tap), [Look around by touch](docs/playing.md#look-around-by-touch), [Aim by tilting the phone](docs/playing.md#aim-by-tilting-the-phone) |
| [Building the app](docs/building.md) | [Build and install the app](docs/building.md#build-and-install-the-app), [Music and films](docs/building.md#music-and-films) |
| [The Java heap](docs/java_heap.md) | which parts of Android's Java runtime may lend the game its addresses, and what guards a run |
| [The app's calls](docs/app_calls.md) | what the bridge has to keep to, call by call; the limits the report compares; [Driver checks](docs/app_calls.md#driver-checks) |

See [Settings](../docs/settings.md#more-on-some-of-them) for defaults that differ on Android.
