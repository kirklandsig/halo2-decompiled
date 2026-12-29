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
row numbers to find each pixel in memory (`port_swizzle`). The device stores a texture's levels
from largest to smallest, each starting on a 128-byte boundary. A cube map has six faces in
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

1. **States and data.** State calls store numbers; nothing is drawn. Textures
   and vertex buffers are the game's own memory: it writes them whenever it
   likes and tells the device nothing, but asks first whether they are busy.
2. **A draw** comes as immediate vertices, from vertex streams with or without
   indices, or as words in the push buffer.
3. **The vertex stage** (`graphics_program.c`) runs the game's vertex program for each
   vertex, on the processor for both paths. The programs do the window transform too: out
   come a place in the window, the depth in 24-bit steps, colors and the like. In a
   level fewer than two in five vertices belong to a triangle that is drawn. So for
   some indexed draws with at least 24 distinct vertices, `port_stream_run_named` in
   `graphics_streams.c` first works out positions alone. Once the device knows which
   triangles it will draw, `port_vertices_finish` works out the rest for their vertices.
4. **Triangles** (`graphics_triangles_named.c`, `graphics_triangles.c`, `graphics_target_draw.c`). Strips, fans,
   quads, strips of quads, lines and points become triangles (any other kind is
   reported once on the error output); those that need it are cut at the
   near plane, the depth range, the eye's plane or the guard lines; those that
   turn the wrong way or lie outside the draw's rectangle go.
5. **The path.** `port_target_draw_on` offers the draw to the Vulkan backend
   when it is on. The software path takes the draws the backend declines.
   The [notes beside a saved frame](measuring.md#pictures-and-measurements-of-a-run) count the reasons.
   - *Software:* the draw is copied into a queue and the game goes on; the
     drawing threads work through it, band by band of rows, and write the
     game's own memory.
   - *Vulkan:* the draw's corners are written into a buffer the shaders read,
     its shape finds or makes a pipeline, and the draw is recorded.
6. **The present**, the game's call that ends a frame. The backend gives its
   commands to the card. Normally the game goes on while the card draws.
   The [comparison with the software path](measuring.md#pictures-and-measurements-of-a-run)
   waits for the result. The window usually shows the previous frame.
   Both the window and the frame file use the brightness curve in effect when
   the game presented that frame. The pixels in memory stay unchanged.
   The front and back buffers then exchange their blocks of memory so that
   the game can read the last frame through the front buffer. Last, the call waits until the frame's time, by the
   presentation interval the game asked for: the game counts on the present for
   its pace.

**The memory and the backend's images.** The game may read or write a target's
memory at any lock. The backend keeps one image for each target and notes which
of the two is newer: the image's pixels come to the memory before the game gets
to it, and the memory's go to the image before the backend works on it again.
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

- between two presents, the device gives the game at most a quarter of a second
  of blanks while it draws, presents or waits for the host (`PORT_STOP_NANOSECONDS`).
  All those calls share the limit. Otherwise a ten-second stop with the stick
  held would turn the view by ten seconds' worth at once;
- a PC that slept does not make up for the night: a blank more than a quarter
  of a second late is forgotten with all those before it.

## A second thread for the drawing

A trial, off by default. Usually the game's thread also prepares the draws for Vulkan.
`HALO2_PORT_SECOND_THREAD=1` lets a second thread do that work while the game goes on.
It needs Vulkan, at least two processors and push recording (`HALO2_PORT_PUSH_RECORD`) off.

The game's thread does the first clear of each picture. After that it can queue calls
for the second thread, which runs them in order. Each draw lets the second thread
start on the calls queued so far, and the first draw of a picture wakes it. The game
waits for them all at the end of the picture, so no extra picture lies between the pad
and the screen.

The queue copies arguments the game may change at once. Before each draw it also copies
changed headers, the vertex layout and the stipple pattern. Vertices and texels stay in
the game's memory. The game asks before it writes over them, and that call waits for
the queue to empty.

`HALO2_PORT_SECOND_THREAD=check` reports changes to the memory it checks between
queuing a draw and finishing the calls. With `late` the second thread starts work
only when the game waits for room or for the calls to finish.

The setting may help most on a slow chip when the game and the preparation of its draws
take about as long as each other. That was worked out and not tried on a phone. The
[Android settings](../../android/docs/playing.md#a-second-processor-core-for-the-drawing)
say how to try it on a phone. On a PC the drawing is most of a picture, and heavy
pictures came out up to a tenth shorter for 1 to 3 ms more processor time each.

The first draw waits in the queue for a quarter to half a millisecond on a busy PC.
Waking the thread at the first clear took most of this wait away, but no picture came
out measurably shorter, so the thread is not woken there.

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
