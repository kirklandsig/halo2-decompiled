# The device: how its parts meet

This page follows the game's graphics calls through the device to the screen.
See [The words used here](words.md) for the names the drawing code uses.

**Calls from the game.** The game calls plain functions with the console's names and
calling conventions. Each has the symbol the compiled game expects. Where `port/platform`
declares a function, the compiler checks the device's definition against that declaration. The game declares six calls itself, and `graphics_core.h` repeats those six.
Most of the game's calls stand in
`graphics_calls.c` and `graphics_calls_after.c` and go on to the device's functions
(`PORT_GFX_CALL`); the push buffer's own are in `graphics_push.c`. The data the game reads
and writes by name are plain C data.

**The device object.** The device pointer names one block of 0x2000 bytes.
The game reads and writes the push pointer at +0 and a flag word at +8, and it
reads the push limit at +4. The near and far depth clip planes lie at +0x1c10
and +0x1c14 and their flags at +0x1c18.

**The push buffer** holds commands the game writes directly for the graphics
device. The port allocates the size the game asks for (at least two segments)
and leaves room for the game to write up to 0x80 words past the limit. A request that does not fit
in the space left starts again at the beginning. A request too large for
the whole buffer gets a larger one.
[What the game writes into the push buffer itself](#what-the-game-writes-into-the-push-buffer-itself)
lists the commands.

**Video memory.** The game keeps a resource's place as a physical address and
reaches it by setting its top bits: 0x80000000 for its own reads, 0xf0000000
for what it locked. The game uses physical addresses from 0x61000 up to
0x3145000. The device takes the rest of the console's 64 MB, from 0x3145000
up to 0x4000000. At startup `port_video_map` in `graphics_memory.c` asks
the runtime to map [one block at two addresses](../../runtime/docs/memory.md#one-block-at-two-addresses-the-graphics-memory).
If that fails, it tries the first address alone.
See [The fixed places](../../runtime/docs/memory.md#the-fixed-places) for the addresses and retries.

**Formats and sizes** come from the game's own tables: `g_texture_hardware_format_table` (its bitmap
formats to the device's) and `g_bitmap_bits_per_pixel_table` (bits per pixel, 32 for an unlisted format).
A linear texture stores pixels in rows. A swizzled texture interleaves the bits of the column and
row numbers to find each pixel in memory (`port_swizzle`). The device stores its own textures' levels
from largest to smallest, each starting on a 128-byte boundary. In map data the levels
are packed together and each cube face starts on a 128-byte boundary. A cube map has six faces in
succession, each with its own set of levels.

**Between the folders.** `port/link.py` builds the C files here (on Linux with
`test.py`'s `RUNTIME_CC`) and `blank_wait.cpp` and links them into the game; the
tests' files and `host/` stay out. The device calls `port/runtime` (memory at two
addresses, page protection, threads' stacks, time), `port/window` (each presented
frame, the window's messages) and `port/sound` (which has to go on while the
device waits). On 32-bit Windows and ARM some of the interface's structures with
64-bit members are larger, so `graphics_vulkan.c` checks each one's size for the
host as it is compiled.

## A frame's way to the screen

1. **States and data.** The game [sets a target and clears it](../graphics_device.c).
   [State calls](../graphics_state.c) store values for later draws. The game can write
   [textures and vertex buffers](../graphics_resources.c) directly after asking whether they are busy.
2. **A draw** comes as [immediate vertices](../graphics_draw.c), from [vertex streams](../graphics_streams.c)
   with or without indices, or as [push commands](../graphics_push.c). For an indexed draw,
   [graphics_calls.c](../graphics_calls.c) calls the device's own function directly or queues
   a copy of the indices for the [second thread](#a-second-thread-for-the-drawing). Each index is a 16-bit offset from the base vertex.
3. **The vertex stage.** The processor runs [the game's vertex program](../graphics_program.c)
   for both paths. The program produces window coordinates, depth in 24-bit steps, colors
   and texture coordinates. For some indexed draws with at least 24 distinct vertices,
   `port_stream_run_named` in [graphics_streams.c](../graphics_streams.c) computes positions first.
   `port_vertices_finish` fills in the other values only for vertices needed for clipping or drawing.
4. **Triangles.** [`port_target_draw_on`](../graphics_target_draw.c) first tries to describe each
   triangle by [three vertex numbers](../graphics_triangles_named.c). For points, lines and other
   draws that need the full vertices, [`port_assemble`](../graphics_triangles.c) writes out the triangles.
   Both routes apply the same [clipping and coverage rules](picture_rules.md).
5. **Pixels.** `port_target_dispatch` chooses a path for each draw.
   - *Vulkan* records a draw with [a pipeline for its shape](shaders.md). A shape describes
     the shaders and pipeline state that several draws can share.
   - *Software* takes over when Vulkan is off or declines a draw. [`port_raster_list`](../graphics_queue.c)
     draws immediately or queues work for threads that draw [bands of rows](words.md).
     The [rasterizer](../graphics_raster.c) finds the covered pixels. The [pixel stage](../graphics_pixel.c)
     tests and shades them. The results go into the game's memory.
6. **The present.** [The game's swap call](../graphics_calls_after.c) can itself be queued
   on the drawing thread. Otherwise it waits for queued calls.
   On a direct swap [the device](../graphics_device.c) runs pending push commands first.
   On a queued swap they run ahead of the swap in the queue. Both call
   [`port_target_present`](../graphics_present.c). Vulkan submits its commands. Normally the game
   goes on while the card draws. [Comparing the two paths](measuring.md#pictures-and-measurements-of-a-run)
   waits for the result. The window usually shows the previous frame with
   [its own brightness curve](#tinting-the-finished-frame).
   The front and back buffers exchange memory so the game can read the last frame through
   the front buffer. The game waits for its display interval after the flip or as soon as it queues the swap.

**The memory and the backend's images.** The game may read or write a target's
memory at any lock. The backend keeps one image for each target and notes which
of the two is newer. In normal play it copies newer pixels back before the game
accesses memory and sends the game's changes to the image before drawing again.
Bringing an image back makes the game wait for the card. Where two targets share
memory, the backend [copies pixels between their images on the card](vulkan.md#targets-that-share-memory)
when it can.

**Waits.** The device must not touch memory that a queued software draw may
still write or read. Each such place waits first (`port_raster_wait`, or
`port_resource_wait` for one resource's memory): locks, busy tests, a last
release, callbacks, the frame file. The notes name each step's waits.

**The vertical blank** is a thread of the device's that calls the game's
callback at the display's rate (60 Hz, or 50 where the settings say so). The
game's clock comes from those counts. Two rules keep it sane:

- between presents, the game's callback gets at most a quarter of a second of blanks while
  the game's thread draws, presents or waits for the host (`PORT_STOP_NANOSECONDS`).
  All those calls share the limit. Otherwise a ten-second stop with the stick
  held would turn the view by ten seconds' worth at once;
- if the vertical blank thread wakes over a quarter of a second late, it counts one blank
  and schedules the next from the time it woke.

## Tinting the finished frame

In [graphics_present.c](../graphics_present.c), `port_gamma_present` saves the brightness curve
by frame number. A copy can arrive late. `port_gamma_picture` applies that frame's curve for
the window. On Android the window usually borrows the curve with the pixels and
[applies it while packing the upload](../../android/host/surface.c). Checking the first visible
picture and saving a window capture still need corrected rows in memory.
[`port_frame_picture`](../graphics_frame_file.c) applies the curve separately for the saved bitmap.
These paths skip an unchanged curve. [Direct Android display](vulkan.md) always looks up colors on the card.

For a warm tint in a scratch build, change the saved curve in `port_gamma_present`.
For each input byte `i`, start with the game's three outputs if `gamma_set` is true,
or use `i` for all three otherwise. Halve the blue output. Save all three tables and set
`port_gamma_kept[at].bent` to 1 even on the first frame. This leaves the game's buffers intact.
[gamma_test.cpp](../gamma_test.cpp) checks the front buffer.
[picture_tests.py](../picture_tests.py) compares [the two copies](measuring.md#pictures-and-measurements-of-a-run)
with the original colors after gamma correction. A tint will change those samples.

On Linux, copy `port/graphics/graphics_present.c` to `build/tint.c` and edit the copy. Add
`--source port/graphics/graphics_present.c=build/tint.c` to [the link command](../../link/docs/running.md).
This option takes port files only. Omit it to build the original again.

## A second thread for the drawing

Usually the game's thread prepares the draws for Vulkan. With
`HALO2_PORT_SECOND_THREAD=1` a second thread does that work and presents
the picture. This is off by default. It needs Vulkan, at least two processors
and push recording (`HALO2_PORT_PUSH_RECORD`) off.

`HALO2_PORT_FAST_CORES=1` asks Linux or Android to keep the game and any second drawing
thread on the fast cores if at least two are fast and some are slower.
Among the allowed cores, the port first looks for a mix of small ARM cores and other kinds,
counting the others as fast if each unfamiliar kind at least matches the small cores in capacity or clock speed.
If the kinds are missing or give no such split, a core counts as fast at half the highest capacity
or more, using maximum clock speeds instead if any capacity is missing.

In the phone report, `Fast cores` lists the CPU numbers or says `all alike` or `pace unknown`.
When the pace is known, the next line gives the method (`by kind`, `by capacity` or `by clock`).
For cores that differ, it counts how often each thread finishes its part of a picture
on a fast core, even with the switch off.

The game's thread clears the new picture and can start preparing a level's
shapes there. It then puts calls in a queue. Each draw lets the second
thread run the calls so far, in order. Swap puts the last push words and
the present in the same queue and closes it to new draws. The game waits
for its usual display interval and can run the next tick while the second
thread finishes the picture.

Only one picture can be outstanding. The first call that needs the device
itself, at the latest the next clear or swap, waits for the present and
the exchange of buffers. For example, if the drawing has 20 ms left when
the game starts a 12 ms tick, the clear waits only the remaining 8 ms.

The game can read back a state it just set from its own copy. It can also
read a completed visibility test if the queue holds no new result for that
index. A lock or a busy test waits for the draws and runs any push words
the game wrote directly into the buffer, even without an `EndPush`.

Each entry fits in one piece. At the end of the ring the writer can leave
a gap the reader skips. If the ring fills, the writer shows the calls so
far and waits for room. A call too large for the queue runs on the game's
thread after the earlier calls finish.

If the host refuses the thread, the game draws alone. Once the host
accepts it, the game waits for the reader to start. Releasing the device
drains the queue, wakes the reader and waits for it to stop.
A [driver call that never returns](lost_card.md) can still stop the game.
Repeating the call could draw twice.

The second thread normally reads the pixels for the window and frame file.
For direct display on Android it hands over the target itself. The game's thread
owns the window, handles events and takes input. The second thread can wake it
during either wait. A picture ready during a tick can wait until the game next
asks for the device.

The queue copies arguments the game can reuse at once, including indices
and push words. Before each draw it also copies changed headers, the vertex
layout and the stipple pattern. Vertex buffers, texels and palettes stay
where they are. Locks, busy tests and waits for a resource finish queued
calls before the game can write there. The game's thread draws films
itself. A skip can return the borrowed memory even before swap.

`HALO2_PORT_SECOND_THREAD=check` checks the recorded ranges again when the
game takes back the device, even if the drawing finished during the next
tick. It skips memory shared with known render targets. With `late` the
second thread starts work only when the game waits for room or for the
calls to finish.

See [the slow frame log](slow_frames.md) for how the times add up and
[the Android settings](../../android/docs/playing.md#what-to-try-on-a-slow-phone)
for how to compare two runs on a phone.

## What the game writes into the push buffer itself

Five of the game's functions write words directly, so the device never sees a
call for them. `port_push_run` reads them in order with the calls around them.
Each header gives the method address in bits 2 to 12 and the number of data
words that follow in bits 18 to 28. With bit 30 set, all words go to the same
method. Otherwise the address goes up by 4 after each word.

| Writer | Method | What it does |
| --- | --- | --- |
| `immediate_primitive_end`, `immediate_draw_line_strip` | 0x17fc with 0; 0x1964 | ends the lines, triangles or quads that `immediate_primitive_begin` opened; a color before an outline's points |
| `visibility_slots_draw` | 0x17c8, 0x17cc | clears the pixel count and turns it on |
| `push_buffer_draw_vertices` | 0x17fc, 0x1818 | a primitive with its vertices inline |
| `effect_sprite_draw_quad` | 0x1a00, 0x1880 and 0x1940, each with the input's place added; 0x17fc, 0x1818 | a sprite: constant inputs, then four corners |
