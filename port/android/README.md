# Android on 64-bit ARM

**Halo 2 (native port)** needs Android 11 or later, a compatible graphics driver
and your own copy of the game. The package contains the program
and no game data. The build and the automated checks run on Linux.

## Put the files on the phone

* Open the app and tap **Choose game folder**. In Android's picker choose
  the folder containing `default.xbe`, the whole `maps` folder including
  `fonts`, and optionally `bink` for the films. Use unpacked local files.
  The picker has to provide file sizes and allow continued read access.
* The game needs files it can seek in. The app checks for the executable,
  the three shared and menu maps, a level and the font table, then copies
  the files. It checks names and sizes only. Allow about 4 GB for the
  copy and another 2 GiB for working maps and saves. **Stop copying**
  keeps the work so far. The screen stays on while it copies. After
  leaving the app, use **Continue copying**.
  Keep the source in place until it finishes.
* By cable, open the app once, then put the same files straight into
  `Android/data/io.github.kirklandsig.halo2port/files/game/` on the
  phone's shared storage. For example, the file at the top is
  `game/default.xbe`. Return to the app to have it check the folder.
  If the computer cannot see that folder, use the picker.
* The first page also replaces or deletes this copy, including a cable
  install. A replacement needs space for both copies until it finishes.
  Deleting the copy leaves private saves alone. Uninstalling the app
  removes its files, including saves.

## Add map packs

The game reads downloaded map packs by itself. They have to be your own and
are never part of this project. Put each pack into a folder of its own, with
all its files, and all of them into one folder `content`. [What a pack
holds](../README.md#map-packs).

* If `content` lies beside `maps` when you choose the game folder, the app
  copies the packs with the game's files.
* Later, tap **Add map packs** and choose the folder that holds the packs.
  The app copies only them, every file of each. A pack in a folder of the same
  name is replaced. Packs that you added with an earlier version of the app
  are whole, so there is no need to add them again.
* By cable, put the folder `content` into
  `Android/data/io.github.kirklandsig.halo2port/files/game/`, beside `maps`.

The first page says how many packs are there. All their maps are in the list
of a custom game. Nobody knows yet whether the packs that came with the
game's later updates run on the disc's version. If a map is missing or does
not start, use **Share report**. It says what is wrong with which pack, in
numbers alone, and leaves out the names of your folders and of the maps.

## Play

Tap **Play** and hold the phone either way in landscape. A gamepad takes
over from touch for player one. Unplug it to bring the buttons back.
Up to four gamepads can play.

* Press **Start** at the title or to pause in a level. Use the arrows in
  menus, **A** to choose and **B** to go back. For a profile name, use
  the arrows and **A** on the game's keyboard. **X** erases, **Light**
  inserts a space and **Start** finishes.
* Drag on the left to move. Lift and start anywhere free to centre the
  stick there. Drag on the right to look. You can also drag while holding
  **Fire** or **Grenade** with the same finger. **Next grenade** changes
  the type. With two weapons, **Grenade** fires the left one.
* **A** jumps, **B** strikes and **Y** switches weapons. Tap **X** to reload
  or hold it to use something or get in a vehicle. Hold **Crouch** or tap
  **Zoom**. Labels assume the game's default controls.

At the first menu and when a level opens, the driver may spend several
seconds making drawing programs. The previous picture can stay on screen
or the screen can be black. After two seconds the app says “Preparing
the graphics. This takes longer the first time.” The message stays until
the first visible picture reaches the screen. Films have no such message.
The app saves the work the driver makes available, including on pause,
so the next start can reuse it.

Home pauses and returning resumes. The phone's Back action pauses too
and asks before it ends the game.
The **Back** button on the picture belongs to the gamepad. After losing
sound to another app for good or unplugging headphones, check the volume
and tap **Resume**.

The only manifest permission is vibration for gamepads. There is no
runtime permission prompt. The picker gives read access to the selected
tree for the copy, released on completion or deletion. There is no
network permission or analytics. **Share report** opens Android's share
sheet with the build, phone model, Android version, page size, graphics
details and filtered diagnostics from the last run. A memory placement
failure can include low address ranges without file names. Nothing is
sent automatically.

The app keeps one report in its private folder. A separate thread saves
the filtered lines at launch, then every ten seconds. A final save says
whether the player or the game ended the run. If Android stops the process,
the last complete snapshot says the run was cut off. Share it before
starting another game. The report includes

* total pictures and the mean time per picture in menus and levels.
  Loading and films are outside those two averages.
* time on the drawing thread for the game, vertex programs, other drawing,
  making programs, waiting for the chip, showing pictures and pacing.
  Work done in parallel appears only where this thread waits for it.
* what the game waited for, as part of its time: its checkpoint, a level's
  data, a map's copy on its way to storage, saves, other files, memory.
  "Processor" is the time in which the game, vertex and drawing parts had
  none. "Pictures held" counts those the game makes and does not show at a
  return to a checkpoint, a cut or a new place, three for one as on the
  console.
* active time from launch to the first visible menu or level picture and
  the number of drawing programs made by then. Pauses stop the clock.

With the decoder included, the game plays music and
any films in `bink`. Tap anywhere or press a gamepad button to skip a film.
There are no keyboard controls, network play or disc image import.
The app can pause a live game. If Android kills its process, play starts
again from the game's own saves.

## Build

From the repository root on Linux, set the paths to your SDK and JDK.

    export ANDROID_HOME=/path/to/sdk
    export JAVA_HOME=/path/to/jdk-21
    export NDK="$ANDROID_HOME/ndk/27.3.13750724"

Use the [64-bit ARM prerequisites](../compat/not_x86/README.md#64-bit-arm-with-addresses-of-4-bytes)
and the PC's LLVM 18. The first command supplies the order and names of
the objects. Skip it if the PC link is current. No PC game needs to run.

    python3 port/link.py --game-opt 2 --port-opt 3 --reuse
    python3 port/compat/not_x86/link_arm.py --arm64 --app --android "$NDK"

Use `--pc TAG` for another PC link. After a change to host code alone,
`--keep-game` reuses the Android game objects. Rebuild after changes to
shared headers. The game's four-byte addresses still come from the PC's
compiler. Android reserves register x18, so these objects have their own
folder. The NDK compiles the native C and links both parts against Bionic.
The link checks the imports against the libraries for API 30 and checks
the load segments. No shared C++ runtime is needed.

Keep `image.elf` with the build for debugging. The game image inside
`libgame.so` moves on each load as needed. Subtract the logged slide
from a game instruction address before looking it up in `image.elf`.

### Build and install the app

Use the [exported paths](#build) above with platform 35, build-tools 35.0.1,
NDK r27d and JDK 21. Use a build folder outside the repository. With USB debugging enabled on the phone
and the SDK platform tools installed, run

    out="$HOME/halo2-android"
    python3 port/android/build_app.py "$out"
    "$ANDROID_HOME/platform-tools/adb" install -r "$out/halo2.apk"

The packager prints the path to `halo2.apk`. A successful install prints `Success`.
Or copy the APK to the phone and open it with the system installer.
Keep `test.p12` in the build folder to install later tries over this one.
Its password is public. For distribution use your own keystore with
`--key FILE`. The signer prompts for its password, or reads it from the
file given with `--password FILE`. Android requires the
same signing key for updates.

The script also accepts `--sdk DIR --jdk DIR --ndk DIR` and `--library FILE`
(default `build/port/arm64-android/libgame.so`). It builds the JNI bridge
against that library, checks the native libraries and their imports, packages
only `arm64-v8a`, aligns for 16 KB pages, signs, verifies and reads the
manifest back. The minimum API is 30 and the target is 35. The version
name identifies the game library, app sources and any decoder files.
Generated Java and intermediates stay in a temporary build folder.

### Music and films

Without `--decoder` the app has sound effects alone. To include music and
films, export `NDK` and use a checked FFmpeg release archive (tested with
8.1.4). Give the script a new or empty work folder.

    sh port/library/film_decoder_build.sh android ffmpeg-8.1.4.tar.xz build/ffmpeg build/decoder
    python3 port/android/build_app.py "$out" --decoder build/decoder

**Licences** on the first page shows the port's licence and source address.
With the decoder it also shows the build note and the LGPL 2.1 text.
To replace FFmpeg, rebuild the [public port](https://github.com/kirklandsig/halo2-decompiled)
with `--decoder FOLDER` pointing to your own compatible arm64-v8a build.
Supply `libavcodec.so`, `libavutil.so`, `film-decoder.txt` and
`film-decoder-licence.txt` under those names. Sign and install as above.
Keep the same signing key to update in place.

## The app's calls

[app.h](../compat/not_x86/app.h) is the C interface. There is one game
per process. [Play](app/java/Play.java) owns the surface and serializes
control calls in a separate game process. [Main](app/java/Main.java) owns
file selection and reports in the launcher's process.
Build the bridge and library together so they agree on the picture
counters in `port_progress`.

[Overlay](app/java/Overlay.java) draws over the surface inside the safe
edges. [Touch](app/java/Touch.java) keeps each finger on its first control.
It adds up travel between samples about 33 ms apart. At 80 mm/s the look
stick reaches its limit. Faster swipes saturate and the game applies its
own sensitivity, acceleration and zoom. [Pads](app/java/Pads.java) keeps
slot zero connected through a change of source, starting each with nothing held.

Android reports touch positions, key changes and joystick motion. Pause
releases the controls and stops vibration while keeping the slots connected.
On return the app checks which devices are still present. A rejected palm
releases only that pointer when Android identifies it.

Android grants audio focus and reports interruptions and headphone removal.
AAudio opens the output stream and accepts the game's mixed samples.
If the device refuses six channels, the port mixes them to stereo.
The native window supplies the size and the surface for Vulkan to present
the picture. The game surface leaves room for the display cutout. The
controls use the full screen and keep clear of the system gesture areas.

Link the bridge to the library or open it with `RTLD_NOW | RTLD_LOCAL`.
Use ordinary absolute UTF-8 file names. Give the game a readable directory
containing the player's `maps` folder and a separate writable private
directory which persists across launches. A document URI needs a local
file tree the game can open and seek in. Allow up to 1.5 GB for map
copies as well as space for saves. Pass `HALO2_PORT_XBE` unchanged when
supplied. The library makes a private copy of the settings.

A typical sequence in the bridge, with the calls spread over the lifetime
of the activity, is shown below. Check return values in the caller.

```c
struct port_setting_pair files[] = {
	{"HALO2_PORT_DRIVE_D", player_folder},
	{"HALO2_PORT_ROOT", private_folder}
};
if (port_start(files, 2) != 0)
	return;                       /* read port_last for the reason */

/* Surface available, or replaced. Each window here is a caller-owned reference. */
port_window(window);
ANativeWindow_release(window);

port_pad(0, &snapshot);           /* connect and update */
struct port_motors m = port_rumble(0);
port_pad(0, NULL);                /* disconnected */

/* Leaving the foreground. Surface loss can also come first. */
port_pause();
port_window(NULL);                /* before surfaceDestroyed returns */

/* Returning with another surface. */
port_window(next);
ANativeWindow_release(next);
port_resume();

/* Finish, including when port_status().state reached PORT_ENDED itself. */
port_stop();
struct port_progress end = port_status();
char tail[4096];
port_last(tail, sizeof tail);
```

* Serialize start, pause, resume and stop on a control thread. They return
  zero on success and -1 on failure. A successful start means accepted.
  Poll `port_status()` for state, frame count, elapsed nanoseconds excluding
  pauses, live stacks and mapping count. Read `result` at `PORT_ENDED`.
  Pause waits for a frame and sound writes and allows up to three seconds
  for saves to finish. Stop wakes a pause and joins the threads. A stuck
  frame can delay either call. After a fatal worker error, stop can return
  -1 with threads still running. Keep the library loaded until stop succeeds.
  End callbacks from the activity before unloading.
* Call `port_window` after start and on each change of size or surface.
  The port takes a reference. Passing NULL or replacing the window waits
  for presentation and drops the old reference, even while paused. With
  no surface the game continues unseen. Detach synchronously on surface
  destruction. Keep late attachments from racing a stop. The frame is
  fitted to the surface with black bars. Even with software drawing,
  Vulkan scales the frame, not the processor. Two uploads can be in flight.
  Presentation uses FIFO and requests 60 Hz so menus can show every frame.
* Assign Android device IDs to slots 0 through 3. Send a whole state
  when connected and on changes. Use the bit and byte order in the
  header, 255 for a pressed face button, and up positive for both
  vertical axes. Apply the controller's dead zones in the app. State
  is sampled, so a tap entirely between reads can be missed. Poll
  both motor strengths, scale them to the available vibrator and
  cancel vibration on disconnect, pause or stop. Touch uses the same
  snapshots. `port_film(0)` tells the app when to hide the controls.
  On touch down, `port_film(1)` returns true if a film takes the tap and
  gives the game one press of A on its next read.
* Read `port_last` at any time. The same diagnostics go to logcat
  under `halo2-port`. A fixed address in use ends the start with result
  2. A loader failure gives 125 and a permanent presentation failure
  gives 126. Save the tail before the next start.
  Room failures include the low mappings as hexadecimal start+byte
  counts when the process map is readable, with Android's names for the
  Java runtime's larger ranges. Long maps can be truncated. The game
  [borrows its place](../compat/not_x86/README.md#a-library-loaded-by-a-running-app-on-64-bit-linux) from
  the Java runtime's range for large objects where that range covers it.
  The game process still has a Java heap. An allocation there can collide
  with the borrowed pages.

## Driver checks

The report compares a phone's driver with these [drawing limits](host/requirements.h).
The renderer asks for its own ([device.h](../graphics/vulkan/device.h)), so a
limit that the report calls missing need not stop it.
The viewport is 4096 square even for a small picture. Fewer than 96
components between shaders selects the smaller shader. The descriptor
layout reserves two input attachments. Ordered reads require driver
support for both the feature and the image uses. The renderer tries
24-bit depth with stencil, then floating-point depth with stencil, and
can work through memory. It uses robust buffer access when available.
The renderer needs coherent mapped buffers and sampled, blendable BGRA
targets with transfers. It can fall back to software. The separate
presenter still needs a graphics queue for the surface, a swapchain
that takes transfers in BGRA8 or RGBA8 and a host-visible upload buffer.
It checks the blit formats and flushes noncoherent memory.

## Settings

Use name and value pairs at start. Settings normally take precedence
over `settings.txt` in the private folder. Use `HALO2_PORT_SETTINGS_FILE=0`
to ignore that file. The app need not modify its environment.

| Setting | Effect |
| --- | --- |
| `HALO2_PORT_GRAPHICS` | Defaults to `vulkan` with software fallback. Use `software` for comparison. |
| `HALO2_PORT_WINDOW` | On by default. Use `0` for headless runs. |
| `HALO2_PORT_WINDOW_FILTER` | `sharp` (default here), `nearest` or `linear`: see [Sharp or smooth pixels](../window/README.md#sharp-or-smooth-pixels). |
| `HALO2_PORT_WINDOW_FIT` | `any` fills the available space keeping the aspect ratio. `whole` prefers whole multiples of the frame height. Android sets the surface size, so desktop `HALO2_PORT_WINDOW_SCALE` cannot resize it. |
| `HALO2_PORT_RASTER_THREADS` | Limit software drawing workers, for example to `4`. |
| `HALO2_PORT_SOUND_OUTPUT` | Defaults to `auto` for AAudio. `off`, or an empty value, gives silence. Output retries after a route loss. |
| `HALO2_PORT_GAMEPADS` | `0` disables physical pads. A gamepad script takes precedence. |
| `HALO2_PORT_GAMEPAD_SWAP_XY` | `1` exchanges X and Y. |
| `PORT_ONLINE_ADDRESS` | Defaults to `off`. |

The app needs no desktop window system, input devices in the file system,
home directory, temporary directory or installed fonts. Use absolute
paths for optional files too.

## Headless checks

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
