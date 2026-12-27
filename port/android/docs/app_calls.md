# The app's calls

What an app has to keep to when it loads the game's library, `libgame.so`, and steers it: for work on this app's Java
and its bridge, or on an app of your own around the library. [app.h](../../compat/not_x86/app.h) declares the calls.
Six are the same on every system: `port_start`, `port_status`, `port_pause`, `port_resume`, `port_stop` and
`port_last`. Android has four more: `port_window`, `port_pad`, `port_rumble` and `port_film`.
[A library loaded by a running app](../../compat/not_x86/docs/app_library.md) says how the library is made and where
the game finds its memory.

## Who does what

- [Main](../app/java/Main.java) is the launcher, in a process of its own: it chooses and copies the player's files and
  has the reports.
- [Play](../app/java/Play.java) is the game's process, one game at a time. It owns the surface, and a thread of its own
  makes the calls that can wait, one after another.
- [bridge.c](../app/bridge.c) hands Java's calls to the library. Build the two together, so that they agree on the
  picture counters in `port_progress`.
- [Overlay](../app/java/Overlay.java) draws the touch controls over the picture, inside the screen's safe edges.
- [Touch](../app/java/Touch.java) keeps each finger on the control it touched first. A drag that looks around is added
  up for about 33 ms and becomes the right stick's place: 80 mm a second is the whole way, and a faster swipe turns no
  faster. The game's own sensitivity, acceleration and zoom come on top.
- [Pads](../app/java/Pads.java) reads the gamepads. The first player's slot stays connected when a gamepad takes over
  from touch or the other way round, and each begins with nothing held.

What Android itself does, and what the app makes of it:

- **Touch, keys and sticks** come from Android. A pause releases every control and stops the vibration, and the slots
  stay connected. On return the app looks which gamepads are still there. When Android calls one touch a palm, only
  that finger is let go.
- **Sound.** Android grants the audio focus and tells when another app takes it or the headphones are pulled out. The
  library plays through AAudio. A device that refuses six channels gets stereo, mixed by the port.
- **The picture.** The surface leaves room for the display's cutout, and Vulkan shows the picture on it. The controls
  use the full screen and keep clear of the edges where the system waits for its gestures.

## The files the game gets

Link the bridge to the library, as this app does, or open the library with `RTLD_NOW | RTLD_LOCAL`. Then give
`port_start` two folders, as absolute file names in UTF-8:

- `HALO2_PORT_DRIVE_D`: a folder that can be read, with the player's `maps` folder in it. The game opens files by name
  and seeks in them, so what Android's file picker names by a document URI has to be copied first.
- `HALO2_PORT_ROOT`: a private folder that can be written and stays from start to start. Allow 1.5 GB for the copies
  of the maps, and room for the saves.

Hand on `HALO2_PORT_XBE` unchanged when you have one. The library copies the settings before `port_start` returns.

## The calls in their order

The calls are spread over the life of the activity. Look at each return value, which is left out here.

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

## What each call asks of you

* **Start, pause, resume and stop** go one after another on a thread that may wait. They return zero on success and -1
  on failure.
  - Zero from `port_start` means that the start was accepted. Poll `port_status()` for how it goes: the state, the
    frames, the nanoseconds without the pauses, the live stacks and mappings. At `PORT_ENDED` read `result`.
  - `port_pause` waits for a frame and for the sound's writes, and up to three seconds for a save to finish and for the
    graphics driver, both together. It then goes on without a driver that does not answer, and the log says so.
  - `port_stop` wakes a paused game and joins its threads. A frame that is stuck can hold up either call.
  - After a fatal error of one of the game's threads `port_stop` can return -1 while threads still run. Keep the
    library loaded until it returns zero, and end the activity's callbacks before you unload it.
* **`port_window`** comes after the start and at each change of the surface or its size.
  - The port takes a reference of its own. A new window, or NULL, waits until the old one is out of use and lets it go,
    also while the game is paused. With no window the game goes on unseen.
  - When the graphics driver does not answer, the call returns after three seconds at most and the port leaves the old
    surface alone. It keeps its reference and shows no picture until the driver answers.
  - Take the window away before `surfaceDestroyed` returns, and let no late window come in beside a stop.
  - The picture is fitted to the surface with black bars, and Vulkan scales it, also when the processor draws the game.
    Two pictures can be on their way at once. They are shown in order (FIFO), and the port asks for 60 Hz, so that the
    menus can show each of theirs.
* **`port_pad`** takes a slot, 0 to 3, which the app gives to each Android device.
  - Send the whole state when a gamepad is connected and at each change; NULL disconnects it.
  - The header has the order of the bits and bytes. A pressed face button is 255, and up is positive on both sticks.
    Send a stick's place as the gamepad gives it: the game takes its own dead zone away, and a second one in the app
    would slow the view down. The touch controls send the same kind of state, with `touch` set to 1.
  - The game looks at the state at its own reads, so a tap that is over between two of them is missed.
* **`port_rumble`** gives the strength of both motors. Poll it, scale it to the vibrator there is, and cancel the
  vibration when a gamepad goes, at a pause and at a stop.
* **`port_film(0)`** says whether a film plays, and the app hides its controls then. Call `port_film(1)` when a finger
  comes down: it returns true when a film takes the tap, and the game reads one press of A.
* **`port_last`** can be read at any time. Save what it gives before the next start. The same lines go to logcat under
  `halo2-port`.

`result` is 0 after a stop, and else says why the game ended:

| Result | What it means |
| --- | --- |
| 2 | a fixed place in memory that the game needs was taken |
| 125 | the library's loader found no room for the game, or failed; the reason is in `port_last` |
| 126 | the picture can no longer be shown |

When there was no room, `port_last` also lists what lies below 4 GB, each range as its start and its length in
hexadecimal, and the larger ones of the Java runtime with Android's names for them. A long list is cut. The game
[borrows its place](../../compat/not_x86/docs/app_library.md) from the Java runtime's range for large objects where
that range covers it. The game's process still has a Java heap, so an allocation there can meet the borrowed pages.

## Driver checks

The app's report compares the phone's driver with these [drawing limits](../host/requirements.h). The renderer asks for
its own ([device.h](../../graphics/vulkan/device.h)), so a limit that the report calls missing need not stop it.

**The renderer**, which draws the game's picture:

- The viewport is 4096 square even for a small picture.
- With fewer than 96 components between the shaders it takes a smaller shader.
- The layout of its descriptors keeps two places for reading the colour and the depth in the order in which pixels are
  drawn. It reads them so only when the driver has the feature and allows that use of the images.
- Depth is 24 bits with a stencil, or floating point with a stencil when the driver lacks that. The [lighter
  way](../../docs/settings.md#variables-for-work-on-the-port) of small phone chips (`HALO2_PORT_VULKAN_LIGHT`) tries
  floating point first.
- It uses robust buffer access where there is one. It needs coherent mapped buffers, and BGRA targets that can be
  sampled, blended and copied. Without these the processor draws.

**The presenter** (`host/surface.c`), which shows the finished picture, has a device of its own, also when the
processor draws. It needs a graphics queue for the surface, a swapchain in BGRA8 or RGBA8 that takes transfers, and an
upload buffer that the processor can write to. It checks that the formats can be scaled, and flushes memory that is not
coherent.
