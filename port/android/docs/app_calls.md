# The app's calls

[app.h](../../compat/not_x86/app.h) is the C interface. There is one game
per process. [Play](../app/java/Play.java) owns the surface and serializes
control calls in a separate game process. [Main](../app/java/Main.java) owns
file selection and reports in the launcher's process.
Build the bridge and library together so they agree on the picture
counters in `port_progress`.

[Overlay](../app/java/Overlay.java) draws over the surface inside the safe
edges. [Touch](../app/java/Touch.java) keeps each finger on its first control.
It adds up travel between samples about 33 ms apart. At 80 mm/s the look
stick reaches its limit. Faster swipes saturate and the game applies its
own sensitivity, acceleration and zoom. [Pads](../app/java/Pads.java) keeps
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
  [borrows its place](../../compat/not_x86/docs/app_library.md) from
  the Java runtime's range for large objects where that range covers it.
  The game process still has a Java heap. An allocation there can collide
  with the borrowed pages.

## Driver checks

The report compares a phone's driver with these [drawing limits](../host/requirements.h).
The renderer asks for its own ([device.h](../../graphics/vulkan/device.h)), so a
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
