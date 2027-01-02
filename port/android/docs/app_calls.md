# The app's calls

What an app has to keep to when it loads the game's library, `libgame.so`, and steers it: for work on this app's Java
and its bridge, or on an app of your own. [app.h](../../compat/not_x86/app.h) declares `port_start`, `port_status`,
`port_pause`, `port_resume`, `port_close`, `port_stop` and `port_last` on all systems. On Android it adds
`port_window`, `port_pad`, `port_rumble`, `port_film` and `port_tilt`. The Android call
`port_surface_times` in [screen.h](../host/screen.h) reads the window's running totals in nanoseconds
and each thread's count of pictures on a fast core without taking the window lock. The bridge subtracts the totals at launch when it writes
[the report](playing.md#share-a-report). Replacing the surface leaves the totals intact.
[A library loaded by a running app](../../compat/not_x86/docs/app_library.md) says how the library is made and where
the game finds its memory.

## Who does what

- [Main](../app/java/Main.java) is the launcher, in a process of its own: it chooses the player's disc image or
  folder, copies files and has the reports.
- [Play](../app/java/Play.java) is the game's process, one game at a time. It owns the surface, and a thread of its own
  makes the calls that can wait, one after another.
- [bridge.c](../app/bridge.c) hands Java's calls to the library. Build the two together, so that they agree on the
  picture counters in `port_progress`.
- [Overlay](../app/java/Overlay.java) draws the touch controls over the picture. The usual layout lies inside the screen's
  safe edges and below the game's counters. A button that the player moved can lie nearer the edge, clear of the camera
  and of rounded corners. Its two hints, **Drag to move** and **Drag to look**, are there [while the player can look
  around](#whether-the-player-can-look-around), until the first drag in a level. The controls are laid out in millimeters
  by the dots per inch that the phone states. As some state a wrong number, a millimeter there is no less than a 120th and
  no more than a 50th of the picture's height. [TouchLayout](../app/java/TouchLayout.java) has their places and sizes and
  the changes that the player [made to them](playing.md#arrange-the-touch-buttons).
  [ArrangeView](../app/java/ArrangeView.java) shows and changes the same layout, and both draw it by
  [TouchPicture](../app/java/TouchPicture.java).
- [Touch](../app/java/Touch.java) keeps each finger on the control it touched first.
  A drag on Look, Fire or Grenade turns the view in one of [two ways](playing.md#look-around-by-touch).
  Both use millimeters. Both sliders start at 1.0. Multiply **Speed** by **Up and down** for the vertical axis.
  - **Like a thumbstick** samples about every 33 ms. At 1.0, 80 mm a second pushes the right stick all the way.
    At 2.0 it takes 40 mm a second. A faster flick can leave the stick pushed after the finger lifts for up to
    0.2 seconds per 1.0 above 1.0 on that axis. The game applies its response curve, acceleration and rates.
    On foot the base vertical rate is half the horizontal one. A seat can supply either rate itself.
  - **Directly** sends the [angle of each drag](#the-phones-turn) in the next snapshot, including on release.
    The right stick stays centered. At 1.0 a millimeter gives 1.5 degrees on each axis.
- [Pads](../app/java/Pads.java) reads the gamepads. One gets a slot when it is first used: by a button pressed, or by a
  stick, a trigger or a direction pushed at least half way. That Android lists it is not enough, since some phones list a
  part of the phone itself as a gamepad. The first player's slot stays connected when a gamepad takes over from touch or
  a finger brings touch back, and each begins with nothing held. Pads gives each key and each trigger to the console's
  button that the player [chose for it](playing.md#the-controllers-buttons)
  ([ButtonChoice](../app/java/ButtonChoice.java)). A trigger is an axis on some controllers, a key on others and both on
  many, and counts the same.
- [Tilt](../app/java/Tilt.java) runs the gyroscope while the game asks for it ([below](#the-phones-turn)).

What Android itself does, and what the app makes of it:

- **Touch, keys and sticks** come from Android. A pause releases every control and stops the vibration, and the slots
  stay connected. On return the app looks which gamepads are still there. When Android calls one touch a palm, only
  that finger is let go.
- **Sound.** Android grants the audio focus and tells when another app takes it or the headphones are pulled out. The
  library plays through AAudio. A device that refuses six channels gets stereo, mixed by the port.
- **The picture.** The surface leaves room for the display's cutout, and Vulkan shows the picture on it. The strip beside
  the camera shows the window's background, which the [theme of the game's window](../app/res/values/styles.xml) makes
  black, as Vulkan makes the bars around the picture. From Android 15 on, the window always covers that strip. The controls
  use the full screen and keep clear of the edges where the system waits for its gestures. Android works out only at a
  layout where something lies over the picture, so the app asks for one whenever the controls appear or disappear.

## The files the game gets

Link the bridge to the library, as this app does, or open the library with `RTLD_NOW | RTLD_LOCAL`. Then give
`port_start` two places, as absolute file names in UTF-8:

- `HALO2_PORT_DRIVE_D`: a folder that can be read, with the player's `maps` folder in it, or a disc image. The game opens
  files by name, which a document of Android's file picker does not have. For an image that the picker gave, open the
  document, for reading, and write `descriptor:N` with the number of its descriptor. The game makes a descriptor of its
  own for each file, so keep yours open until `port_stop` has returned. It has to be readable at any place:
  `Bridge.image` looks at that and at what is on it before the start. The files of a folder of documents have to be
  copied first.
- `HALO2_PORT_CONTENT`, with an image: the folder of the player's map packs, which with a folder lie beside `maps`.
- `HALO2_PORT_ROOT`: a private folder that can be written and stays from start to start. Allow 1.5 GB for the copies
  of the maps, and room for the saves.

`HALO2_PORT_XBE` names the player's executable where it is not `default.xbe` in that folder. Hand it on unchanged when
you have one. The library copies the settings before `port_start` returns. Any
[player's setting](../../docs/settings.md#the-players-settings) can go along in the same way and goes before
`settings.txt`. This app always sends a language: the phone's as `LANG`, or the one that the player chose as
`HALO2_PORT_LANGUAGE`. The rest is what the player chose on its page Settings:

- **Once that was saved:** the wide picture (`HALO2_PORT_WIDESCREEN`), whether the picture is stretched
  (`HALO2_PORT_WINDOW_FIT`), simpler models (`HALO2_PORT_MODEL_DETAIL`), which controller the game shows
  (`HALO2_PORT_GAMEPAD_KIND`) and the four for tilting.
- **If the player took one of the two:** the way of shading (`HALO2_PORT_VULKAN_LIGHT`).
- **If the player ticked it:** a second thread for the drawing (`HALO2_PORT_SECOND_THREAD`), the fast cores
  (`HALO2_PORT_FAST_CORES`), triangles that the graphics chip finishes (`HALO2_PORT_VULKAN_CORNERS`) and a picture that
  the chip shows with no upload (`HALO2_PORT_WINDOW_DIRECT`).

The app handles controller buttons, touch layout, holds, double taps and both drag speeds and modes before
`port_pad`. [TouchChoice](../app/java/TouchChoice.java) supplies the report. `SettingsPage.touchForPlay()`
sends the drag mode and vertical multiplier with the layout. The overall speed travels separately as
`cameraSpeed`. These choices need no settings in `port_start`.

## System Link

The launcher passes one saved choice to `Play`. [Bridge.start](../app/java/Bridge.java)
always supplies `PORT_ONLINE_WIFI` as the third pair. Only `1` enables networking.
At `0`, or without that pair, the game skips port reservations, interface
queries and sockets. Desktop address settings cannot turn it on.

With the switch on, [SystemLink](../app/java/SystemLink.java) takes the Wi-Fi
multicast lock when the game can run. It releases the lock on pause, surface
loss or exit. A worker checks the phone's interfaces for the player's hint.
The game never waits for that check. The app uses no network scan, location
or microphone permission. Reports still go only where the player sends them.

[The native host](../../online/online_host_posix.c) reads local IPv4 addresses and
masks with `getifaddrs`. The [card worker](../../online/online_host_cards.c) does
the lookup even on the first connection. A Wi-Fi station and a hotspot can
both have addresses. Each gets its own broadcast from its mask. The host
checks each destination against the current subnets and sends with the
matching source address. A mobile default route gives no extra destinations.
The game's two loopback endpoints can still talk to each other on the phone.

A pause stops the game's polls. Other devices keep their own time. On return
the same [address checks as on PC](../../online/docs/strangers_and_failures.md#when-the-network-goes-away)
run again. The game keeps its name through an address change. After all
Wi-Fi addresses disappear it allows 21 seconds in a session or three outside
one, counted from the first missed check. A peer can time out sooner. The
game's exit hook closes any remaining sockets before the next game starts.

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
int turns = port_tilt(0, 0);      /* whether the gyroscope has to run */
port_pad(0, NULL);                /* disconnected */

/* Leaving the foreground. Surface loss can also come first. */
port_pause();
port_window(NULL);                /* before surfaceDestroyed returns */

/* Returning with another surface. */
port_window(next);
ANativeWindow_release(next);
port_resume();

/* The player ends the game: a campaign level is saved first. Then poll the state. */
port_close();

/* Finish, including when port_status().state reached PORT_ENDED itself. */
port_window(NULL);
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
    `may_look` there says [whether the player can look around](#whether-the-player-can-look-around).
  - `port_pause` waits for a frame and for the sound's writes, and up to three seconds for a save to finish and for the
    graphics driver, both together. The three seconds apply to the timed waits. Reaching the frame, finishing
    a write and entering the driver can take longer.
  - `port_close` asks the game to end as [the close of a PC's window](../../window/docs/closing.md#closed-in-a-campaign-level)
    does, and returns at once. It wakes a paused game, which makes no sound from then on. A campaign level that one player
    plays is left first, which saves its last checkpoint. That takes some seconds, 36 at most while pictures come. Poll
    `port_status()` until the state is `PORT_STOPPING` or `PORT_ENDED`, then call `port_stop` in any case. The app waits
    45 seconds at the most.
  - `port_stop` wakes a paused game and joins its threads. It saves nothing. A frame that is stuck can hold up this call and
    a pause.
  - After a fatal error of one of the game's threads `port_stop` can return -1 while threads still run. Keep the
    library loaded until it returns zero, and end the activity's callbacks before you unload it.
* **`port_window`** comes after the start and at each change of the surface or its size.
  - Call `port_window(NULL)` before `surfaceDestroyed` returns. Stop sending windows before stopping the game.
    With no window the game goes on unseen.
  - The latest request wins. The port keeps its own reference to the old window until the driver finishes with it.
    A helper can close it even during a pause. The call waits up to one second for the helper. A resize can be in
    this wait just before removal, so allow for both. The app can return while a driver call is still in progress.
  - A change during acquisition skips the picture. If the renderer is busy, the next picture or the renderer's
    release can finish the change. A driver that never returns can still hold up drawing and stopping the game.
    If the upload device reports that it was lost, the port tries to open it again at the next picture.
  - The picture is fitted to the surface with black bars, as 4:3 or, with `HALO2_PORT_WIDESCREEN=1`, as 16:9. With
    `HALO2_PORT_WINDOW_FIT=stretch` either one fills the surface. It is 640 by 480 dots in each case, and never cut
    off. Vulkan scales it, also when the processor draws the game.
    Two pictures can be on their way at once. They are shown in order (FIFO), and the port asks for 60 Hz, so that the
    menus can show each of theirs.
* **`port_pad`** takes a slot, 0 to 3, which the app gives to each Android device.
  - Send the whole state when a gamepad is connected and at each change; NULL disconnects it.
  - The header has the order of the bits and bytes. A pressed face button is 255, and up is positive on both sticks.
    Send a stick's place as the gamepad gives it: the game takes its own dead zone away, and a second one in the app
    would slow the view down. The touch controls send the same kind of state, with `touch` set to 1,
    or 2 for **Fire both weapons with one button**. The left trigger still reports only **Grenade**.
    In `mouse_look.cpp` the game checks both hands for that frame before copying Fire to the left weapon.
    A queued left trigger could first reach the game after the player dropped a weapon.
  - On slot zero with touch, `drag_right` and `drag_down` give radians since the last call, positive right and down.
    Set both to zero for stick aiming or when nothing moved. The app appends the two float bit patterns to the
    14 words of a direct touch snapshot. Build the bridge and library together so `port_pad_state` agrees.
  - The game looks at the state at its own reads, so a tap that is over between two of them is missed.
* **`port_rumble`** gives the strength of both motors. Poll it, scale it to the vibrator there is, and cancel the
  vibration when a gamepad goes, at a pause and at a stop.
* **`port_film(0)`** says whether a film plays, and the app hides its controls then. Call `port_film(1)` when a finger
  comes down: it returns true when a film takes the tap, and the game reads one press of A.
* **`port_tilt`** takes how far the phone was turned since the last call and returns whether the game takes such turns
  now. Poll it with two zeros, run the gyroscope only while it returns true, and stop that at a pause.
* **`port_last`** can be read at any time. First come the lines that stay for the whole run: where the sound goes, the
  films, the map packs. Save what it gives before the next start. The same lines go to logcat under
  `halo2-port`.

Before `port_start` this app frees the game's fixed addresses where [the Java heap covers them](java_heap.md), and it gives
them back once `port_stop` has returned zero. While the game runs it looks whether that heap grows toward the game.

`result` is 0 after a stop, and else says why the game ended:

| Result | What it means |
| --- | --- |
| 2 | a fixed place in memory that the game needs was taken |
| 125 | the library's loader found no room for the game, or failed; the reason is in `port_last` |
| 126 | the picture can no longer be shown |
| 134 | the game aborted |

The app adds results of its own, below zero (`Play.java`). -1 means that the game could not be stopped, -2 that Java could
not load the library, and -3 that the player's disc image could not be opened any more. -4 means that the app ended the
game as a precaution, because the Java heap may have come close to the game's memory.

When there was no room, `port_last` also lists what lies below 4 GB, each range as its start and its length in
hexadecimal, and the larger ones of the Java runtime with Android's names for them. A long list is cut there. The bridge
puts two things of its own around the library's text, taken right before the start. The report keeps both. It leaves the
library's list out only when a fixed place was taken (result 2):

- **First of all a line for each fixed place of the game**, `port app: fixed place 0x80060000+3fa0000:`, with the name,
  the range and the rights of what lay there, and whether the game got the place, or why not. Some programs through which
  a player sends the report cut it, one of them after 512 characters.
- **As its last line all ranges below 4 GB**, uncut, when there was no room. Neighbors count as one range.

## The phone's turn

A direct drag and a tilt each give an angle, like [the mouse](../../window/docs/mouse_aim.md).
The two angles add. Neither depends on the frame rate.

**Direct drag.** `port_pad` adds the touch angles while the first player can look around.
`host/tilt.c` takes their sum at the next pad read, even with tilt off. A read replaces any unused turn.
A gap over 250 ms, a menu, a pause, a scene that holds the view or a gamepad taking over drops the drag.

In [mouse_look.cpp](../../window/mouse_look.cpp), `port_touch_look` takes that turn once, applies the game's
look inversion and divides the angle by the frame time. The game adds these rates after the stick's response,
seat rates and acceleration. It applies zoom, stun and aim assist, then multiplies by the same frame time.
Scripts see both the resulting turn and the vertical direction of the finger before inversion.
The game still limits pitch and the turn in a seat.

**Tilt.**

1. **`Tilt.java`** multiplies the gyroscope's rates by the time between two events. It takes them along the edges of the
   picture, for each way the phone can be held. Turning the phone like a steering wheel does nothing. Less than 0.3
   degrees a second counts as a still hand; everything else goes on at once and in full, with no smoothing. The first
   event after a start, one after a gap of more than 0.1 seconds and one as the picture turns round only tell the time.
2. **`port_tilt`** adds the angles up until the game reads the first player's pad. They wait beside the pad's state and
   do not change it, so touch and a gamepad work on.
3. **`host/tilt.c`** takes the sum at that read, multiplies it by the player's speed and swaps the directions that the
   player swapped. If the game did not read for a quarter of a second, it was loading or stood still, and the sum is
   dropped.
4. **`mouse_look.cpp`** adds it once to the turn that the sticks made of that picture, under the game's rules: smaller
   by the zoom's magnification, slower for a stunned player, and nothing in a pause or while a script holds the view.

**When the gyroscope runs.** `port_tilt` returns true while the setting is on and the game has let the player turn the view
within the last half second. So the sensor rests in menus, films and scenes that hold the view, while a level loads,
and whenever the app is not in front. With `zoomed` it runs in the whole level, since it takes a moment to start.

**Help with the aim.** Shots can bend toward a target in both modes. The game slows stick turns and direct
drags over a target. Either a turn or movement can make the view follow it. Tilt alone neither starts that
tracking nor gets slowed. It adds its angle after aim assist and has its own inversion switches.

## Whether the player can look around

The hints that say where to drag would cover words in the game's menus, such as those on **A** and **B** at the lower
edge. So the app shows them by one rule: **the game lets the first player turn the view now.** The game itself says so.

1. **`mouse_look.cpp`** runs for each picture in which the game reads the player's sticks for the view. It says whether
   they may turn it: not in a pause, not in a menu, and not while a script holds the view.
2. **`host/tilt.c`** notes the answer for the first player, also when aiming by tilting is off.
3. **`port_status`** gives it as `may_look`. It is 0 from the first picture that says no, and also when no picture has said
   yes for half a second, as in the main menu, during a film and while a level loads. It is 2 while touch **Fire** fires
   both weapons: `twoWeapons` in `Bridge.java` lights the **Grenade** button then.
4. **`Overlay.java`** learns it every 50 ms. The first drag while it is 1 takes the hints away until the next start of the
   game. A finger beside the buttons of a menu does not count.

## Driver checks

The app's report compares the phone's driver with these [drawing limits](../host/requirements.h). The renderer asks for
its own ([device.h](../../graphics/vulkan/device.h)), so a limit that the report calls missing need not stop it.

**The renderer**, which draws the game's picture:

- The viewport is 4096 square even for a small picture.
- With fewer than 96 components between the shaders it takes a smaller shader.
- The layout of its descriptors keeps two places for reading the color and the depth in the order in which pixels are
  drawn. It reads them so only when the driver has the feature and allows that use of the images.
- Depth is 24 bits with a stencil, or floating point with a stencil when the driver lacks that. [The lighter
  way](../../graphics/docs/shaders.md#the-lighter-way) tries floating point first. See [how the game chooses](../../graphics/docs/shaders.md#which-way-is-taken).
- It uses robust buffer access where there is one. It needs coherent mapped buffers, and BGRA targets that can be
  sampled, blended and copied. Without these the processor draws.

**The presenter** (`host/surface.c`), which shows the finished picture, has a device of its own for pictures that are
uploaded, also when the processor draws. With `HALO2_PORT_WINDOW_DIRECT=1` it can borrow the renderer's device and show a
picture with no upload. The renderer then applies the brightness curve. The presenter needs a graphics queue for the surface, a swapchain in BGRA8 or RGBA8 that takes transfers, and an
upload buffer that the processor can write to. It checks that the formats can be scaled, and flushes memory that is not
coherent. The presenter applies the frame's brightness curve as it packs the upload, before either scaling
pass. If the game already applied the curve to check the first visible picture or save a window capture,
the presenter receives those pixels without a curve.
